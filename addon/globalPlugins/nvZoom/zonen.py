# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Zonen (wie ZoomTexts "Zonen"): benannte Bereiche des Bildschirms, die sich auf Tastendruck vorlesen lassen.
#
# Eine Zone ist ein Rechteck, entweder fest auf dem Bildschirm (absolut) oder relativ zum Fenster eines Programms (wandert mit dem Fenster).
# Vorlesen: Text wie beim Sprich-Werkzeug (NVDA-Objekte, sonst Windows-Texterkennung). Je Zone kann "Änderungen melden" an sein:
# alle 2 Sekunden wird ein kleiner Fingerabdruck der Pixel verglichen; ändert sich etwas, kommt ein kurzer Ton und die Zone wird vorgelesen.
# Gespeichert wird in %APPDATA%\nvda\nvZoom-zonen.json (nicht im NVDA-Profil, damit alle Profile dieselben Zonen haben).
# Die Verwaltung per Dialog steht in zonendialog.py. Reine Logik wird unten geprüft:  python -I zonen.py

from __future__ import annotations

import json
import os
import time
from typing import NamedTuple

try:
	from . import umbenennung
except ImportError:  # als Skript gestartet
	umbenennung = None

try:
	from .sicher import darfSchreiben
except ImportError:  # als Skript gestartet (python -I modul.py)
	darfSchreiben = lambda: True
try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

DATEI_NAME = "nvZoom-zonen.json"
DATEI_NAME_ALT = "freieLupe-zonen.json"  # so hieß die Datei im alten Add-on freieLupe: wird beim ersten Zugriff umbenannt (scheitert das, wird sie weiter gelesen)
VERSION = 1
ZONEN_MAX = 40
NAME_MAX = 60
ZONE_MINDEST = 4  # Pixel
WAECHTER_MS = 2000
MELDE_ABSTAND_S = 4.0  # nach einer Meldung für dieselbe Zone mindestens so lange nicht wieder


class Zone(NamedTuple):
	name: str
	links: int  # absolut: Bildschirmpixel; relativ: Abstand von der linken Fensterkante
	oben: int
	rechts: int
	unten: int
	relativ: bool  # True: Maße gelten vom Fenster des Programms aus
	programm: str  # Dateiname des Programms in Kleinbuchstaben, z. B. "notepad.exe" (nur bei relativ nötig)
	aenderungen: bool  # Änderungen melden


# ---------- Reine Logik ----------


def zoneRechteck(zone: Zone, fensterRect=None):
	"""Das Rechteck der Zone auf dem Bildschirm; bei relativen Zonen aus dem Fensterrechteck (links, oben, rechts, unten). None, wenn das Fenster fehlt."""
	if zone.relativ:
		if not fensterRect:
			return None
		fl, fo = fensterRect[0], fensterRect[1]
		return (fl + zone.links, fo + zone.oben, fl + zone.rechts, fo + zone.unten)
	return (zone.links, zone.oben, zone.rechts, zone.unten)


def zoneAusRechteck(name: str, rect, fensterRect=None, programm: str = "", relativ: bool = False, aenderungen: bool = False) -> Zone:
	"""Zone aus einem Bildschirmrechteck; relativ: Maße vom Fenster aus (ohne Fensterrechteck wird die Zone absolut)."""
	l, o, r, u = (int(v) for v in rect)
	programm = (programm or "").strip().lower()
	if relativ and fensterRect and programm:
		fl, fo = int(fensterRect[0]), int(fensterRect[1])
		return Zone(name, l - fl, o - fo, r - fl, u - fo, True, programm, aenderungen)
	return Zone(name, l, o, r, u, False, "", aenderungen)


def waehleZone(zonen, aktuell: int, vorwaerts: bool = True) -> int:
	"""Index der nächsten (oder vorigen) Zone, rundum; -1 ohne Zonen. Ein ungültiger aktueller Index beginnt vorn (bzw. hinten)."""
	n = len(zonen)
	if n == 0:
		return -1
	if not isinstance(aktuell, int) or not 0 <= aktuell < n:
		return 0 if vorwaerts else n - 1
	return (aktuell + (1 if vorwaerts else -1)) % n


def begrenzeIndex(zonen, index) -> int:
	if not zonen:
		return -1
	try:
		return max(0, min(int(index), len(zonen) - 1))
	except (TypeError, ValueError):
		return 0


def eindeutigerName(zonen, name: str) -> str:
	"""Name ohne Leerraum am Rand, gekürzt; bei Doppelten "Name 2", "Name 3" ... Leer ergibt "Zone"."""
	basis = (name or "").strip()[:NAME_MAX].strip() or _("Zone")
	vorhanden = {z.name.lower() for z in zonen}
	kandidat, n = basis, 1
	while kandidat.lower() in vorhanden:
		n += 1
		kandidat = f"{basis} {n}"
	return kandidat


def zoneBeschreibung(zone: Zone) -> str:
	teile = [_("{breite} mal {hoehe} Pixel").format(breite=zone.rechts - zone.links, hoehe=zone.unten - zone.oben)]
	teile.append(_("folgt dem Fenster von {programm}").format(programm=zone.programm) if zone.relativ else _("feste Stelle auf dem Bildschirm"))
	if zone.aenderungen:
		teile.append(_("meldet Änderungen"))
	return ", ".join(teile)


def aenderungMelden(alt, neu, zuletzt: float, jetzt: float, mindestAbstand: float = MELDE_ABSTAND_S) -> bool:
	"""Soll eine Änderung gemeldet werden? alt/neu = Fingerabdrücke (None = noch keiner), zuletzt = Zeit der letzten Meldung."""
	if alt is None or neu is None or alt == neu:
		return False
	return jetzt - zuletzt >= mindestAbstand


def _zahl(wert):
	if isinstance(wert, bool) or not isinstance(wert, (int, float)):
		raise ValueError("keine Zahl")
	return int(wert)


def pruefeZone(d) -> Zone:
	"""Eine Zone aus einem Wörterbuch (aus JSON); wirft ValueError mit einem deutschen Text, wenn sie nicht brauchbar ist."""
	if not isinstance(d, dict):
		raise ValueError(_("Eintrag ist keine Zone"))
	name = d.get("name")
	if not isinstance(name, str) or not name.strip():
		raise ValueError(_("Zone ohne Namen"))
	try:
		l, o, r, u = (_zahl(d.get(k)) for k in ("links", "oben", "rechts", "unten"))
	except ValueError:
		raise ValueError(_("Zone {name}: Maße fehlen oder sind keine Zahlen").format(name=name.strip()[:NAME_MAX])) from None
	if r - l < ZONE_MINDEST or u - o < ZONE_MINDEST:
		raise ValueError(_("Zone {name}: zu klein").format(name=name.strip()[:NAME_MAX]))
	if max(abs(l), abs(o), abs(r), abs(u)) > 100000:
		raise ValueError(_("Zone {name}: Maße unsinnig").format(name=name.strip()[:NAME_MAX]))
	relativ = bool(d.get("relativ", False))
	programm = d.get("programm", "")
	programm = programm.strip().lower() if isinstance(programm, str) else ""
	if relativ and not programm:
		raise ValueError(_("Zone {name}: relativ, aber ohne Programm").format(name=name.strip()[:NAME_MAX]))
	return Zone(name.strip()[:NAME_MAX], l, o, r, u, relativ, programm, bool(d.get("aenderungen", False)))


def pruefeDaten(daten):
	"""Ganze Datei prüfen. Gibt (Liste der brauchbaren Zonen, Liste der Hinweise auf Verworfenes) zurück; wirft nie."""
	hinweise: list[str] = []
	if not isinstance(daten, dict):
		return [], [_("Die Datei hat nicht die erwartete Form")]
	roh = daten.get("zonen")
	if not isinstance(roh, list):
		return [], [_("In der Datei fehlt die Liste der Zonen")]
	zonen: list[Zone] = []
	namen = set()
	for eintrag in roh:
		try:
			z = pruefeZone(eintrag)
		except ValueError as e:
			hinweise.append(str(e))
			continue
		if z.name.lower() in namen:
			hinweise.append(_("Zone {name}: doppelter Name, übersprungen").format(name=z.name))
			continue
		if len(zonen) >= ZONEN_MAX:
			hinweise.append(_("Mehr als {anzahl} Zonen, der Rest wird ignoriert").format(anzahl=ZONEN_MAX))
			break
		namen.add(z.name.lower())
		zonen.append(z)
	return zonen, hinweise


def zuDaten(zonen) -> dict:
	return {"version": VERSION, "zonen": [z._asdict() for z in zonen]}


def ladeText(text: str):
	"""JSON-Text -> (Zonen, Hinweise). Kein gültiges JSON ergibt eine leere Liste und einen Hinweis."""
	try:
		daten = json.loads(text)
	except (ValueError, TypeError):
		return [], [_("Die Datei ist kein gültiges JSON")]
	return pruefeDaten(daten)


def textVon(zonen) -> str:
	return json.dumps(zuDaten(zonen), ensure_ascii=False, indent=1)


def lade(pfad: str):
	"""Zonen aus der Datei; fehlt sie, gibt es eine leere Liste ohne Hinweis."""
	try:
		with open(pfad, "r", encoding="utf-8-sig") as f:
			return ladeText(f.read())
	except FileNotFoundError:
		return [], []
	except (OSError, ValueError):
		return [], [_("Die Datei der Zonen ist nicht lesbar")]


def speichere(pfad: str, zonen) -> bool:
	"""Schreibt erst in eine Nebendatei und ersetzt dann die richtige (so bleibt bei einem Absturz die alte Datei heil)."""
	if not darfSchreiben():  # Secure Mode: nichts auf die Platte
		return False
	tmp = pfad + ".tmp"
	try:
		os.makedirs(os.path.dirname(pfad), exist_ok=True)
		with open(tmp, "w", encoding="utf-8", newline="\n") as f:
			f.write(textVon(zonen))
		os.replace(tmp, pfad)
		return True
	except OSError:
		return False


def _mitUebernahme(ordner: str) -> str:
	if umbenennung is None:
		return os.path.join(ordner, DATEI_NAME)
	return umbenennung.neuOderAlt(os.path.join(ordner, DATEI_NAME), os.path.join(ordner, DATEI_NAME_ALT))


def zonenPfad() -> str:
	"""%APPDATA%\\nvda\\nvZoom-zonen.json - bei portablem NVDA der Konfigurationsordner des laufenden NVDA."""
	try:
		import globalVars

		ordner = globalVars.appArgs.configPath
		if ordner:
			return _mitUebernahme(ordner)
	except Exception:
		pass
	basis = os.environ.get("APPDATA") or os.path.expanduser("~")
	return _mitUebernahme(os.path.join(basis, "nvda"))


# ---------- Windows-Fenster (nur unter Windows) ----------


def _user32():
	import ctypes
	from ctypes import wintypes

	u = ctypes.windll.user32
	u.WindowFromPoint.argtypes = [wintypes.POINT]
	u.WindowFromPoint.restype = wintypes.HWND
	u.GetAncestor.argtypes = [wintypes.HWND, wintypes.UINT]
	u.GetAncestor.restype = wintypes.HWND
	u.GetForegroundWindow.restype = wintypes.HWND
	u.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
	u.IsWindowVisible.argtypes = [wintypes.HWND]
	u.IsIconic.argtypes = [wintypes.HWND]
	u.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
	return u, wintypes


def programmNameVon(hwnd) -> str:
	"""Dateiname des Programms eines Fensters (klein), "" wenn nicht lesbar."""
	import ctypes

	from . import logik

	u, w = _user32()
	pid = w.DWORD()
	u.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
	if not pid.value:
		return ""
	k = ctypes.windll.kernel32
	k.OpenProcess.restype = w.HANDLE
	handle = k.OpenProcess(0x1000, False, pid.value)  # PROCESS_QUERY_LIMITED_INFORMATION
	if not handle:
		return ""
	try:
		puffer = ctypes.create_unicode_buffer(1024)
		groesse = w.DWORD(len(puffer))
		if k.QueryFullProcessImageNameW(handle, 0, puffer, ctypes.byref(groesse)):
			return logik.prozessName(puffer.value)
	finally:
		k.CloseHandle(handle)
	return ""


def fensterRechteckVon(hwnd):
	import ctypes

	u, w = _user32()
	r = w.RECT()
	if u.GetWindowRect(hwnd, ctypes.byref(r)):
		return (r.left, r.top, r.right, r.bottom)
	return None


def fensterUnterPunkt(x: int, y: int):
	"""(Rechteck des Hauptfensters, Programmname) unter dem Bildschirmpunkt; (None, "") wenn keins da ist."""
	u, w = _user32()
	h = u.WindowFromPoint(w.POINT(int(x), int(y)))
	if not h:
		return None, ""
	wurzel = u.GetAncestor(h, 2) or h  # GA_ROOT
	return fensterRechteckVon(wurzel), programmNameVon(wurzel)


def fensterVonProgramm(programm: str):
	"""Rechteck eines sichtbaren Hauptfensters des Programms; das Vordergrundfenster hat Vorrang. None, wenn keins da ist."""
	import ctypes

	u, w = _user32()
	vorn = u.GetForegroundWindow()
	if vorn and programmNameVon(vorn) == programm:
		return fensterRechteckVon(vorn)
	gefunden = []
	aufruf = ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)

	def pruefe(h, _l):
		if u.IsWindowVisible(h) and not u.IsIconic(h) and programmNameVon(h) == programm:
			r = fensterRechteckVon(h)
			if r and r[2] - r[0] > 50 and r[3] - r[1] > 50:
				gefunden.append(r)
				return False
		return True

	u.EnumWindows(aufruf(pruefe), 0)
	return gefunden[0] if gefunden else None


# ---------- Verwaltung im laufenden NVDA ----------


def _log():
	from logHandler import log

	return log


class ZonenVerwaltung:
	"""Gehört zum GlobalPlugin (plugin._zonen): lädt/speichert die Zonen, liest sie vor und überwacht Änderungen."""

	def __init__(self, plugin) -> None:
		self._p = plugin
		self.pfad = zonenPfad()
		self.zonen: list[Zone] = []
		self.aktuell = 0
		self.dialog = None
		self._timer = None
		self._abdruecke: dict[str, str] = {}
		self._gemeldet: dict[str, float] = {}
		self.hinweise: list[str] = []
		self.laden()

	# --- Datei ---

	def laden(self) -> None:
		self.zonen, self.hinweise = lade(self.pfad)
		self.aktuell = begrenzeIndex(self.zonen, self.aktuell) if self.zonen else 0

	def speichern(self) -> bool:
		ok = speichere(self.pfad, self.zonen)
		self.aktualisiereWaechter()
		return ok

	# --- Lage ---

	def rechteckFuer(self, zone: Zone):
		"""Bildschirmrechteck der Zone; None, wenn ihr Programm kein Fenster hat."""
		fenster = fensterVonProgramm(zone.programm) if zone.relativ else None
		return zoneRechteck(zone, fenster)

	# --- Vorlesen ---

	def vorlesen(self, naechste: bool = False) -> None:
		"""Taste Y (aktuelle Zone vorlesen) und Umschalt+Y (nächste Zone wählen und vorlesen)."""
		import ui

		self.laden()
		if not self.zonen:
			ui.message(_("Es ist keine Zone angelegt. Zonen legen Sie im NVDA-Menü Werkzeuge unter Zonen verwalten an."))
			return
		if naechste:
			self.aktuell = waehleZone(self.zonen, self.aktuell, True)
		self.aktuell = begrenzeIndex(self.zonen, self.aktuell)
		self.liesZone(self.zonen[self.aktuell], mitName=naechste)

	def liesZone(self, zone: Zone, mitName: bool = False) -> None:
		import ui

		from . import lesehilfe

		r = self.rechteckFuer(zone)
		if r is None:
			ui.message(_("Zone {name}: Das Programm {programm} hat kein Fenster").format(name=zone.name, programm=zone.programm))
			return
		if not lesehilfe.rechteckGueltigBereich(r):
			ui.message(_("Zone {name} ist nicht im Bild").format(name=zone.name))
			return
		if self._p._mitleser.laeuft:
			self._p._mitleser.stoppe(ansagen=True)
		lesehilfe.liesUndSprich(self._p, r, vorspann=_("Zone {name}.").format(name=zone.name) if mitName else "")

	# --- Änderungen melden ---

	def beschaeftigt(self) -> bool:
		from . import sprichwerkzeug

		return bool(self._p._mitleser.laeuft or sprichwerkzeug._offen is not None or self.dialog is not None)

	def aktualisiereWaechter(self) -> None:
		import wx

		braucht = any(z.aenderungen for z in self.zonen)
		if braucht and self._timer is None:
			self._timer = wx.Timer()
			self._timer.Bind(wx.EVT_TIMER, self._beiTakt)
			self._timer.Start(WAECHTER_MS)
		elif not braucht and self._timer is not None:
			self._timer.Stop()
			self._timer = None
			self._abdruecke.clear()

	def _beiTakt(self, evt) -> None:
		import hashlib

		import tones

		from . import lesehilfe

		if self.beschaeftigt():
			return
		jetzt = time.monotonic()
		for zone in self.zonen:
			if not zone.aenderungen:
				continue
			try:
				r = self.rechteckFuer(zone)
				if r is None or not lesehilfe.rechteckGueltigBereich(r):
					self._abdruecke.pop(zone.name, None)
					continue
				roh = lesehilfe.bildFingerabdruck(r)
				if roh is None:
					continue
				neu = hashlib.md5(roh).hexdigest()
			except Exception:
				_log().debugWarning("NVZoom: Zone nicht überwacht", exc_info=True)
				continue
			alt = self._abdruecke.get(zone.name)
			self._abdruecke[zone.name] = neu
			if aenderungMelden(alt, neu, self._gemeldet.get(zone.name, 0.0), jetzt):
				self._gemeldet[zone.name] = jetzt
				tones.beep(880, 60)
				lesehilfe.liesUndSprich(self._p, r, vorspann=_("Zone {name} hat sich geändert.").format(name=zone.name))
				return  # höchstens eine Meldung je Takt

	def aufraeumen(self) -> None:
		if self._timer is not None:
			self._timer.Stop()
			self._timer = None
		if self.dialog is not None:
			try:
				self.dialog.Destroy()
			except Exception:
				pass
			self.dialog = None


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	import tempfile

	z1 = Zone("Uhr", 100, 50, 300, 90, False, "", False)
	z2 = Zone("Status", 10, 400, 410, 440, True, "notepad.exe", True)
	# absolut / relativ
	assert zoneRechteck(z1) == (100, 50, 300, 90) and zoneRechteck(z1, (5, 5, 9, 9)) == (100, 50, 300, 90), "absolut: Fenster egal"
	assert zoneRechteck(z2, (200, 100, 1000, 700)) == (210, 500, 610, 540) and zoneRechteck(z2) is None and zoneRechteck(z2, None) is None
	assert zoneRechteck(z2, (-1920, 0, 0, 1080)) == (-1910, 400, -1510, 440), "Fenster auf dem linken Bildschirm"
	# Rechteck -> Zone und zurück
	za = zoneAusRechteck("A", (210, 500, 610, 540), (200, 100, 1000, 700), "Notepad.exe", True)
	assert za.relativ and (za.links, za.oben, za.rechts, za.unten) == (10, 400, 410, 440) and zoneRechteck(za, (200, 100, 1000, 700)) == (210, 500, 610, 540)
	assert za.programm == "notepad.exe"
	zb = zoneAusRechteck("B", (1, 2, 30, 40), None, "x.exe", True)
	assert not zb.relativ and zb.programm == "" and zoneRechteck(zb) == (1, 2, 30, 40), "relativ ohne Fenster -> absolut"
	zc = zoneAusRechteck("C", (1, 2, 30, 40), (0, 0, 9, 9), "x.exe", False)
	assert not zc.relativ and zc.programm == ""
	# Zone wählen
	drei = [z1, z2, za]
	assert waehleZone(drei, 0) == 1 and waehleZone(drei, 2) == 0 and waehleZone(drei, 0, False) == 2 and waehleZone([], 0) == -1
	assert waehleZone(drei, 99) == 0 and waehleZone(drei, -1, False) == 2 and waehleZone(drei, None) == 0 and waehleZone([z1], 0) == 0
	assert begrenzeIndex(drei, 9) == 2 and begrenzeIndex(drei, -4) == 0 and begrenzeIndex([], 3) == -1 and begrenzeIndex(drei, "x") == 0
	# Namen
	assert eindeutigerName([], "  Uhr ") == "Uhr" and eindeutigerName([z1], "uhr") == "uhr 2" and eindeutigerName([z1, z1._replace(name="Uhr 2")], "Uhr") == "Uhr 3"
	assert eindeutigerName([], "") == "Zone" and eindeutigerName([], None) == "Zone" and len(eindeutigerName([], "x" * 200)) == NAME_MAX
	assert "feste Stelle" in zoneBeschreibung(z1) and "folgt dem Fenster von notepad.exe" in zoneBeschreibung(z2) and "meldet Änderungen" in zoneBeschreibung(z2) and "400 mal 40" in zoneBeschreibung(z2)
	# Änderung melden: nur bei echter Änderung, nie beim ersten Fingerabdruck, mit Mindestabstand
	assert not aenderungMelden(None, "b", 0, 100) and not aenderungMelden("a", "a", 0, 100) and not aenderungMelden("a", None, 0, 100)
	assert aenderungMelden("a", "b", 0, 100) and not aenderungMelden("a", "b", 98, 100) and aenderungMelden("a", "b", 96, 100)
	# Prüfen von JSON
	gut = {"name": " Uhr ", "links": 1, "oben": 2, "rechts": 100, "unten": 50}
	assert pruefeZone(gut) == Zone("Uhr", 1, 2, 100, 50, False, "", False)
	assert pruefeZone({**gut, "relativ": True, "programm": " Notepad.EXE ", "aenderungen": 1}) == Zone("Uhr", 1, 2, 100, 50, True, "notepad.exe", True)
	for kaputt in (None, 5, [], {}, {**gut, "name": ""}, {**gut, "name": 5}, {**gut, "links": "1"}, {**gut, "links": True}, {**gut, "rechts": 3}, {**gut, "unten": 4},
			{**gut, "links": 10 ** 9}, {**gut, "relativ": True}, {k: v for k, v in gut.items() if k != "oben"}):
		try:
			pruefeZone(kaputt)
			raise AssertionError(f"hätte abgelehnt werden müssen: {kaputt!r}")
		except ValueError as e:
			assert str(e), kaputt
	zonen, hinweise = pruefeDaten({"version": 1, "zonen": [gut, {**gut, "name": "uhr"}, {"name": "x"}, {**gut, "name": "Zwei"}, 7]})
	assert [z.name for z in zonen] == ["Uhr", "Zwei"] and len(hinweise) == 3, (zonen, hinweise)
	assert pruefeDaten([]) == ([], ["Die Datei hat nicht die erwartete Form"]) and pruefeDaten({"zonen": 3})[1] == ["In der Datei fehlt die Liste der Zonen"]
	viele = pruefeDaten({"zonen": [{**gut, "name": f"Z{i}"} for i in range(ZONEN_MAX + 5)]})
	assert len(viele[0]) == ZONEN_MAX and len(viele[1]) == 1
	assert ladeText("das ist kein json") == ([], ["Die Datei ist kein gültiges JSON"]) and ladeText(None)[0] == []
	# Rundreise Text und Datei (mit Umlauten)
	umlaut = [Zone("Größe ändern", -50, 0, 300, 20, True, "word.exe", True), z1]
	assert ladeText(textVon(umlaut)) == (umlaut, [])
	with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(__file__))) as ordner:
		pfad = os.path.join(ordner, "unter", DATEI_NAME)
		assert lade(pfad) == ([], []), "fehlende Datei ist kein Fehler"
		assert speichere(pfad, umlaut) and lade(pfad) == (umlaut, []) and not os.path.exists(pfad + ".tmp")
		assert speichere(pfad, []) and lade(pfad) == ([], [])
		with open(pfad, "wb") as f:
			f.write(b"\xef\xbb\xbf" + textVon(umlaut).encode("utf-8"))  # mit BOM (Notepad)
		assert lade(pfad) == (umlaut, [])
		with open(pfad, "wb") as f:
			f.write(b"\xff\xfe\x00")
		assert lade(pfad)[0] == []
	assert zonenPfad().endswith(DATEI_NAME)
	print("zonen.py: alle Prüfungen bestanden")
