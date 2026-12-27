# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Hintergrundleser (wie ZoomTexts "Hintergrundleser"): den Text der Zwischenablage vorlesen.
#
# Je nach Einstellung erscheint der Text dabei in der Textansicht (textansicht.py, mit Hervorhebung des Worts), oder es wird nur gesprochen.
# Text als Tondatei speichern: tondatei.py. Reine Logik wird unten geprüft:  python -I hintergrundleser.py

from __future__ import annotations

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p


def textAusZwischenablage(roh) -> str:
	"""Nur brauchbarer Text; alles andere (Nichts, Bytes, leer) ergibt ""."""
	return roh if isinstance(roh, str) and roh.strip() else ""


def _log():
	from logHandler import log

	return log


def zwischenablageLesen(plugin) -> None:
	"""Taste J in der Schicht."""
	import api
	import config
	import ui

	try:
		text = textAusZwischenablage(api.getClipData())
	except Exception:
		_log().debugWarning("NVZoom: Zwischenablage nicht lesbar", exc_info=True)
		text = ""
	if not text:
		ui.message(_("Die Zwischenablage enthält keinen Text"))
		return
	einst = config.conf["nvZoom"]
	if einst["zwischenablageAnzeigen"]:
		plugin._textansicht.zeige(text, vorlesen=True)
	else:
		plugin._textansicht.schliessen(leise=True)
		plugin._mitleser.starteListe([(w, None) for w in text.split()], marke=False, folgen=False)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	assert textAusZwischenablage("x") == "x" and textAusZwischenablage("  \n") == "" and textAusZwischenablage(None) == "" and textAusZwischenablage(b"x") == ""
	print("hintergrundleser.py: alle Prüfungen bestanden")
