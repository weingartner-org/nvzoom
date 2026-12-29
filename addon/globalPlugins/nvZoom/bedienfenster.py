# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bedienfenster (wie ZoomTexts Werkzeugleiste): Reiter Lupe, Lesen, Zeiger, Farben, Werkzeuge; je Reiter bis zu 8 Kacheln.
#
# Grundsätze:
# - Eine Kachel löst dieselbe Funktion aus wie ihre Taste (dieselben Skripte, dieselben Ansagen). Die Auswahlliste einer Kachel
#   setzt den gewählten Wert direkt und wendet ihn an.
# - Eine Kachel ist schlank und zeigt alles auf einen Blick (Rückmeldung 27.11.: die Laschen beim Darüberfahren waren nicht gut):
#   oben Symbol, Name und rechts die Taste in einem Tastenrahmen, darunter der Wert (fett) und bei Auswahl-Kacheln der Listenpfeil.
#   Knöpfe mit Taste (Zoom −/+, Lupe an/aus) zeigen ihre Taste klein mit im Knopf. Kein Schild, kein Mouse-over.
# - Alles ist selbst gezeichnet (für Farben und Größen wie im Entwurf); NVDA erfährt Name, Rolle, Zustand und Taste über wx.Accessible.
#   Bedienung ohne Maus: Tab/Umschalt+Tab, Leertaste/Eingabe, Alt+Pfeil runter oder F4 öffnet die Auswahlliste (selbst gezeichnet, Klasse Auswahlliste), Escape verkleinert das Fenster zum schwebenden Knopf.

from __future__ import annotations

import ctypes
import ctypes.wintypes
import time

import config
import ui
import wx
from logHandler import log

from . import bedienmodell as bm
from . import logik
from . import vorlesen
from .programme import leseBasis, schreibeBasis

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p


def handbuchOeffnen() -> None:
	"""Öffnet das Handbuch (doc/<sprache>/readme.html, im Manifest als docFileName eingetragen) im Standard-Browser."""
	try:
		from .sicher import istSicher

		if istSicher():  # Anmeldebildschirm: kein Browser, kein fremdes Programm
			ui.message(_("Auf diesem sicheren Bildschirm nicht möglich"))
			return
	except ImportError:
		pass
	try:
		import os
		import addonHandler

		pfad = addonHandler.getCodeAddon().getDocFilePath()
		if pfad:
			os.startfile(pfad)
			return
	except Exception:
		log.error("NVZoom: Handbuch nicht geöffnet", exc_info=True)
	ui.message(_("Das Handbuch wurde nicht gefunden."))

_REITER = (("lupe", N_("Lupe")), ("lesen", N_("Lesen")), ("zeiger", N_("Zeiger")), ("farben", N_("Farben")), ("programme", N_("Bildschirm teilen")),
	("werkzeuge", N_("Werkzeuge")))  # Namen deutsch, Anzeige mit _(); "programme" zeigt statt der Kacheln die Liste der Programme (ProgrammSeite)
_PFEILTASTEN = (wx.WXK_LEFT, wx.WXK_RIGHT, wx.WXK_UP, wx.WXK_DOWN)
_KACHELN = 6  # höchstens sechs Kacheln je Reiter (Gitter 2 x 3)
_AKTUALISIEREN_MS = 600


def _fensterTitel() -> str:
	"""'NVZoom 0.2.0': die Versionsnummer aus dem Manifest im Fenstertitel, damit bei jeder Rückmeldung klar ist, welche Fassung läuft."""
	try:
		import addonHandler

		version = str(addonHandler.getCodeAddon().manifest["version"] or "").strip()
	except Exception:
		version = ""
	name = f"NVZoom {version}" if version else "NVZoom"
	return _("{name} (Tasten: NVDA+Z, dann die Taste der Kachel)").format(name=name)   # der Tastenhinweis stand bis 0.2.36 in der Fußzeile


def zoomGesprochen(anzeige: str) -> str:
	"""'4×' / '1,25×' -> '4-fach' (deutsch) bzw. die Übersetzung von "{zoom}-fach"."""
	return _("{zoom}-fach").format(zoom=anzeige.replace("×", ""))


def _farbe(hexText: str) -> wx.Colour:
	return wx.Colour(*bm.farbe(hexText))


def _schrift(punkte: float) -> wx.Font:
	return wx.Font(wx.FontInfo(punkte).Bold().FaceName("Segoe UI"))


_pfadSpeicher: dict[str, list] = {}


def zeichneSymbol(gc: wx.GraphicsContext, name: str, x: float, y: float, groesse: float, farbe: str, dicke: float) -> None:
	d, kreise = bm.SYMBOLE.get(name, ("", ()))
	if d not in _pfadSpeicher:
		_pfadSpeicher[d] = bm.pfadTeile(d)
	s = groesse / 24.0
	gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(farbe)).Width(dicke).Cap(wx.CAP_ROUND).Join(wx.JOIN_ROUND)))
	gc.SetBrush(wx.TRANSPARENT_BRUSH)
	pfad = gc.CreatePath()
	for zug in _pfadSpeicher[d]:
		for schritt in zug:
			art = schritt[0]
			if art == "M":
				pfad.MoveToPoint(x + schritt[1] * s, y + schritt[2] * s)
			elif art == "L":
				pfad.AddLineToPoint(x + schritt[1] * s, y + schritt[2] * s)
			elif art == "C":
				w = schritt[1:]
				pfad.AddCurveToPoint(x + w[0] * s, y + w[1] * s, x + w[2] * s, y + w[3] * s, x + w[4] * s, y + w[5] * s)
			elif art == "Z":
				pfad.CloseSubpath()
	for cx, cy, r in kreise:
		pfad.AddCircle(x + cx * s, y + cy * s, r * s)
	gc.StrokePath(pfad)


def _kuerze(gc: wx.GraphicsContext, text: str, breite: float) -> str:
	if gc.GetTextExtent(text)[0] <= breite:
		return text
	while text and gc.GetTextExtent(text + "…")[0] > breite:
		text = text[:-1]
	return text + "…"


def _passeEinZeile(gc: wx.GraphicsContext, text: str, breite: float, farbe, groessen=(11, 10, 9)) -> str:
	"""Name einer Kachel in eine Zeile: erst in der größten Schrift, die passt, sonst in der kleinsten mit "…" gekürzt. Setzt die Schrift auf gc."""
	for groesse in groessen:
		gc.SetFont(_schrift(groesse), _farbe(farbe))
		if gc.GetTextExtent(text)[0] <= breite:
			return text
	return _kuerze(gc, text, breite)


# ---------- Zugang für NVDA ----------

if hasattr(wx, "Accessible"):

	class _Zugang(wx.Accessible):
		def __init__(self, ctrl) -> None:
			super().__init__(ctrl)
			self._c = ctrl

		def GetName(self, childId):
			return (wx.ACC_OK, self._c.zugangsName())

		def GetRole(self, childId):
			return (wx.ACC_OK, self._c.rolle)

		def GetState(self, childId):
			s = 0
			if self._c.AcceptsFocusFromKeyboard():
				s |= wx.ACC_STATE_SYSTEM_FOCUSABLE
			if self._c.HasFocus():
				s |= wx.ACC_STATE_SYSTEM_FOCUSED
			if self._c.ausgewaehlt():
				s |= wx.ACC_STATE_SYSTEM_SELECTED | wx.ACC_STATE_SYSTEM_SELECTABLE
			if not self._c.IsShownOnScreen():
				s |= wx.ACC_STATE_SYSTEM_INVISIBLE
			return (wx.ACC_OK, s)

		def GetDescription(self, childId):
			return (wx.ACC_OK, self._c.zugangsBeschreibung())

		def GetKeyboardShortcut(self, childId):
			return (wx.ACC_OK, self._c.zugangsTaste())

		def GetDefaultAction(self, childId):
			return (wx.ACC_OK, _("Drücken")) if self._c.AcceptsFocusFromKeyboard() else (wx.ACC_NOT_SUPPORTED, "")

		def DoDefaultAction(self, childId):
			wx.CallAfter(self._c.ausloesen)
			return wx.ACC_OK

else:
	_Zugang = None


class _Flaeche(wx.Control):
	"""Selbst gezeichnetes Bedienelement mit Tastatur, Fokus-Ring und Zugang für NVDA."""

	rolle = wx.ROLE_SYSTEM_PUSHBUTTON if hasattr(wx, "ROLE_SYSTEM_PUSHBUTTON") else 0
	fokussierbar = True

	def __init__(self, parent, fenster: "NVZoomFenster", groesse: tuple[int, int]) -> None:
		super().__init__(parent, style=wx.BORDER_NONE)
		self.fenster = fenster
		self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
		# Der Fokus-Ring (5 px) liegt AUSSEN um das Element (Rückmeldung 28.10.: "der lila Rahmen ist kleiner als der Schalter"): das Steuerelement ist um den Ring
		# größer als das Gezeichnete, das Element sitzt mittig, der Ring füllt den Rand. Nicht fokussierbare Anzeigen brauchen ihn nicht.
		self.ringPlatz = self.FromDIP(5) if self.fokussierbar else 0
		s = self.FromDIP(wx.Size(*groesse))
		self.SetInitialSize(wx.Size(s.width + 2 * self.ringPlatz, s.height + 2 * self.ringPlatz))
		self.Bind(wx.EVT_PAINT, self._beiMalen)
		self.Bind(wx.EVT_SET_FOCUS, self._beiFokus)
		self.Bind(wx.EVT_KILL_FOCUS, self._beiFokusWeg)
		if self.fokussierbar:
			self.Bind(wx.EVT_LEFT_UP, self._beiKlick)
			self.Bind(wx.EVT_KEY_DOWN, self._beiTaste)
		if _Zugang is not None:
			self.SetAccessible(_Zugang(self))

	def px(self, wert: float) -> float:
		"""Kommazahl in Bildpunkte (FromDIP nimmt nur ganze Zahlen)."""
		return wert * self.GetDPIScaleFactor()

	def AcceptsFocus(self) -> bool:
		return self.fokussierbar and self.IsShown()

	def AcceptsFocusFromKeyboard(self) -> bool:
		return self.AcceptsFocus()

	# für NVDA
	def zugangsName(self) -> str:
		return ""

	def zugangsBeschreibung(self) -> str:
		return ""

	def zugangsTaste(self) -> str:
		return ""

	def ausgewaehlt(self) -> bool:
		return False

	def ausloesen(self) -> None:
		pass

	def menue(self) -> None:
		pass

	def imMenueFeld(self, x: int, y: int) -> bool:
		return False

	def radius(self) -> float:
		"""Äußerer Eckenradius des gezeichneten Elements (der Ring setzt mit gleichem Umriss außen an)."""
		return self.FromDIP(12)

	def zeichne(self, gc: wx.GraphicsContext, b: float, h: float) -> None:
		raise NotImplementedError

	def _malZustand(self) -> tuple:
		"""Alles, wovon das Gezeichnete abhängt (Unterklassen ergänzen). Gleich = nicht neu malen."""
		return (self.zugangsName(), self.ausgewaehlt(), self.HasFocus(), self.IsEnabled(), self.GetClientSize().Get(),
			tuple(self.fenster.thema), self.GetParent().GetBackgroundColour().Get())

	def aktualisieren(self) -> None:
		# 29.11.2026 (Flackern): der Zeitgeber des Bedienfensters ruft das alle 600 ms für jedes Element. Früher malte jedes Element dann neu - die Lupe
		# bekam für das ganze Fenster Änderungs-Rechtecke und zeigte es jedes Mal kurz weich. Jetzt nur, wenn sich am Gezeichneten etwas geändert hat.
		try:
			zustand = self._malZustand()
		except Exception:
			zustand = object()  # unbekannt: sicherheitshalber neu malen
		if zustand == getattr(self, "_gemalterZustand", None):
			return
		self._gemalterZustand = zustand
		name = self.zugangsName()
		if self.GetLabel() != name:
			self.SetLabel(name)  # Fenstertext: Rückfall, falls wx.Accessible fehlt
		self.Refresh()

	def _beiMalen(self, evt) -> None:
		dc = wx.AutoBufferedPaintDC(self)
		dc.SetBackground(wx.Brush(self.GetParent().GetBackgroundColour()))
		dc.Clear()
		gc = wx.GraphicsContext.Create(dc)
		if gc is None:
			return
		b, h = self.GetClientSize()
		p = self.ringPlatz
		b, h = b - 2 * p, h - 2 * p  # das Element selbst
		try:
			gc.Translate(p, p)
			self.zeichne(gc, b, h)
			# Fokus-Ring 5 px, außen um das Element (gleicher Umriss, bündig; liegt im Rand des Steuerelements, ragt nie über Nachbarn).
			d = min(p, self.FromDIP(5)) if self.HasFocus() else 0
			if d:
				x, y, rb, rh, rr = bm.ringRechteck(b, h, self.radius(), d)
				gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(self.fenster.thema.fokus)).Width(d)))
				gc.SetBrush(wx.TRANSPARENT_BRUSH)
				gc.DrawRoundedRectangle(x, y, rb, rh, rr)
		except Exception:
			log.error("NVZoom: Zeichnen fehlgeschlagen", exc_info=True)

	def _beiFokus(self, evt) -> None:
		self.Refresh()
		evt.Skip()

	def _beiFokusWeg(self, evt) -> None:
		self.Refresh()
		evt.Skip()

	def _beiKlick(self, evt) -> None:
		x, y = evt.GetPosition()
		b, h = self.GetClientSize()
		if not (0 <= x < b and 0 <= y < h):
			return
		if self.imMenueFeld(x - self.ringPlatz, y - self.ringPlatz):
			self.menue()
		else:
			self.ausloesen()

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		if code in (wx.WXK_SPACE, wx.WXK_RETURN, wx.WXK_NUMPAD_ENTER) and not evt.HasAnyModifiers():
			self.ausloesen()
		elif (code == wx.WXK_DOWN and evt.AltDown()) or code in (wx.WXK_F4, wx.WXK_WINDOWS_MENU):
			self.menue()
		else:
			evt.Skip()


class Knopf(_Flaeche):
	"""Knopf mit Text und/oder Symbol. art: "normal", "akzent" (gelb), "reiter" (nur ausgewählt gefüllt)."""

	def __init__(self, parent, fenster, groesse, text: str = "", symbol: str = "", art: str = "normal", name: str = "",
			beiKlick=None, ausgewaehlt=None, schriftPt: float = 12, taste: str = "", direkt: str = "") -> None:
		# taste: Taste in der Schicht, direkt: Tastenkombination ohne Schicht (beide deutsche Schlüsseltexte, mit N_ markiert)
		self.text, self.symbol, self.art, self.name = text, symbol, art, name or text
		self.taste, self.direkt = taste, direkt
		self._beiKlickFn, self._ausgewaehltFn, self._pt = beiKlick, ausgewaehlt, schriftPt
		if art == "reiter" and hasattr(wx, "ROLE_SYSTEM_PAGETAB"):
			self.rolle = wx.ROLE_SYSTEM_PAGETAB
		super().__init__(parent, fenster, groesse)
		self.SetLabel(self.zugangsName())

	def radius(self) -> float:
		return self.FromDIP(10)

	def zugangsName(self) -> str:
		return self.name() if callable(self.name) else self.name

	def _malZustand(self) -> tuple:
		return super()._malZustand() + (self.text() if callable(self.text) else self.text, self.symbol, self.art)

	def ausgewaehlt(self) -> bool:
		return bool(self._ausgewaehltFn and self._ausgewaehltFn())

	def AcceptsFocusFromKeyboard(self) -> bool:
		# Reiter wie in Windows: Tab hält nur am gewählten, die Pfeiltasten wechseln (23.12.2026, vorher 13-mal Tab bis zur ersten Kachel)
		return self.AcceptsFocus() and (self.art != "reiter" or self.ausgewaehlt())

	def zugangsTaste(self) -> str:
		return bm.vollTaste(_(self.taste)) if self.taste else ""

	def ausloesen(self) -> None:
		if self._beiKlickFn:
			self._beiKlickFn()

	def zeichne(self, gc, b, h) -> None:
		t = self.fenster.thema
		gefuellt = self.art == "akzent" or self.ausgewaehlt()
		w = self.FromDIP(2)
		if self.art == "reiter" and not gefuellt:
			gc.SetPen(wx.TRANSPARENT_PEN)
			gc.SetBrush(wx.TRANSPARENT_BRUSH)
		else:
			gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.akzent if gefuellt else t.linie)).Width(w)))
			gc.SetBrush(wx.Brush(_farbe(t.akzent if gefuellt else t.kachel)))
		gc.DrawRoundedRectangle(w / 2, w / 2, b - w, h - w, self.radius() - w / 2)  # Rand bündig mit dem Umriss, auf dem der Ring ansetzt
		vorn = t.akzentText if gefuellt else t.text
		text = self.text() if callable(self.text) else self.text
		gc.SetFont(_schrift(self._pt), _farbe(vorn))
		tb, th = gc.GetTextExtent(text) if text else (0, 0)
		sg = self.FromDIP(22) if self.symbol else 0
		abstand = self.FromDIP(6) if self.symbol and text else 0
		x = (b - (sg + abstand + tb)) / 2
		if self.symbol:
			zeichneSymbol(gc, self.symbol, x, (h - sg) / 2, sg, vorn, self.px(2.4))
		if text:
			gc.DrawText(text, x + sg + abstand, (h - th) / 2)
		# Taste klein unten rechts im Knopf (Zoom −/+: ↓ / ↑), statt eines Schilds beim Darüberfahren
		hinweis = bm.tasteAnzeige(_(self.taste)) if self.taste else ""
		if hinweis:
			gc.SetFont(_schrift(9), _farbe(vorn))
			hb, hh = gc.GetTextExtent(hinweis)
			gc.DrawText(hinweis, b - hb - self.FromDIP(5), h - hh - self.FromDIP(2))


class AnAus(_Flaeche):
	"""Großer Schalter "An/Aus" der Lupe."""

	def radius(self) -> float:
		return self.FromDIP(11)

	def zugangsName(self) -> str:
		return _("Lupe: an") if self.fenster.lupeAn() else _("Lupe: aus")

	def zugangsTaste(self) -> str:
		return _("NVDA+Umschalt+W")  # 28.11.: direkte Taste wie die eingebaute NVDA-Lupe (vorher Strg+Eingabe, wirkte nur nach NVDA+Z)

	def ausloesen(self) -> None:
		self.fenster.lupeUmschalten()

	def zeichne(self, gc, b, h) -> None:
		t = self.fenster.thema
		an = self.fenster.lupeAn()
		grund, vorn, rand = (t.akzent, t.akzentText, t.akzent) if an else (t.kachel, t.text, t.linie)
		w = self.FromDIP(2)
		gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(rand)).Width(w)))
		gc.SetBrush(wx.Brush(_farbe(grund)))
		gc.DrawRoundedRectangle(w / 2, w / 2, b - w, h - w, self.radius() - w / 2)
		sb, sh = self.FromDIP(38), self.FromDIP(22)
		sx, sy = self.FromDIP(10), (h - sh) / 2
		gc.SetPen(wx.TRANSPARENT_PEN)
		gc.SetBrush(wx.Brush(_farbe(vorn if an else t.linie)))
		gc.DrawRoundedRectangle(sx, sy, sb, sh, sh / 2)
		k = sh - self.FromDIP(6)
		gc.SetBrush(wx.Brush(_farbe(grund if an else t.text)))
		gc.DrawEllipse(sx + (sb - k - self.FromDIP(3) if an else self.FromDIP(3)), sy + self.FromDIP(3), k, k)
		# rechts vom Schalter zwei Zeilen: Zustand (fett) und darunter klein die Taste
		x = sx + sb + self.FromDIP(8)
		text = _("An") if an else _("Aus")
		taste = "NVDA+⇧+W"  # kurz, damit es in den Knopf passt; angesagt wird "NVDA+Umschalt+W" (zugangsTaste)
		gc.SetFont(_schrift(9), _farbe(vorn))
		kb, kh = gc.GetTextExtent(taste)
		gc.SetFont(_schrift(12), _farbe(vorn))
		tb, th = gc.GetTextExtent(text)
		y = (h - th - kh) / 2
		gc.DrawText(text, x, y)
		gc.SetFont(_schrift(9), _farbe(vorn))
		gc.DrawText(taste, x, y + th)


class Anzeige(_Flaeche):
	"""Nicht fokussierbarer Text (Zoomwert)."""

	fokussierbar = False
	rolle = wx.ROLE_SYSTEM_STATICTEXT if hasattr(wx, "ROLE_SYSTEM_STATICTEXT") else 0

	def __init__(self, parent, fenster, groesse, art: str) -> None:
		self.art = art
		super().__init__(parent, fenster, groesse)

	def zugangsName(self) -> str:
		return self.fenster.zoomText()

	def zeichne(self, gc, b, h) -> None:
		t = self.fenster.thema
		if self.art == "zoom":
			gc.SetFont(_schrift(26), _farbe(t.text))
			text = self.fenster.zoomText()
			tb, th = gc.GetTextExtent(text)
			gc.DrawText(text, (b - tb) / 2, (h - th) / 2)


class Kachel(_Flaeche):
	def __init__(self, parent, fenster) -> None:
		self.d: Def | None = None
		super().__init__(parent, fenster, (218, 84))  # 218 breit: drei Kacheln füllen die Breite der Kopfzeile; 84 hoch (füllt die Höhe des Zoom-Blocks): zwei Zeilen (Symbol, Name, Taste / Wert)

	def setzeDef(self, d: "Def | None") -> None:
		self.d = d
		self.Show(d is not None)
		if d is not None:
			self.aktualisieren()

	def zugangsName(self) -> str:
		return bm.zugangsName(self.d.anzeigeName(), self.d.gesprochen()) if self.d else ""

	def _malZustand(self) -> tuple:
		d = self.d
		if d is None:
			return super()._malZustand() + (None,)
		return super()._malZustand() + (id(d), d.anzeigeName(), d.anzeige(), d.aktiv(), d.anzeigeTaste(), d.symbol, d.art)

	def zugangsBeschreibung(self) -> str:
		if not self.d:
			return ""
		teile = []
		if self.d.zusatz:
			teile.append(self.d.zusatz())
		if self.d.art == "wahl":
			teile.append(_("Auswahl mit Alt+Pfeil runter"))
		return ", ".join(t for t in teile if t)

	def zugangsTaste(self) -> str:
		return bm.vollTaste(self.d.anzeigeTaste()) if self.d else ""

	def ausloesen(self) -> None:
		if self.d:
			self.fenster.fuehreAus(self.d, None)

	def menue(self) -> None:
		if not self.d or self.d.art != "wahl":
			return
		d = self.d
		self.fenster.zeigeListe(self, [_(w) for w in d.werte()], d.index(), lambda i: self.fenster.fuehreAus(d, i), d.anzeigeName())

	def _menueFeld(self, b: float, h: float) -> tuple[float, float, float]:
		g = self.FromDIP(28)
		rand = self.FromDIP(8)
		return b - g - rand, h - g - rand, g

	def imMenueFeld(self, x, y) -> bool:
		if not self.d or self.d.art != "wahl":
			return False
		b, h = self.GetClientSize()
		b, h = b - 2 * self.ringPlatz, h - 2 * self.ringPlatz  # Element ohne Ring-Rand (x, y kommen schon ohne)
		mx, my, g = self._menueFeld(b, h)
		return x >= mx - self.FromDIP(4) and y >= my - self.FromDIP(4)

	def zeichne(self, gc, b, h) -> None:
		if not self.d:
			return
		t = self.fenster.thema
		aktiv = self.d.aktiv()
		gelb = t.akzent == t.text
		rand = self.FromDIP(3 if aktiv else 2)
		gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.akzent if (aktiv or gelb) else t.linie)).Width(rand)))
		gc.SetBrush(wx.Brush(_farbe(t.kachelAn if aktiv else t.kachel)))
		gc.DrawRoundedRectangle(rand / 2, rand / 2, b - rand, h - rand, self.radius() - rand / 2)
		innen = self.FromDIP(10)
		# Zeile 1: Symbol, Name, rechts die Taste im Tastenrahmen (immer sichtbar, auch lange Tasten - Pfeiltasten als ↓/↑)
		obenY, zeileH = self.FromDIP(9), self.FromDIP(24)
		sg = self.FromDIP(20)
		zeichneSymbol(gc, self.d.symbol, innen, obenY + (zeileH - sg) / 2, sg, t.akzent if aktiv else t.text, self.px(2.0))
		nameX = innen + sg + self.FromDIP(8)
		mx, my, mg = self._menueFeld(b, h)
		luecke = self.FromDIP(6)
		taste = bm.tasteAnzeige(self.d.anzeigeTaste())
		kb = kh = 0
		if taste:
			gc.SetFont(_schrift(11), _farbe(t.text))
			tb, th = gc.GetTextExtent(taste)
			pad = self.FromDIP(6)
			kb, kh = tb + 2 * pad, self.FromDIP(22)
		# Passt der Name neben der Taste nicht in 10 Punkt, rutscht die Taste in Zeile 2 (vor den Listenpfeil): Name lesbar statt winzig/gekürzt.
		gc.SetFont(_schrift(10), _farbe(t.text))
		tasteUnten = bool(taste) and gc.GetTextExtent(self.d.anzeigeName())[0] > b - innen - kb - luecke - nameX
		rechts = b - innen
		if taste:
			if tasteUnten:
				kx = (mx if self.d.art == "wahl" else b - innen + luecke) - luecke - kb
				ky = my + (mg - kh) / 2
			else:
				kx, ky = rechts - kb, obenY + (zeileH - kh) / 2
				rechts = kx - luecke
			gc.SetFont(_schrift(11), _farbe(t.text))
			gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.text)).Width(self.px(1.5))))
			gc.SetBrush(wx.TRANSPARENT_BRUSH)
			gc.DrawRoundedRectangle(kx, ky, kb, kh, self.FromDIP(5))
			gc.DrawText(taste, kx + pad, ky + (kh - th) / 2)
		name = _passeEinZeile(gc, self.d.anzeigeName(), rechts - nameX, t.text)
		nh = gc.GetTextExtent(name)[1]
		gc.DrawText(name, nameX, obenY + (zeileH - nh) / 2)
		# Zeile 2: Wert (fett, eine Zeile), rechts der Pfeil der Auswahlliste (und ggf. die Taste)
		menueBreite = 0
		if self.d.art == "wahl":
			gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.linie)).Width(self.px(1.5))))
			gc.SetBrush(wx.Brush(_farbe(t.grund)))
			gc.DrawRoundedRectangle(mx, my, mg, mg, self.FromDIP(7))
			pfeil = self.FromDIP(16)
			zeichneSymbol(gc, "pfeil", mx + (mg - pfeil) / 2, my + (mg - pfeil) / 2, pfeil, t.text, self.FromDIP(3))
			menueBreite = mg + luecke
		if tasteUnten:
			menueBreite += kb + luecke
		wert = _passeEinZeile(gc, self.d.anzeige(), b - 2 * innen - menueBreite, t.text, groessen=(14, 13, 12, 11))
		wh = gc.GetTextExtent(wert)[1]
		gc.DrawText(wert, innen, my + (mg - wh) / 2)


bm.SYMBOLE.setdefault("pfeil", ("M6 9l6 6 6-6", ()))
bm.SYMBOLE.setdefault("pfeilHoch", ("M6 15l6-6 6 6", ()))


# ---------- Auswahlliste (selbst gezeichnet, im Design des Fensters) ----------
# Bauart: ein eigenes Fenster (wx.Frame ohne Rand, immer oben, nicht in der Taskleiste, gehört dem Bedienfenster - wie dieses selbst) mit einer
# wx.VListBox (echtes Windows-Fenster mit Tastaturfokus, eigene Zeichnung). NVDA bekommt die Liste über wx.Accessible: Rolle Liste, Kinder
# Listeneinträge (Name, Zustand ausgewählt/angehakt, Beschreibung "2 von 5"); beim Markieren geht ein Fokusereignis an den Eintrag.

_EVENT_OBJECT_FOCUS = 0x8005
_OBJID_CLIENT = -4

if hasattr(wx, "Accessible"):

	class _ListenZugang(wx.Accessible):
		def __init__(self, ctrl) -> None:
			super().__init__(ctrl)
			self._c = ctrl

		def GetChildCount(self):
			return (wx.ACC_OK, len(self._c.texte))

		def GetChild(self, childId):
			return (wx.ACC_OK, None)  # einfache Kinder: nur über die Nummer ansprechbar

		def GetName(self, childId):
			if childId == 0:
				return (wx.ACC_OK, self._c.listenName)
			if 1 <= childId <= len(self._c.texte):
				return (wx.ACC_OK, self._c.texte[childId - 1])
			return (wx.ACC_NOT_IMPLEMENTED, "")

		def GetRole(self, childId):
			if childId == 0:
				return (wx.ACC_OK, getattr(wx, "ROLE_SYSTEM_LIST", 0))
			return (wx.ACC_OK, getattr(wx, "ROLE_SYSTEM_LISTITEM", 0))

		def GetState(self, childId):
			s = wx.ACC_STATE_SYSTEM_FOCUSABLE
			if childId == 0:
				if self._c.HasFocus():
					s |= wx.ACC_STATE_SYSTEM_FOCUSED
				return (wx.ACC_OK, s)
			s |= wx.ACC_STATE_SYSTEM_SELECTABLE
			if self._c.GetSelection() == childId - 1:
				s |= wx.ACC_STATE_SYSTEM_SELECTED | wx.ACC_STATE_SYSTEM_FOCUSED
			if self._c.aktuell == childId - 1:
				s |= wx.ACC_STATE_SYSTEM_CHECKED
			return (wx.ACC_OK, s)

		def GetDescription(self, childId):
			if childId == 0:
				return (wx.ACC_OK, "")
			return (wx.ACC_OK, self._c.beschreibung(childId - 1))

		def GetFocus(self):
			return (wx.ACC_OK, self._c.GetSelection() + 1, None)

else:
	_ListenZugang = None


class _Eintraege(wx.VListBox):
	"""Die Zeilen der Auswahlliste, selbst gezeichnet: Themenfarben, Schrift wie die Kachelwerte, Häkchen am aktuellen Wert, Markierung als abgerundetes Feld in der Fokusfarbe."""

	def __init__(self, parent, fenster: "NVZoomFenster", texte: list[str], aktuell: int, zeilenHoehe: int, listenName: str) -> None:
		self.fenster, self.texte, self.aktuell, self._zh, self.listenName = fenster, list(texte), aktuell, zeilenHoehe, listenName
		super().__init__(parent, style=wx.BORDER_NONE)
		self.SetItemCount(len(self.texte))
		self.SetBackgroundColour(_farbe(fenster.thema.kachel))
		self.SetSelection(aktuell if 0 <= aktuell < len(self.texte) else 0)
		self.SetLabel(listenName)
		if _ListenZugang is not None:
			self.SetAccessible(_ListenZugang(self))

	def beschreibung(self, i: int) -> str:
		text = _("{position} von {gesamt}").format(position=i + 1, gesamt=len(self.texte))
		return text + (", " + _("aktuell") if i == self.aktuell else "")

	def OnMeasureItem(self, n):
		return self._zh

	def OnDrawBackground(self, dc, rect, n):
		t = self.fenster.thema
		dc.SetPen(wx.TRANSPARENT_PEN)
		dc.SetBrush(wx.Brush(_farbe(t.kachel)))
		dc.DrawRectangle(rect)
		if self.IsSelected(n):
			feld = wx.Rect(rect.x + self.FromDIP(3), rect.y + self.FromDIP(2), rect.width - 2 * self.FromDIP(3), rect.height - 2 * self.FromDIP(2))
			dc.SetBrush(wx.Brush(_farbe(t.fokus)))
			try:
				gc = wx.GraphicsContext.Create(dc)
				gc.SetPen(wx.TRANSPARENT_PEN)
				gc.SetBrush(wx.Brush(_farbe(t.fokus)))
				gc.DrawRoundedRectangle(feld.x, feld.y, feld.width, feld.height, self.FromDIP(9))
			except Exception:
				dc.DrawRoundedRectangle(feld, self.FromDIP(9))

	def OnDrawItem(self, dc, rect, n):
		t = self.fenster.thema
		gewaehlt = self.IsSelected(n)
		farbe = _farbe(_textFarbeAuf(t.fokus) if gewaehlt else t.text)
		dc.SetFont(_schrift(_LISTEN_PT))
		dc.SetTextForeground(farbe)
		text = self.texte[n]
		th = dc.GetTextExtent(text)[1]
		dc.DrawText(text, rect.x + self.FromDIP(40), rect.y + (rect.height - th) // 2)
		if n == self.aktuell:  # Häkchen am aktuellen Wert
			g = self.FromDIP(16)
			x0, y0 = rect.x + self.FromDIP(14), rect.y + (rect.height - g) // 2
			pen = wx.Pen(farbe if gewaehlt else _farbe(t.akzent), self.FromDIP(3))
			pen.SetCap(wx.CAP_ROUND)
			pen.SetJoin(wx.JOIN_ROUND)
			dc.SetPen(pen)
			dc.DrawLines([wx.Point(x0, y0 + g // 2), wx.Point(x0 + g * 3 // 8, y0 + g * 7 // 8), wx.Point(x0 + g, y0 + g // 8)])


_LISTEN_PT = 15


def _textFarbeAuf(grund: str) -> str:
	return max(("#111111", "#FFFFFF"), key=lambda f: bm.kontrast(f, grund))


class Auswahlliste(wx.Frame):
	"""Die Auswahlliste einer Kachel: erscheint unter der Kachel, nimmt den Tastaturfokus, schließt bei Wahl, Escape oder Klick daneben.
	Danach hat die Kachel wieder den Fokus. beiWahl(index) setzt den Wert (wie bisher fenster.fuehreAus)."""

	def __init__(self, fenster: "NVZoomFenster", kachel: "Kachel", texte: list[str], aktuell: int, beiWahl, name: str) -> None:
		super().__init__(fenster, title=name, style=wx.FRAME_NO_TASKBAR | wx.FRAME_FLOAT_ON_PARENT | wx.STAY_ON_TOP | wx.BORDER_NONE)
		self.fenster, self.kachel, self.beiWahl = fenster, kachel, beiWahl
		self._zu = False
		self.SetBackgroundStyle(wx.BG_STYLE_PAINT)
		t = fenster.thema
		self.SetBackgroundColour(_farbe(t.kachel))
		rand = self.FromDIP(6)
		dc = wx.ScreenDC()
		dc.SetFont(_schrift(_LISTEN_PT))
		breite = max((dc.GetTextExtent(x)[0] for x in texte), default=0)
		zeile = max((dc.GetTextExtent(x)[1] for x in texte), default=16) + self.FromDIP(18)
		wunschB = breite + self.FromDIP(40) + self.FromDIP(22) + 2 * rand + wx.SystemSettings.GetMetric(wx.SYS_VSCROLL_X)
		wunschH = len(texte) * zeile + 2 * rand
		self.liste = _Eintraege(self, fenster, texte, aktuell, zeile, name)
		lauf = wx.BoxSizer(wx.VERTICAL)
		lauf.Add(self.liste, 1, wx.EXPAND | wx.ALL, rand)
		self.SetSizer(lauf)
		kr = kachel.GetScreenRect()
		p = kachel.ringPlatz
		nr = wx.Display.GetFromWindow(kachel)
		fl = wx.Display(nr if nr != wx.NOT_FOUND else 0).GetClientArea()
		x, y, b, h = bm.listeLage((kr.x + p, kr.y + p, kr.x + kr.width - p, kr.y + kr.height - p), wunschB, wunschH,
			(fl.x, fl.y, fl.x + fl.width, fl.y + fl.height), kachel.FromDIP(2) + p)
		self.SetSize(x, y, b, h)
		self.Layout()
		self._rund(b, h)
		self.Bind(wx.EVT_PAINT, self._beiMalen)
		self.Bind(wx.EVT_ACTIVATE, self._beiAktivieren)
		self.Bind(wx.EVT_CHAR_HOOK, self._beiTaste)
		self.Bind(wx.EVT_CLOSE, lambda e: self.schliessen())
		self.liste.Bind(wx.EVT_MOTION, self._beiMaus)
		self.liste.Bind(wx.EVT_LEFT_UP, self._beiKlick)
		self.Show()
		self.liste.SetFocus()
		wx.CallLater(60, self._meldeFokus)  # nach dem Fokuswechsel: NVDA bekommt den markierten Eintrag
		for ms in (0, 60, 250):
			wx.CallLater(max(1, ms), self._ueberBedienfenster)

	def _ueberBedienfenster(self) -> None:
		"""Das Bedienfenster direkt UNTER die Liste legen. Die Lupe schiebt jedes NVDA-Fenster einzeln direkt unter sich - dabei rutschte das
		Bedienfenster wieder über seine eigene Liste (gesehen 28.10.: obere Einträge verdeckt). Beide bleiben unter der Lupe."""
		try:
			if not self or not self.IsShown() or not self.fenster:
				return
			swp = ctypes.windll.user32.SetWindowPos
			swp.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_uint]
			swp(self.fenster.GetHandle(), self.GetHandle(), 0, 0, 0, 0, 0x0013)  # SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE
		except Exception:
			log.debugWarning("NVZoom: Liste nicht über das Bedienfenster gelegt", exc_info=True)

	def _rund(self, b: int, h: int) -> None:
		# SetShape wirkt bei manchen Fenstern nicht, darum direkt die Region setzen
		try:
			r = self.FromDIP(14)
			rgn = ctypes.windll.gdi32.CreateRoundRectRgn(0, 0, b + 1, h + 1, 2 * r, 2 * r)
			if rgn and not ctypes.windll.user32.SetWindowRgn(self.GetHandle(), rgn, True):
				ctypes.windll.gdi32.DeleteObject(rgn)
		except Exception:
			log.debugWarning("NVZoom: Form der Auswahlliste nicht gesetzt", exc_info=True)

	def _beiMalen(self, evt) -> None:
		dc = wx.AutoBufferedPaintDC(self)
		t = self.fenster.thema
		dc.SetBackground(wx.Brush(_farbe(t.kachel)))
		dc.Clear()
		gc = wx.GraphicsContext.Create(dc)
		if gc is None:
			return
		b, h = self.GetClientSize()
		d = self.FromDIP(4)  # Rahmen in der Fokusfarbe, wie der Ring der Kacheln
		gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.fokus)).Width(d)))
		gc.SetBrush(wx.TRANSPARENT_BRUSH)
		gc.DrawRoundedRectangle(d / 2, d / 2, b - d, h - d, self.FromDIP(14) - d / 2)

	# --- Bedienung ---

	def _markiere(self, i: int) -> None:
		if i == self.liste.GetSelection():
			return
		self.liste.SetSelection(i)
		self.liste.Refresh()
		self._meldeFokus()

	def _meldeFokus(self) -> None:
		"""Fokusereignis für den markierten Eintrag: NVDA liest Name, Rolle, Zustand und Position vor."""
		if self._zu:
			return
		try:
			ctypes.windll.user32.NotifyWinEvent(_EVENT_OBJECT_FOCUS, self.liste.GetHandle(), _OBJID_CLIENT, self.liste.GetSelection() + 1)
		except Exception:
			log.debugWarning("NVZoom: Fokusereignis der Auswahlliste nicht gesendet", exc_info=True)

	def taste(self, name: str, zeichen: str = "") -> bool:
		"""Eine Taste der Liste (Namen siehe bm.listeTaste, dazu "zeichen" mit dem Anfangsbuchstaben). True = behandelt."""
		m, n = self.liste.GetSelection(), len(self.liste.texte)
		if name == "zeichen":
			i = bm.listeBuchstabe(self.liste.texte, m, zeichen)
			if i is not None:
				self._markiere(i)
			return True
		try:
			seite = max(1, self.liste.GetVisibleRowsEnd() - self.liste.GetVisibleRowsBegin())
		except Exception:
			seite = 5
		aktion = bm.listeTaste(name, m, n, seite)
		if aktion is None:
			return name in ("hoch", "runter", "pos1", "ende", "bildHoch", "bildRunter", "eingabe", "leer")
		if aktion[0] == "bewege":
			self._markiere(aktion[1])
		elif aktion[0] == "waehle":
			self.schliessen(aktion[1])
		else:
			self.schliessen()
		return True

	_TASTEN = {wx.WXK_UP: "hoch", wx.WXK_DOWN: "runter", wx.WXK_HOME: "pos1", wx.WXK_END: "ende", wx.WXK_PAGEUP: "bildHoch", wx.WXK_PAGEDOWN: "bildRunter",
		wx.WXK_RETURN: "eingabe", wx.WXK_NUMPAD_ENTER: "eingabe", wx.WXK_SPACE: "leer", wx.WXK_ESCAPE: "escape", wx.WXK_F4: "f4"}

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		if code == wx.WXK_DOWN and evt.AltDown():  # Alt+Pfeil runter schließt wie bei einer Auswahlliste
			self.taste("f4")
			return
		if code == wx.WXK_TAB:
			return  # Tab bleibt in der Liste
		name = self._TASTEN.get(code)
		if name and not evt.HasAnyModifiers():
			self.taste(name)
			return
		zeichen = evt.GetUnicodeKey()
		if zeichen > 32 and not evt.ControlDown() and not evt.AltDown():
			self.taste("zeichen", chr(zeichen))
			return
		evt.Skip()

	def _zeile(self, evt) -> int:
		try:
			i = self.liste.HitTest(evt.GetPosition())
		except Exception:
			return -1
		return i if 0 <= i < len(self.liste.texte) else -1

	def _beiMaus(self, evt) -> None:
		i = self._zeile(evt)
		if i >= 0:
			self._markiere(i)
		evt.Skip()

	def _beiKlick(self, evt) -> None:
		i = self._zeile(evt)
		if i >= 0:
			self.schliessen(i)
		else:
			evt.Skip()

	def _beiAktivieren(self, evt) -> None:
		if not evt.GetActive() and not self._zu:
			self.schliessen(zurueck=False)  # Klick daneben oder anderes Fenster
		evt.Skip()

	def schliessen(self, wahl: int | None = None, zurueck: bool = True) -> None:
		if self._zu:
			return
		self._zu = True
		self.fenster._listeGeschlossen(self, zurueck)
		self.Hide()
		wx.CallAfter(self.Destroy)
		if wahl is not None:
			wx.CallAfter(self.beiWahl, wahl)

	def info(self) -> dict:
		return {"offen": not self._zu and self.IsShown(), "eintraege": list(self.liste.texte), "markiert": self.liste.GetSelection(), "aktuell": self.liste.aktuell,
			"rechteck": list(self.GetScreenRect()), "name": self.liste.listenName, "beschreibung": self.liste.beschreibung(max(self.liste.GetSelection(), 0)),
			"hatFokus": self.liste.HasFocus(), "zugang": _ListenZugang is not None}


# ---------- Was die Kacheln tun ----------


class Def:
	"""Eine Kachel. art "wahl": werte()/index()/setze(i), weiter() = nächster Wert; "schalter": an()/weiter(); "aktion": weiter()."""

	def __init__(self, kennung, symbol, name, taste, art, werte=None, index=None, setze=None, weiter=None, an=None,
			texte=(N_("An"), N_("Aus")), fest="", zusatz=None, kurz=None, kurzSprechen=False) -> None:
		self.kennung, self.symbol, self.name, self.taste, self.art = kennung, symbol, name, taste, art
		self.werte, self.index, self.setze, self._weiter, self.an = werte, index, setze, weiter, an
		self.texte, self.fest, self.zusatz, self.kurz = texte, fest, zusatz, kurz
		self.kurzSprechen = kurzSprechen  # True: Ansage nennt den Kurztext (z. B. "An, Lupe 60 %") statt nur An/Aus

	# name, taste, texte und fest sind deutsche Schlüsseltexte (mit N_ markiert); angezeigt und angesagt wird die Übersetzung.
	def anzeigeName(self) -> str:
		return _(self.name)

	def anzeigeTaste(self) -> str:
		return _(self.taste) if self.taste else ""

	def anzeige(self) -> str:
		"""Wert für die Kachel (darf kürzer sein als der gesprochene, z. B. Stimme ohne Herstellernamen)."""
		if self.kurz is not None:
			try:
				return self.kurz()
			except Exception:
				pass
		return self.wert()

	def gesprochen(self) -> str:
		"""Wert für die Ansage: wie wert(), bei kurzSprechen der Kurztext."""
		return self.anzeige() if self.kurzSprechen else self.wert()

	def weiter(self) -> None:
		if self._weiter is not None:
			self._weiter()
		elif self.art == "wahl":
			werte = self.werte()
			self.setze((self.index() + 1) % len(werte))

	def aktiv(self) -> bool:
		try:
			if self.art == "schalter":
				return bool(self.an())
			return False
		except Exception:
			return False

	def wert(self) -> str:
		try:
			if self.art == "wahl":
				werte = self.werte()
				i = self.index()
				return _(werte[i]) if 0 <= i < len(werte) else ""
			if self.art == "schalter":
				return _(self.texte[0] if self.an() else self.texte[1])
			return _(self.fest) if self.fest else ""
		except Exception:
			log.debugWarning(f"NVZoom: Wert von {self.kennung} nicht lesbar", exc_info=True)
			return "?"


def bereiche(p, fenster: "NVZoomFenster", einstellungenOeffnen) -> dict[str, list[Def]]:
	"""Die Kacheln je Reiter. p = das laufende GlobalPlugin."""
	e = lambda: p._einstellungen  # noqa: E731
	laeuft = lambda: p._laeuft()  # noqa: E731
	etA = lambda: p._etappeAVerfuegbar()  # noqa: E731
	etB = lambda: p._etappeBVerfuegbar()  # noqa: E731

	def setzeUndMelde(schluessel, wert, anwenden, ansage):
		e()[schluessel] = wert
		if laeuft():
			anwenden()
		ui.message(ansage)

	def farbverbesserung(schluessel, name):
		return Def(schluessel, {"helligkeit": "hell", "kontrast": "kontrast", "saettigung": "tropfen"}[schluessel], name, "", "wahl",
			werte=lambda: logik.stufenNamen(), index=lambda: logik.stufeIndex(e()[schluessel]),
			kurz=lambda: "0 %" if not e()[schluessel] else logik.stufenNamen()[logik.stufeIndex(e()[schluessel])],   # "(unverändert)" passt nicht in die Kachel
			setze=lambda i: setzeUndMelde(schluessel, logik.STUFEN_PROZENT[i], p._setzeFarbverbesserung, _("{name} {wert}").format(name=_(name), wert=_(logik.stufenNamen()[i]))))

	def farbenSetze(i):
		werte = logik.farbWahlWerte(i, p._filterStufe())
		for schluessel in ("farbpaar", "einfaerbFarbe"):
			if schluessel in werte:
				e()[schluessel] = werte[schluessel]
		setzeUndMelde("filter", werte["filter"], p._setzeFilter, _(logik.farbWahl(p._filterStufe())[i][1]))

	filterDef = Def("filter", "farben", N_("Farben"), "C", "wahl",
		werte=lambda: [n for _f, n in logik.farbWahl(p._filterStufe())], index=lambda: logik.farbWahlIndex(e()["filter"], str(e()["farbpaar"]), str(e()["einfaerbFarbe"]), p._filterStufe()),
		setze=farbenSetze,
		weiter=lambda: p.script_naechsterFilter(None))

	# Kacheln, die mehrere Funktionen bündeln ("Auswahl"): ein Klick löst die zuletzt gewählte (oder die Standard-)Funktion aus, die Liste bietet alle.
	zusatzMerke = [0]  # 0 = Lesezeile, 1 = Übersicht
	mitModus = ["schreibmarke"]
	fhMerke = [0]  # 0 = Ringe zeigen, 1 = Maus holen
	hilfeMerke = [0]  # 0 = Alle Tasten, 1 = Handbuch
	einstellungMerke = [0]  # 0 = NVZoom, 1 = Stimme und Tempo (NVDA), 2 = Verwalten
	zoneZwischenablage = [False]

	def zusatzTun(i):
		zusatzMerke[0] = i
		(p.script_lesezeileUmschalten if i == 0 else p.script_uebersichtUmschalten)(None)

	def zusatzKurz():
		z = (1 if e()["lesezeile"] else 0) | (2 if p._uebersichtAn else 0)
		return (_("Aus"), _("Lesezeile an"), _("Übersicht an"), _("Beide an"))[z]

	def mitIndex():
		return 0 if not p._mitleser.laeuft else (2 if mitModus[0] == "maus" else 1)

	def mitSetze(i):
		if i == 0:
			if p._mitleser.laeuft:
				p._mitleser.umschalten("schreibmarke")  # läuft es, beendet das
			return
		mitModus[0] = "maus" if i == 2 else "schreibmarke"
		if p._mitleser.laeuft:
			p._mitleser.umschalten(mitModus[0])  # erst beenden, dann neu ab der gewählten Stelle
		p._mitlesenKachel(mitModus[0])

	def mitWeiter():
		mitModus[0] = "schreibmarke"
		p._mitlesenKachel("schreibmarke")

	def zonenWerte():
		namen = [z.name for z in p._zonen.zonen] or [N_("Keine Zone")]
		return namen + [N_("Zwischenablage")]

	def zonenIndex():
		return len(zonenWerte()) - 1 if zoneZwischenablage[0] else max(0, min(p._zonen.aktuell, len(zonenWerte()) - 2))

	def zonenSetze(i):
		if i >= len(zonenWerte()) - 1:
			zoneZwischenablage[0] = True
			p.script_zwischenablageLesen(None)
		else:
			zoneZwischenablage[0] = False
			p._zoneWaehlen(i)

	def fhTun(i):
		fhMerke[0] = i
		(p.script_zeigerFinden if i == 0 else p.script_mausInDieAnsicht)(None)

	def hilfeTun(i):
		hilfeMerke[0] = i
		if i == 0:
			p.script_schichtHilfe(None)
		else:
			handbuchOeffnen()

	def verwalten():
		auf = getattr(p, "_verwaltenOeffnen", None)  # der neue Dialog "Verwalten", sonst der alte Einfrieransichten-Dialog
		(auf or p._einfrierVerwalten)()

	def einstellungTun(i):
		einstellungMerke[0] = i
		(einstellungenOeffnen, vorlesen.spracheEinstellungenOeffnen, verwalten)[i]()

	return {
		"lupe": [
			Def("ansicht", "ansicht", N_("Ansicht"), "Z", "wahl",
				werte=lambda: list(logik.ansichtNamenGeordnet(etB())), index=lambda: logik.ansichtIndex(e()["ansicht"], etB()),
				setze=lambda i: (p._teilungAusschalten(), setzeUndMelde("ansicht", logik.ansichtArtAusIndex(i, etB()), p._setzeAnsicht, _(logik.ansichtNamenGeordnet(etB())[i])))[1],
				weiter=lambda: p.script_ansichtUmschalten(None)),
			# 28.11.: eine Teilung - welche Programme links unvergrößert stehen, wählt der Reiter "Bildschirm teilen"
			Def("teilung", "teilung", N_("Bildschirm teilen"), N_("NVDA+Umschalt+T"), "schalter", an=p._teilenAktiv, kurz=p._teilenKurz, kurzSprechen=True,
				weiter=lambda: p.script_teilenUmschalten(None),
				zusatz=lambda: _("Programme aus dem Reiter Bildschirm teilen kommen unvergrößert nach links, das übrige Windows vergrößert nach rechts")),
			Def("zusatzansicht", "lesezeile", N_("Lesezeile, Übersicht"), "E, O", "wahl",
				werte=lambda: [N_("Lesezeile"), N_("Übersicht")], index=lambda: zusatzMerke[0], setze=zusatzTun, weiter=lambda: zusatzTun(zusatzMerke[0]), kurz=zusatzKurz,
				zusatz=lambda: _("Klick schaltet die zuletzt gewählte Ansicht um; die Liste wählt Lesezeile oder Übersicht")),
			Def("lokator", "lokator", N_("Lokator"), "⇧O", "wahl",
				werte=lambda: list(logik.LOKATOR_NAMEN), index=lambda: logik.lokatorBegrenze(e()["lokator"]),
				setze=lambda i: p._setzeLokatorWert(i),
				weiter=lambda: p.script_lokatorWeiter(None)),
		],
		"lesen": [  # Lesewerkzeuge (Welle 2C, lesewerkzeuge.py): dieselben Funktionen wie die Schichttasten D, Umschalt+D, Q, Strg+T, Y, J
			Def("liest", "liest", N_("Alles lesen"), N_("NVDA+Pfeil runter"), "schalter", an=vorlesen.liestGerade, texte=(N_("Liest …"), N_("Start")),
				weiter=lambda: vorlesen.vorlesenUmschalten(p._fremdFenster), zusatz=lambda: _("liest im zuletzt benutzten Programm ab der Schreibmarke")),
			Def("mitlesen", "liest", N_("Mitlesen"), "D, ⇧D", "wahl",
				werte=lambda: [N_("Aus"), N_("Liest ab Schreibmarke"), N_("Liest ab Maus")], index=mitIndex, setze=mitSetze, weiter=mitWeiter,
				zusatz=lambda: _("liest im zuletzt benutzten Programm ab der Schreibmarke oder ab dem Mauszeiger")),
			Def("sprichWerkzeug", "fokus", N_("Sprich-Werkzeug"), "Q", "aktion", fest=N_("Bereich wählen"), weiter=lambda: p.script_sprichWerkzeug(None)),
			Def("textansicht", "schrift", N_("Textansicht"), N_("Strg+T"), "schalter", an=lambda: p._textansicht.offen, texte=(N_("Offen"), N_("Zu")),
				weiter=p._textansichtKachel, zusatz=lambda: _("Text in großer Schrift, Prompter oder Ticker")),
			Def("zone", "uebersicht", N_("Zone oder Zwischenablage"), "Y, J", "wahl",
				werte=zonenWerte, index=zonenIndex, setze=zonenSetze, zusatz=lambda: _("Zonen verwalten im NVDA-Menü Werkzeuge")),
			Def("tondatei", "ton", N_("Als Tondatei"), "⇧J", "schalter", an=lambda: p._tonAuftrag is not None, texte=(N_("Speichert …"), N_("Start")), weiter=p._tondateiKachel,
				zusatz=lambda: _("speichert den markierten Text, sonst die ganze Seite, als MP3 im Ordner Musik")),
		],
		"zeiger": [
			Def("zeiger", "maus", N_("Mauszeiger"), "P", "wahl",
				werte=lambda: list(logik.ZEIGER_NAMEN), index=lambda: logik.zeigerIndex(float(e()["zeigerGroesse"])),
				setze=lambda i: setzeUndMelde("zeigerGroesse", logik.ZEIGER_STUFEN[i], lambda: p._dll.lm_setzeZeigerGroesse(logik.ZEIGER_STUFEN[i]), _("Mauszeiger {name}").format(name=_(logik.ZEIGER_NAMEN[i]))),
				weiter=lambda: p.script_zeigerGroesse(None)),
			Def("zeigerFarbe", "tropfen", N_("Zeigerfarbe"), "⇧P", "wahl",
				werte=lambda: list(logik.zeigerFarbeNamen()), index=lambda: logik.zeigerFarbeIndex(str(e()["zeigerFarbe"])),
				setze=lambda i: setzeUndMelde("zeigerFarbe", logik.ZEIGER_FARBEN[i][0], p._setzeZeigerFarbe, _(logik.ZEIGER_FARBEN[i][0])),
				kurz=lambda: _(logik.ZEIGER_FARBEN[logik.zeigerFarbeIndex(str(e()["zeigerFarbe"]))][0]).split(" ", 1)[-1],  # "Standard Weiß/Schwarz" war abgeschnitten
				weiter=lambda: p.script_zeigerFarbeWeiter(None)),
			Def("finder", "finder", N_("Zeiger finden"), "L, M", "wahl",
				werte=lambda: [N_("Ringe zeigen"), N_("Maus in die Ansicht")], index=lambda: fhMerke[0], setze=fhTun, weiter=lambda: fhTun(fhMerke[0]),
				zusatz=lambda: _("Ringe um den Mauszeiger zeigen oder die Maus in die Ansicht holen")),
			Def("schreibmarke", "marke", N_("Schreibmarke"), "R", "wahl",
				werte=lambda: list(logik.SCHREIBMARKE_ARTEN), index=lambda: logik.schreibmarkeArt(e()["schreibmarkeArt"]),
				setze=lambda i: setzeUndMelde("schreibmarkeArt", i, lambda: (p._setzeSchreibmarkenAussehen(), p._aktualisiereSchreibmarke(erzwingen=True)), _("Schreibmarke {art}").format(art=_(logik.SCHREIBMARKE_ARTEN[i]))),
				weiter=lambda: p.script_schreibmarkeWeiter(None)),
			Def("zeigerLokator", "finder", N_("Zeiger-Lokator"), "⇧L", "wahl",
				werte=lambda: list(logik.ZEIGERLOKATOR_NAMEN), index=lambda: logik.zeigerLokatorBegrenze(e()["zeigerLokator"]),
				setze=lambda i: p._setzeZeigerLokatorWert(i),
				weiter=lambda: p.script_zeigerLokatorWeiter(None), zusatz=lambda: _("markiert dauerhaft, wo der Mauszeiger ist")),
			# Befund A (09.11.): "Fokus folgen" mischte Rahmen und Maus ("Aus" klang nach "Lupe folgt nicht mehr"); der Rahmen war so nicht erkennbar abzuschalten.
			# Jetzt ein eigener Schalter nur für den Rahmen (Standard aus: viele Programme zeichnen schon selbst einen). Maus mitführen: Taste K, Einstellungen.
			Def("fokusRahmen", "fokus", N_("Fokus-Rahmen"), "F", "schalter", an=lambda: bool(e()["fokusRahmen"]), texte=(N_("An"), N_("Aus")),
				weiter=lambda: p.script_fokusRahmenUmschalten(None),
				zusatz=lambda: _("zusätzlicher Rahmen um das Element mit dem Tastaturfokus")),
		],
		"farben": [
			filterDef,
			Def("toenung", "toenung", N_("Tönung"), "", "wahl",
				werte=lambda: list(logik.toenungNamen()), index=lambda: logik.toenungIndex(str(e()["toenung"])),
				setze=lambda i: setzeUndMelde("toenung", logik.TOENUNGEN[i][0], p._setzeFarbverbesserung, _("Tönung {name}").format(name=_(logik.toenungNamen()[i])))),
			farbverbesserung("saettigung", N_("Sättigung")),
			farbverbesserung("helligkeit", N_("Helligkeit")),
			farbverbesserung("kontrast", N_("Kontrast")),
			# 23.12.2026: stand als siebte Kachel im Reiter Zeiger, dort ist nur Platz für sechs - "Fokus-Rahmen" war dadurch seit 0.2.5 unsichtbar
			Def("rahmenDicke", "fokus", N_("Rahmendicke"), "", "wahl",
				werte=lambda: list(logik.rahmenDickeNamen()), index=lambda: logik.rahmenDickeWahl(e()["rahmenDicke"]),
				setze=lambda i: p._setzeRahmenDickeWert(i),
				weiter=lambda: p._rahmenDickeSchritt(1),
				zusatz=lambda: _("Dicke der Rahmen um Fokus, Wort und Einfrieransicht in Pixeln; ein Klick macht den Rahmen eine Stufe dicker")),
		],
		"werkzeuge": [
			Def("kamera", "kamera", N_("Kamera"), N_("Strg+K"), "schalter", an=lambda: p._kameraProzess is not None, weiter=lambda: p.script_kamera(None),
				zusatz=lambda: _("zeigt eine Dokumentenkamera oder Webcam groß, mit eigenen Farben und Standbild")),
			Def("einfrieren", "einfrieren", N_("Einfrieren"), N_("Strg+N"), "schalter", an=lambda: p._eingefroren, weiter=lambda: p.script_einfrierenUmschalten(None)),
			Def("kontext", "fokus", N_("Kontextansicht"), "⇧K", "schalter", an=lambda: bool(e()["kontextAn"]), weiter=lambda: p.script_kontextUmschalten(None),
				zusatz=lambda: _("zeigt Zusatzinformation (z. B. Excel-Bearbeitungsleiste, Suchfeld) in einem Kasten")),
			# Bild speichern (B), Status (S) und Messwerte (⇧S) nur noch per Taste
			Def("hilfe", "tasten", N_("Tasten und Handbuch"), "H", "wahl",
				werte=lambda: [N_("Alle Tasten"), N_("Handbuch")], index=lambda: hilfeMerke[0], setze=hilfeTun, weiter=lambda: hilfeTun(hilfeMerke[0])),
			# 0.9.4: je Reiter passen sechs Kacheln - "Stimme und Tempo" und "Verwalten" sind seit Kamera und Tondatei hier mit dabei
			Def("einstellungen", "einstellungen", N_("Einstellungen"), "", "wahl", werte=lambda: ["NVZoom", N_("Stimme und Tempo"), N_("Verwalten")],
				index=lambda: einstellungMerke[0], setze=einstellungTun, weiter=lambda: einstellungTun(einstellungMerke[0]),
				zusatz=lambda: _("öffnet die Einstellungen von NVZoom, NVDAs Sprache oder die Verwaltung, zum Beispiel der Einfrieransichten")),
			# 0.2.11: war ein Knopf im Teilen-Reiter, gehört aber nicht zum Teilen; gilt für das Programm, in dem man zuletzt war (Taste ⇧U)
			Def("eigene", "einstellungen", N_("Eigene Einstellungen"), "⇧U", "schalter", an=p._eigeneFuerLetztesAn, texte=(N_("An"), N_("Aus")),
				weiter=lambda: p._eigeneFuerLetztesUmschalten(fenster), kurz=p._eigeneFuerLetztesText, kurzSprechen=True,
				zusatz=lambda: _("An: dieses Programm merkt sich Zoom, Farben und Schrift für sich. Aus: es gilt dasselbe wie überall")),
		],
		"programme": [],  # keine Kacheln: ProgrammSeite
	}


# ---------- Reiter "Programme" (28.11.2026): alle offenen Programme, je eins mit "vergrößern: ja / jetzt nicht / nie" und "eigene Einstellungen" ----------
# Ersetzt die Kachel "App ausnehmen", Teilung > "Apps wählen …" und die Reiter "Programme" und "Ausgenommene Apps" im Dialog Verwalten.
# Bedienung: Pfeile wählen ein Programm, Leertaste/Eingabe (oder Klick auf den Zustand rechts) schaltet weiter ja -> jetzt nicht -> nie -> ja.
# Der Knopf darunter schaltet die eigenen Einstellungen (NVDA-Profil) für das gewählte Programm. NVDA liest jede Zeile als ganzen Satz
# (logik.programmZeileText), die Liste meldet sich wie die Auswahlliste über _ListenZugang.

_EVENT_OBJECT_NAMECHANGE = 0x800C
_PROGRAMME_NEU_S = 1.0  # laufende Programme höchstens einmal je Sekunde neu suchen (der Fenstertakt ist 0,6 s)


class _ProgrammListe(wx.VListBox):
	def __init__(self, parent, fenster: "NVZoomFenster", seite: "ProgrammSeite") -> None:
		self.fenster, self.seite = fenster, seite
		self.zeilen: list = []
		self.texte: list[str] = []
		self.aktuell = -1  # kein Häkchen (für _ListenZugang)
		self.listenName = _("Programme: vergrößern?")
		super().__init__(parent, style=wx.BORDER_NONE | wx.WANTS_CHARS)
		self._zh = self.FromDIP(34)
		self.SetItemCount(0)
		self.SetLabel(self.listenName)
		if _ListenZugang is not None:
			self.SetAccessible(_ListenZugang(self))
		self.Bind(wx.EVT_LISTBOX, lambda e: self.meldeFokus())
		self.Bind(wx.EVT_KEY_DOWN, self._beiTaste)
		self.Bind(wx.EVT_LEFT_UP, self._beiKlick)
		self.Bind(wx.EVT_SET_FOCUS, self._beiFokus)
		self.Bind(wx.EVT_KILL_FOCUS, lambda e: (self.Refresh(), e.Skip()))

	def beschreibung(self, i: int) -> str:
		return _("{position} von {gesamt}. Leertaste schaltet weiter: ja, jetzt nicht, nie").format(position=i + 1, gesamt=len(self.texte))

	def gewaehlt(self):
		i = self.GetSelection()
		return self.zeilen[i] if 0 <= i < len(self.zeilen) else None

	def setze(self, zeilen: list) -> None:
		"""Neue Zeilen; die Auswahl bleibt beim selben Programm. Ändert sich der Text der gewählten Zeile, erfährt NVDA es (Namensänderung)."""
		alt = self.gewaehlt()
		altText = self.texte[self.GetSelection()] if alt is not None else ""
		texte = [logik.programmZeileText(z, self.fenster.programmName(z.name)) for z in zeilen]
		if zeilen == self.zeilen and texte == self.texte:
			return
		self.zeilen, self.texte = list(zeilen), texte
		self.SetItemCount(len(zeilen))
		namen = [z.name for z in zeilen]
		if alt is not None and alt.name in namen:
			self.SetSelection(namen.index(alt.name))
		elif zeilen:
			self.SetSelection(min(max(self.GetSelection(), 0), len(zeilen) - 1))
		else:
			self.SetSelection(wx.NOT_FOUND)
		self.Refresh()
		i = self.GetSelection()
		if self.HasFocus() and 0 <= i < len(texte) and texte[i] != altText:
			self._winEvent(_EVENT_OBJECT_NAMECHANGE)

	def _winEvent(self, ereignis: int) -> None:
		try:
			ctypes.windll.user32.NotifyWinEvent(ereignis, self.GetHandle(), _OBJID_CLIENT, self.GetSelection() + 1)
		except Exception:
			log.debugWarning("NVZoom: Ereignis der Programmliste nicht gesendet", exc_info=True)

	def meldeFokus(self) -> None:
		if self.HasFocus() and self.GetSelection() != wx.NOT_FOUND:
			self._winEvent(_EVENT_OBJECT_FOCUS)
		self.seite.knoepfeAuffrischen()

	def _beiFokus(self, evt) -> None:
		if self.GetSelection() == wx.NOT_FOUND and self.zeilen:
			self.SetSelection(0)
		self.Refresh()
		wx.CallLater(60, self.meldeFokus)
		evt.Skip()

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		if code in (wx.WXK_SPACE, wx.WXK_RETURN, wx.WXK_NUMPAD_ENTER) and not evt.HasAnyModifiers():
			self.seite.weiterschalten()
			return
		evt.Skip()

	def _zustandFeld(self, rect: wx.Rect) -> wx.Rect:
		b = self.FromDIP(130)
		return wx.Rect(rect.x + rect.width - b - self.FromDIP(8), rect.y + self.FromDIP(5), b, rect.height - self.FromDIP(10))

	def _beiKlick(self, evt) -> None:
		evt.Skip()
		try:
			i = self.HitTest(evt.GetPosition())
		except Exception:
			return
		if not 0 <= i < len(self.zeilen):
			return
		rect = self.GetItemRect(i)
		if self._zustandFeld(rect).Contains(evt.GetPosition()):
			wx.CallAfter(self.seite.weiterschalten)

	def OnMeasureItem(self, n):
		return self._zh

	def OnDrawBackground(self, dc, rect, n):
		t = self.fenster.thema
		dc.SetPen(wx.TRANSPARENT_PEN)
		dc.SetBrush(wx.Brush(_farbe(t.kachel)))
		dc.DrawRectangle(rect)
		if self.IsSelected(n):
			feld = wx.Rect(rect.x + self.FromDIP(3), rect.y + self.FromDIP(2), rect.width - 2 * self.FromDIP(3), rect.height - 2 * self.FromDIP(2))
			gc = wx.GraphicsContext.Create(dc)
			if self.HasFocus():
				gc.SetPen(wx.TRANSPARENT_PEN)
				gc.SetBrush(wx.Brush(_farbe(t.fokus)))
			else:  # ohne Fokus nur umrandet: man sieht, welches Programm die Knöpfe meinen
				gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.linie)).Width(self.FromDIP(2))))
				gc.SetBrush(wx.TRANSPARENT_BRUSH)
			gc.DrawRoundedRectangle(feld.x, feld.y, feld.width, feld.height, self.FromDIP(9))

	def OnDrawItem(self, dc, rect, n):
		if not 0 <= n < len(self.zeilen):
			return
		t = self.fenster.thema
		z = self.zeilen[n]
		markiert = self.IsSelected(n) and self.HasFocus()
		vorn = _textFarbeAuf(t.fokus) if markiert else t.text
		gc = wx.GraphicsContext.Create(dc)
		if gc is None:
			return
		feld = self._zustandFeld(rect)
		x = rect.x + self.FromDIP(14)
		# links: Programm (fett) und Fenstertitel bzw. "nicht offen", dahinter der Stern für eigene Einstellungen
		name = self.fenster.programmName(z.name)
		gc.SetFont(_schrift(13), _farbe(vorn))
		nb, nh = gc.GetTextExtent(name)
		gc.DrawText(name, x, rect.y + (rect.height - nh) / 2)
		x += nb + self.FromDIP(12)
		if z.eigene:
			gc.SetFont(_schrift(13), _farbe(vorn if markiert else t.akzent))
			stern = "★"
			sb, sh = gc.GetTextExtent(stern)
			gc.DrawText(stern, x, rect.y + (rect.height - sh) / 2)
			x += sb + self.FromDIP(10)
		zusatz = z.titel if z.offen else _("nicht offen")
		if zusatz:
			gc.SetFont(wx.Font(wx.FontInfo(10).FaceName("Segoe UI")), _farbe(vorn))
			zusatz = _kuerze(gc, zusatz, feld.x - x - self.FromDIP(10))
			zb, zh = gc.GetTextExtent(zusatz)
			gc.DrawText(zusatz, x, rect.y + (rect.height - zh) / 2)
		# rechts: der Zustand als Feld (ja = Rahmen, jetzt nicht = Rahmen in der Akzentfarbe, nie = gefüllt in der Akzentfarbe)
		w = self.FromDIP(2)
		if z.zustand == logik.VERGROESSERN_NIE:
			gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(t.akzent)).Width(w)))
			gc.SetBrush(wx.Brush(_farbe(t.akzent)))
			schrift = t.akzentText
		else:
			rand = t.akzent if z.zustand == logik.VERGROESSERN_JETZT_NICHT else t.linie
			gc.SetPen(gc.CreatePen(wx.GraphicsPenInfo(_farbe(rand)).Width(w * (2 if z.zustand == logik.VERGROESSERN_JETZT_NICHT else 1))))
			gc.SetBrush(wx.Brush(_farbe(t.kachelAn if z.zustand == logik.VERGROESSERN_JETZT_NICHT else t.grund)))
			schrift = t.text
		gc.DrawRoundedRectangle(feld.x, feld.y, feld.width, feld.height, self.FromDIP(8))
		text = _(logik.VERGROESSERN_NAMEN[z.zustand])
		gc.SetFont(_schrift(12), _farbe(schrift))
		tb, th = gc.GetTextExtent(text)
		gc.DrawText(text, feld.x + (feld.width - tb) / 2, feld.y + (feld.height - th) / 2)


class ProgrammSeite(wx.Panel):
	"""Inhalt des Reiters "Programme" (statt der Kacheln, gleich groß wie das Kachelgitter, damit das Fenster nicht springt)."""

	def __init__(self, parent, fenster: "NVZoomFenster") -> None:
		super().__init__(parent, name="")
		self.fenster = fenster
		self._zuletzt = 0.0
		lauf = wx.BoxSizer(wx.VERTICAL)
		# 28.11. (Rückmeldung: "erschließt sich nicht"): ein Satz sagt, wozu die Liste da ist
		self._erklaerungText = _("Beim Teilen stehen diese Programme unvergrößert auf ihrer Seite, das übrige Windows vergrößert auf der anderen. Leertaste schaltet weiter.")
		self.erklaerung = wx.StaticText(self, label=self._erklaerungText)
		self.erklaerung.Wrap(self.FromDIP(670))
		lauf.Add(self.erklaerung, 0, wx.LEFT | wx.RIGHT | wx.TOP, self.FromDIP(5))
		self.liste = _ProgrammListe(self, fenster, self)
		lauf.Add(self.liste, 1, wx.EXPAND | wx.ALL, self.FromDIP(5))
		zeile = self.knopfZeile = wx.FlexGridSizer(1, 3, 0, 0)
		self.teilenKnopf = Knopf(self, fenster, (218, 40), text=self._teilenText, name=self._teilenText, beiKlick=self.teilenUmschalten, schriftPt=11)
		self.zustandKnopf = Knopf(self, fenster, (218, 40), text=self._zustandText, name=self._zustandName, beiKlick=self.weiterschalten, schriftPt=11)
		zeile.Add(self.teilenKnopf)
		self.seiteKnopf = Knopf(self, fenster, (218, 40), text=self._seiteText, name=self._seiteName, beiKlick=self.seiteTauschen, schriftPt=11)
		zeile.Add(self.zustandKnopf)
		zeile.Add(self.seiteKnopf)
		lauf.Add(zeile, 0)
		self.SetSizer(lauf)
		# so groß wie das Kachelgitter (3 x 2 Kacheln 218 x 84 plus je 5 px Ring rundum)
		self.SetMinSize(self.FromDIP(wx.Size(3 * 228, 2 * 94)))

	def spalten(self, n: int) -> None:
		"""So breit wie n Spalten Kacheln (Hochkant-Bildschirm: zwei)."""
		self.knopfZeile.SetCols(n)
		self.knopfZeile.SetRows((3 + n - 1) // n)
		self.erklaerung.SetLabel(self._erklaerungText)
		self.erklaerung.Wrap(self.FromDIP(n * 228 - 14))
		self.SetMinSize(self.FromDIP(wx.Size(n * 228, (_KACHELN // n) * 94)))

	def themaAnwenden(self) -> None:
		t = self.fenster.thema
		self.SetBackgroundColour(_farbe(t.grund))
		self.erklaerung.SetForegroundColour(_farbe(t.text))
		self.liste.SetBackgroundColour(_farbe(t.kachel))
		self.Refresh()

	# --- Texte der Knöpfe (beziehen sich auf das gewählte Programm) ---

	def _teilenText(self) -> str:
		return _("Bildschirm teilen: an") if self.fenster.p._teilenAktiv() else _("Bildschirm teilen: aus")

	def _zustandText(self) -> str:
		z = self.liste.gewaehlt()
		return _("Platz: {zustand}").format(zustand=_(logik.VERGROESSERN_NAMEN[z.zustand])) if z else _("Platz")

	def _zustandName(self) -> str:
		z = self.liste.gewaehlt()
		if not z:
			return _("Kein Programm gewählt")
		return _("{app}: {zustand}, drücken schaltet weiter").format(app=self.fenster.programmName(z.name), zustand=_(logik.VERGROESSERN_NAMEN[z.zustand]))

	def _seiteText(self) -> str:
		return _("Programm: rechts") if self.fenster.p._appSeiteRechts() else _("Programm: links")

	def _seiteName(self) -> str:
		return (_("Das Programm steht rechts, drücken stellt es nach links") if self.fenster.p._appSeiteRechts()
			else _("Das Programm steht links, drücken stellt es nach rechts"))

	def _eigeneText(self) -> str:
		z = self.liste.gewaehlt()
		return _("★ Eigene Einstellungen: an") if z and z.eigene else _("Eigene Einstellungen: aus")

	def _eigeneName(self) -> str:
		z = self.liste.gewaehlt()
		if not z:
			return _("Kein Programm gewählt")
		app = self.fenster.programmName(z.name)
		return (_("Eigene Einstellungen für {app}: an, drücken vergisst sie") if z.eigene
			else _("Eigene Einstellungen für {app}: aus, drücken merkt die jetzigen Einstellungen")).format(app=app)

	def knoepfeAuffrischen(self) -> None:
		for k in (self.teilenKnopf, self.zustandKnopf, self.seiteKnopf):
			k.aktualisieren()

	# --- Handlungen ---

	def aktualisieren(self, sofort: bool = False) -> None:
		jetzt = time.perf_counter()
		if not sofort and jetzt - self._zuletzt < _PROGRAMME_NEU_S:
			return
		self._zuletzt = jetzt
		try:
			self.liste.setze(self.fenster.p._programmZeilen())
		except Exception:
			log.error("NVZoom: Programmliste nicht aufgefrischt", exc_info=True)
		self.knoepfeAuffrischen()

	def weiterschalten(self) -> None:
		z = self.liste.gewaehlt()
		if z is None:
			ui.message(_("Kein Programm gewählt"))
			return
		try:
			self.fenster.p._setzeVergroessern(z.name)
		except Exception:
			log.error("NVZoom: Zustand des Programms nicht gesetzt", exc_info=True)
			ui.message(_("Das hat nicht geklappt"))
		self.aktualisieren(sofort=True)
		self.fenster.meldung = logik.programmZeileText(self.liste.gewaehlt() or z, self.fenster.programmName(z.name))

	def teilenUmschalten(self) -> None:
		try:
			self.fenster.p.script_teilenUmschalten(None)
		except Exception:
			log.error("NVZoom: Bildschirm teilen nicht umgeschaltet", exc_info=True)
			ui.message(_("Das hat nicht geklappt"))
		wx.CallLater(700, self.aktualisieren, True)

	def seiteTauschen(self) -> None:
		try:
			self.fenster.p._teilungSeiteTauschen()
		except Exception:
			log.error("NVZoom: Seite der Teilung nicht getauscht", exc_info=True)
			ui.message(_("Das hat nicht geklappt"))
		self.knoepfeAuffrischen()

	def eigeneUmschalten(self) -> None:
		z = self.liste.gewaehlt()
		if z is None:
			ui.message(_("Kein Programm gewählt"))
			return
		try:
			self.fenster.p._eigeneEinstellungenUmschalten(z.name, self.fenster)
		except Exception:
			log.error("NVZoom: eigene Einstellungen nicht umgeschaltet", exc_info=True)
			ui.message(_("Das hat nicht geklappt"))
		self.aktualisieren(sofort=True)

	def fokus(self) -> None:
		self.liste.SetFocus()

	def info(self) -> dict:
		"""Für den Testhelfer."""
		return {"zeilen": list(self.liste.texte), "markiert": self.liste.GetSelection(), "hatFokus": self.liste.HasFocus(),
			"zustandKnopf": self._zustandName(), "eigeneKnopf": self._eigeneName(), "teilenKnopf": self._teilenText(), "seiteKnopf": self._seiteText(), "sichtbar": self.IsShown()}


# ---------- Schwebender Knopf (Bedienfenster klein gemacht) ----------


class _LmKnopf(ctypes.Structure):
	_fields_ = [("groesse", ctypes.c_int32), ("x", ctypes.c_int32), ("y", ctypes.c_int32), ("durchmesser", ctypes.c_int32),
		("klickZaehler", ctypes.c_int32), ("gezogenZaehler", ctypes.c_int32), ("zieht", ctypes.c_int32), ("reserve", ctypes.c_int32)]


def _knopfDll(plugin):
	"""Die DLL mit den Knopf-Funktionen (lm_setzeKnopf ...) oder None, wenn sie fehlt oder zu alt ist. Der Knopf lebt im eigenen Faden der DLL: die Lupe muss nicht laufen."""
	dll = getattr(plugin, "_dll", None)
	if dll is None:
		return None
	if not hasattr(dll, "knopfVerfuegbar"):
		try:
			dll.lm_setzeKnopf.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_float]
			dll.lm_setzeKnopf.restype = None
			dll.lm_setzeKnopfText.argtypes = [ctypes.c_wchar_p]
			dll.lm_setzeKnopfText.restype = None
			dll.lm_setzeKnopfFarben.argtypes = [ctypes.c_uint32, ctypes.c_uint32]
			dll.lm_setzeKnopfFarben.restype = None
			dll.lm_holeKnopf.argtypes = [ctypes.POINTER(_LmKnopf)]
			dll.lm_holeKnopf.restype = ctypes.c_int
			dll.knopfVerfuegbar = True
		except AttributeError:
			dll.knopfVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den schwebenden Knopf nicht (zu alt)")
	return dll if dll.knopfVerfuegbar else None


def _flaechen() -> list[tuple[int, int, int, int]]:
	"""Arbeitsflächen aller Bildschirme (links, oben, rechts, unten) in Bildschirm-Pixeln; der Hauptbildschirm zuerst."""
	liste = []
	for i in range(wx.Display.GetCount()):
		d = wx.Display(i)
		r = d.GetClientArea()
		liste.append((not d.IsPrimary(), (r.x, r.y, r.x + r.width, r.y + r.height)))
	return [f for _p, f in sorted(liste, key=lambda e: e[0])]


def _skalaBei(x: int, y: int) -> float:
	"""Skalierung (1,0 = 96 dpi) des Bildschirms an dieser Stelle; None-sicher: 1,0, wenn Windows sie nicht verrät."""
	try:
		pt = ctypes.wintypes.POINT(int(x), int(y))
		von = ctypes.windll.user32.MonitorFromPoint
		von.restype = ctypes.c_void_p
		von.argtypes = [ctypes.wintypes.POINT, ctypes.c_uint]
		mon = von(pt, 2)  # MONITOR_DEFAULTTONEAREST
		dx, dy = ctypes.c_uint(96), ctypes.c_uint(96)
		if mon and ctypes.windll.shcore.GetDpiForMonitor(ctypes.c_void_p(mon), 0, ctypes.byref(dx), ctypes.byref(dy)) == 0 and dx.value:
			return dx.value / 96.0
	except Exception:
		pass
	return 1.0


class SchwebKnopf(wx.EvtHandler):
	"""Kleiner halbdurchsichtiger Knopf, der über allem liegt, solange das Bedienfenster minimiert ist (Rückmeldung 28.10.).

	Das Fenster gehört der DLL (lm_setzeKnopf: oberstes Fenster im UIAccess-Band, nimmt nie den Fokus, von der Lupe nicht vergrößert, auch bei ausgeschalteter
	Lupe da). Hier nur: anlegen, Lage merken, per Timer Klick und Ziehen abfragen. Ziehen verschiebt die DLL selbst; Klick ohne Ziehen öffnet das Bedienfenster.
	Für NVDA ist es eine Schaltfläche "NVZoom-Bedienfenster öffnen" (Objektnavigation, NVDA+Eingabe löst sie aus) - ohne Fokus, damit ein Klick das Programm dahinter nicht stört."""

	GROESSE_DIP = 56
	DECKKRAFT = 0.6
	RAND_DIP = 24  # Abstand vom Rand in der Standardlage
	_TAKT_MS = 100

	def __init__(self, fenster: "NVZoomFenster") -> None:
		super().__init__()
		self.fenster = fenster
		self._an = False
		self._klick = self._gezogen = 0
		self._timer = wx.Timer(self)
		self.Bind(wx.EVT_TIMER, self._beiTakt, self._timer)

	def zeigt(self) -> bool:
		return self._an

	def _dll(self):
		return _knopfDll(self.fenster.p)

	def _lage(self) -> tuple[int, int, int]:
		"""x, y, Durchmesser in Bildschirm-Pixeln: gemerkte Lage, sonst rechts oben auf dem Hauptbildschirm; immer ganz auf einem Bildschirm."""
		flaechen = _flaechen() or [(0, 0, 1920, 1080)]
		gespeichert = bm.knopfLageLesen(leseBasis(config.conf, "knopfLage", ""))
		g = int(round(self.GROESSE_DIP * _skalaBei(flaechen[0][0], flaechen[0][1])))
		x, y = gespeichert if gespeichert is not None else bm.knopfStandard(flaechen[0], g, int(round(self.RAND_DIP * g / self.GROESSE_DIP)))
		g = int(round(self.GROESSE_DIP * _skalaBei(x + g // 2, y + g // 2)))  # Größe nach dem Bildschirm, auf dem er liegt
		x, y = bm.knopfBegrenzen(x, y, g, flaechen)
		return x, y, g

	def _senden(self, dll, x: int, y: int, g: int) -> None:
		t = self.fenster.thema
		dll.lm_setzeKnopfText(_("NVZoom-Bedienfenster öffnen"))
		r, gr, b = bm.farbe(t.akzent)
		r2, g2, b2 = bm.farbe(t.akzentText)
		dll.lm_setzeKnopfFarben((r << 16) | (gr << 8) | b, (r2 << 16) | (g2 << 8) | b2)
		dll.lm_setzeKnopf(1, x, y, g, self.DECKKRAFT)

	def zeige(self) -> bool:
		dll = self._dll()
		if dll is None:
			return False
		try:
			x, y, g = self._lage()
			self._senden(dll, x, y, g)
			k = _LmKnopf()
			k.groesse = ctypes.sizeof(_LmKnopf)
			dll.lm_holeKnopf(ctypes.byref(k))
			self._klick, self._gezogen = k.klickZaehler, k.gezogenZaehler  # was vorher war, zählt nicht
			self._an = True
			self._timer.Start(self._TAKT_MS)
			return True
		except Exception:
			log.error("NVZoom: Schwebender Knopf nicht angelegt", exc_info=True)
			return False

	def verberge(self) -> None:
		self._timer.Stop()
		if not self._an:
			return
		self._an = False
		try:
			dll = self._dll()
			if dll is not None:
				dll.lm_setzeKnopf(0, 0, 0, 0, 0.0)
		except Exception:
			log.error("NVZoom: Schwebender Knopf nicht abgebaut", exc_info=True)

	def _beiTakt(self, evt) -> None:
		dll = self._dll()
		if dll is None or not self._an:
			return
		k = _LmKnopf()
		k.groesse = ctypes.sizeof(_LmKnopf)
		try:
			steht = dll.lm_holeKnopf(ctypes.byref(k))
			if k.gezogenZaehler != self._gezogen:
				self._gezogen = k.gezogenZaehler
				if steht:
					self._lageMerken(dll, k.x, k.y, k.durchmesser)
			if k.klickZaehler != self._klick:
				self._klick = k.klickZaehler
				self.fenster.wiederherstellen()  # verbirgt den Knopf wieder
		except Exception:
			log.error("NVZoom: Schwebender Knopf nicht abgefragt", exc_info=True)

	def _lageMerken(self, dll, x: int, y: int, durchmesser: int) -> None:
		"""Nach dem Ziehen: ganz auf den Bildschirm zurückholen (Größe nach dem neuen Bildschirm) und für das nächste Mal merken."""
		g = int(round(self.GROESSE_DIP * _skalaBei(x + durchmesser // 2, y + durchmesser // 2)))
		nx, ny = bm.knopfBegrenzen(x, y, g, _flaechen() or [(0, 0, 1920, 1080)])
		if (nx, ny, g) != (x, y, durchmesser):
			dll.lm_setzeKnopf(1, nx, ny, g, self.DECKKRAFT)
		schreibeBasis(config.conf, "knopfLage", bm.knopfLageText(nx, ny))


# ---------- Das Fenster ----------


class NVZoomFenster(wx.Frame):
	def __init__(self, plugin, einstellungenOeffnen) -> None:
		stil = (wx.DEFAULT_FRAME_STYLE & ~(wx.MAXIMIZE_BOX | wx.RESIZE_BORDER)) | wx.STAY_ON_TOP
		super().__init__(None, title=_fensterTitel(), style=stil)
		# Eigenes Icon in Titelleiste und Taskleiste (Vorschlag E, 27.10.; werkzeug\icon-bauen.py), sonst zeigte Windows ein Allerwelts-Symbol
		try:
			import os

			icon = os.path.join(os.path.dirname(__file__), "nvzoom.ico")
			if os.path.isfile(icon):
				self.SetIcons(wx.IconBundle(icon, wx.BITMAP_TYPE_ICO))
		except Exception:
			log.debugWarning("NVZoom: Icon des Bedienfensters nicht gesetzt", exc_info=True)
		try:  # eigener Taskleisten-Knopf mit diesem Icon (sonst gruppiert Windows das Fenster unter nvda.exe mit NVDAs Logo)
			from . import taskleiste

			taskleiste.setzeKennung(self.GetHandle())
		except Exception:
			log.debugWarning("NVZoom: eigene Taskleisten-Gruppe nicht gesetzt", exc_info=True)
		self.p = plugin
		self.meldung = _("Bereit")
		self.reiter = "lupe"
		self.mini = False
		self.endgueltig = False
		self._defs = bereiche(plugin, self, einstellungenOeffnen)
		for kennung, defs in self._defs.items():
			if len(defs) > _KACHELN:
				log.error(f"NVZoom: Reiter {kennung} hat {len(defs)} Kacheln, Platz ist für {_KACHELN}: {[d.name for d in defs[_KACHELN:]]} fehlen")
		self.knopf = SchwebKnopf(self)
		self._liste: Auswahlliste | None = None
		self._listeZu = (None, 0.0)  # Kachel und Zeitpunkt, an dem ihre Liste durch Klick daneben zuging
		self._timer = wx.Timer(self)
		self.Bind(wx.EVT_TIMER, lambda e: self.aktualisieren(), self._timer)
		self.Bind(wx.EVT_CLOSE, self._beiSchliessen)
		self.Bind(wx.EVT_CHAR_HOOK, self._beiTaste)
		self.Bind(wx.EVT_ICONIZE, self._beiMinimieren)
		self._baue()
		self.themaAnwenden()
		self.Centre()

	@property
	def thema(self) -> bm.Thema:
		try:
			return bm.thema(config.conf["nvZoom"]["bedienThema"])
		except Exception:
			return bm.THEMEN["Dunkel"]

	# --- Aufbau ---

	def _baue(self) -> None:
		self.wurzel = wx.Panel(self)
		haupt = wx.BoxSizer(wx.VERTICAL)

		self.kopf = wx.Panel(self.wurzel)
		kopf = wx.BoxSizer(wx.HORIZONTAL)
		# 23.12.2026 (Johannes: "groß und nicht gut genutzt"): ohne Logo (steht in der Titelleiste) und ohne Fußzeile (Tastenhinweis jetzt im Titel, Meldungen spricht NVDA,
		# den Wert zeigt die Kachel). Die Kopfzeile ist damit so breit wie die Kacheln, rechts bleibt keine leere Fläche. Schrift- und Kachelbreite unverändert.
		self.reiterKnoepfe = []
		self.reiterLeiste = wx.FlexGridSizer(1, len(_REITER), 0, 0)
		for kennung, name in _REITER:
			name = _(name)
			k = Knopf(self.kopf, self, (len(name) * 9 + 24, 40), text=name, art="reiter", name=name,
				beiKlick=lambda kennung=kennung: self.zeigeReiter(kennung), ausgewaehlt=lambda kennung=kennung: self.reiter == kennung)
			self.reiterKnoepfe.append(k)
			self.reiterLeiste.Add(k, 0, wx.RIGHT, 0)  # Abstand kommt vom Ring-Platz der Knöpfe
		kopf.Add(self.reiterLeiste, 0, wx.ALIGN_CENTER_VERTICAL | wx.LEFT, self.FromDIP(6))
		# Mini-Leiste: nur Zoom
		self.miniZoom = wx.BoxSizer(wx.HORIZONTAL)
		self.miniRunter = Knopf(self.kopf, self, (44, 40), text="−", name=lambda: _("Verkleinern, {zoom}").format(zoom=self.zoomSprech()), beiKlick=self.zoomRunter, schriftPt=16,
			taste=N_("Pfeil runter"), direkt=N_("NVDA+Strg+Umschalt+J"))
		self.miniAnzeige = Anzeige(self.kopf, self, (90, 40), "zoom")
		self.miniHoch = Knopf(self.kopf, self, (44, 40), text="+", art="akzent", name=lambda: _("Vergrößern, {zoom}").format(zoom=self.zoomSprech()), beiKlick=self.zoomHoch, schriftPt=16,
			taste=N_("Pfeil hoch"), direkt=N_("NVDA+Strg+Umschalt+U"))
		for c in (self.miniRunter, self.miniAnzeige, self.miniHoch):
			self.miniZoom.Add(c, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, 0)
		kopf.Add(self.miniZoom, 0, wx.ALIGN_CENTER_VERTICAL | wx.LEFT, self.FromDIP(6))
		self.kopfFuellung = kopf.AddStretchSpacer()
		rechts = wx.BoxSizer(wx.HORIZONTAL)  # als Gruppe: rutscht auf schmalen Bildschirmen in eine zweite Zeile
		self.anAus = AnAus(self.kopf, self, (150, 40))  # breiter: die Taste steht unter "An"/"Aus"
		rechts.Add(self.anAus, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, self.FromDIP(6))
		self.miniKnopf = Knopf(self.kopf, self, (44, 40), symbol="pfeil", name=lambda: _("Alle Bereiche zeigen") if self.mini else _("Auf Mini-Leiste verkleinern"),
			beiKlick=self.miniUmschalten)
		rechts.Add(self.miniKnopf, 0, wx.ALIGN_CENTER_VERTICAL | wx.RIGHT, self.FromDIP(8))
		kopf.Add(rechts, 0, wx.ALIGN_CENTER_VERTICAL)
		self.kopfRechts = kopf.GetItem(kopf.GetItemCount() - 1)
		self.kopf.SetSizer(kopf)
		self.kopf.SetMinSize(self.FromDIP(wx.Size(-1, 56)))
		haupt.Add(self.kopf, 0, wx.EXPAND)

		self.koerper = wx.Panel(self.wurzel)
		koerper = wx.BoxSizer(wx.HORIZONTAL)
		self.zoomBlock = wx.Panel(self.koerper)
		zb = wx.BoxSizer(wx.VERTICAL)
		self.zoomAnzeige = Anzeige(self.zoomBlock, self, (120, 48), "zoom")
		zb.Add(self.zoomAnzeige, 0, wx.ALIGN_CENTER_HORIZONTAL | wx.TOP, self.FromDIP(6))
		zeile = wx.BoxSizer(wx.HORIZONTAL)
		self.zoomRunterKnopf = Knopf(self.zoomBlock, self, (56, 44), text="−", name=lambda: _("Verkleinern, {zoom}").format(zoom=self.zoomSprech()), beiKlick=self.zoomRunter, schriftPt=18,
			taste=N_("Pfeil runter"), direkt=N_("NVDA+Strg+Umschalt+J"))
		self.zoomHochKnopf = Knopf(self.zoomBlock, self, (56, 44), text="+", art="akzent", name=lambda: _("Vergrößern, {zoom}").format(zoom=self.zoomSprech()), beiKlick=self.zoomHoch, schriftPt=18,
			taste=N_("Pfeil hoch"), direkt=N_("NVDA+Strg+Umschalt+U"))
		zeile.Add(self.zoomRunterKnopf, 0, wx.RIGHT, 0)
		zeile.Add(self.zoomHochKnopf)
		zb.Add(zeile, 0, wx.ALIGN_CENTER_HORIZONTAL | wx.TOP, self.FromDIP(6))
		schnell = wx.GridSizer(2, 2, 0, 0)
		self.schnellKnoepfe = []
		for z in bm.ZOOM_SCHNELL:
			k = Knopf(self.zoomBlock, self, (56, 30), text=bm.zoomAnzeige(z), name=zoomGesprochen(bm.zoomAnzeige(z)),
				beiKlick=lambda z=z: self.setzeZoom(z), ausgewaehlt=lambda z=z: abs(self.zoom() - z) < 0.01, schriftPt=11)
			self.schnellKnoepfe.append(k)
			schnell.Add(k)
		zb.Add(schnell, 0, wx.ALIGN_CENTER_HORIZONTAL | wx.TOP | wx.BOTTOM, self.FromDIP(6))
		self.zoomBlock.SetSizer(zb)
		koerper.Add(self.zoomBlock, 0, wx.EXPAND | wx.ALL, self.FromDIP(6))
		gitter = wx.GridSizer(2, 3, 0, 0)  # Abstand der Kacheln kommt vom Ring-Platz (je 5 px)
		self.kacheln = [Kachel(self.koerper, self) for _i in range(_KACHELN)]
		for k in self.kacheln:
			gitter.Add(k)
		koerper.Add(gitter, 0, wx.TOP | wx.BOTTOM | wx.RIGHT, self.FromDIP(6))
		self.gitter = gitter
		self.programmSeite = ProgrammSeite(self.koerper, self)  # Reiter "Programme": statt der Kacheln
		koerper.Add(self.programmSeite, 0, wx.EXPAND | wx.TOP | wx.BOTTOM | wx.RIGHT, self.FromDIP(6))
		self.koerper.SetSizer(koerper)
		haupt.Add(self.koerper, 0, wx.EXPAND)

		self.wurzel.SetSizer(haupt)
		rahmen = wx.BoxSizer(wx.VERTICAL)  # eigener Sizer am Fenster, damit Fit() die Größe aus dem Inhalt nimmt
		rahmen.Add(self.wurzel, 1, wx.EXPAND)
		self.SetSizer(rahmen)
		self.zeigeReiter("lupe", sagen=False)
		self._miniAnwenden()

	def themaAnwenden(self) -> None:
		t = self.thema
		self.wurzel.SetBackgroundColour(_farbe(t.grund))
		self.koerper.SetBackgroundColour(_farbe(t.grund))
		self.kopf.SetBackgroundColour(_farbe(t.flaeche))
		self.zoomBlock.SetBackgroundColour(_farbe(t.flaeche))
		self.programmSeite.themaAnwenden()
		self.SetBackgroundColour(_farbe(t.grund))
		self.Refresh()

	# --- Zustand ---

	def zoom(self) -> float:
		try:
			return float(self.p._einstellungen["zoom"])
		except Exception:
			return 1.0

	def zoomText(self) -> str:
		return bm.zoomAnzeige(round(self.zoom(), 2))

	def zoomSprech(self) -> str:
		return zoomGesprochen(self.zoomText())

	def lupeAn(self) -> bool:
		try:
			return self.p._laeuft()
		except Exception:
			return False

	# --- Handlungen ---

	def _sicher(self, fn, *args) -> None:
		try:
			fn(*args)
		except Exception:
			log.error("NVZoom: Bedienfenster-Aktion fehlgeschlagen", exc_info=True)
			ui.message(_("Das hat nicht geklappt"))
		self.aktualisieren()

	def fuehreAus(self, d: Def, index: int | None) -> None:
		if index is None:
			self._sicher(d.weiter)
		else:
			self._sicher(d.setze, index)
		self.meldung = d.anzeigeName() if d.art == "aktion" else bm.zugangsName(d.anzeigeName(), d.gesprochen())

	def zoomHoch(self) -> None:
		self._sicher(self.p.script_zoomHoeher, None)
		self.meldung = self.zoomSprech()

	def zoomRunter(self) -> None:
		self._sicher(self.p.script_zoomNiedriger, None)
		self.meldung = self.zoomSprech()

	def setzeZoom(self, z: float) -> None:
		def tun():
			self.p._einstellungen["zoom"] = z
			if self.p._laeuft():
				self.p._dll.lm_setzeZoom(z)
			ui.message(zoomGesprochen(bm.zoomAnzeige(z)))

		self._sicher(tun)
		self.meldung = self.zoomSprech()

	def lupeUmschalten(self) -> None:
		self._sicher(self.p.script_lupeUmschalten, None)
		self.meldung = _("Lupe an") if self.lupeAn() else _("Lupe aus")

	def zeigeReiter(self, kennung: str, sagen: bool = True) -> None:
		self.reiter = kennung
		defs = self._defs[kennung]
		programme = kennung == "programme"
		self.koerper.GetSizer().Show(self.gitter, not programme)
		for i, k in enumerate(self.kacheln):  # nach Show(gitter): das zeigt auch leere Plätze wieder (NVDA las dort nur "Schalter", 23.12.2026)
			k.setzeDef(defs[i] if i < len(defs) else None)
		self.programmSeite.Show(programme)
		if programme:
			self.programmSeite.aktualisieren(sofort=True)
		for k in self.reiterKnoepfe:
			k.Refresh()
		self.koerper.Layout()
		if sagen:
			self.meldung = _(dict(_REITER)[kennung])

	def miniUmschalten(self) -> None:
		self.mini = not self.mini
		self._miniAnwenden()
		ui.message(_("Mini-Leiste") if self.mini else _("Alle Bereiche"))

	def _miniAnwenden(self) -> None:
		voll = not self.mini
		for k in self.reiterKnoepfe:
			k.Show(voll)
		for c in (self.miniRunter, self.miniAnzeige, self.miniHoch):
			c.Show(self.mini)
		self.koerper.Show(voll)
		self.miniKnopf.symbol = "pfeil" if self.mini else "pfeilHoch"  # Pfeil zeigt, wohin es geht: aufklappen / einklappen
		self._einpassen()
		self.miniKnopf.Refresh()

	def _anordnen(self, stufe: int) -> None:
		"""0: alles nebeneinander. 1: Hochkant - Kopf in zwei Zeilen, zwei Spalten Kacheln. 2: sehr schmal - dazu zwei Zeilen Reiter und der Zoom über den Kacheln."""
		self._stufe = stufe
		n = len(self.reiterKnoepfe)
		self.reiterLeiste.SetCols(n if stufe < 2 else (n + 1) // 2)
		self.reiterLeiste.SetRows(1 if stufe < 2 else 2)
		self.kopf.GetSizer().SetOrientation(wx.VERTICAL if stufe and not self.mini else wx.HORIZONTAL)
		self.kopfRechts.SetFlag(wx.ALIGN_RIGHT if stufe and not self.mini else wx.ALIGN_CENTER_VERTICAL)
		self.kopf.SetMinSize(self.FromDIP(wx.Size(-1, 56 if self.mini else (56, 106, 156)[stufe])))
		self.gitter.SetCols(2 if stufe else 3)
		self.gitter.SetRows((_KACHELN + 1) // 2 if stufe else 2)
		self.programmSeite.spalten(2 if stufe else 3)
		self.koerper.GetSizer().SetOrientation(wx.VERTICAL if stufe == 2 else wx.HORIZONTAL)
		self.SetMinSize(wx.DefaultSize)
		for f in (self.kopf, self.zoomBlock, self.koerper, self.wurzel):
			f.InvalidateBestSize()
		self.Layout()
		self.Fit()

	_passtFuer = None
	testBreite = 0  # nur zum Prüfen: so tun, als wäre der Bildschirm so breit

	def _einpassen(self) -> None:
		"""Größte Anordnung, die auf den Bildschirm passt (Hochkant-Bildschirme sind schmäler als das Fenster); danach ganz auf den Bildschirm schieben."""
		nr = wx.Display.GetFromWindow(self)
		fl = wx.Display(nr if nr != wx.NOT_FOUND else 0).GetClientArea()
		if self._passtFuer == (fl.width, self.mini, self.testBreite) and fl.Contains(self.GetRect()):
			return
		self._passtFuer = (fl.width, self.mini, self.testBreite)
		breite = self.testBreite or fl.width
		for stufe in range(3):
			self._anordnen(stufe)
			if self.GetSize().width <= breite:
				break
		if self.IsShown() or self.testBreite:
			x, y = self.GetPosition()
			b, h = self.GetSize()
			self.SetPosition((max(fl.x, min(x, fl.x + fl.width - b)), max(fl.y, min(y, fl.y + fl.height - h))))

	# --- Auswahlliste ---

	def zeigeListe(self, kachel: "Kachel", texte: list[str], aktuell: int, beiWahl, name: str) -> None:
		"""Öffnet die Auswahlliste unter der Kachel (nicht doppelt; ein Klick auf den Pfeil, während die Liste offen ist, schließt sie nur)."""
		alt, zeit = self._listeZu
		if self._liste is not None:
			war = self._liste.kachel
			self.schliesseListe()
			if war is kachel:
				return
		elif alt is kachel and time.perf_counter() - zeit < 0.3:
			return
		self._liste = Auswahlliste(self, kachel, texte, aktuell, beiWahl, name)

	def schliesseListe(self) -> None:
		if self._liste is not None:
			self._liste.schliessen(zurueck=False)

	def _listeGeschlossen(self, liste: "Auswahlliste", zurueck: bool) -> None:
		if self._liste is liste:
			self._liste = None
		self._listeZu = (liste.kachel, time.perf_counter()) if not zurueck else (None, 0.0)
		if zurueck:
			self.Raise()
			wx.CallAfter(liste.kachel.SetFocus)

	# --- Anzeigen, Verbergen, Auffrischen ---

	def programmName(self, prozess: str) -> str:
		"""Lesbarer Name für die Programmliste ("Microsoft Word" statt "winword"). Windows-Apps laufen alle in Fenstern von applicationframehost.exe."""
		app = logik.appVonProzess(prozess)
		return _("Windows-Apps") if app == "applicationframehost" else self.p._programmAnzeige(app)

	def _entsperren(self) -> None:
		"""Ein sperrender Dialog von NVDA oder NVZoom (z. B. "NVDA ist nicht installiert" bei mobilem NVDA) sperrt alle Fenster mit. Das Bedienfenster lag dann
		darüber, reagierte auf nichts und NVDA schwieg (23.12.2026, wirkte wie ein Absturz). Es gehört nicht zu diesen Dialogen und bleibt bedienbar;
		nur ein eigener Dialog (Elternfenster = Bedienfenster) darf es sperren."""
		if self.IsEnabled():
			return
		for w in wx.GetTopLevelWindows():
			if isinstance(w, wx.Dialog) and w.IsModal() and w.GetParent() is self:
				return
		self.Enable(True)

	def aktualisieren(self) -> None:
		if not self.IsShown():
			return
		self._entsperren()
		for c in [*self.kacheln, *self.reiterKnoepfe, *self.schnellKnoepfe, self.zoomAnzeige, self.miniAnzeige, self.anAus,
				self.zoomHochKnopf, self.zoomRunterKnopf, self.miniHoch, self.miniRunter]:
			if c.IsShown():
				c.aktualisieren()
		if self.programmSeite.IsShown():
			self.programmSeite.aktualisieren()

	def zeigen(self) -> None:
		if self.IsIconized():
			self.Iconize(False)  # der Knopf verschwindet dabei (EVT_ICONIZE)
		self.themaAnwenden()
		# Erst aktualisieren, dann zeigen: danach muss der Faden sofort weiter Nachrichten holen, damit die Lupe das Fenster gleich unter sich
		# schieben kann (sonst lag es gemessen ~10 ms unvergrößert vor der Lupe)
		self.aktualisieren()
		self.Show()
		self._einpassen()  # der Bildschirm kann inzwischen ein anderer oder gedreht sein
		self._entsperren()
		self.Raise()
		self._timer.Start(_AKTUALISIEREN_MS)
		next((k for k in self.reiterKnoepfe if k.ausgewaehlt() and k.IsShown()), self.anAus).SetFocus()

	def verbergen(self) -> None:
		self._timer.Stop()
		self.schliesseListe()
		self.knopf.verberge()
		self.Hide()

	def wiederherstellen(self) -> None:
		"""Klick auf den schwebenden Knopf: Bedienfenster wieder groß zeigen, Knopf weg."""
		self.knopf.verberge()
		self.zeigen()

	def _beiMinimieren(self, evt) -> None:
		# Minimieren-Knopf der Titelleiste und Escape: ein halbdurchsichtiger Knopf bleibt im Vordergrund
		if evt.IsIconized():
			self.schliesseListe()
			if self.knopf.zeige():
				ui.message(_("Bedienfenster klein gemacht, schwebender Knopf liegt bereit"))
		else:
			self.knopf.verberge()
		evt.Skip()

	def verkleinern(self) -> None:
		"""Escape und Taste fürs Bedienfenster: wie der Minimieren-Knopf (schwebender Knopf erscheint, Ansage kommt von _beiMinimieren)."""
		if not self.IsShown() or self.IsIconized():
			return
		self.schliesseListe()
		self.Iconize(True)

	def umschalten(self) -> None:
		if self.IsShown() and self.IsActive():
			self.verkleinern()
		else:
			self.zeigen()

	def _beiTaste(self, evt) -> None:
		code = evt.GetKeyCode()
		if code == wx.WXK_ESCAPE:
			self.verkleinern()
			return
		if code == wx.WXK_TAB and evt.ControlDown():  # Strg+Tab / Strg+Umschalt+Tab: nächster / voriger Reiter
			self._reiterWeiter(-1 if evt.ShiftDown() else 1)
			return
		if code in (wx.WXK_RETURN, wx.WXK_NUMPAD_ENTER) and not evt.HasAnyModifiers() and not evt.ShiftDown():
			fokus = wx.Window.FindFocus()
			if isinstance(fokus, _Flaeche):  # Windows behält die Eingabetaste für den Standardknopf, bei der Kachel kam sie nie an (23.12.2026)
				fokus.ausloesen()
				return
		if code in _PFEILTASTEN and not evt.HasAnyModifiers() and not evt.ShiftDown() and self._pfeil(code):
			return
		evt.Skip()

	def _reiterWeiter(self, schritt: int) -> None:
		namen = [k for k, _n in _REITER]
		i = (namen.index(self.reiter) + schritt) % len(namen)
		fokus = wx.Window.FindFocus()
		self.zeigeReiter(namen[i])
		if fokus in self.reiterKnoepfe:
			self.reiterKnoepfe[i].SetFocus()  # NVDA nennt den Reiter
		else:
			ui.message(_(_REITER[i][1]))

	def _pfeil(self, code: int) -> bool:
		"""Pfeiltasten: auf den Reitern links/rechts zum Nachbarn, auf den Kacheln im Gitter (3 je Zeile). True = verbraucht."""
		fokus = wx.Window.FindFocus()
		if fokus in self.reiterKnoepfe:
			if code in (wx.WXK_LEFT, wx.WXK_RIGHT):
				self._reiterWeiter(-1 if code == wx.WXK_LEFT else 1)
			return True
		if fokus in self.kacheln:
			i = self.kacheln.index(fokus) + {wx.WXK_LEFT: -1, wx.WXK_RIGHT: 1, wx.WXK_UP: -self.gitter.GetCols(), wx.WXK_DOWN: self.gitter.GetCols()}[code]
			if 0 <= i < len(self.kacheln) and self.kacheln[i].IsShown():
				self.kacheln[i].SetFocus()
			return True
		return False

	def _beiSchliessen(self, evt) -> None:
		if self.endgueltig or not evt.CanVeto():
			self._timer.Stop()
			self.schliesseListe()
			self.knopf.verberge()
			self.Destroy()
			return
		evt.Veto()
		self.verbergen()
