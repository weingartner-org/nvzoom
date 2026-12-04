# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bedienfenster, Reiter "Lesen": Kachel "Alles lesen" (NVDAs Vorlesen ab der Schreibmarke) und die Seite Sprache von NVDA.
# Stimme, Tempo, Lautstärke und Satzzeichen stellt NVDA selbst ein (Kachel "Stimme und Tempo" öffnet dessen Einstellungen).
# Jede Funktion fängt Fehler ab (andere NVDA-Versionen) und meldet sie ins Protokoll.

from __future__ import annotations

import ui
import wx
from logHandler import log

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p


# ---------- Alles lesen ----------


def liestGerade() -> bool:
	try:
		from speech import sayAll

		return bool(sayAll.SayAllHandler.isRunning())
	except Exception:
		return False


def vorlesenUmschalten(fremdFenster: int | None) -> None:
	"""Läuft "Alles lesen": stoppen. Sonst das zuletzt benutzte Programm nach vorn holen und ab der Schreibmarke lesen
	(im Bedienfenster selbst gibt es nichts vorzulesen)."""
	import speech

	if liestGerade():
		speech.cancelSpeech()
		ui.message(_("Vorlesen gestoppt"))
		return
	if fremdFenster:
		try:
			import winUser

			winUser.setForegroundWindow(fremdFenster)
		except Exception:
			log.debugWarning("NVZoom: Fenster für Vorlesen nicht nach vorn geholt", exc_info=True)
	wx.CallLater(450, _allesLesen)  # erst lesen, wenn NVDA den neuen Fokus kennt


def _allesLesen() -> None:
	try:
		from speech import sayAll

		sayAll.SayAllHandler.readText(sayAll.CURSOR.CARET)
		return
	except Exception:
		log.debugWarning("NVZoom: Alles lesen über sayAll nicht möglich, nehme den NVDA-Befehl", exc_info=True)
	try:
		import globalCommands

		globalCommands.commands.script_sayAll(None)
	except Exception:
		log.error("NVZoom: Alles lesen nicht möglich", exc_info=True)


def spracheEinstellungenOeffnen() -> None:
	"""Kachel "Stimme und Tempo": öffnet NVDAs Einstellungen auf der Seite Sprache."""
	try:
		import gui

		wx.CallAfter(gui.mainFrame.popupSettingsDialog, gui.settingsDialogs.NVDASettingsDialog, gui.settingsDialogs.SpeechSettingsPanel)
	except Exception:
		log.error("NVZoom: Sprach-Einstellungen nicht geöffnet", exc_info=True)
		ui.message(_("Die Spracheinstellungen konnten nicht geöffnet werden."))
