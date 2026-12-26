# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schrift im Browser lesen (24.12.2026): Text, Schriftart, Größe, Farbe und Lage der Zeilen, die in der Ansicht stehen - direkt über die
# Schnittstelle des Browsers (IAccessible2, wie NVDA selbst), ohne NVDAs Lesepuffer. Der kennt keinen Einstieg über einen Bildschirmpunkt; deshalb kam
# aus Edge bisher kein einziger Lauf an, wenn die Schreibmarke außerhalb der Ansicht stand.
# Vorgehen: am Bild sehen, wo etwas steht, dort den Browser fragen; trifft ein Punkt Text, alle seine Zeilen in der Ansicht lesen (samt Verweisen darin). Schon Gelesenes auslassen.
# Selbstprüfung der reinen Teile: python -I webschrift.py
import re
import time

ZELLE_B, ZELLE_H = 48, 10   # Raster (Desktop-Pixel), in dem nach Inhalt gesucht wird: flacher als eine Zeile
VERGEBLICH_S = 10.0   # so lange gilt eine Stelle ohne Text als erledigt, wenn sich ihr Bild nicht ändert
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


def volleZellen(daten, b: int, h: int, x0: int = 0, y0: int = 0) -> list[tuple[int, int]]:
	"""Mitten der Rasterzellen, in denen etwas steht (nicht alle Pixel gleich). daten: BGRX, b x h, oberste Zeile zuerst. Leere Fläche zu befragen wäre teuer."""
	aus = []
	for y in range(0, h, ZELLE_H):
		hz = min(ZELLE_H, h - y)
		for x in range(0, b, ZELLE_B):
			bz = min(ZELLE_B, b - x)
			a = (y * b + x) * 4
			voll = bytes(daten[a:a + 4]) * bz
			if any(daten[a + i * b * 4:a + i * b * 4 + bz * 4] != voll for i in range(0, hz, 2)):
				aus.append((x0 + x + bz // 2, y0 + y + hz // 2))
	return aus


def zellenBild(daten, b: int, h: int, x: int, y: int) -> int:
	"""Kennzahl für das Aussehen der Rasterzelle um (x, y): gleich, solange sich dort kein Pixel ändert."""
	x, y = x - x % ZELLE_B, y - y % ZELLE_H
	bz = min(ZELLE_B, b - x) * 4
	return hash(b"".join(daten[(z * b + x) * 4:(z * b + x) * 4 + bz] for z in range(y, min(y + ZELLE_H, h))))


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
		self.vergeblich = {}   # Stelle -> (Aussehen, Zeit): dort kam auf die Frage nach Text nichts
		self.schonDa = set()   # Absatz und Textstück melden dieselbe Zeile: nur einmal
		self.aufrufe = 0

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
				for (x, y, f) in grenzen:
					for p, q in stuecke(s, a, [(x, y)]):
						r1 = self._rechteck(t, p)
						r2 = self._rechteck(t, q - 1) if q - 1 > p else r1
						if r1 and r2 and r2[2] > r1[0]:
							r = (r1[0], min(r1[1], r2[1]), r2[2], max(r1[3], r2[3]))
							self.flaechen.append(r)
							if _trifft(r, self.ausschnitt) and s[p - a:q - a].strip() and (r, s[p - a:q - a]) not in self.schonDa:
								self.merke((r, s[p - a:q - a], f), (t, p, r1, (wer, p)))
				if OBJEKT in s and tiefe < 6:
					yield from self._eingebettet(t, a, s, tiefe)
				yield None

	def _eingebettet(self, t, a, s, tiefe):
		try:
			hyper = t.QueryInterface(self._ia2.IAccessibleHypertext)
		except Exception:
			return
		for i, z in enumerate(s):
			if z != OBJEKT:
				continue
			try:
				self.aufrufe += 2
				kind = hyper.hyperlink(hyper.hyperlinkIndex(a + i)).QueryInterface(self._ia2.IAccessible2)
				if kind.uniqueID in self.objekte:
					continue
				self.objekte.add(kind.uniqueID)
				kt = kind.QueryInterface(self._ia2.IAccessibleText)
			except Exception:
				continue
			yield from self.text(kt, 0, tiefe + 1)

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
		return True

	def nachfuehren(self) -> None:
		"""Der Bildschirm hat sich geändert (gescrollt, Text geändert): die bekannten Zeilen nachprüfen statt neu suchen - Text, Format und Lage je Stück (3 Fragen).
		Was nicht mehr stimmt, fällt heraus und wird neu gelesen. Sind alle gemeinsam gewandert, gilt auch die abgetastete Fläche verschoben weiter."""
		zeilen, anker, wege, da = [], [], set(), set()
		l, o, r, u = self.ausschnitt
		nah = (l - (r - l), o - (u - o), r + (r - l), u + (u - o))   # weiter weg Liegendes nicht nachprüfen, sondern vergessen
		paare = [(z, a) for z, a in zip(self.zeilen, self.anker) if _trifft(z[0], nah)]
		if len(paare) < len(self.zeilen):
			self.gelesen = [g for g in ((max(g[0], nah[0]), max(g[1], nah[1]), min(g[2], nah[2]), min(g[3], nah[3])) for g in self.gelesen) if g[2] > g[0] and g[3] > g[1]]
		self.zeilen, self.anker = [z for z, _a in paare], [a for _z, a in paare]
		for (r, text, f), (t, p, r1, wer) in zip(self.zeilen, self.anker):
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
			zeilen.append(((r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy), text, f))
			anker.append((t, p, neu, wer))
		self.uneins = len({w for w in wege if w}) > 1   # Zeilen verschieden weit gewandert: vielleicht mitten im Scrollen gelesen
		self.zeilen, self.anker = zeilen, anker
		self.flaechen = [z[0] for z in zeilen]
		self.schonDa = {(z[0], z[1]) for z in zeilen}
		weg = wege.pop() if len(wege) == 1 else None
		if weg is None or weg == (0, 0):   # nicht gescrollt, aber etwas ist anders: auch leere Stellen wieder abtasten
			self.gelesen = []
		else:
			dx, dy = weg
			self.gelesen = [(l + dx, o + dy, r + dx, u + dy) for l, o, r, u in self.gelesen]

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
		ding = ding.QueryInterface(self._ia2.IAccessible2) if not isinstance(ding, self._ia2.IAccessible2) else ding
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

	def lauf(self, flaeche=None):
		"""Generator: sucht Inhalt in der Fläche (ohne Angabe: im ganzen Ausschnitt) und liest ihn; gibt oft die Kontrolle ab."""
		flaeche = tuple(flaeche or self.ausschnitt)
		self.objekte.clear()   # ein langer Absatz kann noch ungelesene Zeilen haben
		if any(g[0] <= flaeche[0] and g[1] <= flaeche[1] and g[2] >= flaeche[2] and g[3] >= flaeche[3] for g in self.gelesen):
			return
		l, o, r, u = flaeche
		l, o = l - l % ZELLE_B, o - o % ZELLE_H   # Raster fest am Bildschirm, nicht an der Ansicht: sonst wäre jede Stelle nach jeder Mausbewegung eine neue
		daten = bildschirm(l, o, r - l, u - o)
		fragen, jetzt = 0, time.monotonic()
		if len(self.vergeblich) > 4000:
			self.vergeblich.clear()
		for x, y in volleZellen(daten, r - l, u - o, l, o) if daten else ():
			if any(g[0] <= x < g[2] and g[1] <= y < g[3] for g in self.gelesen) or any(f[0] - 6 <= x < f[2] + 6 and f[1] <= y < f[3] for f in self.flaechen):
				continue
			if fragen >= FRAGEN_MAX or len(self.zeilen) >= 300:
				break
			bild = zellenBild(daten, r - l, u - o, x - l, y - o)
			alt = self.vergeblich.get((x, y))
			if alt and alt[0] == bild and jetzt - alt[1] < VERGEBLICH_S:   # Linie, Bild, Fläche: vorhin schon ohne Ergebnis gefragt, und es sieht noch genauso aus
				continue
			fragen, vorher = fragen + 1, len(self.zeilen)
			try:
				yield from self._frage(x, y)
			except Exception as e:
				self.letzterFehler = repr(e)
			if len(self.zeilen) == vorher and not any(f[0] - 6 <= x < f[2] + 6 and f[1] <= y < f[3] for f in self.flaechen):
				self.vergeblich[(x, y)] = (bild, jetzt)
			if len(self.zeilen) > vorher:   # nur vergebliche Fragen zählen: in Excel ist jede Zelle eine Frage (25.12.2026)
				fragen -= 1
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
		self._leer = 0   # so viele Aufträge hintereinander ohne eine einzige Zeile (Programm verrät nichts)
		self._pauseBis = 0.0
		self._nr = 0
		self._ergebnis = (0, False, [])   # (Auftragsnummer, fertig, Zeilen)
		threading.Thread(target=self._arbeite, daemon=True, name="NVZoom-Webschrift").start()

	def auftrag(self, ausschnitt, kern, neu: bool = True, gerollt: bool = False, fenster=(0, False, 96)) -> int:
		"""neu: der Bildschirm hat sich seit dem letzten Auftrag geändert - Bekanntes nachprüfen (gerollt: die Maschine hat am Bild gesehen, dass gescrollt wurde). Sonst nur die noch nicht gelesene Fläche lesen."""
		with self._neu:
			self._nr += 1
			self._pruefen = self._pruefen or neu or self.verspaetet
			self._gerollt = self._gerollt or gerollt or self.verspaetet
			if fenster != self._fenster:
				self._fenster, self._leer, self._pauseBis = fenster, 0, 0.0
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
					fenster = self._fenster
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
					leser.aufraeumen()
					leser.aufrufe = 0
					# höchstens viermal hintereinander warten: dann stimmen die Lagen eben schon, und es muss fertig gelesen werden
					self.verspaetet = bool(gerollt and self._spaet < 4 and leser.anker and leser.wieZuvor())
					self._spaet = self._spaet + 1 if self.verspaetet else 0
					if self.verspaetet:   # nichts neu lesen, was gleich anders liegt; die Maschine hat die Zeilen schon selbst verschoben
						with self._neu:
							self._ergebnis = (nr, True, list(leser.zeilen))
						continue
					if pruefen:
						if gerollt and leser.mitrollen():
							self._pruefen = True   # das nächste Mal ganz nachprüfen (es wird nach dem Scrollen immer noch einmal gelesen)
						else:
							leser.nachfuehren()
							self._uneins = self._uneins + 1 if leser.uneins else 0
							self._pruefen = self._pruefen or 0 < self._uneins < 4
						z["pruefungen"] += 1
						z["aufrufePruefen"] += leser.aufrufe
						with self._neu:
							self._ergebnis = (nr, False, list(leser.zeilen))
					for flaeche in (kern, ausschnitt):
						zuletzt = time.monotonic()
						for _schritt in leser.lauf(flaeche):
							if self._nr != nr:
								break
							if time.monotonic() - zuletzt > 0.5:   # Excel braucht bis zu 70 ms je Zelle: schon Gelesenes gleich zeigen, nicht erst nach der ganzen Ansicht (25.12.2026)
								zuletzt = time.monotonic()
								with self._neu:
									self._ergebnis = (nr, False, list(leser.zeilen))
						if self._nr != nr:
							break
						zeilen = list(leser.zeilen)
						with self._neu:
							self._ergebnis = (nr, flaeche is ausschnitt, zeilen)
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
	t = "Hallo \ufffc Welt "
	assert stuecke(t, 10, [(10, 10 + len(t))]) == [(10, 15), (18, 22)]
	assert stuecke("abcdef", 0, [(0, 3), (3, 6)]) == [(0, 3), (3, 6)] and stuecke("   ", 0, [(0, 3)]) == []
	le = Leser.__new__(Leser); le.zeilen, le.anker, le.schonDa = [], [], set()
	le.merke(((0, 0, 9, 9), "a", {}), (None, 5, None, (1, 5))); le.merke(((0, 9, 9, 18), "b", {}), (None, 7, None, (1, 7)))
	le.merke(((0, 40, 9, 49), "a", {}), (None, 5, None, (1, 5)))   # dieselbe Stelle nach dem Scrollen: ersetzt, nicht verdoppelt
	assert [z[0][1] for z in le.zeilen] == [40, 9] and le.schonDa == {((0, 40, 9, 49), "a"), ((0, 9, 9, 18), "b")} and len(le.anker) == 2
	print("webschrift: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
