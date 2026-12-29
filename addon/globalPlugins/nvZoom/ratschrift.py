# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schriftart am Bild erkennen (26.12.2026): Knöpfe, Beschriftungen, Menüs und Listen nennen über UI Automation ihren Text und ihre Lage, aber keine Schriftart.
# Hier wird der bekannte Text mit den üblichen Schriften von Windows in Originalgröße gezeichnet (GDI, unsichtbar) und mit dem Bild verglichen. Passt eine Schrift, kann die
# Maschine den Text neu zeichnen wie im Browser; passt keine, bleibt das Pixelbild. Selbstprüfung: python -I ratschrift.py
import collections
import ctypes
import math
import re

FAMILIEN = ("Segoe UI", "Segoe UI Variable Text", "Segoe UI Variable Small", "Segoe UI Variable Display", "Microsoft Sans Serif", "Tahoma", "Arial")
FEINE = ("Segoe UI Light", "Segoe UI Semilight", "Calibri", "Calibri Light")   # erst danach und nur bei klarer Übereinstimmung: sonst hielt die Erkennung normale Schrift für dünne (28.12.2026)
PUNKTE = (8, 8.25, 9, 9.75, 10, 10.5, 11, 11.25, 12, 13.5, 14, 15, 16, 18, 20, 21, 24)
KRAEFTIG = bytes(round(255 * (i / 255) ** 0.75) for i in range(256))   # Windows zeichnet dunkle Schrift kräftiger als ihre Fläche
GENUG, BEKANNT = 0.7, 0.77   # Übereinstimmung: darunter keine Antwort; eine in diesem Programm schon erkannte Schrift genügt ab 0,77 (richtige Treffer am echten Bildschirm: 0,7 bis 0,85)
FEINE_GENUG, FEINE_KURZ, FEINE_VORSPRUNG = 0.76, 0.82, 0.05   # kurze Texte (unter 12 Zeichen) sehen in vielen Schriften gleich aus: dort strenger
FEIN = 4
HOEHE_MAX, FLAECHE_MAX = 140, 120000

_u = _g = None
_breiten = {}
_probe = {}
zuletzt = []   # zuletzt erkannte (Familie, Pixel, Dicke): in einem Programm fast immer dieselben zwei oder drei


def _gdi():
	global _u, _g
	if _g is None:
		_u, _g = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")   # eigene Kopien: NVDAs Typangaben bleiben unberührt
		for f in (_u.GetDC, _g.CreateCompatibleDC, _g.CreateDIBSection, _g.SelectObject, _g.CreateFontW):
			f.restype = ctypes.c_void_p
	return _u, _g


def _schrift(fam, px, dicke):
	return ctypes.c_void_p(_gdi()[1].CreateFontW(-px, 0, 0, 0, dicke, 0, 0, 0, 1, 0, 0, 4, 0, ctypes.c_wchar_p(fam)))


def _mit_dc(fam, px, dicke, was):
	u, g = _gdi()
	mdc = ctypes.c_void_p(g.CreateCompatibleDC(None))
	f = _schrift(fam, px, dicke)
	alt = ctypes.c_void_p(g.SelectObject(mdc, f))
	try:
		return was(g, mdc)
	finally:
		g.SelectObject(mdc, alt)
		g.DeleteObject(f)
		g.DeleteDC(mdc)


def vorhanden(fam: str) -> bool:
	"""Gibt es die Schrift? Sonst nimmt Windows still eine andere."""
	if fam not in _probe:
		def lies(g, dc):
			name = ctypes.create_unicode_buffer(64)
			g.GetTextFaceW(dc, 64, name)
			return name.value.lower() == fam.lower()
		_probe[fam] = _mit_dc(fam, 20, 400, lies)
	return _probe[fam]


def mass(fam, px, dicke, text) -> tuple[int, int]:
	"""Breite und Zeilenhöhe des Texts. Ganze Pixel: wie GDI zeichnet (Dialoge, Menüs). Kommazahl: ohne Raster (GDI+, DirectWrite), siehe zeichne."""
	k = (fam, px, dicke, text)
	if k not in _breiten:
		if len(_breiten) > 6000:
			_breiten.clear()

		def lies(g, dc):
			m = (ctypes.c_long * 2)()
			g.GetTextExtentPoint32W(dc, ctypes.c_wchar_p(text), len(text.encode("utf-16-le")) // 2, m)
			return int(m[0]), int(m[1])
		if isinstance(px, int):
			_breiten[k] = _mit_dc(fam, px, dicke, lies)
		else:
			b, h = _mit_dc(fam, round(px * FEIN), dicke, lies)
			_breiten[k] = (math.ceil(b / FEIN), math.ceil(h / FEIN))
	return _breiten[k]


def _flaeche(g, dc, b, h):
	kopf = (ctypes.c_uint32 * 11)(40, b, (-h) & 0xFFFFFFFF, 1 | 32 << 16)
	punkte = ctypes.c_void_p()
	bmp = ctypes.c_void_p(g.CreateDIBSection(dc, kopf, 0, ctypes.byref(punkte), None, 0))
	return bmp, punkte


def zeichne(fam, px, dicke, text):
	"""Der Text als Deckung 0..255: (Breite, Höhe, Zeilen als bytes). 2 Pixel Luft links und rechts. Bei einer Kommazahl wird viermal so groß gezeichnet und verkleinert."""
	b, h = mass(fam, px, dicke, text)
	b += 4
	n = 1 if isinstance(px, int) else FEIN

	def male(g, dc):
		bmp, punkte = _flaeche(g, dc, b * n, h * n)
		if not bmp.value:
			return None
		alt = ctypes.c_void_p(g.SelectObject(dc, bmp))
		g.SetTextColor(dc, 0xFFFFFF)
		g.SetBkColor(dc, 0)
		g.TextOutW(dc, 2 * n, 0, ctypes.c_wchar_p(text), len(text.encode("utf-16-le")) // 2)
		g.GdiFlush()
		if n == 1:
			d = ctypes.string_at(punkte, b * h * 4)
		else:
			kdc = ctypes.c_void_p(g.CreateCompatibleDC(None))
			klein, kp = _flaeche(g, kdc, b, h)
			kalt = ctypes.c_void_p(g.SelectObject(kdc, klein))
			g.SetStretchBltMode(kdc, 4)   # HALFTONE: mittelt
			g.StretchBlt(kdc, 0, 0, b, h, dc, 0, 0, b * n, h * n, ctypes.c_uint32(0x00CC0020))
			g.GdiFlush()
			d = ctypes.string_at(kp, b * h * 4)
			g.SelectObject(kdc, kalt)
			g.DeleteObject(klein)
			g.DeleteDC(kdc)
		g.SelectObject(dc, alt)
		g.DeleteObject(bmp)
		return d[1::4] if n == 1 else d[1::4].translate(KRAEFTIG)   # Grün
	d = _mit_dc(fam, px * n if n == 1 else round(px * n), dicke, male)
	return None if d is None else (b, h, [d[y * b:(y + 1) * b] for y in range(h)])


def deckung(daten, b: int, h: int):
	"""BGRX -> Abstand jedes Pixels vom Grund (häufigste Farbe), 0..255, auf den größten gestreckt; None, wenn nichts dasteht."""
	pixel = [daten[i:i + 3] for i in range(0, b * h * 4, 4)]
	grund, _n = collections.Counter(pixel).most_common(1)[0]
	tafel = {p: max(abs(p[0] - grund[0]), abs(p[1] - grund[1]), abs(p[2] - grund[2])) for p in set(pixel)}
	gross = max(tafel.values())
	if gross < 50:
		return None
	tafel = {p: v * 255 // gross for p, v in tafel.items()}
	return [bytes(tafel[p] for p in pixel[y * b:(y + 1) * b]) for y in range(h)]


def ohneRahmen(zeilen) -> list:
	"""Rahmen, Trennlinien und Unterstreichungen löschen: waagrechte Striche länger als zwei Zeilenhöhen, Spalten, die (fast) ganz voll sind."""
	h, b = len(zeilen), len(zeilen[0])
	lang = max(40, min(h, 40) * 2)
	muster = re.compile(b"[\x1e-\xff]{%d,}" % lang)
	aus = [muster.sub(lambda m: bytes(len(m[0])), z) if max(z) else z for z in zeilen]
	if h >= 12:
		voll = [x for x, sp in enumerate(zip(*zeilen)) if sum(v >= 30 for v in sp) >= 0.8 * h]
		if voll:
			tafel = [bytearray(z) for z in aus]
			for z in tafel:
				for x in voll:
					z[x] = 0
			aus = [bytes(z) for z in tafel]
	return aus


def gruppen(voll, luecke: int) -> list[tuple[int, int]]:
	"""Zusammenhängende Stücke (von, bis) einer Ja/Nein-Reihe; Lücken unter `luecke` zählen nicht."""
	aus = []
	for i, v in enumerate(voll):
		if v:
			if aus and i - aus[-1][1] < luecke:
				aus[-1][1] = i + 1
			else:
				aus.append([i, i + 1])
	return [(a, e) for a, e in aus]


def _gleich(bild, probe, stuecke, y0) -> float:
	"""Gemeinsame Tinte / gesamte Tinte. Jeder Buchstabe (l, r) der Probe darf gegenüber dem vorigen um einen Pixel wandern: Programme setzen Buchstaben etwas anders als GDI."""
	h, b = len(bild), len(bild[0])
	mini = maxi = weg = 0
	zeilen = [(bild[y0 + y], z) for y, z in enumerate(probe[2]) if 0 <= y0 + y < h]
	for l, r, x in stuecke:
		bestes = None
		for d in (0, -1, 1):
			x0 = x + weg + d
			if x0 < 0 or x0 + r - l > b:
				continue
			m = g = 0
			for bz, pz in zeilen:
				u, v = bz[x0:x0 + r - l], pz[l:r]
				if u != v:
					k = sum(map(min, u, v))
					m += k
					g += sum(u) + sum(v) - k
				else:
					k = sum(u)
					m += k
					g += k
			if bestes is None or m * bestes[1] > bestes[0] * g:
				bestes = (m, max(1, g), d)
				if m > 0.97 * g:
					break
		if bestes is None:
			return 0.0
		weg = max(-3, min(3, weg + bestes[2]))
		mini += bestes[0]
		maxi += bestes[1]
	return mini / maxi if maxi else 0.0


def _kern(zeilen, schwelle=90):
	"""Umriss der Tinte (l, o, r, u)."""
	ys = [y for y, z in enumerate(zeilen) if max(z) >= schwelle]
	if not ys:
		return None
	xs = [i for i in range(len(zeilen[0])) if any(zeilen[y][i] >= schwelle for y in range(ys[0], ys[-1] + 1))]
	return xs[0], ys[0], xs[-1] + 1, ys[-1] + 1


def _weich(zeilen) -> list:
	"""Waagrecht leicht verwischt: ein halber Pixel Versatz (GDI+, DirectWrite) darf bei dünnen Strichen nicht zählen."""
	return [bytes((a + 2 * m + c) >> 2 for a, m, c in zip(b"\0" + z, z, z[1:] + b"\0")) if max(z) else z for z in zeilen]


def _profil(zeilen) -> list[int]:
	return [sum(sp) for sp in zip(*zeilen)]


def finde(text: str, bild, dpi: int = 96, breit: bool = True):
	"""Sucht den Text im Bild (Zeilen mit 0..255). Liefert (Übereinstimmung, Familie, Pixel, Dicke, (l, o, r, u) der Textzelle) oder None.
	breit=False: nur die zuletzt erkannten Schriften versuchen (schnell)."""
	bild = ohneRahmen(bild)
	baender = []
	for oben, unten in gruppen([max(z) >= 90 for z in bild], 3)[:6]:
		stuecke = gruppen([max(sp) >= 90 for sp in zip(*bild[oben:unten])], 2)
		n = len(stuecke)
		# (Breite, links, rechts, Abzug): der Text ist meist alles, was dasteht; davor darf ein Kästchen oder Symbol stehen, dahinter weitere Spalten (Explorer)
		moeglich = [(e[1] - a[0], a[0], e[1], 0.0 if i <= 2 and j == n - 1 else 0.02 + 0.01 * (i + min(4, n - 1 - j))) for i, a in enumerate(stuecke[:9]) for j, e in enumerate(stuecke) if j >= i and (i <= 5 or j == n - 1)]
		if moeglich and unten - oben >= 5:
			baender.append((oben, unten, _profil(bild[oben:unten]), moeglich))
	if not baender:
		return None
	weich = _weich(bild)
	bester = _suche(text, bild, weich, baender, list(zuletzt))   # in einem Programm fast immer dieselben zwei oder drei Schriften
	genug = FEINE_GENUG if len(text) >= 12 else FEINE_KURZ
	if bester and bester[1] in FEINE and bester[0] < genug:
		bester = None
	if breit and (bester is None or bester[0] < BEKANNT):
		anders = _suche(text, bild, weich, baender, _kandidaten(text, baender, dpi))
		if anders and (bester is None or anders[0] > bester[0] + 0.03):
			bester = anders
		if bester is None or bester[0] < genug:
			fein = _suche(text, bild, weich, baender, _kandidaten(text, baender, dpi, FEINE))
			if fein and fein[0] >= genug and (bester is None or fein[0] > bester[0] + FEINE_VORSPRUNG):
				bester = fein
	if bester is None or bester[0] < GENUG:
		return None
	k = bester[1:4]
	if k in zuletzt:
		zuletzt.remove(k)
	zuletzt.insert(0, k)
	del zuletzt[6:]
	return bester


def _kandidaten(text, baender, dpi, familien=None) -> list:
	"""Schriften, deren Breite zum Bild passt; die besten zuerst."""
	groessen = sorted({f(p * dpi / 72) for p in PUNKTE for f in (math.floor, math.ceil)}) + sorted({p * dpi / 72 + 0.001 for p in PUNKTE})
	aus = []
	for fam in familien or FAMILIEN:
		if not vorhanden(fam):
			continue
		for dicke in (400, 600, 700) if fam.startswith("Segoe") else (400, 700):
			natur = mass(fam, 100, dicke, text)[0] / 100.0
			for px in groessen:
				for oben, unten, _p, moeglich in baender:
					if not 0.45 * px <= unten - oben <= 1.6 * px + 2:
						continue
					breit = natur * px
					if isinstance(px, int):   # im Raster von GDI weicht die Breite bis zu 8 % ab: genau nachmessen
						if min(abs(m[0] + 1 - breit) for m in moeglich) > 0.09 * breit:
							continue
						breit = mass(fam, px, dicke, text)[0]
					ab, rang = min(((max(0.0, abs(m[0] + 1 - breit) - 1) / max(1.0, breit), m[3]) for m in moeglich), key=sum)
					if ab <= 0.03:
						aus.append((ab + rang + (0 if dicke == 400 else 0.01), (fam, px, dicke)))
						break
	ganz, komma = ([k for _ab, k in sorted(aus, key=lambda a: a[0]) if isinstance(k[1], int) == art] for art in (True, False))
	lang = len(text) >= 30   # bei langem Text sagt die Breite schon fast alles, und Zeichnen ist teuer
	return [k for k in ganz[:12 if lang else 28] + komma[:8 if lang else 16] if k not in zuletzt]


def _suche(text, bild, weich, baender, kand):
	auswahl = []

	def genau(eintrag):
		"""Buchstabe für Buchstabe verglichen: (Übereinstimmung, Familie, Pixel, Dicke, Rechteck)."""
		_grob, k, l, r, oben, unten, probe, kern, breit, hoch = eintrag
		ys = [y for y in range(oben, unten) if max(bild[y][l:r]) >= 90]   # nur unter dem Text: ein Kästchen daneben ist höher
		oben, unten = ys[0], ys[-1] + 1
		mal = (r - l) / (kern[2] - kern[0])
		worte = [(a, e, l + round((a - kern[0]) * mal)) for a, e in gruppen([any(v >= 90 for v in sp) for sp in zip(*probe[2])], 2)]
		probe = (probe[0], probe[1], _weich(probe[2]))
		x = l - round((kern[0] - 2) * mal)
		return max(((_gleich(weich, probe, worte, oy), *k, (x, oy, x + round(breit * mal), oy + hoch)) for oy in {oben - kern[1], unten - kern[3]}), key=lambda f: f[0])
	treffer = None
	for k in kand:
		if treffer and not (k[0] == treffer[1] and k[2] == treffer[3] and abs(k[1] - treffer[2]) < 1.5):   # gefunden: nur noch die Nachbargrößen derselben Schrift
			continue
		breit, hoch = mass(*k, text)
		probe = kern = None
		for oben, unten, profil, moeglich in baender:
			paare = [m for m in moeglich if abs(m[0] - breit + 1) <= max(3, breit * 0.03)]
			if not paare:
				continue
			if probe is None:
				probe = zeichne(*k, text)
				kern = _kern(probe[2]) if probe else None
				if kern is None:
					break
				pp = _profil(probe[2])[kern[0]:kern[2]]
			if not kern[3] - kern[1] - 2 <= unten - oben:
				continue
			for w, l, r, _z in sorted(paare, key=lambda m: abs(m[0] - breit + 1) + 100 * m[3])[:3]:
				q = [pp[i * len(pp) // w] for i in range(w)]   # auf die gemessene Breite gestreckt
				ist = profil[l:r]
				# grob verglichen: Summen über je 3 Spalten, sonst zählt ein halber Pixel Versatz zu viel
				q3, i3 = [sum(q[i:i + 3]) for i in range(0, w, 3)], [sum(ist[i:i + 3]) for i in range(0, w, 3)]
				gemein = sum(map(min, q3, i3))
				auswahl.append((gemein / max(1, sum(q3) + sum(i3) - gemein), k, l, r, oben, unten, probe, kern, breit, hoch))
				if auswahl[-1][0] >= 0.95:   # sieht schon grob gleich aus: sofort genau nachsehen, dann müssen die übrigen Schriften nicht mehr gezeichnet werden (26.12.2026)
					fund = genau(auswahl[-1])
					if fund[0] >= 0.97 and (treffer is None or fund[0] > treffer[0]):
						treffer = fund
					if fund[0] >= 0.999:
						return fund
	if treffer:
		return treffer
	auswahl.sort(key=lambda a: -a[0])
	bester = None
	for eintrag in auswahl[:9]:
		fund = genau(eintrag)
		if bester is None or fund[0] > bester[0]:
			bester = fund
		if bester and bester[0] >= 0.95:
			break
	return bester


def _selbstpruefung() -> None:
	assert gruppen([0, 1, 1, 0, 1, 0, 0, 1], 2) == [(1, 5), (7, 8)] and gruppen([], 2) == []
	assert deckung(b"\xff\xff\xff\0" * 40, 10, 4) is None
	if vorhanden(FEINE[0]):   # dünne Schrift wird erkannt und nicht mit normaler verwechselt
		for fam in (FEINE[0], FAMILIEN[0]):
			z = _weich(zeichne(fam, 21, 400, "Der schnelle braune Fuchs")[2])
			zuletzt.clear()
			e = finde("Der schnelle braune Fuchs", [bytes(len(z[0]) + 20)] * 8 + [bytes(10) + bytes(q) + bytes(10) for q in z] + [bytes(len(z[0]) + 20)] * 8, 144)
			assert e and e[1] == fam, (fam, e)
	for fam, px, dicke, text in (("Segoe UI", 18, 400, "Abbrechen"), ("Tahoma", 21, 700, "Schrift scharf zeichnen"), ("Segoe UI", 28, 400, "Speichern unter")):
		pb, ph, z = zeichne(fam, px, dicke, text)
		b, h = pb + 60, ph + 20   # davor ein Kästchen, wie bei einem Kontrollfeld
		feld = [bytearray(b) for _ in range(h)]
		for y in range(ph):
			feld[y + 9][40:40 + pb] = z[y]
		for y in range(12, 22):
			feld[y][10] = feld[y][20] = 255
		zuletzt.clear()
		e = finde(text, [bytes(r) for r in feld], 144)
		assert e and e[0] > 0.99 and e[1:4] == (fam, px, dicke) and e[4][:2] == (42, 9), e
		assert finde("Ganz anderer Text"[:len(text)], [bytes(r) for r in feld], 144) is None
	print("ratschrift: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
