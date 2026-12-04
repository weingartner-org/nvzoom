# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Einfrieransichten (Welle 2A, wie ZoomTexts "Einfrieransicht" / Freeze View): bis zu vier Kästen IN der Lupenausgabe, die einen
# Bereich des Bildschirms (Quelle) mit eigener Vergrößerung an einem festen Platz zeigen - live oder als Standbild, mit Rahmen und kleiner Nummer.
# So bleibt zum Beispiel eine Uhr, ein Chat oder eine Statuszeile ständig vergrößert im Blick, während die Lupe woanders arbeitet.
#
# Die Maschine zeichnet die Kästen (lm_setzeEinfrierAnsicht ...). Hier steht:
#  - die reine Rechenlogik (Größe und Platz der Kästen, Liste, Speichern in %APPDATA%\nvda\nvZoom-einfrieren.json), unten geprüft:  python -I einfrieren.py
#  - das Mixin EinfrierenMixin für die Klasse GlobalPlugin in __init__.py (wie komfort.py und lesewerkzeuge.py): Skripte der Lupen-Schicht
#    (Strg+F = neue Einfrieransicht anlegen, Umschalt+F = alle aus, zweimal = Liste löschen), Menüeintrag "Einfrieransichten …" (Untermenü NVZoom, angelegt in __init__.py)
#    und das Anwenden der Liste auf die Maschine. Der Dialog steht in einfrierdialog.py.
# Die Skripte haben KEINEN @script-Dekorator: sie gehören zur Schicht und stehen nicht in "Eingaben zuweisen".
# Die Quelle gilt in echten Bildschirmpixeln (Desktop-Koordinaten, wie bei Zonen und Sprich-Werkzeug). Das Ziel rechnet das Add-on aus Platz und
# Vergrößerung in einen Anteil der Lupenausgabe um (Vollbild: der Bildschirm, angedockt/Teilung: der Streifen der Lupe, Lupenfenster: das Fenster).

from __future__ import annotations

import json
import os
import time
from typing import NamedTuple

try:
	from . import umbenennung
except ImportError:  # als Skript gestartet
	umbenennung = None

try:
	from .sicher import darfSchreiben
except ImportError:  # als Skript gestartet (python -I modul.py)
	darfSchreiben = lambda: True
try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

DATEI_NAME = "nvZoom-einfrieren.json"
DATEI_NAME_ALT = "freieLupe-einfrieren.json"  # so hieß die Datei im alten Add-on freieLupe: wird beim ersten Zugriff umbenannt (scheitert das, wird sie weiter gelesen)
VERSION = 1
ANSICHTEN_MAX = 4  # so viele Kästen kann die Maschine
KONTEXT_INDEX = 3  # der vierte Kasten (Index 3) gehört der Kontextansicht (kontext.py), solange sie an ist; die eigenen Einfrieransichten haben dann höchstens drei
ZOOM_MIN, ZOOM_MAX = 1.0, 16.0
ZOOM_STUFEN = (1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0, 16.0)  # Auswahl im Dialog
QUELLE_MINDEST = 8  # Pixel: kleinere Bereiche sind wahrscheinlich ein versehentlicher Klick
QUELLE_GROSS = 20000
GROESSE_MAX_ANTEIL = 0.45  # ein Kasten ist höchstens so groß (Anteil der Breite und der Höhe der Ausgabe)
BREITE_WEIT_ANTEIL = 0.95  # breite Quelle: so breit darf der Kasten werden, damit er nicht schwächer vergrößert als die Lupe
ZEILEN_MAX = 8  # Zeilenumbruch: so viele Stücke untereinander kann die Maschine (lm_setzeEinfrierZeilen)
ZEILEN_FLACH = 3.0  # Umbruch nur, wenn die Quelle mindestens so viel mal breiter als hoch ist (Statuszeile, Textzeile, Excel-Bearbeitungsleiste)
ZEILEN_GEWINN = 1.15  # und nur, wenn die Vergrößerung dadurch um mindestens so viel wächst
UEBERL_MIN = 64  # Überlappung der Zeilen (Quellpixel): mindestens so viel ...
UEBERL_HOEHEN = 2.5  # ... oder so viele Zeilenhöhen der Quelle (ein Wort ist selten breiter als zwei bis drei Zeilenhöhen) ...
UEBERL_ANTEIL = 6  # ... aber höchstens ein Sechstel eines Stücks (sonst frisst sie die Vergrößerung)
RAND_PX = 8  # Abstand des Kastens zum Rand der Ausgabe
RAHMEN_STANDARD = 3  # Pixel; wird aus der Dicke des Fokus-Rahmens abgeleitet (2 bis 6)
AUS_FENSTER_S = 8.0  # zweimal Umschalt+F innerhalb dieser Zeit löscht die Liste
# Anleitung für die Bereichswahl; bei der Ausgabe mit _() übersetzen
NEU_ANLEITUNG = N_("Neue Einfrieransicht. Den Bereich, der ständig sichtbar bleiben soll, mit der Maus aufziehen, oder mit den Pfeiltasten einen Rahmen verschieben, "
	"Umschalt und Pfeiltasten ändern die Größe, Strg macht größere Schritte. Eingabe bestätigt, Escape bricht ab.")

def ansichtenMax(kontextBelegt: bool) -> int:
	"""So viele Einfrieransichten kann der Nutzer anlegen: vier, oder drei, solange die Kontextansicht den vierten Kasten belegt."""
	return ANSICHTEN_MAX - 1 if kontextBelegt else ANSICHTEN_MAX


def maxAnsage(grenze: int) -> str:
	"""Ansage, wenn der Nutzer mehr Einfrieransichten anlegen will, als es gibt."""
	text = _("Es gibt schon {anzahl} Einfrieransichten. Löschen Sie eine im NVDA-Menü Werkzeuge unter Einfrieransichten.").format(anzahl=grenze)
	if grenze < ANSICHTEN_MAX:
		text += " " + _("Den vierten Kasten belegt die Kontextansicht; Umschalt+K in der Schicht schaltet sie aus.")
	return text


# Plätze (Reihenfolge = Reihenfolge, in der freie Plätze vergeben werden: erst die rechte obere Ecke, dann die anderen Ecken)
# (deutsche Namen = Schlüssel; zur Anzeige mit _() übersetzen)
PLAETZE = (N_("Ecke oben rechts"), N_("Ecke oben links"), N_("Ecke unten rechts"), N_("Ecke unten links"), N_("Mitte oben"), N_("Mitte unten"))


class Ansicht(NamedTuple):
	quelle: tuple  # (links, oben, rechts, unten) in Bildschirmpixeln
	vergroesserung: float  # Ausgabe-Pixel je Quellpixel (ZOOM_MIN bis ZOOM_MAX), vor der Begrenzung auf 45 % der Ausgabe
	platz: int  # Index in PLAETZE
	standbild: bool  # False = live, True = Standbild
	an: bool


# ---------- Reine Logik ----------


def zoomBegrenze(wert) -> float:
	"""Vergrößerung auf 1 bis 16 begrenzt, in Viertelschritten; Unbrauchbares ergibt 2."""
	try:
		v = float(wert)
	except (TypeError, ValueError):
		return 2.0
	if v != v:
		return 2.0
	return max(ZOOM_MIN, min(ZOOM_MAX, round(v * 4) / 4))


def standardVergroesserung(lupenZoom) -> float:
	"""Die doppelte Vergrößerung der Lupe (3-fach Lupe = 6-fach Kasten), begrenzt."""
	try:
		return zoomBegrenze(2.0 * float(lupenZoom))
	except (TypeError, ValueError):
		return 4.0


def platzBegrenze(wert) -> int:
	try:
		return max(0, min(int(wert), len(PLAETZE) - 1))
	except (TypeError, ValueError):
		return 0


def quelleBreite(quelle) -> int:
	return int(quelle[2]) - int(quelle[0])


def quelleHoehe(quelle) -> int:
	return int(quelle[3]) - int(quelle[1])


def quelleGueltig(quelle) -> bool:
	try:
		l, o, r, u = (int(v) for v in quelle)
	except (TypeError, ValueError):
		return False
	return r - l >= QUELLE_MINDEST and u - o >= QUELLE_MINDEST and max(abs(l), abs(o), abs(r), abs(u)) <= QUELLE_GROSS


def naechsterFreierPlatz(ansichten) -> int:
	"""Erster Platz, den keine eingeschaltete Einfrieransicht belegt; sind alle belegt, der am wenigsten benutzte (der erste davon)."""
	benutzt = [0] * len(PLAETZE)
	for a in ansichten:
		if a.an:
			benutzt[platzBegrenze(a.platz)] += 1
	kleinste = min(benutzt)
	return benutzt.index(kleinste)


def ausgabeGroesse(bildschirmB: int, bildschirmH: int, art: int, anteil: float) -> tuple[int, int]:
	"""Größe der Lupenausgabe in Pixeln: Vollbild (0) und unbekannte Arten der Bildschirm, angedockt links/rechts (1, 2) der Streifen in der Breite,
	oben/unten (3, 4) in der Höhe, Lupenfenster (5) beide Maße mal Anteil, Zeilenlupe (6) volle Breite, Höhe mal Anteil."""
	b, h = max(1, int(bildschirmB)), max(1, int(bildschirmH))
	a = max(0.05, min(1.0, float(anteil)))
	if art in (1, 2):
		return max(1, int(round(b * a))), h
	if art in (3, 4, 6):
		return b, max(1, int(round(h * a)))
	if art == 5:
		return max(1, int(round(b * a))), max(1, int(round(h * a)))
	return b, h


def trennlinie(rahmen: int) -> int:
	"""Dicke der Trennlinie zwischen zwei Zeilen im Kasten (wie in der Maschine: mindestens 2 Pixel, sonst die Rahmendicke)."""
	return max(2, int(rahmen))


def ueberlappung(qb: int, qh: int, zeilen: int) -> int:
	"""Überlappung in Quellpixeln, wenn die Quelle in `zeilen` Stücke geschnitten wird: jedes weitere Stück beginnt so weit vor dem Ende des vorigen, damit ein
	Wort, das an der Naht getrennt würde ("Pun|kt"), im nächsten Stück ganz steht. 0 bei einer Zeile. Die Maschine begrenzt auf Quellbreite / (2 * Zeilen) (lm_setzeEinfrierUeberlappung)."""
	if int(zeilen) <= 1:
		return 0
	return int(max(0.0, min(max(float(UEBERL_MIN), UEBERL_HOEHEN * qh), qb / (UEBERL_ANTEIL * zeilen))))


def stueckBreite(qb: int, qh: int, zeilen: int) -> float:
	"""Breite eines Stücks im Quellbild (Quellpixel), mit Überlappung: (Quellbreite + (n - 1) * Überlappung) / n, wie die Maschine rechnet."""
	n = max(1, int(zeilen))
	return (qb + (n - 1) * ueberlappung(qb, qh, n)) / n


def _zoomEinZeile(qb: int, qh: int, z: float, r: int, ausB: int, ausH: int) -> float:
	"""Vergrößerung bei einer Zeile: Quelle mal Vergrößerung, aber höchstens 45 % der Ausgabe in Breite und Höhe (das Seitenverhältnis bleibt); bei breiter Quelle
	darf der Kasten breiter werden, bis er die halbe Wunschvergrößerung erreicht (Statuszeile, Textzeile: am echten Bildschirm gesehen 1,4-fach bei Lupe 4-fach)."""
	maxB, maxH = max(2.0, GROESSE_MAX_ANTEIL * ausB), max(2.0, GROESSE_MAX_ANTEIL * ausH)
	gewuenscht = z
	if qb * z + 2 * r > maxB or qh * z + 2 * r > maxH:
		z = max(0.05, min((maxB - 2 * r) / qb, (maxH - 2 * r) / qh))
		ziel = gewuenscht / 2.0
		if z < ziel:
			maxBWeit = max(2.0, BREITE_WEIT_ANTEIL * ausB)
			z = max(z, min(ziel, (maxBWeit - 2 * r) / qb, (maxH - 2 * r) / qh))
	return z


def _zoomZeilen(qb: int, qh: int, n: int, wunsch: float, r: int, ausB: int, ausH: int, breitAnteil: float = GROESSE_MAX_ANTEIL) -> float:
	"""Größte Vergrößerung (höchstens `wunsch`), wenn die Quelle in n Stücke geschnitten wird: ein Stück ist qb/n breit, der Kasten höchstens 45 % der Ausgabe
	breit, und die n Stücke samt Trennlinien höchstens 45 % hoch. breitAnteil: so breit darf der Kasten mit Zeilen werden (Kontextansicht: 95 %, Runde 48)."""
	maxB, maxH = max(2.0, breitAnteil * ausB), max(2.0, GROESSE_MAX_ANTEIL * ausH)
	return max(0.05, min(wunsch, (maxB - 2 * r) / stueckBreite(qb, qh, n), (maxH - 2 * r - (n - 1) * trennlinie(r)) / (n * qh)))


def kastenLayout(quelle, vergroesserung, ausB: int, ausH: int, rahmen: int = RAHMEN_STANDARD, zeilenMax: int = ZEILEN_MAX,
		breitAnteil: float = GROESSE_MAX_ANTEIL) -> tuple[int, int, float, int]:
	"""(Breite, Höhe, tatsächliche Vergrößerung, Zeilen) des Kastens samt Rahmen. Eine Zeile: Quelle mal Vergrößerung, aber höchstens 45 % der Ausgabe
	in Breite und Höhe (dann wird die Vergrößerung kleiner, das Seitenverhältnis bleibt).
	Zeilenumbruch: ist die Quelle viel breiter als hoch und reicht eine Zeile für die Wunschvergrößerung nicht, wird sie in n gleich breite Stücke geschnitten, die im
	Kasten untereinander stehen. Gewählt wird die kleinste Zeilenzahl, die die Wunschvergrößerung erreicht, sonst die mit der größten erreichbaren Vergrößerung (bei
	Gleichstand die kleinere Zahl) - aber nur, wenn das die Vergrößerung deutlich (ZEILEN_GEWINN) über die einzeilige hebt. zeilenMax 1 = nie umbrechen (alte Maschine)."""
	qb, qh = max(1, quelleBreite(quelle)), max(1, quelleHoehe(quelle))
	wunsch = zoomBegrenze(vergroesserung)
	r = max(0, int(rahmen))
	z1 = _zoomEinZeile(qb, qh, wunsch, r, ausB, ausH)
	n, z = 1, z1
	if int(zeilenMax) > 1 and qb >= ZEILEN_FLACH * qh and z1 < wunsch - 0.01:
		beste, besteZoom = 1, z1
		for k in range(2, min(int(zeilenMax), ZEILEN_MAX) + 1):
			if qb / k < max(QUELLE_MINDEST, 2 * qh):
				break  # ein Stück wäre schmaler als doppelt so breit wie hoch: kein Gewinn mehr
			zk = _zoomZeilen(qb, qh, k, wunsch, r, ausB, ausH, breitAnteil)
			if zk >= wunsch - 0.01:
				beste, besteZoom = k, zk
				break
			if zk > besteZoom * 1.01:
				beste, besteZoom = k, zk
		if beste > 1 and besteZoom >= z1 * ZEILEN_GEWINN:
			n, z = beste, besteZoom
	breite = stueckBreite(qb, qh, n) * z + 2 * r
	hoehe = n * qh * z + (n - 1) * trennlinie(r) + 2 * r
	return int(round(breite)), int(round(hoehe)), z, n


def kastenGroesse(quelle, vergroesserung, ausB: int, ausH: int, rahmen: int = RAHMEN_STANDARD, zeilenMax: int = ZEILEN_MAX) -> tuple[int, int, float]:
	"""(Breite, Höhe, tatsächliche Vergrößerung) des Kastens samt Rahmen; siehe kastenLayout (dort auch die Zeilenzahl)."""
	return kastenLayout(quelle, vergroesserung, ausB, ausH, rahmen, zeilenMax)[:3]


def zielLayout(quelle, vergroesserung, platz: int, ausB: int, ausH: int, rahmen: int = RAHMEN_STANDARD, rand: int = RAND_PX, zeilenMax: int = ZEILEN_MAX,
		breitAnteil: float = GROESSE_MAX_ANTEIL):
	"""((links, oben, rechts, unten) als Anteil 0..1 der Ausgabe, tatsächliche Vergrößerung, Zeilen) für den Kasten an diesem Platz."""
	w, h, z, zeilen = kastenLayout(quelle, vergroesserung, ausB, ausH, rahmen, zeilenMax, breitAnteil)
	w, h = min(w, ausB), min(h, ausH)
	p = platzBegrenze(platz)
	rechts, links, mitte = ausB - w - rand, rand, (ausB - w) // 2
	oben, unten = rand, ausH - h - rand
	x, y = {0: (rechts, oben), 1: (links, oben), 2: (rechts, unten), 3: (links, unten), 4: (mitte, oben), 5: (mitte, unten)}[p]
	x, y = max(0, min(x, ausB - w)), max(0, min(y, ausH - h))
	return (x / ausB, y / ausH, (x + w) / ausB, (y + h) / ausH), z, zeilen


def zielAnteile(quelle, vergroesserung, platz: int, ausB: int, ausH: int, rahmen: int = RAHMEN_STANDARD, rand: int = RAND_PX, zeilenMax: int = ZEILEN_MAX):
	"""((links, oben, rechts, unten) als Anteil 0..1 der Ausgabe, tatsächliche Vergrößerung) für den Kasten an diesem Platz (ohne die Zeilenzahl: siehe zielLayout)."""
	ziel, z, _zeilen = zielLayout(quelle, vergroesserung, platz, ausB, ausH, rahmen, rand, zeilenMax)
	return ziel, z


def beschreibung(a: Ansicht, nr: int) -> str:
	"""Eine Zeile für die Liste: "1: 300 mal 80 Pixel, 4-fach, Ecke oben rechts, live, an"."""
	z = zahlText(zoomBegrenze(a.vergroesserung))
	return _("{nr}: {breite} mal {hoehe} Pixel, {zoom}-fach, {platz}, {art}, {zustand}").format(
		nr=nr, breite=quelleBreite(a.quelle), hoehe=quelleHoehe(a.quelle), zoom=z, platz=_(PLAETZE[platzBegrenze(a.platz)]),
		art=_("Standbild") if a.standbild else _("live"), zustand=_("an") if a.an else _("aus"))


def zahlText(wert: float) -> str:
	"""4.0 -> "4", 1.5 -> "1,5"."""
	return f"{wert:.2f}".rstrip("0").rstrip(".").replace(".", ",")


def anlegenAnsage(nr: int, a: Ansicht, zEff: float, zeilen: int = 1) -> str:
	text = _("Einfrieransicht {nr} angelegt: {breite} mal {hoehe} Pixel, {zoom}-fach, {platz}.").format(
		nr=nr, breite=quelleBreite(a.quelle), hoehe=quelleHoehe(a.quelle), zoom=zahlText(zEff), platz=_(PLAETZE[platzBegrenze(a.platz)]))
	if zeilen > 1:
		text += " " + _("Der breite Bereich steht in {zeilen} Zeilen untereinander, jede beginnt mit einem Stück der Zeile darüber.").format(zeilen=zeilen)
	if abs(zEff - zoomBegrenze(a.vergroesserung)) > 0.01:
		text += " " + _("Die Vergrößerung ist kleiner als gewünscht, weil der Kasten sonst nicht in die Lupe passt.")
	return text + " " + _("Umschalt+F schaltet alle Einfrieransichten aus.")


def ausAktion(ansichten, letzteAus, jetzt: float, fenster: float = AUS_FENSTER_S):
	"""Taste Umschalt+F. Gibt (neue Liste, Aktion, Zeitpunkt für das nächste Mal) zurück; Aktion:
	"leer" (keine Einfrieransicht), "aus" (alle ausgeschaltet), "schonAus" (waren schon alle aus), "loeschen" (zweiter Druck innerhalb von `fenster` Sekunden: Liste leer)."""
	liste = list(ansichten)
	if not liste:
		return [], "leer", None
	if letzteAus is not None and 0 <= jetzt - letzteAus <= fenster:
		return [], "loeschen", None
	if any(a.an for a in liste):
		return [a._replace(an=False) for a in liste], "aus", jetzt
	return liste, "schonAus", jetzt


def ausAnsage(aktion: str) -> str:
	return {
		"leer": _("Es ist keine Einfrieransicht angelegt. Strg+F in der Schicht legt eine an."),
		"aus": _("Alle Einfrieransichten aus. Noch einmal Umschalt+F löscht die Liste."),
		"schonAus": _("Die Einfrieransichten sind schon aus. Noch einmal Umschalt+F löscht die Liste."),
		"loeschen": _("Liste der Einfrieransichten gelöscht."),
	}[aktion]


def _zahl(wert):
	if isinstance(wert, bool) or not isinstance(wert, (int, float)):
		raise ValueError("keine Zahl")
	return wert


def pruefeAnsicht(d) -> Ansicht:
	"""Eine Einfrieransicht aus einem Wörterbuch (aus JSON); wirft ValueError mit einem deutschen Text, wenn sie nicht brauchbar ist."""
	if not isinstance(d, dict):
		raise ValueError(_("Eintrag ist keine Einfrieransicht"))
	q = d.get("quelle")
	try:
		if not isinstance(q, (list, tuple)) or len(q) != 4:
			raise ValueError
		quelle = tuple(int(_zahl(v)) for v in q)
	except ValueError:
		raise ValueError(_("Einfrieransicht: Quelle fehlt oder besteht nicht aus vier Zahlen")) from None
	if not quelleGueltig(quelle):
		raise ValueError(_("Einfrieransicht: Quelle zu klein oder unsinnig"))
	try:
		z = zoomBegrenze(_zahl(d.get("vergroesserung", 2.0)))
	except ValueError:
		z = 2.0
	return Ansicht(quelle, z, platzBegrenze(d.get("platz", 0)), bool(d.get("standbild", False)), bool(d.get("an", True)))


def pruefeDaten(daten):
	"""Ganze Datei prüfen. Gibt (Liste der brauchbaren Einfrieransichten, Hinweise auf Verworfenes) zurück; wirft nie."""
	hinweise: list[str] = []
	if not isinstance(daten, dict):
		return [], [_("Die Datei hat nicht die erwartete Form")]
	roh = daten.get("ansichten")
	if not isinstance(roh, list):
		return [], [_("In der Datei fehlt die Liste der Einfrieransichten")]
	liste: list[Ansicht] = []
	for eintrag in roh:
		try:
			a = pruefeAnsicht(eintrag)
		except ValueError as e:
			hinweise.append(str(e))
			continue
		if len(liste) >= ANSICHTEN_MAX:
			hinweise.append(_("Mehr als {anzahl} Einfrieransichten, der Rest wird ignoriert").format(anzahl=ANSICHTEN_MAX))
			break
		liste.append(a)
	return liste, hinweise


def zuDaten(liste) -> dict:
	return {"version": VERSION, "ansichten": [
		{"quelle": list(a.quelle), "vergroesserung": a.vergroesserung, "platz": a.platz, "standbild": a.standbild, "an": a.an} for a in liste]}


def ladeText(text: str):
	try:
		daten = json.loads(text)
	except (ValueError, TypeError):
		return [], [_("Die Datei ist kein gültiges JSON")]
	return pruefeDaten(daten)


def textVon(liste) -> str:
	return json.dumps(zuDaten(liste), ensure_ascii=False, indent=1)


def lade(pfad: str):
	"""Einfrieransichten aus der Datei; fehlt sie, gibt es eine leere Liste ohne Hinweis."""
	try:
		with open(pfad, "r", encoding="utf-8-sig") as f:
			return ladeText(f.read())
	except FileNotFoundError:
		return [], []
	except (OSError, ValueError):
		return [], [_("Die Datei der Einfrieransichten ist nicht lesbar")]


def speichere(pfad: str, liste) -> bool:
	"""Schreibt erst in eine Nebendatei und ersetzt dann die richtige (so bleibt bei einem Absturz die alte Datei heil)."""
	if not darfSchreiben():  # Secure Mode: nichts auf die Platte
		return False
	tmp = pfad + ".tmp"
	try:
		os.makedirs(os.path.dirname(pfad), exist_ok=True)
		with open(tmp, "w", encoding="utf-8", newline="\n") as f:
			f.write(textVon(liste))
		os.replace(tmp, pfad)
		return True
	except OSError:
		return False


def _mitUebernahme(ordner: str) -> str:
	if umbenennung is None:
		return os.path.join(ordner, DATEI_NAME)
	return umbenennung.neuOderAlt(os.path.join(ordner, DATEI_NAME), os.path.join(ordner, DATEI_NAME_ALT))


def einfrierPfad() -> str:
	"""%APPDATA%\\nvda\\nvZoom-einfrieren.json - bei portablem NVDA der Konfigurationsordner des laufenden NVDA (wie die Zonen)."""
	try:
		import globalVars

		ordner = globalVars.appArgs.configPath
		if ordner:
			return _mitUebernahme(ordner)
	except Exception:
		pass
	basis = os.environ.get("APPDATA") or os.path.expanduser("~")
	return _mitUebernahme(os.path.join(basis, "nvda"))


# ---------- Anbindung an die Maschine ----------


def bindeDll(dll) -> None:
	"""Setzt die Prototypen der Einfrier-Funktionen (aus _ladeDll in __init__.py). Fehlen sie, steht dll.einfrierVerfuegbar auf False."""
	import ctypes

	try:
		dll.lm_setzeEinfrierAnsicht.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int,
			ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_float, ctypes.c_int]
		dll.lm_setzeEinfrierAnsicht.restype = ctypes.c_int
		dll.lm_setzeEinfrierAussehen.argtypes = [ctypes.c_uint32, ctypes.c_int]
		dll.lm_setzeEinfrierAussehen.restype = None
		dll.lm_holeEinfrierAnsicht.argtypes = [ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int32), ctypes.POINTER(ctypes.c_float),
			ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int32), ctypes.POINTER(ctypes.c_float)]
		dll.lm_holeEinfrierAnsicht.restype = ctypes.c_int
		dll.einfrierVerfuegbar = True
	except AttributeError:
		dll.einfrierVerfuegbar = False
		try:
			from logHandler import log

			log.info("NVZoom: Die DLL kennt die Einfrieransichten nicht (zu alt)")
		except Exception:
			pass

	try:  # Überlappung der Zeilen (neuere Maschine): fehlt sie, wird glatt geschnitten wie bisher
		dll.lm_setzeEinfrierUeberlappung.argtypes = [ctypes.c_int, ctypes.c_int]
		dll.lm_setzeEinfrierUeberlappung.restype = ctypes.c_int
		dll.einfrierUeberlVerfuegbar = True
	except AttributeError:
		dll.einfrierUeberlVerfuegbar = False
	try:  # Zeilenumbruch (neuere Maschine): fehlt er, bleibt alles wie bisher (eine Zeile)
		dll.lm_setzeEinfrierZeilen.argtypes = [ctypes.c_int, ctypes.c_int]
		dll.lm_setzeEinfrierZeilen.restype = ctypes.c_int
		dll.lm_holeEinfrierZeilen.argtypes = [ctypes.c_int]
		dll.lm_holeEinfrierZeilen.restype = ctypes.c_int
		dll.einfrierZeilenVerfuegbar = True
	except AttributeError:
		dll.einfrierZeilenVerfuegbar = False


def zeilenMaxFuer(dll) -> int:
	"""So viele Zeilen darf der Kasten höchstens umbrechen: ZEILEN_MAX, mit einer alten Maschine ohne lm_setzeEinfrierZeilen 1 (wie bisher)."""
	return ZEILEN_MAX if dll is not None and getattr(dll, "einfrierZeilenVerfuegbar", False) is True else 1


def _log():
	from logHandler import log

	return log


# ---------- Mixin für GlobalPlugin ----------


class EinfrierenMixin:
	"""Wird in GlobalPlugin eingemischt: braucht self._dll, self._einstellungen, self._laeuft(), self._meldeFehlendeDll(), self._teilungArt(),
	self._etappeBVerfuegbar() und self._bildschirmVon()."""

	def _einfrierInit(self) -> None:
		import gui
		import wx

		self._einfrierPfadWert = getattr(self, "_einfrierPfadVorgabe", None) or einfrierPfad()  # (die Vorgabe gibt es nur in den Prüfungen)
		self._einfrierListe: list[Ansicht] = []
		self._einfrierHinweise: list[str] = []
		self._einfrierAusZeit = None
		self._einfrierSignatur = None
		self._einfrierPruefung = 0.0
		self._einfrierDialog = None
		self._einfrierLaden()

	def _einfrierAufraeumen(self) -> None:
		import gui

		try:
			if self._einfrierDialog is not None:
				self._einfrierDialog.Destroy()
		except Exception:
			pass
		self._einfrierDialog = None
		try:  # die Kästen verschwinden mit der Lupe; bei weiterlaufender Maschine (Add-on wird nur neu geladen) alle aus
			if self._einfrierVerfuegbar():
				for i in range(ANSICHTEN_MAX):
					self._dll.lm_setzeEinfrierAnsicht(i, 0, 0, 0, 0, 0, 0.0, 0.0, 0.0, 0.0, 0)
		except Exception:
			pass

	# --- Datei ---

	def _einfrierLaden(self) -> None:
		self._einfrierListe, self._einfrierHinweise = lade(self._einfrierPfadWert)
		for h in self._einfrierHinweise:
			_log().warning(f"NVZoom: Einfrieransichten: {h}")

	def _einfrierSpeichern(self) -> bool:
		"""Liste speichern und auf die Maschine anwenden."""
		ok = speichere(self._einfrierPfadWert, self._einfrierListe)
		self._wendeEinfrierenAn()
		return ok

	# --- Maschine ---

	def _einfrierMax(self) -> int:
		"""Höchstzahl eigener Einfrieransichten: drei, solange die Kontextansicht (kontext.py) den vierten Kasten belegt."""
		try:
			belegt = bool(self._kontextBelegt())
		except Exception:
			belegt = False
		return ansichtenMax(belegt)

	def _einfrierVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "einfrierVerfuegbar", False))

	def _einfrierArtAnteil(self) -> tuple[int, float]:
		"""Ansichtsart und Anteil der Lupe wie in _setzeAnsicht (Teilung hat Vorrang)."""
		from . import logik

		einst = self._einstellungen
		teilung = self._teilungArt()
		if teilung > 0:
			return teilung, logik.teilungAnteil(einst["teilungAnteil"])
		art = logik.ansichtArt(einst["ansicht"], self._etappeBVerfuegbar())
		return art, logik.ansichtAnteil(einst["ansichtAnteil"], art)

	def _einfrierBildschirm(self, quelle) -> tuple[int, int]:
		"""Breite und Höhe des Bildschirms, auf dem die Quelle liegt (sonst des Hauptbildschirms)."""
		import ctypes

		try:
			bs = self._bildschirmVon((int(quelle[0]) + int(quelle[2])) // 2, (int(quelle[1]) + int(quelle[3])) // 2)
		except Exception:
			bs = None
		if bs:
			return int(bs[2] - bs[0]), int(bs[3] - bs[1])
		g = ctypes.windll.user32.GetSystemMetrics
		return max(1, g(0)), max(1, g(1))

	def _einfrierRahmen(self) -> tuple[int, int]:
		"""(Farbe 0xRRGGBB wie der Fokus-Rahmen, Dicke 2 bis 6)."""
		from . import logik

		einst = self._einstellungen
		return logik.fokusFarbeWert(str(einst["markierungFarbe"])) & 0xFFFFFF, max(2, min(8, logik.rahmenDickeWirksam(einst)))

	def _einfrierZeilenMax(self) -> int:
		return zeilenMaxFuer(self._dll)

	def _setzeEinfrierZeilen(self, nr: int, zeilen: int, quelle=None) -> None:
		"""Zeilenumbruch eines Kastens an die Maschine (nur wenn sie ihn kennt; vor lm_setzeEinfrierAnsicht, damit das erste Bild schon stimmt).
		Mit quelle auch die Überlappung der Zeilen (damit ein an der Naht getrenntes Wort im nächsten Stück ganz steht)."""
		if self._einfrierZeilenMax() > 1:
			self._dll.lm_setzeEinfrierZeilen(int(nr), int(zeilen))
			if getattr(self._dll, "einfrierUeberlVerfuegbar", False) is True:
				ue = ueberlappung(quelleBreite(quelle), quelleHoehe(quelle), int(zeilen)) if quelle is not None else 0
				self._dll.lm_setzeEinfrierUeberlappung(int(nr), ue)

	def _einfrierZiel(self, a: Ansicht, art: int, anteil: float, dicke: int):
		"""((Ziel, Vergrößerung, Zeilen), (Bildschirmbreite, -höhe, Ausgabebreite, -höhe))."""
		bB, bH = self._einfrierBildschirm(a.quelle)
		ausB, ausH = ausgabeGroesse(bB, bH, art, anteil)
		return zielLayout(a.quelle, a.vergroesserung, a.platz, ausB, ausH, dicke, RAND_PX, self._einfrierZeilenMax()), (bB, bH, ausB, ausH)

	def _wendeEinfrierenAn(self) -> None:
		"""Schickt die Liste an die Maschine (Start der Lupe, Profilwechsel, Änderung der Liste, andere Ansichtsart). Ohne laufende Lupe passiert nichts."""
		if not self._einfrierVerfuegbar() or not self._laeuft():
			return
		try:
			farbe, dicke = self._einfrierRahmen()
			self._dll.lm_setzeEinfrierAussehen(farbe, dicke)
			art, anteil = self._einfrierArtAnteil()
			grenze = self._einfrierMax()
			signatur = [art, round(anteil, 4), farbe, dicke, grenze]
			for i in range(grenze):
				if i < len(self._einfrierListe) and self._einfrierListe[i].an:
					a = self._einfrierListe[i]
					(ziel, z, zeilen), groessen = self._einfrierZiel(a, art, anteil, dicke)
					self._setzeEinfrierZeilen(i, zeilen, a.quelle)
					self._dll.lm_setzeEinfrierAnsicht(i, 1, *(int(v) for v in a.quelle), *ziel, 1 if a.standbild else 0)
					signatur.append((groessen, a))
				else:
					self._dll.lm_setzeEinfrierAnsicht(i, 0, 0, 0, 0, 0, 0.0, 0.0, 0.0, 0.0, 0)
			self._einfrierSignatur = signatur
		except Exception:
			_log().error("NVZoom: Einfrieransichten nicht an die Lupe geschickt", exc_info=True)

	def _einfrierTakt(self) -> None:
		"""Aus dem Takt der Lupe (alle halbe Sekunde nachsehen): hat sich die Ansichtsart, der Anteil oder die Bildschirmgröße geändert, wandern die Kästen mit."""
		if not self._einfrierListe or not self._einfrierVerfuegbar():
			return
		jetzt = time.monotonic()
		if jetzt - self._einfrierPruefung < 0.5:
			return
		self._einfrierPruefung = jetzt
		try:
			farbe, dicke = self._einfrierRahmen()
			art, anteil = self._einfrierArtAnteil()
			grenze = self._einfrierMax()
			signatur = [art, round(anteil, 4), farbe, dicke, grenze]
			for i in range(grenze):
				if i < len(self._einfrierListe) and self._einfrierListe[i].an:
					a = self._einfrierListe[i]
					bB, bH = self._einfrierBildschirm(a.quelle)
					ausB, ausH = ausgabeGroesse(bB, bH, art, anteil)
					signatur.append(((bB, bH, ausB, ausH), a))
			if signatur != self._einfrierSignatur:
				self._wendeEinfrierenAn()
		except Exception:
			_log().debugWarning("NVZoom: Einfrieransichten nicht nachgeführt", exc_info=True)

	def _einfrierMaschinenStand(self) -> list:
		"""Was die Maschine gerade für jeden der vier Plätze weiß (für den Testhelfer und die Fehlersuche)."""
		import ctypes

		if not self._einfrierVerfuegbar():
			return []
		aus = []
		for i in range(ANSICHTEN_MAX):
			an, st, zoom = ctypes.c_int(), ctypes.c_int(), ctypes.c_float()
			q, k, z = (ctypes.c_int32 * 4)(), (ctypes.c_int32 * 4)(), (ctypes.c_float * 4)()
			gezeigt = self._dll.lm_holeEinfrierAnsicht(i, ctypes.byref(an), q, z, ctypes.byref(st), k, ctypes.byref(zoom))
			zeilen = self._dll.lm_holeEinfrierZeilen(i) if self._einfrierZeilenMax() > 1 else 1
			aus.append({"nr": i, "an": an.value, "gezeigt": gezeigt, "quelle": list(q), "ziel": [round(v, 4) for v in z], "standbild": st.value,
				"kasten": list(k), "zoom": round(zoom.value, 3), "zeilen": zeilen})
		return aus

	# --- Anlegen ---

	def _einfrierSicher(self, funktion, *args) -> None:
		import ui

		try:
			funktion(*args)
		except Exception:
			_log().error(f"NVZoom: Einfrieransicht {getattr(funktion, '__name__', funktion)} schlug fehl", exc_info=True)
			ui.message(_("Das hat nicht geklappt. Siehe NVDA-Protokoll."))

	def _einfrierPruefeBereit(self) -> bool:
		import ui

		if self._dll is None:
			self._meldeFehlendeDll()
			return False
		if not self._einfrierVerfuegbar():
			ui.message(_("Die Einfrieransichten brauchen eine neuere Lupenmaschine"))
			return False
		return True

	def _einfrierAnlegen(self, rect, vergroesserung=None, platz=None, standbild: bool = False) -> int:
		"""Legt aus einem gewählten Rechteck eine Einfrieransicht an und sagt sie an. Gibt die Nummer (1 bis 4) zurück, 0 bei einem Fehler."""
		import ui

		if len(self._einfrierListe) >= self._einfrierMax():
			ui.message(maxAnsage(self._einfrierMax()))
			return 0
		quelle = tuple(int(v) for v in rect)
		if not quelleGueltig(quelle):
			ui.message(_("Der Bereich ist zu klein. Er muss mindestens {breite} mal {hoehe} Pixel groß sein.").format(breite=QUELLE_MINDEST, hoehe=QUELLE_MINDEST))
			return 0
		zoom = standardVergroesserung(self._einstellungen["zoom"]) if vergroesserung is None else zoomBegrenze(vergroesserung)
		p = naechsterFreierPlatz(self._einfrierListe) if platz is None else platzBegrenze(platz)
		a = Ansicht(quelle, zoom, p, bool(standbild), True)
		self._einfrierListe.append(a)
		nr = len(self._einfrierListe)
		ok = self._einfrierSpeichern()
		try:
			farbe, dicke = self._einfrierRahmen()
			art, anteil = self._einfrierArtAnteil()
			(ziel, zEff, zeilen), _g = self._einfrierZiel(a, art, anteil, dicke)
		except Exception:
			zEff, zeilen = zoom, 1
		text = anlegenAnsage(nr, a, zEff, zeilen)
		if not ok:
			text += " " + _("Achtung: Die Liste konnte nicht gespeichert werden.")
		if not self._laeuft():
			text += " " + _("Die Lupe ist aus; die Einfrieransicht erscheint, sobald sie an ist.")
		ui.message(text)
		return nr

	def script_einfrierAnsichtNeu(self, gesture) -> None:
		"""Schicht, Strg+F: Bereich wählen, daraus wird eine neue Einfrieransicht."""
		import wx

		wx.CallAfter(self._einfrierSicher, self._einfrierNeu)

	def _einfrierNeu(self) -> None:
		import ui

		from . import sprichwerkzeug

		if not self._einfrierPruefeBereit():
			return
		if len(self._einfrierListe) >= self._einfrierMax():
			ui.message(maxAnsage(self._einfrierMax()))
			return

		def beiFertig(r):
			if r is None:
				ui.message(_("Abgebrochen"))
				return
			self._einfrierSicher(self._einfrierAnlegen, r)

		if not sprichwerkzeug.waehleBereich(beiFertig, _("NVZoom Einfrieransicht anlegen"), _(NEU_ANLEITUNG)):
			ui.message(_("Die Bereichswahl ist schon offen"))

	def script_einfrierAnsichtenAus(self, gesture) -> None:
		"""Schicht, Umschalt+F: alle Einfrieransichten aus; zweimal hintereinander löscht die Liste."""
		import ui

		if not self._einfrierPruefeBereit():
			return
		liste, aktion, merk = ausAktion(self._einfrierListe, self._einfrierAusZeit, time.monotonic())
		self._einfrierAusZeit = merk
		if aktion in ("aus", "loeschen"):
			self._einfrierListe = liste
			self._einfrierSpeichern()
		ui.message(ausAnsage(aktion))

	# --- Verwalten (Menü Werkzeuge) ---

	def _einfrierVerwalten(self) -> None:
		"""Alte Einstiegsfunktion (Menü, Bedienfenster-Kachel): öffnet "NVZoom verwalten" auf dem Reiter Einfrieransichten."""
		self._verwaltenOeffnen("einfrieransichten")


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	import tempfile

	q = (100, 50, 400, 130)  # 300 x 80
	# Vergrößerung
	assert zoomBegrenze(2) == 2.0 and zoomBegrenze(0.2) == 1.0 and zoomBegrenze(99) == 16.0 and zoomBegrenze("x") == 2.0 and zoomBegrenze(None) == 2.0 and zoomBegrenze(float("nan")) == 2.0
	assert zoomBegrenze(3.1) == 3.0 and zoomBegrenze(3.2) == 3.25
	assert standardVergroesserung(3) == 6.0 and standardVergroesserung(1) == 2.0 and standardVergroesserung(40) == 16.0 and standardVergroesserung("?") == 4.0, "doppelte Lupenvergrößerung"
	assert zahlText(4.0) == "4" and zahlText(1.5) == "1,5" and zahlText(2.25) == "2,25"
	# Quelle
	assert quelleGueltig(q) and not quelleGueltig((0, 0, 7, 100)) and not quelleGueltig((0, 0, 100, 7)) and not quelleGueltig((0, 0, 10 ** 6, 100)) and not quelleGueltig(None) and not quelleGueltig("abcd")
	assert quelleBreite(q) == 300 and quelleHoehe(q) == 80
	# Ausgabegröße je Ansichtsart (4K)
	assert ausgabeGroesse(3840, 2160, 0, 0.5) == (3840, 2160) and ausgabeGroesse(3840, 2160, 1, 0.5) == (1920, 2160) and ausgabeGroesse(3840, 2160, 2, 0.4) == (1536, 2160)
	assert ausgabeGroesse(3840, 2160, 3, 0.5) == (3840, 1080) and ausgabeGroesse(3840, 2160, 4, 0.25) == (3840, 540)
	assert ausgabeGroesse(3840, 2160, 5, 0.5) == (1920, 1080) and ausgabeGroesse(3840, 2160, 6, 0.1) == (3840, 216) and ausgabeGroesse(3840, 2160, 99, 0.5) == (3840, 2160)
	assert ausgabeGroesse(0, 0, 0, 0.5) == (1, 1), "nie null"
	# Kastengröße: Quelle mal Vergrößerung plus Rahmen, höchstens 45 % der Ausgabe
	assert kastenGroesse(q, 4, 3840, 2160, 3) == (1206, 326, 4.0)
	w, h, z = kastenGroesse(q, 16, 3840, 2160, 3)
	assert z == 8.0 and w <= 0.95 * 3840 + 1 and h <= 0.45 * 2160 + 1 and abs(w / h - (300 * z + 6) / (80 * z + 6)) < 0.02, (w, h, z)
	w, h, z = kastenGroesse(q, 8, 3840, 2160, 3)
	assert abs(z - (0.45 * 3840 - 6) / 300) < 0.002 and w <= 0.45 * 3840 + 1, "Gegenprobe: reicht die 45-%-Breite für die halbe Wunschvergrößerung, bleibt es dabei"
	w, h, z = kastenGroesse((1000, 95, 2200, 215), 8, 3840, 2160, 3)
	assert abs(z - (0.95 * 3840 - 6) / 1200) < 0.002 and z > 3.0, ("breite Textzeile wie am echten Bildschirm (vorher 1,4-fach): so breit wie möglich", w, z)
	w, h, z = kastenGroesse((0, 0, 1000, 1000), 2, 3840, 2160, 3)
	assert h <= 0.45 * 2160 + 1 and w <= 0.45 * 3840 + 1 and abs(z - (0.45 * 2160 - 6) / 1000) < 0.002, "hohe Quelle: die Höhe begrenzt"
	assert kastenGroesse(q, 4, 200, 100, 3)[0] <= 191, "kleine Ausgabe (Zeilenlupe): der Kasten passt hinein (bis 95 % breit)"
	# Zeilenumbruch: breite, flache Quelle (Statuszeile 1500 x 40, 8-fach gewünscht, 4K)
	breit = (0, 2000, 1500, 2040)
	w1, h1, z1, n1 = kastenLayout(breit, 8, 3840, 2160, 3, 1)
	assert n1 == 1 and 2.4 < z1 < 2.45 and (w1, h1, z1)[:2] == kastenGroesse(breit, 8, 3840, 2160, 3, 1)[:2], ("ohne Umbruch wie bisher ~2,4-fach", z1)
	wU, hU, zU, nU = kastenLayout(breit, 8, 3840, 2160, 3)
	assert nU >= 2 and zU > 1.5 * z1 and zU > 4.5, ("Umbruch hebt die Vergrößerung deutlich", wU, hU, zU, nU)
	assert wU <= 0.45 * 3840 + 1 and hU <= 0.45 * 2160 + 1, "Kasten bleibt höchstens 45 % breit und hoch"
	assert abs(wU - (stueckBreite(1500, 40, nU) * zU + 6)) <= 1 and abs(hU - (nU * 40 * zU + (nU - 1) * trennlinie(3) + 6)) <= 1, "Breite = ein Stück, Höhe = alle Stücke plus Trennlinien"
	assert kastenGroesse(breit, 8, 3840, 2160, 3) == (wU, hU, zU), "kastenGroesse folgt dem Umbruch"
	w, h, z, n = kastenLayout((0, 2000, 1000, 2040), 1.5, 3840, 2160, 3)
	assert n == 1 and z == 1.5, ("Gegenprobe: reicht eine Zeile für die Wunschvergrößerung, wird nicht umbrochen", z, n)
	w, h, z, n = kastenLayout((0, 0, 1500, 600), 2, 3840, 2160, 3)
	assert n == 1 and 1.14 < z < 1.16, ("Gegenprobe: nicht flach genug (Seitenverhältnis unter 3 zu 1): eine Zeile", z, n)
	w, h, z, n = kastenLayout((0, 0, 1500, 130), 2, 3840, 2160, 3)
	assert n == 2 and z == 2.0, ("flach, 2-fach gewünscht: zwei Zeilen reichen", z, n)
	w, h, z, n = kastenLayout((0, 0, 200, 100), 4, 3840, 2160, 3)
	assert (w, h, z, n) == (806, 406, 4.0, 1), "kleine Quelle (200 x 100) bleibt unverändert: eine Zeile, volle Vergrößerung"
	w, h, z, n = kastenLayout((0, 0, 200, 100), 16, 3840, 2160, 3)
	assert n == 1, "kleine Quelle, auch bei hohem Wunsch: eine Zeile (nicht flach)"
	assert kastenLayout(q, 16, 3840, 2160, 3)[3] == 1 and kastenLayout((1000, 95, 2200, 215), 8, 3840, 2160, 3)[3] == 1, "wo Umbruch nichts bringt, bleibt es bei einer Zeile"
	# kleinste Zeilenzahl, die den Wunsch erreicht: 1500 x 20, 4-fach -> 2 Zeilen reichen (Stück 750 * 4 = 3000 > 1728: 3 Zeilen: 500 * 4 = 2000 > 1728: 4 Zeilen: 375 * 4 = 1500)
	w, h, z, n = kastenLayout((0, 0, 1500, 20), 4, 3840, 2160, 3)
	assert n == 4 and z == 4.0 and w <= 0.45 * 3840, ("kleinste ausreichende Zeilenzahl", w, h, z, n)
	w, h, z, n = kastenLayout((0, 0, 1500, 40), 8, 3840, 2160, 3, 3)
	assert n <= 3, "zeilenMax begrenzt die Zeilenzahl"
	w, h, z, n = kastenLayout((0, 0, 1500, 40), 8, 200, 100, 3)
	assert w <= 200 and h <= 100 and z > 0, "winzige Ausgabe (Zeilenlupe): der Kasten passt hinein"
	ziel6, z6, n6 = zielLayout(breit, 8, 0, 3840, 2160, 3, 8)
	assert n6 == nU and z6 == zU and abs(ziel6[2] - (3840 - 8) / 3840) < 1e-9 and zielAnteile(breit, 8, 0, 3840, 2160, 3, 8) == (ziel6, z6)
	assert "3 Zeilen" in anlegenAnsage(1, Ansicht(breit, 8.0, 0, False, True), 4.5, 3) and "Zeilen" not in anlegenAnsage(1, Ansicht(breit, 8.0, 0, False, True), 8.0, 1)
	# Überlappung: getrennte Wörter stehen im nächsten Stück ganz; Zoom-Verlust klein
	assert ueberlappung(1500, 40, 1) == 0 and ueberlappung(1500, 40, 2) == 100 and ueberlappung(1500, 10, 2) == 64, "Überlappung: 2,5 Zeilenhöhen, mindestens 64"
	assert ueberlappung(1500, 40, 3) == 83 and ueberlappung(300, 40, 2) == 25 and ueberlappung(1500, 400, 2) == 125, "Überlappung: höchstens ein Sechstel des Stücks"
	assert all(ueberlappung(b, h, n) <= b // (2 * n) for b in (40, 300, 1500, 5000) for h in (8, 40, 400) for n in range(1, 9)), "Überlappung bleibt unter der Grenze der Maschine"
	assert stueckBreite(1500, 40, 2) == 800.0 and stueckBreite(1500, 40, 1) == 1500.0, "Stückbreite mit Überlappung: (1500 + 100) / 2"
	assert abs(stueckBreite(1500, 40, 3) * 3 - (1500 + 2 * 83)) < 1e-9, "n Stücke mit n-1 Nähten decken Quelle plus Überlappungen"
	_n0, _z0 = 2, _zoomZeilen(1500, 40, 2, 99, 3, 3840, 2160)
	assert _z0 * 1500 / 2 < _z0 * stueckBreite(1500, 40, 2) < _z0 * 1500 / 2 * 1.10, "Gegenprobe: die Überlappung kostet bei zwei Zeilen unter 10 % Breite (Vergrößerung)"
	class _Dll:
		pass
	_d = _Dll()
	assert zeilenMaxFuer(_d) == 1 and zeilenMaxFuer(None) == 1, "alte Maschine ohne Zeilenumbruch: eine Zeile"
	_d.einfrierZeilenVerfuegbar = True
	assert zeilenMaxFuer(_d) == ZEILEN_MAX
	print(f"Beispiel Statuszeile 1500 x 40, 8-fach gewünscht, 4K: eine Zeile {z1:.2f}-fach, mit Umbruch {zU:.2f}-fach in {nU} Zeilen (Kasten {wU} x {hU})")
	# Platz: Ecken und Mitte, immer in der Ausgabe
	ziel, z = zielAnteile(q, 4, 0, 3840, 2160, 3, 8)
	assert z == 4.0 and ziel == (( 3840 - 1206 - 8) / 3840, 8 / 2160, (3840 - 8) / 3840, (8 + 326) / 2160), ziel
	ol, _z = zielAnteile(q, 4, 1, 3840, 2160, 3, 8)
	assert ol[0] == 8 / 3840 and ol[1] == 8 / 2160
	ur, _z = zielAnteile(q, 4, 2, 3840, 2160, 3, 8)
	assert abs(ur[2] - (3840 - 8) / 3840) < 1e-9 and abs(ur[3] - (2160 - 8) / 2160) < 1e-9
	ul, _z = zielAnteile(q, 4, 3, 3840, 2160, 3, 8)
	assert ul[0] == 8 / 3840 and abs(ul[3] - (2160 - 8) / 2160) < 1e-9
	mo, _z = zielAnteile(q, 4, 4, 3840, 2160, 3, 8)
	mu, _z = zielAnteile(q, 4, 5, 3840, 2160, 3, 8)
	assert abs((mo[0] + mo[2]) / 2 - 0.5) < 1e-3 and mo[1] == 8 / 2160 and abs((mu[0] + mu[2]) / 2 - 0.5) < 1e-3 and abs(mu[3] - (2160 - 8) / 2160) < 1e-9
	for p in range(len(PLAETZE)):
		for aus in ((3840, 2160), (1920, 1080), (960, 1080), (300, 200), (50, 40)):
			zl, zo, zr, zu = zielAnteile(q, 8, p, aus[0], aus[1], 3, 8)[0]
			assert 0 <= zl < zr <= 1.0000001 and 0 <= zo < zu <= 1.0000001, (p, aus, (zl, zo, zr, zu))
	assert zielAnteile(q, 4, 99, 3840, 2160)[0] == zielAnteile(q, 4, 5, 3840, 2160)[0] and zielAnteile(q, 4, "x", 3840, 2160)[0] == zielAnteile(q, 4, 0, 3840, 2160)[0], "zu großer Platz = letzter, unbrauchbarer = erster"
	# freier Platz: erst oben rechts, dann die anderen Ecken; belegte (nur eingeschaltete) werden übersprungen
	def A(platz, an=True):
		return Ansicht(q, 4.0, platz, False, an)

	assert naechsterFreierPlatz([]) == 0 and naechsterFreierPlatz([A(0)]) == 1 and naechsterFreierPlatz([A(0), A(1)]) == 2 and naechsterFreierPlatz([A(0), A(1), A(2)]) == 3
	assert naechsterFreierPlatz([A(0, False)]) == 0, "ausgeschaltete belegen keinen Platz"
	assert naechsterFreierPlatz([A(p) for p in range(6)]) == 0 and naechsterFreierPlatz([A(p) for p in range(6)] + [A(0)]) == 1, "alle belegt: der am wenigsten benutzte"
	# Kontextansicht belegt den vierten Kasten
	assert ansichtenMax(False) == 4 and ansichtenMax(True) == 3 and KONTEXT_INDEX == ANSICHTEN_MAX - 1
	assert "Kontextansicht" in maxAnsage(3) and "Kontextansicht" not in maxAnsage(4) and "3 Einfrieransichten" in maxAnsage(3)
	# Umschalt+F
	assert ausAktion([], None, 100) == ([], "leer", None)
	l1, akt, merk = ausAktion([A(0), A(1, False)], None, 100)
	assert akt == "aus" and merk == 100 and [a.an for a in l1] == [False, False]
	l2, akt, merk2 = ausAktion(l1, merk, 103)
	assert akt == "loeschen" and l2 == [] and merk2 is None, "zweimal innerhalb von 8 Sekunden = löschen"
	l3, akt, merk3 = ausAktion(l1, merk, 120)
	assert akt == "schonAus" and l3 == l1 and merk3 == 120, "zu spät: nur der Hinweis, dass sie schon aus sind"
	assert ausAktion(l3, merk3, 124)[1] == "loeschen" and ausAktion(l1, None, 5)[1] == "schonAus" and ausAktion([A(0)], 200, 100)[1] == "aus", "Uhr ging zurück: kein Löschen"
	assert all(ausAnsage(a) for a in ("leer", "aus", "schonAus", "loeschen"))
	# Beschreibung
	assert beschreibung(Ansicht(q, 4.0, 0, False, True), 1) == "1: 300 mal 80 Pixel, 4-fach, Ecke oben rechts, live, an"
	assert beschreibung(Ansicht(q, 1.5, 5, True, False), 3) == "3: 300 mal 80 Pixel, 1,5-fach, Mitte unten, Standbild, aus"
	assert "nicht in die Lupe passt" in anlegenAnsage(1, Ansicht(q, 16.0, 0, False, True), 5.0) and "nicht in die Lupe passt" not in anlegenAnsage(1, Ansicht(q, 4.0, 0, False, True), 4.0)
	# Prüfen von JSON
	gut = {"quelle": [10, 20, 310, 120], "vergroesserung": 3, "platz": 2, "standbild": True, "an": False}
	assert pruefeAnsicht(gut) == Ansicht((10, 20, 310, 120), 3.0, 2, True, False)
	assert pruefeAnsicht({"quelle": [10, 20, 310, 120]}) == Ansicht((10, 20, 310, 120), 2.0, 0, False, True), "Standardwerte"
	assert pruefeAnsicht({**gut, "vergroesserung": "x", "platz": 77}) == Ansicht((10, 20, 310, 120), 2.0, 5, True, False), "Unbrauchbares wird begrenzt, nicht abgelehnt"
	for kaputt in (None, 5, [], {}, {"quelle": [1, 2, 3]}, {"quelle": [1, 2, 3, 4, 5]}, {"quelle": "abcd"}, {"quelle": [1, 2, "x", 4]}, {"quelle": [True, 2, 30, 40]},
			{"quelle": [0, 0, 5, 5]}, {"quelle": [0, 0, 10 ** 7, 50]}):
		try:
			pruefeAnsicht(kaputt)
			raise AssertionError(f"hätte abgelehnt werden müssen: {kaputt!r}")
		except ValueError as e:
			assert str(e), kaputt
	liste, hinweise = pruefeDaten({"version": 1, "ansichten": [gut, {"quelle": [1, 2]}, 7, {**gut, "an": True}]})
	assert len(liste) == 2 and len(hinweise) == 2, (liste, hinweise)
	assert pruefeDaten([]) == ([], ["Die Datei hat nicht die erwartete Form"]) and pruefeDaten({"ansichten": 3})[1] == ["In der Datei fehlt die Liste der Einfrieransichten"]
	viele = pruefeDaten({"ansichten": [gut] * (ANSICHTEN_MAX + 3)})
	assert len(viele[0]) == ANSICHTEN_MAX and len(viele[1]) == 1
	assert ladeText("das ist kein json") == ([], ["Die Datei ist kein gültiges JSON"]) and ladeText(None)[0] == []
	# Rundreise Text und Datei
	vier = [Ansicht((1, 2, 300, 200), 2.5, 0, False, True), Ansicht((-1920, 10, -1000, 300), 8.0, 3, True, False)]
	assert ladeText(textVon(vier)) == (vier, [])
	with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(__file__))) as ordner:
		pfad = os.path.join(ordner, "unter", DATEI_NAME)
		assert lade(pfad) == ([], []), "fehlende Datei ist kein Fehler"
		assert speichere(pfad, vier) and lade(pfad) == (vier, []) and not os.path.exists(pfad + ".tmp")
		assert speichere(pfad, []) and lade(pfad) == ([], [])
		with open(pfad, "wb") as f:
			f.write(b"\xef\xbb\xbf" + textVon(vier).encode("utf-8"))  # mit BOM (Notepad)
		assert lade(pfad) == (vier, [])
		with open(pfad, "wb") as f:
			f.write(b"\xff\xfe\x00")
		assert lade(pfad)[0] == []
	assert einfrierPfad().endswith(DATEI_NAME)
	print("einfrieren.py: alle Prüfungen bestanden")
