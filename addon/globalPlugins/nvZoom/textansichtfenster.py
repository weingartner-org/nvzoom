# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Fenster der Textansicht (wx). Die Steuerung und die reine Logik stehen in textansicht.py; dieses Modul wird erst beim Öffnen geladen.
#
# Zwei Arten: Prompter (ein großes, schreibgeschütztes Textfeld; das gesprochene Wort ist farbig unterlegt) und Ticker (eine Zeile, die von rechts
# nach links läuft, selbst gezeichnet). Das Textfeld ist ein normales Windows-Textfeld, damit NVDA den Text lesen kann; im Ticker-Modus steht es klein
# unter dem Band. Alle Tasten gehören dem Fenster (Leertaste, Pfeile, Plus/Minus, Escape); NVDA-Befehle bleiben möglich.

from __future__ import annotations

import wx
from logHandler import log

from . import textansicht as ta

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

_TICKER_MS = 30
_TICKER_TEMPO = 4.0  # Pixel je Takt, wenn der Ticker ohne Vorlesen läuft
_VORSCHAU_ZEICHEN = 90  # so weit hinter dem Wort wird das Textfeld mindestens sichtbar gehalten (zwei, drei Zeilen Vorschau)
_RAND = 24


def _farbe(hexText: str) -> wx.Colour:
	return wx.Colour(int(hexText[1:3], 16), int(hexText[3:5], 16), int(hexText[5:7], 16))


class _Band(wx.Panel):
	"""Das Ticker-Band: eine Zeile, selbst gezeichnet, läuft von rechts nach links; das gesprochene Wort ist unterlegt."""

	def __init__(self, parent, zeile: str, spannen, schrift: str, groesse: int, schriftFarbe: str, grundFarbe: str, markeFarbe: str) -> None:
		super().__init__(parent, style=wx.BORDER_NONE)
		self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
		self.SetCanFocus(False)
		self.zeile, self.spannen = zeile, list(spannen)
		self.schriftName = schrift
		self.farben = (_farbe(schriftFarbe), _farbe(grundFarbe), _farbe(markeFarbe))
		self.kanten: list[int] = []
		self.index = 0
		self.scroll = 0.0
		self.ziel = 0.0
		self.laeuft = False  # True: gleichmäßiger Lauf (ohne Vorlesen)
		self.setzeGroesse(groesse)
		self.Bind(wx.EVT_PAINT, self._beiMalen)
		self.Bind(wx.EVT_SIZE, lambda e: (self._neuesZiel(), self.Refresh(), e.Skip()))
		self._timer = wx.Timer(self)
		self.Bind(wx.EVT_TIMER, self._beiTakt, self._timer)
		self._timer.Start(_TICKER_MS)

	def beenden(self) -> None:
		try:
			self._timer.Stop()
		except Exception:
			pass

	def setzeGroesse(self, groesse: int) -> None:
		self.font = wx.Font(wx.FontInfo(groesse).FaceName(self.schriftName))
		dc = wx.ClientDC(self)
		dc.SetFont(self.font)
		self.kanten = [int(k) for k in dc.GetPartialTextExtents(self.zeile)] if self.zeile else []
		self.textHoehe = dc.GetTextExtent("Hg")[1]
		self._neuesZiel()
		self.Refresh()

	def _wortLinksRechts(self, i: int) -> tuple[int, int]:
		if not self.spannen or not self.kanten:
			return 0, 0
		a, b = self.spannen[max(0, min(i, len(self.spannen) - 1))]
		return (self.kanten[a - 1] if a > 0 else 0), (self.kanten[b - 1] if b > 0 else 0)

	def _neuesZiel(self) -> None:
		links, _rechts = self._wortLinksRechts(self.index)
		self.ziel = ta.tickerZiel(links, self.GetClientSize().width)

	def setzeIndex(self, i: int) -> None:
		self.index = i
		self._neuesZiel()

	def _beiTakt(self, evt) -> None:
		alt = self.scroll
		if self.laeuft:
			ende = float(self.kanten[-1]) if self.kanten else 0.0
			self.scroll = min(ende, self.scroll + _TICKER_TEMPO)
		else:
			self.scroll = ta.tickerSchritt(self.scroll, self.ziel)
		if self.scroll != alt:
			self.Refresh(False)

	def _beiMalen(self, evt) -> None:
		dc = wx.AutoBufferedPaintDC(self)
		schrift, grund, marke = self.farben
		dc.SetBackground(wx.Brush(grund))
		dc.Clear()
		if not self.zeile or not self.kanten:
			return
		breite, hoehe = self.GetClientSize()
		dc.SetFont(self.font)
		dc.SetTextForeground(schrift)
		y = max(0, (hoehe - self.textHoehe) // 2)
		x0 = _RAND - self.scroll
		von, bis = ta.sichtbareZeichen(self.kanten, self.scroll - _RAND, self.scroll - _RAND + breite)
		links, rechts = self._wortLinksRechts(self.index)
		if rechts > links and x0 + rechts > 0 and x0 + links < breite:
			dc.SetBrush(wx.Brush(marke))
			dc.SetPen(wx.TRANSPARENT_PEN)
			dc.DrawRectangle(int(x0 + links) - 8, y - 6, int(rechts - links) + 16, self.textHoehe + 12)
		if bis > von:
			anfang = self.kanten[von - 1] if von > 0 else 0
			dc.DrawText(self.zeile[von:bis], int(x0 + anfang), y)


class TextFenster(wx.Frame):
	def __init__(self, steuerung, text: str, woerter, positionen, ticker, art: int, platz: int, schrift: str, groesse: int,
			schriftFarbe: str, grundFarbe: str, markeFarbe: str, mitSprache: bool) -> None:
		# Nicht "immer oben": sonst klappt eine automatisch ausgeblendete Taskleiste nicht darüber auf (die Arbeitsfläche ist dann der ganze Bildschirm).
		# Wer das Fenster verlässt, schließt es ohnehin (_beiAktivieren).
		super().__init__(None, title=_("NVZoom Textansicht"), style=wx.NO_BORDER | wx.FRAME_NO_TASKBAR)
		self._st = steuerung
		self.endgueltig = False
		self.art, self.platz = art, platz
		self._text, self._pos = text, positionen
		self._laenge16 = len(text.encode("utf-16-le")) // 2
		self._schriftName, self._groesse = schrift, groesse
		self._farben = (_farbe(schriftFarbe), _farbe(grundFarbe), _farbe(markeFarbe))
		self._marke: int | None = None
		self._mitSprache = mitSprache
		self._aktiviert = False
		self.SetBackgroundColour(self._farben[1])
		wurzel = wx.Panel(self)
		wurzel.SetBackgroundColour(self._farben[1])
		self.text = wx.TextCtrl(wurzel, style=wx.TE_MULTILINE | wx.TE_READONLY | wx.TE_RICH2 | wx.BORDER_NONE, name=_("Text"))
		self.band = None
		raster = wx.BoxSizer(wx.VERTICAL)
		if art == ta.ART_TICKER:
			zeile, spannen = ticker
			self.band = _Band(wurzel, zeile, spannen, schrift, groesse, schriftFarbe, grundFarbe, markeFarbe)
			self.band.laeuft = not mitSprache
			raster.Add(self.band, 1, wx.EXPAND)
			raster.Add(self.text, 0, wx.EXPAND | wx.ALL, 8)
			self.text.SetMinSize(wx.Size(-1, self.FromDIP(120)))
		else:
			raster.Add(self.text, 1, wx.EXPAND | wx.ALL, _RAND)
		wurzel.SetSizer(raster)
		rahmen = wx.BoxSizer(wx.VERTICAL)
		rahmen.Add(wurzel, 1, wx.EXPAND)
		self.SetSizer(rahmen)
		self._fuelleText()
		self.Bind(wx.EVT_CHAR_HOOK, self._beiTaste)
		self.Bind(wx.EVT_CLOSE, self._beiSchliessen)
		self.Bind(wx.EVT_ACTIVATE, self._beiAktivieren)

	# --- Text und Schrift ---

	def _textSchrift(self) -> wx.Font:
		# Prompter: die gewählte Größe; Ticker: das Textfeld unter dem Band ist klein (nur zum Lesen mit NVDA)
		punkt = self._groesse if self.art == ta.ART_PROMPTER else 14
		return wx.Font(wx.FontInfo(punkt).FaceName(self._schriftName))

	def _fuelleText(self) -> None:
		schrift, grund, marke = self._farben
		font = self._textSchrift()
		t = self.text
		t.Freeze()
		try:
			t.SetBackgroundColour(grund)
			t.SetForegroundColour(schrift)
			t.SetFont(font)
			self._normal = wx.TextAttr(schrift, grund, font)
			self._markeAttr = wx.TextAttr(schrift, marke, font)
			t.SetDefaultStyle(self._normal)
			t.SetValue(self._text)
			t.SetStyle(0, self._laenge16, self._normal)
			t.SetInsertionPoint(0)
		finally:
			t.Thaw()
		self._marke = None

	def setzeGroesse(self, groesse: int, index: int) -> None:
		self._groesse = groesse
		self._fuelleText()
		if self.band is not None:
			self.band.setzeGroesse(groesse)
		self.zeigeWort(index)

	def zeigeWort(self, i: int) -> None:
		i = max(0, min(int(i), len(self._pos) - 1))
		if self.art == ta.ART_PROMPTER:
			t = self.text
			try:
				if self._marke is not None:
					a0, b0 = self._pos[self._marke]
					t.SetStyle(a0, b0, self._normal)
				a, b = self._pos[i]
				t.SetStyle(a, b, self._markeAttr)
				t.ShowPosition(min(self._laenge16, b + _VORSCHAU_ZEICHEN))
				t.ShowPosition(a)  # das Wort selbst bleibt sichtbar, auch wenn die Vorschau weit weg läge
			except Exception:
				log.debugWarning("NVZoom: Wort in der Textansicht nicht hervorgehoben", exc_info=True)
			self._marke = i
		elif self.band is not None:
			self.band.setzeIndex(i)

	def zeigeStatus(self, text: str) -> None:
		self.SetTitle(_("NVZoom Textansicht - {status}").format(status=text))

	def tickerUmschalten(self) -> bool:
		"""Ticker ohne Vorlesen: Lauf anhalten oder fortsetzen. True = läuft."""
		if self.band is None:
			return False
		self.band.laeuft = not self.band.laeuft
		return self.band.laeuft

	# --- Anzeige ---

	def zeigen(self) -> None:
		anzeige = wx.Display.GetFromPoint(wx.GetMousePosition())
		if anzeige == wx.NOT_FOUND:
			anzeige = 0
		g = wx.Display(anzeige).GetClientArea()  # Arbeitsfläche: die Taskleiste bleibt frei und erreichbar (vorher deckte das Vollbild sie zu)
		l, o, b, h = ta.fensterRechteck((g.x, g.y, g.x + g.width, g.y + g.height), self.platz)
		self.SetSize(l, o, b, h)
		self.Layout()
		self.Show()
		self.Raise()
		self.text.SetFocus()
		self.zeigeStatus(_("Liest") if self._mitSprache else _("Text"))

	# --- Eingaben ---

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		zeichen = evt.GetUnicodeKey()
		if evt.ControlDown() or evt.AltDown():
			evt.Skip()
			return
		st = self._st
		if code == wx.WXK_ESCAPE:
			st.schliessen()
		elif code == wx.WXK_SPACE:
			st.leertaste()
		elif code == wx.WXK_LEFT:
			st.wortZurueck()
		elif code == wx.WXK_RIGHT:
			st.wortVor()
		elif code == wx.WXK_UP:
			st.satzZurueck()
		elif code == wx.WXK_DOWN:
			st.satzVor()
		elif code in (wx.WXK_ADD, wx.WXK_NUMPAD_ADD) or zeichen == ord("+"):
			st.groesser()
		elif code in (wx.WXK_SUBTRACT, wx.WXK_NUMPAD_SUBTRACT) or zeichen == ord("-"):
			st.kleiner()
		elif code == wx.WXK_F1:
			st.hilfe()
		else:
			evt.Skip()

	def _beiAktivieren(self, evt) -> None:
		# Wer das Fenster verlässt, soll nicht von einem Vollbild-Fenster "immer oben" ausgesperrt werden: es schließt sich dann.
		if evt.GetActive():
			self._aktiviert = True
		elif self._aktiviert and not self.endgueltig:
			wx.CallAfter(self._st.schliessen)
		evt.Skip()

	def _beiSchliessen(self, evt) -> None:
		if self.endgueltig or not evt.CanVeto():
			if self.band is not None:
				self.band.beenden()
			self.Destroy()
			return
		evt.Veto()
		self._st.schliessen()
