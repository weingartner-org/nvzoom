# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Übernahme von der alten Benennung "Freie Lupe" (Add-on-Name freieLupe) auf NVZoom (nvZoom)
#
# Was früher freieLupe hieß und jetzt nvZoom heißt:
#   - Konfigurationsabschnitt [freieLupe] in nvda.ini und in den Konfigurationsprofilen -> [nvZoom]   (uebernehmeKonfiguration)
#   - Datenordner %LOCALAPPDATA%\FreieLupe (Belegbilder, Shader-Zwischenspeicher, zustand.json) -> %LOCALAPPDATA%\NVZoom   (datenOrdner)
#   - Dateien freieLupe-zonen.json / freieLupe-einfrieren.json im NVDA-Konfigurationsordner -> nvZoom-...   (neuOderAlt)
#   - das alte Add-on freieLupe wird zum Entfernen markiert (markiereAltesAddon; auch aus installTasks.py beim Installieren)
# Alles ist so gebaut, dass ein Fehler nie den Start verhindert: Scheitert das Verschieben, wird der alte Ort weiter gelesen.
#
# Die reine Logik steht oben und wird unten unter "if __name__ == '__main__'" geprüft, ohne NVDA:  python -I umbenennung.py
# NVDA-Module werden nur innerhalb von Funktionen geladen. Diese Datei hängt von keinem anderen Modul des Add-ons ab
# (installTasks.py darf sie also auch einzeln laden).

from __future__ import annotations

import os

ABSCHNITT_ALT = "freieLupe"
ABSCHNITT_NEU = "nvZoom"
ORDNER_ALT = "FreieLupe"
ORDNER_NEU = "NVZoom"
ADDON_ALT = "freieLupe"


def _log():
	try:
		from logHandler import log

		return log
	except Exception:
		return None


def _darfSchreiben() -> bool:
	"""Im Secure Mode (Anmeldebildschirm) wird nichts verschoben, umbenannt oder gespeichert (siehe sicher.py). Einzeln geladen (installTasks.py): ja."""
	try:
		from .sicher import darfSchreiben
	except ImportError:
		return True
	return darfSchreiben()


def _melde(stufe: str, text: str, **kw) -> None:
	log = _log()
	if log is not None:
		getattr(log, stufe)(text, **kw)


# ---------------------------------------------------------------------------------------------------------------------------------
# Konfigurationsabschnitt

def _alsDict(abschnitt):
	"""Tiefe Kopie eines (ConfigObj-)Abschnitts als einfaches dict; Werte (Zahlen, Texte, Listen) werden unverändert übernommen."""
	if hasattr(abschnitt, "keys") and hasattr(abschnitt, "__getitem__") and not isinstance(abschnitt, str):
		return {k: _alsDict(abschnitt[k]) for k in list(abschnitt.keys())}
	if isinstance(abschnitt, (list, tuple)):
		return list(abschnitt)
	return abschnitt


def uebernehmeAbschnitt(wurzel, alt: str = ABSCHNITT_ALT, neu: str = ABSCHNITT_NEU) -> bool:
	"""Benennt in einer Konfiguration (ConfigObj oder dict) den Abschnitt alt in neu um.
	Nur wenn alt da ist und neu noch nicht: alle Werte kommen in neu, danach wird alt entfernt (True). Ist neu schon da, bleibt alles
	unverändert (False) - vorhandene neue Einstellungen werden nie überschrieben."""
	if alt not in wurzel or neu in wurzel:
		return False
	kopie = _alsDict(wurzel[alt])
	if not isinstance(kopie, dict):
		return False
	wurzel[neu] = kopie
	del wurzel[alt]
	return True


def uebernehmeKonfiguration(conf) -> list:
	"""Übernimmt [freieLupe] -> [nvZoom] in der Basiskonfiguration und in allen Konfigurationsprofilen von NVDA (config.conf).
	Muss laufen, bevor das Add-on seine confspec einträgt und etwas liest. Gibt die Namen der geänderten Profile zurück (None = Basis).
	Gespeichert wird sofort (conf.save), damit die Übernahme nicht von "Konfiguration beim Beenden speichern" abhängt."""
	geaendert: list = []
	if not _darfSchreiben():
		return geaendert
	try:
		kandidaten = [(None, conf.profiles[0])]
	except Exception:
		_melde("error", "NVZoom: Basiskonfiguration nicht lesbar, Übernahme der alten Einstellungen übersprungen", exc_info=True)
		return geaendert
	try:
		namen = list(conf.listProfiles())
	except Exception:
		namen = []
		_melde("debugWarning", "NVZoom: Profilliste nicht lesbar", exc_info=True)
	for name in namen:
		try:
			kandidaten.append((name, conf._getProfile(name)))
		except Exception:
			_melde("debugWarning", f"NVZoom: Profil {name!r} nicht geladen, alte Einstellungen darin nicht übernommen", exc_info=True)
	for name, profil in kandidaten:
		try:
			if uebernehmeAbschnitt(profil):
				geaendert.append(name)
				if name is not None:
					conf._dirtyProfiles.add(name)
		except Exception:
			_melde("error", f"NVZoom: Einstellungen im Profil {name!r} nicht übernommen", exc_info=True)
	if geaendert:
		try:
			conf.save()
		except Exception:
			_melde("error", "NVZoom: Konfiguration nach der Übernahme nicht gespeichert", exc_info=True)
		_melde("info", f"NVZoom: Einstellungen aus [{ABSCHNITT_ALT}] nach [{ABSCHNITT_NEU}] übernommen (Basis und Profile: {geaendert})")
	return geaendert


# ---------------------------------------------------------------------------------------------------------------------------------
# Datenordner und Dateien

def verschiebeOrdner(alt: str, neu: str) -> str:
	"""Macht aus dem alten Datenordner den neuen. Gibt den Ordner zurück, der ab jetzt benutzt werden soll:
	neu, wenn es ihn gibt oder das Verschieben klappt (oder es gar keinen alten gibt), sonst alt (er wird dann weiter gelesen)."""
	if not os.path.isdir(alt):
		return neu
	if not _darfSchreiben():  # Secure Mode: nur lesen, nichts verschieben
		return neu if os.path.exists(neu) else alt
	if not os.path.exists(neu):
		try:
			os.rename(alt, neu)
			return neu
		except OSError:
			_melde("warning", f"NVZoom: Ordner {alt} nicht nach {neu} verschoben, der alte wird weiter benutzt", exc_info=True)
			return alt
	# Beide da: Einzelnes nachziehen, was im neuen noch fehlt (nichts wird überschrieben)
	rest = 0
	try:
		for eintrag in os.listdir(alt):
			ziel = os.path.join(neu, eintrag)
			if os.path.exists(ziel):
				rest += 1
				continue
			try:
				os.replace(os.path.join(alt, eintrag), ziel)
			except OSError:
				rest += 1
		if rest == 0:
			os.rmdir(alt)
	except OSError:
		_melde("debugWarning", f"NVZoom: Ordner {alt} nicht ganz nach {neu} übernommen", exc_info=True)
	return neu


_datenOrdner: str | None = None


def datenOrdner(basis: str | None = None) -> str:
	"""%LOCALAPPDATA%\\NVZoom (ab dem ersten Aufruf wird ein alter Ordner %LOCALAPPDATA%\\FreieLupe dorthin verschoben; scheitert das,
	wird der alte Ordner zurückgegeben). Das Ergebnis bleibt für den Rest der Sitzung gleich. Mit basis (Prüfungen) ohne Zwischenspeicher."""
	global _datenOrdner
	if basis is not None:
		return verschiebeOrdner(os.path.join(basis, ORDNER_ALT), os.path.join(basis, ORDNER_NEU))
	if _datenOrdner is None:
		wurzel = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
		_datenOrdner = verschiebeOrdner(os.path.join(wurzel, ORDNER_ALT), os.path.join(wurzel, ORDNER_NEU))
	return _datenOrdner


def neuOderAlt(neuPfad: str, altPfad: str) -> str:
	"""Für Einzeldateien (z. B. freieLupe-zonen.json -> nvZoom-zonen.json): Gibt es die neue, gilt sie. Sonst wird eine alte verschoben;
	scheitert das, wird die alte weiter benutzt. Gibt es keine von beiden, gilt der neue Pfad."""
	if os.path.exists(neuPfad) or not os.path.exists(altPfad):
		return neuPfad
	if not _darfSchreiben():  # Secure Mode: nur lesen, nichts verschieben
		return altPfad
	try:
		os.replace(altPfad, neuPfad)
		return neuPfad
	except OSError:
		_melde("warning", f"NVZoom: Datei {altPfad} nicht nach {neuPfad} verschoben, die alte wird weiter benutzt", exc_info=True)
		return altPfad


# ---------------------------------------------------------------------------------------------------------------------------------
# Altes Add-on

def markiereAltesAddon(addonHandler=None) -> list:
	"""Markiert ein installiertes Add-on freieLupe zum Entfernen beim nächsten NVDA-Start (so, wie es der Add-on-Manager von NVDA tut).
	Gibt die Namen der markierten Add-ons zurück. Fehler werden nur protokolliert."""
	markiert: list = []
	if not _darfSchreiben():
		return markiert
	try:
		if addonHandler is None:
			import addonHandler  # noqa: F811
		for addon in list(addonHandler.getAvailableAddons()):
			if str(addon.name).lower() != ADDON_ALT.lower():
				continue
			if getattr(addon, "isPendingRemove", False):
				continue
			addon.requestRemove()
			markiert.append(addon.name)
	except Exception:
		_melde("error", f"NVZoom: Altes Add-on {ADDON_ALT} nicht zum Entfernen markiert", exc_info=True)
	if markiert:
		_melde("info", f"NVZoom: Altes Add-on {markiert} zum Entfernen beim nächsten Start markiert")
	return markiert


# ---------------------------------------------------------------------------------------------------------------------------------
# Selbstprüfung ohne NVDA:  python -I umbenennung.py

if __name__ == "__main__":
	import tempfile

	# --- Konfigurationsabschnitt
	w = {"general": {"x": 1}, "freieLupe": {"zoom": 4.0, "ausnahmen": ["a", "b"], "tief": {"k": "v"}}}
	assert uebernehmeAbschnitt(w) is True
	assert "freieLupe" not in w and w["nvZoom"] == {"zoom": 4.0, "ausnahmen": ["a", "b"], "tief": {"k": "v"}} and w["general"] == {"x": 1}
	w["nvZoom"]["ausnahmen"].append("c")  # Kopie, keine Verknüpfung mit dem Original
	assert uebernehmeAbschnitt(w) is False  # nichts mehr zu tun
	# Gegenprobe: vorhandenes [nvZoom] wird nicht überschrieben, [freieLupe] bleibt dann unberührt
	w = {"freieLupe": {"zoom": 4.0}, "nvZoom": {"zoom": 2.0, "filter": 1}}
	assert uebernehmeAbschnitt(w) is False and w == {"freieLupe": {"zoom": 4.0}, "nvZoom": {"zoom": 2.0, "filter": 1}}
	assert uebernehmeAbschnitt({"general": {}}) is False
	w = {"freieLupe": "kein Abschnitt"}
	assert uebernehmeAbschnitt(w) is False and w == {"freieLupe": "kein Abschnitt"}
	# mit echtem ConfigObj, wenn vorhanden (im Entwicklungsordner meist nicht)
	try:
		from configobj import ConfigObj

		c = ConfigObj(["[freieLupe]", "zoom = 4.0", "ausnahmen = a, b", "[general]", "language = de"])
		assert uebernehmeAbschnitt(c) is True and "freieLupe" not in c and c["nvZoom"]["zoom"] == "4.0" and c["nvZoom"]["ausnahmen"] == ["a", "b"]
	except ImportError:
		pass

	class _Conf:
		"""Attrappe von config.conf: Basis und zwei Profile (eins mit altem, eins mit neuem Abschnitt, eins ohne)."""

		def __init__(self):
			self.profiles = [{"freieLupe": {"zoom": 5.0}, "general": {}}]
			self._cache = {
				"Word": {"freieLupe": {"zoom": 8.0, "filter": 1}},
				"Neu": {"freieLupe": {"zoom": 1.0}, "nvZoom": {"zoom": 7.0}},
				"Leer": {"general": {}},
				"Kaputt": None,
			}
			self._dirtyProfiles = set()
			self.gespeichert = 0

		def listProfiles(self):
			return list(self._cache)

		def _getProfile(self, name):
			if self._cache[name] is None:
				raise OSError("kaputt")
			return self._cache[name]

		def save(self):
			self.gespeichert += 1

	k = _Conf()
	assert uebernehmeKonfiguration(k) == [None, "Word"]
	assert k.profiles[0] == {"general": {}, "nvZoom": {"zoom": 5.0}}
	assert k._cache["Word"] == {"nvZoom": {"zoom": 8.0, "filter": 1}} and k._dirtyProfiles == {"Word"} and k.gespeichert == 1
	assert k._cache["Neu"] == {"freieLupe": {"zoom": 1.0}, "nvZoom": {"zoom": 7.0}} and k._cache["Leer"] == {"general": {}}
	assert uebernehmeKonfiguration(k) == [] and k.gespeichert == 1  # zweiter Lauf: nichts zu tun, nicht noch einmal speichern

	# --- Datenordner
	with tempfile.TemporaryDirectory() as t:
		def schreibe(pfad, text):
			os.makedirs(os.path.dirname(pfad), exist_ok=True)
			with open(pfad, "w", encoding="utf-8") as f:
				f.write(text)

		def lies(pfad):
			with open(pfad, encoding="utf-8") as f:
				return f.read()

		# 1. nur alter Ordner: wird verschoben, mit Unterordnern
		schreibe(os.path.join(t, "a", "FreieLupe", "zustand.json"), "alt")
		schreibe(os.path.join(t, "a", "FreieLupe", "belege", "b.png"), "bild")
		erg = datenOrdner(os.path.join(t, "a"))
		assert erg == os.path.join(t, "a", "NVZoom") and not os.path.exists(os.path.join(t, "a", "FreieLupe"))
		assert lies(os.path.join(erg, "zustand.json")) == "alt" and lies(os.path.join(erg, "belege", "b.png")) == "bild"
		# 2. beide da: Fehlendes wird nachgezogen, Vorhandenes nie überschrieben
		schreibe(os.path.join(t, "b", "FreieLupe", "zustand.json"), "alt")
		schreibe(os.path.join(t, "b", "FreieLupe", "nur-alt.txt"), "x")
		schreibe(os.path.join(t, "b", "NVZoom", "zustand.json"), "neu")
		erg = datenOrdner(os.path.join(t, "b"))
		assert erg == os.path.join(t, "b", "NVZoom") and lies(os.path.join(erg, "zustand.json")) == "neu" and lies(os.path.join(erg, "nur-alt.txt")) == "x"
		assert lies(os.path.join(t, "b", "FreieLupe", "zustand.json")) == "alt" and not os.path.exists(os.path.join(t, "b", "FreieLupe", "nur-alt.txt"))
		# 3. weder noch / nur neu: neuer Pfad, nichts wird angelegt
		assert datenOrdner(os.path.join(t, "c")) == os.path.join(t, "c", "NVZoom") and not os.path.exists(os.path.join(t, "c"))
		# 4. Verschieben scheitert (Zielordner liegt unter einer Datei): der alte Ordner bleibt in Benutzung
		schreibe(os.path.join(t, "d", "FreieLupe", "zustand.json"), "alt")
		schreibe(os.path.join(t, "d", "block"), "datei")
		assert verschiebeOrdner(os.path.join(t, "d", "FreieLupe"), os.path.join(t, "d", "block", "NVZoom")) == os.path.join(t, "d", "FreieLupe")
		assert lies(os.path.join(t, "d", "FreieLupe", "zustand.json")) == "alt"
		# Einzeldateien
		schreibe(os.path.join(t, "e", "freieLupe-zonen.json"), "Z")
		assert neuOderAlt(os.path.join(t, "e", "nvZoom-zonen.json"), os.path.join(t, "e", "freieLupe-zonen.json")) == os.path.join(t, "e", "nvZoom-zonen.json")
		assert lies(os.path.join(t, "e", "nvZoom-zonen.json")) == "Z" and not os.path.exists(os.path.join(t, "e", "freieLupe-zonen.json"))
		schreibe(os.path.join(t, "f", "freieLupe-zonen.json"), "alt")
		schreibe(os.path.join(t, "f", "nvZoom-zonen.json"), "neu")  # vorhandene neue Datei gilt, die alte bleibt liegen
		assert lies(neuOderAlt(os.path.join(t, "f", "nvZoom-zonen.json"), os.path.join(t, "f", "freieLupe-zonen.json"))) == "neu"
		assert neuOderAlt(os.path.join(t, "g", "nvZoom-zonen.json"), os.path.join(t, "g", "freieLupe-zonen.json")) == os.path.join(t, "g", "nvZoom-zonen.json")

	# --- Altes Add-on
	class _Addon:
		def __init__(self, name, ausstehend=False):
			self.name, self.isPendingRemove, self.entfernt = name, ausstehend, False

		def requestRemove(self):
			self.entfernt = True

	class _Handler:
		def __init__(self, addons):
			self.addons = addons

		def getAvailableAddons(self):
			return self.addons

	a1, a2, a3 = _Addon("freieLupe"), _Addon("nvZoom"), _Addon("FreieLupe", ausstehend=True)
	assert markiereAltesAddon(_Handler([a1, a2])) == ["freieLupe"] and a1.entfernt and not a2.entfernt
	assert markiereAltesAddon(_Handler([a2, a3])) == [] and not a3.entfernt  # schon zum Entfernen markiert: nichts doppelt
	assert markiereAltesAddon(_Handler([a2])) == []

	print("umbenennung.py: alle Prüfungen bestanden")
