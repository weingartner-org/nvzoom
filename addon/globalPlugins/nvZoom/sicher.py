# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Secure Mode (Anmeldebildschirm, UAC und andere sichere Bildschirme)
#
# Auf sicheren Bildschirmen läuft NVDA als SYSTEM im "Secure Mode" (globalVars.appArgs.secure) mit der Systemkonfiguration
# (C:\Program Files\NVDA\systemConfig). Dort darf ein Add-on nichts auf die Platte schreiben, keine Dateidialoge, Browser oder
# fremde Programme öffnen und keinen Startassistenten zeigen. Diese Datei ist die EINE Stelle, an der das entschieden wird:
#   istSicher()     - läuft NVDA gerade im Secure Mode?
#   darfSchreiben() - dürfen wir Dateien schreiben oder die NVDA-Konfiguration speichern? (nicht im Secure Mode, nicht im Installer-Start)
# Alle anderen Module fragen hier nach. Die Datei braucht nur die Standardbibliothek und NVDA-Module innerhalb von Funktionen
# (Prüfung ohne NVDA:  python -I sicher.py).

from __future__ import annotations

_UEBERSCHREIBUNG: bool | None = None  # nur für die Prüfungen: True/False erzwingt den Secure Mode an/aus


def ueberschreibe(wert: bool | None) -> None:
	"""Nur für Prüfungen: Secure Mode erzwingen (True), verbieten (False) oder wieder von NVDA bestimmen lassen (None)."""
	global _UEBERSCHREIBUNG
	_UEBERSCHREIBUNG = wert


def _appArg(name: str) -> bool:
	try:
		import globalVars

		return bool(getattr(globalVars.appArgs, name, False))
	except Exception:
		return False


def istSicher() -> bool:
	"""True, wenn NVDA im Secure Mode läuft (Anmeldebildschirm, UAC, Sperrbildschirm mit Systemkonfiguration)."""
	if _UEBERSCHREIBUNG is not None:
		return _UEBERSCHREIBUNG
	return _appArg("secure")


def darfSchreiben() -> bool:
	"""True, wenn das Add-on Dateien schreiben und die NVDA-Konfiguration speichern darf."""
	if istSicher():
		return False
	if _UEBERSCHREIBUNG is None:
		try:
			import NVDAState

			if not NVDAState.shouldWriteToDisk():  # NVDA selbst: kein Schreiben im Secure Mode und im Installationsprogramm (Launcher)
				return False
		except Exception:
			pass
		if _appArg("launcher"):
			return False
	return True


# ---------------------------------------------------------------------------------------------------------------------------------
# Selbstprüfung ohne NVDA:  python -I sicher.py

if __name__ == "__main__":
	import sys
	import types

	# ohne NVDA: kein globalVars -> nicht sicher, Schreiben erlaubt
	assert istSicher() is False and darfSchreiben() is True
	# Attrappe von globalVars
	gv = types.ModuleType("globalVars")
	gv.appArgs = types.SimpleNamespace(secure=True, launcher=False)
	sys.modules["globalVars"] = gv
	assert istSicher() is True and darfSchreiben() is False
	gv.appArgs.secure = False
	assert istSicher() is False and darfSchreiben() is True
	gv.appArgs.launcher = True  # Installationsprogramm: nicht schreiben, aber auch nicht "sicher"
	assert istSicher() is False and darfSchreiben() is False
	gv.appArgs.launcher = False
	# NVDAState.shouldWriteToDisk hat das letzte Wort
	ns = types.ModuleType("NVDAState")
	ns.shouldWriteToDisk = lambda: False
	sys.modules["NVDAState"] = ns
	assert istSicher() is False and darfSchreiben() is False
	ns.shouldWriteToDisk = lambda: True
	assert darfSchreiben() is True
	del sys.modules["NVDAState"]
	# Überschreibung für andere Prüfungen
	ueberschreibe(True)
	assert istSicher() is True and darfSchreiben() is False
	ueberschreibe(False)
	assert istSicher() is False and darfSchreiben() is True
	ueberschreibe(None)
	print("sicher.py: alle Prüfungen bestanden")
