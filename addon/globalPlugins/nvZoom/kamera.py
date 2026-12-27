# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
"""Eigenes Kamerafenster (27.12.2026, Schicht Strg+K): startet lib\\nvzoom-kamera.exe (Quelle: probe/engine/kamera.cpp), sagt an, was dort geschieht,
und stellt es bei laufender Lupe über das vorhandene Bildschirm-Teilen unvergrößert neben die Lupe. Die Kamera ist nur an, solange das Fenster offen ist."""

from __future__ import annotations

import os
import subprocess
import threading

try:
	from .sprache import _, N_
except ImportError:
	_ = N_ = lambda s: s

EXE = "nvzoom-kamera.exe"
FARBEN = (N_("Farben wie in Wirklichkeit"), N_("Farben umgekehrt"), N_("Schwarz auf Weiß"), N_("Weiß auf Schwarz"), N_("Gelb auf Schwarz"), N_("Graustufen"))
HILFE = N_("Plus und Minus: größer und kleiner. Pfeile: verschieben. Pos1: ganzes Bild. C: Farben. Leertaste: Standbild. R: drehen. N: nächste Kamera. "
	"B: Bild speichern. F: ganzer Bildschirm. Escape: schließen.")


def ansage(zeile: str) -> str | None:
	"""Meldung des Kamerafensters -> gesprochener Text; None = nichts sagen."""
	teile = zeile.split()
	if len(teile) != 2:
		return None
	was, roh = teile
	try:
		wert = float(roh)
	except ValueError:
		return None
	n = int(wert)
	if was == "zoom":
		return _("{zoom}-fach").format(zoom=f"{wert:g}".replace(".", _(",")))
	if was == "farbe":
		return _(FARBEN[n]) if 0 <= n < len(FARBEN) else None
	if was == "drehung":
		return _("Gedreht um {grad} Grad").format(grad=n) if n else _("Nicht gedreht")
	if was == "fehler":
		return {1: _("Keine Kamera gefunden"), 2: _("Windows erlaubt die Kamera nicht. Prüfen Sie in den Windows-Einstellungen unter Datenschutz, Kamera, ob Desktop-Apps sie benutzen dürfen.")}.get(
			n, _("Die Kamera liefert kein Bild. Vielleicht benutzt sie gerade ein anderes Programm."))
	if was == "kamera":
		return _("Kamera {nummer}").format(nummer=n)
	return {
		"standbild": _("Standbild") if n else _("Bild läuft"),
		"vollbild": _("Ganzer Bildschirm") if n else _("Fenster"),
		"gespeichert": _("Bild gespeichert im Ordner Bilder, NVZoom") if n else _("Das Bild konnte nicht gespeichert werden"),
		"nureine": _("Keine andere Kamera angeschlossen"),
		"rand": _("Rand"),
		"hilfe": _(HILFE),
		"zu": _("Kamera aus"),
	}.get(was)


class KameraMixin:
	"""Teil des GlobalPlugin (__init__.py)."""

	_kameraProzess = None
	_kameraTeilenVorher = None  # Wert von teilungAutomatisch, bevor die Kamera ihn einschaltete (None = nicht angefasst)
	kameraTestDatei = None  # nur für den Testhelfer: Bild- oder Videodatei statt der Kamera

	def script_kamera(self, gesture) -> None:
		"""Schicht, Strg+K: Kamerafenster öffnen oder schließen."""
		import ui
		from logHandler import log

		from . import lupenbild, sicher

		if self._kameraProzess is not None:
			self._kameraSchliessen()
			return
		if sicher.istSicher():
			ui.message(_("Die Kamera gibt es auf dem Anmeldebildschirm nicht."))
			return
		exe = os.path.join(os.path.dirname(__file__), "lib", EXE)
		befehl = [exe, "--titel", _("NVZoom Kamera"), "--bilder", lupenbild.bilderOrdner()]
		if self.kameraTestDatei:
			befehl += ["--datei", self.kameraTestDatei]
		try:
			p = subprocess.Popen(befehl, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, creationflags=0x08000000, close_fds=True)
		except OSError:
			log.error("NVZoom: Kamerafenster startet nicht", exc_info=True)
			ui.message(_("Das Kamerafenster lässt sich nicht starten"))
			return
		self._kameraProzess = p
		if EXE not in self._nichtVergroessert():
			self._jetztNicht = [*self._jetztNicht, EXE]
		if self._laeuft() and self._teilungVerfuegbar() and not self._einstellungen["teilungAutomatisch"]:
			self._kameraTeilenVorher = False
			self._einstellungen["teilungAutomatisch"] = True
		threading.Thread(target=self._kameraLesen, args=(p,), name="NVZoom-Kamera", daemon=True).start()
		ui.message(_("Kamera wird geöffnet. H: Hilfe"))

	def _kameraLesen(self, p) -> None:
		import wx

		with p.stdout:
			for zeile in p.stdout:
				wx.CallAfter(self._kameraMeldung, p, zeile.decode("ascii", "replace").strip())
		p.wait()
		wx.CallAfter(self._kameraEnde, p)

	def _kameraMeldung(self, p, zeile: str) -> None:
		import ui
		import winUser

		if self._kameraProzess is not p:
			return
		if zeile.startswith("offen "):
			fenster = int(float(zeile.split()[1]))
			try:
				winUser.setForegroundWindow(fenster)
				if not self._laeuft():
					winUser.user32.ShowWindow(fenster, 3)  # ohne Lupe gleich groß
			except Exception:
				pass  # Fenster schon wieder zu
			return
		text = ansage(zeile)
		if text:
			ui.message(text)

	def _kameraEnde(self, p) -> None:
		if self._kameraProzess is not p:
			return
		self._kameraProzess = None
		self._jetztNicht = [n for n in self._jetztNicht if n != EXE]
		if self._kameraTeilenVorher is not None:
			self._einstellungen["teilungAutomatisch"] = self._kameraTeilenVorher
			self._kameraTeilenVorher = None

	def _kameraSchliessen(self) -> None:
		"""Bittet das Fenster zu schließen (damit die Kamera sauber ausgeht); nach 3 s wird das eigene Programm beendet."""
		import ctypes

		p = self._kameraProzess
		if p is None:
			return
		u = ctypes.WinDLL("user32")
		proto = ctypes.WINFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
		u.EnumWindows.argtypes = [proto, ctypes.c_void_p]
		u.GetWindowThreadProcessId.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32)]
		u.PostMessageW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t]

		def bei(h, _l):
			pid = ctypes.c_uint32()
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			if pid.value == p.pid:
				u.PostMessageW(h, 0x0010, 0, 0)  # WM_CLOSE
			return 1

		u.EnumWindows(proto(bei), None)

		def notfalls():
			try:
				p.wait(3)
			except subprocess.TimeoutExpired:
				p.kill()

		threading.Thread(target=notfalls, name="NVZoom-Kamera-Ende", daemon=True).start()


def _selbstpruefung() -> None:
	assert ansage("zoom 2.5") == "2,5-fach" and ansage("zoom 4") == "4-fach"
	assert ansage("farbe 4") == "Gelb auf Schwarz" and ansage("farbe 9") is None
	assert ansage("standbild 1") == "Standbild" and ansage("standbild 0") == "Bild läuft"
	assert ansage("fehler 1") == "Keine Kamera gefunden" and "anderes Programm" in ansage("fehler 4")
	assert ansage("bild 1080") is None and ansage("Unsinn") is None and ansage("zoom x") is None and ansage("") is None
	print("kamera.py: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
