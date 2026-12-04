// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// schriftquelle.exe - Quelle und Wahrheit für den Schrift-Prüfstand (Dirigent A1, 29.11.2026)
//
// Aufruf: schriftquelle.exe <ausgabe.bmp> <modus> <pt> <zoom> "<text>" [zeilenabstand]
//   modus: ct   = DirectWrite ClearType (natürlich symmetrisch, OHNE Hinting/Rasteranpassung) -> RGB = Teilpixel-Deckung
//          gr   = DirectWrite Graustufen (ebenso ohne Hinting)                                -> R=G=B = Deckung
//          gdi  = GDI ClearType (wie klassische Win32-Programme, MIT Hinting), gdi1 = 1 Bit, gdigr = GDI Graustufen
//          gdiw/gdiw1/gdiwgr = WAHRHEIT dazu: gehinteter Umriss (GetGlyphOutline) zoom-fach gefüllt; gdiwu = ungehintet (Gegenprobe), Runde 15.
//          GetGlyphOutline hintet immer wie 1 Bit (alle drei gleich): exakt für gdi1; GDI-Graustufen/ClearType hinten x NICHT auf ganze Pixel.
//          gdiwct = Näherung für ClearType: Umriss mit 16-fach breiter x-Achse gehintet (y am Raster, x fast frei) und zurückgerechnet.
//   zoom:  1 = Quelle; >1 = Wahrheit: dieselben Glyphen mit em*zoom, Lage*zoom, Graustufen (geometrisch deckungsgleich zur Quelle,
//          weil weder Quelle noch Wahrheit an das Pixelraster angepasst werden). Bei gdi wird zoom ignoriert.
//   Text: "|" trennt Zeilen. Schrift Segoe UI, 96 dpi (pt * 96/72 px).
// Ausgabe: 24-Bit-BMP, Deckung 0..255 (255 = volle Tinte). Größe: Quelle 8 px Rand, Breite nach Textlänge; Wahrheit = Quelle * zoom.
// Bauen: clang++ -std=c++20 -O2 -static -municode -o schriftquelle.exe schriftquelle.cpp -ldwrite -lgdi32 -luser32
#include <windows.h>
#include <dwrite_2.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static void schreibeBmp24(const wchar_t* pfad, int b, int h, const std::vector<uint8_t>& rgb) {   // rgb: oben zuerst, je Pixel R,G,B
	const int abstand = (b * 3 + 3) & ~3;
	BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{};
	ih.biSize = sizeof ih; ih.biWidth = b; ih.biHeight = -h; ih.biPlanes = 1; ih.biBitCount = 24; ih.biCompression = BI_RGB;
	fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + abstand * h;
	FILE* f = _wfopen(pfad, L"wb"); if (!f) return;
	fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
	std::vector<uint8_t> zeile(abstand, 0);
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < b; x++) { zeile[x * 3 + 0] = rgb[(size_t(y) * b + x) * 3 + 2]; zeile[x * 3 + 1] = rgb[(size_t(y) * b + x) * 3 + 1]; zeile[x * 3 + 2] = rgb[(size_t(y) * b + x) * 3 + 0]; }
		fwrite(zeile.data(), 1, abstand, f);
	}
	fclose(f);
}

static std::vector<std::wstring> zeilenVon(const std::wstring& t) {
	std::vector<std::wstring> z; std::wstring akt;
	for (wchar_t c : t) { if (c == L'|') { z.push_back(akt); akt.clear(); } else akt += c; }
	z.push_back(akt); return z;
}

static int gdiQuelle(const wchar_t* aus, float pt, const std::vector<std::wstring>& zeilen, float zeilenAbstand, DWORD qualitaet = CLEARTYPE_QUALITY) {
	const int px = int(std::lround(pt * 96.0 / 72.0));
	HDC dc = CreateCompatibleDC(nullptr);
	HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, qualitaet, DEFAULT_PITCH, L"Segoe UI");
	HGDIOBJ alt = SelectObject(dc, f);
	int breite = 16; const int zh = int(std::ceil(px * zeilenAbstand));
	for (auto& z : zeilen) { SIZE s{}; GetTextExtentPoint32W(dc, z.c_str(), int(z.size()), &s); breite = std::max(breite, int(s.cx) + 16); }
	const int hoehe = int(zeilen.size()) * zh + 16;
	BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = breite; bi.bmiHeader.biHeight = -hoehe; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
	void* bits = nullptr; HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	HGDIOBJ altBm = SelectObject(dc, bm);
	RECT r{ 0, 0, breite, hoehe }; HBRUSH weiss = (HBRUSH)GetStockObject(WHITE_BRUSH); FillRect(dc, &r, weiss);
	SetTextColor(dc, RGB(0, 0, 0)); SetBkMode(dc, TRANSPARENT);
	for (size_t i = 0; i < zeilen.size(); i++) TextOutW(dc, 8, 8 + int(i) * zh, zeilen[i].c_str(), int(zeilen[i].size()));
	GdiFlush();
	std::vector<uint8_t> rgb(size_t(breite) * hoehe * 3);
	const uint8_t* p = (const uint8_t*)bits;
	for (size_t i = 0; i < size_t(breite) * hoehe; i++) { rgb[i * 3 + 0] = 255 - p[i * 4 + 2]; rgb[i * 3 + 1] = 255 - p[i * 4 + 1]; rgb[i * 3 + 2] = 255 - p[i * 4 + 0]; }   // Deckung = 255 - Helligkeit (schwarz auf weiß)
	SelectObject(dc, altBm); SelectObject(dc, alt); DeleteObject(bm); DeleteObject(f); DeleteDC(dc);
	schreibeBmp24(aus, breite, hoehe, rgb);
	wprintf(L"%d %d\n", breite, hoehe);
	return 0;
}

// Wahrheit FÜR gehintete GDI-Schrift (Dirigent Runde 15): der Umriss MIT Hinting (GetGlyphOutline GGO_NATIVE, so wie GDI ihn bei dieser
// Pixelgröße an das Raster angepasst hat) an denselben Stellen wie TextOut (GDI-Vorschübe aus GetTextExtentExPoint), FEIN-fach gefüllt
// (WINDING = TrueType-Regel). Ergebnis: Deckung 0/255 im FEIN-fachen Raster derselben Leinwand wie gdiQuelle -> deckungsgleich durch die Bauart,
// SOFERN GDI beim Zeichnen denselben gehinteten Umriss benutzt (prüft schrift-pruefstand.py: Lage, 1-Bit-Mitten, Flächenmittel gegen die Quelle).
// hint: GGO_NATIVE (gehintet) oder GGO_NATIVE|GGO_UNHINTED (Gegenprobe); qualitaet: Glättungsart der Schrift (ClearType/Graustufen/1 Bit hinten anders).
static int gdiWahrheit(const wchar_t* aus, float pt, const std::vector<std::wstring>& zeilen, float zeilenAbstand, int fein, UINT hint, DWORD qualitaet, int xsVor = 1) {
	const int px = int(std::lround(pt * 96.0 / 72.0));
	HDC dc = CreateCompatibleDC(nullptr);
	HFONT f = CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, qualitaet, DEFAULT_PITCH, L"Segoe UI");
	HGDIOBJ alt = SelectObject(dc, f);
	TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
	int breite = 16; const int zh = int(std::ceil(px * zeilenAbstand));
	for (auto& z : zeilen) { SIZE s{}; GetTextExtentPoint32W(dc, z.c_str(), int(z.size()), &s); breite = std::max(breite, int(s.cx) + 16); }
	const int hoehe = int(zeilen.size()) * zh + 16;
	// Umrisse sammeln (Feinraster, ganze Zahlen genügen: 1/fein Quellpixel)
	std::vector<POINT> punkte; std::vector<INT> anzahl;
	// FREIELUPE_SQ_XS=n: Umriss mit n-fach breiterer x-Achse hinten lassen und zurückrechnen (so arbeitet ClearType-Hinting: y am Raster, x überabgetastet)
	wchar_t xsT[16] = L""; GetEnvironmentVariableW(L"FREIELUPE_SQ_XS", xsT, 16);
	const int xs = xsT[0] ? std::max(1, _wtoi(xsT)) : xsVor;
	wchar_t ysT[16] = L""; GetEnvironmentVariableW(L"FREIELUPE_SQ_YS", ysT, 16);   // ebenso y (Graustufen-GDI: Versuch)
	const int ys = std::max(1, _wtoi(ysT));
	const MAT2 eins{ {0, short(xs)}, {0, 0}, {0, 0}, {0, short(ys)} };
	auto fx = [](FIXED v) { return double(v.value) + double(v.fract) / 65536.0; };
	for (size_t i = 0; i < zeilen.size(); i++) {
		const auto& z = zeilen[i]; if (z.empty()) continue;
		std::vector<INT> ende(z.size()); INT passt = 0; SIZE s{};
		GetTextExtentExPointW(dc, z.c_str(), int(z.size()), 1 << 30, &passt, ende.data(), &s);
		const double grund = 8.0 + double(i) * zh + tm.tmAscent;   // Grundlinie (Pixelkante), TextOut mit TA_TOP bei y = 8 + i*zh
		for (size_t k = 0; k < z.size(); k++) {
			const double ox = 8.0 + (k ? ende[k - 1] : 0);
			GLYPHMETRICS gm{};
			const DWORD n = GetGlyphOutlineW(dc, z[k], hint, &gm, 0, nullptr, &eins);
			if (n == GDI_ERROR || n == 0) continue;
			std::vector<uint8_t> puf(n);
			GetGlyphOutlineW(dc, z[k], hint, &gm, n, puf.data(), &eins);
			auto P = [&](double x, double y) { return POINT{ LONG(std::lround((ox + x / xs) * fein)), LONG(std::lround((grund - y / ys) * fein)) }; };
			size_t o = 0;
			while (o < n) {
				const auto* kopf = (const TTPOLYGONHEADER*)(puf.data() + o);
				const size_t endeK = o + kopf->cb;
				std::vector<POINT> kontur;
				double ax = fx(kopf->pfxStart.x), ay = fx(kopf->pfxStart.y);
				kontur.push_back(P(ax, ay));
				size_t q = o + sizeof(TTPOLYGONHEADER);
				while (q < endeK) {
					const auto* c = (const TTPOLYCURVE*)(puf.data() + q);
					if (c->wType == TT_PRIM_LINE) {
						for (int j = 0; j < c->cpfx; j++) { ax = fx(c->apfx[j].x); ay = fx(c->apfx[j].y); kontur.push_back(P(ax, ay)); }
					} else {   // TT_PRIM_QSPLINE: B-Spline 2. Grades, Zwischenpunkte = Mitten
						for (int j = 0; j + 1 < c->cpfx; j++) {
							const double bx = fx(c->apfx[j].x), by = fx(c->apfx[j].y);
							double cx = fx(c->apfx[j + 1].x), cy = fx(c->apfx[j + 1].y);
							if (j + 2 < c->cpfx) { cx = (bx + cx) / 2; cy = (by + cy) / 2; }
							for (int t = 1; t <= 16; t++) {
								const double u = t / 16.0, a = (1 - u) * (1 - u), b = 2 * u * (1 - u), cc = u * u;
								kontur.push_back(P(a * ax + b * bx + cc * cx, a * ay + b * by + cc * cy));
							}
							ax = cx; ay = cy;
						}
					}
					q += sizeof(TTPOLYCURVE) + (c->cpfx - 1) * sizeof(POINTFX);
				}
				punkte.insert(punkte.end(), kontur.begin(), kontur.end()); anzahl.push_back(INT(kontur.size()));
				o = endeK;
			}
		}
	}
	SelectObject(dc, alt); DeleteObject(f);
	const int B = breite * fein, H = hoehe * fein;
	BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
	void* bits = nullptr; HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (!bm) { fwprintf(stderr, L"Bitmap %dx%d zu groß\n", B, H); return 6; }
	HGDIOBJ altBm = SelectObject(dc, bm);
	RECT r{ 0, 0, B, H }; FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
	SelectObject(dc, GetStockObject(WHITE_BRUSH)); SelectObject(dc, GetStockObject(NULL_PEN));
	SetPolyFillMode(dc, WINDING);
	if (!anzahl.empty()) PolyPolygon(dc, punkte.data(), anzahl.data(), int(anzahl.size()));
	GdiFlush();
	std::vector<uint8_t> rgb(size_t(B) * H * 3);
	const uint8_t* p = (const uint8_t*)bits;
	for (size_t i = 0; i < size_t(B) * H; i++) rgb[i * 3] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = p[i * 4 + 1];
	SelectObject(dc, altBm); DeleteObject(bm); DeleteDC(dc);
	schreibeBmp24(aus, B, H, rgb);
	wprintf(L"%d %d\n", B, H);
	return 0;
}

int wmain(int argc, wchar_t** argv) {
	if (argc < 6) { fwprintf(stderr, L"schriftquelle <aus.bmp> <ct|gr|gdi> <pt> <zoom> \"<text>\" [zeilenabstand=1.6]\n"); return 2; }
	const wchar_t* aus = argv[1]; const std::wstring modus = argv[2];
	const float pt = float(_wtof(argv[3])); const int zoom = std::max(1, _wtoi(argv[4]));
	const auto zeilen = zeilenVon(argv[5]); const float zeilenAbstand = argc >= 7 ? float(_wtof(argv[6])) : 1.6f;
	if (modus == L"gdi") return gdiQuelle(aus, pt, zeilen, zeilenAbstand);
	if (modus == L"gdi1") return gdiQuelle(aus, pt, zeilen, zeilenAbstand, NONANTIALIASED_QUALITY);   // 1 Bit, ohne Glättung
	if (modus == L"gdigr") return gdiQuelle(aus, pt, zeilen, zeilenAbstand, ANTIALIASED_QUALITY);      // GDI Graustufen
	// Wahrheit für gehintete GDI-Schrift im zoom-fachen Raster: gdiw (ClearType-Hinting), gdiw1 (1 Bit), gdiwgr (Graustufen), gdiwu (OHNE Hinting, Gegenprobe)
	if (modus == L"gdiw") return gdiWahrheit(aus, pt, zeilen, zeilenAbstand, zoom, GGO_NATIVE, CLEARTYPE_QUALITY);
	if (modus == L"gdiw1") return gdiWahrheit(aus, pt, zeilen, zeilenAbstand, zoom, GGO_NATIVE, NONANTIALIASED_QUALITY);
	if (modus == L"gdiwgr") return gdiWahrheit(aus, pt, zeilen, zeilenAbstand, zoom, GGO_NATIVE, ANTIALIASED_QUALITY);
	if (modus == L"gdiwct") return gdiWahrheit(aus, pt, zeilen, zeilenAbstand, zoom, GGO_NATIVE, CLEARTYPE_QUALITY, 16);   // ClearType: y am Raster, x 16-fach (Runde 15: bester Kandidat)
	if (modus == L"gdiwu") return gdiWahrheit(aus, pt, zeilen, zeilenAbstand, zoom, GGO_NATIVE | GGO_UNHINTED, CLEARTYPE_QUALITY);
	const bool ct = modus == L"ct";

	IDWriteFactory2* fab = nullptr;
	if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory2), (IUnknown**)&fab))) return 3;
	IDWriteFontCollection* sammlung = nullptr; fab->GetSystemFontCollection(&sammlung);
	UINT32 idx = 0; BOOL da = FALSE; sammlung->FindFamilyName(L"Segoe UI", &idx, &da); if (!da) return 4;
	IDWriteFontFamily* fam = nullptr; sammlung->GetFontFamily(idx, &fam);
	IDWriteFont* font = nullptr; fam->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, &font);
	IDWriteFontFace* face = nullptr; font->CreateFontFace(&face);
	DWRITE_FONT_METRICS fm{}; face->GetMetrics(&fm);

	const float em1 = pt * 96.0f / 72.0f;      // em in Quellpixeln
	const float zh1 = std::ceil(em1 * zeilenAbstand);
	const float rand = 8.0f;
	const float aufstieg1 = em1 * float(fm.ascent) / float(fm.designUnitsPerEm);
	// Glyphen und Vorschübe (Entwurfsmaße, ohne Hinting) je Zeile; Breite der Quelle aus der längsten Zeile
	struct Zeile { std::vector<UINT16> g; std::vector<float> v1; float breite1 = 0; };
	std::vector<Zeile> zl;
	for (auto& t : zeilen) {
		Zeile z; std::vector<UINT32> cp(t.begin(), t.end()); z.g.resize(cp.size());
		face->GetGlyphIndices(cp.data(), UINT32(cp.size()), z.g.data());
		std::vector<DWRITE_GLYPH_METRICS> gm(cp.size()); face->GetDesignGlyphMetrics(z.g.data(), UINT32(cp.size()), gm.data(), FALSE);
		for (auto& m : gm) { const float v = em1 * float(m.advanceWidth) / float(fm.designUnitsPerEm); z.v1.push_back(v); z.breite1 += v; }
		zl.push_back(z);
	}
	float maxB = 0; for (auto& z : zl) maxB = std::max(maxB, z.breite1);
	const int B1 = int(std::ceil(maxB + 2 * rand)), H1 = int(std::ceil(zh1 * zl.size() + 2 * rand));
	const int B = B1 * zoom, H = H1 * zoom;
	std::vector<uint8_t> rgb(size_t(B) * H * 3, 0);
	const float s = float(zoom);
	for (size_t i = 0; i < zl.size(); i++) {
		auto& z = zl[i]; if (z.g.empty()) continue;
		std::vector<float> v(z.v1.size()); for (size_t k = 0; k < v.size(); k++) v[k] = z.v1[k] * s;
		DWRITE_GLYPH_RUN lauf{}; lauf.fontFace = face; lauf.fontEmSize = em1 * s; lauf.glyphCount = UINT32(z.g.size()); lauf.glyphIndices = z.g.data(); lauf.glyphAdvances = v.data();
		const float bx = rand * s, by = (rand + float(i) * zh1 + aufstieg1) * s;   // Grundlinie: absichtlich nicht ganzzahlig (wie echte Schrift)
		IDWriteGlyphRunAnalysis* an = nullptr;
		const bool quelleCt = ct && zoom == 1;
		HRESULT hr = fab->CreateGlyphRunAnalysis(&lauf, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL, DWRITE_GRID_FIT_MODE_DISABLED,
			quelleCt ? DWRITE_TEXT_ANTIALIAS_MODE_CLEARTYPE : DWRITE_TEXT_ANTIALIAS_MODE_GRAYSCALE, bx, by, &an);
		if (FAILED(hr)) { fwprintf(stderr, L"CreateGlyphRunAnalysis %08x\n", unsigned(hr)); return 5; }
		// ClearType: 3 Bytes je Pixel (Teilpixel); Graustufen (Factory2, GRAYSCALE): Textur ALIASED_1x1 = 1 Byte Deckung je Pixel
		const DWRITE_TEXTURE_TYPE art = quelleCt ? DWRITE_TEXTURE_CLEARTYPE_3x1 : DWRITE_TEXTURE_ALIASED_1x1;
		const int bpp = quelleCt ? 3 : 1;
		RECT g{}; an->GetAlphaTextureBounds(art, &g);
		const int gb = g.right - g.left, gh = g.bottom - g.top;
		if (gb > 0 && gh > 0) {
			std::vector<uint8_t> a(size_t(gb) * gh * bpp);
			an->CreateAlphaTexture(art, &g, a.data(), UINT32(a.size()));
			for (int y = 0; y < gh; y++) for (int x = 0; x < gb; x++) {
				const int X = g.left + x, Y = g.top + y; if (X < 0 || Y < 0 || X >= B || Y >= H) continue;
				for (int c = 0; c < 3; c++) {
					const uint8_t w = a[(size_t(y) * gb + x) * bpp + (bpp == 3 ? c : 0)];
					uint8_t& d = rgb[(size_t(Y) * B + X) * 3 + c]; d = std::max(d, w);
				}
			}
		}
		an->Release();
	}
	schreibeBmp24(aus, B, H, rgb);
	wprintf(L"%d %d\n", B, H);
	face->Release(); font->Release(); fam->Release(); sammlung->Release(); fab->Release();
	return 0;
}
