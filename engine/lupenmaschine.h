// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Technik-Probe 1: Grafik-Maschine
// Vergrößert den Hauptbildschirm über die Grafikkarte (Desktop Duplication + Direct3D 11)
// und zeichnet einen eigenen, großen Mauszeiger.
// Schmale C-Schnittstelle, damit NVDA (Python/ctypes) und das Testprogramm sie gleich nutzen.
#pragma once
#include <stdint.h>

#ifdef LM_BAUEN
#define LM_API extern "C" __declspec(dllexport)
#else
#define LM_API extern "C" __declspec(dllimport)
#endif

enum LmFilter { LM_FILTER_NORMAL = 0, LM_FILTER_INVERTIERT = 1, LM_FILTER_GRAU = 2, LM_FILTER_ZWEIFARBIG = 3, LM_FILTER_SMART = 4, LM_FILTER_HELLIGKEIT_INVERTIERT = 5, LM_FILTER_VERLAUF = 6, LM_FILTER_ANZAHL = 7 };
enum LmGlaettung { LM_GLAETTUNG_AUS = 0, LM_GLAETTUNG_BILINEAR = 1, LM_GLAETTUNG_BIKUBISCH = 2, LM_GLAETTUNG_KANTENSCHARF = 3, LM_GLAETTUNG_ANZAHL = 4 };

typedef struct LmMesswerte {
	uint64_t bilder;          // gezeichnete Bilder seit Start
	uint64_t neueInhalte;     // Bilder, in denen sich der Bildschirm geändert hat
	double bilderJeSekunde;   // über die letzte Sekunde
	double zeichenzeitMs;     // Mittel: Erfassen bis Present (Prozessor-Seite)
	double zeichenzeitMaxMs;  // Höchstwert in der letzten Sekunde
	int32_t breite, hoehe;    // Bildschirm in Pixeln
	int32_t fehler;           // letzter HRESULT, 0 = alles gut
	int32_t neustarts;        // wie oft die Bildschirm-Erfassung neu aufgebaut wurde
} LmMesswerte;

// Startet die Lupe in einem eigenen Faden. 0 = gut, sonst HRESULT.
LM_API int lm_start(float zoom);
LM_API void lm_stop(void);
LM_API int lm_aktiv(void);
LM_API double lm_holeFadenZeitMs(void);   // Prozessorzeit des Zeichenfadens (ms) - für Leistungsmessungen

LM_API void lm_setzeZoom(float zoom);      // 1.0 bis 64.0, stufenlos
LM_API float lm_holeZoom(void);
LM_API void lm_setzeFilter(int filter);    // LmFilter
// Filter 6 "Verlauf" (0.9.5): die Helligkeit 0..1 mischt weich zwischen den beiden Farben von lm_setzeZweifarbig (0 = Schriftfarbe, 1 = Grundfarbe). Kein Schwellwert,
// keine Umgebung - also auch keine Flecken. "Einfärben" ist derselbe Filter mit Schwarz als Schriftfarbe.
LM_API int lm_kannFilter(int filter);      // 1 = diese Maschine kennt den Filter (0 .. LM_FILTER_ANZAHL-1; Filter 5 "Helligkeit invertiert" gilt in allen Glättungen und im Rückfall "einfach"); älteren Maschinen fehlt der Export
LM_API void lm_setzeGlaettung(int art);    // LmGlaettung
// Glättungsstufen:
//   AUS (0)         jedes Quellpixel als harter Block (Treppen).
//   BILINEAR (1)    weich, etwas unscharf.
//   BIKUBISCH (2)   Catmull-Rom: glatte Schrägen, Kanten ca. ein halbes bis ein Quellpixel weich (wirkt bei starkem Zoom unscharf).
//   KANTENSCHARF (3) kantenerhaltend, besser als "ClearSharp" bei ZoomText: Kanten sind nur etwa EIN Ausgabe-Pixel breit (bei jedem Zoom;
//                   bikubisch wird bei 16-fach ca. 12 Pixel weich), Schrägen und Rundungen trotzdem glatt (Treppenmaß einer 1-Pixel-Linie
//                   unter 0,08 Quellpixel; ohne Glättung 0,28, bikubisch 0,19, ZoomText 0,11). So geht es: (1) einmal je neuem Bildschirmbild
//                   rechnet die Grafikkarte Vorstufen: Richtung und Gleichmäßigkeit der Kanten (Strukturtensor), dann eine Glättung NUR
//                   ENTLANG der Kante - Treppenstufen verschwimmen zu einer Geraden, quer zur Kante bleibt alles scharf; (2) je Ausgabe-Pixel
//                   wird zwischen den zwei lokalen Tonfarben (Tinte/Papier, auch Gelb auf Blau) an der Kontur steil umgeschaltet. Der Übergang
//                   hat Breite ~1 Ausgabe-Pixel (leichtes Antialiasing, keine Treppchen), es gibt keine Überschwinger/Halos. Foto-Schutz: wo die
//                   Umgebung nicht zweitönig ist (Verläufe, Fotos, Rauschen, niedriger Kontrast) fällt die Stufe weich auf Bikubisch zurück.
//                   Unter 2-fach blendet sie aus (bei 1-fach pixelgenau das Original). Kostet etwas mehr Grafikkarte, hält 60 Bilder/s auf 4K.
// ClearType-Säume entfernen (Standard: an, gilt für ALLE Glättungsstufen einschließlich "aus"): ClearType färbt Schriftränder
// waagrecht ein (RGB-Subpixel); vergrößert werden daraus bunte Ränder. Mit an=1 werden Quellpixel, die in einer grauen Schrift-
// Umgebung liegen (waagrechte Nachbarschaft: alle Farbkanäle wechseln gleich stark, im Mittel grau) aber selbst farbig sind,
// durch ihr Helligkeitsmittel (R+G+B)/3 ersetzt - VOR der Interpolation. Echte Farben (rote Schrift, Fotos, Farbflächen) bleiben unberührt.
LM_API void lm_setzeSchriftEntfaerben(int an);
LM_API void lm_setzeZeigerGroesse(float faktor); // 1.0 = mit dem Zoom mitwachsen, höchstens 6 (bis 0.9.4: 4), 0 = eigener Zeiger aus
LM_API int lm_zeigerBisBewegungAus(void);       // eigenen Zeiger ausblenden, bis die Maus sich bewegt (beim Tippen; 1 = war sichtbar)
LM_API int lm_holeZeigerBisBewegungAus(void);   // 1 = gerade so ausgeblendet
// Echten Windows-Zeiger über der Lupe ausblenden (Standard 1; der eigene Zeiger ersetzt ihn, sonst sieht man ihn doppelt). Nur wenn der eigene gezeichnet wird.
LM_API void lm_setzeSystemZeigerAusblenden(int an);
LM_API int lm_holeSystemZeigerVersteckt(void);   // 1 = der echte Zeiger ist gerade ausgeblendet
LM_API int lm_holeUntergeschoben(void);          // Zähler: so oft hat der Fadenhaken ein Fenster des lm_start-Fadens (NVDA-Menü) sofort unter die Lupe geschoben
LM_API int lm_holeVornProtokoll(char* aus, int laenge);   // Fehlersuche: letzte 64 Ereignisse des Vorn-Hakens als Text (leert das Protokoll)
LM_API int lm_holeNachVornGeholt(void);          // Zähler: so oft hat sich die Lupe vor ein fremdes Fenster (NVDA-Menü, Bedienfenster) geholt
// NVDA meldet einen Punkt (Fokus, Schreibmarke). Bis zur nächsten Mausbewegung folgt die Lupe diesem Punkt.
LM_API void lm_setzeFokus(int x, int y);
LM_API void lm_holeMesswerte(LmMesswerte* aus);
// Speichert das nächste gezeichnete Bild als BMP (für Bildvergleiche). Pfad als UTF-16.
LM_API void lm_speichereBild(const wchar_t* pfad);

// Lesezeile: ein Streifen am unteren Bildschirmrand, der Text NEU zeichnet (DirectWrite) statt Pixel zu
// vergrößern - gestochen scharf in jeder Größe. NVDA liefert den Text (Zeile an der Schreibmarke, Fokus).
// text = nullptr oder "" blendet den Streifen aus. hoeheAnteil: Anteil der Bildschirmhöhe (0.05 bis 0.5).
// schriftHoehe: Schrift in Pixeln (0 = passend zum Streifen). Farben als 0xRRGGBB.
// markeAnfang/markeLaenge: Zeichenbereich, der hervorgehoben wird (z. B. das Wort an der Schreibmarke), -1 = keiner.
LM_API void lm_setzeLesezeile(const wchar_t* text, int markeAnfang, int markeLaenge);
LM_API void lm_setzeLesezeilenAussehen(float hoeheAnteil, float schriftHoehe, uint32_t schrift, uint32_t grund, uint32_t marke, const wchar_t* schriftart);
// Hinweis-Plakette oben in der Mitte der Ausgabe (Lupen-Schicht offen): text leer/NULL = aus; Farben 0xRRGGBB. lm_holeHinweis: 1, wenn sie im letzten Bild gezeichnet wurde (rechteck4: links, oben, rechts, unten in Ausgabe-Pixeln).
LM_API void lm_setzeHinweis(const wchar_t* text, uint32_t schrift, uint32_t grund);
LM_API int lm_holeHinweis(int* rechteck4);

// Holt den Mauszeiger in die Mitte der vergrößerten Ansicht (damit Klicks dort ankommen, wo man hinschaut).
LM_API void lm_mausInDieAnsicht(void);

// Mehrere Bildschirme: Anzahl der an den Desktop angeschlossenen Ausgänge über alle Grafikkarten (Adapter).
// Die Lupe arbeitet auf dem Bildschirm, in dem der verfolgte Punkt liegt (Fokus-Punkt aus lm_setzeFokus,
// sonst die Maus). Wandert der Punkt auf einen anderen Bildschirm, baut die Maschine die Erfassung dort neu auf
// (Gerät auf dem Adapter des Ausgangs, Fenster auf dessen Rechteck); das Fenster flackert dabei kurz.
// Punkte außerhalb aller Bildschirme gehören zum nächstgelegenen. Koordinaten: Desktop, physische Pixel.
// Dicken von Fokus-Rahmen und Schreibmarke nach der DPI des Bildschirms der Lupe rechnen (1) oder wie gegeben lassen (0, Standard); gegebene Werte gelten für 100 %.
LM_API void lm_setzeDickenNachDpi(int an);
// DPI des Bildschirms, auf dem die Lupe gerade arbeitet (96 = 100 %).
LM_API int lm_holeBildschirmDpi(void);
LM_API int lm_holeBildschirmAnzahl(void);
// Auf welchem Bildschirm arbeitet die Maschine gerade? nr = Nummer in der Liste (-1: nicht dabei), rechteck4 = links, oben, rechts, unten (Desktop),
// wechsel = wie oft sie seit dem Laden den Bildschirm gewechselt hat, schein = Nummer des Schein-Bildschirms (-1: echter Bildschirm). Rückgabe 1, sobald ein Bildschirm aufgebaut ist.
LM_API int lm_holeBildschirm(int* nr, int* rechteck4, int* wechsel, int* schein);
// Eintrag i der Bildschirmliste (wie lm_holeBildschirmAnzahl zählt): Rechteck und Schein-Nummer (-1 = echt). Rückgabe 0, wenn es ihn nicht gibt.
// TEST: Umgebungsvariable FREIELUPE_TEST_BILDSCHIRME teilt den Hauptbildschirm in Schein-Bildschirme ("2" = links/rechts, "2h" = oben/unten,
// "l,t,r,b;l,t,r,b" = Rechtecke relativ zur Ecke des Ausgangs). Ohne die Variable ändert sich nichts.
LM_API int lm_holeBildschirmEintrag(int i, int* rechteck4, int* schein);

// Maus beim Fokus mitführen: 0 = aus (Standard), 1 = an. Wenn an, setzt die Maschine bei jeder Fokus-Meldung
// die echte Maus auf den (auf den Bildschirm begrenzten) Fokus-Punkt, damit Klicks dort ankommen, wo die Lupe hinzeigt.
// Diese eigene Mausbewegung zählt nicht als Benutzer-Bewegung (die Lupe bleibt beim Fokus).
// (Das Setzen geschieht im Zeichenfaden, kurz nach dem Aufruf - nicht im Aufrufer.)
LM_API void lm_setzeMausMitfuehren(int an);

// Fokus-Rahmen: ein farbiger Rahmen AUSSEN um das Objekt mit dem NVDA-Fokus, gezeichnet in der vergrößerten Ansicht
// (die Strichstärke wächst nicht mit dem Zoom mit) - über dem Bild, unter dem eigenen Zeiger und der Lesezeile.
// Filter färben ihn nicht um. Rechteck in Desktop-Koordinaten (physische Pixel), rechts/unten ausgeschlossen;
// rechts<=links oder unten<=oben = kein Rahmen. Die Maschine rechnet auf den aktuellen Bildschirm um.
LM_API void lm_setzeFokusRahmen(int links, int oben, int rechts, int unten);
// Farbe 0xRRGGBB (Standard Magenta 0xFF00FF), Dicke in Pixeln der Ausgabe (1 bis 64, Standard 4).
LM_API void lm_setzeFokusRahmenAussehen(uint32_t farbe, float dicke);
// Art des Fokus-Rahmens: 0 Rahmen (Standard, außen um das Objekt), 1 Block (halbdurchsichtige Fläche in der Rahmenfarbe über dem Objekt,
// Deckkraft 38 %), 2 Unterstrich (Balken in Rahmenfarbe und -dicke direkt unter der Unterkante, über die Breite des Objekts). Ungültig = 0.
LM_API void lm_setzeFokusRahmenArt(int art);
LM_API int lm_holeFokusRahmenArt(void);

// Sanftes Gleiten: springt der Fokus-Punkt (lm_setzeFokus), gleitet die Ansicht in so vielen Millisekunden
// (Ease-out) zum neuen Ort. 0 = harter Sprung. Standard 150. Die Maus-Verfolgung bleibt immer unmittelbar.
LM_API void lm_setzeGleiten(int millisekunden);

// Farben des Filters "zweifarbig" als 0xRRGGBB. Standard: Schrift gelb (0xFFEB1A), Grund dunkelblau (0x001459).
LM_API void lm_setzeZweifarbig(uint32_t schrift, uint32_t grund);

// Selbsttest ohne Bildschirm und ohne Fenster: zeichnet ein Testbild mit Schrift (GDI),
// vergrößert es mit jeder Glättung und jedem Filter über dieselben Shader wie die Lupe
// (Software-Grafik WARP, läuft auch in einer gesperrten Sitzung) und legt die Ergebnisse
// als BMP in `ordner` ab. Schreibt `ordner\\selbsttest.txt` mit Messwerten.
// Rückgabe: Anzahl fehlgeschlagener Prüfungen (0 = alles gut), negativ = HRESULT-Fehler beim Aufbau.
LM_API int lm_selbsttest(const wchar_t* ordner);

// Smarte Invertierung offline auf einer BMP-Datei (24/32 Bit): `ein` ist die Quelle, `aus` bekommt das smart gefilterte Bild (Zoom 1, unsichtbar, WARP).
// Dazu `<aus>-ohne-fuellen.bmp`, `-invertiert.bmp`, `-maske.bmp` und `<aus>.txt`. Rückgabe 0 = gut.
LM_API int lm_smartDatei(const wchar_t* ein, const wchar_t* aus);

// Ausnahmen (Vollbild-Lupe mit Löchern): Fenster, die NICHT vergrößert werden sollen (z. B. die App einer Dokumentenkamera,
// die ihr Bild selbst vergrößert). anzahl Rechtecke je (links, oben, rechts, unten) in Desktop-Koordinaten (physische Pixel),
// rechts/unten ausgeschlossen; höchstens 16 (mehr werden ignoriert), anzahl 0 = keine.
// Wirkung: (a) das Lupenfenster bekommt dort Löcher - man sieht das echte Fenster 1:1; (b) in der vergrößerten Ansicht erscheinen
// Quell-Bereiche, die in einer Ausnahme liegen, als ruhige dunkle Fläche (0x202020, vom Filter unberührt);
// (c) steht die Maus in einer Ausnahme, pausiert die Verfolgung; ein Fokus-Punkt in einer Ausnahme wird ignoriert;
// Maus-Mitführen setzt die Maus nie in eine Ausnahme.
LM_API void lm_setzeAusnahmen(const int32_t* rechtecke, int anzahl);
// 18.12.2026: Bildrechtecke, die NVDA kennt (Grafiken im Browser ...): je (links, oben, rechts, unten) in Desktop-Koordinaten (physische Pixel), rechts/unten ausgeschlossen,
// höchstens 64 (mehr ignoriert), anzahl 0 = keine; ersetzt die vorige Liste. Bei smart invertiert gelten die Quellpixel darin sicher als Foto (nicht invertiert), ohne Mindestgröße.
// Wirkt im nächsten Bild; ist smart aus, kostet es nichts.
LM_API void lm_setzeFotoRechtecke(const int32_t* rechtecke, int anzahl);

// Ansicht: art 0 = Vollbild, 1 = angedockt links, 2 = rechts, 3 = oben, 4 = unten, 5 = Lupenfenster, 6 = Zeilenlupe (siehe Etappe B unten; andere Werte = 0).
// anteil = Anteil des Bildschirms für die Lupe (0.2 bis 0.8). Angedockt belegt die Lupe nur diesen Streifen, als AppBar beim
// Explorer angemeldet (maximierte Fenster rücken in den Rest). Der Rest bleibt unvergrößert sichtbar; die Lupe zeigt den
// Ausschnitt um Fokus/Maus aus dem restlichen Bildschirm (der Streifen selbst ist dunkel). Die Lesezeile liegt im Streifen.
// Beim Stoppen und bei Fehlern wird die AppBar immer abgemeldet.
LM_API void lm_setzeAnsicht(int art, float anteil);
// Lupen-Bereich (16.11.2026, "Apps-Seite" der Teilung): die Lupe arbeitet nur im Rechteck (Desktop, physische Pixel, rechts/unten ausgeschlossen), als wäre es
// ein eigener Bildschirm - Lupenfenster, Erfassung, Maus- und Fokus-Grenzen. Der Rest des Ausgangs bleibt unvergrößert sichtbar und bedienbar; eine Maus dort
// lässt die Lupe im Bereich. Muss ganz in EINEM Ausgang liegen, sonst wirkungslos. rechts <= links oder unten <= oben = aus. Die Maschine baut sofort neu auf.
LM_API void lm_setzeLupenBereich(int links, int oben, int rechts, int unten);

// Nur ein Bildschirm vergrößern (14.12.2026): Rechteck des Bildschirms in Desktop-Pixeln (auch ein Schein-Bildschirm der Test-Simulation). Die Lupe liegt nur dort;
// die anderen Bildschirme werden nie vergrößert und nie verdeckt. Maus oder Fokus auf einem anderen Bildschirm halten die Lupe an (sie zeigt weiter die letzte Stelle,
// der eigene Zeiger fehlt im Lupenbild, der echte ist dort normal). Passt kein angeschlossener Bildschirm zum Rechteck, gilt wie "alle". Leer (rechts <= links) = alle.
// Die Maschine wechselt gleich auf den Bildschirm. lm_holeNurBildschirm: 1 = wirksam (die Liste enthält nur Bildschirme im Rechteck), 0 = nicht; rechteck4 = gesetztes Rechteck.
LM_API void lm_setzeNurBildschirm(int links, int oben, int rechts, int unten);
LM_API int lm_holeNurBildschirm(int* rechteck4);

// ---------- Etappe A: Farbverbesserung, Zeiger, Schreibmarke ----------

// Filter LM_FILTER_SMART (4) = smarte Invertierung: Text, Flächen und Oberflächen (zweitönige Umgebung, ruhige Flächen) werden invertiert,
// Fotos und Bilder (viele Farben, Verläufe, Rauschen in der Umgebung von etwa 50 Quellpixeln) bleiben unverändert; dazwischen weicher Übergang.

// Farbanpassung, nach dem Farbfilter angewendet (gilt für jeden Filter). helligkeit -1..1 (0 = neutral, wird zu jedem Farbkanal addiert),
// kontrast 0,25..4 (1 = neutral, um die Mitte 0,5), saettigung 0..2 (1 = neutral, 0 = grau). Neutral (0, 1, 1) ändert kein Pixel.
LM_API void lm_setzeFarbanpassung(float helligkeit, float kontrast, float saettigung);
// Tönung (nach der Farbanpassung): jedes Pixel wird um `staerke` (0..1, 0 = aus) zu seiner Helligkeit in der Farbe `farbe` (0xRRGGBB, auf den
// größten Farbkanal 1 gebracht) gemischt, z. B. Sepia. Bei staerke 0 ändert sich kein Pixel.
LM_API void lm_setzeToenung(uint32_t farbe, float staerke);
// Eigener Mauszeiger in diesen Farben (0xRRGGBB): die schwarzen Zeigerpixel bekommen `rand`, die weißen `fuellung`, dazwischen Mischtöne.
// 0xFFFFFFFF = Standard (Weiß/Schwarz); steht nur ein Wert auf 0xFFFFFFFF, gilt für ihn Weiß (Füllung) bzw. Schwarz (Rand).
LM_API void lm_setzeZeigerFarbe(uint32_t fuellung, uint32_t rand);
// Zeiger-Finder: schrumpfende Ringe (weiß mit schwarzem Rand) um den Zeiger, in Ausgabe-Pixeln, über allem (auch über Lesezeile und
// Zeiger), so viele Millisekunden lang (1 bis 5000), danach weg. Ein neuer Aufruf startet neu; 0 oder weniger beendet sofort.
LM_API void lm_zeigerFinden(int millisekunden);
// Schreibmarke hervorheben: Rechteck der Schreibmarke in Desktop-Koordinaten (physische Pixel), rechts/unten ausgeschlossen;
// rechts<=links oder unten<=oben = keine Schreibmarke. Gezeichnet in Ausgabe-Pixeln über dem Bild und dem Fokus-Rahmen, unter dem eigenen
// Zeiger und der Lesezeile; Filter färben nicht um. Die Maschine rechnet auf den aktuellen Bildschirm um.
LM_API void lm_setzeSchreibmarke(int links, int oben, int rechts, int unten);
// Aussehen: art 0 = aus, 1 = Balken (senkrechte Linie der Dicke `dicke` Ausgabe-Pixel auf der Höhe der Schreibmarke), 2 = Keile (je ein
// Dreieck oben und unten, das auf die Schreibmarke zeigt; Größe wächst mit der Dicke), 3 = Rahmen (Ring der Dicke `dicke` um die Schreibmarke),
// 4 = ein Keil (nur der untere), 5 = Kreis um die Schreibmarke (Dicke `dicke`; beides ab 0.9.5).
// Farbe 0xRRGGBB (Standard Rot 0xFF2020), Dicke 1 bis 64 (Standard 4). Andere Arten gelten als 0.
LM_API void lm_setzeSchreibmarkenAussehen(int art, uint32_t farbe, float dicke);

// ---------- Etappe B: Lupenfenster, Zeilenlupe, Übersicht, Einfrieren, Mausrad-Zoom ----------

// lm_setzeAnsicht (siehe oben) kennt zwei weitere Arten, beide ohne AppBar (der Rest des Bildschirms bleibt 1:1 sichtbar und bedienbar,
// das Lupenfenster hat als Fenster-Region nur sein Rechteck):
//   5 = Lupenfenster (Linse): Rechteck mit anteil x Bildschirmbreite UND -höhe (Seitenverhältnis wie der Bildschirm; anteil 0,1 bis 0,8),
//       um die Maus zentriert und ganz in den Bildschirm geschoben, folgt der Maus (bei Fokus-Verfolgung dem Fokus, ohne Gleiten: das Fenster springt mit).
//       Die Linse zeigt vergrößert, was unter ihr liegt, "an Ort und Stelle" wie ZoomText Lens: der Punkt unter der Maus liegt in der Linse an
//       derselben Stelle wie auf dem Bildschirm (Linse in der Bildschirmmitte: Punkt in der Linsenmitte; am Rand rückt er zum Linsenrand).
//       Rahmen: 2 Ausgabe-Pixel, Farbe wie der Fokus-Rahmen (lm_setzeFokusRahmenAussehen, Standard Magenta).
//   6 = Zeilenlupe: Streifen in voller Breite, Höhe anteil x Bildschirmhöhe (0,05 bis 0,8), liegt senkrecht um die Maus (folgt ihr), zeigt die Zeile
//       um die Maus vergrößert (waagrecht wie die Maus, "an Ort und Stelle" wie die Linse), gleicher Rahmen.
// Ausnahmen (lm_setzeAusnahmen) gelten weiter (Löcher im Fenster, Verfolgung pausiert in einer Ausnahme). Die Lesezeile liegt unten in der Linse/Zeile.

// Übersicht: an = 1 zeigt den ganzen Bildschirm 1-fach (in Linse/Zeile/angedockt passend verkleinert, Rest dunkel) mit einem Rahmen (3 Pixel, Farbe wie
// der Fokus-Rahmen) um den Ausschnitt, den die Lupe bei dem heutigen Zoom zeigen würde. Der Rahmen ist um die Maus (bzw. den Fokus-Punkt) zentriert
// und auf den Bildschirm begrenzt, er folgt der Maus. an = 0: die Lupe springt an den Ort des letzten Rahmens (alter Zoom): bei Maus-Verfolgung wird die
// Maus dorthin gesetzt, wo die Lupe genau diesen Ausschnitt zeigt (die Ansicht springt danach nicht zurück); bei Fokus-Verfolgung wird die Rahmenmitte
// der neue Fokus-Punkt.
LM_API void lm_uebersicht(int an);

// Einfrieren: an = 1 hält den Ausschnitt an (Maus- und Fokus-Verfolgung aus, bei Linse/Zeile bleibt auch das Fenster stehen, Fokus-Meldungen werden
// ignoriert), das Bild darin bleibt live (der Inhalt aktualisiert sich weiter). an = 0: Verfolgung wieder an.
LM_API void lm_einfrieren(int an);

// Zoom mit dem Mausrad: modifikatoren = Bitmaske 1 Strg, 2 Alt, 4 Umschalt, 8 Win (0 = aus, Standard). Wird das Mausrad gedreht und sind GENAU diese
// Modifikatoren gedrückt (GetAsyncKeyState), ändert die Lupe den Zoom in Schritten von 1,25 (1 bis 64; Rad weg vom Benutzer = hinein) und das Ereignis
// wird geschluckt (geht nicht an das Fenster darunter). Der Haken (WH_MOUSE_LL) läuft in einem eigenen, sonst schlafenden Faden (kein Eingriff in den
// Zeichenfaden, keine Mausverzögerung), steht nur, solange die Lupe läuft und eine Maske gesetzt ist, und wird von lm_stop (und bei Maske 0) sicher entfernt.
// Zoomänderungen sind über lm_holeZoom zu erkennen.
LM_API void lm_setzeRadZoom(int modifikatoren);


// ---------- Startzeit und Shader-Zwischenspeicher ----------
// Die Shader (HLSL) werden nicht bei jedem Start neu übersetzt: Bytecode liegt im Arbeitsspeicher und als <hash>.cso in
// %LOCALAPPDATA%\FreieLupe\shader (Hash über Quelltext, Eintrittspunkt, Flags, Makros, Fassung und Version des Übersetzers; beschädigte oder
// alte Dateien werden ignoriert und ersetzt). Beim Start werden zuerst nur die schlanken Shader (Vollbild-Vergrößerung ohne "kantenscharf",
// Zeiger, Rahmen, Überlagerungen) gebraucht und abgewartet; die schweren (kantenscharf mit Vorstufen, Schrift-Raster, Foto-Vorstufe) werden in
// Hintergrundfäden übersetzt und vom Zeichenfaden angelegt, sobald sie fertig sind. Bis dahin zeichnet "kantenscharf" wie "bikubisch" (und die
// smarte Invertierung wie "normal"); danach springt das Bild von allein auf die volle Qualität.
typedef struct LmStartzeiten {
	double ersteBildMs;       // lm_start (Aufruf) bis das erste vergrößerte Bild gezeichnet ist (Present), -1 = noch nicht
	double vollMs;            // lm_start bis alle Shader bereit sind (volle Qualität), -1 = noch nicht
	double schlankMs;         // lm_start bis die schlanken Shader angelegt sind (Ende des Shader-Aufbaus, der den ersten Frame blockiert)
	int32_t uebersetzt;       // Shader dieses Starts, die wirklich übersetzt werden mussten
	int32_t vonPlatte;        // ... aus dem Festplatten-Zwischenspeicher geladen
	int32_t ausSpeicher;      // ... aus dem Arbeitsspeicher (früherer Start im selben Prozess)
} LmStartzeiten;
LM_API void lm_holeStartzeiten(LmStartzeiten* aus);
// Ordner des Festplatten-Zwischenspeichers (UTF-16). nullptr oder "" = Standard %LOCALAPPDATA%\FreieLupe\shader. Leert auch den Arbeitsspeicher-
// Zwischenspeicher (Messungen). Vor lm_start aufrufen.
LM_API void lm_setzeShaderOrdner(const wchar_t* ordner);
// Zeilen "Name; Dauer in ms; Herkunft (u übersetzt, p Platte, s Speicher)" der Shader seit dem letzten lm_start (UTF-8). Rückgabe: Länge (ohne Ende-Zeichen).
LM_API int lm_holeShaderBericht(char* puffer, int groesse);
// Unsichtbare Startmessung: wie lm_start, aber ohne Fenster und ohne Bildschirm-Erfassung, auf der echten Grafikkarte in ein Offscreen-Ziel B x H.
// aus (5 Werte, Millisekunden seit dem Aufruf): [0] schlanke Shader angelegt (ab hier ist ein Bild möglich), [1] erstes Bild fertig auf der Grafikkarte,
// [2] alle Shader bereit (volle Qualität), [3] erstes kantenscharf-Bild fertig, [4] Grafikgerät angelegt. Rückgabe 0 = gut.
LM_API int lm_messeStart(double* aus, int B, int H);

// ---------- Zeitdetail für Messläufe (aus: Standard) ----------
// Mit lm_setzeZeitdetail(1) misst die Maschine zusätzlich je Sekunde: Wartezeit in Present, größten Abstand zwischen zwei Bildern, Anzahl Abstände über 25 ms
// (= ausgelassene Bildwechsel bei 60 Hz) und die GPU-Zeit je Bild (Zeitstempel-Abfragen). lm_holeZeitdetail liefert die letzte volle Sekunde.
typedef struct LmZeitdetail {
	double presentMittelMs, presentMaxMs;   // Dauer des Present-Aufrufs (VSync-Wartezeit)
	double abstandMaxMs;                    // größter Abstand zwischen zwei Present-Enden
	int32_t langeAbstaende;                 // Abstände über 25 ms
	int32_t bilder;                         // Bilder in dieser Sekunde
	double gpuMittelMs, gpuMaxMs;           // Zeit auf der Grafikkarte je Bild (Vergrößerung samt Vorstufen)
	int32_t gpuProben;
} LmZeitdetail;
LM_API void lm_setzeZeitdetail(int an);
LM_API void lm_holeZeitdetail(LmZeitdetail* aus);
// Unsichtbare GPU-Messung (kein Fenster): Zeit je Bild auf der Grafikkarte in einem Offscreen-Ziel B x H für Zoom 4/8/16 und alle Glättungen. CSV in puffer.
LM_API int lm_messeGpu(char* puffer, int groesse, int B, int H);
// Nur für Tests: >= 0 = diese Modifikator-Maske gilt für das Mausrad als gedrückt (statt der echten Tasten), -1 = echte Tasten.
LM_API void lm_testRadModifikatoren(int m);

// ---------- Schutz gegen eine eingefrorene Lupe ----------
// Ein Wächterfaden prüft alle 50 ms den Herzschlag des Zeichenfadens (Durchläufe der Hauptschleife, auch im Leerlauf). Steht er länger als 1,5 s,
// wird das Lupenfenster von außen unsichtbar gemacht, die AppBar abgemeldet und in den Messwerten fehler = LM_FEHLER_HAENGER gemeldet;
// läuft der Faden wieder, kommt alles zurück (fehler wieder 0). lm_stop kehrt immer nach höchstens ~2 s zurück (hängt der Faden, wird er abgekoppelt;
// lm_start liefert bis dahin HRESULT_FROM_WIN32(ERROR_BUSY)).
#define LM_FEHLER_HAENGER ((int32_t)0xE1B00001)
LM_API int lm_holeHaengerAnzahl(void);   // wie oft der Wächter eingegriffen hat (seit Programmstart)
LM_API int lm_haengt(void);              // 1 = Fenster ist gerade wegen eines Hängers versteckt
LM_API void lm_testAusfall(int art);     // NUR TESTS: 1 = Grafikkarte weg (Treiber-Neustart), 2 = Ausnahme im Zeichenfaden (wie Speicher voll)
LM_API void lm_testHaenger(int ms);      // NUR TESTS: der Zeichenfaden schläft beim nächsten Durchlauf ms Millisekunden

// ---------- Schwache Hardware: Leistungswächter (automatische Qualität), Feature-Level-Rückfall ----------
// Leistungswächter: misst laufend die Kosten je Bild (GPU-Zeit, mindestens die Zeichenzeit des Prozessors) und die Abstände der Present-Aufrufe und
// vergleicht sie mit dem Budget = Bildwechsel des Bildschirms (z. B. 16,7 ms bei 60 Hz). Liegen die Kosten wiederholt über 70 % des Budgets, schaltet er eine
// Qualitätsstufe herunter (nach 12 Bildern in Folge, unter 30 Bildern/s schon nach 3 und ohne Wartezeit), bei Bedarf bis zur billigsten Stufe. Zurück geht es nur
// langsam: frühestens 8 s nach dem letzten Wechsel, erst nach 240 ruhigen Bildern (4 s bei 60 Hz, Kosten unter 45 %), nur wenn die bessere Stufe zuletzt höchstens 62 % kostete;
// ging ein Versuch schief, verdoppelt sich die Wartezeit (bis 120 s). Stufen: 0 alles wie gewählt, 1 "Säume entfernen" aus und die Vorstufen (kantenscharf,
// smarte Invertierung) seltener neu, 2 kantenscharf -> bikubisch, 3 bikubisch -> bilinear und smarte Invertierung -> normal, 4 bilinear -> aus.
// Stufen ohne Wirkung für die gewählte Einstellung werden übersprungen. Wer die Glättung, "Säume entfernen" oder den Filter ändert, beginnt wieder bei Stufe 0.
typedef struct LmQualitaet {
	int32_t stufe;           // 0 = wie gewählt ... hoechsteStufe = billigste
	int32_t hoechsteStufe;   // 4
	int32_t glaettung;       // WIRKSAME Glättung (LmGlaettung) nach Wächter und Feature-Level
	int32_t entfaerben;      // wirksam (0/1)
	int32_t filter;          // wirksam (LmFilter)
	int32_t automatisch;     // 1 = Leistungswächter ist an
	int32_t featureLevel;    // Direct3D-Feature-Level des Geräts: 0xB000 (11_0), 0xA100 (10_1), 0xA000 (10_0); 0 = noch kein Gerät
	int32_t einfach;         // 1 = einfache Shader (Feature-Level unter 11_0): kein kantenscharf, keine smarte Invertierung, kein "Säume entfernen"
	int32_t software;        // 1 = Software-Grafik (WARP) statt Grafikkarte
	int32_t wechsel;         // Anzahl der Stufenwechsel seit dem Start
	double budgetMs;         // Budget je Bild (Bildwechsel des Bildschirms)
	double kostenMs;         // geglättete Kosten je Bild auf der heutigen Stufe (-1 = noch keine Messung)
} LmQualitaet;
// Leistungswächter an (1, Standard) oder aus (0). Aus: Stufe 0, die Lupe zeichnet genau, was gewählt ist. Gilt auch während die Lupe läuft.
LM_API void lm_setzeAutoQualitaet(int an);
LM_API int lm_holeAutoQualitaet(void);
// Heutige Qualitätsstufe (0 = wie gewählt, höher = zurückgeschaltet). Auch ohne laufende Lupe aufrufbar (dann 0).
LM_API int lm_holeQualitaetsStufe(void);
LM_API void lm_holeQualitaet(LmQualitaet* aus);

// Feature-Level-Rückfall: Die Maschine legt das Grafikgerät mit Feature-Level 11_0 an, fällt aber auf 10_1 und 10_0 zurück (alte Grafikkarten). Unter 11_0
// laufen die einfache Shader-Fassung (ps_4_0: Vergrößern aus/bilinear/bikubisch, Filter normal/invertiert/Grau/zweifarbig, Farbanpassung, Zeiger, Rahmen,
// Schreibmarke, Finder) und Direct2D/DirectWrite (Lesezeile); kantenscharf, smarte Invertierung und "Säume entfernen" sind dann aus (kantenscharf zeichnet
// bikubisch, smart wie normal). Voraussetzung der Bildschirm-Erfassung (Desktop Duplication): Windows 8 oder neuer und ein WDDM-1.2-Treiber.
// Zum Prüfen: Umgebungsvariable FREIELUPE_GERAET = "warp" (Software-Grafik), "10_0", "10_1", "11_0" oder Mischformen wie "warp10_0" (Stufe nach oben begrenzt).
// Software-Grafik kann nicht den Bildschirm erfassen - sie dient nur den unsichtbaren Messungen.
// Unsichtbare Messung auf schwacher Hardware (kein Fenster, keine Maus, keine Tasten): Offscreen-Ziel B x H, Zoom 4, je Glättung (aus, bilinear, bikubisch,
// kantenscharf), "Säume entfernen" an/aus und Filter normal/smart die Zeit je Bild (Mittel, Höchstwert), mögliche Bilder/s und Prozessorlast. art: 0 = Grafikkarte,
// 1 = WARP (Software); hoechsteStufe: 0 = Standard (11_0), sonst 0xA000 / 0xA100 / 0xB000 als höchstes Feature-Level. zeitgrenzeMs: Zeit je Fall (0 = 20000).
// CSV (UTF-8, Semikolon) in puffer. Rückgabe 0 = gut, sonst HRESULT.
LM_API int lm_messeSchwach(char* puffer, int groesse, int B, int H, int art, int hoechsteStufe, int zeitgrenzeMs);

// ---------- Text neu zeichnen ("xFont-Prinzip über NVDA") ----------
// Vergrößerte Bildschirmschrift ist aus Pixeln nie perfekt (11-Pixel-Schrift bei 16-fach). NVDA kennt Text, Schriftart, Größe, Stil, Farbe und die Lage der
// Zeichen. NVDA schickt "Läufe" (ein Stück Text gleicher Formatierung auf einer Zeile); die Maschine zeichnet den Text in der vergrößerten Ansicht mit DirectWrite
// gestochen scharf NEU, genau dort, wo das vergrößerte Pixelbild ihn zeigt. Standard: aus (lm_setzeTextNeuAn).
//
// Gezeichnet wird in einem eigenen Durchgang NACH Vergrößerung und Filter, VOR Fokus-Rahmen, Schreibmarke, Zeiger und Lesezeile, nur ab Zoom 2:
//   - Rechteck des Laufs (Desktop-Pixel, physisch) in Ausgabe-Pixel umrechnen (Ursprung, Zoom, Ansichtsart, Mehrbildschirm-Ursprung wie die anderen Überlagerungen);
//   - erst mit der Grundfarbe füllen (grund; 0xFFFFFFFF = aus dem Bild abgetastet: häufigste Farbe im 2-Pixel-Rand um das Rechteck, einmal beim Setzen),
//     dann den Text in Graustufen (nie ClearType) in Schriftgröße schriftPx x Zoom zeichnen; farbe 0xFFFFFFFF = Textfarbe aus den Pixeln bestimmen;
//   - Grund- und Textfarbe laufen durch dieselbe Farbrechnung wie der Shader (Filter normal/invertiert/grau/zweifarbig/smart, Farbanpassung, Tönung);
//   - waagrecht wird der Text so skaliert, dass er genau in `breite` passt (GDI-Text kleiner Größe ist gehintet, DirectWrite-Text nicht): Abweichung bis +-8 % ist
//     erlaubt, darüber wird der Lauf nicht neu gezeichnet; die Grundlinie liegt auf `grundlinie` (0 = aus Rechteck und Schriftmetrik).
// NICHT neu gezeichnet werden (das Pixelbild bleibt, das ist immer richtig): Läufe außerhalb der Ansicht, in einer Ausnahme (lm_setzeAusnahmen), mit nicht
// einfarbigem Grund (Verlauf, Foto), mit anderem Innenraum als Rand (markierter Text), mit unbekannter Schriftart, nicht ganz auf dem aktuellen Bildschirm,
// bei Zoom unter 2 und in der Übersicht.
//
// VERALTEN: Die Bildschirm-Erfassung meldet Änderungs-Rechtecke (Dirty-/Move-Rects). Berührt eines den Lauf (nach dem Stand, auf dem NVDA gelesen hat), gilt er als
// veraltet und wird nicht gezeichnet, bis zum nächsten lm_setzeTextNeu. Rechtecke bis 3 Pixel Breite (die blinkende Schreibmarke) zählen nicht.
// Der Stand: NVDA liest lm_holeBildStand() VOR dem Sammeln und übergibt ihn mit lm_setzeTextNeuMitStand (lm_setzeTextNeu nimmt den Stand zum Zeitpunkt des Aufrufs).
typedef struct LmTextLauf {
	int32_t x, y, breite, hoehe;   // Rechteck des Laufs in Desktop-Pixeln (physisch)
	int32_t grundlinie;            // y der Grundlinie in Desktop-Pixeln, 0 = unbekannt
	float schriftPx;               // Schriftgröße in Quell-Pixeln (em)
	int32_t gewicht;               // 400 normal, 700 fett
	int32_t kursiv;
	uint32_t farbe, grund;         // 0xRRGGBB; farbe 0xFFFFFFFF = aus dem Bild bestimmen, grund 0xFFFFFFFF = aus dem Bild abtasten
	const wchar_t* schriftart;
	const wchar_t* text;           // ohne Zeilenumbruch, ohne führende/folgende Leerzeichen
} LmTextLauf;
// Ersetzt die ganze Liste (anzahl 0 = keine; höchstens 400); die Maschine kopiert alles.
LM_API void lm_setzeTextNeu(const LmTextLauf* laeufe, int anzahl);
LM_API void lm_setzeTextNeuMitStand(const LmTextLauf* laeufe, int anzahl, uint64_t stand);
LM_API uint64_t lm_holeBildStand(void);   // zählt Bildwechsel der Erfassung; vor dem Sammeln lesen (fordert das Abbild zu diesem Stand an)
LM_API uint64_t lm_holeBildStandNur(void);   // derselbe Zähler, ohne das Abbild anzufordern (für das Beobachten zwischendurch)
LM_API void lm_setzeSchriftOrdner(const wchar_t* ordner);   // Ordner des Programms unter der Lupe: dort liegende Schriftarten (Windows Terminal), die Windows nicht kennt
LM_API int lm_holeTextNeuGerollt(void);   // zählt Textläufe, die beim Scrollen am Bild wiedergefunden wurden und mitgewandert sind
LM_API void lm_setzeTextNeuAn(int an);    // Standard aus, das Add-on schaltet ein
LM_API void lm_setzeTextNeuFett(int an);  // "Fette Schrift": neu gezeichneten Text mit kräftigeren Strichen zeichnen (Standard aus)
// Läufe nur SAMMELN, ohne neu zu zeichnen (28.10.): der Filter "zweifarbig" nutzt Schrift- und Grundfarbe der Läufe, um Striche von Flächen zu trennen. Standard aus.
LM_API void lm_setzeTextWissen(int an);
// Der Ausschnitt, den die Ansicht gerade zeigt, in Desktop-Pixeln (links, oben, rechts, unten; rechts/unten ausgeschlossen). Rückgabe 1 = gültig (es wurde schon ein Bild gezeichnet).
LM_API int lm_holeAusschnitt(int* links, int* oben, int* rechts, int* unten);
typedef struct LmTextNeuInfo {
	int32_t gesetzt, bereit, gezeichnet, veraltet, abgelehnt;   // Läufe der Liste / zum Zeichnen bereit / im letzten Bild gezeichnet / veraltet / dauerhaft abgelehnt
	int32_t durchgangUs;                                        // Dauer des letzten Durchgangs (Prozessor-Seite) in Mikrosekunden
} LmTextNeuInfo;
LM_API void lm_holeTextNeuInfo(LmTextNeuInfo* aus);
// Für die Fehlersuche: Ablehnungsgründe des letzten Durchgangs als UTF-8 ("Grund: Anzahl; ..."), leer = keine. Rückgabe: Länge.
LM_API int lm_holeTextNeuGruende(char* puffer, int groesse);
// Unsichtbare Zeitmessung (kein Fenster) auf der echten Grafikkarte: Zusatzzeit des Neuzeichnens je Bild, CSV in puffer. Rückgabe 0 = gut.
LM_API int lm_messeTextNeu(char* puffer, int groesse, int B, int H);
// Unsichtbare Gesamtprobe (kein Fenster, Software-Grafik): Testbild mit Text, Läufe durch die ganze Kette (Ausschnitt, Filter, Veralten); BMP und xfont-bericht.txt
// im Ordner. Rückgabe: Anzahl nicht erwarteter Stufen (0 = gut), negativ = Fehler beim Aufbau.
LM_API int lm_textNeuProbe(const wchar_t* ordner);
// NUR TESTS: die Felder eines Laufs als Text (prüft von außen, dass Python/ctypes die Struktur genauso füllt, wie die Maschine sie liest).
LM_API int lm_testTextLauf(const LmTextLauf* l, char* puffer, int groesse);
// Unsichtbare Fehlersuche (Software-Grafik): BMP-Datei `ein` als Bildschirm vergrößern (Ausschnitt ab ox/oy, Zoom, Filter, Glättung, Säume entfernen,
// Ausgabe aB x aH) und als BMP nach `aus` schreiben. schutzAus (Bits): 1 = kantenscharf ohne Foto-Schutz, 2 = ohne ortsnahe Tonfarben, 4 = smarte Invertierung ohne Rahmenlinien-Regel, 8 = alte Ecken-Regel, 16 = ohne Foto-Flächen-Erkennung, 32 = smarte Invertierung ohne Verbindungs-Regel am Fotorand. Rückgabe 0 = gut.
LM_API int lm_lupeDatei(const wchar_t* ein, const wchar_t* aus, float ox, float oy, float zoom, int filter, int glaettung, int entfaerben, int aB, int aH, int schutzAus);

// ---------- Bildschirmteilung (26.10.2026) ----------
// Griff (ziehbare Trennlinie) an/aus. Sichtbar nur, solange die Ansicht angedockt ist (art 1..4); bei anderer Ansicht unsichtbar, kommt bei
// angedockter Ansicht von selbst wieder. Ziehen ändert den Anteil der angedockten Ansicht sofort (die Lupe folgt live).
LM_API void lm_setzeTeilung(int an);
typedef struct LmTeilung {
	int32_t groesse;          // vom Aufrufer: sizeof(LmTeilung)
	int32_t bildschirm[4];    // links, oben, rechts, unten (rechts/unten ausgeschlossen), physische Desktop-Pixel
	int32_t streifen[4];      // Rechteck der Lupe, wie der Explorer es zugeteilt hat (nach ABM_SETPOS)
	int32_t anteilPromille;   // aktueller Anteil der Lupe, 200..800
	int32_t zieht;            // 1 = Maus hält den Griff gerade
	int32_t gezogenZaehler;   // +1 bei jedem beendeten Ziehen (Maustaste losgelassen mit geändertem Anteil)
	int32_t art;              // aktuelle Ansicht 1..4
} LmTeilung;
// Rückgabe 1 = angedockte Ansicht aktiv und Werte gültig; 0 sonst (dann nur groesse/gezogenZaehler gültig). aus->groesse muss gesetzt sein.
LM_API int lm_holeTeilung(LmTeilung* aus);

// ---------- Lesezeilen-Leiste (27.10.2026) ----------
// Die Lesezeile (lm_setzeLesezeile) wird in Vollbild und angedockt (lm_setzeAnsicht 0 bis 4) zu einer echten Leiste am Bildschirmrand: eigenes Fenster
// "FreieLupeLeiste" (oberstes Fenster, nimmt nie den Fokus, von Bildschirmfotos und der eigenen Erfassung ausgenommen), bei Windows als AppBar angemeldet
// (SHAppBarMessage): maximierte Fenster (und eine nicht versteckte Taskleiste) rücken selbst zur Seite. Das Lupenfenster schrumpft auf den Rest.
// Bei Lupenfenster/Zeilenlupe (5, 6) und wenn Windows die Leiste verweigert, bleibt die alte Überlagerung (Zeile unten über dem vergrößerten Bild).
// an: 1 Leiste statt Überlagerung (die Zeile selbst setzt lm_setzeLesezeile, das Aussehen lm_setzeLesezeilenAussehen: Höhe = Anteil der Bildschirmhöhe,
// mindestens 24 Pixel); kante: 0 unten (Standard), 1 oben. Zusammen mit der Bildschirmteilung (Art 3 oder 4) wird die Kante umgedreht, wenn beide dieselbe wären.
LM_API void lm_setzeLeiste(int an, int kante);
// Für Tests und Add-on: Stand der Leiste. Rückgabe 1 = Leiste steht (Lupe läuft, an, angemeldet); dann leiste4 = Rechteck der Leiste, nutz4 = Rest des
// Bildschirms ohne die Leiste (links, oben, rechts, unten, Desktop-Pixel), *kante = tatsächliche Kante (0 unten, 1 oben). Nullzeiger sind erlaubt. 0 sonst.
LM_API int lm_holeLeiste(int32_t* leiste4, int32_t* nutz4, int32_t* kante);

// ---------- Lokator (26.10.2026) ----------
// Markiert in der unvergrößerten Fläche neben der Lupe, welcher Bereich gerade vergrößert ist (wie ZoomTexts "Ansicht Lokator").
// Sichtbar nur bei angedockter Ansicht (art 1..4, auch Bildschirmteilung) und laufender Lupe; liegt nie über dem Streifen der Lupe;
// von Bildschirmfotos und der eigenen Erfassung ausgenommen (WDA_EXCLUDEFROMCAPTURE), klickdurchlässig, nimmt nie den Fokus.
// art: 0 aus, 1 Rahmen, 2 Block (halbdurchsichtig gefüllt), 3 Kreuz (zwei Linien quer über die ganze unvergrößerte Fläche durch die Mitte des Bereichs).
// farbe 0xRRGGBB. dicke: Linienstärke in Pixeln für Rahmen/Kreuz, 0 = automatisch (etwa 1 mm bei der aktuellen DPI, mindestens 3).
// deckkraft 10..100 Prozent (Block; Rahmen und Kreuz sind immer deckend). blinkMs: 0 = ruhig, sonst Dauer je Phase an/aus (250..5000).
LM_API void lm_setzeLokator(int art, uint32_t farbe, int dicke, int deckkraft, int blinkMs);
// Für Tests: der Bereich, der gerade markiert wird (links, oben, rechts, unten in Desktop-Pixeln, schon auf die unvergrößerte Fläche
// begrenzt). Rückgabe 1 = Lokator gezeigt (auch in der unsichtbaren Blink-Phase), 0 = nicht gezeigt.
LM_API int lm_holeLokator(int32_t* rechteck4);

// ---------- Dauerhafter Zeiger-Lokator (27.10.2026) ----------
// Markiert dauerhaft, wo der Mauszeiger ist (wie ZoomText "Zeiger-Lokator"), im vergrößerten Bild um die Zeigerspitze; unter dem eigenen Zeiger, nach dem Filter.
// art: 0 aus, 1 Kreis, 2 Kreuz (Linien über den ganzen Ausgabebereich, kleine Lücke um den Zeiger), 3 Fadenkreuz (kurze Arme, Lücke um den Zeiger).
// farbe 0xRRGGBB (Kern der Linie); um sie liegt ein dunkler und ein heller Saum, damit sie auf hellem wie dunklem Grund zu sehen ist.
// groesse 1 klein, 2 mittel, 3 groß (begrenzt). deckkraft 10..100 Prozent. bedingung: 0 immer, 1 nur während die Maus sich bewegt (blendet nach etwa 1,5 s Ruhe aus).
LM_API void lm_setzeZeigerLokator(int art, uint32_t farbe, int groesse, int deckkraft, int bedingung);

// ---------- Wort-Marke fürs Mitlesen (27.10.2026) ----------
// Rechteck in Bildschirmpixeln (Desktop); alles 0 = aus. Wird wie die Schreibmarke ins vergrößerte Bild gezeichnet (nach Filter, über Schrift-neu, unter dem Zeiger), in allen Ansichten.
LM_API void lm_setzeWortMarke(int links, int oben, int rechts, int unten);
// art: 1 Block (halbdurchsichtig gefüllt), 2 Unterstrich (3 Pixel unter dem Rechteck), 3 Rahmen (3 Pixel außen um das Rechteck); andere = aus. farbe 0xRRGGBB. deckkraft 0..100 Prozent.
LM_API void lm_setzeWortMarkenAussehen(int art, uint32_t farbe, int deckkraft);

// ---------- Einfrieransichten (Welle 2A, 27.10.2026) ----------
// Bis zu 4 Kästen IN der Lupenausgabe (kein eigenes Fenster), die einen Bildschirmbereich (Quelle) mit eigener Vergrößerung an einem festen Ort der Ausgabe zeigen
// (wie ZoomTexts "Einfrieransicht"): z. B. eine Uhr, einen Chat oder die Statuszeile ständig vergrößert im Blick, während die Lupe anderswo arbeitet.
// nr 0..3. an 0 = aus. Quelle (qL, qO, qR, qU) in Desktop-Pixeln (physisch, rechts/unten ausgeschlossen, wie die anderen Rechtecke); liegt sie nicht auf dem Bildschirm, den die
// Lupe gerade zeigt, wird der Kasten dort nicht gezeichnet. Ziel (zl, zo, zr, zu) als Anteil 0..1 der Ausgabe (Vollbild: der Bildschirm; angedockt/Teilung: der Streifen der Lupe;
// Lupenfenster/Zeilenlupe: das Fenster); wird auf 0..1 begrenzt. Der Zoom ergibt sich aus Ziel und Quelle (Seitenverhältnis der Quelle bleibt, der Rest des Kastens ist die dunkle
// Rahmenfarbe; innen am Rand ein Rahmen der eingestellten Dicke und oben links eine kleine Nummer 1..4).
// standbild 0 = live (der Kasten folgt dem Bildschirm; gezeichnet wird nur, wenn sich die Quelle ändert), 1 = Standbild (Kopie der Quelle vom Zeitpunkt des Einschaltens bzw.
// der letzten Änderung der Quelle; ändert sich nie mehr, kostet im Leerlauf nichts). Bit 2 (Wert 2) dazu = ohne Nummer oben links (für die Kontextansicht, die keine Einfrieransicht ist). Die Kästen verwenden Filter, Farbanpassung, Tönung und Glättung der Lupe;
// "kantenscharf" zeichnet im Kasten bikubisch; im Standbild wird die smarte Invertierung zur einfachen Invertierung und Ausnahmen gelten nicht.
// Rückgabe 1 = gesetzt, 0 = ungültig (nr außerhalb oder leere Quelle/Ziel bei an = 1; dann bleibt alles, wie es war).
LM_API int lm_setzeEinfrierAnsicht(int nr, int an, int qL, int qO, int qR, int qU, float zl, float zo, float zr, float zu, int standbild);
// Rahmenfarbe 0xRRGGBB (Standard Magenta; das Add-on setzt die Farbe des Fokus-Rahmens) und Rahmendicke 1..16 Ausgabe-Pixel (Standard 3) für alle Kästen.
LM_API void lm_setzeEinfrierAussehen(uint32_t rahmenFarbe, int rahmenDicke);
// Zum Prüfen: gesetzte Werte (an, quelle4 = links/oben/rechts/unten, ziel4, standbild; jeder Zeiger darf nullptr sein) und was im letzten gezeichneten Bild zu sehen war:
// kasten4 = ganzer Kasten in Ausgabe-Pixeln, zoom = Ausgabe-Pixel je Quellpixel (beide 0, wenn nicht gezeigt). Rückgabe 1 = an UND im letzten Bild gezeichnet, 0 = nicht, -1 = nr ungültig.
LM_API int lm_holeEinfrierAnsicht(int nr, int* an, int32_t* quelle4, float* ziel4, int* standbild, int32_t* kasten4, float* zoom);
// Zeilenumbruch (breite, flache Quelle wie eine Statuszeile): zeilen 1 (Standard, wie bisher) bis 8. Bei mehr als 1 wird die Quelle in so viele gleich breite Stücke geschnitten, die im Kasten
// UNTEREINANDER stehen (Stück 1 oben), getrennt durch eine Linie von mindestens 2 Pixeln in der Rahmenfarbe; das Seitenverhältnis eines Stücks bleibt, der Block sitzt mittig. Gilt auch
// im Standbild. Das Ziel (Kasten) bestimmt weiter das Add-on; die Einstellung bleibt, auch wenn die Ansicht aus- und wieder eingeschaltet wird. Rückgabe 1 = gesetzt, 0 = nr ungültig.
// lm_holeEinfrierZeilen liefert den gesetzten Wert (1..8), -1 bei ungültiger nr.
LM_API int lm_setzeEinfrierZeilen(int nr, int zeilen);
LM_API int lm_holeEinfrierZeilen(int nr);
// Überlappung des Zeilenumbruchs (Quellpixel, 0 = keine, Standard): jedes weitere Stück beginnt so weit vor dem Ende des vorigen, ein an der Naht getrenntes Wort steht im
// nächsten Stück ganz. Am Anfang der Zeilen 2 bis n markiert eine Linie in der Rahmenfarbe, wo die Zeile darüber aufhörte. Wird auf quellBreite/(2*zeilen) begrenzt.
LM_API int lm_setzeEinfrierUeberlappung(int nr, int pixel);

// Vorübersetzte Shader im Add-on-Paket (Secure Mode, Anmeldebildschirm): ordner = nur lesbarer Ordner mit .cso (Schlüssel ohne Übersetzer-Kennung, also von jedem Rechner nutzbar),
// nurLesen = 1: es wird nie etwas auf die Platte geschrieben (auch nicht nach %LOCALAPPDATA%). Vor lm_start aufrufen. Leert den Arbeitsspeicher-Zwischenspeicher.
LM_API void lm_setzeShaderPaket(const wchar_t* ordner, int nurLesen);
// Erzeugt das Shader-Paket (alle Fassungen) im Ordner, ohne Fenster und Grafikkarte. Rückgabe: Anzahl Dateien, negativ bei Fehler.
LM_API int lm_erzeugeShaderPaket(const wchar_t* ordner);

// ---------- Schwebender Knopf (28.10.2026) ----------
// Kleiner halbdurchsichtiger Rundknopf mit Lupen-Symbol, der über allen Fenstern liegt (UIAccess-Band, nimmt nie den Fokus, von Bildschirmfotos und der Erfassung
// ausgenommen - die Lupe vergrößert ihn nicht), solange das Bedienfenster klein gemacht ist. Eigener Faden: braucht lm_start NICHT, steht auch bei ausgeschalteter Lupe.
// Mit der Maus verschiebbar (Ziehen), Klick ohne Ziehen zählt als "geklickt". Darin ein BUTTON-Fenster: NVDA liest den Text (lm_setzeKnopfText) und "Schaltfläche";
// "Aktivieren" (NVDA+Eingabe auf dem Knopf bei der Objektnavigation) zählt wie ein Klick.
// an: 1 zeigen/ändern, 0 abbauen. x, y: linke obere Ecke, groesse: Durchmesser (24..512), beide in Bildschirm-Pixeln (Aufrufer rechnet die DPI ein);
// deckkraft: 0.1..1 im Ruhezustand (unter der Maus voll deckend).
LM_API void lm_setzeKnopf(int an, int x, int y, int groesse, float deckkraft);
LM_API void lm_setzeKnopfText(const wchar_t* text);                 // Name für NVDA (Standard "NVZoom")
LM_API void lm_setzeKnopfFarben(uint32_t grund, uint32_t vorn);     // 0x00RRGGBB: Fläche und Lupen-Symbol
typedef struct LmKnopf {
	int32_t groesse;          // vom Aufrufer: sizeof(LmKnopf)
	int32_t x, y;             // linke obere Ecke des Fensters (Bildschirm-Pixel)
	int32_t durchmesser;
	int32_t klickZaehler;     // +1 je Klick ohne Ziehen (auch BM_CLICK / Leertaste); zählt nur hoch, über mehrere Starts
	int32_t gezogenZaehler;   // +1 je beendetem Ziehen (Lage steht dann in x, y)
	int32_t zieht;            // 1 = Maus hält den Knopf und zieht gerade
	int32_t reserve;
} LmKnopf;
// Rückgabe 1 = Knopf steht und x, y, durchmesser gültig; 0 sonst (Zähler sind trotzdem gefüllt). aus->groesse muss gesetzt sein.
LM_API int lm_holeKnopf(LmKnopf* aus);

// Mausverfolgung im Vollbild, wenn die Lupe der Maus folgt: modus 0 zentriert (Standard: Zeiger in der Mitte, Bildschirmrand früh sichtbar),
// 1 proportional (Punkt unter der Maus bleibt an seiner echten Stelle), 2 am Rand (Ansicht schiebt erst, wenn der Zeiger näher als rand * Sicht an ihren Rand kommt;
// rand 0,05 bis 0,45). Fokus und angedockte Ansicht sind nicht betroffen.
LM_API void lm_setzeMausVerfolgung(int modus, float rand);

// ---------- Takt-Messung (27.11.2026, Neubau Kern; neue Funktionen immer am Ende) ----------
// Protokoll je gezeichnetem Bild (nur für Messungen, lupenprobe --takt-messung). lm_setzeTaktProtokoll(1) leert das Protokoll und zeichnet ab jetzt jedes
// Bild auf (höchstens 32768), 0 hört auf. lm_holeTaktProtokoll kopiert höchstens max Einträge nach aus und leert das Protokoll; Rückgabe: Anzahl.
typedef struct LmTaktBild {
	double presentMs;          // Zeitpunkt direkt nach Present (QueryPerformanceCounter, ms)
	double gpuMs;              // Zeit auf der Grafikkarte für dieses Bild (Zeitstempel), -1 = unbekannt
	double cpuMs;              // Zeichenzeit des Prozessors (vor Present)
	int32_t kachelnScharf;     // in diesem Bild scharf gerechnete Kacheln (Kachelspeicher)
	int32_t kachelnBillig;     // sichtbare Kacheln, die in diesem Bild noch billig (direkt) gezeichnet wurden
	int32_t kachelnSichtbar;   // sichtbare Kacheln
	int32_t maxAlter;          // größtes Alter (in Bildern) einer noch nicht scharfen sichtbaren Kachel; 0 = alles scharf
	int32_t weg;               // 0 = direkter Weg (jedes Pixel neu), 1 = Kachelspeicher
	int32_t reserve;           // Bit 0: GPU-Zeitstempel "disjoint", Bit 1: Gebiet der Vorstufen neu gelegt, ab Bit 2: Vorstufen-Fläche dieses Bildes (Tausend Quellpixel)
	double kostenKachelMs;      // Zeitbudget: geschätzte GPU-Zeit je Kachel (psLupe)
	double kostenVorstufeMs;    // Zeitbudget: geschätzte GPU-Zeit je 1000 Quellpixel Vorstufe
	int32_t erfassungGanz;      // seit dem letzten Bild: Erfassungsbilder ohne Änderungs-Rechtecke (gelten als "alles geändert")
	int32_t reserve2;           // geänderte Fläche der Erfassung seit dem letzten Bild (Tausend Quellpixel)
	uint32_t dxgiPresentCount;   // (nicht belegt: GetFrameStatistics in jedem Bild halbierte am Laptop die Bildrate) DXGI-Statistik: Nummer des zuletzt angezeigten Bildes, 0 = unbekannt
	uint32_t dxgiRefreshCount;   // ... und der Bildwechsel des Bildschirms, an dem es angezeigt wurde
	int32_t billigKpx;           // (29.11.2026) in diesem Bild weich (bikubisch) gezeichnete Fläche, Tausend Ausgabe-Pixel - Kacheln mit altem scharfem Bild nur an den geänderten Stellen
	int32_t vgGeprueft;          // (29.11.2026) Änderungs-Rechtecke, die die Grafikkarte geprüft hat (seit dem letzten Bild)
	int32_t vgVerworfen;         // ... davon ohne geänderte Pixel verworfen
	int32_t vgZuSpaet;           // ... ohne Antwort in der Wartezeit (bleiben als geändert)
	int32_t vgWarteUs;           // (14.12.2026) so lange (Mikrosekunden) hat der Zeichenfaden in diesem Bild auf die Antworten der Prüfung gewartet
	// 20.12.2026 (Flimmern weich/scharf aus Videos eines Nutzers): warum der Kachelspeicher seit dem letzten Bild ganz ungültig wurde (neue Generation), Bits:
	// 1 Shader-Fassung, 2 Konstanten (Einstellung), 4 Zusatz (Foto-Maske, Textwissen, Bildschirm, Shader-Stufe, Kopie), 8 Zoom, 16 Erfassung "alles" (Inhalt unbekannt),
	// 32 Ring neu angelegt, 64 neue Erfassung mit der alten Kopie verglichen (statt alles), 0 = keine neue Generation
	int32_t ungueltigGrund;
	int32_t ungueltigFeld;       // bei Bit 2: Byte-Versatz des ersten geänderten Felds in den Konstanten; bei Bit 4: 1000 + Nummer des Zusatzes; -1/0 = keins
	int32_t altBehalten;         // Kacheln, die nach einer neuen Generation ihr altes scharfes Bild behalten haben (statt billig)
	int32_t vgOffen;             // Änderungs-Rechtecke ohne Antwort der Prüfung, deren Urteil nachgeholt wird (nicht sofort "geändert")
	int32_t vgNachgeholt;        // ... davon im nachgeholten Urteil wirklich geändert (erst dann weich)
	// 22.12.2026 (Startmenü): warum ein nachgeholtes Urteil "geändert" wurde, und was Windows seit dem letzten eigenen Bild gemeldet hat
	int32_t vgAbgelaufen;        // Zeit abgelaufen, keine Antwort der Grafikkarte
	int32_t vgAntwortGeaendert;  // Antwort kam: Pixel wirklich geändert
	int32_t vgFehler;            // Abfrage fehlgeschlagen
	int32_t vgAlterMs;           // Alter der ältesten offenen Abfrage (ms)
	int32_t vgStill;             // zu lange unbekannte große Stellen, die still (ohne weiches Bild) neu gerechnet werden
	int32_t meldRechtecke;       // von Windows gemeldete Änderungs-Rechtecke (vor der Prüfung)
	int32_t meldKpx;             // ... deren Fläche (Tausend Quellpixel)
	int32_t meldGanz;            // ... Meldungen über (fast) den ganzen Bildschirm
} LmTaktBild;
LM_API void lm_setzeTaktProtokoll(int an);
LM_API int lm_holeShaderOffen(void);   // Anzahl der Shader, die im Hintergrund noch übersetzt werden (0 = alles bereit, volle Qualität)
// Bildgleichheit Kachelspeicher gegen direkten Weg (unsichtbar; hardware 1 = Grafikkarte, 0 = WARP). Bericht kachel-gleichheit.txt + BMP im Ordner. Rückgabe: Fehlschläge.
LM_API int lm_kachelGleichheit(const wchar_t* ordner, int hardware);
LM_API int lm_holeTaktProtokoll(LmTaktBild* aus, int max);
// ---------- Eigene Mauszeiger als Vektorformen (27.11.2026, zeigerform.inc) ----------
// Bekannte System-Zeiger (Pfeil, Textstrich, Hand, Warten, Pfeil+Warten, Größe ändern NS/WO/NWSO/NOSW, Verschieben, Kreuz, Nicht erlaubt, Hilfe, Stift) zeichnet die Lupe
// als Vektorform je Ausgabe-Pixel (scharf bei jeder Vergrößerung); unbekannte Zeiger bleiben das Windows-Bild. an: 1 (Standard) eigene Formen, 0 immer das Bild (Tests).
LM_API void lm_setzeVektorZeiger(int an);
// Unsichtbare Probe (WARP, kein Fenster): jede Form bei 1/4/8/16-fach auf Weiß, Schwarz, invertiert und der alte Bildweg als PNG + uebersicht.txt im Ordner.
// Rückgabe 0 = alle Formen erkannt, > 0 Zahl der nicht erkannten, < 0 Fehler beim Aufbau.
LM_API int lm_zeigerProbe(const wchar_t* ordner);
LM_API int lm_zeigerTest(const wchar_t* ordner);   // nur die Vektorzeiger-Prüfungen (Ausgabe stdout), Rückgabe = Fehlschläge

// ---------- Anfasser der Apps-Seite (Tafelkamera, 01.12.2026) ----------
// Knopf an der Trennlinie zwischen unvergrößerter App und Lupe (modus 1) bzw. Lasche am Bildschirmrand der App-Seite (modus 2, nach dem Wegschieben); 0 = aus.
// bs = Bildschirm (physische Desktop-Pixel), linie = x der Trennlinie, appsRechts 1 = App rechts. min/max/weg in Promille der Bildschirmbreite, die der App bleiben:
// unter weg = weggeschoben, dazwischen und darunter wird auf min gehalten. Die Maschine bewegt beim Ziehen nur den Knopf; das Add-on liest den Stand.
LM_API void lm_setzeAnfasser(int modus, int appsRechts, int bsL, int bsO, int bsR, int bsU, int linie, int minPromille, int maxPromille, int wegPromille);
typedef struct LmAnfasser {
	int32_t groesse;       // vom Aufrufer: sizeof(LmAnfasser)
	int32_t modus;         // 0 aus, 1 Knopf, 2 Lasche
	int32_t zieht;         // 1 = die Maus hält den Knopf
	int32_t zaehler;       // +1 bei jedem Ereignis (Ziehen beendet, weggeschoben, Lasche geklickt)
	int32_t ereignis;      // letztes Ereignis: 1 gezogen, 2 weggeschoben, 3 Lasche geklickt
	int32_t appsPromille;  // Anteil der App-Seite (beim Ziehen laufend), 0 = weggeschoben
	int32_t linie;         // aktuelle Lage der Trennlinie (x, Desktop-Pixel; beim Ziehen laufend)
	int32_t debug;         // nur Fehlersuche
} LmAnfasser;
LM_API int lm_holeAnfasser(LmAnfasser* aus);

// Zoom-1-Ruhe (16.12.2026): steht die Lupe im Vollbild auf 1-fach und ändert das Bild nicht (Filter normal, Farben neutral, Zeiger wie der echte, kein Zeiger-Lokator/-Finder,
// keine Plakette/Lesezeile im Bild, keine Übersicht/Einfrierkästen), ruht sie: Fenster versteckt, keine Bildschirm-Erfassung, kein Zeichnen, echter Windows-Zeiger.
// Fokus-Rahmen, Schreibmarke und Wort-Marke zeigt dann ein kleines durchklickbares Fenster ("Auflage", Klasse FreieLupeAuflage). Standard an; FREIELUPE_ZOOM1_ALT=1 = wie bis 0.2.27.
LM_API void lm_setzeZoom1Ruhe(int an);
LM_API int lm_holeZoom1Ruhe(int* wechsel);      // 1 = ruht gerade; wechsel (optional) = wie oft sie in Ruhe ging oder sie verließ
LM_API int lm_holeAuflage(int* rechteck4);      // 1 = Auflage sichtbar (Rechteck in Desktop-Pixeln)

// Tondatei (27.12.2026): WAV -> MP3 mit dem Encoder von Windows; Ergebnis HRESULT (0 = gut). Blockiert, gehört in einen eigenen Faden.
LM_API int lm_wavNachMp3(const wchar_t* wav, const wchar_t* mp3, int kbit);
