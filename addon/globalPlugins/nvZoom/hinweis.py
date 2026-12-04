# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Hinweis, solange die Lupen-Schicht offen ist
#
# Wer sehen kann, merkt sonst nicht, dass nach NVDA+Z eine Schicht offen ist (nur ein Ton und "Lupe"). Der Hinweis ist eine ruhige Plakette oben in der Mitte:
#   - Lupe AN:  die Maschine zeichnet sie selbst ins Lupenbild (lm_setzeHinweis, fester Ausgabe-Pixel-Maßstab, mit der Windows-Skalierung gewachsen).
#   - Lupe AUS: ein kleines eigenes Fenster (wx, nicht fokussierbar, klickdurchlässig, immer oben) mit demselben Aussehen.
# Gesteuert wird alles von HinweisMixin in __init__.py (hinweisZeigen / hinweisWeg); diese Datei kennt nur das Ersatzfenster.
# Prüfung der reinen Teile ohne NVDA:  python -I hinweis.py

from __future__ import annotations

try:
	from .sprache import _
except ImportError:  # als Skript gestartet
	_ = lambda s: s

SCHRIFT = 0xFFEB3B  # Gelb auf Dunkelblau: hoher Kontrast (wie die Lesezeile)
GRUND = 0x0B1F4D


def hinweisText() -> str:
	return _("NVZoom-Befehle: Buchstabe drücken, H = Hilfe, Esc = zurück")


def kontrast(a: int, b: int) -> float:
	"""WCAG-Kontrastverhältnis zweier 0xRRGGBB-Farben."""

	def lum(c: int) -> float:
		werte = []
		for s in (16, 8, 0):
			v = ((c >> s) & 0xFF) / 255.0
			werte.append(v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4)
		return 0.2126 * werte[0] + 0.7152 * werte[1] + 0.0722 * werte[2]

	la, lb = lum(a), lum(b)
	return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


class HinweisFenster:
	"""Kleines Ersatzfenster für den Hinweis, wenn die Lupe aus ist."""

	def __init__(self) -> None:
		self._rahmen = None
		self._text = ""
		self._schrift = SCHRIFT
		self._grund = GRUND

	def sichtbar(self) -> bool:
		return self._rahmen is not None and bool(self._rahmen.IsShown())

	def rechteck(self) -> tuple[int, int, int, int] | None:
		"""Lage auf dem Bildschirm (links, oben, rechts, unten) oder None."""
		if not self.sichtbar():
			return None
		r = self._rahmen.GetRect()
		return (r.x, r.y, r.x + r.width, r.y + r.height)

	def zeigen(self, text: str, schrift: int = SCHRIFT, grund: int = GRUND) -> None:
		import wx

		self._text, self._schrift, self._grund = text, schrift, grund
		if self._rahmen is None:
			self._rahmen = wx.Frame(
				None,
				title="NVZoom",
				style=wx.FRAME_NO_TASKBAR | wx.STAY_ON_TOP | wx.BORDER_NONE | wx.FRAME_TOOL_WINDOW,
			)
			self._rahmen.Bind(wx.EVT_PAINT, self._malen)
			self._rahmen.Bind(wx.EVT_ERASE_BACKGROUND, lambda e: None)
		rahmen = self._rahmen
		massstab = 1.0
		try:
			massstab = max(1.0, float(rahmen.GetDPIScaleFactor()))
		except Exception:
			pass
		self._px = int(22 * massstab)
		font = wx.Font(wx.FontInfo(wx.Size(0, self._px)).FaceName("Segoe UI").Bold())
		rahmen.SetFont(font)
		dc = wx.ClientDC(rahmen)
		dc.SetFont(font)
		b, h = dc.GetTextExtent(text)
		self._rand = max(2, int(3 * massstab))
		self._padX = int(0.9 * self._px)
		self._padY = int(0.45 * self._px)
		anzeige = wx.Display(0).GetGeometry()
		breite = min(b + 2 * self._padX, int(anzeige.width * 0.94))
		hoehe = h + 2 * self._padY
		self._textX = self._padX if b + 2 * self._padX <= breite else max(2, (breite - b) // 2)
		rahmen.SetSize(anzeige.x + (anzeige.width - breite) // 2, anzeige.y + int(0.6 * self._px), breite, hoehe)
		try:
			import ctypes

			hwnd = rahmen.GetHandle()
			u = ctypes.windll.user32
			stil = u.GetWindowLongW(hwnd, -20)
			# klickdurchlässig (TRANSPARENT + LAYERED), nie aktiv (NOACTIVATE), kein Eintrag in Alt+Tab (TOOLWINDOW)
			u.SetWindowLongW(hwnd, -20, stil | 0x20 | 0x80000 | 0x08000000 | 0x80)
			u.SetLayeredWindowAttributes(hwnd, 0, 255, 2)
		except Exception:
			pass
		rahmen.ShowWithoutActivating()
		rahmen.Refresh()

	def _malen(self, evt) -> None:
		import wx

		dc = wx.PaintDC(self._rahmen)
		g, s = self._grund, self._schrift
		grund = wx.Colour((g >> 16) & 0xFF, (g >> 8) & 0xFF, g & 0xFF)
		schrift = wx.Colour((s >> 16) & 0xFF, (s >> 8) & 0xFF, s & 0xFF)
		b, h = self._rahmen.GetClientSize()
		dc.SetBackground(wx.Brush(grund))
		dc.Clear()
		dc.SetPen(wx.Pen(schrift, self._rand))
		dc.SetBrush(wx.TRANSPARENT_BRUSH)
		halb = self._rand // 2
		dc.DrawRoundedRectangle(halb, halb, b - 2 * halb, h - 2 * halb, 0.27 * self._px)
		dc.SetFont(self._rahmen.GetFont())
		dc.SetTextForeground(schrift)
		dc.DrawText(self._text, self._textX, self._padY)

	def verstecken(self) -> None:
		if self._rahmen is not None:
			self._rahmen.Hide()

	def abbauen(self) -> None:
		if self._rahmen is not None:
			try:
				self._rahmen.Destroy()
			except Exception:
				pass
			self._rahmen = None


if __name__ == "__main__":
	assert hinweisText().startswith("NVZoom")
	assert kontrast(SCHRIFT, GRUND) > 7.0, kontrast(SCHRIFT, GRUND)  # WCAG AAA für normalen Text
	assert abs(kontrast(0xFFFFFF, 0x000000) - 21.0) < 0.01
	f = HinweisFenster()
	assert not f.sichtbar() and f.rechteck() is None
	f.verstecken()
	f.abbauen()
	print("hinweis.py: ALLES GUT")
