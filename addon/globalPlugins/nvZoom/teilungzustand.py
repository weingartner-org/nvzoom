# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bildschirm teilen für Tafelbildkameras (T1, 01.12.2026): reine Rechnung + Wiederherstellungsdatei.
#
# Die App-Seite deckt die Taskleiste zu: die App liegt bildschirmhoch, randlos und "immer oben" auf ihrer Seite. Dafür ändert NVZoom drei Dinge, die
# ein Absturz von NVDA zurücklassen würde: Fensterstil/"oben" der App und (nur bei Lupe links) die Ausrichtung der Taskleiste (TaskbarAl). Alles, was
# zurückgesetzt werden muss, steht VOR der Änderung in %LOCALAPPDATA%\NVZoom\teilung-zustand.json; beim nächsten Start räumt NVZoom damit auf.
# Diese Datei hat keine Windows-Aufrufe außer Datei lesen/schreiben (testbar mit python -I teilungzustand.py).

from __future__ import annotations

import json
import os

DATEI = "teilung-zustand.json"

WS_CAPTION = 0x00C00000
WS_THICKFRAME = 0x00040000
WS_SYSMENU = 0x00080000
WS_MINIMIZEBOX = 0x00020000
WS_MAXIMIZEBOX = 0x00010000
WS_EX_DLGMODALFRAME = 0x00000001
WS_EX_WINDOWEDGE = 0x00000100
WS_EX_CLIENTEDGE = 0x00000200
WS_EX_STATICEDGE = 0x00020000
WS_EX_TOPMOST = 0x00000008

TASKBAR_AL_FEHLT = None  # Wert nicht in der Registry (Windows 11: Standard = mittig)


def appSeiteVoll(bildschirm, apps, seite: int):
	"""Rechteck der App-Seite in VOLLER Höhe/Breite des Bildschirms (nicht um die Taskleiste gekürzt, die der Explorer abzieht).
	seite = Seite der Apps (1 links, 2 rechts, 3 oben, 4 unten); apps = das vom Explorer zugeteilte Rechteck. None bei Unbrauchbarem."""
	try:
		bl, bo, br, bu = (int(x) for x in bildschirm)
		al, ao, ar, au = (int(x) for x in apps)
	except (TypeError, ValueError):
		return None
	if br <= bl or bu <= bo or ar <= al or au <= ao:
		return None
	r = {1: (bl, bo, ar, bu), 2: (al, bo, br, bu), 3: (bl, bo, br, au), 4: (bl, ao, br, bu)}.get(seite)
	if r is None or r[2] - r[0] < 1 or r[3] - r[1] < 1:
		return None
	return r


def taskleisteAusrichtungSoll(seiteApps: int, aktuell):
	"""Soll-Ausrichtung der Taskleiste beim Teilen: App RECHTS (Lupe links) -> Symbole links (0), damit Start und Programme auf der Lupen-Seite liegen.
	Sonst (App links oder oben/unten) bleibt sie. Rückgabe: der zu schreibende Wert oder None (nichts ändern)."""
	if seiteApps == 2 and aktuell != 0:
		return 0
	return None


def randlosStil(stil: int, exStil: int) -> tuple[int, int]:
	"""Stil ohne Titelleiste, Größenrahmen, Systemmenü und Fensterkanten (Min/Max-Knöpfe fallen mit der Leiste weg)."""
	stil &= ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)
	exStil &= ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE)
	return stil & 0xFFFFFFFF, exStil & 0xFFFFFFFF


def zustand(taskbarAl, fenster: list[dict]) -> dict:
	"""Was zurückgesetzt werden muss. taskbarAl: Wert VOR der Änderung (None = fehlte) oder "unberuehrt" (wurde nicht geändert);
	fenster: je {"hwnd", "pid", "stil", "exStil", "rect": (l,o,r,u)} (Stil/Lage VOR der Änderung)."""
	return {"version": 1, "taskbarAl": taskbarAl, "fenster": [dict(f) for f in fenster]}


def aufraeumAktionen(z, pidVon) -> dict:
	"""Aus einem gelesenen Zustand die Schritte: {"taskbarAl": None (nichts) | ("setzen", wert) | ("loeschen",), "fenster": [Einträge, die noch leben]}.
	pidVon(hwnd) -> Prozess-Kennung des Fensters oder 0, wenn es nicht (mehr) existiert; ein Fenster zählt nur, wenn die Kennung zur gemerkten passt
	(Handles werden von Windows wiederverwendet)."""
	if not isinstance(z, dict) or z.get("version") != 1:
		return {"taskbarAl": None, "fenster": []}
	t = z.get("taskbarAl")
	if t == "unberuehrt":
		aktion = None
	elif t is None:
		aktion = ("loeschen",)
	elif isinstance(t, int) and not isinstance(t, bool) and t in (0, 1):
		aktion = ("setzen", t)
	else:
		aktion = None
	fenster = []
	for f in z.get("fenster") or []:
		try:
			if int(f["hwnd"]) and int(pidVon(int(f["hwnd"]))) == int(f["pid"]) and int(f["pid"]):
				fenster.append(f)
		except (KeyError, TypeError, ValueError):
			continue
	return {"taskbarAl": aktion, "fenster": fenster}


def pfad(ordner: str) -> str:
	return os.path.join(ordner, DATEI)


def schreiben(ordner: str, z: dict) -> bool:
	try:
		os.makedirs(ordner, exist_ok=True)
		tmp = pfad(ordner) + ".neu"
		with open(tmp, "w", encoding="utf-8") as f:
			json.dump(z, f)
		os.replace(tmp, pfad(ordner))
		return True
	except OSError:
		return False


def lesen(ordner: str):
	try:
		with open(pfad(ordner), "r", encoding="utf-8") as f:
			return json.load(f)
	except (OSError, ValueError):
		return None


def loeschen(ordner: str) -> None:
	try:
		os.remove(pfad(ordner))
	except OSError:
		pass


def _selbsttest() -> None:
	import tempfile

	bs = (0, 0, 1920, 1080)
	# App links (Explorer zieht die Taskleiste ab): trotzdem bildschirmhoch
	assert appSeiteVoll(bs, (0, 0, 960, 1008), 1) == (0, 0, 960, 1080)
	assert appSeiteVoll(bs, (960, 0, 1920, 1008), 2) == (960, 0, 1920, 1080)
	assert appSeiteVoll(bs, (0, 0, 1920, 400), 3) == (0, 0, 1920, 400)
	assert appSeiteVoll(bs, (0, 700, 1920, 1008), 4) == (0, 700, 1920, 1080)
	assert appSeiteVoll((-1920, 0, 0, 1080), (-1920, 0, -960, 1050), 1) == (-1920, 0, -960, 1080)  # zweiter Bildschirm links
	assert appSeiteVoll(None, (0, 0, 1, 1), 1) is None and appSeiteVoll(bs, (5, 5, 5, 9), 1) is None and appSeiteVoll(bs, (0, 0, 9, 9), 7) is None
	# Gegenprobe: die alte Rechnung (Apps-Seite geschnitten mit dem Arbeitsbereich) wäre 1008 hoch
	assert appSeiteVoll(bs, (0, 0, 960, 1008), 1)[3] != 1008
	# Taskleiste: nur bei App rechts und nicht schon links
	assert taskleisteAusrichtungSoll(2, None) == 0 and taskleisteAusrichtungSoll(2, 1) == 0
	assert taskleisteAusrichtungSoll(2, 0) is None and taskleisteAusrichtungSoll(1, None) is None and taskleisteAusrichtungSoll(3, 1) is None
	# Stil: Titelleiste & Rahmen weg, Rest bleibt
	s, e = randlosStil(0x16CF0000, 0x00000100 | 0x00040000)
	assert s & WS_CAPTION == 0 and s & WS_THICKFRAME == 0 and s & 0x10000000 and s & 0x04000000  # sichtbar + clipsiblings bleiben
	assert e == 0x00040000 and (0x16CF0000 & WS_CAPTION)  # Gegenprobe: vorher war die Leiste da
	# Wiederherstellung
	f1 = {"hwnd": 1234, "pid": 77, "stil": 0x16CF0000, "exStil": 0x100, "rect": (0, 0, 960, 1008)}
	z = zustand(None, [f1, {"hwnd": 99, "pid": 5, "stil": 1, "exStil": 0, "rect": (0, 0, 1, 1)}])
	a = aufraeumAktionen(z, lambda h: {1234: 77, 99: 6}.get(h, 0))  # 99 gehört jetzt einem anderen Prozess
	assert a["taskbarAl"] == ("loeschen",) and a["fenster"] == [f1]
	assert aufraeumAktionen(zustand(1, []), lambda h: 0)["taskbarAl"] == ("setzen", 1)
	assert aufraeumAktionen(zustand("unberuehrt", [f1]), lambda h: 0) == {"taskbarAl": None, "fenster": []}  # Fenster tot: nichts
	assert aufraeumAktionen(None, lambda h: 1) == {"taskbarAl": None, "fenster": []} and aufraeumAktionen({"version": 2}, lambda h: 1)["fenster"] == []
	assert aufraeumAktionen(zustand(7, []), lambda h: 0)["taskbarAl"] is None
	# Datei
	with tempfile.TemporaryDirectory() as ordner:
		assert lesen(ordner) is None
		assert schreiben(ordner, z) and lesen(ordner) == json.loads(json.dumps(z))
		loeschen(ordner)
		assert lesen(ordner) is None
		loeschen(ordner)  # zweimal ist egal


if __name__ == "__main__":
	_selbsttest()
	print("teilungzustand.py: alle Prüfungen bestanden")
