# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom (Technik-Probe)
# Globales Plugin: steuert die Grafik-Maschine lupenmaschine.dll und lässt sie dem NVDA-Fokus folgen.
# Tasten bewusst ohne Alt: NVDA+Alt öffnet beim Loslassen in Firefox die Menüleiste (NVDA-Fehler #20951).
# Tastenkonzept: siehe doc/de/tasten.md; die Tabellen (direkte Tasten, Lupen-Schicht) stehen in logik.py.

import atexit
import ctypes
import ctypes.wintypes
import os
import time

import api
import config
import globalPluginHandler
import gui
import textInfos
import wx
from comtypes import COMError
from logHandler import log
from NVDAObjects import NVDAObjectTextInfo
from gui import guiHelper, nvdaControls
from gui.settingsDialogs import SettingsPanel
from scriptHandler import script
import tones
import ui

from . import bedienmodell
from . import bildschirme
from . import dunkleseite
from . import einfrieren
from . import hilfe
from . import hervorhebung
from . import hinweis
from . import komfort
from . import kontext
from . import lesewerkzeuge
from . import logik
from . import mausruhe
from . import melden
from . import lupenbild
from . import mitlesen
from . import suchtreffer
from . import programme
from . import sicher
from . import kamera
from . import kihilfe
from . import sprachbefehle
from . import startumweg
from . import taktprotokoll
from . import teilungzustand
from . import textansicht
from . import umbenennung
from . import webschrift

from .sprache import _, N_, gewaehlteSprache, ngettext, pgettext  # noqa: F401  (Quelltexte deutsch = msgid; Englisch als Rückfall, siehe sprache.py)


def _anzeige(text: str) -> str:
	"""Text aus logik.py für die Ausgabe: entweder schon übersetzt oder ein deutscher Schlüssel (dann wird er hier übersetzt)."""
	return _(text)

_CATEGORY = "NVZoom"
_LAGEN_TEXTE = (N_("links"), N_("rechts"), N_("oben"), N_("unten"), N_("in der Mitte"))  # Wörter von bildschirme.lage (Quelle für die Übersetzung)
_DLL_PFAD = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib", "lupenmaschine.dll")
_SHADER_PAKET = os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib", "shader")  # vorübersetzte Shader (nur lesen), vom Bau ins Paket gelegt

_TIMER_MS = 20
_TIMER_RUHE_MS = 100
_FOKUS_SPAETESTENS_S = 1.0  # ohne Ereignis die Fokusposition höchstens so oft abfragen (siehe _beiTimerInnen)
_RUHE_NACH_S = 0.5
_LOG_ABSTAND_S = 10.0
_LUPENBILD_WARTEN_S = 3.0  # so lange wartet NVDA höchstens auf die Bilddatei der Maschine
_LESEZEILE_ABSTAND_S = 0.1
_LESEZEILE_MAX_ZEICHEN = 300
_RAHMEN_ABSTAND_S = 0.05
_AUSNAHMEN_ABSTAND_S = 0.25
_TEILUNG_ZURUECK_MS = 700  # Teilung aus: so lange räumt Windows nach dem Abmelden der AppBar selbst um

# Letztes Netz (Rückmeldung 11.11.: die Lupe lief nach dem Beenden von NVDA weiter): die geladene Maschine, solange terminate() sie nicht angehalten hat.
# Beim Ende des NVDA-Prozesses (atexit) wird sie angehalten, falls sie noch läuft.
_notStoppDll = None


def _notStopp() -> None:
	dll = _notStoppDll
	if dll is None:
		return
	try:
		if dll.lm_aktiv():
			dll.lm_stop()
	except Exception:
		pass


atexit.register(_notStopp)

_SCHREIBMARKE_ABSTAND_S = 0.1

_ZOOM_SCHRITT = 1.25
_ZOOM_MIN = 1.0
_ZOOM_MAX = 64.0

_FILTER_NAMEN = logik.FILTER_NAMEN

# Zuerst die Einstellungen des alten Add-ons (Abschnitt [freieLupe], auch in den Konfigurationsprofilen) übernehmen, solange noch nichts gelesen wurde
umbenennung.uebernehmeKonfiguration(config.conf)
config.conf.spec["nvZoom"] = {
	"zoom": "float(default=3.0)",
	"filter": "integer(default=0)",
	# 0 aus, 1 bilinear, 2 bikubisch, 3 kantenscharf (nur mit neuer DLL; sonst wird auf bikubisch begrenzt). Keine Kinderentscheidung: Standard und
	# Wahl der Lupe ist immer "Scharf"; nur Fachleute ändern es (Seite "Erweitert"). Ältere Werte 0/1/2 hebt _hebeGlaettung einmal auf 3.
	"glaettung": "integer(default=3)",
	"fetteSchrift": "boolean(default=False)",  # neu gezeichneter Text mit kräftigeren Strichen (28.12.2026)
	"glaettungAngehoben": "boolean(default=False)",  # Merker: die Glättung wurde einmal auf Scharf gehoben (GlobalPlugin._hebeGlaettung)
	"schriftEntfaerben": "boolean(default=True)",  # ClearType-Farbsäume entfernen (nur mit neuer DLL)
	"zoomVorher": "float(default=3.0)",  # gemerkter Zoom für "Zoom und 1-fach umschalten"
	"zeigerGroesse": "float(default=1.0)",
	"lesezeile": "boolean(default=False)",
	"lesezeileHoehe": "float(default=0.18)",
	"lesezeileSchrift": "string(default=\"Segoe UI\")",
	"lesezeileFarbe": "integer(default=16771899)",  # 0xFFEB3B gelb
	"lesezeileGrund": "integer(default=728909)",  # 0x0B1F4D dunkelblau
	"lesezeileMarke": "integer(default=3046706)",  # 0x2E7D32 grün
	# Die benannten Farbpaare sind führend; die drei Farbwerte oben bleiben nur aus Abwärtskompatibilität.
	"farbpaar": "string(default=\"Gelb auf Dunkelblau\")",  # Farbpaar für den Filter "zwei Farben" (logik.FILTER_ZWEI_FARBEN)
	"einfaerbFarbe": "string(default=\"eingefärbt gelb\")",  # Farbe für den Filter "eingefärbt" (logik.EINFAERB_FARBEN)
	"zweifarbigAngehoben": "boolean(default=False)",  # Merker: ein gespeicherter Filter "zweifarbig" wurde einmal auf "normal" gesetzt (GlobalPlugin._hebeZweifarbig)
	"lesezeileFarbpaar": "string(default=\"Gelb auf Dunkelblau\")",
	# Lesezeile als echte Leiste am Bildschirmrand (Vollbild, angedockt): 0 unten, 1 oben; Windows schiebt die Fenster zur Seite (nur mit neuer DLL)
	"lesezeileKante": "integer(min=0, max=1, default=0)",
	"mausMitfuehren": "boolean(default=True)",
	"fokusRahmen": "boolean(default=False)",  # Befund A (09.11.): Standard aus - viele Programme zeichnen ihren Fokus schon selbst, sonst doppelt
	"fokusRahmenFarbe": "string(default=\"Magenta\")",
	"fokusRahmenDicke": "integer(min=2, max=12, default=4)",
	"fokusRahmenArt": "integer(min=0, max=2, default=0)",
	"gleitenMs": "integer(min=0, max=500, default=150)",
	# Apps, die die Lupe nicht vergrößert (Prozessnamen, klein), z. B. die App einer Dokumentenkamera
	"ausnahmen": "string_list(default=list())",
	# 0 = Vollbild, 1 = angedockt links, 2 = rechts, 3 = oben, 4 = unten, 5 = Lupenfenster, 6 = Zeilenlupe (5 und 6 nur mit der DLL aus Etappe B)
	"ansicht": "integer(min=0, max=6, default=0)",
	# Größe von Lupenfenster/Zeile/angedockter Lupe in Prozent des Bildschirms (angedockt 20 bis 80, Lupenfenster 10 bis 80, Zeilenlupe 5 bis 80)
	"ansichtAnteil": "integer(min=5, max=80, default=50)",
	# Bildschirmteilung: 0 aus, sonst Seite der LUPE (1 links, 2 rechts, 3 oben, 4 unten); das Fenster mit dem Fokus liegt auf der Gegenseite.
	# Bleibt nach einem NVDA-Neustart an. Die Ansicht oben bleibt dabei gespeichert und gilt wieder, wenn die Teilung aus ist. Anteil der Lupe in Prozent.
	"teilung": "integer(min=0, max=4, default=0)",
	"teilungAnteil": "integer(min=20, max=80, default=50)",
	# Lokator (wie ZoomTexts "Ansicht Lokator"): markiert in der unvergrößerten Hälfte, was vergrößert ist; nur bei angedockter Ansicht oder Teilung.
	# 0 aus, 1 Rahmen, 2 Block, 3 Kreuz; Farbe = Name aus der Farbliste des Fokus-Rahmens (nur mit neuer DLL).
	"lokator": "integer(min=0, max=3, default=1)",
	"lokatorFarbe": "string(default=\"Gelb\")",
	"lokatorBlinken": "boolean(default=False)",
	# Dauerhafter Zeiger-Lokator (wie ZoomTexts Zeiger-Lokator): um den Mauszeiger im vergrößerten Bild. 0 aus, 1 Kreis, 2 Kreuz, 3 Fadenkreuz; Größe 1 klein bis 3 groß;
	# Bedingung 0 immer, 1 nur bei Mausbewegung; Farbe = Name aus der Farbliste des Fokus-Rahmens (nur mit neuer DLL).
	"zeigerLokator": "integer(min=0, max=3, default=0)",
	"zeigerLokatorFarbe": "string(default=\"Gelb\")",
	"zeigerLokatorGroesse": "integer(min=1, max=3, default=2)",
	"zeigerLokatorBedingung": "integer(min=0, max=1, default=0)",
	# Zoom mit dem Mausrad: 0 aus, 1 Strg+Rad, 2 Strg+Alt+Rad, 3 Strg+Umschalt+Rad (nur mit der DLL aus Etappe B)
	"radZoom": "integer(min=0, max=3, default=0)",
	# Farbverbesserung, Zeiger, Schreibmarke (nur mit neuer DLL); alles benannte Stufen, keine freien Farbwähler
	"filterVorher": "integer(min=0, max=5, default=0)",  # Farbfilter vor "smart invertiert" (Schicht-Taste I schaltet dorthin zurück)
	"helligkeit": "integer(min=-50, max=50, default=0)",  # Prozent, Stufen von 10
	"kontrast": "integer(min=-50, max=50, default=0)",
	"saettigung": "integer(min=-50, max=50, default=0)",
	"toenung": "string(default=\"aus\")",
	"zeigerFarbe": "string(default=\"Standard Weiß/Schwarz\")",
	"schreibmarkeArt": "integer(min=0, max=5, default=0)",  # 0 aus, 1 Balken, 2 Keile, 3 Rahmen, 4 ein Keil, 5 Kreis
	"schreibmarkeFarbe": "string(default=\"Rot\")",
	"schreibmarkeDicke": "string(default=\"mittel\")",
	# Qualität automatisch anpassen: keine Oberfläche mehr, die Maschine regelt es unsichtbar (der Wert wird ignoriert, es geht immer "an")
	"qualitaetAutomatisch": "boolean(default=True)",
	# Text neu schreiben (xFont-Prinzip) ist kein Benutzerschalter mehr und ruht (TEXT_NEU_FREIGEGEBEN); der Wert wird ignoriert, Standard aus
	"textNeu": "boolean(default=False)",
	# Bedienfenster (wie ZoomTexts Werkzeugleiste): Farbthema "automatisch" (folgt Windows), "Dunkel", "Hell" oder "Gelb auf Schwarz"
	"bedienThema": "string(default=\"automatisch\")",
	# Schwebender Knopf des klein gemachten Bedienfensters: zuletzt gewählte Lage "x,y" in Bildschirm-Pixeln (leer = rechts oben auf dem Hauptbildschirm)
	"knopfLage": "string(default=\"\")",
	# Hinweis-Plakette oben in der Mitte, solange die Lupen-Schicht (NVDA+Z) offen ist (hinweis.py)
	"schichtHinweis": "boolean(default=True)",
	# Welle 1B: Start mit NVDA (0 aus, 1 an, 2 wie beim Beenden), feste Zoomschritte (0 fein, 1 grob = ganze Zahlen, 2 stufenlos mal 1,25)
	"beimStart": "integer(min=0, max=2, default=0)",
	"zoomSchritte": "integer(min=0, max=3, default=0)",
	"zoomEigene": "string(default=\"1 2 3 4 6 8 12 16\")",  # angekreuzte Stufen bei "meine Stufen" (logik.zoomEigeneStufen)
	# Ausrichtung: 0 zentriert, 1 innerhalb der Kante (Ansicht bewegt sich erst, wenn der Punkt in den Rand kommt); Rand in Prozent der Ansicht
	"ausrichtung": "integer(min=0, max=1, default=0)",
	"ausrichtungRand": "integer(min=5, max=45, default=15)",
	# 26.12.2026: beim Schreiben und Lesen mit der Schreibmarke bleibt der Text stehen, solange sie in der mittleren Hälfte der Ansicht ist
	"schreibmarkeRuhig": "boolean(default=True)",
	"scrollTempo": "integer(min=1, max=5, default=3)",  # stetiges Scrollen (Strg+Umschalt+Pfeile in der Schicht)
	# Verfolgung nach Art; Tooltips sind aus (erscheinen meist an der Maus, die die Lupe ohnehin verfolgt), Meldungen an (sonst leicht übersehen)
	"folgeMenues": "boolean(default=True)",
	"folgeSteuerelemente": "boolean(default=True)",
	"folgeText": "boolean(default=True)",
	"folgeTooltips": "boolean(default=False)",
	"folgeMeldungen": "boolean(default=True)",
	"meldungDauer": "integer(min=1, max=10, default=3)",  # Sekunden, die die Ansicht bei einer Meldung bleibt
	# Anzeigebedingung: 0 immer, 1 nur bei Bewegung (blendet nach 1,5 s Ruhe aus), 2 nur in Ruhe
	"schreibmarkeWann": "integer(min=0, max=2, default=0)",
	"fokusRahmenWann": "integer(min=0, max=2, default=0)",
	"zeigerBeimTippenAus": "boolean(default=True)",  # Befund D (09.11.): Mauszeiger beim Tippen ausblenden, bis die Maus sich bewegt
	"teilungAutomatisch": "boolean(default=True)",  # Befund F (09.11.): Teilung von selbst, solange eine nicht vergrößerte App sichtbar ist
	"teilungAppSeite": "integer(min=1, max=2, default=2)",  # T1 (Tafelkamera): Seite der unvergrößerten App: 1 links, 2 rechts (Standard: Lupe links, App rechts)
	"teilungRandlos": "boolean(default=True)",  # T1: die App der Teilung ohne Titelleiste und Rahmen, bildschirmhoch und über der Taskleiste
	"teilungAnteilJeApp": "string_list(default=list())",  # Befund F: gemerkte Breite der Lupe je App in der automatischen Teilung ("app.exe=55")
	# Mitlesen mit Wort-Hervorhebung (mitlesen.py): Form der Marke 1 Block, 2 Unterstrich, 3 Rahmen; Farbe = Name aus der Farbliste des Fokus-Rahmens;
	# Deckkraft in Prozent; Einheit 0 Wort, 1 Zeile, 2 Satz
	"mitlesenArt": "integer(min=1, max=3, default=1)",
	"mitlesenFarbe": "string(default=\"Gelb\")",
	"mitlesenDeckkraft": "integer(min=10, max=100, default=40)",
	"mitlesenEinheit": "integer(min=0, max=2, default=0)",
	# Welle 2B (programme.py): Startassistent schon gezeigt? (gehört zur Grundkonfiguration, nie in ein Programmprofil)
	"assistentGezeigt": "boolean(default=False)",
	# 0.2.34: Frage "NVDA ist nicht installiert - jetzt installieren?" abgeschaltet (Kästchen "Nicht mehr fragen"; gehört zur Grundkonfiguration)
	"installFrageAus": "boolean(default=False)",
	"mausMitfuehrenStandard": "boolean(default=False)",  # Merker: "Maus mitführen" einmal auf den neuen Standard (an) gesetzt (28.10.)
	# Bedienfenster öffnet sich, wenn der Nutzer die Lupe selbst einschaltet (nicht beim Start mit NVDA, nicht im Secure Mode)
	"bedienBeimStart": "boolean(default=True)",
	"sprachbefehle": "boolean(default=False)",  # Sprachbefehle (27.12.2026): ab Werk aus, das Mikrofon öffnet sich nur nach der Taste W
	"kiHilfe": "boolean(default=False)",  # KI-Hilfe über ein weiteres Add-on (kihilfe.py): ab Werk aus
	"kiEinrichtenOffen": "boolean(default=False)",  # Merker: Assistent nach dem Neustart von NVDA fortsetzen
	# Schlanke Einstellungen (28.10.): EINE Markierungsfarbe (Name aus der Farbliste des Fokus-Rahmens) und EINE Stärke (0 dünn bis 3 sehr dick) für Schreibmarke,
	# Fokus-Rahmen, Lokator und Mitlesen; "Lupe folgt" 0 allem, 1 Text und Maus, 2 nur der Maus; Springen zu Meldungen und Tooltips. Die alten Einzelwerte
	# (fokusRahmenFarbe, schreibmarkeFarbe, lokatorFarbe, mitlesenFarbe, fokusRahmenDicke, schreibmarkeDicke, folge*, meldungDauer ...) bleiben stehen, werden aber
	# nicht mehr gezeigt; das Merkzeichen sagt, dass die neuen Werte schon aus ihnen abgeleitet wurden (logik.uebernahmeWerte, GlobalPlugin._uebernehmeSchlank).
	"markierungFarbe": "string(default=\"Magenta\")",
	"markierungStaerke": "integer(min=0, max=3, default=1)",
	# Rahmendicke in feinen Schritten (Dirigent Runde 10): 0 = automatisch (nach der Markierungsstärke), sonst 1 bis 16 Pixel; wirkt auf alle NVZoom-Rahmen und NVDAs Hervorhebung
	"rahmenDicke": "integer(min=0, max=16, default=0)",
	"lupeFolgt": "integer(min=0, max=2, default=0)",
	"meldungenSpringen": "boolean(default=True)",
	"markierungUebernommen": "boolean(default=False)",
	# Vergrößern auf (14.12.): "" = allen Bildschirmen (wie bisher), sonst die Kennung EINES Bildschirms (bildschirme.kennung: Gerätename|Lage). Gilt für das ganze Add-on, nie in einem Programmprofil.
	"nurBildschirm": "string(default=\"\")",
}

# Lesewerkzeuge (Welle 2C): Textansicht, Hintergrundleser (Zwischenablage); Schlüssel stehen in textansicht.py
config.conf.spec["nvZoom"].update(textansicht.CONFSPEC)
# Kontextansicht (kontext.py): Zusatzinformation von woanders auf dem Bildschirm in einem Kasten der Lupe
config.conf.spec["nvZoom"].update(kontext.CONFSPEC)
# Meldung "neue Fassung" (Plugin nvZoomUpdate.py, läuft ohne dieses Paket): eigener Abschnitt; dieselbe Spec steht dort, hier nur damit die Seite sie auch ohne das Plugin kennt
config.conf.spec["nvZoomUpdate"] = {"suchen": "boolean(default=True)", "uebersprungen": "string(default=\"\")"}

# Die laufende Erweiterung, damit die Einstellungsseite Werte sofort anwenden kann.
_plugin: "GlobalPlugin | None" = None


class LmMesswerte(ctypes.Structure):
	"""Entspricht LmMesswerte in lupenmaschine.h (56 Byte)."""

	_fields_ = [
		("bilder", ctypes.c_uint64),
		("neueInhalte", ctypes.c_uint64),
		("bilderJeSekunde", ctypes.c_double),
		("zeichenzeitMs", ctypes.c_double),
		("zeichenzeitMaxMs", ctypes.c_double),
		("breite", ctypes.c_int32),
		("hoehe", ctypes.c_int32),
		("fehler", ctypes.c_int32),
		("neustarts", ctypes.c_int32),
	]


class LmQualitaet(ctypes.Structure):
	"""Entspricht LmQualitaet in lupenmaschine.h (56 Byte): Stand des Leistungswächters und des Feature-Levels."""

	_fields_ = [
		("stufe", ctypes.c_int32),
		("hoechsteStufe", ctypes.c_int32),
		("glaettung", ctypes.c_int32),
		("entfaerben", ctypes.c_int32),
		("filter", ctypes.c_int32),
		("automatisch", ctypes.c_int32),
		("featureLevel", ctypes.c_int32),
		("einfach", ctypes.c_int32),
		("software", ctypes.c_int32),
		("wechsel", ctypes.c_int32),
		("budgetMs", ctypes.c_double),
		("kostenMs", ctypes.c_double),
	]


class LmTextLauf(ctypes.Structure):
	"""Entspricht LmTextLauf in lupenmaschine.h (56 Byte): ein Stück Text gleicher Formatierung mit Rechteck in Desktop-Pixeln."""

	_fields_ = [
		("x", ctypes.c_int32),
		("y", ctypes.c_int32),
		("breite", ctypes.c_int32),
		("hoehe", ctypes.c_int32),
		("grundlinie", ctypes.c_int32),
		("schriftPx", ctypes.c_float),
		("gewicht", ctypes.c_int32),
		("kursiv", ctypes.c_int32),
		("farbe", ctypes.c_uint32),
		("grund", ctypes.c_uint32),
		("schriftart", ctypes.c_wchar_p),
		("text", ctypes.c_wchar_p),
	]


class LmTextNeuInfo(ctypes.Structure):
	"""Entspricht LmTextNeuInfo in lupenmaschine.h: Läufe der Liste, bereit, im letzten Bild gezeichnet, veraltet, abgelehnt; Dauer des Durchgangs."""

	_fields_ = [
		("gesetzt", ctypes.c_int32),
		("bereit", ctypes.c_int32),
		("gezeichnet", ctypes.c_int32),
		("veraltet", ctypes.c_int32),
		("abgelehnt", ctypes.c_int32),
		("durchgangUs", ctypes.c_int32),
	]


class LmTeilung(ctypes.Structure):
	"""Entspricht LmTeilung in lupenmaschine.h: Stand der Bildschirmteilung (Bildschirm, Streifen der Lupe, Anteil, Griff gezogen)."""

	_fields_ = [
		("groesse", ctypes.c_int32),
		("bildschirm", ctypes.c_int32 * 4),  # links, oben, rechts, unten (rechts/unten ausgeschlossen), physische Desktop-Pixel
		("streifen", ctypes.c_int32 * 4),  # Rechteck der Lupe, wie der Explorer es zugeteilt hat
		("anteilPromille", ctypes.c_int32),  # 200 bis 800
		("zieht", ctypes.c_int32),  # 1 = die Maus hält den Griff gerade
		("gezogenZaehler", ctypes.c_int32),  # +1 bei jedem beendeten Ziehen mit geändertem Anteil
		("art", ctypes.c_int32),  # aktuelle Ansicht 1 bis 4
	]


class LmAnfasser(ctypes.Structure):
	"""Entspricht LmAnfasser in lupenmaschine.h: Stand des Anfassers (Knopf/Lasche) der Apps-Seite (Tafelkamera)."""

	_fields_ = [
		("groesse", ctypes.c_int32),
		("modus", ctypes.c_int32),  # 0 aus, 1 Knopf, 2 Lasche
		("zieht", ctypes.c_int32),  # 1 = die Maus hält den Knopf
		("zaehler", ctypes.c_int32),  # +1 je Ereignis
		("ereignis", ctypes.c_int32),  # 1 gezogen, 2 weggeschoben, 3 Lasche geklickt
		("appsPromille", ctypes.c_int32),  # Anteil der App-Seite (beim Ziehen laufend), 0 = weg
		("linie", ctypes.c_int32),  # Lage der Trennlinie (x)
		("debug", ctypes.c_int32),  # nur Fehlersuche
	]


class _FormatKonfig:
	"""Formatkonfiguration für getTextWithFields: wie config.conf["documentFormatting"], aber Schriftart, -größe, -attribute und Farbe immer an (die Maschine
	braucht sie unabhängig davon, was der Nutzer sich ansagen lässt). Alle anderen Schlüssel kommen unverändert aus der NVDA-Konfiguration."""

	_AN = frozenset(("reportFontName", "reportFontSize", "reportFontAttributes", "reportColor"))
	# NVDA ab 2024: Schriftattribute (fett, kursiv, unterstrichen) über "fontAttributeReporting" (0 aus, 1 Sprache, 2 Braille, 3 beides). Ohne diesen Schlüssel
	# meldet Word (UIA) fett und kursiv NICHT - das Neuzeichnen machte fetten Text dünn (sichtbar geprüft 25.10.).
	_WERTE = {"fontAttributeReporting": 3}

	def __getitem__(self, schluessel):
		if schluessel in self._AN:
			return True
		if schluessel in self._WERTE:
			return self._WERTE[schluessel]
		return config.conf["documentFormatting"][schluessel]

	def get(self, schluessel, standard=None):
		try:
			return self[schluessel]
		except KeyError:
			return standard

	def __contains__(self, schluessel) -> bool:
		return schluessel in self._AN or schluessel in self._WERTE or schluessel in config.conf["documentFormatting"]

	def copy(self):
		return self


# --- Fenster ausgenommener Apps finden (ctypes; NVDA ist DPI-bewusst, die Rechtecke sind darum physische Pixel wie der Fokus-Punkt) ---

_DWMWA_EXTENDED_FRAME_BOUNDS = 9
_DWMWA_CLOAKED = 14
_GW_OWNER = 4
_GWL_EXSTYLE = -20
_WS_EX_TOOLWINDOW = 0x00000080
_PROCESS_QUERY_LIMITED_INFORMATION = 0x1000


class _Rect(ctypes.Structure):
	_fields_ = [("links", ctypes.c_long), ("oben", ctypes.c_long), ("rechts", ctypes.c_long), ("unten", ctypes.c_long)]


class _Punkt(ctypes.Structure):
	_fields_ = [("x", ctypes.c_long), ("y", ctypes.c_long)]


class _WindowPlacement(ctypes.Structure):
	"""WINDOWPLACEMENT: Lage eines Fensters (auch ohne Maximieren), für Bildschirmteilung merken und zurücksetzen."""

	_fields_ = [
		("length", ctypes.c_uint), ("flags", ctypes.c_uint), ("showCmd", ctypes.c_uint),
		("ptMinPosition", _Punkt), ("ptMaxPosition", _Punkt), ("rcNormalPosition", _Rect),
	]


class _MonitorInfo(ctypes.Structure):
	_fields_ = [("cbSize", ctypes.c_ulong), ("rcMonitor", _Rect), ("rcWork", _Rect), ("dwFlags", ctypes.c_ulong)]


# Bildschirmteilung
_GA_ROOT = 2
_WS_CAPTION = 0x00C00000
_GWL_STYLE = -16
_SWP_NOSIZE = 0x0001
_SWP_NOZORDER = 0x0004
_SWP_NOACTIVATE = 0x0010
_SWP_FRAMECHANGED = 0x0020
_HWND_TOPMOST, _HWND_NOTOPMOST = -1, -2
_SW_SHOWNORMAL = 1
_MONITOR_DEFAULTTONEAREST = 2
_FEHLER_ZUGRIFF_VERWEIGERT = 5
_TEILUNG_ABSTAND_S = 0.25  # Fensterverwaltung der Teilung höchstens so oft (wie die Ausnahmen)
_GRIFF_ABSTAND_S = 0.1  # Zähler des Griffs (Linie gezogen) höchstens so oft lesen

_winApi = None
_prozessNamen: dict[int, str] = {}


def _api():
	"""Lädt die Windows-Funktionen einmal und setzt Prototypen (64-Bit-sicher: Fenster-Griffe als c_void_p)."""
	global _winApi
	if _winApi is not None:
		return _winApi
	from ctypes import wintypes

	u = ctypes.WinDLL("user32", use_last_error=True)
	k = ctypes.WinDLL("kernel32", use_last_error=True)
	d = ctypes.WinDLL("dwmapi", use_last_error=True)
	hwnd = ctypes.c_void_p
	enumProc = ctypes.WINFUNCTYPE(wintypes.BOOL, hwnd, wintypes.LPARAM)
	u.EnumWindows.argtypes = [enumProc, wintypes.LPARAM]
	u.EnumWindows.restype = wintypes.BOOL
	u.IsWindowVisible.argtypes = [hwnd]
	u.IsWindowVisible.restype = wintypes.BOOL
	u.IsIconic.argtypes = [hwnd]
	u.IsIconic.restype = wintypes.BOOL
	u.GetWindowThreadProcessId.argtypes = [hwnd, ctypes.POINTER(wintypes.DWORD)]
	u.GetWindowThreadProcessId.restype = wintypes.DWORD
	u.GetWindow.argtypes = [hwnd, wintypes.UINT]
	u.GetWindow.restype = hwnd
	u.GetWindowLongW.argtypes = [hwnd, ctypes.c_int]
	u.GetWindowLongW.restype = ctypes.c_long
	u.SetWindowLongW.argtypes = [hwnd, ctypes.c_int, ctypes.c_long]
	u.SetWindowLongW.restype = ctypes.c_long
	u.GetWindowRect.argtypes = [hwnd, ctypes.POINTER(_Rect)]
	u.GetWindowRect.restype = wintypes.BOOL
	u.GetForegroundWindow.argtypes = []
	u.GetForegroundWindow.restype = hwnd
	k.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
	k.OpenProcess.restype = ctypes.c_void_p
	k.QueryFullProcessImageNameW.argtypes = [ctypes.c_void_p, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
	k.QueryFullProcessImageNameW.restype = wintypes.BOOL
	k.CloseHandle.argtypes = [ctypes.c_void_p]
	k.CloseHandle.restype = wintypes.BOOL
	d.DwmGetWindowAttribute.argtypes = [hwnd, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD]
	d.DwmGetWindowAttribute.restype = ctypes.c_long
	# Für die Bildschirmteilung (Fenster in den Rest setzen)
	u.IsZoomed.argtypes = [hwnd]
	u.IsZoomed.restype = wintypes.BOOL
	u.IsWindow.argtypes = [hwnd]
	u.IsWindow.restype = wintypes.BOOL
	u.IsHungAppWindow.argtypes = [hwnd]
	u.IsHungAppWindow.restype = wintypes.BOOL
	u.GetAncestor.argtypes = [hwnd, wintypes.UINT]
	u.GetAncestor.restype = hwnd
	u.GetClassNameW.argtypes = [hwnd, wintypes.LPWSTR, ctypes.c_int]
	u.GetClassNameW.restype = ctypes.c_int
	u.SetWindowPos.argtypes = [hwnd, hwnd, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int, wintypes.UINT]
	u.SetWindowPos.restype = wintypes.BOOL
	u.GetWindowPlacement.argtypes = [hwnd, ctypes.POINTER(_WindowPlacement)]
	u.GetWindowPlacement.restype = wintypes.BOOL
	u.SetWindowPlacement.argtypes = [hwnd, ctypes.POINTER(_WindowPlacement)]
	u.SetWindowPlacement.restype = wintypes.BOOL
	u.MonitorFromPoint.argtypes = [wintypes.POINT, wintypes.DWORD]
	u.MonitorFromPoint.restype = ctypes.c_void_p
	u.MonitorFromWindow.argtypes = [hwnd, wintypes.DWORD]
	u.MonitorFromWindow.restype = ctypes.c_void_p
	u.GetMonitorInfoW.argtypes = [ctypes.c_void_p, ctypes.POINTER(_MonitorInfo)]
	u.GetMonitorInfoW.restype = wintypes.BOOL
	_winApi = (u, k, d, enumProc, wintypes)
	return _winApi


def _fensterFuerText(x: int, y: int) -> tuple:
	"""(Fenster, über UI Automation lesen, Prozess) des Programms an diesem Punkt; (0, False, 0), wenn dort keines ist, das man fragen soll."""
	u = ctypes.windll.user32
	h = u.WindowFromPoint(ctypes.wintypes.POINT(x, y)) or 0
	prozess = ctypes.wintypes.DWORD()
	u.GetWindowThreadProcessId(ctypes.c_void_p(h), ctypes.byref(prozess))
	if not h or prozess.value == os.getpid():  # NVDAs eigene Fenster nie fragen (es müsste sich selbst antworten)
		return 0, False, 0
	name = ctypes.create_unicode_buffer(64)
	u.GetClassNameW(ctypes.c_void_p(h), name, 64)
	uia = not name.value.startswith(("Chrome_", "Mozilla", "SAL"))
	if uia or name.value.startswith("Chrome_"):
		# (Edge, Chrome: auch Reiter und Adresse über der Seite, 28.12.2026) das ganze Fenster, nicht der einzelne Knopf oder die Beschriftung unter der Mitte:
		# sonst wäre nur er glatt, und der Leser finge bei jeder Mausbewegung von vorn an (26.12.2026)
		h = u.GetAncestor(ctypes.c_void_p(h), 2) or h  # GA_ROOT
	return h, uia, prozess.value


class _WebQuelle:
	"""Ein Programmfenster, dessen Text gelesen wird: Auftrag an den Leser, Zeilen in Läufe für die Maschine."""

	def __init__(self, faden, hwnd: int, uia: bool) -> None:
		self.faden, self.hwnd, self.uia = faden, hwnd, uia
		self.laeufe, self.fertig, self.stand = [], False, None
		self.dpi = int(ctypes.windll.user32.GetDpiForWindow(ctypes.c_void_p(hwnd))) or 96
		self.fenster = ctypes.wintypes.RECT()
		if not ctypes.windll.user32.GetWindowRect(ctypes.c_void_p(hwnd), ctypes.byref(self.fenster)):
			self.fenster = ctypes.wintypes.RECT(-32768, -32768, 32767, 32767)
		self.seite = webschrift.seitenFenster(hwnd) or self.fenster  # Edge, Chrome: Zeilen der Seite nur dort zeigen, wo die Seite ist

	def beginne(self, ausschnitt, kern, neu: bool, gerollt: bool, fremd: int) -> None:
		self.nr = self.faden.auftrag(ausschnitt, kern, neu, gerollt, (self.hwnd, self.uia, self.dpi), fremd)

	def schritt(self) -> bool:
		"""Neues abholen; True, wenn sich etwas getan hat."""
		nr, fertig, zeilen = self.faden.stand()
		if self.fertig or nr != self.nr or not (fertig or zeilen is not self.stand):
			return False
		self.stand, self.fertig, laeufe = zeilen, fertig, []
		for (l, o, r, u), text, f in zeilen:
			rand = self.fenster if self.uia or "erkannt" in f else self.seite
			if o < rand.top or u > rand.bottom or r <= rand.left or l >= rand.right:  # herausgescrollt: nicht zu sehen
				continue
			punkt = webschrift.punktgroesse(f.get("font-size", ""))
			px = punkt * self.dpi / 72.0 if punkt else 0.0
			if not f.get("font-family") or not logik.TEXT_NEU_MIN_PIXEL <= px <= logik.TEXT_NEU_MAX_PIXEL or logik.hatRechtsNachLinks(text):
				continue
			farbe = webschrift.farbe(f.get("color", ""))
			art, dicke = webschrift.schriftart(f["font-family"], webschrift.gewicht(f.get("font-weight", "")))
			laeufe.append(logik.TextLauf(
				x=int(l), y=int(o), breite=int(r - l), hoehe=int(u - o), grundlinie=0, schriftPx=px, gewicht=dicke,
				kursiv=1 if f.get("font-style") in ("italic", "oblique") else 0, farbe=0xFFFFFFFF if farbe is None else farbe, grund=0xFFFFFFFF,
				schriftart=art, text=text))
		self.laeufe = laeufe if self.uia else logik.laeufeVerbinden(laeufe)  # nicht in Tabellen: dort sind Nachbarzellen verschiedene Texte
		return True


def _programmOrdner(pid: int) -> str:
	"""Ordner der Programmdatei; "" wenn nicht lesbar."""
	_u, k, _d, _e, wintypes = _api()
	handle = k.OpenProcess(_PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
	if not handle:
		return ""
	try:
		puffer, groesse = ctypes.create_unicode_buffer(1024), wintypes.DWORD(1024)
		return os.path.dirname(puffer.value) if k.QueryFullProcessImageNameW(handle, 0, puffer, ctypes.byref(groesse)) else ""
	finally:
		k.CloseHandle(handle)


def _prozessNameVonPid(pid: int) -> str:
	"""Dateiname des Programms (klein) per QueryFullProcessImageNameW; "" wenn nicht lesbar. Mit Zwischenspeicher."""
	if pid in _prozessNamen:
		return _prozessNamen[pid]
	u, k, d, enumProc, wintypes = _api()
	name = ""
	handle = k.OpenProcess(_PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
	if handle:
		try:
			puffer = ctypes.create_unicode_buffer(1024)
			groesse = wintypes.DWORD(len(puffer))
			if k.QueryFullProcessImageNameW(handle, 0, puffer, ctypes.byref(groesse)):
				name = logik.prozessName(puffer.value)
		finally:
			k.CloseHandle(handle)
	if len(_prozessNamen) > 500:
		_prozessNamen.clear()
	if name:  # Misserfolge nicht merken (Prozess-Nummern werden wiederverwendet)
		_prozessNamen[pid] = name
	return name


def _vordergrundProzessName() -> str:
	"""Programmname des Vordergrundfensters (klein), "" wenn unbekannt."""
	u, k, d, enumProc, wintypes = _api()
	h = u.GetForegroundWindow()
	if not h:
		return ""
	pid = wintypes.DWORD(0)
	u.GetWindowThreadProcessId(h, ctypes.byref(pid))
	return _prozessNameVonPid(int(pid.value)) if pid.value else ""


def _sichtbareHauptfenster(namenGesucht: set[str]) -> list[tuple[str, tuple[int, int, int, int]]]:
	"""Sichtbare, nicht minimierte, nicht verborgene (DWMWA_CLOAKED) Hauptfenster (ohne Besitzer, keine Werkzeugfenster)
	der gesuchten Programme mit ihrem Rahmen (DWMWA_EXTENDED_FRAME_BOUNDS = ohne unsichtbaren Schattenrand, physische Pixel)."""
	u, k, d, enumProc, wintypes = _api()
	ergebnis: list[tuple[str, tuple[int, int, int, int]]] = []
	meinePid = os.getpid()

	def beiFenster(h, _l):
		try:
			if not u.IsWindowVisible(h) or u.IsIconic(h):
				return True
			if u.GetWindow(h, _GW_OWNER):
				return True
			if u.GetWindowLongW(h, _GWL_EXSTYLE) & _WS_EX_TOOLWINDOW:
				return True
			verborgen = ctypes.c_int(0)
			if d.DwmGetWindowAttribute(h, _DWMWA_CLOAKED, ctypes.byref(verborgen), ctypes.sizeof(verborgen)) == 0 and verborgen.value:
				return True
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			if not pid.value or pid.value == meinePid:
				return True
			name = _prozessNameVonPid(int(pid.value))
			if name not in namenGesucht:
				return True
			r = _Rect()
			if d.DwmGetWindowAttribute(h, _DWMWA_EXTENDED_FRAME_BOUNDS, ctypes.byref(r), ctypes.sizeof(r)) != 0:
				if not u.GetWindowRect(h, ctypes.byref(r)):
					return True
			ergebnis.append((name, (r.links, r.oben, r.rechts, r.unten)))
		except Exception:
			pass
		return True

	u.EnumWindows(enumProc(beiFenster), 0)
	return ergebnis


def _fensterDerApps(namenGesucht: set[str]) -> list[int]:
	"""Handles der sichtbaren, nicht verborgenen Hauptfenster der gesuchten Programme (auch maximierte; minimierte nicht) - für die Apps-Seite."""
	u, k, d, enumProc, wintypes = _api()
	ergebnis: list[int] = []
	meinePid = os.getpid()

	def beiFenster(h, _l):
		try:
			if not u.IsWindowVisible(h) or u.IsIconic(h) or u.GetWindow(h, _GW_OWNER) or u.GetWindowLongW(h, _GWL_EXSTYLE) & _WS_EX_TOOLWINDOW:
				return True
			verborgen = ctypes.c_int(0)
			if d.DwmGetWindowAttribute(h, _DWMWA_CLOAKED, ctypes.byref(verborgen), ctypes.sizeof(verborgen)) == 0 and verborgen.value:
				return True
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			if pid.value and pid.value != meinePid and _prozessNameVonPid(int(pid.value)) in namenGesucht:
				ergebnis.append(h)
		except Exception:
			pass
		return True

	u.EnumWindows(enumProc(beiFenster), 0)
	return ergebnis


def _laufendeApps() -> list[tuple[str, str]]:
	"""(Prozessname, Fenstertitel) aller Programme mit sichtbarem Hauptfenster, je Programm einmal, nach Namen sortiert (ohne NVDA)."""
	u, k, d, enumProc, wintypes = _api()
	gefunden: dict[str, str] = {}
	meinePid = os.getpid()

	def beiFenster(h, _l):
		try:
			if not u.IsWindowVisible(h) or u.GetWindow(h, _GW_OWNER) or u.GetWindowLongW(h, _GWL_EXSTYLE) & _WS_EX_TOOLWINDOW:
				return True
			verborgen = ctypes.c_int(0)
			if d.DwmGetWindowAttribute(h, _DWMWA_CLOAKED, ctypes.byref(verborgen), ctypes.sizeof(verborgen)) == 0 and verborgen.value:
				return True
			laenge = u.GetWindowTextLengthW(h)
			if laenge <= 0:
				return True
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			if not pid.value or pid.value == meinePid:
				return True
			name = _prozessNameVonPid(int(pid.value))
			if name and name not in logik.NIE_AUSNEHMEN and name not in gefunden:
				puffer = ctypes.create_unicode_buffer(laenge + 1)
				u.GetWindowTextW(h, puffer, laenge + 1)
				if puffer.value not in logik.FENSTER_VERBORGEN_TITEL:  # z. B. Explorers unsichtbares "Backstop Window": nächstes Fenster des Programms nehmen
					gefunden[name] = puffer.value[:60]
		except Exception:
			pass
		return True

	u.EnumWindows(enumProc(beiFenster), 0)
	return sorted(gefunden.items())


# --- Fenster für die Bildschirmteilung (ctypes, physische Pixel) ---

def _fensterRect(h) -> tuple[int, int, int, int] | None:
	"""GetWindowRect (mit unsichtbarem Schattenrand); None, wenn nicht lesbar."""
	u = _api()[0]
	r = _Rect()
	if not u.GetWindowRect(h, ctypes.byref(r)):
		return None
	return (r.links, r.oben, r.rechts, r.unten)


def _rahmenRect(h) -> tuple[int, int, int, int] | None:
	"""Sichtbarer Rahmen (DWMWA_EXTENDED_FRAME_BOUNDS = ohne Schattenrand); ohne DWM das GetWindowRect."""
	u, k, d, enumProc, wintypes = _api()
	r = _Rect()
	if d.DwmGetWindowAttribute(h, _DWMWA_EXTENDED_FRAME_BOUNDS, ctypes.byref(r), ctypes.sizeof(r)) == 0:
		return (r.links, r.oben, r.rechts, r.unten)
	return _fensterRect(h)


def _klassenName(h) -> str:
	u = _api()[0]
	puffer = ctypes.create_unicode_buffer(256)
	return puffer.value if u.GetClassNameW(h, puffer, len(puffer)) else ""


def _bildschirmUndArbeitsbereich(punkt: tuple[int, int] | None = None, fenster=None):
	"""(Bildschirm, Arbeitsbereich) des Bildschirms am Punkt oder des Fensters, je (links, oben, rechts, unten); None, wenn nicht lesbar."""
	if fenster is not None:
		return bildschirme.vonFenster(fenster)
	return bildschirme.vonPunkt(int(punkt[0]), int(punkt[1]))


def _bildschirmWahlTexte(liste: list) -> list[str]:
	"""Die Auswahl "Vergrößern auf": "allen Bildschirmen (wie bisher)" und je Bildschirm "nur Bildschirm N (links, 1920 x 1080)" (bildschirme.wahlEintraege)."""
	texte = [_("allen Bildschirmen (wie bisher)")]
	for e in bildschirme.wahlEintraege(liste):
		vorlage = _("nur Bildschirm {nr} ({lage}, {breite} x {hoehe}, Hauptbildschirm)") if e["haupt"] else _("nur Bildschirm {nr} ({lage}, {breite} x {hoehe})")
		texte.append(vorlage.format(nr=e["nr"], lage=_(e["lage"]), breite=e["breite"], hoehe=e["hoehe"]))
	return texte


def _zahl(wert: float, stellen: int = 1) -> str:
	"""Formatiert eine Zahl mit dem Dezimalzeichen der Oberflächensprache (deutsch Komma, englisch Punkt)."""
	return f"{wert:.{stellen}f}".replace(".", _dezimal())


def _dezimal() -> str:
	return pgettext("Dezimalzeichen", ",")


def _ladeDll() -> ctypes.CDLL | None:
	"""Lädt die Maschine und setzt die Prototypen. Bei Fehlern wird geloggt und None geliefert.

	Die Attribute `lesezeileVerfuegbar` und `mausVerfuegbar` an der DLL sagen, ob die neueren Funktionen da sind.
	"""
	try:
		dll = ctypes.CDLL(_DLL_PFAD)
		dll.lm_start.argtypes = [ctypes.c_float]
		dll.lm_start.restype = ctypes.c_int
		dll.lm_stop.argtypes = []
		dll.lm_stop.restype = None
		dll.lm_aktiv.argtypes = []
		dll.lm_aktiv.restype = ctypes.c_int
		dll.lm_setzeZoom.argtypes = [ctypes.c_float]
		dll.lm_setzeZoom.restype = None
		dll.lm_holeZoom.argtypes = []
		dll.lm_holeZoom.restype = ctypes.c_float
		dll.lm_setzeFilter.argtypes = [ctypes.c_int]
		dll.lm_setzeFilter.restype = None
		dll.lm_setzeGlaettung.argtypes = [ctypes.c_int]
		dll.lm_setzeGlaettung.restype = None
		dll.lm_setzeZeigerGroesse.argtypes = [ctypes.c_float]
		dll.lm_setzeZeigerGroesse.restype = None
		dll.lm_setzeFokus.argtypes = [ctypes.c_int, ctypes.c_int]
		dll.lm_setzeFokus.restype = None
		dll.lm_holeMesswerte.argtypes = [ctypes.POINTER(LmMesswerte)]
		dll.lm_holeMesswerte.restype = None
		dll.lm_speichereBild.argtypes = [ctypes.c_wchar_p]
		dll.lm_speichereBild.restype = None
		dll.lm_selbsttest.argtypes = [ctypes.c_wchar_p]
		dll.lm_selbsttest.restype = ctypes.c_int
		# Neuere Funktionen: ältere DLLs ohne sie bleiben benutzbar.
		try:
			dll.lm_wavNachMp3.argtypes = [ctypes.c_wchar_p, ctypes.c_wchar_p, ctypes.c_int]
			dll.lm_wavNachMp3.restype = ctypes.c_int
			dll.mp3Verfuegbar = True
		except AttributeError:
			dll.mp3Verfuegbar = False
		try:
			dll.lm_setzeLesezeile.argtypes = [ctypes.c_wchar_p, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeLesezeile.restype = None
			dll.lm_setzeLesezeilenAussehen.argtypes = [
				ctypes.c_float,
				ctypes.c_float,
				ctypes.c_uint32,
				ctypes.c_uint32,
				ctypes.c_uint32,
				ctypes.c_wchar_p,
			]
			dll.lm_setzeLesezeilenAussehen.restype = None
			dll.lesezeileVerfuegbar = True
		except AttributeError:
			dll.lesezeileVerfuegbar = False
			log.warning("NVZoom: Die DLL kennt die Lesezeile nicht (zu alt)")
		try:
			dll.lm_setzeHinweis.argtypes = [ctypes.c_wchar_p, ctypes.c_uint32, ctypes.c_uint32]
			dll.lm_setzeHinweis.restype = None
			dll.lm_holeHinweis.argtypes = [ctypes.POINTER(ctypes.c_int32)]
			dll.lm_holeHinweis.restype = ctypes.c_int
			dll.hinweisVerfuegbar = True  # Hinweis-Plakette der Lupen-Schicht im Lupenbild
		except AttributeError:
			dll.hinweisVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Hinweis der Lupen-Schicht nicht (zu alt) - es erscheint ein eigenes Fenster")
		try:
			dll.lm_setzeLeiste.argtypes = [ctypes.c_int, ctypes.c_int]
			dll.lm_setzeLeiste.restype = None
			dll.leisteVerfuegbar = True
		except AttributeError:
			dll.leisteVerfuegbar = False
			log.info("NVZoom: Die DLL kennt die Lesezeilen-Leiste nicht (zu alt) - die Zeile liegt dann über dem Bild")
		try:
			dll.lm_mausInDieAnsicht.argtypes = []
			dll.lm_mausInDieAnsicht.restype = None
			dll.mausVerfuegbar = True
		except AttributeError:
			dll.mausVerfuegbar = False
		try:
			dll.lm_setzeZweifarbig.argtypes = [ctypes.c_uint32, ctypes.c_uint32]
			dll.lm_setzeZweifarbig.restype = None
			dll.zweifarbigVerfuegbar = True
		except AttributeError:
			dll.zweifarbigVerfuegbar = False
		try:
			dll.lm_setzeMausMitfuehren.argtypes = [ctypes.c_int]
			dll.lm_setzeMausMitfuehren.restype = None
			dll.mausMitfuehrenVerfuegbar = True
		except AttributeError:
			dll.mausMitfuehrenVerfuegbar = False
		try:
			dll.lm_holeBildschirmAnzahl.argtypes = []
			dll.lm_holeBildschirmAnzahl.restype = ctypes.c_int
			dll.bildschirmAnzahlVerfuegbar = True
		except AttributeError:
			dll.bildschirmAnzahlVerfuegbar = False
		try:  # Dicken nach der DPI des Bildschirms rechnet die Maschine selbst (gemischte Skalierung)
			dll.lm_setzeDickenNachDpi.argtypes = [ctypes.c_int]
			dll.lm_setzeDickenNachDpi.restype = None
			dll.lm_holeBildschirmDpi.argtypes = []
			dll.lm_holeBildschirmDpi.restype = ctypes.c_int
			dll.dickenDpiVerfuegbar = True
		except AttributeError:
			dll.dickenDpiVerfuegbar = False
		try:  # welcher Bildschirm ist es gerade, wie oft gewechselt (Test und Fehlersuche)
			dll.lm_holeBildschirm.argtypes = [ctypes.POINTER(ctypes.c_int)] * 4
			dll.lm_holeBildschirm.restype = ctypes.c_int
			dll.lm_holeBildschirmEintrag.argtypes = [ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int)]
			dll.lm_holeBildschirmEintrag.restype = ctypes.c_int
			dll.bildschirmAbfrageVerfuegbar = True
		except AttributeError:
			dll.bildschirmAbfrageVerfuegbar = False
		try:
			dll.lm_setzeFokusRahmen.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeFokusRahmen.restype = None
			dll.lm_setzeFokusRahmenAussehen.argtypes = [ctypes.c_uint32, ctypes.c_float]
			dll.lm_setzeFokusRahmenAussehen.restype = None
			dll.fokusRahmenVerfuegbar = True
		except AttributeError:
			dll.fokusRahmenVerfuegbar = False
			log.warning("NVZoom: Die DLL kennt den Fokus-Rahmen nicht (zu alt)")
		try:
			dll.lm_setzeFokusRahmenArt.argtypes = [ctypes.c_int]
			dll.lm_setzeFokusRahmenArt.restype = None
			dll.fokusRahmenArtVerfuegbar = True
		except AttributeError:
			dll.fokusRahmenArtVerfuegbar = False  # ältere DLL: es bleibt beim Rahmen
		try:
			dll.lm_setzeGleiten.argtypes = [ctypes.c_int]
			dll.lm_setzeGleiten.restype = None
			dll.gleitenVerfuegbar = True
		except AttributeError:
			dll.gleitenVerfuegbar = False
			log.warning("NVZoom: Die DLL kennt das sanfte Gleiten nicht (zu alt)")
		try:
			dll.lm_setzeMausVerfolgung.argtypes = [ctypes.c_int, ctypes.c_float]
			dll.lm_setzeMausVerfolgung.restype = None
			dll.mausVerfolgungVerfuegbar = True
		except AttributeError:
			dll.mausVerfolgungVerfuegbar = False  # ältere DLL: Maus proportional wie bisher
		try:
			dll.lm_setzeAusnahmen.argtypes = [ctypes.POINTER(ctypes.c_int32), ctypes.c_int]
			dll.lm_setzeAusnahmen.restype = None
			dll.ausnahmenVerfuegbar = True
		except AttributeError:
			dll.ausnahmenVerfuegbar = False
			log.warning("NVZoom: Die DLL kennt Ausnahmen nicht (zu alt)")
		try:
			dll.lm_setzeFotoRechtecke.argtypes = [ctypes.POINTER(ctypes.c_int32), ctypes.c_int]
			dll.lm_setzeFotoRechtecke.restype = None
			dll.fotoRechteckeVerfuegbar = True  # Bildrechtecke aus NVDA für "smart invertiert" (Fotos bleiben unverändert)
		except AttributeError:
			dll.fotoRechteckeVerfuegbar = False  # ältere DLL: die Maschine rät Fotos aus dem Pixelbild
		try:
			dll.lm_setzeAnsicht.argtypes = [ctypes.c_int, ctypes.c_float]
			dll.lm_setzeAnsicht.restype = None
			dll.ansichtVerfuegbar = True
		except AttributeError:
			dll.ansichtVerfuegbar = False
			log.warning("NVZoom: Die DLL kennt die angedockte Ansicht nicht (zu alt)")
		try:
			dll.lm_setzeSchriftEntfaerben.argtypes = [ctypes.c_int]
			dll.lm_setzeSchriftEntfaerben.restype = None
			dll.schriftEntfaerbenVerfuegbar = True  # Zeichen für die neue DLL: dann gibt es auch die Glättung "kantenscharf"
		except AttributeError:
			dll.schriftEntfaerbenVerfuegbar = False
			log.info("NVZoom: Die DLL kennt keine Glättung 'kantenscharf' (zu alt)")
		try:
			dll.lm_setzeFarbanpassung.argtypes = [ctypes.c_float, ctypes.c_float, ctypes.c_float]
			dll.lm_setzeFarbanpassung.restype = None
			dll.lm_setzeToenung.argtypes = [ctypes.c_uint32, ctypes.c_float]
			dll.lm_setzeToenung.restype = None
			dll.lm_setzeZeigerFarbe.argtypes = [ctypes.c_uint32, ctypes.c_uint32]
			dll.lm_setzeZeigerFarbe.restype = None
			dll.lm_zeigerFinden.argtypes = [ctypes.c_int]
			dll.lm_zeigerFinden.restype = None
			dll.lm_setzeSchreibmarke.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeSchreibmarke.restype = None
			dll.lm_setzeSchreibmarkenAussehen.argtypes = [ctypes.c_int, ctypes.c_uint32, ctypes.c_float]
			dll.lm_setzeSchreibmarkenAussehen.restype = None
			dll.etappeAVerfuegbar = True  # smart invertiert, Farbanpassung, Tönung, Zeigerfarbe, Zeiger-Finder, Schreibmarke
		except AttributeError:
			dll.etappeAVerfuegbar = False
			log.info("NVZoom: Die DLL kennt Farbanpassung, Zeigerfarbe, Zeiger-Finder und Schreibmarke nicht (zu alt)")
		try:
			dll.lm_uebersicht.argtypes = [ctypes.c_int]
			dll.lm_uebersicht.restype = None
			dll.lm_einfrieren.argtypes = [ctypes.c_int]
			dll.lm_einfrieren.restype = None
			dll.lm_setzeRadZoom.argtypes = [ctypes.c_int]
			dll.lm_setzeRadZoom.restype = None
			dll.etappeBVerfuegbar = True  # Lupenfenster und Zeilenlupe (Ansicht 5 und 6), Übersicht, Einfrieren, Mausrad-Zoom
		except AttributeError:
			dll.etappeBVerfuegbar = False
			log.info("NVZoom: Die DLL kennt Lupenfenster, Zeilenlupe, Übersicht, Einfrieren und Mausrad-Zoom nicht (zu alt)")
		try:
			dll.lm_setzeAutoQualitaet.argtypes = [ctypes.c_int]
			dll.lm_setzeAutoQualitaet.restype = None
			dll.lm_holeQualitaet.argtypes = [ctypes.POINTER(LmQualitaet)]
			dll.lm_holeQualitaet.restype = None
			dll.qualitaetVerfuegbar = True  # Leistungswächter (Qualität automatisch anpassen) und Feature-Level-Rückfall
		except AttributeError:
			dll.qualitaetVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Leistungswächter nicht (zu alt)")
		try:
			dll.lm_setzeTextNeuAn.argtypes = [ctypes.c_int]
			dll.lm_setzeTextNeuAn.restype = None
			dll.lm_setzeTextNeuMitStand.argtypes = [ctypes.POINTER(LmTextLauf), ctypes.c_int, ctypes.c_uint64]
			dll.lm_setzeTextNeuMitStand.restype = None
			dll.lm_setzeTextNeu.argtypes = [ctypes.POINTER(LmTextLauf), ctypes.c_int]
			dll.lm_setzeTextNeu.restype = None
			dll.lm_holeBildStand.argtypes = []
			dll.lm_holeBildStand.restype = ctypes.c_uint64
			try:  # Befund D (09.11.): Zeiger beim Tippen ausblenden
				dll.lm_zeigerBisBewegungAus.argtypes = []
				dll.lm_zeigerBisBewegungAus.restype = ctypes.c_int
				dll.lm_holeZeigerBisBewegungAus.argtypes = []
				dll.lm_holeZeigerBisBewegungAus.restype = ctypes.c_int
				dll.zeigerTippVerfuegbar = True
			except AttributeError:
				dll.zeigerTippVerfuegbar = False
			try:  # Stand nur nachsehen, ohne das Abbild zu verschieben (09.11.; ältere DLL: es bleibt beim alten Weg)
				dll.lm_holeBildStandNur.argtypes = []
				dll.lm_holeBildStandNur.restype = ctypes.c_uint64
				if hasattr(dll, "lm_setzeSchriftOrdner"):
					dll.lm_setzeSchriftOrdner.argtypes = [ctypes.c_wchar_p]
					dll.lm_setzeSchriftOrdner.restype = None
				if hasattr(dll, "lm_setzeTextNeuFett"):
					dll.lm_setzeTextNeuFett.argtypes = [ctypes.c_int]
					dll.lm_setzeTextNeuFett.restype = None
				if hasattr(dll, "lm_holeTextNeuGerollt"):
					dll.lm_holeTextNeuGerollt.argtypes = []
					dll.lm_holeTextNeuGerollt.restype = ctypes.c_int
			except AttributeError:
				pass
			dll.lm_holeAusschnitt.argtypes = [ctypes.POINTER(ctypes.c_int)] * 4
			dll.lm_holeAusschnitt.restype = ctypes.c_int
			dll.lm_holeTextNeuInfo.argtypes = [ctypes.POINTER(LmTextNeuInfo)]
			dll.lm_holeTextNeuInfo.restype = None
			dll.textNeuVerfuegbar = True  # Schrift neu zeichnen (xFont-Prinzip)
		except AttributeError:
			dll.textNeuVerfuegbar = False
			log.info("NVZoom: Die DLL kann die Schrift nicht neu zeichnen (zu alt)")
		try:
			dll.lm_setzeTextWissen.argtypes = [ctypes.c_int]
			dll.lm_setzeTextWissen.restype = None
			dll.textWissenVerfuegbar = True  # Läufe nur sammeln (Textwissen für den Filter zweifarbig)
		except AttributeError:
			dll.textWissenVerfuegbar = False
			log.info("NVZoom: Die DLL kennt das Textwissen für zweifarbig nicht (zu alt)")
		try:
			dll.lm_setzeTeilung.argtypes = [ctypes.c_int]
			dll.lm_setzeTeilung.restype = None
			dll.lm_holeTeilung.argtypes = [ctypes.POINTER(LmTeilung)]
			dll.lm_holeTeilung.restype = ctypes.c_int
			dll.teilungVerfuegbar = True  # Bildschirmteilung (Griff an der Trennlinie, Stand der Teilung)
		except AttributeError:
			dll.teilungVerfuegbar = False
			log.info("NVZoom: Die DLL kennt die Bildschirmteilung nicht (zu alt)")
		try:
			dll.lm_setzeLupenBereich.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeLupenBereich.restype = None
			dll.bereichVerfuegbar = True  # Apps-Seite (16.11.): die Lupe nur in einem Teil des Bildschirms
		except AttributeError:
			dll.bereichVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Lupen-Bereich nicht (zu alt) - Apps-Seite fällt auf die alte automatische Teilung zurück")
		try:
			dll.lm_setzeNurBildschirm.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeNurBildschirm.restype = None
			dll.lm_holeNurBildschirm.argtypes = [ctypes.POINTER(ctypes.c_int)]
			dll.lm_holeNurBildschirm.restype = ctypes.c_int
			dll.nurBildschirmVerfuegbar = True  # Vergrößern auf (14.12.): nur ein Bildschirm, der andere bleibt unvergrößert
		except AttributeError:
			dll.nurBildschirmVerfuegbar = False
			log.info("NVZoom: Die DLL kann nur einen Bildschirm vergrößern nicht (zu alt) - die Lupe folgt allen Bildschirmen")
		try:
			dll.lm_setzeAnfasser.argtypes = [ctypes.c_int] * 10
			dll.lm_setzeAnfasser.restype = None
			dll.lm_holeAnfasser.argtypes = [ctypes.POINTER(LmAnfasser)]
			dll.lm_holeAnfasser.restype = ctypes.c_int
			dll.anfasserVerfuegbar = True  # Anfasser der Apps-Seite (Tafelkamera): Knopf zum Ziehen, Lasche zum Zurückholen
		except AttributeError:
			dll.anfasserVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Anfasser nicht (zu alt) - die Apps-Seite lässt sich nur mit den Tasten schieben")
		try:
			dll.lm_setzeLokator.argtypes = [ctypes.c_int, ctypes.c_uint32, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeLokator.restype = None
			dll.lm_holeLokator.argtypes = [ctypes.POINTER(ctypes.c_int32)]
			dll.lm_holeLokator.restype = ctypes.c_int
			dll.lokatorVerfuegbar = True  # Lokator (Markierung des vergrößerten Bereichs in der unvergrößerten Hälfte)
		except AttributeError:
			dll.lokatorVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Lokator nicht (zu alt)")
		try:
			dll.lm_kannFilter.argtypes = [ctypes.c_int]
			dll.lm_kannFilter.restype = ctypes.c_int
			dll.filterHelligkeitVerfuegbar = bool(dll.lm_kannFilter(logik.FILTER_HELLIGKEIT))  # Filter 5 "Helligkeit invertiert"
			dll.filterVerlaufVerfuegbar = bool(dll.lm_kannFilter(logik.MASCHINE_VERLAUF))  # Verlauf zwischen zwei Farben (0.9.5)
		except AttributeError:
			dll.filterHelligkeitVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Filter 'Helligkeit invertiert' nicht (zu alt)")
		try:
			dll.lm_setzeZeigerLokator.argtypes = [ctypes.c_int, ctypes.c_uint32, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeZeigerLokator.restype = None
			dll.zeigerLokatorVerfuegbar = True  # dauerhafter Zeiger-Lokator (Kreis, Kreuz, Fadenkreuz um den Mauszeiger)
		except AttributeError:
			dll.zeigerLokatorVerfuegbar = False
			log.info("NVZoom: Die DLL kennt den Zeiger-Lokator nicht (zu alt)")
		try:
			# Wort-Marke fürs Mitlesen (die Logik dazu liegt in mitlesen.py): Rechteck in Bildschirmpixeln (alles 0 = aus), Aussehen (art 1 Block, 2 Unterstrich, 3 Rahmen)
			dll.lm_setzeWortMarke.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_int]
			dll.lm_setzeWortMarke.restype = None
			dll.lm_setzeWortMarkenAussehen.argtypes = [ctypes.c_int, ctypes.c_uint32, ctypes.c_int]
			dll.lm_setzeWortMarkenAussehen.restype = None
			dll.wortMarkeVerfuegbar = True
		except AttributeError:
			dll.wortMarkeVerfuegbar = False
			log.info("NVZoom: Die DLL kennt die Wort-Marke nicht (zu alt)")
		try:  # Shader-Zwischenspeicher im Datenordner von NVZoom (die Maschine nähme sonst %LOCALAPPDATA%\FreieLupe\shader)
			dll.lm_setzeShaderOrdner.argtypes = [ctypes.c_wchar_p]
			dll.lm_setzeShaderOrdner.restype = None
			if not sicher.istSicher():
				dll.lm_setzeShaderOrdner(os.path.join(umbenennung.datenOrdner(), "shader"))
		except AttributeError:
			log.info("NVZoom: Die DLL kennt den Ordner für den Shader-Zwischenspeicher nicht (zu alt)")
		try:  # Mitgelieferte, vorübersetzte Shader (nur lesen). Secure Mode: nichts schreiben, auch nicht nach %LOCALAPPDATA% (dort ist es der Ordner von SYSTEM)
			dll.lm_setzeShaderPaket.argtypes = [ctypes.c_wchar_p, ctypes.c_int]
			dll.lm_setzeShaderPaket.restype = None
			dll.lm_setzeShaderPaket(_SHADER_PAKET if os.path.isdir(_SHADER_PAKET) else None, 1 if sicher.istSicher() else 0)
		except AttributeError:
			log.info("NVZoom: Die DLL kennt mitgelieferte Shader nicht (zu alt)")
		einfrieren.bindeDll(dll)  # Einfrieransichten (die Logik dazu liegt in einfrieren.py)
		return dll
	except Exception:
		log.error(f"NVZoom: lupenmaschine.dll konnte nicht geladen werden ({_DLL_PFAD})", exc_info=True)
		return None


def _kantenscharfVerfuegbar() -> bool:
	"""True, wenn die geladene DLL lm_setzeSchriftEntfaerben kennt (und damit die Glättung "kantenscharf")."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "schriftEntfaerbenVerfuegbar", False))


def _etappeAVerfuegbar() -> bool:
	"""True, wenn die geladene DLL die Funktionen aus Etappe A kennt (smart invertiert, Farbanpassung, Zeigerfarbe, Schreibmarke ...)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "etappeAVerfuegbar", False))


def _objektLage(obj):
	"""Lage eines NVDA-Objekts (links, oben, rechts, unten), frisch vom Programm gefragt (NVDAs eigener Wert wird je Durchlauf zwischengespeichert); None = unbekannt."""
	try:
		l, o, b, h = obj.IAccessibleObject.accLocation(obj.IAccessibleChildID)
		return (l, o, l + b, o + h) if b > 0 and h > 0 else None
	except Exception:
		return None


def _filterStufe() -> int:
	"""Filterstufe der geladenen DLL (siehe logik.filterNamen): 0 ohne smart, 1 mit smart invertiert, 2 auch mit Helligkeit invertiert, 3 auch zwei Farben und eingefärbt."""
	dll = _plugin._dll if _plugin is not None else None
	if dll is None or not getattr(dll, "etappeAVerfuegbar", False):
		return 0
	if getattr(dll, "filterVerlaufVerfuegbar", False) and getattr(dll, "zweifarbigVerfuegbar", False):
		return 3
	return 2 if getattr(dll, "filterHelligkeitVerfuegbar", False) else 1


def _etappeBVerfuegbar() -> bool:
	"""True, wenn die geladene DLL die Funktionen aus Etappe B kennt (Lupenfenster, Zeilenlupe, Übersicht, Einfrieren, Mausrad-Zoom)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "etappeBVerfuegbar", False))


def _qualitaetVerfuegbar() -> bool:
	"""True, wenn die geladene DLL den Leistungswächter kennt (Qualität automatisch anpassen)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "qualitaetVerfuegbar", False))


# Text neu schreiben (xFont-Prinzip) ruht: kein Schalter, keine Taste, kein Sammeln mehr (spart CPU). Die Funktion bleibt im Code; wer sie wieder
# freigibt, setzt das auf True (Tests tun es, um den ruhenden Ablauf weiter zu prüfen). Der gespeicherte Wert "textNeu" wirkt nur dann.
TEXT_NEU_FREIGEGEBEN = False


def _textNeuVerfuegbar() -> bool:
	"""True, wenn die geladene DLL die Schrift neu zeichnen kann (lm_setzeTextNeu und Verwandte)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "textNeuVerfuegbar", False))


def _teilungVerfuegbar() -> bool:
	"""True, wenn die geladene DLL die Bildschirmteilung kennt (lm_setzeTeilung und lm_holeTeilung) und die angedockte Ansicht kann."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "teilungVerfuegbar", False)) and bool(getattr(dll, "ansichtVerfuegbar", False))


def _zeigerLokatorVerfuegbar() -> bool:
	"""True, wenn die geladene DLL den dauerhaften Zeiger-Lokator kennt (lm_setzeZeigerLokator)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "zeigerLokatorVerfuegbar", False))


def _lokatorVerfuegbar() -> bool:
	"""True, wenn die geladene DLL den Lokator kennt (lm_setzeLokator und lm_holeLokator)."""
	dll = _plugin._dll if _plugin is not None else None
	return dll is not None and bool(getattr(dll, "lokatorVerfuegbar", False))


class _GUITHREADINFO(ctypes.Structure):
	_fields_ = [
		("cbSize", ctypes.c_uint32), ("flags", ctypes.c_uint32), ("hwndActive", ctypes.c_void_p),
		("hwndFocus", ctypes.c_void_p), ("hwndCapture", ctypes.c_void_p), ("hwndMenuOwner", ctypes.c_void_p),
		("hwndMoveSize", ctypes.c_void_p), ("hwndCaret", ctypes.c_void_p),
		("rcCaret", ctypes.c_long * 4),
	]


def _systemSchreibmarkenHoehe() -> int:
	"""Höhe des Windows-Textcursors im Vordergrund-Faden in Pixeln; 0, wenn es keinen gibt."""
	info = _GUITHREADINFO()
	info.cbSize = ctypes.sizeof(info)
	if not ctypes.windll.user32.GetGUIThreadInfo(0, ctypes.byref(info)) or not info.hwndCaret:
		return 0
	return max(0, int(info.rcCaret[3] - info.rcCaret[1]))


def _dpiFaktor(dll=None) -> float:
	"""Windows-Skalierung als Faktor (100 % = 1, 200 % = 2). Dicken von Schreibmarke und Fokus-Rahmen sind für 100 % gedacht; auf einem
	4K-Bildschirm mit 200 % waren sie nur halb so groß und kaum zu sehen (Volltest 27.10.).
	Kann die Maschine Dicken selbst nach der DPI des Bildschirms rechnen (lm_setzeDickenNachDpi), schaltet das hier ein und der Faktor ist 1
	(sonst falsch bei gemischter Skalierung: die Lupe arbeitet auf dem Bildschirm mit der Maus, nicht auf dem Hauptbildschirm)."""
	if dll is not None and getattr(dll, "dickenDpiVerfuegbar", False):
		try:
			dll.lm_setzeDickenNachDpi(1)
			return 1.0
		except Exception:
			pass
	try:
		return max(1.0, min(4.0, ctypes.windll.user32.GetDpiForSystem() / 96.0))
	except (AttributeError, OSError):
		return 1.0


def _systemSchreibmarkenRechteck(hwnd) -> tuple[int, int, int, int] | None:
	"""Rechteck des Windows-Textcursors (links, oben, rechts, unten) in Bildschirm-Pixeln, wenn er im Fenster hwnd steht; sonst None.
	Ersatz für Textfelder, deren Schreibmarke am Textende keine Lage hat (EM_POSFROMCHAR liefert dort -1: Volltest 27.10.)."""
	info = _GUITHREADINFO()
	info.cbSize = ctypes.sizeof(info)
	if not ctypes.windll.user32.GetGUIThreadInfo(0, ctypes.byref(info)) or not info.hwndCaret:
		return None
	if hwnd and int(info.hwndCaret) != int(hwnd):
		return None
	l, o, r, u = (int(v) for v in info.rcCaret)
	if u - o <= 0:
		return None
	from ctypes import wintypes

	punkt = wintypes.POINT(l, o)
	if not ctypes.windll.user32.ClientToScreen(ctypes.c_void_p(info.hwndCaret), ctypes.byref(punkt)):
		return None
	return (punkt.x, punkt.y, punkt.x + max(1, r - l), punkt.y + (u - o))


class _NVZoomSeite(SettingsPanel):
	"""Gemeinsames der drei NVZoom-Einstellungsseiten ("NVZoom", "NVZoom: Lesen", "NVZoom: Erweitert"). Jede Seite baut und speichert nur ihre eigenen Felder."""

	def _gruppe(self, seite, titel: str):
		"""Gruppe mit Rahmen und Überschrift (wie NVDA). Ihre Elemente MÜSSEN die StaticBox als Elternfenster haben - mit der Seite als
		Eltern lagen sie neben dem Rahmen und Windows malte Reste an falscher Stelle (Knopf "Ausgewählte App entfernen" mitten in der Seite)."""
		sizer = wx.StaticBoxSizer(wx.VERTICAL, self, label=titel)
		box = sizer.GetStaticBox()
		gruppe = guiHelper.BoxSizerHelper(box, sizer=sizer)
		seite.addItem(gruppe, flag=wx.EXPAND)
		return gruppe, box

	@property
	def _importiert(self) -> bool:
		"""Wurde auf irgendeiner NVZoom-Seite dieses Einstellungsdialogs importiert? Das Merkmal hängt am Dialog, nicht an der Seite: Seiten werden erst
		beim ersten Öffnen gebaut, und keine darf beim Schließen mit OK die importierten Werte mit ihren alten Feldern überschreiben."""
		return bool(getattr(self.GetTopLevelParent(), "_nvzoomImportiert", False))

	@_importiert.setter
	def _importiert(self, wert: bool) -> None:
		if wert:  # False nur beim Bauen einer Seite (programme.baueEinstellungsGruppe): ein früherer Import bleibt gültig
			self.GetTopLevelParent()._nvzoomImportiert = True

	def _speichere(self, einst) -> None:
		raise NotImplementedError

	def onSave(self) -> None:
		if not self._importiert:
			self._speichere(config.conf["nvZoom"])
		# Bei einem Import zeigen die Felder noch die alten Werte und dürfen sie nicht überschreiben: nur anwenden
		if _plugin is not None:
			_plugin._wendeEinstellungenAn()
			if _plugin._fenster is not None:
				_plugin._fenster.themaAnwenden()


class NVZoomEinstellungen(_NVZoomSeite):
	"""Hauptseite "NVZoom" in den NVDA-Einstellungen: das, was man oft ändert (Vergrößerung, Farben, Glättung, Zeiger, Markierungen, Ansicht).
	Die Nummern der ersten Felder sind fest (Testskripte setzen per Nummer): 0 Vergrößerung, 1 Farbfilter, 2 Helligkeit, 3 Kontrast,
	4 Mauszeiger-Größe, 5 Mauszeiger-Farbe, 6 Zeiger-Lokator, 7 Schreibmarke, 8 Fokus-Rahmen, 9 Markierungsfarbe, 10 Markierungsstärke,
	11 Ansicht, 12 Größe der Lupe, 13 Teilung, 14 Anteil bei Teilung, 15 Lokator, 16 Lupe beim Start, 17 Bedienfenster beim Start.
	(Das Farbpaar für zweifarbig steht nur bei logik.ZWEIFARBIG_FREIGEGEBEN als Feld 4 dazwischen; solange der Filter ruht, gibt es das Feld nicht.)
	Glättung (nur für Fachleute) steht auf der Seite "Erweitert", Text neu schreiben und Qualität automatisch gibt es nicht mehr als Felder.
	Felder, die nur in bestimmten Lagen gelten (Farbpaar, Größe der Lupe, Anteil, Lokator), bleiben stehen und sind sonst abgeschaltet (Enable(False)):
	so springt nichts im Layout und der Bildschirmleser meldet "nicht verfügbar", statt dass Felder verschwinden und wieder auftauchen."""

	title = _CATEGORY

	def makeSettings(self, settingsSizer) -> None:
		seite = guiHelper.BoxSizerHelper(self, sizer=settingsSizer)
		einst = config.conf["nvZoom"]
		helfer, box = self._gruppe(seite, _("Vergrößerung und Farben"))

		# Auswahlliste statt Zahlenfeld mit Kommastellen: guiHelper kennt wx.SpinCtrlDouble nicht (am PC gefunden),
		# und eine Liste ist mit Screenreader schneller bedient.
		aktuellerZoom = float(einst["zoom"])
		self._zoomStufen = logik.zoomStufen(aktuellerZoom)
		self.zoomAuswahl = helfer.addLabeledControl(
			_("&Vergrößerung:"), wx.Choice, choices=[logik.zoomText(s) for s in self._zoomStufen]
		)
		self.zoomAuswahl.SetSelection(
			min(range(len(self._zoomStufen)), key=lambda i: abs(self._zoomStufen[i] - aktuellerZoom))
		)

		etappeA = _etappeAVerfuegbar()
		self.filterAuswahl = helfer.addLabeledControl(
			_("&Farbfilter:"), wx.Choice, choices=[_(n) for _f, n in logik.farbWahl(_filterStufe())]
		)
		self.filterAuswahl.SetSelection(logik.farbWahlIndex(einst["filter"], str(einst["farbpaar"]), str(einst["einfaerbFarbe"]), _filterStufe()))

		# Helligkeit und Kontrast: nur mit neuer DLL (Sättigung und Tönung stehen nur noch im Bedienfenster)
		self.helligkeitAuswahl = self.kontrastAuswahl = None
		if etappeA:
			self.helligkeitAuswahl = helfer.addLabeledControl(_("&Helligkeit:"), wx.Choice, choices=[_(n) for n in logik.stufenNamen()])
			self.helligkeitAuswahl.SetSelection(logik.stufeIndex(einst["helligkeit"]))
			self.kontrastAuswahl = helfer.addLabeledControl(_("&Kontrast:"), wx.Choice, choices=[_(n) for n in logik.stufenNamen()])
			self.kontrastAuswahl.SetSelection(logik.stufeIndex(einst["kontrast"]))

		self.farbpaarAuswahl = None  # zweifarbig ruht (logik.ZWEIFARBIG_FREIGEGEBEN): das Farbpaar wird nirgends mehr gebraucht
		if logik.ZWEIFARBIG_FREIGEGEBEN:
			self.farbpaarAuswahl = helfer.addLabeledControl(
				_("Farbpaar für &zweifarbig:"), wx.Choice, choices=[_(n) for n in logik.farbpaarNamen()]
			)
			self.farbpaarAuswahl.SetSelection(logik.farbpaarIndex(str(einst["farbpaar"])))

		helfer, box = self._gruppe(seite, _("Mauszeiger und Markierungen"))
		self.zeigerAuswahl = helfer.addLabeledControl(
			_("&Mauszeiger:"), wx.Choice, choices=[_(n) for n in logik.ZEIGER_NAMEN]
		)
		self.zeigerAuswahl.SetSelection(logik.zeigerIndex(float(einst["zeigerGroesse"])))

		# Zeigerfarbe und Schreibmarke: nur mit neuer DLL
		self.zeigerFarbeAuswahl = self.schreibmarkeAuswahl = None
		if etappeA:
			self.zeigerFarbeAuswahl = helfer.addLabeledControl(
				_("Mauszeiger-&Farbe:"), wx.Choice, choices=[_(n) for n in logik.zeigerFarbeNamen()]
			)
			self.zeigerFarbeAuswahl.SetSelection(logik.zeigerFarbeIndex(str(einst["zeigerFarbe"])))
		# Zeiger-Lokator (dauerhafte Markierung um den Mauszeiger): Farbe und Größe kommen vom Zeiger, die Bedingung steht auf der Seite "Erweitert"
		self.zeigerLokatorAuswahl = None
		if _zeigerLokatorVerfuegbar():
			self.zeigerLokatorAuswahl = helfer.addLabeledControl(
				_("&Zeiger-Lokator:"), wx.Choice, choices=[_(n) for n in logik.ZEIGERLOKATOR_NAMEN]
			)
			self.zeigerLokatorAuswahl.SetSelection(logik.zeigerLokatorBegrenze(einst["zeigerLokator"]))
		if etappeA:
			self.schreibmarkeAuswahl = helfer.addLabeledControl(
				_("Sch&reibmarke hervorheben:"), wx.Choice, choices=[_(n) for n in logik.SCHREIBMARKE_ARTEN]
			)
			self.schreibmarkeAuswahl.SetSelection(logik.schreibmarkeArt(einst["schreibmarkeArt"]))

		# Fokus-Rahmen: "aus" und die drei Arten in einer Liste (wie ZoomText "Fokus-Verbesserung": Rahmen, Block, Unterstrich)
		self.rahmenAuswahl = helfer.addLabeledControl(
			_("Fokus-&Rahmen:"), wx.Choice, choices=[_("aus")] + [_(n) for n in logik.FOKUS_RAHMEN_ART_NAMEN]
		)
		self.rahmenAuswahl.SetSelection(logik.fokusRahmenAuswahlIndex(einst["fokusRahmen"], einst["fokusRahmenArt"]))

		# Eine Farbe und eine Stärke für Schreibmarke, Fokus-Rahmen, Lokator und Mitlesen
		self.markierungFarbeAuswahl = helfer.addLabeledControl(
			_("&Markierungsfarbe:"), wx.Choice, choices=[_(n) for n in logik.fokusFarbeNamen()]
		)
		self.markierungFarbeAuswahl.SetSelection(logik.fokusFarbeIndex(str(einst["markierungFarbe"])))
		self.markierungStaerkeAuswahl = helfer.addLabeledControl(
			_("Markierungs&stärke:"), wx.Choice, choices=[_(n) for n in logik.MARKIERUNG_STAERKEN]
		)
		self.markierungStaerkeAuswahl.SetSelection(logik.markierungStaerkeBegrenze(einst["markierungStaerke"]))

		# Ansicht: Vollbild, Lupenfenster, Zeilenlupe oder angedockt (wie ZoomText "Zoom Window Type"); Reihenfolge wie bei der Taste Z
		helfer, box = self._gruppe(seite, _("Ansicht und Teilung"))
		etappeB = _etappeBVerfuegbar()
		self._etappeB = etappeB
		self.ansichtAuswahl = helfer.addLabeledControl(
			_("&Ansicht:"), wx.Choice, choices=[_(n) for n in logik.ansichtNamenGeordnet(etappeB)]
		)
		self.ansichtAuswahl.SetSelection(logik.ansichtIndex(einst["ansicht"], etappeB))
		kleinster = logik.ANSICHT_ANTEIL_MIN_ZEILE if etappeB else logik.ANSICHT_ANTEIL_MIN
		self.ansichtAnteil = helfer.addLabeledControl(
			# Kurz halten: eine lange Beschriftung macht die Seite breiter als das Fenster (waagrechter Rollbalken). Die Grenzen je Ansicht
			# (angedockt ab 20, Lupenfenster ab 10, Zeilenlupe ab 5) stehen in der Kurzinfo.
			_("Größe der L&upe in % des Bildschirms (5 bis 80):") if etappeB else _("Größe der L&upe in % (20 bis 80):"),
			nvdaControls.SelectOnFocusSpinCtrl,
			min=kleinster,
			max=logik.ANSICHT_ANTEIL_MAX,
			initial=max(kleinster, min(logik.ANSICHT_ANTEIL_MAX, int(einst["ansichtAnteil"]))),
		)
		# Teilung: nur mit neuer DLL
		self.teilungAuswahl = self.teilungAnteil = None
		if _teilungVerfuegbar():
			self.teilungAuswahl = helfer.addLabeledControl(
				_("&Teilung:"), wx.Choice, choices=[_(n) for n in logik.teilungNamenGeordnet()]
			)
			self.teilungAuswahl.SetSelection(logik.teilungIndex(einst["teilung"]))
			self.teilungAnteil = helfer.addLabeledControl(
				_("Anteil der Lupe bei Teilung in % (20 bis 80):"),
				nvdaControls.SelectOnFocusSpinCtrl,
				min=logik.TEILUNG_ANTEIL_MIN,
				max=logik.TEILUNG_ANTEIL_MAX,
				initial=logik.teilungAnteilProzent(einst["teilungAnteil"]),
			)
		# Lokator (markiert in der unvergrößerten Hälfte den vergrößerten Bereich): Farbe = Markierungsfarbe, kein Blinken
		self.lokatorAuswahl = None
		if _lokatorVerfuegbar():
			self.lokatorAuswahl = helfer.addLabeledControl(
				_("L&okator:"), wx.Choice, choices=[_(n) for n in logik.LOKATOR_NAMEN]
			)
			self.lokatorAuswahl.SetSelection(logik.lokatorBegrenze(einst["lokator"]))

		helfer, box = self._gruppe(seite, _("Start"))
		self.beimStartAuswahl = helfer.addLabeledControl(_("Lupe beim &Start von NVDA:"), wx.Choice, choices=[_(n) for n in logik.START_NAMEN])
		self.beimStartAuswahl.SetSelection(logik.startBegrenze(einst["beimStart"]))
		self.bedienBeimStartKasten = helfer.addItem(wx.CheckBox(box, label=_("&Bedienfenster beim Start der Lupe öffnen")))
		self.bedienBeimStartKasten.SetValue(bool(einst["bedienBeimStart"]))
		self.assistentKnopf = None
		if not sicher.istSicher():  # Anmeldebildschirm: der Assistent schreibt Einstellungen
			self.assistentKnopf = helfer.addItem(wx.Button(box, label=_("Start&assistent …")))
			self.assistentKnopf.Bind(wx.EVT_BUTTON, self._beiAssistent)
		# Sichern (28.11.: aus dem Dialog Verwalten hierher). Steht am Ende, damit die Nummern der Felder davor fest bleiben (Testskripte).
		helfer, box = self._gruppe(seite, _("Sichern"))
		self.exportKnopf = helfer.addItem(wx.Button(box, label=_("Einstellungen &exportieren …")))
		self.exportKnopf.Bind(wx.EVT_BUTTON, lambda e: programme.exportiereEinstellungen(self))
		self.importKnopf = helfer.addItem(wx.Button(box, label=_("Einstellungen &importieren …")))
		self.importKnopf.Bind(wx.EVT_BUTTON, lambda e: programme._beiImport(self))
		if not sicher.darfSchreiben():  # Secure Mode: Export und Import brauchen Dateien bzw. Speichern
			self.exportKnopf.Disable()
			self.importKnopf.Disable()
		# Rahmendicke (Dirigent Runde 10): am Ende der Seite, damit die Nummern der Felder davor fest bleiben (Testskripte)
		helfer, box = self._gruppe(seite, _("Rahmen"))
		self.rahmenDickeAuswahl = helfer.addLabeledControl(
			_("Rahmen&dicke:"), wx.Choice, choices=[_(n) for n in logik.rahmenDickeNamen()]
		)
		self.rahmenDickeAuswahl.SetSelection(logik.rahmenDickeWahl(einst["rahmenDicke"]))
		# Vergrößern auf (14.12.2026): ganz am Ende der Seite, damit die Nummern der Felder davor fest bleiben (Testskripte). Mit nur einem Bildschirm gibt es nur "allen Bildschirmen".
		helfer, box = self._gruppe(seite, _("Mehrere Bildschirme"))
		try:
			self._bildschirmListe = bildschirme.alle()
		except Exception:
			log.debugWarning("NVZoom: Bildschirme nicht gelesen", exc_info=True)
			self._bildschirmListe = []
		self.vergroessernAufAuswahl = helfer.addLabeledControl(_("Vergrößern a&uf:"), wx.Choice, choices=_bildschirmWahlTexte(self._bildschirmListe))
		self._vergroessernAufStart = bildschirme.wahlIndex(self._bildschirmListe, str(einst["nurBildschirm"]))
		self.vergroessernAufAuswahl.SetSelection(self._vergroessernAufStart)
		# Neue Fassungen (0.2.27): ganz am Ende, damit die Nummern der Felder davor fest bleiben. Der Wert gehört dem Plugin nvZoomUpdate (eigener Abschnitt).
		helfer, box = self._gruppe(seite, _("Neue Fassungen"))
		self.updateKasten = helfer.addItem(wx.CheckBox(box, label=_("Beim Start nach &neuen Fassungen suchen")))
		try:
			self.updateKasten.SetValue(config.conf["nvZoomUpdate"]["suchen"] not in (False, "False"))
		except KeyError:
			self.updateKasten.SetValue(True)
		if not sicher.darfSchreiben():  # Secure Mode: dort wird ohnehin nie gesucht
			self.updateKasten.Disable()
		# Sprachbefehle (0.2.47): ganz am Ende, damit die Nummern der Felder davor fest bleiben
		helfer, box = self._gruppe(seite, _("Sprachbefehle"))
		self.spracheKasten = helfer.addItem(wx.CheckBox(box, label=_("Sprachbefehle er&lauben (NVDA+Z, dann W)")))
		self.spracheKasten.SetValue(bool(einst["sprachbefehle"]))
		if sicher.istSicher():  # Anmeldebildschirm: dort nie ein Mikrofon
			self.spracheKasten.Disable()
		# KI-Hilfe (0.9.4): ab Werk aus; beim Einschalten öffnet sich der Assistent (kiassistent.py)
		helfer, box = self._gruppe(seite, _("KI-Hilfe"))
		self.kiKasten = helfer.addItem(wx.CheckBox(box, label=_("Bilder und Fenster von einer &KI beschreiben lassen (wird mit einem Assistenten eingerichtet)")))
		self._kiVorher = programme.leseBasis(config.conf, "kiHilfe", False)
		self.kiKasten.SetValue(self._kiVorher)
		if not sicher.darfSchreiben() or _plugin is None:
			self.kiKasten.Disable()
		# Fette Schrift (0.9.5): am Ende, damit die Nummern der Felder davor fest bleiben
		helfer, box = self._gruppe(seite, _("Schrift"))
		self.fettKasten = helfer.addItem(wx.CheckBox(box, label=_("Fette &Schrift (NVDA+Z, dann Umschalt+B)")))
		self.fettKasten.SetValue(bool(einst["fetteSchrift"]))

		for steuerelement in (self.filterAuswahl, self.ansichtAuswahl, self.teilungAuswahl):
			if steuerelement is not None:
				steuerelement.Bind(wx.EVT_CHOICE, self._aktualisiereAbhaengige)
		self._aktualisiereAbhaengige()
		hilfe.erklaereSeite(self, {
			"zoomAuswahl": "zoom", "filterAuswahl": "filter", "helligkeitAuswahl": "helligkeit", "kontrastAuswahl": "kontrast",
			"farbpaarAuswahl": "farbpaar", "zeigerAuswahl": "zeigerGroesse",
			"zeigerFarbeAuswahl": "zeigerFarbe", "zeigerLokatorAuswahl": "zeigerLokator", "schreibmarkeAuswahl": "schreibmarke",
			"rahmenAuswahl": "fokusRahmen", "markierungFarbeAuswahl": "markierungFarbe", "markierungStaerkeAuswahl": "markierungStaerke",
			"ansichtAuswahl": "ansicht", "ansichtAnteil": "ansichtAnteil", "teilungAuswahl": "teilung", "teilungAnteil": "teilungAnteil",
			"lokatorAuswahl": "lokator", "beimStartAuswahl": "beimStart", "bedienBeimStartKasten": "bedienBeimStart", "assistentKnopf": "assistent",
			"exportKnopf": "export", "importKnopf": "import", "rahmenDickeAuswahl": "rahmenDicke", "vergroessernAufAuswahl": "nurBildschirm", "updateKasten": "update", "spracheKasten": "sprachbefehle", "fettKasten": "fetteSchrift", "kiKasten": "kiHilfe",
		})

	def _beiAssistent(self, evt) -> None:
		"""Knopf "Startassistent …": öffnet den Assistenten (programme.py). Er läuft nach dem Schließen dieses Dialogs weiter, wenn er gerade modal blockiert."""
		if _plugin is None:
			return
		if wx.MessageBox(
			_("Der Assistent übernimmt seine Auswahl direkt. Änderungen auf den NVZoom-Seiten, die Sie hier noch nicht mit OK gespeichert haben, werden dann nicht mehr gespeichert. Assistent jetzt öffnen?"),
			_("Startassistent"), wx.YES_NO | wx.ICON_QUESTION, self,
		) != wx.YES:
			return
		self._importiert = True  # wie nach einem Import: die Felder dieses Dialogs überschreiben die Werte des Assistenten nicht
		wx.CallAfter(_plugin._assistentOeffnen)

	def _aktualisiereAbhaengige(self, evt=None) -> None:
		"""Felder, die nur in bestimmten Lagen gelten, ein- oder abschalten: Farbpaar nur beim Filter zweifarbig, Größe der Lupe nur bei Ansicht
		ungleich Vollbild, Anteil nur bei Teilung, Lokator nur bei angedockter Ansicht oder Teilung."""
		if evt is not None:
			evt.Skip()
		if self.farbpaarAuswahl is not None:
			self.farbpaarAuswahl.Enable(logik.farbWahlWerte(self.filterAuswahl.GetSelection(), _filterStufe())["filter"] == logik.FILTER_ZWEIFARBIG)
		art = logik.ansichtArtAusIndex(self.ansichtAuswahl.GetSelection(), self._etappeB)
		teilung = logik.teilungAusIndex(self.teilungAuswahl.GetSelection()) if self.teilungAuswahl is not None else 0
		self.ansichtAnteil.Enable(art != 0)
		if self.teilungAnteil is not None:
			self.teilungAnteil.Enable(teilung != 0)
		if self.lokatorAuswahl is not None:
			self.lokatorAuswahl.Enable(teilung != 0 or art in (1, 2, 3, 4))

	def _speichere(self, einst) -> None:
		einst["zoom"] = self._zoomStufen[self.zoomAuswahl.GetSelection()]
		for schluessel, wert in logik.farbWahlWerte(self.filterAuswahl.GetSelection(), _filterStufe()).items():
			einst[schluessel] = wert
		if self.helligkeitAuswahl is not None:
			einst["helligkeit"] = logik.STUFEN_PROZENT[self.helligkeitAuswahl.GetSelection()]
			einst["kontrast"] = logik.STUFEN_PROZENT[self.kontrastAuswahl.GetSelection()]
		if self.zeigerFarbeAuswahl is not None:
			einst["zeigerFarbe"] = logik.ZEIGER_FARBEN[self.zeigerFarbeAuswahl.GetSelection()][0]
			einst["schreibmarkeArt"] = self.schreibmarkeAuswahl.GetSelection()
		if self.farbpaarAuswahl is not None:
			einst["farbpaar"] = logik.FARBPAARE[self.farbpaarAuswahl.GetSelection()].name
		einst["zeigerGroesse"] = logik.ZEIGER_STUFEN[self.zeigerAuswahl.GetSelection()]
		if self.zeigerLokatorAuswahl is not None:
			einst["zeigerLokator"] = logik.zeigerLokatorBegrenze(self.zeigerLokatorAuswahl.GetSelection())
		an, art = logik.fokusRahmenAusAuswahl(self.rahmenAuswahl.GetSelection(), einst["fokusRahmenArt"])
		einst["fokusRahmen"] = an
		einst["fokusRahmenArt"] = art
		einst["markierungFarbe"] = logik.FOKUS_FARBEN[self.markierungFarbeAuswahl.GetSelection()][0]
		einst["markierungStaerke"] = logik.markierungStaerkeBegrenze(self.markierungStaerkeAuswahl.GetSelection())
		einst["rahmenDicke"] = logik.rahmenDickeWahl(self.rahmenDickeAuswahl.GetSelection())
		art = logik.ansichtArtAusIndex(self.ansichtAuswahl.GetSelection(), self._etappeB)
		einst["ansicht"] = art
		einst["ansichtAnteil"] = logik.ansichtAnteilProzent(self.ansichtAnteil.GetValue(), art)
		if self.teilungAuswahl is not None:
			einst["teilung"] = logik.teilungAusIndex(self.teilungAuswahl.GetSelection())
			einst["teilungAnteil"] = logik.teilungAnteilProzent(self.teilungAnteil.GetValue())
		if self.lokatorAuswahl is not None:
			einst["lokator"] = logik.lokatorBegrenze(self.lokatorAuswahl.GetSelection())
		einst["beimStart"] = logik.startBegrenze(self.beimStartAuswahl.GetSelection())
		einst["bedienBeimStart"] = self.bedienBeimStartKasten.GetValue()
		if self.spracheKasten.IsEnabled():
			einst["sprachbefehle"] = self.spracheKasten.GetValue()
		einst["fetteSchrift"] = self.fettKasten.GetValue()
		if self.kiKasten.IsEnabled() and self.kiKasten.GetValue() != self._kiVorher and _plugin is not None:
			self._kiVorher = self.kiKasten.GetValue()  # "Übernehmen" und danach OK: nur einmal
			_plugin._kiUmschalten(self._kiVorher)
		wahl = self.vergroessernAufAuswahl.GetSelection()
		if wahl != self._vergroessernAufStart:  # nur bei einer Änderung schreiben: ein gerade abgesteckter Bildschirm bleibt sonst vorgemerkt
			programme.schreibeBasis(config.conf, "nurBildschirm", bildschirme.kennungAusWahl(self._bildschirmListe, wahl))  # gilt für ganz NVZoom, auch bei einem Programmprofil
		if self.updateKasten.IsEnabled():
			config.conf["nvZoomUpdate"]["suchen"] = self.updateKasten.GetValue()


class NVZoomLesenEinstellungen(_NVZoomSeite):
	"""Einstellungsseite "NVZoom: Lesen": Lesezeile, Mitlesen, Textansicht und Zwischenablage. Die Lesezeilen-Felder sind nur bei eingeschalteter Lesezeile bedienbar."""

	title = _CATEGORY + ": Lesen"  # zur Laufzeit übersetzt gesetzt (GlobalPlugin.__init__)

	def makeSettings(self, settingsSizer) -> None:
		seite = guiHelper.BoxSizerHelper(self, sizer=settingsSizer)
		einst = config.conf["nvZoom"]
		helfer, box = self._gruppe(seite, _("Lesezeile"))
		self.lesezeileKasten = helfer.addItem(wx.CheckBox(box, label=_("&Lesezeile anzeigen")))
		self.lesezeileKasten.SetValue(bool(einst["lesezeile"]))

		self.lesezeileHoehe = helfer.addLabeledControl(
			_("Lesezeilen-&Höhe in % des Bildschirms (5 bis 50):"),
			nvdaControls.SelectOnFocusSpinCtrl,
			min=round(logik.HOEHE_MIN * 100),
			max=round(logik.HOEHE_MAX * 100),
			initial=logik.hoeheNachProzent(float(einst["lesezeileHoehe"])),
		)

		self.lesezeileFarbpaarAuswahl = helfer.addLabeledControl(
			_("Lesezeilen-Farb&paar:"), wx.Choice, choices=[_(n) for n in logik.farbpaarNamen()]
		)
		self.lesezeileFarbpaarAuswahl.SetSelection(logik.farbpaarIndex(str(einst["lesezeileFarbpaar"])))

		schriften = list(logik.SCHRIFTEN)
		aktuelleSchrift = str(einst["lesezeileSchrift"])
		if aktuelleSchrift not in schriften:
			schriften.append(aktuelleSchrift)
		self._schriften = schriften
		self.schriftAuswahl = helfer.addLabeledControl(
			_("Lesezeilen-&Schriftart:"), wx.Choice, choices=schriften
		)
		self.schriftAuswahl.SetSelection(schriften.index(aktuelleSchrift))

		self.lesezeileKanteAuswahl = helfer.addLabeledControl(
			_("Lesezeilen-&Kante am Bildschirmrand:"), wx.Choice, choices=[_(n) for n in logik.LESEZEILE_KANTEN]
		)
		self.lesezeileKanteAuswahl.SetSelection(logik.lesezeileKanteBegrenze(einst["lesezeileKante"]))
		self.lesezeileKasten.Bind(wx.EVT_CHECKBOX, self._aktualisiereAbhaengige)

		# Gruppe "Mitlesen": Farbe = Markierungsfarbe, Deckkraft fest
		helfer, box = self._gruppe(seite, _("Mitlesen"))
		self.mitlesenArtAuswahl = helfer.addLabeledControl(
			_("Mitlesen: Form der &Hervorhebung:"), wx.Choice, choices=[_(n) for n in mitlesen.ART_NAMEN]
		)
		self.mitlesenArtAuswahl.SetSelection(mitlesen.artIndex(einst["mitlesenArt"]))
		self.mitlesenEinheitAuswahl = helfer.addLabeledControl(
			_("Mitlesen: &Einheit der Hervorhebung:"), wx.Choice, choices=[_(n) for n in mitlesen.EINHEIT_NAMEN]
		)
		self.mitlesenEinheitAuswahl.SetSelection(mitlesen.einheitBegrenze(einst["mitlesenEinheit"]))
		# Gruppe "Textansicht und Zwischenablage" (lesewerkzeuge.py)
		self._leseFelder = lesewerkzeuge.baueEinstellungen(self._gruppe, seite, einst)
		self._aktualisiereAbhaengige()
		hilfe.erklaereSeite(self, {
			"lesezeileKasten": "lesezeile", "lesezeileHoehe": "lesezeileHoehe", "lesezeileFarbpaarAuswahl": "lesezeileFarbpaar",
			"schriftAuswahl": "lesezeileSchrift", "lesezeileKanteAuswahl": "lesezeileKante", "mitlesenArtAuswahl": "mitlesenArt",
			"mitlesenEinheitAuswahl": "mitlesenEinheit",
		})
		lesewerkzeuge.erklaereEinstellungen(self._leseFelder)

	def _aktualisiereAbhaengige(self, evt=None) -> None:
		"""Höhe, Farbpaar, Schriftart und Kante der Lesezeile nur bedienbar, wenn die Lesezeile an ist."""
		if evt is not None:
			evt.Skip()
		an = self.lesezeileKasten.GetValue()
		for feld in (self.lesezeileHoehe, self.lesezeileFarbpaarAuswahl, self.schriftAuswahl, self.lesezeileKanteAuswahl):
			feld.Enable(an)

	def _speichere(self, einst) -> None:
		einst["lesezeile"] = self.lesezeileKasten.GetValue()
		einst["lesezeileHoehe"] = logik.prozentNachHoehe(float(self.lesezeileHoehe.GetValue()))
		paar = logik.FARBPAARE[self.lesezeileFarbpaarAuswahl.GetSelection()]
		einst["lesezeileFarbpaar"] = paar.name
		# Alte Schlüssel mitführen (Abwärtskompatibilität)
		einst["lesezeileFarbe"] = paar.schrift
		einst["lesezeileGrund"] = paar.grund
		einst["lesezeileMarke"] = paar.marke
		einst["lesezeileSchrift"] = self._schriften[self.schriftAuswahl.GetSelection()]
		einst["lesezeileKante"] = logik.lesezeileKanteBegrenze(self.lesezeileKanteAuswahl.GetSelection())
		einst["mitlesenArt"] = mitlesen.artAusIndex(self.mitlesenArtAuswahl.GetSelection())
		einst["mitlesenEinheit"] = mitlesen.einheitBegrenze(self.mitlesenEinheitAuswahl.GetSelection())
		lesewerkzeuge.speichereEinstellungen(self._leseFelder, einst)


class NVZoomErweitertEinstellungen(_NVZoomSeite):
	"""Einstellungsseite "NVZoom: Erweitert": Zoomschritte, Ausrichtung, Scrollen, Verfolgung, Maus, Kontextansicht, Farben des Bedienfensters.
	Die Listen (Zonen, Einfrieransichten, Programme, ausgenommene Apps, Export und Import) stehen im Dialog "Verwalten"."""

	title = _CATEGORY + ": Erweitert"  # zur Laufzeit übersetzt gesetzt (GlobalPlugin.__init__)

	def makeSettings(self, settingsSizer) -> None:
		seite = guiHelper.BoxSizerHelper(self, sizer=settingsSizer)
		einst = config.conf["nvZoom"]
		helfer, box = self._gruppe(seite, _("Zoomschritte, Ausrichtung und Scrollen"))
		self.zoomSchritteAuswahl = helfer.addLabeledControl(_("&Zoomschritte der Tasten:"), wx.Choice, choices=[_(n) for n in logik.ZOOM_SCHRITTE_NAMEN])
		self.zoomSchritteAuswahl.SetSelection(logik.zoomSchritteBegrenze(einst["zoomSchritte"]))
		# Eigene Stufen: Liste zum Ankreuzen, nur sichtbar, wenn "meine Stufen" gewählt ist
		eigene = guiHelper.LabeledControlHelper(
			box, _("Meine Zoom&stufen (mit der Leertaste ankreuzen):"), nvdaControls.CustomCheckListBox,
			choices=[_("{zoom}-fach").format(zoom=f"{z:g}".replace(".", _dezimal())) for z in logik.ZOOM_ANGEBOT],
		)
		helfer.addItem(eigene.sizer)
		self._zoomEigeneZeile = eigene.sizer
		self.zoomEigeneListe = eigene.control
		self.zoomEigeneListe.SetMinSize(self.FromDIP(wx.Size(200, 150)))
		gewaehlt = logik.zoomEigeneStufen(einst["zoomEigene"])
		self.zoomEigeneListe.CheckedItems = [i for i, z in enumerate(logik.ZOOM_ANGEBOT) if z in gewaehlt]
		self.zoomEigeneListe.SetSelection(0)
		self.zoomSchritteAuswahl.Bind(wx.EVT_CHOICE, self._aktualisiereZoomEigene)
		self.ausrichtungAuswahl = helfer.addLabeledControl(_("Au&srichtung bei Maus, Fokus und Schreibmarke:"), wx.Choice, choices=[_(n) for n in logik.AUSRICHTUNG_NAMEN])
		self.ausrichtungAuswahl.SetSelection(logik.ausrichtungBegrenze(einst["ausrichtung"]))
		self.ausrichtungRandFeld = helfer.addLabeledControl(
			_("Rand bei Ausrichtung innerhalb der Kante in % (5 bis 45):"), nvdaControls.SelectOnFocusSpinCtrl,
			min=logik.AUSRICHTUNG_RAND_MIN, max=logik.AUSRICHTUNG_RAND_MAX, initial=logik.ausrichtungRand(einst["ausrichtungRand"]),
		)
		self.scrollTempoFeld = helfer.addLabeledControl(
			_("Tempo des stetigen Scrollens (1 bis 5):"), nvdaControls.SelectOnFocusSpinCtrl,
			min=1, max=len(logik.SCROLL_TEMPO_PX), initial=logik.scrollTempoStufe(einst["scrollTempo"]),
		)
		self.gleitenAuswahl = helfer.addLabeledControl(
			_("Sanftes &Gleiten:"), wx.Choice, choices=[_(n) for n, _w in logik.GLEITEN_STUFEN]
		)
		self.gleitenAuswahl.SetSelection(logik.gleitenIndex(int(einst["gleitenMs"])))

		helfer, box = self._gruppe(seite, _("Verfolgung und Maus"))
		self.lupeFolgtAuswahl = helfer.addLabeledControl(
			_("Lupe &folgt:"), wx.Choice, choices=[_(n) for n in logik.LUPE_FOLGT_NAMEN]
		)
		self.lupeFolgtAuswahl.SetSelection(logik.lupeFolgtBegrenze(einst["lupeFolgt"]))
		self.meldungenKasten = helfer.addItem(wx.CheckBox(box, label=_("Kurz zu &Meldungen und Tooltips springen")))
		self.meldungenKasten.SetValue(bool(einst["meldungenSpringen"]))
		self.schreibmarkeRuhigKasten = helfer.addItem(wx.CheckBox(box, label=_("Text beim Sc&hreiben ruhig halten (bewegt sich erst, wenn die Schreibmarke die mittlere Hälfte verlässt)")))
		self.schreibmarkeRuhigKasten.SetValue(bool(einst["schreibmarkeRuhig"]))
		self.mausKasten = helfer.addItem(
			wx.CheckBox(box, label=_("Maus beim Fokus mitführen (&Klicks treffen, was die Lupe zeigt)"))
		)
		self.mausKasten.SetValue(bool(einst["mausMitfuehren"]))
		# Zoom mit dem Mausrad: nur mit der DLL aus Etappe B (Maushaken in der Lupe)
		self.radZoomAuswahl = None
		if _etappeBVerfuegbar():
			self.radZoomAuswahl = helfer.addLabeledControl(
				_("&Zoom mit Mausrad:"), wx.Choice, choices=[_(n) for n in logik.RAD_ZOOM_NAMEN]
			)
			self.radZoomAuswahl.SetSelection(logik.radZoomIndex(einst["radZoom"]))

		# Zeiger-Lokator: nur noch die Bedingung (Art auf der Hauptseite; Farbe = Zeigerfarbe, Größe wächst mit dem Zeiger)
		self.zeigerLokatorBedingungAuswahl = None
		if _zeigerLokatorVerfuegbar():
			zlHelfer, zlBox = self._gruppe(seite, _("Zeiger-Lokator"))
			self.zeigerLokatorBedingungAuswahl = zlHelfer.addLabeledControl(
				_("Zeiger-Lokator &zeigen:"), wx.Choice, choices=[_(n) for n in logik.ZEIGERLOKATOR_BEDINGUNGEN]
			)
			self.zeigerLokatorBedingungAuswahl.SetSelection(logik.zeigerLokatorBedingungBegrenze(einst["zeigerLokatorBedingung"]))
			self.zeigerLokatorBedingungAuswahl.Enable(logik.zeigerLokatorBegrenze(einst["zeigerLokator"]) != 0)

		# Gruppe "Kontextansicht" (kontext.py): nur an/aus und Platz
		self._kontextFelder = kontext.baueEinstellungen(self._gruppe, seite, einst)
		self._kontextFelder.an.Bind(wx.EVT_CHECKBOX, self._aktualisiereAbhaengige)

		helfer, box = self._gruppe(seite, _("Bedienfenster"))
		self.bedienThemaAuswahl = helfer.addLabeledControl(
			_("Farben des &Bedienfensters:"), wx.Choice, choices=[_(n) for n in bedienmodell.THEMA_WAHL]
		)
		thema = str(einst["bedienThema"])
		self.bedienThemaAuswahl.SetSelection(bedienmodell.THEMA_WAHL.index(thema) if thema in bedienmodell.THEMA_WAHL else 0)
		# Glättung: nur für Fachleute (Kinder müssen das nicht wissen; Standard und Wahl der Lupe ist "Scharf"). Steht am Ende, damit die Nummern der Felder davor fest bleiben.
		helfer, box = self._gruppe(seite, _("Für Fachleute"))
		kantenscharf = _kantenscharfVerfuegbar()
		self.glaettungAuswahl = helfer.addLabeledControl(
			_("&Glättung:"), wx.Choice, choices=[_(n) for n in logik.glaettungNamen(kantenscharf)]
		)
		self.glaettungAuswahl.SetSelection(logik.glaettungWahlIndex(einst["glaettung"], kantenscharf))
		self._glaettungKantenscharf = kantenscharf
		self._aktualisiereAbhaengige()
		self._aktualisiereZoomEigene()
		hilfe.erklaereSeite(self, {
			"zoomEigeneListe": "zoomEigene", "glaettungAuswahl": "glaettung", "zoomSchritteAuswahl": "zoomSchritte", "ausrichtungAuswahl": "ausrichtung", "ausrichtungRandFeld": "ausrichtungRand",
			"scrollTempoFeld": "scrollTempo", "gleitenAuswahl": "gleiten", "lupeFolgtAuswahl": "lupeFolgt", "meldungenKasten": "meldungenSpringen",
			"schreibmarkeRuhigKasten": "schreibmarkeRuhig", "mausKasten": "mausMitfuehren", "radZoomAuswahl": "radZoom", "zeigerLokatorBedingungAuswahl": "zeigerLokatorBedingung",
			"bedienThemaAuswahl": "bedienThema",
		})
		kontext.erklaereEinstellungen(self._kontextFelder)

	def _aktualisiereZoomEigene(self, evt=None) -> None:
		"""Die Ankreuzliste nur zeigen, wenn "meine Stufen" gewählt ist."""
		self._zoomEigeneZeile.ShowItems(self.zoomSchritteAuswahl.GetSelection() == logik.ZOOM_EIGEN)
		if evt is not None:
			evt.Skip()
			self._sendLayoutUpdatedEvent()

	def _aktualisiereAbhaengige(self, evt=None) -> None:
		"""Platz des Kontextkastens nur bedienbar, wenn die Kontextansicht an ist."""
		if evt is not None:
			evt.Skip()
		self._kontextFelder.platz.Enable(self._kontextFelder.an.GetValue())

	def _speichere(self, einst) -> None:
		einst["zoomSchritte"] = logik.zoomSchritteBegrenze(self.zoomSchritteAuswahl.GetSelection())
		einst["zoomEigene"] = logik.zoomEigeneText(logik.ZOOM_ANGEBOT[i] for i in self.zoomEigeneListe.CheckedItems)
		einst["ausrichtung"] = logik.ausrichtungBegrenze(self.ausrichtungAuswahl.GetSelection())
		einst["ausrichtungRand"] = logik.ausrichtungRand(self.ausrichtungRandFeld.GetValue())
		einst["scrollTempo"] = logik.scrollTempoStufe(self.scrollTempoFeld.GetValue())
		einst["gleitenMs"] = logik.GLEITEN_STUFEN[self.gleitenAuswahl.GetSelection()][1]
		einst["lupeFolgt"] = logik.lupeFolgtBegrenze(self.lupeFolgtAuswahl.GetSelection())
		einst["meldungenSpringen"] = self.meldungenKasten.GetValue()
		einst["schreibmarkeRuhig"] = self.schreibmarkeRuhigKasten.GetValue()
		einst["mausMitfuehren"] = self.mausKasten.GetValue()
		if self.radZoomAuswahl is not None:
			einst["radZoom"] = logik.radZoomIndex(self.radZoomAuswahl.GetSelection())
		einst["bedienThema"] = bedienmodell.THEMA_WAHL[self.bedienThemaAuswahl.GetSelection()]
		einst["glaettung"] = logik.glaettungAusWahl(self.glaettungAuswahl.GetSelection(), getattr(self, "_glaettungKantenscharf", True))
		if self.zeigerLokatorBedingungAuswahl is not None:
			einst["zeigerLokatorBedingung"] = logik.zeigerLokatorBedingungBegrenze(self.zeigerLokatorBedingungAuswahl.GetSelection())
		kontext.speichereEinstellungen(self._kontextFelder, einst)


_EINSTELLUNGSSEITEN = (NVZoomEinstellungen, NVZoomLesenEinstellungen, NVZoomErweitertEinstellungen)


class _EigeneVerfolgung:
	"""Reserve, falls NVDAs interner FocusManager fehlt: Schreibmarke, sonst Mitte des Objekts mit dem Fokus. Dieselben zwei Aufrufe wie dort."""

	def __init__(self, schreibmarke):
		self._schreibmarke = schreibmarke
		self._letzter = wx.Point(0, 0)

	def getCurrentFocusCoordinates(self) -> wx.Point:
		try:
			r = self._schreibmarke()
			if r is not None:
				self._letzter = wx.Point((r[0] + r[2]) // 2, (r[1] + r[3]) // 2)
			else:
				ort = api.getFocusObject().location
				if ort:
					self._letzter = wx.Point(ort[0] + ort[2] // 2, ort[1] + ort[3] // 2)
		except Exception:
			log.debugWarning("NVZoom: Fokus-Ort nicht bestimmbar", exc_info=True)
		return self._letzter

	def getLastFocusType(self):
		return None


class GlobalPlugin(kihilfe.KiMixin, kamera.KameraMixin, komfort.KomfortMixin, programme.ProgrammeMixin, lesewerkzeuge.LesewerkzeugeMixin, einfrieren.EinfrierenMixin, kontext.KontextMixin, globalPluginHandler.GlobalPlugin):
	scriptCategory = _CATEGORY
	_vorwaermenGeplant = False  # Grafiktreiber einmal je NVDA-Sitzung 60 s nach dem Plugin-Start vorwärmen (vorwaermen.py)

	def __init__(self) -> None:
		super().__init__()
		global _plugin
		_plugin = self
		umbenennung.datenOrdner()  # alten Datenordner %LOCALAPPDATA%\FreieLupe einmalig nach NVZoom verschieben
		umbenennung.markiereAltesAddon()  # ein noch installiertes altes Add-on freieLupe beim nächsten Start entfernen lassen
		try:
			self._teilungNachAbsturzAufraeumen()  # T1: Teilung war nicht beendet -> Taskleiste und App-Fenster zurück
		except Exception:
			log.debugWarning("NVZoom: Aufräumen nach Absturz", exc_info=True)
		self._uebernehmeSchlank()  # neue Werte (Markierungsfarbe ...) einmal aus den alten ableiten
		self._hebeGlaettung()  # ältere Glättung (Pixel, Weich) einmal auf Scharf heben
		self._hebeZweifarbig()  # gespeicherten Filter "zweifarbig" einmal auf "normal" setzen
		NVZoomLesenEinstellungen.title = _("NVZoom: Lesen")  # Seitentitel erst jetzt übersetzen (die Sprache ist geladen)
		NVZoomErweitertEinstellungen.title = _("NVZoom: Erweitert")
		for seite in _EINSTELLUNGSSEITEN:
			gui.settingsDialogs.NVDASettingsDialog.categoryClasses.append(seite)
		# Einstellungen pro Programm: Unser Abschnitt liegt in config.conf, NVDA-Konfigurationsprofile (z. B. eines,
		# das beim Wechsel in Word startet) überschreiben ihn also schon. Beim Profilwechsel alles neu anwenden.
		config.post_configProfileSwitch.register(self._beiProfilwechsel)
		try:  # Befund D: bei jedem Tastendruck den eigenen Mauszeiger ausblenden, bis die Maus sich bewegt
			import inputCore

			inputCore.decide_executeGesture.register(self._beiGeste)
		except Exception:
			log.debugWarning("NVZoom: Tastendrücke nicht beobachtbar (Zeiger beim Tippen bleibt sichtbar)", exc_info=True)
		self._dll = _ladeDll()
		global _notStoppDll
		_notStoppDll = self._dll
		if logik.rahmenDickeWahl(self._einstellungen["rahmenDicke"]):
			hervorhebung.anwenden(logik.rahmenDickeWahl(self._einstellungen["rahmenDicke"]))  # NVDAs Hervorhebung in der gewählten Dicke
		if self._dll is not None:
			self._vorwaermenPlanen()  # 60 s nach dem NVDA-Start, unabhängig davon, ob die Lupe läuft (geht auch auf gesperrtem Bildschirm)
		self._timer: wx.Timer | None = None
		self._dunkleSeite = dunkleseite.DunkleSeite()
		self._focusManager = None
		self._letzteKoordinaten: tuple[int, int] | None = None
		self._letztesVerfolgtesObjekt = None  # Fokus-Objekt der letzten Nachführung (Ecke desselben großen Objekts = Schreibmarke weggeblättert)
		self._verfolgungsProtokoll: list = []  # die letzten Entscheidungen der Fokus-Verfolgung (Fehlersuche, Testhelfer "qualitaet"); höchstens 40 Einträge
		self._letzterLog = 0.0
		self._letzteLesezeitpunkt = 0.0
		self._letzteLesezeile: tuple[str, int, int] | None = None
		self._letzterRahmen: tuple[int, int, int, int] | None = None
		self._ruheSeit: float | None = None
		self._letzterRahmenZeitpunkt = 0.0
		self._letzteSchreibmarke: tuple[int, int, int, int] | None = None
		self._letzteSchreibmarkenZeit = 0.0
		self._letzteAusnahmen: tuple | None = None
		self._letzteAusnahmenZeitpunkt = 0.0
		self._fotoGesendet: tuple = ()  # zuletzt an die Maschine geschickte Foto-Rechtecke (l, t, r, b)
		self._fotoZeitpunkt = 0.0
		self._fotoDauer = 0.0  # Dauer des letzten Suchlaufs (s)
		self._fotoZaehler = 0  # Anzahl der Sendungen (Testhelfer)
		self._fotoFehlerGemeldet = False
		self._jetztNicht: list[str] = []  # Reiter "Programme": "jetzt nicht vergrößern" - nur im Arbeitsspeicher, bis NVDA neu startet
		# Bildschirmteilung: Fensterlagen nur im Arbeitsspeicher (keine Datei)
		self._teilungLagen: dict = {}  # hwnd -> {"vorher": WINDOWPLACEMENT, "gesetzt": Fensterrechteck wie von uns gesetzt, "dialog": bool}
		self._teilungVordergrund = None  # Wurzelfenster, das zuletzt behandelt wurde
		self._teilungMerk = False  # Merkzeichen aus event_gainFocus: bald nachsehen
		self._teilungLetzter = 0.0
		self._teilungRest = None  # Rest-Rechteck, nach dem die Fenster zuletzt geordnet wurden
		self._teilungRestGesehen = None  # zuletzt gelesenes, noch nicht bestätigtes Rest-Rechteck
		self._teilungAngewandt = None  # (Seite, Anteil), das an die Maschine ging
		# Vom Nutzer verschobene Fenster (Windows-Ereignis MOVESIZESTART/END kommt nur bei Ziehen/Größe ändern mit Maus oder Tastatur). Rechtecke
		# vergleichen geht nicht: ändert sich die Teilung, rückt Windows die Fenster wegen der neuen Arbeitsfläche selbst (am PC gesehen, 26.10.).
		self._teilungNutzerBewegt: set = set()
		self._teilungHaken = None
		self._teilungHakenFn = None
		self._teilungAngesagt: set = set()  # Fenster, bei denen "lässt sich nicht anpassen" schon gesagt wurde
		self._teilungNichtAnpassbar: set = set()  # Fenster, bei denen SetWindowPos scheiterte (z. B. Admin)
		self._teilungZaehler: int | None = None  # gezogenZaehler der Maschine
		self._teilungGriffZeit = 0.0
		self._teilungLetztesFenster = None  # (hwnd, Ziel, Ergebnis) des zuletzt gesetzten Fensters (Testhelfer)
		self._schichtAktiv = False
		self._schichtKurzHilfe = False  # H wurde einmal gedrückt: das nächste H sagt alle Tasten
		self._schichtTimer: wx.CallLater | None = None
		self._hinweisFenster = hinweis.HinweisFenster()  # Ersatz für den Hinweis im Lupenbild, wenn die Lupe aus ist
		self._hinweisArt = ""  # "" nicht gezeigt, "lupe" von der Maschine gezeichnet, "fenster" eigenes Fenster
		self._mitleser = mitlesen.Mitleser(self)  # Mitlesen mit Wort-Hervorhebung (Schicht D / Umschalt+D)
		self._suchtreffer = suchtreffer.Suchtreffer(self)
		try:
			self._suchtreffer.anmelden()  # NVDAs Suche: Treffer in die Mitte der Lupe
		except Exception:
			log.error("NVZoom: Suche von NVDA nicht verbunden", exc_info=True)
		self._uebersichtAn = False  # Etappe B: nicht gespeichert, beim Start der Lupe immer aus
		self._eingefroren = False
		self._radZoomGesehen: float | None = None  # Zoom beim letzten Takt (Mausrad-Zoom erkennen)
		self._radZoomSeit = 0.0
		self._tnGenerator = None  # Schrift neu zeichnen: laufendes Sammeln (siehe _aktualisiereTextNeu)
		self._tnWissenGesetzt = False  # der Maschine gemeldet: Läufe auch ohne Neuzeichnen sammeln (Filter zweifarbig)
		self._tnZeilenMax = logik.TEXT_NEU_ZEILEN_MAX
		self._tnDauer = 0.0
		self._tnFokusBeiStart = None
		self._tnStandBeiStart = 0
		self._textNeuZuruecksetzen()
		# Bedienfenster (wie ZoomTexts Werkzeugleiste): erst beim ersten Öffnen gebaut. Das zuletzt benutzte fremde Programm
		# merken wir uns, damit "Vorlesen" und "App ausnehmen" nicht das Bedienfenster selbst treffen.
		self._fenster = None
		self._fremdFenster: int | None = None
		self._fremdApp = ""
		self._fremdAppModul = ""  # Name des appModules (wie der App-Auslöser der NVDA-Profile), für programme.py
		self._menueEintrag = None  # das Untermenü "NVZoom" im NVDA-Menü Werkzeuge (siehe _menueAnlegen)
		self._menueIds: list[int] = []
		fehlend = [a for a in logik.AKTIONEN if not hasattr(self, "script_" + a)]
		if fehlend:
			log.error(f"NVZoom: Skripte für die Lupen-Schicht fehlen: {fehlend}")
		self._mausMitfuehrenEinmalAn()
		self._komfortInit()
		self._leseInit()  # Lesewerkzeuge: Textansicht, Zonen (Menü Werkzeuge), Hintergrundleser
		self._einfrierInit()  # Einfrieransichten: Liste laden, Menü Werkzeuge (einfrieren.py)
		self._kontextInit()  # Kontextansicht (kontext.py)
		self._autostartPlanen()  # Lupe mit NVDA starten (Einstellung "Lupe beim Start")
		self._programmeInit()  # Startassistent beim ersten Start (programme.py)
		self._kiInit()  # Assistent der KI-Hilfe nach dem Neustart fortsetzen (kihilfe.py)
		self._menueAnlegen()  # erst jetzt: alle Module haben ihre Aktionen

	@property
	def _einstellungen(self):
		return config.conf["nvZoom"]

	def _uebernehmeSchlank(self) -> None:
		"""Einmal nach dem Update auf die schlanken Einstellungen: Markierungsfarbe und -stärke, "Lupe folgt" und "zu Meldungen springen" aus den alten Werten
		ableiten und die Werte der weggefallenen Felder auf ihre festen Vorgaben setzen (logik.uebernahmeWerte). Merker: markierungUebernommen.
		Nur in der Grundkonfiguration, nie in einem Profil; neue Nutzer ohne alte Werte bekommen die Standardwerte."""
		try:
			if bool(config.conf["nvZoom"]["markierungUebernommen"]):
				return
			for schluessel, wert in logik.uebernahmeWerte(config.conf["nvZoom"]).items():  # gelesen mit den Vorgaben der confspec
				programme.schreibeBasis(config.conf, schluessel, wert)
			if not sicher.istSicher():
				config.conf.save()
		except Exception:
			log.error("NVZoom: Übernahme der alten Einstellungen fehlgeschlagen", exc_info=True)

	def _hebeGlaettung(self) -> None:
		"""Glättung ist keine Kinderentscheidung: gespeicherte ältere Werte (0/1/2), auch in Profilen, einmal auf 3 (Scharf) heben. Merker: glaettungAngehoben.
		Danach bleibt eine bewusste Wahl auf der Seite "Erweitert" erhalten."""
		try:
			if bool(config.conf["nvZoom"]["glaettungAngehoben"]):
				return
			for profil in list(getattr(config.conf, "profiles", [])):
				try:
					abschnitt = profil["nvZoom"] if "nvZoom" in profil else None
					if abschnitt is not None and "glaettung" in abschnitt:
						abschnitt["glaettung"] = logik.glaettungAngehoben(abschnitt["glaettung"])
				except Exception:
					log.debugWarning("NVZoom: Glättung eines Profils nicht angehoben", exc_info=True)
			programme.schreibeBasis(config.conf, "glaettungAngehoben", True)
			if not sicher.istSicher():
				config.conf.save()
		except Exception:
			log.error("NVZoom: Glättung nicht auf Scharf gehoben", exc_info=True)

	def _hebeZweifarbig(self) -> None:
		"""zweifarbig (Beta) ruht: ein gespeicherter Filter 3 (auch "Filter vor smart"), in der Grundkonfiguration und in Profilen, wird einmal auf 0 "normal" gesetzt
		(die Schüler nutzen den Windows-Kontrastmodus; ein zweites Umdrehen wäre falsch). Merker: zweifarbigAngehoben."""
		try:
			if bool(config.conf["nvZoom"]["zweifarbigAngehoben"]):
				return
			for profil in list(getattr(config.conf, "profiles", [])):
				try:
					abschnitt = profil["nvZoom"] if "nvZoom" in profil else None
					if abschnitt is None:
						continue
					for schluessel in ("filter", "filterVorher"):
						if schluessel in abschnitt and int(abschnitt[schluessel]) == logik.FILTER_ZWEIFARBIG:
							abschnitt[schluessel] = 0
				except Exception:
					log.debugWarning("NVZoom: Filter eines Profils nicht umgesetzt", exc_info=True)
			programme.schreibeBasis(config.conf, "zweifarbigAngehoben", True)
			if not sicher.istSicher():
				config.conf.save()
		except Exception:
			log.error("NVZoom: Filter zweifarbig nicht auf normal gesetzt", exc_info=True)

	# --- NVDA-Menü Werkzeuge > NVZoom (ein Untermenü statt vier Einzeleinträge) ---

	def _menueEintraege(self) -> list[tuple[str, str, object]]:
		"""(Beschriftung mit &-Kürzel, Kurzinfo, Aktion) der Menüeinträge. Im Secure Mode nur die, die nichts öffnen oder schreiben."""
		def handbuch() -> None:
			from . import bedienfenster

			bedienfenster.handbuchOeffnen()

		eintraege = [
			(_("&Bedienfenster"), _("Bedienfenster der Lupe zeigen"), lambda: self.script_bedienfenster(None)),
			(_("&Verwalten …"), _("Zonen und Einfrieransichten verwalten"), self._verwaltenOeffnen),
		]
		if not sicher.istSicher():  # Anmeldebildschirm: weder Einstellungsdialog noch Browser (Verwalten zeigt dort nur Zonen und Einfrieransichten)
			eintraege.insert(1, (_("&Einstellungen …"), _("Einstellungsseite von NVZoom öffnen"), self._einstellungenOeffnen))
			eintraege.append((_("&Handbuch"), _("Handbuch von NVZoom im Browser öffnen"), handbuch))
			eintraege.append((_("Bild&protokoll aufzeichnen (15 Sekunden)"), _("Messwerte der laufenden Lupe auf den Desktop schreiben, wenn das Bild flimmert oder unscharf wird"), lambda: self.script_bildprotokoll(None)))
			eintraege.append((melden.t("menue", name="NVZoom"), melden.t("befehl", name="NVZoom"), lambda: melden.oeffnen("nvZoom", "NVZoom")))
		return eintraege

	@script(description=melden.t("befehl", name="NVZoom"))
	def script_problemMelden(self, gesture) -> None:
		melden.oeffnen("nvZoom", "NVZoom")

	def _menueAnlegen(self) -> None:
		self._menueEintrag = None
		self._menueIds = []
		try:
			symbol = gui.mainFrame.sysTrayIcon
			untermenue = wx.Menu()
			for titel, info, aktion in self._menueEintraege():
				eintrag = untermenue.Append(wx.ID_ANY, titel, info)
				symbol.Bind(wx.EVT_MENU, lambda e, a=aktion: a(), eintrag)
				self._menueIds.append(eintrag.GetId())
			self._menueEintrag = symbol.toolsMenu.AppendSubMenu(untermenue, _("&NVZoom"), _("Bedienfenster, Einstellungen, Verwalten und Handbuch von NVZoom"))
		except Exception:
			log.error("NVZoom: Untermenü nicht angelegt", exc_info=True)

	def _menueEntfernen(self) -> None:
		"""Nimmt das Untermenü samt Handlern wieder aus dem NVDA-Menü (sonst bliebe es nach dem Neuladen des Add-ons doppelt stehen)."""
		eintrag, self._menueEintrag = self._menueEintrag, None
		ids, self._menueIds = self._menueIds, []
		try:
			symbol = gui.mainFrame.sysTrayIcon
			for i in ids:
				try:
					symbol.Unbind(wx.EVT_MENU, id=i)
				except Exception:
					pass
			if eintrag is not None:
				symbol.toolsMenu.DestroyItem(eintrag)  # zerstört auch das Untermenü
		except Exception:
			log.error("NVZoom: Untermenü nicht entfernt", exc_info=True)

	def _laeuft(self) -> bool:
		return self._dll is not None and bool(self._dll.lm_aktiv())

	def _etappeAVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "etappeAVerfuegbar", False))

	def _filterStufe(self) -> int:
		return _filterStufe()

	def _etappeBVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "etappeBVerfuegbar", False))

	def _lesezeileVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "lesezeileVerfuegbar", False))

	def _meldeFehlendeDll(self) -> None:
		ui.message(_("Die Lupenmaschine konnte nicht geladen werden. Siehe NVDA-Protokoll."))

	# --- Starten und Stoppen ---

	def _vorwaermenPlanen(self) -> None:
		"""Punkt B (Dirigent Runde 8): Rückfall zum Vorwärmen beim Installieren (installTasks). 60 s nach dem Start des Plugins (einmal je NVDA-Sitzung)
		legt eine DLL-Kopie die Shader unsichtbar an, bis der Grafiktreiber sie fertig im Zwischenspeicher hat - dann ist der NÄCHSTE Start sofort scharf
		(sonst blockiert ihn der Intel-Treiber ~20 s). Ist alles warm, kostet das eine Messung von ~0,1-0,3 s. Nie im Secure Mode."""
		if self._vorwaermenGeplant or sicher.istSicher() or not os.path.isdir(_SHADER_PAKET):
			return
		self._vorwaermenGeplant = True

		def arbeit() -> None:
			from . import vorwaermen

			e = vorwaermen.vorwaermenMitFrist(_DLL_PFAD, _SHADER_PAKET, frist=600.0)
			log.info("NVZoom: Grafiktreiber vorgewärmt: " + vorwaermen.bericht(e))

		def starten() -> None:
			import threading

			threading.Thread(target=arbeit, name="NVZoom-Vorwaermen-Bericht", daemon=True).start()

		try:
			wx.CallLater(60000, starten)
		except Exception:
			log.debugWarning("NVZoom: Vorwärmen nicht geplant", exc_info=True)

	def _starte(self, leise: bool = False) -> None:
		try:
			import _magnifier

			if _magnifier.isActive():
				_magnifier.stop()
				ui.message(_("Die eingebaute NVDA-Lupe wurde ausgeschaltet."))
		except Exception:
			log.error("NVZoom: eingebaute Lupe konnte nicht geprüft oder gestoppt werden", exc_info=True)
		einst = self._einstellungen
		if float(einst["zoom"]) < 1.01:
			# 1-fach beim Start sieht aus wie "Lupe geht nicht" (Rückmeldung 27.10.) - mit dem gemerkten Zoom starten
			einst["zoom"] = max(2.0, float(einst["zoomVorher"]))
		self._nurGesendet = None
		self._setzeNurBildschirm()  # vor dem Start: das Lupenfenster entsteht gleich auf dem gewählten Bildschirm
		self._umwegVorbereiten()  # vor lm_start: die Vollbild-Vergrößerung von Windows gehört dem ersten Faden, der sie anmeldet
		ergebnis = self._dll.lm_start(float(einst["zoom"]))
		if ergebnis != 0:
			log.warning(f"NVZoom: lm_start meldet 0x{ergebnis & 0xFFFFFFFF:08X}")
			if leise:  # Start mit NVDA: keine Störung der Ansage, nur ins Protokoll
				log.warning(f"NVZoom: Start mit NVDA fehlgeschlagen, Fehler 0x{ergebnis & 0xFFFFFFFF:08X}")
			else:
				ui.message(_("NVZoom konnte nicht starten. Fehler {code}").format(code=f"0x{ergebnis & 0xFFFFFFFF:08X}"))
			return
		self._uebersichtAn = False
		self._eingefroren = False
		self._radZoomGesehen = None
		self._wendeEinstellungenAn(zoomSetzen=False)
		self._setzeUebersichtUndEinfrieren()
		if getattr(self._dll, "bildschirmAnzahlVerfuegbar", False):
			try:
				log.info(f"NVZoom: {self._dll.lm_holeBildschirmAnzahl()} Bildschirm(e)")
			except Exception:
				log.debugWarning("NVZoom: Bildschirmanzahl nicht lesbar", exc_info=True)
		self._starteTimer()
		self._merkeLaeuft(True)
		ui.message(_("NVZoom an, {zoom}-fach").format(zoom=_zahl(float(einst["zoom"]))))
		self._uiAccessWarnen()
		# Auch beim stillen Start mit NVDA (Rückmeldung 28.10.: Sehbehinderte bedienen NVDA über NVZoom und brauchen das Bedienfenster gleich),
		# dann etwas später, damit NVDA fertig angesagt hat
		if leise:
			wx.CallLater(2000, self._bedienfensterBeimStart)
		else:
			wx.CallAfter(self._bedienfensterBeimStart)

	_uiAccessGewarnt = False  # je NVDA-Sitzung (Klassenwert: überlebt das Neuladen der Plugins nicht, soll es auch nicht)

	def _uiAccessWarnen(self) -> None:
		"""NVDA ohne UIAccess (nicht installiert): die Lupe kann nicht über Startmenü, Taskleisten-Vorschau und QuickInfos liegen - einmal sagen, was hilft.
		Rückmeldung vom 18.12.2026, Ursache und Messung in uiaccess.py."""
		try:
			from . import uiaccess

			ua = uiaccess.hatUIAccess()
			tun = uiaccess.wasTun(ua, type(self)._uiAccessGewarnt, sicher.istSicher(), self._nvdaInstallierbar(),
				programme.leseBasis(config.conf, "installFrageAus", False))
			if tun == "nichts":
				return
			type(self)._uiAccessGewarnt = True
			log.warning("NVZoom: NVDA läuft ohne UIAccess (nicht installiert) - Startmenü, Taskleisten-Vorschau und QuickInfos erscheinen unvergrößert über der Lupe")
			if tun == "fragen":
				# 0.2.34: gleich anbieten, NVDA zu installieren (nach der Ansage "NVZoom an")
				wx.CallLater(1500, self._installationAnbieten, 0)
				return
			# Nach der Ansage "NVZoom an" (sonst schneidet sie die Warnung ab)
			wx.CallLater(1500, ui.message, _(
				"Achtung: NVDA ist nicht installiert. Startmenü, Suche und Infocenter vergrößert dann die einfachere Windows-Vergrößerung, QuickInfos erscheinen nicht vergrößert. "
				"Mit installiertem NVDA vergrößert NVZoom alles."))
		except Exception:
			log.debugWarning("NVZoom: UIAccess nicht geprüft", exc_info=True)

	# --- Startmenü-Umweg (0.2.34): NVDA ohne Installation (nicht jeder darf installieren), siehe startumweg.py ---

	_umweg = None  # startumweg.Umweg, sobald gebraucht
	_umwegErlaubt = None  # None = noch nicht geprüft
	_umwegFehler = ""  # zuletzt gemeldeter Fehler (nicht bei jedem Takt neu)
	_umwegFokusZeit = 0.0
	_umwegFokus = None

	def _umwegVorbereiten(self) -> None:
		"""VOR lm_start rufen (0.2.35): Windows gibt die Vollbild-Vergrößerung nur dem Faden, der MagInitialize im Prozess zuerst gerufen hat. Bis 0.2.34
		war das immer der Zeichenfaden der Maschine (Zeiger ausblenden) - der Umweg bekam Fehler 21 und sprang nie an."""
		try:
			if self._umwegErlaubt is None:
				from . import uiaccess

				schalter = os.environ.get("FREIELUPE_UMWEG", "")
				self._umwegErlaubt = schalter == "1" or (schalter != "0" and uiaccess.hatUIAccess() is False and not sicher.istSicher())
				if self._umwegErlaubt:
					log.info("NVZoom: Startmenü-Umweg bereit (NVDA ohne UIAccess: Shell-Oberflächen vergrößert Windows)")
			if self._umwegErlaubt and self._umweg is None:
				self._umweg = startumweg.Umweg(_prozessNameVonPid)
				if not self._umweg.vorbereiten():
					log.warning(f"NVZoom: Startmenü-Umweg geht nicht: {self._umweg.fehler}")
		except Exception:
			log.warning("NVZoom: Startmenü-Umweg nicht vorbereitet", exc_info=True)

	def _startUmwegTakt(self) -> None:
		"""Je Takt: ist eine Shell-Oberfläche offen, vergrößert Windows statt NVZoom (nur ohne UIAccess; FREIELUPE_UMWEG=1 erzwingt, =0 schaltet ab)."""
		try:
			if not self._umwegErlaubt or self._dll is None or self._umweg is None:
				return
			einst = self._einstellungen
			ausschnitt = None
			if getattr(self._dll, "textNeuVerfuegbar", False):
				l, o, r, u = ctypes.c_int(), ctypes.c_int(), ctypes.c_int(), ctypes.c_int()
				if self._dll.lm_holeAusschnitt(ctypes.byref(l), ctypes.byref(o), ctypes.byref(r), ctypes.byref(u)):
					ausschnitt = (l.value, o.value, r.value, u.value)
			jetzt = time.monotonic()
			if jetzt - self._umwegFokusZeit >= startumweg.FOKUS_ABSTAND_S:  # Fokus-Lage kostet Aufrufe in die App: höchstens alle 100 ms
				self._umwegFokusZeit = jetzt
				try:
					ort = api.getFocusObject().location
					self._umwegFokus = (ort.left, ort.top, ort.left + max(1, ort.width), ort.top + max(1, ort.height)) if ort and ort.width >= 0 else None
				except Exception:
					self._umwegFokus = None
			if self._umweg.takt(float(einst["zoom"]), int(einst["filter"]), ausschnitt, self._umwegFokus):
				log.info(f"NVZoom: Startmenü-Umweg {'an' if self._umweg.aktiv else 'aus'}{(' - ' + self._umweg.fehler) if self._umweg.fehler else ''}")
				self._aktualisiereAusnahmen(erzwingen=True)
			elif self._umweg.fehler and self._umweg.fehler != self._umwegFehler:  # 0.2.35: nicht mehr still scheitern
				self._umwegFehler = self._umweg.fehler
				log.warning(f"NVZoom: Startmenü-Umweg geht nicht: {self._umwegFehler}")
		except Exception:
			log.debugWarning("NVZoom: Startmenü-Umweg", exc_info=True)

	def _umwegEnde(self) -> None:
		if self._umweg is not None and self._umweg.aktiv:
			self._umweg.ende()
			log.info("NVZoom: Startmenü-Umweg aus (Lupe aus)")

	@staticmethod
	def _nvdaInstallierbar() -> bool:
		"""Kann sich diese NVDA-Kopie selbst installieren (wie NVDA-Menü, Extras, NVDA installieren)? Ja bei mobiler Fassung und vorübergehender
		Kopie; nein beim installierten NVDA (auch wenn es über nvda_noUIAccess.exe läuft), bei der Store-Fassung und auf dem Anmeldebildschirm."""
		try:
			import globalVars

			if config.isInstalledCopy() or getattr(config, "isAppX", False) or getattr(globalVars.appArgs, "secure", False):
				return False
			return callable(getattr(gui.mainFrame, "onInstallCommand", None))
		except Exception:
			log.debugWarning("NVZoom: Installierbarkeit nicht feststellbar", exc_info=True)
			return False

	def _installationAnbieten(self, versuch: int) -> None:
		"""0.2.34: Dialog "NVDA ist nicht installiert" mit Knopf "Jetzt installieren" (öffnet NVDAs eigenes Installationsfenster, das Kästchen
		"portable Konfiguration kopieren" vorab angekreuzt, damit NVZoom und NVTable mitkommen) und Kästchen "Nicht mehr fragen"."""
		try:
			if self._andererDialogOffen() or getattr(self, "_assistentDlg", None) is not None:
				# Startassistent, Willkommensdialog o. Ä. zuerst fertig werden lassen (höchstens ~2 Minuten warten)
				if versuch < 40:
					wx.CallLater(3000, self._installationAnbieten, versuch + 1)
				return
			text = _(
				"NVDA läuft gerade ohne Installation. Dann vergrößert NVZoom Startmenü, Suche und Infocenter nur mit der einfacheren Windows-Vergrößerung, QuickInfos gar nicht.\n\n"
				"Soll NVDA jetzt installiert werden? Es öffnet sich das Installationsfenster von NVDA. Lassen Sie dort das Kästchen zum Kopieren "
				"der Konfiguration angekreuzt, damit NVZoom und NVTable mitkommen. Windows fragt danach nach Administratorrechten.")
			from .installhinweis import InstallHinweis

			def antwort(installieren: bool, nieMehr: bool) -> None:
				if nieMehr:
					programme.schreibeBasis(config.conf, "installFrageAus", True)
				if installieren:
					self._nvdaInstallieren()

			# 23.12.2026: sperrt nichts mehr (bis 0.2.36 ShowModal: das Bedienfenster lag darüber und war tot)
			dlg = InstallHinweis(gui.mainFrame, text, _("NVZoom: NVDA ist nicht installiert"), antwort)
			dlg.Show()
			dlg.Raise()
		except Exception:
			log.debugWarning("NVZoom: Installation nicht angeboten", exc_info=True)

	@staticmethod
	def _nvdaInstallieren() -> None:
		"""NVDAs eigenes Installationsfenster öffnen; das Kästchen "portable Konfiguration kopieren" steht dann angekreuzt
		(NVDA setzt es aus globalVars.appArgs.copyPortableConfig, wenn die Konfiguration kopierbar ist - bei der vorübergehenden Kopie nicht nötig)."""
		try:
			import globalVars

			globalVars.appArgs.copyPortableConfig = True
		except Exception:
			log.debugWarning("NVZoom: copyPortableConfig nicht gesetzt", exc_info=True)
		wx.CallAfter(gui.mainFrame.onInstallCommand, None)

	def _bedienfensterBeimStart(self) -> None:
		"""Die Lupe wurde eingeschaltet (vom Nutzer oder beim Start mit NVDA): Bedienfenster zeigen (nur zeigen, nie umschalten).
		Nicht im Secure Mode, nicht bei laufendem Startassistenten oder anderem offenen Dialog, nicht wenn es schon offen ist."""
		try:
			if sicher.istSicher() or not self._laeuft():
				return
			try:
				if not self._einstellungen["bedienBeimStart"]:
					return
			except KeyError:
				return
			if getattr(self, "_assistentDlg", None) is not None or self._andererDialogOffen():
				return
			if self._fenster is not None and self._fenster.IsShown():
				return
			if self._fenster is None:
				from . import bedienfenster

				self._fenster = bedienfenster.NVZoomFenster(self, self._einstellungenOeffnen)
			self._fenster.zeigen()
		except Exception:
			log.error("NVZoom: Bedienfenster beim Start der Lupe nicht geöffnet", exc_info=True)

	def _beiProfilwechsel(self, **kwargs) -> None:
		log.info(f"NVZoom: Profilwechsel, Zoom {self._einstellungen['zoom']}")
		try:
			self._wendeEinstellungenAn()
		except Exception:
			log.error("NVZoom: Einstellungen nach Profilwechsel nicht angewendet", exc_info=True)

	def _wendeEinstellungenAn(self, zoomSetzen: bool = True) -> None:
		"""Schickt alle gespeicherten Einstellungen an die laufende Lupe; ohne laufende Lupe passiert nichts."""
		self._wendeHervorhebungAn()  # auch ohne laufende Lupe
		if not self._laeuft():
			return
		einst = self._einstellungen
		if zoomSetzen:
			self._dll.lm_setzeZoom(float(einst["zoom"]))
		self._setzeFilter()
		self._dll.lm_setzeGlaettung(self._glaettungStufe())
		self._setzeSchriftEntfaerben()
		self._setzeAutoQualitaet()
		self._dll.lm_setzeZeigerGroesse(float(einst["zeigerGroesse"]))
		self._setzeZweifarbig()
		self._setzeMausMitfuehren()
		self._setzeLesezeilenAussehen()
		self._setzeLeiste()
		if self._lesezeileVerfuegbar() and not einst["lesezeile"]:
			self._dll.lm_setzeLesezeile(None, -1, 0)
			self._letzteLesezeile = None
		self._setzeFokusRahmenAussehen()
		self._setzeGleiten()
		self._setzeAnsicht()
		self._setzeNurBildschirm()
		self._setzeLokator()
		self._setzeZeigerLokator()
		self._setzeRadZoom()
		self._aktualisiereAusnahmen(erzwingen=True)
		self._letzterRahmen = None  # neu bestimmen und senden (bei "aus": Rahmen löschen)
		self._aktualisiereFokusRahmen()
		self._setzeFarbverbesserung()
		self._setzeZeigerFarbe()
		self._setzeSchreibmarkenAussehen()
		self._aktualisiereSchreibmarke(erzwingen=True)
		self._setzeTextNeu()
		self._wendeKomfortAn()
		self._wendeKontextAn()  # Kontextansicht (kontext.py): vor den Einfrieransichten, sie belegt deren vierten Kasten
		self._wendeEinfrierenAn()  # Einfrieransichten (einfrieren.py)

	def _kantenscharfVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "schriftEntfaerbenVerfuegbar", False))

	def _glaettungStufe(self) -> int:
		"""Gespeicherte Glättung, begrenzt auf das, was die DLL kann (neue Nutzer: kantenscharf, sonst bikubisch)."""
		return logik.glaettungBegrenze(self._einstellungen["glaettung"], self._kantenscharfVerfuegbar())

	def _setzeSchriftEntfaerben(self) -> None:
		if self._kantenscharfVerfuegbar():
			self._dll.lm_setzeSchriftEntfaerben(1 if self._einstellungen["schriftEntfaerben"] else 0)

	def _setzeAutoQualitaet(self) -> None:
		"""Qualitätsregelung der Maschine: immer an, unsichtbar (keine Einstellung, keine Ansage; gespeicherte Werte werden ignoriert)."""
		if self._dll is not None and getattr(self._dll, "qualitaetVerfuegbar", False):
			self._dll.lm_setzeAutoQualitaet(1)

	def _setzeFokusRahmenAussehen(self) -> None:
		if self._dll is None or not getattr(self._dll, "fokusRahmenVerfuegbar", False):
			return
		einst = self._einstellungen
		self._dll.lm_setzeFokusRahmenAussehen(
			logik.fokusFarbeWert(str(einst["markierungFarbe"])) & 0xFFFFFF,
			float(logik.rahmenDickeWirksam(einst)) * _dpiFaktor(self._dll),
		)
		if getattr(self._dll, "fokusRahmenArtVerfuegbar", False):
			self._dll.lm_setzeFokusRahmenArt(logik.fokusRahmenArtBegrenze(einst["fokusRahmenArt"]))

	def _setzeAnsicht(self) -> None:
		if self._dll is None or not getattr(self._dll, "ansichtVerfuegbar", False):
			return
		einst = self._einstellungen
		teilung = self._teilungArt()
		if teilung > 0:  # Bildschirmteilung: Seite und Anteil der Teilung statt der Ansicht (die alte Ansicht bleibt gespeichert)
			art, anteil = teilung, logik.teilungAnteil(einst["teilungAnteil"])
			jeApp = logik.anteilJeApp(list(einst["teilungAnteilJeApp"]), self._teilungAutoApp) if self._teilungAuto else None
			if jeApp is not None:  # automatische Teilung: die für diese App gemerkte Breite (Befund F, Plan Schritt 4)
				anteil = logik.teilungAnteil(jeApp)
		elif self._appSeite is not None:  # Apps-Seite: die Lupe füllt ihren Bereich wie einen eigenen Bildschirm
			art, anteil = 0, 0.5
		else:
			art = logik.ansichtArt(einst["ansicht"], self._etappeBVerfuegbar())
			anteil = logik.ansichtAnteil(einst["ansichtAnteil"], art)
		self._dll.lm_setzeAnsicht(art, float(anteil))
		if self._teilungVerfuegbar():
			self._dll.lm_setzeTeilung(1 if teilung > 0 else 0)
			neu = (teilung, logik.teilungAnteilProzent(einst["teilungAnteil"])) if teilung > 0 else None
			if neu != self._teilungAngewandt:
				self._teilungAngewandt = neu
				self._teilungVordergrund = None  # das Fenster im Vordergrund neu behandeln, sobald der Rest feststeht
				self._teilungRest = None
				self._teilungRestGesehen = None
				self._teilungZaehler = None
				if teilung == 0:
					# Erst wenn Windows die Fenster nach dem Abmelden der AppBar selbst umgeräumt hat, die alten Lagen zurückgeben
					# (sonst rückt Windows ein schon zurückgesetztes Fenster wieder an die Hälfte).
					wx.CallLater(_TEILUNG_ZURUECK_MS, self._teilungZurueckWennAus)

	def _setzeLokator(self) -> None:
		"""Lokator (Art, Farbe, Blinken) an die Maschine; ohne die Funktionen in der DLL passiert nichts."""
		if not _lokatorVerfuegbar() or not self._laeuft():
			return
		einst = self._einstellungen
		self._dll.lm_setzeLokator(*logik.lokatorWerte(einst["lokator"], einst["markierungFarbe"], False))  # Farbe = Markierungsfarbe, kein Blinken

	def _setzeZeigerLokator(self) -> None:
		"""Dauerhaften Zeiger-Lokator (Art, Farbe, Größe, Bedingung) an die Maschine; ohne die Funktion in der DLL passiert nichts."""
		if not _zeigerLokatorVerfuegbar() or not self._laeuft():
			return
		einst = self._einstellungen
		self._dll.lm_setzeZeigerLokator(*logik.zeigerLokatorWerteAuto(
			einst["zeigerLokator"], einst["zeigerFarbe"], einst["zeigerGroesse"], einst["zeigerLokatorBedingung"]))  # Farbe und Größe kommen vom Zeiger

	def _setzeZeigerLokatorWert(self, art) -> None:
		"""Zeiger-Lokator einstellen und ansagen (Taste Umschalt+L in der Schicht)."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not _zeigerLokatorVerfuegbar():
			ui.message(_("Der Zeiger-Lokator braucht eine neuere Lupenmaschine"))
			return
		einst = self._einstellungen
		art = logik.zeigerLokatorBegrenze(art)
		einst["zeigerLokator"] = art
		self._setzeZeigerLokator()
		ui.message(_anzeige(logik.zeigerLokatorAnsage(art, logik.zeigerLokatorGroesseAusZeiger(einst["zeigerGroesse"]), einst["zeigerLokatorBedingung"])))

	def _lokatorAngedockt(self) -> bool:
		"""True, wenn der Lokator sichtbar sein kann: angedockte Ansicht (links, rechts, oben, unten) oder Bildschirmteilung."""
		if self._teilungArt() > 0:
			return True
		return logik.ansichtArt(self._einstellungen["ansicht"], self._etappeBVerfuegbar()) in (1, 2, 3, 4)

	def _setzeRahmenDickeWert(self, wahl, ansagen: bool = True) -> None:
		"""Rahmendicke (0 automatisch, 1 bis 16 Pixel) übernehmen: Fokus-Rahmen, Wort-Marke, Einfrier-Rahmen und - falls eingeschaltet - NVDAs Hervorhebung."""
		wahl = logik.rahmenDickeWahl(wahl)
		self._einstellungen["rahmenDicke"] = wahl
		self._setzeFokusRahmenAussehen()
		self._wendeHervorhebungAn()
		if ansagen:
			ui.message(_("Rahmendicke automatisch") if wahl == 0 else _("Rahmendicke {n} Pixel").format(n=wahl))

	def _rahmenDickeSchritt(self, richtung: int) -> None:
		"""Eine Stufe dünner (-1) oder dicker (+1)."""
		self._setzeRahmenDickeWert(logik.rahmenDickeNachSchritt(self._einstellungen, richtung))

	def _wendeHervorhebungAn(self) -> None:
		"""NVDAs Visuelle Hervorhebung in der gewählten Rahmendicke (0 = automatisch: NVDAs eigene Stile)."""
		hervorhebung.anwenden(logik.rahmenDickeWahl(self._einstellungen["rahmenDicke"]))

	def _setzeLokatorWert(self, art) -> None:
		"""Lokator einstellen und ansagen (Taste Umschalt+O, Kachel im Bedienfenster)."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not _lokatorVerfuegbar():
			ui.message(_("Der Lokator braucht eine neuere Lupenmaschine"))
			return
		art = logik.lokatorBegrenze(art)
		self._einstellungen["lokator"] = art
		self._setzeLokator()
		ui.message(_anzeige(logik.lokatorAnsage(art, self._lokatorAngedockt())))

	def _setzeRadZoom(self) -> None:
		"""Mausrad-Zoom (Maushaken der Maschine) nach der gespeicherten Auswahl ein- oder ausschalten."""
		if not self._etappeBVerfuegbar():
			return
		self._dll.lm_setzeRadZoom(logik.radZoomMaske(self._einstellungen["radZoom"]))
		self._radZoomGesehen = None

	def _setzeUebersichtUndEinfrieren(self) -> None:
		"""Übersicht und Einfrieren nach dem Zustand des Add-ons an die Maschine (beim Start beide aus)."""
		if not self._etappeBVerfuegbar():
			return
		self._dll.lm_uebersicht(1 if self._uebersichtAn else 0)
		self._dll.lm_einfrieren(1 if self._eingefroren else 0)

	def _pruefeRadZoom(self) -> None:
		"""Hat das Mausrad den Zoom geändert (Maschine hat einen anderen Zoom als die Konfiguration)? Dann speichern und ansagen,
		sobald der Zoom ruhig steht (schnelles Drehen sagt nur den Endwert an)."""
		if not self._etappeBVerfuegbar() or logik.radZoomMaske(self._einstellungen["radZoom"]) == 0:
			return
		ta = getattr(self, "_textansicht", None)
		if ta is not None and ta.offen:
			return  # die Textansicht stellt die Lupe vorübergehend auf 1-fach - das ist kein Mausrad-Zoom und wird nicht gespeichert
		einst = self._einstellungen
		aktuell = float(self._dll.lm_holeZoom())
		jetzt = time.monotonic()
		aktion, neu = logik.radZoomPruefen(float(einst["zoom"]), aktuell, self._radZoomGesehen, jetzt - self._radZoomSeit)
		if aktion == "warten":
			if neu != self._radZoomGesehen:
				self._radZoomGesehen = neu
				self._radZoomSeit = jetzt
		else:
			self._radZoomGesehen = None
			if aktion == "ansagen":
				einst["zoom"] = aktuell
				ui.message(_("{zoom}-fach").format(zoom=_zahl(aktuell)))

	def _aktualisiereAusnahmen(self, erzwingen: bool = False) -> None:
		"""Sucht höchstens alle 250 ms die Fenster der ausgenommenen Apps und schickt die Rechtecke nur bei Änderung an die DLL."""
		if self._dll is None or not getattr(self._dll, "ausnahmenVerfuegbar", False):
			return
		jetzt = time.monotonic()
		if not erzwingen and jetzt - self._letzteAusnahmenZeitpunkt < _AUSNAHMEN_ABSTAND_S:
			return
		self._letzteAusnahmenZeitpunkt = jetzt
		namen = self._nichtVergroessert()
		if self._anfWeg is not None:  # R49: weggeschoben = ganze Lupe ohne Loch (das Programm liegt hinter dem Vordergrundfenster, _anfWegNachHinten)
			namen = [n for n in namen if n != self._anfWeg["app"]]
		rechtecke = logik.ausgenommeneRechtecke(_sichtbareHauptfenster(set(namen)), namen) if namen else []
		if self._umweg is not None and self._umweg.aktiv:  # Startmenü-Umweg: das ganze Lupenfenster ist ein Loch, Windows vergrößert
			u = ctypes.windll.user32
			vl, vo = u.GetSystemMetrics(76), u.GetSystemMetrics(77)
			rechtecke = [(vl, vo, vl + u.GetSystemMetrics(78), vo + u.GetSystemMetrics(79))] + list(rechtecke)
		ziel = tuple(rechtecke)
		if ziel == self._letzteAusnahmen and not erzwingen:
			return
		self._letzteAusnahmen = ziel
		flach = [w for r in ziel for w in r]
		feld = (ctypes.c_int32 * max(1, len(flach)))(*flach)
		self._dll.lm_setzeAusnahmen(feld, len(ziel))

	# --- Fotos für "smart invertiert": Bildrechtecke, die NVDA kennt, an die Maschine ---

	def _fotoSammeln(self, bis: float) -> list:
		"""Orte (links, oben, breite, hoehe) der Grafiken im sichtbaren Teil des Lesemodus-Dokuments; außerhalb davon nur Fokus-/Navigatorobjekt.
		Bricht bei `bis` (time.monotonic) ab. Wirft nichts Unerwartetes weiter, der Aufrufer fängt Fehler ab."""
		import controlTypes
		import locationHelper

		orte: list = []
		fokus = api.getFocusObject()
		baum = getattr(fokus, "treeInterceptor", None)
		if baum is not None and getattr(baum, "isReady", False) and not getattr(baum, "passThrough", False) and hasattr(baum, "_iterNodesByType"):
			dok = baum.rootNVDAObject.location
			if not dok:
				return orte
			links, oben, breite, hoehe = (int(x) for x in dok)
			# Ab der Oberkante des sichtbaren Dokuments in Dokumentreihenfolge suchen, bis ein Bild unterhalb des Dokuments beginnt.
			# Chrome/Edge-Puffer koennen makeTextInfo(Point) nicht: dann Objekt an der Stelle, sonst Dokumentanfang
			try:
				start = baum.makeTextInfo(locationHelper.Point(links + 1, oben + 1))
			except Exception:
				try:
					from NVDAObjects import NVDAObject as _NVDAObject
					start = baum.makeTextInfo(_NVDAObject.objectFromPoint(links + 1, oben + 1))
				except Exception:
					start = baum.makeTextInfo(textInfos.POSITION_FIRST)
			for knoten in baum._iterNodesByType("graphic", "next", start):
				try:
					ort = knoten.obj.location
				except Exception:
					ort = None
				if ort:
					if int(ort[1]) > oben + hoehe:
						break
					# nur der sichtbare Teil im Dokument: ein Bild, das unter den Fensterrand ragt, darf die Taskleiste nicht vom Invertieren ausnehmen
					l0, o0 = max(int(ort[0]), links), max(int(ort[1]), oben)
					r0, u0 = min(int(ort[0]) + int(ort[2]), links + breite), min(int(ort[1]) + int(ort[3]), oben + hoehe)
					if r0 > l0 and u0 > o0:
						orte.append((l0, o0, r0 - l0, u0 - o0))
				if len(orte) >= 3 * logik.FOTO_MAX or time.monotonic() > bis:
					break
			return orte
		for obj in (fokus, api.getNavigatorObject()):
			if obj is not None and getattr(obj, "role", None) == controlTypes.Role.GRAPHIC and obj.location:
				orte.append(obj.location)
		return orte

	def _aktualisiereFotoRechtecke(self, erzwingen: bool = False) -> None:
		"""Schickt die Foto-Rechtecke nur bei Änderung an die Maschine; höchstens alle ~300 ms, je Lauf höchstens ~20 ms. Nur bei Filter "smart invertiert".
		Ist der Filter nicht (mehr) smart, geht einmal eine leere Liste, wenn vorher Rechtecke gesetzt waren."""
		if self._dll is None or not getattr(self._dll, "fotoRechteckeVerfuegbar", False):
			return
		jetzt = time.monotonic()
		if not erzwingen and jetzt - self._fotoZeitpunkt < logik.fotoAbstandS(self._fotoDauer):
			return
		self._fotoZeitpunkt = jetzt
		try:
			smart = logik.filterBegrenze(self._einstellungen["filter"], self._filterStufe()) == logik.FILTER_SMART
			ziel: tuple = ()
			if smart:
				bildschirm = (ctypes.windll.user32.GetSystemMetrics(76), ctypes.windll.user32.GetSystemMetrics(77))
				bildschirm = (bildschirm[0], bildschirm[1], bildschirm[0] + ctypes.windll.user32.GetSystemMetrics(78), bildschirm[1] + ctypes.windll.user32.GetSystemMetrics(79))
				orte = self._fotoSammeln(jetzt + logik.FOTO_ZEIT_S)
				ziel = tuple(logik.fotoRechteckeAusOrten(orte, [bildschirm]))
			self._fotoDauer = time.monotonic() - jetzt
			if not logik.fotoRechteckeGeaendert(self._fotoGesendet, ziel):
				return
			flach = [w for r in ziel for w in r]
			feld = (ctypes.c_int32 * max(1, len(flach)))(*flach)
			self._dll.lm_setzeFotoRechtecke(feld, len(ziel))
			self._fotoGesendet = ziel
			self._fotoZaehler += 1
		except Exception:
			self._fotoDauer = time.monotonic() - jetzt
			if not self._fotoFehlerGemeldet:  # nur einmal ins Protokoll, nie die Sprachausgabe stören
				self._fotoFehlerGemeldet = True
				log.debugWarning("NVZoom: Foto-Rechtecke sammeln gescheitert", exc_info=True)

	# --- Bildschirmteilung: Fenster mit Fokus füllt den Rest neben der Lupe ---
	#
	# Die Teilung ist die angedockte Ansicht (Streifen der Lupe als AppBar) plus Fensterverwaltung: das Fenster im Vordergrund wird auf das freie
	# Rechteck neben dem Streifen gesetzt, seine alte Lage nur im Arbeitsspeicher gemerkt und beim Ausschalten zurückgesetzt (nur wenn es noch dort liegt,
	# wo wir es hingesetzt haben). NVDA-/NVZoom-Fenster, maximierte und Vollbild-Fenster, Menüs, Tooltips und ausgenommene Apps werden nie angefasst.

	def _teilungVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "teilungVerfuegbar", False)) and bool(getattr(self._dll, "ansichtVerfuegbar", False))

	def _teilungArt(self) -> int:
		"""Gespeicherte Teilung 0 bis 4; 0, wenn die Maschine sie nicht kann. Ist sie aus und läuft die automatische Teilung (Befund F), deren Seite."""
		if not self._teilungVerfuegbar():
			return 0
		art = logik.teilungBegrenze(self._einstellungen["teilung"])
		return art if art else self._teilungAuto

	_teilenErzwungen = False  # 28.11.: "Bildschirm teilen" von Hand eingeschaltet - die Teilung bleibt, auch wenn kein Programm der Liste offen ist (nur Speicher)
	_teilungAuto = 0  # Befund F: Seite der automatischen Teilung (0 = keine); wird nie gespeichert
	_teilungAutoApp = ""  # die ausgenommene App, für die sie gerade läuft (Breite je App)
	_teilungAutoWegSeit = None  # seit wann keine ausgenommene App mehr sichtbar ist (monotonic)
	_teilungAutoZuletzt = 0.0

	def _pruefeAutoTeilung(self) -> None:
		"""Befund F (09.11.): ist eine App auf "nicht vergrößert" gestellt und ein Fenster von ihr sichtbar, kommt die Teilung von selbst (Windows auf einer
		Hälfte wie ein zweiter Bildschirm, nichts liegt unsichtbar hinter der unvergrößerten App). Ist sie 1 s lang weg, endet die Teilung, alle Fenster zurück.
		Höchstens alle 0,5 s; fängt seine Fehler selbst ab."""
		try:
			jetzt = time.monotonic()
			if jetzt - self._teilungAutoZuletzt < 0.25 or not self._teilungVerfuegbar():
				return
			self._teilungAutoZuletzt = jetzt
			einst = self._einstellungen
			namen = self._nichtVergroessert()
			if not namen:
				self._teilenErzwungen = False
			gefunden = _sichtbareHauptfenster(set(namen)) if namen else []
			if not gefunden and namen and self._teilenErzwungen:
				# 28.11.: von Hand geteilt (NVDA+Umschalt+T), aber kein Programm der Liste offen: die Seite bleibt trotzdem frei
				gefunden = [(namen[0], self._teilenRahmen())]
			if gefunden and str(einst["nurBildschirm"]):  # Vergrößern auf: auf dem nicht vergrößerten Bildschirm gibt es keine Lupe, also auch nichts zu teilen
				gefunden = [g for g in gefunden if self._nurErlaubt(g[1])]
			sichtbar = bool(gefunden)
			soll = logik.autoTeilungSoll(einst["teilung"], sichtbar, self._laeuft(), bool(einst["teilungAutomatisch"]))
			if self._anfWeg is not None:  # weggeschoben: bis zur Lasche bleibt die Teilung aus; ist das Programm zu, verschwindet auch die Lasche
				if not sichtbar or not self._laeuft():
					self._anfWegAufheben()
				else:
					soll = False
			if self._appSeiteMoeglich() or self._appSeite is not None:
				self._appSeiteTakt(soll, gefunden, namen, jetzt)
				return
			if soll:
				self._teilungAutoWegSeit = None
				if not self._teilungAuto:
					self._teilungAutoApp = gefunden[0][0]
					self._teilungAuto = logik.TEILUNG_AUTO_SEITE
					log.info(f"NVZoom: automatische Teilung an ({', '.join(namen)})")
					self._setzeAnsicht()
					ui.message(_("Teilung für die nicht vergrößerte App"))
				return
			if not self._teilungAuto:
				return
			if logik.teilungBegrenze(einst["teilung"]) == 0 and self._laeuft() and bool(einst["teilungAutomatisch"]):
				if self._teilungAutoWegSeit is None:
					self._teilungAutoWegSeit = jetzt
				if jetzt - self._teilungAutoWegSeit < logik.TEILUNG_AUTO_AUS_NACH_S:
					return
			self._teilungAuto = 0
			self._teilungAutoWegSeit = None
			log.info("NVZoom: automatische Teilung aus")
			if self._laeuft():
				self._setzeAnsicht()
			self._teilungZurueck()
		except Exception:
			if time.monotonic() - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = time.monotonic()
				log.error("NVZoom: Fehler in der automatischen Teilung", exc_info=True)

	# --- Apps-Seite (16.11.2026): nicht vergrößerte Apps auf einer Seite, das übrige Windows vergrößert auf der anderen (wie ein 2. Desktop) ---
	_appSeite = None  # None = aus; sonst dict: app, seiteLupe, bs (Bildschirm), apps (AppBar-Rechteck), lupe (Lupen-Bereich), appsArbeit/lupeArbeit (ohne Taskleiste)
	_appSeiteBar = None
	_appSeiteWegSeit = None
	_appSeiteZuletztEingeordnet = 0.0

	def _appSeiteMoeglich(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "bereichVerfuegbar", False)) and self._teilungVerfuegbar()

	def _appSeiteTakt(self, soll: bool, gefunden, namen, jetzt: float) -> None:
		"""Aus _pruefeAutoTeilung (alle 0,5 s): Apps-Seite an, halten (neue Fenster einordnen) oder nach 1 s ohne App wieder aus."""
		if soll and self._appSeiteMoeglich():
			self._appSeiteWegSeit = None
			if self._appSeite is None:
				self._appSeiteAn(gefunden[0][0], gefunden[0][1], namen)
			else:
				self._appSeiteEinordnen(namen)
			return
		if self._appSeite is None:
			return
		einst = self._einstellungen
		if logik.teilungBegrenze(einst["teilung"]) == 0 and self._laeuft() and bool(einst["teilungAutomatisch"]):
			if self._appSeiteWegSeit is None:
				self._appSeiteWegSeit = jetzt
			if jetzt - self._appSeiteWegSeit < logik.TEILUNG_AUTO_AUS_NACH_S:
				return
		self._appSeiteAus()

	def _appSeiteAnteil(self, app: str) -> int:
		einst = self._einstellungen
		jeApp = logik.anteilJeApp(list(einst["teilungAnteilJeApp"]), app)
		return jeApp if jeApp is not None else logik.teilungAnteilProzent(einst["teilungAnteil"])

	def _appSeiteRechnen(self, app: str, rahmen) -> dict | None:
		"""Bildschirm der App, Apps-Seite (beim Explorer reserviert) und Lupen-Bereich. Setzt die Reservierung."""
		mitte = ((rahmen[0] + rahmen[2]) // 2, (rahmen[1] + rahmen[3]) // 2)
		flaeche = _bildschirmUndArbeitsbereich(punkt=mitte)
		if flaeche is None:
			return None
		bs, arbeit = tuple(flaeche[0]), tuple(flaeche[1])
		if self._appSeite is not None and self._appSeite["bs"] == bs:
			arbeit = self._appSeite["arbeitVorher"]  # der Arbeitsbereich ist schon um die eigene Reservierung kleiner: den von vorher nehmen
		seiteLupe = logik.APP_SEITE_GEGEN.get(int(self._einstellungen["teilungAppSeite"]), logik.TEILUNG_AUTO_SEITE)  # Seite der App -> Seite der Lupe
		wunsch = logik.appSeiteWunsch(bs, seiteLupe, self._appSeiteAnteil(app))
		if wunsch is None:
			return None
		from . import appseite

		if self._appSeiteBar is None:
			self._appSeiteBar = appseite.Reservierung()
		apps = self._appSeiteBar.setzen(bs, logik.appSeiteVon(seiteLupe), wunsch)
		lupe = logik.lupenBereichNeben(bs, apps)
		appsArbeit, lupeArbeit = logik.appSeiteArbeit(apps, arbeit), logik.appSeiteArbeit(lupe, arbeit)
		if lupe is None or appsArbeit is None or lupeArbeit is None:
			return None
		voll = teilungzustand.appSeiteVoll(bs, apps, logik.appSeiteVon(seiteLupe))  # T1: bildschirmhoch, nicht um die Taskleiste gekürzt
		return {"app": app, "seiteLupe": seiteLupe, "bs": bs, "arbeitVorher": arbeit, "apps": apps, "lupe": lupe, "appsArbeit": appsArbeit, "lupeArbeit": lupeArbeit, "voll": voll or appsArbeit}

	def _appSeiteAn(self, app: str, rahmen, namen) -> None:
		stand = self._appSeiteRechnen(app, rahmen)
		if stand is None:
			log.info("NVZoom: Apps-Seite nicht möglich (Bildschirm/Rechtecke unbrauchbar)")
			self._appSeiteReservierungWeg()
			return
		self._appSeite = stand
		self._dll.lm_setzeLupenBereich(*stand["lupe"])
		log.info(f"NVZoom: Apps-Seite an ({app}): Apps {stand['apps']}, Lupe {stand['lupe']}")
		self._anfasserFuerStand(stand)
		self._setzeAnsicht()
		self._appSeiteZuletztEingeordnet = 0.0
		self._appSeiteEinordnen(namen, alle=True)
		apps = ", ".join(logik.appVonProzess(n) for n in list(namen)[:3])
		if logik.appSeiteVon(stand["seiteLupe"]) == 2:
			ui.message(_("Bildschirm geteilt: {apps} rechts unvergrößert, Windows links vergrößert").format(apps=apps))
		else:
			ui.message(_("Bildschirm geteilt: {apps} links unvergrößert, Windows rechts vergrößert").format(apps=apps))

	def _appSeiteNeuSetzen(self) -> None:
		"""Anteil geändert (Alt+Pfeile): Reservierung, Lupen-Bereich und Fenster neu."""
		if self._appSeite is None:
			return
		alt = self._appSeite
		stand = self._appSeiteRechnen(alt["app"], alt["bs"])
		if stand is None:
			return
		self._appSeite = stand
		self._dll.lm_setzeLupenBereich(*stand["lupe"])
		self._anfasserFuerStand(stand)
		self._appSeiteAlleNeu()

	def _appSeiteAlleNeu(self) -> None:
		namen = self._nichtVergroessert()
		self._appSeiteZuletztEingeordnet = 0.0
		self._appSeiteEinordnen(namen, alle=True)

	def _fensterGehoertZuApps(self, h, namen) -> bool:
		"""Gehört das Fenster zu einem der gewählten Programme (Prozessname)?"""
		u, _k, _d, _e, wintypes = _api()
		pid = wintypes.DWORD(0)
		u.GetWindowThreadProcessId(h, ctypes.byref(pid))
		return bool(pid.value) and _prozessNameVonPid(int(pid.value)) in set(namen)

	def _appSeiteEinordnen(self, namen, alle: bool = False) -> None:
		"""Nicht vergrößerte Apps füllen die Apps-Seite; jedes andere Fenster, das hineinragt, kommt in den Lupen-Bereich (wie die Teilung von Befund F)."""
		stand = self._appSeite
		if stand is None:
			return
		u = _api()[0]
		ausgenommen = set(_fensterDerApps(set(namen))) if namen else set()
		for h in ausgenommen:  # maximiert: erst wiederherstellen (Windows hätte sie in den Lupen-Bereich maximiert), alte Lage samt "maximiert" merken
			try:
				if u.IsZoomed(h) and h not in self._teilungNichtAnpassbar:
					lage = self._teilungMerkeLage(h, False)
					if lage is not None:
						lage["warMaximiert"] = True
					u.ShowWindow(h, 9)  # SW_RESTORE
			except Exception:
				log.debugWarning("NVZoom: maximierte App nicht wiederhergestellt", exc_info=True)
		gefunden: list = []
		_u, _k, _d, enumProc, _w = _api()

		def beiFenster(h, _l):
			gefunden.append(h)
			return True

		u.EnumWindows(enumProc(beiFenster), 0)
		appsSeite = logik.appSeiteVon(stand["seiteLupe"])
		if ausgenommen:
			self._appSeiteTaskleiste(appsSeite)
		for h in ausgenommen:  # T1: die App bildschirmhoch, randlos und über der Taskleiste (kein Entscheid nötig, sie ist ja gewählt)
			try:
				self._appSeiteAppSetzen(h, stand)
			except Exception:
				log.debugWarning("NVZoom: App nicht auf die Apps-Seite gesetzt", exc_info=True)
		for h in gefunden[:200]:
			if h in ausgenommen:
				continue
			try:
				if namen and self._fensterGehoertZuApps(h, namen):  # T4: Dialoge/Nebenfenster der gewählten App bleiben bei ihr
					continue
				entscheid = self._teilungEntscheid(h, stand["bs"])
				if entscheid not in ("normal", "dialog"):
					continue
				sichtbar = _rahmenRect(h)
				if sichtbar is None:
					continue
				ziel = logik.appSeiteZiel(False, sichtbar, stand["appsArbeit"], stand["lupeArbeit"])
				if ziel == "lupe":
					rest = stand["lupeArbeit"]
					passt = (sichtbar[2] - sichtbar[0]) <= (rest[2] - rest[0]) and (sichtbar[3] - sichtbar[1]) <= (rest[3] - rest[1])
					self._teilungFensterSetzen(h, rest, appsSeite, "dialog" if passt else "normal")
			except Exception:
				log.debugWarning("NVZoom: Fenster nicht auf die Apps-Seite / in den Lupen-Bereich gesetzt", exc_info=True)

	# --- T2 (Tafelkamera, 01.12.2026): Anfasser (Knopf an der Trennlinie), Ziehen, Wegschieben, Lasche ---
	_anfWeg = None  # weggeschoben: {"app", "seiteApps"}; die Lasche steht am Rand und holt die Teilung zurück (nur Speicher)
	_anfZaehler = None  # letzter gesehener Ereigniszähler der Maschine
	_anfZieht = False
	_anfFensterZeit = 0.0
	_anfBereichZeit = 0.0
	_ANF_MIN, _ANF_MAX, _ANF_WEG = 200, 800, 80  # Promille der Bildschirmbreite für die App (wie Lupe 20 bis 80 %), darunter = wegschieben
	_ANF_FENSTER_S = 0.05  # die App folgt beim Ziehen höchstens alle 50 ms

	def _anfasserMoeglich(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "anfasserVerfuegbar", False))

	def _anfasserSetzen(self, modus: int, bs=None, appsRechts: bool = True, linie: int = 0) -> None:
		"""Knopf (1), Lasche (2) oder nichts (0) in der Maschine setzen."""
		if not self._anfasserMoeglich():
			return
		b = tuple(bs) if bs else (0, 0, 0, 0)
		try:
			self._dll.lm_setzeAnfasser(int(modus), 1 if appsRechts else 0, int(b[0]), int(b[1]), int(b[2]), int(b[3]), int(linie), self._ANF_MIN, self._ANF_MAX, self._ANF_WEG)
			info = LmAnfasser()
			info.groesse = ctypes.sizeof(info)
			if modus and self._dll.lm_holeAnfasser(ctypes.byref(info)):
				self._anfZaehler = int(info.zaehler)  # Ereignisse bis hierher sind erledigt (oder gehörten zu einer früheren Teilung)
		except Exception:
			log.debugWarning("NVZoom: Anfasser nicht gesetzt", exc_info=True)

	def _anfasserFuerStand(self, stand: dict) -> None:
		"""Knopf an die Trennlinie der Apps-Seite (Innenkante der reservierten Seite)."""
		rechts = logik.appSeiteVon(stand["seiteLupe"]) == 2
		apps = stand["apps"]
		self._anfasserSetzen(1, stand["bs"], rechts, apps[0] if rechts else apps[2])

	def _anfWegNachHinten(self) -> None:
		"""R49 (V4): weggeschoben heißt "brauche ich gerade nicht". Vorher kam das Programm in seiner alten Lage wieder ÜBER das Arbeitsblatt
		(HWND_NOTOPMOST legt es zuoberst der normalen Fenster) und hatte ein Loch mit dunklem Block in der Lupe. Jetzt liegt es direkt hinter dem
		Vordergrundfenster und läuft weiter; die Lasche (oder NVDA+Umschalt+T) holt es zurück. Ist das Programm selbst vorn oder das Vordergrundfenster
		"immer oben" (es würde das Programm mit nach oben ziehen), bleibt alles, wie es ist."""
		weg = self._anfWeg
		if weg is None or self._appSeite is not None:
			return
		try:
			u = _api()[0]
			vorn = u.GetForegroundWindow()
			vorn = (u.GetAncestor(vorn, _GA_ROOT) or vorn) if vorn else 0
			if not vorn or self._fensterGehoertZuApps(vorn, [weg["app"]]):
				return
			if u.GetWindowLongW(vorn, _GWL_EXSTYLE) & teilungzustand.WS_EX_TOPMOST:
				return
			for h in _fensterDerApps({weg["app"]}):
				if u.GetWindowLongW(h, _GWL_EXSTYLE) & teilungzustand.WS_EX_TOPMOST:
					continue
				u.SetWindowPos(h, vorn, 0, 0, 0, 0, _SWP_NOSIZE | 0x0002 | _SWP_NOACTIVATE)  # 0x0002 = SWP_NOMOVE
		except Exception:
			log.debugWarning("NVZoom: weggeschobenes Programm nicht nach hinten gelegt", exc_info=True)

	def _anfWegAufheben(self) -> None:
		if self._anfWeg is not None:
			self._anfWeg = None
			self._anfasserSetzen(0)

	def _anfFensterMitnehmen(self, stand: dict, promille: int) -> None:
		"""Beim Ziehen: die App-Fenster auf die neue Breite (nur SetWindowPos, ohne Neuordnen und ohne Reservierung)."""
		anteilLupe = 100 - int(round(promille / 10.0))
		wunsch = logik.appSeiteWunsch(stand["bs"], stand["seiteLupe"], anteilLupe)
		voll = teilungzustand.appSeiteVoll(stand["bs"], wunsch, logik.appSeiteVon(stand["seiteLupe"])) if wunsch else None
		if not voll:
			return
		u = _api()[0]
		for h in _fensterDerApps(set(self._nichtVergroessert())):
			try:
				u.SetWindowPos(h, None, int(voll[0]), int(voll[1]), int(voll[2] - voll[0]), int(voll[3] - voll[1]), 0x0004 | 0x0010 | 0x4000)  # NOZORDER | NOACTIVATE | ASYNCWINDOWPOS
			except Exception:
				pass

	def _pruefeAnfasser(self) -> None:
		"""Alle 20 ms (beim Ziehen) bzw. 100 ms: Maschine fragen, ob der Knopf gezogen wird oder ein Ereignis kam."""
		if not self._anfasserMoeglich() or not self._laeuft():
			return
		try:
			info = LmAnfasser()
			info.groesse = ctypes.sizeof(info)
			if not self._dll.lm_holeAnfasser(ctypes.byref(info)) or not info.modus:
				self._anfZieht = False
				return
			if self._anfZaehler is None:
				self._anfZaehler = int(info.zaehler)
			stand = self._appSeite
			if info.zieht and stand is not None:
				self._anfZieht = True
				jetzt = time.monotonic()
				if info.appsPromille > 0 and jetzt - self._anfFensterZeit >= self._ANF_FENSTER_S:
					self._anfFensterZeit = jetzt
					self._anfFensterMitnehmen(stand, int(info.appsPromille))
				return
			self._anfZieht = False
			if int(info.zaehler) == self._anfZaehler:
				return
			self._anfZaehler = int(info.zaehler)
			ereignis = int(info.ereignis)
			if ereignis == 1 and stand is not None:
				prozentLupe = logik.teilungAnteilProzent(100 - int(round(info.appsPromille / 10.0)))
				einst = self._einstellungen
				einst["teilungAnteilJeApp"] = logik.anteilJeAppSetzen(list(einst["teilungAnteilJeApp"]), stand["app"], prozentLupe)
				self._appSeiteNeuSetzen()
				ui.message(_anzeige(_("Programm {apps} Prozent, Lupe {lupe} Prozent").format(apps=100 - prozentLupe, lupe=prozentLupe)))
			elif ereignis == 2 and stand is not None:
				self._anfWeg = {"app": stand["app"], "seiteApps": logik.appSeiteVon(stand["seiteLupe"])}
				bs, rechts = stand["bs"], logik.appSeiteVon(stand["seiteLupe"]) == 2
				self._appSeiteAus()
				self._anfasserSetzen(2, bs, rechts)
				self._aktualisiereAusnahmen(erzwingen=True)
				wx.CallLater(_TEILUNG_ZURUECK_MS + 150, self._anfWegNachHinten)  # nach dem Zurücksetzen der Lage (700 ms)
				ui.message(_("Programm weggeschoben. Am Rand holt die Lasche es zurück."))
			elif ereignis == 3 and self._anfWeg is not None:
				self._anfWeg = None
				self._anfasserSetzen(0)
				self._teilungAutoZuletzt = 0.0
				ui.message(_("Programm zurück"))
				self._pruefeAutoTeilung()
		except Exception:
			if time.monotonic() - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = time.monotonic()
				log.error("NVZoom: Fehler beim Anfasser der Apps-Seite", exc_info=True)

	# --- T1 (Tafelkamera, 01.12.2026): die App deckt die Taskleiste auf ihrer Seite zu; alles Geänderte steht vorher in teilung-zustand.json ---
	_appSeiteStile: dict = {}  # hwnd -> {"pid", "stil", "exStil", "rect"} (Zustand VOR der Änderung)
	_taskleisteVorher = "unberuehrt"  # Wert von TaskbarAl vor der Änderung (None = fehlte), "unberuehrt" = nicht geändert

	@staticmethod
	def _datenOrdnerZustand() -> str:
		return umbenennung.datenOrdner()

	@staticmethod
	def _vz32(wert: int) -> int:
		"""Vorzeichenbehafteter 32-Bit-Wert (SetWindowLongW)."""
		return wert - (1 << 32) if wert >= 1 << 31 else wert

	def _teilungZustandSchreiben(self) -> None:
		if sicher.istSicher() or not sicher.darfSchreiben():
			return
		fenster = [{"hwnd": int(h or 0), **e} for h, e in self._appSeiteStile.items()]
		if not fenster and self._taskleisteVorher == "unberuehrt":
			teilungzustand.loeschen(self._datenOrdnerZustand())
			return
		teilungzustand.schreiben(self._datenOrdnerZustand(), teilungzustand.zustand(self._taskleisteVorher, fenster))

	@staticmethod
	def _taskbarAlLesen():
		"""TaskbarAl aus der Registry: Zahl oder None (fehlt)."""
		import winreg

		try:
			with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced") as k:
				return int(winreg.QueryValueEx(k, "TaskbarAl")[0])
		except OSError:
			return None

	@staticmethod
	def _taskbarAlSetzen(wert) -> None:
		"""TaskbarAl schreiben (None = Wert löschen) und dem Explorer Bescheid sagen (WM_SETTINGCHANGE "TraySettings")."""
		import winreg

		with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", 0, winreg.KEY_SET_VALUE) as k:
			if wert is None:
				try:
					winreg.DeleteValue(k, "TaskbarAl")
				except OSError:
					pass
			else:
				winreg.SetValueEx(k, "TaskbarAl", 0, winreg.REG_DWORD, int(wert))
		u = ctypes.WinDLL("user32", use_last_error=True)
		u.SendMessageTimeoutW.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_wchar_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p]
		u.SendMessageTimeoutW(0xFFFF, 0x001A, 0, "TraySettings", 0x0002, 1500, None)  # HWND_BROADCAST, WM_SETTINGCHANGE, SMTO_ABORTIFHUNG

	def _appSeiteTaskleiste(self, seiteApps: int) -> None:
		"""App rechts: Taskleistensymbole nach links, damit Start und Programme auf der Lupen-Seite liegen (einmal, Wert vorher gesichert)."""
		if self._taskleisteVorher != "unberuehrt" or sicher.istSicher() or not sicher.darfSchreiben():
			return
		try:
			aktuell = self._taskbarAlLesen()
			soll = teilungzustand.taskleisteAusrichtungSoll(seiteApps, aktuell)
			if soll is None:
				return
			self._taskleisteVorher = aktuell
			self._teilungZustandSchreiben()  # ZUERST sichern, dann ändern
			self._taskbarAlSetzen(soll)
			log.info(f"NVZoom: Taskleiste links ausgerichtet (TaskbarAl {aktuell} -> {soll})")
		except Exception:
			self._taskleisteVorher = "unberuehrt"
			log.debugWarning("NVZoom: Ausrichtung der Taskleiste nicht geändert", exc_info=True)

	def _taskleisteZurueck(self) -> None:
		vorher, self._taskleisteVorher = self._taskleisteVorher, "unberuehrt"
		if vorher == "unberuehrt":
			return
		try:
			self._taskbarAlSetzen(vorher)
			log.info(f"NVZoom: Taskleiste zurück (TaskbarAl {vorher})")
		except Exception:
			log.debugWarning("NVZoom: Ausrichtung der Taskleiste nicht zurückgesetzt", exc_info=True)

	@staticmethod
	def _setzePosOben(h, rect, oben: bool, neuZeichnen: bool = False) -> bool:
		"""SetWindowPos mit Größe und HWND_TOPMOST (oben) bzw. HWND_NOTOPMOST; rect None = Lage lassen. rect = (x, y, breite, hoehe)."""
		u = _api()[0]
		flags = _SWP_NOACTIVATE | (_SWP_FRAMECHANGED if neuZeichnen else 0)
		x = y = b = hoehe = 0
		if rect is None:
			flags |= _SWP_NOSIZE | 0x0002  # SWP_NOMOVE
		else:
			x, y, b, hoehe = rect
		return bool(u.SetWindowPos(h, _HWND_TOPMOST if oben else _HWND_NOTOPMOST, int(x), int(y), int(b), int(hoehe), flags))

	def _appSeiteAppSetzen(self, h, stand: dict) -> None:
		"""Die gewählte App: bildschirmhoch auf ihre Seite, ganz oben (über der Taskleiste) und - wenn eingestellt - randlos. Wiederholt (alle 0,5 s) nur
		das Nötige: Lage, Stapelfolge (Taskleiste nach vorn geholt?)."""
		u, _k, _d, _e, wintypes = _api()
		if not u.IsWindow(h) or u.IsHungAppWindow(h) or u.IsIconic(h):
			return
		voll = stand["voll"]
		fenster, sichtbar = _fensterRect(h), _rahmenRect(h)
		if fenster is None or sichtbar is None or voll is None:
			return
		exStil = u.GetWindowLongW(h, _GWL_EXSTYLE) & 0xFFFFFFFF
		oben = bool(exStil & teilungzustand.WS_EX_TOPMOST)
		liegt = logik.gleichesRechteck(sichtbar, voll, 2)
		if liegt and oben and h in self._appSeiteStile and not self._appSeiteVerdeckt(h, stand):
			return
		pid = wintypes.DWORD(0)
		u.GetWindowThreadProcessId(h, ctypes.byref(pid))
		lage = self._teilungLagen.get(h) or self._teilungMerkeLage(h, False)
		if lage is None:
			return
		randlos = bool(self._einstellungen["teilungRandlos"]) and _klassenName(h) != "ApplicationFrameWindow"
		stil = u.GetWindowLongW(h, _GWL_STYLE) & 0xFFFFFFFF
		if h not in self._appSeiteStile:  # erste Änderung: Zustand VOR der Änderung sichern (Datei), dann ändern
			self._appSeiteStile[h] = {"pid": int(pid.value), "stil": int(stil), "exStil": int(exStil), "rect": list(fenster)}
			lage["stil"], lage["exStil"] = int(stil), int(exStil)
			self._teilungZustandSchreiben()
		neuZeichnen = False
		if randlos and stil & (teilungzustand.WS_CAPTION | teilungzustand.WS_THICKFRAME):
			neuerStil, neuerEx = teilungzustand.randlosStil(stil, exStil)
			u.SetWindowLongW(h, _GWL_STYLE, self._vz32(neuerStil))
			u.SetWindowLongW(h, _GWL_EXSTYLE, self._vz32(neuerEx))
			neuZeichnen = True
		if neuZeichnen or (randlos and not stil & (teilungzustand.WS_CAPTION | teilungzustand.WS_THICKFRAME)):
			ziel = (voll[0], voll[1], voll[2] - voll[0], voll[3] - voll[1])  # ohne Rahmen ist das Fenster so groß wie seine Fläche
		else:
			ziel = logik.fensterZiel(sichtbar, voll, logik.rahmenAusgleich(fenster, sichtbar), 2) or (fenster[0], fenster[1], fenster[2] - fenster[0], fenster[3] - fenster[1])
		if not self._setzePosOben(h, ziel, True, neuZeichnen):
			log.info(f"NVZoom: Teilung konnte die App {int(h or 0):#x} nicht setzen (Fehler {ctypes.get_last_error()})")
			return
		lage["gesetzt"] = _fensterRect(h)
		self._teilungLetztesFenster = (int(h or 0), ziel, "bildschirmhoch" + (", randlos" if randlos else ""))

	def _appSeiteVerdeckt(self, h, stand: dict) -> bool:
		"""Liegt am unteren Rand der App-Seite (dort, wo die Taskleiste wäre) die Taskleiste über der App? Dann wurde sie aktiviert und muss wieder nach unten."""
		u, _k, _d, _e, wintypes = _api()
		voll = stand["voll"]
		u.WindowFromPoint.argtypes = [wintypes.POINT]
		u.WindowFromPoint.restype = ctypes.c_void_p
		w = u.WindowFromPoint(wintypes.POINT((voll[0] + voll[2]) // 2, voll[3] - 3))
		if not w:
			return False
		wurzel = u.GetAncestor(w, _GA_ROOT) or w
		return int(wurzel or 0) != int(h or 0) and _klassenName(wurzel) in ("Shell_TrayWnd", "Shell_SecondaryTrayWnd")

	def _teilungStilZurueck(self, h, lage) -> None:
		"""Fensterstil und "immer oben" der App wie vor der Teilung (vor der Lage, damit das Fensterrechteck wieder stimmt)."""
		if "stil" not in lage:
			return
		u = _api()[0]
		try:
			if u.IsWindow(h):
				stil, ex = int(lage["stil"]), int(lage["exStil"])
				u.SetWindowLongW(h, _GWL_STYLE, self._vz32(stil))
				u.SetWindowLongW(h, _GWL_EXSTYLE, self._vz32(ex))
				self._setzePosOben(h, None, bool(ex & teilungzustand.WS_EX_TOPMOST), True)
		except Exception:
			log.debugWarning("NVZoom: Fensterstil nicht zurückgesetzt", exc_info=True)
		self._appSeiteStile.pop(h, None)

	def _teilungNachAbsturzAufraeumen(self) -> None:
		"""Beim Start: war NVDA während einer Teilung abgestürzt, steht noch die Wiederherstellungsdatei da - Taskleiste und App-Fenster zurück."""
		if sicher.istSicher() or not sicher.darfSchreiben():
			return
		ordner = self._datenOrdnerZustand()
		z = teilungzustand.lesen(ordner)
		if z is None:
			return
		u, k, d, enumProc, wintypes = _api()

		def pidVon(h) -> int:
			if not u.IsWindow(h):
				return 0
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			return int(pid.value)

		plan = teilungzustand.aufraeumAktionen(z, pidVon)
		log.info(f"NVZoom: Teilung war nicht beendet (Absturz?) - räume auf: {plan}")
		try:
			if plan["taskbarAl"] is not None:
				self._taskbarAlSetzen(plan["taskbarAl"][1] if plan["taskbarAl"][0] == "setzen" else None)
			for f in plan["fenster"]:
				h = int(f["hwnd"])
				stil, ex = int(f["stil"]), int(f["exStil"])
				u.SetWindowLongW(h, _GWL_STYLE, self._vz32(stil))
				u.SetWindowLongW(h, _GWL_EXSTYLE, self._vz32(ex))
				l, o, r, un = f["rect"]
				self._setzePosOben(h, (l, o, r - l, un - o), bool(ex & teilungzustand.WS_EX_TOPMOST), True)
		except Exception:
			log.error("NVZoom: Aufräumen nach einem Absturz der Teilung scheiterte", exc_info=True)
			return
		teilungzustand.loeschen(ordner)

	def _appSeiteReservierungWeg(self) -> None:
		bar, self._appSeiteBar = self._appSeiteBar, None
		if bar is not None:
			try:
				bar.weg()
			except Exception:
				log.debugWarning("NVZoom: Reservierung der Apps-Seite nicht abgemeldet", exc_info=True)

	def _appSeiteAus(self, still: bool = False) -> None:
		"""Apps-Seite aus: Lupe wieder auf den ganzen Bildschirm, Reservierung weg, Fenster nach dem Umräumen von Windows zurück."""
		if self._appSeite is None:
			return
		self._appSeite = None
		self._appSeiteWegSeit = None
		self._anfasserSetzen(0)
		log.info("NVZoom: Apps-Seite aus")
		self._taskleisteZurueck()
		try:
			if self._dll is not None and getattr(self._dll, "bereichVerfuegbar", False):
				self._dll.lm_setzeLupenBereich(0, 0, 0, 0)
		finally:
			self._appSeiteReservierungWeg()
		if still:
			self._teilungZurueck()
			return
		if self._laeuft():
			self._setzeAnsicht()
		wx.CallLater(_TEILUNG_ZURUECK_MS, self._teilungZurueckWennAus)  # erst wenn Windows nach dem Abmelden fertig umgeräumt hat

	def _teilungAlleFensterEinordnen(self, rest, art: int, bildschirm) -> None:
		"""Befund F: in der automatischen Teilung wird die Windows-Hälfte wie ein eigener Bildschirm behandelt - jedes Fenster, das in den Lupen-Streifen ragt,
		kommt in die Hälfte (passt es hinein, wird es nur geschoben, sonst angepasst). Maximierte rückt Windows selbst (Arbeitsfläche), NVDA-Fenster bleiben."""
		u, k, d, enumProc, wintypes = _api()
		gefunden: list = []

		def beiFenster(h, _l):
			gefunden.append(h)
			return True

		u.EnumWindows(enumProc(beiFenster), 0)
		for h in gefunden[:200]:
			try:
				entscheid = self._teilungEntscheid(h, bildschirm)
				if entscheid not in ("normal", "dialog"):
					continue
				sichtbar = _rahmenRect(h)
				if sichtbar is None or logik.liegtImRest(sichtbar, rest, logik.TEILUNG_TOLERANZ):
					continue
				passt = (sichtbar[2] - sichtbar[0]) <= (rest[2] - rest[0]) and (sichtbar[3] - sichtbar[1]) <= (rest[3] - rest[1])
				self._teilungFensterSetzen(h, rest, art, "dialog" if passt else "normal")
			except Exception:
				log.debugWarning("NVZoom: Fenster nicht in die Windows-Hälfte gesetzt", exc_info=True)

	def _holeTeilung(self):
		"""Stand der Teilung aus der Maschine (LmTeilung) oder None (Lupe aus, nicht angedockt, nicht gültig)."""
		if not self._teilungVerfuegbar() or not self._laeuft():
			return None
		info = LmTeilung()
		info.groesse = ctypes.sizeof(info)
		return info if self._dll.lm_holeTeilung(ctypes.byref(info)) else None

	def _teilungRestVon(self, info):
		"""Rest-Rechteck neben dem Streifen (Bildschirm minus Streifen, geschnitten mit dem Arbeitsbereich) oder None."""
		bs, st = tuple(info.bildschirm), tuple(info.streifen)
		flaeche = _bildschirmUndArbeitsbereich(punkt=((bs[0] + bs[2]) // 2, (bs[1] + bs[3]) // 2))
		arbeit = flaeche[1] if flaeche is not None and flaeche[0] == bs else None
		return logik.restRechteck(bs, st, arbeit)

	def _teilungSage(self, h) -> None:
		"""Einmal je Fenster ansagen, dass es sich nicht anpassen lässt (nie wiederholen)."""
		if h in self._teilungAngesagt:
			return
		if len(self._teilungAngesagt) > 128:
			self._teilungAngesagt.clear()
		self._teilungAngesagt.add(h)
		ui.message(_("Dieses Fenster lässt sich nicht anpassen"))

	def _teilungEntscheid(self, h, bildschirm) -> str:
		"""Was die Teilung mit dem Fenster tut: "normal", "dialog", "vollbild" oder "nie" (siehe logik.teilungFensterArt)."""
		u, k, d, enumProc, wintypes = _api()
		if not h or not u.IsWindow(h):
			return "nie"
		pid = wintypes.DWORD(0)
		u.GetWindowThreadProcessId(h, ctypes.byref(pid))
		name = _prozessNameVonPid(int(pid.value)) if pid.value else ""
		stil = u.GetWindowLongW(h, _GWL_STYLE) & 0xFFFFFFFF
		exStil = u.GetWindowLongW(h, _GWL_EXSTYLE) & 0xFFFFFFFF
		verborgen = ctypes.c_int(0)
		cloaked = d.DwmGetWindowAttribute(h, _DWMWA_CLOAKED, ctypes.byref(verborgen), ctypes.sizeof(verborgen)) == 0 and bool(verborgen.value)
		rahmen = bool(stil & _WS_CAPTION == _WS_CAPTION or stil & 0x00040000)  # Titelleiste oder Größenrahmen (WS_THICKFRAME); sonst Splash, Popup ...
		vollbild = logik.istVollbild(_fensterRect(h), bildschirm, bool(stil & _WS_CAPTION == _WS_CAPTION))
		# In der automatischen Teilung (Befund F) gehört die ausgenommene App gerade in die Windows-Hälfte; sonst wird sie nie angefasst
		ausgenommen = not (self._teilungAuto or self._appSeite is not None) and name in self._nichtVergroessert()
		if self._appSeite is not None and name in self._nichtVergroessert():
			ausgenommen = True  # T4: Dialoge/Nebenfenster der Apps-Seite-App (Kamera-Einstellungen) bleiben, wo das Programm sie öffnet; die App selbst setzt _appSeiteAppSetzen
		return logik.teilungFensterArt(
			_klassenName(h), bool(u.IsWindowVisible(h)), bool(u.IsIconic(h)), bool(u.IsZoomed(h)), bool(u.GetWindow(h, _GW_OWNER)),
			bool(exStil & _WS_EX_TOOLWINDOW) or not rahmen, cloaked, int(pid.value) == os.getpid(), vollbild, ausgenommen, bool(u.IsHungAppWindow(h)),
		)

	def _teilungMerkeLage(self, h, dialog: bool) -> dict | None:
		"""Merkt die Lage des Fensters vor der ersten Änderung (nur im Arbeitsspeicher); höchstens 32, tote fallen heraus."""
		lage = self._teilungLagen.get(h)
		if lage is not None:
			return lage
		u = _api()[0]
		for alt in [x for x in self._teilungLagen if not u.IsWindow(x)]:
			del self._teilungLagen[alt]
		if len(self._teilungLagen) >= logik.TEILUNG_LAGEN_MAX:  # das älteste zurücksetzen und vergessen
			aeltestes = next(iter(self._teilungLagen))
			self._teilungZurueckEins(aeltestes, self._teilungLagen.pop(aeltestes))
		wp = _WindowPlacement()
		wp.length = ctypes.sizeof(wp)
		if not u.GetWindowPlacement(h, ctypes.byref(wp)):
			return None
		lage = {"vorher": wp, "gesetzt": None, "dialog": dialog}
		self._teilungLagen[h] = lage
		self._teilungHakenSetzen()
		return lage

	def _teilungHakenSetzen(self) -> None:
		"""WinEvent-Haken für EVENT_SYSTEM_MOVESIZESTART/END (nur Verschieben/Größe ändern durch den Nutzer); läuft im NVDA-Hauptfaden."""
		if self._teilungHaken:
			return
		typ = ctypes.WINFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_void_p, ctypes.c_long, ctypes.c_long, ctypes.c_uint, ctypes.c_uint)

		def beiEreignis(haken, ereignis, hwnd, objekt, kind, faden, zeit):
			if objekt == 0 and hwnd:  # OBJID_WINDOW
				for h in self._teilungLagen:
					if int(h or 0) == int(hwnd):
						self._teilungNutzerBewegt.add(h)
						break

		self._teilungHakenFn = typ(beiEreignis)
		u = ctypes.windll.user32
		u.SetWinEventHook.restype = ctypes.c_void_p
		u.SetWinEventHook.argtypes = (ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, typ, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint)
		# 0x000A/0x000B = MOVESIZESTART/END; WINEVENT_OUTOFCONTEXT (0) | WINEVENT_SKIPOWNPROCESS (2)
		self._teilungHaken = u.SetWinEventHook(0x000A, 0x000B, None, self._teilungHakenFn, 0, 0, 0x0002)
		if not self._teilungHaken:
			log.debugWarning("NVZoom: WinEvent-Haken für die Teilung nicht gesetzt")

	def _teilungHakenWeg(self) -> None:
		if self._teilungHaken:
			ctypes.windll.user32.UnhookWinEvent.argtypes = (ctypes.c_void_p,)
			ctypes.windll.user32.UnhookWinEvent(self._teilungHaken)
		self._teilungHaken = None
		self._teilungHakenFn = None

	def _teilungSetzePos(self, h, x: int, y: int, b: int | None, hoehe: int | None) -> bool:
		"""SetWindowPos ohne Aktivieren und ohne die Stapelfolge zu ändern; b/hoehe None = Größe lassen. Ein hängendes Programm wird nicht angefasst."""
		u = _api()[0]
		if u.IsHungAppWindow(h):
			return False
		flags = _SWP_NOZORDER | _SWP_NOACTIVATE | (_SWP_NOSIZE if b is None else 0)
		return bool(u.SetWindowPos(h, None, int(x), int(y), int(b or 0), int(hoehe or 0), flags))

	def _teilungFensterSetzen(self, h, rest, art: int, entscheid: str) -> None:
		"""Setzt ein Fenster in den Rest: "normal" füllt den Rest (Rahmenausgleich), "dialog" behält die Größe und wird nur hineingeschoben.
		Lässt sich das Fenster nicht anpassen (SetWindowPos scheitert, feste Größe/Mindestgröße), wird es einmal angesagt und an die Kante geschoben."""
		if h in self._teilungNichtAnpassbar:
			return
		fenster, sichtbar = _fensterRect(h), _rahmenRect(h)
		if fenster is None or sichtbar is None:
			return
		lage = self._teilungLagen.get(h)
		if entscheid == "normal" and lage is not None and not lage["dialog"] and h in self._teilungNutzerBewegt:
			entscheid = "dialog"  # vom Nutzer verschoben: nur noch in den Rest schieben, nicht mehr in der Größe ändern
		if entscheid == "dialog":
			if logik.liegtImRest(sichtbar, rest, logik.TEILUNG_TOLERANZ):
				return
			dx, dy = logik.inRestSchieben(sichtbar, rest, art)
			if not (dx or dy):
				return
			neu = self._teilungMerkeLage(h, True) if lage is None else lage
			if neu is None:
				return
			if not self._teilungSetzePos(h, fenster[0] + dx, fenster[1] + dy, None, None):
				self._teilungFehlgeschlagen(h, neu)
				return
			neu["gesetzt"] = _fensterRect(h)
			self._teilungLetztesFenster = (int(h or 0), (dx, dy), "geschoben")
			return
		ausgleich = logik.rahmenAusgleich(fenster, sichtbar)
		ziel = logik.fensterZiel(sichtbar, rest, ausgleich)
		if ziel is None:
			return  # füllt den Rest schon
		neu = self._teilungMerkeLage(h, False) if lage is None else lage
		if neu is None:
			return
		if not self._teilungSetzePos(h, *ziel):
			self._teilungFehlgeschlagen(h, neu)
			return
		fenster2, sichtbar2 = _fensterRect(h), _rahmenRect(h)
		passt = True
		if fenster2 is not None and sichtbar2 is not None:
			dx, dy, passt = logik.fensterNachLage(sichtbar2, rest, art)
			if dx or dy:
				self._teilungSetzePos(h, fenster2[0] + dx, fenster2[1] + dy, None, None)
		neu["gesetzt"] = _fensterRect(h)
		self._teilungLetztesFenster = (int(h or 0), ziel, "passt" if passt else "nicht anpassbar")
		if not passt:
			self._teilungSage(h)

	def _teilungFehlgeschlagen(self, h, lage) -> None:
		"""SetWindowPos scheiterte (z. B. Fehler 5 = Zugriff verweigert bei Admin-Fenstern): merken, einmal ansagen, nicht wiederholen."""
		fehler = ctypes.get_last_error()
		log.info(f"NVZoom: Teilung konnte Fenster {int(h or 0):#x} nicht setzen (Fehler {fehler})")
		self._teilungNichtAnpassbar.add(h)
		if lage.get("gesetzt") is None:
			self._teilungLagen.pop(h, None)  # nichts geändert: nichts zurückzusetzen
		self._teilungLetztesFenster = (int(h or 0), None, f"Fehler {fehler}")
		self._teilungSage(h)

	def _teilungAlleNeuOrdnen(self, rest, art: int) -> None:
		"""Der Rest hat sich geändert (Anteil, Seite): gemerkte Fenster neu in den Rest setzen."""
		u = _api()[0]
		for h in list(self._teilungLagen):
			if not u.IsWindow(h):
				del self._teilungLagen[h]
				continue
			if u.IsIconic(h) or u.IsZoomed(h):
				continue
			try:
				self._teilungFensterSetzen(h, rest, art, "dialog" if self._teilungLagen[h]["dialog"] else "normal")
			except Exception:
				log.debugWarning("NVZoom: Fenster nicht neu geordnet", exc_info=True)

	def _teilungZurueckEins(self, h, lage) -> None:
		"""Stellt die alte Lage eines Fensters wieder her, aber nur, wenn es noch dort liegt, wo wir es hingesetzt haben."""
		u = _api()[0]
		self._teilungStilZurueck(h, lage)
		try:
			if not u.IsWindow(h) or u.IsIconic(h) or u.IsZoomed(h) or lage.get("gesetzt") is None:
				return
			if h in self._teilungNutzerBewegt:
				return  # vom Nutzer verschoben: bleibt, wo er es haben will
			wp = lage["vorher"]
			wp.showCmd = _SW_SHOWNORMAL
			if not u.IsHungAppWindow(h):
				u.SetWindowPlacement(h, ctypes.byref(wp))
				if lage.get("warMaximiert"):  # Apps-Seite: vorher maximiert
					u.ShowWindow(h, 3)  # SW_MAXIMIZE
		except Exception:
			log.debugWarning("NVZoom: Fensterlage nicht zurückgesetzt", exc_info=True)

	def _teilungZurueckWennAus(self) -> None:
		if (self._teilungArt() == 0 and self._appSeite is None) or not self._laeuft():
			self._teilungZurueck()

	def _teilungZurueck(self) -> None:
		"""Teilung aus oder Lupe beendet: alle Fenster in ihre alten Lagen zurück (nur die, die noch dort liegen, wo wir sie hingesetzt haben)."""
		lagen, self._teilungLagen = self._teilungLagen, {}
		for h, lage in lagen.items():
			self._teilungZurueckEins(h, lage)
		self._teilungNutzerBewegt.clear()
		self._teilungHakenWeg()
		self._teilungVordergrund = None
		self._teilungRest = None
		self._teilungRestGesehen = None
		self._teilungAngewandt = None
		self._teilungNichtAnpassbar.clear()
		self._teilungAngesagt.clear()
		if self._appSeite is None and not self._appSeiteStile:
			self._teilungZustandSchreiben()  # nichts mehr zu tun: Wiederherstellungsdatei weg

	def _teilungKandidat(self, bildschirm, erzwingen: bool):
		"""Wurzelfenster, das behandelt werden soll, und was mit ihm geschieht. Vordergrundfenster; ist es ein NVDA-Fenster (zum Beispiel das
		Bedienfenster) und wird erzwungen, das zuletzt benutzte Fremdfenster. Ergebnis (hwnd, "normal" oder "dialog") oder (None, "")."""
		u = _api()[0]
		h = u.GetForegroundWindow()
		root = (u.GetAncestor(h, _GA_ROOT) or h) if h else None
		entscheid = self._teilungEntscheid(root, bildschirm) if root else "nie"
		if entscheid in ("normal", "dialog"):
			return root, entscheid
		if entscheid == "nie" and erzwingen and self._fremdFenster and self._fremdFenster != root:
			frei = self._teilungEntscheid(self._fremdFenster, bildschirm)
			if frei in ("normal", "dialog"):
				return self._fremdFenster, frei
		return None, ""  # Vollbild pausiert, alles andere bleibt unberührt

	def _aktualisiereTeilung(self, erzwingen: bool = False) -> None:
		"""Im Takt neben den Ausnahmen (höchstens alle 250 ms, bei einem Fokus-Merkzeichen nach 50 ms): Fenster im Vordergrund in den Rest setzen; hat sich
		der Rest geändert (Anteil, Seite), gemerkte Fenster neu ordnen. Beim Ziehen der Linie bleibt alles stehen, bis die Maus losgelassen wird."""
		art = self._teilungArt()
		if art == 0 or not self._laeuft():
			return
		jetzt = time.monotonic()
		abstand = jetzt - self._teilungLetzter
		if not erzwingen and abstand < (0.05 if self._teilungMerk else _TEILUNG_ABSTAND_S):
			return
		self._teilungMerk = False
		self._teilungLetzter = jetzt
		try:
			info = self._holeTeilung()
			if info is None or info.zieht or info.art != art:
				return  # Maschine (noch) nicht angedockt, Linie wird gezogen oder die Maschine ist noch nicht auf die neue Seite umgestellt
			rest = self._teilungRestVon(info)
			if rest is None:
				return
			geaendert = rest != self._teilungRest
			if geaendert:
				# Der Explorer teilt den Platz erst nach und nach zu: erst ordnen, wenn der Rest zweimal gleich gelesen wurde
				if not erzwingen and rest != self._teilungRestGesehen:
					self._teilungRestGesehen = rest
					return
				self._teilungRest, self._teilungRestGesehen = rest, None
				self._teilungAlleNeuOrdnen(rest, art)
				if self._teilungAuto:
					self._teilungAlleFensterEinordnen(rest, art, tuple(info.bildschirm))
			bildschirm = tuple(info.bildschirm)
			h, entscheid = self._teilungKandidat(bildschirm, erzwingen)
			if h is None or (h == self._teilungVordergrund and not geaendert):
				return
			self._teilungVordergrund = h
			self._teilungFensterSetzen(h, rest, art, entscheid)
		except Exception:
			if jetzt - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = jetzt
				log.error("NVZoom: Fehler in der Bildschirmteilung", exc_info=True)

	def _pruefeGriff(self) -> None:
		"""Hat die Maus die Trennlinie gezogen (Zähler der Maschine gestiegen)? Dann Anteil speichern, ansagen und die Fenster neu ordnen."""
		if self._teilungArt() == 0 or not self._laeuft():
			return
		jetzt = time.monotonic()
		if jetzt - self._teilungGriffZeit < _GRIFF_ABSTAND_S:
			return
		self._teilungGriffZeit = jetzt
		try:
			info = self._holeTeilung()
			if info is None:
				return
			if self._teilungZaehler is None:
				self._teilungZaehler = int(info.gezogenZaehler)
				return
			if int(info.gezogenZaehler) == self._teilungZaehler or info.zieht:
				return
			self._teilungZaehler = int(info.gezogenZaehler)
			prozent = logik.teilungAnteilAusPromille(info.anteilPromille)
			einst = self._einstellungen
			if self._teilungAuto and self._teilungAutoApp and logik.teilungBegrenze(einst["teilung"]) == 0:
				# automatische Teilung (Befund F): die Breite gilt für diese App, die eigene Teilung des Nutzers behält ihre
				einst["teilungAnteilJeApp"] = logik.anteilJeAppSetzen(list(einst["teilungAnteilJeApp"]), self._teilungAutoApp, prozent)
				ui.message(_anzeige(logik.teilungAnteilText(prozent)))
				self._aktualisiereTeilung(erzwingen=True)
				return
			if logik.teilungAnteilProzent(einst["teilungAnteil"]) != prozent:
				einst["teilungAnteil"] = prozent
				self._teilungAngewandt = (self._teilungArt(), prozent)
			ui.message(_anzeige(logik.teilungAnteilText(prozent)))
			self._aktualisiereTeilung(erzwingen=True)  # Fenster erst jetzt, beim Loslassen, nachrücken lassen
		except Exception:
			log.error("NVZoom: Fehler beim Prüfen der Trennlinie", exc_info=True)

	def _setzeTeilungWert(self, art) -> None:
		"""Teilung einstellen und ansagen (Taste T, Kachel im Bedienfenster)."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._teilungVerfuegbar():
			ui.message(_("Die Teilung braucht eine neuere Lupenmaschine"))
			return
		art = logik.teilungBegrenze(art)
		self._einstellungen["teilung"] = art
		if art and self._appSeite is not None:  # die eigene Teilung des Nutzers gilt: Apps-Seite beenden
			self._appSeiteAus(still=True)
		if self._laeuft():
			self._setzeAnsicht()
		ui.message(_anzeige(logik.teilungAnsage(art)))


	def _teilungAusschalten(self) -> None:
		"""Eine feste Ansicht (Taste Z, Kachel Ansicht) beendet die Teilung; wirkt über den folgenden _setzeAnsicht."""
		if self._teilungArt() > 0:
			self._einstellungen["teilung"] = 0

	def _linieSchieben(self, richtung: str, schritt: int) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._teilungVerfuegbar():
			ui.message(_("Die Teilung braucht eine neuere Lupenmaschine"))
			return
		art = self._teilungArt()
		if art == 0 and self._appSeite is not None:  # Apps-Seite: die Linie zwischen Apps und Lupe, Breite je App
			stand = self._appSeite
			delta = logik.teilungLinienDelta(stand["seiteLupe"], richtung, schritt)
			if delta is None:
				tones.beep(220, 60)
				return
			einst = self._einstellungen
			alt = self._appSeiteAnteil(stand["app"])
			neu = logik.teilungAnteilSchritt(alt, delta)
			if neu == alt:
				tones.beep(220, 60)
			else:
				einst["teilungAnteilJeApp"] = logik.anteilJeAppSetzen(list(einst["teilungAnteilJeApp"]), stand["app"], neu)
				self._appSeiteNeuSetzen()
			ui.message(_anzeige(logik.teilungAnteilText(neu)))
			return
		if art == 0:
			ui.message(_("Die Teilung ist aus. Mit T einschalten."))
			return
		delta = logik.teilungLinienDelta(art, richtung, schritt)
		if delta is None:
			tones.beep(220, 60)  # quer zur Linie
			return
		einst = self._einstellungen
		autoApp = self._teilungAutoApp if self._teilungAuto and logik.teilungBegrenze(einst["teilung"]) == 0 else ""
		jeApp = logik.anteilJeApp(list(einst["teilungAnteilJeApp"]), autoApp) if autoApp else None
		alt = jeApp if jeApp is not None else logik.teilungAnteilProzent(einst["teilungAnteil"])
		neu = logik.teilungAnteilSchritt(alt, delta)
		if neu == alt:
			tones.beep(220, 60)  # am Anschlag (20 oder 80 Prozent)
		else:
			if autoApp:  # automatische Teilung (Befund F): Breite für diese App merken, wie beim Ziehen des Griffs
				einst["teilungAnteilJeApp"] = logik.anteilJeAppSetzen(list(einst["teilungAnteilJeApp"]), autoApp, neu)
			else:
				einst["teilungAnteil"] = neu
			if self._laeuft():
				self._setzeAnsicht()
		ui.message(_anzeige(logik.teilungAnteilText(neu)))

	def _beendeAnsichtUndAusnahmen(self) -> None:
		"""Vor dem Stoppen: Ausnahmen leeren und auf Vollbild zurück (meldet die AppBar ab; lm_stop tut das auch selbst)."""
		self._umwegEnde()
		if self._dll is None:
			return
		try:
			self._appSeiteAus(still=True)  # Apps-Seite: Lupen-Bereich, Reservierung und Fenster zurück
		except Exception:
			log.error("NVZoom: Apps-Seite nicht beendet", exc_info=True)
		self._anfWegAufheben()
		try:
			self._teilungZurueck()  # Fenster in ihre alten Lagen (solange die Teilung noch steht)
			if getattr(self._dll, "teilungVerfuegbar", False):
				self._dll.lm_setzeTeilung(0)
		except Exception:
			log.error("NVZoom: Fensterlagen nicht zurückgesetzt", exc_info=True)
		try:
			if getattr(self._dll, "ausnahmenVerfuegbar", False):
				self._dll.lm_setzeAusnahmen(None, 0)
			if getattr(self._dll, "ansichtVerfuegbar", False):
				self._dll.lm_setzeAnsicht(0, 0.5)
			if getattr(self._dll, "etappeBVerfuegbar", False):  # Übersicht und Einfrieren aus, Mausrad-Haken weg (lm_stop tut das auch selbst)
				self._dll.lm_uebersicht(0)
				self._dll.lm_einfrieren(0)
				self._dll.lm_setzeRadZoom(0)
			self._uebersichtAn = False
			self._eingefroren = False
			if getattr(self._dll, "textNeuVerfuegbar", False):  # Schrift neu zeichnen: Liste leeren, ausschalten
				self._dll.lm_setzeTextNeu(None, 0)
				self._dll.lm_setzeTextNeuAn(0)
				if getattr(self._dll, "textWissenVerfuegbar", False):
					self._dll.lm_setzeTextWissen(0)
				self._tnWissenGesetzt = False
		except Exception:
			log.error("NVZoom: Ausnahmen/Ansicht konnten nicht zurückgesetzt werden", exc_info=True)
		self._letzteAusnahmen = None

	def _setzeGleiten(self) -> None:
		if self._dll is None or not getattr(self._dll, "gleitenVerfuegbar", False):
			return
		self._dll.lm_setzeGleiten(logik.gleitenMs(self._einstellungen["gleitenMs"]))
		self._setzeMausVerfolgung()

	def _mausMitfuehrenEinmalAn(self) -> None:
		"""Rückmeldung 28.10.: "Der Fokus geht nicht immer mit, das muss standardmäßig aktiviert sein." Neuer Standard ist "Maus beim Fokus mitführen" an;
		ältere Einstellungen mit "aus" werden EINMAL umgestellt (danach gilt wieder, was der Nutzer wählt). Nicht im Secure Mode (nichts schreiben)."""
		try:
			if sicher.istSicher():
				return
			einst = config.conf["nvZoom"]
			if not einst["mausMitfuehrenStandard"]:
				einst["mausMitfuehren"] = True
				einst["mausMitfuehrenStandard"] = True
		except Exception:
			log.debugWarning("NVZoom: Maus mitführen nicht umgestellt", exc_info=True)

	def _setzeMausVerfolgung(self) -> None:
		"""Die Ausrichtung gilt auch für die Maus: "zentriert" hält den Zeiger in der Mitte (Bildschirmrand früh sichtbar, wie Windows-Lupe und ZoomText),
		"innerhalb der Kante" schiebt die Ansicht erst, wenn der Zeiger näher als der Rand an ihre Kante kommt."""
		if self._dll is None or not getattr(self._dll, "mausVerfolgungVerfuegbar", False):
			return
		einst = self._einstellungen
		modus = 0 if logik.ausrichtungBegrenze(einst["ausrichtung"]) == 0 else 2
		self._dll.lm_setzeMausVerfolgung(modus, logik.ausrichtungRand(einst["ausrichtungRand"]) / 100.0)

	def _echterOrt(self, obj, ort):
		"""Ort eines NVDA-Objekts in Bildschirmpixeln (logik.ortNachFenster): bei Programmen ohne DPI-Anpassung meldet NVDA manche Objekte halb so groß."""
		try:
			hwnd = int(getattr(obj, "windowHandle", 0) or 0)
			if not ort or not hwnd:
				return ort, False
			import ctypes.wintypes

			r = ctypes.wintypes.RECT()
			if not ctypes.windll.user32.GetWindowRect(hwnd, ctypes.byref(r)):
				return ort, False
			return logik.ortNachFenster(tuple(ort), (r.left, r.top, r.right, r.bottom), _dpiFaktor())
		except Exception:
			return ort, False

	def _aktualisiereFokusRahmen(self) -> None:
		"""Schickt das Rechteck des Fokus-Objekts an die DLL (höchstens alle 50 ms, nur bei Änderung).
		Rahmen aus oder Objekt zu groß (ganzes Dokument): (0, 0, 0, 0) = kein Rahmen."""
		if self._dll is None or not getattr(self._dll, "fokusRahmenVerfuegbar", False):
			return
		ziel = (0, 0, 0, 0)
		if self._einstellungen["fokusRahmen"]:
			jetzt = time.monotonic()
			if self._letzterRahmen is not None and jetzt - self._letzterRahmenZeitpunkt < _RAHMEN_ABSTAND_S:
				return
			self._letzterRahmenZeitpunkt = jetzt
			try:
				obj = api.getFocusObject()
				ort = self._echterOrt(obj, obj.location)[0]
			except Exception:
				ort = None
			werte = LmMesswerte()
			self._dll.lm_holeMesswerte(ctypes.byref(werte))  # Größe des aktuellen Bildschirms (0 = noch unbekannt)
			ziel = logik.rahmenFuerOrt(ort, int(werte.breite), int(werte.hoehe))
		ziel = self._wannFilter("rahmen", ziel)  # Anzeigebedingung: immer / nur bei Bewegung / nur in Ruhe
		if ziel != self._letzterRahmen:
			self._letzterRahmen = ziel
			self._dll.lm_setzeFokusRahmen(*ziel)

	def _setzeZweifarbig(self) -> None:
		if not logik.ZWEIFARBIG_FREIGEGEBEN or self._dll is None or not getattr(self._dll, "zweifarbigVerfuegbar", False):
			return  # zweifarbig ruht: die Maschine bekommt nichts
		paar = logik.farbpaarNachName(str(self._einstellungen["farbpaar"]))
		self._dll.lm_setzeZweifarbig(paar.schrift & 0xFFFFFF, paar.grund & 0xFFFFFF)

	def _setzeMausMitfuehren(self) -> None:
		if self._dll is None or not getattr(self._dll, "mausMitfuehrenVerfuegbar", False):
			return
		self._dll.lm_setzeMausMitfuehren(1 if self._einstellungen["mausMitfuehren"] else 0)

	def _stoppe(self) -> None:
		self._stoppeTimer()
		self._beendeAnsichtUndAusnahmen()
		self._dll.lm_stop()
		self._merkeLaeuft(False)
		ui.message(_("NVZoom aus"))

	# --- Farbverbesserung, Zeigerfarbe, Schreibmarke (Etappe A) ---

	def _farbName(self) -> str:
		"""Name der gewählten Farben (deutsch, für _()), bei zwei Farben und eingefärbt mit der Farbe."""
		einst = self._einstellungen
		return logik.farbName(logik.filterBegrenze(einst["filter"], self._filterStufe()), str(einst["farbpaar"]), str(einst["einfaerbFarbe"]))

	def _dunkleSeiteTakt(self) -> None:
		"""Farbpaare: ist das Fenster oder die Seite vorn schon dunkel? Dann die Farben tauschen."""
		if self._einstellungen["filter"] != logik.FILTER_ZWEI_FARBEN:
			if self._dunkleSeite.ist or self._dunkleSeite._wer:
				self._dunkleSeite.zuruecksetzen()
			return
		try:
			if self._dunkleSeite.takt():
				self._setzeFilter()
		except Exception:
			log.debugWarning("NVZoom: Helligkeit der Seite nicht gelesen", exc_info=True)

	def _setzeFilter(self) -> None:
		"""Farbfilter und Tönung an die Maschine ("Gelb auf Schwarz" = invertiert mit gelber Tönung; zwei Farben und eingefärbt = Verlauf)."""
		einst = self._einstellungen
		filterWert = logik.filterBegrenze(einst["filter"], self._filterStufe())
		farben = logik.verlaufFarben(filterWert, str(einst["farbpaar"]), str(einst["einfaerbFarbe"]))
		if farben is not None:
			if filterWert == logik.FILTER_ZWEI_FARBEN and self._dunkleSeite.ist:
				farben = farben[::-1]  # die Seite ist schon dunkel: ihr Grund soll die Grundfarbe bekommen (28.12.2026)
			self._dll.lm_setzeZweifarbig(*farben)
		self._dll.lm_setzeFilter(logik.filterMaschine(filterWert))
		self._setzeFarbverbesserung()

	def _setzeFarbverbesserung(self) -> None:
		"""Helligkeit, Kontrast, Sättigung und Tönung aus den gespeicherten Stufen an die Maschine."""
		if not self._etappeAVerfuegbar():
			return
		einst = self._einstellungen
		h, k, sat = logik.farbanpassungWerte(einst["helligkeit"], einst["kontrast"], einst["saettigung"])
		self._dll.lm_setzeFarbanpassung(h, k, sat)
		farbe, staerke = logik.toenungZumFilter(logik.filterBegrenze(einst["filter"], self._filterStufe()), str(einst["toenung"]))
		self._dll.lm_setzeToenung(farbe & 0xFFFFFF, staerke)

	def _setzeZeigerFarbe(self) -> None:
		if not self._etappeAVerfuegbar():
			return
		fuellung, rand = logik.zeigerFarbeWerte(str(self._einstellungen["zeigerFarbe"]))
		self._dll.lm_setzeZeigerFarbe(fuellung, rand)

	def _setzeSchreibmarkenAussehen(self) -> None:
		if not self._etappeAVerfuegbar():
			return
		einst = self._einstellungen
		self._dll.lm_setzeSchreibmarkenAussehen(
			logik.schreibmarkeArt(einst["schreibmarkeArt"]),
			logik.fokusFarbeWert(str(einst["markierungFarbe"])) & 0xFFFFFF,
			logik.markierungSchreibmarkeDicke(einst["markierungStaerke"]) * _dpiFaktor(self._dll),
		)

	def _holeSchreibmarkenRechteck(self) -> tuple[int, int, int, int] | None:
		"""Rechteck der Schreibmarke (links, oben, rechts, unten) in Bildschirm-Pixeln; None, wenn es keine echte Schreibmarke gibt
		(kein Textfeld, Objekte ohne eigenen Text, Rechteck nicht bestimmbar)."""
		container = api.getCaretObject()
		if container is None:
			return None
		# Objekte ohne eigenen Text (Schalter usw.) haben nur die Ersatz-TextInfo: kein Textfeld.
		textInfoKlasse = getattr(container, "TextInfo", None)
		if textInfoKlasse is None or issubclass(textInfoKlasse, NVDAObjectTextInfo):
			return None
		try:
			caret = container.makeTextInfo(textInfos.POSITION_CARET)
		except (NotImplementedError, RuntimeError, LookupError, COMError):
			return None
		fehler = (NotImplementedError, RuntimeError, LookupError, COMError, ValueError, AttributeError, TypeError)
		# 0. Excel-Zelle mit AutoVervollständigen ("f" -> "f|elix", Rest markiert): NVDA meldet die Schreibmarke am Anfang der Markierung,
		# Excel zeichnet seinen Strich aber an ihrem Ende - dort, wo man ihn sieht, auch unsere Marke (Alltagsrunde 28.10.)
		if getattr(container, "windowClassName", "") == "EXCEL7":
			try:
				auswahl = container.makeTextInfo(textInfos.POSITION_SELECTION)
				if not auswahl.isCollapsed:
					r = auswahl.boundingRects[-1]
					ergebnis = logik.schreibmarkeAusPunkt((r.left + r.width, r.top), r.height)
					if ergebnis is not None:
						return ergebnis
			except fehler + (IndexError,):
				pass
		# 1. Rechteck der (zusammengeklappten) Schreibmarke selbst
		try:
			rechtecke = caret.boundingRects
			if rechtecke:
				r = rechtecke[0]
				ergebnis = logik.schreibmarkenRechteck((r.left, r.top, r.width, r.height))
				if ergebnis is not None:
					return ergebnis
		except fehler:
			pass
		# 2. Ersatz: Punkt am Anfang plus Höhe der Zeile
		try:
			punkt = caret.pointAtStart
			zeile = caret.copy()
			zeile.expand(textInfos.UNIT_LINE)
			rechtecke = zeile.boundingRects
			hoehe = rechtecke[0].height if rechtecke else 0
			if hoehe <= 0:
				# Klassische Windows-Textfelder (Edit): NVDA liefert die Lage richtig, aber Höhe 0 (am PC gefunden).
				# Dann die Höhe des echten Windows-Textcursors nehmen.
				hoehe = _systemSchreibmarkenHoehe()
			return logik.schreibmarkeAusPunkt((punkt.x, punkt.y), hoehe)
		except fehler:
			pass
		# 3. Ersatz: Windows' eigener Textcursor (Schreibmarke am Textende eines Edit-Felds: NVDA kennt dort keine Lage)
		try:
			r = _systemSchreibmarkenRechteck(getattr(container, "windowHandle", None))
			if r is not None:
				return logik.schreibmarkenRechteck((r[0], r[1], r[2] - r[0], r[3] - r[1]))
		except fehler + (OSError,):
			pass
		return None

	_schreibmarkeAnker = None  # Lesemodus: (Objekt an der Schreibmarke, seine Lage, Rechteck der Schreibmarke oder None, Lage des Dokuments, Zeit der ganzen Frage)

	def _schreibmarkeImLesemodus(self, ganzFragen: bool, jetzt: float) -> tuple[int, int, int, int] | None:
		"""Lesemodus (Browser, PDF): die ganze Frage nach der Schreibmarke baut dreimal ein NVDA-Objekt auf (17 % der Zeit des Hauptfadens beim Scrollen,
		gemessen 26.12.2026). Meldet NVDA kein Ereignis, steht die Schreibmarke noch an derselben Stelle im Text: dann genügt die Lage ihres Objekts (eine
		Frage), und das Rechteck wandert mit. Einmal je Sekunde und bei anderer Größe wird ganz gefragt."""
		anker = self._schreibmarkeAnker
		if anker is not None and not ganzFragen and jetzt - anker[4] < 1.0:
			gueltig, neu = logik.markeMitgewandert(anker[2], anker[1], _objektLage(anker[0]), anker[3])
			if gueltig:
				return neu
		self._schreibmarkeAnker = None
		rechteck = self._holeSchreibmarkenRechteck()
		try:
			container = api.getCaretObject()
			if hasattr(container, "rootNVDAObject"):
				obj = container.makeTextInfo(textInfos.POSITION_CARET).NVDAObjectAtStart
				lage, dokument = _objektLage(obj), _objektLage(container.rootNVDAObject)
				if lage is not None and dokument is not None:
					self._schreibmarkeAnker = (obj, lage, rechteck, dokument, jetzt)
		except Exception:
			pass  # ohne Anker wird eben jedes Mal ganz gefragt
		return rechteck

	_schreibmarkeStand = None  # Bildstand bei der letzten Frage
	_schreibmarkeNeu = True  # NVDA hat seither ein Ereignis gemeldet

	def _aktualisiereSchreibmarke(self, erzwingen: bool = False) -> None:
		"""Schickt das Rechteck der Schreibmarke an die DLL (höchstens alle 100 ms, nur bei Änderung).
		Art "aus" oder keine echte Schreibmarke: (0, 0, 0, 0) = keine."""
		if not self._etappeAVerfuegbar():
			return
		ziel = (0, 0, 0, 0)
		if logik.schreibmarkeArt(self._einstellungen["schreibmarkeArt"]) != 0:
			jetzt = time.monotonic()
			if not erzwingen and self._letzteSchreibmarke is not None and jetzt - self._letzteSchreibmarkenZeit < _SCHREIBMARKE_ABSTAND_S:
				return
			# Die Frage geht in die Anwendung (in Edge ~5 ms, gemessen 24.12.2026: 5-7 % eines Kerns auch in Ruhe). Ohne Ereignis von NVDA und ohne neuen
			# Bildinhalt kann sich die Schreibmarke nicht bewegt haben: dann nur zur Sicherheit einmal je Sekunde fragen.
			nurNachsehen = getattr(self._dll, "lm_holeBildStandNur", None)
			stand = int(nurNachsehen()) if nurNachsehen is not None else None
			if not erzwingen and self._letzteSchreibmarke is not None and stand is not None and stand == self._schreibmarkeStand and not self._schreibmarkeNeu \
				and jetzt - self._letzteSchreibmarkenZeit < 1.0:
				return
			ereignis = self._schreibmarkeNeu
			self._schreibmarkeStand, self._schreibmarkeNeu = stand, False
			self._letzteSchreibmarkenZeit = jetzt
			try:
				rechteck = self._schreibmarkeImLesemodus(erzwingen or ereignis, jetzt)
			except Exception:
				rechteck = None
				if jetzt - self._letzterLog >= _LOG_ABSTAND_S:
					self._letzterLog = jetzt
					log.debugWarning("NVZoom: Schreibmarken-Rechteck konnte nicht bestimmt werden", exc_info=True)
			if rechteck is not None:
				ziel = rechteck
		ziel = self._wannFilter("marke", ziel)  # Anzeigebedingung: immer / nur bei Bewegung / nur in Ruhe
		if erzwingen or ziel != self._letzteSchreibmarke:
			self._letzteSchreibmarke = ziel
			self._dll.lm_setzeSchreibmarke(*ziel)

	# --- Verfolgung ---

	def _starteTimer(self) -> None:
		self._stoppeTimer()
		try:  # interner Teil von NVDA: kann in einer späteren Fassung anders heißen - dann verfolgt NVZoom mit eigenen Mitteln weiter
			from _magnifier.utils.focusManager import FocusManager

			self._focusManager = FocusManager()
		except Exception:
			log.warning("NVZoom: NVDAs Fokus-Verfolgung fehlt, NVZoom nimmt die eigene", exc_info=True)
			self._focusManager = _EigeneVerfolgung(self._holeSchreibmarkenRechteck)
		self._letzteKoordinaten = None
		self._letztesVerfolgtesObjekt = None
		self._letzteLesezeile = None
		self._letzteLesezeitpunkt = 0.0
		self._letzterRahmen = None
		self._letzteSchreibmarke = None
		self._fotoGesendet = ((0, 0, 0, 0),)  # Platzhalter: der erste Durchlauf schickt die Liste (auch leer) sicher
		self._textNeuZuruecksetzen()
		self._timer = wx.Timer()
		self._timer.Bind(wx.EVT_TIMER, self._beiTimer)
		self._timer.Start(_TIMER_MS)
		try:
			mausruhe.an(lambda: self._einstellungen["zoom"])  # NVDAs Abfragen unter der Maus bündeln (Prozessor)
		except Exception:
			log.debugWarning("NVZoom: Mausabfragen nicht gebündelt", exc_info=True)

	def _stoppeTimer(self) -> None:
		try:
			mausruhe.aus()
		except Exception:
			log.debugWarning("NVZoom: Mausabfragen nicht zurückgestellt", exc_info=True)
		if self._timer is not None:
			if self._timer.IsRunning():
				self._timer.Stop()
			self._timer = None
		self._focusManager = None

	def _setzeTakt(self, ms: int) -> None:
		if self._timer is not None and self._timer.GetInterval() != ms:
			self._timer.Start(ms)

	def _wecke(self) -> None:
		"""Nach einem NVDA-Ereignis sofort nachsehen und wieder schnell takten."""
		self._ruheSeit = None
		self._schreibmarkeNeu = True
		self._tnDraengt = True  # Schrift neu zeichnen: bald neu lesen
		self._fokusNeu = True  # Fokus-/Schreibmarkenposition beim nächsten Takt neu abfragen
		if getattr(self, "_weckZeit", None) is None:
			self._weckZeit = time.monotonic()  # Verzug Ereignis -> Lupe nachgeführt (Protokoll "verzugMs"; das erste Ereignis zählt)
		if self._timer is not None:
			self._setzeTakt(_TIMER_MS)
			# 14.12.2026: gleich nach dem Ereignis nachführen statt beim nächsten Takt (bis zu 20 ms später). wx.CallAfter läuft, wenn NVDA mit
			# dem Ereignis fertig ist (Sprache zuerst); mehrere Ereignisse hintereinander ergeben nur einen Durchlauf. Gegenprobe: _VERFOLGUNG_SOFORT = False.
			if self._VERFOLGUNG_SOFORT and not getattr(self, "_sofortGeplant", False):
				self._sofortGeplant = True
				wx.CallAfter(self._sofortNachfuehren)

	_VERFOLGUNG_SOFORT = True

	def _sofortNachfuehren(self) -> None:
		self._sofortGeplant = False
		if self._timer is None:
			return
		try:
			self._beiTimer(None)
		except Exception:
			log.debugWarning("NVZoom: sofortiges Nachführen fehlgeschlagen", exc_info=True)
			wx.CallAfter(self._beiTimer, None)

	def event_gainFocus(self, obj, nextHandler) -> None:
		self._scrollStopp(leise=True)  # Fokuswechsel hält das stetige Scrollen an
		self._teilungMerk = True  # Teilung: beim nächsten Takt das Fenster im Vordergrund ansehen
		self._wecke()
		self._merkeFremdProgramm(obj)
		self._kontextBeiFokus(obj)  # Kontextansicht: vormerken, bewertet wird gleich danach (kontext.py)
		nextHandler()

	def _merkeFremdProgramm(self, obj) -> None:
		"""Letztes Programm außerhalb von NVDA (für Vorlesen und App ausnehmen aus dem Bedienfenster)."""
		try:
			if obj.processID == os.getpid():
				return
			import winUser

			self._fremdFenster = winUser.getAncestor(obj.windowHandle, 2) or obj.windowHandle  # 2 = GA_ROOT
			self._fremdApp = _prozessNameVonPid(obj.processID)
			self._fremdAppModul = getattr(getattr(obj, "appModule", None), "appName", "") or ""
		except Exception:
			log.debugWarning("NVZoom: Programm im Vordergrund nicht gemerkt", exc_info=True)

	def event_becomeNavigatorObject(self, obj, nextHandler, isFocus=False) -> None:
		self._wecke()  # Objektnavigation: die Lupe folgt dem Navigator
		nextHandler()

	def event_caret(self, obj, nextHandler) -> None:
		self._wecke()
		self._kontextBeiCaret(obj)  # Kontextansicht: Word-Kommentar an der Schreibmarke (kontext.py)
		nextHandler()

	def _beiTimer(self, evt: wx.TimerEvent | None) -> None:
		vorher = (self._letzteKoordinaten, self._letzteLesezeile, self._letzterRahmen, self._letzteSchreibmarke)
		try:
			self._beiTimerInnen()
		finally:
			# Leerlauf sparen: ändert sich nichts, fragt das Add-on nur noch alle 100 ms statt alle 20 ms.
			# Die Maus verfolgt die Maschine selbst (ohne Python), Fokus- und Schreibmarken-Ereignisse wecken sofort.
			jetzt = time.monotonic()
			if self._tnGenerator is not None or getattr(self, "_tnWartet", False) or self._anfZieht or (self._umweg is not None and self._umweg.aktiv) or (self._letzteKoordinaten, self._letzteLesezeile, self._letzterRahmen, self._letzteSchreibmarke) != vorher:  # (Sammeln läuft: schnell weitertakten)
				self._ruheSeit = None
				self._setzeTakt(_TIMER_MS)
			elif self._ruheSeit is None:
				self._ruheSeit = jetzt
			elif jetzt - self._ruheSeit > _RUHE_NACH_S:
				self._setzeTakt(_TIMER_RUHE_MS)

	_neustarts = ()  # Zeiten der letzten Neustarts nach einem Ausfall

	def _lupeWeg(self) -> None:
		"""Die Maschine ist von selbst zu Ende gegangen (Grafikfehler, Speicher voll), obwohl die Lupe an sein soll: neu starten, höchstens dreimal je Minute;
		sonst deutlich sagen, dass sie aus ist (bis 0.2.36 verschwand die Vergrößerung ohne ein Wort)."""
		werte = LmMesswerte()
		self._dll.lm_holeMesswerte(ctypes.byref(werte))
		jetzt = time.monotonic()
		self._neustarts = tuple(t for t in self._neustarts if jetzt - t < 60.0)
		fehler = f"0x{int(werte.fehler) & 0xFFFFFFFF:08X}"
		if len(self._neustarts) < 3:
			self._neustarts += (jetzt,)
			ergebnis = self._dll.lm_start(float(self._einstellungen["zoom"]))
			log.warning(f"NVZoom: Lupe war von selbst zu Ende (Fehler {fehler}), Neustart {len(self._neustarts)}: 0x{ergebnis & 0xFFFFFFFF:08X}")
			if ergebnis == 0:
				self._nurGesendet = None
				self._setzeNurBildschirm()
				self._wendeEinstellungenAn(zoomSetzen=False)
				self._setzeUebersichtUndEinfrieren()
				self._starteTimer()
			return  # nicht gelungen: der nächste Takt versucht es noch einmal
		log.error(f"NVZoom: Lupe endet immer wieder von selbst (Fehler {fehler}), bleibt aus")
		self._neustarts = ()
		self._stoppeTimer()
		self._beendeAnsichtUndAusnahmen()
		self._dll.lm_stop()
		ui.message(_("NVZoom wurde wegen eines Grafikfehlers beendet. Bitte NVZoom wieder einschalten."))

	def _beiTimerInnen(self) -> None:
		try:
			if self._focusManager is None:
				return
			if not self._laeuft():
				self._lupeWeg()
				return
			self._aktualisiereLesezeile()
			self._aktualisiereFokusRahmen()
			self._aktualisiereSchreibmarke()
			self._dunkleSeiteTakt()
			self._startUmwegTakt()  # 0.2.34: NVDA ohne Installation - Startmenü & Co. mit der Windows-Vergrößerung (fängt seine Fehler selbst ab)
			self._aktualisiereAusnahmen()
			self._aktualisiereFotoRechtecke()  # Bildrechtecke aus NVDA für "smart invertiert" (fängt seine Fehler selbst ab)
			self._pruefeNurBildschirm()  # Vergrößern auf: Bildschirm abgesteckt oder umgestellt? (alle 2 s; fängt seine Fehler selbst ab)
			self._pruefeAutoTeilung()  # Befund F: Teilung von selbst bei sichtbarer nicht vergrößerter App (fängt seine Fehler selbst ab)
			self._aktualisiereTeilung()  # Bildschirmteilung: Fenster im Vordergrund in den Rest setzen (fängt seine Fehler selbst ab)
			self._pruefeGriff()  # Trennlinie mit der Maus gezogen? Anteil speichern
			self._pruefeAnfasser()  # Apps-Seite (Tafelkamera): Knopf gezogen, weggeschoben, Lasche geklickt? (fängt seine Fehler selbst ab)
			self._aktualisiereTextNeu()  # Schrift neu zeichnen (xFont-Prinzip); fängt seine Fehler selbst ab
			self._pruefeRadZoom()  # Etappe B: Zoomänderung durch das Mausrad erkennen, speichern, ansagen
			self._einfrierTakt()  # Einfrieransichten: wandern mit, wenn sich die Ansichtsart ändert (fängt seine Fehler selbst ab)
			self._kontextTakt()  # Kontextansicht: Rechteck nachführen (fängt seine Fehler selbst ab)
			# Die Fokus-/Schreibmarkenposition abzufragen kostet Aufrufe in die Anwendung (gemessen ~4 ms je Takt, 3,5 % eines Kerns bei ruhendem Bild).
			# Darum nur nach einem Fokus-, Schreibmarken- oder Navigator-Ereignis - und zur Sicherheit spätestens jede Sekunde.
			jetzt = time.monotonic()
			if not getattr(self, "_fokusNeu", True) and jetzt - getattr(self, "_fokusZuletzt", 0.0) < _FOKUS_SPAETESTENS_S:
				return
			ausEreignis = bool(getattr(self, "_fokusNeu", True))
			self._fokusNeu = False
			self._fokusZuletzt = jetzt
			weck, self._weckZeit = getattr(self, "_weckZeit", None), None
			if self._scrollAktiv:  # beim stetigen Scrollen führt das Scrollen, nicht der Fokus
				return
			koordinaten = self._focusManager.getCurrentFocusCoordinates()
			if getattr(self._focusManager.getLastFocusType(), "name", "") == "MOUSE":
				return
			punkt = (int(koordinaten.x), int(koordinaten.y))
			try:
				ort = api.getFocusObject().location
			except Exception:
				ort = None
			nvdaPunkt = punkt
			fokusObjekt = api.getFocusObject()
			# Programm ohne DPI-Anpassung: Ort (und ein daraus berechneter Punkt) in logischen Punkten -> auf Bildschirmpixel hochrechnen
			logischerOrt = ort
			ort, umgerechnet = self._echterOrt(fokusObjekt, ort)
			if umgerechnet and logischerOrt and not logik.punktImObjekt(punkt, tuple(ort)) and logik.punktImObjekt(punkt, tuple(logischerOrt), 0):
				f = ort[2] / max(1, logischerOrt[2])
				punkt = (int(round(punkt[0] * f)), int(round(punkt[1] * f)))
				nvdaPunkt = punkt
			# Lesemodus (Browser, PDF): der Fokus bleibt auf dem zuletzt erreichten Link, während die Lesemodus-Schreibmarke (H, Pfeile, Bild ab)
			# im Dokument weiterwandert - geprüft wird dann gegen das ganze Dokument, sonst bliebe die Lupe auf dem Link stehen.
			ti = getattr(fokusObjekt, "treeInterceptor", None)
			if ti is not None and not getattr(ti, "passThrough", True):
				try:
					ort = ti.rootNVDAObject.location or ort
				except Exception:
					pass
			if not self._verfolgungErlaubt(fokusObjekt):  # Menüs/Steuerelemente/Text einzeln abschaltbar
				return
			startmenue = self._startmenueOrt(fokusObjekt, ort)
			if startmenue is False:  # Startmenü gleitet noch herein: Ansicht bleibt, gleich noch einmal fragen
				return
			if startmenue is not None:
				ort = startmenue
				punkt = nvdaPunkt = logik.startmenuePunkt(ort)
			istEcke = bool(ort) and nvdaPunkt == (ort[0], ort[1])
			protokoll = self._verfolgungsProtokoll
			eintrag = {"t": round(jetzt, 3), "punkt": nvdaPunkt, "ort": tuple(ort) if ort else None, "ereignis": ausEreignis,
				"verzugMs": round((jetzt - weck) * 1000.0, 1) if (ausEreignis and weck is not None) else None,
				"objekt": type(fokusObjekt).__name__[:60] if fokusObjekt is not None else None}
			protokoll.append(eintrag)
			del protokoll[:-40]
			if ort and logik.eckeStattSchreibmarke(punkt, tuple(ort)):
				# NVDA kennt nur die Ecke des Dokuments (Word direkt nach dem Öffnen): die Schreibmarke selbst fragen (Befund B, 09.11.)
				try:
					marke = self._holeSchreibmarkenRechteck()
				except Exception:
					marke = None
				statt = logik.schreibmarkeStattEcke(punkt, tuple(ort), marke)
				if statt is not None:
					punkt = nvdaPunkt = statt  # wie ein Punkt von NVDA: die Maus wird nicht mitgeführt (sie würde den Text verdecken)
					istEcke = False
					eintrag["schreibmarke"] = statt
			if ort:
				# Schreibmarke aus dem sichtbaren Teil geblättert (Punkt außerhalb oder genau die Ecke desselben großen Objekts): Ansicht bleibt, wo sie ist
				if not logik.punktImObjekt(punkt, tuple(ort)):
					eintrag["ergebnis"] = "Punkt außerhalb des Objekts: bleibt"
					return
				if fokusObjekt is self._letztesVerfolgtesObjekt and logik.eckeStattSchreibmarke(punkt, tuple(ort)):
					eintrag["ergebnis"] = "Ecke desselben Objekts: bleibt"
					return
				punkt = logik.mitteStattEcke(punkt, tuple(ort))
			eintrag["ziel"] = punkt
			self._letztesVerfolgtesObjekt = fokusObjekt
			# Schreibmarke (NVDA nennt ihren Punkt, nicht die Ecke eines Objekts): eigener ruhiger Bereich in der Mitte
			rand = self._verfolgungsRand(punkt == nvdaPunkt and not istEcke)
			if rand is not None:
				# Innerhalb der Kante: die Ansicht bleibt stehen, bis der Punkt (oder das Objekt) in den Rand kommt
				if punkt != self._letzteKoordinaten or ausEreignis:
					self._letzteKoordinaten = punkt
					neu = self._kanteNeueMitte(punkt, tuple(ort) if ort else None, istEcke, rand)
					if neu != "unbekannt" and punkt == nvdaPunkt:
						neu = self._schreibmarkeGanzZeigen(punkt, neu, eintrag)  # große Schreibmarke: Unterkante an den unteren Rand
					if neu is None:
						return
					if neu != "unbekannt":
						if getattr(self._dll, "mausMitfuehrenVerfuegbar", False):
							self._dll.lm_setzeMausMitfuehren(1 if (bool(self._einstellungen["mausMitfuehren"]) and punkt != nvdaPunkt) else 0)
						self._dll.lm_setzeFokus(neu[0], neu[1])
						eintrag["ergebnis"] = f"Kante: Mitte {neu}"
						return
					# Ausschnitt nicht lesbar: wie "zentriert" weitermachen
				else:
					return
			if punkt != self._letzteKoordinaten:
				self._letzteKoordinaten = punkt
				# Maus nur zu Objekten (Schalter, Listeneintrag) mitnehmen, nicht zur Schreibmarke:
				# dort würde der große Textzeiger genau den Text verdecken, den man gerade liest.
				if getattr(self._dll, "mausMitfuehrenVerfuegbar", False):
					zuObjekt = bool(self._einstellungen["mausMitfuehren"]) and punkt != nvdaPunkt
					self._dll.lm_setzeMausMitfuehren(1 if zuObjekt else 0)
				ziel = punkt
				if punkt == nvdaPunkt:  # Schreibmarke (nicht Objektmitte): große Schreibmarke mit der Unterkante an den unteren Rand
					ziel = self._schreibmarkeGanzZeigen(punkt, punkt, eintrag) or punkt
				self._dll.lm_setzeFokus(ziel[0], ziel[1])
				eintrag["ergebnis"] = f"gesetzt {ziel}"
		except Exception:
			jetzt = time.monotonic()
			if jetzt - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = jetzt
				log.error("NVZoom: Fehler bei der Fokus-Verfolgung", exc_info=True)

	def _startmenueOrt(self, obj, ort):
		"""Startmenü und Windows-Suche: meldet das Fokus-Objekt keinen brauchbaren Ort (Menü beim Melden noch in Bewegung, siehe logik.startmenueOrtBrauchbar),
		wird Windows nach dem Feld gefragt, das JETZT den Fokus hat. Rückgabe: None = nichts zu tun, False = noch kein Ort (nicht bewegen), sonst der Ort."""
		app = (getattr(getattr(obj, "appModule", None), "appName", "") or "").lower()
		if app not in logik.STARTMENUE_APPS or logik.startmenueOrtBrauchbar(ort):
			self._startmenueSeit = None
			return None
		jetzt = time.monotonic()
		if getattr(self, "_startmenueSeit", None) is None:
			self._startmenueSeit = jetzt
		if jetzt - self._startmenueSeit < 2.0:
			self._fokusNeu = True  # die ersten 2 s in jedem Takt nachsehen (das Menü bewegt sich noch), danach reicht der Sekundentakt
		try:
			frisch = api.getDesktopObject().objectWithFocus()
			neu = frisch.location if frisch is not None else None
		except Exception:
			log.debugWarning("NVZoom: Suchfeld im Startmenü nicht gefunden", exc_info=True)
			return False
		if logik.startmenueOrtBrauchbar(neu):
			return tuple(neu)
		try:
			import ctypes
			from ctypes import wintypes

			user32 = ctypes.WinDLL("user32")
			user32.GetForegroundWindow.restype = wintypes.HWND
			hwnd = user32.GetForegroundWindow()
			r = wintypes.RECT()
			if not hwnd or not user32.GetWindowRect(wintypes.HWND(hwnd), ctypes.byref(r)):
				return False
			dpi = user32.GetDpiForWindow(wintypes.HWND(hwnd))
			ort = logik.startmenueFeldImFenster((r.left, r.top, r.right, r.bottom), dpi, user32.GetSystemMetrics(1))
		except Exception:
			log.debugWarning("NVZoom: Fenster des Startmenüs nicht lesbar", exc_info=True)
			return False
		return ort if ort is not None else False

	def _schreibmarkeGanzZeigen(self, punkt, mitte, eintrag=None):
		"""Rückmeldung 29.11.: bei großer Vergrößerung soll die Unterkante der Schreibmarke am unteren Bildschirmrand stehen (vorher: Oberkante in der Mitte -
		sehr große Buchstaben ragten unten hinaus). mitte: geplante Mitte der Ansicht (Kante: None = Ansicht bleibt). Rückgabe: (neue) Mitte bzw. None."""
		try:
			marke = self._holeSchreibmarkenRechteck()
			if not marke:
				return mitte
			l, o, r, u = marke
			if not (l - 48 <= punkt[0] <= r + 48 and o - 48 <= punkt[1] <= u + 48):  # gehört nicht zum gemeldeten Punkt
				return mitte
			ausschnitt = self._holeAusschnitt()
			if ausschnitt is None:
				return mitte
			al, ao, ar, au = ausschnitt
			cx, cy = mitte if mitte is not None else ((al + ar) // 2, (ao + au) // 2)
			y = logik.schreibmarkeGanzSichtbar(cy, marke, au - ao)
			if eintrag is not None:
				eintrag["schreibmarke"] = tuple(marke)
			if mitte is None and abs(y - cy) <= 1:
				return None  # Kante: nichts zu tun
			return (int(cx), int(y))
		except Exception:
			log.debugWarning("NVZoom: Schreibmarke nicht ganz zeigbar", exc_info=True)
			return mitte

	# --- Lesezeile ---

	def _setzeLeiste(self) -> None:
		"""Lesezeile als Leiste am Bildschirmrand: an, solange die Lesezeile an ist; Kante unten/oben. Mit alter DLL bleibt die Überlagerung (nichts zu tun)."""
		if self._dll is None or not getattr(self._dll, "leisteVerfuegbar", False):
			return
		einst = self._einstellungen
		self._dll.lm_setzeLeiste(1 if einst["lesezeile"] else 0, logik.lesezeileKanteBegrenze(einst["lesezeileKante"]))

	def _setzeLesezeilenAussehen(self) -> None:
		if not self._lesezeileVerfuegbar():
			return
		einst = self._einstellungen
		paar = logik.farbpaarNachName(str(einst["lesezeileFarbpaar"]))
		self._dll.lm_setzeLesezeilenAussehen(
			float(einst["lesezeileHoehe"]),
			0.0,
			paar.schrift & 0xFFFFFF,
			paar.grund & 0xFFFFFF,
			paar.marke & 0xFFFFFF,
			str(einst["lesezeileSchrift"]),
		)
		self._letzteLesezeile = None

	@staticmethod
	def _bereinige(text: str, markeAnfang: int, markeLaenge: int) -> tuple[str, int, int]:
		"""Zeilenumbrüche zu Leerzeichen, Ränder kürzen; die Markierung wandert mit."""
		for zeichen in ("\r", "\n", "\t", "\x00"):
			text = text.replace(zeichen, " ")
		if markeAnfang >= 0 and markeLaenge > 0:
			ende = markeAnfang + markeLaenge
			vorn = len(text) - len(text.lstrip())
			text = text.strip()
			markeAnfang = max(0, markeAnfang - vorn)
			ende = min(ende - vorn, len(text))
			markeLaenge = ende - markeAnfang
		else:
			text = text.strip()
		if len(text) > _LESEZEILE_MAX_ZEICHEN:
			text = text[:_LESEZEILE_MAX_ZEICHEN]
			if markeAnfang + markeLaenge > len(text):
				markeAnfang = -1
		if markeAnfang < 0 or markeLaenge <= 0 or markeAnfang >= len(text):
			return text, -1, 0
		return text, markeAnfang, markeLaenge

	def _holeSchreibmarkenZeile(self) -> tuple[str, int, int] | None:
		"""Zeile an der Schreibmarke samt Wort-Markierung; None, wenn es keine Schreibmarke gibt."""
		container = api.getCaretObject()
		if container is None:
			return None
		# Objekte ohne eigenen Text (Schalter usw.) haben nur die Ersatz-TextInfo: kein Textfeld.
		textInfoKlasse = getattr(container, "TextInfo", None)
		if textInfoKlasse is None or issubclass(textInfoKlasse, NVDAObjectTextInfo):
			return None
		try:
			caret = container.makeTextInfo(textInfos.POSITION_CARET)
		except (NotImplementedError, RuntimeError, LookupError, COMError):
			return None
		zeile = caret.copy()
		zeile.expand(textInfos.UNIT_LINE)
		roh = zeile.text or ""
		anfang = -1
		laenge = 0
		try:
			for zurueck in (0, 1):
				# Schreibmarke am Zeilen-/Textende (beim Tippen der Normalfall) steht hinter dem letzten Wort: dann dieses Wort markieren,
				# sonst bleibt die Leiste am Zeilenanfang stehen und die Schreibmarke ist nicht zu sehen (Volltest 27.10.)
				wort = caret.copy()
				if zurueck and wort.move(textInfos.UNIT_CHARACTER, -1) == 0:
					break
				wort.expand(textInfos.UNIT_WORD)
				bis = zeile.copy()
				bis.setEndPoint(wort, "endToStart")  # Zeilenanfang bis Wortanfang
				anfang = len(bis.text or "")
				if anfang > len(roh):
					anfang = -1
					break
				laenge = len((wort.text or "").rstrip())
				if laenge > 0:
					break
				anfang = -1
		except (NotImplementedError, RuntimeError, LookupError, COMError, ValueError):
			anfang = -1
			laenge = 0
		return self._bereinige(roh, anfang, laenge)

	def _holeObjektText(self) -> tuple[str, int, int]:
		"""Name und Rolle des Fokus-Objekts, z. B. "Speichern, Schalter"."""
		obj = api.getFocusObject()
		name = (obj.name or "").strip()
		rolle = obj.roleText or ""
		if not rolle:
			try:
				rolle = obj.role.displayString
			except (AttributeError, KeyError):
				rolle = ""
		teile = [t for t in (name, rolle) if t]
		return self._bereinige(", ".join(teile), -1, 0)

	def _aktualisiereLesezeile(self) -> None:
		"""Bestimmt höchstens alle 100 ms den Lesezeilen-Text und schickt Änderungen an die DLL."""
		if not self._lesezeileVerfuegbar() or not self._einstellungen["lesezeile"]:
			return
		jetzt = time.monotonic()
		if jetzt - self._letzteLesezeitpunkt < _LESEZEILE_ABSTAND_S:
			return
		self._letzteLesezeitpunkt = jetzt
		fehler = (NotImplementedError, RuntimeError, LookupError, COMError, ValueError, AttributeError)
		try:
			try:
				ergebnis = self._holeSchreibmarkenZeile()
			except fehler:
				ergebnis = None
			if ergebnis is None:
				ergebnis = self._holeObjektText()
		except fehler:
			if jetzt - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = jetzt
				log.debugWarning("NVZoom: Lesezeilen-Text konnte nicht bestimmt werden", exc_info=True)
			return
		if ergebnis != self._letzteLesezeile:
			self._letzteLesezeile = ergebnis
			self._dll.lm_setzeLesezeile(ergebnis[0], ergebnis[1], ergebnis[2])

	# --- Skripte ---

	@script(
		description=_("NVZoom an- oder ausschalten"),
		category=_CATEGORY,
		gestures=logik.DIREKT["lupeUmschalten"],
	)
	def script_lupeUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if self._laeuft():
			self._stoppe()
		else:
			self._starte()

	@script(
		description=_("NVZoom: Vergrößerung erhöhen"),
		category=_CATEGORY,
		gestures=logik.DIREKT["zoomHoeher"],
	)
	def script_zoomHoeher(self, gesture) -> None:
		self._aendereZoom(True)  # Stufen nach Einstellung "Zoomschritte" (komfort.py)

	@script(
		description=_("NVZoom: Vergrößerung verringern"),
		category=_CATEGORY,
		gestures=logik.DIREKT["zoomNiedriger"],
	)
	def script_zoomNiedriger(self, gesture) -> None:
		self._aendereZoom(False)

	@script(
		description=_("NVZoom: nächster Farbfilter"),
		category=_CATEGORY,
	)
	def script_naechsterFilter(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		smart = self._filterStufe()
		neu = logik.naechsterFilter(einst["filter"], smart)
		einst["filter"] = neu
		if self._laeuft():
			self._setzeFilter()
		ui.message(_(self._farbName()))

	@script(
		description=_("NVZoom: Zeigergröße wechseln"),
		category=_CATEGORY,
	)
	def script_zeigerGroesse(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		aktuell = float(einst["zeigerGroesse"])
		neu = logik.naechsteZeigerGroesse(aktuell)
		einst["zeigerGroesse"] = neu
		if self._laeuft():
			self._dll.lm_setzeZeigerGroesse(neu)
		if neu == 0.0:
			ui.message(_("Eigener Zeiger aus"))
		else:
			ui.message(_("Zeiger {faktor}-fach").format(faktor=_zahl(neu).replace(_dezimal() + "0", "")))

	@script(
		description=_("NVZoom: Maus beim Fokus mitführen an- oder ausschalten"),
		category=_CATEGORY,
	)
	def script_mausMitfuehrenUmschalten(self, gesture) -> None:
		einst = self._einstellungen
		an = not bool(einst["mausMitfuehren"])
		einst["mausMitfuehren"] = an
		if self._laeuft():
			self._setzeMausMitfuehren()
		ui.message(_("Maus mitführen an") if an else _("Maus mitführen aus"))

	@script(
		description=_("NVZoom: Fette Schrift an- oder ausschalten"),
		category=_CATEGORY,
	)
	def script_fetteSchriftUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		an = not bool(einst["fetteSchrift"])
		einst["fetteSchrift"] = an
		self._setzeFetteSchrift()
		if an and int(einst["glaettung"]) != 3:
			ui.message(_("Fette Schrift an, wirkt nur bei der Glättung Scharf"))
			return
		ui.message(_("Fette Schrift an") if an else _("Fette Schrift aus"))

	@script(
		description=_("NVZoom: Fokus-Rahmen an- oder ausschalten"),
		category=_CATEGORY,
	)
	def script_fokusRahmenUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not getattr(self._dll, "fokusRahmenVerfuegbar", False):
			ui.message(_("Der Fokus-Rahmen fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		an = not bool(einst["fokusRahmen"])
		einst["fokusRahmen"] = an
		if self._laeuft():
			self._letzterRahmen = None
			self._aktualisiereFokusRahmen()
		ui.message(_("Fokus-Rahmen an") if an else _("Fokus-Rahmen aus"))

	@script(
		description=_("NVZoom: Programm im Vordergrund weiterschalten: vergrößert, links nur jetzt, links immer"),
		category=_CATEGORY,
	)
	def script_ausnahmeUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not getattr(self._dll, "ausnahmenVerfuegbar", False):
			ui.message(_("Ausnahmen fehlen in dieser Lupenmaschine"))
			return
		try:
			name = _vordergrundProzessName()
		except Exception:
			log.error("NVZoom: Vordergrund-App nicht bestimmbar", exc_info=True)
			name = ""
		self._schalteAusnahmeFuer(name)

	def _schalteAusnahmeFuer(self, name: str) -> None:
		"""Taste A: das Programm im Vordergrund eine Stufe weiter (ja -> jetzt nicht -> nie -> ja), wie ein Klick im Reiter "Programme"."""
		self._setzeVergroessern(name)

	# --- Reiter "Programme" (28.11.2026): vergrößern ja / jetzt nicht / nie, eigene Einstellungen je Programm ---

	def _nichtVergroessert(self) -> list[str]:
		"""Alle Programme, die gerade nicht vergrößert werden: gespeichert "nie" (ausnahmen) und "jetzt nicht" (nur im Arbeitsspeicher)."""
		return logik.nichtVergroessert(list(self._einstellungen["ausnahmen"]), getattr(self, "_jetztNicht", []))

	def _vergroessernZustand(self, name: str) -> int:
		return logik.vergroessernZustand(name, list(self._einstellungen["ausnahmen"]), getattr(self, "_jetztNicht", []))

	def _setzeVergroessern(self, name: str, zustand: int | None = None) -> bool:
		"""Setzt den Zustand eines Programms (None = eine Stufe weiter), wendet ihn sofort an und sagt ihn an. "nie" wird gleich gespeichert.
		True, wenn sich etwas geändert hat."""
		if self._dll is not None and not getattr(self._dll, "ausnahmenVerfuegbar", False):
			ui.message(_("Ausnahmen fehlen in dieser Lupenmaschine"))
			return False
		n = logik.prozessName(name)
		if not n:
			ui.message(_("Die App im Vordergrund ist nicht bekannt"))
			return False
		if n in logik.NIE_AUSNEHMEN:
			ui.message(_("NVDA selbst wird immer vergrößert"))
			return False
		einst = self._einstellungen
		alt = self._vergroessernZustand(n)
		if zustand is None:
			zustand = logik.naechsterVergroessernZustand(alt)
		nie, jetzt, ok = logik.setzeVergroessern(n, zustand, list(einst["ausnahmen"]), self._jetztNicht)
		if not ok:
			ui.message(_("Es können höchstens {anzahl} Programme nicht vergrößert werden").format(anzahl=logik.AUSNAHMEN_MAX))
			return False
		if zustand != logik.VERGROESSERN_JA:
			einst["teilungAutomatisch"] = True  # 28.11.: ein Programm links haben wollen heißt Bildschirm teilen
		if not logik.nichtVergroessert(nie, jetzt):
			self._teilenErzwungen = False
		nieAlt = logik.bereinigeAusnahmen(list(einst["ausnahmen"]))
		self._jetztNicht = jetzt
		if nie != nieAlt:
			einst["ausnahmen"] = nie
			if sicher.darfSchreiben():
				try:
					config.conf.save()
				except Exception:
					log.debugWarning("NVZoom: Liste der nicht vergrößerten Programme nicht gespeichert", exc_info=True)
		if self._laeuft():
			self._aktualisiereAusnahmen(erzwingen=True)
		self._teilungAutoZuletzt = 0.0  # Apps-Seite gleich nachsehen, nicht erst im nächsten halben Sekundentakt
		ui.message(_("{name}: vergrößern {zustand}").format(name=logik.appVonProzess(n), zustand=_(logik.VERGROESSERN_NAMEN[zustand])))
		return zustand != alt

	def _programmZeilen(self) -> list:
		"""Die Zeilen für den Reiter "Programme" (logik.programmZeilen mit den laufenden Programmen und den NVZoom-Programmprofilen)."""
		try:
			eigene = [p for _n, p in programme.listeProgrammProfile(config.conf)]
		except Exception:
			eigene = []
		return logik.programmZeilen(_laufendeApps(), list(self._einstellungen["ausnahmen"]), self._jetztNicht, eigene)

	def _letztesProgramm(self) -> str:
		"""Prozessname (klein) des zuletzt benutzten fremden Programms (nicht NVDA/NVZoom), "" wenn keins bekannt.
		Für die Kachel "Eigene Einstellungen" im Reiter Werkzeuge: sie gehört zum Programm, in dem man zuletzt war."""
		h = self._fremdFenster
		if not h:
			return ""
		try:
			u, k, d, enumProc, wintypes = _api()
			pid = wintypes.DWORD(0)
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
			return _prozessNameVonPid(int(pid.value)) if pid.value else ""
		except Exception:
			return ""

	def _eigeneApp(self) -> str:
		"""Programm, für das die Kachel "Eigene Einstellungen" gilt, "" wenn keins. Zuerst NVDAs Name des Programms: Windows-Apps laufen alle in Fenstern von
		applicationframehost.exe, der Auslöser des Profils hört aber auf den Namen der App (systemsettings) - unter dem Fensternamen wirkte das Profil nie."""
		app = programme.bereinigeAppName(getattr(self, "_fremdAppModul", "") or logik.appVonProzess(self._letztesProgramm() or ""))
		return "" if app == "nvda" else app

	def _eigeneFuerLetztesAn(self) -> bool:
		"""Hat das zuletzt benutzte Programm eigene NVZoom-Einstellungen (NVDA-Profil)?"""
		app = self._eigeneApp()
		if not app:
			return False
		try:
			return programme.profilName(app) in list(config.conf.listProfiles())
		except Exception:
			return False

	def _eigeneFuerLetztesUmschalten(self, eltern=None) -> None:
		"""Kachel "Eigene Einstellungen" (Reiter Werkzeuge): eigene Einstellungen des zuletzt benutzten Programms an oder aus."""
		app = self._eigeneApp()
		if not app:
			ui.message(_("Zuerst in das Programm wechseln, für das die Einstellungen gelten sollen"))
			return
		self._eigeneEinstellungenUmschalten(app, eltern)

	def _eigeneEinstellungenUmschalten(self, name: str, eltern=None) -> None:
		"""Eigene Einstellungen für das Programm merken (aktuelle Werte als NVDA-Profil) oder wieder vergessen, ohne Rückfrage (programme._programmProfilUmschalten)."""
		if not sicher.darfSchreiben():
			ui.message(_("Auf diesem sicheren Bildschirm nicht möglich"))
			return
		app = programme.bereinigeAppName(logik.appVonProzess(name))
		if app and app != "nvda":
			self._programmProfilUmschalten(app)

	def _eigeneFuerLetztesText(self) -> str:
		"""Wert der Kachel: für welches Programm sie gilt, z. B. "An für Microsoft Word"."""
		app = self._eigeneApp()
		if not app:
			return _("Kein Programm")
		return (_("An: {app}") if self._eigeneFuerLetztesAn() else _("Aus: {app}")).format(app=self._programmAnzeige(app))

	@script(
		description=_("NVZoom: Ansicht wechseln (Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten)"),
		category=_CATEGORY,
	)
	def script_ansichtUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not getattr(self._dll, "ansichtVerfuegbar", False):
			ui.message(_("Die angedockte Ansicht fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		etappeB = self._etappeBVerfuegbar()
		neu = logik.naechsteAnsicht(einst["ansicht"], etappeB)
		einst["ansicht"] = neu
		self._teilungAusschalten()  # eine feste Ansicht gewählt: die Bildschirmteilung endet
		if self._laeuft():
			self._setzeAnsicht()
		ui.message(_anzeige(logik.ansichtName(neu)))

	@script(
		description=_("NVZoom: Teilung weiterschalten (aus, Lupe oben, rechts, unten, links)"),
		category=_CATEGORY,
	)
	def script_teilungUmschalten(self, gesture) -> None:
		self._setzeTeilungWert(logik.naechsteTeilung(self._einstellungen["teilung"]))

	# --- Bildschirm teilen (28.11.2026, Rückmeldung): EINE Teilung - die Programme, die nicht vergrößert werden, kommen unvergrößert auf die linke Seite,
	# das übrige Windows vergrößert auf die rechte. Die Einstellung "teilungAutomatisch" heißt jetzt "Bildschirm teilen an". ---

	def _teilenKurz(self) -> str:
		"""Text der Kachel "Bildschirm teilen": Aus, oder An mit dem Anteil der Lupe in Prozent (Apps-Seite bekannt)."""
		st = self._appSeite
		if st is None:
			return _("An") if self._teilenAktiv() else _("Aus")
		try:
			lupe = logik.teilungAnteilProzent(self._appSeiteAnteil(st["app"]))
			return _("An, Lupe {lupe} %").format(lupe=lupe)
		except Exception:
			return _("An")

	def _teilenAktiv(self) -> bool:
		return self._appSeite is not None or bool(self._teilungAuto) or self._teilungArt() > 0

	def _teilenRahmen(self) -> tuple[int, int, int, int]:
		"""Rechteck, das den Bildschirm der Teilung bestimmt, wenn kein Programm der Liste offen ist: das Vordergrundfenster, sonst der Hauptbildschirm."""
		try:
			r = _rahmenRect(_api()[0].GetForegroundWindow())
			if r is not None and r[2] > r[0] and r[3] > r[1]:
				return r
		except Exception:
			log.debugWarning("NVZoom: Vordergrundfenster für die Teilung nicht bestimmt", exc_info=True)
		return (0, 0, 2, 2)

	@script(
		description=_("NVZoom: Bildschirm teilen an oder aus (Programme aus der Liste unvergrößert links, Windows vergrößert rechts)"),
		category=_CATEGORY,
		gestures=logik.DIREKT["teilenUmschalten"],
	)
	def script_teilenUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._teilungVerfuegbar():
			ui.message(_("Die Teilung braucht eine neuere Lupenmaschine"))
			return
		einst = self._einstellungen
		if self._teilenAktiv() or (self._teilenErzwungen and bool(einst["teilungAutomatisch"])):
			self._teilenErzwungen = False
			einst["teilungAutomatisch"] = False
			if logik.teilungBegrenze(einst["teilung"]):
				einst["teilung"] = 0
				if self._laeuft():
					self._setzeAnsicht()
			self._teilungAutoZuletzt = 0.0
			self._pruefeAutoTeilung()
			ui.message(_("Bildschirm teilen aus"))
			return
		if not self._nichtVergroessert():
			# T3 (Runde 23): noch kein Programm gewählt -> das Programm im Vordergrund wird die Apps-Seite (gespeichert, "links, immer")
			try:
				name = logik.teilenProgrammWahl(_vordergrundProzessName())
			except Exception:
				log.error("NVZoom: Vordergrund-App nicht bestimmbar", exc_info=True)
				name = ""
			if not name:
				ui.message(_("Bildschirm teilen: Holen Sie zuerst das Programm nach vorn, das unvergrößert stehen soll, zum Beispiel die Kamera, und drücken Sie die Taste noch einmal."))
				self._fensterReiterZeigen("programme")
				return
			if not self._setzeVergroessern(name, logik.VERGROESSERN_NIE):
				return
		einst["teilungAutomatisch"] = True
		self._teilenErzwungen = True
		self._anfWegAufheben()
		einst["teilung"] = 0
		if not self._laeuft():
			self._starte()
		self._teilungAutoZuletzt = 0.0
		self._pruefeAutoTeilung()

	def _appSeiteRechts(self) -> bool:
		return int(self._einstellungen["teilungAppSeite"]) == 2

	def _teilungSeiteTauschen(self) -> None:
		"""T3: das Programm der Teilung auf die andere Seite (links <-> rechts). Läuft die Teilung, wird sie kurz ab- und gleich wieder angemeldet
		(Taskleiste, Reservierung und Lupen-Bereich rechnen alle mit der Seite)."""
		einst = self._einstellungen
		einst["teilungAppSeite"] = 1 if self._appSeiteRechts() else 2
		if sicher.darfSchreiben():
			try:
				config.conf.save()
			except Exception:
				log.debugWarning("NVZoom: Seite der Teilung nicht gespeichert", exc_info=True)
		if self._appSeite is not None:
			self._appSeiteAus()
			self._teilungAutoZuletzt = time.monotonic() + (_TEILUNG_ZURUECK_MS + 400) / 1000.0  # erst wenn Windows umgeräumt hat wieder anmelden
		ui.message(_("Programm rechts, Lupe links") if self._appSeiteRechts() else _("Programm links, Lupe rechts"))

	def _fensterReiterZeigen(self, kennung: str) -> None:
		"""NVZoom-Fenster öffnen und einen Reiter zeigen (nach dem Tastenereignis)."""
		try:
			if self._fenster is None:
				from . import bedienfenster

				self._fenster = bedienfenster.NVZoomFenster(self, self._einstellungenOeffnen)
			fenster = self._fenster

			def zeigen():
				fenster.zeigen()
				fenster.zeigeReiter(kennung, sagen=False)

			wx.CallAfter(zeigen)
		except Exception:
			log.error("NVZoom: NVZoom-Fenster nicht geöffnet", exc_info=True)

	# Trennlinie der Teilung schieben (nur in der Lupen-Schicht: Alt+Pfeile 5 Prozent, Alt+Umschalt+Pfeile 1 Prozent)
	def script_teilungLinks(self, gesture) -> None:
		self._linieSchieben("Links", logik.TEILUNG_SCHRITT)

	def script_teilungRechts(self, gesture) -> None:
		self._linieSchieben("Rechts", logik.TEILUNG_SCHRITT)

	def script_teilungHoch(self, gesture) -> None:
		self._linieSchieben("Hoch", logik.TEILUNG_SCHRITT)

	def script_teilungRunter(self, gesture) -> None:
		self._linieSchieben("Runter", logik.TEILUNG_SCHRITT)

	def script_teilungLinksFein(self, gesture) -> None:
		self._linieSchieben("Links", logik.TEILUNG_SCHRITT_FEIN)

	def script_teilungRechtsFein(self, gesture) -> None:
		self._linieSchieben("Rechts", logik.TEILUNG_SCHRITT_FEIN)

	def script_teilungHochFein(self, gesture) -> None:
		self._linieSchieben("Hoch", logik.TEILUNG_SCHRITT_FEIN)

	def script_teilungRunterFein(self, gesture) -> None:
		self._linieSchieben("Runter", logik.TEILUNG_SCHRITT_FEIN)

	# Lokator weiterschalten (nur in der Lupen-Schicht: Umschalt+O; die Kachel im Bedienfenster nutzt es auch)
	def script_lokatorWeiter(self, gesture) -> None:
		self._setzeLokatorWert(logik.naechsterLokator(self._einstellungen["lokator"]))

	# Dauerhafter Zeiger-Lokator weiterschalten (Schicht: Umschalt+L): aus, Kreis, Kreuz, Fadenkreuz
	def script_zeigerLokatorWeiter(self, gesture) -> None:
		self._setzeZeigerLokatorWert(logik.naechsterZeigerLokator(self._einstellungen["zeigerLokator"]))

	@script(
		description=_("NVZoom: Übersicht an- oder ausschalten (ganzer Bildschirm mit Rahmen um den Ausschnitt der Lupe)"),
		category=_CATEGORY,
		gestures=logik.DIREKT["uebersichtUmschalten"],
	)
	def script_uebersichtUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeBVerfuegbar():
			ui.message(_("Die Übersicht fehlt in dieser Lupenmaschine"))
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		self._uebersichtAn = not self._uebersichtAn
		self._dll.lm_uebersicht(1 if self._uebersichtAn else 0)
		ui.message(_anzeige(logik.uebersichtText(self._uebersichtAn)))

	@script(
		description=_("NVZoom: Ansicht einfrieren oder wieder freigeben (der Ausschnitt bleibt stehen, das Bild bleibt live)"),
		category=_CATEGORY,
	)
	def script_einfrierenUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeBVerfuegbar():
			ui.message(_("Das Einfrieren fehlt in dieser Lupenmaschine"))
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		self._eingefroren = not self._eingefroren
		self._dll.lm_einfrieren(1 if self._eingefroren else 0)
		ui.message(_anzeige(logik.einfrierenText(self._eingefroren)))

	@script(
		description=_("NVZoom: Messwerte ansagen"),
		category=_CATEGORY,
	)
	def script_messwerte(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		werte = LmMesswerte()
		self._dll.lm_holeMesswerte(ctypes.byref(werte))
		text = _("{bilder} Bilder je Sekunde, Zeichenzeit {zeit} Millisekunden").format(
			bilder=round(werte.bilderJeSekunde),
			zeit=_zahl(werte.zeichenzeitMs),
		)
		if werte.fehler != 0:
			text += _(", Fehler {code}").format(code=f"0x{werte.fehler & 0xFFFFFFFF:08X}")
		ui.message(text)

	@script(
		description=_("NVZoom: Lesezeile an- oder ausschalten"),
		category=_CATEGORY,
	)
	def script_lesezeileUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._lesezeileVerfuegbar():
			ui.message(_("Die Lesezeile fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		an = not bool(einst["lesezeile"])
		einst["lesezeile"] = an
		if an:
			if self._laeuft():
				self._setzeLesezeilenAussehen()
				self._setzeLeiste()
			ui.message(_("Lesezeile an"))
		else:
			if self._laeuft():
				self._dll.lm_setzeLesezeile(None, -1, 0)
				self._setzeLeiste()
			self._letzteLesezeile = None
			ui.message(_("Lesezeile aus"))

	# Lesezeile oben oder unten (nur in der Lupen-Schicht: Umschalt+E)
	def script_lesezeileKanteWechseln(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not getattr(self._dll, "leisteVerfuegbar", False):
			ui.message(_("Die Lesezeilen-Leiste fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		einst["lesezeileKante"] = logik.lesezeileKanteWechseln(einst["lesezeileKante"])
		if self._laeuft():
			self._setzeLeiste()
		teilung = self._teilungArt()
		art = teilung if teilung > 0 else logik.ansichtArt(einst["ansicht"], self._etappeBVerfuegbar())
		ui.message(_anzeige(logik.lesezeileKanteAnsage(einst["lesezeileKante"], art, bool(einst["lesezeile"]))))

	@script(
		description=_("NVZoom: Maus in die Ansicht holen"),
		category=_CATEGORY,
	)
	def script_mausInDieAnsicht(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		if not getattr(self._dll, "mausVerfuegbar", False):
			ui.message(_("Diese Lupenmaschine kann die Maus nicht holen"))
			return
		self._dll.lm_mausInDieAnsicht()
		ui.message(_("Maus in der Ansicht"))

	# ---------- Vergrößern auf: nur ein Bildschirm (14.12.2026) ----------
	# Einstellung nurBildschirm ("" = allen Bildschirmen, sonst die Kennung aus bildschirme.py). Die Maschine (lm_setzeNurBildschirm) hält die Lupe auf diesem Bildschirm
	# (nie ein Fenster auf dem anderen; Maus oder Fokus dort halten sie an). Das Add-on gibt ihr das Rechteck, das zur Kennung passt (nicht mehr angeschlossen: leer = alle)
	# und sieht alle 2 s nach, ob sich die Anordnung der Bildschirme geändert hat.
	_nurGesendet = None
	_nurGeprueft = 0.0

	def _nurVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "nurBildschirmVerfuegbar", False))

	def _setzeNurBildschirm(self) -> None:
		"""Das Rechteck des gewählten Bildschirms an die Maschine (nur bei Änderung); ohne passenden angeschlossenen Bildschirm gilt "alle"."""
		if not self._nurVerfuegbar():
			return
		try:
			rect = bildschirme.nurRechteck(bildschirme.alle(), str(self._einstellungen["nurBildschirm"])) or (0, 0, 0, 0)
			if rect == self._nurGesendet:
				return
			self._nurGesendet = rect
			self._dll.lm_setzeNurBildschirm(*rect)
			log.info(f"NVZoom: Vergrößern auf {'nur ' + str(rect) if rect[2] > rect[0] else 'allen Bildschirmen'}")
		except Exception:
			log.debugWarning("NVZoom: Vergrößern auf nicht gesetzt", exc_info=True)

	def _pruefeNurBildschirm(self) -> None:
		jetzt = time.monotonic()
		if jetzt - self._nurGeprueft < 2.0:
			return
		self._nurGeprueft = jetzt
		if self._nurVerfuegbar() and str(self._einstellungen["nurBildschirm"]):
			self._setzeNurBildschirm()

	def _nurErlaubt(self, rahmen) -> bool:
		"""False, wenn nur ein Bildschirm vergrößert wird und die Mitte des Rechtecks auf einem anderen liegt."""
		try:
			kennung = str(self._einstellungen["nurBildschirm"])
			if not kennung:
				return True
			return not bildschirme.ausserhalb(bildschirme.alle(), kennung, (rahmen[0] + rahmen[2]) // 2, (rahmen[1] + rahmen[3]) // 2)
		except Exception:
			return True

	def script_nurBildschirmUmschalten(self, gesture) -> None:
		"""Schicht, N: nur den Bildschirm vergrößern, auf dem die Maus steht - noch einmal (oder auf dem schon gewählten): wieder alle."""
		import winUser

		if self._dll is None:
			self._meldeFehlendeDll()
			return
		try:
			liste = bildschirme.alle()
		except Exception:
			log.debugWarning("NVZoom: Bildschirme nicht gelesen", exc_info=True)
			liste = []
		if len(liste) < 2:
			ui.message(_("Nur ein Bildschirm angeschlossen"))
			return
		if not self._nurVerfuegbar():
			ui.message(_("Das Vergrößern nur eines Bildschirms braucht eine neuere Lupenmaschine"))
			return
		x, y = winUser.getCursorPos()
		art, kennung, nr = bildschirme.umschalten(liste, str(self._einstellungen["nurBildschirm"]), x, y)
		programme.schreibeBasis(config.conf, "nurBildschirm", kennung)  # gilt für ganz NVZoom, auch bei einem Programmprofil
		self._setzeNurBildschirm()
		ui.message(_("Nur Bildschirm {nr} wird vergrößert").format(nr=nr) if art == "einer" else _("Alle Bildschirme werden vergrößert"))

	# Programm auf den anderen Bildschirm (26.12.2026): z. B. das Bild einer Dokumentenkamera groß und unvergrößert auf dem zweiten Bildschirm, die Lupe bleibt auf dem ersten
	_hinueberLagen: dict = {}  # Fenster -> (Lage vorher, Einstellung nurBildschirm vorher); nur im Arbeitsspeicher

	_sprachHoerer = None  # läuft gerade ein Zuhörer (sprachbefehle.Zuhoerer)?
	sprachTestDatei = None  # nur für den Testhelfer: statt des Mikrofons eine Tondatei

	@script(
		# Translators: Beschreibung eines Tastenbefehls von NVZoom
		description=_("NVZoom: einen Sprachbefehl sagen (das Mikrofon hört einige Sekunden zu)"),
		category=_CATEGORY,
	)
	def script_sprachbefehl(self, gesture) -> None:
		"""Schicht, W: hört höchstens sprachbefehle.DAUER Sekunden zu, bis zum ersten verstandenen Befehl. Noch einmal W bricht ab."""
		if self._sprachHoerer is not None:
			self._sprachHoerer.stopp()
			return
		if sicher.istSicher():
			ui.message(_("Sprachbefehle gibt es auf dem Anmeldebildschirm nicht."))
			return
		if not self._einstellungen["sprachbefehle"]:
			ui.message(_("Sprachbefehle sind ausgeschaltet. Sie schalten sie in den Einstellungen von NVDA ein, Kategorie NVZoom, ganz unten."))
			return
		import speech

		speech.cancelSpeech()  # sonst hört das Mikrofon NVDA
		self._sprachHoerer = sprachbefehle.Zuhoerer(
			gewaehlteSprache().startswith("de"), lambda aktion, grund: wx.CallAfter(self._sprachFertig, aktion, grund),
			datei=self.sprachTestDatei, bereit=lambda: tones.beep(1200, 70),
		)
		self._sprachHoerer.start()

	def _sprachFertig(self, aktion, grund: str) -> None:
		"""Im Hauptfaden: Ergebnis des Zuhörers. Das Mikrofon ist hier schon zu."""
		if self._sprachHoerer is None:  # NVDA beendet sich
			return
		self._sprachHoerer = None
		if aktion is None:
			tones.beep(300, 90)
			if grund == "keineSprache":
				ui.message(_("Auf diesem Computer fehlt die Spracherkennung von Windows für diese Sprache."))
			elif grund == "keinMikrofon":
				ui.message(_("Kein Mikrofon gefunden."))
			elif grund == "unklar":
				ui.message(_("Nicht verstanden."))
			elif grund not in ("nichts", "abbruch"):
				log.error("NVZoom: Sprachbefehl: %s", grund)
				ui.message(_("Das Mikrofon lässt sich nicht öffnen. Prüfen Sie in den Windows-Einstellungen, ob Apps es benutzen dürfen."))
			return
		tones.beep(1600, 50)
		try:
			if aktion == "sprachHilfe":
				ui.message(_("Sie können sagen: {woerter}").format(woerter=", ".join(sprachbefehle.hilfeWoerter(gewaehlteSprache().startswith("de")))))
			elif aktion in ("lupeAn", "lupeAus"):
				if self._laeuft() == (aktion == "lupeAn"):
					ui.message(_("Lupe ist schon an") if aktion == "lupeAn" else _("Lupe ist schon aus"))
				else:
					self.script_lupeUmschalten(None)
			elif aktion.startswith("zoom:"):
				self._zoomAuf(float(aktion[5:]))
			else:
				getattr(self, "script_" + aktion)(None)
		except Exception:
			log.error("NVZoom: Sprachbefehl %s", aktion, exc_info=True)

	@script(
		# Translators: Beschreibung eines Tastenbefehls von NVZoom
		description=_("NVZoom: Programm auf den anderen Bildschirm legen, dort unvergrößert"),
		category=_CATEGORY,
	)
	def script_programmHinueber(self, gesture) -> None:
		"""Schicht, Umschalt+N: legt das Programm im Vordergrund groß auf den anderen Bildschirm und vergrößert nur noch den bisherigen - noch einmal holt es zurück."""
		from ctypes import wintypes

		if self._dll is None:
			self._meldeFehlendeDll()
			return
		u = _api()[0]
		h = u.GetForegroundWindow()
		h = u.GetAncestor(h, 2) or h if h else None  # GA_ROOT
		try:
			liste = bildschirme.alle()
		except Exception:
			log.debugWarning("NVZoom: Bildschirme nicht gelesen", exc_info=True)
			liste = []
		if len(liste) < 2:
			ui.message(_("Nur ein Bildschirm angeschlossen"))
			return
		if not self._nurVerfuegbar():
			ui.message(_("Das Vergrößern nur eines Bildschirms braucht eine neuere Lupenmaschine"))
			return
		pid = wintypes.DWORD()
		rect = _fensterRect(h) if h else None
		if rect is not None:
			u.GetWindowThreadProcessId(h, ctypes.byref(pid))
		if rect is None or int(pid.value) == os.getpid() or _klassenName(h) in ("Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd"):
			ui.message(_("Kein Programm im Vordergrund, das sich verschieben lässt"))
			return
		bisher = str(self._einstellungen["nurBildschirm"])
		weg = bildschirme.hinueber(liste, bisher, rect)
		if weg is None:
			return
		von, nach, zurueck = weg
		for alt in [x for x in self._hinueberLagen if not u.IsWindow(x)]:
			del self._hinueberLagen[alt]
		gemerkt = self._hinueberLagen.pop(h, None) if zurueck else None
		wp = _WindowPlacement()
		wp.length = ctypes.sizeof(wp)
		u.GetWindowPlacement(h, ctypes.byref(wp))
		if not self._fensterAufBildschirm(h, liste[nach], gemerkt[0] if gemerkt else None):
			ui.message(_("Dieses Fenster lässt sich nicht verschieben"))
			return
		if zurueck:
			neu = gemerkt[1] if gemerkt else bildschirme.ALLE
		else:
			self._hinueberLagen[h] = (wp, bisher)
			neu = bildschirme.kennung(liste[von])
		programme.schreibeBasis(config.conf, "nurBildschirm", neu)
		self._setzeNurBildschirm()
		nummern = bildschirme.nummern(liste)
		if zurueck:
			ui.message(_("Programm zurück auf Bildschirm {nr}").format(nr=nummern[nach]))
		else:
			ui.message(_("Programm auf Bildschirm {nr}, dort unvergrößert. Vergrößert wird nur Bildschirm {lupe}").format(nr=nummern[nach], lupe=nummern[von]))

	def _fensterAufBildschirm(self, h, ziel: dict, wp) -> bool:
		"""Legt das Fenster auf den Bildschirm: mit gemerkter Lage genau dorthin zurück, sonst so groß wie möglich (maximiert; feste Größe: in die Mitte)."""
		u = _api()[0]
		if u.IsHungAppWindow(h):
			return False
		if wp is not None:
			return bool(u.SetWindowPlacement(h, ctypes.byref(wp)))
		if u.IsZoomed(h):
			u.ShowWindow(h, 9)  # SW_RESTORE: ein maximiertes Fenster lässt sich nicht verschieben
		rect = _fensterRect(h)
		if rect is None:
			return False
		groesseFest = not (u.GetWindowLongW(h, -16) & 0x00010000)  # WS_MAXIMIZEBOX
		x, y, b, hoehe = bildschirme.mitteAuf(ziel["arbeit"], rect[2] - rect[0], rect[3] - rect[1])
		if not self._teilungSetzePos(h, x, y, None if groesseFest else b, None if groesseFest else hoehe):
			return False
		if not groesseFest:
			if ziel.get("schein", -1) >= 0:  # Schein-Bildschirm im Test: maximieren ginge über den ganzen echten Bildschirm
				l, o, r, u2 = ziel["arbeit"]
				self._teilungSetzePos(h, l, o, r - l, u2 - o)
			else:
				u.ShowWindow(h, 3)  # SW_MAXIMIZE
		return True

	# ---------- Verschieben und Springen (nur in der Lupen-Schicht: Umschalt+Pfeile / Strg+Pfeile, wie ZoomText) ----------
	# Die Ansicht wird über einen Fokus-Punkt an die neue Mitte gesetzt (gleitet sanft). Die nächste Maus- oder Fokus-Bewegung
	# holt die Verfolgung zurück - wie in ZoomText.

	def _bildschirmVon(self, x: int, y: int):
		"""Rechteck des Bildschirms, auf dem der Punkt liegt (Desktop-Pixel); None, wenn nicht lesbar. (Siehe bildschirme.py: dort auch die Test-Simulation.)"""
		flaeche = bildschirme.vonPunkt(int(x), int(y))
		return flaeche[0] if flaeche is not None else None

	def _verschieben(self, richtung: str, springen: bool) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		if not getattr(self._dll, "textNeuVerfuegbar", False):  # lm_holeAusschnitt kam mit "Schrift neu zeichnen"
			ui.message(_("Diese Lupenmaschine kann die Ansicht nicht verschieben"))
			return
		if self._eingefroren:
			ui.message(_("Ansicht ist eingefroren"))
			return
		l, o, r, u = (ctypes.c_int() for _i in range(4))
		if not self._dll.lm_holeAusschnitt(ctypes.byref(l), ctypes.byref(o), ctypes.byref(r), ctypes.byref(u)):
			return
		ausschnitt = (l.value, o.value, r.value, u.value)
		bildschirm = self._bildschirmVon((l.value + r.value) // 2, (o.value + u.value) // 2)
		if bildschirm is None:
			return
		x, y, bewegt = logik.verschiebeMitte(ausschnitt, bildschirm, richtung, springen)
		if not bewegt:
			tones.beep(220, 60)  # schon am Rand
			return
		self._dll.lm_setzeFokus(x, y)

	@script(
		description=_("NVZoom: Ansicht nach oben schieben"),
		category=_CATEGORY,
		gestures=logik.DIREKT["verschiebenHoch"],
	)
	def script_verschiebenHoch(self, gesture) -> None:
		self._verschieben("Hoch", False)

	@script(
		description=_("NVZoom: Ansicht nach unten schieben"),
		category=_CATEGORY,
		gestures=logik.DIREKT["verschiebenRunter"],
	)
	def script_verschiebenRunter(self, gesture) -> None:
		self._verschieben("Runter", False)

	@script(
		description=_("NVZoom: Ansicht nach links schieben"),
		category=_CATEGORY,
		gestures=logik.DIREKT["verschiebenLinks"],
	)
	def script_verschiebenLinks(self, gesture) -> None:
		self._verschieben("Links", False)

	@script(
		description=_("NVZoom: Ansicht nach rechts schieben"),
		category=_CATEGORY,
		gestures=logik.DIREKT["verschiebenRechts"],
	)
	def script_verschiebenRechts(self, gesture) -> None:
		self._verschieben("Rechts", False)

	@script(
		description=_("NVZoom: Ansicht an den oberen Rand"),
		category=_CATEGORY,
		gestures=logik.DIREKT["springenHoch"],
	)
	def script_springenHoch(self, gesture) -> None:
		self._verschieben("Hoch", True)

	@script(
		description=_("NVZoom: Ansicht an den unteren Rand"),
		category=_CATEGORY,
		gestures=logik.DIREKT["springenRunter"],
	)
	def script_springenRunter(self, gesture) -> None:
		self._verschieben("Runter", True)

	@script(
		description=_("NVZoom: Ansicht an den linken Rand"),
		category=_CATEGORY,
		gestures=logik.DIREKT["springenLinks"],
	)
	def script_springenLinks(self, gesture) -> None:
		self._verschieben("Links", True)

	@script(
		description=_("NVZoom: Ansicht an den rechten Rand"),
		category=_CATEGORY,
		gestures=logik.DIREKT["springenRechts"],
	)
	def script_springenRechts(self, gesture) -> None:
		self._verschieben("Rechts", True)

	@script(
		description=_("NVZoom: Lupenbild speichern (als PNG-Datei im Ordner Bilder und in der Zwischenablage)"),
		category=_CATEGORY,
	)
	def script_belegBild(self, gesture) -> None:
		"""Rückmeldung 11.11.: "Man kann mit Vergrößerung keine Screenshots machen." Bildschirmfotos zeigen das Lupenfenster nicht (es ist absichtlich
		ausgenommen); die Maschine legt ihr eigenes Bild als BMP ab (im Zeichenfaden, beim nächsten Bild). NVDA wartet darauf, macht im Hintergrund
		ein PNG daraus (Ordner Bilder\\NVZoom, Datum und Uhrzeit im Namen), legt es in die Zwischenablage und sagt "Lupenbild gespeichert"."""
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		if not sicher.darfSchreiben():
			ui.message(_("Auf diesem sicheren Bildschirm nicht möglich"))
			return
		if self._lupenbildAuftrag is not None:
			ui.message(_("Lupenbild wird noch gespeichert"))
			return
		try:
			ordner = os.path.join(umbenennung.datenOrdner(), "belege")
			os.makedirs(ordner, exist_ok=True)
			roh = os.path.join(ordner, "lupenbild-roh.bmp")  # Zwischendatei der Maschine, wird nach dem Umwandeln gelöscht
			if os.path.exists(roh):
				os.remove(roh)
		except OSError:
			log.error("NVZoom: Lupenbild - Zwischenordner nicht beschreibbar", exc_info=True)
			ui.message(_("Lupenbild konnte nicht gespeichert werden"))
			return
		self._lupenbildAuftrag = {"roh": roh, "bis": time.monotonic() + _LUPENBILD_WARTEN_S, "ziel": lupenbild.bilderOrdner()}
		self._dll.lm_speichereBild(roh)
		self._lupenbildWarten()

	_lupenbildAuftrag = None  # {"roh", "bis", "ziel"} solange ein Lupenbild entsteht
	_lupenbildTimer = None
	_lupenbildFaden = None

	def _lupenbildWarten(self) -> None:
		"""Im Hauptfaden: ist die Datei der Maschine fertig? Sonst in 100 ms noch einmal, höchstens _LUPENBILD_WARTEN_S lang."""
		self._lupenbildTimer = None
		auftrag = self._lupenbildAuftrag
		if auftrag is None:
			return
		daten = lupenbild.liesFertig(auftrag["roh"])
		if daten is None:
			if time.monotonic() < auftrag["bis"] and self._laeuft():
				self._lupenbildTimer = wx.CallLater(100, self._lupenbildWarten)
			else:
				log.error(f"NVZoom: Lupenbild - die Maschine hat {auftrag['roh']} nicht geschrieben")
				self._lupenbildFertig(auftrag, None)
			return
		import threading

		def arbeit():
			try:
				ergebnis = lupenbild.verarbeite(daten, auftrag["ziel"])
			except Exception:
				log.error("NVZoom: Lupenbild nicht umgewandelt", exc_info=True)
				ergebnis = None
			wx.CallAfter(self._lupenbildFertig, auftrag, ergebnis)

		self._lupenbildFaden = threading.Thread(target=arbeit, name="NVZoomLupenbild", daemon=True)
		self._lupenbildFaden.start()

	def _lupenbildFertig(self, auftrag, ergebnis) -> None:
		"""Im Hauptfaden: Zwischenablage, Ansage, Zwischendatei weg."""
		if self._lupenbildAuftrag is not auftrag:
			return  # inzwischen aufgeräumt (NVDA wird beendet)
		self._lupenbildAuftrag = None
		try:
			os.remove(auftrag["roh"])
		except OSError:
			pass
		if ergebnis is None:
			ui.message(_("Lupenbild konnte nicht gespeichert werden"))
			return
		pfad, png, dib = ergebnis
		log.info(f"NVZoom: Lupenbild {pfad}")
		try:
			kopiert = lupenbild.inZwischenablage(dib, png)
		except Exception:
			log.error("NVZoom: Lupenbild nicht in die Zwischenablage gelegt", exc_info=True)
			kopiert = False
		if kopiert:
			ui.message(_("Lupenbild gespeichert"))
		else:
			ui.message(_("Lupenbild gespeichert, aber nicht in der Zwischenablage"))

	# --- Bildprotokoll (0.2.35): Zahlen je Bild der laufenden Lupe, siehe taktprotokoll.py ---

	_protokollTimer = None

	@script(
		description=_("NVZoom: Bildprotokoll aufzeichnen (15 Sekunden Messwerte auf den Desktop, wenn das Bild flimmert)"),
		category=_CATEGORY,
	)
	def script_bildprotokoll(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		if not sicher.darfSchreiben():
			ui.message(_("Auf diesem sicheren Bildschirm nicht möglich"))
			return
		if self._protokollTimer is not None:
			ui.message(_("Das Bildprotokoll läuft schon"))
			return
		taktprotokoll.starten(self._dll)
		self._protokollTimer = wx.CallLater(taktprotokoll.DAUER_S * 1000, self._bildprotokollFertig)
		ui.message(_("Bildprotokoll läuft 15 Sekunden. Bitte jetzt das tun, wobei es flimmert."))

	def _bildprotokollFertig(self) -> None:
		self._protokollTimer = None
		try:
			import addonHandler

			roh = taktprotokoll.holen(self._dll)
			einst = self._einstellungen
			kopf = {"version": addonHandler.getCodeAddon().manifest["version"], "zoom": einst["zoom"], "filter": einst["filter"], "glaettung": einst["glaettung"],
				"umweg": int(bool(self._umwegErlaubt)), "bilder": len(roh) // taktprotokoll.GROESSE}
			name = time.strftime("NVZoom-Bildprotokoll-%Y-%m-%d-%H%M%S.csv")
			pfad = taktprotokoll.schreiben(wx.StandardPaths.Get().GetUserDir(wx.StandardPaths.Dir_Desktop), name, taktprotokoll.alsCsv(roh, kopf))
			log.info(f"NVZoom: Bildprotokoll {pfad}")
			ui.message(_("Bildprotokoll fertig. Die Datei {name} liegt auf dem Desktop.").format(name=name))
		except Exception:
			log.error("NVZoom: Bildprotokoll nicht geschrieben", exc_info=True)
			ui.message(_("Das Bildprotokoll konnte nicht gespeichert werden"))

	def _lupenbildAufraeumen(self) -> None:
		if self._protokollTimer is not None:
			self._protokollTimer.Stop()
			self._protokollTimer = None
		self._lupenbildAuftrag = None
		t, self._lupenbildTimer = self._lupenbildTimer, None
		if t is not None:
			t.Stop()

	@script(
		description=_("NVZoom: zwischen Vergrößerung und 1-fach umschalten (merkt sich die Vergrößerung)"),
		category=_CATEGORY,
	)
	def script_zoomUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		zoom, vorher = logik.zoomUmschalten(float(einst["zoom"]), float(einst["zoomVorher"]))
		einst["zoom"] = zoom
		einst["zoomVorher"] = vorher
		if self._laeuft():
			self._dll.lm_setzeZoom(zoom)
		ui.message(_("1-fach") if zoom < 1.01 else _("{zoom}-fach").format(zoom=_zahl(zoom)))

	@script(
		description=_("NVZoom: Status ansagen (Vergrößerung, Farbfilter, Glättung, Ansicht, Lesezeile)"),
		category=_CATEGORY,
	)
	def script_status(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		einst = self._einstellungen
		text = logik.statusText(
			self._laeuft(),
			float(einst["zoom"]),
			logik.filterBegrenze(einst["filter"], self._filterStufe()),
			einst["glaettung"],
			einst["ansicht"],
			bool(einst["lesezeile"]),
			self._kantenscharfVerfuegbar(),
			farbe=self._farbName(),
		)
		if self._teilungArt() > 0:
			text += ", " + _anzeige(logik.teilungAnsage(einst["teilung"])) + ", " + _anzeige(logik.teilungAnteilText(einst["teilungAnteil"]))
		if _lokatorVerfuegbar() and self._lokatorAngedockt():
			text += ", " + _anzeige(logik.lokatorStatusText(einst["lokator"], True))
		ui.message(text)

	@script(
		description=_("NVZoom: smarte Invertierung an- oder ausschalten (Bilder bleiben unverändert)"),
		category=_CATEGORY,
		gestures=logik.DIREKT["smartUmschalten"],
	)
	def script_smartUmschalten(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeAVerfuegbar():
			ui.message(_("Die smarte Invertierung fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		neu, vorher = logik.smartUmschalten(einst["filter"], einst["filterVorher"])
		einst["filter"] = neu
		einst["filterVorher"] = vorher
		if self._laeuft():
			self._setzeFilter()
		if neu == logik.FILTER_SMART:
			ui.message(_("Smarte Invertierung an"))
		else:
			ui.message(_("Smarte Invertierung aus, Farbfilter {name}").format(name=_(self._farbName())))

	@script(
		description=_("NVZoom: Schreibmarke hervorheben (aus, Balken, Keile, Rahmen, ein Keil, Kreis)"),
		category=_CATEGORY,
	)
	def script_schreibmarkeWeiter(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeAVerfuegbar():
			ui.message(_("Die Schreibmarken-Hervorhebung fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		neu = logik.naechsteSchreibmarke(einst["schreibmarkeArt"])
		einst["schreibmarkeArt"] = neu
		if self._laeuft():
			self._setzeSchreibmarkenAussehen()
			self._aktualisiereSchreibmarke(erzwingen=True)
		ui.message(_("Schreibmarke {art}").format(art=_(logik.SCHREIBMARKE_ARTEN[neu])))

	@script(
		description=_("NVZoom: Mitlesen ab der Schreibmarke mit Wort-Hervorhebung (noch einmal: beenden)"),
		category=_CATEGORY,
	)
	def script_mitlesenSchreibmarke(self, gesture) -> None:
		self._mitleser.umschalten("schreibmarke")

	@script(
		description=_("NVZoom: Mitlesen ab dem Mauszeiger mit Wort-Hervorhebung (noch einmal: beenden)"),
		category=_CATEGORY,
	)
	def script_mitlesenMaus(self, gesture) -> None:
		self._mitleser.umschalten("maus")

	@script(
		description=_("NVZoom: Zeiger finden (Ringe zeigen, wo der Mauszeiger ist)"),
		category=_CATEGORY,
	)
	def script_zeigerFinden(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeAVerfuegbar():
			ui.message(_("Zeiger finden fehlt in dieser Lupenmaschine"))
			return
		if not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))
			return
		self._dll.lm_zeigerFinden(logik.ZEIGER_FINDER_MS)
		ui.message(_("Zeiger finden"))

	@script(
		description=_("NVZoom: nächste Mauszeiger-Farbe"),
		category=_CATEGORY,
	)
	def script_zeigerFarbeWeiter(self, gesture) -> None:
		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._etappeAVerfuegbar():
			ui.message(_("Die Zeigerfarbe fehlt in dieser Lupenmaschine"))
			return
		einst = self._einstellungen
		neu = logik.naechsteZeigerFarbe(str(einst["zeigerFarbe"]))
		einst["zeigerFarbe"] = neu
		if self._laeuft():
			self._setzeZeigerFarbe()
		ui.message(_(neu))

	# --- Bedienfenster (wie ZoomTexts Werkzeugleiste) ---

	@script(
		description=_("NVZoom: Bedienfenster zeigen oder verbergen"),
		category=_CATEGORY,
		gestures=logik.DIREKT["bedienfenster"],
	)
	def script_bedienfenster(self, gesture) -> None:
		try:
			if self._fenster is None:
				from . import bedienfenster

				self._fenster = bedienfenster.NVZoomFenster(self, self._einstellungenOeffnen)
			# Aus einer Taste heraus: erst nach dem Tastenereignis nach vorn holen (sonst bleibt der Fokus beim alten Fenster)
			wx.CallAfter(self._fenster.umschalten)
		except Exception:
			log.error("NVZoom: Bedienfenster nicht geöffnet", exc_info=True)
			ui.message(_("Das Bedienfenster konnte nicht geöffnet werden"))

	def _einstellungenOeffnen(self) -> None:
		wx.CallAfter(gui.mainFrame.popupSettingsDialog, gui.settingsDialogs.NVDASettingsDialog, NVZoomEinstellungen)

	# --- Lupen-Schicht (wie ZoomTexts Befehlsmodus) ---
	#
	# Eine Einstiegstaste (Standard NVDA+Z, in "Eingaben zuweisen" änderbar), danach EINE Taste
	# aus logik.SCHICHT_TASTEN. Wir binden keine Gesten um (bindGestures/clearGestures würden die normalen Tasten
	# mit löschen), sondern überschreiben getScript: solange die Schicht offen ist, gehört jede Taste ihr.
	# Rückkehr ist mehrfach gesichert: nach jeder Taste (außer Zoom-Pfeilen), Escape, erneute Einstiegstaste,
	# Zeitablauf (10 s ohne Taste, 2 s nach Zoom-Pfeilen), terminate().

	@script(
		description=_("NVZoom: Lupen-Schicht öffnen (danach eine einzelne Taste, H = Hilfe)"),
		category=_CATEGORY,
		gestures=logik.DIREKT["schichtStarten"],
	)
	def script_schichtStarten(self, gesture) -> None:
		if self._schichtAktiv and not self._schichtBenutzt:  # Einstiegstaste zweimal hintereinander: Schicht wieder verlassen
			self._schichtBeenden()
			return
		# Schicht noch offen von der vorigen Taste (Hilfe, Zoom-Pfeile): neuer Befehl. Bis 0.2.36 schloss NVDA+Z sie hier, und die nächste Taste
		# (z. B. S für Status) landete als Buchstabe im Dokument (23.12.2026)
		self._schichtBenutzt = False
		self._schichtAktiv = True
		self._schichtZeitgeber(logik.SCHICHT_LEERLAUF_MS)
		self._hinweisZeigen()
		tones.beep(880, 40)
		ui.message(_("NVZoom-Tasten"))

	_schichtBenutzt = False  # in der offenen Schicht wurde schon eine Taste gedrückt

	def _schichtZeitgeber(self, ms: int) -> None:
		if self._schichtTimer is not None:
			self._schichtTimer.Stop()
		self._schichtTimer = wx.CallLater(ms, self._schichtZeitablauf)

	def _schichtZeitablauf(self) -> None:
		self._schichtTimer = None
		self._schichtKurzHilfe = False
		if self._schichtAktiv:
			self._schichtBeenden()

	def _schichtBeenden(self, leise: bool = False) -> None:
		"""Schicht verlassen; sicher mehrfach aufrufbar."""
		war = self._schichtAktiv
		self._schichtAktiv = False
		if self._schichtTimer is not None:
			self._schichtTimer.Stop()
			self._schichtTimer = None
		self._hinweisWeg()
		if war and not leise:
			tones.beep(440, 40)

	zeigerTippProtokoll: list = []  # für den Testhelfer: (Taste, ausgeblendet) der letzten Tastendrücke

	def _beiGeste(self, gesture) -> bool:
		"""Befund D (09.11.): Rückmeldung: der Textzeiger der Maus steht in Word groß und unscharf mitten in der Lupe und muss automatisch verschwinden.
		Jeder Tastendruck (nicht Umschalt/Strg/Alt/Windows/NVDA allein) blendet den eigenen Zeiger aus; die Maschine zeigt ihn wieder, sobald die Maus sich bewegt.
		Entscheidet nichts: gibt immer True zurück (die Taste wird normal ausgeführt)."""
		try:
			if self._dll is None or not getattr(self._dll, "zeigerTippVerfuegbar", False) or not self._laeuft():
				return True
			if not bool(config.conf["nvZoom"]["zeigerBeimTippenAus"]):
				return True
			import keyboardHandler

			if not isinstance(gesture, keyboardHandler.KeyboardInputGesture) or gesture.isModifier:
				return True
			war = self._dll.lm_zeigerBisBewegungAus()
			self.zeigerTippProtokoll = (self.zeigerTippProtokoll + [(gesture.identifiers[-1] if gesture.identifiers else "?", bool(war))])[-10:]
		except Exception:
			if time.monotonic() - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = time.monotonic()
				log.error("NVZoom: Zeiger beim Tippen", exc_info=True)
		return True

	def _hinweisZeigen(self) -> None:
		"""Sichtbarer Hinweis, solange die Schicht offen ist: im Lupenbild (Maschine), sonst in einem eigenen Fenster. Fehler stören die Schicht nie."""
		try:
			if not bool(config.conf["nvZoom"]["schichtHinweis"]):
				return
			text = hinweis.hinweisText()
			if self._dll is not None and getattr(self._dll, "hinweisVerfuegbar", False) and self._laeuft():
				self._dll.lm_setzeHinweis(text, hinweis.SCHRIFT, hinweis.GRUND)
				self._hinweisArt = "lupe"
			else:
				self._hinweisFenster.zeigen(text, hinweis.SCHRIFT, hinweis.GRUND)
				self._hinweisArt = "fenster"
		except Exception:
			log.error("NVZoom: Hinweis der Lupen-Schicht nicht gezeigt", exc_info=True)

	def _hinweisWeg(self) -> None:
		"""Hinweis ausschalten (beides, sicher mehrfach aufrufbar)."""
		if not self._hinweisArt:
			return
		self._hinweisArt = ""
		try:
			self._hinweisFenster.verstecken()
			if self._dll is not None and getattr(self._dll, "hinweisVerfuegbar", False):
				self._dll.lm_setzeHinweis(None, 0, 0)
		except Exception:
			log.error("NVZoom: Hinweis der Lupen-Schicht nicht entfernt", exc_info=True)

	def getScript(self, gesture):
		if self._scrollAktiv:  # stetiges Scrollen läuft: Tempo/Richtung/Escape, jede andere Taste hält an
			ergebnis = self._scrollGetScript(gesture)
			if ergebnis is not komfort._DURCH:
				return ergebnis
		if not self._schichtAktiv:
			eigenes = super().getScript(gesture)
			return eigenes if eigenes is not None else self._zoomPerTastencode(gesture)
		try:
			# Umschalt, Strg usw. allein: durchlassen, sonst käme man nie zu Umschalt+C
			if getattr(gesture, "isModifier", False):
				return super().getScript(gesture)
			eigenes = super().getScript(gesture)
			if eigenes is not None:
				# Eine unserer normalen Tasten (oder die Einstiegstaste, die beendet): normal ausführen, Schicht endet
				if getattr(eigenes, "__name__", "") != "script_schichtStarten":
					self._schichtBeenden(leise=True)
				return eigenes
			kennungen = gesture.normalizedIdentifiers
			if any("nvda+" in k for k in map(logik.normalisiereGeste, kennungen)):
				# Andere NVDA-Befehle nicht verschlucken: Schicht verlassen, Taste an NVDA weitergeben
				self._schichtBeenden(leise=True)
				return None
			return self.script_schichtTaste
		except Exception:
			log.error("NVZoom: Fehler in der Lupen-Schicht", exc_info=True)
			self._schichtBeenden(leise=True)
			return None

	def _zoomPerTastencode(self, gesture):
		"""NVDA+Umschalt+Plus/Minus auch auf Tastaturen, auf denen "=" nicht auf der Plus-Taste liegt (deutsch): am Tastencode erkannt."""
		try:
			import keyboardHandler

			if not isinstance(gesture, keyboardHandler.KeyboardInputGesture):
				return None
			aktion = logik.zoomPerTastencode(gesture.vkCode, gesture.modifierNames)
			return getattr(self, "script_" + aktion) if aktion else None
		except Exception:
			log.debugWarning("NVZoom: Plus/Minus am Tastencode nicht geprüft", exc_info=True)
			return None

	def script_schichtTaste(self, gesture) -> None:
		"""Führt die Aktion der gedrückten Schicht-Taste aus (ohne Dekorator: erscheint nicht in "Eingaben zuweisen")."""
		taste = logik.schichtTaste(gesture.normalizedIdentifiers)
		if taste is None:
			self._schichtBeenden()
			ui.message(_("Unbekannte Taste. Lupen-Schicht verlassen. Mit der Einstiegstaste und H hören Sie die Tasten."))
			return
		if taste.aktion == "bald":
			self._schichtBeenden()
			ui.message(_("{name}: kommt bald").format(name=_(taste.text)))
			return
		if taste.aktion == "ende":
			self._schichtBeenden()
			ui.message(_("Lupen-Schicht beendet"))
			return
		if taste.aktion != "schichtHilfe":
			self._schichtKurzHilfe = False  # nur H direkt nach H sagt alle Tasten
		if taste.offen:
			self._schichtBenutzt = True
			self._schichtZeitgeber(logik.SCHICHT_OFFEN_MS)  # Zoom-Pfeile: kurz offen lassen, damit man mehrmals zoomen kann
		else:
			self._schichtBeenden(leise=True)
		try:
			getattr(self, "script_" + taste.aktion)(gesture)
			self._hinweisWennAus(taste.aktion)
		except Exception:
			log.error(f"NVZoom: Aktion {taste.aktion} in der Lupen-Schicht schlug fehl", exc_info=True)
			self._schichtBeenden(leise=True)

	def _hinweisWennAus(self, aktion: str) -> None:
		"""Einstellung geändert, aber die Lupe ist aus: sagen, warum man nichts sieht (Rückmeldung 27.10.: "Tasten funktionieren nicht")."""
		if aktion in logik.NUR_MIT_LUPE and self._dll is not None and not self._laeuft():
			ui.message(_("NVZoom ist aus. Einschalten: NVDA+Umschalt+W."))

	@script(
		description=_("NVZoom: Alle Tasten (die Tasten der Lupen-Schicht ansagen)"),
		category=_CATEGORY,
	)
	def script_schichtHilfe(self, gesture) -> None:
		"""H einmal: Kurzhilfe (die Schicht bleibt dafür offen); H gleich danach noch einmal: alle Tasten."""
		voll = self._schichtKurzHilfe
		self._schichtKurzHilfe = False
		if voll:
			ui.message(_anzeige(logik.schichtHilfeText(() if self._kiAn() else ("kiBeschreiben", "kiFrage"))))
			return
		self._schichtKurzHilfe = True
		self._schichtAktiv = True
		self._schichtBenutzt = True
		self._schichtZeitgeber(logik.SCHICHT_LEERLAUF_MS)
		ui.message(_anzeige(logik.schichtHilfeKurz()))

	# --- Schrift neu zeichnen (xFont-Prinzip) ---
	#
	# NVDA kennt Text, Schriftart, Größe, Stil, Farbe und die Lage der Zeichen. Das Add-on sammelt daraus Läufe (ein Stück Text gleicher Formatierung auf einer
	# Zeile) und schickt sie der Maschine, die den Text in der Vergrößerung mit DirectWrite scharf neu zeichnet (Details: lupenmaschine.h, logik.py).
	# Das Sammeln ist als Generator gebaut: der Timer-Takt arbeitet höchstens 30 ms an der Liste, dann ist der nächste Takt dran. NVDA hängt so nie.
	# Geht etwas schief (kein Text-Zugriff, Fehler der Anwendung), gibt es keine Läufe: das Pixelbild bleibt, und das ist immer richtig.

	def _textNeuVerfuegbar(self) -> bool:
		return self._dll is not None and bool(getattr(self._dll, "textNeuVerfuegbar", False))

	def _textNeuSoll(self) -> bool:
		"""Soll Text neu schreiben laufen? Nein, solange es ruht (TEXT_NEU_FREIGEGEBEN); gespeicherte Werte werden ignoriert."""
		return (TEXT_NEU_FREIGEGEBEN and bool(self._einstellungen["textNeu"])) or self._webSchriftSoll()

	_webFaden = None
	_webFadenNeben = None
	_webNeben = None  # zweites Programm in der Ansicht: (Fenster, über UI Automation)
	_webNebenAlt = (None, [])  # dessen zuletzt gelesene Läufe
	_webFenster = 0  # Fenster unter der Ansicht, dessen Text gelesen wird (0 = keines)
	_webUia = False  # über UI Automation fragen (Word, Editor ...) statt über die Schnittstelle der Browser
	_webGeprueft = 0.0
	_webNachlesen = 0.0
	_webNachgelesen = False
	_webVerspaetet = False
	_webGerolltGesehen = 0
	_webStandGelesen = None  # Bildstand beim letzten Lesen: unverändert = nur neue Fläche lesen
	_webGerolltGelesen = 0
	_webGerolltZuvor = 0

	def _webSchriftSoll(self) -> bool:
		"""Schrift im Browser neu zeichnen? Bei "Scharf" ab 2-fach, wenn unter der Ansicht ein Fenster liegt, das man nach seinem Text fragen kann (Browser, seit 0.2.39 auch andere Programme)."""
		return bool(self._webFenster) and int(self._einstellungen["glaettung"]) == 3

	def _pruefeWebFenster(self, jetzt: float) -> None:
		if jetzt - self._webGeprueft < 0.1:
			return
		self._webGeprueft = jetzt
		fenster, uia = 0, False
		ausschnitt = self._holeAusschnitt() if float(self._dll.lm_holeZoom()) >= logik.TEXT_NEU_ZOOM_MIN and not self._uebersichtAn else None
		if ausschnitt is not None:
			fenster, uia, prozess = _fensterFuerText((ausschnitt[0] + ausschnitt[2]) // 2, (ausschnitt[1] + ausschnitt[3]) // 2)
			neben = None
			if fenster:  # zwei Programme nebeneinander: auch das zweite lesen
				b, hoehe = ausschnitt[2] - ausschnitt[0], ausschnitt[3] - ausschnitt[1]
				orte = [_fensterFuerText(ausschnitt[0] + b * x // 8, ausschnitt[1] + hoehe * y // 8)[:2] for x, y in ((1, 4), (7, 4), (4, 1), (4, 7), (1, 1), (7, 1), (1, 7), (7, 7))]
				neben = logik.nebenFenster((fenster, uia), orte)
			if neben != self._webNeben:
				self._webNeben = neben
				self._tnDraengt = True
		if fenster == self._webFenster:
			return
		vorher = self._webSchriftSoll()
		self._webFenster, self._webUia = fenster, uia
		if uia and hasattr(self._dll, "lm_setzeSchriftOrdner"):
			from . import uiaschrift
			ordner = _programmOrdner(prozess)
			uiaschrift.programmOrdner(ordner)
			self._dll.lm_setzeSchriftOrdner(ordner)
		if vorher != self._webSchriftSoll():
			self._setzeTextNeu()
		else:
			self._tnDraengt = True

	def _webLaeufe(self, ausschnitt, kern):
		"""Generator wie _sammleLaeufe, liest aber in eigenen Fäden direkt vom Programm (webschrift.py); gibt "warte", solange nichts Neues da ist. Liegt neben dem
		Programm in der Mitte ein zweites in der Ansicht, liest es ein zweiter Leser (28.12.2026)."""
		if self._webFaden is None:
			self._webFaden = webschrift.Faden()
		if self._webNeben and self._webFadenNeben is None:
			self._webFadenNeben = webschrift.Faden()
		quellen = [_WebQuelle(self._webFaden, self._webFenster, self._webUia)]
		if self._webNeben:
			quellen.append(_WebQuelle(self._webFadenNeben, *self._webNeben))
			if self._webNebenAlt[0] == self._webNeben:
				quellen[1].laeufe = self._webNebenAlt[1]  # bis Neues da ist: die Maschine prüft jede Zeile am Bild
		for q in quellen:
			q.beginne(ausschnitt, kern, self._tnStandBeiStart != self._webStandGelesen, self._webGerolltGelesen != self._webGerolltZuvor, next((a.hwnd for a in quellen if a is not q), 0))
		self._webStandGelesen, self._webGerolltZuvor = self._tnStandBeiStart, self._webGerolltGelesen
		ende = 0.0
		while True:
			neues = [q.schritt() for q in quellen]
			if any(neues):
				if len(quellen) > 1:
					self._webNebenAlt = (self._webNeben, quellen[1].laeufe)
				laeufe = [l for q in quellen for l in q.laeufe]
				if all(q.fertig for q in quellen):
					return laeufe
				if quellen[0].stand:  # nie nur das Nebenfenster zeigen
					yield ("zwischen", laeufe)
			if quellen[0].fertig:  # das Nebenfenster darf die Mitte nicht aufhalten: nach 2 s weiter, es liest inzwischen fertig
				ende = ende or time.monotonic() + 2.0
				if time.monotonic() > ende:
					return [l for q in quellen for l in q.laeufe]
			yield "warte"

	def _textNeuZuruecksetzen(self) -> None:
		self._tnGenerator = None
		self._tnGesendet = None  # zuletzt an die Maschine geschickte Läufe (Liste); None = noch nichts
		self._tnLetzterStart = 0.0
		self._tnPause = 0.0
		self._tnDraengt = True
		self._tnErstes = True
		self._tnAusschnittGesammelt = None
		self._tnAusschnittGesehen = None
		self._tnAusschnittSeit = 0.0
		self._tnBildStand = None
		self._tnBildStandSeit = 0.0
		self._tnWartet = False

	def _setzeTextNeu(self) -> None:
		"""Schrift neu zeichnen nach der Einstellung an oder aus (die Maschine hat es von sich aus aus)."""
		if not self._textNeuVerfuegbar():
			return
		an = self._textNeuSoll()
		wissen = self._textWissenSoll()
		self._setzeTextWissen(wissen)  # zuerst: sonst sind beim Umschalten kurz beide aus, und die Maschine erklärt alle Läufe für veraltet
		self._setzeFetteSchrift()
		self._dll.lm_setzeTextNeuAn(1 if an else 0)
		if not an and not wissen:
			self._dll.lm_setzeTextNeu(None, 0)
		self._textNeuZuruecksetzen()

	def _setzeFetteSchrift(self) -> None:
		if hasattr(self._dll, "lm_setzeTextNeuFett"):
			self._dll.lm_setzeTextNeuFett(1 if self._einstellungen["fetteSchrift"] else 0)

	def _textWissenSoll(self) -> bool:
		"""Läufe sammeln, auch wenn Schrift neu zeichnen aus ist? Ja bei Filter zweifarbig (Textwissen trennt dicke Striche von Flächen); sonst kostet es nichts."""
		return logik.textWissenNoetig(
			bool(getattr(self._dll, "textWissenVerfuegbar", False)) and self._textNeuVerfuegbar(), int(self._einstellungen["filter"]),
		)

	def _setzeTextWissen(self, wissen: bool) -> None:
		if getattr(self._dll, "textWissenVerfuegbar", False):
			self._dll.lm_setzeTextWissen(1 if wissen else 0)
		self._tnWissenGesetzt = wissen

	def _holeAusschnitt(self) -> tuple[int, int, int, int] | None:
		"""Der Ausschnitt, den die Lupe gerade zeigt (Desktop-Pixel); None, solange noch kein Bild gezeichnet wurde."""
		l, o, r, u = (ctypes.c_int(), ctypes.c_int(), ctypes.c_int(), ctypes.c_int())
		if not self._dll.lm_holeAusschnitt(ctypes.byref(l), ctypes.byref(o), ctypes.byref(r), ctypes.byref(u)):
			return None
		return (l.value, o.value, r.value, u.value)

	def _aktualisiereTextNeu(self) -> None:
		"""Wird bei jedem Timer-Takt gerufen: entscheidet, ob ein Sammeln beginnt, und arbeitet ein laufendes Sammeln im Zeitbudget ab."""
		if not self._textNeuVerfuegbar():
			return
		self._pruefeWebFenster(time.monotonic())
		wissen = self._textWissenSoll()
		if wissen != self._tnWissenGesetzt:  # Filter zweifarbig an oder aus gegangen
			self._setzeTextWissen(wissen)
			if not wissen and not self._textNeuSoll():
				self._dll.lm_setzeTextNeu(None, 0)
				self._textNeuZuruecksetzen()
		if not self._textNeuSoll() and not wissen:
			return
		jetzt = time.monotonic()
		try:
			if float(self._dll.lm_holeZoom()) < logik.TEXT_NEU_ZOOM_MIN or self._uebersichtAn:
				if self._tnGenerator is not None or self._tnGesendet:
					self._tnGenerator = None
					self._dll.lm_setzeTextNeu(None, 0)
					self._tnGesendet = []
				return
			ausschnitt = self._holeAusschnitt()
			if ausschnitt is None:
				return
			# Bei jedem Takt nur nachsehen (Ruhe erkennen). Das Abbild zum Lesebeginn fordert erst der Start eines Sammelns an - sonst wanderte es während
			# des Sammelns weiter, und alles Gelesene galt als veraltet (Befund B, 09.11.: Word zeigte "Schrift scharf" nie).
			nurNachsehen = getattr(self._dll, "lm_holeBildStandNur", None)
			stand = int(nurNachsehen()) if nurNachsehen is not None else int(self._dll.lm_holeBildStand())
			if stand != self._tnBildStand:
				self._tnBildStand, self._tnBildStandSeit = stand, jetzt
			if ausschnitt != self._tnAusschnittGesehen:
				self._tnAusschnittGesehen, self._tnAusschnittSeit = ausschnitt, jetzt
			if self._tnGenerator is None:
				info = LmTextNeuInfo()
				self._dll.lm_holeTextNeuInfo(ctypes.byref(info))
				gerollt = int(self._dll.lm_holeTextNeuGerollt()) if self._webFenster and hasattr(self._dll, "lm_holeTextNeuGerollt") else 0
				if gerollt != self._webGerolltGesehen and jetzt - self._tnBildStandSeit >= logik.TEXT_NEU_RUHE_S:
					self._webGerolltGesehen = gerollt   # gescrollt und wieder ruhig: am Rand fehlen neue Zeilen
					self._tnDraengt = True
				if self._webFenster and self._tnBildStand != self._webStandGelesen and jetzt - self._tnBildStandSeit >= 0.5 and jetzt - self._tnLetzterStart >= 2.5:
					self._tnDraengt = True   # etwas hat sich geändert, ohne bekannte Zeilen zu berühren: vielleicht steht dort neuer Text
				if self._webFenster and self._webNachlesen and jetzt >= self._webNachlesen:
					# Der Browser meldet Lagen nach dem Scrollen manchmal verspätet: die Maschine lehnt falsch liegende Zeilen ab - einmal nachlesen
					self._webNachlesen = 0.0
					if info.abgelehnt > 0 or self._webVerspaetet or gerollt != self._webGerolltGelesen:
						self._tnDraengt, self._webNachgelesen = True, True
				noetig = logik.textNeuSammelnNoetig(
					jetzt, self._tnLetzterStart, self._tnPause, self._tnErstes, self._tnDraengt,
					ausschnitt != self._tnAusschnittGesammelt, jetzt - self._tnAusschnittSeit >= logik.TEXT_NEU_RUHE_S,
					info.veraltet > 0, jetzt - self._tnBildStandSeit >= logik.TEXT_NEU_RUHE_S,
					logik.ausserhalbGelesen(ausschnitt, self._tnAusschnittGesammelt),
				)
				# Etwas wartet aufs Neulesen (veraltet, Ansicht gewandert): schnell weitertakten statt 100-ms-Ruhetakt (siehe _beiTimer)
				self._tnWartet = bool(self._tnGesendet) and not noetig and jetzt >= self._tnPause and (
					ausschnitt != self._tnAusschnittGesammelt or (info.veraltet > 0 and jetzt - self._tnLetzterStart < 2.0))
				if not noetig:
					return
				self._tnWartet = False
				self._tnLetzterStart, self._tnDraengt, self._tnErstes = jetzt, False, False
				self._tnStandBeiStart = int(self._dll.lm_holeBildStand())  # fordert das Abbild zu genau diesem Stand an
				self._tnAusschnittGesammelt = ausschnitt
				self._webGerolltGelesen = gerollt
				self._tnFokusBeiStart = api.getFocusObject()
				self._tnDauer = 0.0
				weit = logik.erweiterterAusschnitt(ausschnitt) or ausschnitt
				self._tnGenerator = self._webLaeufe(webschrift.weiterAusschnitt(ausschnitt), ausschnitt) if self._webSchriftSoll() else self._sammleLaeufe(weit, ausschnitt)
			self._tnSchritt(ausschnitt)
		except Exception:
			self._tnGenerator = None
			self._tnPause = jetzt + logik.TEXT_NEU_FEHLER_PAUSE_S
			if jetzt - self._letzterLog >= _LOG_ABSTAND_S:
				self._letzterLog = jetzt
				log.error("NVZoom: Fehler beim Sammeln der Schrift (Neuzeichnen)", exc_info=True)

	def _tnSchritt(self, ausschnitt) -> None:
		"""Arbeitet das laufende Sammeln höchstens TEXT_NEU_BUDGET_S ab; ist es fertig, werden die Läufe (bei Änderung) an die Maschine geschickt."""
		anfang = time.monotonic()
		while True:
			try:
				wert = next(self._tnGenerator)
			except StopIteration as ende:
				self._tnGenerator = None
				self._tnDauer += time.monotonic() - anfang
				self._tnFertig(ende.value, ausschnitt)
				return
			if isinstance(wert, tuple) and wert and wert[0] == "zwischen":
				self._tnZwischenstand(wert[1], ausschnitt)
			if wert == "warte" or time.monotonic() - anfang >= logik.TEXT_NEU_BUDGET_S:
				self._tnDauer += time.monotonic() - anfang
				return

	def _tnFertig(self, laeufe, ausschnitt) -> None:
		jetzt = time.monotonic()
		if laeufe is None:  # abgebrochen (Fokus gewechselt): bald neu
			self._tnDraengt = True
			return
		self._tnZeilenMax = logik.naechstesZeilenLimit(self._tnZeilenMax, self._tnDauer)
		laeufe = logik.begrenzeLaeufe(laeufe, ausschnitt)
		info = LmTextNeuInfo()
		self._dll.lm_holeTextNeuInfo(ctypes.byref(info))
		if logik.laeufeGeaendert(laeufe, self._tnGesendet) or info.veraltet > 0:
			self._schickeTextLaeufe(laeufe, self._tnStandBeiStart)
			self._tnGesendet = list(laeufe)
		if self._webFenster:
			# Der Browser meldet die Lagen nach dem Scrollen bis zu einer Sekunde verspätet: bald noch einmal nachsehen (kostet dann nur drei Fragen)
			self._webVerspaetet = bool(self._webFaden is not None and self._webFaden.nochmal)  # der Leser begrenzt das selbst
			self._webNachlesen = jetzt + 0.2 if self._webVerspaetet or not self._webNachgelesen else 0.0
			self._webNachgelesen = False
		if not laeufe:
			self._tnPause = jetzt + 0.5  # nichts zu zeichnen (kein Text-Zugriff, anderes Programm): nicht dauernd nachsehen

	def _tnZwischenstand(self, laeufe, ausschnitt) -> None:
		"""Die Zeilen der Ansicht sind gelesen (der Rand noch nicht): gleich schicken, damit die Lupe nicht auf den ganzen Rand wartet (16.11.)."""
		laeufe = logik.begrenzeLaeufe(laeufe, ausschnitt)
		if not laeufe:
			return
		info = LmTextNeuInfo()
		self._dll.lm_holeTextNeuInfo(ctypes.byref(info))
		schonDa = self._tnGesendet is not None and set(laeufe) <= set(self._tnGesendet)  # die Ansicht ist schon so scharf: nichts schicken
		if info.veraltet > 0 or not schonDa:
			self._schickeTextLaeufe(laeufe, self._tnStandBeiStart)
			self._tnGesendet = list(laeufe)

	def _schickeTextLaeufe(self, laeufe, stand: int) -> None:
		feld = (LmTextLauf * max(1, len(laeufe)))()
		for i, l in enumerate(laeufe):
			e = feld[i]
			e.x, e.y, e.breite, e.hoehe, e.grundlinie = l.x, l.y, l.breite, l.hoehe, l.grundlinie
			e.schriftPx, e.gewicht, e.kursiv, e.farbe, e.grund = l.schriftPx, l.gewicht, l.kursiv, l.farbe, l.grund
			e.schriftart, e.text = l.schriftart, l.text
		self._dll.lm_setzeTextNeuMitStand(feld, len(laeufe), int(stand))

	def _holeTextInfoFuerTextNeu(self):
		"""(TextInfo an der Schreibmarke, Objekt) des Dokuments oder Textfelds mit dem Fokus; (None, None), wenn es keinen Text-Zugriff gibt."""
		fehler = (NotImplementedError, RuntimeError, LookupError, COMError, ValueError, AttributeError, TypeError)
		gesehen = []
		for objekt in (api.getCaretObject(), api.getFocusObject()):
			if objekt is None or any(objekt is g for g in gesehen):
				continue
			gesehen.append(objekt)
			klasse = getattr(objekt, "TextInfo", None)
			if klasse is None or issubclass(klasse, NVDAObjectTextInfo):
				continue  # Objekte ohne eigenen Text (Schalter usw.)
			try:
				return objekt.makeTextInfo(textInfos.POSITION_CARET), objekt
			except fehler:
				continue
		return None, None

	@staticmethod
	def _dpiFuer(objekt) -> int:
		"""DPI des Fensters (96 bei 100 %, 192 bei 200 % Skalierung); 96, wenn nicht bestimmbar."""
		try:
			wurzel = getattr(objekt, "rootNVDAObject", None) or objekt
			fenster = int(getattr(wurzel, "windowHandle", 0) or 0)
			benutzer = ctypes.windll.user32
			dpi = int(benutzer.GetDpiForWindow(ctypes.c_void_p(fenster))) if fenster else 0
			if dpi <= 0:
				dpi = int(benutzer.GetDpiForSystem())
		except Exception:
			dpi = 0
		return dpi if dpi > 0 else 96

	@staticmethod
	def _teilRechteck(zeile, anfang: int, ende: int):
		"""Rechteck (links, oben, rechts, unten) der Zeichen anfang bis ende der Zeile; None, wenn das Bewegen oder die Rechtecke nicht klappen."""
		stueck = zeile.copy()
		stueck.collapse()
		if anfang > 0 and stueck.move(textInfos.UNIT_CHARACTER, anfang) != anfang:
			return None
		if stueck.move(textInfos.UNIT_CHARACTER, ende - anfang, endPoint="end") != ende - anfang:
			return None
		return logik.rechteckVereinigung(stueck.boundingRects)

	def _laeufeDerZeile(self, zeile, box, formatKonfig, dpi: int) -> list:
		"""Die Läufe einer Zeile: Text und Formatierung über getTextWithFields, Rechteck je Lauf (ganze Zeile oder Teilbereich über Zeichen-Bewegen)."""
		felder = zeile.getTextWithFields(formatKonfig)
		stuecke = logik.zerlegeZeile(logik.felderZuElementen(felder))
		if not stuecke:
			return []
		rohtext = "".join(e for e in felder if isinstance(e, str))
		volltext = rohtext.rstrip("\r\n")
		# Endet die Zeile mit einem Umbruch, schließt das Zeilen-Rechteck (z. B. Notepad unter Windows 11) dessen Zeichenzelle mit ein: dann nur die sichtbaren Zeichen messen
		mitUmbruch = len(volltext) < len(rohtext)
		ergebnis = []
		for stueck in stuecke[:12]:  # mehr Formatwechsel je Zeile: der Rest bleibt Pixelbild
			if stueck.format.unbrauchbar or not stueck.format.art:
				continue
			if len(stuecke) == 1 and stueck.anfang == 0 and stueck.ende >= len(volltext) and not mitUmbruch:
				rechteck = box
			else:
				rechteck = self._teilRechteck(zeile, stueck.anfang, stueck.ende)
			lauf = logik.laufAusStueck(stueck, rechteck, dpi)
			if lauf is not None and lauf.hoehe > 1.9 * lauf.schriftPx:
				# Browser: eine "Zeile" von NVDA kann mehrere umbrochene Bildschirmzeilen enthalten (Rechteck doppelt so hoch wie die Schrift)
				teile = self._bildschirmZeilen(zeile, stueck, lauf.hoehe)
				if teile:
					for teil, teilRechteck in teile:
						teilLauf = logik.laufAusStueck(teil, teilRechteck, dpi)
						if teilLauf is not None:
							ergebnis.append(teilLauf)
					continue
			if lauf is not None:
				ergebnis.append(lauf)
		return ergebnis

	def _bildschirmZeilen(self, zeile, stueck, gesamtHoehe: int):
		"""Teilt ein Stück an den Umbrüchen des Bildschirms (Oberkante der Zeichen springt): Liste (Teilstück, Rechteck); None, wenn es eine Zeile ist oder etwas nicht klappt."""
		erst = self._teilRechteck(zeile, stueck.anfang, stueck.anfang + 1)
		if erst is None:
			return None
		h1 = erst[3] - erst[1]
		if h1 <= 0 or gesamtHoehe < 1.6 * h1:
			return None

		def oben(i: int):
			r = self._teilRechteck(zeile, i, i + 1)
			return None if r is None else r[1]

		grenzen = []
		start, top = stueck.anfang, erst[1]
		for _ in range(8):
			unten = oben(stueck.ende - 1)
			if unten is None:
				return None
			if unten <= top + h1 / 2:
				break
			lo, hi = start, stueck.ende - 1  # oben(lo) liegt in der Zeile, oben(hi) schon darunter
			while hi - lo > 1:
				mitte = (lo + hi) // 2
				o = oben(mitte)
				if o is None:
					return None
				if o <= top + h1 / 2:
					lo = mitte
				else:
					hi = mitte
			grenzen.append(hi)
			start, top = hi, oben(hi)
			if top is None:
				return None
		else:
			return None  # mehr als 8 Bildschirmzeilen: Pixelbild lassen
		ergebnis = []
		for teil in logik.teileStueck(stueck, grenzen):
			rc = self._teilRechteck(zeile, teil.anfang, teil.ende)
			if rc is None:
				return None
			ergebnis.append((teil, rc))
		return ergebnis or None

	_tnStartArt = ""  # für den Testhelfer: womit das letzte Sammeln begann

	def _textInfoInDerAnsicht(self, info, objekt, ausschnitt):
		"""Startpunkt fürs Sammeln: die Schreibmarke, wenn ihre Zeile in der Ansicht liegt; sonst (z. B. nach Blättern mit Rad oder Bildlaufleiste - die Schreibmarke
		bleibt dabei stehen) der Text in der Mitte der Ansicht. Kann die Anwendung keinen Text an einem Punkt liefern, bleibt es bei der Schreibmarke."""
		fehler = (NotImplementedError, RuntimeError, LookupError, COMError, ValueError, AttributeError, TypeError)
		try:
			zeile = info.copy()
			zeile.expand(textInfos.UNIT_LINE)
			box = logik.rechteckVereinigung(zeile.boundingRects)
			if box and logik.lageZurAnsicht(box, ausschnitt) == logik.ZEILE_SICHTBAR:
				self._tnStartArt = "Schreibmarke"
				return info
		except fehler:
			pass
		mx, my = (ausschnitt[0] + ausschnitt[2]) // 2, (ausschnitt[1] + ausschnitt[3]) // 2
		try:
			import locationHelper

			mitte = locationHelper.Point(mx, my)
			self._tnStartArt = "Mitte der Ansicht"
			return objekt.makeTextInfo(mitte)
		except (*fehler, ImportError) as e:
			grund = type(e).__name__
		# Browser-Puffer (Lesemodus) kennen keinen Punkt, wohl aber das Objekt an diesem Punkt
		try:
			from NVDAObjects import NVDAObject

			anPunkt = NVDAObject.objectFromPoint(mx, my)
			if anPunkt is not None:
				ergebnis = objekt.makeTextInfo(anPunkt)
				self._tnStartArt = "Objekt in der Mitte der Ansicht"
				return ergebnis
		except (*fehler, ImportError) as e:
			grund += f", Objekt: {type(e).__name__}"
		self._tnStartArt = f"Schreibmarke (Mitte der Ansicht nicht möglich: {grund})"
		return info

	def _sammleLaeufe(self, ausschnitt, kern=None):
		"""Generator: sammelt die Zeilen um die Schreibmarke bzw. den Fokus, die im Ausschnitt liegen (nach oben und unten, bis die Zeilen außerhalb liegen).
		Gibt nach jeder Zeile die Kontrolle ab (yield None). Rückgabe (StopIteration.value): Liste der Läufe, None bei Abbruch (Fokus gewechselt).
		kern (16.11.): die Ansicht selbst (ausschnitt ist dann der erweiterte Ausschnitt). Dann werden ZUERST die sichtbaren Zeilen gelesen und als
		Zwischenstand gemeldet (yield ("zwischen", laeufe)) - die Lupe zeigt sie sofort scharf -, erst danach der Rand darüber und darunter."""
		fehler = (NotImplementedError, RuntimeError, LookupError, COMError, ValueError, AttributeError, TypeError)
		info, objekt = self._holeTextInfoFuerTextNeu()
		if info is None:
			return []
		dpi = self._dpiFuer(objekt)
		info = self._textInfoInDerAnsicht(info, objekt, kern or ausschnitt)
		formatKonfig = _FormatKonfig()
		ergebnis = []
		flaechen = [kern, ausschnitt] if kern and tuple(kern) != tuple(ausschnitt) else [ausschnitt]
		# je Richtung: [Zeile (ausgedehnt) oder None = fertig, Rechteck der Zeile (zwischengespeichert), gelesene Zeilen]
		laeufer = {}
		for richtung in (1, -1):
			zeile = info.copy()
			try:
				zeile.expand(textInfos.UNIT_LINE)
				if richtung < 0:
					zeile.collapse()
					if zeile.move(textInfos.UNIT_LINE, -1) == 0:
						zeile = None
					else:
						zeile.expand(textInfos.UNIT_LINE)
			except fehler:
				zeile = None
			laeufer[richtung] = [zeile, None, 0]
		for nr, flaeche in enumerate(flaechen):
			for richtung in (1, -1):
				zustand = laeufer[richtung]
				while zustand[0] is not None and zustand[2] < self._tnZeilenMax:
					if api.getFocusObject() is not self._tnFokusBeiStart:
						return None
					zeile = zustand[0]
					if zustand[1] is None:
						try:
							zustand[1] = logik.rechteckVereinigung(zeile.boundingRects) or ()
						except fehler:
							zustand[0] = None  # diese Anwendung liefert keine Rechtecke: nichts neu zeichnen
							break
					box = zustand[1]
					lage = logik.lageZurAnsicht(box, flaeche) if box else logik.ZEILE_NEBEN
					if (richtung > 0 and lage == logik.ZEILE_UNTER) or (richtung < 0 and lage == logik.ZEILE_UEBER):
						if nr == len(flaechen) - 1:
							zustand[0] = None
						break  # (vor der letzten Fläche bleibt die Zeile stehen: sie liegt vielleicht im Rand)
					if lage == logik.ZEILE_SICHTBAR:
						try:
							ergebnis.extend(self._laeufeDerZeile(zeile, box, formatKonfig, dpi))
						except fehler:
							log.debugWarning("NVZoom: Zeile für das Neuzeichnen nicht lesbar", exc_info=True)
					zustand[2] += 1
					yield None
					try:
						zeile.collapse()
						if zeile.move(textInfos.UNIT_LINE, richtung) == 0:
							zustand[0] = None
						else:
							zeile.expand(textInfos.UNIT_LINE)
							zustand[1] = None
					except fehler:
						zustand[0] = None
			if nr < len(flaechen) - 1 and (laeufer[1][0] is not None or laeufer[-1][0] is not None):
				yield ("zwischen", list(ergebnis))  # die Ansicht ist gelesen, der Rand fehlt noch
		return ergebnis

	def _textNeuTestlauf(self, zeilen: int = 30) -> dict:
		"""NUR FÜR DEN TESTHELFER (probe/windows/testhelfer): sammelt einmal vollständig (ohne Zeitbudget, ohne an die Maschine zu schicken) und berichtet,
		was gefunden wurde. So sieht man in Notepad, Word, Edge, was NVDA hergibt. Fehler werden mit zurückgegeben statt abgefangen."""
		aus: dict = {}
		self._tnFokusBeiStart = api.getFocusObject()
		self._tnZeilenMax = max(1, int(zeilen))
		ausschnitt = self._holeAusschnitt() if self._laeuft() and self._textNeuVerfuegbar() else None
		if ausschnitt is None:
			breite = ctypes.windll.user32.GetSystemMetrics(0)
			hoehe = ctypes.windll.user32.GetSystemMetrics(1)
			ausschnitt = (0, 0, breite, hoehe)
		aus["ausschnitt"] = ausschnitt
		info, objekt = self._holeTextInfoFuerTextNeu()
		aus["textInfo"] = f"{type(info).__name__} von {type(objekt).__name__}" if info is not None else None
		if info is None:
			return aus
		aus["dpi"] = self._dpiFuer(objekt)
		start = time.monotonic()
		erzeuger = self._sammleLaeufe(ausschnitt)
		schritte = 0
		laeufe = None
		try:
			while True:
				next(erzeuger)
				schritte += 1
		except StopIteration as ende:
			laeufe = ende.value
		except Exception:
			import traceback

			aus["fehler"] = traceback.format_exc()
		aus["dauerMs"] = round((time.monotonic() - start) * 1000, 1)
		aus["start"] = self._tnStartArt
		try:  # eine Zeile aus der Mitte der Ansicht im Rohzustand: Rechteck, Lage, Text und Formatfelder (zeigt, warum Zeilen verworfen werden)
			probe = self._textInfoInDerAnsicht(info, objekt, ausschnitt).copy()
			probe.expand(textInfos.UNIT_LINE)
			box = logik.rechteckVereinigung(probe.boundingRects)
			felder = probe.getTextWithFields(_FormatKonfig())
			roh = []
			for e in felder[:12]:
				if isinstance(e, str):
					roh.append(e[:80])
				elif getattr(e, "command", None) == "formatChange":
					roh.append({k: str(v)[:60] for k, v in e.field.items() if k.startswith(("font", "color", "background", "bold", "italic"))})
			aus["probeZeile"] = {"box": box, "lage": logik.lageZurAnsicht(box, ausschnitt) if box else None, "roh": roh,
				"stuecke": [(s.text, s.format.art, s.format.unbrauchbar) for s in logik.zerlegeZeile(logik.felderZuElementen(felder))][:6]}
		except Exception as e:
			aus["probeZeile"] = f"{type(e).__name__}: {e}"
		aus["zeilen"] = schritte
		if laeufe is not None:
			aus["anzahl"] = len(laeufe)
			aus["laeufe"] = [l._asdict() for l in laeufe[:25]]
		return aus

	# --- Aufräumen ---

	def terminate(self) -> None:
		"""Beim Beenden oder Neustart von NVDA (und beim Neuladen der Add-ons). Rückmeldung 11.11.: "Wenn ich die Lupe laufen habe und NVDA beende, läuft
		die Lupe weiter." Bis 0.1.1 liefen die Aufräumschritte ohne eigenen Schutz nacheinander und lm_stop kam ganz am Ende: scheiterte EIN Schritt
		davor, brach terminate ab, die Maschine lief weiter (NVDA fängt die Ausnahme still ab und beendet sich trotzdem). Jetzt hat jeder Schritt
		seinen eigenen Schutz und die Maschine wird IMMER angehalten (Ansicht, Teilung und Vergrößerung zurück, Fenster weg). Letztes Netz:
		_notStopp beim Ende des Prozesses (atexit)."""
		self._kameraSchliessen()
		if self._kameraTeilenVorher is not None:  # NVDA sichert seine Einstellungen gleich danach
			self._einstellungen["teilungAutomatisch"] = self._kameraTeilenVorher
			self._kameraTeilenVorher = None
		if self._sprachHoerer is not None:
			self._sprachHoerer.stopp()  # Mikrofon zu
			self._sprachHoerer = None
		if self._webFaden is not None:
			self._webFaden.beenden()
			self._webFaden = None
		if self._webFadenNeben is not None:
			self._webFadenNeben.beenden()
			self._webFadenNeben = None
		global _plugin
		for seite in _EINSTELLUNGSSEITEN:
			try:
				gui.settingsDialogs.NVDASettingsDialog.categoryClasses.remove(seite)
			except ValueError:
				pass
		try:
			config.post_configProfileSwitch.unregister(self._beiProfilwechsel)
		except Exception:
			pass
		try:
			import inputCore

			inputCore.decide_executeGesture.unregister(self._beiGeste)
		except Exception:
			pass
		if _plugin is self:
			_plugin = None
		try:
			for name, schritt in (
				("Bedienfenster", self._bedienfensterAufraeumen),
				("Schicht", lambda: self._schichtBeenden(leise=True)),
				("Hinweis", self._hinweisFenster.abbauen),
				("Komfort", self._komfortAufraeumen),
				("Programme", self._programmeAufraeumen),
				("KI-Hilfe", self._kiAufraeumen),
				("Suchtreffer", self._suchtreffer.abmelden),
				("Mitlesen", self._mitleser.aufraeumen),  # Marke weg, Anmeldungen weg
				("Lesewerkzeuge", self._leseAufraeumen),  # Fenster zu, Überwachung aus
				("Kontextansicht", self._kontextAufraeumen),  # Kasten aus
				("Einfrieransichten", self._einfrierAufraeumen),  # Dialog und Menüeintrag weg
				("Lupenbild", self._lupenbildAufraeumen),  # wartendes Lupenbild verwerfen
				("Zeitgeber", self._stoppeTimer),
			):
				try:
					schritt()
				except Exception:
					log.error(f"NVZoom: beim Beenden nicht aufgeräumt: {name}", exc_info=True)
		finally:
			self._maschineAnhalten()
		super().terminate()

	def _bedienfensterAufraeumen(self) -> None:
		self._menueEntfernen()
		if self._fenster is not None:
			fenster, self._fenster = self._fenster, None
			fenster.endgueltig = True
			fenster.Close()

	def _maschineAnhalten(self) -> None:
		"""Beim Beenden: Ansicht, Teilung und Ausnahmen zurück, dann die Maschine anhalten - jedes für sich geschützt, lm_stop kommt immer."""
		global _notStoppDll
		if self._dll is None:
			return
		try:
			self._beendeAnsichtUndAusnahmen()
		except Exception:
			log.error("NVZoom: Ansicht/Teilung beim Beenden nicht zurückgesetzt", exc_info=True)
		try:
			self._dll.lm_stop()
			if _notStoppDll is self._dll:  # angehalten: das Netz beim Prozessende wird nicht mehr gebraucht
				_notStoppDll = None
		except Exception:
			log.error("NVZoom: lm_stop schlug fehl", exc_info=True)
