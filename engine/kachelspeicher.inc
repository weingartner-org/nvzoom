// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
	// ---------- Ausgabe-Kachelspeicher (Neubau Kern, 27.11.2026; Bauplan probe/bauplan-neubau-kern.md Abschnitt 2.1) ----------
	// Wird in die Klasse Maschine eingebunden (wie textneu-maschine.inc).
	//
	// Das fertige psLupe-Ergebnis (Glättung + Filter + Farbanpassung, OHNE Zeiger/Rahmen/Marken/Lesezeile) wird in AUSGABE-Koordinaten gespeichert:
	// Kacheln KT x KT, Gitter fest an quelle * zoom (Kachel (kx, ky) zeigt die Ausgabe-Pixel [kx*KT, (kx+1)*KT) des ganzen vergrößerten Bildschirms).
	// Der Ansichtsursprung wird auf das Ausgabe-Raster gerundet (ox * zoom ganzzahlig) - dann ist jede Verschiebung der Ansicht eine reine Kopie.
	// Speicher = eine Ring-Textur (mRingNX x mRingNY Kacheln, je Achse 2 Kacheln mehr als die Ansicht braucht): Kachel (kx, ky) liegt immer im Platz
	// (kx mod NX, ky mod NY). Die Ansicht ist im Ring ein Rechteck, das höchstens an zwei Kanten umbricht: Zusammensetzen = höchstens 4 Kopien
	// (CopySubresourceRegion in den Bildpuffer, kein Shader). Gerechnet wird eine Kachel mit psLupe in ihren Platz; weil das Gitter im Ring nur eine
	// Verschiebung um ganze Ringbreiten ist, ist der Ursprung für alle Plätze eines "Ring-Viertels" gleich.
	// Ungültig werden nur Kacheln, die Änderungs-Rechtecke der Erfassung (+ Einflussrand) berühren; jede Änderung einer Eingabe von psLupe
	// (Zoom, Glättung, Filter, Farben, Ausnahmen, Textwissen, Foto-Maske, Shader-Fassung ...) erhöht die Generation (= alles ungültig).
	// Je Bild rechnet die Grafikkarte nur so viele ungültige Kacheln scharf, wie ins Zeitbudget passen (am Aufmerksamkeitspunkt zuerst); die übrigen
	// sichtbaren bekommen in diesem Bild das billige Ergebnis (bikubisch, direkt in die Ausgabe) - nie ein altes Bild.
	// Die Vorstufen von kantenscharf werden auf dem Kachelweg nur dort gerechnet, wo eine Kachel sie braucht (Blöcke von KB Quellpixeln, siehe vorstufeFuerKacheln).
	// 29.11.2026: laufend erst ab der 3. Änderung in Folge (vorher ab der 2.). Ein getippter Buchstabe ändert die Stelle in zwei Bildern nacheinander
	// (Buchstabe, dann Schreibmarke) - das galt als "laufend" und blieb ~100 ms absichtlich weich: "bei jeder Eingabe kurz verschwommen, dann scharf" (Rückmeldung).
	static constexpr int KACHEL_LAEUFT_SERIE = 3;
	static constexpr double KACHEL_RUHE_MS = 100.0;
	static constexpr uint32_t KACHEL_RUHE_BILDER = 6;   // teure erste Kachel erst, wenn ihr Inhalt so viele Bilder still stand (siehe kachelweg)
	// 14.12.2026 (schneller scharf): Gegenprobe/Messung FREIELUPE_SCHARF_ALT=1 = Verhalten bis 0.2.26 (feste 6 Bilder Ruhe, Zoom 150 ms halten)
	const bool mScharfAlt = GetEnvironmentVariableW(L"FREIELUPE_SCHARF_ALT", nullptr, 0) > 0;
	// Ruhezeit nach der letzten Änderung, bis eine "laufende" Kachel scharf gerechnet wird. Passt sich der beobachteten Lücke an: Läuft der Inhalt in jedem Bild (Scrollen,
	// 60 Bilder/s, Lücke 1), reichen 4 Bilder (die Serie reißt bei Lücken über 3 ohnehin ab, 4 fängt also jede Fortsetzung); Lücke 2 (30-fps-Video) 5, Lücke 3 wie bisher 6.
	// Nie mehr als vorher (6), nie weniger als 4.
	static uint32_t kachelRuheBilder(uint32_t luecke, bool alt) { return alt ? KACHEL_RUHE_BILDER : std::min<uint32_t>(KACHEL_RUHE_BILDER, std::max<uint32_t>(4, 2 * luecke + 1)); }
	// "Laufender" Inhalt einer Kachel (siehe kachelweg): mindestens KACHEL_LAEUFT_SERIE Änderungen in Folge und die letzte noch nicht ruhe Bilder her
	static bool kachelLaeuft(int serie, uint32_t bildNr, uint32_t geaendert, uint32_t geaendertVorher, bool alt) {
		return serie >= KACHEL_LAEUFT_SERIE && bildNr - geaendert < kachelRuheBilder(geaendert - geaendertVorher, alt);
	}
	// 17.12.2026 (Tippen schmiert): die Serie zählt GEZEICHNETE Bilder, und zwischen zwei Tasten zeichnet die Lupe keine - drei Änderungen in Folge waren beim
	// Schreiben darum schnell beisammen (Buchstabe, Schreibmarke, nächster Buchstabe) und das Wort blieb weich, bis man aufhörte. Kleine Änderungen (höchstens
	// KACHEL_KLEIN_PX Quellpixel im ganzen Bild) gelten deshalb erst als laufend, wenn sie KACHEL_KLEIN_DAUER_MS lang ohne Pause über KACHEL_KLEIN_LUECKE_MS
	// kommen. Große Änderungen (Scrollen, Video) wie bisher. Gegenprobe: FREIELUPE_TIPP_ALT=1 = Verhalten bis 0.2.29.
	static constexpr long long KACHEL_KLEIN_PX = 24000;
	static constexpr double KACHEL_KLEIN_LUECKE_MS = 75.0, KACHEL_KLEIN_DAUER_MS = 300.0;
	const bool mTippAlt = GetEnvironmentVariableW(L"FREIELUPE_TIPP_ALT", nullptr, 0) > 0;
	static int kachelSerie(int serie, uint32_t bilderSeit, double msSeit, bool erste, bool klein) {
		if (erste || bilderSeit > 3 || (klein && msSeit > KACHEL_KLEIN_LUECKE_MS)) return 1;
		return std::min(serie + 1, 1000);
	}
	static bool kachelLaeuftKlein(int serie, uint32_t bildNr, uint32_t geaendert, uint32_t geaendertVorher, bool alt, bool klein, double serieMs) {
		return kachelLaeuft(serie, bildNr, geaendert, geaendertVorher, alt) && (!klein || serieMs >= KACHEL_KLEIN_DAUER_MS);
	}
	// Wie lange nach dem letzten Zoomwechsel das Bild direkt billig bleibt (ms). Folgt der Wechsel einem anderen binnen 250 ms (Mausrad-Folge, Tastenwiederholung, Gleiten),
	// bleibt es bei 150 ms, damit der Speicher nicht für jeden Schritt neu angelegt wird. Ein einzelner Sprung braucht nur 24 ms (~2 Bilder, bis der neue Zoom überall steht).
	static double zoomHaltenMs(double lueckeMs, bool alt) { return (alt || lueckeMs < 250.0) ? 150.0 : 24.0; }
	static constexpr int KT = 128;           // Kachelgröße (Ausgabe-Pixel). Bauplan: 256 - 128 rechnet am Ansichtsrand nur halb so viel umsonst und macht die
	                                         // Ungültig-Fläche bei kleinen Änderungen (Schreibmarke, ein Buchstabe) viermal kleiner; das Zusammensetzen kostet gleich viel.
	static constexpr int KB = 16;            // Block der Vorstufen-Gültigkeit (Quellpixel; das Gebiet liegt auf 16er-Raster)
	// geaendert: Bild der letzten Inhaltsänderung (Änderungs-Rechteck).
	// alt (29.11.2026, Flackern): der Ring hält für diese Kachel noch ein scharfes Bild vom Inhalt VOR den Änderungen in aend (Quellpixel, höchstens KACHEL_AEND).
	// Bis die Kachel neu gerechnet ist, bleibt dieses Bild stehen; billig (weich) wird nur über den geänderten Stellen gezeichnet - vorher wurde die ganze Kachel
	// weich, und weil eine kleine Änderung (blinkende Schreibmarke, ein Buchstabe) wegen des Einflussrands ~25 Kacheln trifft, blinkte ein großes Feld weich-scharf.
	static constexpr int KACHEL_AEND = 4;
	static constexpr int KACHEL_SMART_RAND = 136;   // Einflussrand einer Änderung auf die Foto-Maske der smarten Invertierung (Quellpixel, siehe kachelweg)
	// Stand der Foto-Maske für den Kachelschlüssel: steigt nur, wenn sich die Maske auch FERN der Änderungs-Rechtecke ändern kann (neue Füllmaske des Löcherfüllens,
	// erste Maske, verspätet nachgerechnete Maske bei "selten" des Leistungswächters). Vorher stand hier die Rechenzeit der Maske: jede Änderung irgendwo auf dem
	// Bildschirm (Uhr, drehendes Symbol in einem anderen Fenster) machte bei smart invertiert den ganzen Speicher ungültig - die Kacheln wurden im Zeitbudget
	// neu gerechnet, der Rest billig: ein ständiger Wechsel weich/scharf (Flimmern, 11.12.2026).
	uint64_t mFotoVersion = 1;
	bool mFotoVerzoegert = false;
	struct KPlatz { int kx = INT_MIN, ky = INT_MIN; uint32_t gen = 0; bool gueltig = false; uint32_t seit = 0; uint32_t geaendert = 0, geaendertVorher = 0; int serie = 0;   // serie: Änderungen in Folge mit höchstens 3 Bildern Abstand
		bool alt = false; int nAend = 0; RECT aend[KACHEL_AEND] = {};
		bool klein = false; double geaendertMs = 0, serieSeitMs = 0;   // klein: die ganze Serie bestand aus kleinen Änderungen; Zeiten der letzten Änderung und des Serienbeginns
		uint32_t geom = 0;   // 20.12.2026: Lage-Generation, mit der das Bild im Ring gerechnet wurde (gleich = das alte Bild passt noch pixelgenau an seinen Platz)
		bool weichFest = false, nieScharf = false;   // 25.12.2026: die weichen Stellen (aend) stehen schon weich gezeichnet im Ring; nieScharf: die Kachel hatte noch nie ein scharfes Bild
		uint32_t direktBild = 0; };   // 21.12.2026: letztes Bild, in dem eine Änderung die Kachel SELBST traf (Einflussrand ohne den Zuschlag der smarten Invertierung)
	static void aendMerken(KPlatz& p, const RECT& d) {
		p.weichFest = false;
		auto vereint = [](const RECT& a, const RECT& b) { return RECT{ std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom) }; };
		auto flaeche = [](const RECT& a) { return (long long)(a.right - a.left) * (a.bottom - a.top); };
		for (int i = 0; i < p.nAend; i++) if (p.aend[i].left <= d.left && p.aend[i].top <= d.top && p.aend[i].right >= d.right && p.aend[i].bottom >= d.bottom) return;   // schon enthalten (Schreibmarke blinkt an derselben Stelle)
		if (p.nAend < KACHEL_AEND) { p.aend[p.nAend++] = d; return; }
		int best = 0; long long zuwachs = LLONG_MAX;   // voll: mit dem Rechteck vereinen, das dabei am wenigsten wächst
		for (int i = 0; i < p.nAend; i++) { const long long z = flaeche(vereint(p.aend[i], d)) - flaeche(p.aend[i]); if (z < zuwachs) { zuwachs = z; best = i; } }
		p.aend[best] = vereint(p.aend[best], d);
	}
	// Gegenprobe/Messung: Verhalten vor dem 29.11. (FREIELUPE_VOR_29NOV=1: ganze ungültige Kacheln billig, Bilder ohne Rechtecke = alles geändert)
	const bool mVor29Nov = GetEnvironmentVariableW(L"FREIELUPE_VOR_29NOV", nullptr, 0) > 0;
	bool mTestAltBillig = mVor29Nov;   // Selbsttest (Gegenprobe) bzw. FREIELUPE_VOR_29NOV: ungültige Kacheln ganz billig, auch wenn ein scharfes Bild bereitliegt
	// 11.12.2026: Gegenproben/Messung (FREIELUPE_VOR_11DEZ=1 = Stand 0.2.25): billiges Bild ohne Säume entfernen; smarte Invertierung: jede neue Foto-Maske macht den ganzen Speicher ungültig
	const bool mVor11Dez = GetEnvironmentVariableW(L"FREIELUPE_VOR_11DEZ", nullptr, 0) > 0;
	bool mTestBilligSaeume = mVor11Dez;
	bool mTestFotoGenAlt = mVor11Dez;
	bool mTestKleinAlt = mVor11Dez;   // smarte Invertierung ohne die Regel "kleines Objekt ganz" (Löcherfüllen, fuellRechnen)
	ID3D11Texture2D* mRing = nullptr; ID3D11RenderTargetView* mRingZiel = nullptr; int mRingNX = 0, mRingNY = 0;
	std::vector<KPlatz> mRingPlatz;
	uint32_t mRingGen = 1; uint64_t mRingSchl = 0; float mRingZoom = 0; float mRingRand = 8;
	// 20.12.2026 (Videos eines Nutzers, 0.2.31: "stellt ständig neu scharf"): jede neue Generation machte ALLE Kacheln billig (bikubisch), bis das Zeitbudget sie über
	// mehrere Bilder wieder scharf gerechnet hatte - auf schwacher Grafik ein sichtbares Weich-scharf-Pumpen. Jetzt gilt "nie weicher als vorher": eine Kachel behält ihr
	// altes scharfes Bild (wie bei Teiländerungen, KPlatz.alt), solange es noch pixelgenau an seinen Platz passt (gleiche Lage-Generation mRingGeom: gleicher Zoom,
	// gleicher Bildschirm, Ring nicht neu, Inhalt nicht unbekannt) - weich nur dort, wo sich wirklich Pixel geändert haben. Gegenprobe/Messung FREIELUPE_VOR_20DEZ=1.
	uint32_t mRingGeom = 1; uint64_t mRingGeomSchl = 0;
	const bool mVor20Dez = GetEnvironmentVariableW(L"FREIELUPE_VOR_20DEZ", nullptr, 0) > 0;
	bool mTestGenAlt = mVor20Dez;            // neue Generation = alle Kacheln billig (Stand bis 0.2.31)
	bool mTestVgSofort = mVor20Dez;          // Änderungsprüfung ohne Antwort in der Wartezeit = sofort "geändert" (Stand bis 0.2.31)
	bool mTestErfassungAlt = mVor20Dez;      // neue Erfassung = ganzer Bildschirm geändert, ohne Vergleich mit der Kopie (Stand bis 0.2.31)
	// 21.12.2026 (Fotos Johannes: "Text zur Hälfte unscharf, bleibt unscharf", smart invertiert): zwei Wege zu dauerhaft weichen Kacheln neben laufendem Inhalt
	// (Animation, bewegter Farbverlauf der Windows-Suche) - (1) eine Kachel mit altem scharfem Bild merkte sich die Änderungs-Rechtecke UNBESCHNITTEN; waren es mehr
	// als KACHEL_AEND, wurden sie vereint, und ein Rechteck links plus eines rechts der Kachel ergab eines QUER über die Kachel -> ganze Kachel weich, obwohl in ihr
	// nichts geändert war. (2) der Einflussrand der smarten Invertierung (KACHEL_SMART_RAND, ~5 Kacheln bei Zoom 4) machte auch weich gezeichnete Kacheln ohne eigene
	// Änderung "laufend": sie wurden nie scharf gerechnet, solange die Animation daneben lief. Gegenprobe/Messung FREIELUPE_VOR_21DEZ=1.
	const bool mVor21Dez = GetEnvironmentVariableW(L"FREIELUPE_VOR_21DEZ", nullptr, 0) > 0;
	bool mTestRandAlt = mVor21Dez;
	float mRingRandDirekt = 8;   // Einflussrand ohne den Zuschlag der smarten Invertierung (Quellpixel)
	bool mTestVgZuSpaetErzwingen = false;    // nur Selbsttest: die Prüfung bekommt nie rechtzeitig eine Antwort (wie eine voll ausgelastete schwache Grafik)
	// Grund der letzten Generation (Takt-Protokoll): Teile des Schlüssels vom letzten Wechsel, um zu sagen, WAS sich geändert hat
	Konstanten mRingSchlK{}; uint64_t mRingSchlE[6] = {}; uintptr_t mRingSchlPs = 0;
	bool mRingKaputt = false;                // Ring ließ sich nicht anlegen: direkter Weg
	int mKachelModus = 0;                    // vom Aufrufer je Bild: 0 direkt (volle Qualität), 1 direkt billig (Zoom ändert sich), 2 Kachelspeicher
	bool mKachelnOffen = false;              // im letzten Bild blieben sichtbare Kacheln ungerechnet (billig oder mit altem Bild): bald wieder zeichnen
	int mKachelnBillig = 0; long long mKachelnBilligFlaeche = 0;   // im letzten Bild: Kacheln mit weich gezeichneten Stellen, deren Fläche (Ausgabe-Pixel)
	uint32_t mBildNr = 1;
	// Zeitbudget: Kosten je Kachel aus GPU-Zeitstempeln (gleitend); fehlen sie, regelt die Kachelzahl nach den Present-Abständen
	double mKachelKosten = -1, mKachelKostenMs = -1.0e12, mVorstufeKosten = -1, mVorstufeKostenMs = -1.0e12; float mKachelFaktor = 1.0f; int mKachelGerechnet = 0; bool mKachelBegrenzt = false;
	ID3D11Query* mQK0[4] = {}; ID3D11Query* mQKM[4] = {}; ID3D11Query* mQK1[4] = {}; int mQKAnzahl[4] = {}; double mQVFlaeche[4] = {};
	LARGE_INTEGER mKachelLetztesPresent{};
	// Vorstufen-Blöcke (Kachelweg): Block gültig, wenn sein Eintrag == mKlarGen
	std::vector<uint32_t> mKlarBlock; int mKlarBlockNX = 0, mKlarBlockNY = 0; uint32_t mKlarGen = 1;
	// Nur Selbsttest: feste Kachelzahl je Bild (0 = Budget)
	int mTestKachelN = 0;
	bool mTestGebietWieKachel = false;   // nur Selbsttest: der direkte Weg rechnet die Vorstufen im selben Gebiet wie der Kachelweg (Vergleich ohne Gebiets-Rundung)
	bool mTestGanzKopieren = GetEnvironmentVariableW(L"FREIELUPE_GANZ_KOPIEREN", nullptr, 0) > 0;   // Messung/Notfall: Erfassung immer ganz kopieren
	bool mKopieNeu = true;   // Kopie des Bildschirms neu angelegt bzw. neue Erfassung: nächstes Bild ganz kopieren
	bool mKopieInhalt = false;   // 20.12.2026: die Kopie hält ein echtes Bild des Bildschirms (nach neuer Erfassung kann das neue Bild damit verglichen werden)
	// Feiner Zeitgeber (ab Windows 10 1803 echte 1-ms-Schritte, ohne die Systemuhr umzustellen); fehlt er: Sleep(1)
	const bool mFeinWarten = GetEnvironmentVariableW(L"FREIELUPE_FEIN_WARTEN", nullptr, 0) > 0;   // Versuch: in Bewegung 1 ms fein warten statt AcquireNextFrame(2)
	void feinWarten(int mikro) {
		static HANDLE uhr = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
		if (uhr) { LARGE_INTEGER f; f.QuadPart = -10LL * mikro; if (SetWaitableTimer(uhr, &f, 0, nullptr, nullptr, FALSE)) { WaitForSingleObject(uhr, 20); return; } }
		Sleep(1);
	}
	const bool mTestVgVollWarten = GetEnvironmentVariableW(L"FREIELUPE_VG_VOLL_WARTEN", nullptr, 0) > 0;   // Gegenprobe: auf die Änderungsprüfung die ganze Zeit wach warten (bis 0.2.36)
	const bool mTestNieWarten = GetEnvironmentVariableW(L"FREIELUPE_NIE_WARTEN", nullptr, 0) > 0;   // nur Fehlersuche: AcquireNextFrame nie blockieren
	// Takt (Neubau Kern): Wartbares der Flip-Kette (nullptr = Treiber kann es nicht / Blt-Kette), Flags der Kette (für ResizeBuffers)
	HANDLE mWartbar = nullptr; UINT mKettenFlags = 0; bool mGeradePresent = false;
	ULONGLONG mNebenarbeitMs = 0; uint32_t mNebenSchmutz = 0;   // Nebenarbeit im Zeichenfaden höchstens alle 100 ms
	float mZoomZuletzt = -1; double mZoomGeaendertMs = -1.0e12, mZoomLueckeMs = 1.0e12;   // Zoom-Animation: direkt billig, bis der Zoom 150 ms ruht

public:
	static int kDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
	static int kMod(int a, int b) { const int m = a % b; return m < 0 ? m + b : m; }
	// Zerlegt die Spanne [g0, g0 + n) (n <= L) im Ring der Länge L in höchstens zwei Stücke: je { Start im Ring, Länge, Versatz im Ziel }. Rückgabe: Anzahl.
	static int ringStuecke(int g0, int n, int L, int aus[2][3]) {
		const int s = kMod(g0, L);
		if (s + n <= L) { aus[0][0] = s; aus[0][1] = n; aus[0][2] = 0; return 1; }
		aus[0][0] = s; aus[0][1] = L - s; aus[0][2] = 0;
		aus[1][0] = 0; aus[1][1] = n - (L - s); aus[1][2] = L - s;
		return 2;
	}
private:

	void klarUngueltig() { mKlarGueltig = false; mKlarGen++; if (mKlarGen == 0) mKlarGen = 1; }

	void ringFreigeben() { freigeben(mRingZiel); freigeben(mRing); mRingNX = mRingNY = 0; mRingPlatz.clear(); mRingGen++; mRingGeom++; mTaktJetzt.ungueltigGrund |= 32; }

	// Ring passend zur Ausgabe anlegen. Größe: je Achse ceil(Ausgabe / KT) + 2 Kacheln (die Ansicht berührt höchstens ceil + 1 davon).
	bool ringSicher() {
		if (mRingKaputt) return false;
		const int nx = (mAusB + KT - 1) / KT + 2, ny = (mAusH + KT - 1) / KT + 2;
		if (mRing && nx == mRingNX && ny == mRingNY) return true;
		ringFreigeben();
		D3D11_TEXTURE2D_DESC td{}; td.Width = UINT(nx * KT); td.Height = UINT(ny * KT); td.MipLevels = 1; td.ArraySize = 1;
		td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;   // gleiches Format wie der Bildpuffer (Kopie)
		const UINT grenze = mFeatureLevel >= D3D_FEATURE_LEVEL_11_0 ? 16384u : 8192u;
		if (td.Width > grenze || td.Height > grenze || FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mRing)) || FAILED(mGeraet->CreateRenderTargetView(mRing, nullptr, &mRingZiel))) {
			freigeben(mRingZiel); freigeben(mRing); mRingKaputt = true; return false;
		}
		mRingNX = nx; mRingNY = ny; mRingPlatz.assign(size_t(nx) * ny, KPlatz{});
		return true;
	}

	// Änderungs-Rechtecke der Erfassung (Quellpixel): berührte Kacheln ungültig. alles = ganzer Bildschirm (Generation).
	void kachelnSchmutz(const std::vector<RECT>& r, bool alles) {
		if (mRingPlatz.empty()) return;
		if (alles) { mRingGen++; mRingGeom++; mTaktJetzt.ungueltigGrund |= 16; return; }   // Inhalt unbekannt: auch kein altes Bild behalten
		if (r.empty() || mRingZoom <= 0) return;
		const float z = mRingZoom, m = mRingRand;
		long long flaeche = 0;
		for (const RECT& d : r) flaeche += (long long)(d.right - d.left) * (d.bottom - d.top);
		const bool klein = !mTippAlt && flaeche <= KACHEL_KLEIN_PX;
		const double jetztMs = zeitMs();
		for (KPlatz& p : mRingPlatz) {
			if (p.kx == INT_MIN || (p.gen != mRingGen && (mTestGenAlt || p.geom != mRingGeom))) continue;   // auch ungültige Kacheln: ihr Inhalt-Alter (geaendert) zählt für die Ruheregel
			// (20.12.2026: auch Kacheln einer älteren Generation mit passendem Bild - sie behalten es im nächsten Bild, die Änderung muss dort weich gezeichnet werden)
			// Quell-Rechteck der Kachel
			const float l = float(p.kx) * KT / z, o = float(p.ky) * KT / z, re = float(p.kx + 1) * KT / z, u = float(p.ky + 1) * KT / z;
			bool getroffen = false;
			const float md = mRingRandDirekt;
			for (const RECT& d : r) {
				if (!(float(d.right) + m > l && float(d.left) - m < re && float(d.bottom) + m > o && float(d.top) - m < u)) continue;
				if (float(d.right) + md > l && float(d.left) - md < re && float(d.bottom) + md > o && float(d.top) - md < u) p.direktBild = mBildNr;
				if (!getroffen) {
					getroffen = true;
					if (p.gueltig) { p.gueltig = false; p.seit = mBildNr; p.alt = true; p.nAend = 0; p.weichFest = p.nieScharf = false; }
					if (p.geaendert != mBildNr) {
						p.serie = kachelSerie(p.serie, mBildNr - p.geaendert, jetztMs - p.geaendertMs, p.geaendert == 0, klein);
						if (p.serie == 1) { p.serieSeitMs = jetztMs; p.klein = klein; } else p.klein = p.klein && klein;
						p.geaendertVorher = p.geaendert; p.geaendert = mBildNr; p.geaendertMs = jetztMs;
					} else p.klein = p.klein && klein;
					mInhaltGeaendertMs = zeitMs();
				}
				if (p.alt) {   // jedes Rechteck, das die Kachel samt Einflussrand berührt
					if (mTestRandAlt) { aendMerken(p, d); continue; }
					// nur der Teil IN der Kachel (+ 3 Quellpixel, so weit reicht die weiche Zeichnung, siehe fussabdruck) - Teile außerhalb zeichnet fussabdruck ohnehin
					// nicht, sie ließen aber beim Vereinen ein Rechteck quer über die Kachel entstehen
					const RECT c{ std::max<LONG>(d.left, LONG(std::floor(l)) - 3), std::max<LONG>(d.top, LONG(std::floor(o)) - 3), std::min<LONG>(d.right, LONG(std::ceil(re)) + 3), std::min<LONG>(d.bottom, LONG(std::ceil(u)) + 3) };
					if (c.right > c.left && c.bottom > c.top) aendMerken(p, c);
				}
			}
		}
	}

	// 22.12.2026: Stellen, über die die Grafikkarte zu lange keine Auskunft gab: Kacheln im Hintergrund neu rechnen, ihr scharfes Bild bleibt bis dahin ganz stehen (nichts weich).
	void kachelnStill(const std::vector<RECT>& r) {
		if (mRingPlatz.empty() || r.empty() || mRingZoom <= 0) return;
		const float z = mRingZoom, m = mRingRand;
		for (KPlatz& p : mRingPlatz) {
			if (p.kx == INT_MIN || !p.gueltig || p.gen != mRingGen) continue;   // schon ungültige rechnen ohnehin mit den neuen Pixeln
			const float l = float(p.kx) * KT / z, o = float(p.ky) * KT / z, re = float(p.kx + 1) * KT / z, u = float(p.ky + 1) * KT / z;
			for (const RECT& d : r) if (float(d.right) + m > l && float(d.left) - m < re && float(d.bottom) + m > o && float(d.top) - m < u) { p.gueltig = false; p.seit = mBildNr; p.alt = true; p.nAend = 0; p.weichFest = p.nieScharf = false; break; }
		}
	}

	// Schlüssel aller Eingaben von psLupe, die nicht von der Lage der Ansicht abhängen. Ändert er sich, ist der ganze Speicher ungültig.
	uint64_t kachelSchluessel(const Konstanten& k, ID3D11PixelShader* ps, bool wissenAn) const {
		Konstanten s; uint64_t extra[6];
		kachelSchluesselTeile(k, wissenAn, s, extra);
		uint64_t h = fnv64(&s, sizeof s);
		const uintptr_t pz = reinterpret_cast<uintptr_t>(ps);
		h = fnv64(&pz, sizeof pz, h);
		return fnv64(extra, sizeof extra, h);
	}
	// Lage-Schlüssel: passt ein altes Kachelbild noch pixelgenau an seinen Platz? (Zoom, Bildschirm, Größe der Quelle)
	uint64_t kachelLageSchluessel(float z) const {
		const int64_t w[4] = { int64_t(std::lround(double(z) * 1.0e6)), int64_t(mBildschirm.left) ^ (int64_t(mBildschirm.top) << 32), int64_t(mBreite) ^ (int64_t(mHoehe) << 32), int64_t(mScheinNr) };
		return fnv64(w, sizeof w);
	}
	// Takt-Protokoll: welcher Teil des Schlüssels hat sich geändert? Bits 1 Shader, 2 Konstanten, 4 Zusatz; feld = Byte-Versatz in Konstanten bzw. 1000 + Nummer des Zusatzes
	int kachelSchluesselGrund(const Konstanten& k, ID3D11PixelShader* ps, bool wissenAn, int& feld) {
		Konstanten s; uint64_t extra[6];
		kachelSchluesselTeile(k, wissenAn, s, extra);
		const uintptr_t pz = reinterpret_cast<uintptr_t>(ps);
		int g = 0; feld = -1;
		if (pz != mRingSchlPs) g |= 1;
		const uint32_t* a = reinterpret_cast<const uint32_t*>(&s); const uint32_t* b = reinterpret_cast<const uint32_t*>(&mRingSchlK);
		for (size_t i = 0; i < sizeof(Konstanten) / 4; i++) if (a[i] != b[i]) { g |= 2; feld = int(i * 4); break; }
		for (int i = 0; i < 6; i++) if (extra[i] != mRingSchlE[i]) { g |= 4; if (feld < 0) feld = 1000 + i; break; }
		mRingSchlK = s; memcpy(mRingSchlE, extra, sizeof extra); mRingSchlPs = pz;
		return g;
	}
	void kachelSchluesselTeile(const Konstanten& k, bool wissenAn, Konstanten& s, uint64_t extra[6]) const {
		s = k;
		// Lage der Ansicht und reine Überlagerungen (Zeiger, Rahmen, Marke, Finder, Lokator, Wort, Einfrieren, Übersicht, Linse) zählen nicht
		s.ursprungX = s.ursprungY = 0; s.zx = s.zy = s.zb = s.zh = 0;
		s.rahmenL = s.rahmenO = s.rahmenR = s.rahmenU = 0; s.rahmenFR = s.rahmenFG = s.rahmenFB = s.rahmenDicke = 0; s.rahmenArt = s.rahmenDeck = 0;
		s.ausB = s.ausH = 0; s.regOx = s.regOy = s.regGx = s.regGy = 0; s.srPush = s.srLam = s.srBlur = s.srEps = 0; s.srGrau = s.srBinGlatt = s.srBinLam = s.srBinPush = 0;
		s.zfR = s.zfG = s.zfB = s.zfAktiv = s.zrR = s.zrG = s.zrB = s.zrPad = 0; s.zfForm = s.zfMass = s.zfZeit = s.zfPad1 = s.zfHotX = s.zfHotY = s.zfHx = s.zfHy = 0;   // Vektorzeiger (zeigerform.inc): Zeit läuft je Bild
		s.markeL = s.markeO = s.markeR = s.markeU = s.markeFR = s.markeFG = s.markeFB = s.markeDicke = s.markeArt = 0;
		s.finderP = s.finderMx = s.finderMy = s.finderRaussen = s.finderRinnen = 0;
		s.linseD = s.linseR = s.linseG = s.linseB = 0; s.uebL = s.uebO = s.uebR = s.uebU = s.uebD = s.uebFR = s.uebFG = s.uebFB = 0;
		s.zlArt = s.zlGroesse = s.zlDeckkraft = s.zlPad = s.zlR = s.zlG = s.zlB = s.zlPad2 = s.zlMx = s.zlMy = s.zlPad3 = s.zlPad4 = 0;
		s.wortL = s.wortO = s.wortR = s.wortU = s.wortFR = s.wortFG = s.wortFB = s.wortDeckkraft = s.wortArt = s.wortDicke = s.wortPad1 = s.wortPad2 = 0;
		s.einfKl = s.einfKo = s.einfKr = s.einfKu = s.einfCl = s.einfCo = s.einfCr = s.einfCu = s.einfFR = s.einfFG = s.einfFB = s.einfDicke = 0;
		s.einfNr = s.einfSkala = s.einfZeilen = s.einfTrenn = s.einfUeberl = s.einfUeberlDicke = 0;
		for (int i = s.ausnAnzahl * 4; i < 17 * 4; i++) s.ausn[i] = 0;
		extra[0] = wissenAn ? mWSig : 0ull; extra[1] = k.filter == 4 ? (mTestFotoGenAlt ? uint64_t(mFotoBerechnetMs * 1000.0) : mFotoVersion) : 0ull;
		extra[2] = uint64_t(mBildschirm.left) ^ (uint64_t(mBildschirm.top) << 32); extra[3] = uint64_t(mBreite) ^ (uint64_t(mHoehe) << 32);
		extra[4] = uint64_t(mKsBereit ? 1 : 0) | (uint64_t(mLupeStufe) << 8); extra[5] = uint64_t(mKopie ? 1 : 0);
	}

	// Gebiet der Vorstufen auf dem Kachelweg: muss alle sichtbaren Kacheln samt Einflussrand decken (Größe hängt nur von Zoom und Ausgabe ab).
	// Wandert es, sind alle Vorstufen-Blöcke ungültig - die gespeicherten Kacheln bleiben gültig (sie hängen nicht vom Gebiet ab).
	void gebietPlanenKachel(int kx0, int kx1, int ky0, int ky1, float z) {
		auto auf = [](int v, int m) { return (v + m - 1) / m * m; };
		const int rand = KS_RAND + 8;
		const int nbx = (mAusB + KT - 1) / KT + 1, nby = (mAusH + KT - 1) / KT + 1;   // höchstens so viele Kacheln sind sichtbar
		// Spielraum je Seite: wandert die Ansicht, muss das Gebiet seltener neu gelegt werden (neu legen = alle Vorstufen-Blöcke ungültig). Obergrenze ~2,2 Mio. Quellpixel (1080p ganz, ~150 MB bei Zoom >= 2; 4K: Spielraum halbieren, bis es passt).
		int spiel = 8192, rb = 0, rh = 0;   // am liebsten der ganze Bildschirm (Blöcke werden nur bei Bedarf gerechnet); gemessen mit 128: Gebiet 3x je Sekunde neu bei kreisender Maus
		for (;;) {
			rb = std::min(mBreite, auf(int(std::ceil(float(nbx * KT) / z)) + 2 * (rand + spiel), 32)); rh = std::min(mHoehe, auf(int(std::ceil(float(nby * KT) / z)) + 2 * (rand + spiel), 32));
			if ((long long)rb * rh <= 2200000LL || spiel <= 16) break;
			spiel /= 2;
		}
		mKsZoom = z;
		if (mKlarTex[0] && (mKlarB != rb || mKlarH != rh)) {
			for (int i = 0; i < KLAR_N; i++) { freigeben(mKlarZiel[i]); freigeben(mKlarSicht[i]); freigeben(mKlarTex[i]); }
			srFreigeben();
			klarUngueltig();
		}
		srKlasseWechsel(z);   // das Kantenmodell fehlt dort, wo es erst unter 2-fach gelesen wird (modellNoetig): neu rechnen
		const int vx0 = std::max(0, int(std::floor(float(kx0) * KT / z)) - rand), vy0 = std::max(0, int(std::floor(float(ky0) * KT / z)) - rand);
		const int vx1 = std::min(mBreite, int(std::ceil(float(kx1 + 1) * KT / z)) + rand), vy1 = std::min(mHoehe, int(std::ceil(float(ky1 + 1) * KT / z)) + rand);
		const bool deckt = mKlarTex[0] && mKlarB == rb && mKlarH == rh && mRegX <= vx0 && mRegY <= vy0 && mRegX + rb >= vx1 && mRegY + rh >= vy1;
		if (!deckt) {
			klarUngueltig(); mKlarRegionNeu = true; mTaktJetzt.reserve |= 2;   // Takt-Protokoll: Gebiet neu gelegt
			mRegX = std::max(0, std::min(mBreite - rb, ((vx0 + vx1) / 2 - rb / 2) / 16 * 16));
			mRegY = std::max(0, std::min(mHoehe - rh, ((vy0 + vy1) / 2 - rh / 2) / 16 * 16));
		}
		mKlarB = rb; mKlarH = rh;
		const int nx = (rb + KB - 1) / KB, ny = (rh + KB - 1) / KB;
		if (nx != mKlarBlockNX || ny != mKlarBlockNY) { mKlarBlockNX = nx; mKlarBlockNY = ny; mKlarBlock.assign(size_t(nx) * ny, 0); }
	}

	// Vorstufen nur, wo Kacheln sie brauchen (quellRects: Quellpixel). Ein Block (KB x KB Quellpixel des Gebiets) ist gültig, wenn alle Durchgänge ihn aus
	// frischen Eingaben gerechnet haben. Gerechnet wird jeweils das Rechteck C = ungültige Blöcke + KS_RAND (so weit reichen alle Durchgänge zusammen);
	// richtig ist danach nur das Innere von C (um KS_RAND kleiner, außer am Gebietsrand) - der Rest von C wurde mit unfertigen Nachbarn gerechnet und gilt als ungültig.
	void vorstufeFuerKacheln(const std::vector<RECT>& quellRects) {
		const int entf = gEntfaerben.load();
		if (entf != mKlarEntfaerben) { klarUngueltig(); mKlarEntfaerben = entf; }
		if (mKsZoom >= 2.0f && !mSrTex[0]) klarUngueltig();   // das Raster wird gleich neu angelegt: Inhalt unbestimmt
		if (mKlarGueltig) { std::fill(mKlarBlock.begin(), mKlarBlock.end(), mKlarGen); mKlarGueltig = false; }   // der alte Weg hatte alles gerechnet
		const int R = KS_RAND;
		// Neue Änderungen: Blöcke im Einflussrand ungültig
		for (const RECT& x : mKlarSchmutz) {
			const int l = std::max(0, int(x.left) - mRegX - R) / KB, o = std::max(0, int(x.top) - mRegY - R) / KB;
			const int re = std::min(mKlarB, int(x.right) - mRegX + R), u = std::min(mKlarH, int(x.bottom) - mRegY + R);
			for (int by = o; by * KB < u && by < mKlarBlockNY; by++) for (int bx = l; bx * KB < re && bx < mKlarBlockNX; bx++) mKlarBlock[size_t(by) * mKlarBlockNX + bx] = 0;
		}
		mKlarSchmutz.clear();
		// Eine Runde: Kacheln, deren Bedarf danach nicht gültig ist (der Rand eines C überschreibt gültige Nachbarn), werden in diesem Bild nicht gerechnet (billig)
		for (int runde = 0; runde < 1; runde++) {
		std::vector<RECT> st;
		const int P = KS_RAND;   // Vorrat: gleich etwas mehr rechnen - der Rand R kostet je Aufruf dasselbe, größere Stücke sind je Pixel billiger (gemessen: Streifen von 1 Kachel kosteten 3-4x)
		for (const RECT& q : quellRects) {
			{ // gebraucht wird nur q selbst: ist dort alles gültig, nichts tun
				const int l0 = std::max(0, int(q.left) - mRegX), o0 = std::max(0, int(q.top) - mRegY), r0 = std::min(mKlarB, int(q.right) - mRegX), u0 = std::min(mKlarH, int(q.bottom) - mRegY);
				bool fehlt = false;
				for (int by = o0 / KB; by * KB < u0 && !fehlt; by++) for (int bx = l0 / KB; bx * KB < r0; bx++) if (mKlarBlock[size_t(by) * mKlarBlockNX + bx] != mKlarGen) { fehlt = true; break; }
				if (!fehlt) continue;
			}
			const int l = std::max(0, int(q.left) - P - mRegX), o = std::max(0, int(q.top) - P - mRegY), re = std::min(mKlarB, int(q.right) + P - mRegX), u = std::min(mKlarH, int(q.bottom) + P - mRegY);
			if (re <= l || u <= o) continue;
			int bl = INT_MAX, bo = INT_MAX, br = INT_MIN, bu = INT_MIN;
			for (int by = o / KB; by * KB < u; by++) for (int bx = l / KB; bx * KB < re; bx++)
				if (mKlarBlock[size_t(by) * mKlarBlockNX + bx] != mKlarGen) { bl = std::min(bl, bx); bo = std::min(bo, by); br = std::max(br, bx + 1); bu = std::max(bu, by + 1); }
			if (bl == INT_MAX) continue;
			st.push_back(RECT{ std::max(0, bl * KB - R), std::max(0, bo * KB - R), std::min(mKlarB, br * KB + R), std::min(mKlarH, bu * KB + R) });
		}
		if (st.empty()) return;
		for (bool weiter = true; weiter;) {   // überlappende und nahe (Lücke unter 2R) zusammenlegen - sonst zerstört der Rand des einen das Innere des anderen
			weiter = false;
			for (size_t i = 0; i < st.size() && !weiter; i++) for (size_t j = i + 1; j < st.size(); j++) {
				if (st[i].left <= st[j].right + 2 * R && st[j].left <= st[i].right + 2 * R && st[i].top <= st[j].bottom + 2 * R && st[j].top <= st[i].bottom + 2 * R) {
					st[i] = RECT{ std::min(st[i].left, st[j].left), std::min(st[i].top, st[j].top), std::max(st[i].right, st[j].right), std::max(st[i].bottom, st[j].bottom) };
					st.erase(st.begin() + long(j)); weiter = true; break;
				}
			}
		}
		if (!klarTexturenSicher()) return;
		if (mKsZoom >= 2.0f && !weichAlt()) { bool neu = false; if (!srTexturenSicher(neu)) return; }   // vor den Stücken: sonst rechnet das erste das ganze Gebiet
		// Den Rand jedes C (um R vom Inneren) vorher sichern und hinterher zurückkopieren: dort rechnen die Durchgänge mit unfertigen Nachbarn (die Teilpixel-Durchgänge
		// sind Iterationen - alte gültige Nachbarn helfen nicht, gemessen bis 5 Stufen Abweichung). Ohne Sichern zerstörte jedes neue Stück die gültigen Blöcke um sich
		// herum (gemessen: viele Bilder Vorstufen ohne fertige Kachel). Gesichert werden nur die Ergebnisse, die psLupe und spätere Vorstufen lesen. Je C ein Durchgang.
		mKlarFlaeche = 0; for (const RECT& g : st) mKlarFlaeche += (long long)(g.right - g.left) * (g.bottom - g.top);
		mKlarFlaecheVoll = (long long)mKlarB * mKlarH;
		for (const RECT& c : st) {
			const RECT in{ c.left == 0 ? 0 : c.left + R, c.top == 0 ? 0 : c.top + R, c.right == mKlarB ? mKlarB : c.right - R, c.bottom == mKlarH ? mKlarH : c.bottom - R };
			const bool gesichert = randSichern(c);
			mKlarScheren.clear(); mKlarScheren.push_back(D3D11_RECT{ c.left, c.top, c.right, c.bottom });
			vorstufeDurchgaenge();
			if (gesichert) randKopieren(c, true, &in);
			for (int by = c.top / KB; by * KB < c.bottom && by < mKlarBlockNY; by++) for (int bx = c.left / KB; bx * KB < c.right && bx < mKlarBlockNX; bx++) {
				const int x0 = bx * KB, y0 = by * KB, x1 = std::min(mKlarB, x0 + KB), y1 = std::min(mKlarH, y0 + KB);
				uint32_t& b = mKlarBlock[size_t(by) * mKlarBlockNX + bx];
				if (x0 >= in.left && y0 >= in.top && x1 <= in.right && y1 <= in.bottom) b = mKlarGen;
				else if (!gesichert) b = 0;   // Rand ohne Sicherung: überschrieben, ungültig (mit Sicherung: wie vorher)
			}
		}
		mKlarScheren.clear();
		mKlarBerechnetMs = zeitMs(); mKlarRegionNeu = false;
		}
	}

	// Sicherung der Vorstufen-Ergebnisse im Rand eines Rechen-Rechtecks (siehe vorstufeFuerKacheln): ein Satz Texturen in der Größe des größten C.
	static constexpr int SICH_N = 7;   // klar, Zweiton-Gewicht, Kantenmodell, Tonfarben A/B, Geradheit (Gebietsgröße) und das Teilpixel-Raster G (x SR_S)
	ID3D11Texture2D* mSich[SICH_N] = {}; int mSichB = 0, mSichH = 0;
	void sicherungFreigeben() { for (auto*& t : mSich) freigeben(t); mSichB = mSichH = 0; }
	ID3D11Texture2D* sichQuelle(int i) const { return i < 6 ? mKlarTex[i] : (mKsZoom >= 2.0f ? mSrTex[2] : nullptr); }
	bool randSichern(const RECT& c) {
		const int bb = c.right - c.left, hh = c.bottom - c.top;
		if (bb <= 0 || hh <= 0 || bb * SR_S > 8192 || hh * SR_S > 8192) return false;
		for (int i = 0; i < 6; i++) if (!mKlarTex[i]) return false;
		if (!mSich[0] || bb > mSichB || hh > mSichH || (mKsZoom >= 2.0f && mSrTex[2] && !mSich[6])) {
			sicherungFreigeben();
			const int nb = (bb + 127) / 128 * 128, nh = (hh + 127) / 128 * 128;
			for (int i = 0; i < SICH_N; i++) {
				ID3D11Texture2D* q = i < 6 ? mKlarTex[i] : mSrTex[2];
				if (!q) { if (i == 6) break; sicherungFreigeben(); return false; }
				D3D11_TEXTURE2D_DESC td{}; q->GetDesc(&td);
				td.Width = UINT(i < 6 ? nb : nb * SR_S); td.Height = UINT(i < 6 ? nh : nh * SR_S); td.BindFlags = 0; td.MiscFlags = 0; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0;
				if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mSich[i]))) { sicherungFreigeben(); return false; }
			}
			mSichB = nb; mSichH = nh;
		}
		randKopieren(c, false, nullptr);
		return true;
	}
	void randKopieren(const RECT& c, bool zurueck, const RECT* innen) {
		for (int i = 0; i < SICH_N; i++) {
			ID3D11Texture2D* q = sichQuelle(i);
			if (!q || !mSich[i]) continue;
			const int s = i < 6 ? 1 : SR_S;
			auto kopie = [&](const RECT& r) {
				if (r.right <= r.left || r.bottom <= r.top) return;
				const UINT dx = UINT((r.left - c.left) * s), dy = UINT((r.top - c.top) * s);
				if (!zurueck) { const D3D11_BOX b{ UINT(r.left * s), UINT(r.top * s), 0, UINT(r.right * s), UINT(r.bottom * s), 1 }; mKontext->CopySubresourceRegion(mSich[i], 0, dx, dy, 0, q, 0, &b); }
				else { const D3D11_BOX b{ dx, dy, 0, dx + UINT((r.right - r.left) * s), dy + UINT((r.bottom - r.top) * s), 1 }; mKontext->CopySubresourceRegion(q, 0, UINT(r.left * s), UINT(r.top * s), 0, mSich[i], 0, &b); }
			};
			if (!zurueck) kopie(c);
			else {
				const RECT& in = *innen;
				kopie(RECT{ c.left, c.top, c.right, in.top }); kopie(RECT{ c.left, in.bottom, c.right, c.bottom });
				kopie(RECT{ c.left, in.top, in.left, in.bottom }); kopie(RECT{ in.right, in.top, c.right, in.bottom });
			}
		}
	}

	// Bindet die Eingaben von psLupe (wie der direkte Weg).
	void lupeEingabenBinden(int glaettung, bool wissenAn) {
		mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
		if (wissenAn) { ID3D11ShaderResourceView* tw[2] = { mWMaskeSicht, mWFarbenSicht }; mKontext->PSSetShaderResources(16, 2, tw); }
		if (glaettung == 3) {
			ID3D11ShaderResourceView* v[6] = { mKlarSicht[0], mKlarSicht[2], mKsZoom >= 2.0f ? mSrSicht[0] : nullptr, mKlarSicht[1], mKlarSicht[3], mKlarSicht[4] }; mKontext->PSSetShaderResources(2, 6, v);
			ID3D11ShaderResourceView* sr = (mKsZoom >= 2.0f && mSrSicht[2]) ? mSrSicht[2] : nullptr; mKontext->PSSetShaderResources(8, 1, &sr);
			mKontext->PSSetShaderResources(14, 1, &mKlarSicht[5]);
		}
	}
	void lupeEingabenLoesen(int glaettung, bool wissenAn) {
		if (wissenAn) { ID3D11ShaderResourceView* kein2[2] = {}; mKontext->PSSetShaderResources(16, 2, kein2); }
		if (glaettung == 3) { ID3D11ShaderResourceView* nix[6] = {}; mKontext->PSSetShaderResources(2, 6, nix); ID3D11ShaderResourceView* kein = nullptr; mKontext->PSSetShaderResources(8, 1, &kein); mKontext->PSSetShaderResources(14, 1, &kein); }
	}
	void konstantenSchreiben(const Konstanten& k) {
		D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(mKonstanten, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) { memcpy(ms.pData, &k, sizeof(k)); mKontext->Unmap(mKonstanten, 0); }
	}
	// Grundzustand für einen Vollbild-Dreieck-Durchgang (psLupe)
	void vollbildZustand(ID3D11RenderTargetView* ziel, float b, float h) {
		D3D11_VIEWPORT vp{ 0, 0, b, h, 0, 1 };
		mKontext->RSSetViewports(1, &vp);
		mKontext->OMSetRenderTargets(1, &ziel, nullptr);
		mKontext->IASetInputLayout(nullptr);
		mKontext->VSSetConstantBuffers(0, 1, &mKonstanten);
		mKontext->PSSetConstantBuffers(0, 1, &mKonstanten);
		ID3D11SamplerState* sampler[2] = { mPunkt, mLinear };
		mKontext->PSSetSamplers(0, 2, sampler);
		mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
		mKontext->VSSetShader(mVsVoll, nullptr, 0);
	}
	// Ein Durchgang mit Scherenrechtecken (Ausgabe-Pixel des Ziels)
	void zeichneMitScheren(const std::vector<D3D11_RECT>& sch) {
		if (sch.empty()) return;
		if (!mRsSchere) {
			D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; rd.ScissorEnable = TRUE;
			if (FAILED(mGeraet->CreateRasterizerState(&rd, &mRsSchere))) { mRsSchere = nullptr; mKontext->Draw(3, 0); return; }
		}
		mKontext->RSSetState(mRsSchere);
		for (const D3D11_RECT& r : sch) { mKontext->RSSetScissorRects(1, &r); mKontext->Draw(3, 0); }
		mKontext->RSSetState(nullptr);
	}


	// ---------- Änderungs-Rechtecke prüfen (Neubau Kern) ----------
	// Windows meldet Änderungs-Rechtecke auch für verdeckte Fenster und für den (von der Lupe ausgeblendeten) Zeiger - gemessen am Laptop: in jedem Bild
	// 2-5 Tausend Pixel, ohne dass sich im Bild etwas ändert. Jedes Rechteck macht Kacheln und Vorstufen ungültig (in der Nähe der Maus ständig neu rechnen).
	// Darum vergleicht die Grafikkarte das neue Erfassungsbild mit der Kopie (psVergleich, Occlusion-Abfrage zählt geänderte Pixel); Rechtecke ohne Änderung
	// fallen weg. Kommt die Antwort nicht in 12 ms, bleibt das Rechteck (sicher). Auch große Flächen werden geprüft (ein verdecktes Programm malte gemessen zwei Drittel des Bildschirms je Bild neu).
	ID3D11PixelShader* mPsVergleich = nullptr;
	std::vector<ID3D11Query*> mVgAbfragen;
	// Höchstzahl der Stücke je Prüfung. FREIELUPE_VG_STUECKE=40 stellt auf Full HD einen 4K-Bildschirm nach (viermal so viele Bildpunkte), FREIELUPE_VG_GRENZE_ALT=1 = Stand bis 0.2.36.
	size_t mVgStueckeMax = [] { wchar_t b[16]; const int n = GetEnvironmentVariableW(L"FREIELUPE_VG_STUECKE", b, 16) > 0 ? _wtoi(b) : 0; return size_t(n > 0 ? n : 160); }();
	bool mTestVgGrenzeAlt = [] { wchar_t b[8]; return GetEnvironmentVariableW(L"FREIELUPE_VG_GRENZE_ALT", b, 8) > 0 && b[0] == L'1'; }();
	long long mVgVerworfen = 0, mVgGeprueft = 0;
	double mVgWarteS = [] { wchar_t b[16]; return GetEnvironmentVariableW(L"FREIELUPE_VERGLEICH_MS", b, 16) > 0 ? _wtof(b) / 1000.0 : 0.012; }();   // Wartezeit auf die Antwort: 29.11. am Laptop gemessen - bei 3 ms kam jede vierte zu spät, bei 12 ms alle (meist nach wenigen ms)
	const bool mTestOhneVergleich = GetEnvironmentVariableW(L"FREIELUPE_OHNE_VERGLEICH", nullptr, 0) > 0;   // Messung/Notfall: Rechtecke nicht prüfen
	// 29.11.2026: Ziel für den Vergleich. Vorher lief er OHNE Renderziel - Intel-Grafik (Schul-Laptop) lässt den Pixel-Shader dann ganz aus, jedes Pixel
	// "besteht", discard wirkt nicht: gemessen 0 von 2000 Rechtecken verworfen, auch bei Fenstern, die sich unverändert neu malen (NVZoom-Bedienfenster alle 600 ms).
	// Jedes solche Neu-Malen machte die Kacheln dort weich - "das Bedienfenster blinkt permanent". Ein R8-Ziel in Bildschirmgröße (2 MB bei 1080p) behebt es.
	ID3D11Texture2D* mVgZielTex = nullptr; ID3D11RenderTargetView* mVgZiel = nullptr; int mVgZielB = 0, mVgZielH = 0;
	// 20.12.2026: Rechtecke, deren Prüfung nicht rechtzeitig antwortete. Vorher galten sie sofort als geändert - bei ausgelasteter schwacher Grafik (gerade während
	// Kacheln nachgerechnet werden) meldete Windows z. B. eine ganze Fläche, die Antwort kam zu spät, und die ganze Fläche wurde weich, obwohl sich nichts geändert hatte.
	// Jetzt wird das Urteil nachgeholt (die Abfrage verglich das neue Bild mit der Kopie VOR dem Kopieren, ihr Ergebnis gilt auch später); bis dahin zeigen die Kacheln
	// ihr altes Bild (die Stellen sind schon in die Kopie übernommen). Kommt nach VG_OFFEN_MS noch keine Antwort: geändert (sicher).
	// 22.12.2026 (Startmenü, 0.2.33): das reichte nicht. Offenes Startmenü (Acryl) = jedes eigene Present lässt Windows den GANZEN Bildschirm neu mischen und als
	// geändert melden, die Pixel wandern dabei um 1-2 von 255 Stufen (am Laptop gemessen, erfassung-diag: 159 von 187 Bildern höchstens 2) - der genaue Vergleich sagte
	// "geändert", oder die Antwort kam nach 100 ms noch nicht und galt als "geändert": alles weich, neu rechnen, Present, wieder von vorn, alle 0,2-0,3 s. Jetzt:
	//  - bis VG_TOLERANZ Stufen je Farbe ist es dasselbe Bild. Die Kopie behält dort ihren alten Stand, also summiert sich nichts auf (langsames Überblenden fällt auf).
	//  - keine Antwort heißt "unbekannt": die neuen Pixel warten im Kandidaten (mVgKand), Kopie und scharfes Bild bleiben. Meldet Windows die Stelle inzwischen wieder,
	//    wird nach der Antwort noch einmal verglichen. Kleine Meldungen (Tippen, Schreibmarke, höchstens 1/16 Bildschirm) gelten wie bisher nach 100 ms als geändert;
	//    große werden nach 400 ms still nachgerechnet - das scharfe Bild steht, bis das neue fertig ist.
	//  - war bei großen Meldungen zuletzt nie etwas geändert, wartet der Zeichenfaden nur 2 statt 12 ms auf die Antwort.
	// Gegenprobe/Messung: FREIELUPE_VOR_22DEZ=1.
	struct VgOffen { RECT r; ID3D11Query* q; double seitMs; bool klein; bool nochmal; };
	std::vector<VgOffen> mVgOffen;
	static constexpr double VG_OFFEN_MS = 100.0, VG_GROSS_MS = 400.0;
	static constexpr float VG_TOLERANZ = 2.0f;
	const bool mVor22Dez = GetEnvironmentVariableW(L"FREIELUPE_VOR_22DEZ", nullptr, 0) > 0;
	bool mTestVgAlt = mVor22Dez || mVor20Dez;   // Stand bis 0.2.34: genauer Vergleich, unsichere Stellen sofort in die Kopie, nach 100 ms ohne Antwort "geändert"
	double mTestVgSpaetMs = 0;                  // nur Selbsttest: Antworten kommen frühestens nach so vielen ms (überlastete Grafik)
	// 28.12.2026: Was läuft (Video, pulsierender Punkt, Laufschrift), ändert sich in jeder Meldung ganz. Dort jedes Mal nachzufragen kostet Prozessor (bis zu 160 Abfragen je Bild, dazu
	// das Warten) und sagt nichts Neues: nach VG_LAUF_SERIE Meldungen, in denen JEDES Stück anders war, gilt dieselbe Stelle bis zu VG_LAUF_FREI-mal ungeprüft als geändert.
	static constexpr int VG_LAUF_SERIE = 4, VG_LAUF_FREI = 10;
	struct VgLauf { RECT r; int serie, frei; double ms; };
	std::vector<VgLauf> mVgLauf; bool mTestVgLaufAus = GetEnvironmentVariableW(L"FREIELUPE_VG_LAUF_ALT", nullptr, 0) > 0;
	VgLauf* vgLaufSuchen(const RECT& x) {   // dieselbe Stelle, auch wenn sie etwas wächst oder schrumpft (pulsierender Ring)
		for (VgLauf& v : mVgLauf) if (std::abs(v.r.left - x.left) <= 8 && std::abs(v.r.top - x.top) <= 8 && std::abs(v.r.right - x.right) <= 8 && std::abs(v.r.bottom - x.bottom) <= 8) return &v;
		return nullptr;
	}
	void vgLaufMerken(const std::vector<RECT>& gemeldet, const std::vector<RECT>& geaendert) {
		const double jetzt = zeitMs();
		mVgLauf.erase(std::remove_if(mVgLauf.begin(), mVgLauf.end(), [&](const VgLauf& v) { return jetzt - v.ms > 500.0; }), mVgLauf.end());
		for (const RECT& x : gemeldet) {
			long long f = (long long)(x.right - x.left) * (x.bottom - x.top);
			for (const RECT& g : geaendert) { const LONG b = std::min(x.right, g.right) - std::max(x.left, g.left), h = std::min(x.bottom, g.bottom) - std::max(x.top, g.top); if (b > 0 && h > 0) f -= (long long)b * h; }
			VgLauf* v = vgLaufSuchen(x);
			if (f > 0) { if (v) v->ms = -1.0e12; continue; }   // etwas war unverändert: von vorn zählen
			if (v) { v->r = x; v->serie++; v->frei = 0; v->ms = jetzt; } else if (mVgLauf.size() < 16) mVgLauf.push_back(VgLauf{ x, 1, 0, jetzt });
		}
	}
	double mVgWachS = [] { wchar_t t[16]; return GetEnvironmentVariableW(L"FREIELUPE_VG_WACH_US", t, 16) > 0 ? _wtof(t) * 1.0e-6 : 0.00015; }();
	int mVgGrossRuhig = 0;                      // große Meldungen hintereinander ohne geänderte Pixel
	ID3D11Texture2D* mVgKand = nullptr; ID3D11ShaderResourceView* mVgKandSicht = nullptr; UINT mVgKandB = 0, mVgKandH = 0;   // neueste Pixel der offenen Stellen
	ID3D11Buffer* mVgKonst = nullptr;           // b5: Toleranz (nicht gebunden = 0 = genau)
	void vgOffenLeeren() { for (auto& o : mVgOffen) freigeben(o.q); mVgOffen.clear(); }
	void vergleichFreigeben() { for (auto*& q : mVgAbfragen) freigeben(q); mVgAbfragen.clear(); vgOffenLeeren(); freigeben(mPsVergleich); freigeben(mVgZiel); freigeben(mVgZielTex); mVgZielB = mVgZielH = 0; freigeben(mVgKandSicht); freigeben(mVgKand); mVgKandB = mVgKandH = 0; freigeben(mVgKonst); mVgGrossRuhig = 0; }
	bool vgKandidatSicher() {
		if (!mKopie) return false;
		D3D11_TEXTURE2D_DESC td{}; mKopie->GetDesc(&td);
		if (mVgKandSicht && mVgKandB == td.Width && mVgKandH == td.Height) return true;
		freigeben(mVgKandSicht); freigeben(mVgKand); mVgKandB = mVgKandH = 0;
		td.MipLevels = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE; td.MiscFlags = 0; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0;
		if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mVgKand)) || FAILED(mGeraet->CreateShaderResourceView(mVgKand, nullptr, &mVgKandSicht))) { freigeben(mVgKandSicht); freigeben(mVgKand); return false; }
		mVgKandB = td.Width; mVgKandH = td.Height;
		return true;
	}
	// Genau diese Stellen kopieren (nie mehr); Nachbarstücke einer Reihe in einem Aufruf
	void vgKopieren(ID3D11Texture2D* quelle, ID3D11Texture2D* ziel, const std::vector<RECT>& r) {
		for (size_t i = 0; i < r.size();) {
			RECT x = r[i++];
			while (i < r.size() && r[i].top == x.top && r[i].bottom == x.bottom && r[i].left == x.right) x.right = r[i++].right;
			const LONG l = std::max<LONG>(0, x.left), o = std::max<LONG>(0, x.top), re = std::min<LONG>(mBreite, x.right), u = std::min<LONG>(mHoehe, x.bottom);
			if (re <= l || u <= o) continue;
			const D3D11_BOX b{ UINT(l), UINT(o), 0, UINT(re), UINT(u), 1 };
			mKontext->CopySubresourceRegion(ziel, 0, UINT(l), UINT(o), 0, quelle, 0, &b);
		}
	}
	ID3D11Query* vgAbfrageNeu() { D3D11_QUERY_DESC d{ D3D11_QUERY_OCCLUSION, 0 }; ID3D11Query* q = nullptr; return SUCCEEDED(mGeraet->CreateQuery(&d, &q)) ? q : nullptr; }
	// Vergleicht die Stellen r des Bildes sv mit der Kopie: je Stelle eine Abfrage (Zahl geänderter Pixel). gestellt[i] = 1, wenn Abfrage i läuft.
	bool vgStellen(ID3D11ShaderResourceView* sv, const std::vector<RECT>& r, ID3D11Query* const* abfragen, std::vector<char>& gestellt) {
		if (!mRsSchere) {
			D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE; rd.ScissorEnable = TRUE;
			if (FAILED(mGeraet->CreateRasterizerState(&rd, &mRsSchere))) { mRsSchere = nullptr; return false; }
		}
		if (!vergleichZielSicher()) return false;
		if (!mVgKonst) {
			const float w[4] = { (VG_TOLERANZ + 0.5f) / 255.0f, 0, 0, 0 };
			D3D11_BUFFER_DESC bd{}; bd.ByteWidth = sizeof w; bd.Usage = D3D11_USAGE_IMMUTABLE; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
			D3D11_SUBRESOURCE_DATA sd{ w, 0, 0 };
			if (FAILED(mGeraet->CreateBuffer(&bd, &sd, &mVgKonst))) mVgKonst = nullptr;   // (fehlt er, wird genau verglichen)
		}
		ID3D11Buffer* konst = mTestVgAlt ? nullptr : mVgKonst;
		mKontext->PSSetConstantBuffers(5, 1, &konst);
		mKontext->OMSetRenderTargets(1, &mVgZiel, nullptr);
		D3D11_VIEWPORT vp{ 0, 0, float(mBreite), float(mHoehe), 0, 1 };
		mKontext->RSSetViewports(1, &vp);
		mKontext->IASetInputLayout(nullptr);
		mKontext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mKontext->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);
		mKontext->VSSetShader(mVsVoll, nullptr, 0);
		mKontext->PSSetShader(mPsVergleich, nullptr, 0);
		mKontext->PSSetShaderResources(0, 1, &mKopieSicht);
		mKontext->PSSetShaderResources(18, 1, &sv);
		mKontext->RSSetState(mRsSchere);
		gestellt.assign(r.size(), 0);
		for (size_t i = 0; i < r.size(); i++) {
			const LONG l = std::max<LONG>(0, r[i].left), o = std::max<LONG>(0, r[i].top), re = std::min<LONG>(mBreite, r[i].right), u = std::min<LONG>(mHoehe, r[i].bottom);
			if (re <= l || u <= o || !abfragen[i]) continue;
			const D3D11_RECT sc{ l, o, re, u };
			mKontext->RSSetScissorRects(1, &sc);
			mKontext->Begin(abfragen[i]); mKontext->Draw(3, 0); mKontext->End(abfragen[i]);
			gestellt[i] = 1;
		}
		mKontext->RSSetState(nullptr);
		{ ID3D11ShaderResourceView* kein = nullptr; mKontext->PSSetShaderResources(18, 1, &kein); }
		{ ID3D11RenderTargetView* keins = nullptr; mKontext->OMSetRenderTargets(1, &keins, nullptr); }
		mKontext->Flush();
		return true;
	}
	// Nachgeholte Urteile abholen; geänderte Rechtecke nach aus, zu lange unbekannte große nach still. Rückgabe: noch offene.
	size_t vgOffenAbholen(std::vector<RECT>& aus, std::vector<RECT>& still) {
		const double jetzt = zeitMs();
		size_t w = 0; bool grossWeg = false;
		std::vector<RECT> neuR; std::vector<ID3D11Query*> neuQ; std::vector<size_t> neuI;
		for (size_t i = 0; i < mVgOffen.size(); i++) {
			VgOffen o = mVgOffen[i];
			UINT64 n = 0;
			const double alter = jetzt - o.seitMs;
			mTaktJetzt.vgAlterMs = std::max(mTaktJetzt.vgAlterMs, int32_t(alter));
			const HRESULT hr = alter < mTestVgSpaetMs ? S_FALSE : mKontext->GetData(o.q, &n, sizeof n, 0);
			const bool abgelaufen = hr == S_FALSE && alter > (o.klein || mTestVgAlt ? VG_OFFEN_MS : VG_GROSS_MS);
			if (hr == S_FALSE && !abgelaufen) { mVgOffen[w++] = o; continue; }
			if (hr == S_OK && n == 0) {
				if (o.nochmal) { o.nochmal = false; o.seitMs = jetzt; neuR.push_back(o.r); neuQ.push_back(o.q); neuI.push_back(w); mVgOffen[w++] = o; continue; }   // inzwischen neu gemeldet: die neuesten Pixel vergleichen
				mVgVerworfen++; mTaktJetzt.vgVerworfen++; if (!o.klein) grossWeg = true;
			} else {
				if (abgelaufen) mTaktJetzt.vgAbgelaufen++; else if (hr == S_OK) { mTaktJetzt.vgAntwortGeaendert++; if (!o.klein) mVgGrossRuhig = 0; } else mTaktJetzt.vgFehler++;
				if (abgelaufen && !o.klein && !mTestVgAlt) { still.push_back(o.r); mTaktJetzt.vgStill++; }
				else { aus.push_back(o.r); mTaktJetzt.vgNachgeholt++; }
			}
			freigeben(o.q);
		}
		mVgOffen.resize(w);
		if (w == 0 && grossWeg && aus.empty() && still.empty()) mVgGrossRuhig++;
		if (!neuR.empty()) {
			std::vector<char> gestellt;
			if (!mVgKandSicht || !vgStellen(mVgKandSicht, neuR, neuQ.data(), gestellt)) {   // geht nicht (mehr): sicher = geändert
				for (size_t k = neuI.size(); k-- > 0;) { aus.push_back(mVgOffen[neuI[k]].r); freigeben(mVgOffen[neuI[k]].q); mVgOffen.erase(mVgOffen.begin() + std::ptrdiff_t(neuI[k])); }
			}
		}
		return mVgOffen.size();
	}
	bool vergleichZielSicher() {
		if (mVgZiel && mVgZielB == mBreite && mVgZielH == mHoehe) return true;
		freigeben(mVgZiel); freigeben(mVgZielTex); mVgZielB = mVgZielH = 0;
		D3D11_TEXTURE2D_DESC td{}; td.Width = UINT(mBreite); td.Height = UINT(mHoehe); td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_R8_UNORM;
		td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		if (mBreite <= 0 || mHoehe <= 0 || FAILED(mGeraet->CreateTexture2D(&td, nullptr, &mVgZielTex)) || FAILED(mGeraet->CreateRenderTargetView(mVgZielTex, nullptr, &mVgZiel))) {
			freigeben(mVgZiel); freigeben(mVgZielTex); return false;
		}
		mVgZielB = mBreite; mVgZielH = mHoehe;
		return true;
	}
	// unsicher (20.12.2026): nimmt die Rechtecke ohne rechtzeitige Antwort auf (Urteil wird nachgeholt, mVgOffen); nullptr = wie bisher, sie bleiben in r (geändert)
	// Rückgabe (22.12.2026): true = geprüft, r sind nur noch die geänderten Stellen; false = nicht geprüft (r unverändert, alles gilt als geändert)
	bool aenderungPruefen(ID3D11Texture2D* neu, std::vector<RECT>& r, std::vector<RECT>* unsicher = nullptr) {
		if (!mPsVergleich || !mVsVoll || !mKopieSicht || (mKopieNeu && (!mKopieInhalt || mTestErfassungAlt)) || mScheinNr >= 0 || r.empty() || (r.size() > 64 && (mTestVgGrenzeAlt || r.size() > 4096)) || mTestOhneVergleich) return false;
		std::vector<RECT> laeuft;
		if (!mTestVgLaufAus && !mVgLauf.empty()) r.erase(std::remove_if(r.begin(), r.end(), [&](const RECT& x) {
			VgLauf* v = vgLaufSuchen(x);
			if (!v || v->serie < VG_LAUF_SERIE || v->frei >= ((long long)(x.right - x.left) * (x.bottom - x.top) * 16 <= (long long)mBreite * mHoehe ? VG_LAUF_FREI : 3) || zeitMs() - v->ms > 500.0) return false;
			for (const VgOffen& o : mVgOffen) if (x.left < o.r.right && x.right > o.r.left && x.top < o.r.bottom && x.bottom > o.r.top) return false;   // dort steht noch ein Urteil aus
			v->frei++; v->ms = zeitMs(); v->r = x; laeuft.push_back(x); return true;
		}), r.end());
		if (r.empty()) { r.swap(laeuft); return true; }
		const std::vector<RECT> rAlle = r;
		long long gemeldet = 0; for (const RECT& x : r) gemeldet += (long long)std::max<LONG>(0, x.right - x.left) * std::max<LONG>(0, x.bottom - x.top);
		const bool klein = gemeldet * 16 <= (long long)mBreite * mHoehe;   // Tippen, Schreibmarke, kleine Fenster - sonst große Meldung (Startmenü, ganzer Bildschirm)
		{ // große Rechtecke in Stücke von 256 x 256 teilen: oft ändert sich in einem ganzen gemeldeten Bildschirm nur wenig (gemessen: Windows meldete in jedem Bild
		  // den ganzen Bildschirm, geändert waren wenige Stellen) - dann bleiben nur die Stücke mit Änderung
			// 29.11.2026: Stücke so klein wie möglich (32, 64, 128 oder 256 Pixel, höchstens 160 Abfragen) - tippt man einen Buchstaben, malt das Eingabefeld die
			// ganze Zeile neu; mit kleinen Stücken bleibt nur das Stück am neuen Buchstaben "geändert" (vorher die ganze Zeile: weich über die ganze Zeile)
			std::vector<RECT> teile;
			for (const int st : { 32, 64, 128, 256 }) {
				teile.clear();
				for (const RECT& x : r) {
					if (x.right - x.left <= st && x.bottom - x.top <= st) { teile.push_back(x); continue; }
					for (LONG y = x.top; y < x.bottom; y += st) for (LONG xx = x.left; xx < x.right; xx += st) teile.push_back(RECT{ xx, y, std::min<LONG>(x.right, xx + st), std::min<LONG>(x.bottom, y + st) });
					if (teile.size() > mVgStueckeMax) break;
				}
				if (teile.size() <= mVgStueckeMax) break;
			}
			if (teile.size() > mVgStueckeMax) {
				// 23.12.2026 (Video eines Nutzers, Widgets offen: das ganze Bild wird etwa alle 0,75 s kurz weich, der Inhalt ändert sich dabei nicht messbar). Eine Lücke, die genau das
				// macht (ob sie dort die Ursache ist, ist NICHT belegt - am Laptop kam mit echten Widgets immer nur ein Rechteck je Meldung): meldet Windows viele oder sich
				// überdeckende große Rechtecke, wurden es mehr als 160 Stücke, die Prüfung entfiel und ALLES galt als geändert. Jetzt zählt jede Stelle nur einmal (festes
				// Raster), notfalls mit größeren Stücken: die Prüfung entfällt nicht mehr wegen der Menge.
				if (mTestVgGrenzeAlt) { r.insert(r.end(), laeuft.begin(), laeuft.end()); return false; }
				for (int st = 128; ; st *= 2) {
					std::map<std::pair<LONG, LONG>, RECT> raster;
					for (const RECT& x : r) {
						const LONG l = std::max<LONG>(0, x.left), o = std::max<LONG>(0, x.top), re = std::min<LONG>(mBreite, x.right), u = std::min<LONG>(mHoehe, x.bottom);
						for (LONG y = o / st; y * st < u; y++) for (LONG xx = l / st; xx * st < re; xx++) {
							const RECT t{ std::max<LONG>(l, xx * st), std::max<LONG>(o, y * st), std::min<LONG>(re, (xx + 1) * st), std::min<LONG>(u, (y + 1) * st) };
							if (t.right <= t.left || t.bottom <= t.top) continue;
							auto [i, neuesFeld] = raster.try_emplace({ y, xx }, t);
							if (!neuesFeld) i->second = RECT{ std::min(i->second.left, t.left), std::min(i->second.top, t.top), std::max(i->second.right, t.right), std::max(i->second.bottom, t.bottom) };
						}
					}
					if (raster.size() > mVgStueckeMax && st < 8192) continue;
					teile.clear(); for (const auto& p : raster) teile.push_back(p.second);
					break;
				}
				if (teile.empty()) { r.insert(r.end(), laeuft.begin(), laeuft.end()); return false; }
			}
			r.swap(teile);
		}
		const bool neuerWeg = unsicher && !mTestVgSofort && !mTestVgAlt && vgKandidatSicher();
		const bool nachholen = neuerWeg || (unsicher && !mTestVgSofort && mTestVgAlt);   // (ohne Kandidaten kann nichts warten: zu spät = geändert)
		if (neuerWeg && !mVgOffen.empty()) {   // Stellen mit offenem Urteil: der Kandidat bekommt die neuesten Pixel, nach der Antwort wird noch einmal verglichen
			std::vector<RECT> auf;
			for (VgOffen& o : mVgOffen) for (const RECT& x : r) if (x.left < o.r.right && x.right > o.r.left && x.top < o.r.bottom && x.bottom > o.r.top) { o.nochmal = true; auf.push_back(o.r); break; }
			vgKopieren(neu, mVgKand, auf);
			r.erase(std::remove_if(r.begin(), r.end(), [&](const RECT& x) {   // ganz in so einer Stelle: keine zweite Abfrage (eine kleine Änderung wartet aber nie auf eine große)
				for (const VgOffen& o : mVgOffen) if (o.nochmal && (o.klein || !klein) && x.left >= o.r.left && x.right <= o.r.right && x.top >= o.r.top && x.bottom <= o.r.bottom) return true;
				return false; }), r.end());
			if (r.empty()) { r.swap(laeuft); return true; }
		}

		ID3D11ShaderResourceView* sv = nullptr;
		if (FAILED(mGeraet->CreateShaderResourceView(neu, nullptr, &sv)) || !sv) { r.insert(r.end(), laeuft.begin(), laeuft.end()); return false; }
		if (mVgAbfragen.size() < r.size()) mVgAbfragen.resize(r.size(), nullptr);
		for (size_t i = 0; i < r.size(); i++) if (!mVgAbfragen[i]) {   // (eine Abfrage mit offenem Urteil wandert nach mVgOffen: hier neu anlegen)
			mVgAbfragen[i] = vgAbfrageNeu();
			if (!mVgAbfragen[i]) { freigeben(sv); r.insert(r.end(), laeuft.begin(), laeuft.end()); return false; }
		}
		std::vector<char> pruefen;
		if (!vgStellen(sv, r, mVgAbfragen.data(), pruefen)) { freigeben(sv); r.insert(r.end(), laeuft.begin(), laeuft.end()); return false; }
		freigeben(sv);
		const double warteS = !klein && !mTestVgAlt && mVgGrossRuhig >= 3 ? std::min(mVgWarteS, 0.002) : mVgWarteS;
		LARGE_INTEGER f, a, j; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
		std::vector<char> gleich(r.size(), 0);
		size_t offen = 0; for (char c : pruefen) offen += c ? 1 : 0;
		while (offen > 0 && !mTestVgZuSpaetErzwingen) {
			for (size_t i = 0; i < r.size(); i++) {
				if (!pruefen[i]) continue;
				UINT64 n = 0;
				if (mKontext->GetData(mVgAbfragen[i], &n, sizeof n, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) { pruefen[i] = 0; offen--; gleich[i] = n == 0 ? 1 : 0; mVgGeprueft++; }
			}
			QueryPerformanceCounter(&j);
			const double seit = double(j.QuadPart - a.QuadPart) / double(f.QuadPart);
			if (offen == 0 || seit > warteS) break;
			if (seit > mVgWachS && !mTestVgVollWarten) feinWarten(100); else YieldProcessor();   // kurz wach, danach den Prozessor freigeben (23.12.2026: 1 ms; 28.12.2026: 0,15 ms - die Antwort kommt meist nach 0,4 bis 0,7 ms)
		}
		QueryPerformanceCounter(&j); mTaktJetzt.vgWarteUs += int32_t(1.0e6 * double(j.QuadPart - a.QuadPart) / double(f.QuadPart));
		size_t w = 0;
		size_t gleichN = 0, spaetN = 0;
		for (size_t i = 0; i < r.size(); i++) {
			if (pruefen[i]) {
				mTaktJetzt.vgZuSpaet++;
				if (nachholen) { spaetN++; mVgOffen.push_back(VgOffen{ r[i], mVgAbfragen[i], zeitMs(), klein, false }); mVgAbfragen[i] = nullptr; unsicher->push_back(r[i]); mTaktJetzt.vgOffen++; continue; }
			} else mTaktJetzt.vgGeprueft++;
			if (gleich[i]) { gleichN++; mVgVerworfen++; mTaktJetzt.vgVerworfen++; continue; }
			r[w++] = r[i];
		}
		r.resize(w);
		if (offen == 0) vgLaufMerken(rAlle, r);   // nur mit vollständigen Antworten: "zu spät" ist kein Beweis für eine Änderung
		r.insert(r.end(), laeuft.begin(), laeuft.end());
		if (neuerWeg && spaetN) vgKopieren(neu, mVgKand, *unsicher);
		if (!klein) { if (w > 0 || !laeuft.empty()) mVgGrossRuhig = 0; else if (spaetN == 0 && gleichN > 0) mVgGrossRuhig++; }
		return true;
	}

	// ---------- Vorrat: Vorstufen im Leerlauf vorausrechnen (Kachelweg, kantenscharf) ----------
	// Ruht das Bild, rechnet die Grafikkarte die Vorstufen-Blöcke nahe der Ansicht schon voraus (ohne Present, je Runde ein Stück von ~5 ms) - wandert die
	// Ansicht danach, braucht jede neue Kachel nur noch psLupe (gemessen 0,08 ms je Kachel statt einige ms mit Vorstufen). Nach einer Änderung des Inhalts
	// werden nur die betroffenen Blöcke nachgeholt. Ende, wenn das ganze Gebiet gültig ist.
	bool mVorratOffen = false; double mVorratMs = -1.0e12; double mInhaltGeaendertMs = -1.0e12;   // letzte Inhaltsänderung in einer Kachel des Rings
	bool vorratRechnen() {
		if (!mVorratOffen || mKlarBlock.empty() || !mKlarTex[0] || !mPsKlar) { mVorratOffen = false; return false; }
		if (zeitMs() - mVorratMs < 8.0) return true;   // höchstens ein Stück je 8 ms (die Grafikkarte bleibt frei für Bilder)
		if (zeitMs() - mInhaltGeaendertMs < 100.0) return true;   // Inhalt in der Ansicht läuft (Text, Video): Vorausrechnen wäre im nächsten Bild ungültig und nimmt der Grafik die Zeit für Bilder
		// nächster ungültiger Block zur Mitte der Ansicht (in Gebietspixeln)
		const float cx = mLetzteK.ursprungX + float(mAusB) / (2.0f * std::max(1.0f, mLetzteK.zoom)) - float(mRegX);
		const float cy = mLetzteK.ursprungY + float(mAusH) / (2.0f * std::max(1.0f, mLetzteK.zoom)) - float(mRegY);
		int best = -1; float bd = 1e30f;
		for (int by = 0; by < mKlarBlockNY; by++) for (int bx = 0; bx < mKlarBlockNX; bx++) {
			if (mKlarBlock[size_t(by) * mKlarBlockNX + bx] == mKlarGen) continue;
			const float dx = (bx + 0.5f) * KB - cx, dy = (by + 0.5f) * KB - cy, d = dx * dx + dy * dy;
			if (d < bd) { bd = d; best = by * mKlarBlockNX + bx; }
		}
		if (best < 0) { mVorratOffen = false; return false; }
		const int bx = best % mKlarBlockNX, by = best / mKlarBlockNX;
		Konstanten kv = mLetzteK; kv.regOx = mRegX; kv.regOy = mRegY; kv.regGx = std::max(mKlarB, 1); kv.regGy = std::max(mKlarH, 1);
		konstantenSchreiben(kv);
		mKlarFlaeche = 0;
		vorstufeFuerKacheln({ RECT{ mRegX + bx * KB, mRegY + by * KB, mRegX + bx * KB + KB, mRegY + by * KB + KB } });
		konstantenSchreiben(mLetzteK);
		mKontext->Flush();
		mVorratMs = zeitMs();
		return true;
	}
	// Zeitbudget je Bild für die Kachelarbeit (ms): 36 % des Bildwechsels (6 ms bei 60 Hz), mal dem Regler-Faktor aus den Present-Abständen (verpasst -> weniger)
	// 25.12.2026: Steht alles still (Ansicht seit 3 Bildern gleich, Inhalt seit 80 ms unverändert), darf ein Bild mehr rechnen: niemand sieht einen verspäteten Bildwechsel, und große Stücke
	// brauchen je Pixel viel weniger Rand (KS_RAND ringsum). FREIELUPE_STILL_MS ändert den Wert, 0 = wie vorher.
	double kachelBudgetMs() const { const double b = kachelBudgetBewegt(); return mKachelStill ? std::max(b, stillMs()) : b; }
	static double stillMs() { static const double ms = [] { wchar_t t[16]; return GetEnvironmentVariableW(L"FREIELUPE_STILL_MS", t, 16) > 0 ? _wtof(t) : 30.0; }(); return ms; }
	int mKostenKlasse = 0; double mKostenAlt[2][2] = { { -1, -1 }, { -1, -1 } };
	bool mKachelStill = false; int mStillN = 0, mStillX = INT_MIN, mStillY = INT_MIN;
	double kachelBudgetBewegt() const { static const double anteil = [] { wchar_t b[16]; return GetEnvironmentVariableW(L"FREIELUPE_KACHEL_BUDGET", b, 16) > 0 ? _wtof(b) : 0.36; }(); return std::max(1.0, std::min(8.0, anteil * mQsBudgetMs)) * double(mKachelFaktor); }
	// Kosten: je Kachel (psLupe in den Ring) und je 1000 Quellpixel Vorstufe - aus GPU-Zeitstempeln (gleitend); fehlen sie: vorsichtige Annahmen (Intel-Laptop gemessen)
	// 25.12.2026: nach 3 s Pause (Nachdenken beim Tippen) galten sofort wieder die Annahmen - ein Buchstabe brauchte dann vier Bilder statt zwei. Jetzt gilt der gemessene Wert mit
	// einem Fünftel Reserve weiter, solange er unter der Annahme liegt; stimmt er nicht mehr, bremst kachelBudgetNachBild.
	// Beide Kosten je Klasse: unter 2-fach ohne Teilpixel-Raster (viel billiger), ab 2-fach mit - sonst plante das erste Bild nach dem Zoomsprung 1,5 -> 2 ein Mehrfaches zu viel (240 ms Stillstand gemessen)
	double kostenKachel() const { return mKachelKosten <= 0 ? 0.35 : zeitMs() - mKachelKostenMs < 3000.0 ? mKachelKosten : std::min(0.35, mKachelKosten * 1.2); }
	double kostenVorstufeKpx() const { return mVorstufeKosten <= 0 ? 0.12 : zeitMs() - mVorstufeKostenMs < 3000.0 ? mVorstufeKosten : std::min(0.12, mVorstufeKosten * 1.2); }
	// Nach Present: verpasster Bildwechsel trotz Kachelarbeit -> Budget kleiner; pünktlich -> langsam wieder größer (für Treiber, deren Zeitstempel fehlen oder lügen)
	void kachelBudgetNachBild(const LARGE_INTEGER& nachPresent, const LARGE_INTEGER& f) {
		const double ab = mKachelLetztesPresent.QuadPart ? 1000.0 * double(nachPresent.QuadPart - mKachelLetztesPresent.QuadPart) / double(f.QuadPart) : 0.0;
		mKachelLetztesPresent = nachPresent;
		if (mKachelGerechnet <= 0) return;
		if (mKachelStill) { mKachelFaktor = std::min(1.0f, mKachelFaktor + 0.05f); return; }   // absichtlich große Stücke: späte Bilder sagen hier nichts über das Budget in Bewegung, es erholt sich
		if (ab > 1.5 * mQsBudgetMs && ab < 6.0 * mQsBudgetMs) mKachelFaktor = std::max(0.25f, mKachelFaktor * 0.8f);
		else if (ab > 0 && ab < 1.25 * mQsBudgetMs) mKachelFaktor = std::min(1.0f, mKachelFaktor + 0.02f);
	}
	// GPU-Zeiten der Kachelarbeit (drei Zeitstempel im selben "disjoint"-Rahmen wie die Bildzeit: vor den Vorstufen, zwischen Vorstufen und Kacheln, danach).
	// Intel meldet fast jedes Bild "disjoint" (Takt gewechselt) - die Zeitstempel sind trotzdem brauchbar; nur Unsinn (rückwärts, über 100 ms) wird verworfen.
	// 25.12.2026: nach unten schneller lernen - das erste Stück nach einer Pause läuft bei niedrigem Takt der Grafikkarte und ist mehrfach zu teuer; seit weniger Bilder
	// bis scharf nötig sind, blieb die Schätzung sonst zu hoch, und ein getippter Buchstabe brauchte bei 8-fach ein Bild mehr
	double kostenRate(double neu, double alt) const { return neu < alt && !weichAlt() ? 0.5 : 0.2; }
	void kachelZeitAbholen(int k, const D3D11_QUERY_DATA_TIMESTAMP_DISJOINT& dj) {
		if (mQKAnzahl[k] <= 0 || dj.Frequency == 0) { mQKAnzahl[k] = 0; return; }
		UINT64 a = 0, m = 0, b = 0;
		if (mKontext->GetData(mQK0[k], &a, 8, 0) == S_OK && mKontext->GetData(mQKM[k], &m, 8, 0) == S_OK && mKontext->GetData(mQK1[k], &b, 8, 0) == S_OK && m >= a && b >= m) {
			const double msV = 1000.0 * double(m - a) / double(dj.Frequency), msK = 1000.0 * double(b - m) / double(dj.Frequency);
			if (msK < 100.0) { const double j = msK / mQKAnzahl[k]; mKachelKosten = mKachelKosten < 0 ? j : mKachelKosten + kostenRate(j, mKachelKosten) * (j - mKachelKosten); mKachelKostenMs = zeitMs(); }
			if (msV < 100.0 && mQVFlaeche[k] >= 4.0) { const double j = msV / mQVFlaeche[k]; mVorstufeKosten = mVorstufeKosten < 0 ? j : mVorstufeKosten + kostenRate(j, mVorstufeKosten) * (j - mVorstufeKosten); mVorstufeKostenMs = zeitMs(); }
		}
		mQKAnzahl[k] = 0; mQVFlaeche[k] = 0;
	}
	// Planung (nur Prozessor): Fläche der Vorstufen in Tausend Quellpixeln, die Kachel (kx, ky) zusätzlich bräuchte; plan = Blöcke, die schon eingeplante Kacheln gültig machen.
	double vorstufePlan(int kx, int ky, float z, std::vector<char>& plan) const {
		if (mKlarBlock.empty() || plan.size() != mKlarBlock.size()) return 0;
		const int R = KS_RAND, P = KS_RAND;
		const int ql = int(std::floor(float(kx) * KT / z)) - 8 - mRegX, qo = int(std::floor(float(ky) * KT / z)) - 8 - mRegY;
		const int qr = int(std::ceil(float(kx + 1) * KT / z)) + 8 - mRegX, qu = int(std::ceil(float(ky + 1) * KT / z)) + 8 - mRegY;
		const int l0 = std::max(0, ql), o0 = std::max(0, qo), r0 = std::min(mKlarB, qr), u0 = std::min(mKlarH, qu);
		if (r0 <= l0 || u0 <= o0) return 0;
		auto gueltig = [&](int bx, int by) { const size_t i = size_t(by) * mKlarBlockNX + bx; return mKlarBlock[i] == mKlarGen || plan[i]; };
		bool fehlt = false;
		for (int by = o0 / KB; by * KB < u0 && !fehlt; by++) for (int bx = l0 / KB; bx * KB < r0; bx++) if (!gueltig(bx, by)) { fehlt = true; break; }
		if (!fehlt) return 0;
		const int l = std::max(0, ql - P), o = std::max(0, qo - P), re = std::min(mKlarB, qr + P), u = std::min(mKlarH, qu + P);
		int bl = INT_MAX, bo = INT_MAX, br = INT_MIN, bu = INT_MIN;
		for (int by = o / KB; by * KB < u; by++) for (int bx = l / KB; bx * KB < re; bx++) if (!gueltig(bx, by)) { bl = std::min(bl, bx); bo = std::min(bo, by); br = std::max(br, bx + 1); bu = std::max(bu, by + 1); }
		if (bl == INT_MAX) return 0;
		const int cl = std::max(0, bl * KB - R), co = std::max(0, bo * KB - R), cr = std::min(mKlarB, br * KB + R), cu = std::min(mKlarH, bu * KB + R);
		for (int by = bo; by < bu; by++) for (int bx = bl; bx < br; bx++) plan[size_t(by) * mKlarBlockNX + bx] = 1;   // (ungefähr: das Innere wird gültig)
		return double(cr - cl) * double(cu - co) / 1024.0;
	}

	// 25.12.2026, Gegenprobe FREIELUPE_WEICH_ALT=1: weiche Kacheln in jedem Bild neu zeichnen und kleine Stücke auch im Stillstand (Stand 0.2.41)
	bool mTestWeichAlt = false;
	bool weichAlt() const { static const bool an = GetEnvironmentVariableW(L"FREIELUPE_WEICH_ALT", nullptr, 0) > 0; return an || mTestWeichAlt; }

	// Der Kachelweg für ein Bild: Kacheln nachrechnen, zusammensetzen, Fehlendes billig. k: Konstanten der Ansicht (bereits im Puffer).
	// Rückgabe false = Kachelweg geht nicht (Aufrufer zeichnet direkt).
	bool kachelweg(const Konstanten& k, ID3D11PixelShader* ps, ID3D11PixelShader* billig, float ox, float oy, float z, int filter, int glaettung, POINT maus, bool wissenAn) {
		if (!ps || !billig || !ringSicher()) return false;
		ID3D11Resource* zielRes = nullptr; mZiel->GetResource(&zielRes);
		if (!zielRes) return false;
		mBildNr++;
		const uint64_t schl = kachelSchluessel(k, ps, wissenAn);
		const bool zoomAnders = std::fabs(z - mRingZoom) > 1e-6f;
		if (schl != mRingSchl || zoomAnders) {
			int feld = -1;
			const int grund = kachelSchluesselGrund(k, ps, wissenAn, feld) | (zoomAnders ? 8 : 0);
			mTaktJetzt.ungueltigGrund |= grund; if (feld >= 0) mTaktJetzt.ungueltigFeld = feld;
			mRingGen++; mRingSchl = schl; mRingZoom = z;
			const uint64_t lage = kachelLageSchluessel(z);
			if (zoomAnders || lage != mRingGeomSchl) { mRingGeom++; mRingGeomSchl = lage; }   // anderer Zoom/Bildschirm: alte Bilder passen nicht mehr
		}
		{ const int kl = z >= 2.0f ? 1 : 0;   // Kosten der anderen Zoom-Klasse weglegen und die eigenen holen
		  if (kl != mKostenKlasse) { mKostenAlt[mKostenKlasse][0] = mKachelKosten; mKostenAlt[mKostenKlasse][1] = mVorstufeKosten; mKachelKosten = mKostenAlt[kl][0]; mVorstufeKosten = mKostenAlt[kl][1]; mKostenKlasse = kl; } }
		mRingRand = glaettung == 3 ? float(KS_RAND + 8) : 8.0f;
		if (filter == 3) mRingRand += 72.0f * std::max(1.0f, mZweiMass);
		// 11.12.2026 (Flimmern smart invertiert): eine Änderung verändert die Foto-Maske nur in ihrer Nähe (Messfenster 33 Px, Schließen/Öffnen 10 Blöcke,
		// Hintergrund-Suche 3 Blöcke, Lücken-/Rahmen-/Verbindungs-Regeln bis 48 Px) - diese Kacheln werden ungültig statt des ganzen Speichers
		mRingRandDirekt = mRingRand;   // (Rand von Glättung und Filter 3 wirkt wirklich auf die Kachel; nur der Smart-Zuschlag ist Vorsicht für die Foto-Maske)
		if (filter == 4 && !mTestFotoGenAlt) mRingRand += float(KACHEL_SMART_RAND);
		const int RW = mRingNX * KT, RH = mRingNY * KT;
		const int g0x = int(std::lround(double(ox) * z)), g0y = int(std::lround(double(oy) * z));
		mStillN = (g0x == mStillX && g0y == mStillY && !zoomAnders) ? std::min(mStillN + 1, 1000) : 0; mStillX = g0x; mStillY = g0y;
		mKachelStill = !weichAlt() && mStillN >= 3 && zeitMs() - mInhaltGeaendertMs > 80.0;
		const int kx0 = kDiv(g0x, KT), kx1 = kDiv(g0x + mAusB - 1, KT), ky0 = kDiv(g0y, KT), ky1 = kDiv(g0y + mAusH - 1, KT);
		// Aufmerksamkeitspunkt (Ausgabe-Pixel der Ansicht): Schreibmarke, sonst Maus, sonst Mitte
		float ax = float(mAusB) / 2, ay = float(mAusH) / 2;
		const float mx = (float(maus.x) - ox) * z, my = (float(maus.y) - oy) * z;
		if (mMarkeZeigen) { ax = (k.markeL + k.markeR) / 2; ay = (k.markeO + k.markeU) / 2; }
		else if (mx >= 0 && my >= 0 && mx < mAusB && my < mAusH) { ax = mx; ay = my; }
		struct Kand { int kx, ky; float d; };
		std::vector<Kand> fehlt; int sichtbar = 0;
		// Weich zu zeichnende Stellen einer Kachel, deren altes scharfes Bild noch im Ring steht: die geänderten Rechtecke + AEND_RAND Quellpixel
		// (so weit reicht bikubisch; dort kann das alte Bild auch Reste des alten Inhalts zeigen), geschnitten mit Kachel und Ansicht (Ausgabe-Pixel der Ansicht).
		const float AEND_RAND = 3.0f;
		auto fussabdruck = [&](const KPlatz& p, std::vector<D3D11_RECT>* aus) {
			const int tl = std::max(0, p.kx * KT - g0x), to = std::max(0, p.ky * KT - g0y), tr = std::min(mAusB, (p.kx + 1) * KT - g0x), tu = std::min(mAusH, (p.ky + 1) * KT - g0y);
			bool etwas = false;
			for (int i = 0; i < p.nAend; i++) {
				const RECT& a = p.aend[i];
				const int l = std::max(tl, int(std::floor((float(a.left) - AEND_RAND) * z)) - g0x), o = std::max(to, int(std::floor((float(a.top) - AEND_RAND) * z)) - g0y);
				const int re = std::min(tr, int(std::ceil((float(a.right) + AEND_RAND) * z)) - g0x), u = std::min(tu, int(std::ceil((float(a.bottom) + AEND_RAND) * z)) - g0y);
				if (re <= l || u <= o) continue;
				etwas = true;
				if (aus) aus->push_back(D3D11_RECT{ l, o, re, u });
			}
			return etwas;
		};
		for (int ky = ky0; ky <= ky1; ky++) for (int kx = kx0; kx <= kx1; kx++) {
			sichtbar++;
			KPlatz& p = mRingPlatz[size_t(kMod(ky, mRingNY)) * mRingNX + kMod(kx, mRingNX)];
			if (p.kx != kx || p.ky != ky || p.gen != mRingGen) {
				const bool gleichePlatz = p.kx == kx && p.ky == ky;
				// "nie weicher als vorher" (20.12.2026): neue Generation, aber das Bild im Ring passt noch an seinen Platz -> es bleibt stehen, bis die Kachel neu gerechnet ist;
				// weich wird nur, was sich seither wirklich geändert hat (aend, von kachelnSchmutz weiter gesammelt)
				const bool behalten = gleichePlatz && !mTestGenAlt && p.geom == mRingGeom && (p.gueltig || p.alt);
				if (!gleichePlatz) { p.geaendert = p.geaendertVorher = 0; p.serie = 0; p.direktBild = 0; }
				p.kx = kx; p.ky = ky; p.gen = mRingGen; p.gueltig = false; p.seit = mBildNr; p.geom = mRingGeom;
				p.weichFest = false;   // weiche Stellen mit den neuen Einstellungen einmal neu zeichnen
				if (behalten) { if (!p.alt) { p.alt = true; p.nAend = 0; p.nieScharf = false; } mTaktJetzt.altBehalten++; }
				else { p.alt = false; p.nAend = 0; p.nieScharf = false; }
			}
			if (!p.gueltig) {
				const float cx = float(kx * KT - g0x) + KT * 0.5f - ax, cy = float(ky * KT - g0y) + KT * 0.5f - ay;
				// Reihenfolge: zuerst Kacheln, die sonst weich zu sehen wären (ohne altes Bild oder mit geänderten Stellen in der Kachel); Kacheln, die nur der
				// Einflussrand einer Änderung daneben berührt, zeigen ihr altes scharfes Bild (sieht gleich aus) und kommen zuletzt dran
				const bool nurRand = p.alt && !mTestAltBillig && !fussabdruck(p, nullptr);
				fehlt.push_back({ kx, ky, cx * cx + cy * cy + (nurRand ? 1.0e12f : 0.0f) });
			}
		}
		std::sort(fehlt.begin(), fehlt.end(), [](const Kand& a, const Kand& b) { return a.d < b.d; });
		// Laufender Inhalt (Text scrollt, Video): Kacheln, deren Inhalt sich mindestens dreimal in Folge (je höchstens 3 Bilder Abstand) und zuletzt vor weniger als 6 Bildern geändert hat, werden nicht
		// scharf gerechnet - ihre Vorstufe wäre im nächsten Bild schon wieder ungültig (gemessen am Laptop: 25 Kacheln + 120 kPx Vorstufe je Bild umsonst, jedes 2. Bild
		// einen Bildwechsel zu spät, 40 statt 55 Bilder/s). Sie bleiben billig (bikubisch), bis der Inhalt ~100 ms still steht. Einzelne Änderungen (ein getippter
		// Buchstabe) zählen nicht als laufend und werden sofort geschärft - sonst flackerte beim Schreiben das Wort zwischen weich und scharf.
		int ruhig = int(fehlt.size());
		if (!mTestKachelN) {
			auto laeuft = [&](const Kand& c) {
				const KPlatz& p = mRingPlatz[size_t(kMod(c.ky, mRingNY)) * mRingNX + kMod(c.kx, mRingNX)];
				if (!weichAlt() && !mTestRandAlt && zeitMs() - p.geaendertMs >= KACHEL_RUHE_MS) return false;   // 25.12.2026: die Bilder zählen nur bei 60/s als Zeit; kommen sie langsamer, reichen 100 ms Ruhe
				if (!kachelLaeuftKlein(p.serie, mBildNr, p.geaendert, p.geaendertVorher, mScharfAlt, p.klein, p.geaendertMs - p.serieSeitMs)) return false;
				// 21.12.2026: eine Kachel OHNE altes scharfes Bild (sonst ganz weich) läuft nur, wenn die Änderungen sie selbst treffen - nicht nur der Einflussrand der
				// smarten Invertierung. Mit altem Bild bleibt es wie bisher (sie zeigt ihr scharfes Bild, weich nur an echt geänderten Stellen in ihr).
				return mTestRandAlt || (p.alt && !p.nieScharf) || mBildNr - p.direktBild < kachelRuheBilder(p.geaendert - p.geaendertVorher, mScharfAlt);
			};
			ruhig = int(std::stable_partition(fehlt.begin(), fehlt.end(), [&](const Kand& c) { return !laeuft(c); }) - fehlt.begin());
		}
		// Auswahl nach Zeitbudget: Kacheln am Aufmerksamkeitspunkt zuerst, je Kachel ihre Kosten samt der Vorstufen, die sie zusätzlich braucht (Planung auf dem Prozessor)
		if (glaettung == 3 && !fehlt.empty()) gebietPlanenKachel(kx0, kx1, ky0, ky1, z);
		int n = 0; double geplantMs = 0;
		{
			const double budget = kachelBudgetMs(), kT = kostenKachel(), kV = kostenVorstufeKpx();
			std::vector<char> plan(glaettung == 3 ? mKlarBlock.size() : 0, 0);
			double summe = 0;
			for (int i = 0; i < ruhig; i++) {
				const Kand& c = fehlt[size_t(i)];
				if (mTestKachelN > 0) { if (n >= mTestKachelN) break; n++; continue; }
				const double v = glaettung == 3 ? vorstufePlan(c.kx, c.ky, z, plan) : 0.0;
				const double kosten = kT + kV * v;
				if (n > 0 && summe + kosten > budget) break;
				summe += kosten; n++;
			}
			geplantMs = summe;
		}
		mKachelBegrenzt = n < int(fehlt.size());
		// GPU-Zeit der Kachelarbeit messen: vor den Vorstufen (K0), danach (KM), nach den Kacheln (K1)
		const int qi = mQNr % 4; const bool zeitMessen = mGpuMisst && mQK0[qi] && mQKM[qi] && mQK1[qi] && n > 0;
		if (zeitMessen) mKontext->End(mQK0[qi]);
		// Vorstufen (kantenscharf) für die zu rechnenden Kacheln
		long long vorstufeFlaeche = 0;
		if (glaettung == 3 && n > 0) {
			std::vector<RECT> q;
			for (int i = 0; i < n; i++) {
				const int kx = fehlt[size_t(i)].kx, ky = fehlt[size_t(i)].ky;
				q.push_back(RECT{ int(std::floor(float(kx) * KT / z)) - 8, int(std::floor(float(ky) * KT / z)) - 8, int(std::ceil(float(kx + 1) * KT / z)) + 8, int(std::ceil(float(ky + 1) * KT / z)) + 8 });
			}
			Konstanten kv = k; kv.regOx = mRegX; kv.regOy = mRegY; kv.regGx = std::max(mKlarB, 1); kv.regGy = std::max(mKlarH, 1);
			mLetzteK = kv; konstantenSchreiben(kv);
			mKlarFlaeche = 0; vorstufeFuerKacheln(q); vorstufeFlaeche = mKlarFlaeche;
			mTaktJetzt.reserve |= int(std::min<long long>(vorstufeFlaeche / 1024, 100000)) << 2;   // Takt-Protokoll: Vorstufen-Fläche (Tausend Quellpixel)
		}
		if (zeitMessen) mKontext->End(mQKM[qi]);
		if (glaettung == 3 && n > 0) { // nur Kacheln rechnen, deren Vorstufen jetzt gültig sind (sonst bleiben sie für dieses Bild billig)
			auto gut = [&](const Kand& c) {
				const int l0 = std::max(0, int(std::floor(float(c.kx) * KT / z)) - 8 - mRegX), o0 = std::max(0, int(std::floor(float(c.ky) * KT / z)) - 8 - mRegY);
				const int r0 = std::min(mKlarB, int(std::ceil(float(c.kx + 1) * KT / z)) + 8 - mRegX), u0 = std::min(mKlarH, int(std::ceil(float(c.ky + 1) * KT / z)) + 8 - mRegY);
				for (int by = o0 / KB; by * KB < u0; by++) for (int bx = l0 / KB; bx * KB < r0; bx++) if (mKlarBlock[size_t(by) * mKlarBlockNX + bx] != mKlarGen) return false;
				return true;
			};
			// Alle sichtbaren Kacheln, deren Vorstufen jetzt gültig sind, kommen dazu (sie kosten nur noch psLupe, ~0,1 ms) - sonst zerstört das nächste Stück
			// Vorstufen den Rand dieses Stücks, bevor seine Kacheln dran waren (gemessen: viele Bilder mit Vorstufen, aber ohne fertige Kachel).
			const int geplant = n;
			const auto mitte = mTestKachelN > 0 ? std::stable_partition(fehlt.begin(), fehlt.begin() + n, gut) : std::stable_partition(fehlt.begin(), fehlt.end(), gut);
			const int gueltig = int(mitte - fehlt.begin());
			const int extra = std::max(4, std::min(64, int((kachelBudgetMs() * 1.3 - geplantMs) / kostenKachel())));
			n = mTestKachelN > 0 ? gueltig : std::min(gueltig, geplant + extra);
			mKachelBegrenzt = true;
		}
		Konstanten kk = mLetzteK;   // (mit dem Gebiet der Vorstufen)
		// Kacheln in den Ring rechnen, je Ring-Viertel ein Ursprung
		if (n > 0) {
			vollbildZustand(mRingZiel, float(RW), float(RH));
			mKontext->PSSetShader(ps, nullptr, 0);
			lupeEingabenBinden(glaettung, wissenAn);
			std::vector<int> erledigt(size_t(n), 0);
			for (int i = 0; i < n; i++) {
				if (erledigt[size_t(i)]) continue;
				const int vx = kDiv(fehlt[size_t(i)].kx, mRingNX), vy = kDiv(fehlt[size_t(i)].ky, mRingNY);
				std::vector<D3D11_RECT> sch;
				for (int j = i; j < n; j++) {
					const Kand& c = fehlt[size_t(j)];
					if (erledigt[size_t(j)] || kDiv(c.kx, mRingNX) != vx || kDiv(c.ky, mRingNY) != vy) continue;
					erledigt[size_t(j)] = 1;
					const int sx = kMod(c.kx, mRingNX) * KT, sy = kMod(c.ky, mRingNY) * KT;
					sch.push_back(D3D11_RECT{ sx, sy, sx + KT, sy + KT });
					KPlatz& p = mRingPlatz[size_t(kMod(c.ky, mRingNY)) * mRingNX + kMod(c.kx, mRingNX)];
					p.gueltig = true; p.alt = false; p.nAend = 0; p.weichFest = p.nieScharf = false;
				}
				// Ring-Pixel s gehört zu Ausgabe-Raster G = s + v * Ringbreite: Ursprung = v * Ringbreite / zoom
				kk.ursprungX = float(double(vx) * RW / z); kk.ursprungY = float(double(vy) * RH / z);
				konstantenSchreiben(kk);
				zeichneMitScheren(sch);
			}
			lupeEingabenLoesen(glaettung, wissenAn);
		}
		if (zeitMessen) { mKontext->End(mQK1[qi]); mQKAnzahl[qi] = n; mQVFlaeche[qi] = double(vorstufeFlaeche) / 1024.0; }
		mKachelGerechnet = n;
		// 25.12.2026: Weiche Stellen, die nicht gerade laufen, EINMAL in den Ring zeichnen und stehen lassen. Vorher zeichnete jedes Bild die ganze weiche Fläche neu (Vollbild: 10 bis 25 ms je Bild),
		// die Bilder kamen zu spät, der Regler (kachelBudgetNachBild) drosselte das Schärfen auf 5 Kacheln je Bild - nach dem Scrollen dauerte es bei 2-fach über eine Sekunde.
		if (!mTestAltBillig && !weichAlt() && n < int(fehlt.size())) {
			std::vector<char> dran(fehlt.size(), 0); bool etwas = false;
			for (size_t i = size_t(n); i < fehlt.size(); i++) {
				KPlatz& p = mRingPlatz[size_t(kMod(fehlt[i].ky, mRingNY)) * mRingNX + kMod(fehlt[i].kx, mRingNX)];
				if (p.weichFest || (p.geaendert != 0 && mBildNr - p.geaendert < 3 && zeitMs() - p.geaendertMs < KACHEL_RUHE_MS)) continue;   // läuft gerade: direkt in die Ausgabe wie bisher
				if (!p.alt) {
					p.alt = true; p.nieScharf = true; p.nAend = 1;
					p.aend[0] = RECT{ LONG(std::floor(float(p.kx) * KT / z)) - 3, LONG(std::floor(float(p.ky) * KT / z)) - 3, LONG(std::ceil(float(p.kx + 1) * KT / z)) + 3, LONG(std::ceil(float(p.ky + 1) * KT / z)) + 3 };
				}
				p.weichFest = true;
				if (p.nAend > 0) { dran[i] = 1; etwas = true; }
			}
			if (etwas) {
				vollbildZustand(mRingZiel, float(RW), float(RH));
				mKontext->PSSetShader(billig, nullptr, 0);
				lupeEingabenBinden(2, wissenAn);
				Konstanten kw = mLetzteK;
				for (size_t i = size_t(n); i < fehlt.size(); i++) {
					if (!dran[i]) continue;
					const int vx = kDiv(fehlt[i].kx, mRingNX), vy = kDiv(fehlt[i].ky, mRingNY);
					std::vector<D3D11_RECT> sch;
					for (size_t j = i; j < fehlt.size(); j++) {
						const Kand& c = fehlt[j];
						if (!dran[j] || kDiv(c.kx, mRingNX) != vx || kDiv(c.ky, mRingNY) != vy) continue;
						dran[j] = 0;
						const KPlatz& p = mRingPlatz[size_t(kMod(c.ky, mRingNY)) * mRingNX + kMod(c.kx, mRingNX)];
						for (int q = 0; q < p.nAend; q++) {   // wie fussabdruck, aber für die ganze Kachel (nicht auf die Ansicht beschnitten) und in Ring-Pixeln
							const RECT& a = p.aend[q];
							const int l = std::max(c.kx * KT, int(std::floor((float(a.left) - AEND_RAND) * z))) - vx * RW, o = std::max(c.ky * KT, int(std::floor((float(a.top) - AEND_RAND) * z))) - vy * RH;
							const int re = std::min((c.kx + 1) * KT, int(std::ceil((float(a.right) + AEND_RAND) * z))) - vx * RW, u = std::min((c.ky + 1) * KT, int(std::ceil((float(a.bottom) + AEND_RAND) * z))) - vy * RH;
							if (re > l && u > o) sch.push_back(D3D11_RECT{ l, o, re, u });
						}
					}
					if (sch.empty()) continue;
					kw.ursprungX = float(double(vx) * RW / z); kw.ursprungY = float(double(vy) * RH / z);
					konstantenSchreiben(kw);
					zeichneMitScheren(sch);
				}
				lupeEingabenLoesen(2, wissenAn);
			}
		}
		// Zusammensetzen: höchstens 4 Kopien aus dem Ring in den Bildpuffer
		{
			ID3D11RenderTargetView* keins = nullptr; mKontext->OMSetRenderTargets(1, &keins, nullptr);
			int sx[2][3], sy[2][3];
			const int nxs = ringStuecke(g0x, mAusB, RW, sx), nys = ringStuecke(g0y, mAusH, RH, sy);
			for (int a = 0; a < nys; a++) for (int b = 0; b < nxs; b++) {
				const D3D11_BOX box{ UINT(sx[b][0]), UINT(sy[a][0]), 0, UINT(sx[b][0] + sx[b][1]), UINT(sy[a][0] + sy[a][1]), 1 };
				mKontext->CopySubresourceRegion(zielRes, 0, UINT(sx[b][2]), UINT(sy[a][2]), 0, mRing, 0, &box);
			}
		}
		zielRes->Release();
		// Noch fehlende sichtbare Kacheln: billig direkt in die Ausgabe
		// (Kacheln mit altem scharfem Bild: nur die geänderten Stellen; das alte Bild steht schon aus dem Zusammensetzen in der Ausgabe)
		std::vector<D3D11_RECT> rest; int maxAlter = 0, billigKacheln = 0; long long billigFlaeche = 0;
		for (int i = n; i < int(fehlt.size()); i++) {
			const Kand& c = fehlt[size_t(i)];
			const KPlatz& p = mRingPlatz[size_t(kMod(c.ky, mRingNY)) * mRingNX + kMod(c.kx, mRingNX)];
			const size_t vorher = rest.size();
			if (p.alt && !mTestAltBillig) fussabdruck(p, &rest);
			else {
				const int l = std::max(0, c.kx * KT - g0x), o = std::max(0, c.ky * KT - g0y), r = std::min(mAusB, (c.kx + 1) * KT - g0x), u = std::min(mAusH, (c.ky + 1) * KT - g0y);
				if (r > l && u > o) rest.push_back(D3D11_RECT{ l, o, r, u });
			}
			if (rest.size() > vorher) billigKacheln++;
			for (size_t j = vorher; j < rest.size(); j++) billigFlaeche += (long long)(rest[j].right - rest[j].left) * (rest[j].bottom - rest[j].top);
			if (p.weichFest) rest.resize(vorher);   // steht schon weich im Ring und damit in der Ausgabe
			maxAlter = std::max(maxAlter, int(mBildNr - p.seit) + 1);
		}
		konstantenSchreiben(mLetzteK);   // Konstanten der Ansicht (die Überlagerungen danach erwarten sie)
		vollbildZustand(mZiel, float(mAusB), float(mAusH));
		if (!rest.empty()) {
			mKontext->PSSetShader(billig, nullptr, 0);
			lupeEingabenBinden(2, wissenAn);
			zeichneMitScheren(rest);
			lupeEingabenLoesen(2, wissenAn);
		}
		mKachelnOffen = n < int(fehlt.size());   // auch Kacheln, die ihr altes Bild zeigen, bald neu rechnen
		mKachelnBillig = billigKacheln; mKachelnBilligFlaeche = billigFlaeche;
		mVorratOffen = glaettung == 3 && !mTestKachelN;   // im Leerlauf Vorstufen vorausrechnen (vorratRechnen)
		mTaktJetzt.billigKpx = int(std::min<long long>(billigFlaeche / 1024, 1000000));
		mTaktJetzt.kachelnScharf = n; mTaktJetzt.kachelnBillig = billigKacheln; mTaktJetzt.kachelnSichtbar = sichtbar; mTaktJetzt.maxAlter = maxAlter; mTaktJetzt.weg = 1; mTaktJetzt.kostenKachelMs = kostenKachel(); mTaktJetzt.kostenVorstufeMs = kostenVorstufeKpx();
		return true;
	}

public:
	// ---------- Prüfung: Bildgleichheit Kachelspeicher gegen direkten Weg (Selbsttest mit WARP; lupenprobe --kachel-gleichheit auch auf der Grafikkarte) ----------
	// Testbild: links eine Szene wie im Windows-Kontrastmodus (gelbe/weiße/grüne ClearType-Schrift auf Schwarz, dicke farbige Rahmen), rechts Schrift auf Papier
	// und ein Verlauf. Je Fall: direkt gerechnet (A) gegen Kachelspeicher (B, alle Kacheln in einem Bild), Kachelspeicher mit kleinem Budget über mehrere Bilder,
	// Verschieben der Ansicht, geänderter Inhalt mit Änderungs-Rechteck. Erlaubt: höchstens 1 Stufe Abweichung je Kanal. Gegenproben: das billige erste Bild
	// weicht sichtbar ab; geänderter Inhalt OHNE Änderungs-Rechteck bleibt im Speicher alt (die Prüfung würde Veralten also bemerken).
	void kachelPruefung(const std::wstring& ordner, bool hardware, const std::function<void(bool, const std::string&)>& pruefe, const std::function<void(const std::string&)>& zeile) {
		const int B = 1280, H = 720, aB = 960, aH = 540;
		mBreite = B; mHoehe = H; mAusB = aB; mAusH = aH; mBildschirm = RECT{ 0, 0, 0, 0 }; mTestSynchron = true;
		const char* geraetName = hardware ? "Grafikkarte" : "WARP";
		const std::string vor = std::string("Kachelspeicher (") + geraetName + "): ";
		D3D_FEATURE_LEVEL stufen[] = { D3D_FEATURE_LEVEL_11_0 };
		HRESULT hr = D3D11CreateDevice(nullptr, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, stufen, 1, D3D11_SDK_VERSION, &mGeraet, nullptr, &mKontext);
		if (SUCCEEDED(hr)) hr = shaderAufbauen();
		if (FAILED(hr)) { pruefe(false, vor + "Gerät/Shader " + std::to_string(int(hr))); return; }
		auto quelleMalen = [&](int variante) {
			std::vector<uint32_t> q(size_t(B) * H);
			BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = B; bi.bmiHeader.biHeight = -H;
			bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
			void* bits = nullptr; HDC dc = CreateCompatibleDC(nullptr);
			HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0); HGDIOBJ alt = SelectObject(dc, bmp);
			RECT links{ 0, 0, B / 2, H }, rechts{ B / 2, 0, B, H };
			FillRect(dc, &links, (HBRUSH)GetStockObject(BLACK_BRUSH)); FillRect(dc, &rechts, (HBRUSH)GetStockObject(WHITE_BRUSH));
			HBRUSH gruen = CreateSolidBrush(RGB(0x3F, 0xF2, 0x3F)), cyan = CreateSolidBrush(RGB(0x1A, 0xEB, 0xFF)), gelb = CreateSolidBrush(RGB(0xFF, 0xFF, 0x00));
			for (int i = 0; i < 3; i++) {   // dicke farbige Rahmen wie Bedienelemente im Kontrastmodus
				const int x = 30 + i * 200, d = 2 + i * 2;
				RECT a{ x, 380, x + 170, 380 + d }, b{ x, 470, x + 170, 470 + d }, c{ x, 380, x + d, 470 + d }, e{ x + 170 - d, 380, x + 170, 470 + d };
				FillRect(dc, &a, i == 1 ? cyan : gruen); FillRect(dc, &b, i == 1 ? cyan : gruen); FillRect(dc, &c, gelb); FillRect(dc, &e, gelb);
			}
			SetBkMode(dc, TRANSPARENT);
			const wchar_t* text = L"Kontrast: Äpfel, Öl, Übung 0123456789 Hamburg";
			int y = 20;
			for (int px : { 11, 13, 16, 22, 32 }) {
				HFONT f = CreateFontW(-px, 0, 0, 0, px >= 22 ? FW_BOLD : FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
				HGDIOBJ af = SelectObject(dc, f);
				SetTextColor(dc, px == 13 ? RGB(0xFF, 0xFF, 0xFF) : px == 16 ? RGB(0x3F, 0xF2, 0x3F) : RGB(0xFF, 0xFF, 0x00)); TextOutW(dc, 12, y, text, int(wcslen(text)));
				SetTextColor(dc, RGB(0, 0, 0)); TextOutW(dc, B / 2 + 12, y, text, int(wcslen(text)));
				SelectObject(dc, af); DeleteObject(f); y += px + 16;
			}
			DeleteObject(gruen); DeleteObject(cyan); DeleteObject(gelb);
			GdiFlush();
			memcpy(q.data(), bits, q.size() * 4);
			for (int yy = 420; yy < 700; yy++) for (int xx = B / 2 + 40; xx < B - 40; xx++) q[size_t(yy) * B + xx] = (uint32_t((xx * 7 + yy) & 255) << 16) | (uint32_t((yy * 255) / H) << 8) | uint32_t((xx * 255) / B);   // Verlauf ("Foto")
			if (variante == 1) for (int yy = 200; yy < 260; yy++) for (int xx = 300; xx < 420; xx++) q[size_t(yy) * B + xx] = (((xx / 6) + (yy / 6)) & 1) ? 0xFFFF00u : 0x000000u;   // geänderter Inhalt
			for (auto& v : q) v |= 0xFF000000u;
			SelectObject(dc, alt); DeleteObject(bmp); DeleteDC(dc);
			return q;
		};
		const std::vector<uint32_t> q0 = quelleMalen(0), q1 = quelleMalen(1);
		D3D11_TEXTURE2D_DESC td{}; td.Width = aB; td.Height = aH; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_RENDER_TARGET;
		ID3D11Texture2D* ziel = nullptr; ID3D11Texture2D* lager = nullptr;
		hr = quelleAnlegen(q0.data());
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &ziel);
		if (SUCCEEDED(hr)) hr = mGeraet->CreateRenderTargetView(ziel, nullptr, &mZiel);
		td.BindFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
		if (SUCCEEDED(hr)) hr = mGeraet->CreateTexture2D(&td, nullptr, &lager);
		if (FAILED(hr)) { freigeben(lager); freigeben(ziel); pruefe(false, vor + "Texturen"); return; }
		schreibeBmp(ordner + L"\\kachel-quelle.bmp", (const uint8_t*)q0.data(), UINT(B) * 4, B, H);
		auto lesen = [&] {
			std::vector<uint32_t> bild(size_t(aB) * aH);
			mKontext->CopyResource(lager, ziel);
			D3D11_MAPPED_SUBRESOURCE ms;
			if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) { for (int yy = 0; yy < aH; yy++) memcpy(&bild[size_t(yy) * aB], (const uint8_t*)ms.pData + size_t(yy) * ms.RowPitch, size_t(aB) * 4); mKontext->Unmap(lager, 0); }
			return bild;
		};
		auto quelleSetzen = [&](const std::vector<uint32_t>& q) { mKontext->UpdateSubresource(mKopie, 0, nullptr, q.data(), UINT(B * 4), 0); mMipsAlt = true; };
		struct Diff { int maxD = 0; long long ueber1 = 0; };
		auto vergleich = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
			Diff d;
			for (size_t i = 0; i < a.size(); i++) {
				int m = 0; for (int s = 0; s < 24; s += 8) m = std::max(m, std::abs(int((a[i] >> s) & 255) - int((b[i] >> s) & 255)));
				d.maxD = std::max(d.maxD, m); if (m > 1) d.ueber1++;
			}
			return d;
		};
		const POINT keineMaus{ -100000, -100000 };
		const int altE = gEntfaerben.load(); gEntfaerben = 1;
		auto bild = [&](int modus, float ox, float oy, float z, int f, int g) { mKachelModus = modus; rendern(ox, oy, z, keineMaus, f, g, 0.0f, false); return lesen(); };
		struct Fall { float z; int g; int f; float ox, oy; };
		const Fall faelle[] = { { 4, 3, 0, 31.25f, 45.5f }, { 8, 3, 0, 12.0f, 330.375f }, { 4, 3, 1, 401.0f, 60.25f }, { 3, 3, 0, 20.0f, 10.0f }, { 2.5f, 3, 0, 7.2f, 300.4f }, { 6, 2, 0, 500.0f, 400.0f }, { 4, 0, 5, 100.0f, 100.0f }, { 4, 1, 2, 600.0f, 410.0f } };
		auto txtF = [](float v) { char b[32]; snprintf(b, sizeof b, "%g", double(v)); return std::string(b); };
		int nr = 0;
		for (const Fall& c : faelle) {
			nr++;
			quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true);
			const float ox = float(std::nearbyint(double(c.ox) * c.z) / c.z), oy = float(std::nearbyint(double(c.oy) * c.z) / c.z);
			const std::string fallName = "Zoom " + txtF(c.z) + ", Glättung " + std::to_string(c.g) + ", Filter " + std::to_string(c.f);
			// Vergleichsbild direkt, aber mit den Vorstufen im selben Gebiet wie der Kachelweg: die Vorstufen-Texturen werden über Textur-Koordinaten relativ zum Gebiet
			// gelesen; ein anderes Gebiet lässt an Zellgrenzen schon im alten Weg einzelne Pixel kippen (Selbsttest "Gebiet verschieben": bis 40 Stufen erlaubt).
			mTestGebietWieKachel = c.g == 3;
			const std::vector<uint32_t> a = bild(0, ox, oy, c.z, c.f, c.g);
			mTestGebietWieKachel = false;
			mTestKachelN = 4096;
			const std::vector<uint32_t> b = bild(2, ox, oy, c.z, c.f, c.g);
			const Diff d1 = vergleich(a, b);
			if (c.g == 3) {   // dazu: direkt mit dem eigenen Gebiet des alten Wegs (so wie bisher gezeichnet wurde)
				klarUngueltig();
				const std::vector<uint32_t> ae = bild(0, ox, oy, c.z, c.f, c.g);
				const Diff de = vergleich(ae, b);
				pruefe(de.ueber1 * 1000 <= (long long)ae.size() && de.maxD <= 40, vor + "Zoom " + txtF(c.z) + ", Filter " + std::to_string(c.f) + ": Speicher gegen direkt mit eigenem Gebiet: " + std::to_string(de.ueber1) + " Pixel über 1 Stufe (höchstens 1 Promille erlaubt), größte " + std::to_string(de.maxD) + " (wie Selbsttest Gebiet verschieben: höchstens 40)");
				kachelnSchmutz({}, true); (void)bild(2, ox, oy, c.z, c.f, c.g);
			}
			pruefe(mTaktJetzt.weg == 1 && d1.maxD <= 1, vor + fallName + ": ruhendes Bild aus dem Speicher = direkt gerechnet (größte Abweichung " + std::to_string(d1.maxD) + " Stufen, " + std::to_string(d1.ueber1) + " Pixel über 1)");
			if (nr == 1 || d1.maxD > 1) {
				schreibeBmp(ordner + L"\\kachel-" + std::to_wstring(nr) + L"-direkt.bmp", (const uint8_t*)a.data(), UINT(aB) * 4, aB, aH);
				schreibeBmp(ordner + L"\\kachel-" + std::to_wstring(nr) + L"-speicher.bmp", (const uint8_t*)b.data(), UINT(aB) * 4, aB, aH);
			}
			if (nr > 3) continue;   // die aufwendigeren Abläufe nur für die ersten drei Fälle
			// Kleines Budget: mehrere Bilder bis alles scharf; das erste ist (Gegenprobe) noch sichtbar billig
			kachelnSchmutz({}, true); mTestKachelN = 3;
			if (c.g == 3) {   // Vorstufen-Texturen mit Unsinn füllen: alte (zufällig richtige) Werte dürfen nichts verdecken - die Blöcke müssen wirklich aus frischen Eingaben entstehen
				const float muell[4] = { 0.7f, 0.05f, 0.9f, 0.33f };
				for (auto* z : mKlarZiel) if (z) mKontext->ClearRenderTargetView(z, muell);
				for (auto* z : mSrZiel) if (z) mKontext->ClearRenderTargetView(z, muell);
				klarUngueltig();
			}
			const std::vector<uint32_t> erstes = bild(2, ox, oy, c.z, c.f, c.g);
			const Diff dg = vergleich(a, erstes);
			int bilder = 1; std::vector<uint32_t> fertig = erstes;
			while (mKachelnOffen && bilder < 400) { fertig = bild(2, ox, oy, c.z, c.f, c.g); bilder++; }
			const Diff d2 = vergleich(a, fertig);
			if (d2.maxD > 1) { schreibeBmp(ordner + L"\\kachel-" + std::to_wstring(nr) + L"-budget3.bmp", (const uint8_t*)fertig.data(), UINT(aB) * 4, aB, aH); schreibeBmp(ordner + L"\\kachel-" + std::to_wstring(nr) + L"-direkt.bmp", (const uint8_t*)a.data(), UINT(aB) * 4, aB, aH); }
			pruefe(dg.maxD > 8, vor + fallName + ": Gegenprobe - erstes Bild mit 3 Kacheln Budget ist noch billig (Abweichung " + std::to_string(dg.maxD) + " Stufen)");
			pruefe(!mKachelnOffen && d2.maxD <= 1, vor + fallName + ": 3 Kacheln je Bild - nach " + std::to_string(bilder) + " Bildern alles scharf und gleich (Abweichung " + std::to_string(d2.maxD) + ")");
			// Ansicht verschieben (keine ganzen Kacheln): gespeicherte Kacheln weiter benutzt, neue dazu
			mTestKachelN = 4096;
			const float ox2 = ox + 37.0f / c.z, oy2 = oy + 21.0f / c.z;
			const std::vector<uint32_t> a2 = bild(0, ox2, oy2, c.z, c.f, c.g);
			const std::vector<uint32_t> b2 = bild(2, ox2, oy2, c.z, c.f, c.g);
			const int neu = mTaktJetzt.kachelnScharf, sicht = mTaktJetzt.kachelnSichtbar;
			const Diff d3 = vergleich(a2, b2);
			pruefe(d3.maxD <= 1 && neu < sicht, vor + fallName + ": Ansicht verschoben - " + std::to_string(neu) + " von " + std::to_string(sicht) + " Kacheln neu gerechnet, Bild gleich (Abweichung " + std::to_string(d3.maxD) + ")");
			// Inhalt ändert sich: mit Änderungs-Rechteck gleich; ohne (Gegenprobe) bleibt das alte Bild im Speicher
			quelleSetzen(q1);
			const std::vector<uint32_t> veraltet = bild(2, ox2, oy2, c.z, c.f, c.g);
			const std::vector<RECT> aend{ RECT{ 300, 200, 420, 260 } };
			kachelnSchmutz(aend, false); klarSchmutz(aend, false);
			const std::vector<uint32_t> b3 = bild(2, ox2, oy2, c.z, c.f, c.g);
			const int neu3 = mTaktJetzt.kachelnScharf;
			klarUngueltig();   // Vergleichsbild: direkt, Vorstufen ganz neu aus dem neuen Inhalt
			const std::vector<uint32_t> a3 = bild(0, ox2, oy2, c.z, c.f, c.g);
			const Diff dv = vergleich(a3, veraltet);
			const Diff d4 = vergleich(a3, b3);
			const bool imBild = 420.0f > ox2 && 300.0f < ox2 + float(aB) / c.z && 260.0f > oy2 && 200.0f < oy2 + float(aH) / c.z;
			if (imBild) pruefe(dv.maxD > 8, vor + fallName + ": Gegenprobe - geänderter Inhalt ohne Änderungs-Rechteck bleibt im Speicher alt (Abweichung " + std::to_string(dv.maxD) + ")");
			pruefe(d4.maxD <= 1 && neu3 < sicht, vor + fallName + ": geänderter Inhalt mit Änderungs-Rechteck - " + std::to_string(neu3) + " Kacheln neu, Bild gleich (Abweichung " + std::to_string(d4.maxD) + ")");
		}
		// 25.12.2026: weiche Kacheln werden einmal in den Ring gezeichnet und stehen gelassen (weichFest) - Bild für Bild gleich wie jedes Mal neu gezeichnet
		for (const Fall& c : { Fall{ 2, 3, 0, 33.0f, 21.0f }, Fall{ 4, 3, 1, 61.25f, 45.5f }, Fall{ 3, 3, 0, 20.0f, 10.0f } }) {
			const float ox = float(std::nearbyint(double(c.ox) * c.z) / c.z), oy = float(std::nearbyint(double(c.oy) * c.z) / c.z);
			const std::vector<RECT> aend{ RECT{ 0, 0, B, H } };   // q1 unterscheidet sich nur in einem Teil, gemeldet wird alles
			std::vector<uint32_t> reihe[2][4]; long long vfl = 0, vflVoll = 1;
			for (int alt = 0; alt < 2; alt++) {
				mTestWeichAlt = alt == 1; mTestKachelN = 1;
				quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true); klarUngueltig();
				if (alt == 0 && c.z == 2.0f) srFreigeben();   // wie beim ersten Sprung über 2-fach
				reihe[alt][0] = bild(2, ox, oy, c.z, c.f, c.g);
				if (alt == 0) { vfl = mKlarFlaeche; vflVoll = std::max(1LL, mKlarFlaecheVoll); }
				reihe[alt][1] = bild(2, ox, oy, c.z, c.f, c.g);
				quelleSetzen(q1);
				reihe[alt][2] = bild(2, ox, oy, c.z, c.f, c.g);   // Inhalt ohne Meldung
				kachelnSchmutz(aend, false); klarSchmutz(aend, false);
				reihe[alt][3] = bild(2, ox, oy, c.z, c.f, c.g);
			}
			mTestWeichAlt = false;
			const Diff w0 = vergleich(reihe[0][0], reihe[1][0]), w1 = vergleich(reihe[0][1], reihe[1][1]), w2 = vergleich(reihe[0][2], reihe[1][2]), w3 = vergleich(reihe[0][3], reihe[1][3]);
			const std::string n = "weiche Kacheln einmal gezeichnet, Zoom " + txtF(c.z) + ": ";
			pruefe(w0.maxD <= 1 && w1.maxD <= 1 && w3.maxD <= 1, vor + n + "Bild gleich wie jedes Mal neu gezeichnet, auch nach geändertem Inhalt (Abweichung " + std::to_string(w0.maxD) + "/" + std::to_string(w1.maxD) + "/" + std::to_string(w3.maxD) + ")");
			if (c.z == 2.0f) {
				pruefe(w2.maxD > 8, vor + n + "Gegenprobe - geänderter Inhalt ohne Meldung bleibt im Ring stehen, die weichen Stellen kommen also wirklich von dort (Abweichung " + std::to_string(w2.maxD) + ")");
				pruefe(vfl * 2 < vflVoll, vor + "erstes Stück mit neu angelegten Raster-Texturen rechnet nur sein eigenes Gebiet (" + std::to_string(vfl / 1024) + " von " + std::to_string(vflVoll / 1024) + " Tausend Quellpixeln)");
			}
		}
		{ // Generation: anderer Filter = alles neu, danach ruht der Speicher
			quelleSetzen(q0); mTestKachelN = 4096;
			(void)bild(2, 40.0f, 40.0f, 4.0f, 0, 3);
			(void)bild(2, 40.0f, 40.0f, 4.0f, 1, 3);
			const int n1 = mTaktJetzt.kachelnScharf, s1 = mTaktJetzt.kachelnSichtbar;
			(void)bild(2, 40.0f, 40.0f, 4.0f, 1, 3);
			const int n2 = mTaktJetzt.kachelnScharf;
			pruefe(n1 == s1 && n2 == 0, vor + "anderer Filter rechnet alle " + std::to_string(s1) + " Kacheln neu (" + std::to_string(n1) + "), danach ruht der Speicher (" + std::to_string(n2) + " neu)");
		}
		{ // 29.11.2026: Änderungs-Rechtecke prüfen (aenderungPruefen) - unverändert neu gemalte Stellen fallen weg, echte Änderungen bleiben (Gegenprobe).
		  // Vorher (ohne Renderziel) verwarf Intel-Grafik nie etwas; WARP und AMD verhielten sich anders - darum hier auf beiden Geräten.
			quelleSetzen(q0);
			const bool kopieNeuAlt = mKopieNeu; mKopieNeu = false;
			D3D11_TEXTURE2D_DESC nd{}; nd.Width = B; nd.Height = H; nd.MipLevels = 1; nd.ArraySize = 1; nd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; nd.SampleDesc.Count = 1; nd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
			D3D11_SUBRESOURCE_DATA sd{ q1.data(), UINT(B * 4), 0 };
			ID3D11Texture2D* neuTex = nullptr;
			if (SUCCEEDED(mGeraet->CreateTexture2D(&nd, &sd, &neuTex))) {
				// q1 unterscheidet sich von q0 nur im Feld 300..420 x 200..260
				std::vector<RECT> r{ RECT{ 0, 0, 200, 150 }, RECT{ 700, 400, 1000, 700 }, RECT{ 290, 190, 430, 270 }, RECT{ 0, 0, B, H } };
				const double warteAlt = mVgWarteS; mVgWarteS = 0.5;   // WARP rechnet langsam: lange warten (im Betrieb 3 ms)
				std::vector<RECT> geprueft = r;
				for (int versuch = 0; versuch < 3; versuch++) { geprueft = r; aenderungPruefen(neuTex, geprueft); if (mTaktJetzt.vgZuSpaet == 0) break; mTaktJetzt = LmTaktBild{}; }   // WARP ist langsam: zu spät = nochmal
				bool feldDa = false, ruheWeg = true; long long flaeche = 0;
				for (const RECT& x : geprueft) {
					flaeche += (long long)(x.right - x.left) * (x.bottom - x.top);
					if (x.left < 420 && x.right > 300 && x.top < 260 && x.bottom > 200) feldDa = true; else ruheWeg = false;
				}
				pruefe(feldDa && ruheWeg && flaeche <= 4 * 256 * 256, vor + "Änderungs-Rechtecke prüfen: unverändert gemeldete Stellen verworfen, die echte Änderung bleibt (" + std::to_string(geprueft.size()) + " Rechtecke übrig, " + std::to_string(flaeche) + " Pixel; zu spät " + std::to_string(mTaktJetzt.vgZuSpaet) + ")");
				std::vector<RECT> gleich{ RECT{ 0, 0, 200, 150 } };
				quelleSetzen(q1); aenderungPruefen(neuTex, gleich);   // Gegenprobe andersherum: Kopie = neu -> alles weg
				std::vector<RECT> anders{ RECT{ 300, 200, 420, 260 } };
				quelleSetzen(q0); aenderungPruefen(neuTex, anders);
				pruefe(gleich.empty() && !anders.empty() && std::all_of(anders.begin(), anders.end(), [](const RECT& x) { return x.left >= 300 && x.right <= 420 && x.top >= 200 && x.bottom <= 260; }), vor + "Gegenprobe Änderungs-Rechtecke: gleicher Inhalt verworfen (" + std::to_string(gleich.size()) + " übrig), geänderter bleibt (" + std::to_string(anders.size()) + ")");
				{ // 28.12.2026: was läuft, wird nicht jedes Mal gefragt - und kommt die Stelle zur Ruhe, fällt es bald auf (mit Gegenprobe)
					auto folge = [&](bool aus) {
						mTestVgLaufAus = aus; mVgLauf.clear(); quelleSetzen(q0); int gefragt = 0; bool immerDa = true;
						for (int n = 0; n < 9; n++) { mTaktJetzt = LmTaktBild{}; std::vector<RECT> v{ RECT{ 301 - n % 2, 201, 419, 259 } }; aenderungPruefen(neuTex, v); gefragt += mTaktJetzt.vgGeprueft > 0; immerDa = immerDa && !v.empty(); }
						quelleSetzen(q1); int bis = 0; for (; bis < 30; bis++) { std::vector<RECT> v{ RECT{ 301, 201, 419, 259 } }; aenderungPruefen(neuTex, v); if (v.empty()) break; }
						mVgLauf.clear(); mTestVgLaufAus = false; quelleSetzen(q0);
						return std::array<int, 3>{ gefragt, immerDa ? 1 : 0, bis };
					};
					const auto neuF = folge(false), altF = folge(true);
					pruefe(neuF[0] <= VG_LAUF_SERIE && neuF[1] && neuF[2] <= VG_LAUF_FREI && altF[0] == 9 && altF[2] == 0, vor + "laufende Stelle: von 9 Meldungen " + std::to_string(neuF[0]) + " geprüft (Gegenprobe " + std::to_string(altF[0]) + "), keine Änderung verloren; Ruhe nach " + std::to_string(neuF[2]) + " Meldungen erkannt");
				}
				mVgWarteS = warteAlt; freigeben(neuTex);
			} else pruefe(false, vor + "Änderungs-Rechtecke prüfen: Testtextur");
			mKopieNeu = kopieNeuAlt; mTaktJetzt = LmTaktBild{};
		}
		{ // 29.11.2026 Flackern: eine kleine Änderung (Schreibmarke 2 x 16 Quellpixel) bei knappem Budget (1 Kachel je Bild) - im ersten Bild danach darf nur die
		  // geänderte Stelle weich sein; alles andere zeigt das scharfe Bild. Gegenprobe: der alte Weg (ganze ungültige Kacheln billig) wird weit herum weich.
			const float z = 4.0f, ox = 40.0f, oy = 40.0f;
			const int g0x = int(ox * z), g0y = int(oy * z);
			const RECT marke{ 200, 60, 202, 76 };
			std::vector<uint32_t> qm = q0;
			for (int yy = marke.top; yy < marke.bottom; yy++) for (int xx = marke.left; xx < marke.right; xx++) qm[size_t(yy) * B + xx] = 0xFFFFFFFFu;
			struct Erg { long long weitWeg = 0; int maxWeit = 0; int billig = 0; long long flaeche = 0; int bilder = 0; int restMax = 0; };
			auto lauf = [&](bool altBillig) {
				Erg e; mTestAltBillig = altBillig;
				quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true); mTestKachelN = 4096;
				const std::vector<uint32_t> vorher = bild(2, ox, oy, z, 0, 3);
				quelleSetzen(qm); kachelnSchmutz({ marke }, false); klarSchmutz({ marke }, false);
				mTestKachelN = 1;
				const std::vector<uint32_t> erstes = bild(2, ox, oy, z, 0, 3);
				e.billig = mKachelnBillig; e.flaeche = mKachelnBilligFlaeche;
				std::vector<uint32_t> fertig = erstes;
				for (e.bilder = 1; mKachelnOffen && e.bilder < 400; e.bilder++) fertig = bild(2, ox, oy, z, 0, 3);
				// außerhalb der Marke + 12 Quellpixel (so weit wirkt sie auf die Schärfung der Nachbarn): das erste Bild muss dem Bild davor UND dem fertigen gleichen
				const int fl = int((marke.left - 12) * z) - g0x, fo = int((marke.top - 12) * z) - g0y, fr = int((marke.right + 12) * z) - g0x, fu = int((marke.bottom + 12) * z) - g0y;
				auto abw = [](uint32_t a, uint32_t b) { int m = 0; for (int s = 0; s < 24; s += 8) m = std::max(m, std::abs(int((a >> s) & 255) - int((b >> s) & 255))); return m; };
				for (int yy = 0; yy < aH; yy++) for (int xx = 0; xx < aB; xx++) {
					if (xx >= fl && xx < fr && yy >= fo && yy < fu) continue;
					const size_t i = size_t(yy) * aB + xx;
					const int m = std::max(abw(erstes[i], vorher[i]), abw(erstes[i], fertig[i]));
					e.maxWeit = std::max(e.maxWeit, m); if (m > 8) e.weitWeg++;
				}
				klarUngueltig(); mTestGebietWieKachel = true;
				const Diff dr = vergleich(bild(0, ox, oy, z, 0, 3), fertig); e.restMax = dr.maxD;   // fertiges Bild = direkt gerechnet
				mTestGebietWieKachel = false;
				mTestAltBillig = mVor29Nov;
				return e;
			};
			const Erg neu = lauf(false), alt = lauf(true);
			pruefe(neu.weitWeg == 0 && neu.flaeche <= (long long)((2 + 6) * z + 2) * ((16 + 6) * z + 2) * 4 && neu.restMax <= 1,
				vor + "Schreibmarke blinkt, 1 Kachel je Bild: im ersten Bild weich nur an der Marke (" + std::to_string(neu.flaeche) + " Ausgabe-Pixel in " + std::to_string(neu.billig) +
				" Kachel(n)), außerhalb " + std::to_string(neu.weitWeg) + " Pixel über 8 Stufen (größte " + std::to_string(neu.maxWeit) + "), nach " + std::to_string(neu.bilder) + " Bildern scharf = direkt (Abweichung " + std::to_string(neu.restMax) + ")");
			pruefe(alt.weitWeg > 1000 && alt.flaeche > 8 * neu.flaeche,
				vor + "Gegenprobe Schreibmarke: alter Weg (ganze Kacheln billig) wird weit herum weich - " + std::to_string(alt.weitWeg) + " Pixel über 8 Stufen außerhalb der Marke, " + std::to_string(alt.flaeche) + " Ausgabe-Pixel weich in " + std::to_string(alt.billig) + " Kacheln");
			mTestKachelN = 4096;
		}
		{ // 14.12.2026 Flimmern an der Schreibmarke: Textfeld mit 2 Zeilen grauem Rand, darunter eine 1 Pixel breite schwarze Marke geht an/aus (Änderungs-Rechteck = nur die Marke).
		  // Der Rand über der Marke muss im Kachelspeicher mit und ohne Marke gleich gezeichnet sein, und das Bild mit Rechteck muss dem direkt gerechneten gleichen.
		  // (Ursache war nicht das Rechteck, sondern die Tonfarbe A des 17 x 17-Umkreises in psExt; Gegenprobe: ohne die Querschnitt-Regel ändert die Marke den Rand.)
			const float z = 4.0f, ox = 40.0f, oy = 540.0f;
			std::vector<uint32_t> fa = q0;
			for (int yy = 555; yy < 650; yy++) for (int xx = 30; xx < 320; xx++) fa[size_t(yy) * B + xx] = 0xFFECEEF2u;
			for (int xx = 60; xx < 300; xx++) { fa[size_t(580) * B + xx] = 0xFFA0A0A0u; fa[size_t(581) * B + xx] = 0xFF696969u; for (int yy = 582; yy < 630; yy++) fa[size_t(yy) * B + xx] = 0xFFFFFFFFu; }
			std::vector<uint32_t> fb = fa;
			const RECT marke{ 160, 584, 161, 611 };
			for (int yy = marke.top; yy < marke.bottom; yy++) fb[size_t(yy) * B + 160] = 0xFF000000u;
			auto randAbweichung = [&](bool alt, int& restMax) {
				mTestLaufAlt = alt;
				quelleSetzen(fa); kachelnSchmutz({}, true); klarSchmutz({}, true); mTestKachelN = 4096;
				const std::vector<uint32_t> ohne = bild(2, ox, oy, z, 0, 3);
				quelleSetzen(fb); kachelnSchmutz({ marke }, false); klarSchmutz({ marke }, false);
				const std::vector<uint32_t> mit = bild(2, ox, oy, z, 0, 3);
				klarUngueltig(); mTestGebietWieKachel = true;
				const Diff dr = vergleich(bild(0, ox, oy, z, 0, 3), mit); restMax = dr.maxD;
				mTestGebietWieKachel = false; mTestLaufAlt = false;
				int n = 0;
				for (int yy = (578 - 540) * 4; yy < (584 - 540) * 4; yy++) for (int xx = (62 - 40) * 4; xx < (298 - 40) * 4; xx++) {
					const uint32_t p = ohne[size_t(yy) * aB + xx], q = mit[size_t(yy) * aB + xx]; int m = 0;
					for (int s = 0; s < 24; s += 8) m = std::max(m, std::abs(int((p >> s) & 255) - int((q >> s) & 255)));
					if (m > 48) n++;
				}
				return n;
			};
			int rest = 0, restAlt = 0;
			const int neuN = randAbweichung(false, rest), altN = randAbweichung(true, restAlt);
			pruefe(neuN == 0 && rest <= 1, vor + "Marke am Textfeldrand an/aus: der Rand ist mit und ohne Marke gleich (" + std::to_string(neuN) + " Pixel weichen ab), Kachel mit Rechteck = direkt (Abweichung " + std::to_string(rest) + ")");
			pruefe(altN > 300 && restAlt <= 1, vor + "Gegenprobe Marke am Textfeldrand: ohne die Querschnitt-Regel ändert die Marke den Rand (" + std::to_string(altN) + " Pixel), die Kachel-Rechnung bleibt = direkt (Abweichung " + std::to_string(restAlt) + ")");
			mTestKachelN = 4096;
		}
		{ // 20.12.2026 Pumpen weich/scharf (Videos eines Nutzers, 0.2.31): ruhiger Bildschirm, blinkende Schreibmarke, kleines Budget (4 Kacheln je Bild = schwache Grafik).
		  // Alle 40 Bilder eine Störung OHNE Inhaltsänderung: 1 Einstellung im Kachelschlüssel ändert sich (neue Generation), 2 neue Erfassung (ganzer Bildschirm gemeldet),
		  // 3 ganzer Bildschirm gemeldet, die Prüfung antwortet zu spät. Es darf kein Bild mehr als die Marke weich zeigen; danach Bild = direkt gerechnet.
		  // Gegenprobe (Stand bis 0.2.31): jede Störung macht den ganzen Bildschirm weich (Sägezahn). Fall 4: echte Änderung mit verspätetem Urteil wird nachgeholt.
			const float z = 6.0f, ox = 20.0f, oy = 30.0f;
			const RECT marke{ 100, 40, 102, 58 }, echt{ 60, 70, 90, 82 };
			std::vector<uint32_t> qm = q0, qa = q0;
			for (int yy = marke.top; yy < marke.bottom; yy++) for (int xx = marke.left; xx < marke.right; xx++) qm[size_t(yy) * B + xx] = 0xFFFFFFFFu;
			for (int yy = echt.top; yy < echt.bottom; yy++) for (int xx = echt.left; xx < echt.right; xx++) qa[size_t(yy) * B + xx] = 0xFFFFFF00u;
			auto texAus = [&](const std::vector<uint32_t>& q) {
				D3D11_TEXTURE2D_DESC nd{}; nd.Width = B; nd.Height = H; nd.MipLevels = 1; nd.ArraySize = 1; nd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; nd.SampleDesc.Count = 1; nd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
				D3D11_SUBRESOURCE_DATA sd{ q.data(), UINT(B * 4), 0 }; ID3D11Texture2D* t = nullptr; mGeraet->CreateTexture2D(&nd, &sd, &t); return t;
			};
			ID3D11Texture2D* t0 = texAus(q0); ID3D11Texture2D* tm = texAus(qm); ID3D11Texture2D* ta = texAus(qa);
			const int GRENZE_KPX = 20;   // Marke 2 x 18 Quellpixel + 3 Rand, Zoom 6: ~7 Tausend Ausgabe-Pixel
			struct PumpErg { int weich = 0, maxKpx = 0, behalten = 0, nachgeholt = 0, restMax = 0, gruende = 0; };
			auto pump = [&](int art, bool alt, bool grenzeAlt = false) {
				PumpErg e;
				const bool grenzeWar = mTestVgGrenzeAlt; mTestVgGrenzeAlt = grenzeAlt;
				mTestGenAlt = mTestVgSofort = mTestErfassungAlt = alt; mTestVgAlt = alt;
				const double warteAlt = mVgWarteS; mVgWarteS = 0.5;   // WARP rechnet langsam: normal rechtzeitig antworten lassen (zu spät nur im Fall 3/4 erzwungen)
				quelleSetzen(q0); mKopieNeu = false; mKopieInhalt = true; kachelnSchmutz({}, true); klarSchmutz({}, true); mTestKachelN = 4096;
				(void)bild(2, ox, oy, z, 0, 3);
				mTestKachelN = 4;
				bool markeAn = false;
				for (int i = 0; i < 160; i++) {
					mTaktJetzt = LmTaktBild{};
					vgNachholen();
					std::vector<RECT> a;
					if (art != 4 && i % 40 == 20) { markeAn = !markeAn; a = { marke }; erfassungAnwenden(markeAn ? tm : t0, a, false); }
					if (art >= 1 && i % 40 == 5 && (art != 4 || i == 5)) {
						if (art == 1) mLueckeSchwelle = mLueckeSchwelle == 0.05f ? 0.0501f : 0.05f;   // wirkt erst ab Zoom 9: Bild bleibt gleich, Schlüssel nicht
						else if (art == 2) { mKopieNeu = true; a = { RECT{ 0, 0, B, H } }; erfassungAnwenden(markeAn ? tm : t0, a, false); }
						else { mTestVgZuSpaetErzwingen = true; a = { RECT{ 0, 0, B, H } }; erfassungAnwenden(art == 4 ? ta : markeAn ? tm : t0, a, false); mTestVgZuSpaetErzwingen = false; }
					}
					if (art == 5 && i % 40 >= 5 && i % 40 < 9) {   // vier Meldungen in Folge: 70 sich überdeckende Rechtecke, nichts geändert
						a.clear(); for (int n = 0; n < 70; n++) a.push_back(RECT{ n % 7, n % 5, B - n % 3, H - n % 4 });
						erfassungAnwenden(markeAn ? tm : t0, a, false);
					}
					(void)bild(2, ox, oy, z, 0, 3);
					const int kpx = mTaktJetzt.billigKpx;
					if (kpx > GRENZE_KPX) e.weich++;
					e.maxKpx = std::max(e.maxKpx, kpx); e.behalten += mTaktJetzt.altBehalten; e.nachgeholt += mTaktJetzt.vgNachgeholt; e.gruende |= mTaktJetzt.ungueltigGrund;
				}
				mTaktJetzt = LmTaktBild{}; vgNachholen();
				std::vector<uint32_t> fertig = bild(2, ox, oy, z, 0, 3);
				for (int n = 0; mKachelnOffen && n < 400; n++) fertig = bild(2, ox, oy, z, 0, 3);
				klarUngueltig(); mTestGebietWieKachel = true;
				e.restMax = vergleich(bild(0, ox, oy, z, 0, 3), fertig).maxD;
				mTestGebietWieKachel = false;
				mLueckeSchwelle = 0.05f; mVgWarteS = warteAlt; mTestKachelN = 4096;
				mTestGenAlt = mTestVgSofort = mTestErfassungAlt = mVor20Dez; mTestVgAlt = mVor22Dez || mVor20Dez; mTestVgGrenzeAlt = grenzeWar;
				return e;
			};
			{ // 23.12.2026: viele, sich überdeckende Rechtecke ohne Änderung (Widgets, große Bildschirme). Gegenprobe: nur die alte Mengengrenze (Stand bis 0.2.36)
				const PumpErg n = pump(5, false), a = pump(5, false, true);
				pruefe(n.weich == 0 && n.restMax <= 1, vor + "Viele sich überdeckende Meldungen ohne Änderung: nichts wird weich (" + std::to_string(n.weich) + " Bilder, größte Fläche " + std::to_string(n.maxKpx) + " kPx), danach = direkt (Abweichung " + std::to_string(n.restMax) + ")");
				pruefe(a.weich >= 3 && a.maxKpx > 200, vor + "Gegenprobe viele Meldungen: mit der alten Mengengrenze wird das ganze Bild weich (" + std::to_string(a.weich) + " Bilder, größte Fläche " + std::to_string(a.maxKpx) + " kPx)");
			}
			const char* namen[5] = { "nur Marke", "Einstellung im Schlüssel", "neue Erfassung", "Prüfung zu spät", "echte Änderung, Urteil zu spät" };
			for (int art = 0; art <= 4; art++) {
				const PumpErg n = pump(art, false), a = pump(art, true);
				const std::string kopf = vor + "Pumpen (" + namen[art] + ", 4 Kacheln je Bild, 160 Bilder): ";
				zeile("       " + kopf + "neu " + std::to_string(n.weich) + " weiche Bilder, größte weiche Fläche " + std::to_string(n.maxKpx) + " kPx, altes Bild behalten " + std::to_string(n.behalten) +
					", nachgeholt geändert " + std::to_string(n.nachgeholt) + ", Grund-Bits " + std::to_string(n.gruende) + " | alt " + std::to_string(a.weich) + " weiche Bilder, größte " + std::to_string(a.maxKpx) + " kPx");
				if (art < 4) pruefe(n.weich == 0 && n.restMax <= 1, kopf + "kein Bild weicher als die Marke (" + std::to_string(n.weich) + " Bilder über " + std::to_string(GRENZE_KPX) + " kPx, größte " + std::to_string(n.maxKpx) + " kPx), danach = direkt (Abweichung " + std::to_string(n.restMax) + ")");
				if (art >= 1 && art <= 3) pruefe(a.maxKpx > 200 && a.weich >= 3, "Gegenprobe " + kopf + "der Stand bis 0.2.31 pumpt (" + std::to_string(a.weich) + " weiche Bilder, größte " + std::to_string(a.maxKpx) + " kPx)");
				if (art == 4) pruefe(n.nachgeholt > 0 && n.restMax <= 1, kopf + "die verspätet erkannte Änderung wird nachgeholt (" + std::to_string(n.nachgeholt) + " Rechtecke), danach = direkt mit neuem Inhalt (Abweichung " + std::to_string(n.restMax) + ")");
			}
			{ // 22.12.2026 Startmenü offen (0.2.33): nach JEDEM eigenen Bild meldet Windows den ganzen Bildschirm, die Pixel wandern nur um höchstens 2 Stufen,
			  // die Grafikkarte antwortet spät. Es darf nie etwas weich werden; eine echte Änderung muss trotzdem rechtzeitig kommen. Gegenprobe: Stand bis 0.2.34.
				auto wandern = [&](int phase) { std::vector<uint32_t> q = q0;
					for (size_t i = 0; i < q.size(); i++) { uint32_t p = 0xFF000000u; const int d = int(((i * 2654435761u + size_t(phase) * 40503u) >> 7) % 5) - 2;   // -2..2
						for (int sh = 0; sh < 24; sh += 8) p |= uint32_t(std::max(0, std::min(255, int((q0[i] >> sh) & 255) + d))) << sh; q[i] = p; }
					return q; };
				ID3D11Texture2D* tw[2] = { texAus(wandern(1)), texAus(wandern(2)) };
				const RECT ganz{ 0, 0, B, H };
				// Kopie gegen das Soll-Bild: größter Unterschied je Farbe (999 = nicht lesbar)
				auto kopieAbstand = [&](const std::vector<uint32_t>& soll) {
					D3D11_TEXTURE2D_DESC td{}; mKopie->GetDesc(&td); td.MipLevels = 1; td.BindFlags = 0; td.MiscFlags = 0; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
					ID3D11Texture2D* st = nullptr; if (FAILED(mGeraet->CreateTexture2D(&td, nullptr, &st))) return 999;
					mKontext->CopySubresourceRegion(st, 0, 0, 0, 0, mKopie, 0, nullptr);
					D3D11_MAPPED_SUBRESOURCE m{}; int mx = 999;
					if (SUCCEEDED(mKontext->Map(st, 0, D3D11_MAP_READ, 0, &m))) {
						mx = 0;
						for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) { const uint32_t p1 = reinterpret_cast<const uint32_t*>(static_cast<const char*>(m.pData) + size_t(y) * m.RowPitch)[x], p2 = soll[size_t(y) * B + x];
							for (int sh = 0; sh < 24; sh += 8) mx = std::max(mx, std::abs(int((p1 >> sh) & 255) - int((p2 >> sh) & 255))); }
						mKontext->Unmap(st, 0);
					}
					freigeben(st); return mx;
				};
				struct SmErg { int kopieMax = 0, bilder = 0, weich = 0, maxKpx = 0, abgelaufen = 0, still = 0, restMax = 0; double neuMs = -1, rechenMs = 0; bool vorZuFrueh = false; };
				// spaetMs: so lange dauert jede Antwort; echteAend: 0 keine, 1 nach 700 ms ganzer Bildschirm gemeldet und Stelle "echt" geändert, 2 nur die Stelle gemeldet (Tippen)
				auto startmenue = [&](bool alt, double spaetMs, int echteAend) {
					SmErg e; mTestVgAlt = alt; mTestVgSpaetMs = 0; vgOffenLeeren(); mVgGrossRuhig = 0;
					quelleSetzen(q0); mKopieNeu = false; mKopieInhalt = true; kachelnSchmutz({}, true); klarSchmutz({}, true); mTestKachelN = 4096;
					const std::vector<uint32_t> vorher = bild(2, ox, oy, z, 0, 3);
					quelleSetzen(qa); kachelnSchmutz({}, true); klarSchmutz({}, true);
					const std::vector<uint32_t> nachher = bild(2, ox, oy, z, 0, 3);
					quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true);
					(void)bild(2, ox, oy, z, 0, 3);
					mTestKachelN = 4; mTestVgSpaetMs = spaetMs; mTestVgZuSpaetErzwingen = true;
					const size_t mitte = size_t((76 - oy) * z) * aB + size_t((75 - ox) * z);   // mitten in "echt"
					auto weit = [](uint32_t x, uint32_t y) { int m = 0; for (int sh = 0; sh < 24; sh += 8) m = std::max(m, std::abs(int((x >> sh) & 255) - int((y >> sh) & 255))); return m; };
					const double start = zeitMs(); double geaendertAb = -1;
					for (int i = 0; zeitMs() - start < (echteAend ? 1700.0 : 1000.0); i++) {
						mTaktJetzt = LmTaktBild{};
						vgNachholen();
						std::vector<RECT> a{ ganz };
						if (echteAend && geaendertAb < 0 && zeitMs() - start > 700.0) { geaendertAb = zeitMs(); if (echteAend == 2) a = { echt }; }
						if (geaendertAb >= 0 && echteAend == 2) { if (a[0].right == echt.right) erfassungAnwenden(ta, a, false); }
						else erfassungAnwenden(geaendertAb >= 0 ? ta : tw[i & 1], a, false);
						const double vorBild = zeitMs();
						const std::vector<uint32_t> b = bild(2, ox, oy, z, 0, 3);
						if (geaendertAb >= 0 && e.neuMs < 0) e.rechenMs += zeitMs() - vorBild;   // reine Rechenzeit der Bilder (WARP: mehrere 100 ms je Bild)
						e.bilder++; e.abgelaufen += mTaktJetzt.vgAbgelaufen; e.still += mTaktJetzt.vgStill;
						if (geaendertAb < 0) { if (mTaktJetzt.billigKpx > 0) e.weich++; e.maxKpx = std::max(e.maxKpx, int(mTaktJetzt.billigKpx)); }
						else if (e.neuMs < 0 && weit(b[mitte], nachher[mitte]) <= 8) { e.neuMs = zeitMs() - geaendertAb; e.vorZuFrueh = weit(vorher[mitte], nachher[mitte]) <= 8; }
					}
					mTestVgSpaetMs = 0; mTestVgZuSpaetErzwingen = false; mTaktJetzt = LmTaktBild{};
					for (int n = 0; !mVgOffen.empty() && n < 200; n++) { Sleep(2); vgNachholen(); }
					mTestKachelN = 4096;
					std::vector<uint32_t> fertig = bild(2, ox, oy, z, 0, 3);
					for (int n = 0; mKachelnOffen && n < 400; n++) fertig = bild(2, ox, oy, z, 0, 3);
					e.kopieMax = kopieAbstand(echteAend ? qa : q0);
					kachelnSchmutz({}, true); klarSchmutz({}, true);   // Soll: derselbe Inhalt der Kopie, frisch gerechnet (1-2 Stufen in der Quelle können an Kanten mehr ausmachen)
					e.restMax = vergleich(bild(2, ox, oy, z, 0, 3), fertig).maxD;
					mTestVgAlt = mVor22Dez || mVor20Dez; vgOffenLeeren();
					return e;
				};
				const std::string kopf = vor + "Startmenü (ganzer Bildschirm nach jedem Bild gemeldet, Pixel wandern um höchstens 2 Stufen, Antwort nach ";
				for (const double ms : { 0.0, 150.0, 1.0e9 }) {
					const SmErg n = startmenue(false, ms, 0);
					const std::string k = kopf + (ms > 1e6 ? std::string("nie") : std::to_string(int(ms)) + " ms") + "): ";
					pruefe(n.bilder >= 5 && n.weich == 0 && n.restMax <= 1 && n.kopieMax <= 2, k + std::to_string(n.weich) + " von " + std::to_string(n.bilder) + " Bildern weich, still nachgerechnet " + std::to_string(n.still) + " Stellen, danach Abweichung " + std::to_string(n.restMax) + ", Quelle " + std::to_string(n.kopieMax));
				}
				const SmErg g = startmenue(true, 150.0, 0);
				pruefe(g.weich >= 2 && g.maxKpx > 200, "Gegenprobe " + kopf + "150 ms): der Stand bis 0.2.34 wird weich (" + std::to_string(g.weich) + " von " + std::to_string(g.bilder) + " Bildern, größte Fläche " + std::to_string(g.maxKpx) + " kPx)");
				const double GRENZE[3] = { 0, 1000.0, 400.0 };
				for (const int art : { 1, 2 }) for (const double ms : { 0.0, 150.0, 1.0e9 }) {
					const SmErg n = startmenue(false, ms, art);
					pruefe(n.neuMs >= 0 && n.neuMs - (hardware ? 0.0 : n.rechenMs) <= GRENZE[art] && !n.vorZuFrueh && n.restMax <= 1 && n.kopieMax <= 2, vor + "Startmenü, dann echte Änderung (" + (art == 1 ? "ganzer Bildschirm" : "kleine Stelle") + " gemeldet, Antwort nach " + (ms > 1e6 ? std::string("nie") : std::to_string(int(ms)) + " ms") +
						"): neues Bild nach " + std::to_string(int(n.neuMs)) + " ms, davon Rechenzeit " + std::to_string(int(n.rechenMs)) + " ms (höchstens " + std::to_string(int(GRENZE[art])) + (hardware ? "" : " ohne Rechenzeit") + "), danach Abweichung " + std::to_string(n.restMax) + ", Quelle " + std::to_string(n.kopieMax));
				}
				freigeben(tw[0]); freigeben(tw[1]);
				// Langsames Überblenden (2 Stufen je Bild): jeder Schritt liegt in der Toleranz, zusammen sind es 80 Stufen - die Kopie muss folgen (kein Aufsummieren)
				quelleSetzen(q0); mKopieNeu = false; mKopieInhalt = true; kachelnSchmutz({}, true); klarSchmutz({}, true); vgOffenLeeren(); mVgGrossRuhig = 0;
				const double warteAlt = mVgWarteS; mVgWarteS = 0.5;
				std::vector<uint32_t> qf = q0;
				for (int schritt = 1; schritt <= 40; schritt++) {
					for (int yy = 60; yy < 100; yy++) for (int xx = 60; xx < 120; xx++) { const uint32_t g8 = uint32_t(100 + 2 * schritt); qf[size_t(yy) * B + xx] = 0xFF000000u | g8 << 16 | g8 << 8 | g8; }
					ID3D11Texture2D* t = texAus(qf); std::vector<RECT> a{ RECT{ 60, 60, 120, 100 } }; erfassungAnwenden(t, a, false); freigeben(t);
					vgNachholen(); (void)bild(2, ox, oy, z, 0, 3);
				}
				for (int n = 0; !mVgOffen.empty() && n < 200; n++) { Sleep(5); vgNachholen(); }
				std::vector<uint32_t> ist = bild(2, ox, oy, z, 0, 3);
				for (int n = 0; mKachelnOffen && n < 400; n++) ist = bild(2, ox, oy, z, 0, 3);
				const int quelleAb = kopieAbstand(qf);
				kachelnSchmutz({}, true); klarSchmutz({}, true);
				const Diff du = vergleich(bild(2, ox, oy, z, 0, 3), ist);
				pruefe(quelleAb <= 2 && du.maxD <= 1, vor + "Langsames Überblenden (40 Schritte zu 2 Stufen): am Ende steht das neue Bild (Quelle weicht " + std::to_string(quelleAb) + " Stufen ab, höchstens 2; Bild wie frisch gerechnet, Abweichung " + std::to_string(du.maxD) + ")");
				mVgWarteS = warteAlt; vgOffenLeeren(); mVgGrossRuhig = 0;
			}
			freigeben(t0); freigeben(tm); freigeben(ta);
			quelleSetzen(q0); mKopieNeu = false; kachelnSchmutz({}, true); klarSchmutz({}, true);
		}
		{ // 21.12.2026 dauerhaft halb weich (Fotos Johannes, smart invertiert): Animation links und rechts NEBEN einer Kachel (weiter weg als ihr echter Einflussrand,
		  // aber im Smart-Zuschlag), echtes Zeitbudget. Teil A: die Kachel hat ein scharfes Bild - es darf kein weicher Streifen quer durch sie entstehen (vereinte
		  // Rechtecke). Teil B: danach "Inhalt unbekannt" (ganz weich) - sie muss trotz der Animation daneben wieder scharf werden. Gegenprobe FREIELUPE_VOR_21DEZ.
			const float z = 2.0f, ox = 0.0f, oy = 0.0f;
			// Kachel T: Quelle x 192..256, y 0..64 (Zoom 2, Kachel 128 = 64 Quellpixel); Streifen 100 Quellpixel links und rechts davon
			const std::vector<RECT> streifen{ { 20, 6, 92, 12 }, { 20, 22, 92, 28 }, { 20, 38, 92, 44 }, { 20, 54, 92, 60 }, { 356, 6, 428, 12 } };
			const RECT fern{ 900, 500, 1100, 640 };   // weit weg, macht die Änderung "groß" (nicht nur Schreibmarke)
			std::vector<uint32_t> qa = q0, qb = q0;
			for (const RECT& s : streifen) for (int yy = s.top; yy < s.bottom; yy++) for (int xx = s.left; xx < s.right; xx++) { qa[size_t(yy) * B + xx] = 0xFFFFFFFFu; qb[size_t(yy) * B + xx] = 0xFFFFFF00u; }
			for (int yy = fern.top; yy < fern.bottom; yy++) for (int xx = fern.left; xx < fern.right; xx++) { qa[size_t(yy) * B + xx] = 0xFF202020u; qb[size_t(yy) * B + xx] = 0xFFE0E0E0u; }
			std::vector<RECT> alle = streifen; alle.push_back(fern);
			struct WErg { long long a = 0, b = 0; int aMax = 0, bMax = 0; };
			auto weichLauf = [&](bool alt) {
				WErg e; mTestRandAlt = alt;
				quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true); mTestKachelN = 4096;
				(void)bild(2, ox, oy, z, 4, 3);
				mTestKachelN = 0;
				bool an = false;
				auto schritt = [&]() { an = !an; quelleSetzen(an ? qa : qb); kachelnSchmutz(alle, false); klarSchmutz(alle, false); return bild(2, ox, oy, z, 4, 3); };
				auto messeT = [&](const std::vector<uint32_t>& b, long long& n, int& mx) {
					klarUngueltig(); mTestGebietWieKachel = true;
					const std::vector<uint32_t> d = bild(0, ox, oy, z, 4, 3);
					mTestGebietWieKachel = false;
					for (int yy = 0; yy < 128; yy++) for (int xx = 384; xx < 512; xx++) {
						const size_t i = size_t(yy) * aB + xx; int m = 0;
						for (int s = 0; s < 24; s += 8) m = std::max(m, std::abs(int((b[i] >> s) & 255) - int((d[i] >> s) & 255)));
						mx = std::max(mx, m); if (m > 24) n++;
					}
				};
				std::vector<uint32_t> b;
				for (int i = 0; i < 40; i++) b = schritt();
				messeT(b, e.a, e.aMax);
				kachelnSchmutz({}, true); klarSchmutz({}, true);
				for (int i = 0; i < 80; i++) b = schritt();
				messeT(b, e.b, e.bMax);
				mTestRandAlt = mVor21Dez; mTestKachelN = 4096;
				return e;
			};
			const WErg n = weichLauf(false), a = weichLauf(true);
			const std::string kopf = vor + "Animation neben einer Kachel (smart, Zoom 2, echtes Budget): ";
			zeile("       " + kopf + "neu A " + std::to_string(n.a) + " / B " + std::to_string(n.b) + " Pixel über 24 Stufen (größte " + std::to_string(n.aMax) + "/" + std::to_string(n.bMax) +
				") | alt A " + std::to_string(a.a) + " / B " + std::to_string(a.b) + " (größte " + std::to_string(a.aMax) + "/" + std::to_string(a.bMax) + ")");
			pruefe(n.a <= 40 && n.b <= 40, kopf + "die Kachel bleibt bzw. wird scharf (A " + std::to_string(n.a) + ", B " + std::to_string(n.b) + " Pixel weichen vom direkt gerechneten ab)");
			pruefe(a.a > 4 * std::max<long long>(n.a, 25) || a.b > 4 * std::max<long long>(n.b, 25), "Gegenprobe " + kopf + "der Stand bis 0.2.32 bleibt weich (A " + std::to_string(a.a) + ", B " + std::to_string(a.b) + " Pixel)");
			quelleSetzen(q0); kachelnSchmutz({}, true); klarSchmutz({}, true);
		}
		{ // Ablauf mit echtem Zeitbudget (nur Bericht): ruhende Ansicht nach "alles neu" - wie viele Bilder bis alles scharf, Vorstufen-Fläche je Bild
			quelleSetzen(q0); mTestKachelN = 0; kachelnSchmutz({}, true); klarUngueltig();
			std::string t = "       " + vor + "Budget-Ablauf Zoom 4 ruhend (Kacheln/Vorstufe kPx je Bild):";
			int bilder = 0;
			for (; bilder < 300; bilder++) {
				(void)bild(2, 40.0f, 40.0f, 4.0f, 0, 3);
				if (bilder < 24) { int vg = 0; for (uint32_t b : mKlarBlock) vg += b == mKlarGen ? 1 : 0; t += " " + std::to_string(mTaktJetzt.kachelnScharf) + "/" + std::to_string(int(mKlarFlaeche / 1024)) + "/g" + std::to_string(mKlarGen) + "v" + std::to_string(vg); }
				mTaktJetzt = LmTaktBild{};
				if (!mKachelnOffen) break;
			}
			zeile(t + " ... fertig nach " + std::to_string(bilder + 1) + " Bildern");
			std::string t2 = "       " + vor + "Budget-Ablauf Zoom 4, Ansicht wandert 8 Quellpixel je Bild:";
			int billigSumme = 0;
			for (int i = 0; i < 60; i++) {
				(void)bild(2, 40.0f + 8.0f * float(i), 40.0f + 4.0f * float(i), 4.0f, 0, 3);
				if (i < 24) t2 += " " + std::to_string(mTaktJetzt.kachelnScharf) + "/" + std::to_string(mTaktJetzt.kachelnBillig) + "/" + std::to_string(int(mKlarFlaeche / 1024));
				billigSumme += mTaktJetzt.kachelnBillig; mTaktJetzt = LmTaktBild{};
			}
			zeile(t2 + " ... billig im Mittel " + std::to_string(billigSumme / 60));
		}
		if (hardware) { // Zeitmessung (nur Grafikkarte, nur Bericht): Vorstufen ganz, ohne Teilpixel-Raster, psLupe kantenscharf über die ganze Ausgabe
			auto warte = [&] { D3D11_BOX bx{ 0, 0, 0, 1, 1, 1 }; mKontext->CopySubresourceRegion(lager, 0, 0, 0, 0, ziel, 0, &bx); D3D11_MAPPED_SUBRESOURCE ms; if (SUCCEEDED(mKontext->Map(lager, 0, D3D11_MAP_READ, 0, &ms))) mKontext->Unmap(lager, 0); };
			LARGE_INTEGER fq; QueryPerformanceFrequency(&fq);
			auto ms = [&](const std::function<void()>& f, int n) { f(); warte(); LARGE_INTEGER a, b; QueryPerformanceCounter(&a); for (int i = 0; i < n; i++) f(); warte(); QueryPerformanceCounter(&b); return 1000.0 * double(b.QuadPart - a.QuadPart) / double(fq.QuadPart) / n; };
			quelleSetzen(q0); mTestKachelN = 4096;
			(void)bild(0, 40.0f, 40.0f, 4.0f, 0, 3);   // Gebiet und Texturen anlegen
			const long long px = (long long)mKlarB * mKlarH;
			const double tVoll = ms([&] { mKlarScheren.clear(); mKsZoom = 4.0f; vorstufeDurchgaenge(); }, 5);
			const double tOhneSr = ms([&] { mKlarScheren.clear(); mKsZoom = 1.0f; vorstufeDurchgaenge(); }, 5);
			mKsZoom = 4.0f; klarUngueltig();
			(void)bild(0, 40.0f, 40.0f, 4.0f, 0, 3);
			const double tLupe = ms([&] { mKachelModus = 0; mGpuMisst = false; vollbildZustand(mZiel, float(aB), float(aH)); mKontext->PSSetShader(lupeShader(3, 0, 1), nullptr, 0); lupeEingabenBinden(3, false); mKontext->Draw(3, 0); lupeEingabenLoesen(3, false); }, 10);
			const double tBik = ms([&] { vollbildZustand(mZiel, float(aB), float(aH)); mKontext->PSSetShader(lupeShader(2, 0, 0), nullptr, 0); lupeEingabenBinden(2, false); mKontext->Draw(3, 0); lupeEingabenLoesen(2, false); }, 10);
			const double tUeber = ms([&] { vollbildZustand(mZiel, float(aB), float(aH)); Konstanten kb = mLetzteK; kb.glaettung = 2; kb.entfaerben = 0; konstantenSchreiben(kb); mKontext->PSSetShader(mPsLupe, nullptr, 0); lupeEingabenBinden(2, false); mKontext->Draw(3, 0); lupeEingabenLoesen(2, false); konstantenSchreiben(mLetzteK); }, 10);
			char t[600];
			snprintf(t, sizeof t, "       Zeiten Grafikkarte: Vorstufen ganz %.2f ms für %lld Quellpixel (%.1f ns/Pixel), davon ohne Teilpixel-Raster %.2f ms; psLupe kantenscharf %.2f ms, bikubisch fest %.2f ms, bikubisch Über-Shader %.2f ms für %dx%d Ausgabe-Pixel",
				tVoll, px, 1e6 * tVoll / double(px), tOhneSr, tLupe, tBik, tUeber, aB, aH);
			zeile(t);
		}
		{ // Ring-Aufteilung (reine Rechnung)
			int s[2][3];
			bool ok = ringStuecke(0, 10, 16, s) == 1 && s[0][0] == 0 && s[0][1] == 10;
			ok = ok && ringStuecke(12, 10, 16, s) == 2 && s[0][0] == 12 && s[0][1] == 4 && s[1][0] == 0 && s[1][1] == 6 && s[1][2] == 4;
			ok = ok && ringStuecke(-3, 5, 16, s) == 2 && s[0][0] == 13 && s[0][1] == 3 && s[1][1] == 2;
			ok = ok && kDiv(-1, 128) == -1 && kDiv(127, 128) == 0 && kDiv(-128, 128) == -1 && kMod(-1, 16) == 15;
			pruefe(ok, vor + "Ring-Aufteilung und Ganzzahl-Teilung auch für negative Lagen");
		}
		{ // Schneller scharf (14.12.2026): Ruhezeit nach laufendem Inhalt und Halten nach einem Zoomsprung (reine Rechnung, mit Gegenprobe = Stand bis 0.2.26)
			// Scrollen mit 60 Bildern/s (Lücke 1): 3 Bilder nach der letzten Änderung noch laufend, ab dem 4. ruhig (vorher erst ab dem 6.)
			bool ok = kachelLaeuft(5, 103, 100, 99, false) && !kachelLaeuft(5, 104, 100, 99, false);
			ok = ok && kachelLaeuft(5, 104, 100, 98, false) && !kachelLaeuft(5, 105, 100, 98, false);   // 30-fps-Video (Lücke 2): erst ab dem 5. ruhig
			ok = ok && kachelLaeuft(5, 105, 100, 97, false) && !kachelLaeuft(5, 106, 100, 97, false);   // Lücke 3 wie bisher: ab dem 6.
			// jede Fortsetzung der Serie (Abstand höchstens 3 Bilder) trifft die Kachel noch als laufend: nie früher scharf als der Inhalt weiterläuft
			for (uint32_t luecke = 1; luecke <= 3; luecke++) for (uint32_t abstand = 1; abstand <= 3; abstand++) ok = ok && kachelLaeuft(5, 100 + abstand, 100, 100 - luecke, false) && kachelRuheBilder(luecke, false) <= KACHEL_RUHE_BILDER;
			ok = ok && !kachelLaeuft(2, 100, 100, 99, false) && !kachelLaeuft(1, 100, 100, 0, false);   // getippter Buchstabe + Schreibmarke / Blinken: nie laufend
			pruefe(ok, vor + "Laufender Inhalt wird bei 60 Bildern/s nach 4, bei 30 nach 5, bei Lücke 3 nach 6 Bildern ruhig (nie später als vorher, nie vor der nächsten Änderung)");
			const bool altOk = kachelLaeuft(5, 104, 100, 99, true) && kachelLaeuft(5, 105, 100, 99, true) && !kachelLaeuft(5, 106, 100, 99, true);
			pruefe(altOk, vor + "Gegenprobe: mit FREIELUPE_SCHARF_ALT bleibt es bei 6 Bildern Ruhe");
			const bool zoomOk = zoomHaltenMs(1.0e12, false) == 24.0 && zoomHaltenMs(100.0, false) == 150.0 && zoomHaltenMs(249.0, false) == 150.0 && zoomHaltenMs(251.0, false) == 24.0;
			pruefe(zoomOk, vor + "Einzelner Zoomsprung wird nach 24 ms geschärft, eine Folge von Zoomschritten (Abstand unter 250 ms) hält weiter 150 ms");
			pruefe(zoomHaltenMs(1.0e12, true) == 150.0, vor + "Gegenprobe: mit FREIELUPE_SCHARF_ALT hält auch ein einzelner Zoomsprung 150 ms");
		}
		{ // Tippen schmiert nicht (17.12.2026, reine Rechnung, mit Gegenproben)
			bool ok = kachelSerie(2, 1, 110.0, false, true) == 1;          // nächster Buchstabe nach 110 ms: neue Serie
			ok = ok && kachelSerie(2, 1, 16.0, false, true) == 3;           // Buchstabe + Schreibmarke + Nachmalen: Serie 3 ...
			ok = ok && !kachelLaeuftKlein(3, 100, 100, 99, false, true, 50.0);   // ... aber nach 50 ms noch nicht laufend
			ok = ok && kachelLaeuftKlein(20, 100, 100, 99, false, true, 400.0);  // kleine Animation ohne Pause: laufend
			pruefe(ok, vor + "Tippen: kleine Änderungen gelten erst nach 300 ms ohne Pause als laufender Inhalt");
			const bool gross = kachelSerie(2, 1, 110.0, false, false) == 3 && kachelLaeuftKlein(3, 100, 100, 99, false, false, 50.0) && kachelSerie(9, 4, 16.0, false, false) == 1;
			pruefe(gross, vor + "Gegenprobe: große Änderungen (Scrollen, Video) gelten wie bisher ab der 3. Änderung als laufend");
		}
		mTestKachelN = 0; mKachelModus = 0; gEntfaerben = altE;
		freigeben(lager); freigeben(ziel);
		zeile("       " + vor + "Kachelgröße " + std::to_string(KT) + ", Ring " + std::to_string(mRingNX) + "x" + std::to_string(mRingNY) + " Kacheln");
	}
private:
