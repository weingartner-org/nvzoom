# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - das Auswahlfenster für Sprich-Werkzeug und Zonen (wx): durchsichtig, über dem ganzen Bildschirm, Fadenkreuz als Mauszeiger.
# Die Rechenlogik (Rahmen verschieben, Größe ändern, Zug auswerten) steht in sprichwerkzeug.py und ist dort geprüft.
# Das Fenster wird erst beim ersten Gebrauch geladen. Es wird nicht von der Lupe ausgenommen: man sieht es vergrößert.

from __future__ import annotations

import ui
import wx
from logHandler import log

from . import sprichwerkzeug as sw
try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

_ALPHA = 120  # Durchsichtigkeit des ganzen Fensters (0 bis 255)
_GELB = wx.Colour(255, 210, 63)


class AuswahlFenster(wx.Frame):
	def __init__(self, bildschirm, beiFertig, titel: str, anleitung: str) -> None:
		super().__init__(None, title=titel, style=wx.NO_BORDER | wx.STAY_ON_TOP | wx.FRAME_NO_TASKBAR)
		self._bs = tuple(int(v) for v in bildschirm)
		self._beiFertig = beiFertig
		self._anleitung = anleitung
		self._rahmen = None  # (links, oben, rechts, unten) in Bildschirmpixeln
		self._zug = None  # Startpunkt des Ziehens
		self._fertig = False
		self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
		self.SetCursor(wx.Cursor(wx.CURSOR_CROSS))
		self.Bind(wx.EVT_PAINT, self._beiMalen)
		self.Bind(wx.EVT_LEFT_DOWN, self._beiLinksUnten)
		self.Bind(wx.EVT_LEFT_UP, self._beiLinksOben)
		self.Bind(wx.EVT_MOTION, self._beiBewegen)
		self.Bind(wx.EVT_RIGHT_DOWN, lambda e: self._beende(None))
		self.Bind(wx.EVT_CHAR_HOOK, self._beiTaste)
		self.Bind(wx.EVT_MOUSE_CAPTURE_LOST, lambda e: None)

	def zeigen(self) -> None:
		l, o, r, u = self._bs
		self.SetSize(l, o, r - l, u - o)
		self.SetTransparent(_ALPHA)
		self.Show()
		self.Raise()
		self.SetFocus()
		self._zeigeHinweis()

	def _zeigeHinweis(self) -> None:
		"""Anleitung als kräftiges Schild neben der Maus: oben links lag sie außerhalb des vergrößerten Ausschnitts und war halb durchsichtig
		(Volltest 27.10.: "kein sichtbarer Hinweis"). Verschwindet beim Ziehen und mit dem Fenster."""
		try:
			self._hinweis = wx.PopupWindow(self)
			self._hinweis.SetBackgroundColour(wx.Colour(0, 0, 0))
			# kurz: die lange Anleitung spricht NVDA; vergrößert muss das Schild in den Ausschnitt passen
			text = wx.StaticText(self._hinweis, label=_("Bereich mit der Maus aufziehen.\nEscape bricht ab."))
			text.SetForegroundColour(_GELB)
			text.SetFont(wx.Font(wx.FontInfo(14).Bold()))
			rand = self.FromDIP(12)
			b, h = text.GetBestSize()
			text.SetPosition((rand, rand))
			self._hinweis.SetSize(b + 2 * rand, h + 2 * rand)
			mx, my = self._maus()
			x = min(mx + self.FromDIP(56), self._bs[2] - b - 2 * rand)
			y = min(my + self.FromDIP(40), self._bs[3] - h - 2 * rand)
			self._hinweis.SetPosition((x, y))
			self._hinweis.Show()
		except Exception:
			self._hinweis = None
			log.debugWarning("NVZoom: Hinweis des Auswahlfensters nicht gezeigt", exc_info=True)

	def _versteckeHinweis(self) -> None:
		h, self._hinweis = getattr(self, "_hinweis", None), None
		if h is not None:
			try:
				h.Destroy()
			except Exception:
				pass

	# --- Zeichnen ---

	def _beiMalen(self, evt) -> None:
		dc = wx.AutoBufferedPaintDC(self)
		dc.SetBackground(wx.Brush(wx.Colour(12, 12, 12)))
		dc.Clear()
		if self._rahmen is not None:
			l, o, r, u = self._rahmen
			p1 = self.ScreenToClient(wx.Point(l, o))
			p2 = self.ScreenToClient(wx.Point(r, u))
			dc.SetBrush(wx.Brush(wx.Colour(255, 255, 255)))
			dc.SetPen(wx.Pen(_GELB, 4))
			dc.DrawRectangle(p1.x, p1.y, p2.x - p1.x, p2.y - p1.y)
		dc.SetFont(wx.Font(wx.FontInfo(20).Bold()))
		dc.SetTextForeground(wx.Colour(255, 255, 255))
		dc.DrawLabel(self._anleitung, wx.Rect(24, 12, max(200, self.GetClientSize().width - 48), 140), wx.ALIGN_LEFT | wx.ALIGN_TOP)

	# --- Maus ---

	def _maus(self) -> tuple[int, int]:
		p = wx.GetMousePosition()
		return (p.x, p.y)

	def _beiLinksUnten(self, evt) -> None:
		if not self.HasCapture():
			self.CaptureMouse()
		self._zug = self._maus()
		self._rahmen = None
		self._versteckeHinweis()
		self.Refresh()

	def _beiBewegen(self, evt) -> None:
		if self._zug is None or not evt.LeftIsDown():
			return
		a, b = self._zug, self._maus()
		self._rahmen = (min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1]))
		self.Refresh()

	def _beiLinksOben(self, evt) -> None:
		if self.HasCapture():
			self.ReleaseMouse()
		if self._zug is None:
			return
		a, b = self._zug, self._maus()
		self._zug = None
		self._beende(sw.bereichAusZug(a, b, self._bs))

	# --- Tastatur ---

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		if code == wx.WXK_ESCAPE:
			self._beende(None)
			return
		if code in (wx.WXK_RETURN, wx.WXK_NUMPAD_ENTER, wx.WXK_SPACE):
			if self._rahmen is None:
				ui.message(_("Zuerst mit den Pfeiltasten einen Rahmen aufziehen oder mit der Maus einen Bereich ziehen"))
			else:
				self._beende(self._rahmen)
			return
		richtungen = {wx.WXK_LEFT: (-1, 0), wx.WXK_RIGHT: (1, 0), wx.WXK_UP: (0, -1), wx.WXK_DOWN: (0, 1)}
		if code in richtungen:
			dx, dy = richtungen[code]
			schritt = sw.tastenSchritt(evt.ControlDown())
			if self._rahmen is None:
				self._rahmen = sw.rahmenStart(self._maus(), self._bs)
			elif evt.ShiftDown():
				self._rahmen = sw.rahmenGroesse(self._rahmen, dx * schritt, dy * schritt, self._bs)
			else:
				self._rahmen = sw.rahmenVerschieben(self._rahmen, dx * schritt, dy * schritt, self._bs)
			self.Refresh()
			ui.message(sw.beschreibung(self._rahmen))
			return
		evt.Skip()

	# --- Ende ---

	def _beende(self, rechteck) -> None:
		if self._fertig:
			return
		self._fertig = True
		self._versteckeHinweis()
		wx.CallAfter(self._schliesse, rechteck)

	def _schliesse(self, rechteck) -> None:
		try:
			if self.HasCapture():
				self.ReleaseMouse()
			self.Hide()
			self.Destroy()
		except Exception:
			log.debugWarning("NVZoom: Auswahlfenster nicht geschlossen", exc_info=True)
		self._beiFertig(rechteck)

	def abbrechen(self) -> None:
		"""Von außen schließen, ohne Ergebnis (Add-on wird beendet)."""
		if not self._fertig:
			self._fertig = True
			self._versteckeHinweis()
			try:
				if self.HasCapture():
					self.ReleaseMouse()
				self.Destroy()
			except Exception:
				pass
