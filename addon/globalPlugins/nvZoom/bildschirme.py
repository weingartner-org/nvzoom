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
# Die reine Logik hat Prüfungen: python -I bildschirme.py (ohne NVDA).

import ctypes
import os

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
			aus.append({"rect": teil, "arbeit": arbeit, "haupt": bool(e["haupt"]) and k == 0, "dpi": e["dpi"], "schein": k})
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


# ---------- Windows ----------

_api = None


class _RECT(ctypes.Structure):
	_fields_ = [("links", ctypes.c_long), ("oben", ctypes.c_long), ("rechts", ctypes.c_long), ("unten", ctypes.c_long)]


class _POINT(ctypes.Structure):
	_fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]


class _MONITORINFO(ctypes.Structure):
	_fields_ = [("cbSize", ctypes.c_ulong), ("rcMonitor", _RECT), ("rcWork", _RECT), ("dwFlags", ctypes.c_ulong)]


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
	"""Die echten Bildschirme in Windows-Reihenfolge: Dicts {"rect", "arbeit", "haupt", "dpi" (Prozent)}."""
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
		liste.append({"rect": (m.links, m.oben, m.rechts, m.unten), "arbeit": (w.links, w.oben, w.rechts, w.unten), "haupt": bool(info.dwFlags & 1), "dpi": skala})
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
	return [{"nr": i, "rect": list(b["rect"]), "arbeit": list(b["arbeit"]), "haupt": b["haupt"], "dpi": b["dpi"], "schein": b.get("schein", -1)} for i, b in enumerate(alle())]


# ---------- Prüfungen ----------

if __name__ == "__main__":
	hb = (0, 0, 1280, 803)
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
	print("bildschirme.py: Prüfungen bestanden")
