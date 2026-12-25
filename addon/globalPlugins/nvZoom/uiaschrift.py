# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schrift aus Programmen lesen, die UI Automation sprechen (24.12.2026): Text, Schriftart, Größe, Farbe und Lage der Zeilen in der Ansicht.
# Gleiches Vorgehen wie webschrift.Leser (Browser, IAccessible2); hier fragt _frage das Textmuster der Windows-Schnittstelle. Die Maschine prüft jede Zeile am
# Bild: falsche Angaben eines Programms geben kein falsches Bild, dort bleibt das vergrößerte Pixelbild.
import ctypes
import ctypes.wintypes

from . import webschrift

_FAMILIE, _GROESSE, _GEWICHT, _FARBE, _KURSIV = 40005, 40006, 40007, 40008, 40014   # UIA_FontName/FontSize/FontWeight/ForegroundColor/IsItalic-AttributeId
_ZEICHEN, _FORMAT, _WORT, _ZEILE = 0, 1, 2, 3   # TextUnit
_ANFANG, _ENDE = 0, 1   # TextPatternRangeEndpoint
ZEILEN_MAX = 120   # je Richtung


def naturBreite(art: str, dicke: int, kursiv: bool, text: str) -> float:
	"""Breite des Texts bei 100 Pixel Schriftgröße (GDI)."""
	u, g = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")
	u.GetDC.restype = g.CreateFontW.restype = g.SelectObject.restype = ctypes.c_void_p
	dc = ctypes.c_void_p(u.GetDC(None))
	schrift = ctypes.c_void_p(g.CreateFontW(-100, 0, 0, 0, dicke, int(kursiv), 0, 0, 1, 0, 0, 4, 0, ctypes.c_wchar_p(art)))
	alt = ctypes.c_void_p(g.SelectObject(dc, schrift))
	mass = (ctypes.c_long * 2)()
	g.GetTextExtentPoint32W(dc, ctypes.c_wchar_p(text), len(text.encode("utf-16-le")) // 2, mass)
	g.SelectObject(dc, alt)
	g.DeleteObject(schrift)
	u.ReleaseDC(None, dc)
	return float(mass[0])


def tinte(daten, b: int, h: int) -> tuple[int, int] | None:
	"""Erste und letzte Spalte mit Schrift in einer Zelle (BGRX): Spalten, die nicht einfarbig im Ton des Grunds sind; der Rand (2 Pixel, Gitterlinien) zählt nicht."""
	if b < 8 or h < 8:
		return None
	mitte = (h // 2 * b + b - 4) * 4   # Grund: rechts in der Mitte; steht dort Schrift, links
	grund = daten[mitte:mitte + 3]
	links = (h // 2 * b + 3) * 4
	if daten[links:links + 3] != grund and daten[(3 * b + b - 4) * 4:(3 * b + b - 4) * 4 + 3] != grund:
		grund = daten[links:links + 3]
	voll = []
	for x in range(2, b - 2):
		n = sum(max(abs(daten[(y * b + x) * 4 + k] - grund[k]) for k in range(3)) > 24 for y in range(3, h - 3))
		if n == h - 6 and x > b // 2:   # durchgehend von oben bis unten: Gitterlinie, dahinter beginnt die nächste Zelle
			break
		if n:
			voll.append(x)
	return (voll[0], voll[-1] + 1) if voll else None


class _Format:
	@staticmethod
	def splitIA2Attribs(f):
		return f


class _Stueck:
	"""Ein Textstück als Anker, mit denselben Fragen wie ein Textobjekt des Browsers."""

	def __init__(self, leser, bereich, laenge) -> None:
		self._l, self.bereich, self._n = leser, bereich, laenge

	def text(self, _a, _b):
		return self.bereich.GetText(self._n + 1)

	def attributes(self, _p):
		return 0, 0, self._l.format(self.bereich)


class UiaLeser(webschrift.Leser):
	def __init__(self, ausschnitt, dpi: int = 96) -> None:
		import UIAHandler
		from comInterfaces import UIAutomationClient
		self._u = UIAutomationClient
		self._client = UIAHandler.handler.clientObject
		self._gemischt = self._client.ReservedMixedAttributeValue
		self._h = _Format
		self.dpi = dpi
		self._massstaebe = []   # gemessene Größe / gemeldete Größe (Word meldet Punkte ohne seinen eigenen Zoom)
		self._zelle = False   # Tabellenzelle (Excel): das Rechteck passt nicht zur Schrift
		self._grund(ausschnitt)

	def _rechteck(self, t, _i):
		self.aufrufe += 1
		return self._lage(t.bereich)

	@staticmethod
	def _lage(bereich):
		w = bereich.GetBoundingRectangles()
		r = [(w[i], w[i + 1], w[i] + w[i + 2], w[i + 1] + w[i + 3]) for i in range(0, len(w or ()) - 3, 4) if w[i + 2] > 0 and w[i + 3] > 0]
		if not r:
			return None
		return (round(min(x[0] for x in r)), round(min(x[1] for x in r)), round(max(x[2] for x in r)), round(max(x[3] for x in r)))

	def _wert(self, bereich, nr):
		self.aufrufe += 1
		v = bereich.GetAttributeValue(nr)
		return None if v is None or isinstance(v, (tuple, list)) or not isinstance(v, (int, float, str, bool)) else v

	def format(self, bereich) -> dict:
		"""Format in den Namen des Browsers; leer, wenn gemischt oder unbekannt."""
		art, punkt = self._wert(bereich, _FAMILIE), self._wert(bereich, _GROESSE)
		if not art or not punkt:
			return {}
		dicke, farbe, kursiv = self._wert(bereich, _GEWICHT), self._wert(bereich, _FARBE), self._wert(bereich, _KURSIV)
		f = {"font-family": str(art), "roh-pt": round(float(punkt), 2), "font-weight": str(int(dicke or 400))}
		if isinstance(farbe, int) and farbe >= 0:   # negativ = automatische Farbe: die Maschine bestimmt sie am Bild
			f["color"] = "rgb(%d, %d, %d)" % (farbe & 255, farbe >> 8 & 255, farbe >> 16 & 255)
		if kursiv:
			f["font-style"] = "italic"
		return f

	def _groesse(self, f, text, breite) -> str:
		"""Schriftgröße in Punkt, wie sie am Bild steht."""
		pt = f["roh-pt"]
		if len(text) >= 4:
			natur = naturBreite(*webschrift.schriftart(f["font-family"], int(f["font-weight"])), "font-style" in f, text)
			if natur > 0:
				self._massstaebe = (self._massstaebe + [breite * 100.0 / natur / (pt * self.dpi / 72.0)])[-41:]
		if self._massstaebe:
			m = sorted(self._massstaebe)[len(self._massstaebe) // 2]
			if not 0.95 < m < 1.05:
				pt *= m
		return "%.2fpt" % pt

	def _stueck(self, bereich) -> None:
		text = bereich.GetText(2000) or ""
		self.aufrufe += 1
		kern = text.strip()
		if not kern or webschrift.OBJEKT in kern:
			return
		vorn, hinten = len(text) - len(text.lstrip()), len(text) - len(text.rstrip())
		if vorn or hinten:
			bereich = bereich.Clone()
			if vorn:
				bereich.MoveEndpointByUnit(_ANFANG, _ZEICHEN, vorn)
			if hinten:
				bereich.MoveEndpointByUnit(_ENDE, _ZEICHEN, -hinten)
			if bereich.GetText(2000) != kern:   # \r\n zählt je nach Programm als ein Zeichen: nachsehen
				kern2 = (bereich.GetText(2000) or "").strip()
				if not kern2:
					return
				kern = kern2
		f = self.format(bereich)
		lage = self._lage(bereich)
		self.aufrufe += 1
		if not f or lage is None or not webschrift._trifft(lage, self.ausschnitt):
			return
		self.flaechen.append(lage)
		if len(kern) >= 2:   # Excel nennt die ganze Zelle statt der Schrift: am Bild eingrenzen, wenn die Breite nicht zum Text passt
			natur = naturBreite(*webschrift.schriftart(f["font-family"], int(f["font-weight"])), "font-style" in f, kern) * f["roh-pt"] * self.dpi / 7200.0
			b, h = lage[2] - lage[0], lage[3] - lage[1]
			if self._zelle and 0 < b < 0.95 * natur:   # Excel rechnet die Breite für 96 dpi, die linke Kante stimmt
				b = round(natur * 1.05) + 12
			if self._zelle and natur > 0 and not 0.95 < b / natur < 1.05 and b * h < 200000:
				daten = webschrift.bildschirm(lage[0], lage[1], b, h)
				spalten = tinte(daten, b, h) if daten else None
				if spalten:
					lage = (lage[0] + max(0, spalten[0] - 1), lage[1], lage[0] + min(b, spalten[1] + 1), lage[3])
		if (lage, kern) in self.schonDa:
			return
		anker = _Stueck(self, bereich, len(kern))
		self.merke((lage, kern, dict(f, **{"font-size": self._groesse(f, kern, lage[2] - lage[0])})), (anker, 0, self._lage(bereich), (lage, kern)))

	def _zeile(self, zeile) -> None:
		if self.format(zeile):   # die ganze Zeile hat ein Format
			self._stueck(zeile)
			return
		# gemischt: an Formatgrenzen teilen
		stelle = zeile.Clone()
		stelle.MoveEndpointByRange(_ENDE, stelle, _ANFANG)
		for _i in range(40):
			teil = stelle.Clone()
			teil.ExpandToEnclosingUnit(_FORMAT)
			if teil.CompareEndpoints(_ANFANG, stelle, _ANFANG) != 0:
				teil.MoveEndpointByRange(_ANFANG, stelle, _ANFANG)
			if teil.CompareEndpoints(_ENDE, zeile, _ENDE) > 0:
				teil.MoveEndpointByRange(_ENDE, zeile, _ENDE)
			self.aufrufe += 6
			if teil.CompareEndpoints(_ENDE, stelle, _ANFANG) <= 0:
				return
			self._stueck(teil)
			stelle.MoveEndpointByRange(_ANFANG, teil, _ENDE)
			stelle.MoveEndpointByRange(_ENDE, teil, _ENDE)
			if stelle.CompareEndpoints(_ANFANG, zeile, _ENDE) >= 0:
				return

	def _textmuster(self, ding):
		"""Textmuster des Elements oder des nächsten Vorfahren, der eines hat."""
		gang = self._client.RawViewWalker
		for _i in range(6):
			self.aufrufe += 1
			try:
				m = ding.GetCurrentPattern(10014)   # UIA_TextPatternId
				if m:
					return ding, m.QueryInterface(self._u.IUIAutomationTextPattern)
			except Exception:
				pass
			ding = gang.GetParentElement(ding)
			if not ding:
				break
		return None, None

	def _frage(self, x, y):
		self.aufrufe += 2
		ding = self._client.ElementFromPoint(ctypes.wintypes.POINT(x, y))
		if not ding:
			return
		nr = tuple(ding.GetRuntimeId() or ())
		if nr in self.objekte:
			return
		besitzer, muster = self._textmuster(ding)
		if muster is None:
			self.objekte.add(nr)
			r = ding.CurrentBoundingRectangle
			if (r.right - r.left) * (r.bottom - r.top) < 40000:   # Symbol, Schaltfläche ohne Textmuster: nicht weiter befragen
				self.flaechen.append((r.left, r.top, r.right, r.bottom))
			return
		vorher = len(self.zeilen)
		self.aufrufe += 3
		self._zelle = besitzer.CurrentControlType == 50029   # UIA_DataItemControlTypeId
		start = muster.RangeFromPoint(ctypes.wintypes.POINT(x, y))
		start.ExpandToEnclosingUnit(_ZEILE)
		for richtung in (1, -1):
			zeile = start.Clone()
			if richtung < 0 and zeile.Move(_ZEILE, -1) == 0:
				break
			for _i in range(ZEILEN_MAX):
				lage = self._lage(zeile)
				self.aufrufe += 2
				if lage is not None:
					m = ((lage[0] + lage[2]) // 2, (lage[1] + lage[3]) // 2)
					if any(f[0] <= m[0] < f[2] and f[1] <= m[1] < f[3] for f in self.flaechen):
						break
					if richtung > 0 and lage[1] >= self.ausschnitt[3] or richtung < 0 and lage[3] <= self.ausschnitt[1]:
						break
					if webschrift._trifft(lage, self.ausschnitt):
						self._zeile(zeile)
				yield None
				if zeile.Move(_ZEILE, richtung) == 0:
					break
		if len(self.zeilen) == vorher:
			self._leer = getattr(self, "_leer", {})
			self._leer[nr] = self._leer.get(nr, 0) + 1
			if self._leer[nr] >= 3:
				self.objekte.add(nr)


def _selbstpruefung() -> None:
	b, h = 40, 20
	bild = bytearray(b"\xff\xff\xff\0" * (b * h))
	for y in range(6, 14):
		for x in (5, 9, 21):
			bild[(y * b + x) * 4] = 0
	for y in range(h):   # Gitterlinie am rechten Rand zählt nicht
		bild[(y * b + b - 1) * 4] = 0
	assert tinte(bytes(bild), b, h) == (5, 22) and tinte(b"\xff\xff\xff\0" * (b * h), b, h) is None
	print("uiaschrift: alle Prüfungen bestanden")
