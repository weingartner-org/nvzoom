# NVZoom – Handbuch

NVZoom ist eine freie Bildschirmlupe für den Screenreader NVDA. Dieses Handbuch ist für Menschen, die noch etwas sehen und den Bildschirm vergrößern möchten. Viele von Ihnen kommen von ZoomText. Dafür gibt es ein eigenes Kapitel (Kapitel 14).

Der Text ist in kurzen Kapiteln geschrieben. Am Anfang steht die Liste der Kapitel. In NVDA springen Sie im Browser mit der Taste H von Überschrift zu Überschrift. Mit 2 springen Sie zur nächsten Überschrift der zweiten Ebene, das ist jeweils ein Kapitel.

Stand: Oktober 2026. Alles, was hier steht, gibt es in NVZoom wirklich. Was fehlt, steht im Kapitel 15.

## 1. Was ist NVZoom

NVZoom vergrößert den Bildschirm. Es läuft als Zusatzprogramm (Add-on) in NVDA. Sie brauchen kein zweites Programm. NVZoom ist kostenlos und ohne Werbung. Es braucht keine Aktivierung und keinen Schlüssel.

**Was NVZoom kann:**

- Den ganzen Bildschirm oder einen Teil vergrößern, von 1-fach bis 64-fach.
- Sieben Ansichten: Vollbild, Lupenfenster, Zeilenlupe und vier angedockte Streifen. Dazu die Teilung: der Bildschirm wird geteilt, auf der einen Seite die Lupe, auf der anderen das Programm.
- Farben ändern: invertieren, grau, smart invertiert und mehr.
- Einen großen Mauszeiger, eine hervorgehobene Schreibmarke (der blinkende Strich beim Tippen) und einen Rahmen um das Element mit dem Fokus.
- Dem Fokus, der Schreibmarke und der Maus folgen.
- Lesen: NVDA liest vor, und die Lupe markiert das gerade gesprochene Wort.
- Alles mit Tasten bedienen, ohne Maus.

**Was NVZoom besser macht, als Sie es vielleicht gewohnt sind:**

- **Schärfe.** Kleine Schrift bleibt auch bei starker Vergrößerung scharf. Die Lupe glättet Kanten und entfernt bunte Farbränder. Auf Wunsch zeichnet sie die Schrift in der Vergrößerung ganz neu (Kapitel 6).
- **Wenig Verbrauch.** NVZoom braucht sehr wenig Rechenleistung und Speicher. Es startet in Sekundenbruchteilen. Auf einem alten Rechner schaltet es selbst auf eine leichtere Darstellung zurück.
- **Kostenlos.** Für alle.
- **Keine Eingriffe in Windows.** NVZoom ändert keine Windows-Einstellungen.
- **Bedienung für Tastatur und Screenreader zuerst.** NVDA sagt bei jedem Schalter Name, Wert und Taste an.

**Ein paar Wörter, die in diesem Handbuch vorkommen:**

- **Add-on:** Ein Zusatz für NVDA. NVZoom ist ein Add-on.
- **Fokus:** Das Element, das gerade Tastatureingaben bekommt, zum Beispiel ein Eingabefeld oder eine Schaltfläche.
- **Schreibmarke:** Der blinkende Strich in einem Textfeld. Er zeigt, wo der nächste Buchstabe erscheint.
- **Mauszeiger:** Der Pfeil, den Sie mit der Maus bewegen.
- **Profil:** Eine gespeicherte Gruppe von Einstellungen in NVDA. Man kann für jedes Programm ein eigenes Profil haben.
- **Lupenmaschine:** Der Teil von NVZoom, der das vergrößerte Bild zeichnet. Er steckt im Add-on.

In NVDAs Add-on-Liste heißt das Add-on "NVZoom - Bildschirmlupe für NVDA". Intern (Ordnername, Einstellungen) heißt es "nvZoom". Frühere Fassungen hießen intern "freieLupe", nach dem früheren Namen von NVZoom.

## 2. Installieren und erster Start

### Was Sie brauchen

- NVDA ab Version 2026.2.
- Windows in der Version, die NVDA 2026.2 verlangt. Die Bildschirmaufnahme braucht Windows 8 oder neuer und einen Grafiktreiber nach WDDM 1.2. Das trifft auf fast jeden PC zu.
- Das **installierte** NVDA, nicht das tragbare und nicht die vorübergehende Kopie aus dem Installationsprogramm („Weiter ausführen“). Nur das installierte NVDA darf die Lupe über alle anderen Fenster legen. Sonst erscheinen Startmenü, Suche, Vorschaubilder der Taskleiste und QuickInfos klein und unvergrößert über der Lupe, ebenso Fenster mit Administratorrechten. NVZoom sagt das beim Einschalten einmal an. Läuft NVDA mobil oder als vorübergehende Kopie, bietet NVZoom dabei gleich an, NVDA zu installieren („Jetzt installieren“ öffnet das Installationsfenster von NVDA; das Kästchen zum Kopieren der Konfiguration angekreuzt lassen, damit NVZoom mitkommt; „Nicht mehr fragen“ schaltet Frage und Ansage ab). Wer NVDA nicht installieren darf (zum Beispiel an einem Schulrechner): Solange Startmenü, Suche, Infocenter, Schnelleinstellungen oder eine Vorschau der Taskleiste offen sind, schaltet NVZoom auf die eingebaute Vergrößerung von Windows um, mit demselben Zoom und Filter (invertiert oder grau). Sie folgt Maus und Fokus, ist aber weicher als NVZoom und ohne eigene Zeigerfarbe, Rahmen und Schreibmarke; QuickInfos bleiben klein. Schließt sich das Startmenü, kommt das NVZoom-Bild zurück. Die Systeminfo (Umschalt+I in der Schicht) nennt es in der Zeile „UIAccess“.

### Installieren

1. Suchen Sie die Datei mit der Endung **.nvda-addon**. Sie heißt zum Beispiel `nvZoom-0.2.0.nvda-addon`.
2. Öffnen Sie die Datei im Explorer mit der Eingabetaste.
3. NVDA fragt, ob Sie das Add-on installieren möchten. Antworten Sie mit Ja.
4. NVDA bietet an, neu zu starten. Starten Sie neu.

**Wenn Sie eine frühere Fassung (intern "freieLupe") haben:** Installieren Sie das neue Paket einfach darüber. NVZoom markiert das alte Add-on zum Entfernen, beim Neustart verschwindet es. Ihre Einstellungen (auch die in Programm-Profilen) und Ihre Dateien übernimmt NVZoom beim ersten Start selbst: Der Abschnitt `freieLupe` in der NVDA-Konfiguration wird zu `nvZoom`, der Ordner `%LOCALAPPDATA%\FreieLupe` zu `%LOCALAPPDATA%\NVZoom`, und die Dateien `freieLupe-zonen.json` und `freieLupe-einfrieren.json` heißen danach `nvZoom-zonen.json` und `nvZoom-einfrieren.json`. Sie müssen nichts neu einstellen. Lässt sich ein Ordner nicht verschieben, liest NVZoom den alten weiter.

### Erster Start: der Startassistent

Beim ersten Start öffnet sich der **Startassistent "NVZoom: Einrichten"**. Er erscheint erst, wenn kein anderer Dialog offen ist, zum Beispiel NVDAs Willkommensdialog. Er erscheint nicht auf sicheren Bildschirmen wie der Windows-Anmeldung.

Der Assistent hat wenige Seiten. Jede Seite hat eine Überschrift, einen Erklärtext und eine Auswahl. Unten stehen die Knöpfe **Zurück**, **Weiter** (auf der letzten Seite **Fertig**) und **Abbrechen**. Escape bricht ab.

| Seite | Was Sie wählen |
|---|---|
| Willkommen | nur Text |
| Vergrößerung | 2-, 3-, 4-, 6- oder 8-fach |
| Farben | normal, invertiert, smart invertiert, Helligkeit invertiert, Gelb auf Schwarz, dazu sechs weitere Farbpaare und fünf Farben zum Einfärben |
| Mauszeiger | Größe, und die Farbe |
| Schreibmarke | Hervorhebung (aus, Balken, Keile, Rahmen, ein Keil, Kreis) und Farbe |
| Start | Soll die Lupe mit NVDA starten: aus, an oder wie beim Beenden |
| Ansicht | Vollbild oder Teilung |
| Fertig | Zusammenfassung |

Die Auswahl zeigt zuerst Ihren aktuellen Wert. Mit **Fertig** werden die Werte gespeichert und sofort angewendet. Mit **Abbrechen** ändert sich nichts. In beiden Fällen kommt der Assistent nicht von selbst wieder.

Sie können ihn jederzeit neu öffnen: **NVDA-Menü > Einstellungen > Einstellungen … > NVZoom > Startassistent …**.

### Alles später ändern

Alle Einstellungen finden Sie in NVDAs Einstellungen: **NVDA-Menü > Einstellungen > Einstellungen…**. NVZoom hat dort drei Kategorien: **NVZoom** (das Wichtige), **NVZoom: Lesen** und **NVZoom: Erweitert** (Kapitel 13).

### Lupe auf dem Anmeldebildschirm

NVZoom kann auch auf dem Windows-Anmeldebildschirm und auf sicheren Bildschirmen (zum Beispiel Rückfragen der Benutzerkontensteuerung, UAC) vergrößern. Dafür müssen Sie NVZoom einmal in NVDAs Systemkonfiguration kopieren:

1. Stellen Sie NVZoom so ein, wie Sie es auf dem Anmeldebildschirm haben möchten (Vergrößerung, Farben, "Lupe beim Start von NVDA").
2. Öffnen Sie **NVDA-Menü > Einstellungen > Einstellungen… > Allgemein**.
3. Wählen Sie die Taste **Aktuell gespeicherte Einstellungen bei der Anmeldung und auf sicheren Bildschirmen verwenden…**. Es öffnet sich ein Dialog, in dem Sie die Add-ons ankreuzen, die dorthin kopiert werden. Kreuzen Sie **NVZoom** an. Windows fragt nach Administratorrechten (UAC).
4. Wiederholen Sie das nach jeder neuen Fassung von NVZoom und nach jeder Änderung der Einstellungen, die dort gelten soll.

Auf dem Anmeldebildschirm startet die Lupe nach Ihrer Einstellung "Lupe beim Start von NVDA". Steht sie auf "wie beim Beenden", startet sie dort immer. Das Bedienfenster und alle Lupen-Tasten gehen, dazu das Lesen mit Textansicht und Mitlesen.

**Was dort bewusst nicht geht:** NVZoom schreibt auf sicheren Bildschirmen nichts auf die Platte und öffnet nichts. Es gibt deshalb dort keinen Startassistenten und keine Einstellungen pro Programm (Umschalt+U), kein Lupenbild speichern, keinen Export und Import, kein Speichern von Zonen und Einfrieransichten (vorhandene werden gelesen), keine Audiodateien und kein Handbuch. Der Dialog **Verwalten** zeigt dort nur die Reiter Zonen und Einfrieransichten. Änderungen an den Einstellungen gelten nur, bis der sichere Bildschirm schließt. Das schnelle erste Bild kommt aus Shadern, die im Paket schon fertig übersetzt liegen.

## 3. Das Wichtigste in 5 Minuten

### Lupe an und aus

- **NVDA+Umschalt+W** schaltet die Lupe an oder aus (wie die eingebaute NVDA-Lupe; NVDA+Strg+Umschalt+Z geht weiter).
- Oder: Drücken Sie **NVDA+Z**, lassen Sie los, und drücken Sie dann **Strg+Eingabe**.

Ist die Lupe aus, sehen Sie den Bildschirm ganz normal.

### Zoomen

Drücken Sie **NVDA+Z**, dann **Pfeil hoch** zum Vergrößern oder **Pfeil runter** zum Verkleinern. Die Schicht bleibt 2 Sekunden offen. So können Sie mehrmals hintereinander drücken.

Ohne Schicht geht es mit **NVDA+Umschalt+Plus** (größer) und **NVDA+Umschalt+Minus** (kleiner) - gemeint sind die Plus- und Minus-Taste im Hauptfeld. Auch **NVDA+Strg+Umschalt+U** und **J** sowie **NVDA+Strg+Umschalt+Ziffernblock Plus** und **Minus** gehen.

Mit **NVDA+Z, dann Eingabe** wechseln Sie zwischen Ihrer Vergrößerung und 1-fach. Die Lupe merkt sich die Vergrößerung und springt wieder dorthin.

### Die Lupen-Schicht NVDA+Z

Die meisten Tasten von NVZoom liegen in der **Lupen-Schicht**. Das Wort "Schicht" heißt: Sie drücken zuerst **NVDA+Z** und lassen los. Sie hören einen kurzen Ton und "Lupe". Dann drücken Sie **eine einzelne Taste**. Der Befehl wird ausgeführt, und die Schicht schließt sich.

Wenn Sie die Taste nicht wissen: Drücken Sie in der Schicht **H**. NVDA sagt Ihnen die wichtigsten Tasten an. Drücken Sie gleich danach **noch einmal H**, sagt NVDA alle Tasten an. Mit **Escape** verlassen Sie die Schicht.

Solange die Schicht offen ist, sehen Sie oben in der Mitte des Bildes eine Plakette: "NVZoom-Befehle: Buchstabe drücken, H = Hilfe, Esc = zurück". Sie verschwindet, sobald die Schicht endet (Taste, Escape oder Zeitablauf). Ist die Lupe aus, erscheint die Plakette in einem kleinen eigenen Fenster. Abschalten: Einstellungen, Seite "NVZoom: Erweitert", Gruppe "Lupen-Schicht".

Wenn Sie die Feststelltaste als NVDA-Taste benutzen, ist das Feststelltaste+Z.

### Das Bedienfenster

Das Bedienfenster ist eine Leiste mit großen Kacheln. Sie ist wie die Werkzeugleiste von ZoomText. Öffnen: **NVDA+Strg+Umschalt+O**, oder in der Schicht **U**. Verkleinern: dieselbe Taste noch einmal oder **Escape**. Mehr in Kapitel 11.

### Tipp zum Anfang

Probieren Sie diese drei Dinge:

1. **NVDA+Umschalt+W**: Lupe an.
2. **NVDA+Z, dann C**: nächster Farbfilter. Wiederholen, bis Ihnen ein Bild gefällt.
3. **NVDA+Z, dann S**: NVDA sagt den Status an.

## 4. Die Lupen-Schicht: alle Tasten

So geht es: **NVDA+Z** drücken und loslassen, dann **eine** Taste aus den Tabellen unten.

**Besonderheiten der Schicht:**

- Die Tasten, die etwas schrittweise ändern (Zoom, Verschieben, Trennlinie der Teilung), lassen die Schicht **2 Sekunden** offen. Dann können Sie mehrmals hintereinander drücken. Nach 2 Sekunden ohne Taste endet die Schicht mit einem tiefen Ton.
- **Escape** oder noch einmal **NVDA+Z** verlässt die Schicht sofort. Ohne jede Taste endet sie nach 10 Sekunden von selbst. Ist die Schicht nach der Hilfe (H) oder den Zoom-Pfeilen noch offen, beginnt **NVDA+Z** einen neuen Befehl.
- Eine **unbekannte Taste** gibt einen kurzen Hinweis und verlässt die Schicht. Die Taste wird nicht an das Programm weitergegeben.
- Drücken Sie in der Schicht einen anderen NVDA-Befehl mit der NVDA-Taste, wird die Schicht verlassen. Der Befehl wird ganz normal ausgeführt.
- Die Buchstaben **innerhalb** der Schicht sind fest. Die Einstiegstaste und die direkten Tasten können Sie ändern (siehe "Tasten selbst ändern" weiter unten).

**Warum eine Schicht?** Bei den meisten ist die Feststelltaste auch die NVDA-Taste. Viele Tastenkombinationen mit NVDA-Taste sind schon für NVDA selbst belegt. Die Schicht kommt NVDA nicht in die Quere, weil sie nur kurz offen ist.

Eine Taste mit "Pfeiltasten" gilt für alle vier Pfeile: hoch, runter, links, rechts.

### Alle Tasten und Ausstieg

| Taste in der Schicht | Was passiert |
|---|---|
| H oder F1 | "Alle Tasten": H einmal = die wichtigsten Tasten (kurz); H gleich noch einmal = alle Tasten der Schicht. |
| Escape | Die Schicht wird verlassen. |

### Ein, aus und Zoom

| Taste in der Schicht | Was passiert |
|---|---|
| Pfeil hoch oder Ziffernblock Plus | Vergrößerung erhöhen. Die Schicht bleibt 2 Sekunden offen. |
| Pfeil runter oder Ziffernblock Minus | Vergrößerung verringern. Die Schicht bleibt 2 Sekunden offen. |
| Eingabe oder Ziffernblock Eingabe | Zwischen Vergrößerung und 1-fach umschalten. Die Lupe merkt sich die Vergrößerung. |
| Strg+Eingabe oder Strg+Ziffernblock Eingabe | Lupe an oder aus. |

### Ansichten und Bildschirm

| Taste in der Schicht | Was passiert |
|---|---|
| Z oder V | Nächste Ansicht: Vollbild, Lupenfenster, Zeilenlupe, angedockt links, rechts, oben, unten, dann wieder Vollbild. |
| T | Bildschirm teilen an oder aus: Programme aus dem Reiter "Bildschirm teilen" unvergrößert auf einer Seite (Standard rechts), Windows vergrößert auf der anderen. |
| Alt+Pfeiltasten | Trennlinie der Teilung um 5 Prozent schieben. Die Schicht bleibt offen. |
| Alt+Umschalt+Pfeiltasten | Trennlinie der Teilung um 1 Prozent schieben. Die Schicht bleibt offen. |
| O | Übersicht an oder aus: der ganze Bildschirm mit einem Rahmen um den vergrößerten Ausschnitt. |
| Umschalt+O | Lokator weiterschalten: aus, Rahmen, Block, Kreuz. Sichtbar bei angedockter Ansicht oder Teilung. |
| Strg+N | Ansicht einfrieren oder wieder freigeben. |
| Strg+F | Neue Einfrieransicht: einen Bereich aufziehen, er erscheint als eigener Kasten in der Lupe (siehe Kapitel 10). |
| Umschalt+F | Alle Einfrieransichten aus; ein zweites Mal innerhalb von 8 Sekunden löscht die Liste. |
| Umschalt+K | Kontextansicht an oder aus: zeigt Zusatzinformation (Excel-Bearbeitungsleiste, Suchfeld, Meldungstext eines Dialogs, Kommentarbereich in Word) in einem Kasten (siehe Kapitel 10). |
| Umschalt+B | Fette Schrift an oder aus |
| N | Nur den Bildschirm vergrößern, auf dem die Maus steht; noch einmal: wieder alle Bildschirme (siehe Kapitel 5, Mehrere Bildschirme). |
| Umschalt+N | Das Programm im Vordergrund groß auf den anderen Bildschirm legen, dort unvergrößert; noch einmal: zurückholen (siehe Kapitel 5, Mehrere Bildschirme). |
| E | Lesezeile an oder aus. |
| Umschalt+E | Lesezeile oben oder unten am Bildschirmrand (echte Leiste, die den Inhalt zur Seite schiebt). |
| A | Programm im Vordergrund vergrößern: weiterschalten zwischen ja, jetzt nicht (bis NVDA neu startet) und nie. |

### Farben und Schrift

| Taste in der Schicht | Was passiert |
|---|---|
| C | Nächster Farbfilter: normal, invertiert, grau, smart invertiert, Helligkeit invertiert, Gelb auf Schwarz, zwei Farben, eingefärbt. Bei den letzten zwei gilt die Farbe, die Sie zuletzt in der Liste gewählt haben. |
| I | Smarte Invertierung an oder aus. Noch einmal I stellt den vorherigen Farbfilter wieder her. |

### Zeiger, Schreibmarke und Fokus

| Taste in der Schicht | Was passiert |
|---|---|
| P | Größe des Mauszeigers wechseln. |
| Umschalt+P | Nächste Farbe des Mauszeigers. |
| L | Zeiger finden: Ringe zeigen 2,5 Sekunden, wo der Mauszeiger ist. |
| Umschalt+L | Dauerhaften Zeiger-Lokator weiterschalten: aus, Kreis, Kreuz, Fadenkreuz. |
| R | Schreibmarke hervorheben: aus, Balken, Keile, Rahmen, ein Keil, Kreis. Jedes Mal die nächste Art. |
| F | Fokus-Rahmen an oder aus. |

### Bewegen und Merken

| Taste in der Schicht | Was passiert |
|---|---|
| Umschalt+Pfeiltasten | Ansicht um ein Viertel in diese Richtung schieben. Die Schicht bleibt offen. Am Rand: tiefer Ton. |
| Strg+Pfeiltasten | Ansicht an diesen Bildschirmrand setzen. |
| Strg+Umschalt+Pfeiltasten | Stetiges Scrollen: Die Ansicht gleitet in diese Richtung, bis etwas sie anhält. |
| Pos1 | Ansicht in die Bildschirmmitte. |
| G | Ansicht merken (Mitte und Vergrößerung). |
| Umschalt+G | Gemerkte Ansicht wiederherstellen. |
| M | Maus in die Ansicht holen. |
| K | Maus beim Fokus mitführen, an oder aus. |

### Lesen

| Taste in der Schicht | Was passiert |
|---|---|
| D | Mitlesen ab der Schreibmarke, mit Hervorhebung des gesprochenen Wortes. Noch einmal D beendet es. |
| Umschalt+D | Mitlesen ab dem Mauszeiger. |
| Q | Sprich-Werkzeug: einen Bereich des Bildschirms aufziehen und vorlesen lassen. |
| Strg+T | Textansicht öffnen oder schließen (große Schrift, Prompter oder Ticker). |
| Y | Zone vorlesen (die zuletzt gewählte). |
| Umschalt+Y | Nächste Zone wählen und vorlesen. |
| J | Zwischenablage vorlesen. |
| Umschalt+J | Text als Tondatei (MP3) speichern: der markierte Text, sonst die ganze Seite. |
| X | Fenster im Vordergrund von einer KI beschreiben lassen (ab Werk aus, siehe Kapitel 9, KI-Hilfe). |
| Umschalt+X | Rückfrage an die KI zum letzten Bild. |
| Strg+K | Kamera groß zeigen oder schließen (siehe Kapitel 5, Kamera). |

### Bedienen, Status und Fehlersuche

| Taste in der Schicht | Was passiert |
|---|---|
| U | Bedienfenster zeigen oder verbergen. |
| Umschalt+U | Eigene Einstellungen für das Programm im Vordergrund an oder aus. |
| S | Status ansagen: Vergrößerung, Farbfilter, Glättung, Ansicht, Lesezeile. |
| Umschalt+S | Messwerte ansagen: Bilder je Sekunde und Zeichenzeit. |
| B oder Druck | Lupenbild speichern: als PNG-Datei im Ordner Bilder\NVZoom und in der Zwischenablage. |
| Umschalt+I | Systeminfo in die Zwischenablage kopieren (für Fehlermeldungen). |
| W | Einen Sprachbefehl sagen, zum Beispiel „größer“ (muss erlaubt sein, siehe Kapitel 11, Sprachbefehle). |

### Direkte Tasten ohne Schicht

Das Wichtigste geht ohne Schicht, mit **denselben Tasten wie die eingebaute NVDA-Lupe** (NVDA 2026.3): Wer NVDA kennt, kennt sie schon. NVZoom schaltet die eingebaute Lupe aus, solange es läuft (zwei Lupen zugleich gehen nicht); ihre Tasten steuern dann NVZoom. Dazu kommt **NVDA+Umschalt+T** für "Bildschirm teilen". Alles andere erreichen Sie in der Schicht (**erst NVDA+Z, loslassen, dann ein Buchstabe**) oder im NVZoom-Fenster. Die alten Tasten mit NVDA+Strg+Umschalt gehen weiter.

| Direkte Taste | Was passiert |
|---|---|
| NVDA+Umschalt+W oder NVDA+Strg+Umschalt+Z | Lupe an oder aus. |
| NVDA+Umschalt+Plus oder NVDA+Strg+Umschalt+U oder NVDA+Strg+Umschalt+Ziffernblock Plus | Vergrößerung erhöhen. |
| NVDA+Umschalt+Minus oder NVDA+Strg+Umschalt+J oder NVDA+Strg+Umschalt+Ziffernblock Minus | Vergrößerung verringern. |
| NVDA+Umschalt+I | Farben invertieren an oder aus (smart: Fotos bleiben). |
| NVDA+Umschalt+T | Bildschirm teilen an oder aus. |
| NVDA+Umschalt+L | Übersicht an oder aus. |
| NVDA+Alt+Pfeiltasten | Ansicht verschieben. |
| NVDA+Umschalt+Alt+Pfeiltasten | Ansicht an den Bildschirmrand. |
| NVDA+Strg+W oder NVDA+Strg+Umschalt+O | NVZoom-Fenster zeigen oder verbergen. |
| NVDA+Z | Lupen-Schicht öffnen (danach eine einzelne Taste, H = Hilfe). |

### Tasten selbst ändern

Jeder Befehl steht in NVDAs Dialog **Eingaben zuweisen** (NVDA-Menü > Einstellungen > Eingaben zuweisen…), Kategorie **NVZoom**. Dort ändern Sie Tasten oder vergeben neue. Das gilt auch für die Einstiegstaste NVDA+Z. Alle Befehle, die nur in der Schicht eine Taste haben (zum Beispiel Farbfilter, Glättung, Fokus-Rahmen), stehen dort **ohne Standardtaste**. Sie können jeden mit einer direkten Taste belegen. Die Buchstaben innerhalb der Schicht sind fest.

Die Tasten von NVZoom überschreiben keine Standardtaste von NVDA. Die eingebaute Lupe von NVDA nutzt andere Tasten (NVDA+Umschalt+W, NVDA+Umschalt+Plus und Minus). NVZoom schaltet die eingebaute Lupe beim Start aus. Zwei Lupen gleichzeitig sind nicht sinnvoll.

## 5. Ansichten

Eine **Ansicht** sagt, wie die Lupe auf dem Bildschirm liegt. Mit **NVDA+Z, dann Z** schalten Sie weiter. Die Reihenfolge ist immer:

1. Vollbild
2. Lupenfenster
3. Zeilenlupe
4. angedockt links
5. angedockt rechts
6. angedockt oben
7. angedockt unten
8. dann wieder Vollbild

Auch die Einstellungsseite NVZoom (Gruppe Ansicht und Teilung) und das Bedienfenster (Kachel Ansicht) bieten diese Liste an.

### Vollbild

Die Lupe füllt den ganzen Bildschirm.

### Lupenfenster

Ein Rechteck mit dem Seitenverhältnis des Bildschirms wandert mit der Maus. Es zeigt vergrößert, was unter ihm liegt, und zwar an Ort und Stelle: Der Punkt unter der Maus liegt im Fenster an derselben Stelle wie auf dem Bildschirm. Der Rest des Bildschirms bleibt unvergrößert sichtbar und bedienbar. Klicks gehen auch durch das Lupenfenster. Ein Rahmen zeigt den Rand.

Die Größe stellen Sie in Prozent des Bildschirms ein (10 bis 80, Einstellungsseite NVZoom, Gruppe Ansicht und Teilung).

### Zeilenlupe

Ein Streifen in voller Bildschirmbreite liegt mit der Maus senkrecht und zeigt die Zeile um die Maus vergrößert. Der Rest bleibt frei. Die Höhe stellen Sie in Prozent ein (5 bis 80).

Bei Lupenfenster und Zeilenlupe folgt die Lupe der Maus. Bei Fokus-Verfolgung folgt sie dem NVDA-Fokus. Das Lupenfenster springt mit, es gleitet nicht.

### Angedockt (links, rechts, oben, unten)

Die Lupe belegt einen Streifen am Bildschirmrand (20 bis 80 Prozent). Maximierte Fenster rücken in den Rest. So sehen Sie links das Normale und rechts die Vergrößerung.

### Teilung

Der Bildschirm wird in zwei Hälften geteilt. Das Fenster mit dem Fokus füllt die eine Hälfte, **nicht vergrößert**. Die Lupe liegt auf der anderen Hälfte und zeigt, was dem Fokus, der Maus und der Schreibmarke folgt.

**Bildschirm teilen (Apps-Seite):** **NVDA+Umschalt+T**, Taste T in der Schicht oder die Kachel "Bildschirm teilen" schaltet die Teilung an und aus. Welche Programme links stehen, wählen Sie im NVZoom-Fenster, Reiter **Bildschirm teilen**. Ist dort noch kein Programm gewählt, nimmt NVZoom das Programm, das gerade vorn ist (zum Beispiel die Kamera), und merkt es dauerhaft als "links, immer"; ist keines vorn, das dafür taugt, sagt NVZoom das und öffnet den Reiter. Der Knopf **Programm: rechts/links** im Reiter stellt das Programm auf die andere Seite. Stellen Sie ein Programm auf "links", geht das Teilen von selbst an; ist ein Fenster des Programms offen, teilt NVZoom den Bildschirm sofort. Von Hand eingeschaltet bleibt die Teilung, auch wenn das Programm gerade nicht offen ist. Standardmäßig ist **rechts** die **Apps-Seite** (für Tafelbildkameras): Dort liegt die App unvergrößert und direkt bedienbar, **bildschirmhoch, ohne Titelleiste und über der Taskleiste**. Links liegt das ganze übrige Windows, und die Lupe zeigt es vergrößert - wie auf einem zweiten Bildschirm - samt Taskleiste mit Start und Programmen: NVZoom stellt die Symbole der Taskleiste dafür vorübergehend nach links und danach wieder zurück (auch nach einem Absturz von NVDA). Maximierte Fenster füllen nur die Seite der Lupe; ein Fenster, das in die Apps-Seite ragt, rückt zur Lupe hin. Fährt die Maus auf die Apps-Seite, bleibt die Lupe, wo sie war. **Anfasser:** An der Trennlinie sitzt ein breiter Knopf mit drei Rillen, in der Mitte der Bildschirmhöhe (auch mit dem Finger zu greifen). Ziehen Sie ihn mit der Maus, folgen beide Seiten; beim Loslassen sagt NVZoom die Breiten an. Bei 25, 33, 50, 67 und 75 Prozent rastet er ein (mit gehaltener Umschalttaste nicht). Schieben Sie ihn ganz an den Rand, ist das Programm **weggeschoben**: die Lupe füllt wieder den ganzen Bildschirm, und am Rand bleibt eine schmale **Lasche**. Das Programm läuft hinter dem vorderen Fenster weiter und verdeckt nichts. Ein Klick auf die Lasche holt das Programm mit der letzten Breite zurück. Schließen Sie das Programm, verschwindet die Lasche. Die Tasten Alt+Pfeile (Schicht) gehen weiter.

Schließen Sie die App, endet die Teilung nach einer Sekunde, und alle Fenster kommen an ihren Platz zurück.

- **Welche Apps:** im NVZoom-Fenster, Reiter **Bildschirm teilen** (siehe "Apps ausnehmen"), oder mit Taste A in der Schicht (die App im Vordergrund).
- **Breite:** Alt+Pfeiltasten in der Schicht verschieben die Linie zwischen Apps-Seite und Lupe. NVZoom merkt sich die Breite für jede App.
- Haben Sie die Teilung selbst eingeschaltet (Taste T), gilt Ihre, und die Apps-Seite endet.

- **T** in der Schicht (wie NVDA+Umschalt+T) schaltet "Bildschirm teilen" an oder aus. Die Seite einer Teilung ohne Programme (Lupe oben, rechts, unten, links) stellen Sie auf der Einstellungsseite NVZoom ein.
- **Alt+Pfeiltasten** in der Schicht schieben die Trennlinie um 5 Prozent, **Alt+Umschalt+Pfeiltasten** um 1 Prozent. NVDA sagt zum Beispiel "Lupe 55 Prozent". Ein Pfeil in Richtung der Lupe macht die Lupe kleiner.
- Die Trennlinie lässt sich auch mit der Maus ziehen. Die Fenster rücken erst beim Loslassen nach.
- Die Kachel "Bildschirm teilen" im NVZoom-Fenster schaltet ebenso; die Seite wählen Sie auf der Einstellungsseite NVZoom (Gruppe Ansicht und Teilung: "Teilung" und "Anteil der Lupe bei Teilung", 20 bis 80 Prozent). Teilung und Anteil bleiben nach einem Neustart von NVDA erhalten.

Wie es mit den Fenstern geht:

- Das Fenster mit dem Fokus füllt die freie Hälfte. Seine alte Lage merkt sich NVZoom nur im Arbeitsspeicher. Wenn Sie die Teilung ausschalten, kehrt das Fenster dorthin zurück, aber nur, wenn es noch dort liegt, wo NVZoom es hingesetzt hat.
- NVZoom fasst nicht an: NVDA- und NVZoom-Fenster, maximierte Fenster (der Explorer rückt sie selbst), Vollbild (die Teilung pausiert), Menüs, Tooltips und ausgenommene Programme.
- Dialoge behalten ihre Größe und werden nur in die freie Hälfte geschoben.
- Lässt sich ein Fenster nicht anpassen (feste Größe, Mindestgröße, Programm mit Administratorrechten), sagt NVDA einmal "Dieses Fenster lässt sich nicht anpassen".
- Manche Programme öffnen ihre Menüleiste, wenn Sie Alt loslassen. Das kann bei Alt+Pfeiltasten in der Schicht passieren.
- Die Ansicht, die Sie mit Z gewählt haben, bleibt gespeichert und gilt wieder, wenn die Teilung aus ist.

### Lokator

Bei angedockter Ansicht und bei der Teilung markiert der **Lokator** in der **nicht vergrößerten** Hälfte, welcher Bereich gerade vergrößert ist. Er bewegt sich mit der Lupe.

- **Umschalt+O** in der Schicht schaltet weiter: aus, Rahmen, Block (halbdurchsichtig gefüllt), Kreuz. Ist die Ansicht nicht angedockt, schaltet die Taste trotzdem um und sagt dazu, dass er nur bei angedockter Ansicht oder Teilung sichtbar ist.
- Einstellungsseite NVZoom, Gruppe Ansicht und Teilung: "Lokator" (Standard Rahmen). Das Feld ist nur bedienbar, wenn eine angedockte Ansicht oder die Teilung gewählt ist. Die Farbe ist die **Markierungsfarbe** (siehe Kapitel 7); der Lokator blinkt nicht.
- Im Bedienfenster gibt es die Kachel "Lokator" im Reiter Lupe.

### Übersicht

**O** in der Schicht schaltet die Übersicht an oder aus. Sie sehen den ganzen Bildschirm 1-fach mit einem Rahmen um den Ausschnitt, den die Lupe zeigen würde. Der Rahmen folgt der Maus. Beim Ausschalten springt die Lupe an den Ort des Rahmens mit gleicher Vergrößerung.

### Einfrieren

**Strg+N** in der Schicht friert die Ansicht ein. Der Ausschnitt bleibt stehen. Maus und Fokus werden nicht mehr verfolgt. Das Bild darin bleibt aber live. Noch einmal Strg+N gibt die Ansicht wieder frei. Die Kachel "Einfrieren" liegt im Reiter Werkzeuge.

(Etwas anderes sind die Einfrieransichten, siehe Kapitel 10.)

### Apps ausnehmen

Ein Programm, das nicht vergrößert wird, bleibt unvergrößert und direkt bedienbar. Das hilft zum Beispiel bei der Anzeige einer Dokumentenkamera. Jedes Programm hat einen von drei Zuständen:

- **vergrößert**: wird vergrößert (so ist es am Anfang).
- **links, nur jetzt**: wird nicht vergrößert und steht beim Teilen links, bis NVDA neu startet. Nichts davon wird gespeichert.
- **links, immer**: wird dauerhaft nicht vergrößert und steht beim Teilen links.

Am einfachsten geht es im NVZoom-Fenster, Reiter **Bildschirm teilen**. Ein Satz oben erklärt die Liste. Dort stehen alle offenen Programme, darunter Programme, die "links, immer" haben oder eigene Einstellungen, auch wenn sie gerade nicht offen sind. Wählen Sie ein Programm mit den Pfeiltasten. **Leertaste** oder **Eingabe** schaltet weiter: vergrößert, links nur jetzt, links immer, vergrößert. Mit der Maus klicken Sie auf das Feld rechts in der Zeile oder auf den Knopf **Platz** darunter. Der Knopf **Bildschirm teilen** schaltet die Teilung an und aus. Ein Stern ★ in der Zeile zeigt, dass das Programm eigene Einstellungen hat; sie schalten Sie mit der Kachel **Eigene Einstellungen** im Reiter Werkzeuge (siehe Kapitel 12).

Mit **A** in der Schicht schalten Sie das Programm im Vordergrund genauso eine Stufe weiter. NVDA sagt zum Beispiel "winword: links, nur jetzt". Änderungen gelten sofort. Es können höchstens 16 Programme zugleich nicht vergrößert werden.

### Mehrere Bildschirme

Bei zwei oder mehr Bildschirmen vergrößert NVZoom **standardmäßig alle**: Die Lupe liegt auf dem Bildschirm, auf dem die Maus oder der Fokus gerade ist, und wechselt mit ihnen auf den anderen. Soll ein Bildschirm **nie** vergrößert werden (zum Beispiel ein Bildschirm für die Klasse oder eine Kamera), wählen Sie den Bildschirm, auf dem die Lupe arbeitet:

- **Einstellungsseite NVZoom**, ganz am Ende, Gruppe **Mehrere Bildschirme**, Feld **Vergrößern auf**: "allen Bildschirmen (wie bisher)" oder "nur Bildschirm 1 (links, 1920 x 1080)" und so weiter, je angeschlossenem Bildschirm. Die Nummer ist die aus den Windows-Anzeigeeinstellungen. Mit nur einem Bildschirm steht dort nur "allen Bildschirmen".
- **Schnell: NVDA+Z, dann N.** Die Lupe wird auf den Bildschirm beschränkt, auf dem gerade die Maus steht; NVDA sagt zum Beispiel "Nur Bildschirm 1 wird vergrößert". Noch einmal N, während die Maus auf diesem Bildschirm steht: "Alle Bildschirme werden vergrößert". Steht die Maus auf dem anderen Bildschirm, wechselt N die Wahl auf diesen. Mit nur einem Bildschirm sagt NVDA "Nur ein Bildschirm angeschlossen".
- **Kamera oder Unterrichtsbild auf den anderen Bildschirm: NVDA+Z, dann Umschalt+N.** Holen Sie zuerst das Programm nach vorn, zum Beispiel das Bild der Dokumentenkamera. Umschalt+N legt es groß auf den anderen Bildschirm. Dort bleibt es unvergrößert, die Lupe arbeitet nur noch auf dem bisherigen Bildschirm. Noch einmal Umschalt+N im selben Programm holt es zurück, und die alte Wahl gilt wieder. Haben Sie das Programm inzwischen geschlossen, vergrößern Sie mit N wieder alle Bildschirme.

Ist ein Bildschirm gewählt, gilt:

- Das Lupenfenster liegt nur auf diesem Bildschirm. Der andere wird nie vergrößert und nie verdeckt.
- Geht die Maus oder der Fokus auf den anderen Bildschirm, bleibt die Lupe stehen (sie zeigt weiter die letzte Stelle des eigenen Bildschirms) und folgt nicht. Der Mauszeiger ist dort ganz normal, alles ist wie ohne Lupe bedienbar. Kommen Maus oder Fokus zurück, folgt die Lupe wieder.
- Auf dem anderen Bildschirm gibt es auch keine Teilung: Programme dort fasst NVZoom nicht an.
- Die Wahl bleibt gespeichert, mit Gerätename und Lage des Bildschirms. Ist er nicht mehr angeschlossen, vergrößert NVZoom wieder alle Bildschirme; ist er wieder da, gilt die Wahl wieder. Sie gilt für ganz NVZoom (nicht je Programm) und steht nicht in der Exportdatei.

### Kamera

**Strg+K** in der Schicht zeigt eine Dokumentenkamera oder Webcam groß in einem eigenen Fenster. Läuft die Lupe, teilt NVZoom den Bildschirm: Die Kamera steht unvergrößert auf der einen Seite, Windows vergrößert auf der anderen. Ohne Lupe füllt die Kamera den Bildschirm. Dieselbe Funktion hat die Kachel **Kamera** im Reiter Werkzeuge. Noch einmal Strg+K oder Escape schließt sie.

Im Kamerafenster gelten diese Tasten ohne NVDA+Z. NVDA sagt jede Änderung an:

- **Plus und Minus** oder das Mausrad: größer und kleiner, bis 24-fach.
- **Pfeiltasten** oder Ziehen mit der Maus: verschieben. **Pos1:** wieder das ganze Bild.
- **C:** Farben weiterschalten (wie in Wirklichkeit, umgekehrt, Schwarz auf Weiß, Weiß auf Schwarz, Gelb auf Schwarz, Graustufen). Umschalt+C schaltet zurück. Die drei Zwei-Farben-Arten gleichen Schatten auf dem Blatt aus.
- **Leertaste:** Standbild. So können Sie ein Tafelbild in Ruhe lesen. Noch einmal: Das Bild läuft weiter.
- **R:** um 90 Grad drehen. **N:** nächste Kamera.
- **B:** das sichtbare Bild speichern (Ordner Bilder, NVZoom).
- **F** oder Doppelklick: ganzer Bildschirm. **H:** alle Tasten ansagen.

Die Kamera ist nur an, solange das Fenster offen ist. Es wird nichts aufgenommen und nichts verschickt. Gespeichert wird nur, wenn Sie B drücken. Zeigt das Fenster kein Bild, benutzt oft ein anderes Programm die Kamera, oder Windows erlaubt sie nicht (Windows-Einstellungen, Datenschutz, Kamera, "Desktop-Apps").

Mit zwei Bildschirmen legt **Umschalt+N** das Kamerafenster auf den anderen Bildschirm.

## 6. Farben und Schrift

### Farbfilter

Taste **C** in der Schicht wechselt den Farbfilter. Es gibt fünf:

| Filter | Wirkung |
|---|---|
| normal | Die Farben bleiben, wie sie sind. |
| invertiert | Alle Farben werden umgekehrt. Weiß wird Schwarz. |
| grau | Alles wird in Graustufen gezeigt. |
| smart invertiert | Text und Oberflächen werden invertiert. Fotos und Bilder bleiben, wie sie sind. |
| Helligkeit invertiert | Nur die Helligkeit wird gespiegelt, der Farbton bleibt. Weiß wird Schwarz, aber Rot bleibt rötlich und Blau bläulich. |
| Gelb auf Schwarz | Alles wird gelb auf schwarzem Grund: Schwarze Schrift wird gelb, weißes Papier schwarz. Das gilt auch für Bilder. Die Tönung ruht dabei. |
| zwei Farben | Das ganze Bild besteht nur noch aus zwei Farben und den Stufen dazwischen: Dunkles bekommt die erste Farbe, Helles die zweite. Zur Wahl stehen Gelb auf Dunkelblau, Weiß auf Schwarz, Schwarz auf Gelb, Grün auf Schwarz, Blau auf Gelb und Weiß auf Dunkelblau. Ist ein Fenster oder eine Seite schon dunkel, tauscht NVZoom die Farben: Der Grund bleibt in der zweiten Farbe und blendet nicht. Das geschieht kurz nach dem Wechsel zu diesem Fenster. |
| eingefärbt | Schwarz bleibt schwarz, Weiß wird gelb, orange, grün, hellblau oder rosa. Das ist wie eine farbige Folie auf dem Papier und nimmt die Blendung. |

**Smart invertiert.** Die Lupe schaut sich die Umgebung jeder Stelle an. Besteht sie fast nur aus zwei Farben (Schrift und Grund) oder aus einer ruhigen Fläche, ist es Text oder Oberfläche und wird invertiert. Verteilen sich die Farben über viele Töne (Verläufe, Fotos), ist es ein Bild und bleibt unverändert. Am Rand eines Bildes gibt es einen weichen Übergang von wenigen Pixeln. Ein ganz glatter Verlauf ohne jedes Rauschen sieht für die Lupe wie ein Bild aus.

Die Taste **I** schaltet die smarte Invertierung ein. Noch einmal I stellt den Farbfilter wieder her, den Sie vorher hatten.

**Helligkeit invertiert** ist gut für Leser, die helle Seiten dunkel haben möchten, ohne dass die Farben ins Gegenteil kippen. Der Filter gilt in allen Glättungen und auch auf alter Grafikkarte.

### Helligkeit, Kontrast, Sättigung und Tönung

Diese vier Einstellungen wirken **nach** dem Farbfilter. Helligkeit und Kontrast stehen auf der Einstellungsseite NVZoom (Gruppe "Vergrößerung und Farben"). **Alle vier** stehen im Bedienfenster (Reiter Farben); Sättigung und Tönung gibt es nur dort.

| Einstellung | Auswahl |
|---|---|
| Helligkeit | -50 % bis +50 % in Schritten von 10. Null heißt unverändert. |
| Kontrast | -50 % bis +50 %. -50 % ist halb so viel Kontrast, +50 % doppelt so viel. |
| Sättigung | -50 % bis +50 %. -50 % ist ganz grau, +50 % doppelt so kräftig. |
| Tönung | aus, Sepia, Blau, Gelb, Grün, Rot. Färbt den Grund der ganzen Ansicht leicht ein. |

### Glättung

Wenn die Lupe ein Bild vergrößert, werden aus jedem Bildpunkt viele. Die Glättung bestimmt, wie die Lücken dazwischen gefüllt werden. Das ist keine Entscheidung, die Sie treffen müssen: NVZoom zeichnet immer **Scharf**, und das passt für Schrift und fast alles andere. Nur wer es genau wissen will, stellt die Glättung auf der Einstellungsseite **NVZoom: Erweitert** (Gruppe **Für Fachleute**) um:

| Glättung | Wirkung |
|---|---|
| Pixel (eckig) | Jeder Bildpunkt wird ein großes Quadrat. Treppenstufen an schrägen Kanten, aber nichts verschwimmt. |
| Weich | Sanfte Übergänge zwischen den Bildpunkten. Gut für Fotos; Schrift wirkt etwas unscharf. |
| Scharf (empfohlen) | Erkennt Kanten zwischen zwei Farben (z. B. Schrift auf Papier) und zeichnet sie glatt **und** scharf. Fotos werden weich gezeichnet. In vielen Programmen (Browser, Word, Excel, LibreOffice, Thunderbird, Editor, Windows-Terminal) zeichnet NVZoom die Buchstaben ab 2-facher Vergrößerung ganz neu, wenn das Programm seine Schrift nennt. Das ist die Standardeinstellung. |

Ist der Rechner zu langsam, regelt die Lupe die Qualität selbst und unsichtbar nach, ohne Ansage und ohne Schild. Die Lupe läuft dabei immer weiter. Die Messwerte (NVDA+Z, dann Umschalt+S) nennen nur Zahlen.

**ClearType-Farbsäume** werden immer entfernt, dafür gibt es kein Kästchen mehr. ClearType ist Windows' Verfahren, Schrift mit bunten Randpixeln glatter zu zeigen. Bei starker Vergrößerung sieht man diese bunten Ränder. NVZoom entfernt sie.

**Fette Schrift** (NVDA+Z, dann Umschalt+B, oder das Kästchen auf der Einstellungsseite NVZoom) macht alle Striche kräftiger, wenn Buchstaben zu dünn oder zu blass wirken. Abstände und Zeilenbreite bleiben gleich. Das wirkt bei „Scharf“ ab 2-fach und nur dort, wo NVZoom die Buchstaben neu zeichnet, zum Beispiel in Browsern, im Editor und in Word. In anderen Programmen ändert sich nichts.

## 7. Zeiger, Schreibmarke und Fokus

### Mauszeiger

Die Lupe zeichnet einen eigenen, großen Mauszeiger.

- **Größe:** Taste **P** in der Schicht. Die Taste springt durch fünf Größen: 1-fach, 1,5-fach, 2-fach, 3-fach und 4-fach. Danach kommt "Eigener Zeiger aus", dann zeigt die Lupe keinen eigenen Zeiger. In den Listen (NVZoom-Fenster, Einstellungsseite) stehen 15 Größen von 1-fach bis 6-fach.
- **Farbe:** **Umschalt+P**. Die Farben sind Standard (weiß mit schwarzem Rand, wie Windows), Invertiert, Gelb, Grün, Rot, Magenta und Cyan. Die Farben sind einfarbig bis zum Rand, wie bei ZoomText: ein heller Rand störte auf hellem, ein dunkler auf dunklem Grund. **Invertiert** wird je Bildpunkt weiß über dunklem und schwarz über hellem Grund - so bleibt der Zeiger überall gut zu sehen.

### Zeiger finden (kurz)

Taste **L** in der Schicht: Für 2,5 Sekunden zeigen schrumpfende Ringe, wo der Mauszeiger ist. Die Ringe haben einen dunklen Saum und sind auf hellem und dunklem Grund zu sehen.

### Zeiger-Lokator (dauerhaft)

Der Zeiger-Lokator zeichnet **dauerhaft** eine Markierung um die Spitze des Mauszeigers, damit Sie ihn nie aus den Augen verlieren. Anders als "Zeiger finden" bleibt er stehen. Die Linie hat einen dunklen und einen hellen Saum. Bei Kreuz und Fadenkreuz bleibt um die Zeigerspitze eine kleine Lücke frei.

Taste **Umschalt+L** in der Schicht schaltet weiter: aus, Kreis, Kreuz, Fadenkreuz, aus. NVDA sagt zum Beispiel "Zeiger-Lokator: Kreis, mittel, immer".

| Art | Aussehen |
|---|---|
| Kreis | Ein Ring um den Zeiger. |
| Kreuz | Eine waagrechte und eine senkrechte Linie über das ganze vergrößerte Bild. |
| Fadenkreuz | Ein kurzes Kreuz mit vier Armen. |

Auf den Einstellungsseiten (NVZoom, Gruppe "Mauszeiger und Markierungen": die Art; NVZoom: Erweitert, Gruppe "Zeiger-Lokator": die Bedingung):

- "Zeiger-Lokator": die Art. Standard aus.
- **Farbe und Größe** sind keine Felder mehr: Der Zeiger-Lokator hat die **Farbe des Mauszeigers** (Füllfarbe der Zeigerfarbe; bei "Standard Weiß/Schwarz" Gelb) und wird **mit dem Zeiger größer** (mittel bei 1-fach, groß ab 1,25-fach).
- "Zeiger-Lokator zeigen": immer, oder nur bei Mausbewegung. Bei der zweiten Wahl blendet er nach etwa anderthalb Sekunden Ruhe weich aus und kommt mit der nächsten Bewegung zurück. Das Feld ist nur bedienbar, wenn der Zeiger-Lokator an ist.

Die Farbfilter färben den Zeiger-Lokator nicht um. Er liegt unter dem eigenen Mauszeiger der Lupe und über dem Bild, der Schreibmarke und dem Fokus-Rahmen. Im Bedienfenster gibt es dafür noch keine Kachel.

### Schreibmarke

Die Schreibmarke ist der blinkende Strich im Text. Taste **R** in der Schicht schaltet die Hervorhebung weiter:

| Art | Aussehen |
|---|---|
| aus | Keine Hervorhebung. |
| Balken | Eine kräftige senkrechte Linie. |
| Keile | Dreiecke oben und unten. |
| Rahmen | Ein Rahmen um die Stelle. |
| ein Keil | Nur das Dreieck unten. Die Zeile darüber bleibt frei. |
| Kreis | Ein Kreis um die Stelle. |

Auf der Einstellungsseite NVZoom (Gruppe "Mauszeiger und Markierungen") wählen Sie die Art. **Farbe und Stärke** sind die gemeinsame Markierungsfarbe und Markierungsstärke (siehe unten). Die Schreibmarke gibt es nur in Textfeldern (Dokument, Eingabefeld), nicht bei Schaltern und Listen.

Die Farbfilter färben die Hervorhebung nicht um.

### Fokus-Rahmen

Der Fokus-Rahmen liegt um das Element, das gerade den Fokus hat. Taste **F** in der Schicht schaltet ihn an oder aus. Standard: an.

Auf der Einstellungsseite NVZoom (Gruppe "Mauszeiger und Markierungen") wählen Sie im Feld **Fokus-Rahmen** zwischen **aus** und den drei Arten (wie bei ZoomText "Fokus-Verbesserung"): **Rahmen** (Standard, farbiger Rahmen außen um das Objekt), **Block** (halbdurchsichtige Fläche in der Markierungsfarbe über dem Objekt, die Schrift bleibt lesbar) oder **Unterstrich** (Balken in Markierungsfarbe und -stärke direkt unter dem Objekt). Elemente, die mehr als 70 Prozent des Bildschirms füllen (ein ganzes Dokument oder Fenster), bekommen keinen Rahmen.

### Markierungsfarbe und Markierungsstärke

Schreibmarke, Fokus-Rahmen, Lokator und Mitlesen haben **eine gemeinsame Farbe**, damit Sie nur einmal eine gut sichtbare Farbe wählen. Auf der Einstellungsseite NVZoom (Gruppe "Mauszeiger und Markierungen"):

- **Markierungsfarbe:** Magenta (Standard), Orange, Rot, Grün, Gelb oder Cyan.
- **Markierungsstärke:** dünn, mittel (Standard), dick oder sehr dick. Sie gilt für die Schreibmarke und für die Linie von Fokus-Rahmen und Unterstrich (und für die Linie der Mitlesen-Marke, wenn sie ein Rahmen ist).
- **Rahmendicke:** auf der Einstellungsseite NVZoom in der Gruppe "Rahmen" (am Ende der Seite) und als Kachel **Rahmendicke** im Reiter Farben des NVZoom-Fensters. "automatisch" (Standard) nimmt die Dicke aus der Markierungsstärke (2, 4, 8 oder 12 Pixel); sonst stellen Sie 1 bis 16 Pixel in feinen Schritten ein (ein Klick auf die Kachel macht den Rahmen eine Stufe dicker, die Liste wählt direkt). Die Dicke gilt für Fokus-Rahmen, Unterstrich, die Mitlesen-Marke als Rahmen und den Rahmen der Einfrieransicht - und, wenn Sie in NVDA unter Einstellungen > Sehhilfen die **Visuelle Hervorhebung** eingeschaltet haben, auch für deren Rahmen (Fokus, Navigator, Lesemodus). Bei "automatisch" bleibt NVDAs eigene Dicke unverändert.

Der Zeiger-Lokator folgt dagegen der **Zeigerfarbe**. Die Markierungen sind immer zu sehen (die frühere Wahl "nur bei Bewegung" und "nur in Ruhe" gibt es nicht mehr). **Wer die Einstellungen vom alten Stand hat:** Beim ersten Start nach dem Update übernimmt NVZoom Farbe und Stärke des alten Fokus-Rahmens als Markierungsfarbe und -stärke.

### Lesezeile

Die Lesezeile ist ein Streifen mit einer klaren, großen Zeile: der Text an der Schreibmarke, sonst Name und Art des Elements mit dem Fokus. Sie hilft besonders im Browser, wo der Pixeltext schlecht ist. In ZoomText heißt das Live-Textansicht.

Taste **E** in der Schicht schaltet sie an oder aus. Auf der Einstellungsseite NVZoom: Lesen (Gruppe "Lesezeile") stellen Sie ein: Höhe in Prozent des Bildschirms (5 bis 50), Farbpaar und Schriftart (Segoe UI, Verdana, Arial, Tahoma, Atkinson Hyperlegible) und die Kante: unten oder oben.

**Die Lesezeile ist eine echte Leiste am Bildschirmrand.** Im **Vollbild** liegt sie ganz am Rand, auch unter der Taskleiste: Das ganze Windows-Bild samt Taskleiste steht im Lupenbild oberhalb der Leiste. Fahren Sie mit der Maus nach unten, erscheint die Taskleiste direkt über der Leiste, und Klicks darauf funktionieren wie immer. Bei 1-facher Vergrößerung passt das Bild nicht ganz über die Leiste und läuft mit der Maus mit. Bei **angedockter Ansicht und Teilung** sehen Sie daneben den echten Bildschirm; darum bleibt die Taskleiste dort sichtbar an ihrem Rand, und die Leiste sitzt darüber, Windows hält ihr den Platz frei. **Umschalt+E** in der Schicht wechselt zwischen unten und oben. Steht die Teilung oben, sitzt die Leiste unten, und umgekehrt (zwei Leisten an derselben Kante würden sich um den Platz streiten); die Ansage sagt es. Bei Lupenfenster und Zeilenlupe gibt es keine Leiste: dort liegt die Zeile wie früher unten über dem Bild.

## 8. Verfolgung und Bewegen

### Wem die Lupe folgt

Die Lupe folgt dem NVDA-Fokus, der Schreibmarke und der Maus. In der Ansicht Lupenfenster und Zeilenlupe folgt sie der Maus.

**Lupe folgt.** Auf der Einstellungsseite NVZoom: Erweitert (Gruppe "Verfolgung und Maus") wählen Sie, wem die Lupe beim Fokus folgt:

- **allem** (Standard): Menüs, Steuerelemente (zum Beispiel Schaltflächen) und Text (editierbare Felder und Dokumente).
- **Text und Maus:** Die Ansicht folgt nur dem Text und der Maus; bei Menüs und Schaltflächen bleibt sie stehen.
- **nur der Maus:** Fokus und Schreibmarke bewegen die Ansicht nicht.

**Meldungen und Tooltips.** Erscheint eine Meldung (zum Beispiel eine Benachrichtigung) oder ein Tooltip (die kleine Hilfeblase) außerhalb der Ansicht, gleitet die Ansicht kurz dorthin und danach zurück. Das geschieht nur, wenn Sie inzwischen nichts bewegt haben (Maus, Fokus, Ansicht).

- "Kurz zu Meldungen und Tooltips springen": ein Kästchen für beides, Standard an.
- Die **Dauer** richtet sich nach der Länge des Meldungstextes: 2 Sekunden, bei langen Texten bis zu 6.
- Zu große Objekte (mehr als 40 Prozent des Bildschirms) gelten nicht als Meldung.

### Ausrichtung

Die Einstellung "Ausrichtung bei Maus, Fokus und Schreibmarke" bestimmt, wie die Ansicht der Maus, dem Fokus oder der Schreibmarke folgt. "Zentriert" (Standard) hält den Mauszeiger in der Mitte; den Bildschirmrand sieht man dann schon, wenn der Zeiger eine halbe Ansicht davor steht. Ein kleines Zittern der Maus (bis etwa 6 Pixel) lässt die Lupe beim Fokus.

- **zentriert** (Standard): Der Fokus wandert immer in die Mitte der Ansicht.
- **innerhalb der Kante:** Die Ansicht bleibt stehen, solange der Punkt im Ausschnitt abzüglich eines Randes liegt. Kommt er an den Rand, wandert die Ansicht gerade so weit, dass er wieder innerhalb liegt. Das ruhige Bild hilft beim Tippen und Lesen.

Der Rand ist einstellbar: 5 bis 45 Prozent der Ansicht, Standard 15. Ein Objekt, das größer ist als die Ansicht, zeigt seinen Anfang.

**Text beim Schreiben ruhig halten** (Standard an, Seite "NVZoom: Erweitert"): Für die Schreibmarke gilt ein eigener Bereich in der Mitte, halb so breit und halb so hoch wie die Ansicht. Solange sie darin ist, bleibt der Text stehen. Verlässt sie ihn, rückt die Ansicht gerade so weit nach. Ausgeschaltet richtet sich auch die Schreibmarke nach der Ausrichtung; bei "zentriert" wandert der Text dann mit jedem Buchstaben.

### Maus mitführen und Maus holen

- **K** in der Schicht: Die Maus folgt dem Fokus. Dann treffen Klicks das, was die Lupe zeigt. Ist "Maus mitführen" an und die Ausrichtung "innerhalb der Kante", folgt die Maus nur, wenn die Ansicht sich bewegt.
- **M** in der Schicht: Holt den Mauszeiger in die Ansicht.

### Sanftes Gleiten

Die Ansicht kann weich zum neuen Ort gleiten, statt zu springen. Einstellungsseite NVZoom: Erweitert, Gruppe "Zoomschritte, Ausrichtung und Scrollen", "Sanftes Gleiten": aus, schnell (100 ms), mittel (150 ms, Standard), langsam (250 ms). Ab 3-fach folgt das Bild auch einer langsamen Maus weich statt in Stufen; "aus" schaltet das mit ab.

### Verschieben und Springen

- **Umschalt+Pfeiltasten** in der Schicht: Die Ansicht rückt um ein Viertel in diese Richtung. Die Schicht bleibt 2 Sekunden offen. Am Rand ertönt ein tiefer Ton.
- **Strg+Pfeiltasten**: Die Ansicht springt an diesen Bildschirmrand.

Nach dem Verschieben holt die nächste Mausbewegung oder Fokusänderung die Verfolgung zurück.

### Stetiges Scrollen

**Strg+Umschalt+Pfeiltasten** in der Schicht: Die Ansicht gleitet in die Richtung, bis etwas sie anhält. Die Schicht schließt sich dabei.

- **Plus** und **Minus** (auch Ziffernblock) ändern das Tempo. Es gibt 5 Stufen: 150, 300, 600, 1200 und 2400 Bildschirmpixel je Sekunde. Standard ist Stufe 3. NVDA sagt zum Beispiel "Tempo 4 von 5". Das Tempo steht auch auf der Einstellungsseite NVZoom: Erweitert.
- **Strg+Umschalt+anderer Pfeil** ändert die Richtung.
- **Escape**, **jede andere Taste** (sie wirkt dann ganz normal), **Mausbewegung** oder ein **Fokuswechsel** halten an. Am Bildschirmrand ertönt ein tiefer Ton, und das Scrollen hält an.

### Mitte und Ansicht merken

- **Pos1** in der Schicht setzt die Ansicht in die Mitte des Bildschirms.
- **G** merkt Mitte und Vergrößerung. Die Merkung gilt nur, bis NVDA beendet wird.
- **Umschalt+G** stellt die gemerkte Ansicht wieder her.

### Zoomschritte

Die Einstellung "Zoomschritte der Tasten" gilt für die Schicht, die direkten Tasten und die Knöpfe Plus und Minus im Bedienfenster.

| Auswahl | Stufen |
|---|---|
| fein (Standard) | 1, 1,25, 1,5, 1,75, 2, 2,5, 3, 3,5, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 32, 40, 48, 56, 64 |
| grob | Ganze Zahlen von 1 bis 16, dann 20, 24, 32, 48, 64. |
| stufenlos | Mal oder geteilt durch 1,25. |
| meine Stufen | Nur die Stufen, die Sie in der Liste darunter ankreuzen (Leertaste). Die Liste erscheint erst bei dieser Wahl. Ist nichts angekreuzt, gelten die feinen Stufen. |

Steht der Zoom zwischen zwei Stufen, springt die Taste zur nächsten Stufe. An den Enden (1 und 64) ertönt ein tiefer Ton.

### Zoom mit dem Mausrad

Auf der Einstellungsseite NVZoom (Gruppe "Ansicht und Teilung") gibt es die Wahl "Zoom mit Mausrad":

| Auswahl | Wirkung |
|---|---|
| aus (Standard) | Das Mausrad bleibt unverändert. Sicher für alle, die Strg+Mausrad in Browsern nutzen. |
| Strg + Mausrad | Strg halten und drehen. Vom Benutzer weg heißt näher heran, zum Benutzer heißt weiter weg. |
| Strg + Alt + Mausrad | Dasselbe mit Strg und Alt. |
| Strg + Umschalt + Mausrad | Dasselbe mit Strg und Umschalt. |

Es zählen **genau** die gewählten Tasten. Bei "Strg + Mausrad" zoomt Strg+Alt+Rad nicht, sondern geht an das Programm. Der neue Zoom wird angesagt (bei schnellem Drehen nur der Endwert). Das Mausrad wirkt nur, solange die Lupe an ist.

## 9. Lesen

Dieses Kapitel hat vier Teile: Mitlesen, Sprich-Werkzeug, Textansicht (mit Zonen) und Zwischenablage. Die Lesetasten liegen in der Schicht. Im Bedienfenster liegen sie im Reiter **Lesen**.

Alle Lesewerkzeuge benutzen dieselbe Mechanik wie das Mitlesen: NVDA spricht Wort für Wort, und die Lupe hebt das gesprochene Wort hervor. Die Stimme, das Tempo und die Lautstärke bestimmt NVDA.

### Mitlesen mit Wort-Hervorhebung

NVDA liest, und die Lupe zeigt dazu **das gerade gesprochene Wort**. Die Ansicht folgt dem Wort. Das ist wie AppReader und "Sprich und hervorheben" in ZoomText.

| Taste (erst NVDA+Z) | Was passiert |
|---|---|
| D | Mitlesen ab der Schreibmarke. Im Browser ab dem Cursor im Lesemodus, sonst ab dem Fokus. |
| Umschalt+D | Mitlesen ab dem Mauszeiger. In Programmen mit Textfeldern ab dem Wort unter der Maus, im Browser ab dem Anfang des Absatzes oder Links unter der Maus. |
| D oder Umschalt+D noch einmal | Mitlesen beenden. |

**Wann es aufhört:** bei Escape, Strg oder jeder anderen Taste, bei einem Fokuswechsel (anderes Fenster, anderes Feld) oder am Ende des Textes. Umschalt hält NVDAs Sprache an wie immer. Die Marke bleibt dann stehen.

**Die Ansicht folgt dem Wort, ohne zu zittern.** Sie bewegt sich nur, wenn das Wort in die äußeren 12 Prozent der Ansicht kommt oder ganz draußen liegt.

**Einstellungen** (Einstellungsseite NVZoom: Lesen, Gruppe "Mitlesen"):

| Einstellung | Auswahl | Standard |
|---|---|---|
| Form der Hervorhebung | Block (halbdurchsichtig), Unterstrich, Rahmen | Block |
| Farbe der Hervorhebung | die Markierungsfarbe (Kapitel 7) | Magenta |
| Deckkraft | fest 40 Prozent (wirkt beim Block) | 40 |
| Einheit der Hervorhebung | Wort, Zeile, Satz | Wort |

**Grenzen:**

- Programme ohne Text-Zugriff (Bilder, manche Spiele, einfache Schaltflächen): NVZoom sagt "Hier kann NVZoom nicht mitlesen" und liest bei D mit NVDAs normalem "Alles lesen" weiter.
- Stimmen, die keine Wörter melden: NVZoom sagt es an und hebt nur Zeilen hervor.
- Liefert das Programm für ein Wort kein Rechteck (manche Browser-Seiten), zeigt NVZoom ersatzweise die Zeile oder das ganze Objekt.
- Ist die Lupe aus, liest NVZoom trotzdem mit, aber ohne Marke.

### Suchen und von dort weiterlesen

NVZoom hat kein eigenes Suchfenster, es benutzt die Suche von NVDA. Sie geht überall, wo NVDA ein Dokument im Lesemodus zeigt, zum Beispiel auf Webseiten.

1. **NVDA+Strg+F** drücken, das Wort eintippen, Eingabe drücken.
2. Die Fundstelle steht jetzt groß in der Mitte der Lupe und ist markiert wie das gelesene Wort beim Mitlesen.
3. **NVDA+F3** springt zum nächsten Treffer, **NVDA+Umschalt+F3** zum vorigen.
4. **NVDA+Z, dann D** liest von der Fundstelle weiter.

Die Markierung verschwindet, sobald Sie weitergehen oder das Fenster wechseln.

### Sprich-Werkzeug

Mit **Q** in der Schicht wählen Sie einen Bereich des Bildschirms, der vorgelesen wird.

- **Mit der Maus:** Ein durchsichtiges Fenster legt sich über den Bildschirm. Ziehen Sie einen Bereich auf. Beim Loslassen wird vorgelesen. Ein einfacher Klick liest die Zeile an dieser Stelle. Rechte Maustaste oder Escape bricht ab.
- **Ohne Maus:** Die Pfeiltasten holen einen Rahmen und verschieben ihn (20 Pixel, mit Strg 100 Pixel). Umschalt+Pfeiltasten ändern seine Größe. Eingabe liest vor.

**Wie der Text gefunden wird.** NVZoom fragt NVDA an einem Raster von Punkten im Bereich, was dort liegt. Textfelder und Dokumente liefern ihre Zeilen, Schaltflächen und Links ihren Namen. Gelesen werden die Wörter im Bereich, von oben nach unten und von links nach rechts. Findet sich so kein Text (Bilder, gezeichnete Schrift), benutzt NVZoom die **Windows-Texterkennung (OCR)**. Das dauert einen Augenblick. Sie liest in der Sprache, die NVDA für die Texterkennung eingestellt hat. Jede Taste beendet das Vorlesen.

### Textansicht: Prompter und Ticker

**Strg+T** in der Schicht öffnet die Textansicht. Noch einmal Strg+T schließt sie. Der Text des aktuellen Dokuments (im Browser: der Seite) ab der Schreibmarke bis zum Ende erscheint in einem Fenster, in großer Schrift und in einem Farbpaar nach Wahl. Das ist wie Prompter und Ticker in ZoomText. Es gibt zwei Arten:

- **Prompter:** Zeilen umgebrochen, das gesprochene Wort ist farbig unterlegt, das Fenster rollt mit.
- **Ticker:** Eine Zeile läuft von rechts nach links. Das gesprochene Wort ist unterlegt und bleibt etwa bei einem Drittel der Breite. Darunter steht der Text klein in einem normalen Textfeld, damit NVDA ihn lesen kann.

Das Fenster füllt den Bildschirm oder die untere Hälfte. Der Text steht in einem schreibgeschützten Textfeld. NVDA kann es mit seinen Lesebefehlen lesen.

| Taste im Fenster | Was passiert |
|---|---|
| Leertaste | Pause. Noch einmal: weiter ab dem Wort, an dem es stand. |
| Pfeil links oder rechts | Ein Wort zurück oder vor. In der Pause nennt NVDA das Wort. |
| Pfeil hoch oder runter | Ein Satz zurück oder vor. |
| Plus oder Minus | Schrift größer oder kleiner (Schritte von 4 Punkt, 24 bis 96). Gilt auch für das nächste Öffnen. |
| F1 | Tasten ansagen. |
| Escape | Textansicht schließen. Sie schließt sich auch, wenn Sie in ein anderes Fenster wechseln. |

Ist "Beim Öffnen vorlesen" aus, zeigt die Textansicht nur den Text. Im Ticker läuft die Zeile dann gleichmäßig, die Leertaste hält sie an. Die Textansicht zeigt nur Text, keine Formatierung (Überschriften, Fettdruck, Bilder fehlen).

### Zonen

Eine **Zone** hat einen Namen und ist ein Bereich des Bildschirms. Sie ist entweder **fest** (immer dieselbe Stelle) oder **relativ zum Fenster** eines Programms (sie wandert mit, wenn Sie das Fenster verschieben).

- **Anlegen und ändern:** NVDA-Menü > Werkzeuge > NVZoom > **Verwalten …**, Reiter **Zonen**. Dort gibt es: *Neue Zone* (den Bereich ziehen Sie auf wie beim Sprich-Werkzeug, dann geben Sie den Namen ein. Liegt der Bereich in einem Programmfenster, fragt NVZoom, ob die Zone dem Fenster folgen soll), *Umbenennen*, *Löschen*, *Vorlesen* (zum Testen) und das Kästchen **Änderungen melden**.
- **Vorlesen:** **Y** in der Schicht liest die zuletzt gewählte Zone. **Umschalt+Y** wählt die nächste Zone, sagt ihren Namen und liest sie.
- **Änderungen melden:** NVZoom prüft alle 2 Sekunden, ob sich die Zone verändert hat. Dann kommt ein kurzer Ton, und die Zone wird vorgelesen (höchstens alle 4 Sekunden je Zone). Bei Zonen mit Uhrzeit oder Animation meldet es dauernd.
- Die Zonen liegen in der Datei `%APPDATA%\nvda\nvZoom-zonen.json`. Alle NVDA-Profile teilen dieselben Zonen.

### Zwischenablage vorlesen

**J** in der Schicht liest den Text, der in der Zwischenablage liegt (Hintergrundleser). Mit der Einstellung "Text in der Textansicht zeigen" (Standard an) erscheint er dabei in der Textansicht, sonst wird nur gesprochen.

### Text als Tondatei speichern

**Umschalt+J** in der Schicht speichert Text als MP3-Datei, zum Beispiel zum Anhören am Handy. Ist Text markiert, wird nur dieser gespeichert, sonst die ganze Seite oder das ganze Dokument. Dieselbe Funktion hat die Kachel **Als Tondatei** im Reiter Lesen des Bedienfensters.

- Die Datei liegt im Ordner **Musik**, Unterordner **NVZoom**. Sie heißt wie das Fenster. NVDA sagt, wenn sie fertig ist.
- Noch einmal Umschalt+J bricht ab.
- Gesprochen wird mit den Stimmen von Windows, ohne Internet. Benutzen Sie in NVDA eine Windows-Stimme, ist es genau diese, in normalem Tempo. Sonst nimmt NVZoom eine Windows-Stimme in Ihrer Sprache.
- Sehr lange Texte (über 400 000 Zeichen) werden gekürzt; NVDA sagt das an.
- Fehlt Windows der MP3-Baustein (Windows "N"), entsteht eine größere WAV-Datei.

### KI-Hilfe

Die KI-Hilfe beschreibt Bilder, Grafiken, Diagramme und den Aufbau eines Fensters. Sie ist **ab Werk aus**. NVZoom bringt dafür nichts Eigenes mit, sondern benutzt ein weiteres kostenloses Add-on: **AI Content Describer** von Carter Temm.

**Einschalten:** NVDA-Menü, Optionen, Einstellungen, Kategorie NVZoom, ganz unten "Bilder und Fenster von einer KI beschreiben lassen". Nach OK öffnet sich ein Assistent:

1. Er erklärt, was geladen wird und was Sie brauchen.
2. Mit dem Knopf **Herunterladen** lädt er das Add-on aus dem Add-on Store von NVDA. Danach startet NVDA neu.
3. Das neue Add-on fragt auf Englisch, ob es fehlende Zusatzdateien laden darf. Antworten Sie mit Ja und bestätigen Sie die Meldung am Ende mit OK. Die Dateien brauchen rund 200 MB Platz. NVDA startet noch einmal neu.
4. Der Assistent macht von selbst weiter. Wählen Sie Ihren KI-Dienst und fügen Sie Ihren Schlüssel ein.

**Benutzen:**

- **X** in der Schicht macht ein Bild vom Fenster im Vordergrund und lässt es beschreiben. Die Antwort zeigt das Add-on in einem eigenen Fenster, NVDA liest sie vor.
- **Umschalt+X** öffnet das Fenster für Rückfragen zum letzten Bild.

**Das sollten Sie wissen:**

- Sie brauchen ein eigenes Konto und einen Schlüssel bei einem KI-Dienst. Das kann Geld kosten. Viele Dienste haben ein Mindestalter.
- Das Bild geht über das Internet zu diesem Dienst, aber nur, wenn Sie die Taste drücken. Es zeigt nur das Fenster im Vordergrund. Benutzen Sie die KI-Hilfe nicht bei vertraulichen Inhalten.
- OpenRouter benutzt zuerst kostenlose Modelle. Deren Anbieter dürfen Ihre Bilder vielleicht zum Lernen verwenden.
- Eine KI kann sich irren. Prüfen Sie Zahlen und Namen nach.
- Mit dem Häkchen "Antworten in meiner Sprache und nach den Beschreibungsregeln von NVZoom" trägt der Assistent eine fertige Anweisung ein: zuerst ein Satz, was es ist, dann das Wichtigste, bei Diagrammen Achsen und Werte, und keine Lösungen von Schulaufgaben.
- Das Add-on speichert den Schlüssel unverschlüsselt in seinen Einstellungen auf diesem Computer. Seine Meldungen und Fenster sind nicht auf Deutsch.
- Weitere Dienste und Modelle stellen Sie in den NVDA-Einstellungen ein, Kategorie AI Content Describer.

### Einstellungen für die Lesewerkzeuge

Einstellungsseite NVZoom: Lesen, Gruppe "Textansicht und Zwischenablage":

| Einstellung | Auswahl | Standard |
|---|---|---|
| Textansicht: Art | Prompter, Ticker | Prompter |
| Textansicht: Platz auf dem Bildschirm | Vollbild, Untere Hälfte | Vollbild |
| Textansicht: beim Öffnen vorlesen | an oder aus | an |
| Zwischenablage: Text in der Textansicht zeigen | an oder aus | an |

**Farbpaar und Schriftart** der Textansicht sind die der Lesezeile (eine Lese-Darstellung statt zwei). Die Schriftgröße (24 bis 96 Punkt, Standard 48) ändern Sie in der Textansicht mit Plus und Minus.

**Grenzen:**

- Die Texterkennung von Windows liest keine Handschrift. Bei sehr kleiner oder verzierter Schrift macht sie Fehler.
- Wird das Vorlesen von einer Taste unterbrochen, ist es beendet. Nur in der Textansicht geht es nach einer fremden Unterbrechung (zum Beispiel einer NVDA-Ansage) nach einem Moment weiter.

## 10. Einfrieransichten

Eine **Einfrieransicht** zeigt einen Bereich des Bildschirms ständig vergrößert in einem eigenen Kasten in der Lupe, egal wohin die Lupe gerade schaut. Das ist praktisch für eine Uhr, eine Statuszeile, einen Chat-Bereich oder eine Formelzeile. Es gibt bis zu vier Kästen gleichzeitig (wie bei ZoomText).

**Anlegen:** NVDA+Z, dann **Strg+F**. Ein durchsichtiges Auswahlfenster legt sich über den Bildschirm (dasselbe wie beim Sprich-Werkzeug). Ziehen Sie mit der Maus einen Rahmen um den Bereich, oder nehmen Sie die Tastatur: Pfeile verschieben den Rahmen, Umschalt+Pfeile ändern die Größe, Eingabe bestätigt, Escape bricht ab. Der Kasten erscheint dann rechts oben in der Lupe (der nächste in der nächsten freien Ecke), mit einem Rahmen in der Farbe des Fokus-Rahmens und einer Nummer von 1 bis 4.

**Größe:** Der Bereich wird doppelt so stark vergrößert wie die Lupe (höchstens 16-fach), der Kasten nimmt höchstens 45 Prozent der Höhe ein und normalerweise 45 Prozent der Breite. Bei breiten Bereichen (Statuszeile, Textzeile) darf er bis 95 Prozent breit werden, damit er mindestens so stark vergrößert wie die Lupe.

**Live oder Standbild:** Ein Kasten ist normalerweise **live**: Er zeigt immer den aktuellen Inhalt des Bereichs. Als **Standbild** zeigt er den Bereich so, wie er beim Einschalten war.

**Breite Bereiche (Zeilenumbruch):** Eine Statuszeile, Textzeile oder Excel-Bearbeitungsleiste ist viel breiter als hoch. In einem Kasten, der höchstens knapp die halbe Breite der Lupe einnimmt, käme sie kaum über 2-fach. Darum schneidet NVZoom einen solchen Bereich automatisch in gleich breite Stücke und zeigt sie **untereinander** (das erste Stück oben), getrennt durch eine dünne Linie in der Rahmenfarbe. Es nimmt so wenige Zeilen wie nötig für die gewünschte Vergrößerung, höchstens acht; reicht auch das nicht, die Zeilenzahl mit der größten möglichen Vergrößerung. Beispiel: Eine 1500 Pixel breite und 40 Pixel hohe Statuszeile auf einem 4K-Bildschirm wird bei 8-fach gewünscht statt mit etwa 2,4-fach in fünf Zeilen mit etwa 4,8-fach gezeigt. Kleine und hohe Bereiche bleiben einzeilig. Beim Anlegen sagt NVDA "in N Zeilen untereinander" an. Das gilt auch für Standbilder und für die Kontextansicht. Eine ältere Lupenmaschine ohne diese Funktion zeigt wie bisher eine Zeile.

**Ausschalten:** NVDA+Z, dann **Umschalt+F** schaltet alle Kästen aus. Drücken Sie innerhalb von 8 Sekunden noch einmal Umschalt+F, wird die Liste gelöscht.

**Verwalten:** NVDA-Menü > Werkzeuge > NVZoom > **Verwalten …**, Reiter **Einfrieransichten** (oder die Kachel "Einfrieransichten" im Reiter Werkzeuge des Bedienfensters). Dort gibt es die Liste der Kästen und für jeden: an/aus, Vergrößerung, Platz (vier Ecken, Mitte oben, Mitte unten), live oder Standbild, Löschen und Neu. Änderungen gelten sofort.

Die Kästen werden gespeichert (`%APPDATA%\nvda\nvZoom-einfrieren.json`) und sind beim nächsten Start der Lupe wieder da. Sie gelten in allen Ansichten; bei angedockter Ansicht und Teilung liegen sie in der Lupenhälfte. Farbfilter, Helligkeit und Kontrast wirken auch im Kasten.

**Grenzen:** Der Bereich ist eine feste Stelle auf dem Bildschirm. Verschieben Sie das Fenster, das Sie beobachten, bleibt der Kasten bei der alten Stelle; legen Sie ihn dann neu an. In den Kästen wird "Scharf" als "Weich" gezeichnet. In einem Standbild wird "smart invertiert" zur einfachen Invertierung.

### Kontextansicht

Die **Kontextansicht** (wie ZoomTexts "kontextbezogene Ansicht") zeigt Zusatzinformation, die woanders auf dem Bildschirm steht, **automatisch** in einem Kasten in der Lupe, solange der Fokus an der passenden Stelle ist. Sie ist ab Werk an. NVDA+Z, dann **Umschalt+K** schaltet sie an oder aus; NVDA sagt es an.

| Regel | Wann | Was der Kasten zeigt |
|---|---|---|
| Excel | Der Fokus ist in einer Tabellenzelle. | Namenfeld und Bearbeitungsleiste (Formelzeile). |
| Suche | Der Fokus ist in der Ergebnisliste der Startmenü- oder Windows-Suche. | Das Suchfeld, damit man sieht, was man getippt hat. |
| Dialog | Der Fokus ist auf einer Schaltfläche wie OK, Abbrechen, Ja oder Nein in einem Dialog. | Der Meldungstext des Dialogs. |
| Word | Die Schreibmarke steht in Word in kommentiertem Text. | Die Kommentarkarte neben der Schreibmarke (Spalte rechts neben der Seite); sonst der Überarbeitungsbereich. |

**Suche in Windows 11:** Dort bleibt der Fokus immer im Suchfeld; Windows markiert das Ergebnis nur. Sobald ein Ergebnis markiert ist (zum Beispiel mit Pfeil runter), zeigt der Kasten das Suchfeld, wenn die Lupe es gerade nicht zeigt (folgt die Lupe dem Suchfeld, erscheint nichts doppelt).

**Word-Kommentare:** Solange die Schreibmarke in kommentiertem Text steht, zeigt der Kasten die passende Kommentarkarte aus der Spalte rechts neben der Seite (die Karte, die der Schreibmarke am nächsten liegt). Gibt es diese Spalte nicht, zeigt er den Überarbeitungsbereich; ist auch der nicht offen, bleibt der Kasten aus. Den Kommentartext sagt NVDA wie gewohnt an.

Der Kasten sitzt **nahe beim Fokus** (darüber, darunter oder daneben, ohne ihn zu verdecken); passt dort nichts hin, sitzt er in einer Ecke. In **Excel** sitzt er am Rand gegenüber der Zelle (Mitte oben oder Mitte unten), damit die Zeilen über und unter der aktiven Zelle sichtbar bleiben. Er erscheint nur, wenn die Information nicht schon in der Lupe zu sehen ist, und verschwindet, wenn der Fokus die Stelle verlässt. Bei ausgeschalteter Lupe, in der Übersicht und in ausgenommenen Programmen zeigt die Kontextansicht nichts.

Die Kontextansicht ist der **vierte Kasten** der Einfrieransichten (mit der Nummer 4). Solange sie an ist, kann man deshalb **höchstens drei eigene Einfrieransichten** anlegen; eine schon vorhandene vierte wird dann nicht gezeigt, aber auch nicht gelöscht. Beim Versuch, eine vierte anzulegen, sagt NVDA das an.

**Einstellungen:** Auf der Einstellungsseite NVZoom: Erweitert gibt es die Gruppe **Kontextansicht** mit zwei Feldern: ein und aus, und der **Platz** (automatisch nahe beim Fokus oder eine feste Stelle; nur bedienbar, wenn die Kontextansicht an ist). Alle Regeln (Excel, Suche, Dialog, Word) gelten immer, der Kasten erscheint nur, wenn die Information nicht schon in der Lupe zu sehen ist, und seine Vergrößerung ist automatisch (doppelt so stark wie die Lupe, wie bei den Einfrieransichten).

**Grenzen:** Die Stellen werden über Rollen, Namen und Fensterklassen gefunden, die Excel und Windows an NVDA melden. Bei einer anderen Programmversion kann eine Stelle unauffindbar sein; dann bleibt der Kasten einfach aus.

## 11. Das Bedienfenster

Das Bedienfenster ist die Werkzeugleiste von NVZoom, wie bei ZoomText.

**Öffnen:** **NVDA+Strg+Umschalt+O**, oder in der Schicht **U**, oder NVDA-Menü > Werkzeuge > NVZoom > **Bedienfenster**. **Verkleinern:** dieselbe Taste noch einmal oder **Escape**. Das Fenster wird dann zum schwebenden Knopf (siehe unten), geschlossen wird es nicht.

**Beim Einschalten der Lupe** (Taste, Zoom hoch, Schalter oder automatisch mit NVDA) öffnet sich das Bedienfenster von selbst und bekommt den Fokus. So finden auch Menschen, die NVDA nur über NVZoom kennen, gleich alles Wichtige. Abschalten: Einstellungsseite NVZoom, Gruppe "Start", "Bedienfenster beim Start der Lupe öffnen".

**Schwebender Knopf:** Machen Sie das Bedienfenster mit dem Minimieren-Knopf der Titelleiste klein, bleibt ein runder, halbdurchsichtiger Knopf mit Lupen-Symbol über allen Fenstern liegen, auch über der vergrößerten Ansicht, und er wird nicht mit vergrößert. Ein Klick darauf öffnet das Bedienfenster wieder. Mit gedrückter Maustaste ziehen Sie ihn an eine andere Stelle; NVZoom merkt sich den Ort. Die Taste für das Bedienfenster (NVDA+Strg+Umschalt+O) holt das Fenster ebenfalls zurück. **Escape** im Bedienfenster macht dasselbe wie der Minimieren-Knopf: Das Fenster wird klein, der schwebende Knopf erscheint, und NVDA sagt es an. Ist die Auswahlliste einer Kachel offen, schließt Escape nur die Liste. In NVDA finden Sie den Knopf mit der Objektnavigation als Schaltfläche "NVZoom-Bedienfenster öffnen"; NVDA+Eingabe löst ihn aus.

**Aufbau:**

- Oben sechs **Reiter**: Lupe, Lesen, Zeiger, Farben, Bildschirm teilen, Werkzeuge. Sie wechseln mit **Strg+Tab** und **Strg+Umschalt+Tab**, auf einem Reiter auch mit **Pfeil links** und **Pfeil rechts**. Zwischen den Kacheln gehen Sie mit den **Pfeiltasten** oder mit **Tab**.
- Daneben der Schalter **Lupe an/aus** und ein Pfeil zur **Mini-Leiste**. Die Mini-Leiste zeigt nur Zoom und An/Aus.
- Links die **Vergrößerung** mit Minus, Plus und den Schnellwahlen 2×, 4×, 8× und 16×.
- Rechts bis zu sechs **Kacheln** (zwei Reihen zu je drei). Jede Kachel zeigt oben ein großes Symbol und, wenn sie kurz ist, die Taste in der Ecke, darunter ihren **Namen** und den aktuellen Wert in fetter Schrift. Ein großes Schild rechts neben der Kachel nennt Name und Taste noch einmal, sobald die Maus darüber ist oder die Kachel den Tastaturfokus hat. Der Fokus-Ring liegt außen um die ganze Kachel.

**Bedienen:**

- Klick, **Leertaste** oder **Eingabe** macht dasselbe wie die Taste: nächster Wert, oder an und aus.
- Kacheln mit mehreren Werten haben unten rechts einen Pfeil. Klick darauf, **Alt+Pfeil runter** oder **F4** öffnet die Liste aller Werte. Die Liste ist im gleichen Design wie das Fenster gezeichnet (große Schrift, Häkchen am aktuellen Wert, Markierung in der Farbe des Fokus-Rings) und liegt direkt unter der Kachel. Bedienung: **Pfeil hoch** und **Pfeil runter**, **Pos1**, **Ende**, **Bild hoch** und **Bild runter** bewegen die Markierung, ein **Anfangsbuchstabe** springt zum nächsten passenden Eintrag, **Eingabe** oder **Leertaste** wählt, **Escape** schließt nur die Liste, ein Klick wählt, ein Klick daneben schließt. NVDA sagt jeden Eintrag mit Namen, Position ("2 von 5") und "aktuell" an. Bei Kacheln, die mehrere Funktionen bündeln (zum Beispiel "Zeiger finden"), wählt die Liste die Funktion; ein Klick auf die Kachel löst die zuletzt gewählte aus.
- NVDA sagt bei jeder Kachel Name, Wert und Taste an, zum Beispiel "Ansicht: Vollbild, Taste Z".

**Farben des Fensters:** Standard ist **automatisch**: Das Fenster folgt Windows (heller oder dunkler Modus, bei hohem Kontrast Gelb auf Schwarz). Wer will, wählt auf der Einstellungsseite NVZoom: Erweitert, Gruppe "Bedienfenster", "Farben des Bedienfensters" fest Dunkel, Hell oder Gelb auf Schwarz.

### Reiter Lupe

| Kachel | Taste | Was sie tut |
|---|---|---|
| Ansicht | Z | Ansicht wechseln. |
| Bildschirm teilen | T | An oder aus: Programme aus dem Reiter "Bildschirm teilen" unvergrößert auf einer Seite (Standard rechts), Windows vergrößert auf der anderen. |
| Lesezeile, Übersicht | E, O | Auswahl: Lesezeile oder Übersicht an- und ausschalten. Ein Klick schaltet die zuletzt gewählte um; die Kachel zeigt, was an ist. |
| Lokator | Umschalt+O | Lokator wechseln (markiert den vergrößerten Bereich). |

Die Farbfilter stehen im Reiter **Farben**, nicht mehr doppelt hier. Nur noch mit Taste (keine Kachel mehr): Lupenbild speichern (B), Status (S) und Messwerte (Umschalt+S).

### Reiter Lesen

Dieser Reiter vereint alles zum Lesen. Früher gab es dazu noch einen eigenen Reiter "Vorlesen". Er war nur eine zweite Fernbedienung für NVDAs Sprache und fiel weg. Stimme, Tempo, Lautstärke, Tastaturecho und Satzzeichen stellen Sie in NVDA ein. Die Kachel "Einstellungen" im Reiter Werkzeuge, Auswahl "Stimme und Tempo", öffnet dafür NVDAs Seite **Sprache**.

| Kachel | Taste | Was sie tut |
|---|---|---|
| Alles lesen | NVDA+Pfeil runter | NVDAs "Alles lesen" starten oder stoppen. Es liest im zuletzt benutzten Programm ab der Schreibmarke. |
| Mitlesen | D, Umschalt+D | Auswahl: aus, ab der Schreibmarke (D) oder ab dem Mauszeiger (Umschalt+D). Ein Klick startet oder beendet das Mitlesen ab der Schreibmarke. |
| Sprich-Werkzeug | Q | Bereich wählen und vorlesen. |
| Textansicht | Strg+T | Textansicht öffnen oder schließen. |
| Zone oder Zwischenablage | Y, J | Auswahl: eine Zone vorlesen (Y und Umschalt+Y) oder die Zwischenablage (J). |
| Als Tondatei | Umschalt+J | Speichert den markierten Text, sonst die ganze Seite, als MP3. |

### Reiter Zeiger

| Kachel | Taste | Was sie tut |
|---|---|---|
| Mauszeiger | P | Größe des Mauszeigers. |
| Zeigerfarbe | Umschalt+P | Farbe des Mauszeigers. |
| Zeiger finden | L, M | Auswahl: Ringe um den Mauszeiger zeigen (L) oder die Maus in die Ansicht holen (M). |
| Schreibmarke | R | Hervorhebung der Schreibmarke. |
| Zeiger-Lokator | Umschalt+L | Dauerhafte Markierung um den Mauszeiger wechseln. |
| Fokus-Rahmen | F | An oder aus: zusätzlicher Rahmen um das Element mit dem Tastaturfokus (Standard aus, weil viele Programme selbst einen zeichnen). „Maus mitführen“ schaltet die Taste K. |

### Reiter Farben

| Kachel | Taste | Was sie tut |
|---|---|---|
| Farben | C | Farbfilter wechseln. |
| Tönung | keine | Tönung wählen. |
| Sättigung | keine | Sättigung wählen. |
| Helligkeit | keine | Helligkeit wählen. |
| Kontrast | keine | Kontrast wählen. |
| Rahmendicke | keine | Dicke der Rahmen um Fokus, Wort und Einfrieransicht. |

### Reiter Bildschirm teilen

Statt Kacheln steht hier oben ein erklärender Satz und darunter die Liste der Programme. Jede Zeile nennt das Programm, seinen Fenstertitel (oder "nicht offen") und rechts, wo es steht: **vergrößert**, **links, nur jetzt** (bis NVDA neu startet) oder **links, immer**. Ein Stern ★ heißt: Das Programm hat eigene Einstellungen.

- **Pfeiltasten** wählen ein Programm. **Leertaste** oder **Eingabe** schaltet weiter: vergrößert, links nur jetzt, links immer, vergrößert. Ein Klick auf das Feld rechts in der Zeile tut dasselbe.
- Knopf **Bildschirm teilen**: Teilung an oder aus (wie NVDA+Umschalt+T).
- Knopf **Platz**: wie die Leertaste, für das gewählte Programm.
- Steht ein offenes Programm auf "links", kommt es von selbst auf die Apps-Seite (siehe "Teilung").

Mehr dazu unter "Apps ausnehmen" in Kapitel 5.

### Reiter Werkzeuge

| Kachel | Taste | Was sie tut |
|---|---|---|
| Kamera | Strg+K | Zeigt eine Dokumentenkamera oder Webcam groß oder schließt sie (Kapitel 5, Kamera). |
| Einfrieren | Strg+N | Ansicht einfrieren. |
| Kontextansicht | Umschalt+K | Kasten mit Zusatzinformation (zum Beispiel die Bearbeitungsleiste von Excel) an oder aus. |
| Tasten und Handbuch | H | Auswahl: alle Tasten der Schicht ansagen (H) oder dieses Handbuch im Browser öffnen. |
| Einstellungen | keine | Auswahl: Einstellungsseite NVZoom, "Stimme und Tempo" (NVDAs Einstellungen auf der Seite Sprache) oder "Verwalten" (zum Beispiel der Einfrieransichten, feste Kästen mit einem Bildschirmbereich). |
| Eigene Einstellungen | Umschalt+U | Merkt die jetzigen Einstellungen für das Programm, in dem Sie zuletzt waren, oder schaltet sie wieder aus (siehe Kapitel 12). Die Kachel zeigt, für welches Programm sie gilt. |

### Sprachbefehle

Sie können die Lupe mit einzelnen Wörtern steuern. Das ist ab Werk aus.

1. Einschalten: NVDA-Menü, Einstellungen, Kategorie NVZoom, ganz unten „Sprachbefehle erlauben“.
2. **NVDA+Z drücken, dann W (wie Wort).** Ein hoher Ton sagt: Jetzt sprechen.
3. Einen Befehl sagen. Ein kurzer hoher Ton heißt verstanden, ein tiefer Ton heißt nicht verstanden.

Das Mikrofon hört höchstens 6 Sekunden zu und schließt sich nach dem ersten verstandenen Befehl. Noch einmal NVDA+Z, W bricht ab. Die Erkennung läuft auf Ihrem Computer. Es wird nichts aufgezeichnet und nichts ins Internet geschickt.

| Sie sagen | Was passiert |
|---|---|
| größer, kleiner | Vergrößerung ändern |
| Zoom zwei, drei, vier, sechs, acht, zehn, sechzehn | feste Vergrößerung |
| ohne Vergrößerung | zwischen Vergrößerung und 1-fach wechseln |
| Lupe an, Lupe aus | Lupe ein- oder ausschalten |
| Farben umkehren, nächste Farbe | Farben ändern |
| Maus finden, Mauszeiger Größe | Zeiger zeigen, Größe wechseln |
| Bildschirm teilen, anderer Bildschirm | Teilung an oder aus, Programm hinüberlegen |
| Übersicht, Bild einfrieren, Rahmen umschalten | an oder aus |
| nach oben, nach unten, nach links, nach rechts, zur Mitte | Ansicht bewegen |
| vorlesen | Mitlesen ab der Schreibmarke |
| Bedienfenster, Status ansagen | Bedienfenster zeigen, Status hören |
| Hilfe | alle Befehle hören |

- **Ruhe hilft.** In einem lauten Raum versteht Windows die Befehle oft nicht. Ein Headset hilft.
- **Leise sein muss auch NVDA.** NVZoom unterbricht NVDA beim Zuhören. Spricht NVDA trotzdem, drücken Sie Strg.
- **Sprache:** Mit NVDA auf Deutsch gelten die deutschen Wörter, sonst die englischen. Windows muss die Spracherkennung für diese Sprache installiert haben.

## 12. Einstellungen pro Programm, Export und Import

### Einstellungen für ein Programm

NVZoom kann sich für jedes Programm andere Einstellungen merken. Zum Beispiel starker Zoom in Word und schwacher Zoom im Browser.

1. Stellen Sie die Lupe so ein, wie sie in dem Programm sein soll.
2. Öffnen Sie das NVZoom-Fenster, Reiter **Werkzeuge**, und drücken Sie die Kachel **Eigene Einstellungen** (sie gilt für das Programm, in dem Sie zuletzt waren). Oder holen Sie das Programm in den Vordergrund und drücken Sie **NVDA+Z, dann Umschalt+U**.
3. NVZoom legt ein NVDA-Konfigurationsprofil an, das "NVZoom - winword" heißt (bei Word; der Programmname steht klein und ohne .exe). Es schreibt die aktuellen NVZoom-Werte hinein und sagt zum Beispiel: "Microsoft Word merkt sich ab jetzt eigene Einstellungen".
4. Sobald dieses Programm im Vordergrund ist, wechselt NVDA das Profil, und die Lupe übernimmt die Werte sofort. Ändern Sie in dem Programm etwas an der Lupe, landet es im Profil dieses Programms.

Gut zu wissen:

- Ins Profil kommen **nur die NVZoom-Werte**, keine anderen NVDA-Einstellungen. Nicht dabei sind die Werte, die für das ganze Add-on gelten: Start mit NVDA, ausgenommene Programme und ob der Assistent schon gezeigt wurde.
- Ist ein NVDA-Fenster vorn (zum Beispiel die Einstellungen), gilt das zuletzt benutzte fremde Programm.
- Hat das Programm schon eigene Einstellungen, schaltet Umschalt+U sie ohne Rückfrage aus. War das ein Versehen, drücken Sie innerhalb einer Minute noch einmal: Dann sind genau die alten Werte wieder da.
- Im NVZoom-Fenster, Reiter **Bildschirm teilen**, haben Programme mit eigenen Einstellungen einen Stern ★. Die Kachel **Eigene Einstellungen** im Reiter Werkzeuge schaltet sie wieder aus.
- Alle Profile sehen Sie auch in NVDAs Dialog "Konfigurationsprofile". Dort können Sie den Auslöser von Hand ändern.

### Export und Import

Auf der Einstellungsseite **NVZoom**, Gruppe **Sichern** (ganz unten):

- **Einstellungen exportieren…** speichert die zuletzt gespeicherten NVZoom-Werte in eine Datei (Standardname `NVZoom-Einstellungen.json`). Die Datei ist Text und lässt sich mit jedem Editor lesen.
- **Einstellungen importieren…** liest eine solche Datei. Jeder Wert wird geprüft: Unbekannte Einträge werden ignoriert, Werte vom falschen Typ übersprungen, Zahlen außerhalb der Grenzen an die Grenzen angepasst. Danach sagt NVZoom an, wie viele Einstellungen übernommen wurden. Schließen Sie die Einstellungen mit **OK**, damit alles wirksam wird. Änderungen, die Sie vorher auf derselben Seite gemacht haben, gelten dann nicht.
- Eine Datei, die kein JSON ist oder nicht von NVZoom stammt, wird mit einer Fehlermeldung abgelehnt. Es ändert sich nichts.

Mit Export und Import können Sie Ihre Einstellungen auf einen anderen PC mitnehmen oder sichern.

## 13. Die Einstellungsseiten

Öffnen: **NVDA-Menü > Einstellungen > Einstellungen…**. NVZoom hat dort **drei Seiten** (Kategorien). Damit die erste Seite kurz bleibt, stehen selten gebrauchte Feinheiten auf der dritten. Alle Einstellungen gelten sofort und nach einem Profilwechsel. Jede Seite speichert nur ihre eigenen Felder.

- **NVZoom** – das, was man oft ändert. Das Bedienfenster öffnet diese Seite mit der Kachel Einstellungen.
- **NVZoom: Lesen** – alles zum Lesen.
- **NVZoom: Erweitert** – Feinheiten.

**Jedes Feld erklärt sich selbst.** Zu jedem Feld gibt es einen Satz, was es tut, und einen, wann man es braucht. Sie sehen ihn als Kurzinfo, wenn die Maus über dem Feld steht, und NVDA sagt ihn als Beschreibung des Feldes an. **F1** auf einem Feld öffnet dieses Handbuch an der passenden Stelle.

**Felder, die nur manchmal gelten**, bleiben stehen und sind dann abgeschaltet (NVDA meldet sie als "nicht verfügbar"): die Größe der Lupe nur bei einer Ansicht ungleich Vollbild, der Anteil nur bei Teilung, der Lokator nur bei angedockter Ansicht oder Teilung, die Felder der Lesezeile nur bei eingeschalteter Lesezeile, der Platz des Kontextkastens nur bei eingeschalteter Kontextansicht, die Bedingung des Zeiger-Lokators nur bei eingeschaltetem Zeiger-Lokator.

### Seite NVZoom

| Gruppe | Was dort steht |
|---|---|
| Vergrößerung und Farben | Vergrößerung, Farbfilter, Helligkeit, Kontrast. |
| Mauszeiger und Markierungen | Mauszeiger-Größe und -Farbe, Zeiger-Lokator (Art), Schreibmarke (Art), Fokus-Rahmen (aus, Rahmen, Block, Unterstrich), Markierungsfarbe, Markierungsstärke. Am Ende der Seite die Gruppe Rahmen mit der Rahmendicke. |
| Ansicht und Teilung | Ansicht, Größe der Lupe, Teilung, Anteil bei Teilung, Lokator (Art). |
| Start | Lupe beim Start von NVDA, Bedienfenster beim Start der Lupe öffnen, Knopf **Startassistent …**. |
| Mehrere Bildschirme | Ganz am Ende der Seite: Vergrößern auf (allen Bildschirmen oder nur einem Bildschirm). |
| Neue Fassungen | Am Ende der Seite: Beim Start nach neuen Fassungen suchen (Standard an). |

### Seite NVZoom: Lesen

| Gruppe | Was dort steht |
|---|---|
| Lesezeile | Lesezeile anzeigen, Höhe, Farbpaar, Schriftart, Kante (unten oder oben). Farbpaar und Schriftart gelten auch für die Textansicht. |
| Mitlesen | Form und Einheit der Hervorhebung (die Farbe ist die Markierungsfarbe). |
| Textansicht und Zwischenablage | Textansicht (Art, Platz, Vorlesen), Zwischenablage in der Textansicht zeigen. |

### Seite NVZoom: Erweitert

| Gruppe | Was dort steht |
|---|---|
| Zoomschritte, Ausrichtung und Scrollen | Zoomschritte, Ausrichtung und Rand, Tempo des stetigen Scrollens, Sanftes Gleiten. |
| Verfolgung und Maus | Lupe folgt (allem, Text und Maus, nur der Maus), kurz zu Meldungen und Tooltips springen, Maus beim Fokus mitführen, Zoom mit Mausrad. |
| Zeiger-Lokator | Wann der Zeiger-Lokator gezeigt wird (immer oder nur bei Mausbewegung). |
| Kontextansicht | Ein und aus, Platz des Kastens. |
| Bedienfenster | Farben des Bedienfensters (automatisch, Dunkel, Hell, Gelb auf Schwarz). |
| Für Fachleute | Glättung (Standard Scharf). |

Die Listen **Zonen** und **Einfrieransichten** stehen nicht auf den Einstellungsseiten, sondern im Dialog **Verwalten …** (NVDA-Menü > Werkzeuge > NVZoom). Welche Programme vergrößert werden und welche eigene Einstellungen haben, steht im NVZoom-Fenster, Reiter **Bildschirm teilen**.

**Sichern:** Am Ende der Seite NVZoom stehen die Knöpfe **Einstellungen exportieren …** und **Einstellungen importieren …** (siehe Kapitel 12).

**Lupe beim Start von NVDA:** aus (Standard), an, oder "wie beim Beenden". Bei der dritten Wahl startet die Lupe nur, wenn sie beim letzten Beenden von NVDA an war. Der Start kommt einige Sekunden nach dem Laden des Add-ons.

**Startassistent …:** Der Knopf am Ende der Gruppe Start öffnet den Assistenten mit den wichtigsten Fragen. Er übernimmt seine Auswahl direkt; nicht gespeicherte Änderungen auf den NVZoom-Seiten werden dann nicht mehr gespeichert (NVZoom fragt vorher).

**Automatisch und fest:** Einige frühere Felder gibt es nicht mehr, weil es für sie nur eine sinnvolle Wahl gibt. ClearType-Farbsäume werden immer entfernt. Die **Qualität passt sich immer automatisch an**: Die Lupe misst, wie lange ein Bild braucht, und wählt auf einem langsamen Rechner selbst eine leichtere Darstellung. Das geschieht unsichtbar, ohne Ansage und ohne Schild. Auf einem schnellen Rechner passiert nichts. **Text neu schreiben** gibt es nicht mehr als Schalter, und auch die Glättung steht nur noch auf der Seite Erweitert. Ebenfalls fest: die Markierungen sind immer zu sehen, der Lokator blinkt nicht, die Hervorhebung beim Mitlesen hat 40 Prozent Deckkraft, der Hinweis oben im Bild bei offener Lupen-Schicht erscheint immer, und die Kontextansicht-Regeln gelten immer.

Manche Felder erscheinen nur, wenn die Lupenmaschine sie kann. Eine ältere Version zeigt sie nicht.

### Neue Fassungen melden

Ungefähr 15 Sekunden nach dem Start von NVDA fragt NVZoom bei openlearnspace.org nach, ob es eine neuere Fassung gibt (danach alle 24 Stunden, gemeldet wird höchstens einmal je NVDA-Sitzung). Gibt es eine, sagt NVDA es an und ein kleiner Dialog fragt: **Herunterladen** öffnet die Download-Seite im Browser, **Später** fragt beim nächsten Start von NVDA wieder, **Diese Fassung nicht mehr melden** merkt sich die Nummer (eine noch neuere Fassung wird wieder gemeldet). NVZoom installiert nie etwas von selbst; dabei werden keine persönlichen Daten gesendet. Ausschalten: auf der Seite **NVZoom** ganz unten, Gruppe **Neue Fassungen**, **Beim Start nach neuen Fassungen suchen**. Auf dem Anmeldebildschirm und in der Store-Fassung von NVDA wird nie gesucht.

## 14. Für Umsteiger von ZoomText

Die Tasten sind so gewählt, dass Sie dieselben Buchstaben wiederfinden.

### Der Unterschied im Prinzip

In ZoomText drücken Sie die ZoomText-Taste (Feststelltaste) plus Leertaste und danach **eine einzelne Taste**. Das nennt ZoomText Befehlsmodus. In NVZoom heißt das **Lupen-Schicht**. Es geht so:

1. **NVDA+Z** drücken und loslassen. Bei Feststelltaste als NVDA-Taste ist das Feststelltaste+Z.
2. Die Taste drücken, die Sie von ZoomText kennen.

Warum nicht Feststelltaste+Leertaste? Ist die Feststelltaste die NVDA-Taste, ist das NVDA+Leertaste. Diese Taste schaltet bei NVDA zwischen Lesemodus und Fokusmodus um, und sie ist unantastbar.

### ZoomText-Tasten und NVZoom-Tasten

In der Schicht (erst NVDA+Z, dann die Taste):

| ZoomText | NVZoom in der Schicht | Anmerkung |
|---|---|---|
| Zoom ein oder aus: Pfeil hoch oder runter | Pfeil hoch oder Pfeil runter | Die Schicht bleibt 2 Sekunden offen. |
| Zoom und 1x umschalten: Eingabe | Eingabe | Die Lupe merkt sich die Vergrößerung. |
| ZoomText ein oder aus: Strg+Eingabe | Strg+Eingabe | Lupe an oder aus. |
| C: Farbe verbessern | C | Nächster Farbfilter. |
| Smart Invert: I | I | Arbeitet mit Pixeln und gilt daher in jedem Programm. |
| P: Zeiger | P | Größe. Dazu Umschalt+P für die Farbe. |
| R: Schreibmarke | R | Nächste Art der Hervorhebung. |
| L: Locator | L | Zeiger finden. Dazu Umschalt+L für den dauerhaften Zeiger-Lokator. |
| F: Fokus | F | Fokus-Rahmen. |
| Z: Fensterart | Z | Nächste Ansicht. |
| O: Übersicht | O | Dazu Umschalt+O für den Ansicht-Lokator. |
| Strg+N: Einfrieren | Strg+N | Ansicht einfrieren. |
| E: Live-Textansicht | E | Lesezeile. |
| AppReader: Feststelltaste+Alt+R | D | Mitlesen. Dazu Umschalt+D ab Maus. |
| Strg+U: Benutzeroberfläche | U | Bedienfenster. |
| Umschalt+Pfeile: Verschieben | Umschalt+Pfeiltasten | Ein Viertel der Ansicht. |
| Strg+Pfeile: Springen | Strg+Pfeiltasten | An den Bildschirmrand. |
| Strg+Umschalt+Pfeile: Scrollen | Strg+Umschalt+Pfeiltasten | Stetiges Scrollen. |
| Strg+Pos1: in die Mitte | Pos1 | Ansicht in die Bildschirmmitte. |
| Ansicht speichern und zurück | G und Umschalt+G | Nur bis NVDA beendet wird. |
| F1: Befehlshilfe | H oder F1 | Tasten ansagen. |
| Sprich-Werkzeug | Q | Bereich aufziehen und vorlesen. |
| Textansicht: Prompter, Ticker | Strg+T | Textansicht. |
| Zonen | Y und Umschalt+Y | Zone vorlesen, nächste Zone. |
| Hintergrundleser | J | Zwischenablage vorlesen. |

### Was NVZoom zusätzlich hat

Tasten, die ZoomText nicht hat: M (Maus holen), K (Maus mitführen), A (Programm ausnehmen), S und Umschalt+S (Status und Messwerte), B (Lupenbild speichern), T (Teilung), Alt+Pfeiltasten (Trennlinie), Umschalt+U (Einstellungen für ein Programm), Umschalt+I (Systeminfo).

Dazu: Zoom bis 64-fach in feinen Stufen, Helligkeit invertiert, Sättigung, Teilung mit echter Fensterverwaltung, Lupenfenster und Zeilenlupe, kantenscharfe Glättung und eine unsichtbare Qualitätsregelung für alte Rechner.

### Was anders ist

- **Konfigurationen** (Einstellungsgruppen) heißen bei NVDA **Profile**. Ein Profil für ein Programm legen Sie mit Umschalt+U an (Kapitel 12). Alles Weitere zu Profilen finden Sie in NVDAs Handbuch.
- **Einstellungen** liegen in NVDAs Einstellungsdialog, nicht in einem eigenen Fenster. Das Bedienfenster ist die Werkzeugleiste.
- **Startassistent:** Es gibt ihn, als "NVZoom: Einrichten". Sie öffnen ihn mit dem Knopf **Startassistent …** auf der Einstellungsseite NVZoom.
- **Vorlesen** macht NVDA, nicht die Lupe. Stimme, Tempo, Tastaturecho und Satzzeichen stellen Sie in NVDA ein. Die Kachel "Einstellungen" im Reiter Werkzeuge des Bedienfensters, Auswahl "Stimme und Tempo", öffnet NVDAs Seite Sprache.

### Was NVDA selbst übernimmt

- Die Sprachausgabe: Stimme, Tempo, Tonhöhe, Lautstärke, Sprachmodus, Satzzeichen.
- Echo beim Tippen, Mausecho, Ansage von Zeit und Datum.
- "Alles lesen" (NVDA+Pfeil runter).
- Suchen im Dokument und die Elementliste (NVDA+F7).
- Texterkennung (OCR) für das Element unter dem Navigator mit NVDA+R.
- Braille.

### Was es bei ZoomText gibt und bei NVZoom noch nicht

- **Freies Sprechen.** NVZoom versteht nur seine festen Sprachbefehle (Kapitel 11). Für freies Sprechen hat Windows 11 eine eigene Sprachsteuerung.
- **Skripte und Steuerung von außen:** gibt es nicht.

## 15. Probleme lösen und Grenzen

### Zuerst probieren

1. **Lupe geht nicht an.** Drücken Sie NVDA+Z, dann S. NVDA sagt den Status an. Sagt NVDA, dass die Lupenmaschine fehlt oder eine neuere Lupenmaschine nötig ist, installieren Sie das Add-on neu und starten Sie NVDA neu.
2. **Eine Taste tut nichts.** Prüfen Sie in NVDAs Dialog "Eingaben zuweisen", Kategorie NVZoom, ob eine andere Belegung die Taste verdrängt. Drücken Sie NVDA+Z, dann H. Dann sagt NVDA alle Tasten an.
3. **Das Bild ruckelt.** Prüfen Sie die Messwerte: NVDA+Z, dann Umschalt+S. Die automatische Qualitätsanpassung ist immer an und arbeitet unsichtbar; die Messwerte nennen die Zahlen.
4. **Das Bild sieht falsch aus.** Schalten Sie die Lupe mit NVDA+Umschalt+W aus und wieder an. Sehen Sie dann immer noch etwas Falsches, stellen Sie die Glättung auf Weich (Einstellungsseite NVZoom: Erweitert, Gruppe Für Fachleute).
5. **NVDA+Umschalt+W tut nichts (Feststelltaste als NVDA-Taste).** Mit dem Laptop-Tastaturschema von NVDA ist **NVDA+Umschalt+Z** der Schlafmodus: Danach hört NVDA in diesem Programm auf keine NVDA-Taste mehr. Drücken Sie NVDA+Umschalt+Z noch einmal. Zum Prüfen: NVDA+1 (Eingabehilfe), dann Feststelltaste+Umschalt+W drücken - NVDA sagt, was die Taste tut. Sagt NVDA nur "W" oder "Umschalt", kommt die Taste nicht an (manche Tastaturen melden Feststelltaste, Umschalt und W nicht gleichzeitig). Dann geht NVDA+Strg+Umschalt+Z.

### Systeminfo für Fehlermeldungen

Drücken Sie **NVDA+Z, dann Umschalt+I**. NVZoom kopiert einen Text in die Zwischenablage und sagt "Systeminfo kopiert". Der Text enthält:

- NVDA-Version, Add-on-Version, Windows-Version,
- ob die Lupenmaschine da ist und was sie kann,
- die Grafik (Feature-Level, Qualitätsstufe),
- alle Bildschirme mit Größe und Skalierung,
- alle NVZoom-Einstellungen.

Pfade mit Ihrem Benutzernamen stehen nicht darin. Fügen Sie den Text in Ihre Fehlermeldung ein.

Mit **NVDA+Z, dann B** (oder **Druck**) speichern Sie das Bild der Lupe. NVZoom legt es als PNG-Datei in den Ordner **Bilder\NVZoom** (der Name enthält Datum und Uhrzeit, zum Beispiel `NVZoom 2026-11-12 14.30.05.png`) und zugleich in die Zwischenablage. Sie können es also gleich mit Strg+V in eine Mail oder ein Dokument einfügen. NVDA sagt "Lupenbild gespeichert". Die normale Druck-Taste und das Snipping Tool zeigen die Lupe nicht, denn die Lupe ist von Bildschirmfotos ausgenommen.

### Alter oder schwacher Rechner

- Die automatische Qualität (Kapitel 13) senkt die Darstellung selbst und unsichtbar, wenn es zu langsam wird.
- Bei einer **alten Grafikkarte** (Direct3D-Feature-Level 10_0 oder 10_1) läuft die Lupe mit einer einfachen Darstellung: Vergrößern aus, bilinear oder bikubisch, alle Farbfilter außer smart invertiert, Zeiger, Rahmen, Schreibmarke, Lesezeile. "Kantenscharf" zeichnet dann bikubisch, "smart invertiert" wie "normal". NVZoom wählt das still und ohne Ansage.

### Grenzen, ehrlich gesagt

- **Mehrere Bildschirme.** Die Lupe kann mehrere Bildschirme erfassen, aber das Wechseln zwischen ihnen ist **nicht auf einem PC mit zwei echten Bildschirmen getestet**, nur mit Schein-Bildschirmen. Probieren Sie es vorsichtig und melden Sie, was passiert. Soll ein Bildschirm nie vergrößert werden, wählen Sie "Vergrößern auf" (Kapitel 5, Mehrere Bildschirme).
- **Windows-Anmeldebildschirm und Sicherheitsabfragen (UAC).** Die Lupe geht dort nur, wenn NVZoom in die Systemkonfiguration von NVDA kopiert ist (Kapitel 2). Ohne diesen Schritt nutzen Sie dort die Windows-Lupe (Windows-Taste+Plus). Ob die Lupe nach einer solchen Abfrage sauber zurückkommt, ist nicht geprüft. Schalten Sie sie im Zweifel aus und wieder an.
- **Startmenü und Benachrichtigungen.** Ob sie über oder unter der Lupe liegen, ist nicht abschließend geprüft. Liegt ein Fenster über der Lupe, erscheint es klein und unvergrößert an seiner echten Stelle. NVDA liest Benachrichtigungen vor, wenn Sie das in NVDAs Einstellungen so wählen.
- **Tragbares NVDA.** Dort liegt die Lupe nicht über Fenstern mit Administratorrechten und Systemabfragen. Nur das installierte NVDA hat dafür das Recht (UIAccess).
- **Alte Programme ohne Unterstützung für die Windows-Skalierung (DPI).** Bei Skalierung über 100 % meldet Windows für sie die Lage einzelner Zeichen falsch (bei 200 % halb so weit vom Fensterrand). Dann sitzt die Wort-Hervorhebung beim Mitlesen und die Schreibmarke an falscher Stelle. Das liegt an Windows, nicht an NVZoom; moderne Programme (Editor, Word, Edge) sind nicht betroffen.
- **Programme mit Administratorrechten und feste Fenstergrößen** lassen sich bei der Teilung nicht anpassen.
- **Mitlesen** braucht Programme, die NVDA ihren Text zeigen (Kapitel 9).
- **Kein Einfluss auf Windows.** NVZoom ändert nichts an Windows-Einstellungen.

### Problem melden

NVDA-Menü > Werkzeuge > NVZoom > **NVZoom: Problem melden**. Beschreiben, was passiert ist, und auf **Senden** drücken. Eine E-Mail für Rückfragen ist freiwillig. Mitgeschickt werden die Versionen von Add-on, NVDA und Windows, Sprache, Braillezeile und Sprachausgabe. Fehler aus dem NVDA-Protokoll gehen nur mit, wenn man es ankreuzt. Eine eigene Taste lässt sich unter Eingaben zuweisen, Kategorie NVZoom, festlegen.

### Bild flimmert: Bildprotokoll aufzeichnen

Flimmert das Bild oder wird es immer wieder unscharf: NVDA-Menü > Werkzeuge > NVZoom > **Bildprotokoll aufzeichnen (15 Sekunden)**, danach das tun, wobei es flimmert. NVZoom muss dabei an sein. Nach 15 Sekunden liegt auf dem Desktop eine Datei "NVZoom-Bildprotokoll-…csv", die man mit der Rückmeldung schicken kann. Darin stehen nur Zahlen (Zeiten, Zahl der neu gerechneten Bildteile, Vergrößerung, Filter), keine Texte und keine Bilder. Eine eigene Taste lässt sich unter Eingaben zuweisen, Kategorie NVZoom, festlegen.

## 16. Kurzreferenz

### Lupen-Schicht (erst NVDA+Z)

| Taste in der Schicht | Funktion |
|---|---|
| H oder F1 | Alle Tasten ansagen |
| Escape | Schicht verlassen |
| Pfeil hoch oder Ziffernblock Plus | Zoom höher |
| Pfeil runter oder Ziffernblock Minus | Zoom niedriger |
| Eingabe oder Ziffernblock Eingabe | Zoom und 1-fach umschalten |
| Strg+Eingabe oder Strg+Ziffernblock Eingabe | Lupe an oder aus |
| Z oder V | Nächste Ansicht |
| T | Bildschirm teilen an oder aus |
| Alt+Pfeiltasten | Trennlinie 5 Prozent |
| Alt+Umschalt+Pfeiltasten | Trennlinie 1 Prozent |
| O | Übersicht |
| Umschalt+O | Lokator weiter |
| Strg+N | Einfrieren |
| Strg+F | Neue Einfrieransicht |
| Umschalt+F | Einfrieransichten aus (zweimal: löschen) |
| Umschalt+K | Kontextansicht an oder aus |
| Umschalt+B | Fette Schrift an oder aus |
| N | Nur ein Bildschirm vergrößert, oder alle |
| Umschalt+N | Programm auf den anderen Bildschirm oder zurück |
| W | Sprachbefehl sagen |
| E | Lesezeile |
| Umschalt+E | Lesezeile oben oder unten |
| A | Programm vergrößern: ja, jetzt nicht, nie |
| C | Nächster Farbfilter |
| I | Smarte Invertierung |
| P | Zeigergröße |
| Umschalt+P | Zeigerfarbe |
| L | Zeiger finden |
| Umschalt+L | Zeiger-Lokator weiter |
| R | Schreibmarke hervorheben |
| F | Fokus-Rahmen |
| Umschalt+Pfeiltasten | Ansicht verschieben |
| Strg+Pfeiltasten | Ansicht an den Rand |
| Strg+Umschalt+Pfeiltasten | Stetiges Scrollen |
| Pos1 | Ansicht in die Mitte |
| G | Ansicht merken |
| Umschalt+G | Gemerkte Ansicht zurück |
| M | Maus in die Ansicht holen |
| K | Maus mitführen |
| D | Mitlesen ab Schreibmarke |
| Umschalt+D | Mitlesen ab Maus |
| Q | Sprich-Werkzeug |
| Strg+T | Textansicht |
| Y | Zone vorlesen |
| Umschalt+Y | Nächste Zone |
| J | Zwischenablage vorlesen |
| Umschalt+J | Text als Tondatei speichern |
| X | Fenster von einer KI beschreiben lassen |
| Umschalt+X | Rückfrage an die KI |
| Strg+K | Kamera |
| U | Bedienfenster |
| Umschalt+U | Eigene Einstellungen für das Programm an oder aus |
| S | Status ansagen |
| Umschalt+S | Messwerte ansagen |
| B oder Druck | Lupenbild speichern |
| Umschalt+I | Systeminfo kopieren |

### Direkte Tasten

| Direkte Taste | Funktion |
|---|---|
| NVDA+Umschalt+W oder NVDA+Strg+Umschalt+Z | Lupe an oder aus. |
| NVDA+Umschalt+Plus oder NVDA+Strg+Umschalt+U oder NVDA+Strg+Umschalt+Ziffernblock Plus | Vergrößerung erhöhen. |
| NVDA+Umschalt+Minus oder NVDA+Strg+Umschalt+J oder NVDA+Strg+Umschalt+Ziffernblock Minus | Vergrößerung verringern. |
| NVDA+Umschalt+I | Farben invertieren an oder aus (smart: Fotos bleiben). |
| NVDA+Umschalt+T | Bildschirm teilen an oder aus. |
| NVDA+Umschalt+L | Übersicht an oder aus. |
| NVDA+Alt+Pfeiltasten | Ansicht verschieben. |
| NVDA+Umschalt+Alt+Pfeiltasten | Ansicht an den Bildschirmrand. |
| NVDA+Strg+W oder NVDA+Strg+Umschalt+O | NVZoom-Fenster zeigen oder verbergen. |
| NVDA+Z | Lupen-Schicht öffnen (danach eine einzelne Taste, H = Hilfe). |

### Wichtige Wege im NVDA-Menü

| Wo | Was |
|---|---|
| NVDA-Menü > Werkzeuge > NVZoom > Bedienfenster | Bedienfenster |
| NVDA-Menü > Werkzeuge > NVZoom > Einstellungen … | Einstellungsseite NVZoom (dort auch der Knopf Startassistent …) |
| NVDA-Menü > Werkzeuge > NVZoom > Verwalten … | Dialog "NVZoom verwalten" mit den Reitern Zonen und Einfrieransichten. **Strg+Tab** wechselt den Reiter |
| NVDA-Menü > Werkzeuge > NVZoom > Handbuch | Dieses Handbuch |
| NVDA-Menü > Werkzeuge > NVZoom > Bildprotokoll aufzeichnen (15 Sekunden) | Messwerte auf den Desktop, wenn das Bild flimmert |
| NVDA-Menü > Einstellungen > Einstellungen…, Kategorien NVZoom, NVZoom: Lesen und NVZoom: Erweitert | Die drei Einstellungsseiten |
| NVDA-Menü > Einstellungen > Eingaben zuweisen…, Kategorie NVZoom | Tasten ändern |
| NVDA-Menü > Konfigurationsprofile… | Profile ansehen und ändern |
