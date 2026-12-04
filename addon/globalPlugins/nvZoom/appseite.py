# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Apps-Seite (16.11.2026): reserviert eine Seite des Bildschirms beim Explorer (AppBar), damit maximierte Fenster nicht hineinwachsen.
#
# Rückmeldung: "die offenen Apps, die nicht vergrößert werden, automatisch auf eine Bildschirmseite, das ganze restliche Windows ist dann wie ein
# 2. Desktop auf der anderen Seite". Auf der Apps-Seite liegen die nicht vergrößerten Apps; der Rest ist der Lupen-Bereich der Maschine
# (lm_setzeLupenBereich). Diese Datei kennt nur die Reservierung: ein unsichtbares Fenster wird als AppBar an der Kante angemeldet.
# Der Explorer gibt den Platz frei, sobald das Fenster zerstört wird (auch wenn NVDA abstürzt) - darum ein eigenes Fenster statt SPI_SETWORKAREA.

import ctypes
from ctypes import wintypes

ABM_NEW, ABM_REMOVE, ABM_QUERYPOS, ABM_SETPOS = 0, 1, 2, 3
KANTE = {1: 0, 3: 1, 2: 2, 4: 3}  # Seite (1 links, 2 rechts, 3 oben, 4 unten) -> ABE_LEFT, ABE_TOP, ABE_RIGHT, ABE_BOTTOM


class _AppBarData(ctypes.Structure):
	_fields_ = [
		("cbSize", wintypes.DWORD), ("hWnd", wintypes.HWND), ("uCallbackMessage", wintypes.UINT), ("uEdge", wintypes.UINT),
		("rc", wintypes.RECT), ("lParam", wintypes.LPARAM),
	]


def passend(rc, seite: int, wunsch) -> tuple[int, int, int, int]:
	"""Nach ABM_QUERYPOS: nur die Innenkante wieder auf die gewünschte Breite/Höhe setzen (wie die Windows-Anleitung und die Maschine)."""
	l, o, r, u = rc
	b, h = wunsch[2] - wunsch[0], wunsch[3] - wunsch[1]
	if seite == 1:
		r = l + b
	elif seite == 2:
		l = r - b
	elif seite == 3:
		u = o + h
	else:
		o = u - h
	return (l, o, r, u)


class Reservierung:
	"""Ein unsichtbares wx-Fenster als AppBar. setzen() meldet an bzw. verschiebt und gibt das Rechteck zurück, das der Explorer zugeteilt hat."""

	def __init__(self):
		self._rahmen = None
		self._angemeldet = False

	def _hwnd(self):
		if self._rahmen is None:
			import wx

			self._rahmen = wx.Frame(None, title="NVZoom Apps-Seite", style=wx.FRAME_NO_TASKBAR | wx.FRAME_TOOL_WINDOW)
		return int(self._rahmen.GetHandle())

	def setzen(self, bildschirm, seite: int, wunsch):
		shell = ctypes.windll.shell32
		shell.SHAppBarMessage.argtypes = [wintypes.DWORD, ctypes.POINTER(_AppBarData)]
		shell.SHAppBarMessage.restype = ctypes.c_size_t
		d = _AppBarData()
		d.cbSize = ctypes.sizeof(d)
		d.hWnd = self._hwnd()
		d.uCallbackMessage = 0x8000 + 23  # WM_APP + 23: wird nicht ausgewertet (Vollbild-Meldungen des Explorers brauchen wir nicht)
		if not self._angemeldet:
			if not shell.SHAppBarMessage(ABM_NEW, ctypes.byref(d)):
				return tuple(wunsch)
			self._angemeldet = True
		d.uEdge = KANTE.get(seite, 0)
		d.rc = wintypes.RECT(*bildschirm)
		shell.SHAppBarMessage(ABM_QUERYPOS, ctypes.byref(d))
		ziel = passend((d.rc.left, d.rc.top, d.rc.right, d.rc.bottom), seite, wunsch)
		d.rc = wintypes.RECT(*ziel)
		shell.SHAppBarMessage(ABM_SETPOS, ctypes.byref(d))
		return (d.rc.left, d.rc.top, d.rc.right, d.rc.bottom)

	def weg(self) -> None:
		try:
			if self._angemeldet and self._rahmen is not None:
				d = _AppBarData()
				d.cbSize = ctypes.sizeof(d)
				d.hWnd = int(self._rahmen.GetHandle())
				ctypes.windll.shell32.SHAppBarMessage(ABM_REMOVE, ctypes.byref(d))
		finally:
			self._angemeldet = False
			if self._rahmen is not None:
				try:
					self._rahmen.Destroy()
				except Exception:
					pass
				self._rahmen = None


def _selbsttest() -> None:
	assert passend((0, 0, 2560, 1520), 1, (0, 0, 1024, 1600)) == (0, 0, 1024, 1520)
	assert passend((0, 0, 2560, 1520), 2, (1536, 0, 2560, 1600)) == (1536, 0, 2560, 1520)
	assert passend((0, 0, 2560, 1600), 3, (0, 0, 2560, 400)) == (0, 0, 2560, 400)
	assert passend((0, 0, 2560, 1520), 4, (0, 1200, 2560, 1600)) == (0, 1120, 2560, 1520)


if __name__ == "__main__":
	_selbsttest()
	print("appseite.py: alle Prüfungen bestanden")
