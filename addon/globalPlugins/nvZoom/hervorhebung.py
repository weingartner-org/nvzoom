# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
"""NVDAs eigene "Visuelle Hervorhebung" (Fokus, Navigator, Browse-Modus) in der Dicke an die NVZoom-Rahmendicke anpassen (Dirigent Runde 10, Punkt C).

NVDA zeichnet die Rahmen mit festen Stilen (Breite 5, Abstand 5 Pixel; visionEnhancementProviders/NVDAHighlighter, Klassenwörterbuch _ContextStyles).
Hier wird das Wörterbuch zur Laufzeit ersetzt: Breite und Abstand = gewählte Dicke (die Außenkante bleibt, wo sie war). Wahl 0 (automatisch) stellt die
Originalstile wieder her. Kein Eingriff, wenn die Hervorhebung nicht eingeschaltet ist oder das Modul fehlt (Fehler werden verschluckt).
"""

_original = None  # {Kontext: Stil} wie NVDA sie lieferte


def stileMitDicke(stile: dict, dicke: int) -> dict:
	"""Reine Logik: dieselben Stile mit Breite und Abstand = dicke (NamedTuple-_replace)."""
	return {k: v._replace(width=int(dicke), margin=int(dicke)) for k, v in stile.items()}


def anwenden(dicke: int) -> bool:
	"""dicke 0 = Originalstile zurück, sonst Breite/Abstand setzen. True, wenn etwas geändert wurde."""
	global _original
	if int(dicke) <= 0 and _original is None:
		return False  # nie angefasst: nichts zurückzustellen
	try:
		from visionEnhancementProviders import NVDAHighlighter as modul
		stile = modul.NVDAHighlighter._ContextStyles
	except Exception:
		return False
	try:
		if _original is None:
			_original = dict(stile)
		neu = dict(_original) if int(dicke) <= 0 else stileMitDicke(_original, int(dicke))
		stile.clear()
		stile.update(neu)
		_auffrischen(modul)
		return True
	except Exception:
		return False


def aktuelleBreiten() -> dict:
	"""Für Tests: Breite der Stile je Kontext (Name -> Pixel), leer wenn das NVDA-Modul fehlt."""
	try:
		from visionEnhancementProviders import NVDAHighlighter as modul
		return {str(getattr(k, "name", k)): v.width for k, v in modul.NVDAHighlighter._ContextStyles.items()}
	except Exception:
		return {}


def _auffrischen(modul) -> None:
	"""Eine laufende Hervorhebung neu zeichnen lassen."""
	try:
		import vision
		anbieter = vision.handler.providers.get("NVDAHighlighter")
		fenster = getattr(anbieter, "_window", None) or getattr(anbieter, "window", None)
		if fenster is not None:
			fenster.refresh()
	except Exception:
		pass


def _selbstpruefung() -> None:
	from typing import NamedTuple

	class S(NamedTuple):
		color: int
		width: int
		style: int
		margin: int

	o = {"f": S(1, 5, 0, 5), "n": S(2, 5, 1, 5)}
	n = stileMitDicke(o, 9)
	assert n["f"] == S(1, 9, 0, 9) and n["n"] == S(2, 9, 1, 9) and o["f"].width == 5
	assert anwenden(4) is False  # ohne NVDA-Module nichts zu tun, keine Ausnahme


if __name__ == "__main__":
	_selbstpruefung()
	print("hervorhebung: ok")
