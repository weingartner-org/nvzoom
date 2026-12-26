# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bildschirme an EINER Stelle: Liste, Bildschirm von Punkt / Fenster, Test-Simulation mehrerer Bildschirme.
#
# Alle Stellen des Add-ons, die wissen müssen, auf welchem Bildschirm etwas liegt (Teilung, Verschieben/Springen, Einfrieren, Mitte/Merken, Systeminfo),
# fragen hier. Ist die Umgebungsvariable FREIELUPE_TEST_BILDSCHIRME gesetzt, teilt dieses Modul den Hauptbildschirm (den, der den Punkt (0,0) enthält)
# in Schein-Bildschirme - GENAU wie die Maschine (lupenmaschine.cpp: scheinParsen), damit beide dieselbe Liste sehen:
#   "N"                    N (2 bis 8) gleich breite Spalten nebeneinander          "Nh"  N Zeilen übereinander
#   "l,t,r,b;l,t,r,b;..."  Rechtecke, Koordinaten RELATIV zur linken oberen Ecke des echten Bildschirms (bis 8, je mindestens 16x16, innerhalb)
# Ungültiger Text = keine Simulation. Ohne die Variable läuft alles über die echten Windows-Funktionen wie zuvor.
# Dazu die Wahl "Vergrößern auf" (nur EIN Bildschirm): Kennung merken und wiederfinden, Anzeige-Namen, Taste "diesen Bildschirm / alle" (Abschnitt "Nur ein Bildschirm").
# Die reine Logik hat Prüfungen: python -I bildschirme.py (ohne NVDA).

import ctypes
import os
import re

UMGEBUNG = "FREIELUPE_TEST_BILDSCHIRME"
SCHEIN_MIN = 16
SCHEIN_MAX = 8


# ---------- reine Logik ----------


def scheinParsen(text: str, echt: tuple):
	"""Teile (links, oben, rechts, unten) eines echten Bildschirms laut Testtext, in Desktop-Koordinaten; [] bei ungültigem Text."""
	l0, o0, r0, u0 = echt
	b, h = r0 - l0, u0 - o0
	t = "".join(str(text or "").split())
	if not t or b <= 0 or h <= 0:
		return []
	n = 0
	i = 0
	while i < len(t) and t[i].isdigit() and t[i].isascii() and n < 1000:
		n = n * 10 + int(t[i])
		i += 1
	teile = []
	if i > 0 and (i == len(t) or (i + 1 == len(t) and t[i] in "hH")):
		if n < 2 or n > SCHEIN_MAX:
			return []
		zeilen = i < len(t)
		for k in range(n):
			if not zeilen:
				teile.append((l0 + b * k // n, o0, l0 + b * (k + 1) // n, u0))
			else:
				teile.append((l0, o0 + h * k // n, r0, o0 + h * (k + 1) // n))
	else:
		for stueck in t.split(";"):
			zahlen = stueck.split(",")
			if len(zahlen) != 4:
				return []
			try:
				if not all(z.lstrip("-").isdigit() and z.isascii() for z in zahlen):
					return []
				l, o, r, u = (int(z) for z in zahlen)
			except ValueError:
				return []
			if l < 0 or o < 0 or r > b or u > h or r - l < SCHEIN_MIN or u - o < SCHEIN_MIN:
				return []
			teile.append((l0 + l, o0 + o, l0 + r, o0 + u))
			if len(teile) > SCHEIN_MAX:
				return []
	if any(r - l < SCHEIN_MIN or u - o < SCHEIN_MIN for l, o, r, u in teile):
		return []
	return teile


def schneide(a: tuple, b: tuple):
	"""Schnittrechteck zweier Rechtecke oder None."""
	l, o, r, u = max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3])
	return (l, o, r, u) if r > l and u > o else None


def simuliere(echte: list, text: str) -> list:
	"""echte: Liste von Dicts {"rect", "arbeit", "haupt", "dpi"}. Der Hauptbildschirm (enthält 0,0; sonst der erste) wird durch die Schein-Bildschirme ersetzt
	(gleiche Stelle der Reihenfolge, wie in der Maschine). Ungültiger Text: Liste unverändert. Jedes Schein-Dict hat zusätzlich "schein" (Nummer)."""
	if not echte:
		return list(echte)
	haupt = 0
	for i, e in enumerate(echte):
		l, o, r, u = e["rect"]
		if l <= 0 < r and o <= 0 < u:
			haupt = i
			break
	teile = scheinParsen(text, echte[haupt]["rect"])
	if not teile:
		return list(echte)
	aus = []
	for i, e in enumerate(echte):
		if i != haupt:
			aus.append(e)
			continue
		for k, teil in enumerate(teile):
			arbeit = schneide(teil, e["arbeit"]) or teil
			aus.append({"rect": teil, "arbeit": arbeit, "haupt": bool(e["haupt"]) and k == 0, "dpi": e["dpi"], "schein": k, "name": f"{e.get('name', '')}#{k}"})
	return aus


def abstand2(rect: tuple, x: int, y: int) -> int:
	"""Quadrat des Abstands eines Punkts zum Rechteck (rechts/unten ausgeschlossen); 0 im Rechteck."""
	dx = max(0, rect[0] - x, x - (rect[2] - 1))
	dy = max(0, rect[1] - y, y - (rect[3] - 1))
	return dx * dx + dy * dy


def naechster(rects: list, x: int, y: int) -> int:
	"""Nummer des Rechtecks, in dem der Punkt liegt, sonst des nächstgelegenen (Gleichstand: das frühere); -1 bei leerer Liste (wie waehleBildschirm in der Maschine)."""
	beste, bester = -1, 0
	for i, r in enumerate(rects):
		d = abstand2(r, x, y)
		if beste < 0 or d < bester:
			beste, bester = i, d
	return beste


def groessterAnteil(rects: list, fenster: tuple) -> int:
	"""Nummer des Bildschirms, auf dem das Fenster die größte Fläche hat (wie MonitorFromWindow); ohne Überlappung der nächste zur Fenstermitte."""
	beste, flaeche = -1, 0
	for i, r in enumerate(rects):
		s = schneide(r, fenster)
		a = (s[2] - s[0]) * (s[3] - s[1]) if s else 0
		if a > flaeche:
			beste, flaeche = i, a
	if beste >= 0:
		return beste
	return naechster(rects, (fenster[0] + fenster[2]) // 2, (fenster[1] + fenster[3]) // 2)


# ---------- Nur ein Bildschirm vergrößern ----------
# Gemerkt wird eine Kennung "Gerätename|links,oben,rechts,unten" (Konfig-Schlüssel nurBildschirm; leer = alle Bildschirme). Beim Wiederfinden zählt zuerst Name UND Lage,
# dann der Name mit gleicher Größe (der Bildschirm wurde in der Anordnung verschoben), dann Lage und Größe (Windows hat die Geräte neu nummeriert). Ist nichts davon
# angeschlossen, gilt "alle". Mit nur einem Bildschirm gibt es nichts zu wählen: auch dann gilt "alle".

ALLE = ""


def kennung(b: dict) -> str:
	"""Kennung eines Bildschirms aus der Liste von alle()."""
	l, o, r, u = b["rect"]
	return f"{b.get('name', '')}|{l},{o},{r},{u}"


def _zerlegen(text):
	"""(Name, (links, oben, rechts, unten)) aus einer Kennung; None bei leer oder kaputt."""
	t = str(text or "")
	if "|" not in t:
		return None
	name, _sep, rest = t.rpartition("|")
	teile = rest.split(",")
	if len(teile) != 4 or not all(z.lstrip("-").isdigit() and z.isascii() for z in teile):
		return None
	l, o, r, u = (int(z) for z in teile)
	if r <= l or u <= o:
		return None
	return name, (l, o, r, u)


def _groesse(rect) -> tuple:
	return (rect[2] - rect[0], rect[3] - rect[1])


def findeKennung(liste: list, text) -> int:
	"""Nummer (Stelle in der Liste) des Bildschirms zur Kennung; -1, wenn leer, kaputt oder nicht (mehr) angeschlossen oder nur ein Bildschirm da ist."""
	z = _zerlegen(text)
	if z is None or len(liste) < 2:
		return -1
	name, rect = z
	for i, b in enumerate(liste):
		if b.get("name", "") == name and tuple(b["rect"]) == rect:
			return i
	for i, b in enumerate(liste):
		if name and b.get("name", "") == name and _groesse(b["rect"]) == _groesse(rect):
			return i
	for i, b in enumerate(liste):
		if tuple(b["rect"]) == rect:
			return i
	return -1


def nummern(liste: list) -> list:
	"""Nummer je Bildschirm für die Anzeige: die Zahl aus dem Windows-Namen (\\\\.\\DISPLAY2 = 2, wie in den Windows-Anzeigeeinstellungen), wenn jeder eine
	eigene hat; sonst 1, 2, 3 ... in der Reihenfolge der Liste (zum Beispiel bei Schein-Bildschirmen)."""
	zahlen = []
	for b in liste:
		m = re.fullmatch(r".*DISPLAY(\d+)", str(b.get("name", "")))
		zahlen.append(int(m.group(1)) if m else 0)
	if all(zahlen) and len(set(zahlen)) == len(zahlen):
		return zahlen
	return list(range(1, len(liste) + 1))


def lage(liste: list, i: int) -> str:
	"""Wo liegt der Bildschirm i im Vergleich zu allen: "links", "rechts", "oben", "unten" oder "in der Mitte"; "" bei nur einem Bildschirm."""
	if len(liste) < 2 or not 0 <= i < len(liste):
		return ""
	l = min(b["rect"][0] for b in liste)
	o = min(b["rect"][1] for b in liste)
	r = max(b["rect"][2] for b in liste)
	u = max(b["rect"][3] for b in liste)
	b = liste[i]["rect"]
	dx = ((b[0] + b[2]) - (l + r)) / 2 / max(1, r - l)  # Abstand der Mitten, als Anteil der Gesamtbreite bzw. -höhe
	dy = ((b[1] + b[3]) - (o + u)) / 2 / max(1, u - o)
	if abs(dx) < 0.05 and abs(dy) < 0.05:
		return "in der Mitte"
	if abs(dx) >= abs(dy):
		return "rechts" if dx > 0 else "links"
	return "unten" if dy > 0 else "oben"


def wahlEintraege(liste: list) -> list:
	"""Die Bildschirme für die Auswahl "nur Bildschirm N (links, 1920 x 1080)", nach Nummer geordnet: Dicts {"i" (Stelle in der Liste), "nr", "lage", "breite", "hoehe",
	"haupt", "kennung"}. Leer, wenn nur ein Bildschirm da ist (dann gibt es nur "allen Bildschirmen")."""
	if len(liste) < 2:
		return []
	nr = nummern(liste)
	eintraege = [{"i": i, "nr": nr[i], "lage": lage(liste, i), "breite": b["rect"][2] - b["rect"][0], "hoehe": b["rect"][3] - b["rect"][1],
		"haupt": bool(b.get("haupt")), "kennung": kennung(b)} for i, b in enumerate(liste)]
	return sorted(eintraege, key=lambda e: (e["nr"], e["i"]))


def wahlIndex(liste: list, text) -> int:
	"""Stelle in der Auswahlliste (0 = alle Bildschirme, 1... = die Bildschirme von wahlEintraege) für die gespeicherte Kennung."""
	i = findeKennung(liste, text)
	if i < 0:
		return 0
	for k, e in enumerate(wahlEintraege(liste)):
		if e["i"] == i:
			return k + 1
	return 0


def kennungAusWahl(liste: list, index: int) -> str:
	"""Kennung zur Stelle in der Auswahlliste (0 oder ungültig = alle)."""
	e = wahlEintraege(liste)
	return e[index - 1]["kennung"] if 1 <= index <= len(e) else ALLE


def nurRechteck(liste: list, text):
	"""Das Rechteck, das an die Maschine geht (nur dieser Bildschirm), oder None für alle Bildschirme."""
	i = findeKennung(liste, text)
	return tuple(liste[i]["rect"]) if i >= 0 else None


def ausserhalb(liste: list, text, x: int, y: int) -> bool:
	"""True, wenn nur ein Bildschirm vergrößert wird und der Punkt auf einem anderen liegt."""
	i = findeKennung(liste, text)
	return i >= 0 and naechster([b["rect"] for b in liste], int(x), int(y)) != i


def umschalten(liste: list, text, x: int, y: int):
	"""Taste "diesen Bildschirm vergrößern / alle": (Art, neue Kennung, Nummer). Art "ein" = nur ein Bildschirm angeschlossen (nichts ändert sich), "alle" = jetzt wieder alle
	(der Bildschirm unter dem Punkt war schon der gewählte), "einer" = nur der Bildschirm unter dem Punkt (x, y; die Maus), mit seiner Nummer."""
	if len(liste) < 2:
		return "ein", ALLE, 0
	i = naechster([b["rect"] for b in liste], int(x), int(y))
	if i < 0:
		return "ein", ALLE, 0
	if findeKennung(liste, text) == i:
		return "alle", ALLE, 0
	return "einer", kennung(liste[i]), nummern(liste)[i]


def hinueber(liste: list, text, fenster: tuple):
	"""Taste "Programm auf den anderen Bildschirm": (von, nach, zurueck) als Nummern in der Liste, oder None bei nur einem Bildschirm.
	Liegt das Fenster schon auf dem Bildschirm, der nicht vergrößert wird, kommt es zurück auf den vergrößerten; sonst geht es auf den nächsten."""
	if len(liste) < 2:
		return None
	von = groessterAnteil([b["rect"] for b in liste], fenster)
	if von < 0:
		return None
	gewaehlt = findeKennung(liste, text)
	if gewaehlt >= 0 and gewaehlt != von:
		return von, gewaehlt, True
	return von, (von + 1) % len(liste), False


def mitteAuf(arbeit: tuple, breite: int, hoehe: int) -> tuple:
	"""Lage (x, y, breite, hoehe) in der Mitte des Arbeitsbereichs, höchstens so groß wie er."""
	l, o, r, u = arbeit
	b, h = min(int(breite), r - l), min(int(hoehe), u - o)
	return l + (r - l - b) // 2, o + (u - o - h) // 2, b, h


# ---------- Windows ----------

_api = None


class _RECT(ctypes.Structure):
	_fields_ = [("links", ctypes.c_long), ("oben", ctypes.c_long), ("rechts", ctypes.c_long), ("unten", ctypes.c_long)]


class _POINT(ctypes.Structure):
	_fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]


class _MONITORINFO(ctypes.Structure):
	_fields_ = [("cbSize", ctypes.c_ulong), ("rcMonitor", _RECT), ("rcWork", _RECT), ("dwFlags", ctypes.c_ulong), ("name", ctypes.c_wchar * 32)]  # wie MONITORINFOEXW (mit Gerätename)


def _winapi():
	global _api
	if _api is None:
		u = ctypes.WinDLL("user32")  # eigene Instanz: die Prototypen hier stören die anderer Module nicht
		proc = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(_RECT), ctypes.c_void_p)
		u.EnumDisplayMonitors.argtypes = [ctypes.c_void_p, ctypes.c_void_p, proc, ctypes.c_void_p]
		u.EnumDisplayMonitors.restype = ctypes.c_int
		u.GetMonitorInfoW.argtypes = [ctypes.c_void_p, ctypes.POINTER(_MONITORINFO)]
		u.GetMonitorInfoW.restype = ctypes.c_int
		u.MonitorFromPoint.argtypes = [_POINT, ctypes.c_ulong]
		u.MonitorFromPoint.restype = ctypes.c_void_p
		u.MonitorFromWindow.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
		u.MonitorFromWindow.restype = ctypes.c_void_p
		u.GetWindowRect.argtypes = [ctypes.c_void_p, ctypes.POINTER(_RECT)]
		u.GetWindowRect.restype = ctypes.c_int
		_api = (u, proc)
	return _api


def testText() -> str:
	"""Der Text der Umgebungsvariablen (leer = keine Simulation)."""
	return os.environ.get(UMGEBUNG, "").strip()


def echteBildschirme() -> list:
	"""Die echten Bildschirme in Windows-Reihenfolge: Dicts {"rect", "arbeit", "haupt", "dpi" (Prozent), "name" (Gerätename, z. B. \\\\.\\DISPLAY1)}."""
	u, proc = _winapi()
	liste: list = []

	def beiBildschirm(hmon, _hdc, _rect, _daten):
		info = _MONITORINFO()
		info.cbSize = ctypes.sizeof(info)
		if not u.GetMonitorInfoW(hmon, ctypes.byref(info)):
			return 1
		skala = 100
		try:
			dx, dy = ctypes.c_uint(), ctypes.c_uint()
			if ctypes.WinDLL("shcore").GetDpiForMonitor(ctypes.c_void_p(hmon), 0, ctypes.byref(dx), ctypes.byref(dy)) == 0 and dx.value:
				skala = int(round(dx.value * 100 / 96))
		except Exception:
			pass
		m, w = info.rcMonitor, info.rcWork
		liste.append({"rect": (m.links, m.oben, m.rechts, m.unten), "arbeit": (w.links, w.oben, w.rechts, w.unten), "haupt": bool(info.dwFlags & 1), "dpi": skala, "name": info.name})
		return 1

	u.EnumDisplayMonitors(None, None, proc(beiBildschirm), 0)
	return liste


def alle() -> list:
	"""Alle Bildschirme (mit Test-Simulation, falls die Umgebungsvariable gesetzt ist)."""
	echte = echteBildschirme()
	t = testText()
	return simuliere(echte, t) if t else echte


def simuliert() -> bool:
	return bool(testText()) and any("schein" in b for b in alle())


def _echterVon(hole):
	"""(Bildschirm, Arbeitsbereich) des Windows-Bildschirms, den hole(user32) liefert (MONITOR_DEFAULTTONEAREST); None, wenn nicht lesbar."""
	u, _proc = _winapi()
	mon = hole(u)
	info = _MONITORINFO()
	info.cbSize = ctypes.sizeof(info)
	if not mon or not u.GetMonitorInfoW(mon, ctypes.byref(info)):
		return None
	m, w = info.rcMonitor, info.rcWork
	return (m.links, m.oben, m.rechts, m.unten), (w.links, w.oben, w.rechts, w.unten)


def vonPunkt(x: int, y: int):
	"""(Bildschirm, Arbeitsbereich) am Punkt (Desktop-Pixel), je (links, oben, rechts, unten); nächster Bildschirm, wenn der Punkt außerhalb liegt. None, wenn nichts lesbar."""
	if not testText():  # ohne Simulation wie immer: Windows entscheidet
		return _echterVon(lambda u: u.MonitorFromPoint(_POINT(int(x), int(y)), 2))
	liste = alle()
	i = naechster([b["rect"] for b in liste], int(x), int(y))
	if i < 0:
		return None
	return liste[i]["rect"], liste[i]["arbeit"]


def vonFenster(hwnd):
	"""(Bildschirm, Arbeitsbereich) des Fensters (größte Überlappung); None, wenn nichts lesbar."""
	if not testText():
		return _echterVon(lambda u: u.MonitorFromWindow(hwnd, 2))
	u, _proc = _winapi()
	r = _RECT()
	if not hwnd or not u.GetWindowRect(hwnd, ctypes.byref(r)):
		return None
	liste = alle()
	i = groessterAnteil([b["rect"] for b in liste], (r.links, r.oben, r.rechts, r.unten))
	if i < 0:
		return None
	return liste[i]["rect"], liste[i]["arbeit"]


def listeFuerAnzeige() -> list:
	"""[(links, oben, rechts, unten, Skalierung in Prozent)] für die Systeminfo."""
	return [(b["rect"][0], b["rect"][1], b["rect"][2], b["rect"][3], b["dpi"]) for b in alle()]


def beschreibung() -> list:
	"""Für den Testhelfer: je Bildschirm {"nr", "rect", "arbeit", "haupt", "dpi", "schein"}."""
	return [{"nr": i, "rect": list(b["rect"]), "arbeit": list(b["arbeit"]), "haupt": b["haupt"], "dpi": b["dpi"], "schein": b.get("schein", -1), "name": b.get("name", "")} for i, b in enumerate(alle())]


# ---------- Prüfungen ----------

if __name__ == "__main__":
	hb = (0, 0, 1280, 803)
	zwei = [{"rect": (0, 0, 1920, 1080), "name": "A"}, {"rect": (1920, 0, 3200, 1024), "name": "B"}]
	assert hinueber(zwei[:1], "", (0, 0, 500, 500)) is None
	assert hinueber(zwei, "", (0, 0, 500, 500)) == (0, 1, False) and hinueber(zwei, "", (2000, 0, 2500, 500)) == (1, 0, False)
	assert hinueber(zwei, kennung(zwei[0]), (2000, 0, 2500, 500)) == (1, 0, True)   # liegt auf dem unvergrößerten: zurückholen
	assert hinueber(zwei, kennung(zwei[0]), (10, 10, 500, 500)) == (0, 1, False)
	assert mitteAuf((1920, 0, 3200, 984), 640, 480) == (2240, 252, 640, 480) and mitteAuf((0, 0, 800, 600), 2000, 100) == (0, 250, 800, 100)
	assert scheinParsen("2", hb) == [(0, 0, 640, 803), (640, 0, 1280, 803)]
	assert scheinParsen("2h", hb) == [(0, 0, 1280, 401), (0, 401, 1280, 803)]
	assert scheinParsen("3", (100, 50, 400, 350)) == [(100, 50, 200, 350), (200, 50, 300, 350), (300, 50, 400, 350)]
	assert scheinParsen("0,0,300,803;300, 0, 1280, 400", hb) == [(0, 0, 300, 803), (300, 0, 1280, 400)]
	assert scheinParsen("0,0,300,300", (1000, 500, 2000, 1500)) == [(1000, 500, 1300, 800)]
	for schlecht in ["", "1", "9", "0", "abc", "2x", "0,0,10,10", "0,0,2000,100", "0,0,640", "0,0,640,803;", ";0,0,640,803", "-5,0,640,803", "0,0,640,803,1", "0,0,640,803x", "2hh"]:
		assert scheinParsen(schlecht, hb) == [], schlecht
	assert scheinParsen("0,0,100,100;" * 8 + "0,0,100,100", hb) == []
	assert scheinParsen("2", (0, 0, 0, 0)) == []
	assert scheinParsen("2", hb) != scheinParsen("2h", hb)  # Gegenprobe
	echte = [
		{"rect": (-1920, 0, 0, 1080), "arbeit": (-1920, 0, 0, 1080), "haupt": False, "dpi": 100},
		{"rect": (0, 0, 2560, 1440), "arbeit": (0, 0, 2560, 1400), "haupt": True, "dpi": 150},
		{"rect": (2560, 0, 4480, 1080), "arbeit": (2560, 0, 4480, 1080), "haupt": False, "dpi": 100},
	]
	s = simuliere(echte, "2")
	assert len(s) == 4 and s[0] is echte[0] and s[3] is echte[2]
	assert s[1]["rect"] == (0, 0, 1280, 1440) and s[2]["rect"] == (1280, 0, 2560, 1440) and s[1]["schein"] == 0 and s[2]["schein"] == 1
	assert s[1]["arbeit"] == (0, 0, 1280, 1400) and s[2]["arbeit"] == (1280, 0, 2560, 1400)  # Arbeitsbereich: Schnitt mit dem echten
	assert s[1]["haupt"] and not s[2]["haupt"] and s[2]["dpi"] == 150
	assert simuliere(echte, "kaputt") == echte and simuliere([], "2") == []  # Gegenprobe
	rects = [b["rect"] for b in s]
	assert naechster(rects, 100, 5) == 1 and naechster(rects, 1279, 5) == 1 and naechster(rects, 1280, 5) == 2 and naechster(rects, -1, 5) == 0 and naechster(rects, 2560, 5) == 3
	assert naechster(rects, -5000, 500) == 0 and naechster(rects, 9000, 500) == 3 and naechster([], 1, 1) == -1
	assert naechster([(0, 0, 1000, 1000), (1200, 0, 2200, 1000)], 1100, 500) == 1 and naechster([(0, 0, 1000, 1000), (1200, 0, 2200, 1000)], 1050, 500) == 0
	assert groessterAnteil(rects, (1200, 100, 1400, 300)) == 2 and groessterAnteil(rects, (1100, 100, 1300, 300)) == 1
	assert groessterAnteil(rects, (1270, 100, 1400, 300)) == 2 and groessterAnteil(rects, (1100, 100, 1300, 300)) != 2
	assert groessterAnteil(rects, (-100, 100, 100, 300)) in (0, 1) and groessterAnteil(rects, (9000, 0, 9100, 50)) == 3  # ganz außerhalb: nächster
	# Nur ein Bildschirm
	zwei = [
		{"rect": (0, 0, 1920, 1080), "arbeit": (0, 0, 1920, 1040), "haupt": True, "dpi": 100, "name": "\\\\.\\DISPLAY1"},
		{"rect": (1920, 0, 3840, 1080), "arbeit": (1920, 0, 3840, 1080), "haupt": False, "dpi": 100, "name": "\\\\.\\DISPLAY2"},
	]
	k1, k2 = kennung(zwei[0]), kennung(zwei[1])
	assert k1 == "\\\\.\\DISPLAY1|0,0,1920,1080" and _zerlegen(k2) == ("\\\\.\\DISPLAY2", (1920, 0, 3840, 1080))
	assert findeKennung(zwei, k1) == 0 and findeKennung(zwei, k2) == 1 and findeKennung(zwei, ALLE) == -1 and findeKennung(zwei, "kaputt") == -1
	for schlecht in ["|", "x|1,2,3", "x|0,0,0,0", "x|a,b,c,d", "x|0,0,10,10,5", "x|10,0,5,5"]:
		assert findeKennung(zwei, schlecht) == -1, schlecht
	assert findeKennung(zwei[:1], k1) == -1 and findeKennung([], k1) == -1  # nur ein Bildschirm: nichts zu wählen
	# Gegenprobe: abgesteckt (kein Name und keine Lage passt) = nicht gefunden
	assert findeKennung(zwei, "\\\\.\\DISPLAY3|3840,0,5760,1080") == -1
	# Anordnung geändert (gleicher Name, gleiche Größe, andere Lage): derselbe Bildschirm; andere Größe: nicht
	assert findeKennung(zwei, "\\\\.\\DISPLAY2|-1920,0,0,1080") == 1 and findeKennung(zwei, "\\\\.\\DISPLAY2|1920,0,3840,1200") == -1
	# Windows hat neu nummeriert (anderer Name, gleiche Lage und Größe): derselbe Platz
	assert findeKennung(zwei, "\\\\.\\DISPLAY7|1920,0,3840,1080") == 1
	assert nummern(zwei) == [1, 2] and nummern([{"name": "\\\\.\\DISPLAY2"}, {"name": "\\\\.\\DISPLAY1"}]) == [2, 1]
	assert nummern([{"name": "\\\\.\\DISPLAY1#0"}, {"name": "\\\\.\\DISPLAY1#1"}]) == [1, 2] and nummern([{"name": ""}, {"name": "x"}, {}]) == [1, 2, 3]  # doppelt oder fehlend: Zählung
	assert lage(zwei, 0) == "links" and lage(zwei, 1) == "rechts" and lage(zwei[:1], 0) == "" and lage(zwei, 5) == ""
	stapel = [dict(zwei[0], name="a"), {"rect": (0, 1080, 1920, 2160), "arbeit": (0, 1080, 1920, 2160), "haupt": False, "dpi": 100, "name": "b"}]
	assert lage(stapel, 0) == "oben" and lage(stapel, 1) == "unten"
	reihe = [{"rect": (i * 1000, 0, i * 1000 + 1000, 800), "name": f"\\\\.\\DISPLAY{i + 1}"} for i in range(3)]
	assert [lage(reihe, i) for i in range(3)] == ["links", "in der Mitte", "rechts"]
	e = wahlEintraege([zwei[1], zwei[0]])  # Windows-Reihenfolge ist nicht die Nummernfolge: Anzeige nach Nummer geordnet
	assert [x["nr"] for x in e] == [1, 2] and e[0]["i"] == 1 and e[0]["lage"] == "links" and (e[0]["breite"], e[0]["hoehe"]) == (1920, 1080) and e[0]["haupt"]
	assert wahlEintraege(zwei[:1]) == [] and wahlEintraege([]) == []
	assert wahlIndex(zwei, ALLE) == 0 and wahlIndex(zwei, k1) == 1 and wahlIndex(zwei, k2) == 2 and wahlIndex(zwei[:1], k1) == 0
	assert kennungAusWahl(zwei, 0) == ALLE and kennungAusWahl(zwei, 1) == k1 and kennungAusWahl(zwei, 2) == k2 and kennungAusWahl(zwei, 3) == ALLE and kennungAusWahl(zwei[:1], 1) == ALLE
	assert nurRechteck(zwei, k2) == (1920, 0, 3840, 1080) and nurRechteck(zwei, ALLE) is None and nurRechteck(zwei[:1], k1) is None
	assert ausserhalb(zwei, k1, 2000, 100) and not ausserhalb(zwei, k1, 100, 100) and not ausserhalb(zwei, ALLE, 2000, 100) and not ausserhalb(zwei[:1], k1, 5000, 5)
	assert ausserhalb(zwei, k2, -50, 100) and not ausserhalb(zwei, k2, 3000, 100)  # außerhalb aller Bildschirme zählt der nächste
	assert umschalten(zwei, ALLE, 100, 100) == ("einer", k1, 1) and umschalten(zwei, ALLE, 3000, 100) == ("einer", k2, 2)
	assert umschalten(zwei, k1, 100, 100) == ("alle", ALLE, 0)  # Maus auf dem gewählten Bildschirm: wieder alle
	assert umschalten(zwei, k1, 3000, 100) == ("einer", k2, 2)  # Maus auf dem anderen: dorthin wechseln
	assert umschalten(zwei[:1], ALLE, 5, 5) == ("ein", ALLE, 0) and umschalten([], ALLE, 5, 5)[0] == "ein"
	assert umschalten(zwei, "kaputt", 100, 100) == ("einer", k1, 1)  # ungültige Kennung = alle
	# Schein-Bildschirme: Name mit Nummer des Teils, Lage verschieden
	sim = simuliere([dict(zwei[0], name="\\\\.\\DISPLAY1")], "2")
	assert [b["name"] for b in sim] == ["\\\\.\\DISPLAY1#0", "\\\\.\\DISPLAY1#1"] and nummern(sim) == [1, 2] and lage(sim, 0) == "links"
	assert findeKennung(sim, kennung(sim[1])) == 1 and findeKennung(sim, kennung(sim[0])) == 0 and nurRechteck(sim, kennung(sim[1])) == sim[1]["rect"]
	print("bildschirme.py: Prüfungen bestanden")
