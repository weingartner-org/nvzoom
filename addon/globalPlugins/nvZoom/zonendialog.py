# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Seite "Zonen" im Dialog "NVZoom verwalten" (verwalten.py, wx): Zonen anlegen (Bereich mit dem Auswahlfenster ziehen), umbenennen, löschen,
# "Änderungen melden" je Zone schalten und eine Zone zum Test vorlesen. Die Zonen und ihre Speicherung stehen in zonen.py.
# Alles sind normale Windows-Bedienelemente, damit NVDA sie ansagen kann.

from __future__ import annotations

import gui
import wx
from logHandler import log

from . import sprichwerkzeug, zonen as zn

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

_ANLEITUNG = N_("Zone anlegen: Bereich auf dem Bildschirm wählen. Mit der Maus aufziehen, oder mit den Pfeiltasten einen Rahmen verschieben, "
	"Umschalt und Pfeiltasten ändern die Größe, Eingabe bestätigt, Escape bricht ab.")


class ZonenSeite(wx.Panel):
	"""Reiter "Zonen". `dialog` ist der Dialog "NVZoom verwalten" (wird beim Auswählen eines Bereichs kurz versteckt und beim Vorlesen geschlossen)."""

	def __init__(self, eltern, verwaltung, dialog) -> None:
		super().__init__(eltern)
		self._v = verwaltung
		self._d = dialog
		wurzel = wx.BoxSizer(wx.VERTICAL)
		beschriftung = wx.StaticText(self, label=_("&Zonen:"))  # steht vor der Liste, damit Alt+Z in die Liste springt
		self._liste = wx.ListBox(self, name=_("Zonen"), size=wx.Size(self.FromDIP(460), self.FromDIP(160)))
		wurzel.Add(beschriftung, 0, wx.LEFT | wx.TOP | wx.RIGHT, 10)
		wurzel.Add(self._liste, 1, wx.EXPAND | wx.ALL, 10)
		self._info = wx.StaticText(self, label="")
		wurzel.Add(self._info, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		self._melden = wx.CheckBox(self, label=_("Änderungen &melden und vorlesen (alle 2 Sekunden prüfen)"))
		wurzel.Add(self._melden, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		knoepfe = wx.BoxSizer(wx.HORIZONTAL)
		self._neu = wx.Button(self, label=_("&Neue Zone …"))
		self._umbenennen = wx.Button(self, label=_("&Umbenennen …"))
		self._loeschen = wx.Button(self, label=_("&Löschen"))
		self._lesen = wx.Button(self, label=_("&Vorlesen"))
		for k in (self._neu, self._umbenennen, self._loeschen, self._lesen):
			knoepfe.Add(k, 0, wx.RIGHT, 8)
		wurzel.Add(knoepfe, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		self.SetSizerAndFit(wurzel)
		for feld, kurz in (
			(self._liste, _("Die angelegten Zonen. Eine Zone ist ein Bereich des Bildschirms, den NVZoom vorlesen kann. Wählen Sie hier die Zone, die Sie ändern wollen.")),
			(self._melden, _("NVZoom prüft die gewählte Zone alle 2 Sekunden und liest sie vor, sobald sich ihr Text ändert. Nützlich für Statuszeilen, Chatfenster oder Fortschrittsanzeigen.")),
			(self._neu, _("Legt eine neue Zone an: Sie ziehen einen Bereich auf dem Bildschirm auf. Nützlich, wenn Sie einen festen Bildschirmbereich immer wieder vorlesen lassen wollen.")),
			(self._umbenennen, _("Ändert den Namen der gewählten Zone. Nützlich, wenn der vorgeschlagene Name nichts sagt.")),
			(self._loeschen, _("Löscht die gewählte Zone nach Rückfrage. Nützlich, wenn Sie den Bereich nicht mehr brauchen.")),
			(self._lesen, _("Liest die gewählte Zone jetzt vor und schließt dazu diesen Dialog. Nützlich zum Ausprobieren.")),
		):
			feld.SetToolTip(kurz)
		self._neu.Bind(wx.EVT_BUTTON, self._beiNeu)
		self._umbenennen.Bind(wx.EVT_BUTTON, self._beiUmbenennen)
		self._loeschen.Bind(wx.EVT_BUTTON, self._beiLoeschen)
		self._lesen.Bind(wx.EVT_BUTTON, self._beiLesen)
		self._melden.Bind(wx.EVT_CHECKBOX, self._beiMelden)
		self._liste.Bind(wx.EVT_LISTBOX, lambda e: self._zeigeAuswahl())
		self._fuelle()

	# --- Anzeige ---

	def _fuelle(self, wahl: int = 0) -> None:
		self._liste.Set([z.name for z in self._v.zonen])
		if self._v.zonen:
			self._liste.SetSelection(max(0, min(wahl, len(self._v.zonen) - 1)))
		self._zeigeAuswahl()

	def _gewaehlt(self) -> int:
		i = self._liste.GetSelection()
		return i if i != wx.NOT_FOUND and i < len(self._v.zonen) else -1

	def _zeigeAuswahl(self) -> None:
		i = self._gewaehlt()
		hat = i >= 0
		for k in (self._umbenennen, self._loeschen, self._lesen, self._melden):
			k.Enable(hat)
		if hat:
			z = self._v.zonen[i]
			self._infoSetzen(zn.zoneBeschreibung(z))
			self._melden.SetValue(z.aenderungen)
			self._v.aktuell = i
		else:
			self._infoSetzen(_("Es sind keine Zonen angelegt.") + " " + _(_ANLEITUNG))
			self._melden.SetValue(False)
		self.Layout()

	def _infoSetzen(self, text: str) -> None:
		"""Hinweistext umbrochen auf die Breite der Liste (Runde 47: ohne Umbruch wurde der Dialog "NVZoom verwalten" bei 150 %
		breiter als der Bildschirm, 1920 px - der Knopf Schließen lag teils außerhalb)."""
		self._info.SetLabel(" ".join(text.split()))  # alte Umbrüche weg (GetLabel liefert den umbrochenen Text), dann neu umbrechen
		self._info.Wrap(self.FromDIP(460))

	def fokus(self) -> None:
		self._liste.SetFocus()

	def inhalt(self) -> list:
		"""Für die Prüfung: die Zeilen der Liste."""
		return list(self._liste.GetStrings())

	# --- Aktionen ---

	def _speichere(self, wahl: int) -> None:
		if not self._v.speichern():
			wx.MessageBox(_("Die Zonen konnten nicht gespeichert werden."), "NVZoom", wx.OK | wx.ICON_ERROR, self)
		self._fuelle(wahl)

	def _beiNeu(self, evt) -> None:
		if len(self._v.zonen) >= zn.ZONEN_MAX:
			wx.MessageBox(_("Es sind höchstens {anzahl} Zonen möglich.").format(anzahl=zn.ZONEN_MAX), "NVZoom", wx.OK | wx.ICON_INFORMATION, self)
			return
		self._d.Hide()
		if not sprichwerkzeug.waehleBereich(self._beiBereich, _("NVZoom Zone wählen"), _(_ANLEITUNG)):
			self._d.Show()

	def _beiBereich(self, rect) -> None:
		if rect is None:
			self._d.Show()
			self._d.Raise()
			return
		wx.CallLater(300, self._frageDetails, rect)  # das Auswahlfenster ist dann ganz weg

	def _frageDetails(self, rect) -> None:
		try:
			mx, my = (rect[0] + rect[2]) // 2, (rect[1] + rect[3]) // 2
			fenster, programm = zn.fensterUnterPunkt(mx, my)
			self._d.Show()
			self._d.Raise()
			dlg = wx.TextEntryDialog(self, _("Name der Zone:"), _("Neue Zone"), _("Zone {nr}").format(nr=len(self._v.zonen) + 1))
			try:
				if dlg.ShowModal() != wx.ID_OK:
					return
				name = zn.eindeutigerName(self._v.zonen, dlg.GetValue())
			finally:
				dlg.Destroy()
			relativ = False
			if fenster and programm:
				frage = wx.MessageDialog(
					self,
					_("Soll die Zone dem Fenster des Programms {programm} folgen?\n\nJa: Wenn Sie das Fenster verschieben, wandert die Zone mit.\nNein: Die Zone bleibt an dieser Stelle des Bildschirms.").format(programm=programm),
					_("Zone folgt dem Fenster?"), wx.YES_NO | wx.ICON_QUESTION,
				)
				try:
					relativ = frage.ShowModal() == wx.ID_YES
				finally:
					frage.Destroy()
			zone = zn.zoneAusRechteck(name, rect, fenster, programm, relativ)
			self._v.zonen.append(zone)
			self._speichere(len(self._v.zonen) - 1)
		except Exception:
			log.error("NVZoom: Zone nicht angelegt", exc_info=True)
			self._d.Show()

	def _beiUmbenennen(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		dlg = wx.TextEntryDialog(self, _("Neuer Name der Zone:"), _("Zone umbenennen"), self._v.zonen[i].name)
		try:
			if dlg.ShowModal() != wx.ID_OK:
				return
			rest = self._v.zonen[:i] + self._v.zonen[i + 1:]
			self._v.zonen[i] = self._v.zonen[i]._replace(name=zn.eindeutigerName(rest, dlg.GetValue()))
		finally:
			dlg.Destroy()
		self._speichere(i)

	def _beiLoeschen(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		frage = wx.MessageDialog(self, _("Zone {name} löschen?").format(name=self._v.zonen[i].name), _("Zone löschen"), wx.YES_NO | wx.NO_DEFAULT | wx.ICON_QUESTION)
		try:
			if frage.ShowModal() != wx.ID_YES:
				return
		finally:
			frage.Destroy()
		del self._v.zonen[i]
		self._speichere(i)

	def _beiMelden(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		self._v.zonen[i] = self._v.zonen[i]._replace(aenderungen=self._melden.GetValue())
		self._speichere(i)

	def _beiLesen(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		zone = self._v.zonen[i]
		self._d.Close()  # sonst läge der Dialog selbst im vorgelesenen Bereich
		wx.CallLater(400, self._v.liesZone, zone, True)
