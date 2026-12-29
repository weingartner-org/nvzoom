# NVZoom - Tastenkonzept

> **Hinweis:** Das Handbuch für Nutzer ist `readme.md` (und `readme.html`) in diesem Ordner, auf Englisch unter `doc/en`. Diese Datei bleibt als ausführliche Entwicklerreferenz der Tasten und Einstellungen bestehen.

Für alle, die von ZoomText kommen: Die Tasten sind so gewählt, dass Sie dieselben Buchstaben wiederfinden.

## Das Prinzip: die Lupen-Schicht

In ZoomText drücken Sie die ZoomText-Taste (Feststelltaste) plus Leertaste und danach **eine einzelne Taste**. Das nennt ZoomText Befehlsmodus. In der Freien Lupe heißt das **Lupen-Schicht** und geht genauso:

1. **NVDA+Z** drücken und loslassen (mit der Feststelltaste als NVDA-Taste: Feststelltaste+Z). Sie hören einen kurzen Ton und "NVZoom-Tasten".
2. **Eine Taste** drücken (Tabelle unten). Der Befehl wird ausgeführt, die Schicht schließt sich wieder.

Das Wichtigste geht seit 0.2.1 auch **direkt**, mit den Tasten der eingebauten NVDA-Lupe: NVDA+Umschalt+W (an/aus), NVDA+Umschalt+Plus/Minus (Zoom, am Tastencode erkannt), NVDA+Umschalt+I (Farben invertieren), NVDA+Umschalt+L (Übersicht), NVDA+Alt+Pfeile (verschieben), NVDA+Umschalt+Alt+Pfeile (an den Rand), NVDA+Strg+W (NVZoom-Fenster), dazu NVDA+Umschalt+T (Bildschirm teilen). Liste: `logik.DIREKT`.

Besonderheiten:

- **Pfeil hoch / Pfeil runter** (zoomen) lassen die Schicht 2 Sekunden offen. So können Sie mehrmals hintereinander zoomen. Nach 2 Sekunden ohne Taste endet die Schicht (tiefer Ton).
- **Escape** oder die Einstiegstaste noch einmal verlässt die Schicht sofort. Ohne jede Taste endet sie nach 10 Sekunden von selbst.
- **H** (oder **F1**) sagt Ihnen alle Tasten der Schicht an.
- Eine **unbekannte Taste** gibt einen kurzen Hinweis und verlässt die Schicht. Die Taste wird dann nicht an das Programm weitergegeben.
- Drücken Sie in der Schicht einen anderen NVDA-Befehl (mit NVDA-Taste), wird die Schicht verlassen und der Befehl ganz normal ausgeführt.

Warum eine Schicht? Bei Ihnen (und bei den meisten) ist die Feststelltaste auch die NVDA-Taste. NVDA+Pfeil hoch, NVDA+C, NVDA+F und viele andere sind wichtige NVDA-Befehle. ZoomTexts Tasten (Feststelltaste+C usw.) kann man deshalb nicht einfach übernehmen. In der Schicht gibt es dieses Problem nicht: Sie kommt NVDA nicht in die Quere, weil sie nur kurz offen ist.

## Gegenüberstellung: ZoomText -> NVZoom

In der Schicht (erst NVDA+Z, dann die Taste):

| ZoomText (Feststelltaste+...) | NVZoom: Taste in der Schicht | Was passiert |
|---|---|---|
| Pfeil hoch / runter (Zoom ein/aus) | Pfeil hoch / Pfeil runter (auch Ziffernblock Plus/Minus) | Vergrößerung erhöhen / verringern, Schicht bleibt 2 s offen |
| Eingabe (Zoom und 1x umschalten) | Eingabe | zwischen Vergrößerung und 1-fach umschalten. **Neu:** die Lupe merkt sich die Vergrößerung und springt wieder dorthin zurück |
| Strg+Eingabe (ZoomText ein/aus) | Strg+Eingabe | Lupe an oder aus |
| C (Farbe verbessern) | C | nächster Farbfilter (normal, invertiert, grau, smart invertiert, Helligkeit invertiert, Gelb auf Schwarz, zwei Farben, eingefärbt; die letzten zwei mit der zuletzt gewählten Farbe) |
| I (Smart Invert) | I | smarte Invertierung an oder aus: Text, Flächen und Oberflächen werden invertiert, Fotos und Bilder bleiben, wie sie sind. Noch einmal I stellt den vorherigen Farbfilter wieder her |
| P (Zeiger) | P | Mauszeiger-Größe wechseln (fünf Hauptgrößen; alle 15 stehen in den Listen) |
| - | Umschalt+P | nächste Mauszeiger-Farbe (Standard, Invertiert, Gelb, Grün, Rot, Magenta, Cyan) |
| R (Schreibmarke) | R | Schreibmarke hervorheben: aus, Balken, Keile, Rahmen, ein Keil, Kreis (jedes Mal die nächste Art) |
| L (View Locator) | L | Zeiger finden: für 2,5 Sekunden zeigen schrumpfende Ringe, wo der Mauszeiger ist |
| F (Fokus) | F | Fokus-Rahmen an oder aus |
| Z (Fensterart, Zoom Window Type) | Z (auch V) | nächste Ansicht, immer in dieser Reihenfolge: Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten, dann wieder Vollbild |
| O (Übersicht) | O | Übersicht an oder aus: der ganze Bildschirm 1-fach mit einem Rahmen um den Ausschnitt, den die Lupe zeigen würde. Der Rahmen folgt der Maus. Beim Ausschalten springt die Lupe an den Ort des Rahmens (gleicher Zoom) |
| Strg+N (Einfrieren) | Strg+N | Ansicht einfrieren oder wieder freigeben: der Ausschnitt bleibt stehen (Maus und Fokus werden nicht mehr verfolgt), das Bild darin bleibt live |
| E (Live-Text-Ansicht) | E | Lesezeile an oder aus (die Lesezeile ist unsere Live-Text-Ansicht) |
| - | Umschalt+E | Lesezeile oben oder unten: echte Leiste am Bildschirmrand (AppBar), die den Inhalt und maximierte Fenster zur Seite schiebt; bei Teilung oben/unten sitzt sie an der anderen Kante. Bei Lupenfenster und Zeilenlupe bleibt die Zeile über dem Bild. Einstellung `lesezeileKante` (0 unten, 1 oben) |
| AppReader (Feststell+Alt+R) | D | **Mitlesen** ab der Schreibmarke mit Wort-Hervorhebung im Lupenbild (siehe Abschnitt Mitlesen). Noch einmal D, Escape oder jede andere Taste beendet es |
| - | Umschalt+D | Mitlesen ab dem Mauszeiger (das Wort oder der Absatz unter der Maus) |
| Strg+U (Benutzeroberfläche) | U | **Bedienfenster** zeigen oder verbergen (siehe unten) |
| - | M | Maus in die Ansicht holen |
| - | K | Maus beim Fokus mitführen an oder aus |
| - | A | Programm im Vordergrund vergrößern: weiterschalten zwischen ja, jetzt nicht und nie |
| - | S | Status ansagen: Vergrößerung, Farbfilter, Glättung, Ansicht, Lesezeile. |
| - | Umschalt+S | Messwerte ansagen (Bilder je Sekunde, Zeichenzeit) |
| - | B oder Druck | Lupenbild speichern: als PNG-Datei im Ordner `Bilder\NVZoom` (Name mit Datum und Uhrzeit) und in der Zwischenablage; NVDA sagt "Lupenbild gespeichert" |
| Umschalt+Pfeile (Verschieben) | Umschalt+Pfeil hoch/runter/links/rechts | Ansicht um ein Viertel in diese Richtung schieben; die Schicht bleibt 2 s offen (mehrmals schieben). Am Rand: tiefer Ton |
| Strg+Pfeile (Springen) | Strg+Pfeil hoch/runter/links/rechts | Ansicht an diesen Bildschirmrand setzen |
| F1 (Befehlshilfe) | H oder F1 | Tasten der Schicht ansagen |
| NVDA+Umschalt+T | T | Bildschirm teilen an oder aus: Programme aus dem Reiter "Bildschirm teilen" unvergrößert links, Windows vergrößert rechts |
| - | Alt+Pfeile, Alt+Umschalt+Pfeile | Trennlinie der Teilung um 5 oder 1 Prozent schieben (Schicht bleibt offen) |
| - | Umschalt+O | Lokator weiterschalten: aus, Rahmen, Block, Kreuz (siehe Abschnitt Lokator) |
| Strg+Umschalt+Pfeile (stetiges Scrollen) | Strg+Umschalt+Pfeil hoch/runter/links/rechts | Ansicht gleitet stetig in diese Richtung (siehe Abschnitt "Komfort") |
| Strg+Pos1 (in die Mitte) | Pos1 | Ansicht in die Bildschirmmitte |
| Ansicht speichern / zurück | G / Umschalt+G | Ansicht (Mitte und Vergrößerung) merken / die gemerkte Ansicht wiederherstellen |
| - | Umschalt+I | Systeminfo in die Zwischenablage kopieren (für Fehlermeldungen) |
| - | Umschalt+U | Einstellungen für das Programm im Vordergrund speichern: eigenes Profil, gilt dort ab jetzt automatisch (siehe "Programme und Einrichtung") |
| - | Umschalt+L | dauerhaften Zeiger-Lokator weiterschalten: aus, Kreis, Kreuz, Fadenkreuz (siehe Abschnitt Zeiger-Lokator) |
| Sprich-Werkzeug | Q | **Sprich-Werkzeug**: einen Bereich des Bildschirms aufziehen und vorlesen lassen (siehe Abschnitt Lesewerkzeuge) |
| Textansicht (Prompter, Ticker) | Strg+T | **Textansicht**: den Text des Dokuments in großer Schrift, mit Hervorhebung des gesprochenen Worts. Noch einmal Strg+T schließt sie |
| Zonen | Y | **Zone vorlesen** (die zuletzt gewählte) |
| - | Umschalt+Y | nächste Zone wählen und vorlesen |
| Hintergrundleser | J | **Zwischenablage vorlesen** (auf Wunsch in der Textansicht) |
| Einfrieransicht (Freeze View) | Strg+F | **Neue Einfrieransicht** anlegen: Bereich wählen, der danach in einem Kasten in der Lupe ständig vergrößert sichtbar bleibt (siehe Abschnitt Einfrieransichten) |
| - | Umschalt+F | **Alle Einfrieransichten aus**; zweimal hintereinander (innerhalb von 8 Sekunden) löscht die Liste |
| Kontextansicht (Context View) | Umschalt+K | **Kontextansicht an oder aus**: zeigt Zusatzinformation (Excel-Bearbeitungsleiste, Suchfeld, Meldungstext eines Dialogs) in einem Kasten (siehe Abschnitt Kontextansicht) |
| Fette Schrift (xFont Bold) | Umschalt+B | **Fette Schrift an oder aus**: Text, den die Lupe neu zeichnet, bekommt kräftigere Striche. |
| - | Escape | Schicht verlassen |

### Die Ansichtsarten (wie ZoomTexts "Zoom Window Type")

| Ansicht | Was Sie sehen |
|---|---|
| Vollbild | Die Lupe füllt den ganzen Bildschirm. |
| Lupenfenster | Ein Rechteck mit dem Seitenverhältnis des Bildschirms (Größe: Anteil auf der Einstellungsseite, 10 bis 80 %) wandert mit der Maus. Es zeigt vergrößert, was unter ihm liegt, und zwar "an Ort und Stelle": der Punkt unter der Maus liegt in der Linse an derselben Stelle wie auf dem Bildschirm. Der Rest des Bildschirms bleibt unvergrößert sichtbar und bedienbar (Klicks gehen auch durch die Linse). Ein 2 Pixel dicker Rahmen (Farbe wie der Fokus-Rahmen) zeigt den Rand. |
| Zeilenlupe | Ein Streifen in voller Bildschirmbreite (Höhe: Anteil, 5 bis 80 %) liegt mit der Maus senkrecht und zeigt die Zeile um die Maus vergrößert. Gleicher Rahmen, Rest bleibt frei. |
| angedockt links, rechts, oben, unten | Die Lupe belegt einen Streifen am Bildschirmrand (Anteil 20 bis 80 %), maximierte Fenster rücken in den Rest. |

Bei Lupenfenster und Zeilenlupe folgt die Lupe der Maus, bei Fokus-Verfolgung dem NVDA-Fokus. Ausgenommene Apps (A) bleiben auch hier unvergrößert. Das Lupenfenster springt mit, es gleitet nicht. Beim ersten Start der Maschine dauert der Aufbau einige Sekunden.

### ZoomText-Funktionen, die es (noch) nicht gibt

Alles hat jetzt eine Entsprechung - die Werkzeugleiste ist das **Bedienfenster** (siehe unten). (Verschieben und Springen gibt es seit 26.10.2026, siehe Tabelle oben. Nach dem Verschieben holt die nächste Maus- oder Fokus-Bewegung die Verfolgung zurück, wie in ZoomText.)

## Komfort: Start, Zoomschritte, Kante, Scrollen, Verfolgung

Alle Einstellungen dieses Abschnitts stehen auf der Einstellungsseite **NVZoom: Erweitert** (Gruppen Zoomschritte, Ausrichtung und Scrollen; Verfolgung; Anzeigebedingungen; nur "Lupe beim Start" steht auf der Seite NVZoom) und gelten sofort sowie nach einem Profilwechsel.

**Lupe beim Start von NVDA** (`beimStart`): aus (Standard), an, oder "wie beim Beenden" (die Lupe startet nur, wenn sie beim letzten Beenden von NVDA an war; der Zustand steht in `%LOCALAPPDATA%\NVZoom\zustand.json`). Der Start kommt einige Sekunden nach dem Laden des Add-ons, wenn NVDA fertig ist; ohne Lupenmaschine passiert still nichts.

**Zoomschritte der Tasten** (`zoomSchritte`): gilt für die Schicht (Pfeil hoch/runter), die direkten Tasten und die Knöpfe Plus/Minus im Bedienfenster. Das Mausrad zoomt weiter in seinen eigenen Schritten.

| Auswahl | Stufen |
|---|---|
| fein (Standard) | 1, 1,25, 1,5, 1,75, 2, 2,5, 3, 3,5, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64 |
| grob | ganze Zahlen 1 bis 16, dann 20, 24, 32, 48, 64 |
| stufenlos | mal oder geteilt durch 1,25 (wie früher) |
| meine Stufen | nur die angekreuzten Stufen (`zoomEigene`) |

Steht der Zoom zwischen zwei Stufen (zum Beispiel nach dem Mausrad), springt die Taste zur nächsthöheren oder nächstniedrigeren Stufe. An den Enden (1 und 64) ertönt ein tiefer Ton.

**Ausrichtung** (`ausrichtung`, `ausrichtungRand`): "zentriert" (Standard) setzt den Fokus oder die Schreibmarke immer in die Mitte der Ansicht. "Innerhalb der Kante" lässt die Ansicht stehen, solange der Punkt (Schreibmarke) oder das Objekt im Ausschnitt abzüglich des Randes liegt (Rand 5 bis 45 Prozent der Ansicht, Standard 15); kommt er an den Rand, wandert die Ansicht gerade so weit, dass er wieder innerhalb des Randes liegt. Ein Objekt, das größer ist als die Ansicht, zeigt seinen Anfang. Das ruhige Bild hilft beim Tippen und Lesen. Hinweis: Ist "Maus beim Fokus mitführen" an, folgt die Maus nur, wenn die Ansicht sich bewegt.

**Stetiges Scrollen** (Schicht, dann **Strg+Umschalt+Pfeil**): Die Ansicht gleitet in die Richtung, bis etwas sie anhält. Die Schicht schließt sich dabei.

- **Plus / Minus** (auch Ziffernblock) ändern das Tempo während des Scrollens (5 Stufen: 150, 300, 600, 1200, 2400 Bildschirmpixel je Sekunde; Standard Stufe 3; auch auf der Einstellungsseite). Ansage "Tempo 4 von 5".
- **Strg+Umschalt+anderer Pfeil** ändert die Richtung.
- **Escape**, **jede andere Taste** (sie wirkt dann ganz normal), **Mausbewegung** oder ein **Fokuswechsel** halten an. Am Bildschirmrand ertönt ein tiefer Ton und das Scrollen hält an.
- Während des Scrollens ist das sanfte Gleiten ausgeschaltet und die Maus wird nicht mitgeführt; danach gilt wieder die Einstellung.

**Pos1** in der Schicht setzt die Ansicht in die Mitte des Bildschirms. **G** merkt Mitte und Vergrößerung (nur bis NVDA beendet wird), **Umschalt+G** stellt sie wieder her.

**Verfolgung nach Art** (`folgeMenues`, `folgeSteuerelemente`, `folgeText`): Menüs, Steuerelemente sowie Text und Dokumente lassen sich einzeln abschalten (alle an). Menüeinträge zählen zu Menüs, editierbare Felder und Dokumente zu Text, alles andere zu Steuerelementen. Ist die Art aus, bleibt die Ansicht stehen.

**Meldungen und Tooltips** (`folgeMeldungen` Standard an, `folgeTooltips` Standard aus, `meldungDauer` Standard 3 Sekunden): Erscheint eine Meldung (NVDA-Meldungsereignis, Benachrichtigung, Toast) oder ein Tooltip außerhalb der Ansicht, gleitet die Ansicht kurz dorthin und danach zurück - aber nur, wenn Sie inzwischen nichts bewegt haben (Maus, Fokus, Ansicht). Tooltips sind aus, weil sie meist an der Maus erscheinen, der die Lupe ohnehin folgt. Zu große Objekte (mehr als 40 Prozent des Bildschirms, etwa ein ganzes Fenster) gelten nicht als Meldung. Toasts liegen teils über der Lupe (offener Punkt, siehe oben).

**Schreibmarke und Fokus-Rahmen zeigen** (`schreibmarkeWann`, `fokusRahmenWann`): immer (Standard); nur bei Bewegung (die Markierung verschwindet, wenn sich 1,5 Sekunden nichts bewegt hat); nur in Ruhe (sie erscheint erst, wenn sich 0,8 Sekunden nichts bewegt hat). "Bewegung" heißt: die Schreibmarke oder das Fokus-Objekt hat den Ort gewechselt.

**Systeminfo** (Schicht **Umschalt+I**): kopiert einen Text in die Zwischenablage mit NVDA-Version, Add-on-Version, Windows-Version, ob die Lupenmaschine da ist und welche Funktionen sie kann, Grafik (Feature-Level, Qualitätsstufe), allen Bildschirmen (Größe, Skalierung) und allen NVZoom-Einstellungen. Ansage "Systeminfo kopiert". Pfade mit dem Benutzernamen stehen nicht darin.

## Teilung

Der Bildschirm wird in zwei Hälften geteilt: Das Fenster mit dem Fokus füllt die eine Hälfte (1:1, nicht vergrößert), die Lupe die andere. Die Lupe zeigt wie die angedockte Ansicht, was dem Fokus, der Maus und der Schreibmarke folgt. Die Teilung ist technisch die angedockte Ansicht plus eine Fensterverwaltung; die gewählte Ansicht (Z) bleibt gespeichert und gilt wieder, wenn die Teilung aus ist.

| Taste in der Lupen-Schicht (NVDA+Z, dann) | Funktion |
|---|---|
| T | Bildschirm teilen an oder aus (wie NVDA+Umschalt+T). Ohne gewähltes Programm öffnet sich der Reiter "Bildschirm teilen". |
| Alt+Pfeile | Trennlinie um 5 Prozent schieben (Pfeil in Richtung der Lupe macht die Lupe kleiner, Pfeil zum Fenster hin größer). Ansage "Lupe 55 Prozent". Die Schicht bleibt offen. |
| Alt+Umschalt+Pfeile | Trennlinie um 1 Prozent schieben. |

Dasselbe gibt es als Kachel "Bildschirm teilen" im NVZoom-Fenster (Reiter Lupe); die Seite steht und auf der Einstellungsseite NVZoom (Gruppe Ansicht und Teilung: "Teilung" und "Anteil der Lupe bei Teilung"). Die Trennlinie lässt sich auch mit der Maus ziehen; die Fenster rücken erst beim Loslassen nach. Anteil und Teilung werden gespeichert und bleiben nach einem NVDA-Neustart.

- Das Fenster mit dem Fokus füllt die ganze freie Hälfte. Seine alte Lage wird nur im Arbeitsspeicher gemerkt; beim Ausschalten (oder Beenden der Lupe) kehrt es dorthin zurück, aber nur, wenn es noch dort liegt, wo es hingesetzt wurde.
- Nicht angefasst werden: NVDA- und NVZoom-Fenster, maximierte Fenster (der Explorer rückt sie selbst), Vollbild (die Teilung pausiert), Menüs, Tooltips, ausgenommene Apps.
- Dialoge (Fenster mit Besitzer) behalten ihre Größe und werden nur in die freie Hälfte geschoben.
- Lässt sich ein Fenster nicht auf die Größe bringen (feste Größe, Mindestgröße, Administrator-Programm), sagt NVDA einmal "Dieses Fenster lässt sich nicht anpassen"; ein zu großes Fenster liegt an der Kante der freien Hälfte, der Überhang unter der Lupe.
- Mit der alten Lupenmaschine ohne Teilung erscheinen die Einstellungen nicht; Kachel und Tasten sagen "braucht eine neuere Lupenmaschine".
- Hinweis: Alt+Pfeile in der Schicht: Das Alt allein geht an das Programm; manche öffnen beim Loslassen ihre Menüleiste.

## Lokator

Wie ZoomTexts "Ansicht Lokator": Bei angedockter Ansicht (links, rechts, oben, unten) und bei der Teilung markiert der Lokator in der **nicht vergrößerten** Hälfte, welcher Bereich gerade vergrößert ist. Er bewegt sich mit der Lupe mit. Die Lupenmaschine zeichnet ihn selbst; NVZoom stellt nur Art, Farbe und Blinken ein.

| Wo | Was |
|---|---|
| Umschalt+O in der Lupen-Schicht (NVDA+Z, dann Umschalt+O) | Lokator weiterschalten: aus, Rahmen, Block (halbdurchsichtig gefüllt), Kreuz, aus. Ansage "Lokator: Rahmen". Ist die Ansicht nicht angedockt, schaltet die Taste trotzdem um und sagt dazu "(sichtbar bei angedockter Ansicht oder Teilung)". |
| Kachel "Lokator" (Bedienfenster, Reiter Lupe) | Dasselbe als Auswahl: Aus, Rahmen, Block, Kreuz. |
| Einstellungsseite NVZoom, Gruppe Ansicht und Teilung ("Lokator", Art; Standard Rahmen); Seite NVZoom: Erweitert, Gruppe Lokator | "Lokator" (Art), "Lokator-Farbe" (Farbliste wie beim Fokus-Rahmen; Standard Gelb), "Lokator blinken" (500 ms an, 500 ms aus; Standard aus). |

- Die Statusansage (Schicht S) nennt den Lokator, wenn die Ansicht angedockt ist oder die Teilung läuft.
- Die Einstellungen gelten sofort, nach einem Profilwechsel und beim Start der Lupe.
- Mit der alten Lupenmaschine ohne Lokator erscheinen die Einstellungen nicht; Kachel und Taste sagen "braucht eine neuere Lupenmaschine".
- Die Kachel "Einfrieren" ist dafür in den Reiter Werkzeuge gezogen (an die Stelle von "Qualität auto").

## Mitlesen (wie ZoomTexts AppReader und "Sprich und hervorheben")

NVDA liest, und die Lupe zeigt dazu **das gerade gesprochene Wort**. Die Ansicht folgt dem Wort. NVZoom schickt NVDA den Text Wort für Wort mit einer Marke davor; sobald die Stimme ein Wort spricht, setzt NVZoom die Hervorhebung auf dieses Wort. Der nächste Absatz wird schon vorher bereitgelegt, damit das Lesen nicht stockt.

| Taste (erst NVDA+Z) | Was passiert |
|---|---|
| D | Mitlesen ab der Schreibmarke. Im Browser ab dem Cursor im Lesemodus, sonst ab dem Fokus. |
| Umschalt+D | Mitlesen ab dem Mauszeiger. In Programmen mit Textfeldern ab dem Wort unter der Maus, im Browser ab dem Anfang des Absatzes oder Links unter der Maus. |
| D oder Umschalt+D noch einmal | Mitlesen beenden. |

**Wann es aufhört:** Escape, Strg oder jede andere Taste (NVDA bricht dann die Sprache ab, NVZoom räumt die Marke weg), ein Wechsel des Fokus (anderes Fenster, anderes Feld) oder das Ende des Textes. Umschalt hält NVDAs Sprache an wie immer; die Marke bleibt dann stehen.

**Einstellungen** (Einstellungsseite NVZoom: Lesen, Gruppe "Mitlesen"):

| Einstellung | Auswahl | Standard |
|---|---|---|
| Form der Hervorhebung | Block (halbdurchsichtig), Unterstrich, Rahmen | Block |
| Farbe der Hervorhebung | Farbliste wie beim Fokus-Rahmen | Gelb |
| Deckkraft in % | 10 bis 100 (wirkt beim Block) | 40 |
| Einheit der Hervorhebung | Wort, Zeile (die ganze Zeile des Worts), Satz (der Teil des Satzes in der Zeile des Worts) | Wort |

(Schlüssel in der nvda.ini: `mitlesenArt` 1 bis 3, `mitlesenFarbe`, `mitlesenDeckkraft`, `mitlesenEinheit` 0 bis 2.)

**Die Ansicht folgt dem Wort, ohne zu zittern:** Sie bewegt sich nur, wenn das Wort in die äußeren 12 Prozent der Ansicht kommt oder ganz draußen liegt. Am rechten Rand schiebt sie das Wort auf etwa 30 Prozent der Breite, bei einer neuen Zeile am linken Rand auf etwa 15 Prozent, nach unten auf etwa 35 Prozent der Höhe.

**Grenzen, ehrlich gesagt:**
- Programme ohne Text-Zugriff (Bilder, manche Spiele, einfache Schaltflächen): NVZoom sagt "Hier kann NVZoom nicht mitlesen" und liest bei D mit NVDAs normalem "Alles lesen" weiter.
- Stimmen, die keine Wörter melden (keine Index-Unterstützung): NVZoom sagt es an und hebt nur Zeilen hervor.
- Liefert das Programm für ein Wort kein Rechteck (manche Browser-Seiten), zeigt NVZoom ersatzweise die Zeile oder das ganze Objekt.
- Mit der älteren Lupenmaschine ohne Wort-Marke nimmt NVZoom den Fokus-Rahmen als Hervorhebung (Form und Deckkraft gelten dann nicht) und stellt ihn danach wieder her.
- Ist die Lupe aus, liest NVZoom trotzdem mit, aber ohne Marke.

## Zeiger-Lokator (dauerhaft)

Wie ZoomTexts Zeiger-Lokator: Die Lupe zeichnet dauerhaft eine Markierung um die Spitze des Mauszeigers, damit man ihn nie aus den Augen verliert. Anders als der Zeiger finden (Taste L, nur 2,5 Sekunden) bleibt sie stehen. Die Linie hat einen dunklen und einen hellen Saum und ist deshalb auf hellem und auf dunklem Grund zu sehen. Um die Zeigerspitze bleibt bei Kreuz und Fadenkreuz eine kleine Lücke frei.

| Art | Aussehen |
|---|---|
| Kreis | ein Ring um den Zeiger |
| Kreuz | eine waagrechte und eine senkrechte Linie über das ganze vergrößerte Bild |
| Fadenkreuz | ein kurzes Kreuz mit vier Armen |

| Wo | Was |
|---|---|
| Umschalt+L in der Lupen-Schicht (NVDA+Z, dann Umschalt+L) | weiterschalten: aus, Kreis, Kreuz, Fadenkreuz, aus. Ansage zum Beispiel "Zeiger-Lokator: Kreis, mittel, immer". |
| Einstellungsseiten NVZoom (Gruppe "Mauszeiger und Schreibmarke": die Art) und NVZoom: Erweitert (Gruppe "Zeiger-Lokator": Farbe, Größe, Anzeigebedingung) | "Zeiger-Lokator" (Art; Standard aus), "Farbe des Zeiger-Lokators" (Farbliste wie beim Fokus-Rahmen; Standard Gelb), "Größe des Zeiger-Lokators" (klein, mittel, groß; Standard mittel), "Zeiger-Lokator zeigen" (immer, oder nur bei Mausbewegung: nach etwa anderthalb Sekunden Ruhe blendet er weich aus und kommt mit der nächsten Bewegung zurück). |

- Die Farbfilter färben den Zeiger-Lokator nicht um; er hat immer die eingestellte Farbe.
- Er liegt unter dem eigenen Mauszeiger der Lupe und über dem Bild, der Schreibmarke und dem Fokus-Rahmen.
- Mit der alten Lupenmaschine ohne Zeiger-Lokator erscheinen die Einstellungen nicht; die Taste sagt "braucht eine neuere Lupenmaschine".
- Im Bedienfenster gibt es dafür noch keine Kachel (der Reiter Zeiger ist voll).

## Lesewerkzeuge (Sprich-Werkzeug, Textansicht, Zonen, Zwischenablage)

Vier Werkzeuge zum Lesen, wie ZoomTexts Sprich-Werkzeug, Textansicht, Zonen und Hintergrundleser. Sie benutzen dieselbe Mechanik wie das Mitlesen: NVDA spricht Wort für Wort, und die Lupe hebt das gesprochene Wort hervor. Im Bedienfenster liegen sie im Reiter **Lesen** (Kacheln: Mitlesen, Mitlesen ab Maus, Sprich-Werkzeug, Textansicht, Zone vorlesen, Zwischenablage, Einstellungen Textansicht).

| Taste (erst NVDA+Z) | Was passiert |
|---|---|
| Q | **Sprich-Werkzeug.** Ein durchsichtiges Fenster legt sich über den Bildschirm (Sie sehen es auch vergrößert). Mit der Maus einen Bereich aufziehen: beim Loslassen wird vorgelesen. Ein einfacher Klick liest die Zeile an dieser Stelle. Rechte Maustaste oder Escape bricht ab. **Ohne Maus:** Pfeiltasten holen einen Rahmen und verschieben ihn (20 Pixel, mit Strg 100), Umschalt+Pfeile ändern seine Größe, Eingabe liest vor. |
| Strg+T | **Textansicht** öffnen oder schließen (siehe unten). |
| Y | **Zone vorlesen**: die zuletzt gewählte Zone. |
| Umschalt+Y | **Nächste Zone** wählen (rundum) und vorlesen; NVDA nennt zuerst den Namen der Zone. |
| J | **Zwischenablage vorlesen** (Hintergrundleser). |
| Umschalt+J | **Text als Tondatei speichern** (MP3, Ordner Musik\NVZoom); noch einmal bricht ab. |
| X | **Fenster von einer KI beschreiben lassen** (ab Werk aus, braucht das Add-on AI Content Describer). |
| Umschalt+X | **Rückfrage** an die KI zum letzten Bild. |
| Strg+K | **Kamera** groß zeigen oder schließen. |

**Wie der Text gefunden wird (Sprich-Werkzeug und Zonen):** NVZoom fragt NVDA an einem Raster von Punkten im Bereich, was dort liegt. Textfelder und Dokumente liefern ihre Zeilen mit dem Platz jedes Worts, Schaltflächen, Beschriftungen und Links ihren Namen. Gelesen werden nur Wörter, die im Bereich liegen, von oben nach unten und links nach rechts. Findet sich so kein Text (Bilder, gezeichnete Schrift, Fenster ohne Zugriff), benutzt NVZoom die **Windows-Texterkennung (OCR)** auf dem Bereich - das dauert einen Augenblick und liest in der Sprache, die NVDA für die Texterkennung eingestellt hat. Jede Taste beendet das Vorlesen.

### Textansicht (wie ZoomTexts Prompter und Ticker)

Der Text des aktuellen Dokuments (im Browser: der Seite) ab der Schreibmarke bis zum Ende erscheint in einem Fenster, in großer Schrift und in einem Farbpaar nach Wahl. Zwei Arten:

- **Prompter:** Zeilen umgebrochen, das gesprochene Wort ist farbig unterlegt, das Fenster rollt mit.
- **Ticker:** eine Zeile läuft von rechts nach links, das gesprochene Wort ist unterlegt und bleibt etwa bei einem Drittel der Breite. Darunter steht der Text klein in einem normalen Textfeld, damit NVDA ihn lesen kann.

Das Fenster füllt den Bildschirm oder die untere Hälfte (Einstellung). Der Text steht in einem normalen, schreibgeschützten Textfeld, das NVDA mit seinen Lesebefehlen (Navigator-Objekt, Lesecursor) lesen kann.

| Taste im Fenster | Was passiert |
|---|---|
| Leertaste | Pause, noch einmal: weiter ab dem Wort, an dem es stand |
| Pfeil links / rechts | ein Wort zurück / vor (in der Pause nennt NVDA das Wort) |
| Pfeil hoch / runter | ein Satz zurück (steht man schon am Satzanfang: der Satz davor) / ein Satz vor |
| Plus / Minus | Schrift größer / kleiner (Schritte von 4 Punkt, 24 bis 96), gilt auch für das nächste Öffnen |
| F1 | Tasten ansagen |
| Escape | Textansicht schließen (auch wenn Sie in ein anderes Fenster wechseln, schließt sie sich, damit das Vollbild nichts aussperrt) |

Ist "Beim Öffnen vorlesen" aus, zeigt die Textansicht nur den Text; im Ticker läuft die Zeile dann gleichmäßig, die Leertaste hält sie an.

### Zonen (wie ZoomTexts Zonen)

Eine **Zone** hat einen Namen und ist ein Bereich des Bildschirms, entweder **fest** (immer dieselbe Stelle) oder **relativ zum Fenster** eines Programms (wandert mit, wenn Sie das Fenster verschieben).

- **Anlegen und ändern:** NVDA-Menü > Werkzeuge > **NVZoom: Zonen …**. Dort: *Neue Zone* (der Bereich wird wie beim Sprich-Werkzeug aufgezogen, dann Name und - wenn der Bereich in einem Programmfenster liegt - die Frage, ob die Zone dem Fenster folgen soll), *Umbenennen*, *Löschen*, *Vorlesen* (zum Testen) und das Kästchen **Änderungen melden**.
- **Vorlesen:** Y liest die zuletzt gewählte Zone, Umschalt+Y wählt die nächste und liest sie. Gibt es kein Fenster des Programms (Zone relativ), sagt NVDA das.
- **Änderungen melden:** NVZoom vergleicht alle 2 Sekunden einen kleinen Fingerabdruck der Pixel der Zone. Ändert sich etwas, kommt ein kurzer Ton, dann liest NVZoom die Zone vor (höchstens alle 4 Sekunden je Zone, und nicht, solange schon etwas vorgelesen wird). Das ist sparsam, aber bei Zonen mit Uhrzeit oder Animation meldet es dauernd.
- **Speicherort:** `%APPDATA%\nvda\nvZoom-zonen.json` (eine Textdatei, nicht im NVDA-Profil: alle Profile teilen dieselben Zonen; kaputte Einträge werden beim Laden übersprungen).

### Zwischenablage vorlesen (wie ZoomTexts Hintergrundleser)

J liest den Text, der in der Zwischenablage liegt. Einstellung "Text in der Textansicht zeigen" (Standard an): dann erscheint er dabei in der Textansicht, sonst wird nur gesprochen. NVDA selbst kann Sprache **nicht** in eine Audiodatei schreiben. Wer es trotzdem möchte, schaltet "Zwischenablage zusätzlich als Audiodatei speichern" ein (nur sichtbar, wenn Windows-SAPI in diesem NVDA erreichbar ist): Windows spricht den Text dann mit seiner **Standardstimme** (nicht mit der Stimme von NVDA) in eine WAV-Datei im Ordner `Dokumente\NVZoom`, im Hintergrund.

### Einstellungen (Einstellungsseite NVZoom: Lesen, Gruppe "Textansicht und Zwischenablage")

| Einstellung | Auswahl | Standard | Schlüssel in der nvda.ini |
|---|---|---|---|
| Textansicht: Art | Prompter, Ticker | Prompter | `textansichtArt` 0 oder 1 |
| Textansicht: Platz | Vollbild, Untere Hälfte | Vollbild | `textansichtPlatz` 0 oder 1 |
| Textansicht: Schriftart | Arial, Segoe UI, Verdana, Tahoma, Atkinson Hyperlegible | Arial | `textansichtSchrift` |
| Textansicht: Schriftgröße | 24 bis 96 Punkt | 48 | `textansichtGroesse` |
| Textansicht: Farbpaar | dieselbe Liste wie bei der Lesezeile | Gelb auf Schwarz | `textansichtFarbpaar` |
| Textansicht: beim Öffnen vorlesen | an/aus | an | `textansichtVorlesen` |
| Zwischenablage: Text in der Textansicht zeigen | an/aus | an | `zwischenablageAnzeigen` |

**Grenzen, ehrlich gesagt:**
- Die Texterkennung von Windows liest keine Handschrift und macht bei sehr kleiner oder verzierter Schrift Fehler. Bei OCR-Text gibt es nur das Rechteck des einzelnen Worts, keine Satzzeichen-Feinheiten.
- Wird das Vorlesen von einer Taste unterbrochen, ist es beendet; nur in der Textansicht geht es nach einer fremden Unterbrechung (z. B. eine NVDA-Ansage) selbst nach einem Moment weiter.
- Die Textansicht zeigt Text, keine Formatierung (Überschriften, Fettdruck, Bilder fehlen).

## Einfrieransichten (wie ZoomTexts Einfrieransicht, "Freeze View")

Bis zu **vier Kästen** in der Lupe, die je einen **Bereich des Bildschirms** mit eigener Vergrößerung an einem **festen Platz** zeigen - zum Beispiel eine Uhr, ein Chat oder die Statuszeile, die ständig im Blick bleiben sollen, während die Lupe woanders arbeitet. Die Kästen werden in der Lupe selbst gezeichnet (keine zusätzlichen Fenster), mit dem **Farbfilter, der Farbanpassung und der Glättung der Lupe** (nur "kantenscharf" zeichnet im Kasten bikubisch). Jeder Kasten hat einen **Rahmen** (Farbe und Stärke wie der Fokus-Rahmen) und oben links eine kleine **Nummer** 1 bis 4. Sie gelten in allen Ansichtsarten: Vollbild, Lupenfenster, Zeilenlupe, angedockt und Teilung (dort liegen sie im Streifen der Lupe).

| Taste (erst NVDA+Z) | Was passiert |
|---|---|
| Strg+F | **Neue Einfrieransicht.** Der Bereich wird wie beim Sprich-Werkzeug gewählt: mit der Maus aufziehen, oder mit den Pfeiltasten einen Rahmen verschieben (20 Pixel, mit Strg 100), Umschalt+Pfeile ändern die Größe, Eingabe bestätigt, Escape bricht ab. Danach erscheint der Kasten an einem freien Platz (zuerst rechts oben, dann die anderen Ecken); NVDA sagt Nummer, Größe, Vergrößerung und Platz an. |
| Umschalt+F | **Alle Einfrieransichten aus.** Noch einmal Umschalt+F innerhalb von 8 Sekunden **löscht die Liste**. |

**Größe des Kastens:** Bereich mal Vergrößerung. Vorgabe ist die **doppelte Vergrößerung der Lupe** (Lupe 3-fach: Kasten 6-fach), aber der Kasten füllt **höchstens 45 Prozent** der Breite und der Höhe der Lupenausgabe. Bei breiten Bereichen (Statuszeile, Textzeile) darf er bis 95 Prozent breit werden, damit er mindestens so stark vergrößert wie die Lupe; reicht auch das nicht, wird die Vergrößerung kleiner (das Seitenverhältnis des Bereichs bleibt, der Rest des Kastens ist dunkel in der Rahmenfarbe). Ändert sich die Ansicht der Lupe (angedockt, Teilung ...), wandern die Kästen mit.

**Verwalten:** NVDA-Menü > Werkzeuge > **NVZoom: Einfrieransichten …**. Dort stehen die Liste und für die gewählte Einfrieransicht: *an/aus*, *Vergrößerung* (1 bis 16-fach), *Platz* (Ecke oben rechts, oben links, unten rechts, unten links, Mitte oben, Mitte unten), *Standbild* oder live, außerdem *Neue Einfrieransicht …* und *Löschen*. Änderungen gelten sofort und werden gespeichert.

- **Live** (Standard): der Kasten zeigt immer, was im Bereich gerade ist; gezeichnet wird nur, wenn sich dort etwas ändert (im Leerlauf kostet er nichts).
- **Standbild:** der Kasten zeigt ein Bild des Bereichs vom Zeitpunkt des Einschaltens und ändert sich nie mehr (kostet ebenfalls nichts). Wer es erneuern will, schaltet die Einfrieransicht aus und wieder an. Mit Standbild wird die smarte Invertierung zur einfachen Invertierung, und Ausnahmen (A) gelten nicht.
- **Speicherort:** `%APPDATA%\nvda\nvZoom-einfrieren.json` (eine Textdatei, nicht im NVDA-Profil; kaputte Einträge werden beim Laden übersprungen). Beim Start der Lupe stehen die eingeschalteten Einfrieransichten wieder da; ein Standbild zeigt dann den Bildschirm von jetzt.
- Der Bereich gilt in **echten Bildschirmpixeln**; er wird nur gezeichnet, solange er auf dem Bildschirm liegt, den die Lupe gerade zeigt. Verschieben Sie das Fenster, das Sie beobachten, bleibt der Kasten bei der alten Stelle - legen Sie die Einfrieransicht dann neu an. Ein Einstellungsfeld gibt es nicht.
- Ohne neue Lupenmaschine sagt die Taste "braucht eine neuere Lupenmaschine". Im Bedienfenster gibt es noch keine Kachel dafür.

## Kontextansicht (wie ZoomTexts "kontextbezogene Ansicht")

Ein Kasten in der Lupe, der **automatisch Zusatzinformation von woanders auf dem Bildschirm** zeigt, solange der Fokus an der passenden Stelle ist (ab Werk an; Einstellungsseite NVZoom: Lesen, Gruppe "Kontextansicht"). Er ist der **vierte Einfrier-Kasten** (Nummer 4): Solange die Kontextansicht an ist, gibt es höchstens drei eigene Einfrieransichten.

| Taste (erst NVDA+Z) | Was passiert |
|---|---|
| Umschalt+K | **Kontextansicht an oder aus**, mit Ansage. (K allein bleibt "Maus mitführen".) |
| Umschalt+B | **Fette Schrift an oder aus**, mit Ansage. |

| Regel | Wann | Zeigt |
|---|---|---|
| Excel | Fokus in einer Tabellenzelle (appModule excel, Rolle Tabellenzelle) | Namenfeld und Bearbeitungsleiste |
| Suche | Fokus in einer Ergebnisliste der Startmenü-/Windows-Suche (Prozesse searchhost, searchapp, searchui, startmenuexperiencehost) | das Suchfeld |
| Dialog | Fokus auf OK, Abbrechen, Ja, Nein, Wiederholen, Schließen, Speichern ... in einem Dialog | die statischen Texte (Meldungstext) des Dialogs |

- **Platz:** automatisch nahe beim Fokus (zuerst darüber, dann darunter, rechts, links; nie auf dem Fokus), sonst die erste freie Ecke; oder eine feste Stelle (wie bei den Einfrieransichten). **Vergrößerung:** automatisch wie bei den Einfrieransichten (doppelte Lupenvergrößerung) oder 1 bis 16-fach.
- **Nur bei Bedarf:** Der Kasten erscheint nicht, wenn die Zusatzinformation schon (zu 90 Prozent) in der Lupe zu sehen ist (Einstellung abschaltbar). Bei Lupe aus, Übersicht und ausgenommener App ist er aus.
- **Technik:** Gesucht wird nur bei einem Fokuswechsel (mit Zeitbudget von 0,15 s, Ergebnis je Fenster zwischengespeichert, Nichtgefundenes 5 s); das Rechteck wird alle halbe Sekunde nachgeführt. Die Namen und Klassen (Excel: Fensterklassen `EXCEL<`/`EXCEL6`, Namen "Bearbeitungsleiste", "Namenfeld") sind ohne Test im echten Excel angenommen; der Testhelfer-Befehl `kontext` (Aktionen `excelSuche`, `baum`) zeigt, was NVDA wirklich liefert.
- **Word-Kommentare** fehlen noch: die Sprechblase im Seitenrand lässt sich ohne Test im echten Word nicht verlässlich finden.
- Konfiguration: `kontextAn`, `kontextExcel`, `kontextSuche`, `kontextDialog`, `kontextWord`, `kontextNurFremd`, `kontextZoom` (0 = automatisch), `kontextPlatz` (0 = automatisch, 1 bis 6 = feste Stelle).

## Mehrere Bildschirme: nur einen vergrößern (14.12.2026)

Einstellung "Vergrößern auf" (Einstellungsseite NVZoom, ganz am Ende; Konfig-Schlüssel `nurBildschirm`) und die Schichttaste **N** (NVDA+Z, dann N): nur der Bildschirm unter der Maus wird vergrößert, noch einmal N (oder auf dem schon gewählten Bildschirm) wieder alle. Die Lupe liegt nur auf dem gewählten Bildschirm, folgt Maus und Fokus nur dort und bleibt stehen, wenn beide auf dem anderen Bildschirm sind. Maschine: `lm_setzeNurBildschirm`, Logik: `bildschirme.py`.

## Das Bedienfenster (wie ZoomTexts Werkzeugleiste)

Öffnen: **NVDA+Strg+Umschalt+O**, in der Lupen-Schicht **U**, oder NVDA-Menü > Werkzeuge > **NVZoom: Bedienfenster**. Noch einmal dieselbe Taste oder **Escape** verbirgt es.

- Oben fünf **Reiter**: Lupe, Lesen, Zeiger, Farben, Werkzeuge (wechseln auch mit **Strg+Tab** / **Strg+Umschalt+Tab**), daneben der Schalter **Lupe an/aus** und der Pfeil zur **Mini-Leiste** (nur Zoom und An/Aus).
- Links die **Vergrößerung** mit Minus, Plus und den Schnellwahlen 2×, 4×, 8×, 16×.
- Rechts bis zu acht **Kacheln**: großes Symbol, der aktuelle Wert in fetter Schrift und - wenn sie kurz ist - die Taste in der Ecke. Den **Namen** zeigt ein großes Schild **immer rechts neben der Kachel**, sobald die Maus darüber ist oder die Kachel den Tastaturfokus hat; Symbol und Wert bleiben frei.
- Bedienen: Klick, **Leertaste** oder **Eingabe** = dasselbe wie die Taste (nächster Wert, an/aus). Kacheln mit mehreren Werten haben unten rechts einen Pfeil: Klick darauf, **Alt+Pfeil runter** oder **F4** öffnet die Liste aller Werte.
- NVDA sagt bei jeder Kachel Name, Wert und Taste, z. B. "Ansicht: Vollbild, Taste Z".
- Der frühere Reiter "Vorlesen" ist weggefallen (er war nur eine zweite Fernbedienung für NVDAs Sprache). Im Reiter **Lesen** stehen dafür die Kachel **Alles lesen** (NVDAs "Alles lesen" starten/stoppen, liest im zuletzt benutzten Programm ab der Schreibmarke) und die Kachel **Stimme und Tempo** (öffnet NVDAs Einstellungen auf der Seite Sprache). Stimme, Tempo, Lautstärke, Tastaturecho und Satzzeichen stellt NVDA selbst ein.
- Die Farbfilter stehen nur im Reiter **Farben**. Die Kacheln **Kontextansicht** (Reiter Lupe), **Zeiger-Lokator** (Reiter Zeiger) und **Einfrieransichten** (Reiter Werkzeuge) kamen dazu.
- Welche Programme vergrößert werden (ja, jetzt nicht, nie) und welche eigene Einstellungen haben, steht im Reiter **Programme** des Bedienfensters.
- Farben des Fensters: Einstellungsseite NVZoom: Erweitert, "Farben des Bedienfensters" (Dunkel, Hell, Gelb auf Schwarz).
## Farben, Zeiger und Schreibmarke: Einstellungsseite

Alles hier steht auch auf den Einstellungsseiten (NVDA-Menü, Einstellungen, **NVZoom**, **NVZoom: Lesen**, **NVZoom: Erweitert**; die meisten auf der ersten). Es gibt keine freien Farbwähler: Sie wählen aus Listen mit Namen.

| Einstellung | Auswahl |
|---|---|
| Farbfilter | normal, invertiert, grau, smart invertiert, Helligkeit invertiert, Gelb auf Schwarz, sechs weitere Farbpaare, eingefärbt in fünf Farben |
| Helligkeit | -50 % bis +50 % in Schritten von 10 (0 = unverändert) |
| Kontrast | -50 % bis +50 % (-50 % = halb so viel Kontrast, +50 % = doppelt so viel) |
| Sättigung | -50 % bis +50 % (-50 % = ganz grau, +50 % = doppelt so kräftig) |
| Tönung | aus, Sepia, Blau, Gelb, Grün, Rot (färbt den Grund der ganzen Ansicht leicht ein) |
| Mauszeiger-Farbe | Standard, Invertiert, Gelb, Grün, Rot, Magenta, Cyan (einfarbig bis zum Rand; Invertiert: hell auf dunklem, dunkel auf hellem Grund) |
| Schreibmarke hervorheben | aus, Balken (kräftige senkrechte Linie), Keile (Dreiecke oben und unten), Rahmen, ein Keil (nur unten), Kreis |
| Schreibmarken-Farbe | Rot, Orange, Gelb, Grün, Cyan, Magenta, Weiß |
| Schreibmarken-Dicke | dünn, mittel, dick, sehr dick |
| Ansicht | Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten (Reihenfolge wie bei der Taste Z) |
| Anteil | Größe von Lupenfenster, Zeilenlupe und angedockter Lupe in Prozent des Bildschirms (angedockt 20 bis 80, Lupenfenster 10 bis 80, Zeilenlupe 5 bis 80) |
| Zoom mit Mausrad | aus, Strg + Mausrad, Strg + Alt + Mausrad, Strg + Umschalt + Mausrad |

Helligkeit, Kontrast, Sättigung und Tönung wirken **nach** dem Farbfilter. Die Schreibmarken-Hervorhebung, der Fokus-Rahmen und die Zeiger-Ringe werden von den Farbfiltern nicht umgefärbt. Die Schreibmarke gibt es nur in Textfeldern (Dokument, Eingabefeld), nicht bei Schaltern und Listen.

**Helligkeit invertiert** (Farbfilter 6 in der Liste): Nur die Helligkeit wird gespiegelt, der Farbton bleibt. Weiß wird Schwarz, Schwarz wird Weiß, Grau wird wie bei "invertiert" umgekehrt, aber Rot bleibt rötlich und Blau bläulich (kräftige Farben werden dabei blasser). Gut für Leser, die helle Seiten dunkel haben wollen, ohne dass die Farben ins Gegenteil kippen. Gilt in allen Glättungen und auch auf alter Grafikkarte. Mit einer alten Lupenmaschine ohne diesen Filter fehlt der Eintrag.

### Smarte Invertierung: wie sie entscheidet

Die Lupe schaut sich die Umgebung jeder Stelle an. Besteht sie fast nur aus zwei Farben (Schrift und Grund) oder aus einer ruhigen Fläche, ist es Text oder Oberfläche und wird invertiert. Verteilen sich die Farben über viele Töne (Verläufe, Fotos, Rauschen), ist es ein Bild und bleibt unverändert. Am Rand eines Bildes gibt es einen weichen Übergang von wenigen Pixeln. Ein ganz glatter Verlauf ohne jedes Rauschen sieht für die Lupe aus wie ein Bild; eine ganz glatte Fläche wie ein Fenster-Hintergrund.

## Direkte Tasten (ohne Schicht)

Nur fünf Dinge haben eine Taste ohne Schicht. Die Tasten mit **NVDA+Strg+Umschalt** sind bewusst **ohne Alt**: NVDA+Alt öffnet in Firefox beim Loslassen die Menüleiste. Alle anderen Befehle gehen in der Schicht (NVDA+Z und ein Buchstabe), im Bedienfenster oder mit einer Taste, die man selbst unter "Eingaben zuweisen" vergibt. (Früher gab es viel mehr direkte Tasten; neun davon bedeuteten in der Schicht etwas anderes und wurden verwechselt.)

| Taste | Funktion |
|---|---|
| NVDA+Strg+Umschalt+Z | Lupe an oder aus |
| NVDA+Strg+Umschalt+U oder Ziffernblock Plus | Vergrößerung erhöhen |
| NVDA+Strg+Umschalt+J oder Ziffernblock Minus | Vergrößerung verringern |
| NVDA+Strg+Umschalt+O | Bedienfenster zeigen oder verbergen |
| NVDA+Z | Lupen-Schicht öffnen |

## Zoom mit dem Mausrad

Über NVDA-Tasten ist das Mausrad nicht belegbar (NVDA vergibt Gesten nur für Tastatur und Braillezeile). Darum erledigt die Lupe das selbst mit einem Maus-Haken. Auf der Einstellungsseite gibt es die Auswahl **Zoom mit Mausrad**:

| Auswahl | Wirkung |
|---|---|
| aus (Standard) | Das Mausrad bleibt unverändert. Sicher für alle, die Strg+Mausrad in Browsern nutzen. |
| Strg + Mausrad | Strg gedrückt halten und drehen: vom Benutzer weg = näher heran, zum Benutzer = weiter weg (Schritte von 1,25, 1-fach bis 64-fach) |
| Strg + Alt + Mausrad | dasselbe mit Strg und Alt |
| Strg + Umschalt + Mausrad | dasselbe mit Strg und Umschalt |

Es zählen **genau** die gewählten Tasten: bei "Strg + Mausrad" zoomt Strg+Alt+Rad nicht, sondern geht ganz normal an das Programm. Wenn die Lupe zoomt, wird das Rad-Ereignis verschluckt (das Programm darunter zoomt nicht zusätzlich). Der neue Zoom wird angesagt (bei schnellem Drehen nur der Endwert) und gespeichert. Der Haken läuft in einem eigenen Faden der Lupe, steht nur, solange die Lupe an ist, und verzögert die Maus nicht.

## Alle Tasten ändern

Jeder Befehl, auch die Einstiegstaste der Schicht, steht in NVDA unter **NVDA-Menü, Einstellungen, Eingaben zuweisen**, Kategorie **NVZoom**. Dort können Sie Tasten ändern oder neu vergeben. Alle Befehle außer Lupe an/aus, Zoom, Bedienfenster und Schicht haben dort **keine Standardtaste**; Sie können jedem bei Bedarf eine direkte Taste geben. Die Buchstaben **innerhalb** der Schicht sind fest.

## Geprüft: keine Kollision mit NVDA

NVZoom überschreibt keine NVDA-Standardgeste (Stand NVDA 2026.2, aus dem Quellcode gelesen und im Selbsttest `logik.py` automatisch geprüft). Wichtig zu wissen:

- Die eingebaute NVDA-Lupe nutzt NVDA+Umschalt+W (an/aus), NVDA+Umschalt+Plus/Minus (Zoom), NVDA+Umschalt+I (Farbfilter), NVDA+Umschalt+L (Übersicht) und NVDA+Alt+Pfeile (Verschieben). Wir nutzen diese Tasten nicht. Beide Lupen gleichzeitig laufen zu lassen ist nicht sinnvoll; NVZoom schaltet die eingebaute beim Start aus.
- NVDA+Strg+Umschalt+F1 (Protokollausschnitt kopieren) und, im Laptop-Layout, NVDA+Strg+Umschalt+Punkt sowie NVDA+Strg+Umschalt+Pfeile/Bild-Tasten sind belegt. Wir nutzen keine davon.
- ZoomText öffnet seinen Befehlsmodus mit Feststelltaste+Leertaste. Ist die Feststelltaste die NVDA-Taste, ist das NVDA+Leertaste (Lesemodus/Fokusmodus) - unantastbar. NVDA+Umschalt+Leertaste (Einzelbuchstaben-Navigation) und NVDA+Strg+Leertaste (zurück aus einem eingebetteten Objekt ins Dokument) sind ebenfalls belegt. Darum öffnet die Schicht mit **NVDA+Z** (Z wie Zoom), das NVDA nicht belegt. Wer NVDA+Z schon für ein anderes Add-on nutzt, legt die Einstiegstaste unter "Eingaben zuweisen" neu fest.

## Programme und Einrichtung (wie ZoomText "Programmeinstellungen", "Startassistent" und "Konfigurationen")

### Einstellungen für dieses Programm mit einem Handgriff (Schicht, dann Umschalt+U)

1. Das Programm in den Vordergrund holen (zum Beispiel Word) und die Lupe so einstellen, wie sie dort sein soll.
2. **NVDA+Z, dann Umschalt+U.** NVZoom legt ein NVDA-Konfigurationsprofil **"NVZoom - winword"** (Programmname klein, ohne .exe) mit einem App-Auslöser an, schreibt die aktuellen NVZoom-Werte hinein und sagt: "Einstellungen für winword gespeichert, gelten ab jetzt automatisch".
3. Sobald dieses Programm im Vordergrund ist, wechselt NVDA das Profil, und die Lupe übernimmt die Werte sofort. Ändern Sie im Programm etwas an der Lupe (Zoom, Filter ...), landet das im Profil des Programms.

- Ins Profil kommen **nur die NVZoom-Werte** (Abschnitt `nvZoom`), keine anderen NVDA-Einstellungen. Nicht dabei sind die Werte, die für das ganze Add-on gelten: `beimStart`, `ausnahmen` und `assistentGezeigt`.
- Der Profilname enthält bewusst **keinen Doppelpunkt**: Profilnamen sind Dateinamen, und der Doppelpunkt ist dort verboten.
- Ist **ein NVDA-Fenster vorn** (zum Beispiel die Einstellungen), gilt das zuletzt benutzte fremde Programm.
- **Gibt es das Profil schon**, fragt ein kleiner Dialog: "Aktuelle Werte übernehmen", "Profil löschen" oder "Abbrechen".
- Auf der Einstellungsseite **NVZoom: Erweitert**, Gruppe **Programme, Export und Import**, steht die Liste aller Programme mit eigenen Einstellungen und der Knopf **Profil löschen**. Alle Profile sind auch in NVDAs Dialog "Konfigurationsprofile" sichtbar (dort lässt sich der Auslöser von Hand ändern).
- Von Hand geht es weiterhin über NVDA-Menü > Konfigurationsprofile > Neu, Auslöser "Aktuelles Programm".

### Startassistent "NVZoom: Einrichten"

Beim **ersten Start** des Add-ons (Konfig `assistentGezeigt`, Standard aus) und jederzeit über **NVDA-Menü > Werkzeuge > NVZoom: Einrichten** öffnet sich ein Dialog mit wenigen Seiten. Jede Seite hat eine Überschrift, einen Erklärtext (mit den Pfeiltasten lesbar; NVDA sagt ihn beim Blättern selbst an), die Auswahl, und unten **Zurück**, **Weiter** (auf der letzten Seite **Fertig**) und **Abbrechen**. Escape bricht ab, Eingabe im Erklärtext ist "Weiter".

| Seite | Auswahl |
|---|---|
| Willkommen | nur Text |
| Vergrößerung | 2-, 3-, 4-, 6-, 8-fach |
| Farben | normal, invertiert, smart invertiert, Helligkeit invertiert, Gelb auf Schwarz, zwei Farben, eingefärbt (nur, was die Lupenmaschine kann) |
| Mauszeiger | Größe; Farbe (mit neuer Lupenmaschine) |
| Schreibmarke | Hervorhebung (aus, Balken, Keile, Rahmen, ein Keil, Kreis) und Farbe (mit neuer Lupenmaschine) |
| Start | Lupe beim Start von NVDA: aus, an, wie beim Beenden |
| Ansicht | Vollbild oder Teilung (Lupe oben, rechts, unten, links; Teilung nur mit neuer Lupenmaschine) |
| Fertig | Zusammenfassung der Auswahl |

Die Auswahl zeigt zuerst den **aktuellen** Wert. **Fertig** schreibt die Werte und wendet sie sofort an; **Abbrechen** ändert nichts. In beiden Fällen kommt der Assistent nicht von selbst wieder.

Der Assistent erscheint **nicht** in sicheren Bildschirmen (Anmeldung, Windows-Abfragen), **nicht**, wenn NVDA als Installationsprogramm (`--launcher`) läuft, und erst, wenn kein anderer Dialog offen ist (zum Beispiel NVDAs Willkommensdialog): NVZoom prüft einige Sekunden nach dem Laden alle anderthalb Sekunden und öffnet ihn nach zwei freien Prüfungen hintereinander.

### Export und Import der Einstellungen

Auf der Einstellungsseite NVZoom: Erweitert, Gruppe **Programme, Export und Import**:

- **Einstellungen exportieren...** speichert die zuletzt gespeicherten NVZoom-Werte in eine JSON-Datei (Standardname `NVZoom-Einstellungen.json`): Format-Kennung `NVZoom-Einstellungen`, Versionsnummer `1` und alle Schlüssel des Abschnitts `freieLupe` (außer `assistentGezeigt`). Die Datei ist Text und lässt sich mit jedem Editor lesen.
- **Einstellungen importieren...** liest eine solche Datei. Jeder Wert wird gegen die Vorgaben der Konfiguration geprüft: **unbekannte Schlüssel werden ignoriert**, Werte vom falschen Typ **übersprungen** (mit Hinweis), Zahlen außerhalb der Grenzen **an die Grenzen angepasst**. Danach sagt NVZoom an, wie viele Einstellungen übernommen wurden. Die Werte gelten sofort; schließen Sie die Einstellungen mit **OK**, damit alles wirksam wird (Änderungen, die Sie vorher auf derselben Seite gemacht haben, gelten dann nicht).
- Eine Datei, die kein JSON ist oder nicht von NVZoom stammt, wird mit einer Fehlermeldung abgelehnt; es ändert sich nichts.

Beim Umbenennen der internen Kennung `[freieLupe]` in `[nvZoom]` hat NVZoom die Werte beim ersten Start selbst übernommen (Basis und alle Profile). Der Export bleibt nützlich als Sicherung und zum Übertragen auf einen anderen Rechner.

## Alter oder schwacher Rechner

Die Lupe soll auch auf einem alten Rechner flüssig laufen. Dafür gibt es zwei Dinge:

- **Qualität automatisch anpassen** (immer an, keine Einstellung mehr): Die Lupe misst laufend, wie lange ein Bild braucht, und wählt auf einem langsamen Rechner selbst eine leichtere Darstellung. Das geschieht unsichtbar, ohne Ansage und ohne Schild. Auf einem schnellen Rechner passiert nichts.
- **Alte Grafikkarte** (Direct3D-Feature-Level 10_0 oder 10_1 statt 11_0): Die Lupe läuft mit einer einfachen Darstellung (Vergrößern aus/bilinear/bikubisch, alle Farbfilter außer smart invertiert, Zeiger, Rahmen, Schreibmarke, Lesezeile). "Kantenscharf" zeichnet dann bikubisch, "smart invertiert" wie "normal". Der Status sagt es an ("Alte Grafikkarte: einfache Darstellung, ..."). Voraussetzung der Bildschirmaufnahme: Windows 8 oder neuer und ein Grafiktreiber nach WDDM 1.2.
