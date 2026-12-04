// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Text neu zeichnen: Zeitmessung und unsichtbare Gesamtprobe (Teile der Klasse Maschine, eingebunden von textneu-maschine.inc).
public:
	// ---------- Zeitmessung auf der echten Grafikkarte (unsichtbar, kein Fenster): Zusatzzeit des Neuzeichnens je Bild ----------
	// Quelle: GDI-Seite mit Zeilen in Segoe UI 11 Pixel in zwei Spalten; je Zeile ein Lauf. Zoom 4/8/16, Glättung bikubisch/kantenscharf, mit und ohne Text neu.
	int messeTextNeu(std::string& csv, int B, int H) {
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mBildschirm = RECT{ 0, 0, 0, 0 };
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (FAILED(hr)) return int(hr);
		if (FAILED(hr = shaderAufbauen(false))) { abbauen(); return int(hr); }
		std::vector<uint32_t> quelle(size_t(B) * H, 0xFFFFFFFFu);
		std::vector<LmTextLauf> laeufe; std::vector<std::wstring> texte;
		{
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr); HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
			HGDIOBJ alt = SelectObject(dc, bmp);
			RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
			SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(20, 20, 20));
			HFONT fo = CreateFontW(-11, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
			HGDIOBJ af = SelectObject(dc, fo);
			TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
			texte.reserve(400);
			for (int spalte = 0; spalte < 2; spalte++) for (int zl = 0; 20 + zl * 18 + tm.tmHeight < H && zl < 100; zl++) {
				texte.push_back(L"Zeile " + std::to_wstring(zl + 1) + L": Die Freie Lupe zeichnet Schrift scharf, auch bei sechzehnfacher Vergrößerung " + std::to_wstring(spalte));
				const std::wstring& t = texte.back(); SIZE sz{}; GetTextExtentPoint32W(dc, t.c_str(), int(t.size()), &sz);
				const int x = 100 + spalte * 640, y = 20 + zl * 18;
				TextOutW(dc, x, y, t.c_str(), int(t.size()));
				LmTextLauf l{}; l.x = x; l.y = y; l.breite = sz.cx; l.hoehe = tm.tmHeight; l.grundlinie = y + tm.tmAscent; l.schriftPx = 11.0f; l.gewicht = 400; l.kursiv = 0;
				l.farbe = 0x141414; l.grund = 0xFFFFFFFFu; l.schriftart = L"Segoe UI"; l.text = t.c_str();
				laeufe.push_back(l);
			}
			SelectObject(dc, af); DeleteObject(fo);
			GdiFlush(); memcpy(quelle.data(), bits, quelle.size() * 4);
			for (auto& p : quelle) p |= 0xFF000000;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
		}
		hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		if (SUCCEEDED(hr)) hr = d2dAufbauen(ziel);
		if (FAILED(hr)) { freigeben(ziel); abbauen(); return int(hr); }
		lm_setzeLesezeile(L"", -1, -1);
		LARGE_INTEGER f; QueryPerformanceFrequency(&f);
		csv = "zoom;glaettung;textNeu;gpuMittelMs;gpuMaxMs;cpuMittelMs;laeufeGesamt;laeufeGezeichnet;ersteBildCpuMs;durchgangUs\r\n";
		const POINT keineMaus{ -1000, -1000 };
		for (float z : { 4.0f, 8.0f, 16.0f }) for (int gl : { 2, 3 }) for (int an : { 0, 1 }) {
			lm_setzeTextNeuAn(an); lm_setzeTextNeu(laeufe.data(), int(laeufe.size()));
			mGpuSumme = mGpuMax = 0; mGpuProben = 0; double cpuSumme = 0; int n = 0; double erstes = 0;
			for (int i = 0; i < 60; i++) {
				const float ox = 90.0f + float(i) * 0.5f * (z > 8 ? 0.25f : 1.0f), oy = 40.0f + float(i) * 0.25f;
				LARGE_INTEGER c0, c1; QueryPerformanceCounter(&c0);
				const bool aktiv = gpuBegin();
				rendern(ox, oy, z, keineMaus, 0, gl, 0.0f, false);
				if (aktiv) gpuEnde();
				mKontext->Flush();
				QueryPerformanceCounter(&c1);
				const double ms = 1000.0 * double(c1.QuadPart - c0.QuadPart) / double(f.QuadPart);
				if (i == 0) erstes = ms;
				if (i >= 20) { cpuSumme += ms; n++; }
				Sleep(20);
				gpuAbholen();
			}
			for (int i = 0; i < 6; i++) { Sleep(10); gpuAbholen(); }
			char b[300]; snprintf(b, sizeof b, "%d;%d;%d;%.3f;%.3f;%.3f;%d;%d;%.3f;%d\r\n", (int)z, gl, an, mGpuProben ? mGpuSumme / mGpuProben : -1.0, mGpuMax, n ? cpuSumme / n : -1.0,
				gTnInfoGesetzt.load(), gTnInfoGezeichnet.load(), erstes, gTnInfoUs.load());
			csv += b;
		}
		lm_setzeTextNeuAn(0); lm_setzeTextNeu(nullptr, 0);
		freigeben(ziel); abbauen();
		return 0;
	}

	// ---------- Unsichtbare Gesamtprobe: ein Testbild mit Text und Läufe durch die ganze Kette (Ausschnitt, Filter, Veralten), Ergebnisse als BMP ----------
	int gesamtProbe(const std::wstring& ordner, std::string& bericht) {
		auto zeile = [&](const std::string& t) { bericht += t + "\r\n"; };
		const int B = 1920, H = 1080;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mBildschirm = RECT{ 0, 0, 0, 0 };
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr)) hr = shaderAufbauen();
		if (FAILED(hr)) { abbauen(); return int(hr); }
		struct Zl { const wchar_t* text; const wchar_t* art; int px, gewicht, kursiv; uint32_t farbe; int x, y; };
		const Zl zeilen[] = {
			{ L"Freie Lupe: Schrift wird neu gezeichnet", L"Segoe UI", 24, 700, 0, 0x1A1A1A, 60, 30 },
			{ L"Dies ist ein Absatz in Segoe UI mit elf Pixeln Höhe, so klein wie in vielen Programmen.", L"Segoe UI", 11, 400, 0, 0x202020, 60, 90 },
			{ L"NVDA kennt Text, Schriftart, Größe und Lage jedes Zeichens. Die Lupe nutzt das und zeichnet", L"Segoe UI", 11, 400, 0, 0x202020, 60, 108 },
			{ L"den Text in der Vergrößerung mit DirectWrite neu, statt Bildpunkte aufzublasen. Ä Ö Ü ß 0123456789", L"Segoe UI", 11, 400, 0, 0x202020, 60, 126 },
			{ L"Ein Absatz in sechzehn Pixeln, etwas größer.", L"Segoe UI", 16, 400, 0, 0x202020, 60, 170 },
			{ L"Kursiv in Georgia, vierzehn Pixel", L"Georgia", 14, 400, 1, 0x333399, 60, 210 },
			{ L"Fett in Segoe UI, dreizehn Pixel", L"Segoe UI", 13, 700, 0, 0x8B0000, 60, 245 },
			{ L"Hell auf dunklem Grund (dunkles Design)", L"Segoe UI", 16, 400, 0, 0xEDEDED, 80, 300 },
			{ L"Zweite Zeile im dunklen Kasten, Grund 181A20", L"Segoe UI", 12, 400, 0, 0xBFD7FF, 80, 330 },
		};
		const size_t nZeilen = sizeof zeilen / sizeof zeilen[0];
		std::vector<uint32_t> quelle(size_t(B) * H);
		std::vector<LmTextLauf> laeufe; std::vector<std::wstring> texte; texte.reserve(nZeilen + 2);
		{
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr); HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
			HGDIOBJ alt = SelectObject(dc, bmp);
			RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
			{ RECT kasten{ 40, 285, 700, 360 }; HBRUSH br = CreateSolidBrush(RGB(0x18, 0x1A, 0x20)); FillRect(dc, &kasten, br); DeleteObject(br); }
			SetBkMode(dc, TRANSPARENT);
			for (size_t i = 0; i < nZeilen; i++) {
				const Zl& z = zeilen[i];
				HFONT fo = CreateFontW(-z.px, 0, 0, 0, z.gewicht, z.kursiv, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, z.art);
				HGDIOBJ af = SelectObject(dc, fo);
				TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm); SIZE sz{}; GetTextExtentPoint32W(dc, z.text, int(wcslen(z.text)), &sz);
				SetTextColor(dc, RGB((z.farbe >> 16) & 255, (z.farbe >> 8) & 255, z.farbe & 255));
				TextOutW(dc, z.x, z.y, z.text, int(wcslen(z.text)));
				SelectObject(dc, af); DeleteObject(fo);
				texte.push_back(z.text);
				LmTextLauf l{}; l.x = z.x; l.y = z.y; l.breite = sz.cx; l.hoehe = tm.tmHeight; l.grundlinie = z.y + tm.tmAscent; l.schriftPx = float(z.px); l.gewicht = z.gewicht; l.kursiv = z.kursiv;
				l.farbe = z.farbe; l.grund = 0xFFFFFFFFu; l.schriftart = z.art; l.text = texte.back().c_str();
				laeufe.push_back(l);
			}
			{ // ein Foto-ähnlicher Verlauf mit Text darauf: dieser Lauf wird NICHT neu gezeichnet
				for (int y = 400; y < 470; y++) for (int x = 40; x < 700; x++) { const int v = 120 + (x - 40) * 120 / 660; HBRUSH br = CreateSolidBrush(RGB(v, 200 - v / 2, 255 - v / 2)); RECT p{ x, y, x + 1, y + 1 }; FillRect(dc, &p, br); DeleteObject(br); }
				texte.push_back(L"Text auf einem Verlauf bleibt Pixelbild");
				HFONT fo = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
				HGDIOBJ af = SelectObject(dc, fo); TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm); SIZE sz{}; GetTextExtentPoint32W(dc, texte.back().c_str(), int(texte.back().size()), &sz);
				SetTextColor(dc, RGB(0, 0, 0)); TextOutW(dc, 60, 420, texte.back().c_str(), int(texte.back().size()));
				SelectObject(dc, af); DeleteObject(fo);
				LmTextLauf l{}; l.x = 60; l.y = 420; l.breite = sz.cx; l.hoehe = tm.tmHeight; l.grundlinie = 420 + tm.tmAscent; l.schriftPx = 14; l.gewicht = 400; l.farbe = 0; l.grund = 0xFFFFFFFFu; l.schriftart = L"Segoe UI"; l.text = texte.back().c_str();
				laeufe.push_back(l);
			}
			GdiFlush(); memcpy(quelle.data(), bits, quelle.size() * 4);
			for (auto& p : quelle) p |= 0xFF000000;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
		}
		schreibeBmp(ordner + L"\\xfont-quelle.bmp", (const uint8_t*)quelle.data(), B * 4, B, H);
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		if (SUCCEEDED(hr)) hr = d2dAufbauen(ziel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); abbauen(); return int(hr); }
		lm_setzeLesezeile(L"", -1, -1);
		std::vector<uint32_t> bild(size_t(B) * H);
		auto lauf = [&](double ox, double oy, double z, int filter, int glaettung) {
			rendern(float(ox), float(oy), float(z), POINT{ -1000, -1000 }, filter, glaettung, 0, false);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) {
				for (int yy = 0; yy < H; yy++) memcpy(&bild[size_t(yy) * B], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, B * 4);
				mKontext->Unmap(lager, 0);
			}
			return bild;
		};
		// So arbeitet das Add-on: Ausschnitt holen, Läufe darin auswählen, mit dem Stand von VOR dem Sammeln setzen.
		auto sammeln = [&](bool veraltenSimulieren) {
			int l = 0, o = 0, r = 0, u = 0; lm_holeAusschnitt(&l, &o, &r, &u);
			const uint64_t stand = lm_holeBildStand();
			std::vector<LmTextLauf> sicht;
			for (const auto& x : laeufe) if (x.x < r && x.x + x.breite > l && x.y < u && x.y + x.hoehe > o) sicht.push_back(x);
			if (veraltenSimulieren) { const RECT s{ 60, 300, 400, 352 }; mTn.schmutz(&s, 1, false, B, H); }   // etwas im dunklen Kasten hat sich geändert
			lm_setzeTextNeuMitStand(sicht.data(), int(sicht.size()), stand);
			return int(sicht.size());
		};
		auto stapeln = [&](const wchar_t* name, const std::vector<uint32_t>& oben, const std::vector<uint32_t>& unten) {
			const int w = 1280, h = 400; std::vector<uint32_t> s(size_t(w) * h * 2);
			for (int y = 0; y < h; y++) { memcpy(&s[size_t(y) * w], &oben[size_t(y) * B], w * 4); memcpy(&s[size_t(y + h) * w], &unten[size_t(y) * B], w * 4); }
			schreibeBmp(ordner + L"\\" + name, (const uint8_t*)s.data(), w * 4, w, h * 2);
		};
		lm_setzeTextNeuAn(1);
		int fehler = 0;
		struct Stufe { double z, ox, oy; int filter; const wchar_t* name; const char* titel; bool veraltet, verlauf; };
		const Stufe stufen2[] = {
			{ 4, 40, 20, 0, L"xfont-z4-normal.bmp", "Zoom 4, normal", false, false },
			{ 8, 50, 80, 0, L"xfont-z8-normal.bmp", "Zoom 8, normal", false, false },
			{ 16, 55, 88, 0, L"xfont-z16-normal.bmp", "Zoom 16, normal", false, false },
			{ 8, 50, 80, 1, L"xfont-z8-invertiert.bmp", "Zoom 8, invertiert", false, false },
			{ 8, 50, 80, 3, L"xfont-z8-zweifarbig.bmp", "Zoom 8, zweifarbig", false, false },
			{ 8, 60, 285, 0, L"xfont-z8-dunkel.bmp", "Zoom 8, heller Text auf dunklem Grund", false, false },
			{ 8, 60, 285, 1, L"xfont-z8-dunkel-invertiert.bmp", "Zoom 8, dunkler Grund, invertiert", false, false },
			{ 6, 40, 395, 0, L"xfont-z6-verlauf.bmp", "Zoom 6, Text auf Verlauf (bleibt Pixelbild)", false, true },
			{ 8, 60, 285, 0, L"xfont-z8-dunkel-veraltet.bmp", "Zoom 8, Lauf veraltet (Bildschirm hat sich geaendert): Pixelbild", true, false },
		};
		for (const Stufe& s : stufen2) {
			lm_setzeTextNeu(nullptr, 0);
			const std::vector<uint32_t> pix = lauf(s.ox, s.oy, s.z, s.filter, 3);   // veröffentlicht auch den Ausschnitt
			const int n = sammeln(s.veraltet);
			const std::vector<uint32_t> neu = lauf(s.ox, s.oy, s.z, s.filter, 3);
			size_t anders = 0; for (size_t i = 0; i < neu.size(); i++) anders += neu[i] != pix[i];
			stapeln(s.name, pix, neu);
			zeile(std::string(s.titel) + ": " + std::to_string(n) + " Läufe im Ausschnitt, gezeichnet " + std::to_string(gTnInfoGezeichnet.load()) + ", veraltet " + std::to_string(gTnInfoVeraltet.load()) + ", abgelehnt " + std::to_string(gTnInfoAbgelehnt.load()) +
				", " + std::to_string(anders) + " Pixel anders als das reine Pixelbild  -> " + std::string(s.name, s.name + wcslen(s.name)));
			if (s.veraltet || s.verlauf) { if (anders != 0) fehler++; }   // Pixelbild muss stehen bleiben
			else if (anders < 1000) fehler++;
		}
		zeile(fehler == 0 ? "Gesamtprobe: alle Stufen wie erwartet." : "Gesamtprobe: " + std::to_string(fehler) + " Stufe(n) nicht wie erwartet.");
		lm_setzeTextNeuAn(0); lm_setzeTextNeu(nullptr, 0);
		freigeben(lager); freigeben(ziel); abbauen();
		return fehler;
	}

private:
	TextNeu mTn;
	std::vector<uint8_t> mTnMeta;
