# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Welle 1B: Komfort-Funktionen des Add-ons (Mixin für die Klasse GlobalPlugin in __init__.py)
#
# Start mit NVDA, feste Zoomschritte, Ausrichtung "innerhalb der Kante", stetiges Scrollen, Mitte, Ansicht merken,
# feinere Verfolgung (Menüs, Steuerelemente, Text, Tooltips, Meldungen), Anzeigebedingung für Schreibmarke und Fokus-Rahmen, Systeminfo.
# Die reine Logik (ohne NVDA, mit Prüfungen) steht in logik.py; hier steht nur das, was NVDA und die Maschine anfasst.
# Die Skripte hier haben KEINEN @script-Dekorator: sie gehören zur Lupen-Schicht (wie script_verschiebenHoch) und stehen nicht in "Eingaben zuweisen".

import ctypes
import json
import os
import platform
import sys
import time

import addonHandler
import api
import tones
import ui
import wx
from logHandler import log

from . import bildschirme
from . import logik
from . import sicher
from . import umbenennung
try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

_AUTOSTART_MS = 2500  # so lange nach dem Laden des Add-ons wartet der Start der Lupe, bis NVDA fertig gestartet ist
_ZUSTAND_PFAD: str | None = None  # nur für die Prüfungen: anderer Ort für die Zustandsdatei
_DURCH = object()  # _scrollGetScript: die Taste normal weiterverarbeiten


def _zustandsPfad() -> str:
	if _ZUSTAND_PFAD:
		return _ZUSTAND_PFAD
	return os.path.join(umbenennung.datenOrdner(), "zustand.json")


def _zahlText(wert: float) -> str:
	"""4.0 -> "4", 3.5 -> "3,5", 1.25 -> "1,25"."""
	return f"{wert:.2f}".rstrip("0").rstrip(".").replace(".", ",")


def _meldungsLaenge(obj) -> int:
	"""Anzahl Zeichen des Meldungstextes (Name und Wert des Objekts) für die automatische Anzeigedauer; 0, wenn nichts lesbar ist."""
	laenge = 0
	for name in ("name", "value"):
		try:
			t = getattr(obj, name, None)
		except Exception:
			t = None
		if isinstance(t, str):
			laenge += len(t)
	return laenge


class KomfortMixin:
	"""Wird in GlobalPlugin eingemischt: braucht self._dll, self._einstellungen, self._laeuft(), self._holeAusschnitt(), self._bildschirmVon(),
	self._eingefroren, self._uebersichtAn, self._letzteKoordinaten, self._starte(), self._setzeGleiten() und self._meldeFehlendeDll()."""

	# ------------------------------------------------------------------------------------------------------------
	# Zustand

	def _komfortInit(self) -> None:
		self._autostartTimer = None
		self._zuletztGeschrieben: bool | None = None
		self._scrollAktiv = False
		self._scroll: dict | None = None
		self._scrollTimer = None
		self._scrollTasteAktuell = None
		self._ansichtMerk: tuple[int, int, float] | None = None  # (Mitte x, Mitte y, Zoom), nur im Arbeitsspeicher
		self._meldungTimer = None
		self._meldungRueck: dict | None = None
		self._wannZustand = {"marke": {"wert": None, "seit": 0.0}, "rahmen": {"wert": None, "seit": 0.0}}

	def _komfortAufraeumen(self) -> None:
		"""Beim Beenden des Add-ons: alle Zeitgeber anhalten."""
		self._scrollStopp(leise=True)
		self._meldungAbbrechen()
		self._haltCallLater("_autostartTimer")

	def _haltCallLater(self, name: str) -> None:
		t = getattr(self, name, None)
		setattr(self, name, None)
		if t is not None:
			try:
				t.Stop()
			except Exception:
				pass

	def _wendeKomfortAn(self) -> None:
		"""Nach Einstellungs- oder Profilwechsel: laufendes Scrollen und eine offene Meldung beenden, Anzeigebedingung neu bewerten."""
		self._scrollStopp(leise=True)
		self._meldungAbbrechen()
		for z in self._wannZustand.values():
			z["wert"] = None

	# ------------------------------------------------------------------------------------------------------------
	# 1. Lupe beim Start von NVDA

	def _liesZustand(self) -> bool:
		"""War die Lupe beim letzten Beenden von NVDA an? (Zustandsdatei, bewusst nicht in der Konfiguration: dort würde ein Programmprofil mitschreiben.)
		Auf sicheren Bildschirmen gibt es keine Zustandsdatei (anderes Konto, nichts wird geschrieben): "wie beim Beenden" heißt dort an."""
		if sicher.istSicher():
			return True
		try:
			with open(_zustandsPfad(), encoding="utf-8") as datei:
				return bool(json.load(datei).get("laeuft", False))
		except (OSError, ValueError, AttributeError):
			return False

	def _merkeLaeuft(self, an: bool) -> None:
		"""Merkt, ob die Lupe an ist (für "wie beim Beenden"). Schreibt nur bei Änderung; Fehler sind leise."""
		an = bool(an)
		if an == self._zuletztGeschrieben or not sicher.darfSchreiben():
			return
		self._zuletztGeschrieben = an
		try:
			pfad = _zustandsPfad()
			os.makedirs(os.path.dirname(pfad), exist_ok=True)
			with open(pfad, "w", encoding="utf-8") as datei:
				json.dump({"laeuft": an}, datei)
		except OSError:
			log.debugWarning("NVZoom: Zustand der Lupe nicht gespeichert", exc_info=True)

	def _autostartPlanen(self) -> None:
		"""Im Konstruktor: soll die Lupe mit NVDA starten, wartet ein Zeitgeber, bis NVDA fertig ist (die Hauptschleife läuft erst danach)."""
		try:
			if self._dll is None:
				return
			if not logik.startSoll(self._einstellungen["beimStart"], self._liesZustand()):
				return
			self._autostartTimer = wx.CallLater(_AUTOSTART_MS, self._autostart)
		except Exception:
			log.error("NVZoom: Start mit NVDA nicht geplant", exc_info=True)

	def _autostart(self) -> None:
		self._autostartTimer = None
		try:
			if self._dll is None or self._laeuft():
				return
			self._starte(leise=True)
		except Exception:
			log.error("NVZoom: Start mit NVDA fehlgeschlagen", exc_info=True)

	# ------------------------------------------------------------------------------------------------------------
	# 2. Feste Zoomschritte

	def _aendereZoom(self, hoch: bool) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		alt = float(einst["zoom"])
		if hoch and not self._laeuft():
			# Wie NVDAs eigene Lupe: Zoom hoch bei ausgeschalteter Lupe startet sie (sonst hörte man nur "2-fach" und sah nichts);
			# mit dem eingestellten Zoom, bei 1-fach mit dem gemerkten (_starte)
			self._starte()
			return
		zoom = logik.naechsterZoom(alt, hoch, einst["zoomSchritte"], einst["zoomEigene"])
		einst["zoom"] = zoom
		if self._laeuft():
			self._dll.lm_setzeZoom(zoom)
		if abs(zoom - alt) < 1e-9:
			tones.beep(220, 60)  # am Ende der Stufen (1 oder 64)
		ui.message(_("{zoom}-fach").format(zoom=_zahlText(zoom)))

	def _zoomAuf(self, zoom: float) -> None:
		"""Feste Vergrößerung (Sprachbefehl "Zoom vier"); schaltet die Lupe ein, wenn sie aus ist."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		self._einstellungen["zoom"] = zoom
		if self._laeuft():
			self._dll.lm_setzeZoom(zoom)
			ui.message(_("{zoom}-fach").format(zoom=_zahlText(zoom)))
		else:
			self._starte()

	# ------------------------------------------------------------------------------------------------------------
	# 3. Ausrichtung "innerhalb der Kante"

	def _verfolgungsRand(self, istMarke: bool):
		"""Rand in Prozent, ab dem die Ansicht nachrückt, oder None = zentriert (logik.verfolgungsRand)."""
		if not getattr(self._dll, "textNeuVerfuegbar", False):
			return None
		einst = self._einstellungen
		return logik.verfolgungsRand(istMarke, bool(einst["schreibmarkeRuhig"]), einst["ausrichtung"], einst["ausrichtungRand"])

	def _kanteNeueMitte(self, punkt, ort, istEcke: bool, rand):
		"""Neue Mitte der Ansicht für den Punkt/das Objekt; None = nichts zu tun; "unbekannt" = der Ausschnitt ist nicht lesbar (dann zentriert der Aufrufer wie bisher)."""
		ausschnitt = self._holeAusschnitt()
		if ausschnitt is None:
			return "unbekannt"
		ziel = logik.fokusZielRechteck(punkt, ort, istEcke)
		return logik.kanteMitte(ausschnitt, ziel, rand)

	# ------------------------------------------------------------------------------------------------------------
	# Hilfen für Ansicht, Maus

	def _mausPos(self):
		try:
			from ctypes import wintypes

			p = wintypes.POINT()
			if ctypes.windll.user32.GetCursorPos(ctypes.byref(p)):
				return (int(p.x), int(p.y))
		except Exception:
			pass
		return None

	def _ansichtLage(self, aendert: bool = True):
		"""(ausschnitt, bildschirm, mitte, groesse) der Ansicht oder None (dann ist schon etwas angesagt). aendert: die Ansicht soll bewegt werden (nicht bei Einfrieren)."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return None
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return None
		if not getattr(self._dll, "textNeuVerfuegbar", False):  # lm_holeAusschnitt kam mit "Schrift neu zeichnen"
			ui.message(_("Diese Lupenmaschine kann die Ansicht nicht verschieben"))
			return None
		if aendert and self._eingefroren:
			ui.message(_("Ansicht ist eingefroren"))
			return None
		ausschnitt = self._holeAusschnitt()
		if ausschnitt is None:
			return None
		l, o, r, u = ausschnitt
		mitte = ((l + r) / 2.0, (o + u) / 2.0)
		bildschirm = self._bildschirmVon(int(mitte[0]), int(mitte[1]))
		if bildschirm is None:
			return None
		return ausschnitt, bildschirm, mitte, (r - l, u - o)

	def _setzeMitte(self, x: int, y: int) -> None:
		"""Ansicht an die neue Mitte setzen (gleitet sanft). Die Maus wird dabei nicht mitgenommen."""
		if getattr(self._dll, "mausMitfuehrenVerfuegbar", False):
			self._dll.lm_setzeMausMitfuehren(0)
		self._dll.lm_setzeFokus(int(x), int(y))

	# ------------------------------------------------------------------------------------------------------------
	# 4. Stetiges Scrollen, Mitte, Ansicht merken

	def _scrollStarten(self, richtung: str) -> None:
		lage = self._ansichtLage(True)
		if lage is None:
			return
		_ausschnitt, bildschirm, mitte, groesse = lage
		self._scroll = {
			"richtung": richtung, "mitte": mitte, "groesse": groesse, "bildschirm": bildschirm,
			"zeit": time.monotonic(), "maus": self._mausPos(),
		}
		self._scrollAktiv = True
		if getattr(self._dll, "gleitenVerfuegbar", False):
			self._dll.lm_setzeGleiten(0)  # sonst gleitet jeder kleine Schritt für sich und die Bewegung ruckelt
		if getattr(self._dll, "mausMitfuehrenVerfuegbar", False):
			self._dll.lm_setzeMausMitfuehren(0)  # sonst zieht die Maschine die Maus mit und das Scrollen hielte wegen "Mausbewegung" an
		tones.beep(660, 30)
		self._scrollTimerStarten()

	def _scrollTimerStarten(self) -> None:
		timer = wx.Timer()
		timer.Bind(wx.EVT_TIMER, lambda e: self._scrollTick())
		timer.Start(logik.SCROLL_TAKT_MS)
		self._scrollTimer = timer

	def _scrollTick(self) -> None:
		if not self._scrollAktiv or self._scroll is None:
			return
		try:
			if not self._laeuft() or self._eingefroren:
				self._scrollStopp(leise=True)
				return
			s = self._scroll
			jetzt = time.monotonic()
			dt = jetzt - s["zeit"]
			s["zeit"] = jetzt
			if logik.mausBewegt(s["maus"], self._mausPos()):
				self._scrollStopp(leise=True)  # der Nutzer hat die Maus bewegt: die Maus führt wieder
				return
			x, y, bewegt = logik.scrollSchritt(
				s["mitte"], s["richtung"], logik.scrollTempoPx(self._einstellungen["scrollTempo"]), dt, s["bildschirm"], s["groesse"],
			)
			if not bewegt:
				tones.beep(220, 60)  # am Rand: tiefer Ton und Halt
				self._scrollStopp(leise=True)
				return
			s["mitte"] = (x, y)
			self._setzeMitte(round(x), round(y))
		except Exception:
			log.error("NVZoom: Fehler beim stetigen Scrollen", exc_info=True)
			self._scrollStopp(leise=True)

	def _scrollStopp(self, leise: bool = True) -> None:
		"""Scrollen beenden (sicher mehrfach aufrufbar). Das sanfte Gleiten wird wieder eingeschaltet."""
		war = self._scrollAktiv
		self._scrollAktiv = False
		self._scroll = None
		timer, self._scrollTimer = self._scrollTimer, None
		if timer is not None:
			try:
				if timer.IsRunning():
					timer.Stop()
			except Exception:
				pass
		if war and self._dll is not None:
			try:
				self._setzeGleiten()
			except Exception:
				log.debugWarning("NVZoom: Gleiten nach dem Scrollen nicht zurückgesetzt", exc_info=True)
		if war and not leise:
			tones.beep(440, 30)

	def _scrollRichtung(self, richtung: str) -> None:
		"""Während des Scrollens mit Strg+Umschalt+Pfeil: Richtung wechseln (dieselbe Richtung: nichts)."""
		if self._scroll is not None and self._scroll["richtung"] != richtung:
			self._scroll["richtung"] = richtung

	def _scrollTempoAendern(self, schritt: int) -> None:
		einst = self._einstellungen
		alt = logik.scrollTempoStufe(einst["scrollTempo"])
		neu = logik.scrollTempoStufe(alt + schritt)
		if neu == alt:
			tones.beep(220, 60)
		einst["scrollTempo"] = neu
		ui.message(_("Tempo {stufe} von {anzahl}").format(stufe=neu, anzahl=len(logik.SCROLL_TEMPO_PX)))

	def _scrollGetScript(self, gesture):
		"""Aus getScript, solange gescrollt wird: Plus/Minus ändern das Tempo, Strg+Umschalt+Pfeil wechselt die Richtung, Escape hält an (diese Tasten werden
		verbraucht). Jede andere Taste hält das Scrollen an und wirkt dann ganz normal (Rückgabe _DURCH). Umschalttasten allein tun nichts."""
		if getattr(gesture, "isModifier", False):
			return _DURCH
		art = logik.scrollTaste(getattr(gesture, "normalizedIdentifiers", ()))
		if art is None:
			self._scrollStopp(leise=True)
			return _DURCH
		self._scrollTasteAktuell = art
		return self.script_scrollTaste

	def script_scrollTaste(self, gesture) -> None:
		"""Führt die Taste aus, die _scrollGetScript erkannt hat (Tempo, Richtung, Escape)."""
		art, wert = self._scrollTasteAktuell or (None, None)
		if art == "tempo":
			self._scrollTempoAendern(int(wert))
		elif art == "richtung":
			self._scrollRichtung(str(wert))
		elif art == "stopp":
			self._scrollStopp(leise=False)

	def script_scrollenHoch(self, gesture) -> None:
		self._scrollStarten("Hoch")

	def script_scrollenRunter(self, gesture) -> None:
		self._scrollStarten("Runter")

	def script_scrollenLinks(self, gesture) -> None:
		self._scrollStarten("Links")

	def script_scrollenRechts(self, gesture) -> None:
		self._scrollStarten("Rechts")

	def script_mitteSpringen(self, gesture) -> None:
		"""Pos1 in der Schicht: die Ansicht in die Mitte des Bildschirms, auf dem sie gerade liegt."""
		lage = self._ansichtLage(True)
		if lage is None:
			return
		_ausschnitt, bildschirm, _mitte, _groesse = lage
		x, y = logik.bildschirmMitte(bildschirm)
		self._setzeMitte(x, y)
		ui.message(_("Ansicht in der Bildschirmmitte"))

	def script_ansichtMerken(self, gesture) -> None:
		"""G in der Schicht: Mitte und Vergrößerung merken (nur im Arbeitsspeicher)."""
		lage = self._ansichtLage(False)
		if lage is None:
			return
		mitte = lage[2]
		zoom = float(self._dll.lm_holeZoom())
		self._ansichtMerk = (int(round(mitte[0])), int(round(mitte[1])), zoom)
		ui.message(_("Ansicht gemerkt, {zoom}-fach").format(zoom=_zahlText(zoom)))

	def script_ansichtZurueck(self, gesture) -> None:
		"""Umschalt+G in der Schicht: die gemerkte Ansicht (Zoom und Mitte) wiederherstellen."""
		if self._ansichtMerk is None:
			ui.message(_("Noch keine Ansicht gemerkt. Mit G merken."))
			return
		lage = self._ansichtLage(True)
		if lage is None:
			return
		x, y, zoom = self._ansichtMerk
		if abs(float(self._dll.lm_holeZoom()) - zoom) > 1e-6:
			self._einstellungen["zoom"] = zoom
			self._dll.lm_setzeZoom(zoom)
		self._setzeMitte(x, y)
		ui.message(_("Gemerkte Ansicht, {zoom}-fach").format(zoom=_zahlText(zoom)))

	# ------------------------------------------------------------------------------------------------------------
	# 5. Verfolgung feiner

	def _verfolgungErlaubt(self, obj) -> bool:
		"""Darf die Lupe diesem Fokus-Objekt folgen? Nach Art: Menüeintrag, editierbarer Text/Dokument, sonst Steuerelement."""
		modus = logik.lupeFolgtBegrenze(self._einstellungen["lupeFolgt"])
		if modus == 0:
			return True
		try:
			import controlTypes

			rolle = getattr(getattr(obj, "role", None), "name", "") or ""
			editierbar = controlTypes.State.EDITABLE in obj.states
		except Exception:
			return True  # nichts Genaues bekannt: lieber folgen
		return logik.lupeFolgtErlaubt(modus, logik.verfolgungsArt(rolle, editierbar))

	def event_alert(self, obj, nextHandler) -> None:
		self._beiMeldung(obj, "meldung")
		nextHandler()

	# nextHandler() immer OHNE Werte: NVDA reicht die Zusatzwerte (notificationKind ...) selbst weiter. Mit Werten gab es einen TypeError,
	# und NVDA sagte die Meldung (z. B. Lautstärke) nicht mehr an.
	def event_UIA_notification(self, obj, nextHandler, *args, **kwargs) -> None:
		self._beiMeldung(obj, "meldung")
		nextHandler()

	def event_UIA_systemAlert(self, obj, nextHandler, *args, **kwargs) -> None:
		self._beiMeldung(obj, "meldung")
		nextHandler()

	def event_UIA_toolTipOpened(self, obj, nextHandler, *args, **kwargs) -> None:
		self._beiMeldung(obj, "tooltip")
		nextHandler()

	def event_UIA_window_windowOpen(self, obj, nextHandler, *args, **kwargs) -> None:
		# Nur Toast-Fenster der Windows-Benachrichtigungen (alle anderen Fenster interessieren hier nicht)
		try:
			if self._einstellungen["meldungenSpringen"] and getattr(obj.appModule, "appName", "") in ("shellexperiencehost", "notificationhost"):
				self._beiMeldung(obj, "meldung")
		except Exception:
			pass
		nextHandler()

	def event_show(self, obj, nextHandler, *args, **kwargs) -> None:
		# Tooltips der klassischen Fenster (NVDA meldet sie als "show"); alles andere ignorieren
		try:
			if self._einstellungen["meldungenSpringen"] and getattr(getattr(obj, "role", None), "name", "") == "TOOLTIP":
				self._beiMeldung(obj, "tooltip")
		except Exception:
			pass
		nextHandler()

	def _beiMeldung(self, obj, art: str) -> None:
		"""Eine Meldung oder ein Tooltip erscheint: die Ansicht gleitet kurz hin und danach zurück (wenn der Nutzer inzwischen nichts bewegt hat)."""
		try:
			einst = self._einstellungen
			if not einst["meldungenSpringen"]:
				return
			if self._dll is None or not self._laeuft() or self._eingefroren or self._uebersichtAn or self._scrollAktiv:
				return
			if not getattr(self._dll, "textNeuVerfuegbar", False):
				return
			ausschnitt = self._holeAusschnitt()
			if ausschnitt is None:
				return
			mitteAlt = ((ausschnitt[0] + ausschnitt[2]) / 2.0, (ausschnitt[1] + ausschnitt[3]) / 2.0)
			ort = getattr(obj, "location", None)
			if not ort:
				return
			bildschirm = self._bildschirmVon(int(ort[0] + ort[2] // 2), int(ort[1] + ort[3] // 2))
			breite, hoehe = (bildschirm[2] - bildschirm[0], bildschirm[3] - bildschirm[1]) if bildschirm else (0, 0)
			rect = logik.meldungRechteck(tuple(ort), breite, hoehe)
			if rect is None:
				return
			neu = logik.meldungMitte(ausschnitt, rect)
			if neu is None:
				return
			if self._meldungRueck is not None:  # schon unterwegs (zweite Meldung): die erste Ausgangslage bleibt die Rückkehr
				vorher = self._meldungRueck["vorher"]
				self._haltCallLater("_meldungTimer")
			else:
				vorher = (int(round(mitteAlt[0])), int(round(mitteAlt[1])))
			groesse = (ausschnitt[2] - ausschnitt[0], ausschnitt[3] - ausschnitt[1])
			bs = self._bildschirmVon(neu[0], neu[1]) or bildschirm
			soll = logik.begrenzeMitte(neu, bs, groesse) if bs else neu
			self._setzeMitte(neu[0], neu[1])
			self._meldungRueck = {"vorher": vorher, "soll": soll, "fokus": self._letzteKoordinaten, "maus": self._mausPos()}
			self._meldungTimer = wx.CallLater(logik.meldungDauerAuto(_meldungsLaenge(obj)) * 1000, self._meldungZurueck)  # Dauer nach der Länge des Meldungstextes
		except Exception:
			log.debugWarning("NVZoom: Meldung nicht gezeigt", exc_info=True)

	def _meldungZurueck(self) -> None:
		rueck, self._meldungRueck, self._meldungTimer = self._meldungRueck, None, None
		try:
			if rueck is None or self._dll is None or not self._laeuft() or self._eingefroren:
				return
			ausschnitt = self._holeAusschnitt()
			if ausschnitt is None:
				return
			jetzt = ((ausschnitt[0] + ausschnitt[2]) / 2.0, (ausschnitt[1] + ausschnitt[3]) / 2.0)
			if logik.rueckkehrNoetig(rueck["soll"], jetzt, rueck["fokus"], self._letzteKoordinaten, rueck["maus"], self._mausPos()):
				self._setzeMitte(*rueck["vorher"])
		except Exception:
			log.debugWarning("NVZoom: Rückkehr nach der Meldung fehlgeschlagen", exc_info=True)

	def _meldungAbbrechen(self) -> None:
		self._meldungRueck = None
		self._haltCallLater("_meldungTimer")

	# ------------------------------------------------------------------------------------------------------------
	# 6. Anzeigebedingung für Schreibmarke und Fokus-Rahmen

	def _wannFilter(self, art: str, ziel):
		"""Wendet "immer / nur bei Bewegung / nur in Ruhe" an: liefert das Rechteck, das die Maschine bekommen soll (ziel oder (0, 0, 0, 0) = ausblenden).
		art "marke" (schreibmarkeWann) oder "rahmen" (fokusRahmenWann)."""
		z = self._wannZustand[art]
		jetzt = time.monotonic()
		if ziel != z["wert"]:
			z["wert"], z["seit"] = ziel, jetzt
		modus = logik.wannBegrenze(self._einstellungen["schreibmarkeWann" if art == "marke" else "fokusRahmenWann"])
		if modus == 0 or logik.anzeigeSichtbar(modus, jetzt - z["seit"]):
			return ziel
		return (0, 0, 0, 0)

	# ------------------------------------------------------------------------------------------------------------
	# 7. Systeminfo

	@staticmethod
	def _bildschirmListe() -> list:
		"""Alle Bildschirme: (links, oben, rechts, unten, Skalierung in Prozent). Siehe bildschirme.py (dort auch die Test-Simulation)."""
		return bildschirme.listeFuerAnzeige()

	def _systeminfoText(self) -> str:
		try:
			import buildVersion

			nvda = str(getattr(buildVersion, "version", "") or _("unbekannt"))
		except Exception:
			nvda = _("unbekannt")
		try:
			addon = str(addonHandler.getCodeAddon().manifest["version"])
		except Exception:
			addon = _("unbekannt")
		try:
			windows = _("{system} {version} (Build {build}), {maschine}").format(system=platform.system(), version=platform.release(), build=sys.getwindowsversion().build, maschine=platform.machine())
		except Exception:
			windows = platform.platform()
		dll = self._dll
		funktionen = []
		qualitaet = None
		if dll is not None:
			funktionen = sorted((n[: -len("Verfuegbar")], bool(v)) for n, v in vars(dll).items() if n.endswith("Verfuegbar"))
			if getattr(dll, "qualitaetVerfuegbar", False):
				try:
					from . import LmQualitaet

					q = LmQualitaet()
					dll.lm_holeQualitaet(ctypes.byref(q))
					qualitaet = {n: getattr(q, n) for n, _t in q._fields_ if n not in ("budgetMs", "kostenMs")}
				except Exception:
					log.debugWarning("NVZoom: Qualität für die Systeminfo nicht gelesen", exc_info=True)
		try:
			bildschirme = self._bildschirmListe()
		except Exception:
			bildschirme = []
		einst = self._einstellungen
		werte = {}
		for k in list(einst):
			try:
				werte[k] = einst[k]
			except Exception:
				pass
		text = logik.systeminfoText(nvda, addon, windows, dll is not None, funktionen, qualitaet, bildschirme, werte)
		try:
			from . import uiaccess

			ua = uiaccess.hatUIAccess()
			text += "\n" + (_("UIAccess: ja (NVDA installiert)") if ua else _("UIAccess: NEIN - NVDA nicht installiert, Startmenü und Suche vergrößert Windows, QuickInfos nicht")
				if ua is False else _("UIAccess: unbekannt"))
		except Exception:
			log.debugWarning("NVZoom: UIAccess für die Systeminfo nicht geprüft", exc_info=True)
		return text

	def script_systeminfoKopieren(self, gesture) -> None:
		"""Umschalt+I in der Schicht: Systeminfo in die Zwischenablage (NVDA- und Add-on-Version, Maschine, Grafik, Bildschirme, Einstellungen)."""
		try:
			text = self._systeminfoText()
			if api.copyToClip(text):
				ui.message(_("Systeminfo kopiert"))
			else:
				ui.message(_("Die Systeminfo konnte nicht kopiert werden"))
		except Exception:
			log.error("NVZoom: Systeminfo nicht erstellt", exc_info=True)
			ui.message(_("Die Systeminfo konnte nicht erstellt werden"))
