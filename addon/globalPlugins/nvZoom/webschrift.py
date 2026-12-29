# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schrift im Browser lesen (24.12.2026): Text, Schriftart, Größe, Farbe und Lage der Zeilen, die in der Ansicht stehen - direkt über die
# Schnittstelle des Browsers (IAccessible2, wie NVDA selbst), ohne NVDAs Lesepuffer. Der kennt keinen Einstieg über einen Bildschirmpunkt; deshalb kam
# aus Edge bisher kein einziger Lauf an, wenn die Schreibmarke außerhalb der Ansicht stand.
# Vorgehen: am Bild sehen, wo etwas steht, dort den Browser fragen; trifft ein Punkt Text, alle seine Zeilen in der Ansicht lesen (samt Verweisen darin). Schon Gelesenes auslassen.
# Selbstprüfung der reinen Teile: python -I webschrift.py
import ctypes
import ctypes.wintypes
import re
import time

ZELLE_B, ZELLE_H = 48, 10   # Raster (Desktop-Pixel), in dem nach Inhalt gesucht wird: flacher als eine Zeile
VERGEBLICH_S = 10.0   # (danach das 3-, 9-, 27-fache) so lange gilt eine Stelle ohne Text als erledigt, wenn sich ihr Bild nicht ändert
KINDER_MAX = 60   # so viele Kinder eines Absatzes höchstens (Verweise, fette Wörter)
BEWAEHRT_S = 0.5
_LEISTE = frozenset((41, 42, 43, 57, 12))   # Beschriftung, Eingabefeld, Knopf, geteilter Knopf, Menüeintrag (ROLE_SYSTEM_...)
FRAGEN_MAX = 80   # so viele Tastpunkte höchstens je Auftrag (Fotos, Landkarten): jede Frage kostet den Browser rund eine Millisekunde
OBJEKT = "\ufffc"   # Platzhalter für ein eingebettetes Objekt (Verweis, Bild)


def farbe(text: str) -> int | None:
	"""rgb(16, 20, 24) -> 0xRRGGBB"""
	m = re.match(r"rgba?\((\d+),\s*(\d+),\s*(\d+)", text or "")
	return (int(m[1]) << 16 | int(m[2]) << 8 | int(m[3])) if m else None


def punktgroesse(text: str) -> float | None:
	m = re.match(r"([\d.]+)\s*pt", text or "")
	return float(m[1]) if m else None


def gewicht(text: str) -> int:
	"""font-weight des Browsers: Zahl, "bold" oder leer (normal)"""
	return int(text) if (text or "").isdigit() else 700 if text == "bold" else 400


_SCHNITTE = {"Thin": 100, "ExtraLight": 200, "Light": 300, "Semilight": 350, "SemiLight": 350, "Medium": 500, "Semibold": 600, "SemiBold": 600, "Black": 900}


def schriftart(name: str, dicke: int) -> tuple[str, int]:
	"""Der Browser nennt den Schnitt im Namen ("Segoe UI Light"), DirectWrite kennt Familie und Dicke getrennt. Sehr dünne Schnitte werden eine Stufe
	kräftiger genommen (350): dünne Striche sind für Sehbehinderte schwer zu sehen; passt die Breite nicht, bleibt ohnehin das Pixelbild."""
	stamm, _leer, schnitt = name.rpartition(" ")
	if stamm and schnitt in _SCHNITTE:
		name, dicke = stamm, _SCHNITTE[schnitt] if dicke == 400 else dicke
	return name, max(350, dicke)


def nurLinien(daten, a: int, b: int, bz: int, hz: int) -> bool:
	"""Nur gerade Linien (Rahmen von Bildern und Kästen)? Senkrecht: alle Bildzeilen gleich; waagrecht: jede Bildzeile einfarbig. Dort steht kein Text, und Rahmen
	waren der größte Teil der vergeblichen Fragen (28.12.2026). a = Stelle der linken oberen Ecke in daten."""
	zeilen = [bytes(daten[a + i * b * 4:a + i * b * 4 + bz * 4]) for i in range(hz)]
	return hz > 2 and (all(z == zeilen[0] for z in zeilen) or all(z == z[:4] * bz for z in zeilen))


def volleZellen(daten, b: int, h: int, x0: int = 0, y0: int = 0) -> list[tuple[int, int]]:
	"""Mitten der Rasterzellen, in denen etwas steht (nicht alle Pixel gleich). daten: BGRX, b x h, oberste Zeile zuerst. Leere Fläche zu befragen wäre teuer."""
	aus = []
	for y in range(0, h, ZELLE_H):
		hz = min(ZELLE_H, h - y)
		for x in range(0, b, ZELLE_B):
			bz = min(ZELLE_B, b - x)
			a = (y * b + x) * 4
			voll = bytes(daten[a:a + 4]) * bz
			if any(daten[a + i * b * 4:a + i * b * 4 + bz * 4] != voll for i in range(0, hz, 2)) and not nurLinien(daten, a, b, bz, hz):
				aus.append((x0 + x + bz // 2, y0 + y + hz // 2))
	return aus


def zellenBild(daten, b: int, h: int, x: int, y: int) -> int:
	"""Kennzahl für das Aussehen der Rasterzelle um (x, y): gleich, solange sich dort kein Pixel ändert."""
	x, y = x - x % ZELLE_B, y - y % ZELLE_H
	bz = min(ZELLE_B, b - x) * 4
	return hash(b"".join(daten[(z * b + x) * 4:(z * b + x) * 4 + bz] for z in range(y, min(y + ZELLE_H, h))))


def vonDerMitte(stellen, mx: int, my: int) -> list:
	"""Stellen nahe der Mitte zuerst (Zeile vor Spalte): dort schaut man hin (29.12.2026)."""
	return sorted(stellen, key=lambda p: 2 * abs(p[1] - my) + abs(p[0] - mx))


def restInhalt(daten, b: int, h: int, l: int, o: int, x: int, y: int, flaechen) -> bool:
	"""Steht in der Rasterzelle um (x, y) noch etwas AUSSERHALB der schon gelesenen Rechtecke? Meist ragt nur der Rand einer bekannten Zeile herein: dort zu fragen
	bringt nichts und kostet den Browser jedes Mal (28.12.2026: 96 von 100 Fragen waren vergeblich). daten: BGRX ab (l, o), b x h."""
	x0, y0 = x - l - (x - l) % ZELLE_B, y - o - (y - o) % ZELLE_H
	x1, y1 = min(x0 + ZELLE_B, b), min(y0 + ZELLE_H, h)
	nah = [(f[0] - l, f[1] - o, f[2] - l, f[3] - o) for f in flaechen if f[0] - l < x1 and f[2] - l > x0 and f[1] - o < y1 and f[3] - o > y0]
	if not nah:
		return True
	grund = None
	for z in range(y0, y1):
		stellen = [(x0, x1)]
		for f in nah:
			if f[1] <= z < f[3]:
				stellen = [t for a, e in stellen for t in ((a, min(e, f[0] - 2)), (max(a, f[2] + 2), e)) if t[0] < t[1]]
		for a, e in stellen:
			i = (z * b + a) * 4
			grund = grund or bytes(daten[i:i + 4])
			if daten[i:i + (e - a) * 4] != grund * (e - a):
				return True
	return False


def zeilenBild(daten, breite: int, l: int, o: int, r: int, u: int) -> int:
	"""Kennzahl für das Aussehen eines Rechtecks im Bild (BGRX, breite Punkte je Zeile)."""
	return hash(b"".join(daten[(y * breite + l) * 4:(y * breite + r) * 4] for y in range(o, u)))


def bildschirm(l: int, o: int, b: int, h: int):
	"""Bildpunkte des Bildschirms (BGRX); die Lupe selbst ist von Aufnahmen ausgenommen. None, wenn es nicht geht."""
	import ctypes
	from ctypes import wintypes as wt
	u, g = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")   # eigene Kopien: NVDAs Typangaben bleiben unberührt
	for f in (u.GetDC, g.CreateCompatibleDC, g.CreateDIBSection, g.SelectObject):
		f.restype = ctypes.c_void_p
	kopf = (ctypes.c_uint32 * 11)(40, b, (-h) & 0xFFFFFFFF, 1 | 32 << 16)
	punkte = ctypes.c_void_p()
	dc = ctypes.c_void_p(u.GetDC(None))
	mdc = ctypes.c_void_p(g.CreateCompatibleDC(dc))
	bmp = ctypes.c_void_p(g.CreateDIBSection(mdc, kopf, 0, ctypes.byref(punkte), None, 0))
	try:
		if not bmp.value:
			return None
		alt = ctypes.c_void_p(g.SelectObject(mdc, bmp))
		ok = g.BitBlt(mdc, 0, 0, b, h, dc, l, o, wt.DWORD(0x00CC0020))
		daten = ctypes.string_at(punkte, b * h * 4) if ok else None
		g.SelectObject(mdc, alt)
		return daten
	finally:
		if bmp.value:
			g.DeleteObject(bmp)
		g.DeleteDC(mdc)
		u.ReleaseDC(None, dc)


def fensterAn(x: int, y: int) -> int:
	"""Programmfenster (ganz außen) an diesem Bildschirmpunkt."""
	u = ctypes.WinDLL("user32")
	u.WindowFromPoint.argtypes, u.WindowFromPoint.restype = [ctypes.wintypes.POINT], ctypes.c_void_p
	u.GetAncestor.restype = ctypes.c_void_p
	return u.GetAncestor(ctypes.c_void_p(u.WindowFromPoint(ctypes.wintypes.POINT(x, y))), 2) or 0


def seitenFenster(fenster: int):
	"""Edge und Chrome: Rechteck der sichtbaren Webseite im Programmfenster (None: anderes Programm)."""
	u = ctypes.windll.user32
	kind = 0
	for _i in range(60):   # je Reiter eines, nur das des offenen Reiters ist sichtbar
		kind = u.FindWindowExW(ctypes.c_void_p(fenster), ctypes.c_void_p(kind), "Chrome_RenderWidgetHostHWND", None)
		if not kind:
			return None
		if u.IsWindowVisible(ctypes.c_void_p(kind)):
			r = ctypes.wintypes.RECT()
			return r if u.GetWindowRect(ctypes.c_void_p(kind), ctypes.byref(r)) else None
	return None


def fensterRechteck(fenster: int):
	"""(l, o, r, u) des Fensters in Bildschirmpunkten, ohne den unsichtbaren Rand (ein maximiertes Fenster ragt damit in die Taskleiste); None, wenn es das nicht gibt."""
	r = ctypes.wintypes.RECT()
	h = ctypes.c_void_p(fenster)
	if not fenster or not ctypes.WinDLL("user32").GetWindowRect(h, ctypes.byref(r)):
		return None
	s = ctypes.wintypes.RECT()
	if ctypes.WinDLL("dwmapi").DwmGetWindowAttribute(h, 9, ctypes.byref(s), ctypes.sizeof(s)) == 0 and s.right > s.left and s.bottom > s.top:   # DWMWA_EXTENDED_FRAME_BOUNDS
		return (max(r.left, s.left), max(r.top, s.top), min(r.right, s.right), min(r.bottom, s.bottom))
	return (r.left, r.top, r.right, r.bottom)


def stuecke(text: str, start: int, grenzen) -> list[tuple[int, int]]:
	"""Zerlegt eine Zeile (Zeichen ab Stelle start) an Formatgrenzen und Objekt-Platzhaltern; Leerraum am Rand fällt weg. Liefert (von, bis) als Stellen im Objekt."""
	aus = []
	for a, b in grenzen:
		a, b = max(a, start), min(b, start + len(text))
		while a < b:
			i = text.find(OBJEKT, a - start, b - start)
			e = b if i < 0 else start + i
			x, y = a, e
			while x < y and text[x - start].isspace():
				x += 1
			while y > x and text[y - 1 - start].isspace():
				y -= 1
			if y > x:
				aus.append((x, y))
			a = e + 1 if i >= 0 else b
	return aus


def weiterAusschnitt(ausschnitt):
	"""Beim Scrollen kommen Zeilen von oben und unten herein: dort drei Viertel der Ansicht mitlesen (seitlich ein Zehntel)."""
	l, o, r, u = ausschnitt
	dx, dy = (r - l) // 10, (u - o) * 3 // 4
	return (l - dx, o - dy, r + dx, u + dy)


def _trifft(r, ausschnitt) -> bool:
	return r[0] < ausschnitt[2] and r[2] > ausschnitt[0] and r[1] < ausschnitt[3] and r[3] > ausschnitt[1]


class Leser:
	"""Liest eine Ansicht. gelesen: Zeilen als (rechteck, text, format-dict); zaehler für die Messung."""

	dpi = 96

	def __init__(self, ausschnitt) -> None:
		import IAccessibleHandler
		from comInterfaces import IAccessible2Lib as IA2
		self._h, self._ia2 = IAccessibleHandler, IA2
		self._grund(ausschnitt)

	def _grund(self, ausschnitt) -> None:
		self.ausschnitt = ausschnitt
		self.zeilen = []
		self.anker = []   # je Zeile: (Textobjekt, Stelle, Rechteck des ersten Zeichens) - zum schnellen Nachsehen nach dem Scrollen
		self.flaechen = []   # schon erledigte Rechtecke (Zeilen, Objekte ohne Text)
		self.gelesen = []   # schon abgesuchte Flächen (l, o, r, u)
		self.objekte = set()
		self.bild = None   # zuletzt aufgenommenes Bild der Fläche: (Daten, l, o, b, h)
		self.fenster = None   # Rechteck des Programmfensters: daneben (Taskleiste) nicht fragen, der Hauptfaden wirft solche Zeilen ohnehin weg
		self.mitKindern = set()   # Absätze, deren Kinder schon gelesen sind (je Lauf)
		self.bewaehrt = {}   # (Rechteck, Text) -> [Bild der Zeile, zuerst so bestätigt, vertraut]: unverändertes Bild, unveränderter Text (28.12.2026)
		self.vergeblich = {}   # Stelle -> (Aussehen, Zeit): dort kam auf die Frage nach Text nichts
		self.schonDa = set()   # Absatz und Textstück melden dieselbe Zeile: nur einmal
		self.ratlos = {}   # Beschriftungen, deren Schrift nicht zu erkennen war: nicht ständig neu versuchen
		self.fehlschlaege = 0
		self.fehlSeit = 0.0
		self.mitteZuerst = False   # jede Beschriftung ist eine eigene Frage (uiaschrift); im Browser liest eine Frage den ganzen Absatz
		self.fremd = 0
		self.seite = None   # Edge, Chrome: Rechteck der Webseite im Fenster
		self.geduld = 8
		self.kalt = 0   # so viele Fragen hat der Browser abgewiesen, weil er noch nicht bereit war (28.12.2026)
		self.leiste = []   # Reiter, Adresse, Knöpfe des Browsers: [(Zeile, Bild davon)]; getrennt von der Seite, denn beim Scrollen bleiben sie stehen
		self.aufrufe = 0

	def ergebnis(self) -> list:
		return self.zeilen + [z for z, _b in self.leiste]

	def _leistenText(self, ding, t, n) -> bool:
		"""Leisten von Edge und Chrome nennen Text und Lage, aber keine Schriftart: am Bild erkennen (28.12.2026)."""
		rolle = ding.accRole(0)
		self.aufrufe += 1
		if rolle not in _LEISTE:
			return False
		if n > 0:
			try:
				self.aufrufe += 1
				t.attributes(0)
				return False   # Inhalt einer Seite
			except Exception:
				pass
		from . import uiaschrift
		self.aufrufe += 2
		name = uiaschrift.beschriftung(t.TextAtOffset(0, self._ia2.IA2_TEXT_BOUNDARY_LINE)[2] if rolle == 42 and n > 0 else ding.accName(0))
		l, o, b, h = ding.accLocation(0)
		if not name or b <= 0 or h <= 0:
			return False
		if rolle != 41 and rolle != 42 and b * 2 < h * 3:   # fast quadratischer Knopf: nur ein Symbol
			self.flaechen.append((l, o, l + b, o + h))
			return True
		for zeile in uiaschrift.amBild(self, name, [name], ctypes.wintypes.RECT(l, o, l + b, o + h)):
			self.leiste = [x for x in self.leiste if x[0][0] != zeile[0]][-40:] + [(zeile, self._leistenBild(zeile[0]))]
		self.flaechen.append((l, o, l + b, o + h))
		return True

	@staticmethod
	def _leistenBild(r):
		return hash(bytes(bildschirm(r[0], r[1], r[2] - r[0], r[3] - r[1]) or b""))

	def _leisteNachsehen(self) -> None:
		"""Sieht ein Text der Leiste anders aus (anderer Reiter, getippte Adresse), wird er vergessen und neu gelesen."""
		bleibt = [x for x in self.leiste if self._leistenBild(x[0][0]) == x[1]]
		if len(bleibt) < len(self.leiste):
			self.gelesen = []
		self.leiste = bleibt
		self.flaechen += [z[0] for z, _b in bleibt]

	def _rechteck(self, t, i):
		self.aufrufe += 1
		l, o, b, h = t.characterExtents(i, self._ia2.IA2_COORDTYPE_SCREEN_RELATIVE)
		return (l, o, l + b, o + h) if b > 0 and h > 0 else None

	def text(self, t, ab: int = 0, tiefe: int = 0):
		"""Alle Zeilen des Textobjekts t, die in der Ansicht liegen: von der Stelle ab nach unten, dann nach oben."""
		n = t.nCharacters
		self.aufrufe += 1
		if n <= 0:
			return
		try:
			wer = t.QueryInterface(self._ia2.IAccessible2).uniqueID
		except Exception:
			wer = id(t)
		format_ = (0, 0, {})
		for richtung in (1, -1):
			stelle = min(max(0, ab), n - 1)
			erste = True
			while 0 <= stelle < n:
				self.aufrufe += 1
				a, e, s = t.TextAtOffset(stelle, self._ia2.IA2_TEXT_BOUNDARY_LINE)
				if e <= a or not s:
					break
				stelle = e if richtung > 0 else a - 1
				if richtung < 0 and erste:   # die erste Zeile kam schon beim Weg nach unten
					erste = False
					continue
				erste = False
				lage = self._rechteck(t, a)
				if lage is not None:
					m = ((lage[0] + lage[2]) // 2, (lage[1] + lage[3]) // 2)
					if any(f[0] <= m[0] < f[2] and f[1] <= m[1] < f[3] for f in self.flaechen):
						break   # Absatz und sein Textstück melden denselben Text: schon gelesen
					if richtung > 0 and lage[1] >= self.ausschnitt[3] or richtung < 0 and lage[3] <= self.ausschnitt[1]:
						break
					if lage[3] <= self.ausschnitt[1] or lage[1] >= self.ausschnitt[3]:
						yield None
						continue
				i = a
				grenzen = []
				while i < e:
					if not format_[0] <= i < format_[1]:
						self.aufrufe += 1
						fa, fe, roh = t.attributes(i)
						format_ = (fa, max(fe, i + 1), self._h.splitIA2Attribs(roh or ""))
					grenzen.append((i, min(e, format_[1]), format_[2]))
					i = format_[1]
				um = 1 if lage is not None and s[0].isspace() and len(s) > 1 and self._verschoben(t, a, s, lage) else 0
				for (x, y, f) in grenzen:
					for p, q in stuecke(s, a, [(x, y)]):
						r1 = self._rechteck(t, p - um)
						r2 = self._rechteck(t, q - 1 - um) if q - 1 > p else r1
						if r1 and r2 and r2[2] > r1[0]:
							r = (r1[0], min(r1[1], r2[1]), r2[2], max(r1[3], r2[3]))
							self.flaechen.append(r)
							# Auch Stücke links und rechts neben der Ansicht: sie gelten sonst als erledigt und fehlen, wenn die Lupe später dorthin wandert (Verweis, fettes Wort; 28.12.2026)
							if s[p - a:q - a].strip() and (r, s[p - a:q - a]) not in self.schonDa:
								self.merke((r, s[p - a:q - a], f), (t, p, self._rechteck(t, p) if um else r1, (wer, p)))
				if OBJEKT in s and tiefe < 6:
					yield from self._eingebettet(t, a, s, tiefe)
				yield None

	def _verschoben(self, t, a, s, lage) -> bool:
		"""Edge und Chrome: Beginnt eine umbrochene Zeile mit einem Leerzeichen, das man nicht sieht, melden sie die Lage jedes Zeichens um eins verschoben (das
		Leerzeichen bekommt den Platz des ersten Buchstabens, das letzte Zeichen keinen). Solche Zeilen fehlten oder lagen falsch (28.12.2026)."""
		ende = len(s.rstrip()) - 1
		if ende < 1 or s[ende] == OBJEKT or s[1] == OBJEKT:
			return False
		if self._rechteck(t, a + ende) is None:
			return True
		if ende == len(s) - 1 or self._rechteck(t, a + len(s) - 1) is not None:
			return False
		# Nur dem Leerraum am Ende fehlt der Platz: das ist auch bei einer gewöhnlichen umbrochenen Zeile so. Dann entscheidet das Bild: unter einem Leerzeichen steht nichts
		# (ein Rand vom Buchstaben davor zählt nicht), und links vom Zeilenanfang auch nicht (sonst folgt es auf ein fettes Wort oder einen Verweis).
		l, o, r, u = lage
		return self._tinte((l + 2, o, r, u)) and not self._tinte((max(0, l - (u - o) // 2), o, l - 1, u))

	def _tinte(self, r) -> bool:
		"""Ist das Rechteck im zuletzt aufgenommenen Bild nicht einfarbig?"""
		if not self.bild:
			return False
		daten, l, o, b, h = self.bild
		x0, y0, x1, y1 = r[0] - l, r[1] - o, r[2] - l, r[3] - o
		if x1 <= x0 or y1 <= y0:
			return False
		if x0 < 0 or y0 < 0 or x1 > b or y1 > h:
			daten, x0, y0, x1, y1, b = bildschirm(r[0], r[1], r[2] - r[0], r[3] - r[1]), 0, 0, r[2] - r[0], r[3] - r[1], r[2] - r[0]
			if not daten:
				return False
		punkt = bytes(daten[(y0 * b + x0) * 4:(y0 * b + x0) * 4 + 4])
		return any(bytes(daten[(y * b + x0) * 4:(y * b + x1) * 4]) != punkt * (x1 - x0) for y in range(y0, y1))

	def _eingebettet(self, t, a, s, tiefe):
		"""Verweise, fette Wörter und andere Objekte im Text lesen, die als Platzhalter in der Zeile stehen."""
		for kind in self._kinder(t, a, s):
			try:
				self.aufrufe += 1
				if kind.uniqueID in self.objekte:
					continue
				self.objekte.add(kind.uniqueID)
				kt = kind.QueryInterface(self._ia2.IAccessibleText)
			except Exception:
				continue
			yield from self.text(kt, 0, tiefe + 1)

	def _kinder(self, t, a, s):
		"""Die Objekte zu den Platzhaltern der Zeile. IAccessibleHypertext ist in diesem Faden meist nicht angemeldet ("Klasse nicht registriert"); Verweise fehlten dann, wenn kein
		Tastpunkt sie traf (28.12.2026). Ersatz: die Kinder des Absatzes, einmal für alle seine Zeilen."""
		try:
			hyper = t.QueryInterface(self._ia2.IAccessibleHypertext)
			for i, z in enumerate(s):
				if z == OBJEKT:
					self.aufrufe += 2
					yield hyper.hyperlink(hyper.hyperlinkIndex(a + i)).QueryInterface(self._ia2.IAccessible2)
			return
		except Exception:
			pass
		try:
			vater = t.QueryInterface(self._ia2.IAccessible2)
			if vater.uniqueID in self.mitKindern:
				return
			self.mitKindern.add(vater.uniqueID)
			self.aufrufe += 2
			n = min(vater.accChildCount, KINDER_MAX)
		except Exception:
			return
		for i in range(1, n + 1):
			try:
				self.aufrufe += 2
				kind = self._h.normalizeIAccessible(vater.accChild(i))
				if kind.accRole(0) in (41, 42):   # nackter Text: steht schon in der Zeile
					continue
			except Exception:
				continue
			yield kind

	def merke(self, zeile, anker) -> None:
		"""Neue Zeile aufnehmen. Dieselbe Stelle im selben Textobjekt gibt es nur einmal: nach dem Scrollen (der Browser meldet alte und neue Lagen durcheinander) ersetzt
		der neue Fund den alten - sonst lag dieselbe Zeile bis zu sechsmal übereinander (24.12.2026)."""
		for i, a in enumerate(self.anker):
			if a[3] == anker[3]:
				self.schonDa.discard((self.zeilen[i][0], self.zeilen[i][1]))
				self.zeilen[i], self.anker[i] = zeile, anker
				break
		else:
			self.zeilen.append(zeile)
			self.anker.append(anker)
		self.schonDa.add((zeile[0], zeile[1]))

	def wieZuvor(self) -> bool:
		"""Liegen bis zu drei bekannte Zeilen noch genau dort, wo sie waren?"""
		n = len(self.anker)
		try:
			return all(self._rechteck(t, p) == alt for t, p, alt, _wer in (self.anker[i] for i in {0, n // 2, n - 1}))
		except Exception:
			return False

	def mitrollen(self) -> bool:
		"""Gescrollt: sind drei bekannte Zeilen gleich weit gewandert, gilt das für alle (9 Fragen statt 3 je Zeile). Die Maschine prüft jede Zeile am Bild;
		was nicht mitgewandert ist (feste Kopfzeile), verwirft sie, bis in Ruhe ganz nachgeprüft wird."""
		n = len(self.anker)
		if n < 4:
			return False
		wege = set()
		try:
			for i in {0, n // 2, n - 1}:
				t, p, alt, _wer = self.anker[i]
				neu = self._rechteck(t, p)
				if neu[2] - neu[0] != alt[2] - alt[0] or neu[3] - neu[1] != alt[3] - alt[1]:
					return False
				wege.add((neu[0] - alt[0], neu[1] - alt[1]))
		except Exception:
			return False
		if len(wege) != 1 or wege == {(0, 0)}:
			return False
		dx, dy = wege.pop()
		neu = lambda r: (r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy)
		self.zeilen = [(neu(r), text, f) for r, text, f in self.zeilen]
		self.anker = [(t, p, neu(r), wer) for t, p, r, wer in self.anker]
		self.gelesen = [neu(g) for g in self.gelesen]
		self.flaechen = [neu(f) for f in self.flaechen]
		self.schonDa = {(z[0], z[1]) for z in self.zeilen}
		self._leisteNachsehen()
		return True

	def nachfuehren(self, gerollt: bool = True) -> None:
		"""Der Bildschirm hat sich geändert (gescrollt, Text geändert): die bekannten Zeilen nachprüfen statt neu suchen - Text, Format und Lage je Stück (3 Fragen).
		Was nicht mehr stimmt, fällt heraus und wird neu gelesen. Sind alle gemeinsam gewandert, gilt auch die abgetastete Fläche verschoben weiter."""
		zeilen, anker, wege, da = [], [], set(), set()
		l, o, r, u = self.ausschnitt
		nah = (l - (r - l), o - (u - o), r + (r - l), u + (u - o))   # weiter weg Liegendes nicht nachprüfen, sondern vergessen
		paare = [(z, a) for z, a in zip(self.zeilen, self.anker) if _trifft(z[0], nah)]
		if len(paare) < len(self.zeilen):
			self.gelesen = [g for g in ((max(g[0], nah[0]), max(g[1], nah[1]), min(g[2], nah[2]), min(g[3], nah[3])) for g in self.gelesen) if g[2] > g[0] and g[3] > g[1]]
		self.zeilen, self.anker = [z for z, _a in paare], [a for _z, a in paare]
		bilder, jetzt = self._zeilenBilder(), time.monotonic()
		bewaehrt = {}
		for (r, text, f), (t, p, r1, wer) in zip(self.zeilen, self.anker):
			alt, bild = self.bewaehrt.get((r, text)), bilder.get(r)
			if alt and alt[2] and not gerollt and bild is not None and alt[0] == bild:   # sieht noch genauso aus: den Browser nicht fragen
				bewaehrt[(r, text)] = alt
				wege.add((0, 0))
				if (r, text) not in da:
					da.add((r, text))
					zeilen.append((r, text, f))
					anker.append((t, p, r1, wer))
				continue
			try:
				self.aufrufe += 2
				if t.text(p, p + len(text)) != text or self._h.splitIA2Attribs(t.attributes(p)[2] or "") != f:
					wege.add(None)
					continue
				neu = self._rechteck(t, p)
			except Exception:
				neu = None
			if neu is None or neu[2] - neu[0] != r1[2] - r1[0] or neu[3] - neu[1] != r1[3] - r1[1]:
				wege.add(None)
				continue
			dx, dy = neu[0] - r1[0], neu[1] - r1[1]
			wege.add((dx, dy))
			neuR = (r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy)
			if (neuR, text) in da:   # Absatz und sein Textstück, zu verschiedenen Zeiten gelesen
				continue
			da.add((neuR, text))
			if (dx, dy) == (0, 0) and bild is not None:
				# Der Browser meldet Lagen manchmal verspätet: erst vertrauen, wenn Bild und Auskunft über eine halbe Sekunde zusammenpassen
				zuerst = alt[1] if alt and alt[0] == bild and not gerollt else jetzt
				bewaehrt[(r, text)] = [bild, zuerst, jetzt - zuerst >= BEWAEHRT_S]
			zeilen.append(((r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy), text, f))
			anker.append((t, p, neu, wer))
		self.uneins = len({w for w in wege if w}) > 1   # Zeilen verschieden weit gewandert: vielleicht mitten im Scrollen gelesen
		self.zeilen, self.anker, self.bewaehrt = zeilen, anker, bewaehrt
		self.flaechen = [z[0] for z in zeilen]
		self.schonDa = {(z[0], z[1]) for z in zeilen}
		weg = wege.pop() if len(wege) == 1 else None
		if weg is None or weg == (0, 0):   # nicht gescrollt, aber etwas ist anders: auch leere Stellen wieder abtasten
			self.gelesen = []
		else:
			dx, dy = weg
			self.gelesen = [(l + dx, o + dy, r + dx, u + dy) for l, o, r, u in self.gelesen]
		self._leisteNachsehen()

	def _zeilenBilder(self) -> dict:
		"""Kennzahl für das Aussehen jeder bekannten Zeile: Rechteck -> Zahl. Leer, wenn der Bildschirm nicht zu lesen ist."""
		f = self.fenster
		if not f or not self.zeilen:
			return {}
		l, o = max(0, f[0], min(z[0][0] for z in self.zeilen)), max(0, f[1], min(z[0][1] for z in self.zeilen))
		r, u = min(f[2], max(z[0][2] for z in self.zeilen)), min(f[3], max(z[0][3] for z in self.zeilen))
		daten = bildschirm(l, o, r - l, u - o) if r > l and u > o else None
		if not daten:
			return {}
		return {z[0]: zeilenBild(daten, r - l, z[0][0] - l, z[0][1] - o, z[0][2] - l, z[0][3] - o) for z in self.zeilen if z[0][0] >= l and z[0][1] >= o and z[0][2] <= r and z[0][3] <= u}

	def aufraeumen(self) -> None:
		"""Weit weg liegende Zeilen vergessen (die Maschine nimmt höchstens 400 Läufe)."""
		l, o, r, u = self.ausschnitt
		b, h = r - l, u - o
		weit = (l - b, o - h, r + b, u + h)
		if len(self.zeilen) > 250:
			paare = [(z, a) for z, a in zip(self.zeilen, self.anker) if _trifft(z[0], weit)][:250]
			self.zeilen, self.anker = [z for z, _a in paare], [a for _z, a in paare]
			self.flaechen = [z[0] for z in self.zeilen]
			self.schonDa = {(z[0], z[1]) for z in self.zeilen}
			self.gelesen = []

	def _frage(self, x, y):
		"""Was steht an diesem Punkt? Liest das Textobjekt dort (Generator)."""
		self.aufrufe += 2
		treffer = self._h.accessibleObjectFromPoint(x, y)
		if not treffer:
			return
		ding = treffer[0]
		if not isinstance(ding, self._ia2.IAccessible2):
			try:
				ding = ding.QueryInterface(self._ia2.IAccessible2)
			except Exception:   # Edge und Chrome schalten die Auskunft erst ein, wenn jemand fragt: in der ersten Sekunde weisen sie jede Frage ab
				if self.geduld > 0:   # wer nach mehreren Runden noch abweist, ist kein Browserteil
					self.kalt += 1
				raise
		nr = ding.uniqueID
		if nr in self.objekte:
			return
		self.objekte.add(nr)
		t, n = None, 0
		for _stufe in range(2):
			try:
				t = ding.QueryInterface(self._ia2.IAccessibleText)
				n = t.nCharacters
				break
			except Exception:   # Firefox: der Punkt trifft das nackte Textstück, die Textschnittstelle hat erst der Absatz (oder Verweis) darüber
				try:
					self.aufrufe += 2
					if ding.accRole(0) not in (41, 42):   # ROLE_SYSTEM_STATICTEXT, ROLE_SYSTEM_TEXT
						break
					ding = self._h.normalizeIAccessible(ding.accParent)
				except Exception:
					break
				if ding.uniqueID in self.objekte:
					return
				self.objekte.add(ding.uniqueID)
		s = self.seite   # nur neben der Webseite: in ihr nennt der Browser die Schrift, und jede zusätzliche Frage kostet Prozessor
		if s and not (s[0] <= x < s[2] and s[1] <= y < s[3]) and self._leistenText(ding, t, n if t is not None else 0):
			return
		self.aufrufe += 1
		if n <= 0:   # Bild, Symbol: seine Fläche nicht weiter befragen
			self.aufrufe += 2
			if ding.accChildCount == 0:
				bl, bo, bb, bh = ding.accLocation(0)
				self.flaechen.append((bl, bo, bl + bb, bo + bh))
			return
		ab = t.OffsetAtPoint(x, y, self._ia2.IA2_COORDTYPE_SCREEN_RELATIVE)
		if ab >= n:   # Tabellenzelle in Calc: "kein Zeichen" kommt als größte Zahl, damit scheiterte jede weitere Frage (26.12.2026)
			ab = 0
		# Behälter ohne eigenen Text (Dokument, Liste): nur Platzhalter für Kinder - die treffen andere Punkte. Sonst liefe man durch die ganze Seite.
		_a, _e, probe = t.TextAtOffset(max(0, ab), self._ia2.IA2_TEXT_BOUNDARY_LINE)
		self.aufrufe += 2
		if not (probe or "").replace(OBJEKT, "").strip():
			return
		yield from self.text(t, max(0, ab))
		if not any(f[0] - 6 <= x < f[2] + 6 and f[1] <= y < f[3] for f in self.flaechen):
			# Ein Stück, das mitten in der Zeile beginnt und umbricht, meldet Edge als ein Rechteck über beide Zeilen und antwortet auch für die Wörter davor
			# ("Eine", "ist eine" neben Verweis und fettem Wort). Sie blieben ungelesen -> den ganzen Absatz lesen (29.12.2026)
			self.aufrufe += 3
			if ding.accRole(0) == 41:
				absatz = self._h.normalizeIAccessible(ding.accParent).QueryInterface(self._ia2.IAccessibleText)
				yield from self.text(absatz, min(max(0, absatz.OffsetAtPoint(x, y, self._ia2.IA2_COORDTYPE_SCREEN_RELATIVE)), max(0, absatz.nCharacters - 1)))

	def _bildNeu(self) -> None:
		"""Ein neues Bild der Ansicht liegt in self.bild (uiaschrift: bekannte Symbole wiedererkennen)."""

	def _flaechenBild(self, r):
		"""Kennzahl für das Aussehen eines Rechtecks im letzten Bild; None, wenn es nicht ganz darin liegt."""
		if not self.bild:
			return None
		daten, l, o, b, h = self.bild
		x0, y0, x1, y1 = r[0] - l, r[1] - o, r[2] - l, r[3] - o
		return zeilenBild(daten, b, x0, y0, x1, y1) if 0 <= x0 < x1 <= b and 0 <= y0 < y1 <= h else None

	def lauf(self, flaeche=None):
		"""Generator: sucht Inhalt in der Fläche (ohne Angabe: im ganzen Ausschnitt) und liest ihn; gibt oft die Kontrolle ab."""
		flaeche = tuple(flaeche or self.ausschnitt)
		self.mitKindern.clear()
		self.objekte.clear()   # ein langer Absatz kann noch ungelesene Zeilen haben
		if any(g[0] <= flaeche[0] and g[1] <= flaeche[1] and g[2] >= flaeche[2] and g[3] >= flaeche[3] for g in self.gelesen):
			return
		l, o, r, u = flaeche
		l, o = l - l % ZELLE_B, o - o % ZELLE_H   # Raster fest am Bildschirm, nicht an der Ansicht: sonst wäre jede Stelle nach jeder Mausbewegung eine neue
		daten = bildschirm(l, o, r - l, u - o)
		self.bild = (daten, l, o, r - l, u - o) if daten else None
		self._bildNeu()
		fragen, jetzt, leer = 0, time.monotonic(), set()   # leer: Bilder von Zellen, an denen in diesem Durchgang nichts war (Linien, Rahmen): gleiche nicht noch einmal fragen (29.12.2026)
		if len(self.vergeblich) > 4000:
			self.vergeblich.clear()
		stellen = volleZellen(daten, r - l, u - o, l, o) if daten else ()
		if self.mitteZuerst:
			stellen = vonDerMitte(stellen, (l + r) // 2, (o + u) // 2)
		for x, y in stellen:
			if self.fenster and not (self.fenster[0] <= x < self.fenster[2] and self.fenster[1] <= y < self.fenster[3]):
				continue
			if any(g[0] <= x < g[2] and g[1] <= y < g[3] for g in self.gelesen) or any(f[0] - 6 <= x < f[2] + 6 and f[1] <= y < f[3] for f in self.flaechen):
				continue
			if fragen >= FRAGEN_MAX or len(self.zeilen) >= 300:
				break
			bild = zellenBild(daten, r - l, u - o, x - l, y - o)
			alt = self.vergeblich.get((x, y))
			if alt and alt[0] == bild and jetzt - alt[1] < VERGEBLICH_S * 3 ** min(alt[2], 3):   # Linie, Bild, Fläche: vorhin schon ohne Ergebnis gefragt, und es sieht noch genauso aus
				continue
			if bild in leer:
				continue
			if not restInhalt(daten, r - l, u - o, l, o, x, y, self.flaechen):
				continue
			if self.fremd and fensterAn(x, y) == self.fremd:
				continue
			fragen, vorher, kalt = fragen + 1, len(self.zeilen), self.kalt
			try:
				yield from self._frage(x, y)
			except Exception as e:
				self.letzterFehler = repr(e)
			if len(self.zeilen) == vorher and self.kalt == kalt and not any(f[0] - 6 <= x < f[2] + 6 and f[1] <= y < f[3] for f in self.flaechen):
				leer.add(bild)
				self.vergeblich[(x, y)] = (bild, jetzt, alt[2] + 1 if alt and alt[0] == bild else 0)
			if len(self.zeilen) > vorher:   # nur vergebliche Fragen zählen: in Excel ist jede Zelle eine Frage (25.12.2026)
				fragen -= 1
			if self.kalt >= 3 and self.kalt > kalt:   # nicht weiter anklopfen: der Faden fragt gleich noch einmal
				return
			yield None
		self.gelesen = [g for g in self.gelesen if not (l <= g[0] and o <= g[1] and r >= g[2] and u >= g[3])][-24:] + [flaeche]


class Faden:
	"""Liest in einem eigenen Faden, damit NVDA nie auf den Browser wartet. Hauptfaden: auftrag() stellen, stand() abfragen."""

	def __init__(self) -> None:
		import threading
		self._neu = threading.Condition()
		self._auftrag = None
		self._ende = False
		self._pruefen = False
		self._gerollt = False
		self._spaet = 0
		self._uneins = 0
		self.verspaetet = False   # es wurde gescrollt, der Browser meldet aber noch die alten Lagen
		self.zaehler = {"auftraege": 0, "pruefungen": 0, "abgebrochen": 0, "aufrufe": 0, "aufrufePruefen": 0}   # für Messungen
		self._fenster = (0, False, 96)   # (Fenster, über UI Automation lesen, DPI)
		self._fremd = 0
		self._leer = 0   # so viele Aufträge hintereinander ohne eine einzige Zeile (Programm verrät nichts)
		self._pauseBis = 0.0
		self._nr = 0
		self._ergebnis = (0, False, [])   # (Auftragsnummer, fertig, Zeilen)
		threading.Thread(target=self._arbeite, daemon=True, name="NVZoom-Webschrift").start()

	def auftrag(self, ausschnitt, kern, neu: bool = True, gerollt: bool = False, fenster=(0, False, 96), fremd: int = 0) -> int:
		"""neu: der Bildschirm hat sich seit dem letzten Auftrag geändert - Bekanntes nachprüfen (gerollt: die Maschine hat am Bild gesehen, dass gescrollt wurde). Sonst nur die noch nicht gelesene Fläche lesen."""
		with self._neu:
			self._nr += 1
			self._pruefen = self._pruefen or neu or self.verspaetet
			self._gerollt = self._gerollt or gerollt or self.verspaetet
			if fenster != self._fenster:
				self._fenster, self._leer, self._pauseBis = fenster, 0, 0.0
			self._fremd = fremd   # dieses Fenster liest ein anderer Leser: dort nicht fragen, auch wenn es über dem eigenen liegt
			self._auftrag = (self._nr, tuple(ausschnitt), tuple(kern))
			self._neu.notify()
			return self._nr

	@property
	def nochmal(self) -> bool:
		"""In Ruhe noch einmal lesen: der Browser hinkte hinterher, oder es wurde nur mitgerollt und noch nicht ganz nachgeprüft."""
		return self.verspaetet or self._pruefen

	def stand(self):
		with self._neu:
			return self._ergebnis

	def beenden(self) -> None:
		with self._neu:
			self._ende = True
			self._nr += 1
			self._neu.notify()

	def _arbeite(self) -> None:
		import time

		import comtypes
		comtypes.CoInitializeEx(0)   # eigener Bereich (MTA): Aufrufe an den Browser laufen, ohne dass hier eine Nachrichtenschleife nötig ist
		fuer = None   # Fenster, zu dem der Leser gehört
		leser = None   # der letzte Leser bleibt bis zum nächsten Auftrag (Anker)
		try:
			while True:
				with self._neu:
					while self._auftrag is None and not self._ende:
						self._neu.wait()
					if self._ende:
						return
					nr, ausschnitt, kern = self._auftrag
					self._auftrag = None
					pruefen, self._pruefen = self._pruefen, False
					gerollt, self._gerollt = self._gerollt, False
					fenster, fremd = self._fenster, self._fremd
				zeilen = []
				if fenster != fuer:
					fuer, leser = fenster, None
				if fenster[1] and self._leer >= 3 and time.monotonic() < self._pauseBis:   # dieses Programm verrät keinen Text: nur alle 10 Sekunden nachfragen
					with self._neu:
						self._ergebnis = (nr, True, [])
					continue
				z = self.zaehler
				z["auftraege"] += 1
				try:
					if leser is None:
						if fenster[1]:
							from . import uiaschrift
							leser = uiaschrift.UiaLeser(ausschnitt, fenster[2])
						else:
							leser = Leser(ausschnitt)
					leser.ausschnitt = ausschnitt
					leser.dpi, leser.fremd = fenster[2], fremd
					seite = None if fenster[1] else seitenFenster(fenster[0])
					leser.seite = (seite.left, seite.top, seite.right, seite.bottom) if seite else None
					leser.fenster = fensterRechteck(fenster[0])
					leser.aufraeumen()
					leser.aufrufe = 0
					# höchstens viermal hintereinander warten: dann stimmen die Lagen eben schon, und es muss fertig gelesen werden
					self.verspaetet = bool(gerollt and self._spaet < 4 and leser.anker and leser.wieZuvor())
					self._spaet = self._spaet + 1 if self.verspaetet else 0
					if self.verspaetet:   # nichts neu lesen, was gleich anders liegt; die Maschine hat die Zeilen schon selbst verschoben
						with self._neu:
							self._ergebnis = (nr, True, leser.ergebnis())
						continue
					if pruefen:
						if gerollt and leser.mitrollen():
							self._pruefen = True   # das nächste Mal ganz nachprüfen (es wird nach dem Scrollen immer noch einmal gelesen)
						else:
							leser.nachfuehren(gerollt)
							self._uneins = self._uneins + 1 if leser.uneins else 0
							self._pruefen = self._pruefen or 0 < self._uneins < 4
						z["pruefungen"] += 1
						z["aufrufePruefen"] += leser.aufrufe
						with self._neu:
							self._ergebnis = (nr, False, leser.ergebnis())
					for versuch in range(6):
						leser.kalt = 0
						for flaeche in (kern, ausschnitt):
							zuletzt = time.monotonic()
							for _schritt in leser.lauf(flaeche):
								if self._nr != nr:
									break
								if time.monotonic() - zuletzt > 0.3:   # Excel braucht bis zu 70 ms je Zelle: schon Gelesenes gleich zeigen, nicht erst nach der ganzen Ansicht (25.12.2026)
									zuletzt = time.monotonic()
									with self._neu:
										self._ergebnis = (nr, False, leser.ergebnis())
							if self._nr != nr or leser.kalt:
								break
							zeilen = leser.ergebnis()
							with self._neu:
								self._ergebnis = (nr, flaeche is ausschnitt and (not leser.kalt or versuch == 5), zeilen)
						zeilen = leser.ergebnis()
						if not leser.kalt or self._nr != nr:
							break
						leser.geduld -= 1
						with self._neu:   # Browser noch nicht bereit: kurz warten (ein neuer Auftrag weckt sofort)
							if self._auftrag is None and not self._ende:
								self._neu.wait(0.35)
				except Exception:
					leser = None   # von vorn
				z["aufrufe"] += leser.aufrufe if leser else 0
				z["abgebrochen"] += self._nr != nr
				if self._nr == nr:
					self._leer = 0 if zeilen else self._leer + 1
					if self._leer >= 3:
						self._pauseBis = time.monotonic() + 10.0
					with self._neu:
						self._ergebnis = (nr, True, zeilen)
		finally:
			leser = None
			comtypes.CoUninitialize()


def _selbstpruefung() -> None:
	assert farbe("rgb(16, 20, 24)") == 0x101418 and farbe("rgba(255, 0, 1, 0.5)") == 0xFF0001 and farbe("transparent") is None
	assert punktgroesse("14.5pt") == 14.5 and punktgroesse("") is None
	b = bytearray(b"\xff\xff\xff\0" * (100 * 30)); b[(12 * 100 + 60) * 4] = 0   # ein dunkler Punkt in Zeile 12, Spalte 60
	assert volleZellen(bytes(b), 100, 30, 1000, 500) == [(1072, 515)] and volleZellen(bytes(b"\1\2\3\0" * 3000), 100, 30) == []
	assert zellenBild(bytes(b), 100, 30, 72, 15) != zellenBild(bytes(b), 100, 30, 24, 15) == zellenBild(bytes(b), 100, 30, 24, 5)
	assert schriftart("Segoe UI Light", 400) == ("Segoe UI", 350) and schriftart("Arial", 700) == ("Arial", 700) and schriftart("Segoe UI Semibold", 400) == ("Segoe UI", 600)
	assert schriftart("Arial Black", 400) == ("Arial", 900) and schriftart("Light", 400) == ("Light", 400)
	assert vonDerMitte([(0, 0), (90, 50), (52, 48), (50, 90)], 50, 50) == [(52, 48), (90, 50), (50, 90), (0, 0)]
	t = "Hallo \ufffc Welt "
	assert stuecke(t, 10, [(10, 10 + len(t))]) == [(10, 15), (18, 22)]
	assert stuecke("abcdef", 0, [(0, 3), (3, 6)]) == [(0, 3), (3, 6)] and stuecke("   ", 0, [(0, 3)]) == []
	le = Leser.__new__(Leser); le.zeilen, le.anker, le.schonDa = [], [], set()
	le.merke(((0, 0, 9, 9), "a", {}), (None, 5, None, (1, 5))); le.merke(((0, 9, 9, 18), "b", {}), (None, 7, None, (1, 7)))
	le.merke(((0, 40, 9, 49), "a", {}), (None, 5, None, (1, 5)))   # dieselbe Stelle nach dem Scrollen: ersetzt, nicht verdoppelt
	assert [z[0][1] for z in le.zeilen] == [40, 9] and le.schonDa == {((0, 40, 9, 49), "a"), ((0, 9, 9, 18), "b")} and len(le.anker) == 2
	class Absatz:   # eine Zeile aus drei Stücken: "Eine" 0-40, "Lupe" 50-90, "hilft" 100-150
		nCharacters = 15
		def characterExtents(self, i, _art): return i * 10, 100, 10, 20
		def TextAtOffset(self, _i, _g): return 0, 15, "Eine Lupe hilft"
		def attributes(self, i): return (0, 5, "a") if i < 5 else (5, 10, "b") if i < 10 else (10, 15, "a")
	class Nichts:
		IA2_COORDTYPE_SCREEN_RELATIVE = IA2_TEXT_BOUNDARY_LINE = 0
		IAccessible2 = None
		@staticmethod
		def splitIA2Attribs(r): return {"r": r}
	le = Leser.__new__(Leser); le._h = le._ia2 = Nichts; le._grund((95, 90, 200, 130))   # die Ansicht zeigt nur "hilft"
	list(le.text(Absatz(), 12))
	assert sorted(z[1] for z in le.zeilen) == ["Eine", "Lupe", "hilft"] and len(le.flaechen) == 3, le.zeilen   # nichts darf nur als erledigt gelten
	class Link(Absatz):   # Verweis im Absatz, den kein Tastpunkt trifft
		nCharacters, uniqueID, accChildCount = 4, 7, 0
		def __init__(self, x, rolle, nr): self.x, self.rolle, self.uniqueID = x, rolle, nr
		def characterExtents(self, i, _art): return self.x + i * 10, 100, 10, 20
		def TextAtOffset(self, _i, _g): return 0, 4, "Lupe"
		def attributes(self, _i): return 0, 4, "l"
		def accRole(self, _k): return self.rolle
		def QueryInterface(self, _art): return self
	class MitLink(Absatz):
		uniqueID, accChildCount = 1, 2
		def characterExtents(self, i, _art): return (i * 10 if i < 5 else 50 if i == 5 else i * 10 + 30), 100, 10, 20
		def TextAtOffset(self, _i, _g): return 0, 12, "Eine " + OBJEKT + " hilft"
		nCharacters = 12
		def attributes(self, _i): return 0, 12, "a"
		def accChild(self, i): return (Link(0, 41, 5), Link(50, 30, 7))[i - 1]
		def QueryInterface(self, art):
			if art == "Hypertext":
				raise OSError("Klasse nicht registriert")
			return self
	Nichts.IAccessibleHypertext, Nichts.normalizeIAccessible = "Hypertext", staticmethod(lambda k: k)
	Nichts.IAccessibleText = None
	le = Leser.__new__(Leser); le._h = le._ia2 = Nichts; le._grund((0, 90, 300, 130))
	list(le.text(MitLink(), 0))
	assert [z[1] for z in le.zeilen] == ["Eine", "hilft", "Lupe"] and le.zeilen[2][0] == (50, 100, 90, 120), le.zeilen
	# Bild unverändert: nach einer halben Sekunde fragt nachfuehren den Browser nicht mehr; ändert sich das Bild oder wurde gescrollt, fragt es wieder
	class Zeile:
		text_, fragen = "Hallo", 0
		def text(self, _a, _b): self.fragen += 1; return self.text_
		def attributes(self, _i): return 0, 5, "a"
		def characterExtents(self, _i, _art): return 10, 100, 10, 20
	bild, uhr = {(10, 100, 60, 120): 1}, [100.0]
	z, echt = Zeile(), time.monotonic
	le = Leser.__new__(Leser); le._h = le._ia2 = Nichts; le._grund((0, 0, 500, 500)); le._zeilenBilder = lambda: dict(bild)
	le.merke(((10, 100, 60, 120), "Hallo", {"r": "a"}), (z, 0, (10, 100, 20, 120), (1, 0)))
	time.monotonic = lambda: uhr[0]
	try:
		def fragt(gerollt=False):
			vorher = z.fragen; uhr[0] += 0.3; le.nachfuehren(gerollt); return z.fragen > vorher
		assert [fragt() for _ in range(5)] == [True, True, True, False, False] and len(le.zeilen) == 1
		assert fragt(True) and fragt()   # gescrollt: nichts mehr vertraut
		assert [fragt() for _ in range(3)] == [True, False, False]
		bild[(10, 100, 60, 120)] = 2; z.text_ = "Neues"
		assert fragt() and not le.zeilen   # Bild anders, Text anders: Zeile fällt heraus
	finally:
		time.monotonic = echt
	assert zeilenBild(bytes(range(48)), 4, 1, 0, 3, 2) == hash(bytes(range(4, 12)) + bytes(range(20, 28)))
	weiss = bytearray(b"\xff\xff\xff\0" * (96 * 20))
	for q in range(60, 90):
		weiss[(3 * 96 + q) * 4] = 0   # Schrift in Bildzeile 3 der rechten Zelle
	assert restInhalt(weiss, 96, 20, 0, 0, 72, 5, [(50, 6, 96, 20)]) and not restInhalt(weiss, 96, 20, 0, 0, 72, 5, [(50, 0, 96, 5)])   # neben / in einer bekannten Zeile
	assert restInhalt(weiss, 96, 20, 0, 0, 72, 5, [(70, 0, 96, 5)]) and restInhalt(weiss, 96, 20, 0, 0, 72, 5, [])   # nur zum Teil bekannt: fragen
	linie = bytearray(b"\xff\xff\xff\0" * (48 * 10)); quer = bytearray(linie)
	for q in range(10):
		linie[(q * 48 + 7) * 4] = 0
	quer[4 * 48 * 4:5 * 48 * 4] = b"\0\0\0\0" * 48
	assert volleZellen(linie, 48, 10) == [] == volleZellen(quer, 48, 10)   # Rahmen
	linie[(4 * 48 + 8) * 4] = 0
	assert volleZellen(linie, 48, 10) == [(24, 5)]   # kein gerader Strich mehr: fragen
	class Umbruch(Absatz):   # Chrome: " abc" am Zeilenanfang, gemeldet wird je Zeichen die Lage des nächsten; dem letzten fehlt sie
		def __init__(self, text, sichtbar): self.s, self.sichtbar, self.nCharacters = text, sichtbar, len(text)
		def characterExtents(self, i, _art): return (i * 10, 100, 10, 20) if i < self.sichtbar else (0, 0, 0, 0)
		def TextAtOffset(self, _i, _g): return 0, len(self.s), self.s
		def attributes(self, _i): return 0, len(self.s), "a"
	def lies(text, sichtbar, tinte):   # tinte: (links vom Leerzeichen, darunter)
		le = Leser.__new__(Leser); le._h = le._ia2 = Nichts; le._grund((0, 90, 300, 130)); le._tinte = lambda r: tinte[r[0] >= 2]
		list(le.text(Umbruch(text, sichtbar), 0)); return [(z[0][0], z[0][2], z[1]) for z in le.zeilen]
	assert lies(" abc", 3, (0, 0)) == [(0, 30, "abc")]   # verschoben: sichtbar ab 0
	assert lies(" abc ", 4, (0, 1)) == [(0, 30, "abc")] and lies(" abc ", 4, (0, 0)) == lies(" abc ", 4, (1, 1)) == [(10, 40, "abc")]   # nur das Bild kann es sagen
	assert lies(" abc", 4, (0, 1)) == [(10, 40, "abc")] == lies(" abc ", 5, (0, 1))   # nichts verschoben
	class Kalt:   # Edge kurz nach dem Start: weist jede Frage ab; danach antwortet er
		uniqueID, nCharacters = 7, 3
		def QueryInterface(self, _w): raise OSError
	le = Leser.__new__(Leser); le._ia2 = type("I", (), {"IAccessible2": int, "IAccessibleText": 1}); le._h = type("H", (), {"accessibleObjectFromPoint": staticmethod(lambda x, y: (Kalt(), 0))}); le._grund((0, 0, 48, 10))
	kopie = bildschirm; punkte = bytearray(b"\xff\xff\xff\0" * 480); punkte[(4 * 48 + 9) * 4] = 0
	globals()["bildschirm"] = lambda *_a: bytes(punkte)
	try:
		list(le.lauf()); assert le.kalt == 1 and not le.vergeblich, "abgewiesen heißt nicht: hier steht kein Text"
		le.geduld, le.kalt, le.gelesen = 0, 0, []; list(le.lauf()); assert le.kalt == 0 and le.vergeblich   # Gegenprobe: dauerhaft kein Browser
	finally:
		globals()["bildschirm"] = kopie
	class Foto:   # Bild ohne Text: nach der ersten Frage ist seine ganze Fläche erledigt (28.12.2026: das fehlte kurz und verdoppelte die Last des Browsers)
		uniqueID, accChildCount = 9, 0
		def QueryInterface(self, w):
			if w == 1: raise OSError
			return self
		def accRole(self, _i): return 40
		def accLocation(self, _i): return (10, 10, 300, 200)
	le = Leser.__new__(Leser); le._ia2 = type("I", (), {"IAccessible2": Foto, "IAccessibleText": 1}); le._h = type("H", (), {"accessibleObjectFromPoint": staticmethod(lambda x, y: (Foto(), 0))}); le._grund((0, 0, 400, 300))
	list(le._frage(50, 50)); assert le.flaechen == [(10, 10, 310, 210)]
	class Knopf:   # Leiste des Browsers: nennt Text und Lage, aber keine Schriftart
		def __init__(self, rolle, b=90): self.rolle, self.b = rolle, b
		def accRole(self, _i): return self.rolle
		def accName(self, _i): raise ZeroDivisionError   # so weit darf es bei Seiteninhalt nicht kommen
	le = Leser.__new__(Leser); le._ia2 = Nichts; le._grund((0, 0, 100, 100))
	assert le._leistenText(Knopf(20), None, 0) is False and le._leistenText(Knopf(43), Umbruch("abc", 3), 3) is False   # Absatz; Knopf einer Webseite (nennt seine Schrift)
	bilder = {(0, 0, 9, 9): b"a", (20, 0, 29, 9): b"b"}
	le._leistenBild = lambda r: bilder[r]
	le.leiste = [(((0, 0, 9, 9), "Reiter", {}), b"a"), (((20, 0, 29, 9), "Adresse", {}), b"b")]; le.gelesen = [(0, 0, 50, 50)]
	le._leisteNachsehen(); assert len(le.ergebnis()) == 2 and le.gelesen and len(le.flaechen) == 2   # unverändert: bleibt
	bilder[(20, 0, 29, 9)] = b"c"; le.flaechen = []
	le._leisteNachsehen(); assert [z[1] for z in le.ergebnis()] == ["Reiter"] and not le.gelesen and le.flaechen == [(0, 0, 9, 9)]   # getippt: neu lesen
	assert fensterRechteck(0) is None
	print("webschrift: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
