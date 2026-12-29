// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Text neu zeichnen: Teile der Klasse Maschine (wird mitten in der Klasse eingebunden, siehe lupenmaschine.cpp und textneu.inc).
public:
	// ---------- Haken in den Zeichenablauf ----------

	// Die Bildschirm-Erfassung hat einen neuen Inhalt geliefert (VOR ReleaseFrame aufrufen): Änderungs-Rechtecke merken.
	// Die Änderungs-Rechtecke eines neuen Bildes der Erfassung (Move-Rects mit Quelle und Ziel, Dirty-Rects). alles = nicht bestimmbar (ganzer Bildschirm).
	void aenderungenHolen(const DXGI_OUTDUPL_FRAME_INFO& info, std::vector<RECT>& r, bool& alles) {
		alles = false;
		gTnBilderGezaehlt++;
		if (info.TotalMetadataBufferSize == 0 || !mDuplikat) { alles = true; gTnGanzOhneMeta++; }
		else {
			mTnMeta.resize(info.TotalMetadataBufferSize);
			UINT bytes = 0;
			if (FAILED(mDuplikat->GetFrameMoveRects(UINT(mTnMeta.size()), (DXGI_OUTDUPL_MOVE_RECT*)mTnMeta.data(), &bytes))) { alles = true; gTnGanzFehler++; }
			else {
				const DXGI_OUTDUPL_MOVE_RECT* mr = (const DXGI_OUTDUPL_MOVE_RECT*)mTnMeta.data();
				for (UINT i = 0; i < bytes / sizeof(DXGI_OUTDUPL_MOVE_RECT); i++) {
					r.push_back(mr[i].DestinationRect);
					r.push_back(RECT{ mr[i].SourcePoint.x, mr[i].SourcePoint.y, mr[i].SourcePoint.x + (mr[i].DestinationRect.right - mr[i].DestinationRect.left), mr[i].SourcePoint.y + (mr[i].DestinationRect.bottom - mr[i].DestinationRect.top) });
				}
				UINT bytes2 = 0;
				if (FAILED(mDuplikat->GetFrameDirtyRects(UINT(mTnMeta.size() - bytes), (RECT*)(mTnMeta.data() + bytes), &bytes2))) { alles = true; gTnGanzFehler++; }
				else for (UINT i = 0; i < bytes2 / sizeof(RECT); i++) r.push_back(((const RECT*)(mTnMeta.data() + bytes))[i]);
			}
		}
		if (mScheinNr >= 0 && !alles) aenderungenAnScheinAnpassen(r, mBildschirm.left - mEchtBildschirm.left, mBildschirm.top - mEchtBildschirm.top, mBreite, mHoehe);   // Test-Schein-Bildschirm
		for (const RECT& x : r) { gTnRechteckeGesamt++; if (x.left <= 0 && x.top <= 0 && x.right >= mBreite && x.bottom >= mHoehe) gTnGanzRechteck++; }
	}

	// Die Erfassung hat einen neuen Inhalt geliefert: Änderungs-Rechtecke für "veraltet" merken.
	void textNeuBildNeu(const std::vector<RECT>& r, bool alles) {
		if (!(gTnAn.load() || gTnWissen.load())) { mTn.luecke(); return; }
		mTn.schmutz(r.data(), int(r.size()), alles, mBreite, mHoehe);
	}

	// Der Durchgang: nach Vergrößerung und Filter, vor Fokus-Rahmen / Schreibmarke / Zeiger / Lesezeile. Veröffentlicht auch den Ausschnitt (lm_holeAusschnitt).
	void textNeuDurchgang(float ox, float oy, float z, int filter, const std::vector<RECT>& ausnahmen) {
		{ const TnAusschnitt a = tnAusschnitt(mBildschirm, ox, oy, z, mAusB, mAusH, mBreite, mHoehe);
		  gTnSicht[0] = a.l; gTnSicht[1] = a.o; gTnSicht[2] = a.r; gTnSicht[3] = a.u; gTnSichtGueltig = 1; }
		if (!gTnAn.load() || mUebAktiv || z < TN_MIN_ZOOM || !mD2dKontext || !mD2dBitmap || !mKopie || !mTn.hatLaeufe()) return;
		TnKontext c; c.geraet = mGeraet; c.kontext = mKontext; c.kopie = mKopie; c.breite = mBreite; c.hoehe = mHoehe; c.bildschirm = mBildschirm;
		c.d2d = mD2dKontext; c.pinsel = mD2dPinsel; c.dw = mDwFabrik; c.ausB = mAusB; c.ausH = mAusH;
		ID3D11Resource* zielRes = nullptr; ID3D11Texture2D* zielTex = nullptr;
		if (mZiel) mZiel->GetResource(&zielRes);
		if (zielRes) zielRes->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&zielTex);
		c.zielTex = zielTex;
		const Konstanten& k = mLetzteK;
		TnFilterWerte f; f.filter = filter; f.faAktiv = k.faAktiv; f.faH = k.faH; f.faK = k.faK; f.faS = k.faS;
		f.toen[0] = k.toenR; f.toen[1] = k.toenG; f.toen[2] = k.toenB; f.toenSt = k.toenSt;
		f.zweiSchrift[0] = k.schriftR; f.zweiSchrift[1] = k.schriftG; f.zweiSchrift[2] = k.schriftB;
		f.zweiGrund[0] = k.grundR; f.zweiGrund[1] = k.grundG; f.zweiGrund[2] = k.grundB;
		const int gezeichnet = mTn.zeichnen(c, ox, oy, z, f, ausnahmen);
		if (mTn.einmaligTeuer()) mQsEinmalig = true;   // neue Liste aufgenommen: dieses Bild nicht dem Leistungswächter melden
		freigeben(zielTex); freigeben(zielRes);
		if (gezeichnet > 0) d3dZustandNachD2d();   // Direct2D hat den Direct3D-Zustand verändert
	}

	// Direct2D hat den Direct3D-Zustand verändert: wie vor dem Durchgang herstellen (die folgenden Zeichnungen verlassen sich darauf).
	void d3dZustandNachD2d() {
		D3D11_VIEWPORT vp{ 0, 0, float(mAusB), float(mAusH), 0, 1 };
		mKontext->RSSetViewports(1, &vp);
		mKontext->RSSetState(nullptr);
		mKontext->OMSetRenderTargets(1, &mZiel, nullptr);
		mKontext->OMSetDepthStencilState(nullptr, 0);
		mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
		mKontext->IASetInputLayout(nullptr);
		mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
		mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
		ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
		mKontext->PSSetSamplers(0, 2, sampler);
		mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	}

	// ---------- Textwissen für den Filter "zweifarbig" (28.10.) ----------
	// Die Pixel-Rechnung von "zweifarbig" (Ringe) kann das Innere dicker Striche nicht von einer Fläche trennen (Sprenkel in großer fetter Schrift ab ~64 Pixel).
	// NVDA kennt aber die Textläufe samt Schrift- und Grundfarbe. Aus den gültigen Läufen (siehe TextNeu::wissenHolen) baut die Maschine eine Maske in Quell-Auflösung
	// (R8_UINT: Nummer des Laufs je Pixel, 0 = keiner) und eine 256x2-Tabelle der Farben; der Shader entscheidet in den Läufen nach der Lage der Pixelfarbe auf der
	// Strecke Grund -> Schrift. Die Maske wird nur neu gebaut, wenn sich die Menge der gültigen Läufe ändert.
	ID3D11Texture2D* mWMaske = nullptr; ID3D11ShaderResourceView* mWMaskeSicht = nullptr;
	ID3D11Texture2D* mWFarben = nullptr; ID3D11ShaderResourceView* mWFarbenSicht = nullptr;
	std::vector<uint8_t> mWSchatten; int mWB = 0, mWH = 0; RECT mWBox{ 0, 0, 0, 0 }; uint64_t mWSig = 0; int mWAnzahl = 0, mWMaskeN = 0;

	void wissenFreigeben() {
		freigeben(mWMaskeSicht); freigeben(mWMaske); freigeben(mWFarbenSicht); freigeben(mWFarben);
		mWSchatten.clear(); mWSchatten.shrink_to_fit(); mWB = mWH = 0; mWBox = RECT{ 0, 0, 0, 0 }; mWSig = 0; mWAnzahl = 0; mWMaskeN = 0;
	}

	// Nur Fehlersuche: FREIELUPE_WISSEN="x,y,breite,hoehe,SchriftRRGGBB,GrundRRGGBB;..." setzt feste Läufe (Quell-Pixel) statt der von NVDA (für --lupe-datei).
	void testWissenLesen() {
		mTestWissenLaeufe.clear();
		wchar_t puf[8192]; const DWORD n = GetEnvironmentVariableW(L"FREIELUPE_WISSEN", puf, 8192);
		if (n == 0 || n >= 8192) return;
		std::wstring t(puf); size_t pos = 0;
		while (pos < t.size()) {
			size_t e = t.find(L';', pos); if (e == std::wstring::npos) e = t.size();
			int x, y, b, h; wchar_t sf[16] = {}, gf[16] = {};
			if (swscanf(t.substr(pos, e - pos).c_str(), L"%d,%d,%d,%d,%15[0-9A-Fa-f],%15[0-9A-Fa-f]", &x, &y, &b, &h, sf, gf) == 6) {
				TextNeu::WissenLauf w; w.q = RECT{ x, y, x + b, y + h }; w.px = float(h);
				const uint32_t s = wcstoul(sf, nullptr, 16), g = wcstoul(gf, nullptr, 16);
				for (int i = 0; i < 3; i++) { w.tinte[i] = ((s >> (16 - 8 * i)) & 255) / 255.0f; w.grund[i] = ((g >> (16 - 8 * i)) & 255) / 255.0f; }
				mTestWissenLaeufe.push_back(w);
			}
			pos = e + 1;
		}
	}

	bool wissenMaskeBauen(std::vector<TextNeu::WissenLauf> l) {
		const int B = mBreite, H = mHoehe;
		if (B < 1 || H < 1 || !mGeraet || !mKontext) return false;
		if (!mWMaske || mWB != B || mWH != H) {
			freigeben(mWMaskeSicht); freigeben(mWMaske);
			D3D11_TEXTURE2D_DESC td{}; td.Width = UINT(B); td.Height = UINT(H); td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8_UINT; td.SampleDesc.Count = 1;
			td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mWMaske)) || FAILED(mGeraet->CreateShaderResourceView(mWMaske, nullptr, &mWMaskeSicht))) { freigeben(mWMaskeSicht); freigeben(mWMaske); return false; }
			mWB = B; mWH = H; mWSchatten.assign(size_t(B) * size_t(H), 0); mWBox = RECT{ 0, 0, 0, 0 };
		}
		if (!mWFarben) {
			D3D11_TEXTURE2D_DESC td{}; td.Width = 256; td.Height = 2; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
			td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mWFarben)) || FAILED(mGeraet->CreateShaderResourceView(mWFarben, nullptr, &mWFarbenSicht))) { freigeben(mWFarbenSicht); freigeben(mWFarben); return false; }
		}
		// Große Schrift zuerst (mehr als 255 Läufe passen nicht in die Maske; die kleine Schrift braucht das Wissen am wenigsten)
		std::stable_sort(l.begin(), l.end(), [](const TextNeu::WissenLauf& a, const TextNeu::WissenLauf& b) { return a.px > b.px; });
		const int n = int(std::min<size_t>(l.size(), 255));
		for (int y = mWBox.top; y < mWBox.bottom; y++) memset(&mWSchatten[size_t(y) * B + mWBox.left], 0, size_t(mWBox.right - mWBox.left));
		RECT neu{ B, H, 0, 0 };
		uint32_t farben[512] = {};
		auto kanal = [](float v) { return uint32_t(std::lround(std::fmax(0.0f, std::fmin(1.0f, v)) * 255.0f)); };
		for (int i = n - 1; i >= 0; i--) {   // klein zuerst, die großen Läufe zuletzt (gewinnen bei Überlappung)
			const RECT q{ std::max<LONG>(0, l[size_t(i)].q.left), std::max<LONG>(0, l[size_t(i)].q.top), std::min<LONG>(B, l[size_t(i)].q.right), std::min<LONG>(H, l[size_t(i)].q.bottom) };
			if (q.right <= q.left || q.bottom <= q.top) continue;
			for (int y = q.top; y < q.bottom; y++) memset(&mWSchatten[size_t(y) * B + q.left], i + 1, size_t(q.right - q.left));
			neu.left = std::min(neu.left, q.left); neu.top = std::min(neu.top, q.top); neu.right = std::max(neu.right, q.right); neu.bottom = std::max(neu.bottom, q.bottom);
			farben[i + 1] = kanal(l[size_t(i)].tinte[0]) | (kanal(l[size_t(i)].tinte[1]) << 8) | (kanal(l[size_t(i)].tinte[2]) << 16) | 0xFF000000u;
			farben[256 + i + 1] = kanal(l[size_t(i)].grund[0]) | (kanal(l[size_t(i)].grund[1]) << 8) | (kanal(l[size_t(i)].grund[2]) << 16) | 0xFF000000u;
		}
		mWBox = neu.right > neu.left ? neu : RECT{ 0, 0, 0, 0 };
		mWAnzahl = n; mWMaskeN = n; gTnWissenLaeufe = n;
		mKontext->UpdateSubresource(mWMaske, 0, nullptr, mWSchatten.data(), UINT(B), 0);   // ganze Maske (nur bei Änderung der Läufe): Teil-Rechtecke verhalten sich je nach Treiber verschieden
		mKontext->UpdateSubresource(mWFarben, 0, nullptr, farben, 256 * 4, 0);
		return true;
	}

	// Vor dem Zeichnen von "zweifarbig": gilt Textwissen in diesem Bild? Wenn ja, sind Maske und Farben gebunden (t16, t17).
	bool textWissenVorbereiten(float z) {
		if (mTestZweiAlt || mQsZweiAlt || mTestWissenAus) return false;
		std::vector<TextNeu::WissenLauf> laeufe; uint64_t sig = 0;
		if (!mTestWissenLaeufe.empty()) { laeufe = mTestWissenLaeufe; sig = 0x7E57ull + laeufe.size(); }
		else {
			if (!(gTnAn.load() || gTnWissen.load()) || mUebAktiv || z < TN_MIN_ZOOM || !mD2dKontext || !mD2dBitmap || !mKopie || !mTn.hatLaeufe()) { mWAnzahl = 0; gTnWissenLaeufe = 0; return false; }
			TnKontext c; c.geraet = mGeraet; c.kontext = mKontext; c.kopie = mKopie; c.breite = mBreite; c.hoehe = mHoehe; c.bildschirm = mBildschirm;
			c.d2d = mD2dKontext; c.pinsel = mD2dPinsel; c.dw = mDwFabrik; c.ausB = mAusB; c.ausH = mAusH;
			sig = mTn.wissenHolen(c, laeufe);
			if (mTn.einmaligTeuer()) mQsEinmalig = true;   // neue Liste aufgenommen: dieses Bild nicht dem Leistungswächter melden
			d3dZustandNachD2d();
		}
		if (laeufe.empty()) { mWAnzahl = 0; gTnWissenLaeufe = 0; return false; }
		if (!mWMaske || !mWFarben || sig != mWSig) { if (!wissenMaskeBauen(laeufe)) return false; mWSig = sig; }
		gTnWissenLaeufe = mWMaskeN;
		return mWMaskeSicht && mWFarbenSicht;
	}

	// ---------- Selbsttest: Text neu zeichnen (unsichtbar, Software-Grafik WARP) ----------
	void textNeuPruefung(const std::wstring& ordner, const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		const int B = 1920, H = 1080;
		mBreite = B; mHoehe = H; mAusB = B; mAusH = H; mBildschirm = RECT{ 0, 0, 0, 0 };
		auto txt = [](double v, int n = 3) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr)) hr = shaderAufbauen();
		struct Fall { const wchar_t* name; const wchar_t* art; int px; DWORD qual; const wchar_t* text; int x, y; uint32_t tinte, grund; };   // tinte/grund 0xRRGGBB, grund 0xFFFFFFFF = weiß (nichts zeichnen)
		const Fall faelle[] = {
			{ L"segoe11", L"Segoe UI", 11, CLEARTYPE_QUALITY, L"Lupe xa", 100, 100, 0x000000, 0xFFFFFFFF },
			{ L"segoe11b", L"Segoe UI", 11, CLEARTYPE_QUALITY, L"Hamburg aeo mu 80", 100, 200, 0x000000, 0xFFFFFFFF },
			{ L"segoe16", L"Segoe UI", 16, CLEARTYPE_QUALITY, L"Rg Äö 8", 100, 300, 0x000000, 0xFFFFFFFF },
			{ L"times16", L"Times New Roman", 16, NONANTIALIASED_QUALITY, L"Rg 8", 100, 400, 0x000000, 0xFFFFFFFF },
			{ L"dunkel", L"Segoe UI", 16, CLEARTYPE_QUALITY, L"Dunkel Äpfel 123", 700, 200, 0xEBEBEB, 0x181A20 },
			{ L"verlauf", L"Segoe UI", 16, CLEARTYPE_QUALITY, L"Text auf Verlauf", 700, 300, 0x000000, 0xFFFFFFFE },   // Grund: Verlauf
			{ L"markiert", L"Segoe UI", 16, CLEARTYPE_QUALITY, L"Markierter Text", 700, 400, 0xFFFFFF, 0x0078D7 },    // Grund: markiert (Rechteck genau um den Text)
		};
		const int nF = int(sizeof(faelle) / sizeof(faelle[0]));
		struct Lage { std::vector<int> xs; int asc = 0, hoehe = 0, breite = 0; };
		std::vector<Lage> lagen(nF);
		auto dibAnlegen = [&](HDC& dc, HBITMAP& bmp, void*& bits, HGDIOBJ& alt) {
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			dc = CreateCompatibleDC(nullptr); bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); alt = SelectObject(dc, bmp);
			RECT r{ 0, 0, B, H }; HBRUSH weiss = CreateSolidBrush(RGB(255, 255, 255)); FillRect(dc, &r, weiss); DeleteObject(weiss);
			SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(0, 0, 0));
		};
		auto rgb = [](uint32_t c) { return RGB((c >> 16) & 255, (c >> 8) & 255, c & 255); };
		std::vector<uint32_t> quelle(size_t(B) * H);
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
				const RECT lr{ f.x, f.y, f.x + lagen[i].breite, f.y + lagen[i].hoehe };
				if (f.grund == 0x181A20) { RECT fl{ lr.left - 12, lr.top - 8, lr.right + 12, lr.bottom + 8 }; HBRUSH br = CreateSolidBrush(rgb(f.grund)); FillRect(dc, &fl, br); DeleteObject(br); }
				if (f.grund == 0xFFFFFFFE) { // Verlauf unter dem Text
					for (int yy = lr.top - 8; yy < lr.bottom + 8; yy++) for (int xx = lr.left - 12; xx < lr.right + 12; xx++) {
						const int v = 150 + (xx - lr.left) * 100 / std::max(1, lagen[i].breite); HBRUSH br = CreateSolidBrush(RGB(v, v, 255 - v / 2)); RECT p{ xx, yy, xx + 1, yy + 1 }; FillRect(dc, &p, br); DeleteObject(br); }
				}
				if (f.grund == 0x0078D7) { HBRUSH br = CreateSolidBrush(rgb(f.grund)); RECT fl = lr; FillRect(dc, &fl, br); DeleteObject(br); }
				SetTextColor(dc, rgb(f.tinte));
				TextOutW(dc, f.x, f.y, f.text, n);
				SelectObject(dc, af); DeleteObject(fo);
			}
			GdiFlush(); memcpy(quelle.data(), bits, quelle.size() * 4);
			for (auto& p : quelle) p |= 0xFF000000;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
		}
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		if (SUCCEEDED(hr)) hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = B; td.Height = H; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		if (SUCCEEDED(hr)) hr = d2dAufbauen(ziel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		pruefe(SUCCEEDED(hr), "Text neu: Aufbau der Software-Grafik mit Direct2D (1920x1080)");
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); return; }
		lm_setzeLesezeile(L"", -1, -1);
		lm_setzeSchriftEntfaerben(1);
		lm_setzeTextNeuAn(0); lm_setzeTextNeu(nullptr, 0);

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
		// Läufe aus den Fällen (Auswahl der Fälle, Verschiebung für den Mehrbildschirm-Test, Breite für den Passform-Test)
		std::vector<LmTextLauf> lst;
		auto laufListe = [&](std::vector<int> welche, int dxv = 0, int dyv = 0, double breitenFaktor = 1.0, uint32_t farbeUeberschreiben = 0xFFFFFFF0u) {
			lst.clear();
			for (int i : welche) {
				const Fall& f = faelle[i];
				LmTextLauf l{};
				l.x = f.x + dxv; l.y = f.y + dyv; l.breite = int(std::lround(lagen[i].breite * breitenFaktor)); l.hoehe = lagen[i].hoehe;
				l.grundlinie = f.y + dyv + lagen[i].asc; l.schriftPx = float(f.px); l.gewicht = 400; l.kursiv = 0;
				l.farbe = farbeUeberschreiben != 0xFFFFFFF0u ? farbeUeberschreiben : f.tinte; l.grund = 0xFFFFFFFFu; l.schriftart = f.art; l.text = f.text;
				lst.push_back(l);
			}
		};
		auto setzeListe = [&](uint64_t stand = ~0ull) {
			if (stand == ~0ull) lm_setzeTextNeu(lst.data(), int(lst.size())); else lm_setzeTextNeuMitStand(lst.data(), int(lst.size()), stand);
		};
		// Referenz: dieselbe Schrift direkt in Zielgröße (Graustufen), Zeichen an der skalierten Stelle, gleiche Grundlinie (wie in schriftMasse)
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
		auto iouVon = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& r, int x0, int y0, int x1, int y1) {
			size_t s = 0, v = 0;
			for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { const bool pa = helligkeitBgra(a[size_t(y) * B + x]) < 128, pr = helligkeitBgra(r[size_t(y) * B + x]) < 128; s += pa && pr; v += pa || pr; }
			return v ? double(s) / double(v) : NAN;
		};
		auto gleich = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { return a == b; };
		auto hexFarbe = [](uint32_t c) { char b[16]; snprintf(b, sizeof b, "%06X", unsigned(c & 0xFFFFFF)); return std::string(b); };
		auto unterschiede = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) { size_t n = 0; for (size_t i = 0; i < a.size(); i++) n += a[i] != b[i]; return n; };

		// ---------- 1. reine Funktionen ----------
		{
			const RECT lauf{ 100, 100, 200, 120 };
			pruefe(tnSchmutzTrifft(lauf, RECT{ 150, 105, 160, 110 }) && tnSchmutzTrifft(lauf, RECT{ 190, 90, 205, 101 }) && tnSchmutzTrifft(lauf, RECT{ 0, 0, 1920, 1080 }),
				"Text neu: ein Änderungs-Rechteck, das das Laufrechteck berührt, macht den Lauf veraltet (innen, am Rand, ganzer Bildschirm)");
			pruefe(!tnSchmutzTrifft(lauf, RECT{ 200, 100, 220, 120 }) && !tnSchmutzTrifft(lauf, RECT{ 100, 120, 200, 140 }) && !tnSchmutzTrifft(lauf, RECT{ 0, 0, 50, 50 }),
				"Gegenprobe: Rechtecke daneben (rechts, darunter, weit weg) berühren den Lauf nicht");
			{
				const int b = 60, h = 20; std::vector<int> w(size_t(b) * h, 0);
				for (int x = 0; x < b; x++) if (x < 20 || x > 24) w[size_t(16) * b + x] = w[size_t(17) * b + x] = 200;   // zwei Zeilen dick, Lücke für eine Unterlänge
				const auto u = tnUnterstreichung(w, b, h, 14, 16.0f);
				pruefe(u.size() == 2 && u[0].top == 16 && u[0].bottom == 18 && u[0].right == 20 && u[1].left == 25, "Unterstreichung: zwei Stücke mit Lücke für die Unterlänge, zwei Pixel dick");
				std::fill(w.begin(), w.end(), 0); for (int x = 0; x < b; x++) if (x % 10 < 7) w[size_t(16) * b + x] = 200;
				pruefe(tnUnterstreichung(w, b, h, 14, 16.0f).empty(), "Gegenprobe: die Bögen von \"ggg\" sind keine Unterstreichung");
				std::vector<uint32_t> z(size_t(20) * 10, 0xFFFFFFu), feld(size_t(20) * 60, 0xFFFFFFu); for (int i = 0; i < 10; i++) z[size_t(i) * 20 + size_t(i)] = 0;   // eine "Zeile": Schrägstrich
				auto lege = [&](int y0) { for (int i = 0; i < 200; i++) feld[size_t(y0) * 20 + size_t(i)] = z[size_t(i)]; };
				lege(5); auto w1 = tnRollen(z, 20, 10, feld, 60, 25); lege(40); auto w2 = tnRollen(z, 20, 10, feld, 60, 25);
				feld[size_t(5) * 20 + 3] = 0; auto w3 = tnRollen(z, 20, 10, feld, 60, 25);
				pruefe(w1 == std::vector<int>{ -20 } && w2 == std::vector<int>{ 15, -20 }, "Rollen: die Zeile wird 20 Pixel weiter oben wiedergefunden; steht sie zweimal da, kommt die nähere zuerst");
				pruefe(w3 == std::vector<int>{ 15 } && tnRollen(std::vector<uint32_t>(200, 0xFFFFFFu), 20, 10, feld, 60, 25).empty(), "Gegenprobe Rollen: ein anderer Bildpunkt genügt zum Verwerfen, ein leerer Streifen passt nirgends");
				std::vector<float> a(24, 0.0f), s(24, 0.0f), leer(24, 0.0f); for (int i = 0; i < 6; i++) { a[size_t(8 + i)] = float(3 + i); s[size_t(10 + i)] = float(2 * (3 + i)); }
				pruefe(tnVersatz(a, s, 2.5f) == 2.0f && tnVersatz(a, a, 2.5f) == 0.0f && tnVersatz(a, leer, 2.5f) == 0.0f, "Versatz: zwei Pixel verschoben wird erkannt, gleich und leer geben 0");
			}
			{
				const int b = 40, h = 15; std::vector<uint32_t> a(size_t(b) * h, 0xFFFFFFFFu), n = a; RECT box{};
				auto setze = [&](int x0, int y0, int x1, int y1) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) n[size_t(y) * b + x] = 0xFF000000u; };
				pruefe(tnAenderung(a, n, b, h) == 0, "Änderung im Lauf: unverändert -> 0");
				setze(20, 0, 22, 15); pruefe(tnAenderung(a, n, b, h, &box) == 1 && box.left == 20 && box.right == 22 && box.top == 0 && box.bottom == 15, "Änderung im Lauf: eine 2 Pixel breite Schreibmarke über die ganze Höhe -> 1 (Schreibmarke, Kasten 20..22)");
				n = a; setze(10, 1, 30, 14); pruefe(tnAenderung(a, n, b, h) == 1, "Änderung im Lauf: eine dicke Schreibmarke (20 Pixel breit) -> 1");
				n = a; setze(20, 0, 22, 6); pruefe(tnAenderung(a, n, b, h) == 2, "Gegenprobe: ein nur 6 Pixel hoher Strich (unter 60 % der Höhe) ist keine Schreibmarke -> 2");
				n = a; setze(20, 2, 22, 13); setze(26, 2, 28, 13); setze(22, 7, 26, 8); pruefe(tnAenderung(a, n, b, h) == 2, "Gegenprobe: ein getipptes Zeichen (Pixel in Glyphenform, nicht gefüllt) -> 2");
				n = a; for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) n[size_t(y) * b + x] = 0xFF000000u; pruefe(tnAenderung(a, n, b, h) == 2, "Gegenprobe: der ganze Lauf ändert sich (breiter als 64 Pixel bzw. Text verschoben) -> 2");
				std::vector<uint32_t> a2(size_t(80) * h, 0xFFFFFFFFu), n2 = a2; for (int y = 0; y < h; y++) for (int x = 5; x < 75; x++) n2[size_t(y) * 80 + x] = 0xFF000000u;
				pruefe(tnAenderung(a2, n2, 80, h) == 2, "Gegenprobe: ein gefüllter Balken von 70 Pixel Breite ist keine Schreibmarke -> 2");
			}
			{ // Tippen in einer Zeile (29.12.2026): links bleibt stehen, rechts rückt mit
				const int g[3] = { 255, 255, 255 }; const int BW = 12, H2 = 24;
				auto bild = [&](const std::string& t, int b2, int marke = -1, float versatz = 0) {   // "Buchstaben" als feste Muster, 10 von 12 Spalten Tinte
					std::vector<float> f(size_t(b2 + 2) * H2, 0.0f);
					for (size_t k = 0; k < t.size(); k++) if (t[k] != ' ') for (int y = 4; y < 20; y++) for (int x = 0; x < 10; x++) { const int xx = int(k) * BW + 1 + x; const uint32_t m = (uint32_t(t[k]) * 2654435761u) ^ (uint32_t(y / 3) * 40503u * uint32_t(t[k])); if (xx < b2 && (x < 2 || ((m >> (x / 2 + 5)) & 1))) f[size_t(y) * (b2 + 2) + xx] = 1.0f; }
					std::vector<uint32_t> p2(size_t(b2) * H2);
					for (int y = 0; y < H2; y++) for (int x = 0; x < b2; x++) { const float a1 = f[size_t(y) * (b2 + 2) + x], a0 = x ? f[size_t(y) * (b2 + 2) + x - 1] : 0.0f; int v = int(255.0f * (1.0f - (a1 * (1 - versatz) + a0 * versatz)) + 0.5f); if (marke >= 0 && (x == marke || x == marke + 1)) v = 0; p2[size_t(y) * b2 + x] = 0xFF000000u | uint32_t(v * 0x10101); }
					return p2;
				};
				const std::string alt = "Franz jagt im Taxi"; const int b2 = int(alt.size()) * BW, bn = b2 + 4 * H2; const auto A = bild(alt, b2);
				TnTeilung t = tnTeilen(A, bild("Franz jSagt im Taxi", bn), b2, bn, H2, g);
				pruefe(t.links >= 7 * BW - 2 && t.links <= 7 * BW + 1 && t.ab >= 7 * BW - 1 && t.ab <= 7 * BW + 1 && t.bis == b2 && t.dx == 12.0f, "Tippen: ein Buchstabe mitten in der Zeile -> links bleibt bis Spalte " + std::to_string(t.links) + ", ab Spalte " + std::to_string(t.ab) + " rückt der Text um " + std::to_string(t.dx) + " mit");
				t = tnTeilen(A, bild("Franz jagt im Taxi.", bn), b2, bn, H2, g); pruefe(t.links == b2, "Tippen am Zeilenende: der gelesene Text bleibt ganz stehen");
				t = tnTeilen(bild(alt, b2, 7 * BW - 1), bild("Franz jSagt im Taxi", bn, 8 * BW - 1), b2, bn, H2, g); pruefe(t.ab >= 7 * BW - 1 && t.ab <= 7 * BW + 2 && t.dx == 12.0f, "Tippen: auch mit sichtbarer Schreibmarke vorher und nachher rückt der Text rechts davon mit");
				t = tnTeilen(A, bild("Franz agt im Taxi", bn), b2, bn, H2, g); pruefe(t.links >= 6 * BW - 2 && t.ab >= 7 * BW - 1 && t.ab <= 9 * BW && t.dx == -12.0f, "Löschen: der Text rechts rückt nach links (" + std::to_string(t.dx) + ")");
				t = tnTeilen(A, bild("Franz jXgt im Taxi", bn), b2, bn, H2, g); pruefe(t.links >= 7 * BW - 2 && t.ab >= 8 * BW - 2 && t.ab <= 8 * BW + 1 && t.dx == 0.0f, "Überschreiben: nur der eine Buchstabe fällt weg, rechts bleibt alles stehen");
				{ auto n2 = bild("Franz jSagt im Taxi", bn, -1, 0.5f); const auto links2 = bild("Franz j", bn); for (int y = 0; y < H2; y++) for (int x = 0; x < 7 * BW; x++) n2[size_t(y) * bn + x] = links2[size_t(y) * bn + x];
				  t = tnTeilen(A, n2, b2, bn, H2, g); pruefe(t.ab >= 0 && std::fabs(t.dx - 12.5f) <= 0.26f, "Tippen: halbe Pixel Verschiebung werden erkannt (" + std::to_string(t.dx) + ")"); }
				t = tnTeilen(A, bild("Franz quer durch Bay", bn), b2, bn, H2, g); pruefe(t.links >= 6 * BW - 2 && t.links <= 6 * BW + 1 && t.ab < 0, "Gegenprobe: rechts steht etwas anderes -> dort gilt nichts mehr");
				t = tnTeilen(A, bild("Ganz anderer Satz da", bn), b2, bn, H2, g); pruefe(t.links == 0 && t.ab < 0, "Gegenprobe: ganz anderer Text -> gar nichts bleibt stehen");
				RECT wo{}; pruefe(tnMarkeGewandert(bild(alt, b2, 47), bild(alt, b2, 107), b2, H2, g, wo) && wo.left == 107 && wo.right == 109, "Pfeiltaste: nur die Schreibmarke ist gewandert -> der Lauf gilt weiter, sie steht jetzt bei Spalte " + std::to_string(wo.left));
				pruefe(!tnMarkeGewandert(A, bild("Franz jXgt im Taxi", b2), b2, H2, g, wo), "Gegenprobe: ein anderer Buchstabe ist keine gewanderte Schreibmarke");
				auto r2 = A; for (int x = 40; x < 42; x++) r2[size_t(x)] = r2[size_t(b2 + x)] = 0xFF000000u;
				pruefe(tnAenderung(A, r2, b2, H2) == 0, "Nachbarzeile: ihre Schreibmarke ragt zwei Bildzeilen herein -> der Lauf gilt weiter");
				for (int y = 2; y < 6; y++) for (int x = 40; x < 42; x++) r2[size_t(y) * b2 + x] = 0xFF000000u;
				pruefe(tnAenderung(A, r2, b2, H2) == 2, "Gegenprobe: reicht die Änderung tiefer hinein, zählt sie");
			}
			{ // Unterlängen der Zeile darüber: die obersten zwei Zeilen haben Tinte, wo der eigene Text keine hat
				const int b = 40, h = 24; std::vector<int> ab(size_t(b) * h, 0); std::vector<uint8_t> probe(size_t(b) * h, 0);
				for (int y = 5; y < 18; y++) for (int x = 4; x < 7; x++) { ab[size_t(y) * b + x] = 255; probe[size_t(y) * b + x] = 255; }
				const int ohneU = tnFremdOben(ab, probe, b, h, 255);
				for (int y = 0; y < 2; y++) for (int x = 20; x < 26; x++) ab[size_t(y) * b + x] = 200;
				const int mitU = tnFremdOben(ab, probe, b, h, 255);
				for (int x = 30; x < 34; x++) probe[size_t(0) * b + x] = 255;
				pruefe(mitU == 2 && ohneU == 0, "Unterlängen der Zeile darüber: zwei Bildzeilen gehören ihr und werden nicht übermalt");
				pruefe(tnFremdOben(ab, probe, b, h, 255) == 0, "Gegenprobe Unterlängen: steht dort eigener Text, wird die ganze Fläche gefüllt");
			}
			{ // Markierungen: Welle unter Text erkannt; ClearType-Säume und reine Schrift nicht
				const int b = 120, h = 30; const float weiss[3] = { 1, 1, 1 }, schwarz[3] = { 0, 0, 0 };
				std::vector<uint32_t> px(size_t(b) * h, 0xFFFFFFFFu);
				auto setze = [&](int x0, int y0, int x1, int y1, uint32_t c) { for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) px[size_t(y) * b + x] = c; };
				for (int k = 0; k < 10; k++) { setze(5 + k * 11, 4, 7 + k * 11, 22, 0xFF000000u); setze(9 + k * 11, 12, 12 + k * 11, 14, 0xFF808080u); }   // Schrift: Striche, grau Kantenmischung
				const auto ohne = tnMarkenMaske(px, b, h, weiss, schwarz, 20);
				for (int x = 4; x < 100; x++) { const int y = 25 + ((x / 3) & 1); px[size_t(y) * b + x] = 0xFFE01010u; px[size_t(y + 1) * b + x] = 0xFFE01010u; }   // rote Welle
				const auto mit = tnMarkenMaske(px, b, h, weiss, schwarz, 20);
				int imBand = 0, sonst = 0; for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) { const int a = mit.empty() ? 0 : mit[size_t(y) * b + x]; if (a > 128) { if (y >= 24 && y <= 27) imBand++; else sonst++; } }
				pruefe(ohne.empty() && imBand >= 150 && sonst == 0, "Markierung: rote Welle unter der Schrift erkannt (" + std::to_string(imBand) + " Pixel im Band, " + std::to_string(sonst) + " daneben); reine Schrift mit Graustufen-Kanten: keine");
				{ // hohe geglättete Welle wie in LibreOffice (12 Pixel lang, 5 hoch, nie eine dichte Zeile); Gegenprobe: dieselben Pixel, aber von Spalte zu Spalte springend
					auto male = [&](bool springt) {
						std::vector<uint32_t> q(size_t(b) * h, 0xFFFFFFFFu);
						for (int k = 0; k < 10; k++) for (int y = 4; y < 20; y++) q[size_t(y) * b + 6 + k * 11] = 0xFF000000u;
						for (int x = 4; x < 100; x++) { const float mitte = 24.5f + 2.2f * std::sin(float(springt ? (x * 5) % 12 : x) * 6.2831853f / 12.0f);
							for (int y = 20; y < h; y++) { const float d = 1.0f - std::fabs(float(y) - mitte) / 1.2f; if (d <= 0) continue; const int c = int(255.0f * (1.0f - d)); q[size_t(y) * b + x] = 0xFF000000u | (uint32_t(200 + c * 55 / 255) << 16) | (uint32_t(c) << 8) | uint32_t(c); } }
						return q; };
					const auto hoch = tnMarkenMaske(male(false), b, h, weiss, schwarz, 16), sprung = tnMarkenMaske(male(true), b, h, weiss, schwarz, 16);
					int spalten = 0; for (int x = 4; x < 100 && !hoch.empty(); x++) { bool da = false; for (int y = 20; y < h; y++) da = da || hoch[size_t(y) * b + x] > 100; spalten += da; }
					pruefe(spalten >= 90, "Markierung: hohe geglättete Welle (LibreOffice) bleibt erhalten (" + std::to_string(spalten) + " von 96 Spalten)");
					auto geteilt = male(false); for (int y = 4; y < h; y++) for (int x = 20; x < 24; x++) geteilt[size_t(y) * b + x] = 0xFF000000u;   // Unterlänge eines p nach 16 Pixeln
					const auto stuecke = tnMarkenMaske(geteilt, b, h, weiss, schwarz, 16);
					int vorne = 0; for (int x = 4; x < 20 && !stuecke.empty(); x++) { bool da = false; for (int y = 20; y < h; y++) da = da || stuecke[size_t(y) * b + x] > 100; vorne += da; }
					pruefe(vorne >= 15, "Markierung: das kurze Stück einer Welle vor einer Unterlänge bleibt auch erhalten (" + std::to_string(vorne) + " von 16 Spalten)");
					pruefe(sprung.empty(), "Gegenprobe Markierung: dieselben Farben ohne durchgehenden Verlauf sind keine Welle");
				}
				std::vector<uint32_t> ct(size_t(b) * h, 0xFFFFFFFFu);
				for (int k = 0; k < 10; k++) for (int y = 4; y < 27; y++) { ct[size_t(y) * b + 5 + k * 11] = 0xFFFF8040u; ct[size_t(y) * b + 6 + k * 11] = 0xFF000000u; ct[size_t(y) * b + 7 + k * 11] = 0xFF4060FFu; }   // ClearType-Säume über die ganze Höhe
				pruefe(tnMarkenMaske(ct, b, h, weiss, schwarz, 20).empty(), "Gegenprobe Markierung: ClearType-Farbsäume über die ganze Schrifthöhe sind keine Welle");
			}
			{ // 25.12.2026 (Calc): Gitterlinien am Rand des Laufs und Tinte je Farbkanal
				const int b = 14, h = 24, weiss[3] = { 255, 255, 255 }; std::vector<uint32_t> z(size_t(b + 2) * (h + 2), 0xFFFFFFFFu);
				for (int x = 0; x < b + 2; x++) z[size_t(h + 1) * (b + 2) + x] = z[size_t(1) * (b + 2) + x] = 0xFFCCCCCCu;
				for (int y = 0; y < h + 2; y++) z[size_t(y) * (b + 2) + b] = 0xFFCCCCCCu;
				const auto li = tnGitter(z, b, h, weiss);
				pruefe(li.size() == 3 && li[0].top == 0 && li[1].top == h && li[2].left == b - 1 && li[2].bottom == h, "Tabelle: Gitterlinien oben, unter dem Lauf und rechts gefunden (" + std::to_string(li.size()) + ")");
				for (int y = 0; y < h + 2; y++) z[size_t(y) * (b + 2)] = 0xFFFFFFFFu;
				const auto kurz = tnGitter(z, b, h, weiss); pruefe(kurz.size() == 1, "Gegenprobe Tabelle: eine Linie, die am Rand des Laufs endet, ist keine Gitterlinie");
				const float gw[3] = { 1, 1, 1 }; float t1[3] = { 0.25f, 0.12f, 0.2f }, t2[3] = { 0.2f, 0.25f, 0.45f };
				std::vector<uint32_t> ct, blau;
				for (int k = 0; k < 8; k++) { ct.push_back(0xFF500000u); ct.push_back(0xFF000060u); ct.push_back(0xFF303030u); blau.push_back(0xFF1F5080u); blau.push_back(0xFF404070u); blau.push_back(0xFF1F3864u); }
				tnTinteJeKanal(ct, gw, t1); tnTinteJeKanal(blau, gw, t2);
				pruefe(t1[0] < 0.02f && t1[1] < 0.02f && t1[2] < 0.02f, "Tinte: schwarze ClearType-Ziffer ohne reines Pixel wird schwarz, nicht violett");
				pruefe(std::fabs(t2[0] - 0x1F / 255.0f) < 0.02f && std::fabs(t2[2] - 0x64 / 255.0f) < 0.02f, "Gegenprobe Tinte: dunkelblaue Schrift bleibt dunkelblau");
			}
			{ // 26.12.2026 (Calc): dünne rote Welle unter ClearType-Schrift, echte Pixel zweier Zellen ("gypsum" mit Welle, "Quelle" ohne)
				static const uint32_t mit[71 * 24] = { 0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x000000,0x000000,0x006FBF,0xFFFFDF,0x973F00,0x003F97,0xDFFFDF,0x973F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xBF6F00,0x000000,0x000000,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x000000,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFBF6F,0x000000,0x000000,0x000000,0x3F97DF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x006F6F,0x6F0000,0x003F97,0xDFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xBF6F00,0x00003F,0x3F3F00,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6F6F6F,0x006FBF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97976F,0x006FBF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x003F97,0xDFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x6FBFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x000000,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x000000,0x000000,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x6FBFFF,0xFFFFBF,0x6F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x6FBFFF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFBF6F,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00006F,0x6F6F00,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFBF,0x6F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x006F6F,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x3F3F00,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x2D0000,0x684170,0xFFE5AB,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFD0D0,0xFF9570,0x7D0000,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFD0D0,0xD94100,0x180038,0x97DFFF,0xBF6F00,0x000000,0x000000,0x000000,0x889BD0,0xFF9595,0xFFE5E5,0xFFFFFF,0xFFFFFF,0xDF973F,0x000000,0x000000,0x2D0000,0x680000,0x180063,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x610000,0x680000,0x180000,0x00003F,0x97DFFF,0xDF973F,0x00003F,0x97DFFF,0xFFD0D0,0xFF7041,0x180000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x610000,0x684170,0xFFE5E5,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x006FBF,0xFFCACA,0xFFE9E9,0xFFD4D4,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3125,0x9A0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7658,0xE20000,0x4C4D85,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xE13300,0xCD000C,0xB59BB2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3131,0xFFB2B2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3131,0xFFB2B2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3131,0xFFB2B2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3131,0xFFB2B2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFADAD,0xFF4E4E,0xFF7676,0xFF3131,0xFFB2B2,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFC6C6,0xFF5151,0xFFF2F2,0xFFA8A8,0xDF3500,0x39002F,0xC5798A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFDF97,0xA80000,0xA1496B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xDF973F,0x00003F,0xD06372,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xBF6F00,0x00003F,0xD06372,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF7272,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF7272,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF7272,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF7272,0xFF7B7B,0xFFC4C4,0xFF8A8A,0xFF7676,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF7171,0xFF8B8B,0xFFCFCF,0xFF7F7F,0xFF9595,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF8459,0xC00000,0x6E2354,0xDFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xD89898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF9898,0xFF5151,0xFF8F8F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFF9595,0xFF5A5A,0xFF8E8E,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x000000,0x000000,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC };
				static const uint32_t ohneW[59 * 24] = { 0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x000000,0x000000,0x000000,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x000000,0x000000,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x003F97,0xDFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFBF,0x6F0000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x000000,0x000000,0x000000,0x000000,0x000000,0x000000,0x00006F,0xBFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xDF973F,0x00003F,0x97DFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x003F97,0xDFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFDF97,0x3F0000,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x000000,0x000000,0x000000,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x000000,0x000000,0x000000,0x6FBFFF,0xFFBF6F,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0x6F0000,0x000000,0x000000,0x000000,0x00006F,0xBFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x00006F,0xBFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x3F97DF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x00003F,0x97DFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFBF6F,0x000000,0x006FBF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFDF,0x973F00,0x000000,0x6FBFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xBF6F00,0x000000,0x000000,0x003F97,0xDFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xFFFFFF,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC,0xCCCCCC };
				const float gw[3] = { 1, 1, 1 }, ts[3] = { 0, 0, 0 };
				std::vector<uint32_t> reineFarbe; const auto m1 = tnMarkenMaske(std::vector<uint32_t>(mit, mit + 71 * 24), 71, 24, gw, ts, 18.0f, &reineFarbe), m2 = tnMarkenMaske(std::vector<uint32_t>(ohneW, ohneW + 59 * 24), 59, 24, gw, ts, 18.0f);
				int n1 = 0, hoch = 0; for (size_t i = 0; i < m1.size(); i++) if (m1[i]) { n1++; hoch += i / 71 < 16; }
				int rot = 0, da = 0; for (size_t i = 0; i < m1.size(); i++) { const int gg = int((mit[i] >> 8) & 255), bb = int(mit[i] & 255); if ((mit[i] >> 16) == 255 && std::abs(gg - bb) <= 3 && gg <= 0xC4) { rot++; da += m1[i] ? 1 : 0; } }   // die kräftigen Pixel der Welle selbst
				pruefe(rot >= 40 && da * 10 >= rot * 9 && hoch == 0, "Dünne Rechtschreib-Welle unter ClearType-Schrift erkannt (" + std::to_string(da) + " von " + std::to_string(rot) + " Wellenpixeln, " + std::to_string(n1) + " markiert)");
				pruefe(m2.empty(), "Gegenprobe Welle: ClearType-Schrift ohne Welle hat keine Markierung");
				float t[3] = { 0.02f, 0.02f, 0.1f }; std::vector<uint32_t> ig; for (int k = 0; k < 6; k++) { ig.push_back(0x000051); ig.push_back(0x0000AF); }
				tnTinteJeKanal(ig, gw, t); pruefe(t[2] < 0.02f, "Tinte: zwei schwarze Buchstaben ohne volles Blau werden schwarz, nicht dunkelblau");
			}
			{ // 25.12.2026 (Word): was außer dem Text im Lauf steht. "Text": 12 Striche mit einer Lücke (Leerzeichen) in der Mitte, Zeile 8 bis 22
				const int b = 160, h = 32; const float px = 24; const size_t N = size_t(b) * h;
				std::vector<uint8_t> probe(N, 0), ohne(N, 0);
				for (int k = 0; k < 12; k++) for (int y = 8; y < 22; y++) for (int x = 0; x < 3; x++) probe[size_t(y) * b + (k < 6 ? 4 : 18) + k * 11 + x] = 255;
				std::vector<int> grundbild(N, 0); for (size_t i = 0; i < N; i++) grundbild[i] = probe[i];
				auto mitKasten = [&](int x0, int y0, int x1, int y1, int wert) { auto w = grundbild; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) w[size_t(y) * b + x] = std::max(w[size_t(y) * b + x], wert); return w; };
				auto pr = [&](const std::vector<int>& w) { return tnRest(w, probe, ohne, b, h, px, 255); };
				const TnRest nur = pr(grundbild);
				pruefe(!nur.fremd && !nur.fehlt && nur.striche.empty() && nur.punkte.empty() && nur.schreibmarke.right == 0, "Rest im Lauf: reiner Text - nichts Zusätzliches gefunden");
				{ std::vector<int> w(N, 0); for (int y = 1; y < h; y++) for (int x = 2; x < b; x++) w[size_t(y) * b + x] = grundbild[size_t(y - 1) * b + x - 2];
				  const TnRest r = pr(w); pruefe(!r.fremd && !r.fehlt && r.striche.empty(), "Rest im Lauf: derselbe Text um 2 und 1 Pixel versetzt gilt noch als gleich"); }
				{ const TnRest r = pr(mitKasten(4, 15, 62, 17, 255)); pruefe(!r.fremd && r.striche.size() == 2 && r.striche[0].left == 4 && r.striche[0].right == 62 && r.striche[0].top == 15, "Rest im Lauf: durchgestrichenes Wort - zwei Bildzeilen Linie gefunden (" + std::to_string(r.striche.size()) + ")"); }
				{ // zwei Querstriche nebeneinander ("gt"), im Bild verbunden und eine Zeile höher als im gerechneten Text; Gegenprobe: dieselbe Linie drei Zeilen höher
					auto p2 = probe; for (int x = 4; x < 32; x++) if (x < 17 || x > 18) for (int y = 11; y < 13; y++) p2[size_t(y) * b + x] = 255;
					auto bild = [&](int y0) { std::vector<int> w(N, 0); for (size_t i = 0; i < N; i++) w[i] = probe[i]; for (int x = 4; x < 32; x++) for (int y = y0; y < y0 + 2; y++) w[size_t(y) * b + x] = 255; return w; };
					const TnRest r = tnRest(bild(10), p2, ohne, b, h, px, 255), g = tnRest(bild(3), p2, ohne, b, h, px, 255);
					pruefe(r.striche.empty() && !r.fremd, "Rest im Lauf: verbundene Querstriche zweier Buchstaben (gt) sind keine Linie (" + std::to_string(r.striche.size()) + ")");
					pruefe(g.striche.size() == 2, "Gegenprobe Rest im Lauf: dieselbe Linie abseits der Buchstaben wird gefunden (" + std::to_string(g.striche.size()) + ")"); }
				{ // eng stehende Buchstaben mit Farbsäumen in den Lücken ("nen"), eine Zeile durch den Querstrich: keine Linie; Gegenprobe mit gleichmäßiger Farbe
					auto bild = [&](int a, int c) { auto w = grundbild; for (int x = 4; x < 32; x++) { int& v = w[size_t(15) * b + x]; if (v < 100) v = x % 2 ? a : c; } return w; };
					const TnRest r = pr(bild(50, 140)), g = pr(bild(120, 120));
					pruefe(r.striche.empty(), "Rest im Lauf: Farbsäume zwischen Buchstaben sind keine Linie (" + std::to_string(r.striche.size()) + ")");
					pruefe(g.striche.size() == 1, "Gegenprobe Rest im Lauf: dieselbe Stelle in einer Farbe ist eine Linie (" + std::to_string(g.striche.size()) + ")"); }
				{ const TnRest r = pr(mitKasten(4, 25, 62, 26, 255)); pruefe(!r.fremd && r.striche.size() == 1 && r.striche[0].top == 25, "Rest im Lauf: nur ein Wort der Zeile unterstrichen - Linie gefunden"); }
				{ const TnRest r = pr(mitKasten(2, 2, 64, 30, 90)); pruefe(r.fremd, "Rest im Lauf: farbig markiertes Wort - Lauf bleibt Pixelbild"); }
				{ const TnRest r = pr(mitKasten(70, 14, 74, 18, 255)); pruefe(!r.fremd && r.punkte.size() == 1 && std::fabs(r.punkte[0].x - 72) < 0.1f && std::fabs(r.punkte[0].y - 16) < 0.1f && r.punkte[0].r > 1.8f && r.punkte[0].r < 2.8f, "Rest im Lauf: Leerzeichen-Punkt in der Lücke gefunden, Lage und Größe stimmen"); }
				{ const TnRest r = pr(mitKasten(66, 8, 76, 22, 255)); pruefe(r.fremd && r.punkte.empty(), "Rest im Lauf: ein Zeichen, das im Text nicht vorkommt - Lauf bleibt Pixelbild"); }
				{ auto w = grundbild; for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (x >= 80 && x < 105) w[size_t(y) * b + x] = 0; const TnRest r = pr(w); pruefe(r.fehlt, "Rest im Lauf: im Bild fehlen Zeichen des Texts - Lauf bleibt Pixelbild"); }
				{ auto w = grundbild; for (int y = 0; y < h; y++) for (int x = 0; x < 11; x++) w[size_t(y) * b + x] = 255 - w[size_t(y) * b + x];
				  const TnRest r = pr(w); pruefe(!r.fremd && !r.fehlt && r.schreibmarke.left == 0 && r.schreibmarke.right == 11, "Rest im Lauf: breite umkehrende Schreibmarke über dem ersten Buchstaben erkannt (0 bis 11: " + std::to_string(r.schreibmarke.left) + " bis " + std::to_string(r.schreibmarke.right) + ")"); }
				{ // geglättete rote Welle wie in Word bei 200 %: Deckung statt Mischfarbe, keine Lücken
					const float weiss[3] = { 1, 1, 1 }, schwarz[3] = { 0, 0, 0 }; std::vector<uint32_t> px2(N, 0xFFFFFFu), farbe;
					for (int x = 4; x < 150; x++) { const float mitte = 25.5f + 1.5f * std::fabs(float((x + 40) % 8) - 4.0f) / 2.0f - 1.5f;
						for (int y = 20; y < h; y++) { const float d = 1.0f - std::fabs(float(y) - mitte) / 1.1f; if (d <= 0) continue; const uint32_t c = uint32_t(255.0f * (1.0f - d)); px2[size_t(y) * b + x] = 0xFF0000u | c << 8 | c; } }
					const auto m = tnMarkenMaske(px2, b, h, weiss, schwarz, px, &farbe); int voll = 0; bool rein = true;
					for (int x = 4; x < 150 && !m.empty(); x++) { int s = 0; for (int y = 20; y < h; y++) { const size_t i = size_t(y) * b + x; s += m[i]; if (m[i] > 0) rein = rein && ((farbe[i] >> 8) & 255) < 70; } voll += s > 200; }
					pruefe(voll >= 140 && rein, "Markierung: geglättete Word-Welle in jeder Spalte mit voller Deckung und reiner Farbe (" + std::to_string(voll) + " von 146 Spalten)"); }
				{ // große Schrift (Word bei 140 %): dieselbe Welle, durch Wortlücke und Unterlängen in Stücke geteilt
					const int bb = 420, hh = 100; const float weiss[3] = { 1, 1, 1 }, schwarz[3] = { 0, 0, 0 }; std::vector<uint32_t> px2(size_t(bb) * hh, 0xFFFFFFu), farbe; int soll = 0, ist = 0;
					auto frei = [&](int x) { return (x >= 200 && x < 224) || (x >= 262 && x < 270) || (x >= 300 && x < 308); };
					for (int x = 4; x < 410; x++) { if (x >= 200 && x < 224) continue; const float mitte = 87.0f + 1.5f * std::fabs(float((x + 40) % 8) - 4.0f) / 2.0f - 1.5f;
						for (int y = 60; y < hh; y++) { if (frei(x)) { if (y < 92) px2[size_t(y) * bb + x] = 0; continue; } const float d = 1.0f - std::fabs(float(y) - mitte) / 1.1f; if (d <= 0) continue; const uint32_t c = uint32_t(255.0f * (1.0f - d)); px2[size_t(y) * bb + x] = 0xFF0000u | c << 8 | c; } }
					const auto m = tnMarkenMaske(px2, bb, hh, weiss, schwarz, 81.0f, &farbe);
					for (int x = 4; x < 410; x++) if (!frei(x)) { soll++; int s = 0; for (int y = 60; y < hh && !m.empty(); y++) s += m[size_t(y) * bb + x]; ist += s > 200; }
					pruefe(ist >= soll - 6, "Markierung: Welle bei großer Schrift, geteilt durch Wortlücke und Unterlängen, bleibt ganz (" + std::to_string(ist) + " von " + std::to_string(soll) + " Spalten)"); }
				{ // Schreibmarke über einem senkrechten Strich mit geglätteter Kante (N am Zeilenanfang)
					auto w = grundbild; auto p2 = probe; for (int y = 8; y < 22; y++) p2[size_t(y) * b + 3] = 140;
					for (int y = 0; y < h; y++) for (int x = 0; x < 11; x++) w[size_t(y) * b + x] = 255 - (x == 3 && y >= 8 && y < 22 ? 100 : w[size_t(y) * b + x]);
					const TnRest r = tnRest(w, p2, ohne, b, h, px, 255); pruefe(r.schreibmarke.left == 0 && r.schreibmarke.right == 11, "Rest im Lauf: Schreibmarke über einer geglätteten Kante bleibt ein Stück (" + std::to_string(r.schreibmarke.left) + " bis " + std::to_string(r.schreibmarke.right) + ")"); }
			}
			pruefe(tnBreitePasst(100, 100) && tnBreitePasst(100, 108) && tnBreitePasst(108, 100) && !tnBreitePasst(100, 112) && !tnBreitePasst(100, 90) && !tnBreitePasst(0, 10) && !tnBreitePasst(10, 0),
				"Laufbreite gegen Layoutbreite: bis 8 % Abweichung passt, darüber nicht (Gegenprobe 112 und 90 von 100)");
			const TnAusschnitt a = tnAusschnitt(RECT{ 1920, 0, 3840, 1080 }, 20.0f, 10.5f, 4.0f, 1920, 1080, 1920, 1080);
			pruefe(a.l == 1940 && a.o == 10 && a.r == 1940 + 480 && a.u == 281, "Ausschnitt in Desktop-Pixeln: zweiter Bildschirm (Ursprung 1920), Zoom 4: " + std::to_string(a.l) + "," + std::to_string(a.o) + "," + std::to_string(a.r) + "," + std::to_string(a.u));
			const TnAusschnitt a2 = tnAusschnitt(RECT{ 0, 0, 1920, 1080 }, 1900.0f, 1000.0f, 1.0f, 1920, 1080, 1920, 1080);
			pruefe(a2.r == 1920 && a2.u == 1080, "Ausschnitt bleibt auf dem Bildschirm (rechts/unten begrenzt)");
			TnFilterWerte fw; fw.filter = 1; float w[3] = { 1, 1, 1 }, o[3];
			tnFilter(w, fw, 1.0f, o);
			pruefe(o[0] == 0 && o[1] == 0 && o[2] == 0, "Farbrechnung: invertiert macht Weiß zu Schwarz");
			fw.filter = 0; tnFilter(w, fw, 1.0f, o);
			pruefe(o[0] == 1 && o[1] == 1 && o[2] == 1, "Gegenprobe: normal lässt Weiß weiß");
		}

		// ---------- 2. Formtreue gegen die Referenz (Zoom 4, 8, 16), Neuzeichnen gegen Glättung ----------
		const double zooms[] = { 4, 8, 16 };
		double iouMit[3] = { 0, 0, 0 }, iouBik[3] = { 0, 0, 0 }, iouKs[3] = { 0, 0, 0 };
		bool gleichOhne = true; size_t zeichenPixel[3] = { 0, 0, 0 };
		{
			laufListe({ 0, 1, 2, 3 });
			for (int zi = 0; zi < 3; zi++) {
				for (int i = 0; i < 4; i++) {
					const double z = zooms[zi], ox = faelle[i].x - 6, oy = faelle[i].y - 6;
					const std::vector<uint32_t> ref = referenz(i, ox, oy, z);
					const int x0 = std::max(0, int((faelle[i].x - 3 - ox) * z)), x1 = std::min(B, int((faelle[i].x + lagen[i].breite + 3 - ox) * z));
					const int y0 = std::max(0, int((faelle[i].y - 3 - oy) * z)), y1 = std::min(H, int((faelle[i].y + lagen[i].hoehe + 4 - oy) * z));
					lm_setzeTextNeuAn(0); setzeListe();
					const auto bik = lauf(ox, oy, z, 0, 2);
					iouBik[zi] += iouVon(bik, ref, x0, y0, x1, y1) / 4;
					const auto ks = lauf(ox, oy, z, 0, 3);
					iouKs[zi] += iouVon(ks, ref, x0, y0, x1, y1) / 4;
					lm_setzeTextNeuAn(1); setzeListe();
					const auto mit = lauf(ox, oy, z, 0, 3);
					const double iou = iouVon(mit, ref, x0, y0, x1, y1);
					iouMit[zi] += iou / 4;
					zeichenPixel[zi] += unterschiede(mit, ks);
					zeile("       Text neu Zoom " + std::to_string(int(z)) + " " + std::to_string(faelle[i].px) + " px [" + std::string(faelle[i].name, faelle[i].name + wcslen(faelle[i].name)) + "]: IoU neu " + txt(iou) + " (kantenscharf " + txt(iouVon(ks, ref, x0, y0, x1, y1)) + ", bikubisch " + txt(iouVon(bik, ref, x0, y0, x1, y1)) + "), Lauf Skala " + txt(mTn.laufBreiteSkala(0), 3) + ", Ablehnung: " + (mTn.laufAbgelehnt(i) ? mTn.laufGrund(i) : "keine"));
					if (zi == 1 || zi == 2) {
						std::vector<uint32_t> stapel;
						for (const auto* b : { &bik, &ks, &mit, &ref }) for (int y = y0; y < y1; y++) stapel.insert(stapel.end(), b->begin() + size_t(y) * B + x0, b->begin() + size_t(y) * B + x1);
						schreibeBmp(ordner + L"\\textneu-" + faelle[i].name + L"-z" + std::to_wstring(int(z)) + L".bmp", (const uint8_t*)stapel.data(), (x1 - x0) * 4, x1 - x0, 4 * (y1 - y0));
					}
				}
			}
			for (int zi = 0; zi < 3; zi++) {
				const std::string zn = "Zoom " + std::to_string(int(zooms[zi]));
				zeile("       MITTEL Text neu " + zn + ": IoU " + txt(iouMit[zi]) + " (kantenscharf " + txt(iouKs[zi]) + ", bikubisch " + txt(iouBik[zi]) + ")");
				pruefe(iouMit[zi] > 0.85 && iouMit[zi] > iouKs[zi] + 0.15 && iouMit[zi] > iouBik[zi] + 0.15,
					"Text neu " + zn + ": Formtreue (IoU, 4 Texte) " + txt(iouMit[zi]) + " über 0,85 und mindestens 0,15 über jeder Glättung (kantenscharf " + txt(iouKs[zi]) + ", bikubisch " + txt(iouBik[zi]) + ")");
				pruefe(zeichenPixel[zi] > 3000, "Gegenprobe " + zn + ": das Neuzeichnen verändert das Bild wirklich (" + std::to_string(zeichenPixel[zi]) + " Pixel anders als kantenscharf)");
			}
			// Gegenprobe: Neuzeichnen aus -> Bild bitgleich wie ohne Liste (also die alten Werte)
			const double z = 8, ox = faelle[0].x - 6, oy = faelle[0].y - 6;
			lm_setzeTextNeuAn(0); setzeListe(); const auto aus = lauf(ox, oy, z, 0, 3);
			lm_setzeTextNeu(nullptr, 0); const auto ohne = lauf(ox, oy, z, 0, 3);
			pruefe(gleich(aus, ohne), "Text neu aus (Standard): das Bild ist bitgleich wie ohne Läufe, auch wenn eine Liste gesetzt ist");
			lm_setzeTextNeuAn(1); setzeListe(); const auto an = lauf(ox, oy, z, 0, 3);
			pruefe(!gleich(an, ohne), "Gegenprobe: mit Text neu an unterscheidet sich das Bild (" + std::to_string(unterschiede(an, ohne)) + " Pixel)");
			(void)gleichOhne;
			// "Fette Schrift": Striche deutlich kräftiger, nichts wandert, und aus ist wirklich aus
			auto tinte = [&](const std::vector<uint32_t>& b) { size_t n = 0; for (uint32_t p : b) n += (p & 255) < 128; return n; };
			auto mitteX = [&](const std::vector<uint32_t>& b) { double s = 0, n = 0; for (size_t i = 0; i < b.size(); i++) if ((b[i] & 255) < 128) { s += double(i % size_t(B)); n++; } return n > 0 ? s / n : 0.0; };
			lm_setzeTextNeuFett(1); const auto fett = lauf(ox, oy, z, 0, 3);
			lm_setzeTextNeuFett(0); const auto wieder = lauf(ox, oy, z, 0, 3);
			size_t verloren = 0; for (size_t i = 0; i < an.size(); i++) verloren += (an[i] & 255) < 64 && (fett[i] & 255) > 128;
			const double mehr = double(tinte(fett)) / double(std::max<size_t>(1, tinte(an))), weg = std::fabs(mitteX(fett) - mitteX(an));
			schreibeBmp(ordner + L"\\textneu-fett.bmp", (const uint8_t*)fett.data(), B * 4, B, H);
			pruefe(mehr > 1.25 && mehr < 1.8 && verloren == 0 && weg < 4.0, "Fette Schrift: " + txt(mehr) + "-mal so viel Tinte (1,25 bis 1,8), kein Strich geht verloren (" + std::to_string(verloren) + "), Schwerpunkt wandert " + txt(weg) + " px (unter 4)");
			pruefe(gleich(wieder, an), "Gegenprobe Fette Schrift: ausgeschaltet ist das Bild wieder bitgleich");
		}

#include "textneu-test-veralten.inc"
		// ---------- 4. Filter: Fläche passt zum gefilterten Umfeld; Text in Filterfarbe ----------
		{
			const double z = 8;
			auto pixelAus = [&](const std::vector<uint32_t>& b, int sx, int sy, double ox, double oy) { return b[size_t(std::lround((sy - oy) * z)) * B + size_t(std::lround((sx - ox) * z))] & 0xFFFFFF; };
			auto abw = [](uint32_t a, uint32_t b) { int m = 0; for (int s = 0; s < 24; s += 8) m = std::max(m, std::abs(int((a >> s) & 255) - int((b >> s) & 255))); return m; };
			struct F { int filter; const char* name; bool anpassung; };
			const F filter[] = { { 0, "normal", false }, { 1, "invertiert", false }, { 2, "grau", false }, { 3, "zweifarbig", false }, { 4, "smart", false }, { 5, "Helligkeit invertiert", false }, { 6, "Verlauf", false }, { 0, "normal mit Helligkeit/Kontrast/Sättigung/Tönung", true }, { 1, "invertiert mit Farbanpassung", true } };
			lm_setzeTextNeuAn(1);
			for (const F& fl : filter) {
				if (fl.anpassung) { lm_setzeFarbanpassung(0.15f, 1.4f, 0.6f); lm_setzeToenung(0xFFD890, 0.4f); }
				for (int fall : { 0, 4 }) {
					const double ox = faelle[fall].x - 6, oy = faelle[fall].y - 6;
					laufListe({ fall });
					const RECT lr{ faelle[fall].x, faelle[fall].y, faelle[fall].x + lagen[fall].breite, faelle[fall].y + lagen[fall].hoehe };
					lm_setzeTextNeu(nullptr, 0); const auto ohne = lauf(ox, oy, z, fl.filter, 0);
					setzeListe(); const auto mit = lauf(ox, oy, z, fl.filter, 0);
					// Eckpunkte im Lauf, wo kein Zeichen steht: links oben und rechts unten (1 Pixel innen), gegen das Umfeld 2 Pixel außerhalb (beide Seiten)
					const uint32_t innenLO = pixelAus(mit, lr.left, lr.top, ox, oy), aussenLO = pixelAus(ohne, lr.left - 2, lr.top - 2, ox, oy);
					const uint32_t innenRU = pixelAus(mit, lr.right - 1, lr.bottom - 1, ox, oy), aussenRU = pixelAus(ohne, lr.right + 1, lr.bottom + 1, ox, oy);
					const int a1 = abw(innenLO, aussenLO), a2 = abw(innenRU, aussenRU);
					// Tinte: im Lauf muss es Pixel in (gefilterter) Textfarbe geben - für 'normal' schwarz/hell, nicht der Grund
					size_t anders = 0; for (int y = int((lr.top - oy) * z); y < int((lr.bottom - oy) * z); y++) for (int x = int((lr.left - ox) * z); x < int((lr.right - ox) * z); x++) anders += abw(mit[size_t(y) * B + x] & 0xFFFFFF, innenLO) > 100;
					pruefe(mTn.laufBereit(0) && a1 <= 2 && a2 <= 2 && anders > 300,
						std::string("Text neu, Filter ") + fl.name + (fall == 4 ? " (dunkler Grund)" : "") + ": gefüllte Fläche = gefiltertes Umfeld (Abweichung " + std::to_string(a1) + "/" + std::to_string(a2) + " von 255), Text deutlich anders (" + std::to_string(anders) + " Pixel)");
					if (fl.filter == 1 && !fl.anpassung && fall == 0) {
						pruefe(abw(innenLO, 0xFFFFFF) > 200 && (innenLO & 0xFFFFFF) == 0, "Gegenprobe Filter invertiert: der Grund ist schwarz, nicht das ungefilterte Weiß");
						size_t hell = 0; for (int y = int((lr.top - oy) * z); y < int((lr.bottom - oy) * z); y++) for (int x = int((lr.left - ox) * z); x < int((lr.right - ox) * z); x++) hell += abw(mit[size_t(y) * B + x] & 0xFFFFFF, 0xFFFFFF) < 12;
						pruefe(hell > 300, "Filter invertiert: die Schrift ist weiß (" + std::to_string(hell) + " reinweiße Pixel)");
					}
					if (fl.filter == 0 && !fl.anpassung && fall == 0) {
						size_t sw = 0; for (int y = int((lr.top - oy) * z); y < int((lr.bottom - oy) * z); y++) for (int x = int((lr.left - ox) * z); x < int((lr.right - ox) * z); x++) sw += abw(mit[size_t(y) * B + x] & 0xFFFFFF, 0) < 12;
						pruefe(sw > 300, "Filter normal: die Schrift ist schwarz (" + std::to_string(sw) + " reinschwarze Pixel)");
					}
				}
				if (fl.anpassung) { lm_setzeFarbanpassung(0, 1, 1); lm_setzeToenung(0xFFFFFF, 0); }
			}
			// Gegenprobe der Farbrechnung: mit einem falschen Filter (normal statt invertiert) würde die Fläche NICHT zum Umfeld passen
			{
				const double ox = faelle[0].x - 6, oy = faelle[0].y - 6;
				laufListe({ 0 });
				const RECT lr{ faelle[0].x, faelle[0].y, faelle[0].x + lagen[0].breite, faelle[0].y + lagen[0].hoehe };
				lm_setzeTextNeu(nullptr, 0); const auto ohneInv = lauf(ox, oy, z, 1, 0);
				setzeListe(); const auto mitInv = lauf(ox, oy, z, 1, 0);
				(void)mitInv;
				const uint32_t umfeld = pixelAus(ohneInv, lr.left - 2, lr.top - 2, ox, oy);
				pruefe(abw(umfeld, 0xFFFFFF) > 200, "Gegenprobe: das gefilterte Umfeld (invertiert) ist deutlich anders als die ungefilterte Grundfarbe Weiß - der Test unterscheidet also");
			}
			lm_setzeTextNeu(nullptr, 0);
		}

		// ---------- 5. Ansicht, Zoom, Ausnahmen, Mehrbildschirm ----------
		{
			lm_setzeTextNeuAn(1);
			const double z = 8, ox = faelle[0].x - 6, oy = faelle[0].y - 6;
			laufListe({ 0 });
			setzeListe();
			const auto sichtbar = lauf(ox, oy, z, 0, 0);
			int sl = 0, so = 0, sr = 0, su = 0; const int gueltig = lm_holeAusschnitt(&sl, &so, &sr, &su);
			pruefe(gueltig == 1 && sl == int(ox) && so == int(oy) && sr == int(ox) + 240 && su == int(oy) + 135, "lm_holeAusschnitt: Ansicht bei Ursprung (" + std::to_string(int(ox)) + "," + std::to_string(int(oy)) + ") Zoom 8 = " + std::to_string(sl) + "," + std::to_string(so) + "," + std::to_string(sr) + "," + std::to_string(su));
			// Lauf außerhalb der Ansicht: nichts
			laufListe({ 3 }); setzeListe();
			lm_setzeTextNeu(nullptr, 0); const auto leer = lauf(ox, oy, z, 0, 0);
			laufListe({ 3 }); setzeListe();
			pruefe(gleich(lauf(ox, oy, z, 0, 0), leer), "Lauf außerhalb der Ansicht: nichts gezeichnet (bitgleich wie ohne Läufe)");
			// Lauf nur halb in der Ansicht: gezeichnet, aber nur innerhalb seines Rechtecks
			laufListe({ 0 }); setzeListe();
			const double ox2 = faelle[0].x + lagen[0].breite / 2.0; // Ansicht beginnt in der Mitte des Laufs
			lm_setzeTextNeu(nullptr, 0); const auto leer2 = lauf(ox2, oy, z, 0, 0);
			setzeListe(); const auto halb = lauf(ox2, oy, z, 0, 0);
			int minX = B, maxX = -1, minY = H, maxY = -1; size_t n = 0;
			for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) if (halb[size_t(y) * B + x] != leer2[size_t(y) * B + x]) { minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y); n++; }
			const int rechts = int(std::lround((faelle[0].x + lagen[0].breite - ox2) * z)), unten = int(std::lround((faelle[0].y + lagen[0].hoehe - oy) * z)), oben = int(std::lround((faelle[0].y - oy) * z));
			pruefe(n > 100 && minX >= 0 && maxX < rechts && minY >= oben && maxY < unten + int(z), "Lauf halb in der Ansicht: gezeichnet nur innerhalb seines Rechtecks (x 0.." + std::to_string(maxX) + " von " + std::to_string(rechts) + ", y " + std::to_string(minY) + ".." + std::to_string(maxY) + ")");
			// Zoom unter 2: nichts
			setzeListe();
			const auto z15 = lauf(ox, oy, 1.5, 0, 0);
			lm_setzeTextNeu(nullptr, 0); const auto z15leer = lauf(ox, oy, 1.5, 0, 0);
			pruefe(gleich(z15, z15leer), "Zoom unter 2 (1,5): kein Neuzeichnen (bitgleich wie ohne Läufe)");
			laufListe({ 0 }); setzeListe();
			const auto z2 = lauf(ox, oy, 2.0, 0, 0);
			lm_setzeTextNeu(nullptr, 0); const auto z2leer = lauf(ox, oy, 2.0, 0, 0);
			pruefe(!gleich(z2, z2leer), "Gegenprobe: bei Zoom 2 wird neu gezeichnet (" + std::to_string(unterschiede(z2, z2leer)) + " Pixel)");
			laufListe({ 0 }); setzeListe();
			// Ausnahme: Lauf liegt in einer Ausnahme (Fenster, das nicht vergrößert werden soll) - nichts gezeichnet
			const std::vector<RECT> alteAusn = mShaderAusnahmen;
			mShaderAusnahmen = { RECT{ faelle[0].x - 10, faelle[0].y - 10, faelle[0].x + lagen[0].breite + 10, faelle[0].y + lagen[0].hoehe + 10 } };
			const auto mitAusnahme = lauf(ox, oy, z, 0, 0);
			lm_setzeTextNeu(nullptr, 0); const auto ausnahmeLeer = lauf(ox, oy, z, 0, 0);
			pruefe(gleich(mitAusnahme, ausnahmeLeer), "Lauf in einer Ausnahme: nichts gezeichnet (die ruhige dunkle Fläche der Ausnahme bleibt)");
			mShaderAusnahmen = alteAusn;
			// Mehrbildschirm: Bildschirm-Ursprung (3000, 200); die Läufe in Desktop-Koordinaten gesetzt - gleiches Bild wie ohne Verschiebung
			laufListe({ 0 }); setzeListe(); const auto normal = lauf(ox, oy, z, 0, 0);
			mBildschirm = RECT{ 3000, 200, 3000 + B, 200 + H };
			laufListe({ 0 }, 3000, 200); setzeListe(); const auto verschoben = lauf(ox, oy, z, 0, 0);
			int vl = 0, vo = 0, vr = 0, vu = 0; lm_holeAusschnitt(&vl, &vo, &vr, &vu);
			pruefe(gleich(verschoben, normal) && !gleich(normal, leer2) && vl == 3000 + int(ox) && vo == 200 + int(oy), "Mehrbildschirm: Bildschirm bei (3000,200), Läufe in Desktop-Pixeln -> dasselbe Bild; Ausschnitt in Desktop-Pixeln (" + std::to_string(vl) + "," + std::to_string(vo) + ")");
			laufListe({ 0 }); setzeListe();   // ohne Verschiebung auf dem verschobenen Bildschirm: Rechteck liegt nicht auf dem Bildschirm
			const auto danebenListe = lauf(ox, oy, z, 0, 0);
			lm_setzeTextNeu(nullptr, 0); const auto danebenLeer = lauf(ox, oy, z, 0, 0);
			pruefe(gleich(danebenListe, danebenLeer), "Gegenprobe Mehrbildschirm: Läufe mit Koordinaten eines anderen Bildschirms werden nicht gezeichnet");
			mBildschirm = RECT{ 0, 0, 0, 0 };
			lm_setzeTextNeu(nullptr, 0);
		}

		// ---------- 6. Passform und zweifelhafte Läufe ----------
		{
			lm_setzeTextNeuAn(1);
			const double z = 8, ox = faelle[0].x - 6, oy = faelle[0].y - 6;
			lm_setzeTextNeu(nullptr, 0); const auto ohne = lauf(ox, oy, z, 0, 0);
			laufListe({ 0 }, 0, 0, 1.05); setzeListe(); const auto f105 = lauf(ox, oy, z, 0, 0);
			const bool ok105 = mTn.laufBereit(0) && !gleich(f105, ohne);
			laufListe({ 0 }, 0, 0, 1.15); setzeListe(); const auto f115 = lauf(ox, oy, z, 0, 0);
			const bool ab115 = mTn.laufAbgelehnt(0) && gleich(f115, ohne);
			pruefe(ok105 && ab115, "Passform: Laufbreite 5 % größer als das Layout -> gezeichnet; 15 % größer -> nicht gezeichnet (Pixelbild bleibt: " + std::string(mTn.laufGrund(0)) + ")");
			laufListe({ 0 }, 0, 0, 0.85); setzeListe(); const auto f85 = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufAbgelehnt(0) && gleich(f85, ohne), "Passform: Laufbreite 15 % kleiner als das Layout -> nicht gezeichnet");
			// Rechtschreib-Welle: rote Welle unter dem Lauf im Pixelbild -> nach dem Neuzeichnen liegt sie wieder rot über dem Text; ohne Welle kein Rot (Gegenprobe)
			{
				const int i = 1; const RECT lr{ faelle[i].x, faelle[i].y, faelle[i].x + lagen[i].breite, faelle[i].y + lagen[i].hoehe };
				std::vector<uint32_t> mitWelle = quelle;
				for (int x = lr.left + 2; x < lr.right - 2; x++) { const int y = lr.bottom - 3 + ((x / 2) & 1); mitWelle[size_t(y) * B + x] = 0xFFE01010u; mitWelle[size_t(y - 1) * B + x] = 0xFFE01010u; }
				const double ox1 = faelle[i].x - 6, oy1 = faelle[i].y - 6;
				auto rot = [&](const std::vector<uint32_t>& bild) { int n = 0; for (uint32_t p : bild) { const int r = (p >> 16) & 255, gg = (p >> 8) & 255, bb = p & 255; n += r > 150 && gg < 110 && bb < 110; } return n; };
				laufListe({ i }); setzeListe(); const auto ohneWelle = lauf(ox1, oy1, z, 0, 0); const int markenOhne = mTn.laufMarkenPixel(0);
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(mitWelle.data());
				lm_setzeTextNeu(nullptr, 0); const int rotPixelbild = rot(lauf(ox1, oy1, z, 0, 0)); laufListe({ i });
				setzeListe(); const auto mitWelleNeu = lauf(ox1, oy1, z, 0, 0); const int markenMit = mTn.laufMarkenPixel(0); const bool bereitMit = mTn.laufBereit(0);
				if (GetEnvironmentVariableW(L"FREIELUPE_WELLE_BILD", nullptr, 0) > 0) { schreibeBmp(L"C:/FreieLupe/welle-neu.bmp", (const uint8_t*)mitWelleNeu.data(), UINT(B) * 4, B, H); schreibeBmp(L"C:/FreieLupe/welle-quelle.bmp", (const uint8_t*)mitWelle.data(), UINT(B) * 4, B, H); }
				uint32_t g3 = 0, t3 = 0; uint64_t s3 = 0; mTn.laufFarben(0, g3, t3, s3);
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data());
				pruefe(markenOhne == 0 && bereitMit && markenMit > 0 && rot(mitWelleNeu) > 2000 && rot(ohneWelle) == 0,
					"Rechtschreib-Welle: im Pixelbild erkannt (" + std::to_string(markenMit) + " Pixel) und nach dem Neuzeichnen wieder rot zu sehen (" + std::to_string(rot(mitWelleNeu)) + " rote Pixel, ohne Welle " + std::to_string(rot(ohneWelle)) + ", Pixelbild mit Welle " + std::to_string(rotPixelbild) + ", Lauf " + std::to_string(lagen[i].breite) + "x" + std::to_string(lagen[i].hoehe) + ", " + mTn.markenStatus() + ")");
				pruefe(((t3 >> 16) & 255) < 80, "Rechtschreib-Welle: die Schriftfarbe bleibt schwarz (die rote Welle zählt nicht zur Tinte), Rotanteil " + std::to_string((t3 >> 16) & 255));
			}
			// Vorstufe "kantenscharf" nur im geänderten Gebiet: Ergebnis gleich wie ganz neu gerechnet, Fläche viel kleiner; Gegenprobe ohne Meldung: alt
			{
				lm_setzeTextNeu(nullptr, 0);
				const double z4 = 4, oxv = faelle[1].x - 40, oyv = faelle[1].y - 40;
				lauf(oxv, oyv, z4, 0, 3);   // ganz (neue Quelle -> ungültig)
				std::vector<uint32_t> q2 = quelle; const RECT r{ faelle[1].x + 4, faelle[1].y + 1, faelle[1].x + 40, faelle[1].y + 12 };
				for (int y = r.top; y < r.bottom; y++) for (int x = r.left; x < r.right; x++) q2[size_t(y) * B + x] = (~q2[size_t(y) * B + x]) | 0xFF000000u;
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q2.data());
				mKlarGueltig = true; mKlarSchmutz.clear(); const auto alt = lauf(oxv, oyv, z4, 0, 3);              // Gegenprobe: ohne Meldung bleibt die alte Vorstufe
				mKlarSchmutz = { r }; const auto teil = lauf(oxv, oyv, z4, 0, 3); const long long fTeil = mKlarFlaeche, fVoll = mKlarFlaecheVoll;
				klarUngueltig(); const auto ganz = lauf(oxv, oyv, z4, 0, 3);
				int anders = 0, maxAbw = 0, altAnders = 0;
				for (size_t i = 0; i < ganz.size(); i++) {
					int d = 0; for (int s = 0; s < 24; s += 8) d = std::max(d, std::abs(int((teil[i] >> s) & 255) - int((ganz[i] >> s) & 255)));
					maxAbw = std::max(maxAbw, d); anders += d > 2; altAnders += alt[i] != ganz[i];
				}
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data());
				// Kleine Naht erlaubt: das Teilpixel-Raster (iterativ) beginnt im Stück neu, die Nachbarn außen stehen schon auf dem Endstand (gemessen: höchstens 5 von 255)
				pruefe(maxAbw <= 8 && anders <= 100 && fTeil > 0 && fTeil * 4 < fVoll && altAnders > 100,
					"Vorstufe nur im geänderten Gebiet: wie ganz neu gerechnet (" + std::to_string(anders) + " Pixel mehr als 2 Stufen anders, größte Abweichung " + std::to_string(maxAbw) + " von 255, erlaubt 8" +
					"), gerechnet " + std::to_string(fTeil) + " von " + std::to_string(fVoll) + " Gebietspixeln; Gegenprobe ohne Änderungsmeldung: " + std::to_string(altAnders) + " Pixel alt");
			}
			// Formprüfung: derselbe Text rückwärts (gleiche Buchstaben, gleiche Breite, gleiche Lage) passt nicht zum Bild -> nicht gezeichnet; richtig herum schon
			{
				laufListe({ 1 }); setzeListe(); const auto richtig = lauf(ox, oy, z, 0, 0); const float wRichtig = mTn.laufGestalt(0); const bool bereitRichtig = mTn.laufBereit(0);
				std::wstring rueck(faelle[1].text); std::reverse(rueck.begin(), rueck.end());
				laufListe({ 1 }); lst[0].text = rueck.c_str(); setzeListe(); lauf(ox, oy, z, 0, 0); const float wRueck = mTn.laufGestalt(0);
				pruefe(bereitRichtig && wRichtig >= TN_GESTALT_MIN && mTn.laufAbgelehnt(0) && wRueck < TN_GESTALT_MIN,
					"Formprüfung: richtiger Text passt zum Bild (Wert " + std::to_string(wRichtig) + "), derselbe Text rückwärts nicht (" + std::to_string(wRueck) + ", Grenze " + std::to_string(TN_GESTALT_MIN) + ") - " + std::string(mTn.laufGrund(0)));
				(void)richtig;
			}
			// Browser: Größe gerundet bzw. ohne Seitenzoom gemeldet (Edge 110 %: Rechteck 10 % breiter UND höher als die gemeldete Größe) -> Größe angepasst, gezeichnet
			laufListe({ 0 }); lst[0].schriftPx = float(faelle[0].px / 1.1); setzeListe(); const auto groesser = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufBereit(0) && !gleich(groesser, ohne), std::string("Passform: Schriftgröße 10 % zu klein gemeldet (Browser-Zoom 110 %), Rechteck passt in Breite und Höhe zur echten Größe -> Größe angepasst und gezeichnet (") + (mTn.laufAbgelehnt(0) ? mTn.laufGrund(0) : "ok") + ")");
			// Grund einfarbig? Verlauf und markierter Text werden abgelehnt, normaler und dunkler Grund nicht
			laufListe({ 0, 4, 5, 6 }); setzeListe(); lauf(ox, oy, z, 0, 0);
			uint32_t g4 = 0, t4 = 0, g0 = 0, t0 = 0; uint64_t s4 = 0, s0 = 0;
			mTn.laufFarben(1, g4, t4, s4); mTn.laufFarben(0, g0, t0, s0);
			pruefe(mTn.laufBereit(0) && mTn.laufBereit(1) && mTn.laufAbgelehnt(2) && mTn.laufAbgelehnt(3),
				std::string("Zweifelhafte Läufe: weißer und dunkler Grund werden gezeichnet; Verlauf (") + mTn.laufGrund(2) + ") und markierter Text (" + mTn.laufGrund(3) + ") nicht");
			char b[80]; snprintf(b, sizeof b, "Grund weiß %06X, dunkel %06X (soll 181A20), Tinte %06X", g0, g4, t4);
			pruefe(g0 == 0xFFFFFF && g4 == 0x181A20, std::string("Grundfarbe aus dem Pixelbild abgetastet (häufigste Farbe im Rand): ") + b);
			laufListe({ 4 }, 0, 0, 1.0, 0xFFFFFFFFu); setzeListe(); lauf(ox, oy, z, 0, 0);
			uint32_t gd, td2; uint64_t sd; mTn.laufFarben(0, gd, td2, sd);
			pruefe(mTn.laufBereit(0) && ((td2 >> 16) & 255) > 0xA0 && ((td2 >> 8) & 255) > 0xA0 && (td2 & 255) > 0xA0, "Textfarbe unbekannt, hell auf dunklem Grund: aus den Pixeln bestimmt -> hell (" + hexFarbe(td2) + ", mindestens A0A0A0; Grund 181A20)");
			// Textfarbe unbekannt (0xFFFFFFFF): wird aus den Pixeln bestimmt
			laufListe({ 0 }, 0, 0, 1.0, 0xFFFFFFFFu); setzeListe(); lauf(ox, oy, z, 0, 0);
			uint32_t gu, tu; uint64_t su; mTn.laufFarben(0, gu, tu, su);
			pruefe(mTn.laufBereit(0) && ((tu >> 16) & 255) < 0x58 && ((tu >> 8) & 255) < 0x58 && (tu & 255) < 0x58, "Textfarbe unbekannt: aus den Pixeln bestimmt, schwarzer Text -> dunkel (" + hexFarbe(tu) + ", höchstens 585858)");
			// Schriftart gibt es nicht: nichts gezeichnet
			laufListe({ 0 }); lst[0].schriftart = L"Gibt Es Nicht Sans"; setzeListe(); const auto fehlt = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufAbgelehnt(0) && gleich(fehlt, ohne), std::string("Schriftart fehlt: Lauf wird nicht gezeichnet (") + mTn.laufGrund(0) + ")");
			// Lage geprüft: Läufe, deren Rechteck nicht über der Schrift im Pixelbild liegt, werden nicht gezeichnet
			laufListe({ 0 }, 8, 0); setzeListe(); const auto seitlich = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufAbgelehnt(0) && gleich(seitlich, ohne), std::string("Lage: Rechteck 8 Pixel zu weit rechts -> nicht gezeichnet (") + mTn.laufGrund(0) + ")");
			laufListe({ 0 }, 0, -7); setzeListe(); const auto zuHoch = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufAbgelehnt(0) && gleich(zuHoch, ohne), std::string("Lage: Rechteck 7 Pixel zu hoch -> nicht gezeichnet (") + mTn.laufGrund(0) + ")");
			laufListe({ 0 }, 0, 7); setzeListe(); const auto zuTief = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufAbgelehnt(0) && gleich(zuTief, ohne), std::string("Lage: Rechteck 7 Pixel zu tief -> nicht gezeichnet (") + mTn.laufGrund(0) + ")");
			laufListe({ 0 }, 2, 1); setzeListe(); const auto klein = lauf(ox, oy, z, 0, 0);
			pruefe(mTn.laufBereit(0) && !gleich(klein, ohne), "Gegenprobe Lage: eine kleine Verschiebung (2 Pixel seitlich, 1 hoch) ist noch in Ordnung und wird gezeichnet");
			// Textfarbe von NVDA, die nicht zum Pixelbild passt (schwarz auf dunklem Grund): die abgetastete Farbe gilt
			laufListe({ 4 }, 0, 0, 1.0, 0x000000); setzeListe(); lauf(ox, oy, z, 0, 0);
			uint32_t gw, tw; uint64_t sw; mTn.laufFarben(0, gw, tw, sw);
			pruefe(mTn.laufBereit(0) && ((tw >> 8) & 255) > 0xA0, "Falsche Textfarbe von NVDA (schwarz auf dunklem Grund, im Bild ist die Schrift hell): die abgetastete helle Farbe gilt (" + hexFarbe(tw) + ")");
			laufListe({ 4 }, 0, 0, 1.0, 0xFF8800); setzeListe(); lauf(ox, oy, z, 0, 0);
			mTn.laufFarben(0, gw, tw, sw);
			pruefe(mTn.laufBereit(0) && tw == 0xFF8800, "Gegenprobe: eine zum Pixelbild passende Farbe von NVDA (hell auf dunklem Grund, hier Orange) wird genommen (" + hexFarbe(tw) + ")");
			lm_setzeTextNeu(nullptr, 0);
		}

		// ---------- 7. Zeit (WARP; die echte Grafikkarte misst lm_messeTextNeu) ----------
		{
			lm_setzeTextNeuAn(1);
			const double z = 4, ox = 90, oy = 90;
			laufListe({ 0, 1, 2, 3 });
			std::vector<LmTextLauf> viele; for (int k = 0; k < 12; k++) for (auto l : lst) { l.y += 0; viele.push_back(l); }
			lm_setzeTextNeu(viele.data(), int(viele.size()));
			LARGE_INTEGER f, a, e; QueryPerformanceFrequency(&f);
			lauf(ox, oy, z, 0, 0);
			QueryPerformanceCounter(&a); for (int i = 0; i < 10; i++) lauf(ox, oy, z, 0, 0); QueryPerformanceCounter(&e);
			const double mit = 1000.0 * double(e.QuadPart - a.QuadPart) / double(f.QuadPart) / 10;
			lm_setzeTextNeuAn(0);
			QueryPerformanceCounter(&a); for (int i = 0; i < 10; i++) lauf(ox, oy, z, 0, 0); QueryPerformanceCounter(&e);
			const double ohne = 1000.0 * double(e.QuadPart - a.QuadPart) / double(f.QuadPart) / 10;
			zeile("       Text neu, Zeit mit WARP (ohne Grafikkarte): " + txt(mit) + " ms je Bild mit " + std::to_string(viele.size()) + " Läufen gegenüber " + txt(ohne) + " ms ohne; Durchgang selbst " + std::to_string(gTnInfoUs.load()) + " µs");
			lm_setzeTextNeuAn(0); lm_setzeTextNeu(nullptr, 0);
		}
		// ---------- 8. Textwissen für "zweifarbig" über den echten Weg (Läufe von NVDA -> Aufnehmen -> Maske), Neuzeichnen AUS ----------
		{
			// Fette Überschrift: Segoe UI Fett, 128 Pixel, schwarz auf weiß, gezeichnet von GDI wie Windows es täte. Der Lauf kommt wie von NVDA (Rechteck, Schriftart, Größe, Farbe).
			const wchar_t* wt = L"HIH oHo"; const int wx = 60, wy = 60, wpx = 128;
			std::vector<uint32_t> q8(size_t(B) * H, 0xFFFFFFFFu); int tbreite = 0, thoehe = 0, tasc = 0;
			{
				HDC dc; HBITMAP bmp; void* bits; HGDIOBJ alt; dibAnlegen(dc, bmp, bits, alt);
				HFONT fo = CreateFontW(-wpx, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
				HGDIOBJ af = SelectObject(dc, fo);
				TEXTMETRICW tm{}; GetTextMetricsW(dc, &tm);
				SIZE sz{}; GetTextExtentPoint32W(dc, wt, int(wcslen(wt)), &sz);
				tbreite = sz.cx; thoehe = tm.tmHeight; tasc = tm.tmAscent;
				TextOutW(dc, wx, wy, wt, int(wcslen(wt)));
				GdiFlush(); memcpy(q8.data(), bits, q8.size() * 4);
				for (auto& p : q8) p |= 0xFF000000;
				SelectObject(dc, af); DeleteObject(fo); SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
			}
			freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q8.data());
			LmTextLauf l8{}; l8.x = wx; l8.y = wy; l8.breite = tbreite; l8.hoehe = thoehe; l8.grundlinie = wy + tasc; l8.schriftPx = float(wpx); l8.gewicht = 700; l8.kursiv = 0;
			l8.farbe = 0x000000; l8.grund = 0xFFFFFFFFu; l8.schriftart = L"Segoe UI"; l8.text = wt;
			const uint32_t zs = gZweiSchrift.load(), zg = gZweiGrund.load();
			auto naeher = [&](uint32_t p) {   // Ausgabepixel (BGRA): näher an der Schriftfarbe des Filters als an der Grundfarbe?
				auto d2 = [&](uint32_t c) { const int dr = int((p >> 16) & 255) - int((c >> 16) & 255), dg = int((p >> 8) & 255) - int((c >> 8) & 255), db = int(p & 255) - int(c & 255); return dr * dr + dg * dg + db * db; };
				return d2(zs) < d2(zg);
			};
			// Innenpixel = Quellpixel, dessen 7x7-Umgebung ganz schwarz ist; Zoom 2: Ausgabe (2x+1, 2y+1)
			auto innen = [&](const std::vector<uint32_t>& aus, int& n) {
				int falsch = 0; n = 0;
				for (int y = wy + 4; y < wy + thoehe; y++) for (int x = wx + 4; x < wx + tbreite; x++) {
					bool ok = true;
					for (int dy = -3; dy <= 3 && ok; dy++) for (int dx = -3; dx <= 3; dx++) if ((q8[size_t(y + dy) * B + x + dx] & 0xFFFFFF) > 0x303030) { ok = false; break; }
					if (!ok) continue;
					n++; falsch += !naeher(aus[size_t(y * 2 + 1) * B + x * 2 + 1]);
				}
				return falsch;
			};
			lm_setzeTextNeuAn(0); lm_setzeTextWissen(0); lm_setzeTextNeu(nullptr, 0);
			const auto ohne = lauf(0, 0, 2.0, 3, 0);                 // heute: Pixel-Rechnung
			lm_setzeTextWissen(1); lm_setzeTextNeu(&l8, 1); gTnInfoGezeichnet = 0;
			const auto mit = lauf(0, 0, 2.0, 3, 0);                  // Textwissen, Neuzeichnen aus
			const bool bereit8 = mTn.laufBereit(0); const int gez8 = gTnInfoGezeichnet.load();
			mTestWissenAus = true; const auto gegen = lauf(0, 0, 2.0, 3, 0); mTestWissenAus = false;
			lm_setzeTextWissen(0);
			const auto ausA = lauf(0, 0, 2.0, 3, 0);                 // Sammeln aus (und Neuzeichnen aus): die Läufe bleiben ungenutzt
			lm_setzeTextWissen(1);
			int n0, n1, n2; const int f0 = innen(ohne, n0), f1 = innen(mit, n1), f2 = innen(gegen, n2);
			zeile("       Textwissen über NVDA-Lauf (Segoe UI Fett 128 px): falsche Innenpixel ohne " + std::to_string(f0) + " von " + std::to_string(n0) + ", mit Lauf " + std::to_string(f1) + ", Gegenprobe " + std::to_string(f2) + "; Lauf angenommen: " + (bereit8 ? "ja" : "nein"));
			pruefe(bereit8 && gez8 == 0, "Textwissen: der Lauf aus NVDA wird angenommen, obwohl Schrift neu zeichnen aus ist (nichts neu gezeichnet: " + std::to_string(gez8) + " Läufe)");
			pruefe(n0 > 2000 && f1 * 200 <= n1, "Textwissen: mit Lauf höchstens 0,5 % falsche Innenpixel in der fetten Überschrift (" + std::to_string(f1) + " von " + std::to_string(n1) + ")");
			pruefe(f0 * 20 >= n0 && f2 == f0 && gegen == ohne, "Gegenprobe: ohne Textwissen (Schalter aus) bleiben viele falsche Innenpixel (" + std::to_string(f0) + " von " + std::to_string(n0) + "), Bild wie ohne Lauf");
			pruefe(ausA == ohne, "Textwissen aus (Sammeln und Neuzeichnen aus): Bild wie ohne Lauf, Pixel für Pixel");
			// Weg wie im Add-on: Neuzeichnen war AN, wird AUS geschaltet (kurz beides aus -> alle Läufe veraltet), dann Textwissen AN. Die Maschine muss "veraltet" melden
			// (ohne Neuzeichnen gab es diese Zahl nicht - die Maske blieb leer), das Add-on schickt die Liste neu, danach ist die Maske voll.
			{
				lm_setzeTextWissen(0); lm_setzeTextNeuAn(1); lm_setzeTextNeu(&l8, 1); lauf(0, 0, 2.0, 3, 0);
				lm_setzeTextNeuAn(0); textNeuBildNeu(std::vector<RECT>{}, false); lauf(0, 0, 2.0, 3, 0);   // beide aus: ein Bildwechsel in der Lücke macht alle Läufe veraltet
				lm_setzeTextWissen(1); lm_setzeTextNeuAn(0);
				const auto nachLuecke = lauf(0, 0, 2.0, 3, 0);
				LmTextNeuInfo inf{}; lm_holeTextNeuInfo(&inf);
				const int maskeVorher = gTnWissenLaeufe.load();
				lm_setzeTextNeu(&l8, 1);   // das Add-on schickt neu, weil info.veraltet > 0
				const auto nachNeu = lauf(0, 0, 2.0, 3, 0);
				int nn; const int fn = innen(nachNeu, nn);
				pruefe(inf.veraltet > 0 && maskeVorher == 0, "Textwissen: nach dem Umschalten (Neuzeichnen AN -> AUS) meldet lm_holeTextNeuInfo die veralteten Läufe (" + std::to_string(inf.veraltet) + "), die Maske ist bis dahin leer (" + std::to_string(maskeVorher) + ")");
				pruefe(gTnWissenLaeufe.load() > 0 && nn > 2000 && fn * 200 <= nn && !(nachLuecke == nachNeu), "Textwissen: nach dem Neu-Senden (Neuzeichnen AUS, Textwissen AN, echte API) steht der Lauf in der Maske (" + std::to_string(gTnWissenLaeufe.load()) + ") und die Innenpixel stimmen (" + std::to_string(fn) + " von " + std::to_string(nn) + " falsch)");
			}
			// Lauf, der NUR an der Form scheitert (Schriftart nicht installiert): für das Neuzeichnen abgelehnt, fürs Textwissen genügen Rechteck, Grund (einfarbig) und Farben.
			{
				LmTextLauf lf = l8; lf.schriftart = L"Nicht Vorhandene Schrift XY";
				lm_setzeTextWissen(1); lm_setzeTextNeuAn(0); lm_setzeTextNeu(&lf, 1);
				const auto formMit = lauf(0, 0, 2.0, 3, 0);
				const bool abg = mTn.laufAbgelehnt(0); const int maskeForm = gTnWissenLaeufe.load();
				lm_setzeTextNeuAn(1); const auto formAn = lauf(0, 0, 2.0, 3, 0); lm_setzeTextNeuAn(0);   // Neuzeichnen AN: der abgelehnte Lauf wird NICHT gezeichnet, das Bild bleibt gleich
				int nf; const int ff = innen(formMit, nf);
				pruefe(abg && maskeForm > 0 && nf > 2000 && ff * 200 <= nf && formAn == formMit, "Textwissen: Lauf mit fehlender Schriftart (fürs Neuzeichnen abgelehnt: " + std::string(mTn.laufGrund(0)) + ") steht trotzdem in der Maske (" + std::to_string(maskeForm) + "), Innenpixel richtig (" + std::to_string(ff) + " von " + std::to_string(nf) + " falsch), mit Neuzeichnen AN nichts gezeichnet");
				// Gegenprobe: Grund mit Verlauf -> kein Lauf in der Maske
				std::vector<uint32_t> q9 = q8;
				for (int y = wy - 8; y < wy + thoehe + 8; y++) for (int x = wx - 8; x < wx + tbreite + 8; x++) if ((q9[size_t(y) * B + x] & 0xFFFFFF) == 0xFFFFFF) { const uint32_t v = uint32_t(150 + (x - wx + 8) * 105 / (tbreite + 16)); q9[size_t(y) * B + x] = 0xFF000000u | (v << 16) | (v << 8) | (255 - v / 2); }
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q9.data());
				lm_setzeTextNeu(nullptr, 0); lauf(0, 0, 2.0, 3, 0); lm_setzeTextNeu(&lf, 1); lauf(0, 0, 2.0, 3, 0);
				pruefe(mTn.laufAbgelehnt(0) && gTnWissenLaeufe.load() == 0, "Gegenprobe: Grund mit Verlauf -> der Lauf steht nicht in der Maske (" + std::to_string(gTnWissenLaeufe.load()) + ", " + std::string(mTn.laufGrund(0)) + ")");
				freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q8.data());
			}
			lm_setzeTextWissen(0); lm_setzeTextNeu(nullptr, 0);
			freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(quelle.data());
		}
		freigeben(lager); freigeben(ziel);
	}

#include "textneu-messung.inc"
