// Bildvergleich: dieselbe Stelle eines Testbilds, vergrößert
//   Phase 0: Testbild ohne Lupe
//   Phase 1: Windows-Lupen-Schnittstelle (MagSetFullscreenTransform) - so arbeitet die NVDA-Lupe heute
//   Phase 2: Freie Lupe, bikubisch
//   Phase 3: Freie Lupe, ohne Glättung
//   Phase 4: Freie Lupe, zweifarbig
// Jede Phase dauert PHASE_MS. Der Mac macht in der Mitte jeder Phase ein Bildschirmfoto der VM.
// Aufruf: vergleich.exe [zoom]   (Standard 4)
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include "../engine/lupenmaschine.h"

static const DWORD PHASE_MS = 6000;
static const int MITTE_X = 330, MITTE_Y = 150; // Stelle im Testbild, die vergrößert wird

static LRESULT CALLBACK wp(HWND h, UINT m, WPARAM w, LPARAM l) {
	if (m == WM_PAINT) {
		PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
		RECT r; GetClientRect(h, &r); FillRect(dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));
		SetBkMode(dc, TRANSPARENT);
		const wchar_t* t = L"Freie Lupe: Äpfel, Öl, Übung, Größe 0123456789 - Kind mit Sehbehinderung liest.";
		int y = 20;
		for (int px : { 11, 13, 16, 20, 28, 40 }) {
			HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
			HGDIOBJ a = SelectObject(dc, f); TextOutW(dc, 20, y, t, (int)wcslen(t)); SelectObject(dc, a); DeleteObject(f);
			y += px + 12;
		}
		EndPaint(h, &ps); return 0;
	}
	return DefWindowProcW(h, m, w, l);
}

// Meldet dem Mac die laufende Phase (er fotografiert erst danach).
static void phase(int n) {
	// Über den geteilten Mac-Ordner: der Mac sieht die Datei sofort (eine Abfrage in die VM dauert 3 s).
	for (const wchar_t* pfad : { L"\\\\Mac\\Home\\Entwicklung\\NVDA-Lupe\\probe\\build\\vergleich\\phase.txt", L"C:\\FreieLupe\\phase.txt" }) {
		FILE* f = _wfopen(pfad, L"wb");
		if (f) { fprintf(f, "%d", n); fclose(f); }
	}
}

static void warte(DWORD ms) {
	DWORD ende = GetTickCount() + ms;
	while ((int)(ende - GetTickCount()) > 0) { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(10); }
}

int wmain(int argc, wchar_t** argv) {
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	const float zoom = argc > 1 ? (float)_wtof(argv[1]) : 4.0f;
	const int b = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
	WNDCLASSW wc{}; wc.lpfnWndProc = wp; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"Testbild";
	wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassW(&wc);
	HWND w = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, L"Testbild", WS_POPUP, 0, 0, b, h, nullptr, nullptr, wc.hInstance, nullptr);
	ShowWindow(w, SW_SHOW); SetForegroundWindow(w);
	SetCursorPos(b - 5, h - 5); // Maus aus dem Bild
	warte(1000); phase(0);
	warte(PHASE_MS); // Phase 0

	typedef BOOL(WINAPI * Init)(); typedef BOOL(WINAPI * Trans)(float, int, int);
	HMODULE mag = LoadLibraryW(L"magnification.dll");
	Init magInit = (Init)GetProcAddress(mag, "MagInitialize"), magEnde = (Init)GetProcAddress(mag, "MagUninitialize");
	Trans magTrans = (Trans)GetProcAddress(mag, "MagSetFullscreenTransform");
	BOOL ok = magInit && magInit() && magTrans(zoom, int(MITTE_X - b / (2 * zoom)), int(MITTE_Y - h / (2 * zoom)));
	printf("Windows-Lupe: %s\n", ok ? "an" : "FEHLER");
	fflush(stdout);
	warte(500); phase(1);
	warte(PHASE_MS); // Phase 1
	if (magTrans) magTrans(1.0f, 0, 0);
	if (magEnde) magEnde();

	int hr = lm_start(zoom);
	printf("Freie Lupe: %s (0x%08X)\n", hr == 0 ? "an" : "FEHLER", (unsigned)hr);
	fflush(stdout);
	// Fokus erst setzen, wenn die Maschine läuft (die Maus steht danach still)
	warte(300); lm_setzeFokus(MITTE_X, MITTE_Y);
	const int glaettung[] = { 2, 0, 0 }, filter[] = { 0, 0, 3 };
	for (int p = 0; p < 3; p++) {
		lm_setzeGlaettung(glaettung[p]); lm_setzeFilter(filter[p]); lm_setzeFokus(MITTE_X, MITTE_Y);
		warte(700); phase(2 + p);
		warte(PHASE_MS); // Phasen 2, 3, 4
	}
	LmMesswerte m{}; lm_holeMesswerte(&m);
	lm_stop();
	printf("Messwerte: %.1f Bilder/s, Zeichenzeit %.2f ms (max %.2f), Fehler 0x%08X\n", m.bilderJeSekunde, m.zeichenzeitMs, m.zeichenzeitMaxMs, (unsigned)m.fehler);
	DestroyWindow(w);
	phase(9);
	return 0;
}
