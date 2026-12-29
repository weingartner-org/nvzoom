# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Farbpaare auf dunklen Seiten (28.12.2026): "Gelb auf Dunkelblau" soll auch dann gelbe Schrift auf Dunkelblau zeigen, wenn die Seite schon
# dunkel ist. Sonst wurde ihr Grund grell gelb - schlimm für alle, die Blendung nicht vertragen. Entschieden wird je Fenster und nur, wenn ein anderes
# Fenster oder eine andere Seite (Titel) kommt, kurz danach noch dreimal: ein Video mit dunkler Szene darf die Farben nicht umwerfen. Selbstprüfung: python -I dunkleseite.py
import ctypes
import time

B, H = 64, 36  # so klein wird das Fenster angesehen
NACH_S = (0.15, 0.6, 1.5, 3.0)  # so lange nach dem Wechsel nachsehen (Seiten bauen sich auf)
MIN_PX = 200  # kleinere Fenster (Menüs, Hinweise) entscheiden nichts


def anteile(daten) -> tuple[float, float]:
	"""(dunkel, hell): Anteil der Bildpunkte unter 35 % und über 65 % Helligkeit. daten: BGRX."""
	n = len(daten) // 4
	if not n:
		return 0.0, 0.0
	hell = [(daten[i] * 7 + daten[i + 1] * 72 + daten[i + 2] * 21) // 100 for i in range(0, n * 4, 4)]
	return sum(h < 90 for h in hell) / n, sum(h > 165 for h in hell) / n


def dunkel(werte, bisher: bool) -> bool:
	"""Ist die Seite dunkel? Im Zweifel (viel Mittleres, halb und halb) bleibt es, wie es war."""
	d, h = werte
	if d >= 0.6 and h <= 0.25:
		return True
	if h >= 0.5 or d <= 0.35:
		return False
	return bisher


def _bild(l, o, b, h):
	"""Das Rechteck des Bildschirms auf B x H verkleinert (BGRX), None, wenn es nicht geht."""
	u, g = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")  # eigene Kopien: NVDAs Typangaben bleiben unberührt
	for f in (u.GetDC, g.CreateCompatibleDC, g.CreateDIBSection, g.SelectObject):
		f.restype = ctypes.c_void_p
	kopf = (ctypes.c_uint32 * 11)(40, B, (-H) & 0xFFFFFFFF, 1 | 32 << 16)
	punkte = ctypes.c_void_p()
	dc = ctypes.c_void_p(u.GetDC(None))
	mdc = ctypes.c_void_p(g.CreateCompatibleDC(dc))
	bmp = ctypes.c_void_p(g.CreateDIBSection(mdc, kopf, 0, ctypes.byref(punkte), None, 0))
	try:
		if not bmp.value:
			return None
		alt = ctypes.c_void_p(g.SelectObject(mdc, bmp))
		g.SetStretchBltMode(mdc, 3)  # COLORONCOLOR: einzelne Bildpunkte, schnell
		ok = g.StretchBlt(mdc, 0, 0, B, H, dc, l, o, b, h, ctypes.c_uint32(0x00CC0020))
		daten = ctypes.string_at(punkte, B * H * 4) if ok else None
		g.SelectObject(mdc, alt)
		return daten
	finally:
		if bmp.value:
			g.DeleteObject(bmp)
		g.DeleteDC(mdc)
		u.ReleaseDC(None, dc)


def _vorn():
	"""(Fenster, Titel, Rechteck) des Vordergrundfensters; None bei eigenen, kleinen oder unsichtbaren Fenstern."""
	from ctypes import wintypes as wt
	u = ctypes.WinDLL("user32")
	u.GetForegroundWindow.restype = ctypes.c_void_p
	h = u.GetForegroundWindow()
	if not h:
		return None
	pid, r, titel = wt.DWORD(0), wt.RECT(), ctypes.create_unicode_buffer(200)
	u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(pid))
	if pid.value == ctypes.WinDLL("kernel32").GetCurrentProcessId() or not u.GetWindowRect(ctypes.c_void_p(h), ctypes.byref(r)):
		return None
	if r.right - r.left < MIN_PX or r.bottom - r.top < MIN_PX:
		return None
	u.InternalGetWindowText(ctypes.c_void_p(h), titel, 200)  # fragt das Programm nicht, hängt also nie
	return h, titel.value, (r.left, r.top, r.right - r.left, r.bottom - r.top)


class DunkleSeite:
	def __init__(self, vorn=_vorn, bild=_bild, uhr=time.monotonic) -> None:
		self._vorn, self._bild, self._uhr = vorn, bild, uhr
		self.zuruecksetzen()

	def zuruecksetzen(self) -> None:
		self.ist = False
		self._wer = None
		self._seit = 0.0
		self._schritt = len(NACH_S)
		self.werte = (0.0, 0.0)

	def takt(self) -> bool:
		"""Bei jedem Takt der Lupe: True, wenn sich die Entscheidung geändert hat."""
		v = self._vorn()
		if v is None:
			return False
		jetzt = self._uhr()
		if v[:2] != self._wer:
			self._wer, self._seit, self._schritt = v[:2], jetzt, 0
		if self._schritt >= len(NACH_S) or jetzt - self._seit < NACH_S[self._schritt]:
			return False
		while self._schritt < len(NACH_S) and jetzt - self._seit >= NACH_S[self._schritt]:
			self._schritt += 1
		daten = self._bild(*v[2])
		if not daten:
			return False
		self.werte = anteile(daten)
		neu = dunkel(self.werte, self.ist)
		geaendert, self.ist = neu != self.ist, neu
		return geaendert


def _selbstpruefung() -> None:
	schwarz, weiss, grau = bytes((20, 20, 20, 0)), bytes((250, 250, 250, 0)), bytes((128, 128, 128, 0))
	assert anteile(schwarz * 3 + weiss) == (0.75, 0.25) and anteile(b"") == (0.0, 0.0)
	assert dunkel((0.9, 0.05), False) and not dunkel((0.1, 0.8), True)
	assert dunkel((0.5, 0.3), True) and not dunkel((0.5, 0.3), False)  # halb und halb: bleibt
	stand = {"v": (1, "Seite", (0, 0, 900, 700)), "bild": weiss, "zeit": 0.0, "n": 0}

	def bild(*_r):
		stand["n"] += 1
		return stand["bild"] * 50
	d = DunkleSeite(lambda: stand["v"], bild, lambda: stand["zeit"])

	def lauf(sekunden):
		erg = []
		for _i in range(round(sekunden * 10)):
			stand["zeit"] += 0.1
			erg.append(d.takt())
		return erg
	assert not any(lauf(5)) and not d.ist and stand["n"] == len(NACH_S)
	stand["bild"] = schwarz  # dasselbe Fenster wird dunkel (Video): die Farben bleiben
	assert not any(lauf(5)) and not d.ist and stand["n"] == len(NACH_S)
	stand["v"] = (1, "Dunkle Seite", (0, 0, 900, 700))  # andere Seite
	assert lauf(5).count(True) == 1 and d.ist
	stand["v"] = None  # Menü, eigenes Fenster: bleibt
	assert not any(lauf(2)) and d.ist
	stand["v"], stand["bild"] = (2, "Brief", (0, 0, 900, 700)), grau
	assert lauf(5).count(True) == 1 and not d.ist  # kaum Dunkles
	print("dunkleseite: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
