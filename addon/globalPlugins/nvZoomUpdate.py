# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom: meldet beim Start von NVDA, wenn es eine neue Fassung gibt (nur MELDEN, nichts wird selbst installiert).
# Bewusst ein eigenes Plugin, das nichts aus dem Paket nvZoom lädt: Bricht dort etwas beim Laden, kommt die Meldung trotzdem an.
# Vorlage: nvTableUpdate.py (NVTable, automatisches Update); hier lädt das Plugin nur die kleine Datei nvZoom-update.json.
#   {"version": "0.2.27", "file": "nvZoom-0.2.27.nvda-addon", "sha256": "...", "notes": "kurzer Text (optional)", "url": "Download-Seite (optional)"}
# Ablauf: ca. 15 s nach dem Start im Hintergrund prüfen, danach alle 24 h; höchstens EINE Meldung je NVDA-Sitzung.
# Nicht im Secure Mode und nicht in der Store-Fassung von NVDA. Ausschalten: NVDA-Einstellungen > NVZoom > "Beim Start nach neuen Fassungen suchen".
# Die reine Logik (Versionsvergleich, JSON prüfen, Adressen, "übersprungen") läuft auch ohne NVDA:  python -I -X utf8 nvZoomUpdate.py

from __future__ import annotations

import json
import os
import re
import threading
import urllib.request

try:
	import addonHandler
	import config
	import globalPluginHandler
	import globalVars
	import gui
	import ui
	import wx
	from logHandler import log

	_MIT_NVDA = True
	addonHandler.initTranslation()
except ImportError:  # ohne NVDA (Prüfung unten): Texte bleiben, wie sie sind
	_MIT_NVDA = False
	_ = lambda s: s  # noqa: E731

NAME = "nvZoom"
BASIS = "https://openlearnspace.org/"  # nur von hier wird gelesen, nur hierhin wird verwiesen
INFO = BASIS + "nvda/nvZoom-update.json"
SEITE = BASIS + "nvda/"  # Download-Seite, wenn die JSON-Datei keine eigene nennt
HOECHSTENS = 64 * 1024  # die JSON-Datei ist winzig
ZEITLIMIT = 15  # Sekunden
ERSTE_PRUEFUNG = 15 * 1000  # "beim Start", aber NVDA ist dann fertig
ABSTAND = 24 * 60 * 60 * 1000
NOTIZ_LAENGE = 300
ABSCHNITT = "nvZoomUpdate"  # eigener Konfigurationsabschnitt (nicht der von nvZoom, damit dieses Plugin allein läuft)
CONFSPEC = {
	"suchen": "boolean(default=True)",  # Beim Start nach neuen Fassungen suchen
	"uebersprungen": "string(default=\"\")",  # Fassung, die nicht mehr gemeldet werden soll
}


# ---------- reine Logik (ohne NVDA) ----------

_VERSION = re.compile(r"^\s*v?(\d+(?:\.\d+)*)\s*(.*?)\s*$")


def versionSchluessel(text) -> tuple | None:
	"""Vergleichsschlüssel einer Versionsnummer: ((Zahlen ...), 1 = fertige Fassung / 0 = mit Zusatz wie "-test1"); None, wenn keine Zahl am Anfang steht.
	"0.2.25-test1" gilt als etwas kleiner als "0.2.25"; "0.2" und "0.2.0" sind gleich. Nie ein Fehler, auch bei Unsinn."""
	if not isinstance(text, str):
		return None
	m = _VERSION.match(text)
	if not m:
		return None
	zahlen = [int(z) for z in m.group(1).split(".")]
	while len(zahlen) > 1 and zahlen[-1] == 0:
		zahlen.pop()
	return (tuple(zahlen), 0 if m.group(2) else 1)


def istNeuer(angekuendigt, installiert) -> bool:
	"""True nur, wenn die angekündigte Fassung sicher größer ist. Ist eine Nummer unlesbar, wird NICHT gemeldet."""
	neu, alt = versionSchluessel(angekuendigt), versionSchluessel(installiert)
	if neu is None or alt is None:
		return False
	return neu > alt


def adresseErlaubt(url, basis: str = None) -> bool:
	return isinstance(url, str) and url.startswith(basis or BASIS)


def infoPruefen(daten: bytes, basis: str = None) -> dict:
	"""JSON der Ankündigung prüfen. Gibt {"version", "file", "sha256", "notes", "url"} zurück ("url" ist immer eine erlaubte Adresse), sonst ValueError."""
	if len(daten) > HOECHSTENS:
		raise ValueError("Datei zu groß")
	info = json.loads(daten.decode("utf-8"))
	if not isinstance(info, dict):
		raise ValueError("Keine Ankündigung")
	version, datei, pruefsumme = info.get("version"), info.get("file"), info.get("sha256")
	if versionSchluessel(version) is None or not re.fullmatch(r"[0-9A-Za-z._+-]{1,40}", version):
		raise ValueError("Versionsnummer unlesbar")
	if datei != f"{NAME}-{version}.nvda-addon":
		raise ValueError("Unerwarteter Dateiname")
	if not isinstance(pruefsumme, str) or not re.fullmatch(r"[0-9a-fA-F]{64}", pruefsumme):
		raise ValueError("Prüfsumme unlesbar")
	notiz = info.get("notes")
	notiz = " ".join(notiz.split())[:NOTIZ_LAENGE] if isinstance(notiz, str) else ""
	url = info.get("url")
	return {
		"version": version, "file": datei, "sha256": pruefsumme.lower(), "notes": notiz,
		"url": url if adresseErlaubt(url, basis) else (basis or BASIS) + "nvda/",
	}


def sollMelden(info: dict, installierte: list, uebersprungen: str) -> bool:
	"""Soll diese Ankündigung gemeldet werden? installierte = Versionsnummern der gefundenen Fassungen (mehrere bei vorgemerktem Update)."""
	if not installierte:
		return False
	if any(not istNeuer(info["version"], v) for v in installierte):
		return False  # eine gleich neue oder neuere Fassung ist schon da (oder zum Neustart vorgemerkt)
	if versionSchluessel(uebersprungen or "") is not None and not istNeuer(info["version"], uebersprungen):
		return False  # genau diese (oder eine ältere) Fassung hat der Benutzer abgelehnt
	return True


def laden(url: str, basis: str = None) -> bytes:
	"""Lädt die Ankündigung. Weiterleitung auf fremde Adressen und große Dateien werden abgelehnt."""
	basis = basis or BASIS
	if not adresseErlaubt(url, basis):
		raise ValueError("Fremde Adresse")
	with urllib.request.urlopen(url, timeout=ZEITLIMIT) as antwort:
		if not adresseErlaubt(antwort.geturl(), basis):
			raise ValueError("Weiterleitung auf fremde Adresse")
		daten = antwort.read(HOECHSTENS + 1)
	if len(daten) > HOECHSTENS:
		raise ValueError("Datei zu groß")
	return daten


# ---------- NVDA ----------

if _MIT_NVDA:

	config.conf.spec[ABSCHNITT] = CONFSPEC  # dieselbe Zeile steht auf der Einstellungsseite von nvZoom (gleich, darum harmlos)

	def eingeschaltet() -> bool:
		try:
			return config.conf[ABSCHNITT]["suchen"] not in (False, "False")
		except KeyError:
			return True

	def installierteFassungen() -> list | None:
		"""Versionsnummern aller gefundenen Fassungen von nvZoom; None, wenn schon eine zum Installieren vorgemerkt ist (dann fehlt nur der Neustart)."""
		vorhanden = [a for a in addonHandler.getAvailableAddons() if a.name == NAME]
		if any(a.isPendingInstall for a in vorhanden):
			return None
		if any(_ausDemStore(a) for a in vorhanden):
			return None  # aus dem NVDA-Store installiert: dann meldet NVDA selbst beim Start (Add-on-Store, "automaticUpdates"), nicht doppelt
		return [str(a.manifest["version"]) for a in vorhanden]

	def _ausDemStore(addon) -> bool:
		try:
			return getattr(addon, "_addonStoreData", None) is not None
		except Exception:
			return False

	class MeldeDialog(wx.Dialog):
		"""Kleiner Dialog: Herunterladen / Später / Diese Fassung nicht mehr melden. Escape = Später."""

		ID_UEBERSPRINGEN = wx.NewIdRef()

		def __init__(self, eltern, text: str):
			# Translators: Title of the dialog that announces a new NVZoom version.
			super().__init__(eltern, title=_("NVZoom: neue Fassung"))
			haupt = wx.BoxSizer(wx.VERTICAL)
			beschriftung = wx.StaticText(self, label=text)
			beschriftung.Wrap(self.FromDIP(440))
			haupt.Add(beschriftung, flag=wx.ALL, border=12)
			knoepfe = wx.BoxSizer(wx.HORIZONTAL)
			# Translators: Button of the new-version dialog: opens the download page in the browser.
			laden_ = wx.Button(self, wx.ID_OK, label=_("&Herunterladen"))
			# Translators: Button of the new-version dialog: ask again at the next start of NVDA.
			spaeter = wx.Button(self, wx.ID_CANCEL, label=_("&Später"))
			# Translators: Button of the new-version dialog: do not announce this version again.
			nie = wx.Button(self, self.ID_UEBERSPRINGEN, label=_("&Diese Fassung nicht mehr melden"))
			for k in (laden_, spaeter, nie):
				knoepfe.Add(k, flag=wx.RIGHT, border=8)
			haupt.Add(knoepfe, flag=wx.LEFT | wx.RIGHT | wx.BOTTOM, border=12)
			laden_.SetDefault()
			self.SetEscapeId(wx.ID_CANCEL)
			nie.Bind(wx.EVT_BUTTON, lambda e: self.EndModal(self.ID_UEBERSPRINGEN))
			self.SetSizerAndFit(haupt)
			self.CentreOnScreen()

	class GlobalPlugin(globalPluginHandler.GlobalPlugin):
		def __init__(self):
			super().__init__()
			self._uhr = None
			self._gemeldet = False  # je NVDA-Sitzung höchstens einmal
			# Nicht auf Anmelde- und UAC-Bildschirm und nicht in der Store-Fassung von NVDA.
			if not (globalVars.appArgs.secure or config.isAppX):
				self._uhr = wx.CallLater(ERSTE_PRUEFUNG, self._pruefen)

		def terminate(self):
			if self._uhr:
				self._uhr.Stop()
			super().terminate()

		def _pruefen(self):
			self._uhr = wx.CallLater(ABSTAND, self._pruefen)
			if self._gemeldet or not eingeschaltet():
				return
			threading.Thread(target=self._imHintergrund, daemon=True).start()

		def _imHintergrund(self):
			try:
				info = infoPruefen(laden(INFO))
			except Exception:
				log.debugWarning("nvZoom: Update-Prüfung nicht möglich", exc_info=True)
				return
			wx.CallAfter(self._entscheide, info)

		def _entscheide(self, info: dict):
			try:
				if self._gemeldet:
					return
				installiert = installierteFassungen()
				if not installiert:
					return
				try:
					uebersprungen = config.conf[ABSCHNITT]["uebersprungen"]
				except KeyError:
					uebersprungen = ""
				if not sollMelden(info, installiert, uebersprungen):
					return
				self._gemeldet = True
				self._melden(info, max(installiert, key=lambda v: versionSchluessel(v) or ((0,), 0)))
			except Exception:
				log.error("nvZoom: Update-Meldung fehlgeschlagen", exc_info=True)

		def _melden(self, info: dict, alt: str):
			# Translators: Spoken when a new NVZoom version is available (at NVDA start).
			ui.message(_("Es gibt eine neue Fassung von NVZoom: {neu} (installiert: {alt}).").format(neu=info["version"], alt=alt))
			# Translators: Text of the new-version dialog.
			text = _("Es gibt eine neue Fassung von NVZoom: {neu} (installiert: {alt}). Jetzt herunterladen?").format(neu=info["version"], alt=alt)
			if info["notes"]:
				text += "\n\n" + info["notes"]
			gui.mainFrame.prePopup()
			try:
				dialog = MeldeDialog(gui.mainFrame, text)
				dialog.Raise()
				antwort = dialog.ShowModal()
				dialog.Destroy()
			finally:
				gui.mainFrame.postPopup()
			if antwort == wx.ID_OK:
				self._oeffne(info["url"])
			elif antwort == MeldeDialog.ID_UEBERSPRINGEN:
				try:
					config.conf[ABSCHNITT]["uebersprungen"] = info["version"]
				except Exception:
					log.error("nvZoom: Merken der übersprungenen Fassung fehlgeschlagen", exc_info=True)

		@staticmethod
		def _oeffne(url: str):
			if not adresseErlaubt(url):
				return
			try:
				os.startfile(url)
			except Exception:
				import webbrowser

				webbrowser.open(url)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	import http.server
	import socketserver

	# Versionsvergleich
	assert versionSchluessel("0.2.27") == ((0, 2, 27), 1)
	assert versionSchluessel("0.2.25-test1") == ((0, 2, 25), 0)
	assert versionSchluessel("v1.0") == versionSchluessel("1.0.0") == ((1,), 1)
	for unsinn in (None, "", "abc", "-1", 5, "x.1"):
		assert versionSchluessel(unsinn) is None, unsinn
	assert istNeuer("0.2.27", "0.2.26") and istNeuer("0.10.0", "0.9.9") and istNeuer("1.0", "0.2.27")
	assert not istNeuer("0.2.26", "0.2.26") and not istNeuer("0.2.25", "0.2.26") and not istNeuer("0.2", "0.2.0")
	assert istNeuer("0.2.25", "0.2.25-test1") and not istNeuer("0.2.25-test1", "0.2.25") and not istNeuer("0.2.25-test1", "0.2.25-test1")
	assert not istNeuer("kaputt", "0.2.26") and not istNeuer("0.2.27", "kaputt") and not istNeuer(None, None)

	# JSON prüfen
	summe = "a" * 64
	gut = {"version": "0.2.27", "file": "nvZoom-0.2.27.nvda-addon", "sha256": summe.upper()}
	i = infoPruefen(json.dumps(gut).encode())
	assert i["sha256"] == summe and i["notes"] == "" and i["url"] == SEITE
	i = infoPruefen(json.dumps({**gut, "notes": "  Neu:\n  Meldung  ", "url": BASIS + "nvda/x/"}).encode("utf-8"))
	assert i["notes"] == "Neu: Meldung" and i["url"] == BASIS + "nvda/x/"
	assert infoPruefen(json.dumps({**gut, "url": "https://boese.example/"}).encode())["url"] == SEITE
	assert infoPruefen(json.dumps({**gut, "url": "https://openlearnspace.org.boese.example/"}).encode())["url"] == SEITE
	assert len(infoPruefen(json.dumps({**gut, "notes": "x" * 1000}).encode())["notes"]) == NOTIZ_LAENGE
	for schlecht in (
		b"[]", b"kein json", b"\xff\xfe", b"{}", b"x" * (HOECHSTENS + 1),
		json.dumps({**gut, "version": "abc"}).encode(), json.dumps({**gut, "file": "nvZoom-0.2.26.nvda-addon"}).encode(),
		json.dumps({**gut, "file": "../nvZoom-0.2.27.nvda-addon"}).encode(), json.dumps({**gut, "sha256": "12"}).encode(),
		json.dumps({**gut, "version": "0.2.27/../x", "file": "nvZoom-0.2.27/../x.nvda-addon"}).encode(),
	):
		try:
			infoPruefen(schlecht)
		except (ValueError, KeyError):
			pass
		else:
			raise AssertionError(schlecht)

	# übersprungen und installierte Fassungen
	neu = {"version": "0.2.27"}
	assert sollMelden(neu, ["0.2.26"], "") and sollMelden(neu, ["0.2.25-test1"], "")
	assert not sollMelden(neu, ["0.2.27"], "") and not sollMelden(neu, ["0.2.28"], "")
	assert not sollMelden(neu, ["0.2.26", "0.2.27"], "")  # eine Fassung schon da
	assert not sollMelden(neu, [], "")
	assert not sollMelden(neu, ["0.2.26"], "0.2.27") and not sollMelden(neu, ["0.2.26"], "0.2.28")  # abgelehnt (und ältere auch)
	assert sollMelden({"version": "0.2.28"}, ["0.2.26"], "0.2.27")  # eine NOCH neuere wird wieder gemeldet
	assert sollMelden(neu, ["0.2.26"], "Unsinn")

	# lokaler Server: Antwort, Größe, Weiterleitung auf fremde Adresse
	class Handler(http.server.BaseHTTPRequestHandler):
		def log_message(self, *a):
			pass

		def do_GET(self):
			if self.path == "/info.json":
				daten = json.dumps(gut).encode()
			elif self.path == "/gross.json":
				daten = b"x" * (HOECHSTENS + 10)
			elif self.path == "/fremd":
				self.send_response(302)
				self.send_header("Location", f"http://localhost:{self.server.server_address[1]}/info.json")  # anderer Name = fremde Adresse
				self.end_headers()
				return
			elif self.path == "/intern":
				self.send_response(302)
				self.send_header("Location", "/info.json")
				self.end_headers()
				return
			else:
				self.send_error(404)
				return
			self.send_response(200)
			self.end_headers()
			self.wfile.write(daten)

	with socketserver.TCPServer(("127.0.0.1", 0), Handler) as server:
		basis = f"http://127.0.0.1:{server.server_address[1]}/"
		threading.Thread(target=server.serve_forever, daemon=True).start()
		assert infoPruefen(laden(basis + "info.json", basis), basis)["version"] == "0.2.27"
		assert infoPruefen(laden(basis + "intern", basis), basis)["version"] == "0.2.27"  # Weiterleitung innerhalb der Basis ist erlaubt
		for url, grund in ((basis + "gross.json", "zu groß"), (basis + "fremd", "fremde Weiterleitung"), (basis + "fehlt", "404"), ("http://127.0.0.1:1/x", "fremde Adresse")):
			try:
				laden(url, basis)
			except (ValueError, OSError):
				pass
			else:
				raise AssertionError(grund)
		server.shutdown()
	print("nvZoomUpdate: alle Prüfungen bestanden")
