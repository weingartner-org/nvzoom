# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Startmenü-Umweg für NVDA ohne Installation (0.2.34, Rückmeldung vom 21.12.2026: NVDA darf dort nicht installiert werden).
#
# Ohne UIAccess liegt das Lupenfenster im normalen Fensterband; Windows legt Startmenü, Suche, Infocenter, Schnelleinstellungen und die
# Taskleisten-Vorschau darüber - unvergrößert (siehe uiaccess.py). Die eingebaute Vollbild-Vergrößerung von Windows (MagSetFullscreenTransform,
# dieselbe wie Windows-Lupe und NVDAs eigene Lupe) rechnet dagegen der Fenster-Manager beim Zusammensetzen des ganzen Bildes - sie vergrößert
# alles, auch die Shell-Oberflächen, und ist OHNE UIAccess erlaubt (am PC 21.12. aus einer gewöhnlichen PowerShell geprüft; NVDAs Vollbild-Lupe
# läuft ohne UIAccess genauso, nur ohne MagSetInputTransform). Darum: solange eine Shell-Oberfläche offen ist, bekommt das Lupenfenster ein
# Loch über den ganzen Bildschirm (Ausnahme, die Maschine blendet dort auch den echten Zeiger wieder ein) und Windows vergrößert mit demselben
# Zoom; der Ausschnitt startet dort, wo die Lupe gerade war, und folgt Maus und NVDA-Fokus. Schließt sich die Oberfläche, kommt das NVZoom-Bild zurück.
# Grenzen: weicher als NVZoom, keine eigenen Zeiger/Rahmen/Schreibmarken, Berührung wird nicht umgerechnet (MagSetInputTransform braucht UIAccess).
# Selbstprüfung (reine Logik): python -I startumweg.py
import ctypes
import math
from ctypes import wintypes

# Programme, deren Vordergrundfenster eine Shell-Oberfläche über der Lupe ist (Windows 10 und 11)
SHELL_PROZESSE = frozenset({
	"startmenuexperiencehost.exe",  # Startmenü
	"searchhost.exe", "searchapp.exe", "searchui.exe",  # Suche (11 / 10 / ältere 10)
	"shellexperiencehost.exe",  # Infocenter, Uhr/Kalender, Netzwerk (10), Benachrichtigungen
	"shellhost.exe",  # Schnelleinstellungen und Infocenter (neuere Windows 11)
})
# Sichtbare Fenster dieser Klassen sind Taskleisten-Vorschauen (kein Vordergrund-Wechsel)
SHELL_KLASSEN = ("TaskListThumbnailWnd",)
RAND = 0.12  # Anteil der Ansicht, den Maus/Fokus vom Rand halten (wie das sanfte Mitschieben der Lupe)
FOKUS_ABSTAND_S = 0.1

_IDENTITAET = (1.0, 0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 0, 1.0)
_INVERT = (-1.0, 0, 0, 0, 0, 0, -1.0, 0, 0, 0, 0, 0, -1.0, 0, 0, 0, 0, 0, 1.0, 0, 1.0, 1.0, 1.0, 0, 1.0)
_GRAU = (0.3, 0.3, 0.3, 0, 0, 0.59, 0.59, 0.59, 0, 0, 0.11, 0.11, 0.11, 0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 0, 1.0)
_G = (1.0, 0xEB / 255.0, 0x3B / 255.0)  # Gelb auf Schwarz: Helligkeit umgekehrt, mal Gelb
_GELB = tuple(v for f in (-0.3, -0.59, -0.11) for v in (*(f * g for g in _G), 0, 0)) + (0, 0, 0, 1.0, 0) + (*_G, 0, 1.0)


def farbMatrix(filterWert: int) -> tuple:
	"""Farbmatrix (5x5, Zeilen) der Windows-Vergrößerung zum NVZoom-Filter: invertiert, smart invertiert, Helligkeit invertiert -> invertieren,
	grau -> grau, sonst unverändert (zweifarbig kann Windows nicht)."""
	if filterWert == 6:  # Gelb auf Schwarz
		return _GELB
	if filterWert in (1, 4, 5):
		return _INVERT
	if filterWert == 2:
		return _GRAU
	return _IDENTITAET


def ansichtFuerZiel(ansicht: tuple | None, ziel: tuple, bildschirm: tuple, zoom: float, zentrieren: bool) -> tuple:
	"""Linke obere Ecke (x, y) des Ausschnitts in Desktop-Pixeln.
	ansicht: bisherige Ecke oder None; ziel: (l, o, r, u) - ein Punkt ist (x, y, x+1, y+1); bildschirm: (l, o, r, u) des Bildschirms mit dem Ziel.
	Liegt das Ziel (mit Rand) schon in der Ansicht, bleibt sie; sonst wird nur so weit geschoben wie nötig (zentrieren: Ziel in die Mitte).
	Ein Ziel größer als die Ansicht zeigt seinen Anfang (links oben). Das Ergebnis bleibt immer ganz auf dem Bildschirm."""
	bl, bo, br, bu = bildschirm
	b = (br - bl) / zoom
	h = (bu - bo) / zoom
	zl, zo, zr, zu = ziel

	def achse(alt, a, e, groesse, lo, hi):
		if alt is None or zentrieren:
			neu = (a + e) / 2 - groesse / 2 if e - a <= groesse else a - groesse * RAND
		else:
			rand = groesse * RAND
			neu = alt
			if e - a > groesse - 2 * rand:  # passt nicht mit Rand: Anfang zeigen
				if a < alt or a > alt + groesse - rand:
					neu = a - rand
			elif a < alt + rand:
				neu = a - rand
			elif e > alt + groesse - rand:
				neu = e - groesse + rand
		return int(math.floor(min(max(neu, lo), hi - groesse) + 0.5))

	altX, altY = ansicht if ansicht is not None else (None, None)
	return achse(altX, zl, zr, b, bl, br), achse(altY, zo, zu, h, bo, bu)


class Umweg:
	"""Schaltet die Windows-Vollbild-Vergrößerung ein, solange eine Shell-Oberfläche offen ist. takt() aus dem Takt des Plugins (NVDA-Hauptfaden)."""

	def __init__(self, nameVonPid):
		self._nameVonPid = nameVonPid
		self.aktiv = False
		self._ansicht = None  # (x, y) linke obere Ecke
		self._zoom = 0.0
		self._matrix = None
		self._maus = None
		self._fokus = None
		self._mag = None
		self.fehler = ""

	# --- Windows ---

	def _magLaden(self) -> bool:
		if self._mag is None:
			try:
				m = ctypes.WinDLL("Magnification.dll", use_last_error=True)
				m.MagInitialize.restype = wintypes.BOOL
				m.MagSetFullscreenTransform.argtypes = [ctypes.c_float, ctypes.c_int, ctypes.c_int]
				m.MagSetFullscreenTransform.restype = wintypes.BOOL
				m.MagSetFullscreenColorEffect.argtypes = [ctypes.c_void_p]
				m.MagSetFullscreenColorEffect.restype = wintypes.BOOL
				# Kein MagUninitialize: die Maschine nutzt die Magnification-API im selben Prozess (MagShowSystemCursor)
				if not m.MagInitialize():
					self.fehler = f"MagInitialize {ctypes.get_last_error()}"
					return False
				self._mag = m
			except OSError as e:
				self.fehler = f"Magnification.dll: {e}"
				return False
		return True

	def vorbereiten(self) -> bool:
		"""Im NVDA-Hauptfaden VOR dem Start der Maschine: MagSetFullscreenTransform geht nur in dem Faden, der MagInitialize zuerst gerufen hat (sonst
		Fehler 21, ERROR_NOT_READY; am Laptop 22.12.2026 nachgemessen). MagShowSystemCursor der Maschine geht danach weiter aus jedem Faden."""
		return self._magLaden()

	def _setze(self, zoom: float, x: int, y: int, matrix: tuple) -> bool:
		ok = bool(self._mag.MagSetFullscreenTransform(ctypes.c_float(zoom), int(x), int(y)))
		if matrix != self._matrix:
			feld = (ctypes.c_float * 25)(*matrix)
			if self._mag.MagSetFullscreenColorEffect(ctypes.byref(feld)):
				self._matrix = matrix
		if not ok:
			self.fehler = f"MagSetFullscreenTransform {ctypes.get_last_error()}"
		return ok

	def shellOffen(self) -> bool:
		"""Ist gerade eine Shell-Oberfläche offen, die ohne UIAccess über der Lupe liegt?"""
		u = ctypes.windll.user32
		h = u.GetForegroundWindow()
		if h:
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			if pid.value and self._nameVonPid(int(pid.value)) in SHELL_PROZESSE:
				return True
		for klasse in SHELL_KLASSEN:
			v = u.FindWindowW(klasse, None)
			if v and u.IsWindowVisible(v):
				return True
		return False

	@staticmethod
	def _bildschirmAn(x: int, y: int) -> tuple:
		class MONITORINFO(ctypes.Structure):
			_fields_ = [("cbSize", wintypes.DWORD), ("rcMonitor", wintypes.RECT), ("rcWork", wintypes.RECT), ("dwFlags", wintypes.DWORD)]

		u = ctypes.windll.user32
		u.MonitorFromPoint.restype = ctypes.c_void_p
		u.MonitorFromPoint.argtypes = [wintypes.POINT, wintypes.DWORD]
		u.GetMonitorInfoW.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
		mon = u.MonitorFromPoint(wintypes.POINT(int(x), int(y)), 2)  # MONITOR_DEFAULTTONEAREST
		info = MONITORINFO()
		info.cbSize = ctypes.sizeof(info)
		if mon and u.GetMonitorInfoW(mon, ctypes.byref(info)):
			r = info.rcMonitor
			return (r.left, r.top, r.right, r.bottom)
		return (0, 0, u.GetSystemMetrics(0), u.GetSystemMetrics(1))

	@staticmethod
	def _mausPos() -> tuple:
		p = wintypes.POINT()
		ctypes.windll.user32.GetCursorPos(ctypes.byref(p))
		return (p.x, p.y)

	# --- Ablauf ---

	def takt(self, zoom: float, filterWert: int, ausschnitt, fokus) -> bool:
		"""Ein Schritt. ausschnitt: (l, o, r, u) der NVZoom-Ansicht oder None; fokus: (l, o, r, u) des NVDA-Fokus oder None.
		Rückgabe: True, wenn sich aktiv geändert hat (das Plugin setzt dann das Loch im Lupenfenster)."""
		offen = zoom > 1.0 and self.shellOffen()
		if not offen:
			if self.aktiv:
				self.ende()
				return True
			return False
		maus = self._mausPos()
		matrix = farbMatrix(filterWert)
		if not self.aktiv:
			if not self._magLaden():
				return False
			# Start dort, wo die Lupe gerade war (kein Sprung); dann Fokus (Startmenü: Suchfeld) in den Blick
			bezug = fokus or (maus[0], maus[1], maus[0] + 1, maus[1] + 1)
			bild = self._bildschirmAn((bezug[0] + bezug[2]) // 2, (bezug[1] + bezug[3]) // 2)
			ansicht = (int(ausschnitt[0]), int(ausschnitt[1])) if ausschnitt else None
			self._ansicht = ansichtFuerZiel(ansicht, bezug, bild, zoom, ansicht is None)
			self._maus, self._fokus, self._zoom, self._matrix = maus, fokus, zoom, None
			if not self._setze(zoom, *self._ansicht, matrix):
				return False
			self.aktiv = True
			return True
		neu = self._ansicht
		if fokus and fokus != self._fokus:
			self._fokus = fokus
			neu = ansichtFuerZiel(neu, fokus, self._bildschirmAn((fokus[0] + fokus[2]) // 2, (fokus[1] + fokus[3]) // 2), zoom, False)
		if maus != self._maus:
			self._maus = maus
			neu = ansichtFuerZiel(neu, (maus[0], maus[1], maus[0] + 1, maus[1] + 1), self._bildschirmAn(*maus), zoom, False)
		if neu != self._ansicht or zoom != self._zoom or matrix != self._matrix:
			self._ansicht, self._zoom = neu, zoom
			self._setze(zoom, *neu, matrix)
		return False

	def ende(self) -> None:
		"""Windows-Vergrößerung zurück auf 1-fach und Farben normal."""
		if self._mag is not None:
			try:
				self._mag.MagSetFullscreenTransform(ctypes.c_float(1.0), 0, 0)
				if self._matrix not in (None, _IDENTITAET):
					feld = (ctypes.c_float * 25)(*_IDENTITAET)
					self._mag.MagSetFullscreenColorEffect(ctypes.byref(feld))
			except Exception:
				pass
		self._matrix = None
		self.aktiv = False
		self._ansicht = None


def _selbstpruefung() -> None:
	bild = (0, 0, 1920, 1080)
	# Zentrieren: Punkt in der Mitte, am Rand begrenzt
	assert ansichtFuerZiel(None, (960, 540, 961, 541), bild, 4, True) == (721, 406)
	assert ansichtFuerZiel(None, (5, 5, 6, 6), bild, 4, True) == (0, 0)
	assert ansichtFuerZiel(None, (1919, 1079, 1920, 1080), bild, 4, True) == (1440, 810)
	# Ziel schon gut sichtbar: nichts bewegen
	assert ansichtFuerZiel((700, 400), (900, 500, 901, 501), bild, 4, False) == (700, 400)
	# Ziel rechts außerhalb: nur so weit schieben, dass der Rand bleibt (Ansicht 480 breit, Rand 57,6)
	x, y = ansichtFuerZiel((700, 400), (1300, 500, 1301, 501), bild, 4, False)
	assert y == 400 and x == math.floor(1301 - 480 + 480 * RAND + 0.5), (x, y)
	# Ziel links außerhalb
	x, _ = ansichtFuerZiel((700, 400), (100, 500, 101, 501), bild, 4, False)
	assert x == math.floor(100 - 480 * RAND + 0.5), x
	# Ziel größer als die Ansicht: Anfang zeigen
	x, y = ansichtFuerZiel((0, 0), (1000, 600, 1900, 700), bild, 4, False)
	assert (x, y) == (942, 462), (x, y)
	# zweiter Bildschirm rechts: bleibt auf ihm
	b2 = (1920, 0, 3840, 1080)
	assert ansichtFuerZiel(None, (1925, 10, 1926, 11), b2, 2, True) == (1920, 0)
	# Farben
	assert farbMatrix(0) == _IDENTITAET and farbMatrix(1) == _INVERT and farbMatrix(4) == _INVERT and farbMatrix(5) == _INVERT
	assert farbMatrix(6) == _GELB
	assert farbMatrix(2) == _GRAU and farbMatrix(3) == _IDENTITAET
	assert len(_INVERT) == 25 and len(_GRAU) == 25
	# Takt ohne Shell-Oberfläche und ohne Zoom: nichts tun
	u = Umweg(lambda pid: "")
	u.shellOffen = lambda: False
	assert u.takt(4.0, 0, None, None) is False and not u.aktiv
	u.shellOffen = lambda: True
	assert u.takt(1.0, 0, None, None) is False and not u.aktiv  # 1-fach: kein Umweg
	print("startumweg: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
