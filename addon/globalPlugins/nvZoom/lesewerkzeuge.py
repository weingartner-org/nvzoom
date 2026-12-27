# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Lesewerkzeuge (Welle 2C): Sprich-Werkzeug (Q), Textansicht (Strg+T), Zonen (Y, Umschalt+Y), Zwischenablage vorlesen (J).
# Mixin für die Klasse GlobalPlugin in __init__.py (wie komfort.py): hier stehen die Skripte der Lupen-Schicht, der Menüeintrag "Zonen verwalten"
# und die Felder der Einstellungsseite (Gruppe "Lesewerkzeuge"). Die eigentliche Arbeit steht in sprichwerkzeug.py, textansicht.py, zonen.py,
# hintergrundleser.py und lesehilfe.py. Die Skripte haben KEINEN @script-Dekorator: sie gehören zur Schicht und stehen nicht in "Eingaben zuweisen".

import types

import addonHandler
import config
import gui
import ui
import wx
from gui import nvdaControls
from logHandler import log

from . import hintergrundleser, logik, sprichwerkzeug, textansicht, zonen
try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p


class LesewerkzeugeMixin:
	"""Braucht in GlobalPlugin: self._mitleser (mitlesen.Mitleser)."""

	# --- Start und Ende ---

	def _leseInit(self) -> None:
		self._textansicht = textansicht.Textansicht(self)
		self._zonen = zonen.ZonenVerwaltung(self)
		try:
			self._zonen.aktualisiereWaechter()
		except Exception:
			log.error("NVZoom: Zonen-Überwachung nicht gestartet", exc_info=True)

	def _leseAufraeumen(self) -> None:
		if self._tonAuftrag is not None:
			self._tonAuftrag.stopp()
			self._tonAuftrag = None
		for schritt in (sprichwerkzeug.abbrechen, self._textansicht.aufraeumen, self._zonen.aufraeumen):
			try:
				schritt()
			except Exception:
				log.error("NVZoom: Lesewerkzeug nicht aufgeräumt", exc_info=True)

	# --- Skripte der Schicht ---

	def script_sprichWerkzeug(self, gesture) -> None:
		# Erst nach dem Tastenereignis öffnen, sonst bleibt der Fokus beim alten Fenster (wie beim Bedienfenster)
		wx.CallAfter(self._sicher, sprichwerkzeug.starte, self)

	def script_textansichtUmschalten(self, gesture) -> None:
		if self._textansicht.offen:
			self._textansicht.schliessen()
			return
		text = self._holeDokumentText()
		if not text.strip():
			ui.message(_("Hier gibt es keinen Text für die Textansicht"))
			return
		if self._mitleser.laeuft:
			self._mitleser.stoppe(ansagen=True)
		vorlesen = bool(config.conf["nvZoom"]["textansichtVorlesen"])
		wx.CallAfter(self._sicher, self._textansicht.zeige, text, vorlesen)

	def script_zoneVorlesen(self, gesture) -> None:
		self._sicher(self._zonen.vorlesen, False)

	def script_zoneWeiter(self, gesture) -> None:
		self._sicher(self._zonen.vorlesen, True)

	def script_zwischenablageLesen(self, gesture) -> None:
		wx.CallAfter(self._sicher, hintergrundleser.zwischenablageLesen, self)

	# --- Text als Tondatei (tondatei.py) ---

	_tonAuftrag = None

	def script_tondatei(self, gesture) -> None:
		"""Schicht, Umschalt+J: markierten Text oder die ganze Seite als MP3 speichern. Noch einmal bricht ab."""
		if self._tonAuftrag is not None:
			self._tonAuftrag.stopp()
			return
		from . import sicher

		if not sicher.darfSchreiben():
			ui.message(_("Auf dem Anmeldebildschirm lässt sich nichts speichern"))
			return
		self._sicher(self._tondateiStarten)

	def _tondateiStarten(self) -> None:
		import api
		import synthDriverHandler

		from . import lupenbild, tondatei
		from .sprache import gewaehlteSprache

		text, markiert = self._holeSeitenText()
		if not text.strip():
			ui.message(_("Hier ist kein Text, den NVZoom speichern kann"))
			return
		gekuerzt = len(text) > tondatei.ZEICHEN_MAX
		try:
			titel = api.getForegroundObject().name or ""
		except Exception:
			titel = ""
		stimme = None
		synth = synthDriverHandler.getSynth()
		if synth is not None and synth.name in ("oneCore", "sapi5"):  # deren Stimmen heißen in NVDA wie in Windows
			stimme = synth.voice
		dll = self._dll

		def nachMp3(wav, mp3):
			if dll is None or not getattr(dll, "mp3Verfuegbar", False):
				return False
			hr = dll.lm_wavNachMp3(wav, mp3, tondatei.KBIT)
			if hr != 0:
				log.warning("NVZoom: MP3 nicht möglich (0x%08X), die WAV-Datei bleibt", hr & 0xFFFFFFFF)
			return hr == 0

		self._tonAuftrag = tondatei.Auftrag(text[: tondatei.ZEICHEN_MAX], lupenbild.musikOrdner(), titel, nachMp3, lambda pfad, grund: wx.CallAfter(self._tondateiFertig, pfad, grund, gekuerzt), stimme, gewaehlteSprache())
		self._tonAuftrag.start()
		ui.message(_("Markierter Text wird als Tondatei gespeichert") if markiert else _("Seite wird als Tondatei gespeichert"))

	def _tondateiFertig(self, pfad, grund: str, gekuerzt: bool) -> None:
		if self._tonAuftrag is None:  # NVDA beendet sich
			return
		self._tonAuftrag = None
		if pfad:
			import os

			ui.message(_("Tondatei gespeichert im Ordner Musik, NVZoom: {name}").format(name=os.path.basename(pfad)))
			if gekuerzt:
				ui.message(_("Der Text war zu lang, das Ende fehlt"))
		elif grund == "abbruch":
			ui.message(_("Tondatei abgebrochen"))
		else:
			log.error("NVZoom: Tondatei: %s", grund)
			ui.message(_("Die Tondatei konnte nicht gespeichert werden"))

	def _holeSeitenText(self) -> tuple[str, bool]:
		"""(Text, markiert?): die Markierung, sonst der ganze Text des Dokuments oder Felds mit dem Fokus."""
		import api
		import NVDAObjects
		import textInfos

		obj = api.getFocusObject()
		baum = getattr(obj, "treeInterceptor", None)
		aussen = baum is None
		if aussen:
			baum = self._sichtbaresDokument()  # Fokus in der Adresszeile oder einer Leiste: gemeint ist die Seite darunter, nicht die Adresse
		quellen = [baum] if baum is not None and getattr(baum, "isReady", False) else []
		if not (aussen and quellen) and getattr(obj, "TextInfo", None) is not NVDAObjects.NVDAObjectTextInfo:
			quellen.append(obj)  # Textfeld oder Dokument; Knöpfe und Listen haben nur ihren Namen, das ist keine Seite
		for q in quellen:
			try:
				t = q.makeTextInfo(textInfos.POSITION_SELECTION)
				if not t.isCollapsed and (t.text or "").strip():
					return t.clipboardText, True  # nicht .text: im Browser klebten Überschrift und Absatz sonst zusammen ("WaldIm")
			except Exception:
				pass  # keine Markierung möglich
		for q in quellen:
			try:
				text = q.makeTextInfo(textInfos.POSITION_ALL).clipboardText or ""
				if text.strip():
					return text, False
			except Exception:
				log.debugWarning("NVZoom: Seitentext nicht lesbar", exc_info=True)
		return "", False

	def _sichtbaresDokument(self):
		"""Der Lesemodus-Text der Seite, die im vordersten Fenster zu sehen ist, sonst None."""
		import controlTypes
		import treeInterceptorHandler
		import winUser

		try:
			vorn = winUser.getForegroundWindow()
			for t in list(treeInterceptorHandler.runningTable):
				w = t.rootNVDAObject
				if not getattr(t, "isReady", False) or winUser.getAncestor(w.windowHandle, winUser.GA_ROOT) != vorn or not winUser.isWindowVisible(w.windowHandle):
					continue
				if not {controlTypes.State.INVISIBLE, controlTypes.State.OFFSCREEN} & set(w.states):
					return t
		except Exception:
			log.debugWarning("NVZoom: sichtbares Dokument nicht gefunden", exc_info=True)
		return None

	# --- Für die Kacheln im Bedienfenster (Reiter "Lesen") ---
	# Das Bedienfenster hat selbst den Fokus. Was im Dokument lesen soll (Mitlesen, Textansicht), holt deshalb erst das zuletzt benutzte Programm
	# nach vorn und beginnt 450 ms später, wenn NVDA den neuen Fokus kennt (wie die Kachel "Vorlesen").

	def _imFremdfensterAusfuehren(self, funktion) -> None:
		fremd = getattr(self, "_fremdFenster", None)
		if fremd:
			try:
				import winUser

				winUser.setForegroundWindow(fremd)
			except Exception:
				log.debugWarning("NVZoom: Fenster für das Lesewerkzeug nicht nach vorn geholt", exc_info=True)
		wx.CallLater(450, self._sicher, funktion)

	def _mitlesenKachel(self, modus: str) -> None:
		if self._mitleser.laeuft:
			self._mitleser.umschalten(modus)  # läuft schon: das beendet es
			return
		self._imFremdfensterAusfuehren(lambda: self._mitleser.umschalten(modus))

	def _tondateiKachel(self) -> None:
		if self._tonAuftrag is not None:
			self.script_tondatei(None)  # bricht ab
			return
		self._imFremdfensterAusfuehren(lambda: self.script_tondatei(None))

	def _textansichtKachel(self) -> None:
		if self._textansicht.offen:
			self._textansicht.schliessen()
			return
		self._imFremdfensterAusfuehren(lambda: self.script_textansichtUmschalten(None))

	def _zoneWaehlen(self, index: int) -> None:
		"""Kachel "Zone vorlesen": gewählte Zone vorlesen."""
		if not self._zonen.zonen:
			ui.message(_("Es ist keine Zone angelegt. Zonen legen Sie im NVDA-Menü Werkzeuge unter Zonen verwalten an."))
			return
		self._zonen.aktuell = zonen.begrenzeIndex(self._zonen.zonen, index)
		self._zonen.liesZone(self._zonen.zonen[self._zonen.aktuell], mitName=True)

	def _sicher(self, funktion, *args) -> None:
		try:
			funktion(*args)
		except Exception:
			log.error(f"NVZoom: Lesewerkzeug {getattr(funktion, '__name__', funktion)} schlug fehl", exc_info=True)
			ui.message(_("Das hat nicht geklappt. Siehe NVDA-Protokoll."))

	# --- Text des Dokuments ---

	def _holeDokumentText(self) -> str:
		"""Text des Fokus-Objekts (im Browser: des Dokuments) ab der Schreibmarke bis zum Ende; ohne Textzugriff Name oder Wert des Objekts."""
		import api
		import textInfos

		try:
			obj = api.getFocusObject()
		except Exception:
			return ""
		if obj is None:
			return ""
		quelle = obj
		baum = getattr(obj, "treeInterceptor", None)
		if baum is not None and getattr(baum, "isReady", False) and not getattr(baum, "passThrough", False):
			quelle = baum
		try:
			ab = quelle.makeTextInfo(textInfos.POSITION_ALL)
			try:
				ab.setEndPoint(quelle.makeTextInfo(textInfos.POSITION_CARET), "startToStart")
			except Exception:
				pass  # keine Schreibmarke: ab Anfang
			text = ab.text or ""
			if text.strip():
				return text
		except Exception:
			log.debugWarning("NVZoom: Dokumenttext für die Textansicht nicht lesbar", exc_info=True)
		for name in ("value", "name"):
			try:
				t = getattr(obj, name, None)
			except Exception:
				t = None
			if isinstance(t, str) and t.strip():
				return t
		return ""

	# --- Verwalten (Menü Werkzeuge > NVZoom > Verwalten …): Zonen, Einfrieransichten, Programme, Ausgenommene Apps (verwalten.py) ---

	def _verwaltenOeffnen(self, reiter=None) -> None:
		from . import verwalten

		verwalten.oeffne(self, reiter)

	def _zonenVerwalten(self) -> None:
		"""Alte Einstiegsfunktion: öffnet "NVZoom verwalten" auf dem Reiter Zonen."""
		self._verwaltenOeffnen("zonen")


# ---------- Einstellungsseite: Gruppe "Lesewerkzeuge" (ganz am Ende der Seite) ----------


def baueEinstellungen(gruppe, seite, einst) -> types.SimpleNamespace:
	"""Legt die Felder an. gruppe = die Methode _gruppe der Einstellungsseite, seite = ihr BoxSizerHelper. Gibt die Felder zurück (für speichereEinstellungen)."""
	helfer, box = gruppe(seite, _("Textansicht und Zwischenablage"))
	f = types.SimpleNamespace()
	# Farbpaar und Schriftart der Textansicht sind die der Lesezeile (eine Lese-Darstellung); die Schriftgröße ändert man in der Textansicht mit den Tasten.
	f.art = helfer.addLabeledControl(_("Textansicht: &Art:"), wx.Choice, choices=[_(n) for n in textansicht.ART_NAMEN])
	f.art.SetSelection(textansicht.artBegrenze(einst["textansichtArt"]))
	f.platz = helfer.addLabeledControl(_("Textansicht: &Platz auf dem Bildschirm:"), wx.Choice, choices=[_(n) for n in textansicht.PLATZ_NAMEN])
	f.platz.SetSelection(textansicht.platzBegrenze(einst["textansichtPlatz"]))
	f.vorlesen = helfer.addItem(wx.CheckBox(box, label=_("Textansicht: beim Öffnen &vorlesen")))
	f.vorlesen.SetValue(bool(einst["textansichtVorlesen"]))
	f.zwischenablage = helfer.addItem(wx.CheckBox(box, label=_("Zwischenablage vorlesen: Text in der Textansicht &zeigen (sonst nur sprechen)")))
	f.zwischenablage.SetValue(bool(einst["zwischenablageAnzeigen"]))
	return f


def erklaereEinstellungen(f) -> None:
	"""Kurzinfo, Beschreibung und F1 an die Felder der Gruppe (hilfe.py)."""
	from . import hilfe

	hilfe.erklaere(f.art, "textansichtArt")
	hilfe.erklaere(f.platz, "textansichtPlatz")
	hilfe.erklaere(f.vorlesen, "textansichtVorlesen")
	hilfe.erklaere(f.zwischenablage, "zwischenablageAnzeigen")


def speichereEinstellungen(f, einst) -> None:
	einst["textansichtArt"] = textansicht.artBegrenze(f.art.GetSelection())
	einst["textansichtPlatz"] = textansicht.platzBegrenze(f.platz.GetSelection())
	einst["textansichtVorlesen"] = f.vorlesen.GetValue()
	einst["zwischenablageAnzeigen"] = f.zwischenablage.GetValue()
