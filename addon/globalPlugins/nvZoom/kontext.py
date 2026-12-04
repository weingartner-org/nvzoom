# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Kontextansicht (wie ZoomTexts "kontextbezogene Ansicht"): Steht der Fokus an einer Stelle, zu der woanders auf dem Bildschirm wichtige
# Zusatzinformation steht, zeigt die Lupe diese automatisch in einem Kasten, solange der Fokus dort ist. Der Kasten ist der vierte Einfrier-Kasten der
# Maschine (Index 3, siehe einfrieren.KONTEXT_INDEX): Solange die Kontextansicht an ist, haben die eigenen Einfrieransichten also höchstens drei.
#
# Regeln (je Regel einzeln abschaltbar):
#  - Excel:   Fokus in einer Tabellenzelle (appModule excel, Rolle TABLECELL) -> Namenfeld und Bearbeitungsleiste (Formelleiste).
#  - Suche:   Fokus in einer Ergebnisliste der Startmenü-/Windows-Suche -> das Suchfeld (damit man sieht, was man getippt hat).
#  - Dialog:  Fokus auf einer Schaltfläche (OK, Abbrechen, Ja, Nein ...) in einem Dialog -> der Meldungstext des Dialogs (statische Texte).
#  - Word:    Schreibmarke in kommentiertem Text (appModule winword) -> die Kommentarkarte neben der Schreibmarke (Spalte "Sidetrack" rechts neben der
#             Seite, im echten Word gemessen), sonst der Überarbeitungsbereich. Ob die Schreibmarke in kommentiertem Text steht, liest man aus den
#             Formatfeldern der Schreibmarke ("comment", wie NVDA Kommentare ansagt); ohne gefundenes Rechteck: kein Kasten.
#    Windows 11: Der Fokus bleibt in der Suche IMMER im Suchfeld, Windows markiert das Ergebnis nur ("selection"). Darum gilt die Suche-Regel auch bei Fokus
#    im Suchfeld, sobald zuletzt eine Auswahl in der Suche gemeldet wurde (event_selection); der Kasten zeigt dann das Suchfeld, wenn die Lupe es nicht zeigt.
# Es wird nur bei einem Fokuswechsel (Ereignis) gesucht, nie dauernd; das Ergebnis merkt sich ein Zwischenspeicher je Fenster. Solange eine Regel
# gilt, führt der Takt der Lupe (alle halbe Sekunde) das Rechteck nach. Bei Lupe aus, Übersicht oder ausgenommener App zeigt die Kontextansicht nichts.
#
# Hier steht: die reine Logik (Regelwahl, Suche im Objektbaum mit Zeitbudget, Zwischenspeicher, Platz nahe beim Fokus ohne ihn zu verdecken),
# unten ohne NVDA geprüft:  python -I kontext.py
# Dazu das Mixin KontextMixin für die Klasse GlobalPlugin in __init__.py (wie komfort.py und einfrieren.py): Fokus-Ereignis, Takt, Schichttaste Umschalt+K
# und die Felder der Einstellungsseite (Gruppe "Kontextansicht"). Das Skript hat KEINEN @script-Dekorator: es gehört zur Schicht.

from __future__ import annotations

import time
from typing import NamedTuple

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

try:
	from . import einfrieren as ef
except ImportError:  # als Skript gestartet: einfrieren.py wird im Prüfteil nachgeladen
	ef = None

KONTEXT_INDEX = 3  # derselbe Wert wie einfrieren.KONTEXT_INDEX (im Prüfteil verglichen)
OHNE_NUMMER = 2  # Bit 2 von "standbild" in lm_setzeEinfrierAnsicht: Kasten ohne die Nummer oben links (sonst stünde dort fest "4")
REGELN = ("excel", "suche", "dialog", "word")
REGEL_NAMEN = {"excel": "Excel: Namenfeld und Bearbeitungsleiste", "suche": "Suche: Suchfeld", "dialog": "Dialog: Meldungstext", "word": "Word: Kommentarbereich"}
TAKT_S = 0.5  # so oft wird das Rechteck nachgeführt
SUCHE_BUDGET_S = 0.15  # so lange darf eine Suche im Objektbaum höchstens dauern
SUCHE_KNOTEN_MAX = 500
SUCHE_TIEFE_MAX = 8
POLSTER_PX = 3  # Rand um das Quellrechteck
GITTER_PX = 32  # Lage des Fokus wird auf dieses Gitter gerundet, damit der Kasten bei kleinen Bewegungen nicht zittert
ABSTAND_PX = 12  # Abstand des Kastens zum Fokus
GROSSER_FOKUS_ANTEIL = 0.35  # ein Fokus-Objekt, das mehr als so viel der Ausgabe füllt, zählt nicht als Rechteck (dann zählt der Punkt, dem die Lupe folgt)
SICHTBAR_ANTEIL = 0.9  # ist so viel des Ziels schon in der Lupe zu sehen, ist kein Kasten nötig (Einstellung "nur wenn nicht schon sichtbar")
EXCEL_LEISTE_KLASSEN = ("EXCEL<", "EXCEL6")  # unsicher: Fensterklassen von Namenfeld und Bearbeitungsleiste (im echten Excel prüfen: Testhelfer "kontext")
EXCEL_LEISTE_NAMEN = ("bearbeitungsleiste", "formelleiste", "formula bar", "namenfeld", "name box")  # unsicher: Namen der Objekte
EXCEL_UEBERSPRINGEN = ("EXCEL7", "NetUIHWND", "XLDESK")  # Fensterklassen, in die die Suche im Objektbaum nicht hinabsteigt (Tabellenblatt, Menüband)
SUCHE_APPS = ("searchhost", "searchapp", "searchui", "startmenuexperiencehost")  # unsicher: Prozessnamen der Windows-Suche (Windows 10 und 11)
SUCHFELD_ROLLE = "EDITABLETEXT"  # Windows 11: der Fokus bleibt im Suchfeld (Befund im echten NVDA), das Ergebnis ist nur markiert
SUCHE_AUSWAHL_S = 120.0  # so lange gilt eine gemeldete Auswahl in der Suche (jeder Fokuswechsel in ein anderes Programm hebt sie auf)
WORD_APPS = ("winword",)
WORD_ROLLEN = ("EDITABLETEXT", "DOCUMENT")
WORD_BEREICH_NAMEN = ("kommentare", "comments", "überarbeitungsbereich", "reviewing pane", "kommentar", "comment")  # unsicher: Name des Kommentarbereichs
WORD_BEREICH_ROLLEN_NICHT = ("BUTTON", "MENUITEM", "TAB", "TABCONTROL", "STATICTEXT", "CHECKBOX", "RADIOBUTTON", "MENUBUTTON", "SPLITBUTTON", "TOOLBAR", "MENUBAR")
WORD_BEREICH_MIN = (100, 150)  # Mindestbreite und -höhe des Bereichs; so fallen Schaltflächen und Gruppen des Menübands ("Kommentare") heraus
# Im echten Word (Microsoft 365, 26.10.) gemessen: die Kommentarspalte rechts neben der Seite ist eine GROUPING "Sidetrack" im Dokument (_WwG),
# jede Kommentarkarte ein Kind davon (GROUPING "gehostete Steuerung", Name je nach Sprache). Gezeigt wird die Karte neben der Schreibmarke.
WORD_SPALTE_NAMEN = ("sidetrack",)
SUCHE_ROLLEN = ("LISTITEM", "LIST", "TREEVIEWITEM", "TABLECELL", "LINK", "BUTTON")  # Ergebnisse der Suche (nicht das Suchfeld selbst)
DIALOG_KNOEPFE = frozenset((
	"ok", "abbrechen", "ja", "nein", "cancel", "yes", "no", "wiederholen", "retry", "ignorieren", "ignore", "schließen", "close", "fortfahren", "continue",
	"speichern", "nicht speichern", "save", "don't save", "abbruch", "beenden", "alle ja", "alle nein", "yes to all", "no to all",
))

CONFSPEC = {
	# Kontextansicht (kontext.py): ein Kasten in der Lupe mit Zusatzinformation vom anderen Ende des Bildschirms (Standard: an)
	"kontextAn": "boolean(default=True)",
	"kontextExcel": "boolean(default=True)",
	"kontextSuche": "boolean(default=True)",
	"kontextDialog": "boolean(default=True)",
		"kontextWord": "boolean(default=True)",
	"kontextNurFremd": "boolean(default=True)",  # nur zeigen, wenn die Zusatzinformation nicht schon in der Lupe zu sehen ist
	"kontextZoom": "float(min=0.0, max=16.0, default=0.0)",  # 0 = wie die Einfrieransichten (doppelte Lupenvergrößerung), sonst die Vergrößerung des Kastens
	"kontextPlatz": "integer(min=0, max=6, default=0)",  # 0 = automatisch nahe beim Fokus, 1 bis 6 = feste Stelle (Reihenfolge wie einfrieren.PLAETZE)
}
ZOOM_AUTO_NAME = "automatisch (wie bei den Einfrieransichten)"
PLATZ_AUTO_NAME = "automatisch, nahe beim Fokus"


class Fokus(NamedTuple):
	app: str  # Name des appModules in Kleinbuchstaben ("excel", "searchhost")
	rolle: str  # Name der NVDA-Rolle ("TABLECELL", "BUTTON")
	name: str
	klasse: str  # Fensterklasse
	imDialog: bool  # liegt in einem Dialog
	suchAuswahl: bool = False  # in der Windows-Suche wurde zuletzt ein Ergebnis markiert (UIA-Auswahl), während der Fokus im Suchfeld blieb
	imKommentar: bool = False  # Word: die Schreibmarke steht in kommentiertem Text


class Fenster(NamedTuple):
	hwnd: int
	klasse: str
	sichtbar: bool
	rect: tuple  # (links, oben, rechts, unten)


# ---------- Reine Logik ----------


def normName(text) -> str:
	"""Name einer Schaltfläche zum Vergleichen: Kleinbuchstaben, ohne &, ohne Auslassungspunkte, ohne doppelte Leerzeichen."""
	t = str(text or "").replace("&", "").replace("…", "").replace("...", "").lower()
	return " ".join(t.split())


def istDialogKnopf(name) -> bool:
	return normName(name) in DIALOG_KNOEPFE


def waehleRegel(f: Fokus, an: dict) -> str | None:
	"""Welche Regel gilt für diesen Fokus? an: {"excel": bool, "suche": bool, "dialog": bool, "word": bool}. None = keine."""
	app, rolle = (f.app or "").lower(), (f.rolle or "").upper()
	if app == "excel" and rolle == "TABLECELL":
		return "excel" if an.get("excel", True) else None
	if app in SUCHE_APPS and rolle in SUCHE_ROLLEN:
		return "suche" if an.get("suche", True) else None
	if app in SUCHE_APPS and rolle == SUCHFELD_ROLLE and f.suchAuswahl:  # Windows 11: Fokus im Suchfeld, Ergebnis nur markiert
		return "suche" if an.get("suche", True) else None
	if app in WORD_APPS and rolle in WORD_ROLLEN and f.imKommentar:
		return "word" if an.get("word", True) else None
	if rolle == "BUTTON" and f.imDialog and istDialogKnopf(f.name):
		return "dialog" if an.get("dialog", True) else None
	return None


def appAusgenommen(app, ausnahmen) -> bool:
	"""Steht die App (Name des appModules, z. B. "excel") in der Ausnahmeliste (Prozessnamen mit .exe, Kleinbuchstaben)?"""
	n = str(app or "").strip().lower()
	if not n:
		return False
	return n in ausnahmen or (n + ".exe") in ausnahmen


def suchfeldPasst(rolle, name, autoId="") -> bool:
	"""Ist das Objekt das Suchfeld der Windows-Suche? Ein Eingabefeld (Rolle EDITABLETEXT) oder ein Objekt mit "search" in der Automations-ID."""
	r, n, a = (rolle or "").upper(), normName(name), str(autoId or "").lower()
	if r == "EDITABLETEXT":
		return True
	return "search" in a and r in ("COMBOBOX", "EDITABLETEXT", "TEXTBOX")


def wortKommentarText(felder) -> str:
	"""Kommentartext aus den Feldern, die NVDA für die Schreibmarke in Word liefert (getTextWithFields: Formatfelder mit "comment"/"comments"; je nach
	Word-Zugang ein Text, eine Liste oder True). Leer = die Schreibmarke steht nicht in kommentiertem Text; "?" = kommentiert, Text unbekannt.
	Entscheidung: Es zählt nur, was NVDA selbst als Kommentar meldet (kein eigener Zugriff auf Word)."""
	teile: list = []
	for f in felder or ():
		daten = getattr(f, "field", None)
		if not isinstance(daten, dict):  # Text und Befehle (Zeichenketten) überspringen
			continue
		for schluessel in ("comment", "comments"):
			wert = daten.get(schluessel)
			if not wert:
				continue
			for w in (wert if isinstance(wert, (list, tuple)) else [wert]):
				if w is True:
					teile.append("?")
					continue
				t = str(getattr(w, "text", w) or "").strip()
				if t:
					teile.append(t)
	return " ".join(teile)


def wortBereichPasst(rolle, name, rect) -> bool:
	"""Ist das Objekt der Kommentarbereich von Word (Überarbeitungsbereich)? Name GENAU wie in WORD_BEREICH_NAMEN - "beginnt mit" traf im echten Word
	das Dokumentfenster einer Datei "kommentar.docx". Keine Schaltfläche/Menüband-Gruppe, groß genug."""
	if (rolle or "").upper() in WORD_BEREICH_ROLLEN_NICHT or rect is None:
		return False
	if normName(name) not in WORD_BEREICH_NAMEN:
		return False
	return rect[2] - rect[0] >= WORD_BEREICH_MIN[0] and rect[3] - rect[1] >= WORD_BEREICH_MIN[1]


def naechsteKarte(karten, caretY):
	"""Aus den Rechtecken der Kommentarkarten (l, o, r, u) die, deren senkrechte Mitte der Schreibmarke am nächsten liegt; caretY None -> die erste."""
	karten = [k for k in karten if k is not None]
	if not karten:
		return None
	if caretY is None:
		return karten[0]
	return min(karten, key=lambda k: abs((k[1] + k[3]) / 2 - caretY))


def excelLeisteNameDazu(name) -> bool:
	n = normName(name)
	return any(n == w or n.startswith(w) for w in EXCEL_LEISTE_NAMEN)


def ortZuRechteck(ort):
	"""NVDA-Ort (links, oben, Breite, Höhe) -> (links, oben, rechts, unten); None bei Unbrauchbarem oder Leerem."""
	try:
		l, o, b, h = (int(v) for v in ort)
	except (TypeError, ValueError):
		return None
	return (l, o, l + b, o + h) if b > 0 and h > 0 else None


def vereinige(rechtecke):
	"""Kleinstes Rechteck um alle gültigen; None, wenn keines gültig ist."""
	teile = []
	for r in rechtecke:
		try:
			l, o, rr, u = (int(v) for v in r)
		except (TypeError, ValueError):
			continue
		if rr > l and u > o:
			teile.append((l, o, rr, u))
	if not teile:
		return None
	return (min(t[0] for t in teile), min(t[1] for t in teile), max(t[2] for t in teile), max(t[3] for t in teile))


def polstere(r, px: int = POLSTER_PX):
	return (r[0] - px, r[1] - px, r[2] + px, r[3] + px)


def ueberlappt(a, b, abstand: int = 0) -> bool:
	"""Schneiden sich die Rechtecke (mit `abstand` Pixeln Luft)?"""
	return a[0] < b[2] + abstand and b[0] < a[2] + abstand and a[1] < b[3] + abstand and b[1] < a[3] + abstand


def sichtbarGenug(ziel, ausschnitt, anteil: float = SICHTBAR_ANTEIL) -> bool:
	"""Ist (fast) das ganze Ziel im Ausschnitt der Lupe zu sehen? Dann braucht es keinen Kasten."""
	if ausschnitt is None:
		return False
	flaeche = max(1, (ziel[2] - ziel[0]) * (ziel[3] - ziel[1]))
	b = min(ziel[2], ausschnitt[2]) - max(ziel[0], ausschnitt[0])
	h = min(ziel[3], ausschnitt[3]) - max(ziel[1], ausschnitt[1])
	return b > 0 and h > 0 and b * h >= anteil * flaeche


# --- Fenster der Excel-Leiste (aus einer Liste der Kindfenster) ---


def formelleistenFenster(fenster, wurzel) -> list:
	"""Fenster von Namenfeld und Bearbeitungsleiste unter den Kindfenstern des Excel-Hauptfensters: sichtbar, flach (8 bis 160 Pixel hoch),
	nicht winzig und im oberen Drittel des Hauptfensters. Fenster der Klasse EXCEL< haben Vorrang vor EXCEL6 (unsicher, im echten Excel prüfen)."""
	wl, wo, wr, wu = wurzel
	hoehe = max(1, wu - wo)
	for klasse in EXCEL_LEISTE_KLASSEN:
		treffer = []
		for f in fenster:
			if f.klasse != klasse or not f.sichtbar:
				continue
			l, o, r, u = f.rect
			if 8 <= u - o <= 160 and r - l >= 30 and wo - 5 <= o <= wo + GROSSER_FOKUS_ANTEIL * hoehe:
				treffer.append(f)
		if treffer:
			return treffer[:4]
	return []


# --- Suche im Objektbaum mit Zeitbudget ---


def durchsuche(wurzel, passt, kinder, uhr=time.monotonic, budget: float = SUCHE_BUDGET_S, maxKnoten: int = SUCHE_KNOTEN_MAX,
		maxTiefe: int = SUCHE_TIEFE_MAX, maxTreffer: int = 4, ueberspringe=None):
	"""Breitensuche ab `wurzel` (die Wurzel selbst zählt nicht). kinder(obj) liefert die Kinder; passt(obj) sagt, ob es ein Treffer ist;
	ueberspringe(obj) = True: nicht in dieses Objekt hinabsteigen. Fehler beim Lesen eines Objekts überspringen nur dieses.
	Gibt (Treffer, Zahl der besuchten Objekte, abgebrochen) zurück - abgebrochen heißt: Zeit oder Zahl der Objekte war zu Ende."""
	ende = uhr() + budget
	treffer: list = []
	schlange = [(wurzel, 0)]
	besucht = 0
	zeiger = 0
	while zeiger < len(schlange):
		if uhr() > ende or besucht >= maxKnoten:
			return treffer, besucht, True
		obj, tiefe = schlange[zeiger]
		zeiger += 1
		try:
			kinderListe = list(kinder(obj)) if tiefe < maxTiefe else []
		except Exception:
			kinderListe = []
		for k in kinderListe:
			besucht += 1
			try:
				if passt(k):
					treffer.append(k)
					if len(treffer) >= maxTreffer:
						return treffer, besucht, False
				if ueberspringe is not None and ueberspringe(k):
					continue
			except Exception:
				continue
			schlange.append((k, tiefe + 1))
			if besucht >= maxKnoten or uhr() > ende:
				return treffer, besucht, True
	return treffer, besucht, False


# --- Zwischenspeicher je Fenster ---


class Zwischenspeicher:
	"""Merkt sich das Suchergebnis je Fenster. Gefundenes bleibt `behalten` Sekunden, Nichtgefundenes `leer` Sekunden (so wird nicht bei jedem Fokuswechsel
	neu gesucht). Die Uhr wird übergeben (testbar)."""

	def __init__(self, behalten: float = 300.0, leer: float = 5.0, maximum: int = 16) -> None:
		self.behalten, self.leer, self.maximum = behalten, leer, maximum
		self._daten: dict = {}

	def hole(self, schluessel, jetzt: float):
		"""(vorhanden, Wert): vorhanden False = unbekannt oder abgelaufen (neu suchen). Wert None = damals nichts gefunden."""
		e = self._daten.get(schluessel)
		if e is None:
			return False, None
		wert, bis = e
		if jetzt >= bis:
			del self._daten[schluessel]
			return False, None
		return True, wert

	def setze(self, schluessel, wert, jetzt: float) -> None:
		if schluessel not in self._daten and len(self._daten) >= self.maximum:
			aeltester = min(self._daten, key=lambda k: self._daten[k][1])
			del self._daten[aeltester]
		self._daten[schluessel] = (wert, jetzt + (self.leer if wert is None else self.behalten))

	def vergiss(self, schluessel) -> None:
		self._daten.pop(schluessel, None)

	def leeren(self) -> None:
		self._daten.clear()

	def __len__(self) -> int:
		return len(self._daten)


# --- Platz des Kastens ---


def rasterRechteck(r, gitter: int = GITTER_PX):
	"""Rechteck nach außen auf ein Gitter runden (kleine Bewegungen ändern dann nichts)."""
	g = max(1, int(gitter))
	return (int(r[0] // g * g), int(r[1] // g * g), int(-(-r[2] // g) * g), int(-(-r[3] // g) * g))


def fokusInAusgabe(fokusRect, punkt, ausschnitt, ausB: int, ausH: int):
	"""Wo liegt der Fokus in der Lupenausgabe (Pixel)? fokusRect (links, oben, rechts, unten) und punkt (x, y), die die Lupe verfolgt, in Bildschirmpixeln;
	ausschnitt (links, oben, rechts, unten) = was die Ausgabe vom Bildschirm zeigt. Füllt das Fokus-Objekt mehr als einen Teil der Ausgabe (großes Dokument),
	zählt stattdessen eine kleine Stelle um den Punkt. None, wenn nichts bekannt ist."""
	if ausschnitt is None or ausschnitt[2] <= ausschnitt[0] or ausschnitt[3] <= ausschnitt[1]:
		return None
	sx, sy = ausB / (ausschnitt[2] - ausschnitt[0]), ausH / (ausschnitt[3] - ausschnitt[1])

	def umrechnen(r):
		return ((r[0] - ausschnitt[0]) * sx, (r[1] - ausschnitt[1]) * sy, (r[2] - ausschnitt[0]) * sx, (r[3] - ausschnitt[1]) * sy)

	if fokusRect is not None:
		l, o, r, u = umrechnen(fokusRect)
		fl, fo, fr, fu = max(0.0, l), max(0.0, o), min(float(ausB), r), min(float(ausH), u)
		if fr > fl and fu > fo and (fr - fl) * (fu - fo) <= GROSSER_FOKUS_ANTEIL * ausB * ausH:
			return (int(fl), int(fo), int(fr), int(fu))
	if punkt is not None:
		x, y = (punkt[0] - ausschnitt[0]) * sx, (punkt[1] - ausschnitt[1]) * sy
		if 0 <= x <= ausB and 0 <= y <= ausH:
			return (int(x - 20), int(y - 20), int(x + 20), int(y + 20))
	return None


def platzNahe(fokus, w: int, h: int, ausB: int, ausH: int, rand: int = 8, abstand: int = ABSTAND_PX):
	"""(x, y, Art) für einen Kasten der Größe w mal h: erst über dem Fokus, dann darunter, rechts, links davon (so nah wie möglich, ohne ihn zu verdecken);
	passt nichts, die erste Ecke, die den Fokus nicht verdeckt (Art "ecke"), sonst die Ecke, deren Mitte am weitesten vom Fokus liegt. fokus None: erste Ecke."""
	w, h = min(int(w), ausB), min(int(h), ausH)
	ecken = [(ausB - w - rand, rand), (rand, rand), (ausB - w - rand, ausH - h - rand), (rand, ausH - h - rand)]
	ecken = [(max(0, min(x, ausB - w)), max(0, min(y, ausH - h))) for x, y in ecken]
	if fokus is None:
		return ecken[0][0], ecken[0][1], "ecke"
	fl, fo, fr, fu = fokus
	mx, my = (fl + fr) // 2, (fo + fu) // 2

	def klemme(x, y):
		return max(rand, min(x, ausB - w - rand)), max(rand, min(y, ausH - h - rand))

	kandidaten = [(mx - w // 2, fo - abstand - h), (mx - w // 2, fu + abstand), (fr + abstand, my - h // 2), (fl - abstand - w, my - h // 2)]
	for kx, ky in kandidaten:
		x, y = klemme(kx, ky)
		if not ueberlappt((x, y, x + w, y + h), fokus, abstand // 2):
			return x, y, "nah"
	for x, y in ecken:
		if not ueberlappt((x, y, x + w, y + h), fokus):
			return x, y, "ecke"
	beste = max(ecken, key=lambda e: (e[0] + w / 2 - mx) ** 2 + (e[1] + h / 2 - my) ** 2)
	return beste[0], beste[1], "ecke"


# Runde 48 (V3b2, im echten NVDA gesehen): die Meldung eines Dialogs (zwei Textzeilen, 460 Pixel breit) wurde bei Lupe 5-fach auf 364 Pixel gekürzt -
# im Kasten stand "... Danac", der Rest jeder Zeile fehlte. Zeilen durften nur 45 % der Ausgabe breit sein, und zwei Zeilen passten bei genau der
# Lupenvergrößerung um 3 Pixel nicht in die Höhe. Die Kontextansicht erlaubt Zeilen jetzt so breit wie eine einzelne breite Zeile (95 %) und rechnet
# beim Kürzen mit 90 % der Lupenvergrößerung (der Kasten wählt danach selbst die größte Vergrößerung, die passt).
ZEILEN_BREIT_ANTEIL = 0.95  # = einfrieren.BREITE_WEIT_ANTEIL (im Prüfteil verglichen)
ZEILEN_ZOOM_TOLERANZ = 0.9


def zuschneiden(quelle, lupenZoom, ausB: int, ausH: int, zeilenMax: int = 1, breitAnteil: float | None = None, toleranz: float = 1.0):
	"""Zu große Quelle (Excel-Bearbeitungsleiste ist ~2400 Pixel breit) auf den Anfang kürzen, damit der Kasten mindestens so stark vergrößert wie die
	Lupe: höchstens 95 % der Ausgabebreite und 45 % der Höhe geteilt durch die Lupenvergrößerung. Der Inhalt beginnt links oben, darum bleibt dieser Teil.
	(Am echten Bildschirm gesehen: ganze Leiste bei Lupe 8-fach nur 1,5-fach, unlesbar.)
	Kann der Kasten die Quelle in Zeilen umbrechen (zeilenMax > 1, siehe einfrieren.kastenLayout), darf sie so viel breiter sein, wie Zeilen von der Lupenvergrößerung
	(Höhe der Quelle mal Vergrößerung) in 45 % der Ausgabehöhe passen; jede Zeile ist dann höchstens 45 % (breitAnteil) der Ausgabebreite geteilt durch die Lupenvergrößerung
	breit. toleranz < 1: Zeilen zählen schon, wenn sie bei toleranz mal der Lupenvergrößerung passen (Runde 48)."""
	z = max(1.0, float(lupenZoom or 1.0))
	anteil = ef.GROESSE_MAX_ANTEIL if breitAnteil is None else float(breitAnteil)
	l, o, r, u = quelle
	maxB = max(ef.QUELLE_MINDEST, int(ef.BREITE_WEIT_ANTEIL * ausB / z))
	maxH = max(ef.QUELLE_MINDEST, int(ef.GROESSE_MAX_ANTEIL * ausH / z))
	if int(zeilenMax) > 1 and u - o > 0 and (r - l) >= ef.ZEILEN_FLACH * (u - o):
		tl = ef.trennlinie(ef.RAHMEN_STANDARD)
		passen = int((ef.GROESSE_MAX_ANTEIL * ausH - 2 * ef.RAHMEN_STANDARD + tl) / ((u - o) * z * min(1.0, float(toleranz)) + tl) + 1e-6)
		zeilen = max(1, min(int(zeilenMax), passen))
		maxB = max(maxB, int(zeilen * (anteil * ausB - 2 * ef.RAHMEN_STANDARD) / z))
	return (l, o, min(r, l + maxB), min(u, o + maxH))


def platzAmRand(fokus, ausH: int) -> int:
	"""Feste Stelle (1 bis 6 wie einfrieren.PLAETZE) für "automatisch am Rand": Mitte unten, wenn der Fokus in der oberen Hälfte liegt, sonst Mitte oben.
	Für Excel: über der aktiven Zelle verdeckte der Kasten genau die Zeilen, die man beim Arbeiten sehen will (Alltagsrunde 28.10.)."""
	if fokus is None:
		return 5
	return 6 if (fokus[1] + fokus[3]) / 2 < ausH / 2 else 5


def kastenPlanZeilen(quelle, vergroesserung, platz: int, fokus, ausB: int, ausH: int, rahmen: int, zeilenMax=None, amRand: bool = False,
		breitAnteil: float | None = None):
	"""((links, oben, rechts, unten) als Anteil 0..1 der Ausgabe, tatsächliche Vergrößerung, Art "nah"/"ecke"/"rand"/"fest", Zeilen).
	platz 0 = automatisch nahe beim Fokus (amRand: am Rand gegenüber dem Fokus), 1 bis 6 = feste Stelle (einfrieren.PLAETZE).
	Zeilen > 1: die breite Quelle wird im Kasten umbrochen (einfrieren.kastenLayout)."""
	zeilenMax = ef.ZEILEN_MAX if zeilenMax is None else zeilenMax
	ba = ef.GROESSE_MAX_ANTEIL if breitAnteil is None else float(breitAnteil)
	if platz <= 0 and amRand:
		ziel, z, zeilen = ef.zielLayout(quelle, vergroesserung, platzAmRand(fokus, ausH) - 1, ausB, ausH, rahmen, ef.RAND_PX, zeilenMax, ba)
		return ziel, z, "rand", zeilen
	if platz <= 0:
		w, h, z, zeilen = ef.kastenLayout(quelle, vergroesserung, ausB, ausH, rahmen, zeilenMax, ba)
		w, h = min(w, ausB), min(h, ausH)
		x, y, art = platzNahe(fokus, w, h, ausB, ausH, ef.RAND_PX)
		return (x / ausB, y / ausH, (x + w) / ausB, (y + h) / ausH), z, art, zeilen
	ziel, z, zeilen = ef.zielLayout(quelle, vergroesserung, platz - 1, ausB, ausH, rahmen, ef.RAND_PX, zeilenMax, ba)
	return ziel, z, "fest", zeilen


def kastenPlan(quelle, vergroesserung, platz: int, fokus, ausB: int, ausH: int, rahmen: int, zeilenMax=None):
	"""Wie kastenPlan Zeilen, aber ohne die Zeilenzahl: (Ziel, Vergrößerung, Art)."""
	return kastenPlanZeilen(quelle, vergroesserung, platz, fokus, ausB, ausH, rahmen, zeilenMax)[:3]


# --- Einstellungen: Auswahllisten ---


def zoomNamen() -> list:
	return [ZOOM_AUTO_NAME] + [f"{ef.zahlText(z)}-fach" for z in ef.ZOOM_STUFEN]


def zoomIndex(wert) -> int:
	"""0 = automatisch, sonst 1 + Index der nächsten Stufe."""
	try:
		v = float(wert)
	except (TypeError, ValueError):
		return 0
	if v != v or v <= 0:
		return 0
	return 1 + min(range(len(ef.ZOOM_STUFEN)), key=lambda k: abs(ef.ZOOM_STUFEN[k] - v))


def zoomAusIndex(index) -> float:
	try:
		i = int(index)
	except (TypeError, ValueError):
		return 0.0
	return 0.0 if i <= 0 else float(ef.ZOOM_STUFEN[min(i, len(ef.ZOOM_STUFEN)) - 1])


def platzBegrenze(wert) -> int:
	try:
		return max(0, min(int(wert), len(ef.PLAETZE)))
	except (TypeError, ValueError):
		return 0


def platzNamen() -> list:
	return [PLATZ_AUTO_NAME] + list(ef.PLAETZE)


def kastenVergroesserung(kontextZoom, lupenZoom) -> float:
	"""Vergrößerung des Kastens: die eingestellte, bei 0 die doppelte Lupenvergrößerung (wie die Einfrieransichten)."""
	try:
		z = float(kontextZoom)
	except (TypeError, ValueError):
		z = 0.0
	return ef.zoomBegrenze(z) if z > 0 else ef.standardVergroesserung(lupenZoom)


def ansageAn(an: bool, versteckt: bool, laeuft: bool, verfuegbar: bool = True) -> str:
	"""Ansage der Schichttaste Umschalt+K."""
	if not verfuegbar:
		return _("Die Kontextansicht braucht eine neuere Lupenmaschine")
	if not an:
		return _("Kontextansicht aus")
	text = _("Kontextansicht an")
	if versteckt:
		text += " " + _("Die vierte Einfrieransicht ist verdeckt, solange die Kontextansicht an ist.")
	if not laeuft:
		text += " " + _("Die Lupe ist aus; die Kontextansicht erscheint, sobald sie an ist.")
	return text


# ---------- Mixin für GlobalPlugin ----------


def _log():
	from logHandler import log

	return log


def fensterRechteck(hwnd):
	"""Rechteck eines Fensters (links, oben, rechts, unten) oder None, wenn es weg oder unsichtbar ist."""
	import ctypes
	from ctypes import wintypes

	u = ctypes.windll.user32
	if not u.IsWindow(hwnd) or not u.IsWindowVisible(hwnd):
		return None
	r = wintypes.RECT()
	if not u.GetWindowRect(hwnd, ctypes.byref(r)):
		return None
	return (int(r.left), int(r.top), int(r.right), int(r.bottom)) if r.right > r.left and r.bottom > r.top else None


def kindFenster(hwnd) -> list:
	"""Alle Kindfenster (auch tiefer liegende) mit Klasse, Sichtbarkeit und Rechteck; höchstens 3000."""
	import ctypes
	from ctypes import wintypes

	u = ctypes.windll.user32
	aus: list = []
	typ = ctypes.WINFUNCTYPE(ctypes.c_bool, wintypes.HWND, wintypes.LPARAM)

	def rueckruf(h, _lp):
		puffer = ctypes.create_unicode_buffer(64)
		u.GetClassNameW(h, puffer, 64)
		r = wintypes.RECT()
		u.GetWindowRect(h, ctypes.byref(r))
		aus.append(Fenster(int(h), puffer.value, bool(u.IsWindowVisible(h)), (int(r.left), int(r.top), int(r.right), int(r.bottom))))
		return len(aus) < 3000

	u.EnumChildWindows(hwnd, typ(rueckruf), 0)
	return aus


def _kinder(obj):
	"""Kinder eines NVDA-Objekts, höchstens 200."""
	k = obj.firstChild
	n = 0
	while k is not None and n < 200:
		yield k
		n += 1
		k = k.next


def _objektRect(obj):
	return ortZuRechteck(getattr(obj, "location", None))


class KontextMixin:
	"""Wird in GlobalPlugin eingemischt: braucht self._dll, self._einstellungen, self._laeuft(), self._uebersichtAn, self._holeAusschnitt(),
	self._letzteKoordinaten und aus einfrieren.py _einfrierVerfuegbar(), _einfrierArtAnteil(), _einfrierBildschirm(), _einfrierRahmen(), _einfrierMax(),
	_wendeEinfrierenAn()."""

	def _kontextInit(self) -> None:
		self._kontextTimer = None
		self._kontextRegel: str | None = None  # die Regel, die gerade gilt
		self._kontextZiele: list = []  # Funktionen, die das Rechteck der Zusatzinformation liefern
		self._kontextSchluessel = None  # Schlüssel im Zwischenspeicher
		self._kontextGesendet = None  # Unterschrift dessen, was die Maschine gerade zeigt (None = Kasten aus)
		self._kontextLetzterTakt = 0.0
		self._kontextSpeicher = Zwischenspeicher()
		self._kontextApp = ""
		self._kontextAuswahlZeit = 0.0  # Windows 11: wann zuletzt ein Ergebnis in der Suche markiert wurde (0 = nie / aufgehoben)
		self._kontextAuswahlAnzahl = 0  # wie viele Auswahl-Ereignisse der Suche es gab (für den Testhelfer)
		self._kontextWortText = ""  # Word: Kommentartext an der Schreibmarke (für den Testhelfer)
		self._kontextStand: dict = {"regel": None, "grund": "noch nichts bewertet"}

	def _kontextAufraeumen(self) -> None:
		self._kontextTimerStoppen()
		self._kontextAusSenden()

	def _kontextTimerStoppen(self) -> None:
		t, self._kontextTimer = self._kontextTimer, None
		if t is not None:
			try:
				t.Stop()
			except Exception:
				pass

	# --- Zustand ---

	def _kontextBelegt(self) -> bool:
		"""Belegt die Kontextansicht den vierten Kasten (an und die Maschine kann ihn)? Dann haben die Einfrieransichten höchstens drei."""
		try:
			return bool(self._einstellungen["kontextAn"]) and self._einfrierVerfuegbar()
		except Exception:
			return False

	def _kontextRegelnAn(self) -> dict:
		einst = self._einstellungen
		return {"excel": bool(einst["kontextExcel"]), "suche": bool(einst["kontextSuche"]), "dialog": bool(einst["kontextDialog"]), "word": bool(einst["kontextWord"])}

	def _kontextErlaubt(self) -> tuple[bool, str]:
		"""(ja/nein, Grund): zeigen nur bei laufender Lupe, ohne Übersicht, nicht in ausgenommenen Apps."""
		from . import logik

		if not self._kontextBelegt():
			return False, "Kontextansicht aus"
		if not self._laeuft():
			return False, "Lupe aus"
		if self._uebersichtAn:
			return False, "Übersicht an"
		try:
			if appAusgenommen(self._kontextApp, self._nichtVergroessert()):
				return False, "App ist ausgenommen"
		except Exception:
			pass
		return True, ""

	def _wendeKontextAn(self) -> None:
		"""Nach Einstellungs- oder Profilwechsel und beim Start der Lupe: neu bewerten (oder den Kasten ausschalten)."""
		self._kontextSpeicher.leeren()
		self._kontextGesendet = None
		if not self._kontextBelegt():
			self._kontextRegel = None
			self._kontextAusSenden()
			return
		self._kontextBewerte()

	# --- Ereignis und Bewertung ---

	def _kontextBeiFokus(self, obj) -> None:
		"""Aus event_gainFocus: nur vormerken; die Bewertung kommt gleich danach (so bremst sie die Sprachausgabe nicht)."""
		try:
			app = (getattr(getattr(obj, "appModule", None), "appName", "") or "").lower()
			if app not in SUCHE_APPS:  # Fokus verlässt die Suche: eine gemerkte Auswahl gilt nicht mehr
				self._kontextAuswahlZeit = 0.0
			if not self._kontextBelegt():
				if self._kontextGesendet is not None or self._kontextRegel is not None:
					self._kontextRegel = None
					self._kontextAusSenden()
				return
			import wx

			self._kontextTimerStoppen()
			self._kontextTimer = wx.CallLater(80, self._kontextBewerte)
		except Exception:
			_log().debugWarning("NVZoom: Kontextansicht beim Fokuswechsel nicht vorgemerkt", exc_info=True)

	def event_selection(self, obj, nextHandler) -> None:
		"""Windows 11: Ein Ergebnis der Suche wurde markiert, der Fokus bleibt im Suchfeld. Hier nur merken und neu bewerten.
		Im echten NVDA gemessen (26.10.): die Suche (Chromium-Ansicht in searchhost) meldet "selection" an einem LISTITEM, dazu setzt NVDA
		das Navigatorobjekt darauf (die Lupe folgt ihm). event_UIA_elementSelected kam nicht an - bleibt als Rückfall für andere Windows-Stände."""
		try:
			self._kontextBeiAuswahl(obj)
		except Exception:
			_log().debugWarning("NVZoom: Auswahl in der Suche nicht verarbeitet", exc_info=True)
		nextHandler()

	def event_UIA_elementSelected(self, obj, nextHandler) -> None:
		try:
			self._kontextBeiAuswahl(obj)
		except Exception:
			_log().debugWarning("NVZoom: Auswahl in der Suche nicht verarbeitet", exc_info=True)
		nextHandler()  # ohne Werte: NVDA reicht sie selbst weiter (mit Werten TypeError)

	def _kontextBeiAuswahl(self, obj) -> None:
		app = (getattr(getattr(obj, "appModule", None), "appName", "") or "").lower()
		if app not in SUCHE_APPS:
			return
		self._kontextAuswahlAnzahl += 1
		self._kontextAuswahlZeit = time.monotonic()
		if not self._kontextBelegt():
			return
		import wx

		self._kontextTimerStoppen()
		self._kontextTimer = wx.CallLater(120, self._kontextBewerte)

	def _kontextBeiCaret(self, obj) -> None:
		"""Aus event_caret: In Word kann sich die Lage "Schreibmarke in kommentiertem Text" ohne Fokuswechsel ändern; neu bewerten (entprellt)."""
		try:
			app = (getattr(getattr(obj, "appModule", None), "appName", "") or "").lower()
			if app not in WORD_APPS or not self._kontextBelegt():
				return
			if not self._einstellungen["kontextWord"] and self._kontextRegel != "word":
				return
			import wx

			self._kontextTimerStoppen()
			self._kontextTimer = wx.CallLater(150, self._kontextBewerte)
		except Exception:
			_log().debugWarning("NVZoom: Kontextansicht bei der Schreibmarke nicht vorgemerkt", exc_info=True)

	@staticmethod
	def _kontextWortFelder(obj):
		"""Felder der Schreibmarke in Word samt Kommentaren (so wie NVDA sie für die Ansage liest)."""
		import config
		import textInfos

		ti = obj.makeTextInfo(textInfos.POSITION_CARET)
		ti.expand(textInfos.UNIT_CHARACTER)
		fc = {k: v for k, v in config.conf["documentFormatting"].items()}
		fc["reportComments"] = True
		return ti.getTextWithFields(fc)

	def _kontextFokusBeschreiben(self, obj):
		"""(Fokus, Dialogobjekt oder None) für ein NVDA-Objekt."""
		app = (getattr(getattr(obj, "appModule", None), "appName", "") or "").lower()
		rolle = getattr(getattr(obj, "role", None), "name", "") or ""
		try:
			name = obj.name or ""
		except Exception:
			name = ""
		klasse = getattr(obj, "windowClassName", "") or ""
		dialog = None
		if rolle == "BUTTON":  # nur dafür nötig: liegt die Schaltfläche in einem Dialog?
			p = getattr(obj, "parent", None)
			for _i in range(8):
				if p is None:
					break
				if (getattr(getattr(p, "role", None), "name", "") in ("DIALOG", "ALERT")) or getattr(p, "windowClassName", "") == "#32770":
					dialog = p
					break
				p = getattr(p, "parent", None)
		auswahl = bool(app in SUCHE_APPS and rolle == SUCHFELD_ROLLE and self._kontextAuswahlZeit and time.monotonic() - self._kontextAuswahlZeit < SUCHE_AUSWAHL_S)
		kommentar = False
		self._kontextWortText = ""
		if app in WORD_APPS and rolle in WORD_ROLLEN and self._einstellungen["kontextWord"]:
			try:
				self._kontextWortText = wortKommentarText(self._kontextWortFelder(obj))
			except Exception:
				_log().debugWarning("NVZoom: Kommentar in Word nicht gelesen", exc_info=True)
			kommentar = bool(self._kontextWortText)
		return Fokus(app, rolle, name, klasse, dialog is not None, auswahl, kommentar), dialog

	def _kontextBewerte(self) -> None:
		"""Welche Regel gilt für den Fokus? Passende Ziele suchen (aus dem Zwischenspeicher oder neu) und anzeigen."""
		self._kontextTimer = None
		try:
			import api

			if not self._kontextBelegt():
				self._kontextRegel = None
				self._kontextAusSenden()
				self._kontextStand = {"regel": None, "grund": "Kontextansicht aus"}
				return
			obj = api.getFocusObject()
			if obj is None:
				return
			fokus, dialog = self._kontextFokusBeschreiben(obj)
			self._kontextApp = fokus.app
			regel = waehleRegel(fokus, self._kontextRegelnAn())
			self._kontextStand = {"regel": regel, "fokus": fokus._asdict(), "grund": "keine Regel passt" if regel is None else ""}
			if regel is None:
				self._kontextRegel = None
				self._kontextZiele = []
				self._kontextAusSenden()
				return
			ziele = self._kontextZieleHolen(regel, obj, dialog)
			if not ziele:
				self._kontextRegel = None
				self._kontextZiele = []
				self._kontextStand["grund"] = "Zusatzinformation nicht gefunden"
				self._kontextAusSenden()
				return
			self._kontextRegel, self._kontextZiele = regel, ziele
			self._kontextZeige()
		except Exception:
			_log().debugWarning("NVZoom: Kontextansicht nicht bewertet", exc_info=True)

	def _kontextZieleHolen(self, regel: str, obj, dialog):
		"""Liste von Funktionen, die je das Rechteck eines Teils der Zusatzinformation liefern; [] = nichts gefunden. Aus dem Zwischenspeicher, sonst Suche."""
		import winUser

		try:
			wurzel = winUser.getAncestor(obj.windowHandle, 2) or obj.windowHandle  # 2 = GA_ROOT
		except Exception:
			wurzel = 0
		if regel == "dialog":
			try:
				schluessel = (regel, getattr(dialog, "windowHandle", 0) or wurzel, str(getattr(dialog, "name", "") or ""))
			except Exception:
				schluessel = (regel, wurzel, "")
		else:
			schluessel = (regel, wurzel)
		jetzt = time.monotonic()
		vorhanden, ziele = self._kontextSpeicher.hole(schluessel, jetzt)
		self._kontextSchluessel = schluessel
		if vorhanden:
			return ziele or []
		if regel == "excel":
			ziele = self._kontextSucheExcel(wurzel)
		elif regel == "suche":
			ziele = self._kontextSucheSuchfeld(obj)
		elif regel == "word":
			ziele = self._kontextSucheWort()
		else:
			ziele = self._kontextSucheMeldung(dialog)
		self._kontextSpeicher.setze(schluessel, ziele or None, jetzt)
		return ziele or []

	# --- Suchen ---

	def _kontextSucheExcel(self, wurzel: int) -> list:
		"""Namenfeld und Bearbeitungsleiste: erst schnell über die Kindfenster (Klasse EXCEL<), sonst im NVDA-Objektbaum nach dem Namen."""
		if wurzel:
			try:
				r = fensterRechteck(wurzel)
				if r is not None:
					treffer = formelleistenFenster(kindFenster(wurzel), r)
					if treffer:
						return [(lambda h=f.hwnd: fensterRechteck(h)) for f in treffer]
			except Exception:
				_log().debugWarning("NVZoom: Excel-Leiste über die Fenster nicht gefunden", exc_info=True)
		import api

		start = api.getForegroundObject()
		if start is None:
			return []
		treffer, _n, _abgebrochen = durchsuche(
			start, lambda o: excelLeisteNameDazu(getattr(o, "name", "")) and not self._kontextUnsichtbar(o), _kinder,
			ueberspringe=lambda o: (getattr(o, "windowClassName", "") in EXCEL_UEBERSPRINGEN) or getattr(getattr(o, "role", None), "name", "") in ("TABLE", "TABLECELL"),
		)
		return [(lambda o=o: _objektRect(o)) for o in treffer]

	def _kontextSucheSuchfeld(self, fokusObj=None) -> list:
		"""Suchfeld der Windows-Suche. Steht der Fokus selbst im Suchfeld (Windows 11), ist es das Fokus-Objekt; sonst Suche im Objektbaum (Windows 10)."""
		import api

		if fokusObj is not None and suchfeldPasst(getattr(getattr(fokusObj, "role", None), "name", ""), getattr(fokusObj, "name", ""), "") \
				and (getattr(getattr(fokusObj, "appModule", None), "appName", "") or "").lower() in SUCHE_APPS and _objektRect(fokusObj) is not None:
			return [(lambda o=fokusObj: _objektRect(o))]
		start = api.getForegroundObject()
		if start is None:
			return []

		def passt(o):
			autoId = ""
			try:
				autoId = o.UIAElement.currentAutomationID
			except Exception:
				pass
			return suchfeldPasst(getattr(getattr(o, "role", None), "name", ""), getattr(o, "name", ""), autoId) and not self._kontextUnsichtbar(o)

		treffer, _n, _abgebrochen = durchsuche(start, passt, _kinder, maxTreffer=1)
		return [(lambda o=o: _objektRect(o)) for o in treffer]

	def _kontextSucheWort(self) -> list:
		"""Kommentar in Word: zuerst die Karte in der Kommentarspalte ("Sidetrack") neben der Schreibmarke; sonst der Überarbeitungsbereich
		(Name genau wie WORD_BEREICH_NAMEN, groß genug, nicht im Menüband). Nichts gefunden: [] - dann zeigt die Regel keinen Kasten."""
		import api

		start = api.getForegroundObject()
		if start is None:
			return []
		spalten, _n, _abgebrochen = durchsuche(
			start, lambda o: normName(getattr(o, "name", "")) in WORD_SPALTE_NAMEN and not self._kontextUnsichtbar(o), _kinder, maxTreffer=1,
			ueberspringe=lambda o: getattr(getattr(o, "role", None), "name", "") in ("BUTTON", "MENUITEM", "TOOLBAR"),
		)
		if spalten:
			paare = [(k, _objektRect(k)) for k in _kinder(spalten[0])]
			paare = [(k, r) for k, r in paare if r is not None]
			caretY = None
			try:
				import textInfos

				caretY = api.getFocusObject().makeTextInfo(textInfos.POSITION_CARET).pointAtStart.y
			except Exception:
				pass
			karte = naechsteKarte([r for _k, r in paare], caretY)
			if karte is not None:
				obj = next(k for k, r in paare if r == karte)
				return [(lambda o=obj: _objektRect(o))]
		treffer, _n, _abgebrochen = durchsuche(
			start, lambda o: wortBereichPasst(getattr(getattr(o, "role", None), "name", ""), getattr(o, "name", ""), _objektRect(o)) and not self._kontextUnsichtbar(o),
			_kinder, maxTreffer=2, ueberspringe=lambda o: getattr(getattr(o, "role", None), "name", "") in ("BUTTON", "MENUITEM", "TOOLBAR"),
		)
		return [(lambda o=o: _objektRect(o)) for o in treffer]

	def _kontextSucheMeldung(self, dialog) -> list:
		"""Meldungstext eines Dialogs: seine statischen Texte (Rolle STATICTEXT mit Name), höchstens vier."""
		if dialog is None:
			return []
		treffer, _n, _abgebrochen = durchsuche(
			dialog, lambda o: getattr(getattr(o, "role", None), "name", "") == "STATICTEXT" and bool(str(getattr(o, "name", "") or "").strip()) and not self._kontextUnsichtbar(o),
			_kinder, budget=0.1, maxKnoten=80, maxTiefe=3, maxTreffer=4,
		)
		return [(lambda o=o: _objektRect(o)) for o in treffer]

	@staticmethod
	def _kontextUnsichtbar(obj) -> bool:
		try:
			import controlTypes

			return controlTypes.State.INVISIBLE in obj.states or controlTypes.State.OFFSCREEN in obj.states
		except Exception:
			return False

	# --- Anzeigen ---

	def _kontextAusSenden(self) -> None:
		"""Kasten 4 ausschalten (nur, wenn er gerade an ist)."""
		if self._kontextGesendet is None:
			return
		self._kontextGesendet = None
		try:
			if self._einfrierVerfuegbar():
				self._dll.lm_setzeEinfrierAnsicht(KONTEXT_INDEX, 0, 0, 0, 0, 0, 0.0, 0.0, 0.0, 0.0, 0)
		except Exception:
			_log().debugWarning("NVZoom: Kontextkasten nicht ausgeschaltet", exc_info=True)

	def _kontextFokusRechteck(self):
		try:
			import api

			return _objektRect(api.getFocusObject())
		except Exception:
			return None

	def _kontextZeige(self) -> None:
		"""Rechteck lesen, Platz bestimmen, an die Maschine schicken (nur bei Änderung)."""
		stand = self._kontextStand
		stand["regel"] = self._kontextRegel
		erlaubt, grund = self._kontextErlaubt()
		if not erlaubt or self._kontextRegel is None:
			stand["grund"] = grund or "keine Regel"
			self._kontextAusSenden()
			return
		einst = self._einstellungen
		rects = []
		for z in self._kontextZiele:
			try:
				rects.append(z())
			except Exception:
				rects.append(None)
		quelle = vereinige(rects)
		if quelle is None:  # die Zusatzinformation ist verschwunden (Fenster weg, Leiste ausgeblendet): beim nächsten Fokuswechsel neu suchen
			if self._kontextSchluessel is not None:
				self._kontextSpeicher.vergiss(self._kontextSchluessel)
			self._kontextRegel, self._kontextZiele = None, []
			stand["grund"] = "Rechteck nicht mehr lesbar"
			self._kontextAusSenden()
			return
		quelle = polstere(quelle)
		stand["quelle"] = list(quelle)
		if not ef.quelleGueltig(quelle):
			stand["grund"] = "Rechteck zu klein oder unsinnig"
			self._kontextAusSenden()
			return
		art, anteil = self._einfrierArtAnteil()
		bB, bH = self._einfrierBildschirm(quelle)
		ausB, ausH = ef.ausgabeGroesse(bB, bH, art, anteil)
		zeilenMax = ef.zeilenMaxFuer(self._dll)
		quelle = zuschneiden(quelle, einst["zoom"], ausB, ausH, zeilenMax, ZEILEN_BREIT_ANTEIL, ZEILEN_ZOOM_TOLERANZ)
		stand["quelle"] = list(quelle)
		ausschnitt = None
		if getattr(self._dll, "textNeuVerfuegbar", False):
			try:
				ausschnitt = self._holeAusschnitt()
			except Exception:
				ausschnitt = None
		if einst["kontextNurFremd"] and ausschnitt is not None and sichtbarGenug(quelle, ausschnitt):
			stand["grund"] = "Zusatzinformation ist schon in der Lupe zu sehen"
			self._kontextAusSenden()
			return
		farbe, dicke = self._einfrierRahmen()
		fokus = fokusInAusgabe(self._kontextFokusRechteck(), self._letzteKoordinaten, ausschnitt, ausB, ausH)
		if fokus is not None:
			fokus = rasterRechteck(fokus)
		zoom = kastenVergroesserung(einst["kontextZoom"], einst["zoom"])
		ziel, z, platzArt, zeilen = kastenPlanZeilen(quelle, zoom, platzBegrenze(einst["kontextPlatz"]), fokus, ausB, ausH, dicke, zeilenMax,
			amRand=self._kontextRegel == "excel", breitAnteil=ZEILEN_BREIT_ANTEIL)
		stand.update({"ziel": [round(v, 4) for v in ziel], "zoom": round(z, 3), "platzArt": platzArt, "fokusAusgabe": fokus,
			"ausgabe": [ausB, ausH], "grund": "zeigt", "zeilen": zeilen})
		signatur = (quelle, tuple(round(v, 4) for v in ziel), farbe, dicke, zeilen)
		if signatur == self._kontextGesendet:
			return
		self._dll.lm_setzeEinfrierAussehen(farbe, dicke)
		self._setzeEinfrierZeilen(KONTEXT_INDEX, zeilen, quelle)
		self._dll.lm_setzeEinfrierAnsicht(KONTEXT_INDEX, 1, *quelle, *ziel, OHNE_NUMMER)
		self._kontextGesendet = signatur

	def _kontextTakt(self) -> None:
		"""Aus dem Takt der Lupe (höchstens alle halbe Sekunde): Rechteck nachführen, solange eine Regel gilt oder der Kasten an ist."""
		if self._kontextRegel is None and self._kontextGesendet is None:
			return
		jetzt = time.monotonic()
		if jetzt - self._kontextLetzterTakt < TAKT_S:
			return
		self._kontextLetzterTakt = jetzt
		try:
			self._kontextZeige()
		except Exception:
			_log().debugWarning("NVZoom: Kontextansicht nicht nachgeführt", exc_info=True)

	# --- Schichttaste Umschalt+K ---

	def script_kontextUmschalten(self, gesture) -> None:
		"""Schicht, Umschalt+K: Kontextansicht an oder aus."""
		import ui

		if self._dll is None:
			self._meldeFehlendeDll()
			return
		if not self._einfrierVerfuegbar():
			ui.message(ansageAn(True, False, True, verfuegbar=False))
			return
		einst = self._einstellungen
		an = not bool(einst["kontextAn"])
		einst["kontextAn"] = an
		self._wendeKontextAn()
		self._wendeEinfrierenAn()
		versteckt = an and len(getattr(self, "_einfrierListe", [])) > ef.ansichtenMax(True)
		ui.message(ansageAn(an, versteckt, self._laeuft()))


# ---------- Einstellungsseite: Gruppe "Kontextansicht" (am Ende der Seite, vor "Programme, Export und Import") ----------


def baueEinstellungen(gruppe, seite, einst):
	"""Legt die Felder an. gruppe = die Methode _gruppe der Einstellungsseite, seite = ihr BoxSizerHelper. Gibt die Felder zurück (für speichereEinstellungen)."""
	import types

	import wx

	helfer, box = gruppe(seite, _("Kontextansicht"))
	f = types.SimpleNamespace()
	# Die Regeln (Excel, Suche, Dialoge, Word), "nur zeigen, wenn nicht sichtbar" und die Vergrößerung sind kein Feld mehr: die Regeln gelten immer,
	# der Kasten erscheint nur bei nicht sichtbarer Information, die Vergrößerung ist automatisch (logik.UEBERNAHME_FEST setzt die Werte einmal).
	f.an = helfer.addItem(wx.CheckBox(box, label=_("&Kontextansicht einschalten (Umschalt+K in der Schicht)")))
	f.an.SetValue(bool(einst["kontextAn"]))
	f.platz = helfer.addLabeledControl(_("&Platz des Kontextkastens:"), wx.Choice, choices=[_(n) for n in platzNamen()])
	f.platz.SetSelection(platzBegrenze(einst["kontextPlatz"]))
	return f


def erklaereEinstellungen(f) -> None:
	"""Kurzinfo, Beschreibung und F1 an die Felder der Gruppe (hilfe.py)."""
	from . import hilfe

	hilfe.erklaere(f.an, "kontextAn")
	hilfe.erklaere(f.platz, "kontextPlatz")


def speichereEinstellungen(f, einst) -> None:
	einst["kontextAn"] = f.an.GetValue()
	einst["kontextPlatz"] = platzBegrenze(f.platz.GetSelection())


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	import importlib.util
	import os
	import sys

	_hier = os.path.dirname(os.path.abspath(__file__))
	_s = importlib.util.spec_from_file_location("einfrieren", os.path.join(_hier, "einfrieren.py"))
	ef = importlib.util.module_from_spec(_s)
	sys.modules["einfrieren"] = ef
	_s.loader.exec_module(ef)
	assert KONTEXT_INDEX == ef.KONTEXT_INDEX == ef.ANSICHTEN_MAX - 1, "Kontext ist der letzte Kasten"

	# --- Regelwahl
	alle = {"excel": True, "suche": True, "dialog": True}
	assert waehleRegel(Fokus("excel", "TABLECELL", "A1", "EXCEL7", False), alle) == "excel"
	assert waehleRegel(Fokus("excel", "TABLECELL", "A1", "EXCEL7", False), {**alle, "excel": False}) is None, "Regel abgeschaltet"
	assert waehleRegel(Fokus("excel", "EDITABLETEXT", "", "EXCEL6", False), alle) is None, "in Excel nur Zellen"
	assert waehleRegel(Fokus("winword", "TABLECELL", "", "", False), alle) is None, "TABLECELL in Word ist keine Excel-Zelle"
	assert waehleRegel(Fokus("searchhost", "LISTITEM", "Rechner", "", False), alle) == "suche"
	assert waehleRegel(Fokus("startmenuexperiencehost", "LISTITEM", "Rechner", "", False), alle) == "suche"
	assert waehleRegel(Fokus("searchhost", "EDITABLETEXT", "Suchen", "", False), alle) is None, "im Suchfeld selbst ist nichts zu zeigen"
	assert waehleRegel(Fokus("searchhost", "LISTITEM", "x", "", False), {**alle, "suche": False}) is None
	assert waehleRegel(Fokus("notepad", "LISTITEM", "x", "", False), alle) is None
	assert waehleRegel(Fokus("notepad", "BUTTON", "Abbrechen", "Button", True), alle) == "dialog"
	assert waehleRegel(Fokus("notepad", "BUTTON", "&Nein", "Button", True), alle) == "dialog" and waehleRegel(Fokus("x", "BUTTON", "OK", "", True), alle) == "dialog"
	assert waehleRegel(Fokus("x", "BUTTON", "Nicht speichern", "", True), alle) == "dialog" and waehleRegel(Fokus("x", "BUTTON", "Ja …", "", True), alle) == "dialog"
	assert waehleRegel(Fokus("x", "BUTTON", "OK", "", False), alle) is None, "Schaltfläche ohne Dialog"
	assert waehleRegel(Fokus("x", "BUTTON", "Zeichnen", "", True), alle) is None, "andere Schaltflächen im Dialog zählen nicht"
	assert waehleRegel(Fokus("x", "BUTTON", "OK", "", True), {**alle, "dialog": False}) is None
	assert waehleRegel(Fokus(None, None, None, None, False), alle) is None and waehleRegel(Fokus("EXCEL", "tablecell", "", "", False), alle) == "excel", "Groß-/Kleinschreibung egal"
	assert normName("&Abbrechen…") == "abbrechen" and normName("  Nicht   speichern ") == "nicht speichern" and normName(None) == ""
	assert appAusgenommen("excel", ["excel.exe"]) and appAusgenommen("Excel.exe", ["excel.exe"]) and not appAusgenommen("word", ["excel.exe"]) and not appAusgenommen("", ["excel.exe"]) and not appAusgenommen(None, [])
	# --- Suchfeld, Leistennamen
	assert suchfeldPasst("EDITABLETEXT", "Suche", "") and suchfeldPasst("COMBOBOX", "", "SearchTextBox") and not suchfeldPasst("LISTITEM", "Suche", "") and not suchfeldPasst("BUTTON", "x", "")
	assert excelLeisteNameDazu("Bearbeitungsleiste") and excelLeisteNameDazu("Formula Bar") and excelLeisteNameDazu("Namenfeld") and not excelLeisteNameDazu("Zelle A1") and not excelLeisteNameDazu(None)
	# --- Rechtecke
	assert ortZuRechteck((10, 20, 100, 30)) == (10, 20, 110, 50) and ortZuRechteck((1, 2, 0, 5)) is None and ortZuRechteck(None) is None and ortZuRechteck("abcd") is None
	assert vereinige([(0, 0, 10, 10), None, (20, 5, 30, 40), (5, 5, 5, 9)]) == (0, 0, 30, 40) and vereinige([None, (1, 1, 1, 1)]) is None and vereinige([]) is None
	assert polstere((10, 10, 20, 20), 3) == (7, 7, 23, 23)
	assert ueberlappt((0, 0, 10, 10), (5, 5, 15, 15)) and not ueberlappt((0, 0, 10, 10), (10, 0, 20, 10)) and ueberlappt((0, 0, 10, 10), (12, 0, 20, 10), 5)
	assert sichtbarGenug((10, 10, 100, 40), (0, 0, 200, 100)) and not sichtbarGenug((10, 10, 100, 40), (50, 0, 200, 100)) and not sichtbarGenug((10, 10, 100, 40), None) and not sichtbarGenug((0, 0, 10, 10), (50, 50, 60, 60))
	# --- Fenster der Excel-Leiste
	haupt = (0, 0, 1920, 1080)
	fl = [Fenster(1, "EXCEL<", True, (10, 120, 140, 146)), Fenster(2, "EXCEL<", True, (150, 120, 1800, 146)), Fenster(3, "EXCEL7", True, (0, 200, 1900, 1000)),
		Fenster(4, "EXCEL<", False, (10, 120, 140, 146)), Fenster(5, "EXCEL<", True, (0, 900, 1900, 930)), Fenster(6, "EXCEL6", True, (10, 120, 1800, 146))]
	assert [f.hwnd for f in formelleistenFenster(fl, haupt)] == [1, 2], "sichtbare flache EXCEL<-Fenster oben; EXCEL6 hat nur Nachrang; unten und unsichtbar fallen weg"
	assert [f.hwnd for f in formelleistenFenster([f for f in fl if f.klasse != "EXCEL<"], haupt)] == [6], "ohne EXCEL<: EXCEL6"
	assert formelleistenFenster([Fenster(7, "EXCEL<", True, (0, 120, 20, 146)), Fenster(8, "EXCEL<", True, (0, 120, 500, 400))], haupt) == [], "zu schmal, zu hoch"
	assert formelleistenFenster([], haupt) == []
	# --- Suche im Objektbaum (Attrappen) mit Zeitbudget
	class K:
		def __init__(self, name, kinder=(), rolle="X"):
			self.name, self.kinder, self.rolle = name, list(kinder), rolle

	baum = K("w", [K("a", [K("a1"), K("Formula Bar", rolle="EDITABLETEXT")]), K("b", [K("b1", [K("Namenfeld")])]), K("Blatt", [K("Formula Bar")])])
	tr, n, abg = durchsuche(baum, lambda o: o.name in ("Formula Bar", "Namenfeld"), lambda o: o.kinder)
	assert sorted(o.name for o in tr) == ["Formula Bar", "Formula Bar", "Namenfeld"] and not abg and n == 8, (n, abg)
	tr, n, abg = durchsuche(baum, lambda o: o.name in ("Formula Bar", "Namenfeld"), lambda o: o.kinder, ueberspringe=lambda o: o.name == "Blatt")
	assert len(tr) == 2, "in das übersprungene Blatt wird nicht hinabgestiegen"
	tr, n, abg = durchsuche(baum, lambda o: o.name == "Formula Bar", lambda o: o.kinder, maxTreffer=1)
	assert len(tr) == 1 and not abg
	tr, n, abg = durchsuche(baum, lambda o: True, lambda o: o.kinder, maxKnoten=3)
	assert abg and n == 3, "zu viele Objekte: abgebrochen"
	tr, n, abg = durchsuche(baum, lambda o: o.name == "Namenfeld", lambda o: o.kinder, maxTiefe=2)
	assert tr == [] and not abg, "zu tief"
	zeit = [0.0]

	def uhr():
		zeit[0] += 1.0
		return zeit[0]

	tr, n, abg = durchsuche(baum, lambda o: False, lambda o: o.kinder, uhr=uhr, budget=2.5)
	assert abg and n < 8, "Zeitbudget abgelaufen: abgebrochen"

	def kaputt(o):
		if o.name == "a":
			raise RuntimeError("COM-Fehler")
		return o.kinder

	tr, n, abg = durchsuche(baum, lambda o: o.name == "Namenfeld", kaputt)
	assert [o.name for o in tr] == ["Namenfeld"], "ein kaputtes Objekt stoppt die Suche nicht"
	# --- Zwischenspeicher
	zs = Zwischenspeicher(behalten=100, leer=5, maximum=3)
	assert zs.hole("a", 0) == (False, None)
	zs.setze("a", ["x"], 0)
	zs.setze("b", None, 0)
	assert zs.hole("a", 50) == (True, ["x"]) and zs.hole("b", 4) == (True, None), "auch Nichtgefundenes wird gemerkt"
	assert zs.hole("b", 5) == (False, None), "Nichtgefundenes läuft nach 5 Sekunden ab: neu suchen"
	assert zs.hole("a", 100) == (False, None), "Gefundenes nach 100 Sekunden"
	for i, k in enumerate("cdef"):
		zs.setze(k, [i], 10 + i)
	assert len(zs) == 3 and zs.hole("c", 20)[0] is False, "höchstens 3 Einträge: der älteste fliegt raus"
	zs.vergiss("d")
	assert zs.hole("d", 20)[0] is False and zs.hole("f", 20) == (True, [3])
	zs.leeren()
	assert len(zs) == 0
	# --- Fokus in der Ausgabe
	aus = (0, 0, 960, 540)  # Ausschnitt eines 1920x1080-Bildschirms bei 2-fach
	assert fokusInAusgabe((100, 100, 200, 130), None, aus, 1920, 1080) == (200, 200, 400, 260)
	assert fokusInAusgabe((100, 100, 200, 130), None, None, 1920, 1080) is None
	gross = fokusInAusgabe((0, 0, 900, 500), (480, 270), aus, 1920, 1080)
	assert gross == (940, 520, 980, 560), ("großes Fokus-Objekt: Punkt statt Rechteck", gross)
	assert fokusInAusgabe((0, 0, 900, 500), None, aus, 1920, 1080) is None and fokusInAusgabe(None, (2000, 2000), aus, 1920, 1080) is None
	assert fokusInAusgabe((-500, 100, -300, 130), None, aus, 1920, 1080) is None, "Fokus außerhalb der Ausgabe"
	assert rasterRechteck((10, 33, 70, 64), 32) == (0, 32, 96, 64) and rasterRechteck((0, 0, 32, 32), 32) == (0, 0, 32, 32)
	# --- Platz nahe beim Fokus, ohne ihn zu verdecken
	AB, AH = 1920, 1080
	fk = (800, 500, 1000, 560)
	x, y, art = platzNahe(fk, 600, 100, AB, AH)
	assert art == "nah" and y + 100 <= fk[1] - 6 and abs((x + 300) - 900) <= 1 and not ueberlappt((x, y, x + 600, y + 100), fk), "zuerst über dem Fokus, mittig"
	x, y, art = platzNahe((800, 20, 1000, 80), 600, 100, AB, AH)
	assert art == "nah" and y >= 80 and not ueberlappt((x, y, x + 600, y + 100), (800, 20, 1000, 80)), "oben kein Platz: darunter"
	x, y, art = platzNahe((10, 20, 40, 1070), 300, 100, AB, AH)
	assert art == "nah" and not ueberlappt((x, y, x + 300, y + 100), (10, 20, 40, 1070)), "ganz links hoch: rechts daneben (oder anders), aber nicht darauf"
	x, y, art = platzNahe((0, 0, AB, AH), 300, 100, AB, AH)
	assert art == "ecke", "der Fokus füllt alles: Ecke"
	x, y, art = platzNahe(None, 300, 100, AB, AH)
	assert (x, y, art) == (AB - 300 - 8, 8, "ecke") and platzNahe(None, 99999, 99999, AB, AH)[:2] == (0, 0)
	for fkk in ((0, 0, 50, 50), (AB - 50, AH - 50, AB, AH), (900, 480, 1000, 600), (0, 400, AB, 700), (300, 0, 400, AH)):
		for bw, bh in ((600, 100), (1700, 300), (200, 80), (900, 500)):
			x, y, art = platzNahe(fkk, bw, bh, AB, AH)
			assert 0 <= x and x + min(bw, AB) <= AB and 0 <= y and y + min(bh, AH) <= AH, (fkk, bw, bh, x, y)
			if art == "nah":
				assert not ueberlappt((x, y, x + bw, y + bh), fkk), (fkk, bw, bh, x, y)
	# --- Kastenplan
	q = (100, 50, 1100, 100)  # 1000 x 50
	ziel, z, art = kastenPlan(q, 4.0, 0, (800, 500, 1000, 560), 1920, 1080, 3)
	assert art == "nah" and 0 <= ziel[0] < ziel[2] <= 1 and 0 <= ziel[1] < ziel[3] <= 1 and ziel[3] * 1080 <= 500 and z > 1.0, (ziel, z, art)
	ziel, z, art = kastenPlan(q, 4.0, 1, (800, 500, 1000, 560), 1920, 1080, 3)
	assert art == "fest" and ziel == ef.zielAnteile(q, 4.0, 0, 1920, 1080, 3)[0], "feste Stelle 1 = Ecke oben rechts"
	ziel, z, art = kastenPlan(q, 4.0, 0, None, 1920, 1080, 3)
	assert art == "ecke"
	# Excel: am Rand gegenüber dem Fokus (Mitte unten bei Fokus oben, Mitte oben bei Fokus unten), nie über dem Fokus; Gegenprobe ohne amRand: "nah" darüber
	assert ef.PLAETZE[4] == "Mitte oben" and ef.PLAETZE[5] == "Mitte unten" and platzAmRand((800, 100, 1000, 140), 1080) == 6 and platzAmRand((800, 900, 1000, 940), 1080) == 5
	ziel, z, art, _z = kastenPlanZeilen(q, 4.0, 0, (800, 500, 1000, 540), 1920, 1080, 3, amRand=True)
	assert art == "rand" and ziel[1] * 1080 > 540 and ziel[3] > 0.9, ziel
	ziel, z, art, _z = kastenPlanZeilen(q, 4.0, 0, (800, 600, 1000, 640), 1920, 1080, 3, amRand=True)
	assert art == "rand" and ziel[3] * 1080 < 600 and ziel[1] < 0.1, ziel
	assert kastenPlanZeilen(q, 4.0, 0, (800, 500, 1000, 540), 1920, 1080, 3)[2] == "nah", "Gegenprobe ohne amRand"
	assert kastenPlanZeilen(q, 4.0, 2, (800, 500, 1000, 540), 1920, 1080, 3, amRand=True)[2] == "fest", "feste Stelle gewinnt"
	# --- Einstellungen
	assert zoomNamen()[0] == ZOOM_AUTO_NAME and len(zoomNamen()) == len(ef.ZOOM_STUFEN) + 1 and zoomNamen()[3] == "2-fach" and zoomNamen()[2] == "1,5-fach"
	assert zoomIndex(0) == 0 and zoomIndex("x") == 0 and zoomIndex(None) == 0 and zoomIndex(float("nan")) == 0 and zoomIndex(1.0) == 1 and zoomIndex(4) == 5 and zoomIndex(99) == len(ef.ZOOM_STUFEN)
	assert [zoomAusIndex(i) for i in (0, 1, 3, 99, -1, "x")] == [0.0, 1.0, 2.0, 16.0, 0.0, 0.0] and all(zoomAusIndex(zoomIndex(v)) == v for v in ef.ZOOM_STUFEN)
	assert platzBegrenze(0) == 0 and platzBegrenze(7) == 6 and platzBegrenze(-3) == 0 and platzBegrenze("x") == 0 and len(platzNamen()) == len(ef.PLAETZE) + 1 and platzNamen()[1] == ef.PLAETZE[0]
	assert kastenVergroesserung(0.0, 3.0) == 6.0 and kastenVergroesserung(4, 3.0) == 4.0 and kastenVergroesserung("x", 2.0) == 4.0 and kastenVergroesserung(40, 2) == 16.0
	# Zuschneiden: breite Leiste bei Lupe 8-fach auf den Anfang gekürzt (3648 / 8 = 456 Pixel), kleine Quelle bleibt, Höhe begrenzt
	assert zuschneiden((589, 578, 3013, 658), 8.0, 3840, 2160) == (589, 578, 589 + 456, 658)
	assert zuschneiden((100, 100, 400, 140), 4.0, 3840, 2160) == (100, 100, 400, 140), "Gegenprobe: passt schon"
	assert zuschneiden((0, 0, 300, 2000), 2.0, 3840, 2160) == (0, 0, 300, 486) and zuschneiden((0, 0, 3000, 50), 0, 3840, 2160)[2] == 3000 and zuschneiden((0, 0, 4000, 50), 0, 3840, 2160)[2] == int(0.95 * 3840)
	# Zuschneiden mit Zeilenumbruch: die Leiste darf breiter bleiben (8-fach: Zeile 45 % * 3840 / 8 = 213 Pixel, 4 Zeilen passen in die Höhe), Gegenproben ohne
	assert zuschneiden((589, 578, 3013, 618), 8.0, 3840, 2160, 8) == (589, 578, 589 + 645, 618), "40 Pixel hohe Leiste, 8-fach: 3 Zeilen passen in die Höhe, jede 215 Pixel breit"
	assert zuschneiden((589, 578, 3013, 658), 8.0, 3840, 2160, 8) == (589, 578, 589 + 456, 658), "80 Pixel hohe Leiste, 8-fach: nur eine Zeile passt in die Höhe: wie bisher"
	assert zuschneiden((589, 578, 3013, 618), 8.0, 3840, 2160, 1) == (589, 578, 589 + 456, 618), "Gegenprobe: ohne Umbruch (alte Maschine) wie bisher"
	assert zuschneiden((100, 100, 400, 140), 4.0, 3840, 2160, 8) == (100, 100, 400, 140), "Gegenprobe: was passt, bleibt ganz"
	assert zuschneiden((0, 0, 300, 2000), 2.0, 3840, 2160, 8) == (0, 0, 300, 486), "Gegenprobe: eine hohe Quelle ist kein Fall für den Umbruch"
	# Runde 48: Meldung eines Dialogs (2 Textzeilen, 464 x 48 Pixel) bei Lupe 5-fach, 1920 x 1080 - vorher auf 364 Pixel gekürzt ("... Danac"), jetzt ganz in 2 Zeilen
	assert ZEILEN_BREIT_ANTEIL == ef.BREITE_WEIT_ANTEIL
	dq = (767, 515, 1231, 563)
	alt = zuschneiden(dq, 5.0, 1920, 1080, 8)
	assert alt[2] - alt[0] < 0.8 * (dq[2] - dq[0]), ("Gegenprobe: der alte Weg kürzt die Meldung", alt)
	neu = zuschneiden(dq, 5.0, 1920, 1080, 8, ZEILEN_BREIT_ANTEIL, ZEILEN_ZOOM_TOLERANZ)
	assert neu == dq, ("Meldung bleibt ganz", neu)
	ziel, z, art, zeilen = kastenPlanZeilen(neu, 10.0, 0, (1180, 610, 1260, 640), 1920, 1080, 3, 8, breitAnteil=ZEILEN_BREIT_ANTEIL)
	assert zeilen == 2 and z >= 0.95 * 5.0 and (ziel[3] - ziel[1]) * 1080 <= 0.45 * 1080 + 1 and (ziel[2] - ziel[0]) * 1920 <= 0.95 * 1920 + 1, (ziel, z, zeilen)
	assert kastenPlanZeilen(alt, 10.0, 0, (1180, 610, 1260, 640), 1920, 1080, 3, 8)[3] == 1, "Gegenprobe: alter Weg eine Zeile"
	# zu breit auch mit Zeilen (Lupe 8-fach): weiter gekürzt, nicht schwächer als die Lupe; die Excel-Leiste zeigt mehr bei fast gleicher Vergrößerung
	q8 = zuschneiden(dq, 8.0, 1920, 1080, 8, ZEILEN_BREIT_ANTEIL, ZEILEN_ZOOM_TOLERANZ)
	assert q8[2] - q8[0] < dq[2] - dq[0] and kastenPlanZeilen(q8, 16.0, 0, None, 1920, 1080, 3, 8, breitAnteil=ZEILEN_BREIT_ANTEIL)[1] >= 0.95 * 8.0
	xa, xn = zuschneiden((589, 578, 3013, 618), 8.0, 3840, 2160, 8), zuschneiden((589, 578, 3013, 618), 8.0, 3840, 2160, 8, ZEILEN_BREIT_ANTEIL, ZEILEN_ZOOM_TOLERANZ)
	za = kastenPlanZeilen(xa, 16.0, 0, None, 3840, 2160, 3, 8, amRand=True)[1]
	zn = kastenPlanZeilen(xn, 16.0, 0, None, 3840, 2160, 3, 8, amRand=True, breitAnteil=ZEILEN_BREIT_ANTEIL)[1]
	assert xn[2] - xn[0] > 1.8 * (xa[2] - xa[0]) and zn >= 0.97 * za, (xa, xn, za, zn)
	# Kastenplan mit Zeilen: Excel-Bearbeitungsleiste 1500 x 40 bei 4K
	ziel, z, art, zeilen = kastenPlanZeilen((0, 500, 1500, 540), 8.0, 0, None, 3840, 2160, 3)
	assert zeilen >= 2 and z > 4.0 and 0 <= ziel[0] < ziel[2] <= 1 and 0 <= ziel[1] < ziel[3] <= 1, (ziel, z, zeilen)
	ziel1, z1, art1, zeilen1 = kastenPlanZeilen((0, 500, 1500, 540), 8.0, 0, None, 3840, 2160, 3, 1)
	assert zeilen1 == 1 and z1 < 2.5 and z > 1.5 * z1, ("alte Maschine: eine Zeile, schwächer", z1, z)
	assert kastenPlan((0, 500, 1500, 540), 8.0, 0, None, 3840, 2160, 3)[:2] == (ziel, z)
	# --- Windows 11: Fokus bleibt im Suchfeld, Ergebnis nur markiert
	assert waehleRegel(Fokus("searchhost", "EDITABLETEXT", 'Feld "Suchen"', "Windows.UI.Core.CoreWindow", False, True), alle) == "suche"
	assert waehleRegel(Fokus("searchhost", "EDITABLETEXT", "Suchen", "", False, False), alle) is None, "Gegenprobe: ohne gemeldete Auswahl nichts"
	assert waehleRegel(Fokus("searchhost", "EDITABLETEXT", "Suchen", "", False, True), {**alle, "suche": False}) is None
	assert waehleRegel(Fokus("notepad", "EDITABLETEXT", "Text", "", False, True), alle) is None, "Auswahl-Merker zählt nur in der Suche"
	# --- Word-Kommentare
	assert waehleRegel(Fokus("winword", "EDITABLETEXT", "", "_WwG", False, False, True), alle) == "word" and waehleRegel(Fokus("winword", "DOCUMENT", "", "", False, False, True), alle) == "word"
	assert waehleRegel(Fokus("winword", "EDITABLETEXT", "", "_WwG", False, False, False), alle) is None, "Gegenprobe: Schreibmarke nicht in kommentiertem Text"
	assert waehleRegel(Fokus("winword", "EDITABLETEXT", "", "", False, False, True), {**alle, "word": False}) is None
	assert waehleRegel(Fokus("notepad", "EDITABLETEXT", "", "", False, False, True), alle) is None, "nur in Word"
	assert waehleRegel(Fokus("winword", "BUTTON", "", "", False, False, True), alle) is None
	class Feld:
		def __init__(self, field):
			self.field = field

	assert wortKommentarText([Feld({"comment": "Bitte prüfen"}), "Text", Feld({"bold": True})]) == "Bitte prüfen"
	assert wortKommentarText([Feld({"comments": ["A", "B"]})]) == "A B" and wortKommentarText([Feld({"comment": True})]) == "?"
	assert wortKommentarText([Feld({"comment": type("C", (), {"text": "Kommentarobjekt"})()})]) == "Kommentarobjekt"
	assert wortKommentarText([Feld({"bold": True}), "nur Text", Feld({"comment": ""})]) == "" and wortKommentarText(None) == "" and wortKommentarText([]) == "", "Gegenprobe: nichts kommentiert"
	assert wortBereichPasst("PANE", "Kommentare", (1500, 100, 1900, 900)) and wortBereichPasst("WINDOW", "Comments", (0, 0, 300, 600)) and wortBereichPasst("PANE", "Überarbeitungsbereich", (0, 0, 300, 600))
	assert not wortBereichPasst("PANE", "kommentar.docx  -  Kompatibilitätsmodus", (0, 156, 3840, 2115)), "Dokumentfenster einer Datei kommentar.docx (echtes Word) ist kein Bereich"
	karten = [(2377, 429, 3089, 629), (2377, 900, 3089, 1100), None]
	assert naechsteKarte(karten, 470) == karten[0] and naechsteKarte(karten, 1000) == karten[1], "Karte neben der Schreibmarke"
	assert naechsteKarte(karten, None) == karten[0] and naechsteKarte([], 500) is None and naechsteKarte([None], 500) is None
	assert not wortBereichPasst("BUTTON", "Kommentare", (0, 0, 300, 600)), "Schaltfläche"
	assert not wortBereichPasst("GROUPING", "Kommentare", (10, 80, 200, 150)), "Menüband-Gruppe: zu niedrig"
	assert not wortBereichPasst("PANE", "Absatz", (0, 0, 300, 600)) and not wortBereichPasst("PANE", "Kommentare", None) and not wortBereichPasst(None, None, (0, 0, 300, 600))
	assert REGELN == ("excel", "suche", "dialog", "word") and set(REGEL_NAMEN) == set(REGELN)
	assert set(CONFSPEC) == {"kontextAn", "kontextExcel", "kontextSuche", "kontextDialog", "kontextWord", "kontextNurFremd", "kontextZoom", "kontextPlatz"}
	assert "aus" in ansageAn(False, False, True) and "an" in ansageAn(True, False, True) and "verdeckt" in ansageAn(True, True, True) and "Lupe ist aus" in ansageAn(True, False, False)
	assert "neuere" in ansageAn(True, False, True, verfuegbar=False)
	print("kontext.py: alle Prüfungen bestanden")
