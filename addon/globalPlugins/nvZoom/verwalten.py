# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Dialog "NVZoom verwalten" (wx): Zonen und Einfrieransichten (Strg+Tab wechselt den Reiter, wie in NVDAs Einstellungen):
#   Zonen              - Seite aus zonendialog.py (Zonen anlegen, umbenennen, löschen, vorlesen)
#   Einfrieransichten  - Seite aus einfrierdialog.py (Kästen in der Lupe)
# Programme (vergrößern ja / jetzt nicht / nie, eigene Einstellungen) stehen seit 28.11.2026 im Reiter "Programme" des NVZoom-Fensters,
# Export und Import auf der Einstellungsseite "NVZoom" (Gruppe "Sichern").
# Änderungen gelten sofort; "Schließen" beendet nur den Dialog.
# Alles sind normale Windows-Bedienelemente, damit NVDA sie ansagen kann. Jedes Bedienelement hat eine Kurzinfo (Was tut es, wann braucht man es).

from __future__ import annotations

import gui
import wx
from logHandler import log

from . import sicher

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

# Kennung -> Reiter-Beschriftung (Kennung ist die stabile Bezeichnung für Aufrufer und Prüfungen)
REITER = ("zonen", "einfrieransichten")  # Programme und ausgenommene Apps: seit 28.11. Reiter "Programme" im NVZoom-Fenster
REITER_NUR_SICHER = ("zonen", "einfrieransichten")  # Secure Mode


def reiterFuerModus(sicherer_modus: bool) -> tuple:
	"""Welche Reiter es gibt: im Secure Mode nur die zwei, die nichts in die NVDA-Konfiguration schreiben."""
	return REITER_NUR_SICHER if sicherer_modus else REITER


def reiterName(kennung: str) -> str:
	return {"zonen": _("Zonen"), "einfrieransichten": _("Einfrieransichten")}[kennung]


def reiterKennung(wunsch, vorhanden: tuple) -> str:
	"""Macht aus einer Kennung, einem Namen oder einer Nummer (0 beginnend) einen vorhandenen Reiter; unbekannt = der erste."""
	if isinstance(wunsch, int) and not isinstance(wunsch, bool) and 0 <= wunsch < len(vorhanden):
		return vorhanden[wunsch]
	w = str(wunsch or "").strip().lower()
	return w if w in vorhanden else vorhanden[0]


# ---------------------------------------------------------------------------------------------------------------------------------


class VerwaltenDialog(wx.Dialog):
	def __init__(self, plugin, reiter=None) -> None:
		super().__init__(gui.mainFrame, title=_("NVZoom verwalten"), style=wx.DEFAULT_DIALOG_STYLE | wx.RESIZE_BORDER)
		from . import einfrierdialog, zonendialog

		self._p = plugin
		self._kennungen = reiterFuerModus(sicher.istSicher())
		wurzel = wx.BoxSizer(wx.VERTICAL)
		self._buch = wx.Notebook(self, name=_("Bereiche"))
		wurzel.Add(self._buch, 1, wx.EXPAND | wx.ALL, 10)
		bauer = {
			"zonen": lambda: zonendialog.ZonenSeite(self._buch, plugin._zonen, self),
			"einfrieransichten": lambda: einfrierdialog.EinfrierSeite(self._buch, plugin, self),
		}
		self._seiten: dict = {}
		for k in self._kennungen:
			seite = bauer[k]()
			self._seiten[k] = seite
			self._buch.AddPage(seite, reiterName(k))
		wurzel.Add(self.CreateStdDialogButtonSizer(wx.CLOSE), 0, wx.EXPAND | wx.ALL, 10)
		self.SetSizerAndFit(wurzel)
		self.SetEscapeId(wx.ID_CLOSE)
		self.Bind(wx.EVT_BUTTON, lambda e: self.Close(), id=wx.ID_CLOSE)
		self.Bind(wx.EVT_CLOSE, self._beiSchliessen)
		self.waehleReiter(reiter)

	# --- Reiter ---

	def waehleReiter(self, wunsch=None) -> str:
		k = reiterKennung(wunsch, self._kennungen)
		self._buch.SetSelection(self._kennungen.index(k))
		return k

	def aktuellerReiter(self) -> str:
		i = self._buch.GetSelection()
		return self._kennungen[i] if 0 <= i < len(self._kennungen) else self._kennungen[0]

	def inhalt(self) -> dict:
		"""Für die Prüfung: die Zeilen der Listen aller Reiter."""
		return {k: s.inhalt() for k, s in self._seiten.items()}

	def aktualisiere(self) -> None:
		"""Nach einem Import: die Listen neu aus der Konfiguration lesen."""
		for s in self._seiten.values():
			if hasattr(s, "aktualisiere"):
				s.aktualisiere()

	def zeigen(self, reiter=None) -> None:
		if reiter is not None:
			self.waehleReiter(reiter)
		try:
			gui.mainFrame.prePopup()
		except Exception:
			pass
		self.Show()
		self.Raise()
		try:
			gui.mainFrame.postPopup()
		except Exception:
			pass
		self._seiten[self.aktuellerReiter()].fokus()

	def _beiSchliessen(self, evt) -> None:
		p = self._p
		if getattr(p, "_verwaltenDialog", None) is self:
			p._verwaltenDialog = None
		if p._zonen.dialog is self:
			p._zonen.dialog = None
		if p._einfrierDialog is self:
			p._einfrierDialog = None
		self.Destroy()


def oeffne(plugin, reiter=None) -> None:
	"""Öffnet den Dialog (oder holt den offenen nach vorn) und wählt den Reiter. `reiter`: Kennung aus REITER."""
	import ui

	try:
		dlg = getattr(plugin, "_verwaltenDialog", None)
		if dlg is not None:
			try:
				dlg.zeigen(reiter)
				return
			except Exception:  # Fenster schon zerstört
				plugin._verwaltenDialog = None
		plugin._zonen.laden()
		plugin._einfrierLaden()
		dlg = VerwaltenDialog(plugin, reiter)
		plugin._verwaltenDialog = dlg
		plugin._zonen.dialog = dlg  # solange offen, melden die Zonen keine Änderungen (zonen.beschaeftigt)
		plugin._einfrierDialog = dlg
		dlg.zeigen()
	except Exception:
		log.error("NVZoom: Dialog Verwalten nicht geöffnet", exc_info=True)
		plugin._verwaltenDialog = None
		plugin._zonen.dialog = None
		plugin._einfrierDialog = None
		ui.message(_("Der Dialog NVZoom verwalten konnte nicht geöffnet werden"))
