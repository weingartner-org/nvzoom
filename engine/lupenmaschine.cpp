// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Technik-Probe 1: Grafik-Maschine. Siehe lupenmaschine.h.
//
// Ablauf je Bild:
//   1. Desktop Duplication liefert das Bild des Hauptbildschirms (nur wenn sich etwas geändert hat).
//   2. Ein Pixel-Shader vergrößert den Ausschnitt, glättet und färbt.
//   3. Der Mauszeiger wird als eigene Ebene darüber gezeichnet - groß und scharf.
//   4. Ausgabe in ein durchklickbares Fenster ganz oben, das von der Bild-Erfassung
//      ausgenommen ist (WDA_EXCLUDEFROMCAPTURE) - sonst würde es sich selbst vergrößern.
//   5. Leerlauf: Gezeichnet (und Present gerufen) wird nur, wenn sich etwas geändert hat (neues Bild, Zeiger, Ansicht,
//      Gleiten, Setzer-Aufruf, Bildanforderung, Neuaufbau; siehe mussZeichnen). Sonst wartet AcquireNextFrame bis 16 ms
//      (Reaktionszeit auf Setzer-Aufrufe <= ~16 ms) und es gibt höchstens 1 Sicherheits-Bild je Sekunde.
#define LM_BAUEN
#include "lupenmaschine.h"

#define WIN32_LEAN_AND_MEAN
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define NTDDI_VERSION 0x0A000008
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dxgi1_3.h>
#include <d3dcompiler.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <condition_variable>
#include <deque>
#include <chrono>
#include <cstdio>
#include <atomic>
#include <mutex>
#include <thread>
#include <string>
#include <vector>
#include <climits>
#include <cmath>
#include <cstring>
#include <cwctype>
#include <shellapi.h>

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace {

template <class T> void freigeben(T*& p) { if (p) { p->Release(); p = nullptr; } }

// ---------- Einstellungen (von außen gesetzt, im Zeichenfaden gelesen) ----------
std::atomic<float> gZoom{2.0f};
std::atomic<int> gFilter{LM_FILTER_NORMAL};
std::atomic<int> gGlaettung{LM_GLAETTUNG_BIKUBISCH};
std::atomic<int> gEntfaerben{1};          // ClearType-Säume entfernen (1 = an, Standard)
std::atomic<float> gZeigerGroesse{1.0f};
// Befund D (09.11.): beim Tippen den eigenen Zeiger ausblenden, bis die Maus sich wieder bewegt (lm_zeigerBisBewegungAus). gZeigerRuhX/Y: Lage beim Ausblenden.
std::atomic<bool> gZeigerBisBewegungAus{false};
std::atomic<int> gZeigerRuhX{0}, gZeigerRuhY{0};
// Hat sich die Maus seit dem Ausblenden bewegt? (mehr als 2 Pixel: kleines Zittern der Hand oder Rundung bei 200 % holt den Zeiger nicht zurück)
inline bool zeigerWiederDa(int x, int y, int ruhX, int ruhY) { return std::abs(x - ruhX) > 2 || std::abs(y - ruhY) > 2; }
std::atomic<int> gFokusX{0}, gFokusY{0};
std::atomic<uint32_t> gFokusZaehler{0};
std::atomic<bool> gLaeuft{false};
std::atomic<bool> gStopp{false};
std::thread gFaden;
std::mutex gMesswerteSperre;
LmMesswerte gMesswerte{};
std::mutex gBildPfadSperre;
std::wstring gBildPfad;

// Lesezeile: Text, Marke und Aussehen hinter einem Mutex; der Zähler sagt dem Zeichenfaden, dass etwas neu ist.
std::mutex gLesezeileSperre;
std::wstring gLzText;
int gLzMarkeAnfang = -1, gLzMarkeLaenge = -1;
float gLzHoeheAnteil = 0.18f, gLzSchriftHoehe = 0.0f;
uint32_t gLzSchrift = 0xFFEB3B, gLzGrund = 0x0B1F4D, gLzMarke = 0x2E7D32;
std::wstring gLzSchriftart = L"Segoe UI";
std::atomic<uint32_t> gLzZaehler{0};
// Hinweis-Plakette (lm_setzeHinweis): kleiner Text oben in der Mitte der Ausgabe, solange die Lupen-Schicht des Add-ons offen ist. Eigener Zähler; Stand fürs Add-on (gezeichnet? wo?).
std::mutex gHinweisSperre;
std::wstring gHnText;
uint32_t gHnSchrift = 0xFFEB3B, gHnGrund = 0x0B1F4D;
std::atomic<uint32_t> gHnZaehler{0};
std::atomic<int> gHnSichtbar{0}, gHnL{0}, gHnO{0}, gHnR{0}, gHnU{0};
std::atomic<bool> gMausInAnsicht{false};
std::atomic<bool> gMausMitfuehren{false};
std::atomic<uint32_t> gZweiSchrift{0xFFEB1A}, gZweiGrund{0x001459}; // 0xRRGGBB
std::atomic<int> gGleitenMs{150};
// Mausverfolgung im Vollbild (lm_setzeMausVerfolgung): 0 zentriert (Standard), 1 proportional (alter Stand), 2 am Rand; Rand als Anteil der Sicht
std::atomic<int> gMausModus{0};
std::atomic<float> gMausRand{0.2f};

// Ausnahmen (Desktop-Koordinaten, physische Pixel) hinter einem Mutex; der Zähler sagt dem Zeichenfaden, dass etwas neu ist.
const int MAX_AUSNAHMEN = 16;
std::mutex gAusnahmeSperre;
std::vector<RECT> gAusnahmen;
std::atomic<uint32_t> gAusnahmeZaehler{0};
// Ansicht: 0 = Vollbild, 1 = links, 2 = rechts, 3 = oben, 4 = unten
std::atomic<int> gAnsichtArt{0};
std::atomic<float> gAnsichtAnteil{0.5f};
std::atomic<uint32_t> gAnsichtZaehler{0};

// Fokus-Rahmen (Desktop-Koordinaten) und Aussehen hinter einem Mutex, damit der Zeichenfaden nie halb Neues liest.
std::mutex gRahmenSperre;
RECT gRahmenRect{ 0, 0, 0, 0 };
uint32_t gRahmenFarbe = 0xFF00FF; float gRahmenDicke = 4.0f;
int gRahmenArt = 0;   // 0 Rahmen, 1 Block (halbdurchsichtig), 2 Unterstrich (unter dem Objekt)
const float RAHMEN_BLOCK_DECKKRAFT = 0.38f;

// ---------- Etappe A: Farbanpassung, Tönung, Zeigerfarbe, Zeiger-Finder, Schreibmarke ----------
std::atomic<float> gFaHelligkeit{0.0f}, gFaKontrast{1.0f}, gFaSaettigung{1.0f}; // neutral
std::atomic<uint32_t> gToenFarbe{0xFFFFFF};
std::atomic<float> gToenStaerke{0.0f};
std::atomic<uint32_t> gZeigerFuellung{0xFFFFFFFFu}, gZeigerRand{0xFFFFFFFFu};     // 0xFFFFFFFF = Standard
const uint32_t ZEIGER_INVERTIERT = 0xFFFFFFFEu;   // Füllung = "invertiert": je Pixel Weiß oder Schwarz, was sich vom Grund abhebt
std::atomic<double> gFinderStartMs{-1.0e9};                                        // Zeitpunkt (zeitMs) des letzten lm_zeigerFinden
std::atomic<int> gFinderDauerMs{0};
// Schreibmarke (Desktop-Koordinaten) und Aussehen hinter einem Mutex, damit der Zeichenfaden nie halb Neues liest.
std::mutex gMarkeSperre;
RECT gMarkeRect{ 0, 0, 0, 0 };
int gMarkeArt = 0; uint32_t gMarkeFarbe = 0xFF2020; float gMarkeDicke = 4.0f;

// Dauerhafter Zeiger-Lokator (Kreis, Kreuz, Fadenkreuz um den Mauszeiger) und Wort-Marke (Mitlesen), 27.10.2026
std::atomic<int> gZlArt{0}, gZlGroesse{2}, gZlDeckkraft{100}, gZlBedingung{0};   // Art 0 aus 1 Kreis 2 Kreuz 3 Fadenkreuz; Größe 1..3; Deckkraft 10..100; Bedingung 0 immer, 1 nur bei Mausbewegung
std::atomic<uint32_t> gZlFarbe{0xFFFF00};
std::mutex gWortSperre;
RECT gWortRect{ 0, 0, 0, 0 };
int gWortArt = 1; uint32_t gWortFarbe = 0xFFEB3B; int gWortDeckkraft = 40;

// Zoom-1-Ruhe (16.12.2026, siehe zoom1Ruhe): an/aus (lm_setzeZoom1Ruhe; FREIELUPE_ZOOM1_ALT=1 = Verhalten bis 0.2.27), Stand für lm_holeZoom1Ruhe/lm_holeAuflage.
std::atomic<int> gZoom1RuheAn{1};
std::atomic<int> gRuheJetzt{0};
std::atomic<int> gRuheWechsel{0};
std::atomic<int> gAuflageSichtbar{0}, gAuflageL{0}, gAuflageO{0}, gAuflageR{0}, gAuflageU{0};
std::atomic<int> gHnLeer{1}, gLzLeer{1};   // Hinweis-/Lesezeilen-Text leer (ohne Sperre lesbar)

// Einfrieransichten (Welle 2A): bis zu 4 Kästen in der Lupenausgabe, die einen Bildschirmbereich (Quelle, Desktop-Pixel) mit eigener Vergrößerung zeigen.
// Ziel als Anteil 0..1 der Ausgabe. Alles hinter einem Mutex, damit der Zeichenfaden nie halb Neues liest.
const int EINF_MAX = 4;
struct EinfrierEintrag {
	int an = 0; RECT quelle{ 0, 0, 0, 0 }; float ziel[4] = { 0, 0, 0, 0 }; int standbild = 0; int ohneNummer = 0;   // ohneNummer: Bit 2 von standbild (Kontextansicht)
	int zeilen = 1;       // Zeilenumbruch: die Quelle wird in so viele gleich breite Stücke geschnitten, die untereinander gezeigt werden (1 = wie bisher, 1..8)
	int ueberl = 0;       // Zeilenumbruch: Überlappung in Quellpixeln - jedes weitere Stück beginnt so weit vor dem Ende des vorigen (ein an der Naht getrenntes Wort steht im nächsten Stück ganz)
	uint32_t standVersion = 0;   // zählt hoch, wenn ein Standbild NEU aufgenommen werden soll (neu eingeschaltet oder anderes Quellrechteck)
};
struct EinfrierGezeigt { bool gezeigt = false; int kasten[4] = { 0, 0, 0, 0 }; float zoom = 0; };   // was im letzten gezeichneten Bild zu sehen war (für lm_holeEinfrierAnsicht)
std::mutex gEinfrierSperre;
EinfrierEintrag gEinfrier[EINF_MAX];
EinfrierGezeigt gEinfrierGezeigt[EINF_MAX];
uint32_t gEinfrierFarbe = 0xFF00FF; int gEinfrierDicke = 3; uint32_t gEinfrierVersion = 0;

// ---------- Etappe B: Übersicht, Einfrieren, Mausrad-Zoom (Lupenfenster/Zeilenlupe siehe lm_setzeAnsicht 5 und 6) ----------
std::atomic<bool> gUebersicht{false};
std::atomic<bool> gEingefroren{false};
std::atomic<int> gRadMaske{0};             // Mausrad-Zoom: Bitmaske der Modifikatoren (1 Strg, 2 Alt, 4 Umschalt, 8 Win), 0 = aus

// Millisekunden aus dem hochauflösenden Zähler (für den Zeiger-Finder: Start und Ablauf müssen dieselbe Uhr nutzen).
double zeitMs() {
	LARGE_INTEGER f, q; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&q);
	return 1000.0 * double(q.QuadPart) / double(f.QuadPart);
}

// Zeiger-Finder: Fortschritt 0..1 nach t Millisekunden bei Dauer dauer; -1 = nicht aktiv (vor dem Start, nach dem Ablauf, ohne Dauer).
float finderFortschritt(double tMs, double dauerMs) {
	if (dauerMs <= 0 || tMs < 0 || tMs >= dauerMs) return -1.0f;
	return float(tMs / dauerMs);
}

// Gleiche Rechnung wie psFinder im Shader (Selbsttest vergleicht das Bild damit): Radius des Rings k beim Fortschritt f,
// -1 = Ring gibt es gerade nicht (noch nicht gestartet oder schon am Ziel). Die Ringe starten gestaffelt, jeder schrumpft mit Ease-out.
const int FINDER_RINGE = 3; const float FINDER_VERSATZ = 0.18f, FINDER_LAUF = 0.64f; // (Kern 7, heller Saum 1,5 und dunkler Saum 2 Pixel stehen nur im Shader)
float finderRadius(int k, float f, float rMax, float rMin) {
	if (f < 0) return -1.0f;
	const float lk = f - float(k) * FINDER_VERSATZ;
	const float u = std::fmax(0.0f, std::fmin(1.0f, lk / FINDER_LAUF));
	if (!(lk > 0) || u >= 1.0f) return -1.0f;
	const float e = 1.0f - (1.0f - u) * (1.0f - u);
	return rMax + (rMin - rMax) * e;
}

// Filter 5 "Helligkeit invertiert": gleiche Rechnung wie helligkeitInvert im Shader (Selbsttest vergleicht das Bild damit). Kanäle 0..1.
void helligkeitInvertiert(double& r, double& g, double& b) {
	const double y = 0.2126 * r + 0.7152 * g + 0.0722 * b, yn = 1.0 - y;
	const double d[3] = { r - y, g - y, b - y };
	double s = 1.0;
	for (int k = 0; k < 3; k++) {
		if (d[k] > 1.0e-5) s = std::fmin(s, (1.0 - yn) / d[k]);
		else if (d[k] < -1.0e-5) s = std::fmin(s, yn / (-d[k]));
	}
	r = std::fmax(0.0, std::fmin(1.0, yn + s * d[0])); g = std::fmax(0.0, std::fmin(1.0, yn + s * d[1])); b = std::fmax(0.0, std::fmin(1.0, yn + s * d[2]));
}

// Rechteck der Schreibmarke (Desktop) -> Rechteck in Ausgabe-Pixeln für den Shader, je nach Art (1 Balken, 2 Keile, 3 Rahmen).
// Art 1: das Rechteck des Balkens selbst (Dicke breit, in der Mitte der Schreibmarke, Höhe wie die Schreibmarke); Art 2: die Schreibmarke
// (Keile oben/unten); Art 3: das Innere des Rings (Schreibmarke plus 2 Pixel Luft), der Ring liegt außen darum.
// zeigen = false: nichts zu zeichnen (aus, leeres Rechteck, ganz außerhalb des Bildes).
struct MarkeLage { float l = 0, o = 0, r = 0, u = 0; bool zeigen = false; };
MarkeLage markeLage(RECT desk, RECT bildschirm, float ox, float oy, float z, float ausB, float ausH, int art, float dicke) {
	MarkeLage m;
	if (art < 1 || art > 3 || desk.right <= desk.left || desk.bottom <= desk.top) return m;
	const float d = std::fmax(1.0f, std::floor(std::fmin(64.0f, dicke) + 0.5f));
	float l = std::floor((desk.left - bildschirm.left - ox) * z + 0.5f), o = std::floor((desk.top - bildschirm.top - oy) * z + 0.5f);
	float r = std::floor((desk.right - bildschirm.left - ox) * z + 0.5f), u = std::floor((desk.bottom - bildschirm.top - oy) * z + 0.5f);
	if (r <= l) r = l + 1;
	if (u <= o) u = o + 1;
	float rand = d;      // wie weit das Gezeichnete über das Rechteck hinausragt (zum Prüfen, ob es ins Bild reicht)
	if (art == 1) {
		const float x0 = std::floor(0.5f * (l + r) - 0.5f * d + 0.5f);
		l = x0; r = x0 + d; rand = 0;
	} else if (art == 2) {
		rand = d * 3.0f + 8.0f; // Keilgröße (siehe psMarke)
	} else {
		l -= 2; o -= 2; r += 2; u += 2;
	}
	m.l = l; m.o = o; m.r = r; m.u = u;
	m.zeigen = r + rand > 0 && u + rand > 0 && l - rand < ausB && o - rand < ausH;
	return m;
}

// Zeiger-Lokator: wie sichtbar ist er nach ruheMs ohne Mausbewegung? Bedingung 0 (immer): 1. Bedingung 1 (nur bei Bewegung): 1 bis 1500 ms Ruhe,
// dann in 300 ms weich aus (0). Negative Ruhezeit zählt als Bewegung.
const double ZL_RUHE_MS = 1500.0, ZL_AUS_MS = 300.0;
float zeigerLokatorSicht(int bedingung, double ruheMs) {
	if (bedingung != 1 || ruheMs <= ZL_RUHE_MS) return 1.0f;
	if (ruheMs >= ZL_RUHE_MS + ZL_AUS_MS) return 0.0f;
	return float(1.0 - (ruheMs - ZL_RUHE_MS) / ZL_AUS_MS);
}
// Form-Maße des Zeiger-Lokators je Größe 1..3 (Ausgabe-Pixel): Kreisradius, Lücke in der Mitte der Kreuze, Armlänge des Fadenkreuzes, Linienbreite des Kerns.
// Steht genauso im Shader (psZLok); um die Linie liegen ein dunkler Saum (zlDunkel, wächst mit der Kernbreite) und ein heller Saum von ZL_SAUM Pixeln.
const float ZL_SAUM = 1.5f;
float zlDunkel(float kernBreite) { return 3.0f + 0.75f * kernBreite; }
float zlRadius(int g) { return g <= 1 ? 30.0f : (g == 2 ? 46.0f : 66.0f); }
float zlLuecke(int g) { return 8.0f + 4.0f * float(std::max(1, std::min(3, g))); }
float zlArm(int g) { return g <= 1 ? 60.0f : (g == 2 ? 100.0f : 150.0f); }
float zlBreite(int g) { return 2.0f + float(std::max(1, std::min(3, g))); }
// Größenfaktor: der Lokator wächst mit dem gezeichneten Zeiger (Vergrößerung x Zeigergröße x Bildschirmskalierung), sonst ist er bei 3- bis 4-fach
// kleiner als der Zeiger selbst (am echten Bildschirm gesehen, 26.10.2026). Faktor 1 = Maße oben (Zeiger 64 Ausgabe-Pixel hoch); der Selbsttest rechnet mit 1.
float zlSkala(float z, float zeiger, int dpiWert) {
	const float dpi = float(dpiWert > 0 ? dpiWert : 96) / 96.0f;   // DPI des Bildschirms, auf dem die Lupe arbeitet (nicht die des Hauptbildschirms)
	return std::max(1.0f, dpi * z * std::max(zeiger, 1.0f) * 0.5f);
}
// Dicken (Fokus-Rahmen, Schreibmarke): die Add-on-Werte gelten für 100 %; mit "nach DPI" (lm_setzeDickenNachDpi) wächst die Dicke mit der Skalierung
// des Bildschirms, auf dem die Lupe gerade arbeitet (96 -> 1, 144 -> 1,5, 192 -> 2; höchstens 4). Aus: Wert unverändert (so rechnete bisher das Add-on selbst).
float dickeNachDpi(float dicke, int dpi, bool an) { return an ? dicke * std::max(1.0f, std::min(4.0f, float(dpi > 0 ? dpi : 96) / 96.0f)) : dicke; }

// Wort-Marke: Rechteck (Desktop) -> Ausgabe-Pixel; false = nichts zu zeichnen (aus, leer, ganz außerhalb). Dicke von Unterstrich und Rahmen.
const float WORT_DICKE = 3.0f;
struct WortLage { float l = 0, o = 0, r = 0, u = 0; bool zeigen = false; };
WortLage wortLage(RECT desk, RECT bildschirm, float ox, float oy, float z, float ausB, float ausH, int art) {
	WortLage m;
	if (art < 1 || art > 3 || desk.right <= desk.left || desk.bottom <= desk.top) return m;
	m.l = std::floor((desk.left - bildschirm.left - ox) * z + 0.5f); m.o = std::floor((desk.top - bildschirm.top - oy) * z + 0.5f);
	m.r = std::floor((desk.right - bildschirm.left - ox) * z + 0.5f); m.u = std::floor((desk.bottom - bildschirm.top - oy) * z + 0.5f);
	if (m.r <= m.l) m.r = m.l + 1;
	if (m.u <= m.o) m.u = m.o + 1;
	m.zeigen = m.r + WORT_DICKE > 0 && m.u + WORT_DICKE > 0 && m.l - WORT_DICKE < ausB && m.o - WORT_DICKE < ausH;
	return m;
}

// Einfrieransicht: Lage eines Kastens in der Ausgabe. quelleDesk = Quelle in Desktop-Pixeln, bildschirm = Rechteck des gezeigten Bildschirms (Ursprung der Quellbild-Koordinaten),
// quellB/quellH = Größe des Quellbilds. Ziel als Anteil 0..1 der Ausgabe (ausB x ausH), am Rand begrenzt. Der Kasten hat innen einen Rahmen der Dicke `dicke`; der Inhalt
// behält das Seitenverhältnis der Quelle und sitzt mittig, der Rest des Kastens bekommt die dunkle Rahmenfarbe. zeigen = false, wenn die Quelle ganz außerhalb des Bildschirms
// liegt, das Ziel leer oder zu klein ist.
struct EinfrierLage {
	bool zeigen = false;
	int kl = 0, ko = 0, kr = 0, ku = 0;   // ganzer Kasten (Ausgabe-Pixel, rechts/unten ausgeschlossen)
	int cl = 0, co = 0, cr = 0, cu = 0;   // Inhalt (Ausgabe-Pixel)
	float zoom = 1;                       // Ausgabe-Pixel je Quellpixel
	RECT quelle{ 0, 0, 0, 0 };            // Quelle im Quellbild (auf das Quellbild begrenzt)
	int zeilen = 1;                       // Zeilenumbruch: Zahl der Stücke untereinander (1 = alles in einer Zeile; Inhalt cl..cu ist dann der ganze Block aller Stücke)
	int bandH = 0;                        // Höhe eines Stücks (Ausgabe-Pixel)
	int trenn = 0;                        // Dicke der Trennlinie zwischen zwei Stücken (Ausgabe-Pixel)
	float stueckB = 0;                    // Breite eines Stücks im Quellbild (Quellpixel; ohne Überlappung = Quellbreite / zeilen)
	float schritt = 0;                    // Abstand der Stück-Anfänge im Quellbild (Quellpixel; = stueckB - ueberl)
	float ueberl = 0;                     // wirksame Überlappung (Quellpixel, 0 = keine)
	int ueberlPx = 0;                     // dieselbe in Ausgabe-Pixeln (Breite des wiederholten Stücks am Anfang der Zeilen 2 bis n)
};
// Überlappung des Zeilenumbruchs: so viel darf sie höchstens sein, damit ein Stück höchstens 1,5-mal so breit wie ohne Überlappung wird (sonst frisst sie die Vergrößerung);
// das Add-on wählt kleinere Werte (einfrieren.ueberlappung) und rechnet seinen Kasten mit demselben Gesetz.
int einfrierUeberlGrenze(int quellB, int zeilen) { return zeilen > 1 ? std::max(0, quellB / (2 * zeilen)) : 0; }
// zeilen > 1 (Zeilenumbruch): die Quelle wird in `zeilen` gleich breite Stücke geschnitten, die untereinander im Inhaltsbereich stehen, getrennt durch eine Linie von
// max(2, dicke) Pixeln in der Rahmenfarbe. Das Seitenverhältnis eines Stücks bleibt erhalten; der ganze Block sitzt mittig. Passt das nicht (Stücke unter 2 Pixel hoch), gilt 1.
EinfrierLage einfrierLage(int an, RECT quelleDesk, const float ziel[4], RECT bildschirm, int quellB, int quellH, int ausB, int ausH, int dicke, int zeilen = 1, int ueberl = 0) {
	EinfrierLage m;
	if (!an) return m;
	RECT q{ std::max<LONG>(0, quelleDesk.left - bildschirm.left), std::max<LONG>(0, quelleDesk.top - bildschirm.top),
		std::min<LONG>(quellB, quelleDesk.right - bildschirm.left), std::min<LONG>(quellH, quelleDesk.bottom - bildschirm.top) };
	if (q.right <= q.left || q.bottom <= q.top || ausB <= 0 || ausH <= 0) return m;
	auto kl = [](float v, int g) { return std::max(0, std::min(g, int(std::floor(v * float(g) + 0.5f)))); };
	m.kl = kl(ziel[0], ausB); m.ko = kl(ziel[1], ausH); m.kr = kl(ziel[2], ausB); m.ku = kl(ziel[3], ausH);
	const int d = std::max(0, dicke);
	const int iw = m.kr - m.kl - 2 * d, ih = m.ku - m.ko - 2 * d;
	if (iw < 2 || ih < 2) return m;
	const float qb = float(q.right - q.left), qh = float(q.bottom - q.top);
	zeilen = std::max(1, std::min(8, zeilen));
	const int trenn = std::max(2, d);
	if (zeilen > 1 && (ih - (zeilen - 1) * trenn) / zeilen < 2) zeilen = 1;
	if (zeilen > 1) {
		const int bandH = (ih - (zeilen - 1) * trenn) / zeilen;
		const float ue = float(std::max(0, std::min(ueberl, einfrierUeberlGrenze(int(qb), zeilen))));
		const float stueckB = (qb + float(zeilen - 1) * ue) / float(zeilen);   // gleich breite Stücke, die sich um ue überlappen; das letzte endet genau am Quellende
		m.zoom = std::max(0.05f, std::min(64.0f, std::min(float(iw) / stueckB, float(bandH) / qh)));
		const int cw = std::max(1, std::min(iw, int(std::floor(stueckB * m.zoom + 0.5f)))), ch = std::max(1, std::min(bandH, int(std::floor(qh * m.zoom + 0.5f))));
		const int block = zeilen * ch + (zeilen - 1) * trenn;
		m.cl = m.kl + d + (iw - cw) / 2; m.co = m.ko + d + (ih - block) / 2; m.cr = m.cl + cw; m.cu = m.co + block;
		m.zeilen = zeilen; m.bandH = ch; m.trenn = trenn; m.stueckB = stueckB;
		m.schritt = stueckB - ue; m.ueberl = ue; m.ueberlPx = int(std::floor(ue * m.zoom + 0.5f)); if (m.ueberlPx > cw / 2) m.ueberlPx = cw / 2;
		m.quelle = q; m.zeigen = true;
		return m;
	}
	m.zoom = std::max(0.05f, std::min(64.0f, std::min(float(iw) / qb, float(ih) / qh)));
	const int cw = std::max(1, std::min(iw, int(std::floor(qb * m.zoom + 0.5f)))), ch = std::max(1, std::min(ih, int(std::floor(qh * m.zoom + 0.5f))));
	m.cl = m.kl + d + (iw - cw) / 2; m.co = m.ko + d + (ih - ch) / 2; m.cr = m.cl + cw; m.cu = m.co + ch;
	m.bandH = ch; m.stueckB = qb; m.schritt = qb;
	m.quelle = q; m.zeigen = true;
	return m;
}
// Hat sich in einem der Rechtecke (Quellbild-Pixel) etwas geändert? (live gezeigte Einfrieransichten: nur dann neu zeichnen). rand = Pixel Rand für Glättung.
bool aenderungInRechtecken(const std::vector<RECT>& aend, bool alles, const RECT* q, int n, int rand) {
	if (n <= 0) return false;
	if (alles) return true;
	for (const RECT& a : aend) for (int i = 0; i < n; i++)
		if (a.left < q[i].right + rand && a.right > q[i].left - rand && a.top < q[i].bottom + rand && a.bottom > q[i].top - rand) return true;
	return false;
}

// Farbanpassung neutral? (dann wird im Shader nichts gerechnet)
bool farbanpassungNeutral(float h, float k, float s) { return h == 0.0f && k == 1.0f && s == 1.0f; }

// ---------- Zoom-1-Ruhe (16.12.2026, Rückmeldung Johannes zu 0.2.27: "An, aber 1-fach" ruckelte - Maus verzögert, Fenster verschieben mit wenig Bildern) ----------
// Ursache: bei 1-fach lief alles wie bei 4-fach - Bildschirm-Erfassung jedes Bilds, Zeichnen des ganzen Bildschirms (Kachelweg) und Present in ein bildschirmgroßes
// Fenster über allem, dazu der eigene Zeiger statt des echten (immer ein Bild hinter der Maus). Zeigt die Lupe 1-fach nur das, was ohnehin auf dem Bildschirm steht,
// ruht sie jetzt: Fenster versteckt, keine Erfassung, kein Zeichnen, echter Windows-Zeiger. Fokus-Rahmen, Schreibmarke und Wort-Marke malt dann ein kleines
// durchklickbares Überlagerungsfenster ("Auflage", wie der Lokator). Alles, was das Bild selbst ändert (Filter, Farben, eigener Zeiger in anderer Farbe/Größe,
// Zeiger-Lokator/-Finder, Hinweis der Schicht, Lesezeile im Bild, Einfrierkästen, Übersicht, angedockt/Linse/Zeile ...), zeichnet weiter wie bisher.
struct RuheLage {
	float zoom = 1; int art = 0; bool uebersicht = false, eingefroren = false, einfrierKaesten = false;
	int filter = 0; bool farbeNeutral = true; float toenStaerke = 0; float zeigerGroesse = 1; bool zeigerFarbeStandard = true;
	int zlokArt = 0; bool finder = false, hinweis = false, lesezeileImBild = false, bildAnforderung = false, ohneErfassung = false, abgeschaltet = false;
};
bool zoom1Ruhe(const RuheLage& l) {
	if (l.abgeschaltet || l.ohneErfassung) return false;
	if (!(l.zoom <= 1.0f) || l.art != 0 || l.uebersicht || l.eingefroren || l.einfrierKaesten) return false;   // nur Vollbild 1-fach
	if (l.filter != LM_FILTER_NORMAL || !l.farbeNeutral || l.toenStaerke > 0.0f) return false;                   // das Bild würde sich ändern
	if (l.zeigerGroesse > 1.0f || !l.zeigerFarbeStandard || l.zlokArt != 0 || l.finder) return false;           // eigener Zeiger anders als der echte, Zeiger-Lokator/-Finder
	if (l.hinweis || l.lesezeileImBild || l.bildAnforderung) return false;                                       // Plakette/Lesezeile im Bild, Belegbild verlangt
	return true;
}

// Auflage: Fokus-Rahmen, Schreibmarke und Wort-Marke genau wie die Shader psRahmen/psMarke/psWort, aber auf dem Prozessor in ein Bild mit vormultipliziertem Alpha
// (für UpdateLayeredWindow). Koordinaten wie die Ausgabe bei 1-fach (Pixel des Bildschirms, Ursprung oben links); das Bild beginnt bei (x0, y0).
struct AuflageFormen {
	bool rahmen = false; int rahmenArt = 0; float rL = 0, rO = 0, rR = 0, rU = 0, rD = 0; uint32_t rFarbe = 0;
	bool marke = false; int markeArt = 0; float mL = 0, mO = 0, mR = 0, mU = 0, mD = 0; uint32_t mFarbe = 0;
	bool wort = false; int wortArt = 0; float wL = 0, wO = 0, wR = 0, wU = 0; uint32_t wFarbe = 0; float wDeck = 0;
	bool operator==(const AuflageFormen& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }
};
// Umgebendes Rechteck aller Formen (Ausgabe-Pixel, rechts/unten ausgeschlossen), auf 0..b x 0..h begrenzt; leer = nichts zu zeigen.
RECT auflageUmriss(const AuflageFormen& f, int b, int h) {
	float l = 1e9f, o = 1e9f, r = -1e9f, u = -1e9f;
	auto dazu = [&](float a, float bb, float c, float d) { l = std::fmin(l, a); o = std::fmin(o, bb); r = std::fmax(r, c); u = std::fmax(u, d); };
	if (f.rahmen) {
		if (f.rahmenArt == 1) dazu(f.rL, f.rO, f.rR, f.rU);
		else if (f.rahmenArt == 2) dazu(f.rL, f.rU, f.rR, f.rU + f.rD);
		else dazu(f.rL - f.rD, f.rO - f.rD, f.rR + f.rD, f.rU + f.rD);
	}
	if (f.marke) {
		if (f.markeArt == 1) dazu(f.mL, f.mO, f.mR, f.mU);
		else if (f.markeArt == 3) dazu(f.mL - f.mD, f.mO - f.mD, f.mR + f.mD, f.mU + f.mD);
		else { const float s = f.mD * 3.0f + 6.0f, hh = s * 0.7f, cx = 0.5f * (f.mL + f.mR); dazu(cx - hh - 2, f.mO - 2 - s, cx + hh + 2, f.mU + 2 + s); }
	}
	if (f.wort) {
		if (f.wortArt == 1) dazu(f.wL, f.wO, f.wR, f.wU);
		else if (f.wortArt == 2) dazu(f.wL, f.wU, f.wR, f.wU + WORT_DICKE);
		else dazu(f.wL - WORT_DICKE, f.wO - WORT_DICKE, f.wR + WORT_DICKE, f.wU + WORT_DICKE);
	}
	RECT e{ LONG(std::fmax(0.0f, std::floor(l))), LONG(std::fmax(0.0f, std::floor(o))), LONG(std::fmin(float(b), std::ceil(r))), LONG(std::fmin(float(h), std::ceil(u))) };
	if (e.right <= e.left || e.bottom <= e.top) e = RECT{ 0, 0, 0, 0 };
	return e;
}
// Malt die Formen in bild (bB x bH, BGRA vormultipliziert, vorher auf 0 gesetzt); Pixel (x, y) des Bilds = Ausgabe-Pixel (x0 + x, y0 + y).
// Deckung je Pixel wie im Shader (Pixelmitte = x + 0,5), Mischen "über" in der Reihenfolge Rahmen, Marke, Wort.
void auflageMalen(const AuflageFormen& f, uint32_t* bild, int bB, int bH, int x0, int y0) {
	auto ueber = [&](int x, int y, uint32_t farbe, float alpha) {   // vormultipliziert "über" das schon Gemalte
		if (alpha <= 0.0f || x < 0 || y < 0 || x >= bB || y >= bH) return;
		alpha = std::fmin(1.0f, alpha);
		uint32_t& p = bild[size_t(y) * size_t(bB) + size_t(x)];
		const float rest = 1.0f - alpha;
		const float a0 = float(p >> 24), r0 = float((p >> 16) & 0xFF), g0 = float((p >> 8) & 0xFF), b0 = float(p & 0xFF);
		const float a = alpha * 255.0f + a0 * rest;
		const float r = alpha * float((farbe >> 16) & 0xFF) + r0 * rest, g = alpha * float((farbe >> 8) & 0xFF) + g0 * rest, bb = alpha * float(farbe & 0xFF) + b0 * rest;
		auto k = [](float v) { return uint32_t(std::fmax(0.0f, std::fmin(255.0f, v + 0.5f))); };
		p = (k(a) << 24) | (k(r) << 16) | (k(g) << 8) | k(bb);
	};
	// Schleife über ein Rechteck der Ausgabe (auf das Bild begrenzt); fn(px, py) liefert die Deckung an der Pixelmitte
	auto flaeche = [&](float l, float o, float r, float u, uint32_t farbe, float deck, auto fn) {
		const int xa = std::max(0, int(std::floor(l)) - x0), xe = std::min(bB, int(std::ceil(r)) - x0), ya = std::max(0, int(std::floor(o)) - y0), ye = std::min(bH, int(std::ceil(u)) - y0);
		for (int y = ya; y < ye; y++) for (int x = xa; x < xe; x++) { const float c = fn(float(x0 + x) + 0.5f, float(y0 + y) + 0.5f); if (c > 0.0f) ueber(x, y, farbe, c * deck); }
	};
	if (f.rahmen) {
		const float L = f.rL, O = f.rO, R = f.rR, U = f.rU, d = f.rD;
		if (f.rahmenArt == 1) flaeche(L, O, R, U, f.rFarbe, RAHMEN_BLOCK_DECKKRAFT, [](float, float) { return 1.0f; });
		else if (f.rahmenArt == 2) flaeche(L, U, R, U + d, f.rFarbe, 1.0f, [](float, float) { return 1.0f; });
		else flaeche(L - d, O - d, R + d, U + d, f.rFarbe, 1.0f, [&](float px, float py) { return (px >= L && px < R && py >= O && py < U) ? 0.0f : 1.0f; });
	}
	if (f.marke) {
		const float L = f.mL, O = f.mO, R = f.mR, U = f.mU, d = f.mD;
		if (f.markeArt == 1) flaeche(L, O, R, U, f.mFarbe, 1.0f, [](float, float) { return 1.0f; });
		else if (f.markeArt == 3) flaeche(L - d, O - d, R + d, U + d, f.mFarbe, 1.0f, [&](float px, float py) { return (px >= L && px < R && py >= O && py < U) ? 0.0f : 1.0f; });
		else {
			const float cx = 0.5f * (L + R), s = d * 3.0f + 6.0f, hh = s * 0.7f;
			flaeche(cx - hh - 2, O - 2 - s, cx + hh + 2, U + 2 + s, f.mFarbe, 1.0f, [&](float px, float py) {
				const float yo = (py - (O - 1.0f - s)) / s, yu = ((U + 1.0f + s) - py) / s;
				auto sat = [](float v) { return std::fmax(0.0f, std::fmin(1.0f, v)); };
				const float co = (yo >= 0.0f && yo < 1.0f) ? sat(hh * (1.0f - yo) - std::fabs(px - cx) + 0.5f) : 0.0f;
				const float cu = (yu >= 0.0f && yu < 1.0f) ? sat(hh * (1.0f - yu) - std::fabs(px - cx) + 0.5f) : 0.0f;
				return std::fmax(co, cu);
			});
		}
	}
	if (f.wort) {
		const float L = f.wL, O = f.wO, R = f.wR, U = f.wU, t = WORT_DICKE;
		if (f.wortArt == 1) flaeche(L, O, R, U, f.wFarbe, f.wDeck, [](float, float) { return 1.0f; });
		else if (f.wortArt == 2) flaeche(L, U, R, U + t, f.wFarbe, f.wDeck, [](float, float) { return 1.0f; });
		else flaeche(L - t, O - t, R + t, U + t, f.wFarbe, f.wDeck, [&](float px, float py) { return (px >= L && px < R && py >= O && py < U) ? 0.0f : 1.0f; });
	}
}

// Sanftes Gleiten als reine Funktion: Position nach t Millisekunden von start nach ziel (Ease-out, kubisch).
// Genau start bei t<=0, genau ziel bei t>=dauer oder dauer<=0; dazwischen monoton.
float gleitPosition(float start, float ziel, double tMs, double dauerMs) {
	if (dauerMs <= 0 || tMs >= dauerMs) return ziel;
	if (tMs <= 0) return start;
	const double u = tMs / dauerMs, r = 1.0 - u;
	return float(start + (ziel - start) * (1.0 - r * r * r));
}

// Welche Position gilt in diesem Bild? Nur beim Folgen eines neuen Fokus (nicht beim ersten Bild, nicht bei der Maus) wird geglitten;
// die Maus-Verfolgung ist immer unmittelbar.
float sichtPosition(bool gleiten, float start, float ziel, double tMs, double dauerMs) {
	return gleiten ? gleitPosition(start, ziel, tMs, dauerMs) : ziel;
}

// ---------- Leerlauf: nur zeichnen, wenn sich etwas geändert hat ----------
// Jede lm_setze*-Funktion (und lm_speichereBild, lm_mausInDieAnsicht) erhöht diesen Zähler NACH dem Setzen des Werts.
// Der Zeichenfaden merkt sich den Stand beim letzten Zeichnen; ist er anders, wird sofort gezeichnet.
std::atomic<uint32_t> gSchmutz{0};

// Was sich seit dem letzten gezeichneten Bild getan hat. Jedes "ja" heißt: jetzt zeichnen.
struct ZeichenLage {
	bool neuAufgebaut = false;     // erstes Bild, Fenster/Ansicht/Bildschirm/Erfassung neu aufgebaut
	bool neuesBild = false;        // Desktop Duplication: neues Bild, Zeigerbewegung oder neue Zeigerform
	bool mausBewegt = false;       // Zeigerposition oder Sichtbarkeit anders als im letzten gezeichneten Bild
	bool ansichtBewegt = false;    // Ursprung/Zoom anders als im letzten gezeichneten Bild
	bool gleitenAktiv = false;     // sanftes Gleiten läuft noch
	bool einstellungGeaendert = false; // eine Setzer-Funktion hat etwas geändert (Schmutz-Zähler, Fokus, Ansicht, Ausnahmen)
	bool bildAnforderung = false;  // lm_speichereBild wartet
	bool wiederholungFaellig = false;  // Sicherheitsnetz: höchstens 1 s ohne Bild
	bool finderAktiv = false;      // Zeiger-Finder läuft (oder wurde im letzten Bild noch gezeichnet und muss verschwinden)
	bool zeigerLokatorBlendet = false; // Zeiger-Lokator (nur bei Bewegung) blendet gerade ein/aus: seine Sichtbarkeit ist anders als im letzten Bild
};
bool mussZeichnen(const ZeichenLage& l) {
	return l.neuAufgebaut || l.neuesBild || l.mausBewegt || l.ansichtBewegt || l.gleitenAktiv ||
		l.einstellungGeaendert || l.bildAnforderung || l.wiederholungFaellig || l.finderAktiv || l.zeigerLokatorBlendet;
}

// Liegt eine Bildschirm-Änderung im gezeigten Ausschnitt (Quellpixel ox/oy, Zoom z, Ausgabe ausB x ausH) plus Rand (so weit reichen Glättung, Vorstufen und
// Foto-Erkennung in die Nachbarschaft)? Nur dann muss neu gezeichnet werden - eine Animation weit weg vom Ausschnitt kostet sonst jedes Mal ein ganzes Bild.
bool aenderungImBlick(const std::vector<RECT>& r, bool alles, float ox, float oy, float z, int ausB, int ausH, int rand) {
	if (alles) return true;
	if (!(z > 0)) return true;
	const float x0 = ox - rand, y0 = oy - rand, x1 = ox + float(ausB) / z + rand, y1 = oy + float(ausH) / z + rand;
	for (const RECT& a : r) if (float(a.left) < x1 && float(a.right) > x0 && float(a.top) < y1 && float(a.bottom) > y0) return true;
	return false;
}

// ---------- Mehrere Bildschirme ----------
struct BildschirmInfo { int adapter; int ausgang; RECT rect; RECT echt{}; int schein = -1; };   // schein >= 0: Test-Schein-Bildschirm, ein Teil (rect) des echten Ausgangs (echt)

// Welcher Bildschirm gehört zum Punkt? Liegt der Punkt in einem Rechteck, dieses; sonst das nächstgelegene
// (Abstand zum Rechteck, Gleichstand: der frühere). -1 bei leerer Liste. Rechtecke wie Windows: rechts/unten ausgeschlossen.
int waehleBildschirm(const RECT* r, int n, int x, int y) {
	int beste = -1; long long besterAbstand = 0;
	for (int i = 0; i < n; i++) {
		const long long dx = std::max<long long>({ 0, (long long)r[i].left - x, (long long)x - (r[i].right - 1) });
		const long long dy = std::max<long long>({ 0, (long long)r[i].top - y, (long long)y - (r[i].bottom - 1) });
		const long long d = dx * dx + dy * dy;
		if (beste < 0 || d < besterAbstand) { beste = i; besterAbstand = d; }
	}
	return beste;
}

// ---------- Test-Simulation mehrerer Bildschirme auf EINEM echten Bildschirm ----------
// Umgebungsvariable FREIELUPE_TEST_BILDSCHIRME teilt den Hauptbildschirm (den Ausgang, der den Punkt (0,0) enthält) in Schein-Bildschirme:
//   "N"                    N (2 bis 8) gleich breite Spalten nebeneinander      "Nh"  N Zeilen übereinander
//   "l,t,r,b;l,t,r,b;..."  Rechtecke, Koordinaten RELATIV zur linken oberen Ecke des echten Ausgangs (bis 8, je mindestens 16x16, innerhalb des Ausgangs)
// Ungültiger Text = keine Simulation. Die Schein-Bildschirme haben echte Desktop-Koordinaten (Ausgang-Ursprung + Rechteck), die Maus ist die echte.
const int SCHEIN_MIN = 16, SCHEIN_MAX = 8;
bool scheinParsen(const std::string& t, RECT echt, std::vector<RECT>& aus) {
	aus.clear();
	const long long B = (long long)echt.right - echt.left, H = (long long)echt.bottom - echt.top;
	if (t.empty() || B <= 0 || H <= 0) return false;
	std::string u; for (char c : t) if (c != ' ') u += c;
	size_t i = 0; long long n = 0;
	while (i < u.size() && u[i] >= '0' && u[i] <= '9' && n < 1000) n = n * 10 + (u[i++] - '0');
	if (i > 0 && (i == u.size() || (i + 1 == u.size() && (u[i] == 'h' || u[i] == 'H')))) {
		if (n < 2 || n > SCHEIN_MAX) return false;
		const bool zeilen = i < u.size();
		for (long long k = 0; k < n; k++) {
			if (!zeilen) aus.push_back(RECT{ echt.left + int(B * k / n), echt.top, echt.left + int(B * (k + 1) / n), echt.bottom });
			else aus.push_back(RECT{ echt.left, echt.top + int(H * k / n), echt.right, echt.top + int(H * (k + 1) / n) });
		}
	} else {
		size_t pos = 0;
		for (;;) {
			size_t ende = u.find(';', pos); if (ende == std::string::npos) ende = u.size();
			const std::string teil = u.substr(pos, ende - pos);
			int l = 0, o = 0, r = 0, b = 0, verbraucht = 0;
			if (teil.empty() || sscanf(teil.c_str(), "%d,%d,%d,%d%n", &l, &o, &r, &b, &verbraucht) != 4 || verbraucht != int(teil.size())) { aus.clear(); return false; }
			if (l < 0 || o < 0 || r > B || b > H || r - l < SCHEIN_MIN || b - o < SCHEIN_MIN) { aus.clear(); return false; }
			aus.push_back(RECT{ echt.left + l, echt.top + o, echt.left + r, echt.top + b });
			if (int(aus.size()) > SCHEIN_MAX) { aus.clear(); return false; }
			if (ende >= u.size()) break;
			pos = ende + 1;
		}
	}
	for (const RECT& r : aus) if (r.right - r.left < SCHEIN_MIN || r.bottom - r.top < SCHEIN_MIN) { aus.clear(); return false; }
	return !aus.empty();
}
std::string scheinText() {
	char b[512]; const DWORD n = GetEnvironmentVariableA("FREIELUPE_TEST_BILDSCHIRME", b, sizeof b);
	return (n > 0 && n < sizeof b) ? std::string(b, n) : std::string();
}
// Ersetzt den Hauptbildschirm der Liste durch die Schein-Bildschirme (an derselben Stelle der Reihenfolge).
void scheinAnwenden(std::vector<BildschirmInfo>& liste, const std::string& text) {
	if (liste.empty()) return;
	size_t haupt = 0; for (size_t i = 0; i < liste.size(); i++) if (PtInRect(&liste[i].rect, POINT{ 0, 0 })) { haupt = i; break; }
	std::vector<RECT> teile;
	if (!scheinParsen(text, liste[haupt].rect, teile)) return;
	const BildschirmInfo alt = liste[haupt];
	std::vector<BildschirmInfo> neu;
	for (size_t i = 0; i < liste.size(); i++) {
		if (i != haupt) { neu.push_back(liste[i]); continue; }
		for (size_t k = 0; k < teile.size(); k++) { BildschirmInfo b{ alt.adapter, alt.ausgang, teile[k] }; b.echt = alt.rect; b.schein = int(k); neu.push_back(b); }
	}
	liste = neu;
}
// Der Teil des Erfassungsbilds (Texturgröße = echter Ausgang) für einen Schein-Bildschirm; false, wenn er nicht ganz im Ausgang liegt.
bool scheinBox(RECT echt, RECT bs, D3D11_BOX& box) {
	if (bs.left < echt.left || bs.top < echt.top || bs.right > echt.right || bs.bottom > echt.bottom || bs.right <= bs.left || bs.bottom <= bs.top) return false;
	box = D3D11_BOX{ UINT(bs.left - echt.left), UINT(bs.top - echt.top), 0, UINT(bs.right - echt.left), UINT(bs.bottom - echt.top), 1 };
	return true;
}
// Änderungs-Rechtecke der Erfassung (Koordinaten des Ausgangs) auf einen Schein-Bildschirm (vx/vy = Versatz im Ausgang, B x H groß): verschieben, beschneiden, leere weglassen.
void aenderungenAnScheinAnpassen(std::vector<RECT>& r, int vx, int vy, int B, int H) {
	size_t o = 0;
	for (RECT a : r) {
		a.left = std::max<int>(0, a.left - vx); a.right = std::min<int>(B, a.right - vx);
		a.top = std::max<int>(0, a.top - vy); a.bottom = std::min<int>(H, a.bottom - vy);
		if (a.right > a.left && a.bottom > a.top) r[o++] = a;
	}
	r.resize(o);
}
std::atomic<int> gBsDpi{ 96 }, gDickenNachDpi{ 0 };   // DPI des Bildschirms der Lupe (bei jedem Aufbau neu); Dicken nach DPI rechnen?
// DPI eines Bildschirms (Rechteck in Desktop-Pixeln); 0, wenn nicht bestimmbar. shcore dynamisch geladen (Windows 8.1+).
int dpiVonBildschirm(RECT r) {
	typedef HRESULT(WINAPI* GetDpiForMonitorFn)(HMONITOR, int, UINT*, UINT*);
	static GetDpiForMonitorFn fn = [] { HMODULE m = LoadLibraryW(L"shcore.dll"); return m ? (GetDpiForMonitorFn)GetProcAddress(m, "GetDpiForMonitor") : nullptr; }();
	if (!fn) return 0;
	HMONITOR hm = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
	UINT dx = 0, dy = 0;
	return (hm && SUCCEEDED(fn(hm, 0, &dx, &dy)) && dx > 0) ? int(dx) : 0;
}
// ---------- Lupen-Bereich (16.11.2026, "Apps-Seite"): die Lupe arbeitet nur in einem Teil eines echten Bildschirms ----------
// lm_setzeLupenBereich: der Ausgang, der das Rechteck ganz enthält, wird in der Liste durch genau dieses Rechteck ersetzt (wie ein Schein-Bildschirm):
// Lupenfenster, Erfassung, Maus- und Fokus-Grenzen gelten nur dort. Daneben (die Apps-Seite) bleibt der Bildschirm unvergrößert und bedienbar.
// Leeres Rechteck = aus. Hat Vorrang vor FREIELUPE_TEST_BILDSCHIRME.
std::mutex gBereichSperre; RECT gBereich{ 0, 0, 0, 0 }; std::atomic<uint32_t> gBereichZaehler{ 0 };
// Ersetzt den Ausgang, der `bereich` ganz enthält, durch den Bereich (schein = 0). false (Liste unverändert), wenn kein Ausgang ihn ganz enthält
// oder er kleiner als SCHEIN_MIN ist.
bool bereichAnwenden(std::vector<BildschirmInfo>& liste, RECT bereich) {
	if (bereich.right - bereich.left < SCHEIN_MIN || bereich.bottom - bereich.top < SCHEIN_MIN) return false;
	for (BildschirmInfo& b : liste) {
		if (b.schein >= 0) continue;
		if (bereich.left >= b.rect.left && bereich.top >= b.rect.top && bereich.right <= b.rect.right && bereich.bottom <= b.rect.bottom) {
			b.echt = b.rect; b.rect = bereich; b.schein = 0;
			return true;
		}
	}
	return false;
}
// ---------- Nur ein Bildschirm vergrößern (14.12.2026) ----------
// lm_setzeNurBildschirm: die Lupe arbeitet NUR auf dem Bildschirm, dessen Rechteck das ist (Desktop-Pixel, auch ein Schein-Bildschirm der Test-Simulation).
// Alle anderen Bildschirme fallen aus der Liste: das Lupenfenster wechselt nie dorthin, verdeckt sie nie, und Maus oder Fokus dort halten die Lupe an
// (nurAussen). Passt kein Eintrag der Liste hinein (Bildschirm abgesteckt, Anordnung geändert), gilt wie "alle", bis das Add-on ein neues Rechteck meldet.
// Leeres Rechteck = aus. Ein Lupen-Bereich (Apps-Seite) innerhalb des Bildschirms bleibt möglich.
std::mutex gNurSperre; RECT gNur{ 0, 0, 0, 0 };
bool nurGesetzt(const RECT& r) { return r.right > r.left && r.bottom > r.top; }
// Behält nur die Einträge, die ganz im Rechteck liegen. false (Liste unverändert), wenn das Rechteck leer ist oder kein Eintrag hineinpasst.
bool nurAnwenden(std::vector<BildschirmInfo>& liste, RECT nur) {
	if (!nurGesetzt(nur)) return false;
	std::vector<BildschirmInfo> neu;
	for (const BildschirmInfo& b : liste)
		if (b.rect.left >= nur.left && b.rect.top >= nur.top && b.rect.right <= nur.right && b.rect.bottom <= nur.bottom) neu.push_back(b);
	if (neu.empty()) return false;
	liste = neu;
	return true;
}

// Stand für lm_holeBildschirm (von der Maschine bei jedem Aufbau gesetzt)
std::atomic<int> gBsNr{ -1 }, gBsSchein{ -1 }, gBsL{ 0 }, gBsO{ 0 }, gBsR{ 0 }, gBsU{ 0 }, gBsWechsel{ 0 }, gBsWechselFehler{ 0 }, gBsGueltig{ 0 };

// Alle am Desktop angeschlossenen Ausgänge über alle Adapter, in DXGI-Reihenfolge (Adapter 0, Ausgang 0 = Hauptbildschirm zuerst).
std::vector<BildschirmInfo> bildschirmeAufzaehlen() {
	std::vector<BildschirmInfo> liste;
	IDXGIFactory1* fab = nullptr;
	if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fab))) return liste;
	IDXGIAdapter1* ad = nullptr;
	for (UINT a = 0; fab->EnumAdapters1(a, &ad) != DXGI_ERROR_NOT_FOUND; a++) {
		IDXGIOutput* au = nullptr;
		for (UINT o = 0; ad->EnumOutputs(o, &au) != DXGI_ERROR_NOT_FOUND; o++) {
			DXGI_OUTPUT_DESC od{};
			if (SUCCEEDED(au->GetDesc(&od)) && od.AttachedToDesktop) liste.push_back({ int(a), int(o), od.DesktopCoordinates });
			au->Release();
		}
		ad->Release();
	}
	fab->Release();
	if (!liste.empty()) {
		RECT bereich; { std::lock_guard<std::mutex> g(gBereichSperre); bereich = gBereich; }
		if (!bereichAnwenden(liste, bereich)) { const std::string t = scheinText(); if (!t.empty()) scheinAnwenden(liste, t); }
		RECT nur; { std::lock_guard<std::mutex> g(gNurSperre); nur = gNur; }
		nurAnwenden(liste, nur);
	}
	return liste;
}

// "Habe ich diese Mausbewegung selbst ausgelöst?" Die Maschine merkt sich das Ziel ihres SetCursorPos;
// die nächste beobachtete Mausänderung ist eigen, wenn sie genau dort liegt. Jede Änderung verbraucht die Marke,
// eine andere Position (der Benutzer hat die Maus bewegt) löscht sie also - dann gilt die Bewegung als Benutzer-Bewegung.
struct EigeneMausbewegung {
	bool offen = false; POINT ziel{};
	void merke(POINT p) { offen = true; ziel = p; }
	bool istEigen(POINT neu) { const bool ja = offen && neu.x == ziel.x && neu.y == ziel.y; offen = false; return ja; }
};


// ---------- Ausnahmen und angedockte Ansicht: reine Funktionen ----------
const float ANTEIL_MIN = 0.2f, ANTEIL_MAX = 0.8f;

int begrenzeArt(int art) { return (art >= 0 && art <= 6) ? art : 0; }   // 5 = Lupenfenster (Linse), 6 = Zeilenlupe (Etappe B)
float begrenzeAnteil(float a) { return std::fmax(ANTEIL_MIN, std::fmin(ANTEIL_MAX, a)); }

// Streifen der Lupe (Desktop-Koordinaten) aus Bildschirm, Art (0 voll, 1 links, 2 rechts, 3 oben, 4 unten) und Anteil.
// Gleiche Rundung für alle Seiten; der Streifen liegt immer vollständig im Bildschirm und ist nie leer.
RECT streifenRect(RECT bs, int art, float anteil) {
	art = begrenzeArt(art);
	const int b = bs.right - bs.left, h = bs.bottom - bs.top;
	const float a = begrenzeAnteil(anteil);
	switch (art) {
	case 1: return { bs.left, bs.top, bs.left + std::max(1, int(b * a + 0.5f)), bs.bottom };
	case 2: return { bs.right - std::max(1, int(b * a + 0.5f)), bs.top, bs.right, bs.bottom };
	case 3: return { bs.left, bs.top, bs.right, bs.top + std::max(1, int(h * a + 0.5f)) };
	case 4: return { bs.left, bs.bottom - std::max(1, int(h * a + 0.5f)), bs.right, bs.bottom };
	}
	return bs;
}

// Nach ABM_QUERYPOS hat der Explorer das Rechteck eventuell verkleinert (andere AppBars, Taskleiste). Wie in der
// Windows-Anleitung: nur die Breite/Höhe an der Innenkante wieder auf den Wunsch setzen.
RECT appBarPassend(RECT rc, int art, int wunschB, int wunschH) {
	switch (art) {
	case 1: rc.right = rc.left + wunschB; break;
	case 2: rc.left = rc.right - wunschB; break;
	case 3: rc.bottom = rc.top + wunschH; break;
	case 4: rc.top = rc.bottom - wunschH; break;
	}
	return rc;
}
UINT appBarKante(int art) { return art == 1 ? ABE_LEFT : art == 2 ? ABE_RIGHT : art == 3 ? ABE_TOP : ABE_BOTTOM; }

bool leer(const RECT& r) { return r.right <= r.left || r.bottom <= r.top; }

// Liegt der Punkt in einer der Ausnahmen? (rechts/unten ausgeschlossen)
bool punktInAusnahme(const RECT* r, int n, POINT p) {
	for (int i = 0; i < n; i++) if (p.x >= r[i].left && p.x < r[i].right && p.y >= r[i].top && p.y < r[i].bottom) return true;
	return false;
}

// Rechtecke aus der C-Schnittstelle übernehmen: leere und unsinnige fallen weg, höchstens 16.
std::vector<RECT> ausnahmenUebernehmen(const int32_t* v, int anzahl) {
	std::vector<RECT> aus;
	if (!v) return aus;
	for (int i = 0; i < anzahl && i < MAX_AUSNAHMEN; i++) {
		const RECT r{ v[i * 4], v[i * 4 + 1], v[i * 4 + 2], v[i * 4 + 3] };
		if (!leer(r)) aus.push_back(r);
	}
	return aus;
}

// Ausnahmen (Desktop) -> Koordinaten des Quellbildes des Bildschirms (Ursprung links oben), nur die, die den Bildschirm berühren.
std::vector<RECT> ausnahmenInQuelle(const std::vector<RECT>& ausn, RECT bs) {
	std::vector<RECT> aus;
	for (const RECT& r : ausn) {
		RECT s{ r.left - bs.left, r.top - bs.top, r.right - bs.left, r.bottom - bs.top };
		RECT q{ 0, 0, bs.right - bs.left, bs.bottom - bs.top }, c;
		if (IntersectRect(&c, &s, &q)) aus.push_back(s); // unbeschnitten: der Shader prüft den Punkt, so bleiben Kanten genau
	}
	return aus;
}

// Fenster-Region: das Fenster (Desktop-Koordinaten) minus die Ausnahmen (Löcher). Das Ergebnis ist relativ zur linken oberen
// Ecke des Fensters; Rechtecke werden auf das Fenster beschnitten, Überlappungen und Außenliegende sind harmlos.
// Der Aufrufer besitzt die Region (oder übergibt sie an SetWindowRgn). Kann auch leer sein (alles ein Loch).
HRGN regionMitLoechern(RECT fenster, const RECT* ausn, int n) {
	const int b = fenster.right - fenster.left, h = fenster.bottom - fenster.top;
	HRGN region = CreateRectRgn(0, 0, std::max(b, 0), std::max(h, 0));
	if (!region) return nullptr;
	for (int i = 0; i < n; i++) {
		RECT c;
		if (!IntersectRect(&c, &fenster, &ausn[i])) continue;
		HRGN loch = CreateRectRgn(c.left - fenster.left, c.top - fenster.top, c.right - fenster.left, c.bottom - fenster.top);
		if (loch) { CombineRgn(region, region, loch, RGN_DIFF); DeleteObject(loch); }
	}
	return region;
}

// Wohin zeigt die Ansicht? Liefert die linke obere Ecke des sichtbaren Quell-Ausschnitts (Quell-Pixel des Bildschirms).
// Vollbild (angedockt = false, Ausgabe = Bildschirm): ohne Fokus bleibt der Punkt unter der Maus an seiner echten Stelle
// (ursprung = maus * (1 - 1/z)), mit Fokus liegt der Fokus-Punkt in der Mitte.
// Angedockt: Ausgabe (ausB x ausH) liegt woanders - die Ansicht ist immer um Maus bzw. Fokus-Punkt zentriert.
// In beiden Fällen auf das Quellbild begrenzt.
// versX/versY (nur Vollbild ohne Fokus): das Fenster beginnt nicht an der Bildschirmecke, sondern um so viele Pixel versetzt (Lesezeilen-Leiste oben/links);
// der Punkt unter der Maus bleibt an seiner echten Stelle: ursprung = maus * (1 - 1/z) + versatz / z. Ohne Versatz wie bisher.
void sichtUrsprung(bool angedockt, bool folgeFokus, float px, float py, float quellB, float quellH, float ausB, float ausH, float z, float& ox, float& oy, float versX = 0.0f, float versY = 0.0f) {
	const float sichtB = ausB / z, sichtH = ausH / z;
	if (folgeFokus || angedockt) { ox = px - sichtB / 2; oy = py - sichtH / 2; }
	else { ox = px * (1.0f - 1.0f / z) + versX / z; oy = py * (1.0f - 1.0f / z) + versY / z; }
	ox = std::fmax(0.0f, std::fmin(ox, quellB - sichtB));
	oy = std::fmax(0.0f, std::fmin(oy, quellH - sichtH));
}

// Vollbild, die Lupe folgt der Maus (nicht dem Fokus). modus 0 zentriert: der Zeiger steht in der Mitte, am Bildschirmrand begrenzt - den Rand sieht man,
// sobald der Zeiger eine halbe Sicht davor ist (wie Windows-Lupe "zentriert" und ZoomText; Rückmeldung 28.10.: beim alten Stand erst, wenn der Zeiger
// ganz am Rand war). 1 proportional (alter Stand, sichtUrsprung). 2 am Rand: die Ansicht bleibt stehen, bis der Zeiger näher als rand * Sicht an ihren
// Rand kommt, dann schiebt sie gerade so weit nach (altX/altY = heutige Ansicht).
void mausSicht(int modus, float rand, float altX, float altY, float px, float py, float quellB, float quellH, float ausB, float ausH, float z,
	float& ox, float& oy, float versX = 0.0f, float versY = 0.0f) {
	if (modus == 1) { sichtUrsprung(false, false, px, py, quellB, quellH, ausB, ausH, z, ox, oy, versX, versY); return; }
	const float sichtB = ausB / z, sichtH = ausH / z;
	if (modus == 2) {
		const float rx = std::fmin(sichtB * rand, sichtB / 2), ry = std::fmin(sichtH * rand, sichtH / 2);
		ox = std::fmin(std::fmax(altX, px + rx - sichtB), px - rx);
		oy = std::fmin(std::fmax(altY, py + ry - sichtH), py - ry);
	} else { ox = px - sichtB / 2; oy = py - sichtH / 2; }
	ox = std::fmax(0.0f, std::fmin(ox, quellB - sichtB));
	oy = std::fmax(0.0f, std::fmin(oy, quellH - sichtH));
}

// Hat der Benutzer die Maus seit der Fokus-Übernahme (anker) wirklich bewegt? Ein Zittern bis zur Schwelle (Tisch, Touchpad) lässt die Lupe beim Fokus
// (vorher genügte 1 Pixel, und der Fokus "ging nicht mit").
bool mausWeitBewegt(POINT anker, POINT jetzt, int schwelle) { return std::abs(jetzt.x - anker.x) > schwelle || std::abs(jetzt.y - anker.y) > schwelle; }

// ---------- Etappe B: Lupenfenster (Linse), Zeilenlupe, Übersicht, Mausrad: reine Funktionen ----------
bool artAngedockt(int art) { return art >= 1 && art <= 4; }     // AppBar-Streifen
bool artSchwebend(int art) { return art == 5 || art == 6; }     // Linse/Zeile: Fenster wandert mit der Maus, keine AppBar

// Anteil je Art: angedockt 20 bis 80 %, Linse 10 bis 80 % (Breite und Höhe), Zeile 5 bis 80 % (Höhe).
float begrenzeAnteilArt(int art, float a) {
	const float mn = art == 5 ? 0.10f : art == 6 ? 0.05f : ANTEIL_MIN;
	return std::fmax(mn, std::fmin(ANTEIL_MAX, a));
}

// ---------- Bildschirmteilung: reine Hilfsfunktionen (ohne Fenster prüfbar) ----------
// Rest = alles, was der Streifen der Lupe (Art 1 links, 2 rechts, 3 oben, 4 unten) vom Bildschirm übrig lässt (rechts/unten ausgeschlossen).
// Bei Art ausserhalb 1..4 ein leeres Rechteck.
RECT restRect(int art, RECT bs, RECT st) {
	switch (art) {
	case 1: return { st.right, bs.top, bs.right, bs.bottom };
	case 2: return { bs.left, bs.top, st.left, bs.bottom };
	case 3: return { bs.left, st.bottom, bs.right, bs.bottom };
	case 4: return { bs.left, bs.top, bs.right, st.top };
	}
	return { bs.left, bs.top, bs.left, bs.top };
}
// Griff: Streifen an der Innenkante des Streifens (zur Rest-Seite hin), Dicke begrenzt auf die Streifenbreite/-höhe, ganze Länge. Liegt immer im Streifen.
RECT griffRect(int art, RECT st, int dicke) {
	const int sb = std::max<int>(1, st.right - st.left), sh = std::max<int>(1, st.bottom - st.top);
	const int d = std::max(1, dicke);
	switch (art) {
	case 1: { const int e = std::min(d, sb); return { st.right - e, st.top, st.right, st.bottom }; }
	case 2: { const int e = std::min(d, sb); return { st.left, st.top, st.left + e, st.bottom }; }
	case 3: { const int e = std::min(d, sh); return { st.left, st.bottom - e, st.right, st.bottom }; }
	case 4: { const int e = std::min(d, sh); return { st.left, st.top, st.right, st.top + e }; }
	}
	return { st.left, st.top, st.left, st.top };
}
// Anteil der Lupe in Promille (200..800, immer ganze Prozent) für eine Trennlinie an der Stelle p (Desktop-Pixel). Seite 1 und 2 sowie 3 und 4 spiegelbildlich.
int anteilAusMaus(int art, RECT bs, POINT p) {
	const double b = bs.right - bs.left, h = bs.bottom - bs.top;
	double num, laenge;
	switch (art) {
	case 1: num = p.x - bs.left; laenge = b; break;
	case 2: num = bs.right - p.x; laenge = b; break;
	case 3: num = p.y - bs.top; laenge = h; break;
	case 4: num = bs.bottom - p.y; laenge = h; break;
	default: return 500;
	}
	if (laenge <= 0) return 500;
	const int pct = std::max(20, std::min(80, int(std::floor(100.0 * num / laenge + 0.5))));
	return pct * 10;
}
// Dicke des Griffs: 5 mm bei der gegebenen DPI, mindestens 10 Pixel.
int griffDickePx(int dpi) { return std::max(10, int(5.0 * std::max(dpi, 48) / 25.4 + 0.5)); }

// ---------- Lesezeilen-Leiste: echte AppBar am Bildschirmrand (reine Hilfsfunktionen, ohne Fenster prüfbar) ----------
// Die Lesezeile belegt in Vollbild (Art 0) und angedockt (1 bis 4) eine eigene Leiste unten (Kante 0) oder oben (Kante 1); Windows schiebt maximierte
// Fenster (und eine nicht versteckte Taskleiste) selbst um den Platz. Das Lupenfenster schrumpft auf den Rest (Nutzfläche). Bei Linse/Zeile (5, 6) bleibt die alte Überlagerung.
const int LEISTE_MIN_PX = 24;
bool leisteArtGilt(int art) { return art == 0 || artAngedockt(art); }
// Nur neben dem echten Bildschirm (angedockt, Teilung) muss die Leiste Platz bei Windows anmelden; im Vollbild liegt sie über der Taskleiste (siehe "Lesezeilen-Leiste").
bool leisteBrauchtAppBar(int art) { return artAngedockt(art); }
// Kanten verschieden erzwingen: Teilung unten (4) -> Leiste oben, Teilung oben (3) -> Leiste unten (zwei AppBars an derselben Kante würden sich um den Platz streiten
// und die Teilung säße an der Kante, die der Nutzer für die Leiste gewählt hat). Links/rechts und Vollbild: die Wahl gilt.
int leisteKanteWirksam(int wunsch, int art) {
	const int k = wunsch == 1 ? 1 : 0;
	if (art == 4 && k == 0) return 1;
	if (art == 3 && k == 1) return 0;
	return k;
}
// Höhe der Leiste in Pixeln: Anteil (5 bis 50 %) der Bildschirmhöhe, mindestens 24 Pixel, höchstens die halbe Bildschirmhöhe.
int leisteHoehePx(float anteil, int bildH) {
	const int h = int(std::floor(std::fmax(0.05f, std::fmin(0.5f, anteil)) * float(std::max(bildH, 1)) + 0.5f));
	return std::max(1, std::min(std::max(LEISTE_MIN_PX, h), std::max(1, bildH / 2)));
}
// Die Leiste am Rand des Bildschirms (Wunsch, bevor der Explorer sie anpasst).
RECT leisteWunschRect(RECT bs, int kante, int hoehe) {
	const int h = std::max(1, std::min<int>(hoehe, bs.bottom - bs.top));
	return kante == 1 ? RECT{ bs.left, bs.top, bs.right, bs.top + h } : RECT{ bs.left, bs.bottom - h, bs.right, bs.bottom };
}
// Nach ABM_QUERYPOS: Höhe an der Innenkante wieder auf den Wunsch (wie appBarPassend für oben/unten).
RECT leisteAngepasst(RECT rc, int kante, int hoehe) { return appBarPassend(rc, kante == 1 ? 3 : 4, 0, hoehe); }
// Nutzfläche = Bildschirm ohne die Leiste (nur an ihrer Kante; was dahinter liegt, z. B. eine Taskleiste unter einer unteren Leiste, gehört nicht dazu).
RECT leisteNutzRect(RECT bs, RECT leiste, int kante) {
	RECT n = bs;
	if (kante == 1) n.top = std::max<LONG>(bs.top, std::min<LONG>(leiste.bottom, bs.bottom));
	else n.bottom = std::min<LONG>(bs.bottom, std::max<LONG>(leiste.top, bs.top));
	if (n.bottom <= n.top) return bs;   // unsinnig (Leiste frisst alles): lieber keine Nutzfläche abziehen
	return n;
}

// ---------- Lokator: reine Hilfsfunktionen (ohne Fenster prüfbar) ----------
// Was der Lokator zeigt: sicht = Ausschnitt, begrenzt auf den Rest (die unvergrößerte Fläche); fenster = Rechteck des Lokator-Fensters;
// flaechen = die zu füllenden Rechtecke (Desktop-Pixel, alle innerhalb des Fensters und des Rests). zeigen = false: nichts zeigen (liegt der
// Ausschnitt ganz im Streifen, ist die Art ungültig oder der Rest leer).
// art 1 Rahmen (4 Balken um einen hohlen Kern; ist der Bereich nicht größer als zwei Balken, wird er ganz gefüllt), 2 Block (ganzes Rechteck),
// 3 Kreuz (waagerechte und senkrechte Linie über den ganzen Rest durch die Mitte des sichtbaren Bereichs).
struct LokatorForm { bool zeigen = false; RECT sicht{}, fenster{}; std::vector<RECT> flaechen; };
LokatorForm lokatorForm(int art, RECT ausschnitt, RECT rest, int dicke) {
	LokatorForm f;
	if (art < 1 || art > 3 || IsRectEmpty(&rest) || IsRectEmpty(&ausschnitt)) return f;
	RECT s{};
	if (!IntersectRect(&s, &ausschnitt, &rest) || IsRectEmpty(&s)) return f;
	const int d = std::max(1, dicke);
	f.zeigen = true; f.sicht = s;
	if (art == 3) {
		f.fenster = rest;
		const int cx = s.left + (s.right - s.left) / 2, cy = s.top + (s.bottom - s.top) / 2;
		const int x0 = cx - d / 2, y0 = cy - d / 2;
		RECT w{ rest.left, y0, rest.right, y0 + d }, v{ x0, rest.top, x0 + d, rest.bottom }, k{};
		if (IntersectRect(&k, &w, &rest)) f.flaechen.push_back(k);
		if (IntersectRect(&k, &v, &rest)) f.flaechen.push_back(k);
		return f;
	}
	f.fenster = s;
	const int b = s.right - s.left, h = s.bottom - s.top;
	if (art == 2 || b <= 2 * d || h <= 2 * d) { f.flaechen.push_back(s); return f; }
	f.flaechen.push_back({ s.left, s.top, s.right, s.top + d });
	f.flaechen.push_back({ s.left, s.bottom - d, s.right, s.bottom });
	f.flaechen.push_back({ s.left, s.top + d, s.left + d, s.bottom - d });
	f.flaechen.push_back({ s.right - d, s.top + d, s.right, s.bottom - d });
	return f;
}
// Automatische Linienstärke: etwa 1 mm bei der gegebenen DPI, mindestens 3 Pixel.
int lokatorDickeAuto(int dpi) { return std::max(3, int(std::max(dpi, 48) / 25.4 + 0.5)); }
// Blinken: ist die Phase "an"? blinkMs 0 = immer an.
bool lokatorPhaseAn(int blinkMs, ULONGLONG tick) { return blinkMs <= 0 || ((tick / ULONGLONG(blinkMs)) & 1) == 0; }

// Lage von Linse (art 5: anteil x Bildschirm in Breite UND Höhe, also Seitenverhältnis wie der Bildschirm) bzw. Zeile (art 6: volle Breite,
// Höhe anteil) um den Punkt (px, py) in Bildschirm-Pixeln (Ursprung links oben im Bildschirm). Das Rechteck ist um den Punkt zentriert, wird aber
// ganz in den Bildschirm geschoben (Größe bleibt gleich) und ist nie leer.
RECT linsenRect(int art, float anteil, int bildB, int bildH, float px, float py) {
	const float a = begrenzeAnteilArt(art, anteil);
	const int b = art == 6 ? bildB : std::max(1, std::min(bildB, int(bildB * a + 0.5f)));
	const int h = std::max(1, std::min(bildH, int(bildH * a + 0.5f)));
	const int l = std::max(0, std::min(bildB - b, int(std::floor(px - b / 2.0f + 0.5f))));
	const int o = std::max(0, std::min(bildH - h, int(std::floor(py - h / 2.0f + 0.5f))));
	return { l, o, l + b, o + h };
}

// Quell-Ausschnitt (linke obere Ecke) der Linse/Zeile: der Punkt unter der Maus liegt in der Linse an derselben Stelle wie auf dem Bildschirm
// (wie ZoomText "Lens": man vergrößert "an Ort und Stelle"). Linse an der Bildschirmmitte: der Punkt liegt in ihrer Mitte; am Rand rückt er
// zum Rand der Linse. Auf das Quellbild begrenzt (das passiert nur, wenn der Punkt außerhalb der Linse liegt, z. B. beim Fokus-Punkt).
void linsenSicht(float px, float py, float linseL, float linseO, float quellB, float quellH, float ausB, float ausH, float z, float& ox, float& oy) {
	ox = px - (px - linseL) / z;
	oy = py - (py - linseO) / z;
	ox = std::fmax(0.0f, std::fmin(ox, quellB - ausB / z));
	oy = std::fmax(0.0f, std::fmin(oy, quellH - ausH / z));
}

// Übersicht: der ganze Bildschirm (quellB x quellH) in die Ausgabe (ausB x ausH): 1-fach, wenn er hineinpasst (Vollbild), sonst verkleinert
// (Seitenverhältnis bleibt, Ursprung links oben).
float uebersichtMassstab(float quellB, float quellH, float ausB, float ausH) {
	return std::fmin(1.0f, std::fmin(ausB / quellB, ausH / quellH));
}

// Rahmen der Übersicht: der Ausschnitt, den die Lupe bei Zoom z zeigen würde (Ausgabe lupeB x lupeH, Quell-Ausschnitt um den Punkt (px, py) zentriert und
// auf den Bildschirm begrenzt), als Rechteck in Ausgabe-Pixeln der Übersicht (Maßstab m) auf ganze Pixel gerundet. (vx, vy) = linke obere Ecke des Ausschnitts
// in Quell-Pixeln - dorthin springt die Lupe beim Verlassen der Übersicht.
struct UebersichtRahmen { float l, o, r, u, vx, vy; };
UebersichtRahmen uebersichtRahmen(float quellB, float quellH, float lupeB, float lupeH, float z, float px, float py, float m) {
	UebersichtRahmen u{};
	sichtUrsprung(true, false, px, py, quellB, quellH, lupeB, lupeH, z, u.vx, u.vy);
	const float sb = std::fmin(lupeB / z, quellB), sh = std::fmin(lupeH / z, quellH);
	u.l = std::floor(u.vx * m + 0.5f); u.o = std::floor(u.vy * m + 0.5f);
	u.r = std::fmax(u.l + 1.0f, std::floor((u.vx + sb) * m + 0.5f)); u.u = std::fmax(u.o + 1.0f, std::floor((u.vy + sh) * m + 0.5f));
	return u;
}

// Mitte des Übersichts-Rahmens in Bildschirm-Pixeln (auf ganze Pixel gerundet), aus der linken oberen Ecke (vx, vy) des Ausschnitts.
void uebersichtMitte(float vx, float vy, float z, float quellB, float quellH, float lupeB, float lupeH, int& cx, int& cy) {
	cx = int(std::floor(vx + std::fmin(lupeB / z, quellB) / 2.0f + 0.5f));
	cy = int(std::floor(vy + std::fmin(lupeH / z, quellH) / 2.0f + 0.5f));
}

// Wohin kommt die Maus, wenn die Übersicht verlassen wird (Bildschirm-Pixel)? Dorthin, wo die Maus-Verfolgung der heutigen Ansicht genau den Rahmen-Ausschnitt
// (vx, vy) ergibt, damit die Ansicht bei der nächsten Mausbewegung nicht zurückspringt: angedockt/Linse/Zeile sind um die Maus zentriert (Maus = Rahmenmitte),
// Vollbild rechnet ursprung = maus * (1 - 1/z), also maus = ursprung / (1 - 1/z). Rückgabe false = nirgendwohin (Vollbild bei 1-fach: jede Maus ergibt dasselbe).
bool uebersichtMausZiel(int art, float z, float vx, float vy, float quellB, float quellH, float lupeB, float lupeH, int& px, int& py, float versX = 0.0f, float versY = 0.0f) {
	if (artAngedockt(art) || artSchwebend(art)) uebersichtMitte(vx, vy, z, quellB, quellH, lupeB, lupeH, px, py);
	else {
		const float f = 1.0f - 1.0f / z;
		if (!(f > 0.0f)) return false;
		px = int(std::floor((vx - versX / z) / f + 0.5f)); py = int(std::floor((vy - versY / z) / f + 0.5f));   // Versatz: siehe sichtUrsprung
	}
	px = std::max(0, std::min(px, int(quellB) - 1)); py = std::max(0, std::min(py, int(quellH) - 1));
	return true;
}

// Einfrieren: die Verfolgung (Maus bzw. Fokus-Punkt) läuft nur, wenn sie nicht in einer Ausnahme pausiert und nicht eingefroren ist;
// eine Fokus-Meldung wird nur übernommen, wenn nicht eingefroren und der Punkt nicht in einer Ausnahme liegt.
bool verfolgungLaeuft(bool pausiertInAusnahme, bool eingefroren) { return !pausiertInAusnahme && !eingefroren; }
bool fokusUebernehmen(bool eingefroren, bool inAusnahme) { return !eingefroren && !inAusnahme; }

// Mausrad-Zoom: Bitmaske der gedrückten Modifikatoren (1 Strg, 2 Alt, 4 Umschalt, 8 Win), gilt nur bei GENAU der eingestellten Maske (0 = aus).
int radModifikatoren(bool strg, bool alt, bool umschalt, bool win) { return (strg ? 1 : 0) | (alt ? 2 : 0) | (umschalt ? 4 : 0) | (win ? 8 : 0); }
bool radPasst(int maske, int gedrueckt) { return (maske & 15) != 0 && (maske & 15) == (gedrueckt & 15); }
// Rad-Impulse sammeln (hochauflösende Räder liefern Bruchteile von 120): ganze Rastungen als Schritte, Rest bleibt. Positiv = vom Benutzer weg = hinein.
int radSchritte(int& rest, int delta) { rest += delta; const int n = rest / 120; rest -= n * 120; return n; }
// Neuer Zoom nach `schritte` Rastungen in Schritten von 1,25, begrenzt auf 1 bis 64.
float radZoomNeu(float zoom, int schritte) {
	float z = zoom;
	for (int i = 0; i < schritte; i++) z *= 1.25f;
	for (int i = 0; i > schritte; i--) z /= 1.25f;
	return std::fmax(1.0f, std::fmin(64.0f, z));
}

// Der Low-Level-Maushaken (WH_MOUSE_LL) läuft in einem EIGENEN kleinen Faden mit blockierender Nachrichtenschleife (GetMessage), nicht im Zeichenfaden:
// Windows hält jedes Mausereignis an, bis der Haken zurückkehrt, und der Zeichenfaden wartet bis zu 16 ms in AcquireNextFrame/Present - das gäbe
// eine Mausverzögerung von bis zu einem Bild. Der eigene Faden schläft sonst und reagiert sofort. Die Haken-Funktion rührt nur Atomare an.
std::mutex gRadSperre;
std::thread gRadFaden;
std::atomic<DWORD> gRadFadenId{0};
std::atomic<int> gRadZustand{0};           // 0 = nicht gestartet, 1 = Haken steht, 2 = Haken ließ sich nicht setzen
std::atomic<uint64_t> gRadGeschluckt{0};   // Anzahl geschluckter Rad-Ereignisse (für den Test)
std::atomic<int> gRadTestModifikatoren{-1}; // nur Tests: >= 0 ersetzt die echten Tasten (so braucht ein Test keine Tastendrücke), -1 = echte Tasten

LRESULT CALLBACK radHakenProzedur(int code, WPARAM w, LPARAM l) {
	if (code == HC_ACTION && w == WM_MOUSEWHEEL) {
		const int maske = gRadMaske.load(std::memory_order_relaxed);
		if (maske != 0 && gLaeuft.load(std::memory_order_relaxed)) { // gLaeuft: nach einem Absturz der Lupe nichts mehr schlucken
			auto unten = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
			const int test = gRadTestModifikatoren.load(std::memory_order_relaxed);
			const int gedrueckt = test >= 0 ? test : radModifikatoren(unten(VK_CONTROL), unten(VK_MENU), unten(VK_SHIFT), unten(VK_LWIN) || unten(VK_RWIN));
			if (radPasst(maske, gedrueckt)) {
				static int rest = 0;       // nur dieser Faden
				const int n = radSchritte(rest, int(short(HIWORD(reinterpret_cast<const MSLLHOOKSTRUCT*>(l)->mouseData))));
				if (n != 0) { gZoom = radZoomNeu(gZoom.load(), n); gSchmutz++; }
				gRadGeschluckt++;
				return 1;                  // Ereignis schlucken
			}
		}
	}
	return CallNextHookEx(nullptr, code, w, l);
}

// Der Haken-Faden lebt, solange die Lupe läuft (lm_start bis lm_stop), und bekommt seine Befehle als Thread-Nachrichten: Haken (neu) setzen oder
// entfernen. So gibt es beim Ein-/Ausschalten des Mausrad-Zooms keinen Fadenwechsel mehr (vorher: Faden beenden und neu starten - im echten NVDA
// zoomte das Rad nach "aus" und wieder "an" nicht mehr, im Testprogramm nie nachzustellen). Jeder Aufruf mit gesetzter Maske setzt den Haken
// frisch (alter weg, neuer da): so heilt sich auch ein von Windows stillschweigend entfernter Haken (Zeitüberschreitung) beim nächsten Speichern der
// Einstellungen. Alle Wartezeiten sind begrenzt - lm_setzeRadZoom und lm_stop laufen im Hauptfaden von NVDA und dürfen nie hängen.
const UINT RAD_BEFEHL_SETZEN = WM_APP + 1, RAD_BEFEHL_ENTFERNEN = WM_APP + 2;
std::atomic<uint32_t> gRadQuittung{0};     // Zähler abgearbeiteter Befehle (der Aufrufer wartet darauf)
std::atomic<int> gRadLetzterFehler{0};     // GetLastError des letzten gescheiterten SetWindowsHookEx (0 = keiner)

std::shared_ptr<std::atomic<bool>> gRadLebt;  // gehört dem aktuellen Faden: true, bis er fertig ist

void radFadenLauf(std::shared_ptr<std::atomic<bool>> lebt) {
	MSG m; PeekMessageW(&m, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // Nachrichtenschlange anlegen
	HMODULE modul = nullptr;
	GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&radHakenProzedur), &modul);
	HHOOK haken = nullptr;
	gRadFadenId = GetCurrentThreadId();
	while (GetMessageW(&m, nullptr, 0, 0) > 0) {
		if (m.message == RAD_BEFEHL_SETZEN || m.message == RAD_BEFEHL_ENTFERNEN) {
			if (haken) { UnhookWindowsHookEx(haken); haken = nullptr; }
			if (m.message == RAD_BEFEHL_SETZEN) {
				haken = SetWindowsHookExW(WH_MOUSE_LL, radHakenProzedur, modul, 0);
				gRadLetzterFehler = haken ? 0 : int(GetLastError());
				gRadZustand = haken ? 1 : 2;
			} else gRadZustand = 3;
			gRadQuittung++;
		}
	}
	if (haken) UnhookWindowsHookEx(haken);
	*lebt = false;
}

// Wartet bis zu ms Millisekunden, bis bedingung wahr wird (kurze Schlafschritte). true = erfüllt.
template <class F> bool radWarte(int ms, F bedingung) {
	const ULONGLONG ende = GetTickCount64() + ULONGLONG(ms);
	while (!bedingung()) { if (GetTickCount64() >= ende) return false; Sleep(1); }
	return true;
}

// Faden beenden (WM_QUIT), höchstens 2 s warten; hängt er, wird er abgekoppelt (er beendet sich selbst, sobald er wieder Nachrichten holt).
void radFadenBeenden() {
	if (!gRadFaden.joinable()) return;
	const DWORD id = gRadFadenId.load();
	auto lebt = gRadLebt;
	if (id) PostThreadMessageW(id, WM_QUIT, 0, 0);
	if (!id || !lebt || radWarte(2000, [&] { return !lebt->load(); })) gRadFaden.join(); else gRadFaden.detach();
	gRadFadenId = 0; gRadZustand = 0;
}

bool radFadenSicherStellen() {
	if (gRadFaden.joinable() && gRadFadenId.load() != 0 && gRadLebt && gRadLebt->load()) return true;
	if (gRadFaden.joinable()) gRadFaden.detach();
	gRadFadenId = 0; gRadZustand = 0;
	gRadLebt = std::make_shared<std::atomic<bool>>(true);
	gRadFaden = std::thread(radFadenLauf, gRadLebt);
	return radWarte(2000, [] { return gRadFadenId.load() != 0; });
}

bool radBefehl(UINT befehl) {
	for (int versuch = 0; versuch < 2; versuch++) {
		if (!radFadenSicherStellen()) return false;
		const uint32_t q = gRadQuittung.load();
		if (PostThreadMessageW(gRadFadenId.load(), befehl, 0, 0) && radWarte(2000, [q] { return gRadQuittung.load() != q; })) return true;
		if (gRadFaden.joinable()) gRadFaden.detach(); // Faden tot oder taub: abkoppeln, beim zweiten Versuch ein neuer
		gRadFadenId = 0;
	}
	return false;
}

// Haken soll stehen, wenn eine Maske gesetzt ist UND die Lupe läuft; sonst weg. Aufruf aus lm_setzeRadZoom, lm_start und lm_stop.
void radHakenAbgleichen(bool lupeLaeuft) {
	std::lock_guard<std::mutex> g(gRadSperre);
	const bool soll = gRadMaske.load() != 0 && lupeLaeuft;
	if (soll) radBefehl(RAD_BEFEHL_SETZEN);              // immer frisch setzen (Selbstheilung, siehe oben)
	else if (lupeLaeuft) { if (gRadFaden.joinable()) radBefehl(RAD_BEFEHL_ENTFERNEN); }
	else radFadenBeenden();                              // Lupe aus (lm_stop): Haken und Faden weg
}

// ---------- Schutz gegen eine eingefrorene Lupe ----------
// Das Lupenfenster liegt ganz oben (UIAccess-Band) und ist von Aufnahmen ausgenommen. Hängt der Zeichenfaden (egal warum), bliebe sein letztes Bild
// über ALLEM stehen - für einen Nutzer sieht das wie ein Systemabsturz aus. Darum: der Zeichenfaden zählt bei jedem Durchlauf seiner Hauptschleife einen
// Herzschlag-Zähler hoch (auch im Leerlauf, wo absichtlich keine Bilder gezeichnet werden). Ein Wächterfaden liest den Zähler alle 100 ms; steht er
// länger als WAECHTER_GRENZE_MS, macht der Wächter das Fenster VON AUSSEN unsichtbar (Fensterdurchsichtigkeit 0 - das geht ohne Hilfe des hängenden
// Fadens sofort; ShowWindow/SetWindowPos würden warten, bis der Besitzer-Faden antwortet) und meldet die AppBar ab (Arbeitsbereich kommt zurück).
// Läuft der Zeichenfaden wieder, zeigt der Wächter das Fenster wieder und der Zeichenfaden meldet die AppBar neu an.
const double WAECHTER_GRENZE_MS = 1500.0;
const int LM_STOPP_ZEITLIMIT_MS = 2000;
std::atomic<uint64_t> gHerzschlag{0};        // Zeichenfaden: +1 je Durchlauf der Hauptschleife
std::atomic<bool> gSchleifeAktiv{false};     // Hauptschleife läuft (davor: Aufbau mit Shader-Übersetzung, der lange dauern darf)
std::atomic<HWND> gFensterH{nullptr};        // das Lupenfenster (für Wächter und Notabbau)
std::atomic<HWND> gGriffH{nullptr};          // Bildschirmteilung: das Griff-Fenster (Wächter und Notabbau verstecken es mit)
std::atomic<HWND> gKnopfH{nullptr};          // schwebender Knopf (knopf.inc): eigener Faden, gehört nicht zur Lupe; die Lupe lässt ihn in Ruhe und hält ihn über sich
// Lesezeilen-Leiste (AppBar): Einstellung (lm_setzeLeiste) und Stand für lm_holeLeiste; Wächter und Notabbau melden sie ab und verstecken sie.
std::atomic<HWND> gLeisteH{nullptr};
std::atomic<int> gLeisteAn{0}, gLeisteKante{0};    // an/aus; Kante 0 unten, 1 oben
std::atomic<bool> gLeisteMalen{true};                 // das Leistenfenster wurde belichtet (WM_PAINT): im Zeichenfaden neu malen
std::mutex gLeisteSperre;                          // kurze Sperre, nur Werte kopieren
struct LeisteStand { bool gezeigt = false; RECT rect{}; RECT nutz{}; int kante = 0; };
LeisteStand gLeisteStand;
// Bildschirmteilung: Zustand, den lm_holeTeilung liest (kurze Sperre, nur Werte kopieren - nie Fensterfunktionen unter der Sperre aufrufen).
std::atomic<int> gTeilungAn{0};
std::atomic<int> gGriffZieht{0};
std::atomic<int32_t> gGriffGezogen{0};
std::mutex gTeilungSperre;
// Lokator: Einstellung (Atome, von lm_setzeLokator gesetzt) und Stand für lm_holeLokator (kurze Sperre, nur Werte kopieren).
std::atomic<HWND> gAuflageH{nullptr};        // Zoom-1-Ruhe: Auflage (Fokus-Rahmen, Schreibmarke, Wort-Marke); Wächter versteckt sie mit
std::atomic<HWND> gLokatorH{nullptr};        // das Lokator-Fenster (Wächter und Notabbau verstecken es mit)
std::atomic<int> gLokatorArt{0}, gLokatorDicke{0}, gLokatorDeckkraft{50}, gLokatorBlinkMs{0};
std::atomic<uint32_t> gLokatorFarbe{0xFF0000};
std::mutex gLokatorSperre;
struct LokatorStand { bool gezeigt = false; RECT sicht{}; };
LokatorStand gLokatorStand;
struct TeilungStand { bool gueltig = false; RECT bildschirm{}, streifen{}; int art = 0; };
TeilungStand gTeilungStand;
std::atomic<bool> gHaengt{false};            // Wächter hat das Fenster versteckt
std::atomic<bool> gWaechterErholt{false};    // Zeichenfaden: AppBar und Ansicht neu anwenden
std::atomic<int> gHaengerAnzahl{0};          // wie oft der Wächter eingegriffen hat (seit Programmstart)
std::atomic<int> gTestSchlafMs{0};           // nur Tests: der Zeichenfaden schläft so lange (künstlicher Hänger)
std::atomic<bool> gWaechterStopp{false};
std::thread gWaechter;
std::atomic<bool> gFadenEnde{true};          // Zeichenfaden fertig (true auch, wenn keiner läuft)
std::atomic<bool> gFadenAbgekoppelt{false};  // lm_stop musste den Zeichenfaden abkoppeln (hängt noch)

enum WaechterAktion { W_NICHTS = 0, W_VERSTECKEN = 1, W_ZEIGEN = 2 };
struct WaechterZustand { uint64_t letzterSchlag = 0; double seitMs = 0; bool versteckt = false; };
// Reine Entscheidung (im Selbsttest geprüft). schlag = Herzschlag-Zähler jetzt, aktiv = Hauptschleife läuft, jetztMs = Uhr.
WaechterAktion waechterSchritt(WaechterZustand& z, uint64_t schlag, bool aktiv, double jetztMs, double grenzeMs) {
	if (!aktiv) { z.letzterSchlag = schlag; z.seitMs = jetztMs; z.versteckt = false; return W_NICHTS; } // Aufbau/Abbau: kein Hänger
	if (schlag != z.letzterSchlag) {
		z.letzterSchlag = schlag; z.seitMs = jetztMs;
		if (z.versteckt) { z.versteckt = false; return W_ZEIGEN; }
		return W_NICHTS;
	}
	if (!z.versteckt && jetztMs - z.seitMs >= grenzeMs) { z.versteckt = true; return W_VERSTECKEN; }
	return W_NICHTS;
}

// ---------- Echter Windows-Zeiger ----------
// Die Lupe malt ihren eigenen, vergrößerten Zeiger. Der echte Zeiger liegt als Hardware-Überlagerung über JEDEM Fenster, auch über der Lupe - man sah
// ihn doppelt (klein an der echten Stelle, groß in der Vergrößerung; auf Bildschirmfotos ist er nie zu sehen). Darum blendet der Zeichenfaden ihn
// mit MagShowSystemCursor (Magnification-API, wie Windows-Lupe und ZoomText) aus, solange er über dem Lupenfenster steht und der eigene Zeiger gezeichnet
// wird. Wieder sichtbar: Zeiger verlässt die Lupe (angedockt, Ausnahme), Hänger (Wächter), lm_stop, Ende des Zeichenfadens.
std::atomic<int> gSystemZeigerAusblenden{1};   // lm_setzeSystemZeigerAusblenden
std::atomic<bool> gSystemZeigerVersteckt{false};
std::atomic<bool> gTestZeigerHandleAus{ GetEnvironmentVariableW(L"FREIELUPE_ZEIGER_NUR_ERFASSUNG", nullptr, 0) > 0 };   // nur Gegenprobe: Zeigerform nur aus der Erfassung (alter Weg), FREIELUPE_ZEIGER_NUR_ERFASSUNG=1
std::atomic<int> gNachVornGeholt{0};   // wie oft die Lupe sich vor ein fremdes Fenster (NVDA-Menü, Bedienfenster) geholt hat (lm_holeNachVornGeholt)

// Sofort unter die Lupe (Rückmeldung 27.10.: "das NVDA-Menü erscheint immer kurz in Originalgröße, dann verschwindet das kleine"): lupeObenHalten prüft nur
// alle paar hundert ms - so lange lag ein neu geöffnetes Menü unvergrößert vor der Lupe. NVDAs Fenster (Menüs, Dialoge, Bedienfenster) gehören dem Faden,
// der lm_start ruft (NVDAs Hauptfaden). Ein Fadenhaken dort (WH_CALLWNDPROCRET, kein Einschleusen in fremde Programme) sieht jedes Zeigen/Umordnen eines
// Fensters noch im selben Aufruf - also vor dem nächsten Bildaufbau - und schiebt es direkt UNTER die Lupe. Fenster anderer Programme mit UIAccess
// fängt weiter lupeObenHalten.
// Gemessen (ueber-lupe-zeit.ps1): ein Haken NACH der Fensterprozedur (WH_CALLWNDPROCRET) kam 7-15 ms zu spät (wx ordnet bei WM_WINDOWPOSCHANGED
// erst sein Layout), und Menüs (#32768, Fensterprozedur im Kern) sieht er gar nicht. Darum zwei Wege, beide synchron:
//  - WH_CALLWNDPROC (VOR der Fensterprozedur) für WM_WINDOWPOSCHANGED: Zeigen und Nach-vorn-Holen von Fenstern des lm_start-Fadens;
//  - WinEvent im eigenen Prozess (WINEVENT_INCONTEXT, nur unsere PID): EVENT_OBJECT_SHOW und EVENT_SYSTEM_MENUPOPUPSTART - auch Menüs und Fenster anderer NVDA-Fäden.
std::atomic<int> gUntergeschoben{0};   // lm_holeUntergeschoben: so oft hat ein Haken ein Fenster unter die Lupe geschoben
HHOOK gVornHaken = nullptr;
HWINEVENTHOOK gVornEreignis = nullptr, gVornMenue = nullptr;
thread_local bool tlImVornHaken = false;
bool liegtUeberLupe(HWND h, HWND lupe) {
	HWND x = lupe;
	for (int i = 0; i < 256; i++) { x = GetWindow(x, GW_HWNDPREV); if (!x) return false; if (x == h) return true; }
	return false;
}
// Fehlersuche (lm_holeVornProtokoll): die letzten 64 Haken-Ereignisse als Text "ms art hwnd flags davor ueber"
std::mutex gVornProtokollSperre;
std::string gVornProtokoll[512]; int gVornProtokollNr = 0;
void vornMerken(const char* art, HWND h, UINT flags, HWND davor) {
	char z[160];
	const HWND lupe = gFensterH.load();
	LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
	snprintf(z, sizeof(z), "%.1f %s %p f=%04x davor=%p ueber=%d sichtbar=%d", 1000.0 * double(q.QuadPart) / double(f.QuadPart), art, (void*)h, flags, (void*)davor,
		lupe ? int(liegtUeberLupe(h, lupe)) : -1, int(IsWindowVisible(h)));
	std::lock_guard<std::mutex> g(gVornProtokollSperre);
	gVornProtokoll[gVornProtokollNr++ % 512] = z;
}
// Tarnen (DWMWA_CLOAK): Windows ordnet Fenster mit Besitzer-Kette (Bedienfenster gehört NVDAs Hauptfenster) selbst um und übergeht dabei ein geändertes
// hwndInsertAfter - gemessen lag das Bedienfenster dann 5-12 ms vor der Lupe. Darum wird ein Fenster, das gerade vor die Lupe käme, getarnt (DWM zeichnet es
// nicht) und erst wieder gezeigt, wenn es unter der Lupe liegt. Sicherung: lupeObenHalten enttarnt alles, was länger als 150 ms getarnt ist.
std::mutex gGetarntSperre;
struct Getarnt { HWND h; ULONGLONG ms; };
std::vector<Getarnt> gGetarnt;
void tarnen(HWND h, bool an) {
	using DwmSetF = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
	static DwmSetF dwmSet = [] { HMODULE m = LoadLibraryW(L"dwmapi.dll"); return m ? reinterpret_cast<DwmSetF>(GetProcAddress(m, "DwmSetWindowAttribute")) : DwmSetF(nullptr); }();
	if (!dwmSet) return;
	std::lock_guard<std::mutex> g(gGetarntSperre);
	auto it = std::find_if(gGetarnt.begin(), gGetarnt.end(), [h](const Getarnt& x) { return x.h == h; });
	if (an == (it != gGetarnt.end())) return;
	const BOOL wert = an ? TRUE : FALSE;
	dwmSet(h, 13 /*DWMWA_CLOAK*/, &wert, sizeof(wert));
	if (an) gGetarnt.push_back({ h, GetTickCount64() }); else gGetarnt.erase(it);
}
void altesEnttarnen(ULONGLONG grenzeMs) {
	std::vector<HWND> weg;
	{ std::lock_guard<std::mutex> g(gGetarntSperre); for (const Getarnt& x : gGetarnt) if (GetTickCount64() - x.ms > grenzeMs) weg.push_back(x.h); }
	for (HWND h : weg) tarnen(h, false);
}void unterLupeSchieben(HWND h) {
	const HWND lupe = gFensterH.load();
	if (!h || !lupe || h == lupe || tlImVornHaken || gHaengt.load() || !IsWindowVisible(lupe) || GetAncestor(h, GA_ROOT) != h) return;
	if (h == gGriffH.load() || h == gLeisteH.load() || h == gLokatorH.load() || h == gKnopfH.load()) return;
	if ((GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) || !liegtUeberLupe(h, lupe)) return;
	vornMerken("schieb", h, 0, nullptr);
	tlImVornHaken = true;   // das Umordnen löst selbst wieder WM_WINDOWPOSCHANGED aus
	SetWindowPos(h, lupe, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
	tlImVornHaken = false;
	gUntergeschoben++;
}
LRESULT CALLBACK vornHakenProzedur(int code, WPARAM w, LPARAM l) {
	if (code == HC_ACTION) {
		const CWPSTRUCT* c = reinterpret_cast<const CWPSTRUCT*>(l);
		// Noch besser als hinterher umordnen: das Ziel VOR der Änderung auf "direkt unter der Lupe" setzen (WINDOWPOS gehört dem Aufrufer von SetWindowPos,
		// die Fensterprozedur darf ihn ändern - so kommt das Fenster gar nicht erst vor die Lupe; gemessen sonst ~10 ms beim Bedienfenster).
		// Nur Fenster der obersten Gruppe (sonst würde ein normales Fenster durch "unter die Lupe" selbst "immer oben").
		const HWND lupe = gFensterH.load();
		if (c && c->message == WM_WINDOWPOSCHANGING && c->lParam && lupe && c->hwnd != lupe && !tlImVornHaken && !gHaengt.load() && IsWindowVisible(lupe)
			&& GetAncestor(c->hwnd, GA_ROOT) == c->hwnd && !(GetWindowLongW(c->hwnd, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
			&& c->hwnd != gGriffH.load() && c->hwnd != gLeisteH.load() && c->hwnd != gLokatorH.load() && c->hwnd != gKnopfH.load()) {
			WINDOWPOS* p = reinterpret_cast<WINDOWPOS*>(c->lParam);
			vornMerken("chg", c->hwnd, p->flags, p->hwndInsertAfter);
			// Ist die Lupe selbst nicht "immer oben" (sie liegt im UIAccess-Band), kommt auch ein normales NVDA-Fenster mit HWND_TOP vor sie (gemessen: Bedienfenster).
			const bool oben = (GetWindowLongW(c->hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0 || (!(p->flags & SWP_NOZORDER) && p->hwndInsertAfter == HWND_TOPMOST)
				|| !(GetWindowLongW(lupe, GWL_EXSTYLE) & WS_EX_TOPMOST);
			if (oben) {
				if (!(p->flags & SWP_NOZORDER)) {
					if (p->hwndInsertAfter == HWND_TOP || p->hwndInsertAfter == HWND_TOPMOST || liegtUeberLupe(p->hwndInsertAfter, lupe)) {
						p->hwndInsertAfter = lupe; gUntergeschoben++; tarnen(c->hwnd, true);
					}
				} else if ((p->flags & SWP_SHOWWINDOW) && liegtUeberLupe(c->hwnd, lupe)) {
					p->flags &= ~SWP_NOZORDER; p->hwndInsertAfter = lupe; gUntergeschoben++; tarnen(c->hwnd, true);
				}
			}
		}
		if (c && c->message == WM_WINDOWPOSCHANGED && c->lParam) {
			const WINDOWPOS* p = reinterpret_cast<const WINDOWPOS*>(c->lParam);
			if (GetAncestor(c->hwnd, GA_ROOT) == c->hwnd) vornMerken("chd", c->hwnd, p->flags, p->hwndInsertAfter);
			if ((!(p->flags & SWP_NOZORDER) || (p->flags & SWP_SHOWWINDOW)) && IsWindowVisible(c->hwnd)) unterLupeSchieben(c->hwnd);
			if (!tlImVornHaken) tarnen(c->hwnd, false);   // liegt jetzt unter der Lupe (oder war nie davor): wieder zeigen
		}
	}
	return CallNextHookEx(nullptr, code, w, l);
}
void CALLBACK vornEreignisProzedur(HWINEVENTHOOK, DWORD ereignis, HWND h, LONG objekt, LONG kind, DWORD, DWORD) {
	if (ereignis == EVENT_SYSTEM_MENUSTART || ereignis == EVENT_SYSTEM_MENUEND) return;
	if (objekt != OBJID_WINDOW && ereignis != EVENT_SYSTEM_MENUPOPUPSTART) return;
	if (kind != CHILDID_SELF || !h || !IsWindowVisible(h)) return;
	vornMerken(ereignis == EVENT_OBJECT_SHOW ? "ev-show" : ereignis == EVENT_SYSTEM_FOREGROUND ? "ev-vorder" : "ev-menue", h, 0, nullptr);
	unterLupeSchieben(h);
}
void vornHakenAbgleichen(bool an) {
	if (an && !gVornHaken) gVornHaken = SetWindowsHookExW(WH_CALLWNDPROC, vornHakenProzedur, nullptr, GetCurrentThreadId());
	else if (!an && gVornHaken) { UnhookWindowsHookEx(gVornHaken); gVornHaken = nullptr; }
	if (!an) altesEnttarnen(0);
	if (an && !gVornEreignis) {
		HMODULE modul = nullptr;
		GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&vornEreignisProzedur), &modul);
		gVornEreignis = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, modul, vornEreignisProzedur, GetCurrentProcessId(), 0, WINEVENT_INCONTEXT);
		// EVENT_SYSTEM_FOREGROUND (3) bis MENUPOPUPSTART (6): auch "Fenster wurde aktiv" (Raise holt es ganz nach vorn)
		gVornMenue = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_MENUPOPUPSTART, modul, vornEreignisProzedur, GetCurrentProcessId(), 0, WINEVENT_INCONTEXT);
	} else if (!an && gVornEreignis) {
		UnhookWinEvent(gVornEreignis); gVornEreignis = nullptr;
		if (gVornMenue) { UnhookWinEvent(gVornMenue); gVornMenue = nullptr; }
	}
}
std::mutex gSystemZeigerSperre;
void systemZeiger(bool zeigen) {
	using MagInitF = BOOL(WINAPI*)(); using MagShowF = BOOL(WINAPI*)(BOOL);
	static MagShowF zeige = [] {
		HMODULE m = LoadLibraryW(L"magnification.dll");
		if (!m) return MagShowF(nullptr);
		if (auto ini = reinterpret_cast<MagInitF>(GetProcAddress(m, "MagInitialize"))) ini();
		return reinterpret_cast<MagShowF>(GetProcAddress(m, "MagShowSystemCursor"));
	}();
	std::lock_guard<std::mutex> g(gSystemZeigerSperre);
	if (!zeige || zeigen == !gSystemZeigerVersteckt.load()) return;
	if (zeige(zeigen ? TRUE : FALSE)) gSystemZeigerVersteckt = !zeigen;
}

// Fenster von außen unsichtbar/sichtbar machen (ohne den Besitzer-Faden zu fragen). AppBar abmelden braucht nur das Fensterhandle.
void fensterVonAussenVerstecken(HWND h) {
	if (!h) return;
	SetLayeredWindowAttributes(h, 0, 0, LWA_ALPHA);
	APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = h;
	SHAppBarMessage(ABM_REMOVE, &abd);
	if (HWND g = gGriffH.load()) SetLayeredWindowAttributes(g, 0, 0, LWA_ALPHA);   // der Griff gehört dazu
	// Der Lokator (per-Pixel-Alpha, SetLayeredWindowAttributes geht dort nicht) wird in einem Hilfsfaden versteckt; der Zeichenfaden zeigt ihn nach der Erholung von selbst wieder.
	if (HWND l = gLokatorH.load()) std::thread([l] { ShowWindow(l, SW_HIDE); }).detach();
	if (HWND a = gAuflageH.load()) std::thread([a] { ShowWindow(a, SW_HIDE); }).detach();   // Auflage der Zoom-1-Ruhe: zeigt der Zeichenfaden nach der Erholung neu
	// Die Lesezeilen-Leiste ist eine eigene AppBar: abmelden (Windows gibt den Platz zurück) und im Hilfsfaden verstecken; der Zeichenfaden zeigt und meldet sie nach der Erholung neu an.
	if (HWND b = gLeisteH.load()) {
		APPBARDATA abl{}; abl.cbSize = sizeof(abl); abl.hWnd = b;
		SHAppBarMessage(ABM_REMOVE, &abl);
		std::thread([b] { ShowWindow(b, SW_HIDE); }).detach();
	}
}
void fensterVonAussenZeigen(HWND h) { if (h) SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA); if (HWND g = gGriffH.load()) SetLayeredWindowAttributes(g, 0, 255, LWA_ALPHA); }

void waechterLauf() {
	WaechterZustand z{};
	while (!gWaechterStopp.load()) {
		Sleep(50);
		const double jetzt = double(GetTickCount64());
		const WaechterAktion a = waechterSchritt(z, gHerzschlag.load(), gSchleifeAktiv.load() && !gStopp.load(), jetzt, WAECHTER_GRENZE_MS);
		if (a == W_VERSTECKEN) {
			gHaengt = true; gHaengerAnzahl++;
			fensterVonAussenVerstecken(gFensterH.load());
			systemZeiger(true);   // ohne Lupe muss der echte Zeiger zu sehen sein
			std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.fehler = LM_FEHLER_HAENGER;
		} else if (a == W_ZEIGEN) {
			fensterVonAussenZeigen(gFensterH.load());
			gWaechterErholt = true; gHaengt = false;
			std::lock_guard<std::mutex> g(gMesswerteSperre); if (gMesswerte.fehler == LM_FEHLER_HAENGER) gMesswerte.fehler = 0;
		}
	}
}
void waechterStarten() {
	if (gWaechter.joinable()) { gWaechterStopp = true; gWaechter.join(); }
	gWaechterStopp = false; gHaengt = false;
	gWaechter = std::thread(waechterLauf);
}
void waechterBeenden() {
	if (!gWaechter.joinable()) return;
	gWaechterStopp = true;
	gWaechter.join(); // der Wächter schläft höchstens 50 ms und ruft nur Aufrufe, die den Besitzer-Faden nicht brauchen
}

// Notabbau, wenn der Zeichenfaden sich nicht beenden lässt: Fenster unsichtbar, AppBar ab, ShowWindow(SW_HIDE) in einem Hilfsfaden (die Windows-Zeitgrenze
// von 2 s bei hängendem Besitzer versteckt es dann ganz), Maushaken weg. Der Bildschirm ist sofort frei.
void notabbau() {
	HWND h = gFensterH.load();
	fensterVonAussenVerstecken(h);
	if (h) std::thread([h] { ShowWindow(h, SW_HIDE); }).detach();
	if (HWND g = gGriffH.load()) std::thread([g] { ShowWindow(g, SW_HIDE); }).detach();
	gHaengt = true;
}

const char* SHADER = R"HLSL(
cbuffer Werte : register(b0) {
	float2 ursprung;   // linke obere Ecke des Ausschnitts in Quell-Pixeln
	float2 quellGroesse;
	float zoom;
	int filter;
	int glaettung;
	int entfaerben;        // ClearType-Säume vor der Glättung entfernen (0/1)
	float4 zeigerRechteck; // Ziel in Pixeln: x, y, breite, hoehe
	float4 zweiSchrift;    // Filter zweifarbig: Schriftfarbe (rgb)
	float4 zweiGrund;      // Filter zweifarbig: Grundfarbe (rgb)
	float4 rahmenInnen;    // Fokus-Rahmen: Objekt in Ausgabe-Pixeln (links, oben, rechts, unten)
	float4 rahmenFarbe;    // Fokus-Rahmen: Farbe (rgb), Dicke in Ausgabe-Pixeln (a)
	int ausnAnzahl;        // Ausnahmen: Anzahl (Quell-Pixel, links, oben, rechts, unten)
	float2 ausGroesse;     // Ausgabe (Fenster/Streifen) in Pixeln - bei Vollbild gleich quellGroesse
	float schutzAus;       // NUR Selbsttest: 1 = Kantenscharf ohne Foto-Schutz (Gegenprobe)
	int2 regO;             // Kantenscharf: linke obere Ecke des berechneten Gebiets (Quell-Pixel); die Vorstufen-Texturen decken nur dieses Gebiet ab
	int2 regG;             // ... und seine Größe
	float4 srPar;          // Teilpixel-Raster, je Durchgang: x Schieben, y Schrittweite der Rückrechnung, z Glätten, w Breite des Schiebens
	float4 ausn[17];       // 16 Ausnahmen + der eigene Streifen (angedockt)
	// ---- Etappe A (neue Felder immer am Ende) ----
	float4 farbAnp;        // Farbanpassung: Helligkeit, Kontrast, Sättigung, 1 = aktiv
	float4 toenungF;       // Tönung: Farbe (auf den größten Kanal 1 gebracht), Stärke (0 = aus)
	float4 zeigerFuell;    // eigene Zeigerfarbe: Füllung (rgb), a = 1 aktiv
	float4 zeigerRandF;    // eigene Zeigerfarbe: Rand (rgb)
	float4 markeR;         // Schreibmarke in Ausgabe-Pixeln: links, oben, rechts, unten (siehe markeLage)
	float4 markeF;         // Schreibmarke: Farbe (rgb), Dicke (a)
	float4 etappeA;        // x = Schreibmarken-Art (0 aus), y = Finder-Fortschritt (<0 aus), zw = Finder-Mitte in Ausgabe-Pixeln
	float4 finderF;        // Finder: x = Radius außen, y = Radius innen
	// ---- Etappe B (neue Felder immer am Ende) ----
	float4 linseF;         // Rahmen um Linse/Zeile am Rand der Ausgabe: x = Dicke in Ausgabe-Pixeln (0 aus), yzw = Farbe (rgb)
	float4 uebR;           // Übersicht: Rahmen um den Lupen-Ausschnitt in Ausgabe-Pixeln (links, oben, rechts, unten)
	float4 uebF;           // Übersicht: x = Dicke (0 aus), yzw = Farbe (rgb)
	// ---- Schrift v4 (neue Felder immer am Ende) ----
	float4 srPar2;         // Teilpixel-Raster, zweitönige Schrift (1 Bit): x = Graustufen-Pixel in diesem Durchgang aktiv (0/1), y = Glättung entlang der Kante, z = Schrittweite der Rückrechnung, w = Schieben
	// ---- Ortsnahe Tonfarben (neue Felder immer am Ende) ----
	float4 ksTon;          // NUR Selbsttest/Fehlersuche (Gegenproben): x = 1 kantenscharf ohne ortsnahe Tonfarben und Linien-Regel, y = Bit 1 smarte Invertierung ohne Rahmenlinien-Regel, Bit 2 ohne Verbindungs-Regel am Fotorand, z = 1 Ecken-Regel mit alten Schwellen, w = Bit 0 ohne Foto-Flächen-Erkennung, Bit 1 Säume entfernen mit alter Gleichheits-Regel (Spitzen)
		// ---- Zeiger-Lokator und Wort-Marke (neue Felder immer am Ende) ----
		float4 zlokP;          // Zeiger-Lokator: x = Art (0 aus, 1 Kreis, 2 Kreuz, 3 Fadenkreuz), y = Größe 1..3, z = Deckkraft (0..1, mit Ein-/Ausblenden)
		float4 zlokF;          // Zeiger-Lokator: Farbe (rgb)
		float4 zlokM;          // Zeiger-Lokator: Mitte (Zeigerspitze) in Ausgabe-Pixeln
		float4 wortR;          // Wort-Marke in Ausgabe-Pixeln: links, oben, rechts, unten
		float4 wortF;          // Wort-Marke: Farbe (rgb), Deckkraft (a, 0..1)
		float4 wortA;          // Wort-Marke: x = Art (0 aus, 1 Block, 2 Unterstrich, 3 Rahmen), y = Dicke von Unterstrich/Rahmen
		// ---- Einfrieransicht (neue Felder immer am Ende) ----
		float4 einfK;          // Einfrieransicht: ganzer Kasten in Ausgabe-Pixeln (links, oben, rechts, unten)
		float4 einfC;          // Einfrieransicht: Inhalt (links, oben, rechts, unten)
		float4 einfF;          // Einfrieransicht: Rahmenfarbe (rgb), Rahmendicke (a)
		float4 einfN;          // Einfrieransicht: x = Nummer 1..4, y = Pixel je Punkt der Nummer (0 = keine Nummer), z = Zahl der Zeilen (Zeilenumbruch), w = Dicke der Trennlinie
		// ---- Fokus-Rahmen-Art (neue Felder immer am Ende) ----
		float4 rahmenArtF;     // Fokus-Rahmen: x = Art (0 Rahmen, 1 Block, 2 Unterstrich), y = Deckkraft von Block
		// ---- Einfrieransicht: Überlappung der Zeilen (neue Felder immer am Ende) ----
		float4 einfU;          // x = Breite des wiederholten Stücks am Anfang der Zeilen 2 bis n (Ausgabe-Pixel, 0 = keine), y = Dicke der Naht-Linie
		// ---- Textwissen für "zweifarbig" (neue Felder immer am Ende) ----
		float4 textWissen;     // x = 1: die Textlauf-Maske (t16/t17) gilt in diesem Bild
		// ---- Vektorzeiger (neue Felder immer am Ende, siehe zeigerform.inc) ----
		float4 zfA;            // x = Form (0 = Windows-Zeigerbild), y = Ausgabe-Pixel je Einheit (32er-Zeiger), z = Zeit in s (drehende Formen)
		float4 zfB;            // xy = Hotspot in Ausgabe-Pixeln, zw = Hotspot in Einheiten der Form
};
Texture2D quelle : register(t0);
Texture2D zeiger : register(t1);
Texture2D<uint> textMaske : register(t16);   // "zweifarbig": je Quellpixel die Nummer des Textlaufs aus NVDA (0 = keiner), siehe textneu.inc
Texture2D textFarben : register(t17);        // "zweifarbig": Spalte = Nummer des Textlaufs, Zeile 0 = Schriftfarbe, Zeile 1 = Grundfarbe
SamplerState punkt : register(s0);
SamplerState weich : register(s1);

// ---------- Neubau Kern (27.11.2026): feste Fassungen von psLupe statt eines Über-Shaders ----------
// LM_SPEZ: Glättung (LM_G 0..3), Filtergruppe (LM_FG: 0 einfache Filter 0/1/2/5, 1 zweifarbig, 2 smart) und "Säume entfernen" (LM_E) stehen beim Übersetzen fest.
// Der Übersetzer wirft alle anderen Zweige weg - weniger Register, bessere Belegung (auf Intel kostete sogar "eckig" im Über-Shader 7-9 ms je Bild).
// Ohne LM_SPEZ gilt wie bisher der Konstantenpuffer (Über-Shader: Schnellstart, Rückfall, Feature-Level 10).
#ifdef LM_SPEZ
#define LUPE_G LM_G
#define LUPE_E (LM_E != 0)
#if LM_FG == 1
#define LUPE_F 3
#elif LM_FG == 2
#define LUPE_F 4
#else
#define LUPE_F filter
#endif
#else
#define LUPE_G glaettung
#define LUPE_E (entfaerben != 0)
#define LUPE_F filter
#endif

// ---------- Etappe A: smarte Invertierung, Farbanpassung, Tönung (eigener Abschnitt, unabhängig von Glättung/Interpolation) ----------
// Smarte Invertierung: Text, Flächen und Oberflächen werden invertiert, Fotos und Bilder nicht. Die Unterscheidung trifft eine Vorstufe
// (einmal je neuem Bildschirmbild, ein Wert je Block von SM_BLOCK x SM_BLOCK Quellpixeln, mehrere kleine Durchgänge):
//  1. psFoto (roh): um die Blockmitte werden 25 Stellen im Raster mit Abstand SM_ABSTAND gelesen und die zwei häufigsten Farben bestimmt
//     (alles innerhalb srPush = SM_EPS2 Farbabstand gehört zusammen; so tolerant, dass ein fein gerastertes/rauschendes Mica- oder Acryl-Grau
//     der Fensterleisten noch EINE Farbe ist). Text, Flächen, Oberflächen: fast alle Stellen gehören zu diesen zwei Farben ("ruhig").
//     Fotos, Verläufe, Rauschen: die Stellen verteilen sich über viele Farben. "fotoartig" geht weich von 0 (ruhig >= SM_R1) bis 1 (ruhig <= SM_R0).
//     Ergebnis (RGBA): rgb = häufigste Farbe des Blocks, a = fotoartig.
//  2. psFotoNach (Morphologie auf den Blöcken, getrennt in x und y): Schließen (Radius SM_SCHLIESSEN: kleine ruhige Löcher im Foto füllen),
//     dann Öffnen (Radius SM_OEFFNEN: Foto-Flecken, die kleiner als 2*Radius+1 Blöcke sind - Symbole, Favicons, Text mit Farbsäumen - fallen weg;
//     größere Fotos behalten ihre Form samt Rechteckkanten).
//  2b. (CPU, fuellRechnen; asynchron, siehe fuellAbholen) Löcher füllen: je zusammenhängendem Foto-Bereich, der groß und dicht genug ist, wird das umschließende Rechteck ganz
//     Foto - große glatte Stellen im Foto (Unschärfe, Verläufe) bleiben so unverändert statt fleckig invertiert zu werden.
//  3. psFotoNach (Hintergrund): je Foto-Block die Farbe des nächsten ruhigen Blocks (Radius SM_HG_R). Ergebnis (RGBA, t10): a = 0 kein Foto,
//     a = 1 Foto im Inneren, a = 0,5 Foto nahe dem Rand; rgb = Hintergrundfarbe dort.
// Beim Zeichnen wird je Pixel entschieden: Foto-Block im Inneren bleibt, kein Foto wird invertiert, am Rand zählt jedes Pixel, das (fast) die
// Hintergrundfarbe hat, als Hintergrund (invertiert), alles andere als Foto - die Kante liegt so genau auf der echten Rechteckkante des Fotos
// (kein Blockraster, keine Treppe), der Übergang ist höchstens ein, zwei Quellpixel breit.
#ifndef SM_BLOCK
#define SM_BLOCK 4
#endif
#ifndef SM_ABSTAND
#define SM_ABSTAND 8
#endif
#ifndef SM_EPS2
#define SM_EPS2 0.0016     // Quadrat des Farbabstands (0,04), ca. 6 Stufen je Kanal (vorher 0,000144 = 3 Stufen: Mica-Grau der Edge-Leiste zählte als Foto)
#endif
#ifndef SM_R0
#define SM_R0 0.50
#endif
#ifndef SM_R1
#define SM_R1 0.75
#endif
#ifndef SM_SCHLIESSEN
#define SM_SCHLIESSEN 2
#endif
#ifndef SM_OEFFNEN
#define SM_OEFFNEN 3
#endif
#ifndef SM_HG_R
#define SM_HG_R 3
#endif
#ifndef SM_HG_NAH
#define SM_HG_NAH 0.03     // Farbabstand zur Hintergrundfarbe: darunter Hintergrund (invertieren), darüber Foto
#endif
#ifndef SM_HG_FERN
#define SM_HG_FERN 0.10
#endif
#ifndef SM_KORN_R0
#define SM_KORN_R0 1.8 / 255.0   // Runde 52: Körnung (Abweichung von der Ebene je Kanal) ab ca. 1,8 Stufen ...
#endif
#ifndef SM_KORN_R1
#define SM_KORN_R1 2.4 / 255.0
#endif
#ifndef SM_KORN_H0
#define SM_KORN_H0 14.0 / 255.0  // ... bis ca. 14 Stufen (darüber: Kanten/Text, entscheidet die Zählung)
#endif
#ifndef SM_KORN_H1
#define SM_KORN_H1 18.0 / 255.0
#endif
#ifndef SM_KORN_B0
#define SM_KORN_B0 10.0 / 255.0  // Buntheit (Mittel von max-min der Kanäle) ab ca. 10 Stufen: graues Mica/Acryl bleibt Oberfläche
#endif
#ifndef SM_KORN_B1
#define SM_KORN_B1 16.0 / 255.0
#endif
#ifndef SM_KORN_G0
#define SM_KORN_G0 0.24          // Anteil Stellen genau (1,5 Stufen) gleich der Hauptfarbe: Flächen 0,6-1, gemalte Bilder 0,04-0,2
#endif
#ifndef SM_KORN_G1
#define SM_KORN_G1 0.36
#endif
#ifndef SM_KORN_GLEICH
#define SM_KORN_GLEICH 1.5 / 255.0
#endif
#ifndef SM_KORN_PD0
#define SM_KORN_PD0 2.5 / 255.0  // Runde 53: ein Paar benachbarter Stellen (8 px) ist "körnig", wenn es um 2,5 ...
#endif
#ifndef SM_KORN_PD1
#define SM_KORN_PD1 20.0 / 255.0 // ... bis 20 Stufen verschieden ist (darüber Kante, darunter glatt)
#endif
#ifndef SM_KORN_TEIL
#define SM_KORN_TEIL 1           // Runde 54: Korn auch in Halbfenstern 3x5/5x3 (Bildrand); 0 = Stand 0.2.23 (FREIELUPE_KS="SM_KORN_TEIL=0")
#endif
#ifndef SM_KORN_P0
#define SM_KORN_P0 0.15          // Anteil körniger Paare: gemalte Bilder 0,25-0,9 (Median 0,48-0,8), Knopf-Kanten auf dem Acryl der Taskleiste 0-0,10
#endif
#ifndef SM_KORN_P1
#define SM_KORN_P1 0.25
#endif
#ifndef SM_VERLAUF_A
#define SM_VERLAUF_A 0.4      // "fotoartig" eines weichen Verlaufs (unter 0,5 = für sich kein Foto; das Löcherfüllen erkennt ihn an genau diesem Wert, 102 von 255)
#endif
#ifndef SM_VERLAUF_S0
#define SM_VERLAUF_S0 0.006   // Verlauf: Farbänderung über 32 Pixel ab ca. 1,5 Stufen (Hintergrund des Windows-Bildes: 3,3 Stufen, Rauschen 0,5) ...
#endif
#ifndef SM_VERLAUF_S1
#define SM_VERLAUF_S1 0.010
#endif
#ifndef SM_VERLAUF_R0
#define SM_VERLAUF_R0 0.004   // ... und Abweichung von der Ebene höchstens ca. 1 Stufe (echter Verlauf 0,5; eine schwache Kante Schwarz/Dunkelrot schon 2, Text weit darüber)
#endif
#ifndef SM_VERLAUF_R1
#define SM_VERLAUF_R1 0.007
#endif
Texture2D fotoMaske : register(t10);   // fertige Maske (siehe oben)
Texture2D fotoRoh : register(t11);     // rohe Maske (nur für die alte Darstellung im Selbsttest und für die Hintergrund-Suche)
Texture2D fotoEin : register(t12);     // Eingabe der Morphologie-Durchgänge
Texture2D fotoFuell : register(t13);   // Füllmaske vom Löcherfüllen (CPU): a > 0,5 = Block liegt in einem gefüllten Foto-Rechteck
#ifndef SM_GAP_W
#define SM_GAP_W 20        // schmale Lücke zwischen Fotos: höchstens so viele Pixel breit (je Seite von der Mitte aus gesucht)
#endif
#ifndef SM_GAP_MIN
#define SM_GAP_MIN 4       // und mindestens so breit
#endif
#ifndef SM_GAP_TOL
#define SM_GAP_TOL 0.012   // "dieselbe Farbe": Farbabstand höchstens ca. 3 Stufen
#endif
#ifndef SM_GAP_RAND
#define SM_GAP_RAND 0.02   // Begrenzung der Lücke: mindestens so weit weg von der Lückenfarbe
#endif

float3 smartLade(int2 q) { return quelle.Load(int3(clamp(q, int2(0, 0), int2(quellGroesse) - 1), 0)).rgb; }

// Zusammenhängender Lauf der Farbe c quer (Richtung quer) um q: SM_GAP_MIN bis SM_GAP_W Pixel breit, auf beiden Seiten von einer anderen Farbe begrenzt.
bool smartLueckeLauf(float3 c, int2 q, int2 quer) {
	int l = 0, r = 0; bool ls = true, rs = true; float ld = 0, rd = 0;
	[loop] for (int k = 1; k <= SM_GAP_W; k++) {
		if (ls) { const float d = distance(smartLade(q - quer * k), c); if (d <= SM_GAP_TOL) l++; else { ls = false; ld = d; } }
		if (rs) { const float d = distance(smartLade(q + quer * k), c); if (d <= SM_GAP_TOL) r++; else { rs = false; rd = d; } }
	}
	// beidseitig begrenzt, und mindestens eine Seite deutlich anders (sonst wäre es nur ein Streifen im Farbverlauf eines Fotos)
	return ld > SM_GAP_RAND && rd > SM_GAP_RAND && max(ld, rd) > SM_HG_FERN && l + r + 1 >= SM_GAP_MIN;
}

// Liegt das Pixel q (Farbe c) in einer schmalen, langen Lücke zwischen zwei Fotos (Banner mit dicht liegenden Kacheln)? Längs muss dieselbe Farbe (genau,
// Bildschirm-Fläche - Foto-Rauschen besteht das nicht) in einer Richtung 48 Pixel weit reichen (Stichproben alle 6 Pixel), in der anderen mindestens 6 Pixel
// (so zählen auch die letzten Pixel bis zum Lückenende). Quer muss der Farblauf schmal und beidseitig begrenzt sein - in dieser oder einer der Nachbarzeilen
// 6 bzw. 12 Pixel weiter längs (wo die Nachbarkachel zufällig dieselbe Farbe hat, ist die Zeile selbst nicht begrenzt, die Lücke aber trotzdem eine). Nur
// innerhalb gefüllter Foto-Rechtecke.
bool smartSchmaleLuecke(float3 c, int2 q) {
	[unroll] for (int ax = 0; ax < 2; ax++) {
		const int2 quer = ax == 0 ? int2(1, 0) : int2(0, 1);
		const int2 laeng = int2(quer.y, quer.x);
		int np = 0, nm = 0; bool sp = true, sm = true;
		[unroll] for (int j = 1; j <= 8; j++) {
			if (sp) { if (distance(smartLade(q + laeng * (6 * j)), c) <= SM_GAP_TOL) np++; else sp = false; }
			if (sm) { if (distance(smartLade(q - laeng * (6 * j)), c) <= SM_GAP_TOL) nm++; else sm = false; }
		}
		if (max(np, nm) >= 8 && min(np, nm) >= 1) {
			if (smartLueckeLauf(c, q, quer)) return true;
			if (np >= 1 && smartLueckeLauf(c, q + laeng * 6, quer)) return true;
			if (nm >= 1 && smartLueckeLauf(c, q - laeng * 6, quer)) return true;
			if (np >= 2 && smartLueckeLauf(c, q + laeng * 12, quer)) return true;
			if (nm >= 2 && smartLueckeLauf(c, q - laeng * 12, quer)) return true;
		}
	}
	return false;
}

// Schmale Rahmenlinie: das Quellpixel q gehört zu einer achsparallelen Linie, die längs auf beiden Seiten SM_LINIE Pixel genau dieselbe Farbe hat
// (Foto-Rauschen besteht das nicht) und quer höchstens 3 Pixel breit ist (beidseitig von einer anderen Farbe begrenzt - eine flache Fotostelle ist breiter).
#ifndef SM_LINIE
#define SM_LINIE 6
#endif
#ifndef SM_LINIE_SPRUNG
#define SM_LINIE_SPRUNG 0.06  // Farbabstand zu beiden Seiten quer (Rahmen Grau 200 gegen Weiß: ca. 0,15)
#endif
bool smartRahmenLinie(int2 q) {
	const float3 c = smartLade(q);
	[unroll] for (int ax = 0; ax < 2; ax++) {
		const int2 laeng = ax == 0 ? int2(0, 1) : int2(1, 0), quer = int2(laeng.y, laeng.x);
		bool ok = true;
		[unroll] for (int k = 1; k <= SM_LINIE; k++)
			ok = ok && distance(smartLade(q + laeng * k), c) <= SM_GAP_TOL && distance(smartLade(q - laeng * k), c) <= SM_GAP_TOL;
		[branch] if (ok) {
			// quer: beidseitig mit einem deutlichen Sprung begrenzt (ein weicher Verlauf im Foto sieht sonst aus wie viele dünne Linien)
			int l = 0, r = 0; bool ls = true, rs = true; float ld = 0, rd = 0;
			[unroll] for (int k2 = 1; k2 <= 3; k2++) {
				if (ls) { const float dd = distance(smartLade(q - quer * k2), c); if (dd <= SM_GAP_TOL) l++; else { ls = false; ld = dd; } }
				if (rs) { const float dd = distance(smartLade(q + quer * k2), c); if (dd <= SM_GAP_TOL) r++; else { rs = false; rd = dd; } }
			}
			if (!ls && !rs && l + r + 1 <= 3 && min(ld, rd) > SM_LINIE_SPRUNG) return true;
		}
	}
	return false;
}

// Gegenproben-Schalter in ksTon.y: Bit 1 = ohne Rahmenlinien-Regel (und Mischfarbe statt Quellpixel am Rand), Bit 2 = ohne Verbindungs-Regel
#define SM_LINIE_AN (fmod(ksTon.y, 2.0) < 0.5)
#define SM_VERB_AN (ksTon.y < 1.5)
// Ist das Quellpixel q über eine gerade Kette von Pixeln nahe der Hintergrundfarbe hg (Farbabstand bis SM_HG_FERN) mit einem Block außerhalb des Fotos
// verbunden? Gesucht wird in den vier Achsrichtungen bis SM_HG_WEG Pixel weit (so breit ist der Randstreifen höchstens). Echter Hintergrund neben dem Foto
// und Mischpixel am Fotorand sind es; ein dunkler Schatten im Foto hinter einer Rahmenlinie oder einem Fotorand in anderer Farbe nicht.
#ifndef SM_HG_WEG
#define SM_HG_WEG 16
#endif
bool smartHgVerbunden(int2 q, float3 hg, int2 bloecke) {
	[unroll] for (int d = 0; d < 4; d++) {
		const int2 r = d == 0 ? int2(1, 0) : (d == 1 ? int2(-1, 0) : (d == 2 ? int2(0, 1) : int2(0, -1)));
		[loop] for (int k = 1; k <= SM_HG_WEG; k++) {
			const int2 s = q + r * k;
			if (distance(smartLade(s), hg) > SM_HG_FERN) break;
			if (fotoMaske.Load(int3(clamp(int2(floor(float2(s) / SM_BLOCK)), int2(0, 0), bloecke - 1), 0)).a <= 0.25) return true;
		}
	}
	return false;
}

float3 smartInvert(float3 c, float2 p) {
	uint w, h; fotoMaske.GetDimensions(w, h);
	float foto;
	[branch] if (finderF.z > 0.5) {
		// NUR Selbsttest (Gegenprobe): alte Darstellung, rohe Maske bilinear gelesen
		foto = fotoRoh.SampleLevel(weich, p / (float2(w, h) * SM_BLOCK), 0).a;
	} else {
		int2 q = clamp(int2(floor(p / SM_BLOCK)), int2(0, 0), int2(w, h) - 1);
		float4 f = fotoMaske.Load(int3(q, 0));
			// am Rand entscheidet die Farbe des QUELLpixels (nicht die geglättete Mischfarbe c: ein Mischpixel zwischen Rahmenlinie und Innenabstand blieb sonst als heller Strich stehen)
			foto = f.a > 0.75 ? 1.0 : (f.a > 0.63 ? 1.0 : (f.a > 0.25 ? smoothstep(SM_HG_NAH, SM_HG_FERN, distance(SM_LINIE_AN ? smartLade(int2(floor(p))) : c, f.rgb)) : 0.0));
			// Am Rand: nahe der Hintergrundfarbe, aber nicht mit einem Block außerhalb des Fotos verbunden = ein Schatten oder Glanz IM Foto (Lupenvergleich Bild 20:
			// Schatten 10/0/0 hinter der blauen Rahmenlinie, Seitengrund 0/0/0 - wurde als weißer Fleck invertiert). Er bleibt Foto. Auch genau gleiche Farbe zählt:
			// ist der Schatten gleichmäßig, wird er selbst zur "Hintergrundfarbe" des Blocks.
			[branch] if (f.a > 0.25 && f.a <= 0.63 && foto < 1.0 && SM_VERB_AN) {
				if (!smartHgVerbunden(int2(floor(p)), f.rgb, int2(w, h))) foto = 1.0;
			}
			// Innerhalb eines gefüllten Foto-Rechtecks (a = 0,68 innen, 0,58 nahe Rand): schmale einfarbige Lücken zwischen Fotos (Banner mit Kacheln) werden invertiert
			[branch] if (f.a > 0.55 && f.a <= 0.75 && foto > 0.0) {
				[branch] if (smartSchmaleLuecke(c, int2(floor(p)))) foto = 0.0;
			}
			// Rahmenlinien um Fotos (Wikipedia: 2 Pixel Grau um das Vorschaubild und um den Kasten) sind Oberfläche, kein Foto: sonst bleibt am Fotorand
			// ein heller, ausgefranster Strich stehen (Lupenvergleich 26.10.). Nur am Rand und im Inneren eines Foto-Gebiets geprüft.
			[branch] if (foto > 0.0 && SM_LINIE_AN && smartRahmenLinie(int2(floor(p)))) foto = 0.0;
	}
#ifdef SM_DEBUG
	return float3(foto, foto, foto);
#endif
	return lerp(1.0 - c, c, foto);
}

// Filter 5 "Helligkeit invertiert": nur die Helligkeit (Luma, Rec. 709) wird gespiegelt, Farbton und Farbigkeit bleiben (Weiß -> Schwarz, Rot bleibt rötlich).
// c' = Y' + s * (c - Y) mit Y' = 1 - Y; s <= 1 ist der größte Faktor, bei dem alle Kanäle in 0..1 bleiben (so bleibt die gespiegelte Helligkeit genau,
// zu kräftige Farben werden in der Farbigkeit zurückgenommen statt abgeschnitten). Graustufen: genau die normale Invertierung.
float3 helligkeitInvert(float3 c) {
	float y = dot(c, float3(0.2126, 0.7152, 0.0722));
	float yn = 1.0 - y;
	float3 d = c - y;
	float s = 1.0;
	[unroll] for (int k = 0; k < 3; k++) {
		if (d[k] > 1.0e-5) s = min(s, (1.0 - yn) / d[k]);
		else if (d[k] < -1.0e-5) s = min(s, yn / (-d[k]));
	}
	return saturate(yn + s * d);
}

// Farbanpassung (Helligkeit, Kontrast um die Mitte, Sättigung zum Grau der Helligkeit) und Tönung, nach dem Farbfilter.
float3 farbAnpassung(float3 c) {
	[branch] if (farbAnp.w > 0.5) {
		c = saturate((c - 0.5) * farbAnp.y + 0.5 + farbAnp.x);
		float l = dot(c, float3(0.2126, 0.7152, 0.0722));
		c = saturate(lerp(float3(l, l, l), c, farbAnp.z));
	}
	[branch] if (toenungF.a > 0.0) {
		float l = dot(saturate(c), float3(0.2126, 0.7152, 0.0722));
		c = lerp(c, l * toenungF.rgb, toenungF.a);
	}
	return c;
}

// Feineinstellung "kantenscharf" und "Säume entfernen" (mit dem Selbsttest abgestimmt). Zur Fehlersuche lassen sich die Werte
// über die Umgebungsvariable FREIELUPE_KS überschreiben, z. B. "KS_GAM=3;KS_KMAX=4" (nur beim Aufbau der Shader gelesen).
#ifndef KS_SIGMAT
#define KS_SIGMAT 3.5     // Gaußfenster für die Richtung der Kante (Quellpixel)
#endif
#ifndef KS_TR
#define KS_TR 6           // Radius der Tabelle der Positionen auf A-B (Quellpixel); Fenster der Richtung = Radius - 1
#endif
#define KS_TW (2 * KS_TR + 1)
#ifndef KS_SIGMAK
#define KS_SIGMAK 1.2     // kleines Fenster für die Richtung (Quellpixel)
#endif
#ifndef KS_A0
#define KS_A0 0.45        // Gleichmäßigkeit der Lage der Kantenpixel im großen Fenster: ab A0 zählt (bei schrägen Kanten) deren Hauptachse, voll ab A1
#endif
#ifndef KS_A1
#define KS_A1 0.62
#endif
#ifndef KS_KS
#define KS_KS 0.6         // Gewicht der Gleichmäßigkeit des kleinen Fensters für die Länge der Mittelung
#endif
#ifndef KS_E0
#define KS_E0 0.30        // kleinste Summe der Kantenstärke im Fenster: darunter gilt der Ort als eben (keine Kante)
#endif
#ifndef KS_C0
#define KS_C0 0.35        // Gleichmäßigkeit der Kante (0 = Ecke/Kreuzung, 1 = ganz gerade): ab C0 wächst die Länge der Mittelung, ab C1 voll
#endif
#ifndef KS_C1
#define KS_C1 0.90
#endif
#ifndef KS_KMIN
#define KS_KMIN 1.0       // halbe Länge der Mittelung entlang der Kante bei ungleichmäßiger Kante (Quellpixel)
#endif
#ifndef KS_KMAX
#define KS_KMAX 5.0       // ... bei ganz gerader Kante (höchstens KS_NK / 2)
#endif
#ifndef KS_NK
#define KS_NK 10          // Anzahl Abtastungen je Seite entlang der Kante (Schritt 0,5)
#endif
#ifndef KS_P0
#define KS_P0 0.30        // kleinste Spanne des Profils quer zur Kante: darunter keine Kante
#endif
#ifndef KS_UH
#define KS_UH 6           // halbe Breite des Profils quer zur Kante in Abtastschritten zu 0,5 Pixel (6 = +-3 Pixel)
#endif
#define KS_NP (2 * KS_UH + 1)
#define KS_UMIN (-0.5 * float(KS_UH))
#ifndef KS_ECKE
#define KS_ECKE 1         // 1 = rechte Winkel achsparalleler Kanten bleiben eckig
#endif
#ifndef KS_ECKE_DICK
#define KS_ECKE_DICK 1    // 1 = Ecke nur, wenn das Objekt an der Spitze mindestens 2 Pixel dick ist (dünne Schrift: keine Kerben an Bögen), 0 = alte Regel
#endif
#ifndef KS_ECKE_ARM
#define KS_ECKE_ARM 1     // Dirigent Runde 13: 1 = Ecke nur, wenn die Arme der Gegenfarbe mindestens 2 Pixel dick sind (1-Bit-Querbalken: keine Kerben), 0 = alte Regel
#endif
#ifndef KS_ECKE_LANG
#define KS_ECKE_LANG 3    // Ecke (Überblend-Bereich) nur, wenn beide Kanten von der Spitze aus so viele Pixel gerade laufen (Rahmen ja, Strichenden von Schrift nein); 0 = alte Regel
#endif
#ifndef KS_T0
#define KS_T0 0.40        // Gleichmäßigkeit des Gradienten-Tensors, ab der (mit kleinem Kreuzterm) eine Kante als achsparallel gerade gilt (voll bei T1)
#endif
#ifndef KS_T1
#define KS_T1 0.60
#endif
#ifndef KS_SNAP
#define KS_SNAP 0.05      // Kreuzterm des Strukturtensors (Anteil), unter dem eine Kante als achsparallel gilt
#endif
#ifndef KS_RE0
#define KS_RE0 0.05       // Abstand eines Pixels von seiner Tonfarbe, ab dem es nicht mehr 'rein' zählt (Ecken-Regel nur bei reinen Pixeln). Vorher 0,12/0,25: dann galt
                          // das Endpixel einer geglätteten Serife (Deckung 17 %) als rein, die Ecke saß auf dem Pixelrand, die Kante daneben 0,17 Pixel weiter -> Zacken (8-fach)
#endif
#ifndef KS_RE1
#define KS_RE1 0.10
#endif
#ifndef KS_WA
#define KS_WA 0.85        // Breite der Striche geglätteter Quellen im Verhältnis zur Fläche (ungeglättete: 1)
#endif
#ifndef KS_WMIN
#define KS_WMIN 0.2       // dünnere Striche (Quellpixel) gelten als Rauschen
#endif
#ifndef KS_BIL
#define KS_BIL 3.0        // Zweimal Varianz der Ähnlichkeit zweier Profile (Summe der Abweichungsquadrate): kleiner = Mittelung hört früher auf
#endif
#ifndef KS_WX
#define KS_WX 0.5         // so viel darf die Breite eines Strichs aus der Fläche von der Breite an der Schwelle abweichen (Quellpixel)
#endif
#ifndef KS_WT
#define KS_WT 2.5         // schmaler als dies (Quellpixel) gilt ein Streifen als Strich (Breite aus der Fläche), sonst als Stufe
#endif
#ifndef KS_RT
#define KS_RT 0.05        // Rauschgrenze für den Ausschlag eines Strichs (Anteil der Spanne)
#endif
#ifndef KS_GAM
#define KS_GAM 2.0        // Schärfe der Gewichte beim Mischen der vier Kantenstücke (1 = bilinear; größer = Pixelzellen bleiben für sich)
#endif
#ifndef KS_C
#define KS_C 1.5          // Abstand, der einer Zelle ohne Kante in der Nähe zugeschrieben wird (Quellpixel)
#endif
#ifndef KS_ER
#define KS_ER 8          // Radius für die Tonfarben A/B (Quellpixel)
#endif
#ifndef KS_MM0
#define KS_MM0 0.55       // mittlerer Anteil "Zwischenwerte": darüber Foto (Rauschen)
#endif
#ifndef KS_MM1
#define KS_MM1 0.70
#endif
#ifndef KS_B0
#define KS_B0 0.03       // Anteil Zwischenwerte: darunter gilt die Quelle als ungeglättet (binär), darüber als geglättet (Grau-/ClearType-Text)
#endif
#ifndef KS_B1
#define KS_B1 0.15
#endif
#ifndef KS_M0
#define KS_M0 0.35        // Anteil der Pixel nahe der zwei Extremfarben in der 4x4-Umgebung: darunter Foto -> Bikubisch (ganz bei M0, voll ab M1)
#endif
#ifndef KS_M1
#define KS_M1 0.50
#endif
#ifndef KS_R0
#define KS_R0 0.15        // Abstand zur Strecke A-B (mehr als zwei Farben)
#endif
#ifndef KS_R1
#define KS_R1 0.35
#endif
#ifndef KS_K0
#define KS_K0 0.10        // Mindestkontrast (Farbabstand, 0 bis 1,7)
#endif
#ifndef KS_K1
#define KS_K1 0.25
#endif
#ifndef KS_CT0
#define KS_CT0 0.12       // Anteil der ClearType-Pixel in der 4x4-Umgebung, ab dem sie als Beweis für Text gelten (ganz bei CT1)
#endif
#ifndef KS_CT1
#define KS_CT1 0.30
#endif
#ifndef KS_GW
#ifndef KS_FL0
#define KS_FL0 0.12       // Foto-Fläche: Spanne der 4x4 Pixel auf der Strecke A-B, bis zu der die Stelle als flach gilt (voll) ...
#endif
#ifndef KS_FL1
#define KS_FL1 0.30       // ... und ab der sie nicht mehr flach ist
#endif
#ifndef KS_ZW0
#define KS_ZW0 0.03       // Foto-Fläche: Abstand der flachen Farbe zu A bzw. B (Anteil der Strecke), ab dem sie "dazwischen" liegt ...
#endif
#ifndef KS_ZW1
#define KS_ZW1 0.08
#endif
#define KS_GW 6          // Kantenlänge (Pixel) des größeren Fensters für das Zweiton-Gewicht
#endif
#ifndef KS_THR
#define KS_THR 0.5        // Schwelle des Rasters für die Kante (größer = dünnere Schrift, wenn B die Papierfarbe ist: t=1 ist Papier)
#endif
#ifndef KS_SRZ
#define KS_SRZ 2.0        // ab diesem Zoom wird das Teilpixel-Raster benutzt (darunter nur gerade Kantenstücke)
#endif
#ifndef KS_AA
#define KS_AA 1.0         // Kantenbreite in Ausgabe-Pixeln
#endif
#ifndef KS_SLACK
#define KS_SLACK 0.15
#endif
#ifndef KS_G0
#define KS_G0 0.55        // Geradheit der Kante im großen Fenster (Gleichmäßigkeit der Lage der Kantenpixel, 0 = Ecke/Kreuzung/dichte Schrift, 1 = lange gerade Linie):
#endif
#ifndef KS_G1
#define KS_G1 0.80        // ab G0 gehen zweitönige Quellen auf gerade Kantenstücke (Version 2), darunter auf das Teilpixel-Raster (Schrift); voll bei G1
#endif
#ifndef KS_ECKR
#define KS_ECKR 1.0       // so weit (Quellpixel) um einen rechten Winkel bleibt zweitönige Schrift bei den geraden Kantenstücken
#endif
#ifndef KS_TEXTBIN
#define KS_TEXTBIN 1      // 1 = zweitönige Schrift über das Teilpixel-Raster (mit Spielraum und Glättung entlang der Kante)
#endif
#ifndef KS_ANBIN
#define KS_ANBIN 0.0
#endif
#ifndef ENT_G0
#define ENT_G0 0.45       // Entfärben: Kanäle wechseln gleich stark
#endif
#ifndef ENT_G1
#define ENT_G1 0.60
#endif
#ifndef ENT_C0
#define ENT_C0 0.02       // Entfärben: erst Pixel mit merklicher eigener Farbigkeit
#endif
#ifndef ENT_C1
#define ENT_C1 0.06
#endif
#ifndef ENT_W0
#define ENT_W0 3.5        // Entfärben: Richtungswechsel der 15 Teilpixel-Werte, bis zu denen es glatt genug ist (ganz glatt) ...
#endif
#ifndef ENT_W1
#define ENT_W1 6.5        // ... und ab denen es als Rauschen gilt (keine Entfärbung)
#endif
#ifndef ENT_M0
#define ENT_M0 0.14       // Entfärben: Umgebung im Mittel grau
#endif
#ifndef ENT_M1
#define ENT_M1 0.22
#endif

struct VsAus { float4 pos : SV_Position; float2 uv : TEXCOORD0; };

VsAus vsVoll(uint id : SV_VertexID) {
	VsAus o;
	float2 uv = float2((id << 1) & 2, id & 2);
	o.uv = uv;
	o.pos = float4(uv * float2(2, -2) + float2(-1, 1), 0, 1);
	return o;
}

// ---------- ClearType-Säume entfernen (vor jeder Glättung) ----------
// ClearType färbt die Ränder von Text waagrecht ein (RGB-Subpixel). Ein Quellpixel gilt als Text-Saum, wenn
// (a) in seiner waagrechten Umgebung (5 Pixel) alle drei Farbkanäle ähnlich stark zwischen hell und dunkel wechseln
//     (bei Grau-Text kommen alle Kanäle von demselben Hell-Dunkel-Verlauf; bei roter Schrift ändert sich der Rot-Kanal
//     gar nicht, bei Fotos/Verläufen ändern sich die Kanäle verschieden) und
// (b) die mittlere Farbe der Umgebung nahezu grau ist (im Vergleich zum Hell-Dunkel-Sprung). Echte Farbflächen bleiben so unberührt.
// Dann wird das Pixel durch sein Mittel (R+G+B)/3 ersetzt: das ist die echte Deckung des Subpixel-Verlaufs und
// links/rechts der Schrift gleich (Luma-Gewichte würden die Kanten einseitig verschieben).
// Stärke 0..1, mit der das Pixel als ClearType-Saum gilt (0 = bleibt, wie es ist)
#ifndef ENT_FRUEH
#define ENT_FRUEH 1       // 1 = ein (fast) graues Pixel hat Stärke 0 (die Rechnung unten ergibt dann ohnehin genau 0): gleich aufhören. Ergebnis bitgleich, aber bei Text und Flächen viel schneller.
#endif
float entfaerbeStaerke(float3 w[5]) {
#if ENT_FRUEH
	{ float3 cc = w[2]; if (max(cc.r, max(cc.g, cc.b)) - min(cc.r, min(cc.g, cc.b)) <= ENT_C0) return 0.0; }
#endif
	float3 c = w[2], lo = w[0], hi = w[0], summe = w[0];
	[unroll] for (int i = 1; i < 5; i++) { lo = min(lo, w[i]); hi = max(hi, w[i]); summe += w[i]; }
	float3 rng = hi - lo;
	float rmax = max(rng.r, max(rng.g, rng.b)), rmin = min(rng.r, min(rng.g, rng.b));
	float3 m = summe * 0.2;
	float cm = max(m.r, max(m.g, m.b)) - min(m.r, min(m.g, m.b));
	float gleich = smoothstep(ENT_G0, ENT_G1, rmin / (rmax + 0.01));
	// Spitzen und Enden von Strichen (27.10.2026): ein Strich, der schmaler als ein Pixel ist (Spitze der "1", Ende eines Querstrichs, Serife), wird in den drei
	// Kanälen verschieden TIEF (die Teilpixel treffen ihn an verschiedenen Stellen), die Kanäle erreichen also nie alle denselben Ausschlag: rmin / rmax oben ist dort
	// 0,5 und die Entfärbung bliebe aus. Die Tinte (Summe der Abweichung vom Grund über die fünf Pixel) ist bei ClearType aber in allen Kanälen gleich, denn die
	// Teilpixel liefern nur Verschiebungen derselben Deckung. Grund = die Seite, von der das Fenster weniger abweicht (Tinte ist der kleinere Anteil).
	[branch] if (ksTon.w < 1.5) {   // ksTon.w >= 2 = Gegenprobe mit dem alten Verhalten (nur Selbsttest)
		float3 d1 = 5.0 * hi - summe, d2 = summe - 5.0 * lo;
		float3 dt = max(d1.r, max(d1.g, d1.b)) <= max(d2.r, max(d2.g, d2.b)) ? d1 : d2;
		float tmax = max(dt.r, max(dt.g, dt.b)), tmin = min(dt.r, min(dt.g, dt.b));
		// Alle Kanäle müssen sich einig sein, welches Pixel das hellere ist (ClearType: Tinte macht jeden Kanal dunkler). Gelb auf Blau: Blau wird dort HELLER, wo R und G dunkler werden.
		float3 pdk = w[0], phl = w[0]; float ldk = dot(w[0], float3(0.2126, 0.7152, 0.0722)), lhl = ldk;
		[unroll] for (int ii = 1; ii < 5; ii++) { float l2 = dot(w[ii], float3(0.2126, 0.7152, 0.0722)); if (l2 < ldk) { ldk = l2; pdk = w[ii]; } if (l2 > lhl) { lhl = l2; phl = w[ii]; } }
		float3 einig = step(pdk - 0.06, phl);
		gleich = max(gleich, smoothstep(0.6, 0.8, tmin / (tmax + 1e-4)) * smoothstep(0.05, 0.15, rmax) * einig.r * einig.g * einig.b);
	}
	float grau = 1.0 - smoothstep(ENT_M0, ENT_M1, cm / (rmax + 0.01));
	[branch] if (ksTon.w < 1.5) {
		// Dasselbe mit nur drei Pixeln: ein Fenster, das eine zweite, schmale Linie nur halb erfasst (enge Lücke zwischen zwei Strichen), hat eine gefärbte Mitte;
		// die drei Pixel um die Mitte sind dann ausgeglichen (Rand und Gegenrand der Lücke liegen beide darin)
		float3 lo3 = min(w[1], min(w[2], w[3])), hi3 = max(w[1], max(w[2], w[3])), m3 = (w[1] + w[2] + w[3]) * (1.0 / 3.0), r3 = hi3 - lo3;
		float cm3 = max(m3.r, max(m3.g, m3.b)) - min(m3.r, min(m3.g, m3.b));
		grau = max(grau, 1.0 - smoothstep(ENT_M0, ENT_M1, cm3 / (max(r3.r, max(r3.g, r3.b)) + 0.01)));
	}
	float eigen = smoothstep(ENT_C0, ENT_C1, max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b))); // fast graue Pixel bleiben, wie sie sind
	// (c) Die Teilpixel R, G, B der fünf Pixel (15 Werte in der Reihenfolge auf dem Bildschirm) laufen bei ClearType glatt: ein Strich ist EINE Mulde, eine
	//     Kante EINE Stufe, also nur wenige Richtungswechsel. Rauschen und Muster wechseln bei fast jedem Wert die Richtung (etwa 9 von 14).
	float wechsel = 0, letzte = 0;
	{
		float sq[15]; float smin = 1e9, smax = -1e9;
		[unroll] for (int k = 0; k < 5; k++) { sq[3 * k] = w[k].r; sq[3 * k + 1] = w[k].g; sq[3 * k + 2] = w[k].b; }
		[unroll] for (int k2 = 0; k2 < 15; k2++) { smin = min(smin, sq[k2]); smax = max(smax, sq[k2]); }
		float tot = 0.04 * (smax - smin);
		[unroll] for (int k3 = 1; k3 < 15; k3++) {
			float dlt = sq[k3] - sq[k3 - 1];
			float sg = dlt > tot ? 1.0 : (dlt < -tot ? -1.0 : 0.0);
			if (sg != 0.0) { if (letzte != 0.0 && sg != letzte) wechsel += 1.0; letzte = sg; }
		}
	}
	float glatt = 1.0 - smoothstep(ENT_W0, ENT_W1, wechsel);
	return gleich * grau * eigen * glatt;
}

// Farbige Schrift (z. B. Gelb auf Schwarz im Kontrastmodus): dort ändert sich ein Kanal gar nicht (Blau), (a) und (b) oben greifen nicht.
// Dasselbe Prinzip, nur auf der Strecke Grund A -> Schrift B statt auf der Grau-Achse: A und B je Kanal aus dem Fenster (Kanal mit der Helligkeit
// steigend oder fallend), die Deckung des Pixels nur aus den Kanälen, die zwischen A und B deutlich wechseln (gewichtet mit ihrem Sprung).
// Bei Schwarz auf Weiß ist das genau (R+G+B)/3. Rückgabe Stärke 0..1, ziel = A + Deckung * (B - A).
float entfaerbeFarbig(float3 w[5], out float3 ziel) {
	float3 c = w[2]; ziel = c;
	float3 lo = w[0], hi = w[0], pd = w[0], ph = w[0], summe = w[0];
	float ld = dot(w[0], float3(0.2126, 0.7152, 0.0722)), lh = ld;
	[unroll] for (int i = 1; i < 5; i++) {
		lo = min(lo, w[i]); hi = max(hi, w[i]); summe += w[i];
		float l = dot(w[i], float3(0.2126, 0.7152, 0.0722));
		if (l < ld) { ld = l; pd = w[i]; }
		if (l > lh) { lh = l; ph = w[i]; }
	}
	float3 steigt = step(pd, ph);                 // 1: Kanal wird zur hellen Farbe hin größer
	float3 A = lerp(hi, lo, steigt), B = lerp(lo, hi, steigt), rng = hi - lo;
	float dl = max(rng.r, max(rng.g, rng.b));
	if (dl < 0.25) return 0.0;
	// Text hat neben dem Saum reinen Grund; Rauschen trifft das Minimum bzw. Maximum aller Kanäle kaum in einem Pixel
	float nahA = 1e9, nahB = 1e9;
	[unroll] for (int j = 0; j < 5; j++) {
		float3 za = abs(w[j] - A), zb = abs(w[j] - B);
		nahA = min(nahA, max(za.r, max(za.g, za.b))); nahB = min(nahB, max(zb.r, max(zb.g, zb.b)));
	}
	float rein = 1.0 - smoothstep(0.02, 0.05, min(nahA, nahB) / dl);
	if (rein <= 0.0) return 0.0;
	// Die Seite mit reinem Pixel ist der Grund. Die Schriftfarbe NICHT aus den Maxima je Kanal: ein dünner Strich hat bei ClearType kein reines Pixel
	// (Gelb 1 Pixel breit = (182, 255, 0) + (182, 102, 0)). ClearType verschiebt die Teilpixel nur, die Summe je Kanal bleibt -> Richtung aus den Summen.
	float3 grund = nahA <= nahB ? A : B;
	float3 S = summe - 5.0 * grund, aS = abs(S);
	float ms = max(aS.r, max(aS.g, aS.b));
	if (ms < 0.25 * dl) return 0.0;
	A = grund; B = grund + S * (dl / ms);
	float3 d = B - A, ad = abs(d);
	float3 u = step(0.35 * dl, ad);               // Kanäle, die zwischen Grund und Schrift wechseln
	float nu = u.r + u.g + u.b;
	if (nu < 2.0) return 0.0;                     // nur ein Kanal: ClearType kann keinen farbigen Saum machen
	// Nur, wenn die Strecke Grund -> Schrift selbst farbig ist (Gelb auf Schwarz, Rot auf Weiß). Graue Schrift macht der graue Weg oben.
	float farbe = smoothstep(0.3, 0.5, (max(d.r, max(d.g, d.b)) - min(d.r, min(d.g, d.b))) / dl);
	if (farbe <= 0.0) return 0.0;
	float3 sd = u * sign(d); float nenner = dot(u, ad);
	// Die anderen Kanäle müssen zur Strecke passen: Kontrast-Gelb von Windows ist (255, 238, 50), Blau wechselt also leicht mit (und ist bei
	// ClearType ebenso verschoben). Abweichung jedes Pixels in diesen Kanälen von seinem Punkt auf der Strecke.
	float rest = 0;
	[unroll] for (int r2 = 0; r2 < 5; r2++) {
		float3 ab2 = (1.0 - u) * abs(w[r2] - (A + saturate(dot(sd, w[r2] - A) / nenner) * d));
		rest = max(rest, max(ab2.r, max(ab2.g, ab2.b)));
	}
	float ruhig = 1.0 - smoothstep(0.15, 0.25, rest / dl);
	float dc = saturate(dot(sd, c - A) / nenner);
	ziel = A + dc * d;
	float3 abw = abs(c - ziel);
	float eigen = smoothstep(ENT_C0, ENT_C1, max(abw.r, max(abw.g, abw.b)));
	float3 m = summe * 0.2; float3 am = abs(m - (A + saturate(dot(sd, m - A) / nenner) * d));
	float grau = 1.0 - smoothstep(ENT_M0, ENT_M1, max(am.r, max(am.g, am.b)) / (dl + 0.01));
	// (c) wie oben, aber mit den Deckungen der wechselnden Teilpixel in Bildschirm-Reihenfolge
	float wechsel = 0, letzte = 0, vor = 0, n = 0;
	[unroll] for (int k = 0; k < 5; k++) {
		float3 dk = (w[k] - A) / (d + (1.0 - u));   // Deckung je Kanal (nicht wechselnde Kanäle: egal, werden übersprungen)
		[unroll] for (int ch = 0; ch < 3; ch++) {
			[branch] if (u[ch] > 0.5) {
				float v = dk[ch];
				if (n > 0.5) {
					float dlt = v - vor;
					float sg = dlt > 0.04 ? 1.0 : (dlt < -0.04 ? -1.0 : 0.0);
					if (sg != 0.0) { if (letzte != 0.0 && sg != letzte) wechsel += 1.0; letzte = sg; }
				}
				vor = v; n += 1.0;
			}
		}
	}
	float glatt = 1.0 - smoothstep(ENT_W0, ENT_W1, wechsel * 14.0 / max(n - 1.0, 1.0));
	// (a) wie oben: die wechselnden Kanäle schlagen ähnlich weit aus (gemessen als Deckung, also relativ zu ihrem Sprung)
	float3 hub = rng / (ad + (1.0 - u));
	float hmax = max(u.r * hub.r, max(u.g * hub.g, u.b * hub.b)), hmin = min(lerp(9.0, hub.r, u.r), min(lerp(9.0, hub.g, u.g), lerp(9.0, hub.b, u.b)));
	float gleich = smoothstep(ENT_G0, ENT_G1, hmin / (hmax + 0.01));
	return eigen * grau * glatt * ruhig * farbe * rein * gleich;
}

// Stärke und Ziel der Entfärbung: grauer Weg (oben) oder farbiger Weg, der stärkere gewinnt. farbig = 1, wenn der farbige gewann.
float entfaerbeBeide(float3 w[5], out float3 ziel, out float farbig) {
	float3 c = w[2]; farbig = 0;
	float g = (c.r + c.g + c.b) * (1.0 / 3.0); ziel = float3(g, g, g);
#if ENT_FRUEH
	if (max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b)) <= ENT_C0) return 0.0;
#endif
	float fg = entfaerbeStaerke(w);
	float3 zf; float ff = entfaerbeFarbig(w, zf);
	if (ff > fg) { ziel = zf; farbig = 1; return ff; }
	return fg;
}

float3 entfaerbeFenster(float3 w[5]) {
	float3 ziel; float farbig;
	float f = entfaerbeBeide(w, ziel, farbig);
	return lerp(w[2], ziel, f);
}

// ---------- Farbige Säume mit Tonfarben aus 9 Pixeln (Dirigent Runde 17, E4: cyan Link im Kontrastmodus, Maus darüber -> ClearType) ----------
// entfaerbeFarbig schätzt die Schriftfarbe aus der Tinten-SUMME der 5 Pixel. Schneidet das Fenster einen Strich an (zweiter Strich halb im Fenster,
// Teilpixel des Nachbarstrichs außerhalb), stimmt die Summe nicht: dann gilt ein Kanal als "wechselt nicht" (ruhig scheitert) oder die Kanäle schlagen
// verschieden weit aus (gleich scheitert) - olivgrüne und dunkelblaue Säume blieben (Bild ergebnisse-pc/r17). Hier: Grund und Schrift je Kanal = Extreme
// der 9 Pixel (zwei Striche liegen fast immer darin), Deckung je Kanal; ClearType-Saum, wenn
//  - die Strecke Grund -> Schrift farbig ist (graue Schrift macht der graue Weg) und mindestens zwei Kanäle wechseln,
//  - reiner Grund im Fenster liegt (ein ganzes Pixel), die 5 mittleren Pixel im Kasten Grund..Schrift liegen (keine dritte Farbe),
//  - die Tinte je Kanal über die 9 Pixel gleich ist (ClearType verschiebt die Teilpixel nur) und die Teilpixel-Folge glatt läuft (wie oben).
// Ziel = Grund + mittlere Deckung der wechselnden Kanäle * (Schrift - Grund). Wirkt nur, wo es stärker ist als der 5-Pixel-Weg.
#ifndef ENT_WEIT
#define ENT_WEIT 1        // 0 = Stand vor Runde 17 (Gegenprobe: FREIELUPE_KS="ENT_WEIT=0")
#endif
#ifndef ENT_WT0
#define ENT_WT0 0.25      // Tinte je Kanal: Unterschied (relativ) bis hier gleich ...
#endif
#ifndef ENT_WT1
#define ENT_WT1 0.45      // ... ab hier verschieden (keine ClearType-Schrift)
#endif
float entfaerbeFarbigWeit(float3 w[9], out float3 ziel) {
	float3 c = w[4]; ziel = c;
	float3 lo = w[0], hi = w[0], pd = w[0], ph = w[0];
	float ld = dot(w[0], float3(0.2126, 0.7152, 0.0722)), lh = ld;
	[unroll] for (int i = 1; i < 9; i++) {
		lo = min(lo, w[i]); hi = max(hi, w[i]);
		float l = dot(w[i], float3(0.2126, 0.7152, 0.0722));
		if (l < ld) { ld = l; pd = w[i]; }
		if (l > lh) { lh = l; ph = w[i]; }
	}
	float3 steigt = step(pd, ph);
	float3 A = lerp(hi, lo, steigt), B = lerp(lo, hi, steigt);
	float3 d = B - A, ad = abs(d);
	float dl = max(ad.r, max(ad.g, ad.b));
	if (dl < 0.25) return 0.0;
	float3 u = step(0.35 * dl, ad);
	float nu = u.r + u.g + u.b;
	if (nu < 2.0) return 0.0;
	float farbe = smoothstep(0.3, 0.5, (max(d.r, max(d.g, d.b)) - min(d.r, min(d.g, d.b))) / dl);
	if (farbe <= 0.0) return 0.0;
	float3 dn = d + (1.0 - u);
	float nahA = 1e9; float3 tinte = 0;
	[unroll] for (int j = 0; j < 9; j++) {
		float3 za = abs(w[j] - A); nahA = min(nahA, max(za.r, max(za.g, za.b)));
		tinte += u * ((w[j] - A) / dn);
	}
	float rein = 1.0 - smoothstep(0.02, 0.05, nahA / dl);
	if (rein <= 0.0) return 0.0;
	float aussen = 0, rest = 0;
	[unroll] for (int k = 2; k < 7; k++) {
		float3 cv = (w[k] - A) / dn;
		float3 au = u * max(-cv, cv - 1.0); aussen = max(aussen, max(au.r, max(au.g, au.b)));
		float mk = saturate(dot(u, cv) / nu);
		float3 ab = (1.0 - u) * abs(w[k] - (A + mk * d)); rest = max(rest, max(ab.r, max(ab.g, ab.b)));
	}
	float kasten = (1.0 - smoothstep(0.04, 0.10, aussen)) * (1.0 - smoothstep(0.15, 0.25, rest / dl));
	float tmax = max(lerp(-9.0, tinte.r, u.r), max(lerp(-9.0, tinte.g, u.g), lerp(-9.0, tinte.b, u.b)));
	float tmin = min(lerp(99.0, tinte.r, u.r), min(lerp(99.0, tinte.g, u.g), lerp(99.0, tinte.b, u.b)));
	float gleichT = 1.0 - smoothstep(ENT_WT0, ENT_WT1, (tmax - tmin) / (tmax + 0.5));
	float wechsel = 0, letzte = 0, vor = 0, n = 0;
	[unroll] for (int k2 = 2; k2 < 7; k2++) {
		float3 dk = (w[k2] - A) / dn;
		[unroll] for (int ch = 0; ch < 3; ch++) {
			[branch] if (u[ch] > 0.5) {
				float v = dk[ch];
				if (n > 0.5) {
					float dlt = v - vor;
					float sg = dlt > 0.04 ? 1.0 : (dlt < -0.04 ? -1.0 : 0.0);
					if (sg != 0.0) { if (letzte != 0.0 && sg != letzte) wechsel += 1.0; letzte = sg; }
				}
				vor = v; n += 1.0;
			}
		}
	}
	float glatt = 1.0 - smoothstep(ENT_W0, ENT_W1, wechsel * 14.0 / max(n - 1.0, 1.0));
	float mc = saturate(dot(u, (c - A) / dn) / nu);
	ziel = A + mc * d;
	float3 abw = abs(c - ziel);
	float eigen = smoothstep(ENT_C0, ENT_C1, max(abw.r, max(abw.g, abw.b)));
	return eigen * farbe * rein * kasten * gleichT * glatt;
}

float3 laden(int2 q) { return quelle.Load(int3(clamp(q, int2(0, 0), int2(quellGroesse) - 1), 0)).rgb; }

// Säume entfernen mit 9 Pixeln: 5-Pixel-Weg (grau oder farbig) und der weite farbige Weg, der stärkere gewinnt.
float entfaerbeNeun(float3 w9[9], out float3 ziel) {
	float3 w[5];
	[unroll] for (int k = 0; k < 5; k++) w[k] = w9[k + 2];
	float farbig; float f = entfaerbeBeide(w, ziel, farbig);
#if ENT_WEIT
	[branch] if (f < 0.999) {
		float3 zw; float fw = entfaerbeFarbigWeit(w9, zw);
		if (fw > f) { ziel = zw; f = fw; }
	}
#endif
	return f;
}

float3 entfaerbtAn(int2 q) {
	float3 w[9];
	[unroll] for (int k = 0; k < 9; k++) w[k] = laden(q + int2(k - 4, 0));
	float3 ziel; float f = entfaerbeNeun(w, ziel);
	return lerp(w[4], ziel, f);
}

// Die 4x4 Quellpixel um p (Index y*4+x, linkes oberes Tap = (i - 1)), wenn gewünscht entfärbt.
void holeTaps(int2 i, out float3 t[16]) {
#ifndef LM_MINI   // Mini (allererster Start ohne Zwischenspeicher): ohne Säume-entfernen, übersetzt in Bruchteilen der Zeit
	[branch] if (LUPE_E) {
		[unroll] for (int y = 0; y < 4; y++) {
			float3 r[8];
			[unroll] for (int j = 0; j < 8; j++) r[j] = laden(i + int2(j - 3, y - 1));
			[unroll] for (int x = 0; x < 4; x++) {
				float3 w[5];
				[unroll] for (int k = 0; k < 5; k++) w[k] = r[x + k];
				t[y * 4 + x] = entfaerbeFenster(w);
			}
		}
	} else
#endif
	{
		[unroll] for (int y2 = 0; y2 < 4; y2++)
			[unroll] for (int x2 = 0; x2 < 4; x2++) t[y2 * 4 + x2] = laden(i + int2(x2 - 1, y2 - 1));
	}
}

// Catmull-Rom: scharfe, aber weiche Kanten - besser als bilinear bei Schrift.
float3 bikubisch(float2 f, float3 t[16]) {
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
	float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
	float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
	float2 w3 = f * f * (-0.5 + 0.5 * f);
	float3 s = 0;
	float wx[4] = { w0.x, w1.x, w2.x, w3.x };
	float wy[4] = { w0.y, w1.y, w2.y, w3.y };
	[unroll] for (int y = 0; y < 4; y++)
		[unroll] for (int x = 0; x < 4; x++) s += t[y * 4 + x] * (wx[x] * wy[y]);
	return saturate(s);
}

// ---------- Kantenscharf (Version 2): Kanten als gerade Linienstücke ----------
// Verfahren (in einfachen Worten; Idee wie bei den Pixel-Art-Skalierern xBR/ScaleFX: Kanten als gerade Stücke statt Weichzeichnen,
// hier aber mit gemessener Richtung und Lage statt festen Musterregeln; xBR-Shader von Hyllian, MIT-Lizenz, nur als Vorbild):
//  Vorstufen (einmal je neuem Bildschirmbild, je Quellpixel):
//   1. psKlar:   Quelle, bei Bedarf von ClearType-Säumen befreit -> "klar" (t2)
//   2. psExt:    die zwei Tonfarben A (dunkelstes) und B (hellstes Pixel) im 7x7-Umkreis -> t6/t7
//   3. psMasse:  Zweiton-Gewicht (Foto-Schutz) -> "masse" (t5)
//   4. psModell: je Quellpixel EIN gerades Kantenstück: Richtung aus dem Strukturtensor, dann Helligkeitsprofil QUER zur Kante,
//                gemittelt ENTLANG der Kante (Länge hängt von der Gleichmäßigkeit der Kante ab: gerade Linien lang, Kurven/Ecken kurz).
//                Aus dem Profil werden mit Flächen-Summen (nicht mit Schwellen: unempfindlich gegen die Lage zum Pixelraster)
//                die Lage der Kante (Stufe) oder Mitte und Breite (Strich) berechnet -> "modell" (t3):
//                (nx, ny) Richtung quer zur Kante, (g1, g2) Bereich in Richtung quer, in dem die Tonfarbe B liegt (g1 < g2: Strich/Stufe in B,
//                g1 > g2: B liegt außerhalb von [g2, g1] = Strich in A); nx = ny = 0: keine Kante nah, g1 = +-1 sagt, welche Farbe.
//  Ausgabe: je Ausgabe-Pixel werden die Abstände zu den Kantenstücken der vier nächsten Quellpixel bestimmt und mit geschärften
//   Gewichten gemischt (Zeichen: positiv = Farbe B). Das Vorzeichen entscheidet (smoothstep, ein Ausgabe-Pixel breit) zwischen A und B.
//   So ergeben sich gerade Segmente bei jedem Zoom, scharfe Kanten und - weil das Stück an Pixelmitten mit der Eckenfläche
//   übereinstimmt - Ecken, die Ecken bleiben.
Texture2D klar : register(t2);
Texture2D modell : register(t3);
Texture2D masse : register(t5);
Texture2D farbeA : register(t6);
Texture2D farbeB : register(t7);
Texture2D gerade : register(t14);   // (t13 gehört der Foto-Füllmaske der smarten Invertierung) r: Geradheit der Kante je Quellpixel, g: Ecke-Zelle (R8G8), aus psModell

float4 psKlar(VsAus e) : SV_Target {
	int2 q = int2(e.pos.xy) + regO;
	[branch] if (entfaerben == 0) return float4(laden(q), 0);
	float3 w[9];
	[unroll] for (int k = 0; k < 9; k++) w[k] = laden(q + int2(k - 4, 0));
	float3 ziel;
	float f = entfaerbeNeun(w, ziel);
	return float4(lerp(w[4], ziel, f), f);   // Alpha = Stärke der Entfärbung (ClearType-Pixel: bei grauer Schrift gelten ihre Teilpixel-Extreme in psExt)
}

int2 regRel(int2 q) { return clamp(q - regO, int2(0, 0), regG - 1); }   // Quell-Pixel -> Pixel der Vorstufen-Texturen (am Rand des Gebiets festgehalten)
float2 regUV(float2 p) { return (p - float2(regO)) / float2(regG); }     // Quell-Koordinate -> Textur-Koordinate der Vorstufen-Texturen
float3 klarAt(int2 q) { return klar.Load(int3(regRel(q), 0)).rgb; }

// Die zwei Extremfarben der 7x7-Umgebung: A = dunkelstes, B = hellstes Pixel (nach Helligkeit).
// Dünner Grau-Text bekommt so die volle Tintenfarbe aus dem nächsten kräftigen Strich.
struct ZweiAus { float4 a : SV_Target0; float4 b : SV_Target1; };

float helligkeit(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

// ---------- Ortsnahe Tonfarben (26.10.2026, Lupenvergleich "helle Ränder an Bedienelementen") ----------
// A/B sind das dunkelste/hellste Pixel im Umkreis von KS_ER Pixeln. Auf Flächen mit drei Tönen (Dialoggrund 240, weißes Feld 255, grauer Rahmen)
// rastete kantenscharf deshalb den Dialoggrund neben dem Rahmen auf das Weiß des Felds ein (heller Hof um Optionsfelder, helle Kante neben der
// Auswahlliste, rosa Fleck neben dem blauen Schieberegler: der graue Grund lag quer zur Strecke Blau-Grau). Jetzt nimmt kantenscharf auf jeder Seite
// der Kante die Farbe der nächsten FLACHEN Quellpixel dieser Seite (Pixel, deren Nachbarn dieselbe Farbe haben). Gibt es dort keine (dünne Schrift,
// enge Innenräume), bleiben A/B. Dazu: eine lange, ein Pixel breite waagrechte/senkrechte Linie in eigenem Ton (Unterkante eines Eingabefelds) wird
// genau so gezeichnet, wie sie ist - vorher wurde sie neben Schrift (A = Schwarz) als halb so dünner schwarzer Strich gelesen, daneben grau (Lücken).
// ---------- Foto-Flächen (26.10.2026, Lupenvergleich Kap. 7.1: Briefmarken flächig, weiche Fotokanten mit Doppelrand) ----------
// Feine Muster und weiche Kanten in Fotos sehen für das Zweiton-Modell wie Text aus (zwei Farben, Kanten dazwischen) - kantenscharf rastet dort Hell/Dunkel
// ein (Ölbild, Doppelrand). Ein Foto erkennt man daran, dass fast kein Pixel "glatt" ist (>= 4 von 8 Nachbarn gleich bis auf eine Stufe: JPEG-Rauschen),
// Text und Oberfläche aber überwiegend (Papier, Tinte, Flächen). Foto-Dichte = 1 - Anteil glatter Pixel im 9x9-Umkreis: darunter KS_FO0/1 gilt die Stelle als Foto -> bikubisch.
#ifndef KS_FO_TOL
#define KS_FO_TOL 0.0059      // "gleich bis auf eine Stufe" (1,5 / 255)
#endif
#ifndef KS_FO_KON
#define KS_FO_KON 0.25        // Farbabstand A-B zum Quadrat, ab dem ein Tintenpixel als Text-Beweis zählt (Schwarz-Weiß = 3)
#endif
#ifndef KS_FO0
#define KS_FO0 0.04           // Anteil glatter Pixel im 9x9-Umkreis, unter dem die Stelle voll Foto ist ...
#endif
#ifndef KS_FO1
#define KS_FO1 0.12           // ... und ab dem sie keines mehr ist
#endif
#ifndef KS_FOCT0
#define KS_FOCT0 0.03         // Anteil ClearType-Pixel im 9x9-Umkreis, ab dem die Stelle Text ist (voll bei FOCT1), auch wenn kaum Pixel glatt sind
#endif
#ifndef KS_FOCT1
#define KS_FOCT1 0.08
#endif
#ifndef KS_TON_TOL
#define KS_TON_TOL 0.0125     // "dieselbe Farbe" (größte Kanal-Abweichung, 3 Stufen)
#endif
#ifndef KS_TON_F0
#define KS_TON_F0 0.8         // Flachheit (Anteil gleicher Nachbarn von 8), ab der ein Pixel als Tonfarbe zählt (ganz ab F1). Nicht tiefer: ein 2 Pixel breiter
                              // Schrift-Stamm hat 5 gleiche Nachbarn - er würde sonst in seinem Mittelwert (ClearType: grau) statt in voller Tinte gezeichnet
#endif
#ifndef KS_TON_F1
#define KS_TON_F1 0.95
#endif
#ifndef KS_TON_S2
#define KS_TON_S2 1.0         // Gauß-Gewicht nach Abstand (Quadrat, Quellpixel): die nächsten flachen Pixel zählen
#endif
#ifndef KS_TON_W0
#define KS_TON_W0 0.004       // Gewicht von A/B selbst (Rückfall, wenn keine flachen Pixel in der Nähe sind)
#endif
#ifndef KS_LIN_K
#define KS_LIN_K 0.05         // Linie: beide Nachbarn quer mindestens so viel heller (oder beide dunkler)
#endif
#ifndef KS_LIN_MAX
#define KS_LIN_MAX 0.2        // kurze Linie als Tonfarbe nur, wenn sie sich höchstens so stark von ihren Nachbarn abhebt
#endif
#ifndef KS_LIN_S
#define KS_LIN_S 0.015        // ... und die zwei Seiten verschieden hell (Linie trennt zwei Töne: Feld/Dialoggrund). Gleich helle Seiten (dünne, fast waagrechte
#endif                        // geglättete Linie auf Papier: lange Läufe gleichen Graus) bleiben beim Kantenmodell, sonst würde die Linie grau statt scharf schwarz.
bool ksGleich(float3 a, float3 b) { float3 x = abs(a - b); return max(x.r, max(x.g, x.b)) <= KS_TON_TOL; }
// Flachheit 0..1 (Anteil gleicher Nachbarn). Auch ein Pixel auf einer kurzen (7 Pixel) 1-Pixel-Linie in eigenem Ton, die auf beiden Seiten heller oder
// beiden Seiten dunkler begrenzt ist (Rand einer Schieberegler-Spur), zählt als Tonfarbe. Nicht dagegen die Zwischenreihe einer Stufe (Kante eines
// Balkens zwischen Papier und Tinte): dort ist eine Seite heller und die andere dunkler.
float ksFlachheit(int2 q) {
	float3 c = klarAt(q); float n = 0;
	[unroll] for (int y = -1; y <= 1; y++)
		[unroll] for (int x = -1; x <= 1; x++)
			if (x != 0 || y != 0) n += ksGleich(klarAt(q + int2(x, y)), c) ? 1.0 : 0.0;
	float lc = helligkeit(c);
	[unroll] for (int ax = 0; ax < 2; ax++) {
		int2 la = ax == 0 ? int2(1, 0) : int2(0, 1), qu = int2(la.y, la.x);
		// je Richtung: 3 gleiche Pixel, oder weniger, wenn die Linie an einer ganz anderen Farbe endet (Spur am Schieberegler-Knopf)
		int nl = 0, nr = 0; bool gl = true, gr = true, zl = false, zr = false;
		[unroll] for (int k = 1; k <= 3; k++) {
			float3 cl = klarAt(q - la * k), cr2 = klarAt(q + la * k);
			if (gl) { if (ksGleich(cl, c)) nl++; else { gl = false; zl = abs(helligkeit(cl) - lc) > 0.2; } }
			if (gr) { if (ksGleich(cr2, c)) nr++; else { gr = false; zr = abs(helligkeit(cr2) - lc) > 0.2; } }
		}
		bool ok = (nl == 3 || zl) && (nr == 3 || zr) && nl + nr >= 3;
		float3 su = klarAt(q - qu), sv = klarAt(q + qu);
		float du = helligkeit(su) - lc, dv = helligkeit(sv) - lc;
		ok = ok && ksGleich(klarAt(q - qu * 2), su) && ksGleich(klarAt(q + qu * 2), sv);   // die Seiten sind Flächen, keine Zwischenreihe wie neben einem Schrift-Stamm
		// nur schwache Linien (Rand einer hellen Spur): ein Schrift-Stamm (dunkel gegen Papier) bleibt beim Kantenmodell und bekommt die volle Tinte
		if (ok && abs(du - dv) > KS_LIN_S && max(abs(du), abs(dv)) < KS_LIN_MAX && (min(du, dv) > KS_LIN_K || max(du, dv) < -KS_LIN_K)) n = 8.0;
	}
	return n * 0.125;
}
// 1 = q liegt auf einer langen (17 Pixel, am Linienende 9), 1 Pixel breiten achsparallelen Linie gleicher Farbe zwischen zwei verschiedenen Flächen,
// die beide heller (oder beide dunkler) sind (Unterkante eines Eingabefelds: weißes Feld / Dialoggrund)
float ksLinie(int2 q) {
	float3 c = klarAt(q); float lc = helligkeit(c);
	[unroll] for (int ax = 0; ax < 2; ax++) {
		int2 la = ax == 0 ? int2(1, 0) : int2(0, 1), qu = int2(la.y, la.x);
		// längs: je Richtung bis zu 8 gleiche Pixel; endet die Linie früher, dann an einer ganz anderen Farbe (Ende der Unterkante am Dialoggrund,
		// Spur am Knopf) - zusammen mindestens 9 Pixel
		int nl = 0, nr = 0; bool gl = true, gr = true, zl = false, zr = false;
		[unroll] for (int k = 1; k <= 8; k++) {
			float3 cl = klarAt(q - la * k), cr2 = klarAt(q + la * k);
			if (gl) { if (ksGleich(cl, c)) nl++; else { gl = false; zl = abs(helligkeit(cl) - lc) > 0.2; } }
			if (gr) { if (ksGleich(cr2, c)) nr++; else { gr = false; zr = abs(helligkeit(cr2) - lc) > 0.2; } }
		}
		bool ok = (nl == 8 || zl) && (nr == 8 || zr) && nl + nr >= 8;
		float3 u = klarAt(q - qu), v = klarAt(q + qu);
		const int al = min(nl, 4), ar = min(nr, 4);   // die Seiten laufen innerhalb der Linie mit
		ok = ok && ksGleich(klarAt(q - qu + la * ar), u) && ksGleich(klarAt(q - qu - la * al), u) && ksGleich(klarAt(q + qu + la * ar), v) && ksGleich(klarAt(q + qu - la * al), v);
		ok = ok && ksGleich(klarAt(q - qu * 2), u) && ksGleich(klarAt(q + qu * 2), v);   // die Seiten sind Flächen (Feld, Dialoggrund), keine Zwischenreihe wie neben einem Schrift-Stamm
		float du = helligkeit(u) - lc, dv = helligkeit(v) - lc;
		if (ok && abs(du - dv) > KS_LIN_S && (min(du, dv) > KS_LIN_K || max(du, dv) < -KS_LIN_K)) return 1.0;
	}
	return 0.0;
}

#ifndef KS_CTEXT
#define KS_CTEXT 1        // 1 = ClearType-Pixel liefern ihre Teilpixel-Extreme als Tonfarben (0 = Fehlersuche: nur Pixelmittel)
#endif
// Dirigent Runde 51 (F-Hochgerechnet): Text nicht DPI-fähiger Programme rechnet Windows bei 125-200 % weich hoch (bilinear). Die Farbsäume bleiben, die
// Teilpixel-Struktur nicht: ein Teilpixel-Extrem ist dann KEINE volle Tinte mehr, sondern ein verschmierter Rest. Mit diesen Extremen als Tonfarbe A galten
// die weichen Striche (w, z, M, k) als zu wenig Tinte - kantenscharf zeichnete sie mit Lücken ("zerbrochen", Runde 48). Erkennung: scharfe Schrift springt
// irgendwo im Umkreis fast über die ganze Spanne von einem Pixel zum nächsten (größter waagrechter Sprung / Spanne der Pixelmittel: scharf >= 0,70, 1,5-fach
// hochgerechnet <= 0,56, gemessen mit werkzeug/bruch-messung.py-Quellen). Weiche Umgebung: Tonfarben aus den Pixelmitteln (wie KS_CTEXT = 0).
#ifndef KS_WEICH
#define KS_WEICH 1        // 0 = Stand vor Runde 51 (Gegenprobe)
#endif
#ifndef KS_WS0
#define KS_WS0 0.72       // Sprung / Spanne: bis hier weich (hochgerechnet) ...
#endif
#ifndef KS_WS1
#define KS_WS1 0.80       // ... ab hier scharf (zu hoch eingestuft schadet nicht: scharfe Schrift hat volle Tinte als Pixelmittel)
#endif
#ifndef KS_WEICH_KERN
#define KS_WEICH_KERN 3   // 11.12.2026: so viele 2x2-Tintenkerne im Umkreis KS_WEICH_KR machen die Stelle scharf (0 = Stand 0.2.25)
#endif
#ifndef KS_WEICH_KR
#define KS_WEICH_KR 4
#endif
#ifndef KS_LAUF_LANG
#define KS_LAUF_LANG 17   // Mindestlänge einer Linie in Quellpixeln
#endif
#ifndef KS_LAUF_K
#define KS_LAUF_K 0.15    // 15.12.2026: die Nachbarn quer müssen bei einer LANGEN Linie mindestens so viel heller sein (ein 2 Pixel breiter Schrift-Strich hat eine halbdunkle Flanke: 27 | 42)
#endif
#ifndef KS_LAUF_ABST
#define KS_LAUF_ABST 0.2  // 15.12.2026: die Regel gilt nur, wenn der Querschnitt MINDESTENS so viel heller ist als die Tonfarbe A der Umgebung (grauer Rand neben schwarzer Marke); schwarze Schrift ist selbst A
#endif
#ifndef KS_LAUF
#define KS_LAUF 1         // 14.12.2026: Tonfarben einer dünnen langen Linie aus ihrem Querschnitt (0 = Stand 0.2.25 / Gegenprobe)
#endif
// 1 = q liegt auf einem langen (mindestens KS_LAUF_LANG Pixel) geraden Lauf gleicher Farbe in Richtung lg, der dünn und dunkel ist: beide Nachbarn quer sind deutlich
// heller. Schrift-Stämme sind kürzer (Zeilenhöhe) oder dicker; Ränder, Unterstriche, Trennlinien sind es.
bool ksLangeLinie(int2 q, int2 lg) {
	float3 c = klarAt(q); float lc = helligkeit(c);
	int2 qu = int2(lg.y, lg.x);
	float du = helligkeit(klarAt(q - qu)) - lc, dv = helligkeit(klarAt(q + qu)) - lc;
	[branch] if (!(du > KS_LAUF_K && dv > KS_LAUF_K)) return false;   // nur dunkle Linien (helle Lücken zwischen Teilen eines Buchstabens, z. B. den Punkten eines Umlauts, sind keine)
	int nl = 0, nr = 0; bool gl = true, gr = true;
	[loop] for (int k = 1; k <= KS_LAUF_LANG - 1; k++) {
		[branch] if (gl) { if (ksGleich(klarAt(q - lg * k), c)) nl++; else gl = false; }
		[branch] if (gr) { if (ksGleich(klarAt(q + lg * k), c)) nr++; else gr = false; }
		[branch] if (!gl && !gr) break;
	}
	return nl + nr + 1 >= KS_LAUF_LANG;
}
ZweiAus psExt(VsAus e) {
	int2 q = int2(e.pos.xy) + regO;
	float3 a = klarAt(q), b = a, am = a, bm = a;
	float la = helligkeit(a), lb = la, lam = la, lbm = la, sprung = 0;
	// Bei ClearType-Pixeln (Entfärben-Stärke über 0,5) gelten die Extreme der drei Teilpixel (R, G, B): der Mittelwert eines dünnen Strichs
	// ist nie ganz dunkel (0,2 statt 0), die Tinte wäre sonst zu hell und die Strichbreite aus der Fläche zu groß.
	// Daneben (Runde 51): Extreme der Pixelmittel (am/bm) und der größte waagrechte Sprung der Pixelmittel - für weich hochgerechneten Text.
	[loop] for (int y = -KS_ER; y <= KS_ER; y++) {
		float lv = -1.0;
		[loop] for (int x = -KS_ER; x <= KS_ER; x++) {
			int2 qq = clamp(q + int2(x, y), int2(0, 0), int2(quellGroesse) - 1);
			float4 k = klar.Load(int3(regRel(qq), 0));
			float3 cd = k.rgb, ch = k.rgb; float ld = helligkeit(cd), lh = ld;
			if (lv >= 0.0) sprung = max(sprung, abs(ld - lv));
			lv = ld;
			if (ld < lam) { lam = ld; am = cd; }
			if (ld > lbm) { lbm = ld; bm = cd; }
			[branch] if (KS_CTEXT > 0 && k.a > 0.5) {
				float3 o = quelle.Load(int3(qq, 0)).rgb;
				// nur, wenn der graue Weg entfärbt hat (klar = Mischung mit dem Grau des Originals); farbig entfärbte Pixel (Gelb auf Schwarz) würden sonst grau
				float og = (o.r + o.g + o.b) * (1.0 / 3.0); float3 ab = abs(k.rgb - lerp(o, float3(og, og, og), k.a));
				if (max(ab.r, max(ab.g, ab.b)) < 0.02) {
					float mn = min(o.r, min(o.g, o.b)), mx = max(o.r, max(o.g, o.b));
					cd = float3(mn, mn, mn); ld = mn; ch = float3(mx, mx, mx); lh = mx;
				}
			}
			if (ld < la) { la = ld; a = cd; }
			if (lh > lb) { lb = lh; b = ch; }
		}
	}
	[branch] if (KS_WEICH > 0 && ksTon.w < 1.5) {   // ksTon.w >= 2: altes Verhalten (Gegenproben des Selbsttests) - auch hier unverändert
		float scharf = smoothstep(KS_WS0, KS_WS1, sprung / max(lbm - lam, 1e-4));
		// 11.12.2026 (Befund Rand-Treppen): eine gerade, geglättete Knopfkante (Teilpixel 212 | 141 141 | 198) hat nur "weiche" Sprünge und bekam die
		// helleren Tonfarben der Pixelmittel - an der Rundung daneben (dort scharfe Sprünge) die volle Tinte: an der Grenze eine Helligkeitsstufe.
		// Ein voller Tintenkern aus 2 x 2 gleich dunklen Pixeln nahe der Stelle zeigt eine scharfe Linie/Fläche (weich hochgerechnete Schrift hat keinen) -> scharf.
		[branch] if (KS_WEICH_KERN > 0 && scharf < 0.999 && fmod(ksTon.w, 1.0) < 0.125) {   // ksTon.w + 0,25: Gegenprobe ohne diese Regel
			int kern = 0;
			[loop] for (int ky = -KS_WEICH_KR; ky < KS_WEICH_KR; ky++)
				[loop] for (int kx = -KS_WEICH_KR; kx < KS_WEICH_KR; kx++) {
					const int2 p = clamp(q + int2(kx, ky), int2(0, 0), int2(quellGroesse) - 2);
					const float l00 = helligkeit(klarAt(p)), l10 = helligkeit(klarAt(p + int2(1, 0))), l01 = helligkeit(klarAt(p + int2(0, 1))), l11 = helligkeit(klarAt(p + int2(1, 1)));
					kern += max(max(l00, l10), max(l01, l11)) <= lam + KS_TON_TOL ? 1 : 0;
				}
			if (kern >= KS_WEICH_KERN) scharf = 1.0;
		}
		a = lerp(am, a, scharf); b = lerp(bm, b, scharf);
	}
	// 14.12.2026 (Flimmern an der Schreibmarke): Eine dünne lange Linie (Rand eines Eingabefelds) nahm ihre dunkle Tonfarbe A aus dem 17 x 17-Umkreis - dort liegt die
	// blinkende Schreibmarke (1 Pixel breit, voll schwarz, 2 Pixel unter dem Rand): bei sichtbarer Marke wurde der Rand auf 17 Quellpixeln Breite schwarz und dünn
	// gezeichnet, bei unsichtbarer grau und breit. (Die Kachel-Rechnung war unschuldig: Rechteck = ganze Kachel = direkt, gemessen.) Jetzt gilt für eine solche Linie
	// und ihre beiden Nachbarzeilen/-spalten nur der Querschnitt (3 Pixel) als Tonfarben - die Linie hat ihren Ton in sich, nicht in einem Gegenstand daneben.
	[branch] if (KS_LAUF > 0 && fmod(ksTon.w, 0.25) < 0.03125) {
		// ksTon.w + 0,0625: Gegenprobe ohne diese Regel (FREIELUPE_VOR_14DEZ)
		[loop] for (int ax = 0; ax < 2; ax++) {
			int2 lg = ax == 0 ? int2(1, 0) : int2(0, 1), qu = int2(lg.y, lg.x);
			float3 c0 = klarAt(q), u = klarAt(q - qu), v = klarAt(q + qu);
			[branch] if (ksLangeLinie(q, lg) || ksLangeLinie(q - qu, lg) || ksLangeLinie(q + qu, lg)) {
				float3 la3 = c0, lb3 = c0;
				if (helligkeit(u) < helligkeit(la3)) la3 = u;
				if (helligkeit(v) < helligkeit(la3)) la3 = v;
				if (helligkeit(u) > helligkeit(lb3)) lb3 = u;
				if (helligkeit(v) > helligkeit(lb3)) lb3 = v;
				// Schrift ist selbst die dunkelste Farbe der Umgebung: Querschnitt gleich A -> nichts ändern (Strich eines p, l, I ...)
				[branch] if (KS_LAUF_ABST <= 0.0 || helligkeit(la3) > helligkeit(a) + KS_LAUF_ABST) { a = la3; b = lb3; }
				break;
			}
		}
	}
	ZweiAus o; o.a = float4(a, ksFlachheit(q)); o.b = float4(b, ksLinie(q)); return o;
}

// Wie "zweitönig" ist die Umgebung (0 = Foto/Verlauf/Rauschen, 1 = Text/Linie/Symbol mit hohem Kontrast)?
// extrem = Anteil der Pixel nahe einer der zwei Extremfarben (Text: meist über 60 %, Foto/Rauschen: unter 50 %),
// abstand = Entfernung der Pixel zur Strecke A-B (viele verschiedene Farben), kontrast = Mindest-Farbabstand von A und B.
float2 zweitonGewicht(float3 t[16], float3 A, float3 d, float ct) {
	float dd = dot(d, d), laenge = sqrt(dd);
	float extrem = 0, abstand = 0, mitte = 0;
	[unroll] for (int i4 = 0; i4 < 16; i4++) {
		float pp = saturate(dot(t[i4] - A, d) / (dd + 1e-6));
		extrem += min(pp, 1.0 - pp) < 0.2 ? 1.0 : 0.0;
		mitte += 4.0 * pp * (1.0 - pp);
		abstand += length(t[i4] - A - pp * d) / (laenge + 1e-4);
	}
	extrem *= 1.0 / 16.0; abstand *= 1.0 / 16.0; mitte *= 1.0 / 16.0;
	float gew = smoothstep(KS_M0, KS_M1, extrem) * (1.0 - smoothstep(KS_MM0, KS_MM1, mitte)) * (1.0 - smoothstep(KS_R0, KS_R1, abstand)) * smoothstep(KS_K0, KS_K1, laenge);
	// ClearType-Pixel (Farbsäume eines grauen Texts) sind der sicherste Beweis für Text: dann zählen die Zwischenwerte des Pixelmittels nicht als Foto
	gew = max(gew, smoothstep(KS_CT0, KS_CT1, ct) * smoothstep(KS_K0, KS_K1, laenge));
#ifdef KS_DEBUGM
	if (KS_DEBUGM == 1) gew = smoothstep(KS_M0, KS_M1, extrem);
	if (KS_DEBUGM == 2) gew = 1.0 - smoothstep(KS_MM0, KS_MM1, mitte);
	if (KS_DEBUGM == 3) gew = 1.0 - smoothstep(KS_R0, KS_R1, abstand);
	if (KS_DEBUGM == 4) gew = smoothstep(KS_K0, KS_K1, laenge);
#endif
	float binaer = 1.0 - smoothstep(KS_B0, KS_B1, mitte);   // 1 = reine Zweifarben-Quelle (ohne Glättung gezeichnet), 0 = mit Kantenglättung (Grauwerte an den Kanten)
	return float2(gew, binaer);
}

float4 psMasse(VsAus e) : SV_Target {
	int2 q = int2(e.pos.xy) + regO;
	float3 t[16];
	[unroll] for (int y = 0; y < 4; y++)
		[unroll] for (int x = 0; x < 4; x++) t[y * 4 + x] = klarAt(q + int2(x - 1, y - 1));
	float ct = 0;
	[unroll] for (int y3 = 0; y3 < 4; y3++)
		[unroll] for (int x3 = 0; x3 < 4; x3++) ct += klar.Load(int3(regRel(q + int2(x3 - 1, y3 - 1)), 0)).a > 0.5 ? 1.0 : 0.0;
	float3 A = farbeA.Load(int3(q - regO, 0)).rgb, d = farbeB.Load(int3(q - regO, 0)).rgb - A;
	float2 g = zweitonGewicht(t, A, d, ct * (1.0 / 16.0));
	// Dünne geglättete Schrift hat in 4x4 Pixeln oft kaum Pixel in Tinten- oder Papierfarbe (alles Zwischenwerte): dasselbe Maß über KS_GW x KS_GW Pixel
	// (dort ist meist viel Papier), zählt als Text, wenn es dort zweitönig aussieht.
	{
		float dd = dot(d, d), laenge = sqrt(dd), ex = 0, mi = 0, ab = 0;
		[unroll] for (int y4 = 0; y4 < KS_GW; y4++)
			[unroll] for (int x4 = 0; x4 < KS_GW; x4++) {
				float3 c = klarAt(q + int2(x4, y4) - KS_GW / 2 + 1);
				float pp = saturate(dot(c - A, d) / (dd + 1e-6));
				ex += min(pp, 1.0 - pp) < 0.2 ? 1.0 : 0.0; mi += 4.0 * pp * (1.0 - pp); ab += length(c - A - pp * d) / (laenge + 1e-4);
			}
		ex *= 1.0 / float(KS_GW * KS_GW); mi *= 1.0 / float(KS_GW * KS_GW); ab *= 1.0 / float(KS_GW * KS_GW);
		float gew6 = smoothstep(KS_M0, KS_M1, ex) * (1.0 - smoothstep(KS_MM0, KS_MM1, mi)) * (1.0 - smoothstep(KS_R0, KS_R1, ab)) * smoothstep(KS_K0, KS_K1, laenge);
		g.x = max(g.x, gew6);
	}
	// Foto-Fläche (Vorstufe): dieses Pixel ist "glatt", wenn mindestens 4 der 8 Nachbarn bis auf eine Stufe gleich sind (Papier, Tinte, Flächen der Oberfläche;
	// in Fotos fast nie: JPEG-Rauschen). psModell mittelt das über 9x9 Pixel zur Glatt-Dichte (Foto = fast nichts glatt).
	float glatt = 0;
	[unroll] for (int fk = 0; fk < 16; fk++) {
		float3 x = abs(t[fk] - t[5]);
		if (fk != 5 && fk % 4 < 3 && fk / 4 < 3 && max(x.r, max(x.g, x.b)) <= KS_FO_TOL) glatt += 1.0;
	}
	// a = Beweis für Text: ClearType-Pixel (entfärbt) oder Tintenpixel (genau die Farbe von A oder B der Umgebung bei starkem Kontrast: Text über einem Foto hat
	// seine Farbe genau, das Rauschen des Fotos nie). Dann ist es kein Foto, auch wenn kaum Pixel glatt sind.
	float3 xa = abs(t[5] - A), xb = abs(t[5] - A - d);
	bool tinte = dot(d, d) > KS_FO_KON && (max(xa.r, max(xa.g, xa.b)) <= KS_FO_TOL || max(xb.r, max(xb.g, xb.b)) <= KS_FO_TOL);
	return float4(g, glatt >= 4.0 ? 1.0 : 0.0, (klar.Load(int3(regRel(q), 0)).a > 0.5 || tinte) ? 1.0 : 0.0);
}

// Lauf gleicher Seite (über/unter 0,5) ab Index j0 in Richtung dir: letzter Index im Lauf, ob er vor dem Fensterrand endet (zu) und die Stelle u des Übergangs.
void lauf(float pn[KS_NP], int j0, int dir, bool seite, out int jEnde, out bool zu, out float u) {
	jEnde = j0; zu = false; u = 0.0;
	bool go = true;
	[unroll] for (int i = 1; i < KS_NP; i++) {
		int jj = j0 + dir * i;
		if (go) {
			if (jj < 0 || jj > KS_NP - 1) go = false;
			else if ((pn[jj] > 0.5) == seite) jEnde = jj;
			else {
				go = false; zu = true;
				int ja = jj - dir;
				float t = (0.5 - pn[jj]) / (pn[ja] - pn[jj]);
				u = KS_UMIN + 0.5 * (float(jj) + t * float(ja - jj));
			}
		}
	}
}

float4 stufeModell(float e, bool bLinks, float2 n) { return bLinks ? float4(-n, -e, 6.0) : float4(n, e, 6.0); }

// Strich der Seite sc (true = Tonfarbe B) im Lauf ja..jb: Fläche des Ausschlags gegen die Ebene (A-Strich: 1 - p, B-Strich: p).
// Der Ausschlag reicht vom Lauf nach außen, solange er sich nicht wieder hebt (nächster Strich) und über der Rauschgrenze bleibt.
float4 strichModell(float prof[KS_NP], int ja0, int jb0, bool sc, float2 n, float wc, float skala) {
	float dv[KS_NP];
	[unroll] for (int j3 = 0; j3 < KS_NP; j3++) dv[j3] = clamp(sc ? prof[j3] : 1.0 - prof[j3], 0.0, 1.2);
	int a = ja0, b = jb0;
	bool ga = true, gb = true;
	[unroll] for (int j4 = 1; j4 < KS_NP; j4++) {
		int ja = ja0 - j4, jb = jb0 + j4;
		if (ga && ja >= 0 && dv[max(ja, 0)] > KS_RT && dv[max(ja, 0)] <= dv[clamp(ja + 1, 0, KS_NP - 1)] + 0.03) a = ja; else ga = false;
		if (gb && jb <= KS_NP - 1 && dv[min(jb, KS_NP - 1)] > KS_RT && dv[min(jb, KS_NP - 1)] <= dv[clamp(jb - 1, 0, KS_NP - 1)] + 0.03) b = jb; else gb = false;
	}
	float m = 0.0, mu = 0.0;
	[unroll] for (int j5 = 0; j5 < KS_NP; j5++) {
		if (j5 >= a && j5 <= b) { m += dv[j5]; mu += dv[j5] * (KS_UMIN + 0.5 * float(j5)); }
	}
	float breite = clamp(m * 0.5, max(wc - KS_WX, 0.08), wc + KS_WX);   // Fläche, aber nicht weit weg von der Breite an der Schwelle (Kreuzungen, dichte Schrift)
	float mitteU = mu / max(m, 1e-4);
	if (breite < KS_WMIN) return float4(0, 0, sc ? -1.0 : 1.0, 0);   // Strich dünner als ein Bruchteil eines Pixels: Rauschen, kein Strich (die Umgebung zählt)
	float halb = 0.5 * breite * skala;
	return sc ? float4(n, mitteU - halb, mitteU + halb) : float4(n, mitteU + halb, mitteU - halb);
}

// Rechter Winkel achsparalleler Kanten in der 2x2-Zelle (t[5], t[6], t[9], t[10]): siehe v2Deckung. Rückgabe: ja/nein, Lage der Spitze und ihre Farbe.
bool eckeSuche(float3 t[16], float3 A, float3 d, out float eckeX, out float eckeY, out bool eckeB) {
	float invd = 1.0 / (dot(d, d) + 1e-6);
	bool ecke = false; eckeX = 0; eckeY = 0; eckeB = false;
	{
		bool sp[16]; float rein = 1.0;   // rein: alle Pixel nahe einer der zwei Tonfarben (ungeglättete Quelle) - nur dort gilt der Pixelrand als genaue Kante
		[unroll] for (int k = 0; k < 16; k++) { float sk = dot(t[k] - A, d) * invd; sp[k] = sk > 0.5; rein = min(rein, 1.0 - smoothstep(ksTon.z > 0.5 ? 0.12 : KS_RE0, ksTon.z > 0.5 ? 0.25 : KS_RE1, min(abs(sk), abs(sk - 1.0)))); }   // ksTon.z: alte Schwellen (nur Gegenprobe)
		int nB = (sp[5] ? 1 : 0) + (sp[6] ? 1 : 0) + (sp[9] ? 1 : 0) + (sp[10] ? 1 : 0);
		if (nB == 1 || nB == 3) {
			bool tp = nB == 1;   // Farbe der Spitze (true = B)
			int tx = (sp[5] == tp || sp[9] == tp) ? 0 : 1;
			int ty = (sp[5] == tp || sp[6] == tp) ? 0 : 1;
			int ox = tx == 0 ? 0 : 3, oy = ty == 0 ? 0 : 3;
			bool v1 = sp[oy * 4 + 1 + tx] == tp && sp[oy * 4 + 2 - tx] != tp;       // senkrechte Kante geht über die Zelle hinaus
			bool v2 = sp[(1 + ty) * 4 + ox] == tp && sp[(2 - ty) * 4 + ox] != tp;   // waagrechte Kante ebenso
			// Neubau 28.11. (Laptop, 100 % Skalierung): dünne Schrift hat 1 Pixel breite Striche, deren Bögen (s, c, g) oft "rein" sind und hier wie Ecken
			// aussahen - das gab eckige Kerben und Haken. Ecke nur, wenn das Objekt an der Spitze mindestens 2 Pixel dick ist: das Pixel diagonal hinter der
			// Spitze (Ecke des 4x4) hat ihre Farbe. Balken, Kästen, dicke Schrift bleiben eckig. KS_ECKE_DICK 0 = alte Regel (Gegenprobe).
			bool dick = KS_ECKE_DICK < 0.5 || ksTon.z > 0.5 || sp[oy * 4 + ox] == tp;   // ksTon.z: alte Ecken-Regel ganz (Gegenprobe)
			// Dirigent Runde 13: Winkel, deren Gegenfarbe (die drei anderen Pixel) nur einen Pixel breite Arme hat (Querbalken von H/E/F in 1-Bit-Schrift),
			// gehen übers Raster wie der Rest der Schrift: der exakte Viertelraum stieß dort an das (gerundete) Raster und gab dunkle Kerben + Keile.
			bool arme = KS_ECKE_ARM < 0.5 || ksTon.z > 0.5 || (sp[(ty == 0 ? 3 : 0) * 4 + 1 + tx] != tp && sp[(1 + ty) * 4 + (tx == 0 ? 3 : 0)] != tp);
			if (v1 && v2 && dick && arme && KS_ECKE > 0.5 && rein > 0.5) { ecke = true; eckeX = tx == 0 ? -1.0 : 1.0; eckeY = ty == 0 ? -1.0 : 1.0; eckeB = tp; }
		}
	}
	return ecke;
}

static float gGerade = 1.0;   // Nebenergebnis von modellBerechnen: Geradheit der Kante (1 = gerade oder keine Kante)
float4 modellBerechnen(VsAus e) {
	int2 q = int2(e.pos.xy) + regO;
	float3 A = farbeA.Load(int3(q - regO, 0)).rgb, B = farbeB.Load(int3(q - regO, 0)).rgb;
	float3 d = B - A; float dd = dot(d, d);
	float inv = 1.0 / (dd + 1e-6);
	float skala = lerp(KS_WA, 1.0, masse.Load(int3(q - regO, 0)).g);   // Striche geglätteter Quellen (Grau-/ClearType-Text) etwas schmaler: sie sind in der Quelle schon dunkler gerechnet
	float sM = saturate(dot(klarAt(q) - A, d) * inv);
	float4 flach = float4(0, 0, sM > 0.5 ? 1.0 : -1.0, 0);
	if (dd < 0.0025) return float4(0, 0, 1.0, 0);
	// Richtung der Kante: Hauptachse der Lage der Kantenpixel (Gradientenstärke als Gewicht, Gaußfenster Radius 3).
	// Die Lage ist treuer als die Richtung des Gradienten: der Gradient von Treppenstufen ist zur Diagonalen verzerrt (30 Grad -> ~47 Grad).
	float sv[KS_TW][KS_TW];
	[loop] for (int y = 0; y < KS_TW; y++)
		[loop] for (int x = 0; x < KS_TW; x++) sv[y][x] = saturate(dot(klarAt(q + int2(x - KS_TR, y - KS_TR)) - A, d) * inv);
	// Zwei Wege: (1) groß: Hauptachse der Lage der Kantenpixel (Gaußfenster Radius 3) - richtig für lange einzelne Kanten, (2) klein:
	// Strukturtensor der Gradienten (Fenster Radius 2) - richtig bei dichter Schrift (zwei parallele Striche sehen für (1) wie ein
	// querliegender Streifen aus). Ist die Kante im großen Fenster gleichmäßig (ein Strich ohne Nachbarn), zählt (1), sonst (2).
	float wsum = 0, mx = 0, my = 0, sxx = 0, syy = 0, sxy = 0, jxx = 0, jyy = 0, jxy = 0;
	[loop] for (int y2 = 1; y2 < KS_TW - 1; y2++) {
		[loop] for (int x2 = 1; x2 < KS_TW - 1; x2++) {
			float gx = 0.5 * (sv[y2][x2 + 1] - sv[y2][x2 - 1]), gy = 0.5 * (sv[y2 + 1][x2] - sv[y2 - 1][x2]);
			float fx = float(x2 - KS_TR), fy = float(y2 - KS_TR), r2 = fx * fx + fy * fy;
			float w = exp(-0.5 * r2 / (KS_SIGMAT * KS_SIGMAT)) * sqrt(gx * gx + gy * gy);
			wsum += w; mx += w * fx; my += w * fy; sxx += w * fx * fx; syy += w * fy * fy; sxy += w * fx * fy;
			float wk = exp(-0.5 * r2 / (KS_SIGMAK * KS_SIGMAK));
			jxx += wk * gx * gx; jyy += wk * gy * gy; jxy += wk * gx * gy;
		}
	}
	if (wsum < KS_E0) return flach;
	float iw = 1.0 / wsum;
	mx *= iw; my *= iw;
	sxx = sxx * iw - mx * mx; syy = syy * iw - my * my; sxy = sxy * iw - mx * my;
	float cohG = sqrt((sxx - syy) * (sxx - syy) + 4.0 * sxy * sxy) / (sxx + syy + 1e-6);
	float cohT = sqrt((jxx - jyy) * (jxx - jyy) + 4.0 * jxy * jxy) / (jxx + jyy + 1e-6);
	// Richtungen (als doppelter Winkel gemischt):
	//  vA: achsparallele, gerade Kante (Tensor sehr gleichmäßig, Gradienten nur in x oder nur in y): genau waagrecht/senkrecht - so drehen sich die
	//      Richtungen nahe einer Ecke nicht zur Diagonalen und Striche bleiben senkrecht.
	//  vG: einzelne schräge Kante (Hauptachse der Lage der Kantenpixel): trifft die wahre Richtung, der Gradient von Treppenstufen nicht
	//      (30 Grad -> ~47 Grad).
	//  vT: sonst der Tensor aus dem kleinen Fenster (dichte Schrift, Krümmung).
	float achs = abs(jxy) / (jxx + jyy + 1e-6);
	float wA = smoothstep(KS_T0, KS_T1, cohT) * (1.0 - smoothstep(KS_SNAP, 2.0 * KS_SNAP, achs));
	float wG = (1.0 - wA) * smoothstep(KS_A0, KS_A1, cohG);
	gGerade = smoothstep(KS_G0, KS_G1, cohG);
	float2 vT = -float2(jxx - jyy, 2.0 * jxy), vA = -float2(jxx - jyy, 0.0), vG = float2(sxx - syy, 2.0 * sxy);
	vT = (length(vT) > 1e-6 ? normalize(vT) : float2(1, 0)); vA = (length(vA) > 1e-6 ? normalize(vA) : float2(1, 0)); vG = (length(vG) > 1e-6 ? normalize(vG) : float2(1, 0));
	float2 vm = wA * vA + wG * vG + (1.0 - wA - wG) * vT;
	float th = 0.5 * atan2(vm.y, vm.x);          // Richtung ENTLANG der Kante
	float2 tg = float2(cos(th), sin(th));
	float2 n = float2(-tg.y, tg.x);
	float coh = wA * cohT + wG * cohG + (1.0 - wA - wG) * cohT * KS_KS;
	float K = lerp(KS_KMIN, KS_KMAX, smoothstep(KS_C0, KS_C1, coh));
	// Profil quer zur Kante (KS_NP Werte, u = -KS_UH/2 .. +KS_UH/2 in Schritten von 0,5), entlang der Kante gemittelt.
	// Gewichtet wird zweifach: Gauß entlang der Kante (Länge K) und nach Ähnlichkeit des Profils mit dem in der Mitte (so reicht die
	// Mittelung nie über das Ende eines Strichs, eine Ecke oder einen Nachbarn hinaus: Enden und Ecken bleiben scharf).
	float prof[KS_NP], pc[KS_NP], summe[KS_NP];
	float2 mitte = float2(q - regO) + 0.5;   // in Pixeln des Gebiets (für die Texturen)
	float2 rq = 1.0 / float2(regG);
	[loop] for (int j = 0; j < KS_NP; j++) {
		float u = KS_UMIN + 0.5 * float(j);
		pc[j] = saturate(dot(klar.SampleLevel(weich, (mitte + n * u) * rq, 0).rgb - A, d) * inv);
		summe[j] = pc[j];
	}
	float ws = 1.0;
	[loop] for (int kk = -KS_NK; kk <= KS_NK; kk++) {
		if (kk == 0) continue;
		float k = 0.5 * float(kk);
		float wg = exp(-2.0 * k * k / (K * K)) * saturate((K - abs(k)) * 2.0 + 1.0);
		if (wg > 0.0) {
			float tk[KS_NP]; float d2 = 0;
			[loop] for (int j6 = 0; j6 < KS_NP; j6++) {
				float u = KS_UMIN + 0.5 * float(j6);
				tk[j6] = saturate(dot(klar.SampleLevel(weich, (mitte + tg * k + n * u) * rq, 0).rgb - A, d) * inv);
				d2 += (tk[j6] - pc[j6]) * (tk[j6] - pc[j6]);
			}
			float w = wg * exp(-d2 / KS_BIL);
			[loop] for (int j7 = 0; j7 < KS_NP; j7++) summe[j7] += w * tk[j7];
			ws += w;
		}
	}
	[unroll] for (int j8 = 0; j8 < KS_NP; j8++) prof[j8] = summe[j8] / max(ws, 1e-4);
	// Das Stück um die Pixelmitte (u = 0): Das Profil wird auf seine eigene Spanne bezogen (dünne, helle Striche bleiben so Striche),
	// dann der Lauf gleicher Seite (über/unter 0,5) um die Mitte gesucht. Ist er an einer Seite offen (reicht bis zum Fensterrand), ist es eine Stufe,
	// sonst ein Strich (Lauf zwischen zwei Übergängen): Breite und Mitte aus der Fläche (Masse) des Ausschlags, nicht aus der Schwelle.
	float pmin = 1.0, pmax = 0.0;
	[unroll] for (int j0 = 0; j0 < KS_NP; j0++) { pmin = min(pmin, prof[j0]); pmax = max(pmax, prof[j0]); }
	float cn = pmax - pmin;
	if (cn < KS_P0) return float4(0, 0, prof[KS_UH] > 0.5 ? 1.0 : -1.0, 0);
	float pn[KS_NP];
	[unroll] for (int j1 = 0; j1 < KS_NP; j1++) pn[j1] = (prof[j1] - pmin) / cn;
	bool sc = pn[KS_UH] > 0.5;
	int jl, jr; bool zuL, zuR; float uL, uR;
	lauf(pn, KS_UH, -1, sc, jl, zuL, uL);
	lauf(pn, KS_UH, 1, sc, jr, zuR, uR);
	if (!zuL && !zuR) return float4(0, 0, sc ? 1.0 : -1.0, 0);
	if (zuL && zuR) {
		if (uR - uL < KS_WT) return strichModell(prof, jl, jr, sc, n, uR - uL, skala);
		return -uL < uR ? stufeModell(uL, !sc, n) : stufeModell(uR, sc, n);   // breiter Streifen: Stufe an der näheren Kante
	}
	int j2; bool zu2; float u2;
	if (zuR) { // offen nach links: was liegt hinter der Kante?
		lauf(pn, jr + 1, 1, !sc, j2, zu2, u2);
		if (zu2 && u2 - uR < KS_WT) return strichModell(prof, jr + 1, j2, !sc, n, u2 - uR, skala);
		return stufeModell(uR, sc, n);
	}
	lauf(pn, jl - 1, -1, !sc, j2, zu2, u2);
	if (zu2 && uL - u2 < KS_WT) return strichModell(prof, j2, jl - 1, !sc, n, uL - u2, skala);
	return stufeModell(uL, !sc, n);
}

struct ModellAus { float4 m : SV_Target0; float4 g : SV_Target1; };
ModellAus psModell(VsAus e) {
	ModellAus o; o.m = modellBerechnen(e);
	// g.x: Geradheit der Kante; g.y: 1, wenn die 2x2-Zelle mit diesem Pixel links oben ein rechter Winkel achsparalleler Kanten ist (siehe eckeSuche)
	int2 q = int2(e.pos.xy) + regO;
	float3 t[16];
	[unroll] for (int y = 0; y < 4; y++)
		[unroll] for (int x = 0; x < 4; x++) t[y * 4 + x] = klarAt(q + int2(x - 1, y - 1));
	float3 A = farbeA.Load(int3(q - regO, 0)).rgb, B = farbeB.Load(int3(q - regO, 0)).rgb;
	float ex, ey; bool eb;
	// g.z: Anteil glatter Pixel (siehe psMasse) im 9x9-Umkreis; Fotos mit Rauschen haben fast keine (unter ~10 %), Text und Oberfläche viele
	float glatt = 0, ctn = 0;
	[loop] for (int fy = -4; fy <= 4; fy++)
		[loop] for (int fx = -4; fx <= 4; fx++) { float4 mm = masse.Load(int3(regRel(q + int2(fx, fy)), 0)); glatt += mm.b; ctn += mm.a; }
	float eckeZelle = dot(B - A, B - A) > 0.0025 && eckeSuche(t, A, B - A, ex, ey, eb) ? 1.0 : 0.0;
	// Neubau 28.11. (Laptop, 100 % Skalierung): die Ecke gilt nur, wenn BEIDE Kanten von der Spitze aus noch KS_ECKE_LANG Pixel gerade weiterlaufen
	// (Rahmen, Kästen, Balken). Strichenden und Bögen von Schrift (2 Pixel breit) waren sonst eckig mit hellen Punkten an den Spitzen (s, c, l, F).
	[branch] if (eckeZelle > 0.5 && KS_ECKE_LANG > 0 && ksTon.z < 0.5) {   // ksTon.z: alte Ecken-Regel ganz (Gegenprobe)
		float3 d = B - A; float invd = 1.0 / (dot(d, d) + 1e-6);
		int2 dir = int2(ex < 0.0 ? -1 : 1, ey < 0.0 ? -1 : 1);
		int2 spitze = q + int2(ex < 0.0 ? 0 : 1, ey < 0.0 ? 0 : 1);
		[loop] for (int k = 2; k <= KS_ECKE_LANG; k++) {
			bool senk = (dot(klarAt(spitze + int2(0, k * dir.y)) - A, d) * invd > 0.5) == eb && (dot(klarAt(spitze + int2(-dir.x, k * dir.y)) - A, d) * invd > 0.5) != eb;
			bool waag = (dot(klarAt(spitze + int2(k * dir.x, 0)) - A, d) * invd > 0.5) == eb && (dot(klarAt(spitze + int2(k * dir.x, -dir.y)) - A, d) * invd > 0.5) != eb;
			if (!senk || !waag) { eckeZelle = 0.0; break; }
		}
	}
	o.g = float4(gGerade, eckeZelle, glatt * (1.0 / 81.0), ctn * (1.0 / 81.0));   // z: Anteil glatter Pixel, w: Anteil ClearType-Pixel
	return o;
}

// Vorzeichenbehafteter Abstand (Quellpixel) vom Punkt r (relativ zur Pixelmitte) zum Kantenstück des Modells: positiv = Farbe B.
float modellAbstand(float4 m, float2 r, float pol) {
	if (dot(m.xy, m.xy) < 0.25) return pol * KS_C;   // keine Kante nah: das Pixel selbst entscheidet (seine Farbe im Rahmen A-B des Ausgabe-Pixels)
	float u = dot(m.xy, r);
	return m.z <= m.w ? min(u - m.z, m.w - u) : max(m.w - u, u - m.z);
}

// Abstand an der Stelle f (Quellpixel innerhalb der Zelle), gemischt aus den Kantenstücken der vier nächsten Quellpixel
float mischAbstand(float4 m00, float4 m10, float4 m01, float4 m11, float4 pol, float2 f) {
	float p00 = modellAbstand(m00, f, pol.x), p10 = modellAbstand(m10, f - float2(1, 0), pol.y);
	float p01 = modellAbstand(m01, f - float2(0, 1), pol.z), p11 = modellAbstand(m11, f - float2(1, 1), pol.w);
	float w00 = pow(max((1.0 - f.x) * (1.0 - f.y), 0.0), KS_GAM), w10 = pow(max(f.x * (1.0 - f.y), 0.0), KS_GAM), w01 = pow(max((1.0 - f.x) * f.y, 0.0), KS_GAM), w11 = pow(max(f.x * f.y, 0.0), KS_GAM);
	return (w00 * p00 + w10 * p10 + w01 * p01 + w11 * p11) / (w00 + w10 + w01 + w11 + 1e-6);
}

// Abstand im Viertelraum der Ecke: Spitze links/oben (-1) bzw. rechts/unten (+1); Zellgrenzen bei 0,5. Positiv = Farbe B.
float eckeAbstand(float2 f, float sx, float sy, bool spitzeB) {
	float r = min(sx * (f.x - 0.5), sy * (f.y - 0.5));   // positiv im Viertelraum der Spitze
	return spitzeB ? r : -r;
}

// Kantenglättung: genaue Flächen-Überdeckung des Ausgabe-Pixels (Quadrat der Seite 1/zoom) durch die Halbebene phi > 0;
// (gx, gy) = Änderung von phi je Ausgabe-Pixel in x und y. Rückgabe: Anteil Farbe B (0..1).
float flaecheAnteil(float phi, float gx, float gy) {
	float gl = sqrt(gx * gx + gy * gy);
	if (gl < 1e-5 * (1.0 / zoom)) return phi > 0.0 ? 1.0 : 0.0;
	float a = abs(gx) / gl, b = abs(gy) / gl;
	float amax = max(a, b), amin = min(a, b);
	float dd0 = phi / gl;   // Abstand der Pixelmitte zur Kante in Ausgabe-Pixeln (gl = Änderung von phi je Ausgabe-Pixel)
	float t = abs(dd0) / max(KS_AA, 0.01), hh = 0.5 * (a + b);
	float anteil;
	if (t >= hh) anteil = 0.0;
	else if (t >= 0.5 * (amax - amin)) { float sx = hh - t; anteil = sx * sx / (2.0 * max(a * b, 1e-6)); }
	else anteil = 0.5 - t / max(amax, 1e-6);   // Fläche auf der "anderen" Seite
	return dd0 > 0.0 ? 1.0 - anteil : anteil;
}

// ---------- Teilpixel-Raster (Super-Auflösung) für geglätteten Text ----------
// Geglättete Schrift (Graustufen, ClearType) ist mit Flächenanteilen gezeichnet: der Wert eines Quellpixels ist der Tintenanteil in seinem Quadrat.
// Das Verfahren sucht ein feineres Raster (KS_S x KS_S Teilpixel je Quellpixel), dessen Mittelwert je Quellpixel wieder die Quellwerte ergibt
// ("Rückrechnung", iterative back-projection), und schiebt es dabei zu Tinte oder Papier und glättet es ein wenig. So werden dünne Striche und
// kleine Innenräume (e, a, o) wiederhergestellt, die jede reine Interpolation zuschmiert. Die Ausgabe-Kante ist die Linie "Wert = 0,5"
// des bikubisch gelesenen Rasters, ihre Schärfe (Kantenglättung) folgt aus dem Gefälle dort.
//  psSrT:        Deckung t je Quellpixel (0 = Tonfarbe A, 1 = Tonfarbe B) -> srT
//  psSrInit:     Raster aus t (bikubisch) -> srG
//  je Durchgang: psSrFehler (t - Mittel des Rasters je Quellpixel -> srE), psSrUpdate (Raster + KS_LAM * Fehler), psSrGlaetten (Schieben + Glätten)
Texture2D srT : register(t4);
Texture2D srG : register(t8);
Texture2D srE : register(t9);

void crWeights(float f, out float w[4]) { w[0] = f * (-0.5 + f * (1.0 - 0.5 * f)); w[1] = 1.0 + f * f * (-2.5 + 1.5 * f); w[2] = f * (0.5 + f * (2.0 - 1.5 * f)); w[3] = f * f * (-0.5 + 0.5 * f); }
void crAbleitung(float f, out float w[4]) { w[0] = -0.5 + f * (2.0 - 1.5 * f); w[1] = f * (-5.0 + 4.5 * f); w[2] = 0.5 + f * (4.0 - 4.5 * f); w[3] = f * (-1.0 + 1.5 * f); }

// Gewicht "zweitönige Schrift": zweitönige Quelle (ungeglättet) und keine lange gerade Kante in der Nähe (siehe psModell)
float textBinGewicht(float ungeglaettet, float gerade) { return KS_TEXTBIN > 0 ? ungeglaettet * (1.0 - gerade) : 0.0; }

#ifndef KS_CTTHR
#define KS_CTTHR 0.05     // Schwelle des Rasters bei ClearType-Pixeln um so viel zur Tinte hin gesenkt (dünnere Striche); der Selbsttest "Schrift Windows" (echte GDI-Schrift) bestätigt 0,05 für dunkle Schrift
#endif
#ifndef KS_CTPOL
#define KS_CTPOL 1        // 1: nur bei dunkler Schrift auf hellem Grund (Tinte = Seite A); helle Schrift auf dunklem Grund (Kontrast) bleibt bei der Flächen-Schwelle (Prüfstand Runde 5: sonst +13 % Tinte)
#endif
#ifndef KS_ECKG
#define KS_ECKG 0.0       // Dirigent A3c Runde 7: Krümmungsfluss an echten Quellecken (achsparallel, siehe srEckeMass) um diesen Anteil zurücknehmen (0 = aus)
#endif
#ifndef KS_EQ0
#define KS_EQ0 0.25       // Isotropie des Strukturtensors (4 det / Spur²): ab hier beginnt "Ecke"
#endif
#ifndef KS_EQ1
#define KS_EQ1 0.55
#endif
#ifndef KS_EA0
#define KS_EA0 0.08       // |Sxy| / Spur: bis hier "achsparallel" (Ecke eines Stamms/Balkens), ab KS_EA1 "schräg/rund" (Bauch, Bogen) -> keine Ecke
#endif
#ifndef KS_EA1
#define KS_EA1 0.18
#endif
// Eckenmaß je Quellpixel aus der Deckung t der 5x5-Umgebung (Tonfarben des Mittelpixels): Strukturtensor der Gradienten im 3x3-Kern.
// Hoch nur, wenn Kanten in beiden Achsen vorkommen (Isotropie) UND die Gradienten achsparallel liegen (Sxy klein) - so sitzen Ecken und Strichenden
// gehinteter und ungehinteter Schrift; kleine Bäuche/Bögen (o, a, b) haben schräge Gradienten (Sxy groß) und bleiben beim Krümmungsfluss.
float srEckeMass(int2 r, float3 A, float3 d, float dd) {
	[branch] if (KS_ECKG <= 0.0 || dd <= 0.0025) return 0.0;
	float tv[25];
	[unroll] for (int j = 0; j < 5; j++)
		[unroll] for (int i = 0; i < 5; i++) tv[j * 5 + i] = saturate(dot(klarAt(r + regO + int2(i - 2, j - 2)) - A, d) / dd);
	float sxx = 0, syy = 0, sxy = 0;
	[unroll] for (int y = 1; y < 4; y++)
		[unroll] for (int x = 1; x < 4; x++) {
			float gx = 0.5 * (tv[y * 5 + x + 1] - tv[y * 5 + x - 1]), gy = 0.5 * (tv[(y + 1) * 5 + x] - tv[(y - 1) * 5 + x]);
			sxx += gx * gx; syy += gy * gy; sxy += gx * gy;
		}
	float spur = sxx + syy;
	if (spur < 0.05) return 0.0;
	float iso = 4.0 * (sxx * syy - sxy * sxy) / (spur * spur);
	float achs = abs(sxy) / spur;
	return smoothstep(KS_EQ0, KS_EQ1, iso) * (1.0 - smoothstep(KS_EA0, KS_EA1, achs));
}
#ifndef KS_ECKBIN
#define KS_ECKBIN 1       // Dirigent Runde 16: 1-Bit-Schrift - an echten Ecken (Strichende, Balkenende, Winkel) kein Krümmungsfluss (0 = alt: alle Ecken rund)
#endif
#ifndef KS_ECKBIN_L
#define KS_ECKBIN_L 3     // "lange" Kante: so viele Pixel gerade
#endif
// Seite (B ja/nein) des Quellpixels r (Gebietskoordinaten) zu den Tonfarben A/d
bool srSeite(int2 r, float3 A, float3 d, float dd) { return dot(klarAt(r + regO) - A, d) / dd > 0.5; }
// Kante vom Eckpunkt aus entlang der Achse ax (Schritt st) zwischen Pixel o (Farbe so) und Pixel n verfolgen: Länge (höchstens KS_ECKBIN_L)
// und ob sie danach wieder "nach außen" umbiegt (Kappe: das Ende eines Strichs/Balkens, beide Ecken gleich).
void srKante(int2 o, int2 n, int2 st, bool so, float3 A, float3 d, float dd, out int len, out bool kappe) {
	len = 0; kappe = false; bool weiter = true;
	[unroll] for (int k = 0; k < KS_ECKBIN_L; k++) {
		if (weiter) {
			bool a = srSeite(o + st * k, A, d, dd), b = srSeite(n + st * k, A, d, dd);
			if (a == so && b != so) len++;
			else { weiter = false; kappe = a != so && b != so; }
		}
	}
}
// Echte Ecke an einem Eckpunkt der 1-Bit-Schrift (zwischen den vier Pixeln v + (-1|0, -1|0)): ein Pixel o gegen drei der anderen Farbe, und mindestens
// eine der beiden Kanten läuft KS_ECKBIN_L Pixel gerade, die andere ebenso oder endet als Kappe. Treppen an Bögen (lang + kurz mit Gegenecke) und
// diagonale 1-Pixel-Striche (alles kurz) sind keine Ecken - dort glättet der Krümmungsfluss weiter.
bool srEckpunktEcht(int2 v, float3 A, float3 d, float dd) {
	bool s00 = srSeite(v + int2(-1, -1), A, d, dd), s10 = srSeite(v + int2(0, -1), A, d, dd), s01 = srSeite(v + int2(-1, 0), A, d, dd), s11 = srSeite(v, A, d, dd);
	int nB = (s00 ? 1 : 0) + (s10 ? 1 : 0) + (s01 ? 1 : 0) + (s11 ? 1 : 0);
	if (nB != 1 && nB != 3) return false;
	bool so = nB == 1;
	int ox = (s00 == so || s01 == so) ? -1 : 0, oy = (s00 == so || s10 == so) ? -1 : 0;   // Lage des Einzelpixels o
	int2 o = v + int2(ox, oy);
	int sx = ox == -1 ? 1 : -1, sy = oy == -1 ? 1 : -1;   // Richtung von o zum Nachbarn in x bzw. y
	int lv, lh; bool kv, kh;
	srKante(o, o + int2(sx, 0), int2(0, -sy), so, A, d, dd, lv, kv);   // senkrechte Kante (zwischen o und seinem x-Nachbarn), von v weg
	srKante(o, o + int2(0, sy), int2(-sx, 0), so, A, d, dd, lh, kh);   // waagrechte Kante
	bool langV = lv >= KS_ECKBIN_L, langH = lh >= KS_ECKBIN_L;
	return (langV && (langH || kh)) || (langH && kv);
}
float srEckeBin(int2 r, float3 A, float3 d, float dd) {
	[branch] if (KS_ECKBIN < 0.5 || ksTon.z > 0.5 || dd <= 0.0025) return 0.0;   // ksTon.z: alte Ecken-Regel (Gegenprobe)
	bool e = srEckpunktEcht(r, A, d, dd) || srEckpunktEcht(r + int2(1, 0), A, d, dd) || srEckpunktEcht(r + int2(0, 1), A, d, dd) || srEckpunktEcht(r + int2(1, 1), A, d, dd);
	return e ? 1.0 : 0.0;
}
float4 psSrT(VsAus e) : SV_Target {
	int2 r = int2(e.pos.xy);
	float3 A = farbeA.Load(int3(r, 0)).rgb, d = farbeB.Load(int3(r, 0)).rgb - A;
	float dd = dot(d, d);
	float t = dd > 0.0025 ? saturate(dot(klarAt(r + regO) - A, d) / dd) : 0.5;
	float wb = textBinGewicht(masse.Load(int3(r, 0)).g, gerade.Load(int3(r, 0)).r);
	float eb = wb > 0.001 ? srEckeBin(r, A, d, dd) : 0.0;
	return float4(t, wb, srEckeMass(r, A, d, dd), eb);   // r: Deckung t, g: Gewicht "zweitönige Schrift", b: Eckenmaß, a: echte Ecke der 1-Bit-Schrift (Runde 16)
}

float4 psSrInit(VsAus e) : SV_Target {
	float2 u = e.pos.xy / KS_S - 0.5;   // Mitte des Teilpixels in Pixeln des Gebiets, Pixelmitten bei ganzen Zahlen
	int2 i0 = int2(floor(u)); float2 f = u - float2(i0);
	float wx[4], wy[4]; crWeights(f.x, wx); crWeights(f.y, wy);
	float v = 0;
	[unroll] for (int j = 0; j < 4; j++)
		[unroll] for (int i = 0; i < 4; i++) v += srT.Load(int3(clamp(i0 + int2(i - 1, j - 1), int2(0, 0), regG - 1), 0)).r * wx[i] * wy[j];
	return float4(saturate(v), 0, 0, 1);
}

float4 psSrFehler(VsAus e) : SV_Target {
	int2 r = int2(e.pos.xy);
	float m = 0;
	[unroll] for (int j = 0; j < KS_S; j++)
		[unroll] for (int i = 0; i < KS_S; i++) m += srG.Load(int3(r * KS_S + int2(i, j), 0)).r;
	float2 tg = srT.Load(int3(r, 0)).rg;
	float sl = KS_SLACK * tg.y;   // zweitönige (1-Bit-)Quellen: die Quellmasse darf um sl abweichen (Kanten dürfen Ecken abschneiden, Treppen begradigen)
	float mm = m / float(KS_S * KS_S);
	return float4(mm < tg.x - sl ? tg.x - sl - mm : (mm > tg.x + sl ? tg.x + sl - mm : 0.0), 0, 0, 1);
}

float4 psSrUpdate(VsAus e) : SV_Target {
	float e1 = srE.SampleLevel(weich, e.pos.xy / (float2(regG) * KS_S), 0).r;
	float wt = srT.Load(int3(int2(e.pos.xy) / KS_S, 0)).g;
	float lam = lerp(srPar.y * srPar2.x, srPar2.z, wt);   // Graustufen-Pixel: nur in ihren Durchgängen; zweitönige Schrift: eigene Schrittweite
	return float4(saturate(srG.Load(int3(int2(e.pos.xy), 0)).r + lam * e1), 0, 0, 1);
}

float srSchieben(float v, float push) { return v + push * (1.0 / (1.0 + exp(-(v - 0.5) / srPar.w)) - v); }

#ifndef KS_GGL
#define KS_GGL 0.3        // Anteil der Glättung entlang der Kante auch bei Graustufen-Schrift. Dirigent A3a (29.11.): 0 wäre am Prüfstand ohne Hinting
                          // besser (Ecken eckiger), macht aber echte GDI-Schrift MIT Hinting sichtbar beuliger (b/a-Bäuche, r-Stamm) - darum 0,3 behalten
#endif
#ifndef KS_TTMAX
#define KS_TTMAX 1e9      // Obergrenze des Krümmungsflusses je Durchgang bei Graustufen-Schrift (1e9 = aus = Stand bis Runde 5)
#endif
#ifndef KS_ANEPS
#define KS_ANEPS 0.002
#endif
// Ein Durchgang "Schieben + Glätten" je Teilpixel.
//  Graustufen-Schrift (wt = 0): Werte Richtung 0/1 schieben (Sigmoid) und leicht verwischen (4 Nachbarn), nur in den Durchgängen, in denen srPar2.x = 1.
//  Zweitönige Schrift (wt = 1): Schieben, dann Krümmungsfluss: je Teilpixel die zweite Ableitung ENTLANG der Kante (Linie gleichen Werts), so werden
//  Treppen und Zacken ausgeglichen, ohne die Kante quer zu verwischen und ohne dass die Strichbreite schrumpft (die Rückrechnung hält sie).
float4 psSrGlaetten(VsAus e) : SV_Target {
	int2 p = int2(e.pos.xy), mx = regG * KS_S - 1;
	float3 tgw = srT.Load(int3(p / KS_S, 0)).gba;
	float wt = tgw.x;
	float c0 = srG.Load(int3(p, 0)).r, gr = c0, bin = c0;
	float keinFluss = wt * tgw.z;   // Dirigent Runde 16: echte Ecke der 1-Bit-Schrift (psSrT .a) - dort kein Krümmungsfluss (Ecke bleibt eckig), Schieben bleibt
	[branch] if (wt < 0.999 && srPar2.x > 0.5) {
		float c = srSchieben(c0, srPar.x);
		float n = srSchieben(srG.Load(int3(clamp(p + int2(0, -1), int2(0, 0), mx), 0)).r, srPar.x) + srSchieben(srG.Load(int3(clamp(p + int2(0, 1), int2(0, 0), mx), 0)).r, srPar.x)
			+ srSchieben(srG.Load(int3(clamp(p + int2(-1, 0), int2(0, 0), mx), 0)).r, srPar.x) + srSchieben(srG.Load(int3(clamp(p + int2(1, 0), int2(0, 0), mx), 0)).r, srPar.x);
		gr = saturate((1.0 - 4.0 * srPar.z) * c + srPar.z * n);
	}
	float wm = max(wt, KS_GGL * (1.0 - KS_ECKG * tgw.y));   // Dirigent A3c: an echten Quellecken weniger Krümmungsfluss (Graustufen-Schrift)
	[branch] if (wm > 0.001) {
		float s[9];
		[unroll] for (int j = 0; j < 3; j++)
			[unroll] for (int i = 0; i < 3; i++) s[j * 3 + i] = srSchieben(srG.Load(int3(clamp(p + int2(i - 1, j - 1), int2(0, 0), mx), 0)).r, srPar2.w);
		float cc = s[4], ux = 0.5 * (s[5] - s[3]), uy = 0.5 * (s[7] - s[1]);
		float uxx = s[5] + s[3] - 2.0 * cc, uyy = s[7] + s[1] - 2.0 * cc, uxy = 0.25 * (s[8] - s[6] - s[2] + s[0]);
		float tt = (uxx * uy * uy - 2.0 * uxy * ux * uy + uyy * ux * ux) / (ux * ux + uy * uy + KS_ANEPS);
		float ttm = lerp(KS_TTMAX, 1e9, wt);   // Dirigent A3c: Krümmungsfluss bei Graustufen-Schrift begrenzen - echte Ecken (hohe Krümmung) werden nicht mehr abgerundet, kleine Zacken schon
		bin = saturate(cc + srPar2.y * (1.0 - keinFluss) * clamp(tt, -ttm, ttm));   // an echten 1-Bit-Ecken nur Schieben, kein Fluss
	}
	return float4(lerp(gr, bin, wm), 0, 0, 1);
}

// Wert und Gefälle des Rasters an der Stelle p (Quell-Koordinaten, stetig; Rückgabe: Wert, d/dx, d/dy je Quellpixel), bikubisch (Catmull-Rom)
float3 srFeld(float2 p) {
	float2 u = (p - float2(regO)) * KS_S - 0.5;
	int2 i0 = int2(floor(u)); float2 f = u - float2(i0);
	float wx[4], wy[4], dx[4], dy[4]; crWeights(f.x, wx); crWeights(f.y, wy); crAbleitung(f.x, dx); crAbleitung(f.y, dy);
	int2 mx = regG * KS_S - 1;
	float F = 0, Fx = 0, Fy = 0;
	[unroll] for (int j = 0; j < 4; j++)
		[unroll] for (int i = 0; i < 4; i++) {
			float g = srG.Load(int3(clamp(i0 + int2(i - 1, j - 1), int2(0, 0), mx), 0)).r;
			F += g * wx[i] * wy[j]; Fx += g * dx[i] * wy[j]; Fy += g * wx[i] * dy[j];
		}
	return float3(F, Fx * KS_S, Fy * KS_S);
}

// Version 2: gerade Kantenstücke je Quellpixel (siehe oben); Anteil Farbe B an der Stelle f der Zelle i0
float v2Deckung(float2 f, int2 i0, float3 t[16], float3 A, float3 d) {
	// Abstände zu den Kantenstücken der vier nächsten Quellpixel, mit geschärften Gewichten gemischt
	float4 m00 = modell.Load(int3(regRel(i0), 0)), m10 = modell.Load(int3(regRel(i0 + int2(1, 0)), 0));
	float4 m01 = modell.Load(int3(regRel(i0 + int2(0, 1)), 0)), m11 = modell.Load(int3(regRel(i0 + int2(1, 1)), 0));
	// Rechter Winkel achsparalleler Kanten (Balken, Kästen, Serifen, Buchstabenecken): in der 2x2-Zelle steht ein einzelnes Pixel (Spitze) gegen
	// drei der anderen Farbe, und beide Kanten laufen von der Zelle weg noch mindestens ein Pixel gerade weiter. Dann gilt exakt der
	// Viertelraum zur Spitze (Schnitt zweier Halbebenen) - die Ecke bleibt eckig, statt von den Nachbarmodellen abgerundet zu werden.
	float invd = 1.0 / (dot(d, d) + 1e-6);
	float4 pol = float4(dot(t[5] - A, d) * invd > 0.5 ? 1.0 : -1.0, dot(t[6] - A, d) * invd > 0.5 ? 1.0 : -1.0, dot(t[9] - A, d) * invd > 0.5 ? 1.0 : -1.0, dot(t[10] - A, d) * invd > 0.5 ? 1.0 : -1.0);
	bool ecke; float eckeX, eckeY; bool eckeB;
	ecke = eckeSuche(t, A, d, eckeX, eckeY, eckeB);
	float phi = ecke ? eckeAbstand(f, eckeX, eckeY, eckeB) : mischAbstand(m00, m10, m01, m11, pol, f);
	// Die Richtung der Kante folgt aus Differenzen von phi (halbes Ausgabe-Pixel nach rechts/links/oben/unten).
	float h = 0.5 / zoom;
	float gx, gy;
	if (ecke) {
		gx = eckeAbstand(f + float2(h, 0), eckeX, eckeY, eckeB) - eckeAbstand(f - float2(h, 0), eckeX, eckeY, eckeB);
		gy = eckeAbstand(f + float2(0, h), eckeX, eckeY, eckeB) - eckeAbstand(f - float2(0, h), eckeX, eckeY, eckeB);
	} else {
		gx = mischAbstand(m00, m10, m01, m11, pol, f + float2(h, 0)) - mischAbstand(m00, m10, m01, m11, pol, f - float2(h, 0));
		gy = mischAbstand(m00, m10, m01, m11, pol, f + float2(0, h)) - mischAbstand(m00, m10, m01, m11, pol, f - float2(0, h));
	}
	return flaecheAnteil(phi, gx, gy);
}

float3 kantenscharf(float2 f, int2 i0) {
	float3 t[16];
	[unroll] for (int y = 0; y < 4; y++)
		[unroll] for (int x = 0; x < 4; x++) t[y * 4 + x] = klarAt(i0 + int2(x - 1, y - 1));
	float3 cr = bikubisch(f, t);
	{ // Rückfall ohne Überschwingen: auf die Spanne der 16 Pixel begrenzen
		float3 tlo = t[0], thi = t[0];
		[unroll] for (int i = 1; i < 16; i++) { tlo = min(tlo, t[i]); thi = max(thi, t[i]); }
		cr = clamp(cr, tlo, thi);
	}
	int2 iN = i0 + int2(f.x > 0.5 ? 1 : 0, f.y > 0.5 ? 1 : 0);
	float3 A = farbeA.Load(int3(regRel(iN), 0)).rgb, Bc = farbeB.Load(int3(regRel(iN), 0)).rgb;
	float3 d = Bc - A;
	// Zweiton-Gewicht (Foto-Schutz) und "ungeglättet"-Anteil aus der Vorstufe, bilinear zwischen den Pixeln
	float2 g00 = masse.Load(int3(regRel(i0), 0)).rg, g10 = masse.Load(int3(regRel(i0 + int2(1, 0)), 0)).rg;
	float2 g01 = masse.Load(int3(regRel(i0 + int2(0, 1)), 0)).rg, g11 = masse.Load(int3(regRel(i0 + int2(1, 1)), 0)).rg;
	float2 gb = lerp(lerp(g00, g10, f.x), lerp(g01, g11, f.x), f.y);
	float ge = lerp(lerp(gerade.Load(int3(regRel(i0), 0)).r, gerade.Load(int3(regRel(i0 + int2(1, 0)), 0)).r, f.x), lerp(gerade.Load(int3(regRel(i0 + int2(0, 1)), 0)).r, gerade.Load(int3(regRel(i0 + int2(1, 1)), 0)).r, f.x), f.y);
#ifdef KS_NOSCHUTZ
	float gewicht = 1.0;
#else
	float gewicht = schutzAus > 0.5 ? 1.0 : gb.x;
#endif
	// Foto-Fläche: Anteil glatter Pixel, bilinear aus der Vorstufe (gerade.b)
	float foto = 0;
	[branch] if (fmod(ksTon.w, 2.0) < 0.5 && schutzAus < 0.5) {   // schutzAus (Gegenprobe "ohne Foto-Schutz") schaltet auch die Foto-Flächen-Erkennung ab
		float gl = lerp(lerp(gerade.Load(int3(regRel(i0), 0)).b, gerade.Load(int3(regRel(i0 + int2(1, 0)), 0)).b, f.x), lerp(gerade.Load(int3(regRel(i0 + int2(0, 1)), 0)).b, gerade.Load(int3(regRel(i0 + int2(1, 1)), 0)).b, f.x), f.y);
		float ctd = lerp(lerp(gerade.Load(int3(regRel(i0), 0)).a, gerade.Load(int3(regRel(i0 + int2(1, 0)), 0)).a, f.x), lerp(gerade.Load(int3(regRel(i0 + int2(0, 1)), 0)).a, gerade.Load(int3(regRel(i0 + int2(1, 1)), 0)).a, f.x), f.y);
		foto = (1.0 - smoothstep(KS_FO0, KS_FO1, gl)) * (1.0 - smoothstep(KS_FOCT0, KS_FOCT1, ctd));   // ClearType-Säume in der Nähe: Text, kein Foto
	}
	// Ungeglättete Quellen (Linien, 1-Bit-Schrift): gerade Kantenstücke (Version 2). Geglättete (Grau-/ClearType-Schrift): Teilpixel-Raster.
	// Das Raster gibt es erst ab Zoom KS_SRZ (darunter nur Version 2); dazwischen mischt der "ungeglättet"-Anteil gb.y.
	// Zweitönige Schrift (dichte Kanten, siehe kantenPaare) geht ebenfalls über das Raster; einzelne Linien, Balken und Kreise bleiben bei den geraden Kantenstücken.
	float wV2 = zoom < KS_SRZ ? 1.0 : gb.y - textBinGewicht(gb.y, ge);
	{ // rechte Winkel (Balken-, Serifen-, Buchstabenecken) bleiben auf den geraden Kantenstücken: dort exakt eckig; um die Ecke herum (KS_ECKR Pixel) blendet es weich zurück
		float we = 0;
		[unroll] for (int ay = -1; ay <= 1; ay++)
			[unroll] for (int ax = -1; ax <= 1; ax++) {
				int2 a = i0 + int2(ax, ay);
				float fl = gerade.Load(int3(regRel(a), 0)).g;
				float2 dist = max(float2(0, 0), max(float2(a) - (float2(i0) + f), (float2(i0) + f) - (float2(a) + 1.0)));
				we = max(we, fl * (1.0 - smoothstep(0.0, KS_ECKR, length(dist))));
			}
		wV2 = max(wV2, we);
	}
#ifdef KS_NURV2
	wV2 = 1.0;
#endif
#ifdef KS_NURSR
	wV2 = zoom < KS_SRZ ? 1.0 : 0.0;
#endif
#ifdef KS_DEBUG2
	return float3(1.0 - ge, gb.y, wV2);   // rot: nicht gerade, grün: zweitönig, blau: gerade Kantenstücke
#endif
	float q;
	[branch] if (wV2 > 0.999) q = v2Deckung(f, i0, t, A, d);
	else {
		float3 fe = srFeld(float2(i0) + f + 0.5);
		float ctb = lerp(lerp(klar.Load(int3(regRel(i0), 0)).a, klar.Load(int3(regRel(i0 + int2(1, 0)), 0)).a, f.x), lerp(klar.Load(int3(regRel(i0 + int2(0, 1)), 0)).a, klar.Load(int3(regRel(i0 + int2(1, 1)), 0)).a, f.x), f.y);
		float pmw = 0; { float iv = 1.0 / (dot(d, d) + 1e-6); [unroll] for (int k = 0; k < 16; k++) pmw += dot(t[k] - A, d) * iv; pmw = saturate(pmw * (1.0 / 16.0)); }   // Anteil Seite B in der Umgebung: überwiegend B = Papier -> Tinte ist A
		float ctPol = KS_CTPOL > 0 ? smoothstep(0.35, 0.65, pmw) : 1.0;
		float qs = flaecheAnteil(fe.x - (KS_THR - KS_CTTHR * ctPol * saturate(ctb * 2.0)), fe.y / zoom, fe.z / zoom);   // ClearType-Schrift: Schwelle etwas dünner (Windows macht sie fetter als die Fläche)
		[branch] if (wV2 < 0.001) q = qs;
		else q = lerp(qs, v2Deckung(f, i0, t, A, d), wV2);
	}
#ifdef KS_DEBUG
	return float3(gewicht, 0, 0);
#endif
	gewicht *= smoothstep(1.0, 2.0, zoom);   // bei Zoom 1 unverändert (Quellpixel), ab 2-fach voll
	{ // Flache Stelle, deren Farbe ZWISCHEN den zwei Tonfarben liegt: bei Text gibt es das nicht (flach = genau Papier oder Tinte), bei Fotos schon
	  // (Haut, Himmel). Dort würde q die Farbe auf A oder B einrasten -> helle/dunkle Flecken wie ein Ölbild (Lupenvergleich 25.10., Wikipedia-Foto).
		float inv = 1.0 / (dot(d, d) + 1e-6), pmin = 1e9, pmax = -1e9, psum = 0;
		[unroll] for (int i = 0; i < 16; i++) { float p = dot(t[i] - A, d) * inv; pmin = min(pmin, p); pmax = max(pmax, p); psum += p; }
		float pm = saturate(psum * (1.0 / 16.0));
		float flach = 1.0 - smoothstep(KS_FL0, KS_FL1, pmax - pmin);
		float zwischen = smoothstep(KS_ZW0, KS_ZW1, min(pm, 1.0 - pm));
		if (schutzAus < 0.5) gewicht *= 1.0 - flach * zwischen;   // gehört zum Foto-Schutz (Selbsttest: "ohne Schutz" schaltet auch das ab)
	}
	gewicht *= 1.0 - foto;   // Foto-Fläche: bikubisch (ksTon.w = 1 schaltet die Erkennung für Gegenproben ab)
	// Die Farbanteile quer zur Strecke A-B (bei entfärbter Quelle = 0; mit "Säume entfernen" aus die ClearType-Säume) kommen weich aus dem Rückfall dazu:
	// scharf ist nur die Helligkeit auf der Strecke A-B.
	// Ortsnahe Tonfarben (siehe ksFlachheit): je Seite der Kante die Farbe der nächsten flachen Quellpixel dieser Seite statt A/B des ganzen Umkreises.
	float3 Ao = A, Bo = Bc;
	[branch] if (ksTon.x < 0.5) {
		float inv = 1.0 / (dot(d, d) + 1e-6);
		float3 sa = A * KS_TON_W0, sb = Bc * KS_TON_W0; float wa = KS_TON_W0, wb = KS_TON_W0;
		[unroll] for (int ty = 0; ty < 4; ty++)
			[unroll] for (int tx = 0; tx < 4; tx++) {
				float2 ab = float2(tx - 1, ty - 1) - f;
				float w = smoothstep(KS_TON_F0, KS_TON_F1, farbeA.Load(int3(regRel(i0 + int2(tx - 1, ty - 1)), 0)).a) * exp(-dot(ab, ab) / KS_TON_S2);
				float3 c = t[ty * 4 + tx];
				if (dot(c - A, d) * inv > 0.5) { sb += w * c; wb += w; } else { sa += w * c; wa += w; }
			}
		Ao = sa / wa; Bo = sb / wb;
	}
	float3 dO = Bo - Ao;
	float3 quer = cr - (Ao + saturate(dot(cr - Ao, dO) / (dot(dO, dO) + 1e-6)) * dO);
	float3 erg = lerp(cr, Ao + q * dO + quer, gewicht);
	[branch] if (ksTon.x < 0.5) {   // lange 1-Pixel-Linie in eigenem Ton: genau das Quellpixel
		float li = farbeB.Load(int3(regRel(iN), 0)).a * smoothstep(1.0, 2.0, zoom) * (1.0 - foto);
		erg = lerp(erg, klarAt(iN), li);
	}
	return erg;
}

// "zweifarbig", Pixel-Rechnung ohne Textwissen (27./28.10.): Schrift (1) oder Grund (0) nach Ringen im Umkreis. Eigene Funktion, damit zweiEntscheid sie auch an Nachbarpunkten aufrufen kann.
#define ZW_Q(a, b) (dot((a) - (b), (a) - (b)) / 3.0)
#define ZW_GLEICH(q) saturate((0.0225 - (q)) / (0.0225 - 0.0036))
float zweiRing(float2 p, float4 c) {
	float schrift = 0;
	// Neu (27.10.): erst die GRUNDFARBE bestimmen = die häufigste Farbe im Umkreis, dann ist Schrift, was deutlich von ihr abweicht - egal ob hell
	// oder dunkel, nach Farbe statt nur Helligkeit (Weiß auf Grün, Schwarz auf Grau, Rot auf Grün mit gleicher Helligkeit). 24 Proben auf drei Ringen
	// (3 / 10 / 22 Quellpixel). Kandidaten für die Grundfarbe sind die 16 Proben der äußeren Ringe; gewählt wird der, dem die meisten Proben gleichen. So bleibt auch die Mitte dicker Striche Schrift, und der Rand einer Farbfläche (Knopf) wird nicht zur
	// Schrift: dort gleichen innen die meisten Proben der Fläche selbst.
	float2 richtung[8] = { float2(1, 0), float2(0.7071, 0.7071), float2(0, 1), float2(-0.7071, 0.7071), float2(-1, 0), float2(-0.7071, -0.7071), float2(0, -1), float2(0.7071, -0.7071) };
	float3 probe[32];
	float nahMax = 0;
	[unroll] for (int ring = 0; ring < 2; ring++) {
		const float r = (ring == 0 ? 3.0 : 10.0) * zweiSchrift.a;
		[unroll] for (int k = 0; k < 8; k++) {
			const float2 v = (ring & 1) == 1 ? float2(richtung[k].x * 0.9239 - richtung[k].y * 0.3827, richtung[k].x * 0.3827 + richtung[k].y * 0.9239) : richtung[k];   // jeder zweite Ring gedreht: dichter verteilt
			probe[ring * 8 + k] = quelle.SampleLevel(weich, (p + v * r) / quellGroesse, 0).rgb;
			nahMax = max(nahMax, ZW_Q(probe[ring * 8 + k], c.rgb));
		}
	}
	// Im Umkreis von 10 Pixeln alles wie ich (Abstand < 0,08): Fläche = Grund, die weiten Ringe sparen. AUSNAHME (28.10.): das Innere eines dicken Überschrift-Strichs
	// (Breite 20-44 Pixel) gleicht im 10er-Ring auch ganz, und war als Grund gefärbt (Sprenkel). Dort weichen im 22er-Ring zwei GEGENÜBERLIEGENDE Proben ab
	// (beide Seiten des Strichs) - das ist keine Fläche, sondern ein Strich: weiter mit der vollen Rechnung. Bei einer Fläche ist mindestens eine Seite gleich.
	bool flach = nahMax < 0.0064;
	[branch] if (flach && zweiGrund.a < 2.5) {
		float streifenFlach = 0; float s22f[8];
		[unroll] for (int jf = 0; jf < 8; jf++) s22f[jf] = ZW_GLEICH(ZW_Q(quelle.SampleLevel(weich, (p + richtung[jf] * 22.0 * zweiSchrift.a) / quellGroesse, 0).rgb, c.rgb));
		[unroll] for (int kf = 0; kf < 4; kf++) streifenFlach = max(streifenFlach, (1.0 - s22f[kf]) * (1.0 - s22f[kf + 4]));
		flach = streifenFlach < 0.5;
	}
	[branch] if (flach) schrift = 0;
	else {
		[unroll] for (int ring2 = 2; ring2 < 4; ring2++) {
			const float r = (ring2 == 2 ? 22.0 : 40.0) * zweiSchrift.a;
			[unroll] for (int k = 0; k < 8; k++) {
				const float2 v = ring2 == 3 ? float2(richtung[k].x * 0.9239 - richtung[k].y * 0.3827, richtung[k].x * 0.3827 + richtung[k].y * 0.9239) : richtung[k];
				probe[ring2 * 8 + k] = quelle.SampleLevel(weich, (p + v * r) / quellGroesse, 0).rgb;
			}
		}
		// Fläche statt Strich: gleicht mir mindestens gut die Hälfte des 10-Pixel-Rings, liege ich in einer FLÄCHE (Knopf, Lücke zwischen Knöpfen) - dann
		// bin ich selbst der Grund. Dazu darf die Farbe rund um den Ring nur EINMAL hin und zurück wechseln (Flächenrand, Ecke); um einen Strich herum
		// wechselt sie mindestens zweimal (beide Seiten des Strichs, Nachbarbuchstaben). Ein dicker Schriftstrich (Überschrift) gilt so nicht als Fläche.
		float gleich10 = 0, wechsel = 0; float s10[8];
		[unroll] for (int j1 = 0; j1 < 8; j1++) { s10[j1] = ZW_GLEICH(ZW_Q(probe[8 + j1], c.rgb)); gleich10 += s10[j1]; }
		[unroll] for (int j3 = 0; j3 < 8; j3++) wechsel += abs(s10[j3] - s10[(j3 + 1) & 7]);
		// Dünnes zählt mit: ist eine Probe im 10er-Ring anders, 4 Pixel weiter in derselben Richtung aber wieder wie ich, war das Andere nur ein dünner
		// Strich (Schrift IN meiner Fläche: dunkles Schild mit heller Schrift). Neben einem dicken Buchstaben liegt dort weiter der breite Grund.
		// (Geprüft 3 und 6 Pixel weiter: eine Probe allein traf oft den nächsten Buchstaben.)
		float duenn = 0;
		[unroll] for (int j4 = 0; j4 < 8; j4++) {
			const float2 v = float2(richtung[j4].x * 0.9239 - richtung[j4].y * 0.3827, richtung[j4].x * 0.3827 + richtung[j4].y * 0.9239);
			duenn += (1.0 - s10[j4]) * max(ZW_GLEICH(ZW_Q(quelle.SampleLevel(weich, (p + v * 13.0 * zweiSchrift.a) / quellGroesse, 0).rgb, c.rgb)), ZW_GLEICH(ZW_Q(quelle.SampleLevel(weich, (p + v * 16.0 * zweiSchrift.a) / quellGroesse, 0).rgb, c.rgb)));
		}
		// Strich-Verdacht (28.10.): weichen im 22er-Ring zwei gegenüberliegende Proben ab, bin ich von beiden Seiten eingefasst = Strich bis 44 Pixel Breite
		// (dicke Überschrift) oder ein Streifen in einer Fläche (Rand-Streifen neben dem Text im Knopf, nicht trennbar): die Fläche zählt dann weniger. Dazu das Gegenstück für die Ecken einer Farbfläche
		// (kleine Winkel in Schriftfarbe): nach INNEN (weg von den abweichenden Proben) geht es 20 und 32 Pixel in gleicher Farbe weiter = tiefe Fläche.
		float streifen = 0; float2 innen = float2(0, 0); float zaehl = 0; float s22[8];
		[unroll] for (int j5 = 0; j5 < 8; j5++) {
			s22[j5] = ZW_GLEICH(ZW_Q(probe[16 + j5], c.rgb));
			const float2 v10 = float2(richtung[j5].x * 0.9239 - richtung[j5].y * 0.3827, richtung[j5].x * 0.3827 + richtung[j5].y * 0.9239);
			innen -= (1.0 - s10[j5]) * v10 + (1.0 - s22[j5]) * richtung[j5]; zaehl += (1.0 - s10[j5]) + (1.0 - s22[j5]);
		}
		[unroll] for (int j6 = 0; j6 < 4; j6++) streifen = max(streifen, (1.0 - s22[j6]) * (1.0 - s22[j6 + 4]));
		const float innenLaenge = length(innen) + 1e-6;
		const float2 innenR = innen / innenLaenge;
		const float konf = smoothstep(0.35, 0.50, innenLaenge / max(zaehl, 1.0)) * step(1.5, zaehl);
		const float tiefRay = konf * min(ZW_GLEICH(ZW_Q(quelle.SampleLevel(weich, (p + innenR * 20.0 * zweiSchrift.a) / quellGroesse, 0).rgb, c.rgb)),
			ZW_GLEICH(ZW_Q(quelle.SampleLevel(weich, (p + innenR * 32.0 * zweiSchrift.a) / quellGroesse, 0).rgb, c.rgb)));
		const float neuAn = zweiGrund.a > 2.5 ? 0.0 : 1.0;   // Gegenprobe: ohne die Regeln vom 28.10.
		const float ohneWechsel = 1.0 - smoothstep(2.5, 3.5, wechsel);
		const float flaeche = max(max(smoothstep(0.42, 0.56, gleich10 / 8.0) * ohneWechsel, neuAn * tiefRay * smoothstep(0.10, 0.22, gleich10 / 8.0) * ohneWechsel),
			smoothstep(0.50, 0.65, (gleich10 + duenn) / 8.0) * step(0.5, duenn));
		// Kandidaten für die Grundfarbe: ich selbst und die 8 Proben im Abstand 22. Es stimmen die Ringe 10, 22 und 40 ab, die weiten zählen mehr:
		// große fette Schrift bedeckt im Umkreis von 10-22 Pixeln fast so viel wie der Grund, erst bei 40 Pixeln ist der Grund klar vorn.
		// Bei Gleichstand gewinne ich (Rand einer Farbfläche: halb Fläche, halb Umgebung - der Flächenrand bleibt Grund).
		float3 grund = c.rgb; float besteStimmen = 0.3 + (30.0 - 20.0 * neuAn * streifen) * flaeche;   // Strich-Verdacht (beide Seiten abweichend): die Fläche zählt nur noch 10 statt 30 Stimmen - der Grund rundum kann sie überstimmen
		[unroll] for (int j0 = 8; j0 < 32; j0++) besteStimmen += (j0 < 16 ? 0.3 : (j0 < 24 ? 1.0 : 1.5)) * ZW_GLEICH(ZW_Q(probe[j0], c.rgb));
		[unroll] for (int kand = 16; kand < 24; kand++) {
			float stimmen = 0;
			[unroll] for (int j = 8; j < 32; j++) stimmen += (j < 16 ? 0.3 : (j < 24 ? 1.0 : 1.5)) * ZW_GLEICH(ZW_Q(probe[j], probe[kand]));
			if (stimmen > besteStimmen) { besteStimmen = stimmen; grund = probe[kand]; }
		}
		// Schrift ist, was deutlich von der Grundfarbe abweicht - gemessen am größten Abstand zur Grundfarbe im Umkreis bis 22 Pixel (Kontrast hier).
		float kontrastQ = ZW_Q(c.rgb, grund);
		[unroll] for (int j2 = 0; j2 < 24; j2++) kontrastQ = max(kontrastQ, ZW_Q(probe[j2], grund));
		const float kontrast = sqrt(kontrastQ), meinAbstand = sqrt(ZW_Q(c.rgb, grund));
		schrift = smoothstep(0.08, 0.16, kontrast) * smoothstep(0.30, 0.50, meinAbstand / max(kontrast, 0.08));
	}
	return schrift;
}

// Dünne Linien und gerade Flächenkanten (29.10.): Wo das Bild entlang einer waagrechten oder senkrechten Richtung auf mindestens 2 x 10 Quellpixeln unverändert bleibt
// (Linie, Rahmen, Rand einer Fläche), hängt die Entscheidung nur noch von der Querrichtung ab und nicht mehr von den weiten Ringen. Die Ringe sahen entlang der Linie
// je Pixel anderes (Nachbarbuchstaben, Fensterrand) und färbten sie abwechselnd Schrift/Grund (Strichel, krümelige Kanten).
// Seiten A und B = Farben 4 Pixel (mal DPI) quer zur Linie. Gleich: Linie hebt sich von beiden Seiten ab = Schrift (wie bisher: Abstand zur Grundfarbe im Verhältnis
// zum Kontrast), außer die Seiten selbst sind Schrift. Verschieden: Kante zwischen zwei Flächen, die Entscheidung der näheren Fläche (Ring-Rechnung IN der Fläche) gilt bis
// zur Mitte des Übergangs. Liegt die Farbe weit außerhalb der Strecke A-B (dünne Linie zwischen zwei Flächen), zählt sie als Linie.
float3 zweiPunkt(float2 q) { return quelle.SampleLevel(weich, q / quellGroesse, 0).rgb; }
float3 zweiPixel(float2 q) { return quelle.Load(int3(clamp(int2(floor(q)), int2(0, 0), int2(quellGroesse) - 1), 0)).rgb; }
// Wie stark hebt sich die Farbe c vom Grund gr ab (Kontrast im Querschnitt, gemessen an echten Quellpixeln bis 4 Pixel weit)
float zweiLinienWert(float2 p, float3 c, float2 nv, float3 gr) {
	float kq = ZW_Q(c, gr);
	[unroll] for (int k = 1; k <= 4; k++) {
		const float o = k * zweiSchrift.a;
		kq = max(kq, max(ZW_Q(zweiPixel(p + nv * o), gr), ZW_Q(zweiPixel(p - nv * o), gr)));
	}
	const float kontrast = sqrt(kq), abstand = sqrt(ZW_Q(c, gr));
	return smoothstep(0.08, 0.16, kontrast) * smoothstep(0.30, 0.50, abstand / max(kontrast, 0.08));
}
// Plan für eine gerade Kante/Linie: welche Nachbarpunkte (A, B) mit der Ring-Rechnung befragt werden und wie die Antworten zusammengesetzt werden.
// Es gibt nur EINE Aufrufstelle von zweiRing (Schleife in zweiEntscheid) - die Funktion ist groß, jede weitere Kopie verlängert das Übersetzen des Shaders stark.
struct ZweiPlan { float2 tv; bool kante; bool wantA; bool wantB; float2 pA; float2 pB; float3 cA; float3 cB; float lv; float w; float linie; bool naeherA; bool gleich; bool domA; };
void zweiAchse(float2 p, float4 c, float2 nv, float2 tv, inout ZweiPlan pl) {
	const float a = zweiSchrift.a, dS = 4.0 * a, tS = 10.0 * a;
	const float3 A = zweiPunkt(p - nv * dS), B = zweiPunkt(p + nv * dS);
	const float qA = ZW_Q(c.rgb, A), qB = ZW_Q(c.rgb, B), qAB = ZW_Q(A, B);
	bool ok = max(qA, max(qB, qAB)) >= 0.0064;   // sonst flach: keine Kante
	[branch] if (ok) {
		[unroll] for (int s = -1; s <= 1; s += 2) {   // dieselben drei Farben 10 Pixel weiter und zurück entlang der Richtung: sonst keine gerade Linie/Kante
			const float2 d = tv * (tS * s);
			if (ZW_Q(zweiPunkt(p + d), c.rgb) > 0.0036 || ZW_Q(zweiPunkt(p - nv * dS + d), A) > 0.0036 || ZW_Q(zweiPunkt(p + nv * dS + d), B) > 0.0036) ok = false;
		}
	}
	[branch] if (!ok) return;
	pl.kante = true; pl.tv = tv; pl.pA = p - nv * dS; pl.pB = p + nv * dS; pl.cA = A; pl.cB = B;
	pl.gleich = qAB < 0.0036; pl.domA = true;
	[branch] if (pl.gleich) {   // beide Seiten gleich: Linie (oder Strich), nur sie selbst wird Schrift - wenn die Seiten nicht selbst Schrift sind
		pl.wantA = true; pl.lv = zweiLinienWert(p, c.rgb, nv, 0.5 * (A + B));
		return;
	}
	// Kante zwischen zwei verschiedenen Flächen: Lage der Farbe auf der Strecke A-B und Abstand von der Strecke
	const float3 ab = B - A; const float tt = dot(c.rgb - A, ab) / dot(ab, ab);
	const float3 nah = A + saturate(tt) * ab; const float e = sqrt(ZW_Q(c.rgb, nah));
	pl.linie = smoothstep(0.08, 0.16, e);   // weit neben der Strecke: dünne Linie auf der Kante
	pl.naeherA = qA < qB;
	pl.w = smoothstep(0.35, 0.65, tt);
	const bool li = pl.linie > 0.01;
	pl.domA = pl.linie > 0.5 ? pl.naeherA : pl.w < 0.5;   // nur die maßgebende Seite wird an drei Stellen befragt (Kosten)
	pl.wantA = pl.w < 0.98 || (li && pl.naeherA);
	pl.wantB = pl.w > 0.02 || (li && !pl.naeherA);
	[branch] if (li) pl.lv = zweiLinienWert(p, c.rgb, nv, pl.naeherA ? A : B);
}
// Lange Streifen (29.10.): Ein Pixel, dessen Farbe in Abständen von 8 Pixeln (mal DPI) bis 64 Pixel weit links UND rechts (oder oben UND unten) gleich bleibt, gehört zu einem mindestens 128 Pixel langen Streifen oder
// einer Fläche - das ist kein Buchstabe (auch fette 24-pt-Überschriften bei 200 % haben keine Striche über 128 Pixel). Genau in nur EINER Richtung lang = Streifen (Schatten unter Tooltip/Menüband, Fensterrand, Leerraum zwischen
// Text und Rand). In beiden Richtungen lang = Kreuzung zweier Linien oder große Fläche: bleibt bei der alten Rechnung. Vorher entschieden die Ringe dort je Pixel anders (Text in der Nähe), das gab Punktreihen.
bool zweiLauf(float2 p, float3 c, float2 r) {   // gleiche Farbe alle 8 Pixel (mal DPI): 64 Pixel weit nach einer Seite und mindestens 16 nach der anderen (Enden und Ecken eines Streifens zählen mit)
	bool okP = true, okM = true; int nP = 0, nM = 0;
	[loop] for (int k = 1; k <= 8 && (okP || okM); k++) {
		const float2 d = r * (8.0 * k * zweiSchrift.a);
		okP = okP && ZW_Q(zweiPixel(p + d), c) < 0.0001; nP += okP ? 1 : 0;
		okM = okM && ZW_Q(zweiPixel(p - d), c) < 0.0001; nM += okM ? 1 : 0;
	}
	return (nP >= 8 && nM >= 2) || (nM >= 8 && nP >= 2);
}
bool zweiLang(float2 p, float3 c) {
	const bool xl = zweiLauf(p, c, float2(1, 0));
	if (xl == zweiLauf(p, c, float2(0, 1))) return false;
	// Dünne Linie (1-2 Pixel, dazu im Bild je nach Glättung auch der Nachbar): auf BEIDEN Seiten quer weicht die Farbe 3 Pixel weit stark ab - sie gehört der Linien-Regel, nicht dem Grund.
	// Ein Schattenband hat höchstens auf einer Seite einen starken Sprung (oder keinen).
	const float2 qv = xl ? float2(0, 1) : float2(1, 0); const float dq = max(3.0 * zweiSchrift.a, 2.0);
	return !(ZW_Q(zweiPixel(p + qv * dq), c) > 0.0144 && ZW_Q(zweiPixel(p - qv * dq), c) > 0.0144);
}
float zweiEntscheid(float2 p, float4 c) {
	ZweiPlan pl = (ZweiPlan)0;
	[branch] if (textWissen.y < 0.5 && zweiGrund.a < 1.5) {   // Gegenprobe (Bit 4096) bzw. alte Regeln: wie vorher
		zweiAchse(p, c, float2(0, 1), float2(1, 0), pl);
		[branch] if (!pl.kante) zweiAchse(p, c, float2(1, 0), float2(0, 1), pl);
	}
	[branch] if (textWissen.z < 0.5 && zweiGrund.a < 1.5 && !(pl.kante && (pl.gleich || pl.linie > 0.01)) && zweiLang(p, c.rgb)) return 0.0;   // Gegenprobe: Bit 8192
	float sA = 0, sB = 0;
	[loop] for (int i = 0; i < 2; i++) {   // höchstens zwei Ring-Rechnungen: eine je Seite der Kante (ohne Kante: am Pixel selbst)
		const bool want = pl.kante ? (i == 0 ? pl.wantA : pl.wantB) : (i == 0);
		[branch] if (want) {
			const float r = zweiRing(pl.kante ? (i == 0 ? pl.pA : pl.pB) : p, float4(pl.kante ? (i == 0 ? pl.cA : pl.cB) : c.rgb, 1));
			if (i == 0) sA = r; else sB = r;
		}
	}
	[branch] if (!pl.kante) return sA;
	[branch] if (pl.gleich) return lerp(pl.lv, 1.0 - pl.lv, sA);
	const float rampe = lerp(sA, sB, pl.w);
	[branch] if (pl.linie > 0.01) {
		const float sN = pl.naeherA ? sA : sB;
		return lerp(rampe, lerp(pl.lv, 1.0 - pl.lv, sN), pl.linie);
	}
	return rampe;
}
#undef ZW_Q
#undef ZW_GLEICH

float4 psLupe(VsAus e) : SV_Target {
	// Quell-Pixel. Liegt der Ursprung auf dem Ausgabe-Raster (ursprung * zoom ganzzahlig: Kachelspeicher und gerundete Ansicht), wird über die ganzzahlige
	// Raster-Lage gerechnet - so ergibt dasselbe Ausgabe-Pixel in einer Kachel und in der direkt gezeichneten Ansicht bitgleich dieselbe Quell-Lage
	// (sonst kippt bei ungeraden Zooms an Zellgrenzen floor() je nach Rundung).
	const float2 gz = ursprung * zoom, gr = round(gz);
	float2 p = (abs(gz.x - gr.x) < 0.05 && abs(gz.y - gr.y) < 0.05) ? (gr + e.pos.xy) / zoom : ursprung + e.pos.xy / zoom;
	bool ausnahme = false;
	for (int i = 0; i < ausnAnzahl; i++) // Ausnahme: ruhige dunkle Fläche, kein Filter
		if (p.x >= ausn[i].x && p.x < ausn[i].z && p.y >= ausn[i].y && p.y < ausn[i].w) ausnahme = true;
	// Kantenscharf braucht Ableitungen (ddx/ddy): dort wird immer ganz gerechnet, die Ausnahme erst am Ende.
	if (ausnahme && LUPE_G != 3) return float4(0.12549, 0.12549, 0.12549, 1);
	float4 c = float4(0, 0, 0, 1);
	[branch] if (LUPE_G == 0) {
		int2 q = clamp(int2(p), int2(0, 0), int2(quellGroesse) - 1);
#ifdef LM_MINI
		c.rgb = quelle.Load(int3(q, 0)).rgb;
#else
		c.rgb = LUPE_E ? entfaerbtAn(q) : quelle.Load(int3(q, 0)).rgb;
#endif
	} else if (LUPE_G == 1) {
#ifdef LM_MINI
		if (false) {
#else
		if (LUPE_E) { // bilinear von Hand (Pixelmitte bei +0.5), mit entfärbten Nachbarn
#endif
			float2 tt = p - 0.5; float2 fr = frac(tt); int2 i0 = int2(floor(tt));
			float3 a0 = lerp(entfaerbtAn(i0), entfaerbtAn(i0 + int2(1, 0)), fr.x);
			float3 a1 = lerp(entfaerbtAn(i0 + int2(0, 1)), entfaerbtAn(i0 + int2(1, 1)), fr.x);
			c.rgb = lerp(a0, a1, fr.y);
		} else c = quelle.SampleLevel(weich, p / quellGroesse, 0);
	}
#ifndef LM_SCHLANK   // schlanke Fassung (Schnellstart): ohne kantenscharf - der Rest des Shaders ist dann derselbe
	else if (LUPE_G == 3) {
		float2 tt = p - 0.5; float2 fr = frac(tt); int2 i0 = int2(floor(tt));
		c.rgb = kantenscharf(fr, i0);
	}
#endif
	else {
		float2 tt = p - 0.5; float2 fr = frac(tt); int2 i0 = int2(floor(tt));
		float3 t[16];
		holeTaps(i0, t);
		c.rgb = bikubisch(fr, t);
	}
	if (ausnahme) return float4(0.12549, 0.12549, 0.12549, 1);
	float l = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));
#if !defined(LM_SPEZ) || LM_FG == 0
	if (LUPE_F == 1) c.rgb = 1.0 - c.rgb;
	else if (LUPE_F == 2) c.rgb = l;
	else if (LUPE_F == 5) c.rgb = helligkeitInvert(c.rgb);   // Helligkeit invertiert
#endif
#if !defined(LM_SPEZ) || LM_FG == 1
	if (LUPE_F == 3) {
		// Zweifarbig: Schrift und Grund in einstellbaren Farben (Standard gelb auf dunkelblau) - auf hellen UND dunklen Seiten.
		float schrift;
		[branch] if (zweiGrund.a > 1.5 && zweiGrund.a < 2.5) {
			// Alte Regel (nur Gegenprobe im Selbsttest): mittlere Helligkeit im Umkreis von ~16 Pixeln (Mip-Stufe 4); über 0,5 ist das Dunkle Schrift,
			// sonst das Helle. Auf kleinen Farbflächen (Knöpfe) mischte sich der Rand der Fläche hinein und die Entscheidung kippte (Volltest 27.10.).
			float umgebung = dot(quelle.SampleLevel(weich, p / quellGroesse, 4).rgb, float3(0.2126, 0.7152, 0.0722));
			float abweichung = umgebung > 0.5 ? umgebung - l : l - umgebung;
			schrift = smoothstep(0.08, 0.30, abweichung);
		} else {
			// Textwissen (28.10.): liegt das Pixel in einem Textlauf, den NVDA gemeldet hat (und der noch gilt), kennen wir Schrift- und Grundfarbe des Laufs. Dann entscheidet
			// die Lage der Pixelfarbe auf der Strecke Grund -> Schrift (ClearType und Glättung liegen dazwischen); das Raten mit Ringen entfällt. Liegt die Farbe weit neben der Strecke
			// (Markierung, Rechtschreib-Welle, andere Farbe im Rechteck) oder sind Schrift und Grund zu ähnlich, gilt wie sonst die Pixel-Rechnung darunter.
			bool wissen = false; schrift = 0;
			[branch] if (textWissen.x > 0.5) {
				const int2 pk = clamp(int2(floor(p)), int2(0, 0), int2(quellGroesse) - 1);
				const uint lauf = textMaske.Load(int3(pk, 0));
				[branch] if (lauf > 0) {
					const float3 sn = textFarben.Load(int3(lauf, 0, 0)).rgb, gn = textFarben.Load(int3(lauf, 1, 0)).rgb;
					const float3 dl = sn - gn; const float dd = dot(dl, dl);
					[branch] if (dd > 0.09) {
						const float3 vv = c.rgb - gn; const float tt = dot(vv, dl) / dd; const float3 ee = vv - tt * dl;
						[branch] if (length(ee) < 0.08 + 0.22 * sqrt(dd)) { schrift = smoothstep(0.30, 0.70, tt); wissen = true; }
					}
				}
			}
			[branch] if (!wissen) schrift = zweiEntscheid(p, c);
		}
		c.rgb = lerp(zweiGrund.rgb, zweiSchrift.rgb, schrift);
	}
#endif
#if !defined(LM_SPEZ) || LM_FG == 2
	if (LUPE_F == 4) c.rgb = smartInvert(c.rgb, p);   // Etappe A: smarte Invertierung
#endif
	c.rgb = farbAnpassung(c.rgb);                      // Etappe A: Helligkeit/Kontrast/Sättigung, Tönung
	c.a = 1;
	return c;
}

VsAus vsZeiger(uint id : SV_VertexID) {
	VsAus o;
	float2 uv = float2(id & 1, id >> 1);
	float2 px = zeigerRechteck.xy + uv * zeigerRechteck.zw;
	o.uv = uv;
	o.pos = float4(px / ausGroesse * float2(2, -2) + float2(-1, 1), 0, 1);
	return o;
}

Texture2D zlGrund : register(t15);   // Kopie der Ausgabe (grundKopieren): Zeiger-Lokator, invertierter Zeiger
)HLSL"
#define ZF_TEIL_HLSL
#include "zeigerform.inc"
#undef ZF_TEIL_HLSL
R"HLSL(
float4 psZeiger(VsAus e) : SV_Target {
	[branch] if (zfA.x > 0.5) return zfZeichnen(e);   // Vektorzeiger (zeigerform.inc)
	float4 s = zeiger.SampleLevel(weich, e.uv, 0);
	[branch] if (zeigerFuell.a > 1.5) { // invertiert (wie ZoomText 2024): einfarbig, je Pixel Weiß über dunklem und Schwarz über hellem Grund (t15 = Kopie der Ausgabe)
		float g = dot(zlGrund.Load(int3(int2(e.pos.xy), 0)).rgb, float3(0.2126, 0.7152, 0.0722));
		s.rgb = g < 0.5 ? float3(1, 1, 1) : float3(0, 0, 0);
	} else if (zeigerFuell.a > 0.5) { // Etappe A: schwarz -> Rand, weiß -> Füllung
		float l = saturate(dot(s.rgb, float3(0.2126, 0.7152, 0.0722)));
		s.rgb = lerp(zeigerRandF.rgb, zeigerFuell.rgb, l);
	}
	return s;
}

// Fokus-Rahmen: ein Viereck um das Objekt (innen + Dicke), das Innere bleibt frei. Läuft nach dem Filter - die Farbe bleibt, wie sie ist.
VsAus vsRahmen(uint id : SV_VertexID) {
	VsAus o;
	float2 uv = float2(id & 1, id >> 1);
	float d = rahmenFarbe.a;
	int art = int(rahmenArtF.x + 0.5);
	float2 px = lerp(rahmenInnen.xy - d, rahmenInnen.zw + d, uv);
	if (art == 1) px = lerp(rahmenInnen.xy, rahmenInnen.zw, uv);                                              // Block: genau das Objekt
	else if (art == 2) px = lerp(float2(rahmenInnen.x, rahmenInnen.w), float2(rahmenInnen.z, rahmenInnen.w + d), uv); // Unterstrich: Balken direkt unter der Unterkante
	o.uv = uv;
	o.pos = float4(px / ausGroesse * float2(2, -2) + float2(-1, 1), 0, 1);
	return o;
}

float4 psRahmen(VsAus e) : SV_Target {
	float2 p = e.pos.xy;
	int art = int(rahmenArtF.x + 0.5);
	if (art == 1) return float4(rahmenFarbe.rgb, rahmenArtF.y);   // Block: halbdurchsichtig (Mischen an)
	if (art == 2) return float4(rahmenFarbe.rgb, 1);              // Unterstrich: deckender Balken
	if (p.x >= rahmenInnen.x && p.x < rahmenInnen.z && p.y >= rahmenInnen.y && p.y < rahmenInnen.w) discard;
	return float4(rahmenFarbe.rgb, 1);
}

// ---------- Etappe A: Schreibmarke und Zeiger-Finder (eigene Durchgänge über dem Bild; Vollbild-Dreieck, Mischen an) ----------
// Schreibmarke, Lage in markeR (siehe markeLage), Art in etappeA.x: 1 Balken, 2 Keile oben/unten, 3 Rahmen (Ring außen um markeR, Dicke markeF.a).
float4 psMarke(VsAus e) : SV_Target {
	float2 p = e.pos.xy;
	int art = int(etappeA.x + 0.5);
	float L = markeR.x, O = markeR.y, R = markeR.z, U = markeR.w;
	float cov = 0;
	if (art == 1) {
		cov = (p.x >= L && p.x < R && p.y >= O && p.y < U) ? 1.0 : 0.0;
	} else if (art == 3) {
		float d = markeF.a;
		bool aussen = p.x >= L - d && p.x < R + d && p.y >= O - d && p.y < U + d;
		bool innen = p.x >= L && p.x < R && p.y >= O && p.y < U;
		cov = (aussen && !innen) ? 1.0 : 0.0;
	} else if (art == 2) {
		float cx = 0.5 * (L + R);
		float s = markeF.a * 3.0 + 6.0, h = s * 0.7;   // Höhe und halbe Breite der Keile
		float yo = (p.y - (O - 1.0 - s)) / s;           // oben: 0 an der Basis, 1 an der Spitze (Spitze liegt über der Schreibmarke)
		float yu = ((U + 1.0 + s) - p.y) / s;           // unten: gespiegelt
		float co = (yo >= 0.0 && yo < 1.0) ? saturate(h * (1.0 - yo) - abs(p.x - cx) + 0.5) : 0.0;
		float cu = (yu >= 0.0 && yu < 1.0) ? saturate(h * (1.0 - yu) - abs(p.x - cx) + 0.5) : 0.0;
		cov = max(co, cu);
	}
	if (cov <= 0.0) discard;
	return float4(markeF.rgb, cov);
}

// Vorstufe der smarten Invertierung: ein Wert "fotoartig" (0 = ruhig/Text/Fläche, 1 = Foto) je Block, siehe oben bei SM_BLOCK.
float4 psFoto(VsAus e) : SV_Target {
	const float eps2 = srPar.x;   // Farbabstand zum Quadrat (Selbsttest kann den alten, engeren nehmen)
	int2 mitte = int2(e.pos.xy) * SM_BLOCK + SM_BLOCK / 2;
	float3 t[25];
	[unroll] for (int y = 0; y < 5; y++)
		[unroll] for (int x = 0; x < 5; x++) t[y * 5 + x] = smartLade(mitte + int2(x - 2, y - 2) * SM_ABSTAND);
	int c[25];
	[unroll] for (int i = 0; i < 25; i++) {
		int n = 0;
		[unroll] for (int j = 0; j < 25; j++) { float3 v = t[i] - t[j]; n += dot(v, v) < eps2 ? 1 : 0; }
		c[i] = n;
	}
	int i1 = 0, n1 = -1;
	[unroll] for (int k = 0; k < 25; k++) if (c[k] > n1) { n1 = c[k]; i1 = k; }
	float3 m1 = t[i1];
	int n2 = 0;
	[unroll] for (int a = 0; a < 25; a++) {
		float3 v1 = t[a] - m1;
		if (dot(v1, v1) >= eps2) {
			int n = 0;
			[unroll] for (int b = 0; b < 25; b++) { float3 w = t[a] - t[b]; float3 u = t[b] - m1; n += (dot(w, w) < eps2 && dot(u, u) >= eps2) ? 1 : 0; }
			n2 = max(n2, n);
		}
	}
	float ruhig = float(n1 + n2) / 25.0;
	float foto = 1.0 - smoothstep(SM_R0, SM_R1, ruhig);
	// Runde 52 (F-Smart): glatte, gemalte Bilder und sehr saubere Fotos liegen mit ihren 25 Stellen oft innerhalb der Toleranz (also "ruhig"), sind aber
	// körnig (keine Stelle genau gleich der Hauptfarbe, Abweichung von einer Ebene 2-8 Stufen) UND bunt. Oberflächen sind entweder genau eben (Flächen, Text: viele
	// Stellen genau gleich), gleichmäßig verlaufend (Verlauf: Abweichung von der Ebene unter 1 Stufe) oder grau-körnig (Mica/Acryl: unbunt, ±2 Stufen).
	// Abschaltbar (Gegenprobe): srPar.z > 0,5 (mTestKornAus, --lupe-datei Bit 16384).
	[branch] if (foto < 0.5 && srPar.z < 0.5) {
		float3 kw = 0, kx = 0, ky = 0; float gleich = 0, bunt = 0;
		[unroll] for (int i4 = 0; i4 < 25; i4++) {
			kw += t[i4]; kx += t[i4] * float(i4 % 5 - 2); ky += t[i4] * float(i4 / 5 - 2);
			const float3 dm = abs(t[i4] - m1);
			gleich += max(dm.x, max(dm.y, dm.z)) <= SM_KORN_GLEICH ? 1.0 : 0.0;
			bunt += max(t[i4].r, max(t[i4].g, t[i4].b)) - min(t[i4].r, min(t[i4].g, t[i4].b));
		}
		kw /= 25.0; kx /= 50.0; ky /= 50.0; gleich /= 25.0; bunt /= 25.0;
		float krest = 0;
		[unroll] for (int i5 = 0; i5 < 25; i5++) { const float3 r = t[i5] - (kw + kx * float(i5 % 5 - 2) + ky * float(i5 / 5 - 2)); krest += dot(r, r); }
		krest = sqrt(krest / 75.0);
		// Runde 53: Korn muss ÜBERALL im Block sein, nicht nur an einer Kante. Ein Knopf auf dem Acryl der Taskleiste (rosa Fläche des aktiven Programms)
		// hat sonst Abweichung von der Ebene + Buntheit + wenige exakt gleiche Stellen wie ein gemaltes Bild; seine Nachbarpaare sind aber fast alle glatt oder Kante.
		float kpaare = 0;
		[unroll] for (int i6 = 0; i6 < 25; i6++) {
			if (i6 % 5 < 4) { const float3 dx = abs(t[i6 + 1] - t[i6]); const float m = max(dx.x, max(dx.y, dx.z)); kpaare += (m >= SM_KORN_PD0 && m <= SM_KORN_PD1) ? 1.0 : 0.0; }
			if (i6 < 20) { const float3 dy = abs(t[i6 + 5] - t[i6]); const float m = max(dy.x, max(dy.y, dy.z)); kpaare += (m >= SM_KORN_PD0 && m <= SM_KORN_PD1) ? 1.0 : 0.0; }
		}
		kpaare /= 40.0;
		float korn = smoothstep(SM_KORN_R0, SM_KORN_R1, krest) * (1.0 - smoothstep(SM_KORN_H0, SM_KORN_H1, krest))
			* smoothstep(SM_KORN_B0, SM_KORN_B1, bunt) * (1.0 - smoothstep(SM_KORN_G0, SM_KORN_G1, gleich)) * smoothstep(SM_KORN_P0, SM_KORN_P1, kpaare);
		// Runde 54 (F-Smart Teil 2): am Bildrand sehen die 25 Stellen (33 x 33 Pixel) die Seite neben dem Bild mit (Sprung, Ebene passt nicht) -> ein Streifen
		// von bis zu 16 Pixeln wurde invertiert. Darum dieselbe Prüfung auch in den vier Halbfenstern (3 x 5 bzw. 5 x 3 Stellen = 17 x 33 Pixel), die an der
		// Blockmitte anliegen: an einer Bildkante liegt das nach innen zeigende ganz im Bild. Halbfenster statt Viertel (3 x 3): die Viertel hielten auch kleine
		// bunte Symbole der Taskleiste stellenweise für Bild (Prototyp in numpy, Runde 54). "gleich" dort = größte Gruppe genau gleicher Stellen (die Hauptfarbe
		// des ganzen Blocks kann die Seite sein). Billige Merkmale (Buntheit, körnige Paare) zuerst: einfarbige Flächen und Text kosten fast nichts.
		// Abschaltbar (Gegenprobe): srPar.w > 0,5 (mTestKornTeilAus, --lupe-datei Bit 32768).
		[branch] if (korn < 0.5 && srPar.w < 0.5 && SM_KORN_TEIL) {
			[unroll] for (int hf = 0; hf < 4; hf++) {
				const int hw = hf < 2 ? 3 : 5, hh = hf < 2 ? 5 : 3;                   // 0/1: links/rechts (3 breit), 2/3: oben/unten (3 hoch)
				const int x0 = hf == 1 ? 2 : 0, y0 = hf == 3 ? 2 : 0;
				const int hn = hw * hh;
				float3 u[15];
				[unroll] for (int j = 0; j < 15; j++) u[j] = t[(y0 + j / hw) * 5 + x0 + j % hw];
				float ubunt = 0, upaare = 0;
				[unroll] for (int j1 = 0; j1 < 15; j1++) {
					ubunt += max(u[j1].r, max(u[j1].g, u[j1].b)) - min(u[j1].r, min(u[j1].g, u[j1].b));
					if (j1 % hw < hw - 1) { const float3 dx = abs(u[j1 + 1] - u[j1]); const float m = max(dx.x, max(dx.y, dx.z)); upaare += (m >= SM_KORN_PD0 && m <= SM_KORN_PD1) ? 1.0 : 0.0; }
					if (j1 < hn - hw) { const float3 dy = abs(u[j1 + hw] - u[j1]); const float m = max(dy.x, max(dy.y, dy.z)); upaare += (m >= SM_KORN_PD0 && m <= SM_KORN_PD1) ? 1.0 : 0.0; }
				}
				ubunt /= 15.0; upaare /= 22.0;
				// Auch die Linie durch die Blockmitte (parallel zur Kante, 5 Stellen) muss körnig sein (mindestens 2 von 4 Paaren): sonst zählte ein Block der
				// Taskleiste direkt unter Fotos (Einstellungen, Hintergrund-Vorschaubilder) mit seinem oberen Halbfenster als Bild -> heller Balken über der Taskleiste.
				float mlinie = 0;
				[unroll] for (int j5 = 0; j5 < 4; j5++) {
					const float3 dl = hf < 2 ? abs(t[(j5 + 1) * 5 + 2] - t[j5 * 5 + 2]) : abs(t[10 + j5 + 1] - t[10 + j5]);
					const float m = max(dl.x, max(dl.y, dl.z)); mlinie += (m >= SM_KORN_PD0 && m <= SM_KORN_PD1) ? 1.0 : 0.0;
				}
				const float vor = mlinie >= 2.0 ? smoothstep(SM_KORN_B0, SM_KORN_B1, ubunt) * smoothstep(SM_KORN_P0, SM_KORN_P1, upaare) : 0.0;
				[branch] if (vor > 0.5) {
					float3 uw = 0, ux = 0, uy = 0; float ugleich = 0, urest = 0;
					[unroll] for (int j2 = 0; j2 < 15; j2++) {
						const float fx = float(j2 % hw) - 0.5 * float(hw - 1), fy = float(j2 / hw) - 0.5 * float(hh - 1);
						uw += u[j2]; ux += u[j2] * fx; uy += u[j2] * fy;
						float n = 0;
						[unroll] for (int j3 = 0; j3 < 15; j3++) { const float3 d = abs(u[j2] - u[j3]); n += max(d.x, max(d.y, d.z)) <= SM_KORN_GLEICH ? 1.0 : 0.0; }
						ugleich = max(ugleich, n);
					}
					uw /= 15.0; ux /= (hw == 3 ? 10.0 : 30.0); uy /= (hh == 3 ? 10.0 : 30.0); ugleich /= 15.0;
					[unroll] for (int j4 = 0; j4 < 15; j4++) {
						const float fx = float(j4 % hw) - 0.5 * float(hw - 1), fy = float(j4 / hw) - 0.5 * float(hh - 1);
						const float3 r = u[j4] - (uw + ux * fx + uy * fy); urest += dot(r, r);
					}
					urest = sqrt(urest / 45.0);
					korn = max(korn, vor * smoothstep(SM_KORN_R0, SM_KORN_R1, urest) * (1.0 - smoothstep(SM_KORN_H0, SM_KORN_H1, urest)) * (1.0 - smoothstep(SM_KORN_G0, SM_KORN_G1, ugleich)));
				}
			}
		}
		foto = max(foto, korn);
	}
	// Weicher Verlauf (Volltest 27.10.: der hellblaue Hintergrund des Windows-Bildes galt als ruhig und wurde braun invertiert): die 25 Stellen liegen fast
	// genau auf einer schiefen Ebene (Farbe ändert sich gleichmäßig über 32 Pixel, ohne Kante und ohne Rauschen). Er bekommt a = SM_VERLAUF_A (unter 0,5:
	// für sich allein KEIN Foto - Verläufe in Oberflächen bleiben invertiert); das Löcherfüllen (CPU) nimmt solche Blöcke nur zu einem echten Foto hinzu,
	// mit dem sie zusammenhängen. Abschaltbar (Gegenprobe): srPar.y > 0,5 (mTestVerlaufAus).
	[branch] if (foto < SM_VERLAUF_A && srPar.y < 0.5) {
		float3 mw = 0, gx = 0, gy = 0;
		[unroll] for (int i2 = 0; i2 < 25; i2++) { mw += t[i2]; gx += t[i2] * float(i2 % 5 - 2); gy += t[i2] * float(i2 / 5 - 2); }
		mw /= 25.0; gx /= 50.0; gy /= 50.0;   // Steigung je Stelle (8 Pixel)
		float rest = 0;
		[unroll] for (int i3 = 0; i3 < 25; i3++) { const float3 r = t[i3] - (mw + gx * float(i3 % 5 - 2) + gy * float(i3 / 5 - 2)); rest += dot(r, r); }
		rest = sqrt(rest / 75.0);                                   // mittlere Abweichung von der Ebene je Kanal
		const float steigung = 4.0 * sqrt((dot(gx, gx) + dot(gy, gy)) / 3.0);   // Farbänderung über 32 Pixel
		const float verlauf = smoothstep(SM_VERLAUF_S0, SM_VERLAUF_S1, steigung) * (1.0 - smoothstep(SM_VERLAUF_R0, SM_VERLAUF_R1, rest));
		if (verlauf > 0.5) foto = SM_VERLAUF_A;   // genau dieser Wert kennzeichnet den Verlauf für das Löcherfüllen (halb fotoartige Blöcke am Fotorand liegen daneben)
	}
	return float4(m1, foto);
}

// Morphologie und Hintergrund-Suche der smarten Invertierung (siehe oben). srPar: xy = Richtung (1,0)/(0,1), z = Radius in Blöcken,
// w = Betriebsart 0 Erweitern (Maximum), 1 Zusammenziehen (Minimum), 2 Hintergrund-Suche. Eingabe fotoEin (a), bei 2 zusätzlich fotoRoh.
// Foto-Maske mit angewandter Füllmaske (gefüllte Foto-Rechtecke zählen ganz als Foto)
// 11.12.2026: a um 0,33 (85) = kleines Objekt, das ganz invertiert wird ("kein Foto", siehe fuellRechnen)
float fotoMitFuell(int2 q) { const float fa = fotoFuell.Load(int3(q, 0)).a; return fa > 0.5 ? 1.0 : (fa > 0.2 ? 0.0 : fotoEin.Load(int3(q, 0)).a); }

float4 psFotoNach(VsAus e) : SV_Target {
	int2 q = int2(e.pos.xy);
	uint bw, bh; fotoEin.GetDimensions(bw, bh);
	int2 grenze = int2(bw, bh) - 1;
	int modus = int(srPar.w + 0.5);
	if (modus < 2) {
		int r = int(srPar.z + 0.5);
		float v = modus == 0 ? 0.0 : 1.0;
		[loop] for (int i = -r; i <= r; i++) {
			float a = fotoEin.Load(int3(clamp(q + int2(srPar.xy) * i, int2(0, 0), grenze), 0)).a;
			v = modus == 0 ? max(v, a) : min(v, a);
		}
		return float4(v, v, v, v);
	}
	if (fotoMitFuell(q) < 0.5) return float4(0, 0, 0, 0);
	float beste = 1.0e9; float3 hg = float3(0, 0, 0); bool gefunden = false;
	[loop] for (int dy = -SM_HG_R; dy <= SM_HG_R; dy++)
		[loop] for (int dx = -SM_HG_R; dx <= SM_HG_R; dx++) {
			int2 s = q + int2(dx, dy);
			if (s.x < 0 || s.y < 0 || s.x > grenze.x || s.y > grenze.y) continue;
			float4 roh = fotoRoh.Load(int3(s, 0));
			float d = float(dx * dx + dy * dy);
			if (fotoMitFuell(s) < 0.5 && roh.a < 0.5 && d < beste) { beste = d; hg = roh.rgb; gefunden = true; }
		}
	const bool gefuellt = fotoFuell.Load(int3(q, 0)).a > 0.5;   // Block liegt in einem gefüllten Foto-Rechteck
	if (gefunden) return float4(hg, gefuellt ? 0.58 : 0.5);
	return float4(0, 0, 0, gefuellt ? 0.68 : 1.0);
}

// Zeiger-Finder: drei gestaffelte, schrumpfende Ringe um die Zeigerspitze (etappeA.zw). Gleiche Rechnung wie finderRadius.
// Jeder Ring besteht von innen nach außen (und gespiegelt nach innen) aus: Kern in kräftigem Magenta (Breite FINDER_KERN = 7 Ausgabe-Pixel),
// hellem Saum (FINDER_LICHT je Seite) und dunklem Saum (FINDER_DUNKEL je Seite). Der Kern hebt sich von Weiß, der dunkle Saum von Weiß/Hellem,
// der helle Saum von Schwarz/Dunklem ab - auf jedem Grund bleibt der Ring deutlich sichtbar (vorher: dünn, weiß mit 2 Pixel schwarzem Rand).
#define FINDER_RINGE 3
#define FINDER_VERSATZ 0.18
#define FINDER_LAUF 0.64
#define FINDER_KERN 7.0
#define FINDER_LICHT 1.5
#define FINDER_DUNKEL 2.0
#define FINDER_BREITE 6.0     // alte Darstellung (nur Selbsttest-Gegenprobe)
#define FINDER_RAND 2.0
static const float3 FINDER_FARBE = float3(1.0, 0.0, 0.8);
float4 psFinder(VsAus e) : SV_Target {
	float f = etappeA.y;
	if (f < 0.0) discard;
	float dist = length(e.pos.xy - etappeA.zw);
	const bool alt = finderF.w > 0.5;
	float kern = 0, licht = 0, dunkel = 0;
	[unroll] for (int k = 0; k < FINDER_RINGE; k++) {
		float lk = f - float(k) * FINDER_VERSATZ;
		float u = saturate(lk / FINDER_LAUF);
		if (lk > 0.0 && u < 1.0) {
			float r = lerp(finderF.x, finderF.y, 1.0 - (1.0 - u) * (1.0 - u));
			float band = abs(dist - r);
			if (alt) {
				kern = max(kern, saturate(FINDER_BREITE * 0.5 - band + 0.5));
				dunkel = max(dunkel, saturate(FINDER_BREITE * 0.5 + FINDER_RAND - band + 0.5));
			} else {
				kern = max(kern, saturate(FINDER_KERN * 0.5 - band + 0.5));
				licht = max(licht, saturate(FINDER_KERN * 0.5 + FINDER_LICHT - band + 0.5));
				dunkel = max(dunkel, saturate(FINDER_KERN * 0.5 + FINDER_LICHT + FINDER_DUNKEL - band + 0.5));
			}
		}
	}
	if (dunkel <= 0.0) discard;
	if (alt) { float w = saturate(kern / dunkel); return float4(w, w, w, dunkel); }
	float3 farbe = lerp(lerp(float3(0, 0, 0), float3(1, 1, 1), saturate(licht / dunkel)), FINDER_FARBE, saturate(kern / max(licht, 1.0e-4)));
	return float4(farbe, dunkel);
}

// Dauerhafter Zeiger-Lokator: Kreis, Vollkreuz (Linien über die ganze Ausgabe) oder kurzes Fadenkreuz um die Zeigerspitze (zlokM). Die Maße stehen auch in C++
// (zlRadius, zlLuecke, zlArm, zlBreite, zlDunkel; Selbsttest prüft). Von innen nach außen: Kern in der Farbe (Breite 2 + Größe), dunkler Saum (3 + 0,75 x Kernbreite, also ein
// kräftiges Band auch um helle Farben wie Gelb auf Weiß), heller Saum (1,5 Pixel):
// so steht die Linie auf hellem Grund (dunkler Saum) wie auf dunklem Grund (heller Saum, nur dort: auf hellem Grund würde er die Linie auswaschen; er blendet mit der Grundhelligkeit
// aus, die aus der Kopie der Ausgabe gelesen wird). Die Kreuze lassen in der Mitte eine Lücke für den Zeiger.
float4 psZLok(VsAus e) : SV_Target {
	int art = int(zlokP.x + 0.5);
	int g = clamp(int(zlokP.y + 0.5), 1, 3);
	float2 a = abs(e.pos.xy - zlokM.xy);
	float s = max(zlokM.z, 1.0);   // Größenfaktor: wächst mit dem gezeichneten Zeiger (zlSkala)
	float breite = (2.0 + float(g)) * min(sqrt(s), 2.0);
	float d;
	if (art == 1) {
		float rad = (g == 1 ? 30.0 : (g == 2 ? 46.0 : 66.0)) * s;
		d = abs(length(a) - rad);
	} else {
		float luecke = (8.0 + 4.0 * float(g)) * s;
		float arm = art == 2 ? 1.0e6 : (g == 1 ? 60.0 : (g == 2 ? 100.0 : 150.0)) * s;
		float dh = length(float2(max(0.0, max(luecke - a.x, a.x - arm)), a.y));
		float dv = length(float2(max(0.0, max(luecke - a.y, a.y - arm)), a.x));
		d = min(dh, dv);
	}
	float sd = zlokP.w > 0.5 ? 1.5 : 3.0 + 0.75 * breite;   // Breite des dunklen Saums (Gegenprobe: alte 1,5 Pixel); gleich wie zlDunkel in C++
	float kern = saturate(breite * 0.5 - d + 0.5);
	float dunkel = saturate(breite * 0.5 + sd - d + 0.5);
	float hell = saturate(breite * 0.5 + sd + 1.5 - d + 0.5);
	if (hell <= 0.0) discard;
	if (zlokP.w > 0.5) {   // alter Stand (nur Gegenprobe im Selbsttest): immer heller Saum
		float3 farbeAlt = lerp(lerp(float3(1, 1, 1), float3(0, 0, 0), saturate(dunkel / hell)), zlokF.rgb, saturate(kern / max(dunkel, 1.0e-4)));
		return float4(farbeAlt, hell * zlokP.z);
	}
	// Grund unter dem Pixel (Kopie der Ausgabe, so wie er im Bild erscheint, also nach allen Filtern): der helle Saum gilt nur auf dunklem Grund (voll bis Helligkeit 0,55, weg ab 0,75)
	float3 grund = zlGrund.Load(int3(int2(e.pos.xy), 0)).rgb;
	float hellGrund = saturate((0.75 - dot(grund, float3(0.299, 0.587, 0.114))) / 0.2);
	float3 aus = lerp(grund, float3(1, 1, 1), hell * hellGrund);
	aus = lerp(aus, float3(0, 0, 0), dunkel);
	aus = lerp(aus, zlokF.rgb, kern);
	return float4(aus, zlokP.z);
}

// Wort-Marke (Mitlesen): Block (halbdurchsichtig), Unterstrich (unter dem Rechteck) oder Rahmen (außen um das Rechteck). Läuft nach dem Filter.
float4 psWort(VsAus e) : SV_Target {
	float2 p = e.pos.xy;
	int art = int(wortA.x + 0.5);
	float t = wortA.y;
	float L = wortR.x, O = wortR.y, R = wortR.z, U = wortR.w;
	bool innen = p.x >= L && p.x < R && p.y >= O && p.y < U;
	float cov = 0;
	if (art == 1) cov = innen ? 1.0 : 0.0;
	else if (art == 2) cov = (p.x >= L && p.x < R && p.y >= U && p.y < U + t) ? 1.0 : 0.0;
	else if (art == 3) {
		bool aussen = p.x >= L - t && p.x < R + t && p.y >= O - t && p.y < U + t;
		cov = (aussen && !innen) ? 1.0 : 0.0;
	}
	if (cov <= 0.0) discard;
	return float4(wortF.rgb, cov * wortF.a);
}

// Einfrieransicht: Rahmen, dunkle Füllung neben dem Inhalt (Seitenverhältnis erhalten) und eine kleine Nummer oben links im Kasten. Läuft NACH dem Inhalt des Kastens
// (psLupe im Inhalts-Rechteck), mit dem Viewport auf dem Kasten; was zum Inhalt gehört, bleibt unberührt (discard).
float4 psEinfrier(VsAus e) : SV_Target {
	float2 p = e.pos.xy;
	if (!(p.x >= einfK.x && p.x < einfK.z && p.y >= einfK.y && p.y < einfK.w)) discard;
	float d = einfF.w;
	float3 rf = einfF.rgb;
	if (!(p.x >= einfK.x + d && p.x < einfK.z - d && p.y >= einfK.y + d && p.y < einfK.w - d)) return float4(rf, 1);
	float s = einfN.y;
	if (s > 0.5) {   // Schild oben links innen: 5 x 7 Punkte, darin die Ziffer als 3 x 5 Punkte (Bitmuster zeilenweise, höchstes Bit = oben links)
		float2 q = p - float2(einfK.x + d, einfK.y + d);
		if (q.x < 5.0 * s && q.y < 7.0 * s) {
			int sp = int(floor(q.x / s)) - 1, ze = int(floor(q.y / s)) - 1;
			int nr = int(einfN.x + 0.5);
			uint m = nr == 1 ? 11415u : (nr == 2 ? 29671u : (nr == 3 ? 29647u : 23497u));
			bool punkt = sp >= 0 && sp < 3 && ze >= 0 && ze < 5 && ((m >> uint(14 - (ze * 3 + sp))) & 1u) != 0u;
			float lum = dot(rf, float3(0.2126, 0.7152, 0.0722));
			return float4(punkt ? (lum > 0.5 ? float3(0, 0, 0) : float3(1, 1, 1)) : rf, 1);
		}
	}
	if (p.x >= einfC.x && p.x < einfC.z && p.y >= einfC.y && p.y < einfC.w) {
		if (einfN.z > 1.5) {   // Zeilenumbruch: zwischen den Stücken eine Trennlinie in der Rahmenfarbe
			float n = floor(einfN.z + 0.5), tl = einfN.w;
			float ch = floor((einfC.w - einfC.y - (n - 1.0) * tl) / n + 0.5);
			float rel = p.y - einfC.y;
			float per = ch + tl;
			float inn = rel - floor(rel / per) * per;
			if (inn >= ch) return float4(rf, 1);
			// Überlappung: am Anfang der Zeilen 2 bis n steht das Ende der Zeile darüber noch einmal; eine Linie am Ende dieses Stücks zeigt, wo die Zeile darüber aufhörte
			if (einfU.x > 0.5 && rel >= per) {
				float nahtX = einfC.x + einfU.x;
				if (p.x >= nahtX - einfU.y && p.x < nahtX) return float4(rf, 1);
			}
		}
		discard;
	}
	return float4(rf * 0.2, 1);
}

// ---------- Etappe B: Rahmen um Linse/Zeile (innen am Rand der Ausgabe) und Übersichts-Rahmen (innen am Rand des Ausschnitts), ohne Mischen, vom Filter unberührt ----------
// Neubau Kern: Änderungs-Rechtecke prüfen. Windows meldet Änderungen auch verdeckter Fenster und des ausgeblendeten Zeigers (gemessen: ständig
// 689x43 Pixel eines verdeckten Programms) - das neue Erfassungsbild (t18) wird mit der Kopie (t0) verglichen; gleiche Pixel fallen weg (discard),
// eine Occlusion-Abfrage zählt die geänderten. Kein Ziel nötig (es wird nichts geschrieben).
Texture2D vgNeu : register(t18);
float4 psVergleich(VsAus e) : SV_Target {
	const int2 q = int2(e.pos.xy);
	const float3 a = vgNeu.Load(int3(q, 0)).rgb, b = quelle.Load(int3(q, 0)).rgb;
	if (a.r == b.r && a.g == b.g && a.b == b.b) discard;
	return float4(0, 0, 0, 0);
}

float4 psRahmenB(VsAus e) : SV_Target {
	float2 p = e.pos.xy;
	float3 farbe = float3(0, 0, 0);
	bool treffer = false;
	[branch] if (linseF.x > 0.0) {
		float d = linseF.x;
		bool innen = p.x >= d && p.y >= d && p.x < ausGroesse.x - d && p.y < ausGroesse.y - d;
		if (!innen) { treffer = true; farbe = linseF.yzw; }
	}
	[branch] if (uebF.x > 0.0) {
		float d = uebF.x;
		bool imRahmen = p.x >= uebR.x && p.y >= uebR.y && p.x < uebR.z && p.y < uebR.w;
		bool innen = p.x >= uebR.x + d && p.y >= uebR.y + d && p.x < uebR.z - d && p.y < uebR.w - d;
		if (imRahmen && !innen) { treffer = true; farbe = uebF.yzw; }
	}
	if (!treffer) discard;
	return float4(farbe, 1);
}
)HLSL";

#ifndef SM_FUELL_MIN
#define SM_FUELL_MIN 7        // Löcherfüllen: kleinste Breite/Höhe eines Foto-Bereichs in Blöcken (7 x 4 = 28 Quellpixel)
#endif
#ifndef SM_FUELL_MAXDICHTE
#define SM_FUELL_MAXDICHTE 100 // Löcherfüllen: obere Grenze der Dichte in Prozent (Bereiche ohne jedes Loch werden trotzdem markiert: dort gelten die Lücken-Regeln)
#endif
#ifndef SM_FUELL_SPRUNG
#define SM_FUELL_SPRUNG 6     // Löcherfüllen: so viele Blöcke (24 Quellpixel) um ein Foto darf das Wachsen zu seinem weichen Hintergrund überspringen
#endif
#ifndef SM_FUELL_DICHTE
#define SM_FUELL_DICHTE 15    // Löcherfüllen: so viel Prozent des umschließenden Rechtecks müssen Foto sein (Fotos mit Rahmen/Lupe haben viele Löcher)
#endif
#ifndef SM_KLEIN_MAX
#define SM_KLEIN_MAX 40       // 11.12.2026: "kleines Objekt" (Symbol, Knopf): Umriss höchstens so viele Blöcke breit und hoch (40 x 4 = 160 Quellpixel) ...
#endif
#ifndef SM_KLEIN_HELL
#define SM_KLEIN_HELL 165     // ... im Mittel mindestens so hell (häufigste Blockfarben, 0..255) ...
#endif
#ifndef SM_KLEIN_BUNT
#define SM_KLEIN_BUNT 85      // ... und höchstens so bunt (max - min der Kanäle; ein farbiges Zeichen im Symbol darf sein): dann ganz invertiert wie die Oberfläche
#endif

struct Konstanten {
	float ursprungX, ursprungY, quellB, quellH;
	float zoom; int filter; int glaettung; int entfaerben;
	float zx, zy, zb, zh;
	float schriftR, schriftG, schriftB, schriftA;
	float grundR, grundG, grundB, grundA;
	float rahmenL, rahmenO, rahmenR, rahmenU;
	float rahmenFR, rahmenFG, rahmenFB, rahmenDicke;
	int ausnAnzahl; float ausB, ausH, schutzAus;
	int regOx, regOy, regGx, regGy;
	float srPush, srLam, srBlur, srEps;
	float ausn[17 * 4];
	// Etappe A (Reihenfolge wie im Shader, immer am Ende)
	float faH, faK, faS, faAktiv;
	float toenR, toenG, toenB, toenSt;
	float zfR, zfG, zfB, zfAktiv;
	float zrR, zrG, zrB, zrPad;
	float markeL, markeO, markeR, markeU;
	float markeFR, markeFG, markeFB, markeDicke;
	float markeArt, finderP, finderMx, finderMy;
	float finderRaussen, finderRinnen, finderPad1, finderPad2;
	// Etappe B (Reihenfolge wie im Shader, immer am Ende)
	float linseD, linseR, linseG, linseB;
	float uebL, uebO, uebR, uebU;
	float uebD, uebFR, uebFG, uebFB;
	// Schrift v4 (Reihenfolge wie im Shader, immer am Ende)
	float srGrau, srBinGlatt, srBinLam, srBinPush;
	// Ortsnahe Tonfarben (Reihenfolge wie im Shader, immer am Ende)
	float ksTonAus, smartLinieAus, eckeAlt, fotoFlaecheAus;
	// Zeiger-Lokator und Wort-Marke (Reihenfolge wie im Shader, immer am Ende)
	float zlArt, zlGroesse, zlDeckkraft, zlPad;
	float zlR, zlG, zlB, zlPad2;
	float zlMx, zlMy, zlPad3, zlPad4;
	float wortL, wortO, wortR, wortU;
	float wortFR, wortFG, wortFB, wortDeckkraft;
	float wortArt, wortDicke, wortPad1, wortPad2;
	// Einfrieransicht (Reihenfolge wie im Shader, immer am Ende)
	float einfKl, einfKo, einfKr, einfKu;
	float einfCl, einfCo, einfCr, einfCu;
	float einfFR, einfFG, einfFB, einfDicke;
	float einfNr, einfSkala, einfZeilen, einfTrenn;
	// Fokus-Rahmen-Art (Reihenfolge wie im Shader, immer am Ende)
	float rahmenArt, rahmenDeck, rahmenArtPad1, rahmenArtPad2;
	// Einfrieransicht: Überlappung der Zeilen (Reihenfolge wie im Shader, immer am Ende)
	float einfUeberl, einfUeberlDicke, einfUeberlPad1, einfUeberlPad2;
	// Textwissen für "zweifarbig" (Reihenfolge wie im Shader, immer am Ende)
	float textWissenAn, zweiLinieAus, zweiWeichAus, textWissenPad3;
	// Vektorzeiger (Reihenfolge wie im Shader, immer am Ende; zeigerform.inc)
	float zfForm, zfMass, zfZeit, zfPad1;
	float zfHotX, zfHotY, zfHx, zfHy;
};

LRESULT CALLBACK fensterProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
	if (m == WM_NCHITTEST) return HTTRANSPARENT;
	return DefWindowProcW(h, m, w, l);
}

// ---------- Bildschirmteilung: Griff (ziehbare Trennlinie) ----------
// Das Griff-Fenster lebt im Zeichenfaden (wie das Lupenfenster) und seine Nachrichten laufen in dessen Nachrichtenschleife. Darum gehört dieser Zustand
// nur dem Zeichenfaden (kein Mutex nötig); nach aussen gehen nur die Atome gGriffZieht/gGriffGezogen und der Anteil der Ansicht.
struct GriffLage {
	int art = 0; RECT bs{}, st{};          // Seite der Lupe, Bildschirm und Streifen (vom Zeichenfaden aktuell gehalten)
	int versatz = 0;                       // beim Greifen: Maus minus Innenkante des Streifens (entlang der Ziehrichtung), damit die Linie nicht springt
	int startPromille = 0, gegeben = 0;    // Anteil beim Greifen / zuletzt an die Ansicht gegeben
	int ausstehend = -1;                   // noch nicht weitergegeben (60-ms-Takt), -1 = nichts
	ULONGLONG letzteMs = 0;
};
GriffLage gGriffLage;
const UINT_PTR GRIFF_TIMER = 1;
const ULONGLONG GRIFF_TAKT_MS = 60;

int promilleVonAnteil(float a) { return int(a * 1000.0f + 0.5f); }

void griffAnteilGeben(int promille) {
	if (gAnsichtArt.load() != gGriffLage.art || !artAngedockt(gGriffLage.art)) return;
	gAnsichtAnteil = begrenzeAnteilArt(gGriffLage.art, float(promille) / 1000.0f);
	gAnsichtZaehler++; gSchmutz++;
	gGriffLage.gegeben = promille; gGriffLage.ausstehend = -1; gGriffLage.letzteMs = GetTickCount64();
}
int griffPromilleAusMaus() {
	POINT c{}; GetCursorPos(&c);
	if (gGriffLage.art <= 2) c.x -= gGriffLage.versatz; else c.y -= gGriffLage.versatz;
	return anteilAusMaus(gGriffLage.art, gGriffLage.bs, c);
}

void griffMalen(HWND h) {
	PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
	RECT c; GetClientRect(h, &c);
	const bool senkrecht = gGriffLage.art <= 2;                       // Linie steht senkrecht (Seite links/rechts): Dicke = Breite
	const int dicke = senkrecht ? c.right - c.left : c.bottom - c.top, laenge = senkrecht ? c.bottom - c.top : c.right - c.left;
	const int rand = std::max(2, dicke / 5);
	HBRUSH dunkel = CreateSolidBrush(RGB(0x20, 0x20, 0x20)), hell = CreateSolidBrush(RGB(0xF2, 0xF2, 0xF2)), strich = CreateSolidBrush(RGB(0x3A, 0x3A, 0x3A));
	auto flaeche = [&](int q0, int q1, int l0, int l1, HBRUSH b) { // q = quer zur Linie (Dicke), l = längs
		RECT r = senkrecht ? RECT{ c.left + q0, c.top + l0, c.left + q1, c.top + l1 } : RECT{ c.left + l0, c.top + q0, c.left + l1, c.top + q1 };
		FillRect(dc, &r, b);
	};
	flaeche(0, dicke, 0, laenge, hell);
	flaeche(0, rand, 0, laenge, dunkel);
	flaeche(dicke - rand, dicke, 0, laenge, dunkel);
	{ // kurzer Griff-Strich in der Mitte
		const int sl = std::max(dicke * 4, 24), sq = std::max(2, dicke / 4);
		const int l0 = std::max(0, laenge / 2 - sl / 2), l1 = std::min(laenge, l0 + sl), q0 = std::max(rand, dicke / 2 - sq / 2), q1 = std::min(dicke - rand, q0 + sq);
		if (q1 > q0 && l1 > l0) flaeche(q0, q1, l0, l1, strich);
	}
	DeleteObject(dunkel); DeleteObject(hell); DeleteObject(strich);
	EndPaint(h, &ps);
}

// ---------- Anfasser der Apps-Seite (Tafelkamera, 01.12.2026): Griffknopf an der Trennlinie + Lasche am Rand ----------
// Das Add-on meldet mit lm_setzeAnfasser, wo die Trennlinie liegt; die Maschine zeigt im Griff-Fenster (gleiche Art Fenster wie der Griff der angedockten
// Ansicht: oberstes Fenster, nimmt nie den Fokus, von Bildschirmfotos ausgenommen) einen Knopf (modus 1) bzw. eine Lasche am Rand (modus 2).
// Beim Ziehen folgt nur der Knopf der Maus; Anteil der Apps in Promille steht in gAnfPromille (Add-on liest ihn alle 20 ms und setzt Fenster und Lupen-Bereich).
struct AnfasserEin { int modus = 0, appsRechts = 1; RECT bs{}; int linie = 0, minP = 200, maxP = 800, wegP = 80; };
std::mutex gAnfSperre; AnfasserEin gAnf;
std::atomic<int> gAnfModus{0}, gAnfZieht{0}, gAnfZaehler{0}, gAnfEreignis{0}, gAnfPromille{0}, gAnfLinie{0};
struct AnfasserZug { int versatz = 0, startPromille = 0; };
AnfasserZug gAnfZug; std::atomic<int> gAnfDbg{0};

// Reine Rechnung (im Selbsttest geprüft): Anteil der Apps-Seite in Promille aus der Mausstelle x (schon um den Versatz korrigiert).
// Unter wegP = weggeschoben (*weg = true, Anteil 0); zwischen wegP und minP wird auf minP gehalten, über maxP auf maxP; mit snap rastet er bei 25/33/50/67/75 % ein (+-2 %).
int anfasserPromille(RECT bs, bool appsRechts, int x, int minP, int maxP, int wegP, bool snap, bool* weg) {
	const int b = std::max(1, int(bs.right - bs.left));
	long long p = appsRechts ? (long long)(bs.right - x) * 1000 / b : (long long)(x - bs.left) * 1000 / b;
	p = std::max<long long>(0, std::min<long long>(1000, p));
	if (weg) *weg = p < wegP;
	if (p < wegP) return 0;
	if (snap) { static const int ZIELE[5] = { 250, 333, 500, 667, 750 }; for (int s : ZIELE) if (std::abs(int(p) - s) <= 20) { p = s; break; } }
	return int(std::max<long long>(minP, std::min<long long>(maxP, p)));
}
// Linie (x) zu einem Anteil der Apps in Promille
int anfasserLinie(RECT bs, bool appsRechts, int promille) {
	const int b = bs.right - bs.left, w = int((long long)b * promille / 1000);
	return appsRechts ? bs.right - w : bs.left + w;
}
// Fenster des Anfassers: Knopf = auf der Lupen-Seite der Linie, senkrecht in der Mitte; Lasche = am Bildschirmrand der Apps-Seite
RECT anfasserRect(const AnfasserEin& a, int linie, int dpi) {
	const double f = std::max(96, dpi) / 96.0;
	const int h = int(120 * f + 0.5), mitte = (a.bs.top + a.bs.bottom) / 2;
	const int w = a.modus == 2 ? int(30 * f + 0.5) : int(56 * f + 0.5);
	int l;
	if (a.modus == 2) l = a.appsRechts ? a.bs.right - w : a.bs.left;
	else l = a.appsRechts ? linie - w : linie;
	return RECT{ l, mitte - h / 2, l + w, mitte - h / 2 + h };
}
void anfasserZeichne(HDC dc, RECT c) {
	const int w = c.right - c.left, hoch = c.bottom - c.top, modus = gAnfModus.load();
	const bool zieht = gAnfZieht.load() != 0;
	HBRUSH rand = CreateSolidBrush(RGB(0x00, 0x00, 0x00)), flaeche = CreateSolidBrush(zieht ? RGB(0xFF, 0xD2, 0x00) : RGB(0xF2, 0xF2, 0xF2)), rille = CreateSolidBrush(RGB(0x20, 0x20, 0x20));
	FillRect(dc, &c, rand);
	const int r = std::max(2, w / 14);
	RECT in{ c.left + r, c.top + r, c.right - r, c.bottom - r };
	FillRect(dc, &in, flaeche);
	if (modus == 1) { // drei Rillen quer zur Ziehrichtung in der Mitte
		const int rb = std::max(3, w / 12), ab = std::max(4, w / 8), g = 3 * rb + 2 * ab, x0 = c.left + (w - g) / 2, y0 = c.top + hoch / 4, y1 = c.bottom - hoch / 4;
		for (int i = 0; i < 3; i++) { RECT s{ x0 + i * (rb + ab), y0, x0 + i * (rb + ab) + rb, y1 }; FillRect(dc, &s, rille); }
	} else { // Lasche: Pfeil-Strich zur Mitte hin
		const int rb = std::max(3, w / 6); RECT s{ c.left + (w - rb) / 2, c.top + hoch / 4, c.left + (w - rb) / 2 + rb, c.bottom - hoch / 4 };
		FillRect(dc, &s, rille);
	}
	DeleteObject(rand); DeleteObject(flaeche); DeleteObject(rille);
}
void anfasserMalen(HWND h) {
	PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
	RECT c; GetClientRect(h, &c);
	anfasserZeichne(dc, c);
	EndPaint(h, &ps);
}
LRESULT CALLBACK anfasserProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
	if (m == WM_LBUTTONDOWN) gAnfDbg += 1000; else if (m == WM_LBUTTONUP) gAnfDbg += 1000000; else if (m == WM_CAPTURECHANGED) gAnfDbg += 10; else gAnfDbg += 1;
	switch (m) {
	case WM_NCHITTEST: return HTCLIENT;
	case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
	case WM_ERASEBKGND: return 1;
	case WM_PAINT: anfasserMalen(h); return 0;
	case WM_PRINTCLIENT: { RECT c; GetClientRect(h, &c); anfasserZeichne(reinterpret_cast<HDC>(w), c); return 0; }   // PrintWindow (Belegbilder)
	case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32644) /* IDC_SIZEWE */)); return TRUE;
	case WM_LBUTTONDOWN: {
		AnfasserEin a; { std::lock_guard<std::mutex> g(gAnfSperre); a = gAnf; }
		if (a.modus == 2) { gAnfEreignis = 3; gAnfZaehler++; return 0; }   // Lasche: ein Klick holt die Teilung zurück
		if (a.modus != 1) return 0;
		POINT c{}; GetCursorPos(&c);
		gAnfZug.versatz = c.x - a.linie;
		bool weg = false; gAnfZug.startPromille = anfasserPromille(a.bs, a.appsRechts != 0, a.linie, 0, 1000, 0, false, &weg);
		gAnfPromille = gAnfZug.startPromille; gAnfLinie = a.linie;
		gAnfZieht = 1; InvalidateRect(h, nullptr, FALSE);
		SetCapture(h);
		return 0;
	}
	case WM_MOUSEMOVE: {
		if (!gAnfZieht.load()) return 0;
		AnfasserEin a; { std::lock_guard<std::mutex> g(gAnfSperre); a = gAnf; }
		POINT c{}; GetCursorPos(&c);
		const bool snap = !(GetKeyState(VK_SHIFT) & 0x8000) && !(GetKeyState(VK_CONTROL) & 0x8000);
		bool weg = false;
		const int p = anfasserPromille(a.bs, a.appsRechts != 0, c.x - gAnfZug.versatz, a.minP, a.maxP, a.wegP, snap, &weg);
		const int linie = weg ? anfasserLinie(a.bs, a.appsRechts != 0, 0) : anfasserLinie(a.bs, a.appsRechts != 0, p);
		gAnfPromille = p; gAnfLinie = linie;
		const RECT r = anfasserRect(a, linie, int(GetDpiForWindow(h)));
		SetWindowPos(h, nullptr, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		return 0;
	}
	case WM_LBUTTONUP: {
		if (!gAnfZieht.load()) return 0;
		AnfasserEin a; { std::lock_guard<std::mutex> g(gAnfSperre); a = gAnf; }
		const int p = gAnfPromille.load();
		const bool weg = p == 0 && a.wegP > 0;
		{ std::lock_guard<std::mutex> g(gAnfSperre); if (!weg) gAnf.linie = gAnfLinie.load(); }   // der Knopf bleibt dort stehen, bis das Add-on die neue Linie meldet
		gAnfZieht = 0;                         // VOR ReleaseCapture: WM_CAPTURECHANGED ist dann kein Abbruch
		ReleaseCapture();
		if (weg) { gAnfEreignis = 2; gAnfZaehler++; }
		else if (p != gAnfZug.startPromille) { gAnfEreignis = 1; gAnfZaehler++; }
		InvalidateRect(h, nullptr, FALSE);
		return 0;
	}
	case WM_CAPTURECHANGED:
		if (gAnfZieht.load()) { // Abbruch ohne losgelassene Taste: Knopf zurück an die alte Linie, kein Ereignis
			gAnfZieht = 0;
			AnfasserEin a; { std::lock_guard<std::mutex> g(gAnfSperre); a = gAnf; }
			gAnfPromille = gAnfZug.startPromille; gAnfLinie = a.linie;
			const RECT r = anfasserRect(a, a.linie, int(GetDpiForWindow(h)));
			SetWindowPos(h, nullptr, r.left, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
			InvalidateRect(h, nullptr, FALSE);
		}
		return 0;
	}
	return DefWindowProcW(h, m, w, l);
}

LRESULT CALLBACK griffProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
	if (gAnfModus.load()) return anfasserProzedur(h, m, w, l);   // Apps-Seite: dasselbe Fenster ist der Anfasser
	switch (m) {
	case WM_NCHITTEST: return HTCLIENT;
	case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
	case WM_ERASEBKGND: return 1;
	case WM_PAINT: griffMalen(h); return 0;
	case WM_SETCURSOR:
		SetCursor(LoadCursorW(nullptr, gGriffLage.art <= 2 ? MAKEINTRESOURCEW(32644) /* IDC_SIZEWE */ : MAKEINTRESOURCEW(32645) /* IDC_SIZENS */));
		return TRUE;
	case WM_LBUTTONDOWN: {
		if (!artAngedockt(gGriffLage.art) || gAnsichtArt.load() != gGriffLage.art) return 0;
		POINT c{}; GetCursorPos(&c);
		const RECT& st = gGriffLage.st;
		switch (gGriffLage.art) {
		case 1: gGriffLage.versatz = c.x - st.right; break;
		case 2: gGriffLage.versatz = c.x - st.left; break;
		case 3: gGriffLage.versatz = c.y - st.bottom; break;
		default: gGriffLage.versatz = c.y - st.top; break;
		}
		gGriffLage.startPromille = gGriffLage.gegeben = promilleVonAnteil(gAnsichtAnteil.load());
		gGriffLage.ausstehend = -1; gGriffLage.letzteMs = 0;
		gGriffZieht = 1;
		SetCapture(h);
		return 0;
	}
	case WM_MOUSEMOVE: {
		if (!gGriffZieht.load()) return 0;
		const int p = griffPromilleAusMaus();
		if (p == gGriffLage.gegeben) { gGriffLage.ausstehend = -1; return 0; }
		if (GetTickCount64() - gGriffLage.letzteMs >= GRIFF_TAKT_MS) griffAnteilGeben(p);
		else { gGriffLage.ausstehend = p; SetTimer(h, GRIFF_TIMER, UINT(GRIFF_TAKT_MS), nullptr); }
		return 0;
	}
	case WM_TIMER:
		if (w == GRIFF_TIMER) {
			KillTimer(h, GRIFF_TIMER);
			if (gGriffZieht.load() && gGriffLage.ausstehend >= 0 && gGriffLage.ausstehend != gGriffLage.gegeben) griffAnteilGeben(gGriffLage.ausstehend);
			return 0;
		}
		break;
	case WM_LBUTTONUP: {
		if (!gGriffZieht.load()) return 0;
		KillTimer(h, GRIFF_TIMER);
		const int p = griffPromilleAusMaus();
		if (p != gGriffLage.gegeben) griffAnteilGeben(p);
		const bool geaendert = gGriffLage.gegeben != gGriffLage.startPromille;
		gGriffZieht = 0;                       // VOR ReleaseCapture: WM_CAPTURECHANGED ist dann kein Abbruch
		ReleaseCapture();
		if (geaendert) gGriffGezogen++;
		return 0;
	}
	case WM_CAPTURECHANGED:
		if (gGriffZieht.load()) { // Capture ging verloren, ohne dass die Taste losgelassen wurde: Abbruch, zurück auf den alten Anteil
			KillTimer(h, GRIFF_TIMER);
			gGriffZieht = 0;
			griffAnteilGeben(gGriffLage.startPromille);
		}
		return 0;
	}
	return DefWindowProcW(h, m, w, l);
}

// ---------- Kanten-Muster und Kennzahlen (Selbsttest; gleiche Geometrie und Rechnung wie werkzeug\kanten-analyse.py) ----------
// Das Muster liegt in einem Feld um die Mitte (cx, cy): Balken 100x6 bei (10,-60), senkrechte Kante 6x30 bei (10,-45),
// Linien 10/30/60 Grad ab (-115, 10 + w/10*4) Länge 70, Kreis, Schachbrett, Schrift.
struct KantenMass { double kanteAusPx = NAN, kanteQuellPx = NAN, zwischen = NAN, treppe = NAN, dicke = NAN, welle = NAN, flecken = NAN, eckeFehlt = NAN; };

inline double helligkeitBgra(uint32_t p) { return 0.299 * ((p >> 16) & 0xFF) + 0.587 * ((p >> 8) & 0xFF) + 0.114 * (p & 0xFF); }

KantenMass kantenMasse(const std::vector<uint32_t>& b, int W, int H, double z, double cx, double cy, double ox, double oy) {
	KantenMass m;
	auto hell = [&](int x, int y) { return (x >= 0 && y >= 0 && x < W && y < H) ? helligkeitBgra(b[size_t(y) * W + x]) : 255.0; };
	auto bx = [&](double rx) { return (cx + rx - ox) * z; };   // Muster-Koordinate (relativ zur Mitte) -> Bild
	auto by = [&](double ry) { return (cy + ry - oy) * z; };
	// Kante: 10-90-Breite an der rechten Kante des senkrechten Balkens (schwarz -> weiß), Median über 9 Zeilen
	{
		std::vector<double> breiten;
		for (int i = 0; i < 9; i++) {
			const double ry = -45 + 6 + (30 - 12) * i / 8.0;
			const int y = int(std::lround(by(ry)));
			const int xa = int(bx(10 + 6 - 4)), xe = int(bx(10 + 6 + 4));
			if (y < 0 || y >= H || xa < 0 || xe >= W) continue;
			double lo = 1e9, hi = -1e9;
			for (int x = xa; x <= xe; x++) { lo = std::min(lo, hell(x, y)); hi = std::max(hi, hell(x, y)); }
			if (hi - lo < 100) continue;
			int i10 = -1, i90 = -1;
			for (int x = xa; x <= xe; x++) {
				const double n = (hell(x, y) - lo) / (hi - lo);
				if (i10 < 0 && n >= 0.1) i10 = x - xa;
				if (i90 < 0 && n >= 0.9) i90 = x - xa;
			}
			breiten.push_back(std::max(0, std::max(i90, 0) - std::max(i10, 0)));
		}
		if (!breiten.empty()) {
			std::sort(breiten.begin(), breiten.end());
			const double med = breiten.size() % 2 ? breiten[breiten.size() / 2] : 0.5 * (breiten[breiten.size() / 2 - 1] + breiten[breiten.size() / 2]);
			m.kanteAusPx = med; m.kanteQuellPx = med / z;
		}
	}
	// Zwischentöne im Linienfeld (-117, 8, 120 x 60)
	{
		const int x0 = int(bx(-117)), y0 = int(by(8)), x1 = int(bx(3)), y1 = int(by(68));
		size_t dunkel = 0, mittel = 0;
		for (int y = std::max(y0, 0); y < std::min(y1, H); y++) for (int x = std::max(x0, 0); x < std::min(x1, W); x++) {
			const double h = hell(x, y); dunkel += h < 235; mittel += h > 25 && h < 230;
		}
		if (dunkel) m.zwischen = double(mittel) / double(dunkel);
	}
	// Treppenmaß: Schwerpunkt der Dunkelheit je Bildspalte entlang der 30-Grad-Linie, Abweichung von der Ausgleichsgeraden (Quellpixel)
	{
		const double x0 = -115, y0 = 22, t = std::tan(30.0 * 3.14159265358979 / 180.0);
		const int fenster = int(4 * z);
		std::vector<double> xs, ys, dicken;
		for (double rx = x0 + 10; rx < x0 + 50; rx += 1.0 / z) {
			const double ry = y0 + (rx - x0) * t;
			const int ix = int(bx(rx)), iy = int(by(ry));
			double summe = 0, schwer = 0;
			for (int k = 0; k <= 2 * fenster; k++) { const double d = 255.0 - hell(ix, iy - fenster + k); summe += d; schwer += d * k; }
			if (summe < 50) continue;
			xs.push_back(ix); ys.push_back(iy - fenster + schwer / summe); dicken.push_back(summe / 255.0);
		}
		if (xs.size() >= 10) {
			const double n = double(xs.size());
			double sx = 0, sy = 0, sxx = 0, sxy = 0;
			for (size_t i = 0; i < xs.size(); i++) { sx += xs[i]; sy += ys[i]; sxx += xs[i] * xs[i]; sxy += xs[i] * ys[i]; }
			const double steig = (n * sxy - sx * sy) / (n * sxx - sx * sx), ab = (sy - steig * sx) / n;
			double abw = 0; for (size_t i = 0; i < xs.size(); i++) abw += std::fabs(ys[i] - (steig * xs[i] + ab));
			m.treppe = abw / n / z;
			std::sort(dicken.begin(), dicken.end());
			const double med = dicken.size() % 2 ? dicken[dicken.size() / 2] : 0.5 * (dicken[dicken.size() / 2 - 1] + dicken[dicken.size() / 2]);
			m.dicke = med * std::cos(30.0 * 3.14159265358979 / 180.0) / z;
		}
	}
	// Welligkeit: mittlerer Betrag der 2. Differenz des Linien-Schwerpunkts je Ausgabe-Spalte (30-Grad-Linie), in Ausgabe-Pixeln (wie kanten-analyse.py)
	{
		const double x0 = -115, y0 = 22, t = std::tan(30.0 * 3.14159265358979 / 180.0);
		std::vector<double> ys;
		const int ax = int(bx(x0 + 10)), ex = int(bx(x0 + 50)), f = int(4 * z);
		for (int ix = ax; ix < ex; ix++) {
			const double rx = double(ix) / z + ox - cx, ry = y0 + (rx - x0) * t;
			const int iy = int(by(ry));
			if (iy - f < 0 || iy + f + 1 > H || ix < 0 || ix >= W) continue;
			double summe = 0, schwer = 0;
			for (int k = 0; k <= 2 * f; k++) { const double d = 255.0 - hell(ix, iy - f + k); summe += d; schwer += d * k; }
			ys.push_back(summe < 50 ? NAN : iy - f + schwer / summe);
		}
		double s2 = 0; size_t n2 = 0;
		for (size_t i = 2; i < ys.size(); i++) { const double d2 = std::fabs(ys[i] - 2 * ys[i - 1] + ys[i - 2]); if (!std::isnan(d2)) { s2 += d2; n2++; } }
		if (n2) m.welle = s2 / double(n2);
	}
	// Flecken: graue Pixel (60..195), die NICHT nah an einer Kante liegen (kein Schwarz UND kein Weiß im Umkreis von 2), in Promille der dunklen Pixel
	{
		const int xa = std::max(0, int(bx(-118))), ya = std::max(0, int(by(-66))), xe = std::min(W, int(bx(118))), ye = std::min(H, int(by(66)));
		const int bw = xe - xa, bh = ye - ya;
		if (bw > 8 && bh > 8) {
			std::vector<uint8_t> sw(size_t(bw) * bh), ws(size_t(bw) * bh), tmp(size_t(bw) * bh);
			size_t dunkel = 0;
			for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { const double h = hell(xa + x, ya + y); sw[size_t(y) * bw + x] = h < 60; ws[size_t(y) * bw + x] = h > 195; dunkel += h < 128; }
			auto dehne = [&](std::vector<uint8_t>& a) { // Dilatation 5x5, getrennt
				for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { uint8_t v = 0; for (int k = -2; k <= 2 && !v; k++) { const int xx = x + k; if (xx >= 0 && xx < bw) v = a[size_t(y) * bw + xx]; } tmp[size_t(y) * bw + x] = v; }
				for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { uint8_t v = 0; for (int k = -2; k <= 2 && !v; k++) { const int yy = y + k; if (yy >= 0 && yy < bh) v = tmp[size_t(yy) * bw + x]; } a[size_t(y) * bw + x] = v; }
			};
			dehne(sw); dehne(ws);
			size_t los = 0;
			for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { const double h = hell(xa + x, ya + y); if (h >= 60 && h <= 195 && !(sw[size_t(y) * bw + x] && ws[size_t(y) * bw + x])) los++; }
			m.flecken = double(los) / double(std::max<size_t>(1, dunkel)) * 1000.0;
		}
	}
	// Ecken: Anteil der Fläche eines Quellpixel-Quadrats an einer Balkenecke (innen), die hell statt dunkel ist (0 = genau eckig; Rundung r: etwa 0,21 r^2)
	{
		const double ecken[3][2] = { { 10, -60 }, { 10, -45 }, { 15, -45 } };
		double groesste = 0;
		for (auto& e : ecken) {
			const int xa = int(bx(e[0])), ya = int(by(e[1])), xe = int(bx(e[0] + 1)), ye = int(by(e[1] + 1));
			size_t hellN = 0, alle = 0;
			for (int y = ya; y < ye; y++) for (int x = xa; x < xe; x++) { alle++; hellN += hell(x, y) > 128; }
			if (alle) groesste = std::max(groesste, double(hellN) / double(alle));
		}
		m.eckeFehlt = groesste;
	}
	return m;
}

// Zeichnet das Kanten-Muster (wie probe\windows\kanten-muster.ps1) mit GDI in ein BGRA-Feld B x H, Mitte (B/2, H/2), Hintergrund weiß.
void kantenMusterZeichnen(std::vector<uint32_t>& quelle, int B, int H) {
	BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
	bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
	void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr);
	HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	HGDIOBJ alt = SelectObject(dc, bmp);
	RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
	const int cx = B / 2, cy = H / 2;
	SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0));
	auto text = [&](int px, const wchar_t* art, DWORD qualitaet, int x, int y, const wchar_t* t) {
		HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, qualitaet, 0, art);
		HGDIOBJ af = SelectObject(dc, f); TextOutW(dc, x, y, t, int(wcslen(t))); SelectObject(dc, af); DeleteObject(f);
	};
	text(16, L"Segoe UI", CLEARTYPE_QUALITY, cx - 115, cy - 62, L"Rg Äö 8");
	text(11, L"Segoe UI", CLEARTYPE_QUALITY, cx - 115, cy - 38, L"Lupe xa");
	text(16, L"Times New Roman", NONANTIALIASED_QUALITY, cx - 50, cy - 62, L"Rg 8");
	HBRUSH schwarz = CreateSolidBrush(RGB(0, 0, 0));
	RECT balken{ cx + 10, cy - 60, cx + 110, cy - 54 }; FillRect(dc, &balken, schwarz);
	RECT senkrecht{ cx + 10, cy - 45, cx + 16, cy - 15 }; FillRect(dc, &senkrecht, schwarz);
	HPEN stift = CreatePen(PS_SOLID, 1, RGB(0, 0, 0)); HGDIOBJ altStift = SelectObject(dc, stift);
	for (int w : { 10, 30, 60 }) {
		const double rad = w * 3.14159265358979 / 180.0;
		const int x0 = cx - 115, y0 = cy + 10 + (w / 10) * 4;
		MoveToEx(dc, x0, y0, nullptr); LineTo(dc, x0 + int(std::lround(70 * std::cos(rad))), y0 + int(std::lround(70 * std::sin(rad))));
	}
	HGDIOBJ altPinsel = SelectObject(dc, GetStockObject(NULL_BRUSH));
	Ellipse(dc, cx - 40, cy + 15, cx, cy + 55);
	SelectObject(dc, altPinsel); SelectObject(dc, altStift); DeleteObject(stift);
	for (int x = 0; x < 8; x++) for (int y = 0; y < 8; y++) if ((x + y) % 2) { RECT p{ cx + 90 + x, cy + 45 + y, cx + 91 + x, cy + 46 + y }; FillRect(dc, &p, schwarz); }
	DeleteObject(schwarz);
	GdiFlush();
	quelle.assign(size_t(B) * H, 0);
	memcpy(quelle.data(), bits, quelle.size() * 4);
	for (auto& p : quelle) p |= 0xFF000000;
	{ // Fehlersuche: FREIELUPE_MUSTER_QUELLE=<Pfad zu einer 32-Bit-BMP> ersetzt die Mitte des Musters durch ein echtes Bildschirm-Stück
		wchar_t pf[600]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_MUSTER_QUELLE", pf, 600);
		if (n > 0 && n < 600) {
			HANDLE d = CreateFileW(pf, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (d != INVALID_HANDLE_VALUE) {
				uint8_t kopf[54]; DWORD gelesen = 0;
				if (ReadFile(d, kopf, 54, &gelesen, nullptr) && gelesen == 54) {
					int bb = *(int*)(kopf + 18), hh = *(int*)(kopf + 22); const bool oben = hh < 0; hh = std::abs(hh);
					if (bb > 0 && bb <= B && hh > 0 && hh <= H && kopf[28] == 32) {
						std::vector<uint8_t> roh(size_t(bb) * hh * 4);
						if (ReadFile(d, roh.data(), DWORD(roh.size()), &gelesen, nullptr) && gelesen == roh.size())
							for (int yy = 0; yy < hh; yy++) memcpy(&quelle[size_t(H / 2 - hh / 2 + yy) * B + (B / 2 - bb / 2)], &roh[size_t(oben ? yy : hh - 1 - yy) * bb * 4], size_t(bb) * 4);
					}
				}
				CloseHandle(d);
				for (auto& p : quelle) p |= 0xFF000000;
			}
		}
	}
	SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
}

// ---------- Schrift-Kennzahlen (Selbsttest): vergrößerte Kleinschrift gegen DIESELBE Schrift direkt in Zielgröße gezeichnet ----------
// Referenz = Schrift in Größe x Zoom (GDI, Graustufen-Glättung), jedes Zeichen an der mit dem Zoom skalierten Stelle der Kleinschrift
// (so zählt nur die Form, nicht die Zeichenabstände), Grundlinie ausgerichtet. Ausgabe und Referenz werden bei 50 % Helligkeit
// zu Tinte/Papier gemacht. Alle Abstände in Ausgabe-Pixeln.
struct SchriftMass {
	double iou = NAN;          // Formtreue: Schnittmenge / Vereinigung der Tintenflächen (1 = deckungsgleich)
	double kontur = NAN;       // mittlerer Abstand der Konturen (Ausgabe-Pixel, in beide Richtungen)
	double flecken = NAN;      // graue Pixel (48..208) weiter als 2 Pixel von der eigenen Kontur, in Promille der Referenz-Tinte
	double gegenFlaeche = NAN; // Fläche der weißen Innenräume im Verhältnis zur Referenz (1 = gleich)
	int gegenAnzahl = 0, gegenRef = 0;   // Anzahl der Innenräume (a, e, o, p, g, 8 ...) gegen Referenz
	double farbsaum = NAN;     // Anteil der Nicht-Weiß-Pixel mit Farbigkeit über 48 (Prozent)
	double tinte = NAN;        // Tintenfläche im Verhältnis zur Referenz (1 = gleich; > 1 = zu fett)
	double masseFehler = NAN;  // Masse je Quellpixel: mittlere Abweichung (Ausgabe über die Fläche des Quellpixels gemittelt gegen Quelle, jeweils als Tintenanteil) in Prozent der Quelltinte
	double zittern = NAN;      // Zittern der Konturen in Quellpixeln (siehe konturZittern)
	double zitternRef = NAN;   // dasselbe für die Referenz
	double rauheit = NAN;      // Länge der 50-%-Linie (Marching Squares) im Verhältnis zur Referenz (1 = so glatt wie die Referenz; zittrige Konturen sind länger)
};

// Länge der Linie "Helligkeit = 128" im Ausschnitt (Marching Squares, lineare Zwischenwerte), in Ausgabe-Pixeln
double isoLaenge(const std::vector<uint32_t>& b, int Bst, int x0, int y0, int x1, int y1) {
	auto v = [&](int x, int y) { return helligkeitBgra(b[size_t(y) * Bst + x]) - 128.0; };
	double gesamt = 0;
	for (int y = y0; y + 1 < y1; y++) for (int x = x0; x + 1 < x1; x++) {
		const double c[4] = { v(x, y), v(x + 1, y), v(x + 1, y + 1), v(x, y + 1) };   // oben links, oben rechts, unten rechts, unten links
		const double px[4] = { 0, 1, 1, 0 }, py[4] = { 0, 0, 1, 1 };
		double ex[4], ey[4]; int n = 0;
		for (int k = 0; k < 4; k++) {
			const int k2 = (k + 1) & 3;
			if ((c[k] >= 0) != (c[k2] >= 0)) { const double t = c[k] / (c[k] - c[k2]); ex[n] = px[k] + t * (px[k2] - px[k]); ey[n] = py[k] + t * (py[k2] - py[k]); n++; }
		}
		if (n == 2) gesamt += std::hypot(ex[0] - ex[1], ey[0] - ey[1]);
		else if (n == 4) gesamt += std::hypot(ex[0] - ex[1], ey[0] - ey[1]) + std::hypot(ex[2] - ex[3], ey[2] - ey[3]);
	}
	return gesamt;
}


// Zittern der Konturen: die 50-%-Linie (Marching Squares) wird als geschlossene Linienzüge verfolgt, mit einem gleitenden Mittel über
// 1,6 Quellpixel Länge geglättet; Maß = mittlerer Abstand der Linie zur geglätteten Linie in Quellpixeln (glatt: klein; zittrig/zackig: groß).
double konturZittern(const std::vector<uint32_t>& b, int Bst, int x0, int y0, int x1, int y1, double z) {
	const int w = x1 - x0, h = y1 - y0;
	auto v = [&](int x, int y) { return helligkeitBgra(b[size_t(y0 + y) * Bst + x0 + x]) - 128.0; };
	// Kantenpunkte: waagrechte Kante (x,y)-(x+1,y) hat Id 2*(y*w+x), senkrechte (x,y)-(x,y+1) Id 2*(y*w+x)+1
	std::vector<float> px(size_t(w) * h * 2, NAN), py(size_t(w) * h * 2, NAN);
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		if (x + 1 < w) { const double a = v(x, y), c = v(x + 1, y); if ((a >= 0) != (c >= 0)) { const double t = a / (a - c); px[2 * (size_t(y) * w + x)] = float(x + t); py[2 * (size_t(y) * w + x)] = float(y); } }
		if (y + 1 < h) { const double a = v(x, y), c = v(x, y + 1); if ((a >= 0) != (c >= 0)) { const double t = a / (a - c); px[2 * (size_t(y) * w + x) + 1] = float(x); py[2 * (size_t(y) * w + x) + 1] = float(y + t); } }
	}
	std::vector<int> nb(size_t(w) * h * 4, -1);   // je Kantenpunkt zwei Nachbarn
	auto verbinde = [&](int a, int c) { for (int k = 0; k < 2; k++) if (nb[size_t(a) * 2 + k] < 0) { nb[size_t(a) * 2 + k] = c; break; } for (int k = 0; k < 2; k++) if (nb[size_t(c) * 2 + k] < 0) { nb[size_t(c) * 2 + k] = a; break; } };
	for (int y = 0; y + 1 < h; y++) for (int x = 0; x + 1 < w; x++) {
		const int oben = 2 * (y * w + x), unten = 2 * ((y + 1) * w + x), links = 2 * (y * w + x) + 1, rechts = 2 * (y * w + x + 1) + 1;
		int e[4], n = 0;
		if (!std::isnan(px[oben])) e[n++] = oben;
		if (!std::isnan(px[rechts])) e[n++] = rechts;
		if (!std::isnan(px[unten])) e[n++] = unten;
		if (!std::isnan(px[links])) e[n++] = links;
		if (n == 2) verbinde(e[0], e[1]);
		else if (n == 4) { verbinde(e[0], e[1]); verbinde(e[2], e[3]); }
	}
	std::vector<uint8_t> besucht(size_t(w) * h * 2, 0);
	double summe = 0; size_t anzahl = 0;
	const double fenster = 1.6 * z;   // Länge des Mittelungsfensters in Ausgabe-Pixeln
	for (int s0 = 0; s0 < w * h * 2; s0++) {
		if (besucht[s0] || std::isnan(px[s0]) || nb[size_t(s0) * 2] < 0 || nb[size_t(s0) * 2 + 1] < 0) continue;
		std::vector<int> schleife; int vor = -1, ist = s0; bool zu = false;
		for (;;) {
			besucht[ist] = 1; schleife.push_back(ist);
			int next = nb[size_t(ist) * 2]; if (next == vor || next < 0) next = nb[size_t(ist) * 2 + 1];
			if (next < 0) break;
			if (next == s0) { zu = true; break; }
			if (besucht[next]) break;
			vor = ist; ist = next;
		}
		const int N = int(schleife.size());
		if (!zu || N < 8) continue;
		std::vector<double> X(N), Y(N), S(N + 1, 0.0);
		for (int i = 0; i < N; i++) { X[i] = px[schleife[i]]; Y[i] = py[schleife[i]]; }
		for (int i = 0; i < N; i++) S[i + 1] = S[i] + std::hypot(X[(i + 1) % N] - X[i], Y[(i + 1) % N] - Y[i]);
		const double L = S[N]; if (L < fenster * 1.5) continue;
		for (int i = 0; i < N; i++) { // Mittel der Punkte, deren Bogenlänge höchstens fenster/2 entfernt ist
			double sx = 0, sy = 0; int cnt = 0;
			for (int dir = -1; dir <= 1; dir += 2) for (int j = (dir < 0 ? i : i + 1), k = 0; k < N; k++, j += dir) {
				const int jj = ((j % N) + N) % N; double d = std::fabs(S[i] - S[jj]); d = std::min(d, L - d);
				if (d > fenster * 0.5) break;
				sx += X[jj]; sy += Y[jj]; cnt++;
			}
			if (cnt) { summe += std::hypot(X[i] - sx / cnt, Y[i] - sy / cnt); anzahl++; }
		}
	}
	return anzahl ? summe / double(anzahl) / z : NAN;
}

// Quadrat-Abstand zur nächsten Markierung (exakt, Felzenszwalb/Huttenlocher), Eingabe: marke != 0
void abstandsfeld(const std::vector<uint8_t>& marke, int w, int h, std::vector<double>& d) {
	const double INF = 1e10;
	d.assign(size_t(w) * h, 0);
	for (size_t i = 0; i < d.size(); i++) d[i] = marke[i] ? 0.0 : INF;
	const int n = std::max(w, h);
	std::vector<double> f(n), dd(n), z(n + 1); std::vector<int> v(n);
	auto eins = [&](int len) {
		int k = 0; v[0] = 0; z[0] = -INF; z[1] = INF;
		for (int q = 1; q < len; q++) {
			double s;
			for (;;) { s = ((f[q] + double(q) * q) - (f[v[k]] + double(v[k]) * v[k])) / (2.0 * q - 2.0 * v[k]); if (s <= z[k]) k--; else break; }
			k++; v[k] = q; z[k] = s; z[k + 1] = INF;
		}
		k = 0;
		for (int q = 0; q < len; q++) { while (z[k + 1] < q) k++; dd[q] = double(q - v[k]) * (q - v[k]) + f[v[k]]; }
	};
	for (int x = 0; x < w; x++) { for (int y = 0; y < h; y++) f[y] = d[size_t(y) * w + x]; eins(h); for (int y = 0; y < h; y++) d[size_t(y) * w + x] = dd[y]; }
	for (int y = 0; y < h; y++) { for (int x = 0; x < w; x++) f[x] = d[size_t(y) * w + x]; eins(w); for (int x = 0; x < w; x++) d[size_t(y) * w + x] = dd[x]; }
}

// Innenräume: nicht-Tinte-Gebiete (4er-Nachbarschaft), die den Rand des Ausschnitts nicht berühren. Rückgabe: Anzahl und Gesamtfläche (Gebiete unter minFl zählen nicht).
void innenraeume(const std::vector<uint8_t>& tinte, int w, int h, double minFl, int& anzahl, double& flaeche, std::vector<uint8_t>* maske = nullptr) {
	std::vector<uint8_t> besucht(size_t(w) * h, 0); std::vector<int> stapel, gebiet;
	anzahl = 0; flaeche = 0;
	if (maske) maske->assign(size_t(w) * h, 0);
	for (int s = 0; s < w * h; s++) {
		if (tinte[s] || besucht[s]) continue;
		bool rand = false; gebiet.clear(); stapel.assign(1, s); besucht[s] = 1;
		while (!stapel.empty()) {
			const int k = stapel.back(); stapel.pop_back(); gebiet.push_back(k);
			const int kx = k % w, ky = k / w;
			if (kx == 0 || ky == 0 || kx == w - 1 || ky == h - 1) rand = true;
			const int nb[4][2] = { { kx - 1, ky }, { kx + 1, ky }, { kx, ky - 1 }, { kx, ky + 1 } };
			for (auto& p : nb) { if (p[0] < 0 || p[1] < 0 || p[0] >= w || p[1] >= h) continue; const int i = p[1] * w + p[0]; if (!tinte[i] && !besucht[i]) { besucht[i] = 1; stapel.push_back(i); } }
		}
		if (!rand && double(gebiet.size()) >= minFl) { anzahl++; flaeche += double(gebiet.size()); if (maske) for (int k : gebiet) (*maske)[k] = 1; }
	}
}

SchriftMass schriftBewerten(const std::vector<uint32_t>& aus, const std::vector<uint32_t>& ref, int Bst, int x0, int y0, int x1, int y1, double z) {
	SchriftMass m;
	const int w = x1 - x0, h = y1 - y0;
	std::vector<uint8_t> a(size_t(w) * h), b(size_t(w) * h), ra(size_t(w) * h), rb(size_t(w) * h), grau(size_t(w) * h);
	size_t schnitt = 0, vereinigung = 0, tintB = 0, nichtWeiss = 0, farbig = 0;
	for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
		const uint32_t pa = aus[size_t(y0 + y) * Bst + x0 + x], pb = ref[size_t(y0 + y) * Bst + x0 + x];
		const double la = helligkeitBgra(pa), lb = helligkeitBgra(pb);
		const size_t i = size_t(y) * w + x;
		a[i] = la < 128; b[i] = lb < 128; grau[i] = la >= 48 && la <= 208;
		schnitt += a[i] && b[i]; vereinigung += a[i] || b[i]; tintB += b[i];
		if (la < 215) { nichtWeiss++; const int r = (pa >> 16) & 255, g = (pa >> 8) & 255, bl = pa & 255; farbig += std::max({ r, g, bl }) - std::min({ r, g, bl }) > 48; }
	}
	auto kontur = [&](const std::vector<uint8_t>& t, std::vector<uint8_t>& rd) {
		for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
			const size_t i = size_t(y) * w + x; if (!t[i]) { rd[i] = 0; continue; }
			const bool aussen = x == 0 || y == 0 || x == w - 1 || y == h - 1 || !t[i - 1] || !t[i + 1] || !t[i - w] || !t[i + w];
			rd[i] = aussen;
		}
	};
	kontur(a, ra); kontur(b, rb);
	std::vector<double> da, db; abstandsfeld(ra, w, h, da); abstandsfeld(rb, w, h, db);
	double sA = 0, sB = 0; size_t nA = 0, nB = 0, flk = 0;
	for (size_t i = 0; i < a.size(); i++) {
		if (ra[i]) { sA += std::sqrt(db[i]); nA++; }
		if (rb[i]) { sB += std::sqrt(da[i]); nB++; }
		if (grau[i] && da[i] > 4.0) flk++;
	}
	m.iou = vereinigung ? double(schnitt) / double(vereinigung) : NAN;
	m.kontur = (nA && nB) ? 0.5 * (sA / double(nA) + sB / double(nB)) : NAN;
	m.flecken = double(flk) / double(std::max<size_t>(1, tintB)) * 1000.0;
	m.farbsaum = nichtWeiss ? 100.0 * double(farbig) / double(nichtWeiss) : 0.0;
	double fa, fb; const double minFl = 0.1 * z * z;
	innenraeume(a, w, h, minFl, m.gegenAnzahl, fa); innenraeume(b, w, h, minFl, m.gegenRef, fb);
	m.gegenFlaeche = fb > 0 ? fa / fb : NAN;
	size_t tintA = 0; for (size_t i = 0; i < a.size(); i++) tintA += a[i];
	m.tinte = tintB ? double(tintA) / double(tintB) : NAN;
	const double la = isoLaenge(aus, Bst, x0, y0, x1, y1), lr = isoLaenge(ref, Bst, x0, y0, x1, y1);
	m.rauheit = lr > 0 ? la / lr : NAN;
	m.zittern = konturZittern(aus, Bst, x0, y0, x1, y1, z); m.zitternRef = konturZittern(ref, Bst, x0, y0, x1, y1, z);
	return m;
}

// ---------- Shader übersetzen: Zwischenspeicher (Arbeitsspeicher + Festplatte) und Übersetzungsfäden ----------
// Das Übersetzen der großen HLSL-Quelle (D3DCompile) dauert auf einem 4K-PC Sekunden. Darum:
//  - jeder übersetzte Shader (Bytecode) wird im Arbeitsspeicher (gilt für alle Lupen-Starts im selben Prozess) und als <schlüssel>.cso in
//    %LOCALAPPDATA%\FreieLupe\shader abgelegt. Der Schlüssel ist ein Hash über Quelltext, Eintrittspunkt, Ziel, Flags, Makros, Fassung
//    (schlank/voll), die Version des Übersetzers (d3dcompiler_47.dll: Größe und Änderungszeit) und die Dateiformat-Nummer.
//    Die Datei trägt Kopf (Magie, Nummer, Schlüssel, Größe, Prüfsumme); beschädigte oder fremde Dateien werden ignoriert (neu übersetzt, ersetzt).
//  - die Aufträge laufen auf mehreren Fäden. Die schlanken Shader (Vergrößerung ohne kantenscharf, Zeiger, Rahmen, Überlagerungen) kommen zuerst
//    und werden abgewartet; die schweren (kantenscharf, Schrift-Raster, Foto-Vorstufe) übersetzen im Hintergrund weiter und werden vom Zeichenfaden
//    angelegt, sobald sie fertig sind. Bis dahin zeichnet die Lupe "kantenscharf" bikubisch.
constexpr uint32_t CSO_NUMMER = 1;
constexpr char CSO_MAGIE[4] = { 'F', 'L', 'C', 'S' };
#pragma pack(push, 1)
struct CsoKopf { char magie[4]; uint32_t nummer; uint64_t k1, k2; uint64_t groesse; uint64_t pruefsumme; };
#pragma pack(pop)

uint64_t fnv64(const void* d, size_t n, uint64_t h = 14695981039346656037ull) {
	const uint8_t* p = static_cast<const uint8_t*>(d);
	for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
	return h;
}

struct ShaderSchluessel { uint64_t k1 = 0, k2 = 0; std::string hex() const { char b[40]; snprintf(b, sizeof b, "%016llx%016llx", (unsigned long long)k1, (unsigned long long)k2); return b; } };

// Version des Übersetzers: Größe und Änderungszeit der geladenen d3dcompiler_47.dll (ein neuer Übersetzer = neue Schlüssel)
const std::string& uebersetzerKennung() {
	static const std::string kennung = [] {
		std::string r = "d3dcompiler";
		HMODULE m = GetModuleHandleW(L"d3dcompiler_47.dll");
		if (!m) m = GetModuleHandleW(L"d3dcompiler_46.dll");
		wchar_t pfad[MAX_PATH] = {};
		if (m && GetModuleFileNameW(m, pfad, MAX_PATH)) {
			WIN32_FILE_ATTRIBUTE_DATA a{};
			if (GetFileAttributesExW(pfad, GetFileExInfoStandard, &a)) {
				char b[96]; snprintf(b, sizeof b, ":%lu:%lu:%lu:%lu", a.nFileSizeHigh, a.nFileSizeLow, a.ftLastWriteTime.dwHighDateTime, a.ftLastWriteTime.dwLowDateTime);
				r += b;
			}
		}
		return r;
	}();
	return kennung;
}

// paket = true: Schlüssel ohne Kennung des Übersetzers (für mitgelieferte, vorübersetzte Shader; DXBC läuft auf jedem Rechner, der Shader-Modell 4/5 kann)
ShaderSchluessel shaderSchluessel(uint64_t quellHash1, uint64_t quellHash2, const std::string& eintritt, const std::string& ziel, uint32_t flags,
	const std::string& makroText, int variante, bool paket = false) {
	std::string t = "FLSHADER:" + std::to_string(CSO_NUMMER) + "|" + eintritt + "|" + ziel + "|" + std::to_string(flags) + "|" + makroText + "|" + (variante >= 16 ? "spez" + std::to_string(variante) : variante == 3 ? "einfach" : variante == 2 ? "mini" : variante == 1 ? "schlank" : "voll") + "|" + (paket ? std::string("paket") : uebersetzerKennung());
	ShaderSchluessel s;
	s.k1 = fnv64(t.data(), t.size(), quellHash1);
	s.k2 = fnv64(t.data(), t.size(), quellHash2 ^ 0x9E3779B97F4A7C15ull);
	return s;
}

// Liest eine .cso-Datei; false bei allem, was nicht stimmt (fehlt, zu kurz, falsche Magie/Nummer/Schlüssel/Größe/Prüfsumme, kein DXBC)
bool csoLesen(const std::wstring& pfad, const ShaderSchluessel& s, std::vector<uint8_t>& aus) {
	HANDLE d = CreateFileW(pfad.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (d == INVALID_HANDLE_VALUE) return false;
	LARGE_INTEGER gr{}; bool ok = GetFileSizeEx(d, &gr) && gr.QuadPart > (LONGLONG)sizeof(CsoKopf) && gr.QuadPart < (LONGLONG)(64 << 20);
	std::vector<uint8_t> roh;
	if (ok) { roh.resize(size_t(gr.QuadPart)); DWORD n = 0; ok = ReadFile(d, roh.data(), DWORD(roh.size()), &n, nullptr) && n == roh.size(); }
	CloseHandle(d);
	if (!ok) return false;
	CsoKopf k; memcpy(&k, roh.data(), sizeof k);
	if (memcmp(k.magie, CSO_MAGIE, 4) != 0 || k.nummer != CSO_NUMMER || k.k1 != s.k1 || k.k2 != s.k2) return false;
	if (k.groesse != roh.size() - sizeof(CsoKopf) || k.groesse < 32) return false;
	const uint8_t* nutz = roh.data() + sizeof(CsoKopf);
	if (fnv64(nutz, size_t(k.groesse)) != k.pruefsumme) return false;
	if (memcmp(nutz, "DXBC", 4) != 0) return false;
	aus.assign(nutz, nutz + size_t(k.groesse));
	return true;
}

void ordnerAnlegen(const std::wstring& pfad) {
	for (size_t i = 3; i < pfad.size(); i++) if (pfad[i] == L'\\') CreateDirectoryW(pfad.substr(0, i).c_str(), nullptr);
	CreateDirectoryW(pfad.c_str(), nullptr);
}

// Schreibt erst in eine eigene Hilfsdatei und benennt sie dann um (andere Prozesse sehen nie eine halbe Datei)
bool csoSchreiben(const std::wstring& pfad, const ShaderSchluessel& s, const std::vector<uint8_t>& code) {
	CsoKopf k{}; memcpy(k.magie, CSO_MAGIE, 4); k.nummer = CSO_NUMMER; k.k1 = s.k1; k.k2 = s.k2; k.groesse = code.size(); k.pruefsumme = fnv64(code.data(), code.size());
	const std::wstring tmp = pfad + L"." + std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(GetCurrentThreadId()) + L".tmp";
	HANDLE d = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (d == INVALID_HANDLE_VALUE) return false;
	DWORD n = 0; bool ok = WriteFile(d, &k, sizeof k, &n, nullptr) && n == sizeof k && WriteFile(d, code.data(), DWORD(code.size()), &n, nullptr) && n == code.size();
	CloseHandle(d);
	if (ok) ok = MoveFileExW(tmp.c_str(), pfad.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
	if (!ok) DeleteFileW(tmp.c_str());
	return ok;
}

std::mutex gShaderSperre;                                // schützt die drei folgenden Werte und gStartzeiten
std::wstring gShaderOrdner;                              // leer = %LOCALAPPDATA%\FreieLupe\shader
std::wstring gShaderPaketOrdner;                         // nur lesbarer Ordner mit mitgelieferten .cso (Add-on-Paket); leer = keiner
bool gShaderNurLesen = false;                            // true: nichts auf die Platte schreiben, auch nicht in %LOCALAPPDATA% (Secure Mode / Anmeldebildschirm)
std::map<std::string, std::vector<uint8_t>> gShaderSpeicher;   // Schlüssel (hex) -> Bytecode, für alle Starts im selben Prozess
struct ShaderLogZeile { std::string name; double ms; char quelle; double msObjekt = -1; };   // msObjekt: Zeit für CreatePixel/VertexShader (Treiber übersetzt DXBC -> Maschinencode), -1 = nicht angelegt   // quelle: 'u' übersetzt, 'p' von der Platte, 's' aus dem Speicher
std::vector<ShaderLogZeile> gShaderLog;

std::wstring shaderOrdner() {
	std::lock_guard<std::mutex> g(gShaderSperre);
	if (gShaderNurLesen) return L"";
	if (!gShaderOrdner.empty()) return gShaderOrdner;
	wchar_t b[MAX_PATH]; const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
	if (n == 0 || n >= MAX_PATH) return L"";
	return std::wstring(b) + L"\\FreieLupe\\shader";
}

// Eingaben, die für alle Aufträge eines Aufbaus gleich sind
struct UebersetzEingabe {
	std::string quelltext;                       // "#define KS_S ..." + SHADER
	std::vector<std::pair<std::string, std::string>> makros;   // aus FREIELUPE_KS
	std::string makroText;                       // dieselben als Text (für den Schlüssel)
	uint32_t flags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
	bool zwischenspeicher = true;                // Speicher + Platte benutzen
	uint64_t quellHash1 = 0, quellHash2 = 0;
};
struct UebersetzAuftrag { int id; std::string name, eintritt, ziel; int variante; };   // variante: 0 voll, 1 schlank (ohne kantenscharf), 2 mini (zusätzlich ohne Säume-entfernen), 3 einfach (wie mini, für Feature-Level unter 11_0)
struct UebersetzErgebnis { HRESULT hr = E_FAIL; std::vector<uint8_t> code; std::string fehler; double ms = 0; char quelle = 'u'; ID3D11DeviceChild* objekt = nullptr; size_t logIndex = size_t(-1); };

// Eine Übersetzung (threadsicher): Speicher, dann Platte, dann D3DCompile (und ablegen).
UebersetzErgebnis shaderUebersetzen(const UebersetzEingabe& ein, const UebersetzAuftrag& a, bool ohneLesen = false) {
	LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
	UebersetzErgebnis r;
	const ShaderSchluessel sk = shaderSchluessel(ein.quellHash1, ein.quellHash2, a.eintritt, a.ziel, ein.flags, ein.makroText, a.variante);
	const std::string hex = sk.hex();
	std::wstring pfad;
	if (ein.zwischenspeicher && !ohneLesen) {
		{
			std::lock_guard<std::mutex> g(gShaderSperre);
			auto it = gShaderSpeicher.find(hex);
			if (it != gShaderSpeicher.end()) { r.code = it->second; r.hr = S_OK; r.quelle = 's'; }
		}
		if (r.hr != S_OK) {
			const std::wstring ordner = shaderOrdner();
			if (!ordner.empty()) {
				pfad = ordner + L"\\" + std::wstring(hex.begin(), hex.end()) + L".cso";
				if (csoLesen(pfad, sk, r.code)) {
					r.hr = S_OK; r.quelle = 'p';
					std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher[hex] = r.code;
				}
			}
		}
		if (r.hr != S_OK) { // mitgelieferte Shader im Paket (nur lesen)
			std::wstring pak; { std::lock_guard<std::mutex> g(gShaderSperre); pak = gShaderPaketOrdner; }
			if (!pak.empty()) {
				const ShaderSchluessel sp = shaderSchluessel(ein.quellHash1, ein.quellHash2, a.eintritt, a.ziel, ein.flags, ein.makroText, a.variante, true);
				const std::string hp = sp.hex();
				if (csoLesen(pak + L"\\" + std::wstring(hp.begin(), hp.end()) + L".cso", sp, r.code)) {
					r.hr = S_OK; r.quelle = 'p';
					std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher[hex] = r.code;
				}
			}
		}
	}
	if (r.hr != S_OK) {
		std::vector<D3D_SHADER_MACRO> makros;
		for (const auto& m : ein.makros) makros.push_back({ m.first.c_str(), m.second.c_str() });
		// Neubau Kern: variante >= 16 = feste Fassung von psLupe (spezCode: Glättung + 4 * Filtergruppe + 16 * Säume entfernen), siehe LM_SPEZ im Shader
		static const char* ziffer[4] = { "0", "1", "2", "3" };
		if (a.variante >= 16) { const int c = a.variante - 16; makros.push_back({ "LM_SPEZ", "1" }); makros.push_back({ "LM_G", ziffer[c & 3] }); makros.push_back({ "LM_FG", ziffer[(c >> 2) & 3] }); makros.push_back({ "LM_E", ziffer[(c >> 4) & 1] }); }
		else {
			if (a.variante >= 1) makros.push_back({ "LM_SCHLANK", "1" });
			if (a.variante >= 2) makros.push_back({ "LM_MINI", "1" });
		}   // 3 = einfach (Feature-Level unter 11_0, ps_4_0): wie mini
		makros.push_back({ nullptr, nullptr });
		ID3DBlob* blob = nullptr; ID3DBlob* fehler = nullptr;
		r.hr = D3DCompile(ein.quelltext.c_str(), ein.quelltext.size(), "lupe.hlsl", makros.data(), nullptr, a.eintritt.c_str(), a.ziel.c_str(), ein.flags, 0, &blob, &fehler);
		if (fehler) { r.fehler = (const char*)fehler->GetBufferPointer(); fehler->Release(); }
		if (SUCCEEDED(r.hr) && blob) {
			r.code.assign((const uint8_t*)blob->GetBufferPointer(), (const uint8_t*)blob->GetBufferPointer() + blob->GetBufferSize());
			r.quelle = 'u';
			if (ein.zwischenspeicher) {
				{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher[hex] = r.code; }
				const std::wstring ordner = shaderOrdner();
				if (!ordner.empty()) {
					if (pfad.empty()) pfad = ordner + L"\\" + std::wstring(hex.begin(), hex.end()) + L".cso";
					ordnerAnlegen(ordner);
					csoSchreiben(pfad, sk, r.code);
				}
			}
		}
		if (blob) blob->Release();
	}
	QueryPerformanceCounter(&t1);
	r.ms = 1000.0 * double(t1.QuadPart - t0.QuadPart) / double(f.QuadPart);
	{ std::lock_guard<std::mutex> g(gShaderSperre); r.logIndex = gShaderLog.size(); gShaderLog.push_back({ a.name + (a.variante >= 16 ? " (spez " + std::to_string(a.variante - 16) + ")" : a.variante == 3 ? " (einfach)" : a.variante == 2 ? " (mini)" : a.variante == 1 ? " (schlank)" : ""), r.ms, r.quelle }); }
	return r;
}

// Gemeinsamer Zustand einer Reihe von Übersetzungen; lebt weiter, solange noch ein Faden daran arbeitet (auch wenn die Maschine längst abgebaut ist).
struct ShaderLauf {
	UebersetzEingabe ein;
	std::vector<UebersetzAuftrag> auftraege;
	int ersteAnzahl = 0;                         // die ersten so vielen Aufträge werden abgewartet, der Rest läuft im Hintergrund
	std::mutex sperre; std::condition_variable cv;
	std::vector<UebersetzErgebnis> ergebnisse; std::vector<char> fertig;
	std::atomic<int> naechster{0};
	std::atomic<int> fertigZaehler{0};
	ID3D11Device* geraet = nullptr;              // (mit eigenem Verweis) legt die Shader-Objekte schon im Faden an; Direct3D 11 erlaubt das
	~ShaderLauf() { for (auto& e : ergebnisse) if (e.objekt) e.objekt->Release(); if (geraet) geraet->Release(); }
};

// Legt aus dem Bytecode das Shader-Objekt an (Vertex- oder Pixel-Shader nach dem Ziel)
HRESULT shaderObjektAnlegen(ID3D11Device* geraet, const UebersetzAuftrag& a, const std::vector<uint8_t>& code, ID3D11DeviceChild*& objekt) {
	objekt = nullptr;
	if (a.ziel.compare(0, 2, "vs") == 0) { ID3D11VertexShader* v = nullptr; const HRESULT hr = geraet->CreateVertexShader(code.data(), code.size(), nullptr, &v); objekt = v; return hr; }
	ID3D11PixelShader* p = nullptr; const HRESULT hr = geraet->CreatePixelShader(code.data(), code.size(), nullptr, &p); objekt = p; return hr;
}

void shaderArbeiter(std::shared_ptr<ShaderLauf> l) {
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	for (;;) {
		const int i = l->naechster.fetch_add(1);
		if (i >= int(l->auftraege.size())) break;
		const UebersetzAuftrag& a = l->auftraege[size_t(i)];
		UebersetzErgebnis e = shaderUebersetzen(l->ein, a);
		if (SUCCEEDED(e.hr) && l->geraet) {
			LARGE_INTEGER of, o0, o1; QueryPerformanceFrequency(&of); QueryPerformanceCounter(&o0);
			HRESULT h = shaderObjektAnlegen(l->geraet, a, e.code, e.objekt);
			QueryPerformanceCounter(&o1);
			{ std::lock_guard<std::mutex> g(gShaderSperre); if (e.logIndex < gShaderLog.size()) gShaderLog[e.logIndex].msObjekt = 1000.0 * double(o1.QuadPart - o0.QuadPart) / double(of.QuadPart); }
			if (FAILED(h) && e.quelle != 'u') { // Datei war in Ordnung (Prüfsumme), aber der Treiber nimmt sie nicht: neu übersetzen, Datei ersetzen
				e = shaderUebersetzen(l->ein, a, true);
				h = SUCCEEDED(e.hr) ? shaderObjektAnlegen(l->geraet, a, e.code, e.objekt) : e.hr;
			}
			if (FAILED(h)) { e.hr = h; e.fehler += "Shader-Objekt " + a.name + " konnte nicht angelegt werden.\n"; }
		}
		{ std::lock_guard<std::mutex> g(l->sperre); l->ergebnisse[size_t(i)] = std::move(e); l->fertig[size_t(i)] = 1; }
		l->fertigZaehler++;
		l->cv.notify_all();
	}
}

// Startet die Fäden (losgelöst: sie halten den Zustand selbst am Leben). faeden <= 0: alles hier im Aufrufer nacheinander (alter Ablauf).
void shaderLaufStarten(const std::shared_ptr<ShaderLauf>& l, int faeden) {
	l->ergebnisse.assign(l->auftraege.size(), UebersetzErgebnis{}); l->fertig.assign(l->auftraege.size(), 0);
	if (faeden <= 0) { shaderArbeiter(l); return; }
	for (int i = 0; i < faeden; i++) {
		try { std::thread(shaderArbeiter, l).detach(); }
		catch (...) { if (i == 0) shaderArbeiter(l); break; }   // kein Faden zu bekommen: dann selbst übersetzen
	}
}

void shaderLaufAbwarten(const std::shared_ptr<ShaderLauf>& l, int bis) {
	std::unique_lock<std::mutex> g(l->sperre);
	l->cv.wait(g, [&] { for (int i = 0; i < bis; i++) if (!l->fertig[size_t(i)]) return false; return true; });
}

std::atomic<bool> gZeitdetailAn{ false };               // Messung von Present-Wartezeit, Abständen und GPU-Zeit (nur für Messläufe)
std::atomic<bool> gErstesBild{ false };
LARGE_INTEGER gStartZeit{};
LmStartzeiten gStartzeiten{};
LmZeitdetail gZeitdetail{};
// Takt-Protokoll (lm_setzeTaktProtokoll): ein Eintrag je gezeichnetem Bild; gTaktBasis = laufende Nummer von gTakt[0] (die GPU-Zeit kommt einige Bilder später nach)
std::atomic<bool> gTestOhneKacheln{ GetEnvironmentVariableW(L"FREIELUPE_OHNE_KACHELN", nullptr, 0) > 0 };   // Messung/Notfall: ohne Kachelspeicher (direkter Weg wie vor dem Neubau)
std::atomic<int> gShaderOffen{ 0 };   // Übersetzungen, die im Hintergrund noch laufen (lm_holeShaderOffen)
std::mutex gTaktSperre; std::vector<LmTaktBild> gTakt; uint64_t gTaktBasis = 0; std::atomic<bool> gTaktAn{ false };
double msSeitStart() { LARGE_INTEGER f, j; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&j); return 1000.0 * double(j.QuadPart - gStartZeit.QuadPart) / double(f.QuadPart); }

// ---------- Leistungswächter (automatische Qualitätssteuerung): reine Entscheidungslogik, ohne Grafik, im Selbsttest geprüft ----------
// Aus den gemessenen Kosten je Bild (GPU-Zeit bzw. Zeichenzeit, was größer ist) und dem Budget (Bildwechsel des Bildschirms, z. B. 16,7 ms bei 60 Hz)
// wählt der Wächter eine Qualitätsstufe. Stufe 0 = alles wie gewählt, höhere Stufen sind billiger:
//   1: "Säume entfernen" aus, die Vorstufen von kantenscharf / smarter Invertierung werden seltener neu gerechnet
//   2: kantenscharf wird bikubisch   3: bikubisch wird bilinear, smarte Invertierung wird normal
// (Bis 09.11. gab es Stufe 4: bilinear wird "aus". Sie sparte nichts - gemessen 4K mit WARP: bilinear 14,1 ms, aus 19,3 ms - machte aber auf schwacher Grafik
//  die Glättung still ganz aus; Rückmeldung: "am alten Computer sieht man gar keine Glättung". Der Wächter senkt jetzt höchstens bis bilinear.)
// Stufen, die für die gewählte Einstellung nichts ändern, überspringt der Wächter (er zählt immer die kleinste Nummer einer Gruppe gleicher Wirkung).
constexpr int QS_MAX_STUFE = 3;
constexpr double QS_ANTEIL_OBEN = 0.70;      // Reserve: Kosten über 70 % des Budgets gelten als zu viel
constexpr double QS_ANTEIL_ERHOLT = 0.45;    // erst unter 45 % des Budgets denkt der Wächter an eine bessere Stufe
constexpr double QS_ANTEIL_ZIEL = 0.62;      // und nur, wenn die bessere Stufe zuletzt höchstens 62 % kostete (Abstand zu den 70 % = Hysterese)
constexpr int QS_PROBEN_RUNTER = 12;         // so viele Bilder in Folge zu teuer, bevor eine Stufe heruntergeschaltet wird (bei 60 Hz = 0,2 s)
constexpr int QS_PROBEN_RUNTER_DRINGEND = 3; // unter 30 Bildern/s (Kosten über 33,3 ms): sofort
constexpr int QS_PROBEN_RAUF = 240;          // so viele ruhige Bilder in Folge (bei 60 Hz 4 s), bevor ein Hochschalten überhaupt in Frage kommt
constexpr int QS_EINSCHWINGEN = 6;           // Bilder nach einem Wechsel/Neustart, die nicht zählen (erste Bilder mit neuen Shadern und Vorstufen sind teurer) ...
constexpr double QS_EINSCHWINGEN_MS = 300;   // ... aber höchstens so lange (bei sehr langsamen Bildern darf der Wächter nicht Sekunden verlieren)
constexpr double QS_VERWEILEN_MS = 600;      // mindestens so lange auf einer Stufe, bevor es weiter herunter geht (nicht im dringenden Fall)
constexpr double QS_ERHOLEN_MIN_MS = 8000;   // frühestens so lange nach einem Wechsel wird wieder hochgeschaltet ("langsam zurück")
constexpr double QS_ERHOLEN_MAX_MS = 120000; // die Wartezeit wächst nach jedem gescheiterten Versuch (Verdopplung) bis hierher
constexpr double QS_PROBE_BEWAEHRT_MS = 4000;// hält eine höhere Stufe so lange ohne Rückschritt, gilt der Versuch als gelungen
constexpr double QS_GEDAECHTNIS_MS = 20000;  // so lange gilt die gemerkte Kostenzahl einer Stufe
constexpr double QS_MIN_BILDER_PRO_S = 30.0;
struct QsKonfig {
	int glaettung, entfaerben, filter; bool vorstufeSelten;
	bool operator==(const QsKonfig& o) const { return glaettung == o.glaettung && entfaerben == o.entfaerben && filter == o.filter && vorstufeSelten == o.vorstufeSelten; }
};
inline QsKonfig qsKonfig(int stufe, int glaettung, int entfaerben, int filter) {
	QsKonfig k{ glaettung, entfaerben ? 1 : 0, filter, false };
	if (stufe >= 1) { k.entfaerben = 0; k.vorstufeSelten = (glaettung == 3 || filter == 4); }
	if (stufe >= 2 && k.glaettung == 3) k.glaettung = 2;
	if (stufe >= 3) { if (k.glaettung == 2) k.glaettung = 1; if (k.filter == 4) k.filter = 0; }
	// "Vorstufe seltener" hat nur Sinn, solange es eine Vorstufe gibt
	if (k.glaettung != 3 && k.filter != 4) k.vorstufeSelten = false;
	return k;
}
// Nächste Stufe in Richtung +1 (billiger) oder -1 (besser), die für diese Einstellung etwas ändert; sonst von. Bei -1 die kleinste Nummer der Gruppe.
inline int qsNaechsteStufe(int von, int richtung, int glaettung, int entfaerben, int filter) {
	const QsKonfig jetzt = qsKonfig(von, glaettung, entfaerben, filter);
	for (int s = von + richtung; s >= 0 && s <= QS_MAX_STUFE; s += richtung) {
		if (qsKonfig(s, glaettung, entfaerben, filter) == jetzt) continue;
		while (richtung < 0 && s > 0 && qsKonfig(s - 1, glaettung, entfaerben, filter) == qsKonfig(s, glaettung, entfaerben, filter)) s--;
		return s;
	}
	return von;
}
struct QsEingabe { double kostenMs, abstandMs, budgetMs, jetztMs; };
struct QsZustand {
	int stufe = 0;
	double ewma = -1;                          // geglättete Kosten der heutigen Stufe (ms), -1 = noch kein Wert
	int ueber = 0, ruhig = 0, einschwingen = QS_EINSCHWINGEN; double ereignisMs = -1;   // ereignisMs: Zeit des Starts bzw. letzten Wechsels (-1 = noch nicht bekannt)
	double letzterWechselMs = -1.0e12;
	double wartezeitMs = QS_ERHOLEN_MIN_MS;    // wie lange nach einem Wechsel nicht hochgeschaltet wird (wächst bei gescheiterten Versuchen)
	double kosten[QS_MAX_STUFE + 1] = { -1, -1, -1, -1 };   // gemerkte Kosten der Stufen (beim Verlassen)
	double kostenZeit[QS_MAX_STUFE + 1] = { 0, 0, 0, 0 };
	bool versuch = false; double versuchSeitMs = 0;   // gerade nach einem Hochschalten in der Bewährungszeit
	int wechsel = 0;
};
inline void qsZuruecksetzen(QsZustand& z) { z = QsZustand{}; }
inline void qsKostenVergessen(QsZustand& z) { for (int i = 0; i <= QS_MAX_STUFE; i++) z.kosten[i] = -1; z.ewma = -1; z.ueber = z.ruhig = 0; z.einschwingen = QS_EINSCHWINGEN; z.ereignisMs = -1; z.versuch = false; z.wartezeitMs = QS_ERHOLEN_MIN_MS; }
// Ein Bild. Rückgabe: die (neue) Stufe. g/e/f: die gewählte Einstellung (Glättung, Entfärben, Filter).
inline int qsSchritt(QsZustand& z, const QsEingabe& in, int g, int e, int f) {
	const double B = std::max(1.0, in.budgetMs);
	if (z.ereignisMs < 0) z.ereignisMs = in.jetztMs;
	if (z.einschwingen > 0 && in.jetztMs - z.ereignisMs < QS_EINSCHWINGEN_MS) { z.einschwingen--; return z.stufe; }
	z.einschwingen = 0;
	z.ewma = z.ewma < 0 ? in.kostenMs : z.ewma + 0.15 * (in.kostenMs - z.ewma);
	const bool lang = in.abstandMs > 1.5 * B && in.abstandMs < 6.0 * B && in.kostenMs > 0.35 * B;   // Bildwechsel verpasst, während gearbeitet wurde
	// Nur wenn Bildwechsel wirklich verpasst werden, ist die Lupe zu langsam. GPU-Zeitstempel allein reichen nicht: bei ständig neuen Bildern warten sie auf den
	// freien Bildpuffer mit (gemessen 15 ms je Bild bei "Glättung aus", Bilder trotzdem pünktlich) - der Wächter schaltete sonst grundlos bis Stufe 4.
	// Großer Abstand MIT hohen Kosten = zu langsam; großer Abstand mit kleinen Kosten = Ruhepause (nichts Neues zu zeichnen)
	const bool verpasst = in.abstandMs > 1.25 * B && in.kostenMs > 0.5 * (in.abstandMs - B);
	const bool zuTeuer = (z.ewma > QS_ANTEIL_OBEN * B && verpasst) || (lang && z.ewma > 0.5 * B);
	const bool dringend = z.ewma > 1000.0 / QS_MIN_BILDER_PRO_S;   // unter 30 Bildern/s
	if (zuTeuer) { z.ueber++; z.ruhig = 0; } else { z.ueber = 0; z.ruhig = z.ewma < QS_ANTEIL_ERHOLT * B ? z.ruhig + 1 : 0; }
	if (z.versuch && in.jetztMs - z.versuchSeitMs > QS_PROBE_BEWAEHRT_MS) { z.versuch = false; z.wartezeitMs = QS_ERHOLEN_MIN_MS; }
	const double seit = in.jetztMs - z.letzterWechselMs;
	// runter
	if (z.ueber >= (dringend ? QS_PROBEN_RUNTER_DRINGEND : QS_PROBEN_RUNTER) && (dringend || seit >= QS_VERWEILEN_MS)) {
		const int neu = qsNaechsteStufe(z.stufe, +1, g, e, f);
		if (neu != z.stufe) {
			if (z.versuch) z.wartezeitMs = std::min(QS_ERHOLEN_MAX_MS, z.wartezeitMs * 2.0);   // der Versuch ging schief: länger warten
			z.versuch = false;
			z.kosten[z.stufe] = z.ewma; z.kostenZeit[z.stufe] = in.jetztMs;
			z.stufe = neu; z.letzterWechselMs = in.jetztMs; z.ewma = -1; z.ueber = z.ruhig = 0; z.einschwingen = QS_EINSCHWINGEN; z.ereignisMs = in.jetztMs; z.wechsel++;
		}
		return z.stufe;
	}
	// rauf
	if (z.stufe > 0 && z.ruhig >= QS_PROBEN_RAUF && seit >= z.wartezeitMs) {
		const int neu = qsNaechsteStufe(z.stufe, -1, g, e, f);
		bool passt = neu != z.stufe;
		if (passt) { // die gemerkte Kostenzahl der besseren Stufe (falls frisch) muss deutlich unter dem Limit liegen
			const double k = z.kosten[neu];
			const double gedaechtnis = QS_GEDAECHTNIS_MS * (k > 1.2 * B ? 3.0 : 1.0);   // war die bessere Stufe weit über dem Budget, wird sie noch seltener versucht
			if (k >= 0 && in.jetztMs - z.kostenZeit[neu] < gedaechtnis && k > QS_ANTEIL_ZIEL * B) passt = false;
		}
		if (passt) {
			z.stufe = neu; z.letzterWechselMs = in.jetztMs; z.ewma = -1; z.ueber = z.ruhig = 0; z.einschwingen = QS_EINSCHWINGEN; z.ereignisMs = in.jetztMs; z.wechsel++;
			z.versuch = true; z.versuchSeitMs = in.jetztMs;
		}
	}
	return z.stufe;
}

// Zustand für die Außenwelt (lm_holeQualitaet): vom Zeichenfaden geschrieben, vom Aufrufer gelesen
std::mutex gQualitaetSperre;
LmQualitaet gQualitaetInfo{};
std::atomic<int> gAutoQualitaet{ 1 };           // Leistungswächter an (Standard)
std::atomic<int> gQualitaetsStufe{ 0 };

// Text neu zeichnen (xFont-Prinzip): Zustand und reine Funktionen, siehe textneu.inc
#include "textneu.inc"
// Schwebender Knopf (Bedienfenster klein gemacht): eigener Faden, siehe knopf.inc
#include "knopf.inc"
// Eigene Mauszeiger als Vektorformen: Schalter, Formtabelle, Erkennung, siehe zeigerform.inc
#include "zeigerform.inc"

class Maschine {
public:
	~Maschine() { abbauen(); }
	HRESULT laufen() {
		mStartMessen = gStartZeit.QuadPart != 0;
		SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);   // der Zeichenfaden darf bei Last anderer Programme keinen Bildwechsel verpassen
		// Neubau Kern: zusätzlich beim Multimedia-Planer (MMCSS, Aufgabe "Games") anmelden - Windows gibt dem Faden dann bevorzugt Rechenzeit, auch unter Last.
		// Dynamisch geladen (avrt.dll gibt es ab Vista; fehlt sie, bleibt es bei der Fadenpriorität).
		HANDLE mmcss = nullptr;
		{
			typedef HANDLE(WINAPI* AvSetFn)(LPCWSTR, LPDWORD);
			static AvSetFn avSet = [] { HMODULE m = LoadLibraryW(L"avrt.dll"); return m ? reinterpret_cast<AvSetFn>(GetProcAddress(m, "AvSetMmThreadCharacteristicsW")) : AvSetFn(nullptr); }();
			DWORD aufgabe = 0; if (avSet && GetEnvironmentVariableW(L"FREIELUPE_OHNE_MMCSS", nullptr, 0) == 0) mmcss = avSet(L"Games", &aufgabe);
		}
		struct MmcssEnde { HANDLE h; ~MmcssEnde() { if (!h) return; typedef BOOL(WINAPI* AvRevFn)(HANDLE); static AvRevFn rev = [] { HMODULE m = GetModuleHandleW(L"avrt.dll"); return m ? reinterpret_cast<AvRevFn>(GetProcAddress(m, "AvRevertMmThreadCharacteristics")) : AvRevFn(nullptr); }(); if (rev) rev(h); } } mmcssEnde{ mmcss };
		HRESULT hr = aufbauen();
		if (FAILED(hr)) { abbauen(); return hr; }
		LARGE_INTEGER frequenz, sekundeStart; QueryPerformanceFrequency(&frequenz); QueryPerformanceCounter(&sekundeStart);
		uint64_t bilderInSekunde = 0; double summeMs = 0, maxMs = 0;
		uint32_t gesehenerFokus = gFokusZaehler.load();
		POINT letzteMaus{}; GetCursorPos(&letzteMaus); // Desktop-Koordinaten
		bool folgeFokus = false, mausNachziehen = false;
		EigeneMausbewegung eigeneMaus;
		POINT fokusMausAnker{};   // Mausstelle, als der Fokus übernahm (mausWeitBewegt)
		ULONGLONG naechstePruefung = 0;
		uint32_t gesehenerBereich = gBereichZaehler.load();
		float ox = 0, oy = 0; bool ersterLauf = true;
		// Leerlauf: Stand des letzten GEZEICHNETEN Bildes. Ohne Änderung wird weder gerendert noch Present gerufen.
		bool erzwingen = true;                       // erstes Bild und jeder Neuaufbau
		uint32_t gezeichneterSchmutz = gSchmutz.load() - 1; // anders, damit das erste Bild kommt
		uint32_t gezeichneterFokus = gesehenerFokus;
		float gezeichnetOx = 0, gezeichnetOy = 0, gezeichnetZ = 0;
		POINT gezeichneteMaus{ INT_MIN, INT_MIN }; DWORD gezeichneteZeigerFlags = 0xFFFFFFFFu; bool gezeichnetNurAussen = false;
		ULONGLONG letzteZeichnungMs = 0;
		bool gleitenLaeuft = false;
		bool gezeichneterMitFinder = false; // Etappe A: im letzten Bild war der Zeiger-Finder zu sehen
		// Etappe B: Übersicht (Rahmen = Ausschnitt der Lupe), Linse/Zeile (Fenster wandert), Einfrieren
		bool uebWar = false, uebGueltig = false; UebersichtRahmen uebRahmen{};
		bool gezeichneteUebAn = false; float gezeichneterUeb[4] = { 0, 0, 0, 0 };
		bool linseNeu = false; RECT linseZiel{};   // Fenster der Linse/Zeile muss vor dem nächsten Zeichnen hierhin (Desktop-Koordinaten)
		uint64_t uebersprungeneRunden = 0; (void)uebersprungeneRunden; // nur für die Fehlersuche im Debugger
float gleitStartX = 0, gleitStartY = 0; double gleitStartMs = 0; // Sanftes Gleiten: wo und wann der letzte neue Fokus begann
		auto jetztMs = [&] { LARGE_INTEGER q; QueryPerformanceCounter(&q); return 1000.0 * double(q.QuadPart) / double(frequenz.QuadPart); };
		double zlokBewegtMs = jetztMs(); float gezeichneteZlokSicht = 1.0f;   // Zeiger-Lokator: wann sich die Maus zuletzt bewegt hat / wie sichtbar er im letzten Bild war
		gSchleifeAktiv = true;
		while (!gStopp.load()) {
			gHerzschlag++;
			if (const int schlaf = gTestSchlafMs.exchange(0)) Sleep(DWORD(schlaf)); // nur Tests: künstlicher Hänger
			// Neubau Kern (Takt): nach einem Present auf das Wartbare der Kette warten (frei, sobald der Bildschirm das Bild genommen hat; höchstens 1 Bild in der
			// Schlange). Danach werden Erfassung und Maus frisch gelesen - das nächste Bild zeigt den neuesten Stand. Ohne Present (Leerlauf) weckt AcquireNextFrame.
			if (mGeradePresent) { mGeradePresent = false; if (mWartbar) WaitForSingleObjectEx(mWartbar, 50, FALSE); }
			// Zoom-1-Ruhe verlassen: das erste Bild mit frisch erfasstem Inhalt ist genommen - jetzt das Fenster wieder deckend (vorher durchsichtig, nie ein altes Bild)
			if (mAlphaBereit) { mAlphaBereit = false; mAlphaNachPresent = false; if (mFenster && !gHaengt.load()) SetLayeredWindowAttributes(mFenster, 0, 255, LWA_ALPHA); }
			if (gWaechterErholt.exchange(false)) { mAppBarAktiv = false; mLeisteAppBar = false; mAngewandtArt = -1; } // Wächter hatte die AppBars (Streifen, Leiste) abgemeldet: Ansicht neu anwenden
			MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
			// Nebenarbeit (Fensterstapel, echter Zeiger, Leiste, Griff) höchstens alle 100 ms bzw. bei einer Einstellungsänderung - nicht in jedem Bild (Neubau Kern, Takt)
			const ULONGLONG nebenJetzt = GetTickCount64();
			const bool nebenarbeit = nebenJetzt - mNebenarbeitMs >= 100 || gSchmutz.load() != mNebenSchmutz || erzwingen;
			if (nebenarbeit) { mNebenarbeitMs = nebenJetzt; mNebenSchmutz = gSchmutz.load(); }
			if (nebenarbeit) lupeObenHalten();   // NVDA-Menüs/Bedienfenster dürfen nicht unvergrößert vor der Lupe liegen
			if (nebenarbeit) systemZeiger(!systemZeigerAusblendenSoll());   // echter Zeiger: über der Lupe aus (der eigene ersetzt ihn), sonst an
			{ // Ansicht (Vollbild/angedockt) und Ausnahmen übernehmen - im Zeichenfaden, dem das Fenster gehört.
				bool geaendert = false;
				if (nebenarbeit && leistePruefen()) mAngewandtArt = -1;   // Lesezeilen-Leiste kam, ging oder wanderte: die Ansicht muss sich auf die neue Nutzfläche setzen
					hr = ansichtPruefen(geaendert);
				if (FAILED(hr)) { merkeFehler(hr); abbauen(); return hr; }
					if (geaendert) { ersterLauf = true; erzwingen = true; } // kein Gleiten aus der alten Ansicht
					if (mAusnahmenNeu || gAusnahmeZaehler.load() != mAusnahmeGesehen) { ausnahmenAktualisieren(); erzwingen = true; }
				if (nebenarbeit || geaendert) griffPruefen();   // Bildschirmteilung: Griff und lm_holeTeilung-Stand nachführen
			}
			{ // Etappe B: Übersicht verlassen -> die Lupe springt an den Ort des letzten Rahmens (alter Zoom).
				const bool ueb = gUebersicht.load();
				if (uebWar && !ueb) {
					uebWar = false; erzwingen = true;
					if (uebGueltig) {
						const float zz = std::fmax(1.0f, std::fmin(64.0f, gZoom.load()));
						ox = uebRahmen.vx; oy = uebRahmen.vy; // so sah die Lupe aus, als der Rahmen dort stand (kein Gleiten, keine Lücke)
						if (!gEingefroren.load()) {
							if (folgeFokus) {
								// Fokus-Verfolgung: die Rahmenmitte wird zum neuen Fokus-Punkt (nächste Runde: Fokus-Meldung, Gleiten startet bei ox/oy)
								int cx, cy; uebersichtMitte(uebRahmen.vx, uebRahmen.vy, zz, float(mBreite), float(mHoehe), float(mAusB), float(mAusH), cx, cy);
								cx += mBildschirm.left; cy += mBildschirm.top;
								if (fokusUebernehmen(false, punktInAusnahme(mAlleAusnahmen.data(), int(mAlleAusnahmen.size()), POINT{ cx, cy }))) { gFokusX = cx; gFokusY = cy; gFokusZaehler++; gSchmutz++; }
							} else {
								// Maus-Verfolgung: die Maus dorthin setzen, wo die Lupe genau diesen Ausschnitt ergibt (sonst spränge die Ansicht bei der nächsten Mausbewegung).
								int px, py;
								if (uebersichtMausZiel(mAngewandtArt, zz, uebRahmen.vx, uebRahmen.vy, float(mBreite), float(mHoehe), float(mAusB), float(mAusH), px, py, float(mStreifen.left - mBildschirm.left), float(mStreifen.top - mBildschirm.top))) {
									px += mBildschirm.left; py += mBildschirm.top;
									POINT jetzt{}; GetCursorPos(&jetzt);
									if ((jetzt.x != px || jetzt.y != py) && !punktInAusnahme(mAlleAusnahmen.data(), int(mAlleAusnahmen.size()), POINT{ px, py }) && SetCursorPos(px, py)) {
										POINT neu{}; GetCursorPos(&neu); eigeneMaus.merke(neu); // letzteMaus bleibt alt: im nächsten Schritt als eigene Bewegung erkannt
									}
								}
							}
						}
					}
				}
			}
			// Nur zur Messung: FREIELUPE_OHNE_ERFASSUNG=1 zeichnet ohne Bildschirm-Erfassung (zeigt, was Present allein schafft).
				// Ruht alles, darf AcquireNextFrame bis zu 16 ms warten (DDA weckt sofort bei neuem Bild und bei Mausbewegung);
				// ist etwas offen (Setzer-Aufruf, Gleiten, Bildanforderung, Neuaufbau), nicht warten.
				// Neubau Kern (gemessen 27.11. auf dem Laptop): ist der echte Zeiger über der Lupe ausgeblendet, weckt die Erfassung bei Mausbewegung NICHT zuverlässig -
				// mit kreisender Maus kamen nur 30-40 Bilder/s, obwohl die Grafikkarte nur 2 ms je Bild brauchte. Darum wird in den 250 ms nach dem letzten Bild
				// (Bewegung ist im Gang) höchstens 2 ms gewartet und die Maus direkt gelesen; erst danach (Ruhe) wieder bis 16 ms - der Leerlauf bleibt so sparsam wie bisher.
				const float finderP = finderFortschritt(zeitMs() - gFinderStartMs.load(), gFinderDauerMs.load()); // Etappe A: Zeiger-Finder läuft, wenn >= 0
				const bool offen = erzwingen || gleitenLaeuft || gSchmutz.load() != gezeichneterSchmutz || bildAnforderungOffen() || finderP >= 0 || mKachelnOffen;
				bool neuesBild = mOhneErfassung; // ohne Erfassung (Messmodus) wie früher: immer zeichnen
				{ // Zoom-1-Ruhe (16.12.2026): 1-fach ohne Bildänderung -> Fenster weg, Erfassung weg, nichts zeichnen; sonst wie bisher
					const bool ruheSoll = zoom1Ruhe(ruheLageJetzt(finderP >= 0));
					if (ruheSoll) { if (!mRuhe || mDuplikat || (mFenster && IsWindowVisible(mFenster))) ruheBeginnen(); }
					else if (mRuhe) { ruheBeenden(); erzwingen = true; ersterLauf = true; }
					else if (mFenster && !IsWindowVisible(mFenster) && !gHaengt.load() && !mAlphaNachPresent) { // Sicherung: Ruhe endete, als der Wächter das Fenster versteckt hatte
						SetLayeredWindowAttributes(mFenster, 0, 0, LWA_ALPHA); ShowWindow(mFenster, SW_SHOWNOACTIVATE); mAlphaNachPresent = true; erzwingen = true;
					}
				}
				// Bewegung im Gang (letztes Bild vor weniger als 250 ms): 1 ms mit dem feinen Zeitgeber warten und nicht blockierend holen - AcquireNextFrame(2) wartete
				// wegen der groben Systemuhr bis 15,6 ms (gemessen: jedes 10. Bild einen Bildwechsel zu spät).
				const bool bewegung = !offen && !mTestNieWarten && GetTickCount64() - letzteZeichnungMs < 250;
				if (bewegung && mFeinWarten) feinWarten(1000);
				if (mRuhe) { // ruhen: nur auf Setzer-Aufrufe achten (höchstens ~16 ms Verzug, z. B. Zoom höher, Fokus-Rahmen)
					const uint32_t s0 = gSchmutz.load();
					for (int i = 0; i < 4 && gSchmutz.load() == s0 && !gStopp.load(); i++) { if (mFeinWarten) feinWarten(4000); else Sleep(4); }
				}
				hr = (mOhneErfassung || mRuhe) ? S_OK : bildHolen((offen || mTestNieWarten) ? 0 : (bewegung && mFeinWarten) ? 0 : bewegung ? 2 : ((mVorratOffen && mKachelModus == 2) ? 8 : 16), neuesBild);
				if (FAILED(hr)) {
					merkeFehler(hr);
					Sleep(200);
					if (!bildschirmUnveraendert()) {
						// Bildschirm abgesteckt, Auflösung oder Anordnung geändert (oder anderer Adapter): die alte Erfassung/der alte Ausgang passen nicht mehr -
						// alles neu auf dem Bildschirm, in dem jetzt die Maus liegt (Windows braucht nach dem Umstecken einen Moment, daher mehrere Versuche).
						HRESULT h2 = E_FAIL; const std::vector<uint8_t> formDaten = mFormDaten; const DXGI_OUTDUPL_POINTER_SHAPE_INFO formInfo = mFormInfo;
						// Nie aufgeben (Sperre, Remotedesktop getrennt, Bildschirm aus): weiter versuchen wie beim alten Rückkehr-Weg, erst schnell, dann jede Sekunde.
						for (int versuch = 0; FAILED(h2) && !gStopp.load(); versuch++) {
							if (versuch) Sleep(versuch < 6 ? 300 : 1000);
							abbauen(); h2 = aufbauen(nullptr);
							if (FAILED(h2)) merkeFehler(h2);
						}
						if (FAILED(h2)) { abbauen(); return S_OK; }   // nur bei gStopp
						if (!formDaten.empty()) zeigerFormSetzen(formDaten.data(), formInfo);
						{ std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.neustarts++; }
						gBsWechsel++;
						ersterLauf = true; erzwingen = true; POINT m{}; GetCursorPos(&m); letzteMaus = m;
						continue;
					}
					if (SUCCEEDED(erfassungAufbauen())) { std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.neustarts++; }
					erzwingen = true;
					continue;
				}
			// Wohin schauen? Mausbewegung schlägt Fokus, neuer Fokus schlägt ruhende Maus.
			POINT mausD{}; GetCursorPos(&mausD);
			if (mausD.x != letzteMaus.x || mausD.y != letzteMaus.y) {
				// vom Benutzer bewegt (mehr als ein Zittern seit der Fokus-Übernahme); eigene Sprünge bleiben im Fokus-Modus
				if (eigeneMaus.istEigen(mausD)) fokusMausAnker = mausD;
				else if (mausWeitBewegt(fokusMausAnker, mausD, std::max(3, 6 * mBsDpi / 96))) folgeFokus = false;
				letzteMaus = mausD; zlokBewegtMs = jetztMs();
			}
			uint32_t fz = gFokusZaehler.load();
			if (fz != gesehenerFokus) {
				gesehenerFokus = fz;
				// Ein Fokus-Punkt in einer Ausnahme wird ignoriert (Verfolgung bleibt, wie sie war).
				// Eingefroren (Etappe B): Fokus-Meldungen werden ignoriert.
				if (fokusUebernehmen(gEingefroren.load(), punktInAusnahme(mAlleAusnahmen.data(), int(mAlleAusnahmen.size()), POINT{ gFokusX.load(), gFokusY.load() }) || nurAussen(POINT{ gFokusX.load(), gFokusY.load() }))) {   // (Nur-Bildschirm: Fokus auf dem nicht vergrößerten Bildschirm wird ignoriert wie in einer Ausnahme)
					folgeFokus = true; mausNachziehen = gMausMitfuehren.load(); fokusMausAnker = mausD;
					gleitStartX = ox; gleitStartY = oy; gleitStartMs = jetztMs(); // von der heutigen Ansicht aus gleiten
				}
			}
			{ // Liegt der verfolgte Punkt auf einem anderen Bildschirm? Dann dorthin wechseln (höchstens alle 0,5 s nachsehen).
				POINT spur = folgeFokus ? POINT{ gFokusX.load(), gFokusY.load() } : mausD;
				const uint32_t bz = gBereichZaehler.load();
				if (bz != gesehenerBereich) {   // Lupen-Bereich an, aus oder geändert: gleich neu wählen (der Bereich ist dann "der Bildschirm" der Spur)
					gesehenerBereich = bz; naechstePruefung = 0;
					RECT bereich; { std::lock_guard<std::mutex> g(gBereichSperre); bereich = gBereich; }
					if (!leer(bereich) && !PtInRect(&bereich, spur)) spur = POINT{ (bereich.left + bereich.right) / 2, (bereich.top + bereich.bottom) / 2 };
					bool gewechselt = false;
					hr = pruefeBildschirmwechsel(spur, gewechselt);
					if (FAILED(hr)) { merkeFehler(hr); abbauen(); return hr; }
					if (gewechselt) { ersterLauf = true; erzwingen = true; letzteMaus = mausD; continue; }
				}
				if (!PtInRect(&mBildschirm, spur) && !nurAussen(spur)) {   // (nicht vergrößerter Bildschirm: kein Wechsel, kein Nachsehen alle 0,5 s)
					const ULONGLONG jetzt = GetTickCount64();
					if (jetzt >= naechstePruefung) {
						naechstePruefung = jetzt + 500;
						bool gewechselt = false;
						hr = pruefeBildschirmwechsel(spur, gewechselt);
						if (FAILED(hr)) { merkeFehler(hr); abbauen(); return hr; } // auch der alte Bildschirm ließ sich nicht neu aufbauen
						if (gewechselt) { ersterLauf = true; erzwingen = true; letzteMaus = mausD; continue; }
						if (mWechselFehlgeschlagen) { mWechselFehlgeschlagen = false; naechstePruefung = jetzt + 2000; }
					}
				}
			}
			if (mausNachziehen) {
				// Echte Maus auf den Fokus-Punkt (im Bildschirm gehalten); der Sprung wird als eigener gemerkt.
				mausNachziehen = false;
				const int fx = std::max<int>(mBildschirm.left, std::min<int>(gFokusX.load(), mBildschirm.right - 1));
				const int fy = std::max<int>(mBildschirm.top, std::min<int>(gFokusY.load(), mBildschirm.bottom - 1));
				// Nie in eine Ausnahme setzen (dort steht ein Fenster, das die Lupe nicht anfasst).
				if ((mausD.x != fx || mausD.y != fy) && !punktInAusnahme(mAlleAusnahmen.data(), int(mAlleAusnahmen.size()), POINT{ fx, fy }) && SetCursorPos(fx, fy)) {
					POINT neu{}; GetCursorPos(&neu);
					eigeneMaus.merke(neu); mausD = neu; // letzteMaus bleibt alt: die Änderung wird im nächsten Durchlauf als eigene erkannt
				}
			}
			POINT maus{ mausD.x - mBildschirm.left, mausD.y - mBildschirm.top };
			const float z = std::fmax(1.0f, std::fmin(64.0f, gZoom.load()));
			const bool angedockt = artAngedockt(mAngewandtArt);   // AppBar-Streifen: Ansicht um die Maus zentriert
			const bool schwebend = artSchwebend(mAngewandtArt);    // Etappe B: Linse/Zeile
			const bool eingefroren = gEingefroren.load();          // Etappe B: Verfolgung aus, Bild bleibt live
			const bool uebersicht = gUebersicht.load();
			const int nAus = int(mAlleAusnahmen.size());
			// Steht der verfolgte Punkt (Maus bzw. Fokus-Punkt) in einer Ausnahme, pausiert die Verfolgung (nicht im ersten Bild).
			const POINT spur2 = folgeFokus ? POINT{ gFokusX.load(), gFokusY.load() } : mausD;
			const bool nurDraussen = nurAussen(spur2);   // Nur-Bildschirm: Maus/Fokus auf dem nicht vergrößerten Bildschirm - die Lupe bleibt stehen
			const bool pausiert = !ersterLauf && (punktInAusnahme(mAlleAusnahmen.data(), nAus, spur2) || nurDraussen);
			if (verfolgungLaeuft(pausiert, eingefroren)) {
				float zielX, zielY;
				float px = folgeFokus ? float(gFokusX.load() - mBildschirm.left) : float(maus.x);
				float py = folgeFokus ? float(gFokusY.load() - mBildschirm.top) : float(maus.y);
				if (nurDraussen) { px = float(mBreite) / 2; py = float(mHoehe) / 2; }   // erstes Bild mit der Maus auf dem anderen Bildschirm: Mitte des eigenen
				if (schwebend) { // Linse/Zeile: Fenster um den Punkt, Quell-Ausschnitt "an Ort und Stelle"; kein Gleiten (das Fenster springt mit)
					const RECT l = linsenRect(mAngewandtArt, mAngewandtAnteil, mBreite, mHoehe, px, py);
					linsenSicht(px, py, float(l.left), float(l.top), float(mBreite), float(mHoehe), float(l.right - l.left), float(l.bottom - l.top), z, ox, oy);
					const RECT d{ mBildschirm.left + l.left, mBildschirm.top + l.top, mBildschirm.left + l.right, mBildschirm.top + l.bottom };
					if (!EqualRect(&d, &mStreifen)) { linseNeu = true; linseZiel = d; }
					gleitenLaeuft = false; ersterLauf = false;
				} else {
					if (!angedockt && !folgeFokus)
						mausSicht(gMausModus.load(), gMausRand.load(), ox, oy, px, py, float(mBreite), float(mHoehe), float(mAusB), float(mAusH), z, zielX, zielY, float(mStreifen.left - mBildschirm.left), float(mStreifen.top - mBildschirm.top));
					else
						sichtUrsprung(angedockt, folgeFokus, px, py, float(mBreite), float(mHoehe), float(mAusB), float(mAusH), z, zielX, zielY, float(mStreifen.left - mBildschirm.left), float(mStreifen.top - mBildschirm.top));   // Versatz: Fenster hinter einer Leiste oben/links (sonst 0)
					{ // Fokus: in gleitenMs hingleiten (Ease-out). Maus, erstes Bild, Gleiten aus: sofort am Ziel.
						const bool gleiten = folgeFokus && !ersterLauf;
						const double dauer = gGleitenMs.load(), t = gleiten ? jetztMs() - gleitStartMs : 0;
						ox = sichtPosition(gleiten, gleitStartX, zielX, t, dauer);
						oy = sichtPosition(gleiten, gleitStartY, zielY, t, dauer);
						gleitenLaeuft = gleiten && t < dauer; // das Bild mit t >= dauer (genau am Ziel) kommt über ansichtBewegt
						ersterLauf = false;
					}
				}
				if (uebersicht) { // Etappe B: der Rahmen folgt dem Punkt (um ihn zentriert, auf den Bildschirm begrenzt)
					uebRahmen = uebersichtRahmen(float(mBreite), float(mHoehe), float(mAusB), float(mAusH), z, px, py, uebersichtMassstab(float(mBreite), float(mHoehe), float(mAusB), float(mAusH)));
					uebGueltig = true; gleitenLaeuft = false;
				}
			} else gleitenLaeuft = false;
			if (uebersicht && eingefroren && !uebGueltig) { // eingefroren in die Übersicht: der Rahmen zeigt die eingefrorene Ansicht
				uebRahmen = uebersichtRahmen(float(mBreite), float(mHoehe), float(mAusB), float(mAusH), z, ox + std::fmin(float(mAusB) / z, float(mBreite)) / 2.0f, oy + std::fmin(float(mAusH) / z, float(mHoehe)) / 2.0f,
					uebersichtMassstab(float(mBreite), float(mHoehe), float(mAusB), float(mAusH)));
				uebGueltig = true;
			}
			if (uebersicht && uebGueltig) uebWar = true;
			// Etappe B: was wird wirklich gezeichnet? Übersicht = ganzer Bildschirm im Maßstab m (1-fach im Vollbild), sonst die Lupen-Ansicht.
			const bool uebAn = uebersicht && uebGueltig;
			const float uebM = uebersichtMassstab(float(mBreite), float(mHoehe), float(mAusB), float(mAusH));
			float rox = uebAn ? 0.0f : ox, roy = uebAn ? 0.0f : oy; const float rz = uebAn ? uebM : z;
			// Neubau Kern: Weg des Bildes. Vollbild/angedockt/Teilung: Kachelspeicher; solange sich der Zoom ändert (und 150 ms danach) direkt billig.
			// Übersicht, Linse und Zeile: direkt (volle Qualität, wie bisher). Der Ursprung wird auf das Ausgabe-Raster gerundet (ox * zoom ganzzahlig) -
			// so ist jede Verschiebung eine reine Kopie aus dem Speicher (weniger als ein Ausgabe-Pixel, unsichtbar).
			if (rz != mZoomZuletzt) { mZoomZuletzt = rz; mZoomLueckeMs = jetztMs() - mZoomGeaendertMs; mZoomGeaendertMs = jetztMs(); }
			int wegJetzt = 0;
			if (!uebAn && !schwebend && !gTestOhneKacheln.load()) {
				wegJetzt = jetztMs() - mZoomGeaendertMs >= zoomHaltenMs(mZoomLueckeMs, mScharfAlt) ? 2 : 1;
				rox = float(std::nearbyint(double(rox) * rz) / rz); roy = float(std::nearbyint(double(roy) * rz) / rz);
			}
			const float uebNeu[4] = { uebRahmen.l, uebRahmen.o, uebRahmen.r, uebRahmen.u };
			const bool uebBewegt = uebAn != gezeichneteUebAn || (uebAn && memcmp(uebNeu, gezeichneterUeb, sizeof uebNeu) != 0);

			// Muss in diesem Durchlauf gezeichnet werden? (reine Entscheidung, siehe mussZeichnen)
			CURSORINFO zi{ sizeof(zi) }; GetCursorInfo(&zi);
			if (zi.hCursor && zi.hCursor != mFormHandle && !gTestZeigerHandleAus.load()) { mFormHandle = zi.hCursor; if (zeigerAusHandle(zi.hCursor)) mZeigerFormNeu = true; }
			const uint32_t schmutzJetzt = gSchmutz.load(); // VOR dem Zeichnen gelesen: spätere Änderungen lösen das nächste Bild aus
			const ULONGLONG jetztTick = GetTickCount64();
			ZeichenLage lage;
			lage.neuAufgebaut = erzwingen;
			// Neues Bild nur, wenn die Änderung im Ausschnitt liegt (oder die Zeigerform neu ist); Mausbewegung zählt eigens (mausBewegt)
			lage.neuesBild = mZeigerFormNeu || (neuesBild && (mOhneErfassung || aenderungImBlick(mUngezeichnet, mUngezeichnetAlles, rox, roy, rz, mAusB, mAusH, 96) || einfrierLiveAenderung()));
			// Nur-Bildschirm: die Maus auf dem anderen Bildschirm ändert das Bild nicht (der eigene Zeiger ist dort aus) - nur der Wechsel hinaus und herein zählt.
			lage.mausBewegt = nurDraussen ? !gezeichnetNurAussen : (gezeichnetNurAussen || mausD.x != gezeichneteMaus.x || mausD.y != gezeichneteMaus.y || zi.flags != gezeichneteZeigerFlags);
			lage.ansichtBewegt = rox != gezeichnetOx || roy != gezeichnetOy || rz != gezeichnetZ || uebBewegt || linseNeu;
			lage.gleitenAktiv = gleitenLaeuft;
			lage.einstellungGeaendert = schmutzJetzt != gezeichneterSchmutz || gFokusZaehler.load() != gezeichneterFokus;
			lage.bildAnforderung = bildAnforderungOffen();
			lage.wiederholungFaellig = jetztTick - letzteZeichnungMs >= 1000;
				lage.finderAktiv = finderP >= 0 || gezeichneterMitFinder;
				const float zlokSicht = gZlArt.load() == 0 ? 1.0f : zeigerLokatorSicht(gZlBedingung.load(), jetztMs() - zlokBewegtMs);
				lage.zeigerLokatorBlendet = zlokSicht != gezeichneteZlokSicht;
			const bool zeichnenNoetig = !mRuhe && (mussZeichnen(lage) || mKachelnOffen || wegJetzt != mKachelModus || (zfDreht() && jetztTick - letzteZeichnungMs >= 30));   // Kachelweg: billige Kacheln bald scharf nachreichen; drehender Warten-Zeiger ~30 Bilder/s
			if (!zeichnenNoetig) uebersprungeneRunden++;
			if (zeichnenNoetig) {
				erzwingen = false;
				mUngezeichnet.clear(); mUngezeichnetAlles = false; mZeigerFormNeu = false;
				gezeichneterSchmutz = schmutzJetzt; gezeichneterFokus = fz;
				gezeichnetOx = rox; gezeichnetOy = roy; gezeichnetZ = rz; gezeichneteMaus = mausD; gezeichneteZeigerFlags = zi.flags; gezeichnetNurAussen = nurDraussen;
				letzteZeichnungMs = jetztTick;
				mFinderP = finderP; gezeichneterMitFinder = finderP >= 0;
				mZlokSicht = zlokSicht; gezeichneteZlokSicht = zlokSicht;
				// Etappe B: Fenster der Linse/Zeile an den neuen Ort (kurz vor dem Zeichnen, damit Fenster und Bild zusammen wandern); Rahmen und Übersicht für den Shader
				if (linseNeu) {
					fensterVerschieben(linseZiel); linseNeu = false;
					if (!mAlleAusnahmen.empty()) ausnahmenAktualisieren(); // Löcher liegen relativ zum Fenster
				}
				mLinsenRahmen = schwebend;
				mUebAktiv = uebAn; mUebRand = uebAn && uebM < 1.0f;
				mUebL = uebRahmen.l; mUebO = uebRahmen.o; mUebR = uebRahmen.r; mUebU = uebRahmen.u;
				gezeichneteUebAn = uebAn; memcpy(gezeichneterUeb, uebNeu, sizeof uebNeu);
				mKachelModus = wegJetzt;
				zeichnen(rox, roy, rz, maus);
				if (mAlphaNachPresent && !mKopieNeu) mAlphaBereit = true;   // Zoom-1-Ruhe verlassen: Bild aus frischer Erfassung gezeichnet
				pruefeBildSpeichern();
				bool mausWunsch = false;
				if (!uebersicht) mausWunsch = gMausInAnsicht.exchange(false); // in der Übersicht bleibt der Wunsch offen
				if (mausWunsch && !schwebend && (z > 1.0f || angedockt)) { // (Linse/Zeile: die Maus liegt immer schon an ihrer Stelle in der Linse)
					float px, py;
					if (angedockt) { // angedockt ist die Ansicht um die Maus zentriert: Maus in die Mitte der Ansicht
						px = ox + mAusB / z / 2; py = oy + mAusH / z / 2;
					} else {
						// Die Maus-Logik ist relativ: ursprung = maus * (1 - 1/z). Setzt man die Maus auf
						// P = ursprung / (1 - 1/z), ergibt sie genau den aktuellen Ursprung - die Ansicht springt nicht.
						const float f = 1.0f - 1.0f / z;
						px = (ox - float(mStreifen.left - mBildschirm.left) / z) / f; py = (oy - float(mStreifen.top - mBildschirm.top) / z) / f;   // (Versatz hinter einer Leiste, sonst 0)
					}
					px = std::fmax(0.0f, std::fmin(px, float(mBreite - 1)));
					py = std::fmax(0.0f, std::fmin(py, float(mHoehe - 1)));
					const POINT ziel{ mBildschirm.left + int(px + 0.5f), mBildschirm.top + int(py + 0.5f) };
					if (!punktInAusnahme(mAlleAusnahmen.data(), nAus, ziel)) SetCursorPos(ziel.x, ziel.y); // nie in eine Ausnahme
				}
				// Present mit VSync wartet auf den Bildschirm. Gemessen wird darum nur die Arbeit davor (in zeichnen()).
				const double ms = mLetzteZeichenMs;
				summeMs += ms; if (ms > maxMs) maxMs = ms; bilderInSekunde++;
				{ std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.bilder++; }
			}
			if (!zeichnenNoetig && mKachelModus == 2 && !mRuhe) vorratRechnen();   // Kachelweg: im Leerlauf Vorstufen vorausrechnen (kachelspeicher.inc)
			lokatorPruefen();   // Lokator: dem Ausschnitt folgen (nur bei Änderung wird etwas getan)
			if (mRuhe) auflagePruefen();   // Zoom-1-Ruhe: Fokus-Rahmen, Schreibmarke, Wort-Marke im eigenen kleinen Fenster (nur bei Änderung)
				{ // Bilder je Sekunde zählt GEZEICHNETE Bilder; im Leerlauf fällt der Wert auf ca. 1 (Sicherheitsnetz) bzw. 0.
					LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
					const double seitSekunde = double(t1.QuadPart - sekundeStart.QuadPart) / double(frequenz.QuadPart);
					if (seitSekunde >= 1.0) {
						{
							std::lock_guard<std::mutex> g(gMesswerteSperre);
							gMesswerte.bilderJeSekunde = bilderInSekunde / seitSekunde;
							if (bilderInSekunde > 0) {
								gMesswerte.zeichenzeitMs = summeMs / double(bilderInSekunde);
								gMesswerte.zeichenzeitMaxMs = maxMs;
							}
						}
						bilderInSekunde = 0; summeMs = 0; maxMs = 0; sekundeStart = t1;
						// AUSSERHALB der Sperre: zeitdetailVeroeffentlichen nimmt gMesswerteSperre selbst. Innerhalb hat sich der
						// Zeichenfaden am 25.10. selbst blockiert - das Lupenbild stand eingefroren über allem (sah aus wie ein Absturz).
						if (gZeitdetailAn.load()) zeitdetailVeroeffentlichen();
					}
				}
			}
		gSchleifeAktiv = false;
		abbauen();
		return S_OK;
	}

	// ---------- Startmessung ohne Fenster und ohne Bildschirm-Erfassung (unsichtbar) ----------
	// Wie lm_start bis zum ersten Bild, aber auf der echten Grafikkarte in ein Offscreen-Ziel 3840x2160 (Quelle: schwarzes Bild).
	// aus[0] schlanke Shader angelegt (ab hier kann das erste Bild gezeichnet werden), [1] erstes Bild (bikubisch, Zoom 4) fertig auf der Grafikkarte,
	// [2] alle Shader bereit (volle Qualität), [3] erstes kantenscharf-Bild fertig (zeigt Treiber-Übersetzung beim ersten Zeichnen), [4] Gerät angelegt.
	int startMessung(double* aus, int B, int H) {
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mStartMessen = true;
		HRESULT hr = geraetErzeugen(nullptr);
		if (FAILED(hr)) return int(hr);
		aus[4] = msSeitStart();
		if (FAILED(hr = shaderAufbauen(true))) { abbauen(); return int(hr); }
		aus[0] = msSeitStart();
		std::vector<uint32_t> schwarz(size_t(B) * H, 0xFF202020u);
		hr = quelleAnlegen(schwarz.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.Width = 16; td.Height = 16;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }
		auto fertigAufGpu = [&] { // Kopie eines kleinen Ausschnitts erzwingt das Ende aller bisherigen Arbeit
			D3D11_BOX box{ 0, 0, 0, 16, 16, 1 };
			mKontext->CopySubresourceRegion(lager, 0, 0, 0, 0, ziel, 0, &box);
			D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) mKontext->Unmap(lager, 0);
		};
		const POINT keineMaus{ -1000, -1000 };
		schwereAbholen();
		rendern(100, 100, 4, keineMaus, 0, 3, 1.0f, false); fertigAufGpu();   // wie das erste Bild der Lupe (kantenscharf, solange nicht bereit = bikubisch)
		aus[1] = msSeitStart();
		const ULONGLONG t0 = GetTickCount64();
		while (mHg && GetTickCount64() - t0 < 180000) { schwereAbholen(); Sleep(1); }
		aus[2] = msSeitStart();
		rendern(100, 100, 4, keineMaus, 0, 3, 1.0f, false); fertigAufGpu();
		aus[3] = msSeitStart();
		const bool voll = mKsBereit;
		freigeben(lager); freigeben(ziel); abbauen();
		return voll ? 0 : 1;
	}

	// ---------- GPU-Messung ohne Fenster (unsichtbar): Zeit je Bild auf der Grafikkarte, B x H, alle Zoomstufen und Glättungen ----------
	// Quelle: Testbild mit Schriftähnlichem (kleine dunkle Blöcke auf hellem Grund). Je Stufe 40 Bilder mit wanderndem Ausschnitt.
	int gpuMessung(std::string& csv, int B, int H) {
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H;
		HRESULT hr = geraetErzeugen(nullptr);
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen(false))) { abbauen(); return int(hr); }
		std::vector<uint32_t> quelle(size_t(B) * H, 0xFFF4F4F4u);
		uint32_t zufall = 12345;
		auto zuf = [&] { zufall = zufall * 1664525u + 1013904223u; return zufall >> 8; };
		for (int zeile = 8; zeile + 14 < H; zeile += 18)
			for (int x = 8; x + 8 < B; ) { const int w = 3 + int(zuf() % 6), h = 6 + int(zuf() % 8); for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) quelle[size_t(zeile + yy) * B + x + xx] = 0xFF202020u; x += w + 2 + int(zuf() % 4); }
		// ein Viertel der Fläche bunt (Verlaufs-Fotos, Farbflächen mit Rauschen): Gegengewicht zum grauen Text
		for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) if (((xx / 400) + (yy / 300)) % 4 == 0)
			quelle[size_t(yy) * B + xx] = 0xFF000000u | (uint32_t((xx * 255) / B) << 16) | (uint32_t((yy * 255) / H) << 8) | (zuf() & 0x3F);
		hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		if (FAILED(hr)) { freigeben(ziel); abbauen(); return int(hr); }
		LARGE_INTEGER f; QueryPerformanceFrequency(&f);
		csv = "zoom;glaettung;entfaerben;gpuMittelMs;gpuMaxMs;cpuMittelMs;proben\r\n";
		const POINT maus{ B / 2, H / 2 };
		for (float z : { 4.0f, 8.0f, 16.0f }) for (int gl = 0; gl < 4; gl++) for (int entf : { 1, 0 }) {
			if (entf == 0 && gl != 3 && gl != 2) continue;
			lm_setzeSchriftEntfaerben(entf);
			mGpuSumme = mGpuMax = 0; mGpuProben = 0; double cpuSumme = 0; int n = 0;
			for (int i = 0; i < 60; i++) {
				const float ox = 200.0f + float(i) * 3.0f, oy = 300.0f + float(i);
				LARGE_INTEGER c0, c1; QueryPerformanceCounter(&c0);
				const bool aktiv = gpuBegin();
				rendern(ox, oy, z, maus, 0, gl, 1.0f, false);
				if (aktiv) gpuEnde();
				mKontext->Flush();
				QueryPerformanceCounter(&c1);
				if (i >= 20) { cpuSumme += 1000.0 * double(c1.QuadPart - c0.QuadPart) / double(f.QuadPart); n++; }
				Sleep(20);   // die Grafikkarte nicht stauen: jedes Bild für sich messen
				gpuAbholen();
			}
			for (int i = 0; i < 6; i++) { Sleep(10); gpuAbholen(); }
			char b[200]; snprintf(b, sizeof b, "%d;%d;%d;%.3f;%.3f;%.3f;%d\r\n", (int)z, gl, entf, mGpuProben ? mGpuSumme / mGpuProben : -1.0, mGpuMax, n ? cpuSumme / n : -1.0, mGpuProben);
			csv += b;
		}
		lm_setzeSchriftEntfaerben(1);
		// Zusatzzeilen (Etappe A): smarte Invertierung (Filter 4) und Zeiger-Finder, Zoom 4. Spalte "entfaerben": 4 = smart, 5 = Finder (Filter normal),
		// 6 = zweifarbig (Grundfarbe aus der Nachbarschaft, 27.10.), 7 = zweifarbig mit der alten Regel (Vergleich).
		for (int art : { 4, 5, 6, 7 }) for (int gl : { 2, 3 }) {
			mTestZweiAlt = art == 7;
			mGpuSumme = mGpuMax = 0; mGpuProben = 0; double cpuSumme = 0; int n = 0;
			for (int i = 0; i < 60; i++) {
				const float ox = 200.0f + float(i) * 3.0f, oy = 300.0f + float(i);
				mFinderP = art == 5 ? 0.3f : -1.0f;
				LARGE_INTEGER c0, c1; QueryPerformanceCounter(&c0);
				const bool aktiv = gpuBegin();
				rendern(ox, oy, 4.0f, maus, art == 4 ? 4 : (art >= 6 ? 3 : 0), gl, 1.0f, false);
				if (aktiv) gpuEnde();
				mKontext->Flush();
				QueryPerformanceCounter(&c1);
				if (i >= 20) { cpuSumme += 1000.0 * double(c1.QuadPart - c0.QuadPart) / double(f.QuadPart); n++; }
				Sleep(20);
				gpuAbholen();
			}
			mFinderP = -1.0f; mTestZweiAlt = false;
			for (int i = 0; i < 6; i++) { Sleep(10); gpuAbholen(); }
			char b[200]; snprintf(b, sizeof b, "4;%d;%d;%.3f;%.3f;%.3f;%d\r\n", gl, art, mGpuProben ? mGpuSumme / mGpuProben : -1.0, mGpuMax, n ? cpuSumme / n : -1.0, mGpuProben);
			csv += b;
		}
		freigeben(ziel); abbauen();
		return 0;
	}

	// ---------- --smart-datei: smarte Invertierung offline auf einer BMP-Datei (unsichtbar, WARP) ----------
	// Liest `ein` (BMP, 24 oder 32 Bit) als Quelle und schreibt die smart gefilterte Ausgabe (Zoom 1, ohne Glättung) nach `aus`; dazu
	// `<aus ohne .bmp>-ohne-fuellen.bmp` (Stand ohne Löcherfüllen), `-maske.bmp` (weiß = Foto im Inneren, grau = Foto nahe Rand, schwarz = wird invertiert)
	// und `-invertiert.bmp` (einfach invertiert, Bezug). Rückgabe 0 = gut.
	static bool bmpLesen(const std::wstring& pfad, int& b, int& h, std::vector<uint32_t>& px) {
		HANDLE d = CreateFileW(pfad.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (d == INVALID_HANDLE_VALUE) return false;
		std::vector<uint8_t> roh(size_t(GetFileSize(d, nullptr)));
		DWORD n = 0; const bool ok = ReadFile(d, roh.data(), DWORD(roh.size()), &n, nullptr) && n == roh.size();
		CloseHandle(d);
		if (!ok || roh.size() < sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)) return false;
		BITMAPFILEHEADER fh; BITMAPINFOHEADER ih; memcpy(&fh, roh.data(), sizeof fh); memcpy(&ih, roh.data() + sizeof fh, sizeof ih);
		if (fh.bfType != 0x4D42 || ih.biCompression != BI_RGB || (ih.biBitCount != 24 && ih.biBitCount != 32) || ih.biWidth <= 0 || ih.biHeight == 0) return false;
		b = ih.biWidth; h = ih.biHeight < 0 ? -ih.biHeight : ih.biHeight;
		const bool unten = ih.biHeight > 0; const int bpp = ih.biBitCount / 8; const size_t abstand = (size_t(b) * bpp + 3) & ~size_t(3);
		if (fh.bfOffBits + abstand * h > roh.size()) return false;
		px.assign(size_t(b) * h, 0xFF000000u);
		for (int y = 0; y < h; y++) {
			const uint8_t* z = roh.data() + fh.bfOffBits + abstand * size_t(unten ? h - 1 - y : y);
			for (int x = 0; x < b; x++) px[size_t(y) * b + x] = 0xFF000000u | (uint32_t(z[x * bpp + 2]) << 16) | (uint32_t(z[x * bpp + 1]) << 8) | z[x * bpp];
		}
		return true;
	}

	int smartDatei(const std::wstring& ein, const std::wstring& aus) {
		int B = 0, H = 0; std::vector<uint32_t> quelle;
		if (!bmpLesen(ein, B, H, quelle)) return -2;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mTestSynchron = true;
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen())) { abbauen(); return int(hr); }
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		hr = quelleAnlegen(quelle.data());
		td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }
		std::vector<uint32_t> bild(size_t(B) * H);
		auto lauf = [&](int filter, const std::wstring& pfad) {
			rendern(0, 0, 1, POINT{ -1000, -1000 }, filter, 0, 0, false);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				for (int yy = 0; yy < H; yy++) memcpy(&bild[size_t(yy) * B], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, size_t(B) * 4);
				mKontext->Unmap(lager, 0);
			}
			schreibeBmp(pfad, (const uint8_t*)bild.data(), UINT(B) * 4, B, H);
		};
		std::wstring stamm = aus; if (stamm.size() > 4 && _wcsicmp(stamm.c_str() + stamm.size() - 4, L".bmp") == 0) stamm.resize(stamm.size() - 4);
		mTestKeinFuellen = true; mFotoGueltig = false;
		lauf(4, stamm + L"-ohne-fuellen.bmp");
		mTestKeinFuellen = false; mFotoGueltig = false;
		lauf(4, aus);
		const double fuellMs = mFuellMs; const int rechtecke = mFuellRechtecke; const std::string info = mFuellInfo;
		lauf(1, stamm + L"-invertiert.bmp");
		{ // Maske (t10) lesen und in Quellgröße schreiben
			D3D11_TEXTURE2D_DESC md{}; mFotoT[3].t->GetDesc(&md);
			md.Usage = D3D11_USAGE_STAGING; md.BindFlags = 0; md.CPUAccessFlags = D3D11_CPU_ACCESS_READ; md.MiscFlags = 0;
			ID3D11Texture2D* ml = nullptr; D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mGeraet->CreateTexture2D(&md, nullptr, &ml))) {
				mKontext->CopyResource(ml, mFotoT[3].t);
				if (SUCCEEDED(mKontext->Map(ml, 0, D3D11_MAP_READ, 0, &ms))) {
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const uint8_t a = ((const uint8_t*)ms.pData)[size_t(std::min(yy / 4, int(md.Height) - 1)) * ms.RowPitch + size_t(std::min(xx / 4, int(md.Width) - 1)) * 4 + 3];
						const uint32_t v = a > 191 ? 255 : (a > 63 ? 128 : 0); bild[size_t(yy) * B + xx] = 0xFF000000u | (v << 16) | (v << 8) | v;
					}
					mKontext->Unmap(ml, 0);
					schreibeBmp(stamm + L"-maske.bmp", (const uint8_t*)bild.data(), UINT(B) * 4, B, H);
				}
				freigeben(ml);
			}
			// rohe Maske (t11): Alpha = "fotoartig" je Block als Grauwert (Fehlersuche, z. B. Verläufe mit a = SM_VERLAUF_A)
			mFotoT[0].t->GetDesc(&md); md.Usage = D3D11_USAGE_STAGING; md.BindFlags = 0; md.CPUAccessFlags = D3D11_CPU_ACCESS_READ; md.MiscFlags = 0;
			if (SUCCEEDED(mGeraet->CreateTexture2D(&md, nullptr, &ml))) {
				mKontext->CopyResource(ml, mFotoT[0].t);
				if (SUCCEEDED(mKontext->Map(ml, 0, D3D11_MAP_READ, 0, &ms))) {
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const uint32_t v = ((const uint8_t*)ms.pData)[size_t(std::min(yy / 4, int(md.Height) - 1)) * ms.RowPitch + size_t(std::min(xx / 4, int(md.Width) - 1)) * 4 + 3];
						bild[size_t(yy) * B + xx] = 0xFF000000u | (v << 16) | (v << 8) | v;
					}
					mKontext->Unmap(ml, 0);
					schreibeBmp(stamm + L"-roh.bmp", (const uint8_t*)bild.data(), UINT(B) * 4, B, H);
				}
				freigeben(ml);
			}
		}
		{
			char t[200]; snprintf(t, sizeof t, "Quelle %dx%d; Loecherfuellen: %.2f ms gesamt (davon CPU-Auswertung %.2f ms), %d Rechtecke gefuellt\r\n", B, H, fuellMs, mFuellAnalyseMs, rechtecke);
			HANDLE d = CreateFileW((stamm + L".txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, t, DWORD(strlen(t)), &n, nullptr); WriteFile(d, info.data(), DWORD(info.size()), &n, nullptr); CloseHandle(d); }
		}
		freigeben(lager); freigeben(ziel); abbauen();
		return 0;
	}

	// ---------- --lupe-datei: Vergrößerung offline auf einer BMP-Datei (unsichtbar, WARP) ----------
	// Liest `ein` (BMP) als Bildschirm, zeichnet den Ausschnitt ab (ox, oy) mit Zoom z, Filter, Glättung und Säume entfernen in eine Ausgabe
	// von aB x aH Pixeln und schreibt sie nach `aus` (BMP). schutzAus (Bits, Fehlersuche): 1 = kantenscharf ohne Foto-Schutz, 2 = ohne ortsnahe Tonfarben. Rückgabe 0 = gut.
	int lupeDatei(const std::wstring& ein, const std::wstring& aus, float ox, float oy, float z, int filter, int glaettung, int entf, int aB, int aH, int schutzAus) {
		int B = 0, H = 0; std::vector<uint32_t> quelle;
		if (!bmpLesen(ein, B, H, quelle)) return -2;
		mBreite = B; mHoehe = H; mAusB = aB; mAusH = aH; mTestSynchron = true; mTestSchutzAus = (schutzAus & 1) ? 1.0f : 0.0f; mTestTonAus = (schutzAus & 2) ? 1.0f : 0.0f; mTestSmartLinieAus = (schutzAus & 4) ? 1.0f : 0.0f; mTestEckeAlt = (schutzAus & 8) ? 1.0f : 0.0f; mTestFotoFlaecheAus = (schutzAus & 16) ? 1.0f : 0.0f; mTestSmartVerbAus = (schutzAus & 32) ? 1.0f : 0.0f; mTestZweiAlt = (schutzAus & 64) != 0; mTestZweiV1 = (schutzAus & 1024) != 0; mTestWissenAus = (schutzAus & 2048) != 0; mTestLinieAus = (schutzAus & 4096) != 0; mTestWeichAus = (schutzAus & 8192) != 0; testWissenLesen(); mZweiMass = (schutzAus & 128) ? 0.5f : 1.0f; mTestVerlaufAus = (schutzAus & 256) != 0; mTestKornAus = (schutzAus & 16384) != 0; mTestKornTeilAus = (schutzAus & 32768) != 0; mTestSpitzenAlt = (schutzAus & 512) ? 1.0f : 0.0f; mTestKleinAlt = (schutzAus & 65536) != 0; mTestKernAlt = (schutzAus & 131072) != 0; mTestLaufAlt = (schutzAus & 262144) != 0;
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen())) { fprintf(stderr, "%s\n", mShaderFehler.c_str()); abbauen(); return int(hr); }   // Übersetzungsfehler zeigen (Fehlersuche)
		D3D11_TEXTURE2D_DESC td{}; td.Width = aB; td.Height = aH; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		hr = quelleAnlegen(quelle.data());
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }
		const int altE = gEntfaerben.load(); gEntfaerben = entf ? 1 : 0;
		std::vector<uint32_t> bild(size_t(aB) * aH);
		rendern(ox, oy, z, POINT{ -100000, -100000 }, filter, glaettung, 0, false);
		if (filter == 4) fprintf(stderr, "Foto-Rechtecke: %s\n", mFuellInfo.c_str());   // Fehlersuche smart (Blöcke: x,y Breite x Höhe Dichte)
		mKontext->CopyResource(lager, ziel);
		D3D11_MAPPED_SUBRESOURCE ms;
		if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
			for (int yy = 0; yy < aH; yy++) memcpy(&bild[size_t(yy) * aB], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, size_t(aB) * 4);
			mKontext->Unmap(lager, 0);
		}
		gEntfaerben = altE;
		schreibeBmp(aus, (const uint8_t*)bild.data(), UINT(aB) * 4, aB, aH);
		freigeben(lager); freigeben(ziel); abbauen();
		return 0;
	}

	// ---------- Messung auf schwacher Hardware (unsichtbar): Software-Grafik (WARP) und/oder eingeschränktes Feature-Level ----------
	// Offscreen B x H, Zoom 4, je Glättung / Säume entfernen / Filter. "ruhig": die Vorstufen (kantenscharf, smarte Invertierung) werden einmal gerechnet und
	// dann nur die Ansicht bewegt (Normalfall, Bildschirm ändert sich nicht); "dauerlast": die Vorstufen laufen in JEDEM Bild (Worst Case: Bildschirm ändert sich ständig, z. B. Video).
	// Zeit je Bild = Zeichnen + Warten, bis die Grafik fertig ist. Prozessorlast = Prozessorzeit des Prozesses je Arbeitszeit (in Kernen; WARP rechnet auf allen Kernen).
	int schwachMessung(std::string& csv, int B, int H, int art, int hoechste, int zeitgrenzeMs) {
		const double grenze = zeitgrenzeMs > 0 ? double(zeitgrenzeMs) : 20000.0;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H;
		mTestGeraet = (art == 1 ? 0x10000 : 0) | (hoechste & 0xFFFF);
		HRESULT hr = geraetErzeugen(nullptr);
		mTestGeraet = -1;
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen(false))) { abbauen(); return int(hr); }
		std::vector<uint32_t> quelle(size_t(B) * H, 0xFFF4F4F4u);   // Testbild wie in gpuMessung: Schriftähnliches auf hellem Grund, ein Viertel bunt
		uint32_t zufall = 12345;
		auto zuf = [&] { zufall = zufall * 1664525u + 1013904223u; return zufall >> 8; };
		for (int zeile = 8; zeile + 14 < H; zeile += 18)
			for (int x = 8; x + 8 < B; ) { const int w = 3 + int(zuf() % 6), h = 6 + int(zuf() % 8); for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) quelle[size_t(zeile + yy) * B + x + xx] = 0xFF202020u; x += w + 2 + int(zuf() % 4); }
		for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) if (((xx / 400) + (yy / 300)) % 4 == 0)
			quelle[size_t(yy) * B + xx] = 0xFF000000u | (uint32_t((xx * 255) / B) << 16) | (uint32_t((yy * 255) / H) << 8) | (zuf() & 0x3F);
		hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.Width = 16; td.Height = 16;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }
		auto fertigAufGpu = [&] {
			D3D11_BOX box{ 0, 0, 0, 16, 16, 1 };
			mKontext->CopySubresourceRegion(lager, 0, 0, 0, 0, ziel, 0, &box);
			D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) mKontext->Unmap(lager, 0);
		};
		auto prozessSek = [] { FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
			auto s = [](FILETIME f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; }; return s(k) + s(u); };
		LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
		SYSTEM_INFO si; GetSystemInfo(&si); const int kerneGesamt = int(std::max<DWORD>(1, si.dwNumberOfProcessors));
		const char* flText = mFeatureLevel == D3D_FEATURE_LEVEL_11_0 ? "11_0" : mFeatureLevel == D3D_FEATURE_LEVEL_10_1 ? "10_1" : "10_0";
		const char* gName = mSoftware ? "WARP" : "Grafikkarte";
		char kopf[200]; snprintf(kopf, sizeof kopf, "geraet;featureLevel;breite;hoehe;zoom;glaettung;entfaerben;filter;last;bilder;mittelMs;maxMs;minMs;bilderJeSek;cpuKerne;cpuProzentGesamt;gpuMs\r\n");
		csv += kopf;
		const POINT keineMaus{ -1000, -1000 };
		lm_setzeLesezeile(L"", -1, -1);
		const float z = 4.0f;
		for (int g = 0; g < 4; g++) {
			if (g == 3 && mEinfach) continue;
			for (int e : { 1, 0 }) {
				if (e == 1 && mEinfach) continue;
				for (int f : { 0, 4 }) {
					if (f == 4 && mEinfach) continue;
					const bool vorstufe = g == 3 || f == 4;
					for (int modus = 0; modus < (vorstufe ? 2 : 1); modus++) {
						lm_setzeSchriftEntfaerben(e);
						auto bild = [&](int i) { // ein Bild, bis die Grafik fertig ist; Rückgabe ms
							if (modus == 1) { klarUngueltig(); mFotoGueltig = false; }
							const float ox = 200.0f + float(i % 16), oy = 300.0f + float(i % 8);
							LARGE_INTEGER c0, c1; QueryPerformanceCounter(&c0);
							const bool ga = gpuBegin();
							rendern(ox, oy, z, keineMaus, f, g, 0.0f, false);
							if (ga) gpuEnde();
							fertigAufGpu();
							QueryPerformanceCounter(&c1);
							return 1000.0 * double(c1.QuadPart - c0.QuadPart) / double(fq.QuadPart);
						};
						double warm = bild(0);   // Warm-up: Treiber-/WARP-Übersetzung der Shader beim ersten Zeichnen, Vorstufen, Texturen
						mGpuSumme = mGpuMax = 0; mGpuProben = 0;
						const double cpu0 = prozessSek();
						double summe = 0, hoechst = 0, kleinst = 1e30; int n = 0;
						const double mindest = mSoftware ? 1500.0 : 300.0; const int nMax = mSoftware ? 30 : 60;
						if (warm > grenze * 0.5) { summe = warm; hoechst = warm; kleinst = warm; n = 1; }   // so langsam, dass es mehr als eine Messung nicht gibt
						else for (int i = 1; i <= nMax; i++) {
							const double t = bild(i); summe += t; hoechst = std::max(hoechst, t); kleinst = std::min(kleinst, t); n++;
							const int nMin = t > 12000 ? 1 : t > 4000 ? 2 : 5;
							if ((n >= nMin && summe >= mindest) || summe >= grenze) break;
							if (!mSoftware) Sleep(4);   // die echte Grafikkarte nicht Dauer-Last aussetzen (nebenher läuft vielleicht ein sichtbarer Test)
							gpuAbholen();
						}
						for (int i = 0; i < 6; i++) { gpuAbholen(); if (mGpuProben >= n) break; Sleep(5); }
						const double cpu = prozessSek() - cpu0;
						const double mittel = summe / n;
						const double kerne = summe > 0 ? cpu / (summe / 1000.0) : 0;
						char b[300];
						snprintf(b, sizeof b, "%s;%s;%d;%d;%d;%d;%d;%s;%s;%d;%.2f;%.2f;%.2f;%.2f;%.2f;%.1f;%.3f\r\n", gName, flText, B, H, int(z), g, e, f == 4 ? "smart" : "normal",
							vorstufe ? (modus == 0 ? "ruhig" : "dauerlast") : "-", n, mittel, hoechst, kleinst, 1000.0 / mittel, kerne, 100.0 * kerne / double(kerneGesamt),
							mGpuProben ? mGpuSumme / mGpuProben : -1.0);
						csv += b;
					}
				}
			}
		}
		lm_setzeSchriftEntfaerben(1);
		freigeben(lager); freigeben(ziel); abbauen();
		return 0;
	}

	// ---------- Selbsttest: dieselben Shader, aber ohne Bildschirm (WARP, in den Speicher) ----------
	int selbsttest(const std::wstring& ordner) {
		std::string bericht;
		auto zeile = [&](const std::string& t) { bericht += t + "\r\n"; };
		const int B = 800, H = 600;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mTestSynchron = true;
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
			stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen())) {
			const std::string t = "Shader-Fehler:\r\n" + mShaderFehler;
			HANDLE d = CreateFileW((ordner + L"\\selbsttest.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, t.data(), DWORD(t.size()), &n, nullptr); CloseHandle(d); }
			abbauen(); return int(hr);
		}

		// Nur zur Fehlersuche: FREIELUPE_NUR_SCHRIFT=1 rechnet nur die Schrift-Kennzahlen (schnell, für Reihen von Versuchen)
		if (GetEnvironmentVariableW(L"FREIELUPE_NUR_SCHRIFT", nullptr, 0) > 0) {
			int fehl = 0, anz = 0;
			auto pr = [&](bool ok, const std::string& was) { anz++; if (!ok) fehl++; zeile((ok ? "OK     " : "FEHLER ") + was); };
			abbauen();
			schriftMasse(ordner, pr, zeile);
			abbauen();
			zeile(std::to_string(anz - fehl) + " von " + std::to_string(anz) + " Prüfungen bestanden.");
			HANDLE d = CreateFileW((ordner + L"\\selbsttest.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, "\xEF\xBB\xBF", 3, &n, nullptr); WriteFile(d, bericht.data(), DWORD(bericht.size()), &n, nullptr); CloseHandle(d); }
			return fehl;
		}

		// Testbild mit GDI: Schrift in zwei Größen, Umlaute, Ziffern, farbige Flächen, Verlauf wie ein Foto.
		std::vector<uint32_t> quelle(size_t(B) * H);
		{
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr);
			HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
			HGDIOBJ alt = SelectObject(dc, bmp);
			RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
			SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0));
			const wchar_t* text = L"Freie Lupe: Äpfel, Öl, Übung, Größe 0123456789";
			int y = 10;
			for (int px : { 12, 16, 24, 40 }) {
				HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Arial");
				HGDIOBJ af = SelectObject(dc, f); TextOutW(dc, 10, y, text, int(wcslen(text))); SelectObject(dc, af); DeleteObject(f);
				y += px + 14;
			}
			const COLORREF farben[] = { RGB(200, 0, 0), RGB(0, 150, 0), RGB(0, 0, 200), RGB(255, 200, 0) };
			for (int i = 0; i < 4; i++) { RECT q{ 10 + i * 90, 250, 90 + i * 90, 330 }; HBRUSH b = CreateSolidBrush(farben[i]); FillRect(dc, &q, b); DeleteObject(b); }
			{ // dunkle Fläche mit heller Schrift - wie eine Seite im dunklen Aussehen
				RECT q{ 400, 240, 790, 340 }; HBRUSH b = CreateSolidBrush(RGB(20, 20, 24)); FillRect(dc, &q, b); DeleteObject(b);
				SetTextColor(dc, RGB(240, 240, 240));
				HFONT f = CreateFontW(-28, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Arial");
				HGDIOBJ af = SelectObject(dc, f); TextOutW(dc, 410, 270, L"Dunkel: Äpfel 123", 17); SelectObject(dc, af); DeleteObject(f);
				SetTextColor(dc, RGB(0, 0, 0));
			}
			GdiFlush();
			memcpy(quelle.data(), bits, quelle.size() * 4);
			for (int yy = 360; yy < 560; yy++) for (int xx = 400; xx < 780; xx++) // "Foto": weicher Farbverlauf
				quelle[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t((xx - 400) * 255 / 380) << 16) | (uint32_t((yy - 360) * 255 / 200) << 8) | 0x60;
			for (auto& p : quelle) p |= 0xFF000000;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
		}
		schreibeBmp(ordner + L"\\quelle.bmp", (const uint8_t*)quelle.data(), B * 4, B, H);

		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		hr = quelleAnlegen(quelle.data());
		td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		if (SUCCEEDED(hr)) { const HRESULT h2 = d2dAufbauen(ziel); if (FAILED(h2)) zeile("       Direct2D-Aufbau fehlgeschlagen: " + std::to_string(long(h2))); }
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }

		// Ein Test-Mauszeiger wie von Windows geliefert (einfarbig, 16x16, Pfeil): prüft auch die Umwandlung.
		{
			DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME;
			si.Width = 16; si.Height = 32; si.Pitch = 2; si.HotSpot = { 0, 0 };
			uint8_t d[64]; memset(d, 0xFF, 32); memset(d + 32, 0x00, 32); // UND=1 überall: durchsichtig
			for (int yy = 0; yy < 12; yy++) for (int xx = 0; xx <= yy && xx < 16; xx++) {
				d[yy * 2 + xx / 8] &= uint8_t(~(0x80 >> (xx % 8)));                        // UND=0
				if (xx > 0 && xx < yy) d[32 + yy * 2 + xx / 8] |= uint8_t(0x80 >> (xx % 8)); // innen weiß
			}
			zeigerFormSetzen(d, si);
		}

		std::vector<uint32_t> bild(size_t(B) * H);
		auto lauf = [&](float ox, float oy, float z, int filter, int glaettung, float zg, POINT maus, const wchar_t* name) {
			rendern(ox, oy, z, maus, filter, glaettung, zg, zg > 0);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				for (int yy = 0; yy < H; yy++) memcpy(&bild[size_t(yy) * B], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, B * 4);
				mKontext->Unmap(lager, 0);
			}
			if (name) schreibeBmp(ordner + L"\\" + name + L".bmp", (const uint8_t*)bild.data(), B * 4, B, H);
			return bild;
		};
		auto kanal = [](uint32_t p, int k) { return int((p >> (k * 8)) & 0xFF); };
		int fehlschlaege = 0, pruefungen = 0;
		auto pruefe = [&](bool ok, const std::string& was) { pruefungen++; if (!ok) fehlschlaege++; zeile((ok ? "OK     " : "FEHLER ") + was); };
		auto txt = [](double v) { char b[32]; snprintf(b, sizeof b, "%.3f", v); return std::string(b); };
		const POINT keineMaus{ -1000, -1000 };

		{ // 0. Zeigerform aus dem Handle (GetCursorInfo/GetIconInfo): Pfeil und I-Strich werden gelesen und sehen verschieden aus. Gegenprobe: zweimal der Pfeil = gleich.
			const int vzAlt = gVektorZeiger.exchange(0);   // prüft den Bildweg; die Vektorformen prüft zfPruefung (zeigerform.inc)
			const POINT m{ 200, 150 };
			auto zeichneMit = [&](LPCWSTR id) { const bool ok = zeigerAusHandle(LoadCursorW(nullptr, id)); return std::make_pair(ok, lauf(150, 100, 2, 0, 0, 1, m, nullptr)); };
			const auto pf = zeichneMit(MAKEINTRESOURCEW(32512)), st = zeichneMit(MAKEINTRESOURCEW(32513)), pf2 = zeichneMit(MAKEINTRESOURCEW(32512));
			const auto ohne = lauf(150, 100, 2, 0, 0, 0, m, nullptr);
			size_t ps = 0, pp = 0, pz = 0; for (size_t i = 0; i < ohne.size(); i++) { ps += pf.second[i] != st.second[i]; pp += pf.second[i] != pf2.second[i]; pz += pf.second[i] != ohne[i]; }
			pruefe(pf.first && st.first && pz > 50 && ps > 50, "Zeigerform aus dem Handle: Pfeil und I-Strich gelesen (" + std::to_string(mFormInfo.Width) + " Px breit) und gezeichnet, " + std::to_string(ps) + " Pixel verschieden, Pfeil gegen ohne Zeiger " + std::to_string(pz));
			pruefe(pp == 0, "Gegenprobe Zeigerform aus dem Handle: zweimal der Pfeil ist pixelgleich (" + std::to_string(pp) + " Pixel verschieden)");
			{ // wieder der Test-Pfeil von oben (die weiteren Prüfungen erwarten ihn)
				DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME; si.Width = 16; si.Height = 32; si.Pitch = 2; si.HotSpot = { 0, 0 };
				uint8_t d[64]; memset(d, 0xFF, 32); memset(d + 32, 0x00, 32);
				for (int yy = 0; yy < 12; yy++) for (int xx = 0; xx <= yy && xx < 16; xx++) { d[yy * 2 + xx / 8] &= uint8_t(~(0x80 >> (xx % 8))); if (xx > 0 && xx < yy) d[32 + yy * 2 + xx / 8] |= uint8_t(0x80 >> (xx % 8)); }
				zeigerFormSetzen(d, si);
			}
			gVektorZeiger = vzAlt; mZfForm = 0;
		}

		// 1. Zoom 1, ohne Glättung: genau das Quellbild.
		auto z1 = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"zoom1");
		size_t gleich = 0; for (size_t i = 0; i < z1.size(); i++) gleich += (z1[i] | 0xFF000000) == quelle[i];
		pruefe(gleich == z1.size(), "Zoom 1-fach ist pixelgenau das Original (" + std::to_string(gleich) + " von " + std::to_string(z1.size()) + ")");

		// 2. Zoom 4 ohne Glättung: jedes Zielpixel ist das richtige Quellpixel. Gegenprobe: um 1 verschoben passt es NICHT.
		const float ox = 20, oy = 10, z = 4;
		auto aus = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"zoom4-aus");
		int treffer = 0, verschoben = 0, proben = 0;
		for (int yy = 1; yy < H; yy += 37) for (int xx = 1; xx < B; xx += 41) {
			const uint32_t soll = quelle[size_t(int(oy) + yy / 4) * B + int(ox) + xx / 4];
			const uint32_t daneben = quelle[size_t(int(oy) + yy / 4) * B + int(ox) + xx / 4 + 1];
			const uint32_t ist = aus[size_t(yy) * B + xx] | 0xFF000000;
			proben++; treffer += ist == soll; verschoben += (ist == daneben && soll != daneben);
		}
		pruefe(treffer == proben, "Zoom 4-fach trifft das richtige Quellpixel (" + std::to_string(treffer) + " von " + std::to_string(proben) + ")");
		pruefe(verschoben < proben / 4, "Gegenprobe: das Nachbarpixel passt nicht (" + std::to_string(verschoben) + " Zufallstreffer)");

		// 3. Glättung: ohne = Treppen aus 4x4-Blöcken, mit = weiche Übergänge. Gemessen im Schriftbereich.
		// Nur dort zählen, wo Schrift ist (im Original nicht weiß) - der weiße Grund ist überall gleich und sagt nichts.
		auto treppen = [&](const std::vector<uint32_t>& b) {
			size_t g = 0, n = 0;
			for (int yy = 0; yy < 220; yy++) for (int xx = 0; xx < B - 1; xx++) {
				if ((aus[size_t(yy) * B + xx] & 0xFFFFFF) == 0xFFFFFF && (aus[size_t(yy) * B + xx + 1] & 0xFFFFFF) == 0xFFFFFF) continue;
				n++; g += b[size_t(yy) * B + xx] == b[size_t(yy) * B + xx + 1];
			}
			return double(g) / double(n);
		};
		auto grautoene = [&](const std::vector<uint32_t>& b) { // wie viele verschiedene Grautöne an Schriftkanten
			bool da[256] = {}; int n = 0;
			for (int yy = 0; yy < 220; yy++) for (int xx = 0; xx < B; xx++) { int g = kanal(b[size_t(yy) * B + xx], 1); if (!da[g]) { da[g] = true; n++; } }
			return n;
		};
		auto schaerfe = [&](const std::vector<uint32_t>& b) { // mittlerer Helligkeitssprung zwischen Nachbarn
			double s = 0; size_t n = 0;
			for (int yy = 0; yy < 220; yy++) for (int xx = 0; xx < B - 1; xx++) { s += abs(kanal(b[size_t(yy) * B + xx], 1) - kanal(b[size_t(yy) * B + xx + 1], 1)); n++; }
			return s / double(n);
		};
		auto bil = lauf(ox, oy, z, 0, 1, 0, keineMaus, L"zoom4-bilinear");
		auto bik = lauf(ox, oy, z, 0, 2, 0, keineMaus, L"zoom4-bikubisch");
		const double tA = treppen(aus), tL = treppen(bil), tK = treppen(bik);
		zeile("       Anteil gleicher Nachbarpixel: aus " + txt(tA) + ", bilinear " + txt(tL) + ", bikubisch " + txt(tK));
		zeile("       Grautöne: aus " + std::to_string(grautoene(aus)) + ", bilinear " + std::to_string(grautoene(bil)) + ", bikubisch " + std::to_string(grautoene(bik)));
		zeile("       Kantenschärfe: aus " + txt(schaerfe(aus)) + ", bilinear " + txt(schaerfe(bil)) + ", bikubisch " + txt(schaerfe(bik)));
		pruefe(tA > 0.60, "Ohne Glättung sind 4x4-Treppen da (Gegenprobe zur Glättung)");
		pruefe(tL < tA / 2 && tK < tA / 2, "Bilinear und bikubisch glätten die Treppen (weniger als halb so viele gleiche Nachbarn)");
		pruefe(grautoene(bik) > grautoene(aus), "Bikubisch erzeugt Zwischentöne an Kanten");
		pruefe(schaerfe(bik) > schaerfe(bil), "Bikubisch ist schärfer als bilinear");

		// 4. Farbfilter.
		auto inv = lauf(ox, oy, z, 1, 0, 0, keineMaus, L"zoom4-invertiert");
		auto gr = lauf(ox, oy, z, 2, 0, 0, keineMaus, L"zoom4-grau");
		auto zw = lauf(ox, oy, z, 3, 0, 0, keineMaus, L"zoom4-zweifarbig");
		size_t invOk = 0, grauOk = 0, zwOk = 0, zwGelb = 0, zwBlau = 0;
		for (size_t i = 0; i < aus.size(); i++) {
			bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(inv[i], k) - (255 - kanal(aus[i], k))) <= 1;
			invOk += ok;
			grauOk += kanal(gr[i], 0) == kanal(gr[i], 1) && kanal(gr[i], 1) == kanal(gr[i], 2);
			const int r = kanal(zw[i], 2), g = kanal(zw[i], 1), bl = kanal(zw[i], 0);
			const bool gelb = r > 240 && g > 220 && bl < 40, blau = r < 10 && g < 30 && bl > 80 && bl < 100;
			zwGelb += gelb; zwBlau += blau; zwOk += gelb || blau || (bl <= 100 && r >= 0); // Übergänge liegen dazwischen
		}
		pruefe(invOk == aus.size(), "Invertiert: jedes Pixel ist genau umgekehrt");
		pruefe(grauOk == aus.size(), "Grau: Rot, Grün und Blau sind überall gleich");
		pruefe(zwBlau > aus.size() / 2 && zwGelb > aus.size() / 200, "Zweifarbig: weißer Grund wird blau, schwarze Schrift gelb (blau " +
			std::to_string(zwBlau * 100 / aus.size()) + " %, gelb " + std::to_string(zwGelb * 1000 / aus.size()) + " Promille)");
		pruefe(zwOk == aus.size(), "Zweifarbig: keine anderen Farben");
		{
			// Bei Zoom 1 liegen Quelle und Ziel deckungsgleich: Pixel der dunklen Fläche direkt vergleichen.
			auto zw1 = lauf(0, 0, 1, 3, 0, 0, keineMaus, L"zoom1-zweifarbig");
			size_t schriftHell = 0, schriftGelb = 0, grundDunkel = 0, grundBlau = 0;
			for (int yy = 245; yy < 335; yy++) for (int xx = 405; xx < 785; xx++) {
				const uint32_t q = quelle[size_t(yy) * B + xx], z1 = zw1[size_t(yy) * B + xx];
				const bool gelb = kanal(z1, 2) > 200 && kanal(z1, 0) < 60, blau = kanal(z1, 2) < 40 && kanal(z1, 0) > 60;
				if (kanal(q, 1) > 220) { schriftHell++; schriftGelb += gelb; }
				else if (kanal(q, 1) < 30) { grundDunkel++; grundBlau += blau; }
			}
			pruefe(schriftHell > 200 && schriftGelb * 10 >= schriftHell * 9, "Zweifarbig auf dunklem Grund: helle Schrift wird gelb (" +
				std::to_string(schriftGelb) + " von " + std::to_string(schriftHell) + ")");
			pruefe(grundDunkel > 10000 && grundBlau * 100 >= grundDunkel * 95, "Zweifarbig auf dunklem Grund: Hintergrund bleibt blau (" +
				std::to_string(grundBlau) + " von " + std::to_string(grundDunkel) + ")");
			// Gegenprobe: die alte Regel (nur nach Helligkeit) hätte hier den Hintergrund gelb gemacht.
			pruefe(grundDunkel > 0, "Gegenprobe: die dunkle Fläche ist im Testbild vorhanden");
		}
		size_t gleichNormal = 0; for (size_t i = 0; i < aus.size(); i++) gleichNormal += inv[i] == aus[i];
		pruefe(gleichNormal < aus.size() / 100, "Gegenprobe: Invertiert unterscheidet sich vom Original");

		// 4b. Einstellbares Farbpaar für "zweifarbig".
		{
			// Prüfung: liegt jedes Pixel auf der Strecke zwischen Grund- und Schriftfarbe (Toleranz 3)? Zählt solche Pixel.
			auto aufStrecke = [&](const std::vector<uint32_t>& b, uint32_t schrift, uint32_t grund) {
				size_t n = 0;
				for (uint32_t p : b) {
					// Anteil t (0 = Grund, 1 = Schrift) aus dem Kanal mit dem größten Unterschied bestimmen, dann alle Kanäle gegenprüfen.
					int bestK = 0, bestD = -1;
					for (int k = 0; k < 3; k++) { const int d = abs(int((schrift >> (16 - 8 * k)) & 0xFF) - int((grund >> (16 - 8 * k)) & 0xFF)); if (d > bestD) { bestD = d; bestK = k; } }
					const int sK = int((schrift >> (16 - 8 * bestK)) & 0xFF), gK = int((grund >> (16 - 8 * bestK)) & 0xFF);
					const double t = bestD == 0 ? 0.0 : double(kanal(p, 2 - bestK) - gK) / double(sK - gK);
					bool ok = t > -0.02 && t < 1.02;
					for (int k = 0; k < 3 && ok; k++) {
						const double soll = ((grund >> (16 - 8 * k)) & 0xFF) + t * (int((schrift >> (16 - 8 * k)) & 0xFF) - int((grund >> (16 - 8 * k)) & 0xFF));
						ok = std::fabs(kanal(p, 2 - k) - soll) <= 3.0;
					}
					n += ok;
				}
				return n;
			};
			auto anzahl = [&](const std::vector<uint32_t>& b, uint32_t farbe) { size_t n = 0; for (uint32_t p : b) n += (p & 0xFFFFFF) == farbe; return n; };
			lm_setzeZweifarbig(0x000000, 0xFFFFFF);
			auto sw = lauf(ox, oy, z, 3, 0, 0, keineMaus, L"zoom4-zweifarbig-schwarzweiss");
			lm_setzeZweifarbig(0x00FF00, 0xFF00FF);
			auto bunt = lauf(ox, oy, z, 3, 0, 0, keineMaus, L"zoom4-zweifarbig-gruenmagenta");
			lm_setzeZweifarbig(0xFFEB1A, 0x001459); // zurück auf Standard
			auto std1 = lauf(ox, oy, z, 3, 0, 0, keineMaus, nullptr);
			size_t graue = 0; for (uint32_t p : sw) graue += abs(kanal(p, 0) - kanal(p, 1)) <= 1 && abs(kanal(p, 1) - kanal(p, 2)) <= 1;
			pruefe(graue == sw.size(), "Zweifarbig Schwarz auf Weiß: nur Grautöne, keine anderen Farben (" + std::to_string(graue) + " von " + std::to_string(sw.size()) + ")");
			pruefe(anzahl(sw, 0xFFFFFF) > sw.size() / 2 && anzahl(sw, 0x000000) > sw.size() / 200,
				"Zweifarbig Schwarz auf Weiß: Grund rein weiß (" + std::to_string(anzahl(sw, 0xFFFFFF) * 100 / sw.size()) + " %), Schrift rein schwarz (" + std::to_string(anzahl(sw, 0x000000) * 1000 / sw.size()) + " Promille)");
			pruefe(anzahl(sw, 0x001459) == 0 && anzahl(sw, 0xFFEB1A) == 0, "Zweifarbig Schwarz auf Weiß: keine Standardfarben mehr");
			pruefe(aufStrecke(bunt, 0x00FF00, 0xFF00FF) == bunt.size(), "Zweifarbig Grün auf Magenta: jedes Pixel liegt zwischen genau diesen beiden Farben");
			pruefe(anzahl(bunt, 0xFF00FF) > bunt.size() / 2 && anzahl(bunt, 0x00FF00) > bunt.size() / 200, "Zweifarbig Grün auf Magenta: Grund und Schrift rein vorhanden");
			// Gegenproben: dieselbe Prüfung muss das falsche Bild ablehnen, und nach dem Zurücksetzen ist der Standard wieder da.
			pruefe(aufStrecke(zw, 0x00FF00, 0xFF00FF) < zw.size() / 100, "Gegenprobe: das Standardbild liegt NICHT zwischen Grün und Magenta (" + std::to_string(aufStrecke(zw, 0x00FF00, 0xFF00FF)) + " Zufallstreffer)");
			pruefe(aufStrecke(sw, 0xFFEB1A, 0x001459) < sw.size() / 100, "Gegenprobe: das Schwarz-Weiß-Bild liegt NICHT zwischen Gelb und Blau");
			size_t gleichStd = 0; for (size_t i = 0; i < zw.size(); i++) gleichStd += std1[i] == zw[i];
			pruefe(gleichStd == zw.size(), "Zweifarbig: nach lm_setzeZweifarbig(Standard) wieder pixelgleich zum ersten Lauf");
		}

		// 4c. Bildschirm-Auswahl (reine Funktion, erfundene Rechtecke wie in einer Mehrbildschirm-Anordnung).
		{
			struct Fall { int x, y, soll; };
			auto tabelle = [&](const std::vector<RECT>& r, const std::vector<Fall>& faelle, const std::string& name) {
				int treffer = 0, naivTreffer = 0;
				for (const auto& f : faelle) { treffer += waehleBildschirm(r.data(), int(r.size()), f.x, f.y) == f.soll; naivTreffer += f.soll == 0; }
				pruefe(treffer == int(faelle.size()), "Bildschirm-Auswahl " + name + " (" + std::to_string(treffer) + " von " + std::to_string(faelle.size()) + ")");
				return int(faelle.size()) - naivTreffer; // so viele Fälle würde "immer der erste Bildschirm" verfehlen
			};
			int verfehlt = 0;
			verfehlt += tabelle({ { 0, 0, 1920, 1080 }, { 1920, 0, 3840, 1080 } }, { { 100, 100, 0 }, { 1919, 50, 0 }, { 1920, 50, 1 }, { 3839, 1079, 1 } }, "nebeneinander");
			verfehlt += tabelle({ { 0, 0, 1920, 1080 }, { 0, 1080, 1920, 2160 } }, { { 10, 1079, 0 }, { 10, 1080, 1 }, { 1900, 2159, 1 } }, "übereinander");
			verfehlt += tabelle({ { -1920, 0, 0, 1080 }, { 0, 0, 2560, 1440 } }, { { -1, 5, 0 }, { 0, 5, 1 }, { -1920, 0, 0 }, { 2559, 1439, 1 } }, "negative Koordinaten links vom Hauptbildschirm");
			verfehlt += tabelle({ { 0, 0, 1000, 1000 }, { 1200, 0, 2200, 1000 } }, { { 500, 500, 0 }, { 1050, 500, 0 }, { 1100, 500, 1 }, { 1150, 500, 1 }, { 1200, 500, 1 } }, "Lücke dazwischen (Punkt in der Lücke: nächster)");
			verfehlt += tabelle({ { -1920, 0, 0, 1080 }, { 0, 0, 2560, 1440 } }, { { -5000, 500, 0 }, { 9000, 500, 1 }, { -100, -4000, 0 }, { 100, 9000, 1 } }, "Punkt außerhalb aller Bildschirme: nächster");
			pruefe(verfehlt >= 10, "Gegenprobe: \"immer der erste Bildschirm\" würde " + std::to_string(verfehlt) + " dieser Fälle verfehlen");
			pruefe(waehleBildschirm(nullptr, 0, 5, 5) == -1, "Bildschirm-Auswahl: leere Liste gibt -1");
		}

		// 4c2. Test-Simulation mehrerer Bildschirme (FREIELUPE_TEST_BILDSCHIRME): Text lesen, Liste ersetzen, Erfassungsbild zuschneiden, Änderungs-Rechtecke umrechnen.
		{
			auto gleich1 = [](RECT a, RECT b) { return EqualRect(&a, &b) != 0; };
			auto gleichR = [](const std::vector<RECT>& a, const std::vector<RECT>& b) { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); i++) if (!EqualRect(&a[i], &b[i])) return false; return true; };
			std::vector<RECT> t; const RECT hb{ 0, 0, 1280, 803 };
			pruefe(scheinParsen("2", hb, t) && gleichR(t, { { 0, 0, 640, 803 }, { 640, 0, 1280, 803 } }), "Schein-Bildschirme \"2\": linke und rechte Hälfte");
			pruefe(scheinParsen("2h", hb, t) && gleichR(t, { { 0, 0, 1280, 401 }, { 0, 401, 1280, 803 } }), "Schein-Bildschirme \"2h\": obere und untere Hälfte, lückenlos");
			pruefe(scheinParsen("3", RECT{ 100, 50, 400, 350 }, t) && gleichR(t, { { 100, 50, 200, 350 }, { 200, 50, 300, 350 }, { 300, 50, 400, 350 } }), "Schein-Bildschirme \"3\" auf einem Ausgang mit Ursprung (100, 50)");
			pruefe(scheinParsen("0,0,300,803;300, 0, 1280, 400", hb, t) && gleichR(t, { { 0, 0, 300, 803 }, { 300, 0, 1280, 400 } }), "Schein-Bildschirme als Liste von Rechtecken (relativ zur Ecke des Ausgangs)");
			pruefe(scheinParsen("0,0,300,300", RECT{ 1000, 500, 2000, 1500 }, t) && gleichR(t, { { 1000, 500, 1300, 800 } }), "Schein-Bildschirme: Listenwerte sind relativ zum Ausgang-Ursprung");
			const char* schlecht[] = { "", "1", "9", "0", "abc", "2x", "0,0,10,10", "0,0,2000,100", "0,0,640", "0,0,640,803;", ";0,0,640,803", "-5,0,640,803", "0,0,640,803,1", "0,0,640,803x", "2hh", "0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100;0,0,100,100" };
			int abgelehnt = 0; for (const char* x : schlecht) abgelehnt += !scheinParsen(x, hb, t) && t.empty();
			pruefe(abgelehnt == int(sizeof schlecht / sizeof *schlecht), "Schein-Bildschirme: ungültiger Text (leer, 1, 9, zu klein, außerhalb, kaputt, zu viele) wird abgelehnt (" + std::to_string(abgelehnt) + " von " + std::to_string(sizeof schlecht / sizeof *schlecht) + ")");
			pruefe(!scheinParsen("2", RECT{ 0, 0, 0, 0 }, t), "Schein-Bildschirme: leerer Ausgang gibt keine Teile");
			std::vector<RECT> hh; scheinParsen("2h", hb, hh); scheinParsen("2", hb, t);
			pruefe(!gleichR(t, hh), "Gegenprobe: \"2\" (nebeneinander) und \"2h\" (übereinander) geben verschiedene Teile");
			// Liste ersetzen: der Hauptbildschirm (enthält 0,0) wird ersetzt, andere bleiben, Reihenfolge bleibt
			std::vector<BildschirmInfo> L{ { 0, 1, { -1920, 0, 0, 1080 } }, { 0, 0, { 0, 0, 2560, 1440 } }, { 1, 0, { 2560, 0, 4480, 1080 } } };
			scheinAnwenden(L, "2");
			pruefe(L.size() == 4 && gleich1(L[0].rect ,RECT{ -1920, 0, 0, 1080 }) && L[0].schein == -1 && L[1].schein == 0 && L[2].schein == 1 && gleich1(L[1].rect ,RECT{ 0, 0, 1280, 1440 }) && gleich1(L[2].rect ,RECT{ 1280, 0, 2560, 1440 })
				&& L[2].adapter == 0 && L[2].ausgang == 0 && gleich1(L[2].echt ,RECT{ 0, 0, 2560, 1440 }) && L[3].adapter == 1 && L[3].schein == -1, "Schein-Bildschirme: nur der Hauptbildschirm wird ersetzt (Nachbar mit negativen Koordinaten und zweiter Adapter bleiben)");
			{ std::vector<RECT> r; for (const auto& b : L) r.push_back(b.rect);
			  pruefe(waehleBildschirm(r.data(), int(r.size()), 100, 5) == 1 && waehleBildschirm(r.data(), int(r.size()), 1279, 5) == 1 && waehleBildschirm(r.data(), int(r.size()), 1280, 5) == 2 && waehleBildschirm(r.data(), int(r.size()), -1, 5) == 0 && waehleBildschirm(r.data(), int(r.size()), 2560, 5) == 3, "Schein-Bildschirme: die Bildschirm-Auswahl trifft an den Nahtstellen den richtigen (-1 | 0 | 1279 | 1280 | 2560)"); }
			{ // Lupen-Bereich (16.11.): ersetzt genau den Ausgang, der ihn ganz enthält
				std::vector<BildschirmInfo> L2{ { 0, 0, { 0, 0, 2560, 1600 } }, { 0, 1, { 2560, 0, 4480, 1080 } } };
				const RECT erwB{ 1024, 0, 2560, 1600 }, erwE{ 0, 0, 2560, 1600 };
				pruefe(bereichAnwenden(L2, erwB) && L2.size() == 2 && L2[0].schein == 0 && EqualRect(&L2[0].rect, &erwB) && EqualRect(&L2[0].echt, &erwE) && L2[1].schein == -1,
					"Lupen-Bereich: der enthaltende Ausgang wird zum Bereich, der andere bleibt");
				std::vector<BildschirmInfo> L3{ { 0, 0, { 0, 0, 2560, 1600 } } };
				pruefe(!bereichAnwenden(L3, RECT{ 2000, 0, 3000, 1600 }) && L3[0].schein == -1 && !bereichAnwenden(L3, RECT{ 0, 0, 0, 0 }) && !bereichAnwenden(L3, RECT{ 0, 0, 10, 1600 }),
					"Gegenprobe Lupen-Bereich: über zwei Ausgänge, leer oder zu schmal ändert nichts");
				const RECT wahl[2] = { { 1024, 0, 2560, 1600 }, { 2560, 0, 4480, 1080 } };
				pruefe(waehleBildschirm(wahl, 2, 300, 800) == 0, "Lupen-Bereich: ein Punkt auf der Apps-Seite gehört zum Bereich (nächstgelegen), die Lupe bleibt dort");
			}
			{ // Nur ein Bildschirm (14.12.): alle anderen fallen aus der Liste; kein passender Eintrag oder leer = unverändert
				std::vector<BildschirmInfo> N{ { 0, 0, { 0, 0, 1920, 1080 } }, { 0, 1, { 1920, 0, 3840, 1080 } } };
				pruefe(nurAnwenden(N, RECT{ 1920, 0, 3840, 1080 }) && N.size() == 1 && N[0].ausgang == 1, "Nur-Bildschirm: nur der gewählte Bildschirm bleibt in der Liste");
				std::vector<BildschirmInfo> N2{ { 0, 0, { 0, 0, 1920, 1080 } }, { 0, 1, { 1920, 0, 3840, 1080 } } };
				pruefe(!nurAnwenden(N2, RECT{ 0, 0, 0, 0 }) && N2.size() == 2 && !nurAnwenden(N2, RECT{ 5000, 0, 6000, 1080 }) && N2.size() == 2 && !nurAnwenden(N2, RECT{ 100, 0, 1920, 1080 }) && N2.size() == 2,
					"Gegenprobe Nur-Bildschirm: leer, nicht angeschlossen oder falsche Lage ändert nichts (dann wie alle)");
				std::vector<BildschirmInfo> N3{ { 0, 0, { 0, 0, 1920, 1080 } }, { 0, 1, { 1920, 0, 3840, 1080 } } };
				bereichAnwenden(N3, RECT{ 1920, 0, 2880, 1080 });
				pruefe(nurAnwenden(N3, RECT{ 1920, 0, 3840, 1080 }) && N3.size() == 1 && N3[0].schein == 0 && N3[0].rect.right == 2880, "Nur-Bildschirm: ein Lupen-Bereich im gewählten Bildschirm bleibt erhalten");
			}
			{ std::vector<BildschirmInfo> M{ { 0, 0, { 0, 0, 1000, 800 } } }; scheinAnwenden(M, "kaputt"); pruefe(M.size() == 1 && M[0].schein == -1, "Gegenprobe: kaputter Text lässt die Liste unverändert"); }
			// Zuschneiden des Erfassungsbilds
			D3D11_BOX box{};
			pruefe(scheinBox({ 0, 0, 200, 100 }, { 100, 0, 200, 100 }, box) && box.left == 100 && box.top == 0 && box.right == 200 && box.bottom == 100 && box.front == 0 && box.back == 1, "Erfassung zuschneiden: rechte Hälfte als Box (100,0)-(200,100)");
			pruefe(scheinBox({ 1000, 500, 1200, 600 }, { 1100, 500, 1200, 600 }, box) && box.left == 100 && box.top == 0, "Erfassung zuschneiden: Ausgang mit Ursprung (1000, 500) - Box relativ zum Ausgang");
			pruefe(!scheinBox({ 0, 0, 200, 100 }, { 150, 0, 250, 100 }, box) && !scheinBox({ 0, 0, 200, 100 }, { 100, 0, 100, 100 }, box) && !scheinBox({ 0, 0, 200, 100 }, { -10, 0, 90, 100 }, box), "Gegenprobe: ein Teil, der aus dem Ausgang ragt oder leer ist, gibt keine Box");
			{ // wirklich auf der Grafikkarte (WARP): Pixel des Zuschnitts sind die richtigen Pixel des Ausgangs
				const int EB = 200, EH = 100; std::vector<uint32_t> ein(size_t(EB) * EH);
				for (int yy = 0; yy < EH; yy++) for (int xx = 0; xx < EB; xx++) ein[size_t(yy) * EB + xx] = 0xFF000000u | uint32_t(yy << 8) | uint32_t(xx);
				D3D11_TEXTURE2D_DESC sd{}; sd.Width = EB; sd.Height = EH; sd.MipLevels = 1; sd.ArraySize = 1; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1; sd.Usage = D3D11_USAGE_DEFAULT;
				D3D11_SUBRESOURCE_DATA sdat{ ein.data(), UINT(EB * 4), 0 };
				ID3D11Texture2D* qt = nullptr; ID3D11Texture2D* zt = nullptr; HRESULT h2 = mGeraet->CreateTexture2D(&sd, &sdat, &qt);
				D3D11_TEXTURE2D_DESC zd = sd; zd.Width = 100; zd.Usage = D3D11_USAGE_STAGING; zd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
				if (SUCCEEDED(h2)) h2 = mGeraet->CreateTexture2D(&zd, nullptr, &zt);
				pruefe(SUCCEEDED(h2), "Erfassung zuschneiden: Prüftexturen angelegt");
				if (SUCCEEDED(h2)) {
					const RECT altB = mBildschirm, altE = mEchtBildschirm; const int altS = mScheinNr;
					auto holePixel = [&](int px, int py) { D3D11_MAPPED_SUBRESOURCE m; uint32_t v = 0; if (SUCCEEDED(mKontext->Map(zt, 0, D3D11_MAP_READ, 0, &m))) { v = *(const uint32_t*)((const uint8_t*)m.pData + size_t(py) * m.RowPitch + size_t(px) * 4); mKontext->Unmap(zt, 0); } return v; };
					mEchtBildschirm = { 0, 0, EB, EH }; mBildschirm = { 100, 0, 200, 100 }; mScheinNr = 1;
					erfassungKopieren(qt, zt);
					const bool rechtsOk = holePixel(0, 0) == ein[100] && holePixel(99, 99) == ein[size_t(99) * EB + 199] && holePixel(37, 12) == ein[size_t(12) * EB + 137];
					mBildschirm = { 0, 0, 100, 100 }; mScheinNr = 0;
					erfassungKopieren(qt, zt);
					const bool linksOk = holePixel(0, 0) == ein[0] && holePixel(99, 99) == ein[size_t(99) * EB + 99] && holePixel(37, 12) == ein[size_t(12) * EB + 37];
					pruefe(rechtsOk && linksOk, "Erfassung zuschneiden (Grafikkarte): linker und rechter Schein-Bildschirm zeigen genau ihren Teil des Ausgangs");
					pruefe(holePixel(37, 12) != ein[size_t(12) * EB + 137], "Gegenprobe: der linke Zuschnitt zeigt NICHT die Pixel des rechten");
					mBildschirm = altB; mEchtBildschirm = altE; mScheinNr = altS;
				}
				freigeben(qt); freigeben(zt);
			}
			// Änderungs-Rechtecke
			{ std::vector<RECT> r{ { 10, 10, 50, 50 }, { 90, 20, 130, 60 }, { 300, 0, 400, 100 }, { 100, 0, 100, 80 }, { 130, 70, 150, 90 } };
			  aenderungenAnScheinAnpassen(r, 100, 0, 100, 100);   // Schein-Bildschirm rechts: (100,0)-(200,100)
			  pruefe(gleichR(r, { { 0, 20, 30, 60 }, { 30, 70, 50, 90 } }), "Änderungs-Rechtecke bei Schein-Bildschirm: verschoben, beschnitten, außerhalb und leere weggelassen");
			  std::vector<RECT> r2{ { 10, 10, 50, 50 } }; aenderungenAnScheinAnpassen(r2, 0, 0, 100, 100);
			  pruefe(gleichR(r2, { { 10, 10, 50, 50 } }), "Änderungs-Rechtecke bei Versatz 0: unverändert");
			  std::vector<RECT> r3{ { 10, 10, 50, 50 } }; aenderungenAnScheinAnpassen(r3, 100, 0, 100, 100);
			  pruefe(r3.empty(), "Gegenprobe: eine Änderung im linken Teil kommt rechts nicht an"); }
		}

		// 4d. Eigene Mausbewegung erkennen (Maus beim Fokus mitführen).
		{
			EigeneMausbewegung e;
			pruefe(!e.istEigen({ 100, 50 }), "Eigene Mausbewegung: ohne Merken ist jede Bewegung die des Benutzers");
			e.merke({ 100, 50 });
			pruefe(e.istEigen({ 100, 50 }), "Eigene Mausbewegung: Bewegung genau auf das gemerkte Ziel ist eigen");
			pruefe(!e.istEigen({ 100, 50 }), "Eigene Mausbewegung: die Marke gilt nur einmal");
			e.merke({ 100, 50 });
			pruefe(!e.istEigen({ 101, 50 }), "Gegenprobe: Bewegung neben das Ziel ist Benutzer-Bewegung");
			pruefe(!e.istEigen({ 100, 50 }), "Gegenprobe: nach einer fremden Bewegung ist die Marke gelöscht");
		}

		// 5. Mauszeiger: doppelt so groß wie der Zoom, Spitze genau an der Mausstelle.
		const POINT maus{ 120, 80 };
		auto mz = lauf(ox, oy, z, 0, 0, 2.0f, maus, L"zoom4-zeiger");
		const int sx = int((maus.x - ox) * z), sy = int((maus.y - oy) * z); // Spitze im Zielbild
		const float m = z * 2.0f;                                             // 8 Zielpixel je Zeiger-Pixel
		auto bei = [&](float zx, float zy) { return mz[size_t(sy + int(zy * m + m / 2)) * B + sx + int(zx * m + m / 2)]; };
		// Der Zeiger wird weich vergrößert: Kanten mischen leicht, darum mit kleiner Toleranz.
		auto hex = [](uint32_t v) { char b[16]; snprintf(b, sizeof b, "%06X", unsigned(v & 0xFFFFFF)); return std::string(b); };
		auto nah = [&](uint32_t a, uint32_t b, int tol) { for (int k = 0; k < 3; k++) if (abs(kanal(a, k) - kanal(b, k)) > tol) return false; return true; };
		const uint32_t spitze = bei(0, 5), innen = bei(3, 8), rechtsDaneben = bei(10, 3);
		const uint32_t hintergrund = aus[size_t(sy + int(3 * m + m / 2)) * B + sx + int(10 * m + m / 2)];
		pruefe(nah(spitze, 0, 40), "Zeiger: Rand ist schwarz an der richtigen Stelle (" + hex(spitze) + ")");
		pruefe(nah(innen, 0xFFFFFF, 40), "Zeiger: Inneres ist weiß (" + hex(innen) + ")");
		pruefe(nah(rechtsDaneben, hintergrund, 2), "Zeiger: außerhalb bleibt der Bildschirm sichtbar (" + hex(rechtsDaneben) + " gegen " + hex(hintergrund) + ")");
		pruefe(!nah(bei(-3, 5), 0, 40) || !nah(aus[size_t(sy + int(5 * m + m / 2)) * B + sx - int(3 * m) + int(m / 2)], 0, 40),
			"Gegenprobe: links neben dem Zeiger ist kein Zeiger-Schwarz");
		auto ohne = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
		size_t unterschied = 0; for (size_t i = 0; i < ohne.size(); i++) unterschied += ohne[i] != aus[i];
		pruefe(unterschied == 0, "Zeiger aus: Bild gleich wie ohne Zeiger");

		// 6. Rand: Ausschnitt ganz rechts unten, kein Lesen außerhalb, kein Absturz.
		auto rand = lauf(B - B / 8.0f, H - H / 8.0f, 8, 0, 2, 0, keineMaus, L"zoom8-rand");
		pruefe((rand[size_t(H - 1) * B + B - 1] | 0xFF000000) == quelle[size_t(H - 1) * B + B - 1], "Rand: letztes Pixel stimmt bei 8-fach");

		// 6b. Lesezeile (Direct2D): Streifen unten, Text in Schriftfarbe, Marke grün, darüber unverändert.
		{
			const int y0 = H - int(0.18f * H);
			lm_setzeLesezeile(L"", -1, -1);
			lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI");
			auto leer = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
			lm_setzeLesezeile(L"Lesezeile: Äpfel 123", 11, 5);
			auto mit = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"lesezeile");
			auto naheFarbe = [&](uint32_t p, int r, int g, int bl, int tol) { return abs(kanal(p, 2) - r) <= tol && abs(kanal(p, 1) - g) <= tol && abs(kanal(p, 0) - bl) <= tol; };
			size_t gelb = 0, gruen = 0, obenGleich = 0, obenAlle = 0, streifenGleichLeer = 0, streifenAnders = 0, streifenAlle = 0;
			for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
				const size_t i = size_t(yy) * B + xx;
				if (yy < y0) { obenAlle++; obenGleich += mit[i] == aus[i]; }
				else {
					streifenAlle++; streifenGleichLeer += leer[i] == aus[i]; streifenAnders += mit[i] != aus[i];
					if (yy >= y0 + 4) { gelb += naheFarbe(mit[i], 0xFF, 0xEB, 0x3B, 40); gruen += naheFarbe(mit[i], 0x2E, 0x7D, 0x32, 30); }
				}
			}
			pruefe(gelb > 500, "Lesezeile: Pixel in Schriftfarbe im Streifen (" + std::to_string(gelb) + ")");
			pruefe(gruen > 500, "Lesezeile: Pixel in Markierungsgrün (" + std::to_string(gruen) + ")");
			pruefe(obenGleich == obenAlle, "Lesezeile: über dem Streifen ist das Bild unverändert (" + std::to_string(obenGleich) + " von " + std::to_string(obenAlle) + ")");
			pruefe(streifenGleichLeer == streifenAlle && streifenAnders > 1000, "Gegenprobe: mit leerem Text ist der Streifen unverändert, mit Text nicht (" + std::to_string(streifenAnders) + " Pixel anders)");
			lm_setzeLesezeile(L"", -1, -1);
		}

		// 6c. Hinweis-Plakette der Lupen-Schicht (Direct2D): oben in der Mitte, Farben stimmen, außerhalb unverändert, leer/aus = Bild unverändert.
		{
			lm_setzeHinweis(nullptr, 0, 0);
			auto ohne = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
			lm_setzeHinweis(L"NVZoom-Befehle: Buchstabe drücken, H = Hilfe, Esc = zurück", 0xFFEB3B, 0x0B1F4D);
			auto mitH = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"hinweis");
			int rk[4] = {0, 0, 0, 0};
			const int sicht = lm_holeHinweis(rk);
			auto naheFarbe = [&](uint32_t p, int r, int g, int bl, int tol) { return abs(kanal(p, 2) - r) <= tol && abs(kanal(p, 1) - g) <= tol && abs(kanal(p, 0) - bl) <= tol; };
			size_t anders = 0, ausserhalbGleich = 0, ausserhalbAlle = 0, schrift = 0, grund = 0;
			for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
				const size_t i = size_t(yy) * B + xx;
				const bool drin = xx >= rk[0] && xx < rk[2] && yy >= rk[1] && yy < rk[3];
				if (drin) { anders += mitH[i] != ohne[i]; schrift += naheFarbe(mitH[i], 0xFF, 0xEB, 0x3B, 40); grund += naheFarbe(mitH[i], 0x0B, 0x1F, 0x4D, 12); }
				else { ausserhalbAlle++; ausserhalbGleich += mitH[i] == ohne[i]; }
			}
			const int mitte = (rk[0] + rk[2]) / 2;
			pruefe(sicht == 1 && rk[2] - rk[0] > 100 && rk[3] - rk[1] > 10 && rk[1] < H / 4, "Hinweis: gezeichnet, oben, mit Rechteck (" + std::to_string(rk[0]) + "," + std::to_string(rk[1]) + "," + std::to_string(rk[2]) + "," + std::to_string(rk[3]) + ")");
			pruefe(abs(mitte - B / 2) <= 2, "Hinweis: waagrecht in der Mitte (" + std::to_string(mitte) + " von " + std::to_string(B / 2) + ")");
			pruefe(schrift > 100 && grund > 1000, "Hinweis: Schrift- und Grundfarbe im Feld (" + std::to_string(schrift) + " / " + std::to_string(grund) + ")");
			pruefe(anders > 1000 && ausserhalbGleich == ausserhalbAlle, "Hinweis: außerhalb des Felds ist das Bild unverändert (" + std::to_string(ausserhalbGleich) + " von " + std::to_string(ausserhalbAlle) + ")");
			lm_setzeHinweis(L"", 0xFFEB3B, 0x0B1F4D);
			auto leerH = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
			pruefe(lm_holeHinweis(nullptr) == 0 && leerH == ohne, "Gegenprobe: leerer Hinweis = nichts gezeichnet, Bild gleich wie ohne");
			lm_setzeHinweis(L"Ein langer Hinweistext, der in der schmalen Ausgabe nur passt, wenn die Schrift kleiner wird.", 0xFFEB3B, 0x0B1F4D);
			auto langH = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
			int rl[4] = {0, 0, 0, 0}; const int sichtL = lm_holeHinweis(rl);
			pruefe(sichtL == 1 && rl[0] >= 0 && rl[2] <= B && rl[2] - rl[0] > B / 2, "Hinweis: zu langer Text wird verkleinert und bleibt in der Ausgabe (" + std::to_string(rl[0]) + ".." + std::to_string(rl[2]) + " von " + std::to_string(B) + ")");
			(void)langH;
			lm_setzeHinweis(nullptr, 0, 0);
		}

		// 6c. Fokus-Rahmen: Lage, Farbe, Dicke (in Ausgabe-Pixeln, unabhängig vom Zoom), Inneres unverändert, Filter färben nicht um.
		{
			auto leereFarbe = [&](const std::vector<uint32_t>& b, uint32_t f) { size_t n = 0; for (uint32_t p : b) n += (p & 0xFFFFFF) == f; return n; };
			// Zählt Pixel, die nicht stimmen: im Ring (außen = innen + d) genau die Farbe, überall sonst gleich wie das Bild ohne Rahmen.
			auto ringFehler = [&](const std::vector<uint32_t>& mitR, const std::vector<uint32_t>& basis, int il, int it, int ir, int ib, int d, uint32_t f) {
				size_t fehler = 0;
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const size_t i = size_t(yy) * B + xx;
					const bool aussen = xx >= il - d && xx < ir + d && yy >= it - d && yy < ib + d;
					const bool innen = xx >= il && xx < ir && yy >= it && yy < ib;
					if (aussen && !innen) fehler += (mitR[i] & 0xFFFFFF) != f;
					else fehler += mitR[i] != basis[i];
				}
				return fehler;
			};
			// Länge der Farbläufe von der Innenkante nach außen, auf allen vier Seiten (Mitte jeder Seite).
			auto lauf4 = [&](const std::vector<uint32_t>& mitR, int il, int it, int ir, int ib, uint32_t f, int out[4]) {
				const int mx = (il + ir) / 2, my = (it + ib) / 2;
				auto istF = [&](int x, int y) { return x >= 0 && x < B && y >= 0 && y < H && (mitR[size_t(y) * B + x] & 0xFFFFFF) == f; };
				int n;
				n = 0; while (istF(il - 1 - n, my)) n++; out[0] = n;
				n = 0; while (istF(ir + n, my)) n++; out[1] = n;
				n = 0; while (istF(mx, it - 1 - n)) n++; out[2] = n;
				n = 0; while (istF(mx, ib + n)) n++; out[3] = n;
			};
			auto rahmenBild = [&](const RECT& r, int d, uint32_t f, float zz, float oxx, float oyy, int filter, const wchar_t* name) {
				lm_setzeFokusRahmenAussehen(f, float(d));
				lm_setzeFokusRahmen(r.left, r.top, r.right, r.bottom);
				auto b = lauf(oxx, oyy, zz, filter, 0, 0, keineMaus, name);
				lm_setzeFokusRahmen(0, 0, 0, 0);
				return b;
			};
			const uint32_t MAG = 0xFF00FF;
			struct Fall { const char* name; float zz, oxx, oyy; RECT r; int d; const wchar_t* bmp; };
			const Fall faelle[] = {
				{ "Zoom 4", 4, 20, 10, { 100, 60, 180, 120 }, 4, L"fokusrahmen-zoom4" },
				{ "Zoom 2", 2, 20, 10, { 100, 60, 180, 120 }, 4, L"fokusrahmen-zoom2" },
				{ "Zoom 8", 8, 90, 50, { 95, 55, 105, 65 }, 4, L"fokusrahmen-zoom8" },
				{ "Zoom 4, Dicke 7", 4, 20, 10, { 100, 60, 180, 120 }, 7, L"fokusrahmen-dicke7" },
			};
			std::vector<uint32_t> bildZoom4;
			for (const auto& fa : faelle) {
				auto basis = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, nullptr);
				auto mitR = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, fa.bmp);
				const int il = int((fa.r.left - fa.oxx) * fa.zz), it = int((fa.r.top - fa.oyy) * fa.zz), ir = int((fa.r.right - fa.oxx) * fa.zz), ib = int((fa.r.bottom - fa.oyy) * fa.zz);
				int l4[4]; lauf4(mitR, il, it, ir, ib, MAG, l4);
				const size_t ringSoll = size_t(ir - il + 2 * fa.d) * (ib - it + 2 * fa.d) - size_t(ir - il) * (ib - it);
				const std::string n = fa.name;
				pruefe(leereFarbe(basis, MAG) == 0, "Fokus-Rahmen " + n + ": Ausgangsbild ohne Rahmen enthält die Rahmenfarbe nirgends");
				pruefe(l4[0] == fa.d && l4[1] == fa.d && l4[2] == fa.d && l4[3] == fa.d,
					"Fokus-Rahmen " + n + ": Dicke " + std::to_string(fa.d) + " Pixel auf allen vier Seiten (links " + std::to_string(l4[0]) + ", rechts " + std::to_string(l4[1]) + ", oben " + std::to_string(l4[2]) + ", unten " + std::to_string(l4[3]) + ")");
				pruefe(ringFehler(mitR, basis, il, it, ir, ib, fa.d, MAG) == 0 && leereFarbe(mitR, MAG) == ringSoll,
					"Fokus-Rahmen " + n + ": Ring genau an der erwarteten Stelle in Magenta (" + std::to_string(ringSoll) + " Pixel), Inneres und Umgebung unverändert");
				pruefe(ringFehler(mitR, basis, il, it, ir, ib, fa.d + 1, MAG) > 0,
					"Gegenprobe " + n + ": ein um 1 dickerer Soll-Rahmen passt NICHT (" + std::to_string(ringFehler(mitR, basis, il, it, ir, ib, fa.d + 1, MAG)) + " Pixel falsch)");
				if (fa.zz == 4 && fa.d == 4) bildZoom4 = mitR;
			}
			{ // Filter berühren den Rahmen nicht: invertiert und zweifarbig lassen Magenta stehen, das Innere ist umgefärbt.
				const Fall& fa = faelle[0];
				const int il = int((fa.r.left - fa.oxx) * fa.zz), it = int((fa.r.top - fa.oyy) * fa.zz), ir = int((fa.r.right - fa.oxx) * fa.zz), ib = int((fa.r.bottom - fa.oyy) * fa.zz);
				for (int filter : { 1, 3 }) {
					const wchar_t* bmp = filter == 1 ? L"fokusrahmen-invertiert" : L"fokusrahmen-zweifarbig";
					auto basis = lauf(fa.oxx, fa.oyy, fa.zz, filter, 0, 0, keineMaus, nullptr);
					auto mitR = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, filter, bmp);
					const std::string n = filter == 1 ? "invertiert" : "zweifarbig";
					pruefe(ringFehler(mitR, basis, il, it, ir, ib, fa.d, MAG) == 0, "Fokus-Rahmen mit Filter " + n + ": Rahmen bleibt genau Magenta, Rest wie der gefilterte Bildschirm");
				}
				// Gegenprobe: das invertierte Bild ohne Rahmen hat Magenta nicht zu Grün gemacht - ein Rahmen, der mitgefiltert würde, wäre 0x00FF00.
				auto invMit = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 1, nullptr);
				pruefe(leereFarbe(invMit, 0x00FF00) == 0, "Gegenprobe: bei Filter invertiert erscheint kein umgekehrtes Grün (0x00FF00) als Rahmen");
			}
			{ // Farbe ist einstellbar
				const Fall& fa = faelle[0];
				const int il = int((fa.r.left - fa.oxx) * fa.zz), it = int((fa.r.top - fa.oyy) * fa.zz), ir = int((fa.r.right - fa.oxx) * fa.zz), ib = int((fa.r.bottom - fa.oyy) * fa.zz);
				auto basis = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, nullptr);
				auto orange = rahmenBild(fa.r, fa.d, 0xFF8000, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				pruefe(ringFehler(orange, basis, il, it, ir, ib, fa.d, 0xFF8000) == 0 && leereFarbe(orange, MAG) == 0, "Fokus-Rahmen: Farbe einstellbar (Orange statt Magenta)");
			}
			{ // Mehrere Bildschirme: dasselbe Objekt, Desktop um (1000, 500) verschoben, Bildschirm ebenso - pixelgleiches Bild.
				const Fall& fa = faelle[0];
				const RECT alt = mBildschirm;
				mBildschirm = { 1000, 500, 1000 + B, 500 + H };
				const RECT r2{ fa.r.left + 1000, fa.r.top + 500, fa.r.right + 1000, fa.r.bottom + 500 };
				auto versetzt = rahmenBild(r2, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				auto falsch = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr); // Objekt liegt auf diesem Bildschirm gar nicht
				mBildschirm = alt;
				size_t gleichV = 0; for (size_t i = 0; i < versetzt.size(); i++) gleichV += versetzt[i] == bildZoom4[i];
				pruefe(gleichV == versetzt.size(), "Fokus-Rahmen bei Bildschirm-Ursprung (1000, 500): wird relativ zum Bildschirm umgerechnet, pixelgleich");
				pruefe(leereFarbe(falsch, MAG) == 0, "Gegenprobe: ein Objekt außerhalb des aktuellen Bildschirms zeichnet keinen Rahmen");
			}
			{ // Kein Rahmen / außerhalb des Ausschnitts / teilweise außerhalb
				const Fall& fa = faelle[0];
				auto basis = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, nullptr);
				auto ohneRahmen = rahmenBild({ 0, 0, 0, 0 }, 4, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				auto leerBreit = rahmenBild({ 100, 60, 100, 120 }, 4, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				auto leerHoch = rahmenBild({ 100, 60, 180, 60 }, 4, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				auto draussen = rahmenBild({ 700, 500, 780, 560 }, 4, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
				pruefe(ohneRahmen == basis && leerBreit == basis && leerHoch == basis, "Fokus-Rahmen: rechts<=links, unten<=oben oder (0,0,0,0) zeichnet nichts");
				pruefe(draussen == basis, "Fokus-Rahmen: Objekt außerhalb des sichtbaren Ausschnitts erscheint nicht");
				const RECT teil{ 0, 60, 60, 120 }; // linke Kante liegt links vom Ausschnitt
				auto angeschnitten = rahmenBild(teil, 4, MAG, fa.zz, fa.oxx, fa.oyy, 0, L"fokusrahmen-angeschnitten");
				const int ir = int((teil.right - fa.oxx) * fa.zz), it = int((teil.top - fa.oyy) * fa.zz), ib = int((teil.bottom - fa.oyy) * fa.zz);
				pruefe(ringFehler(angeschnitten, basis, int((teil.left - fa.oxx) * fa.zz), it, ir, ib, 4, MAG) == 0 && leereFarbe(angeschnitten, MAG) > 500,
					"Fokus-Rahmen: teilweise außerhalb - sichtbarer Teil des Rings stimmt, nichts sonst");
			}
			{ // Reihenfolge: Rahmen liegt UNTER dem eigenen Zeiger und UNTER der Lesezeile.
				const Fall& fa = faelle[0];
				const int il = int((fa.r.left - fa.oxx) * fa.zz);
				const POINT m2{ 99, 70 }; // Zeigerspitze steht in der linken Rahmenkante
				const int sx = int((m2.x - fa.oxx) * fa.zz), sy = int((m2.y - fa.oyy) * fa.zz);
				lm_setzeFokusRahmenAussehen(MAG, 4); lm_setzeFokusRahmen(fa.r.left, fa.r.top, fa.r.right, fa.r.bottom);
				auto mitZ = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 2.0f, m2, L"fokusrahmen-zeiger");
				lm_setzeFokusRahmen(0, 0, 0, 0);
				const uint32_t amZeiger = mitZ[size_t(sy + 5 * 8 + 4) * B + sx + 1];       // Zeiger-Schwarz mitten in der Kante
				const uint32_t darunter = mitZ[size_t(sy + 12 * 8 + 8) * B + sx + 1];      // unterhalb des Zeigers: Rahmen sichtbar
				pruefe(sx + 1 >= il - 4 && sx + 1 < il && nah(amZeiger, 0, 40) && (darunter & 0xFFFFFF) == MAG, "Fokus-Rahmen liegt unter dem eigenen Zeiger (Zeiger " + hex(amZeiger) + ", Rahmen darunter " + hex(darunter) + ")");
				// Lesezeile: Objekt reicht in den Streifen (ab y = 492); dort darf kein Magenta zu sehen sein.
				const RECT lang{ 100, 100, 180, 140 };
				lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI");
				lm_setzeLesezeile(L"Lesezeile über dem Rahmen", -1, -1);
				auto lzOhne = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, nullptr);
				lm_setzeFokusRahmenAussehen(MAG, 4); lm_setzeFokusRahmen(lang.left, lang.top, lang.right, lang.bottom);
				auto lzMit = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, L"fokusrahmen-lesezeile");
				lm_setzeFokusRahmen(0, 0, 0, 0); lm_setzeLesezeile(L"", -1, -1);
				const int y0 = H - int(0.18f * H);
				size_t imStreifenGleich = 0, imStreifenAlle = 0, ueberStreifenMagenta = 0;
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const size_t i = size_t(yy) * B + xx;
					if (yy >= y0) { imStreifenAlle++; imStreifenGleich += lzMit[i] == lzOhne[i]; }
					else ueberStreifenMagenta += (lzMit[i] & 0xFFFFFF) == MAG;
				}
				pruefe(imStreifenGleich == imStreifenAlle && ueberStreifenMagenta > 500, "Fokus-Rahmen liegt unter der Lesezeile (Streifen unverändert, Rahmen darüber sichtbar: " + std::to_string(ueberStreifenMagenta) + " Pixel)");
				size_t imStreifenMagenta = 0; for (int yy = y0; yy < H; yy++) for (int xx = 0; xx < B; xx++) imStreifenMagenta += (lzMit[size_t(yy) * B + xx] & 0xFFFFFF) == MAG;
				pruefe(imStreifenMagenta == 0, "Gegenprobe: im Lesezeilen-Streifen steht kein Magenta");
			}
			{ // Art des Fokus-Rahmens: Block (halbdurchsichtig über dem Objekt) und Unterstrich (Balken unter der Unterkante)
				pruefe(lm_holeFokusRahmenArt() == 0, "Fokus-Rahmen-Art: Standard ist 0 (Rahmen)");
				lm_setzeFokusRahmenArt(7); const int ungueltigOben = lm_holeFokusRahmenArt();
				lm_setzeFokusRahmenArt(-1); const int ungueltigUnten = lm_holeFokusRahmenArt();
				lm_setzeFokusRahmenArt(2); const int zwei = lm_holeFokusRahmenArt();
				lm_setzeFokusRahmenArt(7); const int ungueltigNachZwei = lm_holeFokusRahmenArt();
				pruefe(ungueltigOben == 0 && ungueltigUnten == 0 && zwei == 2 && ungueltigNachZwei == 0, "Fokus-Rahmen-Art: ungültige Werte (7, -1) werden zu 0 (Rahmen)");
				for (int fi : { 0, 3 }) {
					const Fall& fa = faelle[fi];
					const int il = int((fa.r.left - fa.oxx) * fa.zz), it = int((fa.r.top - fa.oyy) * fa.zz), ir = int((fa.r.right - fa.oxx) * fa.zz), ib = int((fa.r.bottom - fa.oyy) * fa.zz);
					const std::string n = fa.name;
					auto basis = lauf(fa.oxx, fa.oyy, fa.zz, 0, 0, 0, keineMaus, nullptr);
					lm_setzeFokusRahmenArt(0);
					auto ring = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
					lm_setzeFokusRahmenArt(1);
					auto block = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, fi == 0 ? L"fokusrahmen-block" : nullptr);
					lm_setzeFokusRahmenArt(2);
					auto strich = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, fi == 0 ? L"fokusrahmen-unterstrich" : nullptr);
					lm_setzeFokusRahmenArt(0);
					auto wieder = rahmenBild(fa.r, fa.d, MAG, fa.zz, fa.oxx, fa.oyy, 0, nullptr);
					pruefe(wieder == ring && (fi != 0 || ring == bildZoom4), "Fokus-Rahmen-Art 0 (Rahmen) " + n + ": pixelgleich wie vorher, auch nach Block und Unterstrich");
					// Block: außerhalb des Objekts unverändert, innen gemischt (62 % Bild + 38 % Rahmenfarbe), kein reines Magenta, kein Ring
					size_t aussenFehler = 0, innenFehler = 0, innenAlle = 0, reinMag = 0;
					int gMinB = 255, gMaxB = 0, gMinK = 255, gMaxK = 0;
					const float dk = RAHMEN_BLOCK_DECKKRAFT;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const size_t i = size_t(yy) * B + xx;
						const bool innen = xx >= il && xx < ir && yy >= it && yy < ib;
						if (!innen) { aussenFehler += block[i] != basis[i]; continue; }
						innenAlle++;
						reinMag += (block[i] & 0xFFFFFF) == MAG;
						const int sh[3] = { 16, 8, 0 }, mg[3] = { 255, 0, 255 };
						bool ok = true;
						for (int c = 0; c < 3; c++) {
							const int bw = int((basis[i] >> sh[c]) & 0xFF), kw = int((block[i] >> sh[c]) & 0xFF);
							const float soll = bw * (1.0f - dk) + mg[c] * dk;
							ok &= std::fabs(float(kw) - soll) <= 3.0f;
						}
						innenFehler += !ok;
						const int gB = int((basis[i] >> 8) & 0xFF), gK = int((block[i] >> 8) & 0xFF);
						gMinB = std::min(gMinB, gB); gMaxB = std::max(gMaxB, gB); gMinK = std::min(gMinK, gK); gMaxK = std::max(gMaxK, gK);
					}
					pruefe(aussenFehler == 0 && innenAlle > 1000, "Fokus-Rahmen-Art Block " + n + ": außerhalb des Objekts bleibt jedes Pixel unverändert (" + std::to_string(aussenFehler) + " abweichend)");
					pruefe(innenFehler == 0, "Fokus-Rahmen-Art Block " + n + ": innen ist jedes Pixel zu 38 % mit der Rahmenfarbe gemischt (" + std::to_string(innenFehler) + " von " + std::to_string(innenAlle) + " falsch)");
					pruefe(gMaxB - gMinB > 100 && (gMaxK - gMinK) * 2 >= (gMaxB - gMinB), "Fokus-Rahmen-Art Block " + n + ": Schrift darunter bleibt lesbar (Helligkeitsspanne Grün " + std::to_string(gMaxK - gMinK) + " von " + std::to_string(gMaxB - gMinB) + ")");
					pruefe(reinMag == 0 && leereFarbe(block, MAG) == 0 && block != ring && block != basis, "Gegenprobe Block " + n + ": kein deckendes Magenta, Bild ist weder das Rahmen-Bild noch das Ausgangsbild");
					// Unterstrich: genau ein Balken (Breite des Objekts, Dicke d) direkt unter der Unterkante, sonst alles unverändert
					size_t strichFehler = 0, strichMag = 0, obenMag = 0;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const size_t i = size_t(yy) * B + xx;
						const bool balken = xx >= il && xx < ir && yy >= ib && yy < ib + fa.d;
						if (balken) { strichMag += (strich[i] & 0xFFFFFF) == MAG; strichFehler += (strich[i] & 0xFFFFFF) != MAG; }
						else strichFehler += strich[i] != basis[i];
						if (yy <= it && (strich[i] & 0xFFFFFF) == MAG) obenMag++;
					}
					pruefe(strichFehler == 0 && strichMag == size_t(ir - il) * fa.d, "Fokus-Rahmen-Art Unterstrich " + n + ": nur ein Balken " + std::to_string(ir - il) + " x " + std::to_string(fa.d) + " Pixel unter der Unterkante, alles andere unverändert (" + std::to_string(strichFehler) + " Fehler)");
					pruefe(obenMag == 0 && leereFarbe(strich, MAG) == strichMag && strich != ring && strich != block && strich != basis, "Gegenprobe Unterstrich " + n + ": kein Magenta an der Oberkante oder darüber, Bild weder Rahmen noch Block");
				}
				lm_setzeFokusRahmenArt(0);
			}
			lm_setzeFokusRahmenAussehen(0xFF00FF, 4); // Standard
		}

		// 6d. Sanftes Gleiten: reine Rechnung Zeit -> Position.
		{
			const double D = 150;
			pruefe(gleitPosition(100, 700, 0, D) == 100.0f && gleitPosition(100, 700, D, D) == 700.0f, "Gleiten: Start- und Endwert exakt (100 bei 0 ms, 700 bei 150 ms)");
			pruefe(gleitPosition(100, 700, -5, D) == 100.0f && gleitPosition(100, 700, 1000, D) == 700.0f, "Gleiten: vor dem Start der Startwert, nach Ablauf der Endwert");
			bool monoton = true, innen = true; float vor = 100;
			for (int ms = 0; ms <= 150; ms++) { const float p = gleitPosition(100, 700, ms, D); monoton &= p >= vor; innen &= p >= 100 && p <= 700; vor = p; }
			bool monotonRunter = true; vor = 700;
			for (int ms = 0; ms <= 150; ms++) { const float p = gleitPosition(700, 100, ms, D); monotonRunter &= p <= vor; vor = p; }
			pruefe(monoton && monotonRunter && innen, "Gleiten: monoton in beide Richtungen und nie über Start oder Ziel hinaus");
			pruefe(gleitPosition(100, 700, 0, 0) == 700.0f && gleitPosition(100, 700, 0, -10) == 700.0f, "Gleiten: bei 0 ms Dauer sofort am Ziel");
			const float halb = gleitPosition(0, 1000, 75, D);
			pruefe(halb > 800.0f && halb < 900.0f, "Gleiten: Ease-out - zur Hälfte der Zeit schon über 80 % des Wegs (" + txt(halb) + " von 1000)");
			pruefe(!(halb > 450.0f && halb < 550.0f), "Gegenprobe: ein lineares Gleiten läge bei 500, nicht bei " + txt(halb));
			pruefe(gleitPosition(100, 700, 1, D) > 100.0f && gleitPosition(100, 700, 1, D) < 700.0f, "Gegenprobe: kurz nach dem Start weder Start noch Ziel");
			// Maus-Verfolgung bleibt unmittelbar: ohne Fokus-Gleiten ist mitten in der Zeit schon das Ziel erreicht.
			pruefe(sichtPosition(false, 100, 700, 10, D) == 700.0f && sichtPosition(true, 100, 700, 10, D) < 700.0f, "Maus-Verfolgung: sofort am Ziel, Fokus-Verfolgung: noch unterwegs");
		}

		// 6d2. Leerlauf: "muss ich zeichnen?" als reine Entscheidung (jeder Grund einzeln, dazu die Gegenprobe "nichts los").
		{
			const ZeichenLage ruhe;
			pruefe(!mussZeichnen(ruhe), "Leerlauf: nichts geändert -> nicht zeichnen");
			ZeichenLage l;
			l = ruhe; l.neuesBild = true;           pruefe(mussZeichnen(l), "Leerlauf: neues Desktop-Bild (oder Zeigerbewegung/-form von DDA) -> zeichnen");
			{
				const std::vector<RECT> weit{ RECT{ 3000, 1800, 3100, 1900 } }, nah{ RECT{ 1000, 600, 1010, 610 } }, rand{ RECT{ 1500, 600, 1520, 610 } };
				// Ansicht: Zoom 4, Ausgabe 3840 x 2160 -> Ausschnitt 960 x 540 ab (500, 300)
				pruefe(!aenderungImBlick(weit, false, 500, 300, 4, 3840, 2160, 96) && aenderungImBlick(nah, false, 500, 300, 4, 3840, 2160, 96),
					"Nur im Blick zeichnen: Änderung weit weg (3000,1800) -> nicht neu zeichnen; Änderung im Ausschnitt -> neu zeichnen");
				pruefe(aenderungImBlick(rand, false, 500, 300, 4, 3840, 2160, 96) && !aenderungImBlick(rand, false, 500, 300, 4, 3840, 2160, 0) && aenderungImBlick({}, true, 500, 300, 4, 3840, 2160, 0) && !aenderungImBlick({}, false, 500, 300, 4, 3840, 2160, 96),
					"Nur im Blick zeichnen: knapp außerhalb (im Rand der Nachbarschaft) -> zeichnen, ohne Rand nicht; 'alles geändert' -> zeichnen; keine Änderung -> nicht");
			}
			l = ruhe; l.mausBewegt = true;          pruefe(mussZeichnen(l), "Leerlauf: Maus bewegt -> zeichnen");
			l = ruhe; l.ansichtBewegt = true;       pruefe(mussZeichnen(l), "Leerlauf: Ansicht (Ursprung/Zoom) bewegt -> zeichnen");
			l = ruhe; l.gleitenAktiv = true;        pruefe(mussZeichnen(l), "Leerlauf: Gleiten läuft -> zeichnen");
			l = ruhe; l.einstellungGeaendert = true; pruefe(mussZeichnen(l), "Leerlauf: Setzer-Funktion hat etwas geändert -> zeichnen");
			l = ruhe; l.bildAnforderung = true;     pruefe(mussZeichnen(l), "Leerlauf: Bildanforderung offen -> zeichnen");
			l = ruhe; l.neuAufgebaut = true;        pruefe(mussZeichnen(l), "Leerlauf: Fenster/Ansicht/Bildschirm neu aufgebaut -> zeichnen");
			l = ruhe; l.finderAktiv = true;         pruefe(mussZeichnen(l), "Leerlauf: Zeiger-Finder läuft (oder muss noch gelöscht werden) -> zeichnen");
			l = ruhe; l.wiederholungFaellig = true; pruefe(mussZeichnen(l), "Leerlauf: Sicherheitsnetz (1 s ohne Bild) -> zeichnen");
			// Gegenprobe: der Schmutz-Zähler steigt bei JEDER Setzer-Funktion (sonst bliebe eine Änderung unsichtbar).
			bool alleSetzer = true;
			auto steigt = [&](const char* name, auto aufruf) { const uint32_t v = gSchmutz.load(); aufruf(); if (gSchmutz.load() == v) { alleSetzer = false; zeile(std::string("       Setzer ohne Schmutz-Zähler: ") + name); } };
			steigt("lm_setzeZoom", [] { lm_setzeZoom(gZoom.load()); });
			steigt("lm_setzeFilter", [] { lm_setzeFilter(gFilter.load()); });
			steigt("lm_setzeGlaettung", [] { lm_setzeGlaettung(gGlaettung.load()); });
			steigt("lm_setzeZeigerGroesse", [] { lm_setzeZeigerGroesse(gZeigerGroesse.load()); });
			steigt("lm_setzeFokus", [] { lm_setzeFokus(gFokusX.load(), gFokusY.load()); });
			steigt("lm_setzeLesezeile", [] { lm_setzeLesezeile(L"", -1, -1); });
			steigt("lm_setzeLesezeilenAussehen", [] { lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI"); });
			steigt("lm_mausInDieAnsicht", [] { lm_mausInDieAnsicht(); gMausInAnsicht = false; });
			steigt("lm_setzeMausMitfuehren", [] { lm_setzeMausMitfuehren(gMausMitfuehren.load() ? 1 : 0); });
			steigt("lm_setzeZweifarbig", [] { lm_setzeZweifarbig(gZweiSchrift.load(), gZweiGrund.load()); });
			steigt("lm_setzeFokusRahmen", [] { RECT r; { std::lock_guard<std::mutex> g(gRahmenSperre); r = gRahmenRect; } lm_setzeFokusRahmen(r.left, r.top, r.right, r.bottom); });
			steigt("lm_setzeFokusRahmenAussehen", [] { lm_setzeFokusRahmenAussehen(0xFF00FF, 4); });
			steigt("lm_setzeFokusRahmenArt", [] { lm_setzeFokusRahmenArt(lm_holeFokusRahmenArt()); });
			steigt("lm_setzeGleiten", [] { lm_setzeGleiten(gGleitenMs.load()); });
			steigt("lm_setzeMausVerfolgung", [] { lm_setzeMausVerfolgung(gMausModus.load(), gMausRand.load()); });
			steigt("lm_setzeAusnahmen", [] { lm_setzeAusnahmen(nullptr, 0); });
			steigt("lm_setzeAnsicht", [] { lm_setzeAnsicht(gAnsichtArt.load(), gAnsichtAnteil.load()); });
			steigt("lm_setzeFarbanpassung", [] { lm_setzeFarbanpassung(gFaHelligkeit.load(), gFaKontrast.load(), gFaSaettigung.load()); });
			steigt("lm_setzeToenung", [] { lm_setzeToenung(gToenFarbe.load(), gToenStaerke.load()); });
			steigt("lm_setzeZeigerFarbe", [] { lm_setzeZeigerFarbe(gZeigerFuellung.load(), gZeigerRand.load()); });
			steigt("lm_zeigerFinden", [] { lm_zeigerFinden(0); });
			steigt("lm_setzeSchreibmarke", [] { RECT r; { std::lock_guard<std::mutex> g(gMarkeSperre); r = gMarkeRect; } lm_setzeSchreibmarke(r.left, r.top, r.right, r.bottom); });
			steigt("lm_setzeSchreibmarkenAussehen", [] { lm_setzeSchreibmarkenAussehen(0, 0xFF2020, 4); });
			steigt("lm_uebersicht", [] { lm_uebersicht(gUebersicht.load() ? 1 : 0); });
			steigt("lm_einfrieren", [] { lm_einfrieren(gEingefroren.load() ? 1 : 0); });
			steigt("lm_setzeRadZoom", [] { lm_setzeRadZoom(gRadMaske.load()); });
			steigt("lm_speichereBild", [] { lm_speichereBild(L""); std::lock_guard<std::mutex> g(gBildPfadSperre); gBildPfad.clear(); });
			pruefe(alleSetzer, "Leerlauf: jede lm_setze*-Funktion (und lm_speichereBild, lm_mausInDieAnsicht) erhöht den Schmutz-Zähler");
			const uint32_t vorher = gSchmutz.load(); (void)lm_holeZoom(); LmMesswerte mw{}; lm_holeMesswerte(&mw);
			pruefe(gSchmutz.load() == vorher, "Gegenprobe: reine Abfragen (lm_holeZoom, lm_holeMesswerte) lassen den Schmutz-Zähler in Ruhe");
		}

		// 6e. Ausnahmen und angedockte Ansicht: reine Funktionen.
		{
			auto gl = [](const RECT& a, const RECT& b) { return EqualRect(&a, &b) != 0; };
			const RECT bs{ 0, 0, 1920, 1080 };
			pruefe(gl(streifenRect(bs, 1, 0.5f), { 0, 0, 960, 1080 }) && gl(streifenRect(bs, 2, 0.5f), { 960, 0, 1920, 1080 }) &&
				gl(streifenRect(bs, 3, 0.5f), { 0, 0, 1920, 540 }) && gl(streifenRect(bs, 4, 0.5f), { 0, 540, 1920, 1080 }),
				"Streifen: links, rechts, oben, unten bei 50 % liegen genau in der richtigen Hälfte");
			pruefe(gl(streifenRect(bs, 0, 0.5f), bs) && gl(streifenRect(bs, 7, 0.5f), bs) && gl(streifenRect(bs, -1, 0.5f), bs), "Streifen: Art 0 und unbekannte Arten ergeben den ganzen Bildschirm");
			pruefe(gl(streifenRect(bs, 1, 0.1f), { 0, 0, 384, 1080 }) && gl(streifenRect(bs, 1, 0.95f), { 0, 0, 1536, 1080 }) && gl(streifenRect(bs, 3, 5.0f), { 0, 0, 1920, 864 }),
				"Streifen: Anteil wird auf 20 bis 80 % begrenzt (10 % -> 20 %, 95 % -> 80 %)");
			pruefe(gl(streifenRect({ -1920, 0, 0, 1080 }, 2, 0.25f), { -480, 0, 0, 1080 }) && gl(streifenRect({ 2560, -300, 4480, 780 }, 4, 0.5f), { 2560, 240, 4480, 780 }),
				"Streifen: Bildschirm mit Ursprung links oben nicht bei (0, 0) (negativ und versetzt)");
			{
				bool ok = true;
				for (int art = 1; art <= 4; art++) for (float a : { 0.2f, 0.33f, 0.5f, 0.8f }) {
					const RECT st = streifenRect(bs, art, a); RECT c;
					ok &= !leer(st) && IntersectRect(&c, &st, &bs) && EqualRect(&c, &st);
				}
				pruefe(ok, "Streifen: nie leer und immer vollständig im Bildschirm (alle Seiten, vier Anteile)");
				const RECT l = streifenRect(bs, 1, 0.3f), r = streifenRect(bs, 2, 0.3f); RECT c;
				pruefe(!IntersectRect(&c, &l, &r), "Gegenprobe: linker und rechter Streifen bei 30 % überlappen sich nicht");
				pruefe(!gl(streifenRect(bs, 1, 0.5f), streifenRect(bs, 2, 0.5f)) && !gl(streifenRect(bs, 3, 0.5f), streifenRect(bs, 4, 0.5f)), "Gegenprobe: links/rechts und oben/unten sind verschiedene Streifen");
			}
			pruefe(gl(appBarPassend({ 0, 0, 1920, 1000 }, 1, 960, 1080), { 0, 0, 960, 1000 }) && gl(appBarPassend({ 0, 0, 1920, 1000 }, 2, 960, 1080), { 960, 0, 1920, 1000 }) &&
				gl(appBarPassend({ 0, 0, 1920, 1080 }, 3, 960, 540), { 0, 0, 1920, 540 }) && gl(appBarPassend({ 0, 0, 1920, 1080 }, 4, 960, 540), { 0, 540, 1920, 1080 }),
				"AppBar: nach der Explorer-Anpassung sitzt die Breite/Höhe an der richtigen Kante");
			pruefe(appBarKante(1) == ABE_LEFT && appBarKante(2) == ABE_RIGHT && appBarKante(3) == ABE_TOP && appBarKante(4) == ABE_BOTTOM, "AppBar: Kanten passen zu den Arten");

			// 6e2. Bildschirmteilung: restRect, griffRect, anteilAusMaus, lm_holeTeilung (alles ohne Fenster)
			{
				const RECT bsList[3] = { { 0, 0, 1920, 1080 }, { -1920, 0, 0, 1080 }, { 2560, -300, 4480, 780 } };
				bool deckt = true, ueberlappt = false, lueckenlos = true;
				for (const RECT& b : bsList) for (int art = 1; art <= 4; art++) for (float a : { 0.2f, 0.33f, 0.5f, 0.8f }) {
					const RECT st = streifenRect(b, art, a), re = restRect(art, b, st); RECT c;
					const long long flaeche = (long long)(st.right - st.left) * (st.bottom - st.top) + (long long)(re.right - re.left) * (re.bottom - re.top);
					deckt &= flaeche == (long long)(b.right - b.left) * (b.bottom - b.top);
					ueberlappt |= IntersectRect(&c, &st, &re) != 0;
					RECT u; UnionRect(&u, &st, &re); lueckenlos &= EqualRect(&u, &b) != 0 && !leer(re);
				}
				pruefe(deckt && !ueberlappt && lueckenlos, "Teilung restRect: Rest + Streifen ergeben genau den Bildschirm, ohne Lücke und ohne Überlappung (Seiten 1 bis 4, drei Bildschirme, vier Anteile)");
				const RECT bs{ 0, 0, 1920, 1080 }; const RECT r1 = restRect(1, bs, streifenRect(bs, 1, 0.5f)), r2 = restRect(2, bs, streifenRect(bs, 2, 0.5f));
				pruefe(!EqualRect(&r1, &r2) && r1.left == 960 && r2.right == 960 && restRect(0, bs, bs).right == restRect(0, bs, bs).left,
					"Gegenprobe restRect: Seite 1 und 2 liefern verschiedene Reste (rechts bzw. links), Art 0 hat keinen Rest");
				bool imStreifen = true, nieImRest = true, ganzeLaenge = true;
				for (const RECT& b : bsList) for (int art = 1; art <= 4; art++) for (float a : { 0.2f, 0.5f, 0.8f }) for (int d : { 1, 10, 24, 50000 }) {
					const RECT st = streifenRect(b, art, a), g = griffRect(art, st, d), re = restRect(art, b, st); RECT c;
					imStreifen &= !leer(g) && IntersectRect(&c, &g, &st) && EqualRect(&c, &g);
					nieImRest &= !IntersectRect(&c, &g, &re);
					ganzeLaenge &= art <= 2 ? (g.top == st.top && g.bottom == st.bottom) : (g.left == st.left && g.right == st.right);
				}
				pruefe(imStreifen && nieImRest && ganzeLaenge, "Teilung griffRect: liegt ganz im Streifen, nie im Rest, über die ganze Länge des Streifens (auch bei Dicke 1 und viel zu großer Dicke)");
				const RECT st1 = streifenRect(bs, 1, 0.5f), st2 = streifenRect(bs, 2, 0.5f), st3 = streifenRect(bs, 3, 0.5f), st4 = streifenRect(bs, 4, 0.5f);
				const RECT g1 = griffRect(1, st1, 10), g2 = griffRect(2, st2, 10), g3 = griffRect(3, st3, 10), g4 = griffRect(4, st4, 10);
				pruefe(g1.right == 960 && g1.left == 950 && g2.left == 960 && g2.right == 970 && g3.bottom == 540 && g3.top == 530 && g4.top == 540 && g4.bottom == 550,
					"Teilung griffRect: der Griff sitzt innen an der Kante zum Rest (Seite 1: 950-960, 2: 960-970, 3: 530-540, 4: 540-550)");
				pruefe(griffDickePx(96) == 19 && griffDickePx(144) == 28 && griffDickePx(48) == 10 && griffDickePx(0) == 10 && griffDickePx(192) == 38,
					"Teilung Dicke: 5 mm je DPI (96 -> 19 px, 144 -> 28, 192 -> 38), nie unter 10 px");
				pruefe(griffDickePx(96) != griffDickePx(192), "Gegenprobe Dicke: bei doppelter DPI ist der Griff dicker");
				{ // Anfasser der Apps-Seite (Tafelkamera): Rechnung Maus -> Anteil der Apps, Einrasten, Wegschieben, Knopf-Lage
					const RECT bs{ 0, 0, 1920, 1080 }; bool weg = true;
					pruefe(anfasserPromille(bs, true, 960, 150, 850, 80, false, &weg) == 500 && !weg && anfasserPromille(bs, false, 960, 150, 850, 80, false, &weg) == 500,
						"Anfasser: Linie in der Mitte = 50 % der Apps (rechts wie links)");
					pruefe(anfasserPromille(bs, true, 1920 - 480, 150, 850, 80, false, &weg) == 250 && anfasserPromille(bs, false, 480, 150, 850, 80, false, &weg) == 250,
						"Anfasser: App rechts, Linie bei x = 1440 -> 25 %; App links, Linie bei x = 480 -> 25 %");
					pruefe(anfasserPromille(bs, true, 1920 - 614, 150, 850, 80, true, &weg) == 333 && anfasserPromille(bs, true, 1920 - 614, 150, 850, 80, false, &weg) == 319,
						"Anfasser: Einrasten bei 33 % (Gegenprobe ohne Einrasten bleibt bei 31,9 %)");
					pruefe(anfasserPromille(bs, true, 1920 - 200, 150, 850, 80, false, &weg) == 150 && !weg && anfasserPromille(bs, true, 1920 - 1900, 150, 850, 80, false, &weg) == 850,
						"Anfasser: unter min und über max wird gehalten (10 % -> 15 %, 99 % -> 85 %)");
					pruefe(anfasserPromille(bs, true, 1920 - 40, 150, 850, 80, false, &weg) == 0 && weg && anfasserPromille(bs, true, 1920, 150, 850, 80, false, &weg) == 0 && weg
						&& anfasserPromille(bs, true, 2500, 150, 850, 80, false, &weg) == 0 && weg, "Anfasser: weniger als 8 % (auch außerhalb des Bildschirms) = weggeschoben");
					pruefe(anfasserLinie(bs, true, 400) == 1920 - 768 && anfasserLinie(bs, false, 400) == 768 && anfasserLinie(bs, true, 0) == 1920, "Anfasser: Linie aus dem Anteil (rechts 1152, links 768, weg = Rand)");
					AnfasserEin ke; ke.modus = 1; ke.appsRechts = 1; ke.bs = bs;
					const RECT k1 = anfasserRect(ke, 1152, 96), k2 = anfasserRect(ke, 1152, 192);
					pruefe(k1.right == 1152 && k1.right - k1.left >= 48 && k1.bottom - k1.top >= 96 && (k1.top + k1.bottom) / 2 == 540 && (k2.right - k2.left) > (k1.right - k1.left) * 3 / 2,
						"Anfasser: Knopf liegt links der Linie (App rechts), mindestens 48 x 96, in der Bildschirmmitte, bei 192 DPI doppelt so groß");
					ke.modus = 2; const RECT la = anfasserRect(ke, 1152, 96);
					pruefe(la.right == 1920 && la.left > 1152 && la.right - la.left < 48, "Anfasser: Lasche sitzt am rechten Rand (schmaler als der Knopf)");
				}

				pruefe(anteilAusMaus(1, bs, { 0, 500 }) == 200 && anteilAusMaus(1, bs, { 1920, 500 }) == 800 && anteilAusMaus(1, bs, { -500, 500 }) == 200 && anteilAusMaus(1, bs, { 9999, 0 }) == 800
					&& anteilAusMaus(2, bs, { 1920, 0 }) == 200 && anteilAusMaus(2, bs, { 0, 0 }) == 800 && anteilAusMaus(3, bs, { 5, 0 }) == 200 && anteilAusMaus(4, bs, { 5, 1080 }) == 200
					&& anteilAusMaus(3, bs, { 5, 5000 }) == 800 && anteilAusMaus(4, bs, { 5, -5000 }) == 800,
					"Teilung anteilAusMaus: klemmt bei 200 und 800 Promille (20 und 80 %), auf allen vier Seiten");
				pruefe(anteilAusMaus(1, bs, { 960, 0 }) == 500 && anteilAusMaus(1, bs, { 576, 0 }) == 300 && anteilAusMaus(1, bs, { 580, 0 }) == 300 && anteilAusMaus(1, bs, { 586, 0 }) == 310
					&& anteilAusMaus(1, bs, { 566, 0 }) == 290 && anteilAusMaus(3, bs, { 0, 540 }) == 500 && anteilAusMaus(3, bs, { 0, 324 }) == 300,
					"Teilung anteilAusMaus: rundet auf ganze Prozent (580 px von 1920 = 30,2 % -> 300; 586 px = 30,5 % -> 310)");
				bool spiegel = true, ganz = true;
				for (int x = -50; x <= 1970; x += 7) {
					spiegel &= anteilAusMaus(1, bs, { x, 0 }) == anteilAusMaus(2, bs, { 1920 - x, 0 });
					ganz &= anteilAusMaus(1, bs, { x, 0 }) % 10 == 0 && anteilAusMaus(1, bs, { x, 0 }) >= 200 && anteilAusMaus(1, bs, { x, 0 }) <= 800;
				}
				for (int y = -50; y <= 1130; y += 5) spiegel &= anteilAusMaus(3, bs, { 0, y }) == anteilAusMaus(4, bs, { 0, 1080 - y });
				pruefe(spiegel && ganz, "Teilung anteilAusMaus: Seite 1 und 2 sowie 3 und 4 sind spiegelbildlich, Ergebnis immer ganze Prozent zwischen 200 und 800");
				pruefe(anteilAusMaus(1, bs, { 700, 0 }) != anteilAusMaus(1, bs, { 800, 0 }) && anteilAusMaus(1, bs, { 700, 0 }) != anteilAusMaus(2, bs, { 700, 0 }),
					"Gegenprobe anteilAusMaus: andere Mausstelle gibt anderen Anteil; Seite 1 und 2 geben an derselben Stelle verschiedene Anteile");
				pruefe(anteilAusMaus(0, bs, { 100, 100 }) == 500 && anteilAusMaus(5, bs, { 100, 100 }) == 500 && anteilAusMaus(1, { 0, 0, 0, 0 }, { 5, 5 }) == 500,
					"Teilung anteilAusMaus: Art ausserhalb 1 bis 4 und leerer Bildschirm geben 500 (nichts Wildes)");
				// Der Anteil passt zum Streifen: Maus an der Kante des Streifens eines Anteils ergibt wieder diesen Anteil (das Add-on setzt ihn mit lm_setzeAnsicht zurück - kein Sprung)
				bool rund = true;
				for (int art = 1; art <= 4; art++) for (int pct = 20; pct <= 80; pct++) {
					const RECT st = streifenRect(bs, art, float(pct * 10) / 1000.0f);
					const POINT p = art == 1 ? POINT{ st.right, 0 } : art == 2 ? POINT{ st.left, 0 } : art == 3 ? POINT{ 0, st.bottom } : POINT{ 0, st.top };
					rund &= anteilAusMaus(art, bs, p) == pct * 10;
				}
				pruefe(rund, "Teilung: Maus an der Streifenkante eines Anteils (20 bis 80 %, alle Seiten) ergibt genau diesen Anteil zurück - Ziehen und lm_setzeAnsicht springen nicht");
			}
			{
				pruefe(sizeof(LmTeilung) == 52 && offsetof(LmTeilung, bildschirm) == 4 && offsetof(LmTeilung, streifen) == 20 && offsetof(LmTeilung, anteilPromille) == 36
					&& offsetof(LmTeilung, zieht) == 40 && offsetof(LmTeilung, gezogenZaehler) == 44 && offsetof(LmTeilung, art) == 48,
					"Teilung: Struktur LmTeilung ist 52 Byte groß, Felder an den abgesprochenen Stellen (für Python/ctypes)");
				const int32_t zaehlerVorher = gGriffGezogen.load();
				gGriffGezogen = 7; LmTeilung t{}; t.groesse = sizeof(LmTeilung); t.art = 9; t.anteilPromille = 9;
				const int r0 = lm_holeTeilung(&t);
				pruefe(r0 == 0 && t.groesse == int32_t(sizeof(LmTeilung)) && t.gezogenZaehler == 7 && t.zieht == 0 && t.art == 0 && t.anteilPromille == 0,
					"lm_holeTeilung: ohne laufende angedockte Ansicht 0, groesse und gezogenZaehler stimmen, der Rest ist 0");
				LmTeilung klein{}; klein.groesse = 8; klein.gezogenZaehler = 123;
				pruefe(lm_holeTeilung(&klein) == 0 && klein.gezogenZaehler == 123 && lm_holeTeilung(nullptr) == 0, "Gegenprobe lm_holeTeilung: zu kleine groesse und nullptr werden abgelehnt, nichts wird geschrieben");
				// Zustand vortäuschen (die Lupe läuft im Selbsttest nicht): gültig braucht auch gLaeuft
				const bool lief = gLaeuft.load(); const float anteilVorher = gAnsichtAnteil.load();
				{ TeilungStand st; st.gueltig = true; st.art = 2; st.bildschirm = { 0, 0, 1920, 1080 }; st.streifen = { 960, 0, 1920, 1080 }; std::lock_guard<std::mutex> g(gTeilungSperre); gTeilungStand = st; }
				const int r1 = lm_holeTeilung(&t);
				pruefe(r1 == 0 && t.gezogenZaehler == 7, "Gegenprobe lm_holeTeilung: gültiger Stand, aber die Lupe läuft nicht -> 0");
				gLaeuft = true; gAnsichtAnteil = 0.55f; gGriffZieht = 1;
				const int r2 = lm_holeTeilung(&t);
				pruefe(r2 == 1 && t.art == 2 && t.anteilPromille == 550 && t.zieht == 1 && t.gezogenZaehler == 7 && t.bildschirm[2] == 1920 && t.bildschirm[3] == 1080 && t.streifen[0] == 960 && t.streifen[2] == 1920,
					"lm_holeTeilung: mit laufender angedockter Ansicht 1 und alle Werte (Seite 2, 550 Promille, zieht, Zähler, Rechtecke)");
				gGriffZieht = 0; gGriffGezogen = 8;
				const int r3 = lm_holeTeilung(&t);
				pruefe(r3 == 1 && t.zieht == 0 && t.gezogenZaehler == 8, "lm_holeTeilung: zieht fällt auf 0, der Zähler zählt mit (7 -> 8)");
				{ TeilungStand st; st.gueltig = true; st.art = 5; std::lock_guard<std::mutex> g(gTeilungSperre); gTeilungStand = st; }
				pruefe(lm_holeTeilung(&t) == 0 && t.gezogenZaehler == 8, "Gegenprobe lm_holeTeilung: Ansicht 5 (Lupenfenster) ist nicht angedockt -> 0");
				{ std::lock_guard<std::mutex> g(gTeilungSperre); gTeilungStand = TeilungStand{}; }
				gLaeuft = lief; gAnsichtAnteil = anteilVorher; gGriffGezogen = zaehlerVorher;
				lm_setzeTeilung(1); const int an1 = gTeilungAn.load(); lm_setzeTeilung(0); const int aus1 = gTeilungAn.load(); lm_setzeTeilung(7); const int an7 = gTeilungAn.load(); lm_setzeTeilung(0);
				pruefe(an1 == 1 && aus1 == 0 && an7 == 1 && gTeilungAn.load() == 0, "lm_setzeTeilung: an = 1, aus = 0, jeder Wert außer 0 gilt als an (Gegenprobe: danach wieder aus)");
			}
			// 6e2a. Schwebender Knopf (knopf.inc): Fenster, Klick, Ziehen, Abbauen
			knopfSelbsttest(pruefe);
			// 6e2b. Lesezeilen-Leiste (AppBar): Kante, Höhe, Rechtecke (Leiste, Nutzfläche, Streifen, Rest), Vollbild-Versatz, lm_setzeLeiste/lm_holeLeiste, Fenster ohne Anzeige
			{
				auto gl = [](const RECT& a, const RECT& b) { return EqualRect(&a, &b) != 0; };
				pruefe(leisteKanteWirksam(0, 0) == 0 && leisteKanteWirksam(1, 0) == 1 && leisteKanteWirksam(0, 1) == 0 && leisteKanteWirksam(1, 1) == 1 && leisteKanteWirksam(0, 2) == 0 && leisteKanteWirksam(1, 2) == 1 && leisteKanteWirksam(7, 0) == 0 && leisteKanteWirksam(-1, 2) == 0,
					"Leiste Kante: im Vollbild und bei Teilung links/rechts gilt die Wahl (0 unten, 1 oben; Unsinn gilt als unten)");
				pruefe(leisteKanteWirksam(0, 4) == 1 && leisteKanteWirksam(1, 4) == 1 && leisteKanteWirksam(1, 3) == 0 && leisteKanteWirksam(0, 3) == 0,
					"Leiste Kante: Teilung unten (4) zwingt die Leiste nach oben, Teilung oben (3) nach unten - nie dieselbe Kante");
				pruefe(leisteKanteWirksam(0, 4) != leisteKanteWirksam(0, 0) && leisteKanteWirksam(1, 3) != leisteKanteWirksam(1, 0),
					"Gegenprobe Leiste Kante: im Vollbild bleibt die Wahl, bei Teilung oben/unten wird sie umgedreht");
				pruefe(leisteArtGilt(0) && leisteArtGilt(1) && leisteArtGilt(4) && !leisteArtGilt(5) && !leisteArtGilt(6) && !leisteArtGilt(7) && !leisteArtGilt(-1),
					"Leiste gilt in Vollbild und angedockt (0 bis 4), bei Lupenfenster/Zeilenlupe (5, 6) und Unsinn nicht (dort bleibt die Überlagerung)");
				pruefe(leisteHoehePx(0.18f, 1080) == 194 && leisteHoehePx(0.18f, 2160) == 389 && leisteHoehePx(0.05f, 1080) == 54 && leisteHoehePx(0.5f, 1080) == 540 && leisteHoehePx(0.9f, 1080) == 540 && leisteHoehePx(0.001f, 1080) == 54,
					"Leiste Höhe: Anteil der Bildschirmhöhe (18 % von 1080 = 194, von 2160 = 389), begrenzt auf 5 bis 50 %");
				pruefe(leisteHoehePx(0.05f, 300) == 24 && leisteHoehePx(0.18f, 40) == 20 && leisteHoehePx(0.18f, 0) == 1,
					"Leiste Höhe: mindestens 24 Pixel, höchstens die halbe Bildschirmhöhe, nie 0 (kleiner Bildschirm, Unsinn)");
				pruefe(leisteHoehePx(0.18f, 1080) != leisteHoehePx(0.18f, 2160), "Gegenprobe Leiste Höhe: ein höherer Bildschirm gibt eine höhere Leiste");
				const RECT bsListe[3] = { { 0, 0, 1920, 1080 }, { -1920, 0, 0, 1080 }, { 2560, -300, 4480, 780 } };
				{ // Leiste + Nutzfläche = Bildschirm, ohne Lücke und Überlappung (beide Kanten, drei Bildschirme, drei Höhen)
					bool deckt = true, ueberlappt = false, richtigeKante = true;
					for (const RECT& b : bsListe) for (int k = 0; k <= 1; k++) for (int h : { 54, 194, 389 }) {
						const RECT l = leisteWunschRect(b, k, h), n = leisteNutzRect(b, l, k); RECT c, u;
						deckt &= (long long)(l.right - l.left) * (l.bottom - l.top) + (long long)(n.right - n.left) * (n.bottom - n.top) == (long long)(b.right - b.left) * (b.bottom - b.top) && UnionRect(&u, &l, &n) && EqualRect(&u, &b);
						ueberlappt |= IntersectRect(&c, &l, &n) != 0;
						richtigeKante &= (k == 1 ? (l.top == b.top && n.bottom == b.bottom) : (l.bottom == b.bottom && n.top == b.top)) && l.bottom - l.top == h && l.left == b.left && l.right == b.right;
					}
					pruefe(deckt && !ueberlappt && richtigeKante, "Leiste Rechtecke: Leiste + Nutzfläche ergeben genau den Bildschirm, ohne Lücke und Überlappung; die Leiste sitzt an der gewählten Kante, volle Breite (zwei Kanten, drei Bildschirme, drei Höhen)");
				}
				{ const RECT bs{ 0, 0, 1920, 1080 };
					pruefe(gl(leisteWunschRect(bs, 0, 194), { 0, 886, 1920, 1080 }) && gl(leisteNutzRect(bs, leisteWunschRect(bs, 0, 194), 0), { 0, 0, 1920, 886 })
						&& gl(leisteWunschRect(bs, 1, 194), { 0, 0, 1920, 194 }) && gl(leisteNutzRect(bs, leisteWunschRect(bs, 1, 194), 1), { 0, 194, 1920, 1080 }),
						"Leiste Rechtecke 1920 x 1080, Höhe 194: unten (0,886)-(1920,1080) mit Nutzfläche darüber, oben (0,0)-(1920,194) mit Nutzfläche darunter");
					// Taskleiste unten (Arbeitsbereich endet bei 1040): die Leiste sitzt darüber, die Nutzfläche endet an ihr; die Taskleiste gehört nicht zur Nutzfläche
					{
						const RECT rand = leisteWunschRect(bs, 0, 194), nr = leisteNutzRect(bs, rand, 0);
						pruefe(!leisteBrauchtAppBar(0) && leisteBrauchtAppBar(2) && leisteBrauchtAppBar(4) && rand.bottom == bs.bottom && rand.top == bs.bottom - 194 && nr.bottom == rand.top && nr.top == bs.top,
							"Leiste im Vollbild: keine AppBar, ganz am Bildschirmrand (über der Taskleiste), Nutzfläche endet genau darüber; angedockt/Teilung: AppBar (Gegenprobe)");
					}
					const RECT zu = leisteAngepasst({ 0, 0, 1920, 1040 }, 0, 194), nz = leisteNutzRect(bs, zu, 0);
					pruefe(zu.top == 846 && zu.bottom == 1040 && nz.bottom == 846 && nz.top == 0 && leisteAngepasst({ 0, 0, 1920, 1080 }, 1, 194).bottom == 194 && leisteAngepasst({ 0, 0, 1920, 1080 }, 1, 194).top == 0,
						"Leiste mit Taskleiste unten: sitzt über ihr (846-1040), die Nutzfläche endet an der Leiste (846); oben bleibt es bei (0)-(194)");
					RECT unsinn = leisteNutzRect(bs, { 0, 0, 1920, 1080 }, 1);
					pruefe(EqualRect(&unsinn, &bs), "Gegenprobe Leiste Nutzfläche: eine Leiste, die den ganzen Bildschirm fräße, lässt die Nutzfläche unangetastet (nie leer)");
				}
				{ // Mit und ohne Teilung: Streifen und Rest liegen in der Nutzfläche, decken sie lückenlos und berühren die Leiste nie
					bool ok = true, deckt = true, nieInLeiste = true, andereKante = true; int ohneNutzFalsch = 0;
					for (const RECT& b : bsListe) for (int wunsch = 0; wunsch <= 1; wunsch++) for (int art = 1; art <= 4; art++) for (float a : { 0.2f, 0.5f, 0.8f }) {
						const int k = leisteKanteWirksam(wunsch, art);
						const RECT l = leisteWunschRect(b, k, 194), n = leisteNutzRect(b, l, k), st = streifenRect(n, art, a), re = restRect(art, n, st); RECT c, u;
						ok &= !leer(st) && !leer(re) && IntersectRect(&c, &st, &n) && EqualRect(&c, &st) && IntersectRect(&c, &re, &n) && EqualRect(&c, &re);
						deckt &= (long long)(st.right - st.left) * (st.bottom - st.top) + (long long)(re.right - re.left) * (re.bottom - re.top) == (long long)(n.right - n.left) * (n.bottom - n.top) && UnionRect(&u, &st, &re) && EqualRect(&u, &n) && !IntersectRect(&c, &st, &re);
						nieInLeiste &= !IntersectRect(&c, &st, &l) && !IntersectRect(&c, &re, &l);
						if (art == 3) andereKante &= st.top == b.top && l.bottom == b.bottom;   // Teilung oben, Leiste unten
						if (art == 4) andereKante &= st.bottom == n.bottom && l.top == b.top;  // Teilung unten, Leiste oben
						const RECT reAlt = restRect(art, b, streifenRect(b, art, a));          // Gegenprobe: so, wie es ohne Nutzfläche wäre
						if (IntersectRect(&c, &reAlt, &l)) ohneNutzFalsch++;
					}
					pruefe(ok && deckt && nieInLeiste, "Leiste + Teilung: Streifen und Rest liegen ganz in der Nutzfläche, ergeben sie lückenlos und überlappen die Leiste nie (Seiten 1 bis 4, beide Wünsche, drei Bildschirme, drei Anteile)");
					pruefe(andereKante, "Leiste + Teilung: Teilung oben sitzt an der oberen Bildschirmkante und die Leiste unten, Teilung unten sitzt über einer Leiste oben - nie dieselbe Kante");
					pruefe(ohneNutzFalsch > 0, "Gegenprobe Leiste + Teilung: ohne Nutzfläche (Rest aus dem ganzen Bildschirm) ragte der Rest in " + std::to_string(ohneNutzFalsch) + " Fällen in die Leiste");
				}
				{ // Vollbild hinter einer Leiste: der Punkt unter der Maus bleibt an seiner echten Stelle, nie ein Pixel unter der Leiste in der Ansicht
					const float QB = 800, QH = 600; bool echt = true, nieUnterLeiste = true; int ohneVersatzFalsch = 0;
					for (int kante = 0; kante <= 1; kante++) for (float z : { 2.0f, 4.0f, 8.0f }) for (int hl : { 60, 100, 150 }) {
						const float ausH = QH - float(hl), vy = kante == 1 ? float(hl) : 0.0f;
						for (int mx = 40; mx < 800; mx += 97) for (int my = int(vy); my < int(vy + ausH); my += 41) {
							float ox, oy; sichtUrsprung(false, false, float(mx), float(my), QB, QH, QB, ausH, z, ox, oy, 0.0f, vy);
							const float zeigerX = (float(mx) - ox) * z, zeigerY = (float(my) - oy) * z + vy;   // wo der eigene Zeiger auf dem Bildschirm steht
							const bool unverschoben = ox > 0.01f && oy > 0.01f && ox < QB - QB / z - 0.01f && oy < QH - ausH / z - 0.01f;   // nicht am Rand der Quelle festgeklemmt
							if (unverschoben && (std::fabs(zeigerX - float(mx)) > 0.01f || std::fabs(zeigerY - float(my)) > 0.01f)) echt = false;
							if (kante == 1 && oy < vy - 0.01f) nieUnterLeiste = false;                       // Leiste oben: Ansicht beginnt unter ihr
							if (kante == 0 && oy + ausH / z > QH - float(hl) + 1.0f / z + 0.01f) nieUnterLeiste = false;   // Leiste unten: Ansicht endet über ihr
							float ox0, oy0; sichtUrsprung(false, false, float(mx), float(my), QB, QH, QB, ausH, z, ox0, oy0);
							if (kante == 1 && std::fabs(((float(my) - oy0) * z + vy) - float(my)) > 0.5f && oy0 > 0.01f && oy0 < QH - ausH / z - 0.01f) ohneVersatzFalsch++;
						}
					}
					pruefe(echt, "Leiste im Vollbild (oben und unten, Zoom 2/4/8, drei Höhen): der eigene Zeiger steht an der echten Mausstelle (Fenster beginnt unter der Leiste)");
					pruefe(nieUnterLeiste, "Leiste im Vollbild: die Ansicht reicht nie in die Zeilen unter der Leiste (oben: nicht darüber hinaus, unten: nicht tiefer)");
					pruefe(ohneVersatzFalsch > 0, "Gegenprobe Leiste im Vollbild: ohne den Versatz stünde der Zeiger bei einer oberen Leiste in " + std::to_string(ohneVersatzFalsch) + " Fällen falsch");
					float ox1, oy1, ox2, oy2; sichtUrsprung(false, false, 400, 300, 800, 600, 800, 600, 4, ox1, oy1, 0.0f, 0.0f); sichtUrsprung(false, false, 400, 300, 800, 600, 800, 600, 4, ox2, oy2);
					pruefe(ox1 == ox2 && oy1 == oy2 && ox1 == 300.0f && oy1 == 225.0f, "Leiste: Versatz 0 gibt dasselbe wie vorher (Maus (400, 300), Zoom 4 -> Ausschnitt ab (300, 225))");
					float ox3, oy3; sichtUrsprung(false, false, 400, 300, 800, 600, 800, 500, 4, ox3, oy3, 0.0f, 100.0f);
					pruefe(ox3 == 300.0f && oy3 == 250.0f, "Leiste oben 100 Pixel, Maus (400, 300), Zoom 4 -> Ausschnitt ab (300, 250): Zeiger bei (300 - 250) * 4 + 100 = 300 wieder an der Mausstelle");
					int px, py;
					pruefe(uebersichtMausZiel(0, 4, 300, 273, 800, 600, 800, 408, px, py, 0.0f, 192.0f) && px == 400 && py == 300 && uebersichtMausZiel(0, 4, 300, 225, 800, 600, 800, 600, px, py, 0.0f, 0.0f) && px == 400 && py == 300,
						"Übersicht verlassen, Vollbild mit Leiste oben (192 Pixel): die Maus kommt auf (400, 300) - dort ergibt die Maus-Formel mit Versatz genau den Rahmen-Ausschnitt");
					pruefe(!(uebersichtMausZiel(0, 4, 300, 273, 800, 600, 800, 408, px, py, 0.0f, 0.0f) && px == 400 && py == 300), "Gegenprobe Übersicht verlassen: ohne den Versatz käme die Maus an eine andere Stelle");
				}
				{ // C-Schnittstelle
					const uint32_t s0 = gSchmutz.load();
					lm_setzeLeiste(1, 1); const bool a1 = gLeisteAn.load() == 1 && gLeisteKante.load() == 1 && gSchmutz.load() != s0;
					lm_setzeLeiste(3, 9); const bool a2 = gLeisteAn.load() == 1 && gLeisteKante.load() == 0;
					lm_setzeLeiste(0, 1); const bool a3 = gLeisteAn.load() == 0 && gLeisteKante.load() == 1;
					lm_setzeLeiste(0, 0);
					pruefe(a1 && a2 && a3, "lm_setzeLeiste: an = 1, aus = 0, Kante 1 = oben, alles andere unten, jeder Aufruf erhöht den Schmutz-Zähler (Gegenprobe: 3/9 gilt als an/unten)");
					int32_t l4[4] = { -1, -1, -1, -1 }, n4[4] = { -1, -1, -1, -1 }, kt = -1;
					const bool lief = gLaeuft.load();
					{ LeisteStand st; st.gezeigt = true; st.rect = { 0, 886, 1920, 1080 }; st.nutz = { 0, 0, 1920, 886 }; st.kante = 0; std::lock_guard<std::mutex> g(gLeisteSperre); gLeisteStand = st; }
					gLaeuft = false; lm_setzeLeiste(1, 0);
					const int r0 = lm_holeLeiste(l4, n4, &kt);
					gLaeuft = true;
					const int r1 = lm_holeLeiste(l4, n4, &kt);
					const bool werte = r1 == 1 && l4[0] == 0 && l4[1] == 886 && l4[2] == 1920 && l4[3] == 1080 && n4[3] == 886 && n4[1] == 0 && kt == 0;
					lm_setzeLeiste(0, 0); const int r2 = lm_holeLeiste(nullptr, nullptr, nullptr);
					{ std::lock_guard<std::mutex> g(gLeisteSperre); gLeisteStand = LeisteStand{}; }
					lm_setzeLeiste(1, 0); const int r3 = lm_holeLeiste(nullptr, nullptr, nullptr);
					lm_setzeLeiste(0, 0); gLaeuft = lief;
					pruefe(r0 == 0 && werte && r2 == 0 && r3 == 0, "lm_holeLeiste: nur bei laufender Lupe, eingeschalteter Leiste und gezeigtem Stand 1 mit Leiste, Nutzfläche und Kante; sonst 0 (nullptr wird vertragen)");
				}
				{ // Leistenfenster ohne Anzeige (nie gezeigt, keine AppBar): Direct2D-Fläche, Layout und Malen; Abbauen räumt alles weg
					lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI");
					lm_setzeLesezeile(L"Leiste: Äpfel 123", 8, 5);
					if (leisteErzeugen({ 0, 0, 800, 194 }) && leisteZielBauen()) {
						mLeisteRect = { 0, 0, 800, 194 }; mLeisteKante = 0;
						leisteMalen();
						pruefe(mLeZiel && !mLeNeuMalen && mLeLayout && mLeBreite > 100.0f && !mLeMarkeRechtecke.empty() && mLeLayoutH == 194,
							"Leiste malen: Zeile (Layout, Markierung, Höhe 194) wird ins Leistenfenster gemalt, ohne Fehler und ohne dass es sichtbar wird");
						const bool unsichtbar = !IsWindowVisible(mLeiste);
						lm_setzeLesezeile(L"", -1, -1); leisteMalen();
						pruefe(unsichtbar && mLeZiel && !mLeNeuMalen && !mLeLayout && mLeMarkeRechtecke.empty(), "Gegenprobe Leiste malen: ohne Text kein Layout und keine Markierung (der Grund wird trotzdem gemalt); das Fenster blieb unsichtbar");
						mLeisteRect = { 0, 0, 800, 100 }; lm_setzeLesezeile(L"Leiste: Äpfel 123", -1, 0); leisteMalen();
						pruefe(mLeLayoutH == 100 && mLeLayout && mLeMarkeRechtecke.empty(), "Leiste malen: andere Höhe baut das Layout neu (100), ohne Markierung keine Markierungsrechtecke");
					} else zeile("       Direct2D-Fenster nicht verfügbar - Leisten-Mal-Prüfung übersprungen");
					leisteAbbauen(); mLeisteKaputt = false;
					pruefe(!mLeiste && !gLeisteH.load() && !mLeZiel && !mLeLayout && !mLeFabrik && !mLeisteAktiv && !mLeisteAppBar, "Leiste abbauen: Fenster, Zeichenfläche, Layout, Fabriken und Handle sind weg (keine AppBar war angemeldet)");
					lm_setzeLesezeile(L"", -1, -1);
				}
			}

			// 6e3. Lokator: lokatorForm (Begrenzung auf den Rest, Rahmen, Block, Kreuz), Parameter-Begrenzung, lm_holeLokator
			{
				const RECT b{ 0, 0, 1920, 1080 };
				bool imRest = true, nieImStreifen = true, ganzImStreifenAus = true;
				for (int art = 1; art <= 4; art++) for (int sa = 1; sa <= 3; sa++) for (int lk = 1; lk <= 3; lk++) {
					const RECT st = streifenRect(b, art, 0.3f + 0.1f * sa), re = restRect(art, b, st);
					const RECT aus[4] = { { 100, 100, 700, 500 }, { 0, 0, 1920, 1080 }, { st.left - 200, st.top - 200, st.right + 200, st.bottom + 200 }, { re.left - 50, re.top - 50, re.left + 50, re.top + 50 } };
					for (int i = 0; i < 4; i++) {
						const LokatorForm f = lokatorForm(lk, aus[i], re, 5); RECT t{};
						if (!f.zeigen) continue;
						if (!(f.sicht.left >= re.left && f.sicht.top >= re.top && f.sicht.right <= re.right && f.sicht.bottom <= re.bottom)) imRest = false;
						if (IntersectRect(&t, &f.fenster, &st)) nieImStreifen = false;
						for (const RECT& r : f.flaechen) { if (IntersectRect(&t, &r, &st)) nieImStreifen = false; if (!(r.left >= f.fenster.left && r.top >= f.fenster.top && r.right <= f.fenster.right && r.bottom <= f.fenster.bottom && !leer(r))) imRest = false; }
					}
					if (lokatorForm(lk, st, re, 5).zeigen || lokatorForm(lk, { st.left + 3, st.top + 3, st.right - 3, st.bottom - 3 }, re, 5).zeigen) ganzImStreifenAus = false;
				}
				pruefe(imRest && nieImStreifen, "Lokator lokatorForm: Bereich und alle Flächen liegen immer im Rest, nie im Streifen (Seiten 1 bis 4, drei Anteile, alle drei Arten, Ausschnitt innen/ganzer Bildschirm/über den Streifen hinaus/an der Kante)");
				pruefe(ganzImStreifenAus, "Lokator lokatorForm: liegt der Ausschnitt ganz im Streifen, wird nichts gezeigt (alle Seiten, alle Arten)");
				const RECT st2 = streifenRect(b, 2, 0.5f), re2 = restRect(2, b, st2);   // Rest links 0..960
				const LokatorForm cut = lokatorForm(2, { 800, 100, 1200, 300 }, re2, 5);
				pruefe(cut.zeigen && cut.sicht.left == 800 && cut.sicht.right == 960 && cut.sicht.top == 100 && cut.sicht.bottom == 300, "Lokator lokatorForm: ragt der Ausschnitt in den Streifen, wird er an der Kante des Rests abgeschnitten (800..960, nicht 800..1200)");
				const LokatorForm rahmen = lokatorForm(1, { 100, 100, 300, 250 }, re2, 4);
				long flaeche = 0; bool kernLeer = true, ecken = false;
				for (const RECT& r : rahmen.flaechen) { flaeche += long(r.right - r.left) * (r.bottom - r.top); if (PtInRect(&r, { 200, 175 })) kernLeer = false; if (PtInRect(&r, { 100, 100 }) && PtInRect(&r, { 299, 249 }) == FALSE) ecken = true; }
				pruefe(rahmen.zeigen && rahmen.flaechen.size() == 4 && flaeche == 200L * 150 - 192L * 142 && kernLeer && ecken && EqualRect(&rahmen.fenster, &rahmen.sicht),
					"Lokator Rahmen: vier Balken, Fläche = Bereich minus Loch (192 x 142 bei Dicke 4), die Mitte ist hohl, die Ecke ist gefüllt");
				const LokatorForm dick = lokatorForm(1, { 100, 100, 108, 300 }, re2, 4);
				pruefe(dick.zeigen && dick.flaechen.size() == 1 && EqualRect(&dick.flaechen[0], &dick.sicht), "Gegenprobe Rahmen: Bereich nicht größer als zwei Balken -> ganz gefüllt, kein Loch");
				const LokatorForm block = lokatorForm(2, { 100, 100, 300, 250 }, re2, 4);
				pruefe(block.zeigen && block.flaechen.size() == 1 && EqualRect(&block.flaechen[0], &block.sicht) && PtInRect(&block.flaechen[0], { 200, 175 }), "Lokator Block: ein ganz gefülltes Rechteck, auch in der Mitte (Gegenprobe zum Rahmen)");
				const LokatorForm kreuz = lokatorForm(3, { 100, 100, 300, 250 }, re2, 6);   // Mitte (200, 175)
				bool waagr = false, senkr = false;
				for (const RECT& r : kreuz.flaechen) {
					if (r.left == re2.left && r.right == re2.right && r.top <= 175 && r.bottom > 175 && r.bottom - r.top == 6) waagr = true;
					if (r.top == re2.top && r.bottom == re2.bottom && r.left <= 200 && r.right > 200 && r.right - r.left == 6) senkr = true;
				}
				pruefe(kreuz.zeigen && kreuz.flaechen.size() == 2 && waagr && senkr && EqualRect(&kreuz.fenster, &re2), "Lokator Kreuz: eine waagerechte Linie über die ganze Breite des Rests und eine senkrechte über die ganze Höhe, beide durch die Mitte des Bereichs, Dicke 6");
				pruefe(!lokatorForm(0, { 100, 100, 300, 250 }, re2, 4).zeigen && !lokatorForm(4, { 100, 100, 300, 250 }, re2, 4).zeigen && !lokatorForm(1, { 100, 100, 300, 250 }, { 0, 0, 0, 0 }, 4).zeigen && !lokatorForm(1, { 5, 5, 5, 9 }, re2, 4).zeigen,
					"Gegenprobe Lokator: Art 0 und 4, leerer Rest und leerer Ausschnitt zeigen nichts");
				const LokatorForm d1 = lokatorForm(1, { 100, 100, 300, 250 }, re2, 0), d2 = lokatorForm(1, { 100, 100, 300, 250 }, re2, 4);
				pruefe(d1.flaechen.size() == 4 && d1.flaechen[0].bottom - d1.flaechen[0].top == 1 && d2.flaechen[0].bottom - d2.flaechen[0].top == 4, "Lokator lokatorForm: Dicke wird auf mindestens 1 begrenzt (0 -> 1), 4 bleibt 4");
				pruefe(lokatorDickeAuto(96) == 4 && lokatorDickeAuto(192) == 8 && lokatorDickeAuto(10) >= 3 && lokatorDickeAuto(96) < lokatorDickeAuto(288), "Lokator Dicke automatisch: etwa 1 mm (96 DPI -> 4, 192 DPI -> 8), mindestens 3, bei höherer DPI dicker");
				pruefe(dickeNachDpi(4, 96, true) == 4 && dickeNachDpi(4, 144, true) == 6 && dickeNachDpi(4, 192, true) == 8 && dickeNachDpi(4, 48, true) == 4 && dickeNachDpi(4, 1920, true) == 16,
					"Dicken je Bildschirm-DPI: 4 Pixel bei 100 % -> 6 bei 150 %, 8 bei 200 % (nie dünner als 100 %, höchstens 4-fach)");
				pruefe(dickeNachDpi(4, 192, false) == 4 && dickeNachDpi(4, 192, true) != dickeNachDpi(4, 96, true), "Gegenprobe Dicken: ohne \"nach DPI\" bleibt der Wert, mit DPI wächst er");
				pruefe(zlSkala(4, 1, 192) == 2.0f * zlSkala(4, 1, 96) && zlSkala(4, 1, 0) == zlSkala(4, 1, 96) && zlSkala(1, 1, 96) == 1.0f, "Zeiger-Lokator: Größe wächst mit der DPI des Bildschirms (200 % = doppelt), unbekannt = 96");
				pruefe(lokatorPhaseAn(0, 123456) && lokatorPhaseAn(1000, 500) && !lokatorPhaseAn(1000, 1500) && lokatorPhaseAn(1000, 2500) && !lokatorPhaseAn(500, 600), "Lokator Blinken: blinkMs 0 immer an, sonst wechselt die Phase je blinkMs (an, aus, an)");
			}
			{
				const int a0 = gLokatorArt.load(), d0 = gLokatorDicke.load(), k0 = gLokatorDeckkraft.load(), b0 = gLokatorBlinkMs.load(); const uint32_t f0 = gLokatorFarbe.load();
				lm_setzeLokator(2, 0x112233, 6, 40, 1000);
				const bool ok1 = gLokatorArt == 2 && gLokatorFarbe == 0x112233 && gLokatorDicke == 6 && gLokatorDeckkraft == 40 && gLokatorBlinkMs == 1000;
				lm_setzeLokator(1, 0xFF112233u, -5, 0, 100);
				const bool ok2 = gLokatorFarbe == 0x112233 && gLokatorDicke == 0 && gLokatorDeckkraft == 10 && gLokatorBlinkMs == 250;
				lm_setzeLokator(3, 0, 5000, 500, 99999);
				const bool ok3 = gLokatorDicke == 100 && gLokatorDeckkraft == 100 && gLokatorBlinkMs == 5000 && gLokatorArt == 3;
				lm_setzeLokator(1, 0, 0, 50, -3);
				const bool ok4 = gLokatorBlinkMs == 0;
				lm_setzeLokator(7, 0, 0, 50, 0); const bool ok5 = gLokatorArt == 0; lm_setzeLokator(-1, 0, 0, 50, 0); const bool ok6 = gLokatorArt == 0;
				pruefe(ok1 && ok2 && ok3 && ok4 && ok5 && ok6, "lm_setzeLokator: Werte werden übernommen und begrenzt (Farbe auf 24 Bit, Dicke 0..100, Deckkraft 10..100, blinkMs 0 oder 250..5000, Art außerhalb 0..3 wird 0)");
				const bool lief = gLaeuft.load(); int32_t r4[4] = { -1, -1, -1, -1 };
				{ LokatorStand s; s.gezeigt = true; s.sicht = { 10, 20, 30, 40 }; std::lock_guard<std::mutex> g(gLokatorSperre); gLokatorStand = s; }
				gLaeuft = false; lm_setzeLokator(1, 0, 0, 50, 0);
				const int n0 = lm_holeLokator(r4);
				gLaeuft = true;
				const int n1 = lm_holeLokator(r4);
				lm_setzeLokator(0, 0, 0, 50, 0); int32_t r5[4] = { -1, -1, -1, -1 };
				const int n2 = lm_holeLokator(r5);
				lm_setzeLokator(1, 0, 0, 50, 0);
				{ std::lock_guard<std::mutex> g(gLokatorSperre); gLokatorStand = LokatorStand{}; }
				const int n3 = lm_holeLokator(nullptr);
				pruefe(n0 == 0 && n1 == 1 && r4[0] == 10 && r4[1] == 20 && r4[2] == 30 && r4[3] == 40 && n2 == 0 && r5[0] == -1 && n3 == 0,
					"lm_holeLokator: ohne laufende Lupe 0, mit gezeigtem Stand 1 samt Rechteck, Art 0 -> 0 (Rechteck unberührt), nichts gezeigt -> 0 (auch mit nullptr)");
				gLaeuft = lief;
				{ std::lock_guard<std::mutex> g(gLokatorSperre); gLokatorStand = LokatorStand{}; }
				gLokatorArt = a0; gLokatorDicke = d0; gLokatorDeckkraft = k0; gLokatorBlinkMs = b0; gLokatorFarbe = f0;
			}
			{
				const RECT r[2] = { { 100, 100, 200, 200 }, { 300, 50, 400, 150 } };
				pruefe(punktInAusnahme(r, 2, { 100, 100 }) && punktInAusnahme(r, 2, { 199, 199 }) && punktInAusnahme(r, 2, { 350, 100 }), "Punkt in Ausnahme: Ecke links oben, Ecke rechts unten (innen), zweites Rechteck");
				pruefe(!punktInAusnahme(r, 2, { 200, 100 }) && !punktInAusnahme(r, 2, { 100, 200 }) && !punktInAusnahme(r, 2, { 99, 150 }) && !punktInAusnahme(r, 2, { 250, 100 }) && !punktInAusnahme(r, 0, { 100, 100 }),
					"Gegenprobe Punkt in Ausnahme: rechts/unten sind ausgeschlossen, Lücke und leere Liste sind frei");
			}
			{
				int32_t v[80]; for (int i = 0; i < 20; i++) { v[i * 4] = i * 10; v[i * 4 + 1] = 0; v[i * 4 + 2] = i * 10 + 5; v[i * 4 + 3] = 5; }
				pruefe(ausnahmenUebernehmen(v, 20).size() == 16 && ausnahmenUebernehmen(v, 3).size() == 3 && ausnahmenUebernehmen(v, 0).empty() && ausnahmenUebernehmen(nullptr, 3).empty(),
					"Ausnahmen übernehmen: höchstens 16, 0 und nullptr ergeben keine");
				int32_t w[8] = { 10, 10, 10, 50, 5, 5, 50, 50 };
				pruefe(ausnahmenUebernehmen(w, 2).size() == 1, "Ausnahmen übernehmen: leeres Rechteck fällt weg");
			}
			{
				const std::vector<RECT> a = { { 1100, 560, 1180, 620 }, { 100, 100, 200, 200 }, { 1700, 1000, 1900, 1200 } };
				const auto q = ausnahmenInQuelle(a, { 1000, 500, 1800, 1100 });
				pruefe(q.size() == 2 && gl(q[0], { 100, 60, 180, 120 }) && gl(q[1], { 700, 500, 900, 700 }), "Ausnahmen in Quell-Koordinaten: Bildschirm-Ursprung abgezogen, Außenliegende fallen weg, Überstehende bleiben");
			}
			// Region mit Löchern (GDI-Regionen laufen auch ohne Bildschirm).
			{
				auto flaeche = [](HRGN r, int b, int h) { int n = 0; for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) n += PtInRegion(r, x, y) ? 1 : 0; return n; };
				const RECT fenster{ 1000, 500, 1200, 600 };
				const RECT A{ 1050, 520, 1100, 560 }, Bb{ 1090, 550, 1130, 580 }, C{ 3000, 3000, 3100, 3100 }, D{ 1180, 590, 1300, 700 };
				HRGN r0 = regionMitLoechern(fenster, nullptr, 0);
				const RECT nurA[1] = { A }; HRGN rA = regionMitLoechern(fenster, nurA, 1);
				const RECT ueberlapp[2] = { A, Bb }; HRGN rAB = regionMitLoechern(fenster, ueberlapp, 2);
				const RECT alle[4] = { A, Bb, C, D }; HRGN rAlle = regionMitLoechern(fenster, alle, 4);
				const RECT nurC[1] = { C }; HRGN rC = regionMitLoechern(fenster, nurC, 1);
				pruefe(flaeche(r0, 200, 100) == 20000, "Region: ohne Ausnahmen das ganze Fenster (20000 Pixel)");
				pruefe(flaeche(rA, 200, 100) == 20000 - 2000 && !PtInRegion(rA, 60, 30) && !PtInRegion(rA, 50, 20) && !PtInRegion(rA, 99, 59) && PtInRegion(rA, 10, 10) && PtInRegion(rA, 49, 30) && PtInRegion(rA, 100, 30) && PtInRegion(rA, 60, 19) && PtInRegion(rA, 60, 60),
					"Region: ein Loch (50x40) genau an der Stelle relativ zum Fenster (Ursprung abgezogen)");
				pruefe(flaeche(rAB, 200, 100) == 20000 - 3100, "Region: überlappende Löcher werden nicht doppelt abgezogen (3100 statt 3200)");
				pruefe(flaeche(rAlle, 200, 100) == 20000 - 3100 - 200, "Region: außerhalb ohne Wirkung, überstehendes Loch beschnitten (200 Pixel) -> 16700 Pixel");
				pruefe(flaeche(rC, 200, 100) == 20000, "Gegenprobe Region: Ausnahme außerhalb des Fensters ändert nichts");
				pruefe(flaeche(rA, 200, 100) != flaeche(r0, 200, 100) && flaeche(rAB, 200, 100) != flaeche(rA, 200, 100), "Gegenprobe Region: mit Loch ist die Fläche kleiner als ohne, mit zweitem Loch noch kleiner");
				const RECT alleDeckend[1] = { { 900, 400, 1300, 700 } }; HRGN rLeer = regionMitLoechern(fenster, alleDeckend, 1);
				RECT kasten{}; pruefe(GetRgnBox(rLeer, &kasten) == NULLREGION, "Region: Ausnahme über dem ganzen Fenster ergibt eine leere Region");
				// Mehrere Bildschirme: Fenster links vom Hauptbildschirm (negative Koordinaten)
				const RECT links{ -1920, 0, 0, 1080 }, loch[1] = { { -1000, 100, -900, 200 } }; HRGN rN = regionMitLoechern(links, loch, 1);
				pruefe(!PtInRegion(rN, 950, 150) && PtInRegion(rN, 800, 150) && PtInRegion(rN, 1100, 150) && PtInRegion(rN, 950, 50) && PtInRegion(rN, 950, 250),
					"Region: Fenster mit negativem Ursprung (-1920, 0): Loch bei (-1000..-900, 100..200) liegt richtig");
				// Wie angedockt: Region des Streifens bezieht sich auf den Streifen, nicht auf den Bildschirm
				const RECT streifen{ 960, 0, 1920, 1080 }, loch2[1] = { { 1000, 100, 1100, 200 } }; HRGN rS = regionMitLoechern(streifen, loch2, 1);
				pruefe(!PtInRegion(rS, 70, 150) && PtInRegion(rS, 20, 150) && PtInRegion(rS, 150, 150), "Region: im angedockten Streifen (Ursprung 960, 0) sitzt das Loch relativ zum Streifen");
				for (HRGN h : { r0, rA, rAB, rAlle, rC, rLeer, rN, rS }) DeleteObject(h);
			}
			// Sicht-Ursprung
			{
				float x, y;
				sichtUrsprung(false, false, 400, 300, 800, 600, 800, 600, 4, x, y);
				pruefe(x == 300 && y == 225, "Sicht Vollbild/Maus: Punkt unter der Maus bleibt an seiner Stelle (ursprung = maus * (1 - 1/z))");
				sichtUrsprung(false, true, 500, 200, 800, 600, 800, 600, 4, x, y);
				pruefe(x == 400 && y == 125, "Sicht Vollbild/Fokus: Fokus-Punkt (500, 200) in der Mitte (500 - 100, 200 - 75), nicht die Maus-Formel (375, 150)");
				sichtUrsprung(true, false, 400, 300, 800, 600, 320, 600, 4, x, y);
				pruefe(x == 360 && y == 225, "Sicht angedockt (Streifen 320x600, Zoom 4): um die Maus zentriert, Ausschnitt 80x150 -> Ursprung (360, 225)");
				pruefe(!(x == 300), "Gegenprobe: die Vollbild-Formel würde 300 ergeben, nicht 360");
				sichtUrsprung(true, false, 5, 5, 800, 600, 320, 600, 4, x, y);
				pruefe(x == 0 && y == 0, "Sicht angedockt: Ecke links oben wird begrenzt (0, 0)");
				sichtUrsprung(true, true, 799, 599, 800, 600, 320, 600, 4, x, y);
				pruefe(x == 720 && y == 450, "Sicht angedockt: Ecke rechts unten wird begrenzt (800 - 80, 600 - 150)");
				// Mausverfolgung (Sicht 200x150 bei Zoom 4 auf 800x600)
				mausSicht(0, 0.2f, 0, 0, 400, 300, 800, 600, 800, 600, 4, x, y);
				pruefe(x == 300 && y == 225, "Maus zentriert: Zeiger (400, 300) in der Mitte der Sicht");
				mausSicht(0, 0.2f, 0, 0, 100, 75, 800, 600, 800, 600, 4, x, y);
				float gx, gy; mausSicht(1, 0.2f, 0, 0, 100, 75, 800, 600, 800, 600, 4, gx, gy);
				pruefe(x == 0 && y == 0 && gx == 75 && gy > 50, "Maus zentriert: der Bildschirmrand ist schon zu sehen, wenn der Zeiger eine halbe Sicht davor steht (100, 75); Gegenprobe proportional: noch nicht (75, 56)");
				mausSicht(2, 0.2f, 300, 225, 350, 300, 800, 600, 800, 600, 4, x, y);
				pruefe(x == 300 && y == 225, "Maus am Rand: Zeiger innerhalb der Sicht (Abstand > 40) -> die Ansicht bleibt stehen");
				mausSicht(2, 0.2f, 300, 225, 480, 300, 800, 600, 800, 600, 4, x, y);
				pruefe(x == 320 && y == 225, "Maus am Rand: Zeiger 20 Pixel zu nah am rechten Rand -> die Ansicht schiebt genau so weit nach (320)");
				pruefe(!mausWeitBewegt(POINT{ 500, 500 }, POINT{ 506, 494 }, 6) && mausWeitBewegt(POINT{ 500, 500 }, POINT{ 507, 500 }, 6),
					"Fokus bleibt bei Zittern bis 6 Pixel, 7 Pixel gelten als Bewegung (Gegenprobe)");
				sichtUrsprung(true, false, 400, 300, 800, 600, 800, 300, 2, x, y);
				pruefe(x == 200 && y == 225, "Sicht angedockt oben/unten (Streifen 800x300, Zoom 2): Ausschnitt 400x150 -> Ursprung (200, 225)");
			}
		}

		// 6f. Ausnahmen in der vergrößerten Ansicht (Pixel): Quell-Bereich in der Ausnahme wird zur dunklen Fläche 0x202020.
		{
			const int AX0 = 320, AX1 = 640, AY0 = 200, AY1 = 440; // Ausnahme {100,60,180,120} bei Zoom 4, Ursprung (20, 10)
			auto pruefeAusnahme = [&](int filter, int glaettung, const char* name, const wchar_t* bmp) {
				mShaderAusnahmen.clear();
				auto basis = lauf(ox, oy, z, filter, glaettung, 0, keineMaus, nullptr);
				mShaderAusnahmen = { { 100, 60, 180, 120 } };
				auto mit = lauf(ox, oy, z, filter, glaettung, 0, keineMaus, bmp);
				mShaderAusnahmen.clear();
				size_t fehler = 0, dunkel = 0, basisDunkel = 0;
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const size_t i = size_t(yy) * B + xx;
					const bool drin = xx >= AX0 && xx < AX1 && yy >= AY0 && yy < AY1;
					if (drin) { dunkel += (mit[i] & 0xFFFFFF) == 0x202020; basisDunkel += (basis[i] & 0xFFFFFF) == 0x202020; }
					else if (glaettung == 0) fehler += mit[i] != basis[i];
				}
				const size_t soll = size_t(AX1 - AX0) * (AY1 - AY0);
				pruefe(dunkel == soll, std::string("Ausnahme ") + name + ": der ganze Quell-Bereich ist genau 0x202020 (" + std::to_string(dunkel) + " von " + std::to_string(soll) + ")");
				if (glaettung == 0) pruefe(fehler == 0, std::string("Ausnahme ") + name + ": daneben ist das Bild unverändert vergrößert (" + std::to_string(fehler) + " abweichende Pixel)");
				pruefe(basisDunkel < soll / 100, std::string("Gegenprobe ") + name + ": ohne Ausnahme ist dieser Bereich nicht dunkelgrau (" + std::to_string(basisDunkel) + " Pixel)");
			};
			pruefeAusnahme(0, 0, "normal ohne Glättung", L"ausnahme-zoom4");
			pruefeAusnahme(1, 0, "invertiert (Filter färben die Fläche nicht um)", L"ausnahme-invertiert");
			pruefeAusnahme(3, 0, "zweifarbig (Filter färben die Fläche nicht um)", L"ausnahme-zweifarbig");
			pruefeAusnahme(2, 0, "grau", nullptr);
			pruefeAusnahme(0, 2, "bikubisch", L"ausnahme-bikubisch");
			{
				// Gegenprobe: Ausnahme außerhalb des Ausschnitts (Ausschnitt: Quelle x 20..220, y 10..160) ändert nichts.
				mShaderAusnahmen = { { 600, 500, 700, 560 } };
				auto draussen = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				mShaderAusnahmen.clear();
				pruefe(draussen == aus, "Gegenprobe: Ausnahme außerhalb des Ausschnitts ändert kein Pixel");
				// Zwei Ausnahmen
				mShaderAusnahmen = { { 100, 60, 180, 120 }, { 30, 20, 60, 50 } };
				auto zwei = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				mShaderAusnahmen.clear();
				size_t dk = 0; for (uint32_t p : zwei) dk += (p & 0xFFFFFF) == 0x202020;
				pruefe(dk >= 76800 + 14400 && dk < 76800 + 14400 + 2000, "Zwei Ausnahmen: beide Bereiche dunkel (" + std::to_string(dk) + " Pixel, mindestens 91200)");
				// Ausnahme am Bildschirm-Ursprung (1000, 500): Desktop-Rechteck wird relativ umgerechnet, gleiches Bild wie oben.
				mShaderAusnahmen = ausnahmenInQuelle({ { 1100, 560, 1180, 620 } }, { 1000, 500, 1000 + B, 500 + H });
				auto versetzt = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				mShaderAusnahmen = { { 100, 60, 180, 120 } };
				auto eine = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				mShaderAusnahmen.clear();
				pruefe(versetzt == eine, "Ausnahme bei Bildschirm-Ursprung (1000, 500): pixelgleich zur Ausnahme ohne Versatz");
				// Zeiger liegt über der dunklen Fläche (Ausnahme ist Quelle, keine Ebene)
				mShaderAusnahmen = { { 100, 60, 180, 120 } };
				auto mitZeiger = lauf(ox, oy, z, 0, 0, 2.0f, { 120, 80 }, nullptr);
				mShaderAusnahmen.clear();
				const int zx = int((120 - ox) * z) + 1, zy = int((80 - oy) * z) + 5 * 8 + 4;
				pruefe(nah(mitZeiger[size_t(zy) * B + zx], 0, 40), "Ausnahme: der eigene Zeiger wird über der dunklen Fläche gezeichnet (" + hex(mitZeiger[size_t(zy) * B + zx]) + ")");
			}
		}

		// 6g. Angedockte Ansicht: Streifen 40 % links, Ausgabe nur im Streifen, Zoom stimmt.
		{
			const RECT bs{ 0, 0, B, H };
			const RECT st = streifenRect(bs, 1, 0.4f);
			const int sB = st.right - st.left, sH = st.bottom - st.top;
			pruefe(sB == 320 && sH == 600 && st.left == 0, "Angedockt: Streifen links 40 % von 800x600 ist 320x600");
			D3D11_TEXTURE2D_DESC td2{}; td2.Width = sB; td2.Height = sH; td2.MipLevels = 1; td2.ArraySize = 1;
			td2.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td2.SampleDesc.Count = 1; td2.BindFlags = D3D11_BIND_RENDER_TARGET;
			ID3D11Texture2D* ziel2 = nullptr; ID3D11Texture2D* lager2 = nullptr; ID3D11RenderTargetView* rtv2 = nullptr;
			HRESULT h2 = mGeraet->CreateTexture2D(&td2, nullptr, &ziel2);
			if (SUCCEEDED(h2)) h2 = mGeraet->CreateRenderTargetView(ziel2, nullptr, &rtv2);
			td2.BindFlags = 0; td2.Usage = D3D11_USAGE_STAGING; td2.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (SUCCEEDED(h2)) h2 = mGeraet->CreateTexture2D(&td2, nullptr, &lager2);
			pruefe(SUCCEEDED(h2), "Angedockt: Ausgabefläche in Streifengröße angelegt");
			if (SUCCEEDED(h2)) {
				ID3D11RenderTargetView* altesZiel = mZiel;
				mZiel = rtv2; mAusB = sB; mAusH = sH;
				d2dAbbauen(); const HRESULT hd = d2dAufbauen(ziel2);
				auto lauf2 = [&](float oxx, float oyy, float zz, int filter, int glaettung, const wchar_t* name) {
					rendern(oxx, oyy, zz, keineMaus, filter, glaettung, 0, false);
					mKontext->CopyResource(lager2, ziel2);
					std::vector<uint32_t> b2(size_t(sB) * sH);
					D3D11_MAPPED_SUBRESOURCE ms2;
					if (SUCCEEDED(mKontext->Map(lager2, 0, D3D11_MAP_READ, 0, &ms2))) {
						for (int yy = 0; yy < sH; yy++) memcpy(&b2[size_t(yy) * sB], (const uint8_t*)ms2.pData + size_t(yy) * ms2.RowPitch, sB * 4);
						mKontext->Unmap(lager2, 0);
					}
					if (name) schreibeBmp(ordner + L"\\" + name + L".bmp", (const uint8_t*)b2.data(), sB * 4, sB, sH);
					return b2;
				};
				float ax, ay; sichtUrsprung(true, false, 400, 300, float(B), float(H), float(sB), float(sH), 4, ax, ay);
				auto an = lauf2(ax, ay, 4, 0, 0, L"angedockt-zoom4");
				int treffer2 = 0, daneben2 = 0, proben2 = 0;
				auto probe = [&](int xx, int yy) {
					const int qx = int(ax) + xx / 4, qy = int(ay) + yy / 4;
					const uint32_t soll = quelle[size_t(qy) * B + qx], nachbar = quelle[size_t(qy) * B + qx + 1];
					const uint32_t ist = an[size_t(yy) * sB + xx] | 0xFF000000;
					proben2++; treffer2 += ist == soll; daneben2 += ist == nachbar && soll != nachbar;
				};
				for (int yy = 1; yy < sH; yy += 37) for (int xx = 1; xx < sB; xx += 41) probe(xx, yy);
				probe(0, 0); probe(sB - 1, sH - 1); probe(sB - 1, 0); probe(0, sH - 1);
				pruefe(treffer2 == proben2, "Angedockt Zoom 4: jedes Ausgabe-Pixel trifft das richtige Quellpixel, auch die vier Ecken (" + std::to_string(treffer2) + " von " + std::to_string(proben2) + ")");
				pruefe(daneben2 < proben2 / 4, "Gegenprobe angedockt: das Nachbarpixel passt nicht (" + std::to_string(daneben2) + " Zufallstreffer)");
				// Seitenverhältnis: der Ausschnitt ist 80x150 Quellpixel (nicht auf 200x150 gestreckt) - die rechte Spalte zeigt Quelle x = ax + 79.
				pruefe((an[size_t(sH / 2) * sB + sB - 1] | 0xFF000000) == quelle[size_t(int(ay) + sH / 8) * B + int(ax) + 79], "Angedockt: rechte Randspalte zeigt die Quellspalte ax + 79 (kein Strecken)");
				// Ausnahme im Streifen-Ausschnitt: Quelle {370,240,390,260} -> Ausgabe x 40..120, y 60..140
				mShaderAusnahmen = { { 370, 240, 390, 260 } };
				auto anA = lauf2(ax, ay, 4, 0, 0, L"angedockt-ausnahme");
				size_t f2 = 0, d2 = 0;
				for (int yy = 0; yy < sH; yy++) for (int xx = 0; xx < sB; xx++) {
					const bool drin = xx >= 40 && xx < 120 && yy >= 60 && yy < 140; const size_t i = size_t(yy) * sB + xx;
					if (drin) d2 += (anA[i] & 0xFFFFFF) == 0x202020; else f2 += anA[i] != an[i];
				}
				pruefe(d2 == 80 * 80 && f2 == 0, "Angedockt + Ausnahme: dunkle Fläche 80x80 an der richtigen Stelle, Rest unverändert (" + std::to_string(d2) + " dunkel, " + std::to_string(f2) + " abweichend)");
				// Der Streifen selbst ist nie Quelle: liegt der Ausschnitt ganz im Streifen (Maus links), ist alles dunkel.
				float bx, by; sichtUrsprung(true, false, 100, 300, float(B), float(H), float(sB), float(sH), 4, bx, by);
				mShaderAusnahmen = ausnahmenInQuelle({ st }, bs);
				auto imStreifen = lauf2(bx, by, 4, 0, 0, nullptr);
				size_t dk2 = 0; for (uint32_t p : imStreifen) dk2 += (p & 0xFFFFFF) == 0x202020;
				pruefe(dk2 == imStreifen.size(), "Angedockt: Ausschnitt liegt im Streifen selbst (nicht die Quelle) -> ganz dunkel");
				float cx2, cy2; sichtUrsprung(true, false, 600, 300, float(B), float(H), float(sB), float(sH), 4, cx2, cy2);
				auto rechts = lauf2(cx2, cy2, 4, 0, 0, nullptr);
				mShaderAusnahmen.clear();
				auto rechtsOhne = lauf2(cx2, cy2, 4, 0, 0, nullptr);
				pruefe(rechts == rechtsOhne, "Gegenprobe: liegt der Ausschnitt rechts vom Streifen, ändert die Streifen-Ausnahme nichts");
				// Lesezeile im Streifen
				if (SUCCEEDED(hd)) {
					const int y0 = sH - int(0.18f * sH);
					lm_setzeLesezeile(L"", -1, -1);
					lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI");
					auto leerZ = lauf2(ax, ay, 4, 0, 0, nullptr);
					lm_setzeLesezeile(L"Lesezeile: Äpfel 123", 11, 5);
					auto mitZ = lauf2(ax, ay, 4, 0, 0, L"angedockt-lesezeile");
					lm_setzeLesezeile(L"", -1, -1);
					size_t oben = 0, obenGleich = 0, gelb2 = 0, anders = 0;
					for (int yy = 0; yy < sH; yy++) for (int xx = 0; xx < sB; xx++) {
						const size_t i = size_t(yy) * sB + xx;
						if (yy < y0) { oben++; obenGleich += mitZ[i] == leerZ[i]; }
						else { anders += mitZ[i] != leerZ[i]; if (yy >= y0 + 4) gelb2 += abs(kanal(mitZ[i], 2) - 0xFF) <= 40 && abs(kanal(mitZ[i], 1) - 0xEB) <= 40 && abs(kanal(mitZ[i], 0) - 0x3B) <= 40; }
					}
					pruefe(obenGleich == oben && gelb2 > 200 && anders > 500, "Angedockt: Lesezeile liegt im Streifen (Streifenhöhe " + std::to_string(sH) + "): oben unverändert, unten Text (" + std::to_string(gelb2) + " Schrift-Pixel)");
				} else zeile("       Direct2D im Streifen nicht verfügbar - Lesezeilen-Prüfung übersprungen");
				mShaderAusnahmen.clear();
				// zurück auf die große Ausgabe
				freigeben(mZiel); mZiel = altesZiel; mAusB = B; mAusH = H;
				d2dAbbauen(); { const HRESULT hz = d2dAufbauen(ziel); if (FAILED(hz)) zeile("       Direct2D-Neuaufbau fehlgeschlagen"); }
			}
			freigeben(lager2); freigeben(ziel2);
			// Gegenprobe: nach dem Zurücksetzen ist Zoom 4 wieder pixelgleich wie vorher.
			auto wieder = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
			pruefe(wieder == aus, "Nach dem Streifen-Test: Vollbild-Ausgabe wieder pixelgleich zum ersten Zoom-4-Bild");
		}

		// 6h. Kantenscharf und Säume entfernen (800x600, eigene Quellbilder; Kanten-Muster in 4K folgt am Ende)
		{
			auto txt = [](double v, int n = 3) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
			auto neueQuelle = [&](const std::vector<uint32_t>& q) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q.data()); };
			// Ein Quellbild mit GDI zeichnen: Hintergrundfarbe, dann die übergebene Zeichenfunktion.
			auto gdiBild = [&](COLORREF grund, auto&& zeichne) {
				BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
				bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
				void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr);
				HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
				HGDIOBJ alt = SelectObject(dc, bmp);
				RECT r{ 0, 0, B, H }; HBRUSH pinsel = CreateSolidBrush(grund); FillRect(dc, &r, pinsel); DeleteObject(pinsel);
				SetBkMode(dc, TRANSPARENT);
				zeichne(dc);
				GdiFlush();
				std::vector<uint32_t> v(size_t(B) * H); memcpy(v.data(), bits, v.size() * 4);
				for (auto& p : v) p |= 0xFF000000;
				SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
				return v;
			};
			auto schriftArt = [&](HDC dc, int px, const wchar_t* art, DWORD qualitaet, COLORREF farbe, int x, int y, const wchar_t* t) {
				HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, qualitaet, 0, art);
				HGDIOBJ af = SelectObject(dc, f); SetTextColor(dc, farbe); TextOutW(dc, x, y, t, int(wcslen(t))); SelectObject(dc, af); DeleteObject(f);
			};
			auto mittlereAbweichung = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int x0, int y0, int x1, int y1) {
				double s = 0; size_t n = 0;
				for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) for (int k = 0; k < 3; k++) { s += abs(kanal(a[size_t(yy) * B + xx], k) - kanal(b[size_t(yy) * B + xx], k)); n++; }
				return s / double(n);
			};

			// --- Foto-Schutz: weicher Verlauf, leichtes Rauschen, starkes Rauschen (Zoom 3, Ursprung 0/0: Quell-Spalten 0-80 / 80-160 / 160-240) ---
			{
				std::vector<uint32_t> foto(size_t(B) * H, 0xFF000000);
				uint32_t zufall = 12345;
				auto zz = [&]() { zufall = zufall * 1664525u + 1013904223u; return int((zufall >> 16) & 0xFF); };
				for (int yy = 0; yy < 200; yy++) for (int xx = 0; xx < 240; xx++) {
					const int r0 = 40 + xx * 2 / 3 + yy / 4, g0 = 60 + yy * 2 / 3, b0 = 180 - xx / 2;   // weicher Farbverlauf
					int r = r0, g = g0, b = b0;
					if (xx >= 80 && xx < 160) { r += zz() * 80 / 255 - 40; g += zz() * 80 / 255 - 40; b += zz() * 80 / 255 - 40; }  // Foto mit Rauschen +-40
					else if (xx >= 160) { r = zz(); g = zz(); b = zz(); }                                                             // Rauschbild, volle Spanne
					foto[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t(std::max(0, std::min(255, r))) << 16) | (uint32_t(std::max(0, std::min(255, g))) << 8) | uint32_t(std::max(0, std::min(255, b)));
				}
				neueQuelle(foto);
				for (int entf = 0; entf < 2; entf++) {   // ohne und mit "Säume entfernen": auch dann darf das Foto nicht geschärft werden
				lm_setzeSchriftEntfaerben(entf);
				auto bkF = lauf(0, 0, 3, 0, 2, 0, keineMaus, nullptr);
				auto ksF = lauf(0, 0, 3, 0, 3, 0, keineMaus, entf ? nullptr : L"kantenscharf-foto");
				mTestSchutzAus = 1.0f;
				auto ksOhneSchutz = lauf(0, 0, 3, 0, 3, 0, keineMaus, nullptr);
				mTestSchutzAus = 0.0f;
				lm_setzeSchriftEntfaerben(1);
				const double glatt = mittlereAbweichung(ksF, bkF, 6, 6, 234, 594), leicht = mittlereAbweichung(ksF, bkF, 246, 6, 474, 594), stark = mittlereAbweichung(ksF, bkF, 486, 6, 714, 594);
				const double glattO = mittlereAbweichung(ksOhneSchutz, bkF, 6, 6, 234, 594), leichtO = mittlereAbweichung(ksOhneSchutz, bkF, 246, 6, 474, 594), starkO = mittlereAbweichung(ksOhneSchutz, bkF, 486, 6, 714, 594);
				const std::string sfx = entf ? " (Säume entfernen an)" : "";
				zeile("       Foto-Schutz" + sfx + ", mittlere Abweichung kantenscharf gegen bikubisch (Stufen 0-255): Verlauf " + txt(glatt, 2) + ", Rauschen +-40 " + txt(leicht, 2) + ", Rauschbild " + txt(stark, 2) +
					" | ohne Schutz: " + txt(glattO, 2) + ", " + txt(leichtO, 2) + ", " + txt(starkO, 2));
				pruefe(glatt <= 1.0 && leicht <= 4.0 && stark <= 6.0, "Foto-Schutz" + sfx + ": Verlauf, Foto mit Rauschen und Rauschbild werden mit kantenscharf fast so wie bikubisch (Abweichung " + txt(glatt, 2) + " / " + txt(leicht, 2) + " / " + txt(stark, 2) + " von 255)");
				pruefe(leichtO > 3.0 * leicht + 3.0 && starkO > 3.0 * stark + 3.0, "Gegenprobe" + sfx + ": reines Schärfen ohne Schutz verändert das Foto mit Rauschen deutlich (Abweichung " + txt(leichtO, 2) + " statt " + txt(leicht, 2) + ", Rauschbild " + txt(starkO, 2) + " statt " + txt(stark, 2) + ")");
				}
			}
			// --- Foto-Schutz für WEICHE Fotos ohne Rauschen (Lupenvergleich 25.10.: Haut im Wikipedia-Foto bekam helle Flecken, weil flache Stellen auf
			//     die hellste/dunkelste Farbe der Umgebung einrasteten). Links weiche Farbflecken mit einer dunklen, unscharfen Kante, rechts Schrift. ---
			{
				std::vector<uint32_t> weich(size_t(B) * H, 0xFFFFFFFF);
				for (int yy = 0; yy < 200; yy++) for (int xx = 0; xx < 160; xx++) {
					auto blob = [&](double cx, double cy, double s) { const double dx = xx - cx, dy = yy - cy; return std::exp(-(dx * dx + dy * dy) / (s * s)); };
					const double k = 1.0 / (1.0 + std::exp(-(xx + 0.5 * yy - 150.0) / 2.5));   // dunkle, leicht unscharfe Kante (wie ein Fingerrand)
					double r = 200 + 40 * blob(50, 60, 30) - 30 * blob(110, 140, 35), g = 160 + 30 * blob(50, 60, 30) - 20 * blob(110, 140, 35), b = 140 + 20 * blob(90, 40, 25);
					r = r * (1 - k) + 50 * k; g = g * (1 - k) + 30 * k; b = b * (1 - k) + 30 * k;
					weich[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t(std::lround(r)) << 16) | (uint32_t(std::lround(g)) << 8) | uint32_t(std::lround(b));
				}
				auto schrift = gdiBild(RGB(255, 255, 255), [&](HDC dc) { schriftArt(dc, 14, L"Segoe UI", ANTIALIASED_QUALITY, RGB(0, 0, 0), 170, 20, L"Lupe 0123"); schriftArt(dc, 14, L"Segoe UI", ANTIALIASED_QUALITY, RGB(0, 0, 0), 170, 60, L"Haut Foto"); });
				for (int yy = 0; yy < 200; yy++) for (int xx = 165; xx < 260; xx++) weich[size_t(yy) * B + xx] = schrift[size_t(yy) * B + xx];
				schreibeBmp(ordner + L"\\weiches-foto-quelle.bmp", (const uint8_t*)weich.data(), B * 4, B, H);
				neueQuelle(weich);
				auto bkW = lauf(0, 0, 3, 0, 2, 0, keineMaus, nullptr);
				auto ksW = lauf(0, 0, 3, 0, 3, 0, keineMaus, L"kantenscharf-weiches-foto");
				mTestSchutzAus = 1.0f; mTestTonAus = 1.0f; auto ksWO = lauf(0, 0, 3, 0, 3, 0, keineMaus, nullptr); mTestSchutzAus = 0.0f; mTestTonAus = 0.0f;   // Gegenprobe ohne Schutz und ohne ortsnahe Tonfarben (die glätten flache Fotostellen ebenfalls)
				// Flächen links der Kante (Quelle x < 40, die Kante liegt bei x + y/2 = 150): dort entstanden die Flecken. Die weiche Kante selbst wird geschärft
				// (bekannte, kleinere Schwäche: Fotokanten bekommen einen leichten Doppelrand) und zählt hier nicht.
				const double fotoAbw = mittlereAbweichung(ksW, bkW, 6, 6, 120, 594), fotoAbwO = mittlereAbweichung(ksWO, bkW, 6, 6, 120, 594);
				const double textAbw = mittlereAbweichung(ksW, bkW, 510, 40, 760, 240);
				zeile("       Weiches Foto: Abweichung kantenscharf gegen bikubisch " + txt(fotoAbw, 2) + " (ohne Schutz " + txt(fotoAbwO, 2) + "), Schrift daneben " + txt(textAbw, 2));
				pruefe(fotoAbw <= 0.5 && fotoAbwO >= 2.0 * fotoAbw + 0.5, "Foto-Schutz: weiches Foto (Farbflecken) wird mit kantenscharf in den Flächen wie bikubisch gezeichnet, keine Flecken (Abweichung " + txt(fotoAbw, 2) + " von 255); Gegenprobe ohne Schutz " + txt(fotoAbwO, 2));
				pruefe(textAbw >= 3.0 * fotoAbw + 2.0, "Gegenprobe: die Schrift im selben Bild wird weiter geschärft (Abweichung zu bikubisch " + txt(textAbw, 2) + ")");
			}

			// --- Foto-Flächen (Lupenvergleich Kap. 7.1, 26.10.: Briefmarken wirkten flächig, weiche Fotokanten bekamen einen Doppelrand). Links ein feines, fast
			//     zweitöniges Muster mit JPEG-Rauschen (Briefmarken-Zeichnung, Gold auf Oliv), in der Mitte eine weiche Kante zwischen zwei verrauschten Fototönen, unten
			//     Schrift auf Weiß (ClearType und Graustufen). Foto-Flächen müssen wie bikubisch gezeichnet werden, die Schrift unverändert scharf bleiben. ---
			{
				std::vector<uint32_t> fm(size_t(B) * H, 0xFFFFFFFF);
				uint32_t zuf = 777;
				auto zr = [&]() { zuf = zuf * 1664525u + 1013904223u; return int((zuf >> 16) & 0xFF) * 5 / 255 - 2; };   // Rauschen -2..+2
				auto kl = [](double v) { return uint32_t(std::max(0, std::min(255, int(std::lround(v))))); };
				for (int yy = 0; yy < 150; yy++) for (int xx = 0; xx < 200; xx++) {
					double r, g, b;
					if (xx < 100) {   // Muster: Wellen mit Schlangenlinien, Linien 1-2 Pixel breit, Gold (235,225,170) auf Oliv (120,110,30)
						const double w = 0.5 + 0.5 * std::sin(1.9 * xx + 4.0 * std::sin(0.31 * yy) + 0.6 * std::sin(0.8 * yy)), k = std::pow(w, 1.5);
						r = 120 + 115 * k; g = 110 + 115 * k; b = 30 + 140 * k;
					} else {          // weiche Kante (Breite ~4 Pixel, schräg) zwischen Hell (200,180,150) und Dunkel (60,70,90)
						const double k = 1.0 / (1.0 + std::exp(-(xx + 0.2 * yy - 155.0) / 1.6));
						r = 200 * (1 - k) + 60 * k; g = 180 * (1 - k) + 70 * k; b = 150 * (1 - k) + 90 * k;
					}
					fm[size_t(yy) * B + xx] = 0xFF000000 | (kl(r + zr()) << 16) | (kl(g + zr()) << 8) | kl(b + zr());
				}
				auto fs = gdiBild(RGB(255, 255, 255), [&](HDC dc) {
					schriftArt(dc, 14, L"Segoe UI", CLEARTYPE_QUALITY, RGB(0, 0, 0), 5, 160, L"Schrift ClearType 0123"); schriftArt(dc, 14, L"Segoe UI", ANTIALIASED_QUALITY, RGB(0, 0, 0), 5, 178, L"Schrift Graustufen 0123");
					schriftArt(dc, 14, L"Segoe UI", CLEARTYPE_QUALITY, RGB(200, 0, 0), 150, 160, L"Rot 0123"); });
				for (int yy = 155; yy < 200; yy++) for (int xx = 0; xx < 240; xx++) fm[size_t(yy) * B + xx] = fs[size_t(yy) * B + xx];
				schreibeBmp(ordner + L"\\foto-flaechen-quelle.bmp", (const uint8_t*)fm.data(), B * 4, B, H);
				neueQuelle(fm);
				auto bkP = lauf(0, 0, 3, 0, 2, 0, keineMaus, nullptr);
				auto ksP = lauf(0, 0, 3, 0, 3, 0, keineMaus, L"kantenscharf-foto-flaechen");
				mTestFotoFlaecheAus = 1.0f; auto ksPO = lauf(0, 0, 3, 0, 3, 0, keineMaus, L"kantenscharf-foto-flaechen-ohne-erkennung"); mTestFotoFlaecheAus = 0.0f;
				const double muster = mittlereAbweichung(ksP, bkP, 15, 15, 285, 435), musterO = mittlereAbweichung(ksPO, bkP, 15, 15, 285, 435);
				const double kante = mittlereAbweichung(ksP, bkP, 345, 15, 585, 435), kanteO = mittlereAbweichung(ksPO, bkP, 345, 15, 585, 435);
				auto stark = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int x0, int y0, int x1, int y1) {   // Pixel mit Abweichung über 8 Stufen (ein Doppelrand ist schmal: der Mittelwert verdünnt ihn)
					int n = 0;
					for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) { int m = 0; for (int k = 0; k < 3; k++) m = std::max(m, abs(kanal(a[size_t(yy) * B + xx], k) - kanal(b[size_t(yy) * B + xx], k))); if (m > 8) n++; }
					return n;
				};
				const int kanteN = stark(ksP, bkP, 345, 15, 585, 435), kanteNO = stark(ksPO, bkP, 345, 15, 585, 435);
				const double schriftD = mittlereAbweichung(ksP, ksPO, 15, 470, 700, 590), schriftB = mittlereAbweichung(ksP, bkP, 15, 470, 700, 590);
				zeile("       Foto-Flächen, Abweichung kantenscharf gegen bikubisch: feines Muster " + txt(muster, 2) + " (ohne Erkennung " + txt(musterO, 2) + "), weiche Kante " + txt(kante, 2) + " (ohne " + txt(kanteO, 2) +
					"), Pixel über 8 Stufen an der weichen Kante " + std::to_string(kanteN) + " (ohne " + std::to_string(kanteNO) + "), Schrift: Änderung durch die Erkennung " + txt(schriftD, 3) + ", Abstand zu bikubisch " + txt(schriftB, 2));
				pruefe(muster <= 1.5 && musterO >= 3.0 * muster + 1.0, "Foto-Flächen: ein feines Muster mit Rauschen (Briefmarke) wird mit kantenscharf wie bikubisch gezeichnet, nicht flächig/ölbildartig (Abweichung " + txt(muster, 2) + ")");
				pruefe(kanteN <= 50 && kanteNO >= 4 * kanteN + 200, "Foto-Flächen: eine weiche Fotokante bekommt keinen Doppelrand, sie wird wie bikubisch gezeichnet (" + std::to_string(kanteN) + " Pixel weichen über 8 Stufen ab, ohne Erkennung " + std::to_string(kanteNO) + ")");
				pruefe(musterO > 3.0, "Gegenprobe: ohne Foto-Flächen-Erkennung weicht das Briefmarken-Muster deutlich von bikubisch ab (" + txt(musterO, 2) + ")");
				pruefe(schriftD <= 0.05, "Foto-Flächen: Schrift (ClearType, Graustufen, farbig) auf Weiß ändert sich durch die Erkennung nicht (Änderung " + txt(schriftD, 3) + ")");
				pruefe(schriftB >= 3.0, "Gegenprobe: die Schrift bleibt gegenüber bikubisch geschärft (Abstand " + txt(schriftB, 2) + ")");
			}

			// --- Zweifarbig auf Farbflächen (Volltest 27.10.: Schrift auf grünen, grauen, blauen Knöpfen unlesbar, weil die mittlere Helligkeit der Umgebung
			//     über die Richtung entschied). Knöpfe in 100-%-Größe auf Weiß, dazu rote Schrift auf gleich hellem Grün. Die Schrift muss in Schriftfarbe
			//     erscheinen, die Fläche in Grundfarbe; Gegenprobe: die alte Regel versagt hier. ---
			{
				struct Knopf { RECT r; COLORREF grund, schrift; const wchar_t* text; const char* name; };
				const Knopf knoepfe[] = {
					{ { 8, 8, 98, 40 }, RGB(0x22, 0xAA, 0x44), RGB(255, 255, 255), L"Gruen", "Weiß auf Grün" },
					{ { 108, 8, 198, 40 }, RGB(0x99, 0x99, 0x99), RGB(0, 0, 0), L"Grau", "Schwarz auf Grau" },
					{ { 8, 160, 98, 192 }, RGB(0x00, 0x5F, 0xB8), RGB(255, 255, 255), L"Speichern", "Weiß auf Blau" },
					{ { 8, 60, 258, 96 }, RGB(0x6E, 0x8C, 0x50), RGB(0xC8, 0x50, 0x50), L"Rot auf Gruen", "Rot auf gleich hellem Grün" },
					{ { 108, 110, 198, 142 }, RGB(0x18, 0x1A, 0x20), RGB(0xEB, 0xEB, 0xEB), L"Dunkel", "Hell auf Dunkel" },
				};
				auto bild = gdiBild(RGB(255, 255, 255), [&](HDC dc) {
					for (const Knopf& k : knoepfe) {
						HBRUSH br = CreateSolidBrush(k.grund); FillRect(dc, &k.r, br); DeleteObject(br);
						schriftArt(dc, 14, L"Segoe UI", CLEARTYPE_QUALITY, k.schrift, k.r.left + 10, k.r.top + (k.r.bottom - k.r.top - 19) / 2, k.text);
					}
				});
				schreibeBmp(ordner + L"\\zweifarbig-flaechen-quelle.bmp", (const uint8_t*)bild.data(), B * 4, B, H);
				neueQuelle(bild);
				const float zz = 3.0f;
				auto zwN = lauf(0, 0, zz, 3, 2, 0, keineMaus, L"zweifarbig-flaechen");
				mTestZweiAlt = true; auto zwA = lauf(0, 0, zz, 3, 2, 0, keineMaus, L"zweifarbig-flaechen-alte-regel"); mTestZweiAlt = false;
				auto rgbv = [](COLORREF c) { return 0xFF000000u | (uint32_t(GetRValue(c)) << 16) | (uint32_t(GetGValue(c)) << 8) | uint32_t(GetBValue(c)); };
				auto abst = [&](uint32_t a, uint32_t b) { int m = 0; for (int s = 0; s < 3; s++) m = std::max(m, abs(kanal(a, s) - kanal(b, s))); return m; };
				// Anteil der Schrift- bzw. Grundpixel eines Knopfs, die im Ergebnis näher an der Schrift- (gelb) bzw. Grundfarbe (blau) liegen
				auto werte = [&](const std::vector<uint32_t>& aus, const Knopf& k, double& schriftOk, double& grundOk) {
					const uint32_t g = rgbv(k.grund), s = rgbv(k.schrift);
					int nS = 0, okS = 0, nG = 0, okG = 0;
					for (int y = int(k.r.top * zz); y < std::min(H, int(k.r.bottom * zz)); y++) for (int x = int(k.r.left * zz); x < std::min(B, int(k.r.right * zz)); x++) {   // nur, was im Ausschnitt liegt
						const int sx = int((x + 0.5) / zz), sy = int((y + 0.5) / zz);
						const uint32_t q = bild[size_t(sy) * B + sx];
						const bool istSchrift = abst(q, g) * 2 > abst(s, g) + 20;   // deutlich in Richtung Schriftfarbe (ClearType-Ränder zählen nicht)
						bool nahSchrift = false;   // Grund: 3 Pixel Abstand zu Schrift und Rand
						for (int dy = -3; dy <= 3 && !nahSchrift; dy++) for (int dx = -3; dx <= 3; dx++) { const uint32_t n = bild[size_t(sy + dy) * B + sx + dx]; if (abst(n, g) > 12) { nahSchrift = true; break; } }
						const uint32_t a = aus[size_t(y) * B + x];
						const bool gelb = abst(a, 0xFFFFEB1A) < abst(a, 0xFF001459);
						if (istSchrift && abst(q, g) > abst(s, g) * 3 / 4) { nS++; okS += gelb; }
						else if (!nahSchrift) { nG++; okG += !gelb; }
					}
					schriftOk = nS ? double(okS) / nS : 0; grundOk = nG ? double(okG) / nG : 0;
				};
				bool alteVersagt = false;
				for (const Knopf& k : knoepfe) {
					double sN, gN, sA, gA; werte(zwN, k, sN, gN); werte(zwA, k, sA, gA);
					zeile("       Zweifarbig " + std::string(k.name) + ": Schrift gelb " + txt(sN * 100, 0) + " % (alte Regel " + txt(sA * 100, 0) + " %), Fläche blau " + txt(gN * 100, 0) + " % (alt " + txt(gA * 100, 0) + " %)");
					pruefe(sN >= 0.80 && gN >= 0.97, std::string("Zweifarbig auf Farbfläche, ") + k.name + ": Schrift in Schriftfarbe (" + txt(sN * 100, 0) + " %), Fläche in Grundfarbe (" + txt(gN * 100, 0) + " %)");
					alteVersagt = alteVersagt || sA < 0.5 || gA < 0.8;
				}
				pruefe(alteVersagt, "Gegenprobe: die alte Regel (mittlere Helligkeit) versagt auf mindestens einer dieser Farbflächen");
			}

			// --- Zweifarbig: sehr große fette Überschriften und Ecken von Farbflächen (28.10.: Sprenkel im Innern dicker Striche - der 10er-Ring gleicht dort ganz,
			//     also galt das Innere als "Fläche" = Grund; kleine Winkel in Schriftfarbe an den Ecken einer Farbfläche). Geometrische Buchstaben in 100-%-Größe:
			//     H und Ring aus 14 Pixel dicken Strichen (= 28 bei 200 %), schwarz auf Weiß; daneben ein Knopf 150 x 90 mit Grundfarbe. Gegenprobe: ohne die Regeln vom 28.10. ---
			{
				std::vector<uint32_t> ub(size_t(B) * H, 0xFFFFFFFF);
				auto fuell = [&](int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) ub[size_t(y) * B + x] = c; };
				fuell(20, 20, 34, 110, 0xFF000000); fuell(70, 20, 84, 110, 0xFF000000); fuell(34, 58, 70, 72, 0xFF000000);   // H
				for (int y = 20; y < 110; y++) for (int x = 100; x < 190; x++) { const double dx = x - 145 + 0.5, dy = y - 65 + 0.5, r = sqrt(dx * dx + dy * dy); if (r < 45 && r > 31) ub[size_t(y) * B + x] = 0xFF000000; }   // O
				fuell(210, 20, 360, 110, 0xFF2255AA);   // Knopf
				neueQuelle(ub);
				const float zu = 2.0f;
				auto messeUe = [&](const std::vector<uint32_t>& aus, double& innenOk, double& eckeOk) {
					auto gelbAt = [&](int x, int y) {
						const uint32_t a = aus[size_t(y * 2 + 1) * B + x * 2 + 1];
						const int dg = std::max({ abs(kanal(a, 0) - 0x1A), abs(kanal(a, 1) - 0xEB), abs(kanal(a, 2) - 0xFF) }), db = std::max({ abs(kanal(a, 0) - 0x59), abs(kanal(a, 1) - 0x14), abs(kanal(a, 2) - 0x00) });
						return dg < db;
					};
					int n = 0, ok = 0, ne = 0, oke = 0;
					for (int y = 5; y < 125; y++) for (int x = 5; x < 195; x++) {
						bool innen = ub[size_t(y) * B + x] == 0xFF000000;
						for (int dy = -3; dy <= 3 && innen; dy++) for (int dx = -3; dx <= 3; dx++) if (ub[size_t(y + dy) * B + x + dx] != 0xFF000000) { innen = false; break; }
						if (innen) { n++; ok += gelbAt(x, y); }
					}
					const int ecken[4][2] = { { 210, 20 }, { 348, 20 }, { 210, 98 }, { 348, 98 } };   // 12 x 12 Pixel in jeder Ecke des Knopfs
					for (const auto& e : ecken) for (int y = e[1]; y < e[1] + 12; y++) for (int x = e[0]; x < e[0] + 12; x++) { ne++; oke += !gelbAt(x, y); }
					innenOk = n ? double(ok) / n : 0; eckeOk = ne ? double(oke) / ne : 0;
				};
				auto ueN = lauf(0, 0, zu, 3, 0, 0, keineMaus, L"zweifarbig-fette-ueberschrift");
				mTestZweiV1 = true; auto ueA = lauf(0, 0, zu, 3, 0, 0, keineMaus, L"zweifarbig-fette-ueberschrift-ohne-regeln"); mTestZweiV1 = false;
				schreibeBmp(ordner + L"\\zweifarbig-fette-ueberschrift-quelle.bmp", (const uint8_t*)ub.data(), B * 4, B, H);
				double iN, eN, iA, eA; messeUe(ueN, iN, eN); messeUe(ueA, iA, eA);
				zeile("       Zweifarbig fette Überschrift: Innenpixel in Schriftfarbe " + txt(iN * 100, 1) + " % (ohne die Regeln " + txt(iA * 100, 1) + " %), Knopf-Ecken in Grundfarbe " + txt(eN * 100, 1) + " % (ohne " + txt(eA * 100, 1) + " %)");
				// Grenze (bekannt): Strich und Streifen in einer Fläche (Rand neben dem Text im Knopf) sind lokal nicht trennbar; die Fläche zählt bei Strich-Verdacht
				// 10 statt 30 Stimmen - mehr hätte die Knöpfe oben verschlechtert. Darum hier nur die Richtung prüfen, die Zahlen stehen im Bericht (werkzeug\\sprenkel-messen.py).
				pruefe(iN >= iA + 0.03, "Zweifarbig, fette Überschrift (Striche 14 Pixel): mehr Innenpixel in Schriftfarbe als ohne die Regeln (" + txt(iN * 100, 1) + " % gegen " + txt(iA * 100, 1) + " %)");
				pruefe(eN >= 0.90, "Zweifarbig, Ecken einer Farbfläche: kaum Winkel in Schriftfarbe (" + txt(eN * 100, 1) + " % Grund)");
				pruefe(eA < eN - 0.03, "Gegenprobe: ohne die Regeln vom 28.10. bleiben mehr Winkel an den Knopf-Ecken (" + txt(eA * 100, 1) + " % Grund)");
			}

			// --- Zweifarbig: dünne Linien und gerade Flächenkanten (29.10.): 1-2 Pixel breite graue Linien (Eingabefeld-Rahmen, Trennlinien) wurden gestrichelt gefärbt, Ränder
			//     zwischen zwei Flächen krümelig, weil die weiten Ringe je Pixel Anderes sahen (Nachbarbuchstaben). (a) Szene (Zoom 2): 1-Pixel-Linie auf Weiß, 2-Pixel-Linie senkrecht
			//     auf Weiß, 1-Pixel-Linie auf dunklem Grund, mit "Buchstaben"-Blöcken in 8-30 Pixel Abstand: zu >= 98 % durchgehend in Schriftfarbe. (b) Echter Ausschnitt aus dem
			//     Excel-Menüband (probe\testdaten\zweifarbig-excel-band.bmp, 320 x 110, bilinear, Zoom 2): dunkelgrauer Streifen / Linie / hellgraues Band - beide Flächen sind Grund,
			//     im Streifen der Kante darf nichts gelb sein; Gegenprobe: ohne die Regel vom 29.10. stehen dort viele gelbe Strichel. ---
			{
				std::vector<uint32_t> lb(size_t(B) * H, 0xFFFFFFFF);
				auto fuellL = [&](int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) lb[size_t(y) * B + x] = c; };
				fuellL(250, 20, 390, 110, 0xFF202020);   // dunkler Grund
				fuellL(20, 40, 190, 41, 0xFF808080);     // 1 Pixel waagrecht auf Weiß
				fuellL(210, 20, 212, 110, 0xFF808080);   // 2 Pixel senkrecht auf Weiß
				fuellL(250, 65, 390, 66, 0xFF808080);    // 1 Pixel waagrecht auf Dunkel
				for (int i = 0; i < 9; i++) { fuellL(40 + 17 * i, 52, 45 + 17 * i, 62, 0xFF000000); fuellL(33 + 15 * i, 14, 38 + 15 * i, 24, 0xFF000000); }   // Blöcke unter/über der Linie 1
				for (int i = 0; i < 6; i++) fuellL(222, 24 + 13 * i, 230, 31 + 13 * i, 0xFF000000);                                                         // Blöcke neben Linie 2
				for (int i = 0; i < 9; i++) { fuellL(262 + 14 * i, 78, 267 + 14 * i, 88, 0xFFE0E0E0); fuellL(260 + 14 * i, 40, 265 + 14 * i, 50, 0xFFE0E0E0); }   // helle Blöcke im Dunkeln
				neueQuelle(lb);
				auto gelbL = [&](const std::vector<uint32_t>& aus, int x, int y) {
					const uint32_t a = aus[size_t(y * 2 + 1) * B + x * 2 + 1];
					const int dg = std::max({ abs(kanal(a, 0) - 0x1A), abs(kanal(a, 1) - 0xEB), abs(kanal(a, 2) - 0xFF) }), db = std::max({ abs(kanal(a, 0) - 0x59), abs(kanal(a, 1) - 0x14), abs(kanal(a, 2) - 0x00) });
					return dg < db;
				};
				auto liN = lauf(0, 0, 2.0f, 3, 0, 0, keineMaus, L"zweifarbig-linien");
				schreibeBmp(ordner + L"\\zweifarbig-linien-quelle.bmp", (const uint8_t*)lb.data(), B * 4, B, H);
				int n1 = 0, o1 = 0, n2 = 0, o2 = 0, n3 = 0, o3 = 0;
				for (int x = 30; x < 180; x++) { n1++; o1 += gelbL(liN, x, 40); }
				for (int y = 30; y < 100; y++) { n2++; o2 += gelbL(liN, 210, y) && gelbL(liN, 211, y); }
				for (int x = 260; x < 380; x++) { n3++; o3 += gelbL(liN, x, 65); }
				zeile("       Zweifarbig Linien: 1 Px auf Weiß " + txt(100.0 * o1 / n1, 1) + " %, 2 Px senkrecht " + txt(100.0 * o2 / n2, 1) + " %, 1 Px auf Dunkel " + txt(100.0 * o3 / n3, 1) + " % in Schriftfarbe");
				pruefe(o1 >= n1 * 0.98, "Zweifarbig: 1-Pixel-Linie auf Weiß durchgehend in Schriftfarbe (" + txt(100.0 * o1 / n1, 1) + " %)");
				pruefe(o2 >= n2 * 0.98, "Zweifarbig: 2-Pixel-Linie senkrecht durchgehend in Schriftfarbe (" + txt(100.0 * o2 / n2, 1) + " %)");
				pruefe(o3 >= n3 * 0.98, "Zweifarbig: 1-Pixel-Linie auf dunklem Grund durchgehend in Schriftfarbe (" + txt(100.0 * o3 / n3, 1) + " %)");

				// (b) echter Ausschnitt
				wchar_t exePfad[MAX_PATH] = {}; GetModuleFileNameW(nullptr, exePfad, MAX_PATH);
				std::wstring bandPfad = exePfad; bandPfad = bandPfad.substr(0, bandPfad.find_last_of(L'\\')) + L"\\..\\testdaten\\zweifarbig-excel-band.bmp";
				int bb = 0, bh = 0; std::vector<uint32_t> band;
				if (!bmpLesen(bandPfad, bb, bh, band) || bb > B || bh > H) zeile("       Zweifarbig Excel-Band: Testdatei fehlt (" + std::string("probe\\testdaten") + ") - übersprungen");
				else {
					std::vector<uint32_t> pb(size_t(B) * H, 0xFFFFFFFF);
					for (int y = 0; y < bh; y++) for (int x = 0; x < bb; x++) pb[size_t(y) * B + x] = band[size_t(y) * bb + x];
					neueQuelle(pb);
					auto bN = lauf(0, 0, 2.0f, 3, 1, 0, keineMaus, L"zweifarbig-excel-band");
					mTestLinieAus = true; auto bA = lauf(0, 0, 2.0f, 3, 1, 0, keineMaus, L"zweifarbig-excel-band-ohne-regel"); mTestLinieAus = false;
					auto zaehle = [&](const std::vector<uint32_t>& aus) {   // gelbe Pixel in den Ausgabezeilen der Kante (Quellzeilen 152-158 des Ausschnitts: dort liegen Streifen, Linie, Band)
						int n = 0;
						for (int y = 2 * 52; y < 2 * 59; y++) for (int x = 60; x < 560; x++) {
							const uint32_t a = aus[size_t(y) * B + x];
							const int dg = std::max({ abs(kanal(a, 0) - 0x1A), abs(kanal(a, 1) - 0xEB), abs(kanal(a, 2) - 0xFF) }), db = std::max({ abs(kanal(a, 0) - 0x59), abs(kanal(a, 1) - 0x14), abs(kanal(a, 2) - 0x00) });
							n += dg < db;
						}
						return n;
					};
					const int nN = zaehle(bN), nA = zaehle(bA);
					schreibeBmp(ordner + L"\\zweifarbig-excel-band-quelle.bmp", (const uint8_t*)pb.data(), B * 4, B, H);
					zeile("       Zweifarbig Excel-Band: gelbe Pixel an der Kante " + std::to_string(nN) + " (ohne die Regel " + std::to_string(nA) + ")");
					pruefe(nN <= 40, "Zweifarbig: Kante zwischen zwei grauen Flächen ohne gelbe Strichel (" + std::to_string(nN) + " Pixel)");
					pruefe(nA >= nN + 150, "Gegenprobe: ohne die Regel vom 29.10. stehen an der Kante viele gelbe Strichel (" + std::to_string(nA) + " Pixel)");
				}
			}

			// --- Zweifarbig: Schatten und lange Streifen (29.10.): Excel-Tooltip (probe\testdaten\zweifarbig-excel-schatten.bmp, 320 x 100, Dark Mode 200 %, Zoom 2, Ringe wie bei 200 %):
			//     unter dem Text liegt ein 9 Zeilen hoher, langer weißer Streifen (Tooltip), darunter Rand und weicher Schatten. Ringe sahen dort je Pixel Anderes (Text darüber, dunkler Grund
			//     darunter) und färbten Punktreihen. Neu: Farbe 64 Pixel weit gleich = Streifen = Grund. Geprüft: Streifen ohne Punkte, Text (Zeilen 448-462) bitgleich zur Gegenprobe (Bit 8192). ---
			{
				wchar_t exePfad2[MAX_PATH] = {}; GetModuleFileNameW(nullptr, exePfad2, MAX_PATH);
				std::wstring schPfad = exePfad2; schPfad = schPfad.substr(0, schPfad.find_last_of(L'\\')) + L"\\..\\testdaten\\zweifarbig-excel-schatten.bmp";
				int sb = 0, sh = 0; std::vector<uint32_t> sch;
				if (!bmpLesen(schPfad, sb, sh, sch) || sb > B || sh > H) zeile("       Zweifarbig Schatten: Testdatei fehlt (probe\\testdaten) - übersprungen");
				else {
					std::vector<uint32_t> pb(size_t(B) * H);
					for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) pb[size_t(y) * B + x] = sch[size_t(std::min(y, sh - 1)) * sb + std::min(x, sb - 1)];   // Rand nach außen fortgesetzt (wie der echte Bildschirm: dunkler Grund unter dem Schatten)
					neueQuelle(pb);
					const float zweiMassVorher = mZweiMass; mZweiMass = 1.0f;
					auto sN = lauf(0, 0, 2.0f, 3, 1, 0, keineMaus, L"zweifarbig-excel-schatten");
					mTestWeichAus = true; auto sA = lauf(0, 0, 2.0f, 3, 1, 0, keineMaus, L"zweifarbig-excel-schatten-ohne-regel"); mTestWeichAus = false;
					mZweiMass = zweiMassVorher;
					auto gelbS = [&](const std::vector<uint32_t>& aus, int x, int y) {
						const uint32_t a = aus[size_t(y) * B + x];
						const int dg = std::max({ abs(kanal(a, 0) - 0x1A), abs(kanal(a, 1) - 0xEB), abs(kanal(a, 2) - 0xFF) }), db = std::max({ abs(kanal(a, 0) - 0x59), abs(kanal(a, 1) - 0x14), abs(kanal(a, 2) - 0x00) });
						return dg < db;
					};
					int streifenN = 0, streifenA = 0, textGleich = 0, textN = 0;
					for (int y = 2 * 64 + 2; y < 2 * 70; y++) for (int x = 120; x < 600; x++) { streifenN += gelbS(sN, x, y); streifenA += gelbS(sA, x, y); }   // Quellzeilen 469-474, Spalten 60-300
					for (int y = 2 * 43; y < 2 * 58; y++) for (int x = 60; x < 600; x++) { textN++; textGleich += sN[size_t(y) * B + x] == sA[size_t(y) * B + x]; }   // Textzeilen 448-462
					zeile("       Zweifarbig Schatten/Streifen: gelbe Pixel im weißen Streifen " + std::to_string(streifenN) + " (ohne die Regel " + std::to_string(streifenA) + "), Textzeilen gleich " + txt(100.0 * textGleich / std::max(1, textN), 2) + " %");
					pruefe(streifenN <= 20, "Zweifarbig: langer Streifen unter dem Text ohne Punktreihen (" + std::to_string(streifenN) + " Pixel)");
					pruefe(textGleich == textN, "Zweifarbig: Text bleibt mit der Streifen-Regel unverändert (" + std::to_string(textN - textGleich) + " abweichende Pixel)");
					pruefe(streifenA >= streifenN + 150, "Gegenprobe: ohne die Streifen-Regel (Bit 8192) stehen dort Punktreihen (" + std::to_string(streifenA) + " Pixel)");
				}
			}

			// --- Zweifarbig mit Textwissen aus NVDA (28.10.): fette "H" mit 64/96/128 Pixel Höhe (Strich 30 % der Höhe). Mit einem Textlauf (Rechteck, Schrift schwarz, Grund weiß)
			//     entscheidet der Abstand zur Schriftfarbe statt der Ringe: kaum falsche Innenpixel. Ohne Lauf wie bisher (bitgleich zur Gegenprobe), Gegenprobe = Textwissen aus. ---
			{
				std::vector<uint32_t> hb(size_t(B) * H, 0xFFFFFFFF);
				auto fuellH = [&](int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) hb[size_t(y) * B + x] = c; };
				const int hoehen[3] = { 64, 96, 128 }, hx[3] = { 20, 160, 330 };
				std::vector<TextNeu::WissenLauf> laeufe;
				for (int i = 0; i < 3; i++) {
					const int h = hoehen[i], w = h * 7 / 10, s = h * 3 / 10, x0 = hx[i], y0 = 40;
					fuellH(x0, y0, x0 + s, y0 + h, 0xFF000000); fuellH(x0 + w - s, y0, x0 + w, y0 + h, 0xFF000000); fuellH(x0 + s, y0 + h / 2 - s / 2, x0 + w - s, y0 + h / 2 - s / 2 + s, 0xFF000000);
					TextNeu::WissenLauf l; l.q = RECT{ x0 - 4, y0 - 4, x0 + w + 4, y0 + h + 4 }; l.px = float(h);
					for (int k = 0; k < 3; k++) { l.tinte[k] = 0.0f; l.grund[k] = 1.0f; }
					laeufe.push_back(l);
				}
				fuellH(520, 40, 560, 80, 0xFFFF0000);   // roter Kasten in einem Lauf: weit neben der Strecke Schwarz-Weiß -> Rückfall auf die Pixel-Rechnung
				TextNeu::WissenLauf rotLauf; rotLauf.q = RECT{ 500, 30, 600, 100 }; rotLauf.px = 40; for (int k = 0; k < 3; k++) { rotLauf.tinte[k] = 0.0f; rotLauf.grund[k] = 1.0f; }
				neueQuelle(hb);
				auto gelbH = [&](const std::vector<uint32_t>& aus, int x, int y) {
					const uint32_t a = aus[size_t(y) * B + x];
					const int dg = std::max({ abs(kanal(a, 0) - 0x1A), abs(kanal(a, 1) - 0xEB), abs(kanal(a, 2) - 0xFF) }), db = std::max({ abs(kanal(a, 0) - 0x59), abs(kanal(a, 1) - 0x14), abs(kanal(a, 2) - 0x00) });
					return dg < db;
				};
				auto innenFalsch = [&](const std::vector<uint32_t>& aus, int i, int& n) {
					const int h = hoehen[i], w = h * 7 / 10, x0 = hx[i], y0 = 40; int falsch = 0; n = 0;
					for (int y = y0 + 4; y < y0 + h - 4; y++) for (int x = x0 + 4; x < x0 + w - 4; x++) {
						bool innen = hb[size_t(y) * B + x] == 0xFF000000;
						for (int dy = -3; dy <= 3 && innen; dy++) for (int dx = -3; dx <= 3; dx++) if (hb[size_t(y + dy) * B + x + dx] != 0xFF000000) { innen = false; break; }
						if (innen) { n++; falsch += !gelbH(aus, x, y); }
					}
					return falsch;
				};
				mTestWissenLaeufe.clear(); auto ohneLauf = lauf(0, 0, 1.0f, 3, 0, 0, keineMaus, L"zweifarbig-wissen-ohne-lauf");
				mTestWissenLaeufe = laeufe; mTestWissenLaeufe.push_back(rotLauf); auto mitLauf = lauf(0, 0, 1.0f, 3, 0, 0, keineMaus, L"zweifarbig-wissen-mit-lauf");
				mTestWissenAus = true; auto gegen = lauf(0, 0, 1.0f, 3, 0, 0, keineMaus, L"zweifarbig-wissen-gegenprobe"); mTestWissenAus = false;
				mTestWissenLaeufe.clear();
				schreibeBmp(ordner + L"\\zweifarbig-wissen-quelle.bmp", (const uint8_t*)hb.data(), B * 4, B, H);
				int fo[3], fm[3], n[3];
				for (int i = 0; i < 3; i++) { fo[i] = innenFalsch(ohneLauf, i, n[i]); fm[i] = innenFalsch(mitLauf, i, n[i]); }
				std::string z = "       Zweifarbig mit Textwissen, falsche Innenpixel (ohne Lauf -> mit Lauf):";
				for (int i = 0; i < 3; i++) z += " H" + std::to_string(hoehen[i]) + " px " + std::to_string(fo[i]) + " -> " + std::to_string(fm[i]) + " von " + std::to_string(n[i]) + ";";
				zeile(z);
				for (int i = 0; i < 3; i++) pruefe(fm[i] * 200 <= n[i], "Zweifarbig mit Textlauf aus NVDA: fette H " + std::to_string(hoehen[i]) + " px, höchstens 0,5 % falsche Innenpixel (" + std::to_string(fm[i]) + " von " + std::to_string(n[i]) + ")");
				pruefe(fo[2] * 20 >= n[2] * 3, "Gegenprobe: ohne Textlauf bleiben im H mit 128 Pixel viele falsche Innenpixel (" + std::to_string(fo[2]) + " von " + std::to_string(n[2]) + ")");
				pruefe(gegen == ohneLauf, "Gegenprobe: Textwissen aus (mit gesetztem Lauf) = Bild ohne Lauf, Pixel für Pixel");
				size_t rotUnterschied = 0; for (int y = 30; y < 100; y++) for (int x = 500; x < 600; x++) rotUnterschied += mitLauf[size_t(y) * B + x] != ohneLauf[size_t(y) * B + x];
				pruefe(rotUnterschied == 0, "Zweifarbig mit Textlauf: ein roter Kasten weit neben der Strecke Grund-Schrift im Lauf fällt auf die Pixel-Rechnung zurück (Unterschied " + std::to_string(rotUnterschied) + " Pixel)");
				size_t ausserhalb = 0; for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) { bool inLauf = false; for (const auto& l : laeufe) if (x >= l.q.left && x < l.q.right && y >= l.q.top && y < l.q.bottom) inLauf = true; if (!inLauf && !(x >= 500 && x < 600 && y >= 30 && y < 100) && mitLauf[size_t(y) * B + x] != ohneLauf[size_t(y) * B + x]) ausserhalb++; }
				pruefe(ausserhalb == 0, "Zweifarbig mit Textlauf: außerhalb der Läufe bleibt jedes Pixel wie ohne Lauf (Unterschied " + std::to_string(ausserhalb) + " Pixel)");
			}

			// --- Bedienelemente mit drei Tönen (Lupenvergleich 26.10.: heller Hof um Optionsfelder, helle Kante neben der Auswahlliste, Unterkante des
			//     Eingabefelds mit Lücken, rosa Fleck neben dem Schieberegler-Knopf). Dialoggrund 240, weiße Felder mit grauem Rahmen, Zoom 4. ---
			{
				const uint32_t grund = 0xFFF0F0F0;
				std::vector<uint32_t> bed(size_t(B) * H, grund);
				auto setze = [&](int x, int y, uint32_t c) { bed[size_t(y) * B + x] = c; };
				// Auswahlliste: weißes Feld mit 1 Pixel grauem Rahmen (x 20..80, y 10..30)
				for (int y = 10; y <= 30; y++) for (int x = 20; x <= 80; x++) setze(x, y, (x == 20 || x == 80 || y == 10 || y == 30) ? 0xFF808080 : 0xFFFFFFFF);
				// Optionsfeld: grauer Ring (Radius 6..7,5) um ein weißes Inneres, Mitte (130, 20)
				for (int y = 8; y <= 32; y++) for (int x = 118; x <= 142; x++) {
					const double r = std::hypot(x - 130.0, y - 20.0);
					if (r < 6.0) setze(x, y, 0xFFFFFFFF); else if (r <= 7.5) setze(x, y, 0xFF626262);
				}
				// Eingabefeld: weiß (x 20..120, y 50..64), schwarze "Schrift"-Blöcke darin, Unterkante y 65 in Grau 131
				for (int y = 50; y <= 64; y++) for (int x = 20; x <= 120; x++) setze(x, y, 0xFFFFFFFF);
				for (int bx = 26; bx <= 70; bx += 11) for (int y = 56; y <= 60; y++) for (int x = bx; x < bx + 4; x++) setze(x, y, 0xFF000000);
				for (int x = 20; x <= 120; x++) setze(x, 65, 0xFF838383);
				// Schieberegler: blauer Knopf (x 140..150, y 80..100), rechts die Spur: Rand 214, innen (231, 234, 234)
				for (int y = 80; y <= 100; y++) for (int x = 140; x <= 150; x++) setze(x, y, 0xFF0078D7);
				for (int x = 151; x <= 195; x++) { setze(x, 86, 0xFFD6D6D6); setze(x, 93, 0xFFD6D6D6); for (int y = 87; y <= 92; y++) setze(x, y, 0xFFE7EAEA); }
				schreibeBmp(ordner + L"\\bedien-quelle.bmp", (const uint8_t*)bed.data(), B * 4, B, H);
				neueQuelle(bed);
				auto pruefBild = [&](const std::vector<uint32_t>& b, int& hof, int& luecken, int& rosa) {
					hof = 0; luecken = 0; rosa = 0;
					auto hell = [&](uint32_t p) { return (kanal(p, 0) + kanal(p, 1) + kanal(p, 2)) / 3; };
					// Hof: Dialoggrund 1-6 Quellpixel rechts/unterhalb der Auswahlliste und 1,5-5 Pixel außerhalb des Rings muss 240 bleiben (+-3)
					for (int y = 0; y < 150 * 4; y++) for (int x = 0; x < 200 * 4; x++) {
						const double sx = (x + 0.5) / 4.0, sy = (y + 0.5) / 4.0;
						bool neben = (sx >= 82 && sx < 87 && sy >= 12 && sy < 29) || (sy >= 32 && sy < 37 && sx >= 22 && sx < 79);
						const double r = std::hypot(sx - 130.5, sy - 20.5);
						neben = neben || (r >= 9.5 && r < 12.5);
						if (neben && abs(hell(b[size_t(y) * B + x]) - 240) > 3) hof++;
					}
					// Unterkante: Mitte der Quellreihe 65 über die ganze Länge im Grau 131 (+-20)
					for (int x = 21 * 4; x < 120 * 4; x++) for (int y = 65 * 4 + 1; y <= 65 * 4 + 2; y++) if (abs(hell(b[size_t(y) * B + x]) - 131) > 20) luecken++;
					// Spur: keine Farbe (Rosa) neben dem Knopf
					for (int y = 85 * 4; y < 95 * 4; y++) for (int x = 153 * 4; x < 194 * 4; x++) {
						const uint32_t p = b[size_t(y) * B + x];
						if (std::max({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }) - std::min({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }) > 8) rosa++;
					}
				};
				auto ksB = lauf(0, 0, 4, 0, 3, 0, keineMaus, L"kantenscharf-bedien");
				mTestTonAus = 1.0f; mTestLaufAlt = true; neueQuelle(bed); auto ksBO = lauf(0, 0, 4, 0, 3, 0, keineMaus, L"kantenscharf-bedien-ohne-ortston"); mTestTonAus = 0.0f; mTestLaufAlt = false;   // die Querschnitt-Regel (14.12.) mit abschalten: sie macht diese Linien auch ohne ortsnahe Tonfarben richtig
				int hof, luecken, rosa, hofO, lueckenO, rosaO;
				pruefBild(ksB, hof, luecken, rosa); pruefBild(ksBO, hofO, lueckenO, rosaO);
				zeile("       Bedienelemente (kantenscharf, Zoom 4): Hof " + std::to_string(hof) + ", Lücken " + std::to_string(luecken) + ", Rosa " + std::to_string(rosa) +
					" | ohne ortsnahe Tonfarben: " + std::to_string(hofO) + ", " + std::to_string(lueckenO) + ", " + std::to_string(rosaO));
				pruefe(hof == 0, "Kantenscharf: kein heller Hof um Auswahlliste und Optionsfeld - der Dialoggrund bleibt 240 (" + std::to_string(hof) + " Pixel weichen ab)");
				pruefe(hofO > 500, "Gegenprobe: ohne ortsnahe Tonfarben rastet der Dialoggrund neben dem Rahmen auf das Weiß des Felds ein (" + std::to_string(hofO) + " Pixel)");
				pruefe(luecken == 0, "Kantenscharf: die graue Unterkante des Eingabefelds ist durchgehend grau, auch neben Schrift (" + std::to_string(luecken) + " Pixel weichen ab)");
				pruefe(lueckenO > 100, "Gegenprobe: ohne Linien-Regel wird die Unterkante neben Schrift zum dünnen schwarzen Strich (" + std::to_string(lueckenO) + " Pixel)");
				pruefe(rosa == 0, "Kantenscharf: die graue Spur neben dem blauen Schieberegler-Knopf bleibt grau (" + std::to_string(rosa) + " farbige Pixel)");
				pruefe(rosaO > 100, "Gegenprobe: ohne ortsnahe Tonfarben wird die Spur neben dem Knopf rosa (" + std::to_string(rosaO) + " farbige Pixel)");
			}

			// --- 14.12.2026 (Flimmern an der Schreibmarke): Textfeld mit 2 Zeilen grauem Rand (160, 105), innen weiß; 2 Pixel unter dem Rand eine 1 Pixel breite
			//     schwarze Marke. Der Rand über der Marke muss mit und ohne Marke gleich gezeichnet werden (vorher: bei sichtbarer Marke auf 17 Quellpixeln schwarz und dünn,
			//     weil die Tonfarbe A des 17 x 17-Umkreises die Marke war). Gegenprobe: ohne die Regel (mTestLaufAlt) ändert die Marke den Rand. ---
			{
				std::vector<uint32_t> fo(size_t(B) * H, 0xFFECEEF2), fm;
				for (int y = 30; y <= 60; y++) for (int x = 20; x <= 120; x++) fo[size_t(y) * B + x] = y == 30 ? 0xFFA0A0A0 : y == 31 ? 0xFF696969 : 0xFFFFFFFF;
				fm = fo;
				for (int y = 33; y <= 58; y++) fm[size_t(y) * B + 70] = 0xFF000000;
				auto randUnterschied = [&](bool alt) {
					mTestLaufAlt = alt;
					neueQuelle(fo); const auto a = lauf(0, 0, 4, 0, 3, 0, keineMaus, L"kantenscharf-feldrand-ohne-marke");
					neueQuelle(fm); const auto b = lauf(0, 0, 4, 0, 3, 0, keineMaus, L"kantenscharf-feldrand-mit-marke");
					mTestLaufAlt = false;
					int n = 0;
					for (int y = 29 * 4; y < 33 * 4; y++) for (int x = 22 * 4; x < 118 * 4; x++) {
						if (x >= 69 * 4 && x < 72 * 4 && y >= 33 * 4) continue;
						const uint32_t p = a[size_t(y) * B + x], q = b[size_t(y) * B + x];
						if (std::max({ abs(kanal(p, 0) - kanal(q, 0)), abs(kanal(p, 1) - kanal(q, 1)), abs(kanal(p, 2) - kanal(q, 2)) }) > 48) n++;   // Schwelle wie werkzeug\flimmer-auswerten.py
					}
					return n;
				};
				const int neuN = randUnterschied(false), altN = randUnterschied(true);
				pruefe(neuN == 0, "Kantenscharf: der Rand eines Textfelds ist mit und ohne blinkende Schreibmarke darunter gleich (" + std::to_string(neuN) + " Pixel weichen ab)");
				pruefe(altN > 300, "Gegenprobe: ohne die Querschnitt-Regel wird der Rand über der Schreibmarke schwarz und dünn (" + std::to_string(altN) + " Pixel)");
			}

			// --- 15.12.2026 (Befund: Strich eines "p" bei Zoom 8 grau und fleckig): Die Querschnitt-Regel gegen das Flimmern der Schreibmarke (KS_LAUF) hielt den
			//     senkrechten Strich eines Buchstabens (>= 17 Pixel, 2 Pixel breit, Flanke 27 | 42) für eine lange dünne Linie. Schrift muss mit und ohne die Regel gleich
			//     gezeichnet werden (<= 1 Stufe): Striche von p d l h | I in 11-16 Pixel, schwarz und grau auf Weiß, ClearType und Graustufen, Zoom 4/8/16. ---
			{
				struct Art { const wchar_t* name; DWORD qual; COLORREF farbe; };
				const Art arten[] = { { L"Arial", ANTIALIASED_QUALITY, RGB(0, 0, 0) }, { L"Arial", CLEARTYPE_QUALITY, RGB(0, 0, 0) }, { L"Segoe UI", ANTIALIASED_QUALITY, RGB(0x60, 0x60, 0x60) }, { L"Segoe UI", CLEARTYPE_QUALITY, RGB(0x60, 0x60, 0x60) }, { L"Times New Roman", ANTIALIASED_QUALITY, RGB(0, 0, 0) } };
				const int groessen[] = { 11, 13, 14, 16 };
				const float zooms[] = { 4.0f, 8.0f, 16.0f };
				int maxAbw = 0; long long ueber1 = 0, verglichen = 0;
				for (const auto& art : arten) for (int px : groessen) {
					const auto q = gdiBild(RGB(255, 255, 255), [&](HDC dc) { schriftArt(dc, px, art.name, art.qual, art.farbe, 4, 4, L"pdlh|I pq bd"); });
					for (float z : zooms) {
						mTestLaufAlt = false; neueQuelle(q); const auto a = lauf(0, 0, z, 0, 3, 0, keineMaus, nullptr);
						mTestLaufAlt = true; neueQuelle(q); const auto b = lauf(0, 0, z, 0, 3, 0, keineMaus, nullptr);
						mTestLaufAlt = false;
						for (size_t i = 0; i < a.size(); i++) {
							const int m = std::max({ abs(kanal(a[i], 0) - kanal(b[i], 0)), abs(kanal(a[i], 1) - kanal(b[i], 1)), abs(kanal(a[i], 2) - kanal(b[i], 2)) });
							maxAbw = std::max(maxAbw, m); if (m > 1) ueber1++;
							verglichen++;
						}
					}
				}
				pruefe(ueber1 == 0, "Kantenscharf: Buchstabenstriche (p d l h | I, 11-16 Pixel, 5 Schriften, Zoom 4/8/16) sind mit und ohne Querschnitt-Regel gleich (" + std::to_string(ueber1) + " von " + std::to_string(verglichen) + " Pixeln über 1 Stufe, größte " + std::to_string(maxAbw) + ")");
				// Gegenprobe: ein 2 Pixel breiter, 20 Pixel langer Strich 27 | 42 (Flanken 247 | 245) wird von der Regel nur geändert, wenn man die Abstandsbedingung weglässt -
				// hier nur Bericht, dass der Strich schwarz bleibt: Mittelwert der Strichmitte im Ausgabebild muss dunkel sein (< 60).
				std::vector<uint32_t> st(size_t(B) * H, 0xFFFFFFFF);
				for (int y = 10; y < 30; y++) { st[size_t(y) * B + 10] = 0xFFF7F7F7; st[size_t(y) * B + 11] = 0xFF1B1B1B; st[size_t(y) * B + 12] = 0xFF2A2A2A; st[size_t(y) * B + 13] = 0xFFF5F5F5; }
				neueQuelle(st); const auto sa = lauf(0, 0, 8, 0, 3, 0, keineMaus, nullptr);
				long long summe = 0; int nn = 0;
				for (int y = 14 * 8; y < 26 * 8; y++) for (int x = 11 * 8 + 4; x < 12 * 8 + 4; x++) { summe += kanal(sa[size_t(y) * B + x], 1); nn++; }
				pruefe(summe / nn < 60, "Kantenscharf: ein 2 Pixel breiter Strich (27 | 42) bleibt bei Zoom 8 schwarz (Mittel " + std::to_string(summe / nn) + ")");
			}

			// --- 11.12.2026 (Befund Rand-Treppen, NVZoom-Bedienfenster bei kantenscharf): Knopf mit runden Ecken, 2,9 Pixel breiter grauer (141) Rand auf Weiß,
			//     senkrechte Kante auf Teilpixel-Lage (Spalten 212 | 141 141 | 198 wie in der Aufnahme). Die gerade Kante muss gleich hell bleiben, ob nahe an der
			//     Rundung oder weit weg - vorher war sie weit weg heller (weiche Tonfarben) als nahe der Rundung (Stufe von ~13). ---
			{
				std::vector<uint32_t> kn(size_t(B) * H, 0xFFF3F5F8);   // Grund und Farben wie im Bedienfenster (Rand blaugrau 141/153/168, innen weiß)
				const double KX0 = 20.4, KY0 = 10.0, KX1 = 80.0, KY1 = 70.0, KR = 10.0, KW = 2.9;
				auto imRing = [&](double x, double y) {
					auto rr = [&](double ax0, double ay0, double ax1, double ay1, double r) {   // Punkt im abgerundeten Rechteck?
						const double cx = std::max(ax0 + r, std::min(ax1 - r, x)), cy = std::max(ay0 + r, std::min(ay1 - r, y));
						return x >= ax0 && x <= ax1 && y >= ay0 && y <= ay1 && std::hypot(x - cx, y - cy) <= r;
					};
					return rr(KX0, KY0, KX1, KY1, KR) && !rr(KX0 + KW, KY0 + KW, KX1 - KW, KY1 - KW, KR - KW);
				};
				for (int y = 5; y < 75; y++) for (int x = 15; x < 85; x++) {
					int n = 0, innen = 0;
					for (int sy = 0; sy < 8; sy++) for (int sx = 0; sx < 8; sx++) {
						const double px = x + (sx + 0.5) / 8.0, py = y + (sy + 0.5) / 8.0;
						n += imRing(px, py) ? 1 : 0; innen += (px > KX0 + 1.5 && px < KX1 - 1.5 && py > KY0 + 1.5 && py < KY1 - 1.5) ? 1 : 0;
					}
					const double d = n / 64.0, w = innen / 64.0;   // Grund: innen weiß, außen F3F5F8
					auto k = [&](double ink, double aussen) { return uint32_t(std::lround((1.0 - d) * (w * 255.0 + (1.0 - w) * aussen) + d * ink)); };
					kn[size_t(y) * B + x] = 0xFF000000 | (k(141, 243) << 16) | (k(153, 245) << 8) | k(168, 248);
				}
				neueQuelle(kn);
				auto stufe = [&](const std::vector<uint32_t>& b, double& nah, double& fern) {
					auto zeilenMin = [&](int sy0, int sy1) {   // je Ausgabezeile die dunkelste Stelle der linken Kante, gemittelt
						double s = 0; int n = 0;
						for (int y = sy0 * 8; y < sy1 * 8; y++) {
							int mn = 255;
							for (int x = 18 * 8; x < 26 * 8; x++) { const uint32_t p = b[size_t(y) * B + x]; mn = std::min(mn, (kanal(p, 0) + kanal(p, 1) + kanal(p, 2)) / 3); }
							s += mn; n++;
						}
						return s / std::max(n, 1);
					};
					nah = zeilenMin(21, 27); fern = zeilenMin(36, 44);
				};
				auto kK = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"kantenscharf-knopfrand");
				mTestKernAlt = true; auto kKA = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"kantenscharf-knopfrand-alt"); mTestKernAlt = false;
				double nah, fern, nahA, fernA; stufe(kK, nah, fern); stufe(kKA, nahA, fernA);
				zeile("       Knopfrand (kantenscharf, Zoom 8): dunkelste Stelle nahe der Rundung " + txt(nah, 1) + ", weit weg " + txt(fern, 1) + " | ohne Tintenkern-Regel " + txt(nahA, 1) + " / " + txt(fernA, 1));
				pruefe(std::abs(nah - fern) <= 4.0, "Kantenscharf: gerade Knopfkante gleich hell nahe der Rundung und weit weg, keine Helligkeitsstufe (" + txt(nah, 1) + " / " + txt(fern, 1) + ")");
				pruefe(fern <= 154.0 + 6.0, "Kantenscharf: die gerade geglättete Knopfkante bekommt die volle Randfarbe (Mittel 154) (" + txt(fern, 1) + ")");
				// Gegenprobe nur als Zahl: im Selbsttest (WARP) entsteht die Stufe auch ohne die Regel nicht; gezeigt ist sie mit --lupe-datei (Bit 131072) an der
				// echten Aufnahme des Bedienfensters (dunkelste Stelle 139 nahe der Rundung, 152 weit weg; mit Regel überall 139) und am selben Knopf als BMP (144 / 151).
			}

			// --- Serifen bei 8-fach (Lupenvergleich 26.10.: Zacken an den Serifen von "I", "l", "1" in Consolas): 2 Pixel hohe Balken auf 240, das Endpixel links
			//     mit 17 % Deckung (199), daneben 91 % (22), rechts 27 % (176) - genau wie in der Aufnahme. Gezählt werden Ausgabe-Zeilen im Balken, in denen von
			//     außen nach innen auf dunkel wieder hell und dann dunkel folgt (Kerbe neben einer Ecke). ---
			{
				std::vector<uint32_t> ser(size_t(B) * H, 0xFFF0F0F0);
				auto grau = [](int v) { return 0xFF000000u | (uint32_t(v) << 16) | (uint32_t(v) << 8) | uint32_t(v); };
				const int BY[3] = { 20, 40, 60 }, BX = 10, BL = 14;
				for (int b = 0; b < 3; b++) for (int y = BY[b]; y < BY[b] + 2; y++) for (int x = BX; x < BX + BL; x++)
					ser[size_t(y) * B + x] = grau(x == BX ? 199 : x == BX + 1 ? 22 : x == BX + BL - 1 ? 176 : 0);
				for (int y = BY[2] - 8; y < BY[2]; y++) for (int x = BX + 5; x < BX + 7; x++) ser[size_t(y) * B + x] = grau(0);   // dritter Balken mit Stamm (wie "I")
				auto kerben = [&](const std::vector<uint32_t>& b) {
					int n = 0;
					for (int bb = 0; bb < 3; bb++) for (int y = BY[bb] * 8 + 1; y < (BY[bb] + 2) * 8 - 1; y++) {
						for (int seite = 0; seite < 2; seite++) {
							int zustand = 0;   // 0 außen hell, 1 dunkel gesehen, 2 danach hell, 3 wieder dunkel = Kerbe
							for (int k = 0; k < 4 * 8; k++) {
								const int x = seite == 0 ? (BX - 1) * 8 + k : (BX + BL + 1) * 8 - 1 - k;
								const uint32_t p = b[size_t(y) * B + x]; const int l = (kanal(p, 0) + kanal(p, 1) + kanal(p, 2)) / 3;
								if (zustand == 0 && l < 100) zustand = 1; else if (zustand == 1 && l > 200) zustand = 2; else if (zustand == 2 && l < 100) { zustand = 3; break; }
							}
							if (zustand == 3) n++;
						}
					}
					return n;
				};
				neueQuelle(ser);
				auto sN = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"kantenscharf-serifen");
				mTestEckeAlt = 1.0f; neueQuelle(ser);
				auto sA = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"kantenscharf-serifen-alte-ecken");
				mTestEckeAlt = 0.0f; neueQuelle(ser);
				const int kN = kerben(sN), kA = kerben(sA);
				zeile("       Serifen 8-fach: Zeilen mit Kerbe " + std::to_string(kN) + " (alte Ecken-Regel " + std::to_string(kA) + ")");
				pruefe(kN == 0, "Kantenscharf 8-fach: geglättete Serifen-Enden ohne Zacken/Kerben (" + std::to_string(kN) + " Zeilen mit Kerbe)");
				pruefe(kA >= 4, "Gegenprobe: mit den alten Rein-Schwellen der Ecken-Regel entstehen Kerben an den Serifen (" + std::to_string(kA) + " Zeilen)");
			}

			// --- Gelb auf Blau: nur Mischungen der beiden Farben ---
			{
				const COLORREF gelb = RGB(0xFF, 0xEB, 0x1A), blau = RGB(0x00, 0x14, 0x59);
				auto gb = gdiBild(blau, [&](HDC dc) {
					schriftArt(dc, 14, L"Arial", NONANTIALIASED_QUALITY, gelb, 4, 3, L"Gelb auf Blau: Äpfel 123");
					schriftArt(dc, 22, L"Arial", NONANTIALIASED_QUALITY, gelb, 4, 24, L"Rg 8 äö");
					HBRUSH g = CreateSolidBrush(gelb); HGDIOBJ ab = SelectObject(dc, g); HPEN np = CreatePen(PS_SOLID, 1, gelb); HGDIOBJ ap = SelectObject(dc, np);
					Ellipse(dc, 70, 26, 94, 50); Rectangle(dc, 4, 56, 40, 64); MoveToEx(dc, 46, 52, nullptr); LineTo(dc, 98, 72);
					SelectObject(dc, ap); DeleteObject(np); SelectObject(dc, ab); DeleteObject(g);
				});
				neueQuelle(gb);
				auto gbAus = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"kantenscharf-gelb-auf-blau");
				modellDump(ordner + L"\\gelb-auf-blau-modell.bin", 0, 0, 100, 75);
				auto aufStrecke2 = [&](const std::vector<uint32_t>& b, uint32_t schrift, uint32_t grund) {
					size_t n = 0;
					for (uint32_t p : b) {
						int bestK = 0, bestD = -1;
						for (int k = 0; k < 3; k++) { const int d = abs(int((schrift >> (16 - 8 * k)) & 0xFF) - int((grund >> (16 - 8 * k)) & 0xFF)); if (d > bestD) { bestD = d; bestK = k; } }
						const int sK = int((schrift >> (16 - 8 * bestK)) & 0xFF), gK = int((grund >> (16 - 8 * bestK)) & 0xFF);
						const double t = bestD == 0 ? 0.0 : double(kanal(p, 2 - bestK) - gK) / double(sK - gK);
						bool ok = t > -0.02 && t < 1.02;
						for (int k = 0; k < 3 && ok; k++) {
							const double soll = ((grund >> (16 - 8 * k)) & 0xFF) + t * (int((schrift >> (16 - 8 * k)) & 0xFF) - int((grund >> (16 - 8 * k)) & 0xFF));
							ok = std::fabs(kanal(p, 2 - k) - soll) <= 3.0;
						}
						n += ok;
					}
					return n;
				};
				size_t reinGelb = 0, reinBlau = 0; for (uint32_t p : gbAus) { reinGelb += (p & 0xFFFFFF) == 0xFFEB1A; reinBlau += (p & 0xFFFFFF) == 0x001459; }
				const size_t auf = aufStrecke2(gbAus, 0xFFEB1A, 0x001459);
				pruefe(auf == gbAus.size() && reinGelb > gbAus.size() / 50, "Kantenscharf Gelb auf Blau: jedes Pixel ist eine Mischung aus genau diesen zwei Farben (" + std::to_string(auf) + " von " + std::to_string(gbAus.size()) + "), reines Gelb " + std::to_string(reinGelb * 100 / gbAus.size()) + " %, reines Blau " + std::to_string(reinBlau * 100 / gbAus.size()) + " %");
				pruefe(aufStrecke2(gbAus, 0x00FF00, 0xFF00FF) < gbAus.size() / 100, "Gegenprobe: dasselbe Bild liegt NICHT zwischen Grün und Magenta (" + std::to_string(aufStrecke2(gbAus, 0x00FF00, 0xFF00FF)) + " Zufallstreffer)");
			}

			// --- Säume entfernen: ClearType-Text, schwarz auf weiß und rot auf weiß ---
			{
				auto text = [&](HDC dc, COLORREF farbe, int y0, DWORD qualitaet) {
					schriftArt(dc, 16, L"Arial", qualitaet, farbe, 2, y0, L"Freie Lupe Äpfel 0123");
					schriftArt(dc, 12, L"Segoe UI", qualitaet, farbe, 2, y0 + 20, L"Freie Lupe Äpfel 0123");
					schriftArt(dc, 11, L"Tahoma", qualitaet, farbe, 2, y0 + 36, L"Freie Lupe xa mmm ww");
				};
				auto ct = gdiBild(RGB(255, 255, 255), [&](HDC dc) { text(dc, RGB(0, 0, 0), 0, CLEARTYPE_QUALITY); text(dc, RGB(200, 0, 0), 52, CLEARTYPE_QUALITY); });
				auto sattQuelle = [&](const std::vector<uint32_t>& b, int y0, int y1) { size_t n = 0, m = 0; for (int yy = y0; yy < y1; yy++) for (int xx = 0; xx < 100; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; const int hi = std::max({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }), lo = std::min({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }); if (hi < 200) { m++; n += hi - lo > 40; } } return m ? double(n) / double(m) : 0.0; };
				bool echtesClearType = sattQuelle(ct, 0, 50) > 0.05;
				if (!echtesClearType) { // Windows liefert hier kein ClearType (Sitzung/Einstellung): ClearType-artige Säume aus einem Grau-Text nachbauen
					auto grau = gdiBild(RGB(255, 255, 255), [&](HDC dc) { text(dc, RGB(0, 0, 0), 0, ANTIALIASED_QUALITY); text(dc, RGB(200, 0, 0), 52, ANTIALIASED_QUALITY); });
					auto probeKanal = [&](int xx, int yy, int k, double dx) { // lineare Abtastung des Kanals k bei xx + dx
						const int x0 = std::max(0, std::min(B - 1, int(std::floor(xx + dx)))), x1 = std::min(B - 1, x0 + 1); const double fr = xx + dx - std::floor(xx + dx);
						return (1 - fr) * kanal(grau[size_t(yy) * B + x0], k) + fr * kanal(grau[size_t(yy) * B + x1], k);
					};
					for (int yy = 0; yy < 110; yy++) for (int xx = 0; xx < 100; xx++) {
						const int r = int(probeKanal(xx, yy, 2, -1.0 / 3.0)), g = int(probeKanal(xx, yy, 1, 0)), b = int(probeKanal(xx, yy, 0, 1.0 / 3.0));
						ct[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
					}
				}
				zeile(std::string("       Säume-Test: Quelle mit ") + (echtesClearType ? "echtem ClearType von Windows" : "nachgebautem ClearType (Windows lieferte keins)") + ", farbige Pixel im schwarzen Text " + txt(sattQuelle(ct, 0, 50) * 100, 1) + " %");
				neueQuelle(ct);
				schreibeBmp(ordner + L"\\saeume-quelle.bmp", (const uint8_t*)ct.data(), B * 4, B, H);
				auto saum = [&](const std::vector<uint32_t>& b) { size_t n = 0, m = 0; for (int yy = 0; yy < 400; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; const int hi = std::max({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }), lo = std::min({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }); if (hi < 215) { m++; n += hi - lo > 40; } } return m ? double(n) / double(m) : 0.0; };
				auto rot = [&](const std::vector<uint32_t>& b) { size_t n = 0; for (int yy = 416; yy < 600; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; n += kanal(p, 2) > 150 && kanal(p, 1) < 90 && kanal(p, 0) < 90; } return n; };
				lm_setzeSchriftEntfaerben(1);
				auto anKs = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"entfaerben-an");
				modellDump(ordner + L"\\saeume-modell.bin", 0, 0, 100, 75);
				auto anAus = lauf(0, 0, 8, 0, 0, 0, keineMaus, nullptr);
				auto anBik = lauf(0, 0, 8, 0, 2, 0, keineMaus, nullptr);
				lm_setzeSchriftEntfaerben(0);
				auto ausKs = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"entfaerben-aus");
				auto ausAus = lauf(0, 0, 8, 0, 0, 0, keineMaus, nullptr);
				auto ausBik = lauf(0, 0, 8, 0, 2, 0, keineMaus, nullptr);
				lm_setzeSchriftEntfaerben(1);
				const double sAn[3] = { saum(anAus), saum(anBik), saum(anKs) }, sAus[3] = { saum(ausAus), saum(ausBik), saum(ausKs) };
				const char* gn[3] = { "ohne Glättung", "bikubisch", "kantenscharf" };
				for (int i = 0; i < 3; i++) {
					zeile(std::string("       Farbsaum-Anteil (Text-Pixel mit Farbigkeit über 40) ") + gn[i] + ": Entfärben an " + txt(sAn[i] * 100, 1) + " %, aus " + txt(sAus[i] * 100, 1) + " %");
					pruefe(sAn[i] <= 0.03 && sAus[i] >= 0.12 && sAus[i] >= 5.0 * sAn[i], std::string("Säume entfernen (") + gn[i] + "): schwarzer ClearType-Text ist nahezu ohne Farbsättigung (" + txt(sAn[i] * 100, 1) + " % farbig); Gegenprobe: aus = " + txt(sAus[i] * 100, 1) + " % farbig");
				}
				const size_t rAn = rot(anKs), rAus = rot(ausKs), rAnA = rot(anAus), rAusA = rot(ausAus);
				pruefe(rAus > 300 && rAn * 10 >= rAus * 9 && rAnA * 10 >= rAusA * 9, "Säume entfernen: rote Schrift auf Weiß bleibt rot (kantenscharf " + std::to_string(rAn) + " rote Pixel gegen " + std::to_string(rAus) + " ohne Entfärben; ohne Glättung " + std::to_string(rAnA) + " gegen " + std::to_string(rAusA) + ")");
				// Farbige Schrift: Gelb auf Schwarz wie im Windows-Kontrastmodus (Lupenvergleich 25.10.: dort blieben rot-grüne Säume)
				// Zwei Gelbtöne: reines Gelb und das Gelb des Windows-Kontrastdesigns (255, 238, 50) - dort wechselt Blau leicht mit.
				for (const COLORREF gf : { RGB(255, 255, 0), RGB(255, 238, 50) }) {
					const int gr = GetRValue(gf), gg = GetGValue(gf), gb = GetBValue(gf);
					const std::string gname = gb ? " (Kontrast-Gelb 255/238/50)" : " (reines Gelb)";
					auto gelb = gdiBild(RGB(0, 0, 0), [&](HDC dc) { text(dc, gf, 0, CLEARTYPE_QUALITY); });
					// Saum = Pixel, dessen Rot/Grün-Verhältnis oder Blau nicht zur Schriftfarbe passt (Abweichung über 20 von der Schriftfarbe in seiner Helligkeit)
					auto gelbSaum = [&](const std::vector<uint32_t>& b, int y1) { size_t n = 0, m = 0; for (int yy = 0; yy < y1; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; const int r = kanal(p, 2), g = kanal(p, 1), bl = kanal(p, 0); if (std::max(r, g) > 40) { m++; const double t = double(r + g) / double(gr + gg); n += std::abs(r - t * gr) > 20 || std::abs(g - t * gg) > 20 || std::abs(bl - t * gb) > 20; } } return m ? double(n) / double(m) : 0.0; };
					const bool echt = gelbSaum(gelb, 50) > 0.05;
					if (!echt) { // kein ClearType von Windows: aus geglättetem Text nachbauen (Teilpixel R, G, B um -1/3, 0, +1/3 Pixel versetzt)
						auto gl = gdiBild(RGB(0, 0, 0), [&](HDC dc) { text(dc, RGB(255, 255, 255), 0, ANTIALIASED_QUALITY); });
						auto dk = [&](int xx, int yy, double dx) { const int x0 = std::max(0, std::min(B - 1, int(std::floor(xx + dx)))), x1 = std::min(B - 1, x0 + 1); const double fr = xx + dx - std::floor(xx + dx); return ((1 - fr) * kanal(gl[size_t(yy) * B + x0], 1) + fr * kanal(gl[size_t(yy) * B + x1], 1)) / 255.0; };
						for (int yy = 0; yy < 60; yy++) for (int xx = 0; xx < B; xx++) gelb[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t(dk(xx, yy, -1.0 / 3.0) * gr) << 16) | (uint32_t(dk(xx, yy, 0) * gg) << 8) | uint32_t(dk(xx, yy, 1.0 / 3.0) * gb);
					}
					neueQuelle(gelb);
					if (!gb) schreibeBmp(ordner + L"\\gelb-quelle.bmp", (const uint8_t*)gelb.data(), B * 4, B, H);
					auto reinGelb = [&](const std::vector<uint32_t>& b) { size_t n = 0; for (int yy = 0; yy < 400; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; n += std::abs(kanal(p, 2) - gr) < 30 && std::abs(kanal(p, 1) - gg) < 30 && std::abs(kanal(p, 0) - gb) < 30; } return n; };
					lm_setzeSchriftEntfaerben(1);
					auto gAnKs = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"gelb-entfaerben-an"); auto gAnBik = lauf(0, 0, 8, 0, 2, 0, keineMaus, L"gelb-bikubisch-an");
					lm_setzeSchriftEntfaerben(0);
					auto gAusKs = lauf(0, 0, 8, 0, 3, 0, keineMaus, L"gelb-entfaerben-aus"); auto gAusBik = lauf(0, 0, 8, 0, 2, 0, keineMaus, nullptr);
					lm_setzeSchriftEntfaerben(1);
					const double gsAn[2] = { gelbSaum(gAnBik, 400), gelbSaum(gAnKs, 400) }, gsAus[2] = { gelbSaum(gAusBik, 400), gelbSaum(gAusKs, 400) };
					const char* gn2[2] = { "bikubisch", "kantenscharf" };
					zeile(std::string("       Säume-Test Gelb auf Schwarz") + gname + ": Quelle mit " + (echt ? "echtem" : "nachgebautem") + " ClearType, farbige Pixel " + txt(gelbSaum(gelb, 50) * 100, 1) + " %");
					for (int i = 0; i < 2; i++)
						pruefe(gsAn[i] <= 0.04 && gsAus[i] >= 0.12 && gsAus[i] >= 4.0 * gsAn[i], std::string("Säume entfernen (") + gn2[i] + "): gelbe ClearType-Schrift auf Schwarz" + gname + " ist nahezu saumfrei (" + txt(gsAn[i] * 100, 1) + " % farbige Säume); Gegenprobe: aus = " + txt(gsAus[i] * 100, 1) + " %");
					const size_t ygAn = reinGelb(gAnKs), ygAus = reinGelb(gAusKs);
					pruefe(ygAus > 300 && ygAn * 10 >= ygAus * 9, "Säume entfernen: gelbe Schrift" + gname + " bleibt gelb, nicht grau (" + std::to_string(ygAn) + " Pixel in Schriftfarbe gegen " + std::to_string(ygAus) + " ohne Entfärben)");
				}
				// Spitzen und Enden von Strichen (27.10.2026): ein Strich schmaler als ein Pixel (Spitze der "1", Scheitel von V/W, Balkenende) hat bei ClearType in den drei
				// Kanälen verschieden tiefe Mulden - die alte Gleichheits-Regel (Ausschlag je Kanal) ließ dort orange/blaue Pixel stehen. Zählt farbige Pixel im schwarzen Text (Farbigkeit über 40).
				{
					auto spitzen = gdiBild(RGB(255, 255, 255), [&](HDC dc) {
						schriftArt(dc, 16, L"Arial", CLEARTYPE_QUALITY, RGB(0, 0, 0), 2, 0, L"1 7 AVWY 4T 1");
						schriftArt(dc, 12, L"Segoe UI", CLEARTYPE_QUALITY, RGB(0, 0, 0), 2, 22, L"1 7 AVWY 4T 1");
						schriftArt(dc, 11, L"Tahoma", CLEARTYPE_QUALITY, RGB(0, 0, 0), 2, 40, L"1 7 AVWY 4T 1");
						schriftArt(dc, 16, L"Arial", CLEARTYPE_QUALITY, RGB(0, 0, 200), 2, 56, L"1 7 AVWY 4T 1");
					});
					auto bunt = [&](const std::vector<uint32_t>& b, int y0, int y1) { size_t n = 0; for (int yy = y0; yy < y1; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; const int hi = std::max({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }), lo = std::min({ kanal(p, 0), kanal(p, 1), kanal(p, 2) }); n += hi - lo > 40; } return n; };
					auto blau = [&](const std::vector<uint32_t>& b, int y0, int y1) { size_t n = 0; for (int yy = y0; yy < y1; yy++) for (int xx = 0; xx < B; xx++) { const uint32_t p = b[size_t(yy) * B + xx]; n += kanal(p, 0) > 150 && kanal(p, 1) < 90 && kanal(p, 2) < 90; } return n; };
					const bool echtSp = sattQuelle(spitzen, 0, 56) > 0.05;
					zeile(std::string("       Spitzen-Test: Quelle mit ") + (echtSp ? "echtem ClearType von Windows" : "geglättetem Text ohne ClearType (Test nicht aussagekräftig, übersprungen)"));
					if (echtSp) {
						neueQuelle(spitzen);
						schreibeBmp(ordner + L"\\spitzen-quelle.bmp", (const uint8_t*)spitzen.data(), B * 4, B, H);
						lm_setzeSchriftEntfaerben(1);
						for (const float zz : { 4.0f, 8.0f }) {
							const int zi = int(zz);
							const int yA = 0, yE = int(56 * zz), yB = int(56 * zz), yBE = int(80 * zz);   // schwarzer Text oben, blauer Text darunter
							mTestSpitzenAlt = 1.0f; neueQuelle(spitzen);   // neueQuelle: Vorstufen neu rechnen (der Schalter wirkt sonst erst beim nächsten neuen Bild)
							auto spAlt = lauf(0, 0, zz, 0, 3, 0, keineMaus, zi == 4 ? L"spitzen-zoom4-alt" : L"spitzen-zoom8-alt");
							mTestSpitzenAlt = 0.0f; neueQuelle(spitzen);
							auto spNeu = lauf(0, 0, zz, 0, 3, 0, keineMaus, zi == 4 ? L"spitzen-zoom4" : L"spitzen-zoom8");
							const size_t nN = bunt(spNeu, yA, std::min(yE, int(H))), nA = bunt(spAlt, yA, std::min(yE, int(H)));
							zeile("       Spitzen " + std::to_string(zi) + "-fach: farbige Pixel neu " + std::to_string(nN) + ", mit der alten Regel " + std::to_string(nA));
							pruefe(nA >= 40 && nN * 3 <= nA * 2, "Säume entfernen an Spitzen und Strichenden (1 7 A V W Y 4 T, ClearType, " + std::to_string(zi) + "-fach kantenscharf): farbige Pixel " + std::to_string(nN) + " statt " + std::to_string(nA) + " mit der alten Regel (Gegenprobe: die alte Regel lässt mindestens 40 stehen)");
							const size_t bN = blau(spNeu, yB, std::min(yBE, int(H))), bA = blau(spAlt, yB, std::min(yBE, int(H)));
							pruefe(bA > 100 && bN * 10 >= bA * 9, "Säume entfernen an Spitzen: blaue Schrift bleibt blau (" + std::to_string(zi) + "-fach: " + std::to_string(bN) + " blaue Pixel gegen " + std::to_string(bA) + " mit der alten Regel)");
						}
					}
				}
				// Farbige Flächen und Verlauf bleiben unberührt: im Originalbild (Selbsttest-Quelle) stimmt das Entfärben bei Zoom 1 mit "aus" überein
				neueQuelle(quelle);
				lm_setzeSchriftEntfaerben(1); auto flaecheAn = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				lm_setzeSchriftEntfaerben(0); auto flaecheAus = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				lm_setzeSchriftEntfaerben(1);
				size_t gl = 0, gesamt = 0;
				for (int yy = 250; yy < 560; yy++) for (int xx = 10; xx < 780; xx++) { if ((yy >= 330 && yy < 360) || (xx >= 380 && xx < 399)) continue; gesamt++; gl += flaecheAn[size_t(yy) * B + xx] == flaecheAus[size_t(yy) * B + xx]; }
				pruefe(gl == gesamt, "Säume entfernen: farbige Flächen und der Foto-Verlauf bleiben pixelgleich (" + std::to_string(gl) + " von " + std::to_string(gesamt) + ")");
			}
			{
				lm_setzeSchriftEntfaerben(1);
				auto z1ks = lauf(0, 0, 1, 0, 3, 0, keineMaus, nullptr);
				size_t gleich1 = 0; for (size_t i = 0; i < z1ks.size(); i++) gleich1 += (z1ks[i] | 0xFF000000) == quelle[i];
				pruefe(gleich1 == z1ks.size(), "Kantenscharf bei Zoom 1-fach: pixelgenau das Original (" + std::to_string(gleich1) + " von " + std::to_string(z1ks.size()) + ")");
				auto z2ks = lauf(0, 0, 2, 0, 3, 0, keineMaus, nullptr);
				auto z2aus = lauf(0, 0, 2, 0, 0, 0, keineMaus, nullptr);
				size_t anders2 = 0; for (size_t i = 0; i < z2ks.size(); i++) anders2 += z2ks[i] != z2aus[i];
				pruefe(anders2 > z2ks.size() / 50, "Gegenprobe: bei Zoom 2-fach ist kantenscharf wirksam (" + std::to_string(anders2) + " Pixel anders als ohne Glättung)");
			}
			// Belegbild: Kantenscharf auf dem normalen Testbild (Schrift, Zoom 8)
			neueQuelle(quelle);
			lauf(10, 10, 8, 0, 3, 0, keineMaus, L"kantenscharf-zoom8");
			lauf(0, 0, 4, 0, 3, 0, keineMaus, L"kantenscharf-zoom4-text");
			lauf(400, 240, 3, 0, 3, 0, keineMaus, L"kantenscharf-zoom3-dunkel");
			{ // Gebiet der Vorstufen: Verschieben ändert nichts am Bild (der Rand ist breit genug), auch bei Zoom 2, 2,5 und 4 und am Bildrand
				const float zs[3] = { 2.0f, 2.5f, 4.0f }; const float oxs[3] = { 120, 0, 600 }, oys[3] = { 80, 0, 450 };
				size_t verschieden = 0, gesamt = 0;
				for (int zi = 0; zi < 3; zi++) {
					const auto a0 = lauf(oxs[zi], oys[zi], zs[zi], 0, 3, 0, keineMaus, nullptr);
					for (int v = 0; v < 3; v++) {
						klarUngueltig(); freigeben(mSrTex[0]);   // neu rechnen
						mTestRegVersatzX = v == 0 ? 32 : v == 1 ? -32 : 0; mTestRegVersatzY = v == 2 ? 32 : v == 1 ? -16 : 0;
						for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); }
						srFreigeben();
						const auto a1 = lauf(oxs[zi], oys[zi], zs[zi], 0, 3, 0, keineMaus, nullptr);
						mTestRegVersatzX = mTestRegVersatzY = 0;
						for (size_t i = 0; i < a0.size(); i++) { gesamt++; int m = 0; for (int k = 0; k < 3; k++) m = std::max(m, abs(kanal(a0[i], k) - kanal(a1[i], k))); verschieden += m > 40; }   // Rundung an Pixelgrenzen des Rasters darf einzelne Pixel um eine Stufe kippen lassen
					}
				}
				for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); }
				srFreigeben(); klarUngueltig();
				pruefe(verschieden == 0, "Kantenscharf: das Gebiet der Vorstufen lässt sich verschieben (+-32 Pixel), ohne dass sich im Bild ein Pixel merklich ändert (Zoom 2, 2,5, 4; auch am Bildrand): " + std::to_string(verschieden) + " von " + std::to_string(gesamt) + " Pixeln um mehr als 40 Stufen anders");
			}
		}

		// 6i. Etappe A: Farbanpassung, Tönung, smarte Invertierung, Zeigerfarbe, Zeiger-Finder, Schreibmarke (Pixelprüfungen mit Gegenproben).
		{
			auto neutral = [&] {
				lm_setzeFarbanpassung(0, 1, 1); lm_setzeToenung(0, 0); lm_setzeZeigerFarbe(0xFFFFFFFFu, 0xFFFFFFFFu);
				lm_setzeSchreibmarke(0, 0, 0, 0); lm_setzeSchreibmarkenAussehen(0, 0xFF2020, 4); mFinderP = -1.0f; mTestFarbeErzwingen = false;
				lm_setzeZeigerLokator(0, 0xFFFF00, 2, 100, 0); mZlokSicht = 1.0f; lm_setzeWortMarke(0, 0, 0, 0); lm_setzeWortMarkenAussehen(1, 0xFFEB3B, 40);
				for (int ei = 0; ei < EINF_MAX; ei++) lm_setzeEinfrierAnsicht(ei, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				lm_setzeEinfrierAussehen(0xFF00FF, 3);
			};
			neutral();
			auto txt = [](double v, int n = 3) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
			const size_t N = quelle.size();
			auto kl = [](int v) { return std::max(0, std::min(255, v)); };
			auto gleichWie = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { size_t n = 0; for (size_t i = 0; i < a.size(); i++) n += a[i] == b[i]; return n; };
			const auto n0 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr); // Bezug: 1-fach, ohne Glättung, ohne Etappe-A-Wirkung
			auto bei1 = [&](const std::vector<uint32_t>& b, int x, int y) { return b[size_t(y) * B + x]; };
			// Anzahl Pixel, bei denen jeder Kanal höchstens tol von f(Kanal im Bezugsbild) abweicht.
			auto regelOk = [&](const std::vector<uint32_t>& ist, auto f, int tol) {
				size_t n = 0;
				for (size_t i = 0; i < ist.size(); i++) { bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(ist[i], k) - f(kanal(n0[i], k))) <= tol; n += ok; }
				return n;
			};

			// --- Farbanpassung ---
			{
				lm_setzeFarbanpassung(0, 1, 1);
				auto neu0 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				pruefe(gleichWie(neu0, n0) == N, "Farbanpassung neutral (0, 1, 1): pixelgleich zum Bild ohne Farbanpassung (" + std::to_string(gleichWie(neu0, n0)) + " von " + std::to_string(N) + ")");
				mTestFarbeErzwingen = true;
				auto erz = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				mTestFarbeErzwingen = false;
				int maxAbw = 0; for (size_t i = 0; i < N; i++) for (int k = 0; k < 3; k++) maxAbw = std::max(maxAbw, abs(kanal(erz[i], k) - kanal(n0[i], k)));
				pruefe(maxAbw <= 1, "Farbanpassung: auch wenn der Shader mit neutralen Werten wirklich rechnet, ändert sich kein Kanal um mehr als 1 Stufe (größte Abweichung " + std::to_string(maxAbw) + ")");
				lm_setzeToenung(0xFFFF00, 0.0f);
				auto t0 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				pruefe(gleichWie(t0, n0) == N, "Tönung mit Stärke 0: pixelgleich (Farbe egal)");
				lm_setzeToenung(0, 0);

				lm_setzeFarbanpassung(0.2f, 1, 1); auto hell = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-heller");
				lm_setzeFarbanpassung(-0.2f, 1, 1); auto dunkel = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-dunkler");
				auto plus51 = [&](int c) { return kl(c + 51); };
				auto minus51 = [&](int c) { return kl(c - 51); };
				pruefe(regelOk(hell, plus51, 2) == N, "Helligkeit +20 %: jeder Kanal ist um 51 Stufen heller (bei 255 begrenzt)");
				pruefe(regelOk(dunkel, minus51, 2) == N, "Helligkeit -20 %: jeder Kanal ist um 51 Stufen dunkler (bei 0 begrenzt)");
				pruefe(regelOk(dunkel, plus51, 2) < N / 2 && regelOk(hell, minus51, 2) < N / 2, "Gegenprobe Helligkeit: die jeweils falsche Richtung passt für weniger als die Hälfte der Pixel (" + std::to_string(regelOk(dunkel, plus51, 2)) + " / " + std::to_string(regelOk(hell, minus51, 2)) + ")");

				auto kontrastRegel = [&](double f) { return [f, kl](int c) { return kl(int(std::lround((c - 127.5) * f + 127.5))); }; };
				lm_setzeFarbanpassung(0, 2, 1); auto k2 = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-kontrast2");
				lm_setzeFarbanpassung(0, 0.5f, 1); auto k05 = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-kontrast05");
				pruefe(regelOk(k2, kontrastRegel(2.0), 2) == N, "Kontrast 2: jeder Kanal ist (c - 127,5) * 2 + 127,5, begrenzt");
				pruefe(regelOk(k05, kontrastRegel(0.5), 2) == N, "Kontrast 0,5: jeder Kanal ist (c - 127,5) * 0,5 + 127,5 (Weiß wird hellgrau 191)");
				pruefe(regelOk(k05, kontrastRegel(2.0), 2) < N / 2 && regelOk(k2, kontrastRegel(0.5), 2) < N / 2, "Gegenprobe Kontrast: die jeweils falsche Regel passt für weniger als die Hälfte der Pixel");

				lm_setzeFarbanpassung(0.1f, 1.5f, 1);
				auto hk = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				pruefe(regelOk(hk, [&](int c) { return kl(int(std::lround(((c / 255.0 - 0.5) * 1.5 + 0.6) * 255.0))); }, 2) == N, "Helligkeit +10 % und Kontrast 1,5 zusammen: Kontrast um die Mitte, dann Helligkeit addiert");

				lm_setzeFarbanpassung(0, 1, 0); auto s0 = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-saettigung0");
				size_t grauS0 = 0, grauBasis = 0;
				for (size_t i = 0; i < N; i++) {
					grauS0 += kanal(s0[i], 0) == kanal(s0[i], 1) && kanal(s0[i], 1) == kanal(s0[i], 2);
					grauBasis += kanal(n0[i], 0) == kanal(n0[i], 1) && kanal(n0[i], 1) == kanal(n0[i], 2);
				}
				pruefe(grauS0 == N, "Sättigung 0: jedes Pixel ist grau (Rot = Grün = Blau)");
				pruefe(grauBasis < N * 98 / 100, "Gegenprobe: das Bild ohne Farbanpassung hat farbige Pixel (nur " + std::to_string(grauBasis * 100 / N) + " % grau)");
				lm_setzeFarbanpassung(0, 1, 2); auto s2 = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"farbe-saettigung2");
				const uint32_t gr0 = bei1(n0, 140, 290), gr2 = bei1(s2, 140, 290); // mitten in der grünen Fläche (0, 150, 0)
				pruefe(kanal(gr0, 1) == 150 && abs(kanal(gr2, 1) - 193) <= 3 && kanal(gr2, 2) <= 2 && kanal(gr2, 0) <= 2,
					"Sättigung 2: das Grün (0, 150, 0) wird zu (0, 193, 0), Rot und Blau werden ganz weggedrückt (Ergebnis grün " + std::to_string(kanal(gr2, 1)) + ", Original " + std::to_string(kanal(gr0, 1)) + ")");

				// Reihenfolge: erst Farbfilter, dann Farbanpassung. Invertiert (255, 105, 255) + 20 % = (255, 156, 255); umgekehrt wäre es (204, 54, 204).
				lm_setzeFarbanpassung(0.2f, 1, 1); auto ih = lauf(0, 0, 1, 1, 0, 0, keineMaus, L"farbe-invertiert-heller");
				const uint32_t ihp = bei1(ih, 140, 290);
				pruefe(kanal(ihp, 2) >= 253 && abs(kanal(ihp, 1) - 156) <= 3 && kanal(ihp, 0) >= 253, "Farbanpassung wirkt NACH dem Farbfilter: invertiertes Grün + 20 % ist (255, 156, 255) (" + std::to_string(kanal(ihp, 2)) + ", " + std::to_string(kanal(ihp, 1)) + ", " + std::to_string(kanal(ihp, 0)) + ")");
				lm_setzeFarbanpassung(0, 1, 1);

				// Tönung
				lm_setzeToenung(0xFFFF00, 1.0f); auto ty = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"toenung-gelb");
				size_t tyOk = 0;
				for (size_t i = 0; i < N; i++) {
					const double luma = 0.2126 * kanal(n0[i], 2) + 0.7152 * kanal(n0[i], 1) + 0.0722 * kanal(n0[i], 0);
					tyOk += abs(kanal(ty[i], 2) - kanal(ty[i], 1)) <= 1 && kanal(ty[i], 0) <= 1 && std::fabs(kanal(ty[i], 2) - luma) <= 2.0;
				}
				pruefe(tyOk == N, "Tönung Gelb (Stärke 1): jedes Pixel ist seine Helligkeit in Gelb (Rot = Grün = Helligkeit, Blau = 0) (" + std::to_string(tyOk) + " von " + std::to_string(N) + ")");
				lm_setzeToenung(0x704214, 1.0f); auto sep = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"toenung-sepia");
				const uint32_t sp = bei1(sep, 790, 590); // weißer Grund -> Tönfarbe, auf den größten Kanal 1 gebracht: (255, 150, 46)
				pruefe(kanal(sp, 2) >= 253 && abs(kanal(sp, 1) - 150) <= 3 && abs(kanal(sp, 0) - 46) <= 3, "Tönung Sepia (0x704214): weißer Grund wird (255, 150, 46) (" + std::to_string(kanal(sp, 2)) + ", " + std::to_string(kanal(sp, 1)) + ", " + std::to_string(kanal(sp, 0)) + ")");
				lm_setzeToenung(0xFFFF00, 0.5f); auto th = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				const uint32_t tp = bei1(th, 790, 590);
				pruefe(kanal(tp, 2) >= 253 && kanal(tp, 1) >= 253 && abs(kanal(tp, 0) - 128) <= 3, "Tönung Gelb mit Stärke 0,5: weißer Grund wird zur Hälfte gelb (255, 255, 128) (Blau " + std::to_string(kanal(tp, 0)) + ")");
				pruefe(kanal(bei1(n0, 790, 590), 0) == 255 && gleichWie(ty, n0) < N / 2, "Gegenprobe Tönung: ohne Tönung ist der Grund (255, 255, 255), und das getönte Bild ist ein ganz anderes");
				lm_setzeToenung(0, 0);
			}

			// --- Smarte Invertierung (Filter 4) ---
			{
				neutral();
				auto anteil = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int x0, int y0, int x1, int y1, int tol) {
					size_t n = 0, g = 0;
					for (int yy = y0; yy < y1; yy++) for (int xx = x0; xx < x1; xx++) {
						const size_t i = size_t(yy) * B + xx; bool ok = true;
						for (int k = 0; k < 3; k++) ok &= abs(kanal(a[i], k) - kanal(b[i], k)) <= tol;
						n++; g += ok;
					}
					return double(g) / double(n);
				};
				auto sm1 = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-zoom1");
				auto iv1 = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
				const double textInv = anteil(sm1, iv1, 26, 26, 770, 150, 3), textOrig = anteil(sm1, n0, 26, 26, 770, 150, 3);
				const double fotoOrig = anteil(sm1, n0, 440, 400, 740, 520, 3), fotoInv = anteil(sm1, iv1, 440, 400, 740, 520, 3);
				const double fotoPlain = anteil(iv1, n0, 440, 400, 740, 520, 3);
				zeile("       Smarte Invertierung: Text-Bereich wie invertiert " + txt(textInv * 100, 1) + " %, wie Original " + txt(textOrig * 100, 1) + " % | Foto-Verlauf wie Original " +
					txt(fotoOrig * 100, 1) + " %, wie invertiert " + txt(fotoInv * 100, 1) + " % (einfach invertiert wäre es nur " + txt(fotoPlain * 100, 1) + " % wie Original)");
				pruefe(textInv >= 0.97, "Smart: Schrift auf weißem Grund wird invertiert (" + txt(textInv * 100, 1) + " % der Pixel wie bei normaler Invertierung)");
				pruefe(textOrig < 0.1, "Gegenprobe Smart: derselbe Text-Bereich ist NICHT das Original (" + txt(textOrig * 100, 1) + " % gleich)");
				pruefe(fotoOrig >= 0.9, "Smart: der Foto-Verlauf bleibt unverändert (" + txt(fotoOrig * 100, 1) + " % der Pixel wie das Original)");
				pruefe(fotoPlain < 0.05 && fotoInv < 0.1, "Gegenprobe Smart: normale Invertierung würde den Foto-Verlauf verändern (nur " + txt(fotoPlain * 100, 1) + " % gleich), Smart ist dort nicht invertiert (" + txt(fotoInv * 100, 1) + " %)");
				{ // scharfe Kante am Foto-Rand (vorher weicher Übergang über das 4x4-Blockraster): im Testbild liegt das Foto bei Quelle 400..780 x 360..560
					size_t mischP = 0, invGanz = 0, origGanz = 0;
					for (int yy = 340; yy < 580; yy++) for (int xx = 360; xx < 460; xx++) {
						const size_t i = size_t(yy) * B + xx; bool alsInv = true, alsOrig = true;
						for (int k = 0; k < 3; k++) { alsInv &= abs(kanal(sm1[i], k) - kanal(iv1[i], k)) <= 6; alsOrig &= abs(kanal(sm1[i], k) - kanal(n0[i], k)) <= 6; }
						mischP += !alsInv && !alsOrig; invGanz += alsInv; origGanz += alsOrig;
					}
					pruefe(mischP <= 480 && invGanz > 1000 && origGanz > 1000, "Smart: Foto-Rand ohne breiten Mischstreifen - " + std::to_string(mischP) + " Mischpixel (höchstens 2 Pixel breit entlang 240 Zeilen) zwischen " + std::to_string(invGanz) + " invertierten und " + std::to_string(origGanz) + " unveränderten");
				}
				{ // Synthetisches Bild: (i) Browserleiste (Mica-Grau mit Rauschen, bunte 16x16-Symbole, Schrift), (ii) weiße Seite mit schwarzem Text, (iii) Foto-Rechteck mit scharfen Kanten
					const int FX0 = 440, FY0 = 213, FX1 = 741, FY1 = 497;   // Foto: Spalten FX0..FX1-1, Zeilen FY0..FY1-1 (ungerade Maße, nicht am Block-Raster ausgerichtet)
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 4242;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { if (x >= 0 && y >= 0 && x < B && y < H) szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					for (int yy = 0; yy < 90; yy++) for (int xx = 0; xx < B; xx++) {   // Leiste: Reiter-Streifen dunkler, Werkzeugleiste heller, je +-2 Rauschen je Kanal
						const int g = yy < 40 ? 0xDC : 0xEE;
						setze(xx, yy, g + zr() % 5 - 2, g + zr() % 5 - 2, g + zr() % 5 - 2);
					}
					for (int xx = 150; xx < 640; xx++) for (int yy = 48; yy < 82; yy++) setze(xx, yy, 0xF8, 0xF8, 0xF8);   // Adressfeld, fast weiß
					const int sym[7][2] = { { 12, 12 }, { 120, 12 }, { 200, 12 }, { 20, 52 }, { 90, 52 }, { 660, 52 }, { 740, 52 } };
					for (auto& sp : sym) for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 16; xx++) { // buntes Symbol aus vier Farbfeldern mit Kerbe
						const int q = (xx / 8) + 2 * (yy / 8); const int farben[4][3] = { { 230, 60, 40 }, { 40, 160, 70 }, { 40, 90, 230 }, { 250, 200, 20 } };
						if ((xx - 8) * (xx - 8) + (yy - 8) * (yy - 8) > 64) continue;
						setze(sp[0] + xx, sp[1] + yy, farben[q][0], farben[q][1], farben[q][2]);
					}
					for (int zl = 14; zl < 80; zl += 34) for (int x = 240; x + 12 < 640; ) { const int w = 2 + zr() % 4, h = 7 + zr() % 3; for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) setze(x + xx, zl + yy, 0x30, 0x30, 0x30); x += w + 2 + zr() % 4; }
					for (int zl = 110; zl < 590; zl += 22)   // Seite: schwarzer Text auf Weiß (linke Hälfte)
						for (int x = 20; x + 10 < 400; ) { const int w = 2 + zr() % 5, h = 8 + zr() % 5; for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) setze(x + xx, zl + yy, 0, 0, 0); x += w + 2 + zr() % 4; }
					for (int yy = FY0; yy < FY1; yy++) for (int xx = FX0; xx < FX1; xx++) {   // Foto: Verlauf mit starkem Rauschen, Werte 40..210
						const int r = 60 + (xx - FX0) * 140 / (FX1 - FX0) + zr() % 61 - 30, g = 60 + (yy - FY0) * 140 / (FY1 - FY0) + zr() % 61 - 30, b = 190 - (xx - FX0) * 100 / (FX1 - FX0) + zr() % 61 - 30;
						setze(xx, yy, r, g, b);
					}
					auto szeneAnlegen = [&](const std::vector<uint32_t>& q) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q.data()); mFotoGueltig = false; };
					szeneAnlegen(szene);
					auto sN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto sI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto sS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-szene");
					mTestSmartAlt = 1.0f; mTestSmartEps2 = 0.000144f;
					auto sA = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-szene-alt");
					mTestSmartAlt = 0.0f; mTestSmartEps2 = 0.0016f;
					auto wieInv = [&](const std::vector<uint32_t>& a, int x0, int y0, int x1, int y1) { return anteil(a, sI, x0, y0, x1, y1, 3); };
					auto wieOrig = [&](const std::vector<uint32_t>& a, int x0, int y0, int x1, int y1) { return anteil(a, sN, x0, y0, x1, y1, 3); };
					const double leisteN = wieInv(sS, 0, 0, B, 90), seiteN = wieInv(sS, 10, 100, 420, 600), fotoN = wieOrig(sS, FX0 + 2, FY0 + 2, FX1 - 2, FY1 - 2);
					const double leisteA = wieInv(sA, 0, 0, B, 90), fotoA = wieOrig(sA, FX0 + 2, FY0 + 2, FX1 - 2, FY1 - 2);
					zeile("       Smart Szene (Leiste mit bunten Symbolen / Seite mit Text / Foto): neu invertiert " + txt(leisteN * 100) + " % / " + txt(seiteN * 100) + " % / Foto unverändert " + txt(fotoN * 100) + " %; alte Logik: Leiste " + txt(leisteA * 100) + " % invertiert, Foto unverändert " + txt(fotoA * 100) + " %");
					pruefe(leisteN >= 0.99, "Smart: die Browserleiste (Mica-Grau mit Rauschen, bunte Symbole, Schrift) wird invertiert (" + txt(leisteN * 100) + " % der Pixel wie bei normaler Invertierung)");
					pruefe(seiteN >= 0.99, "Smart: weiße Seite mit schwarzem Text wird invertiert (" + txt(seiteN * 100) + " %)");
					pruefe(fotoN >= 0.97, "Smart: das Foto-Rechteck mit scharfen Kanten bleibt unverändert (" + txt(fotoN * 100) + " % wie das Original)");
					pruefe(leisteA < 0.9, "Gegenprobe Smart: die alte Logik (enge Farbgleichheit, rohe Blockmaske bilinear) hält die Leiste für Foto (nur " + txt(leisteA * 100) + " % invertiert)");
					// Kanten: je Zeile/Spalte im Fenster +-12 Pixel um die Kante: Pixel, die nicht zur richtigen Seite passen (Übergangsbreite), und Lage der Kante (gezählte invertierte Pixel)
					struct KanteR { int fehlMax = 0, lageMin = 1 << 20, lageMax = -(1 << 20); };
					auto kanteMessen = [&](const std::vector<uint32_t>& a, int rand, bool waagerecht, bool fotoAufGrossenSeite, int v0, int v1) {
						KanteR r;
						for (int v = v0; v < v1; v++) {
							int fehl = 0, nInv = 0;
							for (int w = rand - 12; w < rand + 12; w++) {
								const int x = waagerecht ? v : w, y = waagerecht ? w : v; const size_t i = size_t(y) * B + x;
								bool istInv = true, istOrig = true;
								for (int k = 0; k < 3; k++) { istInv &= abs(kanal(a[i], k) - kanal(sI[i], k)) <= 6; istOrig &= abs(kanal(a[i], k) - kanal(sN[i], k)) <= 6; }
								const bool fotoSeite = fotoAufGrossenSeite ? w >= rand : w < rand;
								if (fotoSeite ? !istOrig : !istInv) fehl++;
								nInv += istInv && !istOrig;
							}
							r.fehlMax = std::max(r.fehlMax, fehl); r.lageMin = std::min(r.lageMin, nInv); r.lageMax = std::max(r.lageMax, nInv);
						}
						return r;
					};
					auto kL = kanteMessen(sS, FX0, false, true, FY0 + 12, FY1 - 12), kR = kanteMessen(sS, FX1, false, false, FY0 + 12, FY1 - 12);
					auto kO = kanteMessen(sS, FY0, true, true, FX0 + 12, FX1 - 12), kU = kanteMessen(sS, FY1, true, false, FX0 + 12, FX1 - 12);
					auto aL = kanteMessen(sA, FX0, false, true, FY0 + 12, FY1 - 12), aO = kanteMessen(sA, FY0, true, true, FX0 + 12, FX1 - 12);
					const std::string kz = "links " + std::to_string(kL.fehlMax) + "/" + std::to_string(kL.lageMax - kL.lageMin) + ", rechts " + std::to_string(kR.fehlMax) + "/" + std::to_string(kR.lageMax - kR.lageMin) +
						", oben " + std::to_string(kO.fehlMax) + "/" + std::to_string(kO.lageMax - kO.lageMin) + ", unten " + std::to_string(kU.fehlMax) + "/" + std::to_string(kU.lageMax - kU.lageMin);
					pruefe(kL.fehlMax <= 2 && kR.fehlMax <= 2 && kO.fehlMax <= 2 && kU.fehlMax <= 2, "Smart Fotokante: Übergang höchstens 2 Quellpixel breit an allen vier Kanten (größte Zahl falscher Pixel je Zeile/Spalte: " + kz + ")");
					pruefe(kL.lageMax - kL.lageMin <= 1 && kR.lageMax - kR.lageMin <= 1 && kO.lageMax - kO.lageMin <= 1 && kU.lageMax - kU.lageMin <= 1, "Smart Fotokante: gerade, keine Treppe über 1 Pixel entlang der Kante (Lage-Schwankung: " + kz + ")");
					pruefe(aL.fehlMax >= 4 && aO.fehlMax >= 4, "Gegenprobe Smart Fotokante: die alte Blockmaske hat breite, zerrissene Übergänge (falsche Pixel je Zeile links " + std::to_string(aL.fehlMax) + ", oben " + std::to_string(aO.fehlMax) + ")");
					szeneAnlegen(quelle);
				}
				{ // Rauschbild: volle Farbspanne, keine Struktur
					std::vector<uint32_t> rausch(size_t(B) * H); uint32_t zuf = 99;
					for (auto& p : rausch) { zuf = zuf * 1664525u + 1013904223u; p = 0xFF000000 | (zuf >> 8); }
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(rausch.data()); mFotoGueltig = false;
					auto nR = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto smR = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-rauschen");
					auto ivR = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					const double rO = anteil(smR, nR, 30, 30, 770, 570, 3), rI = anteil(ivR, nR, 30, 30, 770, 570, 3);
					pruefe(rO >= 0.9, "Smart: Rauschbild (alle Farben) bleibt unverändert (" + txt(rO * 100, 1) + " % der Pixel wie das Original)");
					pruefe(rI < 0.05, "Gegenprobe Smart: normale Invertierung verändert das Rauschbild (" + txt(rI * 100, 1) + " % gleich)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // 11.12.2026 (Papierkorb auf hellem Desktop): kleines helles körniges Symbol ganz invertiert, kleines buntes Foto daneben ganz Foto
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFECEEF2); uint32_t zf = 4711;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { if (x >= 0 && y >= 0 && x < B && y < H) szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					const int SX0 = 100, SY0 = 100, SX1 = 172, SY1 = 180, PX0 = 400, PY0 = 100, PX1 = 480, PY1 = 180;
					for (int y = SY0; y < SY1; y++) for (int x = SX0; x < SX1; x++) {   // Symbol: hellgraue zerknitterte Flächen (Korn, Verlauf), 2 Pixel grauer Rand
						const bool rand = x < SX0 + 2 || x >= SX1 - 2 || y < SY0 + 2 || y >= SY1 - 2;
						const int g = rand ? 120 : 205 + ((x / 9 + y / 7) % 3) * 12 + zr() % 31 - 15;
						setze(x, y, g, g + 2, g + 6);
					}
					for (int y = PY0; y < PY1; y++) for (int x = PX0; x < PX1; x++)   // kleines Foto: Meer (türkis, Rauschen, Verlauf)
						setze(x, y, 20 + (x - PX0) / 2 + zr() % 41 - 20, 120 + (y - PY0) / 2 + zr() % 41 - 20, 150 + zr() % 41 - 20);
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto kN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto kI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto kS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-symbol-klein");
					const std::string info = mFuellInfo;
					mFotoGueltig = false;
					auto kS2 = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
					mTestKleinAlt = true; mFotoGueltig = false;
					auto kA = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-symbol-klein-alt");
					mTestKleinAlt = false; mFotoGueltig = false;
					const double symInv = anteil(kS, kI, SX0, SY0, SX1, SY1, 3), symAltInv = anteil(kA, kI, SX0, SY0, SX1, SY1, 3);
					const double fotoOrig = anteil(kS, kN, PX0 + 3, PY0 + 3, PX1 - 3, PY1 - 3, 3), grundInv = anteil(kS, kI, 0, 0, B, 90, 3);
					zeile("       Smart kleines Symbol: invertiert " + txt(symInv * 100) + " % (ohne die Regel " + txt(symAltInv * 100) + " %), kleines Foto unverändert " + txt(fotoOrig * 100) + " %, Füllung: " + info);
					pruefe(symInv >= 0.99, "Smart: kleines helles körniges Symbol auf hellem Grund ist GANZ invertiert, nicht fleckig (" + txt(symInv * 100) + " % wie invertiert, verlangt 99 %)");
					pruefe(fotoOrig >= 0.995, "Smart: kleines buntes Foto daneben bleibt ganz unverändert (" + txt(fotoOrig * 100) + " %)");
					pruefe(grundInv >= 0.99, "Smart: der helle Grund wird dunkel (" + txt(grundInv * 100) + " % wie invertiert)");
					pruefe(kS == kS2, "Smart kleines Symbol: zweimal gerechnet dasselbe Bild (keine wechselnde Entscheidung)");
					pruefe(symAltInv < 0.9, "Gegenprobe Smart: ohne die Regel \"kleines Objekt ganz\" (Stand 0.2.25) wird das Symbol nicht ganz invertiert (" + txt(symAltInv * 100) + " %)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // Foto mit großen glatten, weichgezeichneten Stellen (Bokeh, Verlauf): Löcherfüllen - das ganze Foto-Rechteck bleibt unverändert
					const int FX0 = 440, FY0 = 213, FX1 = 741, FY1 = 497, FB = FX1 - FX0, FH = FY1 - FY0;
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 777;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { if (x >= 0 && y >= 0 && x < B && y < H) szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					for (int yy = 0; yy < 90; yy++) for (int xx = 0; xx < B; xx++) { const int g = yy < 40 ? 0xDC : 0xEE; setze(xx, yy, g + zr() % 5 - 2, g + zr() % 5 - 2, g + zr() % 5 - 2); }
					const int sym[5][2] = { { 12, 12 }, { 120, 12 }, { 20, 52 }, { 660, 52 }, { 740, 52 } };
					for (auto& sp : sym) for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 16; xx++) {
						const int q = (xx / 8) + 2 * (yy / 8); const int farben[4][3] = { { 230, 60, 40 }, { 40, 160, 70 }, { 40, 90, 230 }, { 250, 200, 20 } };
						if ((xx - 8) * (xx - 8) + (yy - 8) * (yy - 8) > 64) continue;
						setze(sp[0] + xx, sp[1] + yy, farben[q][0], farben[q][1], farben[q][2]);
					}
					for (int zl = 110; zl < 590; zl += 22)
						for (int x = 20; x + 10 < 400; ) { const int w = 2 + zr() % 5, h = 8 + zr() % 5; for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) setze(x + xx, zl + yy, 0, 0, 0); x += w + 2 + zr() % 4; }
					// Foto: Verlauf mit starkem Rauschen (Details), darin zwei große glatte Stellen: A innen (grün, mit einem detailreichen Teil), B in der rechten unteren Ecke (violett)
					const int AX0 = 45, AY0 = 45, AX1 = 180, AY1 = 140, DX0 = 80, DY0 = 70, DX1 = 130, DY1 = 105, BX0 = 170, BY0 = 160;
					for (int yy = 0; yy < FH; yy++) for (int xx = 0; xx < FB; xx++) {
						int r = 60 + xx * 140 / FB + zr() % 61 - 30, g = 60 + yy * 140 / FH + zr() % 61 - 30, b = 190 - xx * 100 / FB + zr() % 61 - 30;
						const bool inA = xx >= AX0 && xx < AX1 && yy >= AY0 && yy < AY1 && !(xx >= DX0 && xx < DX1 && yy >= DY0 && yy < DY1);
						const bool inB = xx >= BX0 && yy >= BY0;
						if (inA) { r = 100 + xx / 7 + zr() % 3 - 1; g = 170 - yy / 9 + zr() % 3 - 1; b = 110 + xx / 10 + zr() % 3 - 1; }
						else if (inB) { r = 150 + (xx - BX0) / 6 + zr() % 3 - 1; g = 120 + (yy - BY0) / 8 + zr() % 3 - 1; b = 190 - (xx - BX0) / 10 + zr() % 3 - 1; }
						setze(FX0 + xx, FY0 + yy, r, g, b);
					}
					auto szeneAnlegen = [&](const std::vector<uint32_t>& q) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q.data()); mFotoGueltig = false; };
					szeneAnlegen(szene);
					auto sN = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"smart-loecher-normal");
					auto sI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto sS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-loecher-neu");
					const int rechtecke = mFuellRechtecke; const double fuellMs = mFuellMs;
					mTestKeinFuellen = true; mFotoGueltig = false;
					auto sO = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-loecher-ohne-fuellen");
					mTestKeinFuellen = false; mFotoGueltig = false;
					auto wieInv = [&](const std::vector<uint32_t>& a, int x0, int y0, int x1, int y1) { return anteil(a, sI, x0, y0, x1, y1, 3); };
					auto wieOrig = [&](const std::vector<uint32_t>& a, int x0, int y0, int x1, int y1) { return anteil(a, sN, x0, y0, x1, y1, 3); };
					const double leiste = wieInv(sS, 0, 0, B, 90), seite = wieInv(sS, 10, 100, 420, 600);
					const double fotoGanz = wieOrig(sS, FX0 + 3, FY0 + 3, FX1 - 3, FY1 - 3), fotoA = wieOrig(sS, FX0 + AX0 + 3, FY0 + AY0 + 3, FX0 + AX1 - 3, FY0 + AY1 - 3);
					const double fotoB = wieOrig(sS, FX0 + BX0 + 3, FY0 + BY0 + 3, FX1 - 3, FY1 - 3);
					const double ohneGanz = wieOrig(sO, FX0 + 3, FY0 + 3, FX1 - 3, FY1 - 3), ohneB = wieOrig(sO, FX0 + BX0 + 3, FY0 + BY0 + 3, FX1 - 3, FY1 - 3), ohneA = wieOrig(sO, FX0 + AX0 + 3, FY0 + AY0 + 3, FX0 + AX1 - 3, FY0 + AY1 - 3);
					zeile("       Smart Foto mit glatten Stellen: Foto unverändert " + txt(fotoGanz * 100) + " % (Stelle A " + txt(fotoA * 100) + " %, Stelle B in der Ecke " + txt(fotoB * 100) + " %); ohne Löcherfüllen nur " + txt(ohneGanz * 100) + " % (A " +
						txt(ohneA * 100) + " %, B " + txt(ohneB * 100) + " %); Seite invertiert " + txt(seite * 100) + " %, Leiste " + txt(leiste * 100) + " %; " + std::to_string(rechtecke) + " Rechteck(e) gefüllt in " + txt(fuellMs, 1) + " ms (WARP, mit Warten auf die Grafik)");
					pruefe(fotoGanz >= 0.995, "Smart: das ganze Foto mit großen glatten, weichgezeichneten Stellen bleibt unverändert (" + txt(fotoGanz * 100) + " % der Pixel wie das Original, verlangt 99,5 %)");
					pruefe(fotoA >= 0.995 && fotoB >= 0.995, "Smart: auch die glatten Stellen selbst bleiben unverändert (innere Stelle " + txt(fotoA * 100) + " %, Stelle in der Ecke " + txt(fotoB * 100) + " %)");
					pruefe(seite >= 0.99 && leiste >= 0.99, "Smart: Seite mit Text (" + txt(seite * 100) + " %) und Leiste mit bunten Symbolen (" + txt(leiste * 100) + " %) sind weiter invertiert");
					pruefe(ohneGanz < 0.8 && ohneB < 0.5 && ohneA < 0.7, "Gegenprobe Smart: ohne Löcherfüllen (Stand davor) werden die glatten Stellen fleckig invertiert (Foto nur " + txt(ohneGanz * 100) + " % unverändert, Ecke " + txt(ohneB * 100) + " %, innere Stelle " + txt(ohneA * 100) + " %)");
					pruefe(rechtecke >= 1 && sS != sO, "Löcherfüllen hat ein Rechteck gefüllt, und das Bild unterscheidet sich vom Stand ohne Löcherfüllen");
					struct KanteR { int fehlMax = 0, lageMin = 1 << 20, lageMax = -(1 << 20); };
					auto kanteMessen = [&](int rand, bool waagerecht, bool fotoAufGrossenSeite, int v0, int v1) {
						KanteR r;
						for (int v = v0; v < v1; v++) {
							int fehl = 0, nInv = 0;
							for (int w = rand - 12; w < rand + 12; w++) {
								const int x = waagerecht ? v : w, y = waagerecht ? w : v; const size_t i = size_t(y) * B + x;
								bool istInv = true, istOrig = true;
								for (int k = 0; k < 3; k++) { istInv &= abs(kanal(sS[i], k) - kanal(sI[i], k)) <= 6; istOrig &= abs(kanal(sS[i], k) - kanal(sN[i], k)) <= 6; }
								const bool fotoSeite = fotoAufGrossenSeite ? w >= rand : w < rand;
								if (fotoSeite ? !istOrig : !istInv) fehl++;
								nInv += istInv && !istOrig;
							}
							r.fehlMax = std::max(r.fehlMax, fehl); r.lageMin = std::min(r.lageMin, nInv); r.lageMax = std::max(r.lageMax, nInv);
						}
						return r;
					};
					auto kL = kanteMessen(FX0, false, true, FY0 + 12, FY1 - 12), kR = kanteMessen(FX1, false, false, FY0 + 12, FY1 - 12);
					auto kO = kanteMessen(FY0, true, true, FX0 + 12, FX1 - 12), kU = kanteMessen(FY1, true, false, FX0 + 12, FX1 - 12);
					const std::string kz = "links " + std::to_string(kL.fehlMax) + "/" + std::to_string(kL.lageMax - kL.lageMin) + ", rechts " + std::to_string(kR.fehlMax) + "/" + std::to_string(kR.lageMax - kR.lageMin) +
						", oben " + std::to_string(kO.fehlMax) + "/" + std::to_string(kO.lageMax - kO.lageMin) + ", unten " + std::to_string(kU.fehlMax) + "/" + std::to_string(kU.lageMax - kU.lageMin);
					pruefe(kL.fehlMax <= 2 && kR.fehlMax <= 2 && kO.fehlMax <= 2 && kU.fehlMax <= 2, "Smart Fotokante mit Löcherfüllen: Übergang höchstens 2 Quellpixel breit an allen vier Kanten (falsche Pixel je Zeile/Spalte: " + kz + ")");
					pruefe(kL.lageMax - kL.lageMin <= 1 && kR.lageMax - kR.lageMin <= 1 && kO.lageMax - kO.lageMin <= 1 && kU.lageMax - kU.lageMin <= 1, "Smart Fotokante mit Löcherfüllen: gerade, keine Treppe über 1 Pixel (Lage-Schwankung: " + kz + ")");
					{ // Bildschirm ohne Foto: nichts wird gefüllt, die Seite bleibt invertiert
						std::vector<uint32_t> nurText(szene);
						for (int yy = FY0 - 2; yy < FY1 + 2; yy++) for (int xx = FX0 - 2; xx < FX1 + 2; xx++) nurText[size_t(yy) * B + xx] = 0xFFFFFFFF;
						szeneAnlegen(nurText);
						auto tI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
						auto tS = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
						pruefe(mFuellRechtecke == 0 && tS == tI, "Löcherfüllen ohne Foto: Seite mit Text und Leiste ist vollständig invertiert, nichts wird gefüllt (" + std::to_string(mFuellRechtecke) + " Rechtecke)");
					}
					{ // Löcherfüllen wie in der Lupe (ohne Testschalter): schon das erste Bild ist gefüllt
						szeneAnlegen(szene); mTestSynchron = false; fuellLoeschen();
						auto b1 = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
						const double gleich = anteil(b1, sS, 0, 0, B, H, 0);
						pruefe(gleich >= 0.9999, "Smart im Betrieb: schon das erste Bild ist pixelgleich zum fertigen Ergebnis (" + txt(gleich * 100, 3) + " %)");
						mTestSynchron = true; fuellLoeschen();
					}
					{ // 16.12.2026 (Johannes: "smart invertiert sieht ganz schlimm aus, dann schaltet es um"): Fensterwechsel bzw. Scrollen. Schon das ERSTE Bild mit dem neuen
					  // Inhalt muss so aussehen wie das fertige - die Füllmaske des alten Bildschirmbilds darf nie über dem neuen liegen.
						auto neuerInhalt = [&](const std::vector<uint32_t>& q) { szeneAnlegen(q); std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.neueInhalte++; };
						auto wechsel = [&](const std::vector<uint32_t>& von, const std::vector<uint32_t>& nach, const char* name) {
							mTestSynchron = true; fuellLoeschen(); neuerInhalt(nach);
							auto soll = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
							fuellLoeschen(); neuerInhalt(von);
							lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
							mTestSynchron = false; neuerInhalt(nach);
							auto erst = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
							size_t falsch = 0;
							for (size_t i = 0; i < erst.size(); i++) for (int k = 0; k < 3; k++) if (abs(kanal(erst[i], k) - kanal(soll[i], k)) > 6) { falsch++; break; }
							pruefe(falsch * 1000 < erst.size(), std::string("Smart ") + name + ": schon das erste Bild stimmt (" + std::to_string(falsch) + " von " + std::to_string(erst.size()) + " Pixeln falsch, erlaubt 0,1 %)");
						};
						std::vector<uint32_t> nurText(szene);
						for (int yy = FY0 - 2; yy < FY1 + 2; yy++) for (int xx = FX0 - 2; xx < FX1 + 2; xx++) nurText[size_t(yy) * B + xx] = ((yy - FY0) % 24 >= 8 && (yy - FY0) % 24 < 18 && (xx - FX0) % 9 < 3) ? 0xFF000000 : 0xFFFFFFFF;
						std::vector<uint32_t> gescrollt(nurText);
						const int SCROLL = 60;
						for (int yy = FY0; yy < FY1; yy++) for (int xx = FX0; xx < FX1; xx++) gescrollt[size_t(yy - SCROLL) * B + xx] = szene[size_t(yy) * B + xx];
						wechsel(szene, nurText, "Foto weg, Textseite kommt");
						wechsel(nurText, szene, "Textseite weg, Foto kommt");
						wechsel(szene, gescrollt, "Foto 60 Pixel gescrollt");
						mTestSynchron = true; fuellLoeschen();
					}
					szeneAnlegen(quelle);
				}
				{ // Banner mit Reihe dicht liegender Fotos (Kacheln, 12 Pixel Lücke in Grau): die Lücken bleiben invertiert, die Fotos unverändert
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 31337;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { if (x >= 0 && y >= 0 && x < B && y < H) szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					for (int zl = 20; zl < 120; zl += 22) for (int x = 20; x + 10 < 700; ) { const int w = 2 + zr() % 5, h = 8 + zr() % 5; for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) setze(x + xx, zl + yy, 0, 0, 0); x += w + 2 + zr() % 4; }
					const int KY0 = 150, KY1 = 270, KB = 150, LUECKE = 12, KX0 = 40;
					for (int yy = KY0; yy < KY1; yy++) for (int xx = KX0; xx < KX0 + 4 * (KB + LUECKE) - LUECKE; xx++) {
						const int t = (xx - KX0) / (KB + LUECKE), rx = (xx - KX0) % (KB + LUECKE);
						if (rx >= KB) { setze(xx, yy, 233, 235, 239); continue; }   // Lücke: einfarbig hellgrau
						setze(xx, yy, 40 + t * 40 + rx * 120 / KB + zr() % 61 - 30, 60 + (yy - KY0) * 140 / (KY1 - KY0) + zr() % 61 - 30, 200 - rx * 90 / KB + zr() % 61 - 30);
					}
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto bN = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"smart-banner-normal");
					auto bI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto bS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-banner-neu");
					size_t luN = 0, luG = 0, foN = 0, foG = 0;
					for (int t = 0; t < 4; t++) {
						if (t < 3) for (int yy = KY0 + 26; yy < KY1 - 26; yy++) for (int xx = KX0 + t * (KB + LUECKE) + KB; xx < KX0 + (t + 1) * (KB + LUECKE); xx++) {
							const size_t i = size_t(yy) * B + xx; bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(bS[i], k) - kanal(bI[i], k)) <= 6; luN++; luG += ok; }
						for (int yy = KY0 + 3; yy < KY1 - 3; yy++) for (int xx = KX0 + t * (KB + LUECKE) + 3; xx < KX0 + t * (KB + LUECKE) + KB - 3; xx++) {
							const size_t i = size_t(yy) * B + xx; bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(bS[i], k) - kanal(bN[i], k)) <= 3; foN++; foG += ok; }
					}
					const double lu = double(luG) / double(luN), fo = double(foG) / double(foN);
					zeile("       Smart Banner (4 Fotos, 12 Pixel graue Lücken): Lücken invertiert " + txt(lu * 100) + " %, Fotos unverändert " + txt(fo * 100) + " %");
					pruefe(lu >= 0.98, "Smart Banner: die schmalen Lücken zwischen dicht liegenden Fotos werden invertiert, kein weißer Streifen (" + txt(lu * 100) + " % der Lücken-Pixel wie bei normaler Invertierung)");
					pruefe(fo >= 0.99, "Smart Banner: die Fotos der Reihe bleiben unverändert (" + txt(fo * 100) + " %)");
					mTestKeinFuellen = true; mFotoGueltig = false;
					auto bO = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
					mTestKeinFuellen = false; mFotoGueltig = false;
					size_t luO = 0; for (int yy = KY0 + 26; yy < KY1 - 26; yy++) for (int xx = KX0 + KB; xx < KX0 + KB + LUECKE; xx++) { const size_t i = size_t(yy) * B + xx; bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(bO[i], k) - kanal(bI[i], k)) <= 6; luO += ok; }
					const double luOD = double(luO) / double(LUECKE * (KY1 - KY0 - 52));
					pruefe(bS != bO, "Gegenprobe Smart Banner: ohne Löcherfüllen sieht das Banner anders aus (Lücke dort zu " + txt(luOD * 100) + " % invertiert)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // Vorschaubild wie bei Wikipedia (Lupenvergleich 26.10.): Kasten mit 2 Pixel grauem Rahmen, 6 Pixel Innenabstand (248), um das Foto wieder 2 Pixel Grau.
				  // Die Rahmenlinien sind Oberfläche und werden invertiert - vorher blieb am Fotorand ein heller, ausgefranster Strich stehen.
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 4711;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					const int RX0 = 300, RY0 = 200, RX1 = 560, RY1 = 460;   // Kasten außen
					for (int yy = RY0; yy < RY1; yy++) for (int xx = RX0; xx < RX1; xx++) {
						const int dr = std::min({ xx - RX0, yy - RY0, RX1 - 1 - xx, RY1 - 1 - yy });
						if (dr < 2 || (dr >= 8 && dr < 10)) setze(xx, yy, 200, 204, 209);
						else if (dr < 8) setze(xx, yy, 248, 249, 250);
						else setze(xx, yy, 120 + (xx - RX0) / 3 + zr() % 41 - 20, 90 + (yy - RY0) / 3 + zr() % 41 - 20, 80 + zr() % 41 - 20);
					}
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto rN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto rI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto rS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-rahmen");
					mTestSmartLinieAus = 1.0f; mFotoGueltig = false;
					auto rO = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-rahmen-ohne-linienregel");
					mTestSmartLinieAus = 0.0f; mFotoGueltig = false;
					auto quote = [&](const std::vector<uint32_t>& b, const std::vector<uint32_t>& soll, bool linien, int tol) {
						size_t n = 0, g = 0;
						for (int yy = RY0 + 12; yy < RY1 - 12; yy++) for (int xx = RX0; xx < RX1; xx++) {
							const int dr = std::min({ xx - RX0, yy - RY0, RX1 - 1 - xx, RY1 - 1 - yy });
							const bool linie = dr < 2 || (dr >= 8 && dr < 10);
							if (linien ? !linie : dr < 14) continue;
							const size_t i = size_t(yy) * B + xx; bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(b[i], k) - kanal(soll[i], k)) <= tol; n++; g += ok;
						}
						return n ? double(g) / double(n) : 0.0;
					};
					const double lin = quote(rS, rI, true, 6), fot = quote(rS, rN, false, 3), linO = quote(rO, rI, true, 6);
					zeile("       Smart Vorschaubild mit Rahmen: Rahmenlinien invertiert " + txt(lin * 100) + " % (ohne Linien-Regel " + txt(linO * 100) + " %), Foto unverändert " + txt(fot * 100) + " %");
					pruefe(lin >= 0.98, "Smart: die grauen Rahmenlinien um ein Vorschaubild werden invertiert, kein heller Strich am Fotorand (" + txt(lin * 100) + " %)");
					pruefe(fot >= 0.99, "Smart: das Foto im Rahmen bleibt unverändert (" + txt(fot * 100) + " %)");
					pruefe(linO < 0.9, "Gegenprobe Smart: ohne Rahmenlinien-Regel bleiben die Linien am Foto teils hell (nur " + txt(linO * 100) + " % invertiert)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // Kontrastmodus (Lupenvergleich Bild 20): schwarzer Seitengrund, 1 Pixel blaue Rahmenlinie, im Foto am linken Rand ein fast schwarzer Schatten (10..20/0/0).
				  // Der Schatten ist nicht mit dem Grund verbunden (die Linie trennt) und bleibt Foto - vorher wurde er als weißer Fleck invertiert.
					std::vector<uint32_t> szene(size_t(B) * H, 0xFF000000); uint32_t zf = 815;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					const int FX0 = 300, FY0 = 150, FX1 = 620, FY1 = 470, SY0 = 260, SY1 = 360, SB = 14;   // Foto mit Linie; Schatten SB Pixel breit
					for (int yy = FY0; yy < FY1; yy++) for (int xx = FX0; xx < FX1; xx++) {
						const int dr = std::min({ xx - FX0, yy - FY0, FX1 - 1 - xx, FY1 - 1 - yy });
						if (dr < 1) setze(xx, yy, 131, 133, 252);
						else if (xx < FX0 + 1 + SB && yy >= SY0 && yy < SY1) setze(xx, yy, 10 + zr() % 11, zr() % 3, 0);
						else setze(xx, yy, 150 + (xx - FX0) / 4 + zr() % 41 - 20, 110 + (yy - FY0) / 4 + zr() % 41 - 20, 90 + zr() % 41 - 20);
					}
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto sN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto sS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-schatten");
					mTestSmartVerbAus = 1.0f; mFotoGueltig = false;
					auto sO = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-schatten-ohne-verbindung");
					mTestSmartVerbAus = 0.0f; mFotoGueltig = false;
					auto schatten = [&](const std::vector<uint32_t>& b) {
						size_t n = 0, g = 0;
						for (int yy = SY0 + 2; yy < SY1 - 2; yy++) for (int xx = FX0 + 1; xx < FX0 + 1 + SB; xx++) {
							const size_t i = size_t(yy) * B + xx; bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(b[i], k) - kanal(sN[i], k)) <= 3; n++; g += ok; }
						return n ? double(g) / double(n) : 0.0;
					};
					size_t grund = 0, grundN = 0;   // der echte Grund links neben dem Foto wird weiter invertiert (Weiß)
					for (int yy = SY0; yy < SY1; yy++) for (int xx = FX0 - 20; xx < FX0; xx++) { grundN++; grund += (sS[size_t(yy) * B + xx] & 0xFFFFFF) == 0xFFFFFF; }
					const double sch = schatten(sS), schO = schatten(sO), gr = double(grund) / double(grundN);
					zeile("       Smart Schatten am Fotorand hinter der Rahmenlinie: unverändert " + txt(sch * 100) + " % (ohne Verbindungs-Regel " + txt(schO * 100) + " %), Grund daneben invertiert " + txt(gr * 100) + " %");
					pruefe(sch >= 0.98 && gr >= 0.99, "Smart: ein fast schwarzer Schatten im Foto hinter der Rahmenlinie bleibt Foto, kein weißer Fleck; der schwarze Grund daneben wird weiter weiß (" + txt(sch * 100) + " %, " + txt(gr * 100) + " %)");
					pruefe(schO < 0.5, "Gegenprobe Smart: ohne Verbindungs-Regel wird der Schatten invertiert (nur " + txt(schO * 100) + " % unverändert)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // Foto mit WEICHEM Hintergrund (Volltest 27.10.: Windows-Bild, hellblauer Verlauf um die Blüten wurde braun invertiert): weiße Seite, darin ein Foto
				  // 400 x 300 mit sanftem Verlauf (ca. 3 Stufen je 32 Pixel, Rauschen +-1) und in der Mitte einem unruhigen Fleck (Rauschen +-30).
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 4711;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					const int FX0 = 200, FY0 = 120, FX1 = 600, FY1 = 420, MX = 400, MY = 290, MR = 80;
					for (int yy = FY0; yy < FY1; yy++) for (int xx = FX0; xx < FX1; xx++) {
						const double d = std::hypot(xx - 400.0, yy - 200.0);
						int r = int(130 + d * 0.1), g = int(172 + d * 0.08), b = int(200 + d * 0.06);
						if (std::hypot(double(xx - MX), double(yy - MY)) < MR) { r = 20 + zr() % 61; g = 60 + zr() % 61; b = 200 + zr() % 41; }
						else { r += zr() % 3 - 1; g += zr() % 3 - 1; b += zr() % 3 - 1; }
						szene[size_t(yy) * B + xx] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b));
					}
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto vN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto vS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-weicher-hintergrund");
					mTestVerlaufAus = true; mFotoGueltig = false;
					auto vO = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-weicher-hintergrund-ohne-verlauf");
					mTestVerlaufAus = false; mFotoGueltig = false;
					// Verlauf im Foto (ohne den Fleck und dessen Umgebung): unverändert? Seite in 3..20 Pixeln um das Foto: invertiert (Weiß -> Schwarz)?
					auto anteile = [&](const std::vector<uint32_t>& b, double& verl, double& seite) {
						size_t nV = 0, gV = 0, nS = 0, gS = 0;
						for (int yy = FY0 - 20; yy < FY1 + 20; yy++) for (int xx = FX0 - 20; xx < FX1 + 20; xx++) {
							const size_t i = size_t(yy) * B + xx;
							const bool imFoto = xx >= FX0 && xx < FX1 && yy >= FY0 && yy < FY1;
							if (imFoto) {
								if (std::hypot(double(xx - MX), double(yy - MY)) < MR + 30) continue;
								bool ok = true; for (int k = 0; k < 3; k++) ok &= abs(kanal(b[i], k) - kanal(vN[i], k)) <= 3;
								nV++; gV += ok;
							} else if (xx < FX0 - 3 || xx >= FX1 + 3 || yy < FY0 - 3 || yy >= FY1 + 3) { nS++; gS += (b[i] & 0xFFFFFF) == 0; }
						}
						verl = nV ? double(gV) / nV : 0; seite = nS ? double(gS) / nS : 0;
					};
					double vV, sV, vVo, sVo; anteile(vS, vV, sV); anteile(vO, vVo, sVo);
					zeile("       Smart Foto mit weichem Hintergrund: Verlauf unverändert " + txt(vV * 100) + " % (ohne Verlaufs-Erkennung " + txt(vVo * 100) + " %), Seite daneben invertiert " + txt(sV * 100) + " % (ohne " + txt(sVo * 100) + " %); gefüllt " + mFuellInfo);
					pruefe(vV >= 0.98 && sV >= 0.99, "Smart: weicher Hintergrund eines Fotos bleibt Foto (" + txt(vV * 100) + " %), die weiße Seite daneben wird weiter invertiert (" + txt(sV * 100) + " %)");
					pruefe(vVo < 0.5, "Gegenprobe Smart: ohne Verlaufs-Erkennung wird der weiche Hintergrund invertiert (nur " + txt(vVo * 100) + " % unverändert)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // Runde 52/53 (F-Smart): GEMALTES Bild (glatte bunte Flächen + Korn +-4 Stufen, wie gemalte Bilder/saubere Fotos) muss Foto bleiben;
				  // daneben Oberflächen, die NICHT Foto werden dürfen: graues Mica (220 +-2) und eingefärbtes Acryl (blau +-2) und eine glatte bunte Fläche.
					std::vector<uint32_t> szene(size_t(B) * H, 0xFFFFFFFF); uint32_t zf = 5353;
					auto zr = [&] { zf = zf * 1664525u + 1013904223u; return int((zf >> 16) & 0xFFFF); };
					auto setze = [&](int x, int y, int r, int g, int b) { szene[size_t(y) * B + x] = 0xFF000000 | (uint32_t(kl(r)) << 16) | (uint32_t(kl(g)) << 8) | uint32_t(kl(b)); };
					const int GX0 = 40, GY0 = 100, GX1 = 380, GY1 = 420;           // gemaltes Bild
					for (int yy = GY0; yy < GY1; yy++) for (int xx = GX0; xx < GX1; xx++) {
						const double u = double(xx - GX0) / (GX1 - GX0), v = double(yy - GY0) / (GY1 - GY0);
						const double huegel = 0.62 + 0.08 * std::sin(u * 7.0);
						const double sonne = std::hypot(u - 0.72, v - 0.25);
						int r, g, b;
						if (v > huegel) { r = int(70 + 40 * u); g = int(130 + 30 * (v - huegel) * 3); b = int(50 + 20 * u); }   // Wiese
						else if (sonne < 0.12) { r = 250; g = int(210 - 100 * sonne); b = int(90 + 200 * sonne); }            // Sonne
						else { r = int(110 + 60 * v); g = int(160 + 40 * v); b = int(225 - 10 * v); }                         // Himmel
						setze(xx, yy, r + zr() % 9 - 4, g + zr() % 9 - 4, b + zr() % 9 - 4);
					}
					const int OX0 = 450, OX1 = 760;                                   // Oberflächen rechts: Mica oben, Acryl Mitte, glatt bunt unten
					for (int yy = 60; yy < 200; yy++) for (int xx = OX0; xx < OX1; xx++) { const int d = zr() % 5 - 2; setze(xx, yy, 220 + d, 220 + d, 222 + d); }
					for (int yy = 250; yy < 390; yy++) for (int xx = OX0; xx < OX1; xx++) setze(xx, yy, 60 + zr() % 5 - 2, 110 + zr() % 5 - 2, 200 + zr() % 5 - 2);
					for (int yy = 440; yy < 560; yy++) for (int xx = OX0; xx < OX1; xx++) setze(xx, yy, 230, 120, 40);
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
					auto kN = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
					auto kI = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
					auto kS = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-gemalt");
					mTestKornAus = true; mFotoGueltig = false;
					auto kO = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-gemalt-ohne-korn");
					mTestKornAus = false; mFotoGueltig = false;
					mTestKornTeilAus = true; mFotoGueltig = false;
					auto kT = lauf(0, 0, 1, 4, 0, 0, keineMaus, L"smart-gemalt-ohne-teilfenster");
					mTestKornTeilAus = false; mFotoGueltig = false;
					// Inneres = ab 32 Pixel vom Bildrand; ganzes Bild = bis 3 Pixel an den Rand (Runde 54: Teilfenster halten auch den Randstreifen)
					const double gem = anteil(kS, kN, GX0 + 32, GY0 + 32, GX1 - 32, GY1 - 32, 3), gemO = anteil(kO, kN, GX0 + 32, GY0 + 32, GX1 - 32, GY1 - 32, 3);
					const double gemGanz = anteil(kS, kN, GX0 + 3, GY0 + 3, GX1 - 3, GY1 - 3, 3);
					const double mica = anteil(kS, kI, OX0 + 3, 63, OX1 - 3, 197, 3), acryl = anteil(kS, kI, OX0 + 3, 253, OX1 - 3, 387, 3), glatt = anteil(kS, kI, OX0 + 3, 443, OX1 - 3, 557, 3);
					const double gemGanzT = anteil(kT, kN, GX0 + 3, GY0 + 3, GX1 - 3, GY1 - 3, 3);
					zeile("       Smart gemaltes Bild: Inneres unverändert " + txt(gem * 100) + " % (ohne Korn-Regel " + txt(gemO * 100) + " %), ganzes Bild mit Rand " + txt(gemGanz * 100) + " % (ohne Teilfenster " + txt(gemGanzT * 100) + " %); invertiert: Mica " + txt(mica * 100) + " %, Acryl " + txt(acryl * 100) + " %, glatte Fläche " + txt(glatt * 100) + " %");
					pruefe(gem >= 0.95, "Smart: ein gemaltes Bild (glatte bunte Flächen mit feinem Korn) bleibt Foto, Inneres (" + txt(gem * 100) + " %)");
					pruefe(gemGanz >= 0.95, "Smart: das gemalte Bild bleibt auch am Rand Foto, ganzes Bild bis 3 Pixel an den Rand (" + txt(gemGanz * 100) + " %)");
					pruefe(gemGanzT < gemGanz - 0.1, "Gegenprobe Smart: ohne Teilfenster wird ein Randstreifen des gemalten Bilds invertiert (nur " + txt(gemGanzT * 100) + " % unverändert)");
					pruefe(mica >= 0.99 && acryl >= 0.99 && glatt >= 0.99, "Smart: graues Mica, eingefärbtes Acryl und glatte bunte Flächen werden weiter invertiert (" + txt(mica * 100) + " / " + txt(acryl * 100) + " / " + txt(glatt * 100) + " %)");
					pruefe(gemO < 0.5, "Gegenprobe Smart: ohne Korn-Regel wird das Innere des gemalten Bilds invertiert (nur " + txt(gemO * 100) + " % unverändert)");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // bei Zoom 4 mit Glättung dasselbe
					auto sm4 = lauf(ox, oy, z, 4, 2, 0, keineMaus, L"smart-zoom4");
					auto iv4 = lauf(ox, oy, z, 1, 2, 0, keineMaus, nullptr);
					const double a4 = anteil(sm4, iv4, 0, 0, B, H, 3);
					pruefe(a4 >= 0.97, "Smart bei Zoom 4 mit bikubischer Glättung: Schrift wie bei normaler Invertierung (" + txt(a4 * 100, 1) + " %)");
				}
				{ // Smart + Farbanpassung: Helligkeit wirkt auf das Ergebnis
					lm_setzeFarbanpassung(0.2f, 1, 1);
					auto smH = lauf(0, 0, 1, 4, 0, 0, keineMaus, nullptr);
					const double sh = anteil(smH, sm1, 26, 26, 770, 150, 3);
					const int v0 = kanal(sm1[size_t(5) * B + 5], 1), v1 = kanal(smH[size_t(5) * B + 5], 1);
					pruefe(v0 <= 2 && abs(v1 - 51) <= 3 && sh < 0.5, "Smart + Helligkeit +20 %: invertierter weißer Grund (0) wird 51 (" + std::to_string(v0) + " -> " + std::to_string(v1) + ")");
					lm_setzeFarbanpassung(0, 1, 1);
				}
			}

			// --- Eigene Zeigerfarbe ---
			{
				neutral();
				lm_setzeZeigerFarbe(0xFFFF00, 0xFF0000);
				auto mzF = lauf(ox, oy, z, 0, 0, 2.0f, maus, L"zeiger-gelb-rot");
				auto beiF = [&](const std::vector<uint32_t>& img, float zx, float zy) { return img[size_t(sy + int(zy * m + m / 2)) * B + sx + int(zx * m + m / 2)]; };
				pruefe(nah(beiF(mzF, 0, 5), 0xFF0000, 40), "Zeigerfarbe Gelb/Rot: der Rand ist rot (" + hex(beiF(mzF, 0, 5)) + ")");
				pruefe(nah(beiF(mzF, 3, 8), 0xFFFF00, 40), "Zeigerfarbe Gelb/Rot: das Innere ist gelb (" + hex(beiF(mzF, 3, 8)) + ")");
				pruefe(nah(beiF(mzF, 10, 3), hintergrund, 2), "Zeigerfarbe: außerhalb des Zeigers bleibt der Bildschirm sichtbar (" + hex(beiF(mzF, 10, 3)) + ")");
				lm_setzeZeigerFarbe(0x00FF00, 0xFFFFFFFFu);
				auto mzG = lauf(ox, oy, z, 0, 0, 2.0f, maus, nullptr);
				pruefe(nah(beiF(mzG, 3, 8), 0x00FF00, 40) && nah(beiF(mzG, 0, 5), 0, 40), "Zeigerfarbe nur Füllung (Grün): Inneres grün, Rand bleibt schwarz");
				lm_setzeZeigerFarbe(0xFFFFFFFFu, 0xFFFFFFFFu);
				auto mzS = lauf(ox, oy, z, 0, 0, 2.0f, maus, nullptr);
				pruefe(mzS == mz, "Zeigerfarbe 0xFFFFFFFF (Standard): pixelgleich zum Zeiger ohne eigene Farben");
				pruefe(mzF != mz && !nah(beiF(mz, 3, 8), 0xFFFF00, 40), "Gegenprobe: der Standard-Zeiger ist weiß/schwarz, nicht gelb/rot (Inneres " + hex(beiF(mz, 3, 8)) + ")");
				{ // invertiert (wie ZoomText): einfarbig, Weiß über dunklem, Schwarz über hellem Grund - Rand und Inneres gleich
					const uint32_t hg = hintergrund & 0xFFFFFF;
					const bool dunkel = 0.2126 * ((hg >> 16) & 0xFF) + 0.7152 * ((hg >> 8) & 0xFF) + 0.0722 * (hg & 0xFF) < 128;
					const uint32_t soll = dunkel ? 0xFFFFFF : 0x000000;
					lm_setzeZeigerFarbe(0xFFFFFFFEu, 0xFFFFFFFEu);
					auto mzI = lauf(ox, oy, z, 0, 0, 2.0f, maus, L"zeiger-invertiert");
					pruefe(nah(beiF(mzI, 3, 8), soll, 40) && nah(beiF(mzI, 0, 5), soll, 40) && nah(beiF(mzI, 10, 3), hintergrund, 2),
						"Zeiger invertiert: Inneres und Rand beide " + hex(soll) + " (Grund " + hex(hg) + "), außerhalb unverändert (" + hex(beiF(mzI, 3, 8)) + ", " + hex(beiF(mzI, 0, 5)) + ")");
					pruefe(!(nah(beiF(mz, 3, 8), soll, 40) && nah(beiF(mz, 0, 5), soll, 40)), "Gegenprobe: der Standard-Zeiger ist nicht einfarbig");
				}
				neutral();
			}

			// --- Filter 5: Helligkeit invertiert ---
			{
				neutral();
				const uint32_t farben[] = { 0xFFFF0000u, 0xFFFFFFFFu, 0xFF000000u, 0xFF808080u, 0xFF009600u, 0xFF0000FFu, 0xFFFFA500u, 0xFF4080C0u };
				const int nF = 8;
				std::vector<uint32_t> szene(size_t(B) * H);
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) szene[size_t(yy) * B + xx] = farben[xx * nF / B];
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(szene.data()); mFotoGueltig = false;
				auto mitteX = [&](int i) { return (i * B / nF + (i + 1) * B / nF) / 2; };
				auto basis5 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				auto f5 = lauf(0, 0, 1, 5, 0, 0, keineMaus, L"filter5-helligkeit-invertiert");
				auto norm1 = lauf(0, 0, 1, 1, 0, 0, keineMaus, nullptr);
				auto px = [&](const std::vector<uint32_t>& b, int band) { return b[size_t(H / 2) * B + mitteX(band)]; };
				const uint32_t rot = px(f5, 0), weiss = px(f5, 1), schwarz = px(f5, 2), grau = px(f5, 3), blau = px(f5, 5);
				pruefe(kanal(weiss, 0) <= 3 && kanal(weiss, 1) <= 3 && kanal(weiss, 2) <= 3, "Filter 5 Helligkeit invertiert: Weiß wird Schwarz (" + hex(weiss) + ")");
				pruefe(kanal(schwarz, 0) >= 252 && kanal(schwarz, 1) >= 252 && kanal(schwarz, 2) >= 252, "Filter 5: Schwarz wird Weiß (" + hex(schwarz) + ")");
				pruefe(abs(kanal(grau, 0) - 127) <= 2 && abs(kanal(grau, 1) - 127) <= 2 && abs(kanal(grau, 2) - 127) <= 2 && nah(grau, px(norm1, 3), 1),
					"Filter 5: Graustufe 128 wird 127 - genau wie die normale Invertierung (" + hex(grau) + " gegen " + hex(px(norm1, 3)) + ")");
				pruefe(kanal(rot, 2) >= 250 && kanal(rot, 2) - kanal(rot, 1) >= 40 && abs(kanal(rot, 1) - kanal(rot, 0)) <= 3,
					"Filter 5: reines Rot bleibt rot-dominant (nur heller/blasser: " + hex(rot) + "), Farbton bleibt");
				pruefe(kanal(blau, 0) >= 250 && kanal(blau, 0) - kanal(blau, 2) >= 10 && abs(kanal(blau, 1) - kanal(blau, 2)) <= 3, "Filter 5: reines Blau bleibt blau-dominant (" + hex(blau) + ")");
				pruefe(kanal(px(norm1, 0), 2) <= 3 && kanal(px(norm1, 0), 0) >= 252,
					"Gegenprobe Filter 5: die normale Invertierung macht aus Rot ein rotfreies Türkis (" + hex(px(norm1, 0)) + ") - Filter 5 tut das nicht");
				// ganze Fläche gegen die Rechenvorschrift (CPU) und die Helligkeit: Luma gespiegelt
				size_t gleich = 0, lumaOk = 0;
				for (size_t i = 0; i < f5.size(); i++) {
					double r = kanal(basis5[i], 2) / 255.0, g = kanal(basis5[i], 1) / 255.0, b = kanal(basis5[i], 0) / 255.0;
					const double y0 = 0.2126 * r + 0.7152 * g + 0.0722 * b;
					helligkeitInvertiert(r, g, b);
					gleich += abs(kanal(f5[i], 2) - int(std::lround(r * 255.0))) <= 2 && abs(kanal(f5[i], 1) - int(std::lround(g * 255.0))) <= 2 && abs(kanal(f5[i], 0) - int(std::lround(b * 255.0))) <= 2;
					const double y1 = (0.2126 * kanal(f5[i], 2) + 0.7152 * kanal(f5[i], 1) + 0.0722 * kanal(f5[i], 0)) / 255.0;
					lumaOk += std::fabs(y1 - (1.0 - y0)) <= 0.012;
				}
				pruefe(gleich == f5.size(), "Filter 5: jedes Pixel entspricht der Rechenvorschrift (" + std::to_string(gleich) + " von " + std::to_string(f5.size()) + ")");
				pruefe(lumaOk == f5.size(), "Filter 5: die Helligkeit ist überall genau gespiegelt (" + std::to_string(lumaOk) + " von " + std::to_string(f5.size()) + ")");
				pruefe(lauf(0, 0, 1, 5, 0, 0, keineMaus, nullptr) != basis5 && f5 != norm1, "Gegenprobe Filter 5: weder gleich dem Original noch gleich der normalen Invertierung (Rot und Blau unterscheiden sich)");
				// in allen Glättungen (Zoom 4): Filter 5 = Rechenvorschrift auf dem ungefilterten Bild derselben Glättung
				for (int gl = 0; gl < 4; gl++) {
					auto o = lauf(0, 0, 4, 0, gl, 0, keineMaus, nullptr);
					auto f = lauf(0, 0, 4, 5, gl, 0, keineMaus, nullptr);
					size_t ok = 0;
					for (size_t i = 0; i < f.size(); i++) {
						double r = kanal(o[i], 2) / 255.0, g = kanal(o[i], 1) / 255.0, b = kanal(o[i], 0) / 255.0;
						helligkeitInvertiert(r, g, b);
						ok += abs(kanal(f[i], 2) - int(std::lround(r * 255.0))) <= 5 && abs(kanal(f[i], 1) - int(std::lround(g * 255.0))) <= 5 && abs(kanal(f[i], 0) - int(std::lround(b * 255.0))) <= 5;
					}
					pruefe(ok * 1000 >= f.size() * 995 && f != o, std::string("Filter 5 mit Glättung ") + (gl == 0 ? "aus" : gl == 1 ? "bilinear" : gl == 2 ? "bikubisch" : "kantenscharf") + ": folgt der Rechenvorschrift (" + std::to_string(ok) + " von " + std::to_string(f.size()) + ")");
				}
				pruefe(lm_kannFilter(0) == 1 && lm_kannFilter(4) == 1 && lm_kannFilter(5) == 1 && lm_kannFilter(6) == 0 && lm_kannFilter(-1) == 0, "lm_kannFilter: 0 bis 5 bekannt, 6 und -1 nicht");
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
			}

			// --- Zeiger-Finder ---
			{
				neutral();
				pruefe(finderFortschritt(-5, 1000) < 0 && finderFortschritt(0, 1000) == 0.0f && std::fabs(finderFortschritt(500, 1000) - 0.5f) < 1e-6f && finderFortschritt(999, 1000) > 0.99f,
					"Zeiger-Finder: Fortschritt 0 bei Start, 0,5 zur Hälfte, fast 1 am Ende");
				pruefe(finderFortschritt(1000, 1000) < 0 && finderFortschritt(1500, 1000) < 0 && finderFortschritt(10, 0) < 0 && finderFortschritt(10, -4) < 0,
					"Gegenprobe Zeiger-Finder: vor dem Start, nach Ablauf und ohne Dauer ist er aus");
				lm_zeigerFinden(100000);
				const bool geklemmt = gFinderDauerMs.load() == 5000;
				lm_zeigerFinden(0);
				pruefe(geklemmt && finderFortschritt(zeitMs() - gFinderStartMs.load(), gFinderDauerMs.load()) < 0, "Zeiger-Finder: Dauer auf höchstens 5000 ms begrenzt, 0 ms beendet sofort");
				lm_zeigerFinden(60000);
				const float jetztP = finderFortschritt(zeitMs() - gFinderStartMs.load(), gFinderDauerMs.load());
				pruefe(jetztP >= 0 && jetztP < 0.05f, "Zeiger-Finder: direkt nach lm_zeigerFinden läuft er (Fortschritt " + txt(jetztP) + ")");
				lm_zeigerFinden(0);

				const float rMax = 0.4f * float(std::min(B, H)), rMin = 20.0f;
				const uint32_t FARBE_K = 0xFF00CC;   // Kern des Rings: Magenta (255, 0, 204)
				const double cx = (maus.x - ox) * z, cy = (maus.y - oy) * z;
				auto ohneF = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
				pruefe(ohneF == aus, "Zeiger-Finder aus (Fortschritt -1): Bild ist unverändert");
				auto pruefeRinge = [&](float p, const wchar_t* bmp, double& mittlererAbstand) {
					mFinderP = p;
					auto mit = lauf(ox, oy, z, 0, 0, 0, maus, bmp);
					mFinderP = -1.0f;
					float r[FINDER_RINGE]; int aktiv = 0;
					for (int k = 0; k < FINDER_RINGE; k++) { r[k] = finderRadius(k, p, rMax, rMin); aktiv += r[k] > 0; }
					size_t fremd = 0, geaendert = 0, weissN = 0, weissOk = 0, hellN = 0, hellOk = 0, schwarzN = 0, schwarzOk = 0; double summeD = 0;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const size_t i = size_t(yy) * B + xx;
						const double d = std::hypot(xx + 0.5 - cx, yy + 0.5 - cy);
						bool imBand = false;
						for (int k = 0; k < FINDER_RINGE; k++) if (r[k] > 0) {
							const double a = std::fabs(d - r[k]);
							imBand |= a <= 7.6;
							if (a <= 2.5) { weissN++; weissOk += (mit[i] & 0xFFFFFF) == FARBE_K; }
							if (a >= 4.0 && a <= 4.5) { hellN++; hellOk += (mit[i] & 0xFFFFFF) == 0xFFFFFF; }
							if (a >= 6.0 && a <= 6.5) { schwarzN++; schwarzOk += (mit[i] & 0xFFFFFF) == 0; }
						}
						if (mit[i] != ohneF[i]) { geaendert++; summeD += d; if (!imBand) fremd++; }
					}
					mittlererAbstand = geaendert ? summeD / double(geaendert) : 0.0;
					const std::string n = "Fortschritt " + txt(p, 2) + " (" + std::to_string(aktiv) + " Ringe)";
					pruefe(aktiv > 0 && fremd == 0 && geaendert > 200, "Zeiger-Finder " + n + ": geändert sind nur Pixel in den Ringen um die Zeigerspitze (" + std::to_string(geaendert) + " Pixel, davon außerhalb der Ringe: " + std::to_string(fremd) + ")");
					pruefe(weissN > 300 && weissOk == weissN && hellN > 100 && hellOk == hellN && schwarzN > 100 && schwarzOk == schwarzN,
						"Zeiger-Finder " + n + ": Kern rein Magenta (" + std::to_string(weissOk) + " von " + std::to_string(weissN) + "), heller Saum rein weiß (" + std::to_string(hellOk) + " von " + std::to_string(hellN) + "), äußerer Saum rein schwarz (" + std::to_string(schwarzOk) + " von " + std::to_string(schwarzN) + ")");
				};
				double d3 = 0, d8 = 0, d1 = 0;
				pruefeRinge(0.3f, L"zeiger-finder-03", d3);
				pruefeRinge(0.8f, L"zeiger-finder-08", d8);
				pruefeRinge(0.05f, L"zeiger-finder-005", d1);
				pruefe(d8 < d3 && d3 < d1, "Zeiger-Finder: die Ringe schrumpfen - mittlerer Abstand der Ring-Pixel zur Zeigerspitze " + txt(d1, 0) + " (Start) > " + txt(d3, 0) + " > " + txt(d8, 0) + " (Ende)");
				pruefe(finderRadius(0, 0.0f, rMax, rMin) < 0 && finderRadius(0, 1e-4f, rMax, rMin) > rMax - 2.0f && finderRadius(2, 0.99f, rMax, rMin) < rMin + 2.0f && finderRadius(2, 1.0f, rMax, rMin) < 0 && finderRadius(1, 0.05f, rMax, rMin) < 0,
					"Zeiger-Finder: erster Ring beginnt außen, letzter endet innen und verschwindet; der zweite Ring startet gestaffelt später");
				{ // auf JEDEM Grund deutlich sichtbar: Anteil der Pixel im Ring-Streifen (bis 8 Pixel um die Ringmitte), die sich um mehr als 40 Helligkeitsstufen vom Grund abheben
					struct Grund { const char* name; uint32_t farbe; };
					const Grund gruende[] = { { "Weiß", 0xFFFFFFFFu }, { "Schwarz", 0xFF000000u }, { "Mittelgrau", 0xFF808080u }, { "Magenta wie der Kern", 0xFFFF00CCu }, { "Gelb", 0xFFFFFF00u }, { "Dunkelblau", 0xFF101060u } };
					auto sichtbar = [&](const std::vector<uint32_t>& mit, const std::vector<uint32_t>& ohne, double& breite) {
						size_t band = 0, hebt = 0;
						const float p = 0.3f; float r[FINDER_RINGE];
						for (int k = 0; k < FINDER_RINGE; k++) r[k] = finderRadius(k, p, rMax, rMin);
						for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
							const double d = std::hypot(xx + 0.5 - cx, yy + 0.5 - cy);
							bool drin = false; for (int k = 0; k < FINDER_RINGE; k++) drin |= r[k] > 0 && std::fabs(d - r[k]) <= 8.0;
							if (!drin) continue;
							const size_t i = size_t(yy) * B + xx; band++;
							hebt += std::fabs(helligkeitBgra(mit[i]) - helligkeitBgra(ohne[i])) > 40.0;
						}
						breite = band ? 17.0 * double(hebt) / double(band) : 0.0;   // mittlere sichtbare Breite des 17 Pixel breiten Streifens
						return band ? double(hebt) / double(band) : 0.0;
					};
					double minAnteil = 1.0, bw = 0; std::string liste;
					auto grundAnlegen = [&](uint32_t f) { std::vector<uint32_t> g(size_t(B) * H, f); freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(g.data()); mFotoGueltig = false; };
					for (const Grund& g : gruende) {
						grundAnlegen(g.farbe);
						auto ohne = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
						mFinderP = 0.3f; auto mit = lauf(ox, oy, z, 0, 0, 0, maus, nullptr); mFinderP = -1.0f;
						const double a = sichtbar(mit, ohne, bw); minAnteil = std::min(minAnteil, a);
						liste += std::string(g.name) + " " + txt(a * 100, 0) + " % (" + txt(bw, 1) + " px), ";
					}
					{ // bunter Grund: das Testbild selbst
						freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
						auto ohne = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
						mFinderP = 0.3f; auto mit = lauf(ox, oy, z, 0, 0, 0, maus, nullptr); mFinderP = -1.0f;
						const double a = sichtbar(mit, ohne, bw); minAnteil = std::min(minAnteil, a);
						liste += "Testbild (bunt) " + txt(a * 100, 0) + " % (" + txt(bw, 1) + " px)";
					}
					zeile("       Zeiger-Finder Sichtbarkeit (Anteil des Streifens mit mehr als 40 Stufen Helligkeitsabstand zum Grund): " + liste);
					pruefe(minAnteil >= 0.40, "Zeiger-Finder: auf Weiß, Schwarz, Grau, Magenta, Gelb, Dunkelblau und dem bunten Testbild klar abgehoben (kleinster Anteil " + txt(minAnteil * 100, 0) + " %, Schwelle 40 %)");
					// Gegenprobe: die alte Darstellung (weißer Ring mit 2 Pixel schwarzem Rand) auf Weiß
					grundAnlegen(0xFFFFFFFFu);
					auto ohneW = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
					mTestFinderAlt = 1.0f; mFinderP = 0.3f; auto altW = lauf(ox, oy, z, 0, 0, 0, maus, nullptr); mFinderP = -1.0f; mTestFinderAlt = 0.0f;
					double bAlt = 0; const double aAlt = sichtbar(altW, ohneW, bAlt);
					pruefe(aAlt < 0.37, "Gegenprobe Zeiger-Finder: die alte Darstellung (weiß mit dünnem schwarzem Rand) auf weißem Grund fällt durch (nur " + txt(aAlt * 100, 0) + " % abgehoben, sichtbare Breite " + txt(bAlt, 1) + " statt " + txt(bw, 1) + " Pixel)");
					// Dicke: entlang einer waagerechten Linie durch die Zeigerspitze nach rechts und links, auf Mittelgrau
					grundAnlegen(0xFF808080u);
					auto ohneG = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
					mFinderP = 0.3f; auto mitG = lauf(ox, oy, z, 0, 0, 0, maus, L"zeiger-finder-grau"); mFinderP = -1.0f;
					int gemessen = 0, dickeOk = 0, kernOk = 0; std::string dz;
					for (int k = 0; k < FINDER_RINGE; k++) for (int seite : { 1, -1 }) {
						const float rk = finderRadius(k, 0.3f, rMax, rMin); if (rk <= 0) continue;
						const int yy = int(std::floor(cy)); int geaendert = 0, kern = 0; bool drin = true;
						for (int dx = int(rk) - 10; dx <= int(rk) + 10; dx++) {
							const int xx = int(std::floor(cx)) + seite * dx; if (xx < 0 || xx >= B) { drin = false; break; }
							const size_t i = size_t(yy) * B + xx; geaendert += mitG[i] != ohneG[i]; kern += (mitG[i] & 0xFFFFFF) == FARBE_K;
						}
						if (!drin) continue;
						gemessen++; dickeOk += geaendert >= 13 && geaendert <= 16; kernOk += kern >= 6 && kern <= 8;
						dz += "Ring " + std::to_string(k) + (seite > 0 ? " rechts " : " links ") + std::to_string(geaendert) + "/" + std::to_string(kern) + "; ";
					}
					pruefe(gemessen >= 3 && dickeOk == gemessen && kernOk == gemessen, "Zeiger-Finder Dicke: der Ring ist insgesamt 13 bis 16 Pixel breit und sein Magenta-Kern 6 bis 8 Pixel (geändert/Kern: " + dz + ")");
					freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				}
				{ // über allem: über der Lesezeile und über dem eigenen Zeiger
					lm_setzeLesezeilenAussehen(0.18f, 0.0f, 0xFFEB3B, 0x0B1F4D, 0x2E7D32, L"Segoe UI");
					lm_setzeLesezeile(L"Lesezeile: Äpfel 123", 11, 5);
					auto lzO = lauf(ox, oy, z, 0, 0, 0, maus, nullptr);
					mFinderP = 0.01f; auto lzF = lauf(ox, oy, z, 0, 0, 0, maus, L"zeiger-finder-lesezeile"); mFinderP = -1.0f;
					lm_setzeLesezeile(L"", -1, -1);
					const int y0 = H - int(0.18f * H);
					size_t imStreifen = 0; for (int yy = y0; yy < H; yy++) for (int xx = 0; xx < B; xx++) imStreifen += lzF[size_t(yy) * B + xx] != lzO[size_t(yy) * B + xx];
					pruefe(imStreifen > 500, "Zeiger-Finder liegt über der Lesezeile (" + std::to_string(imStreifen) + " veränderte Pixel im Streifen)");
					auto mzo = lauf(ox, oy, z, 0, 0, 2.0f, maus, nullptr);
					mFinderP = 0.95f; auto mzf = lauf(ox, oy, z, 0, 0, 2.0f, maus, L"zeiger-finder-zeiger"); mFinderP = -1.0f;
					const float r2 = finderRadius(2, 0.95f, rMax, rMin);
					size_t n = 0, w = 0;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const size_t i = size_t(yy) * B + xx;
						const double d = std::hypot(xx + 0.5 - cx, yy + 0.5 - cy);
						if (r2 > 0 && std::fabs(d - r2) <= 2.5 && mzo[i] != ohneF[i]) { n++; w += (mzf[i] & 0xFFFFFF) == FARBE_K; }
					}
					pruefe(n > 20 && w == n, "Zeiger-Finder liegt über dem eigenen Zeiger: Ring-Pixel auf dem Zeiger sind rein Magenta (" + std::to_string(w) + " von " + std::to_string(n) + ")");
				}
				mFinderP = -1.0f;
			}

			// --- Dauerhafter Zeiger-Lokator ---
			{
				neutral();
				const POINT mz{ 150, 100 };
				const double cx = (mz.x - ox) * z, cy = (mz.y - oy) * z;   // Zeigerspitze in Ausgabe-Pixeln
				const int yy0 = int(std::floor(cy)), xx0 = int(std::floor(cx));
				const uint32_t ROT = 0xFF0000;
				auto grundAnlegen = [&](uint32_t f) { std::vector<uint32_t> g(size_t(B) * H, f); freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(g.data()); mFotoGueltig = false; };
				auto zlauf = [&](int filter, const wchar_t* name) { return lauf(ox, oy, z, filter, 0, 0, mz, name); };
				// reine Funktion: Sichtbarkeit
				pruefe(zeigerLokatorSicht(0, 99999) == 1.0f && zeigerLokatorSicht(1, 0) == 1.0f && zeigerLokatorSicht(1, 1500) == 1.0f && zeigerLokatorSicht(1, -5) == 1.0f && std::fabs(zeigerLokatorSicht(1, 1650) - 0.5f) < 1e-5f && zeigerLokatorSicht(1, 1800) == 0.0f && zeigerLokatorSicht(1, 99999) == 0.0f,
					"Zeiger-Lokator Bedingung 'nur bei Bewegung': 1 bis 1500 ms Ruhe, dann in 300 ms weich aus, danach 0; Bedingung 'immer' bleibt bei 1");
				pruefe(zeigerLokatorSicht(1, 1700) > 0.0f && zeigerLokatorSicht(1, 1700) < 1.0f && zeigerLokatorSicht(0, 1700) == 1.0f && zeigerLokatorSicht(1, 2500) < zeigerLokatorSicht(1, 1600),
					"Gegenprobe Bedingung: mitten im Ausblenden ein Wert dazwischen, 'immer' blendet nie aus");
				{ // das Aus-Blenden löst ein Bild aus (Leerlauf), ohne Änderung nicht
					ZeichenLage l; pruefe(!mussZeichnen(l), "Leerlauf: ohne Änderung wird nicht gezeichnet (Bezug für den Zeiger-Lokator)");
					l.zeigerLokatorBlendet = true; pruefe(mussZeichnen(l), "Leerlauf: blendet der Zeiger-Lokator gerade ein oder aus -> zeichnen");
				}
				// Werte werden übernommen und begrenzt
				lm_setzeZeigerLokator(9, 0xFF112233u, 0, 5, 7);
				const bool b1 = gZlArt == 0 && gZlFarbe == 0x112233 && gZlGroesse == 1 && gZlDeckkraft == 10 && gZlBedingung == 0;
				lm_setzeZeigerLokator(2, 0xABCDEF, 99, 500, 1);
				const bool b2 = gZlArt == 2 && gZlFarbe == 0xABCDEF && gZlGroesse == 3 && gZlDeckkraft == 100 && gZlBedingung == 1;
				lm_setzeZeigerLokator(-1, 0, 2, 50, 0); const bool b3 = gZlArt == 0;
				lm_setzeZeigerLokator(3, 0, 2, 50, 0); const bool b4 = gZlArt == 3 && gZlGroesse == 2 && gZlDeckkraft == 50;
				pruefe(b1 && b2 && b3 && b4, "lm_setzeZeigerLokator: Werte übernommen und begrenzt (Art außer 1..3 = aus, Größe 1..3, Deckkraft 10..100, Bedingung 0 oder 1, Farbe 24 Bit)");
				lm_setzeZeigerLokator(0, ROT, 2, 100, 0);

				grundAnlegen(0xFF808080u);
				const auto basisG = zlauf(0, nullptr);
				// Kreis, Größe 2 (Radius 46, Kern 4 Pixel): von innen nach außen Kern in der Farbe, dunkler Saum, heller Saum - auf mittelgrauem Grund sind alle drei zu sehen
				lm_setzeZeigerLokator(1, ROT, 2, 100, 0);
				const auto kreis = zlauf(0, L"zeiger-lokator-kreis");
				{
					const int R = int(zlRadius(2));
					struct Folge { int k = 0, d = 0, h = 0, andere = 0; bool geordnet = true; };
					auto folge = [&](const std::vector<uint32_t>& bild, int seite) { // von der Ringmitte nach außen
						Folge f; int zustand = 0;   // 0 Kern, 1 dunkel, 2 hell
						for (int dx = -2; dx <= 10; dx++) {   // ab der Mitte des Kerns (2 Pixel nach innen) bis kurz hinter den hellen Saum (dunkler Saum jetzt 5,5 Pixel breit)
							const int xx = seite > 0 ? xx0 + R + dx : xx0 - 1 - R - dx;   // gespiegelt um die Zeigerspitze
							const uint32_t p = bild[size_t(yy0) * B + xx] & 0xFFFFFF;
							int s = p == ROT ? 0 : (p == 0 ? 1 : (p == 0xFFFFFF ? 2 : -1));
							if (s < 0) { f.andere++; continue; }
							if (s == 0) f.k++; else if (s == 1) f.d++; else f.h++;
							if (s < zustand) f.geordnet = false;
							zustand = std::max(zustand, s);
						}
						return f;
					};
					const Folge r = folge(kreis, 1), l = folge(kreis, -1);
					pruefe(r.k >= 3 && r.d >= 1 && r.h >= 1 && r.geordnet && r.andere <= 6, "Zeiger-Lokator Kreis: rechts von innen nach außen Kern in der Farbe (" + std::to_string(r.k) + " Pixel), dunkler Saum (" + std::to_string(r.d) + "), heller Saum (" + std::to_string(r.h) + "), in dieser Reihenfolge");
					pruefe(l.k >= 3 && l.d >= 1 && l.h >= 1 && l.geordnet && l.andere <= 6,"Zeiger-Lokator Kreis: links genauso (Kern " + std::to_string(l.k) + ", dunkel " + std::to_string(l.d) + ", hell " + std::to_string(l.h) + ")");
					// nur Pixel nahe dem Ring ändern sich; Mitte und Umgebung bleiben wie ohne
					size_t geaendert = 0, fremd = 0;
					for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) {
						const size_t i = size_t(y) * B + x;
						if (kreis[i] == basisG[i]) continue;
						geaendert++;
						const double d = std::hypot(x + 0.5 - cx, y + 0.5 - cy);
						if (std::fabs(d - R) > zlBreite(2) * 0.5 + zlDunkel(zlBreite(2)) + ZL_SAUM + 1.5) fremd++;
					}
					pruefe(geaendert > 800 && fremd == 0, "Zeiger-Lokator Kreis: geändert sind nur Pixel am Ring um die Zeigerspitze (" + std::to_string(geaendert) + " Pixel, davon fern vom Ring: " + std::to_string(fremd) + ")");
					pruefe(kreis[size_t(yy0) * B + xx0] == basisG[size_t(yy0) * B + xx0], "Zeiger-Lokator Kreis: die Zeigerspitze selbst bleibt frei");
					// sichtbar auf hellem UND dunklem Grund: auf Weiß der dunkle Saum, auf Schwarz der helle Saum
					for (uint32_t grund : { 0xFFFFFFFFu, 0xFF000000u }) {
						grundAnlegen(grund);
						lm_setzeZeigerLokator(0, ROT, 2, 100, 0); const auto leer = zlauf(0, nullptr); lm_setzeZeigerLokator(1, ROT, 2, 100, 0); const auto mit = zlauf(0, nullptr);
						size_t hebt2 = 0; for (int dx = -(R + 8); dx <= R + 8; dx++) { const double d = std::fabs(std::fabs(dx + 0.5) - R); if (d > 6.0) continue; const size_t i = size_t(yy0) * B + xx0 + dx; hebt2 += std::fabs(helligkeitBgra(mit[i]) - helligkeitBgra(leer[i])) > 40.0; }
						pruefe(hebt2 >= 8, std::string("Zeiger-Lokator Kreis auf ") + (grund == 0xFFFFFFFFu ? "Weiß" : "Schwarz") + ": Linie und Saum heben sich um mehr als 40 Helligkeitsstufen ab (" + std::to_string(hebt2) + " Pixel entlang einer Zeile)");
					}
					// Gelb (hell) auf Weiß: ein kräftiges dunkles Band rahmt die Linie ein; auf Schwarz bleiben Kern und heller Saum deutlich hell
					{
						const uint32_t GELB = 0xFFFF00;
						const double grundW = helligkeitBgra(0xFFFFFFFFu);
						auto dunkelZaehlen = [&](const std::vector<uint32_t>& bild, int px, int py, bool waag, int seite) { // Pixel, die >100 dunkler sind als Weiß, in 20 Pixeln ab der Linie
							int n = 0; for (int t = 0; t <= 20; t++) { const int x = waag ? px + seite * t : px, y = waag ? py : py + seite * t; n += (grundW - helligkeitBgra(bild[size_t(y) * B + x])) > 100.0; } return n; };
						auto hellZaehlen = [&](const std::vector<uint32_t>& bild, int px, int py, bool waag, int seite) { // Pixel, die >100 hell sind (Grund Schwarz)
							int n = 0; for (int t = 0; t <= 20; t++) { const int x = waag ? px + seite * t : px, y = waag ? py : py + seite * t; n += helligkeitBgra(bild[size_t(y) * B + x]) > 100.0; } return n; };
						for (int art = 1; art <= 2; art++) {
							const bool kreisArt = art == 1;
							// Kreis: waagrechte Zeile rechts vom Zeigerpunkt, vom Ringkern nach innen und nach außen; Kreuz: senkrecht durch die waagrechte Linie bei x = Zeiger + 60
							const int px = kreisArt ? xx0 + int(zlRadius(2)) : xx0 + 60, py = yy0;
							const bool waag = kreisArt;
							grundAnlegen(0xFFFFFFFFu);
							lm_setzeZeigerLokator(art, GELB, 2, 100, 0);
							const auto gw = zlauf(0, kreisArt ? L"zeiger-lokator-gelb-weiss" : L"zeiger-lokator-kreuz-gelb-weiss");
							const int innen = dunkelZaehlen(gw, px, py, waag, -1), aussen = dunkelZaehlen(gw, px, py, waag, 1);
							const std::string name = kreisArt ? "Kreis" : "Kreuz";
							pruefe(innen >= 5 && aussen >= 5, "Zeiger-Lokator " + name + " Gelb auf Weiß: auf beiden Seiten der gelben Linie ein dunkles Band (mindestens 5 Pixel je Seite, mehr als 100 Stufen dunkler als der Grund; innen " + std::to_string(innen) + ", außen " + std::to_string(aussen) + ")");
							mTestZLokAlt = true; const auto gwAlt = zlauf(0, nullptr); mTestZLokAlt = false;
							const int innenAlt = dunkelZaehlen(gwAlt, px, py, waag, -1), aussenAlt = dunkelZaehlen(gwAlt, px, py, waag, 1);
							pruefe(innenAlt < 5 && aussenAlt < 5 && gwAlt != gw, "Gegenprobe Zeiger-Lokator " + name + ": mit den alten Maßen (dunkler Saum 1,5 Pixel) gibt es auf Weiß kein solches Band (innen " + std::to_string(innenAlt) + ", außen " + std::to_string(aussenAlt) + ")");
							grundAnlegen(0xFF000000u);
							lm_setzeZeigerLokator(art, GELB, 2, 100, 0);
							const auto gs = zlauf(0, nullptr);
							const int hellR = hellZaehlen(gs, waag ? px - 12 : px, waag ? py : py - 12, waag, 1), hellL = hellZaehlen(gs, waag ? px + 12 : px, waag ? py : py + 12, waag, -1);
							pruefe(hellR >= 5 && hellL >= 5, "Zeiger-Lokator " + name + " Gelb auf Schwarz: Kern und heller Saum heben sich weiter um mehr als 100 Stufen ab (" + std::to_string(hellR) + " und " + std::to_string(hellL) + " Pixel in der Messzeile)");
						}
						// kein weißer Hof auf hellem Grund: auf Weiß und Hellgrau wird kein Pixel heller als der Grund (rote Linie, ganzes Bild)
						for (int art = 1; art <= 2; art++) for (uint32_t grund : { 0xFFFFFFFFu, 0xFFD0D0D0u }) {
							const std::string was = std::string(art == 1 ? "Kreis" : "Kreuz") + " auf " + (grund == 0xFFFFFFFFu ? "Weiß" : "Hellgrau");
							grundAnlegen(grund);
							auto heller = [&](const std::vector<uint32_t>& bild) { size_t n = 0; const double g0 = helligkeitBgra(grund); for (const uint32_t p : bild) n += helligkeitBgra(p) > g0 + 1.0; return n; };
							lm_setzeZeigerLokator(art, ROT, 2, 100, 0); const auto neu = zlauf(0, nullptr);
							mTestZLokAlt = true; const auto alt = zlauf(0, nullptr); mTestZLokAlt = false;
							lm_setzeZeigerLokator(0, ROT, 2, 100, 0); const auto leer = zlauf(0, nullptr);
							const size_t hn = heller(neu), ha = heller(alt);
							pruefe(hn == 0 && neu != leer, "Zeiger-Lokator " + was + ": kein weißer Hof - kein Pixel heller als der Grund (" + std::to_string(hn) + " Pixel), die Linie ist aber gezeichnet");
							if (grund != 0xFFFFFFFFu) pruefe(ha > 100, "Gegenprobe Zeiger-Lokator " + was + ": mit dem alten Stand gibt es einen hellen Hof (" + std::to_string(ha) + " Pixel heller als der Grund)");
						}
						lm_setzeZeigerLokator(1, ROT, 2, 100, 0);
					}
					// Gegenprobe: liegt die Linie auf einem Grund in der Farbe des Kerns, sieht man den Kern nicht, die Säume aber schon
					grundAnlegen(0xFFFF0000u);
					lm_setzeZeigerLokator(0, ROT, 2, 100, 0); const auto rotLeer = zlauf(0, nullptr); lm_setzeZeigerLokator(1, ROT, 2, 100, 0); const auto rotMit = zlauf(0, nullptr);
					size_t kernGleich = 0, saumAnders = 0;
					for (int dx = 0; dx <= 12; dx++) { const size_t i = size_t(yy0) * B + xx0 + R + dx; if (rotMit[i] == rotLeer[i]) kernGleich++; else saumAnders++; }
					pruefe(kernGleich >= 3 && saumAnders >= 2, "Gegenprobe Zeiger-Lokator: auf rotem Grund verschwindet der rote Kern (" + std::to_string(kernGleich) + " unveränderte Pixel), nur die Säume zeichnen den Ring (" + std::to_string(saumAnders) + " veränderte Pixel)");
				}
				// Filter färben die Linie nicht um
				grundAnlegen(0xFF808080u);
				{
					const int R = int(zlRadius(2));
					const auto f1 = zlauf(1, nullptr);
					pruefe((f1[size_t(yy0) * B + xx0 + R] & 0xFFFFFF) == ROT, "Zeiger-Lokator mit Filter invertiert: der Kern bleibt genau in der eingestellten Farbe");
				}
				// Größen: der Ring wird mit der Größe weiter außen
				{
					int aussen[4] = { 0, 0, 0, 0 };
					lm_setzeZeigerLokator(0, ROT, 2, 100, 0); const auto leer = zlauf(0, nullptr);
					for (int g = 1; g <= 3; g++) {
						lm_setzeZeigerLokator(1, ROT, g, 100, 0); const auto m = zlauf(0, nullptr);
						for (int dx = 0; dx < 200; dx++) if (m[size_t(yy0) * B + xx0 + dx] != leer[size_t(yy0) * B + xx0 + dx]) aussen[g] = dx;
					}
					pruefe(aussen[1] > 0 && aussen[1] < aussen[2] && aussen[2] < aussen[3] && aussen[1] >= int(zlRadius(1)) && aussen[3] <= int(zlRadius(3)) + 12,
						"Zeiger-Lokator Größe 1, 2, 3: der Ring liegt immer weiter außen (äußerster Rand " + std::to_string(aussen[1]) + ", " + std::to_string(aussen[2]) + ", " + std::to_string(aussen[3]) + " Pixel von der Zeigerspitze)");
					lm_setzeZeigerLokator(1, ROT, 3, 100, 0);
				}
				// Kreuz (Art 2) und Fadenkreuz (Art 3), Größe 2: Lücke um den Zeiger; das Kreuz geht bis an den Rand, das Fadenkreuz hört nach der Armlänge auf
				{
					lm_setzeZeigerLokator(0, ROT, 2, 100, 0); const auto leer = zlauf(0, nullptr);
					lm_setzeZeigerLokator(2, ROT, 2, 100, 0); const auto kreuz = zlauf(0, L"zeiger-lokator-kreuz");
					lm_setzeZeigerLokator(3, ROT, 2, 100, 0); const auto faden = zlauf(0, L"zeiger-lokator-fadenkreuz");
					auto anders = [&](const std::vector<uint32_t>& m, int x, int y) { return m[size_t(y) * B + x] != leer[size_t(y) * B + x]; };
					const int arm = int(zlArm(2)), luecke = int(zlLuecke(2));
					pruefe(anders(kreuz, 0, yy0) && anders(kreuz, B - 1, yy0) && anders(kreuz, xx0, 0) && anders(kreuz, xx0, H - 1) && anders(kreuz, xx0 + 150, yy0) && anders(kreuz, xx0, yy0 - 100),
						"Zeiger-Lokator Kreuz: waagrechte und senkrechte Linie laufen über die ganze Ausgabe bis an alle vier Ränder");
					{ int kern = 0; for (int y = yy0 - 10; y <= yy0 + 10; y++) kern += (kreuz[size_t(y) * B + xx0 + 60] & 0xFFFFFF) == ROT;
					pruefe(kern == int(zlBreite(2)), "Zeiger-Lokator Kreuz Größe 2: die Linie hat einen Kern von " + std::to_string(int(zlBreite(2))) + " Pixeln (gemessen " + std::to_string(kern) + ")"); }
					pruefe(!anders(kreuz, xx0, yy0) &&!anders(kreuz, xx0 + 5, yy0) && !anders(kreuz, xx0 - 5, yy0) && !anders(kreuz, xx0, yy0 + 5) && !anders(kreuz, xx0 + 60, yy0 + 60) && !anders(kreuz, xx0 - 60, yy0 - 40),
						"Zeiger-Lokator Kreuz: Lücke um die Zeigerspitze (Lücke " + std::to_string(luecke) + " Pixel) und nichts abseits der beiden Linien");
					pruefe(anders(faden, xx0 + luecke + 8, yy0) && anders(faden, xx0 - luecke - 8, yy0) && anders(faden, xx0, yy0 + luecke + 8) && anders(faden, xx0, yy0 - luecke - 8) && anders(faden, xx0 + arm - 5, yy0),
						"Zeiger-Lokator Fadenkreuz: vier Arme (rechts, links, unten, oben) bis zur Armlänge " + std::to_string(arm));
					pruefe(!anders(faden, xx0 + arm + 12, yy0) && !anders(faden, xx0 - arm - 12, yy0) && !anders(faden, xx0 + 5, yy0) && !anders(faden, xx0, yy0) && !anders(faden, xx0, yy0 - arm - 12),
						"Zeiger-Lokator Fadenkreuz: kurz - hinter den Armen (" + std::to_string(arm) + " Pixel) und in der Lücke nichts");
					pruefe(anders(kreuz, xx0 + arm + 12, yy0) && kreuz != faden && kreuz != kreis, "Gegenprobe: dasselbe Pixel hinter dem Arm ist beim Kreuz gezeichnet - Kreuz, Fadenkreuz und Kreis sind verschiedene Bilder");
				}
				// Deckkraft und Ein-/Ausblenden (auf Schwarz mit weißer Linie: Kern = Deckkraft * 255)
				{
					grundAnlegen(0xFF000000u);
					const int R = int(zlRadius(2)); const size_t i = size_t(yy0) * B + xx0 + R;
					lm_setzeZeigerLokator(1, 0xFFFFFF, 2, 50, 0); const auto halb = zlauf(0, nullptr);
					lm_setzeZeigerLokator(1, 0xFFFFFF, 2, 100, 0); const auto voll = zlauf(0, nullptr);
					lm_setzeZeigerLokator(0, 0xFFFFFF, 2, 100, 0); const auto leer = zlauf(0, nullptr);
					lm_setzeZeigerLokator(1, 0xFFFFFF, 2, 100, 0);
					mZlokSicht = 0.0f; const auto weg = zlauf(0, nullptr);
					mZlokSicht = 0.5f; const auto blass = zlauf(0, nullptr);
					mZlokSicht = 1.0f;
					pruefe(kanal(halb[i], 1) >= 124 && kanal(halb[i], 1) <= 131 && kanal(voll[i], 1) >= 253, "Zeiger-Lokator Deckkraft: 50 % ergibt auf Schwarz etwa 128 (" + std::to_string(kanal(halb[i], 1)) + "), 100 % ergibt 255 (" + std::to_string(kanal(voll[i], 1)) + ")");
					pruefe(weg == leer && kanal(blass[i], 1) >= 124 && kanal(blass[i], 1) <= 131 && voll != leer,
						"Zeiger-Lokator Ausblenden: Sichtbarkeit 0 = Bild ohne Lokator, 0,5 = halbe Deckkraft (" + std::to_string(kanal(blass[i], 1)) + "), 1 = voll; Gegenprobe: voll unterscheidet sich vom leeren Bild");
				}
				lm_setzeZeigerLokator(0, ROT, 2, 100, 0); mZlokSicht = 1.0f;
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data()); mFotoGueltig = false;
				pruefe(zlauf(0, nullptr) == lauf(ox, oy, z, 0, 0, 0, mz, nullptr), "Zeiger-Lokator aus: Bild wieder wie ohne");
			}

			// --- Wort-Marke (Mitlesen) ---
			{
				neutral();
				const uint32_t WC = 0x00FF80;
				const int wl = int(ox) + 10, wo = int(oy) + 10, wr = wl + 20, wu = wo + 10;   // Desktop-Rechteck; bei Zoom 4 in der Ausgabe x 40..120, y 40..80
				auto anzFarbe = [&](const std::vector<uint32_t>& b, uint32_t f) { size_t n = 0; for (uint32_t p : b) n += (p & 0xFFFFFF) == f; return n; };
				auto formFehler = [&](const std::vector<uint32_t>& mit, const std::vector<uint32_t>& basis, auto soll, uint32_t f) {
					size_t fe = 0;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) { const size_t i = size_t(yy) * B + xx; fe += soll(xx, yy) ? (mit[i] & 0xFFFFFF) != f : mit[i] != basis[i]; }
					return fe;
				};
				const auto basis = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				pruefe(anzFarbe(basis, WC) == 0, "Gegenprobe Wort-Marke: ohne Wort-Marke enthält das Bild die Markenfarbe nirgends");
				lm_setzeWortMarke(wl, wo, wr, wu);   // Ausgabe bei Zoom 4: x 40..120, y 40..80 (wl.. so gewählt)
				lm_setzeWortMarkenAussehen(1, WC, 100);
				const auto block = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"wort-marke-block");
				pruefe(formFehler(block, basis, [](int x, int y) { return x >= 40 && x < 120 && y >= 40 && y < 80; }, WC) == 0 && anzFarbe(block, WC) == 80 * 40,
					"Wort-Marke Block (Deckkraft 100): genau das Rechteck 80 x 40 in der Farbe, sonst nichts verändert (" + std::to_string(anzFarbe(block, WC)) + " Pixel)");
				pruefe(formFehler(block, basis, [](int x, int y) { return x >= 41 && x < 121 && y >= 40 && y < 80; }, WC) > 0, "Gegenprobe Block: ein um 1 verschobenes Soll-Rechteck passt NICHT");
				{ // halbdurchsichtig: Text unter dem Block bleibt zu sehen (Mischung aus Bild und Farbe)
					lm_setzeWortMarkenAussehen(1, WC, 50);
					const auto halb = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					size_t ok = 0, n = 0;
					for (int yy = 40; yy < 80; yy++) for (int xx = 40; xx < 120; xx++) {
						const size_t i = size_t(yy) * B + xx; n++; bool gut = true;
						const int c[3] = { int(WC & 0xFF), int((WC >> 8) & 0xFF), int((WC >> 16) & 0xFF) };
						for (int k = 0; k < 3; k++) gut &= abs(kanal(halb[i], k) - (kanal(basis[i], k) + c[k]) / 2) <= 3;
						ok += gut;
					}
					pruefe(ok == n && halb != block, "Wort-Marke Block mit Deckkraft 50: jedes Pixel ist die Mitte aus Bild und Farbe (" + std::to_string(ok) + " von " + std::to_string(n) + "); Gegenprobe: anders als bei 100");
				}
				lm_setzeWortMarkenAussehen(2, WC, 100);
				const auto strich = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"wort-marke-unterstrich");
				pruefe(formFehler(strich, basis, [](int x, int y) { return x >= 40 && x < 120 && y >= 80 && y < 83; }, WC) == 0 && anzFarbe(strich, WC) == 80 * 3,
					"Wort-Marke Unterstrich: 3 Pixel hoch direkt unter dem Rechteck, Rechteck selbst unverändert (" + std::to_string(anzFarbe(strich, WC)) + " Pixel)");
				lm_setzeWortMarkenAussehen(3, WC, 100);
				const auto rahmen = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"wort-marke-rahmen");
				pruefe(formFehler(rahmen, basis, [](int x, int y) { return (x >= 37 && x < 123 && y >= 37 && y < 83) && !(x >= 40 && x < 120 && y >= 40 && y < 80); }, WC) == 0 && anzFarbe(rahmen, WC) == 86 * 46 - 80 * 40,
					"Wort-Marke Rahmen: 3 Pixel dick außen um das Rechteck, Inneres und Umgebung unverändert (" + std::to_string(anzFarbe(rahmen, WC)) + " Pixel)");
				{ // Filter färben nicht um; Mauszeiger liegt darüber
					lm_setzeWortMarkenAussehen(1, WC, 100);
					lm_setzeWortMarke(0, 0, 0, 0); const auto basisI = lauf(ox, oy, z, 1, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarke(wl, wo, wr, wu); const auto blockI = lauf(ox, oy, z, 1, 0, 0, keineMaus, nullptr);
					pruefe(formFehler(blockI, basisI, [](int x, int y) { return x >= 40 && x < 120 && y >= 40 && y < 80; }, WC) == 0, "Wort-Marke mit Filter invertiert: bleibt genau in der eingestellten Farbe, Rest wie der gefilterte Bildschirm");
				}
				{ // Bildschirm-Ursprung (1000, 500): relativ zum Bildschirm umgerechnet; andere Bildschirme zeichnen sie nicht
					const RECT alt = mBildschirm;
					mBildschirm = { 1000, 500, 1000 + B, 500 + H };
					lm_setzeWortMarke(wl + 1000, wo + 500, wr + 1000, wu + 500);
					const auto versetzt = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarke(wl, wo, wr, wu);
					const auto falsch = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					mBildschirm = alt;
					pruefe(versetzt == block, "Wort-Marke bei Bildschirm-Ursprung (1000, 500): wird relativ zum Bildschirm umgerechnet, pixelgleich");
					pruefe(falsch == basis, "Gegenprobe: liegt die Wort-Marke auf einem anderen Bildschirm, wird sie hier nicht gezeichnet");
				}
				{ // Ansicht verschoben und gezoomt: das Rechteck wandert mit
					const auto z2 = lauf(ox, oy, 2, 0, 0, 0, keineMaus, nullptr);   // Zoom 2: Rechteck (110,70)-(130,80) -> (20,20)-(60,40)
					pruefe(anzFarbe(z2, WC) == 40 * 20, "Wort-Marke bei Zoom 2: Rechteck 40 x 20 Pixel (" + std::to_string(anzFarbe(z2, WC)) + ")");
				}
				{ // nichts zeichnen
					lm_setzeWortMarkenAussehen(0, WC, 100); const auto a0 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarkenAussehen(7, WC, 100); const auto a7 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarkenAussehen(1, WC, 0); const auto d0 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarkenAussehen(1, WC, 100);
					lm_setzeWortMarke(wl, wo, wl, wu); const auto leerB = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarke(wl, wu, wr, wu); const auto leerH = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarke(3000, 3000, 3020, 3020); const auto draussen = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeWortMarke(0, 0, 0, 0); const auto keine = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(a0 == basis && a7 == basis && d0 == basis && leerB == basis && leerH == basis && draussen == basis && keine == basis,
						"Wort-Marke: Art 0, unbekannte Art, Deckkraft 0, leeres Rechteck, außerhalb des Ausschnitts und (0,0,0,0) zeichnen nichts");
					lm_setzeWortMarke(wl, wo, wr, wu);
					pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == block, "Gegenprobe: mit gültigem Rechteck und Art 1, Deckkraft 100 ist der Block wieder da");
				}
				neutral();
				pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == basis, "Nach dem Zurücksetzen der Wort-Marke ist das Bild wieder pixelgleich zum Ausgangsbild");
			}

			// --- Einfrieransichten (Welle 2A) ---
			{
				neutral();
				const uint32_t RC = 0xFF00FF;
				lm_setzeEinfrierAussehen(RC, 2);
				const int ql = 10, qo = 12, qw = 40, qh = 30, zf = 6, S = 3;   // Quelle 40 x 30 im Textbereich, Kasten mit Zoom 6
				const auto basis = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				auto setze = [&](int nr, int an, int l, int o, int r, int u, int px0, int py0, int px1, int py1, int stand) {
					return lm_setzeEinfrierAnsicht(nr, an, l, o, r, u, float(px0) / float(B), float(py0) / float(H), float(px1) / float(B), float(py1) / float(H), stand);
				};
				// Anzahl der Quellpixel (je zf x zf Block, ohne das Nummern-Schild oben links), die im Kasten (Inhalt ab cl/co) stimmen; dx/dy = Versatz der Gegenprobe
				auto blockOk = [&](const std::vector<uint32_t>& bild, const std::vector<uint32_t>& qu, int cl, int co, int sl, int so, int dx, int dy, bool inv) {
					size_t ok = 0;
					for (int j = 0; j < qh; j++) for (int i = 0; i < qw; i++) {
						if (i * zf < 5 * S && j * zf < 7 * S) continue;
						const uint32_t soll = qu[size_t(so + j + dy) * B + sl + i + dx]; bool gut = true;
						for (int y = 0; y < zf && gut; y++) for (int x = 0; x < zf; x++) {
							const uint32_t ist = bild[size_t(co + j * zf + y) * B + cl + i * zf + x];
							for (int k = 0; k < 3; k++) gut &= abs(kanal(ist, k) - (inv ? 255 - kanal(soll, k) : kanal(soll, k))) <= 1;
						}
						ok += gut;
					}
					return ok;
				};
				size_t alle = 0; for (int j = 0; j < qh; j++) for (int i = 0; i < qw; i++) if (!(i * zf < 5 * S && j * zf < 7 * S)) alle++;
				auto auser = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int l, int o, int r, int u) {   // Pixel AUSSERHALB des Rechtecks, die sich unterscheiden
					size_t n = 0; for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) if (!(x >= l && x < r && y >= o && y < u)) n += a[size_t(y) * B + x] != b[size_t(y) * B + x];
					return n;
				};
				auto pix = [&](const std::vector<uint32_t>& b, int x, int y) { return b[size_t(y) * B + x] & 0xFFFFFF; };
				auto regionGleich = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int l, int o, int r, int u) {
					for (int y = o; y < u; y++) for (int x = l; x < r; x++) if (a[size_t(y) * B + x] != b[size_t(y) * B + x]) return false;
					return true;
				};
				// Kasten A: ganzer Kasten (400,60)-(644,244), Rahmen 2, Inhalt (402,62)-(642,242)
				pruefe(setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0) == 1, "Einfrieransicht: lm_setzeEinfrierAnsicht nimmt eine gültige Quelle und ein gültiges Ziel an (Rückgabe 1)");
				const auto a = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-live");
				const size_t okA = blockOk(a, quelle, 402, 62, ql, qo, 0, 0, false);
				pruefe(okA == alle, "Einfrieransicht live: der Kasten zeigt die Quelle (10,12)-(50,42) in richtiger Größe (Zoom 6) und Lage - jedes Quellpixel ein genauer 6 x 6 Block (" + std::to_string(okA) + " von " + std::to_string(alle) + ")");
				pruefe(blockOk(a, quelle, 402, 62, ql, qo, 1, 0, false) + 30 < alle && blockOk(a, quelle, 402, 62, ql, qo, 0, 1, false) + 30 < alle,
					"Gegenprobe: um ein Quellpixel nach rechts bzw. unten verschoben passt der Inhalt NICHT (" + std::to_string(blockOk(a, quelle, 402, 62, ql, qo, 1, 0, false)) + " bzw. " + std::to_string(blockOk(a, quelle, 402, 62, ql, qo, 0, 1, false)) + " von " + std::to_string(alle) + ")");
				pruefe(auser(a, basis, 400, 60, 644, 244) == 0 && a != basis, "Einfrieransicht: außerhalb des Kastens ist das Bild unverändert (pixelgleich), im Kasten nicht");
				{
					bool rahmen = true;
					const int pts[][2] = { { 400, 60 }, { 643, 243 }, { 400, 243 }, { 643, 60 }, { 400, 150 }, { 401, 150 }, { 642, 150 }, { 643, 150 }, { 500, 60 }, { 500, 61 }, { 500, 242 }, { 500, 243 } };
					for (auto& p : pts) rahmen &= pix(a, p[0], p[1]) == RC;
					pruefe(rahmen, "Einfrieransicht: Rahmen von 2 Pixeln in der Rahmenfarbe rundherum (12 Messpunkte an Rändern und Ecken)");
					pruefe(pix(a, 402, 150) != RC && pix(a, 641, 150) != RC && pix(a, 500, 62) != RC && pix(a, 500, 241) != RC && pix(a, 399, 150) == pix(basis, 399, 150) && pix(a, 644, 150) == pix(basis, 644, 150),
						"Gegenprobe Rahmen: er ist genau 2 Pixel dick (das dritte Pixel ist Inhalt) und liegt nicht außerhalb des Kastens");
				}
				{ // Nummer: Schild 15 x 21 oben links im Kasten (Rahmenfarbe + weiße Punkte der Ziffer), je Ziffer die richtige Punktzahl
					const int bits[4] = { 8, 11, 11, 9 }; size_t weiss[4] = {}, rcSchild4 = 0; bool schildOk = true;
					for (int nr = 0; nr < 4; nr++) {
						for (int i = 0; i < 4; i++) setze(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
						setze(nr, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0);
						const auto n = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
						for (int y = 62; y < 62 + 21; y++) for (int x = 402; x < 402 + 15; x++) { const uint32_t c = pix(n, x, y); schildOk &= c == RC || c == 0xFFFFFF; weiss[nr] += c == 0xFFFFFF; }
						const bool gleichWieA = nr == 0 ? true : n != a;
						schildOk &= gleichWieA;
						if (nr == 3) for (int y = 62; y < 62 + 21; y++) for (int x = 402; x < 402 + 15; x++) rcSchild4 += pix(n, x, y) == RC;
					}
					pruefe(schildOk && weiss[0] == size_t(bits[0] * 9) && weiss[1] == size_t(bits[1] * 9) && weiss[2] == size_t(bits[2] * 9) && weiss[3] == size_t(bits[3] * 9),
						"Einfrieransicht: kleine Nummer 1 bis 4 oben links (Schild aus Rahmenfarbe und weißen Punkten): " + std::to_string(weiss[0]) + ", " + std::to_string(weiss[1]) + ", " + std::to_string(weiss[2]) + ", " + std::to_string(weiss[3]) + " weiße Pixel (soll 72, 99, 99, 81)");
					pruefe(weiss[0] != weiss[1] && weiss[3] != weiss[1], "Gegenprobe Nummer: Ziffer 1, 2 und 4 sehen verschieden aus");
					{ // ohne Nummer (Bit 2, für die Kontextansicht): im Schild nur dunkle Füllung bzw. Inhalt, kein weißer Punkt; Gegenprobe: dasselbe mit Nummer hat Punkte
						for (int i = 0; i < 4; i++) setze(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
						setze(3, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 2);
						const auto o = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-ohne-nummer");
						size_t w = 0; for (int y = 62; y < 62 + 21; y++) for (int x = 402; x < 402 + 15; x++) w += pix(o, x, y) == RC;   // das Schild hat die Rahmenfarbe als Grund
						int stO = -1; lm_holeEinfrierAnsicht(3, nullptr, nullptr, nullptr, &stO, nullptr, nullptr);
						pruefe(w == 0 && rcSchild4 > 0 && stO == 2, "Einfrieransicht ohne Nummer (Bit 2): kein Schild oben links (" + std::to_string(w) + " Schild-Pixel, mit Nummer " + std::to_string(rcSchild4) + "), lm_holeEinfrierAnsicht meldet 2");
					}
					for (int i = 0; i < 4; i++) setze(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				}
				// Kasten breiter als die Quelle: Seitenverhältnis bleibt, der Rest ist die dunkle Rahmenfarbe
				setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 704, 244, 0);
				const auto b = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-breit");
				pruefe(blockOk(b, quelle, 432, 62, ql, qo, 0, 0, false) == alle, "Einfrieransicht in einem breiteren Kasten: Seitenverhältnis bleibt, der Inhalt sitzt mittig (ab x = 432) und ist weiter pixelgenau");
				{
					const int mx = 415, my = 150;
					pruefe(abs(kanal(b[size_t(my) * B + mx], 0) - 51) <= 2 && kanal(b[size_t(my) * B + mx], 1) <= 2 && abs(kanal(b[size_t(my) * B + mx], 2) - 51) <= 2 && pix(b, 400, 150) == RC,
						"Einfrieransicht: der Rest neben dem Inhalt ist die dunkle Rahmenfarbe (" + std::to_string(kanal(b[size_t(my) * B + mx], 0)) + "," + std::to_string(kanal(b[size_t(my) * B + mx], 1)) + "," + std::to_string(kanal(b[size_t(my) * B + mx], 2)) + "), der Rahmen die helle");
				}
				setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0);   // zurück auf Kasten A
				// Standbild gegen live: die Quelle ändert sich
				{
					std::vector<uint32_t> q2 = quelle;
					for (int yy = qo - 4; yy < qo + qh + 4; yy++) for (int xx = ql - 4; xx < ql + qw + 4; xx++) q2[size_t(yy) * B + xx] = (((xx / 3) + (yy / 2)) & 1) ? 0xFFE61414u : 0xFFFADC00u;   // Rot und Gelb im Wechsel (kein Grau im Mittel: 'Säume entfernen' lässt es in Ruhe)
					auto quelleWechseln = [&](const std::vector<uint32_t>& q) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q.data()); mFotoGueltig = false; };
					setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 1);   // Standbild von der heutigen Quelle
					const auto s1 = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-standbild");
					pruefe(blockOk(s1, quelle, 402, 62, ql, qo, 0, 0, false) == alle, "Einfrieransicht als Standbild: zeigt zunächst genau die Quelle (" + std::to_string(blockOk(s1, quelle, 402, 62, ql, qo, 0, 0, false)) + " von " + std::to_string(alle) + ")");
					quelleWechseln(q2);
					const auto s2 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(regionGleich(s2, s1, 400, 60, 644, 244), "Standbild: ändert sich der Bildschirm in der Quelle, bleibt der Kasten pixelgleich (eingefroren)");
					pruefe(!regionGleich(s2, s1, 0, 0, 400, 600), "Gegenprobe: die Lupe selbst (Rest des Bildes) zeigt die geänderte Quelle - nur der Kasten ist eingefroren");
					setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 1);   // dieselben Werte noch einmal: kein neues Einfrieren
					const auto s3 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(regionGleich(s3, s1, 400, 60, 644, 244), "Standbild: derselbe Aufruf noch einmal nimmt die Quelle NICHT neu auf");
					setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0);   // live
					const auto l1 = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-live-geaendert");
					pruefe(blockOk(l1, q2, 402, 62, ql, qo, 0, 0, false) == alle && !regionGleich(l1, s1, 400, 60, 644, 244),
						"Einfrieransicht live: folgt der geänderten Quelle (" + std::to_string(blockOk(l1, q2, 402, 62, ql, qo, 0, 0, false)) + " von " + std::to_string(alle) + " Pixeln stimmen), anders als das Standbild");
					setze(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
					setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 1);   // aus, dann wieder an: neues Standbild von der heutigen Quelle
					const auto s4 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(blockOk(s4, q2, 402, 62, ql, qo, 0, 0, false) == alle, "Standbild nach aus und wieder an: neue Aufnahme der heutigen Quelle");
					// Filter wirkt auch im Standbild (invertiert); smarte Invertierung wird dort zur einfachen Invertierung
					const auto si = lauf(ox, oy, z, 1, 0, 0, keineMaus, nullptr);
					const auto s5 = lauf(ox, oy, z, 4, 0, 0, keineMaus, nullptr);
					pruefe(blockOk(si, q2, 402, 62, ql, qo, 0, 0, true) == alle && blockOk(si, q2, 402, 62, ql, qo, 0, 0, false) < alle / 4,
						"Standbild mit Filter invertiert: die Kopie wird wie die Lupe gefärbt (" + std::to_string(blockOk(si, q2, 402, 62, ql, qo, 0, 0, true)) + " von " + std::to_string(alle) + "), Gegenprobe: ohne Invertieren passt sie kaum");
					pruefe(blockOk(s5, q2, 402, 62, ql, qo, 0, 0, true) == alle, "Standbild mit smarter Invertierung: fällt auf einfaches Invertieren zurück (die Masken der smarten Invertierung gelten für den ganzen Bildschirm)");
					setze(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
					quelleWechseln(quelle);
				}
				// Filter, Glättung im Kasten (live)
				setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0);
				{
					const auto inv = lauf(ox, oy, z, 1, 0, 0, keineMaus, L"einfrieransicht-invertiert");
					pruefe(blockOk(inv, quelle, 402, 62, ql, qo, 0, 0, true) == alle && blockOk(inv, quelle, 402, 62, ql, qo, 0, 0, false) < alle / 4,
						"Einfrieransicht mit Filter invertiert: der Kasten wird wie die Lupe gefärbt (" + std::to_string(blockOk(inv, quelle, 402, 62, ql, qo, 0, 0, true)) + " von " + std::to_string(alle) + "); Gegenprobe: ohne Invertieren passt er nicht");
					pruefe(pix(inv, 400, 150) == RC && pix(inv, 500, 60) == RC, "Einfrieransicht mit Filter invertiert: der Rahmen behält seine Farbe (Filter färben ihn nicht um)");
					const auto bik = lauf(ox, oy, z, 0, 2, 0, keineMaus, L"einfrieransicht-bikubisch");
					const auto ks = lauf(ox, oy, z, 0, 3, 0, keineMaus, nullptr);
					const bool weich = !regionGleich(bik, a, 402, 62, 642, 242);
					pruefe(weich && regionGleich(ks, bik, 400, 60, 644, 244),
						"Einfrieransicht folgt der Glättung der Lupe: bikubisch ist weich (anders als 'aus'); bei 'kantenscharf' zeichnet der Kasten bikubisch (pixelgleich zu bikubisch)");
					const auto hell = [&] { lm_setzeFarbanpassung(0.3f, 1, 1); const auto r = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr); lm_setzeFarbanpassung(0, 1, 1); return r; }();
					size_t heller = 0, ges = 0;
					for (int yy = 62; yy < 242; yy += 7) for (int xx = 402; xx < 642; xx += 7) { ges++; heller += kanal(hell[size_t(yy) * B + xx], 1) >= kanal(a[size_t(yy) * B + xx], 1) && kanal(hell[size_t(yy) * B + xx], 1) > 0; }
					pruefe(heller > ges * 3 / 4 && !regionGleich(hell, a, 402, 62, 642, 242), "Einfrieransicht folgt der Farbanpassung der Lupe (Helligkeit +0,3 macht den Kasten heller: " + std::to_string(heller) + " von " + std::to_string(ges) + " Messpunkten)");
				}
				// Ziel am Rand begrenzt
				{
					pruefe(setze(0, 1, ql, qo, ql + qw, qo + qh, 0, 0, 0, 0, 0) == 0, "Einfrieransicht: leeres Ziel wird abgelehnt (Rückgabe 0)");
					pruefe(lm_setzeEinfrierAnsicht(0, 1, ql, qo, ql + qw, qo + qh, 0.9f, 0.9f, 1.5f, 1.5f, 0) == 1, "Einfrieransicht: Ziel über den Rand hinaus wird angenommen und begrenzt");
					float ziel[4]; int an = 0, st = 0; int32_t qr[4];
					lm_holeEinfrierAnsicht(0, &an, qr, ziel, &st, nullptr, nullptr);
					pruefe(an == 1 && ziel[2] == 1.0f && ziel[3] == 1.0f && ziel[0] == 0.9f && qr[0] == ql && qr[2] == ql + qw && st == 0, "lm_holeEinfrierAnsicht liefert die gesetzten Werte (Ziel auf 1,0 begrenzt)");
					const auto r = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-rand");
					int kasten[4]; { std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < 4; i++) kasten[i] = gEinfrierGezeigt[0].kasten[i]; }
					pruefe(kasten[0] == 720 && kasten[1] == 540 && kasten[2] == 800 && kasten[3] == 600 && pix(r, 799, 599) == RC && pix(r, 720, 540) == RC && pix(r, 719, 570) == pix(basis, 719, 570) && auser(r, basis, 720, 540, 800, 600) == 0,
						"Einfrieransicht am Rand: der Kasten wird auf die Ausgabe begrenzt (720,540)-(800,600), nichts ragt hinaus, nichts außerhalb ändert sich");
					lm_setzeEinfrierAnsicht(0, 1, ql, qo, ql + qw, qo + qh, -0.2f, -0.2f, 0.1f, 0.1f, 0);
					const auto r2 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(pix(r2, 0, 0) == RC && pix(r2, 79, 59) == RC && pix(r2, 80, 59) == pix(basis, 80, 59) && auser(r2, basis, 0, 0, 80, 60) == 0, "Einfrieransicht am linken oberen Rand: Ziel mit negativen Werten wird auf (0,0)-(80,60) begrenzt");
				}
				// Vier Kästen gleichzeitig
				{
					struct K { int sl, so, kl, ko; };
					const K k4[4] = { { 200, 12, 0, 0 }, { 10, 100, 556, 0 }, { 400, 250, 0, 416 }, { 100, 300, 556, 416 } };
					bool alleOk = true; int ok4[4] = {};
					for (int i = 0; i < 4; i++) alleOk &= setze(i, 1, k4[i].sl, k4[i].so, k4[i].sl + qw, k4[i].so + qh, k4[i].kl, k4[i].ko, k4[i].kl + 244, k4[i].ko + 184, 0) == 1;
					const auto v = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-vier");
					size_t summe = 0;
					for (int i = 0; i < 4; i++) { ok4[i] = int(blockOk(v, quelle, k4[i].kl + 2, k4[i].ko + 2, k4[i].sl, k4[i].so, 0, 0, false)); summe += size_t(ok4[i]); }
					pruefe(alleOk && summe == 4 * alle, "Vier Einfrieransichten gleichzeitig: jeder Kasten zeigt seine eigene Quelle pixelgenau (" + std::to_string(ok4[0]) + ", " + std::to_string(ok4[1]) + ", " + std::to_string(ok4[2]) + ", " + std::to_string(ok4[3]) + " von je " + std::to_string(alle) + ")");
					int gezeigt = 0; { std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < 4; i++) gezeigt += gEinfrierGezeigt[i].gezeigt; }
					pruefe(gezeigt == 4 && lm_setzeEinfrierAnsicht(4, 1, 0, 0, 10, 10, 0, 0, 0.5f, 0.5f, 0) == 0 && lm_setzeEinfrierAnsicht(-1, 1, 0, 0, 10, 10, 0, 0, 0.5f, 0.5f, 0) == 0 && lm_holeEinfrierAnsicht(4, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr) == -1,
						"Höchstens vier Einfrieransichten: Nummer 0 bis 3 gelten, 4 und -1 werden abgelehnt");
					for (int i = 0; i < 4; i++) setze(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
					pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == basis, "Einfrieransichten aus (alle vier): das Bild ist wieder pixelgleich zum Ausgangsbild");
				}
				// Quelle außerhalb des Bildschirms oder zum Teil; anderer Bildschirm-Ursprung
				{
					setze(0, 1, 900, 100, 940, 130, 400, 60, 644, 244, 0);
					pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == basis, "Einfrieransicht mit Quelle ganz außerhalb des Bildschirms: nichts wird gezeichnet");
					setze(0, 1, 780, 100, 820, 130, 400, 60, 644, 244, 0);
					const auto t = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					float zm = 0; { std::lock_guard<std::mutex> g(gEinfrierSperre); zm = gEinfrierGezeigt[0].zoom; }
					pruefe(t != basis && zm > 5.99f && zm < 6.01f, "Gegenprobe: ragt die Quelle nur zum Teil über den Rand, zeigt der Kasten den sichtbaren Teil (Zoom " + txt(zm) + ")");
					const RECT alt = mBildschirm;
					mBildschirm = { 1000, 500, 1000 + B, 500 + H };
					setze(0, 1, ql + 1000, qo + 500, ql + qw + 1000, qo + qh + 500, 400, 60, 644, 244, 0);
					const auto v = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					setze(0, 1, ql, qo, ql + qw, qo + qh, 400, 60, 644, 244, 0);
					const auto falsch = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);   // Quelle liegt auf diesem Bildschirm links oben außerhalb: wird nicht gezeichnet
					mBildschirm = alt;
					pruefe(v == a, "Einfrieransicht bei Bildschirm-Ursprung (1000, 500): die Quelle wird relativ zum Bildschirm umgerechnet, pixelgleich");
					pruefe(falsch == basis, "Gegenprobe: liegt die Quelle auf einem anderen Bildschirm, wird der Kasten hier nicht gezeichnet");
				}
				// Zeilenumbruch: eine breite, flache Quelle wird in Stücke geschnitten, die im Kasten untereinander stehen
				{
					const int sl = 10, so = 12, sw = 80, sh = 12, zfz = 6;   // Quelle 80 x 12; mit 2 Zeilen: Stücke 40 x 12, Zoom 6 im Kasten (400,60)-(644,244) (Inhalt 240 x 180, Rahmen 2)
					for (int i = 0; i < 4; i++) setze(i, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
					// Wie viele Quellpixel stimmen (je zf x zf Block, ohne das Nummern-Schild)? stuecke = Zahl der Stücke, tausch = Stücke vertauscht (Gegenprobe)
					auto zeilenOk = [&](const std::vector<uint32_t>& bild, int stuecke, int zf, int cl, int co, int ch, int tl, bool tausch) {
						const int pw = sw / stuecke; size_t ok = 0, ges = 0;
						for (int s = 0; s < stuecke; s++) for (int j = 0; j < sh; j++) for (int i = 0; i < pw; i++) {
							const int x0 = cl + i * zf, y0 = co + s * (ch + tl) + j * zf;
							if (x0 < 402 + 15 && y0 < 62 + 21 && x0 + zf > 402 && y0 + zf > 62) continue;   // unter dem Schild
							ges++;
							const uint32_t soll = quelle[size_t(so + j) * B + sl + (tausch ? stuecke - 1 - s : s) * pw + i]; bool gut = true;
							for (int y = 0; y < zf && gut; y++) for (int x = 0; x < zf; x++) {
								const uint32_t ist = bild[size_t(y0 + y) * B + x0 + x];
								for (int k = 0; k < 3; k++) gut &= abs(kanal(ist, k) - kanal(soll, k)) <= 1;
							}
							ok += gut;
						}
						return std::make_pair(ok, ges);
					};
					auto zeigtZoom = [&](int nr) { float zm = 0; std::lock_guard<std::mutex> g(gEinfrierSperre); zm = gEinfrierGezeigt[nr].zoom; return zm; };
					lm_setzeEinfrierZeilen(0, 1);
					setze(0, 1, sl, so, sl + sw, so + sh, 400, 60, 644, 244, 0);
					const auto z1 = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-zeilen1");
					const float zoom1 = zeigtZoom(0);
					const auto ok1 = zeilenOk(z1, 1, 3, 402, 134, 36, 0, false);
					pruefe(zoom1 > 2.99f && zoom1 < 3.01f && ok1.first == ok1.second && lm_holeEinfrierZeilen(0) == 1,
						"Zeilenumbruch, Gegenprobe 1 Zeile: die 80 Pixel breite Quelle steht in einer Zeile, nur 3-fach (Zoom " + txt(zoom1) + "), pixelgenau (" + std::to_string(ok1.first) + " von " + std::to_string(ok1.second) + ")");
					pruefe(lm_setzeEinfrierZeilen(0, 2) == 1 && lm_holeEinfrierZeilen(0) == 2, "Zeilenumbruch: lm_setzeEinfrierZeilen(0, 2) wird angenommen, lm_holeEinfrierZeilen meldet 2");
					const auto z2 = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-zeilen2");
					const float zoom2 = zeigtZoom(0);
					const auto ok2 = zeilenOk(z2, 2, zfz, 402, 79, 72, 2, false);
					pruefe(zoom2 > 5.99f && zoom2 < 6.01f && ok2.first == ok2.second && ok2.second > 700,
						"Zeilenumbruch mit 2 Zeilen: obere Hälfte zeigt die linke, untere die rechte Hälfte der Quelle, jetzt 6-fach statt 3-fach (Zoom " + txt(zoom2) + "), jedes Quellpixel ein genauer Block (" + std::to_string(ok2.first) + " von " + std::to_string(ok2.second) + ")");
					const auto vertauscht = zeilenOk(z2, 2, zfz, 402, 79, 72, 2, true);
					pruefe(vertauscht.first + 150 < vertauscht.second,
						"Gegenprobe Zeilenumbruch: mit vertauschten Stücken (rechts oben, links unten) passt der Inhalt nicht (" + std::to_string(vertauscht.first) + " von " + std::to_string(vertauscht.second) + ")");
					{
						bool linie = true, drumherum = true;
						for (int x : { 402, 450, 520, 641 }) {
							linie &= pix(z2, x, 79 + 72) == RC && pix(z2, x, 79 + 72 + 1) == RC;
							drumherum &= pix(z2, x, 79 + 72 - 1) != RC && pix(z2, x, 79 + 72 + 2) != RC;
						}
						pruefe(linie && drumherum, "Zeilenumbruch: zwischen den Stücken liegt eine 2 Pixel dicke Trennlinie in der Rahmenfarbe (Zeilen 151 und 152), die Zeilen darüber und darunter sind Inhalt");
						pruefe(pix(z2, 500, 225) != RC && kanal(z2[size_t(225) * B + 500], 1) <= 2 && pix(z2, 500, 78) != RC && kanal(z2[size_t(78) * B + 500], 1) <= 2 && kanal(z2[size_t(79) * B + 500], 0) + kanal(z2[size_t(79) * B + 500], 1) + kanal(z2[size_t(79) * B + 500], 2) > 0,
							"Zeilenumbruch: der Block der zwei Stücke sitzt mittig (ab Zeile 79, bis Zeile 225), darüber und darunter nur die dunkle Füllung");
					}
					pruefe(a != z2 && z1 != z2 && auser(z2, basis, 400, 60, 644, 244) == 0, "Zeilenumbruch: außerhalb des Kastens bleibt das Bild unverändert (pixelgleich)");
					// Standbild mit Zeilenumbruch
					setze(0, 1, sl, so, sl + sw, so + sh, 400, 60, 644, 244, 1);
					const auto zs = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-zeilen2-standbild");
					const auto oks = zeilenOk(zs, 2, zfz, 402, 79, 72, 2, false);
					pruefe(oks.first == oks.second && pix(zs, 500, 79 + 72) == RC, "Zeilenumbruch auch im Standbild: beide Stücke pixelgenau, Trennlinie da (" + std::to_string(oks.first) + " von " + std::to_string(oks.second) + ")");
					setze(0, 1, sl, so, sl + sw, so + sh, 400, 60, 644, 244, 0);
					// Überlappung der Zeilen: Quelle 80 breit, 2 Zeilen, 16 Pixel Überlappung -> Stücke 48 breit (0..47 und 32..79), 5-fach; ein bei x = 47/48 getrenntes Wort steht in Zeile 2 ganz
					{
						auto ueberlOk = [&](const std::vector<uint32_t>& bild, int ue, int zf, int cl, int co, int ch, int tl) {
							const int pw = (sw + ue) / 2, schritt = pw - ue; size_t ok = 0, ges = 0;
							for (int s = 0; s < 2; s++) for (int j = 0; j < sh; j++) for (int i = 0; i < pw; i++) {
								if (s == 1 && i == ue - 1) continue;   // hier liegt die Naht-Linie (2 Pixel in der Rahmenfarbe)
								const int x0 = cl + i * zf, y0 = co + s * (ch + tl) + j * zf;
								ges++;
								const uint32_t soll = quelle[size_t(so + j) * B + sl + s * schritt + i]; bool gut = true;
								for (int y = 0; y < zf && gut; y++) for (int x = 0; x < zf; x++) {
									const uint32_t ist = bild[size_t(y0 + y) * B + x0 + x];
									for (int k = 0; k < 3; k++) gut &= abs(kanal(ist, k) - kanal(soll, k)) <= 1;
								}
								ok += gut;
							}
							return std::make_pair(ok, ges);
						};
						lm_setzeEinfrierZeilen(0, 2);
						pruefe(lm_setzeEinfrierUeberlappung(0, 16) == 1 && lm_setzeEinfrierUeberlappung(4, 16) == 0, "Überlappung: lm_setzeEinfrierUeberlappung(0, 16) wird angenommen, Nummer 4 abgelehnt");
						const auto u2 = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-zeilen2-ueberlappung");
						const float zoomU = zeigtZoom(0);
						const auto oku = ueberlOk(u2, 16, 5, 402, 91, 60, 2);
						pruefe(zoomU > 4.99f && zoomU < 5.01f && oku.first == oku.second && oku.second > 1000,
							"Überlappung: Zeile 1 zeigt Quellspalten 0 bis 47, Zeile 2 die Spalten 32 bis 79, 5-fach statt 6-fach, jedes Quellpixel ein genauer Block (" + std::to_string(oku.first) + " von " + std::to_string(oku.second) + ", Zoom " + txt(zoomU) + ")");
						bool naht = true, keineNaht = true;
						for (int y : { 91 + 62 + 3, 91 + 62 + 30, 91 + 62 + 58 }) { naht &= pix(u2, 480, y) == RC && pix(u2, 481, y) == RC && pix(u2, 479, y) != RC && pix(u2, 482, y) != RC; }
						for (int y : { 91 + 3, 91 + 30, 91 + 58 }) keineNaht &= pix(u2, 480, y) != RC && pix(u2, 481, y) != RC;
						pruefe(naht && keineNaht, "Überlappung: in Zeile 2 markiert eine 2 Pixel dicke Linie in der Rahmenfarbe (Spalten 480 und 481) das Ende des wiederholten Stücks, in Zeile 1 gibt es sie nicht");
						const auto ohneU = ueberlOk(z2, 16, 5, 402, 91, 60, 2);
						pruefe(ohneU.first + 300 < ohneU.second, "Gegenprobe Überlappung: ohne sie (reines Halbieren, 6-fach) passt der Inhalt nicht zu den überlappenden Stücken (" + std::to_string(ohneU.first) + " von " + std::to_string(ohneU.second) + ")");
						lm_setzeEinfrierUeberlappung(0, 100000);
						const auto uGross = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"einfrieransicht-zeilen2-ueberlappung-gross");
						const float zoomG = zeigtZoom(0);
						pruefe(zoomG > 4.79f && zoomG < 4.81f, "Überlappung wird begrenzt (höchstens Quellbreite / (2 * Zeilen) = 20 Pixel -> Stücke 50 breit, 4,8-fach: Zoom " + txt(zoomG) + ")");
						lm_setzeEinfrierUeberlappung(0, 0);
						const EinfrierLage lu = einfrierLage(1, RECT{ sl, so, sl + sw, so + sh }, (const float[4]){ 400.0f / B, 60.0f / H, 644.0f / B, 244.0f / H }, RECT{ 0, 0, B, H }, B, H, B, H, 2, 2, 16);
						pruefe(lu.zeigen && lu.stueckB == 48.0f && lu.schritt == 32.0f && lu.ueberlPx == 80 && lu.zoom == 5.0f && lu.cu - lu.co == 122, "einfrierLage mit Überlappung 16: Stück 48 Quellpixel, Schritt 32, Naht 80 Ausgabe-Pixel, Zoom 5, Block 122 hoch");
						pruefe(einfrierUeberlGrenze(80, 2) == 20 && einfrierUeberlGrenze(80, 1) == 0 && einfrierUeberlGrenze(1500, 3) == 250, "Überlappung: Grenze Quellbreite / (2 * Zeilen), bei einer Zeile 0");
					}
					// Lage als reine Funktion und Grenzen
					{
						const float zK[4] = { 400.0f / B, 60.0f / H, 644.0f / B, 244.0f / H };
						const EinfrierLage l = einfrierLage(1, RECT{ sl, so, sl + sw, so + sh }, zK, RECT{ 0, 0, B, H }, B, H, B, H, 2, 2);
						pruefe(l.zeigen && l.zeilen == 2 && l.bandH == 72 && l.trenn == 2 && l.cl == 402 && l.cr == 642 && l.co == 79 && l.cu == 225 && l.zoom == 6.0f && l.stueckB == 40.0f,
							"einfrierLage mit 2 Zeilen: Block (402,79)-(642,225), Stück 40 Quellpixel breit, 72 Pixel hoch, Trennlinie 2, Zoom genau 6");
						const EinfrierLage l1 = einfrierLage(1, RECT{ sl, so, sl + sw, so + sh }, zK, RECT{ 0, 0, B, H }, B, H, B, H, 2, 1);
						const EinfrierLage lDicke = einfrierLage(1, RECT{ sl, so, sl + sw, so + sh }, zK, RECT{ 0, 0, B, H }, B, H, B, H, 2, 99);
						const float zWinzig[4] = { 0.5f, 0.5f, 0.58f, 0.5133333f };   // Inhalt ca. 60 x 4 Pixel: zwei Zeilen passen nicht -> eine
						const EinfrierLage lw = einfrierLage(1, RECT{ sl, so, sl + sw, so + sh }, zWinzig, RECT{ 0, 0, B, H }, B, H, B, H, 2, 2);
						pruefe(l1.zeilen == 1 && l1.zoom == 3.0f && lDicke.zeilen == 8 && lDicke.zoom < 20.0f && lw.zeilen == 1,
							"einfrierLage: 1 Zeile = wie bisher (Zoom 3), mehr als 8 Zeilen werden auf 8 begrenzt, passen die Stücke nicht in den Kasten, gilt 1 Zeile");
					}
					lm_setzeEinfrierZeilen(0, 99);
					lm_setzeEinfrierZeilen(1, 0);
					pruefe(lm_holeEinfrierZeilen(0) == 8 && lm_holeEinfrierZeilen(1) == 1 && lm_setzeEinfrierZeilen(4, 2) == 0 && lm_setzeEinfrierZeilen(-1, 2) == 0 && lm_holeEinfrierZeilen(4) == -1,
						"lm_setzeEinfrierZeilen begrenzt auf 1 bis 8; Nummer 4 und -1 werden abgelehnt (Rückgabe 0), lm_holeEinfrierZeilen meldet dort -1");
					// Die Einstellung bleibt beim Aus- und Einschalten bestehen
					lm_setzeEinfrierZeilen(0, 2);
					setze(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
					pruefe(lm_holeEinfrierZeilen(0) == 2, "Zeilenumbruch: die Einstellung bleibt, wenn die Einfrieransicht aus- und wieder eingeschaltet wird");
					lm_setzeEinfrierZeilen(0, 1);
					setze(0, 1, sl, so, sl + sw, so + sh, 400, 60, 644, 244, 0);
					pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == z1, "Zeilenumbruch zurück auf 1: das Bild ist wieder pixelgleich zu dem von vorher mit 1 Zeile");
					setze(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
				}
				// reine Funktionen: Lage, Änderungen im Leerlauf
				{
					const float zA[4] = { 0.5f, 0.1f, 0.805f, 244.0f / 600.0f };
					const EinfrierLage l = einfrierLage(1, RECT{ ql, qo, ql + qw, qo + qh }, zA, RECT{ 0, 0, B, H }, B, H, B, H, 2);
					pruefe(l.zeigen && l.kl == 400 && l.ko == 60 && l.kr == 644 && l.ku == 244 && l.cl == 402 && l.co == 62 && l.cr == 642 && l.cu == 242 && l.zoom == 6.0f,
						"einfrierLage: Kasten (400,60)-(644,244), Inhalt (402,62)-(642,242), Zoom genau 6");
					const EinfrierLage l2 = einfrierLage(1, RECT{ ql, qo, ql + qw, qo + qh }, zA, RECT{ 0, 0, B, H }, B, H, B / 2, H / 2, 2);
					pruefe(l2.zeigen && l2.kl == 200 && l2.kr == 322 && l2.zoom > 2.9f && l2.zoom < 3.1f, "einfrierLage: das Ziel ist ein Anteil der Ausgabe (halb so große Ausgabe = halber Kasten, Zoom 3)");
					const float klein[4] = { 0.5f, 0.5f, 0.505f, 0.505f };
					pruefe(!einfrierLage(0, RECT{ ql, qo, ql + qw, qo + qh }, zA, RECT{ 0, 0, B, H }, B, H, B, H, 2).zeigen && !einfrierLage(1, RECT{ ql, qo, ql + qw, qo + qh }, klein, RECT{ 0, 0, B, H }, B, H, B, H, 2).zeigen &&
						!einfrierLage(1, RECT{ B + 5, 0, B + 20, 10 }, zA, RECT{ 0, 0, B, H }, B, H, B, H, 2).zeigen,
						"einfrierLage: aus, zu kleines Ziel und Quelle außerhalb des Bildschirms ergeben keinen Kasten");
					const RECT in[2] = { RECT{ 100, 100, 110, 110 }, RECT{ 700, 500, 705, 505 } };
					const RECT q1[1] = { RECT{ ql, qo, ql + qw, qo + qh } };
					const std::vector<RECT> nah = { RECT{ ql + 5, qo + 5, ql + 8, qo + 8 } }, nebenan = { RECT{ ql + qw + 6, qo, ql + qw + 20, qo + 5 } }, weit = { RECT{ 500, 500, 520, 520 } };
					pruefe(aenderungInRechtecken(nah, false, q1, 1, 8) && aenderungInRechtecken(nebenan, false, q1, 1, 8) && !aenderungInRechtecken(nebenan, false, q1, 1, 0) && !aenderungInRechtecken(weit, false, q1, 1, 8) &&
						aenderungInRechtecken({}, true, q1, 1, 8) && !aenderungInRechtecken(nah, true, q1, 0, 8) && !aenderungInRechtecken(nah, false, q1, 0, 8),
						"Leerlauf: eine Änderung in der Quelle (mit 8 Pixel Rand) löst das Zeichnen aus, eine weit entfernte nicht, ohne live gezeigte Kästen nie");
					(void)in;
				}
				neutral();
				pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == basis, "Nach dem Zurücksetzen der Einfrieransichten ist das Bild wieder pixelgleich zum Ausgangsbild");
			}

			// --- Schreibmarke ---
			{
				neutral();
				const uint32_t MC = 0xFF8000;
				auto anzFarbe = [&](const std::vector<uint32_t>& b, uint32_t f) { size_t n = 0; for (uint32_t p : b) n += (p & 0xFFFFFF) == f; return n; };
				// Fehler gegen eine Soll-Form: in der Form genau die Farbe, außerhalb wie das Bild ohne Schreibmarke
				auto formFehler = [&](const std::vector<uint32_t>& mit, const std::vector<uint32_t>& basis, auto soll, uint32_t f) {
					size_t fe = 0;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) { const size_t i = size_t(yy) * B + xx; fe += soll(xx, yy) ? (mit[i] & 0xFFFFFF) != f : mit[i] != basis[i]; }
					return fe;
				};
				auto base4 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
				pruefe(anzFarbe(base4, MC) == 0, "Gegenprobe Schreibmarke: ohne Schreibmarke enthält das Bild die Markenfarbe nirgends");
				lm_setzeSchreibmarke(100, 60, 102, 80); // Ausgabe bei Zoom 4: x 320..328, y 200..280
				// Art 1: Balken
				lm_setzeSchreibmarkenAussehen(1, MC, 6);
				auto bar = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"schreibmarke-balken");
				auto sollBalken = [](int x, int y) { return x >= 321 && x < 327 && y >= 200 && y < 280; };
				pruefe(formFehler(bar, base4, sollBalken, MC) == 0 && anzFarbe(bar, MC) == 480, "Schreibmarke Balken (Dicke 6): genau 6 x 80 Pixel in der Farbe, mittig auf der Schreibmarke, sonst nichts verändert (" + std::to_string(anzFarbe(bar, MC)) + " Pixel)");
				pruefe(formFehler(bar, base4, [](int x, int y) { return x >= 322 && x < 328 && y >= 200 && y < 280; }, MC) > 0, "Gegenprobe Balken: ein um 1 verschobener Soll-Balken passt NICHT");
				// Zoom 2: Dicke bleibt in Ausgabe-Pixeln
				{ auto b2 = lauf(ox, oy, 2, 0, 0, 0, keineMaus, nullptr); pruefe(anzFarbe(b2, MC) == 6 * 40, "Schreibmarke Balken bei Zoom 2: Dicke bleibt 6 Pixel, Höhe 40 (" + std::to_string(anzFarbe(b2, MC)) + " Pixel)"); }
				// Filter färben nicht um
				{
					lm_setzeSchreibmarke(0, 0, 0, 0);
					auto basisI = lauf(ox, oy, z, 1, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarke(100, 60, 102, 80);
					auto barI = lauf(ox, oy, z, 1, 0, 0, keineMaus, nullptr);
					pruefe(formFehler(barI, basisI, sollBalken, MC) == 0 && anzFarbe(barI, 0x007FFF) == 0, "Schreibmarke mit Filter invertiert: Balken bleibt genau in der eingestellten Farbe (kein umgekehrtes Blau-Orange), Rest wie der gefilterte Bildschirm");
				}
				// Art 3: Rahmen
				lm_setzeSchreibmarkenAussehen(3, MC, 4);
				auto rahmen = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"schreibmarke-rahmen");
				auto sollRahmen = [](int x, int y) { return (x >= 314 && x < 334 && y >= 194 && y < 286) && !(x >= 318 && x < 330 && y >= 198 && y < 282); };
				pruefe(formFehler(rahmen, base4, sollRahmen, MC) == 0 && anzFarbe(rahmen, MC) == 832, "Schreibmarke Rahmen (Dicke 4): Ring genau um die Schreibmarke (2 Pixel Luft), 832 Pixel, Inneres und Umgebung unverändert (" + std::to_string(anzFarbe(rahmen, MC)) + " Pixel)");
				pruefe(formFehler(rahmen, base4, [](int x, int y) { return (x >= 313 && x < 335 && y >= 193 && y < 287) && !(x >= 318 && x < 330 && y >= 198 && y < 282); }, MC) > 0, "Gegenprobe Rahmen: ein um 1 dickerer Soll-Ring passt NICHT");
				// Art 2: Keile
				lm_setzeSchreibmarkenAussehen(2, MC, 4);
				auto keile = lauf(ox, oy, z, 0, 0, 0, keineMaus, L"schreibmarke-keile");
				{
					size_t oben = 0, unten = 0, mitte = 0, ausserhalb = 0; int minX = B, maxX = -1, minY = H, maxY = -1;
					for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
						const size_t i = size_t(yy) * B + xx;
						if (keile[i] == base4[i]) continue;
						minX = std::min(minX, xx); maxX = std::max(maxX, xx); minY = std::min(minY, yy); maxY = std::max(maxY, yy);
						if (yy < 199) oben++; else if (yy >= 281) unten++; else mitte++;
						if (xx < 311 || xx > 337 || yy < 181 || yy > 299) ausserhalb++;
					}
					const bool symmetrisch = oben > 100 && unten > 100 && std::abs(ptrdiff_t(oben) - ptrdiff_t(unten)) <= ptrdiff_t(oben) / 10;
					pruefe(symmetrisch && mitte == 0 && ausserhalb == 0, "Schreibmarke Keile: je ein Dreieck oben (" + std::to_string(oben) + " Pixel) und unten (" + std::to_string(unten) + "), auf der Schreibmarke selbst nichts (" + std::to_string(mitte) + "), alles nahe der Schreibmarke (außerhalb: " + std::to_string(ausserhalb) + ")");
					pruefe((bei1(keile, 323, 195) & 0xFFFFFF) == MC && (bei1(keile, 324, 195) & 0xFFFFFF) == MC && (bei1(keile, 323, 285) & 0xFFFFFF) == MC && (bei1(keile, 324, 285) & 0xFFFFFF) == MC && bei1(keile, 324 + 20, 195) == bei1(base4, 324 + 20, 195),
						"Schreibmarke Keile: Spitzen zeigen auf die Schreibmarke (volle Farbe nahe der Spitze), weit seitlich ist nichts");
				}
				// über dem Bild, UNTER dem eigenen Zeiger
				{
					lm_setzeSchreibmarkenAussehen(1, MC, 6);
					const POINT m2{ 101, 70 }; // Zeigerspitze bei Ausgabe (324, 240), der Zeiger liegt mit seiner linken Kante über dem Balken (x 321..326)
					auto mitZ = lauf(ox, oy, z, 0, 0, 2.0f, m2, L"schreibmarke-zeiger");
					const uint32_t amZeiger = bei1(mitZ, 325, 260), links = bei1(mitZ, 322, 260);
					pruefe(nah(amZeiger, 0, 40) && (links & 0xFFFFFF) == MC, "Schreibmarke liegt unter dem eigenen Zeiger (Zeiger-Rand " + hex(amZeiger) + " über dem Balken, daneben noch Balken " + hex(links) + ")");
				}
				// mehrere Bildschirme: Desktop um (1000, 500) verschoben, Bildschirm ebenso -> pixelgleich
				{
					const RECT alt = mBildschirm;
					mBildschirm = { 1000, 500, 1000 + B, 500 + H };
					lm_setzeSchreibmarke(1100, 560, 1102, 580);
					auto versetzt = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarke(100, 60, 102, 80);
					auto falsch = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr); // Objekt liegt auf diesem Bildschirm gar nicht
					mBildschirm = alt;
					pruefe(versetzt == bar, "Schreibmarke bei Bildschirm-Ursprung (1000, 500): wird relativ zum Bildschirm umgerechnet, pixelgleich");
					pruefe(falsch == base4, "Gegenprobe: liegt die Schreibmarke auf einem anderen Bildschirm, wird sie hier nicht gezeichnet");
				}
				// nichts zeichnen: aus, leeres Rechteck, außerhalb, ungültige Art
				{
					lm_setzeSchreibmarkenAussehen(0, MC, 6); auto aus0 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarkenAussehen(7, MC, 6); auto art7 = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarkenAussehen(1, MC, 6);
					lm_setzeSchreibmarke(100, 60, 100, 80); auto leerB = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarke(100, 80, 102, 80); auto leerH = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarke(3000, 3000, 3002, 3020); auto draussen = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarke(0, 0, 0, 0); auto keine = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(aus0 == base4 && art7 == base4 && leerB == base4 && leerH == base4 && draussen == base4 && keine == base4, "Schreibmarke: Art 0, unbekannte Art, rechts<=links, unten<=oben, außerhalb des Ausschnitts und (0,0,0,0) zeichnen nichts");
					lm_setzeSchreibmarke(100, 60, 102, 80);
					pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == bar, "Gegenprobe: mit gültigem Rechteck und Art 1 ist der Balken wieder da");
				}
				// Dicke begrenzt auf 1 bis 64
				{
					lm_setzeSchreibmarkenAussehen(1, MC, 1000); auto dick = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					lm_setzeSchreibmarkenAussehen(1, MC, 0.0f); auto duenn = lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr);
					pruefe(anzFarbe(dick, MC) == 64 * 80 && anzFarbe(duenn, MC) == 80, "Schreibmarke: Dicke wird auf 1 bis 64 begrenzt (1000 -> " + std::to_string(anzFarbe(dick, MC) / 80) + ", 0 -> " + std::to_string(anzFarbe(duenn, MC) / 80) + ")");
				}
				neutral();
				pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == base4, "Nach dem Zurücksetzen aller Etappe-A-Einstellungen ist das Bild wieder pixelgleich zum Ausgangsbild");
			}
		}

		// 6j. Etappe B: Lupenfenster (Linse), Zeilenlupe, Übersicht, Einfrieren, Mausrad-Zoom (reine Funktionen und Pixelprüfungen, jeweils mit Gegenproben).
		{
			lm_setzeLesezeile(L"", -1, -1);
			auto gl = [](const RECT& a, const RECT& b) { return EqualRect(&a, &b) != 0; };
			auto rechtText = [](const RECT& r) { return "(" + std::to_string(r.left) + "," + std::to_string(r.top) + "," + std::to_string(r.right) + "," + std::to_string(r.bottom) + ")"; };
			const uint32_t MAGENTA = 0xFF00FF;
			auto anzFarbeB = [](const std::vector<uint32_t>& b, uint32_t farbe) { size_t n = 0; for (uint32_t p : b) n += (p & 0xFFFFFF) == farbe; return n; };

			// --- Linsen- und Zeilen-Rechteck ---
			{
				pruefe(gl(linsenRect(5, 0.5f, 1920, 1080, 960, 540), { 480, 270, 1440, 810 }), "Linse 50 % um die Bildschirmmitte: 960x540 bei (480, 270) - genau um die Maus zentriert");
				pruefe(gl(linsenRect(5, 0.5f, 1920, 1080, 0, 0), { 0, 0, 960, 540 }) && gl(linsenRect(5, 0.5f, 1920, 1080, 1919, 1079), { 960, 540, 1920, 1080 }),
					"Linse in den Ecken: ganz in den Bildschirm geschoben (Größe bleibt 960x540)");
				pruefe(gl(linsenRect(5, 0.01f, 1920, 1080, 960, 540), { 864, 486, 1056, 594 }) && gl(linsenRect(5, 5.0f, 1920, 1080, 960, 540), { 192, 108, 1728, 972 }),
					"Linse: Anteil auf 10 bis 80 % begrenzt (1 % -> 192x108, 500 % -> 1536x864)");
				pruefe(gl(linsenRect(6, 0.2f, 1920, 1080, 100, 540), { 0, 432, 1920, 648 }) && gl(linsenRect(6, 0.2f, 1920, 1080, 1800, 540), { 0, 432, 1920, 648 }),
					"Zeile 20 %: volle Breite, 216 hoch, senkrecht um die Maus - waagrecht ist die Mausstelle egal");
				pruefe(gl(linsenRect(6, 0.2f, 1920, 1080, 500, 0), { 0, 0, 1920, 216 }) && gl(linsenRect(6, 0.2f, 1920, 1080, 500, 1079), { 0, 864, 1920, 1080 }),
					"Zeile oben und unten am Bildschirmrand: ganz in den Bildschirm geschoben");
				pruefe(gl(linsenRect(6, 0.01f, 1920, 1080, 500, 540), { 0, 513, 1920, 567 }) && gl(linsenRect(6, 9.0f, 1920, 1080, 500, 540), { 0, 108, 1920, 972 }),
					"Zeile: Anteil auf 5 bis 80 % begrenzt (1 % -> 54 hoch, 900 % -> 864 hoch)");
				{
					bool formOk = true, innenOk = true, gleichGross = true; uint32_t zufall = 12345;
					for (int art : { 5, 6 }) for (float a : { 0.05f, 0.1f, 0.25f, 0.33f, 0.5f, 0.8f }) {
						const RECT ref = linsenRect(art, a, 1920, 1080, 960, 540);
						for (int i = 0; i < 300; i++) {
							zufall = zufall * 1664525u + 1013904223u; const float px = float(zufall >> 8) / float(1 << 24) * 2200.0f - 150.0f;
							zufall = zufall * 1664525u + 1013904223u; const float py = float(zufall >> 8) / float(1 << 24) * 1300.0f - 110.0f;
							const RECT r = linsenRect(art, a, 1920, 1080, px, py);
							innenOk &= r.left >= 0 && r.top >= 0 && r.right <= 1920 && r.bottom <= 1080 && r.right > r.left && r.bottom > r.top;
							gleichGross &= (r.right - r.left) == (ref.right - ref.left) && (r.bottom - r.top) == (ref.bottom - ref.top);
						}
						if (art == 5) formOk &= std::abs((ref.right - ref.left) * 1080 - (ref.bottom - ref.top) * 1920) <= 1920; // Seitenverhältnis wie der Bildschirm (Rundung)
					}
					pruefe(innenOk && gleichGross, "Linse/Zeile: für beliebige Mauspunkte (auch außerhalb des Bildschirms) nie leer, immer ganz im Bildschirm und immer gleich groß");
					pruefe(formOk, "Linse: Seitenverhältnis wie der Bildschirm (16:9, bis auf die Rundung eines Pixels)");
					pruefe(!gl(linsenRect(5, 0.5f, 1920, 1080, 960, 540), linsenRect(6, 0.5f, 1920, 1080, 960, 540)) && !gl(linsenRect(5, 0.5f, 1920, 1080, 960, 540), { 0, 0, 1920, 1080 }),
						"Gegenprobe: Linse und Zeile sind verschiedene Rechtecke, und die Linse ist nicht der ganze Bildschirm");
					pruefe(!gl(linsenRect(5, 0.5f, 1920, 1080, 0, 0), linsenRect(5, 0.5f, 1920, 1080, 960, 540)), "Gegenprobe: das Linsen-Rechteck folgt dem Punkt (Ecke und Mitte unterscheiden sich)");
				}
				pruefe(begrenzeArt(5) == 5 && begrenzeArt(6) == 6 && begrenzeArt(7) == 0 && begrenzeArt(-1) == 0 && artSchwebend(5) && artSchwebend(6) && !artSchwebend(4) && !artSchwebend(0) &&
					artAngedockt(1) && artAngedockt(4) && !artAngedockt(5) && !artAngedockt(0),
					"Ansichtsarten: 5 und 6 gelten (schwebend, ohne AppBar), 7 und -1 fallen auf Vollbild zurück, 1 bis 4 bleiben die angedockten");
				const RECT altStreifen = streifenRect({ 0, 0, 1920, 1080 }, 5, 0.5f);
				pruefe(gl(altStreifen, { 0, 0, 1920, 1080 }), "Streifen für Art 5 ist (wie für unbekannte Arten) der ganze Bildschirm - die Linse hat ihren eigenen Rechner");
			}

			// --- Quell-Ausschnitt der Linse ("an Ort und Stelle") ---
			{
				float x, y;
				linsenSicht(400, 300, 200, 150, 800, 600, 400, 300, 4, x, y);
				pruefe(x == 350.0f && y == 262.5f, "Linse (400x300 bei (200, 150), Zoom 4) um die Maus (400, 300): Ausschnitt 100x75 ab (350, 262,5), der Punkt unter der Maus bleibt in der Linsenmitte");
				linsenSicht(20, 20, 0, 0, 800, 600, 400, 300, 4, x, y);
				pruefe(x == 15.0f && y == 15.0f, "Linse in der Ecke: der Punkt unter der Maus (20, 20) bleibt an seiner Stelle in der Linse (Ausschnitt ab (15, 15))");
				float cx, cy; sichtUrsprung(true, false, 20, 20, 800, 600, 400, 300, 4, cx, cy);
				pruefe(cx == 0.0f && cy == 0.0f && x != cx, "Gegenprobe: die zentrierte Formel (angedockt) ergäbe (0, 0) - die Linse rechnet anders (\"an Ort und Stelle\")");
				linsenSicht(790, 590, 400, 300, 800, 600, 400, 300, 4, x, y);
				pruefe(x == 692.5f && y == 517.5f && x + 100 <= 800 && y + 75 <= 600, "Linse in der rechten unteren Ecke: Ausschnitt ab (692,5, 517,5), reicht nicht über den Bildschirm hinaus");
				bool unveraendert = true, innen = true;
				for (int py = 0; py < 600; py += 13) for (int px = 0; px < 800; px += 11) {
					const RECT l = linsenRect(5, 0.5f, 800, 600, float(px), float(py));
					linsenSicht(float(px), float(py), float(l.left), float(l.top), 800, 600, float(l.right - l.left), float(l.bottom - l.top), 4, x, y);
					unveraendert &= std::fabs((px - x) * 4.0f - float(px - l.left)) < 0.001f && std::fabs((py - y) * 4.0f - float(py - l.top)) < 0.001f;
					innen &= x >= 0 && y >= 0 && x + 100 <= 800.001f && y + 75 <= 600.001f;
				}
				pruefe(unveraendert, "Linse: für jeden Mauspunkt liegt der Punkt in der Linse genau an der Stelle, an der er im Bildschirm liegt (relativ zum Linsenrand)");
				pruefe(innen, "Linse: der Quell-Ausschnitt liegt für jeden Mauspunkt ganz im Bildschirm");
				linsenSicht(790, 590, 400, 300, 800, 600, 400, 300, 4, x, y);
				float x2, y2; linsenSicht(790, 590, 0, 0, 800, 600, 400, 300, 4, x2, y2); // Gegenprobe: falsche Linsenlage ergibt einen anderen Ausschnitt
				pruefe(x != x2, "Gegenprobe: eine falsch liegende Linse ergäbe einen anderen Ausschnitt");
			}

			// --- Übersicht: Maßstab, Rahmen, wohin die Maus beim Verlassen ---
			{
				pruefe(uebersichtMassstab(800, 600, 800, 600) == 1.0f && std::fabs(uebersichtMassstab(800, 600, 320, 600) - 0.4f) < 1e-6f && uebersichtMassstab(800, 600, 1000, 1000) == 1.0f &&
					std::fabs(uebersichtMassstab(800, 600, 800, 120) - 0.2f) < 1e-6f, "Übersicht-Maßstab: Vollbild 1-fach, im Streifen 320x600 verkleinert auf 0,4, in der Zeile 800x120 auf 0,2, nie größer als 1");
				UebersichtRahmen u = uebersichtRahmen(800, 600, 800, 600, 4, 400, 300, 1.0f);
				pruefe(u.l == 300 && u.o == 225 && u.r == 500 && u.u == 375 && u.vx == 300 && u.vy == 225, "Übersicht-Rahmen Vollbild, Zoom 4, Maus (400, 300): 200x150 ab (300, 225) - das zeigt die Lupe dann");
				u = uebersichtRahmen(800, 600, 800, 600, 4, 0, 0, 1.0f);
				pruefe(u.l == 0 && u.o == 0 && u.r == 200 && u.u == 150, "Übersicht-Rahmen in der Ecke links oben: auf den Bildschirm begrenzt (0, 0, 200, 150)");
				u = uebersichtRahmen(800, 600, 800, 600, 4, 799, 599, 1.0f);
				pruefe(u.l == 600 && u.o == 450 && u.r == 800 && u.u == 600, "Übersicht-Rahmen in der Ecke rechts unten: (600, 450, 800, 600)");
				u = uebersichtRahmen(800, 600, 320, 600, 4, 400, 300, 0.4f);
				pruefe(u.l == 144 && u.o == 90 && u.r == 176 && u.u == 150 && u.vx == 360 && u.vy == 225, "Übersicht-Rahmen im Streifen 320x600 (Maßstab 0,4): Ausschnitt 80x150 ab (360, 225) wird zu (144, 90, 176, 150) in der verkleinerten Übersicht");
				const UebersichtRahmen v = uebersichtRahmen(800, 600, 800, 600, 4, 100, 100, 1.0f);
				pruefe(v.l != uebersichtRahmen(800, 600, 800, 600, 4, 400, 300, 1.0f).l && v.l == 0 && v.o == 25, "Gegenprobe: der Rahmen folgt der Maus (anderer Mauspunkt, anderer Rahmen)");
				pruefe(uebersichtRahmen(800, 600, 800, 600, 8, 400, 300, 1.0f).r - uebersichtRahmen(800, 600, 800, 600, 8, 400, 300, 1.0f).l == 100 &&
					uebersichtRahmen(800, 600, 800, 600, 2, 400, 300, 1.0f).r - uebersichtRahmen(800, 600, 800, 600, 2, 400, 300, 1.0f).l == 400, "Übersicht-Rahmen: je größer der Zoom, desto kleiner der Rahmen (Zoom 2: 400 breit, Zoom 8: 100 breit)");
				bool rahmenInnen = true;
				for (int py = -20; py < 640; py += 17) for (int px = -20; px < 840; px += 19) {
					const UebersichtRahmen r = uebersichtRahmen(800, 600, 800, 600, 3, float(px), float(py), 1.0f);
					rahmenInnen &= r.l >= 0 && r.o >= 0 && r.r <= 800 && r.u <= 600 && r.r > r.l && r.u > r.o;
				}
				pruefe(rahmenInnen, "Übersicht-Rahmen: für beliebige Mauspunkte (auch außerhalb) nie leer und immer ganz im Bildschirm");
				int px = -1, py = -1;
				pruefe(uebersichtMausZiel(0, 4, 300, 225, 800, 600, 800, 600, px, py) && px == 400 && py == 300, "Übersicht verlassen, Vollbild Zoom 4: die Maus kommt auf (400, 300) - dort ergibt die Maus-Formel genau den Rahmen-Ausschnitt ab (300, 225)");
				{ float x, y; sichtUrsprung(false, false, float(px), float(py), 800, 600, 800, 600, 4, x, y); pruefe(x == 300.0f && y == 225.0f, "Probe dazu: Maus (400, 300) im Vollbild ergibt wirklich den Ausschnitt ab (300, 225)"); }
				pruefe(uebersichtMausZiel(0, 4, 0, 0, 800, 600, 800, 600, px, py) && px == 0 && py == 0, "Übersicht verlassen, Vollbild, Rahmen in der Ecke: Maus in die Ecke (0, 0)");
				pruefe(uebersichtMausZiel(1, 4, 360, 225, 800, 600, 320, 600, px, py) && px == 400 && py == 300, "Übersicht verlassen, angedockt: die Maus kommt in die Rahmenmitte (400, 300)");
				pruefe(uebersichtMausZiel(5, 4, 350, 262.5f, 800, 600, 400, 300, px, py) && px == 400 && py == 300, "Übersicht verlassen, Linse: die Maus kommt in die Rahmenmitte (400, 300)");
				pruefe(uebersichtMausZiel(1, 4, 0, 0, 800, 600, 320, 600, px, py) && px == 40 && py == 75, "Gegenprobe: angedockt mit Rahmen in der Ecke: Maus in der Rahmenmitte (40, 75), nicht in der Ecke wie im Vollbild");
				pruefe(!uebersichtMausZiel(0, 1, 0, 0, 800, 600, 800, 600, px, py), "Übersicht verlassen, Vollbild bei 1-fach: es gibt keinen Ort (jede Maus ergibt dasselbe), die Maus bleibt");
				pruefe(uebersichtMausZiel(0, 64, 790, 590, 800, 600, 800, 600, px, py) && px == 799 && py == 599, "Übersicht verlassen: der Mauspunkt wird auf den Bildschirm begrenzt (799, 599)");
				int cx, cy; uebersichtMitte(300, 225, 4, 800, 600, 800, 600, cx, cy);
				pruefe(cx == 400 && cy == 300, "Rahmenmitte: Ausschnitt ab (300, 225), 200x150 -> (400, 300)");
			}

			// --- Einfrieren (Verfolgung gestoppt) und Setzer ---
			{
				pruefe(verfolgungLaeuft(false, false) && !verfolgungLaeuft(true, false) && !verfolgungLaeuft(false, true) && !verfolgungLaeuft(true, true),
					"Verfolgung: läuft nur, wenn weder eingefroren noch in einer Ausnahme pausiert");
				pruefe(fokusUebernehmen(false, false) && !fokusUebernehmen(true, false) && !fokusUebernehmen(false, true) && !fokusUebernehmen(true, true),
					"Fokus-Meldung: wird nur übernommen, wenn nicht eingefroren und nicht in einer Ausnahme");
				lm_einfrieren(1); const bool an1 = gEingefroren.load(); lm_einfrieren(0); const bool aus1 = gEingefroren.load();
				lm_uebersicht(1); const bool an2 = gUebersicht.load(); lm_uebersicht(0); const bool aus2 = gUebersicht.load();
				pruefe(an1 && !aus1 && an2 && !aus2, "lm_einfrieren und lm_uebersicht: an = 1 setzt, an = 0 löscht (Gegenprobe: danach wieder aus)");
				lm_einfrieren(5); const bool fuenf = gEingefroren.load(); lm_einfrieren(0);
				pruefe(fuenf, "lm_einfrieren: jeder Wert außer 0 gilt als an");
				lm_setzeRadZoom(3); const int m3 = gRadMaske.load(); lm_setzeRadZoom(0xF1); const int m16 = gRadMaske.load(); lm_setzeRadZoom(0);
				pruefe(m3 == 3 && m16 == 1 && gRadMaske.load() == 0 && !gRadFaden.joinable(), "lm_setzeRadZoom: Maske auf 4 Bits begrenzt (0xF1 -> 1), 0 = aus; ohne laufende Lupe steht kein Haken");
				lm_setzeAnsicht(5, 5.0f); const bool a5 = gAnsichtArt.load() == 5 && gAnsichtAnteil.load() == 0.8f;
				lm_setzeAnsicht(6, 0.0f); const bool a6 = gAnsichtArt.load() == 6 && gAnsichtAnteil.load() == 0.05f;
				lm_setzeAnsicht(1, 0.0f); const bool a1 = gAnsichtArt.load() == 1 && gAnsichtAnteil.load() == 0.2f;
				lm_setzeAnsicht(9, 0.5f); const bool a9 = gAnsichtArt.load() == 0;
				lm_setzeAnsicht(0, 0.5f);
				pruefe(a5 && a6 && a1 && a9, "lm_setzeAnsicht: Art 5 (Anteil höchstens 0,8) und 6 (mindestens 0,05) gelten, angedockt bleibt bei 0,2 bis 0,8, Art 9 fällt auf 0");
			}

			// --- Mausrad-Zoom: Modifikatoren, Rastungen, Zoom-Schritte ---
			{
				pruefe(radModifikatoren(true, false, false, false) == 1 && radModifikatoren(false, true, false, false) == 2 && radModifikatoren(false, false, true, false) == 4 &&
					radModifikatoren(false, false, false, true) == 8 && radModifikatoren(true, true, true, true) == 15 && radModifikatoren(false, false, false, false) == 0,
					"Rad-Modifikatoren: Strg 1, Alt 2, Umschalt 4, Win 8, alle 15, keiner 0");
				pruefe(radPasst(1, 1) && radPasst(3, 3) && radPasst(4, 4) && radPasst(8, 8) && radPasst(5, 5), "Rad-Auswertung: genau die eingestellten Modifikatoren gedrückt -> passt (Strg; Strg+Alt; Umschalt; Win; Strg+Umschalt)");
				pruefe(!radPasst(1, 3) && !radPasst(3, 1) && !radPasst(1, 0) && !radPasst(1, 2) && !radPasst(3, 2) && !radPasst(4, 5),
					"Gegenprobe: zu viele (Strg+Alt gedrückt, nur Strg gewählt), zu wenige, keine oder andere Modifikatoren passen NICHT");
				pruefe(!radPasst(0, 0) && !radPasst(0, 1) && !radPasst(0, 15) && !radPasst(16, 0), "Gegenprobe: Maske 0 (aus) passt nie - auch nicht ohne gedrückte Taste");
				int rest = 0;
				pruefe(radSchritte(rest, 120) == 1 && rest == 0 && radSchritte(rest, -120) == -1 && rest == 0 && radSchritte(rest, 240) == 2 && radSchritte(rest, -360) == -3, "Rad-Rastungen: 120 = ein Schritt vor, -120 zurück, 240 zwei, -360 drei");
				rest = 0; const int s1 = radSchritte(rest, 40), s2 = radSchritte(rest, 40), s3 = radSchritte(rest, 40);
				pruefe(s1 == 0 && s2 == 0 && s3 == 1 && rest == 0, "Rad-Rastungen: hochauflösende Räder (3 x 40) ergeben erst beim dritten Impuls einen Schritt, nichts geht verloren");
				rest = 0; radSchritte(rest, 100); const int gegen = radSchritte(rest, -100);
				pruefe(gegen == 0 && rest == 0, "Rad-Rastungen: erst vor, dann zurück hebt sich auf (kein Schritt, Rest 0)");
				pruefe(std::fabs(radZoomNeu(4, 1) - 5.0f) < 1e-5f && std::fabs(radZoomNeu(4, -1) - 3.2f) < 1e-5f && radZoomNeu(4, 0) == 4.0f && std::fabs(radZoomNeu(4, 3) - 7.8125f) < 1e-4f,
					"Rad-Zoom: ein Schritt = mal 1,25 (4 -> 5), zurück = durch 1,25 (4 -> 3,2), 0 Schritte ändern nichts, drei Schritte 4 -> 7,8125");
				pruefe(radZoomNeu(1, -1) == 1.0f && radZoomNeu(1, -10) == 1.0f && radZoomNeu(60, 2) == 64.0f && radZoomNeu(64, 1) == 64.0f, "Rad-Zoom: begrenzt auf 1 bis 64 (1 bleibt 1, 60 + zwei Schritte = 64)");
				pruefe(radZoomNeu(4, 1) != radZoomNeu(4, -1) && radZoomNeu(4, 1) > 4.0f && radZoomNeu(4, -1) < 4.0f, "Gegenprobe: Rad vor vergrößert, Rad zurück verkleinert (verschiedene Ergebnisse)");
				float zz = 1.0f; int schritte = 0; while (zz < 64.0f && schritte < 100) { zz = radZoomNeu(zz, 1); schritte++; }
				pruefe(schritte == 19, "Rad-Zoom: von 1-fach bis 64-fach sind es 19 Schritte (1,25^19 > 64 > 1,25^18) - " + std::to_string(schritte));
			}

			// --- Mausrad-Haken: an/aus/an, auch gleicher Wert mehrfach (Fehler vom 25.10.: nach "aus" und wieder "an" zoomte das Rad nicht mehr) ---
			{
				const float zAlt = gZoom.load(); const int maskeAlt = gRadMaske.load(); const bool laeuftAlt = gLaeuft.load(); const int testAlt = gRadTestModifikatoren.load();
				gLaeuft = true; gRadTestModifikatoren = 1;
				MSLLHOOKSTRUCT ms{}; ms.mouseData = DWORD(120) << 16;
				// Ein Rad-Ruck "vor" bei vorgegebenem Strg: Ergebnis des Hakens (1 = geschluckt) und neuer Zoom
				auto ruck = [&](float start, bool& geschluckt) { gZoom = start; geschluckt = radHakenProzedur(HC_ACTION, WM_MOUSEWHEEL, reinterpret_cast<LPARAM>(&ms)) == 1; return gZoom.load(); };
				auto setze = [&](int maske) { gRadMaske = maske; };
				bool g1 = false, g2 = false, g3 = false, g4 = false, g5 = false, g6 = false;
				setze(1); const float a1 = ruck(4.0f, g1);
				setze(0); const float a2 = ruck(4.0f, g2);
				setze(1); const float a3 = ruck(4.0f, g3);
				setze(1); const float a4 = ruck(4.0f, g4);
				pruefe(g1 && std::fabs(a1 - 5.0f) < 1e-4f && !g2 && a2 == 4.0f && g3 && std::fabs(a3 - 5.0f) < 1e-4f && g4 && std::fabs(a4 - 5.0f) < 1e-4f,
					"Rad-Haken: an (zoomt, schluckt), aus (lässt durch, Zoom bleibt), wieder an (zoomt), gleicher Wert nochmal (zoomt)");
				bool alleRichtig = true;
				for (int i = 0; i < 6; i++) { setze(0); const float x0 = ruck(4.0f, g5); setze(1); const float x1 = ruck(4.0f, g6); alleRichtig = alleRichtig && !g5 && x0 == 4.0f && g6 && std::fabs(x1 - 5.0f) < 1e-4f; }
				pruefe(alleRichtig, "Rad-Haken: sechs Wechsel aus/an hintereinander verhalten sich jedes Mal gleich");
				gRadTestModifikatoren = 0; setze(1); bool g7 = true; const float a7 = ruck(4.0f, g7);
				pruefe(!g7 && a7 == 4.0f, "Gegenprobe Rad-Haken: Maske 1, aber Strg nicht gedrückt -> durchgelassen, Zoom bleibt");
				gRadTestModifikatoren = 3; bool g8 = true; const float a8 = ruck(4.0f, g8);
				pruefe(!g8 && a8 == 4.0f, "Gegenprobe Rad-Haken: Maske 1, aber Strg+Alt gedrückt -> durchgelassen (genau die Maske zählt)");
				gLaeuft = false; gRadTestModifikatoren = 1; bool g9 = true; const float a9 = ruck(4.0f, g9);
				pruefe(!g9 && a9 == 4.0f, "Gegenprobe Rad-Haken: Lupe läuft nicht -> nichts wird geschluckt");
				gZoom = zAlt; gRadMaske = maskeAlt; gLaeuft = laeuftAlt; gRadTestModifikatoren = testAlt;

				// Der Faden dahinter (Befehle Haken setzen/entfernen, mehrfach, gleiche Befehle nacheinander, begrenztes Warten, sauberes Ende)
				std::lock_guard<std::mutex> sperre(gRadSperre);
				const bool b1 = radBefehl(RAD_BEFEHL_SETZEN) && gRadZustand.load() == 1;
				const bool b2 = radBefehl(RAD_BEFEHL_SETZEN) && gRadZustand.load() == 1;
				const bool b3 = radBefehl(RAD_BEFEHL_ENTFERNEN) && gRadZustand.load() == 3;
				const bool b4 = radBefehl(RAD_BEFEHL_ENTFERNEN) && gRadZustand.load() == 3;
				const bool b5 = radBefehl(RAD_BEFEHL_SETZEN) && gRadZustand.load() == 1;
				const DWORD id1 = gRadFadenId.load();
				bool b6 = true; for (int i = 0; i < 20; i++) b6 = b6 && radBefehl(i % 3 == 0 ? RAD_BEFEHL_ENTFERNEN : RAD_BEFEHL_SETZEN);
				pruefe(b1 && b2 && b3 && b4 && b5 && b6 && id1 != 0 && gRadFadenId.load() == id1 && gRadLetzterFehler.load() == 0,
					"Rad-Faden: Haken setzen, nochmal setzen, entfernen, nochmal entfernen, wieder setzen (und 20 gemischte Befehle) - jeder Befehl wirkt, es bleibt ein und derselbe Faden");
				radFadenBeenden();
				pruefe(!gRadFaden.joinable() && gRadFadenId.load() == 0 && gRadZustand.load() == 0, "Rad-Faden: beenden -> Faden fertig, Haken weg, Zustand 0");
				const bool b7 = radBefehl(RAD_BEFEHL_SETZEN) && gRadZustand.load() == 1; radFadenBeenden();
				pruefe(b7 && !gRadFaden.joinable(), "Rad-Faden: nach dem Beenden startet ein neuer Faden und setzt den Haken wieder");
			}

			// --- Wächter gegen eine eingefrorene Lupe (reine Entscheidung, siehe waechterSchritt) ---
			{
				WaechterZustand z{};
				const double G = WAECHTER_GRENZE_MS;
				WaechterAktion a0 = waechterSchritt(z, 1, true, 100, G);          // erster Schlag
				WaechterAktion a1 = waechterSchritt(z, 1, true, 100 + G - 1, G);  // 1 ms vor der Grenze
				WaechterAktion a2 = waechterSchritt(z, 1, true, 100 + G, G);      // Grenze erreicht
				WaechterAktion a3 = waechterSchritt(z, 1, true, 100 + G + 500, G); // weiter hängend: nicht nochmal
				pruefe(a0 == W_NICHTS && a1 == W_NICHTS && a2 == W_VERSTECKEN && a3 == W_NICHTS && z.versteckt,
					"Wächter: Herzschlag steht -> vor 1,5 s nichts, bei 1,5 s VERSTECKEN, danach nicht erneut");
				WaechterAktion a4 = waechterSchritt(z, 2, true, 3000, G);         // wieder ein Schlag
				WaechterAktion a5 = waechterSchritt(z, 2, true, 3100, G);
				pruefe(a4 == W_ZEIGEN && a5 == W_NICHTS && !z.versteckt, "Wächter: Herzschlag kommt wieder -> ZEIGEN (einmal), danach ruhig");
				WaechterAktion a6 = waechterSchritt(z, 2, true, 3100 + G, G);
				pruefe(a6 == W_VERSTECKEN, "Wächter: bleibt er danach wieder stehen, wird erneut versteckt (Zeit zählt ab dem letzten Schlag)");
				WaechterZustand y{}; bool jemalsVersteckt = false; uint64_t schlag = 0;
				for (int i = 0; i < 400; i++) { schlag++; if (waechterSchritt(y, schlag, true, 50.0 * i, G) != W_NICHTS) jemalsVersteckt = true; }
				pruefe(!jemalsVersteckt, "Gegenprobe Wächter: Leerlauf (Schleife läuft alle 50 ms, es wird nichts gezeichnet) -> nie versteckt");
				WaechterZustand w{}; bool v2 = false;
				for (int i = 0; i < 400; i++) if (waechterSchritt(w, 0, false, 100.0 * i, G) != W_NICHTS) v2 = true;
				pruefe(!v2, "Gegenprobe Wächter: Hauptschleife noch nicht gestartet (Shader werden übersetzt) -> nie versteckt");
				WaechterZustand u{}; waechterSchritt(u, 5, true, 0, G); waechterSchritt(u, 5, false, 5000, G);
				pruefe(waechterSchritt(u, 5, true, 5000 + G - 10, G) == W_NICHTS, "Gegenprobe Wächter: Pause ohne Schleife zählt nicht als Hänger (Uhr beginnt mit der Schleife neu)");
			}

			// --- Pixelprüfungen: Linse, Zeile, Rahmen, Übersicht (eigene Ausgabe-Größe wie bei der angedockten Ansicht) ---
			auto mitAusgabe = [&](int sB, int sH, const char* was, auto&& fn) {
				D3D11_TEXTURE2D_DESC td2{}; td2.Width = sB; td2.Height = sH; td2.MipLevels = 1; td2.ArraySize = 1;
				td2.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td2.SampleDesc.Count = 1; td2.BindFlags = D3D11_BIND_RENDER_TARGET;
				ID3D11Texture2D* ziel2 = nullptr; ID3D11Texture2D* lager2 = nullptr; ID3D11RenderTargetView* rtv2 = nullptr;
				HRESULT h2 = mGeraet->CreateTexture2D(&td2, nullptr, &ziel2);
				if (SUCCEEDED(h2)) h2 = mGeraet->CreateRenderTargetView(ziel2, nullptr, &rtv2);
				td2.BindFlags = 0; td2.Usage = D3D11_USAGE_STAGING; td2.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
				if (SUCCEEDED(h2)) h2 = mGeraet->CreateTexture2D(&td2, nullptr, &lager2);
				pruefe(SUCCEEDED(h2), std::string("Ausgabefläche für ") + was + " angelegt");
				if (SUCCEEDED(h2)) {
					ID3D11RenderTargetView* altesZiel = mZiel; mZiel = rtv2; mAusB = sB; mAusH = sH;
					auto lauf2 = [&](float oxx, float oyy, float zz, int filter, int glaettung, POINT mausP, float zg) {
						rendern(oxx, oyy, zz, mausP, filter, glaettung, zg, zg > 0);
						mKontext->CopyResource(lager2, ziel2);
						std::vector<uint32_t> b2(size_t(sB) * sH);
						D3D11_MAPPED_SUBRESOURCE ms2;
						if (SUCCEEDED(mKontext->Map(lager2, 0, D3D11_MAP_READ, 0, &ms2))) {
							for (int yy = 0; yy < sH; yy++) memcpy(&b2[size_t(yy) * sB], (const uint8_t*)ms2.pData + size_t(yy) * ms2.RowPitch, sB * 4);
							mKontext->Unmap(lager2, 0);
						}
						return b2;
					};
					fn(lauf2);
					freigeben(mZiel); mZiel = altesZiel; mAusB = B; mAusH = H;
				}
				freigeben(lager2); freigeben(ziel2);
			};
			const auto bei = [&](const std::vector<uint32_t>& b, int sB, int x, int y) { return b[size_t(y) * sB + x] | 0xFF000000; };
			mLinsenRahmen = false; mUebAktiv = false; mUebRand = false;

			// Linse 50 % von 800x600 (400x300) um mehrere Mauspunkte, Zoom 4, ohne Glättung: jedes Pixel trifft das richtige Quellpixel; an der Mausstelle liegt das Pixel unter der Maus.
			mitAusgabe(400, 300, "die Linse", [&](auto lauf2) {
				struct P { int mx, my; };
				const P punkte[] = { { 400, 300 }, { 30, 28 }, { 100, 50 }, { 60, 95 }, { 450, 270 }, { 520, 285 }, { 15, 15 }, { 790, 590 }, { 404, 304 }, { 24, 18 }, { 40, 45 }, { 70, 78 }, { 120, 122 } };
				size_t treffer = 0, proben = 0, mausOk = 0, informativ = 0;
				for (const P& p : punkte) {
					const RECT l = linsenRect(5, 0.5f, B, H, float(p.mx), float(p.my));
					float lx, ly; linsenSicht(float(p.mx), float(p.my), float(l.left), float(l.top), float(B), float(H), 400, 300, 4, lx, ly);
					auto bild = lauf2(lx, ly, 4, 0, 0, keineMaus, 0);
					auto probe = [&](int xx, int yy) {
						const int qx = int(lx + (xx + 0.5f) / 4.0f), qy = int(ly + (yy + 0.5f) / 4.0f);
						proben++; treffer += bei(bild, 400, xx, yy) == (quelle[size_t(qy) * B + qx] | 0xFF000000);
					};
					for (int yy = 1; yy < 300; yy += 37) for (int xx = 1; xx < 400; xx += 41) probe(xx, yy);
					probe(0, 0); probe(399, 299); probe(399, 0); probe(0, 299);
					mausOk += bei(bild, 400, p.mx - l.left, p.my - l.top) == (quelle[size_t(p.my) * B + p.mx] | 0xFF000000);
					informativ += quelle[size_t(p.my) * B + p.mx] != quelle[size_t(p.my) * B + std::min(p.mx + 3, B - 1)] || quelle[size_t(p.my) * B + p.mx] != quelle[size_t(std::min(p.my + 3, H - 1)) * B + p.mx];
				}
				pruefe(treffer == proben, "Linse, Zoom 4: jedes geprüfte Ausgabe-Pixel (13 Mauspunkte, Raster und vier Ecken) trifft das richtige Quellpixel (" + std::to_string(treffer) + " von " + std::to_string(proben) + ")");
				pruefe(mausOk == sizeof(punkte) / sizeof(punkte[0]), "Linse: an der Stelle der Maus (relativ zum Linsenrand) zeigt die Linse genau das Pixel unter der Maus (" + std::to_string(mausOk) + " von 13)");
				pruefe(informativ >= 5, "Gegenprobe: an mindestens 5 der Mauspunkte sieht die Umgebung (3 Pixel daneben) anders aus - die Prüfung kann also scheitern (" + std::to_string(informativ) + ")");
				// Gegenprobe: ein um 3 Pixel verschobener Ausschnitt (falsche Mausstelle) trifft nicht
				const RECT l0 = linsenRect(5, 0.5f, B, H, 400, 300); float lx0, ly0; linsenSicht(400, 300, float(l0.left), float(l0.top), float(B), float(H), 400, 300, 4, lx0, ly0);
				auto richtig = lauf2(lx0, ly0, 4, 0, 0, keineMaus, 0), falsch = lauf2(lx0 + 3, ly0, 4, 0, 0, keineMaus, 0);
				size_t gleichB = 0; for (size_t i = 0; i < richtig.size(); i++) gleichB += richtig[i] == falsch[i];
				pruefe(gleichB < richtig.size() * 9 / 10, "Gegenprobe Linse: ein um 3 Quellpixel verschobener Ausschnitt sieht anders aus (" + std::to_string(gleichB * 100 / richtig.size()) + " % gleich)");
			});

			// Zeilenlupe 20 % von 800x600 (800x120), Zoom 4, Maus (300, 200): Rechteck (0, 140, 800, 260)
			mitAusgabe(800, 120, "die Zeilenlupe", [&](auto lauf2) {
				const RECT l = linsenRect(6, 0.2f, B, H, 300, 200);
				pruefe(gl(l, { 0, 140, 800, 260 }), "Zeilenlupe 20 % von 800x600 um die Maus (300, 200): Streifen (0, 140, 800, 260) " + rechtText(l));
				float lx, ly; linsenSicht(300, 200, float(l.left), float(l.top), float(B), float(H), 800, 120, 4, lx, ly);
				auto bild = lauf2(lx, ly, 4, 0, 0, keineMaus, 0);
				size_t treffer = 0, proben = 0;
				auto probe = [&](int xx, int yy) {
					const int qx = int(lx + (xx + 0.5f) / 4.0f), qy = int(ly + (yy + 0.5f) / 4.0f);
					proben++; treffer += bei(bild, 800, xx, yy) == (quelle[size_t(qy) * B + qx] | 0xFF000000);
				};
				for (int yy = 1; yy < 120; yy += 13) for (int xx = 1; xx < 800; xx += 41) probe(xx, yy);
				probe(0, 0); probe(799, 119); probe(799, 0); probe(0, 119);
				pruefe(treffer == proben && proben > 200, "Zeilenlupe, Zoom 4: jedes geprüfte Pixel trifft das richtige Quellpixel, auch die Ecken (" + std::to_string(treffer) + " von " + std::to_string(proben) + ")");
				pruefe(bei(bild, 800, 300 - l.left, 200 - l.top) == (quelle[size_t(200) * B + 300] | 0xFF000000), "Zeilenlupe: an der Stelle der Maus (300, 60 im Streifen) liegt das Pixel unter der Maus");
				// Gegenprobe: dieselbe Mausstelle, aber Ausschnitt der Linse (50 %) sieht in der Zeile anders aus
				const RECT l2 = linsenRect(6, 0.2f, B, H, 100, 70); float lx2, ly2; linsenSicht(100, 70, float(l2.left), float(l2.top), float(B), float(H), 800, 120, 4, lx2, ly2); // Zeile über dem Text des Testbilds
				auto text1 = lauf2(lx2, ly2, 4, 0, 0, keineMaus, 0), text2 = lauf2(lx2, ly2 + 5, 4, 0, 0, keineMaus, 0);
				size_t gleichB = 0; for (size_t i = 0; i < text1.size(); i++) gleichB += text1[i] == text2[i];
				pruefe(gleichB < text1.size() * 9 / 10 && anzFarbeB(text1, 0xFFFFFF) < text1.size() * 95 / 100, "Gegenprobe Zeilenlupe: über dem Text sieht ein um 5 Quellpixel nach unten verschobener Ausschnitt anders aus (" + std::to_string(gleichB * 100 / text1.size()) + " % gleich)");
			});

			// Rahmen um Linse/Zeile: 2 Ausgabe-Pixel, Farbe wie der Fokus-Rahmen, vom Filter unberührt, innen nichts verändert
			mitAusgabe(400, 300, "den Linsen-Rahmen", [&](auto lauf2) {
				const float lx = 350, ly = 262.5f;
				mLinsenRahmen = false; auto ohne = lauf2(lx, ly, 4, 0, 0, keineMaus, 0);
				mLinsenRahmen = true;  auto mit = lauf2(lx, ly, 4, 0, 0, keineMaus, 0);
				size_t ring = 0, ringMagenta = 0, innenGleich = 0, innenAlle = 0;
				for (int yy = 0; yy < 300; yy++) for (int xx = 0; xx < 400; xx++) {
					const bool imRing = xx < 2 || yy < 2 || xx >= 398 || yy >= 298; const size_t i = size_t(yy) * 400 + xx;
					if (imRing) { ring++; ringMagenta += (mit[i] & 0xFFFFFF) == MAGENTA; } else { innenAlle++; innenGleich += mit[i] == ohne[i]; }
				}
				pruefe(ring == 400 * 300 - 396 * 296 && ringMagenta == ring, "Linsen-Rahmen: genau 2 Pixel breit, jedes der " + std::to_string(ring) + " Randpixel ist Magenta (Fokus-Rahmen-Standard)");
				pruefe(innenGleich == innenAlle, "Linsen-Rahmen: innen bleibt jedes Pixel unverändert (" + std::to_string(innenGleich) + " von " + std::to_string(innenAlle) + ")");
				pruefe(anzFarbeB(ohne, MAGENTA) == 0 && (bei(mit, 400, 1, 150) & 0xFFFFFF) == MAGENTA && (ohne[size_t(150) * 400 + 1] & 0xFFFFFF) != MAGENTA && (mit[size_t(150) * 400 + 2] & 0xFFFFFF) == (ohne[size_t(150) * 400 + 2] & 0xFFFFFF),
					"Gegenprobe Linsen-Rahmen: ohne Rahmen kein Magenta; Pixel 1 gehört zum Rahmen, Pixel 2 nicht mehr");
				lm_setzeFokusRahmenAussehen(0x00FFFF, 9);
				auto cyan = lauf2(lx, ly, 4, 0, 0, keineMaus, 0);
				lm_setzeFokusRahmenAussehen(0xFF00FF, 4);
				size_t ringCyan = 0; for (int yy = 0; yy < 300; yy++) for (int xx = 0; xx < 400; xx++) if (xx < 2 || yy < 2 || xx >= 398 || yy >= 298) ringCyan += (cyan[size_t(yy) * 400 + xx] & 0xFFFFFF) == 0x00FFFF;
				pruefe(ringCyan == ring && anzFarbeB(cyan, MAGENTA) == 0, "Linsen-Rahmen: nimmt die Farbe des Fokus-Rahmens an (Cyan), die Dicke bleibt 2 (Fokus-Rahmen-Dicke 9 wirkt nicht)");
				auto inv = lauf2(lx, ly, 4, 1, 0, keineMaus, 0);
				size_t ringInv = 0; for (int yy = 0; yy < 300; yy++) for (int xx = 0; xx < 400; xx++) if (xx < 2 || yy < 2 || xx >= 398 || yy >= 298) ringInv += (inv[size_t(yy) * 400 + xx] & 0xFFFFFF) == MAGENTA;
				pruefe(ringInv == ring, "Linsen-Rahmen: der Filter (invertiert) färbt ihn nicht um");
				mLinsenRahmen = false;
				pruefe(lauf2(lx, ly, 4, 0, 0, keineMaus, 0) == ohne, "Nach dem Ausschalten ist das Bild wieder pixelgleich ohne Rahmen");
			});

			// Übersicht im Vollbild: ganzer Bildschirm 1-fach, Rahmen 3 Pixel innen am Rand des Lupen-Ausschnitts, sonst pixelgleich zum 1-fach-Bild
			{
				mLinsenRahmen = false;
				const auto basis1 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				UebersichtRahmen u = uebersichtRahmen(float(B), float(H), float(B), float(H), 4, 400, 300, 1.0f);
				mUebAktiv = true; mUebRand = false; mUebL = u.l; mUebO = u.o; mUebR = u.r; mUebU = u.u;
				const auto mitU = lauf(0, 0, 1, 0, 0, 0, keineMaus, L"uebersicht-rahmen");
				size_t ring = 0, ringMagenta = 0, restGleich = 0, restAlle = 0;
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const bool imRahmen = xx >= u.l && xx < u.r && yy >= u.o && yy < u.u;
					const bool imRing = imRahmen && !(xx >= u.l + 3 && xx < u.r - 3 && yy >= u.o + 3 && yy < u.u - 3);
					const size_t i = size_t(yy) * B + xx;
					if (imRing) { ring++; ringMagenta += (mitU[i] & 0xFFFFFF) == MAGENTA; } else { restAlle++; restGleich += mitU[i] == basis1[i]; }
				}
				pruefe(ring == 200 * 150 - 194 * 144 && ringMagenta == ring, "Übersicht: Rahmen um den Ausschnitt (300, 225, 500, 375), 3 Pixel breit, jedes der " + std::to_string(ring) + " Rahmenpixel ist Magenta");
				pruefe(restGleich == restAlle, "Übersicht: der Bildschirm ist 1-fach und außerhalb des Rahmens pixelgleich zum 1-fach-Bild (" + std::to_string(restGleich) + " von " + std::to_string(restAlle) + ")");
				pruefe(anzFarbeB(basis1, MAGENTA) == 0 && mitU != basis1, "Gegenprobe: das 1-fach-Bild ohne Übersicht hat keinen Rahmen");
				UebersichtRahmen u2 = uebersichtRahmen(float(B), float(H), float(B), float(H), 4, 100, 100, 1.0f);
				mUebL = u2.l; mUebO = u2.o; mUebR = u2.r; mUebU = u2.u;
				const auto mitU2 = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				pruefe(mitU2 != mitU && (mitU2[size_t(225) * B + 300] & 0xFFFFFF) != MAGENTA && (mitU2[size_t(30) * B + 1] & 0xFFFFFF) == MAGENTA,
					"Gegenprobe: bei anderem Mauspunkt wandert der Rahmen (alte Stelle frei, neuer Rahmen links am Rand)");
				mUebAktiv = false;
				pruefe(lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr) == basis1, "Nach dem Ausschalten der Übersicht ist das Bild wieder pixelgleich zum 1-fach-Bild");
			}

			// Übersicht in einem Streifen 320x600: verkleinert (Maßstab 0,4), unterhalb des Bildschirmbilds dunkel (0x202020)
			mitAusgabe(320, 600, "die verkleinerte Übersicht", [&](auto lauf2) {
				const float m = uebersichtMassstab(float(B), float(H), 320, 600);
				UebersichtRahmen u = uebersichtRahmen(float(B), float(H), 320, 600, 4, 400, 300, m);
				mUebAktiv = true; mUebL = u.l; mUebO = u.o; mUebR = u.r; mUebU = u.u;
				mUebRand = false; auto ohneRand = lauf2(0, 0, m, 0, 0, keineMaus, 0);
				mUebRand = true;  auto mitRand = lauf2(0, 0, m, 0, 0, keineMaus, 0);
				size_t unten = 0, untenDunkel = 0, untenDunkelOhne = 0, obenGleich = 0, obenAlle = 0, ring = 0, ringMagenta = 0;
				for (int yy = 0; yy < 600; yy++) for (int xx = 0; xx < 320; xx++) {
					const size_t i = size_t(yy) * 320 + xx;
					if (yy >= 240) { unten++; untenDunkel += (mitRand[i] & 0xFFFFFF) == 0x202020; untenDunkelOhne += (ohneRand[i] & 0xFFFFFF) == 0x202020; }
					else { obenAlle++; obenGleich += mitRand[i] == ohneRand[i]; }
					const bool imRahmen = xx >= u.l && xx < u.r && yy >= u.o && yy < u.u;
					if (imRahmen && !(xx >= u.l + 3 && xx < u.r - 3 && yy >= u.o + 3 && yy < u.u - 3)) { ring++; ringMagenta += (mitRand[i] & 0xFFFFFF) == MAGENTA; }
				}
				pruefe(untenDunkel == unten, "Übersicht verkleinert: alles unter dem Bildschirmbild (Zeilen 240 bis 599) ist genau 0x202020 (" + std::to_string(untenDunkel) + " von " + std::to_string(unten) + ")");
				pruefe(untenDunkelOhne < unten / 100, "Gegenprobe: ohne die dunkle Fläche steht dort nur das Randpixel-Muster des Bildschirms (" + std::to_string(untenDunkelOhne) + " dunkelgraue Pixel)");
				pruefe(obenGleich == obenAlle, "Übersicht verkleinert: das Bildschirmbild darüber ist unverändert");
				pruefe(ring > 400 && ringMagenta == ring, "Übersicht verkleinert: der Rahmen (144, 90, 176, 150) ist Magenta (" + std::to_string(ringMagenta) + " von " + std::to_string(ring) + " Pixeln)");
				// Bildschirmbild ist wirklich 0,4-fach: Pixel (100, 100) zeigt Quelle (250, 250)
				pruefe(bei(mitRand, 320, 100, 100) == (quelle[size_t(int(100.5f / m)) * B + int(100.5f / m)] | 0xFF000000), "Übersicht verkleinert: Ausgabe-Pixel (100, 100) zeigt das Quellpixel (251, 251)");
				mUebAktiv = false; mUebRand = false;
			});
			mLinsenRahmen = false; mUebAktiv = false; mUebRand = false;
			pruefe(lauf(ox, oy, z, 0, 0, 0, keineMaus, nullptr) == aus, "Nach den Etappe-B-Prüfungen ist die Vollbild-Ausgabe wieder pixelgleich zum ersten Zoom-4-Bild");
		}

		// 6b. Schnellstart: die schlanke Fassung von psLupe (ohne kantenscharf) zeichnet bitgleich wie die volle; bis die schweren Shader da sind, wird
		// "kantenscharf" bikubisch gezeichnet. Dazu der Shader-Zwischenspeicher (Schlüssel, Datei, beschädigte Dateien) mit Gegenproben.
		{
			UebersetzEingabe ein; ein.quelltext = "#define KS_S " + std::to_string(SR_S) + "\n" + SHADER;
			ein.quellHash1 = fnv64(ein.quelltext.data(), ein.quelltext.size());
			ein.quellHash2 = fnv64(ein.quelltext.data(), ein.quelltext.size(), 0xCBF29CE484222325ull ^ 0x5851F42D4C957F2Dull);
			ein.zwischenspeicher = false;
			const UebersetzAuftrag aS{ S_PS_LUPE_SCHLANK, "psLupe", "psLupe", "ps_5_0", true };
			const UebersetzAuftrag aV{ S_PS_LUPE, "psLupe", "psLupe", "ps_5_0", false };
			UebersetzErgebnis rs = shaderUebersetzen(ein, aS), rv = shaderUebersetzen(ein, aV);
			pruefe(SUCCEEDED(rs.hr) && SUCCEEDED(rv.hr), "Schnellstart: schlanke und volle psLupe lassen sich übersetzen");
			pruefe(rs.code.size() > 0 && rs.code.size() < rv.code.size(), "Schnellstart: die schlanke Fassung ist wirklich kleiner (" + std::to_string(rs.code.size()) + " statt " + std::to_string(rv.code.size()) + " Bytes)");
			zeile("       psLupe übersetzt: schlank " + txt(rs.ms) + " ms, voll " + txt(rv.ms) + " ms");
			ID3D11PixelShader* schlank = nullptr;
			if (SUCCEEDED(rs.hr)) mGeraet->CreatePixelShader(rs.code.data(), rs.code.size(), nullptr, &schlank);
			if (schlank) {
				int gleichAnz = 0, anz = 0; bool ksAnders = false;
				for (int fi = 0; fi < LM_FILTER_ANZAHL; fi++) for (int gl = 0; gl < 3; gl++) {
					const auto voll = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
					ID3D11PixelShader* vollPs = mPsLupe; mPsLupe = schlank;
					const auto schl = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
					mPsLupe = vollPs;
					anz++; gleichAnz += voll == schl;
				}
				pruefe(gleichAnz == anz, "Schnellstart: schlanke psLupe zeichnet bitgleich wie die volle (5 Filter x 3 Glättungen, " + std::to_string(gleichAnz) + " von " + std::to_string(anz) + ")");
				{ // kantenscharf, solange nicht bereit: sieht aus wie bikubisch; Gegenprobe: bereit sieht es anders aus
					const auto ks = lauf(ox, oy, z, 0, 3, 1.0f, maus, nullptr);
					const auto bikub = lauf(ox, oy, z, 0, 2, 1.0f, maus, nullptr);
					const bool vorher = mKsBereit; ID3D11PixelShader* vollPs = mPsLupe;
					mPsLupe = schlank; mKsBereit = false;
					const auto ksFallback = lauf(ox, oy, z, 0, 3, 1.0f, maus, nullptr);
					const auto smartFallback = lauf(ox, oy, z, 4, 2, 1.0f, maus, nullptr);
					ID3D11PixelShader* foto = mPsFoto; mPsFoto = nullptr;
					const auto smartOhneFoto = lauf(ox, oy, z, 4, 2, 1.0f, maus, nullptr);
					const auto normal = lauf(ox, oy, z, 0, 2, 1.0f, maus, nullptr);
					mPsFoto = foto; mPsLupe = vollPs; mKsBereit = vorher;
					ksAnders = ks != bikub;
					pruefe(ksFallback == bikub, "Schnellstart: kantenscharf ohne fertige schwere Shader sieht aus wie bikubisch");
					pruefe(ksAnders, "Gegenprobe Schnellstart: mit fertigen Shadern ist kantenscharf NICHT bikubisch");
					pruefe(smartOhneFoto == normal, "Schnellstart: smarte Invertierung ohne fertige Foto-Vorstufe zeichnet wie normal (kein Müll)");
					pruefe(smartFallback != normal, "Gegenprobe Schnellstart: mit Foto-Vorstufe unterscheidet sich die smarte Invertierung vom Normalbild");
				}
				schlank->Release();
			} else pruefe(false, "Schnellstart: schlanker Shader lässt sich anlegen");

			{ // Mini-Fassung (allererster Start ohne Zwischenspeicher): ohne Säume-entfernen; mit "Säume entfernen aus" bitgleich zur vollen
				const UebersetzAuftrag aM{ S_PS_LUPE_MINI, "psLupe", "psLupe", "ps_5_0", 2 };
				UebersetzErgebnis rm = shaderUebersetzen(ein, aM);
				pruefe(SUCCEEDED(rm.hr), "Schnellstart: Mini-psLupe lässt sich übersetzen");
				zeile("       psLupe Mini: " + txt(rm.ms) + " ms, " + std::to_string(rm.code.size()) + " Bytes (schlank " + txt(rs.ms) + " ms, voll " + txt(rv.ms) + " ms)");
				ID3D11PixelShader* mini = nullptr;
				if (SUCCEEDED(rm.hr)) mGeraet->CreatePixelShader(rm.code.data(), rm.code.size(), nullptr, &mini);
				if (mini) {
					lm_setzeSchriftEntfaerben(0);
					int gl2 = 0, an2 = 0;
					for (int fi = 0; fi < 4; fi++) for (int gl = 0; gl < 3; gl++) {
						const auto voll = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
						ID3D11PixelShader* vollPs = mPsLupe; mPsLupe = mini;
						const auto mi = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
						mPsLupe = vollPs; an2++; gl2 += voll == mi;
					}
					lm_setzeSchriftEntfaerben(1);
					pruefe(gl2 == an2, "Schnellstart: Mini-psLupe zeichnet mit Säume-entfernen aus bitgleich wie die volle (4 Filter x 3 Glättungen, " + std::to_string(gl2) + " von " + std::to_string(an2) + ")");
					mini->Release();
				}
			}

			{ // Früh-Ausstieg beim Entfärben (ENT_FRUEH, schneller bei grauem Text und grauen Flächen): Ergebnis bitgleich zur Rechnung ohne Früh-Ausstieg
				UebersetzEingabe e0 = ein; e0.makros.push_back({ "ENT_FRUEH", "0" }); e0.makroText = "ENT_FRUEH=0";
				UebersetzErgebnis r0 = shaderUebersetzen(e0, aV);
				ID3D11PixelShader* ohne = nullptr;
				if (SUCCEEDED(r0.hr)) mGeraet->CreatePixelShader(r0.code.data(), r0.code.size(), nullptr, &ohne);
				if (ohne) {
					int gl3 = 0, an3 = 0;
					for (int fi = 0; fi < 4; fi++) for (int gl = 0; gl < 3; gl++) {
						const auto mit = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
						ID3D11PixelShader* vollPs = mPsLupe; mPsLupe = ohne;
						const auto oh = lauf(ox, oy, z, fi, gl, 1.0f, maus, nullptr);
						mPsLupe = vollPs; an3++; gl3 += mit == oh;
					}
					pruefe(gl3 == an3, "Entfärben: Früh-Ausstieg bei grauen Pixeln ändert kein Pixel (4 Filter x 3 Glättungen bitgleich, " + std::to_string(gl3) + " von " + std::to_string(an3) + ")");
					pruefe(rv.code != r0.code, "Gegenprobe Entfärben: der Shader mit Früh-Ausstieg ist wirklich ein anderer (anderer Bytecode als ohne)");
					ohne->Release();
				} else pruefe(false, "Entfärben: Shader ohne Früh-Ausstieg lässt sich anlegen");
			}

			// Schlüssel
			ShaderSchluessel k0 = shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, "", false);
			pruefe(k0.hex() == shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, "", false).hex(), "Zwischenspeicher: derselbe Eingang ergibt denselben Schlüssel");
			pruefe(k0.hex() != shaderSchluessel(ein.quellHash1 ^ 1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, "", false).hex() &&
				k0.hex() != shaderSchluessel(ein.quellHash1, ein.quellHash2 ^ 1, "psZeiger", "ps_5_0", ein.flags, "", false).hex(), "Zwischenspeicher: anderer Quelltext (Hash) ergibt anderen Schlüssel");
			pruefe(k0.hex() != shaderSchluessel(ein.quellHash1, ein.quellHash2, "psRahmen", "ps_5_0", ein.flags, "", false).hex(), "Zwischenspeicher: anderer Eintrittspunkt ergibt anderen Schlüssel");
			pruefe(k0.hex() != shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags ^ D3DCOMPILE_SKIP_OPTIMIZATION, "", false).hex(), "Zwischenspeicher: andere Flags ergeben anderen Schlüssel");
			pruefe(k0.hex() != shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, "KS_C=2", false).hex(), "Zwischenspeicher: andere Makros ergeben anderen Schlüssel");
			pruefe(k0.hex() != shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, "", true).hex(), "Zwischenspeicher: schlanke Fassung hat anderen Schlüssel als die volle");

			// Datei: schreiben, lesen, beschädigen
			std::wstring alterOrdner; { std::lock_guard<std::mutex> g(gShaderSperre); alterOrdner = gShaderOrdner; }
			const std::wstring cso = ordner + L"\\cso";
			{ // alte Reste weg
				WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((cso + L"\\*").c_str(), &fd);
				if (fh != INVALID_HANDLE_VALUE) { do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((cso + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(fh, &fd)); FindClose(fh); }
			}
			lm_setzeShaderOrdner(cso.c_str());
			ein.zwischenspeicher = true;
			const UebersetzAuftrag aZ{ S_PS_ZEIGER, "psZeiger", "psZeiger", "ps_5_0", false };
			auto dateiPfad = [&](const UebersetzEingabe& e) { const std::string h = shaderSchluessel(e.quellHash1, e.quellHash2, "psZeiger", "ps_5_0", e.flags, e.makroText, false).hex(); return cso + L"\\" + std::wstring(h.begin(), h.end()) + L".cso"; };
			const UebersetzErgebnis r1 = shaderUebersetzen(ein, aZ);
			pruefe(SUCCEEDED(r1.hr) && r1.quelle == 'u', "Zwischenspeicher: erster Start übersetzt wirklich");
			pruefe(GetFileAttributesW(dateiPfad(ein).c_str()) != INVALID_FILE_ATTRIBUTES, "Zwischenspeicher: die .cso-Datei liegt im Ordner");
			const UebersetzErgebnis r1b = shaderUebersetzen(ein, aZ);
			pruefe(r1b.quelle == 's' && r1b.code == r1.code, "Zwischenspeicher: zweiter Aufruf kommt aus dem Arbeitsspeicher, gleiche Bytes");
			{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher.clear(); }
			const UebersetzErgebnis r2 = shaderUebersetzen(ein, aZ);
			pruefe(r2.quelle == 'p' && r2.code == r1.code, "Zwischenspeicher: neuer Prozess (Speicher leer) lädt von der Platte, Bytes identisch zum Übersetzten");
			{ // Gegenprobe: anderer Quelltext findet die Datei nicht (neuer Schlüssel, wird neu übersetzt)
				UebersetzEingabe e2 = ein; e2.quelltext += "\n// anderer Quelltext\n";
				e2.quellHash1 = fnv64(e2.quelltext.data(), e2.quelltext.size()); e2.quellHash2 = fnv64(e2.quelltext.data(), e2.quelltext.size(), 0xCBF29CE484222325ull ^ 0x5851F42D4C957F2Dull);
				const UebersetzErgebnis r3 = shaderUebersetzen(e2, aZ);
				pruefe(r3.quelle == 'u' && dateiPfad(e2) != dateiPfad(ein), "Gegenprobe Zwischenspeicher: anderer Quelltext -> andere Datei, es wird neu übersetzt");
			}
			// beschädigte Dateien: jede wird ignoriert, neu übersetzt, die Datei ist danach wieder heil
			const std::wstring dp = dateiPfad(ein);
			auto datei = [&](std::vector<uint8_t>& d, bool lesen) {
				if (lesen) { d.clear(); HANDLE h = CreateFileW(dp.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return; DWORD n = GetFileSize(h, nullptr); d.resize(n); ReadFile(h, d.data(), n, &n, nullptr); CloseHandle(h); }
				else { HANDLE h = CreateFileW(dp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return; DWORD n; if (!d.empty()) WriteFile(h, d.data(), DWORD(d.size()), &n, nullptr); CloseHandle(h); }
			};
			std::vector<uint8_t> heil; datei(heil, true);
			const char* namen[] = { "ein Byte in der Mitte verändert", "abgeschnitten", "leere Datei", "Datei voller Müll", "falsche Magie", "Schlüssel im Kopf verändert" };
			int ignoriert = 0;
			for (int art = 0; art < 6; art++) {
				std::vector<uint8_t> d = heil;
				if (art == 0) d[sizeof(CsoKopf) + d.size() / 4] ^= 0x5A;
				else if (art == 1) d.resize(d.size() - 20);
				else if (art == 2) d.clear();
				else if (art == 3) d.assign(300, 0xAB);
				else if (art == 4) d[0] = 'X';
				else d[8] ^= 1;
				datei(d, false);
				{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher.clear(); }
				std::vector<uint8_t> probe;
				const bool lesbar = csoLesen(dp, shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, ein.makroText, false), probe);
				const UebersetzErgebnis r4 = shaderUebersetzen(ein, aZ);
				std::vector<uint8_t> nachher;
				const bool wiederHeil = csoLesen(dp, shaderSchluessel(ein.quellHash1, ein.quellHash2, "psZeiger", "ps_5_0", ein.flags, ein.makroText, false), nachher);
				const bool ok = !lesbar && r4.quelle == 'u' && SUCCEEDED(r4.hr) && r4.code == r1.code && wiederHeil && nachher == r1.code;
				ignoriert += ok;
				if (!ok) zeile("       Beschädigung nicht richtig behandelt: " + std::string(namen[art]));
			}
			pruefe(ignoriert == 6, "Zwischenspeicher: 6 Arten beschädigter Dateien werden ignoriert, neu übersetzt und die Datei ersetzt (" + std::to_string(ignoriert) + " von 6)");
			{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderSpeicher.clear(); }
			pruefe(shaderUebersetzen(ein, aZ).quelle == 'p', "Gegenprobe Zwischenspeicher: nach der Reparatur kommt die Datei wieder von der Platte");
			{ // Shader-Paket (Secure Mode): vorübersetzt, nur gelesen, schreibt nichts
				const std::wstring pak = ordner + L"\\paket", leer = ordner + L"\\paket-leer";
				ordnerAnlegen(pak); ordnerAnlegen(leer);
				auto zaehle = [](const std::wstring& o) { int n = 0; WIN32_FIND_DATAW fd; HANDLE fh = FindFirstFileW((o + L"\\*").c_str(), &fd); if (fh == INVALID_HANDLE_VALUE) return 0; do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) n++; } while (FindNextFileW(fh, &fd)); FindClose(fh); return n; };
				{ WIN32_FIND_DATAW fd; for (const std::wstring& o : { pak, leer }) { HANDLE fh = FindFirstFileW((o + L"\\*").c_str(), &fd); if (fh != INVALID_HANDLE_VALUE) { do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((o + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(fh, &fd)); FindClose(fh); } } }
				const int erzeugt = lm_erzeugeShaderPaket(pak.c_str());
				int erwartet = 0; { std::vector<std::string> k; for (int art = 0; art < 3; art++) { int e0; for (const auto& a : Maschine::shaderAuftraege(art == 0, art == 2, e0)) { UebersetzEingabe e1 = Maschine::shaderEingabe(false); const std::string h = shaderSchluessel(e1.quellHash1, e1.quellHash2, a.eintritt, a.ziel, e1.flags, e1.makroText, a.variante, true).hex(); if (std::find(k.begin(), k.end(), h) == k.end()) k.push_back(h); } } erwartet = int(k.size()); }
				pruefe(erzeugt == erwartet && erzeugt > 20 && zaehle(pak) == erzeugt, "Shader-Paket: alle Fassungen (auch Feature-Level 10) sind als .cso erzeugt (" + std::to_string(erzeugt) + " Dateien)");
				lm_setzeShaderPaket(pak.c_str(), 1);
				lm_setzeShaderOrdner(leer.c_str());   // wirkt wegen "nur lesen" nicht
				lm_setzeShaderPaket(pak.c_str(), 1);
				int aus_paket = 0, gesamt = 0; double summeMs = 0; bool gleich = true;
				UebersetzEingabe e2 = Maschine::shaderEingabe(false);
				for (int art = 0; art < 3; art++) { int e0; for (const auto& a : Maschine::shaderAuftraege(art == 0, art == 2, e0)) {
					const UebersetzErgebnis rp = shaderUebersetzen(e2, a); gesamt++; aus_paket += rp.quelle != 'u'; summeMs += rp.ms;
					if (rp.quelle == 'p') { UebersetzEingabe e3 = e2; e3.zwischenspeicher = false; if (a.eintritt == "psZeiger" && a.variante == 0 && a.ziel == "ps_5_0") gleich = shaderUebersetzen(e3, a).code == rp.code; } } }
				pruefe(aus_paket == gesamt && zaehle(leer) == 0, "Shader-Paket: Start mit nur lesbarem Paket holt alle " + std::to_string(gesamt) + " Shader aus dem Paket, nichts wird geschrieben");
				pruefe(summeMs < 1500 && gleich, "Shader-Paket: alle Shader in unter 1,5 s geladen (" + txt(summeMs) + " ms), Bytes gleich dem Übersetzten");
				// Gegenprobe: ohne Paket, nur lesen -> es muss übersetzt werden, und trotzdem wird nichts geschrieben
				lm_setzeShaderPaket(nullptr, 1);
				lm_setzeShaderOrdner(leer.c_str());
				const UebersetzErgebnis rg = shaderUebersetzen(e2, aZ);
				pruefe(rg.quelle == 'u' && zaehle(leer) == 0, "Gegenprobe Shader-Paket: ohne Paket wird übersetzt, im Nur-Lesen-Betrieb entsteht trotzdem keine Datei");
				// Gegenprobe: ohne "nur lesen" wird dagegen geschrieben
				lm_setzeShaderPaket(nullptr, 0);
				lm_setzeShaderOrdner(leer.c_str());
				shaderUebersetzen(e2, aZ);
				pruefe(zaehle(leer) == 1, "Gegenprobe Shader-Paket: ohne Nur-Lesen schreibt der Zwischenspeicher wie bisher");
				// Paket mit anderem Quelltext (anderer Schlüssel) wird nicht angenommen
				lm_setzeShaderPaket(pak.c_str(), 1);
				UebersetzEingabe e4 = e2; e4.quelltext += "\n// anderer Quelltext\n";
				e4.quellHash1 = fnv64(e4.quelltext.data(), e4.quelltext.size()); e4.quellHash2 = fnv64(e4.quelltext.data(), e4.quelltext.size(), 0xCBF29CE484222325ull ^ 0x5851F42D4C957F2Dull);
				pruefe(shaderUebersetzen(e4, aZ).quelle == 'u', "Gegenprobe Shader-Paket: Paket zu anderem Quelltext wird nicht benutzt");
				lm_setzeShaderPaket(nullptr, 0);
			}
			lm_setzeShaderOrdner(alterOrdner.c_str());
		}

		{ // Zoom-1-Ruhe (16.12.2026): Entscheidung (reine Funktion) und Auflage = genau das, was die Shader bei 1-fach über das Bild malen
			RuheLage r0;
			pruefe(zoom1Ruhe(r0), "Zoom-1-Ruhe: Vollbild 1-fach, Filter normal, Farben neutral, Zeiger wie der echte -> die Lupe ruht");
			int gegen = 0, faelle = 0;
			auto nein = [&](const std::function<void(RuheLage&)>& f) { RuheLage x; f(x); faelle++; if (!zoom1Ruhe(x)) gegen++; };
			nein([](RuheLage& x) { x.zoom = 1.25f; }); nein([](RuheLage& x) { x.art = 1; }); nein([](RuheLage& x) { x.art = 5; }); nein([](RuheLage& x) { x.uebersicht = true; });
			nein([](RuheLage& x) { x.eingefroren = true; }); nein([](RuheLage& x) { x.einfrierKaesten = true; }); nein([](RuheLage& x) { x.filter = LM_FILTER_INVERTIERT; });
			nein([](RuheLage& x) { x.filter = LM_FILTER_SMART; }); nein([](RuheLage& x) { x.filter = LM_FILTER_ZWEIFARBIG; }); nein([](RuheLage& x) { x.farbeNeutral = false; });
			nein([](RuheLage& x) { x.toenStaerke = 0.3f; }); nein([](RuheLage& x) { x.zeigerGroesse = 2.0f; }); nein([](RuheLage& x) { x.zeigerFarbeStandard = false; });
			nein([](RuheLage& x) { x.zlokArt = 1; }); nein([](RuheLage& x) { x.finder = true; }); nein([](RuheLage& x) { x.hinweis = true; });
			nein([](RuheLage& x) { x.lesezeileImBild = true; }); nein([](RuheLage& x) { x.bildAnforderung = true; }); nein([](RuheLage& x) { x.ohneErfassung = true; }); nein([](RuheLage& x) { x.abgeschaltet = true; });
			pruefe(gegen == faelle, "Gegenprobe Zoom-1-Ruhe: ändert die Lupe das Bild (Zoom > 1, angedockt, Übersicht, Einfrieren, Filter, Farben, Tönung, eigener Zeiger, Zeiger-Lokator/-Finder, Plakette, Lesezeile, Belegbild) oder ist sie abgeschaltet, ruht sie nicht (" + std::to_string(gegen) + " von " + std::to_string(faelle) + ")");
			{ RuheLage x; x.zeigerGroesse = 0.0f; RuheLage y; y.zeigerGroesse = 1.0f; pruefe(zoom1Ruhe(x) && zoom1Ruhe(y), "Zoom-1-Ruhe: eigener Zeiger aus oder in Normalgröße - der echte Zeiger genügt"); }
			// Auflage gegen die Shader: dreimal andere Arten von Fokus-Rahmen, Schreibmarke und Wort-Marke, je das GPU-Bild bei 1-fach gegen Grundbild + Auflage (Prozessor)
			const RECT altBs = mBildschirm; const int altB = mBreite, altH = mHoehe, altDpi = mBsDpi;
			mBildschirm = { 0, 0, B, H }; mBreite = B; mHoehe = H; mBsDpi = 96;
			RECT sRahmen; uint32_t sRF; float sRD; int sRA; { std::lock_guard<std::mutex> g(gRahmenSperre); sRahmen = gRahmenRect; sRF = gRahmenFarbe; sRD = gRahmenDicke; sRA = gRahmenArt; }
			RECT sMarke; int sMA; uint32_t sMF; float sMD; { std::lock_guard<std::mutex> g(gMarkeSperre); sMarke = gMarkeRect; sMA = gMarkeArt; sMF = gMarkeFarbe; sMD = gMarkeDicke; }
			RECT sWort; int sWA; uint32_t sWF; int sWD; { std::lock_guard<std::mutex> g(gWortSperre); sWort = gWortRect; sWA = gWortArt; sWF = gWortFarbe; sWD = gWortDeckkraft; }
			lm_setzeFokusRahmen(0, 0, 0, 0); lm_setzeSchreibmarke(0, 0, 0, 0); lm_setzeWortMarke(0, 0, 0, 0);
			const std::vector<uint32_t> grund = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
			struct AFall { int ra, ma, wa; RECT r, m, w; };
			const AFall af[3] = { { 0, 2, 1, { 60, 50, 300, 140 }, { 120, 200, 122, 222 }, { 330, 300, 420, 320 } },
			                      { 1, 3, 3, { 40, 260, 260, 380 }, { 500, 100, 502, 118 }, { 420, 420, 520, 440 } },
			                      { 2, 1, 2, { 300, 40, 560, 90 }, { 100, 400, 102, 430 }, { 600, 200, 700, 222 } } };
			int abweichend = 0, gemalt = 0, ausserhalb = 0, umrissOk = 1;
			for (const AFall& a : af) {
				lm_setzeFokusRahmenAussehen(0xFF00FF, 5); lm_setzeFokusRahmenArt(a.ra); lm_setzeFokusRahmen(a.r.left, a.r.top, a.r.right, a.r.bottom);
				lm_setzeSchreibmarkenAussehen(a.ma, 0x2080FF, 3); lm_setzeSchreibmarke(a.m.left, a.m.top, a.m.right, a.m.bottom);
				lm_setzeWortMarkenAussehen(a.wa, 0xFFEB3B, 40); lm_setzeWortMarke(a.w.left, a.w.top, a.w.right, a.w.bottom);
				const std::vector<uint32_t> gpu = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				const AuflageFormen fo = auflageFormenJetzt();
				const RECT u = auflageUmriss(fo, B, H);
				if (u.right <= u.left) { umrissOk = 0; continue; }
				const int ub = u.right - u.left, uh = u.bottom - u.top;
				std::vector<uint32_t> auf(size_t(ub) * uh, 0);
				auflageMalen(fo, auf.data(), ub, uh, u.left, u.top);
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const size_t i = size_t(yy) * B + xx;
					const bool drin = xx >= u.left && xx < u.right && yy >= u.top && yy < u.bottom;
					const uint32_t ap = drin ? auf[size_t(yy - u.top) * ub + (xx - u.left)] : 0;
					if (gpu[i] != grund[i]) { gemalt++; if (!drin) ausserhalb++; }
					const float rest = 1.0f - float(ap >> 24) / 255.0f;
					int maxD = 0;
					for (int k = 0; k < 3; k++) { const float c = float(kanal(ap, k)) + float(kanal(grund[i], k)) * rest; maxD = std::max(maxD, std::abs(int(c + 0.5f) - kanal(gpu[i], k))); }
					if (maxD > 2) abweichend++;
				}
			}
			pruefe(umrissOk && gemalt > 3000 && ausserhalb == 0, "Zoom-1-Ruhe, Auflage: alles, was die Shader bei 1-fach malen, liegt im Umriss der Auflage (" + std::to_string(gemalt) + " Pixel gemalt, " + std::to_string(ausserhalb) + " außerhalb)");
			pruefe(abweichend == 0, "Zoom-1-Ruhe, Auflage: Grundbild + Auflage (Prozessor) = Bild der Shader, 3 x Rahmen/Block/Unterstrich, Balken/Keile/Ring, Block/Unterstrich/Rahmen (" + std::to_string(abweichend) + " Pixel weichen um mehr als 2 Stufen ab)");
			{ // Gegenprobe: Auflage ohne Wort-Marke weicht ab (die Prüfung oben sieht also Unterschiede)
				AuflageFormen fo = auflageFormenJetzt(); fo.wort = false;
				const RECT u = auflageUmriss(fo, B, H); const int ub = std::max<int>(1, u.right - u.left), uh = std::max<int>(1, u.bottom - u.top);
				std::vector<uint32_t> auf(size_t(ub) * uh, 0); auflageMalen(fo, auf.data(), ub, uh, u.left, u.top);
				const std::vector<uint32_t> gpu = lauf(0, 0, 1, 0, 0, 0, keineMaus, nullptr);
				int ab2 = 0;
				for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < B; xx++) {
					const size_t i = size_t(yy) * B + xx; const bool drin = xx >= u.left && xx < u.right && yy >= u.top && yy < u.bottom;
					const uint32_t ap = drin ? auf[size_t(yy - u.top) * ub + (xx - u.left)] : 0; const float rest = 1.0f - float(ap >> 24) / 255.0f;
					int maxD = 0; for (int k = 0; k < 3; k++) maxD = std::max(maxD, std::abs(int(float(kanal(ap, k)) + float(kanal(grund[i], k)) * rest + 0.5f) - kanal(gpu[i], k)));
					if (maxD > 2) ab2++;
				}
				pruefe(ab2 > 100, "Gegenprobe Auflage: ohne die Wort-Marke weichen " + std::to_string(ab2) + " Pixel vom Shader-Bild ab");
			}
			lm_setzeFokusRahmenAussehen(sRF, sRD); lm_setzeFokusRahmenArt(sRA); lm_setzeFokusRahmen(sRahmen.left, sRahmen.top, sRahmen.right, sRahmen.bottom);
			lm_setzeSchreibmarkenAussehen(sMA, sMF, sMD); lm_setzeSchreibmarke(sMarke.left, sMarke.top, sMarke.right, sMarke.bottom);
			lm_setzeWortMarkenAussehen(sWA, sWF, sWD); lm_setzeWortMarke(sWort.left, sWort.top, sWort.right, sWort.bottom);
			mBildschirm = altBs; mBreite = altB; mHoehe = altH; mBsDpi = altDpi;
		}

		// 7. Tempo (nur Software-Grafik WARP, also langsamer als jede echte Grafikkarte).
		LARGE_INTEGER f, a, e; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
		for (int i = 0; i < 20; i++) lauf(ox + i, oy, z, 3, 2, 1.0f, maus, nullptr);
		QueryPerformanceCounter(&e);
		zeile("       Shader-Aufbau (Übersetzen aller Shader): " + txt(mShaderMs) + " ms");
		zeile("       Tempo mit WARP (ohne Grafikkarte): " + txt(1000.0 * double(e.QuadPart - a.QuadPart) / double(f.QuadPart) / 20) + " ms je Bild, 800x600, bikubisch + zweifarbig + Zeiger");

		freigeben(lager); freigeben(ziel); abbauen();
		schwacheHardwarePruefungen(pruefe, zeile); abbauen();   // Leistungswächter und Feature-Level-Rückfall (WARP)
		kantenMuster(ordner, pruefe, zeile);
		abbauen();
		schriftMasse(ordner, pruefe, zeile);
		abbauen();
		textNeuPruefung(ordner, pruefe, zeile);   // Text neu zeichnen (textneu-maschine.inc)
		abbauen();
		kachelPruefung(ordner, false, pruefe, zeile);   // Kachelspeicher: Bildgleichheit gegen den direkten Weg (kachelspeicher.inc)
		abbauen();
		zfPruefung(ordner, pruefe, zeile);        // Vektorzeiger (zeigerform.inc)
		lm_setzeSchriftEntfaerben(1);
		zeile(std::to_string(pruefungen - fehlschlaege) + " von " + std::to_string(pruefungen) + " Prüfungen bestanden.");
		HANDLE d = CreateFileW((ordner + L"\\selbsttest.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, "\xEF\xBB\xBF", 3, &n, nullptr); WriteFile(d, bericht.data(), DWORD(bericht.size()), &n, nullptr); CloseHandle(d); }
		return fehlschlaege;
	}

	// ---------- Schwache Hardware: Prüfungen des Leistungswächters und des Feature-Level-Rückfalls (alles unsichtbar, Software-Grafik WARP) ----------
	void schwacheHardwarePruefungen(const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		auto txt = [](double v, int n = 1) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
		const double B = 1000.0 / 60.0;
		// ---- A. Stufen und ihre Wirkung (reine Logik) ----
		{
			const QsKonfig k0 = qsKonfig(0, 3, 1, 4), k1 = qsKonfig(1, 3, 1, 4), k2 = qsKonfig(2, 3, 1, 4), k3 = qsKonfig(3, 3, 1, 4);
			pruefe(QS_MAX_STUFE == 3 && k0 == QsKonfig{ 3, 1, 4, false } && k1 == QsKonfig{ 3, 0, 4, true } && k2 == QsKonfig{ 2, 0, 4, true } && k3 == QsKonfig{ 1, 0, 0, false },
				"Qualitätsstufen (kantenscharf + Säume + smart): 0 wie gewählt, 1 Säume aus + Vorstufen selten, 2 bikubisch, 3 bilinear + normal (seit 09.11. keine Stufe \"aus\" mehr)");
			pruefe(qsKonfig(1, 2, 0, 0) == qsKonfig(0, 2, 0, 0) && qsKonfig(2, 2, 0, 0) == qsKonfig(0, 2, 0, 0) && !(qsKonfig(3, 2, 0, 0) == qsKonfig(0, 2, 0, 0)),
				"Gegenprobe Qualitätsstufen: bei bikubisch ohne Säume ändern die Stufen 1 und 2 nichts, erst Stufe 3 (bilinear)");
			pruefe(qsNaechsteStufe(0, +1, 2, 0, 0) == 3 && qsNaechsteStufe(3, -1, 2, 0, 0) == 0 && qsNaechsteStufe(0, +1, 0, 0, 0) == 0 && qsNaechsteStufe(4, +1, 3, 1, 4) == 4 && qsNaechsteStufe(0, -1, 3, 1, 4) == 0,
				"Qualitätsstufen: wirkungslose Stufen werden übersprungen (0 -> 3 bei bikubisch), zurück zur kleinsten Nummer, bei 'aus' gibt es nichts Leichteres, an den Enden bleibt es stehen");
			pruefe(qsKonfig(1, 3, 1, 0).vorstufeSelten && !qsKonfig(1, 2, 1, 0).vorstufeSelten && qsKonfig(1, 2, 1, 0).entfaerben == 0 && qsKonfig(1, 2, 1, 4).vorstufeSelten && !qsKonfig(3, 3, 1, 4).vorstufeSelten,
				"Qualitätsstufen: 'Vorstufen selten' nur, solange es eine Vorstufe gibt (kantenscharf oder smart)");
		}
		// ---- B. Entscheidungslogik in simulierten Läufen (Bildfolge wie bei 60 Hz: ein Bild dauert so viele ganze Bildwechsel, wie die Kosten brauchen) ----
		struct Lauf { QsZustand z; double t = 0; std::vector<std::pair<double, int>> verlauf; uint32_t zufall = 4711; };
		auto schritt = [&](Lauf& l, double kosten, int g, int e, int f) { // ein Bild mit diesen Kosten
			l.zufall = l.zufall * 1664525u + 1013904223u;
			const double c = kosten * (0.92 + 0.16 * double(l.zufall >> 8 & 0xFFFF) / 65535.0);   // +-8 % Schwankung
			const double periode = std::max(B, std::ceil(c / B - 1e-9) * B);
			l.t += periode;
			const int alt = l.z.stufe;
			qsSchritt(l.z, QsEingabe{ c, periode, B, l.t }, g, e, f);
			if (l.z.stufe != alt) l.verlauf.push_back({ l.t, l.z.stufe });
			return periode;
		};
		auto lauf = [&](Lauf& l, double sekunden, int g, int e, int f, const std::function<double(double, int)>& kosten) { const double ende = l.t + sekunden * 1000.0; while (l.t < ende) schritt(l, kosten(l.t, l.z.stufe), g, e, f); };
		const double tabelle1[5] = { 30, 14, 7, 3, 2.5 };
		{ // Überlast: kantenscharf kostet 30 ms (Budget 16,7, Grenze 11,7): Stufe 1 (14) reicht nicht, Stufe 2 (7) schon
			Lauf l; lauf(l, 8, 3, 1, 4, [&](double, int s) { return tabelle1[s]; });
			const double tErreicht = l.verlauf.empty() ? 1e9 : l.verlauf.back().first;
			pruefe(l.z.stufe == 1 && l.z.wechsel == 1 && tErreicht < 4000,
				"Wächter Überlast: kantenscharf (30 ms, Budget " + txt(B) + ", jeder zweite Bildwechsel verpasst) -> Stufe 1 (14 ms, wieder pünktlich) nach " + txt(tErreicht / 1000.0) + " s mit " + std::to_string(l.z.wechsel) + " Wechsel; pünktliche Bilder gelten als genug, auch knapp am Budget");
			Lauf l2; lauf(l2, 60, 3, 1, 4, [&](double, int) { return 5.0; });
			pruefe(l2.z.stufe == 0 && l2.z.wechsel == 0, "Gegenprobe Wächter: bleiben die Kosten (5 ms) unter dem Limit, ändert er nichts (Stufe " + std::to_string(l2.z.stufe) + ", " + std::to_string(l2.z.wechsel) + " Wechsel in 60 s)");
			Lauf l3; lauf(l3, 60, 3, 1, 4, [&](double, int) { return 11.0; });   // knapp unter 70 % von 16,7 = 11,7
			pruefe(l3.z.wechsel == 0, "Gegenprobe Wächter: 11 ms (knapp unter dem Limit von " + txt(QS_ANTEIL_OBEN * B) + " ms) lösen nichts aus (" + std::to_string(l3.z.wechsel) + " Wechsel)");
		}
		{ // Dringend: unter 30 Bildern/s darf die Lupe nicht lange bleiben
			const double tab[5] = { 90, 45, 20, 5, 4 };
			Lauf l; lauf(l, 30, 3, 1, 4, [&](double, int s) { return tab[s]; });
			double tSchnellGenug = 1e9; for (auto& v : l.verlauf) if (tab[v.second] < 1000.0 / QS_MIN_BILDER_PRO_S) { tSchnellGenug = v.first; break; }
			pruefe(tSchnellGenug < 2000 && l.z.stufe == 3,
				"Wächter dringend: bei 90 ms je Bild (11 Bilder/s) ist nach " + txt(tSchnellGenug / 1000.0, 2) + " s eine Stufe über 30 Bildern/s erreicht (Grenze 2 s), Endstufe " + std::to_string(l.z.stufe));
			// Gegenprobe: mäßige Überlast (20 ms = 50 Bilder/s) ist nicht dringend: der Wächter wartet Wiederholung und Verweilzeit ab
			const double tab2[5] = { 20, 6, 4, 3, 2 };
			Lauf m; lauf(m, 10, 3, 1, 4, [&](double, int s) { return tab2[s]; });
			pruefe(m.z.stufe == 1 && m.verlauf.size() == 1 && m.verlauf[0].first >= 600,
				"Gegenprobe dringend: bei 20 ms (50 Bilder/s) wartet der Wächter erst Einschwingen und Wiederholung ab (Wechsel nach " + txt(m.verlauf.empty() ? -1 : m.verlauf[0].first / 1000.0, 2) + " s, frühestens 0,6 s)");
		}
		{ // Alles zu langsam: bis zur billigsten Stufe, dann stehen bleiben
			const double tab[5] = { 200, 150, 120, 100, 90 };
			Lauf l; lauf(l, 60, 3, 1, 4, [&](double, int s) { return tab[s]; });
			pruefe(l.z.stufe == QS_MAX_STUFE && l.z.wechsel == QS_MAX_STUFE, "Wächter: ist jede Stufe zu langsam, geht er bis zur billigsten (Stufe " + std::to_string(l.z.stufe) + ") und bleibt dort ohne Pendeln (" + std::to_string(l.z.wechsel) + " Wechsel)");
			// Befund D (09.11.): Zeiger beim Tippen aus, zurück bei Mausbewegung über 2 Pixel; Zittern um 1-2 Pixel holt ihn nicht zurück
			pruefe(!zeigerWiederDa(500, 300, 500, 300) && !zeigerWiederDa(502, 299, 500, 300) && zeigerWiederDa(503, 300, 500, 300) && zeigerWiederDa(500, 296, 500, 300),
				"Zeiger beim Tippen: bleibt aus bei 0-2 Pixel Zittern, kommt bei 3 Pixel Bewegung zurück (Gegenprobe)");
			// Befund B (09.11.): auf schwacher Grafik endete das bei "Glättung aus". Jetzt bleibt mindestens bilinear; wer selbst "aus" wählt, behält "aus".
			const int gEnde = qsKonfig(l.z.stufe, 3, 1, 4).glaettung, g2 = qsKonfig(QS_MAX_STUFE, 2, 1, 0).glaettung, g1 = qsKonfig(QS_MAX_STUFE, 1, 0, 0).glaettung, g0 = qsKonfig(QS_MAX_STUFE, 0, 0, 0).glaettung;
			pruefe(gEnde == 1 && g2 == 1 && g1 == 1 && g0 == 0, "Wächter senkt die Glättung nie bis \"aus\": billigste Stufe zeichnet bilinear (kantenscharf -> " + std::to_string(gEnde) + ", bikubisch -> " + std::to_string(g2) +
				", bilinear -> " + std::to_string(g1) + "); Gegenprobe: selbst gewähltes \"aus\" bleibt " + std::to_string(g0));
			Lauf n; lauf(n, 30, 0, 0, 0, [&](double, int) { return 40.0; });
			pruefe(n.z.stufe == 0 && n.z.wechsel == 0, "Gegenprobe Wächter: bei 'aus' ohne Filter gibt es nichts Leichteres - er bleibt auf Stufe 0 und stürzt nicht");
		}
		{ // Hysterese: Stufe 0 kostet knapp zu viel (12 ms), Stufe 1 viel weniger (6 ms): kein Pendeln, Rückkehr nur in langen Abständen
			const double tab[5] = { 12.5, 6, 4, 2, 1.5 };
			Lauf l; lauf(l, 120, 3, 1, 0, [&](double, int s) { return tab[s]; });
			int hoch = 0; double minAbstand = 1e9; double vorher = 0; int davor = 0;
			for (auto& v : l.verlauf) { if (v.second < davor) { hoch++; minAbstand = std::min(minAbstand, v.first - vorher); } vorher = v.first; davor = v.second; }
			pruefe(l.z.wechsel <= 8 && hoch <= 3 && (hoch == 0 || minAbstand >= QS_ERHOLEN_MIN_MS),
				"Wächter Hysterese: 120 s mit Stufe 0 knapp über dem Limit (12,5 ms): " + std::to_string(l.z.wechsel) + " Wechsel (höchstens 8), davon " + std::to_string(hoch) + " Rückkehr-Versuche (höchstens 3), jeder frühestens " + txt(QS_ERHOLEN_MIN_MS / 1000.0, 0) + " s nach dem vorigen Wechsel (kleinster Abstand " + txt(hoch ? minAbstand / 1000.0 : 0) + " s)");
			// Gegenprobe: ein Wächter ohne Gedächtnis und Wartezeit (schaltet sofort zurück, sobald es auf der leichten Stufe ruhig ist) pendelt in derselben Lage
			int stufe = 0, wechsel = 0; double t = 0; uint32_t zf = 99;
			while (t < 120000) {
				zf = zf * 1664525u + 1013904223u; const double c = tab[stufe] * (0.92 + 0.16 * double(zf >> 8 & 0xFFFF) / 65535.0);
				t += std::max(B, std::ceil(c / B - 1e-9) * B);
				if (c > QS_ANTEIL_OBEN * B && stufe < 1) { stufe++; wechsel++; } else if (c < QS_ANTEIL_OBEN * B && stufe > 0) { stufe--; wechsel++; }
			}
			pruefe(wechsel > 50, "Gegenprobe Hysterese: ohne Gedächtnis und Wartezeit pendelt dieselbe Lage " + std::to_string(wechsel) + "-mal in 120 s (der Wächter: " + std::to_string(l.z.wechsel) + ")");
		}
		{ // Erholung: Last fällt nach 30 s auf ein Drittel: langsam zurück bis Stufe 0, aber nicht sofort
			Lauf l; const double faktor0 = 1.0;
			lauf(l, 120, 3, 1, 4, [&](double t, int s) { return tabelle1[s] * (t < 30000 ? faktor0 : 0.3); });
			double tZurueck = 1e9, tErsteBesserung = 1e9;
			for (auto& v : l.verlauf) if (v.first > 30000) { tErsteBesserung = std::min(tErsteBesserung, v.first); if (v.second == 0) { tZurueck = v.first; break; } }
			pruefe(l.z.stufe == 0 && tErsteBesserung - 30000 >= 3000 && tZurueck - 30000 <= 60000,
				"Wächter Erholung: Last fällt nach 30 s auf 30 % -> erste Verbesserung " + txt((tErsteBesserung - 30000) / 1000.0) + " s danach (frühestens 3 s: langsam), Stufe 0 wieder " + txt((tZurueck - 30000) / 1000.0) + " s danach (höchstens 60 s)");
			Lauf g2; lauf(g2, 120, 3, 1, 4, [&](double, int s) { return tabelle1[s]; });   // Gegenprobe: bleibt die Last hoch, kehrt er nicht dauerhaft zurück und pendelt nicht
			pruefe(g2.z.stufe == 2 || g2.z.stufe == 1, "Gegenprobe Erholung: bleibt die Last hoch, bleibt es bei Stufe 1 oder 2 (Endstufe " + std::to_string(g2.z.stufe) + ")");
			pruefe(g2.z.wechsel <= 9, "Gegenprobe Erholung: gescheiterte Rückkehr-Versuche werden seltener (Wartezeit verdoppelt sich): " + std::to_string(g2.z.wechsel) + " Wechsel in 120 s, höchstens 9");
		}
		{ // Ausreißer: ein einzelnes teures Bild (Shader-Übersetzung, Fenster-Wechsel) ändert nichts; anhaltende Last schon
			Lauf l; lauf(l, 5, 3, 1, 4, [&](double, int) { return 4.0; });
			schritt(l, 200.0, 3, 1, 4);
			lauf(l, 20, 3, 1, 4, [&](double, int) { return 4.0; });
			pruefe(l.z.stufe == 0 && l.z.wechsel == 0, "Wächter Ausreißer: ein einzelnes Bild mit 200 ms ändert nichts (Stufe " + std::to_string(l.z.stufe) + ")");
			Lauf m; lauf(m, 5, 3, 1, 4, [&](double, int) { return 4.0; });
			for (int i = 0; i < 40; i++) schritt(m, 20.0, 3, 1, 4);
			pruefe(m.z.stufe >= 1, "Gegenprobe Ausreißer: 40 Bilder in Folge mit 20 ms schalten herunter (Stufe " + std::to_string(m.z.stufe) + ")");
		}
		{ // Present-Abstände: Bildwechsel wurden verpasst, obwohl die Kosten knapp unter dem Limit liegen
			QsZustand z; double t = 0; for (int i = 0; i < 80; i++) { t += 33.3; qsSchritt(z, QsEingabe{ 9.5, 33.3, B, t }, 3, 1, 0); }
			QsZustand z2; double t2 = 0; for (int i = 0; i < 80; i++) { t2 += B; qsSchritt(z2, QsEingabe{ 9.5, B, B, t2 }, 3, 1, 0); }
			pruefe(z.stufe >= 1 && z2.stufe == 0, "Wächter Present-Abstände: 9,5 ms Kosten mit verpassten Bildwechseln (Abstand 33 ms) schalten herunter (Stufe " + std::to_string(z.stufe) + "), dieselben Kosten ohne Verpasstes nicht (Stufe " + std::to_string(z2.stufe) + ")");
			QsZustand z3; double t3 = 0; for (int i = 0; i < 80; i++) { t3 += 400; qsSchritt(z3, QsEingabe{ 9.5, 400, B, t3 }, 3, 1, 0); }   // lange Pause zwischen zwei Bildern (Maus ruhte) ist kein Verpassen
			pruefe(z3.stufe == 0, "Gegenprobe Present-Abstände: lange Pausen zwischen den Bildern (400 ms, Maus ruhte) zählen nicht (Stufe " + std::to_string(z3.stufe) + ")");
			QsZustand z4; double t4 = 0; for (int i = 0; i < 600; i++) { t4 += B; qsSchritt(z4, QsEingabe{ 15.0, B, B, t4 }, 3, 1, 0); }   // Zeitstempel mit Warten auf den Bildpuffer
			QsZustand z5; double t5 = 0; for (int i = 0; i < 600; i++) { t5 += 2 * B; qsSchritt(z5, QsEingabe{ 15.0, 2 * B, B, t5 }, 3, 1, 0); }
			pruefe(z4.stufe == 0 && z5.stufe >= 1, "Wächter: 15 ms gemessen, aber jedes Bild pünktlich (Warten auf den Bildpuffer) -> keine Stufe (" + std::to_string(z4.stufe) + "); dieselben 15 ms mit verpasstem Bildwechsel -> herunter (Stufe " + std::to_string(z5.stufe) + ")");
		}
		// ---- C. Feature-Level-Rückfall und Wächter-Einbau mit Software-Grafik (WARP) ----
		{
			const int sg = gGlaettung.load(), se = gEntfaerben.load(), sf = gFilter.load(); const int sauto = gAutoQualitaet.load();
			const int W = 640, Hh = 400;
			std::vector<uint32_t> quelle(size_t(W) * Hh, 0xFFF4F4F4u);
			uint32_t zufall = 777; auto zuf = [&] { zufall = zufall * 1664525u + 1013904223u; return zufall >> 8; };
			for (int zl = 8; zl + 14 < Hh; zl += 18)
				for (int x = 8; x + 8 < W; ) { const int w = 3 + int(zuf() % 6), h = 6 + int(zuf() % 8); for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < w; xx++) quelle[size_t(zl + yy) * W + x + xx] = 0xFF202020u; x += w + 2 + int(zuf() % 4); }
			for (int yy = 0; yy < Hh; yy++) for (int xx = 0; xx < W; xx++) if (xx > 400 && yy > 250) quelle[size_t(yy) * W + xx] = 0xFF000000u | (uint32_t((xx - 400) * 255 / 240) << 16) | (uint32_t((yy - 250) * 255 / 150) << 8) | 0x60u;
			ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
			std::vector<uint32_t> bild(size_t(W) * Hh);
			auto neuesGeraet = [&](int testGeraet) -> HRESULT { // abbauen, Gerät mit dieser Vorgabe, Shader, Quelle, Ziel
				freigeben(lager); freigeben(ziel); abbauen();
				mBreite = W; mHoehe = Hh; mAusB = W; mAusH = Hh;
				mTestGeraet = testGeraet; HRESULT hr = geraetErzeugen(nullptr); mTestGeraet = -1;
				mShaderFehler.clear();
				if (SUCCEEDED(hr)) hr = shaderAufbauen(false);
				if (SUCCEEDED(hr)) hr = quelleAnlegen(quelle.data());
				D3D11_TEXTURE2D_DESC td{}; td.Width = W; td.Height = Hh; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
				if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
				if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
				td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
				if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
				return hr;
			};
			auto zeichne = [&](int filter, int glaettung, int entf, bool zeiger = false) -> const std::vector<uint32_t>& {
				lm_setzeSchriftEntfaerben(entf); lm_setzeLesezeile(L"", -1, -1);
				rendern(100.0f, 60.0f, 4.0f, POINT{ 130, 80 }, filter, glaettung, zeiger ? 1.0f : 0.0f, zeiger);
				mKontext->CopyResource(lager, ziel);
				D3D11_MAPPED_SUBRESOURCE ms;
				if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) { for (int yy = 0; yy < Hh; yy++) memcpy(&bild[size_t(yy) * W], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, W * 4); mKontext->Unmap(lager, 0); }
				return bild;
			};
			auto unterschied = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int schwelle) { // Anteil Pixel mit Abweichung > schwelle in einem Kanal
				size_t n = 0; for (size_t i = 0; i < a.size(); i++) { for (int s = 0; s < 24; s += 8) if (std::abs(int((a[i] >> s) & 255) - int((b[i] >> s) & 255)) > schwelle) { n++; break; } }
				return double(n) / double(a.size()); };
			const int FL11 = 0x10000, FL10 = 0x10000 | 0xA000, FL101 = 0x10000 | 0xA100;
			// Referenzbilder auf Feature-Level 11_0 (WARP)
			HRESULT hr = neuesGeraet(FL11);
			pruefe(SUCCEEDED(hr) && mFeatureLevel == D3D_FEATURE_LEVEL_11_0 && !mEinfach && mSoftware, "Feature-Level: WARP legt ein Gerät mit 11_0 an (volle Shader), 'einfach' ist aus");
			std::vector<uint32_t> r11[4][2], r11k, r11s, r11n, r11h;
			if (SUCCEEDED(hr)) {
				for (int gl = 0; gl < 3; gl++) { r11[gl][0] = zeichne(0, gl, 0); r11[gl][1] = zeichne(2, gl, 0); }
				r11k = zeichne(0, 3, 0); r11n = zeichne(0, 2, 0);
				r11s = zeichne(4, 2, 0); r11h = zeichne(5, 2, 0);
			}
			hr = neuesGeraet(FL10);
			const bool fl10 = SUCCEEDED(hr) && mFeatureLevel == D3D_FEATURE_LEVEL_10_0 && mEinfach && mPsLupe && mLupeStufe == 1 && !mPsFoto && !mKsBereit;
			pruefe(fl10, "Feature-Level 10_0: WARP legt ein 10_0-Gerät an, die einfache Fassung (ps_4_0) wird übersetzt und angelegt, ohne kantenscharf und smarte Vorstufe" + std::string(fl10 ? "" : " [" + mShaderFehler.substr(0, 300) + "]"));
			if (fl10) {
				int gleich = 0, alle = 0; double maxAbw = 0;
				for (int gl = 0; gl < 3; gl++) {
					const auto a = zeichne(0, gl, 0); const double d1 = unterschied(a, r11[gl][0], 2); maxAbw = std::max(maxAbw, d1); alle++; if (d1 < 0.001) gleich++;
					const auto b = zeichne(2, gl, 0); const double d2 = unterschied(b, r11[gl][1], 2); maxAbw = std::max(maxAbw, d2); alle++; if (d2 < 0.001) gleich++;
				}
				pruefe(gleich == alle, "Feature-Level 10_0: Vergrößern aus / bilinear / bikubisch mit Filter normal und Grau = Bild von 11_0 (" + std::to_string(gleich) + " von " + std::to_string(alle) + " Bildern bis auf +-2 Stufen gleich, größte Abweichung " + txt(maxAbw * 100, 3) + " % der Pixel)");
				const auto bik = zeichne(0, 2, 0), bil = zeichne(0, 1, 0);
				pruefe(unterschied(bik, bil, 8) > 0.02 && unterschied(bik, r11[2][0], 2) < 0.001,
					"Gegenprobe Feature-Level 10_0: bikubisch und bilinear unterscheiden sich deutlich (" + txt(unterschied(bik, bil, 8) * 100) + " % der Pixel) - die Prüfung kann Unterschiede sehen");
				const auto ks = zeichne(0, 3, 0);
				pruefe(unterschied(ks, bik, 2) < 0.001 && unterschied(r11k, r11n, 8) > 0.01,
					"Feature-Level 10_0: 'kantenscharf' zeichnet bikubisch (Rückfall); Gegenprobe: auf 11_0 sieht kantenscharf anders aus (" + txt(unterschied(r11k, r11n, 8) * 100) + " % der Pixel weichen von bikubisch ab)");
				const auto sm = zeichne(4, 2, 0), nm = zeichne(0, 2, 0);
				pruefe(unterschied(sm, nm, 2) < 0.001 && unterschied(r11s, r11n, 8) > 0.05,
					"Feature-Level 10_0: smarte Invertierung zeichnet wie normal (Rückfall); Gegenprobe: auf 11_0 invertiert sie (" + txt(unterschied(r11s, r11n, 8) * 100) + " % der Pixel anders)");
				const auto inv = zeichne(1, 2, 0), zw = zeichne(3, 2, 0);
				pruefe(unterschied(inv, nm, 8) > 0.5 && unterschied(zw, nm, 8) > 0.3, "Feature-Level 10_0: Filter invertiert und zweifarbig wirken (" + txt(unterschied(inv, nm, 8) * 100, 0) + " % bzw. " + txt(unterschied(zw, nm, 8) * 100, 0) + " % der Pixel anders als normal)");
				{ const auto hi = zeichne(5, 2, 0);
					pruefe(unterschied(hi, r11h, 2) < 0.001 && unterschied(hi, nm, 8) > 0.5, "Feature-Level 10_0: Filter 5 Helligkeit invertiert wirkt und zeichnet wie auf 11_0 (" + txt(unterschied(hi, nm, 8) * 100, 0) + " % der Pixel anders als normal, " + txt(unterschied(hi, r11h, 2) * 100, 3) + " % anders als 11_0)"); }
				{ // Zeiger: Test-Zeigerform wie von Windows (einfarbig, 16x16, Pfeil)
					DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME; si.Width = 16; si.Height = 32; si.Pitch = 2; si.HotSpot = { 0, 0 };
					uint8_t d[64]; memset(d, 0xFF, 32); memset(d + 32, 0x00, 32);
					for (int yy = 0; yy < 12; yy++) for (int xx = 0; xx <= yy && xx < 16; xx++) { d[yy * 2 + xx / 8] &= uint8_t(~(0x80 >> (xx % 8))); if (xx > 0 && xx < yy) d[32 + yy * 2 + xx / 8] |= uint8_t(0x80 >> (xx % 8)); }
					zeigerFormSetzen(d, si);
					const auto mz = zeichne(0, 2, 0, true), oz = zeichne(0, 2, 0, false);
					pruefe(unterschied(mz, oz, 8) > 0.001, "Feature-Level 10_0: der eigene Mauszeiger wird gezeichnet (" + txt(unterschied(mz, oz, 8) * 100, 2) + " % der Pixel)");
				}
				{ // Schreibmarke und Rahmen laufen in der einfachen Fassung (ps_4_0)
					const bool alle = mPsMarke && mPsFinder && mPsRahmenB && mPsRahmen && mPsZeiger && mVsVoll && mVsZeiger && mVsRahmen && mPsZLok && mPsWort && mPsEinf;
					pruefe(alle, "Feature-Level 10_0: Zeiger-, Rahmen-, Schreibmarken-, Finder- und Linsen-Shader sind angelegt");
				}
			}
			hr = neuesGeraet(FL101);
			pruefe(SUCCEEDED(hr) && mFeatureLevel == D3D_FEATURE_LEVEL_10_1 && mEinfach && mPsLupe, "Feature-Level 10_1: WARP legt ein 10_1-Gerät an (ebenfalls einfache Fassung)");
			if (SUCCEEDED(hr)) { const auto a = zeichne(0, 2, 0); pruefe(!r11[2][0].empty() && unterschied(a, r11[2][0], 2) < 0.001, "Feature-Level 10_1: bikubisch = Bild von 11_0"); }
			// Umgebungsvariable FREIELUPE_GERAET
			{
				wchar_t alt[64] = {}; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_GERAET", alt, 64); const bool hatteAlt = n > 0 && n < 64;
				struct Fall { const wchar_t* wert; D3D_FEATURE_LEVEL erwartet; }; const Fall faelle[] = { { L"warp", D3D_FEATURE_LEVEL_11_0 }, { L"WARP10_1", D3D_FEATURE_LEVEL_10_1 }, { L"warp10_0", D3D_FEATURE_LEVEL_10_0 } };
				int gut = 0;
				for (const Fall& f : faelle) {
					freigeben(lager); freigeben(ziel); abbauen();
					SetEnvironmentVariableW(L"FREIELUPE_GERAET", f.wert);
					const HRESULT h = geraetErzeugen(nullptr);
					if (SUCCEEDED(h) && mSoftware && mFeatureLevel == f.erwartet && mEinfach == (f.erwartet < D3D_FEATURE_LEVEL_11_0)) gut++;
					abbauen();
				}
				SetEnvironmentVariableW(L"FREIELUPE_GERAET", hatteAlt ? alt : nullptr);
				pruefe(gut == 3, "FREIELUPE_GERAET: 'warp', 'WARP10_1', 'warp10_0' wählen Software-Grafik mit Feature-Level 11_0 / 10_1 / 10_0 (" + std::to_string(gut) + " von 3)");
			}
			// Wächter im Zeichenweg: Stufe -> wirksame Einstellung, Speicher der Vorstufen, Selten-Rechnen
			hr = neuesGeraet(FL11);
			if (SUCCEEDED(hr)) {
				lm_setzeAutoQualitaet(1); lm_setzeGlaettung(3); lm_setzeSchriftEntfaerben(1); lm_setzeFilter(4);
				mQsWunsch = -1; qsZuruecksetzen(mQsZ); mQsZoom = 4.0f;
				auto stufeSetzen = [&](int s) { mQsZ.stufe = s; return qsVorbereiten(4.0f); };   // Stufe vorgeben, wie es der Zeichenweg tut
				auto zStufe = [&](int s) { const QsKonfig kk = stufeSetzen(s); return zeichne(kk.filter, kk.glaettung, 1); };
				QsKonfig k = qsVorbereiten(4.0f);
				const bool stufe0 = k.glaettung == 3 && k.filter == 4 && !mQsEntfAus && !mQsVorstufeSelten;
				zStufe(0);   // Vorstufen anlegen
				const bool hatVorstufen = mKlarTex[0] != nullptr && mFotoT[0].t != nullptr && mKlarEntfaerben == 1;
				k = stufeSetzen(1);
				const bool stufe1 = k.glaettung == 3 && k.filter == 4 && mQsEntfAus && mQsVorstufeSelten;
				zStufe(1);   // "Säume entfernen" ist jetzt aus: die Vorstufen müssen einmal neu
				const bool entfNeu = mKlarEntfaerben == 0;
				// Stufe 1: neue Bildschirminhalte rechnen die Vorstufen erst nach QS_VORSTUFE_MIN_MS neu
				mKlarBerechnetMs = zeitMs(); klarUngueltig(); double vorher = mKlarBerechnetMs; zStufe(1);
				const bool uebersprungen = mKlarBerechnetMs == vorher && !mKlarGueltig;
				mKlarBerechnetMs = zeitMs() - 1000.0; klarUngueltig(); vorher = mKlarBerechnetMs; zStufe(1);
				const bool nachgeholt = mKlarBerechnetMs != vorher && mKlarGueltig;
				zStufe(0); mKlarBerechnetMs = zeitMs(); klarUngueltig(); vorher = mKlarBerechnetMs; zStufe(0);
				const bool sofort = mKlarBerechnetMs != vorher && mKlarGueltig;
				k = stufeSetzen(2);
				const bool stufe2 = k.glaettung == 2 && k.filter == 4 && mKlarTex[0] == nullptr && mSrTex[0] == nullptr;
				k = stufeSetzen(3);
				const bool stufe3 = k.glaettung == 1 && k.filter == 0 && mFotoT[0].t == nullptr;
				pruefe(stufe0 && hatVorstufen && stufe1 && entfNeu && stufe2 && stufe3,
					std::string("Wächter im Zeichenweg: Stufe 0 unverändert, Stufe 1 ohne Säume + Vorstufen selten, Stufe 2 bikubisch und der Speicher der kantenscharf-Vorstufen ist frei, Stufe 3 bilinear/normal und die Foto-Vorstufe ist frei [")
					+ (stufe0 ? "0" : "-") + (hatVorstufen ? "v" : "-") + (stufe1 ? "1" : "-") + (entfNeu ? "e" : "-") + (stufe2 ? "2" : "-") + (stufe3 ? "3" : "-") + "]");
				pruefe(uebersprungen && nachgeholt && sofort, std::string("Wächter Stufe 1: neue Bildschirminhalte lassen die Vorstufen innerhalb von " + txt(QS_VORSTUFE_MIN_MS, 0) + " ms ruhen, danach werden sie nachgeholt; Gegenprobe Stufe 0: sofort neu [") +
					(uebersprungen ? "u" : "-") + (nachgeholt ? "n" : "-") + (sofort ? "s" : "-") + "]");
				// Das gezeichnete Bild: Stufe 2 mit smart = bikubisch ohne Säume, smart (Vergleichsbild direkt so gezeichnet); Gegenprobe: Stufe 0 (kantenscharf) sieht anders aus
				const std::vector<uint32_t> w2 = zStufe(2);
				mQsZ.stufe = 0; qsVorbereiten(4.0f);
				const std::vector<uint32_t> direkt2 = zeichne(4, 2, 0);
				const std::vector<uint32_t> w0 = zStufe(0);
				pruefe(unterschied(w2, direkt2, 2) < 0.001 && unterschied(w0, w2, 8) > 0.005, "Wächter Stufe 2 mit smart: gezeichnet wird bikubisch ohne Säume entfernen, smart (" + txt(unterschied(w2, direkt2, 2) * 100, 3) + " % Abweichung zum direkt gezeichneten Vergleichsbild); Gegenprobe: Stufe 0 (kantenscharf) weicht um " + txt(unterschied(w0, w2, 8) * 100, 2) + " % der Pixel ab");
				// Wächter aus: die Stufe zählt nicht, die gewählte Einstellung gilt
				mQsZ.stufe = 3; lm_setzeAutoQualitaet(0); k = qsVorbereiten(4.0f);
				pruefe(k.glaettung == 3 && k.filter == 4 && mQsZ.stufe == 0 && lm_holeQualitaetsStufe() == 0 && lm_holeAutoQualitaet() == 0,
					"Wächter aus (lm_setzeAutoQualitaet(0)): die gewählte Einstellung gilt, Stufe 0");
				lm_setzeAutoQualitaet(1);
				pruefe(lm_holeAutoQualitaet() == 1, "Wächter ist standardmäßig an (lm_holeAutoQualitaet = 1 nach lm_setzeAutoQualitaet(1))");
				qsVeroeffentlichen();
				LmQualitaet q{}; lm_holeQualitaet(&q);
				pruefe(q.hoechsteStufe == QS_MAX_STUFE && q.featureLevel == 0xB000 && q.einfach == 0 && q.software == 1 && q.automatisch == 1 && q.budgetMs > 1.0, "lm_holeQualitaet liefert Feature-Level " + std::to_string(q.featureLevel) + ", Software=" + std::to_string(q.software) + ", Budget " + txt(q.budgetMs, 2) + " ms");
				// Neubau Kern (Bauplan 2.4): im echten Weg schaltet der Wächter NICHT mehr - anhaltend 25 ms je Bild lassen die Stufe bei 0 (die Anpassung macht das Kachel-Budget).
				// Gegenprobe mit mTestQsWaechter (alter Wächter erlaubt): dieselben Kosten schalten herunter - die Prüfung würde ein Schalten also bemerken.
				auto wachLauf = [&](bool alt) {
					mTestQsWaechter = alt; mQsWunsch = -1; qsZuruecksetzen(mQsZ); qsVorbereiten(4.0f); mQsBudgetMs = B;
					LARGE_INTEGER fq; QueryPerformanceFrequency(&fq); LARGE_INTEGER nu; QueryPerformanceCounter(&nu);
					for (int i = 0; i < 400 && mQsZ.stufe == 0; i++) { mQsGpuLetzte = 25.0; nu.QuadPart += LONGLONG(2.0 * B / 1000.0 * double(fq.QuadPart)); qsNachBild(25.0, nu, fq); Sleep(2); }   // 25 ms: jeder zweite Bildwechsel verpasst
					qsVeroeffentlichen(); mTestQsWaechter = false;
					return mQsZ.stufe;
				};
				const int stufeNeu = wachLauf(false);
				LmQualitaet q2{}; lm_holeQualitaet(&q2);
				pruefe(stufeNeu == 0 && q2.stufe == 0 && lm_holeQualitaetsStufe() == 0 && q2.glaettung == 3 && q2.automatisch == 1,
					"Wächter im Zeichenweg (Neubau Kern): anhaltend 25 ms je Bild - keine Stufenwechsel mehr, Stufe " + std::to_string(stufeNeu) + ", lm_holeQualitaet meldet Stufe 0 und kantenscharf");
				const int stufeAlt = wachLauf(true);
				pruefe(stufeAlt >= 1, "Gegenprobe Wächter: mit erlaubtem alten Wächter schalten dieselben Kosten auf Stufe " + std::to_string(stufeAlt) + " herunter");
				lm_setzeAutoQualitaet(sauto); lm_setzeGlaettung(sg); lm_setzeSchriftEntfaerben(se); lm_setzeFilter(sf);
				qsZuruecksetzen(mQsZ); mQsWunsch = -1;
			} else pruefe(false, "Wächter im Zeichenweg: WARP-Gerät mit 11_0 ließ sich nicht neu anlegen");
			lm_setzeAutoQualitaet(sauto); lm_setzeGlaettung(sg); lm_setzeSchriftEntfaerben(se); lm_setzeFilter(sf);
			freigeben(lager); freigeben(ziel);
		}
		mTestGeraet = -1;
		abbauen();
	}

	// ---------- Kanten-Muster in 4K (wie ZoomText-Vergleich): Kennzahlen ohne/bikubisch/kantenscharf bei Zoom 4, 8, 16 ----------
	// Eigener Aufbau mit 3840x2160 (Software-Grafik WARP), Mitte des Musters = Mitte der Ausgabe.
	void kantenMuster(const std::wstring& ordner, const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		const int B = 3840, H = 2160;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H;
		auto txt = [](double v, int n = 3) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr)) hr = shaderAufbauen();
		std::vector<uint32_t> quelle; kantenMusterZeichnen(quelle, B, H);
		{ // Belegbild der Quelle (Ausschnitt 240 x 140 um die Mitte), zum Nachvollziehen der Ergebnisse
			std::vector<uint32_t> ausschnitt(240 * 140);
			for (int yy = 0; yy < 140; yy++) memcpy(&ausschnitt[size_t(yy) * 240], &quelle[size_t(H / 2 - 70 + yy) * B + (B / 2 - 120)], 240 * 4);
			schreibeBmp(ordner + L"\\kantenmuster-quelle.bmp", (const uint8_t*)ausschnitt.data(), 240 * 4, 240, 140);
		}
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		if (SUCCEEDED(hr)) hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		pruefe(SUCCEEDED(hr), "Kanten-Muster 4K: Aufbau der Software-Grafik (3840x2160)");
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); return; }
		lm_setzeLesezeile(L"", -1, -1);
		std::vector<uint32_t> bild(size_t(B) * H);
		auto lauf = [&](double z, int glaettung, const wchar_t* name, double& ox, double& oy) {
			ox = 1920.0 - 1920.0 / z; oy = std::floor(1080.0 - 1080.0 / z);
			rendern(float(ox), float(oy), float(z), POINT{ -1000, -1000 }, 0, glaettung, 0, false);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				for (int yy = 0; yy < H; yy++) memcpy(&bild[size_t(yy) * B], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, B * 4);
				mKontext->Unmap(lager, 0);
			}
			if (name) schreibeBmp(ordner + L"\\" + name + L".bmp", (const uint8_t*)bild.data(), B * 4, B, H);
			return bild;
		};
		const char* namen[] = { "ohne", "bikubisch", "kantenscharf" };
		const int stufenNr[] = { 0, 2, 3 };
		KantenMass mass[3][3];
		const double zooms[] = { 4, 8, 16 };
		zeile("       Kanten-Muster 4K (Kennzahlen wie werkzeug\\kanten-analyse.py): Kantenbreite = 10-90-Übergang an der senkrechten Kante in Ausgabe-Pixeln,");
		zeile("       Treppenmaß = Abweichung der 30-Grad-Linie von der Geraden in Quellpixeln, Zwischen = Anteil Zwischentöne im Linienfeld");
		for (int zi = 0; zi < 3; zi++) for (int s = 0; s < 3; s++) {
			double ox, oy;
			std::wstring name = s == 2 ? L"kantenmuster-z" + std::to_wstring(int(zooms[zi])) + L"-kantenscharf" : L"";
			auto b = lauf(zooms[zi], stufenNr[s], s == 2 ? name.c_str() : nullptr, ox, oy);
			mass[zi][s] = kantenMasse(b, B, H, zooms[zi], 1920, 1080, ox, oy);
			zeile("       Zoom " + std::to_string(int(zooms[zi])) + " " + namen[s] + ": Kantenbreite " + txt(mass[zi][s].kanteAusPx, 1) + " Px, Treppenmaß " + txt(mass[zi][s].treppe) +
				", Zwischen " + txt(mass[zi][s].zwischen, 2) + ", Liniendicke " + txt(mass[zi][s].dicke, 2) + ", Welligkeit " + txt(mass[zi][s].welle) + ", Flecken " + txt(mass[zi][s].flecken, 1) + " Promille, Ecke fehlt " + txt(mass[zi][s].eckeFehlt, 3));
		}
		modellDump(ordner + L"\\kantenmuster-modell.bin", B / 2 - 120, H / 2 - 70, 240, 140);
		// Prüfungen am Kanten-Muster (Kennzahlen siehe oben). Index: mass[zoom][0 = ohne, 1 = bikubisch, 2 = kantenscharf]
		for (int zi = 0; zi < 3; zi++) {
			const std::string zn = "Zoom " + std::to_string(int(zooms[zi]));
			const KantenMass& o = mass[zi][0]; const KantenMass& bk = mass[zi][1]; const KantenMass& ks = mass[zi][2];
			pruefe(ks.kanteAusPx <= 1.0 && bk.kanteAusPx >= ks.kanteAusPx + 1.5,
				"Kantenscharf " + zn + ": Kantenübergang " + txt(ks.kanteAusPx, 1) + " Ausgabe-Pixel (höchstens 1), bikubisch ist mit " + txt(bk.kanteAusPx, 1) + " breiter");
			pruefe(ks.treppe <= 0.06 && ks.treppe < o.treppe * 0.5 && ks.treppe < bk.treppe * 0.7,
				"Kantenscharf " + zn + ": Treppenmaß der 30-Grad-Linie " + txt(ks.treppe) + " (höchstens 0,06; ZoomText 0,11) - ohne " + txt(o.treppe) + ", bikubisch " + txt(bk.treppe));
			pruefe(ks.dicke > 0.78 && ks.dicke < 1.02,
				"Kantenscharf " + zn + ": die 1-Pixel-Linie behält ihre Dicke (" + txt(ks.dicke, 2) + " statt 0,87; weder verschwunden noch verdickt, Version 1 kam auf 1,09)");
			pruefe(ks.zwischen <= 0.4 && bk.zwischen > 0.55 && ks.zwischen < bk.zwischen * 0.6,
				"Kantenscharf " + zn + ": Schwarz-Weiß-Quelle bleibt fast Schwarz-Weiß, Zwischentöne nur an der Kante (Anteil " + txt(ks.zwischen, 2) + " gegen bikubisch " + txt(bk.zwischen, 2) + ")");
			const double welleMax = zi == 0 ? 0.04 : zi == 1 ? 0.03 : 0.02;
			pruefe(ks.welle <= welleMax && ks.welle < bk.welle * 0.3 && ks.welle < o.welle * 0.1,
				"Kantenscharf " + zn + ": die 30-Grad-Linie zappelt nicht (Welligkeit " + txt(ks.welle) + " Ausgabe-Pixel, höchstens " + txt(welleMax, 2) + " = ZoomText; Version 1 hatte 0,14-0,24) - bikubisch " + txt(bk.welle) + ", ohne " + txt(o.welle));
			pruefe(ks.flecken <= 30.0 && std::max(o.flecken, bk.flecken) > 3.0 * ks.flecken + 30.0,
				"Kantenscharf " + zn + ": keine grauen Flecken abseits der Kanten (" + txt(ks.flecken, 1) + " Promille der dunklen Pixel, höchstens 30) - ohne " + txt(o.flecken, 1) + ", bikubisch " + txt(bk.flecken, 1));
			pruefe(ks.eckeFehlt <= 0.04 && ks.eckeFehlt < bk.eckeFehlt * 0.8 && bk.eckeFehlt > 0.04,
				"Kantenscharf " + zn + ": Balkenecken bleiben eckig (an der Ecke fehlen " + txt(ks.eckeFehlt, 3) + " einer Quellpixel-Fläche, höchstens 0,04) - bikubisch rundet ab: " + txt(bk.eckeFehlt, 3));
		}
		// Linie zusammenhängend (30 Grad, Zoom 8): genau ein Stück; Gegenprobe: mit herausgelöschtem Stück sind es zwei.
		{
			auto stuecke = [&](const std::vector<uint32_t>& b, double z, double ox, double oy) {
				std::vector<uint8_t> m(size_t(B) * H, 0);
				const double t = std::tan(30.0 * 3.14159265358979 / 180.0);
				for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) {
					const double rx = x / z + ox - 1920, ry = y / z + oy - 1080;
					if (rx < -105 || rx > -65) continue;
					if (std::fabs(ry - (22 + (rx + 115) * t)) < 3.0 && helligkeitBgra(b[size_t(y) * B + x]) < 128) m[size_t(y) * B + x] = 1;
				}
				int n = 0; std::vector<int> stapel;
				for (int i = 0; i < B * H; i++) if (m[i] == 1) {
					n++; m[i] = 2; stapel.push_back(i);
					while (!stapel.empty()) {
						const int k = stapel.back(); stapel.pop_back(); const int kx = k % B, ky = k / B;
						for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
							const int nx = kx + dx, ny = ky + dy;
							if (nx < 0 || ny < 0 || nx >= B || ny >= H) continue;
							if (m[size_t(ny) * B + nx] == 1) { m[size_t(ny) * B + nx] = 2; stapel.push_back(ny * B + nx); }
						}
					}
				}
				return n;
			};
			double ox, oy;
			auto ganz = lauf(8, 3, nullptr, ox, oy);
			const int nGanz = stuecke(ganz, 8, ox, oy);
			auto ganzBik = lauf(8, 2, nullptr, ox, oy);
			const int nBik = stuecke(ganzBik, 8, ox, oy);
			// Quelle mit Lücke: 4 Quellpixel der 30-Grad-Linie bei rx = -87 .. -84 weiß machen
			std::vector<uint32_t> luecke = quelle;
			for (int rx = -87; rx <= -84; rx++) for (int dy = -3; dy <= 3; dy++) luecke[size_t(1080 + 22 + int((rx + 115) * 35.0 / 61) + dy) * B + 1920 + rx] = 0xFFFFFFFF;
			freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(luecke.data());
			auto mitLuecke = lauf(8, 3, nullptr, ox, oy);
			const int nLuecke = stuecke(mitLuecke, 8, ox, oy);
			freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data());
			pruefe(nGanz == 1, "Kantenscharf Zoom 8: die 1-Pixel-Linie (30 Grad) bleibt ein zusammenhängendes Stück (" + std::to_string(nGanz) + " Stück)");
			pruefe(nLuecke >= 2 && nBik == 1, "Gegenprobe: mit herausgelöschtem Stück zählt dieselbe Prüfung " + std::to_string(nLuecke) + " Stücke (bikubisch ohne Lücke: " + std::to_string(nBik) + ")");
		}
		freigeben(lager); freigeben(ziel);
	}

	// ---------- Schrift gegen Referenz (Kennzahlen siehe SchriftMass): Zoom 4, 8, 16; Segoe UI 11 und 16 px (ClearType), Times 16 px (1 Bit) ----------
	void schriftMasse(const std::wstring& ordner, const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		const int B = 1920, H = 1080;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H;
		auto txt = [](double v, int n = 3) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr)) hr = shaderAufbauen();
		struct Fall { const wchar_t* name; const wchar_t* art; int px; DWORD qual; const wchar_t* text; int x, y; };
		const Fall faelle[] = {
			{ L"segoe11", L"Segoe UI", 11, CLEARTYPE_QUALITY, L"Lupe xa", 100, 100 },
			{ L"segoe11b", L"Segoe UI", 11, CLEARTYPE_QUALITY, L"Hamburg aeo mu 80", 100, 200 },
			{ L"segoe16", L"Segoe UI", 16, CLEARTYPE_QUALITY, L"Rg Äö 8", 100, 300 },
			{ L"times16", L"Times New Roman", 16, NONANTIALIASED_QUALITY, L"Rg 8", 100, 400 },
		};
		const int nF = int(sizeof(faelle) / sizeof(faelle[0]));
		// Kleinschrift zeichnen (wie Windows: TextOut, ClearType bzw. 1 Bit) und je Zeichen Ursprung und Grundlinie merken
		std::vector<uint32_t> quelle(size_t(B) * H);
		struct Lage { std::vector<int> xs; int asc = 0, hoehe = 0, breite = 0; };
		std::vector<Lage> lagen(nF);
		auto dibAnlegen = [&](HDC& dc, HBITMAP& bmp, void*& bits, HGDIOBJ& alt) {
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			dc = CreateCompatibleDC(nullptr); bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); alt = SelectObject(dc, bmp);
			RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
			SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0));
		};
		{
			HDC dc; HBITMAP bmp; void* bits; HGDIOBJ alt; dibAnlegen(dc, bmp, bits, alt);
			for (int i = 0; i < nF; i++) {
				const Fall& f = faelle[i];
				HFONT fo = CreateFontW(-f.px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, f.qual, 0, f.art);
				HGDIOBJ af = SelectObject(dc, fo);
				TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
				int x = f.x; const int n = int(wcslen(f.text));
				for (int k = 0; k < n; k++) { int bw = 0; GetCharWidth32W(dc, f.text[k], f.text[k], &bw); lagen[i].xs.push_back(x); x += bw; }
				lagen[i].asc = tm.tmAscent; lagen[i].hoehe = tm.tmHeight; lagen[i].breite = x - f.x;
				TextOutW(dc, f.x, f.y, f.text, n);
				SelectObject(dc, af); DeleteObject(fo);
			}
			GdiFlush(); memcpy(quelle.data(), bits, quelle.size() * 4);
			for (auto& p : quelle) p |= 0xFF000000;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
		}
		schreibeBmp(ordner + L"\\schrift-quelle.bmp", (const uint8_t*)quelle.data(), B * 4, B, H);
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		if (SUCCEEDED(hr)) hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		pruefe(SUCCEEDED(hr), "Schrift-Kennzahlen: Aufbau der Software-Grafik (1920x1080)");
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); return; }
		lm_setzeLesezeile(L"", -1, -1);
		lm_setzeSchriftEntfaerben(1);
		std::vector<uint32_t> bild(size_t(B) * H);
		auto lauf = [&](double ox, double oy, double z, int glaettung) {
			rendern(float(ox), float(oy), float(z), POINT{ -1000, -1000 }, 0, glaettung, 0, false);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				for (int yy = 0; yy < H; yy++) memcpy(&bild[size_t(yy) * B], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, B * 4);
				mKontext->Unmap(lager, 0);
			}
			return bild;
		};
		// Referenz: dieselbe Schrift in Größe x Zoom, Graustufen-Glättung, Zeichen an der skalierten Stelle, gleiche Grundlinie
		auto referenz = [&](int i, double ox, double oy, double z) {
			const Fall& f = faelle[i];
			HDC dc; HBITMAP bmp; void* bits; HGDIOBJ alt; dibAnlegen(dc, bmp, bits, alt);
			HFONT fo = CreateFontW(-int(std::lround(f.px * z)), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, f.art);
			HGDIOBJ af = SelectObject(dc, fo);
			TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
			const int n = int(wcslen(f.text));
			for (int k = 0; k < n; k++) {
				if (f.text[k] == L' ') continue;
				const int X = int(std::lround((lagen[i].xs[k] - ox) * z)), Y = int(std::lround((f.y + lagen[i].asc - oy) * z)) - tm.tmAscent;
				TextOutW(dc, X, Y, &f.text[k], 1);
			}
			GdiFlush();
			std::vector<uint32_t> v(size_t(B) * H); memcpy(v.data(), bits, v.size() * 4);
			for (auto& p : v) p |= 0xFF000000;
			SelectObject(dc, af); DeleteObject(fo); SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
			return v;
		};
		const double zooms[] = { 4, 8, 16 };
		const char* vn[2] = { "bikubisch", "kantenscharf" };
		const int vs[2] = { 2, 3 };
		// Referenzbilder je Zoom und Fall
		std::vector<uint32_t> refs[3][8];
		for (int zi = 0; zi < 3; zi++) for (int i = 0; i < nF; i++) refs[zi][i] = referenz(i, faelle[i].x - 6, faelle[i].y - 6, zooms[zi]);
		// Quellen: 0 = Text wie von Windows gezeichnet (ClearType bzw. 1 Bit), 1 = ideal grau (Fläche des 16-fach gezeichneten Referenzbilds je Quellpixel),
		// 2 = ideal 1 Bit (dieselbe Fläche, Schwelle 50 %). 1 und 2 haben keine Hinting-Verzerrung: die richtige Antwort ist die Referenz, der Rest ist Verfahren.
		std::vector<uint32_t> qIdeal(size_t(B) * H, 0xFFFFFFFF), qBit(size_t(B) * H, 0xFFFFFFFF);
		for (int i = 0; i < nF; i++) {
			const int ox = faelle[i].x - 6, oy = faelle[i].y - 6;
			for (int sy = oy; sy < oy + 67; sy++) for (int sx = ox; sx < ox + 120; sx++) {
				double cov = 0;
				for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 16; xx++) cov += 1.0 - helligkeitBgra(refs[2][i][size_t((sy - oy) * 16 + yy) * B + (sx - ox) * 16 + xx]) / 255.0;
				cov /= 256.0;
				const uint32_t g = uint32_t(std::lround(255.0 * (1.0 - cov)));
				qIdeal[size_t(sy) * B + sx] = 0xFF000000 | (g << 16) | (g << 8) | g;
				qBit[size_t(sy) * B + sx] = cov > 0.5 ? 0xFF000000 : 0xFFFFFFFF;
			}
		}
		const char* qn[3] = { "Windows", "ideal-grau", "ideal-1Bit" };
		const std::vector<uint32_t>* qs[3] = { &quelle, &qIdeal, &qBit };
		SchriftMass mm[3][3][8][2];
		zeile("       Schrift gegen Referenz (dieselbe Schrift direkt in Zielgroesse, Graustufen): Formtreue (IoU), Konturabstand (Ausgabe-Pixel), graue Flecken (Promille der Tinte), Innenraeume (Flaeche, Anzahl)");
		for (int qi = 0; qi < 3; qi++) {
			if (qi > 0) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(qs[qi]->data()); }
			const std::vector<uint32_t>& qb = *qs[qi];
			for (int zi = 0; zi < 3; zi++) for (int i = 0; i < nF; i++) {
				const double z = zooms[zi], ox = faelle[i].x - 6, oy = faelle[i].y - 6;
				const std::vector<uint32_t>& ref = refs[zi][i];
				const int x0 = std::max(0, int((faelle[i].x - 3 - ox) * z)), x1 = std::min(B, int((faelle[i].x + lagen[i].breite + 3 - ox) * z));
				const int y0 = std::max(0, int((faelle[i].y - 3 - oy) * z)), y1 = std::min(H, int((faelle[i].y + lagen[i].hoehe + 4 - oy) * z));
				std::vector<uint32_t> stapel;
				for (int y = y0; y < y1; y++) stapel.insert(stapel.end(), ref.begin() + size_t(y) * B + x0, ref.begin() + size_t(y) * B + x1);
				for (int s = 0; s < 2; s++) {
					const auto b = lauf(ox, oy, z, vs[s]);
					mm[qi][zi][i][s] = schriftBewerten(b, ref, B, x0, y0, x1, y1, z);
					{ // Datentreue: Tinte der Ausgabe, über jedes Quellpixel gemittelt, gegen die Tinte des Quellpixels (Mittel aus R, G, B)
						const int sx0 = faelle[i].x - 2, sx1 = faelle[i].x + lagen[i].breite + 2, sy0 = faelle[i].y - 2, sy1 = faelle[i].y + lagen[i].hoehe + 2;
						double abw = 0, summeQ = 0;
						for (int sy = sy0; sy < sy1; sy++) for (int sx = sx0; sx < sx1; sx++) {
							const uint32_t pq = qb[size_t(sy) * B + sx];
							const double cq = 1.0 - (((pq >> 16) & 255) + ((pq >> 8) & 255) + (pq & 255)) / (3.0 * 255.0);
							double co = 0; const int ax = int(std::lround((sx - ox) * z)), ay = int(std::lround((sy - oy) * z)), n = int(std::lround(z));
							for (int yy = 0; yy < n; yy++) for (int xx = 0; xx < n; xx++) co += 1.0 - helligkeitBgra(b[size_t(ay + yy) * B + ax + xx]) / 255.0;
							co /= double(n * n); abw += std::fabs(co - cq); summeQ += cq;
						}
						mm[qi][zi][i][s].masseFehler = summeQ > 0 ? 100.0 * abw / summeQ : NAN;
					}
					if (qi == 0 && s == 1 && zi == 0 && i == 0) modellDump(ordner + L"\\schrift-modell.bin", 90, 90, 100, 30);
					if (qi == 1 && s == 1 && zi == 2) modellDump(ordner + L"\\ideal-modell-" + faelle[i].name + L".bin", faelle[i].x - 6, faelle[i].y - 6, 120, 60);
					for (int y = y0; y < y1; y++) stapel.insert(stapel.end(), b.begin() + size_t(y) * B + x0, b.begin() + size_t(y) * B + x1);
					const SchriftMass& k = mm[qi][zi][i][s];
					zeile(std::string("       [") + qn[qi] + "] Zoom " + std::to_string(int(z)) + " " + std::to_string(faelle[i].px) + " px " + (qi > 0 ? "" : faelle[i].qual == NONANTIALIASED_QUALITY ? "1 Bit " : "ClearType ") + std::string(vn[s]) + " [" + std::string(faelle[i].name, faelle[i].name + wcslen(faelle[i].name)) + "]: IoU " + txt(k.iou, 3) +
						", Kontur " + txt(k.kontur, 2) + " Px (" + txt(k.kontur / z, 2) + " Quell-Px), Flecken " + txt(k.flecken, 1) + ", Innenraeume " + txt(k.gegenFlaeche, 2) + "-fach, " + std::to_string(k.gegenAnzahl) + " von " + std::to_string(k.gegenRef) + ", Tinte " + txt(k.tinte, 2) + ", Masse-Abweichung " + txt(k.masseFehler, 1) + " %, Zittern " + txt(k.zittern, 3) + " (Referenz " + txt(k.zitternRef, 3) + "), Farbsaum " + txt(k.farbsaum, 1) + " %");
				}
				const std::wstring pre = qi == 0 ? L"schrift-" : qi == 1 ? L"ideal-grau-" : L"ideal-1bit-";
				schreibeBmp(ordner + L"\\" + pre + faelle[i].name + L"-z" + std::to_wstring(int(z)) + L".bmp", (const uint8_t*)stapel.data(), (x1 - x0) * 4, x1 - x0, 3 * (y1 - y0));
			}
			for (int zi = 0; zi < 3; zi++) for (int s = 0; s < 2; s++) {
				double iou = 0, kon = 0, flk = 0, gf = 0, tin = 0, mf = 0, zit = 0, zitR = 0; int ga = 0, gr = 0;
				for (int i = 0; i < nF; i++) { const SchriftMass& k = mm[qi][zi][i][s]; iou += k.iou; kon += k.kontur / zooms[zi]; flk += k.flecken; gf += k.gegenFlaeche; ga += k.gegenAnzahl; gr += k.gegenRef; tin += k.tinte; mf += k.masseFehler; zit += k.zittern; zitR += k.zitternRef; }
				zeile(std::string("       MITTEL [") + qn[qi] + "] Zoom " + std::to_string(int(zooms[zi])) + " " + vn[s] + ": IoU " + txt(iou / nF, 3) + ", Kontur " + txt(kon / nF, 3) + " Quell-Px, Flecken " + txt(flk / nF, 1) + ", Innenraeume " + txt(gf / nF, 2) + "-fach, Anzahl " + std::to_string(ga) + " von " + std::to_string(gr) + ", Tinte " + txt(tin / nF, 2) + ", Masse-Abweichung " + txt(mf / nF, 1) + " %, Zittern " + txt(zit / nF, 3) + " (Referenz " + txt(zitR / nF, 3) + ")");
			}
		}
		// Prüfungen. Version 2 (vor dieser Arbeit, gleiche Messung): Windows-Text IoU 0,513 / 0,527 / 0,529 (Zoom 4 / 8 / 16), Konturabstand 0,25 Quell-Px,
		// grauer Text ohne Hinting IoU 0,645 / 0,676 / 0,687, Konturabstand 0,18 / 0,18 / 0,17, Flecken 12 / 51 / 90 Promille, Innenräume 15 von 23.
		{
			auto mittel = [&](int qi, int zi, int s, double SchriftMass::* f) { double a = 0; for (int i = 0; i < nF; i++) a += mm[qi][zi][i][s].*f; return a / nF; };
			const double v2Win[3] = { 0.513, 0.527, 0.529 }, v2Ideal[3] = { 0.645, 0.676, 0.687 }, v2KonIdeal[3] = { 0.183, 0.177, 0.171 };
			for (int zi = 0; zi < 3; zi++) {
				const std::string zn = "Zoom " + std::to_string(int(zooms[zi]));
				const double iouW = mittel(0, zi, 1, &SchriftMass::iou), iouWb = mittel(0, zi, 0, &SchriftMass::iou);
				pruefe(iouW >= v2Win[zi] + 0.03 && iouW >= iouWb - 0.01,
					"Schrift Windows (ClearType/1 Bit, 4 Texte) " + zn + ": Formtreue " + txt(iouW, 3) + " (Version 2: " + txt(v2Win[zi], 3) + ", bikubisch " + txt(iouWb, 3) + "); mindestens Version 2 + 0,03 und nicht schlechter als bikubisch");
				const double iouI = mittel(1, zi, 1, &SchriftMass::iou), iouIb = mittel(1, zi, 0, &SchriftMass::iou), konI = mittel(1, zi, 1, &SchriftMass::kontur) / zooms[zi];
				pruefe(iouI >= v2Ideal[zi] + 0.07 && iouI >= iouIb + 0.04 && konI <= v2KonIdeal[zi] * 0.85,
					"Schrift grau ohne Hinting " + zn + ": Formtreue " + txt(iouI, 3) + " (Version 2: " + txt(v2Ideal[zi], 3) + ", bikubisch " + txt(iouIb, 3) + "), Konturabstand " + txt(konI, 3) + " Quell-Px (Version 2: " + txt(v2KonIdeal[zi], 3) + "); mindestens Version 2 + 0,07, bikubisch + 0,04, Abstand höchstens 85 % von Version 2");
				const double flW = mittel(0, zi, 1, &SchriftMass::flecken), flI = mittel(1, zi, 1, &SchriftMass::flecken), tiW = mittel(0, zi, 1, &SchriftMass::tinte), tiI = mittel(1, zi, 1, &SchriftMass::tinte);
				pruefe(flW <= 5.0 && flI <= 10.0 && tiW >= 0.9 && tiW <= 1.25 && tiI >= 0.9 && tiI <= 1.2,
					"Schrift " + zn + ": keine grauen Flecken abseits der Kontur (Windows " + txt(flW, 1) + ", grau " + txt(flI, 1) + " Promille; bikubisch " + txt(mittel(0, zi, 0, &SchriftMass::flecken), 0) + ") und die Tintenmenge bleibt richtig (Windows " + txt(tiW, 2) + ", grau " + txt(tiI, 2) + "-fach der Referenz)");
				const double gaI = mittel(1, zi, 1, &SchriftMass::gegenFlaeche), gaB = mittel(1, zi, 0, &SchriftMass::gegenFlaeche), gaW = mittel(0, zi, 1, &SchriftMass::gegenFlaeche), gaWb = mittel(0, zi, 0, &SchriftMass::gegenFlaeche);
				pruefe(gaI >= gaB + 0.15 && gaW >= gaWb - 0.02,
					"Schrift " + zn + ": Innenräume (a, e, o ...) bleiben offen: grau " + txt(gaI, 2) + "-fach der Referenzfläche (bikubisch " + txt(gaB, 2) + "), Windows " + txt(gaW, 2) + " (bikubisch " + txt(gaWb, 2) + ")");
				if (zi >= 1) { // Schrift Version 4: 1-Bit-Schrift (Times 16 px ohne Glättung) ohne Wellen; Striche nicht zu fett (Gegenproben: bikubisch)
					const SchriftMass& k1 = mm[0][zi][3][1]; const SchriftMass& k0 = mm[0][zi][3][0];
					const double ue1 = k1.zittern - k1.zitternRef, ue0 = k0.zittern - k0.zitternRef;
					pruefe(ue1 <= 0.009 && ue0 >= 0.015,
						"Schrift 1 Bit (Times 16 px, Windows) " + zn + ": Konturen ohne Zittern - Überschuss gegenüber der Referenz " + txt(ue1, 3) + " (höchstens 0,009; Version 3: 0,012-0,015; bikubisch " + txt(ue0, 3) + ")");
					const double tiK = mittel(0, zi, 1, &SchriftMass::tinte), tiB = mittel(0, zi, 0, &SchriftMass::tinte);
					pruefe(tiK >= 0.95 && tiK <= 1.08 && tiB > 1.08,
						"Schrift Windows " + zn + ": Strichstärke stimmt - Tinte " + txt(tiK, 2) + "-fach der Referenz (0,95 bis 1,08; Version 3: 1,09-1,11; bikubisch " + txt(tiB, 2) + ")");
				}
			}
		}
		freigeben(lager); freigeben(ziel);
	}

private:
	HWND mFenster = nullptr;
	RECT mBildschirm{};
	int mAdapterNr = 0, mAusgangNr = 0; bool mWechselFehlgeschlagen = false;
	int mBsDpi = 96;   // DPI des Bildschirms, auf dem die Lupe arbeitet
	RECT mEchtBildschirm{}; int mScheinNr = -1;   // echter Ausgang (Größe des Erfassungsbilds); mScheinNr >= 0: Test-Schein-Bildschirm (mBildschirm ist ein Teil davon)
	std::vector<uint8_t> mFormDaten; DXGI_OUTDUPL_POINTER_SHAPE_INFO mFormInfo{}; // zuletzt gesetzte Zeigerform (Rohdaten)
	HCURSOR mFormHandle = nullptr;   // Zeiger-Handle, aus dem die Form zuletzt gelesen wurde (zeigerAusHandle)
	int mBreite = 0, mHoehe = 0;           // Bildschirm = Quellbild
	int mAusB = 0, mAusH = 0;              // Ausgabe = Fenster/Swapchain (bei Vollbild gleich Bildschirm, angedockt der Streifen)
	RECT mStreifen{};                      // Lage des Fensters (Desktop-Koordinaten)
	int mAngewandtArt = 0; float mAngewandtAnteil = 0.5f; bool mAppBarAktiv = false;
	// Lokator: Fenster, Cache des Inhalts (nur neu zeichnen, wenn er sich ändert), "Fenster unmöglich" (Affinität scheiterte)
	HWND mLokator = nullptr; RECT mLokatorFenster{}; std::vector<RECT> mLokatorInhalt; int mLokatorSchluessel[4] = { -1, -1, -1, -1 }; bool mLokatorKaputt = false;
	HWND mGriff = nullptr; RECT mGriffRect{}; int mGriffArt = 0; bool mGriffOben = false;   // Bildschirmteilung: Griff-Fenster, seine Lage, Seite; mGriffOben = ganz nach oben legen
	// Lesezeilen-Leiste: eigenes Fenster (AppBar) mit eigener Direct2D-Zeichenfläche; mLeisteAktiv = Leiste steht und ist bei Windows angemeldet (dann gilt mNutz statt des ganzen Bildschirms)
	HWND mLeiste = nullptr; RECT mLeisteRect{}, mNutz{}; int mLeisteKante = 0, mLeisteH = 0; bool mLeisteAppBar = false, mLeisteAktiv = false, mLeisteKaputt = false, mLeNeuMalen = true;
	ID2D1Factory* mLeFabrik = nullptr; IDWriteFactory* mLeDw = nullptr; ID2D1HwndRenderTarget* mLeZiel = nullptr; ID2D1SolidColorBrush* mLePinsel = nullptr;
	uint32_t mLeGesehen = 0xFFFFFFFFu; std::wstring mLeText; int mLeMarkeA = -1, mLeMarkeL = -1; float mLeSchriftHoehe = 0; uint32_t mLeFarbeSchrift = 0, mLeFarbeGrund = 0, mLeFarbeMarke = 0;
	IDWriteTextFormat* mLeFormat = nullptr; IDWriteTextLayout* mLeLayout = nullptr; float mLeBreite = 0, mLeMarkeX = 0; std::vector<D2D1_RECT_F> mLeMarkeRechtecke; int mLeLayoutH = -1;
	bool mKetteBlt = false;                // Etappe B: Fenster hat eine Blt-Kette (Lupenfenster/Zeilenlupe) statt einer Flip-Kette
	bool mAusnahmenNeu = true; uint32_t mAusnahmeGesehen = 0;
	std::vector<RECT> mAlleAusnahmen;      // Desktop: Ausnahmen + eigener Streifen (für die Verfolgung)
	std::vector<RECT> mShaderAusnahmen;    // Quellbild-Koordinaten (für den Shader, höchstens 17)
	ID3D11Device* mGeraet = nullptr;
	ID3D11DeviceContext* mKontext = nullptr;
	IDXGIOutput1* mAusgang = nullptr;
	IDXGIOutputDuplication* mDuplikat = nullptr;
	IDXGISwapChain1* mKette = nullptr;
	ID3D11RenderTargetView* mZiel = nullptr;
	ID3D11Texture2D* mKopie = nullptr;
	ID3D11ShaderResourceView* mKopieSicht = nullptr;
	ID3D11Texture2D* mZeiger = nullptr;
	ID3D11ShaderResourceView* mZeigerSicht = nullptr;
	int mZeigerB = 0, mZeigerH = 0; POINT mZeigerPunkt{};
	float mZeigerHandleSkala = 1.0f;   // Form aus dem Handle kleiner als die Zeigergröße des Bildschirms: so viel größer zeichnen
	ID3D11VertexShader* mVsVoll = nullptr; ID3D11VertexShader* mVsZeiger = nullptr;
	ID3D11PixelShader* mPsLupe = nullptr; ID3D11PixelShader* mPsZeiger = nullptr;
	ID3D11VertexShader* mVsRahmen = nullptr; ID3D11PixelShader* mPsRahmen = nullptr;
	ID3D11Buffer* mKonstanten = nullptr;
	// Kantenscharf: Vorstufen-Texturen (klar = entfärbte Quelle, Tonfarben, Zweiton-Gewicht, Kantenmodell), je einmal pro neuem Bildschirmbild
	static constexpr int KLAR_N = 6;
	ID3D11Texture2D* mKlarTex[KLAR_N] = {}; ID3D11ShaderResourceView* mKlarSicht[KLAR_N] = {}; ID3D11RenderTargetView* mKlarZiel[KLAR_N] = {}; // 0 klar (8 Bit), 1 Zweiton-Gewicht (2 x 8 Bit), 2 Kantenmodell (4 x 16 Bit), 3/4 Tonfarben A/B (8 Bit)
	ID3D11PixelShader* mPsKlar = nullptr; ID3D11PixelShader* mPsMasse = nullptr; ID3D11PixelShader* mPsExt = nullptr; ID3D11PixelShader* mPsModell = nullptr;
	// Teilpixel-Raster (Super-Auflösung, nur ab Zoom 2): Deckung je Quellpixel (T), Fehler (E), Raster (G, zwei im Wechsel) - alles nur im Gebiet
	static constexpr int SR_S = 3;          // Teilpixel je Quellpixel und Richtung (KS_S im Shader)
	static constexpr int SR_DURCHGAENGE = 10;  // Durchgänge der Rückrechnung für Graustufen-Schrift (bis 0.2.3: 5; Dirigent A3a: 10, Ecken eckiger, Prüfstand)
	ID3D11Texture2D* mSrTex[4] = {}; ID3D11ShaderResourceView* mSrSicht[4] = {}; ID3D11RenderTargetView* mSrZiel[4] = {};   // 0 T, 1 E, 2 G, 3 G'
	ID3D11PixelShader* mPsSrT = nullptr; ID3D11PixelShader* mPsSrInit = nullptr; ID3D11PixelShader* mPsSrFehler = nullptr; ID3D11PixelShader* mPsSrUpdate = nullptr; ID3D11PixelShader* mPsSrGlaetten = nullptr;
	float mKsZoom = 1;
	Konstanten mLetzteK{};
	bool mKlarGueltig = false; int mKlarEntfaerben = -1; int mKlarB = 0, mKlarH = 0;   // mKlarB/H: Größe der Vorstufen-Texturen = Größe des berechneten Gebiets
	int mRegX = 0, mRegY = 0;               // linke obere Ecke des berechneten Gebiets (Quell-Pixel)
	ID3D11SamplerState* mPunkt = nullptr; ID3D11SamplerState* mLinear = nullptr;
	ID3D11BlendState* mMischen = nullptr;
	ID3D11Texture2D* mZlGrund = nullptr; ID3D11ShaderResourceView* mZlGrundSicht = nullptr; UINT mZlGrundB = 0, mZlGrundH = 0; DXGI_FORMAT mZlGrundFormat = DXGI_FORMAT_UNKNOWN;   // Kopie der Ausgabe vor dem Zeiger-Lokator (Grundhelligkeit unter dem Saum)
	std::vector<uint8_t> mZeigerPuffer;
	double mLetzteZeichenMs = 0;
	float mTestSchutzAus = 0;             // nur Selbsttest: Kantenscharf ohne Foto-Schutz (Gegenprobe)
	float mTestTonAus = 0;                // nur Selbsttest/Fehlersuche: kantenscharf ohne ortsnahe Tonfarben (Gegenprobe)
	float mTestSmartLinieAus = 0;         // nur Selbsttest/Fehlersuche: smarte Invertierung ohne Rahmenlinien-Regel (Gegenprobe)
	float mTestSmartVerbAus = 0;          // nur Selbsttest/Fehlersuche: smarte Invertierung ohne Verbindungs-Regel am Fotorand (Gegenprobe Schatten hinter der Rahmenlinie)
	bool mTestZLokAlt = false;            // nur Selbsttest: Zeiger-Lokator mit dem alten schmalen dunklen Saum (Gegenprobe)
	float mTestSpitzenAlt = 0;            // nur Selbsttest/Fehlersuche: Säume entfernen mit alter Gleichheits-Regel (Gegenprobe Spitzen/Enden von Strichen)
	float mTestFotoFlaecheAus = 0;        // nur Selbsttest/Fehlersuche: kantenscharf ohne Foto-Flächen-Erkennung (Gegenprobe Briefmarken/Fotokanten)
	float mZweiMass = 0.5f;               // "zweifarbig": Ringe wachsen mit der Windows-Skalierung (DPI/192: 100 % = 0,5, 200 % = 1); Selbsttest-Bilder sind 100 %; --lupe-datei: Bit 128 = 0,5, sonst 1
	bool mQsZweiAlt = false;              // Leistungswächter ab Stufe 2: "zweifarbig" mit der alten Regel (billiger)
	bool mTestKornAus = false;            // nur Selbsttest/Fehlersuche: smart invertiert ohne Korn-Regel (Runde 52: gemalte Bilder)
	bool mTestKornTeilAus = false;        // nur Selbsttest/Fehlersuche: Korn-Regel ohne Halbfenster (Runde 54: Randstreifen gemalter Bilder)
	bool mTestVerlaufAus = false;         // nur Selbsttest/Fehlersuche: smart invertiert ohne Verlaufs-Erkennung (Gegenprobe weiche Fotoränder)
	bool mTestZweiV1 = false;             // nur Selbsttest/Fehlersuche: "zweifarbig" ohne die Regeln vom 28.10. (Ring-22-Bedingung der Fläche, Ecken-Regel; Gegenprobe große fette Überschriften)
	bool mTestLaufAlt = GetEnvironmentVariableW(L"FREIELUPE_VOR_14DEZ", nullptr, 0) > 0;   // 14.12.2026: Gegenprobe/Messung - Tonfarben dünner Linien wie vor der Regel (--lupe-datei Bit 262144)
	bool mTestKernAlt = false;            // nur Selbsttest/Fehlersuche: kantenscharf ohne die Tintenkern-Regel vom 11.12.2026 (--lupe-datei Bit 131072)
	bool mTestWeichAus = false;           // nur Selbsttest/Fehlersuche: "zweifarbig" ohne die Regel "weicher Verlauf = Grund" vom 29.10. (--lupe-datei Bit 8192)
	bool mTestLinieAus = false;           // nur Selbsttest/Fehlersuche: "zweifarbig" ohne die Linien-/Kanten-Regel vom 29.10. (Gegenprobe; --lupe-datei Bit 4096)
	bool mTestWissenAus = false;          // nur Selbsttest/Fehlersuche: "zweifarbig" ohne das Textwissen aus NVDA (Gegenprobe; --lupe-datei Bit 2048)
	std::vector<TextNeu::WissenLauf> mTestWissenLaeufe;   // nur Selbsttest/Fehlersuche: feste Läufe statt der von NVDA (--lupe-datei mit FREIELUPE_WISSEN)
	bool mTestZweiAlt = false;            // nur Selbsttest/Fehlersuche: "zweifarbig" mit der alten Regel (mittlere Helligkeit, Gegenprobe Farbflächen)
	float mTestEckeAlt = 0;               // nur Selbsttest/Fehlersuche: Ecken-Regel mit den alten Rein-Schwellen 0,12/0,25 (Gegenprobe Serifen-Zacken)
	int mTestRegVersatzX = 0, mTestRegVersatzY = 0;   // nur Selbsttest: das Gebiet der Vorstufen um so viele Pixel verschieben (muss am Bild nichts ändern)
	std::string mShaderFehler;
	double mShaderMs = 0;                 // Dauer des letzten Shader-Aufbaus (Übersetzen und Anlegen)
	// Etappe A
	ID3D11PixelShader* mPsMarke = nullptr; ID3D11PixelShader* mPsFinder = nullptr; ID3D11PixelShader* mPsFoto = nullptr; ID3D11PixelShader* mPsFoto2 = nullptr; ID3D11PixelShader* mPsZLok = nullptr; ID3D11PixelShader* mPsWort = nullptr; ID3D11PixelShader* mPsEinf = nullptr;
	struct FotoTex { ID3D11Texture2D* t = nullptr; ID3D11ShaderResourceView* s = nullptr; ID3D11RenderTargetView* z = nullptr; };
	FotoTex mFotoT[4];                    // smarte Invertierung, je 4x4-Block: 0 roh, 1 und 2 Zwischenstufen der Morphologie, 3 fertig (t10)
	float mTestSmartAlt = 0, mTestFinderAlt = 0;   // nur Selbsttest: alte Darstellungen als Gegenprobe (1 = alt)
	float mTestSmartEps2 = 0.0016f;       // Farbabstand zum Quadrat in der rohen Foto-Maske (alt: 0,000144)
	int mFotoB = 0, mFotoH = 0; bool mFotoGueltig = false; uint64_t mFotoStand = 0;
	FotoTex mFotoF;                          // Füllmaske vom Löcherfüllen (t13), von der CPU gerechnet und hochgeladen
	struct FuellPlatz { ID3D11Texture2D* m2 = nullptr; ID3D11Texture2D* m0 = nullptr; uint64_t folge = 0; bool offen = false; };
	FuellPlatz mFuellRing[3];                // Ring aus Lese-Kopien (Maske und rohe Maske), ohne Warten abgeholt
	uint64_t mFuellFolge = 0, mFuellStandQ = ~0ull; int mFuellOffen = 0; ULONGLONG mFuellLetzte = 0, mFuellEingereiht = 0; bool mFuellNachholen = false;
	std::vector<uint8_t> mFuellF;            // zuletzt hochgeladene Füllmaske (leer = alles 0)
	bool mTestSynchron = false;              // nur Selbsttest/--smart-datei: Löcherfüllen wartet auf die Grafikkarte (sonst asynchron, 1-2 Bilder später)
	bool mTestKeinFuellen = false;           // nur Selbsttest/--smart-datei: Löcherfüllen aus (Gegenprobe: Stand davor)
	std::string mFuellInfo; double mFuellAnalyseMs = 0; double mFuellMs = 0; int mFuellRechtecke = 0;   // letzte Dauer (ms) und Anzahl gefüllter Rechtecke des Löcherfüllens
	float mFinderP = -1.0f;                // Fortschritt des Zeiger-Finders im nächsten Bild (<0 aus); setzt laufen() bzw. der Selbsttest
	float mZlokSicht = 1.0f;               // Sichtbarkeit des Zeiger-Lokators im nächsten Bild (0..1; setzt laufen(), der Selbsttest lässt 1)
	bool mZlokZeigen = false, mWortZeigen = false;   // Zeiger-Lokator / Wort-Marke im nächsten Bild zeichnen (von etappeAFuellen bestimmt)
	bool mMarkeZeigen = false;             // Schreibmarke im nächsten Bild zeichnen (von etappeAFuellen bestimmt)
	bool mTestFarbeErzwingen = false;      // nur Selbsttest: Farbanpassung auch bei neutralen Werten rechnen
	// Etappe B
	ID3D11PixelShader* mPsRahmenB = nullptr;
	bool mLinsenRahmen = false;            // Rahmen um Linse/Zeile im nächsten Bild (setzt laufen() bzw. der Selbsttest)
	bool mUebAktiv = false;                // Übersicht im nächsten Bild: Rahmen zeichnen
	float mUebL = 0, mUebO = 0, mUebR = 0, mUebU = 0;   // Übersichts-Rahmen in Ausgabe-Pixeln
	bool mUebRand = false;                 // Übersicht verkleinert (Ausgabe kleiner als der Bildschirm): Fläche rechts/unten dunkel
	bool mRahmenBZeigen = false;           // von etappeBFuellen bestimmt
	ID2D1Factory1* mD2dFabrik = nullptr; ID2D1Device* mD2dGeraet = nullptr; ID2D1DeviceContext* mD2dKontext = nullptr;
	ID2D1Bitmap1* mD2dBitmap = nullptr; ID2D1SolidColorBrush* mD2dPinsel = nullptr; IDWriteFactory* mDwFabrik = nullptr;
	// Zwischenspeicher der Lesezeile (nur neu bauen, wenn sich Text oder Aussehen geändert haben)
	uint32_t mLzGesehen = 0xFFFFFFFFu;
	std::wstring mLzText; int mLzMarkeA = -1, mLzMarkeL = -1;
	float mLzAnteil = 0.18f, mLzSchriftHoehe = 0; uint32_t mLzFarbeSchrift = 0, mLzFarbeGrund = 0, mLzFarbeMarke = 0;
	IDWriteTextFormat* mLzFormat = nullptr; IDWriteTextLayout* mLzLayout = nullptr;
	float mLzBreite = 0, mLzMarkeX = 0; std::vector<D2D1_RECT_F> mLzMarkeRechtecke;
	// Hinweis-Plakette (hinweisZeichnen): Layout wird nur bei neuem Text, neuer Skalierung oder neuer Ausgabebreite gebaut
	uint32_t mHnGesehen = 0xFFFFFFFFu; std::wstring mHnText; uint32_t mHnSchrift = 0, mHnGrund = 0;
	IDWriteTextFormat* mHnFormat = nullptr; IDWriteTextLayout* mHnLayout = nullptr; float mHnMass = 0, mHnAusB = 0, mHnBreite = 0, mHnHoehe = 0, mHnSchriftPx = 0;
	const bool mOhneErfassung = GetEnvironmentVariableW(L"FREIELUPE_OHNE_ERFASSUNG", nullptr, 0) > 0;

#include "textneu-maschine.inc"
#include "kachelspeicher.inc"
#define ZF_TEIL_MASCHINE
#include "zeigerform.inc"
#undef ZF_TEIL_MASCHINE

	// Fehlersuche (nur mit FREIELUPE_MODELLDUMP): das Kantenmodell eines Ausschnitts als Fließkommazahlen (4 je Pixel: nx, ny, g1, g2) in eine Datei.
	void modellDump(const std::wstring& pfad, int x0, int y0, int b, int h) {
		if (GetEnvironmentVariableW(L"FREIELUPE_MODELLDUMP", nullptr, 0) == 0 || !mKlarTex[2]) return;
		D3D11_TEXTURE2D_DESC md{}; mKlarTex[2]->GetDesc(&md); md.BindFlags = 0; md.Usage = D3D11_USAGE_STAGING; md.CPUAccessFlags = D3D11_CPU_ACCESS_READ; md.MiscFlags = 0;
		ID3D11Texture2D* st = nullptr;
		if (FAILED(mGeraet->CreateTexture2D(&md, nullptr, &st))) return;
		mKontext->CopyResource(st, mKlarTex[2]);
		D3D11_MAPPED_SUBRESOURCE mm;
		if (SUCCEEDED(mKontext->Map(st, 0, D3D11_MAP_READ, 0, &mm))) {
			auto halbZuFloat = [](uint16_t hv) {
				const uint32_t vz = (hv & 0x8000u) << 16, ex = (hv >> 10) & 0x1Fu, ma = hv & 0x3FFu; uint32_t bits; float f;
				if (ex == 0) { f = std::ldexp(float(ma), -24); return vz ? -f : f; }
				bits = ex == 31 ? (vz | 0x7F800000u | (ma << 13)) : (vz | ((ex + 112u) << 23) | (ma << 13));
				memcpy(&f, &bits, 4); return f; };
			std::vector<float> aus(size_t(b) * h * 4);
			for (int yy = 0; yy < h; yy++) for (int xx = 0; xx < b; xx++) for (int k = 0; k < 4; k++)
				aus[(size_t(yy) * b + xx) * 4 + k] = halbZuFloat(((const uint16_t*)((const uint8_t*)mm.pData + size_t(y0 + yy) * mm.RowPitch))[(x0 + xx) * 4 + k]);
			HANDLE dh = CreateFileW(pfad.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (dh != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(dh, aus.data(), DWORD(aus.size() * 4), &n, nullptr); CloseHandle(dh); }
			mKontext->Unmap(st, 0);
		}
		freigeben(st);
	}

	// Die Kopie des Bildschirms bekommt eine Mip-Kette: verkleinerte Fassungen für die Umgebungs-Helligkeit.
	HRESULT quelleAnlegen(const void* anfang) {
		D3D11_TEXTURE2D_DESC td{}; td.Width = mBreite; td.Height = mHoehe; td.MipLevels = 0; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
		HRESULT hr = mGeraet->CreateTexture2D(&td, nullptr, &mKopie);
		mKopieNeu = true;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateShaderResourceView(mKopie, nullptr, &mKopieSicht);
		if (SUCCEEDED(hr) && anfang) { mKontext->UpdateSubresource(mKopie, 0, nullptr, anfang, UINT(mBreite * 4), 0); mKontext->GenerateMips(mKopieSicht); mMipsAlt = false; }
		klarUngueltig();
		return hr;
	}

	void merkeFehler(HRESULT hr) { std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.fehler = (int32_t)hr; }

	// ---------- Schwache Hardware: Gerät mit Feature-Level-Rückfall, Leistungswächter (Entscheidungslogik: qsSchritt oben) ----------
	D3D_FEATURE_LEVEL mFeatureLevel = D3D_FEATURE_LEVEL_11_0;
	bool mEinfach = false;               // Feature-Level unter 11_0: einfache Shader (ps_4_0), kein kantenscharf, keine smarte Invertierung
	bool mSoftware = false;              // Gerät ist WARP (Software)
	int mTestGeraet = -1;                // nur Tests/Messungen: -1 = Umgebungsvariable FREIELUPE_GERAET gilt; sonst 0x10000 = WARP, untere 16 Bit = höchstes Feature-Level (0 = 11_0)
	QsZustand mQsZ; int mQsWunsch = -1; float mQsZoom = 0;
	double mQsBudgetMs = 1000.0 / 60.0;  // Bildwechsel des Bildschirms (aufbauen)
	double mQsGpuLetzte = -1; LARGE_INTEGER mQsLetztesPresent{}; int mQsZaehler = 0;
	bool mQsEinmalig = false;   // das Bild enthielt einmalige Arbeit (Schrift neu: neue Liste aufgenommen) - es zählt nicht für den Wächter
	bool mQsEntfAus = false;             // der Wächter hat "Säume entfernen" abgeschaltet
	bool mQsVorstufeSelten = false;      // der Wächter lässt die Vorstufen (kantenscharf, smarte Invertierung) nur selten neu rechnen
	double mKlarBerechnetMs = -1.0e12, mFotoBerechnetMs = -1.0e12; bool mKlarRegionNeu = false;
	// Vorstufe nur im geänderten Gebiet: gesammelte Änderungs-Rechtecke (Quellpixel) seit der letzten Berechnung, daraus Scherenrechtecke (Gebietspixel).
	std::vector<RECT> mKlarSchmutz; std::vector<D3D11_RECT> mKlarScheren; ID3D11RasterizerState* mRsSchere = nullptr;
	// Änderungen seit dem letzten gezeichneten Bild (nur im Blick wird gezeichnet) und ob die Verkleinerungsstufen der Kopie veraltet sind (nur "zweifarbig" braucht sie)
	std::vector<RECT> mUngezeichnet; bool mUngezeichnetAlles = false, mZeigerFormNeu = false, mMipsAlt = true;
	long long mKlarFlaeche = 0, mKlarFlaecheVoll = 0;   // zuletzt gerechnete Fläche (Gebietspixel) und die des ganzen Gebiets - für Messung und Selbsttest
	void klarSchmutz(const std::vector<RECT>& r, bool alles) {
		if (alles) { klarUngueltig(); mKlarSchmutz.clear(); return; }
		for (const RECT& x : r) if (x.right > x.left && x.bottom > x.top) mKlarSchmutz.push_back(x);
		if (mKlarSchmutz.size() > 256) { klarUngueltig(); mKlarSchmutz.clear(); }   // sehr viele kleine Änderungen: einmal ganz
	}
	// Aus den gesammelten Änderungen die Scherenrechtecke bauen: im Gebiet, um KS_RAND vergrößert (so weit reichen alle Vorstufen-Durchgänge zusammen in die
	// Nachbarschaft), überlappende zusammengelegt. Rückgabe false = lieber alles rechnen (große Fläche, zu viele Stücke).
	bool klarScherenBauen() {
		mKlarScheren.clear();
		std::vector<RECT> st;
		for (const RECT& x : mKlarSchmutz) {
			RECT g{ std::max<LONG>(0, x.left - mRegX - 2 * KS_RAND), std::max<LONG>(0, x.top - mRegY - 2 * KS_RAND), std::min<LONG>(mKlarB, x.right - mRegX + 2 * KS_RAND), std::min<LONG>(mKlarH, x.bottom - mRegY + 2 * KS_RAND) };
			if (g.right > g.left && g.bottom > g.top) st.push_back(g);
		}
		for (bool weiter = true; weiter;) {   // überlappende (oder sich berührende) zusammenlegen
			weiter = false;
			for (size_t i = 0; i < st.size() && !weiter; i++) for (size_t j = i + 1; j < st.size(); j++) {
				if (st[i].left <= st[j].right && st[j].left <= st[i].right && st[i].top <= st[j].bottom && st[j].top <= st[i].bottom) {
					st[i] = RECT{ std::min(st[i].left, st[j].left), std::min(st[i].top, st[j].top), std::max(st[i].right, st[j].right), std::max(st[i].bottom, st[j].bottom) };
					st.erase(st.begin() + long(j)); weiter = true; break;
				}
			}
		}
		long long flaeche = 0; for (const RECT& g : st) flaeche += (long long)(g.right - g.left) * (g.bottom - g.top);
		if (st.size() > 12 || flaeche * 10 > (long long)mKlarB * mKlarH * 6) return false;   // über 60 % des Gebiets: ganz rechnen ist nicht teurer
		for (const RECT& g : st) mKlarScheren.push_back(D3D11_RECT{ g.left, g.top, g.right, g.bottom });
		return true;
	}
	// Zeichnet ein Vollbild-Dreieck, beschränkt auf die Scherenrechtecke (s = Raster je Gebietspixel: 1 oder SR_S). Ohne Scheren: alles.
	void zeichneGeschert(int s) {
		if (mKlarScheren.empty()) { mKontext->Draw(3, 0); return; }
		if (!mRsSchere) {
			D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; rd.ScissorEnable = TRUE;
			if (FAILED(mGeraet->CreateRasterizerState(&rd, &mRsSchere))) { mRsSchere = nullptr; mKontext->Draw(3, 0); return; }
		}
		mKontext->RSSetState(mRsSchere);
		for (const D3D11_RECT& r : mKlarScheren) { const D3D11_RECT q{ r.left * s, r.top * s, r.right * s, r.bottom * s }; mKontext->RSSetScissorRects(1, &q); mKontext->Draw(3, 0); }
		mKontext->RSSetState(nullptr);
	}
	static constexpr double QS_VORSTUFE_MIN_MS = 120.0, QS_FOTO_MIN_MS = 300.0;
	int mQsTestAnzahl = 0;               // nur Selbsttest: Anzahl Stufenwechsel durch qsNachBild
	bool mTestQsWaechter = false;        // nur Selbsttest (Gegenprobe): der alte Leistungswächter darf Stufen wechseln (qsNachBild)

	// Legt das Grafikgerät an: Feature-Level 11_0, fällt auf 10_1 und 10_0 zurück (alte Grafikkarten). FREIELUPE_GERAET (z. B. "warp", "10_0", "warp10_1")
	// und mTestGeraet erlauben es, schwache Hardware nachzustellen (WARP ist Software, kann auch 10_0).
	HRESULT geraetErzeugen(IDXGIAdapter* adapter) {
		bool warp = false; int hoechste = 0xB000;
		{
			wchar_t b[64]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_GERAET", b, 64);
			if (n > 0 && n < 64) {
				std::wstring t(b); for (auto& c : t) c = wchar_t(towlower(c));
				if (t.find(L"warp") != std::wstring::npos) warp = true;
				if (t.find(L"10_0") != std::wstring::npos) hoechste = 0xA000; else if (t.find(L"10_1") != std::wstring::npos) hoechste = 0xA100;
			}
		}
		if (mTestGeraet >= 0) { warp = (mTestGeraet & 0x10000) != 0; hoechste = (mTestGeraet & 0xFFFF) ? (mTestGeraet & 0xFFFF) : 0xB000; }
		static const D3D_FEATURE_LEVEL alle[3] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
		int ab = 0; while (ab < 2 && int(alle[ab]) > hoechste) ab++;
		D3D_FEATURE_LEVEL erreicht = D3D_FEATURE_LEVEL_11_0;
		const HRESULT hr = D3D11CreateDevice(warp ? nullptr : adapter, warp ? D3D_DRIVER_TYPE_WARP : (adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE), nullptr,
			D3D11_CREATE_DEVICE_BGRA_SUPPORT, alle + ab, UINT(3 - ab), D3D11_SDK_VERSION, &mGeraet, &erreicht, &mKontext);
		if (SUCCEEDED(hr)) { mFeatureLevel = erreicht; mEinfach = erreicht < D3D_FEATURE_LEVEL_11_0; mSoftware = warp; }
		return hr;
	}

	// Bildwechsel des Bildschirms in ms (aus der Anzeigefrequenz; FREIELUPE_BUDGET_MS überschreibt, nur für Tests)
	static double bildwechselMs(const wchar_t* geraetName) {
		wchar_t b[32]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_BUDGET_MS", b, 32);
		if (n > 0 && n < 32) { const double v = _wtof(b); if (v >= 2.0 && v <= 200.0) return v; }
		DEVMODEW dm{}; dm.dmSize = sizeof(dm);
		if (geraetName && EnumDisplaySettingsW(geraetName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency >= 24 && dm.dmDisplayFrequency <= 500) return 1000.0 / double(dm.dmDisplayFrequency);
		return 1000.0 / 60.0;
	}

	// Wirksame Einstellung (Stufe des Wächters UND Feature-Level) - das, was wirklich gezeichnet wird
	// Die gewählte Einstellung, soweit das Gerät sie überhaupt kann (Feature-Level unter 11_0: kein kantenscharf, keine smarte Invertierung, kein Säume-entfernen)
	void qsWunsch(int& g, int& e, int& f) const {
		g = gGlaettung.load(); e = gEntfaerben.load(); f = gFilter.load();
		if (mEinfach) { if (g == 3) g = 2; if (f == 4) f = 0; e = 0; }
	}
	QsKonfig qsWirksam(int stufe) const { int g, e, f; qsWunsch(g, e, f); return qsKonfig(stufe, g, e, f); }
	void qsVeroeffentlichen() {
		const QsKonfig k = qsWirksam(gAutoQualitaet.load() ? mQsZ.stufe : 0);
		LmQualitaet q{};
		q.stufe = gAutoQualitaet.load() ? mQsZ.stufe : 0; q.hoechsteStufe = QS_MAX_STUFE; q.glaettung = k.glaettung; q.entfaerben = k.entfaerben; q.filter = k.filter;
		q.automatisch = gAutoQualitaet.load() ? 1 : 0; q.featureLevel = int32_t(mFeatureLevel); q.einfach = mEinfach ? 1 : 0; q.software = mSoftware ? 1 : 0;
		q.wechsel = mQsZ.wechsel; q.budgetMs = mQsBudgetMs; q.kostenMs = mQsZ.ewma;
		std::lock_guard<std::mutex> g(gQualitaetSperre); gQualitaetInfo = q; gQualitaetsStufe = q.stufe;
	}
	// Vor dem Zeichnen: die gewählte Einstellung gegen den Wächter abgleichen; liefert, was wirklich gezeichnet wird.
	QsKonfig qsVorbereiten(float zoom) {
		int g, e, f; qsWunsch(g, e, f);
		const bool an = gAutoQualitaet.load() != 0;
		const int sig = g * 100 + e * 10 + f;
		if (sig != mQsWunsch) { mQsWunsch = sig; qsZuruecksetzen(mQsZ); mQsGpuLetzte = -1; }   // der Nutzer hat neu gewählt: wieder von Stufe 0 aus
		if (!an && (mQsZ.stufe != 0 || mQsZ.wechsel != 0)) { qsZuruecksetzen(mQsZ); mQsGpuLetzte = -1; }
		if (an && std::fabs(zoom - mQsZoom) > 0.001f) { mQsZoom = zoom; qsKostenVergessen(mQsZ); }      // anderer Zoom = andere Kosten: Gedächtnis löschen
		const QsKonfig k = qsKonfig(an ? mQsZ.stufe : 0, g, e, f);
		mQsEntfAus = e != 0 && k.entfaerben == 0; mQsVorstufeSelten = k.vorstufeSelten;
		mQsZweiAlt = an && f == 3 && mQsZ.stufe >= 2;   // "zweifarbig" mit Grundfarben-Suche kostet etwa doppelt so viel: ab Stufe 2 die alte, billige Regel
		// zurückgeschaltet: Speicher der Vorstufen, die nicht mehr gebraucht werden, freigeben (bei 4K ca. 180 MB)
		if (g == 3 && k.glaettung != 3 && mKlarTex[0]) { for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); } srFreigeben(); klarUngueltig(); }
		if (f == 4 && k.filter != 4 && mFotoT[0].t) fotoFreigeben();
		return k;
	}
	// Nach dem Bild: Kosten und Present-Abstand dem Wächter melden
	void qsNachBild(double cpuMs, const LARGE_INTEGER& presentEnde, const LARGE_INTEGER& freq) {
		const double abstand = mQsLetztesPresent.QuadPart ? 1000.0 * double(presentEnde.QuadPart - mQsLetztesPresent.QuadPart) / double(freq.QuadPart) : 0.0;
		mQsLetztesPresent = presentEnde;
		// Neubau Kern (Bauplan 2.4): keine Stufenwechsel mehr im Betrieb - die Anpassung an schwache Hardware macht allein das Kachel-Budget (kachelspeicher.inc),
		// unsichtbar und ohne "Glättung geht mal, mal nicht". lm_setzeAutoQualitaet/lm_holeQualitaet bleiben als Schnittstelle, die Stufe bleibt 0. Die reine
		// Entscheidungslogik qsSchritt bleibt (Selbsttest), wird hier aber nur noch mit mTestQsWaechter (Gegenprobe im Selbsttest) gerufen.
		if (!gAutoQualitaet.load() || !mTestQsWaechter) { if ((++mQsZaehler & 63) == 0) qsVeroeffentlichen(); return; }
		if (mQsEinmalig) { mQsEinmalig = false; mQsGpuLetzte = -1; return; }   // einmalige Arbeit ist kein Zeichen eines zu langsamen Rechners
		const double kosten = std::max(cpuMs, mQsGpuLetzte);
		const int alt = mQsZ.stufe;
		int g, e, f; qsWunsch(g, e, f);
		const double ewmaVorher = mQsZ.ewma;
		const int neu = qsSchritt(mQsZ, QsEingabe{ kosten, abstand, mQsBudgetMs, zeitMs() }, g, e, f);
		if (neu != alt) {
			char t[200]; snprintf(t, sizeof t, "Wechsel %d->%d: Kosten %.1f (CPU %.1f, GPU %.1f), Abstand %.1f, Mittel vorher %.1f ms; ", alt, neu, kosten, cpuMs, mQsGpuLetzte, abstand, ewmaVorher);
			std::lock_guard<std::mutex> gl(gTnGruendeSperre); gQsWechselLog += t; if (gQsWechselLog.size() > 1200) gQsWechselLog.erase(0, gQsWechselLog.size() - 1200); mQsGpuLetzte = -1; gSchmutz++; mQsTestAnzahl++; qsVeroeffentlichen(); }
		else if ((++mQsZaehler & 31) == 0) qsVeroeffentlichen();
	}

	// Nur-Bildschirm (lm_setzeNurBildschirm) wirksam und der Punkt liegt außerhalb dieses Bildschirms? Dann folgt die Lupe nicht (Maus, Fokus), und der eigene
	// Zeiger bleibt weg - der echte ist dort normal zu sehen. Wirksam heißt: unser Bildschirm liegt im gesetzten Rechteck (sonst gilt "alle").
	bool nurAussen(POINT p) const {
		RECT nur; { std::lock_guard<std::mutex> g(gNurSperre); nur = gNur; }
		if (!nurGesetzt(nur)) return false;
		if (mBildschirm.left < nur.left || mBildschirm.top < nur.top || mBildschirm.right > nur.right || mBildschirm.bottom > nur.bottom) return false;
		return !PtInRect(&nur, p);
	}

	// Gibt es unseren Ausgang noch, mit demselben Rechteck? (Sonst wurde ein Bildschirm abgesteckt/umgestellt: Neuaufbau nötig, nicht nur neue Erfassung.)
	// Leere Liste (gesperrt, Remotedesktop getrennt, kurz während des Umsteckens) gilt als unverändert: dann nur die Erfassung neu versuchen.
	bool bildschirmUnveraendert() const {
		const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen();
		if (liste.empty()) return true;
		for (const BildschirmInfo& b : liste) if (b.adapter == mAdapterNr && b.ausgang == mAusgangNr && EqualRect(&b.rect, &mBildschirm)) return true;
		return false;
	}

	// Wechselt auf den Bildschirm, in dem `spur` liegt (nur wenn es ein anderer ist als der heutige).
	// Alles wird neu aufgebaut (Gerät auf dem Adapter des Ausgangs, Fenster, Kette, Erfassung): einfach und für
	// jede Adapter-Kombination richtig, kostet ein kurzes Flackern. Scheitert der Aufbau, geht es zurück auf den alten
	// Bildschirm (mWechselFehlgeschlagen = true). Rückgabe nur dann ein Fehler, wenn auch das scheitert.
	HRESULT pruefeBildschirmwechsel(POINT spur, bool& gewechselt) {
		gewechselt = false;
		const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen();
		if (liste.empty()) return S_OK;
		std::vector<RECT> r; for (const auto& b : liste) r.push_back(b.rect);
		const int i = waehleBildschirm(r.data(), int(r.size()), spur.x, spur.y);
		if (i < 0) return S_OK;
		const BildschirmInfo ziel = liste[i];
		if (ziel.adapter == mAdapterNr && ziel.ausgang == mAusgangNr && EqualRect(&ziel.rect, &mBildschirm)) return S_OK;
		BildschirmInfo alt{ mAdapterNr, mAusgangNr, mBildschirm }; alt.echt = mEchtBildschirm; alt.schein = mScheinNr;
		// Zeigerform merken: Windows meldet sie nur bei Änderung, die neue Erfassung würde sonst ohne Zeiger starten.
		const std::vector<uint8_t> formDaten = mFormDaten; const DXGI_OUTDUPL_POINTER_SHAPE_INFO formInfo = mFormInfo;
		abbauen();
		HRESULT hr = aufbauen(&ziel);
		if (FAILED(hr)) {
			abbauen();
			mWechselFehlgeschlagen = true; gBsWechselFehler++;
			hr = aufbauen(&alt);
			if (FAILED(hr)) return hr;
		} else { gewechselt = true; gBsWechsel++; }
		if (!formDaten.empty()) zeigerFormSetzen(formDaten.data(), formInfo);
		return S_OK;
	}

	// ziel = nullptr: der Bildschirm, auf dem gerade die Maus steht (beim Start).
	HRESULT aufbauen(const BildschirmInfo* ziel = nullptr) {
		BildschirmInfo wahl{ 0, 0, {} };
		if (ziel) wahl = *ziel;
		else {
			const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen();
			if (!liste.empty()) {
				std::vector<RECT> r; for (const auto& b : liste) r.push_back(b.rect);
				POINT m{}; GetCursorPos(&m);
				wahl = liste[waehleBildschirm(r.data(), int(r.size()), m.x, m.y)];
			}
		}
		mAdapterNr = wahl.adapter; mAusgangNr = wahl.ausgang;
		HRESULT hr;
		if (wahl.adapter == 0) // wie bisher: Standard-Adapter (Feature-Level 11_0, fällt auf 10_1/10_0 zurück)
			hr = geraetErzeugen(nullptr);
		else { // Ausgang hängt an einer anderen Grafikkarte: Gerät genau auf diesem Adapter
			IDXGIFactory1* fab = nullptr; IDXGIAdapter1* ad = nullptr;
			hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fab);
			if (SUCCEEDED(hr)) hr = fab->EnumAdapters1(UINT(wahl.adapter), &ad);
			if (SUCCEEDED(hr)) hr = geraetErzeugen(ad);
			freigeben(ad); freigeben(fab);
		}
		if (FAILED(hr)) return hr;
		IDXGIDevice* dxgiGeraet = nullptr; IDXGIAdapter* adapter = nullptr; IDXGIOutput* ausgang = nullptr;
		hr = mGeraet->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiGeraet);
		if (SUCCEEDED(hr)) hr = dxgiGeraet->GetAdapter(&adapter);
		if (SUCCEEDED(hr)) hr = adapter->EnumOutputs(UINT(wahl.ausgang), &ausgang);
		if (SUCCEEDED(hr)) hr = ausgang->QueryInterface(__uuidof(IDXGIOutput1), (void**)&mAusgang);
		DXGI_OUTPUT_DESC od{};
		if (SUCCEEDED(hr)) hr = mAusgang->GetDesc(&od);
		freigeben(ausgang); freigeben(adapter); freigeben(dxgiGeraet);
		if (FAILED(hr)) return hr;
		mBildschirm = od.DesktopCoordinates; mEchtBildschirm = od.DesktopCoordinates; mScheinNr = -1;
		if (wahl.schein >= 0) { D3D11_BOX box; if (scheinBox(mEchtBildschirm, wahl.rect, box)) { mBildschirm = wahl.rect; mScheinNr = wahl.schein; } }   // Test-Simulation
		{ const int d = dpiVonBildschirm(mEchtBildschirm); mBsDpi = d > 0 ? d : int(GetDpiForSystem()); gBsDpi = mBsDpi; }   // Dicken, Ringe, Lokator-Größe nach diesem Bildschirm
		mQsBudgetMs = bildwechselMs(od.DeviceName);   // Leistungswächter: Budget = Bildwechsel dieses Bildschirms
		mBreite = mBildschirm.right - mBildschirm.left; mHoehe = mBildschirm.bottom - mBildschirm.top;
		{ std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.breite = mBreite; gMesswerte.hoehe = mHoehe; }

		hr = fensterAufbauen(); if (FAILED(hr)) return hr;
		{ // Lesezeile ist eine Zugabe: scheitert sie, läuft die Lupe ohne sie weiter.
			ID3D11Texture2D* puffer = nullptr;
			HRESULT h2 = mKette->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&puffer);
			if (SUCCEEDED(h2)) h2 = d2dAufbauen(puffer);
			freigeben(puffer);
			if (FAILED(h2)) merkeFehler(h2);
		}
		hr = shaderAufbauen(true); if (FAILED(hr)) return hr;
		hr = erfassungAufbauen(); if (FAILED(hr)) return hr;
		qsKostenVergessen(mQsZ); mQsGpuLetzte = -1; qsVeroeffentlichen();   // neues Gerät/neuer Bildschirm: Kosten neu messen
		{ // Stand für lm_holeBildschirm: Nummer in der Liste von bildschirmeAufzaehlen (-1, wenn dort nicht zu finden)
			const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen(); int nr = -1;
			for (size_t i = 0; i < liste.size(); i++) if (liste[i].adapter == mAdapterNr && liste[i].ausgang == mAusgangNr && EqualRect(&liste[i].rect, &mBildschirm)) { nr = int(i); break; }
			gBsNr = nr; gBsSchein = mScheinNr; gBsL = mBildschirm.left; gBsO = mBildschirm.top; gBsR = mBildschirm.right; gBsU = mBildschirm.bottom; gBsGueltig = 1;
		}
		return S_OK;
	}

	// ---------- Ansicht: AppBar, Fenstergröße, Löcher ----------
	void appBarAbmelden() {
		if (!mAppBarAktiv) return;
		APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = mFenster;
		SHAppBarMessage(ABM_REMOVE, &abd);
		mAppBarAktiv = false;
	}

	// Meldet den Streifen beim Explorer an bzw. passt ihn an (ABM_NEW, ABM_QUERYPOS, ABM_SETPOS). Gibt das Rechteck zurück,
	// das der Explorer zugeteilt hat; scheitert die Anmeldung, bleibt es beim Wunsch (Lupe läuft dann als Überlagerung im Streifen).
	RECT appBarSetzen(int art, RECT wunsch) {
		APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = mFenster; abd.uCallbackMessage = WM_APP + 17;
		if (!mAppBarAktiv) {
			if (!SHAppBarMessage(ABM_NEW, &abd)) return wunsch;
			mAppBarAktiv = true;
		}
		abd.uEdge = appBarKante(art);
		abd.rc = mBildschirm;
		SHAppBarMessage(ABM_QUERYPOS, &abd);
		abd.rc = appBarPassend(abd.rc, art, wunsch.right - wunsch.left, wunsch.bottom - wunsch.top);
		SHAppBarMessage(ABM_SETPOS, &abd);
		return abd.rc;
	}

	// Fenster und Swapchain auf ein neues Rechteck bringen. Alles, was auf den Puffern hängt (Direct2D, Ansicht), wird vorher
	// freigegeben - sonst scheitert ResizeBuffers.
	HRESULT fensterGroesse(RECT ziel) {
		const int b = std::max<int>(1, ziel.right - ziel.left), h = std::max<int>(1, ziel.bottom - ziel.top);
		d2dAbbauen();
		freigeben(mZiel);
		if (mKontext) { mKontext->OMSetRenderTargets(0, nullptr, nullptr); mKontext->ClearState(); mKontext->Flush(); }
		SetWindowPos(mFenster, HWND_TOPMOST, ziel.left, ziel.top, b, h, SWP_NOACTIVATE);
		HRESULT hr = mKette->ResizeBuffers(0, UINT(b), UINT(h), DXGI_FORMAT_UNKNOWN, mKettenFlags);   // gleiche Flags wie beim Anlegen (Wartbares)
		if (FAILED(hr)) return hr;
		mStreifen = { ziel.left, ziel.top, ziel.left + b, ziel.top + h }; mAusB = b; mAusH = h;
		ID3D11Texture2D* puffer = nullptr;
		hr = mKette->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&puffer);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(puffer, nullptr, &mZiel);
		if (SUCCEEDED(hr)) { const HRESULT h2 = d2dAufbauen(puffer); if (FAILED(h2)) merkeFehler(h2); } // Lesezeile ist eine Zugabe
		freigeben(puffer);
		return hr;
	}

	// Etappe B: Fenster der Linse/Zeile (Desktop-Koordinaten) um einen Punkt in Bildschirm-Pixeln.
	RECT schwebendRect(int art, float anteil, float px, float py) const {
		const RECT l = linsenRect(art, anteil, mBreite, mHoehe, px, py);
		return { mBildschirm.left + l.left, mBildschirm.top + l.top, mBildschirm.left + l.right, mBildschirm.top + l.bottom };
	}
	RECT schwebendRectUmMaus(int art, float anteil) const {
		POINT m{}; GetCursorPos(&m);
		return schwebendRect(art, anteil, float(m.x - mBildschirm.left), float(m.y - mBildschirm.top));
	}
	// Wunsch-Rechteck des Fensters für eine Ansicht (beim Aufbau und nach dem Bildschirmwechsel).
	RECT wunschRechteck(int art, float anteil) const {
		if (artSchwebend(art)) return schwebendRectUmMaus(art, anteil);
		return streifenRect(nutz(), art, anteil);   // nutz() = Bildschirm ohne die Lesezeilen-Leiste
	}
	// Linse/Zeile wandert mit der Maus: nur die Lage ändern (Größe bleibt, kein Neuaufbau der Puffer).
	void fensterVerschieben(RECT ziel) {
		const int b = ziel.right - ziel.left, h = ziel.bottom - ziel.top;
		mStreifen = { ziel.left, ziel.top, ziel.left + b, ziel.top + h };
		if (mFenster) SetWindowPos(mFenster, nullptr, ziel.left, ziel.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	}

	// Etappe B: Fenster samt Kette neu anlegen (Wechsel zwischen Flip- und Blt-Kette geht nicht an derselben Kette). Shader, Gerät und Erfassung bleiben.
	HRESULT fensterNeuErstellen() {
		d2dAbbauen();
		freigeben(mZiel);
		if (mKontext) { mKontext->OMSetRenderTargets(0, nullptr, nullptr); mKontext->ClearState(); mKontext->Flush(); }
		if (mWartbar) { CloseHandle(mWartbar); mWartbar = nullptr; } mGeradePresent = false;
		freigeben(mKette);
		freigeben(mDuplikat); // die Bildschirm-Erfassung läuft nicht weiter, während das Fenster ersetzt wird (sonst hängt Present der neuen Kette)
		griffAbbauen(); lokatorAbbauen(); mLokatorKaputt = false;
		appBarAbmelden();
		if (mFenster) { gFensterH = nullptr; DestroyWindow(mFenster); mFenster = nullptr; }
		// Dem Desktop-Kompositor Zeit lassen, das alte Fenster samt Kette ganz freizugeben: ohne diese Pause hing im Versuch das erste Present
		// der neuen Kette für immer (Fenster sofort nach dem Zerstören des alten angelegt); schon 10 ms reichen dort, hier 150 ms Sicherheit.
		{ typedef HRESULT (WINAPI *DwmFlushFn)(); static DwmFlushFn dwmFlush = (DwmFlushFn)GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush"); if (dwmFlush) { dwmFlush(); dwmFlush(); } }
		{ MSG m; const ULONGLONG ende = GetTickCount64() + 150; do { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } Sleep(10); } while (GetTickCount64() < ende); }
		HRESULT hr = fensterAufbauen();
		if (SUCCEEDED(hr)) hr = erfassungAufbauen();
		if (FAILED(hr)) return hr;
		ID3D11Texture2D* puffer = nullptr;
		HRESULT h2 = mKette->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&puffer);
		if (SUCCEEDED(h2)) h2 = d2dAufbauen(puffer);
		freigeben(puffer);
		if (FAILED(h2)) merkeFehler(h2); // Lesezeile ist eine Zugabe
		return S_OK;
	}

	HRESULT ansichtAnwenden(int art, float anteil) {
		mGriffOben = true;   // das Lupenfenster wird gleich verschoben/neu gesetzt: der Griff muss danach wieder darüber liegen
		if (mKetteBlt != artSchwebend(art)) { const HRESULT hr = fensterNeuErstellen(); if (FAILED(hr)) return hr; }
		RECT ziel = nutz();   // Vollbild: der Bildschirm ohne die Lesezeilen-Leiste
		if (art == 0 || artSchwebend(art)) appBarAbmelden();
		if (artAngedockt(art)) {
			ziel = appBarSetzen(art, streifenRect(nutz(), art, anteil));
			if (mLeisteAktiv) { RECT c; if (IntersectRect(&c, &ziel, &mNutz)) ziel = c; }   // Windows hat die Leiste evtl. nicht abgezogen: nie in die Leiste hinein
		}
		else if (artSchwebend(art)) ziel = schwebendRectUmMaus(art, anteil);
		mAngewandtArt = art; mAngewandtAnteil = anteil;
		mAusnahmenNeu = true; // Löcher und der eigene Streifen als Ausnahme neu rechnen
		if (!EqualRect(&ziel, &mStreifen)) {
			if (artSchwebend(art) && ziel.right - ziel.left == mStreifen.right - mStreifen.left && ziel.bottom - ziel.top == mStreifen.bottom - mStreifen.top && mKette && mFenster) { fensterVerschieben(ziel); return S_OK; }
			return fensterGroesse(ziel);
		}
		return S_OK;
	}

	// ---------- Bildschirmteilung: Griff ----------
	void griffAbbauen() {
		if (!mGriff) return;
		gGriffZieht = 0;   // VOR dem Zerstören: WM_CAPTURECHANGED darf den Anteil nicht auf den alten Wert zurückstellen
		HWND h = mGriff; gGriffH = nullptr; mGriff = nullptr; mGriffArt = 0;
		DestroyWindow(h);
	}
	void griffErzeugen(RECT r) {
		WNDCLASSEXW wc{ sizeof(wc) };
		wc.lpfnWndProc = griffProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeGriff";
		RegisterClassExW(&wc);   // schlägt bei einem zweiten Lauf mit "Klasse existiert" fehl - harmlos
		// Gleiche Art Fenster wie das Lupenfenster (gleicher Faden, gleiche Ebene: oberste Fenster), nur mit Maus.
		HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Freie Lupe Griff", WS_POPUP,
			r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
		if (!h) return;   // der Griff ist eine Zugabe: ohne ihn läuft die Lupe weiter
		SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA);
		if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) { DestroyWindow(h); return; }   // sonst würde die Lupe ihren eigenen Griff vergrößern
		mGriff = h; gGriffH = h; mGriffRect = r; mGriffArt = gGriffLage.art; mGriffOben = false;
		ShowWindow(h, SW_SHOWNOACTIVATE);
		SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}
	// Anfasser der Apps-Seite (Knopf oder Lasche): das Griff-Fenster, mit Art 99 markiert.
	void anfasserPruefen(const AnfasserEin& a) {
		if (gAnfZieht.load()) return;   // beim Ziehen bewegt sich das Fenster selbst mit der Maus
		const UINT dpiF = GetDpiForWindow(mFenster);
		const RECT r = anfasserRect(a, a.linie, dpiF ? int(dpiF) : 96);
		if (!mGriff) { griffErzeugen(r); if (mGriff) mGriffArt = 99; return; }
		if (mGriffOben || mGriffArt != 99 || !EqualRect(&r, &mGriffRect)) {
			mGriffArt = 99; mGriffRect = r; mGriffOben = false;
			SetWindowPos(mGriff, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
			InvalidateRect(mGriff, nullptr, TRUE);
		}
	}
	// Jeder Durchlauf der Hauptschleife: Zustand für lm_holeTeilung veröffentlichen, Griff anlegen/verschieben/abbauen.
	// Keine Sperre wird gehalten, während Fensterfunktionen laufen.
	void griffPruefen() {
		const bool angedockt = mFenster && artAngedockt(mAngewandtArt) && !leer(mStreifen);
		{
			TeilungStand st; st.gueltig = angedockt;
			if (angedockt) { st.bildschirm = mBildschirm; st.streifen = mStreifen; st.art = mAngewandtArt; }
			std::lock_guard<std::mutex> g(gTeilungSperre); gTeilungStand = st;
		}
		{ AnfasserEin an; { std::lock_guard<std::mutex> g(gAnfSperre); an = gAnf; }   // Apps-Seite (Tafelkamera): Anfasser statt Griff
			if (an.modus && mFenster) { anfasserPruefen(an); return; }
			if (mGriff && mGriffArt == 99) griffAbbauen();
		}
		if (!angedockt || !gTeilungAn.load()) { griffAbbauen(); return; }
		const UINT dpiF = GetDpiForWindow(mFenster);
		const RECT r = griffRect(mAngewandtArt, mStreifen, griffDickePx(dpiF ? int(dpiF) : 96));
		gGriffLage.art = mAngewandtArt; gGriffLage.bs = nutz(); gGriffLage.st = mStreifen;   // Anteil bezieht sich auf die Nutzfläche (ohne Leiste)
		if (!mGriff) { griffErzeugen(r); return; }
		if (mGriffOben || mGriffArt != mAngewandtArt || !EqualRect(&r, &mGriffRect)) {
			const bool andere = mGriffArt != mAngewandtArt;
			mGriffArt = mAngewandtArt; mGriffRect = r; mGriffOben = false;
			SetWindowPos(mGriff, HWND_TOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE);
			if (andere) InvalidateRect(mGriff, nullptr, TRUE);
		}
	}

	// ---------- Lesezeilen-Leiste (AppBar am Bildschirmrand) ----------
	// In Vollbild und angedockt belegt die Lesezeile eine eigene Leiste (Fenster FreieLupeLeiste); das Lupenfenster schrumpft auf die Nutzfläche (Bildschirm ohne Leiste).
	// Vollbild (Rückmeldung 30.10.: "unterhalb der Taskleiste, der Windowsbildschirm beginnt erst oberhalb der Leseleiste"): KEINE AppBar - Windows stapelt AppBars immer innen neben der
	// Taskleiste. Die Leiste liegt ganz am Bildschirmrand ÜBER der echten Taskleiste und ist klickdurchlässig; sie ist von der Erfassung ausgenommen, das Lupenbild zeigt also den ganzen
	// Bildschirm samt Taskleiste oberhalb der Leiste, und Klicks treffen die echte Taskleiste darunter. Arbeitsfläche und Fenster von Windows bleiben, wie sie sind.
	// Angedockt/Teilung: dort sieht man den echten Bildschirm neben der Lupe, die Taskleiste darf nicht verdeckt werden -> AppBar (wie der Streifen, innen neben der Taskleiste).
	// Die Leiste meldet sich VOR dem Streifen der Teilung an (Reihenfolge entscheidet, wer an der Kante näher am Rand sitzt); kommt sie dazu, wird der Streifen neu angemeldet.
	// Linse/Zeile (Art 5, 6) und ein Fehler beim Anlegen: die alte Überlagerung (lesezeileZeichnen) bleibt.
	RECT nutz() const { return mLeisteAktiv ? mNutz : mBildschirm; }   // Fläche, die Lupe (und Teilung) unter sich aufteilen

	static LRESULT CALLBACK leisteProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
		if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
		if (m == WM_ERASEBKGND) return 1;
		if (m == WM_PAINT) { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); gLeisteMalen = true; return 0; }   // neu malen im Zeichenfaden (leisteMalen)
		return DefWindowProcW(h, m, w, l);
	}
	bool leisteErzeugen(RECT r) {
		WNDCLASSEXW wc{ sizeof(wc) };
		wc.lpfnWndProc = leisteProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeLeiste"; wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512) /* IDC_ARROW */);
		RegisterClassExW(&wc);   // zweiter Lauf: "Klasse existiert" - harmlos
		// Oberstes Fenster schon bei CreateWindowEx (sonst landet es nicht im UIAccess-Band), nie aktiv, kein Eintrag in der Taskleiste.
		HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"Freie Lupe Leiste", WS_POPUP,
			r.left, r.top, std::max<int>(1, r.right - r.left), std::max<int>(1, r.bottom - r.top), nullptr, nullptr, wc.hInstance, nullptr);
		if (!h) { mLeisteKaputt = true; return false; }
		SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA);   // deckend; LAYERED + TRANSPARENT = klickdurchlässig auch für andere Programme (Taskleiste darunter)
		// PFLICHT wie beim Griff: sonst erfasst die Lupe ihre eigene Leiste. Scheitert es, gibt es keine Leiste (Überlagerung).
		if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) { DestroyWindow(h); mLeisteKaputt = true; return false; }
		mLeiste = h; gLeisteH = h; mLeNeuMalen = true;
		return true;
	}
	// Direct2D-Zeichenfläche des Leistenfensters (eigene Fabriken: die der Lupe gehören den Puffern der Kette und verschwinden mit ihnen).
	bool leisteZielBauen() {
		if (!mLeiste) return false;
		if (!mLeFabrik && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, (void**)&mLeFabrik))) return false;
		if (!mLeDw && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&mLeDw))) return false;
		RECT rc{}; GetClientRect(mLeiste, &rc);
		const D2D1_SIZE_U gr = D2D1::SizeU(UINT32(std::max<LONG>(1, rc.right)), UINT32(std::max<LONG>(1, rc.bottom)));
		if (mLeZiel) { mLeZiel->Resize(gr); return true; }
		const D2D1_RENDER_TARGET_PROPERTIES rtp = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.0f, 96.0f);
		if (FAILED(mLeFabrik->CreateHwndRenderTarget(rtp, D2D1::HwndRenderTargetProperties(mLeiste, gr, D2D1_PRESENT_OPTIONS_IMMEDIATELY), &mLeZiel))) return false;
		mLeZiel->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);   // Graustufen, nie ClearType (wie in der Lupe)
		if (FAILED(mLeZiel->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &mLePinsel))) { freigeben(mLeZiel); return false; }
		return true;
	}
	void leisteAbbauen() {
		if (mLeiste && mLeisteAppBar) { APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = mLeiste; SHAppBarMessage(ABM_REMOVE, &abd); }
		mLeisteAppBar = false; mLeisteAktiv = false; mNutz = mBildschirm; mAusnahmenNeu = true;
		freigeben(mLePinsel); freigeben(mLeZiel); freigeben(mLeLayout); freigeben(mLeFormat); freigeben(mLeDw); freigeben(mLeFabrik);
		mLeMarkeRechtecke.clear(); mLeGesehen = 0xFFFFFFFFu; mLeLayoutH = -1; mLeNeuMalen = true;
		HWND h = mLeiste; gLeisteH = nullptr; mLeiste = nullptr;
		if (h) DestroyWindow(h);
		std::lock_guard<std::mutex> g(gLeisteSperre); gLeisteStand = LeisteStand{};
	}
	// Meldet die Leiste an bzw. passt sie an (ABM_NEW, ABM_QUERYPOS, ABM_SETPOS); gibt das zugeteilte Rechteck zurück. false = Anmeldung scheiterte.
	bool leisteAppBarSetzen(int kante, int hoehe, RECT& zugeteilt) {
		APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = mLeiste; abd.uCallbackMessage = WM_APP + 18;
		if (!mLeisteAppBar) {
			if (!SHAppBarMessage(ABM_NEW, &abd)) return false;
			mLeisteAppBar = true;
		}
		abd.uEdge = kante == 1 ? ABE_TOP : ABE_BOTTOM;
		abd.rc = mBildschirm;
		SHAppBarMessage(ABM_QUERYPOS, &abd);
		abd.rc = leisteAngepasst(abd.rc, kante, hoehe);
		SHAppBarMessage(ABM_SETPOS, &abd);
		zugeteilt = abd.rc;
		return true;
	}
	// Malt die Zeile ins Leistenfenster; nur bei Änderung (Text, Aussehen, Größe, Fenster neu belichtet).
	void leisteMalen() {
		if (!mLeiste || !mLeZiel) return;
		const int W = std::max<int>(1, mLeisteRect.right - mLeisteRect.left), H = std::max<int>(1, mLeisteRect.bottom - mLeisteRect.top);
		bool neu = gLeisteMalen.exchange(false) || mLeNeuMalen;
		const uint32_t zaehler = gLzZaehler.load();
		if (zaehler != mLeGesehen || mLeLayoutH != H) {
			{
				std::lock_guard<std::mutex> g(gLesezeileSperre);
				mLeText = gLzText; mLeMarkeA = gLzMarkeAnfang; mLeMarkeL = gLzMarkeLaenge; mLeSchriftHoehe = gLzSchriftHoehe;
				mLeFarbeSchrift = gLzSchrift; mLeFarbeGrund = gLzGrund; mLeFarbeMarke = gLzMarke;
			}
			lzLayoutBauen(mLeDw, mLeText, mLeMarkeA, mLeMarkeL, float(H), mLeSchriftHoehe, mLeFormat, mLeLayout, mLeBreite, mLeMarkeX, mLeMarkeRechtecke);
			mLeGesehen = zaehler; mLeLayoutH = H; neu = true;
		}
		if (!neu) return;
		mLeNeuMalen = false;
		mLeZiel->BeginDraw();
		lzMalen(mLeZiel, mLePinsel, float(W), 0.0f, float(H), mLeisteKante == 0, mLeFarbeSchrift, mLeFarbeGrund, mLeFarbeMarke, mLeLayout, mLeBreite, mLeMarkeX, mLeMarkeRechtecke);   // Linie an der Kante zum Inhalt
		const HRESULT hr = mLeZiel->EndDraw();
		if (hr == D2DERR_RECREATE_TARGET) { freigeben(mLePinsel); freigeben(mLeZiel); mLeNeuMalen = true; leisteZielBauen(); }   // Grafikgerät verloren: Fläche neu
	}
	// Jeder Durchlauf der Hauptschleife VOR ansichtPruefen: Leiste anlegen, verschieben, abbauen, malen; Stand für lm_holeLeiste veröffentlichen.
	// Rückgabe true = die Nutzfläche hat sich geändert (Leiste neu, anders oder weg): die Ansicht muss neu angewendet werden.
	bool leistePruefen() {
		const int art = begrenzeArt(gAnsichtArt.load());
		const bool soll = gLeisteAn.load() && leisteArtGilt(art) && mFenster && !mLeisteKaputt;
		bool geaendert = false;
		if (!soll) {
			if (mLeiste) { leisteAbbauen(); geaendert = true; }
			return geaendert;
		}
		const int kante = leisteKanteWirksam(gLeisteKante.load(), art);
		float anteil; { std::lock_guard<std::mutex> g(gLesezeileSperre); anteil = gLzHoeheAnteil; }
		const int hoehe = leisteHoehePx(anteil, mHoehe);
		const bool appBar = leisteBrauchtAppBar(art);
		if (!mLeiste || appBar != mLeisteAppBar || kante != mLeisteKante || hoehe != mLeisteH) {
			if (!mLeiste && !leisteErzeugen(leisteWunschRect(mBildschirm, kante, hoehe))) return false;
			RECT r{};
			if (appBar) {
				if (!mLeisteAppBar && mAppBarAktiv) appBarAbmelden();   // der Streifen der Teilung meldet sich danach neu an (nach der Leiste)
				if (!leisteAppBarSetzen(kante, hoehe, r)) { mLeisteKaputt = true; leisteAbbauen(); return true; }   // Windows verweigert: Überlagerung
			} else {
				if (mLeisteAppBar) { APPBARDATA abd{}; abd.cbSize = sizeof(abd); abd.hWnd = mLeiste; SHAppBarMessage(ABM_REMOVE, &abd); mLeisteAppBar = false; }
				r = leisteWunschRect(mBildschirm, kante, hoehe);   // ganz am Rand, über der Taskleiste
			}
			SetWindowPos(mLeiste, HWND_TOPMOST, r.left, r.top, std::max<int>(1, r.right - r.left), std::max<int>(1, r.bottom - r.top), SWP_NOACTIVATE | SWP_SHOWWINDOW);
			mLeisteRect = r; mLeisteKante = kante; mLeisteH = hoehe; mNutz = leisteNutzRect(mBildschirm, r, kante); mLeisteAktiv = true;
			if (!leisteZielBauen()) { mLeisteKaputt = true; leisteAbbauen(); return true; }   // keine Zeichenfläche: Überlagerung
			mLeNeuMalen = true; mAusnahmenNeu = true; geaendert = true;
		}
		if (!IsWindowVisible(mLeiste)) ShowWindow(mLeiste, SW_SHOWNOACTIVATE);
		leisteMalen();
		{
			LeisteStand st; st.gezeigt = true; st.rect = mLeisteRect; st.nutz = mNutz; st.kante = mLeisteKante;
			std::lock_guard<std::mutex> g(gLeisteSperre); gLeisteStand = st;
		}
		return geaendert;
	}

	// ---------- Zoom-1-Ruhe und Auflage (16.12.2026, siehe zoom1Ruhe) ----------
	bool mRuhe = false;              // Lupe ruht: Fenster versteckt, keine Erfassung, kein Zeichnen
	bool mAlphaNachPresent = false;  // Ruhe verlassen: Fenster durchsichtig gezeigt, nach dem ersten Present wieder deckend (nie ein altes Bild)
	bool mAlphaBereit = false;       // ... und das Bild aus frischer Erfassung ist gezeichnet
	const bool mZoom1Alt = GetEnvironmentVariableW(L"FREIELUPE_ZOOM1_ALT", nullptr, 0) > 0;   // Gegenprobe: Verhalten bis 0.2.27
	bool mTestOhneRuhe = false;      // nur Selbsttest
	HWND mAuflage = nullptr; bool mAuflageKaputt = false; AuflageFormen mAuflageGezeigt{}; RECT mAuflageFenster{}; bool mAuflageHatInhalt = false;
	RuheLage ruheLageJetzt(bool finder) const {
		RuheLage l;
		l.zoom = gZoom.load(); l.art = mAngewandtArt; l.uebersicht = gUebersicht.load(); l.eingefroren = gEingefroren.load();
		{ std::lock_guard<std::mutex> g(gEinfrierSperre); for (const auto& e : gEinfrier) if (e.an) l.einfrierKaesten = true; }
		l.filter = gFilter.load(); l.farbeNeutral = farbanpassungNeutral(gFaHelligkeit.load(), gFaKontrast.load(), gFaSaettigung.load());
		l.toenStaerke = (gToenFarbe.load() & 0xFFFFFF) ? gToenStaerke.load() : 0.0f;
		l.zeigerGroesse = gZeigerGroesse.load(); l.zeigerFarbeStandard = gZeigerFuellung.load() == 0xFFFFFFFFu && gZeigerRand.load() == 0xFFFFFFFFu;
		l.zlokArt = gZlArt.load(); l.finder = finder; l.hinweis = gHnLeer.load() == 0;
		l.lesezeileImBild = gLzLeer.load() == 0 && !(mLeisteAktiv && mLeZiel);
		l.bildAnforderung = bildAnforderungOffen(); l.ohneErfassung = mOhneErfassung;
		l.abgeschaltet = mZoom1Alt || gZoom1RuheAn.load() == 0 || mTestOhneRuhe;
		return l;
	}
	// Grobe Vorhersage beim Aufbau des Fensters (Start, Bildschirmwechsel): ruht die Lupe gleich, wird das Fenster gar nicht erst gezeigt (sonst blitzte es kurz auf).
	bool ruheBeimAufbau() const { RuheLage l = ruheLageJetzt(false); l.art = begrenzeArt(gAnsichtArt.load()); return zoom1Ruhe(l); }
	void ruheBeginnen() {
		if (!mRuhe) { mRuhe = true; gRuheWechsel++; }
		gRuheJetzt = 1; mAlphaNachPresent = false;
		if (mFenster && IsWindowVisible(mFenster)) ShowWindow(mFenster, SW_HIDE);
		freigeben(mDuplikat);   // keine Erfassung: Windows muss für die Lupe nichts mehr kopieren
		systemZeiger(true);     // echter Zeiger (ohne Verzögerung)
		mKachelnOffen = false;
	}
	void ruheBeenden() {
		mRuhe = false; gRuheJetzt = 0; gRuheWechsel++;
		auflageZeigen(false);
		if (!mDuplikat) { const HRESULT hr = erfassungAufbauen(); if (FAILED(hr)) merkeFehler(hr); }   // scheitert es, baut bildHolen sie wie sonst neu auf
		if (mFenster && !gHaengt.load()) {
			SetLayeredWindowAttributes(mFenster, 0, 0, LWA_ALPHA);   // erst durchsichtig: das erste Bild nach der Ruhe muss gezeichnet sein, bevor man das Fenster sieht
			ShowWindow(mFenster, SW_SHOWNOACTIVATE);
			mAlphaNachPresent = true;
		}
	}
	static LRESULT CALLBACK auflageProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
		if (m == WM_NCHITTEST) return HTTRANSPARENT;
		if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
		return DefWindowProcW(h, m, w, l);
	}
	void auflageZeigen(bool an) {
		if (!an) {
			if (mAuflage && IsWindowVisible(mAuflage)) ShowWindow(mAuflage, SW_HIDE);
			mAuflageHatInhalt = false; gAuflageSichtbar = 0;
		}
	}
	void auflageAbbauen() {
		gAuflageSichtbar = 0; mAuflageHatInhalt = false;
		if (!mAuflage) return;
		HWND h = mAuflage; mAuflage = nullptr; gAuflageH = nullptr; DestroyWindow(h);
	}
	// Formen wie im Bild bei 1-fach (zeichnen/etappeAFuellen mit ox = oy = 0, z = 1): Koordinaten relativ zum Bildschirm der Lupe.
	AuflageFormen auflageFormenJetzt() const {
		AuflageFormen f;
		const float B = float(mBreite), H = float(mHoehe);
		{
			RECT r; uint32_t fc; float dicke; int rart;
			{ std::lock_guard<std::mutex> g(gRahmenSperre); r = gRahmenRect; fc = gRahmenFarbe; dicke = gRahmenDicke; rart = gRahmenArt; }
			dicke = dickeNachDpi(dicke, mBsDpi, gDickenNachDpi.load() != 0);
			if (r.right > r.left && r.bottom > r.top) {
				const float l = float(r.left - mBildschirm.left), o = float(r.top - mBildschirm.top), re = float(r.right - mBildschirm.left), u = float(r.bottom - mBildschirm.top);
				const float d = std::fmax(1.0f, std::floor(dicke + 0.5f));
				if (re + d > 0 && u + d > 0 && l - d < B && o - d < H) { f.rahmen = true; f.rahmenArt = rart; f.rL = l; f.rO = o; f.rR = re; f.rU = u; f.rD = d; f.rFarbe = fc; }
			}
		}
		{
			RECT r; int art; uint32_t fc; float d;
			{ std::lock_guard<std::mutex> g(gMarkeSperre); r = gMarkeRect; art = gMarkeArt; fc = gMarkeFarbe; d = gMarkeDicke; }
			d = dickeNachDpi(d, mBsDpi, gDickenNachDpi.load() != 0);
			const MarkeLage m = markeLage(r, mBildschirm, 0, 0, 1, B, H, art, d);
			if (m.zeigen) { f.marke = true; f.markeArt = art; f.mL = m.l; f.mO = m.o; f.mR = m.r; f.mU = m.u; f.mD = std::fmax(1.0f, std::floor(d + 0.5f)); f.mFarbe = fc; }
		}
		{
			RECT r; int art; uint32_t fc; int dk;
			{ std::lock_guard<std::mutex> g(gWortSperre); r = gWortRect; art = gWortArt; fc = gWortFarbe; dk = gWortDeckkraft; }
			const WortLage w = wortLage(r, mBildschirm, 0, 0, 1, B, H, art);
			if (w.zeigen && dk > 0) { f.wort = true; f.wortArt = art; f.wL = w.l; f.wO = w.o; f.wR = w.r; f.wU = w.u; f.wFarbe = fc; f.wDeck = float(dk) / 100.0f; }
		}
		return f;
	}
	// Jeder Durchlauf in der Ruhe: Auflage nur bei Änderung neu malen (UpdateLayeredWindow), sonst nichts.
	void auflagePruefen() {
		const AuflageFormen f = auflageFormenJetzt();
		const RECT u = auflageUmriss(f, mBreite, mHoehe);
		if (u.right <= u.left) { auflageZeigen(false); mAuflageGezeigt = f; return; }
		if (mAuflageHatInhalt && f == mAuflageGezeigt && mAuflage && IsWindowVisible(mAuflage)) return;
		if (!mAuflage) {
			if (mAuflageKaputt) return;
			WNDCLASSEXW wc{ sizeof(wc) };
			wc.lpfnWndProc = auflageProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeAuflage";
			RegisterClassExW(&wc);
			// Oberstes Fenster schon bei CreateWindowEx (sonst nicht im UIAccess-Band), klickdurchlässig, nie aktiv, von Bildschirmfotos/der Erfassung ausgenommen
			HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Freie Lupe Auflage", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
			if (!h) { mAuflageKaputt = true; return; }
			if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) { DestroyWindow(h); mAuflageKaputt = true; return; }
			mAuflage = h; gAuflageH = h;
		}
		const int fb = u.right - u.left, fh = u.bottom - u.top;
		BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = fb; bi.bmiHeader.biHeight = -fh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
		void* bits = nullptr;
		HDC bs = GetDC(nullptr);
		HBITMAP bmp = CreateDIBSection(bs, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!bmp || !bits) { if (bmp) DeleteObject(bmp); ReleaseDC(nullptr, bs); return; }
		memset(bits, 0, size_t(fb) * size_t(fh) * 4);
		auflageMalen(f, static_cast<uint32_t*>(bits), fb, fh, u.left, u.top);
		HDC mem = CreateCompatibleDC(bs); HGDIOBJ alt = SelectObject(mem, bmp);
		POINT ziel{ mBildschirm.left + u.left, mBildschirm.top + u.top }, quelle{ 0, 0 }; SIZE groesse{ fb, fh };
		BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		UpdateLayeredWindow(mAuflage, bs, &ziel, &groesse, mem, &quelle, 0, &bf, ULW_ALPHA);
		SelectObject(mem, alt); DeleteDC(mem); DeleteObject(bmp); ReleaseDC(nullptr, bs);
		if (!IsWindowVisible(mAuflage)) ShowWindow(mAuflage, SW_SHOWNOACTIVATE);
		SetWindowPos(mAuflage, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		mAuflageGezeigt = f; mAuflageHatInhalt = true;
		mAuflageFenster = RECT{ ziel.x, ziel.y, ziel.x + fb, ziel.y + fh };
		gAuflageL = mAuflageFenster.left; gAuflageO = mAuflageFenster.top; gAuflageR = mAuflageFenster.right; gAuflageU = mAuflageFenster.bottom; gAuflageSichtbar = 1;
	}

	// ---------- Lokator ----------
	void lokatorAbbauen() {
		if (!mLokator) return;
		HWND h = mLokator; gLokatorH = nullptr; mLokator = nullptr; mLokatorInhalt.clear(); mLokatorSchluessel[0] = -1;
		DestroyWindow(h);
	}
	static LRESULT CALLBACK lokatorProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
		if (m == WM_NCHITTEST) return HTTRANSPARENT;
		if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
		return DefWindowProcW(h, m, w, l);
	}
	bool lokatorErzeugen() {
		WNDCLASSEXW wc{ sizeof(wc) };
		wc.lpfnWndProc = lokatorProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeLokator";
		RegisterClassExW(&wc);   // zweiter Lauf: "Klasse existiert" - harmlos
		HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Freie Lupe Lokator", WS_POPUP,
			0, 0, 1, 1, nullptr, nullptr, wc.hInstance, nullptr);
		if (!h) { mLokatorKaputt = true; return false; }
		// PFLICHT: sonst erfasst die Lupe ihren eigenen Lokator und vergrößert ihn. Scheitert es, wird kein Lokator gezeigt.
		if (!SetWindowDisplayAffinity(h, WDA_EXCLUDEFROMCAPTURE)) { DestroyWindow(h); mLokatorKaputt = true; return false; }
		mLokator = h; gLokatorH = h; mLokatorInhalt.clear(); mLokatorSchluessel[0] = -1;
		return true;
	}
	// Jeder Durchlauf der Hauptschleife (nach dem Zeichnen): Stand für lm_holeLokator veröffentlichen, Fenster anlegen/verschieben/neu zeichnen/verstecken.
	// Ändert sich nichts, geschieht nichts. Keine Sperre wird gehalten, während Fensterfunktionen laufen.
	void lokatorPruefen() {
		const int art = gLokatorArt.load();
		const bool angedockt = mFenster && artAngedockt(mAngewandtArt) && !leer(mStreifen) && !gHaengt.load();
		LokatorForm f;
		if (art > 0 && angedockt && gTnSichtGueltig.load() == 1) {
			const RECT aus{ gTnSicht[0].load(), gTnSicht[1].load(), gTnSicht[2].load(), gTnSicht[3].load() };
			const UINT dpi = GetDpiForWindow(mFenster);
			const int dd = gLokatorDicke.load() > 0 ? gLokatorDicke.load() : lokatorDickeAuto(dpi ? int(dpi) : 96);
			f = lokatorForm(art, aus, restRect(mAngewandtArt, nutz(), mStreifen), dd);   // der Rest endet an der Lesezeilen-Leiste
		}
		const int blink = gLokatorBlinkMs.load();
		const bool phase = lokatorPhaseAn(blink, GetTickCount64());
		if (f.zeigen && mLokatorKaputt) f.zeigen = false;
		{
			LokatorStand st; st.gezeigt = f.zeigen; if (f.zeigen) st.sicht = f.sicht;
			std::lock_guard<std::mutex> g(gLokatorSperre); gLokatorStand = st;
		}
		if (!f.zeigen) { if (mLokator && IsWindowVisible(mLokator)) ShowWindow(mLokator, SW_HIDE); return; }
		if (!mLokator && !lokatorErzeugen()) return;
		if (!phase) { if (IsWindowVisible(mLokator)) ShowWindow(mLokator, SW_HIDE); return; }
		const int fb = f.fenster.right - f.fenster.left, fh = f.fenster.bottom - f.fenster.top;
		std::vector<RECT> rel;   // Rechtecke relativ zum Fenster
		for (const RECT& r : f.flaechen) rel.push_back({ r.left - f.fenster.left, r.top - f.fenster.top, r.right - f.fenster.left, r.bottom - f.fenster.top });
		const uint32_t farbe = gLokatorFarbe.load() & 0xFFFFFF;
		const int deck = art == 2 ? std::max(10, std::min(100, gLokatorDeckkraft.load())) : 100;
		const int schluessel[4] = { art, int(farbe), deck, fb * 65536 + fh };
		const bool inhaltGleich = memcmp(schluessel, mLokatorSchluessel, sizeof schluessel) == 0 && rel.size() == mLokatorInhalt.size()
			&& (rel.empty() || memcmp(rel.data(), mLokatorInhalt.data(), rel.size() * sizeof(RECT)) == 0);
		const bool sichtbar = IsWindowVisible(mLokator) != FALSE;
		if (inhaltGleich) {
			if (!EqualRect(&f.fenster, &mLokatorFenster) || !sichtbar) {
				SetWindowPos(mLokator, HWND_TOPMOST, f.fenster.left, f.fenster.top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | (sichtbar ? 0 : SWP_SHOWWINDOW));
				mLokatorFenster = f.fenster;
			}
			return;
		}
		// Neu zeichnen: 32-Bit-Bild mit vormultipliziertem Alpha, Fenster mit UpdateLayeredWindow setzen.
		BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth = fb; bi.bmiHeader.biHeight = -fh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
		void* bits = nullptr;
		HDC bs = GetDC(nullptr);
		HBITMAP bmp = CreateDIBSection(bs, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!bmp || !bits) { if (bmp) DeleteObject(bmp); ReleaseDC(nullptr, bs); return; }
		memset(bits, 0, size_t(fb) * size_t(fh) * 4);
		const uint32_t a = uint32_t(deck * 255 / 100);
		const uint32_t r8 = (farbe >> 16) & 0xFF, g8 = (farbe >> 8) & 0xFF, b8 = farbe & 0xFF;
		const uint32_t px = (a << 24) | ((r8 * a / 255) << 16) | ((g8 * a / 255) << 8) | (b8 * a / 255);
		uint32_t* p = static_cast<uint32_t*>(bits);
		for (const RECT& r : rel) {
			const int x0 = std::max<int>(0, r.left), x1 = std::min<int>(fb, r.right), y0 = std::max<int>(0, r.top), y1 = std::min<int>(fh, r.bottom);
			for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) p[size_t(y) * fb + x] = px;
		}
		HDC mem = CreateCompatibleDC(bs); HGDIOBJ alt = SelectObject(mem, bmp);
		POINT ziel{ f.fenster.left, f.fenster.top }, quelle{ 0, 0 }; SIZE groesse{ fb, fh };
		BLENDFUNCTION bf{ AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
		UpdateLayeredWindow(mLokator, bs, &ziel, &groesse, mem, &quelle, 0, &bf, ULW_ALPHA);
		SelectObject(mem, alt); DeleteDC(mem); DeleteObject(bmp); ReleaseDC(nullptr, bs);
		memcpy(mLokatorSchluessel, schluessel, sizeof schluessel); mLokatorInhalt = std::move(rel); mLokatorFenster = f.fenster;
		if (!sichtbar) ShowWindow(mLokator, SW_SHOWNOACTIVATE);
		SetWindowPos(mLokator, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	}

	HRESULT ansichtPruefen(bool& geaendert) {
		geaendert = false;
		const int art = begrenzeArt(gAnsichtArt.load()); const float anteil = begrenzeAnteilArt(art, gAnsichtAnteil.load());
		if (art == mAngewandtArt && (art == 0 || anteil == mAngewandtAnteil)) return S_OK;
		geaendert = true;
		return ansichtAnwenden(art, anteil);
	}

	// Löcher ins Fenster (Region), Liste für die Verfolgung und für den Shader neu aufbauen.
	void ausnahmenAktualisieren() {
		std::vector<RECT> nutzer;
		{ std::lock_guard<std::mutex> g(gAusnahmeSperre); nutzer = gAusnahmen; mAusnahmeGesehen = gAusnahmeZaehler.load(); }
		mAusnahmenNeu = false;
		if (mFenster) {
			if (nutzer.empty()) SetWindowRgn(mFenster, nullptr, TRUE);
			else {
				HRGN r = regionMitLoechern(mStreifen, nutzer.data(), int(nutzer.size()));
				if (r && !SetWindowRgn(mFenster, r, TRUE)) DeleteObject(r); // bei Erfolg gehört die Region dem System
			}
		}
		mAlleAusnahmen = nutzer;
		if (artAngedockt(mAngewandtArt)) mAlleAusnahmen.push_back(mStreifen); // der Streifen selbst ist nie Quelle (Linse/Zeile: doch - sie zeigt, was unter ihr liegt)
		{ // Die Lesezeilen-Leiste ist nie Quelle (nur für den Shader, nicht für die Verfolgung: steht die Maus über der Leiste, läuft die Ansicht weiter und der eigene Zeiger fällt aus dem Fenster)
			std::vector<RECT> fuerShader = mAlleAusnahmen;
			if (mLeisteAktiv && mLeisteAppBar) fuerShader.insert(fuerShader.begin(), mLeisteRect);   // ohne AppBar (Vollbild) liegt unter der Leiste echter Inhalt (Taskleiste): der gehört ins Bild
			mShaderAusnahmen = ausnahmenInQuelle(fuerShader, mBildschirm);
		}
		if (mShaderAusnahmen.size() > 17) mShaderAusnahmen.resize(17);
	}

	HRESULT fensterAufbauen() {
		WNDCLASSEXW wc{ sizeof(wc) };
		wc.lpfnWndProc = fensterProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeProbe";
		RegisterClassExW(&wc);
		// Angedockt: zuerst der gewünschte Streifen; die AppBar-Anmeldung (ansichtPruefen) rückt ihn dann genau zurecht.
		{ const int a0 = begrenzeArt(gAnsichtArt.load()); mStreifen = wunschRechteck(a0, begrenzeAnteilArt(a0, gAnsichtAnteil.load())); }
		mAusB = mStreifen.right - mStreifen.left; mAusH = mStreifen.bottom - mStreifen.top;
		mAngewandtArt = 0; mAppBarAktiv = false; mAusnahmenNeu = true;
		mFenster = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
			wc.lpszClassName, L"Freie Lupe", WS_POPUP, mStreifen.left, mStreifen.top, mAusB, mAusH,
			nullptr, nullptr, wc.hInstance, nullptr);
		if (!mFenster) return HRESULT_FROM_WIN32(GetLastError());
		gFensterH = mFenster;
		SetLayeredWindowAttributes(mFenster, 0, 255, LWA_ALPHA);
		if (!SetWindowDisplayAffinity(mFenster, WDA_EXCLUDEFROMCAPTURE)) return HRESULT_FROM_WIN32(GetLastError());

		IDXGIDevice* dg = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory2* fab = nullptr;
		HRESULT hr = mGeraet->QueryInterface(__uuidof(IDXGIDevice), (void**)&dg);
		if (SUCCEEDED(hr)) hr = dg->GetAdapter(&ad);
		if (SUCCEEDED(hr)) hr = ad->GetParent(__uuidof(IDXGIFactory2), (void**)&fab);
		// Höchstens ein Bild in der Warteschlange: weniger Verzögerung zwischen Bewegung und Anzeige.
		IDXGIDevice1* dg1 = nullptr;
		if (SUCCEEDED(hr) && SUCCEEDED(dg->QueryInterface(__uuidof(IDXGIDevice1), (void**)&dg1))) { dg1->SetMaximumFrameLatency(1); dg1->Release(); }
		DXGI_SWAP_CHAIN_DESC1 sd{};
		sd.Width = mAusB; sd.Height = mAusH; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = GetEnvironmentVariableW(L"FREIELUPE_ZWEI_PUFFER", nullptr, 0) > 0 ? 2 : 3;   // Neubau Kern: 3 Puffer - mit 2 wartete das Zusammensetzen oft, bis der Bildschirm den alten Puffer freigab (Bildabstand 33 ms)
		sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; sd.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		// Etappe B: Lupenfenster/Zeilenlupe wandern mit der Maus. Ein Flip-Fenster, das sich bei jedem Bild bewegt, schafft hier nur 25 bis 30 Bilder/s
		// (der Desktop-Kompositor braucht nach jeder Verschiebung zwei Bildwechsel); die klassische Blt-Kette (ein Puffer) schafft 60. Darum bekommen
		// diese beiden Ansichten eine Blt-Kette, alle anderen bleiben bei Flip (geringste Verzögerung im Vollbild).
		mKetteBlt = artSchwebend(begrenzeArt(gAnsichtArt.load()));
		if (mKetteBlt) { sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD; sd.BufferCount = 1; }
		// Neubau Kern (Takt): Flip-Kette mit Wartbarem (FRAME_LATENCY_WAITABLE_OBJECT, höchstens 1 Bild in der Schlange). Der Zeichenfaden wartet darauf statt in
		// Present - so wird das Bild erst kurz vor dem Bildwechsel aus der neuesten Erfassung und Mausstelle gebaut. Kann der Treiber das nicht: Kette wie bisher.
		mKettenFlags = 0;
		if (!mKetteBlt && GetEnvironmentVariableW(L"FREIELUPE_OHNE_WARTBAR", nullptr, 0) == 0) {
			sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
			if (SUCCEEDED(hr) && SUCCEEDED(fab->CreateSwapChainForHwnd(mGeraet, mFenster, &sd, nullptr, nullptr, &mKette))) {
				IDXGISwapChain2* k2 = nullptr;
				if (SUCCEEDED(mKette->QueryInterface(__uuidof(IDXGISwapChain2), (void**)&k2)) && SUCCEEDED(k2->SetMaximumFrameLatency(1))) mWartbar = k2->GetFrameLatencyWaitableObject();
				freigeben(k2);
				if (mWartbar) mKettenFlags = sd.Flags; else freigeben(mKette);
			}
			sd.Flags = mKettenFlags;
		}
		if (SUCCEEDED(hr) && !mKette) hr = fab->CreateSwapChainForHwnd(mGeraet, mFenster, &sd, nullptr, nullptr, &mKette);
		if (SUCCEEDED(hr)) fab->MakeWindowAssociation(mFenster, DXGI_MWA_NO_ALT_ENTER);
		freigeben(fab); freigeben(ad); freigeben(dg);
		if (FAILED(hr)) return hr;
		ID3D11Texture2D* puffer = nullptr;
		hr = mKette->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&puffer);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(puffer, nullptr, &mZiel);
		freigeben(puffer);
		if (FAILED(hr)) return hr;
		// Zoom-1-Ruhe: ruht die Lupe gleich, bleibt das Fenster versteckt (die Hauptschleife zeigt es erst mit einem fertigen Bild)
		if (ruheBeimAufbau()) { mRuhe = true; gRuheJetzt = 1; } else ShowWindow(mFenster, SW_SHOWNOACTIVATE);
		return S_OK;
	}

	// Shader-IDs (Reihenfolge ohne Bedeutung)
	enum ShaderId { S_VS_VOLL, S_VS_ZEIGER, S_PS_ZEIGER, S_VS_RAHMEN, S_PS_RAHMEN, S_PS_LUPE_MINI, S_PS_LUPE_SCHLANK, S_PS_LUPE, S_PS_KLAR, S_PS_EXT, S_PS_MASSE, S_PS_MODELL,
		S_SR_T, S_SR_INIT, S_SR_FEHLER, S_SR_UPDATE, S_SR_GLAETTEN, S_PS_MARKE, S_PS_FINDER, S_PS_FOTO, S_PS_RAHMENB, S_PS_FOTO2, S_PS_ZLOK, S_PS_WORT, S_PS_EINF,
		S_PS_VERGLEICH, S_PS_SPEZ = 64 };   // S_PS_SPEZ + spezCode (0..31): feste Fassungen von psLupe (Neubau Kern, siehe spezCode)
	std::shared_ptr<ShaderLauf> mHg;      // Übersetzungen, die im Hintergrund noch laufen (schwere Shader); nullptr = alles da
	std::vector<char> mHgAbgeholt; int mHgGesehen = 0;
	ID3D11PixelShader* mPsSpez[32] = {};  // Neubau Kern: feste Fassungen von psLupe je spezCode (nullptr = noch nicht da: Über-Shader mPsLupe)
	// spezCode: Glättung (0..3) + 4 * Filtergruppe (0 einfache Filter 0/1/2/5, 1 zweifarbig, 2 smart) + 16 * Säume entfernen (nur Glättung 0..2)
	static int spezCode(int g, int f, int e) { const int fg = f == 3 ? 1 : f == 4 ? 2 : 0; return g + 4 * fg + ((g != 3 && e) ? 16 : 0); }
	// Shader für eine Einstellung: feste Fassung, wenn übersetzt (nicht bei Feature-Level 10), sonst der Über-Shader
	ID3D11PixelShader* lupeShader(int g, int f, int e) const {
		if (!mEinfach) { ID3D11PixelShader* p = mPsSpez[spezCode(g, f, e)]; if (p) return p; }
		return mPsLupe;
	}
	int mLupeStufe = 0;                   // welche Fassung von psLupe in mPsLupe steckt: 0 keine, 1 mini, 2 schlank, 3 voll (mit kantenscharf)
	bool mKsBereit = false;               // alles für "kantenscharf" ist angelegt (volle mPsLupe, Vorstufen, Schrift-Raster)
	bool mStartMessen = false;            // nur im Zeichenfaden von lm_start: Zeiten für lm_holeStartzeiten festhalten

	// Übernimmt ein fertig angelegtes Shader-Objekt (Besitz geht über). Ein vorhandenes anderes wird erst ersetzt, wenn das neue da ist.
	void shaderUebernehmen(int id, ID3D11DeviceChild* o) {
		if (!o) return;
		auto vs = [&](ID3D11VertexShader*& z) { freigeben(z); z = static_cast<ID3D11VertexShader*>(o); };
		auto ps = [&](ID3D11PixelShader*& z) { freigeben(z); z = static_cast<ID3D11PixelShader*>(o); };
		switch (id) {
		case S_VS_VOLL: vs(mVsVoll); break;       case S_VS_ZEIGER: vs(mVsZeiger); break;   case S_VS_RAHMEN: vs(mVsRahmen); break;
		case S_PS_ZEIGER: ps(mPsZeiger); break;   case S_PS_RAHMEN: ps(mPsRahmen); break;
		case S_PS_LUPE_MINI: if (mLupeStufe < 1) { ps(mPsLupe); mLupeStufe = 1; } else o->Release(); break;
		case S_PS_LUPE_SCHLANK: if (mLupeStufe < 2) { ps(mPsLupe); mLupeStufe = 2; } else o->Release(); break;
		case S_PS_LUPE: ps(mPsLupe); mLupeStufe = 3; break;
		case S_PS_KLAR: ps(mPsKlar); break;       case S_PS_EXT: ps(mPsExt); break;         case S_PS_MASSE: ps(mPsMasse); break;     case S_PS_MODELL: ps(mPsModell); break;
		case S_SR_T: ps(mPsSrT); break;           case S_SR_INIT: ps(mPsSrInit); break;     case S_SR_FEHLER: ps(mPsSrFehler); break;
		case S_SR_UPDATE: ps(mPsSrUpdate); break; case S_SR_GLAETTEN: ps(mPsSrGlaetten); break;
		case S_PS_MARKE: ps(mPsMarke); break;     case S_PS_FINDER: ps(mPsFinder); break;   case S_PS_FOTO: ps(mPsFoto); break;
		case S_PS_RAHMENB: ps(mPsRahmenB); break;
		case S_PS_FOTO2: ps(mPsFoto2); break;
		case S_PS_ZLOK: ps(mPsZLok); break;       case S_PS_WORT: ps(mPsWort); break;
		case S_PS_EINF: ps(mPsEinf); break;
		case S_PS_VERGLEICH: ps(mPsVergleich); break;
		default: if (id >= S_PS_SPEZ && id < S_PS_SPEZ + 32) ps(mPsSpez[id - S_PS_SPEZ]); else o->Release(); break;
		}
	}

	void startzeitMelden(bool voll) {
		if (!mStartMessen) return;
		const double t = msSeitStart();
		std::lock_guard<std::mutex> g(gMesswerteSperre);
		if (voll) { if (gStartzeiten.vollMs < 0) gStartzeiten.vollMs = t; } else gStartzeiten.schlankMs = t;
	}

	void ksBereitPruefen() {
		mKsBereit = (mLupeStufe == 3 || mPsSpez[3]) && mPsKlar && mPsExt && mPsMasse && mPsModell && mPsSrT && mPsSrInit && mPsSrFehler && mPsSrUpdate && mPsSrGlaetten;
	}

	// Holt die fertig gewordenen Übersetzungen ab (die Objekte sind schon im Übersetzungsfaden angelegt, hier wird nur getauscht).
	// Gibt den ersten Fehler eines Auftrags der ersten Gruppe (index < ersteAnzahl) zurück; Fehler der schweren Shader werden nur gemerkt.
	HRESULT abholen() {
		if (!mHg) return S_OK;
		mHgGesehen = mHg->fertigZaehler.load();
		bool neu = false, alle = true; HRESULT erster = S_OK; int offen = 0;
		for (size_t i = 0; i < mHg->auftraege.size(); i++) {
			if (mHgAbgeholt[i]) continue;
			UebersetzErgebnis e;
			{ std::lock_guard<std::mutex> g(mHg->sperre); if (!mHg->fertig[i]) { alle = false; offen++; continue; } e = std::move(mHg->ergebnisse[i]); mHg->ergebnisse[i].objekt = nullptr; }
			mHgAbgeholt[i] = 1;
			if (!e.fehler.empty()) { mShaderFehler += e.fehler; OutputDebugStringA(e.fehler.c_str()); }
			if (SUCCEEDED(e.hr) && e.objekt) { shaderUebernehmen(mHg->auftraege[i].id, e.objekt); e.objekt = nullptr; neu = true; }
			else if (i < size_t(mHg->ersteAnzahl) && SUCCEEDED(erster)) erster = FAILED(e.hr) ? e.hr : E_FAIL;
			if (e.objekt) e.objekt->Release();
		}
		ksBereitPruefen();
		gShaderOffen = offen;
		if (alle) {
			const bool voll = mKsBereit && mPsFoto && mPsFoto2;
			mHg.reset();
			if (voll) startzeitMelden(true);
		}
		if (neu) gSchmutz++;   // neu zeichnen: die bessere Qualität kommt von allein
		return erster;
	}
	void schwereAbholen() { if (mHg && mHg->fertigZaehler.load() != mHgGesehen) abholen(); }

public:
	// Eingaben (Quelltext, Flags, Fehlersuche-Makros), für den Aufbau und für das Erzeugen des Shader-Pakets gleich
	static UebersetzEingabe shaderEingabe(bool alt) {
		UebersetzEingabe ein;
		ein.quelltext = "#define KS_S " + std::to_string(SR_S) + "\n" + SHADER;
		ein.quellHash1 = fnv64(ein.quelltext.data(), ein.quelltext.size());
		ein.quellHash2 = fnv64(ein.quelltext.data(), ein.quelltext.size(), 0xCBF29CE484222325ull ^ 0x5851F42D4C957F2Dull);
		ein.zwischenspeicher = !alt && GetEnvironmentVariableW(L"FREIELUPE_SHADER_OHNE_ZWISCHENSPEICHER", nullptr, 0) == 0;
		{ // Übersetzungs-Flags (Fehlersuche: FREIELUPE_D3D_FLAGS=Zahl, siehe D3DCOMPILE_* in d3dcompiler.h); Standard: höchste Optimierung
			wchar_t b[32]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_D3D_FLAGS", b, 32);
			if (n > 0 && n < 32) ein.flags = (uint32_t)wcstoul(b, nullptr, 0);
		}
		// Fehlersuche: FREIELUPE_KS="NAME=wert;NAME=wert" überschreibt Feineinstellungen des Shaders (siehe KS_*, ENT_*).
		{
			wchar_t puffer[512]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_KS", puffer, 512);
			if (n > 0 && n < 512) {
				std::string t; for (DWORD i = 0; i < n; i++) t += char(puffer[i] & 0x7F);
				size_t pos = 0;
				while (pos < t.size()) {
					size_t ende = t.find(';', pos); if (ende == std::string::npos) ende = t.size();
					const std::string teil = t.substr(pos, ende - pos); const size_t g = teil.find('=');
					if (g != std::string::npos && g > 0) ein.makros.push_back({ teil.substr(0, g), teil.substr(g + 1) });
					pos = ende + 1;
				}
				ein.makroText = t;
			}
		}
		return ein;
	}

	// Alle Übersetzungsaufträge (Gruppe 1 = erste ersteN, wird abgewartet). einfach: Feature-Level unter 11_0.
	static std::vector<UebersetzAuftrag> shaderAuftraege(bool schnell, bool einfach, int& ersteN) {
		std::vector<UebersetzAuftrag> liste; ersteN = 0;
		auto dazu = [&](int id, const char* name, const char* ziel, int variante = 0) { liste.push_back({ id, name, name, ziel, variante }); };
		// Gruppe 1 (wird abgewartet): alles, was das erste Bild braucht. Die Vergrößerung zuerst - sie dauert am längsten.
		if (schnell) dazu(S_PS_LUPE_MINI, "psLupe", "ps_5_0", 2); else dazu(S_PS_LUPE, "psLupe", "ps_5_0");
		dazu(S_VS_VOLL, "vsVoll", "vs_5_0"); dazu(S_VS_ZEIGER, "vsZeiger", "vs_5_0"); dazu(S_PS_ZEIGER, "psZeiger", "ps_5_0");
		dazu(S_VS_RAHMEN, "vsRahmen", "vs_5_0"); dazu(S_PS_RAHMEN, "psRahmen", "ps_5_0");
		ersteN = int(liste.size());
		// Gruppe 2 (im Hintergrund, falls schnell): kantenscharf mit Vorstufen, Schrift-Raster, Foto-Vorstufe
		{ dazu(S_PS_MARKE, "psMarke", "ps_5_0"); dazu(S_PS_FINDER, "psFinder", "ps_5_0"); dazu(S_PS_RAHMENB, "psRahmenB", "ps_5_0"); dazu(S_PS_ZLOK, "psZLok", "ps_5_0"); dazu(S_PS_WORT, "psWort", "ps_5_0"); dazu(S_PS_EINF, "psEinfrier", "ps_5_0"); dazu(S_PS_VERGLEICH, "psVergleich", "ps_5_0"); }
		// Neubau Kern: feste Fassungen von psLupe (Kachel-Shader, billiger Direkt-Shader). Zuerst die billigen der einfachen Filter, dann kantenscharf normal/invertiert.
		// Zweifarbig und smart mit kantenscharf (selten) nehmen den Über-Shader - jede kantenscharf-Fassung kostet beim ersten Start ohne Paket Minuten Übersetzung.
		// spezCode(2, 4, 1) (11.12.2026): billiges Bild der smarten Invertierung mit Säume entfernen (siehe kachelweg-Aufruf)
		for (int c : { spezCode(2, 0, 0), spezCode(2, 0, 1), spezCode(1, 0, 0), spezCode(1, 0, 1), spezCode(0, 0, 0), spezCode(0, 0, 1), spezCode(2, 3, 0), spezCode(2, 4, 0), spezCode(3, 0, 0), spezCode(2, 4, 1) })
			dazu(S_PS_SPEZ + c, "psLupe", "ps_5_0", 16 + c);
		if (schnell) { dazu(S_PS_LUPE_SCHLANK, "psLupe", "ps_5_0", 1); dazu(S_PS_LUPE, "psLupe", "ps_5_0"); }
		dazu(S_PS_MODELL, "psModell", "ps_5_0"); dazu(S_PS_MASSE, "psMasse", "ps_5_0"); dazu(S_PS_EXT, "psExt", "ps_5_0"); dazu(S_PS_KLAR, "psKlar", "ps_5_0");
		dazu(S_SR_T, "psSrT", "ps_5_0"); dazu(S_SR_INIT, "psSrInit", "ps_5_0"); dazu(S_SR_FEHLER, "psSrFehler", "ps_5_0");
		dazu(S_SR_UPDATE, "psSrUpdate", "ps_5_0"); dazu(S_SR_GLAETTEN, "psSrGlaetten", "ps_5_0"); dazu(S_PS_FOTO, "psFoto", "ps_5_0"); dazu(S_PS_FOTO2, "psFotoNach", "ps_5_0");
		if (einfach) { // Feature-Level unter 11_0 (alte Grafikkarte): nur die einfache Fassung in Shader-Modell 4.0, alles auf einmal; kein kantenscharf, keine smarte Invertierung
			liste.clear(); schnell = false;
			dazu(S_PS_LUPE_MINI, "psLupe", "ps_4_0", 3);
			dazu(S_VS_VOLL, "vsVoll", "vs_4_0"); dazu(S_VS_ZEIGER, "vsZeiger", "vs_4_0"); dazu(S_PS_ZEIGER, "psZeiger", "ps_4_0");
			dazu(S_VS_RAHMEN, "vsRahmen", "vs_4_0"); dazu(S_PS_RAHMEN, "psRahmen", "ps_4_0");
			dazu(S_PS_MARKE, "psMarke", "ps_4_0"); dazu(S_PS_FINDER, "psFinder", "ps_4_0"); dazu(S_PS_RAHMENB, "psRahmenB", "ps_4_0"); dazu(S_PS_ZLOK, "psZLok", "ps_4_0"); dazu(S_PS_WORT, "psWort", "ps_4_0"); dazu(S_PS_EINF, "psEinfrier", "ps_4_0"); dazu(S_PS_VERGLEICH, "psVergleich", "ps_4_0");
		}
		return liste;
	}
private:

	// schnell = true: nur die schlanken Shader abwarten, die schweren übersetzen im Hintergrund (siehe oben). false: alles abwarten (Selbsttest).
	// FREIELUPE_SHADER_SYNC=1: der alte Ablauf (alles nacheinander im Aufrufer, ohne Zwischenspeicher) - für den Vorher-Nachher-Vergleich.
	HRESULT shaderAufbauen(bool schnell = false) {
		LARGE_INTEGER sf, s0; QueryPerformanceFrequency(&sf); QueryPerformanceCounter(&s0);
		struct Stoppuhr { LARGE_INTEGER f, a; double& ziel; ~Stoppuhr() { LARGE_INTEGER e; QueryPerformanceCounter(&e); ziel = 1000.0 * double(e.QuadPart - a.QuadPart) / double(f.QuadPart); } } uhr{ sf, s0, mShaderMs };
		mHg.reset(); mHgAbgeholt.clear(); mHgGesehen = 0; mKsBereit = false; mLupeStufe = 0;
		const bool alt = GetEnvironmentVariableW(L"FREIELUPE_SHADER_SYNC", nullptr, 0) > 0;
		if (alt) schnell = false;
		auto l = std::make_shared<ShaderLauf>();
		l->ein = shaderEingabe(alt);
		l->geraet = mGeraet; mGeraet->AddRef();
		int ersteN = 0;
		l->auftraege = shaderAuftraege(schnell, mEinfach, ersteN);
		if (mEinfach) schnell = false;
		const int n = int(l->auftraege.size());
		l->ersteAnzahl = schnell ? ersteN : n;
		const unsigned kerne = std::max(1u, std::thread::hardware_concurrency());
		const int faeden = alt ? 0 : int(std::min<unsigned>(unsigned(n), std::max(2u, kerne - 1)));
		shaderLaufStarten(l, faeden);
		shaderLaufAbwarten(l, l->ersteAnzahl);
		mHg = l; mHgAbgeholt.assign(size_t(n), 0);
		bool ausZwischenspeicher; { std::lock_guard<std::mutex> g(l->sperre); ausZwischenspeicher = l->ergebnisse[0].quelle != 'u'; }
		if (schnell && ausZwischenspeicher) { // kam die erste aus dem Zwischenspeicher, sind die anderen Fassungen in Millisekunden da: kurz abwarten, damit das erste Bild gleich die volle Qualität hat
			std::unique_lock<std::mutex> g(l->sperre);
			l->cv.wait_for(g, std::chrono::milliseconds(120), [&] { for (int i = 0; i < n; i++) if (!l->fertig[size_t(i)]) return false; return true; });
		}
		HRESULT hr = abholen();
		if (FAILED(hr)) { mHg.reset(); return hr; }
		startzeitMelden(false);

		D3D11_BUFFER_DESC bd{}; bd.ByteWidth = sizeof(Konstanten); bd.Usage = D3D11_USAGE_DYNAMIC;
		bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
		if (FAILED(hr = mGeraet->CreateBuffer(&bd, nullptr, &mKonstanten))) return hr;
		D3D11_SAMPLER_DESC s{}; s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; s.MaxLOD = D3D11_FLOAT32_MAX;
		s.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT; if (FAILED(hr = mGeraet->CreateSamplerState(&s, &mPunkt))) return hr;
		s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; if (FAILED(hr = mGeraet->CreateSamplerState(&s, &mLinear))) return hr;
		D3D11_BLEND_DESC m{}; auto& r = m.RenderTarget[0];
		r.BlendEnable = TRUE; r.SrcBlend = D3D11_BLEND_SRC_ALPHA; r.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; r.BlendOp = D3D11_BLEND_OP_ADD;
		r.SrcBlendAlpha = D3D11_BLEND_ONE; r.DestBlendAlpha = D3D11_BLEND_ZERO; r.BlendOpAlpha = D3D11_BLEND_OP_ADD;
		r.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
		if (FAILED(hr = mGeraet->CreateBlendState(&m, &mMischen))) return hr;
		return S_OK;
	}

	HRESULT erfassungAufbauen() {
		freigeben(mDuplikat);
		HRESULT hr = mAusgang->DuplicateOutput(mGeraet, &mDuplikat);
		mKopieNeu = true;   // neue Erfassung: das erste Bild ganz kopieren
		if (FAILED(hr)) return hr;
		if (!mKopie && FAILED(hr = quelleAnlegen(nullptr))) return hr;
		return S_OK;
	}

	// Holt ein neues Bild, falls es eins gibt. Kein neues Bild ist kein Fehler.
	// wartenMs > 0 nur, wenn nichts offen ist: DDA weckt bei neuem Bild und bei Zeigerbewegung sofort, sonst nach wartenMs.
	// neu: es gab ein neues Bild, eine Zeigerbewegung oder eine neue Zeigerform - dann muss gezeichnet werden.
	HRESULT bildHolen(UINT wartenMs, bool& neu) {
		neu = false;
		if (!mDuplikat) return DXGI_ERROR_ACCESS_LOST;
		DXGI_OUTDUPL_FRAME_INFO info{}; IDXGIResource* res = nullptr;
		HRESULT hr = mDuplikat->AcquireNextFrame(wartenMs, &info, &res); // sonst gibt Present (VSync) den Takt vor
		if (hr == DXGI_ERROR_WAIT_TIMEOUT) return S_OK;
		if (FAILED(hr)) { freigeben(mDuplikat); return hr; }
		neu = info.AccumulatedFrames > 0 || info.LastPresentTime.QuadPart != 0 || info.LastMouseUpdateTime.QuadPart != 0 || info.PointerShapeBufferSize > 0;
		if (info.LastPresentTime.QuadPart != 0) {
			ID3D11Texture2D* tex = nullptr;
			if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex))) {
				mTn.vorNeuemBild(mGeraet, mKontext, mKopie);   // Schrift neu: Abbild zum gelesenen Stand sichern, bevor die Kopie überschrieben wird
				std::vector<RECT> aenderung; bool alles = false;
				aenderungenHolen(info, aenderung, alles);   // Änderungs-Rechtecke der Erfassung (vor ReleaseFrame)
				// 29.11.2026 (Flackern): liefert Windows zu einem Bild keine Rechtecke, galt bisher der ganze Bildschirm als geändert - jede Kachel wurde für einige
				// Bilder weich. Jetzt prüft die Grafikkarte den ganzen Bildschirm in Stücken (aenderungPruefen teilt ihn in 256 x 256) und nur geänderte Stücke zählen.
				// Neue Erfassung (mKopieNeu) und Schein-Bildschirm bleiben "alles"; kommt die Antwort nicht rechtzeitig, bleiben alle Stücke (= wie vorher).
				if (alles && !mKopieNeu && mScheinNr < 0 && mKopie && !mTestOhneVergleich && !mVor29Nov) { aenderung.assign(1, RECT{ 0, 0, mBreite, mHoehe }); alles = false; mTaktJetzt.erfassungGanz++; }
				if (!alles) aenderungPruefen(tex, aenderung);   // Neubau Kern: Rechtecke ohne geänderte Pixel fallen weg (verdeckte Fenster, ausgeblendeter Zeiger)
				erfassungKopieren(tex, mKopie, alles ? nullptr : &aenderung);   // Neubau Kern: nur die geänderten Stellen kopieren
				mMipsAlt = true;   // Verkleinerungsstufen erst, wenn "zweifarbig" sie braucht (sonst kostete jedes Bild die ganze 4K-Kette)
				if (alles) mUngezeichnetAlles = true; else mUngezeichnet.insert(mUngezeichnet.end(), aenderung.begin(), aenderung.end());
				if (mUngezeichnet.size() > 512) { mUngezeichnet.clear(); mUngezeichnetAlles = true; }
				klarSchmutz(aenderung, alles);               // kantenscharf: Vorstufe nur dort neu rechnen
				kachelnSchmutz(aenderung, alles);            // Kachelspeicher: berührte Kacheln ungültig
				if (alles) mTaktJetzt.erfassungGanz++;
				else { long long fl = 0; for (const RECT& r : aenderung) fl += (long long)std::max<LONG>(0, r.right - r.left) * std::max<LONG>(0, r.bottom - r.top); mTaktJetzt.reserve2 += int(std::min<long long>(fl / 1024, 1000000)); }   // Takt-Protokoll: geänderte Fläche (Tausend Quellpixel)
				textNeuBildNeu(aenderung, alles);            // Text neu: veraltete Läufe
				tex->Release();
				std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.neueInhalte++;
			}
		}
		if (info.PointerShapeBufferSize > 0) { zeigerFormHolen(info.PointerShapeBufferSize); mZeigerFormNeu = true; }
		freigeben(res);
		mDuplikat->ReleaseFrame();
		return S_OK;
	}

	// Erfassungsbild (so groß wie der echte Ausgang) in die Kopie des Bildschirms; bei einem Test-Schein-Bildschirm nur dessen Teil, sonst alles wie immer.
	// Neubau Kern: mit Änderungs-Rechtecken (Dirty- und Move-Ziel/Quelle der Erfassung, seit dem letzten geholten Bild) nur diese Stellen - die Kopie hält sonst
	// den Stand des letzten Bildes. Viele Rechtecke oder große Fläche: alles (eine Kopie ist dann billiger als viele kleine).
	void erfassungKopieren(ID3D11Texture2D* quelle, ID3D11Texture2D* ziel, const std::vector<RECT>* nur = nullptr) {
		if (nur && !mKopieNeu && mScheinNr < 0 && nur->size() <= 48 && !mTestGanzKopieren) {
			long long flaeche = 0; for (const RECT& r : *nur) flaeche += (long long)std::max<LONG>(0, r.right - r.left) * std::max<LONG>(0, r.bottom - r.top);
			if (flaeche * 2 < (long long)mBreite * mHoehe) {
				for (const RECT& r : *nur) {
					const LONG l = std::max<LONG>(0, r.left), o = std::max<LONG>(0, r.top), re = std::min<LONG>(mBreite, r.right), u = std::min<LONG>(mHoehe, r.bottom);
					if (re <= l || u <= o) continue;
					const D3D11_BOX b{ UINT(l), UINT(o), 0, UINT(re), UINT(u), 1 };
					mKontext->CopySubresourceRegion(ziel, 0, UINT(l), UINT(o), 0, quelle, 0, &b);
				}
				return;
			}
		}
		mKopieNeu = false;
		D3D11_BOX box;
		if (mScheinNr >= 0 && scheinBox(mEchtBildschirm, mBildschirm, box)) mKontext->CopySubresourceRegion(ziel, 0, 0, 0, 0, quelle, 0, &box);
		else mKontext->CopySubresourceRegion(ziel, 0, 0, 0, 0, quelle, 0, nullptr);
	}

	// Wandelt die drei Zeiger-Arten von Windows in ein farbiges Bild mit Transparenz um.
	void zeigerFormHolen(UINT groesse) {
		mZeigerPuffer.resize(groesse);
		DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; UINT benoetigt = 0;
		if (FAILED(mDuplikat->GetFramePointerShape(groesse, mZeigerPuffer.data(), &benoetigt, &si))) return;
		zeigerFormSetzen(mZeigerPuffer.data(), si);
	}

	// Zeigerform aus dem Zeiger-Handle von Windows (GetCursorInfo). Die Erfassung meldet neue Formen nicht immer (über Remotedesktop gar nicht) -
	// dann blieb die erste Form (z. B. der I-Strich) für immer stehen. Wechselt das Handle, wird die Form hier selbst gelesen.
	bool zeigerAusHandle(HCURSOR hc) {
		if (!hc) return false;
		zfHandleMerken(hc);   // Vektorzeiger: System-Zeiger mit eigener Form? (zeigerform.inc) - das Bild wird trotzdem gelesen (Schalter aus, unbekannte Form)
		// Zeigergröße wie die Erfassung (Skalierung des Bildschirms, Windows-Zeigergröße): GetIconInfo liefert sonst oft die 96-dpi-Fassung (halb so groß bei 200 %).
		// System-Zeiger gibt es in mehreren Größen - die passende aus der Ressource holen; geht das nicht, wird beim Zeichnen gestreckt (mZeigerHandleSkala).
		// Windows-Zeigergröße (Einstellungen > Barrierefreiheit > Mauszeiger): CursorBaseSize gilt für 100 % (Standard 32); GetSystemMetrics kennt sie nicht.
		DWORD basis = 0, len = sizeof(basis);
		if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, nullptr, &basis, &len) != ERROR_SUCCESS || basis < 16 || basis > 512) basis = 32;
		const int soll = int(basis) * mBsDpi / 96;
		HCURSOR kopie = soll > 0 ? HCURSOR(CopyImage(hc, IMAGE_CURSOR, soll, soll, LR_COPYFROMRESOURCE)) : nullptr;
		ICONINFO ii{};
		const bool info = GetIconInfo(kopie ? kopie : hc, &ii);
		if (kopie) DestroyCursor(kopie);
		if (!info) return false;
		BITMAP bm{};
		const bool ok = ii.hbmMask && GetObjectW(ii.hbmMask, sizeof(bm), &bm);
		const int b = bm.bmWidth, hm = bm.bmHeight;
		auto lies = [](HBITMAP hb, int w, int h, std::vector<uint32_t>& aus) {   // als 32 Bit von oben nach unten
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			aus.assign(size_t(w) * h, 0);
			HDC dc = GetDC(nullptr); const int n = GetDIBits(dc, hb, 0, h, aus.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc);
			return n == h;
		};
		bool gesetzt = false;
		if (ok && b > 0 && b <= 256 && hm > 0 && hm <= 512) {
			std::vector<uint32_t> maske;
			if (!ii.hbmColor) {   // einfarbig: Maske ist doppelt so hoch (UND oben, XOR unten)
				if (lies(ii.hbmMask, b, hm, maske)) {
					const int pitch = (b + 7) / 8; std::vector<uint8_t> d(size_t(pitch) * hm, 0);
					for (int y = 0; y < hm; y++) for (int x = 0; x < b; x++) if (maske[size_t(y) * b + x] & 0x00FFFFFF) d[size_t(y) * pitch + x / 8] |= uint8_t(0x80 >> (x % 8));
					DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME;
					si.Width = b; si.Height = hm; si.Pitch = pitch; si.HotSpot = { LONG(ii.xHotspot), LONG(ii.yHotspot) };
					zeigerFormSetzen(d.data(), si); gesetzt = true;
				}
			} else {
				std::vector<uint32_t> farbe;
				if (lies(ii.hbmColor, b, hm, farbe) && lies(ii.hbmMask, b, hm, maske)) {
					bool alpha = false; for (uint32_t p : farbe) if (p >> 24) { alpha = true; break; }
					DXGI_OUTDUPL_POINTER_SHAPE_INFO si{}; si.Width = b; si.Height = hm; si.Pitch = b * 4; si.HotSpot = { LONG(ii.xHotspot), LONG(ii.yHotspot) };
					if (alpha) si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_COLOR;
					else {   // ohne Alpha: Maske entscheidet (wie MASKED_COLOR: Alpha 0 = Farbe setzen, FF = mit dem Hintergrund verknüpfen)
						si.Type = DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MASKED_COLOR;
						for (size_t i = 0; i < farbe.size(); i++) farbe[i] = (farbe[i] & 0x00FFFFFF) | ((maske[i] & 0x00FFFFFF) ? 0xFF000000u : 0u);
					}
					zeigerFormSetzen(reinterpret_cast<const uint8_t*>(farbe.data()), si); gesetzt = true;
				}
			}
		}
		if (ii.hbmMask) DeleteObject(ii.hbmMask);
		if (ii.hbmColor) DeleteObject(ii.hbmColor);
		if (gesetzt) mZeigerHandleSkala = (soll > 0 && b > 0 && b < soll) ? float(soll) / float(b) : 1.0f;   // zeigerFormSetzen hat sie auf 1 gesetzt
		return gesetzt || zfAktiv();
	}

	void zeigerFormSetzen(const uint8_t* daten, const DXGI_OUTDUPL_POINTER_SHAPE_INFO& si) {
		{ // Rohdaten behalten (für den Bildschirmwechsel). Größe wie Windows: Pitch * Höhe (einfarbig: doppelte Höhe steckt in si.Height).
			const size_t n = size_t(si.Pitch) * si.Height;
			if (daten != mFormDaten.data()) mFormDaten.assign(daten, daten + n);
			mFormInfo = si;
		}
		const int b = si.Width;
		const int h = si.Type ==DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME ? si.Height / 2 : si.Height;
		std::vector<uint32_t> bgra(size_t(b) * h, 0);
		for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) {
			uint32_t px = 0;
			if (si.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME) {
				const uint8_t maske = 0x80 >> (x % 8);
				const bool und = daten[y * si.Pitch + x / 8] & maske;
				const bool xodr = daten[(y + h) * si.Pitch + x / 8] & maske;
				if (!und && !xodr) px = 0xFF000000;              // schwarz
				else if (!und && xodr) px = 0xFFFFFFFF;          // weiß
				else if (und && xodr) px = 0xFF000000;           // umkehren - als schwarz gezeichnet
			} else {
				const uint32_t q = *(const uint32_t*)&daten[y * si.Pitch + x * 4];
				if (si.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_COLOR) px = q;
				else { // MASKED_COLOR: Alpha 0 = Farbe setzen, Alpha FF = mit Hintergrund verknüpfen
					const uint32_t rgb = q & 0x00FFFFFF;
					px = (q >> 24) == 0 ? (0xFF000000 | rgb) : (rgb ? 0xFF000000 : 0);
				}
			}
			bgra[size_t(y) * b + x] = px;
		}
		freigeben(mZeigerSicht); freigeben(mZeiger);
		D3D11_TEXTURE2D_DESC td{}; td.Width = b; td.Height = h; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
		D3D11_SUBRESOURCE_DATA anfang{ bgra.data(), UINT(b * 4), 0 };
		if (SUCCEEDED(mGeraet->CreateTexture2D(&td, &anfang, &mZeiger)))
			mGeraet->CreateShaderResourceView(mZeiger, nullptr, &mZeigerSicht);
		mZeigerB = b; mZeigerH = h; mZeigerPunkt = { si.HotSpot.x, si.HotSpot.y }; mZeigerHandleSkala = 1.0f;
	}

	// ---------- Zeitdetail: Present-Wartezeit, Abstände, GPU-Zeit (Zeitstempel-Abfragen der Grafikkarte) ----------
	ID3D11Query* mQD[4] = {}; ID3D11Query* mQ0[4] = {}; ID3D11Query* mQ1[4] = {}; bool mQBelegt[4] = {}; int mQNr = 0;
	bool mQEinmalig[4] = {};
	bool mGpuMisst = false;    // eine GPU-Messung dieses Bildes läuft (wird vor dem Direct2D-Teil beendet)   // die Messung gehört zu einem Bild mit einmaliger Arbeit (Schrift neu: neue Liste) - nicht dem Leistungswächter melden
	double mGpuSumme = 0, mGpuMax = 0; int mGpuProben = 0;
	double mZdPresentSumme = 0, mZdPresentMax = 0, mZdAbstandMax = 0; int mZdBilder = 0, mZdLange = 0; LARGE_INTEGER mZdLetztes{};
	bool gpuAnlegen() {
		if (mQD[0]) return true;
		for (int i = 0; i < 4; i++) {
			D3D11_QUERY_DESC d{ D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
			if (FAILED(mGeraet->CreateQuery(&d, &mQD[i]))) return false;
			d.Query = D3D11_QUERY_TIMESTAMP;
			if (FAILED(mGeraet->CreateQuery(&d, &mQ0[i])) || FAILED(mGeraet->CreateQuery(&d, &mQ1[i]))) return false;
			if (FAILED(mGeraet->CreateQuery(&d, &mQK0[i])) || FAILED(mGeraet->CreateQuery(&d, &mQKM[i])) || FAILED(mGeraet->CreateQuery(&d, &mQK1[i]))) { freigeben(mQK0[i]); freigeben(mQKM[i]); freigeben(mQK1[i]); }   // Kachel-Zeit (Zeitbudget); fehlt sie, regelt der Kachelweg nach den Present-Abständen
		}
		return true;
	}
	void gpuAbfragenFreigeben() { for (int i = 0; i < 4; i++) { freigeben(mQD[i]); freigeben(mQ0[i]); freigeben(mQ1[i]); freigeben(mQK0[i]); freigeben(mQKM[i]); freigeben(mQK1[i]); mQKAnzahl[i] = 0; mQBelegt[i] = false; } }
	void gpuAbholen() {
		for (int k = 0; k < 4; k++) {
			if (!mQBelegt[k]) continue;
			D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
			if (mKontext->GetData(mQD[k], &dj, sizeof dj, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) continue;
			kachelZeitAbholen(k, dj);   // Kachelweg: Kosten je Kachel (auch bei "disjoint", siehe dort)
			UINT64 a = 0, b = 0;
			if (!dj.Disjoint && mKontext->GetData(mQ0[k], &a, 8, 0) == S_OK && mKontext->GetData(mQ1[k], &b, 8, 0) == S_OK && b >= a) {
				const double ms = 1000.0 * double(b - a) / double(dj.Frequency);
				mGpuSumme += ms; mGpuMax = std::max(mGpuMax, ms); mGpuProben++; if (!mQEinmalig[k]) mQsGpuLetzte = ms;
				if (gTaktAn.load()) { std::lock_guard<std::mutex> g(gTaktSperre); if (mQTakt[k] >= gTaktBasis && mQTakt[k] - gTaktBasis < gTakt.size()) gTakt[size_t(mQTakt[k] - gTaktBasis)].gpuMs = ms; }
			} else if (gTaktAn.load()) {   // Takt-Protokoll: "disjoint" (Takt der Grafikkarte hat gewechselt) vermerken; die Zeit trotzdem eintragen (Intel meldet fast jedes Bild "disjoint")
				const bool da = dj.Frequency > 0 && mKontext->GetData(mQ0[k], &a, 8, 0) == S_OK && mKontext->GetData(mQ1[k], &b, 8, 0) == S_OK && b >= a;
				std::lock_guard<std::mutex> g(gTaktSperre);
				if (mQTakt[k] >= gTaktBasis && mQTakt[k] - gTaktBasis < gTakt.size()) {
					LmTaktBild& t = gTakt[size_t(mQTakt[k] - gTaktBasis)];
					t.reserve |= 1;
					if (da) { const double ms = 1000.0 * double(b - a) / double(dj.Frequency); if (ms < 1000.0) t.gpuMs = ms; }
				}
			}
			mQBelegt[k] = false;
		}
	}
	bool gpuBegin() {
		if (!gpuAnlegen()) return false;
		gpuAbholen();
		const int i = mQNr % 4;
		if (mQBelegt[i]) return false;   // die Antwort von vor vier Bildern ist noch nicht da: dieses Bild nicht messen
		mKontext->Begin(mQD[i]); mKontext->End(mQ0[i]);
		return true;
	}
	void gpuEnde() { const int i = mQNr % 4; mKontext->End(mQ1[i]); mKontext->End(mQD[i]); mQBelegt[i] = true; mQEinmalig[i] = mQsEinmalig; mQTakt[i] = mTaktNr; mQNr++; }
	// Takt-Protokoll: Nummer des laufenden Bildes und die Zahlen des Kachelspeichers für dieses Bild
	uint64_t mQTakt[4] = {}; uint64_t mTaktNr = 0; LmTaktBild mTaktJetzt{};
	void taktEintragen(double cpuMs, const LARGE_INTEGER& nachPresent, const LARGE_INTEGER& f) {
		if (gTaktAn.load()) {
			LmTaktBild b = mTaktJetzt; b.presentMs = 1000.0 * double(nachPresent.QuadPart) / double(f.QuadPart); b.cpuMs = cpuMs; b.gpuMs = -1;
			// DXGI-Statistik nur jedes 30. Bild (in jedem Bild halbierte sie am Laptop die Bildrate): wie viele Bilder der Bildschirm wirklich gezeigt hat
			if (mKette && (mTaktNr % 30) == 0) { DXGI_FRAME_STATISTICS st{}; if (SUCCEEDED(mKette->GetFrameStatistics(&st))) { b.dxgiPresentCount = st.PresentCount; b.dxgiRefreshCount = st.PresentRefreshCount; } }
			std::lock_guard<std::mutex> g(gTaktSperre);
			if (gTakt.empty()) gTaktBasis = mTaktNr;
			if (mTaktNr - gTaktBasis == gTakt.size() && gTakt.size() < 32768) gTakt.push_back(b);
		}
		mTaktNr++; mTaktJetzt = LmTaktBild{};
	}
	void zeitdetailVeroeffentlichen() {
		LmZeitdetail z{};
		z.bilder = mZdBilder; z.presentMittelMs = mZdBilder ? mZdPresentSumme / mZdBilder : 0; z.presentMaxMs = mZdPresentMax; z.abstandMaxMs = mZdAbstandMax; z.langeAbstaende = mZdLange;
		z.gpuProben = mGpuProben; z.gpuMittelMs = mGpuProben ? mGpuSumme / mGpuProben : 0; z.gpuMaxMs = mGpuMax;
		{ std::lock_guard<std::mutex> g(gMesswerteSperre); gZeitdetail = z; }
		mZdPresentSumme = mZdPresentMax = mZdAbstandMax = 0; mZdBilder = mZdLange = 0; mGpuSumme = mGpuMax = 0; mGpuProben = 0;
	}

	// Echten Zeiger ausblenden? Nur, wenn der eigene gezeichnet wird, das Lupenfenster sichtbar ist und der Zeiger darauf steht (nicht in einer Ausnahme).
	bool systemZeigerAusblendenSoll() const {
		if (!gSystemZeigerAusblenden.load() || gZeigerGroesse.load() <= 0.0f || gHaengt.load() || !mFenster || !IsWindowVisible(mFenster)) return false;
		POINT p{}; if (!GetCursorPos(&p)) return false;
		RECT f{}; if (!GetWindowRect(mFenster, &f) || !PtInRect(&f, p)) return false;
		for (const RECT& a : mAlleAusnahmen) if (!EqualRect(&a, &mStreifen) && PtInRect(&a, p)) return false;
		return !fensterUeberLupeAn(p);
	}

	// Lupe wieder ganz nach vorn (Rückmeldung 27.10.: "NVDA-Menü: im Vordergrund das kleine in Originalgröße, dahinter die Vergrößerung"; ebenso das Bedienfenster).
	// NVDAs eigene Fenster (Menüs, Dialoge, Bedienfenster) liegen wie die Lupe im UIAccess-Band und landen beim Öffnen VOR ihr. Die des NVDA-Hauptfadens
	// schiebt der Fadenhaken (vornHakenProzedur) sofort darunter; hier bleiben Fenster anderer Fäden/Programme. Höchstens alle 100 ms
	// (kein Wettlauf mit anderen Programmen, die sich auch nach vorn holen); danach die eigenen Hilfsfenster wieder über die Lupe.
	ULONGLONG mObenGeprueftMs = 0;
	void lupeObenHalten() {
		altesEnttarnen(150);   // Sicherung: nichts bleibt getarnt
		const ULONGLONG jetzt = GetTickCount64();
		if (jetzt - mObenGeprueftMs < 100 || !mFenster || !IsWindowVisible(mFenster)) return;
		mObenGeprueftMs = jetzt;
		using DwmAttrF = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
		static DwmAttrF dwmAttr = [] {
			HMODULE m = LoadLibraryW(L"dwmapi.dll");
			return m ? reinterpret_cast<DwmAttrF>(GetProcAddress(m, "DwmGetWindowAttribute")) : DwmAttrF(nullptr);
		}();
		bool fremdDavor = false, knopfOben = false;
		HWND h = mFenster;
		HWND versteckteEigene[16]; int nVersteckt = 0;
		const HWND knopf = gKnopfH.load();
		for (int i = 0; i < 64 && !fremdDavor; i++) {
			h = GetWindow(h, GW_HWNDPREV);
			if (!h) break;
			if (h == knopf) { knopfOben = true; continue; }
			if (h == mGriff || h == mLeiste || h == mLokator) continue;
			// Unsichtbare Fenster unseres Prozesses (NVDA-Dialoge, Bedienfenster) vorsorglich unter die Lupe: zeigt man sie, erscheinen sie an ihrem
			// alten Platz - gemessen blitzte das Bedienfenster beim ersten Öffnen nach dem NVDA-Start ~10 ms unvergrößert auf.
			if (!IsWindowVisible(h)) {
				DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
				if (pid == GetCurrentProcessId() && nVersteckt < 16) versteckteEigene[nVersteckt++] = h;
				continue;
			}
			if (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT) continue;
			RECT r{}; if (!GetWindowRect(h, &r) || IsRectEmpty(&r)) continue;
			DWORD versteckt = 0;
			if (dwmAttr && SUCCEEDED(dwmAttr(h, 14 /*DWMWA_CLOAKED*/, &versteckt, sizeof(versteckt))) && versteckt) continue;
			fremdDavor = true;
		}
		// ASYNC: die Fenster gehören NVDAs Hauptfaden - nie auf ihn warten (lm_stop wartet dort auf diesen Faden)
		for (int i = 0; i < nVersteckt; i++)
			SetWindowPos(versteckteEigene[i], mFenster, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
		// Der schwebende Knopf muss über der Lupe liegen (sie setzt sich beim Anlegen/Verschieben selbst ganz nach oben): nachholen. ASYNC - sein Fenster gehört einem anderen Faden.
		if (!fremdDavor && knopf && !knopfOben && IsWindowVisible(knopf))
			SetWindowPos(knopf, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS);
		if (!fremdDavor) return;
		gNachVornGeholt++;
		const UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
		SetWindowPos(mFenster, HWND_TOPMOST, 0, 0, 0, 0, f);
		for (HWND eigen : { mLokator, mGriff, mLeiste }) if (eigen && IsWindowVisible(eigen)) SetWindowPos(eigen, HWND_TOPMOST, 0, 0, 0, 0, f);
		if (knopf && IsWindowVisible(knopf)) SetWindowPos(knopf, HWND_TOPMOST, 0, 0, 0, 0, f | SWP_ASYNCWINDOWPOS);
	}

	// Liegt an Punkt p ein sichtbares Fenster ÜBER dem Lupenfenster (Bedienfenster, Lasche, Auswahlfenster, Griff der Teilung)? Dort malt die Lupe
	// ihren Zeiger UNTER dieses Fenster - der echte muss sichtbar bleiben (Rückmeldung 27.10.: "Zeiger verschwindet hinter dem Bedienfenster").
	// WindowFromPoint taugt nicht (überspringt WS_EX_TRANSPARENT-Fenster wie die Lupe selbst). Klickdurchlässige Fenster (Windows' CursorVisual,
	// Lokator) und versteckte (gecloakte) zählen nicht.
	bool fensterUeberLupeAn(POINT p) const {
		using DwmAttrF = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
		static DwmAttrF dwmAttr = [] {
			HMODULE m = LoadLibraryW(L"dwmapi.dll");
			return m ? reinterpret_cast<DwmAttrF>(GetProcAddress(m, "DwmGetWindowAttribute")) : DwmAttrF(nullptr);
		}();
		HWND h = mFenster;
		for (int i = 0; i < 64; i++) {
			h = GetWindow(h, GW_HWNDPREV);
			if (!h) return false;
			if (!IsWindowVisible(h) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT)) continue;
			RECT r{}; if (!GetWindowRect(h, &r) || !PtInRect(&r, p)) continue;
			DWORD versteckt = 0;
			if (dwmAttr && SUCCEEDED(dwmAttr(h, 14 /*DWMWA_CLOAKED*/, &versteckt, sizeof(versteckt))) && versteckt) continue;
			return true;
		}
		return false;
	}

	void zeichnen(float ox, float oy, float z, POINT maus) {
		LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
		CURSORINFO ci{ sizeof(ci) }; GetCursorInfo(&ci);
		// Haben WIR den echten Zeiger ausgeblendet, meldet Windows ihn evtl. als unsichtbar - der eigene soll trotzdem erscheinen (solange es eine Zeigerform gibt).
		if (gSystemZeigerVersteckt.load() && ci.hCursor) ci.flags |= CURSOR_SHOWING;
		if (nurAussen(ci.ptScreenPos)) ci.flags &= ~CURSOR_SHOWING;   // Nur-Bildschirm: Zeiger auf dem anderen Bildschirm gehört nicht ins Lupenbild (dort ist der echte zu sehen)
		if (gZeigerBisBewegungAus.load()) {   // beim Tippen ausgeblendet: wieder da, sobald die Maus sich mehr als 2 Pixel bewegt
			if (zeigerWiederDa(ci.ptScreenPos.x, ci.ptScreenPos.y, gZeigerRuhX.load(), gZeigerRuhY.load())) gZeigerBisBewegungAus = false;
			else ci.flags &= ~CURSOR_SHOWING;
		}
		schwereAbholen();
		const bool zd = gZeitdetailAn.load();
		const bool gpuAktiv = gpuBegin();   // GPU-Zeitstempel braucht das Zeitbudget des Kachelspeichers (und die Messungen)
		const QsKonfig wirksam = qsVorbereiten(z);   // Leistungswächter: gewählte Einstellung, ggf. eine Stufe leichter
		mGpuMisst = gpuAktiv;
		rendern(ox, oy, z, maus, wirksam.filter, wirksam.glaettung, gZeigerGroesse.load(), (ci.flags & CURSOR_SHOWING) != 0);
		if (mGpuMisst) { gpuEnde(); mGpuMisst = false; }
		QueryPerformanceCounter(&t1);
		mLetzteZeichenMs = 1000.0 * double(t1.QuadPart - t0.QuadPart) / double(f.QuadPart);
		mKette->Present(1, 0);
		mGeradePresent = true;
		{ LARGE_INTEGER q1; QueryPerformanceCounter(&q1); qsNachBild(mLetzteZeichenMs, q1, f); kachelBudgetNachBild(q1, f); taktEintragen(mLetzteZeichenMs, q1, f); }
		if (zd) { // Present-Wartezeit und Abstand zum vorigen Present (ein Abstand über 25 ms = mindestens ein Bildwechsel des 60-Hz-Bildschirms ausgelassen)
			LARGE_INTEGER p1; QueryPerformanceCounter(&p1);
			const double pm = 1000.0 * double(p1.QuadPart - t1.QuadPart) / double(f.QuadPart);
			mZdPresentSumme += pm; mZdPresentMax = std::max(mZdPresentMax, pm); mZdBilder++;
			if (mZdLetztes.QuadPart) {
				const double ab = 1000.0 * double(p1.QuadPart - mZdLetztes.QuadPart) / double(f.QuadPart);
				mZdAbstandMax = std::max(mZdAbstandMax, ab); if (ab > 25.0) mZdLange++;
			}
			mZdLetztes = p1;
		}
		if (mStartMessen && !gErstesBild.exchange(true)) { const double t = msSeitStart(); std::lock_guard<std::mutex> g(gMesswerteSperre); gStartzeiten.ersteBildMs = t; }
	}

	// Vorstufen für "kantenscharf": entfärbte Quelle (klar) und Gauß-Unschärfe davon. Nur neu, wenn sich das Bildschirmbild
	// (oder die Entfärben-Einstellung) geändert hat - bei ruhendem Bildschirm und bewegter Ansicht kostet das nichts.
	// Das Gebiet, für das die Vorstufen gerechnet werden: nur das, was die Ansicht zeigt, plus Rand (die Vorstufen reichen bis KS_RAND Pixel weit
	// in ihre Nachbarschaft). Das spart Speicher und Rechenzeit gegenüber dem ganzen Bildschirm. Die Größe hängt nur von Zoom und Ausgabegröße ab
	// (so werden die Texturen beim Verschieben der Ansicht nicht neu angelegt), die Lage wird nur geändert, wenn die Ansicht den Rand erreicht.
	static constexpr int KS_RAND = 64, KS_RAND_BAU = 88;   // KS_RAND: Neubau Kern 27.11. von 48 auf 64 - gemessen (Vorstufen mit Unsinn vorbelegt, Kachel-Prüfung): erst ab 64 ist das Innere richtig (die Teilpixel-Durchgänge reichen weiter)
	void gebietPlanen(float ox, float oy, float z) {
		auto auf = [](int v, int m) { return (v + m - 1) / m * m; };
		const float sichtB = float(mAusB) / z, sichtH = float(mAusH) / z;
		const int rb = std::min(mBreite, auf(int(std::ceil(sichtB)) + 2 * KS_RAND_BAU, 32)), rh = std::min(mHoehe, auf(int(std::ceil(sichtH)) + 2 * KS_RAND_BAU, 32));
		mKsZoom = z;
		if (mKlarTex[0] && (mKlarB != rb || mKlarH != rh)) { // Größe hat sich geändert (Zoom, Ausgabe, Bildschirm): Texturen neu
			for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); }
			srFreigeben();
			klarUngueltig();
		}
		if (z < 2.0f && mSrTex[0]) { srFreigeben(); }
		const int vx0 = std::max(0, int(std::floor(ox)) - KS_RAND), vy0 = std::max(0, int(std::floor(oy)) - KS_RAND);
		const int vx1 = std::min(mBreite, int(std::ceil(ox + sichtB)) + KS_RAND), vy1 = std::min(mHoehe, int(std::ceil(oy + sichtH)) + KS_RAND);
		const bool deckt = mKlarTex[0] && mRegX <= vx0 && mRegY <= vy0 && mRegX + mKlarB >= vx1 && mRegY + mKlarH >= vy1;
		if (!deckt) {
			klarUngueltig(); mKlarRegionNeu = true;
			mRegX = std::max(0, std::min(mBreite - rb, (int(ox + sichtB * 0.5f) - rb / 2) / 16 * 16));
			mRegY = std::max(0, std::min(mHoehe - rh, (int(oy + sichtH * 0.5f) - rh / 2) / 16 * 16));
		}
		if (!deckt && (mTestRegVersatzX || mTestRegVersatzY)) {   // nur Selbsttest: Gebiet verschieben, solange es die Ansicht samt Rand noch deckt
			mRegX = std::max(vx1 - rb, std::min(vx0, std::max(0, std::min(mBreite - rb, mRegX + mTestRegVersatzX))));
			mRegY = std::max(vy1 - rh, std::min(vy0, std::max(0, std::min(mHoehe - rh, mRegY + mTestRegVersatzY))));
		}
		mKlarB = rb; mKlarH = rh;
	}

	// Vorstufen für "kantenscharf" (nur im Gebiet, siehe gebietPlanen). Nur neu, wenn sich das Bildschirmbild, das Gebiet
	// oder die Entfärben-Einstellung geändert hat - bei ruhendem Bildschirm und bewegter Ansicht (im Gebiet) kostet das nichts.
	void kantenscharfVorstufe() {
		const int entf = mQsEntfAus ? 0 : gEntfaerben.load();
		// Nur zur Messung: FREIELUPE_KS_DAUERLAST=1 rechnet die Vorstufen in jedem Bild neu (Worst Case: Bildschirm ändert sich ständig, z. B. Video).
		static const bool dauerlast = GetEnvironmentVariableW(L"FREIELUPE_KS_DAUERLAST", nullptr, 0) > 0;
		// Ganz neu nur, wenn Gebiet, Größe, Einstellung oder Gerät sich geändert haben (mKlarGueltig = false); bei neuem Bildinhalt nur die geänderten Stellen.
		// Nur zur Messung: FREIELUPE_KS_IMMER_GANZ=1 rechnet bei jeder Änderung das ganze Gebiet (alte Arbeitsweise, zum Vergleich).
		static const bool immerGanz = GetEnvironmentVariableW(L"FREIELUPE_KS_IMMER_GANZ", nullptr, 0) > 0;
		const bool voll = !mKlarGueltig || dauerlast || immerGanz || mKlarEntfaerben != entf || !mKlarTex[0];
		if (!voll && mKlarSchmutz.empty()) return;
		// Leistungswächter, Stufe 1: ändert sich nur der Bildinhalt (Gebiet und Einstellung gleich), rechnet die Grafikkarte die Vorstufen höchstens alle QS_VORSTUFE_MIN_MS neu
		if (mQsVorstufeSelten && !dauerlast && mKlarTex[0] && mKlarEntfaerben == entf && !mKlarRegionNeu && zeitMs() - mKlarBerechnetMs < QS_VORSTUFE_MIN_MS) return;
		mKlarFlaecheVoll = (long long)mKlarB * mKlarH;
		if (voll || !klarScherenBauen()) mKlarScheren.clear();
		else if (mKlarScheren.empty()) { mKlarSchmutz.clear(); mKlarFlaeche = 0; return; }   // die Änderungen liegen außerhalb des Gebiets
		mKlarSchmutz.clear();
		mKlarFlaeche = 0; for (const D3D11_RECT& r : mKlarScheren) mKlarFlaeche += (long long)(r.right - r.left) * (r.bottom - r.top);
		if (mKlarScheren.empty()) mKlarFlaeche = mKlarFlaecheVoll;
		if (!klarTexturenSicher()) return;
		if (mKlarScheren.empty()) vorstufeDurchgaenge();
		else { // Neubau Kern: je Stück um 2R rechnen, den äußeren Rand (R) vorher sichern und zurückkopieren - dort rechnen die Teilpixel-Iterationen mit
		       // unfertigen Nachbarn und überschrieben bisher richtige Werte (Selbsttest "Vorstufe nur im geänderten Gebiet": bis 29 Stufen)
			const std::vector<D3D11_RECT> alle = mKlarScheren;
			for (const D3D11_RECT& s : alle) {
				const RECT c{ s.left, s.top, s.right, s.bottom };
				const RECT in{ c.left == 0 ? 0 : c.left + KS_RAND, c.top == 0 ? 0 : c.top + KS_RAND, c.right == mKlarB ? mKlarB : c.right - KS_RAND, c.bottom == mKlarH ? mKlarH : c.bottom - KS_RAND };
				const bool gesichert = randSichern(c);
				mKlarScheren.assign(1, s);
				vorstufeDurchgaenge();
				if (gesichert) randKopieren(c, true, &in);
			}
			mKlarScheren = alle;
		}
		mKlarGueltig = true; mKlarEntfaerben = entf; mKlarBerechnetMs = zeitMs(); mKlarRegionNeu = false;
	}

	// Legt die Vorstufen-Texturen in Gebietsgröße an (falls nötig). Neu angelegt = Inhalt unbestimmt: alle Blöcke des Kachelwegs ungültig (klarUngueltig).
	bool klarTexturenSicher() {
		if (mKlarTex[0]) return true;
		klarUngueltig();
		D3D11_TEXTURE2D_DESC td{}; td.Width = mKlarB; td.Height = mKlarH; td.MipLevels = 1; td.ArraySize = 1;
		td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
		const DXGI_FORMAT formate[KLAR_N] = { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM };
		for (int i = 0; i < KLAR_N; i++) {
			td.Format = formate[i];
			if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mKlarTex[i])) || FAILED(mGeraet->CreateShaderResourceView(mKlarTex[i], nullptr, &mKlarSicht[i])) ||
				FAILED(mGeraet->CreateRenderTargetView(mKlarTex[i], nullptr, &mKlarZiel[i]))) {
				for (int j = 0; j < KLAR_N; j++) { freigeben(mKlarZiel[j]); freigeben(mKlarSicht[j]); freigeben(mKlarTex[j]); }
				return false;
			}
		}
		return true;
	}

	// Alle Vorstufen-Durchgänge (klar, Tonfarben, Zweiton-Gewicht, Kantenmodell, ab Zoom 2 das Teilpixel-Raster), beschränkt auf mKlarScheren (leer = ganzes Gebiet).
	void vorstufeDurchgaenge() {
		D3D11_VIEWPORT vp{ 0, 0, float(mKlarB), float(mKlarH), 0, 1 };
		mKontext->RSSetViewports(1, &vp);
		mKontext->IASetInputLayout(nullptr);
		mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
		mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
		ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
		mKontext->PSSetSamplers(0, 2, sampler);
		mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
		mKontext->VSSetShader(mVsVoll, nullptr, 0);
		ID3D11ShaderResourceView* nix[6] = {};
		// Ziel(e) und Eingaben: t2 klar, t6 A, t7 B
		auto durchgang = [&](ID3D11PixelShader* ps, int ziel, int ziel2, bool mitKlar, bool mitAB, bool mitMasse = false) {
			mKontext->PSSetShaderResources(2, 6, nix);
			ID3D11RenderTargetView* rt[2] = { mKlarZiel[ziel], ziel2 >= 0 ? mKlarZiel[ziel2] : nullptr };
			mKontext->OMSetRenderTargets(ziel2 >= 0 ? 2 : 1, rt, nullptr);
			mKontext->PSSetShader(ps, nullptr, 0);
			mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
			if (mitKlar) mKontext->PSSetShaderResources(2, 1, &mKlarSicht[0]);
			if (mitAB) { mKontext->PSSetShaderResources(6, 1, &mKlarSicht[3]); mKontext->PSSetShaderResources(7, 1, &mKlarSicht[4]); }
			if (mitMasse) mKontext->PSSetShaderResources(5, 1, &mKlarSicht[1]);
			zeichneGeschert(1);
			mKontext->PSSetShaderResources(2, 6, nix);
			mKontext->PSSetShaderResources(14, 1, nix);
		};
		// Nur zur Messung: FREIELUPE_KS_WDH=n führt alle Vorstufen n-mal aus (zeigt, wie viel Luft die Grafikkarte hat: ab wann fallen die Bilder je Sekunde unter 60).
		static const int wdh = [] { wchar_t b[16]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_KS_WDH", b, 16); return n > 0 && n < 16 ? std::max(1, _wtoi(b)) : 1; }();
		for (int wd = 0; wd < wdh; wd++) {
		durchgang(mPsKlar, 0, -1, false, false);
		durchgang(mPsExt, 3, 4, true, false);          // Tonfarben A/B
		durchgang(mPsMasse, 1, -1, true, true);        // Zweiton-Gewicht je Quellpixel
		durchgang(mPsModell, 2, 5, true, true, true); // gerades Kantenstück je Quellpixel (+ Geradheit)
		}
		{ ID3D11RenderTargetView* keins[2] = {}; mKontext->OMSetRenderTargets(2, keins, nullptr); }
		if (mKsZoom >= 2.0f) srDurchgaenge();
	}

	void srFreigeben() {
		for (int i = 0; i < 4; i++) { freigeben(mSrZiel[i]); freigeben(mSrSicht[i]); freigeben(mSrTex[i]); }
	}

	// Rechnet das Teilpixel-Raster im Gebiet (siehe psSrT ... im Shader)
	void srDurchgaenge() {
		if (!mSrTex[0]) {
			mKlarScheren.clear();   // neue Raster-Texturen: alles rechnen
			D3D11_TEXTURE2D_DESC td{}; td.MipLevels = 1; td.ArraySize = 1; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
			for (int i = 0; i < 4; i++) {
				td.Format = i == 0 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R16_FLOAT;   // T: Deckung + Anteil "ungeglättet" + Eckenmaß
				td.Width = UINT(i >= 2 ? mKlarB * SR_S : mKlarB); td.Height = UINT(i >= 2 ? mKlarH * SR_S : mKlarH);
				if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mSrTex[i])) || FAILED(mGeraet->CreateShaderResourceView(mSrTex[i], nullptr, &mSrSicht[i])) ||
					FAILED(mGeraet->CreateRenderTargetView(mSrTex[i], nullptr, &mSrZiel[i]))) { srFreigeben(); return; }
			}
		}
		ID3D11ShaderResourceView* nix[10] = {};
		auto durchgang = [&](ID3D11PixelShader* ps, int ziel, int breite, int hoehe, bool mitKlarAB, int t4, int t8, int t9) {
			mKontext->PSSetShaderResources(2, 8, nix);   // t2..t9 frei machen (ein Ziel darf nicht zugleich Eingabe sein)
			mKontext->OMSetRenderTargets(1, &mSrZiel[ziel], nullptr);
			D3D11_VIEWPORT vp{ 0, 0, float(breite), float(hoehe), 0, 1 };
			mKontext->RSSetViewports(1, &vp);
			mKontext->PSSetShader(ps, nullptr, 0);
			mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
			if (mitKlarAB) { mKontext->PSSetShaderResources(2, 1, &mKlarSicht[0]); mKontext->PSSetShaderResources(5, 1, &mKlarSicht[1]); mKontext->PSSetShaderResources(14, 1, &mKlarSicht[5]); mKontext->PSSetShaderResources(6, 1, &mKlarSicht[3]); mKontext->PSSetShaderResources(7, 1, &mKlarSicht[4]); }
			if (t4 >= 0) mKontext->PSSetShaderResources(4, 1, &mSrSicht[t4]);
			if (t8 >= 0) mKontext->PSSetShaderResources(8, 1, &mSrSicht[t8]);
			if (t9 >= 0) mKontext->PSSetShaderResources(9, 1, &mSrSicht[t9]);
			zeichneGeschert(breite == mKlarB ? 1 : SR_S);
		};
		const int rb = mKlarB, rh = mKlarH, gb = mKlarB * SR_S, gh = mKlarH * SR_S;
		// Zur Fehlersuche: FREIELUPE_KS_SR="n,push0,push1,lam,blur,eps,nEnde,pushEnde,lamEnde,nBin,glattBin,lamBin,pushBin0,pushBin1" (Zahlen mit Punkt, durch Komma getrennt;
		// die ersten neun gelten für Graustufen-Schrift, die letzten fünf für zweitönige: Durchgänge, Glättung entlang der Kante, Schrittweite der Rückrechnung, Schieben von ... bis ...)
		static const std::vector<double> par = [] {
			std::vector<double> v = { SR_DURCHGAENGE, 0.2, 0.6, 1.5, 0.1, 0.1, 3, 0.0, 1.5, 10, 0.4, 1.0, 0.2, 0.6 };
			wchar_t b[256]; const DWORD k = GetEnvironmentVariableW(L"FREIELUPE_KS_SR", b, 256);
			if (k > 0 && k < 256) { std::wstring t(b); size_t i = 0, pos = 0; while (pos <= t.size() && i < v.size()) { size_t e = t.find(L',', pos); if (e == std::wstring::npos) e = t.size(); if (e > pos) v[i] = _wtof(t.substr(pos, e - pos).c_str()); i++; pos = e + 1; } }
			return v;
		}();
		auto konst = [&](double push, double lam, double blur, double eps, double grauAktiv, double binGlatt, double binLam, double binPush) {
			Konstanten kk = mLetzteK; kk.srPush = float(push); kk.srLam = float(lam); kk.srBlur = float(blur); kk.srEps = float(eps);
			kk.srGrau = float(grauAktiv); kk.srBinGlatt = float(binGlatt); kk.srBinLam = float(binLam); kk.srBinPush = float(binPush);
			D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &kk, sizeof(kk)); mKontext->Unmap(mKonstanten, 0); }
		};
		const int n = int(par[0]), nEnde = int(par[6]);
		durchgang(mPsSrT, 0, rb, rh, true, -1, -1, -1);
		durchgang(mPsSrInit, 2, gb, gh, false, 0, -1, -1);
		const int gesamt = std::max(n + nEnde, int(par[9]));   // Graustufen-Pixel rechnen nur in den ersten n und den letzten nEnde Durchgängen, zweitönige in allen
		for (int it = 0; it < gesamt; it++) {
			const bool ende = it >= gesamt - nEnde, grau = it < n || ende;
			const double t = n > 1 ? double(it) / double(n - 1) : 1.0, tb = gesamt > 1 ? double(it) / double(gesamt - 1) : 1.0;
			konst(ende ? par[7] : par[1] + (par[2] - par[1]) * t, ende ? par[8] : par[3], par[4], par[5], grau ? 1.0 : 0.0, par[10], par[11], par[12] + (par[13] - par[12]) * tb);
			durchgang(mPsSrFehler, 1, rb, rh, false, 0, 2, -1);
			durchgang(mPsSrUpdate, 3, gb, gh, false, 0, 2, 1);
			durchgang(mPsSrGlaetten, 2, gb, gh, false, 0, 3, -1);
		}
		{ D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &mLetzteK, sizeof(mLetzteK)); mKontext->Unmap(mKonstanten, 0); } }
		mKontext->PSSetShaderResources(2, 8, nix);
		{ ID3D11RenderTargetView* keins[2] = {}; mKontext->OMSetRenderTargets(2, keins, nullptr); }
	}

	void rendern(float ox, float oy, float z, POINT maus, int filter, int glaettung, float zg, bool zeigerZeigen) {
		// Solange die schweren Shader noch im Hintergrund übersetzen: kantenscharf zeichnet bikubisch, smarte Invertierung wie normal.
		if (glaettung == 3 && !mKsBereit) glaettung = 2;
		if (filter == 4 && (!mPsFoto || !mPsFoto2 || mLupeStufe < 2)) filter = 0;
		// Neubau Kern: Weg dieses Bildes (mKachelModus vom Zeichenfaden; Selbsttest/Messungen: 0). Übersicht immer direkt. 1 = direkt billig (Zoom ändert sich gerade).
		const int weg = mUebAktiv ? 0 : mKachelModus;
		if (weg == 1 && glaettung == 3) glaettung = 2;
		if (filter == 3 && mMipsAlt && mKopieSicht) { mKontext->GenerateMips(mKopieSicht); mMipsAlt = false; }   // "zweifarbig" liest Mip-Stufe 4 (Umgebungshelligkeit)
		const bool wissenAn = filter == 3 && textWissenVorbereiten(z);   // "zweifarbig": Textläufe aus NVDA als Maske (textneu-maschine.inc)
		const float massstab = z * zg;
		Konstanten k{};
		k.ursprungX = ox; k.ursprungY = oy; k.quellB = float(mBreite); k.quellH = float(mHoehe);
		k.ausB = float(mAusB); k.ausH = float(mAusH);
		std::vector<RECT> ausnahmenJetzt = mShaderAusnahmen;
		if (mUebAktiv && mUebRand) { // Übersicht verkleinert: die Fläche rechts und unter dem Bildschirmbild ist dunkel (als Ausnahmen vorn eingefügt)
			ausnahmenJetzt.insert(ausnahmenJetzt.begin(), { RECT{ mBreite, -100000, 100000, 100000 }, RECT{ -100000, mHoehe, 100000, 100000 } });
		}
		k.ausnAnzahl = int(std::min<size_t>(ausnahmenJetzt.size(), 17));
		for (int i = 0; i < k.ausnAnzahl; i++) {
			k.ausn[i * 4] = float(ausnahmenJetzt[i].left); k.ausn[i * 4 + 1] = float(ausnahmenJetzt[i].top);
			k.ausn[i * 4 + 2] = float(ausnahmenJetzt[i].right); k.ausn[i * 4 + 3] = float(ausnahmenJetzt[i].bottom);
		}
		k.zoom = z; k.filter = filter; k.glaettung = glaettung;
		k.entfaerben = (mQsEntfAus || weg == 1) ? 0 : gEntfaerben.load(); k.schutzAus = mTestSchutzAus; k.ksTonAus = mTestTonAus; k.smartLinieAus = mTestSmartLinieAus + 2.0f * mTestSmartVerbAus; k.eckeAlt = mTestEckeAlt; k.fotoFlaecheAus = mTestFotoFlaecheAus + 2.0f * mTestSpitzenAlt + (mTestKernAlt ? 0.25f : 0.0f) + (mTestLaufAlt ? 0.0625f : 0.0f);
		if (glaettung == 3 && weg != 2) {
			if (mTestGebietWieKachel) { const int g0x = int(std::lround(double(ox) * z)), g0y = int(std::lround(double(oy) * z)); gebietPlanenKachel(kDiv(g0x, KT), kDiv(g0x + mAusB - 1, KT), kDiv(g0y, KT), kDiv(g0y + mAusH - 1, KT), z); }   // nur Selbsttest
			else gebietPlanen(ox, oy, z);
		}
		k.regOx = mRegX; k.regOy = mRegY; k.regGx = std::max(mKlarB, 1); k.regGy = std::max(mKlarH, 1);
		k.zx = (maus.x - ox) * z - mZeigerPunkt.x * massstab * mZeigerHandleSkala;
		k.zy = (maus.y - oy) * z - mZeigerPunkt.y * massstab * mZeigerHandleSkala;
		k.zb = mZeigerB * massstab * mZeigerHandleSkala; k.zh = mZeigerH * massstab * mZeigerHandleSkala;
		zfKonstanten(k, maus, ox, oy, z, massstab);   // Vektorzeiger: eigenes Zeigerrechteck und Form (zeigerform.inc), sonst unverändert
		const uint32_t ts = gZweiSchrift.load(), tg = gZweiGrund.load();
		if (mFenster) mZweiMass = std::max(0.5f, std::min(2.0f, float(mBsDpi) / 192.0f));   // echte Lupe: Windows-Skalierung (Tests ohne Fenster: fest)
		k.schriftR = ((ts >> 16) & 0xFF) / 255.0f; k.schriftG = ((ts >> 8) & 0xFF) / 255.0f; k.schriftB = (ts & 0xFF) / 255.0f; k.schriftA = mZweiMass;   // a: Maßstab der Ringe von "zweifarbig" (1 = 200 % Skalierung)
		k.grundR = ((tg >> 16) & 0xFF) / 255.0f; k.grundG = ((tg >> 8) & 0xFF) / 255.0f; k.grundB = (tg & 0xFF) / 255.0f; k.grundA = (mTestZweiAlt || mQsZweiAlt) ? 2.0f : (mTestZweiV1 ? 3.0f : 1.0f);   // a > 1,5: alte Regel für "zweifarbig" (nur Gegenprobe)
		// Fokus-Rahmen: Desktop -> Quellbild des aktuellen Bildschirms -> Ausgabe; auf ganze Pixel gerundet (scharfe Kanten).
		bool rahmenZeigen = false; int rahmenArtJetzt = 0;
		{
			RECT r; uint32_t fc; float dicke; int rart;
			{ std::lock_guard<std::mutex> g(gRahmenSperre); r = gRahmenRect; fc = gRahmenFarbe; dicke = gRahmenDicke; rart = gRahmenArt; }
			dicke = dickeNachDpi(dicke, mBsDpi, gDickenNachDpi.load() != 0);
			k.rahmenArt = float(rart); k.rahmenDeck = RAHMEN_BLOCK_DECKKRAFT; rahmenArtJetzt = rart;
			if (r.right > r.left && r.bottom > r.top) {
				const float l = std::floor((r.left - mBildschirm.left - ox) * z + 0.5f), o = std::floor((r.top - mBildschirm.top - oy) * z + 0.5f);
				const float re = std::floor((r.right - mBildschirm.left - ox) * z + 0.5f), u = std::floor((r.bottom - mBildschirm.top - oy) * z + 0.5f);
				const float d = std::fmax(1.0f, std::floor(dicke + 0.5f));
				// Nur zeichnen, wenn der Rahmen (mit Dicke) ins Bild reicht.
				rahmenZeigen = re + d > 0 && u + d > 0 && l - d < float(mAusB) && o - d < float(mAusH) && re > l && u > o;
				k.rahmenL = l; k.rahmenO = o; k.rahmenR = re; k.rahmenU = u;
				k.rahmenFR = ((fc >> 16) & 0xFF) / 255.0f; k.rahmenFG = ((fc >> 8) & 0xFF) / 255.0f; k.rahmenFB = (fc & 0xFF) / 255.0f; k.rahmenDicke = d;
			}
		}
		k.textWissenAn = wissenAn ? 1.0f : 0.0f; k.zweiLinieAus = mTestLinieAus ? 1.0f : 0.0f; k.zweiWeichAus = mTestWeichAus ? 1.0f : 0.0f;
		etappeAFuellen(k, ox, oy, z, maus);
		etappeBFuellen(k);
		D3D11_MAPPED_SUBRESOURCE ms;
		mLetzteK = k;
		if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &k, sizeof(k)); mKontext->Unmap(mKonstanten, 0); }

		if (glaettung == 3 && weg == 0) kantenscharfVorstufe();
		if (filter == 4) fotoVorstufe();   // Etappe A: smarte Invertierung

		// Kachelweg (kachelspeicher.inc): Kacheln nachrechnen, zusammensetzen, Fehlendes billig. Geht er nicht, zeichnet der direkte Weg.
		bool gezeichnet = false;
		if (weg == 2) {
			// 11.12.2026 (Befund "Schrift springt mit Versatz"): das billige Bild (bikubisch, bis die Kachel scharf gerechnet ist) behielt die ClearType-Farbsäume
			// (feste Fassung ohne "Säume entfernen") - die Schrift erschien erst bunt gesäumt und sprang dann in die entfärbte scharfe Form; die Säume verschieben
			// den Farbschwerpunkt um ein Drittel Pixel, das sah aus wie ein Versatz. Jetzt mit Säume entfernen, wenn die feste Fassung dafür da ist (sonst wie bisher).
			ID3D11PixelShader* billigPs = (k.entfaerben && !mTestBilligSaeume && !mEinfach && mPsSpez[spezCode(2, filter, 1)]) ? mPsSpez[spezCode(2, filter, 1)] : lupeShader(2, filter, 0);
			gezeichnet = kachelweg(k, lupeShader(glaettung, filter, k.entfaerben), billigPs, ox, oy, z, filter, glaettung, maus, wissenAn);
			if (!gezeichnet && glaettung == 3) { gebietPlanen(ox, oy, z); k.regOx = mRegX; k.regOy = mRegY; k.regGx = std::max(mKlarB, 1); k.regGy = std::max(mKlarH, 1); mLetzteK = k; konstantenSchreiben(k); kantenscharfVorstufe(); }
		}
		if (!gezeichnet) {
			mKachelnOffen = false;
			mTaktJetzt.weg = 0;
			vollbildZustand(mZiel, float(mAusB), float(mAusH));
			mKontext->PSSetShader(lupeShader(glaettung, filter, k.entfaerben), nullptr, 0);
			lupeEingabenBinden(glaettung, wissenAn);
			mKontext->Draw(3, 0);
			lupeEingabenLoesen(glaettung, wissenAn);
		}

		// GPU-Messung VOR dem Direct2D-Teil beenden: Zeitstempel über Direct2D-Zeichnungen enthalten Wartezeit (gemessen ~16 ms je Bild bei unveränderter
		// GPU-Auslastung von ~29 %, Notepad 4K) - der Leistungswächter schaltete deshalb grundlos herunter. Die Zeichenzeit des Prozessors zählt weiter ganz.
		if (mGpuMisst) { gpuEnde(); mGpuMisst = false; }
		textNeuDurchgang(ox, oy, z, filter, ausnahmenJetzt);   // Text neu zeichnen (textneu.inc): nach Vergrößerung + Filter, vor dem Fokus-Rahmen

		if (rahmenZeigen) { // über dem Bild, unter Zeiger und Lesezeile; ohne Mischen, nicht vom Filter berührt
			mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
			mKontext->VSSetShader(mVsRahmen, nullptr, 0);
			mKontext->PSSetShader(mPsRahmen, nullptr, 0);
			if (rahmenArtJetzt == 1) mKontext->OMSetBlendState(mMischen, nullptr, 0xFFFFFFFF);   // Block: halbdurchsichtig
			mKontext->Draw(4, 0);
			if (rahmenArtJetzt == 1) mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
		}

		if (mMarkeZeigen && mPsMarke) ueberlagerung(mPsMarke); // Etappe A: Schreibmarke, über Bild und Fokus-Rahmen, unter dem Zeiger
		if (mWortZeigen && mPsWort) ueberlagerung(mPsWort);    // Wort-Marke (Mitlesen): wie die Schreibmarke über dem Bild, unter dem Zeiger
		einfrierDurchgang(filter, glaettung);                  // Einfrieransichten: Kästen mit Rahmen und Nummer, über Marke und Wort-Marke, unter Zeiger-Lokator und Zeiger
		if (mZlokZeigen && mPsZLok) zlokDurchgang();           // dauerhafter Zeiger-Lokator: um die Zeigerspitze, unter dem eigenen Zeiger

		if (zg > 0 && mZeigerSicht && zeigerZeigen) {
			const bool invertiert = gZeigerFuellung.load() == ZEIGER_INVERTIERT;
			if (invertiert) { mKontext->OMSetRenderTargets(0, nullptr, nullptr); grundKopieren(); mKontext->OMSetRenderTargets(1, &mZiel, nullptr); mKontext->PSSetShaderResources(15, 1, &mZlGrundSicht); }
			mKontext->OMSetBlendState(mMischen, nullptr, 0xFFFFFFFF);
			mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);   // 4 Ecken als Streifen (sonst nur, wenn der Fokus-Rahmen davor lief - ohne ihn fehlte die halbe Zeigerfläche)
			mKontext->VSSetShader(mVsZeiger, nullptr, 0);
			mKontext->PSSetShader(mPsZeiger, nullptr, 0);
			mKontext->PSSetShaderResources(1, 1, &mZeigerSicht);
			mKontext->Draw(4, 0);
			if (invertiert) { ID3D11ShaderResourceView* kein = nullptr; mKontext->PSSetShaderResources(15, 1, &kein); }
			}
			lesezeileZeichnen();
		hinweisZeichnen();                                     // Hinweis-Plakette der Lupen-Schicht (Direct2D wie die Lesezeile), unter dem Finder
		if (mRahmenBZeigen && mPsRahmenB) ueberlagerung(mPsRahmenB); // Etappe B: Rahmen um Linse/Zeile, Übersichts-Rahmen (über der Lesezeile, unter dem Finder)
		if (mFinderP >= 0.0f && mPsFinder) ueberlagerung(mPsFinder); // Etappe A: Zeiger-Finder, über allem
	}

	// ---------- Etappe A: Konstanten und Überlagerungen ----------
	// Füllt die neuen Konstanten (Farbanpassung, Tönung, Zeigerfarbe, Schreibmarke, Zeiger-Finder) aus den Setzern.
	void etappeAFuellen(Konstanten& k, float ox, float oy, float z, POINT maus) {
		const float h = gFaHelligkeit.load(), kon = gFaKontrast.load(), sat = gFaSaettigung.load();
		k.faH = h; k.faK = kon; k.faS = sat;
		k.faAktiv = (mTestFarbeErzwingen || !farbanpassungNeutral(h, kon, sat)) ? 1.0f : 0.0f;
		{
			const uint32_t tc = gToenFarbe.load(); float st = gToenStaerke.load();
			float r = ((tc >> 16) & 0xFF) / 255.0f, g = ((tc >> 8) & 0xFF) / 255.0f, b = (tc & 0xFF) / 255.0f;
			const float m = std::fmax(r, std::fmax(g, b));
			if (m <= 0.0f) st = 0.0f; else { r /= m; g /= m; b /= m; }
			k.toenR = r; k.toenG = g; k.toenB = b; k.toenSt = st;
		}
		{
			const uint32_t f = gZeigerFuellung.load(), rd = gZeigerRand.load();
			const uint32_t fc = f == 0xFFFFFFFFu ? 0xFFFFFFu : (f & 0xFFFFFF), rc = rd == 0xFFFFFFFFu ? 0x000000u : (rd & 0xFFFFFF);
			k.zfR = ((fc >> 16) & 0xFF) / 255.0f; k.zfG = ((fc >> 8) & 0xFF) / 255.0f; k.zfB = (fc & 0xFF) / 255.0f;
			k.zrR = ((rc >> 16) & 0xFF) / 255.0f; k.zrG = ((rc >> 8) & 0xFF) / 255.0f; k.zrB = (rc & 0xFF) / 255.0f;
			k.zfAktiv = f == ZEIGER_INVERTIERT ? 2.0f : (f != 0xFFFFFFFFu || rd != 0xFFFFFFFFu) ? 1.0f : 0.0f;
		}
		mMarkeZeigen = false;
		{
			RECT r; int art; uint32_t fc; float d;
			{ std::lock_guard<std::mutex> g(gMarkeSperre); r = gMarkeRect; art = gMarkeArt; fc = gMarkeFarbe; d = gMarkeDicke; }
			d = dickeNachDpi(d, mBsDpi, gDickenNachDpi.load() != 0);
			const MarkeLage m = markeLage(r, mBildschirm, ox, oy, z, float(mAusB), float(mAusH), art, d);
			mMarkeZeigen = m.zeigen;
			k.markeL = m.l; k.markeO = m.o; k.markeR = m.r; k.markeU = m.u;
			k.markeFR = ((fc >> 16) & 0xFF) / 255.0f; k.markeFG = ((fc >> 8) & 0xFF) / 255.0f; k.markeFB = (fc & 0xFF) / 255.0f;
			k.markeDicke = std::fmax(1.0f, std::floor(d + 0.5f)); k.markeArt = float(art);
		}
		mWortZeigen = false;
		{
			RECT r; int art; uint32_t fc; int dk;
			{ std::lock_guard<std::mutex> g(gWortSperre); r = gWortRect; art = gWortArt; fc = gWortFarbe; dk = gWortDeckkraft; }
			const WortLage w = wortLage(r, mBildschirm, ox, oy, z, float(mAusB), float(mAusH), art);
			mWortZeigen = w.zeigen && dk > 0;
			k.wortL = w.l; k.wortO = w.o; k.wortR = w.r; k.wortU = w.u;
			k.wortFR = ((fc >> 16) & 0xFF) / 255.0f; k.wortFG = ((fc >> 8) & 0xFF) / 255.0f; k.wortFB = (fc & 0xFF) / 255.0f;
			k.wortDeckkraft = float(dk) / 100.0f; k.wortArt = float(art); k.wortDicke = WORT_DICKE;
		}
		{
			const int art = gZlArt.load(); const uint32_t fc = gZlFarbe.load();
			mZlokZeigen = art >= 1 && art <= 3 && mZlokSicht > 0.0f;
			k.zlArt = float(art); k.zlGroesse = float(gZlGroesse.load()); k.zlPad = mTestZLokAlt ? 1.0f : 0.0f;
			k.zlDeckkraft = float(gZlDeckkraft.load()) / 100.0f * mZlokSicht;
			k.zlR = ((fc >> 16) & 0xFF) / 255.0f; k.zlG = ((fc >> 8) & 0xFF) / 255.0f; k.zlB = (fc & 0xFF) / 255.0f;
			k.zlMx = (maus.x - ox) * z; k.zlMy = (maus.y - oy) * z;
			k.zlPad3 = mTestSynchron ? 1.0f : zlSkala(z, gZeigerGroesse.load(), mBsDpi);   // Größenfaktor (zlokM.z im Shader)
		}
		k.finderP = mFinderP;
		k.finderMx = (maus.x - ox) * z; k.finderMy = (maus.y - oy) * z;
		k.finderRaussen = 0.4f * float(std::min(mAusB, mAusH)); k.finderRinnen = 20.0f; k.finderPad1 = mTestSmartAlt; k.finderPad2 = mTestFinderAlt;
	}

	// ---------- Etappe B: Konstanten für den Rahmen um Linse/Zeile und den Übersichts-Rahmen ----------
	// Farbe wie der Fokus-Rahmen (Standard Magenta). Linse/Zeile: 2 Ausgabe-Pixel innen am Rand; Übersicht: 3 Pixel innen am Rand des Ausschnitts.
	void etappeBFuellen(Konstanten& k) {
		uint32_t fc; { std::lock_guard<std::mutex> g(gRahmenSperre); fc = gRahmenFarbe; }
		const float r = ((fc >> 16) & 0xFF) / 255.0f, g = ((fc >> 8) & 0xFF) / 255.0f, b = (fc & 0xFF) / 255.0f;
		k.linseD = mLinsenRahmen ? 2.0f : 0.0f; k.linseR = r; k.linseG = g; k.linseB = b;
		k.uebL = mUebL; k.uebO = mUebO; k.uebR = mUebR; k.uebU = mUebU;
		k.uebD = mUebAktiv ? 3.0f : 0.0f; k.uebFR = r; k.uebFG = g; k.uebFB = b;
		mRahmenBZeigen = mLinsenRahmen || mUebAktiv;
	}

	// ---------- Einfrieransichten ----------
	// Jeder Kasten zeigt einen Bildschirmbereich (Quelle) mit eigenem Zoom an einem festen Ort der Ausgabe. Gezeichnet wird mit DEMSELBEN Shader wie die Lupe (psLupe), nur mit
	// anderem Viewport (Inhalt des Kastens) und anderem Ursprung/Zoom: derselbe Filter, dieselbe Glättung (kantenscharf nicht - dessen Vorstufen decken nur das Gebiet der
	// Hauptansicht ab -, dort zeichnet der Kasten bikubisch), dieselbe Farbanpassung. live = die Quelle der laufenden Erfassung, Standbild = eine Kopie der Quelle vom Zeitpunkt
	// des Einfrierens (eigene Textur; smarte Invertierung wird dort zur einfachen Invertierung, weil ihre Masken zum ganzen Bildschirm gehören). Danach der Rahmen, die dunkle
	// Füllung neben dem Inhalt und die Nummer (psEinfrier).
	struct EinfrierPlatz { ID3D11Texture2D* tex = nullptr; ID3D11ShaderResourceView* sicht = nullptr; int b = 0, h = 0; uint32_t version = 0; bool gueltig = false; };
	EinfrierPlatz mEinfPlatz[EINF_MAX];
	void einfrierFreigeben() { for (auto& p : mEinfPlatz) { freigeben(p.sicht); freigeben(p.tex); p = EinfrierPlatz{}; } }
	void einfrierPlatzLeeren(int i) { freigeben(mEinfPlatz[i].sicht); freigeben(mEinfPlatz[i].tex); mEinfPlatz[i] = EinfrierPlatz{}; }
	void einfrierAufnehmen(int i, const RECT& q, uint32_t version) {
		einfrierPlatzLeeren(i);
		EinfrierPlatz& p = mEinfPlatz[i];
		if (!mKopie || q.right <= q.left || q.bottom <= q.top) return;
		D3D11_TEXTURE2D_DESC td{}; td.Width = UINT(q.right - q.left); td.Height = UINT(q.bottom - q.top); td.MipLevels = 0; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1;
		td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
		if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &p.tex)) || FAILED(mGeraet->CreateShaderResourceView(p.tex, nullptr, &p.sicht))) { einfrierPlatzLeeren(i); return; }
		const D3D11_BOX bx{ UINT(q.left), UINT(q.top), 0, UINT(q.right), UINT(q.bottom), 1 };
		mKontext->CopySubresourceRegion(p.tex, 0, 0, 0, 0, mKopie, 0, &bx);
		mKontext->GenerateMips(p.sicht);
		p.b = int(td.Width); p.h = int(td.Height); p.version = version; p.gueltig = true;
	}
	// Sind live gezeigte Einfrieransichten von den ungezeichneten Änderungen der Erfassung betroffen? (Leerlauf: sonst wird nicht neu gezeichnet)
	bool einfrierLiveAenderung() {
		EinfrierEintrag e[EINF_MAX]; int dicke;
		{ std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < EINF_MAX; i++) e[i] = gEinfrier[i]; dicke = gEinfrierDicke; }
		RECT qs[EINF_MAX]; int n = 0;
		for (int i = 0; i < EINF_MAX; i++) {
			if (!e[i].an || e[i].standbild) continue;
			const EinfrierLage l = einfrierLage(1, e[i].quelle, e[i].ziel, mBildschirm, mBreite, mHoehe, mAusB, mAusH, dicke);
			if (l.zeigen) qs[n++] = l.quelle;
		}
		return aenderungInRechtecken(mUngezeichnet, mUngezeichnetAlles, qs, n, 8);
	}
	void einfrierDurchgang(int filter, int glaettung) {
		EinfrierEintrag e[EINF_MAX]; uint32_t farbe; int dicke; bool irgendeiner = false;
		{ std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < EINF_MAX; i++) { e[i] = gEinfrier[i]; irgendeiner |= e[i].an != 0; } farbe = gEinfrierFarbe; dicke = gEinfrierDicke; }
		EinfrierGezeigt gez[EINF_MAX];
		if (!irgendeiner || !mPsEinf || !mPsLupe || !mVsVoll || !mKopieSicht) {
			if (!irgendeiner) for (int i = 0; i < EINF_MAX; i++) if (mEinfPlatz[i].gueltig) einfrierPlatzLeeren(i);
			std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < EINF_MAX; i++) gEinfrierGezeigt[i] = EinfrierGezeigt{};
			return;
		}
		const float dpi = float(mBsDpi > 0 ? mBsDpi : 96) / 96.0f;
		const int skala = mTestSynchron ? 3 : std::max(2, std::min(8, int(dpi * 3.0f + 0.5f)));
		const int glBox = glaettung == 3 ? 2 : glaettung;   // kantenscharf: nur bikubisch (siehe oben)
		const float fr = ((farbe >> 16) & 0xFF) / 255.0f, fg = ((farbe >> 8) & 0xFF) / 255.0f, fb = (farbe & 0xFF) / 255.0f;
		D3D11_MAPPED_SUBRESOURCE ms;
		auto konstanten = [&](const Konstanten& k) { if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &k, sizeof(k)); mKontext->Unmap(mKonstanten, 0); } };
		auto grundZustand = [&](const D3D11_VIEWPORT& vp) {
			mKontext->RSSetViewports(1, &vp);
			mKontext->OMSetRenderTargets(1, &mZiel, nullptr);
			mKontext->IASetInputLayout(nullptr);
			mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
			mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
			ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
			mKontext->PSSetSamplers(0, 2, sampler);
			mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
			mKontext->VSSetShader(mVsVoll, nullptr, 0);
		};
		bool gezeichnet = false;
		for (int i = 0; i < EINF_MAX; i++) {
			if (!e[i].an) { if (mEinfPlatz[i].gueltig) einfrierPlatzLeeren(i); continue; }
			EinfrierLage lage; Konstanten k = mLetzteK; ID3D11ShaderResourceView* quelleSicht = mKopieSicht;
			int boxFilter = filter; float uX, uY;
			if (e[i].standbild) {
				EinfrierPlatz& p = mEinfPlatz[i];
				if (!p.gueltig || p.version != e[i].standVersion) {   // neu aufnehmen: Quelle jetzt aus der Erfassung
					const EinfrierLage live = einfrierLage(1, e[i].quelle, e[i].ziel, mBildschirm, mBreite, mHoehe, mAusB, mAusH, dicke);
					if (live.zeigen) einfrierAufnehmen(i, live.quelle, e[i].standVersion);
				}
				if (!p.gueltig) continue;
				lage = einfrierLage(1, RECT{ 0, 0, p.b, p.h }, e[i].ziel, RECT{ 0, 0, 0, 0 }, p.b, p.h, mAusB, mAusH, dicke, e[i].zeilen, e[i].ueberl);
				if (!lage.zeigen) continue;
				quelleSicht = p.sicht; k.quellB = float(p.b); k.quellH = float(p.h); k.ausnAnzahl = 0;
				if (boxFilter == 4) boxFilter = 1;   // smarte Invertierung braucht die Masken des ganzen Bildschirms
				uX = -float(lage.cl) / lage.zoom; uY = -float(lage.co) / lage.zoom;
			} else {
				if (mEinfPlatz[i].gueltig) einfrierPlatzLeeren(i);
				lage = einfrierLage(1, e[i].quelle, e[i].ziel, mBildschirm, mBreite, mHoehe, mAusB, mAusH, dicke, e[i].zeilen, e[i].ueberl);
				if (!lage.zeigen) continue;
				uX = float(lage.quelle.left) - float(lage.cl) / lage.zoom; uY = float(lage.quelle.top) - float(lage.co) / lage.zoom;
			}
			// 1. Inhalt: psLupe im Rechteck des Inhalts (SV_Position gilt im Ziel, darum rechnet der Ursprung den Versatz des Rechtecks mit ein)
			// Mit Zeilenumbruch ein Durchgang je Stück: Stück s beginnt bei Quell-x + s * Stückbreite und steht im s-ten Band (Höhe bandH, Abstand trenn).
			k.zoom = lage.zoom; k.filter = boxFilter; k.glaettung = glBox;
			for (int s = 0; s < lage.zeilen; s++) {
				const int bandOben = lage.co + s * (lage.bandH + lage.trenn), bandHoehe = lage.zeilen > 1 ? lage.bandH : lage.cu - lage.co;
				k.ursprungX = uX + float(s) * lage.schritt;
				k.ursprungY = uY - float(bandOben - lage.co) / lage.zoom;
				konstanten(k);
				grundZustand(D3D11_VIEWPORT{ float(lage.cl), float(bandOben), float(lage.cr - lage.cl), float(bandHoehe), 0, 1 });
				mKontext->PSSetShader(lupeShader(glBox, boxFilter, k.entfaerben), nullptr, 0);
				mKontext->PSSetShaderResources(0, 1, &quelleSicht);
				if (boxFilter == 4) {
					ID3D11ShaderResourceView* fz = (!mTestKeinFuellen && mFotoF.s) ? mFotoF.s : nullptr;
					mKontext->PSSetShaderResources(10, 1, &mFotoT[3].s); mKontext->PSSetShaderResources(11, 1, &mFotoT[0].s); mKontext->PSSetShaderResources(13, 1, &fz);
				}
				mKontext->Draw(3, 0);
			}
			// 2. Rahmen, Füllung, Nummer
			const int d = std::max(0, dicke), iw = lage.kr - lage.kl - 2 * d, ih = lage.ku - lage.ko - 2 * d;
			k.einfKl = float(lage.kl); k.einfKo = float(lage.ko); k.einfKr = float(lage.kr); k.einfKu = float(lage.ku);
			k.einfCl = float(lage.cl); k.einfCo = float(lage.co); k.einfCr = float(lage.cr); k.einfCu = float(lage.cu);
			k.einfFR = fr; k.einfFG = fg; k.einfFB = fb; k.einfDicke = float(d);
			k.einfZeilen = float(lage.zeilen); k.einfTrenn = float(lage.trenn);
			k.einfUeberl = float(lage.ueberlPx); k.einfUeberlDicke = float(std::max(1, std::min(lage.trenn, lage.ueberlPx / 2)));
			k.einfNr = float(i + 1); k.einfSkala = (!e[i].ohneNummer && iw >= 10 * skala && ih >= 14 * skala) ? float(skala) : 0.0f;
			konstanten(k);
			grundZustand(D3D11_VIEWPORT{ float(lage.kl), float(lage.ko), float(lage.kr - lage.kl), float(lage.ku - lage.ko), 0, 1 });
			mKontext->PSSetShader(mPsEinf, nullptr, 0);
			mKontext->Draw(3, 0);
			gezeichnet = true;
			gez[i].gezeigt = true; gez[i].kasten[0] = lage.kl; gez[i].kasten[1] = lage.ko; gez[i].kasten[2] = lage.kr; gez[i].kasten[3] = lage.ku; gez[i].zoom = lage.zoom;
		}
		if (gezeichnet) {   // alles zurück, wie die folgenden Durchgänge es erwarten
			konstanten(mLetzteK);
			mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
			D3D11_VIEWPORT vp{ 0, 0, float(mAusB), float(mAusH), 0, 1 };
			mKontext->RSSetViewports(1, &vp);
		}
		std::lock_guard<std::mutex> g(gEinfrierSperre); for (int i = 0; i < EINF_MAX; i++) gEinfrierGezeigt[i] = gez[i];
	}

	void fotoFreigeben() {
		for (auto& f : mFotoT) { freigeben(f.z); freigeben(f.s); freigeben(f.t); }
		freigeben(mFotoF.s); freigeben(mFotoF.t);
		for (auto& pl : mFuellRing) { freigeben(pl.m2); freigeben(pl.m0); pl.offen = false; }
		mFuellOffen = 0; mFuellStandQ = ~0ull; mFuellF.clear(); mFuellNachholen = false;
		mFotoGueltig = false; mFotoB = mFotoH = 0; mFotoVersion++;
	}

	// Löcherfüllen (Schritt 2b): Fotos sind auf dem Bildschirm fast immer achsparallele Rechtecke. Innerhalb eines Fotos gibt es aber große glatte Stellen
	// (Unschärfe, Verläufe, Himmel), die die rohe Maske für "ruhig" hält - sie würden fleckig invertiert. Darum wertet die CPU die Foto-Maske (1/4 Auflösung,
	// klein) aus: zusammenhängende Foto-Bereiche (8er-Nachbarschaft) werden gesucht, Bereiche mit überschneidenden Umriss-Rechtecken zu einem Foto vereinigt,
	// und ist der Bereich groß genug (Breite und Höhe je mindestens SM_FUELL_MIN Blöcke = 28 Quellpixel) und dicht genug (SM_FUELL_DICHTE bis SM_FUELL_MAXDICHTE
	// Prozent des Umriss-Rechtecks sind Foto), kommt das ganze Rechteck in die Füllmaske (mFotoF, t13). Im Rechteck werden schmale einfarbige Lücken
	// zwischen dicht nebeneinander liegenden Fotos (Banner mit Kacheln) im Shader weiter invertiert (smartSchmaleLuecke). Die Kante bleibt pixelgenau an der echten Bildkante, weil die Randlogik unverändert weiterläuft.
	// ASYNCHRON (Lupe): Die Masken werden nur in einen Ring von Lese-Kopien kopiert (ohne Warten). Ist eine Kopie fertig (Map mit DO_NOT_WAIT) und die letzte
	// Auswertung mindestens 100 ms her, rechnet die CPU, lädt die neue Füllmaske hoch, und die Vorstufe läuft einmal neu. Bis dahin (1-2 Bilder, bei ständig
	// wechselndem Bild höchstens alle 100 ms) wird mit der zuletzt gefüllten Maske gezeichnet. Der Selbsttest wartet stattdessen (mTestSynchron).
	void fuellLoeschen() {   // alles zurück auf "noch nichts ausgewertet" (Selbsttest)
		if (mFotoF.t) { std::vector<uint8_t> nullen(size_t(mFotoB) * mFotoH * 4, 0); mKontext->UpdateSubresource(mFotoF.t, 0, nullptr, nullen.data(), UINT(mFotoB) * 4, 0); }
		for (auto& pl : mFuellRing) pl.offen = false;
		mFuellOffen = 0; mFuellStandQ = ~0ull; mFuellF.clear(); mFuellLetzte = 0; mFuellEingereiht = 0; mFuellNachholen = false; mFotoGueltig = false; mFotoVersion++;
	}
	void fuellEinreihen() {
		int platz = -1;
		for (int i = 0; i < 3; i++) if (!mFuellRing[i].offen) { platz = i; break; }
		if (platz < 0) { platz = 0; for (int i = 1; i < 3; i++) if (mFuellRing[i].folge < mFuellRing[platz].folge) platz = i; }
		FuellPlatz& pl = mFuellRing[platz];
		if (!pl.m2 || !pl.m0) {
			freigeben(pl.m2); freigeben(pl.m0);
			D3D11_TEXTURE2D_DESC td{}; mFotoT[2].t->GetDesc(&td);
			td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
			if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &pl.m2)) || FAILED(mGeraet->CreateTexture2D(&td, nullptr, &pl.m0))) { freigeben(pl.m2); freigeben(pl.m0); return; }
		}
		if (!pl.offen) mFuellOffen++;
		mKontext->CopyResource(pl.m2, mFotoT[2].t);
		mKontext->CopyResource(pl.m0, mFotoT[0].t);
		pl.folge = ++mFuellFolge; pl.offen = true;
	}

	// Rechnet aus Maske (m2, Alpha 0/255) und roher Maske (m0, rgb = häufigste Farbe, a = fotoartig) die Füllmaske F (RGBA8 je Block).
	void fuellRechnen(const uint8_t* m2, UINT p2, const uint8_t* m0, UINT p0, int bw, int bh, std::vector<uint8_t>& F) {
		const size_t n = size_t(bw) * bh;
		F.assign(n * 4, 0);
		mFuellRechtecke = 0; mFuellInfo.clear();
		std::vector<uint8_t> foto(n, 0), verlauf(n, 0); size_t summe = 0;
		for (int y = 0; y < bh; y++) {
			const uint8_t* z = m2 + size_t(y) * p2; uint8_t* o = &foto[size_t(y) * bw];
			const uint8_t* r = m0 + size_t(y) * p0; uint8_t* v = &verlauf[size_t(y) * bw];
			for (int x = 0; x < bw; x++) {
				o[x] = z[x * 4 + 3] >= 128 ? 1 : 0; summe += o[x];
				// weicher Verlauf (roh a genau SM_VERLAUF_A = 0,4 = 102): gehört zu einem Foto, wenn er mit ihm zusammenhängt (Hintergrund des Fotos).
				// Nicht "halb fotoartig" allgemein - solche Blöcke liegen am Rand jedes Fotos und ließen das Rechteck in die Seite wachsen.
				v[x] = (!o[x] && !mTestVerlaufAus && std::abs(int(r[x * 4 + 3]) - 102) <= 1) ? 1 : 0;
			}
		}
		if (!summe) return;
		struct Bereich { int xa, ya, xe, ye; size_t anzahl; };
		std::vector<Bereich> bereiche;
		// Zwischen einem Foto und seinem weichen Hintergrund liegt ein schmaler Ring, der weder Foto noch Verlauf ist (dort sieht die Vorstufe Kante + Fläche).
		// Darum darf das Wachsen bis SM_FUELL_SPRUNG Blöcke um echte Foto-Blöcke herum durch alles hindurch; das Rechteck vergrößern aber nur Foto- und Verlaufsblöcke.
		std::vector<uint8_t> nah(n, 0);
		if (!mTestVerlaufAus) {
			std::vector<uint8_t> zw(n, 0);
			for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) if (foto[size_t(y) * bw + x])
				for (int k = std::max(0, x - SM_FUELL_SPRUNG); k <= std::min(bw - 1, x + SM_FUELL_SPRUNG); k++) zw[size_t(y) * bw + k] = 1;
			for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) if (zw[size_t(y) * bw + x])
				for (int k = std::max(0, y - SM_FUELL_SPRUNG); k <= std::min(bh - 1, y + SM_FUELL_SPRUNG); k++) nah[size_t(k) * bw + x] = 1;
		}
		{
			std::vector<uint8_t> besucht(n, 0); std::vector<int> stapel;
			for (int y0 = 0; y0 < bh; y0++) for (int x0 = 0; x0 < bw; x0++) {
				const size_t i0 = size_t(y0) * bw + x0;
				if (!foto[i0] || besucht[i0]) continue;
				Bereich br{ x0, y0, x0, y0, 0 };
				besucht[i0] = 1; stapel.push_back(int(i0));
				while (!stapel.empty()) {
					const int i = stapel.back(); stapel.pop_back();
					const int x = i % bw, y = i / bw;
					if (foto[size_t(i)] || verlauf[size_t(i)]) {   // nur echte Foto- und Verlaufsblöcke zählen und bestimmen das Rechteck
						br.anzahl++;
						br.xa = std::min(br.xa, x); br.xe = std::max(br.xe, x); br.ya = std::min(br.ya, y); br.ye = std::max(br.ye, y);
					}
					for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
						const int xx = x + dx, yy = y + dy;
						if (xx < 0 || yy < 0 || xx >= bw || yy >= bh) continue;
						const size_t j = size_t(yy) * bw + xx;
						if ((foto[j] || verlauf[j] || nah[j]) && !besucht[j]) { besucht[j] = 1; stapel.push_back(int(j)); }   // durch Verläufe (und den Ring ums Foto) hindurch wachsen
					}
				}
				bereiche.push_back(br);
			}
		}
		// Bereiche, deren Umriss-Rechtecke sich überschneiden (ein Foto mit Rahmen, Lupe, Stempel darin ...), gehören zu EINEM Foto: Umriss vereinigen.
		if (bereiche.size() > 2048) { // Notbremse bei Rauschen: nur die größten behalten
			std::sort(bereiche.begin(), bereiche.end(), [](const Bereich& a, const Bereich& b) { return a.anzahl > b.anzahl; });
			bereiche.resize(2048);
		}
		for (bool weiter = true; weiter; ) {
			weiter = false;
			for (size_t i = 0; i < bereiche.size(); i++) for (size_t j = i + 1; j < bereiche.size(); ) {
				Bereich& a = bereiche[i]; const Bereich& b = bereiche[j];
				if (a.xa <= b.xe && b.xa <= a.xe && a.ya <= b.ye && b.ya <= a.ye) {
					a.xa = std::min(a.xa, b.xa); a.xe = std::max(a.xe, b.xe); a.ya = std::min(a.ya, b.ya); a.ye = std::max(a.ye, b.ye); a.anzahl += b.anzahl;
					bereiche.erase(bereiche.begin() + j); weiter = true;
				} else j++;
			}
		}
		// Rand eines Fotos mit weichem Hintergrund: die äußersten Blöcke (ihr Messfenster reicht schon über die Fotokante) sind weder Foto noch Verlauf.
		// Das Rechteck wächst darum nach außen, solange die häufigste Farbe der nächsten Blockreihe stetig an die bisherige anschließt (je Kanal höchstens
		// 13 Stufen Unterschied, 70 % der Reihe, und nicht schon die Farbe der Seite daneben) - höchstens 5 Reihen über die letzte Verlaufs-Reihe hinaus, dann 1 Block Sicherheit. Die pixelgenaue Kante
		// macht danach die Randlogik (Hintergrundfarbe der Blöcke außerhalb).
		auto aehnlich = [&](int x1, int y1, int x2, int y2) {
			const uint8_t* a = m0 + size_t(y1) * p0 + size_t(x1) * 4; const uint8_t* b = m0 + size_t(y2) * p0 + size_t(x2) * 4;
			for (int k = 0; k < 3; k++) if (std::abs(int(a[k]) - int(b[k])) > 13) return false;
			return true;
		};
		auto istVerlauf = [&](int x, int y) { return verlauf[size_t(y) * bw + x] != 0; };
		for (Bereich& br : bereiche) {
			size_t verlaufAnzahl = 0;
			for (int y = br.ya; y <= br.ye; y++) for (int x = br.xa; x <= br.xe; x++) verlaufAnzahl += istVerlauf(x, y);
			// nur Fotos mit weichem Hintergrund (mindestens 10 % Verlauf; ein kleiner glatter Schatten im Foto zählt nicht)
			if (mTestVerlaufAus || verlaufAnzahl * 10 < size_t(br.xe - br.xa + 1) * size_t(br.ye - br.ya + 1)) continue;
			for (int seite = 0; seite < 4; seite++) {
				int ohne = 0;
				for (int schritt = 0; schritt < 64 && ohne <= 5; schritt++) {
					const bool waag = seite < 2;   // 0 oben, 1 unten: neue Reihe; 2 links, 3 rechts: neue Spalte
					const int alt = seite == 0 ? br.ya : seite == 1 ? br.ye : seite == 2 ? br.xa : br.xe;
					const int neu = (seite == 0 || seite == 2) ? alt - 1 : alt + 1;
					if (neu < 0 || neu >= (waag ? bh : bw)) break;
					int gut = 0, alle = 0, verl = 0;
					const int von = waag ? br.xa : br.ya, bis = waag ? br.xe : br.ye;
					for (int k = von; k <= bis; k++) {
						alle++;
						// gut: schließt an die bisherige Kante an, ist aber NICHT schon die Farbe der Fläche weiter draußen (8 Blöcke weiter: die Seite neben dem Foto)
						const int fern = std::max(0, std::min((waag ? bh : bw) - 1, neu + ((seite == 0 || seite == 2) ? -8 : 8)));
						const bool anschluss = waag ? aehnlich(k, neu, k, alt) : aehnlich(neu, k, alt, k);
						const bool draussen = fern != neu && (waag ? aehnlich(k, neu, k, fern) : aehnlich(neu, k, fern, k));
						if (anschluss && !draussen) gut++;
						if (waag ? istVerlauf(k, neu) : istVerlauf(neu, k)) verl++;
					}
					if (gut * 10 < alle * 7) break;
					ohne = verl * 10 >= alle * 3 ? 0 : ohne + 1;
					if (seite == 0) br.ya = neu; else if (seite == 1) br.ye = neu; else if (seite == 2) br.xa = neu; else br.xe = neu;
				}
				if (seite == 0) br.ya = std::max(0, br.ya - 1); else if (seite == 1) br.ye = std::min(bh - 1, br.ye + 1);
				else if (seite == 2) br.xa = std::max(0, br.xa - 1); else br.xe = std::min(bw - 1, br.xe + 1);
			}
		}
		// 11.12.2026 (Befund Papierkorb / Bedienfenster): ein kleines Objekt (Symbol, Knopf; Umriss höchstens SM_KLEIN_MAX Blöcke) mit gemischter Maske - Teile
		// "Foto", Teile Fläche - wurde fleckig: ein Teil invertiert, ein Teil in Originalfarben, mit Blocktreppen. Es wird jetzt GANZ entschieden: ist es hell und
		// wenig bunt (SM_KLEIN_HELL/SM_KLEIN_BUNT), wird es ganz invertiert wie die Oberfläche (Füllmaske a = 85: "kein Foto", stärker als die Maske);
		// sonst (kleine Fotos, Vorschaubilder) wie bisher Foto, ab SM_FUELL_MIN Blöcken ganz gefüllt.
		std::vector<char> klein(bereiche.size(), 0);
		for (size_t i = 0; i < bereiche.size(); i++) {
			const Bereich& br = bereiche[i];
			const size_t rb = size_t(br.xe - br.xa + 1), rh = size_t(br.ye - br.ya + 1);
			if (mTestKleinAlt || std::max(rb, rh) > size_t(SM_KLEIN_MAX)) continue;
			// hell = Mittel der häufigsten Blockfarben (Helligkeit 0..255): Symbole und Knöpfe einer hellen Oberfläche sind hell und fast grau,
			// kleine Fotos/Vorschaubilder meist mittel bis dunkel - die bleiben Foto (wie bisher, siehe Füllen unten)
			// nur das Innere (4 Blöcke = 16 Pixel vom Rand weg): das Messfenster der Randblöcke reicht über den Umriss, ihre "häufigste Farbe" ist bei
			// verrauschten Fotos oft die Farbe des Grunds daneben (Selbsttest 11.12.: kleines türkises Foto galt sonst als hell)
			const int ix = std::min(4, (br.xe - br.xa) / 2), iy = std::min(4, (br.ye - br.ya) / 2);
			double hell = 0, bunt = 0; size_t k = 0;
			for (int y = br.ya + iy; y <= br.ye - iy; y++) for (int x = br.xa + ix; x <= br.xe - ix; x++) {
				const uint8_t* c = m0 + size_t(y) * p0 + size_t(x) * 4;
				hell += 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2];
				bunt += std::max(c[0], std::max(c[1], c[2])) - std::min(c[0], std::min(c[1], c[2])); k++;
			}
			hell /= double(std::max<size_t>(k, 1)); bunt /= double(std::max<size_t>(k, 1));
			if (hell < SM_KLEIN_HELL || bunt > SM_KLEIN_BUNT) continue;
			klein[i] = 1;
			char t[120]; snprintf(t, sizeof t, "{klein %d,%d %zux%zu %.0f%% h%.0f b%.0f} ", br.xa, br.ya, rb, rh, 100.0 * double(br.anzahl) / double(rb * rh), hell, bunt); mFuellInfo += t;
		}
		for (size_t i = 0; i < bereiche.size(); i++) {
			const Bereich& br = bereiche[i];
			const size_t rb = size_t(br.xe - br.xa + 1), rh = size_t(br.ye - br.ya + 1);
			if (klein[i]) continue;
			if (!(rb >= SM_FUELL_MIN && rh >= SM_FUELL_MIN && br.anzahl * 100 <= rb * rh * SM_FUELL_MAXDICHTE && br.anzahl * 100 >= rb * rh * SM_FUELL_DICHTE)) continue;
			for (int y = br.ya; y <= br.ye; y++) for (int x = br.xa; x <= br.xe; x++) {
				uint8_t* f = &F[(size_t(y) * bw + x) * 4];
				f[0] = f[1] = f[2] = 0; f[3] = 170;
			}
			mFuellRechtecke++;
			char t[120]; snprintf(t, sizeof t, "[%d,%d %zux%zu %.0f%%] ", br.xa, br.ya, rb, rh, 100.0 * double(br.anzahl) / double(rb * rh)); mFuellInfo += t;
		}
		for (size_t i = 0; i < bereiche.size(); i++) {   // kleine Objekte: Umriss + 1 Block (Randblöcke, deren Messfenster das Objekt noch sah) "kein Foto" - gefüllte Fotos haben Vorrang
			if (!klein[i]) continue;
			const Bereich& br = bereiche[i];
			for (int y = std::max(0, br.ya - 1); y <= std::min(bh - 1, br.ye + 1); y++) for (int x = std::max(0, br.xa - 1); x <= std::min(bw - 1, br.xe + 1); x++) {
				uint8_t* f = &F[(size_t(y) * bw + x) * 4];
				if (f[3] == 0) f[3] = 85;
			}
		}
	}

	// Holt ein fertiges Ergebnis ab. blockieren = true (nur Selbsttest): wartet. Sonst: nichts tun, wenn die Kopie noch nicht fertig ist (DO_NOT_WAIT)
	// oder die letzte Auswertung weniger als 100 ms her ist. Rückgabe true, wenn sich die Füllmaske geändert hat (dann muss die Vorstufe neu laufen).
	bool fuellAbholen(bool blockieren) {
		if (mFuellOffen <= 0 || !mFotoF.t) return false;
		if (!blockieren && GetTickCount64() - mFuellLetzte < 100) return false;
		int best = -1;
		for (int i = 0; i < 3; i++) if (mFuellRing[i].offen && (best < 0 || mFuellRing[i].folge > mFuellRing[best].folge)) best = i;
		if (best < 0) { mFuellOffen = 0; return false; }
		FuellPlatz& pl = mFuellRing[best];
		const UINT fl = blockieren ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT;
		D3D11_MAPPED_SUBRESOURCE a{}, b{};
		HRESULT hr = mKontext->Map(pl.m2, 0, D3D11_MAP_READ, fl, &a);
		if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return false;
		bool ok = SUCCEEDED(hr);
		if (ok) {
			hr = mKontext->Map(pl.m0, 0, D3D11_MAP_READ, fl, &b);
			if (hr == DXGI_ERROR_WAS_STILL_DRAWING) { mKontext->Unmap(pl.m2, 0); return false; }
			if (FAILED(hr)) { mKontext->Unmap(pl.m2, 0); ok = false; }
		}
		bool geaendert = false;
		if (ok) {
			LARGE_INTEGER f, c0, c1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c0);
			std::vector<uint8_t> neu;
			fuellRechnen((const uint8_t*)a.pData, a.RowPitch, (const uint8_t*)b.pData, b.RowPitch, mFotoB, mFotoH, neu);
			mKontext->Unmap(pl.m2, 0); mKontext->Unmap(pl.m0, 0);
			const bool war0 = mFuellF.empty();
			bool alleNull = true; for (size_t i = 3; i < neu.size(); i += 4) if (neu[i]) { alleNull = false; break; }
			if (!(war0 && alleNull) && (war0 || neu != mFuellF)) {
				mKontext->UpdateSubresource(mFotoF.t, 0, nullptr, neu.data(), UINT(mFotoB) * 4, 0);
				mFuellF = std::move(neu); geaendert = true; mFotoVersion++;   // gefüllte Rechtecke reichen weit: ganzer Kachelspeicher
			}
			QueryPerformanceCounter(&c1);
			mFuellAnalyseMs = mFuellMs = 1000.0 * double(c1.QuadPart - c0.QuadPart) / double(f.QuadPart);
		}
		for (auto& q : mFuellRing) if (q.offen && q.folge <= pl.folge) { q.offen = false; mFuellOffen--; }
		mFuellLetzte = GetTickCount64();
		return geaendert;
	}

	// Vorstufe der smarten Invertierung (siehe Shader, SM_BLOCK): "fotoartig" je 4x4-Block roh, dann Schließen/Öffnen und Hintergrundfarbe (RGBA8),
	// nur neu, wenn sich das Bildschirmbild geändert hat. Das Ergebnis liegt danach in t10 (t8 gehört der Schrift-Vorstufe von kantenscharf), die rohe Maske in t11.
	void fotoVorstufe() {
		const int bw = (mBreite + 3) / 4, bh = (mHoehe + 3) / 4;
		ID3D11ShaderResourceView* nix[4] = {};
		mKontext->PSSetShaderResources(10, 4, nix);
		if (mFotoT[0].t && (mFotoB != bw || mFotoH != bh)) fotoFreigeben();
		if (!mFotoT[0].t) {
			D3D11_TEXTURE2D_DESC td{}; td.Width = bw; td.Height = bh; td.MipLevels = 1; td.ArraySize = 1;
			td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
			for (auto& f : mFotoT)
				if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &f.t)) || FAILED(mGeraet->CreateShaderResourceView(f.t, nullptr, &f.s)) ||
					FAILED(mGeraet->CreateRenderTargetView(f.t, nullptr, &f.z))) { fotoFreigeben(); return; }
			{ // Füllmaske (t13), zu Beginn alles 0
				std::vector<uint8_t> nullen(size_t(bw) * bh * 4, 0); D3D11_SUBRESOURCE_DATA sd{ nullen.data(), UINT(bw) * 4, 0 };
				D3D11_TEXTURE2D_DESC fd = td; fd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				if (FAILED(mGeraet->CreateTexture2D(&fd, &sd, &mFotoF.t)) || FAILED(mGeraet->CreateShaderResourceView(mFotoF.t, nullptr, &mFotoF.s))) { fotoFreigeben(); return; }
			}
			mFotoB = bw; mFotoH = bh; mFotoGueltig = false;
		}
		uint64_t inhalte; { std::lock_guard<std::mutex> g(gMesswerteSperre); inhalte = gMesswerte.neueInhalte; }
		// 16.12.2026: Die Füllmaske gehört zu GENAU einem Bildschirminhalt. Asynchron (bis 0.2.28) lag nach Scrollen oder Fensterwechsel 100 ms und länger das
		// Foto-Rechteck des alten Bilds über dem neuen: Text nicht invertiert, Fotos fleckig invertiert, dann sprang es um. Darum wird bei neuem Inhalt auf die
		// kleine Maske gewartet (1/4 Auflösung). Gegenprobe: FREIELUPE_SMART_ALT=1.
		static const bool fuellAsync = GetEnvironmentVariableW(L"FREIELUPE_SMART_ALT", nullptr, 0) > 0;
		const bool fuellWarten = mTestSynchron || !fuellAsync;
		if (!mTestKeinFuellen && !fuellWarten && fuellAbholen(false)) mFotoGueltig = false;   // neue Füllmaske da: Vorstufe einmal neu
		if (mFuellNachholen && GetTickCount64() - mFuellEingereiht >= 100) mFotoGueltig = false;   // zuletzt wurde nicht eingereiht (zu früh): jetzt nachholen
		// Nur zur Messung: FREIELUPE_KS_DAUERLAST=1 rechnet auch diese Vorstufe in jedem Bild neu (Bildschirm ändert sich ständig, z. B. Video).
		static const bool dauerlast = GetEnvironmentVariableW(L"FREIELUPE_KS_DAUERLAST", nullptr, 0) > 0;
		const bool fotoSelten = mQsVorstufeSelten && mFotoGueltig && !dauerlast && zeitMs() - mFotoBerechnetMs < QS_FOTO_MIN_MS;   // Leistungswächter, Stufe 1
		if (fotoSelten && inhalte != mFotoStand) mFotoVerzoegert = true;   // Kacheln an der Änderung wurden schon mit der alten Maske gerechnet
		if (!fotoSelten && (!mFotoGueltig || inhalte != mFotoStand || dauerlast)) {
			mFotoBerechnetMs = zeitMs();
			if (mFotoVerzoegert || dauerlast) { mFotoVersion++; mFotoVerzoegert = false; }
			D3D11_VIEWPORT vp{ 0, 0, float(bw), float(bh), 0, 1 };
			mKontext->RSSetViewports(1, &vp);
			mKontext->IASetInputLayout(nullptr);
			mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
			mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
			ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
			mKontext->PSSetSamplers(0, 2, sampler);
			mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
			mKontext->VSSetShader(mVsVoll, nullptr, 0);
			auto konst = [&](float x, float y, float z, float w) { // srPar (xyzw) = srPush, srLam, srBlur, srEps
				Konstanten kk = mLetzteK; kk.srPush = x; kk.srLam = y; kk.srBlur = z; kk.srEps = w;
				D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &kk, sizeof(kk)); mKontext->Unmap(mKonstanten, 0); }
			};
			// 1. roh: Quelle -> mFotoT[0]
			konst(mTestSmartEps2, mTestVerlaufAus ? 1.0f : 0.0f, mTestKornAus ? 1.0f : 0.0f, mTestKornTeilAus ? 1.0f : 0.0f);   // y: Verlaufs-Erkennung aus, z: Korn-Regel aus (Gegenproben)
			mKontext->OMSetRenderTargets(1, &mFotoT[0].z, nullptr);
			mKontext->PSSetShader(mPsFoto, nullptr, 0);
			mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
			mKontext->Draw(3, 0);
			// 2. Schließen (Erweitern 2, Zusammenziehen 2) und Öffnen (Zusammenziehen 3, Erweitern 3) = Erweitern 2, Zusammenziehen 5, Erweitern 3, je erst x, dann y
			mKontext->PSSetShader(mPsFoto2, nullptr, 0);
			auto nach = [&](int von, int ziel, float dx, float dy, float r, float modus) {
				konst(dx, dy, r, modus);
				mKontext->OMSetRenderTargets(1, &mFotoT[ziel].z, nullptr);
				mKontext->PSSetShaderResources(12, 1, &mFotoT[von].s);
				mKontext->Draw(3, 0);
				ID3D11RenderTargetView* keinZiel = nullptr; mKontext->OMSetRenderTargets(1, &keinZiel, nullptr);
				ID3D11ShaderResourceView* keins = nullptr; mKontext->PSSetShaderResources(12, 1, &keins);
			};
			{ ID3D11RenderTargetView* keinZiel = nullptr; mKontext->OMSetRenderTargets(1, &keinZiel, nullptr); }
			{ ID3D11ShaderResourceView* keins = nullptr; mKontext->PSSetShaderResources(0, 1, &keins); }
			nach(0, 1, 1, 0, 2, 0); nach(1, 2, 0, 1, 2, 0);
			nach(2, 1, 1, 0, 5, 1); nach(1, 2, 0, 1, 5, 1);
			nach(2, 1, 1, 0, 3, 0); nach(1, 2, 0, 1, 3, 0);
			// 2b. Löcher in Foto-Rechtecken füllen (weicher Hintergrund, Verläufe): Masken zur CPU (ohne Warten), Füllmaske der letzten Auswertung anwenden
			if (!mTestKeinFuellen && (mTestSynchron || inhalte != mFuellStandQ || dauerlast || mFuellNachholen)) {
				if (fuellWarten || GetTickCount64() - mFuellEingereiht >= 100) { // alt: höchstens alle 100 ms zur CPU kopieren
					fuellEinreihen(); mFuellStandQ = inhalte; mFuellEingereiht = GetTickCount64(); mFuellNachholen = false;
					if (fuellWarten) fuellAbholen(true);
				} else mFuellNachholen = true;
			}
			{ ID3D11ShaderResourceView* fz = (!mTestKeinFuellen && mFotoF.s) ? mFotoF.s : nullptr; mKontext->PSSetShaderResources(13, 1, &fz); }
			// 3. Hintergrundfarbe am Rand: Eingabe t12 = Maske (2), t11 = roh (0) -> mFotoT[3]
			mKontext->PSSetShaderResources(11, 1, &mFotoT[0].s);
			nach(2, 3, 0, 0, 0, 2);   // Eingabe: Maske (2) mit angewandter Füllmaske (t13)
			ID3D11ShaderResourceView* keins = nullptr; mKontext->PSSetShaderResources(11, 1, &keins); mKontext->PSSetShaderResources(13, 1, &keins);
			{ D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &mLetzteK, sizeof(mLetzteK)); mKontext->Unmap(mKonstanten, 0); } }
			mFotoGueltig = true; mFotoStand = inhalte;
		}
		{ ID3D11RenderTargetView* keinZiel = nullptr; mKontext->OMSetRenderTargets(1, &keinZiel, nullptr); } // sonst nimmt Direct3D die Textur gleich wieder als Eingabe weg
		mKontext->PSSetShaderResources(10, 1, &mFotoT[3].s);
		mKontext->PSSetShaderResources(11, 1, &mFotoT[0].s);
		if ((mFuellOffen > 0 || mFuellNachholen) && !mTestSynchron) gSchmutz++;   // Ergebnis des Löcherfüllens steht noch aus: bald noch ein Bild zeichnen
	}

	// Zeiger-Lokator: erst eine Kopie der fertigen Ausgabe (t15), damit psZLok die Helligkeit des Grunds unter jedem Pixel kennt (heller Saum nur auf dunklem Grund).
	void zlokDurchgang() {
		grundKopieren();
		mKontext->PSSetShaderResources(15, 1, &mZlGrundSicht);
		ueberlagerung(mPsZLok);
		ID3D11ShaderResourceView* kein = nullptr; mKontext->PSSetShaderResources(15, 1, &kein);
	}

	// Kopie der bisher gezeichneten Ausgabe nach mZlGrund (t15): Zeiger-Lokator und invertierter Zeiger lesen darin den Grund unter jedem Pixel.
	void grundKopieren() {
		ID3D11Resource* res = nullptr; mZiel->GetResource(&res);
		ID3D11Texture2D* tex = nullptr; if (res) res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&tex);
		if (tex) {
			D3D11_TEXTURE2D_DESC d; tex->GetDesc(&d);
			if (!mZlGrund || d.Width != mZlGrundB || d.Height != mZlGrundH || d.Format != mZlGrundFormat) {
				freigeben(mZlGrundSicht); freigeben(mZlGrund);
				D3D11_TEXTURE2D_DESC n = d; n.BindFlags = D3D11_BIND_SHADER_RESOURCE; n.MiscFlags = 0; n.CPUAccessFlags = 0; n.Usage = D3D11_USAGE_DEFAULT; n.MipLevels = 1; n.ArraySize = 1; n.SampleDesc = { 1, 0 };
				if (SUCCEEDED(mGeraet->CreateTexture2D(&n, nullptr, &mZlGrund)) && SUCCEEDED(mGeraet->CreateShaderResourceView(mZlGrund, nullptr, &mZlGrundSicht))) { mZlGrundB = d.Width; mZlGrundH = d.Height; mZlGrundFormat = d.Format; }
				else { freigeben(mZlGrundSicht); freigeben(mZlGrund); }
			}
			if (mZlGrund) mKontext->CopyResource(mZlGrund, tex);
			tex->Release();
		}
		if (res) res->Release();
	}

	// Ein Durchgang über die ganze Ausgabe mit Mischen (Schreibmarke, Zeiger-Finder). Setzt alles neu, weil Direct2D (Lesezeile) davor Zustand verändert haben kann.
	void ueberlagerung(ID3D11PixelShader* ps) {
		D3D11_VIEWPORT vp{ 0, 0, float(mAusB), float(mAusH), 0, 1 };
		mKontext->RSSetViewports(1, &vp);
		mKontext->OMSetRenderTargets(1, &mZiel, nullptr);
		mKontext->IASetInputLayout(nullptr);
		mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
		mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
		ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
		mKontext->PSSetSamplers(0, 2, sampler);
		mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mKontext->OMSetBlendState(mMischen, nullptr, 0xFFFFFFFF);
		mKontext->VSSetShader(mVsVoll, nullptr, 0);
		mKontext->PSSetShader(ps, nullptr, 0);
		mKontext->Draw(3, 0);
	}

	static D2D1_COLOR_F farbe(uint32_t c) { return D2D1::ColorF(((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f, 1.0f); }

	void d2dAbbauen() {
		mTn.geraetWeg();   // Text neu: die Layouts gehören der Fabrik, die gleich freigegeben wird
		freigeben(mLzLayout); freigeben(mLzFormat); freigeben(mHnLayout); freigeben(mHnFormat); mHnGesehen = 0xFFFFFFFFu; gHnSichtbar = 0; freigeben(mD2dPinsel);
		freigeben(mD2dBitmap); freigeben(mD2dKontext); freigeben(mD2dGeraet); freigeben(mD2dFabrik); freigeben(mDwFabrik);
		mLzGesehen = 0xFFFFFFFFu;
	}

	// Direct2D auf dasselbe Gerät und dieselbe Oberfläche wie die Vergrößerung. Bei FLIP_DISCARD zeigt Puffer 0
	// in D3D11 immer auf den aktuellen Rückpuffer - das Bitmap wird darum nur einmal angelegt.
	HRESULT d2dAufbauen(ID3D11Texture2D* puffer) {
		IDXGIDevice* dg = nullptr; IDXGISurface* flaeche = nullptr;
		HRESULT hr = mGeraet->QueryInterface(__uuidof(IDXGIDevice), (void**)&dg);
		D2D1_FACTORY_OPTIONS fo{};
		if (SUCCEEDED(hr)) hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &fo, (void**)&mD2dFabrik);
		if (SUCCEEDED(hr)) hr = mD2dFabrik->CreateDevice(dg, &mD2dGeraet);
		if (SUCCEEDED(hr)) hr = mD2dGeraet->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &mD2dKontext);
		if (SUCCEEDED(hr)) hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&mDwFabrik);
		if (SUCCEEDED(hr)) hr = puffer->QueryInterface(__uuidof(IDXGISurface), (void**)&flaeche);
		if (SUCCEEDED(hr)) {
			D2D1_BITMAP_PROPERTIES1 bp{};
			bp.pixelFormat = { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED };
			bp.dpiX = 96.0f; bp.dpiY = 96.0f;
			bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
			hr = mD2dKontext->CreateBitmapFromDxgiSurface(flaeche, &bp, &mD2dBitmap);
		}
		if (SUCCEEDED(hr)) {
			mD2dKontext->SetTarget(mD2dBitmap);
			// Graustufen, nie ClearType: farbige Ränder stören auf Vergrößerung und Lesezeile.
			mD2dKontext->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
			hr = mD2dKontext->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &mD2dPinsel);
		}
		freigeben(flaeche); freigeben(dg);
		if (FAILED(hr)) d2dAbbauen();
		return hr;
	}

	// Baut Format und Layout (Zeile der Höhe streifenH, Schrift 62 % davon oder schriftHoehe) und die Lage der Markierung relativ zum Layout-Ursprung.
	// Gemeinsam für die Überlagerung (Linse/Zeile) und die Leiste.
	static void lzLayoutBauen(IDWriteFactory* dw, const std::wstring& text, int markeA, int markeL, float streifenH, float schriftHoehe,
		IDWriteTextFormat*& format, IDWriteTextLayout*& layout, float& breite, float& markeX, std::vector<D2D1_RECT_F>& marken) {
		freigeben(layout); freigeben(format); marken.clear(); breite = 0; markeX = 0;
		if (text.empty() || !dw) return;
		const float groesse = schriftHoehe > 0 ? schriftHoehe : 0.62f * streifenH;
		std::wstring art; { std::lock_guard<std::mutex> g(gLesezeileSperre); art = gLzSchriftart; }
		if (FAILED(dw->CreateTextFormat(art.c_str(), nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
			DWRITE_FONT_STRETCH_NORMAL, groesse, L"de-de", &format))) return;
		format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
		format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
		if (FAILED(dw->CreateTextLayout(text.c_str(), UINT32(text.size()), format, 100000.0f, streifenH, &layout))) { freigeben(format); return; }
		DWRITE_TEXT_METRICS tm{};
		if (SUCCEEDED(layout->GetMetrics(&tm))) breite = tm.widthIncludingTrailingWhitespace;
		const int len = int(text.size());
		const int a = markeA;
		if (a >= 0 && a < len && markeL > 0) {
			const UINT32 l = UINT32(std::min(markeL, len - a));
			UINT32 n = 0;
			layout->HitTestTextRange(UINT32(a), l, 0, 0, nullptr, 0, &n); // liefert die benötigte Anzahl
			if (n > 0) {
				std::vector<DWRITE_HIT_TEST_METRICS> hm(n);
				if (SUCCEEDED(layout->HitTestTextRange(UINT32(a), l, 0, 0, hm.data(), n, &n))) {
					for (UINT32 i = 0; i < n; i++) marken.push_back({ hm[i].left, hm[i].top, hm[i].left + hm[i].width, hm[i].top + hm[i].height });
					markeX = hm[0].left;
				}
			}
		}
	}
	void lesezeileLayoutBauen() { lzLayoutBauen(mDwFabrik, mLzText, mLzMarkeA, mLzMarkeL, mLzAnteil * float(mAusH), mLzSchriftHoehe, mLzFormat, mLzLayout, mLzBreite, mLzMarkeX, mLzMarkeRechtecke); }

	// Zeichnet die Zeile in ein Ziel (Streifen von oben bis unten, Breite W): Grund, 3 Pixel Linie an der Kante zum Inhalt (linieOben: oben, sonst unten),
	// Markierung, Text; zu breiter Text wird so geschoben, dass die Markierung etwa bei einem Drittel der Breite steht. Aufrufer: BeginDraw/EndDraw.
	static void lzMalen(ID2D1RenderTarget* rt, ID2D1SolidColorBrush* pinsel, float W, float oben, float H, bool linieOben, uint32_t fSchrift, uint32_t fGrund, uint32_t fMarke,
		IDWriteTextLayout* layout, float breite, float markeX, const std::vector<D2D1_RECT_F>& marken) {
		const float rand = 0.02f * W, verfuegbar = W - 2 * rand;
		float x0 = rand;
		if (breite > verfuegbar) {
			float schub = marken.empty() ? 0.0f : markeX - (W / 3.0f - rand);
			schub = std::fmax(0.0f, std::fmin(schub, breite - verfuegbar));
			x0 = rand - schub;
		}
		rt->PushAxisAlignedClip(D2D1::RectF(0, oben, W, H), D2D1_ANTIALIAS_MODE_ALIASED);
		pinsel->SetColor(farbe(fGrund));
		rt->FillRectangle(D2D1::RectF(0, oben, W, H), pinsel);
		pinsel->SetColor(farbe(fSchrift));
		if (linieOben) rt->FillRectangle(D2D1::RectF(0, oben, W, oben + 3.0f), pinsel);
		else rt->FillRectangle(D2D1::RectF(0, H - 3.0f, W, H), pinsel);
		pinsel->SetColor(farbe(fMarke));
		for (const auto& r : marken)
			rt->FillRectangle(D2D1::RectF(x0 + r.left, oben + r.top, x0 + r.right, oben + r.bottom), pinsel);
		pinsel->SetColor(farbe(fSchrift));
		if (layout) rt->DrawTextLayout(D2D1::Point2F(x0, oben), layout, pinsel, D2D1_DRAW_TEXT_OPTIONS_NONE);
		rt->PopAxisAlignedClip();
	}

	void lesezeileZeichnen() {
		if (!mD2dKontext || !mD2dBitmap) return;
		if (mLeisteAktiv && mLeZiel) return;   // die Leiste (eigenes Fenster) malt die Zeile; die Überlagerung gilt nur bei Linse/Zeile und ohne Leiste
		const uint32_t zaehler = gLzZaehler.load();
		if (zaehler != mLzGesehen) {
			{
				std::lock_guard<std::mutex> g(gLesezeileSperre);
				mLzText = gLzText; mLzMarkeA = gLzMarkeAnfang; mLzMarkeL = gLzMarkeLaenge;
				mLzAnteil = gLzHoeheAnteil; mLzSchriftHoehe = gLzSchriftHoehe;
				mLzFarbeSchrift = gLzSchrift; mLzFarbeGrund = gLzGrund; mLzFarbeMarke = gLzMarke;
			}
			lesezeileLayoutBauen();
			mLzGesehen = zaehler;
		}
		if (mLzText.empty() || !mLzLayout) return;
		const float W = float(mAusB), H = float(mAusH);
		const float oben = H - mLzAnteil * H;
		mKontext->OMSetRenderTargets(0, nullptr, nullptr); // Direct2D braucht das Ziel für sich
		mD2dKontext->BeginDraw();
		lzMalen(mD2dKontext, mD2dPinsel, W, oben, H, true, mLzFarbeSchrift, mLzFarbeGrund, mLzFarbeMarke, mLzLayout, mLzBreite, mLzMarkeX, mLzMarkeRechtecke);
		const HRESULT hr = mD2dKontext->EndDraw();
		if (FAILED(hr)) merkeFehler(hr);
	}

	// Hinweis-Plakette oben in der Mitte der Ausgabe: abgerundetes Feld mit Rand in Schriftfarbe, Text einzeilig; Größe in Ausgabe-Pixeln (22 px bei 96 dpi, mit der
	// Windows-Skalierung mitgewachsen, bei schmaler Ausgabe verkleinert), unabhängig vom Zoom. Leerer Text = nichts zeichnen.
	void hinweisZeichnen() {
		gHnSichtbar = 0;
		if (!mD2dKontext || !mD2dBitmap || !mD2dPinsel || !mDwFabrik) return;
		const float W = float(mAusB), H = float(mAusH);
		const float mass = mFenster ? std::fmax(1.0f, std::fmin(4.0f, float(GetDpiForWindow(mFenster)) / 96.0f)) : 1.0f;
		const uint32_t zaehler = gHnZaehler.load();
		const bool neu = zaehler != mHnGesehen;
		if (neu) {
			std::lock_guard<std::mutex> g(gHinweisSperre);
			mHnText = gHnText; mHnSchrift = gHnSchrift; mHnGrund = gHnGrund;
		}
		if (mHnText.empty()) { if (neu) { freigeben(mHnLayout); freigeben(mHnFormat); } mHnGesehen = zaehler; return; }
		if (neu || !mHnLayout || mass != mHnMass || W != mHnAusB) {
			float px = 22.0f * mass;
			for (int versuch = 0; versuch < 2; versuch++) {
				freigeben(mHnLayout); freigeben(mHnFormat);
				if (FAILED(mDwFabrik->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, px, L"de-de", &mHnFormat))) return;
				mHnFormat->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
				if (FAILED(mDwFabrik->CreateTextLayout(mHnText.c_str(), UINT32(mHnText.size()), mHnFormat, 100000.0f, px * 2.0f, &mHnLayout))) { freigeben(mHnFormat); return; }
				DWRITE_TEXT_METRICS tm{};
				if (FAILED(mHnLayout->GetMetrics(&tm))) { freigeben(mHnLayout); freigeben(mHnFormat); return; }
				mHnBreite = tm.widthIncludingTrailingWhitespace; mHnHoehe = tm.height;
				if (mHnBreite + 1.8f * px <= 0.94f * W || versuch == 1) break;   // Text plus beide Innenränder passen in die Ausgabe
				px = std::fmax(8.0f, 0.92f * W / (mHnBreite / px + 1.8f));   // zu breit: Schrift so verkleinern, dass es passt, und noch einmal bauen (Breite wächst mit der Schrift)
			}
			mHnSchriftPx = px; mHnMass = mass; mHnAusB = W; mHnGesehen = zaehler;
		}
		if (!mHnLayout) return;
		const float padX = 0.9f * mHnSchriftPx, padY = 0.45f * mHnSchriftPx, rand = std::fmax(2.0f, 3.0f * mass);
		const float b = mHnBreite + 2.0f * padX, h = mHnHoehe + 2.0f * padY;
		const float x = std::fmax(0.0f, (W - b) * 0.5f), y = std::fmin(std::fmax(0.0f, H - h), 0.6f * mHnSchriftPx);
		const D2D1_ROUNDED_RECT feld = D2D1::RoundedRect(D2D1::RectF(x, y, x + b, y + h), 0.6f * padY, 0.6f * padY);
		mKontext->OMSetRenderTargets(0, nullptr, nullptr); // Direct2D braucht das Ziel für sich
		mD2dKontext->BeginDraw();
		mD2dPinsel->SetColor(farbe(mHnGrund));
		mD2dKontext->FillRoundedRectangle(feld, mD2dPinsel);
		mD2dPinsel->SetColor(farbe(mHnSchrift));
		mD2dKontext->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x + rand * 0.5f, y + rand * 0.5f, x + b - rand * 0.5f, y + h - rand * 0.5f), 0.6f * padY, 0.6f * padY), mD2dPinsel, rand);
		mD2dKontext->DrawTextLayout(D2D1::Point2F(x + padX, y + padY), mHnLayout, mD2dPinsel, D2D1_DRAW_TEXT_OPTIONS_NONE);
		const HRESULT hr = mD2dKontext->EndDraw();
		if (FAILED(hr)) { merkeFehler(hr); return; }
		gHnL = std::max(0, int(std::floor(x)) - 1); gHnO = std::max(0, int(std::floor(y)) - 1); gHnR = int(std::ceil(x + b)) + 1; gHnU = int(std::ceil(y + h)) + 1; gHnSichtbar = 1;   // Rechteck mit 1 Pixel Luft für die weichen Ränder
	}

	static bool bildAnforderungOffen() { std::lock_guard<std::mutex> g(gBildPfadSperre); return !gBildPfad.empty(); }

	void pruefeBildSpeichern() {
		std::wstring pfad;
		{ std::lock_guard<std::mutex> g(gBildPfadSperre); pfad.swap(gBildPfad); }
		if (pfad.empty()) return;
		ID3D11Texture2D* puffer = nullptr; ID3D11Texture2D* lager = nullptr;
		if (FAILED(mKette->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&puffer))) return;
		D3D11_TEXTURE2D_DESC td; puffer->GetDesc(&td);
		td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
		if (SUCCEEDED(mGeraet->CreateTexture2D(&td, nullptr, &lager))) {
			mKontext->CopyResource(lager, puffer);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				schreibeBmp(pfad, (const uint8_t*)ms.pData, ms.RowPitch, td.Width, td.Height);
				mKontext->Unmap(lager, 0);
			}
		}
		freigeben(lager); freigeben(puffer);
	}

	static void schreibeBmp(const std::wstring& pfad, const uint8_t* daten, UINT abstand, UINT b, UINT h) {
		HANDLE d = CreateFileW(pfad.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (d == INVALID_HANDLE_VALUE) return;
		BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
		ih.biSize = sizeof(ih); ih.biWidth = LONG(b); ih.biHeight = -LONG(h); ih.biPlanes = 1; ih.biBitCount = 32; ih.biCompression = BI_RGB;
		fh.bfType = 0x4D42; fh.bfOffBits = sizeof(fh) + sizeof(ih); fh.bfSize = fh.bfOffBits + b * h * 4;
		DWORD n; WriteFile(d, &fh, sizeof(fh), &n, nullptr); WriteFile(d, &ih, sizeof(ih), &n, nullptr);
		for (UINT y = 0; y < h; y++) WriteFile(d, daten + size_t(y) * abstand, b * 4, &n, nullptr);
		CloseHandle(d);
	}

	void abbauen() {
	d2dAbbauen(); wissenFreigeben();
		freigeben(mRsSchere); mKlarSchmutz.clear(); mKlarScheren.clear();
		for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); }
		freigeben(mPsKlar); freigeben(mPsMasse); freigeben(mPsExt); freigeben(mPsModell); klarUngueltig(); mKlarEntfaerben = -1;
		srFreigeben(); freigeben(mPsSrT); freigeben(mPsSrInit); freigeben(mPsSrFehler); freigeben(mPsSrUpdate); freigeben(mPsSrGlaetten);
		freigeben(mMischen); freigeben(mLinear); freigeben(mPunkt); freigeben(mKonstanten);
		freigeben(mPsRahmen); freigeben(mVsRahmen); freigeben(mPsZeiger); freigeben(mPsLupe); freigeben(mVsZeiger); freigeben(mVsVoll);
		for (auto& p : mPsSpez) freigeben(p);
		ringFreigeben(); mRingKaputt = false; mKachelnOffen = false; vergleichFreigeben(); sicherungFreigeben();
		mHg.reset(); mHgAbgeholt.clear(); mKsBereit = false; mLupeStufe = 0;
		gpuAbfragenFreigeben();
		freigeben(mPsRahmenB); freigeben(mPsMarke); freigeben(mPsFinder); freigeben(mPsFoto); freigeben(mPsFoto2); freigeben(mPsZLok); freigeben(mPsWort); freigeben(mPsEinf); einfrierFreigeben(); fotoFreigeben();
		freigeben(mZeigerSicht); freigeben(mZeiger); freigeben(mKopieSicht); freigeben(mKopie); freigeben(mZlGrundSicht); freigeben(mZlGrund); mZlGrundB = mZlGrundH = 0;
		if (mWartbar) { CloseHandle(mWartbar); mWartbar = nullptr; } mGeradePresent = false;
		freigeben(mZiel); freigeben(mKette); freigeben(mDuplikat); freigeben(mAusgang);
		if (mKontext) mKontext->ClearState();
		freigeben(mKontext); freigeben(mGeraet);
		mEinfach = false; mSoftware = false; mFeatureLevel = D3D_FEATURE_LEVEL_11_0;   // das nächste Gerät entscheidet neu (geraetErzeugen)
		griffAbbauen(); lokatorAbbauen(); leisteAbbauen(); auflageAbbauen(); mRuhe = false; mAlphaNachPresent = false; mAlphaBereit = false; gRuheJetzt = 0;
		{ std::lock_guard<std::mutex> g(gTeilungSperre); gTeilungStand = TeilungStand{}; }
		{ std::lock_guard<std::mutex> g(gLokatorSperre); gLokatorStand = LokatorStand{}; }
		{ std::lock_guard<std::mutex> g(gEinfrierSperre); for (auto& z : gEinfrierGezeigt) z = EinfrierGezeigt{}; }
		appBarAbmelden(); // immer, bevor das Fenster verschwindet
		gSchleifeAktiv = false;
		if (mFenster) { gFensterH = nullptr; DestroyWindow(mFenster); mFenster = nullptr; }
	}
};

} // namespace

LM_API int lm_start(float zoom) {
	if (gFadenAbgekoppelt.load()) { // ein früher hängender Zeichenfaden wurde abgekoppelt: erst neu starten, wenn er wirklich fertig ist
		if (!gFadenEnde.load()) return int(HRESULT_FROM_WIN32(ERROR_BUSY));
		gFadenAbgekoppelt = false; gHaengt = false;
	}
	if (gLaeuft.load()) return 0;
	QueryPerformanceCounter(&gStartZeit);
	gErstesBild = false;
	{ std::lock_guard<std::mutex> g(gMesswerteSperre); gStartzeiten = LmStartzeiten{}; gStartzeiten.ersteBildMs = gStartzeiten.vollMs = gStartzeiten.schlankMs = -1; }
	{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderLog.clear(); }
	gZoom = zoom; gStopp = false;
	{ std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte = LmMesswerte{}; }
	{ std::lock_guard<std::mutex> g(gQualitaetSperre); gQualitaetInfo = LmQualitaet{}; gQualitaetsStufe = 0; }   // Leistungswächter beginnt bei Stufe 0
	std::atomic<int> ergebnis{1}; // 1 = wartet noch
	if (gFaden.joinable()) gFaden.join(); // ein von selbst beendeter früherer Lauf (kein lm_stop) ist längst fertig
	gFadenEnde = false; gSchleifeAktiv = false; gHerzschlag = 0;
	gFaden = std::thread([&ergebnis] {
		// Ohne DPI-Bewusstsein bekäme die Lupe auf 150 % Skalierung falsche Koordinaten.
		SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
		Maschine m;
		gLaeuft = true;
		ergebnis = 0;
		HRESULT hr = m.laufen();
		if (FAILED(hr)) { std::lock_guard<std::mutex> g(gMesswerteSperre); gMesswerte.fehler = (int32_t)hr; }
		gSchleifeAktiv = false;
		systemZeiger(true);
		gLaeuft = false;
		gFadenEnde = true;
	});
	while (ergebnis.load() == 1) Sleep(1);
	Sleep(150); // Aufbau abwarten, damit ein früher Fehler sofort zurückkommt
	if (!gLaeuft.load()) { gFaden.join(); std::lock_guard<std::mutex> g(gMesswerteSperre); return gMesswerte.fehler ? gMesswerte.fehler : -1; }
	waechterStarten(); // Schutz gegen eine eingefrorene Lupe
	radHakenAbgleichen(true); // Etappe B: Mausrad-Zoom-Haken, falls eine Maske gesetzt ist
	vornHakenAbgleichen(true); // Fenster dieses Fadens (NVDA-Menüs, Dialoge) sofort unter die Lupe
	return 0;
}

// lm_stop läuft im Hauptfaden von NVDA und darf NIE ewig blockieren: der Zeichenfaden bekommt 2 s. Danach Notabbau (Fenster weg, AppBar ab) und der
// Faden wird abgekoppelt - er beendet sich selbst, sobald er wieder läuft. Bis dahin lehnt lm_start einen Neustart ab.
LM_API void lm_stop(void) {
	radHakenAbgleichen(false); // Etappe B: Haken zuerst weg (Mausrad-Zoom), dann die Lupe anhalten
	vornHakenAbgleichen(false);
	gStopp = true;
	waechterBeenden();
	if (gFaden.joinable()) {
		const ULONGLONG ende = GetTickCount64() + LM_STOPP_ZEITLIMIT_MS;
		while (!gFadenEnde.load() && GetTickCount64() < ende) Sleep(2);
		if (gFadenEnde.load()) gFaden.join();
		else {
			notabbau();
			systemZeiger(true);
			gLaeuft = false; // für außen ist die Lupe aus
			gFadenAbgekoppelt = true;
			gFaden.detach();
		}
	}
}

LM_API int lm_aktiv(void) { return gLaeuft.load() ? 1 : 0; }
// Prozessorzeit (Kern + Benutzer) des Zeichenfadens in Millisekunden seit seinem Start - für Leistungsmessungen (Anteil der Lupe am NVDA-Prozess)
LM_API double lm_holeFadenZeitMs(void) {
	if (!gFaden.joinable()) return 0.0;
	FILETIME a, e, k, u;
	if (!GetThreadTimes(HANDLE(gFaden.native_handle()), &a, &e, &k, &u)) return 0.0;
	auto ms = [](const FILETIME& f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000.0; };
	return ms(k) + ms(u);
}
LM_API void lm_setzeZoom(float zoom) { gZoom = std::fmax(1.0f, std::fmin(64.0f, zoom)); gSchmutz++; }
LM_API float lm_holeZoom(void) { return gZoom.load(); }
LM_API int lm_kannFilter(int filter) { return (filter >= 0 && filter < LM_FILTER_ANZAHL) ? 1 : 0; }
LM_API void lm_setzeFilter(int f) { gFilter = ((f % LM_FILTER_ANZAHL) + LM_FILTER_ANZAHL) % LM_FILTER_ANZAHL; gSchmutz++; }
LM_API void lm_setzeSchriftEntfaerben(int an) { gEntfaerben = an ? 1 : 0; gSchmutz++; }
LM_API void lm_setzeGlaettung(int a) { gGlaettung = ((a % LM_GLAETTUNG_ANZAHL) + LM_GLAETTUNG_ANZAHL) % LM_GLAETTUNG_ANZAHL; gSchmutz++; }
LM_API void lm_setzeZeigerGroesse(float f) { gZeigerGroesse = std::fmax(0.0f, std::fmin(4.0f, f)); gSchmutz++; }
// Eigenen Zeiger ausblenden, bis die Maus sich bewegt (Befund D: beim Tippen verdeckte der große Textzeiger mitten in der Lupe den Text). Rückgabe: 1 = war sichtbar.
LM_API int lm_zeigerBisBewegungAus(void) {
	POINT p{}; GetCursorPos(&p);
	gZeigerRuhX = p.x; gZeigerRuhY = p.y;
	const bool war = !gZeigerBisBewegungAus.exchange(true);
	gSchmutz++;
	return war ? 1 : 0;
}
LM_API int lm_holeZeigerBisBewegungAus(void) { return gZeigerBisBewegungAus.load() ? 1 : 0; }
LM_API void lm_setzeSystemZeigerAusblenden(int an) { gSystemZeigerAusblenden = an ? 1 : 0; if (!an) systemZeiger(true); }
LM_API int lm_holeSystemZeigerVersteckt(void) { return gSystemZeigerVersteckt.load() ? 1 : 0; }
LM_API int lm_holeNachVornGeholt(void) { return gNachVornGeholt.load(); }
LM_API int lm_holeUntergeschoben(void) { return gUntergeschoben.load(); }
// Fehlersuche: Protokoll des Vorn-Hakens (und leeren); Rückgabe = volle Länge
LM_API int lm_holeVornProtokoll(char* aus, int laenge) {
	std::string s; { std::lock_guard<std::mutex> g(gVornProtokollSperre); const int n = gVornProtokollNr; for (int i = n > 512 ? n - 512 : 0; i < n; i++) { s += gVornProtokoll[i % 512]; s += '\n'; } gVornProtokollNr = 0; }
	if (aus && laenge > 0) { const int k = int(std::min<size_t>(s.size(), size_t(laenge - 1))); memcpy(aus, s.data(), k); aus[k] = 0; }
	return int(s.size());
}
LM_API void lm_setzeFokus(int x, int y) { gFokusX = x; gFokusY = y; gFokusZaehler++; gSchmutz++; }
LM_API void lm_holeMesswerte(LmMesswerte* aus) { if (aus) { std::lock_guard<std::mutex> g(gMesswerteSperre); *aus = gMesswerte; } }
LM_API void lm_speichereBild(const wchar_t* pfad) { if (pfad) { { std::lock_guard<std::mutex> g(gBildPfadSperre); gBildPfad = pfad; } gSchmutz++; } }
LM_API void lm_setzeLesezeile(const wchar_t* text, int markeAnfang, int markeLaenge) {
	{
		std::lock_guard<std::mutex> g(gLesezeileSperre);
		gLzText = text ? text : L""; gLzMarkeAnfang = markeAnfang; gLzMarkeLaenge = markeLaenge;
		gLzLeer = gLzText.empty() ? 1 : 0;
	}
	gLzZaehler++; gSchmutz++;
}
LM_API void lm_setzeLesezeilenAussehen(float hoeheAnteil, float schriftHoehe, uint32_t schrift, uint32_t grund, uint32_t marke, const wchar_t* schriftart) {
	{
		std::lock_guard<std::mutex> g(gLesezeileSperre);
		gLzHoeheAnteil = std::fmax(0.05f, std::fmin(0.5f, hoeheAnteil));
		gLzSchriftHoehe = std::fmax(0.0f, schriftHoehe);
		gLzSchrift = schrift & 0xFFFFFF; gLzGrund = grund & 0xFFFFFF; gLzMarke = marke & 0xFFFFFF;
		if (schriftart && *schriftart) gLzSchriftart = schriftart;
	}
	gLzZaehler++; gSchmutz++;
}
LM_API void lm_setzeHinweis(const wchar_t* text, uint32_t schrift, uint32_t grund) {
	{
		std::lock_guard<std::mutex> g(gHinweisSperre);
		gHnText = text ? text : L""; gHnSchrift = schrift & 0xFFFFFF; gHnGrund = grund & 0xFFFFFF;
		gHnLeer = gHnText.empty() ? 1 : 0;
	}
	gHnZaehler++; gSchmutz++;
}
LM_API int lm_holeHinweis(int* rechteck4) {
	if (rechteck4) { rechteck4[0] = gHnL.load(); rechteck4[1] = gHnO.load(); rechteck4[2] = gHnR.load(); rechteck4[3] = gHnU.load(); }
	return gHnSichtbar.load();
}
LM_API void lm_mausInDieAnsicht(void) { gMausInAnsicht = true; gSchmutz++; }
LM_API int lm_holeBildschirmAnzahl(void) { return int(bildschirmeAufzaehlen().size()); }
LM_API int lm_holeBildschirm(int* nr, int* rechteck4, int* wechsel, int* schein) {
	if (nr) *nr = gBsNr.load();
	if (rechteck4) { rechteck4[0] = gBsL.load(); rechteck4[1] = gBsO.load(); rechteck4[2] = gBsR.load(); rechteck4[3] = gBsU.load(); }
	if (wechsel) *wechsel = gBsWechsel.load();
	if (schein) *schein = gBsSchein.load();
	return gBsGueltig.load();
}
LM_API int lm_holeBildschirmEintrag(int i, int* rechteck4, int* schein) {
	const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen();
	if (i < 0 || i >= int(liste.size())) return 0;
	if (rechteck4) { rechteck4[0] = liste[i].rect.left; rechteck4[1] = liste[i].rect.top; rechteck4[2] = liste[i].rect.right; rechteck4[3] = liste[i].rect.bottom; }
	if (schein) *schein = liste[i].schein;
	return 1;
}
LM_API void lm_setzeMausMitfuehren(int an) { gMausMitfuehren = an != 0; gSchmutz++; }
LM_API void lm_setzeZweifarbig(uint32_t schrift, uint32_t grund) { gZweiSchrift = schrift & 0xFFFFFF; gZweiGrund = grund & 0xFFFFFF; gSchmutz++; }
LM_API void lm_setzeFokusRahmen(int links, int oben, int rechts, int unten) {
	std::lock_guard<std::mutex> g(gRahmenSperre);
	gRahmenRect = RECT{ links, oben, rechts, unten };
	gSchmutz++;
}
LM_API void lm_setzeFokusRahmenAussehen(uint32_t farbe, float dicke) {
	std::lock_guard<std::mutex> g(gRahmenSperre);
	gRahmenFarbe = farbe & 0xFFFFFF; gRahmenDicke = std::fmax(1.0f, std::fmin(64.0f, dicke));
	gSchmutz++;
}
LM_API void lm_setzeDickenNachDpi(int an) { gDickenNachDpi = an ? 1 : 0; gSchmutz++; }
LM_API int lm_holeBildschirmDpi(void) { return gBsDpi.load(); }
LM_API void lm_setzeFokusRahmenArt(int art) {
	std::lock_guard<std::mutex> g(gRahmenSperre);
	gRahmenArt = (art >= 0 && art <= 2) ? art : 0;
	gSchmutz++;
}
LM_API int lm_holeFokusRahmenArt(void) {
	std::lock_guard<std::mutex> g(gRahmenSperre);
	return gRahmenArt;
}
LM_API void lm_setzeGleiten(int millisekunden) { gGleitenMs = std::max(0, std::min(2000, millisekunden)); gSchmutz++; }
LM_API void lm_setzeMausVerfolgung(int modus, float rand) { gMausModus = (modus >= 0 && modus <= 2) ? modus : 0; gMausRand = std::fmax(0.05f, std::fmin(0.45f, rand)); gSchmutz++; }
LM_API void lm_setzeAusnahmen(const int32_t* rechtecke, int anzahl) {
	std::vector<RECT> neu = ausnahmenUebernehmen(rechtecke, anzahl > 0 ? anzahl : 0);
	{ std::lock_guard<std::mutex> g(gAusnahmeSperre); gAusnahmen = std::move(neu); }
gAusnahmeZaehler++; gSchmutz++;
}
LM_API void lm_setzeLupenBereich(int links, int oben, int rechts, int unten) {
	RECT neu{ links, oben, rechts, unten };
	if (rechts <= links || unten <= oben) neu = RECT{ 0, 0, 0, 0 };
	{ std::lock_guard<std::mutex> g(gBereichSperre); if (EqualRect(&neu, &gBereich)) return; gBereich = neu; }
	gBereichZaehler++; gSchmutz++;
}
LM_API void lm_setzeNurBildschirm(int links, int oben, int rechts, int unten) {
	RECT neu{ links, oben, rechts, unten };
	if (rechts <= links || unten <= oben) neu = RECT{ 0, 0, 0, 0 };
	{ std::lock_guard<std::mutex> g(gNurSperre); if (EqualRect(&neu, &gNur)) return; gNur = neu; }
	gBereichZaehler++; gSchmutz++;   // neu wählen: die Maschine wechselt gleich auf den Bildschirm
}
LM_API int lm_holeNurBildschirm(int* rechteck4) {
	RECT nur; { std::lock_guard<std::mutex> g(gNurSperre); nur = gNur; }
	if (rechteck4) { rechteck4[0] = nur.left; rechteck4[1] = nur.top; rechteck4[2] = nur.right; rechteck4[3] = nur.bottom; }
	if (!nurGesetzt(nur)) return 0;
	const std::vector<BildschirmInfo> liste = bildschirmeAufzaehlen();   // schon gefiltert: wirksam, wenn nichts außerhalb übrig ist
	if (liste.empty()) return 0;
	for (const BildschirmInfo& b : liste) if (b.rect.left < nur.left || b.rect.top < nur.top || b.rect.right > nur.right || b.rect.bottom > nur.bottom) return 0;
	return 1;
}
LM_API void lm_setzeAnsicht(int art, float anteil) {
	gAnsichtArt = begrenzeArt(art); gAnsichtAnteil = begrenzeAnteilArt(begrenzeArt(art), anteil); gAnsichtZaehler++; gSchmutz++;
}
LM_API int lm_selbsttest(const wchar_t* ordner) {
	if (!ordner) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m;
	return m.selbsttest(ordner);
}

// ---------- Etappe A (neue Funktionen immer am Ende) ----------
LM_API int lm_smartDatei(const wchar_t* ein, const wchar_t* aus) {
	if (!ein || !aus) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m;
	return m.smartDatei(ein, aus);
}
LM_API void lm_setzeFarbanpassung(float helligkeit, float kontrast, float saettigung) {
	gFaHelligkeit = std::fmax(-1.0f, std::fmin(1.0f, helligkeit));
	gFaKontrast = std::fmax(0.25f, std::fmin(4.0f, kontrast));
	gFaSaettigung = std::fmax(0.0f, std::fmin(2.0f, saettigung));
	gSchmutz++;
}
LM_API void lm_setzeToenung(uint32_t farbe, float staerke) { gToenFarbe = farbe & 0xFFFFFF; gToenStaerke = std::fmax(0.0f, std::fmin(1.0f, staerke)); gSchmutz++; }
LM_API void lm_setzeZeigerFarbe(uint32_t fuellung, uint32_t rand) {
	gZeigerFuellung = (fuellung == 0xFFFFFFFFu || fuellung == ZEIGER_INVERTIERT) ? fuellung : (fuellung & 0xFFFFFF);
	gZeigerRand = rand == 0xFFFFFFFFu ? rand : (rand & 0xFFFFFF);
	gSchmutz++;
}
LM_API void lm_zeigerFinden(int millisekunden) {
	gFinderDauerMs = std::max(0, std::min(5000, millisekunden));
	gFinderStartMs = zeitMs();
	gSchmutz++;
}
LM_API void lm_setzeSchreibmarke(int links, int oben, int rechts, int unten) {
	std::lock_guard<std::mutex> g(gMarkeSperre);
	gMarkeRect = RECT{ links, oben, rechts, unten };
	gSchmutz++;
}
LM_API void lm_setzeSchreibmarkenAussehen(int art, uint32_t farbe, float dicke) {
	std::lock_guard<std::mutex> g(gMarkeSperre);
	gMarkeArt = (art >= 1 && art <= 3) ? art : 0; gMarkeFarbe = farbe & 0xFFFFFF; gMarkeDicke = std::fmax(1.0f, std::fmin(64.0f, dicke));
	gSchmutz++;
}

// ---------- Etappe B (neue Funktionen immer am Ende) ----------
LM_API void lm_uebersicht(int an) { gUebersicht = an != 0; gSchmutz++; }
LM_API void lm_einfrieren(int an) { gEingefroren = an != 0; gSchmutz++; }
LM_API void lm_testHaenger(int ms) { gTestSchlafMs = std::max(0, std::min(60000, ms)); gSchmutz++; } // nur für Tests
LM_API int lm_holeHaengerAnzahl(void) { return gHaengerAnzahl.load(); }
LM_API int lm_haengt(void) { return gHaengt.load() ? 1 : 0; }
LM_API void lm_testRadModifikatoren(int m) { gRadTestModifikatoren = m; } // nur für Tests
LM_API void lm_setzeRadZoom(int modifikatoren) {
	gRadMaske = modifikatoren & 15;
	gSchmutz++;
	radHakenAbgleichen(gLaeuft.load());
}


// ---------- Startzeit und Shader-Zwischenspeicher (neue Funktionen immer am Ende) ----------
LM_API void lm_holeStartzeiten(LmStartzeiten* aus) {
	if (!aus) return;
	{ std::lock_guard<std::mutex> g(gMesswerteSperre); *aus = gStartzeiten; }
	aus->uebersetzt = aus->vonPlatte = aus->ausSpeicher = 0;
	std::lock_guard<std::mutex> g(gShaderSperre);
	for (const auto& z : gShaderLog) { if (z.quelle == 'u') aus->uebersetzt++; else if (z.quelle == 'p') aus->vonPlatte++; else aus->ausSpeicher++; }
}
LM_API void lm_setzeShaderOrdner(const wchar_t* ordner) {
	std::lock_guard<std::mutex> g(gShaderSperre);
	gShaderOrdner = ordner ? ordner : L"";
	gShaderSpeicher.clear();
}
LM_API int lm_holeShaderBericht(char* puffer, int groesse) {
	std::string t;
	{ std::lock_guard<std::mutex> g(gShaderSperre);
	  for (const auto& z : gShaderLog) { char b[160]; snprintf(b, sizeof b, "%s; %.1f; %c; %.1f\n", z.name.c_str(), z.ms, z.quelle, z.msObjekt); t += b; } }
	if (puffer && groesse > 0) { const size_t n = std::min<size_t>(t.size(), size_t(groesse - 1)); memcpy(puffer, t.data(), n); puffer[n] = 0; }
	return int(t.size());
}

// Unsichtbare Startmessung (kein Fenster, keine Bildschirm-Erfassung): siehe Maschine::startMessung. aus: 5 Werte (ms seit Aufruf). Rückgabe 0 = gut.
LM_API int lm_messeStart(double* aus, int B, int H) {
	if (!aus || B < 64 || H < 64) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	QueryPerformanceCounter(&gStartZeit);
	{ std::lock_guard<std::mutex> g(gMesswerteSperre); gStartzeiten = LmStartzeiten{}; gStartzeiten.ersteBildMs = gStartzeiten.vollMs = gStartzeiten.schlankMs = -1; }
	{ std::lock_guard<std::mutex> g(gShaderSperre); gShaderLog.clear(); }
	Maschine m;
	const int r = m.startMessung(aus, B, H);
	gStartZeit.QuadPart = 0;
	return r;
}

// ---------- Zeitdetail (nur für Messläufe) ----------
LM_API void lm_setzeZeitdetail(int an) { gZeitdetailAn = an != 0; }
LM_API void lm_holeZeitdetail(LmZeitdetail* aus) { if (aus) { std::lock_guard<std::mutex> g(gMesswerteSperre); *aus = gZeitdetail; } }
// Takt-Protokoll (Messwerkzeug --takt-messung)
LM_API int lm_holeShaderOffen(void) { return gShaderOffen.load(); }
// Bildgleichheit Kachelspeicher gegen direkten Weg, unsichtbar (hardware 1 = Grafikkarte, 0 = WARP). Bericht kachel-gleichheit.txt im Ordner; Rückgabe: Anzahl Fehlschläge (< 0 Fehler).
LM_API int lm_kachelGleichheit(const wchar_t* ordner, int hardware) {
	if (!ordner) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	std::string bericht; int n = 0, fehl = 0;
	auto zeile = [&](const std::string& t) { bericht += t + "\r\n"; };
	auto pruefe = [&](bool ok, const std::string& was) { n++; if (!ok) fehl++; zeile((ok ? "OK     " : "FEHLER ") + was); };
	{ Maschine m; m.kachelPruefung(ordner, hardware != 0, pruefe, zeile); }
	zeile(std::to_string(n - fehl) + " von " + std::to_string(n) + " Prüfungen bestanden.");
	HANDLE d = CreateFileW((std::wstring(ordner) + L"\\kachel-gleichheit.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (d != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(d, "\xEF\xBB\xBF", 3, &w, nullptr); WriteFile(d, bericht.data(), DWORD(bericht.size()), &w, nullptr); CloseHandle(d); }
	return n == 0 ? -2 : fehl;
}
LM_API void lm_setzeTaktProtokoll(int an) { std::lock_guard<std::mutex> g(gTaktSperre); gTakt.clear(); gTaktAn = an != 0; }
LM_API int lm_holeTaktProtokoll(LmTaktBild* aus, int max) {
	if (!aus || max <= 0) return 0;
	std::lock_guard<std::mutex> g(gTaktSperre);
	const int n = int(std::min<size_t>(gTakt.size(), size_t(max)));
	for (int i = 0; i < n; i++) aus[i] = gTakt[size_t(i)];
	gTaktBasis += uint64_t(n); gTakt.erase(gTakt.begin(), gTakt.begin() + n);
	return n;
}
// Unsichtbare GPU-Messung (siehe Maschine::gpuMessung): schreibt CSV-Text (UTF-8) in puffer. Rückgabe 0 = gut.
LM_API int lm_messeGpu(char* puffer, int groesse, int B, int H) {
	if (!puffer || groesse < 2 || B < 64 || H < 64) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m; std::string csv;
	const int r = m.gpuMessung(csv, B, H);
	const size_t n = std::min<size_t>(csv.size(), size_t(groesse - 1)); memcpy(puffer, csv.data(), n); puffer[n] = 0;
	return r;
}

// ---------- Schwache Hardware: Leistungswächter, Feature-Level-Rückfall (neue Funktionen immer am Ende) ----------
LM_API void lm_setzeAutoQualitaet(int an) { gAutoQualitaet = an ? 1 : 0; gSchmutz++; }
LM_API int lm_holeAutoQualitaet(void) { return gAutoQualitaet.load(); }
LM_API int lm_holeQualitaetsStufe(void) { return gAutoQualitaet.load() ? gQualitaetsStufe.load() : 0; }
LM_API void lm_holeQualitaet(LmQualitaet* aus) {
	if (!aus) return;
	{ std::lock_guard<std::mutex> g(gQualitaetSperre); *aus = gQualitaetInfo; }
	aus->automatisch = gAutoQualitaet.load();
	if (!aus->automatisch) aus->stufe = 0;
	if (aus->hoechsteStufe == 0) aus->hoechsteStufe = QS_MAX_STUFE;
}
// Unsichtbare Messung auf schwacher Hardware (siehe Maschine::schwachMessung): schreibt CSV-Text (UTF-8) in puffer. Rückgabe 0 = gut.
LM_API int lm_messeSchwach(char* puffer, int groesse, int B, int H, int art, int hoechsteStufe, int zeitgrenzeMs) {
	if (!puffer || groesse < 2 || B < 64 || H < 64) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m; std::string csv;
	const int r = m.schwachMessung(csv, B, H, art, hoechsteStufe, zeitgrenzeMs);
	const size_t n = std::min<size_t>(csv.size(), size_t(groesse - 1)); memcpy(puffer, csv.data(), n); puffer[n] = 0;
	return r;
}
// ---------- Text neu zeichnen (neue Funktionen immer am Ende) ----------
#include "textneu-api.inc"
// ---------- Fehlersuche an Bildern (neue Funktionen immer am Ende) ----------
LM_API int lm_lupeDatei(const wchar_t* ein, const wchar_t* aus, float ox, float oy, float zoom, int filter, int glaettung, int entfaerben, int aB, int aH, int schutzAus) {
	if (!ein || !aus || aB < 16 || aH < 16 || aB > 8192 || aH > 8192) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m;
	return m.lupeDatei(ein, aus, ox, oy, zoom, filter, glaettung, entfaerben, aB, aH, schutzAus);
}

// ---------- Bildschirmteilung (26.10.2026) ----------
LM_API void lm_setzeTeilung(int an) { gTeilungAn = an ? 1 : 0; gSchmutz++; }
// ---------- Lesezeilen-Leiste (27.10.2026) ----------
LM_API void lm_setzeLeiste(int an, int kante) { gLeisteAn = an ? 1 : 0; gLeisteKante = kante == 1 ? 1 : 0; gSchmutz++; }
LM_API int lm_holeLeiste(int32_t* leiste4, int32_t* nutz4, int32_t* kante) {
	LeisteStand st;
	{ std::lock_guard<std::mutex> g(gLeisteSperre); st = gLeisteStand; }   // nur kopieren, nichts anderes unter der Sperre
	if (!st.gezeigt || !gLaeuft.load() || gLeisteAn.load() == 0) return 0;
	if (leiste4) { leiste4[0] = st.rect.left; leiste4[1] = st.rect.top; leiste4[2] = st.rect.right; leiste4[3] = st.rect.bottom; }
	if (nutz4) { nutz4[0] = st.nutz.left; nutz4[1] = st.nutz.top; nutz4[2] = st.nutz.right; nutz4[3] = st.nutz.bottom; }
	if (kante) *kante = st.kante;
	return 1;
}
// ---------- Lokator (26.10.2026) ----------
LM_API void lm_setzeLokator(int art, uint32_t farbe, int dicke, int deckkraft, int blinkMs) {
	gLokatorArt = (art >= 1 && art <= 3) ? art : 0;
	gLokatorFarbe = farbe & 0xFFFFFF;
	gLokatorDicke = std::max(0, std::min(100, dicke));
	gLokatorDeckkraft = std::max(10, std::min(100, deckkraft));
	gLokatorBlinkMs = blinkMs <= 0 ? 0 : std::max(250, std::min(5000, blinkMs));
	gSchmutz++;
}
LM_API int lm_holeLokator(int32_t* rechteck4) {
	LokatorStand st;
	{ std::lock_guard<std::mutex> g(gLokatorSperre); st = gLokatorStand; }
	if (!st.gezeigt || !gLaeuft.load() || gLokatorArt.load() == 0) return 0;
	if (rechteck4) { rechteck4[0] = st.sicht.left; rechteck4[1] = st.sicht.top; rechteck4[2] = st.sicht.right; rechteck4[3] = st.sicht.bottom; }
	return 1;
}
// ---------- Dauerhafter Zeiger-Lokator und Wort-Marke (27.10.2026) ----------
LM_API void lm_setzeZeigerLokator(int art, uint32_t farbe, int groesse, int deckkraft, int bedingung) {
	gZlArt = (art >= 1 && art <= 3) ? art : 0;
	gZlFarbe = farbe & 0xFFFFFF;
	gZlGroesse = std::max(1, std::min(3, groesse));
	gZlDeckkraft = std::max(10, std::min(100, deckkraft));
	gZlBedingung = bedingung == 1 ? 1 : 0;
	gSchmutz++;
}
LM_API void lm_setzeWortMarke(int links, int oben, int rechts, int unten) {
	std::lock_guard<std::mutex> g(gWortSperre);
	gWortRect = RECT{ links, oben, rechts, unten };
	gSchmutz++;
}
LM_API void lm_setzeWortMarkenAussehen(int art, uint32_t farbe, int deckkraft) {
	std::lock_guard<std::mutex> g(gWortSperre);
	gWortArt = (art >= 1 && art <= 3) ? art : 0; gWortFarbe = farbe & 0xFFFFFF; gWortDeckkraft = std::max(0, std::min(100, deckkraft));
	gSchmutz++;
}
// ---------- Einfrieransichten (Welle 2A) ----------
LM_API int lm_setzeEinfrierAnsicht(int nr, int an, int qL, int qO, int qR, int qU, float zl, float zo, float zr, float zu, int standbild) {
	if (nr < 0 || nr >= EINF_MAX) return 0;
	std::lock_guard<std::mutex> g(gEinfrierSperre);
	EinfrierEintrag& e = gEinfrier[nr];
	if (!an) { if (e.an) { e.an = 0; gSchmutz++; } return 1; }
	auto begr = [](float v) { return std::max(0.0f, std::min(1.0f, v)); };
	zl = begr(zl); zo = begr(zo); zr = begr(zr); zu = begr(zu);
	if (qR <= qL || qU <= qO || !(zr > zl) || !(zu > zo)) return 0;   // ungültig: nichts ändern
	const int ohneNummer = (standbild & 2) ? 1 : 0;
	standbild = (standbild & 1) ? 1 : 0;
	const RECT q{ qL, qO, qR, qU };
	const bool neuAufnehmen = standbild && (!e.an || !e.standbild || !EqualRect(&e.quelle, &q));
	e.an = 1; e.quelle = q; e.ziel[0] = zl; e.ziel[1] = zo; e.ziel[2] = zr; e.ziel[3] = zu; e.standbild = standbild; e.ohneNummer = ohneNummer;
	if (neuAufnehmen) e.standVersion = ++gEinfrierVersion;
	gSchmutz++;
	return 1;
}
LM_API int lm_setzeEinfrierZeilen(int nr, int zeilen) {
	if (nr < 0 || nr >= EINF_MAX) return 0;
	zeilen = std::max(1, std::min(8, zeilen));
	std::lock_guard<std::mutex> g(gEinfrierSperre);
	if (gEinfrier[nr].zeilen != zeilen) { gEinfrier[nr].zeilen = zeilen; gSchmutz++; }
	return 1;
}
LM_API int lm_setzeEinfrierUeberlappung(int nr, int pixel) {
	if (nr < 0 || nr >= EINF_MAX) return 0;
	pixel = std::max(0, std::min(4096, pixel));
	std::lock_guard<std::mutex> g(gEinfrierSperre);
	if (gEinfrier[nr].ueberl != pixel) { gEinfrier[nr].ueberl = pixel; gSchmutz++; }
	return 1;
}
LM_API int lm_holeEinfrierZeilen(int nr) {
	if (nr < 0 || nr >= EINF_MAX) return -1;
	std::lock_guard<std::mutex> g(gEinfrierSperre);
	return gEinfrier[nr].zeilen;
}
LM_API void lm_setzeEinfrierAussehen(uint32_t rahmenFarbe, int rahmenDicke) {
	std::lock_guard<std::mutex> g(gEinfrierSperre);
	gEinfrierFarbe = rahmenFarbe & 0xFFFFFF; gEinfrierDicke = std::max(1, std::min(16, rahmenDicke));
	gSchmutz++;
}
LM_API int lm_holeEinfrierAnsicht(int nr, int* an, int32_t* quelle4, float* ziel4, int* standbild, int32_t* kasten4, float* zoom) {
	if (nr < 0 || nr >= EINF_MAX) return -1;
	EinfrierEintrag e; EinfrierGezeigt z;
	{ std::lock_guard<std::mutex> g(gEinfrierSperre); e = gEinfrier[nr]; z = gEinfrierGezeigt[nr]; }
	if (an) *an = e.an;
	if (quelle4) { quelle4[0] = e.quelle.left; quelle4[1] = e.quelle.top; quelle4[2] = e.quelle.right; quelle4[3] = e.quelle.bottom; }
	if (ziel4) for (int i = 0; i < 4; i++) ziel4[i] = e.ziel[i];
	if (standbild) *standbild = e.standbild | (e.ohneNummer ? 2 : 0);
	const bool da = z.gezeigt && e.an && gLaeuft.load();
	if (kasten4) for (int i = 0; i < 4; i++) kasten4[i] = da ? z.kasten[i] : 0;
	if (zoom) *zoom = da ? z.zoom : 0.0f;
	return da ? 1 : 0;
}
LM_API int lm_holeTeilung(LmTeilung* aus) {
	if (!aus || aus->groesse < int32_t(sizeof(LmTeilung))) return 0;
	const int32_t groesse = aus->groesse;
	TeilungStand st;
	{ std::lock_guard<std::mutex> g(gTeilungSperre); st = gTeilungStand; }   // nur kopieren, nichts anderes unter der Sperre
	*aus = LmTeilung{};
	aus->groesse = groesse;
	aus->gezogenZaehler = gGriffGezogen.load();
	if (!st.gueltig || !gLaeuft.load() || !artAngedockt(st.art)) return 0;
	aus->bildschirm[0] = st.bildschirm.left; aus->bildschirm[1] = st.bildschirm.top; aus->bildschirm[2] = st.bildschirm.right; aus->bildschirm[3] = st.bildschirm.bottom;
	aus->streifen[0] = st.streifen.left; aus->streifen[1] = st.streifen.top; aus->streifen[2] = st.streifen.right; aus->streifen[3] = st.streifen.bottom;
	aus->anteilPromille = promilleVonAnteil(gAnsichtAnteil.load());
	aus->zieht = gGriffZieht.load() ? 1 : 0;
	aus->art = st.art;
	return 1;
}

// ---------- Anfasser der Apps-Seite (Tafelkamera, 01.12.2026) ----------
LM_API void lm_setzeAnfasser(int modus, int appsRechts, int bsL, int bsO, int bsR, int bsU, int linie, int minPromille, int maxPromille, int wegPromille) {
	AnfasserEin a; a.modus = (modus == 1 || modus == 2) ? modus : 0; a.appsRechts = appsRechts ? 1 : 0; a.bs = RECT{ bsL, bsO, bsR, bsU }; a.linie = linie;
	a.minP = std::max(0, std::min(1000, minPromille)); a.maxP = std::max(a.minP, std::min(1000, maxPromille)); a.wegP = std::max(0, std::min(a.minP, wegPromille));
	if (a.bs.right - a.bs.left < 100 || a.bs.bottom - a.bs.top < 100) a.modus = 0;
	{ std::lock_guard<std::mutex> g(gAnfSperre); gAnf = a; }
	gAnfModus = a.modus;
	if (!a.modus) gAnfZieht = 0;
	gSchmutz++;
}
LM_API int lm_holeAnfasser(LmAnfasser* aus) {
	if (!aus || aus->groesse < int32_t(sizeof(LmAnfasser))) return 0;
	const int32_t groesse = aus->groesse;
	*aus = LmAnfasser{};
	aus->groesse = groesse; aus->modus = gAnfModus.load(); aus->zieht = gAnfZieht.load(); aus->zaehler = gAnfZaehler.load(); aus->ereignis = gAnfEreignis.load();
	aus->appsPromille = gAnfPromille.load(); aus->linie = gAnfLinie.load(); aus->debug = gAnfDbg.load();
	return 1;
}

// ---------- Vorübersetzte Shader im Add-on-Paket (Secure Mode, 27.10.2026; neue Funktionen immer am Ende) ----------
// Ordner mit mitgelieferten .cso (nur lesen, Schlüssel ohne Übersetzer-Kennung). nurLesen = 1: nichts auf die Platte schreiben und %LOCALAPPDATA% nicht benutzen.
LM_API void lm_setzeShaderPaket(const wchar_t* ordner, int nurLesen) {
	std::lock_guard<std::mutex> g(gShaderSperre);
	gShaderPaketOrdner = ordner ? ordner : L"";
	gShaderNurLesen = nurLesen != 0;
	gShaderSpeicher.clear();
}
// Übersetzt alle Shader (alle Fassungen, auch die für Feature-Level unter 11_0) und legt sie als <Schlüssel>.cso in den Ordner. Ohne Fenster, ohne Grafikkarte.
// Rückgabe: Anzahl der Dateien, negativ bei Fehler (-1 Aufruf, -2 Fehlersuche-Umgebungsvariablen gesetzt, -3 Übersetzung/Schreiben gescheitert).
LM_API int lm_erzeugeShaderPaket(const wchar_t* ordner) {
	if (!ordner || !*ordner) return -1;
	UebersetzEingabe ein = Maschine::shaderEingabe(false);
	if (!ein.makroText.empty() || GetEnvironmentVariableW(L"FREIELUPE_D3D_FLAGS", nullptr, 0) > 0) return -2;
	ein.zwischenspeicher = false;
	std::vector<UebersetzAuftrag> alle; int e = 0;
	for (int art = 0; art < 3; art++) { auto l = Maschine::shaderAuftraege(art == 0, art == 2, e); alle.insert(alle.end(), l.begin(), l.end()); }
	std::vector<std::string> schl; std::vector<UebersetzAuftrag> arbeit; std::vector<ShaderSchluessel> keys;
	for (const auto& a : alle) {
		const ShaderSchluessel k = shaderSchluessel(ein.quellHash1, ein.quellHash2, a.eintritt, a.ziel, ein.flags, ein.makroText, a.variante, true);
		const std::string h = k.hex();
		if (std::find(schl.begin(), schl.end(), h) != schl.end()) continue;
		schl.push_back(h); arbeit.push_back(a); keys.push_back(k);
	}
	std::wstring o = ordner; while (o.size() > 3 && (o.back() == L'\\' || o.back() == L'/')) o.pop_back();
	ordnerAnlegen(o);
	std::atomic<int> naechster{ 0 }, gut{ 0 }, schlecht{ 0 };
	auto arbeiter = [&] {
		for (;;) {
			const size_t i = size_t(naechster.fetch_add(1));
			if (i >= arbeit.size()) break;
			UebersetzErgebnis r = shaderUebersetzen(ein, arbeit[i]);
			if (FAILED(r.hr) || !csoSchreiben(o + L"\\" + std::wstring(schl[i].begin(), schl[i].end()) + L".cso", keys[i], r.code)) { schlecht++; OutputDebugStringA(r.fehler.c_str()); }
			else gut++;
		}
	};
	const unsigned n = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), unsigned(arbeit.size())));
	std::vector<std::thread> faeden; for (unsigned i = 0; i < n; i++) faeden.emplace_back(arbeiter);
	for (auto& t : faeden) t.join();
	return schlecht.load() ? -3 : gut.load();
}
// ---------- Vektorzeiger (neue Funktionen immer am Ende) ----------
#define ZF_TEIL_API
#include "zeigerform.inc"
#undef ZF_TEIL_API

// ---------- Zoom-1-Ruhe (16.12.2026) ----------
LM_API void lm_setzeZoom1Ruhe(int an) { gZoom1RuheAn = an ? 1 : 0; gSchmutz++; }
LM_API int lm_holeZoom1Ruhe(int* wechsel) { if (wechsel) *wechsel = gRuheWechsel.load(); return gLaeuft.load() && gRuheJetzt.load() ? 1 : 0; }
LM_API int lm_holeAuflage(int* rechteck4) {
	if (rechteck4) { rechteck4[0] = gAuflageL.load(); rechteck4[1] = gAuflageO.load(); rechteck4[2] = gAuflageR.load(); rechteck4[3] = gAuflageU.load(); }
	return gLaeuft.load() && gRuheJetzt.load() && gAuflageSichtbar.load() ? 1 : 0;
}
