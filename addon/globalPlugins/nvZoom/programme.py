# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Welle 2B: Einstellungen pro Programm, Startassistent, Export und Import (Mixin für die Klasse GlobalPlugin in __init__.py)
#
# 1. Umschalt+U in der Schicht: für das Programm im Vordergrund ein NVDA-Konfigurationsprofil "NVZoom - <programm>" mit App-Auslöser anlegen
#    und nur die NVZoom-Werte (Abschnitt nvZoom) hineinschreiben. Danach wechselt NVDA beim Wechsel in das Programm selbst.
# 2. Startassistent "NVZoom einrichten": beim ersten Start und über NVDA-Menü > Werkzeuge.
# 3. Einstellungen als JSON-Datei exportieren und importieren (Prüfung und Begrenzung der Werte über die confspec).
#
# Die reine Logik (confspec lesen, Werte prüfen, JSON bauen und lesen, Profilnamen, Seiten und Werte des Assistenten) steht oben und wird unten
# unter "if __name__ == '__main__'" geprüft, ohne NVDA:  python -I programme.py
# NVDA- und wx-Module werden nur innerhalb von Funktionen geladen.

from __future__ import annotations

import json
import time
import math
import os
import re
from typing import NamedTuple

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

try:
	from . import sicher
except ImportError:  # als Skript gestartet: kein Secure Mode
	import types

	sicher = types.SimpleNamespace(istSicher=lambda: False, darfSchreiben=lambda: True)

try:
	from . import logik
except ImportError:  # als Skript gestartet: logik.py wird im Prüfteil nachgeladen
	logik = None

ABSCHNITT = "nvZoom"  # Name des Konfigurationsabschnitts (früher freieLupe; die Übernahme alter Einstellungen steht in umbenennung.py; die confspec in __init__.py)
PROFIL_VORSATZ = "NVZoom - "  # Doppelpunkt geht nicht: Profilnamen sind Dateinamen (und "datei:strom" wäre ein NTFS-Datenstrom)
EXPORT_FORMAT = "NVZoom-Einstellungen"
EXPORT_VERSION = 1
EXPORT_GROESSE_MAX = 1024 * 1024  # so große Dateien liest der Import höchstens
TEXT_MAX = 200
LISTE_MAX = 64
# Diese Schlüssel gelten für das ganze Add-on und gehören nicht in ein Programmprofil (sonst würde ein Profil sie überschreiben)
NUR_GLOBAL = frozenset(("kiHilfe", "kiEinrichtenOffen", "ausnahmen", "beimStart", "assistentGezeigt", "installFrageAus", "knopfLage", "mausMitfuehrenStandard", "markierungUebernommen", "nurBildschirm"))
# Diese Schlüssel kommen weder in die Exportdatei noch aus ihr
NICHT_IN_DATEI = frozenset(("kiHilfe", "kiEinrichtenOffen", "assistentGezeigt", "installFrageAus", "knopfLage", "mausMitfuehrenStandard", "markierungUebernommen", "nurBildschirm"))  # (nurBildschirm: gehört zu den Bildschirmen dieses Rechners)


# ---------------------------------------------------------------------------------------------------------------------------------
# confspec lesen und Werte prüfen

class SpecFeld(NamedTuple):
	typ: str  # integer, float, boolean, string, string_list
	minimum: float | None
	maximum: float | None


def zerlegeSpec(text: str) -> SpecFeld:
	"""'integer(min=0, max=2, default=0)' -> SpecFeld("integer", 0, 2). Unbekannte Form: ValueError."""
	m = re.fullmatch(r"\s*(\w+)\s*\((.*)\)\s*", str(text), re.S)
	if not m:
		raise ValueError(f"Spec nicht lesbar: {text!r}")
	typ, innen = m.group(1), m.group(2)
	teile: list[str] = []
	aktuell = ""
	tief = 0
	anfuehrung = False
	for z in innen:
		if z == '"':
			anfuehrung = not anfuehrung
		elif not anfuehrung and z == "(":
			tief += 1
		elif not anfuehrung and z == ")":
			tief -= 1
		if z == "," and not anfuehrung and tief == 0:
			teile.append(aktuell)
			aktuell = ""
		else:
			aktuell += z
	if aktuell.strip():
		teile.append(aktuell)
	args = {}
	for t in teile:
		k, _gleich, v = t.partition("=")
		args[k.strip()] = v.strip()
	if typ not in ("integer", "float", "boolean", "string", "string_list"):
		raise ValueError(f"Typ nicht unterstützt: {typ}")

	def zahl(name):
		if name not in args:
			return None
		return float(args[name]) if typ == "float" else int(args[name])

	return SpecFeld(typ, zahl("min") if typ in ("integer", "float") else None, zahl("max") if typ in ("integer", "float") else None)


class Geprueft(NamedTuple):
	ok: bool
	wert: object  # bei ok der (ggf. begrenzte) Wert, sonst None
	hinweis: str  # "" oder Grund (bei ok=False der Fehler, bei ok=True z. B. "begrenzt")


def pruefeWert(feld: SpecFeld, wert) -> Geprueft:
	"""Prüft einen Wert aus einer Datei gegen die Spec: Typ muss stimmen, Zahlen werden an min/max begrenzt."""
	typ = feld.typ
	if typ == "boolean":
		if isinstance(wert, bool):
			return Geprueft(True, wert, "")
		return Geprueft(False, None, N_("kein Ja/Nein-Wert"))
	if typ in ("integer", "float"):
		if isinstance(wert, bool) or not isinstance(wert, (int, float)):
			return Geprueft(False, None, N_("keine Zahl"))
		if isinstance(wert, float) and (math.isnan(wert) or math.isinf(wert)):
			return Geprueft(False, None, N_("keine gültige Zahl"))
		if typ == "integer":
			if isinstance(wert, float):
				if not wert.is_integer():
					return Geprueft(False, None, N_("keine ganze Zahl"))
				wert = int(wert)
		else:
			wert = float(wert)
		neu = wert
		if feld.minimum is not None and neu < feld.minimum:
			neu = type(wert)(feld.minimum)
		if feld.maximum is not None and neu > feld.maximum:
			neu = type(wert)(feld.maximum)
		return Geprueft(True, neu, "begrenzt" if neu != wert else "")
	if typ == "string":
		if not isinstance(wert, str):
			return Geprueft(False, None, N_("kein Text"))
		if len(wert) > TEXT_MAX:
			return Geprueft(False, None, N_("Text zu lang"))
		return Geprueft(True, wert, "")
	if typ == "string_list":
		if not isinstance(wert, list) or not all(isinstance(e, str) for e in wert):
			return Geprueft(False, None, N_("keine Liste aus Texten"))
		if len(wert) > LISTE_MAX or any(len(e) > TEXT_MAX for e in wert):
			return Geprueft(False, None, N_("Liste zu lang"))
		return Geprueft(True, list(wert), "")
	return Geprueft(False, None, N_("unbekannter Typ"))


def leseSpecs(rohSpec) -> dict[str, SpecFeld]:
	"""Aus {Schlüssel: Spec-Text} (z. B. config.conf.spec["nvZoom"]) die lesbaren Felder; Unlesbares wird übergangen."""
	felder: dict[str, SpecFeld] = {}
	for k, v in dict(rohSpec).items():
		try:
			felder[str(k)] = zerlegeSpec(v)
		except (ValueError, TypeError):
			continue
	return felder


# ---------------------------------------------------------------------------------------------------------------------------------
# Export und Import als JSON

def baueExport(specs: dict[str, SpecFeld], werte) -> str:
	"""JSON-Text mit Format, Version und allen Werten der Spec (außer dem, was nur zu diesem PC gehört). `werte`: Schlüssel -> Wert."""
	inhalt = {}
	for k, feld in specs.items():
		if k in NICHT_IN_DATEI or k not in werte:
			continue
		g = pruefeWert(feld, werte[k])
		if g.ok:
			inhalt[k] = g.wert
	return json.dumps({"format": EXPORT_FORMAT, "version": EXPORT_VERSION, "werte": inhalt}, ensure_ascii=False, indent=2, sort_keys=True) + "\n"


class ImportErgebnis(NamedTuple):
	werte: dict  # geprüfte Werte, bereit zum Schreiben
	ignoriert: list  # unbekannte Schlüssel
	fehler: list  # (Schlüssel oder "", Grund) - die Werte sind NICHT übernommen
	begrenzt: list  # Schlüssel, deren Zahl an die Grenzen der Spec angepasst wurde
	grundfehler: str  # "" oder Grund, warum die ganze Datei unbrauchbar ist


def leseImport(specs: dict[str, SpecFeld], text) -> ImportErgebnis:
	"""Liest einen Export. Unbekannte Schlüssel werden ignoriert, falsche Typen als Fehler gemeldet, Zahlen an min/max begrenzt."""
	leer = ImportErgebnis({}, [], [], [], "")
	if isinstance(text, bytes):
		try:
			text = text.decode("utf-8-sig")
		except UnicodeDecodeError:
			return leer._replace(grundfehler=_("Die Datei ist kein Text in UTF-8."))
	try:
		daten = json.loads(text)
	except (ValueError, TypeError, RecursionError):
		return leer._replace(grundfehler=_("Die Datei ist keine gültige JSON-Datei."))
	if not isinstance(daten, dict) or daten.get("format") != EXPORT_FORMAT:
		return leer._replace(grundfehler=_("Das ist keine NVZoom-Einstellungsdatei."))
	version = daten.get("version")
	if isinstance(version, bool) or not isinstance(version, int) or version < 1:
		return leer._replace(grundfehler=_("Die Datei hat keine gültige Versionsnummer."))
	inhalt = daten.get("werte")
	if not isinstance(inhalt, dict):
		return leer._replace(grundfehler=_("In der Datei fehlen die Einstellungen."))
	werte, ignoriert, fehler, begrenzt = {}, [], [], []
	for k, v in inhalt.items():
		if k not in specs or k in NICHT_IN_DATEI:
			ignoriert.append(str(k))
			continue
		g = pruefeWert(specs[k], v)
		if not g.ok:
			fehler.append((k, g.hinweis))
			continue
		werte[k] = g.wert
		if g.hinweis == "begrenzt":
			begrenzt.append(k)
	return ImportErgebnis(werte, ignoriert, fehler, begrenzt, "")


def importAnsage(erg: ImportErgebnis) -> str:
	"""Ein Satz für die Sprachausgabe nach dem Import."""
	if erg.grundfehler:
		return erg.grundfehler
	teile = [ngettext("{n} Einstellungen übernommen", "{n} Einstellungen übernommen", len(erg.werte)).format(n=len(erg.werte))]
	if erg.fehler:
		teile.append(ngettext("{n} fehlerhafte Werte übersprungen", "{n} fehlerhafte Werte übersprungen", len(erg.fehler)).format(n=len(erg.fehler)))
	if erg.ignoriert:
		teile.append(ngettext("{n} unbekannte ignoriert", "{n} unbekannte ignoriert", len(erg.ignoriert)).format(n=len(erg.ignoriert)))
	if erg.begrenzt:
		teile.append(ngettext("{n} Werte an die Grenzen angepasst", "{n} Werte an die Grenzen angepasst", len(erg.begrenzt)).format(n=len(erg.begrenzt)))
	return ", ".join(teile) + "."


# ---------------------------------------------------------------------------------------------------------------------------------
# Programmprofile

_UNGUELTIG = re.compile(r'[\\/:*?"<>|\x00-\x1f]')


def bereinigeAppName(name) -> str:
	"""NVDA-Programmname (appModule-Name): klein, ohne .exe, ohne Zeichen, die in Dateinamen verboten sind; "" wenn unbrauchbar."""
	if not isinstance(name, str):
		return ""
	name = name.replace("/", "\\").rsplit("\\", 1)[-1].strip().lower()
	if name.endswith(".exe"):
		name = name[:-4]
	name = _UNGUELTIG.sub("_", name).strip(" .")
	return name[:60]


def profilName(app) -> str:
	"""'notepad' -> 'NVZoom - notepad'; "" wenn der Programmname unbrauchbar ist."""
	app = bereinigeAppName(app)
	return PROFIL_VORSATZ + app if app else ""


def programmAusProfilName(name) -> str:
	"""'NVZoom - notepad' -> 'notepad'; "" wenn es kein NVZoom-Programmprofil ist."""
	if isinstance(name, str) and name.startswith(PROFIL_VORSATZ) and len(name) > len(PROFIL_VORSATZ):
		return name[len(PROFIL_VORSATZ):]
	return ""


def triggerSpec(app) -> str:
	"""Kennung des App-Auslösers wie in NVDA (appModuleHandler.AppProfileTrigger.spec); NVDA wird nur gefragt, wenn es da ist."""
	app = bereinigeAppName(app)
	try:
		import appModuleHandler

		spec = appModuleHandler.AppProfileTrigger(app).spec
		if isinstance(spec, str) and spec:
			return spec
	except Exception:
		pass
	return "app:" + app


def profilWerte(specs: dict[str, SpecFeld], lesen) -> dict:
	"""Die Werte für ein Programmprofil: alle Schlüssel der Spec außer den globalen. `lesen(schluessel)` liefert den aktuellen Wert."""
	werte = {}
	for k, feld in specs.items():
		if k in NUR_GLOBAL:
			continue
		try:
			g = pruefeWert(feld, lesen(k))
		except Exception:
			continue
		if g.ok:
			werte[k] = g.wert
	return werte


WINDOWS_NAMEN = {"systemsettings": N_("Windows-Einstellungen"), "explorer": N_("Datei-Explorer"), "powershell": "PowerShell", "cmd": N_("Eingabeaufforderung")}
EIGENE_ZURUECK_S = 60.0  # so lange nimmt ein zweiter Druck das Ausschalten eigener Einstellungen zurück


def programmAnzeigeName(app: str, beschreibung: str = "") -> str:
	"""Lesbarer Programmname. Windows' eigene Programme nennen sich alle "Microsoft® Windows® Operating System" - dann hilft nur der Prozessname."""
	if app in WINDOWS_NAMEN:
		return _(WINDOWS_NAMEN[app])
	b = " ".join(beschreibung.replace("®", "").replace("™", "").split())
	if b and not ("." in b and " " not in b) and "operating system" not in b.lower() and "betriebssystem" not in b.lower() and len(b) <= 40:
		return b
	return app[:1].upper() + app[1:]


def listeProgrammProfile(conf) -> list[tuple[str, str]]:
	"""[(Profilname, Programm)] aller NVZoom-Programmprofile, nach Programm sortiert."""
	try:
		namen = list(conf.listProfiles())
	except Exception:
		return []
	liste = [(n, programmAusProfilName(n)) for n in namen]
	return sorted(((n, p) for n, p in liste if p), key=lambda e: e[1])


def _holeProfil(conf, name):
	"""Profil-Objekt laden (NVDA: _getProfile lädt bei Bedarf, getProfile nur schon geladene)."""
	holen = getattr(conf, "_getProfile", None)
	if holen is not None:
		return holen(name)
	return conf.getProfile(name)


def speichereProgrammProfil(conf, app, werte: dict, spec: str | None = None) -> bool:
	"""Legt das Profil an (falls nötig), schreibt `werte` in dessen Abschnitt und verknüpft den App-Auslöser. True = neu angelegt."""
	name = profilName(app)
	if not name:
		raise ValueError("kein Programmname")
	neu = name not in list(conf.listProfiles())
	if neu:
		conf.createProfile(name)
	profil = _holeProfil(conf, name)
	if ABSCHNITT not in profil:
		profil[ABSCHNITT] = {}
	abschnitt = profil[ABSCHNITT]
	for k, v in werte.items():
		abschnitt[k] = v
	schmutzig = getattr(conf, "_dirtyProfiles", None)
	if schmutzig is not None:
		schmutzig.add(getattr(profil, "name", name))  # damit save() die Datei des Profils schreibt
	conf.triggersToProfiles[spec or triggerSpec(app)] = name
	conf.saveProfileTriggers()
	conf.save()
	return neu


def loescheProgrammProfil(conf, name: str) -> None:
	"""Löscht das Profil samt Auslöser (NVDA räumt die Auslöser-Zuordnung selbst auf)."""
	if not programmAusProfilName(name):
		raise ValueError("kein NVZoom-Programmprofil")
	conf.deleteProfile(name)


def leseBasis(conf, schluessel: str, standard):
	"""Wert aus der Grundkonfiguration (nicht aus einem gerade wirksamen Programmprofil)."""
	try:
		wert = conf.profiles[0][ABSCHNITT][schluessel]
	except Exception:
		return standard
	if isinstance(standard, bool):
		return wert is True or str(wert).lower() == "true"
	return wert


def schreibeBasis(conf, schluessel: str, wert) -> None:
	"""Schreibt in die Grundkonfiguration, auch wenn gerade ein Programmprofil wirksam ist.
	15.12.2026: danach den zwischengespeicherten Wert von NVDAs Abschnitt verwerfen - sonst liefert config.conf weiter den alten Wert
	(Taste N "nur dieser Bildschirm" wirkte deshalb nicht)."""
	try:
		basis = conf.profiles[0]
		if ABSCHNITT not in basis:
			basis[ABSCHNITT] = {}
		basis[ABSCHNITT][schluessel] = wert
		try:
			conf[ABSCHNITT]._cache.pop(schluessel, None)
		except Exception:
			pass
	except Exception:
		conf[ABSCHNITT][schluessel] = wert


# ---------------------------------------------------------------------------------------------------------------------------------
# Startassistent: Seiten, Auswahl, Werte (ohne wx)

ASSISTENT_ZOOM = (2.0, 3.0, 4.0, 6.0, 8.0, 10.0, 12.0, 16.0)  # bis 16-fach wie Einstellungsseite und Schnellwahl (Rückmeldung 18.12.: "über das Menü nur bis 8x")
ASSISTENT_FARBEN = (  # (Name in logik.FILTER_NAMEN, Anzeige)
	("normal", N_("Normal (Farben bleiben, wie sie sind)")),
	("invertiert", N_("Invertiert (Hell wird dunkel und umgekehrt)")),
	("smart invertiert", N_("Smart invertiert (Bilder und Fotos bleiben unverändert)")),
	("Helligkeit invertiert", N_("Helligkeit invertiert (Farbtöne bleiben, Hell und Dunkel tauschen)")),
	("Gelb auf Schwarz", N_("Gelb auf Schwarz (gelbe Schrift auf schwarzem Grund, auch Bilder)")),
)
ASSISTENT_START = (
	(0, N_("Aus: Ich schalte die Lupe selbst ein")),
	(1, N_("An: Die Lupe startet mit NVDA")),
	(2, N_("Wie beim letzten Beenden von NVDA")),
)


class Seite(NamedTuple):
	kennung: str
	titel: str
	text: str
	felder: tuple  # von Feld


class Feld(NamedTuple):
	kennung: str
	label: str  # mit &-Kürzel
	anzeigen: tuple  # Texte der Auswahl
	werte: tuple  # je Auswahl ein dict {Konfigschlüssel: Wert}
	start: int  # vorgewählter Eintrag


def _naechster(liste, wert) -> int:
	"""Index des Eintrags, der dem Wert am nächsten kommt."""
	return min(range(len(liste)), key=lambda i: abs(liste[i] - wert))


def assistentSeiten(einst, etappeA: bool, teilung: bool) -> list[Seite]:
	"""Die Seiten des Assistenten. `einst`: aktuelle Werte (Schlüssel -> Wert); etappeA: neue Maschine (Farben, Zeigerfarbe, Schreibmarke);
	teilung: Bildschirmteilung möglich."""
	def hole(k, standard):
		try:
			return einst[k]
		except (KeyError, TypeError):
			return standard

	seiten = [Seite("willkommen", _("Willkommen"),
		_("NVZoom ist eine Bildschirmlupe für NVDA. Dieser Assistent fragt in wenigen Schritten nach Vergrößerung, Farben, Mauszeiger, Schreibmarke, "
		"Start und Ansicht. Alles lässt sich später auf der Einstellungsseite NVZoom in den NVDA-Einstellungen ändern. Den Assistenten finden Sie "
		"wieder auf der Einstellungsseite NVZoom beim Knopf Startassistent. Mit Weiter geht es los, mit Escape brechen Sie ab."), ())]

	zoom = float(hole("zoom", 3.0))
	seiten.append(Seite("zoom", _("Vergrößerung"),
		_("Wie stark soll die Lupe vergrößern? Sie können das später jederzeit mit den Zoom-Tasten ändern."),
		(Feld("zoom", _("&Vergrößerung:"), tuple(_("{zoom}-fach").format(zoom=int(z)) for z in ASSISTENT_ZOOM), tuple({"zoom": z} for z in ASSISTENT_ZOOM),
			_naechster(ASSISTENT_ZOOM, zoom)),)))

	namen = tuple(logik.filterNamen(etappeA))
	farben = [(n, a) for n, a in ASSISTENT_FARBEN if n in namen]
	aktuellerFilter = int(hole("filter", 0))
	start = 0
	for i, (n, _a) in enumerate(farben):
		if n in logik.FILTER_NAMEN and logik.FILTER_NAMEN.index(n) == aktuellerFilter:
			start = i
	seiten.append(Seite("farben", _("Farben"),
		_("Wie sollen die Farben in der Lupe aussehen? Invertiert ist bei Blendempfindlichkeit oft angenehmer: heller Grund wird dunkel."),
		(Feld("filter", _("&Farben:"), tuple(_(a) for _n, a in farben), tuple({"filter": logik.FILTER_NAMEN.index(n)} for n, _a in farben), start),)))

	felder = [Feld("zeigerGroesse", _("&Größe des Mauszeigers:"), tuple(_(n) for n in logik.ZEIGER_NAMEN), tuple({"zeigerGroesse": s} for s in logik.ZEIGER_STUFEN),
		_naechster(logik.ZEIGER_STUFEN, float(hole("zeigerGroesse", 1.0))))]
	if etappeA:
		zn = logik.zeigerFarbeNamen()
		felder.append(Feld("zeigerFarbe", _("&Farbe des Mauszeigers:"), tuple(_(n) for n in zn), tuple({"zeigerFarbe": n} for n in zn),
			logik.zeigerFarbeIndex(hole("zeigerFarbe", ""))))
	seiten.append(Seite("zeiger", _("Mauszeiger"), _("Der Mauszeiger kann in der Lupe größer und in einer auffälligen Farbe erscheinen."), tuple(felder)))

	if etappeA:
		arten = logik.SCHREIBMARKE_ARTEN
		farbNamen = logik.fokusFarbeNamen()
		seiten.append(Seite("schreibmarke", _("Schreibmarke"),
			_("Die Schreibmarke ist der blinkende Strich beim Tippen. NVZoom kann sie hervorheben, damit Sie sie leichter finden."),
			(Feld("schreibmarkeArt", _("&Hervorhebung:"), tuple(_(n) for n in arten), tuple({"schreibmarkeArt": i} for i in range(len(arten))),
				max(0, min(len(arten) - 1, int(hole("schreibmarkeArt", 0))))),
			Feld("markierungFarbe", _("&Markierungsfarbe (auch für Fokus-Rahmen und Mitlesen):"), tuple(_(n) for n in farbNamen), tuple({"markierungFarbe": n} for n in farbNamen),
				farbNamen.index(hole("markierungFarbe", "")) if hole("markierungFarbe", "") in farbNamen else 0))))

	seiten.append(Seite("start", _("Start"),
		_("Soll sich die Lupe gleich beim Start von NVDA einschalten? Wer nach dem Hochfahren sofort Vergrößerung braucht, wählt An."),
		(Feld("beimStart", _("Lupe beim &Start von NVDA:"), tuple(_(a) for _w, a in ASSISTENT_START), tuple({"beimStart": w} for w, _a in ASSISTENT_START),
			max(0, min(2, int(hole("beimStart", 0))))),)))

	anzeigen = [_("Vollbild: Die Lupe füllt den ganzen Bildschirm")]
	werte = [{"ansicht": 0, "teilung": 0}]
	if teilung and logik is not None:
		for art in logik.TEILUNG_REIHENFOLGE:
			if art:
				anzeigen.append(_("Teilung: {art}, das Programm bekommt die andere Hälfte").format(art=_(logik.TEILUNG_NAMEN[art])))
				werte.append({"teilung": art})
	startAnsicht = 0
	if teilung and int(hole("teilung", 0)):
		for i, w in enumerate(werte):
			if w.get("teilung") == int(hole("teilung", 0)):
				startAnsicht = i
	seiten.append(Seite("ansicht", _("Ansicht"),
		_("Die Lupe kann den ganzen Bildschirm füllen oder den Bildschirm mit dem Programm teilen.") if teilung
		else _("Die Lupe füllt den ganzen Bildschirm."),
		(Feld("ansicht", _("&Ansicht:"), tuple(anzeigen), tuple(werte), startAnsicht),)))

	seiten.append(Seite("fertig", _("Fertig"), _("Das war's. Mit Fertig speichern Sie die Auswahl und wenden sie sofort an."), ()))
	return seiten


def assistentWerte(seiten, auswahl) -> dict:
	"""Aus den gewählten Einträgen (Feldkennung -> Index) die Konfigurationswerte."""
	werte: dict = {}
	for s in seiten:
		for f in s.felder:
			i = auswahl.get(f.kennung, f.start)
			if not isinstance(i, int) or not 0 <= i < len(f.werte):
				i = f.start
			werte.update(f.werte[i])
	return werte


def assistentZusammenfassung(seiten, auswahl) -> str:
	"""Der Text der letzten Seite: was gewählt wurde."""
	zeilen = []
	for s in seiten:
		for f in s.felder:
			i = auswahl.get(f.kennung, f.start)
			if not isinstance(i, int) or not 0 <= i < len(f.anzeigen):
				i = f.start
			zeilen.append(f"{f.label.replace('&', '').rstrip(':')}: {f.anzeigen[i]}")
	return "\n".join(zeilen)


# ---------------------------------------------------------------------------------------------------------------------------------
# Dialog des Assistenten (wx)

def _baueDialogKlasse():
	import wx

	class AssistentDialog(wx.Dialog):
		"""Mehrseitiger Dialog ohne Modalität: Überschrift, Erklärung (zum Lesen mit den Pfeiltasten), Auswahlfelder, Zurück/Weiter/Abbrechen."""

		def __init__(self, eltern, seiten, beiEnde, ansage=None):
			super().__init__(eltern, title=_("NVZoom: Einrichten"), style=wx.DEFAULT_DIALOG_STYLE)
			self.seiten = seiten
			self.beiEnde = beiEnde
			self.ansage = ansage  # Funktion für die Sprachausgabe (ui.message)
			self.index = 0
			self.fertig = False
			self.panels: list = []
			self.texte: list = []
			self.auswahlen: dict = {}  # Feldkennung -> wx.Choice
			haupt = wx.BoxSizer(wx.VERTICAL)
			self.seitenSizer = wx.BoxSizer(wx.VERTICAL)
			for seite in seiten:
				p = wx.Panel(self)
				s = wx.BoxSizer(wx.VERTICAL)
				kopf = wx.StaticText(p, label=seite.titel)
				schrift = kopf.GetFont()
				schrift.SetPointSize(schrift.GetPointSize() + 3)
				schrift.SetWeight(wx.FONTWEIGHT_BOLD)
				kopf.SetFont(schrift)
				s.Add(kopf, 0, wx.ALL, 6)
				# Erste Zeile = nur die Seitenangabe (die liest NVDA beim Fokus vor), darunter die Erklärung (die sagt der Assistent selbst an)
				text = wx.TextCtrl(p, value="", style=wx.TE_MULTILINE | wx.TE_READONLY | wx.TE_WORDWRAP, size=self.FromDIP(wx.Size(480, 120)))
				s.Add(text, 0, wx.EXPAND | wx.ALL, 6)
				for feld in seite.felder:
					zeile = wx.BoxSizer(wx.HORIZONTAL)
					zeile.Add(wx.StaticText(p, label=feld.label), 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, 8)
					choice = wx.Choice(p, choices=list(feld.anzeigen))
					choice.SetSelection(feld.start)
					zeile.Add(choice, 1)
					s.Add(zeile, 0, wx.EXPAND | wx.ALL, 6)
					self.auswahlen[feld.kennung] = choice
				p.SetSizer(s)
				self.seitenSizer.Add(p, 1, wx.EXPAND)
				self.panels.append(p)
				self.texte.append(text)
			haupt.Add(self.seitenSizer, 1, wx.EXPAND | wx.ALL, 8)
			knoepfe = wx.BoxSizer(wx.HORIZONTAL)
			self.zurueck = wx.Button(self, label=_("&Zurück"))
			self.weiter = wx.Button(self, label=_("&Weiter"))
			self.abbruch = wx.Button(self, id=wx.ID_CANCEL, label=_("A&bbrechen"))
			for k in (self.zurueck, self.weiter, self.abbruch):
				knoepfe.Add(k, 0, wx.ALL, 4)
			haupt.Add(knoepfe, 0, wx.ALIGN_RIGHT | wx.ALL, 8)
			self.SetSizer(haupt)
			self.SetEscapeId(wx.ID_CANCEL)
			self.weiter.SetDefault()
			self.zurueck.Bind(wx.EVT_BUTTON, lambda e: self.geheZu(self.index - 1))
			self.weiter.Bind(wx.EVT_BUTTON, self._beiWeiter)
			self.abbruch.Bind(wx.EVT_BUTTON, lambda e: self._beende(False))
			self.Bind(wx.EVT_CLOSE, lambda e: self._beende(False))
			self.Bind(wx.EVT_CHAR_HOOK, self._beiTaste)
			# Alle Seiten sind gleich groß (die größte gibt das Maß), sonst wächst und schrumpft der Dialog beim Blättern
			breit = max(p.GetBestSize().GetWidth() for p in self.panels)
			hoch = max(p.GetBestSize().GetHeight() for p in self.panels)
			self.seitenSizer.SetMinSize(wx.Size(breit, hoch))
			self.geheZu(0, ansagen=False)
			self.Fit()
			self.CentreOnScreen()

		# --- Bedienung (auch vom Testhelfer benutzt) ---

		def auswahl(self) -> dict:
			return {k: c.GetSelection() for k, c in self.auswahlen.items()}

		def waehle(self, kennung: str, index: int) -> None:
			self.auswahlen[kennung].SetSelection(int(index))
			if self.index == len(self.seiten) - 1:
				self.geheZu(self.index, ansagen=False)

		def geheZu(self, i: int, ansagen: bool = True) -> None:
			i = max(0, min(len(self.seiten) - 1, int(i)))
			for n, p in enumerate(self.panels):
				p.Show(n == i)
			self.index = i
			seite = self.seiten[i]
			kopfzeile = _("Schritt {n} von {gesamt}: {titel}").format(n=i + 1, gesamt=len(self.seiten), titel=seite.titel)
			erklaerung = seite.text
			if seite.kennung == "fertig":
				erklaerung += "\n\n" + assistentZusammenfassung(self.seiten, self.auswahl())
			self.texte[i].SetValue(kopfzeile + "\n" + erklaerung)
			self.SetTitle(_("NVZoom: Einrichten - {kopf}").format(kopf=kopfzeile))
			self.zurueck.Enable(i > 0)
			self.weiter.SetLabel(_("&Fertig") if i == len(self.seiten) - 1 else _("&Weiter"))
			self.Layout()
			self.texte[i].SetFocus()
			if ansagen and self.ansage is not None:
				wx.CallLater(250, self.ansage, erklaerung)

		def _beiTaste(self, evt) -> None:
			"""Eingabe im (schreibgeschützten) Erklärungsfeld soll "Weiter" auslösen; ein mehrzeiliges Feld verschluckt sie sonst."""
			if evt.GetKeyCode() in (wx.WXK_RETURN, wx.WXK_NUMPAD_ENTER) and not evt.HasAnyModifiers() and isinstance(self.FindFocus(), wx.TextCtrl):
				self._beiWeiter(None)
			else:
				evt.Skip()

		def _beiWeiter(self, evt) -> None:
			if self.index >= len(self.seiten) - 1:
				self._beende(True)
			else:
				self.geheZu(self.index + 1)

		def _beende(self, ok: bool) -> None:
			if self.fertig:
				return
			self.fertig = True
			werte = assistentWerte(self.seiten, self.auswahl()) if ok else None
			try:
				self.beiEnde(werte)
			finally:
				self.Destroy()

	return AssistentDialog


_dialogKlasse = None


def assistentDialog(eltern, seiten, beiEnde, ansage=None):
	global _dialogKlasse
	if _dialogKlasse is None:
		_dialogKlasse = _baueDialogKlasse()
	return _dialogKlasse(eltern, seiten, beiEnde, ansage)


# ---------------------------------------------------------------------------------------------------------------------------------
# Mixin für GlobalPlugin

_ASSISTENT_START_MS = 6000  # so lange nach dem Laden des Add-ons beginnt die Suche nach einem freien Augenblick
_ASSISTENT_ABSTAND_MS = 1500
_ASSISTENT_VERSUCHE = 400  # danach gibt der Assistent für diesen Start auf (kommt beim nächsten Start wieder)
_ASSISTENT_RUHIG = 2  # so viele Prüfungen hintereinander ohne offenen Dialog


class ProgrammeMixin:
	"""Wird in GlobalPlugin eingemischt: braucht self._einstellungen, self._laeuft(), self._wendeEinstellungenAn(), self._etappeAVerfuegbar(),
	self._dll, self._fremdApp und (neu) self._fremdAppModul."""

	def _programmeInit(self) -> None:
		self._assistentTimer = None
		self._assistentDlg = None
		self._assistentRuhe = 0
		self._assistentVersuche = 0
		self._programmeLog: list = []  # nur für den Testhelfer
		if sicher.istSicher():  # Anmeldebildschirm: kein Startassistent (und kein Menüeintrag, siehe _menueAnlegen)
			return
		self._assistentPlanen()

	def _programmeAufraeumen(self) -> None:
		t, self._assistentTimer = self._assistentTimer, None
		if t is not None:
			try:
				t.Stop()
			except Exception:
				pass
		dlg, self._assistentDlg = self._assistentDlg, None
		if dlg is not None:
			try:
				dlg.fertig = True
				dlg.Destroy()
			except Exception:
				pass
	@staticmethod
	def _logFehler(text: str) -> None:
		try:
			from logHandler import log

			log.error(text, exc_info=True)
		except Exception:
			pass

	# ------------------------------------------------------------------------------------------------------------
	# 1. Einstellungen für dieses Programm (Umschalt+U in der Schicht)

	def _programmName(self) -> str:
		"""Name des Programms im Vordergrund wie bei NVDA (appModule-Name, klein, ohne .exe). Ist ein NVDA-Fenster vorn, das zuletzt benutzte fremde Programm."""
		import api

		try:
			obj = api.getFocusObject()
			if obj is not None and obj.processID != os.getpid():
				name = bereinigeAppName(getattr(obj.appModule, "appName", ""))
				if name:
					return name
		except Exception:
			pass
		return bereinigeAppName(getattr(self, "_fremdAppModul", "") or getattr(self, "_fremdApp", ""))

	def _specs(self) -> dict[str, SpecFeld]:
		import config

		return leseSpecs(config.conf.spec[ABSCHNITT])

	def script_programmProfil(self, gesture) -> None:
		"""Umschalt+U in der Schicht: NVZoom-Einstellungen für das Programm im Vordergrund als Profil speichern (siehe Modulkopf)."""
		import config
		import ui

		if not sicher.darfSchreiben():  # legt ein NVDA-Profil an und speichert es
			ui.message(_("Auf diesem sicheren Bildschirm nicht möglich"))
			return
		app = self._programmName()
		if not app or app == "nvda":
			ui.message(_("Das Programm im Vordergrund ist nicht zu erkennen. Bitte erst in das Programm wechseln."))
			return
		self._programmProfilUmschalten(app)

	# 23.12.2026: Umschalten ohne Rückfrage. Vorher fragte ein Dialog ("... für powershell vergessen?"): er lag unter der Lupe, sperrte das NVZoom-Fenster, und jeder
	# weitere Druck auf Taste oder Kachel öffnete noch einen (sieben übereinander gemessen) - das sah aus wie ein Absturz. Statt der Frage gibt es jetzt den Weg zurück:
	# wer versehentlich ausschaltet, bekommt mit dem nächsten Druck innerhalb von EIGENE_ZURUECK_S genau die alten Werte wieder.
	def _programmProfilUmschalten(self, app: str) -> None:
		"""Eigene Einstellungen für ein Programm an oder aus (Kachel, Umschalt+U)."""
		import config
		import ui

		name = profilName(app)
		anzeige = self._programmAnzeige(app)
		try:
			vorhanden = name in list(config.conf.listProfiles())
		except Exception:
			vorhanden = False
		if not vorhanden:
			self._speichereProgrammProfil(app)
			return
		try:
			werte = dict(_holeProfil(config.conf, name).get(ABSCHNITT, {}))
			loescheProgrammProfil(config.conf, name)
			self._eigeneZurueck = (app, time.monotonic(), werte)
			self._wendeEinstellungenAn()
		except Exception:
			self._logFehler(f"NVZoom: Profil für {app} nicht gelöscht")
			ui.message(_("Die Einstellungen konnten nicht geändert werden. Siehe NVDA-Protokoll."))
			return
		ui.message(_("{app} benutzt wieder die allgemeinen Einstellungen. Noch einmal drücken nimmt das zurück.").format(app=anzeige))

	def _programmAnzeige(self, app: str) -> str:
		"""Name, unter dem Menschen das Programm kennen ("Microsoft Word" statt "winword"): steht in der Programmdatei. Sonst der Prozessname mit großem Anfang."""
		namen = self.__dict__.setdefault("_programmNamen", {})
		if app not in namen:
			namen[app] = programmAnzeigeName(app, self._programmBeschreibung(app))
		return namen[app]

	def _programmBeschreibung(self, app: str) -> str:
		try:
			import appModuleHandler

			for m in list(appModuleHandler.runningTable.values()):
				if bereinigeAppName(m.appName) == app:
					return str(m.productName or "")
		except Exception:
			pass
		return ""

	def _speichereProgrammProfil(self, app: str) -> bool:
		import config
		import ui

		anzeige = self._programmAnzeige(app)
		alt = getattr(self, "_eigeneZurueck", None)
		self._eigeneZurueck = None
		zurueck = alt is not None and alt[0] == app and time.monotonic() - alt[1] <= EIGENE_ZURUECK_S
		try:
			werte = alt[2] if zurueck else profilWerte(self._specs(), lambda k: config.conf[ABSCHNITT][k])
			speichereProgrammProfil(config.conf, app, werte)
		except Exception:
			self._logFehler(f"NVZoom: Profil für {app} nicht gespeichert")
			ui.message(_("Die Einstellungen für {app} konnten nicht gespeichert werden. Siehe NVDA-Protokoll.").format(app=anzeige))
			return False
		if zurueck:
			ui.message(_("Zurückgenommen: {app} hat wieder eigene Einstellungen").format(app=anzeige))
		else:
			ui.message(_("{app} merkt sich ab jetzt eigene Einstellungen, zum Beispiel Zoom und Farben. Andere Programme bleiben, wie sie sind.").format(app=anzeige))
		return True

	# ------------------------------------------------------------------------------------------------------------
	# 2. Startassistent

	def _assistentErlaubt(self) -> bool:
		"""Nie in sicheren Bildschirmen und nicht aus dem Installationsprogramm (Launcher): sicher.darfSchreiben() (der Assistent speichert die Konfiguration)."""
		return sicher.darfSchreiben()

	def _andererDialogOffen(self) -> bool:
		"""Ist ein anderer Dialog oder ein NVDA-Meldungsfenster offen? (Willkommensdialog, Einstellungen, Meldungen)"""
		try:
			import wx

			for fenster in wx.GetTopLevelWindows():
				if fenster is self._assistentDlg:
					continue
				if isinstance(fenster, wx.Dialog) and fenster.IsShown():
					return True
		except Exception:
			pass
		try:
			import gui.message

			if gui.message.isModalMessageBoxActive():
				return True
		except Exception:
			pass
		return False

	def _assistentPlanen(self) -> None:
		"""Im Konstruktor: ist der Assistent noch nie gezeigt worden, wartet ein Zeitgeber auf einen freien Augenblick."""
		try:
			import config
			import wx

			if not self._assistentErlaubt() or leseBasis(config.conf, "assistentGezeigt", False):
				return
			self._assistentTimer = wx.CallLater(_ASSISTENT_START_MS, self._assistentPruefen)
		except Exception:
			self._logFehler("NVZoom: Startassistent nicht geplant")

	def _assistentPruefen(self) -> None:
		import wx

		self._assistentTimer = None
		try:
			self._assistentVersuche += 1
			if self._andererDialogOffen():
				self._assistentRuhe = 0
			else:
				self._assistentRuhe += 1
				if self._assistentRuhe >= _ASSISTENT_RUHIG:
					self._assistentOeffnen()
					return
			if self._assistentVersuche < _ASSISTENT_VERSUCHE:
				self._assistentTimer = wx.CallLater(_ASSISTENT_ABSTAND_MS, self._assistentPruefen)
		except Exception:
			self._logFehler("NVZoom: Startassistent nicht geöffnet")

	def _assistentSeiten(self) -> list[Seite]:
		import config

		dll = getattr(self, "_dll", None)
		teilung = dll is not None and bool(getattr(dll, "teilungVerfuegbar", False)) and bool(getattr(dll, "ansichtVerfuegbar", False))
		return assistentSeiten(config.conf[ABSCHNITT], bool(self._etappeAVerfuegbar()), teilung)

	def _assistentOeffnen(self) -> None:
		"""Menü NVDA > Werkzeuge > NVZoom einrichten, und der erste Start."""
		import gui
		import ui

		if not self._assistentErlaubt():
			return
		if self._assistentDlg is not None:
			try:
				self._assistentDlg.Raise()
				return
			except Exception:
				self._assistentDlg = None
		try:
			gui.mainFrame.prePopup()
		except Exception:
			pass
		try:
			dlg = assistentDialog(gui.mainFrame, self._assistentSeiten(), self._assistentEnde, ansage=lambda t: ui.message(t))
			self._assistentDlg = dlg
			dlg.Show()
			dlg.Raise()
			dlg.texte[0].SetFocus()
			import wx

			wx.CallLater(400, ui.message, dlg.seiten[0].text)
		finally:
			try:
				gui.mainFrame.postPopup()
			except Exception:
				pass

	def _assistentEnde(self, werte: dict | None) -> None:
		"""Der Assistent wurde beendet: werte = gewählte Konfiguration (Fertig) oder None (Abbrechen). Gezeigt gilt er in beiden Fällen."""
		import config
		import ui

		self._assistentDlg = None
		try:
			schreibeBasis(config.conf, "assistentGezeigt", True)
			if werte:
				self._wendeAssistentWerteAn(werte)
				config.conf.save()
				if self._laeuft():
					ui.message(_("NVZoom ist eingerichtet."))
				else:
					ui.message(_("NVZoom ist eingerichtet. Mit NVDA plus Z und dann Strg plus Eingabe schalten Sie die Lupe an."))
			else:
				try:
					config.conf.save()
				except Exception:
					pass
				ui.message(_("Einrichtung abgebrochen. Sie finden sie in den NVZoom-Einstellungen unter Startassistent."))
		except Exception:
			self._logFehler("NVZoom: Ende des Startassistenten")

	def _wendeAssistentWerteAn(self, werte: dict) -> None:
		import config

		specs = self._specs()
		einst = config.conf[ABSCHNITT]
		for k, v in werte.items():
			feld = specs.get(k)
			if feld is None:
				continue
			g = pruefeWert(feld, v)
			if g.ok:
				einst[k] = g.wert
		self._wendeEinstellungenAn()


# ---------------------------------------------------------------------------------------------------------------------------------
# Einstellungsseite: Gruppe "Programme, Export und Import" (wird von NVZoomEinstellungen.makeSettings am Ende aufgerufen)

def baueEinstellungsGruppe(panel, seite) -> None:
	"""Baut die Gruppe ans Ende der Einstellungsseite. `panel` ist die Einstellungsseite (mit _gruppe), `seite` der BoxSizerHelper."""
	import config
	import wx

	helfer, box = panel._gruppe(seite, _("Programme, Export und Import"))
	panel._profile = listeProgrammProfile(config.conf)
	panel.programmListe = helfer.addLabeledControl(
		_("Programme mit eigenen Einstellungen:"), wx.ListBox, choices=[p for _n, p in panel._profile]
	)
	panel.profilLoeschen = helfer.addItem(wx.Button(box, label=_("Profil &löschen")))
	panel.profilLoeschen.Bind(wx.EVT_BUTTON, lambda e: _beiProfilLoeschen(panel))
	panel.exportKnopf = helfer.addItem(wx.Button(box, label=_("Einstellungen &exportieren…")))
	panel.exportKnopf.Bind(wx.EVT_BUTTON, lambda e: _beiExport(panel))
	panel.importKnopf = helfer.addItem(wx.Button(box, label=_("Einstellungen &importieren…")))
	panel.importKnopf.Bind(wx.EVT_BUTTON, lambda e: _beiImport(panel))
	panel._importiert = False
	if not sicher.darfSchreiben():  # Secure Mode: Profile löschen, Export und Import brauchen Dateien bzw. Speichern
		for knopf in (panel.profilLoeschen, panel.exportKnopf, panel.importKnopf):
			knopf.Disable()


def _beiProfilLoeschen(panel) -> None:
	profilLoeschenMitFrage(panel, panel.programmListe, panel._profile)


def profilLoeschenMitFrage(eltern, liste, profile) -> bool:
	"""Löscht das in `liste` (wx.ListBox) gewählte Programmprofil nach Rückfrage, nimmt es aus `profile` ([(Profilname, Programm)]) und aus der Liste.
	Gilt für jedes Elternfenster (Einstellungsseite oder Dialog "NVZoom verwalten"). True, wenn gelöscht wurde."""
	import config
	import ui
	import wx

	i = liste.GetSelection()
	if i == wx.NOT_FOUND or i >= len(profile):
		return False
	name, app = profile[i]
	antwort = wx.MessageBox(
		_("Eigene NVZoom-Einstellungen für {app} wirklich löschen?").format(app=app), _("Profil löschen"), wx.YES_NO | wx.ICON_QUESTION, eltern
	)
	if antwort != wx.YES:
		return False
	try:
		loescheProgrammProfil(config.conf, name)
	except Exception:
		wx.MessageBox(_("Das Profil konnte nicht gelöscht werden."), _("Profil löschen"), wx.OK | wx.ICON_ERROR, eltern)
		return False
	del profile[i]
	liste.Set([p for _n, p in profile])
	if profile:
		liste.SetSelection(min(i, len(profile) - 1))
	else:
		liste.SetFocus()
	ui.message(_("Eigene Einstellungen für {app} gelöscht").format(app=app))
	return True


def _beiExport(panel) -> None:
	exportiereEinstellungen(panel)


def exportiereEinstellungen(eltern) -> bool:
	"""Dateidialog und Schreiben des Exports (Elternfenster beliebig). True, wenn die Datei geschrieben wurde."""
	import config
	import ui
	import wx

	dlg = wx.FileDialog(
		eltern, _("NVZoom-Einstellungen exportieren (die zuletzt gespeicherten Werte)"), defaultFile="NVZoom-Einstellungen.json",
		wildcard=_("NVZoom-Einstellungen (*.json)") + "|*.json", style=wx.FD_SAVE | wx.FD_OVERWRITE_PROMPT,
	)
	try:
		if dlg.ShowModal() != wx.ID_OK:
			return False
		pfad = dlg.GetPath()
	finally:
		dlg.Destroy()
	try:
		text = baueExport(leseSpecs(config.conf.spec[ABSCHNITT]), dict(config.conf[ABSCHNITT].items()))  # AggregatedSection: dict() direkt geht nicht (im echten NVDA gesehen)
		with open(pfad, "w", encoding="utf-8", newline="\n") as datei:
			datei.write(text)
	except Exception:
		wx.MessageBox(_("Die Datei konnte nicht geschrieben werden."), _("Einstellungen exportieren"), wx.OK | wx.ICON_ERROR, eltern)
		return False
	ui.message(_("Einstellungen exportiert"))
	return True


def _beiImport(panel) -> None:
	# Die Felder dieser Seite zeigen noch die alten Werte: beim Schließen mit OK dürfen sie die importierten nicht überschreiben (onSave prüft das).
	if importiereEinstellungen(panel, mitOkHinweis=True):
		panel._importiert = True


def importiereEinstellungen(eltern, mitOkHinweis: bool = False) -> bool:
	"""Dateidialog, Prüfen und Übernehmen des Imports in die Konfiguration (Elternfenster beliebig). True, wenn Werte übernommen wurden.
	Anwenden auf die laufende Lupe und Speichern ist Sache des Aufrufers (Einstellungsseite: OK; Dialog Verwalten: verwalten.py)."""
	import config
	import ui
	import wx

	dlg = wx.FileDialog(
		eltern, _("NVZoom-Einstellungen importieren"), wildcard=_("NVZoom-Einstellungen (*.json)") + "|*.json", style=wx.FD_OPEN | wx.FD_FILE_MUST_EXIST
	)
	try:
		if dlg.ShowModal() != wx.ID_OK:
			return False
		pfad = dlg.GetPath()
	finally:
		dlg.Destroy()
	try:
		if os.path.getsize(pfad) > EXPORT_GROESSE_MAX:
			raise ValueError("Datei zu groß")
		with open(pfad, "rb") as datei:
			daten = datei.read()
		erg = leseImport(leseSpecs(config.conf.spec[ABSCHNITT]), daten)
	except Exception:
		wx.MessageBox(_("Die Datei konnte nicht gelesen werden."), _("Einstellungen importieren"), wx.OK | wx.ICON_ERROR, eltern)
		return False
	if erg.grundfehler:
		wx.MessageBox(erg.grundfehler, _("Einstellungen importieren"), wx.OK | wx.ICON_ERROR, eltern)
		return False
	einst = config.conf[ABSCHNITT]
	for k, v in erg.werte.items():
		einst[k] = v
	ansage = importAnsage(erg)
	if mitOkHinweis:
		ansage += " " + _("Schließen Sie die Einstellungen mit OK, damit alles wirksam wird.")
	if erg.fehler:
		ansage += "\n" + "\n".join(f"{k}: {_(grund)}" for k, grund in erg.fehler[:10])
	wx.MessageBox(ansage, _("Einstellungen importieren"), wx.OK | wx.ICON_INFORMATION, eltern)
	ui.message(importAnsage(erg))
	return True


# ---------------------------------------------------------------------------------------------------------------------------------
# Prüfungen (ohne NVDA):  python -I programme.py

if __name__ == "__main__":
	import ast
	import importlib.util
	import sys
	import tempfile

	hier = os.path.dirname(os.path.abspath(__file__))
	_s = importlib.util.spec_from_file_location("logik", os.path.join(hier, "logik.py"))
	logik = importlib.util.module_from_spec(_s)
	sys.modules["logik"] = logik
	_s.loader.exec_module(logik)

	# --- Spec zerlegen
	assert zerlegeSpec("integer(min=0, max=2, default=0)") == SpecFeld("integer", 0, 2)
	assert zerlegeSpec("float(default=3.0)") == SpecFeld("float", None, None)
	assert zerlegeSpec("float(min=0.5, max=2.5, default=1.0)") == SpecFeld("float", 0.5, 2.5)
	assert zerlegeSpec('string(default="Gelb auf Dunkelblau, mit Komma")') == SpecFeld("string", None, None)
	assert zerlegeSpec("string_list(default=list())") == SpecFeld("string_list", None, None)
	assert zerlegeSpec("boolean(default=True)").typ == "boolean"
	for kaputt in ("", "integer", "datum(default=1)", "integer(min=x)"):
		try:
			zerlegeSpec(kaputt)
		except ValueError:
			pass
		else:
			raise AssertionError(kaputt)

	# --- Werte prüfen
	ganz = SpecFeld("integer", 0, 2)
	assert pruefeWert(ganz, 1) == Geprueft(True, 1, "")
	assert pruefeWert(ganz, 7) == Geprueft(True, 2, "begrenzt") and pruefeWert(ganz, -3) == Geprueft(True, 0, "begrenzt")
	assert pruefeWert(ganz, 1.0) == Geprueft(True, 1, "") and not pruefeWert(ganz, 1.5).ok
	assert not pruefeWert(ganz, True).ok and not pruefeWert(ganz, "1").ok and not pruefeWert(ganz, None).ok
	assert not pruefeWert(SpecFeld("float", None, None), float("nan")).ok and not pruefeWert(SpecFeld("float", None, None), float("inf")).ok
	assert pruefeWert(SpecFeld("float", None, None), 3) == Geprueft(True, 3.0, "") and isinstance(pruefeWert(SpecFeld("float", None, None), 3).wert, float)
	assert pruefeWert(SpecFeld("float", 0.0, 1.0), 4.5) == Geprueft(True, 1.0, "begrenzt")
	assert pruefeWert(SpecFeld("boolean", None, None), True).ok and not pruefeWert(SpecFeld("boolean", None, None), 1).ok
	assert pruefeWert(SpecFeld("string", None, None), "Segoe UI").ok and not pruefeWert(SpecFeld("string", None, None), 5).ok
	assert not pruefeWert(SpecFeld("string", None, None), "x" * 201).ok
	assert pruefeWert(SpecFeld("string_list", None, None), ["a.exe"]).ok and not pruefeWert(SpecFeld("string_list", None, None), "a.exe").ok
	assert not pruefeWert(SpecFeld("string_list", None, None), [1]).ok and not pruefeWert(SpecFeld("string_list", None, None), ["a"] * 65).ok

	# --- Die echte confspec aus __init__.py: jeder Eintrag lesbar, jeder Standardwert gültig
	quelle = open(os.path.join(hier, "__init__.py"), encoding="utf-8").read()
	baum = ast.parse(quelle)
	roh = None
	for knoten in ast.walk(baum):
		if isinstance(knoten, ast.Assign) and isinstance(knoten.value, ast.Dict) and any(
			isinstance(t, ast.Subscript) and ast.unparse(t) == f"config.conf.spec['{ABSCHNITT}']" for t in knoten.targets
		):
			roh = ast.literal_eval(knoten.value)
	assert roh and len(roh) > 50, "confspec in __init__.py nicht gefunden"
	specs = leseSpecs(roh)
	assert set(specs) == set(roh), f"Spec nicht lesbar: {set(roh) - set(specs)}"
	assert "assistentGezeigt" in specs and specs["assistentGezeigt"].typ == "boolean", "confspec: assistentGezeigt fehlt"
	standard = {}
	for k, text in roh.items():
		m = re.search(r"default=(.*)\)\s*$", text)
		roh_std = m.group(1)
		if specs[k].typ == "string_list":
			w = []
		elif specs[k].typ == "boolean":
			w = roh_std.lower() == "true"
		elif specs[k].typ == "integer":
			w = int(roh_std)
		elif specs[k].typ == "float":
			w = float(roh_std)
		else:
			w = ast.literal_eval(roh_std)
		assert pruefeWert(specs[k], w) == Geprueft(True, w, ""), f"Standardwert von {k} ungültig"
		standard[k] = w

	# --- Export und Import
	text = baueExport(specs, standard)
	daten = json.loads(text)
	assert daten["format"] == EXPORT_FORMAT and daten["version"] == EXPORT_VERSION
	assert "assistentGezeigt" not in daten["werte"] and "zoom" in daten["werte"] and len(daten["werte"]) == len(specs) - len(NICHT_IN_DATEI)
	erg = leseImport(specs, text)
	assert erg.grundfehler == "" and erg.werte == {k: v for k, v in standard.items() if k not in NICHT_IN_DATEI} and not erg.fehler and not erg.ignoriert
	# unbekannt, falscher Typ, außerhalb der Grenzen
	d = {"format": EXPORT_FORMAT, "version": 1, "werte": {"zoom": 6.5, "beimStart": 9, "filter": "rot", "gibtEsNicht": 1, "assistentGezeigt": True,
		"fokusRahmen": False, "ausnahmen": ["kamera.exe"], "farbpaar": "Gelb auf Dunkelblau", "gleitenMs": 100.0}}
	erg = leseImport(specs, json.dumps(d))
	assert erg.werte == {"zoom": 6.5, "beimStart": 2, "fokusRahmen": False, "ausnahmen": ["kamera.exe"], "farbpaar": "Gelb auf Dunkelblau", "gleitenMs": 100}, erg.werte
	assert erg.begrenzt == ["beimStart"] and [k for k, _g in erg.fehler] == ["filter"]
	assert sorted(erg.ignoriert) == ["assistentGezeigt", "gibtEsNicht"]
	assert "6 Einstellungen übernommen" in importAnsage(erg) and "1 fehlerhafte" in importAnsage(erg) and "angepasst" in importAnsage(erg)
	# kaputte Dateien
	for schlecht in ("", "kein json", "[]", "{}", json.dumps({"format": "etwas anderes", "version": 1, "werte": {}}),
		json.dumps({"format": EXPORT_FORMAT, "version": "1", "werte": {}}), json.dumps({"format": EXPORT_FORMAT, "version": 1}),
		json.dumps({"format": EXPORT_FORMAT, "version": 1, "werte": [1]}), json.dumps({"format": EXPORT_FORMAT, "version": 0, "werte": {}}), "[" * 100000):
		e = leseImport(specs, schlecht)
		assert e.grundfehler and not e.werte, schlecht[:30]
	assert leseImport(specs, b"\xff\xfe\x00").grundfehler and leseImport(specs, None).grundfehler
	assert leseImport(specs, ("\ufeff" + text).encode("utf-8")).grundfehler == ""  # Datei mit Byte-Order-Mark (Editor)
	with tempfile.TemporaryDirectory() as ordner:  # Rundreise über eine Datei, mit Umlauten
		pfad = os.path.join(ordner, "e.json")
		w = dict(standard, farbpaar="Grün auf Schwarz äöü")
		with open(pfad, "w", encoding="utf-8", newline="\n") as f:
			f.write(baueExport(specs, w))
		assert leseImport(specs, open(pfad, "rb").read()).werte["farbpaar"] == "Grün auf Schwarz äöü"

	# --- Namen von Programmprofilen
	assert bereinigeAppName("Notepad.EXE") == "notepad" and bereinigeAppName("C:\\Windows\\System32\\Calc.exe") == "calc"
	assert bereinigeAppName("a:b*c?") == "a_b_c_" and bereinigeAppName("") == "" and bereinigeAppName(None) == "" and bereinigeAppName(" . ") == ""
	assert profilName("notepad.exe") == "NVZoom - notepad" and profilName("") == "" and ":" not in profilName("a:b")
	assert programmAusProfilName("NVZoom - notepad") == "notepad" and programmAusProfilName("Mein Profil") == "" and programmAusProfilName("NVZoom - ") == ""
	assert triggerSpec("Notepad.exe") == "app:notepad"
	# nur Programmwerte ins Profil
	pw = profilWerte(specs, lambda k: standard[k])
	assert "zoom" in pw and "ansicht" in pw and "teilung" in pw and not (NUR_GLOBAL & set(pw)), set(pw) & NUR_GLOBAL
	assert profilWerte(specs, lambda k: 1 / 0) == {} and profilWerte({"zoom": specs["zoom"]}, lambda k: "kaputt") == {}

	# --- Profile gegen eine Attrappe der NVDA-Konfiguration
	class _Profil(dict):
		def __init__(self, name):
			super().__init__()
			self.name = name

	class _Konfig:
		def __init__(self):
			self.dateien = {}
			self._dirtyProfiles = set()
			self.triggersToProfiles = {}
			self.gespeichert = []
			self.profiles = [_Profil("base")]
			self.triggerGespeichert = 0

		def listProfiles(self):
			return list(self.dateien)

		def createProfile(self, name):
			if name in self.dateien:
				raise ValueError(name)
			self.dateien[name] = _Profil(name)

		def _getProfile(self, name):
			return self.dateien[name]

		def saveProfileTriggers(self):
			self.triggerGespeichert += 1

		def save(self):
			self.gespeichert.append(sorted(self._dirtyProfiles))
			self._dirtyProfiles.clear()

		def deleteProfile(self, name):
			del self.dateien[name]
			for s, n in list(self.triggersToProfiles.items()):
				if n == name:
					del self.triggersToProfiles[s]

	k = _Konfig()
	k.dateien["Mein Word"] = _Profil("Mein Word")
	assert listeProgrammProfile(k) == []
	assert speichereProgrammProfil(k, "winword.exe", {"zoom": 8.0, "filter": 1}) is True
	assert k.dateien["NVZoom - winword"][ABSCHNITT] == {"zoom": 8.0, "filter": 1} and k.triggersToProfiles == {"app:winword": "NVZoom - winword"}
	assert k.gespeichert == [["NVZoom - winword"]] and k.triggerGespeichert == 1 and not k.dateien["Mein Word"]
	assert speichereProgrammProfil(k, "winword", {"zoom": 4.0}) is False
	assert k.dateien["NVZoom - winword"][ABSCHNITT] == {"zoom": 4.0, "filter": 1} and len(k.triggersToProfiles) == 1
	speichereProgrammProfil(k, "Chrome", {"zoom": 2.0})
	assert listeProgrammProfile(k) == [("NVZoom - chrome", "chrome"), ("NVZoom - winword", "winword")]
	try:
		loescheProgrammProfil(k, "Mein Word")  # fremde Profile werden nie gelöscht
	except ValueError:
		pass
	else:
		raise AssertionError("fremdes Profil gelöscht")
	loescheProgrammProfil(k, "NVZoom - winword")
	assert "NVZoom - winword" not in k.dateien and "app:winword" not in k.triggersToProfiles and "Mein Word" in k.dateien
	try:
		speichereProgrammProfil(k, "", {})
	except ValueError:
		pass
	else:
		raise AssertionError("leerer Programmname")
	# Grundkonfiguration lesen und schreiben (assistentGezeigt gehört nie in ein Programmprofil)
	assert leseBasis(k, "assistentGezeigt", False) is False
	schreibeBasis(k, "assistentGezeigt", True)
	assert k.profiles[0][ABSCHNITT]["assistentGezeigt"] is True and leseBasis(k, "assistentGezeigt", False) is True
	k.profiles[0][ABSCHNITT]["assistentGezeigt"] = "False"
	assert leseBasis(k, "assistentGezeigt", False) is False

	# --- Seiten und Werte des Assistenten
	aktuell = dict(standard, zoom=3.0)
	s = assistentSeiten(aktuell, True, True)
	assert [x.kennung for x in s] == ["willkommen", "zoom", "farben", "zeiger", "schreibmarke", "start", "ansicht", "fertig"]
	zoomFeld = s[1].felder[0]
	assert zoomFeld.anzeigen == ("2-fach", "3-fach", "4-fach", "6-fach", "8-fach", "10-fach", "12-fach", "16-fach") and zoomFeld.start == 1
	assert assistentSeiten(dict(standard, zoom=16.0), True, True)[1].felder[0].werte[-1] == {"zoom": 16.0}, "16-fach wählbar (vorher nur bis 8)"
	farbFeld = s[2].felder[0]
	assert farbFeld.anzeigen[0].startswith("Normal") and any("Smart" in a for a in farbFeld.anzeigen)
	assert all(w["filter"] in range(len(logik.FILTER_NAMEN)) for w in farbFeld.werte)
	ohne = assistentSeiten(aktuell, False, False)
	assert [x.kennung for x in ohne] == ["willkommen", "zoom", "farben", "zeiger", "start", "ansicht", "fertig"], "ohne neue Maschine: keine Schreibmarke"
	assert not any("Smart" in a for a in ohne[2].felder[0].anzeigen) and len(ohne[3].felder) == 1 and len(ohne[-2].felder[0].anzeigen) == 1
	assert len(s[-2].felder[0].anzeigen) == 5 and s[-2].felder[0].werte[0] == {"ansicht": 0, "teilung": 0}
	assert {w["teilung"] for w in s[-2].felder[0].werte[1:]} == {1, 2, 3, 4}
	# Auswahl -> Werte
	w = assistentWerte(s, {"zoom": 4, "filter": 2, "zeigerGroesse": 2, "schreibmarkeArt": 1, "beimStart": 1, "ansicht": 1})
	assert w["zoom"] == 8.0 and w["filter"] == farbFeld.werte[2]["filter"] and w["zeigerGroesse"] == logik.ZEIGER_STUFEN[2]
	assert w["schreibmarkeArt"] == 1 and w["beimStart"] == 1 and w["teilung"] == s[-2].felder[0].werte[1]["teilung"]
	assert assistentWerte(s, {}) == assistentWerte(s, {"zoom": 99, "filter": "x"}), "ungültige Auswahl = Vorgabe"
	assert assistentWerte(s, {"ansicht": 0})["teilung"] == 0 and assistentWerte(s, {"ansicht": 0})["ansicht"] == 0
	# alles, was der Assistent schreibt, besteht die Prüfung der Spec
	for w in (assistentWerte(s, {}), assistentWerte(s, {f.kennung: len(f.werte) - 1 for x in s for f in x.felder})):
		for kk, vv in w.items():
			assert kk in specs and pruefeWert(specs[kk], vv).ok and pruefeWert(specs[kk], vv).hinweis == "", (kk, vv)
	# Vorbelegung aus der aktuellen Konfiguration
	b = assistentSeiten(dict(standard, zoom=7.5, filter=4, beimStart=2, teilung=2), True, True)
	assert b[1].felder[0].start == 4 and b[-2].felder[0].start >= 1 and b[-3].felder[0].start == 2
	assert logik.FILTER_NAMEN.index("smart invertiert") == b[2].felder[0].werte[b[2].felder[0].start]["filter"]
	assert "Zoom" not in assistentZusammenfassung(s, {}) and "Vergrößerung: 3-fach" in assistentZusammenfassung(s, {}) and "&" not in assistentZusammenfassung(s, {})
	assert assistentSeiten({}, False, False)[1].felder[0].start == 1, "leere Konfiguration: Standardwerte"

	print("programme.py: alle Prüfungen bestanden (%d Spec-Einträge, %d Seiten)" % (len(specs), len(s)))
