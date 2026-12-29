// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Text neu zeichnen: Funktionen der C-Schnittstelle (wird am Ende von lupenmaschine.cpp eingebunden, siehe lupenmaschine.h).

LM_API void lm_setzeTextNeuMitStand(const LmTextLauf* laeufe, int anzahl, uint64_t stand) {
	std::vector<TnLaufDaten> neu;
	if (laeufe && anzahl > 0) {
		neu.reserve(size_t(std::min(anzahl, TN_MAX_LAEUFE)));
		for (int i = 0; i < anzahl && int(neu.size()) < TN_MAX_LAEUFE; i++) {
			const LmTextLauf& l = laeufe[i];
			if (!l.text || !l.schriftart) continue;
			TnLaufDaten d;
			d.x = l.x; d.y = l.y; d.b = l.breite; d.h = l.hoehe; d.grundlinie = l.grundlinie; d.px = l.schriftPx;
			d.gewicht = l.gewicht; d.kursiv = l.kursiv; d.farbe = l.farbe == 0xFFFFFFFFu ? l.farbe : (l.farbe & 0xFFFFFF);
			d.grund = l.grund == 0xFFFFFFFFu ? l.grund : (l.grund & 0xFFFFFF);
			d.art = l.schriftart; d.text = l.text;
			neu.push_back(std::move(d));
		}
	}
	{
		std::lock_guard<std::mutex> g(gTnSperre);
		gTnListe = std::move(neu); gTnListeStand = stand; gTnAnzahl = int(gTnListe.size());
		gTnZaehler++;
	}
	gSchmutz++;
}
LM_API void lm_setzeTextNeu(const LmTextLauf* laeufe, int anzahl) { lm_setzeTextNeuMitStand(laeufe, anzahl, gTnBildGen.load()); }
LM_API uint64_t lm_holeBildStand(void) { const uint64_t g = gTnBildGen.load(); gTnSchnappWunsch = g; return g; }   // merkt sich den Stand fürs Abbild
// Nur nachsehen (Befund B, 09.11.): das Add-on fragt den Stand bei jedem Takt, um Ruhe zu erkennen. Ging das über lm_holeBildStand, wanderte der Abbild-Wunsch während
// eines laufenden Sammelns (Word: ~0,18 s, mehrere Takte) auf einen neueren Stand - das Abbild zum Lesebeginn fehlte, und alle Läufe galten als veraltet.
LM_API uint64_t lm_holeBildStandNur(void) { return gTnBildGen.load(); }
LM_API void lm_setzeSchriftOrdner(const wchar_t* ordner) { std::lock_guard<std::mutex> g(gTnSperre); const std::wstring o = ordner ? ordner : L""; if (o != gTnSchriftOrdner) { gTnSchriftOrdner = o; gTnSchriftOrdnerNr++; } }
LM_API int lm_holeTextNeuGerollt(void) { return gTnGerollt.load(); }
LM_API void lm_setzeTextNeuAn(int an) { gTnAn = an ? 1 : 0; gSchmutz++; }
LM_API void lm_setzeTextNeuFett(int an) { gTnFett = an ? 1 : 0; gSchmutz++; }
LM_API void lm_setzeTextWissen(int an) { gTnWissen = an ? 1 : 0; gSchmutz++; }
LM_API int lm_holeAusschnitt(int* links, int* oben, int* rechts, int* unten) {
	if (links) *links = gTnSicht[0].load();
	if (oben) *oben = gTnSicht[1].load();
	if (rechts) *rechts = gTnSicht[2].load();
	if (unten) *unten = gTnSicht[3].load();
	return gTnSichtGueltig.load();
}
LM_API void lm_holeTextNeuInfo(LmTextNeuInfo* aus) {
	if (!aus) return;
	aus->gesetzt = gTnAnzahl.load(); aus->bereit = gTnInfoBereit.load(); aus->gezeichnet = gTnInfoGezeichnet.load();
	aus->veraltet = gTnInfoVeraltet.load(); aus->abgelehnt = gTnInfoAbgelehnt.load(); aus->durchgangUs = gTnInfoUs.load();
}
LM_API int lm_holeTextNeuGruende(char* puffer, int groesse) {
	if (!puffer || groesse < 1) return 0;
	std::string s; { std::lock_guard<std::mutex> g(gTnGruendeSperre); s = gTnGruende + gTnGestaltInfo + gQsWechselLog; }
	s += "Textwissen (zweifarbig) " + std::string(gTnWissen.load() ? "sammelt" : "aus") + ", Läufe in der Maske " + std::to_string(gTnWissenLaeufe.load()) + "; ";
	s += "Bilder " + std::to_string(gTnBilderGezaehlt.load()) + ", davon ganz ohne Liste " + std::to_string(gTnGanzOhneMeta.load()) + ", Fehler " + std::to_string(gTnGanzFehler.load()) + ", Rechtecke " + std::to_string(gTnRechteckeGesamt.load()) + ", davon ganzer Bildschirm " + std::to_string(gTnGanzRechteck.load());
	const int n = int(std::min<size_t>(s.size(), size_t(groesse - 1)));
	memcpy(puffer, s.data(), size_t(n)); puffer[n] = 0;
	return n;
}
// Unsichtbare Zeitmessung (siehe Maschine::messeTextNeu): CSV (UTF-8) in puffer. Rückgabe 0 = gut.
LM_API int lm_messeTextNeu(char* puffer, int groesse, int B, int H) {
	if (!puffer || groesse < 2 || B < 1280 || H < 720) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	Maschine m; std::string csv;
	const int r = m.messeTextNeu(csv, B, H);
	const size_t n = std::min<size_t>(csv.size(), size_t(groesse - 1)); memcpy(puffer, csv.data(), n); puffer[n] = 0;
	return r;
}
// Unsichtbare Gesamtprobe (siehe Maschine::gesamtProbe): BMP und Bericht im Ordner. Rückgabe: Anzahl nicht erwarteter Stufen, negativ = Fehler beim Aufbau.
LM_API int lm_textNeuProbe(const wchar_t* ordner) {
	if (!ordner) return -1;
	SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CreateDirectoryW(ordner, nullptr);
	Maschine m; std::string bericht;
	const int r = m.gesamtProbe(ordner, bericht);
	HANDLE d = CreateFileW((std::wstring(ordner) + L"\\xfont-bericht.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (d != INVALID_HANDLE_VALUE) { DWORD n; WriteFile(d, "\xEF\xBB\xBF", 3, &n, nullptr); WriteFile(d, bericht.data(), DWORD(bericht.size()), &n, nullptr); CloseHandle(d); }
	return r;
}
// NUR TESTS: schreibt die Felder eines Laufs als Text (UTF-8) in puffer - so prüft man von außen (Python/ctypes), dass die Struktur gleich gelesen wird. Rückgabe: Länge.
LM_API int lm_testTextLauf(const LmTextLauf* l, char* puffer, int groesse) {
	if (!l || !puffer || groesse < 2) return -1;
	char t[200], a[200];
	WideCharToMultiByte(CP_UTF8, 0, l->text ? l->text : L"", -1, t, int(sizeof t), nullptr, nullptr);
	WideCharToMultiByte(CP_UTF8, 0, l->schriftart ? l->schriftart : L"", -1, a, int(sizeof a), nullptr, nullptr);
	t[sizeof t - 1] = 0; a[sizeof a - 1] = 0;
	char b[600];
	const int n = snprintf(b, sizeof b, "x=%d;y=%d;breite=%d;hoehe=%d;grundlinie=%d;schriftPx=%.2f;gewicht=%d;kursiv=%d;farbe=%08X;grund=%08X;schriftart=%s;text=%s",
		l->x, l->y, l->breite, l->hoehe, l->grundlinie, double(l->schriftPx), l->gewicht, l->kursiv, unsigned(l->farbe), unsigned(l->grund), a, t);
	const size_t k = std::min<size_t>(size_t(std::max(n, 0)), size_t(groesse - 1)); memcpy(puffer, b, k); puffer[k] = 0;
	return int(k);
}
