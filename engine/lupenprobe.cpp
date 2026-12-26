// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Testprogramm für die Grafik-Maschine (lupenmaschine.dll)
//   lupenprobe.exe --selbsttest <ordner>
//   lupenprobe.exe --messlauf <ordner> [sekunden je Stufe]
//                                           (die Maus kreist dabei im 1-ms-Takt: die Maschine zeichnet nur bei Änderungen,
//                                            so bleibt die volle Rate = Bildwiederholrate messbar)
//   lupenprobe.exe --messlauf-a <ordner> [sekunden je Stufe]
//                                           (Etappe A: Farbanpassung, Tönung, smarte Invertierung, Schreibmarke, Zeigerfarbe, Zeiger-Finder)
//   lupenprobe.exe --etappe-b-test <ordner>
//                                           (Etappe B mit echtem Fenster: Linse, Zeile, Einfrieren, Übersicht, Mausrad-Zoom; beendet sich selbst)
//   lupenprobe.exe --rad-test <ordner>
//                                           (Mausrad-Zoom an/aus/an, auch gleicher Wert zweimal und schnelle Folgen; echte Lupe, SendInput; beendet sich selbst)
//   lupenprobe.exe --haenger-test <ordner>
//                                           (Schutz gegen eine eingefrorene Lupe: künstlicher Hänger, Fenster muss in 2 s verschwinden, lm_stop kehrt in < 3 s zurück; ohne Tasten)
//   lupenprobe.exe --teilung-test <ordner>
//                                           (Bildschirmteilung, SICHTBAR und mit ECHTER Maus: Griff suchen, Ziehen mit SetCursorPos + SendInput, Anteil prüfen; schreibt teilung-bericht.txt und teilung-ziehen.bmp)
//   lupenprobe.exe --tasten-loesen        (lässt Strg, Alt, Umschalt, Win links und rechts los - Notfall nach einem abgebrochenen Tastentest)
//   lupenprobe.exe --messlauf-b <ordner> [sekunden je Stufe]
//                                           (Etappe B: Linse, Zeile, Übersicht, Mausrad-Haken im Dauerlauf)
//   lupenprobe.exe --startzeit-lauf <aus.txt> <leererOrdner> unsichtbar --paket <paketOrdner>   (ein Lauf nur mit dem Shader-Paket, schreibt nichts)
//   lupenprobe.exe --shader-paket <ordner>   (uebersetzt alle Shader und legt sie als .cso ab - fuer das Add-on-Paket; ohne Fenster)
//   lupenprobe.exe --startzeit <ordner> [sichtbar]
//                                           (Startzeit der Lupe und Shader-Zwischenspeicher. Immer UNSICHTBAR: je Messung ein neuer Prozess, der ohne Fenster und
//                                            ohne Bildschirm-Erfassung auf der Grafikkarte in ein Offscreen-Ziel 3840x2160 zeichnet (lm_messeStart): "alt" (altes Verhalten,
//                                            alles nacheinander ohne Zwischenspeicher), "kalt" 3 Läufe (Zwischenspeicher-Ordner geleert), "warm" 3 Läufe (Ordner gefüllt).
//                                            Mit "sichtbar" zusätzlich mit der ECHTEN Lupe (Vollbild-Fenster, Mausbewegung nicht nötig): Zeit von lm_start bis
//                                            zum ersten gezeichneten Bild und bis volle Qualität bereit, ebenfalls alt/kalt/warm. Ergebnis: startzeit.csv im Ordner.)
//   lupenprobe.exe --smart-datei <quelle.bmp> <ziel.bmp>
//                                           (UNSICHTBAR: smarte Invertierung offline auf einer BMP, Zoom 1; schreibt ziel.bmp, ziel-ohne-fuellen.bmp, ziel-invertiert.bmp, ziel-maske.bmp)
//   lupenprobe.exe --gpuzeit <ordner>
//                                           (UNSICHTBAR: Zeit je Bild auf der Grafikkarte, 3840x2160 Offscreen, Zoom 4/8/16 x alle Glättungen; schreibt gpuzeit.csv)
//   lupenprobe.exe --schwach-messung <ordner> [hw|warp|fl10|alles] [Zeitgrenze je Fall in Sekunden]
//                                           (UNSICHTBAR, niedrige Priorität: schwache Hardware nachstellen - Software-Grafik WARP und auf Feature-Level 10_1/10_0
//                                            begrenzte Geräte, 1920x1080 und 3840x2160, je Glättung/Säume entfernen/Filter: Zeit je Bild, Bilder/s, Prozessorlast; schreibt schwach.csv.
//                                            Das Gerät lässt sich auch für die echte Lupe wählen: Umgebungsvariable FREIELUPE_GERAET=10_0 | 10_1 | warp ...)
//   lupenprobe.exe --xfont <ordner>       (UNSICHTBAR: Text neu zeichnen durch die ganze Kette - Testbild mit Text, Läufe, Ausschnitt, Filter, Veralten; BMP und xfont-bericht.txt im Ordner)
//   lupenprobe.exe --zeiger-probe <ordner> (UNSICHTBAR: eigene Vektorzeiger bei 1/4/8/16-fach auf Weiß/Schwarz/invertiert + alter Bildweg als PNG, uebersicht.txt)
//   lupenprobe.exe --textneu-zeit <ordner>
//                                           (UNSICHTBAR: Zusatzzeit des Neuzeichnens je Bild auf der Grafikkarte, 3840x2160 Offscreen, 60 Läufe; schreibt textneu-zeit.csv)
//   lupenprobe.exe --leerlauf <sekunden>  (Lupe starten, NICHTS anfassen - auch die Maus nicht - und die Prozessorzeit
//                                           des eigenen Prozesses messen: "Leerlauf: X % eines Kerns, Y Bilder gezeichnet")
//   lupenprobe.exe [--ausnahme l,o,r,u]... [--ansicht art,anteil] [--sekunden n]
//                                       (Bedienung von Hand mit Strg+Alt+Taste; --ausnahme bis 16 Mal, Desktop-Pixel;
//                                        --ansicht 0..4 und Anteil 0.2..0.8; --sekunden beendet die Lupe selbst nach n s)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include <dwmapi.h>
#include <cstring>
#include "lupenmaschine.h"

static void ausgabe(const wchar_t* fmt, ...)
{
	wchar_t w[1024];
	va_list va;
	va_start(va, fmt);
	_vsnwprintf(w, 1023, fmt, va);
	va_end(va);
	w[1023] = 0;
	char u[4096];
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof u, nullptr, nullptr);
	if (n > 1) {
		DWORD g;
		HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
		if (!WriteFile(h, u, (DWORD)(n - 1), &g, nullptr)) fwrite(u, 1, n - 1, stdout);
	}
}

static void startFehler(int hr)
{
	ausgabe(L"Die Lupe konnte nicht starten. Fehlercode: 0x%08X\n", (unsigned)hr);
}

static std::wstring ohneSchraegstrich(std::wstring s)
{
	while (!s.empty() && (s.back() == L'\\' || s.back() == L'/')) s.pop_back();
	return s;
}

static int selbsttest(const wchar_t* ordner)
{
	CreateDirectoryW(ordner, nullptr);
	int r = lm_selbsttest(ordner);
	if (r == 0) ausgabe(L"Selbsttest: alles gut.\n");
	else if (r > 0) ausgabe(L"Selbsttest: %d Prüfung(en) fehlgeschlagen.\n", r);
	else ausgabe(L"Selbsttest: Fehler beim Aufbau, Fehlercode 0x%08X\n", (unsigned)r);
	return r;
}

// wartet ms Millisekunden und bewegt dabei die Maus im Kreis um die Bildschirmmitte.
// Seit dem Leerlauf-Umbau zeichnet die Maschine nur noch bei Änderungen; damit der Messlauf weiter die volle Rate misst,
// bewegt sich die Maus hier etwa jede Millisekunde (jede Runde ein neues Mausbild, Present gibt den 60-Hz-Takt vor).
static void kreisen(int ms, double& winkel)
{
	int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
	double cx = b / 2.0, cy = h / 2.0, rad = (b < h ? b : h) / 4.0;
	// Hochaufloesender Zeitgeber (ab Windows 10 1803): echte 1-ms-Schritte, auch wenn die Systemuhr sonst 15,6 ms tickt.
	static HANDLE zeitgeber = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
	LARGE_INTEGER anfang, frequenz; QueryPerformanceCounter(&anfang); QueryPerformanceFrequency(&frequenz);
	const LONGLONG ende = anfang.QuadPart + frequenz.QuadPart * ms / 1000;
	LARGE_INTEGER jetzt = anfang, vorher = anfang;
	while (jetzt.QuadPart < ende) {
		winkel += 0.03 * double(jetzt.QuadPart - vorher.QuadPart) * 1000.0 / double(frequenz.QuadPart) / 16.0; // wie früher: 0,03 je 16 ms
		vorher = jetzt;
		SetCursorPos((int)(cx + rad * std::cos(winkel)), (int)(cy + rad * std::sin(winkel)));
		if (zeitgeber) { LARGE_INTEGER f; f.QuadPart = -10000; SetWaitableTimer(zeitgeber, &f, 0, nullptr, nullptr, FALSE); WaitForSingleObject(zeitgeber, 20); }
		else Sleep(1);
		QueryPerformanceCounter(&jetzt);
	}
}

static int messlauf(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::wstring csvPfad = ordner + L"\\messlauf.csv";
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "zoom;glaettung;bilderJeSekunde;zeichenzeitMs;zeichenzeitMaxMs;neueInhalte;fehler;neustarts;entfaerben;presentMittelMs;presentMaxMs;abstandMaxMs;langeAbstaende;gpuMittelMs;gpuMaxMs\r\n");
	lm_setzeZeitdetail(1);

	int hr = lm_start(2.0f);
	if (hr != 0) { startFehler(hr); fclose(csv); return 1; }

	const float zooms[] = { 2, 4, 8, 16 };
	int fehler = 0;
	double winkel = 0;
	kreisen(1500, winkel); // Anlauf: Aufbau und erste Messsekunde abwarten (sonst zeigt die erste Zeile 0 Bilder/s)
	// Jede Glättung mit "Säume entfernen" an (Standard); zusätzlich die teuerste Stufe (kantenscharf) mit aus - zeigt die Kosten des Entfärbens.
	struct Lauf { int g; int entf; };
	std::vector<Lauf> laeufe;
	for (int g = 0; g < LM_GLAETTUNG_ANZAHL; g++) laeufe.push_back({ g, 1 });
	laeufe.push_back({ LM_GLAETTUNG_KANTENSCHARF, 0 });
	for (float z : zooms) {
		for (const Lauf& l : laeufe) {
			const int g = l.g;
			lm_setzeZoom(z);
			lm_setzeGlaettung(g);
			lm_setzeSchriftEntfaerben(l.entf);
			kreisen(sekunden * 1000, winkel);
			LmMesswerte m = {};
			lm_holeMesswerte(&m);
			wchar_t bild[64];
			_snwprintf(bild, 63, L"\\bild-z%d-g%d%ls.bmp", (int)z, g, l.entf ? L"" : L"-ohneEntf");
			bild[63] = 0;
			std::wstring bp = ordner + bild;
			lm_speichereBild(bp.c_str());
			kreisen(300, winkel);
			LmZeitdetail zd = {}; lm_holeZeitdetail(&zd);
			fprintf(csv, "%d;%d;%.2f;%.3f;%.3f;%llu;%d;%d;%d;%.3f;%.3f;%.3f;%d;%.3f;%.3f\r\n", (int)z, g, m.bilderJeSekunde, m.zeichenzeitMs,
				m.zeichenzeitMaxMs, (unsigned long long)m.neueInhalte, (int)m.fehler, (int)m.neustarts, l.entf, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			fflush(csv);
			ausgabe(L"Zoom %d, Glättung %d, Säume entfernen %ls: %.1f Bilder/s, Zeichenzeit %.2f ms (max %.2f), Fehler 0x%08X, Neustarts %d | Present %.2f ms (max %.1f), größter Abstand %.1f ms, Abstände > 25 ms: %d, GPU %.2f ms (max %.2f)\n",
				(int)z, g, l.entf ? L"an" : L"aus", m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs, (unsigned)m.fehler, (int)m.neustarts, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			if (m.fehler != 0) fehler = 1;
		}
	}
	lm_setzeSchriftEntfaerben(1);
	lm_stop();
	fclose(csv);
	ausgabe(L"Messlauf fertig: %ls\n", csvPfad.c_str());
	return fehler;
}

// Messlauf für Etappe A (Zoom 4 und 16, bikubisch): jede neue Funktion einzeln und zusammen; Ziel wie beim normalen Messlauf = Bildwiederholrate.
static int messlaufA(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::wstring csvPfad = ordner + L"\\messlauf-a.csv";
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "zoom;stufe;bilderJeSekunde;zeichenzeitMs;zeichenzeitMaxMs;neueInhalte;fehler;neustarts;presentMittelMs;presentMaxMs;abstandMaxMs;langeAbstaende;gpuMittelMs;gpuMaxMs\r\n");
	lm_setzeZeitdetail(1);
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); fclose(csv); return 1; }
	lm_setzeGlaettung(LM_GLAETTUNG_BIKUBISCH);
	const int bs = GetSystemMetrics(SM_CXSCREEN), bh = GetSystemMetrics(SM_CYSCREEN);
	auto neutral = [] {
		lm_setzeFilter(LM_FILTER_NORMAL); lm_setzeFarbanpassung(0, 1, 1); lm_setzeToenung(0, 0); lm_setzeZeigerFarbe(0xFFFFFFFFu, 0xFFFFFFFFu);
		lm_setzeSchreibmarke(0, 0, 0, 0); lm_setzeSchreibmarkenAussehen(0, 0xFF2020, 4);
	};
	struct Stufe { const wchar_t* name; int nr; };
	const Stufe stufen[] = { { L"Grundlage (alles neutral)", 0 }, { L"Farbanpassung und Tönung", 1 }, { L"smarte Invertierung", 2 },
		{ L"smart + Farbanpassung + Tönung", 3 }, { L"Schreibmarke Rahmen + Zeigerfarbe", 4 }, { L"Zeiger-Finder läuft", 5 }, { L"alles zusammen", 6 } };
	int fehler = 0; double winkel = 0;
	kreisen(1500, winkel);
	for (float z : { 4.0f, 16.0f }) {
		for (const Stufe& st : stufen) {
			neutral();
			lm_setzeZoom(z);
			if (st.nr == 1 || st.nr == 3 || st.nr == 6) { lm_setzeFarbanpassung(0.1f, 1.3f, 1.2f); lm_setzeToenung(0xFFE0B0, 0.4f); }
			if (st.nr == 2 || st.nr == 3 || st.nr == 6) lm_setzeFilter(LM_FILTER_SMART);
			if (st.nr == 4 || st.nr == 6) {
				lm_setzeSchreibmarkenAussehen(3, 0xFF2020, 4); lm_setzeSchreibmarke(bs / 2, bh / 2, bs / 2 + 2, bh / 2 + 24); lm_setzeZeigerFarbe(0xFFFF00, 0x000000);
			}
			kreisen(500, winkel);
			if (st.nr == 5 || st.nr == 6) lm_zeigerFinden(sekunden * 1000 > 5000 ? 5000 : sekunden * 1000);
			kreisen(sekunden * 1000, winkel);
			LmMesswerte m = {};
			lm_holeMesswerte(&m);
			if (z == 4.0f) {
				wchar_t bild[64]; _snwprintf(bild, 63, L"\\bild-a-%d.bmp", st.nr); bild[63] = 0;
				std::wstring bp = ordner + bild; lm_speichereBild(bp.c_str());
				kreisen(300, winkel);
			}
			LmZeitdetail zd = {}; lm_holeZeitdetail(&zd);
			fprintf(csv, "%d;%d;%.2f;%.3f;%.3f;%llu;%d;%d;%.3f;%.3f;%.3f;%d;%.3f;%.3f\r\n", (int)z, st.nr, m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs,
				(unsigned long long)m.neueInhalte, (int)m.fehler, (int)m.neustarts, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			fflush(csv);
			ausgabe(L"Zoom %d, %ls: %.1f Bilder/s, Zeichenzeit %.2f ms (max %.2f), Fehler 0x%08X, Neustarts %d | Present %.2f ms (max %.1f), größter Abstand %.1f ms, Abstände > 25 ms: %d, GPU %.2f ms (max %.2f)\n",
				(int)z, st.name, m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs, (unsigned)m.fehler, (int)m.neustarts, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			if (m.fehler != 0) fehler = 1;
		}
	}
	neutral();
	lm_stop();
	fclose(csv);
	ausgabe(L"Messlauf A fertig: %ls\n", csvPfad.c_str());
	return fehler;
}

// Messlauf für Etappe B (Zoom 4 und 16, bikubisch, Maus kreist): Vollbild als Bezug, Linse, Zeile, Übersicht, Einfrieren, Mausrad-Haken an.
static int messlaufB(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::wstring csvPfad = ordner + L"\\messlauf-b.csv";
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "zoom;stufe;bilderJeSekunde;zeichenzeitMs;zeichenzeitMaxMs;neueInhalte;fehler;neustarts;presentMittelMs;presentMaxMs;abstandMaxMs;langeAbstaende;gpuMittelMs;gpuMaxMs\r\n");
	lm_setzeZeitdetail(1);
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); fclose(csv); return 1; }
	lm_setzeGlaettung(LM_GLAETTUNG_BIKUBISCH);
	{ // Der Shader-Aufbau braucht einige Sekunden: erst messen, wenn Bilder kommen
		const ULONGLONG t0 = GetTickCount64(); LmMesswerte mw{};
		while (GetTickCount64() - t0 < 90000) { lm_holeMesswerte(&mw); if (mw.bilder > 0) break; Sleep(50); }
	}
	struct Stufe { const wchar_t* name; int nr; };
	const Stufe stufen[] = { { L"Vollbild (Bezug)", 0 }, { L"Lupenfenster 40 %", 1 }, { L"Zeilenlupe 20 %", 2 }, { L"Übersicht (Vollbild)", 3 },
		{ L"Vollbild eingefroren (Bild live)", 4 }, { L"Lupenfenster 40 % + Mausrad-Haken", 5 }, { L"Vollbild + Mausrad-Haken", 6 } };
	int fehler = 0; double winkel = 0;
	kreisen(1500, winkel);
	for (float z : { 4.0f, 16.0f }) {
		for (const Stufe& st : stufen) {
			lm_einfrieren(0); lm_uebersicht(0); lm_setzeRadZoom(0);
			lm_setzeAnsicht(st.nr == 1 || st.nr == 5 ? 5 : st.nr == 2 ? 6 : 0, st.nr == 2 ? 0.2f : 0.4f);
			lm_setzeZoom(z);
			if (st.nr == 3) lm_uebersicht(1);
			if (st.nr == 4) lm_einfrieren(1);
			if (st.nr == 5 || st.nr == 6) lm_setzeRadZoom(1);
			kreisen(800, winkel);
			kreisen(sekunden * 1000, winkel);
			LmMesswerte m = {};
			lm_holeMesswerte(&m);
			LmZeitdetail zd = {}; lm_holeZeitdetail(&zd);
			fprintf(csv, "%d;%d;%.2f;%.3f;%.3f;%llu;%d;%d;%.3f;%.3f;%.3f;%d;%.3f;%.3f\r\n", (int)z, st.nr, m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs,
				(unsigned long long)m.neueInhalte, (int)m.fehler, (int)m.neustarts, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			fflush(csv);
			ausgabe(L"Zoom %d, %ls: %.1f Bilder/s, Zeichenzeit %.2f ms (max %.2f), Fehler 0x%08X, Neustarts %d | Present %.2f ms (max %.1f), größter Abstand %.1f ms, Abstände > 25 ms: %d, GPU %.2f ms (max %.2f)\n",
				(int)z, st.name, m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs, (unsigned)m.fehler, (int)m.neustarts, zd.presentMittelMs, zd.presentMaxMs, zd.abstandMaxMs, (int)zd.langeAbstaende, zd.gpuMittelMs, zd.gpuMaxMs);
			if (m.fehler != 0) fehler = 1;
		}
	}
	lm_einfrieren(0); lm_uebersicht(0); lm_setzeRadZoom(0); lm_setzeAnsicht(0, 0.5f);
	kreisen(500, winkel);
	lm_stop();
	fclose(csv);
	ausgabe(L"Messlauf B fertig: %ls\n", csvPfad.c_str());
	return fehler;
}

// ---------- Startzeit ----------
// Kindprozess: --startzeit-lauf <ausdatei> <zwischenspeicherOrdner> <unsichtbar|sichtbar>
static int startzeitLauf(const wchar_t* ausDatei, const wchar_t* shaderOrdner, bool sichtbar)
{
	lm_setzeShaderOrdner(shaderOrdner);
	char text[2048]; text[0] = 0;
	if (!sichtbar) {
		double a[5] = {};
		const int r = lm_messeStart(a, 3840, 2160);
		_snprintf(text, sizeof text, "fehler=%d\ngeraet=%.1f\nschlank=%.1f\nerstesBild=%.1f\nvoll=%.1f\nkantenscharfBild=%.1f\n", r, a[4], a[0], a[1], a[2], a[3]);
	} else {
		const int hr = lm_start(4.0f);
		if (hr != 0) { _snprintf(text, sizeof text, "fehler=%d\n", hr); }
		else {
			lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF); // beste Stufe anfordern: vollMs zeigt, wann sie wirklich da ist
			LmStartzeiten z = {};
			const ULONGLONG t0 = GetTickCount64();
			while (GetTickCount64() - t0 < 90000) { lm_holeStartzeiten(&z); if (z.vollMs >= 0 && z.ersteBildMs >= 0) break; Sleep(20); }
			lm_holeStartzeiten(&z);
			lm_stop();
			_snprintf(text, sizeof text, "fehler=0\nschlank=%.1f\nerstesBild=%.1f\nvoll=%.1f\nuebersetzt=%d\nvonPlatte=%d\nausSpeicher=%d\n", z.schlankMs, z.ersteBildMs, z.vollMs, (int)z.uebersetzt, (int)z.vonPlatte, (int)z.ausSpeicher);
		}
	}
	text[sizeof text - 1] = 0;
	FILE* f = _wfopen(ausDatei, L"wb");
	if (!f) return 1;
	fwrite(text, 1, strlen(text), f); fclose(f);
	return 0;
}

static double wertAus(const std::string& t, const char* name)
{
	const std::string schluessel = std::string(name) + "=";
	size_t p = t.find(schluessel);
	if (p == std::string::npos) return -1;
	return atof(t.c_str() + p + schluessel.size());
}

static void ordnerLeeren(const std::wstring& ordner)
{
	WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((ordner + L"\\*").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return;
	do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((ordner + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(h, &fd));
	FindClose(h);
}

static int zaehleDateien(const std::wstring& ordner)
{
	int n = 0; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((ordner + L"\\*.cso").c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) return 0;
	do { n++; } while (FindNextFileW(h, &fd));
	FindClose(h);
	return n;
}

static int startzeit(const wchar_t* ordnerRoh, bool sichtbarMessen)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	const std::wstring shader = ordner + L"\\shader-zwischenspeicher";
	CreateDirectoryW(shader.c_str(), nullptr);
	wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
	FILE* csv = _wfopen((ordner + L"\\startzeit.csv").c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei startzeit.csv kann nicht geschrieben werden.\n"); return 1; }
	fprintf(csv, "modus;lauf;sichtbar;geraetMs;schlankMs;erstesBildMs;volleQualitaetMs;kantenscharfBildMs;uebersetzt;vonPlatte;ausSpeicher;dateien\r\n");
	int fehler = 0;
	struct Modus { const wchar_t* name; bool alt; bool leeren; int laeufe; };
	const Modus modi[] = { { L"alt (vorher: alles nacheinander, ohne Zwischenspeicher)", true, true, 1 }, { L"kalt (Zwischenspeicher leer)", false, true, 3 }, { L"warm (Zwischenspeicher gefüllt)", false, false, 3 } };
	for (int sicht = 0; sicht < (sichtbarMessen ? 2 : 1); sicht++) {
		for (const Modus& m : modi) {
			for (int lauf = 1; lauf <= m.laeufe; lauf++) {
				if (m.leeren) ordnerLeeren(shader);
				const std::wstring aus = ordner + L"\\startzeit-lauf.txt";
				DeleteFileW(aus.c_str());
				SetEnvironmentVariableW(L"FREIELUPE_SHADER_SYNC", m.alt ? L"1" : nullptr);
				std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --startzeit-lauf \"" + aus + L"\" \"" + shader + L"\" " + (sicht ? L"sichtbar" : L"unsichtbar");
				STARTUPINFOW si{ sizeof si }; PROCESS_INFORMATION pi{};
				std::vector<wchar_t> kz(cmd.begin(), cmd.end()); kz.push_back(0);
				if (!CreateProcessW(nullptr, kz.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { ausgabe(L"Kindprozess startet nicht.\n"); fehler = 1; continue; }
				const DWORD w = WaitForSingleObject(pi.hProcess, 240000);
				if (w != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 1); fehler = 1; }
				CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
				std::string t; { FILE* f = _wfopen(aus.c_str(), L"rb"); if (f) { char b[2048]; size_t n = fread(b, 1, sizeof b - 1, f); b[n] = 0; t = b; fclose(f); } }
				if (t.empty() || wertAus(t, "fehler") != 0) { ausgabe(L"%ls Lauf %d: FEHLER (%hs)\n", m.name, lauf, t.c_str()); fehler = 1; continue; }
				const int dateien = zaehleDateien(shader);
				fprintf(csv, "%ls;%d;%d;%.1f;%.1f;%.1f;%.1f;%.1f;%.0f;%.0f;%.0f;%d\r\n", m.name, lauf, sicht, wertAus(t, "geraet"), wertAus(t, "schlank"), wertAus(t, "erstesBild"), wertAus(t, "voll"),
					wertAus(t, "kantenscharfBild"), wertAus(t, "uebersetzt"), wertAus(t, "vonPlatte"), wertAus(t, "ausSpeicher"), dateien);
				fflush(csv);
				ausgabe(L"%ls | %ls Lauf %d: schlanke Shader %.0f ms, erstes Bild %.0f ms, volle Qualität %.0f ms, erstes kantenscharf-Bild %.0f ms (Dateien im Zwischenspeicher: %d)\n",
					sicht ? L"SICHTBAR" : L"unsichtbar", m.name, lauf, wertAus(t, "schlank"), wertAus(t, "erstesBild"), wertAus(t, "voll"), wertAus(t, "kantenscharfBild"), dateien);
			}
		}
	}
	SetEnvironmentVariableW(L"FREIELUPE_SHADER_SYNC", nullptr);
	fclose(csv);
	ausgabe(L"Startzeit-Messung fertig: %ls\\startzeit.csv\n", ordner.c_str());
	return fehler;
}

// Unsichtbare GPU-Messung (kein Fenster, keine Maus): lm_messeGpu
static int gpuzeit(const wchar_t* ordnerRoh)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::vector<char> puffer(1 << 16, 0);
	const int r = lm_messeGpu(puffer.data(), (int)puffer.size(), 3840, 2160);
	if (r != 0) { ausgabe(L"GPU-Messung fehlgeschlagen: 0x%08X\n", (unsigned)r); return 1; }
	FILE* f = _wfopen((ordner + L"\\gpuzeit.csv").c_str(), L"wb");
	if (f) { fwrite(puffer.data(), 1, strlen(puffer.data()), f); fclose(f); }
	ausgabe(L"%hs", puffer.data());
	return 0;
}

// Schwache Hardware nachstellen und messen (UNSICHTBAR: kein Fenster, keine Maus, keine Tasten): lm_messeSchwach.
// Läufe: Grafikkarte 11_0 (Vergleich), Software-Grafik WARP 11_0 / 10_1 / 10_0 (alte Grafikkarte ohne Shader-Modell 5), Grafikkarte auf 10_0 begrenzt - je 1920x1080 und 3840x2160.
// Ergebnis: schwach.csv im Ordner. Läuft mit niedriger Priorität, damit ein sichtbarer Test nebenher nicht gestört wird.
// Aufruf: lupenprobe.exe --schwach-messung <ordner> [hw|warp|fl10|alles] [zeitgrenze je Fall in Sekunden]
static int schwachMessung(const wchar_t* ordnerRoh, const wchar_t* welche, int grenzeS)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
	struct Lauf { int art, stufe, B, H; const wchar_t* gruppe; };
	const Lauf laeufe[] = {
		{ 0, 0, 1920, 1080, L"hw" }, { 0, 0, 3840, 2160, L"hw" },
		{ 1, 0, 1920, 1080, L"warp" }, { 1, 0, 3840, 2160, L"warp" },
		{ 1, 0xA100, 1920, 1080, L"fl10" }, { 1, 0xA100, 3840, 2160, L"fl10" },
		{ 1, 0xA000, 1920, 1080, L"fl10" }, { 1, 0xA000, 3840, 2160, L"fl10" },
		{ 0, 0xA000, 1920, 1080, L"fl10" }, { 0, 0xA000, 3840, 2160, L"fl10" },
	};
	FILE* csv = _wfopen((ordner + L"\\schwach.csv").c_str(), L"wb");
	if (!csv) { ausgabe(L"Kann schwach.csv nicht anlegen.\n"); return 1; }
	bool kopf = false; int fehler = 0;
	std::vector<char> puffer(1 << 18, 0);
	for (const Lauf& l : laeufe) {
		if (wcscmp(welche, L"alles") != 0 && wcscmp(welche, l.gruppe) != 0) continue;
		ausgabe(L"Messung: %ls, Feature-Level-Grenze %04X, %dx%d ...\n", l.art ? L"WARP" : L"Grafikkarte", l.stufe, l.B, l.H);
		memset(puffer.data(), 0, puffer.size());
		const int r = lm_messeSchwach(puffer.data(), (int)puffer.size(), l.B, l.H, l.art, l.stufe, grenzeS * 1000);
		if (r != 0) { ausgabe(L"  fehlgeschlagen: 0x%08X\n", (unsigned)r); fehler++; continue; }
		const char* text = puffer.data();
		if (kopf) { const char* z = strstr(text, "\r\n"); if (z) text = z + 2; }   // Kopfzeile nur einmal
		kopf = true;
		fwrite(text, 1, strlen(text), csv); fflush(csv);
		ausgabe(L"%hs", puffer.data());
	}
	fclose(csv);
	ausgabe(L"Schwach-Messung fertig: %ls\\schwach.csv\n", ordner.c_str());
	return fehler ? 1 : 0;
}

// Unsichtbare Gesamtprobe "Text neu zeichnen": lm_textNeuProbe
static int xfontProbe(const wchar_t* ordnerRoh)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	const int r = lm_textNeuProbe(ordner.c_str());
	if (r < 0) { ausgabe(L"Text-neu-Probe: Fehler beim Aufbau, Code 0x%08X\n", (unsigned)r); return 1; }
	if (r == 0) ausgabe(L"Text-neu-Probe: alle Stufen wie erwartet (BMP in %s)\n", ordner.c_str());
	else ausgabe(L"Text-neu-Probe: %d Stufe(n) nicht wie erwartet.\n", r);
	return r == 0 ? 0 : 1;
}

// Unsichtbare Zeitmessung "Text neu zeichnen" auf der echten Grafikkarte: lm_messeTextNeu
static int textNeuZeit(const wchar_t* ordnerRoh)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::vector<char> puffer(1 << 16, 0);
	const int r = lm_messeTextNeu(puffer.data(), (int)puffer.size(), 3840, 2160);
	if (r != 0) { ausgabe(L"Text-neu-Zeitmessung fehlgeschlagen: 0x%08X\n", (unsigned)r); return 1; }
	FILE* f = _wfopen((ordner + L"\\textneu-zeit.csv").c_str(), L"wb");
	if (f) { fwrite(puffer.data(), 1, strlen(puffer.data()), f); fclose(f); }
	ausgabe(L"%hs", puffer.data());
	return 0;
}

// Leerlauf-Last: Lupe starten, nichts bewegen, Prozessorzeit (Kernel + Benutzer) des eigenen Prozesses messen.
static double prozessSekunden()
{
	FILETIME c, e, k, u;
	if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return 0;
	auto s = [](FILETIME f) { return double((((unsigned long long)f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
	return s(k) + s(u);
}

static int leerlauf(int sekunden)
{
	int hr = lm_start(2.0f);
	if (hr != 0) { startFehler(hr); return 1; }
	Sleep(1500); // Aufbau und erstes Bild abwarten
	LmMesswerte m0 = {}; lm_holeMesswerte(&m0);
	const double cpu0 = prozessSekunden();
	const ULONGLONG t0 = GetTickCount64();
	Sleep((DWORD)sekunden * 1000);
	const double cpu1 = prozessSekunden();
	const double dauer = double(GetTickCount64() - t0) / 1000.0;
	LmMesswerte m1 = {}; lm_holeMesswerte(&m1);
	lm_stop();
	ausgabe(L"Leerlauf: %.2f %% eines Kerns, %llu Bilder gezeichnet (in %.1f s)\n",
		100.0 * (cpu1 - cpu0) / dauer, (unsigned long long)(m1.bilder - m0.bilder), dauer);
	return m1.fehler != 0 ? 1 : 0;
}

// ---------- Etappe B: echter Fenstertest (eigener Prozess, beendet sich selbst) ----------
//   lupenprobe.exe --etappe-b-test <ordner>
// Prüft mit der echten Lupe: Linse und Zeile folgen der Maus, Einfrieren hält sie an, Übersicht (Rahmen, Verlassen), Rahmen-Pixel,
// Mausrad-Zoom (Modifikatoren, Schlucken) und die Zeit, die der Maushaken je Mausereignis kostet.
static void warte(int ms)
{
	const ULONGLONG ende = GetTickCount64() + (ULONGLONG)ms;
	do {
		MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
		Sleep(5);
	} while (GetTickCount64() < ende);
}

struct Bmp { int b = 0, h = 0; std::vector<unsigned> px; };
static bool liesBmp(const std::wstring& pfad, Bmp& aus)
{
	FILE* f = _wfopen(pfad.c_str(), L"rb");
	if (!f) return false;
	unsigned char kopf[54];
	if (fread(kopf, 1, 54, f) != 54) { fclose(f); return false; }
	int b = *(int*)(kopf + 18), h = *(int*)(kopf + 22);
	const bool oben = h < 0; if (oben) h = -h;
	aus.b = b; aus.h = h; aus.px.assign((size_t)b * h, 0);
	for (int y = 0; y < h; y++) {
		const int zeile = oben ? y : h - 1 - y;
		if (fread(&aus.px[(size_t)zeile * b], 4, b, f) != (size_t)b) { fclose(f); return false; }
	}
	fclose(f);
	return true;
}

// Rahmen aus Magenta (0xFF00FF): kleinstes Rechteck, das alle Magenta-Pixel enthält; n = Anzahl
struct Kasten { int l = 1 << 30, o = 1 << 30, r = -1, u = -1; size_t n = 0; };
static Kasten magentaKasten(const Bmp& b)
{
	Kasten k;
	for (int y = 0; y < b.h; y++) for (int x = 0; x < b.b; x++)
		if ((b.px[(size_t)y * b.b + x] & 0xFFFFFF) == 0xFF00FF) { k.n++; if (x < k.l) k.l = x; if (x > k.r) k.r = x; if (y < k.o) k.o = y; if (y > k.u) k.u = y; }
	return k;
}

static HWND g_radFenster = nullptr; static int g_radNachrichten = 0;
static LRESULT CALLBACK radFensterProzedur(HWND h, UINT m, WPARAM w, LPARAM l)
{
	if (m == WM_MOUSEWHEEL) { g_radNachrichten++; return 0; }
	return DefWindowProcW(h, m, w, l);
}

static void taste(WORD vk, bool unten)
{
	INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = vk; i.ki.dwFlags = unten ? 0 : KEYEVENTF_KEYUP;
	SendInput(1, &i, sizeof i);
	// Warten, bis der Tastenzustand wirklich gilt (NVDAs Tastatur-Haken kann die Taste kurz aufhalten) - sonst ist der Test unzuverlässig.
	const ULONGLONG ende = GetTickCount64() + 2000;
	while (GetTickCount64() < ende && (((GetAsyncKeyState(vk) & 0x8000) != 0) != unten)) Sleep(5);
}
static void rad(int delta)
{
	INPUT i{}; i.type = INPUT_MOUSE; i.mi.dwFlags = MOUSEEVENTF_WHEEL; i.mi.mouseData = (DWORD)delta;
	SendInput(1, &i, sizeof i);
}
// Ein Mausrad-Ruck mit genau diesen Modifikatoren (Strg, Alt). Vorher warten, bis niemand sonst (z. B. der Benutzer am selben PC)
// eine Umschalt-, Strg-, Alt- oder Win-Taste hält - sonst stimmt die Prüfung "genau diese Modifikatoren" nicht.
static void radMit(bool strg, bool alt, int delta)
{
	auto frei = [] { for (int vk : { VK_SHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN }) if (GetAsyncKeyState(vk) & 0x8000) return false; return true; };
	const ULONGLONG ende = GetTickCount64() + 8000;
	while (!frei() && GetTickCount64() < ende) warte(20);
	if (!frei()) { ausgabe(L"       (Modifikatortaste von jemand anderem gehalten - dieser Tastendruck wird NICHT gesendet)\n"); return; }
	if (strg) taste(VK_CONTROL, true);
	if (alt) taste(VK_MENU, true);
	warte(60);
	rad(delta); warte(250);
	if (alt) taste(VK_MENU, false);
	if (strg) taste(VK_CONTROL, false);
	warte(200);
}

static void tastenLoesen();
static int etappeBTest(const wchar_t* ordnerRoh)
{
	struct TastenAufraeumen { ~TastenAufraeumen() { tastenLoesen(); } } tastenAufraeumen; // egal wie der Test endet: nichts bleibt gedrückt
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	int fehler = 0, gesamt = 0;
	auto pruefe = [&](bool ok, const wchar_t* was) { gesamt++; if (!ok) fehler++; ausgabe(L"%ls %ls\n", ok ? L"OK     " : L"FEHLER ", was); };
	const int SB = GetSystemMetrics(SM_CXSCREEN), SH = GetSystemMetrics(SM_CYSCREEN);
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); return 1; }
	{ // Der Shader-Aufbau braucht einige Sekunden: auf das erste gezeichnete Bild warten (bis 90 s), sonst kommen die Prüfungen zu früh.
		const ULONGLONG t0 = GetTickCount64(); LmMesswerte mw{};
		while (GetTickCount64() - t0 < 90000) { lm_holeMesswerte(&mw); if (mw.bilder > 0) break; warte(50); }
		ausgabe(L"       Erstes Bild nach %llu ms (Bilder %llu)\n", (unsigned long long)(GetTickCount64() - t0 + 150), (unsigned long long)mw.bilder);
	}
	warte(500);
	// Das Lupenfenster dieses Prozesses (nicht das einer anderen Lupe, z. B. des installierten Add-ons im NVDA-Prozess).
	auto fenster = [&]() -> HWND {
		struct Suche { HWND treffer = nullptr; } s;
		EnumWindows([](HWND h, LPARAM l) -> BOOL {
			DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
			wchar_t klasse[64] = {}; GetClassNameW(h, klasse, 63);
			if (pid == GetCurrentProcessId() && wcscmp(klasse, L"FreieLupeProbe") == 0) { ((Suche*)l)->treffer = h; return FALSE; }
			return TRUE; }, (LPARAM)&s);
		return s.treffer;
	};
	auto rect = [&] { RECT r{}; GetWindowRect(fenster(), &r); return r; };
	auto beiMaus = [&](int x, int y, int ms = 350) { SetCursorPos(x, y); warte(ms); };
	auto nahe = [](int a, int b, int tol) { return std::abs(a - b) <= tol; };
	auto bild = [&](const wchar_t* name, Bmp& b) { std::wstring p = ordner + L"\\" + name; DeleteFileW(p.c_str()); lm_speichereBild(p.c_str()); warte(500); return liesBmp(p, b); };
	lm_setzeZoom(4.0f);

	// --- Lupenfenster (Linse) 40 % ---
	lm_setzeAnsicht(5, 0.4f);
	{
		const ULONGLONG t0 = GetTickCount64();
		while (GetTickCount64() - t0 < 5000) { RECT q = rect(); if (q.right - q.left < SB) break; warte(20); }
		ausgabe(L"       Linse: Fenster hat sich nach %llu ms verkleinert\n", (unsigned long long)(GetTickCount64() - t0));
		{ LmMesswerte mw{}; lm_holeMesswerte(&mw); ausgabe(L"       Bilder %llu, Fehler 0x%08X, aktiv %d, Bildschirm %d x %d\n", (unsigned long long)mw.bilder, (unsigned)mw.fehler, lm_aktiv(), (int)mw.breite, (int)mw.hoehe); }
		warte(300);
		RECT r = rect();
		const int b = r.right - r.left, h = r.bottom - r.top;
		ausgabe(L"       Linse: Fenster (%d, %d, %d, %d), Bildschirm %d x %d\n", (int)r.left, (int)r.top, (int)r.right, (int)r.bottom, SB, SH);
		pruefe(nahe(b, int(SB * 0.4f + 0.5f), 1) && nahe(h, int(SH * 0.4f + 0.5f), 1), L"Linse: Fenster hat 40 % von Breite und Höhe des Bildschirms");
		pruefe(b < SB && h < SH, L"Linse: das Fenster ist kleiner als der Bildschirm (Rest bleibt 1:1 frei)");
		beiMaus(SB / 2, SH / 2);
		r = rect(); pruefe(nahe((r.left + r.right) / 2, SB / 2, 2) && nahe((r.top + r.bottom) / 2, SH / 2, 2), L"Linse: Maus in der Bildschirmmitte -> Fenster um die Maus zentriert");
		beiMaus(SB / 4, SH / 4);
		r = rect(); pruefe(nahe((r.left + r.right) / 2, SB / 4, 2) && nahe((r.top + r.bottom) / 2, SH / 4, 2), L"Linse: folgt der Maus (Maus bei einem Viertel)");
		beiMaus(5, 5);
		r = rect(); pruefe(r.left == 0 && r.top == 0, L"Linse: Maus in der Ecke -> Fenster bleibt ganz im Bildschirm (0, 0)");
		beiMaus(SB - 5, SH - 5);
		r = rect(); pruefe(r.right == SB && r.bottom == SH, L"Linse: Maus in der rechten unteren Ecke -> Fenster rechts unten bündig");
		// Gegenprobe: das Fenster ist nicht immer am selben Ort
		pruefe(rect().left != 0, L"Gegenprobe Linse: das Fenster bewegt sich wirklich (nicht mehr bei 0)");
		// Rahmen und Bildinhalt (Belegbild aus der Lupe selbst)
		beiMaus(SB / 2, SH / 2, 500);
		Bmp b1;
		if (bild(L"linse.bmp", b1)) {
			const Kasten k = magentaKasten(b1);
			pruefe(b1.b == b - 0 && k.l == 0 && k.o == 0 && k.r == b1.b - 1 && k.u == b1.h - 1, L"Linse: Rahmen aus Magenta liegt genau am Rand des Fensters");
			const size_t ring = (size_t)b1.b * b1.h - (size_t)(b1.b - 4) * (b1.h - 4);
			pruefe(k.n >= ring && k.n < ring + ring / 2, L"Linse: Rahmen ist 2 Pixel breit (Magenta-Pixel: Rand plus höchstens ein paar Zufallstreffer)");
		} else pruefe(false, L"Linse: Belegbild gespeichert und lesbar");
	}
	// --- Einfrieren ---
	{
		beiMaus(SB / 2, SH / 2);
		const RECT vorher = rect();
		lm_einfrieren(1); warte(150);
		beiMaus(SB / 5, SH / 5, 500);
		const RECT eingefroren = rect();
		pruefe(EqualRect(&vorher, &eingefroren) != 0, L"Einfrieren: die Linse bleibt stehen, obwohl die Maus woanders ist");
		beiMaus(SB / 3, SH / 3, 500);
		{ const RECT jetzt = rect(); pruefe(EqualRect(&vorher, &jetzt) != 0, L"Einfrieren: bleibt auch bei weiterer Mausbewegung stehen"); }
		LmMesswerte m0{}; lm_holeMesswerte(&m0); warte(600); LmMesswerte m1{}; lm_holeMesswerte(&m1);
		pruefe(m1.neueInhalte >= m0.neueInhalte && m1.fehler == 0, L"Einfrieren: die Lupe läuft weiter ohne Fehler (Bild bleibt live)");
		lm_einfrieren(0); warte(500);
		const RECT danach = rect();
		pruefe(nahe((danach.left + danach.right) / 2, SB / 3, 2) && nahe((danach.top + danach.bottom) / 2, SH / 3, 2), L"Einfrieren aus: die Linse springt zur Maus und folgt wieder");
		pruefe(!EqualRect(&vorher, &danach), L"Gegenprobe Einfrieren: nach dem Lösen ist das Fenster nicht mehr am eingefrorenen Ort");
	}
	// --- Zeilenlupe 20 % ---
	lm_setzeAnsicht(6, 0.2f); warte(800);
	{
		beiMaus(SB / 2, SH / 3, 500);
		RECT r = rect();
		pruefe(r.left == 0 && r.right == SB && nahe(r.bottom - r.top, int(SH * 0.2f + 0.5f), 1), L"Zeile: volle Breite, Höhe 20 % des Bildschirms");
		pruefe(nahe((r.top + r.bottom) / 2, SH / 3, 2), L"Zeile: senkrecht um die Maus");
		beiMaus(SB / 2, SH * 2 / 3, 500);
		r = rect(); pruefe(nahe((r.top + r.bottom) / 2, SH * 2 / 3, 2) && r.left == 0 && r.right == SB, L"Zeile: folgt der Maus senkrecht und bleibt voll breit");
		Bmp b2;
		if (bild(L"zeile.bmp", b2)) { const Kasten k = magentaKasten(b2); pruefe(k.l == 0 && k.o == 0 && k.r == b2.b - 1 && k.u == b2.h - 1, L"Zeile: Rahmen am Rand des Streifens"); }
		else pruefe(false, L"Zeile: Belegbild lesbar");
	}
	// --- Übersicht im Vollbild ---
	lm_setzeAnsicht(0, 0.5f); warte(800); lm_setzeZoom(4.0f);
	{
		const int mx = SB * 3 / 5, my = SH * 2 / 5;
		beiMaus(mx, my, 500);
		lm_uebersicht(1); warte(500);
		Bmp u1; Kasten k1;
		if (bild(L"uebersicht1.bmp", u1)) {
			k1 = magentaKasten(u1);
			const int soll = SB / 4;
			pruefe(u1.b == SB && nahe(k1.r - k1.l + 1, soll, 2) && nahe(k1.u - k1.o + 1, SH / 4, 2), L"Übersicht: Rahmen hat 1/4 der Bildschirmgröße (Zoom 4)");
			pruefe(nahe((k1.l + k1.r) / 2, mx, 2) && nahe((k1.o + k1.u) / 2, my, 2), L"Übersicht: der Rahmen ist um die Maus zentriert");
		} else pruefe(false, L"Übersicht: Belegbild lesbar");
		beiMaus(SB / 5, SH / 5, 500);
		Bmp u2; Kasten k2;
		if (bild(L"uebersicht2.bmp", u2)) {
			k2 = magentaKasten(u2);
			pruefe(nahe((k2.l + k2.r) / 2, SB / 5, 2) && nahe((k2.o + k2.u) / 2, SH / 5, 2), L"Übersicht: der Rahmen folgt der Maus");
			pruefe(k2.l != k1.l && k2.o != k1.o, L"Gegenprobe Übersicht: der Rahmen steht jetzt woanders als vorher");
		} else pruefe(false, L"Übersicht: zweites Belegbild lesbar");
		// Verlassen: Maus springt dorthin, wo die Lupe den Rahmen-Ausschnitt zeigt; Zoom bleibt
		const float z0 = lm_holeZoom();
		const int vx = std::max(0, std::min(SB / 5 - SB / 8, SB - SB / 4)), vy = std::max(0, std::min(SH / 5 - SH / 8, SH - SH / 4));
		lm_uebersicht(0); warte(600);
		POINT p{}; GetCursorPos(&p);
		const float f = 1.0f - 1.0f / z0;
		const int sollX = int(std::floor(vx / f + 0.5f)), sollY = int(std::floor(vy / f + 0.5f));
		pruefe(z0 == 4.0f && lm_holeZoom() == 4.0f, L"Übersicht aus: der Zoom bleibt 4");
		pruefe(nahe(p.x, sollX, 2) && nahe(p.y, sollY, 2), L"Übersicht aus: die Maus liegt dort, wo die Lupe genau den Rahmen-Ausschnitt zeigt");
		pruefe(!(nahe(p.x, SB / 5, 2) && nahe(p.y, SH / 5, 2)), L"Gegenprobe Übersicht aus: die Maus ist nicht einfach an der alten Stelle geblieben");
		Bmp u3;
		if (bild(L"uebersicht3.bmp", u3)) pruefe(magentaKasten(u3).n == 0, L"Übersicht aus: kein Rahmen mehr im Bild"); else pruefe(false, L"Übersicht aus: Belegbild lesbar");
		// Die Ansicht springt bei einer kleinen Mausbewegung nicht zurück: Lupe zeigt weiter diesen Ausschnitt (Messwerte ohne Fehler)
		LmMesswerte m{}; lm_holeMesswerte(&m); pruefe(m.fehler == 0, L"Übersicht: keine Fehler in den Messwerten");
	}
	// --- Mausrad-Zoom ---
	{
		WNDCLASSEXW wc{ sizeof(wc) }; wc.lpfnWndProc = radFensterProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeRadTest";
		RegisterClassExW(&wc);
		g_radFenster = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Radtest", WS_POPUP | WS_VISIBLE, 40, 40, 200, 200, nullptr, nullptr, wc.hInstance, nullptr);
		lm_setzeAnsicht(5, 0.2f); warte(600); // Linse klein: das Testfenster soll nicht überdeckt werden (Linse ist ohnehin durchklickbar)
		lm_setzeZoom(4.0f); lm_setzeRadZoom(1); warte(300); // Strg
		SetCursorPos(100, 100); warte(300);
		g_radNachrichten = 0;
		float z = lm_holeZoom();
		radMit(true, false, 120);
		pruefe(std::fabs(lm_holeZoom() - z * 1.25f) < 0.001f, L"Mausrad: Strg+Rad vor -> Zoom mal 1,25 (4 -> 5)");
		pruefe(g_radNachrichten == 0, L"Mausrad: das Ereignis wurde geschluckt (das Fenster darunter bekam es nicht)");
		z = lm_holeZoom();
		radMit(true, false, -120);
		pruefe(std::fabs(lm_holeZoom() - z / 1.25f) < 0.001f, L"Mausrad: Strg+Rad zurück -> Zoom durch 1,25 (5 -> 4)");
		z = lm_holeZoom(); g_radNachrichten = 0;
		radMit(false, false, 120);
		pruefe(lm_holeZoom() == z && g_radNachrichten == 1, L"Gegenprobe Mausrad: ohne Strg ändert sich der Zoom nicht, das Fenster darunter bekommt das Rad");
		g_radNachrichten = 0; radMit(true, true, 120);
		pruefe(lm_holeZoom() == z && g_radNachrichten == 1, L"Gegenprobe Mausrad: Strg+Alt passt nicht zur Einstellung \"nur Strg\" -> kein Zoom, Rad geht durch");
		lm_setzeRadZoom(3); warte(200);
		z = lm_holeZoom();
		g_radNachrichten = 0; radMit(true, true, 120);
		pruefe(std::fabs(lm_holeZoom() - z * 1.25f) < 0.001f && g_radNachrichten == 0, L"Mausrad: Einstellung Strg+Alt -> Strg+Alt+Rad zoomt");
		z = lm_holeZoom();
		g_radNachrichten = 0; radMit(true, false, 120);
		pruefe(lm_holeZoom() == z && g_radNachrichten == 1, L"Gegenprobe Mausrad: bei Einstellung Strg+Alt zoomt Strg allein nicht");
		lm_setzeRadZoom(0); warte(200);
		z = lm_holeZoom(); g_radNachrichten = 0;
		radMit(true, false, 120);
		pruefe(lm_holeZoom() == z && g_radNachrichten == 1, L"Mausrad aus (Maske 0): Strg+Rad ändert nichts, der Haken ist weg");
		// Zeit je Mausereignis mit und ohne Haken (SendInput kehrt erst zurück, wenn der Low-Level-Haken das Ereignis verarbeitet hat)
		auto messeBewegung = [&](int n) {
			LARGE_INTEGER f, a, e; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
			for (int i = 0; i < n; i++) { INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = MOUSEEVENTF_MOVE; in.mi.dx = (i & 1) ? 1 : -1; in.mi.dy = 0; SendInput(1, &in, sizeof in); }
			QueryPerformanceCounter(&e);
			return 1e6 * double(e.QuadPart - a.QuadPart) / double(f.QuadPart) / n;
		};
		SetCursorPos(600, 600); warte(200);
		const double ohneHaken = messeBewegung(1500);
		lm_setzeRadZoom(1); warte(300);
		const double mitHaken = messeBewegung(1500);
		lm_setzeRadZoom(0); warte(200);
		ausgabe(L"       Zeit je Mausereignis (SendInput): ohne Haken %.1f us, mit Haken %.1f us\n", ohneHaken, mitHaken);
		pruefe(mitHaken < ohneHaken + 500.0, L"Maushaken: kostet je Mausereignis weniger als 0,5 ms mehr (keine spürbare Mausverzögerung)");
		// Leerlauf mit Haken: Maus still, nichts passiert -> der Haken darf weder Rechenzeit noch Bilder kosten
		lm_setzeAnsicht(0, 0.5f); warte(1500);
		auto leerlaufWerte = [&](int ms, double& cpuProzent, unsigned long long& bilder) {
			warte(500);
			LmMesswerte a{}, b{}; lm_holeMesswerte(&a);
			const double c0 = prozessSekunden(); const ULONGLONG t0 = GetTickCount64();
			warte(ms);
			const double c1 = prozessSekunden(); const double dauer = double(GetTickCount64() - t0) / 1000.0;
			lm_holeMesswerte(&b);
			cpuProzent = 100.0 * (c1 - c0) / dauer; bilder = (unsigned long long)(b.bilder - a.bilder);
		};
		double cpuOhne = 0, cpuMit = 0; unsigned long long bilderOhne = 0, bilderMit = 0;
		SetCursorPos(900, 700); lm_setzeRadZoom(0); leerlaufWerte(3000, cpuOhne, bilderOhne);
		lm_setzeRadZoom(1); leerlaufWerte(3000, cpuMit, bilderMit); lm_setzeRadZoom(0);
		ausgabe(L"       Leerlauf 3 s (Vollbild, Maus still): ohne Haken %.2f %% eines Kerns, %llu Bilder; mit Haken %.2f %%, %llu Bilder\n", cpuOhne, bilderOhne, cpuMit, bilderMit);
		// (Auf einem Bildschirm, der sich selbst bewegt - Uhr, Animationen -, kommen auch ohne Haken viele Bilder; verglichen wird darum mit und ohne Haken.)
		pruefe(bilderMit <= bilderOhne + bilderOhne / 5 + 3, L"Maushaken stört die Leerlauf-Logik nicht: bei stiller Maus kommen mit Haken nicht mehr Bilder als ohne");
		pruefe(cpuMit < cpuOhne * 1.5 + 3.0, L"Maushaken kostet im Leerlauf keine Rechenzeit (höchstens anderthalbmal so viel plus 3 Punkte wie ohne Haken - die Messung schwankt, weil sich der Bildschirm laufend ändert)");
		DestroyWindow(g_radFenster);
	}
	// --- Dauertest: viele Wechsel zwischen den Ansichtsarten (Flip- und Blt-Kette wechseln dabei) - kein Hänger, es kommen immer wieder Bilder ---
	{
		const int folge[] = { 5, 0, 6, 0, 5, 6, 1, 0, 5, 0, 6, 3, 0, 5, 6, 0, 2, 5, 0, 6, 0, 4, 0 };
		int haenger = 0, wechsel = 0;
		for (int art : folge) {
			lm_setzeAnsicht(art, art == 6 ? 0.2f : 0.4f);
			LmMesswerte a{}, b{}; lm_holeMesswerte(&a);
			warte(900);
			lm_holeMesswerte(&b);
			SetCursorPos(SB / 2 + (wechsel % 5) * 40, SH / 2); // Maus bewegen: die Lupe zeichnet dabei sicher
			warte(300);
			LmMesswerte c{}; lm_holeMesswerte(&c);
			wechsel++;
			if (c.bilder <= a.bilder || c.fehler != 0 || fenster() == nullptr) { haenger++; ausgabe(L"       Wechsel auf Ansicht %d: Bilder %llu -> %llu, Fehler 0x%08X\n", art, (unsigned long long)a.bilder, (unsigned long long)c.bilder, (unsigned)c.fehler); }
		}
		pruefe(haenger == 0, L"Dauertest: 23 Wechsel zwischen Vollbild, Lupenfenster, Zeilenlupe und angedockt ohne Hänger und ohne Fehler");
	}
	lm_setzeRadZoom(0);
	lm_einfrieren(0); lm_uebersicht(0);
	lm_setzeAnsicht(0, 0.5f); warte(500);
	lm_stop();
	pruefe(fenster() == nullptr, L"Aufräumen: nach lm_stop gibt es kein Lupenfenster mehr");
	{ RECT w{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &w, 0);
	  pruefe(w.right - w.left == SB && w.left == 0, L"Aufräumen: Arbeitsbereich des Bildschirms ist wieder voll breit (keine AppBar übrig)"); }
	ausgabe(L"Etappe-B-Test: %d von %d Prüfungen bestanden.\n", gesamt - fehler, gesamt);
	return fehler;
}

enum { HK_PLUS = 1, HK_MINUS, HK_PLUS2, HK_MINUS2, HK_FILTER, HK_GLAETTUNG, HK_ZEIGER, HK_BILD, HK_ENTF, HK_ENDE };

struct Optionen {
	std::vector<int32_t> ausnahmen; // je vier Werte
	int ansichtArt = 0; float ansichtAnteil = 0.5f;
	int sekunden = 0;
};

static int vonHand(const Optionen& opt)
{
	float zoom = 3.0f;
	int hr = lm_start(zoom);
	if (hr != 0) { startFehler(hr); return 1; }
	if (!opt.ausnahmen.empty()) lm_setzeAusnahmen(opt.ausnahmen.data(), (int)(opt.ausnahmen.size() / 4));
	if (opt.ansichtArt != 0) lm_setzeAnsicht(opt.ansichtArt, opt.ansichtAnteil);

	const UINT mod = MOD_CONTROL | MOD_ALT | MOD_NOREPEAT;
	struct { int id; UINT vk; } tasten[] = {
		{ HK_PLUS, VK_OEM_PLUS }, { HK_MINUS, VK_OEM_MINUS }, { HK_PLUS2, VK_ADD }, { HK_MINUS2, VK_SUBTRACT },
		{ HK_FILTER, 'F' }, { HK_GLAETTUNG, 'G' }, { HK_ZEIGER, 'Z' }, { HK_BILD, 'P' }, { HK_ENTF, 'E' }, { HK_ENDE, 'Q' } };
	for (auto& t : tasten)
		if (!RegisterHotKey(nullptr, t.id, mod, t.vk))
			ausgabe(L"Hinweis: Strg+Alt+Taste %u ist schon belegt (Fehler %lu).\n", t.vk, GetLastError());

	ausgabe(L"Lupe läuft bei %.2f-fach.\n"
		L"Strg+Alt+Plus/Minus: Zoom, F: Filter, G: Glättung (0 aus, 1 bilinear, 2 bikubisch, 3 kantenscharf), E: Säume entfernen an/aus,\n"
		L"Z: Zeigergröße, P: Bild speichern, Q: beenden.\n", zoom);

	ausgabe(L"Angeschlossene Bildschirme: %d\n", lm_holeBildschirmAnzahl());
	int filter = 0, glaettung = 0, zeigerNr = 0, entf = 1;
	const float zeiger[] = { 1.0f, 1.5f, 2.0f, 0.0f };
	SetTimer(nullptr, 1, 2000, nullptr);
	const ULONGLONG ende = opt.sekunden > 0 ? GetTickCount64() + (ULONGLONG)opt.sekunden * 1000 : 0;
	MSG msg;
	bool weiter = true;
	while (weiter && GetMessageW(&msg, nullptr, 0, 0) > 0) {
		if (msg.message == WM_TIMER) {
			if (ende && GetTickCount64() >= ende) { weiter = false; continue; }
			LmMesswerte m = {};
			lm_holeMesswerte(&m);
			ausgabe(L"%.1f Bilder/s | Zeichenzeit %.2f ms (max %.2f) | neue Inhalte %llu | Fehler 0x%08X | Neustarts %d | Zoom %.2f\n",
				m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs, (unsigned long long)m.neueInhalte,
				(unsigned)m.fehler, (int)m.neustarts, lm_holeZoom());
		} else if (msg.message == WM_HOTKEY) {
			switch ((int)msg.wParam) {
			case HK_PLUS: case HK_PLUS2:
				zoom = lm_holeZoom() * 1.25f; if (zoom > 64.0f) zoom = 64.0f;
				lm_setzeZoom(zoom); ausgabe(L"Zoom %.2f\n", zoom); break;
			case HK_MINUS: case HK_MINUS2:
				zoom = lm_holeZoom() / 1.25f; if (zoom < 1.0f) zoom = 1.0f;
				lm_setzeZoom(zoom); ausgabe(L"Zoom %.2f\n", zoom); break;
			case HK_FILTER:
				filter = (filter + 1) % LM_FILTER_ANZAHL; lm_setzeFilter(filter); ausgabe(L"Filter %d\n", filter); break;
			case HK_GLAETTUNG: {
				glaettung = (glaettung + 1) % LM_GLAETTUNG_ANZAHL; lm_setzeGlaettung(glaettung);
				const wchar_t* namen[] = { L"aus", L"bilinear", L"bikubisch", L"kantenscharf" };
				ausgabe(L"Glättung %d (%ls)\n", glaettung, glaettung < 4 ? namen[glaettung] : L"?"); break; }
			case HK_ENTF:
				entf = !entf; lm_setzeSchriftEntfaerben(entf); ausgabe(L"Säume entfernen %ls\n", entf ? L"an" : L"aus"); break;
			case HK_ZEIGER:
				zeigerNr = (zeigerNr + 1) % 4; lm_setzeZeigerGroesse(zeiger[zeigerNr]);
				if (zeiger[zeigerNr] == 0) ausgabe(L"Eigener Zeiger aus\n"); else ausgabe(L"Zeigergröße %.1f\n", zeiger[zeigerNr]);
				break;
			case HK_BILD: {
				wchar_t temp[MAX_PATH], pfad[MAX_PATH + 64];
				GetTempPathW(MAX_PATH, temp);
				SYSTEMTIME t; GetLocalTime(&t);
				_snwprintf(pfad, MAX_PATH + 63, L"%lsfreie-lupe-%02d%02d%02d.bmp", temp, t.wHour, t.wMinute, t.wSecond);
				pfad[MAX_PATH + 63] = 0;
				lm_speichereBild(pfad);
				ausgabe(L"Bild wird gespeichert: %ls\n", pfad);
				break; }
			case HK_ENDE: weiter = false; break;
			}
		} else {
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}
	KillTimer(nullptr, 1);
	for (auto& t : tasten) UnregisterHotKey(nullptr, t.id);
	Sleep(300);
	lm_stop();
	ausgabe(L"Lupe beendet.\n");
	return 0;
}

// Sicherheitsnetz für jeden Test, der Tasten drückt: alle Modifikatoren (links und rechts) loslassen, auch wenn ein Lauf abgebrochen wurde.
static void tastenLoesen()
{
	for (int vk : { VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT })
		keybd_event((BYTE)vk, 0, KEYEVENTF_KEYUP, 0);
}

// ---------- Mausrad-Test: an/aus/an (Fehler vom 25.10.: nach "aus" und wieder "an" zoomte Strg+Rad nicht mehr) ----------
//   lupenprobe.exe --rad-test <ordner>   (echte Lupe; KEINE Tastendrücke: lm_testRadModifikatoren gibt die Modifikatoren vor, nur ein Rad-Ruck per SendInput)
// Das Muster aus dem NVDA: Einstellungen speichern ruft lm_setzeZoom, lm_setzeAnsicht und lm_setzeRadZoom (auch mit unverändertem Wert).
static int radTest(const wchar_t*)
{
	int fehler = 0, gesamt = 0;
	auto pruefe = [&](bool ok, const std::wstring& was) { gesamt++; if (!ok) fehler++; ausgabe(L"%ls %ls\n", ok ? L"OK     " : L"FEHLER ", was.c_str()); };
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); return 1; }
	warte(800);
	WNDCLASSEXW wc{ sizeof(wc) }; wc.lpfnWndProc = radFensterProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeRadTest2";
	RegisterClassExW(&wc);
	g_radFenster = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"Radtest", WS_POPUP | WS_VISIBLE, 40, 40, 200, 200, nullptr, nullptr, wc.hInstance, nullptr);
	lm_setzeAnsicht(5, 0.2f); warte(500);
	SetCursorPos(100, 100); warte(200);
	lm_testRadModifikatoren(1); // "Strg gedrückt", ohne die Taste anzufassen
	const float basis = 4.0f;
	auto wheel = [&](int delta) { g_radNachrichten = 0; rad(delta); warte(150); };
	auto zoomt = [&]() { lm_setzeZoom(basis); wheel(120); const bool ok = std::fabs(lm_holeZoom() - basis * 1.25f) < 0.001f && g_radNachrichten == 0; if (!ok) ausgabe(L"       (Zoom %.3f statt %.3f, Fenster bekam %d Rad-Nachrichten)\n", lm_holeZoom(), basis * 1.25f, g_radNachrichten); return ok; };
	auto zoomtNicht = [&]() { lm_setzeZoom(basis); wheel(120); const bool ok = lm_holeZoom() == basis && g_radNachrichten == 1; if (!ok) ausgabe(L"       (Zoom %.3f statt %.3f, Fenster bekam %d Rad-Nachrichten)\n", lm_holeZoom(), basis, g_radNachrichten); return ok; };
	auto an = [&](int m) { lm_setzeRadZoom(m); warte(100); };
	// Genau das Speichern der Einstellungsseite im NVDA (Reihenfolge wie _wendeEinstellungenAn)
	auto speichern = [&](int m) { lm_setzeZoom(basis); lm_setzeAnsicht(5, 0.2f); lm_setzeRadZoom(m); warte(300); };
	an(1);  pruefe(zoomt(), L"Rad an (1): Rad zoomt");
	speichern(0); pruefe(zoomtNicht(), L"Speichern mit aus (0): Rad zoomt nicht, Fenster darunter bekommt das Rad");
	speichern(1); pruefe(zoomt(), L"Speichern mit wieder an (1): Rad zoomt");
	speichern(1); pruefe(zoomt(), L"Speichern mit gleichem Wert (1, 1): Rad zoomt weiter");
	speichern(1); speichern(1); pruefe(zoomt(), L"Noch zweimal Speichern mit 1: Rad zoomt weiter");
	for (int i = 0; i < 4; i++) {
		speichern(0); const bool a = zoomtNicht(); speichern(1); const bool b = zoomt();
		pruefe(a && b, L"Wechsel " + std::to_wstring(i + 2) + L" (Speichern 0, dann 1): aus -> nicht, an -> zoomt");
	}
	speichern(0); speichern(0); pruefe(zoomtNicht(), L"Zweimal Speichern mit aus (0, 0): kein Zoom");
	speichern(1); pruefe(zoomt(), L"Danach an (1): zoomt");
	an(0); an(1); pruefe(zoomt(), L"Nur Abgleich: aus und sofort an ohne Pause (0, 1): zoomt");
	for (int i = 0; i < 20; i++) { lm_setzeRadZoom(0); lm_setzeRadZoom(1); lm_setzeRadZoom(1); }
	warte(100); pruefe(zoomt(), L"20 x (0, 1, 1) ohne Pause: zoomt");
	for (int i = 0; i < 20; i++) { lm_setzeRadZoom(1); lm_setzeRadZoom(0); }
	warte(100); pruefe(zoomtNicht(), L"20 x (1, 0) ohne Pause: Ende aus -> zoomt nicht");
	an(1); pruefe(zoomt(), L"Wieder an: zoomt");
	// Ruhe zwischen aus und an wie im echten Gebrauch (der Benutzer braucht Sekunden)
	speichern(0); warte(3000); speichern(1); warte(2000); pruefe(zoomt(), L"Nach 3 s aus und 2 s an: zoomt");
	// Maske 3 (Strg+Alt) bei vorgegebenem "nur Strg gedrückt": zoomt nicht; bei vorgegebenem Strg+Alt: zoomt
	an(3); pruefe(zoomtNicht(), L"Maske 3, \"nur Strg gedrückt\": zoomt nicht");
	lm_testRadModifikatoren(3); pruefe(zoomt(), L"Maske 3, \"Strg+Alt gedrückt\": zoomt");
	lm_testRadModifikatoren(1); an(1); pruefe(zoomt(), L"Zurück auf Maske 1: zoomt");
	an(0);
	// lm_stop / lm_start mit Maske: Haken wird neu gesetzt
	an(1); lm_stop(); lm_start(4.0f); warte(800); lm_setzeAnsicht(5, 0.2f); SetCursorPos(100, 100); warte(200);
	pruefe(zoomt(), L"Maske 1 gesetzt, Lupe neu gestartet (lm_stop, lm_start): zoomt");
	an(0); lm_stop();
	lm_testRadModifikatoren(-1);
	DestroyWindow(g_radFenster);
	ausgabe(L"\nRad-Test: %d von %d Prüfungen OK.\n", gesamt - fehler, gesamt);
	return fehler ? 1 : 0;
}

// ---------- Hänger-Test: Schutz gegen eine eingefrorene Lupe (KEINE Tastendrücke; echtes Fenster; ca. 40 s) ----------
//   lupenprobe.exe --haenger-test <ordner>
// Löst einen Hänger künstlich aus (lm_testHaenger: der Zeichenfaden schläft 5 s) und prüft: das Fenster wird binnen 2 s unsichtbar, die AppBar ist abgemeldet
// (Arbeitsbereich zurück), nach dem Hänger kommt alles wieder; lm_stop während des Hängers kehrt in unter 3 s zurück und das Fenster ist weg.
// Im Leerlauf (nichts wird gezeichnet) darf nie etwas verschwinden.
static HWND eigenesLupenfenster()
{
	struct Suche { HWND treffer = nullptr; } s;
	EnumWindows([](HWND h, LPARAM l) -> BOOL {
		DWORD pid = 0; GetWindowThreadProcessId(h, &pid);
		wchar_t klasse[64] = {}; GetClassNameW(h, klasse, 63);
		if (pid == GetCurrentProcessId() && wcscmp(klasse, L"FreieLupeProbe") == 0) { ((Suche*)l)->treffer = h; return FALSE; }
		return TRUE; }, (LPARAM)&s);
	return s.treffer;
}
// Ist das Fenster für den Benutzer zu sehen? (sichtbar, nicht ganz durchsichtig)
static bool fensterSichtbar(HWND h)
{
	if (!h || !IsWindow(h) || !IsWindowVisible(h)) return false;
	COLORREF k = 0; BYTE a = 255; DWORD f = 0;
	if (GetLayeredWindowAttributes(h, &k, &a, &f) && (f & LWA_ALPHA) && a == 0) return false;
	return true;
}
static int arbeitsbereichHoehe() { RECT r{}; SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0); return r.bottom - r.top; }

static int haengerTest(const wchar_t*)
{
	int fehler = 0, gesamt = 0;
	auto pruefe = [&](bool ok, const std::wstring& was) { gesamt++; if (!ok) fehler++; ausgabe(L"%ls %ls\n", ok ? L"OK     " : L"FEHLER ", was.c_str()); };
	auto fehlerWert = [] { LmMesswerte m{}; lm_holeMesswerte(&m); return m.fehler; };
	// Wartet bis zu ms, bis bedingung gilt; Rückgabe: gebrauchte Zeit in ms oder -1.
	auto bis = [&](int ms, auto bedingung) -> long long { const ULONGLONG t0 = GetTickCount64(); while (GetTickCount64() - t0 < (ULONGLONG)ms) { if (bedingung()) return (long long)(GetTickCount64() - t0); warte(10); } return bedingung() ? (long long)(GetTickCount64() - t0) : -1; };
	const int bereich0H = arbeitsbereichHoehe();
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); return 1; }
	{ const ULONGLONG t0 = GetTickCount64(); LmMesswerte mw{}; while (GetTickCount64() - t0 < 90000) { lm_holeMesswerte(&mw); if (mw.bilder > 0) break; warte(50); } }
	warte(300);
	HWND f = eigenesLupenfenster();
	pruefe(f != nullptr && fensterSichtbar(f), L"Start: Lupenfenster da und sichtbar");
	// Angedockt unten (Streifen 25 %): der Arbeitsbereich wird kleiner
	lm_setzeAnsicht(4, 0.25f);
	pruefe(bis(5000, [&] { return arbeitsbereichHoehe() < bereich0H - 50; }) >= 0, L"Angedockt unten: Arbeitsbereich ist kleiner geworden (AppBar angemeldet)");
	warte(500);
	f = eigenesLupenfenster();
	const int haengerVorher = lm_holeHaengerAnzahl();

	// --- Gegenprobe: 4 s Leerlauf (nichts ändert sich, nichts wird gezeichnet): nie versteckt ---
	{
		bool immerSichtbar = true; const ULONGLONG t0 = GetTickCount64();
		while (GetTickCount64() - t0 < 4000) { if (!fensterSichtbar(eigenesLupenfenster())) immerSichtbar = false; warte(20); }
		pruefe(immerSichtbar && lm_holeHaengerAnzahl() == haengerVorher && fehlerWert() == 0, L"Gegenprobe: 4 s Leerlauf (es wird absichtlich nichts gezeichnet) - Fenster bleibt sichtbar, Wächter greift nicht ein, kein Fehler");
	}

	// --- Hänger 5 s ---
	lm_testHaenger(5000);
	const ULONGLONG tHang = GetTickCount64();
	const long long bisWeg = bis(2000, [&] { return !fensterSichtbar(f); });
	ausgabe(L"       Fenster unsichtbar nach %lld ms\n", bisWeg);
	pruefe(bisWeg >= 0 && bisWeg <= 2000, L"Hänger: Fenster wird innerhalb von 2 s unsichtbar (gemessen ab dem Auslösen)");
	pruefe(bis(1000, [&] { return fehlerWert() == LM_FEHLER_HAENGER; }) >= 0, L"Hänger: der Fehler steht in den Messwerten (LM_FEHLER_HAENGER)");
	pruefe(bis(1500, [&] { return arbeitsbereichHoehe() >= bereich0H - 2; }) >= 0, L"Hänger: AppBar ist abgemeldet, der Arbeitsbereich ist wieder voll");
	pruefe(lm_haengt() == 1 && lm_holeHaengerAnzahl() == haengerVorher + 1, L"Hänger: lm_haengt() = 1, Zähler +1");
	// Das Fenster bleibt während des Hängers weg (Gegenprobe: nicht nur kurz)
	{
		bool blieb = true;
		while (GetTickCount64() - tHang < 4000) { if (fensterSichtbar(f)) blieb = false; warte(20); }
		pruefe(blieb, L"Hänger: das Fenster bleibt bis fast zum Ende des Hängers unsichtbar");
	}
	// Erholung: der Faden läuft wieder
	const long long bisDa = bis(6000, [&] { return fensterSichtbar(eigenesLupenfenster()); });
	ausgabe(L"       Fenster wieder sichtbar nach %llu ms ab Auslösen\n", (unsigned long long)(GetTickCount64() - tHang));
	pruefe(bisDa >= 0, L"Nach dem Hänger: das Fenster ist wieder sichtbar");
	pruefe(bis(2000, [&] { return fehlerWert() == 0 && lm_haengt() == 0; }) >= 0, L"Nach dem Hänger: Fehler wieder 0");
	pruefe(bis(5000, [&] { return arbeitsbereichHoehe() < bereich0H - 50; }) >= 0, L"Nach dem Hänger: die AppBar ist wieder angemeldet (Arbeitsbereich kleiner)");
	pruefe(lm_aktiv() == 1, L"Nach dem Hänger: die Lupe läuft weiter");

	// --- Ein kurzer Hänger unter der Grenze (1 s) darf nichts verstecken (Gegenprobe) ---
	{
		const int vor = lm_holeHaengerAnzahl(); bool immerSichtbar = true;
		lm_testHaenger(1000);
		const ULONGLONG t0 = GetTickCount64(); while (GetTickCount64() - t0 < 2500) { if (!fensterSichtbar(eigenesLupenfenster())) immerSichtbar = false; warte(20); }
		pruefe(immerSichtbar && lm_holeHaengerAnzahl() == vor, L"Gegenprobe: ein Hänger von nur 1 s (unter der Grenze 1,5 s) versteckt nichts");
	}

	// --- lm_stop während eines Hängers ---
	lm_setzeAnsicht(0, 0.5f); warte(800); f = eigenesLupenfenster();
	lm_testHaenger(5000); warte(300);
	const ULONGLONG ts = GetTickCount64();
	lm_stop();
	const ULONGLONG dt = GetTickCount64() - ts;
	ausgabe(L"       lm_stop während des Hängers kehrte nach %llu ms zurück\n", (unsigned long long)dt);
	pruefe(dt < 3000, L"lm_stop während eines Hängers kehrt in unter 3 s zurück");
	pruefe(!fensterSichtbar(f) && !fensterSichtbar(eigenesLupenfenster()), L"lm_stop während eines Hängers: das Lupenfenster ist weg (unsichtbar), der Bildschirm ist frei");
	pruefe(lm_aktiv() == 0 && arbeitsbereichHoehe() >= bereich0H - 2, L"lm_stop während eines Hängers: Lupe meldet aus, Arbeitsbereich voll");
	const int busy = lm_start(4.0f);
	pruefe(busy == (int)HRESULT_FROM_WIN32(ERROR_BUSY) && lm_aktiv() == 0, L"lm_start, solange der abgekoppelte Faden noch hängt: wird abgelehnt (ERROR_BUSY), kein zweites Fenster");
	// Der abgekoppelte Faden wacht auf, räumt selbst auf; danach geht ein Neustart
	int neu = -1; const ULONGLONG tn = GetTickCount64();
	while (GetTickCount64() - tn < 12000) { warte(250); neu = lm_start(4.0f); if (neu == 0) break; }
	pruefe(neu == 0 && lm_aktiv() == 1, L"Nach dem Aufwachen des alten Fadens: lm_start klappt wieder");
	if (neu == 0) { const ULONGLONG t0 = GetTickCount64(); LmMesswerte mw{}; while (GetTickCount64() - t0 < 60000) { lm_holeMesswerte(&mw); if (mw.bilder > 0) break; warte(50); } }
	pruefe(fensterSichtbar(eigenesLupenfenster()) && fehlerWert() == 0, L"Neustart: Fenster sichtbar, kein Fehler");

	// --- Gegenprobe: lm_stop ohne Hänger ist schnell und sauber ---
	{
		const ULONGLONG t1 = GetTickCount64(); lm_stop(); const ULONGLONG d1 = GetTickCount64() - t1;
		ausgabe(L"       lm_stop ohne Hänger: %llu ms\n", (unsigned long long)d1);
		pruefe(d1 < 1500 && eigenesLupenfenster() == nullptr && lm_aktiv() == 0, L"Gegenprobe: lm_stop ohne Hänger kehrt schnell zurück, das Fenster ist zerstört");
	}
	ausgabe(L"\nHänger-Test: %d von %d Prüfungen OK.\n", gesamt - fehler, gesamt);
	return fehler ? 1 : 0;
}

// ---------- Teilungs-Test: Griff der Bildschirmteilung (SICHTBAR, bewegt die ECHTE Maus - nur laufen lassen, wenn der PC frei ist) ----------
//   lupenprobe.exe --teilung-test <ordner>
// Lupe mit Ansicht 2 (rechts, 50 %) starten, Teilung an, Griff (Fensterklasse FreieLupeGriff) suchen, Ziehen mit SetCursorPos + SendInput nachstellen,
// Anteil per lm_holeTeilung prüfen, Bild per lm_speichereBild (teilung-ziehen.bmp), Bericht teilung-bericht.txt im Ordner.
static HWND griffFenster() { return FindWindowW(L"FreieLupeGriff", nullptr); }
static void mausTaste(DWORD flag)
{
	INPUT in{}; in.type = INPUT_MOUSE; in.mi.dwFlags = flag;
	SendInput(1, &in, sizeof(INPUT));
}
// Zieht mit gedrückter Taste vom Punkt (x0, y0) nach (x1, y1) in Schritten von höchstens 12 Pixeln (je 15 ms).
static void mausZiehen(int x0, int y0, int x1, int y1)
{
	SetCursorPos(x0, y0); warte(120);
	mausTaste(MOUSEEVENTF_LEFTDOWN); warte(120);
	const int n = std::max(1, std::max(abs(x1 - x0), abs(y1 - y0)) / 12);
	for (int i = 1; i <= n; i++) { SetCursorPos(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n); warte(15); }
	warte(150);
}
static int teilungTest(const wchar_t* ordnerW)
{
	std::wstring ordner = ohneSchraegstrich(ordnerW);
	CreateDirectoryW(ordner.c_str(), nullptr);
	FILE* bericht = _wfopen((ordner + L"\\teilung-bericht.txt").c_str(), L"wb");
	int fehler = 0, gesamt = 0;
	auto pruefe = [&](bool ok, const std::wstring& was) {
		gesamt++; if (!ok) fehler++;
		ausgabe(L"%ls %ls\n", ok ? L"OK     " : L"FEHLER ", was.c_str());
		if (bericht) { char u[1024]; WideCharToMultiByte(CP_UTF8, 0, (std::wstring(ok ? L"OK     " : L"FEHLER ") + was + L"\n").c_str(), -1, u, sizeof u, nullptr, nullptr); fputs(u, bericht); }
	};
	auto bis = [&](int ms, auto bedingung) -> bool { const ULONGLONG t0 = GetTickCount64(); while (GetTickCount64() - t0 < (ULONGLONG)ms) { if (bedingung()) return true; warte(10); } return bedingung(); };
	auto hole = [&](LmTeilung& t) { t = LmTeilung{}; t.groesse = sizeof(LmTeilung); return lm_holeTeilung(&t); };
	POINT mausVorher{}; GetCursorPos(&mausVorher);
	const int hr = lm_start(2.0f);
	if (hr != 0) { startFehler(hr); if (bericht) fclose(bericht); return 1; }
	{ const ULONGLONG t0 = GetTickCount64(); LmMesswerte mw{}; while (GetTickCount64() - t0 < 90000) { lm_holeMesswerte(&mw); if (mw.bilder > 0) break; warte(50); } }
	LmTeilung t{};
	pruefe(hole(t) == 0, L"Vollbild: lm_holeTeilung gibt 0 (keine angedockte Ansicht), kein Griff");
	pruefe(griffFenster() == nullptr, L"Vollbild, Teilung noch aus: es gibt kein Griff-Fenster");
	lm_setzeAnsicht(2, 0.5f);
	pruefe(bis(5000, [&] { return hole(t) == 1 && t.art == 2; }), L"Ansicht 2 (rechts, 50 %): lm_holeTeilung gibt 1, Seite 2");
	warte(300);
	pruefe(griffFenster() == nullptr, L"Gegenprobe: angedockt, aber Teilung noch aus - kein Griff");
	lm_setzeTeilung(1);
	HWND g = nullptr;
	pruefe(bis(3000, [&] { g = griffFenster(); return g && IsWindowVisible(g); }), L"Teilung an: das Griff-Fenster erscheint und ist sichtbar");
	if (!g) { lm_stop(); if (bericht) fclose(bericht); return 1; }
	hole(t);
	const RECT bs{ t.bildschirm[0], t.bildschirm[1], t.bildschirm[2], t.bildschirm[3] };
	RECT gr{}; GetWindowRect(g, &gr);
	ausgabe(L"       Streifen %d,%d,%d,%d  Griff %ld,%ld,%ld,%ld  Anteil %d\n", t.streifen[0], t.streifen[1], t.streifen[2], t.streifen[3], gr.left, gr.top, gr.right, gr.bottom, t.anteilPromille);
	pruefe(gr.left == t.streifen[0] && gr.right > gr.left && gr.right - gr.left >= 10 && gr.right <= t.streifen[2] && gr.top == t.streifen[1] && gr.bottom == t.streifen[3],
		L"Griff liegt INNEN am linken Rand des rechten Streifens (nie im Rest), mindestens 10 Pixel breit, ganze Höhe");
	{ LONG_PTR ex = GetWindowLongPtrW(g, GWL_EXSTYLE);
	  pruefe((ex & WS_EX_TOPMOST) && (ex & WS_EX_NOACTIVATE) && (ex & WS_EX_TOOLWINDOW), L"Griff hat die Fensterarten TOPMOST, NOACTIVATE, TOOLWINDOW"); }
	{ DWORD aff = 0; pruefe(GetWindowDisplayAffinity(g, &aff) && aff == WDA_EXCLUDEFROMCAPTURE, L"Griff ist von Bildschirmfotos ausgenommen (die Lupe vergrößert ihn nicht)"); }
	{ POINT m{ (gr.left + gr.right) / 2, (gr.top + gr.bottom) / 2 }; HWND oben = WindowFromPoint(m);
	  pruefe(oben == g, L"Am Griff-Mittelpunkt liegt der Griff obenauf (nicht das Lupenfenster)"); }

	// --- Ziehen auf 35 % ---
	const int zaehler0 = t.gezogenZaehler;
	{
		const int mx = (gr.left + gr.right) / 2, my = (gr.top + gr.bottom) / 2, versatz = mx - t.streifen[0];
		const int ziel = bs.right - int((bs.right - bs.left) * 0.35 + 0.5) + versatz;   // Linie soll bei 35 % liegen
		mausZiehen(mx, my, ziel, my);
		LmTeilung mitten{}; hole(mitten);
		pruefe(mitten.zieht == 1, L"Beim Ziehen: zieht = 1");
		mausTaste(MOUSEEVENTF_LEFTUP); warte(300);
		hole(t);
		ausgabe(L"       nach dem Ziehen: Anteil %d, Zähler %d, Streifen links %d\n", t.anteilPromille, t.gezogenZaehler, t.streifen[0]);
		pruefe(t.zieht == 0 && t.gezogenZaehler == zaehler0 + 1, L"Nach dem Loslassen: zieht = 0, gezogenZaehler +1");
		pruefe(abs(t.anteilPromille - 350) <= 10, L"Anteil nach dem Ziehen ist 350 Promille (35 %, ganze Prozent)");
		pruefe(t.anteilPromille % 10 == 0, L"Anteil ist auf ganze Prozent gerundet");
		pruefe(bis(3000, [&] { hole(t); return abs(t.streifen[0] - (bs.right - int((bs.right - bs.left) * 0.35 + 0.5))) <= 3; }), L"Die Lupe ist live gefolgt: der Streifen beginnt bei 65 % des Bildschirms");
		GetWindowRect(g, &gr);
		pruefe(gr.left == t.streifen[0], L"Der Griff ist mit dem Streifen gewandert (sitzt wieder an dessen Rand)");
		wchar_t pfad[MAX_PATH]; swprintf(pfad, MAX_PATH, L"%ls\\teilung-ziehen.bmp", ordner.c_str());
		lm_speichereBild(pfad); warte(800);
	}
	// --- kein Sprung: das Add-on setzt den gelesenen Anteil zurück ---
	{
		LmTeilung vor{}; hole(vor);
		lm_setzeAnsicht(vor.art, float(vor.anteilPromille) / 1000.0f); warte(600);
		LmTeilung nach{}; hole(nach);
		pruefe(vor.streifen[0] == nach.streifen[0] && vor.anteilPromille == nach.anteilPromille, L"lm_setzeAnsicht mit dem gelesenen Anteil lässt den Streifen nicht springen");
	}
	// --- Ziehen über die Grenze: klemmt bei 80 % ---
	{
		GetWindowRect(g, &gr);
		const int mx = (gr.left + gr.right) / 2, my = (gr.top + gr.bottom) / 2;
		mausZiehen(mx, my, bs.left + 5, my); mausTaste(MOUSEEVENTF_LEFTUP); warte(400);
		hole(t);
		pruefe(t.anteilPromille == 800, L"Ziehen bis zum linken Bildschirmrand klemmt bei 800 Promille (80 %)");
		GetWindowRect(g, &gr);
		pruefe(gr.left >= bs.left && t.zieht == 0, L"Griff liegt danach noch im Bildschirm, zieht = 0");
	}
	// --- Klick ohne Bewegung ändert nichts und zählt nicht ---
	{
		LmTeilung vor{}; hole(vor); GetWindowRect(g, &gr);
		const int mx = (gr.left + gr.right) / 2, my = (gr.top + gr.bottom) / 2;
		SetCursorPos(mx, my); warte(120); mausTaste(MOUSEEVENTF_LEFTDOWN); warte(120); mausTaste(MOUSEEVENTF_LEFTUP); warte(300);
		hole(t);
		pruefe(t.anteilPromille == vor.anteilPromille && t.gezogenZaehler == vor.gezogenZaehler && t.zieht == 0, L"Klick ohne Bewegung: Anteil und Zähler bleiben");
	}
	// --- Ansicht ohne Andocken: Griff weg, danach von selbst wieder da ---
	lm_setzeAnsicht(0, 0.5f);
	pruefe(bis(3000, [&] { return griffFenster() == nullptr; }) && hole(t) == 0, L"Vollbild-Ansicht: der Griff ist weg, lm_holeTeilung gibt 0");
	lm_setzeAnsicht(4, 0.4f);
	pruefe(bis(5000, [&] { g = griffFenster(); return g && IsWindowVisible(g) && hole(t) == 1 && t.art == 4; }), L"Ansicht 4 (unten): der Griff kommt von selbst wieder");
	if (g) { GetWindowRect(g, &gr); pruefe(gr.top == t.streifen[1] && gr.left == t.streifen[0] && gr.right == t.streifen[2] && gr.bottom - gr.top >= 10, L"Seite 4: Griff liegt oben im unteren Streifen, ganze Breite"); }
	lm_setzeTeilung(0);
	pruefe(bis(3000, [&] { return griffFenster() == nullptr; }), L"Teilung aus: der Griff ist weg");
	lm_setzeTeilung(1);
	pruefe(bis(3000, [&] { return griffFenster() != nullptr; }), L"Teilung wieder an: der Griff ist wieder da");
	lm_stop();
	pruefe(griffFenster() == nullptr && lm_aktiv() == 0, L"lm_stop: der Griff ist mit weg");
	SetCursorPos(mausVorher.x, mausVorher.y);
	ausgabe(L"\nTeilungs-Test: %d von %d Prüfungen OK.\n", gesamt - fehler, gesamt);
	if (bericht) { fprintf(bericht, "\nTeilungs-Test: %d von %d Pruefungen OK.\n", gesamt - fehler, gesamt); fclose(bericht); }
	return fehler ? 1 : 0;
}

// ---------- Takt-Messung (27.11.2026, Neubau Kern; Abnahme Bauplan Abschnitt 3) ----------
// Vollbild, kantenscharf, Zoom 4/8/12/16, Filter normal und invertiert, je <sekunden> Maus kreisend; dazu "Inhalt ändert sich ständig" (eigenes Testfenster mit
// laufendem Text, Maus steht). Je Bild aus dem Takt-Protokoll der Maschine: Present-Zeitpunkt, GPU-Zeit, Kacheln. Ergebnis takt.csv im Ordner.
// SICHTBAR: nur mit dem Wächterskript starten (probe\windows\testlauf-mit-waechter.ps1 takt-messung <ordner>).
// Protokolleintrag der Maschine von vor dem Neubau (für die Vergleichsmessung mit derselben lupenprobe)
struct LmTaktBildAlt { double presentMs, gpuMs, cpuMs; int32_t kachelnScharf, kachelnBillig, kachelnSichtbar, maxAlter, weg, reserve; };
static volatile LONG gTaktFensterLaeuft = 0;
static volatile LONG gTaktSchritte = 0;   // neu gemalte Bilder des Testfensters (seine echte Bildrate)
static volatile LONG gTaktStill = 0;      // 1: Testfenster steht (kein laufender Text)
static HWND gTaktHwnd = nullptr;
static volatile LONG gTaktTeiler = 1;   // 2: laufender Text nur in jedem 2. Takt (30 Bilder/s, Video-artig)
static volatile LONG gTaktKontrast = 0;   // 1: Farben wie im Windows-Kontrastmodus (gelbe/weiße Schrift auf Schwarz, dicke farbige Rahmen)
static LRESULT CALLBACK taktFensterProzedur(HWND h, UINT m, WPARAM w, LPARAM l)
{
	static int schritt = 0;
	if (m == WM_PAINT) {
		PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
		RECT r; GetClientRect(h, &r);
		HDC mdc = CreateCompatibleDC(dc); HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom); HGDIOBJ altB = SelectObject(mdc, bmp);
		const bool kontrast = gTaktKontrast != 0;
		FillRect(mdc, &r, (HBRUSH)GetStockObject(kontrast ? BLACK_BRUSH : WHITE_BRUSH));
		if (kontrast) { // dicke farbige Rahmen wie Bedienelemente im Kontrastmodus
			HBRUSH gruen = CreateSolidBrush(RGB(0x3F, 0xF2, 0x3F)), cyan = CreateSolidBrush(RGB(0x1A, 0xEB, 0xFF));
			for (int x = 40; x + 300 < r.right; x += 480) { RECT a{ x, 60, x + 300, 64 }, b{ x, 200, x + 300, 204 }, c{ x, 60, x + 4, 204 }, d{ x + 296, 60, x + 300, 204 }; FillRect(mdc, &a, gruen); FillRect(mdc, &b, gruen); FillRect(mdc, &c, cyan); FillRect(mdc, &d, cyan); }
			DeleteObject(gruen); DeleteObject(cyan);
		}
		static HFONT schrift = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
		HGDIOBJ altF = SelectObject(mdc, schrift); SetBkMode(mdc, TRANSPARENT);
		const int zeile = 20, versatz = (schritt * 2) % zeile;   // Text läuft 2 Pixel je Bild nach oben (wie Scrollen), dazu wechselt eine Zahl in jeder Zeile
		for (int y = -versatz, n = (schritt * 2) / zeile; y < r.bottom; y += zeile, n++) {
			wchar_t t[200]; const int len = _snwprintf(t, 199, L"Zeile %d - Der schnelle braune Fuchs springt über den faulen Hund. Bild %d, Zähler %d. Lorem ipsum dolor sit amet, consectetur adipiscing elit.", n, schritt, (n * 7919 + schritt) % 1000);
			SetTextColor(mdc, kontrast ? ((n % 3) == 0 ? RGB(0xFF, 0xFF, 0x00) : (n % 3) == 1 ? RGB(0xFF, 0xFF, 0xFF) : RGB(0x3F, 0xF2, 0x3F)) : RGB(0, 0, 0));
			for (int x = 8; x < r.right; x += 960) TextOutW(mdc, x, y, t, len > 0 ? len : 0);
		}
		BitBlt(dc, 0, 0, r.right, r.bottom, mdc, 0, 0, SRCCOPY);
		SelectObject(mdc, altF); SelectObject(mdc, altB); DeleteObject(bmp); DeleteDC(mdc);
		EndPaint(h, &ps);
		return 0;
	}
	if (m == WM_APP + 2) { static int nr = 0; HDC dc = GetDC(h); RECT r{ 0, 0, 0, 0 }; GetClientRect(h, &r); SetBkMode(dc, OPAQUE); SetBkColor(dc, RGB(255, 255, 255)); SetTextColor(dc, RGB(0, 0, 0)); TextOutW(dc, r.right / 2 - 60 + (nr++ % 6) * 12, r.bottom / 2 + 30, L"x", 1); ReleaseDC(h, dc); return 0; }   // Scharf-Messung: ein einzelner Buchstabe
	if (m == WM_APP + 1) { schritt++; InvalidateRect(h, nullptr, FALSE); UpdateWindow(h); InterlockedIncrement(&gTaktSchritte); return 0; }
	return DefWindowProcW(h, m, w, l);
}
static DWORD WINAPI taktFensterFaden(LPVOID)
{
	WNDCLASSW wc{}; wc.lpfnWndProc = taktFensterProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeTaktTest"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	RegisterClassW(&wc);
	const int b = GetSystemMetrics(SM_CXSCREEN), hh = GetSystemMetrics(SM_CYSCREEN);
	// WS_EX_TOPMOST: sonst bleibt ein Programm im Vordergrund darüber (am Laptop ein Fenster mit laufender Ausgabe: gemessen 1,3 Mio. geänderte Pixel je Bild)
	HWND h = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Takt-Messung Testfenster", WS_POPUP | WS_VISIBLE, 0, 0, b, hh, nullptr, nullptr, wc.hInstance, nullptr);
	gTaktHwnd = h;
	ShowWindow(h, 6); ShowWindow(h, 3); SetForegroundWindow(h);   // eigenes Fenster nach vorn: ShowWindow 6 dann 3
	HANDLE zeitgeber = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002, TIMER_ALL_ACCESS);
	while (gTaktFensterLaeuft) {
		MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
		static int taktZaehler = 0; taktZaehler++;
		if (!gTaktStill && (taktZaehler % int(gTaktTeiler > 0 ? gTaktTeiler : 1)) == 0) SendMessageW(h, WM_APP + 1, 0, 0);
		// im Takt des Bildschirms (DwmFlush wartet auf die nächste Zusammensetzung): vorher 16 ms Pause + Malzeit = nur 45-55 neue Bilder/s am Laptop
		static auto dwmFlush = reinterpret_cast<HRESULT(WINAPI*)()>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush")));
		if (!dwmFlush || FAILED(dwmFlush())) { if (zeitgeber) { LARGE_INTEGER f; f.QuadPart = -160000; SetWaitableTimer(zeitgeber, &f, 0, nullptr, nullptr, FALSE); WaitForSingleObject(zeitgeber, 40); } else Sleep(16); }
	}
	if (zeitgeber) CloseHandle(zeitgeber);
	DestroyWindow(h);
	return 0;
}

struct TaktWerte { int bilder = 0; double bps = 0, p50 = 0, p95 = 0, p99 = 0, maxAb = 0; int ueber25 = 0; double gpuMittel = -1, gpuMax = -1, cpuMittel = 0, kachelnJeBild = 0, billigJeBild = 0; int bisScharf = 0; int weg = 0; int disjoint = 0; int gpuProben = 0; double vorstufeKpx = 0; int gebietNeu = 0; double kK = 0, kV = 0; long long ganz = 0; double aendKpx = 0; int dxLuecken = 0, dxVerworfen = 0, dxBilder = 0; };
static TaktWerte taktAuswerten(const std::vector<LmTaktBild>& v)
{
	TaktWerte w; w.bilder = int(v.size());
	if (v.size() < 2) return w;
	std::vector<double> ab;
	for (size_t i = 1; i < v.size(); i++) ab.push_back(v[i].presentMs - v[i - 1].presentMs);
	w.bps = double(v.size() - 1) * 1000.0 / (v.back().presentMs - v.front().presentMs);
	std::vector<double> s = ab; std::sort(s.begin(), s.end());
	auto q = [&](double p) { return s[std::min(s.size() - 1, size_t(p * double(s.size() - 1) + 0.5))]; };
	w.p50 = q(0.50); w.p95 = q(0.95); w.p99 = q(0.99); w.maxAb = s.back();
	for (double a : ab) if (a > 25.0) w.ueber25++;
	double gs = 0; int gn = 0; double cs = 0, ks = 0, bs = 0;
	for (const LmTaktBild& b : v) {
		if (b.gpuMs >= 0) { gs += b.gpuMs; gn++; w.gpuMax = std::max(w.gpuMax, b.gpuMs); }
		if (b.reserve & 1) w.disjoint++; if (b.reserve & 2) w.gebietNeu++; w.kK += b.kostenKachelMs / double(v.size()); w.ganz += b.erfassungGanz; w.aendKpx += double(b.reserve2) / double(v.size()); w.kV += b.kostenVorstufeMs / double(v.size()); w.vorstufeKpx += double(b.reserve >> 2) / double(v.size()); cs += b.cpuMs; ks += b.kachelnScharf; bs += b.kachelnBillig; w.bisScharf = std::max(w.bisScharf, int(b.maxAlter)); w.weg = std::max(w.weg, int(b.weg));
	}
	{ // DXGI-Statistik: wirklich angezeigte Bilder - Lücken von 2 und mehr Bildwechseln zwischen zwei angezeigten Bildern (= ein Bild doppelt auf dem Schirm)
		// Stichproben (jedes 30. Bild): zwischen erster und letzter Stichprobe gezeigte Bilder (PresentCount) gegen Bildwechsel (PresentRefreshCount).
		// dxBilder = gezeigte Bilder, dxLuecken = Bildwechsel ohne neues Bild (= ein Bild stand doppelt auf dem Schirm), dxVerworfen = Bilder der Lupe ohne Anzeige.
		const LmTaktBild* a = nullptr; const LmTaktBild* e = nullptr; size_t ia = 0, ie = 0;
		for (size_t i = 0; i < v.size(); i++) if (v[i].dxgiPresentCount != 0) { if (!a) { a = &v[i]; ia = i; } e = &v[i]; ie = i; }
		if (a && e && e != a) {
			const int gezeigt = int(e->dxgiPresentCount - a->dxgiPresentCount), wechsel = int(e->dxgiRefreshCount - a->dxgiRefreshCount);
			w.dxBilder = gezeigt; w.dxLuecken = std::max(0, wechsel - gezeigt); w.dxVerworfen = std::max(0, int(ie - ia) - gezeigt);
		}
	}
	if (gn) w.gpuMittel = gs / gn; w.gpuProben = gn;
	w.cpuMittel = cs / double(v.size()); w.kachelnJeBild = ks / double(v.size()); w.billigJeBild = bs / double(v.size());
	return w;
}

static bool gTaktKurz = false;   // --takt-messung <ordner> <s> kurz: nur wenige Fälle (zum Ausprobieren, nicht für die Abnahme)
static int taktMessung(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	std::wstring csvPfad = ordner + L"\\takt.csv";
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "fall;zoom;filter;bilder;bilderJeSekunde;abstandP50Ms;abstandP95Ms;abstandP99Ms;abstandMaxMs;abstaendeUeber25;gpuMittelMs;gpuMaxMs;cpuMittelMs;kachelnJeBild;billigJeBild;bilderBisScharf;weg;qualitaetsStufe;fehler;gpuProben;gpuDisjoint;dxgiAngezeigt;dxgiLuecken;dxgiNieAngezeigt\r\n");
	lm_setzeZeitdetail(1);
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); fclose(csv); return 1; }
	lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
	{ wchar_t g[8]; if (GetEnvironmentVariableW(L"FREIELUPE_TAKT_GLAETTUNG", g, 8) > 0) lm_setzeGlaettung(_wtoi(g)); }   // nur zum Ausprobieren
	std::vector<LmTaktBild> puffer(32768);
	// Vergleich mit der Maschine von vor dem Neubau: deren Protokolleintrag ist kürzer (ohne Schätzungen) - erkennbar am fehlenden lm_kachelGleichheit
	const bool taktAlt = GetProcAddress(GetModuleHandleW(L"lupenmaschine.dll"), "lm_kachelGleichheit") == nullptr;
	if (taktAlt) ausgabe(L"(Maschine vor dem Neubau: kurzes Takt-Protokoll)\n");
	int fehler = 0; double winkel = 0;
	kreisen(2000, winkel);   // Anlauf
	// Schwere Shader im Hintergrund fertig übersetzen lassen (ohne Zwischenspeicher dauert das auf dem Laptop Minuten; bis dahin wäre kantenscharf bikubisch)
	for (int i = 0; i < 600 && lm_holeShaderOffen() > 0; i++) { if (i % 10 == 0) ausgabe(L"warte auf Shader: %d offen\n", lm_holeShaderOffen()); kreisen(1000, winkel); }   // kreisen: nur gezeichnete Bilder holen fertige Shader ab
	auto lauf = [&](const char* fall, float z, int filter, bool mausKreist) {
		if (gTaktKurz) { const std::string f(fall); const bool ja = filter == 0 && ((f == "kreisen" && (z == 4 || z == 16)) || (f == "kreisen-kontrast" && z == 4) || (f == "inhalt" && z == 4) || (f == "inhalt-kontrast" && z == 8)); if (!ja) return; }
		lm_setzeZoom(z); lm_setzeFilter(filter);
		// Einschwingen (nicht gemessen): 2 s Maus ruhig (wie nach dem Umschalten von Zoom/Filter, bevor man weiterliest), dann 0,5 s kreisen
		if (mausKreist) { Sleep(2000); kreisen(500, winkel); } else Sleep(1500);
		const LONG schritteVorher = gTaktSchritte;
		lm_setzeTaktProtokoll(1);
		if (mausKreist) kreisen(sekunden * 1000, winkel); else Sleep(DWORD(sekunden * 1000));
		int n = 0;
		if (taktAlt) { // Maschine von vor dem Neubau (Vergleichsmessung): kürzerer Protokolleintrag
			std::vector<LmTaktBildAlt> alt(puffer.size());
			n = lm_holeTaktProtokoll(reinterpret_cast<LmTaktBild*>(alt.data()), int(alt.size() * sizeof(LmTaktBildAlt) / sizeof(LmTaktBild)));
			n = std::min(n, int(alt.size()));
			for (int i = 0; i < n; i++) { LmTaktBild b{}; memcpy(&b, &alt[size_t(i)], sizeof(LmTaktBildAlt)); puffer[size_t(i)] = b; }
		} else n = lm_holeTaktProtokoll(puffer.data(), int(puffer.size()));
		lm_setzeTaktProtokoll(0);
		const double inhaltBps = double(gTaktSchritte - schritteVorher) / double(sekunden);   // echte Bildrate des Testfensters (0 = steht)
		std::vector<LmTaktBild> v(puffer.begin(), puffer.begin() + n);
		const TaktWerte w = taktAuswerten(v);
		{ // Rohdaten je Bild (Fehlersuche Takt): Abstand zum vorigen Present, GPU, CPU, Kacheln, DXGI-Stichproben
			wchar_t name[96]; swprintf(name, 96, L"\\roh-%hs-z%d-f%d.csv", fall, int(z), filter);
			if (FILE* r = _wfopen((ordner + name).c_str(), L"wb")) {
				fprintf(r, "nr;abstandMs;gpuMs;cpuMs;scharf;billig;dxgiPresent;dxgiRefresh;billigKpx\r\n");
				for (size_t i = 0; i < v.size(); i++) fprintf(r, "%zu;%.3f;%.3f;%.3f;%d;%d;%u;%u;%d\r\n", i, i ? v[i].presentMs - v[i - 1].presentMs : 0.0, v[i].gpuMs, v[i].cpuMs, v[i].kachelnScharf, v[i].kachelnBillig, v[i].dxgiPresentCount, v[i].dxgiRefreshCount, taktAlt ? 0 : v[i].billigKpx);
				fclose(r);
			}
		}
		LmMesswerte m = {}; lm_holeMesswerte(&m);
		const int stufe = lm_holeQualitaetsStufe();
		fprintf(csv, "%s;%d;%d;%d;%.2f;%.2f;%.2f;%.2f;%.2f;%d;%.3f;%.3f;%.3f;%.2f;%.2f;%d;%d;%d;%d;%d;%d;%d;%d;%d\r\n", fall, int(z), filter, w.bilder, w.bps, w.p50, w.p95, w.p99, w.maxAb, w.ueber25,
			w.gpuMittel, w.gpuMax, w.cpuMittel, w.kachelnJeBild, w.billigJeBild, w.bisScharf, w.weg, stufe, int(m.fehler), w.gpuProben, w.disjoint, w.dxBilder, w.dxLuecken, w.dxVerworfen);
		fflush(csv);
		ausgabe(L"%hs Zoom %d Filter %d: %.1f Bilder/s, Abstand p50 %.1f / p95 %.1f / p99 %.1f / max %.1f ms, > 25 ms: %d, GPU %.2f ms (max %.2f), CPU %.2f ms, Kacheln %.1f/Bild, billig %.1f, bis scharf %d Bilder, Weg %d, Stufe %d, GPU-Proben %d, disjoint %d, Vorstufe %.1f kPx/Bild, Gebiet neu %d, Schätzung %.3f ms/Kachel %.3f ms/kPx, Erfassung ganz %lld, geändert %.1f kPx/Bild, DXGI: %d angezeigt, %d Bildwechsel ohne neues Bild, %d nie angezeigt, Testfenster %.1f Bilder/s\n",
			fall, int(z), filter, w.bps, w.p50, w.p95, w.p99, w.maxAb, w.ueber25, w.gpuMittel, w.gpuMax, w.cpuMittel, w.kachelnJeBild, w.billigJeBild, w.bisScharf, w.weg, stufe, w.gpuProben, w.disjoint, w.vorstufeKpx, w.gebietNeu, w.kK, w.kV, w.ganz, w.aendKpx, w.dxBilder, w.dxLuecken, w.dxVerworfen, inhaltBps);
		if (m.fehler != 0) fehler = 1;
	};
	if (GetEnvironmentVariableW(L"FREIELUPE_TAKT_SMART", nullptr, 0) > 0) {   // nur smart invertiert bei laufendem Inhalt (was kostet die Füllmaske im selben Bild?)
		SetCursorPos(GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2);
		gTaktFensterLaeuft = 1;
		HANDLE f = CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr);
		Sleep(800);
		for (float z : { 2.0f, 4.0f, 8.0f }) lauf("inhalt-smart", z, 4, false);
		gTaktFensterLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
		lm_setzeFilter(0); lm_stop(); fclose(csv);
		return fehler;
	}
	const float zooms[] = { 4, 8, 12, 16 };
	for (int filter : { 0, 1 }) for (float z : zooms) lauf("kreisen", z, filter, true);
	{ // Hauptfall der Schüler: Windows-Kontrastmodus (helle/gelbe/grüne Schrift auf Schwarz, dicke Rahmen), Filter normal, Maus kreist über stehendem Inhalt
		gTaktKontrast = 1; gTaktStill = 1; gTaktFensterLaeuft = 1;
		HANDLE f = CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr);
		kreisen(800, winkel);
		for (float z : zooms) lauf("kreisen-kontrast", z, 0, true);
		gTaktFensterLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
		gTaktKontrast = 0; gTaktStill = 0;
	}
	// Inhalt ändert sich ständig: Testfenster mit laufendem Text, Maus steht in der Mitte
	{
		const int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
		SetCursorPos(b / 2, h / 2);
		gTaktFensterLaeuft = 1;
		HANDLE f = CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr);
		Sleep(800);
		for (float z : { 4.0f, 8.0f }) for (int filter : { 0, 1 }) lauf("inhalt", z, filter, false);
		gTaktKontrast = 1;   // Hauptfall der Schüler: Windows-Kontrastmodus, Filter normal
		for (float z : { 4.0f, 8.0f }) lauf("inhalt-kontrast", z, 0, false);
		// Nachlauf: Text läuft, bleibt stehen - wie lange, bis alles scharf ist? (laufender Inhalt bleibt bikubisch, bis er ~100 ms still steht)
		for (float z : { 4.0f, 8.0f, 16.0f }) {
			lm_setzeZoom(z); lm_setzeFilter(0); gTaktStill = 0; Sleep(1500);
			lm_setzeTaktProtokoll(1); gTaktStill = 1;
			LARGE_INTEGER f0, q0; QueryPerformanceFrequency(&f0); QueryPerformanceCounter(&q0); const double stillMs = 1000.0 * double(q0.QuadPart) / double(f0.QuadPart);
			Sleep(2000);
			const int n = lm_holeTaktProtokoll(puffer.data(), int(puffer.size())); lm_setzeTaktProtokoll(0);
			double scharfMs = -1; int letzteBillig = -1;
			for (int i = 0; i < n; i++) if (puffer[size_t(i)].kachelnBillig > 0) letzteBillig = i;
			if (letzteBillig + 1 < n) scharfMs = puffer[size_t(letzteBillig + 1)].presentMs - stillMs;
			ausgabe(L"nachlauf-kontrast Zoom %d: alles scharf %.0f ms nach dem Anhalten (%d Bilder protokolliert)\n", int(z), scharfMs, n);
			fprintf(csv, "nachlauf-kontrast;%d;0;%d;0;0;0;0;%.1f;0;0;0;0;0;0;0;1;0;0;0;0;0;0;0\r\n", int(z), n, scharfMs);
		}
		gTaktKontrast = 0;
		gTaktFensterLaeuft = 0;
		if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
	}
	lm_setzeFilter(0);
	lm_stop();
	fclose(csv);
	ausgabe(L"Takt-Messung fertig: %ls\n", csvPfad.c_str());
	return fehler;
}

// ---------- Zoom-1-Messung (16.12.2026): Last bei "An, aber 1-fach" (Rückmeldung Johannes zu 0.2.27) ----------
// Zustände: aus (keine Lupe), alt (Lupe 1-fach wie bis 0.2.27: lm_setzeZoom1Ruhe(0)), neu (Zoom-1-Ruhe), neu+rahmen (Ruhe mit Fokus-Rahmen und Schreibmarke = Auflage).
// Je Zustand drei Fälle: "fenster" (ein Testfenster wird im Takt des Bildschirms hin und her geschoben, wie Ziehen mit der Maus), "maus" (Maus kreist),
// "inhalt" (Testfenster mit laufendem Text über den ganzen Bildschirm). Gemessen: Prozessorlast des ganzen Systems (GetSystemTimes, % aller Kerne),
// Zeichenfaden der Lupe (ms je s), GPU-Auslastung (Leistungsindikator "GPU Engine 3D", Summe), DWM-Bilder je Sekunde, Presents der Lupe je Sekunde,
// Schritte des geschobenen Fensters je Sekunde und (Fall maus) die Zeit von SetCursorPos bis zum nächsten Present der Lupe (= Verzögerung des eigenen Zeigers;
// in Ruhe und ohne Lupe zeichnet Windows den echten Zeiger selbst: keine Verzögerung durch die Lupe). SICHTBAR: nur mit dem Wächterskript starten.
static volatile LONG gZ1Schieben = 0, gZ1Schritte = 0;
static DWORD WINAPI z1SchiebeFaden(LPVOID)
{
	WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeZoom1Schieben"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
	RegisterClassW(&wc);
	const int b = GetSystemMetrics(SM_CXSCREEN), hh = GetSystemMetrics(SM_CYSCREEN);
	const int fb = b / 2, fh = hh / 2;
	HWND h = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Zoom-1-Messung: Fenster verschieben", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, hh / 4, fb, fh, nullptr, nullptr, wc.hInstance, nullptr);
	static auto dwmFlush = reinterpret_cast<HRESULT(WINAPI*)()>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmFlush")));
	int x = 0, dx = 12;
	while (gZ1Schieben) {
		MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
		x += dx; if (x < 0 || x + fb > b) { dx = -dx; x += 2 * dx; }
		SetWindowPos(h, nullptr, x, hh / 4, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		UpdateWindow(h);
		InterlockedIncrement(&gZ1Schritte);
		if (!dwmFlush || FAILED(dwmFlush())) Sleep(16);
	}
	DestroyWindow(h);
	return 0;
}
struct Z1Gpu {   // GPU-Auslastung über den Leistungsindikator (pdh.dll dynamisch, wie der Task-Manager: Summe der 3D-Engines aller Prozesse)
	HMODULE m = LoadLibraryW(L"pdh.dll"); void* q = nullptr; void* c = nullptr;
	typedef LONG(WINAPI* OpenF)(LPCWSTR, DWORD_PTR, void**); typedef LONG(WINAPI* AddF)(void*, LPCWSTR, DWORD_PTR, void**); typedef LONG(WINAPI* CollF)(void*);
	typedef LONG(WINAPI* ArrF)(void*, DWORD, LPDWORD, LPDWORD, void*); typedef LONG(WINAPI* CloseF)(void*);
	Z1Gpu() {
		if (!m) return;
		auto op = reinterpret_cast<OpenF>(GetProcAddress(m, "PdhOpenQueryW")); auto ad = reinterpret_cast<AddF>(GetProcAddress(m, "PdhAddEnglishCounterW")); auto co = reinterpret_cast<CollF>(GetProcAddress(m, "PdhCollectQueryData"));
		if (!op || !ad || !co || op(nullptr, 0, &q) != 0) { q = nullptr; return; }
		if (ad(q, L"\\GPU Engine(*engtype_3D)\\Utilization Percentage", 0, &c) != 0) c = nullptr;
		co(q);
	}
	void start() { if (q) reinterpret_cast<CollF>(GetProcAddress(m, "PdhCollectQueryData"))(q); }
	double ende() {   // Prozent seit start()
		if (!q || !c) return -1;
		reinterpret_cast<CollF>(GetProcAddress(m, "PdhCollectQueryData"))(q);
		auto arr = reinterpret_cast<ArrF>(GetProcAddress(m, "PdhGetFormattedCounterArrayW"));
		DWORD groesse = 0, n = 0;
		arr(c, 0x00000200 /*PDH_FMT_DOUBLE*/, &groesse, &n, nullptr);
		if (!groesse) return 0;
		std::vector<uint8_t> puffer(groesse);
		if (arr(c, 0x00000200, &groesse, &n, puffer.data()) != 0) return -1;
		struct Eintrag { wchar_t* name; DWORD status; DWORD pad; double wert; };   // PDH_FMT_COUNTERVALUE_ITEM_W (x64)
		double summe = 0; const Eintrag* e = reinterpret_cast<const Eintrag*>(puffer.data());
		for (DWORD i = 0; i < n; i++) if (e[i].status == 0) summe += e[i].wert;
		return summe;
	}
	~Z1Gpu() { if (q) reinterpret_cast<CloseF>(GetProcAddress(m, "PdhCloseQuery"))(q); }
};
static int zoom1Messung(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	const std::wstring csvPfad = ordner + L"\\zoom1.csv";
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "zustand;fall;systemCpuProzent;lupenFadenMsJeS;gpuProzent;dwmBilderJeS;lupePresentsJeS;fensterSchritteJeS;zeigerVerzugP50Ms;zeigerVerzugP95Ms;ruht;auflage\r\n");
	typedef void (*RuheSetzen)(int); typedef int (*RuheHolen)(int*); typedef int (*AuflageHolen)(int*);
	HMODULE dll = GetModuleHandleW(L"lupenmaschine.dll");
	const RuheSetzen ruheSetzen = reinterpret_cast<RuheSetzen>(GetProcAddress(dll, "lm_setzeZoom1Ruhe"));
	const RuheHolen ruheHolen = reinterpret_cast<RuheHolen>(GetProcAddress(dll, "lm_holeZoom1Ruhe"));
	const AuflageHolen auflageHolen = reinterpret_cast<AuflageHolen>(GetProcAddress(dll, "lm_holeAuflage"));
	if (!ruheSetzen) ausgabe(L"(Maschine ohne Zoom-1-Ruhe: 'neu' misst dasselbe wie 'alt')\n");
	auto ft = [](const FILETIME& f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 10000.0; };
	typedef HRESULT(WINAPI* TimingF)(HWND, void*);
	const TimingF timing = reinterpret_cast<TimingF>(GetProcAddress(LoadLibraryW(L"dwmapi.dll"), "DwmGetCompositionTimingInfo"));
	auto dwmBilder = [&]() -> uint64_t {   // DWM_TIMING_INFO.cFrame: von DWM zusammengesetzte Bilder
		if (!timing) return 0;
		DWM_TIMING_INFO ti{}; ti.cbSize = sizeof(ti);
		if (FAILED(timing(nullptr, &ti))) return 0;
		return ti.cFrame;
	};
	double winkel = 0; int fehler = 0;
	auto messe = [&](const char* zustand, const char* fall) {
		Z1Gpu gpu;
		FILETIME i0, k0, u0, i1, k1, u1; GetSystemTimes(&i0, &k0, &u0);
		const double faden0 = lm_aktiv() ? lm_holeFadenZeitMs() : 0;
		LmMesswerte m0{}; lm_holeMesswerte(&m0);
		const uint64_t d0 = dwmBilder(); const LONG s0 = gZ1Schritte;
		LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0);
		gpu.start();
		std::vector<double> verzug;
		if (strcmp(fall, "maus") == 0) {
			const int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
			const double cx = b / 2.0, cy = h / 2.0, rad = (b < h ? b : h) / 4.0;
			LARGE_INTEGER jetzt = t0; const LONGLONG ende = t0.QuadPart + f.QuadPart * sekunden;
			while (jetzt.QuadPart < ende) {
				winkel += 0.03;
				LmMesswerte a{}; lm_holeMesswerte(&a);
				LARGE_INTEGER s; QueryPerformanceCounter(&s);
				SetCursorPos(int(cx + rad * std::cos(winkel)), int(cy + rad * std::sin(winkel)));
				if (lm_aktiv()) {   // bis die Lupe ein neues Bild abgegeben hat (höchstens 60 ms)
					for (;;) {
						LmMesswerte b2{}; lm_holeMesswerte(&b2); QueryPerformanceCounter(&jetzt);
						const double ms = 1000.0 * double(jetzt.QuadPart - s.QuadPart) / double(f.QuadPart);
						if (b2.bilder != a.bilder) { verzug.push_back(ms); break; }
						if (ms > 60) break;
						Sleep(0);
					}
				}
				Sleep(16); QueryPerformanceCounter(&jetzt);
			}
		} else Sleep(DWORD(sekunden * 1000));
		const double gpuP = gpu.ende();
		QueryPerformanceCounter(&t1); GetSystemTimes(&i1, &k1, &u1);
		const double dauer = double(t1.QuadPart - t0.QuadPart) / double(f.QuadPart);
		const double gesamt = (ft(k1) - ft(k0)) + (ft(u1) - ft(u0)), leer = ft(i1) - ft(i0);   // Kernel-Zeit enthält die Leerlaufzeit
		const double cpuP = gesamt > 0 ? 100.0 * (gesamt - leer) / gesamt : 0;
		LmMesswerte m1{}; lm_holeMesswerte(&m1);
		const double faden = lm_aktiv() ? (lm_holeFadenZeitMs() - faden0) / dauer : 0;
		const double presents = lm_aktiv() ? double(m1.bilder - m0.bilder) / dauer : 0;
		const double dwm = double(dwmBilder() - d0) / dauer, schritte = double(gZ1Schritte - s0) / dauer;
		std::sort(verzug.begin(), verzug.end());
		auto q = [&](double p) { return verzug.empty() ? -1.0 : verzug[std::min(verzug.size() - 1, size_t(p * double(verzug.size() - 1) + 0.5))]; };
		const int ruht = (lm_aktiv() && ruheHolen) ? ruheHolen(nullptr) : 0, auflage = (lm_aktiv() && auflageHolen) ? auflageHolen(nullptr) : 0;
		fprintf(csv, "%s;%s;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%d;%d\r\n", zustand, fall, cpuP, faden, gpuP, dwm, presents, schritte, q(0.5), q(0.95), ruht, auflage);
		fflush(csv);
		ausgabe(L"%hs %hs: System-CPU %.1f %%, Lupenfaden %.1f ms/s, GPU %.1f %%, DWM %.1f Bilder/s, Lupe %.1f Presents/s, Fenster %.1f Schritte/s, Zeigerverzug p50 %.1f / p95 %.1f ms, ruht %d, Auflage %d\n",
			zustand, fall, cpuP, faden, gpuP, dwm, presents, schritte, q(0.5), q(0.95), ruht, auflage);
	};
	auto faelle = [&](const char* zustand) {
		gZ1Schieben = 1; HANDLE fs = CreateThread(nullptr, 0, z1SchiebeFaden, nullptr, 0, nullptr); Sleep(1500);
		messe(zustand, "fenster");
		gZ1Schieben = 0; if (fs) { WaitForSingleObject(fs, 3000); CloseHandle(fs); }
		Sleep(800);
		messe(zustand, "maus");
		gTaktFensterLaeuft = 1; gTaktStill = 0; HANDLE tf = CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr); Sleep(1500);
		messe(zustand, "inhalt");
		gTaktFensterLaeuft = 0; if (tf) { WaitForSingleObject(tf, 3000); CloseHandle(tf); }
		Sleep(800);
	};
	faelle("aus");
	for (int stufe = 0; stufe < 3; stufe++) {
		const int hr = lm_start(1.0f);
		if (hr != 0) { startFehler(hr); fehler = 1; break; }
		lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
		if (ruheSetzen) ruheSetzen(stufe == 0 ? 0 : 1);
		if (stufe == 2) {   // Fokus-Rahmen um die Mitte und eine Schreibmarke (wie beim Tippen in einem Textfeld)
			const int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
			lm_setzeFokusRahmenAussehen(0xFF00FF, 4); lm_setzeFokusRahmen(b / 4, h / 3, b * 3 / 4, h / 3 + 40);
			lm_setzeSchreibmarkenAussehen(1, 0xFF2020, 4); lm_setzeSchreibmarke(b / 4 + 200, h / 3 + 10, b / 4 + 202, h / 3 + 32);
		}
		for (int i = 0; i < 300 && lm_holeShaderOffen() > 0; i++) Sleep(1000);
		Sleep(1500);
		faelle(stufe == 0 ? "alt" : stufe == 1 ? "neu" : "neu+rahmen");
		if (stufe == 2) { lm_setzeFokusRahmen(0, 0, 0, 0); lm_setzeSchreibmarke(0, 0, 0, 0); }
		lm_stop(); Sleep(1500);
	}
	fclose(csv);
	ausgabe(L"Zoom-1-Messung fertig: %ls\n", csvPfad.c_str());
	return fehler;
}

// ---------- Scharf-Messung (14.12.2026): Zeit bis scharf nach einem Ereignis ----------
// Wunsch: nach einer Änderung ist erst ein weiches Bild zu sehen, das dann nachgeschärft wird - wie lange dauert das? Testfenster (Takt-Fenster) steht still;
// je Ereignis wird der Zeitpunkt t0 genommen und im Takt-Protokoll das erste Bild gesucht, nach dem KEIN Bild mehr weich/offen ist (Kachelweg, keine billigen
// Kacheln, nichts älter als 0 Bilder). Ereignisse: Zoomsprung (2->4, 4->8), Scrollende (Text lief 1,5 s), ein einzelner Buchstabe, Ansicht verschieben (Maus 100 Quellpixel).
// Ergebnis scharf.csv (FREIELUPE_SCHARF_ALT=1 in der Umgebung: scharf-alt.csv). SICHTBAR: nur mit dem Wächterskript (testlauf-mit-waechter.ps1 scharf-messung <ordner>).
static double qpcMs() { LARGE_INTEGER f, q; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&q); return 1000.0 * double(q.QuadPart) / double(f.QuadPart); }
static int scharfMessung(const wchar_t* ordnerRoh, int wiederholungen)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	const bool alt = GetEnvironmentVariableW(L"FREIELUPE_SCHARF_ALT", nullptr, 0) > 0;
	std::wstring csvPfad = ordner + (alt ? L"\\scharf-alt.csv" : L"\\scharf.csv");
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "ereignis;zoom;wiederholung;bisScharfMs;bilderWeich;weichKpxMax;bilderBisScharf\r\n");
	gTaktKontrast = 0; gTaktStill = 1; gTaktFensterLaeuft = 1;
	HANDLE f = CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr);
	Sleep(1000);
	const int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
	SetCursorPos(b / 2, h / 2);
	int hr = lm_start(2.0f);
	if (hr != 0) { startFehler(hr); gTaktFensterLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); } fclose(csv); return 1; }
	lm_setzeZeitdetail(1);
	lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
	double winkel = 0;
	for (int i = 0; i < 600 && lm_holeShaderOffen() > 0; i++) { if (i % 10 == 0) ausgabe(L"warte auf Shader: %d offen\n", lm_holeShaderOffen()); kreisen(1000, winkel); }
	SetCursorPos(b / 2, h / 2);
	std::vector<LmTaktBild> puffer(32768);
	// ein Ereignis: Protokoll an, Ereignis auslösen, 1,5 s beobachten, auswerten. (a = Vorbereitung bei Ruhe)
	auto messen = [&](const char* name, float z, int wdh, const std::function<void()>& ereignis) {
		lm_setzeTaktProtokoll(1);
		Sleep(300);
		const double t0 = qpcMs();
		ereignis();
		Sleep(1500);
		const int n = std::min(lm_holeTaktProtokoll(puffer.data(), int(puffer.size())), int(puffer.size()));
		lm_setzeTaktProtokoll(0);
		auto scharf = [&](const LmTaktBild& t) { return t.weg == 1 && t.kachelnBillig == 0 && t.maxAlter == 0; };
		int letzteWeich = -1, weich = 0, maxKpx = 0, ersteNach = -1;
		for (int i = 0; i < n; i++) {
			const LmTaktBild& t = puffer[size_t(i)];
			if (t.presentMs < t0) continue;
			if (ersteNach < 0) ersteNach = i;
			if (!scharf(t)) { letzteWeich = i; weich++; maxKpx = std::max(maxKpx, int(t.billigKpx)); }
		}
		double ms = 0; int bilder = 0;
		if (letzteWeich >= 0) { ms = letzteWeich + 1 < n ? puffer[size_t(letzteWeich + 1)].presentMs - t0 : -1.0; bilder = letzteWeich + 1 < n ? letzteWeich + 1 - ersteNach : -1; }
		{ wchar_t rn[96]; swprintf(rn, 96, L"\\roh-%hs-z%d-%d.csv", name, int(z), wdh);   // Rohdaten je Bild (Zeit ab t0, scharf?, weich, Kacheln)
		  if (FILE* rf = _wfopen((ordner + rn).c_str(), L"wb")) { fprintf(rf, "nr;msAbT0;scharf;weg;billigKacheln;billigKpx;kachelnScharf;sichtbar;maxAlter;gpuMs;aendKpx;ganz;ungueltigGrund;ungueltigFeld;altBehalten;vgZuSpaet;vgOffen;vgNachgeholt\r\n");
			for (int i = 0; i < n; i++) { const LmTaktBild& t = puffer[size_t(i)]; fprintf(rf, "%d;%.1f;%d;%d;%d;%d;%d;%d;%d;%.2f;%d;%d;%d;%d;%d;%d;%d;%d\r\n", i, t.presentMs - t0, scharf(t) ? 1 : 0, t.weg, t.kachelnBillig, t.billigKpx, t.kachelnScharf, t.kachelnSichtbar, t.maxAlter, t.gpuMs, t.reserve2, t.erfassungGanz, t.ungueltigGrund, t.ungueltigFeld, t.altBehalten, t.vgZuSpaet, t.vgOffen, t.vgNachgeholt); }
			fclose(rf); } }
		fprintf(csv, "%s;%d;%d;%.1f;%d;%d;%d\r\n", name, int(z), wdh, ms, weich, maxKpx, bilder); fflush(csv);
		ausgabe(L"%hs Zoom %d #%d: bis scharf %.1f ms (%d Bilder), weiche Bilder %d, weich höchstens %d kPx, Bilder im Protokoll %d\n", name, int(z), wdh, ms, bilder, weich, maxKpx, n);
		Sleep(1200);
	};
	for (int wdh = 0; wdh < wiederholungen; wdh++) {
		for (float z : { 2.0f, 4.0f, 8.0f }) {
			{ wchar_t nur[8]; if (GetEnvironmentVariableW(L"FREIELUPE_SCHARF_ZOOM", nur, 8) > 0 && _wtoi(nur) != int(z)) continue; }   // nur eine Stufe (kurze Läufe)
			// Zoomsprung: von der halben Stufe (z/2, mindestens 1,5) auf z
			const float von = z <= 2.0f ? 1.5f : z / 2.0f;
			lm_setzeZoom(von); Sleep(2500);
			messen("zoomsprung", z, wdh, [&] { lm_setzeZoom(z); });
			// Scrollende: Text läuft 1,5 s, dann steht er
			lm_setzeZoom(z); Sleep(1500);
			gTaktStill = 0; Sleep(1500);
			messen("scrollende", z, wdh, [&] { gTaktStill = 1; });
			Sleep(1500);
			// ein einzelner Buchstabe in der Mitte der Ansicht
			messen("buchstabe", z, wdh, [&] { if (gTaktHwnd) SendMessageW(gTaktHwnd, WM_APP + 2, 0, 0); });
			// Ansicht verschieben: Maus 100 Quellpixel nach rechts, beim nächsten Mal zurück
			SetCursorPos(b / 2, h / 2); Sleep(1500);
			messen("verschieben", z, wdh, [&] { SetCursorPos(b / 2 + 100, h / 2); });
			SetCursorPos(b / 2, h / 2); Sleep(1500);
		}
	}
	lm_stop();
	gTaktFensterLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
	fclose(csv);
	ausgabe(L"Scharf-Messung fertig: %ls\n", csvPfad.c_str());
	return 0;
}

// ---------- Flacker-Messung (29.11.2026) ----------
// Rückmeldung: "der Bildschirm blinkt ständig, das Bedienfenster permanent, und bei jeder Eingabe wird es kurz verschwommen und wieder scharf".
// Szene wie im Alltag der Schüler: Kontrastfarben (gelbe/weiße Schrift auf Schwarz), ein echtes Windows-Eingabefeld mit Fokus (die Schreibmarke blinkt
// von Windows selbst), daneben eine Fläche, die sich alle 600 ms gleich neu malt (wie früher das NVZoom-Bedienfenster). Phasen: "ruhe" (nur Schreibmarke
// und Neu-Malen), "tippen" (alle 250 ms ein Buchstabe). Je Bild aus dem Takt-Protokoll: weich gezeichnete Fläche (billigKpx). Ergebnis flackern.csv.
// Vergleich mit dem alten Verhalten: dieselbe Messung mit FREIELUPE_VOR_29NOV=1. SICHTBAR: nur mit dem Wächterskript (testlauf-mit-waechter.ps1 flacker-messung <ordner>).
static volatile LONG gFlLaeuft = 0, gFlTippen = 0;
static HWND gFlEdit = nullptr;
static LRESULT CALLBACK flackerProzedur(HWND h, UINT m, WPARAM w, LPARAM l)
{
	static HFONT schrift = CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
	static HBRUSH schwarz = CreateSolidBrush(RGB(0, 0, 0));
	if (m == WM_PAINT) {
		PAINTSTRUCT ps; HDC echt = BeginPaint(h, &ps);
		RECT r; GetClientRect(h, &r);
		HDC dc = CreateCompatibleDC(echt); HBITMAP bmp = CreateCompatibleBitmap(echt, r.right, r.bottom); HGDIOBJ altB = SelectObject(dc, bmp);   // gepuffert wie das Bedienfenster (AutoBufferedPaintDC)
		FillRect(dc, &r, schwarz);
		HGDIOBJ alt = SelectObject(dc, schrift); SetBkMode(dc, TRANSPARENT);
		for (int y = 10, n = 0; y < r.bottom; y += 20, n++) {
			wchar_t t[160]; const int len = _snwprintf(t, 159, L"Zeile %d - Der schnelle braune Fuchs springt über den faulen Hund. Kontrastmodus, gelbe und weiße Schrift auf Schwarz.", n);
			SetTextColor(dc, (n % 2) ? RGB(0xFF, 0xFF, 0x00) : RGB(0xFF, 0xFF, 0xFF));
			TextOutW(dc, 8, y, t, len > 0 ? len : 0);
		}
		HBRUSH gruen = CreateSolidBrush(RGB(0x3F, 0xF2, 0x3F));   // "Bedienfenster": Rahmen + Schrift, wird alle 600 ms gleich neu gemalt
		RECT k{ 40, 300, 560, 304 }, k2{ 40, 420, 560, 424 }; FillRect(dc, &k, gruen); FillRect(dc, &k2, gruen); DeleteObject(gruen);
		SetTextColor(dc, RGB(0x3F, 0xF2, 0x3F)); TextOutW(dc, 60, 340, L"NVZoom  Lupe: an  Zoom 4-fach", 29);
		SelectObject(dc, alt);
		BitBlt(echt, ps.rcPaint.left, ps.rcPaint.top, ps.rcPaint.right - ps.rcPaint.left, ps.rcPaint.bottom - ps.rcPaint.top, dc, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
		SelectObject(dc, altB); DeleteObject(bmp); DeleteDC(dc);
		EndPaint(h, &ps);
		return 0;
	}
	if (m == WM_CTLCOLOREDIT) { HDC dc = (HDC)w; SetTextColor(dc, RGB(0xFF, 0xFF, 0x00)); SetBkColor(dc, RGB(0, 0, 0)); return (LRESULT)schwarz; }
	if (m == WM_TIMER && w == 3) { HDC dc = GetDC(h); RECT c{ 380, 246, 382, 263 }; InvertRect(dc, &c); ReleaseDC(h, dc); return 0; }   // Schreibmarke blinkt (eigene, falls das Feld keinen Fokus bekommt)
	if (m == WM_TIMER && w == 1) { RECT k{ 30, 290, 570, 430 }; InvalidateRect(h, &k, FALSE); return 0; }   // gleiches Bild neu malen
	if (m == WM_TIMER && w == 2 && gFlTippen && gFlEdit) { static int i = 0; const wchar_t* abc = L"Hallo Welt, das ist ein Test. "; wchar_t c[2] = { abc[i++ % 30], 0 }; SendMessageW(gFlEdit, EM_REPLACESEL, FALSE, (LPARAM)c); return 0; }
	return DefWindowProcW(h, m, w, l);
}
static DWORD WINAPI flackerFaden(LPVOID)
{
	WNDCLASSW wc{}; wc.lpfnWndProc = flackerProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeFlackerTest"; wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	RegisterClassW(&wc);
	const int b = GetSystemMetrics(SM_CXSCREEN), hh = GetSystemMetrics(SM_CYSCREEN);
	HWND h = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Flacker-Messung Testfenster", WS_POPUP | WS_VISIBLE, 0, 0, b, hh, nullptr, nullptr, wc.hInstance, nullptr);
	gFlEdit = CreateWindowExW(0, L"EDIT", L"Hier steht die Schreibmarke: ", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL, 420, 240, 300, 200, h, nullptr, wc.hInstance, nullptr);
	SendMessageW(gFlEdit, WM_SETFONT, (WPARAM)CreateFontW(-15, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), TRUE);
	ShowWindow(h, 6); ShowWindow(h, 3); SetForegroundWindow(h);
	SetFocus(gFlEdit); SendMessageW(gFlEdit, EM_SETSEL, 1000, 1000);
	UINT tippMs = 250;   // FREIELUPE_TIPP_MS: Abstand der getippten Buchstaben (zügiges Schreiben: ~110)
	{ wchar_t t[16]; if (GetEnvironmentVariableW(L"FREIELUPE_TIPP_MS", t, 16) > 0 && _wtoi(t) >= 20) tippMs = UINT(_wtoi(t)); }
	SetTimer(h, 1, 600, nullptr); SetTimer(h, 2, tippMs, nullptr); SetTimer(h, 3, 530, nullptr);
	while (gFlLaeuft) {
		MSG msg; while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
		MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
	}
	DestroyWindow(h); gFlEdit = nullptr;
	return 0;
}
static int flackerMessung(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	const bool vor = GetEnvironmentVariableW(L"FREIELUPE_VOR_29NOV", nullptr, 0) > 0;
	std::wstring csvPfad = ordner + (vor ? L"\\flackern-vorher.csv" : L"\\flackern.csv");
	FILE* csv = _wfopen(csvPfad.c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei %ls kann nicht geschrieben werden.\n", csvPfad.c_str()); return 1; }
	fprintf(csv, "verhalten;phase;zoom;bilder;bilderMitWeich;anteilProzent;weichKpxJeBild;weichKpxMax;kachelnBilligMax;bilderJeSekunde\r\n");
	gFlLaeuft = 1;
	HANDLE f = CreateThread(nullptr, 0, flackerFaden, nullptr, 0, nullptr);
	Sleep(1000);
	int hr = lm_start(4.0f);
	if (hr != 0) { startFehler(hr); gFlLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); } fclose(csv); return 1; }
	lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
	for (int i = 0; i < 600 && lm_holeShaderOffen() > 0; i++) { if (i % 10 == 0) ausgabe(L"warte auf Shader: %d offen\n", lm_holeShaderOffen()); Sleep(1000); }
	std::vector<LmTaktBild> puffer(32768);
	// Maus zwischen Eingabefeld und "Bedienfenster": beide liegen in der Ansicht (Zoom 4 bei 1920 breit zeigt 480 x 270 Quellpixel)
	SetCursorPos(560, 300);
	for (float z : { 4.0f, 8.0f }) for (int phase = 0; phase < 2; phase++) {
		lm_setzeZoom(z); gFlTippen = phase; Sleep(4000);
		lm_setzeTaktProtokoll(1);
		Sleep(DWORD(sekunden * 1000));
		const int n = std::min(lm_holeTaktProtokoll(puffer.data(), int(puffer.size())), int(puffer.size()));
		lm_setzeTaktProtokoll(0);
		int mitWeich = 0, maxKpx = 0, maxKacheln = 0; double summe = 0; long long aendKpx = 0, ganz = 0, vgG = 0, vgV = 0, vgS = 0;
		for (int i = 0; i < n; i++) { const LmTaktBild& t = puffer[size_t(i)]; aendKpx += t.reserve2; ganz += t.erfassungGanz; vgG += t.vgGeprueft; vgV += t.vgVerworfen; vgS += t.vgZuSpaet; if (t.kachelnBillig > 0) mitWeich++; maxKpx = std::max(maxKpx, int(t.billigKpx)); maxKacheln = std::max(maxKacheln, int(t.kachelnBillig)); summe += t.billigKpx; }
		const double bps = n > 1 ? double(n - 1) * 1000.0 / (puffer[size_t(n - 1)].presentMs - puffer[0].presentMs) : 0.0;
		const char* name = phase ? "tippen" : "ruhe";
		{ wchar_t rn[96]; swprintf(rn, 96, L"\\roh-%ls-%hs-z%d.csv", vor ? L"vorher" : L"neu", name, int(z));
		  if (FILE* rf = _wfopen((ordner + rn).c_str(), L"wb")) { fprintf(rf, "nr;ms;scharf;billigKacheln;billigKpx;geaendertKpx;vgGeprueft;vgVerworfen;vgZuSpaet\r\n");
			for (int i = 0; i < n; i++) { const LmTaktBild& t = puffer[size_t(i)]; fprintf(rf, "%d;%.1f;%d;%d;%d;%d;%d;%d;%d\r\n", i, t.presentMs - puffer[0].presentMs, t.kachelnScharf, t.kachelnBillig, t.billigKpx, t.reserve2, t.vgGeprueft, t.vgVerworfen, t.vgZuSpaet); }
			fclose(rf); } }
		fprintf(csv, "%s;%s;%d;%d;%d;%.1f;%.2f;%d;%d;%.1f\r\n", vor ? "vorher" : "neu", name, int(z), n, mitWeich, n ? 100.0 * mitWeich / n : 0.0, n ? summe / n : 0.0, maxKpx, maxKacheln, bps);
		fflush(csv);
		ausgabe(L"%ls %hs Zoom %d: %d Bilder (%.1f/s), davon %d mit weichen Stellen (%.1f %%), weich im Mittel %.2f kPx/Bild, höchstens %d kPx / %d Kacheln; gemeldet geändert (nach Prüfung) %lld kPx Quelle, Bilder ohne Rechtecke %lld; Prüfung: %lld beantwortet, davon %lld verworfen, %lld zu spät\n",
			vor ? L"vorher" : L"neu", name, int(z), n, bps, mitWeich, n ? 100.0 * mitWeich / n : 0.0, n ? summe / n : 0.0, maxKpx, maxKacheln, aendKpx, ganz, vgG, vgV, vgS);
	}
	gFlTippen = 0;
	lm_stop();
	gFlLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
	fclose(csv);
	ausgabe(L"Flacker-Messung fertig: %ls\n", csvPfad.c_str());
	return 0;
}

// ---------- Alltags-Messung (21.12.2026): Pumpen auf einem fremden Rechner messen ----------
// Video vom blista-Laptop (ThinkPad T15, Intel UHD 620): Schrift im Explorer wird alle ~0,3 s auf einen Schlag weich und dann langsam scharf. Kein Testfenster:
// die Lupe vergrößert, was gerade unter der Maus liegt (der Nutzer stellt die Stelle aus dem Video ein). Vier Läufe nacheinander mit demselben Bild:
// "neu" (heutiger Stand), "vor22" (FREIELUPE_VOR_22DEZ=1, Stand 0.2.34), "vor21" (FREIELUPE_VOR_21DEZ=1, Stand 0.2.32), "vor20" (FREIELUPE_VOR_20DEZ=1 + VOR_21DEZ, Stand 0.2.31). Je Lauf roh-<lauf>.csv
// (alle Spalten des Takt-Protokolls, auch warum der Speicher verworfen wurde) und eine Zeile in alltag.csv. Für das Mess-Paket (werkzeug/messpaket-bauen.py).
// Abbruch (Strg+C, Fenster schließen): Lupe sauber beenden, damit kein eingefrorenes Bild über allem liegen bleibt.
static BOOL WINAPI alltagAbbruch(DWORD) { lm_stop(); return FALSE; }

static int alltagMessung(const wchar_t* ordnerRoh, int sekunden, float zoom)
{
	SetConsoleCtrlHandler(alltagAbbruch, TRUE);
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	FILE* csv = _wfopen((ordner + L"\\alltag.csv").c_str(), L"wb");
	if (!csv) { ausgabe(L"Die Datei alltag.csv in %ls kann nicht geschrieben werden.\n", ordner.c_str()); return 1; }
	fprintf(csv, "lauf;zoom;bilder;bilderJeSekunde;bilderMitWeich;anteilWeichProzent;weichKpxMittel;neueGenerationen;grundBits;altBehalten;erfassungGanz;vgZuSpaet;vgOffen;vgNachgeholt;scharfGerechnet\r\n");
	{	// Mess-Paket: vorübersetzte Shader neben der exe nutzen (sonst übersetzt die schwache Grafik minutenlang)
		wchar_t exe[MAX_PATH]; const DWORD len = GetModuleFileNameW(nullptr, exe, MAX_PATH);
		std::wstring paket(exe, len); paket = paket.substr(0, paket.find_last_of(L'\\')) + L"\\shader";
		if (GetFileAttributesW(paket.c_str()) != INVALID_FILE_ATTRIBUTES) { lm_setzeShaderPaket(paket.c_str(), 0); ausgabe(L"Shader-Paket: %ls\n", paket.c_str()); }
	}
	std::vector<LmTaktBild> puffer(32768);
	struct Lauf { const char* name; bool vor22, vor21, vor20; };
	const Lauf laeufe[] = { { "neu", false, false, false }, { "vor22", true, false, false }, { "vor21", true, true, false }, { "vor20", true, true, true } };
	int fehler = 0;
	for (const Lauf& l : laeufe) {
		SetEnvironmentVariableW(L"FREIELUPE_VOR_22DEZ", l.vor22 ? L"1" : nullptr);
		SetEnvironmentVariableW(L"FREIELUPE_VOR_21DEZ", l.vor21 ? L"1" : nullptr);
		SetEnvironmentVariableW(L"FREIELUPE_VOR_20DEZ", l.vor20 ? L"1" : nullptr);
		ausgabe(L"Lauf %hs: Lupe startet (%d Sekunden). Bitte Maus und Tastatur nicht bewegen.\n", l.name, sekunden);
		Beep(660, 200);
		const int hr = lm_start(zoom);
		if (hr != 0) { startFehler(hr); fehler++; continue; }
		lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
		for (int i = 0; i < 90 && lm_holeShaderOffen() > 0; i++) { if (i % 10 == 0) ausgabe(L"warte auf Shader: %d offen\n", lm_holeShaderOffen()); Sleep(1000); }
		Sleep(3000);
		lm_setzeTaktProtokoll(1);
		Sleep(DWORD(sekunden * 1000));
		const int n = std::min(lm_holeTaktProtokoll(puffer.data(), int(puffer.size())), int(puffer.size()));
		lm_setzeTaktProtokoll(0);
		lm_stop();
		const double t0 = n ? puffer[0].presentMs : 0.0;
		int mitWeich = 0, gen = 0, grund = 0; long long kpx = 0, alt = 0, ganz = 0, spaet = 0, offen = 0, nach = 0, scharf = 0;
		wchar_t rn[64]; swprintf(rn, 64, L"\\roh-%hs.csv", l.name);
		if (FILE* rf = _wfopen((ordner + rn).c_str(), L"wb")) {
			fprintf(rf, "nr;ms;weg;billigKacheln;billigKpx;kachelnScharf;sichtbar;maxAlter;gpuMs;cpuMs;aendKpx;ganz;ungueltigGrund;ungueltigFeld;altBehalten;vgGeprueft;vgVerworfen;vgZuSpaet;vgOffen;vgNachgeholt;vgWarteUs;vgAbgelaufen;vgAntwortGeaendert;vgFehler;vgAlterMs;vgStill;meldRechtecke;meldKpx;meldGanz\r\n");
			for (int i = 0; i < n; i++) {
				const LmTaktBild& t = puffer[size_t(i)];
				fprintf(rf, "%d;%.1f;%d;%d;%d;%d;%d;%d;%.2f;%.2f;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d;%d\r\n", i, t.presentMs - t0, t.weg, t.kachelnBillig, t.billigKpx, t.kachelnScharf, t.kachelnSichtbar,
					t.maxAlter, t.gpuMs, t.cpuMs, t.reserve2, t.erfassungGanz, t.ungueltigGrund, t.ungueltigFeld, t.altBehalten, t.vgGeprueft, t.vgVerworfen, t.vgZuSpaet, t.vgOffen, t.vgNachgeholt, t.vgWarteUs, t.vgAbgelaufen, t.vgAntwortGeaendert, t.vgFehler, t.vgAlterMs, t.vgStill, t.meldRechtecke, t.meldKpx, t.meldGanz);
				if (t.billigKpx > 0) mitWeich++;
				if (t.ungueltigGrund) { gen++; grund |= t.ungueltigGrund; }
				kpx += t.billigKpx; alt += t.altBehalten; ganz += t.erfassungGanz; spaet += t.vgZuSpaet; offen += t.vgOffen; nach += t.vgNachgeholt; scharf += t.kachelnScharf;
			}
			fclose(rf);
		}
		const double bps = n > 1 ? double(n - 1) * 1000.0 / (puffer[size_t(n - 1)].presentMs - t0) : 0.0;
		fprintf(csv, "%s;%.1f;%d;%.1f;%d;%.1f;%.2f;%d;%d;%lld;%lld;%lld;%lld;%lld;%lld\r\n", l.name, zoom, n, bps, mitWeich, n ? 100.0 * mitWeich / n : 0.0, n ? double(kpx) / n : 0.0,
			gen, grund, alt, ganz, spaet, offen, nach, scharf);
		fflush(csv);
		ausgabe(L"Lauf %hs: %d Bilder (%.1f/s), %d mit weichen Stellen (%.1f %%), %d Mal Speicher verworfen (Gründe %d), %lld Kacheln scharf gerechnet\n",
			l.name, n, bps, mitWeich, n ? 100.0 * mitWeich / n : 0.0, gen, grund, scharf);
		Sleep(1500);
	}
	SetEnvironmentVariableW(L"FREIELUPE_VOR_22DEZ", nullptr);
	SetEnvironmentVariableW(L"FREIELUPE_VOR_21DEZ", nullptr);
	SetEnvironmentVariableW(L"FREIELUPE_VOR_20DEZ", nullptr);
	fclose(csv);
	ausgabe(L"Alltags-Messung fertig: %ls\n", ordner.c_str());
	return fehler;
}

// ---------- Warte-Messung (14.12.2026): wie lange wartet der Zeichenfaden in aenderungPruefen auf die Grafikkarte? ----------
// Fälle: ruhe / tippen (Flacker-Fenster, Kontrastfarben), scrollen (Text läuft 60 Bilder/s), video (Text läuft 30 Bilder/s). Je Fall: Bilder mit Prüfung, Wartezeit
// (Mittel, 95 %, max) über diese Bilder, Bilder mit Abstand über 25 ms (verpasster Bildwechsel) insgesamt und unter den Bildern, die mindestens 4 ms gewartet haben.
static void warteAuswerten(FILE* csv, const char* fall, float z, const std::vector<LmTaktBild>& v)
{
	std::vector<double> w; int ueber = 0, ueberMitWarte = 0, mitWarte = 0, geprueft = 0, zuSpaet = 0;
	for (size_t i = 0; i < v.size(); i++) {
		const bool lang = i > 0 && v[i].presentMs - v[i - 1].presentMs > 25.0;
		if (lang) ueber++;
		if (v[i].vgGeprueft + v[i].vgZuSpaet > 0) { geprueft++; w.push_back(v[i].vgWarteUs / 1000.0); zuSpaet += v[i].vgZuSpaet; if (v[i].vgWarteUs >= 4000) { mitWarte++; if (lang) ueberMitWarte++; } }
	}
	std::sort(w.begin(), w.end());
	double mittel = 0; for (double x : w) mittel += x;
	if (!w.empty()) mittel /= double(w.size());
	const double p95 = w.empty() ? 0.0 : w[std::min(w.size() - 1, size_t(double(w.size()) * 0.95))], mx = w.empty() ? 0.0 : w.back();
	const double bps = v.size() > 1 ? double(v.size() - 1) * 1000.0 / (v.back().presentMs - v.front().presentMs) : 0.0;
	fprintf(csv, "%s;%d;%d;%.1f;%d;%.2f;%.2f;%.2f;%d;%d;%d;%d\r\n", fall, int(z), int(v.size()), bps, geprueft, mittel, p95, mx, mitWarte, ueber, ueberMitWarte, zuSpaet); fflush(csv);
	ausgabe(L"%hs Zoom %d: %d Bilder (%.1f/s), %d mit Prüfung, Wartezeit Mittel %.2f / p95 %.2f / max %.2f ms, %d Bilder mit >= 4 ms Warten, Abstand > 25 ms: %d insgesamt, %d davon mit Warten, %d Antworten zu spät\n",
		fall, int(z), int(v.size()), bps, geprueft, mittel, p95, mx, mitWarte, ueber, ueberMitWarte, zuSpaet);
}
static int warteMessung(const wchar_t* ordnerRoh, int sekunden)
{
	std::wstring ordner = ohneSchraegstrich(ordnerRoh);
	CreateDirectoryW(ordner.c_str(), nullptr);
	FILE* csv = _wfopen((ordner + L"\\warte.csv").c_str(), L"wb");
	if (!csv) return 1;
	fprintf(csv, "fall;zoom;bilder;bilderJeSekunde;bilderMitPruefung;warteMittelMs;wartep95Ms;warteMaxMs;bilderMit4msWarten;abstandUeber25;davonMitWarten;antwortenZuSpaet\r\n");
	std::vector<LmTaktBild> puffer(32768);
	auto holen = [&](const char* fall, float z, int s) {
		lm_setzeTaktProtokoll(1); Sleep(DWORD(s * 1000));
		const int n = std::min(lm_holeTaktProtokoll(puffer.data(), int(puffer.size())), int(puffer.size()));
		lm_setzeTaktProtokoll(0);
		warteAuswerten(csv, fall, z, std::vector<LmTaktBild>(puffer.begin(), puffer.begin() + n));
	};
	for (int teil = 0; teil < 2; teil++) {
		if (teil == 0) { gFlLaeuft = 1; } else { gTaktKontrast = 1; gTaktStill = 0; gTaktTeiler = 1; gTaktFensterLaeuft = 1; }
		HANDLE f = teil == 0 ? CreateThread(nullptr, 0, flackerFaden, nullptr, 0, nullptr) : CreateThread(nullptr, 0, taktFensterFaden, nullptr, 0, nullptr);
		Sleep(1000);
		if (teil == 0) SetCursorPos(560, 300); else SetCursorPos(GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2);
		if (lm_start(4.0f) != 0) { gFlLaeuft = 0; gTaktFensterLaeuft = 0; fclose(csv); return 1; }
		lm_setzeZeitdetail(1);
		lm_setzeGlaettung(LM_GLAETTUNG_KANTENSCHARF);
		for (int i = 0; i < 600 && lm_holeShaderOffen() > 0; i++) Sleep(1000);
		for (float z : { 4.0f, 8.0f }) {
			lm_setzeZoom(z); Sleep(3000);
			if (teil == 0) { gFlTippen = 0; Sleep(1000); holen("ruhe", z, sekunden); gFlTippen = 1; Sleep(1000); holen("tippen", z, sekunden); gFlTippen = 0; }
			else { gTaktTeiler = 1; Sleep(1000); holen("scrollen", z, sekunden); gTaktTeiler = 2; Sleep(1000); holen("video", z, sekunden); gTaktTeiler = 1; }
		}
		lm_stop();
		gFlLaeuft = 0; gTaktFensterLaeuft = 0; if (f) { WaitForSingleObject(f, 3000); CloseHandle(f); }
		Sleep(500);
	}
	fclose(csv);
	ausgabe(L"Warte-Messung fertig\n");
	return 0;
}

// Absturz-Aufzeichnung (23.12.2026: der seltene Absturz bei --lupe-datei hinterließ keine Spur): Fehlerart, Baustein + Abstand und die Aufrufkette nach
// C:\\FreieLupe\\absturz-lupenprobe.txt (nur wenn der Ordner da ist) und auf die Fehlerausgabe
static LONG WINAPI absturzMelden(EXCEPTION_POINTERS* e) {
	char t[4096]; int n = snprintf(t, sizeof t, "Absturz 0x%08lX, Faden %lu, Zeit %llu ms\n", e->ExceptionRecord->ExceptionCode, GetCurrentThreadId(), GetTickCount64());
	auto ort = [&](void* a) {
		HMODULE m = nullptr; char name[MAX_PATH] = "?";
		if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCSTR>(a), &m) && m) GetModuleFileNameA(m, name, MAX_PATH);
		const char* k = strrchr(name, '\\'); if (n < int(sizeof t) - 300) n += snprintf(t + n, sizeof t - size_t(n), "  %s+0x%llx\n", k ? k + 1 : name, (unsigned long long)(static_cast<char*>(a) - reinterpret_cast<char*>(m)));
	};
	CONTEXT c = *e->ContextRecord;
	for (int i = 0; i < 40 && c.Rip; i++) {
		ort(reinterpret_cast<void*>(c.Rip));
		DWORD64 basis = 0; RUNTIME_FUNCTION* f = RtlLookupFunctionEntry(c.Rip, &basis, nullptr);
		if (!f) { if (IsBadReadPtr(reinterpret_cast<void*>(c.Rsp), 8)) break; c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp); c.Rsp += 8; continue; }
		void* hd = nullptr; DWORD64 rahmen = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, basis, c.Rip, f, &c, &hd, &rahmen, nullptr);
	}
	fputs(t, stderr); fflush(stderr);
	const HANDLE d = CreateFileW(L"C:\\FreieLupe\\absturz-lupenprobe.txt", FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
	if (d != INVALID_HANDLE_VALUE) { DWORD g; WriteFile(d, t, DWORD(n), &g, nullptr); CloseHandle(d); }
	return EXCEPTION_EXECUTE_HANDLER;
}

int wmain(int argc, wchar_t** argv)
{
	SetUnhandledExceptionFilter(absturzMelden);
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	SetConsoleOutputCP(CP_UTF8);
	if (argc >= 3 && wcscmp(argv[1], L"--selbsttest") == 0) return selbsttest(argv[2]);
	if (argc >= 5 && wcscmp(argv[1], L"--startzeit-lauf") == 0) {
		if (argc >= 7 && wcscmp(argv[5], L"--paket") == 0) lm_setzeShaderPaket(argv[6], 1);   // nur lesbares Shader-Paket, nichts schreiben (wie auf dem Anmeldebildschirm)
		return startzeitLauf(argv[2], argv[3], wcscmp(argv[4], L"sichtbar") == 0);
	}
	if (argc >= 3 && wcscmp(argv[1], L"--shader-paket") == 0) { const int r = lm_erzeugeShaderPaket(argv[2]); ausgabe(L"Shader-Paket: %d Dateien in %ls\n", r, argv[2]); return r > 0 ? 0 : 1; }
	if (argc >= 3 && wcscmp(argv[1], L"--gpuzeit") == 0) return gpuzeit(argv[2]);
	if (argc >= 4 && wcscmp(argv[1], L"--smart-datei") == 0) { const int r = lm_smartDatei(argv[2], argv[3]); if (r != 0) ausgabe(L"--smart-datei fehlgeschlagen: %d\n", r); return r != 0; }
	// --lupe-datei ein.bmp aus.bmp ox oy zoom glaettung [entfaerben=1] [filter=0] [breite=960] [hoehe=540] [aus=0: 1 ohne Foto-Schutz, 2 ohne ortsnahe Tonfarben, 4 smart ohne Rahmenlinien-Regel, 8 alte Ecken-Regel, 16 ohne Foto-Flächen, 32 smart ohne Verbindungs-Regel am Fotorand, 64 zweifarbig mit alter Regel, 128 zweifarbig-Ringe für 100 % statt 200 %, 256 smart ohne Verlaufs-Erkennung, 1024 zweifarbig ohne die Regeln vom 28.10. (große fette Überschriften, Flächenecken), 4096 zweifarbig ohne die Linien-/Kanten-Regel vom 29.10., 8192 zweifarbig ohne die Streifen-Regel (lange Schatten/Flächen) vom 29.10., 512 Säume entfernen ohne Spitzen-Regel, 16384 smart ohne Korn-Regel (gemalte Bilder, Runde 52/53), 32768 Korn-Regel ohne Teilfenster am Bildrand (Runde 54), 65536 smart ohne die Regel "kleines Objekt ganz" (11.12.2026), 131072 kantenscharf ohne Tintenkern-Regel (11.12.2026), 262144 Tonfarben dünner Linien wie vor dem 14.12.2026, 524288 kantenscharf ohne Schwellen-Verschiebung bei hohem Zoom (18.12.2026; Messhaken: Umgebungsvariable FREIELUPE_LUECKE="0.08" setzt die Verschiebung, Standard 0.05), 1048576 smart ohne Schatten-Regel in psFoto (18.12.2026), 2097152 Säume entfernen mit den alten Schwellen der farbigen Strecke (getönter Grund, 18.12.2026), 4194304 Kachelweg (siehe lupeDatei), 8388608 smart: Foto-Entscheidung je Block wie vor dem 18.12.2026; Bits addieren]  (unsichtbar, Software-Grafik)
	if (argc >= 8 && wcscmp(argv[1], L"--lupe-datei") == 0) {
		const int r = lm_lupeDatei(argv[2], argv[3], float(_wtof(argv[4])), float(_wtof(argv[5])), float(_wtof(argv[6])), argc >= 10 ? _wtoi(argv[9]) : 0, _wtoi(argv[7]),
			argc >= 9 ? _wtoi(argv[8]) : 1, argc >= 11 ? _wtoi(argv[10]) : 960, argc >= 12 ? _wtoi(argv[11]) : 540, argc >= 13 ? _wtoi(argv[12]) : 0);
		if (r != 0) ausgabe(L"--lupe-datei fehlgeschlagen: %d\n", r);
		return r != 0;
	}
	if (argc >= 3 && wcscmp(argv[1], L"--schwach-messung") == 0) return schwachMessung(argv[2], argc >= 4 ? argv[3] : L"alles", argc >= 5 && _wtoi(argv[4]) > 0 ? _wtoi(argv[4]) : 20);
	if (argc >= 3 && wcscmp(argv[1], L"--xfont") == 0) return xfontProbe(argv[2]);
	if (argc >= 3 && wcscmp(argv[1], L"--zeiger-probe") == 0) {   // Vektorzeiger: Probebilder (unsichtbar, WARP)
		const int r = lm_zeigerProbe(ohneSchraegstrich(argv[2]).c_str());
		if (r < 0) ausgabe(L"Zeiger-Probe: Fehler beim Aufbau, Code 0x%08X\n", (unsigned)r);
		else ausgabe(L"Zeiger-Probe: %ls (uebersicht.txt, PNG), %d Form(en) nicht erkannt\n", argv[2], r);
		return r != 0;
	}
	if (argc >= 3 && wcscmp(argv[1], L"--zeiger-test") == 0) {   // nur die Vektorzeiger-Prüfungen (schnell)
		const int r = lm_zeigerTest(ohneSchraegstrich(argv[2]).c_str());
		ausgabe(L"Zeiger-Test: %d Fehlschlag/Fehlschläge\n", r);
		return r != 0;
	}
	if (argc >= 3 && wcscmp(argv[1], L"--textneu-zeit") == 0) return textNeuZeit(argv[2]);
	if (argc >= 3 && wcscmp(argv[1], L"--startzeit") == 0) return startzeit(argv[2], argc >= 4 && wcscmp(argv[3], L"sichtbar") == 0);
	if (argc >= 3 && wcscmp(argv[1], L"--etappe-b-test") == 0) return etappeBTest(argv[2]);
	if (argc >= 3 && wcscmp(argv[1], L"--rad-test") == 0) return radTest(argv[2]);
	if (argc >= 3 && wcscmp(argv[1], L"--haenger-test") == 0) return haengerTest(argv[2]);
	if (argc >= 3 && wcscmp(argv[1], L"--teilung-test") == 0) return teilungTest(argv[2]);
	if (argc >= 2 && wcscmp(argv[1], L"--tasten-loesen") == 0) { tastenLoesen(); return 0; }
	if (argc >= 3 && wcscmp(argv[1], L"--kachel-gleichheit") == 0) {   // [hw|warp], Standard hw
		CreateDirectoryW(argv[2], nullptr);
		typedef int(*KgFn)(const wchar_t*, int);
		const KgFn kg = reinterpret_cast<KgFn>(GetProcAddress(GetModuleHandleW(L"lupenmaschine.dll"), "lm_kachelGleichheit"));
		if (!kg) { ausgabe(L"Diese Maschine kennt den Kachelspeicher nicht.\n"); return 1; }
		const int r = kg(argv[2], (argc >= 4 && wcscmp(argv[3], L"warp") == 0) ? 0 : 1);
		ausgabe(L"Kachel-Gleichheit: %d Fehlschläge (Bericht kachel-gleichheit.txt)\n", r);
		return r != 0;
	}
	if (argc >= 3 && wcscmp(argv[1], L"--alltag-messung") == 0) { const int s = argc >= 4 ? _wtoi(argv[3]) : 15; const float z = argc >= 5 ? float(_wtof(argv[4])) : 4.0f; return alltagMessung(argv[2], s > 0 ? s : 15, z >= 1.0f ? z : 4.0f); }
	if (argc >= 3 && wcscmp(argv[1], L"--flacker-messung") == 0) { const int s = argc >= 4 ? _wtoi(argv[3]) : 8; return flackerMessung(argv[2], s > 0 ? s : 8); }
	if (argc >= 3 && wcscmp(argv[1], L"--warte-messung") == 0) { const int s = argc >= 4 ? _wtoi(argv[3]) : 8; return warteMessung(argv[2], s > 0 ? s : 8); }
	if (argc >= 3 && wcscmp(argv[1], L"--zoom1-messung") == 0) { const int s = argc >= 4 ? _wtoi(argv[3]) : 8; return zoom1Messung(argv[2], s > 0 ? s : 8); }
	if (argc >= 3 && wcscmp(argv[1], L"--scharf-messung") == 0) { const int s = argc >= 4 ? _wtoi(argv[3]) : 4; return scharfMessung(argv[2], s > 0 ? s : 4); }
	if (argc >= 3 && wcscmp(argv[1], L"--takt-messung") == 0) {
		int s = argc >= 4 ? _wtoi(argv[3]) : 10;
		gTaktKurz = argc >= 5 && wcscmp(argv[4], L"kurz") == 0;
		return taktMessung(argv[2], s > 0 ? s : 10);
	}
	if (argc >= 3 && wcscmp(argv[1], L"--messlauf") == 0) {
		int s = argc >= 4 ? _wtoi(argv[3]) : 5;
		return messlauf(argv[2], s > 0 ? s : 5);
	}
	if (argc >= 3 && wcscmp(argv[1], L"--messlauf-a") == 0) {
		int s = argc >= 4 ? _wtoi(argv[3]) : 4;
		return messlaufA(argv[2], s > 0 ? s : 4);
	}
	if (argc >= 3 && wcscmp(argv[1], L"--messlauf-b") == 0) {
		int s = argc >= 4 ? _wtoi(argv[3]) : 4;
		return messlaufB(argv[2], s > 0 ? s : 4);
	}
	if (argc >= 3 && wcscmp(argv[1], L"--leerlauf") == 0) {
		int s = _wtoi(argv[2]);
		return leerlauf(s > 0 ? s : 10);
	}
	Optionen opt;
	for (int i = 1; i < argc; i++) {
		int l, o, r, u; float a;
		if (wcscmp(argv[i], L"--ausnahme") == 0 && i + 1 < argc && swscanf(argv[i + 1], L"%d,%d,%d,%d", &l, &o, &r, &u) == 4 && opt.ausnahmen.size() < 64) {
			opt.ausnahmen.insert(opt.ausnahmen.end(), { l, o, r, u }); i++;
		} else if (wcscmp(argv[i], L"--ansicht") == 0 && i + 1 < argc && swscanf(argv[i + 1], L"%d,%f", &l, &a) == 2) {
			opt.ansichtArt = l; opt.ansichtAnteil = a; i++;
		} else if (wcscmp(argv[i], L"--sekunden") == 0 && i + 1 < argc) {
			opt.sekunden = _wtoi(argv[i + 1]); i++;
		} else {
			ausgabe(L"Aufruf: lupenprobe.exe [--selbsttest <ordner> | --messlauf <ordner> [sekunden]]\n"
				L"        lupenprobe.exe [--ausnahme l,o,r,u]... [--ansicht art,anteil] [--sekunden n]\n");
			return 2;
		}
	}
	return vonHand(opt);
}
