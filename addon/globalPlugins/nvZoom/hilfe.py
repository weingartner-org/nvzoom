# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Erklärung an jedem Feld der Einstellungsseiten: Kurzinfo (Maus), Beschreibung für den Bildschirmleser und F1-Hilfe, die UNSER Handbuch
# an der passenden Stelle öffnet. Eigener Weg statt NVDAs gui.contextHelp: dessen showHelp öffnet immer NVDAs Benutzerhandbuch (userGuide.html),
# ein Add-on kann dort kein eigenes Handbuch eintragen. Wir binden darum selbst wx.EVT_HELP (das wx bei F1 auf das Feld mit dem Fokus schickt)
# und öffnen doc/<Sprache>/readme.html#<Anker> des Add-ons.
#
# Pro Feld steht hier (Schlüssel -> Text, Anker). Der Text hat zwei Sätze: was das Feld tut, und wann man es braucht. Die Anker sind die
# Überschriften des Handbuchs (werkzeug/handbuch-html.py macht aus jeder Überschrift eine Kennung); "python -I hilfe.py" prüft, dass alle da sind.

from __future__ import annotations

try:
	from .sprache import _, N_
except ImportError:  # als Skript gestartet (python -I hilfe.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s

# Anker im Handbuch: Kennung -> (deutsche Kennung, englische Kennung)
ANKER: dict[str, tuple[str, str]] = {
	"einstellungen": ("13-die-einstellungsseiten", "13-the-settings-pages"),
	"seiteNVZoom": ("seite-nvzoom", "page-nvzoom"),
	"update": ("neue-fassungen-melden", "announcing-new-versions"),
	"seiteLesen": ("seite-nvzoom-lesen", "page-nvzoom-reading"),
	"seiteErweitert": ("seite-nvzoom-erweitert", "page-nvzoom-advanced"),
	"ansichten": ("5-ansichten", "5-views"),
	"teilung": ("teilung", "split-dividing-the-screen"),
	"lokator": ("lokator", "locator"),
	"farbfilter": ("farbfilter", "colour-filters"),
	"helligkeit": ("helligkeit-kontrast-saettigung-und-toenung", "brightness-contrast-saturation-and-tint"),
	"glaettung": ("glaettung", "smoothing"),
	"mauszeiger": ("mauszeiger", "mouse-pointer"),
	"zeigerLokator": ("zeiger-lokator-dauerhaft", "pointer-locator-permanent"),
	"schreibmarke": ("schreibmarke", "text-cursor"),
	"fokusRahmen": ("fokus-rahmen", "focus-frame"),
	"markierung": ("markierungsfarbe-und-markierungsstaerke", "marking-colour-and-marking-strength"),
	"lesezeile": ("lesezeile", "reading-line"),
	"folgen": ("wem-die-lupe-folgt", "what-the-magnifier-follows"),
	"ausrichtung": ("ausrichtung", "alignment"),
	"maus": ("maus-mitfuehren-und-maus-holen", "mouse-follows-and-bring-the-mouse"),
	"gleiten": ("sanftes-gleiten", "smooth-gliding"),
	"scrollen": ("stetiges-scrollen", "continuous-scrolling"),
	"zoomschritte": ("zoomschritte", "zoom-steps"),
	"mausrad": ("zoom-mit-dem-mausrad", "zoom-with-the-mouse-wheel"),
	"mitlesen": ("mitlesen-mit-wort-hervorhebung", "reading-along-with-word-highlighting"),
	"textansicht": ("textansicht-prompter-und-ticker", "text-view-prompter-and-ticker"),
	"lesewerkzeuge": ("einstellungen-fuer-die-lesewerkzeuge", "settings-for-the-reading-tools"),
	"kontext": ("kontextansicht", "context-view"),
	"bedienfenster": ("11-das-bedienfenster", "11-the-control-panel"),
	"sprachbefehle": ("sprachbefehle", "voice-commands"),
	"kiHilfe": ("ki-hilfe", "ai-help"),
	"start": ("alles-spaeter-aendern", "changing-everything-later"),
	"export": ("export-und-import", "export-and-import"),
	"mehrereBildschirme": ("mehrere-bildschirme", "several-screens"),
}

# Feldkennung -> (Erklärung, Anker-Kennung). Zwei Sätze: was es tut, wann man es braucht.
FELDER: dict[str, tuple[str, str]] = {
	# Seite NVZoom
	"zoom": (N_("Stellt ein, wie stark die Lupe vergrößert. Wählen Sie eine höhere Stufe, wenn Sie Text noch nicht gut genug lesen können."), "ansichten"),
	"filter": (N_("Ändert die Farben der Lupe, zum Beispiel hell auf dunkel. Das hilft bei Blendempfindlichkeit oder wenn Sie Farben schlecht unterscheiden."), "farbfilter"),
	"helligkeit": (N_("Macht das Lupenbild heller oder dunkler. Nutzen Sie es, wenn das Bild blendet oder zu blass wirkt."), "helligkeit"),
	"kontrast": (N_("Macht den Unterschied zwischen Hell und Dunkel im Lupenbild stärker oder schwächer. Mehr Kontrast hilft, wenn Text verwaschen aussieht."), "helligkeit"),
	"glaettung": (N_("Wie die vergrößerten Bildpunkte aussehen. Scharf: glatte, scharfe Kanten, am besten für Schrift; Weich: sanfte Übergänge, gut für Fotos; Pixel: jeder Bildpunkt als eckiges Quadrat."), "glaettung"),
	"fetteSchrift": (N_("Zeichnet Text mit kräftigeren Strichen. Das hilft, wenn Buchstaben zu dünn oder zu blass wirken. Es wirkt ab 2-fach und nur dort, wo die Lupe die Schrift neu zeichnet, zum Beispiel in Browsern, im Editor und in Word."), "glaettung"),
	"zeigerGroesse": (N_("Macht den Mauszeiger in der Lupe größer. Wählen Sie eine höhere Stufe, wenn Sie den Zeiger schlecht finden."), "mauszeiger"),
	"zeigerFarbe": (N_("Färbt den Mauszeiger in der Lupe, einfarbig bis zum Rand. Invertiert wird er über dunklem Grund hell und über hellem dunkel - so bleibt er überall zu sehen."), "mauszeiger"),
	"zeigerLokator": (N_("Zeichnet dauerhaft einen Kreis, ein Kreuz oder ein Fadenkreuz um den Mauszeiger. Das hilft, wenn Sie den Zeiger oft aus den Augen verlieren."), "zeigerLokator"),
	"schreibmarke": (N_("Hebt die Schreibmarke hervor, den blinkenden Strich beim Tippen. Das hilft, wenn Sie beim Schreiben die Stelle suchen."), "schreibmarke"),
	"fokusRahmen": (N_("Zeichnet einen Rahmen, einen Block oder einen Unterstrich um das Element mit dem Tastaturfokus. Das hilft, beim Springen mit Tab zu sehen, wo Sie sind."), "fokusRahmen"),
	"markierungFarbe": (N_("Eine Farbe für Schreibmarke, Fokus-Rahmen, Lokator und Mitlesen. Wählen Sie eine, die sich von Ihren Fenstern gut abhebt."), "markierung"),
	"nurBildschirm": (N_("Legt fest, ob die Lupe alle angeschlossenen Bildschirme vergrößert oder nur einen. Wählen Sie einen Bildschirm, wenn der andere unvergrößert bleiben soll: Die Lupe liegt dann nur auf ihm und folgt nur auf ihm, und der andere bleibt immer frei bedienbar."), "mehrereBildschirme"),
	"rahmenDicke": (N_("Bestimmt in Pixeln, wie dick die Rahmen um den Fokus, das gelesene Wort und die Einfrieransicht sind; wirkt auch auf die Hervorhebung von NVDA, wenn sie eingeschaltet ist. Automatisch richtet sich die Dicke nach der Markierungsstärke."), "markierung"),
	"markierungStaerke": (N_("Bestimmt, wie kräftig Schreibmarke und Fokus-Rahmen gezeichnet werden. Wählen Sie dicker, wenn Sie die Markierung schlecht sehen."), "markierung"),
	"ansicht": (N_("Legt fest, wo die Lupe erscheint: auf dem ganzen Bildschirm, in einem Fenster, als Zeile oder an einer Bildschirmseite. Vollbild passt für die meisten; wer das Programm daneben sehen will, nimmt eine angedockte Ansicht."), "ansichten"),
	"ansichtAnteil": (N_("Bestimmt in Prozent, wie viel vom Bildschirm die Lupe einnimmt. Das gilt nur bei Lupenfenster, Zeilenlupe und angedockter Ansicht."), "ansichten"),
	"teilung": (N_("Teilt den Bildschirm: Das Programm bekommt eine Hälfte, die Lupe die andere. Das ist praktisch, wenn Sie vergrößert lesen und das Original daneben sehen wollen."), "teilung"),
	"teilungAnteil": (N_("Bestimmt in Prozent, wie groß die Lupen-Hälfte bei der Teilung ist. Das gilt nur, wenn die Teilung eingeschaltet ist."), "teilung"),
	"lokator": (N_("Markiert in der unvergrößerten Hälfte, welcher Bereich gerade vergrößert ist. Das hilft, sich bei angedockter Ansicht oder Teilung zurechtzufinden."), "lokator"),
	"beimStart": (N_("Schaltet die Lupe gleich beim Start von NVDA ein. Das ist sinnvoll, wenn Sie ohne Vergrößerung nicht arbeiten können."), "start"),
	"bedienBeimStart": (N_("Öffnet das Bedienfenster, wenn die Lupe startet, auch beim automatischen Start mit NVDA. Lassen Sie es aus, wenn Sie die Lupe nur mit Tasten bedienen."), "bedienfenster"),
	"sprachbefehle": (N_("Erlaubt Sprachbefehle wie „größer“ oder „Lupe aus“. Das Mikrofon hört nur nach NVDA+Z, W einige Sekunden zu, nichts wird aufgezeichnet oder ins Internet geschickt. In ruhiger Umgebung oder mit Headset klappt es am besten."), "sprachbefehle"),
	"kiHilfe": (N_("Lässt Bilder, Grafiken und Fenster auf Tastendruck von einer KI beschreiben. Dafür wird ein weiteres kostenloses Add-on geladen, und Sie brauchen einen eigenen Schlüssel bei einem KI-Dienst. Ein Assistent führt Sie durch das Einrichten."), "kiHilfe"),
	"assistent": (N_("Öffnet den Startassistenten mit den wichtigsten Fragen. Das ist praktisch, um alles noch einmal in Ruhe durchzugehen."), "start"),
	"export": (N_("Schreibt alle NVZoom-Einstellungen in eine Datei. Nützlich als Sicherung oder um sie auf einen anderen Computer mitzunehmen."), "export"),
	"update": (N_("NVZoom sagt beim Start von NVDA Bescheid, wenn es eine neue Fassung gibt, und installiert nichts selbst. Schalten Sie es aus, wenn Sie nie gefragt werden möchten."), "update"),
	"import": (N_("Liest NVZoom-Einstellungen aus einer Datei, die Sie vorher exportiert haben. Nützlich auf einem neuen Computer; sie gelten nach OK."), "export"),
	# Seite NVZoom: Lesen
	"lesezeile": (N_("Zeigt eine Zeile mit dem Text am Fokus in großer Schrift. Das hilft, wenn Sie lieber eine Zeile als den ganzen Ausschnitt lesen."), "lesezeile"),
	"lesezeileHoehe": (N_("Bestimmt die Höhe der Lesezeile in Prozent des Bildschirms. Wählen Sie mehr, wenn Ihnen die Schrift noch zu klein ist."), "lesezeile"),
	"lesezeileFarbpaar": (N_("Wählt die Farben von Schrift und Hintergrund für Lesezeile und Textansicht. Nehmen Sie das Paar, das Sie am besten lesen."), "lesezeile"),
	"lesezeileSchrift": (N_("Wählt die Schriftart für Lesezeile und Textansicht. Nehmen Sie eine Schrift, die Sie gut lesen."), "lesezeile"),
	"lesezeileKante": (N_("Legt fest, ob die Lesezeile am unteren oder am oberen Bildschirmrand liegt. Wählen Sie oben, wenn unten schon etwas steht."), "lesezeile"),
	"mitlesenArt": (N_("Bestimmt die Form der Hervorhebung beim Mitlesen: Block, Unterstrich oder Rahmen. Wählen Sie die, die Sie im Text am besten verfolgen."), "mitlesen"),
	"mitlesenEinheit": (N_("Hebt beim Mitlesen ein Wort, eine Zeile oder einen Satz hervor. Größere Einheiten helfen, wenn die Wörter zu schnell wandern."), "mitlesen"),
	"textansichtArt": (N_("Zeigt den Text als Prompter mit mehreren Zeilen oder als Ticker mit einer Laufzeile. Wählen Sie, was sich bei Ihnen leichter lesen lässt."), "textansicht"),
	"textansichtPlatz": (N_("Legt fest, ob die Textansicht den ganzen Bildschirm oder nur die untere Hälfte füllt. Die untere Hälfte lässt das Programm darüber sichtbar."), "textansicht"),
	"textansichtVorlesen": (N_("Liest den Text vor, sobald die Textansicht aufgeht. Das ist praktisch, wenn Sie hören und lesen wollen."), "textansicht"),
	"zwischenablageAnzeigen": (N_("Zeigt den vorgelesenen Text der Zwischenablage in der Textansicht; sonst wird er nur gesprochen. Das ist sinnvoll, wenn Sie mitlesen wollen."), "lesewerkzeuge"),
	# Seite NVZoom: Erweitert
	"zoomEigene": (N_("Kreuzen Sie an, bei welchen Vergrößerungen die Zoomtasten stehen bleiben. Ist nichts angekreuzt, gelten die feinen Stufen."), "zoomschritte"),
	"zoomSchritte": (N_("Bestimmt, wie groß ein Zoomschritt der Tasten ist: fein, grob mit ganzen Zahlen, stufenlos oder nur Ihre eigenen Stufen. Grob geht schneller, fein trifft die Wunschgröße genauer."), "zoomschritte"),
	"ausrichtung": (N_("Bestimmt, wie die Ansicht Maus, Fokus und Schreibmarke folgt: zentriert (der Punkt bleibt in der Mitte, den Bildschirmrand sieht man früh) oder erst, wenn er in den Randbereich kommt. Die Randvariante bewegt das Bild ruhiger."), "ausrichtung"),
	"ausrichtungRand": (N_("Bestimmt in Prozent, wie breit der Randbereich ist, bevor die Ansicht nachrückt. Das gilt nur bei der Ausrichtung innerhalb der Kante."), "ausrichtung"),
	"schreibmarkeRuhig": (N_("Beim Schreiben bleibt der Text stehen, solange die Schreibmarke in der mittleren Hälfte des Bildes ist. Erst danach rückt er nach. Ausgeschaltet bleibt die Schreibmarke immer in der Mitte und der Text wandert mit."), "ausrichtung"),
	"scrollTempo": (N_("Bestimmt das Tempo des stetigen Scrollens, von 1 langsam bis 5 schnell. Stellen Sie es auf Ihre Lesegeschwindigkeit ein."), "scrollen"),
	"gleiten": (N_("Lässt die Ansicht sanft zum Ziel gleiten, statt zu springen. Das ist ruhiger für die Augen; schalten Sie es aus, wenn Sie sofortige Sprünge bevorzugen."), "gleiten"),
	"lupeFolgt": (N_("Legt fest, wem die Lupe folgt: allem, nur Text und Maus oder nur der Maus. Wählen Sie weniger, wenn das Bild zu oft springt."), "folgen"),
	"meldungenSpringen": (N_("Springt kurz zu Meldungen und Tooltips und danach zurück. So übersehen Sie keine Meldung außerhalb der Ansicht."), "folgen"),
	"mausMitfuehren": (N_("Setzt die Maus mit dem Fokus mit, sodass Klicks treffen, was die Lupe zeigt. Das ist wichtig, wenn Sie nach dem Springen mit Tab klicken."), "maus"),
	"radZoom": (N_("Zoomt mit dem Mausrad zusammen mit einer Zusatztaste. Das wechselt schnell die Stärke; lassen Sie es aus, wenn Sie das Rad sonst brauchen."), "mausrad"),
	"zeigerLokatorBedingung": (N_("Bestimmt, ob der Zeiger-Lokator immer zu sehen ist oder nur, während sich die Maus bewegt. Nur bei Bewegung stört beim Lesen weniger. Das gilt nur, wenn der Zeiger-Lokator eingeschaltet ist."), "zeigerLokator"),
	"kontextAn": (N_("Zeigt Zusatzinformationen von anderswo auf dem Bildschirm in einem Kasten, zum Beispiel die Bearbeitungsleiste in Excel. Das erspart langes Suchen."), "kontext"),
	"kontextPlatz": (N_("Legt fest, wo der Kontextkasten liegt: automatisch nahe beim Fokus oder an einer festen Stelle. Fest ist ruhiger. Das gilt nur, wenn die Kontextansicht eingeschaltet ist."), "kontext"),
	"bedienThema": (N_("Bestimmt die Farben des Bedienfensters. Automatisch folgt den Einstellungen von Windows (hell, dunkel oder hoher Kontrast)."), "bedienfenster"),
}


def erklaerung(kennung: str) -> str:
	"""Der (übersetzte) Erklärungstext eines Feldes."""
	return _(FELDER[kennung][0])


def ankerFuer(kennung: str, sprache: str) -> str:
	"""Anker im Handbuch für ein Feld; englisch für "en", sonst deutsch."""
	de, en = ANKER[FELDER[kennung][1]]
	return en if sprache == "en" else de


def handbuchAdresse(kennung: str, sprache: str, pfad: str) -> str:
	"""file:///...readme.html#anker aus dem Dateipfad des Handbuchs."""
	import pathlib

	return pathlib.Path(pfad).resolve().as_uri() + "#" + ankerFuer(kennung, sprache)


def oeffneHandbuch(kennung: str) -> bool:
	"""Öffnet das Handbuch des Add-ons an der Stelle des Feldes. Im Secure Mode (kein Browser) und ohne Handbuch: False."""
	try:
		from . import sicher

		if sicher.istSicher():
			return False
	except ImportError:
		pass
	try:
		import os
		import webbrowser

		import addonHandler

		pfad = addonHandler.getCodeAddon().getDocFilePath()  # passend zur NVDA-Sprache (Rückfall: Englisch), wie bei "Handbuch"
		if not pfad or not os.path.isfile(pfad):
			return False
		sprache = os.path.basename(os.path.dirname(pfad))  # doc/<sprache>/readme.html
		adresse = handbuchAdresse(kennung, sprache, pfad)
		if webbrowser.open(adresse):
			return True
		os.startfile(pfad)  # Rückfall: Handbuch ohne Sprungziel
		return True
	except Exception:
		try:
			from logHandler import log

			log.error("NVZoom: Hilfe zum Feld nicht geöffnet", exc_info=True)
		except ImportError:
			pass
		return False


def _beschreibungKlasse():
	"""wx.Accessible, das nur die Beschreibung liefert (alles andere: Standardverhalten des Steuerelements, also Name und Rolle bleiben)."""
	import wx

	class Beschreibung(wx.Accessible):
		def __init__(self, fenster, text):
			super().__init__(fenster)
			self._text = text

		def GetDescription(self, childId):
			if childId == 0:
				return wx.ACC_OK, self._text
			return wx.ACC_NOT_IMPLEMENTED, ""

	return Beschreibung


BESCHREIBUNG_FUER_BILDSCHIRMLESER = True  # False: nur Kurzinfo und F1 (falls die Beschreibung beim Bildschirmleser Probleme macht)


def erklaere(steuerelement, kennung: str) -> None:
	"""Kurzinfo, Beschreibung (für den Bildschirmleser) und F1 an ein Feld hängen. Fehler stören die Seite nie."""
	import wx

	if steuerelement is None or kennung not in FELDER:
		return
	text = erklaerung(kennung)
	try:
		steuerelement.SetToolTip(text)
		steuerelement.SetHelpText(text)
	except Exception:
		pass
	if BESCHREIBUNG_FUER_BILDSCHIRMLESER:
		try:
			steuerelement.SetAccessible(_beschreibungKlasse()(steuerelement, text))
		except Exception:
			pass
	steuerelement.Bind(wx.EVT_HELP, lambda evt, k=kennung: oeffneHandbuch(k))  # nicht weiterreichen: sonst öffnet NVDAs Dialog sein eigenes Handbuch


def erklaereSeite(seite, zuordnung: dict[str, str]) -> None:
	"""Für eine ganze Seite: zuordnung = Name des Attributs der Seite -> Feldkennung. Fehlende Attribute (Funktion der Maschine nicht da) werden übersprungen.
	F1 auf der Seite selbst (nicht auf einem Feld) öffnet den Abschnitt zur Seite."""
	for attribut, kennung in zuordnung.items():
		erklaere(getattr(seite, attribut, None), kennung)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	import os
	import re
	import sys

	assert all(a in ANKER for _t, a in FELDER.values()), [k for k, (_t, a) in FELDER.items() if a not in ANKER]
	for k, (t, _a) in FELDER.items():
		saetze = [s for s in re.split(r"(?<=[.!?])\s+", t.strip()) if s]
		assert 2 <= len(saetze) <= 3 and t.endswith("."), (k, t)
	assert handbuchAdresse("zoom", "de", __file__).startswith("file:///") and handbuchAdresse("zoom", "de", __file__).endswith("#5-ansichten")
	assert ankerFuer("zoom", "en") == "5-views" and ankerFuer("zoom", "fr") == "5-ansichten"
	# Anker im erzeugten Handbuch vorhanden?
	doc = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "doc")
	fehlt = []
	for sprache, index in (("de", 0), ("en", 1)):
		html = os.path.join(doc, sprache, "readme.html")
		if not os.path.isfile(html):
			print("Hinweis: Handbuch", html, "noch nicht gebaut - Anker nicht geprüft")
			continue
		inhalt = open(html, encoding="utf-8").read()
		ids = set(re.findall(r'id="([^"]+)"', inhalt))
		fehlt += [f"{sprache}:{a[index]}" for a in ANKER.values() if a[index] not in ids]
	assert not fehlt, fehlt
	print("hilfe.py: alle Prüfungen bestanden")
