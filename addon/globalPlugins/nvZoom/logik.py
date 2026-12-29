# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom: reine Logik ohne NVDA-Importe (Farbpaare, Stufen, Umrechnungen).
# Liegt getrennt, damit man sie ohne laufendes NVDA prüfen kann.
#
# Übersetzung (Quelltexte sind deutsch = msgid, siehe sprache.py):
#   - Namenstabellen (FILTER_NAMEN, FARBPAARE, FOKUS_FARBEN, ZEIGER_FARBEN, TOENUNGEN, ANSICHT_NAMEN, TEILUNG_NAMEN, LOKATOR_NAMEN, ...) tragen
#     die deutschen Namen, mit N_() markiert. Diese Namen werden in der Konfiguration gespeichert und verglichen, darum liefern ALLE
#     Funktionen mit "Namen" im Ergebnis (filterNamen, farbpaarNamen, fokusFarbeNamen, toenungNamen, zeigerFarbeNamen, glaettungNamen,
#     schreibmarkeFarbeNamen, schreibmarkeDickeNamen, ansichtNamenGeordnet, teilungNamenGeordnet) sowie ansichtName, teilungName,
#     lokatorName, zeigerName, radZoomName, naechstesFarbpaar, naechsteZeigerFarbe, die Tabellen selbst (auch GLEITEN_STUFEN, ZEIGER_NAMEN,
#     SCHREIBMARKE_ARTEN, START_NAMEN, WANN_NAMEN, ...) und Schichttaste.anzeige/.text DEUTSCH.
#     Wer sie anzeigt oder ansagt, ruft _(name) auf.
#   - Fertige Sätze/Anzeigetexte übersetzen die Funktionen selbst (der Aufrufer ruft nichts mehr auf): zoomText, statusText,
#     teilungAnsage, teilungAnteilText, lokatorAnsage, lokatorStatusText, zeigerLokatorAnsage, uebersichtText, einfrierenText,
#     schichtHilfeText, stufeName/stufenNamen ("0 % (unverändert)"; "+10 %" ist sprachneutral).
#   - Nicht übersetzt (technischer Text für Fehlermeldungen an den Entwickler): systeminfoText, featureLevelText.
try:
	from .sprache import _, N_, ngettext  # noqa: F401
except ImportError:  # als Skript gestartet (python -I logik.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s  # noqa: E731
	ngettext = lambda s, p, n: s if n == 1 else p  # noqa: E731

from typing import NamedTuple


class Farbpaar(NamedTuple):
	name: str
	schrift: int  # 0xRRGGBB
	grund: int  # 0xRRGGBB
	marke: int  # 0xRRGGBB, Hervorhebung des aktuellen Worts in der Lesezeile


FARBPAARE: tuple[Farbpaar, ...] = (
	Farbpaar(N_("Gelb auf Dunkelblau"), 0xFFEB3B, 0x0B1F4D, 0x2E7D32),  # Standard, heutige Werte
	Farbpaar(N_("Gelb auf Schwarz"), 0xFFEB3B, 0x000000, 0x1565C0),
	Farbpaar(N_("Weiß auf Schwarz"), 0xFFFFFF, 0x000000, 0xC62828),
	Farbpaar(N_("Schwarz auf Weiß"), 0x000000, 0xFFFFFF, 0xFFC107),
	Farbpaar(N_("Schwarz auf Gelb"), 0x000000, 0xFFEB3B, 0x4FC3F7),
	Farbpaar(N_("Grün auf Schwarz"), 0x00E676, 0x000000, 0x6A1B9A),
	Farbpaar(N_("Blau auf Gelb"), 0x0000CC, 0xFFEB3B, 0xFF9800),
	Farbpaar(N_("Weiß auf Dunkelblau"), 0xFFFFFF, 0x0B1F4D, 0x00796B),
)
STANDARD_FARBPAAR = FARBPAARE[0].name

FILTER_NAMEN = (N_("normal"), N_("invertiert"), N_("grau"), N_("zweifarbig (Beta)"), N_("smart invertiert"), N_("Helligkeit invertiert"), N_("Gelb auf Schwarz"), N_("zwei Farben"), N_("eingefärbt"))
FILTER_SMART = 4
FILTER_ZWEIFARBIG = 3
FILTER_HELLIGKEIT = 5  # Helligkeit spiegeln, Farbton bleibt (DLL mit lm_kannFilter)
# 26.12.2026: Gelb auf Schwarz gibt es nur im Add-on: die Maschine invertiert und tönt voll gelb (Weiß -> Schwarz, Schwarz -> Gelb, Grau -> dunkles Gelb).
FILTER_GELB_SCHWARZ = 6
GELB_AUF_SCHWARZ = 0xFFEB3B  # dasselbe Gelb wie im Farbpaar "Gelb auf Schwarz"
# 28.12.2026: weicher Verlauf zwischen zwei Farben (Maschinenfilter 6). 7 nimmt das Farbpaar aus "farbpaar", 8 Schwarz und die Farbe aus "einfaerbFarbe".
# In den Listen steht jede Farbe als eigener Eintrag (farbWahl), damit kein weiteres Feld nötig ist; die Taste C schaltet nur zur zuletzt gewählten.
FILTER_ZWEI_FARBEN = 7
FILTER_EINGEFAERBT = 8
MASCHINE_VERLAUF = 6
EINFAERB_FARBEN: tuple[tuple[str, int], ...] = (
	(N_("eingefärbt gelb"), 0xFFEB3B), (N_("eingefärbt orange"), 0xFFC266), (N_("eingefärbt grün"), 0x8CF09A), (N_("eingefärbt hellblau"), 0x99DAFF), (N_("eingefärbt rosa"), 0xFFBDD8),
)
FILTER_OHNE_SMART = 4  # Anzahl der Filter mit älterer DLL (ohne "smart invertiert")
# Filterstufe der DLL: 0 = ohne "smart invertiert" (4 Filter), 1 / True = mit smart (5), 2 = auch "Helligkeit invertiert" und "Gelb auf Schwarz" (7),
# 3 = auch "zwei Farben" und "eingefärbt" (9)
FILTER_ANZAHL_JE_STUFE = (FILTER_OHNE_SMART, 5, 7, 9)
FILTER_STUFE_MAX = len(FILTER_ANZAHL_JE_STUFE) - 1
# "zweifarbig (Beta)" ruht vorerst: nicht in den Auswahlen, nicht in der Maschine, kein Textwissen. Der Code bleibt; wer es freigibt, setzt das auf True.
ZWEIFARBIG_FREIGEGEBEN = False
# Befund C (09.11.): Rückmeldung verstand "bilinear / bikubisch / kantenscharf" nicht. Gespeichert und an die Maschine geschickt werden weiter deren Zahlen
# (0 aus, 1 bilinear, 2 bikubisch, 3 kantenscharf - alte Einstellungen gelten weiter), angeboten werden nur noch drei: Pixel, Weich, Scharf.
# "Weich (einfach)" (1, bilinear) kommt nur noch vom Leistungswächter (und aus alten Einstellungen: dort gilt es als "Weich").
GLAETTUNG_NAMEN = (N_("Pixel (eckig)"), N_("Weich (einfach)"), N_("Weich"), N_("Scharf (empfohlen)"))  # Name je Zahl der Maschine
GLAETTUNG_WAHL = (0, 2, 3)  # was die Oberfläche anbietet (Zahlen der Maschine)
GLAETTUNG_WAHL_OHNE_KANTENSCHARF = (0, 2)  # ältere DLL ohne "kantenscharf"


def glaettungWahl(kantenscharf: bool) -> tuple[int, ...]:
	return GLAETTUNG_WAHL if kantenscharf else GLAETTUNG_WAHL_OHNE_KANTENSCHARF


def glaettungNamen(kantenscharf: bool) -> tuple[str, ...]:
	"""Die angebotenen Glättungen (Namen, in der Reihenfolge der Auswahlliste); "Scharf" nur, wenn die DLL es kann."""
	return tuple(GLAETTUNG_NAMEN[w] for w in glaettungWahl(kantenscharf))


def glaettungName(wert) -> str:
	"""Name zu einer Zahl der Maschine (auch "Weich (einfach)" für 1, z. B. in der Meldung des Leistungswächters)."""
	try:
		return GLAETTUNG_NAMEN[int(begrenze(int(wert), 0, len(GLAETTUNG_NAMEN) - 1))]
	except (TypeError, ValueError):
		return GLAETTUNG_NAMEN[-1]


def glaettungBegrenze(wert, kantenscharf: bool) -> int:
	"""Gespeicherte Zahl -> Zahl für die Maschine, nur aus dem Angebot: 1 (bilinear, alt) gilt als Weich (2); ohne "kantenscharf" höchstens Weich;
	Unbrauchbares ergibt die beste angebotene Stufe."""
	wahl = glaettungWahl(kantenscharf)
	try:
		w = int(wert)
	except (TypeError, ValueError):
		return wahl[-1]
	if w == 1:
		return 2
	return int(begrenze(w, 0, wahl[-1]))


def glaettungWahlIndex(wert, kantenscharf: bool) -> int:
	"""Stelle in der Auswahlliste zur gespeicherten Zahl."""
	return glaettungWahl(kantenscharf).index(glaettungBegrenze(wert, kantenscharf))


def glaettungAusWahl(index, kantenscharf: bool) -> int:
	"""Zahl der Maschine zur Stelle in der Auswahlliste."""
	wahl = glaettungWahl(kantenscharf)
	try:
		return wahl[int(begrenze(int(index), 0, len(wahl) - 1))]
	except (TypeError, ValueError):
		return wahl[-1]


def glaettungAngehoben(wert) -> int:
	"""Einmalige Übernahme (Add-on 0.1.5): Glättung ist keine Kinderentscheidung, ältere gespeicherte Werte 0/1/2 (Pixel, Weich) werden "Scharf" (3).
	Unbrauchbares wird ebenfalls 3; was darüber liegt, bleibt 3."""
	return 3

# (Wert, Anzeigename); 0 = eigener Zeiger aus
# 28.12.2026: 15 Größen in den Listen; die Taste P springt weiter durch die fünf Hauptgrößen (ZEIGER_HAUPTSTUFEN)
ZEIGER_STUFEN = (1.0, 1.25, 1.5, 1.75, 2.0, 2.25, 2.5, 2.75, 3.0, 3.25, 3.5, 3.75, 4.0, 5.0, 6.0, 0.0)
ZEIGER_NAMEN = (N_("1-fach"), N_("1,25-fach"), N_("1,5-fach"), N_("1,75-fach"), N_("2-fach"), N_("2,25-fach"), N_("2,5-fach"), N_("2,75-fach"), N_("3-fach"), N_("3,25-fach"),
	N_("3,5-fach"), N_("3,75-fach"), N_("4-fach"), N_("5-fach"), N_("6-fach"), N_("Eigener Zeiger aus"))
ZEIGER_HAUPTSTUFEN = (1.0, 1.5, 2.0, 3.0, 4.0, 0.0)

# Fokus-Rahmen: benannte Farben (kein freier Farbwähler), 0xRRGGBB. Standard ist die erste.
FOKUS_FARBEN: tuple[tuple[str, int], ...] = (
	(N_("Magenta"), 0xFF00FF),
	(N_("Orange"), 0xFF8000),
	(N_("Rot"), 0xFF0000),
	(N_("Grün"), 0x00FF00),
	(N_("Gelb"), 0xFFFF00),
	(N_("Cyan"), 0x00FFFF),
)
FOKUS_RAHMEN_DICKE_MIN = 2
FOKUS_RAHMEN_DICKE_MAX = 12
FOKUS_RAHMEN_DICKE_STANDARD = 4
# Objekte, die mehr als diesen Anteil der Bildschirmfläche füllen (ganzes Dokument, Fenster), bekommen keinen Rahmen.
FOKUS_RAHMEN_MAX_FLAECHE = 0.7

# Sanftes Gleiten: (Anzeigename, Millisekunden); 0 = aus
GLEITEN_STUFEN: tuple[tuple[str, int], ...] = (
	(N_("aus"), 0),
	(N_("schnell (100 ms)"), 100),
	(N_("mittel (150 ms)"), 150),
	(N_("langsam (250 ms)"), 250),
)
GLEITEN_MAX = 500

SCHRIFTEN = ("Segoe UI", "Verdana", "Arial", "Tahoma", "Atkinson Hyperlegible")

ZOOM_MIN = 1.0
ZOOM_MAX = 64.0
ZOOM_SCHRITT_EINSTELLUNG = 0.25
# Feste Stufen für die Auswahlliste der Einstellungsseite (stufenlos geht es mit den Tasten).
ZOOM_STUFEN = (1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 8.0, 10.0, 12.0, 16.0, 20.0, 24.0, 32.0, 48.0, 64.0)


def zoomStufen(aktuell: float) -> list[float]:
	"""Die festen Stufen plus der aktuelle Wert, falls er (z. B. über die Tasten) dazwischen liegt."""
	aktuell = round(begrenze(aktuell, ZOOM_MIN, ZOOM_MAX), 2)
	stufen = list(ZOOM_STUFEN)
	if all(abs(s - aktuell) > 0.005 for s in stufen):
		stufen.append(aktuell)
	return sorted(stufen)


MITTE_MAX_KANTE = 600  # größere Objekte (Dokumente, Listen) behalten den Punkt von NVDA


def mitteStattEcke(punkt: tuple[int, int], ort: tuple[int, int, int, int]) -> tuple[int, int]:
	"""NVDA meldet für Schalter & Co. die linke obere Ecke. Für kleine Objekte nehmen wir die Mitte:
	die Lupe zeigt das ganze Objekt, und die mitgeführte Maus trifft es sicher (Klick auf die Ecke ist wackelig).
	ort = (links, oben, breite, hoehe) wie NVDAObject.location."""
	links, oben, breite, hoehe = ort
	if punkt != (links, oben) or breite <= 0 or hoehe <= 0:
		return punkt
	if breite > MITTE_MAX_KANTE or hoehe > MITTE_MAX_KANTE:
		return punkt
	return (links + breite // 2, oben + hoehe // 2)


STARTMENUE_APPS = ("startmenuexperiencehost", "searchhost", "searchapp", "searchui")


def startmenueOrtBrauchbar(ort) -> bool:
	"""Startmenü/Suche (17.12.2026): muss Windows das Startmenü erst laden, meldet NVDA das Suchfeld, während das Menü noch von unten hereingleitet -
	ohne Größe (0,0,0,0) und mit einer Schreibmarke unter dem Bildschirmrand, und dieses Objekt bleibt so. ort = (links, oben, breite, hoehe)."""
	return bool(ort) and ort[2] > 0 and ort[3] > 0


def startmenuePunkt(ort) -> tuple[int, int]:
	"""Zielpunkt im Suchfeld: vorn, wo man zu schreiben beginnt."""
	links, oben, breite, hoehe = ort
	return (links + min(67, breite // 2), oben + hoehe // 2)


def startmenueFeldImFenster(fenster, dpi: int, bildschirmHoehe: int):
	"""Rückfall, wenn Windows für das Suchfeld dauerhaft keinen Ort liefert (frisch geladenes Startmenü): das Feld sitzt oben links im Fenster von Startmenü/Suche.
	fenster = (links, oben, rechts, unten) in Bildschirmpixeln. Rückgabe wie NVDAObject.location, None solange das Fenster noch hereingleitet oder zu klein ist."""
	l, o, r, u = fenster
	s = (dpi or 96) / 96.0
	if r - l < 300 * s or u - o < 300 * s or o < 0 or u > bildschirmHoehe:
		return None
	x, y = l + int(round(45 * s)), o + int(round(45 * s))
	return (x - 67, y - 16, 400, 32)


def _selbsttestStartmenue() -> None:
	assert startmenuePunkt(startmenueFeldImFenster((360, 54, 1560, 1008), 144, 1080)) == (428, 122)
	assert startmenueFeldImFenster((360, 400, 1560, 1354), 144, 1080) is None, "gleitet noch herein"
	assert startmenueFeldImFenster((0, 0, 200, 100), 96, 1080) is None
	assert not startmenueOrtBrauchbar((0, 0, 0, 0)) and not startmenueOrtBrauchbar(None)
	assert startmenueOrtBrauchbar((361, 98, 1065, 48))
	assert startmenuePunkt((361, 98, 1065, 48)) == (428, 122)
	assert startmenuePunkt((10, 10, 40, 20)) == (30, 20)


def punktImObjekt(punkt: tuple[int, int], ort: tuple[int, int, int, int], rand: int = 16) -> bool:
	"""Liegt der Fokus-Punkt im fokussierten Objekt (mit etwas Rand)? Ist die Schreibmarke aus dem sichtbaren Teil eines Textfelds geblättert
	(Mausrad, Bildlaufleiste), meldet NVDA einen Punkt außerhalb (oft 0,0) - dann soll die Ansicht stehen bleiben. ort = (links, oben, breite, hoehe)."""
	links, oben, breite, hoehe = ort
	if breite <= 0 or hoehe <= 0:
		return True  # unbekannte Größe: nicht eingreifen
	x, y = punkt
	return links - rand <= x <= links + breite + rand and oben - rand <= y <= oben + hoehe + rand


def ortNachFenster(ort, fenster, faktor: float):
	"""Programme ohne DPI-Anpassung (alte Programme, PowerShell-Fenster): NVDA meldet manche Objekte (z. B. das Dateiname-Feld im Speichern-Dialog)
	in "logischen" Punkten - bei 200 % halb so groß, links oben verschoben. Liegt der Ort NICHT im echten Fensterrechteck (Bildschirmpixel), der mit
	faktor (System-DPI / 96) hochgerechnete aber schon, ist er logisch: zurück kommt der hochgerechnete Ort, sonst der unveränderte.
	ort = (links, oben, breite, hoehe), fenster = (links, oben, rechts, unten). Rückgabe (ort, umgerechnet)."""
	if not ort or not fenster or faktor <= 1.01:
		return ort, False
	links, oben, breite, hoehe = (int(w) for w in ort)
	fl, fo, fr, fu = (int(w) for w in fenster)
	if fr <= fl or fu <= fo or breite <= 0 or hoehe <= 0:
		return ort, False
	def drin(l, o, b, h, rand=8):
		return fl - rand <= l and fo - rand <= o and l + b <= fr + rand and o + h <= fu + rand
	if drin(links, oben, breite, hoehe):
		return ort, False
	neu = (int(round(links * faktor)), int(round(oben * faktor)), int(round(breite * faktor)), int(round(hoehe * faktor)))
	if drin(*neu):
		return neu, True
	return ort, False


def eckeStattSchreibmarke(punkt: tuple[int, int], ort: tuple[int, int, int, int]) -> bool:
	"""Meldet NVDA für ein GROSSES Objekt (Dokument, Editor) genau dessen linke obere Ecke, ist die Schreibmarke meist nicht sichtbar (aus dem Bild geblättert).
	Bleibt der Fokus im selben Objekt, soll die Ansicht dann nicht in die Ecke springen. ort = (links, oben, breite, hoehe)."""
	links, oben, breite, hoehe = ort
	return punkt == (links, oben) and (breite > MITTE_MAX_KANTE or hoehe > MITTE_MAX_KANTE)


def schreibmarkeStattEcke(punkt, ort, marke):
	"""Befund B (09.11.): beim (erneuten) Öffnen eines Word-Dokuments meldet NVDA für das Dokument nur dessen linke obere Ecke - die Schreibmarke ist noch nicht
	bekannt, und weil sie sich danach nicht bewegt, kommt nie ein besserer Punkt. Die Lupe blieb in der Ecke (Menüband) stehen, "Schrift scharf" fand keinen Text in der
	Ansicht. Kennt NVZoom die Schreibmarke selbst (marke = (links, oben, rechts, unten), Bildschirm-Pixel) und liegt sie im Objekt, gilt ihre Mitte statt der Ecke.
	Rückgabe: der Punkt der Schreibmarke oder None (dann bleibt alles wie bisher)."""
	if not ort or not marke or not eckeStattSchreibmarke(punkt, tuple(ort)):
		return None
	l, o, r, u = (int(w) for w in marke)
	if r < l or u <= o or (l, o, r, u) == (0, 0, 0, 0):
		return None
	mitte = ((l + r) // 2, (o + u) // 2)
	return mitte if punktImObjekt(mitte, tuple(ort), 0) else None


def zoomText(wert: float) -> str:
	"""3.0 -> "3-fach", 1.25 -> "1,25-fach"."""
	zahl = f"{wert:.2f}".rstrip("0").rstrip(".").replace(".", _(","))  # _(","): Dezimalzeichen der Sprache (Englisch: Punkt)
	return _("{zoom}-fach").format(zoom=zahl)

HOEHE_MIN = 0.05
HOEHE_MAX = 0.50


def farbpaarNamen() -> list[str]:
	return [p.name for p in FARBPAARE]


def farbpaarIndex(name: str) -> int:
	"""Index des Namens; unbekannte Namen ergeben 0 (Standard)."""
	for i, p in enumerate(FARBPAARE):
		if p.name == name:
			return i
	return 0


def farbpaarNachName(name: str) -> Farbpaar:
	return FARBPAARE[farbpaarIndex(name)]


def naechstesFarbpaar(name: str) -> str:
	return FARBPAARE[(farbpaarIndex(name) + 1) % len(FARBPAARE)].name


def zeigerIndex(wert: float) -> int:
	"""Index der Zeigerstufe, die dem Wert am nächsten liegt (bei Gleichstand die erste)."""
	bester = 0
	for i, stufe in enumerate(ZEIGER_STUFEN):
		if abs(stufe - wert) < abs(ZEIGER_STUFEN[bester] - wert):
			bester = i
	return bester


def naechsteZeigerGroesse(wert) -> float:
	"""Taste P: die nächste Hauptgröße; von einer Zwischengröße zur nächstgrößeren, nach der letzten (4-fach und darüber) aus, danach wieder 1-fach."""
	try:
		w = float(wert)
	except (TypeError, ValueError):
		return ZEIGER_HAUPTSTUFEN[0]
	if w <= 0.0:
		return ZEIGER_HAUPTSTUFEN[0]
	return next((s for s in ZEIGER_HAUPTSTUFEN if s > w + 0.01), 0.0)


def zeigerName(wert: float) -> str:
	return ZEIGER_NAMEN[zeigerIndex(wert)]


def schriftIndex(name: str) -> int:
	"""Index der Schrift; unbekannte Namen werden hinten angehängt gedacht, hier -> 0."""
	try:
		return SCHRIFTEN.index(name)
	except ValueError:
		return 0


def begrenze(wert: float, kleinster: float, groesster: float) -> float:
	return min(groesster, max(kleinster, wert))


def hoeheNachProzent(anteil: float) -> int:
	return int(round(begrenze(anteil, HOEHE_MIN, HOEHE_MAX) * 100))


def prozentNachHoehe(prozent: float) -> float:
	return begrenze(prozent / 100.0, HOEHE_MIN, HOEHE_MAX)


# --- Lesezeilen-Leiste: die Lesezeile als echte Leiste am Bildschirmrand (AppBar), unten oder oben ---
# Die Maschine reserviert den Platz (Windows schiebt maximierte Fenster selbst); gespeichert wird nur die Kante (lesezeileKante: 0 unten, 1 oben).
# Bei Lupenfenster und Zeilenlupe (Ansicht 5, 6) gibt es keine Leiste, dort bleibt die Zeile über dem Bild.
LESEZEILE_KANTEN = (N_("unten"), N_("oben"))


def lesezeileKanteBegrenze(wert) -> int:
	"""Gespeicherte Kante: 0 unten, 1 oben; Unbrauchbares gilt als unten."""
	try:
		return 1 if int(wert) == 1 else 0
	except (TypeError, ValueError):
		return 0


def lesezeileKanteWechseln(wert) -> int:
	"""unten <-> oben."""
	return 1 - lesezeileKanteBegrenze(wert)


def lesezeileKanteWirksam(wunsch, ansichtArt) -> int:
	"""Die Kante, an der die Leiste wirklich sitzt (gleiche Regel wie in der Maschine): Teilung unten (Ansicht 4) zwingt sie nach oben, Teilung oben (3)
	nach unten - zwei Leisten an derselben Kante würden sich um den Platz streiten."""
	k = lesezeileKanteBegrenze(wunsch)
	art = ansichtArt if isinstance(ansichtArt, int) else 0
	if art == 4 and k == 0:
		return 1
	if art == 3 and k == 1:
		return 0
	return k


def lesezeileLeisteGilt(ansichtArt) -> bool:
	"""Hat die Lesezeile bei dieser Ansicht eine Leiste? Vollbild und angedockt (0 bis 4); Lupenfenster/Zeilenlupe: Überlagerung."""
	return isinstance(ansichtArt, int) and 0 <= ansichtArt <= 4


def lesezeileKanteAnsage(wunsch, ansichtArt=0, lesezeileAn=True) -> str:
	"""Ansage: "Lesezeile unten"; mit Hinweis, wenn die Teilung die Kante umdreht, die Ansicht keine Leiste kennt oder die Lesezeile aus ist."""
	wirksam = lesezeileKanteWirksam(wunsch, ansichtArt)
	text = _("Lesezeile {kante}").format(kante=_(LESEZEILE_KANTEN[wirksam]))
	if not lesezeileLeisteGilt(ansichtArt):
		text += _(" (bei Lupenfenster und Zeilenlupe gilt das nicht, dort liegt die Zeile über dem Bild)")
	elif wirksam != lesezeileKanteBegrenze(wunsch):
		text += _(" (die Teilung belegt die andere Kante)")
	if not lesezeileAn:
		text += _(", die Lesezeile ist aus")
	return text


def fokusFarbeNamen() -> list[str]:
	return [n for n, _w in FOKUS_FARBEN]


def fokusFarbeIndex(name: str) -> int:
	"""Index des Farbnamens; unbekannte Namen ergeben 0 (Magenta)."""
	for i, (n, _w) in enumerate(FOKUS_FARBEN):
		if n == name:
			return i
	return 0


def fokusFarbeWert(name: str) -> int:
	return FOKUS_FARBEN[fokusFarbeIndex(name)][1]


def rahmenDicke(wert) -> int:
	"""Dicke begrenzt auf 2 bis 12; Unbrauchbares ergibt den Standard."""
	try:
		return int(begrenze(int(wert), FOKUS_RAHMEN_DICKE_MIN, FOKUS_RAHMEN_DICKE_MAX))
	except (TypeError, ValueError):
		return FOKUS_RAHMEN_DICKE_STANDARD


def gleitenIndex(ms: int) -> int:
	"""Index der Gleit-Stufe, die dem Wert am nächsten liegt (bei Gleichstand die kleinere)."""
	bester = 0
	for i, (_n, w) in enumerate(GLEITEN_STUFEN):
		if abs(w - ms) < abs(GLEITEN_STUFEN[bester][1] - ms):
			bester = i
	return bester


def gleitenMs(wert) -> int:
	"""Gleitdauer begrenzt auf 0 bis 500 ms; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, GLEITEN_MAX))
	except (TypeError, ValueError):
		return 0


def rahmenFuerOrt(ort, schirmBreite: int, schirmHoehe: int) -> tuple[int, int, int, int]:
	"""Rahmen-Rechteck (links, oben, rechts, unten) für ein NVDA-Objekt; (0, 0, 0, 0) = kein Rahmen.
	ort = (links, oben, breite, hoehe) wie NVDAObject.location. Kein Rahmen bei fehlendem oder leerem Ort
	und bei Objekten, die mehr als 70 % der Bildschirmfläche füllen (ganzes Dokument). Ist die Bildschirmgröße
	unbekannt (0), gilt nur die Prüfung auf leere Objekte."""
	keiner = (0, 0, 0, 0)
	if not ort:
		return keiner
	try:
		links, oben, breite, hoehe = (int(w) for w in ort)
	except (TypeError, ValueError):
		return keiner
	if breite <= 0 or hoehe <= 0:
		return keiner
	if schirmBreite > 0 and schirmHoehe > 0 and breite * hoehe > FOKUS_RAHMEN_MAX_FLAECHE * schirmBreite * schirmHoehe:
		return keiner
	return (links, oben, links + breite, oben + hoehe)


# --- Ausnahmen (Apps, die nicht vergrößert werden) und Ansicht (Vollbild/angedockt) ---

# NVDA selbst wird nie ausgenommen (sonst wären seine Dialoge nicht vergrößert).
NIE_AUSNEHMEN = ("nvda.exe", "nvda_slave.exe", "nvda_nouiaccess.exe")
AUSNAHMEN_MAX = 16

# Ansichtsarten wie in der Maschine (lm_setzeAnsicht): 0 Vollbild, 1 bis 4 angedockt (links, rechts, oben, unten),
# 5 Lupenfenster (Linse um die Maus), 6 Zeilenlupe. Die Nummer ist der gespeicherte Wert ("ansicht" in der Konfiguration).
ANSICHT_NAMEN = (N_("Vollbild"), N_("angedockt links"), N_("angedockt rechts"), N_("angedockt oben"), N_("angedockt unten"), N_("Lupenfenster"), N_("Zeilenlupe"))
ANSICHT_ANZAHL_ALT = 5  # ohne Etappe B der DLL: nur Vollbild und angedockt
# Reihenfolge in der Auswahl und beim Durchschalten mit Z (wie ZoomTexts "Zoom Window Type"): Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten.
ANSICHT_REIHENFOLGE = (0, 5, 6, 1, 2, 3, 4)
ANSICHT_REIHENFOLGE_ALT = (0, 1, 2, 3, 4)
ANSICHT_ANTEIL_MIN = 20  # angedockt
ANSICHT_ANTEIL_MIN_LINSE = 10
ANSICHT_ANTEIL_MIN_ZEILE = 5
ANSICHT_ANTEIL_MAX = 80
ANSICHT_ANTEIL_STANDARD = 50


def prozessName(pfad) -> str:
	"""Dateiname eines Programms in Kleinbuchstaben: "C:/Apps/Kamera.EXE" -> "kamera.exe". Unbrauchbares ergibt ""."""
	if not isinstance(pfad, str):
		return ""
	name = pfad.replace("/", "\\").rsplit("\\", 1)[-1].strip().lower()
	return name


def bereinigeAusnahmen(namen) -> list[str]:
	"""Namen in Kleinbuchstaben, ohne Leere, ohne Doppelte (Reihenfolge bleibt), ohne NVDA, höchstens 16."""
	aus: list[str] = []
	for n in namen or ():
		n = prozessName(n)
		if n and n not in NIE_AUSNEHMEN and n not in aus:
			aus.append(n)
	return aus[:AUSNAHMEN_MAX]


def schalteAusnahme(namen, name) -> tuple[list[str], bool | None]:
	"""Fügt den Prozessnamen hinzu oder entfernt ihn. Ergebnis: (neue Liste, Zustand);
	Zustand True = jetzt ausgenommen, False = wieder vergrößert, None = abgelehnt (leer, NVDA selbst oder Liste voll)."""
	liste = bereinigeAusnahmen(namen)
	n = prozessName(name)
	if not n or n in NIE_AUSNEHMEN:
		return liste, None
	if n in liste:
		liste.remove(n)
		return liste, False
	if len(liste) >= AUSNAHMEN_MAX:
		return liste, None
	liste.append(n)
	return liste, True


# --- Reiter "Programme" im NVZoom-Fenster (28.11.2026): jedes Programm hat EINEN Zustand, ein Klick schaltet weiter ja -> jetzt nicht -> nie -> ja.
# "nie" ist die gespeicherte Liste "ausnahmen"; "jetzt nicht" lebt nur im Arbeitsspeicher (gilt, bis NVDA neu startet - so gewählt).
# Beide zusammen sind die Programme, die nicht vergrößert werden (höchstens AUSNAHMEN_MAX, so viele Rechtecke nimmt die Maschine).

VERGROESSERN_JA, VERGROESSERN_JETZT_NICHT, VERGROESSERN_NIE = 0, 1, 2
# 28.11. abends (Rückmeldung: Reiter "erschließt sich nicht"): die Zustände sagen, wo das Programm beim Teilen steht
VERGROESSERN_NAMEN = (N_("vergrößert"), N_("links, nur jetzt"), N_("links, immer"))
# Teile von Windows, die zwar ein sichtbares Fenster melden, aber kein Programm sind, das man vergrößern oder nicht vergrößern wollte
# (gesehen 28.11. am Laptop: Sperrbildschirm "lockapp", Explorers unsichtbares "Backstop Window"). Sie erscheinen nicht im Reiter "Programme".
PROGRAMME_VERBORGEN = ("lockapp.exe", "textinputhost.exe", "shellexperiencehost.exe", "startmenuexperiencehost.exe", "searchhost.exe", "searchapp.exe")
FENSTER_VERBORGEN_TITEL = ("Backstop Window",)


def teilenProgrammWahl(vordergrund) -> str:
	"""T3 (Runde 23): NVDA+Umschalt+T ohne gewähltes Programm - das Programm im Vordergrund wird die Apps-Seite. Ergebnis: sein Prozessname,
	"" wenn es dafür nicht taugt (unbekannt, NVDA selbst, Explorer/Desktop/Taskleiste, Teile von Windows ohne eigenes Programm)."""
	n = prozessName(vordergrund)
	if not n or n in NIE_AUSNEHMEN or n == "explorer.exe" or n in PROGRAMME_VERBORGEN:
		return ""
	return n


def nichtVergroessert(nie, jetztNicht) -> list[str]:
	"""Alle Programme, die gerade nicht vergrößert werden: erst "nie", dann "jetzt nicht", ohne Doppelte, höchstens AUSNAHMEN_MAX."""
	return bereinigeAusnahmen(list(nie or ()) + list(jetztNicht or ()))


def vergroessernZustand(name, nie, jetztNicht) -> int:
	n = prozessName(name)
	if n in bereinigeAusnahmen(nie):
		return VERGROESSERN_NIE
	if n in bereinigeAusnahmen(jetztNicht):
		return VERGROESSERN_JETZT_NICHT
	return VERGROESSERN_JA


def setzeVergroessern(name, zustand, nie, jetztNicht) -> tuple[list[str], list[str], bool]:
	"""Setzt den Zustand eines Programms. Ergebnis (neue nie-Liste, neue jetzt-nicht-Liste, ok). Abgelehnt (ok False, Listen unverändert):
	leerer Name, NVDA selbst, unbekannter Zustand oder schon AUSNAHMEN_MAX andere Programme nicht vergrößert."""
	nie, jetzt = bereinigeAusnahmen(nie), bereinigeAusnahmen(jetztNicht)
	n = prozessName(name)
	if not n or n in NIE_AUSNEHMEN or zustand not in (VERGROESSERN_JA, VERGROESSERN_JETZT_NICHT, VERGROESSERN_NIE):
		return nie, jetzt, False
	andere = [x for x in nichtVergroessert(nie, jetzt) if x != n]
	if zustand != VERGROESSERN_JA and len(andere) >= AUSNAHMEN_MAX:
		return nie, jetzt, False
	nie = [x for x in nie if x != n]
	jetzt = [x for x in jetzt if x != n]
	if zustand == VERGROESSERN_NIE:
		nie.append(n)
	elif zustand == VERGROESSERN_JETZT_NICHT:
		jetzt.append(n)
	return nie, jetzt, True


def naechsterVergroessernZustand(zustand: int) -> int:
	"""ja -> jetzt nicht -> nie -> ja."""
	return (zustand + 1) % 3 if zustand in (0, 1, 2) else VERGROESSERN_JA


class ProgrammZeile(NamedTuple):
	name: str  # Prozessname, z. B. "winword.exe" (Schlüssel für "nie" und "jetzt nicht")
	titel: str  # Fenstertitel, "" wenn das Programm nicht offen ist
	zustand: int  # VERGROESSERN_*
	offen: bool
	eigene: bool  # hat ein NVZoom-Programmprofil (eigene Einstellungen)


def appVonProzess(name) -> str:
	"""'WinWord.EXE' -> 'winword' (Name, unter dem NVDA und die Programmprofile ein Programm kennen)."""
	n = prozessName(name)
	return n[:-4] if n.endswith(".exe") else n


def programmZeilen(laufend, nie, jetztNicht, eigene=()) -> list[ProgrammZeile]:
	"""Die Zeilen des Reiters: zuerst alle offenen Programme (laufend = [(Prozessname, Titel)], nach Name), dann nicht offene, die "nie" haben
	oder eigene Einstellungen (damit man sie zurückholen bzw. vergessen kann). eigene = Programmnamen der Profile (ohne .exe).
	"jetzt nicht" von Programmen, die nicht mehr offen sind, wird nicht gezeigt (wirkt aber weiter, bis NVDA neu startet)."""
	eigeneApps = {appVonProzess(a) for a in eigene or () if appVonProzess(a)}
	zeilen: list[ProgrammZeile] = []
	offen: set[str] = set()
	for name, titel in sorted(laufend or (), key=lambda e: prozessName(e[0])):
		n = prozessName(name)
		if not n or n in NIE_AUSNEHMEN or n in offen or n in PROGRAMME_VERBORGEN:
			continue
		offen.add(n)
		zeilen.append(ProgrammZeile(n, str(titel or ""), vergroessernZustand(n, nie, jetztNicht), True, appVonProzess(n) in eigeneApps))
	zu = set(bereinigeAusnahmen(nie)) | {a + ".exe" for a in eigeneApps}
	offenApps = {appVonProzess(n) for n in offen}
	for n in sorted(zu):
		if n in offen or appVonProzess(n) in offenApps:
			continue
		zeilen.append(ProgrammZeile(n, "", vergroessernZustand(n, nie, jetztNicht), False, appVonProzess(n) in eigeneApps))
	return zeilen


def programmZeileText(z: ProgrammZeile, name: str = "") -> str:
	"""Gesprochener und angezeigter Text einer Zeile: "winword, Aufsatz.docx, links, nur jetzt, eigene Einstellungen"."""
	teile = [name or appVonProzess(z.name)]
	if z.offen and z.titel:
		teile.append(z.titel)
	elif not z.offen:
		teile.append(_("nicht offen"))
	teile.append(_(VERGROESSERN_NAMEN[z.zustand]))
	if z.eigene:
		teile.append(_("eigene Einstellungen"))
	return ", ".join(teile)


def ausgenommeneRechtecke(fenster, namen) -> list[tuple[int, int, int, int]]:
	"""fenster: Folge aus (prozessname, (links, oben, rechts, unten)). Liefert die Rechtecke der Fenster ausgenommener Apps:
	nur Namen aus der Liste (Groß/Klein egal), leere und unsinnige Rechtecke fallen weg, ohne Doppelte, in fester Reihenfolge
	(sortiert, damit eine Änderung der Fenster-Reihenfolge nichts neu sendet), höchstens 16."""
	gesucht = set(bereinigeAusnahmen(namen))
	if not gesucht:
		return []
	ergebnis: set[tuple[int, int, int, int]] = set()
	for name, rechteck in fenster:
		if prozessName(name) not in gesucht:
			continue
		try:
			links, oben, rechts, unten = (int(w) for w in rechteck)
		except (TypeError, ValueError):
			continue
		if rechts <= links or unten <= oben:
			continue
		ergebnis.add((links, oben, rechts, unten))
	return sorted(ergebnis)[:AUSNAHMEN_MAX]


def ansichtArt(wert, etappeB: bool = True) -> int:
	"""Ansicht 0 bis 6 (ohne Etappe B der DLL 0 bis 4); Unbrauchbares ergibt 0 (Vollbild)."""
	try:
		grenze = (len(ANSICHT_NAMEN) if etappeB else ANSICHT_ANZAHL_ALT) - 1
		return int(begrenze(int(wert), 0, grenze))
	except (TypeError, ValueError):
		return 0


def ansichtReihenfolge(etappeB: bool = True) -> tuple[int, ...]:
	return ANSICHT_REIHENFOLGE if etappeB else ANSICHT_REIHENFOLGE_ALT


def naechsteAnsicht(art, etappeB: bool = True) -> int:
	"""Die nächste Ansicht in der Reihenfolge Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten (dann wieder Vollbild)."""
	reihe = ansichtReihenfolge(etappeB)
	return reihe[(reihe.index(ansichtArt(art, etappeB)) + 1) % len(reihe)]


def ansichtName(art) -> str:
	return ANSICHT_NAMEN[ansichtArt(art)]


def ansichtNamenGeordnet(etappeB: bool = True) -> list[str]:
	"""Die Namen für die Auswahlliste, in der Reihenfolge von Z."""
	return [ANSICHT_NAMEN[a] for a in ansichtReihenfolge(etappeB)]


def ansichtIndex(art, etappeB: bool = True) -> int:
	"""Platz der Ansicht in der Auswahlliste."""
	return ansichtReihenfolge(etappeB).index(ansichtArt(art, etappeB))


def ansichtArtAusIndex(index, etappeB: bool = True) -> int:
	"""Ansichtsart (gespeicherter Wert) zum Platz in der Auswahlliste; Unbrauchbares ergibt Vollbild."""
	reihe = ansichtReihenfolge(etappeB)
	try:
		return reihe[int(begrenze(int(index), 0, len(reihe) - 1))]
	except (TypeError, ValueError):
		return 0


def ansichtAnteilGrenzen(art=None) -> tuple[int, int]:
	"""Kleinster und größter Anteil in Prozent: Lupenfenster 10 bis 80, Zeilenlupe 5 bis 80, sonst (angedockt) 20 bis 80."""
	kleinster = ANSICHT_ANTEIL_MIN
	if art == 5:
		kleinster = ANSICHT_ANTEIL_MIN_LINSE
	elif art == 6:
		kleinster = ANSICHT_ANTEIL_MIN_ZEILE
	return kleinster, ANSICHT_ANTEIL_MAX


def ansichtAnteilProzent(wert, art=None) -> int:
	"""Anteil der Lupe in Prozent (Grenzen je nach Ansicht, siehe ansichtAnteilGrenzen); Unbrauchbares ergibt 50."""
	kleinster, groesster = ansichtAnteilGrenzen(art)
	try:
		return int(begrenze(int(wert), kleinster, groesster))
	except (TypeError, ValueError):
		return ANSICHT_ANTEIL_STANDARD


def ansichtAnteil(prozent, art=None) -> float:
	return ansichtAnteilProzent(prozent, art) / 100.0


# --- Bildschirmteilung: Fenster neben der Lupe (die Teilung ist die angedockte Ansicht plus Fensterverwaltung) ---

# Gespeicherter Wert "teilung": 0 aus, sonst die Seite der LUPE wie bei der angedockten Ansicht (1 links, 2 rechts, 3 oben, 4 unten);
# das Fenster mit dem Fokus liegt auf der Gegenseite ("Rest").
TEILUNG_NAMEN = (N_("aus"), N_("Lupe links"), N_("Lupe rechts"), N_("Lupe oben"), N_("Lupe unten"))
# Reihenfolge in der Auswahl und beim Durchschalten mit T wie ZoomText im Uhrzeigersinn: aus, Lupe oben, rechts, unten, links (dann wieder aus).
TEILUNG_REIHENFOLGE = (0, 3, 2, 4, 1)
TEILUNG_ANTEIL_MIN = 20
TEILUNG_ANTEIL_MAX = 80
TEILUNG_ANTEIL_STANDARD = 50
TEILUNG_SCHRITT = 5  # Alt+Pfeil: Linie um 5 Prozent
TEILUNG_SCHRITT_FEIN = 1  # Alt+Umschalt+Pfeil: um 1 Prozent
TEILUNG_REST_MIN = 100  # ein Rest, der in einer Richtung kleiner ist (Pixel), gilt als ungültig
TEILUNG_TOLERANZ = 2  # so viele Pixel Abweichung gelten noch als "passt"
TEILUNG_LAGEN_MAX = 32  # so viele Fensterlagen werden höchstens gemerkt
# Fenster, die nie angefasst werden: Menüs, Tooltips, Taskleiste, Desktop, Startmenü und andere Systemoberflächen
TEILUNG_NIE_KLASSEN = frozenset((
	"#32768", "#32769", "tooltips_class32", "Shell_TrayWnd", "Shell_SecondaryTrayWnd", "Progman", "WorkerW", "NotifyIconOverflowWindow",
	"TopLevelWindowForOverflowXamlIsland", "XamlExplorerHostIslandWindow", "Windows.UI.Core.CoreWindow", "ForegroundStaging",
	"MultitaskingViewFrame", "TaskSwitcherWnd", "Windows.UI.Input.InputSite.WindowClass", "SysShadow",
))


def teilungBegrenze(wert) -> int:
	"""Gespeicherte Teilung 0 bis 4; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(TEILUNG_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def naechsteTeilung(wert) -> int:
	"""aus -> Lupe oben -> rechts -> unten -> links -> aus (im Uhrzeigersinn)."""
	i = TEILUNG_REIHENFOLGE.index(teilungBegrenze(wert))
	return TEILUNG_REIHENFOLGE[(i + 1) % len(TEILUNG_REIHENFOLGE)]


def teilungName(wert) -> str:
	return TEILUNG_NAMEN[teilungBegrenze(wert)]


def teilungAnsage(wert) -> str:
	"""Ansage: "Teilung: Lupe rechts" oder "Teilung aus"."""
	art = teilungBegrenze(wert)
	return _("Teilung aus") if art == 0 else _("Teilung: {name}").format(name=_(TEILUNG_NAMEN[art]))


def teilungNamenGeordnet() -> list[str]:
	"""Die Namen für die Auswahlliste, in der Reihenfolge von T."""
	return [TEILUNG_NAMEN[a] for a in TEILUNG_REIHENFOLGE]


def teilungIndex(wert) -> int:
	return TEILUNG_REIHENFOLGE.index(teilungBegrenze(wert))


def teilungAusIndex(index) -> int:
	"""Gespeicherter Wert zum Platz in der Auswahlliste; Unbrauchbares ergibt 0 (aus)."""
	try:
		return TEILUNG_REIHENFOLGE[int(begrenze(int(index), 0, len(TEILUNG_REIHENFOLGE) - 1))]
	except (TypeError, ValueError):
		return 0


def teilungAnteilProzent(wert) -> int:
	"""Anteil der Lupe in ganzen Prozent, 20 bis 80; Unbrauchbares ergibt 50."""
	try:
		return int(begrenze(int(round(float(wert))), TEILUNG_ANTEIL_MIN, TEILUNG_ANTEIL_MAX))
	except (TypeError, ValueError, OverflowError):
		return TEILUNG_ANTEIL_STANDARD


def teilungAnteil(prozent) -> float:
	return teilungAnteilProzent(prozent) / 100.0


def teilungAnteilAusPromille(promille) -> int:
	"""Anteil der Maschine (200 bis 800 Promille) in ganze Prozent."""
	try:
		return teilungAnteilProzent(float(promille) / 10.0)
	except (TypeError, ValueError):
		return TEILUNG_ANTEIL_STANDARD


def teilungAnteilText(prozent) -> str:
	return _("Lupe {prozent} Prozent").format(prozent=teilungAnteilProzent(prozent))


def teilungLinienDelta(art, richtung: str, schritt: int = TEILUNG_SCHRITT) -> int | None:
	"""Wie sich der Anteil der Lupe ändert, wenn die Trennlinie mit einer Pfeiltaste in diese Richtung ("Hoch", "Runter", "Links", "Rechts")
	geschoben wird: +schritt = Lupe größer, -schritt = kleiner. None: Die Linie lässt sich in diese Richtung nicht schieben (quer dazu) oder die Teilung ist aus.
	Lupe rechts: die Linie ist der linke Rand der Lupe, Pfeil links macht sie größer; Lupe oben: die Linie ist ihr unterer Rand, Pfeil runter macht sie größer."""
	art = teilungBegrenze(art)
	vorzeichen = {(1, "Rechts"): 1, (1, "Links"): -1, (2, "Links"): 1, (2, "Rechts"): -1,
		(3, "Runter"): 1, (3, "Hoch"): -1, (4, "Hoch"): 1, (4, "Runter"): -1}.get((art, richtung))
	return None if vorzeichen is None else vorzeichen * int(schritt)


def teilungAnteilSchritt(prozent, delta: int) -> int:
	"""Neuer Anteil nach einem Schritt, begrenzt auf 20 bis 80."""
	return teilungAnteilProzent(teilungAnteilProzent(prozent) + int(delta))


def _rechteck(wert):
	"""(links, oben, rechts, unten) als ganze Zahlen; Unbrauchbares oder leere Rechtecke ergeben None."""
	try:
		l, o, r, u = (int(w) for w in wert)
	except (TypeError, ValueError):
		return None
	return (l, o, r, u) if r > l and u > o else None


def restRechteck(bildschirm, streifen, arbeitsflaeche=None):
	"""Das freie Rechteck neben dem Streifen der Lupe (der "Rest"), in Desktop-Pixeln, oder None.
	bildschirm: ganzer Bildschirm; streifen: Rechteck der Lupe, wie der Explorer es zugeteilt hat; arbeitsflaeche: Arbeitsbereich des Bildschirms
	(ohne Taskleiste; None = ganzer Bildschirm). Die Seite ergibt sich aus der Lage des Streifens: ist er (im Verhältnis zum Bildschirm) höher
	als breit, steht er links oder rechts, sonst oben oder unten."""
	bs, st = _rechteck(bildschirm), _rechteck(streifen)
	aw = _rechteck(arbeitsflaeche) or bs
	if bs is None or st is None or aw is None:
		return None
	senkrecht = (st[3] - st[1]) / (bs[3] - bs[1]) >= (st[2] - st[0]) / (bs[2] - bs[0])
	l, o, r, u = aw
	if senkrecht:
		if (st[0] + st[2]) < (bs[0] + bs[2]):
			l = max(l, st[2])  # Streifen links: der Rest beginnt rechts von ihm
		else:
			r = min(r, st[0])
	else:
		if (st[1] + st[3]) < (bs[1] + bs[3]):
			o = max(o, st[3])
		else:
			u = min(u, st[1])
	if r - l < TEILUNG_REST_MIN or u - o < TEILUNG_REST_MIN:
		return None
	return (l, o, r, u)


def rahmenAusgleich(fenster, sichtbar) -> tuple[int, int, int, int]:
	"""Wie viel größer das Fenster (GetWindowRect) auf jeder Seite ist als sein sichtbarer Rahmen (DWMWA_EXTENDED_FRAME_BOUNDS): der unsichtbare
	Schattenrand von Windows 10/11. Ergebnis (links, oben, rechts, unten), je 0 bis 64; Unbrauchbares ergibt (0, 0, 0, 0)."""
	f, s = _rechteck(fenster), _rechteck(sichtbar)
	if f is None or s is None:
		return (0, 0, 0, 0)
	rand = lambda w: int(begrenze(w, 0, 64))  # noqa: E731
	return (rand(s[0] - f[0]), rand(s[1] - f[1]), rand(f[2] - s[2]), rand(f[3] - s[3]))


def gleichesRechteck(a, b, toleranz: int = TEILUNG_TOLERANZ) -> bool:
	"""Sind die beiden Rechtecke bis auf die Toleranz (Pixel je Kante) gleich?"""
	ra, rb = _rechteck(a), _rechteck(b)
	return ra is not None and rb is not None and all(abs(x - y) <= toleranz for x, y in zip(ra, rb))


def liegtImRest(rechteck, rest, toleranz: int = 0) -> bool:
	"""Liegt das (sichtbare) Rechteck ganz im Rest?"""
	r, z = _rechteck(rechteck), _rechteck(rest)
	if r is None or z is None:
		return False
	return r[0] >= z[0] - toleranz and r[1] >= z[1] - toleranz and r[2] <= z[2] + toleranz and r[3] <= z[3] + toleranz


def ueberlappt(a, b) -> bool:
	"""Haben die beiden Rechtecke eine gemeinsame Fläche?"""
	ra, rb = _rechteck(a), _rechteck(b)
	return ra is not None and rb is not None and ra[0] < rb[2] and rb[0] < ra[2] and ra[1] < rb[3] and rb[1] < ra[3]


def fensterZiel(rechteck, rest, ausgleich=(0, 0, 0, 0), toleranz: int = TEILUNG_TOLERANZ):
	"""Wohin das Fenster mit SetWindowPos soll, damit sein SICHTBARER Rahmen den ganzen Rest füllt: (x, y, breite, hoehe) für das Fensterrechteck
	einschließlich des unsichtbaren Schattenrands (ausgleich, siehe rahmenAusgleich). rechteck = sichtbarer Rahmen jetzt; füllt er den Rest schon
	(bis auf die Toleranz), ist nichts zu tun: None."""
	z = _rechteck(rest)
	if z is None or gleichesRechteck(rechteck, z, toleranz):
		return None
	al, ao, ar, au = (int(w) for w in ausgleich)
	return (z[0] - al, z[1] - ao, (z[2] - z[0]) + al + ar, (z[3] - z[1]) + ao + au)


def _achse(anfang: int, ende: int, restAnfang: int, restEnde: int, ausrichtung: str, mitte: bool) -> tuple[int, bool]:
	"""Verschiebung auf einer Achse (Pixel) und ob die Größe zum Rest passt. Zu groß: an die Kante des Rests (ausrichtung "anfang" = obere/linke
	Kante, "ende" = untere/rechte); der Überhang liegt dann unter dem Streifen der Lupe. Zu klein: in der Mitte (mitte) oder nur gerade so weit
	verschieben, dass es im Rest liegt."""
	groesse, restGroesse = ende - anfang, restEnde - restAnfang
	if abs(groesse - restGroesse) <= TEILUNG_TOLERANZ:
		return restAnfang - anfang, True
	if groesse > restGroesse:
		return (restEnde - ende if ausrichtung == "ende" else restAnfang - anfang), False
	if mitte:
		return restAnfang + (restGroesse - groesse) // 2 - anfang, False
	if anfang < restAnfang:
		return restAnfang - anfang, True
	if ende > restEnde:
		return restEnde - ende, True
	return 0, True


def _ausrichtung(art) -> tuple[str, str]:
	"""Von welcher Seite des Rests ein zu großes Fenster ausgerichtet wird (waagrecht, senkrecht): weg vom Streifen, der Überhang liegt unter ihm."""
	art = teilungBegrenze(art)
	return ("ende" if art == 1 else "anfang", "ende" if art == 3 else "anfang")


def fensterNachLage(sichtbar, rest, art, mitte: bool = True) -> tuple[int, int, bool]:
	"""Nach SetWindowPos: sichtbarer Rahmen jetzt -> (dx, dy, passt). Lässt sich ein Fenster nicht auf die Größe des Rests bringen (feste Größe,
	Mindestgröße), wird es verschoben: zu groß an die Kante des Rests (Überhang unter dem Streifen), zu klein in die Mitte. passt False = das
	Fenster füllt den Rest nicht, es lässt sich nicht anpassen (wird nur einmal angesagt)."""
	s, z = _rechteck(sichtbar), _rechteck(rest)
	if s is None or z is None:
		return 0, 0, True
	ah, av = _ausrichtung(art)
	dx, passtX = _achse(s[0], s[2], z[0], z[2], ah, mitte)
	dy, passtY = _achse(s[1], s[3], z[1], z[3], av, mitte)
	return dx, dy, passtX and passtY


def inRestSchieben(sichtbar, rest, art) -> tuple[int, int]:
	"""Dialoge (Fenster mit Besitzer) behalten ihre Größe: ragen sie in den Streifen der Lupe, werden sie nur gerade so weit in den Rest geschoben.
	Ist ein Dialog größer als der Rest, liegt er an der Kante des Rests (Überhang unter dem Streifen). Ergebnis (dx, dy)."""
	s, z = _rechteck(sichtbar), _rechteck(rest)
	if s is None or z is None:
		return 0, 0
	ah, av = _ausrichtung(art)
	return _achse(s[0], s[2], z[0], z[2], ah, False)[0], _achse(s[1], s[3], z[1], z[3], av, False)[0]


def istVollbild(fenster, monitor, hatTitel: bool) -> bool:
	"""Vollbild (F11, Spiele, Video): das Fenster deckt den ganzen Bildschirm und hat keine Titelleiste."""
	f, m = _rechteck(fenster), _rechteck(monitor)
	if f is None or m is None or hatTitel:
		return False
	return f[0] <= m[0] and f[1] <= m[1] and f[2] >= m[2] and f[3] >= m[3]


TEILUNG_AUTO_SEITE = 2  # Befund F: automatische Teilung - Lupe rechts, Windows links (wie ein zweiter Bildschirm rechts)
TEILUNG_AUTO_AUS_NACH_S = 0.5  # so lange muss die ausgenommene App weg sein, bevor die automatische Teilung endet (kein Flackern beim Fensterwechsel)


def anteilJeApp(liste, app: str):
	"""Befund F, Plan Schritt 4: gemerkte Breite der Lupe (Prozent) für eine App aus der Liste ["app.exe=55", ...]; None, wenn keine gemerkt ist."""
	app = str(app or "").strip().lower()
	for eintrag in liste or ():
		name, _gl, wert = str(eintrag).partition("=")
		if name.strip().lower() == app and wert.strip():
			try:
				return teilungAnteilProzent(float(wert))
			except (TypeError, ValueError):
				return None
	return None


def anteilJeAppSetzen(liste, app: str, prozent) -> list[str]:
	"""Neue Liste mit der Breite für die App (vorhandener Eintrag ersetzt, höchstens 32 Apps, die neueste zuletzt)."""
	app = str(app or "").strip().lower()
	neu = [str(e) for e in (liste or ()) if str(e).partition("=")[0].strip().lower() != app and "=" in str(e)]
	if app:
		neu.append(f"{app}={teilungAnteilProzent(prozent)}")
	return neu[-32:]


def autoTeilungSoll(konfigTeilung, ausgenommenSichtbar: bool, lupeLaeuft: bool, automatisch: bool) -> bool:
	"""Befund F (09.11., Plan freigegeben): ist eine App auf "nicht vergrößert" gestellt und ein Fenster von ihr sichtbar, kommt immer die Teilung -
	wie ein zweiter Bildschirm: Windows auf einer Hälfte, die Lupe auf der anderen, nichts liegt unsichtbar hinter der unvergrößerten App.
	Nur, wenn der Nutzer die Teilung nicht selbst eingeschaltet hat (dann gilt seine) und die Lupe läuft."""
	return bool(automatisch) and bool(lupeLaeuft) and bool(ausgenommenSichtbar) and teilungBegrenze(konfigTeilung) == 0


# --- Apps-Seite (16.11.2026, Rückmeldung: "die nicht vergrößerten Apps auf eine Seite, das restliche Windows wie ein 2. Desktop auf der anderen") ---
# Ist eine App auf "nicht vergrößert" gestellt und offen, teilt NVZoom den Bildschirm so: auf der Apps-Seite liegen die nicht vergrößerten Apps, unvergrößert
# und direkt bedienbar (beim Explorer als AppBar reserviert, maximierte Fenster wachsen nicht hinein); die andere Seite ist der Lupen-Bereich: dort liegt das
# ganze übrige Windows, und die Lupe zeigt es vergrößert wie auf einem eigenen Bildschirm (lm_setzeLupenBereich). Braucht eine Maschine mit dem Lupen-Bereich;
# ältere fallen auf die Teilung von Befund F zurück.

APP_SEITE_GEGEN = {1: 2, 2: 1, 3: 4, 4: 3}  # Seite der Lupe -> Seite der Apps


def appSeiteVon(seiteLupe) -> int:
	"""Seite der Apps (1 links, 2 rechts, 3 oben, 4 unten) zur Seite der Lupe; Unbrauchbares: Lupe rechts, Apps links."""
	return APP_SEITE_GEGEN.get(teilungBegrenze(seiteLupe) or TEILUNG_AUTO_SEITE, 1)


def appSeiteWunsch(bildschirm, seiteLupe, anteilLupeProzent):
	"""Gewünschtes Rechteck der Apps-Seite (vor dem Explorer) auf dem Bildschirm: der Anteil der Lupe (20 bis 80 %) gehört der Lupe, der Rest den Apps.
	None bei unbrauchbarem Bildschirm."""
	bs = _rechteck(bildschirm)
	if bs is None:
		return None
	seite = appSeiteVon(seiteLupe)
	l, o, r, u = bs
	apps = 100 - teilungAnteilProzent(anteilLupeProzent)
	b, h = int(round((r - l) * apps / 100)), int(round((u - o) * apps / 100))
	return {1: (l, o, l + b, u), 2: (r - b, o, r, u), 3: (l, o, r, o + h), 4: (l, u - h, r, u)}[seite]


def lupenBereichNeben(bildschirm, apps):
	"""Der Lupen-Bereich: der ganze Bildschirm ohne den Streifen der Apps-Seite (die Kante, an der die Apps liegen, ergibt sich aus ihrer Lage).
	None, wenn nichts Brauchbares übrig bleibt."""
	bs, a = _rechteck(bildschirm), _rechteck(apps)
	if bs is None or a is None:
		return None
	return restRechteck(bs, a, None)


def appSeiteArbeit(rechteck, arbeitsflaeche):
	"""Wo Fenster auf einer Seite liegen dürfen: die Seite geschnitten mit dem Arbeitsbereich von vorher (ohne Taskleiste). None, wenn leer."""
	a, w = _rechteck(rechteck), _rechteck(arbeitsflaeche)
	if a is None:
		return None
	if w is None:
		return a
	l, o, r, u = max(a[0], w[0]), max(a[1], w[1]), min(a[2], w[2]), min(a[3], w[3])
	return (l, o, r, u) if r - l >= TEILUNG_REST_MIN and u - o >= TEILUNG_REST_MIN else None


def appSeiteZiel(ausgenommen: bool, sichtbar, apps, lupe) -> str:
	"""Was das Takt-Einordnen mit einem Fenster tut: "apps" (eine nicht vergrößerte App, die noch nicht ganz auf der Apps-Seite liegt), "lupe" (ein anderes
	Fenster, das in die Apps-Seite ragt) oder "" (liegt schon richtig)."""
	if ausgenommen:
		return "" if liegtImRest(sichtbar, apps, TEILUNG_TOLERANZ) else "apps"
	return "lupe" if ueberlappt(sichtbar, apps) and not liegtImRest(sichtbar, lupe, TEILUNG_TOLERANZ) else ""


def teilungFensterArt(klasse: str, sichtbar: bool, minimiert: bool, maximiert: bool, hatBesitzer: bool, werkzeugFenster: bool,
		verborgen: bool, eigenerProzess: bool, vollbild: bool, ausgenommen: bool, haengt: bool = False) -> str:
	"""Was die Teilung mit dem Fenster im Vordergrund tut:
	"normal" (in den Rest setzen und füllen), "dialog" (hat einen Besitzer: Größe bleibt, nur in den Rest schieben),
	"vollbild" (nicht anfassen, die Teilung pausiert), "nie" (nicht anfassen: unsichtbar, minimiert, maximiert (der Explorer rückt es wegen der
	AppBar selbst), Menüs, Tooltips, Taskleiste, Werkzeugfenster, eigener Prozess (NVDA/NVZoom), ausgenommene Apps, hängende Programme)."""
	if vollbild:
		return "vollbild"
	if (not sichtbar or minimiert or maximiert or werkzeugFenster or verborgen or eigenerProzess or ausgenommen or haengt
			or klasse in TEILUNG_NIE_KLASSEN):
		return "nie"
	return "dialog" if hatBesitzer else "normal"


# --- Etappe B: Zoom mit dem Mausrad, Übersicht, Einfrieren ---

# Auswahl "Zoom mit Mausrad" auf der Einstellungsseite; die Maske ist die der Maschine (1 Strg, 2 Alt, 4 Umschalt, 8 Win).
RAD_ZOOM_NAMEN = (N_("aus"), N_("Strg + Mausrad"), N_("Strg + Alt + Mausrad"), N_("Strg + Umschalt + Mausrad"))
RAD_ZOOM_MASKEN = (0, 1, 3, 5)
RAD_ZOOM_RUHE_S = 0.25  # so lange muss der Zoom ruhig stehen, bevor die Änderung angesagt wird (schnelles Drehen: nur der Endwert)


def radZoomIndex(wert) -> int:
	"""Gespeicherte Auswahl 0 bis 3; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(RAD_ZOOM_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def radZoomMaske(wert) -> int:
	return RAD_ZOOM_MASKEN[radZoomIndex(wert)]


def radZoomName(wert) -> str:
	return RAD_ZOOM_NAMEN[radZoomIndex(wert)]


def zoomGeaendert(gemerkt, aktuell) -> bool:
	"""Hat die Lupe einen anderen Zoom als den gespeicherten (zum Beispiel durch das Mausrad)? Unterschiede unter 0,001 zählen nicht."""
	try:
		return abs(float(gemerkt) - float(aktuell)) > 0.001
	except (TypeError, ValueError):
		return False


def radZoomPruefen(gemerkt, aktuell, gesehen, ruheSekunden) -> tuple[str, float | None]:
	"""Entscheidet im Takt des Add-ons, was mit einer Zoom-Änderung der Maschine geschieht.
	gemerkt: gespeicherter Zoom (Konfiguration); aktuell: Zoom der Maschine; gesehen: Zoom beim letzten Aufruf (None = noch nichts);
	ruheSekunden: so lange steht aktuell schon unverändert. Ergebnis (Aktion, neuer Wert für gesehen):
	"nichts" (alles gleich), "warten" (Rad dreht noch oder gerade erst geändert), "ansagen" (Zoom steht ruhig: speichern und ansagen)."""
	if not zoomGeaendert(gemerkt, aktuell):
		return "nichts", None
	if gesehen is None or zoomGeaendert(gesehen, aktuell) or ruheSekunden < RAD_ZOOM_RUHE_S:
		return "warten", float(aktuell)
	return "ansagen", None


def uebersichtText(an: bool) -> str:
	return _("Übersicht an") if an else _("Übersicht aus")


def einfrierenText(an: bool) -> str:
	return _("Ansicht eingefroren") if an else _("Ansicht nicht mehr eingefroren")


# --- Lupen-Schicht (wie ZoomTexts Befehlsmodus) und direkte Tasten ---

# Alle NVDA-Standardgesten mit NVDA-Taste (NVDA 2026.2, aus dem Quellcode source/ gelesen, Layout-Vorsilbe weggelassen;
# Reihenfolge der Tasten: nvda, control, alt, shift, windows, dann die Haupttaste). NVZoom darf keine davon überschreiben.
NVDA_STANDARD_GESTEN = frozenset((
	"nvda+.", "nvda+1", "nvda+2", "nvda+3", "nvda+4", "nvda+5", "nvda+6", "nvda+7", "nvda+[", "nvda+]", "nvda+a",
	"nvda+alt+c", "nvda+alt+downarrow", "nvda+alt+end", "nvda+alt+home", "nvda+alt+j", "nvda+alt+k", "nvda+alt+l",
	"nvda+alt+leftarrow", "nvda+alt+m", "nvda+alt+r", "nvda+alt+rightarrow", "nvda+alt+s",
	"nvda+alt+shift+downarrow", "nvda+alt+shift+leftarrow", "nvda+alt+shift+rightarrow", "nvda+alt+shift+uparrow",
	"nvda+alt+t", "nvda+alt+tab", "nvda+alt+uparrow", "nvda+b", "nvda+backspace", "nvda+c", "nvda+control+.",
	"nvda+control+[", "nvda+control+]", "nvda+control+a", "nvda+control+alt+downarrow",
	"nvda+control+alt+leftarrow", "nvda+control+alt+rightarrow", "nvda+control+alt+t", "nvda+control+alt+uparrow",
	"nvda+control+b", "nvda+control+c", "nvda+control+d", "nvda+control+downarrow", "nvda+control+end",
	"nvda+control+escape", "nvda+control+f", "nvda+control+f1", "nvda+control+f2", "nvda+control+f3",
	"nvda+control+g", "nvda+control+home", "nvda+control+k", "nvda+control+leftarrow", "nvda+control+m",
	"nvda+control+o", "nvda+control+p", "nvda+control+pagedown", "nvda+control+pageup", "nvda+control+r",
	"nvda+control+rightarrow", "nvda+control+s", "nvda+control+shift+.", "nvda+control+shift+downarrow",
	"nvda+control+shift+f1", "nvda+control+shift+leftarrow", "nvda+control+shift+pagedown",
	"nvda+control+shift+pageup", "nvda+control+shift+rightarrow", "nvda+control+shift+uparrow",
	"nvda+control+space", "nvda+control+t", "nvda+control+u", "nvda+control+uparrow", "nvda+control+v",
	"nvda+control+w", "nvda+control+x", "nvda+control+z", "nvda+d", "nvda+delete", "nvda+downarrow", "nvda+end",
	"nvda+enter", "nvda+f", "nvda+f1", "nvda+f10", "nvda+f12", "nvda+f2", "nvda+f3", "nvda+f5", "nvda+f7",
	"nvda+f9", "nvda+home", "nvda+k", "nvda+l", "nvda+leftarrow", "nvda+m", "nvda+n", "nvda+numpad1",
	"nvda+numpad2", "nvda+numpad3", "nvda+numpad4", "nvda+numpad5", "nvda+numpad6", "nvda+numpad7",
	"nvda+numpad8", "nvda+numpad9", "nvda+numpaddelete", "nvda+numpaddivide", "nvda+numpadenter",
	"nvda+numpadminus", "nvda+numpadmultiply", "nvda+o", "nvda+p", "nvda+pagedown", "nvda+pageup", "nvda+q",
	"nvda+r", "nvda+rightarrow", "nvda+s", "nvda+shift+-", "nvda+shift+.", "nvda+shift+=", "nvda+shift+[",
	"nvda+shift+]", "nvda+shift+a", "nvda+shift+b", "nvda+shift+backspace", "nvda+shift+c", "nvda+shift+d",
	"nvda+shift+delete", "nvda+shift+downarrow", "nvda+shift+end", "nvda+shift+f", "nvda+shift+f10",
	"nvda+shift+f3", "nvda+shift+f9", "nvda+shift+i", "nvda+shift+l", "nvda+shift+leftarrow", "nvda+shift+m",
	"nvda+shift+n", "nvda+shift+numpaddelete", "nvda+shift+numpadminus", "nvda+shift+o", "nvda+shift+pagedown",
	"nvda+shift+pageup", "nvda+shift+r", "nvda+shift+rightarrow", "nvda+shift+s", "nvda+shift+space",
	"nvda+shift+uparrow", "nvda+shift+w", "nvda+shift+z", "nvda+space", "nvda+t", "nvda+tab", "nvda+u",
	"nvda+uparrow", "nvda+v", "nvda+x",
))

_TASTEN_REIHENFOLGE = ("nvda", "control", "alt", "shift", "windows")
_UMSCHALTTASTEN = frozenset(_TASTEN_REIHENFOLGE) | {"leftcontrol", "rightcontrol", "leftalt", "rightalt", "leftshift", "rightshift", "leftwindows", "rightwindows"}


def normalisiereGeste(kennung) -> str:
	"""Gleiche Schreibweise wie NVDA sie intern vergleicht, aber ohne Layout: "kb(desktop):Shift+NVDA+C" -> "kb:nvda+shift+c".
	Unbrauchbares ergibt ""."""
	if not isinstance(kennung, str) or ":" not in kennung:
		return ""
	quelle, _sep, taste = kennung.partition(":")
	quelle = quelle.split("(", 1)[0].strip().lower()
	taste = taste.strip().lower()
	if not quelle or not taste:
		return ""
	teile = taste[:-2].split("+") + ["+"] if taste.endswith("++") else taste.split("+")
	if not all(teile):
		return ""
	# NVDA liefert normalizedIdentifiers alphabetisch sortiert ("kb:p+shift", "kb:c+nvda+shift") - die Haupttaste steht
	# also NICHT immer am Ende. Haupttaste = der Teil, der keine Umschalttaste ist (am PC gefunden: Umschalt+P/C in der Schicht).
	nichtMods = [t for t in teile if t not in _UMSCHALTTASTEN]
	haupt = nichtMods[-1] if nichtMods else teile[-1]
	rest = list(teile)
	rest.remove(haupt)
	mods = sorted(rest, key=lambda m: _TASTEN_REIHENFOLGE.index(m) if m in _TASTEN_REIHENFOLGE else 99)
	return quelle + ":" + "+".join(mods + [haupt])


def istNvdaStandardGeste(kennung) -> bool:
	"""True, wenn die Geste (z. B. "kb:NVDA+control+shift+f1") eine NVDA-Standardgeste ist."""
	n = normalisiereGeste(kennung)
	return n.startswith("kb:") and n[3:] in NVDA_STANDARD_GESTEN


# --- Lokator (wie ZoomTexts "Ansicht Lokator"): markiert in der unvergrößerten Hälfte, welcher Bereich vergrößert ist ---
# Die Maschine zeichnet und bewegt ihn selbst; das Add-on stellt nur ein. Sichtbar nur bei angedockter Ansicht oder Bildschirmteilung.
LOKATOR_NAMEN = (N_("aus"), N_("Rahmen"), N_("Block"), N_("Kreuz"))
LOKATOR_FARBE_STANDARD = "Gelb"
LOKATOR_DECKKRAFT = 35  # Prozent, nur Block
LOKATOR_BLINK_MS = 500  # Dauer je Phase (an/aus), wenn Blinken an ist


def lokatorBegrenze(wert) -> int:
	"""Gespeicherter Lokator 0 bis 3; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(LOKATOR_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def naechsterLokator(wert) -> int:
	"""aus > Rahmen > Block > Kreuz > aus."""
	return (lokatorBegrenze(wert) + 1) % len(LOKATOR_NAMEN)


def lokatorName(wert) -> str:
	return LOKATOR_NAMEN[lokatorBegrenze(wert)]


def lokatorAnsage(wert, angedockt: bool = True) -> str:
	"""Ansage: "Lokator: Rahmen"; ist die Ansicht nicht angedockt (und keine Teilung), mit Hinweis."""
	if not angedockt:
		return _("Lokator: {name} (sichtbar bei angedockter Ansicht oder Teilung)").format(name=_(lokatorName(wert)))
	return _("Lokator: {name}").format(name=_(lokatorName(wert)))


def lokatorWerte(art, farbeName, blinken) -> tuple[int, int, int, int, int]:
	"""Argumente für lm_setzeLokator: (art, farbe 0xRRGGBB, dicke 0 = automatisch, deckkraft, blinkMs)."""
	return (lokatorBegrenze(art), fokusFarbeWert(str(farbeName)) & 0xFFFFFF, 0, LOKATOR_DECKKRAFT, LOKATOR_BLINK_MS if blinken else 0)


def lokatorStatusText(art, angedockt: bool) -> str:
	"""Teil der Statusansage: nur wenn die Ansicht angedockt ist (sonst leer)."""
	return _("Lokator {name}").format(name=_(lokatorName(art))) if angedockt else ""


# --- Dauerhafter Zeiger-Lokator (wie ZoomTexts Zeiger-Lokator): Kreis, Kreuz oder Fadenkreuz um den Mauszeiger im vergrößerten Bild ---
# Die Maschine zeichnet ihn (mit dunklem und hellem Saum); das Add-on stellt nur Art, Farbe, Größe und Bedingung ein.
ZEIGERLOKATOR_NAMEN = (N_("aus"), N_("Kreis"), N_("Kreuz"), N_("Fadenkreuz"))
ZEIGERLOKATOR_GROESSEN = (N_("klein"), N_("mittel"), N_("groß"))
ZEIGERLOKATOR_BEDINGUNGEN = (N_("immer"), N_("nur bei Mausbewegung"))
ZEIGERLOKATOR_FARBE_STANDARD = "Gelb"
ZEIGERLOKATOR_DECKKRAFT = 100  # Prozent


def zeigerLokatorBegrenze(wert) -> int:
	"""Gespeicherte Art 0 bis 3; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(ZEIGERLOKATOR_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def naechsterZeigerLokator(wert) -> int:
	"""aus > Kreis > Kreuz > Fadenkreuz > aus."""
	return (zeigerLokatorBegrenze(wert) + 1) % len(ZEIGERLOKATOR_NAMEN)


def zeigerLokatorGroesseBegrenze(wert) -> int:
	"""Größe 1 klein bis 3 groß; Unbrauchbares ergibt 2 (mittel)."""
	try:
		return int(begrenze(int(wert), 1, len(ZEIGERLOKATOR_GROESSEN)))
	except (TypeError, ValueError):
		return 2


def zeigerLokatorBedingungBegrenze(wert) -> int:
	"""0 immer, 1 nur bei Mausbewegung; Unbrauchbares ergibt 0."""
	try:
		return int(begrenze(int(wert), 0, len(ZEIGERLOKATOR_BEDINGUNGEN) - 1))
	except (TypeError, ValueError):
		return 0


def zeigerLokatorAnsage(art, groesse=2, bedingung=0) -> str:
	"""Ansage: "Zeiger-Lokator: aus" oder "Zeiger-Lokator: Kreis, mittel, immer"."""
	a = zeigerLokatorBegrenze(art)
	if a == 0:
		return _("Zeiger-Lokator: aus")
	return _("Zeiger-Lokator: {art}, {groesse}, {bedingung}").format(
		art=_(ZEIGERLOKATOR_NAMEN[a]), groesse=_(ZEIGERLOKATOR_GROESSEN[zeigerLokatorGroesseBegrenze(groesse) - 1]),
		bedingung=_(ZEIGERLOKATOR_BEDINGUNGEN[zeigerLokatorBedingungBegrenze(bedingung)]),
	)


def zeigerLokatorWerte(art, farbeName, groesse, bedingung) -> tuple[int, int, int, int, int]:
	"""Argumente für lm_setzeZeigerLokator: (art, farbe 0xRRGGBB, groesse 1..3, deckkraft, bedingung 0/1)."""
	return (zeigerLokatorBegrenze(art), fokusFarbeWert(str(farbeName)) & 0xFFFFFF, zeigerLokatorGroesseBegrenze(groesse),
		ZEIGERLOKATOR_DECKKRAFT, zeigerLokatorBedingungBegrenze(bedingung))


# Tasten, mit denen man die Lupe ohne Schicht bedient - nur noch fünf (Lupe an/aus, Zoom, Bedienfenster, Schicht); alles andere geht in der Schicht
# oder per "Eingaben zuweisen" (Skripte ohne Standardtaste, 27.10.: dieselben Buchstaben bedeuteten in der Schicht etwas anderes). Schlüssel = Name der Aktion (NVDA-Skript "script_<Name>").
# NVDA+Z (Rückmeldung, 26.10.2026): kurz wie ZoomTexts Feststelltaste+Leertaste; NVDA+Leertaste selbst ist Lese-/Fokusmodus.
SCHICHT_EINSTIEG_STANDARD = "kb:NVDA+z"
# 28.11.2026 (Rückmeldung: "vergrößern, verkleinern, Splitscreen, Farben invertieren muss direkt gehen"): dazu die Tasten der eingebauten NVDA-Lupe (NVDA 2026.3).
# NVZoom schaltet die eingebaute Lupe beim Start aus, ihre Tasten wären sonst ohne Wirkung; wer NVDA kennt, findet dieselben Tasten. Plus/Minus erkennt
# zusätzlich zoomPerTastencode am Tastencode (deutsche Tastatur: "+" und "-" neben Ü und Punkt).
DIREKT: dict[str, tuple[str, ...]] = {
	"lupeUmschalten": ("kb:NVDA+shift+w", "kb:NVDA+control+shift+z"),
	"zoomHoeher": ("kb:NVDA+shift+=", "kb:NVDA+control+shift+u", "kb:NVDA+control+shift+numpadPlus"),
	"zoomNiedriger": ("kb:NVDA+shift+-", "kb:NVDA+control+shift+j", "kb:NVDA+control+shift+numpadMinus"),
	"smartUmschalten": ("kb:NVDA+shift+i",),  # Farben invertieren (smart: Fotos bleiben)
	"teilenUmschalten": ("kb:NVDA+shift+t",),  # Bildschirm teilen (frei in NVDA)
	"uebersichtUmschalten": ("kb:NVDA+shift+l",),
	"verschiebenHoch": ("kb:NVDA+alt+upArrow",),
	"verschiebenRunter": ("kb:NVDA+alt+downArrow",),
	"verschiebenLinks": ("kb:NVDA+alt+leftArrow",),
	"verschiebenRechts": ("kb:NVDA+alt+rightArrow",),
	"springenHoch": ("kb:NVDA+shift+alt+upArrow",),
	"springenRunter": ("kb:NVDA+shift+alt+downArrow",),
	"springenLinks": ("kb:NVDA+shift+alt+leftArrow",),
	"springenRechts": ("kb:NVDA+shift+alt+rightArrow",),
	"bedienfenster": ("kb:NVDA+control+w", "kb:NVDA+control+shift+o"),  # NVDA+Strg+W = Einstellungen der NVDA-Lupe; O wie Oberfläche
	"schichtStarten": (SCHICHT_EINSTIEG_STANDARD,),
}

# Die Tasten der eingebauten NVDA-Lupe (NVDA 2026.3, aus globalCommands gelesen): die einzigen NVDA-Standardgesten, die NVZoom übernehmen darf.
UEBERNOMMEN_VON_NVDA_LUPE = frozenset((
	"nvda+shift+w", "nvda+shift+=", "nvda+shift+-", "nvda+shift+i", "nvda+shift+l", "nvda+control+w",
	"nvda+alt+uparrow", "nvda+alt+downarrow", "nvda+alt+leftarrow", "nvda+alt+rightarrow",
	"nvda+alt+shift+uparrow", "nvda+alt+shift+downarrow", "nvda+alt+shift+leftarrow", "nvda+alt+shift+rightarrow",
))

# Plus/Minus am Tastencode (unabhängig vom Tastaturlayout): VK_OEM_PLUS/VK_ADD und VK_OEM_MINUS/VK_SUBTRACT mit NVDA+Umschalt.
_VK_PLUS = frozenset((0xBB, 0x6B))
_VK_MINUS = frozenset((0xBD, 0x6D))


def zoomPerTastencode(vk, modifikatoren) -> str | None:
	"""Name der Aktion ("zoomHoeher"/"zoomNiedriger") für NVDA+Umschalt+Plus/Minus, sonst None. modifikatoren: Namen wie NVDA sie meldet (["NVDA", "shift"])."""
	try:
		mods = frozenset(str(m).lower().replace("left", "").replace("right", "") for m in (modifikatoren or ()))
		vk = int(vk)
	except (TypeError, ValueError):
		return None
	if mods != {"nvda", "shift"}:
		return None
	if vk in _VK_PLUS:
		return "zoomHoeher"
	if vk in _VK_MINUS:
		return "zoomNiedriger"
	return None


class Schichttaste(NamedTuple):
	kennung: str  # NVDA-Geste in der Schicht, z. B. "kb:shift+c"
	aktion: str  # Name der Aktion; "ende" beendet nur die Schicht
	anzeige: str  # so wird die Taste angesagt und in der Doku genannt
	text: str  # Beschreibung (Hilfe, Doku)
	offen: bool  # True: Schicht bleibt danach kurz offen (Zoom-Pfeile)
	inHilfe: bool = True  # False: Zweittaste, wird in der Hilfe nicht gesondert genannt


SCHICHT_OFFEN_MS = 2000  # nach einer Zoom-Taste bleibt die Schicht so lange offen
SCHICHT_LEERLAUF_MS = 10000  # ohne Taste endet die Schicht nach so langer Zeit von selbst

SCHICHT_TASTEN: tuple[Schichttaste, ...] = (
	Schichttaste("kb:uparrow", "zoomHoeher", N_("Pfeil hoch"), N_("Vergrößerung erhöhen"), True),
	Schichttaste("kb:downarrow", "zoomNiedriger", N_("Pfeil runter"), N_("Vergrößerung verringern"), True),
	Schichttaste("kb:numpadplus", "zoomHoeher", N_("Ziffernblock Plus"), N_("Vergrößerung erhöhen"), True, False),
	Schichttaste("kb:numpadminus", "zoomNiedriger", N_("Ziffernblock Minus"), N_("Vergrößerung verringern"), True, False),
	Schichttaste("kb:enter", "zoomUmschalten", N_("Eingabe"), N_("zwischen Vergrößerung und 1-fach umschalten"), False),
	Schichttaste("kb:numpadenter", "zoomUmschalten", N_("Ziffernblock Eingabe"), N_("zwischen Vergrößerung und 1-fach umschalten"), False, False),
	Schichttaste("kb:control+enter", "lupeUmschalten", N_("Strg+Eingabe"), N_("Lupe an oder aus"), False),
	Schichttaste("kb:control+numpadenter", "lupeUmschalten", N_("Strg+Ziffernblock Eingabe"), N_("Lupe an oder aus"), False, False),
	Schichttaste("kb:c", "naechsterFilter", "C", N_("nächster Farbfilter"), False),
	Schichttaste("kb:p", "zeigerGroesse", "P", N_("Mauszeiger-Größe wechseln"), False),
	Schichttaste("kb:shift+p", "zeigerFarbeWeiter", N_("Umschalt+P"), N_("nächste Mauszeiger-Farbe"), False),
	Schichttaste("kb:f", "fokusRahmenUmschalten", "F", N_("Fokus-Rahmen an oder aus"), False),
	Schichttaste("kb:z", "ansichtUmschalten", "Z", N_("nächste Ansicht (Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten)"), False),
	Schichttaste("kb:v", "ansichtUmschalten", "V", N_("nächste Ansicht (Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten)"), False, False),
	Schichttaste("kb:e", "lesezeileUmschalten", "E", N_("Lesezeile (Live-Text-Ansicht) an oder aus"), False),
	Schichttaste("kb:shift+e", "lesezeileKanteWechseln", N_("Umschalt+E"), N_("Lesezeile oben oder unten (echte Leiste am Bildschirmrand, die den Inhalt zur Seite schiebt)"), False),
	Schichttaste("kb:m", "mausInDieAnsicht", "M", N_("Maus in die Ansicht holen"), False),
	Schichttaste("kb:k", "mausMitfuehrenUmschalten", "K", N_("Maus beim Fokus mitführen an oder aus"), False),
	Schichttaste("kb:a", "ausnahmeUmschalten", "A", N_("Programm im Vordergrund weiterschalten: vergrößert, links nur jetzt, links immer"), False),
	Schichttaste("kb:s", "status", "S", N_("Status ansagen"), False),
	Schichttaste("kb:shift+s", "messwerte", N_("Umschalt+S"), N_("Messwerte ansagen"), False),
	Schichttaste("kb:b", "belegBild", "B", N_("Lupenbild speichern: als PNG-Datei im Ordner Bilder und in der Zwischenablage"), False),
	Schichttaste("kb:printscreen", "belegBild", N_("Druck"), N_("Lupenbild speichern: als PNG-Datei im Ordner Bilder und in der Zwischenablage"), False, False),
	Schichttaste("kb:i", "smartUmschalten", "I", N_("smarte Invertierung an oder aus (Bilder bleiben unverändert)"), False),
	Schichttaste("kb:r", "schreibmarkeWeiter", "R", N_("Schreibmarke hervorheben: aus, Balken, Keile, Rahmen"), False),
	Schichttaste("kb:l", "zeigerFinden", "L", N_("Zeiger finden: Ringe zeigen, wo der Mauszeiger ist"), False),
	Schichttaste("kb:shift+l", "zeigerLokatorWeiter", N_("Umschalt+L"), N_("dauerhafter Zeiger-Lokator weiterschalten: aus, Kreis, Kreuz, Fadenkreuz (um den Mauszeiger)"), False),
	Schichttaste("kb:h", "schichtHilfe", "H", N_("Alle Tasten: die Tasten der Schicht ansagen"), False),
	Schichttaste("kb:f1", "schichtHilfe", "F1", N_("Alle Tasten: die Tasten der Schicht ansagen"), False, False),
	Schichttaste("kb:escape", "ende", N_("Escape"), N_("Schicht verlassen"), False),
	Schichttaste("kb:o", "uebersichtUmschalten", "O", N_("Übersicht an oder aus (ganzer Bildschirm mit Rahmen um den Ausschnitt)"), False),
	Schichttaste("kb:shift+o", "lokatorWeiter", N_("Umschalt+O"), N_("Lokator weiterschalten: aus, Rahmen, Block, Kreuz (sichtbar bei angedockter Ansicht oder Teilung)"), False),
	Schichttaste("kb:control+n", "einfrierenUmschalten", N_("Strg+N"), N_("Ansicht einfrieren oder wieder freigeben"), False),
	Schichttaste("kb:d", "mitlesenSchreibmarke", "D", N_("Mitlesen ab der Schreibmarke mit Wort-Hervorhebung (noch einmal D oder eine beliebige Taste beendet es)"), False),
	Schichttaste("kb:shift+d", "mitlesenMaus", N_("Umschalt+D"), N_("Mitlesen ab dem Mauszeiger mit Wort-Hervorhebung"), False),
	Schichttaste("kb:u", "bedienfenster", "U", N_("Bedienfenster zeigen oder verbergen (wie ZoomTexts Werkzeugleiste)"), False),
	# Verschieben und Springen wie ZoomText (Umschalt+Pfeile / Strg+Pfeile); Verschieben lässt die Schicht offen (mehrmals hintereinander)
	Schichttaste("kb:shift+uparrow", "verschiebenHoch", N_("Umschalt+Pfeil hoch"), N_("Ansicht nach oben schieben"), True),
	Schichttaste("kb:shift+downarrow", "verschiebenRunter", N_("Umschalt+Pfeil runter"), N_("Ansicht nach unten schieben"), True),
	Schichttaste("kb:shift+leftarrow", "verschiebenLinks", N_("Umschalt+Pfeil links"), N_("Ansicht nach links schieben"), True),
	Schichttaste("kb:shift+rightarrow", "verschiebenRechts", N_("Umschalt+Pfeil rechts"), N_("Ansicht nach rechts schieben"), True),
	Schichttaste("kb:control+uparrow", "springenHoch", N_("Strg+Pfeil hoch"), N_("Ansicht an den oberen Bildschirmrand"), False),
	Schichttaste("kb:control+downarrow", "springenRunter", N_("Strg+Pfeil runter"), N_("Ansicht an den unteren Bildschirmrand"), False),
	Schichttaste("kb:control+leftarrow", "springenLinks", N_("Strg+Pfeil links"), N_("Ansicht an den linken Bildschirmrand"), False),
	Schichttaste("kb:control+rightarrow", "springenRechts", N_("Strg+Pfeil rechts"), N_("Ansicht an den rechten Bildschirmrand"), False),
	# Bildschirmteilung: T schaltet weiter, Alt+Pfeile schieben die Trennlinie um 5 Prozent, Alt+Umschalt+Pfeile um 1 Prozent (Schicht bleibt offen)
	Schichttaste("kb:t", "teilenUmschalten", "T", N_("Bildschirm teilen an oder aus (Programme aus der Liste unvergrößert links, Windows vergrößert rechts)"), False),
	Schichttaste("kb:alt+leftarrow", "teilungLinks", N_("Alt+Pfeil links"), N_("Trennlinie der Teilung nach links schieben (5 Prozent)"), True),
	Schichttaste("kb:alt+rightarrow", "teilungRechts", N_("Alt+Pfeil rechts"), N_("Trennlinie der Teilung nach rechts schieben (5 Prozent)"), True),
	Schichttaste("kb:alt+uparrow", "teilungHoch", N_("Alt+Pfeil hoch"), N_("Trennlinie der Teilung nach oben schieben (5 Prozent)"), True),
	Schichttaste("kb:alt+downarrow", "teilungRunter", N_("Alt+Pfeil runter"), N_("Trennlinie der Teilung nach unten schieben (5 Prozent)"), True),
	Schichttaste("kb:alt+shift+leftarrow", "teilungLinksFein", N_("Alt+Umschalt+Pfeil links"), N_("Trennlinie nach links schieben (1 Prozent)"), True),
	Schichttaste("kb:alt+shift+rightarrow", "teilungRechtsFein", N_("Alt+Umschalt+Pfeil rechts"), N_("Trennlinie nach rechts schieben (1 Prozent)"), True),
	Schichttaste("kb:alt+shift+uparrow", "teilungHochFein", N_("Alt+Umschalt+Pfeil hoch"), N_("Trennlinie nach oben schieben (1 Prozent)"), True),
	Schichttaste("kb:alt+shift+downarrow", "teilungRunterFein", N_("Alt+Umschalt+Pfeil runter"), N_("Trennlinie nach unten schieben (1 Prozent)"), True),
	# Welle 1B: stetiges Scrollen (die Schicht schließt sich, das Scrollen läuft weiter, bis eine andere Taste/Maus/Fokuswechsel es anhält), Mitte, Ansicht merken, Systeminfo
	Schichttaste("kb:control+shift+uparrow", "scrollenHoch", N_("Strg+Umschalt+Pfeil hoch"), N_("Ansicht gleitet stetig nach oben (Plus/Minus: Tempo, jede andere Taste hält an)"), False),
	Schichttaste("kb:control+shift+downarrow", "scrollenRunter", N_("Strg+Umschalt+Pfeil runter"), N_("Ansicht gleitet stetig nach unten"), False),
	Schichttaste("kb:control+shift+leftarrow", "scrollenLinks", N_("Strg+Umschalt+Pfeil links"), N_("Ansicht gleitet stetig nach links"), False),
	Schichttaste("kb:control+shift+rightarrow", "scrollenRechts", N_("Strg+Umschalt+Pfeil rechts"), N_("Ansicht gleitet stetig nach rechts"), False),
	Schichttaste("kb:home", "mitteSpringen", N_("Pos1"), N_("Ansicht in die Bildschirmmitte"), False),
	Schichttaste("kb:g", "ansichtMerken", "G", N_("Ansicht merken (Mitte und Vergrößerung)"), False),
	Schichttaste("kb:shift+g", "ansichtZurueck", N_("Umschalt+G"), N_("gemerkte Ansicht wiederherstellen"), False),
	Schichttaste("kb:shift+i", "systeminfoKopieren", N_("Umschalt+I"), N_("Systeminfo in die Zwischenablage kopieren (für Fehlermeldungen)"), False),
	# Welle 2B: Einstellungen für das Programm im Vordergrund als NVDA-Profil speichern (programme.py)
	Schichttaste("kb:shift+u", "programmProfil", N_("Umschalt+U"), N_("Einstellungen für das Programm im Vordergrund speichern (eigenes Profil, gilt dort ab jetzt automatisch)"), False),
	# Welle 2C: Lesewerkzeuge (lesewerkzeuge.py)
	Schichttaste("kb:q", "sprichWerkzeug", "Q", N_("Sprich-Werkzeug: einen Bereich des Bildschirms wählen und vorlesen"), False),
	Schichttaste("kb:control+t", "textansichtUmschalten", N_("Strg+T"), N_("Textansicht (Prompter oder Ticker) in großer Schrift öffnen oder schließen"), False),
	Schichttaste("kb:y", "zoneVorlesen", "Y", N_("Zone vorlesen (die zuletzt gewählte)"), False),
	Schichttaste("kb:shift+y", "zoneWeiter", N_("Umschalt+Y"), N_("nächste Zone wählen und vorlesen"), False),
	Schichttaste("kb:j", "zwischenablageLesen", "J", N_("Zwischenablage vorlesen (Hintergrundleser)"), False),
	Schichttaste("kb:shift+j", "tondatei", N_("Umschalt+J"), N_("Text als Tondatei speichern: der markierte Text, sonst die ganze Seite (noch einmal: abbrechen)"), False),
	# Welle 2A: Einfrieransichten (einfrieren.py)
	Schichttaste("kb:control+f", "einfrierAnsichtNeu", N_("Strg+F"), N_("neue Einfrieransicht anlegen (Bereich wählen, der in einem Kasten in der Lupe ständig vergrößert sichtbar bleibt)"), False),
	Schichttaste("kb:shift+f", "einfrierAnsichtenAus", N_("Umschalt+F"), N_("alle Einfrieransichten ausschalten (zweimal hintereinander löscht die Liste)"), False),
	# Kontextansicht (kontext.py): Zusatzinformation von woanders auf dem Bildschirm (Excel-Formelzeile, Suchfeld, Meldungstext) in einem Kasten der Lupe
	Schichttaste("kb:shift+b", "fetteSchriftUmschalten", N_("Umschalt+B"), N_("Fette Schrift an oder aus (Text, den die Lupe neu zeichnet, bekommt kräftigere Striche)"), False),
	Schichttaste("kb:shift+k", "kontextUmschalten", N_("Umschalt+K"), N_("Kontextansicht an oder aus (zeigt Zusatzinformation wie die Excel-Bearbeitungsleiste, das Suchfeld oder den Meldungstext eines Dialogs in einem Kasten)"), False),
	# Mehrere Bildschirme (14.12.): nur den Bildschirm vergrößern, auf dem die Maus steht, oder wieder alle (Einstellung "Vergrößern auf", bildschirme.py)
	Schichttaste("kb:n", "nurBildschirmUmschalten", "N", N_("nur den Bildschirm vergrößern, auf dem die Maus steht (noch einmal: wieder alle Bildschirme)"), False),
	Schichttaste("kb:shift+n", "programmHinueber", N_("Umschalt+N"), N_("Programm im Vordergrund auf den anderen Bildschirm legen, dort unvergrößert (noch einmal: zurückholen)"), False),
	Schichttaste("kb:w", "sprachbefehl", "W", N_("einen Sprachbefehl sagen, zum Beispiel: größer (muss in den Einstellungen erlaubt sein)"), False),
	# Eigenes Kamerafenster (kamera.py, 27.12.)
	Schichttaste("kb:control+k", "kamera", N_("Strg+K"), N_("Kamera groß zeigen oder schließen (Dokumentenkamera, Webcam); im Kamerafenster nennt H die Tasten"), False),
	# KI-Hilfe über das Add-on AI Content Describer (kihilfe.py, 27.12.)
	Schichttaste("kb:x", "kiBeschreiben", "X", N_("das Fenster von einer KI beschreiben lassen (braucht das Add-on AI Content Describer; das Bild geht ins Internet)"), False),
	Schichttaste("kb:shift+x", "kiFrage", N_("Umschalt+X"), N_("Rückfrage an die KI zum letzten Bild"), False),
)

VERSCHIEBEN_ANTEIL = 0.25  # ein Schritt = ein Viertel der Ansicht
RICHTUNGEN = {"Hoch": (0, -1), "Runter": (0, 1), "Links": (-1, 0), "Rechts": (1, 0)}


def verschiebeMitte(ausschnitt, bildschirm, richtung: str, springen: bool, anteil: float = VERSCHIEBEN_ANTEIL):
	"""Neue Mitte der Ansicht beim Verschieben (ein Schritt = anteil der Ansicht) oder Springen (an den Bildschirmrand).
	ausschnitt, bildschirm: (links, oben, rechts, unten) in Desktop-Pixeln. Ergebnis: (x, y, bewegt) - bewegt False = schon am Rand."""
	l, o, r, u = (float(v) for v in ausschnitt)
	bl, bo, br, bu = (float(v) for v in bildschirm)
	dx, dy = RICHTUNGEN[richtung]
	b, h = r - l, u - o
	cx, cy = (l + r) / 2, (o + u) / 2

	def halten(c: float, rand0: float, rand1: float, halb: float) -> float:
		if rand1 - rand0 <= 2 * halb:  # Ansicht so groß wie der Bildschirm: Mitte
			return (rand0 + rand1) / 2
		return min(max(c, rand0 + halb), rand1 - halb)

	if springen:
		nx = (bl + b / 2 if dx < 0 else br - b / 2) if dx else cx
		ny = (bo + h / 2 if dy < 0 else bu - h / 2) if dy else cy
	else:
		nx, ny = cx + dx * b * anteil, cy + dy * h * anteil
	nx, ny = halten(nx, bl, br, b / 2), halten(ny, bo, bu, h / 2)
	return int(round(nx)), int(round(ny)), abs(nx - cx) >= 1 or abs(ny - cy) >= 1

# Noch nicht gebaute Funktionen, für die Umsteiger schon ihre ZoomText-Buchstaben vorfinden (derzeit keine; Aktion "bald").
BALD = tuple((t.anzeige, t.text) for t in SCHICHT_TASTEN if t.aktion == "bald")

# Alle Aktionen, die ein NVDA-Skript "script_<Name>" brauchen ("ende" wird von der Schicht selbst erledigt).
AKTIONEN = tuple(dict.fromkeys(t.aktion for t in SCHICHT_TASTEN if t.aktion not in ("ende", "bald")))

# Aktionen, die nur die Einstellung ändern und erst bei laufender Lupe zu sehen sind: bei ausgeschalteter Lupe sagt die Schicht
# danach "NVZoom ist aus" (Aktionen, die selbst schon "NVZoom ist aus" melden, stehen hier nicht).
NUR_MIT_LUPE = frozenset((
	"zoomNiedriger", "zoomUmschalten", "naechsterFilter", "zeigerGroesse", "zeigerFarbeWeiter", "fokusRahmenUmschalten",
	"ansichtUmschalten", "lesezeileUmschalten", "mausMitfuehrenUmschalten", "smartUmschalten", "schreibmarkeWeiter",
	"zeigerLokatorWeiter", "lokatorWeiter", "fetteSchriftUmschalten",
))


def schichtTaste(identifikatoren) -> Schichttaste | None:
	"""Findet die Schicht-Taste zu den Kennungen einer NVDA-Geste (gesture.normalizedIdentifiers); None, wenn unbekannt."""
	if isinstance(identifikatoren, str):
		identifikatoren = (identifikatoren,)
	for kennung in identifikatoren or ():
		n = normalisiereGeste(kennung)
		for t in SCHICHT_TASTEN:
			if t.kennung == n:
				return t
	return None


def schichtHilfeText(ohne=()) -> str:
	"""Der Hilfetext der Schicht: jede Aktion einmal, mit ihren Haupttasten, in Tabellenreihenfolge. ohne = Aktionen, die gerade ausgeschaltet sind."""
	gruppen: dict[str, list[Schichttaste]] = {}
	for t in SCHICHT_TASTEN:
		if t.inHilfe and t.aktion not in ohne:
			gruppen.setdefault(t.aktion, []).append(t)
	teile = []
	for g in gruppen.values():
		tasten = _(g[0].anzeige)
		for t in g[1:]:
			tasten = _("{erste} oder {zweite}").format(erste=tasten, zweite=_(t.anzeige))
		teile.append(_("{tasten}: {text}").format(tasten=tasten, text=_(g[0].text)))
	text = _("Lupen-Schicht. {liste}.").format(liste=". ".join(teile))
	if BALD:
		text += " " + _("Kommt bald: {liste}.").format(liste=", ".join(f"{_(a)} {_(t)}" for a, t in BALD))
	return text


# Kurzhilfe (H einmal): nur das, was man im Alltag braucht; H noch einmal sagt alle Tasten (über 500 Wörter dauern über drei Minuten).
SCHICHT_KERN = (
	"zoomHoeher", "zoomNiedriger", "zoomUmschalten", "lupeUmschalten", "naechsterFilter", "ansichtUmschalten", "teilenUmschalten",
	"mausInDieAnsicht", "zeigerFinden", "bedienfenster", "status",
)


def schichtHilfeKurz() -> str:
	"""Kurzer Hilfetext der Schicht: die wichtigsten Tasten und der Hinweis auf die volle Liste (zweites H, Bedienfenster, Handbuch)."""
	gruppen: dict[str, list[Schichttaste]] = {}
	for t in SCHICHT_TASTEN:
		if t.inHilfe and t.aktion in SCHICHT_KERN:
			gruppen.setdefault(t.aktion, []).append(t)
	teile = []
	for a in SCHICHT_KERN:
		g = gruppen.get(a)
		if g:
			teile.append(_("{tasten}: {text}").format(tasten=_(g[0].anzeige), text=_(g[0].text)))
	return _("Lupen-Schicht. {liste}. Noch einmal H: alle Tasten.").format(liste=". ".join(teile))


def zoomUmschalten(aktuell: float, vorher: float, standard: float = 3.0) -> tuple[float, float]:
	"""Wie ZoomTexts "Zoom und 1-fach umschalten", nur mit Gedächtnis. Ergebnis: (neuer Zoom, gemerkter Zoom).
	Bei Vergrößerung: Zoom merken und auf 1-fach; bei 1-fach: auf den gemerkten Zoom (kleiner als 1,25: Standard)."""
	try:
		aktuell = float(aktuell)
	except (TypeError, ValueError):
		aktuell = ZOOM_MIN
	try:
		vorher = float(vorher)
	except (TypeError, ValueError):
		vorher = standard
	aktuell = begrenze(aktuell, ZOOM_MIN, ZOOM_MAX)
	if aktuell >= 1.01:
		return ZOOM_MIN, aktuell
	vorher = begrenze(vorher, ZOOM_MIN, ZOOM_MAX)
	if vorher < 1.25:
		vorher = begrenze(standard, ZOOM_MIN, ZOOM_MAX)
	return vorher, vorher


def statusText(laeuft: bool, zoom: float, filterIndex, glaettungIndex, ansichtArtWert, lesezeile: bool, kantenscharf: bool = True, farbe: str = "") -> str:
	"""Satz für die Status-Ansage, z. B. "NVZoom an, 3-fach, Farbfilter normal, Glättung Weich, Ansicht Vollbild, Lesezeile aus"."""
	try:
		f = farbe or FILTER_NAMEN[int(begrenze(int(filterIndex), 0, len(FILTER_NAMEN) - 1))]
	except (TypeError, ValueError):
		f = FILTER_NAMEN[0]
	g = glaettungName(glaettungBegrenze(glaettungIndex, kantenscharf))
	return _("NVZoom {laeuft}, {zoom}, Farbfilter {filter}, Glättung {glaettung}, Ansicht {ansicht}, Lesezeile {lesezeile}").format(
		laeuft=_("an") if laeuft else _("aus"), zoom=zoomText(zoom), filter=_(f), glaettung=_(g),
		ansicht=_(ansichtName(ansichtArtWert)), lesezeile=_("an") if lesezeile else _("aus"),
	)


# --- Etappe A: Filter "smart invertiert", Farbanpassung, Tönung, Zeigerfarbe, Schreibmarke ---


def filterWerte(smart) -> tuple[int, ...]:
	"""Die angebotenen Filter als Zahlen der Maschine; "smart invertiert" nur, wenn die DLL es kann, "zweifarbig" nur bei ZWEIFARBIG_FREIGEGEBEN.
	smart: Filterstufe (False/0, True/1 = mit smart, 2 = auch "Helligkeit invertiert", 3 = auch zwei Farben)."""
	alle = range(FILTER_ANZAHL_JE_STUFE[int(begrenze(int(smart), 0, FILTER_STUFE_MAX))])
	return tuple(w for w in alle if ZWEIFARBIG_FREIGEGEBEN or w != FILTER_ZWEIFARBIG)


def filterNamen(smart) -> tuple[str, ...]:
	"""Die angebotenen Farbfilter (Namen, in der Reihenfolge der Auswahlliste; Zahlen der Maschine: filterWerte)."""
	return tuple(FILTER_NAMEN[w] for w in filterWerte(smart))


def filterBegrenze(wert, smart) -> int:
	"""Gespeicherten Filter (Zahl der Maschine) auf die angebotenen begrenzen; Unbrauchbares ergibt 0 (normal). Ein gespeichertes "zweifarbig" gilt, solange
	es ruht, als "normal" (die Schüler nutzen den Windows-Kontrastmodus; ein zweites Umdrehen wäre falsch)."""
	werte = filterWerte(smart)
	try:
		w = int(wert)
	except (TypeError, ValueError):
		return 0
	if w == FILTER_ZWEIFARBIG and not ZWEIFARBIG_FREIGEGEBEN:  # ruht
		return 0
	return int(begrenze(w, 0, max(werte)))


def filterMaschine(filterWert) -> int:
	"""Zahl für lm_setzeFilter: "Gelb auf Schwarz" ist für die Maschine "invertiert" (die Farbe kommt von der Tönung, toenungZumFilter)."""
	if filterWert in (FILTER_ZWEI_FARBEN, FILTER_EINGEFAERBT):
		return MASCHINE_VERLAUF
	return 1 if filterWert == FILTER_GELB_SCHWARZ else filterWert


def toenungZumFilter(filterWert, name) -> tuple[int, float]:
	"""(Farbe, Stärke) der Tönung für die Maschine: "Gelb auf Schwarz" bringt seine eigene mit, sonst gilt die gewählte."""
	if filterWert in (FILTER_ZWEI_FARBEN, FILTER_EINGEFAERBT):
		return toenungWerte("aus")  # die zwei Farben sollen genau die gewählten bleiben
	return (GELB_AUF_SCHWARZ, 1.0) if filterWert == FILTER_GELB_SCHWARZ else toenungWerte(name)


def farbWahlPaare() -> tuple[str, ...]:
	"""Farbpaare, die es als "zwei Farben" gibt. "Gelb auf Schwarz" und "Schwarz auf Weiß" fehlen: das sind schon die Filter 6 und "grau"."""
	return tuple(p.name for p in FARBPAARE if p.name not in ("Gelb auf Schwarz", "Schwarz auf Weiß"))


def farbWahl(stufe) -> tuple[tuple[int, str], ...]:
	"""Alle Einträge der Auswahlliste "Farben": (Filter, Anzeigename). Zwei Farben und eingefärbt stehen mit jeder Farbe einzeln darin."""
	erg: list[tuple[int, str]] = []
	for w in filterWerte(stufe):
		if w == FILTER_ZWEI_FARBEN:
			erg += [(w, n) for n in farbWahlPaare()]
		elif w == FILTER_EINGEFAERBT:
			erg += [(w, n) for n, _f in EINFAERB_FARBEN]
		else:
			erg.append((w, FILTER_NAMEN[w]))
	return tuple(erg)


def farbName(filterWert, farbpaar, einfaerbFarbe) -> str:
	"""Anzeigename des gewählten Filters, bei zwei Farben und eingefärbt mit der Farbe; unbekannte gespeicherte Namen ergeben den ersten."""
	if filterWert == FILTER_ZWEI_FARBEN:
		return farbpaar if farbpaar in farbWahlPaare() else farbWahlPaare()[0]
	if filterWert == FILTER_EINGEFAERBT:
		return einfaerbFarbe if any(n == einfaerbFarbe for n, _f in EINFAERB_FARBEN) else EINFAERB_FARBEN[0][0]
	return FILTER_NAMEN[filterWert]


def farbWahlIndex(filterWert, farbpaar, einfaerbFarbe, stufe) -> int:
	f = filterBegrenze(filterWert, stufe)
	return farbWahl(stufe).index((f, farbName(f, farbpaar, einfaerbFarbe)))


def farbWahlWerte(index, stufe) -> dict:
	"""Einstellungen (Schlüssel -> Wert) zum Eintrag der Liste; Unbrauchbares ergibt "normal"."""
	liste = farbWahl(stufe)
	try:
		f, name = liste[int(index)] if 0 <= int(index) < len(liste) else liste[0]
	except (TypeError, ValueError):
		f, name = liste[0]
	werte = {"filter": f}
	if f == FILTER_ZWEI_FARBEN:
		werte["farbpaar"] = name
	elif f == FILTER_EINGEFAERBT:
		werte["einfaerbFarbe"] = name
	return werte


def verlaufFarben(filterWert, farbpaar, einfaerbFarbe):
	"""(Schrift, Grund) für lm_setzeZweifarbig, None bei den anderen Filtern. Dunkles bekommt die Schriftfarbe, Helles die Grundfarbe."""
	name = farbName(filterWert, farbpaar, einfaerbFarbe)
	if filterWert == FILTER_ZWEI_FARBEN:
		p = farbpaarNachName(name)
		return p.schrift, p.grund
	if filterWert == FILTER_EINGEFAERBT:
		return 0x000000, dict(EINFAERB_FARBEN)[name]
	return None


def filterWahlIndex(wert, smart) -> int:
	"""Stelle des Filters in der Auswahlliste."""
	return filterWerte(smart).index(filterBegrenze(wert, smart))


def filterAusWahl(index, smart) -> int:
	"""Zahl der Maschine zur Stelle in der Auswahlliste (Unbrauchbares: normal)."""
	werte = filterWerte(smart)
	try:
		return werte[int(index)] if 0 <= int(index) < len(werte) else 0
	except (TypeError, ValueError):
		return 0


def naechsterFilter(wert, smart) -> int:
	"""Nächster angebotener Filter, reihum (ein ruhender Filter wird übersprungen)."""
	werte = filterWerte(smart)
	return werte[(filterWahlIndex(wert, smart) + 1) % len(werte)]


def smartUmschalten(filterWert, vorher) -> tuple[int, int]:
	"""Taste I: ist "smart invertiert" an, zurück auf den gemerkten Filter (nie wieder smart); sonst den heutigen Filter
	merken und smart einschalten. Ergebnis: (neuer Filter, gemerkter Filter)."""
	f = filterBegrenze(filterWert, FILTER_STUFE_MAX)
	v = filterBegrenze(vorher, FILTER_STUFE_MAX)
	if f == FILTER_SMART:
		if v == FILTER_SMART:
			v = 0
		return v, v
	return FILTER_SMART, f


# Helligkeit, Kontrast und Sättigung in Stufen (kein freies Zahlenfeld): -50 % bis +50 % in 10er-Schritten, 0 = unverändert.
STUFEN_PROZENT = tuple(range(-50, 51, 10))


def stufeProzent(wert) -> int:
	"""Auf die nächste Stufe (Vielfache von 10, -50 bis 50) runden; Unbrauchbares ergibt 0."""
	try:
		return int(begrenze(round(float(wert) / 10.0) * 10, -50, 50))
	except (TypeError, ValueError, OverflowError):
		return 0


def stufeIndex(wert) -> int:
	return STUFEN_PROZENT.index(stufeProzent(wert))


def stufeName(prozent: int) -> str:
	if prozent == 0:
		return _("0 % (unverändert)")
	return f"{prozent:+d} %"


def stufenNamen() -> list[str]:
	return [stufeName(p) for p in STUFEN_PROZENT]


def helligkeitWert(prozent) -> float:
	"""Helligkeit für die Maschine (-1 bis 1): Prozent / 100, also -0,5 bis +0,5."""
	return stufeProzent(prozent) / 100.0


def kontrastWert(prozent) -> float:
	"""Kontrast für die Maschine (0,25 bis 4): 2 hoch (Prozent / 50), also -50 % = halb, +50 % = doppelt, 0 = 1."""
	return 2.0 ** (stufeProzent(prozent) / 50.0)


def saettigungWert(prozent) -> float:
	"""Sättigung für die Maschine (0 bis 2): 1 + Prozent / 50, also -50 % = grau, +50 % = doppelt so kräftig."""
	return 1.0 + stufeProzent(prozent) / 50.0


def farbanpassungWerte(helligkeit, kontrast, saettigung) -> tuple[float, float, float]:
	return helligkeitWert(helligkeit), kontrastWert(kontrast), saettigungWert(saettigung)


# Tönung (Farbton der ganzen Ansicht): (Name, Farbe 0xRRGGBB, Stärke 0 bis 1); die Farbe ist die Farbe des weißen Grundes. Standard ist "aus".
TOENUNGEN: tuple[tuple[str, int, float], ...] = (
	(N_("aus"), 0x000000, 0.0),
	(N_("Sepia"), 0xE8C890, 0.6),
	(N_("Blau"), 0x66A8FF, 0.6),
	(N_("Gelb"), 0xFFF08A, 0.6),
	(N_("Grün"), 0x8FE88F, 0.6),
	(N_("Rot"), 0xFF8A8A, 0.6),
)


def toenungNamen() -> list[str]:
	return [n for n, _f, _s in TOENUNGEN]


def toenungIndex(name) -> int:
	"""Index des Namens; unbekannte Namen ergeben 0 (aus)."""
	for i, (n, _f, _s) in enumerate(TOENUNGEN):
		if n == name:
			return i
	return 0


def toenungWerte(name) -> tuple[int, float]:
	"""(Farbe, Stärke) für die Maschine; unbekannte Namen und "aus" ergeben Stärke 0."""
	_n, farbe, staerke = TOENUNGEN[toenungIndex(name)]
	return farbe, staerke


# Mauszeiger-Farben: (Name, Füllung, Rand), 0xFFFFFFFF = Standard der Maschine (weiß mit schwarzem Rand), 0xFFFFFFFE = invertiert.
# Wie ZoomText: die Farben sind EINFARBIG bis zum Rand (Rückmeldung 28.10.: ein weißer Rand stört auf hellem, ein schwarzer auf dunklem Grund);
# "Invertiert" (ZoomText 2024) wird je Pixel weiß über dunklem und schwarz über hellem Grund.
ZEIGER_INVERTIERT = 0xFFFFFFFE
ZEIGER_FARBEN: tuple[tuple[str, int, int], ...] = (
	(N_("Standard Weiß/Schwarz"), 0xFFFFFFFF, 0xFFFFFFFF),
	(N_("Invertiert"), ZEIGER_INVERTIERT, ZEIGER_INVERTIERT),
	(N_("Gelb"), 0xFFFF00, 0xFFFF00),
	(N_("Grün"), 0x00FF00, 0x00FF00),
	(N_("Rot"), 0xFF0000, 0xFF0000),
	(N_("Magenta"), 0xFF00FF, 0xFF00FF),
	(N_("Cyan"), 0x00FFFF, 0x00FFFF),
)
# Frühere Namen (mit Randfarbe) gelten weiter
ZEIGER_FARBEN_ALT = {"Rot/Weiß": "Rot", "Magenta/Weiß": "Magenta", "Rot/Schwarz": "Rot", "Magenta/Schwarz": "Magenta",
	"Gelb/Schwarz": "Gelb", "Grün/Schwarz": "Grün", "Cyan/Schwarz": "Cyan"}


def zeigerFarbeNamen() -> list[str]:
	return [n for n, _f, _r in ZEIGER_FARBEN]


def zeigerFarbeIndex(name) -> int:
	"""Index des Namens; unbekannte Namen ergeben 0 (Standard)."""
	name = ZEIGER_FARBEN_ALT.get(name, name)
	for i, (n, _f, _r) in enumerate(ZEIGER_FARBEN):
		if n == name:
			return i
	return 0


def zeigerFarbeWerte(name) -> tuple[int, int]:
	_n, fuellung, rand = ZEIGER_FARBEN[zeigerFarbeIndex(name)]
	return fuellung, rand


def naechsteZeigerFarbe(name) -> str:
	return ZEIGER_FARBEN[(zeigerFarbeIndex(name) + 1) % len(ZEIGER_FARBEN)][0]


# Schreibmarke hervorheben: Art (0 aus, 1 Balken, 2 Keile, 3 Rahmen, 4 ein Keil unten, 5 Kreis; neue ans Ende, die Zahl ist gespeichert), benannte Farbe, benannte Dicke (Pixel der Ausgabe)
SCHREIBMARKE_ARTEN = (N_("aus"), N_("Balken"), N_("Keile"), N_("Rahmen"), N_("ein Keil"), N_("Kreis"))
SCHREIBMARKE_FARBEN: tuple[tuple[str, int], ...] = (
	(N_("Rot"), 0xFF2020),
	(N_("Orange"), 0xFF8000),
	(N_("Gelb"), 0xFFFF00),
	(N_("Grün"), 0x00E000),
	(N_("Cyan"), 0x00FFFF),
	(N_("Magenta"), 0xFF00FF),
	(N_("Weiß"), 0xFFFFFF),
)
# Ausgabe-Pixel. Am 4K-PC war "mittel" mit 4 Pixeln kaum sichtbar - die Marke soll man auf einen Blick finden.
SCHREIBMARKE_DICKEN: tuple[tuple[str, int], ...] = ((N_("dünn"), 4), (N_("mittel"), 10), (N_("dick"), 18), (N_("sehr dick"), 28))
SCHREIBMARKE_DICKE_STANDARD = "mittel"
SCHREIBMARKE_MAX_HOEHE = 400  # ein höheres Rechteck ist keine Schreibmarke (z. B. das ganze Textfeld)
ZEIGER_FINDER_MS = 2500


def schreibmarkeArt(wert) -> int:
	"""Art 0 bis 5; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(SCHREIBMARKE_ARTEN) - 1))
	except (TypeError, ValueError):
		return 0


def naechsteSchreibmarke(art) -> int:
	return (schreibmarkeArt(art) + 1) % len(SCHREIBMARKE_ARTEN)


def schreibmarkeFarbeNamen() -> list[str]:
	return [n for n, _w in SCHREIBMARKE_FARBEN]


def schreibmarkeFarbeIndex(name) -> int:
	"""Index des Farbnamens; unbekannte Namen ergeben 0 (Rot)."""
	for i, (n, _w) in enumerate(SCHREIBMARKE_FARBEN):
		if n == name:
			return i
	return 0


def schreibmarkeFarbeWert(name) -> int:
	return SCHREIBMARKE_FARBEN[schreibmarkeFarbeIndex(name)][1]


def schreibmarkeDickeNamen() -> list[str]:
	return [n for n, _w in SCHREIBMARKE_DICKEN]


def schreibmarkeDickeIndex(name) -> int:
	"""Index des Namens; unbekannte Namen ergeben die Standard-Dicke ("mittel")."""
	for i, (n, _w) in enumerate(SCHREIBMARKE_DICKEN):
		if n == name:
			return i
	return schreibmarkeDickeNamen().index(SCHREIBMARKE_DICKE_STANDARD)


def schreibmarkeDickeWert(name) -> float:
	return float(SCHREIBMARKE_DICKEN[schreibmarkeDickeIndex(name)][1])


def schreibmarkenRechteck(rect) -> tuple[int, int, int, int] | None:
	"""Aus dem Rechteck (links, oben, breite, hoehe) der Schreibmarke (so liefert NVDA es, z. B. RectLTWH) das Rechteck
	(links, oben, rechts, unten) für die Maschine. Die Schreibmarke ist oft null Pixel breit: Mindestbreite 1.
	None bei fehlendem, kaputtem, flachem (Höhe unter 1) oder zu hohem Rechteck (über 400 Pixel: kein Schreibmarken-Rechteck)."""
	if not rect:
		return None
	try:
		links, oben, breite, hoehe = (int(w) for w in rect)
	except (TypeError, ValueError):
		return None
	if hoehe < 1 or hoehe > SCHREIBMARKE_MAX_HOEHE or breite < 0:
		return None
	return (links, oben, links + max(1, breite), oben + hoehe)


def schreibmarkeAusPunkt(punkt, hoehe) -> tuple[int, int, int, int] | None:
	"""Wenn NVDA nur einen Punkt (x, y) und die Zeilenhöhe kennt: Rechteck mit Breite 1."""
	try:
		x, y = (int(w) for w in punkt)
		h = int(hoehe)
	except (TypeError, ValueError):
		return None
	return schreibmarkenRechteck((x, y, 1, h))


def _selbsttest() -> None:
	assert mitteStattEcke((100, 200), (100, 200, 220, 80)) == (210, 240)
	assert mitteStattEcke((105, 210), (100, 200, 220, 80)) == (105, 210)  # Schreibmarke im Feld: bleibt
	assert mitteStattEcke((0, 0), (0, 0, 3000, 2000)) == (0, 0)  # großes Dokument: bleibt
	assert punktImObjekt((300, 400), (110, 148, 2492, 1840)) and not punktImObjekt((0, 0), (110, 148, 2492, 1840))  # Notepad: Schreibmarke weggeblättert
	assert punktImObjekt((100, 140), (110, 148, 2492, 1840)) and punktImObjekt((0, 0), (0, 0, 0, 0))
	# Speichern-Dialog eines Programms ohne DPI-Anpassung (gemessen 28.10.): Feld logisch (136, 352, 471, 17), Feldfenster echt (272, 704, 1214, 738)
	assert ortNachFenster((136, 352, 471, 17), (272, 704, 1214, 738), 2.0) == ((272, 704, 942, 34), True)
	assert ortNachFenster((1074, 894, 160, 46), (1074, 894, 1234, 940), 2.0) == ((1074, 894, 160, 46), False)  # Gegenprobe: schon echt -> bleibt
	assert ortNachFenster((136, 352, 471, 17), (272, 704, 1214, 738), 1.0) == ((136, 352, 471, 17), False)  # 100 %: nie umrechnen
	assert ortNachFenster((5000, 5000, 10, 10), (272, 704, 1214, 738), 2.0) == ((5000, 5000, 10, 10), False)  # passt beides nicht: unverändert
	assert ortNachFenster(None, (0, 0, 10, 10), 2.0) == (None, False)
	assert eckeStattSchreibmarke((110, 148), (110, 148, 2492, 1840)) and not eckeStattSchreibmarke((300, 400), (110, 148, 2492, 1840))
	assert not eckeStattSchreibmarke((100, 200), (100, 200, 220, 80))  # kleiner Schalter: Ecke ist normal (wird zur Mitte)
	# Word nach dem erneuten Öffnen (gemessen 09.11.): NVDA meldet die Dokument-Ecke (47,203), die Schreibmarke steht bei (710,493)-(722,539)
	_wort = (47, 203, 2479, 1263)
	assert schreibmarkeStattEcke((47, 203), _wort, (710, 493, 722, 539)) == (716, 516)
	assert schreibmarkeStattEcke((300, 400), _wort, (710, 493, 722, 539)) is None  # Gegenprobe: echter Punkt von NVDA bleibt
	assert schreibmarkeStattEcke((47, 203), _wort, None) is None and schreibmarkeStattEcke((47, 203), _wort, (0, 0, 0, 0)) is None  # keine Schreibmarke bekannt
	assert schreibmarkeStattEcke((47, 203), _wort, (710, 1600, 722, 1640)) is None  # weggeblättert (unter dem Dokument): Ansicht bleibt wie bisher
	assert schreibmarkeStattEcke((100, 200), (100, 200, 220, 80), (150, 210, 152, 240)) is None  # kleiner Schalter: dort gilt weiter die Mitte
	assert zoomStufen(3.75).count(3.75) == 1 and zoomStufen(4.0).count(4.0) == 1
	assert zoomText(1.25) == "1,25-fach" and zoomText(3.0) == "3-fach"
	assert len(set(farbpaarNamen())) == len(FARBPAARE)
	assert farbpaarIndex("Gelb auf Dunkelblau") == 0
	assert farbpaarIndex("gibt es nicht") == 0
	assert farbpaarNachName("Schwarz auf Weiß").grund == 0xFFFFFF
	assert naechstesFarbpaar(FARBPAARE[-1].name) == FARBPAARE[0].name
	for p in FARBPAARE:
		assert 0 <= p.schrift <= 0xFFFFFF and 0 <= p.grund <= 0xFFFFFF and 0 <= p.marke <= 0xFFFFFF
		assert p.schrift != p.grund
	assert len(ZEIGER_STUFEN) == len(ZEIGER_NAMEN)
	assert [zeigerIndex(w) for w in ZEIGER_STUFEN] == list(range(16)) and len(set(ZEIGER_NAMEN)) == 16
	w, folge = 1.0, []
	for _i in range(6):
		w = naechsteZeigerGroesse(w)
		folge.append(w)
	assert folge == [1.5, 2.0, 3.0, 4.0, 0.0, 1.0] and [naechsteZeigerGroesse(w) for w in (1.25, 3.75, 6.0, "x")] == [1.5, 4.0, 0.0, 1.0]
	assert all(s in ZEIGER_STUFEN for s in ZEIGER_HAUPTSTUFEN)
	assert zeigerIndex(1.4) == 2 and zeigerName(0.0) == "Eigener Zeiger aus"
	assert hoeheNachProzent(0.18) == 18 and hoeheNachProzent(0.9) == 50 and hoeheNachProzent(0.0) == 5
	assert abs(prozentNachHoehe(18) - 0.18) < 1e-9
	assert schriftIndex("Verdana") == 1 and schriftIndex("x") == 0
	# Fokus-Rahmen
	assert len(set(fokusFarbeNamen())) == len(FOKUS_FARBEN) and fokusFarbeNamen()[0] == "Magenta"
	assert fokusFarbeWert("Orange") == 0xFF8000 and fokusFarbeWert("Cyan") == 0x00FFFF
	assert fokusFarbeIndex("gibt es nicht") == 0 and fokusFarbeWert("gibt es nicht") == 0xFF00FF
	assert all(0 <= w <= 0xFFFFFF for _n, w in FOKUS_FARBEN) and len({w for _n, w in FOKUS_FARBEN}) == len(FOKUS_FARBEN)
	assert rahmenDicke(4) == 4 and rahmenDicke(1) == 2 and rahmenDicke(99) == 12 and rahmenDicke("x") == 4
	assert rahmenFuerOrt((100, 200, 220, 80), 3840, 2160) == (100, 200, 320, 280)
	assert rahmenFuerOrt(None, 3840, 2160) == (0, 0, 0, 0)
	assert rahmenFuerOrt((100, 200, 0, 80), 3840, 2160) == (0, 0, 0, 0)  # leeres Objekt
	assert rahmenFuerOrt((100, 200, 50, -3), 3840, 2160) == (0, 0, 0, 0)
	assert rahmenFuerOrt((0, 0, 3840, 2000), 3840, 2160) == (0, 0, 0, 0)  # ganzes Dokument: kein Rahmen
	assert rahmenFuerOrt((0, 0, 3200, 1900), 3840, 2160) == (0, 0, 0, 0)  # über 70 % der Fläche
	assert rahmenFuerOrt((0, 0, 3000, 1000), 3840, 2160) == (0, 0, 3000, 1000)  # breit, aber flach: Rahmen
	assert rahmenFuerOrt((0, 0, 3840, 2160), 0, 0) == (0, 0, 3840, 2160)  # Bildschirmgröße unbekannt: nur leere filtern
	assert rahmenFuerOrt(("a", 0, 1, 1), 3840, 2160) == (0, 0, 0, 0)
	# Gleiten
	assert [w for _n, w in GLEITEN_STUFEN] == sorted(w for _n, w in GLEITEN_STUFEN) and GLEITEN_STUFEN[0][1] == 0
	assert [gleitenIndex(w) for _n, w in GLEITEN_STUFEN] == [0, 1, 2, 3]
	assert gleitenIndex(140) == 2 and gleitenIndex(1000) == 3 and gleitenIndex(0) == 0
	assert gleitenMs(150) == 150 and gleitenMs(-5) == 0 and gleitenMs(9999) == 500 and gleitenMs("x") == 0
	# Ausnahmen und Ansicht
	assert prozessName(r"C:\Apps\Kamera.EXE") == "kamera.exe" and prozessName("kamera.exe") == "kamera.exe"
	assert prozessName("C:/x/Y.exe") == "y.exe" and prozessName(None) == "" and prozessName("  ") == ""
	assert bereinigeAusnahmen(["Kamera.exe", "kamera.exe", "", "NVDA.exe", "a.exe"]) == ["kamera.exe", "a.exe"]
	assert bereinigeAusnahmen(None) == [] and len(bereinigeAusnahmen([f"p{i}.exe" for i in range(30)])) == 16
	assert schalteAusnahme([], "Kamera.exe") == (["kamera.exe"], True)
	assert schalteAusnahme(["kamera.exe"], "KAMERA.EXE") == ([], False)
	assert schalteAusnahme(["a.exe"], "kamera.exe") == (["a.exe", "kamera.exe"], True)
	assert schalteAusnahme(["a.exe"], "nvda.exe") == (["a.exe"], None)  # NVDA nie
	assert schalteAusnahme(["a.exe"], "") == (["a.exe"], None)
	assert schalteAusnahme([f"p{i}.exe" for i in range(16)], "neu.exe")[1] is None  # voll
	assert schalteAusnahme([f"p{i}.exe" for i in range(16)], "p3.exe")[1] is False  # entfernen geht trotzdem
	fenster = [("Kamera.exe", (10, 20, 110, 220)), ("edge.exe", (0, 0, 500, 500)), ("kamera.exe", (300, 0, 400, 100)),
		("kamera.exe", (10, 20, 110, 220)), ("kamera.exe", (50, 50, 50, 90)), ("kamera.exe", ("x", 0, 1, 1))]
	assert ausgenommeneRechtecke(fenster, ["kamera.exe"]) == [(10, 20, 110, 220), (300, 0, 400, 100)]  # Doppelte, leere, kaputte weg
	assert ausgenommeneRechtecke(fenster, []) == [] and ausgenommeneRechtecke(fenster, ["gibt-es-nicht.exe"]) == []
	assert ausgenommeneRechtecke(fenster, ["edge.exe", "kamera.exe"]) == [(0, 0, 500, 500), (10, 20, 110, 220), (300, 0, 400, 100)]
	assert ausgenommeneRechtecke(list(reversed(fenster)), ["kamera.exe"]) == ausgenommeneRechtecke(fenster, ["kamera.exe"])  # Reihenfolge egal
	assert ausgenommeneRechtecke(fenster, ["nvda.exe"]) == []
	assert len(ausgenommeneRechtecke([("k.exe", (i, 0, i + 1, 1)) for i in range(40)], ["k.exe"])) == 16
	assert [ansichtArt(w) for w in (0, 4, 5, 6, 7, -1, "x", None, "3")] == [0, 4, 5, 6, 6, 0, 0, 0, 3]
	assert [ansichtArt(w, False) for w in (0, 4, 5, 6, "3")] == [0, 4, 4, 4, 3]  # alte DLL: höchstens angedockt unten
	assert len(ANSICHT_NAMEN) == 7 and ansichtName(2) == "angedockt rechts" and ansichtName(5) == "Lupenfenster" and ansichtName(6) == "Zeilenlupe" and ansichtName(99) == "Zeilenlupe"
	# Reihenfolge von Z: Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten, dann wieder Vollbild
	assert ANSICHT_REIHENFOLGE == (0, 5, 6, 1, 2, 3, 4) and sorted(ANSICHT_REIHENFOLGE) == list(range(7))
	assert ansichtNamenGeordnet() == ["Vollbild", "Lupenfenster", "Zeilenlupe", "angedockt links", "angedockt rechts", "angedockt oben", "angedockt unten"]
	durchlauf, a = [], 0
	for _i in range(8):
		durchlauf.append(a)
		a = naechsteAnsicht(a)
	assert durchlauf == [0, 5, 6, 1, 2, 3, 4, 0] and [ansichtName(x) for x in durchlauf[:7]] == ansichtNamenGeordnet()
	assert [naechsteAnsicht(a, False) for a in range(5)] == [1, 2, 3, 4, 0]  # alte DLL: wie früher
	assert naechsteAnsicht("x") == 5 and naechsteAnsicht(None) == 5  # Unbrauchbares zählt als Vollbild
	assert naechsteAnsicht(99) == 1 and naechsteAnsicht(4) == 0 and naechsteAnsicht(6) == 1  # zu große Zahl = Zeilenlupe; nach der Zeilenlupe kommt angedockt links, nach unten wieder Vollbild
	assert [ansichtIndex(a) for a in ANSICHT_REIHENFOLGE] == list(range(7)) and [ansichtArtAusIndex(i) for i in range(7)] == list(ANSICHT_REIHENFOLGE)
	assert ansichtArtAusIndex(-3) == 0 and ansichtArtAusIndex(99) == 4 and ansichtArtAusIndex("x") == 0 and ansichtArtAusIndex(1, False) == 1
	assert ansichtIndex(5) == 1 and ansichtIndex(1) == 3 and ansichtIndex(5, False) == 4  # alte DLL kennt 5 nicht: auf angedockt unten begrenzt
	# Anteil: angedockt 20 bis 80, Lupenfenster 10 bis 80, Zeilenlupe 5 bis 80
	assert ansichtAnteilProzent(50) == 50 and ansichtAnteilProzent(5) == 20 and ansichtAnteilProzent(99) == 80 and ansichtAnteilProzent("x") == 50
	assert ansichtAnteilProzent(5, 1) == 20 and ansichtAnteilProzent(5, 5) == 10 and ansichtAnteilProzent(5, 6) == 5 and ansichtAnteilProzent(2, 6) == 5
	assert ansichtAnteilProzent(15, 5) == 15 and ansichtAnteilProzent(15, 1) == 20 and ansichtAnteilProzent(99, 6) == 80 and ansichtAnteilProzent("x", 6) == 50
	assert ansichtAnteilGrenzen(5) == (10, 80) and ansichtAnteilGrenzen(6) == (5, 80) and ansichtAnteilGrenzen(0) == (20, 80) and ansichtAnteilGrenzen(None) == (20, 80)
	assert abs(ansichtAnteil(30) - 0.3) < 1e-9 and ansichtAnteil(1000) == 0.8 and abs(ansichtAnteil(5, 6) - 0.05) < 1e-9 and abs(ansichtAnteil(5, 5) - 0.1) < 1e-9
	# Etappe B: Mausrad-Zoom, Übersicht, Einfrieren
	assert RAD_ZOOM_NAMEN == ("aus", "Strg + Mausrad", "Strg + Alt + Mausrad", "Strg + Umschalt + Mausrad") and RAD_ZOOM_MASKEN == (0, 1, 3, 5)
	assert [radZoomIndex(w) for w in (0, 3, 4, -1, "x", None, "2")] == [0, 3, 3, 0, 0, 0, 2]
	assert [radZoomMaske(w) for w in range(4)] == [0, 1, 3, 5] and radZoomMaske("x") == 0 and radZoomName(2) == "Strg + Alt + Mausrad" and radZoomName(None) == "aus"
	assert len(set(RAD_ZOOM_MASKEN)) == 4 and all(0 <= m <= 15 for m in RAD_ZOOM_MASKEN)  # Bitmaske der Maschine: 1 Strg, 2 Alt, 4 Umschalt, 8 Win
	assert zoomGeaendert(3.0, 3.75) and zoomGeaendert(4.0, 3.2) and not zoomGeaendert(3.0, 3.0) and not zoomGeaendert(3.0, 3.0004) and not zoomGeaendert("x", 3.0) and not zoomGeaendert(None, None)
	assert radZoomPruefen(3.0, 3.0, None, 5.0) == ("nichts", None) and radZoomPruefen(3.0, 3.0004, 3.0, 5.0) == ("nichts", None)  # gleicher Zoom: nichts tun, auch nach langer Ruhe
	assert radZoomPruefen(3.0, 3.75, None, 0.0) == ("warten", 3.75)  # Rad hat gerade gedreht: erst abwarten
	assert radZoomPruefen(3.0, 4.6875, 3.75, 0.1) == ("warten", 4.6875)  # dreht noch, Zoom hat sich seit dem letzten Mal geändert
	assert radZoomPruefen(3.0, 4.6875, 4.6875, 0.1) == ("warten", 4.6875)  # gleich geblieben, aber noch nicht lange genug
	assert radZoomPruefen(3.0, 4.6875, 4.6875, 0.3) == ("ansagen", None)  # ruhig: speichern und ansagen
	assert radZoomPruefen(3.0, 4.6875, 3.75, 5.0) == ("warten", 4.6875)  # Gegenprobe: lange Ruhe zählt nicht, wenn der Zoom sich eben noch änderte
	assert radZoomPruefen(3.0, 4.6875, None, 5.0) == ("warten", 4.6875)  # Gegenprobe: erstes Mal gesehen -> nie sofort ansagen
	assert uebersichtText(True) == "Übersicht an" and uebersichtText(False) == "Übersicht aus"
	assert einfrierenText(True) == "Ansicht eingefroren" and einfrierenText(False) == "Ansicht nicht mehr eingefroren" and einfrierenText(True) != einfrierenText(False)


	# Glättung (Befund C, 09.11.): drei Stufen mit verständlichen Namen; gespeichert werden die Zahlen der Maschine
	assert glaettungNamen(True) == ("Pixel (eckig)", "Weich", "Scharf (empfohlen)") and glaettungNamen(False) == ("Pixel (eckig)", "Weich")
	assert [glaettungBegrenze(w, True) for w in (0, 1, 2, 3, 4, -1, "x", None)] == [0, 2, 2, 3, 3, 0, 3, 3]  # 1 (bilinear, alt) gilt als Weich
	assert [glaettungBegrenze(w, False) for w in (0, 1, 2, 3, "x")] == [0, 2, 2, 2, 2]  # alte DLL: höchstens Weich
	assert [glaettungWahlIndex(w, True) for w in (0, 1, 2, 3)] == [0, 1, 1, 2] and [glaettungAusWahl(i, True) for i in (0, 1, 2, 9, "x")] == [0, 2, 3, 3, 3]
	assert [glaettungAngehoben(w) for w in (0, 1, 2, 3, "x", None)] == [3, 3, 3, 3, 3, 3]
	assert glaettungName(1) == "Weich (einfach)" and glaettungName(3) == "Scharf (empfohlen)" and glaettungName("x") == "Scharf (empfohlen)"
	# Gesten: Schreibweise
	assert normalisiereGeste("kb(desktop):Shift+NVDA+C") == "kb:nvda+shift+c"
	assert normalisiereGeste("kb:NVDA+control+shift+f1") == "kb:nvda+control+shift+f1"
	assert normalisiereGeste("kb:shift+NVDA++") == "kb:nvda+shift++" and normalisiereGeste("x") == "" and normalisiereGeste(None) == ""
	assert istNvdaStandardGeste("kb:NVDA+control+shift+f1") and istNvdaStandardGeste("kb(laptop):shift+NVDA+w")
	assert istNvdaStandardGeste("kb:NVDA+alt+leftArrow") and not istNvdaStandardGeste("kb:NVDA+control+shift+z")
	# Direkte Tasten und Einstieg: keine Doppelten, keine Kollision mit NVDA
	alle = [normalisiereGeste(g) for gruppe in DIREKT.values() for g in gruppe]
	assert all(alle) and len(alle) == len(set(alle)), "doppelte direkte Geste"
	assert SCHICHT_EINSTIEG_STANDARD in DIREKT["schichtStarten"]
	einstieg = normalisiereGeste(SCHICHT_EINSTIEG_STANDARD)
	assert einstieg == "kb:nvda+z" and not istNvdaStandardGeste(einstieg)
	for g in alle:
		# Nur die Tasten der eingebauten NVDA-Lupe dürfen NVDA-Standardgesten sein (NVZoom schaltet sie aus); sonst die alte Vorsilbe oder NVDA+Umschalt+T
		assert not istNvdaStandardGeste(g) or g[3:] in UEBERNOMMEN_VON_NVDA_LUPE, f"Kollision mit NVDA: {g}"
		assert g == einstieg or g[3:] in UEBERNOMMEN_VON_NVDA_LUPE or g == "kb:nvda+shift+t" or g.startswith("kb:nvda+control+shift+"), g
	assert UEBERNOMMEN_VON_NVDA_LUPE <= NVDA_STANDARD_GESTEN  # Gegenprobe: es sind wirklich NVDA-Gesten
	assert not istNvdaStandardGeste("kb:NVDA+shift+t")
	assert normalisiereGeste(DIREKT["lupeUmschalten"][0]) == "kb:nvda+shift+w" and "kb:NVDA+shift+i" in DIREKT["smartUmschalten"]
	# Plus/Minus am Tastencode
	assert zoomPerTastencode(0xBB, ["NVDA", "shift"]) == "zoomHoeher" and zoomPerTastencode(0x6B, ("nvda", "leftShift")) == "zoomHoeher"
	assert zoomPerTastencode(0xBD, ["NVDA", "shift"]) == "zoomNiedriger" and zoomPerTastencode(0x6D, ["NVDA", "rightShift"]) == "zoomNiedriger"
	assert zoomPerTastencode(0xBB, ["NVDA"]) is None and zoomPerTastencode(0xBB, ["NVDA", "shift", "control"]) is None  # Gegenproben
	assert zoomPerTastencode(0x41, ["NVDA", "shift"]) is None and zoomPerTastencode("x", None) is None
	# Schicht-Tabelle
	kennungen = [t.kennung for t in SCHICHT_TASTEN]
	assert len(kennungen) == len(set(kennungen)), "doppelte Schicht-Taste"
	assert all(k == normalisiereGeste(k) for k in kennungen), "Schicht-Taste nicht in Normalform"
	assert all(t.text.strip() and t.anzeige.strip() for t in SCHICHT_TASTEN), "Taste ohne Beschreibung"
	assert all(t.aktion in AKTIONEN or t.aktion in ("ende", "bald") for t in SCHICHT_TASTEN)
	assert [t.kennung for t in SCHICHT_TASTEN if t.aktion == "bald"] == []  # nichts mehr "kommt bald": O und Strg+N sind gebaut
	assert schichtTaste("kb:e").aktion == "lesezeileUmschalten" and schichtTaste("kb:s").aktion == "status" and schichtTaste("kb:o").aktion == "uebersichtUmschalten"
	assert schichtTaste("kb:control+n").aktion == "einfrierenUmschalten" and schichtTaste(["kb:Control+N"]).aktion == "einfrierenUmschalten" and schichtTaste("kb:n").aktion == "nurBildschirmUmschalten" and schichtTaste("kb:n").aktion in AKTIONEN  # N allein: nur ein Bildschirm (14.12.); Strg+N bleibt Einfrieren
	assert schichtTaste("kb:z").aktion == "ansichtUmschalten" and "Lupenfenster" in schichtTaste("kb:z").text and "Zeilenlupe" in schichtTaste("kb:z").text
	assert "uebersichtUmschalten" in AKTIONEN and "einfrierenUmschalten" in AKTIONEN and "bald" not in AKTIONEN
	assert schichtTaste("kb:i").aktion == "smartUmschalten" and schichtTaste("kb:r").aktion == "schreibmarkeWeiter"
	# NVDA sortiert normalizedIdentifiers alphabetisch: "kb:p+shift" muss Umschalt+P sein (Gegenprobe: "kb:p" ist P allein)
	assert schichtTaste("kb:p+shift").aktion == "zeigerFarbeWeiter" and schichtTaste("kb(desktop):c+shift") is None
	assert normalisiereGeste("kb:c+nvda+shift") == "kb:nvda+shift+c" and schichtTaste("kb:p").aktion == "zeigerGroesse"
	assert schichtTaste("kb:l").aktion == "zeigerFinden" and schichtTaste("kb:shift+p").aktion == "zeigerFarbeWeiter" and schichtTaste("kb:p").aktion == "zeigerGroesse"
	assert "Umschalt+X" in schichtHilfeText() and "KI" not in schichtHilfeText(("kiBeschreiben", "kiFrage"))
	assert "Kommt bald" not in schichtHilfeText() and "smarte Invertierung" in schichtHilfeText()
	assert "O: Übersicht an oder aus" in schichtHilfeText() and "Strg+N: Ansicht einfrieren" in schichtHilfeText() and "Zeilenlupe" in schichtHilfeText()
	assert all("nvda" not in k.split(":")[1].split("+") for k in kennungen)  # in der Schicht keine NVDA-Taste nötig
	assert [t.aktion for t in SCHICHT_TASTEN if t.offen] == ["zoomHoeher", "zoomNiedriger", "zoomHoeher", "zoomNiedriger",
		"verschiebenHoch", "verschiebenRunter", "verschiebenLinks", "verschiebenRechts",
		"teilungLinks", "teilungRechts", "teilungHoch", "teilungRunter", "teilungLinksFein", "teilungRechtsFein", "teilungHochFein", "teilungRunterFein"]
	# Verschieben/Springen: Tasten (NVDA meldet z. B. "kb:shift+uparrow" oder sortiert "kb:uparrow+shift")
	assert schichtTaste("kb:uparrow+shift").aktion == "verschiebenHoch" and schichtTaste("kb:control+leftarrow").aktion == "springenLinks"
	assert schichtTaste("kb:uparrow").aktion == "zoomHoeher"  # Gegenprobe: Pfeil allein zoomt weiter
	# Bildschirm 3840x2160, Ansicht 960x540 (4-fach) in der Mitte
	bs, mitte = (0, 0, 3840, 2160), (1440, 810, 2400, 1350)
	assert verschiebeMitte(mitte, bs, "Rechts", False) == (2160, 1080, True)       # ein Viertel der Breite (240) weiter
	assert verschiebeMitte(mitte, bs, "Hoch", False) == (1920, 945, True)          # ein Viertel der Höhe (135) nach oben
	assert verschiebeMitte(mitte, bs, "Links", True) == (480, 1080, True)          # Springen: Ansicht an den linken Rand
	assert verschiebeMitte(mitte, bs, "Runter", True) == (1920, 1890, True)
	links = (0, 810, 960, 1350)
	assert verschiebeMitte(links, bs, "Links", False) == (480, 1080, False)        # schon am Rand: bewegt sich nicht
	assert verschiebeMitte(links, bs, "Links", True)[2] is False and verschiebeMitte(links, bs, "Rechts", False)[2] is True   # Gegenprobe
	assert verschiebeMitte((-1920, 0, -960, 540), (-3840, 0, 0, 2160), "Links", False) == (-1680, 270, True)   # zweiter Bildschirm links (negative Koordinaten)
	assert verschiebeMitte((0, 0, 3840, 2160), bs, "Rechts", False) == (1920, 1080, False)   # Zoom 1: nichts zu verschieben
	assert any(t.aktion == "ende" and t.kennung == "kb:escape" for t in SCHICHT_TASTEN)
	assert any(t.kennung == "kb:f1" and t.aktion == "schichtHilfe" for t in SCHICHT_TASTEN) and any(t.kennung == "kb:h" for t in SCHICHT_TASTEN)
	kurz = schichtHilfeKurz()
	assert len(kurz.split()) * 4 < len(schichtHilfeText().split()) and "Noch einmal H" in kurz, "Kurzhilfe nicht kurz"
	assert all(any(t.aktion == a and t.inHilfe for t in SCHICHT_TASTEN) for a in SCHICHT_KERN) and "Strg+Eingabe: Lupe an oder aus" in kurz
	assert "Strg+N" not in kurz and "Alt+Pfeil" not in kurz  # Gegenprobe: Randtasten gehören nicht in die Kurzhilfe
	hilfe = schichtHilfeText()
	for a in AKTIONEN:
		assert any(t.aktion == a and t.inHilfe for t in SCHICHT_TASTEN), a  # jede Aktion hat eine Haupttaste in der Hilfe
	assert "Pfeil hoch" in hilfe and "Escape" in hilfe and "Ziffernblock Plus" not in hilfe
	assert schichtTaste(("kb(desktop):upArrow", "kb:upArrow")).aktion == "zoomHoeher"
	assert schichtTaste(["kb:Shift+C"]) is None and schichtTaste("kb:c").aktion == "naechsterFilter"
	assert schichtTaste(["kb:control+q"]) is None and schichtTaste(None) is None and schichtTaste([]) is None
	# Zoom <-> 1-fach mit Gedächtnis
	assert zoomUmschalten(4.0, 3.0) == (1.0, 4.0)  # vergrößert -> 1-fach, merkt 4
	assert zoomUmschalten(1.0, 4.0) == (4.0, 4.0)  # 1-fach -> zurück auf 4
	assert zoomUmschalten(1.0, 1.0) == (3.0, 3.0)  # nichts gemerkt -> Standard
	assert zoomUmschalten(1.0, "x") == (3.0, 3.0) and zoomUmschalten("x", 5.0) == (5.0, 5.0)
	assert zoomUmschalten(1.005, 2.0) == (2.0, 2.0) and zoomUmschalten(100.0, 3.0) == (1.0, 64.0)
	z, v = zoomUmschalten(2.5, 3.0)
	assert zoomUmschalten(z, v) == (2.5, 2.5)
	# Status
	# Etappe A
	_selbsttestEtappeA()
	assert statusText(True, 3.0, 0, 2, 0, False) == "NVZoom an, 3-fach, Farbfilter normal, Glättung Weich, Ansicht Vollbild, Lesezeile aus"
	assert "Glättung Scharf (empfohlen)" in statusText(True, 2.0, 1, 3, 1, True) and "Lesezeile an" in statusText(False, 2.0, 1, 3, 1, True)
	assert "Glättung Weich," in statusText(True, 2.0, 1, 3, 1, True, kantenscharf=False)
	assert statusText(False, 1.0, "x", "x", "x", False).startswith("NVZoom aus, 1-fach")
	assert "Ansicht Lupenfenster" in statusText(True, 3.0, 0, 2, 5, False) and "Ansicht Zeilenlupe" in statusText(True, 3.0, 0, 2, 6, False)
	# Das Add-on hat für jede Schicht-Aktion ein Skript, und die Konfiguration erlaubt alle Ansichten und Rad-Auswahlen
	import os
	pfad = os.path.join(os.path.dirname(os.path.abspath(__file__)), "__init__.py")
	if os.path.exists(pfad):
		with open(pfad, encoding="utf-8") as datei:
			quelle = datei.read()
		komfortPfad = os.path.join(os.path.dirname(pfad), "komfort.py")  # die Skripte der Welle 1B liegen im Mixin komfort.py
		if os.path.exists(komfortPfad):
			with open(komfortPfad, encoding="utf-8") as datei:
				quelle += datei.read()
		programmePfad = os.path.join(os.path.dirname(pfad), "programme.py")  # Welle 2B: Skript programmProfil
		if os.path.exists(programmePfad):
			with open(programmePfad, encoding="utf-8") as datei:
				quelle += datei.read()
		lesePfad = os.path.join(os.path.dirname(pfad), "lesewerkzeuge.py")  # die Skripte der Welle 2C (Lesewerkzeuge) liegen im Mixin lesewerkzeuge.py
		if os.path.exists(lesePfad):
			with open(lesePfad, encoding="utf-8") as datei:
				quelle += datei.read()
		einfrierPfad = os.path.join(os.path.dirname(pfad), "einfrieren.py")  # die Skripte der Welle 2A (Einfrieransichten) liegen im Mixin einfrieren.py
		if os.path.exists(einfrierPfad):
			with open(einfrierPfad, encoding="utf-8") as datei:
				quelle += datei.read()
		for mixin in ("kamera.py", "kihilfe.py"):  # Kamerafenster, KI-Hilfe
			with open(os.path.join(os.path.dirname(pfad), mixin), encoding="utf-8") as datei:
				quelle += datei.read()
		kontextPfad = os.path.join(os.path.dirname(pfad), "kontext.py")  # das Skript der Kontextansicht liegt im Mixin kontext.py
		if os.path.exists(kontextPfad):
			with open(kontextPfad, encoding="utf-8") as datei:
				quelle += datei.read()
		for aktion in AKTIONEN:
			assert f"def script_{aktion}(" in quelle, f"Skript fehlt: {aktion}"
		assert '"ansicht": "integer(min=0, max=6, default=0)"' in quelle and '"radZoom": "integer(min=0, max=3, default=0)"' in quelle
		assert f'"ansichtAnteil": "integer(min={ANSICHT_ANTEIL_MIN_ZEILE}, max={ANSICHT_ANTEIL_MAX}, default=50)"' in quelle
		assert '"teilung": "integer(min=0, max=4, default=0)"' in quelle and '"teilungAnteil": "integer(min=20, max=80, default=50)"' in quelle
		assert '"lokator": "integer(min=0, max=3, default=1)"' in quelle and '"lokatorBlinken": "boolean(default=False)"' in quelle
		assert f'"lokatorFarbe": "string(default=\\"{LOKATOR_FARBE_STANDARD}\\")"' in quelle


def _selbsttestEtappeA() -> None:
	# Filter
	# zweifarbig ruht: nicht in der Auswahl, ein gespeicherter Wert 3 gilt als normal, die Zahlen der Maschine bleiben (smart 4, Helligkeit 5)
	assert ZWEIFARBIG_FREIGEGEBEN is False and filterWerte(2) == (0, 1, 2, 4, 5, 6) and filterWerte(1) == (0, 1, 2, 4) and filterWerte(0) == (0, 1, 2)
	assert filterNamen(True) == ("normal", "invertiert", "grau", "smart invertiert") and filterNamen(False) == ("normal", "invertiert", "grau")
	assert filterNamen(2) == ("normal", "invertiert", "grau", "smart invertiert", "Helligkeit invertiert", "Gelb auf Schwarz") and filterNamen(9) == filterNamen(3) == filterNamen(2) + ("zwei Farben", "eingefärbt")
	# zwei Farben und eingefärbt (28.12.): jede Farbe ein Eintrag, Taste C nur die Filter
	assert farbWahl(2) == tuple(zip(filterWerte(2), filterNamen(2))) and len(farbWahl(3)) == 6 + 6 + 5 and len({n for _f, n in farbWahl(3)}) == 17
	for i, (f, n) in enumerate(farbWahl(3)):
		w = farbWahlWerte(i, 3)
		assert farbWahlIndex(w["filter"], w.get("farbpaar", "x"), w.get("einfaerbFarbe", "x"), 3) == i and w["filter"] == f and farbName(f, w.get("farbpaar"), w.get("einfaerbFarbe")) == n
	assert farbWahlWerte(99, 3) == farbWahlWerte("x", 3) == {"filter": 0} and farbWahlIndex(7, "Gelb auf Schwarz", "", 3) == 6 and farbWahlIndex(8, "", "?", 3) == 12 and farbWahlIndex(7, "", "", 2) == 5
	assert verlaufFarben(7, "Blau auf Gelb", "") == (0x0000CC, 0xFFEB3B) and verlaufFarben(8, "", "eingefärbt rosa") == (0, 0xFFBDD8) and verlaufFarben(6, "", "") is None and verlaufFarben(0, "", "") is None
	assert [naechsterFilter(w, 3) for w in (6, 7, 8)] == [7, 8, 0] and [filterMaschine(w) for w in (7, 8)] == [6, 6] and toenungZumFilter(7, "Sepia")[1] == 0.0 and smartUmschalten(8, 0) == (4, 8)
	assert ", Farbfilter Blau auf Gelb," in statusText(True, 2.0, 7, 3, 0, False, farbe="Blau auf Gelb")
	# Kontrast nach WCAG, wie der Verlauf rechnet: schwarze Schrift auf Weiß mindestens 9:1, graue (4,54:1 im Original) mindestens 3,8:1
	def _lum(c):
		return sum(k * (v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4) for k, v in zip((0.2126, 0.7152, 0.0722), c))
	for f, n in farbWahl(3)[6:]:
		s, g = ([((c >> b) & 255) / 255 for b in (16, 8, 0)] for c in verlaufFarben(f, n, n))
		for grau, soll in ((0.0, 9.0), (0x76 / 255, 3.8)):
			hell, dunkel = sorted((_lum(g), _lum([a + (e - a) * grau for a, e in zip(s, g)])), reverse=True)
			assert (hell + 0.05) / (dunkel + 0.05) >= soll, (n, grau, (hell + 0.05) / (dunkel + 0.05))
	assert FILTER_NAMEN[FILTER_HELLIGKEIT] == "Helligkeit invertiert"
	assert [filterBegrenze(w, 2) for w in (0, 3, 4, 5, 6, 7, -1, "x")] == [0, 0, 4, 5, 6, 6, 0, 0] and filterBegrenze(5, True) == 4 and filterBegrenze(5, False) == 2
	assert [filterWahlIndex(w, 2) for w in (0, 1, 2, 3, 4, 5, 6)] == [0, 1, 2, 0, 3, 4, 5] and [filterAusWahl(i, 2) for i in (0, 3, 4, 5, 9, "x")] == [0, 4, 5, 6, 0, 0]
	assert [naechsterFilter(w, 2) for w in range(7)] == [1, 2, 4, 1, 5, 6, 0] and naechsterFilter(5, True) == 0  # zweifarbig wird übersprungen
	assert [filterMaschine(w) for w in range(7)] == [0, 1, 2, 3, 4, 5, 1] and toenungZumFilter(6, "Sepia") == (GELB_AUF_SCHWARZ, 1.0)
	assert toenungZumFilter(1, "Sepia") == toenungWerte("Sepia") and toenungZumFilter(0, "aus")[1] == 0.0 and smartUmschalten(6, 0) == (4, 6)
	assert smartUmschalten(5, 0) == (4, 5) and smartUmschalten(4, 5) == (5, 5)  # Helligkeit invertiert wird gemerkt und zurückgeholt
	assert [filterBegrenze(w, True) for w in (0, 4, 5, -1, "x", None)] == [0, 4, 4, 0, 0, 0]
	assert [filterBegrenze(w, False) for w in (0, 3, 4, "x")] == [0, 0, 2, 0]  # alte DLL: höchstens grau
	assert [naechsterFilter(w, True) for w in (0, 1, 2, 3, 4)] == [1, 2, 4, 1, 0] and [naechsterFilter(w, False) for w in range(3)] == [1, 2, 0]
	assert naechsterFilter(4, False) == 0  # gespeichert smart, aber DLL alt: grau -> weiter ist normal
	assert FILTER_NAMEN[FILTER_SMART] == "smart invertiert"
	assert smartUmschalten(0, 0) == (4, 0) and smartUmschalten(3, 0) == (4, 0)  # an: Filter merken (ein ruhendes zweifarbig gilt als normal)
	assert smartUmschalten(4, 3) == (0, 0) and smartUmschalten(4, 0) == (0, 0)  # aus: zurück
	assert smartUmschalten(4, 4) == (0, 0) and smartUmschalten("x", "y") == (4, 0)
	z, v = smartUmschalten(2, 0)
	assert smartUmschalten(z, v) == (2, 2)  # an, aus: wieder derselbe Filter
	# Stufen
	assert STUFEN_PROZENT == (-50, -40, -30, -20, -10, 0, 10, 20, 30, 40, 50) and len(stufenNamen()) == 11
	assert [stufeProzent(w) for w in (0, 10, 14, 16, -50, 99, -99, "x", None, 25)] == [0, 10, 10, 20, -50, 50, -50, 0, 0, 20]
	assert stufenNamen()[stufeIndex(0)] == "0 % (unverändert)" and stufenNamen()[0] == "-50 %" and stufenNamen()[-1] == "+50 %"
	assert [stufeIndex(p) for p in STUFEN_PROZENT] == list(range(11))
	assert farbanpassungWerte(0, 0, 0) == (0.0, 1.0, 1.0)  # neutral
	assert farbanpassungWerte(50, 50, 50) == (0.5, 2.0, 2.0) and farbanpassungWerte(-50, -50, -50) == (-0.5, 0.5, 0.0)
	assert abs(kontrastWert(10) - 2 ** 0.2) < 1e-12 and kontrastWert("x") == 1.0 and helligkeitWert(30) == 0.3 and saettigungWert(-30) == 0.4
	for p in STUFEN_PROZENT:  # innerhalb dessen, was die Maschine annimmt
		assert -1.0 <= helligkeitWert(p) <= 1.0 and 0.25 <= kontrastWert(p) <= 4.0 and 0.0 <= saettigungWert(p) <= 2.0
	# Tönung
	assert toenungNamen()[0] == "aus" and len(set(toenungNamen())) == len(TOENUNGEN) and "Sepia" in toenungNamen()
	assert toenungWerte("aus")[1] == 0.0 and toenungWerte("gibt es nicht")[1] == 0.0 and toenungIndex("gibt es nicht") == 0
	assert all(0 <= f <= 0xFFFFFF and 0.0 <= s <= 1.0 for _n, f, s in TOENUNGEN) and all(s > 0 for _n, _f, s in TOENUNGEN[1:])
	assert toenungWerte("Sepia") == (0xE8C890, 0.6) and toenungIndex("Rot") == 5
	# Zeigerfarbe
	assert zeigerFarbeNamen()[0] == "Standard Weiß/Schwarz" and len(set(zeigerFarbeNamen())) == len(ZEIGER_FARBEN) == 7
	assert zeigerFarbeNamen()[1:] == ["Invertiert", "Gelb", "Grün", "Rot", "Magenta", "Cyan"]
	assert zeigerFarbeWerte("Standard Weiß/Schwarz") == (0xFFFFFFFF, 0xFFFFFFFF) and zeigerFarbeWerte("Rot") == (0xFF0000, 0xFF0000) and zeigerFarbeWerte("Rot/Weiß") == (0xFF0000, 0xFF0000) and zeigerFarbeWerte("Invertiert") == (ZEIGER_INVERTIERT, ZEIGER_INVERTIERT)
	assert zeigerFarbeWerte("gibt es nicht") == (0xFFFFFFFF, 0xFFFFFFFF) and zeigerFarbeIndex("gibt es nicht") == 0
	assert naechsteZeigerFarbe(ZEIGER_FARBEN[-1][0]) == ZEIGER_FARBEN[0][0] and naechsteZeigerFarbe("Gelb/Schwarz") == "Grün" and naechsteZeigerFarbe("Gelb") == "Grün"
	assert all(f in (0xFFFFFFFF, ZEIGER_INVERTIERT) or 0 <= f <= 0xFFFFFF for _n, f, _r in ZEIGER_FARBEN) and all(f == r for _n, f, r in ZEIGER_FARBEN), "einfarbig bis zum Rand"
	# Schreibmarke
	assert SCHREIBMARKE_ARTEN == ("aus", "Balken", "Keile", "Rahmen", "ein Keil", "Kreis")
	assert [schreibmarkeArt(w) for w in (0, 3, 9, -1, "x", None, "2")] == [0, 3, 5, 0, 0, 0, 2]
	assert [naechsteSchreibmarke(a) for a in range(6)] == [1, 2, 3, 4, 5, 0]
	assert schreibmarkeFarbeNamen()[0] == "Rot" and len(set(schreibmarkeFarbeNamen())) == len(SCHREIBMARKE_FARBEN)
	assert schreibmarkeFarbeWert("Rot") == 0xFF2020 and schreibmarkeFarbeWert("gibt es nicht") == 0xFF2020 and schreibmarkeFarbeWert("Gelb") == 0xFFFF00
	assert all(0 <= w <= 0xFFFFFF for _n, w in SCHREIBMARKE_FARBEN) and len({w for _n, w in SCHREIBMARKE_FARBEN}) == len(SCHREIBMARKE_FARBEN)
	assert schreibmarkeDickeNamen() == ["dünn", "mittel", "dick", "sehr dick"] and schreibmarkeDickeWert("mittel") == 10.0
	assert schreibmarkeDickeWert("gibt es nicht") == 10.0 and schreibmarkeDickeWert("sehr dick") == 28.0 and schreibmarkeDickeWert("dünn") == 4.0
	assert all(1 <= w <= 64 for _n, w in SCHREIBMARKE_DICKEN) and [w for _n, w in SCHREIBMARKE_DICKEN] == sorted(w for _n, w in SCHREIBMARKE_DICKEN)
	assert schreibmarkenRechteck((100, 200, 2, 20)) == (100, 200, 102, 220)
	assert schreibmarkenRechteck((100, 200, 0, 20)) == (100, 200, 101, 220)  # Schreibmarke ohne Breite: Mindestbreite 1
	assert schreibmarkenRechteck((-50, 10, 1, 16)) == (-50, 10, -49, 26)  # Bildschirm links vom Hauptbildschirm
	assert schreibmarkenRechteck(None) is None and schreibmarkenRechteck(()) is None and schreibmarkenRechteck(("a", 0, 1, 1)) is None
	assert schreibmarkenRechteck((100, 200, 2, 0)) is None and schreibmarkenRechteck((100, 200, 2, -5)) is None  # flach
	assert schreibmarkenRechteck((100, 200, -3, 20)) is None  # negative Breite
	assert schreibmarkenRechteck((0, 0, 1, 401)) is None and schreibmarkenRechteck((0, 0, 1, 400)) == (0, 0, 1, 400)  # ganzes Textfeld ist keine Schreibmarke
	assert schreibmarkeAusPunkt((100, 200), 18) == (100, 200, 101, 218) and schreibmarkeAusPunkt((100, 200), 0) is None
	assert schreibmarkeAusPunkt(None, 18) is None and schreibmarkeAusPunkt((1, 2), "x") is None


# --- Schrift neu zeichnen (xFont-Prinzip über NVDA) ---
# NVDA kennt Text, Schriftart, Größe, Stil, Farbe und Lage der Zeichen. Das Add-on sammelt daraus "Läufe" (ein Stück Text gleicher Formatierung auf
# einer Zeile) und schickt sie an die Maschine, die den Text in der Vergrößerung mit DirectWrite neu zeichnet (lm_setzeTextNeu in lupenmaschine.h).
# Hier steht die reine Logik ohne NVDA-Importe: Zerlegen der Felder in Läufe, Punkt -> Pixel, Ausschnitt-Filter, Änderungserkennung, Zeitbudget.

TEXT_NEU_ZOOM_MIN = 2.0  # unter 2-fach wird nicht neu gezeichnet (und nicht gesammelt)
TEXT_NEU_ABSTAND_S = 0.2  # höchstens alle 200 ms ein neues Sammeln beginnen
TEXT_NEU_RUHE_S = 0.08  # (16.11.: 0,12 -> 0,08, das Nachschärfen kam spät) nach einer Änderung (Ausschnitt, Bildschirm) so lange warten, bevor neu gelesen wird
TEXT_NEU_VERALTET_SPAETESTENS_S = 0.4  # (16.11.: 1,0 -> 0,4) veraltete Läufe: spätestens so lange nach dem letzten Lesen neu lesen, auch wenn der Bildschirm nie ruht (Animation, auch verdeckt)
TEXT_NEU_BUDGET_S = 0.03  # höchstens so lange je Timer-Takt sammeln (danach macht der nächste Takt weiter): NVDA darf nie hängen
TEXT_NEU_ZEILEN_MAX = 60  # höchstens so viele Zeilen je Richtung
TEXT_NEU_ZEILEN_MIN = 6
TEXT_NEU_LAEUFE_MAX = 300  # die Maschine nimmt höchstens 400
TEXT_NEU_RAND = 0.25  # der Ausschnitt wird beim Sammeln um diesen Anteil je Seite erweitert (die Ansicht wandert, bis neu gelesen ist)
TEXT_NEU_FEHLER_PAUSE_S = 2.0  # nach einem Fehler beim Sammeln so lange nichts versuchen
TEXT_NEU_MIN_PIXEL = 5.0  # kleinere / größere Schrift (in Pixeln, em) zeichnet die Maschine nicht neu
TEXT_NEU_MAX_PIXEL = 300.0
TEXT_NEU_ZEILENHOEHE_MAX = 400  # höhere "Zeilen" sind keine (z. B. ein ganzer Absatz als Rechteck)
# Lage einer Zeile zur Ansicht
ZEILE_UEBER, ZEILE_SICHTBAR, ZEILE_UNTER, ZEILE_NEBEN = -1, 0, 1, 2


class Formatierung(NamedTuple):
	art: str  # Schriftart ("" = unbekannt)
	punkt: float | None  # Größe in Punkt (None = unbekannt)
	fett: bool
	kursiv: bool
	farbe: int | None  # 0xRRGGBB oder None (automatisch, unbekannt)
	unbrauchbar: bool  # unterstrichen, durchgestrichen, hoch-/tiefgestellt: die Maschine kann das nicht zeichnen, der Lauf bleibt Pixelbild


class LaufStueck(NamedTuple):
	text: str  # ohne führende und folgende Leerzeichen
	anfang: int  # Zeichen-Index in der Zeile (ohne die abgeschnittenen Leerzeichen)
	ende: int  # exklusiv
	format: Formatierung


class TextLauf(NamedTuple):
	"""Ein Lauf für die Maschine (siehe LmTextLauf in lupenmaschine.h): Rechteck in Desktop-Pixeln, Schrift, Farbe, Text."""

	x: int
	y: int
	breite: int
	hoehe: int
	grundlinie: int  # 0 = unbekannt
	schriftPx: float
	gewicht: int
	kursiv: int
	farbe: int  # 0xFFFFFFFF = aus den Pixeln bestimmen
	grund: int  # 0xFFFFFFFF = aus den Pixeln abtasten
	schriftart: str
	text: str


def schriftGroesseAusFeld(wert) -> float | None:
	"""Größe in Punkt aus dem NVDA-Feld "font-size": "10.5 pt", "10,5pt", 12, 12.0. Pixel ("16px") werden mit 0,75 in Punkt umgerechnet. None, wenn unbrauchbar."""
	if isinstance(wert, bool):
		return None
	if isinstance(wert, (int, float)):
		zahl, einheit = float(wert), "pt"
	elif isinstance(wert, str):
		t = wert.strip().lower().replace(",", ".")
		i = 0
		while i < len(t) and (t[i].isdigit() or t[i] == "."):
			i += 1
		if i == 0:
			return None
		try:
			zahl = float(t[:i])
		except ValueError:
			return None
		einheit = t[i:].strip()
	else:
		return None
	if einheit in ("", "pt", "punkt", "points", "point"):
		pass
	elif einheit == "px":
		zahl *= 0.75
	else:
		return None
	return zahl if 0.5 <= zahl <= 1000 else None


def punktNachPixel(punkt: float, dpi: int) -> float:
	"""Punkt (1/72 Zoll) -> Pixel bei dieser DPI (96 bei 100 %, 192 bei 200 % Skalierung)."""
	return float(punkt) * float(dpi) / 72.0


def farbeAusFeld(wert) -> int | None:
	"""0xRRGGBB aus einem NVDA-Farbwert (colors.RGB mit red/green/blue, Tupel, ganze Zahl). "Automatisch" (colors.DefaultColor) und Unbrauchbares: None."""
	if wert is None or isinstance(wert, bool):
		return None
	if isinstance(wert, int):
		return wert & 0xFFFFFF if 0 <= wert <= 0xFFFFFF else None
	try:
		if all(hasattr(wert, a) for a in ("red", "green", "blue")):
			r, g, b = int(wert.red), int(wert.green), int(wert.blue)
		elif isinstance(wert, (tuple, list)) and len(wert) == 3:
			r, g, b = (int(w) for w in wert)
		else:
			return None
	except (TypeError, ValueError):
		return None
	if not all(0 <= w <= 255 for w in (r, g, b)):
		return None
	return (r << 16) | (g << 8) | b


_CSS_GATTUNGEN = {"sans-serif": "Arial", "serif": "Times New Roman", "monospace": "Consolas", "system-ui": "Segoe UI", "-apple-system": "Segoe UI",
	"blinkmacsystemfont": "Segoe UI", "ui-sans-serif": "Segoe UI", "ui-serif": "Times New Roman", "ui-monospace": "Consolas", "cursive": "Comic Sans MS"}


def schriftartAusFamilie(wert) -> str:
	"""Schriftart aus einer CSS-Schriftliste, wie Browser sie melden ("font-family": '"Segoe UI", Arial, sans-serif'): der erste Name, Gattungsnamen
	(sans-serif, serif, monospace, system-ui) werden zu einer Windows-Schrift. "" wenn nichts Brauchbares darin steht."""
	if not isinstance(wert, str):
		return ""
	for teil in wert.split(","):
		name = teil.strip().strip("'\"").strip()
		if not name:
			continue
		return _CSS_GATTUNGEN.get(name.lower(), name)
	return ""


def formatAusFeld(feld) -> Formatierung:
	"""Aus einem NVDA-Formatfeld (dict-ähnlich: "font-name", "font-size", "bold", "italic", "color", "underline", "strikethrough", "text-position")."""

	def holen(schluessel, standard=None):
		try:
			return feld.get(schluessel, standard)
		except AttributeError:
			return standard

	art = holen("font-name", "")
	art = art.strip() if isinstance(art, str) else ""
	if not art:  # Browser (Chrome, Edge, Firefox im Lesemodus) melden "font-family" als CSS-Liste
		art = schriftartAusFamilie(holen("font-family", ""))
	lage = holen("text-position", "")
	hochTief = isinstance(lage, str) and lage.strip().lower() not in ("", "baseline")
	unbrauchbar = bool(holen("underline", False)) or bool(holen("strikethrough", False)) or hochTief or bool(holen("hidden", False))
	return Formatierung(
		art=art,
		punkt=schriftGroesseAusFeld(holen("font-size")),
		fett=bool(holen("bold", False)),
		kursiv=bool(holen("italic", False)),
		farbe=farbeAusFeld(holen("color")),
		unbrauchbar=unbrauchbar,
	)


def felderZuElementen(felder) -> list:
	"""Macht aus dem Ergebnis von getTextWithFields (Strings und FieldCommand-Objekte) eine einfache Liste: Strings und ("format", dict).
	Alle anderen Befehle (controlStart, controlEnd) fallen weg. Funktioniert mit Objekten, die .command und .field haben."""
	aus = []
	for e in felder or ():
		if isinstance(e, str):
			aus.append(e)
		elif getattr(e, "command", None) == "formatChange":
			try:
				aus.append(("format", dict(e.field)))
			except (TypeError, ValueError):
				aus.append(("format", {}))
	return aus


def zerlegeZeile(elemente) -> list[LaufStueck]:
	"""Zerlegt eine Zeile (Liste aus Strings und ("format", dict)) in Läufe gleicher Formatierung. Tabulator -> Leerzeichen, Zeilenende und
	Leerzeichen am Rand weg (die Rechtecke gelten nur dem sichtbaren Text), mitten im Text liegende Zeilenumbrüche trennen Läufe."""
	teile: list[tuple[str, int, Formatierung]] = []  # (Text, Anfang in der Zeile, Formatierung)
	aktuell = Formatierung("", None, False, False, None, True)
	pos = 0
	for e in elemente:
		if isinstance(e, str):
			if e:
				teile.append((e, pos, aktuell))
				pos += len(e)
		elif isinstance(e, (tuple, list)) and len(e) == 2 and e[0] == "format":
			aktuell = formatAusFeld(e[1])
	# gleiche Formatierung nebeneinander zusammenfassen
	zusammen: list[list] = []
	for text, anfang, fmt in teile:
		if zusammen and zusammen[-1][2] == fmt and zusammen[-1][1] + len(zusammen[-1][0]) == anfang:
			zusammen[-1][0] += text
		else:
			zusammen.append([text, anfang, fmt])
	ergebnis: list[LaufStueck] = []
	for text, anfang, fmt in zusammen:
		text = text.replace("\t", " ").replace("\xa0", " ")
		# an Zeilenumbrüchen trennen (nur Ende der Zeile üblich)
		start = 0
		for i in range(len(text) + 1):
			if i == len(text) or text[i] in "\r\n\x0b\x0c\x00":
				stueck = text[start:i]
				kopf = len(stueck) - len(stueck.lstrip(" "))
				rumpf = stueck.strip(" ")
				if rumpf:
					ergebnis.append(LaufStueck(rumpf, anfang + start + kopf, anfang + start + kopf + len(rumpf), fmt))
				start = i + 1
	return ergebnis


def teileStueck(stueck: LaufStueck, grenzen) -> list[LaufStueck]:
	"""Teilt ein Stück an Zeichen-Indizes der Zeile (grenzen: aufsteigend, jeweils der erste Index der nächsten Bildschirmzeile). Leerzeichen an den
	Teilstücken fallen weg (wie in zerlegeZeile), leere Teile auch. Gedacht für Browser: dort enthält eine "Zeile" von NVDA oft mehrere umbrochene Bildschirmzeilen."""
	punkte = [stueck.anfang] + [g for g in grenzen if stueck.anfang < g < stueck.ende] + [stueck.ende]
	ergebnis: list[LaufStueck] = []
	for a, e in zip(punkte, punkte[1:]):
		teil = stueck.text[a - stueck.anfang : e - stueck.anfang]
		kopf = len(teil) - len(teil.lstrip(" "))
		rumpf = teil.strip(" ")
		if rumpf:
			ergebnis.append(LaufStueck(rumpf, a + kopf, a + kopf + len(rumpf), stueck.format))
	return ergebnis


def rechteckVereinigung(rects) -> tuple[int, int, int, int] | None:
	"""Vereinigung der Rechtecke (links, oben, rechts, unten). Akzeptiert Objekte mit left/top/width/height (NVDA RectLTWH) und Tupel (links, oben, breite, hoehe).
	None bei leerer Liste, unbrauchbaren Werten oder Rechtecken, die auf verschiedenen Zeilen liegen (Umbruch: ein Lauf hat dann kein eindeutiges Rechteck)."""
	boxen = []
	for r in rects or ():
		try:
			if all(hasattr(r, a) for a in ("left", "top", "width", "height")):
				l, o, b, h = int(r.left), int(r.top), int(r.width), int(r.height)
			else:
				l, o, b, h = (int(w) for w in r)
		except (TypeError, ValueError):
			return None
		if b <= 0 or h <= 0:
			continue
		boxen.append((l, o, l + b, o + h))
	if not boxen:
		return None
	l = min(b[0] for b in boxen)
	o = min(b[1] for b in boxen)
	r = max(b[2] for b in boxen)
	u = max(b[3] for b in boxen)
	hoechste = max(b[3] - b[1] for b in boxen)
	if u - o > hoechste * 1.5:  # mehrere Zeilen
		return None
	return (l, o, r, u)


def lageZurAnsicht(box, ausschnitt) -> int:
	"""Wo liegt eine Zeile (links, oben, rechts, unten) zur Ansicht (links, oben, rechts, unten, Desktop-Pixel)?
	ZEILE_UEBER: ganz darüber, ZEILE_UNTER: ganz darunter, ZEILE_SICHTBAR: berührt die Ansicht, ZEILE_NEBEN: auf Höhe der Ansicht, aber ganz links oder rechts davon."""
	if not box or not ausschnitt:
		return ZEILE_NEBEN
	if box[3] <= ausschnitt[1]:
		return ZEILE_UEBER
	if box[1] >= ausschnitt[3]:
		return ZEILE_UNTER
	if box[2] <= ausschnitt[0] or box[0] >= ausschnitt[2]:
		return ZEILE_NEBEN
	return ZEILE_SICHTBAR


def erweiterterAusschnitt(ausschnitt, anteil: float = TEXT_NEU_RAND) -> tuple[int, int, int, int] | None:
	"""Der Ausschnitt der Maschine, an jeder Seite um einen Anteil vergrößert. None bei unbrauchbarem Ausschnitt (leer)."""
	try:
		l, o, r, u = (int(w) for w in ausschnitt)
	except (TypeError, ValueError):
		return None
	if r <= l or u <= o:
		return None
	dx, dy = int((r - l) * anteil), int((u - o) * anteil)
	return (l - dx, o - dy, r + dx, u + dy)


def schriftPixel(fmt: Formatierung, dpi: int, zeilenHoehe: int) -> float | None:
	"""Schriftgröße in Pixeln (em): aus der Punktgröße und der DPI des Fensters. Fehlt die Punktgröße, aus der Zeilenhöhe geschätzt (Höhe / 1,2; die Maschine
	prüft danach die Breite und zeichnet nur, wenn es passt). None, wenn nichts verlässlich ist."""
	if fmt.punkt is not None and dpi > 0:
		px = punktNachPixel(fmt.punkt, dpi)
	elif zeilenHoehe > 0:
		px = zeilenHoehe / 1.2
	else:
		return None
	# Gegenprobe gegen die Zeilenhöhe: eine Schrift von 100 Pixeln in einer 15 Pixel hohen Zeile ist falsch (falsche DPI, andere Einheit)
	if zeilenHoehe > 0 and not (0.7 * px <= zeilenHoehe <= 4.0 * px):
		return None
	return px if TEXT_NEU_MIN_PIXEL <= px <= TEXT_NEU_MAX_PIXEL else None


_RTL_BEREICHE = ((0x0590, 0x08FF), (0xFB1D, 0xFDFF), (0xFE70, 0xFEFF))


def hatRechtsNachLinks(text: str) -> bool:
	return any(lo <= ord(z) <= hi for z in text for lo, hi in _RTL_BEREICHE)


def nebenFenster(mitte, orte):
	"""Zweites Programm in der Ansicht: orte = (Fenster, UIA) an den Rändern. Nur, was an mindestens zwei Stellen liegt (keine Taskleiste, kein schmaler Streifen)."""
	zahl: dict = {}
	for o in orte:
		if o[0] and o[0] != mitte[0]:
			zahl[o] = zahl.get(o, 0) + 1
	beste = max(zahl, key=lambda o: zahl[o], default=None)
	return beste if beste is not None and zahl[beste] >= 2 else None


def laeufeVerbinden(laeufe) -> list:
	"""Kurze Stücke, die der Browser getrennt meldet, obwohl sie ohne Lücke nebeneinander stehen und gleich aussehen (Fußnote "[" "1" "]"), zu einem Lauf verbinden:
	einzeln sind sie zu schmal, um sie sicher zu erkennen, und blieben Pixelbild (28.12.2026)."""
	aus: list = []
	for l in sorted(laeufe, key=lambda l: (l.y, l.x)):
		v = aus[-1] if aus else None
		if (v is not None and -1 <= v.x + v.breite - l.x <= 2 and min(len(v.text), len(l.text)) <= 3 and l.x > v.x
				and (v.y, v.hoehe, v.grundlinie, v.schriftPx, v.gewicht, v.kursiv, v.farbe, v.grund, v.schriftart) == (l.y, l.hoehe, l.grundlinie, l.schriftPx, l.gewicht, l.kursiv, l.farbe, l.grund, l.schriftart)):
			aus[-1] = v._replace(breite=l.x + l.breite - v.x, text=v.text + l.text)
		else:
			aus.append(l)
	return aus


def laufAusStueck(stueck: LaufStueck, rechteck, dpi: int) -> TextLauf | None:
	"""Baut den Lauf für die Maschine aus einem Stück, dem Rechteck (links, oben, rechts, unten; Desktop-Pixel) und der DPI. None, wenn etwas nicht verlässlich ist
	(Schriftart oder Größe unbekannt, Rechteck unbrauchbar, Schrift nicht zeichenbar, Text von rechts nach links)."""
	f = stueck.format
	if f.unbrauchbar or not f.art or not stueck.text or not rechteck:
		return None
	l, o, r, u = rechteck
	b, h = r - l, u - o
	if b <= 0 or h <= 0 or h > TEXT_NEU_ZEILENHOEHE_MAX:
		return None
	if hatRechtsNachLinks(stueck.text):
		return None
	px = schriftPixel(f, dpi, h)
	if px is None:
		return None
	return TextLauf(
		x=int(l), y=int(o), breite=int(b), hoehe=int(h), grundlinie=0, schriftPx=float(px), gewicht=700 if f.fett else 400,
		kursiv=1 if f.kursiv else 0, farbe=0xFFFFFFFF if f.farbe is None else int(f.farbe) & 0xFFFFFF, grund=0xFFFFFFFF,
		schriftart=f.art, text=stueck.text,
	)


def begrenzeLaeufe(laeufe, ausschnitt, maximum: int = TEXT_NEU_LAEUFE_MAX) -> list[TextLauf]:
	"""Höchstens `maximum` Läufe; wenn mehr da sind, bleiben die der Ansichtsmitte nächsten. Reihenfolge bleibt wie sie war."""
	laeufe = list(laeufe)
	if len(laeufe) <= maximum:
		return laeufe
	if not ausschnitt:
		return laeufe[:maximum]
	mx, my = (ausschnitt[0] + ausschnitt[2]) / 2, (ausschnitt[1] + ausschnitt[3]) / 2
	rang = sorted(range(len(laeufe)), key=lambda i: abs(laeufe[i].x + laeufe[i].breite / 2 - mx) + abs(laeufe[i].y + laeufe[i].hoehe / 2 - my))
	behalten = set(rang[:maximum])
	return [laeufe[i] for i in range(len(laeufe)) if i in behalten]


def laeufeGeaendert(neu, alt) -> bool:
	"""True, wenn sich die Liste der Läufe gegenüber der zuletzt geschickten geändert hat (alt None: noch nichts geschickt)."""
	if alt is None:
		return True
	return tuple(neu) != tuple(alt)


def naechstesZeilenLimit(aktuell: int, dauerS: float) -> int:
	"""Zeitbudget: dauert ein Sammeln viel länger als das Budget je Takt, weniger Zeilen; ist es flott, wieder mehr."""
	try:
		aktuell = int(aktuell)
	except (TypeError, ValueError):
		aktuell = TEXT_NEU_ZEILEN_MAX
	if dauerS > TEXT_NEU_BUDGET_S * 8:
		aktuell = aktuell // 2
	elif dauerS < TEXT_NEU_BUDGET_S * 3:
		aktuell += 4
	return max(TEXT_NEU_ZEILEN_MIN, min(TEXT_NEU_ZEILEN_MAX, aktuell))


def ausserhalbGelesen(ausschnitt, gelesen) -> bool:
	"""Ragt die Ansicht aus dem Bereich, der beim letzten Sammeln gelesen wurde (der um TEXT_NEU_RAND erweiterte Ausschnitt von damals)? False ohne Angaben."""
	if not ausschnitt or not gelesen:
		return False
	g = erweiterterAusschnitt(gelesen)
	if g is None:
		return False
	try:
		l, o, r, u = (int(w) for w in ausschnitt)
	except (TypeError, ValueError):
		return False
	return l < g[0] or o < g[1] or r > g[2] or u > g[3]


def textWissenNoetig(kann: bool, filter_: int) -> bool:
	"""Sollen die Textläufe auch bei ausgeschaltetem Neuzeichnen gesammelt werden (nur sammeln, nicht zeichnen)? Nur wenn die DLL es kann und der Filter zweifarbig
	läuft: dort trennt das Wissen aus NVDA (Schrift- und Grundfarbe, Rechteck) das Innere dicker Striche von Flächen (Sprenkel in großer fetter Schrift)."""
	return ZWEIFARBIG_FREIGEGEBEN and bool(kann) and int(filter_) == FILTER_ZWEIFARBIG


def textNeuSammelnNoetig(jetzt: float, letzterStart: float, pause: float, erstes: bool, draengt: bool, ausschnittNeu: bool, ausschnittRuhe: bool,
	veraltet: bool, bildRuhe: bool, ausserhalb: bool = False) -> bool:
	"""Soll ein neues Sammeln beginnen? Reine Entscheidung (Takt: höchstens alle TEXT_NEU_ABSTAND_S, bei Ereignissen von NVDA - Fokus, Schreibmarke - nach der halben Zeit).
	erstes: noch nie gesammelt; draengt: Fokus-/Schreibmarken-Ereignis; ausschnittNeu: die Ansicht ist woanders als beim letzten Sammeln, ausschnittRuhe: sie steht seit
	TEXT_NEU_RUHE_S still; veraltet: die Maschine meldet veraltete Läufe, bildRuhe: der Bildschirm war TEXT_NEU_RUHE_S lang unverändert;
	ausserhalb: die Ansicht ragt aus dem zuletzt gelesenen (erweiterten) Bereich - dann ohne auf Ruhe zu warten (16.11.: beim Schwenken blieb der Text sonst unscharf)."""
	if jetzt < pause:
		return False
	abstand = TEXT_NEU_ABSTAND_S / 2 if draengt else TEXT_NEU_ABSTAND_S
	if jetzt - letzterStart < abstand:
		return False
	if erstes:
		return True
	if draengt:
		return True
	if ausschnittNeu and (ausschnittRuhe or ausserhalb):
		return True
	if veraltet and (bildRuhe or jetzt - letzterStart >= TEXT_NEU_VERALTET_SPAETESTENS_S):
		return True
	return False


def _selbsttestTextNeu() -> None:
	import math

	class Farbe:  # wie NVDA colors.RGB
		def __init__(self, r, g, b):
			self.red, self.green, self.blue = r, g, b

	class Rechteck:  # wie NVDA RectLTWH
		def __init__(self, l, o, b, h):
			self.left, self.top, self.width, self.height = l, o, b, h

	class Befehl:  # wie textInfos.FieldCommand
		def __init__(self, command, field):
			self.command, self.field = command, field

	# Größe und Umrechnung
	assert schriftGroesseAusFeld("10.5 pt") == 10.5 and schriftGroesseAusFeld("10,5pt") == 10.5 and schriftGroesseAusFeld(12) == 12.0
	assert schriftGroesseAusFeld("16px") == 12.0 and schriftGroesseAusFeld("abc") is None and schriftGroesseAusFeld(None) is None
	assert schriftGroesseAusFeld("12 Punkt") == 12.0  # NVDA auf Deutsch (Chrome-Puffer)
	assert schriftartAusFamilie('"Segoe UI", Arial, sans-serif') == "Segoe UI" and schriftartAusFamilie("sans-serif") == "Arial" and schriftartAusFamilie(" , monospace") == "Consolas"
	assert schriftartAusFamilie("") == "" and schriftartAusFamilie(None) == ""
	assert formatAusFeld({"font-family": "Arial", "font-size": "12 Punkt", "bold": True}).art == "Arial" and formatAusFeld({"font-name": "Calibri", "font-family": "Arial"}).art == "Calibri"
	assert schriftGroesseAusFeld("0 pt") is None and schriftGroesseAusFeld("5000 pt") is None and schriftGroesseAusFeld(True) is None and schriftGroesseAusFeld("12 cm") is None
	assert punktNachPixel(12, 96) == 16.0 and math.isclose(punktNachPixel(11, 192), 29.3333333, rel_tol=1e-6) and punktNachPixel(12, 0) == 0.0
	# Farbe
	assert farbeAusFeld(Farbe(255, 128, 0)) == 0xFF8000 and farbeAusFeld((1, 2, 3)) == 0x010203 and farbeAusFeld(0x123456) == 0x123456
	assert farbeAusFeld(None) is None and farbeAusFeld(object()) is None and farbeAusFeld(Farbe(300, 0, 0)) is None and farbeAusFeld((1, 2)) is None and farbeAusFeld(-1) is None
	assert farbeAusFeld(Farbe("a", 0, 0)) is None
	# Formatfeld
	f = formatAusFeld({"font-name": "Segoe UI", "font-size": "11 pt", "bold": True, "color": Farbe(0, 0, 255)})
	assert f == Formatierung("Segoe UI", 11.0, True, False, 0x0000FF, False)
	assert nebenFenster((5, True), [(5, True)] * 5 + [(7, False)] * 3) == (7, False) and nebenFenster((5, True), [(5, True)] * 7 + [(7, False)]) is None is nebenFenster((5, True), [(0, False)] * 8)
	_l = lambda x, b, t, **k: TextLauf(**{**dict(x=x, y=5, breite=b, hoehe=20, grundlinie=0, schriftPx=20.0, gewicht=400, kursiv=0, farbe=1, grund=2, schriftart="Arial", text=t), **k})
	assert [(l.x, l.breite, l.text) for l in laeufeVerbinden([_l(12, 7, "]"), _l(0, 7, "["), _l(5, 7, "1"), _l(30, 9, "a")])] == [(0, 19, "[1]"), (30, 9, "a")]
	assert len(laeufeVerbinden([_l(0, 7, "["), _l(7, 6, "1", farbe=9)])) == 2 == len(laeufeVerbinden([_l(0, 40, "lang"), _l(40, 40, "Wort")]))  # andere Farbe, lange Stücke: bleiben
	assert formatAusFeld({"font-name": "Arial", "underline": True}).unbrauchbar and formatAusFeld({"font-name": "Arial", "strikethrough": True}).unbrauchbar
	assert formatAusFeld({"font-name": "Arial", "text-position": "super"}).unbrauchbar and not formatAusFeld({"font-name": "Arial", "text-position": "baseline"}).unbrauchbar
	assert formatAusFeld({}).art == "" and formatAusFeld(None).art == "" and formatAusFeld({"font-name": 5}).art == ""
	# Zerlegen: "Hallo " fett + "Welt" normal, mit Rand und Zeilenende
	fett = ("format", {"font-name": "Segoe UI", "font-size": "11 pt", "bold": True})
	norm = ("format", {"font-name": "Segoe UI", "font-size": "11 pt"})
	st = zerlegeZeile([fett, "  Hallo ", norm, "Welt\r\n"])
	assert [(s.text, s.anfang, s.ende, s.format.fett) for s in st] == [("Hallo", 2, 7, True), ("Welt", 8, 12, False)], st
	st = zerlegeZeile([norm, "Ein ", "Satz", ("format", {"font-name": "Segoe UI", "font-size": "11 pt"}), " ohne Wechsel"])
	assert [(s.text, s.anfang, s.ende) for s in st] == [("Ein Satz ohne Wechsel", 0, 21)], st  # gleiche Formatierung: ein Lauf
	st = zerlegeZeile([norm, "a\tb", "\n", "zweite"])  # Tabulator -> Leerzeichen, Umbruch trennt
	assert [(s.text, s.anfang) for s in st] == [("a b", 0), ("zweite", 4)], st
	# Umbrochene Bildschirmzeilen (Firefox/Edge): Stück an Indizes teilen, Leerzeichen am Rand weg
	_st = LaufStueck("Die Lupe zeichnet damit nichts", 4, 34, norm)
	_tl = teileStueck(_st, [13, 22])
	assert [x.text for x in _tl] == ["Die Lupe", "zeichnet", "damit nichts"], [x.text for x in _tl]
	assert [(x.anfang, x.ende) for x in _tl] == [(4, 12), (13, 21), (22, 34)], [(x.anfang, x.ende) for x in _tl]
	assert teileStueck(_st, []) == [_st] and teileStueck(_st, [4, 34, 99]) == [_st]  # Grenzen am Rand oder außerhalb ändern nichts
	assert zerlegeZeile([]) == [] and zerlegeZeile([norm, "   ", "\n"]) == [] and zerlegeZeile(["ohne Format"])[0].format.art == ""
	assert zerlegeZeile([norm, ("controlStart", {}), "x"])[0].text == "x"  # unbekannte Elemente ignoriert
	# felderZuElementen mit FieldCommand-Attrappen
	felder = [Befehl("controlStart", {"role": 1}), Befehl("formatChange", {"font-name": "Arial"}), "Text", Befehl("controlEnd", None)]
	el = felderZuElementen(felder)
	assert el == [("format", {"font-name": "Arial"}), "Text"], el
	assert felderZuElementen(None) == [] and felderZuElementen(["a", Befehl("formatChange", 5)])[1] == ("format", {})
	# Rechtecke
	assert rechteckVereinigung([Rechteck(100, 200, 50, 20), Rechteck(150, 200, 30, 20)]) == (100, 200, 180, 220)
	assert rechteckVereinigung([(100, 200, 50, 20)]) == (100, 200, 150, 220) and rechteckVereinigung([]) is None and rechteckVereinigung(None) is None
	assert rechteckVereinigung([Rechteck(0, 0, 0, 10)]) is None and rechteckVereinigung([("a", 0, 1, 1)]) is None
	assert rechteckVereinigung([Rechteck(100, 200, 50, 20), Rechteck(100, 240, 50, 20)]) is None  # zwei Zeilen
	# Lage zur Ansicht
	ans = (1000, 500, 1400, 800)
	assert lageZurAnsicht((1100, 100, 1300, 120), ans) == ZEILE_UEBER and lageZurAnsicht((1100, 900, 1300, 920), ans) == ZEILE_UNTER
	assert lageZurAnsicht((1100, 600, 1300, 620), ans) == ZEILE_SICHTBAR and lageZurAnsicht((100, 600, 300, 620), ans) == ZEILE_NEBEN
	assert lageZurAnsicht((1100, 490, 1300, 500), ans) == ZEILE_UEBER and lageZurAnsicht((1100, 799, 1300, 810), ans) == ZEILE_SICHTBAR  # Grenze: unten ausgeschlossen
	assert lageZurAnsicht(None, ans) == ZEILE_NEBEN and lageZurAnsicht((1, 2, 3, 4), None) == ZEILE_NEBEN
	assert erweiterterAusschnitt(ans) == (900, 425, 1500, 875) and erweiterterAusschnitt((5, 5, 5, 10)) is None and erweiterterAusschnitt(None) is None
	# Schriftgröße in Pixeln: Punkt mit DPI; Schätzung aus der Zeilenhöhe; Gegenprobe gegen die Höhe
	arial = Formatierung("Arial", 11.0, False, False, None, False)
	assert math.isclose(schriftPixel(arial, 192, 40), 29.3333, rel_tol=1e-3) and math.isclose(schriftPixel(arial, 96, 20), 14.6667, rel_tol=1e-3)
	assert schriftPixel(arial, 96, 1000) is None and schriftPixel(arial, 96, 5) is None  # Zeilenhöhe passt nicht zur Schrift
	# Skalierung 125 % (120 DPI) und 150 % (144 DPI) wie 100/200 %: 11 pt = 18,33 / 22 px; 9 pt = 15 / 18 px (Runde 35)
	neun = Formatierung("Segoe UI", 9.0, False, False, None, False)
	assert math.isclose(schriftPixel(arial, 120, 25), 18.3333, rel_tol=1e-3) and math.isclose(schriftPixel(arial, 144, 30), 22.0, rel_tol=1e-3)
	assert math.isclose(schriftPixel(neun, 120, 20), 15.0) and math.isclose(schriftPixel(neun, 144, 24), 18.0) and math.isclose(schriftPixel(neun, 96, 16), 12.0)
	# Gegenprobe: falsche DPI (192 statt 96 bei 20 px Zeilenhoehe) wird abgelehnt, die richtige 96 nicht
	assert schriftPixel(arial, 192, 20) is None and schriftPixel(arial, 96, 20) is not None
	lauf = laufAusStueck(LaufStueck("Hallo", 0, 5, neun), (100, 50, 160, 70), 120)
	assert lauf is not None and math.isclose(lauf.schriftPx, 15.0) and (lauf.x, lauf.y, lauf.breite, lauf.hoehe) == (100, 50, 60, 20)
	ohneGroesse = Formatierung("Arial", None, False, False, None, False)
	assert math.isclose(schriftPixel(ohneGroesse, 96, 24), 20.0) and schriftPixel(ohneGroesse, 96, 0) is None and schriftPixel(ohneGroesse, 96, 2) is None
	# Lauf bauen
	stueck = LaufStueck("Hallo", 2, 7, Formatierung("Segoe UI", 11.0, True, True, 0xFF0000, False))
	lauf = laufAusStueck(stueck, (100, 200, 140, 218), 96)
	assert lauf == TextLauf(100, 200, 40, 18, 0, 14.666666666666666, 700, 1, 0xFF0000, 0xFFFFFFFF, "Segoe UI", "Hallo"), lauf
	nackt = laufAusStueck(LaufStueck("Hallo", 0, 5, Formatierung("Segoe UI", 11.0, False, False, None, False)), (100, 200, 140, 218), 96)
	assert nackt.farbe == 0xFFFFFFFF and nackt.gewicht == 400 and nackt.kursiv == 0  # Farbe unbekannt: die Maschine tastet sie ab
	assert laufAusStueck(stueck._replace(format=stueck.format._replace(art="")), (100, 200, 140, 218), 96) is None  # keine Schriftart
	assert laufAusStueck(stueck._replace(format=stueck.format._replace(unbrauchbar=True)), (100, 200, 140, 218), 96) is None
	assert laufAusStueck(stueck, None, 96) is None and laufAusStueck(stueck, (100, 200, 100, 218), 96) is None and laufAusStueck(stueck, (100, 200, 140, 200), 96) is None
	assert laufAusStueck(stueck, (100, 200, 140, 700), 96) is None  # zu hoch für eine Zeile
	assert laufAusStueck(stueck._replace(text=""), (100, 200, 140, 218), 96) is None
	assert laufAusStueck(stueck._replace(text="שלום"), (100, 200, 140, 218), 96) is None and hatRechtsNachLinks("مرحبا") and not hatRechtsNachLinks("Äöü ß 123")
	assert laufAusStueck(stueck, (100, 200, 140, 218), 0) is not None  # DPI unbekannt: aus der Höhe geschätzt (nicht abgelehnt)
	# Begrenzen
	viele = [TextLauf(i * 10, 0, 8, 10, 0, 12.0, 400, 0, 0, 0xFFFFFFFF, "A", "x") for i in range(10)]
	assert begrenzeLaeufe(viele, None, 20) == viele and len(begrenzeLaeufe(viele, None, 4)) == 4
	nah = begrenzeLaeufe(viele, (40, 0, 60, 10), 3)
	assert [l.x for l in nah] == [30, 40, 50] or [l.x for l in nah] == [40, 50, 60], nah
	assert [l.x for l in nah] == sorted(l.x for l in nah)  # Reihenfolge bleibt
	# Änderung
	assert laeufeGeaendert([lauf], None) and not laeufeGeaendert([lauf], [lauf]) and laeufeGeaendert([lauf], []) and laeufeGeaendert([], [lauf]) and not laeufeGeaendert([], [])
	assert laeufeGeaendert([lauf], [lauf._replace(x=101)])
	# Zeitbudget: viel zu langsam -> halbieren (nie unter das Minimum), flott -> mehr (nie über das Maximum)
	assert naechstesZeilenLimit(60, 1.0) == 30 and naechstesZeilenLimit(8, 1.0) == TEXT_NEU_ZEILEN_MIN and naechstesZeilenLimit(40, 0.001) == 44
	assert naechstesZeilenLimit(60, 0.0) == TEXT_NEU_ZEILEN_MAX and naechstesZeilenLimit(40, TEXT_NEU_BUDGET_S * 5) == 40 and naechstesZeilenLimit("x", 0.5) == TEXT_NEU_ZEILEN_MAX // 2
	# Wann sammeln? (jetzt, letzterStart, pause, erstes, draengt, ausschnittNeu, ausschnittRuhe, veraltet, bildRuhe)
	assert not textWissenNoetig(True, FILTER_ZWEIFARBIG), "zweifarbig ruht: kein Textwissen, kein Sammeln"
	global ZWEIFARBIG_FREIGEGEBEN
	ZWEIFARBIG_FREIGEGEBEN = True
	try:
		assert textWissenNoetig(True, FILTER_ZWEIFARBIG) and not textWissenNoetig(True, 0) and not textWissenNoetig(True, FILTER_SMART)  # nur bei zweifarbig
		assert not textWissenNoetig(False, FILTER_ZWEIFARBIG)  # alte DLL: kein Sammeln ohne Neuzeichnen
		assert filterNamen(True)[3] == "zweifarbig (Beta)" and naechsterFilter(2, True) == 3 and filterBegrenze(3, True) == 3  # freigegeben: wie früher
	finally:
		ZWEIFARBIG_FREIGEGEBEN = False
	assert textNeuSammelnNoetig(10.0, 0.0, 0.0, True, False, False, False, False, False)  # erstes Mal
	assert not textNeuSammelnNoetig(10.0, 9.9, 0.0, True, False, False, False, False, False)  # zu früh nach dem letzten Start
	assert not textNeuSammelnNoetig(10.0, 0.0, 12.0, True, False, False, False, False, False)  # Pause nach einem Fehler
	assert not textNeuSammelnNoetig(10.0, 0.0, 0.0, False, False, False, False, False, False)  # nichts hat sich geändert: nicht sammeln (Ruhe schont NVDA)
	assert textNeuSammelnNoetig(10.0, 9.85, 0.0, False, True, False, False, False, False)  # Fokus-/Schreibmarken-Ereignis: schon nach 100 ms
	assert not textNeuSammelnNoetig(10.0, 9.95, 0.0, False, True, False, False, False, False)
	assert textNeuSammelnNoetig(10.0, 0.0, 0.0, False, False, True, True, False, False) and not textNeuSammelnNoetig(10.0, 0.0, 0.0, False, False, True, False, False, False)  # Ansicht wandert noch
	assert textNeuSammelnNoetig(10.0, 0.0, 0.0, False, False, False, False, True, True) and not textNeuSammelnNoetig(10.0, 9.75, 0.0, False, False, False, False, True, False)  # veraltet, Bildschirm aber noch in Bewegung
	assert textNeuSammelnNoetig(10.0, 9.55, 0.0, False, False, False, False, True, False)  # ... ruht er nie (Animation), wird nach 0,4 s trotzdem neu gelesen
	assert not textNeuSammelnNoetig(10.0, 9.7, 0.0, False, False, False, False, True, False)
	assert textNeuSammelnNoetig(10.0, 0.0, 0.0, False, False, True, False, False, False, True)  # Ansicht aus dem Gelesenen geschwenkt: ohne Ruhe
	assert not textNeuSammelnNoetig(10.0, 9.9, 0.0, False, False, True, False, False, False, True)  # ... aber nicht öfter als alle TEXT_NEU_ABSTAND_S
	assert ausserhalbGelesen((0, 0, 100, 100), (0, 0, 100, 100)) is False and ausserhalbGelesen((20, 0, 120, 100), (0, 0, 100, 100)) is False  # im Rand
	assert ausserhalbGelesen((30, 0, 130, 100), (0, 0, 100, 100)) is True and ausserhalbGelesen((0, 0, 100, 100), None) is False
	# Keine Schicht-Taste mehr für "Text neu schreiben" und "Glättung" (keine Kinderentscheidungen)
	assert schichtTaste("kb:w").aktion == "sprachbefehl" and schichtTaste("kb:x").aktion == "kiBeschreiben" and "textNeuUmschalten" not in AKTIONEN and "naechsteGlaettung" not in AKTIONEN  # keine Kinderentscheidungen
	assert "Text neu schreiben" not in schichtHilfeText() and "Glättung" not in schichtHilfeText()


def _selbsttestTeilung() -> None:
	# Werte: Lupe rechts = 2 usw.; T schaltet im Uhrzeigersinn aus -> oben -> rechts -> unten -> links -> aus
	# Befund F: automatische Teilung nur mit sichtbarer ausgenommener App, laufender Lupe, eingeschalteter Einstellung und ohne eigene Teilung des Nutzers
	assert autoTeilungSoll(0, True, True, True) and TEILUNG_NAMEN[TEILUNG_AUTO_SEITE] == "Lupe rechts"
	# Apps-Seite (16.11.)
	assert appSeiteVon(2) == 1 and appSeiteVon(1) == 2 and appSeiteVon(3) == 4 and appSeiteVon(0) == 1 and appSeiteVon("x") == 1
	assert appSeiteWunsch((0, 0, 2560, 1600), 2, 60) == (0, 0, 1024, 1600)  # Lupe rechts 60 %: Apps links 40 %
	assert appSeiteWunsch((0, 0, 2560, 1600), 1, 50) == (1280, 0, 2560, 1600) and appSeiteWunsch((0, 0, 1000, 800), 4, 75) == (0, 0, 1000, 200)
	assert appSeiteWunsch((-1920, 0, 0, 1080), 2, 50) == (-1920, 0, -960, 1080) and appSeiteWunsch(None, 2, 50) is None
	assert lupenBereichNeben((0, 0, 2560, 1600), (0, 0, 1024, 1600)) == (1024, 0, 2560, 1600)
	assert lupenBereichNeben((0, 0, 2560, 1600), (1280, 0, 2560, 1600)) == (0, 0, 1280, 1600)
	assert lupenBereichNeben((0, 0, 1000, 800), (0, 0, 1000, 200)) == (0, 200, 1000, 800) and lupenBereichNeben(None, (0, 0, 1, 1)) is None
	assert appSeiteArbeit((0, 0, 1024, 1600), (0, 0, 2560, 1520)) == (0, 0, 1024, 1520) and appSeiteArbeit((0, 0, 1024, 1600), None) == (0, 0, 1024, 1600)
	assert appSeiteArbeit((0, 0, 1024, 1600), (2000, 0, 2560, 1520)) is None
	A, L = (0, 0, 1024, 1520), (1024, 0, 2560, 1520)
	assert appSeiteZiel(True, (1500, 100, 2000, 600), A, L) == "apps" and appSeiteZiel(True, (10, 10, 1000, 1500), A, L) == ""
	assert appSeiteZiel(False, (900, 100, 1500, 600), A, L) == "lupe" and appSeiteZiel(False, (1100, 100, 1500, 600), A, L) == ""
	assert appSeiteZiel(False, (100, 100, 500, 600), A, L) == "lupe"  # ein Fenster ganz auf der Apps-Seite gehört unter die Lupe
	assert not autoTeilungSoll(0, False, True, True) and not autoTeilungSoll(0, True, False, True) and not autoTeilungSoll(0, True, True, False)
	assert not autoTeilungSoll(3, True, True, True) and autoTeilungSoll("x", True, True, True)  # eigene Teilung gilt; Unbrauchbares = aus
	# Breite je App (Plan Schritt 4): merken, ersetzen, begrenzen (20-80 %), Unbrauchbares ignorieren
	_l = anteilJeAppSetzen([], "Kamera.exe", 35)
	assert _l == ["kamera.exe=35"] and anteilJeApp(_l, "KAMERA.EXE") == 35 and anteilJeApp(_l, "andere.exe") is None
	_l = anteilJeAppSetzen(_l + ["word.exe=60", "kaputt"], "kamera.exe", 95)
	assert _l == ["word.exe=60", "kamera.exe=80"] and anteilJeApp(["x.exe=abc"], "x.exe") is None and anteilJeApp(None, "x.exe") is None
	assert len(anteilJeAppSetzen([f"a{i}.exe=50" for i in range(40)], "neu.exe", 50)) == 32
	assert TEILUNG_NAMEN == ("aus", "Lupe links", "Lupe rechts", "Lupe oben", "Lupe unten")
	assert [teilungBegrenze(w) for w in (0, 4, 5, -1, "x", None, 2.0)] == [0, 4, 4, 0, 0, 0, 2]
	folge, wert = [], 0
	for _i in range(5):
		wert = naechsteTeilung(wert)
		folge.append(wert)
	assert folge == [3, 2, 4, 1, 0] and naechsteTeilung("x") == 3 and naechsteTeilung(99) == 1  # unbrauchbar = aus -> oben; 99 -> 4 (unten) -> links
	assert TEILUNG_REIHENFOLGE == (0, 3, 2, 4, 1) and sorted(TEILUNG_REIHENFOLGE) == [0, 1, 2, 3, 4]  # Uhrzeigersinn, jeder Wert genau einmal
	assert teilungName(2) == "Lupe rechts" and teilungName(0) == "aus" and teilungName("x") == "aus"
	assert teilungAnsage(2) == "Teilung: Lupe rechts" and teilungAnsage(0) == "Teilung aus" and teilungAnsage(4) == "Teilung: Lupe unten"
	assert teilungNamenGeordnet() == ["aus", "Lupe oben", "Lupe rechts", "Lupe unten", "Lupe links"]
	assert [teilungIndex(w) for w in range(5)] == [0, 4, 2, 1, 3] and [teilungAusIndex(i) for i in range(5)] == [0, 3, 2, 4, 1]
	assert all(teilungAusIndex(teilungIndex(w)) == w for w in range(5)) and teilungAusIndex("x") == 0 and teilungAusIndex(99) == 1
	# Anteil und Schritte
	assert [teilungAnteilProzent(w) for w in (50, 19, 81, 20, 80, "x", None, 55.4)] == [50, 20, 80, 20, 80, 50, 50, 55]
	assert teilungAnteil(55) == 0.55 and teilungAnteil(5) == 0.2
	assert [teilungAnteilAusPromille(w) for w in (500, 200, 800, 100, 900, 553, "x")] == [50, 20, 80, 20, 80, 55, 50]
	assert teilungAnteilText(55) == "Lupe 55 Prozent" and teilungAnteilText(5) == "Lupe 20 Prozent"
	assert teilungAnteilSchritt(50, 5) == 55 and teilungAnteilSchritt(50, -1) == 49 and teilungAnteilSchritt(78, 5) == 80 and teilungAnteilSchritt(22, -5) == 20
	# Linie schieben: Lupe rechts -> Pfeil links macht sie größer, quer dazu nichts; Gegenproben für die anderen Seiten
	assert teilungLinienDelta(2, "Links") == 5 and teilungLinienDelta(2, "Rechts") == -5 and teilungLinienDelta(2, "Hoch") is None
	assert teilungLinienDelta(1, "Rechts") == 5 and teilungLinienDelta(1, "Links", 1) == -1
	assert teilungLinienDelta(3, "Runter") == 5 and teilungLinienDelta(3, "Hoch") == -5 and teilungLinienDelta(3, "Links") is None
	assert teilungLinienDelta(4, "Hoch", 1) == 1 and teilungLinienDelta(4, "Runter") == -5 and teilungLinienDelta(0, "Links") is None
	# Rest-Rechteck: Bildschirm 4K, Arbeitsbereich ohne Taskleiste (80 unten); Rest + Streifen = Arbeitsbereich ohne Lücke
	bs, aw = (0, 0, 3840, 2160), (0, 0, 3840, 2080)
	assert restRechteck(bs, (1920, 0, 3840, 2160), aw) == (0, 0, 1920, 2080)      # Lupe rechts
	assert restRechteck(bs, (0, 0, 1920, 2160), aw) == (1920, 0, 3840, 2080)      # Lupe links
	assert restRechteck(bs, (0, 0, 3840, 1080), aw) == (0, 1080, 3840, 2080)      # Lupe oben
	assert restRechteck(bs, (0, 1080, 3840, 2160), aw) == (0, 0, 3840, 1080)      # Lupe unten (reicht bis zur Taskleiste)
	assert restRechteck(bs, (1920, 0, 3840, 2160)) == (0, 0, 1920, 2160)          # ohne Arbeitsbereich: ganzer Bildschirm
	assert restRechteck(bs, (3072, 0, 3840, 2080), aw) == (0, 0, 3072, 2080)      # Lupe 20 % rechts, Streifen nur bis zur Taskleiste
	assert restRechteck((-1920, 0, 0, 1080), (-960, 0, 0, 1080)) == (-1920, 0, -960, 1080)  # zweiter Bildschirm links vom Hauptbildschirm
	assert restRechteck(bs, (0, 0, 0, 0), aw) is None and restRechteck(None, (1, 1, 2, 2)) is None and restRechteck(bs, "x", aw) is None
	assert restRechteck(bs, (0, 0, 3800, 2160), aw) is None  # Rest zu schmal
	for art, streifen in ((2, (1920, 0, 3840, 2160)), (1, (0, 0, 1920, 2160)), (3, (0, 0, 3840, 1080)), (4, (0, 1080, 3840, 2160))):
		rest = restRechteck(bs, streifen, bs)
		assert not ueberlappt(rest, streifen), art  # nie im Streifen
		assert (rest[2] - rest[0]) * (rest[3] - rest[1]) + (streifen[2] - streifen[0]) * (streifen[3] - streifen[1]) == 3840 * 2160, art  # ohne Lücke
	# Rahmenausgleich (unsichtbarer Schattenrand) und Ziel
	assert rahmenAusgleich((100, 100, 900, 700), (107, 100, 893, 693)) == (7, 0, 7, 7) and rahmenAusgleich((0, 0, 10, 10), "x") == (0, 0, 0, 0)
	assert rahmenAusgleich((100, 100, 900, 700), (90, 100, 910, 700)) == (0, 0, 0, 0)  # sichtbar größer als das Fenster: nie negativ
	rest = (0, 0, 1920, 2080)
	assert fensterZiel((107, 100, 893, 693), rest, (7, 0, 7, 7)) == (-7, 0, 1934, 2087)   # SetWindowPos-Rechteck enthält den Schattenrand
	assert fensterZiel((107, 100, 893, 693), rest) == (0, 0, 1920, 2080)
	assert fensterZiel(rest, rest, (7, 0, 7, 7)) is None and fensterZiel((1, 0, 1919, 2081), rest) is None  # füllt den Rest schon (Toleranz 2)
	assert fensterZiel((5, 0, 1919, 2080), rest) == (0, 0, 1920, 2080) and fensterZiel((0, 0, 10, 10), None) is None
	# Nach SetWindowPos: Fenster passt, ist zu groß (feste Mindestgröße) oder zu klein (feste Größe)
	assert fensterNachLage(rest, rest, 2) == (0, 0, True) and fensterNachLage((1, 0, 1921, 2080), rest, 2) == (-1, 0, True)
	assert fensterNachLage((50, 0, 2250, 2080), rest, 2) == (-50, 0, False)             # Lupe rechts: zu breit, linke Kante an den Rest, Überhang unter der Lupe
	assert fensterNachLage((1700, 0, 3900, 2080), (1920, 0, 3840, 2080), 1) == (-60, 0, False)  # Lupe links: rechte Kante an den Rest
	assert fensterNachLage((0, 900, 3840, 3500), (0, 0, 3840, 1080), 4) == (0, -900, False)     # Lupe unten, zu hoch: obere Kante an den Rest
	assert fensterNachLage((0, 400, 3840, 2200), (0, 1080, 3840, 2080), 3) == (0, -120, False)  # Lupe oben, zu hoch (1800 > 1000): untere Kante an den Rest
	assert fensterNachLage((50, 50, 450, 650), rest, 2) == (710, 690, False)            # Rechner: kleine feste Größe, in der Mitte des Rests
	# Dialog: Größe bleibt, nur in den Rest schieben
	assert inRestSchieben((1800, 500, 2300, 800), rest, 2) == (-380, 0) and inRestSchieben((100, 100, 500, 300), rest, 2) == (0, 0)
	assert inRestSchieben((-50, 100, 350, 300), rest, 2) == (50, 0) and inRestSchieben((1500, 2000, 1800, 2200), rest, 2) == (0, -120)
	assert inRestSchieben((0, 0, 3000, 500), rest, 1) == (-1080, 0) and inRestSchieben((0, 0, 3000, 500), rest, 2) == (0, 0)  # zu breit: Kante je nach Seite
	assert liegtImRest((100, 100, 500, 300), rest) and not liegtImRest((1800, 500, 2300, 800), rest) and liegtImRest((-1, 0, 1921, 2080), rest, 2) and not liegtImRest((-3, 0, 1921, 2080), rest, 2)
	assert ueberlappt((0, 0, 10, 10), (5, 5, 20, 20)) and not ueberlappt((0, 0, 10, 10), (10, 0, 20, 10)) and not ueberlappt((0, 0, 10, 10), None)
	assert gleichesRechteck((0, 0, 100, 100), (2, -2, 98, 102)) and not gleichesRechteck((0, 0, 100, 100), (3, 0, 100, 100)) and not gleichesRechteck((0, 0, 100, 100), None)
	# Vollbild und Sonderfälle
	assert istVollbild((0, 0, 3840, 2160), bs, False) and not istVollbild((0, 0, 3840, 2160), bs, True) and not istVollbild((0, 0, 3840, 2080), bs, False)
	assert not istVollbild(None, bs, False)
	norm = dict(klasse="Notepad", sichtbar=True, minimiert=False, maximiert=False, hatBesitzer=False, werkzeugFenster=False, verborgen=False,
		eigenerProzess=False, vollbild=False, ausgenommen=False)
	assert teilungFensterArt(**norm) == "normal"
	assert teilungFensterArt(**{**norm, "hatBesitzer": True}) == "dialog" and teilungFensterArt(**{**norm, "klasse": "#32770", "hatBesitzer": True}) == "dialog"
	assert teilungFensterArt(**{**norm, "maximiert": True}) == "nie" and teilungFensterArt(**{**norm, "minimiert": True}) == "nie"
	assert teilungFensterArt(**{**norm, "vollbild": True}) == "vollbild" and teilungFensterArt(**{**norm, "vollbild": True, "maximiert": True}) == "vollbild"
	assert teilungFensterArt(**{**norm, "klasse": "#32768"}) == "nie" and teilungFensterArt(**{**norm, "klasse": "tooltips_class32"}) == "nie"
	assert teilungFensterArt(**{**norm, "werkzeugFenster": True}) == "nie" and teilungFensterArt(**{**norm, "eigenerProzess": True}) == "nie"
	assert teilungFensterArt(**{**norm, "ausgenommen": True}) == "nie" and teilungFensterArt(**{**norm, "sichtbar": False}) == "nie"
	assert teilungFensterArt(**{**norm, "verborgen": True}) == "nie" and teilungFensterArt(**{**norm, "haengt": True}) == "nie"
	# Schicht-Tasten: T und Alt+Pfeile sind frei und in der Normalform; NVDA meldet alphabetisch ("kb:alt+leftarrow+shift")
	assert schichtTaste("kb:t").aktion == "teilenUmschalten" and schichtTaste("kb:t+shift") is None and schichtTaste("kb:alt+leftarrow").aktion == "teilungLinks"
	assert schichtTaste("kb:alt+leftarrow+shift").aktion == "teilungLinksFein" and schichtTaste("kb:alt+downarrow+shift").aktion == "teilungRunterFein"
	assert schichtTaste("kb:downarrow+alt").aktion == "teilungRunter" and schichtTaste("kb:leftarrow") is None  # Pfeil allein ist in der Schicht nicht belegt
	assert schichtTaste("kb:leftarrow+shift").aktion == "verschiebenLinks"  # Gegenprobe: Umschalt+Pfeil verschiebt weiter die Ansicht
	for aktion in ("teilenUmschalten", "teilungLinks", "teilungRechts", "teilungHoch", "teilungRunter", "teilungLinksFein", "teilungRechtsFein", "teilungHochFein", "teilungRunterFein"):
		assert aktion in AKTIONEN, aktion
	assert "teilungUmschalten" not in DIREKT and {"lupeUmschalten", "zoomHoeher", "zoomNiedriger", "bedienfenster", "schichtStarten", "teilenUmschalten", "smartUmschalten"} <= set(DIREKT)
	assert "T: Bildschirm teilen an oder aus" in schichtHilfeText() and "Alt+Pfeil links: Trennlinie" in schichtHilfeText()
	# Lokator
	assert [lokatorBegrenze(w) for w in (0, 3, 4, -1, "x", None, "2")] == [0, 3, 3, 0, 0, 0, 2]
	assert [naechsterLokator(w) for w in (0, 1, 2, 3, "x")] == [1, 2, 3, 0, 1] and lokatorName(2) == "Block" and lokatorName(0) == "aus"
	assert lokatorAnsage(1) == "Lokator: Rahmen" and lokatorAnsage(0) == "Lokator: aus"
	assert lokatorAnsage(3, False) == "Lokator: Kreuz (sichtbar bei angedockter Ansicht oder Teilung)"
	assert lokatorWerte(1, "Gelb", False) == (1, 0xFFFF00, 0, 35, 0) and lokatorWerte(2, "Orange", True) == (2, 0xFF8000, 0, 35, 500)
	assert lokatorWerte(9, "gibt es nicht", False)[0] == 3 and lokatorWerte("x", "Gelb", False)[0] == 0
	assert LOKATOR_FARBE_STANDARD in fokusFarbeNamen() and LOKATOR_FARBE_STANDARD != FOKUS_FARBEN[0][0]
	assert lokatorStatusText(2, True) == "Lokator Block" and lokatorStatusText(2, False) == ""
	assert schichtTaste("kb:o+shift").aktion == "lokatorWeiter" and schichtTaste("kb:shift+o").aktion == "lokatorWeiter" and schichtTaste("kb:o").aktion == "uebersichtUmschalten"
	assert "Umschalt+O: Lokator weiterschalten" in schichtHilfeText()
	# Lesezeilen-Leiste (Kante unten/oben)
	assert [lesezeileKanteBegrenze(w) for w in (0, 1, 2, -1, "x", None, "1", True)] == [0, 1, 0, 0, 0, 0, 1, 1]
	assert [lesezeileKanteWechseln(w) for w in (0, 1, "x")] == [1, 0, 1]
	assert [lesezeileKanteWirksam(0, a) for a in (0, 1, 2, 3, 4, 5, 6)] == [0, 0, 0, 0, 1, 0, 0] and [lesezeileKanteWirksam(1, a) for a in (0, 1, 2, 3, 4, 5, 6)] == [1, 1, 1, 0, 1, 1, 1]
	assert all(lesezeileKanteWirksam(w, 3) != 1 and lesezeileKanteWirksam(w, 4) != 0 for w in (0, 1))  # Teilung oben -> Leiste unten, Teilung unten -> Leiste oben
	assert lesezeileKanteWirksam(0, 0) != lesezeileKanteWirksam(1, 0) and lesezeileKanteWirksam(0, "x") == 0  # Gegenproben: im Vollbild gilt die Wahl
	assert [lesezeileLeisteGilt(a) for a in (0, 1, 4, 5, 6, -1, "x")] == [True, True, True, False, False, False, False]
	assert lesezeileKanteAnsage(0) == "Lesezeile unten" and lesezeileKanteAnsage(1, 0) == "Lesezeile oben"
	assert lesezeileKanteAnsage(0, 4) == "Lesezeile oben (die Teilung belegt die andere Kante)" and lesezeileKanteAnsage(1, 4) == "Lesezeile oben"
	assert lesezeileKanteAnsage(1, 5).startswith("Lesezeile oben (bei Lupenfenster") and lesezeileKanteAnsage(0, 0, False) == "Lesezeile unten, die Lesezeile ist aus"
	assert schichtTaste("kb:e+shift").aktion == "lesezeileKanteWechseln" and schichtTaste("kb:shift+e").aktion == "lesezeileKanteWechseln" and schichtTaste("kb:e").aktion == "lesezeileUmschalten"
	assert "lesezeileKanteWechseln" in AKTIONEN and "Umschalt+E: Lesezeile oben oder unten" in schichtHilfeText()
	# Dauerhafter Zeiger-Lokator
	assert [zeigerLokatorBegrenze(w) for w in (0, 3, 4, -1, "x", None, "2")] == [0, 3, 3, 0, 0, 0, 2]
	assert [naechsterZeigerLokator(w) for w in (0, 1, 2, 3, "x")] == [1, 2, 3, 0, 1]
	assert [zeigerLokatorGroesseBegrenze(w) for w in (1, 3, 0, 9, "x", None)] == [1, 3, 1, 3, 2, 2]
	assert [zeigerLokatorBedingungBegrenze(w) for w in (0, 1, 2, -1, "x")] == [0, 1, 1, 0, 0]
	assert zeigerLokatorAnsage(0) == "Zeiger-Lokator: aus" and zeigerLokatorAnsage(1, 2, 0) == "Zeiger-Lokator: Kreis, mittel, immer"
	assert zeigerLokatorAnsage(3, 3, 1) == "Zeiger-Lokator: Fadenkreuz, groß, nur bei Mausbewegung" and zeigerLokatorAnsage("x", 1, 1) == "Zeiger-Lokator: aus"
	assert zeigerLokatorWerte(1, "Gelb", 2, 0) == (1, 0xFFFF00, 2, 100, 0) and zeigerLokatorWerte(2, "Orange", 3, 1) == (2, 0xFF8000, 3, 100, 1)
	assert zeigerLokatorWerte(9, "gibt es nicht", 0, 5)[0] == 3 and zeigerLokatorWerte("x", "Gelb", "y", "z") == (0, 0xFFFF00, 2, 100, 0)
	assert ZEIGERLOKATOR_FARBE_STANDARD in fokusFarbeNamen()
	assert schichtTaste("kb:l+shift").aktion == "zeigerLokatorWeiter" and schichtTaste("kb:shift+l").aktion == "zeigerLokatorWeiter" and schichtTaste("kb:l").aktion == "zeigerFinden"
	assert "Umschalt+L: dauerhafter Zeiger-Lokator" in schichtHilfeText()
	_q = open(__file__.replace("logik.py", "__init__.py"), encoding="utf-8").read() if "__file__" in globals() else ""
	if _q:
		assert '"zeigerLokator": "integer(min=0, max=3, default=0)"' in _q and '"zeigerLokatorGroesse": "integer(min=1, max=3, default=2)"' in _q
		assert '"zeigerLokatorBedingung": "integer(min=0, max=1, default=0)"' in _q and f'"zeigerLokatorFarbe": "string(default=\\"{ZEIGERLOKATOR_FARBE_STANDARD}\\")"' in _q


# =====================================================================================================================
# Welle 1B: Start mit NVDA, feste Zoomschritte, Ausrichtung "innerhalb der Kante", stetiges Scrollen, Ansicht merken,
# feinere Verfolgung, Meldungen kurz zeigen, Anzeigebedingung für Schreibmarke und Fokus-Rahmen, Systeminfo.
# Alles reine Logik (ohne NVDA, ohne DLL); das Add-on-Gegenstück steht in komfort.py.
# =====================================================================================================================

# --- Lupe beim Start von NVDA ---
START_NAMEN = (N_("aus"), N_("an"), N_("wie beim Beenden"))


def startBegrenze(wert) -> int:
	"""Gespeicherte Einstellung "Lupe beim Start" 0 bis 2; Unbrauchbares ergibt 0 (aus)."""
	try:
		return int(begrenze(int(wert), 0, len(START_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def startSoll(modus, zuletzt) -> bool:
	"""Soll die Lupe jetzt starten? modus 0 nie, 1 immer, 2 nur, wenn sie beim letzten Beenden von NVDA an war (zuletzt)."""
	m = startBegrenze(modus)
	return m == 1 or (m == 2 and bool(zuletzt))


# --- Feste Zoomschritte für die Tasten ---
ZOOM_SCHRITTE_NAMEN = (N_("fein (feste Stufen)"), N_("grob (ganze Zahlen)"), N_("stufenlos (mal 1,25)"), N_("meine Stufen"))
ZOOM_EIGEN = 3
ZOOM_FEIN = tuple(sorted(set(ZOOM_STUFEN) | {7.0, 14.0, 28.0, 40.0, 56.0}))
ZOOM_GROB = tuple(float(z) for z in range(1, 17)) + (20.0, 24.0, 32.0, 48.0, 64.0)
ZOOM_ANGEBOT = tuple(sorted(set(ZOOM_FEIN) | set(ZOOM_GROB)))  # was man bei "meine Stufen" ankreuzen kann
ZOOM_EIGENE_STANDARD = "1 2 3 4 6 8 12 16"  # Einstellung zoomEigene: Zahlen mit Leerzeichen (Kommas würden in nvda.ini zur Liste)
ZOOM_FAKTOR = 1.25  # stufenlos: wie bisher
ZOOM_TOLERANZ = 0.005  # so nah an einer Stufe zählt ein Wert als "auf der Stufe"


def zoomSchritteBegrenze(wert) -> int:
	try:
		return int(begrenze(int(wert), 0, len(ZOOM_SCHRITTE_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def zoomEigeneStufen(text) -> tuple[float, ...]:
	"""Gespeicherte eigene Stufen -> aufsteigende Stufen aus dem Angebot; Unbekanntes fällt weg, nichts angekreuzt = leer."""
	werte = set()
	for teil in str(text or "").split():
		try:
			werte.add(float(teil))
		except ValueError:
			pass
	return tuple(z for z in ZOOM_ANGEBOT if z in werte)


def zoomEigeneText(stufen) -> str:
	return " ".join(f"{float(z):g}" for z in stufen)


def zoomListe(modus, eigene=ZOOM_EIGENE_STANDARD):
	"""Die Stufenliste zum Modus; None bei "stufenlos". Eigene Stufen: ist nichts angekreuzt, gelten die feinen."""
	m = zoomSchritteBegrenze(modus)
	if m == ZOOM_EIGEN:
		return zoomEigeneStufen(eigene) or ZOOM_FEIN
	return ZOOM_FEIN if m == 0 else ZOOM_GROB if m == 1 else None


def naechsterZoom(aktuell, hoch: bool, modus=0, eigene=ZOOM_EIGENE_STANDARD) -> float:
	"""Der Zoom nach einem Tastendruck: in den Listen zur nächsthöheren/-niedrigeren Stufe (auch von krummen Werten aus), stufenlos mal/geteilt 1,25.
	An den Enden bleibt der Wert stehen (1 und 64)."""
	try:
		z = float(aktuell)
	except (TypeError, ValueError):
		z = ZOOM_MIN
	z = begrenze(z, ZOOM_MIN, ZOOM_MAX)
	liste = zoomListe(modus, eigene)
	if liste is None:
		return round(begrenze(z * ZOOM_FAKTOR if hoch else z / ZOOM_FAKTOR, ZOOM_MIN, ZOOM_MAX), 4)
	if hoch:
		for s in liste:
			if s > z + ZOOM_TOLERANZ:
				return s
		return z  # nichts darüber: stehen bleiben (bei eigenen Stufen kann der Zoom schon darüber liegen)
	for s in reversed(liste):
		if s < z - ZOOM_TOLERANZ:
			return s
	return z


# --- Ausrichtung "innerhalb der Kante" ---
AUSRICHTUNG_NAMEN = (N_("zentriert"), N_("innerhalb der Kante"))
AUSRICHTUNG_RAND_MIN = 5
AUSRICHTUNG_RAND_MAX = 45
AUSRICHTUNG_RAND_STANDARD = 15


def ausrichtungBegrenze(wert) -> int:
	try:
		return int(begrenze(int(wert), 0, len(AUSRICHTUNG_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def ausrichtungRand(wert) -> int:
	"""Rand in Prozent der Ansicht (5 bis 45); Unbrauchbares ergibt den Standard."""
	try:
		return int(begrenze(round(float(wert)), AUSRICHTUNG_RAND_MIN, AUSRICHTUNG_RAND_MAX))
	except (TypeError, ValueError, OverflowError):
		return AUSRICHTUNG_RAND_STANDARD


def _kanteAchse(a0: float, a1: float, t0: float, t1: float, rand: float) -> float:
	"""Wie weit die Ansicht (a0 bis a1) auf EINER Achse wandern muss, damit das Ziel (t0 bis t1) innerhalb des Rands liegt; 0 = nichts zu tun."""
	i0, i1 = a0 + rand, a1 - rand
	if i1 <= i0:  # der Rand lässt nichts übrig: Ziel in die Mitte
		return (t0 + t1) / 2 - (a0 + a1) / 2
	if t1 - t0 > i1 - i0:  # Ziel größer als der Innenbereich (großes Objekt): sein Anfang soll sichtbar sein
		return 0.0 if i0 <= t0 <= i1 else t0 - i0
	if t0 < i0:
		return t0 - i0
	if t1 > i1:
		return t1 - i1
	return 0.0


def kanteMitte(ausschnitt, ziel, randProzent):
	"""ZoomText "innerhalb der Kante": die Ansicht bleibt stehen, solange das Ziel (Punkt oder Rechteck) im Ausschnitt abzüglich Rand liegt.
	ausschnitt, ziel: (links, oben, rechts, unten) in Desktop-Pixeln. Ergebnis: neue Mitte der Ansicht (x, y) oder None, wenn nichts zu tun ist."""
	l, o, r, u = (float(v) for v in ausschnitt)
	zl, zo, zr, zu = (float(v) for v in ziel)
	anteil = begrenze(randProzent, 0, 50) / 100.0
	sx = _kanteAchse(l, r, zl, zr, (r - l) * anteil)
	sy = _kanteAchse(o, u, zo, zu, (u - o) * anteil)
	if abs(sx) < 1 and abs(sy) < 1:
		return None
	return int(round((l + r) / 2 + sx)), int(round((o + u) / 2 + sy))


SCHREIBMARKE_BEREICH = 50  # Prozent der Ansicht (Breite und Höhe), in denen die Schreibmarke wandert, ohne dass sich der Text bewegt (Wunsch vom 26.12.2026)


def verfolgungsRand(istMarke: bool, schreibmarkeRuhig: bool, ausrichtung, randProzent):
	"""Rand (Prozent je Seite), ab dem die Ansicht nachrückt; None = zentriert. Die Schreibmarke hat ihren eigenen ruhigen Bereich in der Mitte
	(SCHREIBMARKE_BEREICH), Objekte und Menüs richten sich nach der Ausrichtung."""
	if istMarke and schreibmarkeRuhig:
		return (100 - SCHREIBMARKE_BEREICH) / 2.0
	return ausrichtungRand(randProzent) if ausrichtungBegrenze(ausrichtung) == 1 else None


def fokusZielRechteck(punkt, ort, istEcke: bool):
	"""Das Rechteck, das die Ansicht zeigen soll: bei Objekten ohne Schreibmarke (NVDA meldet ihre linke obere Ecke) das ganze Objekt (ort = links, oben,
	breite, hoehe), sonst nur der Punkt (Schreibmarke) als 1x1-Rechteck."""
	if istEcke and ort and ort[2] > 0 and ort[3] > 0:
		return (ort[0], ort[1], ort[0] + ort[2], ort[1] + ort[3])
	return (punkt[0], punkt[1], punkt[0] + 1, punkt[1] + 1)


def markeMitgewandert(marke, lageAlt, lageNeu, dokument):
	"""Schreibmarke, die mit ihrem Objekt gescrollt ist: (gültig, Rechteck). Verschoben um den Weg des Objekts; aus dem Dokument hinausgescrollt: (True, None).
	Nicht gültig (neu fragen), wenn die Lage unbekannt ist, das Objekt seine Größe geändert hat oder es wieder ins Bild kommt, ohne dass die Marke bekannt war."""
	if not lageAlt or not lageNeu or not dokument:
		return False, None
	if lageNeu[2] - lageNeu[0] != lageAlt[2] - lageAlt[0] or lageNeu[3] - lageNeu[1] != lageAlt[3] - lageAlt[1]:
		return False, None
	if not marke:
		draussen = lageNeu[3] <= dokument[1] or lageNeu[1] >= dokument[3] or lageNeu[2] <= dokument[0] or lageNeu[0] >= dokument[2]
		return draussen or lageNeu == lageAlt, None
	dx, dy = lageNeu[0] - lageAlt[0], lageNeu[1] - lageAlt[1]
	neu = (marke[0] + dx, marke[1] + dy, marke[2] + dx, marke[3] + dy)
	mitte = (neu[1] + neu[3]) / 2
	return True, neu if dokument[1] <= mitte < dokument[3] and dokument[0] <= neu[0] < dokument[2] else None


SCHREIBMARKE_RAND = 0.04  # Abstand der Schreibmarke zum unteren/oberen Ansichtsrand (Anteil der Ansichtshöhe)
SCHREIBMARKE_UNTEN_AB = 0.25  # ab diesem Anteil der Ansichtshöhe gilt die Schreibmarke als groß: Unterkante an den unteren Rand


def schreibmarkeGanzSichtbar(mitteY, marke, ansichtHoehe, rand=SCHREIBMARKE_RAND):
	"""Rückmeldung 29.11.: bei großer Vergrößerung (Buchstaben fast halb so hoch wie der Bildschirm) stand die Oberkante der Schreibmarke in der Mitte -
	die untere Hälfte der Zeile lag unter dem Bildschirmrand. Jetzt: ist die Schreibmarke vergrößert mindestens SCHREIBMARKE_UNTEN_AB der Ansichtshöhe hoch
	(oder ragt sie unten hinaus), steht ihre UNTERKANTE am unteren Rand (mit kleinem Abstand) - darüber sieht man die Zeilen davor. Kleinere Schreibmarken
	bleiben wie bisher (nur oben abgeschnitten wird sie an den oberen Rand geholt). Höher als die Ansicht: die Unterkante gilt.
	mitteY: geplante Mitte der Ansicht (Desktop-Pixel), marke: (links, oben, rechts, unten), ansichtHoehe: Höhe des Ausschnitts in Desktop-Pixeln."""
	try:
		o, u, h = float(marke[1]), float(marke[3]), float(ansichtHoehe)
		y = float(mitteY)
	except (TypeError, ValueError, IndexError):
		return mitteY
	if h <= 0 or u <= o:
		return mitteY
	halb, m = h / 2.0, h * begrenze(rand, 0.0, 0.2)
	if u - o >= h * SCHREIBMARKE_UNTEN_AB or u > y + halb - m:  # groß oder unten abgeschnitten: Unterkante an den unteren Rand
		y = u - halb + m
	elif o < y - halb + m:  # oben abgeschnitten (und passt hinein): Oberkante an den oberen Rand
		y = o + halb - m
	return int(round(y))


def begrenzeMitte(mitte, bildschirm, groesse):
	"""Hält die Mitte einer Ansicht (Breite, Höhe = groesse) so, dass die Ansicht im Bildschirm (links, oben, rechts, unten) bleibt; wie die Maschine es tut."""
	bl, bo, br, bu = (float(v) for v in bildschirm)

	def halten(c: float, r0: float, r1: float, halb: float) -> float:
		if r1 - r0 <= 2 * halb:
			return (r0 + r1) / 2
		return min(max(c, r0 + halb), r1 - halb)

	return halten(float(mitte[0]), bl, br, groesse[0] / 2.0), halten(float(mitte[1]), bo, bu, groesse[1] / 2.0)


# --- Stetiges Scrollen ---
SCROLL_TEMPO_PX = (150, 300, 600, 1200, 2400)  # Bildschirmpixel je Sekunde, fünf Stufen
SCROLL_TEMPO_STANDARD = 3  # Stufe 1 bis 5
SCROLL_TAKT_MS = 30
SCROLL_DT_MAX_S = 0.1  # nach einem Hänger nicht in einem Satz springen
SCROLL_MAUS_TOLERANZ = 3  # so viele Pixel darf die Maus wackeln, ohne dass das Scrollen endet
_SCROLL_PFEILE = {
	"kb:control+shift+uparrow": "Hoch", "kb:control+shift+downarrow": "Runter",
	"kb:control+shift+leftarrow": "Links", "kb:control+shift+rightarrow": "Rechts",
}
_SCROLL_SCHNELLER = frozenset(("kb:numpadplus", "kb:plus", "kb:=", "kb:shift+="))
_SCROLL_LANGSAMER = frozenset(("kb:numpadminus", "kb:minus", "kb:-"))


def scrollTempoStufe(wert) -> int:
	"""Gespeichertes Tempo 1 bis 5; Unbrauchbares ergibt den Standard."""
	try:
		return int(begrenze(int(wert), 1, len(SCROLL_TEMPO_PX)))
	except (TypeError, ValueError):
		return SCROLL_TEMPO_STANDARD


def scrollTempoPx(stufe) -> int:
	return SCROLL_TEMPO_PX[scrollTempoStufe(stufe) - 1]


def scrollTaste(identifikatoren):
	"""Was eine Taste während des Scrollens bedeutet: ("richtung", "Hoch" ...), ("tempo", +1 oder -1), ("stopp", None); None = jede andere Taste (hält das Scrollen an)."""
	if isinstance(identifikatoren, str):
		identifikatoren = (identifikatoren,)
	for kennung in identifikatoren or ():
		n = normalisiereGeste(kennung)
		if n in _SCROLL_PFEILE:
			return ("richtung", _SCROLL_PFEILE[n])
		if n in _SCROLL_SCHNELLER:
			return ("tempo", 1)
		if n in _SCROLL_LANGSAMER:
			return ("tempo", -1)
		if n == "kb:escape":
			return ("stopp", None)
	return None


def scrollSchritt(mitte, richtung: str, tempoPx: float, dtS: float, bildschirm, groesse):
	"""Ein Takt des stetigen Scrollens. mitte (x, y) und groesse (Breite, Höhe) der Ansicht, bildschirm (links, oben, rechts, unten).
	Ergebnis (x, y, bewegt); bewegt False = die Ansicht steht schon am Rand (das Scrollen soll enden)."""
	dx, dy = RICHTUNGEN[richtung]
	weg = float(tempoPx) * begrenze(dtS, 0.0, SCROLL_DT_MAX_S)
	nx, ny = begrenzeMitte((mitte[0] + dx * weg, mitte[1] + dy * weg), bildschirm, groesse)
	return nx, ny, abs(nx - mitte[0]) > 1e-6 or abs(ny - mitte[1]) > 1e-6


def mausBewegt(alt, neu, toleranz: int = SCROLL_MAUS_TOLERANZ) -> bool:
	"""Hat der Nutzer die Maus bewegt? Unbekannte Position (None) zählt nicht als Bewegung."""
	if alt is None or neu is None:
		return False
	return abs(alt[0] - neu[0]) > toleranz or abs(alt[1] - neu[1]) > toleranz


def bildschirmMitte(bildschirm) -> tuple[int, int]:
	"""Mitte des Bildschirms (links, oben, rechts, unten) für die Taste Pos1."""
	return int(round((bildschirm[0] + bildschirm[2]) / 2)), int(round((bildschirm[1] + bildschirm[3]) / 2))


# --- Feinere Verfolgung ---
VERFOLGUNG_MENUE_ROLLEN = frozenset(("MENUITEM", "MENU", "MENUBAR", "POPUPMENU", "CHECKMENUITEM", "RADIOMENUITEM"))
VERFOLGUNG_TEXT_ROLLEN = frozenset(("EDITABLETEXT", "DOCUMENT", "TERMINAL", "PASSWORDEDIT", "RICHEDIT"))


def verfolgungsArt(rolle, editierbar: bool = False) -> str:
	"""Zu welcher Gruppe gehört das Fokus-Objekt: "menue" (Menüeintrag), "text" (editierbarer Text, Dokument) oder "steuerelement" (alles andere).
	rolle = Name der NVDA-Rolle (controlTypes.Role.<NAME>.name), groß geschrieben."""
	name = str(rolle or "").upper()
	if name in VERFOLGUNG_MENUE_ROLLEN:
		return "menue"
	if editierbar or name in VERFOLGUNG_TEXT_ROLLEN:
		return "text"
	return "steuerelement"


def verfolgungErlaubt(art: str, menues: bool, steuerelemente: bool, text: bool) -> bool:
	return bool(menues if art == "menue" else text if art == "text" else steuerelemente)


MELDUNG_DAUER_MIN = 1
MELDUNG_DAUER_MAX = 10
MELDUNG_DAUER_STANDARD = 3  # Sekunden
MELDUNG_MAX_FLAECHE = 0.4  # größere Objekte (ganzes Fenster) sind keine Meldung
MELDUNG_RAND = 5  # Prozent: liegt die Meldung schon so im Bild, bleibt die Ansicht stehen
MELDUNG_RUECK_TOLERANZ = 12  # Pixel: so weit darf die Ansicht von dem Ort abweichen, den wir eingestellt haben, und wir springen trotzdem zurück


def meldungDauer(wert) -> int:
	try:
		return int(begrenze(round(float(wert)), MELDUNG_DAUER_MIN, MELDUNG_DAUER_MAX))
	except (TypeError, ValueError, OverflowError):
		return MELDUNG_DAUER_STANDARD


def meldungRechteck(ort, bildschirmBreite: int = 0, bildschirmHoehe: int = 0):
	"""(links, oben, rechts, unten) einer Meldung aus NVDAs location (links, oben, breite, hoehe); None, wenn leer oder zu groß."""
	try:
		l, o, b, h = (int(v) for v in ort)
	except (TypeError, ValueError):
		return None
	if b <= 0 or h <= 0:
		return None
	bb, bh = (bildschirmBreite or 1920), (bildschirmHoehe or 1080)
	if b * h > MELDUNG_MAX_FLAECHE * bb * bh:
		return None
	return (l, o, l + b, o + h)


def meldungMitte(ausschnitt, rect):
	"""Neue Mitte, damit die Meldung (rect) zu sehen ist; None, wenn sie schon gut im Bild liegt. Passt sie nicht hinein, bleibt ihr Anfang (links oben) sichtbar."""
	l, o, r, u = (float(v) for v in ausschnitt)
	zl, zo, zr, zu = (float(v) for v in rect)
	if kanteMitte((l, o, r, u), (zl, zo, zr, zu), MELDUNG_RAND) is None:
		return None
	b, h = r - l, u - o
	cx = (zl + zr) / 2 if zr - zl <= b else zl + b / 2
	cy = (zo + zu) / 2 if zu - zo <= h else zo + h / 2
	return int(round(cx)), int(round(cy))


def rueckkehrNoetig(soll, jetzt, fokusAlt, fokusJetzt, mausAlt, mausJetzt, toleranz: int = MELDUNG_RUECK_TOLERANZ) -> bool:
	"""Soll die Ansicht nach einer Meldung zurückspringen? Nur, wenn der Nutzer inzwischen nichts bewegt hat: Ansicht noch dort, Fokus-Punkt gleich, Maus ruhig."""
	if jetzt is None or abs(soll[0] - jetzt[0]) > toleranz or abs(soll[1] - jetzt[1]) > toleranz:
		return False
	return fokusAlt == fokusJetzt and not mausBewegt(mausAlt, mausJetzt)


# --- Anzeigebedingung für Schreibmarke und Fokus-Rahmen ---
WANN_NAMEN = (N_("immer"), N_("nur bei Bewegung"), N_("nur in Ruhe"))
ANZEIGE_BEWEGUNG_S = 1.5  # "nur bei Bewegung": so lange nach der letzten Änderung bleibt die Markierung
ANZEIGE_RUHE_S = 0.8  # "nur in Ruhe": so lange muss alles still stehen, bis die Markierung erscheint


def wannBegrenze(wert) -> int:
	try:
		return int(begrenze(int(wert), 0, len(WANN_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


# --- Eine Markierungsfarbe und eine Markierungsstärke für Schreibmarke, Fokus-Rahmen, Lokator und Mitlesen (Umbau "schlanke Einstellungen", 28.10.) ---
# Die alten Einzelwerte (fokusRahmenFarbe, schreibmarkeFarbe, lokatorFarbe, mitlesenFarbe, fokusRahmenDicke, schreibmarkeDicke ...) bleiben in der Konfiguration,
# werden aber nicht mehr gezeigt; beim ersten Start nach dem Update leitet uebernahmeWerte die neuen Werte aus ihnen ab.
MARKIERUNG_FARBE_STANDARD = "Magenta"
MARKIERUNG_STAERKEN = (N_("dünn"), N_("mittel"), N_("dick"), N_("sehr dick"))
MARKIERUNG_STAERKE_STANDARD = 1  # mittel
MARKIERUNG_RAHMEN_PX = (2, 4, 8, 12)  # Pixel der Linie von Fokus-Rahmen und Unterstrich (bei 100 % Skalierung)
LUPE_FOLGT_NAMEN = (N_("allem (Menüs, Steuerelemente, Text)"), N_("Text und Maus"), N_("nur der Maus"))
MELDUNG_DAUER_AUTO_MIN = 2
MELDUNG_DAUER_AUTO_MAX = 6
ZEIGER_LOKATOR_HELL = 0xFFFF00  # Farbe des Zeiger-Lokators, wenn die Zeigerfarbe "Standard" ist (weiß mit schwarzem Rand)


def markierungStaerkeBegrenze(wert) -> int:
	"""Stärke 0 (dünn) bis 3 (sehr dick); Unbrauchbares ergibt mittel."""
	try:
		return int(begrenze(int(wert), 0, len(MARKIERUNG_STAERKEN) - 1))
	except (TypeError, ValueError):
		return MARKIERUNG_STAERKE_STANDARD


def markierungRahmenDicke(staerke) -> int:
	"""Linienstärke (Pixel bei 100 %) für Fokus-Rahmen, Unterstrich und Wort-Marke."""
	return MARKIERUNG_RAHMEN_PX[markierungStaerkeBegrenze(staerke)]


# --- Rahmendicke in feinen Schritten (Dirigent Runde 10, Punkt C) ---
# 0 = automatisch (nach der Markierungsstärke: 2/4/8/12 px), sonst 1 bis 16 Pixel (bei 100 % Skalierung) für ALLE NVZoom-Rahmen (Fokus-Rahmen,
# Unterstrich, Wort-Marke beim Mitlesen, Rahmen der Einfrieransicht) und - wenn gewählt - für NVDAs eigene "Visuelle Hervorhebung".
RAHMEN_DICKE_MIN = 1
RAHMEN_DICKE_MAX = 16


def rahmenDickeWahl(wert) -> int:
	"""Gespeicherter Wert: 0 (automatisch) oder 1 bis 16; Unbrauchbares ergibt 0."""
	try:
		w = int(wert)
	except (TypeError, ValueError):
		return 0
	return 0 if w <= 0 else int(begrenze(w, RAHMEN_DICKE_MIN, RAHMEN_DICKE_MAX))


def rahmenDickeWirksam(einst) -> int:
	"""Linienstärke (Pixel bei 100 %) der Rahmen: die gewählte Rahmendicke, bei "automatisch" die aus der Markierungsstärke."""
	try:
		wahl = rahmenDickeWahl(einst["rahmenDicke"])
	except (KeyError, TypeError):
		wahl = 0
	if wahl:
		return wahl
	try:
		return markierungRahmenDicke(einst["markierungStaerke"])
	except (KeyError, TypeError):
		return markierungRahmenDicke(MARKIERUNG_STAERKE_STANDARD)


def rahmenDickeNamen() -> list:
	"""Auswahlliste für Einstellungsseite und Kachel: automatisch, dann 1 bis 16 Pixel (Index = gespeicherter Wert)."""
	return [N_("automatisch")] + ["%d px" % d for d in range(RAHMEN_DICKE_MIN, RAHMEN_DICKE_MAX + 1)]


def rahmenDickeNachSchritt(einst, richtung: int) -> int:
	"""Neue Wahl nach "dünner" (-1) / "dicker" (+1): bei "automatisch" startet der Schritt bei der heute wirksamen Dicke; Ergebnis 1 bis 16."""
	w = rahmenDickeWahl(einst["rahmenDicke"]) or rahmenDickeWirksam(einst)
	return int(begrenze(w + (1 if richtung > 0 else -1), RAHMEN_DICKE_MIN, RAHMEN_DICKE_MAX))


def markierungSchreibmarkeDicke(staerke) -> float:
	"""Dicke (Ausgabe-Pixel bei 100 %) der Schreibmarke zur Stärke."""
	return float(SCHREIBMARKE_DICKEN[markierungStaerkeBegrenze(staerke)][1])


def markierungStaerkeAusRahmenDicke(dicke) -> int:
	"""Stärke, die der alten Fokus-Rahmen-Dicke (2 bis 12 Pixel) am nächsten kommt; bei Gleichstand die kleinere."""
	d = rahmenDicke(dicke)
	return min(range(len(MARKIERUNG_RAHMEN_PX)), key=lambda i: (abs(MARKIERUNG_RAHMEN_PX[i] - d), i))


def lupeFolgtBegrenze(wert) -> int:
	"""0 allem, 1 Text und Maus, 2 nur der Maus; Unbrauchbares ergibt 0."""
	try:
		return int(begrenze(int(wert), 0, len(LUPE_FOLGT_NAMEN) - 1))
	except (TypeError, ValueError):
		return 0


def lupeFolgtAusAlt(menues, steuerelemente, text) -> int:
	"""Aus den drei alten Kästchen: alle an = 0; nur Text = 1; alles aus oder Text aus = 2; Mischformen mit Text = 0."""
	m, s, t = bool(menues), bool(steuerelemente), bool(text)
	if m and s and t:
		return 0
	if t and not m and not s:
		return 1
	return 0 if t else 2


def lupeFolgtErlaubt(modus, art: str) -> bool:
	"""Darf die Lupe einem Fokus-Objekt der Art "menue", "text" oder "steuerelement" folgen?"""
	m = lupeFolgtBegrenze(modus)
	return m == 0 or (m == 1 and art == "text")


def meldungDauerAuto(laenge) -> int:
	"""Anzeigedauer einer Meldung nach der Textlänge: 2 Sekunden plus eine Sekunde je 40 Zeichen, höchstens 6."""
	try:
		n = max(0, int(laenge))
	except (TypeError, ValueError):
		n = 0
	return int(begrenze(MELDUNG_DAUER_AUTO_MIN + n // 40, MELDUNG_DAUER_AUTO_MIN, MELDUNG_DAUER_AUTO_MAX))


def zeigerLokatorFarbeAusZeiger(zeigerFarbeName) -> int:
	"""Farbe 0xRRGGBB des Zeiger-Lokators: die Füllfarbe der Zeigerfarbe (bei "Standard": gelb)."""
	fuellung, _rand = zeigerFarbeWerte(zeigerFarbeName)
	return ZEIGER_LOKATOR_HELL if fuellung in (0xFFFFFFFF, ZEIGER_INVERTIERT) else (fuellung & 0xFFFFFF)


def zeigerLokatorGroesseAusZeiger(zeigerGroesse) -> int:
	"""Größe des Zeiger-Lokators (1 bis 3) wächst mit dem Lupen-Zeiger: bis 1-fach mittel, darüber groß."""
	try:
		g = float(zeigerGroesse)
	except (TypeError, ValueError):
		g = 1.0
	return 3 if g > 1.0 else 2


def zeigerLokatorWerteAuto(art, zeigerFarbeName, zeigerGroesse, bedingung) -> tuple[int, int, int, int, int]:
	"""Argumente für lm_setzeZeigerLokator, wenn Farbe und Größe vom Zeiger kommen."""
	return (zeigerLokatorBegrenze(art), zeigerLokatorFarbeAusZeiger(zeigerFarbeName), zeigerLokatorGroesseAusZeiger(zeigerGroesse),
		ZEIGERLOKATOR_DECKKRAFT, zeigerLokatorBedingungBegrenze(bedingung))


# Werte, die nach dem Umbau fest sind (die Felder fielen weg): beim ersten Start einmal in die Konfiguration geschrieben
UEBERNAHME_FEST = {
	"schriftEntfaerben": True, "qualitaetAutomatisch": True, "schreibmarkeWann": 0, "fokusRahmenWann": 0, "lokatorBlinken": False,
	"mitlesenDeckkraft": 40, "kontextExcel": True, "kontextSuche": True, "kontextDialog": True, "kontextWord": True, "kontextNurFremd": True,
	"kontextZoom": 0.0, "schichtHinweis": True,
}


def uebernahmeWerte(alt) -> dict:
	"""Neue Schlüssel aus den alten Werten (alt: etwas mit [] und Schlüsseln, z. B. config.conf["nvZoom"] oder dict); fehlende alte Werte zählen als Standard."""
	def hole(k, standard):
		try:
			return alt[k]
		except (KeyError, TypeError):
			return standard

	neu = {
		"markierungFarbe": fokusFarbeNamen()[fokusFarbeIndex(str(hole("fokusRahmenFarbe", MARKIERUNG_FARBE_STANDARD)))],
		"markierungStaerke": markierungStaerkeAusRahmenDicke(hole("fokusRahmenDicke", FOKUS_RAHMEN_DICKE_STANDARD)),
		"lupeFolgt": lupeFolgtAusAlt(hole("folgeMenues", True), hole("folgeSteuerelemente", True), hole("folgeText", True)),
		"meldungenSpringen": bool(hole("folgeMeldungen", True)) or bool(hole("folgeTooltips", False)),
		"markierungUebernommen": True,
	}
	neu.update(UEBERNAHME_FEST)
	return neu


# --- Art des Fokus-Rahmens (wie ZoomText "Fokus-Verbesserung": Rahmen, Block, Unterstrich) ---
FOKUS_RAHMEN_ART_NAMEN = (N_("Rahmen"), N_("Block"), N_("Unterstrich"))


def fokusRahmenArtBegrenze(wert) -> int:
	"""0 Rahmen, 1 Block, 2 Unterstrich; alles Ungültige ergibt 0 (Rahmen), wie in der Maschine."""
	try:
		art = int(wert)
	except (TypeError, ValueError):
		return 0
	return art if 0 <= art < len(FOKUS_RAHMEN_ART_NAMEN) else 0


def fokusRahmenAuswahlIndex(an, art) -> int:
	"""Eintrag der Auswahl "Fokus-Rahmen" auf der Einstellungsseite: 0 aus, sonst 1 + Art (1 Rahmen, 2 Block, 3 Unterstrich)."""
	return 1 + fokusRahmenArtBegrenze(art) if an else 0


def fokusRahmenAusAuswahl(index, alteArt) -> tuple[bool, int]:
	"""(an, art) zum Eintrag der Auswahl; bei "aus" bleibt die bisherige Art gespeichert."""
	try:
		i = int(index)
	except (TypeError, ValueError):
		i = 0
	if i <= 0:
		return False, fokusRahmenArtBegrenze(alteArt)
	return True, fokusRahmenArtBegrenze(i - 1)


def anzeigeSichtbar(modus, sekundenSeitAenderung: float) -> bool:
	"""Soll die Markierung jetzt zu sehen sein? sekundenSeitAenderung = Zeit seit der letzten Bewegung (Änderung des Rechtecks)."""
	m = wannBegrenze(modus)
	if m == 1:
		return sekundenSeitAenderung < ANZEIGE_BEWEGUNG_S
	if m == 2:
		return sekundenSeitAenderung >= ANZEIGE_RUHE_S
	return True


# --- Systeminfo ---
def featureLevelText(wert) -> str:
	"""Direct3D-Feature-Level aus dem Zahlenwert der Maschine (0xB000 = 11_0 ...)."""
	namen = {0xB100: "11_1", 0xB000: "11_0", 0xA100: "10_1", 0xA000: "10_0"}
	try:
		w = int(wert)
	except (TypeError, ValueError):
		return "unbekannt"
	return namen.get(w, "noch kein Gerät" if w == 0 else f"0x{w:04X}")


def systeminfoText(nvda: str, addon: str, windows: str, dllVorhanden: bool, funktionen, qualitaet, bildschirme, einstellungen) -> str:
	"""Der Text für die Zwischenablage. funktionen: Liste (Name, vorhanden); qualitaet: dict oder None; bildschirme: Liste (links, oben, rechts, unten, Skalierung in %);
	einstellungen: dict aller NVZoom-Einstellungen. Enthält bewusst keine Pfade mit dem Benutzernamen."""
	z = ["NVZoom Systeminfo", ""]
	z.append(f"NVDA: {nvda}")
	z.append(f"Add-on: {addon}")
	z.append(f"Windows: {windows}")
	z.append("Lupenmaschine (lib\\lupenmaschine.dll): " + ("vorhanden" if dllVorhanden else "fehlt oder nicht ladbar"))
	funktionen = list(funktionen or ())
	if funktionen:
		z.append("Funktionen der Maschine: " + ", ".join(f"{n} {'ja' if da else 'nein'}" for n, da in funktionen))
	if qualitaet:
		z.append(
			f"Grafik: Feature-Level {featureLevelText(qualitaet.get('featureLevel'))}"
			+ (", einfache Darstellung" if qualitaet.get("einfach") else "")
			+ (", Software-Grafik (WARP)" if qualitaet.get("software") else "")
			+ f", Qualitätsstufe {qualitaet.get('stufe', 0)} von {qualitaet.get('hoechsteStufe', 0)}"
			+ f", Qualität automatisch {'an' if qualitaet.get('automatisch') else 'aus'}"
		)
	else:
		z.append("Grafik: nicht abfragbar")
	bildschirme = list(bildschirme or ())
	z.append(f"Bildschirme: {len(bildschirme)}")
	for i, (l, o, r, u, skala) in enumerate(bildschirme, 1):
		z.append(f"  Bildschirm {i}: {r - l} x {u - o} Pixel bei ({l}, {o}), Skalierung {skala} %")
	z.append("")
	z.append("Einstellungen:")
	for k in sorted(einstellungen or {}):
		wert = einstellungen[k]
		if isinstance(wert, (list, tuple)):
			wert = ", ".join(str(w) for w in wert) or "(leer)"
		z.append(f"  {k} = {wert}")
	return "\n".join(z)


def _selbsttestWelle1B() -> None:
	# Start
	assert [startBegrenze(w) for w in (0, 1, 2, 3, -1, "x", None, "2")] == [0, 1, 2, 2, 0, 0, 0, 2]
	assert [startSoll(m, z) for m in (0, 1, 2) for z in (False, True)] == [False, False, True, True, False, True]
	assert startSoll("x", True) is False and len(START_NAMEN) == 3
	# Zoomschritte
	assert ZOOM_FEIN == tuple(sorted(ZOOM_FEIN)) and len(set(ZOOM_FEIN)) == len(ZOOM_FEIN) and all(z in ZOOM_FEIN for z in (7.0, 14.0, 28.0, 40.0, 56.0) + ZOOM_STUFEN)
	assert ZOOM_FEIN[0] == 1.0 and ZOOM_FEIN[-1] == 64.0 and ZOOM_GROB[:3] == (1.0, 2.0, 3.0) and ZOOM_GROB[15:] == (16.0, 20.0, 24.0, 32.0, 48.0, 64.0) and len(ZOOM_GROB) == 21
	assert all(a == int(a) for a in ZOOM_GROB)  # nur ganze Zahlen
	assert naechsterZoom(4.0, True, 0) == 5.0 and naechsterZoom(4.0, False, 0) == 3.5 and naechsterZoom(6.0, True, 0) == 7.0 and naechsterZoom(12.0, True, 0) == 14.0
	assert naechsterZoom(4.0, True, 1) == 5.0 and naechsterZoom(4.0, False, 1) == 3.0 and naechsterZoom(16.0, True, 1) == 20.0 and naechsterZoom(20.0, False, 1) == 16.0
	assert naechsterZoom(4.0, True, 2) == 5.0 and naechsterZoom(5.0, False, 2) == 4.0 and naechsterZoom(1.0, True, 2) == 1.25
	# von krummen Werten aus (Gegenprobe: stufenlos bleibt krumm)
	assert naechsterZoom(1.953125, True, 0) == 2.0 and naechsterZoom(1.953125, False, 0) == 1.75 and naechsterZoom(2.2, True, 1) == 3.0 and naechsterZoom(2.2, False, 1) == 2.0
	assert naechsterZoom(3.9999, True, 0) == 5.0 and naechsterZoom(4.004, False, 0) == 3.5  # fast auf der Stufe: zählt als auf der Stufe
	assert naechsterZoom(1.953125, True, 2) == round(1.953125 * 1.25, 4) != 2.0
	# Enden
	assert naechsterZoom(64.0, True, 0) == 64.0 and naechsterZoom(1.0, False, 0) == 1.0 and naechsterZoom(64.0, True, 2) == 64.0 and naechsterZoom(1.0, False, 2) == 1.0
	assert naechsterZoom(100.0, True, 1) == 64.0 and naechsterZoom(0.2, False, 1) == 1.0 and naechsterZoom("x", True, 0) == 1.25 and naechsterZoom(None, True, 9) == 2.0
	# jede Stufe der Liste ist von unten wie von oben erreichbar, ohne Stufen auszulassen
	for modus in (0, 1):
		liste = zoomListe(modus)
		for a, b in zip(liste, liste[1:]):
			assert naechsterZoom(a, True, modus) == b and naechsterZoom(b, False, modus) == a, (modus, a, b)
	assert zoomListe(2) is None and zoomSchritteBegrenze(7) == ZOOM_EIGEN and zoomSchritteBegrenze("x") == 0
	# eigene Stufen
	assert zoomEigeneStufen("8 2 x 2 3.3 1.5") == (1.5, 2.0, 8.0) and zoomEigeneStufen("") == () and zoomEigeneStufen(None) == () and zoomEigeneText((1.0, 1.25, 16.0)) == "1 1.25 16"
	assert zoomEigeneStufen(zoomEigeneText(ZOOM_ANGEBOT)) == ZOOM_ANGEBOT and len(zoomEigeneStufen(ZOOM_EIGENE_STANDARD)) == 8 and set(ZOOM_STUFEN) <= set(ZOOM_ANGEBOT)
	assert naechsterZoom(2.0, True, 3, "2 8") == 8.0 and naechsterZoom(3.0, False, 3, "2 8") == 2.0 and naechsterZoom(2.0, True, 0, "2 8") == 2.5  # Gegenprobe: fein kennt die eigenen nicht
	assert naechsterZoom(16.0, True, 3, "2 8") == 16.0 and naechsterZoom(1.0, False, 3, "2 8") == 1.0 and naechsterZoom(2.0, True, 3, "") == 2.5  # nie in die falsche Richtung; leer = fein
	# Ausrichtung: Ansicht 960x540 bei (1440, 810)-(2400, 1350); Rand 15 % = 144 x 81
	ans = (1440, 810, 2400, 1350)
	assert kanteMitte(ans, (1900, 1000, 1901, 1001), 15) is None          # mitten drin: nichts tun
	assert kanteMitte(ans, (1590, 900, 1591, 901), 15) is None             # knapp innerhalb des Rands
	assert kanteMitte(ans, (2300, 1000, 2301, 1001), 15) == (1920 + 2301 - (2400 - 144), 1080)  # rechts über den Rand: gerade so weit, dass es am Rand liegt
	assert kanteMitte(ans, (1500, 1000, 1501, 1001), 15) == (1920 + (1500 - (1440 + 144)), 1080)
	assert kanteMitte(ans, (1900, 1300, 1901, 1301), 15) == (1920, 1080 + 1301 - (1350 - 81))
	assert kanteMitte(ans, (1900, 820, 1901, 821), 15) == (1920, 1080 + 820 - (810 + 81))
	assert kanteMitte(ans, (2500, 1300, 2501, 1301), 15)[0] > 1920 and kanteMitte(ans, (2500, 1300, 2501, 1301), 15)[1] > 1080   # beide Achsen
	# Rechteck (Schalter): ganz innen = nichts, halb draußen = ganz hineinholen
	assert kanteMitte(ans, (1700, 1000, 1900, 1100), 15) is None
	neu = kanteMitte(ans, (2250, 1000, 2450, 1100), 15)
	assert neu == (1920 + 2450 - (2400 - 144), 1080)
	# Großes Objekt (größer als der Innenbereich): Anfang sichtbar; Gegenproben
	assert kanteMitte(ans, (1600, 900, 4000, 3000), 15) is None   # Anfang liegt innen: nichts tun
	assert kanteMitte(ans, (100, 100, 4000, 3000), 15) == (1920 + 100 - (1440 + 144), 1080 + 100 - (810 + 81))
	assert kanteMitte(ans, (3000, 100, 3100, 3000), 15) is not None
	# Rand 0: erst am Ausschnittsrand; Rand 50: immer mittig
	assert kanteMitte(ans, (2399, 1000, 2400, 1001), 0) is None
	assert kanteMitte(ans, (2000, 900, 2001, 901), 50) == (2000, 900) or kanteMitte(ans, (2000, 900, 2001, 901), 50) == (2001, 901)   # Rand 50: Ziel immer in die Mitte
	assert kanteMitte(ans, (1920, 1080, 1921, 1081), 50) is None   # schon in der Mitte
	assert kanteMitte(ans, (2500, 1000, 2501, 1001), 0) == (1920 + 2501 - 2400, 1080)
	# Zielrechteck
	assert fokusZielRechteck((100, 200), (100, 200, 50, 20), True) == (100, 200, 150, 220) and fokusZielRechteck((105, 210), (100, 200, 50, 20), False) == (105, 210, 106, 211)
	assert fokusZielRechteck((100, 200), None, True) == (100, 200, 101, 201) and fokusZielRechteck((100, 200), (100, 200, 0, 0), True) == (100, 200, 101, 201)
	alt, dok = (0, 90, 300, 130), (0, 80, 1000, 900)
	assert markeMitgewandert((10, 100, 12, 120), alt, (0, 190, 300, 230), dok) == (True, (10, 200, 12, 220)) and markeMitgewandert((10, 100, 12, 120), alt, (0, 40, 300, 90), dok) == (False, None)
	assert markeMitgewandert((10, 100, 12, 120), alt, (0, 20, 300, 60), dok) == (True, None)  # hinausgescrollt: nicht über der Browserleiste zeichnen
	assert markeMitgewandert(None, alt, alt, dok) == (True, None) and markeMitgewandert(None, (0, 10, 300, 50), (0, 200, 300, 240), dok) == (False, None) and markeMitgewandert((1, 1, 2, 2), alt, None, dok) == (False, None)
	# Schreibmarke: in der mittleren Hälfte bleibt der Text stehen, darüber hinaus rückt er gerade so weit nach
	assert verfolgungsRand(True, True, 0, 15) == 25.0 == verfolgungsRand(True, True, 1, 15)
	assert verfolgungsRand(True, False, 0, 15) is None and verfolgungsRand(True, False, 1, 15) == 15 and verfolgungsRand(False, True, 0, 15) is None and verfolgungsRand(False, True, 1, 10) == 10
	assert kanteMitte((0, 0, 400, 200), (299, 100, 300, 101), 25) is None and kanteMitte((0, 0, 400, 200), (319, 100, 320, 101), 25) == (220, 100)
	assert kanteMitte((400, 0, 800, 200), (10, 120, 11, 121), 25) == (110, 100)  # neue Zeile: zurück zum Zeilenanfang
	assert ausrichtungBegrenze(1) == 1 and ausrichtungBegrenze(5) == 1 and ausrichtungBegrenze("x") == 0
	assert [ausrichtungRand(w) for w in (15, 1, 99, "x", None, 20.4)] == [15, 5, 45, 15, 15, 20]
	assert begrenzeMitte((100, 100), (0, 0, 3840, 2160), (960, 540)) == (480, 270) and begrenzeMitte((1920, 1080), (0, 0, 3840, 2160), (960, 540)) == (1920, 1080)
	assert begrenzeMitte((9000, 9000), (0, 0, 3840, 2160), (960, 540)) == (3360, 1890) and begrenzeMitte((5, 5), (0, 0, 800, 600), (800, 600)) == (400, 300)
	# Scrollen
	assert [scrollTempoStufe(w) for w in (1, 5, 0, 9, "x", None)] == [1, 5, 1, 5, 3, 3] and scrollTempoPx(3) == 600 and scrollTempoPx(1) == 150 and scrollTempoPx(5) == 2400
	assert len(SCROLL_TEMPO_PX) == 5 and list(SCROLL_TEMPO_PX) == sorted(SCROLL_TEMPO_PX)
	bs, gr = (0, 0, 3840, 2160), (960, 540)
	x, y, bew = scrollSchritt((1920, 1080), "Rechts", 600, 0.03, bs, gr)
	assert bew and abs(x - 1938) < 1e-6 and y == 1080
	x, y, bew = scrollSchritt((1920, 1080), "Hoch", 600, 0.03, bs, gr)
	assert bew and x == 1920 and abs(y - 1062) < 1e-6
	assert scrollSchritt((3360, 1080), "Rechts", 600, 0.03, bs, gr)[2] is False                    # am rechten Rand: Halt
	assert scrollSchritt((3350, 1080), "Rechts", 600, 0.03, bs, gr) == (3360.0, 1080.0, True)       # kurz davor: bis zum Rand, dann Halt im nächsten Takt
	assert scrollSchritt((480, 270), "Links", 600, 0.03, bs, gr)[2] is False and scrollSchritt((480, 270), "Hoch", 600, 0.03, bs, gr)[2] is False
	assert scrollSchritt((1920, 1080), "Rechts", 600, 5.0, bs, gr)[0] == 1920 + 60   # lange Pause: höchstens 0,1 s Weg
	assert scrollSchritt((1920, 1080), "Runter", 2400, 0.03, bs, gr)[1] == 1080 + 72
	assert scrollSchritt((480, 270), "Rechts", 600, 0.03, (0, 0, 960, 540), gr)[2] is False   # Zoom 1: nichts zu scrollen
	assert scrollSchritt((-1000, 270), "Links", 600, 0.03, (-1920, 0, 0, 1080), gr)[2] is True and scrollSchritt((-1440, 270), "Links", 600, 0.03, (-1920, 0, 0, 1080), gr)[2] is False   # zweiter Bildschirm links
	assert scrollTaste("kb:control+shift+uparrow") == ("richtung", "Hoch") and scrollTaste("kb:shift+control+uparrow") == ("richtung", "Hoch")
	assert scrollTaste("kb:control+rightarrow+shift") == ("richtung", "Rechts") and scrollTaste(("kb(desktop):control+shift+leftarrow",)) == ("richtung", "Links")
	assert scrollTaste("kb:numpadPlus") == ("tempo", 1) and scrollTaste("kb:numpadminus") == ("tempo", -1) and scrollTaste("kb:escape") == ("stopp", None)
	assert scrollTaste("kb:uparrow") is None and scrollTaste("kb:control+uparrow") is None and scrollTaste("kb:shift+uparrow") is None and scrollTaste("kb:a") is None and scrollTaste(None) is None
	assert mausBewegt((100, 100), (100, 100)) is False and mausBewegt((100, 100), (102, 99)) is False and mausBewegt((100, 100), (110, 100)) is True
	assert mausBewegt(None, (1, 1)) is False and mausBewegt((1, 1), None) is False
	assert bildschirmMitte((0, 0, 3840, 2160)) == (1920, 1080) and bildschirmMitte((-1920, 0, 0, 1080)) == (-960, 540)
	# Schicht-Tasten dieser Welle: genau einmal vergeben, in Normalform, mit Skript-Aktion
	for kennung, aktion in (("kb:control+shift+uparrow", "scrollenHoch"), ("kb:control+shift+downarrow", "scrollenRunter"), ("kb:control+shift+leftarrow", "scrollenLinks"),
		("kb:control+shift+rightarrow", "scrollenRechts"), ("kb:home", "mitteSpringen"), ("kb:g", "ansichtMerken"), ("kb:shift+g", "ansichtZurueck"), ("kb:shift+i", "systeminfoKopieren")):
		treffer = [t for t in SCHICHT_TASTEN if t.kennung == kennung]
		assert len(treffer) == 1 and treffer[0].aktion == aktion and aktion in AKTIONEN and not treffer[0].offen, kennung
		assert schichtTaste(kennung).aktion == aktion
	assert schichtTaste("kb:g+shift").aktion == "ansichtZurueck" and schichtTaste("kb:u+shift").aktion == "programmProfil" and schichtTaste("kb:u").aktion == "bedienfenster" and schichtTaste("kb:i+shift").aktion == "systeminfoKopieren" and schichtTaste("kb:control+shift+uparrow").aktion == "scrollenHoch"
	assert schichtTaste("kb:control+uparrow+shift").aktion == "scrollenHoch" and schichtTaste("kb:uparrow+shift").aktion == "verschiebenHoch" and schichtTaste("kb:i").aktion == "smartUmschalten"  # Gegenproben
	assert schichtTaste("kb:control+uparrow").aktion == "springenHoch" and schichtTaste("kb:g").aktion == "ansichtMerken"
	# Lesewerkzeuge (Welle 2C): jede Taste genau einmal, in Normalform, mit Skript-Aktion; NVDA sortiert Umschalt+Y als "kb:y+shift"
	for kennung, aktion in (("kb:q", "sprichWerkzeug"), ("kb:control+t", "textansichtUmschalten"), ("kb:y", "zoneVorlesen"),
		("kb:shift+y", "zoneWeiter"), ("kb:j", "zwischenablageLesen")):
		treffer = [t for t in SCHICHT_TASTEN if t.kennung == kennung]
		assert len(treffer) == 1 and treffer[0].aktion == aktion and aktion in AKTIONEN and not treffer[0].offen and treffer[0].inHilfe, kennung
		assert schichtTaste(kennung).aktion == aktion
	assert schichtTaste("kb:y+shift").aktion == "zoneWeiter" and schichtTaste("kb:t+control").aktion == "textansichtUmschalten" and schichtTaste("kb(desktop):Control+T").aktion == "textansichtUmschalten"
	assert NUR_MIT_LUPE <= set(AKTIONEN) and "lupeUmschalten" not in NUR_MIT_LUPE and "zoomHoeher" not in NUR_MIT_LUPE, NUR_MIT_LUPE - set(AKTIONEN)
	assert schichtTaste("kb:y").aktion == "zoneVorlesen" and schichtTaste("kb:t").aktion == "teilenUmschalten" and schichtTaste("kb:j").aktion == "zwischenablageLesen"  # Gegenproben
	# Einfrieransichten (Welle 2A): Strg+F und Umschalt+F genau einmal; F allein bleibt der Fokus-Rahmen (Gegenprobe); NVDA sortiert Umschalt+F als "kb:f+shift"
	for kennung, aktion in (("kb:control+f", "einfrierAnsichtNeu"), ("kb:shift+f", "einfrierAnsichtenAus")):
		treffer = [t for t in SCHICHT_TASTEN if t.kennung == kennung]
		assert len(treffer) == 1 and treffer[0].aktion == aktion and aktion in AKTIONEN and not treffer[0].offen and treffer[0].inHilfe, kennung
		assert schichtTaste(kennung).aktion == aktion
	assert schichtTaste("kb:f+shift").aktion == "einfrierAnsichtenAus" and schichtTaste("kb:f+control").aktion == "einfrierAnsichtNeu" and schichtTaste("kb(desktop):Control+F").aktion == "einfrierAnsichtNeu"
	assert schichtTaste("kb:f").aktion == "fokusRahmenUmschalten" and schichtTaste("kb:control+n").aktion == "einfrierenUmschalten"  # Gegenproben: F und Strg+N behalten ihre Bedeutung
	assert "Strg+F: neue Einfrieransicht" in schichtHilfeText() and "Umschalt+F: alle Einfrieransichten" in schichtHilfeText()
	assert "Q: Sprich-Werkzeug" in schichtHilfeText() and "Strg+T: Textansicht" in schichtHilfeText() and "Umschalt+Y: nächste Zone" in schichtHilfeText()
	hilfe = schichtHilfeText()
	assert "Strg+Umschalt+Pfeil hoch: Ansicht gleitet stetig" in hilfe and "Pos1: Ansicht in die Bildschirmmitte" in hilfe and "G: Ansicht merken" in hilfe
	assert "Umschalt+G: gemerkte Ansicht" in hilfe and "Umschalt+I: Systeminfo" in hilfe
	kennungen = [t.kennung for t in SCHICHT_TASTEN]
	assert len(kennungen) == len(set(kennungen)), "doppelte Schicht-Taste"
	# Jede Schicht-Aktion hat genau eine Haupttaste in der Hilfe (Zweittasten sind inHilfe=False)
	haupt: dict[str, int] = {}
	for t in SCHICHT_TASTEN:
		if t.inHilfe:
			haupt[t.aktion] = haupt.get(t.aktion, 0) + 1
	assert all(n == 1 for n in haupt.values()), {a: n for a, n in haupt.items() if n != 1}
	# Verfolgung nach Art
	assert verfolgungsArt("MENUITEM") == "menue" and verfolgungsArt("popupmenu") == "menue" and verfolgungsArt("EDITABLETEXT") == "text" and verfolgungsArt("DOCUMENT") == "text"
	assert verfolgungsArt("BUTTON") == "steuerelement" and verfolgungsArt("LISTITEM") == "steuerelement" and verfolgungsArt("") == "steuerelement" and verfolgungsArt(None) == "steuerelement"
	assert verfolgungsArt("COMBOBOX", True) == "text" and verfolgungsArt("BUTTON", False) == "steuerelement"
	assert verfolgungErlaubt("menue", True, False, False) and not verfolgungErlaubt("menue", False, True, True)
	assert verfolgungErlaubt("text", False, False, True) and not verfolgungErlaubt("text", True, True, False)
	assert verfolgungErlaubt("steuerelement", False, True, False) and not verfolgungErlaubt("steuerelement", True, False, True)
	# Meldungen
	assert [meldungDauer(w) for w in (3, 0, 99, "x", None, 2.6)] == [3, 1, 10, 3, 3, 3]
	# Markierung, Lupe folgt, Meldungsdauer, Zeiger-Lokator vom Zeiger
	assert [fokusRahmenAuswahlIndex(a, k) for a, k in ((False, 2), (True, 0), (True, 2), (True, 9))] == [0, 1, 3, 1]
	assert fokusRahmenAusAuswahl(0, 2) == (False, 2) and fokusRahmenAusAuswahl(1, 2) == (True, 0) and fokusRahmenAusAuswahl(3, 0) == (True, 2) and fokusRahmenAusAuswahl("x", 1) == (False, 1)
	# Rahmendicke (Dirigent Runde 10, Punkt C)
	assert rahmenDickeWahl(0) == 0 and rahmenDickeWahl(-3) == 0 and rahmenDickeWahl("x") == 0 and rahmenDickeWahl(7) == 7 and rahmenDickeWahl(99) == 16
	assert rahmenDickeWirksam({"rahmenDicke": 0, "markierungStaerke": 2}) == 8 and rahmenDickeWirksam({"rahmenDicke": 5, "markierungStaerke": 2}) == 5
	assert rahmenDickeWirksam({}) == 4 and rahmenDickeWirksam({"rahmenDicke": 40, "markierungStaerke": 0}) == 16
	assert len(rahmenDickeNamen()) == 17 and rahmenDickeNamen()[3] == "3 px"
	assert rahmenDickeNachSchritt({"rahmenDicke": 0, "markierungStaerke": 1}, 1) == 5 and rahmenDickeNachSchritt({"rahmenDicke": 16, "markierungStaerke": 1}, 1) == 16
	assert rahmenDickeNachSchritt({"rahmenDicke": 1, "markierungStaerke": 1}, -1) == 1 and rahmenDickeNachSchritt({"rahmenDicke": 9, "markierungStaerke": 1}, -1) == 8
	assert markierungStaerkeBegrenze("x") == 1 and markierungStaerkeBegrenze(9) == 3 and markierungStaerkeBegrenze(-1) == 0
	assert [markierungRahmenDicke(i) for i in range(4)] == [2, 4, 8, 12] and [markierungSchreibmarkeDicke(i) for i in range(4)] == [4.0, 10.0, 18.0, 28.0]
	assert [markierungStaerkeAusRahmenDicke(d) for d in (2, 3, 4, 6, 7, 8, 10, 12, "x")] == [0, 0, 1, 1, 2, 2, 2, 3, 1]
	assert lupeFolgtAusAlt(True, True, True) == 0 and lupeFolgtAusAlt(False, False, True) == 1 and lupeFolgtAusAlt(False, False, False) == 2
	assert lupeFolgtAusAlt(True, True, False) == 2 and lupeFolgtAusAlt(True, False, True) == 0
	assert lupeFolgtErlaubt(0, "menue") and lupeFolgtErlaubt(1, "text") and not lupeFolgtErlaubt(1, "menue") and not lupeFolgtErlaubt(2, "text") and lupeFolgtErlaubt("x", "steuerelement")
	assert [meldungDauerAuto(n) for n in (0, 39, 40, 120, 500, "x", None)] == [2, 2, 3, 5, 6, 2, 2]
	assert zeigerLokatorFarbeAusZeiger("Invertiert") == ZEIGER_LOKATOR_HELL and zeigerLokatorFarbeAusZeiger("Standard Weiß/Schwarz") == ZEIGER_LOKATOR_HELL and zeigerLokatorFarbeAusZeiger("Cyan/Schwarz") == 0x00FFFF
	assert zeigerLokatorGroesseAusZeiger(1.0) == 2 and zeigerLokatorGroesseAusZeiger(2.0) == 3 and zeigerLokatorGroesseAusZeiger(0.0) == 2
	assert zeigerLokatorWerteAuto(1, "Cyan/Schwarz", 2.0, 1) == (1, 0x00FFFF, 3, ZEIGERLOKATOR_DECKKRAFT, 1)
	_u = uebernahmeWerte({"fokusRahmenFarbe": "Grün", "fokusRahmenDicke": 8, "folgeMenues": False, "folgeSteuerelemente": False, "folgeText": True, "folgeMeldungen": False, "folgeTooltips": True})
	assert _u["markierungFarbe"] == "Grün" and _u["markierungStaerke"] == 2 and _u["lupeFolgt"] == 1 and _u["meldungenSpringen"] is True and _u["markierungUebernommen"] is True
	assert _u["qualitaetAutomatisch"] is True and _u["kontextExcel"] is True and uebernahmeWerte({})["markierungFarbe"] == "Magenta" and uebernahmeWerte({})["markierungStaerke"] == 1
	assert meldungRechteck((100, 200, 300, 80), 3840, 2160) == (100, 200, 400, 280) and meldungRechteck((0, 0, 0, 50)) is None and meldungRechteck(None) is None
	assert meldungRechteck((0, 0, 3840, 2160), 3840, 2160) is None and meldungRechteck((0, 0, 3000, 1500), 3840, 2160) is None and meldungRechteck((0, 0, 100, 100)) == (0, 0, 100, 100)
	assert meldungMitte(ans, (1800, 1000, 2000, 1100)) is None                       # liegt schon gut im Bild
	assert meldungMitte(ans, (3000, 1500, 3400, 1600)) == (3200, 1550)               # weit weg: Mitte der Meldung
	assert meldungMitte(ans, (1000, 500, 3000, 700)) == (1000 + 480, 600)      # breiter als die Ansicht: Anfang (links) sichtbar, Höhe mittig
	assert meldungMitte(ans, (1000, 500, 3000, 1900)) == (1480, 500 + 270)      # auch höher: Anfang links oben
	assert meldungMitte(ans, (2300, 900, 2395, 950)) is not None                     # am Rand (innerhalb des Ausschnitts, aber im Randbereich)
	soll = (3200, 1550)
	assert rueckkehrNoetig(soll, (3205, 1548), (10, 20), (10, 20), (5, 5), (5, 5)) is True
	assert rueckkehrNoetig(soll, (3205, 1548), (10, 20), (11, 20), (5, 5), (5, 5)) is False   # Fokus hat gewechselt
	assert rueckkehrNoetig(soll, (3205, 1548), (10, 20), (10, 20), (5, 5), (50, 5)) is False   # Maus bewegt
	assert rueckkehrNoetig(soll, (1000, 500), (10, 20), (10, 20), (5, 5), (5, 5)) is False    # Ansicht wurde verschoben
	assert rueckkehrNoetig(soll, None, None, None, None, None) is False
	assert rueckkehrNoetig(soll, (3200, 1550), None, None, None, None) is True
	# Anzeigebedingung
	assert [wannBegrenze(w) for w in (0, 1, 2, 3, -1, "x", None)] == [0, 1, 2, 2, 0, 0, 0] and len(WANN_NAMEN) == 3
	assert [fokusRahmenArtBegrenze(w) for w in (0, 1, 2, 3, -1, "x", None, "2")] == [0, 1, 2, 0, 0, 0, 0, 2] and len(FOKUS_RAHMEN_ART_NAMEN) == 3
	assert all(anzeigeSichtbar(0, s) for s in (0.0, 0.5, 10.0))
	assert anzeigeSichtbar(1, 0.0) and anzeigeSichtbar(1, 1.4) and not anzeigeSichtbar(1, 1.5) and not anzeigeSichtbar(1, 60.0)
	assert not anzeigeSichtbar(2, 0.0) and not anzeigeSichtbar(2, 0.79) and anzeigeSichtbar(2, 0.8) and anzeigeSichtbar(2, 60.0)
	assert anzeigeSichtbar("x", 99.0) is True
	# Systeminfo
	assert featureLevelText(0xB000) == "11_0" and featureLevelText(0xA100) == "10_1" and featureLevelText(0) == "noch kein Gerät" and featureLevelText("x") == "unbekannt"
	text = systeminfoText("2026.2", "0.1.0", "Windows 11 (10.0.26300)", True, [("Schrift neu zeichnen", True), ("Lokator", False)],
		{"featureLevel": 0xB000, "einfach": 0, "software": 0, "stufe": 0, "hoechsteStufe": 4, "automatisch": 1},
		[(0, 0, 3840, 2160, 200), (-1920, 0, 0, 1080, 100)], {"zoom": 3.0, "ausnahmen": ["calc.exe"], "ansicht": 0, "leer": []})
	for erwartet in ("NVZoom Systeminfo", "NVDA: 2026.2", "Add-on: 0.1.0", "Windows: Windows 11", "vorhanden", "Schrift neu zeichnen ja", "Lokator nein", "Feature-Level 11_0",
		"Qualitätsstufe 0 von 4", "Bildschirme: 2", "Bildschirm 1: 3840 x 2160 Pixel bei (0, 0), Skalierung 200 %", "Bildschirm 2: 1920 x 1080", "  zoom = 3.0", "  ausnahmen = calc.exe", "  leer = (leer)"):
		assert erwartet in text, erwartet
	assert text.index("  ansicht") < text.index("  zoom")   # Einstellungen sortiert
	assert "fehlt oder nicht ladbar" in systeminfoText("a", "b", "c", False, [], None, [], {}) and "Grafik: nicht abfragbar" in systeminfoText("a", "b", "c", False, [], None, [], {})
	assert "einfache Darstellung" in systeminfoText("a", "b", "c", True, [], {"featureLevel": 0xA000, "einfach": 1}, [], {})


def _selbsttestProgramme() -> None:
	"""Reiter "Programme": ja / jetzt nicht / nie."""
	J, T, N = VERGROESSERN_JA, VERGROESSERN_JETZT_NICHT, VERGROESSERN_NIE
	assert [naechsterVergroessernZustand(z) for z in (J, T, N, 7)] == [T, N, J, J]
	assert nichtVergroessert(["a.exe", "B.EXE"], ["b.exe", "c.exe", "nvda.exe"]) == ["a.exe", "b.exe", "c.exe"]
	assert vergroessernZustand("A.exe", ["a.exe"], ["a.exe"]) == N   # "nie" gewinnt
	assert vergroessernZustand("c.exe", ["a.exe"], ["c.exe"]) == T and vergroessernZustand("x.exe", ["a.exe"], ["c.exe"]) == J
	# Durchschalten ja -> jetzt nicht -> nie -> ja: immer nur in genau einer Liste
	nie, jetzt = [], []
	for erwartet in (T, N, J):
		z = naechsterVergroessernZustand(vergroessernZustand("Word.exe", nie, jetzt))
		nie, jetzt, ok = setzeVergroessern("Word.exe", z, nie, jetzt)
		assert ok and vergroessernZustand("word.exe", nie, jetzt) == erwartet, (erwartet, nie, jetzt)
		assert ("word.exe" in nie) == (erwartet == N) and ("word.exe" in jetzt) == (erwartet == T)
	# Gegenproben: NVDA, leer, unbekannter Zustand, volle Liste
	for name, zustand in (("nvda.exe", N), ("", T), ("x.exe", 5)):
		assert setzeVergroessern(name, zustand, ["a.exe"], []) == (["a.exe"], [], False)
	voll = [f"p{i}.exe" for i in range(AUSNAHMEN_MAX)]
	assert setzeVergroessern("neu.exe", T, voll[:10], voll[10:])[2] is False
	assert setzeVergroessern("p3.exe", T, voll[:10], voll[10:]) == ([x for x in voll[:10] if x != "p3.exe"], voll[10:] + ["p3.exe"], True)  # wer schon drin ist, darf wechseln
	assert setzeVergroessern("neu.exe", J, voll, [])[2] is True   # "ja" geht immer
	# T3: Vordergrundprogramm als Apps-Seite wählen
	assert teilenProgrammWahl("C:/Kamera/Tafel.EXE") == "tafel.exe"
	assert teilenProgrammWahl("nvda.exe") == "" and teilenProgrammWahl("Explorer.exe") == "" and teilenProgrammWahl("") == "" and teilenProgrammWahl(None) == ""
	assert teilenProgrammWahl("lockapp.exe") == "" and teilenProgrammWahl("winword.exe") == "winword.exe"
	# Zeilen: offene zuerst (nach Name), dann nicht offene mit "nie" oder eigenen Einstellungen; NVDA nie
	zeilen = programmZeilen([("Zeta.exe", "Z"), ("alpha.exe", "Brief"), ("nvda.exe", "NVDA"), ("ALPHA.exe", "doppelt")],
		["kamera.exe", "zeta.exe"], ["alpha.exe", "weg.exe"], ["alpha", "edge", "zeta"])
	assert [(z.name, z.offen, z.zustand, z.eigene) for z in zeilen] == [
		("alpha.exe", True, T, True), ("zeta.exe", True, N, True), ("edge.exe", False, J, True), ("kamera.exe", False, N, False)], zeilen
	assert zeilen[0].titel == "Brief"
	assert programmZeileText(zeilen[0]) == "alpha, Brief, links, nur jetzt, eigene Einstellungen"
	assert programmZeileText(zeilen[3]) == "kamera, nicht offen, links, immer"
	assert programmZeilen([], [], []) == [] and appVonProzess("C:/x/WinWord.EXE") == "winword"
	assert [z.name for z in programmZeilen([("LockApp.exe", "Sperre"), ("a.exe", "A")], [], [])] == ["a.exe"]   # Teile von Windows nicht
	assert [z.name for z in programmZeilen([], ["lockapp.exe"], [])] == ["lockapp.exe"]   # aber wer es auf "nie" hat, kann es zurückholen


# --- Fotos für "smart invertiert": Bildrechtecke, die NVDA kennt (Lesemodus), an die Maschine ---
FOTO_MAX = 64  # Obergrenze der Maschine (lm_setzeFotoRechtecke)
FOTO_MIN_KANTE = 16  # kleinere Grafiken (Symbole, Zähler) bleiben weg
FOTO_ABSTAND_S = 0.3  # höchstens alle 300 ms suchen
FOTO_ZEIT_S = 0.02  # Zeitgrenze je Durchlauf


def fotoRechteckeAusOrten(orte, bereiche, minKante: int = FOTO_MIN_KANTE, maximal: int = FOTO_MAX) -> list[tuple[int, int, int, int]]:
	"""Aus NVDA-Orten (links, oben, breite, hoehe; physische Pixel) die Foto-Rechtecke (l, t, r, b) machen.
	bereiche: Rechtecke (l, t, r, b), auf die zugeschnitten wird (Bildschirm, sichtbares Dokument); nur der Schnitt zählt. Ohne Bereich nichts.
	Unbrauchbares, Leeres, Rechtecke außerhalb und solche, die nach dem Zuschnitt kleiner als minKante sind, entfallen; Doppelte auch.
	Die größten kommen zuerst, höchstens `maximal`."""
	if not bereiche:
		return []
	grenze = bereiche[0]
	for b in bereiche[1:]:
		grenze = (max(grenze[0], b[0]), max(grenze[1], b[1]), min(grenze[2], b[2]), min(grenze[3], b[3]))
	ergebnis: list[tuple[int, int, int, int]] = []
	for ort in orte or ():
		try:
			l, t, w, h = (int(x) for x in ort)
		except (TypeError, ValueError):
			continue
		if w <= 0 or h <= 0:
			continue
		r = (max(l, grenze[0]), max(t, grenze[1]), min(l + w, grenze[2]), min(t + h, grenze[3]))
		if r[2] - r[0] < minKante or r[3] - r[1] < minKante or r in ergebnis:
			continue
		ergebnis.append(r)
	ergebnis.sort(key=lambda r: (-(r[2] - r[0]) * (r[3] - r[1]), r[1], r[0]))
	return ergebnis[:max(0, int(maximal))]


def fotoRechteckeGeaendert(alt, neu) -> bool:
	"""True, wenn die Liste neu an die Maschine geschickt werden muss (None = noch nie geschickt gilt als leer)."""
	return tuple(tuple(r) for r in (alt or ())) != tuple(tuple(r) for r in (neu or ()))


def fotoAbstandS(letzteDauerS: float) -> float:
	"""Abstand bis zum nächsten Suchlauf: normal 300 ms, nach einem langen Lauf (über die Hälfte der Zeitgrenze) 1 s."""
	return 1.0 if letzteDauerS > FOTO_ZEIT_S / 2 else FOTO_ABSTAND_S


def _selbsttestFotoRechtecke() -> None:
	grenze = [(0, 0, 1920, 1080)]
	# Umrechnen (l, t, b, h) -> (l, t, r, b); Zuschnitt; kleine weg; größte zuerst
	assert fotoRechteckeAusOrten([(10, 20, 100, 50)], grenze) == [(10, 20, 110, 70)]
	assert fotoRechteckeAusOrten([(1900, 1000, 100, 100)], grenze) == [(1900, 1000, 1920, 1080)]  # am Rand zugeschnitten
	assert fotoRechteckeAusOrten([(-50, -50, 100, 100)], grenze) == [(0, 0, 50, 50)]
	assert fotoRechteckeAusOrten([(2000, 10, 100, 100)], grenze) == []  # außerhalb
	assert fotoRechteckeAusOrten([(10, 10, 15, 100)], grenze) == []  # Gegenprobe: zu schmal (15 < 16)
	assert fotoRechteckeAusOrten([(10, 10, 16, 16)], grenze) == [(10, 10, 26, 26)]  # genau 16 bleibt
	assert fotoRechteckeAusOrten([(1910, 10, 100, 100)], grenze) == []  # nach Zuschnitt nur 10 breit
	assert fotoRechteckeAusOrten([(0, 0, 0, 50), (0, 0, -5, 50), None, ("a", 1, 2, 3), (1, 2)], grenze) == []  # Unbrauchbares
	assert fotoRechteckeAusOrten([(10, 10, 50, 50), (10, 10, 50, 50)], grenze) == [(10, 10, 60, 60)]  # Doppelte
	zwei = fotoRechteckeAusOrten([(0, 0, 20, 20), (100, 100, 300, 200)], grenze)
	assert zwei == [(100, 100, 400, 300), (0, 0, 20, 20)]  # größte zuerst
	viele = [(i * 20, 0, 18, 18) for i in range(100)]
	assert len(fotoRechteckeAusOrten(viele, grenze)) == 64 and len(fotoRechteckeAusOrten(viele, grenze, maximal=5)) == 5
	assert fotoRechteckeAusOrten(viele, grenze, maximal=0) == []
	assert fotoRechteckeAusOrten([(10, 10, 100, 100)], []) == [] and fotoRechteckeAusOrten(None, grenze) == []
	# zwei Bereiche (Bildschirm und Dokument): nur der Schnitt
	assert fotoRechteckeAusOrten([(0, 0, 500, 500)], [(0, 0, 1920, 1080), (100, 100, 300, 300)]) == [(100, 100, 300, 300)]
	# Änderung
	assert not fotoRechteckeGeaendert(None, []) and not fotoRechteckeGeaendert([(1, 2, 3, 4)], ((1, 2, 3, 4),))
	assert fotoRechteckeGeaendert([(1, 2, 3, 4)], []) and fotoRechteckeGeaendert(None, [(1, 2, 3, 4)]) and fotoRechteckeGeaendert([(1, 2, 3, 4)], [(1, 2, 3, 5)])
	assert fotoAbstandS(0.001) == FOTO_ABSTAND_S and fotoAbstandS(0.015) == 1.0


def _selbsttestSchreibmarkeSichtbar() -> None:
	# Ansicht 1080 hoch / Zoom 16 = 67,5 Desktop-Pixel; Schreibmarke 30 hoch (vergrößert 480 = fast halber Bildschirm, Oberkante 500 in der Mitte)
	h = 1080 / 16
	y = schreibmarkeGanzSichtbar(500, (100, 500, 102, 530), h)
	assert abs((y + h / 2 - h * SCHREIBMARKE_RAND) - 530) <= 1, y   # Unterkante am unteren Rand (mit Abstand)
	assert 500 >= y - h / 2   # Oberkante bleibt sichtbar
	# Gegenprobe: kleine Schreibmarke bei Zoom 2 (20 von 540 = 4 %) - nichts ändert sich; knapp unter der Grenze auch nicht
	assert schreibmarkeGanzSichtbar(500, (100, 500, 102, 520), 540) == 500
	assert schreibmarkeGanzSichtbar(500, (100, 500, 102, 516), 67.5) == 500
	# höher als die Ansicht: Unterkante gilt
	y = schreibmarkeGanzSichtbar(500, (100, 500, 102, 600), 60)
	assert abs((y + 30 - 60 * SCHREIBMARKE_RAND) - 600) <= 1, y
	# oben abgeschnitten (Mitte weit unter der Schreibmarke): Oberkante an den oberen Rand
	y = schreibmarkeGanzSichtbar(560, (100, 500, 102, 510), 100)
	assert abs((y - 50 + 100 * SCHREIBMARKE_RAND) - 500) <= 1, y
	# Unbrauchbares: unverändert
	assert schreibmarkeGanzSichtbar(500, None, 100) == 500 and schreibmarkeGanzSichtbar(500, (0, 10, 0, 5), 100) == 500 and schreibmarkeGanzSichtbar(500, (0, 1, 0, 5), 0) == 500


if __name__ == "__main__":
	_selbsttest()
	_selbsttestTeilung()
	_selbsttestTextNeu()
	_selbsttestWelle1B()
	_selbsttestProgramme()
	_selbsttestSchreibmarkeSichtbar()
	_selbsttestFotoRechtecke()
	_selbsttestStartmenue()
	print("logik.py: alle Prüfungen bestanden")
