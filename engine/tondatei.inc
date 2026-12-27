// NVZoom - Tondatei (27.12.2026): WAV -> MP3 mit dem Encoder von Windows (Media Foundation, ab Windows 8). Nichts wird mitgeliefert.
// Die Bibliotheken werden erst beim Aufruf geladen: Windows-"N"-Ausgaben haben sie nicht, dort muss die DLL trotzdem starten (Ergebnis dann HRESULT-Fehler, es bleibt die WAV-Datei).
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

namespace ton {
// Die GUIDs stehen hier selbst, damit nicht gegen mfuuid gelinkt werden muss
static const GUID kHaupt   = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};  // MF_MT_MAJOR_TYPE
static const GUID kUnter   = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};  // MF_MT_SUBTYPE
static const GUID kKanaele = {0x37e48bf5, 0x645e, 0x4c5b, {0x89, 0xde, 0xad, 0xa9, 0xe2, 0x9b, 0x69, 0x6a}};  // MF_MT_AUDIO_NUM_CHANNELS
static const GUID kRate    = {0x5faeeae7, 0x0290, 0x4c31, {0x9e, 0x8a, 0xc5, 0x34, 0xf6, 0x8d, 0x9d, 0xba}};  // MF_MT_AUDIO_SAMPLES_PER_SECOND
static const GUID kBytes   = {0x1aab75c8, 0xcfef, 0x451c, {0xab, 0x95, 0xac, 0x03, 0x4b, 0x8e, 0x17, 0x31}};  // MF_MT_AUDIO_AVG_BYTES_PER_SECOND
static const GUID kAudio   = {0x73647561, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};  // MFMediaType_Audio
static const GUID kMp3     = {0x00000055, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};  // MFAudioFormat_MP3

template <class T> struct Zeiger {
	T* p = nullptr;
	~Zeiger() { if (p) p->Release(); }
	T* operator->() const { return p; }
	T** operator&() { return &p; }
};

static HRESULT wavNachMp3(const wchar_t* wav, const wchar_t* mp3, int kbit) {
	HMODULE plat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if (!plat || !rw) return HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND);
	auto start = reinterpret_cast<HRESULT(WINAPI*)(ULONG, DWORD)>(reinterpret_cast<void*>(GetProcAddress(plat, "MFStartup")));
	auto ende = reinterpret_cast<HRESULT(WINAPI*)()>(reinterpret_cast<void*>(GetProcAddress(plat, "MFShutdown")));
	auto typNeu = reinterpret_cast<HRESULT(WINAPI*)(IMFMediaType**)>(reinterpret_cast<void*>(GetProcAddress(plat, "MFCreateMediaType")));
	auto leserNeu = reinterpret_cast<HRESULT(WINAPI*)(LPCWSTR, IMFAttributes*, IMFSourceReader**)>(reinterpret_cast<void*>(GetProcAddress(rw, "MFCreateSourceReaderFromURL")));
	auto schreiberNeu = reinterpret_cast<HRESULT(WINAPI*)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**)>(reinterpret_cast<void*>(GetProcAddress(rw, "MFCreateSinkWriterFromURL")));
	if (!start || !ende || !typNeu || !leserNeu || !schreiberNeu) return E_NOTIMPL;
	HRESULT hr = start(MF_VERSION, MFSTARTUP_LITE);
	if (FAILED(hr)) return hr;
	{
		Zeiger<IMFSourceReader> leser; Zeiger<IMFSinkWriter> schreiber; Zeiger<IMFMediaType> quelle, ziel;
		DWORD strom = 0;
		UINT32 rate = 0, kanaele = 0;
		const DWORD ton1 = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
		if (SUCCEEDED(hr)) hr = leserNeu(wav, nullptr, &leser);
		if (SUCCEEDED(hr)) hr = leser->GetCurrentMediaType(ton1, &quelle);
		if (SUCCEEDED(hr)) hr = quelle->GetUINT32(kRate, &rate);
		if (SUCCEEDED(hr)) hr = quelle->GetUINT32(kKanaele, &kanaele);
		if (SUCCEEDED(hr)) hr = typNeu(&ziel);
		if (SUCCEEDED(hr)) hr = ziel->SetGUID(kHaupt, kAudio);
		if (SUCCEEDED(hr)) hr = ziel->SetGUID(kUnter, kMp3);
		if (SUCCEEDED(hr)) hr = ziel->SetUINT32(kKanaele, kanaele);
		if (SUCCEEDED(hr)) hr = ziel->SetUINT32(kRate, rate);
		if (SUCCEEDED(hr)) hr = ziel->SetUINT32(kBytes, static_cast<UINT32>(kbit) * 125);
		if (SUCCEEDED(hr)) hr = schreiberNeu(mp3, nullptr, nullptr, &schreiber);
		if (SUCCEEDED(hr)) hr = schreiber->AddStream(ziel.p, &strom);
		if (SUCCEEDED(hr)) hr = schreiber->SetInputMediaType(strom, quelle.p, nullptr);
		if (SUCCEEDED(hr)) hr = schreiber->BeginWriting();
		while (SUCCEEDED(hr)) {
			DWORD zeichen = 0; LONGLONG zeit = 0; Zeiger<IMFSample> stueck;
			hr = leser->ReadSample(ton1, 0, nullptr, &zeichen, &zeit, &stueck);
			if (FAILED(hr) || (zeichen & MF_SOURCE_READERF_ENDOFSTREAM)) break;
			if (stueck.p) hr = schreiber->WriteSample(strom, stueck.p);
		}
		if (SUCCEEDED(hr)) hr = schreiber->Finalize();
	}
	ende();
	return hr;
}
}  // namespace ton

// Der aufrufende Faden hat COM schon eingerichtet (das Add-on spricht dort mit SAPI)
LM_API int lm_wavNachMp3(const wchar_t* wav, const wchar_t* mp3, int kbit) { return wav && mp3 ? ton::wavNachMp3(wav, mp3, kbit) : E_POINTER; }
