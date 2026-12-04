// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - schwebender Knopf (28.10.2026): kleiner halbdurchsichtiger Rundknopf, der über allem liegt, solange das Bedienfenster klein gemacht ist.
// Wird in lupenmaschine.cpp eingebunden (hinter textneu.inc) und gehört NICHT zur Lupe: eigener Faden mit eigener Nachrichtenschleife, damit er auch
// bei ausgeschalteter Lupe steht (lm_start ist nicht nötig). Siehe lupenmaschine.h (lm_setzeKnopf ...).
//
// Fenster wie das Griff-Fenster der Teilung: WS_EX_TOPMOST schon bei CreateWindowEx (nur so landet es im UIAccess-Band, ein späteres SetWindowPos reicht nicht),
// geschichtet (Deckkraft), nimmt nie den Fokus, von Bildschirmfotos und der eigenen Erfassung ausgenommen (die Lupe vergrößert ihn nicht).
// Darin ein echtes BUTTON-Kindfenster (selbst gezeichnet): NVDA liest Fenstertext als Name und "Schaltfläche" als Rolle.
// Klick (ohne Ziehen) zählt gKnopfKlick, Ziehen verschiebt das Fenster und zählt gKnopfGezogen; Python fragt beides mit lm_holeKnopf ab.

constexpr UINT KN_ANWENDEN = WM_APP + 41;   // Einstellung (Lage, Größe, Farben, Text, Deckkraft) auf das Fenster übertragen
constexpr UINT KN_ENDE = WM_APP + 42;       // Fenster abbauen, Faden beenden

struct KnopfEinstellung {
	int x = 0, y = 0, groesse = 56;
	int deckkraft = 153;                     // 0..255 (60 %)
	uint32_t grund = 0xF2C200, vorn = 0x000000;   // 0x00RRGGBB
	std::wstring text = L"NVZoom";
};
std::mutex gKnopfSperre;                     // Einstellung (kurz, nur kopieren)
KnopfEinstellung gKnopfEin;
std::mutex gKnopfLebenSperre;                // Anlegen und Abbauen des Fadens nacheinander
std::atomic<bool> gKnopfFadenLaeuft{ false };
std::atomic<int32_t> gKnopfKlick{ 0 }, gKnopfGezogen{ 0 }, gKnopfZieht{ 0 };   // Zähler zählen nur hoch (auch über mehrere Starts)
std::atomic<int> gKnopfAlpha{ 153 };         // Deckkraft im Ruhezustand; unter der Maus ist der Knopf voll deckend
HANDLE gKnopfBereit = nullptr, gKnopfEnde = nullptr;

// ---------- reine Funktionen (im Selbsttest geprüft) ----------
// Deckkraft 0..1 -> 0..255; nie ganz unsichtbar (mindestens 10 %), Unsinn (NaN) gilt als 60 %.
int knopfAlphaVon(float d) {
	if (!(d == d)) return 153;
	return int(std::lround(std::min(1.0f, std::max(0.1f, d)) * 255.0f));
}
int knopfGroesseBegrenzt(int g) { return std::min(512, std::max(24, g)); }
// Ab wie vielen Pixeln Weg zählt eine Mausbewegung als Ziehen (kleine Zitterer beim Klicken nicht): ein Zehntel des Knopfs, mindestens 4.
int knopfZiehSchwelle(int groesse) { return std::max(4, groesse / 10); }
bool knopfIstZiehen(int dx, int dy, int groesse) { return std::max(std::abs(dx), std::abs(dy)) > knopfZiehSchwelle(groesse); }

// ---------- Zeichnen ----------
static COLORREF knopfFarbe(uint32_t rgb) { return RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF); }

static void knopfMalen(HWND k) {
	PAINTSTRUCT ps; HDC dc = BeginPaint(k, &ps);
	RECT rc; GetClientRect(k, &rc);
	const int g = std::max<int>(1, rc.right);
	KnopfEinstellung e; { std::lock_guard<std::mutex> s(gKnopfSperre); e = gKnopfEin; }
	const int S = 3, G = g * S;   // dreifach überabgetastet, dann mit HALFTONE verkleinert: glatte Kanten
	HDC m = CreateCompatibleDC(dc);
	HBITMAP bm = CreateCompatibleBitmap(dc, G, G);
	HGDIOBJ altBm = SelectObject(m, bm);
	const COLORREF grund = knopfFarbe(e.grund), vorn = knopfFarbe(e.vorn);
	HBRUSH pinsel = CreateSolidBrush(grund);
	RECT alles{ 0, 0, G, G }; FillRect(m, &alles, pinsel);
	auto stift = [&](int breite) {
		LOGBRUSH lb{ BS_SOLID, vorn, 0 };
		return ExtCreatePen(PS_GEOMETRIC | PS_SOLID | PS_ENDCAP_ROUND | PS_JOIN_ROUND, DWORD(std::max(1, breite)), &lb, 0, nullptr);
	};
	SelectObject(m, GetStockObject(NULL_BRUSH));
	{ // Außenring
		const int rb = std::max(2, G / 22);
		HPEN p = stift(rb); HGDIOBJ alt = SelectObject(m, p);
		Ellipse(m, rb / 2, rb / 2, G - rb / 2, G - rb / 2);
		SelectObject(m, alt); DeleteObject(p);
	}
	{ // Lupe: Glas und Griff
		const double cx = 0.45 * G, cy = 0.45 * G, r = 0.19 * G;
		HPEN p = stift(int(0.075 * G)); HGDIOBJ alt = SelectObject(m, p);
		Ellipse(m, int(cx - r), int(cy - r), int(cx + r), int(cy + r));
		SelectObject(m, alt); DeleteObject(p);
		HPEN p2 = stift(int(0.10 * G)); alt = SelectObject(m, p2);
		MoveToEx(m, int(cx + r * 0.72), int(cy + r * 0.72), nullptr);
		LineTo(m, int(0.74 * G), int(0.74 * G));
		SelectObject(m, alt); DeleteObject(p2);
	}
	SetStretchBltMode(dc, HALFTONE); SetBrushOrgEx(dc, 0, 0, nullptr);
	StretchBlt(dc, 0, 0, g, g, m, 0, 0, G, G, SRCCOPY);
	SelectObject(m, altBm); DeleteObject(bm); DeleteDC(m); DeleteObject(pinsel);
	EndPaint(k, &ps);
}

// ---------- Fenster ----------
struct KnopfZiehen { bool unten = false, zieht = false, verfolgt = false; POINT start{}; POINT fensterStart{}; };
static KnopfZiehen gKnZ;           // gehört dem Knopf-Faden
static WNDPROC gKnKindAlt = nullptr;

static void knopfAlphaSetzen(HWND top, bool hell) {
	SetLayeredWindowAttributes(top, 0, BYTE(hell ? 255 : gKnopfAlpha.load()), LWA_ALPHA);
}

static void knopfAnwenden(HWND top) {
	KnopfEinstellung e; { std::lock_guard<std::mutex> s(gKnopfSperre); e = gKnopfEin; }
	const int g = knopfGroesseBegrenzt(e.groesse);
	gKnopfAlpha = e.deckkraft;
	HWND kind = GetWindow(top, GW_CHILD);
	SetWindowPos(top, HWND_TOPMOST, e.x, e.y, g, g, SWP_NOACTIVATE);
	if (kind) {
		SetWindowPos(kind, nullptr, 0, 0, g, g, SWP_NOZORDER | SWP_NOACTIVATE);
		wchar_t jetzt[256] = L"";
		GetWindowTextW(kind, jetzt, 256);
		if (e.text != jetzt) SetWindowTextW(kind, e.text.c_str());   // nur bei Änderung: jede Änderung des Namens löst bei NVDA ein Ereignis aus
		if (HRGN r = CreateEllipticRgn(0, 0, g + 1, g + 1)) { if (!SetWindowRgn(kind, r, TRUE)) DeleteObject(r); }
		InvalidateRect(kind, nullptr, FALSE);
	}
	if (HRGN r = CreateEllipticRgn(0, 0, g + 1, g + 1)) { if (!SetWindowRgn(top, r, TRUE)) DeleteObject(r); }
	knopfAlphaSetzen(top, gKnZ.verfolgt || gKnZ.unten);
}

static LRESULT CALLBACK knopfProzedur(HWND h, UINT m, WPARAM w, LPARAM l) {
	switch (m) {
	case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
	case WM_ERASEBKGND: return 1;
	case KN_ANWENDEN: knopfAnwenden(h); return 0;
	case KN_ENDE: DestroyWindow(h); return 0;
	case WM_DESTROY: PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(h, m, w, l);
}

static LRESULT CALLBACK knopfKindProzedur(HWND k, UINT m, WPARAM w, LPARAM l) {
	HWND top = GetParent(k);
	auto bildschirmPunkt = [&](LPARAM lp) { POINT p{ short(LOWORD(lp)), short(HIWORD(lp)) }; ClientToScreen(k, &p); return p; };   // immer die echte Mausstelle, auch wenn das Fenster mitwandert
	KnopfZiehen& z = gKnZ;
	switch (m) {
	case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
	case WM_ERASEBKGND: return 1;
	case WM_PAINT: knopfMalen(k); return 0;
	case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32649) /* IDC_HAND */)); return TRUE;
	case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
		SetCapture(k);
		z.unten = true; z.zieht = false; z.start = bildschirmPunkt(l);
		RECT r{}; GetWindowRect(top, &r); z.fensterStart = { r.left, r.top };
		knopfAlphaSetzen(top, true);
		return 0;
	}
	case WM_MOUSEMOVE: {
		if (!z.verfolgt) { TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, k, 0 }; TrackMouseEvent(&t); z.verfolgt = true; knopfAlphaSetzen(top, true); }
		if (z.unten) {
			const POINT p = bildschirmPunkt(l);
			RECT r{}; GetClientRect(k, &r);
			const int dx = p.x - z.start.x, dy = p.y - z.start.y;
			if (!z.zieht && knopfIstZiehen(dx, dy, int(r.right))) { z.zieht = true; gKnopfZieht = 1; }
			if (z.zieht) SetWindowPos(top, nullptr, z.fensterStart.x + dx, z.fensterStart.y + dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
		}
		return 0;
	}
	case WM_LBUTTONUP: {
		if (z.unten) {
			const bool war = z.zieht;
			z.unten = z.zieht = false; gKnopfZieht = 0;   // VOR ReleaseCapture: WM_CAPTURECHANGED ist dann kein Abbruch
			if (GetCapture() == k) ReleaseCapture();
			if (war) gKnopfGezogen++; else gKnopfKlick++;
			if (!z.verfolgt) knopfAlphaSetzen(top, false);
		}
		return 0;
	}
	case WM_CAPTURECHANGED:
		if (z.unten) { z.unten = z.zieht = false; gKnopfZieht = 0; }   // Capture verloren, ohne dass die Taste losgelassen wurde: weder Klick noch Ziehen
		return 0;
	case WM_MOUSELEAVE:
		z.verfolgt = false;
		if (!z.unten) knopfAlphaSetzen(top, false);
		return 0;
	case BM_CLICK: gKnopfKlick++; return 0;   // NVDA "Aktivieren" (accDoDefaultAction) und Tastatur
	case WM_KEYUP:
		if (w == VK_SPACE || w == VK_RETURN) { gKnopfKlick++; return 0; }
		break;
	}
	return CallWindowProcW(gKnKindAlt, k, m, w, l);
}

static void knopfFaden() {
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   // Pixel sind echte Bildschirm-Pixel, wie die Werte aus Python
	WNDCLASSEXW wc{ sizeof(wc) };
	wc.lpfnWndProc = knopfProzedur; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"FreieLupeKnopf";
	RegisterClassExW(&wc);   // zweiter Lauf: "Klasse existiert" - harmlos
	KnopfEinstellung e; { std::lock_guard<std::mutex> s(gKnopfSperre); e = gKnopfEin; }
	const int g = knopfGroesseBegrenzt(e.groesse);
	gKnZ = KnopfZiehen{};
	HWND top = CreateWindowExW(WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, L"NVZoom", WS_POPUP,
		e.x, e.y, g, g, nullptr, nullptr, wc.hInstance, nullptr);
	HWND kind = top ? CreateWindowExW(0, L"BUTTON", e.text.c_str(), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, g, g, top, nullptr, wc.hInstance, nullptr) : nullptr;
	if (!top || !kind) {
		if (top) DestroyWindow(top);
		gKnopfH = nullptr; gKnopfFadenLaeuft = false;
		SetEvent(gKnopfBereit); SetEvent(gKnopfEnde);
		return;
	}
	gKnKindAlt = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(kind, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(knopfKindProzedur)));
	SetWindowDisplayAffinity(top, WDA_EXCLUDEFROMCAPTURE);   // schlägt es fehl (altes Windows), bleibt der Knopf bedienbar - nur die Lupe vergrößert ihn dann mit
	gKnopfH = top;
	knopfAnwenden(top);
	ShowWindow(top, SW_SHOWNOACTIVATE);
	SetWindowPos(top, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	SetEvent(gKnopfBereit);
	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
	gKnopfH = nullptr; gKnopfFadenLaeuft = false;
	SetEvent(gKnopfEnde);
}

// Beide unter gKnopfLebenSperre aufrufen.
static void knopfStarten() {
	if (!gKnopfBereit) gKnopfBereit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	if (!gKnopfEnde) gKnopfEnde = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	ResetEvent(gKnopfBereit); ResetEvent(gKnopfEnde);
	gKnopfFadenLaeuft = true;
	std::thread(knopfFaden).detach();
	WaitForSingleObject(gKnopfBereit, 3000);
}
static void knopfBeenden() {
	if (!gKnopfFadenLaeuft.load()) return;
	HWND h = gKnopfH.load();
	ResetEvent(gKnopfEnde);
	if (h) PostMessageW(h, KN_ENDE, 0, 0);
	WaitForSingleObject(gKnopfEnde, 2000);
}
static void knopfNeuAnwenden() { if (HWND h = gKnopfH.load()) PostMessageW(h, KN_ANWENDEN, 0, 0); }

// ---------- C-Schnittstelle ----------
LM_API void lm_setzeKnopf(int an, int x, int y, int groesse, float deckkraft) {
	std::lock_guard<std::mutex> leben(gKnopfLebenSperre);
	if (!an) { knopfBeenden(); return; }
	{ std::lock_guard<std::mutex> s(gKnopfSperre); gKnopfEin.x = x; gKnopfEin.y = y; gKnopfEin.groesse = knopfGroesseBegrenzt(groesse); gKnopfEin.deckkraft = knopfAlphaVon(deckkraft); }
	if (!gKnopfFadenLaeuft.load()) knopfStarten(); else knopfNeuAnwenden();
}
LM_API void lm_setzeKnopfText(const wchar_t* text) {
	std::lock_guard<std::mutex> leben(gKnopfLebenSperre);
	{ std::lock_guard<std::mutex> s(gKnopfSperre); gKnopfEin.text = (text && *text) ? text : L"NVZoom"; }
	knopfNeuAnwenden();
}
LM_API void lm_setzeKnopfFarben(uint32_t grund, uint32_t vorn) {
	std::lock_guard<std::mutex> leben(gKnopfLebenSperre);
	{ std::lock_guard<std::mutex> s(gKnopfSperre); gKnopfEin.grund = grund & 0xFFFFFF; gKnopfEin.vorn = vorn & 0xFFFFFF; }
	knopfNeuAnwenden();
}
LM_API int lm_holeKnopf(LmKnopf* aus) {
	if (!aus || aus->groesse < int32_t(sizeof(LmKnopf))) return 0;
	aus->klickZaehler = gKnopfKlick.load(); aus->gezogenZaehler = gKnopfGezogen.load(); aus->zieht = gKnopfZieht.load();
	aus->x = aus->y = aus->durchmesser = 0;
	HWND h = gKnopfH.load();
	RECT r{};
	if (!h || !IsWindow(h) || !GetWindowRect(h, &r)) return 0;
	aus->x = r.left; aus->y = r.top; aus->durchmesser = r.right - r.left;
	return 1;
}

// ---------- Selbsttest (unsichtbar: das Fenster steht weit außerhalb jedes Bildschirms) ----------
static void knopfSelbsttest(const std::function<void(bool, const std::string&)>& pruefe) {
	pruefe(knopfAlphaVon(0.6f) == 153 && knopfAlphaVon(1.0f) == 255 && knopfAlphaVon(0.0f) == 26 && knopfAlphaVon(5.0f) == 255 && knopfAlphaVon(std::nanf("")) == 153,
		"Knopf Deckkraft: 0,6 -> 153, 1 -> 255, nie unter 10 % (0 -> 26), über 1 geklemmt, Unsinn (NaN) gilt als 60 %");
	pruefe(knopfGroesseBegrenzt(1) == 24 && knopfGroesseBegrenzt(112) == 112 && knopfGroesseBegrenzt(9999) == 512
		&& knopfZiehSchwelle(112) == 11 && knopfZiehSchwelle(20) == 4,
		"Knopf Größe: von 24 bis 512 Pixel begrenzt; Zieh-Schwelle ein Zehntel des Knopfs, mindestens 4 Pixel");
	pruefe(!knopfIstZiehen(3, -2, 112) && knopfIstZiehen(12, 0, 112) && knopfIstZiehen(0, -12, 112) && !knopfIstZiehen(11, 11, 112) && knopfIstZiehen(4, 0, 20) == false && knopfIstZiehen(5, 0, 20),
		"Knopf Ziehen: kleines Zittern (bis zur Schwelle) ist ein Klick, größere Bewegung in x oder y ist Ziehen (Gegenprobe: knapp darunter bleibt Klick)");
	LmKnopf k{}; k.groesse = sizeof(LmKnopf);
	pruefe(sizeof(LmKnopf) == 32 && offsetof(LmKnopf, x) == 4 && offsetof(LmKnopf, klickZaehler) == 16 && offsetof(LmKnopf, gezogenZaehler) == 20 && offsetof(LmKnopf, zieht) == 24,
		"Knopf: Struktur LmKnopf ist 32 Byte groß, Felder an den abgesprochenen Stellen (für Python/ctypes)");
	LmKnopf klein{}; klein.groesse = 8; klein.klickZaehler = 77;
	pruefe(lm_holeKnopf(nullptr) == 0 && lm_holeKnopf(&klein) == 0 && klein.klickZaehler == 77,
		"Gegenprobe lm_holeKnopf: nullptr und zu kleine groesse werden abgelehnt, nichts wird geschrieben");
	const int ox = -20000, oy = -20000;   // weit außerhalb jedes Bildschirms: nichts zu sehen, nichts im Weg
	lm_setzeKnopfText(L"Prüfknopf");
	lm_setzeKnopf(1, ox, oy, 80, 0.6f);
	HWND h = gKnopfH.load();
	pruefe(h && IsWindow(h) && lm_holeKnopf(&k) == 1, "Knopf: lm_setzeKnopf(1) legt das Fenster an, lm_holeKnopf meldet es");
	if (!h || !IsWindow(h)) { lm_setzeKnopf(0, 0, 0, 0, 0); return; }
	wchar_t klasse[64] = L""; GetClassNameW(h, klasse, 64);
	const LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
	RECT r{}; GetWindowRect(h, &r);
	DWORD affinitaet = 0; const BOOL affOk = GetWindowDisplayAffinity(h, &affinitaet);
	pruefe(wcscmp(klasse, L"FreieLupeKnopf") == 0 && (ex & WS_EX_TOPMOST) && (ex & WS_EX_LAYERED) && (ex & WS_EX_NOACTIVATE) && (ex & WS_EX_TOOLWINDOW),
		"Knopf: Klasse FreieLupeKnopf, oberstes Fenster bei CreateWindowEx (UIAccess-Band), geschichtet, nimmt nie den Fokus, nicht in Alt+Tab");
	pruefe(r.left == ox && r.top == oy && r.right - r.left == 80 && r.bottom - r.top == 80 && k.x == ox && k.y == oy && k.durchmesser == 80,
		"Knopf: Lage und Größe stimmen (80 Pixel), lm_holeKnopf meldet dieselben Werte");
	pruefe(affOk && affinitaet == WDA_EXCLUDEFROMCAPTURE, "Knopf: von Bildschirmfotos und der Erfassung ausgenommen (die Lupe vergrößert ihn nicht)");
	HWND kind = GetWindow(h, GW_CHILD);
	wchar_t kk[64] = L"", kt[64] = L""; if (kind) { GetClassNameW(kind, kk, 64); GetWindowTextW(kind, kt, 64); }
	pruefe(kind && _wcsicmp(kk, L"Button") == 0 && wcscmp(kt, L"Prüfknopf") == 0 && (GetWindowLongW(kind, GWL_STYLE) & BS_OWNERDRAW),
		"Knopf: darin ein BUTTON-Kindfenster mit dem Namen aus lm_setzeKnopfText (so liest NVDA 'Name, Schaltfläche')");
	if (!kind) { lm_setzeKnopf(0, 0, 0, 0, 0); return; }
	// Klick ohne Bewegung
	const int k0 = gKnopfKlick.load(), g0 = gKnopfGezogen.load();
	SendMessageW(kind, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
	const int zieht1 = gKnopfZieht.load();
	SendMessageW(kind, WM_LBUTTONUP, 0, MAKELPARAM(40, 40));
	pruefe(gKnopfKlick.load() == k0 + 1 && gKnopfGezogen.load() == g0 && zieht1 == 0, "Knopf: Drücken und Loslassen am selben Punkt = ein Klick, kein Ziehen");
	// Kleines Zittern (3 Pixel) bleibt ein Klick
	SendMessageW(kind, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
	SendMessageW(kind, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(42, 41));
	SendMessageW(kind, WM_LBUTTONUP, 0, MAKELPARAM(42, 41));
	GetWindowRect(h, &r);
	pruefe(gKnopfKlick.load() == k0 + 2 && gKnopfGezogen.load() == g0 && r.left == ox && r.top == oy, "Knopf: Zittern von 2 Pixeln beim Klicken verschiebt nichts und zählt als Klick");
	// Ziehen: 20 nach rechts, 10 nach unten
	SendMessageW(kind, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
	SendMessageW(kind, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(60, 50));
	const int zieht2 = gKnopfZieht.load();
	SendMessageW(kind, WM_LBUTTONUP, 0, MAKELPARAM(60, 50));
	GetWindowRect(h, &r);
	pruefe(gKnopfGezogen.load() == g0 + 1 && gKnopfKlick.load() == k0 + 2 && zieht2 == 1 && gKnopfZieht.load() == 0 && r.left == ox + 20 && r.top == oy + 10,
		"Knopf: Ziehen verschiebt das Fenster um genau den Weg (20/10), zählt als Gezogen und NICHT als Klick (Gegenprobe), 'zieht' ist währenddessen 1");
	pruefe(lm_holeKnopf(&k) == 1 && k.x == ox + 20 && k.y == oy + 10 && k.klickZaehler == k0 + 2 && k.gezogenZaehler == g0 + 1,
		"Knopf: lm_holeKnopf meldet die neue Lage und die Zähler");
	// Abbruch durch verlorenes Capture zählt weder Klick noch Ziehen
	SendMessageW(kind, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(40, 40));
	SendMessageW(kind, WM_CAPTURECHANGED, 0, 0);
	SendMessageW(kind, WM_LBUTTONUP, 0, MAKELPARAM(40, 40));
	pruefe(gKnopfKlick.load() == k0 + 2 && gKnopfGezogen.load() == g0 + 1, "Gegenprobe Knopf: verlorenes Capture mitten im Drücken zählt weder als Klick noch als Ziehen");
	// Programmatisch (NVDA "Aktivieren", Tastatur)
	SendMessageW(kind, BM_CLICK, 0, 0);
	SendMessageW(kind, WM_KEYUP, VK_SPACE, 0);
	SendMessageW(kind, WM_KEYUP, 'A', 0);
	pruefe(gKnopfKlick.load() == k0 + 4, "Knopf: BM_CLICK und Leertaste lösen aus (je ein Klick), eine andere Taste nicht (Gegenprobe)");
	// Neue Einstellung: Lage, Größe, Text, Deckkraft
	lm_setzeKnopfText(L"Zweiter Name");
	lm_setzeKnopf(1, ox + 100, oy + 50, 120, 1.0f);
	bool ok = false; for (int i = 0; i < 100 && !ok; i++) { GetWindowRect(h, &r); GetWindowTextW(kind, kt, 64); ok = r.left == ox + 100 && r.right - r.left == 120 && wcscmp(kt, L"Zweiter Name") == 0; if (!ok) Sleep(10); }
	pruefe(ok && r.top == oy + 50 && r.bottom - r.top == 120 && gKnopfAlpha.load() == 255 && gKnopfH.load() == h, "Knopf: neue Lage, Größe (120), Name und Deckkraft werden auf dasselbe Fenster übertragen");
	// Abbauen und wieder aufbauen
	lm_setzeKnopf(0, 0, 0, 0, 0);
	const bool weg = !IsWindow(h) && gKnopfH.load() == nullptr && lm_holeKnopf(&k) == 0;
	lm_setzeKnopf(0, 0, 0, 0, 0);   // zweimal aus ist harmlos
	pruefe(weg, "Knopf: lm_setzeKnopf(0) baut das Fenster ab (IsWindow falsch, lm_holeKnopf 0); zweimal aus ist harmlos");
	lm_setzeKnopf(1, ox, oy, 60, 0.5f);
	HWND h2 = gKnopfH.load();
	pruefe(h2 && IsWindow(h2) && lm_holeKnopf(&k) == 1 && k.durchmesser == 60, "Gegenprobe Knopf: nach dem Abbau lässt er sich wieder anlegen (neuer Faden, Größe 60)");
	lm_setzeKnopf(0, 0, 0, 0, 0);
	lm_setzeKnopfText(L"NVZoom");
}
