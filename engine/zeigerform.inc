// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - eigene Mauszeiger als Vektorformen (wie ZoomText), Bauplan Neubau Kern 2.5.
// Statt das Windows-Zeigerbild (32-64 px) hochzuziehen (bei 8-16-fach weich/treppig), wird die Form je Ausgabe-Pixel aus Abstandsfunktionen (SDF)
// gerechnet: gestochen scharf bei jeder Vergrößerung, Kantenglättung genau 1 Ausgabe-Pixel breit. Erkennung: das Zeiger-Handle von Windows wird mit den
// geteilten System-Zeigern verglichen (LoadCursor(nullptr, IDC_*)); unbekannte Form -> bisheriges Bild (Weg unverändert).
//
// Die Datei wird an vier Stellen in lupenmaschine.cpp eingebunden (wie textneu*.inc):
//   ZF_TEIL_HLSL      mitten im Shader-Text SHADER, direkt vor psZeiger (Rohtext, wird per Aneinanderhängen von Zeichenketten eingefügt)
//   (ohne Makro)      vor der Klasse Maschine: Schalter, Formtabelle, Erkennung, reine Rechnungen
//   ZF_TEIL_MASCHINE  in der Klasse Maschine: Zustand, Konstanten füllen, Selbsttest, Offline-Probe
//   ZF_TEIL_API       am Ende: C-Schnittstelle (lm_setzeVektorZeiger, lm_zeigerProbe)
//
// Koordinaten der Formen: "Einheiten" = Pixel eines 32er-Windows-Zeigers (wie die Aero-Zeiger bei 100 %), y nach unten, Pixel (i, j) deckt [i, i+1] x [j, j+1].
// Ausgabe-Pixel je Einheit s = Zoom x Zeigergröße x (CursorBaseSize x DPI / 96) / 32 - dieselbe Grundgröße wie der Bildzeiger.
// Hotspot: Punkt H (Einheiten) liegt auf (Maus - Ursprung) x Zoom + Anker x Zoom (Anker 0 = linke obere Ecke des Maus-Quellpixels, 0,5 = seine Mitte).
// Neue Konstanten (ans Ende des Puffers gehängt): zfA = (Form, s, Zeit in s, eingestellte Zeigergröße), zfB = (Hotspot in Ausgabe-Pixeln x/y, H x/y in Einheiten).
// Kein neues Texturregister (die Formen sind reine Rechnung; invertiert liest wie der Bildzeiger t15 zlGrund).

#if defined(ZF_TEIL_HLSL)
R"HLSL(
// ---------- Vektorzeiger (zeigerform.inc) ----------
// Außenkontur von Hand nach den Aero-Zeigern (32 px), Füllkontur = 1 Einheit nach innen versetzt (Gehrung, spitze Ecken). Rand = Außen minus Füllung.
static const float2 ZF_PFEIL_O[8] = { float2(0.000, 0.000), float2(13.000, 13.000), float2(8.000, 13.000), float2(10.600, 18.200), float2(7.320, 19.840), float2(4.430, 14.070), float2(1.500, 17.000), float2(0.000, 17.000) };
static const float2 ZF_PFEIL_I[8] = { float2(1.000, 2.414), float2(10.586, 12.000), float2(6.382, 12.000), float2(9.258, 17.753), float2(7.767, 18.499), float2(4.703, 12.383), float2(1.086, 16.000), float2(1.000, 16.000) };
static const float2 ZF_NS_O[14] = { float2(0.000, -11.500), float2(4.500, -7.000), float2(4.500, -5.500), float2(1.500, -5.500), float2(1.500, 5.500), float2(4.500, 5.500), float2(4.500, 7.000), float2(0.000, 11.500), float2(-4.500, 7.000), float2(-4.500, 5.500), float2(-1.500, 5.500), float2(-1.500, -5.500), float2(-4.500, -5.500), float2(-4.500, -7.000) };
static const float2 ZF_NS_I[14] = { float2(0.000, -10.086), float2(3.500, -6.586), float2(3.500, -6.500), float2(0.500, -6.500), float2(0.500, 6.500), float2(3.500, 6.500), float2(3.500, 6.586), float2(0.000, 10.086), float2(-3.500, 6.586), float2(-3.500, 6.500), float2(-0.500, 6.500), float2(-0.500, -6.500), float2(-3.500, -6.500), float2(-3.500, -6.586) };
static const float2 ZF_STIFT_O[7] = { float2(0.000, 0.000), float2(5.500, 3.200), float2(28.600, 3.200), float2(30.200, 1.600), float2(30.200, -1.600), float2(28.600, -3.200), float2(5.500, -3.200) };
static const float2 ZF_STIFT_I[7] = { float2(1.988, 0.000), float2(5.770, 2.200), float2(28.186, 2.200), float2(29.200, 1.186), float2(29.200, -1.186), float2(28.186, -2.200), float2(5.770, -2.200) };

// Vorzeichenbehafteter Abstand zu einem Polygon (innen negativ), nach I. Quilez.
#define ZF_POLYGON(NAME, V, N) \
float NAME(float2 p) { \
	float d = dot(p - V[0], p - V[0]); float sg = 1.0; \
	[unroll] for (int i = 0; i < N; i++) { \
		const int j = (i + N - 1) % N; \
		const float2 e = V[j] - V[i], w = p - V[i]; \
		const float2 b = w - e * saturate(dot(w, e) / dot(e, e)); \
		d = min(d, dot(b, b)); \
		const bool c1 = p.y >= V[i].y, c2 = p.y < V[j].y, c3 = e.x * w.y > e.y * w.x; \
		if ((c1 && c2 && c3) || (!c1 && !c2 && !c3)) sg = -sg; \
	} \
	return sg * sqrt(d); \
}
ZF_POLYGON(zfPfeilO, ZF_PFEIL_O, 8)
ZF_POLYGON(zfPfeilI, ZF_PFEIL_I, 8)
ZF_POLYGON(zfNsO, ZF_NS_O, 14)
ZF_POLYGON(zfNsI, ZF_NS_I, 14)
ZF_POLYGON(zfStiftO, ZF_STIFT_O, 7)
ZF_POLYGON(zfStiftI, ZF_STIFT_I, 7)

// Deckung eines Ausgabe-Pixels aus dem Abstand d (Einheiten) und der Pixelgröße pw (Einheiten): Übergang genau 1 Ausgabe-Pixel breit.
float zfDeck(float d, float pw) { return saturate(0.5 - d / pw); }
// Schicht darüberlegen (acc.rgb vormultipliziert).
void zfUeber(inout float4 acc, float3 farbe, float a) { acc.rgb = lerp(acc.rgb, farbe, a); acc.a = a + acc.a * (1.0 - a); }
// Form mit Rand: dO Außenkontur, dI Füllung.
void zfForm(inout float4 acc, float dI, float dO, float pw, float3 fuell, float3 rand) {
	zfUeber(acc, rand, zfDeck(dO, pw));
	zfUeber(acc, fuell, zfDeck(dI, pw));
}
float zfKapsel(float2 p, float2 a, float2 b, float r) {
	const float2 pa = p - a, ba = b - a;
	const float h = saturate(dot(pa, ba) / dot(ba, ba));
	return length(pa - ba * h) - r;
}
float zfKasten(float2 p, float2 m, float2 h) {
	const float2 q = abs(p - m) - h;
	return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
}
float zfSmin(float a, float b, float k) {
	const float h = saturate(0.5 + 0.5 * (b - a) / k);
	return lerp(b, a, h) - k * h * (1.0 - h);
}
// Abstand zu einem Kreisbogen (Mitte c, Radius R) von Winkel a0 bis a1 (Bogenmaß, im Uhrzeigersinn, da y nach unten).
float zfBogen(float2 p, float2 c, float R, float a0, float a1) {
	const float2 q = p - c;
	float t = atan2(q.y, q.x) - a0;
	t -= 6.2831853 * floor(t / 6.2831853);
	const float2 e0 = c + R * float2(cos(a0), sin(a0)), e1 = c + R * float2(cos(a1), sin(a1));
	return t <= a1 - a0 ? abs(length(q) - R) : min(length(p - e0), length(p - e1));
}
void zfPfeil(inout float4 acc, float2 u, float pw, float3 f, float3 r) { zfForm(acc, zfPfeilI(u), zfPfeilO(u), pw, f, r); }
// Drehender Ring (Warten): Füllband ri..ra mit Rand, ein Schweif in der Akzentfarbe läuft einmal je Sekunde im Uhrzeigersinn herum.
// Invertiert (eine Farbe je Pixel) wird der Schweif zur wandernden Lücke.
void zfRing(inout float4 acc, float2 u, float2 c, float ri, float ra, float pw, float3 f, float3 r, float3 akzent, float zeit, bool invert) {
	const float2 q = u - c; const float l = length(q);
	const float dI = abs(l - 0.5 * (ri + ra)) - 0.5 * (ra - ri);
	const float delta = frac((frac(zeit) * 6.2831853 - atan2(q.y, q.x)) / 6.2831853);
	const float schweif = saturate(1.0 - delta / 0.7) * saturate(delta * 6.2831853 * max(l, 0.001) / pw);
	const float luecke = invert ? 1.0 - 0.85 * schweif : 1.0;
	zfUeber(acc, r, zfDeck(dI - 1.0, pw) * luecke);
	zfUeber(acc, lerp(f, akzent, schweif), zfDeck(dI, pw) * luecke);
}
// Hand (Verweis): Zeigefinger oben, drei Finger, Handfläche, Daumen links. Die Lücken zwischen den Fingern (1 Einheit) werden vom Rand gefüllt.
float zfHandFuell(float2 u) {
	float d = zfKapsel(u, float2(7.0, 2.5), float2(7.0, 12.0), 1.0);
	d = min(d, zfKapsel(u, float2(10.0, 7.0), float2(10.0, 12.0), 1.0));
	d = min(d, zfKapsel(u, float2(13.0, 7.3), float2(13.0, 12.0), 1.0));
	d = min(d, zfKapsel(u, float2(16.0, 8.3), float2(16.0, 13.0), 1.0));
	float flaeche = zfKasten(u, float2(11.5, 16.5), float2(3.0, 3.0)) - 2.5;
	flaeche = zfSmin(flaeche, zfKapsel(u, float2(2.0, 13.3), float2(7.0, 19.0), 1.25), 2.0);
	return min(d, flaeche);
}
// Fragezeichen der Hilfe: Haken (Bogen), Hals, Punkt - Strich 2 Einheiten breit.
float zfFrageFuell(float2 u) {
	float d = zfBogen(u, float2(17.2, 15.6), 1.8, 3.4907, 7.3304) - 1.0;
	d = min(d, zfKapsel(u, float2(18.1, 17.16), float2(17.0, 18.3), 1.0));
	return min(d, length(u - float2(17.0, 21.0)) - 1.0);
}

float4 zfZeichnen(VsAus e) {
	const float s = max(zfA.y, 1e-4);
	const float2 u = zfB.zw + (e.pos.xy - zfB.xy) / s;
	// Größe eines Ausgabe-Pixels in Einheiten (= 1/s); vor jeder Verzweigung.
	const float pw = max(fwidth(u.x), 1e-4);
	const bool invert = zeigerFuell.a > 1.5;
	const bool eigen = zeigerFuell.a > 0.5 && !invert;
	const float3 f = zeigerFuell.rgb, r = zeigerRandF.rgb;
	// Akzentfarben wie Windows (Warten blau, Nicht erlaubt rot); mit eigenen Zeigerfarben die Randfarbe (wie der Bildzeiger: dunkle Teile -> Rand).
	const float3 blau = eigen ? r : float3(0.0, 0.47, 0.84);
	const float3 rot = eigen ? r : float3(0.86, 0.07, 0.11);
	const int form = int(zfA.x + 0.5);
	float4 acc = float4(0, 0, 0, 0);
	[branch] if (form == 1) {
		zfPfeil(acc, u, pw, f, r);
	} else if (form == 2) {
		// Textstrich (27.12.2026 schmaler): Rand 0,7 und Kern 0,8 Einheiten statt 1 und 1; bei größerem Zeiger (zfA.w) wächst die Höhe voll, die Strichdicke nur mit der
		// Wurzel - sonst verdeckt der Strich ganze Buchstaben. Nie dünner als etwa ein Ausgabe-Pixel. Außenmaße (9 x 17 Einheiten) bleiben.
		const float duenn = 1.0 / sqrt(max(zfA.w, 1.0));
		const float kern = max(0.4 * duenn, min(0.5, 0.5 * pw)), dick = kern + max(0.7 * duenn, min(1.0, pw)), fuss = 8.5 - dick;
		const float dI = min(zfKasten(u, float2(0, 0), float2(kern, fuss)), min(zfKasten(u, float2(0, -fuss), float2(4.5 - dick + kern, kern)), zfKasten(u, float2(0, fuss), float2(4.5 - dick + kern, kern))));
		const float dO = min(zfKasten(u, float2(0, 0), float2(dick, 8.5)), min(zfKasten(u, float2(0, -fuss), float2(4.5, dick)), zfKasten(u, float2(0, fuss), float2(4.5, dick))));
		zfForm(acc, dI, dO, pw, f, r);
	} else if (form == 3) {
		const float d = zfHandFuell(u);
		zfForm(acc, d, d - 1.0, pw, f, r);
	} else if (form == 4) {
		zfRing(acc, u, float2(0, 0), 5.5, 10.0, pw, f, r, blau, zfA.z, invert);
	} else if (form == 5) {
		zfRing(acc, u, float2(14.5, 0.5), 3.8, 6.3, pw, f, r, blau, zfA.z, invert);
		zfPfeil(acc, u, pw, f, r);
	} else if (form >= 6 && form <= 9) {
		float2 q = u;
		if (form == 7) q = u.yx;
		else if (form == 8) q = float2(dot(u, float2(0.70710678, -0.70710678)), dot(u, float2(0.70710678, 0.70710678)));
		else if (form == 9) q = float2(dot(u, float2(0.70710678, 0.70710678)), dot(u, float2(0.70710678, -0.70710678)));
		zfForm(acc, zfNsI(q), zfNsO(q), pw, f, r);
	} else if (form == 10) {
		zfForm(acc, min(zfNsI(u), zfNsI(u.yx)), min(zfNsO(u), zfNsO(u.yx)), pw, f, r);
	} else if (form == 11) {
		const float dI = min(zfKasten(u, float2(0, 0), float2(0.5, 12.0)), zfKasten(u, float2(0, 0), float2(12.0, 0.5)));
		const float dO = min(zfKasten(u, float2(0, 0), float2(1.5, 13.0)), zfKasten(u, float2(0, 0), float2(13.0, 1.5)));
		zfForm(acc, dI, dO, pw, f, r);
	} else if (form == 12) {
		const float l = length(u);
		zfUeber(acc, r, zfDeck(l - 8.5, pw));
		zfUeber(acc, rot, zfDeck(l - 7.5, pw));
		zfUeber(acc, f, zfDeck(l - 4.7, pw));
		zfUeber(acc, rot, zfDeck(max(abs(dot(u, float2(0.70710678, -0.70710678))) - 1.4, l - 5.5), pw));
	} else if (form == 13) {
		zfPfeil(acc, u, pw, f, r);
		const float d = zfFrageFuell(u);
		zfForm(acc, d, d - 1.0, pw, f, r);
	} else if (form == 14) {
		const float2 q = float2(dot(u, float2(0.70710678, 0.70710678)), dot(u, float2(0.70710678, -0.70710678)));
		const float dI = zfStiftI(q);
		zfForm(acc, dI, zfStiftO(q), pw, f, r);
		zfUeber(acc, r, min(zfDeck(abs(q.x - 25.0) - 0.5, pw), zfDeck(dI, pw)));
	}
	if (acc.a <= 0.0) discard;
	float3 farbe = acc.rgb / acc.a;
	[branch] if (invert) {
		// wie der Bildzeiger: einfarbig, Weiß über dunklem und Schwarz über hellem Grund (t15 = Kopie der Ausgabe)
		const float g = dot(zlGrund.Load(int3(int2(e.pos.xy), 0)).rgb, float3(0.2126, 0.7152, 0.0722));
		farbe = g < 0.5 ? float3(1, 1, 1) : float3(0, 0, 0);
	}
	return float4(farbe, acc.a);
}
)HLSL"

#elif defined(ZF_TEIL_MASCHINE)
public:
	// ---------- Vektorzeiger: Zustand und Haken (Teil der Klasse Maschine) ----------
	int mZfForm = 0;            // Vektorform des zuletzt gelesenen Zeiger-Handles (ZF_*), 0 = Bildzeiger
	int mZfSoll = 32;           // Zeigergröße in Bildschirm-Pixeln (CursorBaseSize x DPI / 96), wie zeigerAusHandle
	float mZfTestGroesse = 1.0f;   // nur Tests: eingestellte Zeigergröße
	double mZfTestZeit = -1.0;  // nur Tests: feste Zeit (s) für die drehenden Formen, < 0 = echte Uhr

	// Haken in zeigerAusHandle: welches System-Zeiger-Handle ist es?
	float mZfDx = 0.0f, mZfDy = 0.0f;   // Versatz des Hotspots der Vektorform (Einheiten) bei der eigenen Hand eines Programms
	int mZfEigeneHand = 1;              // eigene Hand-Zeiger von Programmen als Vektor erkennen (Test-Schalter)
	void zfHandleMerken(HCURSOR hc) {
		mZfForm = hc ? zfFormAusHandle(hc) : 0; mZfSoll = zfZeigerSoll(mBsDpi); mZfDx = mZfDy = 0.0f;
		float ddx = 0, ddy = 0;
		if (hc && mZfForm == 0 && mZfEigeneHand && zfEigeneHand(hc, mZfSoll, ddx, ddy)) { mZfForm = ZF_HAND; mZfDx = ddx; mZfDy = ddy; }
	}
	bool zfAktiv() const { return mZfForm != 0 && gVektorZeiger.load() != 0; }
	// Drehende Formen (Warten): die Zeichenschleife zeichnet dann etwa 30-mal je Sekunde neu, auch ohne neues Erfassungsbild
	bool zfDreht() const { return zfAktiv() && (mZfForm == ZF_WARTEN || mZfForm == ZF_PFEIL_WARTEN); }

	// Haken in rendern (nach dem Zeigerrechteck des Bildes): Rechteck und Konstanten der Vektorform. Ohne Form bleibt alles wie beim Bildzeiger.
	void zfKonstanten(Konstanten& k, POINT maus, float ox, float oy, float z, float massstab) {
		k.zfForm = 0;
		if (!zfAktiv()) return;
		const ZfFormInfo* f0 = zfInfo(mZfForm);
		ZfFormInfo fv{}; if (f0) { fv = *f0; fv.hx += mZfDx; fv.hy += mZfDy; }
		const ZfFormInfo* f = f0 ? &fv : nullptr;
		const float s = massstab * float(mZfSoll) / 32.0f;
		if (!f || !(s > 0.0f)) return;
		const ZfLage l = zfLage(*f, (maus.x + mMausDx - ox) * z, (maus.y + mMausDy - oy) * z, z, s);
		k.zx = l.x; k.zy = l.y; k.zb = l.b; k.zh = l.h;
		k.zfForm = float(mZfForm); k.zfMass = s; k.zfPad1 = massstab / std::max(z, 0.01f);   // eingestellte Zeigergröße (Textstrich)
		k.zfZeit = float(mZfTestZeit >= 0.0 ? mZfTestZeit : std::fmod(double(GetTickCount64()) / 1000.0, 3600.0));
		k.zfHotX = l.hotX; k.zfHotY = l.hotY; k.zfHx = f->hx; k.zfHy = f->hy;
	}

	// ---------- Offline: Zeichnen ohne Bildschirm (WARP, Testbild, Ziel im Speicher) ----------
	struct ZfUmgebung { ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr; };
	HRESULT zfAufbau(ZfUmgebung& u, const std::vector<uint32_t>& quelle, int qB, int qH, int maxB, int maxH) {
		mBreite = qB; mHoehe = qH; mAusB = maxB; mAusH = maxH; mBildschirm = RECT{ 0, 0, 0, 0 }; mTestSynchron = true;
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr) && FAILED(hr = shaderAufbauen())) fprintf(stderr, "%s\n", mShaderFehler.c_str());
		if (SUCCEEDED(hr)) hr = quelleAnlegen(quelle.data());
		D3D11_TEXTURE2D_DESC td{}; td.Width = maxB; td.Height = maxH; td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &u.ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(u.ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &u.lager);
		return hr;
	}
	void zfAbbau(ZfUmgebung& u) { freigeben(u.lager); freigeben(u.ziel); abbauen(); }
	// Zeichnet ein Bild b x h (links oben im Ziel) und liest es zurück (BGRA).
	std::vector<uint32_t> zfZeichne(ZfUmgebung& u, float ox, float oy, float z, POINT maus, int b, int h) {
		mAusB = b; mAusH = h;
		rendern(ox, oy, z, maus, 0, 0, mZfTestGroesse, true);
		mKontext->CopyResource(u.lager, u.ziel);
		std::vector<uint32_t> bild(size_t(b) * h, 0);
		D3D11_MAPPED_SUBRESOURCE ms;
		if (SUCCEEDED(mKontext->Map(u.lager, 0, D3D11_MAP_READ, 0, &ms))) {
			for (int y = 0; y < h; y++) memcpy(&bild[size_t(y) * b], (const uint8_t*)ms.pData + size_t(y) * ms.RowPitch, size_t(b) * 4);
			mKontext->Unmap(u.lager, 0);
		}
		return bild;
	}
	// Form setzen wie im Betrieb: zeigerAusHandle (liest auch das Bild für den alten Weg). Größe der Vektorform = wirksame Größe des Bildes (gleicher Maßstab).
	bool zfFormSetzen(int form) {
		const ZfFormInfo* f = zfInfo(form);
		if (!f) return false;
		const bool ok = zeigerAusHandle(LoadCursorW(nullptr, MAKEINTRESOURCEW(f->idc)));
		mZfSoll = std::max(16, int(float(mZeigerB) * mZeigerHandleSkala + 0.5f));
		return ok && mZfForm == form;
	}

	// ---------- Selbsttest (unsichtbar, WARP) ----------
	void zfPruefung(const std::wstring& ordner, const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		auto txt = [](double v, int n = 2) { char b[32]; snprintf(b, sizeof b, "%.*f", n, v); return std::string(b); };
		const int altVz = gVektorZeiger.load(); const uint32_t altF = gZeigerFuellung.load(), altR = gZeigerRand.load();
		// 1. Erkennung der System-Zeiger (reine Funktion, ohne Grafik)
		{
			int treffer = 0, n = 0; std::string fehlt;
			for (const ZfFormInfo& f : ZF_FORMEN) {
				HCURSOR h = LoadCursorW(nullptr, MAKEINTRESOURCEW(f.idc));
				if (!h) continue;
				n++; if (zfFormAusHandle(h) == f.form) treffer++; else fehlt += std::string(" ") + f.name;
			}
			pruefe(n >= 13 && treffer == n, "Vektorzeiger: " + std::to_string(treffer) + " von " + std::to_string(n) + " System-Zeigern (LoadCursor) erkannt" + fehlt);
			const BYTE und[128] = { 0 }, xodr[128] = { 0 };
			HCURSOR eigen = CreateCursor(GetModuleHandleW(nullptr), 0, 0, 32, 32, und, xodr);
			HCURSOR hoch = LoadCursorW(nullptr, MAKEINTRESOURCEW(32516));   // IDC_UPARROW: keine Vektorform
			pruefe(eigen && zfFormAusHandle(eigen) == 0 && zfFormAusHandle(hoch) == 0 && zfFormAusHandle(nullptr) == 0,
				"Gegenprobe Vektorzeiger: eigener Zeiger (CreateCursor) und IDC_UPARROW haben keine Vektorform (bleiben beim Bild)");
			if (eigen) DestroyCursor(eigen);
		}
		// Testbild: links weiß, Mitte schwarz, rechts geteilt (links schwarz, rechts weiß ab Spalte 2W + W/2)
		const int W = 400, QB = 3 * W, QH = 200, ZM = 720;   // Grundflächen breiter als die Ansicht bei 4-fach (180 Quellpixel)
		std::vector<uint32_t> quelle(size_t(QB) * QH);
		for (int y = 0; y < QH; y++) for (int x = 0; x < QB; x++) quelle[size_t(y) * QB + x] = (x < W || x >= 2 * W + W / 2) ? 0xFFFFFFFFu : 0xFF000000u;
		ZfUmgebung um;
		HRESULT hr = zfAufbau(um, quelle, QB, QH, ZM, ZM);
		pruefe(SUCCEEDED(hr), "Vektorzeiger: Aufbau (WARP, Shader mit zeigerform.inc übersetzt)");
		if (FAILED(hr)) { zfAbbau(um); return; }
		mZfTestZeit = 0.15;
		auto G = [](uint32_t p) { return int((p >> 8) & 0xFF); };
		auto R = [](uint32_t p) { return int((p >> 16) & 0xFF); };
		auto B = [](uint32_t p) { return int(p & 0xFF); };
		// Zeichnet die Form so, dass ihr Hotspot bei (hx, hy) im Bild liegt (Maus ganzzahlig, Ursprung passend gebrochen). grund 0 weiß, 1 schwarz, 2 geteilt (Teilung bei Spalte teil des Bildes)
		struct Bild { std::vector<uint32_t> px; float hotX = 0, hotY = 0, s = 0; ZfLage l{}; };
		auto zeichne = [&](int form, float z, int grund, float zielHx, float zielHy, float teil = -1) {
			Bild b; const ZfFormInfo* f = zfInfo(form);
			b.s = z * float(mZfSoll) / 32.0f;
			POINT m{ grund == 0 ? W / 2 : grund == 1 ? W + W / 2 : 2 * W + W / 2, QH / 2 };
			float ox = float(m.x) - (zielHx - f->ax * z) / z, oy = float(m.y) - (zielHy - f->ay * z) / z;
			if (grund == 2 && teil >= 0) { ox = float(2 * W + W / 2) - teil / z; m.x = int(std::floor(ox + (zielHx - f->ax * z) / z + 0.5f)); }
			b.px = zfZeichne(um, ox, oy, z, m, ZM, ZM);
			b.hotX = (m.x - ox) * z + f->ax * z; b.hotY = (m.y - oy) * z + f->ay * z;
			b.l = zfLage(*f, (m.x - ox) * z, (m.y - oy) * z, z, b.s);
			return b;
		};
		auto px = [&](const Bild& b, float ux, float uy, int form) {   // Pixel an der Stelle (ux, uy) in Einheiten
			const ZfFormInfo* f = zfInfo(form);
			const int x = int(std::floor(b.hotX + (ux - f->hx) * b.s)), y = int(std::floor(b.hotY + (uy - f->hy) * b.s));
			return (x >= 0 && y >= 0 && x < ZM && y < ZM) ? b.px[size_t(y) * ZM + x] : 0u;
		};
		// Übergangsbreite: Pixel mit Teil-Deckung je Kantenlänge (Kantenlänge = Summe |Gradient| der Deckung, Ko-Flächen-Formel). Form ganz weiß auf Schwarz.
		auto kantenBreite = [&](const std::vector<uint32_t>& b) {
			double teil = 0, laenge = 0;
			for (int y = 0; y + 1 < ZM; y++) for (int x = 0; x + 1 < ZM; x++) {
				const double c = G(b[size_t(y) * ZM + x]) / 255.0, cx = G(b[size_t(y) * ZM + x + 1]) / 255.0, cy = G(b[size_t(y + 1) * ZM + x]) / 255.0;
				if (c > 0.03 && c < 0.97) teil++;
				laenge += std::sqrt((cx - c) * (cx - c) + (cy - c) * (cy - c));
			}
			return laenge > 0 ? teil / laenge : 0.0;
		};
		// Treppen: Lage der 0,5-Linie auf der langen Pfeil-Diagonale (außen x = y) Zeile für Zeile; Abweichung von einer Geraden (Pixel, quadratisches Mittel)
		auto treppe = [&](const Bild& b) {
			std::vector<double> ys, xs;
			for (int y = int(b.hotY + 3 * b.s); y < int(b.hotY + 10 * b.s); y++) {
				const double uy = (y + 0.5 - b.hotY) / b.s;
				const int x0 = std::max(0, int(b.hotX + (uy - 3) * b.s)), x1 = std::min(ZM - 1, int(b.hotX + (uy + 3) * b.s));
				for (int x = x1; x > x0; x--) {
					const double c0 = G(b.px[size_t(y) * ZM + x - 1]) / 255.0, c1 = G(b.px[size_t(y) * ZM + x]) / 255.0;
					if (c0 >= 0.5 && c1 < 0.5) { ys.push_back(y + 0.5); xs.push_back(x - 1 + 0.5 + (c0 - 0.5) / std::max(1e-6, c0 - c1)); break; }
				}
			}
			const size_t n = ys.size(); if (n < 8) return 99.0;
			double my = 0, mx = 0; for (size_t i = 0; i < n; i++) { my += ys[i]; mx += xs[i]; } my /= n; mx /= n;
			double sxy = 0, syy = 0; for (size_t i = 0; i < n; i++) { sxy += (ys[i] - my) * (xs[i] - mx); syy += (ys[i] - my) * (ys[i] - my); }
			const double a = syy > 0 ? sxy / syy : 0; double q = 0;
			for (size_t i = 0; i < n; i++) { const double r = xs[i] - (mx + a * (ys[i] - my)); q += r * r; }
			return std::sqrt(q / n);
		};

		// 2. Jede Form: erkannt, gezeichnet, nicht abgeschnitten (Rand des Zeigerrechtecks frei), symmetrische Formen genau um den Hotspot
		{
			int gezeichnet = 0, frei = 0, mittig = 0, nMitte = 0, n = 0; std::string schlecht;
			for (const ZfFormInfo& f : ZF_FORMEN) {
				if (!LoadCursorW(nullptr, MAKEINTRESOURCEW(f.idc))) continue;
				n++;
				const bool gesetzt = zfFormSetzen(f.form);
				mZfSoll = 32;
				for (float z : { 4.0f, 16.0f }) {
					const Bild b = zeichne(f.form, z, 0, ZM / 2.0f, ZM / 2.0f);
					int minX = ZM, maxX = -1, minY = ZM, maxY = -1, anzahl = 0;
					for (int y = 0; y < ZM; y++) for (int x = 0; x < ZM; x++) if (G(b.px[size_t(y) * ZM + x]) < 250 || B(b.px[size_t(y) * ZM + x]) < 250) { anzahl++; minX = std::min(minX, x); maxX = std::max(maxX, x); minY = std::min(minY, y); maxY = std::max(maxY, y); }
					if (gesetzt && anzahl > int(20 * z * z)) gezeichnet++; else schlecht += std::string(" ") + f.name + "(leer)";
					// Rand des Zeigerrechtecks (1 Pixel nach innen) ist frei: die Form passt in ihr Rechteck
					bool randFrei = true;
					const int rx0 = int(std::ceil(b.l.x)) + 1, ry0 = int(std::ceil(b.l.y)) + 1, rx1 = int(std::floor(b.l.x + b.l.b)) - 2, ry1 = int(std::floor(b.l.y + b.l.h)) - 2;
					for (int x = rx0; x <= rx1; x++) for (int y : { ry0, ry1 }) if (x >= 0 && y >= 0 && x < ZM && y < ZM && G(b.px[size_t(y) * ZM + x]) < 250) randFrei = false;
					for (int y = ry0; y <= ry1; y++) for (int x : { rx0, rx1 }) if (x >= 0 && y >= 0 && x < ZM && y < ZM && G(b.px[size_t(y) * ZM + x]) < 250) randFrei = false;
					if (randFrei) frei++; else schlecht += std::string(" ") + f.name + "(abgeschnitten)";
					if (f.mitte) {
						nMitte++;
						const double cx = (minX + maxX + 1) / 2.0, cy = (minY + maxY + 1) / 2.0;
						if (std::fabs(cx - b.hotX) <= 1.0 && std::fabs(cy - b.hotY) <= 1.0) mittig++; else schlecht += std::string(" ") + f.name + "(Mitte " + txt(cx - b.hotX) + "/" + txt(cy - b.hotY) + ")";
					}
				}
			}
			pruefe(gezeichnet == 2 * n && frei == 2 * n, "Vektorzeiger: alle " + std::to_string(n) + " Formen bei 4- und 16-fach gezeichnet und passen in ihr Zeigerrechteck" + schlecht);
			pruefe(nMitte > 0 && mittig == nMitte, "Vektorzeiger: symmetrische Formen liegen auf 1 Pixel genau um den Hotspot (Mitte des Maus-Quellpixels), " + std::to_string(mittig) + " von " + std::to_string(nMitte));
		}
		mZfSoll = 32;
		// 2b. Textstrich schmal (27.12.2026): Dicke des Strichs in der Mitte, 8-fach bei 150 %, Zeigergröße 1 und 4; Rand und Kern auf Weiß und Schwarz sichtbar
		{
			const bool gesetzt = zfFormSetzen(ZF_TEXT); const int sollAlt = mZfSoll; mZfSoll = 48;
			auto strich = [&](float gr, int grund, int& schwarz, int& weiss) {   // Pixel des Strichs in einer Zeile neben der Mitte
				mZfTestGroesse = gr; const Bild b = zeichne(ZF_TEXT, 8.0f, grund, ZM / 2.0f, ZM / 2.0f); mZfTestGroesse = 1.0f;
				const int y = ZM / 2 + 20; int von = ZM, bis = -1; schwarz = weiss = 0;
				const bool heller = grund == 0;
				for (int x = 0; x < ZM; x++) { const int g = G(b.px[size_t(y) * ZM + x]); if (heller ? g < 128 : g >= 128) { von = std::min(von, x); bis = std::max(bis, x); } }
				for (int x = von; x <= bis; x++) { const int g = G(b.px[size_t(y) * ZM + x]); if (g < 60) schwarz++; else if (g > 195) weiss++; }
				return bis - von + 1;
			};
			int s1, w1, s4, w4, sd, wd;
			const int b1 = strich(1.0f, 0, s1, w1), b4 = strich(4.0f, 0, s4, w4), bd = strich(1.0f, 1, sd, wd);
			pruefe(gesetzt && b1 >= 20 && b1 <= 29 && s1 >= 12 && w1 >= 6, "Textstrich 8-fach bei 150 %: " + std::to_string(b1) + " Pixel breit (vorher 36), davon Rand " + std::to_string(s1) + ", Kern " + std::to_string(w1));
			pruefe(b4 >= 44 && b4 <= 58, "Textstrich bei 4-facher Zeigergröße: " + std::to_string(b4) + " Pixel breit (vorher 144), also doppelt statt vierfach");
			pruefe(bd >= 6 && wd >= 6, "Textstrich auf schwarzem Grund: heller Kern " + std::to_string(wd) + " Pixel sichtbar");
			mZfSoll = sollAlt;
		}
		// 3. Hotspot des Pfeils pixelgenau: Spitze in der linken oberen Ecke des Maus-Quellpixels; Gegenprobe: Maus 1 Quellpixel weiter = genau z Pixel weiter
		{
			zfFormSetzen(ZF_PFEIL); mZfSoll = 32;
			bool ok = true, schritt = true; std::string w;
			for (float z : { 4.0f, 8.0f, 16.0f }) {
				const float hx = 100.0f, hy = 100.0f;
				const Bild b = zeichne(ZF_PFEIL, z, 0, hx, hy);
				const int x = int(b.hotX), y = int(b.hotY);
				const int unter = G(b.px[size_t(y + 1) * ZM + x]), links = G(b.px[size_t(y + 1) * ZM + x - 1]), oben = G(b.px[size_t(y - 1) * ZM + x]);
				if (!(unter < 110 && links > 250 && oben > 250 && std::fabs(b.hotX - hx) < 0.01f)) { ok = false; w += " z" + txt(z, 0) + ":" + std::to_string(unter) + "/" + std::to_string(links) + "/" + std::to_string(oben); }
				const Bild c = zeichne(ZF_PFEIL, z, 0, hx + z, hy);
				int v = 0, gleich = 0;
				for (int yy = 0; yy < ZM; yy++) for (int xx = 0; xx + int(z) < ZM; xx++) { v++; gleich += b.px[size_t(yy) * ZM + xx] == c.px[size_t(yy) * ZM + xx + int(z)]; }
				if (gleich < v - ZM * int(z)) schritt = false;
			}
			pruefe(ok, "Vektorzeiger: Pfeilspitze pixelgenau am Hotspot (unter der Spitze dunkel, links/oberhalb Grund) bei 4/8/16-fach" + w);
			pruefe(schritt, "Gegenprobe Hotspot: Maus 1 Quellpixel weiter verschiebt den Pfeil um genau z Ausgabe-Pixel (sonst pixelgleich)");
		}
		// 4. Kantenbreite <= 1,5 Pixel (Form ganz weiß auf Schwarz) und keine Treppen; Gegenprobe alter Bildweg (gleiche Größe): breiter Übergang, Treppen
		{
			lm_setzeZeigerFarbe(0xFFFFFF, 0xFFFFFF);
			double maxBreite = 0, minBreite = 99; std::string w;
			for (const ZfFormInfo& f : ZF_FORMEN) {
				if (!LoadCursorW(nullptr, MAKEINTRESOURCEW(f.idc))) continue;
				zfFormSetzen(f.form); mZfSoll = 32;
				const Bild b = zeichne(f.form, 16.0f, 1, ZM / 2.0f, ZM / 2.0f);
				const double kb = kantenBreite(b.px);
				maxBreite = std::max(maxBreite, kb);
				if (f.form == ZF_PFEIL || f.form == ZF_HAND || f.form == ZF_WARTEN || f.form == ZF_NEIN) minBreite = std::min(minBreite, kb);
				w += std::string(" ") + f.name + "=" + txt(kb);
			}
			pruefe(maxBreite <= 1.5 && minBreite >= 0.4, "Vektorzeiger 16-fach: Übergang höchstens 1,5 Pixel breit (schräge/runde Formen mindestens 0,4 = geglättet, nicht treppig):" + w);
			zfFormSetzen(ZF_PFEIL);
			const int bildSoll = mZfSoll;   // wirksame Größe des Windows-Pfeilbildes
			const float z = 16.0f * 32.0f / float(bildSoll);   // 16 Ausgabe-Pixel je Einheit, wie die Vektorform mit 32
			const Bild v = zeichne(ZF_PFEIL, z, 1, 60, 60);
			gVektorZeiger = 0;
			const Bild a = zeichne(ZF_PFEIL, z, 1, 60, 60);
			gVektorZeiger = altVz ? altVz : 1;
			const double kv = kantenBreite(v.px), ka = kantenBreite(a.px), tv = treppe(v), ta = treppe(a);
			pruefe(tv < 0.25, "Vektorzeiger: Pfeil-Diagonale bei 16 Pixel je Einheit ist gerade (Abweichung der Kante " + txt(tv, 3) + " Pixel, Übergang " + txt(kv) + " Pixel)");
			// alter Weg: das hochgezogene Bild ist sehr weich (Übergang über viele Pixel) und die Kante wellt sich mit den Pixelstufen des Bildes
			pruefe(ka > 3.0 * std::max(1.0, kv) && ta > tv + 0.2, "Gegenprobe alter Bildweg (Windows-Pfeil " + std::to_string(bildSoll) + " px, gleiche Größe): weich und gewellt (Übergang " + txt(ka) + " Pixel, Abweichung der Kante " + txt(ta) + " Pixel)");
			lm_setzeZeigerFarbe(altF, altR);
		}
		// 5. Farben wirken wie beim Bildzeiger: Standard (weiß/schwarz), eigene Farben (Füllung/Rand), invertiert (je Pixel gegen den Grund); Vergleich mit dem alten Bildweg
		{
			zfFormSetzen(ZF_PFEIL);
			const int bildSoll = mZfSoll; const float z = 16.0f * 32.0f / float(bildSoll);
			auto stellen = [&](int grund, float teil) {   // Füllung (3, 8) und (1.5, 8) / (5, 9), Rand (0.5, 8): Vektor und Bild
				std::vector<uint32_t> w;
				for (int vz : { 1, 0 }) {
					gVektorZeiger = vz;
					const Bild b = zeichne(ZF_PFEIL, z, grund, 60, 60, teil);
					w.push_back(px(b, 3.5f, 8.5f, ZF_PFEIL)); w.push_back(px(b, 0.25f, 8.5f, ZF_PFEIL)); w.push_back(px(b, 1.5f, 8.5f, ZF_PFEIL)); w.push_back(px(b, 5.5f, 9.5f, ZF_PFEIL));
				}
				gVektorZeiger = altVz ? altVz : 1;
				return w;
			};
			// Vergleich mit dem Bild: Füllung tief innen pixelgenau; der Rand des Bildes ist nur 1 Bildpixel breit und wird weich abgetastet (Mischung mit den Nachbarn) - daher großzügig
			auto nah = [&](uint32_t a, uint32_t b) { return std::abs(R(a) - R(b)) <= 64 && std::abs(G(a) - G(b)) <= 64 && std::abs(B(a) - B(b)) <= 64; };
			lm_setzeZeigerFarbe(0xFFFFFFFFu, 0xFFFFFFFFu);
			const auto sw = stellen(0, -1), ss = stellen(1, -1);
			pruefe(G(sw[0]) >= 250 && G(sw[1]) <= 5 && G(ss[0]) >= 250 && G(ss[1]) <= 5 && nah(sw[0], sw[4]) && nah(sw[1], sw[5]),
				"Vektorzeiger Standardfarben: Füllung weiß, Rand schwarz auf weißem und schwarzem Grund, wie der Bildzeiger (" + std::to_string(G(sw[0])) + "/" + std::to_string(G(sw[1])) + ", Bild " + std::to_string(G(sw[4])) + "/" + std::to_string(G(sw[5])) + ")");
			lm_setzeZeigerFarbe(0xFFFF00, 0x0000FF);
			const auto se = stellen(0, -1);
			pruefe(R(se[0]) >= 250 && G(se[0]) >= 250 && B(se[0]) <= 5 && B(se[1]) >= 250 && R(se[1]) <= 5 && nah(se[0], se[4]) && nah(se[1], se[5]),
				"Vektorzeiger eigene Farben: Füllung gelb, Rand blau - wie der Bildzeiger");
			lm_setzeZeigerFarbe(ZEIGER_INVERTIERT, 0xFFFFFFFFu);
			const float teil = 60.0f + 2.5f * 16.0f;   // Teilung bei Einheit x = 2,5: links schwarzer, rechts weißer Grund
			const auto si = stellen(2, teil);
			pruefe(G(si[2]) >= 250 && G(si[3]) <= 5 && nah(si[2], si[6]) && nah(si[3], si[7]),
				"Vektorzeiger invertiert: über schwarzem Grund weiß, über weißem schwarz - wie der Bildzeiger (" + std::to_string(G(si[2])) + "/" + std::to_string(G(si[3])) + ", Bild " + std::to_string(G(si[6])) + "/" + std::to_string(G(si[7])) + ")");
			lm_setzeZeigerFarbe(altF, altR);
		}
		// 6. Schalter und unbekannte Form: Vektorzeiger aus bzw. eigener Zeiger = Bildweg pixelgleich; Warten dreht (Periode 1 s)
		{
			zfFormSetzen(ZF_HAND); mZfSoll = 32;
			const Bild an = zeichne(ZF_HAND, 8.0f, 0, 200, 200);
			lm_setzeVektorZeiger(0);
			const Bild aus = zeichne(ZF_HAND, 8.0f, 0, 200, 200);
			const int formAlt = mZfForm; mZfForm = 0; lm_setzeVektorZeiger(1);
			const Bild ohne = zeichne(ZF_HAND, 8.0f, 0, 200, 200);
			mZfForm = formAlt;
			size_t dAus = 0, dAn = 0; for (size_t i = 0; i < aus.px.size(); i++) { dAus += aus.px[i] != ohne.px[i]; dAn += an.px[i] != ohne.px[i]; }
			pruefe(dAus == 0 && dAn > 500, "Vektorzeiger: lm_setzeVektorZeiger(0) zeichnet pixelgleich den alten Bildweg (" + std::to_string(dAus) + " Pixel anders), an ist es die Vektorform (" + std::to_string(dAn) + " Pixel anders)");
			const BYTE und[128] = { 0 }, xodr[128] = { 0 };
			HCURSOR eigen = CreateCursor(GetModuleHandleW(nullptr), 0, 0, 32, 32, und, xodr);
			const bool gelesen = eigen && zeigerAusHandle(eigen);
			pruefe(gelesen && mZfForm == 0, "Vektorzeiger: unbekannter Zeiger (CreateCursor) wird als Bild gezeichnet (keine Vektorform)");
			if (eigen) DestroyCursor(eigen);
			zfFormSetzen(ZF_WARTEN); mZfSoll = 32;
			mZfTestZeit = 0.10; const Bild w0 = zeichne(ZF_WARTEN, 8.0f, 0, 200, 200);
			mZfTestZeit = 0.35; const Bild w1 = zeichne(ZF_WARTEN, 8.0f, 0, 200, 200);
			mZfTestZeit = 1.10; const Bild w2 = zeichne(ZF_WARTEN, 8.0f, 0, 200, 200);
			size_t d01 = 0, d02 = 0; for (size_t i = 0; i < w0.px.size(); i++) { d01 += w0.px[i] != w1.px[i]; d02 += std::abs(G(w0.px[i]) - G(w2.px[i])) > 2; }
			pruefe(d01 > 1000 && d02 < 50, "Vektorzeiger Warten: der Ring dreht (" + std::to_string(d01) + " Pixel anders nach 0,25 s), nach 1 s wieder gleich (" + std::to_string(d02) + ")");
			mZfTestZeit = 0.15;
		}
		// 7. Eigene Hand eines Programms (WinForms Cursors.Hand: einfarbig 32x32, Hotspot (5,0), Original aus dem echten WinForms gelesen) wird als Vektor-Hand gezeichnet
		{
			static const char* const HAND_WF[22] = {
				".....##.........................", "....#oo#........................", "....#oo#........................", "....#oo#........................", "....#oo#........................",
				"....#oo###......................", "....#oo#oo###...................", "....#oo#oo#oo##.................", "....#oo#oo#oo#o#................", "###.#oo#oo#oo#oo#...............",
				"#oo##oooooooo#oo#...............", "#ooo#ooooooooooo#...............", ".#oo#ooooooooooo#...............", "..#o#ooooooooooo#...............", "..#ooooooooooooo#...............",
				"...#oooooooooooo#...............", "...#ooooooooooo#................", "....#oooooooooo#................", "....#oooooooooo#................", ".....#oooooooo#.................",
				".....#oooooooo#.................", ".....##########................." };
			auto einfarbig = [&](const char* const* zeilen, int anzahl, int dx, int hotX, int hotY) {   // '#' schwarz, 'o' weiß, '.' durchsichtig; um dx nach rechts verschoben
				BYTE und[128], xodr[128]; memset(und, 0xFF, sizeof und); memset(xodr, 0, sizeof xodr);
				for (int y = 0; y < anzahl; y++) for (int x = 0; x < 32; x++) {
					const int qx = x - dx; const char c = (qx >= 0 && qx < 32) ? zeilen[y][qx] : '.';
					if (c == '#' || c == 'o') { und[y * 4 + x / 8] &= BYTE(~(0x80 >> (x % 8))); if (c == 'o') xodr[y * 4 + x / 8] |= BYTE(0x80 >> (x % 8)); }
				}
				return CreateCursor(GetModuleHandleW(nullptr), hotX, hotY, 32, 32, und, xodr);
			};
			mZfSoll = 32;
			HCURSOR wf = einfarbig(HAND_WF, 22, 0, 5, 0);
			const bool erkannt = wf && zeigerAusHandle(wf) && mZfForm == ZF_HAND;
			const float dxW = mZfDx, dyW = mZfDy;
			float iouW = 0, tmpX = 0, tmpY = 0; if (wf) zfEigeneHand(wf, 32, tmpX, tmpY, &iouW);
			pruefe(erkannt && std::fabs(dxW + 1.0f) < 0.01f && std::fabs(dyW) < 0.01f,
				"Vektorzeiger: eigene Hand eines Programms (WinForms, Hotspot 5/0) wird als Vektor-Hand erkannt, Hotspot-Versatz " + txt(dxW) + "/" + txt(dyW) + " Einheiten (erwartet -1/0), Umriss-Überdeckung " + txt(iouW, 3) + " (Schwelle " + txt(ZF_HAND_IOU, 2) + ")");
			// dieselbe Hand 2 Pixel weiter rechts gezeichnet, Hotspot unverändert: Bildversatz wird mit erkannt
			HCURSOR wf2 = einfarbig(HAND_WF, 22, 2, 5, 0);
			const bool erkannt2 = wf2 && zeigerAusHandle(wf2) && mZfForm == ZF_HAND;
			pruefe(erkannt2 && std::fabs(mZfDx - (-3.0f)) < 0.01f, "Vektorzeiger: um 2 Pixel verschobene Hand wird mit Versatz erkannt (" + txt(mZfDx) + " statt -3)");
			// Gegenproben: andere Formen sind keine Hand
			static const char* const BALKEN[22] = { "................................", "..#############.................", "..#ooooooooooo#.................", "..#############.................", "................................", "................",
				"................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................", "................" };
			static const char* const PFEIL[22] = { "#...............", "##..............", "#o#.............", "#oo#............", "#ooo#...........", "#oooo#..........", "#ooooo#.........", "#oooooo#........", "#ooooooo#.......", "#oooooooo#......",
				"#ooooo####......", "#oo#oo#.........", "#o#.#oo#........", "##..#oo#........", "#....#oo#.......", ".....#oo#.......", "......##........", "................", "................", "................", "................", "................" };
			HCURSOR bal = einfarbig(BALKEN, 22, 0, 2, 1), pfl = einfarbig(PFEIL, 22, 0, 0, 0);
			const bool balHand = zeigerAusHandle(bal) && mZfForm != 0;
			const bool pflHand = zeigerAusHandle(pfl) && mZfForm != 0;
			HCURSOR hoch = LoadCursorW(nullptr, MAKEINTRESOURCEW(32516));
			const bool hochHand = zeigerAusHandle(hoch) && mZfForm != 0;
			float iouB = 0, iouP = 0, iouH = 0; zfEigeneHand(bal, 32, tmpX, tmpY, &iouB); zfEigeneHand(pfl, 32, tmpX, tmpY, &iouP); zfEigeneHand(hoch, 32, tmpX, tmpY, &iouH);
			pruefe(!balHand && !pflHand && !hochHand, "Gegenprobe eigene Hand: Balken, selbstgemalter Pfeil und IDC_UPARROW sind keine Hand (Überdeckung " + txt(iouB, 2) + " / " + txt(iouP, 2) + " / " + txt(iouH, 2) + ")");
			// Schalter aus: die eigene Hand bleibt Bildzeiger
			mZfEigeneHand = 0; const bool ausHand = zeigerAusHandle(wf) && mZfForm != 0; mZfEigeneHand = 1;
			pruefe(!ausHand, "Gegenprobe eigene Hand: mit ausgeschaltetem Erkennen bleibt die Hand des Programms ein Bildzeiger");
			// Lage: die Vektor-Hand sitzt dort, wo das Bild der Programm-Hand säße (Versatz -1 Einheit = Form 1 Einheit nach rechts); Gegenprobe ohne Versatz liegt anders
			zfFormSetzen(ZF_HAND); mZfSoll = 32;
			const Bild b0 = zeichne(ZF_HAND, 16.0f, 0, 400, 400);
			mZfDx = -1.0f; mZfDy = 0.0f;
			const Bild b1 = zeichne(ZF_HAND, 16.0f, 0, 400, 400);
			size_t gleichV = 0, gleich0 = 0, ink = 0;
			for (int y = 100; y < ZM - 100; y++) for (int x = 100; x < ZM - 100 - 16; x++) {
				const uint32_t a = b0.px[size_t(y) * ZM + x];
				if (G(a) < 250) ink++;
				gleichV += (b1.px[size_t(y) * ZM + x + 16] == a); gleich0 += (b1.px[size_t(y) * ZM + x] == a);
			}
			pruefe(ink > 5000 && gleichV > 0.999 * double((ZM - 216) * (ZM - 200)) && gleich0 < 0.99 * double((ZM - 216) * (ZM - 200)),
				"Vektorzeiger: Hand-Versatz -1 Einheit verschiebt die Form um genau 16 Pixel nach rechts (" + std::to_string(gleichV) + " Pixel gleich, ohne Verschiebung " + std::to_string(gleich0) + ")");
			mZfDx = mZfDy = 0.0f;
			for (HCURSOR c : { wf, wf2, bal, pfl }) if (c) DestroyCursor(c);
		}
		zeile("       Vektorzeiger: Probebilder mit lupenprobe --zeiger-probe <ordner>");
		(void)ordner;
		mZfForm = 0; mZfSoll = 32; mZfTestZeit = -1.0; gVektorZeiger = altVz; lm_setzeZeigerFarbe(altF, altR);
		zfAbbau(um);
	}

	// ---------- Offline-Probe: jede Form bei 1/4/8/16-fach auf Weiß, Schwarz, invertiert (geteilter Grund) und der alte Bildweg; PNG + uebersicht.txt ----------
	int zfProbe(const std::wstring& ordner) {
		const int altVz = gVektorZeiger.load(); const uint32_t altF = gZeigerFuellung.load(), altR = gZeigerRand.load();
		const int W = 200, QB = 3 * W, QH = 200, ZM = 1024;
		std::vector<uint32_t> quelle(size_t(QB) * QH);
		for (int y = 0; y < QH; y++) for (int x = 0; x < QB; x++) quelle[size_t(y) * QB + x] = (x < W || x >= 2 * W + W / 2) ? 0xFFFFFFFFu : 0xFF000000u;
		ZfUmgebung um;
		HRESULT hr = zfAufbau(um, quelle, QB, QH, ZM, ZM);
		if (FAILED(hr)) { zfAbbau(um); return int(hr); }
		mZfTestZeit = 0.15;
		std::string bericht = "Vektorzeiger - Probe (zeigerform.inc)\r\nSpalten je Bild: weißer Grund | schwarzer Grund | invertiert (Grund links schwarz, rechts weiß) | alter Bildweg (Windows-Bild, weißer Grund)\r\n"
			"Größe: 32er-Grundgröße (Zeigergröße wie das Windows-Bild dieses Rechners), Zeit der drehenden Formen 0,15 s\r\n\r\n";
		const float zooms[4] = { 1.0f, 4.0f, 8.0f, 16.0f };
		int fehler = 0;
		for (float z : zooms) {
			// Zellengröße: größtes Zeigerrechteck dieser Vergrößerung
			int zelle = 0;
			for (const ZfFormInfo& f : ZF_FORMEN) zelle = std::max(zelle, int(std::ceil(std::max(f.x1 - f.x0, f.y1 - f.y0) * z)) + 12);
			const int lab = 110, spalten = 4, zeilen = int(sizeof(ZF_FORMEN) / sizeof(ZF_FORMEN[0]));
			const bool einzeln = z >= 16.0f;   // 16-fach: eine Datei je Form
			const int gB = lab + spalten * (zelle + 4), gH = einzeln ? zelle + 8 : zeilen * (zelle + 4) + 4;
			std::vector<uint32_t> gitter(size_t(gB) * gH, 0xFF808080u);
			int zeileNr = 0;
			for (const ZfFormInfo& f : ZF_FORMEN) {
				if (!LoadCursorW(nullptr, MAKEINTRESOURCEW(f.idc))) { bericht += std::string(f.name) + ": kein System-Zeiger auf diesem Rechner\r\n"; continue; }
				const bool erkannt = zfFormSetzen(f.form);
				if (!erkannt) fehler++;
				const float s = z * float(mZfSoll) / 32.0f;
				const int y0 = einzeln ? 4 : 4 + zeileNr * (zelle + 4);
				for (int sp = 0; sp < spalten; sp++) {
					const int grund = sp == 0 || sp == 3 ? 0 : sp == 1 ? 1 : 2;
					if (sp == 2) lm_setzeZeigerFarbe(ZEIGER_INVERTIERT, 0xFFFFFFFFu); else lm_setzeZeigerFarbe(altF == ZEIGER_INVERTIERT ? 0xFFFFFFFFu : altF, altR);
					gVektorZeiger = sp == 3 ? 0 : 1;
					// Hotspot so, dass das Zeigerrechteck mittig in der Zelle liegt
					const float hx = (zelle - (f.x1 - f.x0) * s) / 2.0f + (f.hx - f.x0) * s, hy = (zelle - (f.y1 - f.y0) * s) / 2.0f + (f.hy - f.y0) * s;
					POINT m{ grund == 0 ? W / 2 : grund == 1 ? W + W / 2 : 2 * W + W / 2, QH / 2 };
					float ox = float(m.x) - (hx - f.ax * z) / z;
					const float oy = float(m.y) - (hy - f.ay * z) / z;
					if (grund == 2) {   // Teilung durch die Mitte der Form
						const float teil = hx + ((f.x0 + f.x1) / 2.0f - f.hx) * s;
						ox = float(2 * W + W / 2) - teil / z; m.x = int(std::floor(ox + (hx - f.ax * z) / z + 0.5f));
					}
					const std::vector<uint32_t> b = zfZeichne(um, ox, oy, z, m, zelle, zelle);
					const int x0 = lab + sp * (zelle + 4);
					for (int y = 0; y < zelle; y++) for (int x = 0; x < zelle; x++) gitter[size_t(y0 + y) * gB + x0 + x] = b[size_t(y) * zelle + x] | 0xFF000000u;
				}
				zfBeschriften(gitter, gB, gH, 4, y0 + 4, f.name);
				if (z == 4.0f) {
					char zl[200]; snprintf(zl, sizeof zl, "%-12s IDC %d  erkannt %s  Hotspot (%.1f, %.1f) Anker (%.1f, %.1f)  Rechteck %.1f..%.1f x %.1f..%.1f Einheiten  Zeigergröße %d px\r\n",
						f.name, f.idc, erkannt ? "ja" : "NEIN", f.hx, f.hy, f.ax, f.ay, f.x0, f.x1, f.y0, f.y1, mZfSoll);
					bericht += zl;
				}
				if (einzeln) { zfPngSchreiben(ordner + L"\\zeiger-z16-" + zfWeit(f.name) + L".png", gitter, gB, gH); std::fill(gitter.begin(), gitter.end(), 0xFF808080u); }
				zeileNr++;
			}
			if (!einzeln) zfPngSchreiben(ordner + L"\\uebersicht-z" + std::to_wstring(int(z)) + L".png", gitter, gB, gH);
		}
		bericht += "\r\nDateien: uebersicht-z1.png, uebersicht-z4.png, uebersicht-z8.png (alle Formen), zeiger-z16-<form>.png (je Form)\r\n";
		HANDLE d = CreateFileW((ordner + L"\\uebersicht.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, "\xEF\xBB\xBF", 3, &n, nullptr); WriteFile(d, bericht.data(), DWORD(bericht.size()), &n, nullptr); CloseHandle(d); }
		mZfForm = 0; mZfSoll = 32; mZfTestZeit = -1.0; gVektorZeiger = altVz; lm_setzeZeigerFarbe(altF, altR);
		zfAbbau(um);
		return fehler;
	}
	static std::wstring zfWeit(const char* s) { std::wstring w; while (*s) w += wchar_t(*s++); return w; }
	// Name in das Bild schreiben (GDI auf einem DIB)
	static void zfBeschriften(std::vector<uint32_t>& px, int b, int h, int x, int y, const char* text) {
		BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = 100; bi.bmiHeader.biHeight = -18; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
		void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr); HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
		if (!bmp) { DeleteDC(dc); return; }
		HGDIOBJ alt = SelectObject(dc, bmp);
		RECT r{ 0, 0, 100, 18 }; HBRUSH g = CreateSolidBrush(RGB(128, 128, 128)); FillRect(dc, &r, g); DeleteObject(g);
		SetBkMode(dc, TRANSPARENT); SetTextColor(dc, RGB(255, 255, 255)); TextOutA(dc, 0, 0, text, int(strlen(text)));
		GdiFlush();
		for (int yy = 0; yy < 18; yy++) for (int xx = 0; xx < 100; xx++) if (x + xx < b && y + yy < h) px[size_t(y + yy) * b + x + xx] = ((const uint32_t*)bits)[yy * 100 + xx] | 0xFF000000u;
		SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
	}
	// PNG (RGB, unkomprimiert: Deflate-Blöcke "gespeichert") - ohne weitere Bibliothek
	static bool zfPngSchreiben(const std::wstring& pfad, const std::vector<uint32_t>& px, int b, int h) {
		std::vector<uint8_t> roh; roh.reserve(size_t(h) * (size_t(b) * 3 + 1));
		for (int y = 0; y < h; y++) { roh.push_back(0); for (int x = 0; x < b; x++) { const uint32_t p = px[size_t(y) * b + x]; roh.push_back(uint8_t(p >> 16)); roh.push_back(uint8_t(p >> 8)); roh.push_back(uint8_t(p)); } }
		std::vector<uint8_t> z{ 0x78, 0x01 };
		for (size_t i = 0; i < roh.size() || i == 0; ) {
			const size_t n = std::min<size_t>(65535, roh.size() - i);
			z.push_back(i + n >= roh.size() ? 1 : 0); z.push_back(uint8_t(n)); z.push_back(uint8_t(n >> 8)); z.push_back(uint8_t(~n)); z.push_back(uint8_t((~n) >> 8));
			z.insert(z.end(), roh.begin() + i, roh.begin() + i + n); i += n; if (n == 0) break;
		}
		uint32_t a1 = 1, a2 = 0; for (uint8_t c : roh) { a1 = (a1 + c) % 65521; a2 = (a2 + a1) % 65521; }
		const uint32_t adler = (a2 << 16) | a1; for (int k = 3; k >= 0; k--) z.push_back(uint8_t(adler >> (k * 8)));
		static uint32_t tab[256]; static bool fertig = false;
		if (!fertig) { for (uint32_t n = 0; n < 256; n++) { uint32_t c = n; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; tab[n] = c; } fertig = true; }
		std::vector<uint8_t> d{ 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
		auto stueck = [&](const char* typ, const std::vector<uint8_t>& inhalt) {
			const uint32_t n = uint32_t(inhalt.size()); for (int k = 3; k >= 0; k--) d.push_back(uint8_t(n >> (k * 8)));
			const size_t start = d.size(); d.insert(d.end(), typ, typ + 4); d.insert(d.end(), inhalt.begin(), inhalt.end());
			uint32_t c = 0xFFFFFFFFu; for (size_t i = start; i < d.size(); i++) c = tab[(c ^ d[i]) & 0xFF] ^ (c >> 8); c ^= 0xFFFFFFFFu;
			for (int k = 3; k >= 0; k--) d.push_back(uint8_t(c >> (k * 8)));
		};
		std::vector<uint8_t> kopf; for (uint32_t v : { uint32_t(b), uint32_t(h) }) for (int k = 3; k >= 0; k--) kopf.push_back(uint8_t(v >> (k * 8)));
		kopf.insert(kopf.end(), { 8, 2, 0, 0, 0 });
		stueck("IHDR", kopf); stueck("IDAT", z); stueck("IEND", {});
		HANDLE f = CreateFileW(pfad.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (f == INVALID_HANDLE_VALUE) return false;
		DWORD n; const bool ok = WriteFile(f, d.data(), DWORD(d.size()), &n, nullptr) && n == d.size(); CloseHandle(f);
		return ok;
	}

#elif defined(ZF_TEIL_API)
// ---------- Vektorzeiger (27.11.2026, zeigerform.inc) ----------
LM_API void lm_setzeVektorZeiger(int an) { gVektorZeiger = an ? 1 : 0; gSchmutz++; }
LM_API int lm_zeigerProbe(const wchar_t* ordner) {
	if (!ordner) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CreateDirectoryW(ordner, nullptr);
	Maschine m;
	return m.zfProbe(ordner);
}
// Nur die Vektorzeiger-Prüfungen des Selbsttests (schnell, unsichtbar, WARP); Rückgabe = Zahl der Fehlschläge. Ausgabe nach stdout.
LM_API int lm_zeigerTest(const wchar_t* ordner) {
	if (!ordner) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CreateDirectoryW(ordner, nullptr);
	Maschine m; int fehler = 0;
	m.zfPruefung(ordner, [&](bool ok, const std::string& t) { printf("%s %s\n", ok ? "OK    " : "FEHLER", t.c_str()); if (!ok) fehler++; }, [](const std::string& t) { printf("%s\n", t.c_str()); });
	return fehler;
}

#else
// ---------- Vektorzeiger: Schalter, Formtabelle, Erkennung (vor der Klasse Maschine) ----------
std::atomic<int> gVektorZeiger{ 1 };   // eigene Vektorformen statt Windows-Zeigerbild (Standard an; lm_setzeVektorZeiger)
enum { ZF_KEINE = 0, ZF_PFEIL, ZF_TEXT, ZF_HAND, ZF_WARTEN, ZF_PFEIL_WARTEN, ZF_NS, ZF_WE, ZF_NWSE, ZF_NESW, ZF_ALLE, ZF_KREUZ, ZF_NEIN, ZF_HILFE, ZF_STIFT };
// Je Form: System-Zeiger (IDC_*), Hotspot H und Anker (siehe oben), Zeigerrechteck x0..x1, y0..y1 (Einheiten, mit Rand und 1 Einheit Luft), symmetrisch um H?
// Die Nummern müssen zu zfZeichnen im Shader passen.
struct ZfFormInfo { int form; int idc; const char* name; float hx, hy, ax, ay, x0, y0, x1, y1; bool mitte; };
static const ZfFormInfo ZF_FORMEN[] = {
	{ ZF_PFEIL,        32512, "Pfeil",        0.0f, 0.0f, 0.0f, 0.0f,  -1.0f,  -1.0f, 14.0f, 21.0f, false },
	{ ZF_TEXT,         32513, "Textstrich",   0.0f, 0.0f, 0.5f, 0.5f,  -5.5f, -10.0f,  5.5f, 10.0f, true  },
	{ ZF_HAND,         32649, "Hand",         7.0f, 0.5f, 0.5f, 0.0f,  -1.5f,  -1.0f, 19.0f, 25.0f, false },
	{ ZF_WARTEN,       32514, "Warten",       0.0f, 0.0f, 0.5f, 0.5f, -12.0f, -12.0f, 12.0f, 12.0f, true  },
	{ ZF_PFEIL_WARTEN, 32650, "PfeilWarten",  0.0f, 0.0f, 0.0f, 0.0f,  -1.0f,  -8.5f, 23.0f, 21.0f, false },
	{ ZF_NS,           32645, "GroesseNS",    0.0f, 0.0f, 0.5f, 0.5f,  -6.0f, -13.0f,  6.0f, 13.0f, true  },
	{ ZF_WE,           32644, "GroesseWO",    0.0f, 0.0f, 0.5f, 0.5f, -13.0f,  -6.0f, 13.0f,  6.0f, true  },
	{ ZF_NWSE,         32642, "GroesseNWSO",  0.0f, 0.0f, 0.5f, 0.5f, -10.5f, -10.5f, 10.5f, 10.5f, true  },
	{ ZF_NESW,         32643, "GroesseNOSW",  0.0f, 0.0f, 0.5f, 0.5f, -10.5f, -10.5f, 10.5f, 10.5f, true  },
	{ ZF_ALLE,         32646, "Verschieben",  0.0f, 0.0f, 0.5f, 0.5f, -13.0f, -13.0f, 13.0f, 13.0f, true  },
	{ ZF_KREUZ,        32515, "Kreuz",        0.0f, 0.0f, 0.5f, 0.5f, -14.0f, -14.0f, 14.0f, 14.0f, true  },
	{ ZF_NEIN,         32648, "NichtErlaubt", 0.0f, 0.0f, 0.5f, 0.5f, -10.0f, -10.0f, 10.0f, 10.0f, true  },
	{ ZF_HILFE,        32651, "Hilfe",        0.0f, 0.0f, 0.0f, 0.0f,  -1.0f,  -1.0f, 22.5f, 23.5f, false },
	{ ZF_STIFT,        32631, "Stift",        0.0f, 0.0f, 0.0f, 0.0f,  -2.0f,  -2.0f, 24.0f, 24.0f, false },
};
inline const ZfFormInfo* zfInfo(int form) {
	for (const ZfFormInfo& f : ZF_FORMEN) if (f.form == form) return &f;
	return nullptr;
}
// Welche Vektorform hat dieses Zeiger-Handle? System-Zeiger sind geteilte Handles: LoadCursor(nullptr, IDC_*) liefert dasselbe Handle wie GetCursorInfo.
// 0 = keine (eigener Zeiger einer Anwendung, IDC_UPARROW ...) -> bisheriges Bild.
inline int zfFormAusHandle(HCURSOR h) {
	if (!h) return 0;
	for (const ZfFormInfo& f : ZF_FORMEN) { HCURSOR s = LoadCursorW(nullptr, MAKEINTRESOURCEW(f.idc)); if (s && s == h) return f.form; }
	return 0;
}
// Zeigergröße in Bildschirm-Pixeln wie zeigerAusHandle: CursorBaseSize (HKCU\Control Panel\Cursors, Standard 32, gilt für 100 %) x DPI / 96.
inline int zfZeigerSoll(int dpi) {
	DWORD basis = 0, len = sizeof(basis);
	if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Cursors", L"CursorBaseSize", RRF_RT_REG_DWORD, nullptr, &basis, &len) != ERROR_SUCCESS || basis < 16 || basis > 512) basis = 32;
	return std::max(16, int(basis) * (dpi > 0 ? dpi : 96) / 96);
}
// ---------- Eigene Hand-Zeiger von Programmen (30.11.2026, Runde 11) ----------
// Programme wie WinForms bringen eine EIGENE Hand mit (einfarbiger 32x32-Zeiger, Hotspot (5,0)): kein System-Handle, darum bisher Bildzeiger (treppig bei 16-fach).
// Erkennung am Umriss: Silhouette des Zeigers gegen die Silhouette der System-Hand (gleiche Pixelgröße), bester Versatz +-3 Einheiten; Überdeckung (IoU) >= ZF_HAND_IOU
// -> Vektor-Hand, um den gefundenen Versatz und den Hotspot des Programms verschoben, damit der Klickpunkt an derselben Stelle der Hand bleibt.
static const float ZF_HAND_IOU = 0.60f;   // echte Programm-Hand 0,79; Balken/Pfeil/IDC_UPARROW 0,07-0,29
// Silhouette (1 = Zeigerpixel) in der Pixelgröße, die Windows für 'soll' liefert. Gibt n (Kantenlänge) und den Hotspot zurück.
inline bool zfSilhouette(HCURSOR hc, int soll, std::vector<uint8_t>& sil, int& n, int& hotX, int& hotY) {
	if (!hc) return false;
	HCURSOR kopie = soll > 0 ? HCURSOR(CopyImage(hc, IMAGE_CURSOR, soll, soll, LR_COPYFROMRESOURCE)) : nullptr;
	ICONINFO ii{};
	const bool info = GetIconInfo(kopie ? kopie : hc, &ii);
	if (kopie) DestroyCursor(kopie);
	if (!info) return false;
	BITMAP bm{}; bool ok = ii.hbmMask && GetObjectW(ii.hbmMask, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmWidth <= 256;
	auto lies = [](HBITMAP hb, int w, int h, std::vector<uint32_t>& aus) {
		BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h;
		bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
		aus.assign(size_t(w) * h, 0);
		HDC dc = GetDC(nullptr); const int z = GetDIBits(dc, hb, 0, h, aus.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc);
		return z == h;
	};
	bool fertig = false;
	if (ok) {
		const int b = bm.bmWidth, hm = ii.hbmColor ? bm.bmHeight : bm.bmHeight / 2;
		std::vector<uint32_t> maske, farbe;
		if (hm == b && lies(ii.hbmMask, b, ii.hbmColor ? hm : bm.bmHeight, maske)) {
			sil.assign(size_t(b) * hm, 0);
			if (!ii.hbmColor) {
				for (int y = 0; y < hm; y++) for (int x = 0; x < b; x++) sil[size_t(y) * b + x] = (maske[size_t(y) * b + x] & 0x00FFFFFF) ? 0 : 1;   // UND-Bit 0 = Zeigerpixel
				fertig = true;
			} else if (lies(ii.hbmColor, b, hm, farbe)) {
				bool alpha = false; for (uint32_t p : farbe) if (p >> 24) { alpha = true; break; }
				for (size_t i = 0; i < farbe.size(); i++) sil[i] = alpha ? ((farbe[i] >> 24) >= 128 ? 1 : 0) : ((maske[i] & 0x00FFFFFF) ? 0 : 1);
				fertig = true;
			}
			if (fertig) { n = b; hotX = int(ii.xHotspot); hotY = int(ii.yHotspot); }
		}
	}
	if (ii.hbmMask) DeleteObject(ii.hbmMask);
	if (ii.hbmColor) DeleteObject(ii.hbmColor);
	return fertig;
}
// Beste Überdeckung (IoU) zweier gleich großer Silhouetten bei Versatz a(x,y) = b(x+dx, y+dy), |dx|,|dy| <= maxV. Reine Funktion (Selbsttest).
inline float zfSilhouetteIoU(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int n, int maxV, int& dx, int& dy) {
	float beste = 0.0f; dx = dy = 0;
	for (int vy = -maxV; vy <= maxV; vy++) for (int vx = -maxV; vx <= maxV; vx++) {
		int innen = 0, alle = 0;
		for (int y = -maxV; y < n + maxV; y++) for (int x = -maxV; x < n + maxV; x++) {
			const bool pa = x >= 0 && y >= 0 && x < n && y < n && a[size_t(y) * n + x];
			const int xb = x + vx, yb = y + vy;
			const bool pb = xb >= 0 && yb >= 0 && xb < n && yb < n && b[size_t(yb) * n + xb];
			if (pa || pb) alle++;
			if (pa && pb) innen++;
		}
		const float iou = alle > 0 ? float(innen) / float(alle) : 0.0f;
		if (iou > beste) { beste = iou; dx = vx; dy = vy; }
	}
	return beste;
}
// Ist das (nicht-System-)Zeigerbild eine Hand? Liefert den Versatz der Vektor-Hand in Einheiten (32er-Raster): Hotspot-Unterschied + Bildversatz.
inline bool zfEigeneHand(HCURSOR hc, int soll, float& ddx, float& ddy, float* iouAus = nullptr) {
	std::vector<uint8_t> a, s; int n = 0, hx = 0, hy = 0, n2 = 0, sx = 0, sy = 0;
	if (!zfSilhouette(hc, soll, a, n, hx, hy)) return false;
	if (n < 16 || n > 128) return false;
	HCURSOR sys = LoadCursorW(nullptr, MAKEINTRESOURCEW(32649));
	if (!sys || !zfSilhouette(sys, n, s, n2, sx, sy) || n2 != n) return false;
	const int maxV = std::max(1, 3 * n / 32);
	int dx = 0, dy = 0;
	const float iou = zfSilhouetteIoU(a, s, n, maxV, dx, dy);
	if (iouAus) *iouAus = iou;
	if (iou < ZF_HAND_IOU) return false;
	// Ausgerichtet wird an der FINGERSPITZE (oberste n/8 Zeilen: Schwerpunkt in x, erste Zeile in y), nicht am Gesamtumriss - dort sitzt der Klickpunkt.
	// Punkt q der System-Hand liegt bei Zeigerpixel p = q - d; H' = H + (d + Hotspot(Programm) - Hotspot(System)) in Einheiten.
	auto spitze = [n](const std::vector<uint8_t>& v, float& cx, int& top) {
		top = -1; for (int y = 0; y < n && top < 0; y++) for (int x = 0; x < n; x++) if (v[size_t(y) * n + x]) { top = y; break; }
		double sx2 = 0; int k = 0;
		if (top >= 0) for (int y = top; y < std::min(n, top + std::max(2, n / 8)); y++) for (int x = 0; x < n; x++) if (v[size_t(y) * n + x]) { sx2 += x + 0.5; k++; }
		cx = k ? float(sx2 / k) : 0.0f;
	};
	float cxA = 0, cxS = 0; int topA = 0, topS = 0; spitze(a, cxA, topA); spitze(s, cxS, topS);
	if (topA < 0 || topS < 0) return false;
	const float e = 32.0f / float(n);
	ddx = (std::round(cxS - cxA) + float(hx - sx)) * e;   // ganze Pixel (Randpixel mit wenig Deckung verschieben den Schwerpunkt um Bruchteile) ddy = float((topS - topA) + hy - sy) * e;
	return true;
}

// Lage im Bild: Hotspot (Ausgabe-Pixel) und Zeigerrechteck (2 Pixel Luft für die Kantenglättung). mausX/Y = (Maus - Ursprung) x Zoom.
struct ZfLage { float hotX, hotY, x, y, b, h; };
inline ZfLage zfLage(const ZfFormInfo& f, float mausX, float mausY, float z, float s) {
	ZfLage l;
	l.hotX = mausX + f.ax * z; l.hotY = mausY + f.ay * z;
	l.x = l.hotX + (f.x0 - f.hx) * s - 2.0f; l.y = l.hotY + (f.y0 - f.hy) * s - 2.0f;
	l.b = (f.x1 - f.x0) * s + 4.0f; l.h = (f.y1 - f.y0) * s + 4.0f;
	return l;
}
#endif
