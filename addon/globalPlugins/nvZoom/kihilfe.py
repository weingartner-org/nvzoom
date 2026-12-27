# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
"""KI-Hilfe über ein vorhandenes Add-on (27.12.2026, Schicht X und Umschalt+X): NVZoom macht ein Bild vom Fenster im Vordergrund und gibt es an das
Add-on "AI Content Describer" (Carter Temm und andere, GPL 2). Schlüssel, Anbieter und Anweisung stehen dort; NVZoom kennt sie nicht und ändert dort nichts.

Das Add-on verspricht keine Schnittstelle für andere. Benutzt werden describe_image(file, delete), show_conversation_dialog() und die Modulvariable service.
Fehlt etwas davon, gibt es eine Meldung statt eines Fehlers. Nur das Fenster statt des ganzen Bildschirms: Was sonst noch offen ist, geht nicht mit.

Prüfen: python -I kihilfe.py"""

from __future__ import annotations

import os
import sys
import tempfile
import threading

try:
	from .sprache import _
except ImportError:
	_ = lambda s: s

ADDON = "AIContentDescriber"


def schneide(rechteck, flaeche):
	"""Fensterrechteck (l, o, r, u) auf den virtuellen Bildschirm zuschneiden; None, wenn kaum etwas übrig bleibt."""
	l, o, r, u = max(rechteck[0], flaeche[0]), max(rechteck[1], flaeche[1]), min(rechteck[2], flaeche[2]), min(rechteck[3], flaeche[3])
	return (l, o, r, u) if r - l >= 16 and u - o >= 16 else None


def finde(plugins):
	"""Das laufende Add-on unter den globalen Plugins von NVDA oder None."""
	for p in plugins:
		teile = type(p).__module__.split(".")
		if ADDON in teile[:2] and callable(getattr(p, "describe_image", None)):
			return p
	return None


def zusatzDa(plugin, nvdaStart: float | None = None) -> bool:
	"""Hat das Add-on seine Zusatzdateien seit dem Start von NVDA? Ohne sie läuft es auch, fragt aber bei jedem Start danach. Sind sie erst in dieser Sitzung
	gekommen, fehlt noch der Neustart. Im Zweifel ja."""
	modul = sys.modules.get(type(plugin).__module__)
	try:
		ordner = modul.dependency_checker.get_dependencies_path()
	except Exception:
		return True
	if not os.path.isdir(ordner) or not os.listdir(ordner):
		return False
	if nvdaStart is None:
		try:
			import globalVars

			nvdaStart = float(globalVars.startTime)
		except Exception:
			return True
	return os.path.getctime(ordner) < nvdaStart


def bereit(plugin) -> bool:
	"""Ist dort ein KI-Dienst eingerichtet? Im Zweifel ja: Dann meldet das Add-on selbst, was fehlt."""
	modul = sys.modules.get(type(plugin).__module__)
	if not hasattr(modul, "service"):
		return True
	dienst = modul.service
	try:
		return dienst is not None and bool(getattr(dienst, "is_available", True))
	except Exception:
		return True


def bildVomFenster(rechteck) -> str:
	"""PNG des Bereichs in den Temp-Ordner. Die Lupe selbst ist von Bildschirmfotos ausgenommen, das Bild ist also unvergrößert."""
	import wx

	l, o, r, u = rechteck
	bild = wx.Bitmap(r - l, u - o, 24)
	ziel, quelle = wx.MemoryDC(bild), wx.ScreenDC()
	ziel.Blit(0, 0, r - l, u - o, quelle, l, o)
	ziel.SelectObject(wx.NullBitmap)
	griff, pfad = tempfile.mkstemp(prefix="nvzoom-ki-", suffix=".png")
	os.close(griff)
	if not bild.SaveFile(pfad, wx.BITMAP_TYPE_PNG):
		os.remove(pfad)
		raise OSError("Bild nicht gespeichert")
	return pfad


class KiMixin:
	"""Teil des GlobalPlugin (__init__.py)."""

	_kiFaden = None

	_kiDlg = None
	_kiTimer = None

	def _kiAn(self) -> bool:
		import config

		from . import programme

		return programme.leseBasis(config.conf, "kiHilfe", False)

	def _kiSetze(self, an: bool, offen: bool = False) -> None:
		"""an = KI-Hilfe benutzen; offen = das Einrichten nach dem Neustart von NVDA fortsetzen."""
		import config
		from logHandler import log

		from . import programme

		programme.schreibeBasis(config.conf, "kiHilfe", an)
		programme.schreibeBasis(config.conf, "kiEinrichtenOffen", offen)
		try:
			config.conf.save()
		except Exception:
			log.error("NVZoom: Einstellung der KI-Hilfe nicht gespeichert", exc_info=True)

	def _kiInit(self) -> None:
		"""Beim Laden des Add-ons: nur wenn der Assistent auf den Neustart wartet, geht er in einem ruhigen Augenblick weiter."""
		import config
		import wx

		from . import programme, sicher

		if sicher.darfSchreiben() and programme.leseBasis(config.conf, "kiEinrichtenOffen", False):
			self._kiVersuche = 0
			self._kiTimer = wx.CallLater(6000, self._kiFortsetzen)

	def _kiFortsetzen(self) -> None:
		import globalPluginHandler
		import wx

		self._kiTimer = None
		self._kiVersuche += 1
		p = finde(globalPluginHandler.runningPlugins)
		if p is not None and zusatzDa(p) and not self._andererDialogOffen():  # sonst läge der Assistent über der Frage des Add-ons nach den Zusatzdateien
			self._kiSetze(True)
			self._kiEinrichten("fortsetzen")
		elif self._kiVersuche < 200:  # rund 5 Minuten; sonst beim nächsten Start wieder
			self._kiTimer = wx.CallLater(1500, self._kiFortsetzen)

	def _kiAufraeumen(self) -> None:
		t, self._kiTimer = self._kiTimer, None
		if t is not None:
			t.Stop()
		d, self._kiDlg = self._kiDlg, None
		if d is not None:
			d.fertig = True
			d.Destroy()

	def _kiUmschalten(self, an: bool) -> None:
		"""Von der Einstellungsseite: Beim Einschalten kommt der Assistent, wenn noch etwas fehlt."""
		import globalPluginHandler
		import wx

		self._kiSetze(an)
		p = finde(globalPluginHandler.runningPlugins)
		if an and (p is None or not zusatzDa(p) or not bereit(p)):
			wx.CallLater(600, self._kiEinrichten)  # erst, wenn das Einstellungsfenster zu ist

	def _kiEinrichten(self, stand: str = "") -> None:
		import gui

		from . import kiassistent, sicher

		if not sicher.darfSchreiben():
			return
		if self._kiDlg is not None:
			self._kiDlg.Raise()
			return
		gui.mainFrame.prePopup()
		try:
			self._kiDlg = d = kiassistent.oeffne(gui.mainFrame, stand or kiassistent.addonStand(), self._kiAssistentEnde)
			d.Show()
			d.Raise()
			d.text.SetFocus()
			d.sage(d.text.GetValue())
		finally:
			gui.mainFrame.postPopup()

	def _kiAssistentEnde(self, eingerichtet: bool, warten: bool) -> None:
		import ui

		self._kiDlg = None
		self._kiSetze(eingerichtet or warten, offen=warten)
		if not eingerichtet and not warten:
			ui.message(_("Einrichtung abgebrochen. Die KI-Hilfe ist aus."))

	def _kiAddon(self):
		"""Das KI-Add-on oder None (dann ist schon gesagt, was fehlt, oder der Assistent geht auf)."""
		import globalPluginHandler
		import ui

		from . import sicher

		if sicher.istSicher():
			ui.message(_("Die KI-Hilfe gibt es auf dem Anmeldebildschirm nicht."))
			return None
		if not self._kiAn():
			ui.message(_("Die KI-Hilfe ist ausgeschaltet. Sie schalten sie in den Einstellungen von NVDA ein, Kategorie NVZoom, ganz unten."))
			return None
		p = finde(globalPluginHandler.runningPlugins)
		if p is None or not zusatzDa(p) or not bereit(p):
			self._kiEinrichten()
			return None
		return p

	def script_kiBeschreiben(self, gesture) -> None:
		"""Schicht, X: Bild des Fensters im Vordergrund von der KI beschreiben lassen."""
		import api
		import ui
		from logHandler import log

		p = self._kiAddon()
		if p is None:
			return
		if self._kiFaden is not None and self._kiFaden.is_alive():
			ui.message(_("Die KI arbeitet noch"))
			return
		try:
			if p.is_screen_curtain_running():
				ui.message(_("Der Bildschirmvorhang von NVDA ist an. Bitte zuerst ausschalten, sonst ist das Bild schwarz."))
				return
		except Exception:
			log.debugWarning("NVZoom: Bildschirmvorhang nicht abfragbar", exc_info=True)
		try:
			fenster = api.getForegroundObject()
			bereich = schneide(self._kiFensterRechteck(fenster.windowHandle), self._kiFlaeche())
			if bereich is None:
				ui.message(_("Dieses Fenster ist nicht zu sehen"))
				return
			pfad = bildVomFenster(bereich)
		except Exception:
			log.error("NVZoom: kein Bild für die KI-Hilfe", exc_info=True)
			ui.message(_("Das Bild vom Fenster konnte nicht gemacht werden"))
			return
		ui.message(_("Bild an die KI: {fenster}").format(fenster=fenster.name or _("Fenster ohne Namen")))
		self._kiFaden = threading.Thread(target=self._kiSchicken, args=(p, pfad), name="NVZoom-KI", daemon=True)
		self._kiFaden.start()

	@staticmethod
	def _kiSchicken(p, pfad: str) -> None:
		"""Eigener Faden: Das Add-on wartet hier auf die Antwort, zeigt sie selbst und löscht danach das Bild."""
		import ui
		import wx
		from logHandler import log

		try:
			p.describe_image(pfad, delete=True)
		except Exception:
			log.error("NVZoom: AI Content Describer hat das Bild nicht angenommen", exc_info=True)
			wx.CallAfter(ui.message, _("Das Add-on AI Content Describer hat das Bild nicht angenommen. Vielleicht passt seine Fassung nicht zu NVZoom."))
			try:
				os.remove(pfad)
			except OSError:
				pass

	def script_kiFrage(self, gesture) -> None:
		"""Schicht, Umschalt+X: Gesprächsfenster des Add-ons für Rückfragen zum letzten Bild."""
		import ui
		from logHandler import log

		p = self._kiAddon()
		if p is None:
			return
		try:
			p.show_conversation_dialog()
		except Exception:
			log.error("NVZoom: Gespräch von AI Content Describer geht nicht auf", exc_info=True)
			ui.message(_("Das Fenster für Rückfragen geht nicht auf. Versuchen Sie die Taste des Add-ons: NVDA+Alt+C."))

	@staticmethod
	def _kiFlaeche():
		import ctypes

		m = ctypes.windll.user32.GetSystemMetrics
		l, o = m(76), m(77)
		return l, o, l + m(78), o + m(79)

	@staticmethod
	def _kiFensterRechteck(hwnd):
		"""Sichtbarer Rahmen ohne Schatten."""
		import ctypes
		from ctypes import wintypes

		r = wintypes.RECT()
		h = wintypes.HWND(hwnd)
		if ctypes.WinDLL("dwmapi").DwmGetWindowAttribute(h, wintypes.DWORD(9), ctypes.byref(r), wintypes.DWORD(ctypes.sizeof(r))) != 0:
			ctypes.WinDLL("user32").GetWindowRect(h, ctypes.byref(r))
		return r.left, r.top, r.right, r.bottom


if __name__ == "__main__":
	import types

	assert schneide((-8, -8, 1928, 1088), (0, 0, 1920, 1080)) == (0, 0, 1920, 1080)
	assert schneide((-1900, 10, -100, 500), (-1920, 0, 1920, 1080)) == (-1900, 10, -100, 500)  # Bildschirm links vom Hauptbildschirm
	assert schneide((-32000, -32000, -31840, -31972), (0, 0, 1920, 1080)) is None  # verkleinertes Fenster
	modul = types.ModuleType("globalPlugins.AIContentDescriber")
	Echt = type("GlobalPlugin", (), {"__module__": modul.__name__, "describe_image": lambda self, file, delete=False: None})
	Alt = type("GlobalPlugin", (), {"__module__": modul.__name__})  # Fassung ohne die Funktion
	Fremd = type("GlobalPlugin", (), {"__module__": "globalPlugins.nvTable", "describe_image": lambda self: None})
	sys.modules[modul.__name__] = modul
	e = Echt()
	assert finde([Fremd(), e]) is e and finde([Fremd(), Alt()]) is None and finde([]) is None
	assert zusatzDa(e)  # Fassung ohne dependency_checker: im Zweifel ja
	with tempfile.TemporaryDirectory() as t:
		modul.dependency_checker = types.SimpleNamespace(get_dependencies_path=lambda: os.path.join(t, "aic"))
		assert not zusatzDa(e)
		os.mkdir(os.path.join(t, "aic"))
		assert not zusatzDa(e)
		open(os.path.join(t, "aic", "x"), "w").close()
		jetzt = os.path.getctime(os.path.join(t, "aic"))
		assert zusatzDa(e, jetzt + 5) and not zusatzDa(e, jetzt - 5)  # erst nach dem Start von NVDA geladen: noch nicht bereit
	assert bereit(e)  # keine Variable service: im Zweifel ja
	modul.service = None
	assert not bereit(e)
	modul.service = types.SimpleNamespace(is_available=False)
	assert not bereit(e)
	modul.service = types.SimpleNamespace(is_available=True)
	assert bereit(e)
	print("kihilfe.py: alle Prüfungen bestanden")
