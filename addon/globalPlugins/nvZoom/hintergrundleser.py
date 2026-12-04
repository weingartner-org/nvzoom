# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Hintergrundleser (wie ZoomTexts "Hintergrundleser"): den Text der Zwischenablage vorlesen.
#
# Je nach Einstellung erscheint der Text dabei in der Textansicht (textansicht.py, mit Hervorhebung des Worts), oder es wird nur gesprochen.
# NVDA kann keine Sprache in eine Audiodatei schreiben (siehe probe/vergleich-zt/nvda-api.md). Wer es trotzdem möchte, kann "zusätzlich als Audiodatei
# speichern" einschalten: das macht Windows-SAPI mit der Standardstimme von Windows (nicht mit der Stimme von NVDA) in einem eigenen Faden.
# Die Einstellung wirkt nur, wenn comtypes mit SAPI.SpVoice in diesem NVDA funktioniert. Reine Logik wird unten geprüft:  python -I hintergrundleser.py

from __future__ import annotations

import os
import time

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

AUDIO_TEXT_MAX = 60000  # so viele Zeichen höchstens in der Audiodatei
AUDIO_ORDNER_NAME = "NVZoom"


def audioDateiname(zeit=None) -> str:
	"""Zwischenablage-20261026-153000.wav"""
	return time.strftime("Zwischenablage-%Y%m%d-%H%M%S.wav", zeit or time.localtime())


def audioOrdner(heim: str | None = None) -> str:
	return os.path.join(heim or os.path.expanduser("~"), "Documents", AUDIO_ORDNER_NAME)


def textFuerAudio(text: str) -> str:
	return (text or "").strip()[:AUDIO_TEXT_MAX]


def textAusZwischenablage(roh) -> str:
	"""Nur brauchbarer Text; alles andere (Nichts, Bytes, leer) ergibt ""."""
	return roh if isinstance(roh, str) and roh.strip() else ""


def _log():
	from logHandler import log

	return log


def sapiVerfuegbar() -> bool:
	"""True, wenn comtypes in NVDA die Windows-Stimmen (SAPI) erzeugen kann."""
	try:
		import comtypes.client

		comtypes.client.CreateObject("SAPI.SpVoice")
		comtypes.client.CreateObject("SAPI.SpFileStream")
		return True
	except Exception:
		return False


def speichereAudio(text: str, pfad: str, beiFertig) -> None:
	"""Text mit Windows-SAPI in eine WAV-Datei sprechen (eigener Faden); beiFertig(ok: bool, pfad) kommt im Hauptfaden."""
	import threading

	import wx

	try:
		from .sicher import darfSchreiben
	except ImportError:
		darfSchreiben = lambda: True
	if not darfSchreiben():  # Secure Mode: keine Datei schreiben
		wx.CallAfter(beiFertig, False, pfad)
		return
	text = textFuerAudio(text)

	def arbeit():
		ok = False
		try:
			import comtypes
			import comtypes.client

			comtypes.CoInitialize()
			try:
				os.makedirs(os.path.dirname(pfad), exist_ok=True)
				stimme = comtypes.client.CreateObject("SAPI.SpVoice")
				strom = comtypes.client.CreateObject("SAPI.SpFileStream")
				strom.Open(pfad, 3, False)  # SSFMCreateForWrite
				try:
					stimme.AudioOutputStream = strom
					stimme.Speak(text, 0)
				finally:
					strom.Close()
				ok = os.path.getsize(pfad) > 0
			finally:
				comtypes.CoUninitialize()
		except Exception:
			_log().debugWarning("NVZoom: Audiodatei nicht geschrieben", exc_info=True)
		wx.CallAfter(beiFertig, ok, pfad)

	threading.Thread(target=arbeit, name="NVZoomAudio", daemon=True).start()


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
	if einst["zwischenablageAudiodatei"]:  # kein Feld mehr auf der Einstellungsseite (Nischenfunktion); nur noch über die Konfiguration
		if sapiVerfuegbar():
			ziel = os.path.join(audioOrdner(), audioDateiname())

			def fertig(ok, pfad):
				ui.message(_("Audiodatei gespeichert: {pfad}").format(pfad=pfad) if ok else _("Die Audiodatei konnte nicht gespeichert werden"))

			speichereAudio(text, ziel, fertig)
		else:
			ui.message(_("Audiodatei nicht möglich: Windows-Sprache ist in diesem NVDA nicht erreichbar"))
	if einst["zwischenablageAnzeigen"]:
		plugin._textansicht.zeige(text, vorlesen=True)
	else:
		plugin._textansicht.schliessen(leise=True)
		plugin._mitleser.starteListe([(w, None) for w in text.split()], marke=False, folgen=False)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	assert audioDateiname(time.struct_time((2026, 10, 26, 15, 30, 5, 0, 0, 0))) == "Zwischenablage-20261026-153005.wav"
	assert audioDateiname().startswith("Zwischenablage-") and audioDateiname().endswith(".wav")
	assert audioOrdner("C:\\Users\\x") == os.path.join("C:\\Users\\x", "Documents", "NVZoom")
	assert textFuerAudio("  hallo \n") == "hallo" and len(textFuerAudio("a" * (AUDIO_TEXT_MAX + 9))) == AUDIO_TEXT_MAX and textFuerAudio(None) == ""
	assert textAusZwischenablage("x") == "x" and textAusZwischenablage("  \n") == "" and textAusZwischenablage(None) == "" and textAusZwischenablage(b"x") == ""
	print("hintergrundleser.py: alle Prüfungen bestanden")
