# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schrift aus Programmen lesen, die UI Automation sprechen (24.12.2026): Text, Schriftart, Größe, Farbe und Lage der Zeilen in der Ansicht.
# Gleiches Vorgehen wie webschrift.Leser (Browser, IAccessible2); hier fragt _frage das Textmuster der Windows-Schnittstelle. Die Maschine prüft jede Zeile am
# Bild: falsche Angaben eines Programms geben kein falsches Bild, dort bleibt das vergrößerte Pixelbild.
import collections
import ctypes
import ctypes.wintypes
import os

from . import webschrift

_FAMILIE, _GROESSE, _GEWICHT, _FARBE, _KURSIV = 40005, 40006, 40007, 40008, 40014   # UIA_FontName/FontSize/FontWeight/ForegroundColor/IsItalic-AttributeId
_GRUND, _GROSS, _TIEF, _HOCH = 40001, 40003, 40016, 40017   # BackgroundColor/CapStyle/IsSubscript/IsSuperscript-AttributeId
_FRAGEN = (_FAMILIE, _GROESSE, _GEWICHT, _FARBE, _KURSIV, _GRUND, _GROSS, _TIEF, _HOCH)
_ZEICHEN, _FORMAT, _WORT, _ZEILE = 0, 1, 2, 3   # TextUnit
_ANFANG, _ENDE = 0, 1   # TextPatternRangeEndpoint
ZEILEN_MAX = 120   # je Richtung


_office = set()   # Schriftarten, nach denen im Ordner von Office schon gesucht wurde


def officeSchrift(art: str) -> None:
	"""Office lädt seine Hausschriften (Aptos) nur für sich selbst; für das Messen der Breite macht NVDA sie sich ebenso bekannt (nur im eigenen Prozess)."""
	if art in _office:
		return
	_office.add(art)
	ordner = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Microsoft", "FontCache", "4", "CloudFonts")
	if not art or art[0] == "." or any(z in art for z in '\\/:*?"<>|') or not os.path.isdir(os.path.join(ordner, art)):
		return
	g = ctypes.WinDLL("gdi32")
	for name in os.listdir(os.path.join(ordner, art)):
		if name.lower().endswith(".ttf"):
			g.AddFontResourceExW(ctypes.c_wchar_p(os.path.join(ordner, art, name)), 0x10, None)   # FR_PRIVATE


def naturBreite(art: str, dicke: int, kursiv: bool, text: str) -> float:
	"""Breite des Texts bei 100 Pixel Schriftgröße (GDI)."""
	officeSchrift(art)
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
	# Grund: die häufigste Farbe der linken Hälfte. Ein einzelnes Pixel (rechts in der Mitte) traf bei Zahlen die Schrift der Nachbarzelle (25.12.2026).
	zaehler = collections.Counter(daten[(y * b + x) * 4:(y * b + x) * 4 + 3] for y in range(3, h - 3) for x in range(2, b // 2))
	grund = zaehler.most_common(1)[0][0]
	voll = []
	for x in range(2, b - 2):
		n = sum(max(abs(daten[(y * b + x) * 4 + k] - grund[k]) for k in range(3)) > 24 for y in range(3, h - 3))
		if n == h - 6 and x > b // 2:   # durchgehend von oben bis unten: Gitterlinie, dahinter beginnt die nächste Zelle
			break
		if n:
			voll.append(x)
	return (voll[0], voll[-1] + 1) if voll else None


def tinteLinks(daten, b: int, h: int, luecke: int) -> int:
	"""Wie viele Spalten links vom rechten Rand gehört noch Schrift dazu? Bis zur Gitterlinie oder einer Lücke. Excel nennt bei rechtsbündigen Zahlen auch die linke Kante falsch (25.12.2026)."""
	if b < 2 or h < 8:
		return 0
	grund = daten[(3 * b + b - 1) * 4:(3 * b + b - 1) * 4 + 3]   # oben rechts, über der Schrift
	weit = 0
	for i in range(1, b + 1):
		n = sum(max(abs(daten[(y * b + b - i) * 4 + k] - grund[k]) for k in range(3)) > 24 for y in range(3, h - 3))
		if n >= h - 7 or i - weit > luecke:
			break
		if n:
			weit = i
	return weit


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


def zellenBleiben(zellen, mitten) -> list:
	"""Gelesene Zellen, in denen noch eine unveränderte Zeile steht; die anderen werden neu befragt (Text geändert, gescrollt)."""
	return [z for z in zellen if any(z[0] <= x < z[2] and z[1] <= y < z[3] for x, y in mitten)]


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
		self.zellen = []   # Rechtecke fertig gelesener Tabellenzellen
		self._zelle = False   # Tabellenzelle (Excel): das Rechteck passt nicht zur Schrift
		self._grund(ausschnitt)

	def nachfuehren(self) -> None:
		vorher = {z[0] for z in self.zeilen}
		super().nachfuehren()
		mitten = [((r[0] + r[2]) // 2, (r[1] + r[3]) // 2) for r, _t, _f in self.zeilen if r in vorher]
		self.zellen = zellenBleiben(self.zellen, mitten)
		self.flaechen += self.zellen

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

	def _werte(self, bereich) -> list:
		"""Alle Angaben auf einmal (eine Frage statt neun), wo Windows das kann."""
		self.aufrufe += 1
		try:
			return list(bereich.QueryInterface(self._u.IUIAutomationTextRange3).GetAttributeValues((ctypes.c_int * len(_FRAGEN))(*_FRAGEN), len(_FRAGEN)))
		except Exception:
			self.aufrufe += len(_FRAGEN)
			return [bereich.GetAttributeValue(nr) for nr in _FRAGEN]

	def format(self, bereich) -> dict:
		"""Format in den Namen des Browsers; leer, wenn gemischt oder unbekannt. Gemischt zählt JEDE Angabe: Word meldet Schriftart und Größe einer Zeile auch dann,
		wenn darin ein Wort fett, rot oder markiert ist - die ganze Zeile wurde dann in einer Farbe und ohne Fettschrift gezeichnet (25.12.2026)."""
		werte = self._werte(bereich)
		if any(not isinstance(v, (int, float, str, tuple, list)) and v is not None and v == self._gemischt for v in werte):
			return {}
		art, punkt, dicke, farbe, kursiv, _grund, gross, tief, hoch = (v if isinstance(v, (int, float, str)) else None for v in werte)
		if not art or not punkt or gross or tief or hoch:   # Kapitälchen, Hoch- und Tiefgestelltes: Größe und Lage stehen nicht in den Angaben
			return {}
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
					links, rechts = lage[0] + max(0, spalten[0] - 1), lage[0] + min(b, spalten[1] + 1)
					if rechts - links < natur:   # vielleicht fehlt der Anfang: nach links weitersuchen
						mehr = max(0, round(natur - (rechts - links))) + 8
						daten = webschrift.bildschirm(links + 1 - mehr, lage[1], mehr, h)
						dazu = tinteLinks(daten, mehr, h, max(4, h // 5)) if daten else 0
						if dazu and rechts - links + dazu <= natur + 2:   # Schrift ist nie breiter als ihr Vorschub; sonst war es ein Rest der Gitterlinie
							links -= dazu
					lage = (links, lage[1], rechts, lage[3])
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

	def _leiste(self, ding):
		"""Menüband oder Statusleiste von Office: die ganze Fläche auf einmal auslassen. Sonst gingen alle Fragen für Symbole drauf, und die Zellen darunter kamen nie dran (25.12.2026)."""
		gang = self._client.RawViewWalker
		for _i in range(14):
			self.aufrufe += 1
			if ding.CurrentClassName == "NetUIHWNDElement":
				r = ding.CurrentBoundingRectangle
				return (r.left, r.top, r.right, r.bottom)
			ding = gang.GetParentElement(ding)
			if not ding:
				break
		return None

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
			leiste = self._leiste(ding)
			if leiste:
				self.flaechen.append(leiste)
				return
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
		if self._zelle:   # die ganze Zelle ist gelesen: Excel nennt den Text schmaler, als er ist - der Rest der Zelle wurde sonst immer wieder befragt, bis das Fragenlimit erreicht war
			r = besitzer.CurrentBoundingRectangle
			self.zellen = [z for z in self.zellen if z != (r.left, r.top, r.right, r.bottom)][-600:] + [(r.left, r.top, r.right, r.bottom)]
			self.flaechen.append(self.zellen[-1])
		if len(self.zeilen) == vorher:
			self._leer = getattr(self, "_leer", {})
			self._leer[nr] = self._leer.get(nr, 0) + 1
			if self._leer[nr] >= 3:
				self.objekte.add(nr)


def _selbstpruefung() -> None:
	assert zellenBleiben([(0, 0, 10, 10), (10, 0, 20, 10)], [(12, 5)]) == [(10, 0, 20, 10)]
	assert zellenBleiben([(0, 0, 10, 10)], []) == []
	b, h = 40, 20
	bild = bytearray(b"\xff\xff\xff\0" * (b * h))
	for y in range(6, 14):
		for x in (5, 9, 21):
			bild[(y * b + x) * 4] = 0
	for y in range(h):   # Gitterlinie am rechten Rand zählt nicht
		bild[(y * b + b - 1) * 4] = 0
	assert tinte(bytes(bild), b, h) == (5, 22) and tinte(b"\xff\xff\xff\0" * (b * h), b, h) is None
	assert tinteLinks(b"\xff\xff\xff\0" * (b * h), b, h, 9) == 0
	nachbar = bytearray(bild)   # Schrift der Nachbarzelle rechts in der Mitte und Schrift links in der Mitte: der Grund bleibt weiß
	nachbar[(h // 2 * b + 3) * 4] = nachbar[(h // 2 * b + b - 4) * 4] = 0
	assert tinte(bytes(nachbar), b, h) == (3, 37)
	zahl = bytearray(b"\xff\xff\xff\0" * (b * h))
	for y in range(h):
		zahl[(y * b + 10) * 4] = 0   # Gitterlinie, davor die Nachbarzelle
		if 5 < y < 14:
			for x in (4, 18, 25, 33):
				zahl[(y * b + x) * 4] = 0
	assert tinteLinks(bytes(zahl), b, h, 9) == 22 and tinteLinks(bytes(zahl), b, h, 6) == 0, "bis zur Gitterlinie; große Lücke beendet"
	print("uiaschrift: alle Prüfungen bestanden")
