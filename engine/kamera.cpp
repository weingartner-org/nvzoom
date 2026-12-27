// NVZoom-Kamera (27.12.2026): zeigt eine Dokument- oder Webkamera groß, mit eigenen Farben, Standbild und Drehen. Eigenes kleines Programm:
// Teilung, zweiter Bildschirm und "nicht vergrößern" der Lupe gelten dafür wie für jede Kamera-App, und ein Fehler im Kameratreiber trifft NVDA nicht.
// Das Add-on startet es (kamera.py) und liest die Meldungen von der Standardausgabe; Texte und Sprache macht das Add-on. Es wird nichts aufgenommen oder gesendet;
// nur die Taste B speichert ein einzelnes Bild. Ohne Fenster im Vordergrund oder minimiert läuft es weiter, geschlossen ist die Kamera aus.
//   nvzoom-kamera.exe [--titel "..."] [--bilder ordner] [--kamera n] [--datei bild.bmp|video.mp4] [--liste] [--test ordner]
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

template <class T> struct Z {  // kleiner COM-Zeiger
	T* p = nullptr;
	Z() = default; Z(const Z&) = delete; Z& operator=(const Z&) = delete;
	~Z() { weg(); }
	void weg() { if (p) { p->Release(); p = nullptr; } }
	T* operator->() const { return p; }
	T** operator&() { weg(); return &p; }
	explicit operator bool() const { return p != nullptr; }
};

// ---------- Zustand (nur im Fensterfaden, außer dem Bild) ----------
struct Bild { std::vector<uint8_t> px; int b = 0, h = 0; bool neu = false; };
static std::mutex gSperre;
static Bild gBild;                       // letztes Bild der Kamera (BGRA, von oben)
static std::atomic<int> gLauf{0};        // Nummer des gültigen Lesefadens: ändert sie sich, hört der alte auf
static HWND gFenster = nullptr;
static std::wstring gOrdner, gDatei;
static int gKamera = 0, gFilter = 0, gDrehung = 0;
static float gZoom = 1.0f, gMx = 0.5f, gMy = 0.5f, gKontrast = 1.0f;
static std::atomic<bool> gStand{false};
static bool gVoll = false;
static WINDOWPLACEMENT gLage{sizeof(WINDOWPLACEMENT)};
constexpr UINT WM_NEUES_BILD = WM_APP + 1, WM_FEHLER = WM_APP + 2;
constexpr int kFilter = 6;               // 0 wie es ist, 1 umgekehrt, 2 schwarz auf weiß, 3 weiß auf schwarz, 4 gelb auf schwarz, 5 grau
constexpr float kZoomMax = 24.0f;

static void melde(const char* was, double wert = 0) { printf("%s %.12g\n", was, wert); fflush(stdout); }

// ---------- Kamera lesen ----------
static HRESULT geraete(std::vector<IMFActivate*>& aus) {
	Z<IMFAttributes> a; IMFActivate** l = nullptr; UINT32 n = 0;
	HRESULT hr = MFCreateAttributes(&a, 1);
	if (SUCCEEDED(hr)) hr = a->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE, MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID);
	if (SUCCEEDED(hr)) hr = MFEnumDeviceSources(a.p, &l, &n);
	if (SUCCEEDED(hr)) { aus.assign(l, l + n); CoTaskMemFree(l); }
	return hr;
}

// Beste Auflösung bei mindestens 15 Bildern/s (höchstens 4K); eine Dokumentenkamera soll scharf sein, nicht schnell
static void besteAufloesung(IMFSourceReader* leser) {
	double best = -1; Z<IMFMediaType> wahl;
	for (DWORD i = 0; i < 400; ++i) {
		Z<IMFMediaType> t;
		if (FAILED(leser->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, i, &t))) break;
		UINT32 b = 0, h = 0, z = 0, n = 1;
		MFGetAttributeSize(t.p, MF_MT_FRAME_SIZE, &b, &h); MFGetAttributeRatio(t.p, MF_MT_FRAME_RATE, &z, &n);
		const double rate = n ? double(z) / n : 0;
		if (!b || !h || b > 4096 || h > 2304) continue;
		const double wert = double(b) * h * (rate >= 14.5 ? 1.0 : 0.05) + std::min(rate, 30.0);
		if (wert > best) { best = wert; wahl.weg(); wahl.p = t.p; t.p->AddRef(); }
	}
	if (wahl) leser->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, wahl.p);
}

static void uebernimm(IMFSample* s, int b, int h, int schritt) {
	Z<IMFMediaBuffer> puffer;
	if (FAILED(s->ConvertToContiguousBuffer(&puffer))) return;
	BYTE* d = nullptr; DWORD n = 0;
	if (FAILED(puffer->Lock(&d, nullptr, &n))) return;
	const int zeile = std::abs(schritt);
	if (n >= size_t(zeile) * h && zeile >= b * 4) {
		std::lock_guard<std::mutex> l(gSperre);
		gBild.b = b; gBild.h = h; gBild.px.resize(size_t(b) * h * 4);
		for (int y = 0; y < h; ++y) memcpy(&gBild.px[size_t(y) * b * 4], d + size_t(schritt < 0 ? h - 1 - y : y) * zeile, size_t(b) * 4);
		gBild.neu = true;
	}
	puffer->Unlock();
	PostMessageW(gFenster, WM_NEUES_BILD, 0, 0);
}

static HRESULT lies(int lauf, int kamera) {
	Z<IMFMediaSource> quelle; Z<IMFSourceReader> leser; Z<IMFAttributes> a; Z<IMFMediaType> t;
	HRESULT hr = MFCreateAttributes(&a, 2);
	if (SUCCEEDED(hr)) hr = a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE);
	const bool datei = !gDatei.empty();
	if (datei) { if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromURL(gDatei.c_str(), a.p, &leser); }
	else {
		std::vector<IMFActivate*> l;
		if (SUCCEEDED(hr)) hr = geraete(l);
		if (SUCCEEDED(hr) && l.empty()) hr = MF_E_NO_CAPTURE_DEVICES_AVAILABLE;
		if (SUCCEEDED(hr)) hr = l[size_t(kamera) % l.size()]->ActivateObject(IID_PPV_ARGS(&quelle));
		for (auto* x : l) x->Release();
		if (SUCCEEDED(hr)) hr = MFCreateSourceReaderFromMediaSource(quelle.p, a.p, &leser);
		if (SUCCEEDED(hr)) besteAufloesung(leser.p);
	}
	const DWORD bild = MF_SOURCE_READER_FIRST_VIDEO_STREAM;
	if (SUCCEEDED(hr)) hr = MFCreateMediaType(&t);
	if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr)) hr = t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
	if (SUCCEEDED(hr)) hr = leser->SetCurrentMediaType(bild, nullptr, t.p);
	UINT32 b = 0, h = 0; LONG schritt = 0; bool gemeldet = false;
	auto masse = [&] {
		Z<IMFMediaType> jetzt;
		HRESULT r = leser->GetCurrentMediaType(bild, &jetzt);
		if (SUCCEEDED(r)) r = MFGetAttributeSize(jetzt.p, MF_MT_FRAME_SIZE, &b, &h);
		UINT32 s = 0;
		schritt = SUCCEEDED(r) && SUCCEEDED(jetzt->GetUINT32(MF_MT_DEFAULT_STRIDE, &s)) ? LONG(INT32(s)) : LONG(b * 4);
		return r;
	};
	if (SUCCEEDED(hr)) hr = masse();
	while (SUCCEEDED(hr) && gLauf.load() == lauf) {
		DWORD z = 0; LONGLONG zeit = 0; Z<IMFSample> s;
		hr = leser->ReadSample(bild, 0, nullptr, &z, &zeit, &s);
		if (FAILED(hr)) break;
		if (z & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) hr = masse();
		if (z & MF_SOURCE_READERF_ENDOFSTREAM) {
			if (!datei) { hr = MF_E_HW_MFT_FAILED_START_STREAMING; break; }  // Kamera abgesteckt
			PROPVARIANT null; PropVariantInit(&null); null.vt = VT_I8; hr = leser->SetCurrentPosition(GUID_NULL, null);
			continue;
		}
		if (s && gLauf.load() == lauf) {
			uebernimm(s.p, int(b), int(h), int(schritt));
			if (!gemeldet) { gemeldet = true; melde("bild", double(h)); }
			if (datei) Sleep(33);
			if (gStand.load()) for (int i = 0; i < 10 && gStand.load() && gLauf.load() == lauf; ++i) Sleep(20);  // Standbild: nur jedes sechste Bild holen, spart Rechenzeit
		}
	}
	if (quelle) quelle->Shutdown();  // sonst bleibt das Kameralicht an
	return hr;
}

static std::thread gLeser;
static void starteLeser() {
	const int lauf = ++gLauf;
	if (gLeser.joinable()) gLeser.join();
	gLeser = std::thread([lauf, k = gKamera] {
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		const HRESULT hr = lies(lauf, k);
		if (FAILED(hr) && gLauf.load() == lauf) PostMessageW(gFenster, WM_FEHLER, 0, LPARAM(hr));
		CoUninitialize();
	});
}

// ---------- Zeichnen ----------
static const char* kShader = R"(
Texture2D t : register(t0); SamplerState s : register(s0);
cbuffer K : register(b0) { float2 mitte; float2 spanne; float2 groesse; float filter; float dreh; float kontrast; float pxJe; float2 leer; };
struct V { float4 p : SV_Position; float2 u : TEXCOORD0; };
V vs(uint i : SV_VertexID) { V o; float2 u = float2((i << 1) & 2, i & 2); o.p = float4(u.x * 2 - 1, 1 - u.y * 2, 0, 1); o.u = u; return o; }
float4 w3(float x) { float a = x * x, b = a * x; return float4(-0.5 * b + a - 0.5 * x, 1.5 * b - 2.5 * a + 1, -1.5 * b + 2 * a + 0.5 * x, 0.5 * b - 0.5 * a); }
float3 weich(float2 u) {  // Catmull-Rom beim Vergrößern, sonst die Verkleinerungsstufen der Grafikkarte
	if (pxJe >= 1.0) return t.Sample(s, u).rgb;
	float2 p = u * groesse - 0.5, f = frac(p); int2 g = int2(floor(p)); float4 wx = w3(f.x), wy = w3(f.y); float3 c = 0;
	[unroll] for (int y = 0; y < 4; ++y) [unroll] for (int x = 0; x < 4; ++x)
		c += wx[x] * wy[y] * t.Load(int3(clamp(g + int2(x - 1, y - 1), int2(0, 0), int2(groesse) - 1), 0)).rgb;
	return saturate(c);
}
float hell(float3 c) { return dot(c, float3(0.299, 0.587, 0.114)); }
float4 ps(V e) : SV_Target {
	float2 q = mitte + (e.u - 0.5) * spanne;
	if (any(q < 0) || any(q > 1)) return float4(0, 0, 0, 1);
	float2 u = dreh < 0.5 ? q : dreh < 1.5 ? float2(q.y, 1 - q.x) : dreh < 2.5 ? 1 - q : float2(1 - q.y, q.x);
	float3 c = weich(u);
	if (filter < 0.5) return float4(c, 1);
	if (filter < 1.5) return float4(1 - c, 1);
	if (filter > 4.5) { float g = hell(c); return float4(g, g, g, 1); }
	// Zwei Farben: Helligkeit gegen die Umgebung (grobe Verkleinerungsstufen), damit ein Schatten auf dem Blatt nicht schwarz wird
	float stufe = log2(max(groesse.x, groesse.y) / 24.0);
	float papier = hell(t.SampleLevel(s, u, stufe).rgb), grob = hell(t.SampleLevel(s, u, stufe + 1.5).rgb);
	float schwelle = max(papier, grob * 0.8) * 0.86, h = hell(c);
	float an = smoothstep(schwelle - 0.10 / kontrast, schwelle + 0.05 / kontrast, h);  // 1 = Papier, 0 = Schrift
	float3 schrift = filter < 2.5 ? float3(0, 0, 0) : filter < 3.5 ? float3(1, 1, 1) : float3(1, 1, 0), grund = filter < 2.5 ? float3(1, 1, 1) : float3(0, 0, 0);
	return float4(lerp(schrift, grund, an), 1);
}
)";
struct Konst { float mx, my, sx, sy, b, h, filter, dreh, kontrast, pxJe, l0, l1; };

struct Maler {
	Z<ID3D11Device> g; Z<ID3D11DeviceContext> k; Z<IDXGISwapChain> kette; Z<ID3D11RenderTargetView> ziel;
	Z<ID3D11VertexShader> vs; Z<ID3D11PixelShader> ps; Z<ID3D11Buffer> kb; Z<ID3D11SamplerState> sam; Z<ID3D11Texture2D> tex; Z<ID3D11ShaderResourceView> sicht;
	int tb = 0, th = 0;
	HRESULT start(HWND f) {
		HRESULT hr = E_FAIL;
		for (auto art : { D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP })
			if (SUCCEEDED(hr = D3D11CreateDevice(nullptr, art, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &g, nullptr, &k))) break;
		if (FAILED(hr)) return hr;
		if (f) {
			Z<IDXGIDevice> d; Z<IDXGIAdapter> a; Z<IDXGIFactory> fa;
			DXGI_SWAP_CHAIN_DESC s{}; s.BufferCount = 2; s.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM; s.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
			s.OutputWindow = f; s.SampleDesc.Count = 1; s.Windowed = TRUE; s.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
			if (SUCCEEDED(hr)) hr = g->QueryInterface(IID_PPV_ARGS(&d));
			if (SUCCEEDED(hr)) hr = d->GetAdapter(&a);
			if (SUCCEEDED(hr)) hr = a->GetParent(IID_PPV_ARGS(&fa));
			if (SUCCEEDED(hr)) hr = fa->CreateSwapChain(g.p, &s, &kette);
			if (SUCCEEDED(hr)) fa->MakeWindowAssociation(f, DXGI_MWA_NO_ALT_ENTER);
		}
		Z<ID3DBlob> v, p, fehler;
		if (SUCCEEDED(hr)) hr = D3DCompile(kShader, strlen(kShader), nullptr, nullptr, nullptr, "vs", "vs_4_0", 0, 0, &v, &fehler);
		if (SUCCEEDED(hr)) hr = D3DCompile(kShader, strlen(kShader), nullptr, nullptr, nullptr, "ps", "ps_4_0", 0, 0, &p, &fehler);
		if (FAILED(hr) && fehler) fprintf(stderr, "%s\n", static_cast<const char*>(fehler->GetBufferPointer()));
		if (SUCCEEDED(hr)) hr = g->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs);
		if (SUCCEEDED(hr)) hr = g->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps);
		D3D11_BUFFER_DESC b{}; b.ByteWidth = sizeof(Konst); b.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
		if (SUCCEEDED(hr)) hr = g->CreateBuffer(&b, nullptr, &kb);
		D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
		if (SUCCEEDED(hr)) hr = g->CreateSamplerState(&sd, &sam);
		return hr;
	}
	void ladeBild() {
		std::lock_guard<std::mutex> l(gSperre);
		if (!gBild.neu || !gBild.b) return;
		if (tb != gBild.b || th != gBild.h) {
			sicht.weg(); tex.weg();
			D3D11_TEXTURE2D_DESC d{}; d.Width = gBild.b; d.Height = gBild.h; d.ArraySize = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1;
			d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; d.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
			if (FAILED(g->CreateTexture2D(&d, nullptr, &tex)) || FAILED(g->CreateShaderResourceView(tex.p, nullptr, &sicht))) { tex.weg(); tb = th = 0; return; }
			tb = gBild.b; th = gBild.h;
		}
		k->UpdateSubresource(tex.p, 0, nullptr, gBild.px.data(), UINT(tb) * 4, 0);
		k->GenerateMips(sicht.p);
		gBild.neu = false;
	}
	// Teil des gedrehten Bilds, der ins Fenster passt; hält zugleich die Mitte so, dass kein Rand sichtbar wird, solange das Bild größer als das Fenster ist
	void spanne(int b, int h, float& sx, float& sy) const {
		const float bb = float(gDrehung % 2 ? th : tb), bh = float(gDrehung % 2 ? tb : th), mass = std::min(b / bb, h / bh) * gZoom;
		sx = b / (bb * mass); sy = h / (bh * mass);
		gMx = sx >= 1 ? 0.5f : std::clamp(gMx, sx / 2, 1 - sx / 2); gMy = sy >= 1 ? 0.5f : std::clamp(gMy, sy / 2, 1 - sy / 2);
	}
	void zeichne(ID3D11RenderTargetView* z, int b, int h) {
		const float schwarz[4] = {0, 0, 0, 1};
		k->ClearRenderTargetView(z, schwarz);
		if (!sicht) return;
		Konst c{}; float sx, sy; spanne(b, h, sx, sy);
		c.mx = gMx; c.my = gMy; c.sx = sx; c.sy = sy; c.b = float(tb); c.h = float(th); c.filter = float(gFilter); c.dreh = float(gDrehung); c.kontrast = gKontrast;
		c.pxJe = (gDrehung % 2 ? th : tb) * sx / b;
		k->UpdateSubresource(kb.p, 0, nullptr, &c, 0, 0);
		D3D11_VIEWPORT v{0, 0, float(b), float(h), 0, 1};
		k->RSSetViewports(1, &v); k->OMSetRenderTargets(1, &z, nullptr); k->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		k->VSSetShader(vs.p, nullptr, 0); k->PSSetShader(ps.p, nullptr, 0); k->PSSetConstantBuffers(0, 1, &kb.p); k->PSSetSamplers(0, 1, &sam.p); k->PSSetShaderResources(0, 1, &sicht.p);
		k->Draw(3, 0);
	}
	HRESULT fenster(int b, int h, bool groesse) {
		if (groesse) { ziel.weg(); k->OMSetRenderTargets(0, nullptr, nullptr); const HRESULT r = kette->ResizeBuffers(0, UINT(b), UINT(h), DXGI_FORMAT_UNKNOWN, 0); if (FAILED(r)) return r; }
		if (!ziel) { Z<ID3D11Texture2D> t; HRESULT r = kette->GetBuffer(0, IID_PPV_ARGS(&t)); if (SUCCEEDED(r)) r = g->CreateRenderTargetView(t.p, nullptr, &ziel); if (FAILED(r)) return r; }
		zeichne(ziel.p, b, h);
		return kette->Present(1, 0);
	}
	// Bild in b x h zeichnen und als PNG speichern (Taste B, Test)
	HRESULT speichere(const wchar_t* pfad, int b, int h) {
		Z<ID3D11Texture2D> t, lesen; Z<ID3D11RenderTargetView> z;
		D3D11_TEXTURE2D_DESC d{}; d.Width = UINT(b); d.Height = UINT(h); d.ArraySize = d.MipLevels = 1; d.Format = DXGI_FORMAT_B8G8R8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
		HRESULT hr = g->CreateTexture2D(&d, nullptr, &t);
		if (SUCCEEDED(hr)) hr = g->CreateRenderTargetView(t.p, nullptr, &z);
		d.BindFlags = 0; d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = g->CreateTexture2D(&d, nullptr, &lesen);
		if (FAILED(hr)) return hr;
		zeichne(z.p, b, h); k->CopyResource(lesen.p, t.p);
		D3D11_MAPPED_SUBRESOURCE m{};
		if (FAILED(hr = k->Map(lesen.p, 0, D3D11_MAP_READ, 0, &m))) return hr;
		Z<IWICImagingFactory> f; Z<IWICStream> strom; Z<IWICBitmapEncoder> e; Z<IWICBitmapFrameEncode> r; Z<IWICBitmap> bild;
		hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
		if (SUCCEEDED(hr)) hr = f->CreateBitmapFromMemory(UINT(b), UINT(h), GUID_WICPixelFormat32bppBGR, m.RowPitch, m.RowPitch * UINT(h), static_cast<BYTE*>(m.pData), &bild);
		k->Unmap(lesen.p, 0);
		if (SUCCEEDED(hr)) hr = f->CreateStream(&strom);
		if (SUCCEEDED(hr)) hr = strom->InitializeFromFilename(pfad, GENERIC_WRITE);
		if (SUCCEEDED(hr)) hr = f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e);
		if (SUCCEEDED(hr)) hr = e->Initialize(strom.p, WICBitmapEncoderNoCache);
		if (SUCCEEDED(hr)) hr = e->CreateNewFrame(&r, nullptr);
		if (SUCCEEDED(hr)) hr = r->Initialize(nullptr);
		if (SUCCEEDED(hr)) hr = r->WriteSource(bild.p, nullptr);
		if (SUCCEEDED(hr)) hr = r->Commit();
		if (SUCCEEDED(hr)) hr = e->Commit();
		return hr;
	}
};
static Maler* gMaler = nullptr;

static void male(bool groesse = false) {
	RECT r; GetClientRect(gFenster, &r);
	if (r.right < 1 || r.bottom < 1 || IsIconic(gFenster)) return;
	const HRESULT hr = gMaler->fenster(r.right, r.bottom, groesse);
	if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {  // Grafiktreiber neu gestartet
		delete gMaler; gMaler = new Maler;
		if (FAILED(gMaler->start(gFenster))) { melde("fehler", 3); PostQuitMessage(3); return; }
		{ std::lock_guard<std::mutex> l(gSperre); gBild.neu = gBild.b > 0; }
		gMaler->ladeBild();
	}
}

// ---------- Bedienung ----------
static void setzeZoom(float z, int fx = -1, int fy = -1) {  // fx, fy: Punkt im Fenster, der stehen bleibt (Mausrad)
	z = std::clamp(z, 1.0f, kZoomMax);
	if (gMaler->tb && fx >= 0) {
		RECT r; GetClientRect(gFenster, &r); float sx, sy;
		gMaler->spanne(r.right, r.bottom, sx, sy);
		const float ux = float(fx) / r.right - 0.5f, uy = float(fy) / r.bottom - 0.5f, k = gZoom / z;
		gMx += ux * sx * (1 - k); gMy += uy * sy * (1 - k);
	}
	const bool anders = z != gZoom; gZoom = z; male();
	if (anders || fx < 0) melde("zoom", std::round(z * 10) / 10);
}
static void vollbild(bool an) {
	if (an == gVoll) return;
	if (an) {
		GetWindowPlacement(gFenster, &gLage);
		MONITORINFO m{sizeof(m)}; GetMonitorInfoW(MonitorFromWindow(gFenster, MONITOR_DEFAULTTONEAREST), &m);
		SetWindowLongPtrW(gFenster, GWL_STYLE, WS_POPUP | WS_VISIBLE);
		SetWindowPos(gFenster, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED);
	} else {
		SetWindowLongPtrW(gFenster, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
		SetWindowPlacement(gFenster, &gLage);
		SetWindowPos(gFenster, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
	}
	gVoll = an; melde("vollbild", an);
}
static std::wstring freierName() {
	SYSTEMTIME t; GetLocalTime(&t); wchar_t n[80];
	for (int i = 1;; ++i) {
		swprintf(n, 80, i == 1 ? L"\\Kamera %04d-%02d-%02d %02d.%02d.%02d.png" : L"\\Kamera %04d-%02d-%02d %02d.%02d.%02d (%d).png", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, i);
		if (GetFileAttributesW((gOrdner + n).c_str()) == INVALID_FILE_ATTRIBUTES) return gOrdner + n;
	}
}
static bool taste(WPARAM w) {
	const bool um = GetKeyState(VK_SHIFT) < 0;
	const float schritt = 0.2f;
	RECT r; GetClientRect(gFenster, &r); float sx = 1, sy = 1;
	if (gMaler->tb && r.right > 0 && r.bottom > 0) gMaler->spanne(r.right, r.bottom, sx, sy);
	auto schiebe = [&](float dx, float dy) { const float x = gMx, y = gMy; gMx += dx * sx * schritt; gMy += dy * sy * schritt; male(); if (x == gMx && y == gMy) melde("rand"); };
	switch (w) {
	case VK_ADD: case VK_OEM_PLUS: setzeZoom(gZoom < 4 ? std::floor(gZoom * 2 + 1.001f) / 2 : std::floor(gZoom + 1.001f)); return true;
	case VK_SUBTRACT: case VK_OEM_MINUS: setzeZoom(gZoom <= 4 ? std::ceil(gZoom * 2 - 1.001f) / 2 : std::ceil(gZoom - 1.001f)); return true;
	case VK_LEFT: schiebe(-1, 0); return true;
	case VK_RIGHT: schiebe(1, 0); return true;
	case VK_UP: schiebe(0, -1); return true;
	case VK_DOWN: schiebe(0, 1); return true;
	case VK_HOME: gMx = gMy = 0.5f; setzeZoom(1); return true;
	case 'C': gFilter = (gFilter + (um ? kFilter - 1 : 1)) % kFilter; male(); melde("farbe", gFilter); return true;
	case VK_SPACE: gStand = !gStand; if (!gStand) { gMaler->ladeBild(); } male(); melde("standbild", gStand); return true;
	case 'R': gDrehung = (gDrehung + 1) % 4; gMx = gMy = 0.5f; male(); melde("drehung", gDrehung * 90); return true;
	case 'N': {
		if (!gDatei.empty()) return true;
		std::vector<IMFActivate*> l; geraete(l); const int n = int(l.size()); for (auto* x : l) x->Release();
		if (n < 2) { melde("nureine", n); return true; }
		gKamera = (gKamera + 1) % n; gStand = false; starteLeser(); melde("kamera", gKamera + 1); return true;
	}
	case 'B': {
		if (!gMaler->tb || gOrdner.empty()) { melde("gespeichert", 0); return true; }
		SHCreateDirectoryExW(nullptr, gOrdner.c_str(), nullptr);
		melde("gespeichert", SUCCEEDED(gMaler->speichere(freierName().c_str(), std::max<int>(1, r.right), std::max<int>(1, r.bottom))) ? 1 : 0); return true;
	}
	case 'F': case VK_F11: vollbild(!gVoll); return true;
	case 'H': case VK_F1: melde("hilfe"); return true;
	case VK_ESCAPE: if (gVoll) vollbild(false); else PostMessageW(gFenster, WM_CLOSE, 0, 0); return true;
	}
	return false;
}
static LRESULT CALLBACK proz(HWND f, UINT m, WPARAM w, LPARAM l) {
	static POINT zug{}; static bool zieht = false;
	switch (m) {
	case WM_NEUES_BILD: if (!gStand && gMaler) { MSG weg; while (PeekMessageW(&weg, f, WM_NEUES_BILD, WM_NEUES_BILD, PM_REMOVE)) {} gMaler->ladeBild(); male(); } return 0;
	case WM_FEHLER: melde("fehler", l == LPARAM(MF_E_NO_CAPTURE_DEVICES_AVAILABLE) ? 1 : l == LPARAM(E_ACCESSDENIED) ? 2 : 4); fprintf(stderr, "Kamera: 0x%08lx\n", static_cast<unsigned long>(l)); return 0;
	case WM_KEYDOWN: if (taste(w)) return 0; break;
	case WM_MOUSEWHEEL: { POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; ScreenToClient(f, &p); setzeZoom(gZoom * std::pow(1.2f, GET_WHEEL_DELTA_WPARAM(w) / 120.0f), p.x, p.y); return 0; }
	case WM_LBUTTONDOWN: zug = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; zieht = true; SetCapture(f); return 0;
	case WM_LBUTTONUP: zieht = false; ReleaseCapture(); return 0;
	case WM_LBUTTONDBLCLK: vollbild(!gVoll); return 0;
	case WM_MOUSEMOVE: if (zieht && gMaler->tb) {
		RECT r; GetClientRect(f, &r); float sx, sy; gMaler->spanne(r.right, r.bottom, sx, sy);
		const POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)}; gMx -= float(p.x - zug.x) / r.right * sx; gMy -= float(p.y - zug.y) / r.bottom * sy; zug = p; male();
	} return 0;
	case WM_SIZE: if (gMaler && w != SIZE_MINIMIZED) male(true); return 0;
	case WM_PAINT: ValidateRect(f, nullptr); if (gMaler) male(); return 0;
	case WM_DESTROY: ++gLauf; PostQuitMessage(0); return 0;
	}
	return DefWindowProcW(f, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
	SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	std::wstring titel = L"NVZoom Kamera", test; bool liste = false;
	int n = 0; wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
	for (int i = 1; i < n; ++i) {
		const std::wstring s = a[i]; const bool mehr = i + 1 < n;
		if (s == L"--liste") liste = true;
		else if (s == L"--titel" && mehr) titel = a[++i];
		else if (s == L"--bilder" && mehr) gOrdner = a[++i];
		else if (s == L"--datei" && mehr) gDatei = a[++i];
		else if (s == L"--test" && mehr) test = a[++i];
		else if (s == L"--kamera" && mehr) gKamera = std::max(0, _wtoi(a[++i]));
	}
	LocalFree(a);
	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
	if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) { melde("fehler", 4); return 4; }
	if (liste) {  // nur aufzählen, keine Kamera einschalten
		std::vector<IMFActivate*> l; geraete(l); melde("kameras", double(l.size())); for (auto* x : l) x->Release(); return 0;
	}
	if (!test.empty()) {  // --datei bild.bmp --test ordner: jede Farbe, Drehung und Vergrößerung ohne Fenster als PNG
		HBITMAP h = static_cast<HBITMAP>(LoadImageW(nullptr, gDatei.c_str(), IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION));
		BITMAP m{}; if (!h || !GetObjectW(h, sizeof(m), &m)) return 5;
		BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), m.bmWidth, -m.bmHeight, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
		gBild.b = m.bmWidth; gBild.h = m.bmHeight; gBild.px.resize(size_t(m.bmWidth) * m.bmHeight * 4); gBild.neu = true;
		HDC dc = GetDC(nullptr); GetDIBits(dc, h, 0, UINT(m.bmHeight), gBild.px.data(), &bi, DIB_RGB_COLORS); ReleaseDC(nullptr, dc);
		Maler ma; HRESULT hr = ma.start(nullptr); if (FAILED(hr)) return 6;
		ma.ladeBild();
		for (gFilter = 0; gFilter < kFilter; ++gFilter) { gZoom = 3; ma.speichere((test + L"\\farbe" + std::to_wstring(gFilter) + L".png").c_str(), 960, 540); }
		gFilter = 0; gZoom = 1; for (gDrehung = 0; gDrehung < 4; ++gDrehung) hr = ma.speichere((test + L"\\dreh" + std::to_wstring(gDrehung) + L".png").c_str(), 960, 540);
		melde("test", FAILED(hr)); return FAILED(hr);
	}
	WNDCLASSW k{}; k.lpfnWndProc = proz; k.hInstance = inst; k.lpszClassName = L"NVZoomKamera"; k.hCursor = LoadCursorW(nullptr, IDC_ARROW); k.style = CS_DBLCLKS;
	k.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
	RegisterClassW(&k);
	gFenster = CreateWindowExW(0, k.lpszClassName, titel.c_str(), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1000, 700, nullptr, nullptr, inst, nullptr);
	if (!gFenster) return 1;
	Maler* ma = new Maler;
	if (FAILED(ma->start(gFenster))) { melde("fehler", 3); return 3; }
	gMaler = ma;
	ShowWindow(gFenster, SW_SHOWNORMAL); SetForegroundWindow(gFenster);
	melde("offen", double(reinterpret_cast<intptr_t>(gFenster)));
	starteLeser();
	MSG msg;
	while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
	++gLauf;
	if (gLeser.joinable()) gLeser.join();  // Kamera wirklich aus, bevor das Programm endet
	 delete gMaler; gMaler = nullptr; MFShutdown(); CoUninitialize();
	melde("zu");
	return 0;
}
