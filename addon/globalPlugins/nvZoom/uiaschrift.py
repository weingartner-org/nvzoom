# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Schrift aus Programmen lesen, die UI Automation sprechen (24.12.2026): Text, Schriftart, Größe, Farbe und Lage der Zeilen in der Ansicht.
# Gleiches Vorgehen wie webschrift.Leser (Browser, IAccessible2); hier fragt _frage das Textmuster der Windows-Schnittstelle. Die Maschine prüft jede Zeile am
# Bild: falsche Angaben eines Programms geben kein falsches Bild, dort bleibt das vergrößerte Pixelbild.
import collections
import ctypes
import ctypes.wintypes
import glob
import os
import time

from . import ratschrift, webschrift

_FAMILIE, _GROESSE, _GEWICHT, _FARBE, _KURSIV = 40005, 40006, 40007, 40008, 40014   # UIA_FontName/FontSize/FontWeight/ForegroundColor/IsItalic-AttributeId
_GRUND, _GROSS, _TIEF, _HOCH = 40001, 40003, 40016, 40017   # BackgroundColor/CapStyle/IsSubscript/IsSuperscript-AttributeId
_FRAGEN = (_FAMILIE, _GROESSE, _GEWICHT, _FARBE, _KURSIV, _GRUND, _GROSS, _TIEF, _HOCH)
_ZEICHEN, _FORMAT, _WORT, _ZEILE = 0, 1, 2, 3   # TextUnit
_ANFANG, _ENDE = 0, 1   # TextPatternRangeEndpoint
ZEILEN_MAX = 120   # je Richtung
_LINK = 50005
# Bedienelemente, deren Name am Bild steht: Knopf, Kontrollfeld, Verweis, Listeneintrag, Menüeintrag, Auswahlknopf, Reiter, Text, Baumeintrag, Gruppe, Zelle, Hinweis, Spaltenkopf, Titelleiste
_WERT = 50004   # Eingabefeld ohne Textmuster (Spalten im Explorer): der Text ist sein Wert
_ZEILEN = frozenset((50007, 50024, 50026, 50029, 50037))   # enthalten weitere Texte (Spalten): nur der gefundene Text ist erledigt
_BESCHRIFTET = frozenset((_WERT, 50000, 50002, _LINK, 50007, 50011, 50013, 50019, 50020, 50024, 50026, 50029, 50022, 50031, 50035, 50037))   # 50031: Spaltenkopf und Ordner in der Adresse des Explorers (29.12.2026)
_BLATT = frozenset((50000, 50002, _LINK, 50013, 50020))   # Knopf, Kästchen, Verweis, Beschriftung: enthalten nichts anderes, eine Frage genügt (auch wenn die Schrift nicht erkannt wird)
_OBEN = frozenset((50026, 50037))   # Gruppe, Titelleiste: der Name steht in der obersten Zeile


_ordner = ""   # Ordner des Programms unter der Lupe: Windows Terminal bringt seine Schriftart selbst mit


def programmOrdner(ordner: str) -> None:
	"""Neues Programm unter der Lupe: seine eigenen Schriftdateien gelten mit."""
	global _ordner
	if ordner != _ordner:
		_ordner = ordner
		_office.clear()
		_fest.clear()


_office = set()   # Schriftarten, nach denen im Ordner von Office schon gesucht wurde


def officeSchrift(art: str) -> None:
	"""Office lädt seine Hausschriften (Aptos) nur für sich selbst; für das Messen der Breite macht NVDA sie sich ebenso bekannt (nur im eigenen Prozess)."""
	if art in _office:
		return
	_office.add(art)
	if not art or art[0] == "." or any(z in art for z in '\\/:*?"<>|[]'):
		return
	ordner = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Microsoft", "FontCache", "4", "CloudFonts", art)
	dateien = glob.glob(os.path.join(glob.escape(ordner), "*.ttf"))
	if not dateien and _ordner:
		dateien = glob.glob(os.path.join(glob.escape(_ordner), art.replace(" ", "") + "*.ttf"))
	g = ctypes.WinDLL("gdi32")
	for datei in dateien:
		g.AddFontResourceExW(ctypes.c_wchar_p(datei), 0x10, None)   # FR_PRIVATE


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


_fest = {}


def festbreit(art: str) -> bool:
	"""Schrift mit fester Zeichenbreite (Terminal)?"""
	if art not in _fest:
		_fest[art] = naturBreite(art, 400, False, "iiii") == naturBreite(art, 400, False, "MMMM") > 0
	return _fest[art]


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

	def lage(self):
		return self._l._lage(self.bereich)


class _Rat:
	"""Ein Bedienelement als Anker, dessen Schrift am Bild erkannt wurde (ratschrift)."""

	def __init__(self, ding, format_, text, name) -> None:
		self._d, self._f, self._t, self._n = ding, format_, text, name

	def text(self, _a, _b):
		return self._t if _name(self._d) == self._n else ""

	def attributes(self, _p):
		return 0, 0, self._f

	def lage(self):
		r = self._d.CurrentBoundingRectangle
		return (r.left, r.top, r.right, r.bottom) if r.right > r.left and r.bottom > r.top else None


def schnittNachGroesse(art: str, punkt: float) -> str:
	"""Windows 11 nennt seine Hausschrift "Segoe UI Variable"; zeichnen lässt sie sich nur unter dem Namen des Schnitts, den Windows nach der Größe wählt (26.12.2026)."""
	return art + (" Small" if punkt < 9.5 else " Text" if punkt <= 16 else " Display") if art == "Segoe UI Variable" else art


def _name(ding):
	return ding.GetCurrentPropertyValue(30045) if ding.CurrentControlType == _WERT else ding.CurrentName   # UIA_ValueValuePropertyId


def kurzformen(name) -> list:
	"""Der Name und, falls ein Zusatz in Klammern folgt, der Name ohne ihn: "Bilder (angeheftet)" steht nur als "Bilder" da."""
	kurz = name.rpartition(" (")[0] if name.endswith(")") else ""
	return [name, kurz] if len(kurz) >= 2 else [name]


def beschriftung(name) -> str:
	"""Name eines Bedienelements, wie er am Bild stehen kann; leer, wenn er zu lang ist."""
	name = " ".join((name or "").split())
	return name if 2 <= len(name) <= 120 and webschrift.OBJEKT not in name else ""


def zellenBleiben(zellen, mitten) -> list:
	"""Gelesene Zellen, in denen noch eine unveränderte Zeile steht; die anderen werden neu befragt (Text geändert, gescrollt)."""
	return [z for z in zellen if any(z[0] <= x < z[2] and z[1] <= y < z[3] for x, y in mitten)]


_OHNE_LEISTE = frozenset(("CabinetWClass", "ApplicationFrameWindow", "Notepad", "Shell_TrayWnd"))   # hier gibt es kein Menüband von Office (_leiste) und keine tief verschachtelten Texte


def _fensterKlasse(x: int, y: int) -> str:
	name = ctypes.create_unicode_buffer(64)
	ctypes.WinDLL("user32").GetClassNameW(ctypes.c_void_p(webschrift.fensterAn(x, y)), name, 64)
	return name.value


def _bildschirmRand(r) -> tuple[int, int, int, int]:
	"""Rand des Bildschirms, auf dem das Rechteck (überwiegend) liegt."""
	info = (ctypes.c_long * 10)(40)
	u = ctypes.WinDLL("user32")
	u.MonitorFromRect.restype = ctypes.c_void_p
	m = u.MonitorFromRect(ctypes.byref(ctypes.wintypes.RECT(r.left, r.top, r.right, r.bottom)), 2)
	return tuple(info[1:5]) if u.GetMonitorInfoW(ctypes.c_void_p(m), ctypes.byref(info)) else (r.left, r.top, r.right, r.bottom)


def doppelt(zeilen, neu) -> bool:
	"""Steht derselbe Text schon an dieser Stelle? Knopf und Textstück darin melden ihn mit etwas anderen Rechtecken: sonst läge er zweimal übereinander (29.12.2026)."""
	x, y = (neu[0][0] + neu[0][2]) // 2, (neu[0][1] + neu[0][3]) // 2
	return any(t == neu[1] and r != neu[0] and r[0] <= x < r[2] and r[1] <= y < r[3] for r, t, _f in zeilen)


def einzeilig(breite: int, hoehe: int, natur: float, px: float) -> bool:
	"""Ist das Rechteck genau eine Zeile Text dieser Breite?"""
	return natur > 0 and 0.95 <= breite / natur <= 1.06 and px <= hoehe <= 1.8 * px


def passtHinein(texte, breite: int, dpi: int) -> list:
	"""Texte, die in 8 Punkt noch in diese Breite passen. Symbole nennen einen langen Namen ("Ausschneiden"), zeigen aber keinen Text: dort nicht suchen (29.12.2026)."""
	return [t for t in texte if ratschrift.mass("Segoe UI", 100, 400, t)[0] / 100.0 * 8 * dpi / 72 * 0.8 <= breite]


_funde: dict = {}   # (Text, Größe, Bild) -> [(Text, Fund)]; für alle Leser: ein neues Fenster fängt nicht von vorn an


def amBild(leser, name, zeilen, r, oben: bool = False) -> list:
	"""Bekannter Text in einem bekannten Rechteck: Schriftart am Bild erkennen. Liefert [(Lage, Text, Format)]; leer = nicht erkannt (Pixelbild bleibt)."""
	# Am Bildschirmrand abschneiden, nie am Rand der Ansicht: sonst sieht dieselbe Beschriftung bei jeder Mausbewegung anders aus und wird
	# jedes Mal neu bestimmt (26.12.2026: 15 % eines Kerns)
	s = _bildschirmRand(r)
	l, o, rechts, u = max(r.left, s[0]), r.top, min(r.right, s[2]), r.bottom
	if oben:
		u = min(u, o + 40 * leser.dpi // 96)
	b, h = rechts - l, u - o
	if b < 8 or h < 8 or h > ratschrift.HOEHE_MAX or b * h > ratschrift.FLAECHE_MAX:
		return []
	formen = [f for f in (passtHinein(kurzformen(t), b, leser.dpi) for t in zeilen) if f]
	if not formen:
		return []
	jetzt = time.monotonic()
	if leser.fehlschlaege and jetzt - leser.fehlSeit > 1.0:   # jede Sekunde ein gründlicher Versuch mehr: sonst blieb nach acht Symbolen auch lesbarer Text ungesucht (29.12.2026)
		leser.fehlschlaege, leser.fehlSeit = max(0, min(8, leser.fehlschlaege) - int(jetzt - leser.fehlSeit)), jetzt
	breit = leser.fehlschlaege < 8
	merk = (name, r.right - r.left, r.bottom - r.top)
	if leser.ratlos.get(merk, 0) >= 2:
		return []
	daten = webschrift.bildschirm(l, o, b, h)
	kennung = (name, b, h, hash(daten)) if daten else None   # dasselbe Bild mit demselben Text: das Ergebnis ist schon bekannt
	funde = _funde.get(kennung)
	if funde is None:
		bild = ratschrift.deckung(daten, b, h) if daten else None
		funde = []
		for auswahl in formen if bild else ():   # Hinweise haben mehrere Zeilen
			for form in auswahl:
				fund = ratschrift.finde(form, bild, leser.dpi, breit)
				if fund:
					funde.append((form, fund))
					break
		if funde:
			if len(_funde) > 400:
				_funde.clear()
			_funde[kennung] = funde
	if not funde:
		if len(leser.ratlos) > 500:
			leser.ratlos.clear()
		if breit:   # nur nach gründlicher Suche aufgeben
			leser.ratlos[merk] = leser.ratlos.get(merk, 0) + 1
			leser.fehlSeit = jetzt
			leser.fehlschlaege += 1
		return []
	leser.fehlschlaege = 0
	return [((l + x0, o + y0, l + x1, o + y1), form, {"font-family": fam, "font-size": "%.2fpt" % (px * 72.0 / leser.dpi), "font-weight": str(dicke), "erkannt": "1"})
		for form, (_wert, fam, px, dicke, (x0, y0, x1, y1)) in funde]


class UiaLeser(webschrift.Leser):
	def __init__(self, ausschnitt, dpi: int = 96) -> None:
		import UIAHandler
		from comInterfaces import UIAutomationClient
		self._u = UIAutomationClient
		self._client = UIAHandler.handler.clientObject
		self._gemischt = self._client.ReservedMixedAttributeValue
		self._h = _Format
		self.dpi = dpi
		self._innenFrage = None
		self.symbole = {}   # Rechteck -> Aussehen: Knöpfe und Symbole, an denen kein lesbarer Text gefunden wurde
		self._massstaebe = []   # gemessene Größe / gemeldete Größe (Word meldet Punkte ohne seinen eigenen Zoom)
		self.zellen = []   # Rechtecke fertig gelesener Tabellenzellen
		self._xaml = False   # Fenster in der Bauart von Windows 11: dort sind Grautöne durchsichtiges Schwarz oder Weiß, gemeldet wird nur Schwarz oder Weiß (26.12.2026)
		self._zelle = False   # Tabellenzelle (Excel): das Rechteck passt nicht zur Schrift
		self._grund(ausschnitt)
		self.mitteZuerst = True

	def nachfuehren(self, gerollt: bool = True) -> None:
		vorher = {z[0] for z in self.zeilen}
		super().nachfuehren(gerollt)
		mitten = [((r[0] + r[2]) // 2, (r[1] + r[3]) // 2) for r, _t, _f in self.zeilen if r in vorher]
		self.zellen = zellenBleiben(self.zellen, mitten)
		self.flaechen += self.zellen

	def _rechteck(self, t, _i):
		self.aufrufe += 1
		return t.lage()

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
		if art and punkt is None and festbreit(art):
			punkt = 0.0   # Windows Terminal nennt keine Größe; bei fester Zeichenbreite folgt sie genau aus der Breite der Zeile (26.12.2026)
		if not art or punkt is None or punkt < 0 or (not punkt and not festbreit(art)) or gross or tief or hoch:   # Kapitälchen, Hoch- und Tiefgestelltes: Größe und Lage stehen nicht in den Angaben
			return {}
		f = {"font-family": schnittNachGroesse(str(art), float(punkt)), "roh-pt": round(float(punkt), 2), "font-weight": str(int(dicke or 400))}
		if isinstance(farbe, int) and farbe >= 0 and not (self._xaml and farbe & 0xFFFFFF in (0, 0xFFFFFF)):   # negativ = automatische Farbe: die Maschine bestimmt sie am Bild
			f["color"] = "rgb(%d, %d, %d)" % (farbe & 255, farbe >> 8 & 255, farbe >> 16 & 255)
		if kursiv:
			f["font-style"] = "italic"
		return f

	def _groesse(self, f, text, breite) -> str:
		"""Schriftgröße in Punkt, wie sie am Bild steht."""
		pt = f["roh-pt"]
		if not pt:
			natur = naturBreite(*webschrift.schriftart(f["font-family"], int(f["font-weight"])), "font-style" in f, text)
			return "%.2fpt" % (breite * 7200.0 / natur / self.dpi if natur > 0 else 0.0)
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
		knapp = round(f["roh-pt"] * self.dpi / 72.0 * 1.33) - (lage[3] - lage[1])
		if knapp >= 2 and f["roh-pt"] and lage[2] - lage[0] > 0:   # das Browserfeld nennt nur die Schriftgröße als Höhe: Unterstreichung und Unterlängen lägen außerhalb (26.12.2026)
			lage = (lage[0], lage[1] - knapp // 2, lage[2], lage[3] + knapp - knapp // 2)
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
		f = self.format(zeile)
		if f and ("color" in f or not self._geteilt(zeile)):   # die ganze Zeile hat ein Format
			self._stueck(zeile)
			return
		# gemischt: an Formatgrenzen teilen
		stelle = zeile.Clone()
		stelle.MoveEndpointByRange(_ENDE, stelle, _ANFANG)
		einheit = _FORMAT
		for _i in range(60):
			teil = stelle.Clone()
			teil.ExpandToEnclosingUnit(einheit)
			if teil.CompareEndpoints(_ANFANG, stelle, _ANFANG) != 0:
				teil.MoveEndpointByRange(_ANFANG, stelle, _ANFANG)
			if teil.CompareEndpoints(_ENDE, zeile, _ENDE) > 0:
				teil.MoveEndpointByRange(_ENDE, zeile, _ENDE)
			self.aufrufe += 6
			if teil.CompareEndpoints(_ENDE, stelle, _ANFANG) <= 0:
				if einheit == _WORT:
					teil = stelle.Clone()   # ein Zeichen weiter
					if teil.MoveEndpointByUnit(_ENDE, _ZEICHEN, 1) == 0:
						return
				else:   # das Browserfeld in Programmen bleibt vor einem Verweis stehen: Wort für Wort weiter (26.12.2026)
					einheit = _WORT
					continue
			self._stueck(teil)
			stelle.MoveEndpointByRange(_ANFANG, teil, _ENDE)
			stelle.MoveEndpointByRange(_ENDE, teil, _ENDE)
			if stelle.CompareEndpoints(_ANFANG, zeile, _ENDE) >= 0:
				return

	def _geteilt(self, zeile) -> bool:
		"""Ohne Angabe zur Farbe: beginnt in der Zeile ein anderes Format? Das Browserfeld in Programmen meldet eine Zeile mit Verweis sonst als ein Stück (26.12.2026)."""
		self.aufrufe += 3
		try:
			teil = zeile.Clone()
			teil.MoveEndpointByRange(_ENDE, teil, _ANFANG)
			teil.ExpandToEnclosingUnit(_FORMAT)
			return teil.CompareEndpoints(_ENDE, zeile, _ENDE) < 0 < teil.CompareEndpoints(_ENDE, zeile, _ANFANG)
		except Exception:
			return False

	def _beschriftet(self, ding, r) -> bool:
		"""Knopf, Beschriftung, Menüeintrag ...: Text und Lage nennt das Programm, die Schriftart wird am Bild erkannt (26.12.2026)."""
		self.aufrufe += 2
		art = ding.CurrentControlType
		name = (_name(ding) or "") if art in _BESCHRIFTET else ""
		zeilen = [t for t in (beschriftung(z) for z in name.splitlines()[:6]) if t]
		if not zeilen:
			return False
		if self._innen(ding):
			return True
		funde = amBild(self, name, zeilen, r, art in _OBEN)
		for lage, form, f in funde:
			self.flaechen.append(lage)
			if (lage, form) not in self.schonDa:
				self.merke((lage, form, f), (_Rat(ding, f, form, name), 0, (r.left, r.top, r.right, r.bottom), (lage, form)))
		return bool(funde)

	def _bildNeu(self) -> None:
		"""Symbole ohne Text, die noch genauso aussehen, nicht wieder befragen: das waren im Explorer über 300 Fragen je Durchgang (29.12.2026)."""
		for r, bild in list(self.symbole.items()):
			neu = self._flaechenBild(r)
			if neu == bild:
				if r not in self.flaechen:
					self.flaechen.append(r)
			elif neu is not None:
				del self.symbole[r]

	def merke(self, zeile, anker) -> None:
		if not doppelt(self.zeilen, zeile):
			super().merke(zeile, anker)

	def _innen(self, ding) -> bool:
		"""Knöpfe, Reiter und Ähnliches in der Bauart von Windows 11: das Textstück darin nennt Schriftart, Größe und Dicke genau - am Bild müsste man sie raten
		(Reiter und Adresse im Explorer, 29.12.2026)."""
		self.aufrufe += 1
		if ding.CurrentFrameworkId != "XAML":
			return False
		if self._innenFrage is None:
			c = self._client.CreateCacheRequest()
			c.AddProperty(30005)   # Name
			c.AddProperty(30001)   # Rechteck
			c.TreeFilter = self._client.RawViewCondition
			self._innenFrage = (self._client.CreatePropertyCondition(30003, 50020), c)
		self.aufrufe += 1
		alle = ding.FindAllBuildCache(5, *self._innenFrage)   # das Element selbst und alles darin
		vorher = len(self.zeilen)
		for i in range(min(12, alle.Length)):
			el = alle.GetElement(i)
			name, r = el.CachedName or "", el.CachedBoundingRectangle
			lage = (r.left, r.top, r.right, r.bottom)
			if not beschriftung(name) or r.right <= r.left or not webschrift._trifft(lage, self.ausschnitt):
				continue
			self.aufrufe += 2
			muster = el.GetCurrentPattern(10014)
			if not muster:
				continue
			bereich = muster.QueryInterface(self._u.IUIAutomationTextPattern).DocumentRange
			zahl, self._xaml = len(self.zeilen), True
			self._stueck(bereich)
			if len(self.zeilen) > zahl:
				continue
			f = self.format(bereich)   # Schrift ja, aber kein Text (Ordner in der Adresse): Name und Rechteck nehmen
			if not f or (lage, name) in self.schonDa:
				continue
			px = f["roh-pt"] * self.dpi / 96.0   # hier gemeldet in Pixeln für 96 dpi
			natur = naturBreite(*webschrift.schriftart(f["font-family"], int(f["font-weight"])), "font-style" in f, name) * px / 100.0
			if einzeilig(r.right - r.left, r.bottom - r.top, natur, px):
				f = dict(f, **{"font-size": "%.2fpt" % (px * 72.0 / self.dpi)})
				self.flaechen.append(lage)
				self.merke((lage, name, f), (_Rat(el, f, name, name), 0, lage, (lage, name)))
		return len(self.zeilen) > vorher

	def _textmuster(self, ding, stufen: int = 6):
		"""Textmuster des Elements oder des nächsten Vorfahren, der eines hat."""
		gang = self._client.RawViewWalker
		for _i in range(stufen):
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
			if ding.CurrentControlType == 50024:   # Zeile im Ordnerbaum, schon behandelt: nicht jede Stelle ihres farbigen Grunds einzeln fragen (29.12.2026)
				r = ding.CurrentBoundingRectangle
				if r.bottom - r.top <= 64 * self.dpi // 96:
					self.flaechen.append((r.left, r.top, r.right, r.bottom))
			return
		schlicht = _fensterKlasse(x, y) in _OHNE_LEISTE
		besitzer, muster = self._textmuster(ding, 2 if schlicht else 6)
		if muster is None:
			self.objekte.add(nr)
			leiste = None if schlicht else self._leiste(ding)
			if leiste:
				self.flaechen.append(leiste)
				return
			r = ding.CurrentBoundingRectangle
			erkannt = self._beschriftet(ding, r)
			art = ding.CurrentControlType
			if art in _BLATT or art not in _ZEILEN and (r.right - r.left) * (r.bottom - r.top) < 40000:   # Beschriftung, Symbol, Schaltfläche ohne Textmuster: nicht weiter befragen
				lage = (r.left, r.top, r.right, r.bottom)
				self.flaechen.append(lage)
				bild = None if erkannt else self._flaechenBild(lage)
				if bild is not None:
					if len(self.symbole) > 300:
						self.symbole.clear()
					self.symbole[lage] = bild
			return
		vorher = len(self.zeilen)
		self.aufrufe += 3
		self._xaml = self._xaml or besitzer.CurrentFrameworkId == "XAML"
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
		if len(self.zeilen) == vorher and ding.CurrentControlType == 50020 and self._innen(ding):
			return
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
	z = [((523, 137, 611, 174), "Dieser PC", {})]
	assert doppelt(z, ((523, 142, 612, 169), "Dieser PC", {})) and not doppelt(z, ((523, 200, 611, 237), "Dieser PC", {})) and not doppelt(z, ((523, 142, 612, 169), "Neu", {}))
	assert einzeilig(100, 28, 98.0, 21.0) and not einzeilig(150, 28, 98.0, 21.0) and not einzeilig(100, 56, 98.0, 21.0) and not einzeilig(5, 5, 0, 0)
	assert passtHinein(["Ausschneiden"], 60, 144) == [] and passtHinein(["Ausschneiden", "Start"], 60, 144) == ["Start"]
	assert beschriftung(" OK ") == "OK" and beschriftung("x" * 121) == beschriftung(None) == beschriftung("x") == ""
	assert schnittNachGroesse("Segoe UI Variable", 10.5) == "Segoe UI Variable Text" and schnittNachGroesse("Arial", 9) == "Arial"
	assert kurzformen("Bilder (angeheftet)") == ["Bilder (angeheftet)", "Bilder"] and kurzformen("OK") == ["OK"]
	assert festbreit("Consolas") and not festbreit("Arial")
	print("uiaschrift: alle Prüfungen bestanden")
