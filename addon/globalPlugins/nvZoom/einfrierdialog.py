# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Seite "Einfrieransichten" im Dialog "NVZoom verwalten" (verwalten.py, wx): Liste der Einfrieransichten, an/aus, Vergrößerung, Platz, live oder Standbild,
# neue anlegen (Bereich mit dem Auswahlfenster ziehen) und löschen. Jede Änderung wird sofort gespeichert und an die Lupe geschickt.
# Die Liste und ihre Speicherung stehen in einfrieren.py. Alles sind normale Windows-Bedienelemente, damit NVDA sie ansagen kann.

from __future__ import annotations

import gui
import wx
from logHandler import log

from . import einfrieren as ef, sprichwerkzeug

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p


class EinfrierSeite(wx.Panel):
	"""Reiter "Einfrieransichten". `dialog` ist der Dialog "NVZoom verwalten" (wird beim Auswählen eines Bereichs kurz versteckt)."""

	def __init__(self, eltern, plugin, dialog) -> None:
		super().__init__(eltern)
		self._p = plugin
		self._d = dialog
		wurzel = wx.BoxSizer(wx.VERTICAL)
		beschriftung = wx.StaticText(self, label=_("&Einfrieransichten:"))  # steht vor der Liste, damit Alt+E in die Liste springt
		self._liste = wx.ListBox(self, name=_("Einfrieransichten"), size=wx.Size(self.FromDIP(520), self.FromDIP(140)))
		wurzel.Add(beschriftung, 0, wx.LEFT | wx.TOP | wx.RIGHT, 10)
		wurzel.Add(self._liste, 1, wx.EXPAND | wx.ALL, 10)
		self._info = wx.StaticText(self, label="")
		wurzel.Add(self._info, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		self._an = wx.CheckBox(self, label=_("Einfrieransicht &an"))
		wurzel.Add(self._an, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		raster = wx.FlexGridSizer(2, 2, 6, 8)
		self._zoomListe = wx.Choice(self, choices=[_("{zoom}-fach").format(zoom=ef.zahlText(z)) for z in ef.ZOOM_STUFEN], name=_("Vergrößerung"))
		self._platz = wx.Choice(self, choices=[_(n) for n in ef.PLAETZE], name=_("Platz"))
		for text, feld in ((_("&Vergrößerung:"), self._zoomListe), (_("&Platz in der Lupe:"), self._platz)):
			raster.Add(wx.StaticText(self, label=text), 0, wx.ALIGN_CENTER_VERTICAL)
			raster.Add(feld, 0)
		wurzel.Add(raster, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		self._stand = wx.CheckBox(self, label=_("&Standbild (das Bild bleibt stehen; sonst live)"))
		wurzel.Add(self._stand, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		knoepfe = wx.BoxSizer(wx.HORIZONTAL)
		self._neu = wx.Button(self, label=_("&Neue Einfrieransicht …"))
		self._loeschen = wx.Button(self, label=_("&Löschen"))
		for k in (self._neu, self._loeschen):
			knoepfe.Add(k, 0, wx.RIGHT, 8)
		wurzel.Add(knoepfe, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, 10)
		self.SetSizerAndFit(wurzel)
		for feld, kurz in (
			(self._liste, _("Die angelegten Einfrieransichten. Eine Einfrieransicht ist ein Kasten in der Lupe, der einen festen Bildschirmbereich zeigt. Wählen Sie hier die, die Sie ändern wollen.")),
			(self._an, _("Zeigt die gewählte Einfrieransicht in der Lupe oder blendet sie aus. Nützlich, wenn Sie den Kasten nur zeitweise brauchen.")),
			(self._zoomListe, _("Wie stark der Kasten seinen Bereich vergrößert. Nützlich, wenn der Bereich kleiner oder größer erscheinen soll als die übrige Lupe.")),
			(self._platz, _("In welcher Ecke der Lupe der Kasten steht. Nützlich, damit er nichts verdeckt, was Sie lesen.")),
			(self._stand, _("Das Bild bleibt stehen, statt dem Bildschirm zu folgen. Nützlich für Werte, die Sie in Ruhe lesen wollen.")),
			(self._neu, _("Legt eine neue Einfrieransicht an: Sie ziehen einen Bereich auf dem Bildschirm auf. Nützlich für Bereiche, die Sie ständig im Blick haben wollen.")),
			(self._loeschen, _("Löscht die gewählte Einfrieransicht nach Rückfrage. Nützlich, wenn Sie den Kasten nicht mehr brauchen.")),
		):
			feld.SetToolTip(kurz)
		self._neu.Bind(wx.EVT_BUTTON, self._beiNeu)
		self._loeschen.Bind(wx.EVT_BUTTON, self._beiLoeschen)
		self._an.Bind(wx.EVT_CHECKBOX, self._beiAenderung)
		self._stand.Bind(wx.EVT_CHECKBOX, self._beiAenderung)
		self._zoomListe.Bind(wx.EVT_CHOICE, self._beiAenderung)
		self._platz.Bind(wx.EVT_CHOICE, self._beiAenderung)
		self._liste.Bind(wx.EVT_LISTBOX, lambda e: self._zeigeAuswahl())
		self._fuelle()

	# --- Anzeige ---

	def _zeilen(self) -> list:
		return [ef.beschreibung(a, i + 1) for i, a in enumerate(self._p._einfrierListe)]

	def _fuelle(self, wahl: int = 0) -> None:
		self._liste.Set(self._zeilen())
		if self._p._einfrierListe:
			self._liste.SetSelection(max(0, min(wahl, len(self._p._einfrierListe) - 1)))
		self._zeigeAuswahl()

	def _gewaehlt(self) -> int:
		i = self._liste.GetSelection()
		return i if i != wx.NOT_FOUND and i < len(self._p._einfrierListe) else -1

	def _zeigeAuswahl(self) -> None:
		i = self._gewaehlt()
		hat = i >= 0
		for k in (self._an, self._zoomListe, self._platz, self._stand, self._loeschen):
			k.Enable(hat)
		self._neu.Enable(len(self._p._einfrierListe) < self._p._einfrierMax())
		if hat:
			a = self._p._einfrierListe[i]
			self._an.SetValue(a.an)
			self._stand.SetValue(a.standbild)
			z = ef.zoomBegrenze(a.vergroesserung)
			self._zoomListe.SetSelection(min(range(len(ef.ZOOM_STUFEN)), key=lambda k: abs(ef.ZOOM_STUFEN[k] - z)))
			self._platz.SetSelection(ef.platzBegrenze(a.platz))
			self._infoSetzen(_("Bereich links {links}, oben {oben}, rechts {rechts}, unten {unten}. Der Kasten ist höchstens 45 Prozent der Lupe hoch und 45 Prozent breit, bei breiten Bereichen bis 95 Prozent.").format(
				links=a.quelle[0], oben=a.quelle[1], rechts=a.quelle[2], unten=a.quelle[3]))
		else:
			self._infoSetzen(_("Es sind keine Einfrieransichten angelegt. Mit der Schaltfläche Neue Einfrieransicht einen Bereich des Bildschirms wählen (oder in der Lupen-Schicht Strg+F)."))
		self.Layout()

	def _infoSetzen(self, text: str) -> None:
		"""Hinweistext umbrochen auf die Breite der Liste (Runde 47: ohne Umbruch wurde der Dialog "NVZoom verwalten" bei 150 %
		breiter als der Bildschirm, 1920 px - der Knopf Schließen lag teils außerhalb)."""
		self._info.SetLabel(" ".join(text.split()))  # alte Umbrüche weg (GetLabel liefert den umbrochenen Text), dann neu umbrechen
		self._info.Wrap(self.FromDIP(520))

	def fokus(self) -> None:
		self._liste.SetFocus()

	def inhalt(self) -> list:
		"""Für die Prüfung: die Zeilen der Liste."""
		return list(self._liste.GetStrings())

	# --- Aktionen ---

	def _speichere(self, wahl: int) -> None:
		if not self._p._einfrierSpeichern():
			wx.MessageBox(_("Die Einfrieransichten konnten nicht gespeichert werden."), "NVZoom", wx.OK | wx.ICON_ERROR, self)
		self._fuelle(wahl)

	def _beiAenderung(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		alt = self._p._einfrierListe[i]
		z = ef.ZOOM_STUFEN[max(0, self._zoomListe.GetSelection())]
		p = max(0, self._platz.GetSelection())
		self._p._einfrierListe[i] = alt._replace(an=self._an.GetValue(), standbild=self._stand.GetValue(), vergroesserung=z, platz=p)
		self._speichere(i)
		if not self._p._laeuft():
			self._infoSetzen(self._info.GetLabel() + " " + _("Die Lupe ist aus; die Einfrieransichten erscheinen, sobald sie an ist."))

	def _beiNeu(self, evt) -> None:
		if len(self._p._einfrierListe) >= self._p._einfrierMax():
			wx.MessageBox(_("Es sind höchstens {anzahl} Einfrieransichten möglich.").format(anzahl=self._p._einfrierMax()), "NVZoom", wx.OK | wx.ICON_INFORMATION, self)
			return
		self._d.Hide()
		if not sprichwerkzeug.waehleBereich(self._beiBereich, _("NVZoom Einfrieransicht anlegen"), _(ef.NEU_ANLEITUNG)):
			self._d.Show()

	def _beiBereich(self, rect) -> None:
		try:
			if rect is not None:
				self._p._einfrierAnlegen(rect)
		except Exception:
			log.error("NVZoom: Einfrieransicht nicht angelegt", exc_info=True)
		self._d.Show()
		self._d.Raise()
		self._fuelle(len(self._p._einfrierListe) - 1)

	def _beiLoeschen(self, evt) -> None:
		i = self._gewaehlt()
		if i < 0:
			return
		frage = wx.MessageDialog(self, _("Einfrieransicht {nr} löschen?").format(nr=i + 1), _("Einfrieransicht löschen"), wx.YES_NO | wx.NO_DEFAULT | wx.ICON_QUESTION)
		try:
			if frage.ShowModal() != wx.ID_YES:
				return
		finally:
			frage.Destroy()
		del self._p._einfrierListe[i]
		self._speichere(i)
