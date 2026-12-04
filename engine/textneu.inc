// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
// Freie Lupe - Text neu zeichnen ("xFont-Prinzip über NVDA"). Wird von lupenmaschine.cpp innerhalb des anonymen Namensraums
// vor der Klasse Maschine eingebunden (eigene Datei, damit die Arbeit getrennt von der Glättung und dem Rest bleibt).
//
// Idee: Vergrößerte Bildschirmschrift ist aus Pixeln nie perfekt (11-Pixel-Schrift bei 16-fach). NVDA kennt Text, Schriftart, Größe,
// Stil, Farbe und die Lage der Zeichen. Die Maschine bekommt davon "Läufe" (lm_setzeTextNeu) und zeichnet den Text in der
// vergrößerten Ansicht mit DirectWrite gestochen scharf NEU, an der Stelle, wo das Pixelbild ihn zeigt.
//
// Ablauf je Bild (Durchgang nach Vergrößerung + Filter, vor Fokus-Rahmen / Schreibmarke / Zeiger / Lesezeile):
//   1. Neue Liste? Dann je Lauf: Layout bauen (zwei Fassungen, GDI-kompatibel und natürlich, die zur Laufbreite besser passende
//      gewinnt), Quell-Pixel des Rechtecks (plus 2 Pixel Rand) von der Grafikkarte holen (EIN Auslesen für alle Läufe), daraus
//      Grundfarbe (häufigste Farbe im Rand), Tintenfarbe und Prüfungen (einfarbiger Grund, Innenraum passt zum Grund).
//   2. Veralten: Die Bildschirm-Erfassung meldet Änderungs-Rechtecke (Dirty- und Move-Rects). Berührt eins das Rechteck eines Laufs
//      (nach dem Stand, auf dem NVDA den Lauf gelesen hat), gilt der Lauf als veraltet und wird NICHT gezeichnet (man sieht das
//      Pixelbild), bis zum nächsten lm_setzeTextNeu. Sehr schmale Rechtecke (bis 3 Pixel) sind die blinkende Schreibmarke und zählen nicht.
//   3. Je sichtbarem Lauf: Rechteck in Ausgabe-Pixel umrechnen, mit der Grundfarbe füllen, Text in Graustufen (nie ClearType)
//      mit dem Zoom skaliert zeichnen. Grund- und Textfarbe laufen durch dieselbe Farbrechnung wie der Shader (Filter, Farbanpassung, Tönung).
//   Zweifelhafte Läufe werden NICHT gezeichnet (das Pixelbild bleibt): Laufbreite weicht über 8 % vom Layout ab, Grund nicht einfarbig
//   (Verlauf, Foto), Innenraum dominiert von einer anderen Farbe (markierter Text), Schriftart fehlt, Rechteck außerhalb des Bildschirms.

constexpr int TN_MAX_LAEUFE = 400;
constexpr float TN_MAX_ABWEICHUNG = 0.08f;   // erlaubte Stauchung / Dehnung der Laufbreite
constexpr float TN_GROESSE_ANPASSEN = 3.0f;  // ist der Lauf breiter als das Layout (bis zu diesem Faktor), wird die Schriftgröße an die Breite angepasst und neu geprüft:
                                             // Browser melden die Größe OHNE ihren Seitenzoom (Edge 110 %: alle Läufe genau 10 % breiter). Nur nach oben - schmaler
                                             // als das Layout heißt eher "falsches Rechteck"; und die neue Größe muss auch die Rechteckhöhe erklären.
constexpr float TN_GESTALT_MIN = 0.6f;          // Formvergleich: darunter passt der Text nicht zum Bild (siehe tnGestaltWert) - Lauf wird nicht gezeichnet
constexpr size_t TN_REF_SUMME_MAX = 4000000;   // alle Referenzkopien zusammen höchstens so viele Pixel (16 MB); Läufe ohne Referenz gelten bei jeder Berührung als veraltet
constexpr size_t TN_REF_MAX_PIXEL = 400000;   // so große Läufe (Pixel) bekommen eine Referenzkopie zum Vergleichen; größere gelten bei jeder Berührung als veraltet
constexpr size_t TN_VERLAUF_MAX = 512;       // so viele Bildwechsel merkt sich die Maschine (bei 60 Hz gut 8 Sekunden)
constexpr float TN_MIN_ZOOM = 2.0f;

struct TnLaufDaten {
	int x = 0, y = 0, b = 0, h = 0, grundlinie = 0;
	float px = 0; int gewicht = 400, kursiv = 0;
	uint32_t farbe = 0, grund = 0xFFFFFFFFu;
	std::wstring art, text;
};
std::mutex gTnSperre;
std::vector<TnLaufDaten> gTnListe;
uint64_t gTnListeStand = 0;
std::atomic<uint32_t> gTnZaehler{ 0 };
std::atomic<int> gTnAnzahl{ 0 };
std::atomic<int> gTnAn{ 0 };
std::atomic<int> gTnWissen{ 0 };               // 1 = Läufe nur SAMMELN (für "zweifarbig": Textwissen), auch wenn das Neuzeichnen aus ist
std::atomic<int> gTnWissenLaeufe{ 0 };           // Fehlersuche: Läufe, die zuletzt in der Textlauf-Maske von "zweifarbig" standen
std::atomic<uint64_t> gTnSchnappWunsch{ 0 };     // Stand, den NVDA zuletzt gelesen hat: zu diesem Stand wird ein Abbild des Bildschirms gesichert (siehe vorNeuemBild)
std::atomic<uint64_t> gTnBildGen{ 1 };           // zählt Bildwechsel (neue Bildschirminhalte); NVDA liest ihn vor dem Sammeln
std::atomic<int> gTnSicht[4] = { 0, 0, 0, 0 };    // Ausschnitt in Desktop-Pixeln (links, oben, rechts, unten)
std::atomic<int> gTnSichtGueltig{ 0 };
std::atomic<int> gTnGanzRechteck{ 0 }, gTnRechteckeGesamt{ 0 };
std::atomic<int> gTnGanzOhneMeta{ 0 }, gTnGanzFehler{ 0 }, gTnBilderGezaehlt{ 0 };   // Fehlersuche: Bilder ohne Änderungsliste / mit Fehler beim Abholen / alle
std::string gQsWechselLog; std::string gTnGestaltInfo;   // Fehlersuche: Stufenwechsel des Wächters, Werte der Formprüfung   // Fehlersuche: die letzten Stufenwechsel des Leistungswächters
std::mutex gTnGruendeSperre; std::string gTnGruende; // Ablehnungsgründe des letzten Durchgangs ("Grund: Anzahl; ..."), für lm_holeTextNeuGruende
std::atomic<int> gTnInfoGesetzt{ 0 }, gTnInfoBereit{ 0 }, gTnInfoGezeichnet{ 0 }, gTnInfoVeraltet{ 0 }, gTnInfoAbgelehnt{ 0 };
std::atomic<int> gTnInfoUs{ 0 };                  // Dauer des letzten Durchgangs (Prozessor-Seite) in Mikrosekunden

// ---------- reine Funktionen (im Selbsttest einzeln geprüft) ----------

// Berührt ein Änderungs-Rechteck (Quell-Koordinaten) das Rechteck eines Laufs?
inline bool tnSchmutzTrifft(const RECT& lauf, const RECT& s) {
	if (s.right <= s.left || s.bottom <= s.top) return false;
	return s.left < lauf.right && s.right > lauf.left && s.top < lauf.bottom && s.bottom > lauf.top;
}

// Was hat sich im Lauf (b x h Pixel) geändert? 0 = nichts, 1 = nur die blinkende Schreibmarke (dann bleibt der Lauf gültig; box = ihr Rechteck im Lauf),
// 2 = etwas anderes. Die Schreibmarke ist ein ausgefülltes, schmales (bis 64 Pixel, einstellbare Dicke), mindestens 60 % hohes Rechteck, in dem JEDES Pixel
// kippt (Windows zeichnet sie umkehrend). Ein getipptes Zeichen oder verschobener Text ändert dagegen Pixel in einer Glyphenform (nicht gefüllt) oder breiter.
inline int tnAenderung(const std::vector<uint32_t>& alt, const std::vector<uint32_t>& neu, int b, int h, RECT* box = nullptr) {
	if (b <= 0 || h <= 0 || alt.size() != neu.size() || alt.size() != size_t(b) * size_t(h)) return 2;
	int l = b, r = -1, o = h, u = -1; int64_t n = 0;
	for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (((alt[size_t(y) * b + x] ^ neu[size_t(y) * b + x]) & 0xFFFFFF) != 0) { l = std::min(l, x); r = std::max(r, x); o = std::min(o, y); u = std::max(u, y); n++; }
	if (n == 0) return 0;
	const int bw = r - l + 1, bh = u - o + 1;
	if (bw <= 64 && bw * 100 <= b * 60 && bh * 100 >= h * 60 && n * 100 >= int64_t(bw) * bh * 90) { if (box) *box = RECT{ l, o, r + 1, u + 1 }; return 1; }
	return 2;
}

// Passt die Breite des Layouts (Quell-Pixel) zur Laufbreite? Stauchung / Dehnung bis 8 % ist erlaubt.
inline bool tnBreitePasst(float laufBreite, float layoutBreite) {
	if (!(laufBreite > 0) || !(layoutBreite > 0)) return false;
	return std::fabs(laufBreite / layoutBreite - 1.0f) <= TN_MAX_ABWEICHUNG + 1e-4f;   // (1e-4: Rundung der Fließkommazahl an der Grenze)
}

// Der Ausschnitt, den die Ansicht zeigt, in Desktop-Pixeln (außen gerundet).
struct TnAusschnitt { int l, o, r, u; };
inline TnAusschnitt tnAusschnitt(const RECT& bildschirm, float ox, float oy, float z, int ausB, int ausH, int quellB, int quellH) {
	const float sb = std::fmin(float(ausB) / z, float(quellB)), sh = std::fmin(float(ausH) / z, float(quellH));
	TnAusschnitt a;
	a.l = bildschirm.left + int(std::floor(ox)); a.o = bildschirm.top + int(std::floor(oy));
	a.r = bildschirm.left + int(std::ceil(ox + sb)); a.u = bildschirm.top + int(std::ceil(oy + sh));
	a.r = std::min<int>(a.r, bildschirm.left + quellB); a.u = std::min<int>(a.u, bildschirm.top + quellH);
	return a;
}

// Farbrechnung wie im Shader psLupe (nur für ruhige Flächen und Text): Filter, Farbanpassung, Tönung. Werte 0..1.
struct TnFilterWerte {
	int filter = 0;                                   // 0 normal, 1 invertiert, 2 grau, 3 zweifarbig, 4 smart (Text/Flächen: invertiert)
	float faAktiv = 0, faH = 0, faK = 1, faS = 1;     // Helligkeit, Kontrast, Sättigung
	float toen[3] = { 1, 1, 1 }; float toenSt = 0;
	float zweiSchrift[3] = { 1, 1, 1 }, zweiGrund[3] = { 0, 0, 0 };
};
// Formvergleich Text gegen Bild: r = Probe (der Lauf zur Probe in Originalgröße gezeichnet), s = Schrift im Bildschirmbild, je 0/1, b x h.
// Abschnittsweise (je etwa zwei Zeichenbreiten) die Überdeckung (Schnittmenge durch Vereinigung) bei der besten Verschiebung um bis zu 3 Pixel seitlich und
// 1 Pixel senkrecht - die Probe ist anders gerastert, und eine leicht gestreckte Zeile verschiebt sich zum Ende hin. Ergebnis 1 = gleiche Form, 0 = nichts
// gemeinsam. Schützt davor, Text an der falschen Stelle neu zu zeichnen (NVDA meldet eine veraltete Lage, falsche Zeile): Breite und "da ist Schrift"
// passen dann oft trotzdem, die Buchstabenform nicht.
inline float tnGestaltWert(const std::vector<uint8_t>& r, const std::vector<uint8_t>& s, int b, int h) {
	if (b <= 0 || h <= 0 || r.size() != size_t(b) * size_t(h) || s.size() != r.size()) return 0.0f;
	const int stueck = std::max(8, h);   // Abschnittsbreite: etwa zwei Zeichen (Zeichen ~ halbe Zeilenhöhe)
	long schnittSumme = 0, vereinigungSumme = 0;
	for (int x0 = 0; x0 < b; x0 += stueck) {
		const int x1 = std::min(b, x0 + stueck);
		long bestS = 0, bestV = 0; float best = -1;
		for (int dy = -1; dy <= 1; dy++) for (int dx = -3; dx <= 3; dx++) {
			long sn = 0, vg = 0;
			for (int y = 0; y < h; y++) for (int x = x0; x < x1; x++) {
				const int xx = x + dx, yy = y + dy;
				const bool pr = xx >= 0 && xx < b && yy >= 0 && yy < h && r[size_t(yy) * b + xx];
				const bool ps = s[size_t(y) * b + x] != 0;
				sn += pr && ps; vg += pr || ps;
			}
			const float w = vg > 0 ? float(sn) / float(vg) : 1.0f;
			if (w > best) { best = w; bestS = sn; bestV = vg; }
		}
		schnittSumme += bestS; vereinigungSumme += bestV;
	}
	return vereinigungSumme > 0 ? float(schnittSumme) / float(vereinigungSumme) : 0.0f;
}

inline float tnLum(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

// Markierungen im Lauf, die das Neuzeichnen sonst übermalen würde (rote Rechtschreib-Welle, blaue Grammatik-Linie): Pixel weit weg von der Linie Grund-Tinte
// (also weder Grund noch Schrift noch Kantenmischung), die ein BREITES, FLACHES Band im unteren Teil des Laufs bilden. ClearType-Farbsäume an den Buchstaben
// liegen über die ganze Schrifthöhe verteilt und fallen damit heraus. px: b x h Pixel (0xAARRGGBB), g/t: Grund und Tinte (0..1).
// Rückgabe: Deckung je Pixel (0..255), leer = keine Markierung.
inline std::vector<uint8_t> tnMarkenMaske(const std::vector<uint32_t>& px, int b, int h, const float g[3], const float t[3], float schriftPx) {
	std::vector<uint8_t> aus;
	if (b <= 0 || h <= 3 || px.size() != size_t(b) * size_t(h)) return aus;
	const float G[3] = { g[0] * 255, g[1] * 255, g[2] * 255 }, D[3] = { (t[0] - g[0]) * 255, (t[1] - g[1]) * 255, (t[2] - g[2]) * 255 };
	const float dd = D[0] * D[0] + D[1] * D[1] + D[2] * D[2];
	std::vector<float> ab(px.size());
	for (size_t i = 0; i < px.size(); i++) {
		const float p[3] = { float((px[i] >> 16) & 255), float((px[i] >> 8) & 255), float(px[i] & 255) };
		float s = dd > 1 ? ((p[0] - G[0]) * D[0] + (p[1] - G[1]) * D[1] + (p[2] - G[2]) * D[2]) / dd : 0; s = s < 0 ? 0 : s > 1 ? 1 : s;
		const float e0 = p[0] - G[0] - s * D[0], e1 = p[1] - G[1] - s * D[1], e2 = p[2] - G[2] - s * D[2];
		ab[i] = std::sqrt(e0 * e0 + e1 * e1 + e2 * e2);
	}
	const int unten0 = int(h * 0.4f);   // das Band liegt im unteren Teil (unter der Mittellinie der Schrift)
	// Kandidaten-Farben: die häufigsten Farben der "bunten" Pixel im unteren Teil (eine Welle hat EINE Farbe; ClearType-Säume wechseln orange/blau)
	struct Bin { int n = 0; long r = 0, gg = 0, bb = 0; };
	std::map<int, Bin> bins;
	for (int y = unten0; y < h; y++) for (int x = 0; x < b; x++) {
		const uint32_t p = px[size_t(y) * b + x]; if (ab[size_t(y) * b + x] < 70.0f) continue;
		Bin& bn = bins[int(((p >> 20) & 15) << 8 | ((p >> 12) & 15) << 4 | ((p >> 4) & 15))]; bn.n++; bn.r += (p >> 16) & 255; bn.gg += (p >> 8) & 255; bn.bb += p & 255;
	}
	std::vector<Bin> kand; for (auto& kv : bins) kand.push_back(kv.second);
	std::sort(kand.begin(), kand.end(), [](const Bin& x, const Bin& y) { return x.n > y.n; });
	if (kand.size() > 3) kand.resize(3);
	const int minLaenge = std::max(6, int(0.3f * schriftPx));
	for (const Bin& k : kand) {
		if (k.n < minLaenge) continue;
		const float kr = float(k.r) / k.n, kg = float(k.gg) / k.n, kb = float(k.bb) / k.n;
		auto m = [&](int x, int y) {
			const size_t i = size_t(y) * b + x; if (ab[i] < 70.0f) return false;
			const uint32_t p = px[i]; const float d0 = float((p >> 16) & 255) - kr, d1 = float((p >> 8) & 255) - kg, d2 = float(p & 255) - kb;
			return d0 * d0 + d1 * d1 + d2 * d2 <= 90.0f * 90.0f;
		};
		std::vector<uint8_t> spalte(size_t(b), 0);
		for (int x = 0; x < b; x++) for (int y = unten0; y < h; y++) if (m(x, y)) { spalte[size_t(x)] = 1; break; }
		for (int x = 0; x < b;) {
			if (!spalte[size_t(x)]) { x++; continue; }
			int ende = x, luecke = 0;
			for (int kk = x; kk < b; kk++) { if (spalte[size_t(kk)]) { ende = kk; luecke = 0; } else if (++luecke > 2) break; }
			const int x0 = x, x1 = ende + 1, len = x1 - x0; x = x1;
			if (len < minLaenge) continue;
			// Band: Zeilen, in denen ein guter Teil der Spalten diese Farbe hat
			int bandO = -1, bandU = -1, imBand = 0, oben = 0, dichteste = 0;
			for (int y = unten0; y < h; y++) {
				int n = 0; for (int kk = x0; kk < x1; kk++) n += m(kk, y);
				dichteste = std::max(dichteste, n);
				if (n >= std::max(2, len * 15 / 100)) { if (bandO < 0) bandO = y; bandU = y; }
			}
			if (bandO < 0 || dichteste * 2 < len) continue;   // eine Linie ist dicht: in ihrer dichtesten Zeile mindestens die Hälfte der Spalten (Säume an Buchstaben: ein Drittel)
			if (bandU - bandO + 1 > std::max(4, int(h * 0.3f))) continue;   // zu hoch für eine Linie: Schrift (Farbsäume)
			for (int y = bandO; y <= bandU; y++) for (int kk = x0; kk < x1; kk++) imBand += m(kk, y);
			for (int y = 0; y < unten0; y++) for (int kk = x0; kk < x1; kk++) oben += m(kk, y);
			if (oben * 2 > imBand) continue;   // dieselbe Farbe oben genauso häufig: Schrift (Säume), keine Linie
			if (imBand < len) continue;        // im Mittel mindestens ein Pixel je Spalte
			if (aus.empty()) aus.assign(px.size(), 0);
			for (int y = std::max(0, bandO - 1); y <= std::min(h - 1, bandU + 1); y++) for (int kk = x0; kk < x1; kk++) {
				if (!m(kk, y)) continue;
				const float a = (ab[size_t(y) * b + kk] - 35.0f) / 45.0f;
				aus[size_t(y) * b + kk] = std::max(aus[size_t(y) * b + kk], uint8_t(255.0f * (a < 0 ? 0 : a > 1 ? 1 : a)));
			}
		}
	}
	return aus;
}
inline float tnSat(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float tnSmooth(float a, float b, float x) { const float t = tnSat((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
// umgebungLum: Helligkeit des Grundes (für "zweifarbig": was von ihm abweicht, ist Schrift). grundFarbe (falls bekannt): "zweifarbig" misst dann den
// FARBabstand zum Grund wie der Shader (27.10.: rote Schrift auf gleich hellem Grün war sonst unsichtbar).
inline void tnFilter(const float c[3], const TnFilterWerte& f, float umgebungLum, float aus[3], const float* grundFarbe = nullptr) {
	const float l = tnLum(c);
	float o[3] = { c[0], c[1], c[2] };
	if (f.filter == 1 || f.filter == 4) { for (int i = 0; i < 3; i++) o[i] = 1.0f - c[i]; }
	else if (f.filter == 2) { o[0] = o[1] = o[2] = l; }
	else if (f.filter == 3) {
		float abw = umgebungLum > 0.5f ? umgebungLum - l : l - umgebungLum;
		if (grundFarbe) { float q = 0; for (int i = 0; i < 3; i++) q += (c[i] - grundFarbe[i]) * (c[i] - grundFarbe[i]); abw = std::sqrt(q / 3.0f); }
		const float s = tnSmooth(0.08f, 0.30f, abw);
		for (int i = 0; i < 3; i++) o[i] = f.zweiGrund[i] + (f.zweiSchrift[i] - f.zweiGrund[i]) * s;
	}
	if (f.faAktiv > 0.5f) {
		for (int i = 0; i < 3; i++) o[i] = tnSat((o[i] - 0.5f) * f.faK + 0.5f + f.faH);
		const float l2 = tnLum(o);
		for (int i = 0; i < 3; i++) o[i] = tnSat(l2 + (o[i] - l2) * f.faS);
	}
	if (f.toenSt > 0.0f) {
		const float l4 = tnSat(tnLum(o));
		for (int i = 0; i < 3; i++) o[i] = o[i] + (l4 * f.toen[i] - o[i]) * f.toenSt;
	}
	for (int i = 0; i < 3; i++) aus[i] = o[i];
}

// ---------- der Zustand in der Maschine ----------
struct TnKontext {
	ID3D11Device* geraet = nullptr; ID3D11DeviceContext* kontext = nullptr; ID3D11Texture2D* kopie = nullptr;
	ID3D11Texture2D* zielTex = nullptr;   // die Ausgabe-Textur (für das Wiedereinsetzen der Schreibmarke)
	int breite = 0, hoehe = 0; RECT bildschirm{};
	ID2D1DeviceContext* d2d = nullptr; ID2D1SolidColorBrush* pinsel = nullptr; IDWriteFactory* dw = nullptr;
	int ausB = 0, ausH = 0;
};

class TextNeu {
public:
	~TextNeu() { geraetWeg(); }

	// Der Bildschirm hat sich geändert (neues Bild): Änderungs-Rechtecke in Quell-Koordinaten (Bildschirm-relativ). n = 0 und alles = true: ganzer Bildschirm.
	void schmutz(const RECT* r, int n, bool alles, int breite, int hoehe) {
		const uint64_t gen = ++gTnBildGen;
		Verlauf v; v.gen = gen;
		if (alles) v.r.push_back(RECT{ 0, 0, breite, hoehe });
		else for (int i = 0; i < n; i++) v.r.push_back(r[i]);
		// Berührte Läufe: nicht gleich veraltet, sondern beim nächsten Zeichnen mit der Referenz vergleichen (Schreibmarke, gleiches Neuzeichnen der Anwendung = unverändert).
		for (auto& l : mLaeufe) if (l.bereit && !l.veraltet && (!l.abgelehnt || l.formAbgelehnt) && gen > mStand) for (const RECT& s : v.r) if (tnSchmutzTrifft(l.quell, s)) { l.pruefen = true; break; }
		mVerlauf.push_back(std::move(v));
		while (mVerlauf.size() > TN_VERLAUF_MAX) { mVerlaufAlt = mVerlauf.front().gen; mVerlauf.pop_front(); }
	}

	// Gerät oder Fabrik werden abgebaut (Bildschirmwechsel, Stopp): alles Gebundene weg. Die Läufe werden beim nächsten Durchgang
	// neu aufgenommen; da die Änderungs-Rechtecke des alten Bildschirms nichts mehr bedeuten, gilt alles Ältere als veraltet.
	void geraetWeg() {
		for (auto& e : mCache) if (e.second.layout) e.second.layout->Release();
		mCache.clear();
		if (mLager) { mLager->Release(); mLager = nullptr; }
		if (mScratch) { mScratch->Release(); mScratch = nullptr; }
		if (mSchnapp) { mSchnapp->Release(); mSchnapp = nullptr; }
		mSchnappGen = 0;
		gestaltFreigeben();
		mLagerB = mLagerH = 0;
		markenFreigeben(); mLaeufe.clear(); mGesehen = 0xFFFFFFFFu;
		mVerlauf.clear(); mVerlaufAlt = gTnBildGen.load();
		mDw = nullptr;
	}

	// Textwissen für "zweifarbig": die gültigen Läufe (nicht abgelehnt, nicht veraltet, Pixel gemessen) mit Rechteck (Quell-Koordinaten), Schriftfarbe und Grundfarbe (0..1).
	// Nimmt dazu eine neue Liste auf und prüft berührte Läufe - wie zeichnen(), aber ohne etwas zu zeichnen. Rückgabe: Kennzahl der Läufe (ändert sich, wenn sich die Menge ändert).
	struct WissenLauf { RECT q{}; float tinte[3]{}; float grund[3]{}; float px = 0; };
	uint64_t wissenHolen(const TnKontext& c, std::vector<WissenLauf>& aus) {
		aus.clear();
		if (!(gTnAn.load() || gTnWissen.load()) || gTnAnzahl.load() <= 0 || !c.dw || !c.kopie) return 0;
		aufnehmen(c);
		pruefeVeraenderte(c);
		{ // Zähler für lm_holeTextNeuInfo auch ohne Neuzeichnen (das Add-on schickt die Liste neu, wenn Läufe veraltet sind)
			int bereit = 0, veraltet = 0, abgelehnt = 0;
			for (const Lauf& l : mLaeufe) { if (l.abgelehnt) abgelehnt++; else if (l.veraltet) veraltet++; else if (l.bereit) bereit++; }
			gTnInfoGesetzt = int(mLaeufe.size()); gTnInfoBereit = bereit; gTnInfoVeraltet = veraltet; gTnInfoAbgelehnt = abgelehnt;
		}
		uint64_t h = 14695981039346656037ull;
		auto misch = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
		for (const Lauf& l : mLaeufe) {
			if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || !l.bereit) continue;   // nur an der Form (Schriftart, Breite, Buchstabenform) gescheitert: für das Wissen genügen Rechteck und Farben
			WissenLauf w; w.q = l.quell; w.px = l.d.px;
			for (int i = 0; i < 3; i++) { w.tinte[i] = l.tinte[i]; w.grund[i] = l.grund[i]; }
			aus.push_back(w);
			misch(uint64_t(l.quell.left) | (uint64_t(l.quell.top) << 16) | (uint64_t(l.quell.right) << 32) | (uint64_t(l.quell.bottom) << 48));
			misch(l.summe);
		}
		misch(aus.size());
		return aus.empty() ? 0 : (h | 1);
	}

	bool hatLaeufe() const { return gTnAnzahl.load() > 0; }
	// Vor dem Überschreiben der Kopie mit einem neuen Bild: hat NVDA genau den heutigen Stand gelesen (lm_holeBildStand), wird der heutige Inhalt als Abbild
	// gesichert. Meldet die Erfassung danach Änderungen in einem Lauf, entscheiden die Pixel (Abbild gegen jetzt), ob er wirklich veraltet ist: Windows meldet
	// auch Änderungen verdeckter Fenster (z. B. eine Animation hinter dem Editor) - ohne den Vergleich veraltete der Text dort ständig.
	void vorNeuemBild(ID3D11Device* geraet, ID3D11DeviceContext* kontext, ID3D11Texture2D* kopie) {
		if (!(gTnAn.load() || gTnWissen.load()) || !kopie) return;
		const uint64_t w = gTnSchnappWunsch.load();
		if (w == 0 || w == mSchnappGen || w != gTnBildGen.load()) return;
		D3D11_TEXTURE2D_DESC td{}; kopie->GetDesc(&td);
		if (mSchnapp) { D3D11_TEXTURE2D_DESC sd{}; mSchnapp->GetDesc(&sd); if (sd.Width != td.Width || sd.Height != td.Height || sd.Format != td.Format) { mSchnapp->Release(); mSchnapp = nullptr; } }
		if (!mSchnapp) {
			td.MipLevels = 1; td.BindFlags = 0; td.MiscFlags = 0; td.Usage = D3D11_USAGE_DEFAULT; td.CPUAccessFlags = 0;
			if (FAILED(geraet->CreateTexture2D(&td, nullptr, &mSchnapp))) { mSchnapp = nullptr; return; }
		}
		kontext->CopySubresourceRegion(mSchnapp, 0, 0, 0, 0, kopie, 0, nullptr);
		mSchnappGen = w;
	}
	// War das letzte Bild wegen einer neuen Liste einmalig teurer? (Liest und löscht die Marke.)
	bool einmaligTeuer() { const bool b = mEinmaligTeuer; mEinmaligTeuer = false; return b; }
	// Ein Bildwechsel wurde nicht mitgeschrieben (Text neu war aus): alles, was vorher gelesen wurde, ist nicht mehr zu überprüfen.
	void luecke() { ++gTnBildGen; mVerlauf.clear(); mVerlaufAlt = gTnBildGen.load(); for (auto& l : mLaeufe) l.veraltet = true; }

	// Zeichnet alle sichtbaren, frischen Läufe. Rückgabe: Anzahl gezeichneter Läufe. Der Aufrufer stellt danach den Direct3D-Zustand wieder her.
	int zeichnen(const TnKontext& c, float ox, float oy, float z, const TnFilterWerte& f, const std::vector<RECT>& ausnahmen) {
		if (!gTnAn.load() || z < TN_MIN_ZOOM || gTnAnzahl.load() <= 0 || !c.d2d || !c.pinsel || !c.dw || !c.kopie) return 0;
		LARGE_INTEGER q0, q1, fr; QueryPerformanceFrequency(&fr); QueryPerformanceCounter(&q0);
		aufnehmen(c);
		pruefeVeraenderte(c);
		struct Z { const Lauf* l; int a, b, cc, d; };    // Ausgabe-Rechteck (links, oben, rechts, unten)
		std::vector<Z> zl;
		for (const Lauf& l : mLaeufe) {
			if (l.abgelehnt || l.veraltet || !l.bereit) continue;
			const int a = int(std::floor((l.quell.left - ox) * z + 0.5f)), b = int(std::floor((l.quell.top - oy) * z + 0.5f));
			const int cc = int(std::floor((l.quell.right - ox) * z + 0.5f)), d = int(std::floor((l.quell.bottom + 1 - oy) * z + 0.5f));   // 1 Quellpixel nach unten dazu: Unterlängen (g, p, y) reichen oft knapp aus dem Zeilenrechteck; der Rand ist als einfarbig geprüft
			if (cc <= 0 || d <= 0 || a >= c.ausB || b >= c.ausH || cc <= a || d <= b) continue;   // nicht in der Ansicht
			bool inAusnahme = false;
			for (const RECT& e : ausnahmen) if (l.quell.left < e.right && l.quell.right > e.left && l.quell.top < e.bottom && l.quell.bottom > e.top) { inAusnahme = true; break; }
			if (inAusnahme) continue;
			zl.push_back({ &l, a, b, cc, d });
		}
		int gezeichnet = 0;
		if (!zl.empty()) {
			c.kontext->OMSetRenderTargets(0, nullptr, nullptr);   // Direct2D braucht das Ziel für sich
			c.d2d->BeginDraw();
			c.d2d->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);   // nie ClearType im vergrößerten Bild
			for (const Z& e : zl) {
				const Lauf& l = *e.l;
				float g[3], t[3], og[3], ot[3];
				for (int i = 0; i < 3; i++) { g[i] = l.grund[i]; t[i] = l.tinte[i]; }
				const float umg = tnLum(g);
				tnFilter(g, f, umg, og, g); tnFilter(t, f, umg, ot, g);
				c.d2d->PushAxisAlignedClip(D2D1::RectF(float(e.a), float(e.b), float(e.cc), float(e.d)), D2D1_ANTIALIAS_MODE_ALIASED);
				c.pinsel->SetColor(D2D1::ColorF(og[0], og[1], og[2], 1.0f));
				c.d2d->FillRectangle(D2D1::RectF(float(e.a), float(e.b), float(e.cc), float(e.d)), c.pinsel);
				// Text: Layout in Quell-Pixeln, mit dem Zoom skaliert; waagrecht so, dass er genau in die Laufbreite passt. Grundlinie auf die von NVDA.
				const float sx = l.d.b / l.layoutB;
				const float obenQuell = l.d.grundlinie > 0 ? float(l.d.grundlinie - c.bildschirm.top) - l.grundlinie1x
				                                          : float(l.quell.top) + (float(l.quell.bottom - l.quell.top) - l.zeileH) * 0.5f;
				const float lx = (float(l.quell.left) - ox) * z, ly = (obenQuell - oy) * z;
				c.d2d->SetTransform(D2D1::Matrix3x2F::Scale(z * sx, z) * D2D1::Matrix3x2F::Translation(lx, ly));
				c.pinsel->SetColor(D2D1::ColorF(ot[0], ot[1], ot[2], 1.0f));
				c.d2d->DrawTextLayout(D2D1::Point2F(0, 0), l.layout, c.pinsel, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
				c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
				if (l.markeH > 0) markeZeichnen(c, l, f, umg, ox, oy, z);   // Rechtschreib-Welle über den neuen Text legen
				// Schreibmarke (sichtbar gerade): wie Windows sie zeichnet - umkehrend: Balken in umgekehrter Grundfarbe, der Text darin in umgekehrter Schriftfarbe,
				// scharf neu gezeichnet. (Früher wurde das Pixelbild zurückkopiert: bei breiter Marke - Windows-Einstellung Textcursor-Stärke - ein grauer,
				// verwaschener Kasten mit schemenhaftem Buchstaben.)
				if (l.caretAn && l.caretBox.right > l.caretBox.left) {
					const float x0 = std::floor((l.caretBox.left - ox) * z + 0.5f), y0 = std::floor((l.caretBox.top - oy) * z + 0.5f);
					const float x1 = std::floor((l.caretBox.right - ox) * z + 0.5f), y1 = std::floor((l.caretBox.bottom - oy) * z + 0.5f);
					float ug[3], ut[3], oug[3], out[3];
					for (int i = 0; i < 3; i++) { ug[i] = 1.0f - l.grund[i]; ut[i] = 1.0f - l.tinte[i]; }
					tnFilter(ug, f, umg, oug, ug); tnFilter(ut, f, umg, out, ug);
					c.d2d->PushAxisAlignedClip(D2D1::RectF(x0, y0, x1, y1), D2D1_ANTIALIAS_MODE_ALIASED);
					c.pinsel->SetColor(D2D1::ColorF(oug[0], oug[1], oug[2], 1.0f));
					c.d2d->FillRectangle(D2D1::RectF(x0, y0, x1, y1), c.pinsel);
					c.d2d->SetTransform(D2D1::Matrix3x2F::Scale(z * sx, z) * D2D1::Matrix3x2F::Translation(lx, ly));
					c.pinsel->SetColor(D2D1::ColorF(out[0], out[1], out[2], 1.0f));
					c.d2d->DrawTextLayout(D2D1::Point2F(0, 0), l.layout, c.pinsel, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
					c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
					c.d2d->PopAxisAlignedClip();
				}
				c.d2d->PopAxisAlignedClip();
				gezeichnet++;
			}
			c.d2d->EndDraw();
		}
		int bereit = 0, veraltet = 0, abgelehnt = 0;
		for (const Lauf& l : mLaeufe) { if (l.abgelehnt) abgelehnt++; else if (l.veraltet) veraltet++; else if (l.bereit) bereit++; }
		if (abgelehnt > 0 || veraltet > 0) {
			std::vector<std::pair<std::string, int>> zaehl;
			for (const Lauf& l : mLaeufe) if (l.abgelehnt) { auto it = std::find_if(zaehl.begin(), zaehl.end(), [&](auto& p) { return p.first == l.ablehnung; }); if (it == zaehl.end()) zaehl.emplace_back(l.ablehnung, 1); else it->second++; }
			std::string s; for (auto& p : zaehl) s += p.first + ": " + std::to_string(p.second) + "; ";
			if (veraltet > 0 && !mVeraltetGrund.empty()) s += "veraltet (" + mVeraltetGrund + "); ";
			std::lock_guard<std::mutex> g(gTnGruendeSperre); gTnGruende = s;
		} else if (gTnInfoAbgelehnt.load() != 0 || gTnInfoVeraltet.load() != 0) { std::lock_guard<std::mutex> g(gTnGruendeSperre); gTnGruende.clear(); }
		gTnInfoGesetzt = int(mLaeufe.size()); gTnInfoBereit = bereit; gTnInfoVeraltet = veraltet; gTnInfoAbgelehnt = abgelehnt; gTnInfoGezeichnet = gezeichnet;
		QueryPerformanceCounter(&q1);
		gTnInfoUs = int(1e6 * double(q1.QuadPart - q0.QuadPart) / double(fr.QuadPart));
		return gezeichnet;
	}

	// Für Tests: Zustand eines Laufs
	int anzahlLaeufe() const { return int(mLaeufe.size()); }
	bool laufBereit(int i) const { return i >= 0 && i < int(mLaeufe.size()) && mLaeufe[size_t(i)].bereit && !mLaeufe[size_t(i)].veraltet && !mLaeufe[size_t(i)].abgelehnt; }
	bool laufVeraltet(int i) const { return i >= 0 && i < int(mLaeufe.size()) && mLaeufe[size_t(i)].veraltet; }
	float laufGestalt(int i) const { return (i >= 0 && i < int(mLaeufe.size())) ? mLaeufe[size_t(i)].gestalt : -1.0f; }
	std::string gestaltStatus() const { char s[96]; snprintf(s, sizeof s, "Form: kleinster %.2f, Mittel %.2f aus %d Läufen", mGestaltMin, mGestaltAnzahl ? mGestaltSumme / mGestaltAnzahl : 0.0f, mGestaltAnzahl); return s; }
	int laufMarkenPixel(int i) const { if (i < 0 || i >= int(mLaeufe.size())) return 0; int n = 0; for (uint32_t p : mLaeufe[size_t(i)].marke) n += (p >> 24) > 0; return n; }
	bool laufAbgelehnt(int i) const { return i >= 0 && i < int(mLaeufe.size()) && mLaeufe[size_t(i)].abgelehnt; }
	const char* laufGrund(int i) const { return (i >= 0 && i < int(mLaeufe.size())) ? mLaeufe[size_t(i)].ablehnung : ""; }
	void laufFarben(int i, uint32_t& grund, uint32_t& tinte, uint64_t& summe) const {
		grund = tinte = 0; summe = 0; if (i < 0 || i >= int(mLaeufe.size())) return;
		const Lauf& l = mLaeufe[size_t(i)];
		auto p = [](const float* c) { return (uint32_t(std::lround(c[0] * 255)) << 16) | (uint32_t(std::lround(c[1] * 255)) << 8) | uint32_t(std::lround(c[2] * 255)); };
		grund = p(l.grund); tinte = p(l.tinte); summe = l.summe;
	}
	float laufBreiteSkala(int i) const { return (i >= 0 && i < int(mLaeufe.size()) && mLaeufe[size_t(i)].layoutB > 0) ? mLaeufe[size_t(i)].d.b / mLaeufe[size_t(i)].layoutB : 0.0f; }

private:
	struct Verlauf { uint64_t gen = 0; std::vector<RECT> r; };
	struct Lauf {
		TnLaufDaten d;
		RECT quell{};                  // Quell-Koordinaten (Bildschirm-relativ)
		bool bereit = false, veraltet = false, abgelehnt = false;
		bool formAbgelehnt = false;    // abgelehnt NUR für das Neuzeichnen (Schriftart fehlt, Breite, Buchstabenform); Grund und Farben sind geprüft, der Lauf dient dem Textwissen von "zweifarbig"
		std::vector<uint32_t> marke; int markeH = 0;   // Markierungen (Rechtschreib-Welle) zum Überlagern: Farbe | Deckung << 24, b x markeH Quellpixel ab quell.top
		mutable ID2D1Bitmap* markeBmp = nullptr; mutable float markeSchluessel = -1;   // daraus gebaute Direct2D-Bitmap (gefiltert) und ihr Filter-Schlüssel
		float gestalt = -1;                   // Formvergleich mit dem Bild (tnGestaltWert), -1 = nicht geprüft
		bool schnappPruefen = false;          // beim Aufnehmen: seit dem Stand gemeldete Änderung - Pixel gegen das Abbild vom Stand vergleichen
		bool pruefen = false;                 // ein Änderungs-Rechteck hat den Lauf berührt: vor dem nächsten Zeichnen die Pixel mit der Referenz vergleichen
		std::vector<uint32_t> ref;            // Pixel des Rechtecks zum Zeitpunkt des Setzens (leer: zu groß)
		RECT caretBox{ 0, 0, 0, 0 };          // Quell-Koordinaten: wo die blinkende Schreibmarke im Lauf liegt (erst bekannt, wenn sie einmal geblinkt hat)
		bool caretAn = false;                 // Schreibmarke ist gerade sichtbar: sie wird über dem neu gezeichneten Text wieder eingesetzt
		const char* ablehnung = "";
		float grund[3] = { 1, 1, 1 }, tinte[3] = { 0, 0, 0 };
		uint64_t summe = 0;
		IDWriteTextLayout* layout = nullptr;   // gehört dem Zwischenspeicher
		float layoutB = 0, grundlinie1x = 0, zeileH = 0;
	};
	struct CacheEintrag { IDWriteTextLayout* layout = nullptr; float breite = 0, grundlinie = 0, hoehe = 0; };

	std::vector<Lauf> mLaeufe; uint64_t mStand = 0; uint32_t mGesehen = 0xFFFFFFFFu;
	std::deque<Verlauf> mVerlauf; uint64_t mVerlaufAlt = 0;
	bool mEinmaligTeuer = false;  // in diesem Bild wurde eine neue Liste aufgenommen (Pixel zurückgelesen, Layouts gebaut): zählt nicht für den Leistungswächter
	ID3D11Texture2D* mSchnapp = nullptr; uint64_t mSchnappGen = 0;   // Abbild des Bildschirms zum Stand mSchnappGen (siehe vorNeuemBild)
	std::string mVeraltetGrund; // für lm_holeTextNeuGruende: was den letzten Lauf beim Aufnehmen veralten ließ
	std::map<std::wstring, CacheEintrag> mCache; IDWriteFactory* mDw = nullptr;
	ID3D11Texture2D* mLager = nullptr; int mLagerB = 0, mLagerH = 0;
	size_t mRefSumme = 0;                  // Pixel aller Referenzkopien
	ID3D11Texture2D* mScratch = nullptr;   // Kopie der Ausgabe-Größe zum Sichern der Schreibmarke

	// Layout zu einem Lauf: zwei Fassungen (GDI-kompatibel = Breiten wie Windows-GDI sie rundet; natürlich = DirectWrite), die zur Laufbreite
	// besser passende gewinnt. Größe in Quell-Pixeln (em). Rückgabe false: Schriftart fehlt oder Layout nicht baubar.
	bool layoutHolen(IDWriteFactory* dw, const TnLaufDaten& d, CacheEintrag& aus) {
		std::wstring schluessel = d.art + L"\x1f" + std::to_wstring(int(d.px * 100)) + L"\x1f" + std::to_wstring(d.gewicht) + L"\x1f" + std::to_wstring(d.kursiv) + L"\x1f" + std::to_wstring(d.b) + L"\x1f" + d.text;
		auto it = mCache.find(schluessel);
		if (it != mCache.end()) { aus = it->second; return aus.layout != nullptr; }
		if (mCache.size() > 1200) { for (auto& e : mCache) if (e.second.layout) e.second.layout->Release(); mCache.clear(); }
		CacheEintrag neu;
		IDWriteFontCollection* sammlung = nullptr; UINT32 idx = 0; BOOL da = FALSE;
		if (SUCCEEDED(dw->GetSystemFontCollection(&sammlung, FALSE)) && sammlung) { sammlung->FindFamilyName(d.art.c_str(), &idx, &da); sammlung->Release(); }
		if (da) {
			IDWriteTextFormat* fmt = nullptr;
			const int gew = std::max(100, std::min(900, d.gewicht));
			if (SUCCEEDED(dw->CreateTextFormat(d.art.c_str(), nullptr, DWRITE_FONT_WEIGHT(gew), d.kursiv ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
				DWRITE_FONT_STRETCH_NORMAL, d.px, L"de-de", &fmt)) && fmt) {
				fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
				IDWriteTextLayout* l1 = nullptr; IDWriteTextLayout* l2 = nullptr;
				dw->CreateTextLayout(d.text.c_str(), UINT32(d.text.size()), fmt, 100000.0f, 1000.0f, &l1);
				dw->CreateGdiCompatibleTextLayout(d.text.c_str(), UINT32(d.text.size()), fmt, 100000.0f, 1000.0f, 1.0f, nullptr, FALSE, &l2);
				auto breite = [](IDWriteTextLayout* l) { DWRITE_TEXT_METRICS m{}; return (l && SUCCEEDED(l->GetMetrics(&m))) ? m.widthIncludingTrailingWhitespace : 0.0f; };
				const float b1 = breite(l1), b2 = breite(l2);
				IDWriteTextLayout* wahl = nullptr; float bw = 0;
				if (l1 && l2) { if (std::fabs(b2 - d.b) <= std::fabs(b1 - d.b)) { wahl = l2; bw = b2; l1->Release(); } else { wahl = l1; bw = b1; l2->Release(); } }
				else if (l1) { wahl = l1; bw = b1; } else if (l2) { wahl = l2; bw = b2; }
				if (wahl) {
					DWRITE_LINE_METRICS lm{}; UINT32 n = 0;
					wahl->GetLineMetrics(&lm, 1, &n);
					neu.layout = wahl; neu.breite = bw; neu.grundlinie = lm.baseline; neu.hoehe = lm.height;
				}
				fmt->Release();
			}
		}
		mCache[schluessel] = neu; aus = neu;
		return aus.layout != nullptr;
	}

	// Nimmt eine neue Liste auf (falls gesetzt) und holt die Quell-Pixel der noch nicht gelesenen Läufe.
	void aufnehmen(const TnKontext& c) {
		if (mDw != c.dw) { // andere Fabrik: Layouts gehören der alten
			for (auto& e : mCache) if (e.second.layout) e.second.layout->Release();
			mCache.clear(); mDw = c.dw; mGesehen = 0xFFFFFFFFu;
		}
		const uint32_t zaehler = gTnZaehler.load();
		if (zaehler == mGesehen) return;
		std::vector<TnLaufDaten> liste; uint64_t stand;
		{ std::lock_guard<std::mutex> g(gTnSperre); liste = gTnListe; stand = gTnListeStand; }
		mGesehen = zaehler; mStand = stand; mVeraltetGrund.clear(); mEinmaligTeuer = true;
		markenFreigeben(); mLaeufe.clear(); mLaeufe.reserve(liste.size());
		for (auto& d : liste) {
			Lauf l; l.d = d;
			l.quell = RECT{ d.x - c.bildschirm.left, d.y - c.bildschirm.top, d.x - c.bildschirm.left + d.b, d.y - c.bildschirm.top + d.h };
			auto ablehnen = [&](const char* grund) { l.abgelehnt = true; l.ablehnung = grund; };
			auto formAblehnen = [&](const char* grund) { l.abgelehnt = true; l.formAbgelehnt = true; l.ablehnung = grund; };
			for (wchar_t& w : l.d.text) if (w == L'\t' || w == 0xA0) w = L' ';
			if (d.b <= 0 || d.h <= 0 || !(d.px >= 3.0f && d.px <= 400.0f)) ablehnen("Maße unbrauchbar");
			else if (l.d.text.empty() || l.d.text.find_first_of(L"\r\n") != std::wstring::npos) ablehnen("Text leer oder mit Zeilenumbruch");
			else if (l.quell.left < 0 || l.quell.top < 0 || l.quell.right > c.breite || l.quell.bottom > c.hoehe) ablehnen("Rechteck nicht ganz auf diesem Bildschirm");
			else {
				CacheEintrag ce;
				if (!layoutHolen(c.dw, l.d, ce)) formAblehnen("Schriftart fehlt");
				else if (!tnBreitePasst(float(d.b), ce.breite)) {
					const float f = float(d.b) / ce.breite;
					TnLaufDaten d2 = l.d; d2.px = std::round(d.px * f * 4.0f) / 4.0f;   // auf Viertelpixel: wenige verschiedene Layouts im Zwischenspeicher
					CacheEintrag ce2;
					if (f > 1.0f && f <= TN_GROESSE_ANPASSEN && d2.px <= 400.0f && layoutHolen(c.dw, d2, ce2) && tnBreitePasst(float(d.b), ce2.breite) && std::fabs(ce2.hoehe / float(d.h) - 1.0f) <= TN_MAX_ABWEICHUNG) {   // die neue Größe muss auch die Höhe erklären (sonst ist das Rechteck falsch, nicht die Größe)
						l.d.px = d2.px; ce = ce2;
					} else formAblehnen("Breite passt nicht (über 8 %)");
				}
				if (!l.abgelehnt) { l.layout = ce.layout; l.layoutB = ce.breite; l.grundlinie1x = ce.grundlinie; l.zeileH = ce.hoehe; }
			}
			// veraltet seit dem Stand, auf dem NVDA gelesen hat?
			if (!l.abgelehnt || l.formAbgelehnt) {
				if (stand < mVerlaufAlt) { l.veraltet = true; mVeraltetGrund = "Verlauf zu kurz"; }
				else for (const Verlauf& v : mVerlauf) {
					if (v.gen <= stand) continue;
					for (const RECT& s : v.r) if (tnSchmutzTrifft(l.quell, s)) {
						if (mSchnapp && mSchnappGen == stand) { l.schnappPruefen = true; break; }   // die Pixel entscheiden (nach dem Auslesen)
						l.veraltet = true;
						mVeraltetGrund = "Bild " + std::to_string(v.gen - stand) + " nach dem Stand, Rechteck " + std::to_string(s.left) + "," + std::to_string(s.top) + "," + std::to_string(s.right) + "," + std::to_string(s.bottom);
						break;
					}
					if (l.veraltet || l.schnappPruefen) break;
				}
			}
			mLaeufe.push_back(std::move(l));
		}
		mRefSumme = 0;
		auslesen(c);
		pruefeGestalt(c);
		pruefeGegenAbbild(c);
	}

	// Formprüfung: alle neu bereiten Läufe in Originalgröße in eine Probe-Fläche zeichnen (Direct2D, ein Rücklesen), mit den Bildpixeln vergleichen.
	ID2D1Bitmap1* mGestaltZiel = nullptr; ID2D1Bitmap1* mGestaltLesen = nullptr; UINT32 mGestaltB = 0, mGestaltH = 0;
	float mGestaltMin = 2, mGestaltSumme = 0; int mGestaltAnzahl = 0;   // Fehlersuche: kleinster / mittlerer Wert der angenommenen Läufe
	void gestaltFreigeben() { if (mGestaltZiel) { mGestaltZiel->Release(); mGestaltZiel = nullptr; } if (mGestaltLesen) { mGestaltLesen->Release(); mGestaltLesen = nullptr; } mGestaltB = mGestaltH = 0; }
	void pruefeGestalt(const TnKontext& c) {
		if (!c.d2d || !c.pinsel) return;
		struct Tl { size_t i; int x, y, b, h; };
		std::vector<Tl> ts; const int AB = 2048; int ax = 0, ay = 0, zh = 0;
		for (size_t i = 0; i < mLaeufe.size(); i++) {
			const Lauf& l = mLaeufe[i];
			if (!l.bereit || l.abgelehnt || l.veraltet || l.ref.empty() || !l.layout || l.gestalt >= 0) continue;
			const int b = int(l.quell.right - l.quell.left), h = int(l.quell.bottom - l.quell.top);
			if (b <= 0 || h <= 0 || b > AB) continue;
			if (ax + b + 4 > AB) { ax = 0; ay += zh + 4; zh = 0; }
			if (ay + h + 4 > 4096) break;
			ts.push_back({ i, ax, ay, b, h }); ax += b + 4; zh = std::max(zh, h);
		}
		if (ts.empty()) return;
		const UINT32 W = AB, H = UINT32(ay + zh + 4);
		if (!mGestaltZiel || mGestaltB < W || mGestaltH < H) {
			gestaltFreigeben();
			const D2D1_PIXEL_FORMAT pf = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
			if (FAILED(c.d2d->CreateBitmap(D2D1::SizeU(W, std::max(H, 256u)), nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, pf), &mGestaltZiel)) ||
				FAILED(c.d2d->CreateBitmap(D2D1::SizeU(W, std::max(H, 256u)), nullptr, 0, D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, pf), &mGestaltLesen))) { gestaltFreigeben(); return; }
			mGestaltB = W; mGestaltH = std::max(H, 256u);
		}
		ID2D1Image* altesZiel = nullptr; c.d2d->GetTarget(&altesZiel);
		c.d2d->SetTarget(mGestaltZiel);
		c.d2d->BeginDraw();
		c.d2d->Clear(D2D1::ColorF(0, 0, 0, 0));
		c.d2d->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
		c.pinsel->SetColor(D2D1::ColorF(1, 1, 1, 1));
		for (const Tl& t : ts) {
			const Lauf& l = mLaeufe[t.i];
			const float sx = l.d.b / l.layoutB;
			const float obenQuell = l.d.grundlinie > 0 ? float(l.d.grundlinie - c.bildschirm.top) - l.grundlinie1x : float(l.quell.top) + (float(t.h) - l.zeileH) * 0.5f;
			c.d2d->SetTransform(D2D1::Matrix3x2F::Scale(sx, 1.0f) * D2D1::Matrix3x2F::Translation(float(t.x), float(t.y) + (obenQuell - float(l.quell.top))));
			c.d2d->DrawTextLayout(D2D1::Point2F(0, 0), l.layout, c.pinsel, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
		}
		c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
		const HRESULT hr = c.d2d->EndDraw();
		c.d2d->SetTarget(altesZiel); if (altesZiel) altesZiel->Release();
		if (FAILED(hr)) return;
		const D2D1_POINT_2U null{ 0, 0 }; const D2D1_RECT_U alles{ 0, 0, W, H };
		if (FAILED(mGestaltLesen->CopyFromBitmap(&null, mGestaltZiel, &alles))) return;
		D2D1_MAPPED_RECT m{};
		if (FAILED(mGestaltLesen->Map(D2D1_MAP_OPTIONS_READ, &m))) return;
		for (const Tl& t : ts) {
			Lauf& l = mLaeufe[t.i];
			std::vector<uint8_t> r(size_t(t.b) * t.h), s(r.size());
			for (int y = 0; y < t.h; y++) for (int x = 0; x < t.b; x++) r[size_t(y) * t.b + x] = m.bits[size_t(t.y + y) * m.pitch + size_t(t.x + x) * 4 + 3] > 128;
			const int gr = int(l.grund[0] * 255 + 0.5f), gg = int(l.grund[1] * 255 + 0.5f), gb = int(l.grund[2] * 255 + 0.5f);
			int dmax = 0; std::vector<int> ab(r.size());
			for (size_t k = 0; k < ab.size(); k++) { const uint32_t p = l.ref[k]; ab[k] = std::max({ std::abs(int((p >> 16) & 255) - gr), std::abs(int((p >> 8) & 255) - gg), std::abs(int(p & 255) - gb) }); dmax = std::max(dmax, ab[k]); }
			const int schwelle = std::max(40, dmax * 45 / 100);
			for (size_t k = 0; k < ab.size(); k++) s[k] = ab[k] >= schwelle;
			for (int y = 0; y < t.h && l.markeH > 0; y++) for (int x = 0; x < t.b; x++) if ((l.marke[size_t(y) * t.b + x] >> 24) > 0) s[size_t(y) * t.b + x] = 0;   // Rechtschreib-Welle ist keine Schrift
			l.gestalt = tnGestaltWert(r, s, t.b, t.h);
			if (l.gestalt < TN_GESTALT_MIN) formAbweisen(t.i, "Text passt nicht zum Bild (Buchstabenform)");
			else { mGestaltMin = std::min(mGestaltMin, l.gestalt); mGestaltSumme += l.gestalt; mGestaltAnzahl++; }
		}
		mGestaltLesen->Unmap();
		{ std::lock_guard<std::mutex> g(gTnGruendeSperre); gTnGestaltInfo = gestaltStatus() + "; "; }
	}

	// Läufe mit gemeldeter Änderung seit dem Stand: ihre Pixel im Abbild (Stand) gegen jetzt (Referenz aus dem Auslesen). Gleich oder nur die blinkende
	// Schreibmarke: gültig. Sonst (oder nicht vergleichbar) veraltet - NVDA hat dann etwas gelesen, das nicht mehr zu sehen ist.
	void pruefeGegenAbbild(const TnKontext& c) {
		std::vector<Teil> teile; std::vector<size_t> weg;
		for (size_t i = 0; i < mLaeufe.size(); i++) {
			Lauf& l = mLaeufe[i]; if (!l.schnappPruefen) continue;
			l.schnappPruefen = false;
			if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || !l.bereit) continue;
			if (l.ref.empty() || !mSchnapp) { l.veraltet = true; mVeraltetGrund = "kein Vergleich mit dem Abbild möglich"; continue; }
			teile.push_back({ i, l.quell });
		}
		if (teile.empty()) return;
		const bool ok = leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) {
			Lauf& l = mLaeufe[t.idx];
			const int b = int(l.quell.right - l.quell.left), h = int(l.quell.bottom - l.quell.top);
			std::vector<uint32_t> damals(size_t(b) * h);
			for (int y = 0; y < h; y++) memcpy(&damals[size_t(y) * b], daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4, size_t(b) * 4);
			if (tnAenderung(damals, l.ref, b, h) == 2) { l.veraltet = true; mVeraltetGrund = "Pixel seit dem Stand geändert"; }
		}, mSchnapp);
		if (!ok) for (const Teil& t : teile) mLaeufe[t.idx].veraltet = true;
		for (size_t i : weg) mLaeufe[i].veraltet = true;
	}

	struct Teil { size_t idx; RECT g; int dx = 0, dy = 0; };

	// Liest die Rechtecke teile[i].g (Quell-Koordinaten) in EINEM Durchgang von der Grafikkarte: sie werden in eine Staging-Textur gepackt, einmal abgeholt.
	// fn(Teil, daten, pitch) wird je Teil aufgerufen. Rückgabe false: nichts lesbar (dann ist fn nicht aufgerufen worden); zu große Teile werden in `weg` gemeldet.
	template <class F> bool leseTeile(const TnKontext& c, std::vector<Teil>& teile, std::vector<size_t>& weg, F fn, ID3D11Texture2D* quelle = nullptr) {
		int pb = 64;
		for (const Teil& t : teile) pb = std::max<int>(pb, int(t.g.right - t.g.left));
		pb = std::min(pb, 4096);
		int x = 0, y = 0, zh = 0;
		std::vector<Teil> ok;
		for (Teil t : teile) {
			const int w = int(t.g.right - t.g.left), h = int(t.g.bottom - t.g.top);
			if (w <= 0 || h <= 0 || w > pb) { weg.push_back(t.idx); continue; }
			if (x + w > pb) { x = 0; y += zh; zh = 0; }
			if (y + h > 8192) { weg.push_back(t.idx); continue; }
			t.dx = x; t.dy = y; x += w; zh = std::max(zh, h);
			ok.push_back(t);
		}
		if (ok.empty()) return false;
		const int ph = y + zh;
		if (!mLager || mLagerB < pb || mLagerH < ph) {
			if (mLager) { mLager->Release(); mLager = nullptr; }
			D3D11_TEXTURE2D_DESC td{}; td.Width = UINT(std::max(pb, mLagerB)); td.Height = UINT(std::max(ph, mLagerH)); td.MipLevels = 1; td.ArraySize = 1;
			td.Format = DXGI_FORMAT_B8G8R8A8_UNORM; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_STAGING; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
			if (FAILED(c.geraet->CreateTexture2D(&td, nullptr, &mLager))) { for (auto& t : ok) weg.push_back(t.idx); return false; }
			mLagerB = int(td.Width); mLagerH = int(td.Height);
		}
		for (const Teil& t : ok) {
			D3D11_BOX box{ UINT(t.g.left), UINT(t.g.top), 0, UINT(t.g.right), UINT(t.g.bottom), 1 };
			c.kontext->CopySubresourceRegion(mLager, 0, UINT(t.dx), UINT(t.dy), 0, quelle ? quelle : c.kopie, 0, &box);
		}
		D3D11_MAPPED_SUBRESOURCE ms;
		if (FAILED(c.kontext->Map(mLager, 0, D3D11_MAP_READ, 0, &ms))) { for (auto& t : ok) weg.push_back(t.idx); return false; }
		for (const Teil& t : ok) fn(t, (const uint8_t*)ms.pData, ms.RowPitch);
		c.kontext->Unmap(mLager, 0);
		return true;
	}

	// Ein Auslesen für alle neuen Läufe: Rechteck plus 2 Pixel Rand, daraus Grund, Tinte und Prüfungen.
	void auslesen(const TnKontext& c) {
		std::vector<Teil> teile; std::vector<size_t> weg;
		for (size_t i = 0; i < mLaeufe.size(); i++) {
			const Lauf& l = mLaeufe[i]; if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || l.bereit) continue;
			teile.push_back({ i, RECT{ std::max<LONG>(0, l.quell.left - 2), std::max<LONG>(0, l.quell.top - 2), std::min<LONG>(c.breite, l.quell.right + 2), std::min<LONG>(c.hoehe, l.quell.bottom + 2) } });
		}
		if (teile.empty()) return;
		leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) { analysieren(mLaeufe[t.idx], t.g, daten, pitch, t.dx, t.dy); });
		for (size_t i : weg) if (!mLaeufe[i].bereit) abweisen(i, "Auslesen nicht möglich");
	}

	// Läufe, die ein Änderungs-Rechteck berührt hat: Pixel gegen die Referenz. Unverändert oder nur die Schreibmarke: Lauf bleibt gültig. Sonst veraltet.
	void pruefeVeraenderte(const TnKontext& c) {
		std::vector<Teil> teile; std::vector<size_t> weg;
		for (size_t i = 0; i < mLaeufe.size(); i++) {
			Lauf& l = mLaeufe[i]; if (!l.pruefen) continue;
			l.pruefen = false;
			if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || !l.bereit) continue;
			if (l.ref.empty()) { l.veraltet = true; continue; }   // zu groß für eine Referenz: jede Berührung zählt
			teile.push_back({ i, l.quell });
		}
		if (teile.empty()) return;
		const bool ok = leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) {
			Lauf& l = mLaeufe[t.idx];
			const int b = int(l.quell.right - l.quell.left), h = int(l.quell.bottom - l.quell.top);
			std::vector<uint32_t> neu(size_t(b) * h);
			for (int y = 0; y < h; y++) memcpy(&neu[size_t(y) * b], daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4, size_t(b) * 4);
			RECT box{};
			const int art = tnAenderung(l.ref, neu, b, h, &box);
			if (art == 2) { l.veraltet = true; return; }
			if (art == 1) l.caretBox = RECT{ l.quell.left + box.left, l.quell.top + box.top, l.quell.left + box.right, l.quell.top + box.bottom };
			if (l.caretBox.right > l.caretBox.left) {
				// Schreibmarke sichtbar? Dann liegt im Kasten die Umkehrung des Grundes (weit vom Grund), sonst der Grund selbst bzw. Schrift.
				const int gr = int(l.grund[0] * 255 + 0.5f), gg = int(l.grund[1] * 255 + 0.5f), gb = int(l.grund[2] * 255 + 0.5f);
				int fern = 0, alle = 0;
				for (int y = l.caretBox.top; y < l.caretBox.bottom; y++) for (int x = l.caretBox.left; x < l.caretBox.right; x++) {
					const uint32_t p = neu[size_t(y - l.quell.top) * b + (x - l.quell.left)];
					const int a = std::max({ std::abs(int((p >> 16) & 255) - gr), std::abs(int((p >> 8) & 255) - gg), std::abs(int(p & 255) - gb) });
					alle++; fern += a >= 100;
				}
				l.caretAn = alle > 0 && fern * 100 >= alle * 70;
			}
		});
		(void)ok;
		for (size_t i : weg) mLaeufe[i].veraltet = true;
	}

	// Die Markierungen eines Laufs vergrößert (weich) über den neu gezeichneten Text legen; Farben durch denselben Filter wie Text und Pixelbild.
	void markeZeichnen(const TnKontext& c, const Lauf& l, const TnFilterWerte& f, float umg, float ox, float oy, float z) {
		const float schluessel = float(f.filter) * 1000.0f + f.faAktiv * 7.0f + f.faH * 13.0f + f.faK * 17.0f + f.faS * 19.0f + f.toenSt * 23.0f + f.toen[0] * 29.0f + f.toen[1] * 31.0f + f.toen[2] * 37.0f
			+ f.zweiSchrift[0] * 41.0f + f.zweiSchrift[1] * 43.0f + f.zweiSchrift[2] * 47.0f + f.zweiGrund[0] * 53.0f + f.zweiGrund[1] * 59.0f + f.zweiGrund[2] * 61.0f;
		const int b = int(l.quell.right - l.quell.left);
		if (l.markeBmp && l.markeSchluessel != schluessel) { l.markeBmp->Release(); l.markeBmp = nullptr; }
		if (!l.markeBmp) {
			std::vector<uint32_t> bgra(l.marke.size());
			for (size_t i = 0; i < l.marke.size(); i++) {
				const uint32_t p = l.marke[i]; const float a = float(p >> 24) / 255.0f;
				if (a <= 0) { bgra[i] = 0; continue; }
				float in[3] = { ((p >> 16) & 255) / 255.0f, ((p >> 8) & 255) / 255.0f, (p & 255) / 255.0f }, o[3];
				tnFilter(in, f, umg, o, l.grund);
				auto k = [&](float v) { return uint32_t(std::lround(tnSat(v) * a * 255.0f)); };
				bgra[i] = (uint32_t(std::lround(a * 255.0f)) << 24) | (k(o[0]) << 16) | (k(o[1]) << 8) | k(o[2]);
			}
			const D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
			const HRESULT hr = c.d2d->CreateBitmap(D2D1::SizeU(UINT32(b), UINT32(l.markeH)), bgra.data(), UINT32(b) * 4, &bp, &l.markeBmp);
			if (FAILED(hr)) { mMarkenHr = hr; l.markeBmp = nullptr; return; }
			l.markeSchluessel = schluessel;
		}
		const D2D1_RECT_F ziel = D2D1::RectF((float(l.quell.left) - ox) * z, (float(l.quell.top) - oy) * z, (float(l.quell.right) - ox) * z, (float(l.quell.top + l.markeH) - oy) * z);
		c.d2d->DrawBitmap(l.markeBmp, &ziel, 1.0f, D2D1_INTERPOLATION_MODE_LINEAR, nullptr, nullptr);
		mMarkenGezeichnet++;
	}

	int mMarkenGezeichnet = 0; HRESULT mMarkenHr = S_OK;   // Fehlersuche
public:
	std::string markenStatus() const { char s[80]; snprintf(s, sizeof s, "Überlagerungen %d, letzter Fehler 0x%08lX", mMarkenGezeichnet, (unsigned long)mMarkenHr); return s; }
private:

	void markenFreigeben() { for (Lauf& l : mLaeufe) if (l.markeBmp) { l.markeBmp->Release(); l.markeBmp = nullptr; } }

	void abweisen(size_t i, const char* grund) { mLaeufe[i].abgelehnt = true; mLaeufe[i].formAbgelehnt = false; mLaeufe[i].ablehnung = grund; }
	void formAbweisen(size_t i, const char* grund) { mLaeufe[i].abgelehnt = true; mLaeufe[i].formAbgelehnt = true; mLaeufe[i].ablehnung = grund; }

	// Grundfarbe (häufigste Farbe im 2-Pixel-Rand um das Rechteck), Prüfungen und Tintenfarbe aus den Pixeln.
	void analysieren(Lauf& l, const RECT& g, const uint8_t* daten, UINT pitch, int dx, int dy) {
		const RECT q = l.quell;
		auto pix = [&](int x, int y) { return *(const uint32_t*)(daten + size_t(dy + (y - g.top)) * pitch + size_t(dx + (x - g.left)) * 4); };
		struct Bin { int n = 0; long sr = 0, sg = 0, sb = 0; };
		std::map<uint32_t, Bin> bins; int ringN = 0;
		auto ringPixel = [&](uint32_t p) { const int r = (p >> 16) & 255, gg = (p >> 8) & 255, b = p & 255; Bin& bn = bins[uint32_t(((r >> 3) << 10) | ((gg >> 3) << 5) | (b >> 3))]; bn.n++; bn.sr += r; bn.sg += gg; bn.sb += b; ringN++; };
		for (int y = g.top; y < g.bottom; y++) for (int x = g.left; x < g.right; x++) {
			const bool innen = x >= q.left && x < q.right && y >= q.top && y < q.bottom;
			if (!innen) ringPixel(pix(x, y));
		}
		if (ringN < 8) { // Rechteck reicht bis an den Bildschirmrand: ersatzweise die äußerste Pixelreihe des Rechtecks
			bins.clear(); ringN = 0;
			for (int y = q.top; y < q.bottom; y++) for (int x = q.left; x < q.right; x++) if (x == q.left || x == q.right - 1 || y == q.top || y == q.bottom - 1) ringPixel(pix(x, y));
		}
		const Bin* best = nullptr; for (auto& b : bins) if (!best || b.second.n > best->n) best = &b.second;
		float grund[3] = { 1, 1, 1 };
		const bool grundAuto = l.d.grund == 0xFFFFFFFFu;
		if (grundAuto) {
			if (!best || best->n < ringN * 0.6) { abweisen(size_t(&l - &mLaeufe[0]), "Grund nicht einfarbig (Verlauf, Bild)"); return; }
			grund[0] = float(best->sr) / float(best->n) / 255.0f; grund[1] = float(best->sg) / float(best->n) / 255.0f; grund[2] = float(best->sb) / float(best->n) / 255.0f;
		} else { grund[0] = ((l.d.grund >> 16) & 255) / 255.0f; grund[1] = ((l.d.grund >> 8) & 255) / 255.0f; grund[2] = (l.d.grund & 255) / 255.0f; }
		const size_t nr = size_t(&l - &mLaeufe[0]);
		const int gr = int(grund[0] * 255 + 0.5f), gg = int(grund[1] * 255 + 0.5f), gb = int(grund[2] * 255 + 0.5f);
		auto abstand = [&](uint32_t p) { return std::max({ std::abs(int((p >> 16) & 255) - gr), std::abs(int((p >> 8) & 255) - gg), std::abs(int(p & 255) - gb) }); };
		// Rand: enthält er Schrift (mehr als 12 % der Randpixel weit vom Grund), liegt das Rechteck nicht richtig (verschoben, falsche Zeile).
		{
			int fern = 0, n = 0;
			for (int y = g.top; y < g.bottom; y++) for (int x = g.left; x < g.right; x++) {
				if (x >= q.left && x < q.right && y >= q.top && y < q.bottom) continue;
				n++; fern += abstand(pix(x, y)) > 80;
			}
			if (n >= 8 && fern * 100 > n * 12) { abweisen(nr, "Rand enthält Schrift (Rechteck verschoben?)"); return; }
		}
		// Innenraum: mindestens die Hälfte der Pixel muss zum Grund passen (sonst ist es z. B. markierter Text auf farbigem Grund). Tinte = am weitesten vom Grund.
		int nah = 0, innenN = 0, dmax = 0; uint64_t h = 14695981039346656037ull;
		for (int y = q.top; y < q.bottom; y++) for (int x = q.left; x < q.right; x++) {
			const uint32_t p = pix(x, y) | 0xFF000000u; innenN++;
			const int a = abstand(p); if (a <= 24) nah++; dmax = std::max(dmax, a);
			h ^= p; h *= 1099511628211ull;
		}
		l.summe = h;
		if (size_t(innenN) <= TN_REF_MAX_PIXEL && mRefSumme + size_t(innenN) <= TN_REF_SUMME_MAX) { mRefSumme += size_t(innenN); l.ref.resize(size_t(innenN)); const int bb = int(q.right - q.left); for (int y = q.top; y < q.bottom; y++) for (int x = q.left; x < q.right; x++) l.ref[size_t(y - q.top) * bb + (x - q.left)] = pix(x, y); }
		if (innenN == 0 || nah * 2 < innenN) { abweisen(nr, "Innenraum passt nicht zum Grund (markiert, anderer Untergrund)"); return; }
		if (dmax < 48) { abweisen(nr, "kein Text im Pixelbild zu erkennen"); return; }
		// Lage der Schrift im Rechteck: sie muss fast die ganze Breite füllen (Rechteck = Vorschubbreite des Textes). Ist sie verschoben, passt der Neuzeichnen-Text nicht.
		{
			const int schwelleInk = std::max(40, dmax / 2); int links = -1, rechts = -1;
			for (int x = q.left; x < q.right && links < 0; x++) for (int y = q.top; y < q.bottom; y++) if (abstand(pix(x, y)) >= schwelleInk) { links = x - q.left; break; }
			for (int x = q.right - 1; x >= q.left && rechts < 0; x--) for (int y = q.top; y < q.bottom; y++) if (abstand(pix(x, y)) >= schwelleInk) { rechts = q.right - 1 - x; break; }
			const int tol = std::max(4, int(0.45f * l.d.px));
			if (links < 0 || links > tol || rechts > tol) { abweisen(nr, "Schrift liegt nicht im Rechteck (verschoben?)"); return; }
			// senkrecht: die Schrift reicht von oben bis unten nicht weiter als bis zu 45 % der Höhe an den Rand heran (ohne Oberlängen bzw. Unterlängen bleibt oben bzw. unten etwas frei)
			int oben = -1, unten = -1; const int hoehe = q.bottom - q.top;
			for (int y = q.top; y < q.bottom && oben < 0; y++) for (int x = q.left; x < q.right; x++) if (abstand(pix(x, y)) >= schwelleInk) { oben = y - q.top; break; }
			for (int y = q.bottom - 1; y >= q.top && unten < 0; y--) for (int x = q.left; x < q.right; x++) if (abstand(pix(x, y)) >= schwelleInk) { unten = q.bottom - 1 - y; break; }
			if (oben < 0 || oben * 100 > hoehe * 45 || unten * 100 > hoehe * 45) { abweisen(nr, "Schrift liegt nicht im Rechteck (senkrecht verschoben?)"); return; }
		}
		// Tinte: Mittel der Pixel mit der vollsten Deckung (bei dünner Schrift erreicht keins die reine Textfarbe)
		float probe[3] = { 0, 0, 0 };
		{
			long sr = 0, sg = 0, sb = 0; int n = 0; const int schwelle = std::max(40, dmax * 9 / 10);
			for (int y = q.top; y < q.bottom; y++) for (int x = q.left; x < q.right; x++) { const uint32_t p = pix(x, y); if (abstand(p) >= schwelle) { sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255; n++; } }
			if (n == 0) { abweisen(nr, "kein Text im Pixelbild zu erkennen"); return; }
			probe[0] = float(sr) / n / 255.0f; probe[1] = float(sg) / n / 255.0f; probe[2] = float(sb) / n / 255.0f;
		}
		float tinte[3] = { probe[0], probe[1], probe[2] };
		bool nvdaFarbe = false;
		if (l.d.farbe != 0xFFFFFFFFu) {
			// NVDA nennt die Farbe. Sie gilt, solange sie zum Pixelbild passt (gleiche Richtung zum Grund: dunkler oder heller, und gut sichtbar). Sonst (dunkles Design, "automatische" Farbe) die abgetastete.
			const float gf[3] = { ((l.d.farbe >> 16) & 255) / 255.0f, ((l.d.farbe >> 8) & 255) / 255.0f, (l.d.farbe & 255) / 255.0f };
			const float lg = tnLum(grund), dg = tnLum(gf) - lg, dp = tnLum(probe) - lg;
			if (std::fabs(dg) >= 0.15f && (dg > 0) == (dp > 0)) { for (int i = 0; i < 3; i++) tinte[i] = gf[i]; nvdaFarbe = true; }
		}
		// Markierungen (Rechtschreib-Welle) suchen: im Rechteck plus der Zeile darunter, die das Neuzeichnen mit übermalt. Gemessen gegen die Schriftfarbe von NVDA, wenn
		// sie gilt - die abgetastete ist durch eine rote Welle auf Weiß selbst rötlich (die Welle ist so "weit vom Grund" wie schwarze Schrift); dann wird sie ohne
		// die Markierungs-Pixel neu gemittelt.
		{
			const int b = int(q.right - q.left), mh = int(std::min<LONG>(q.bottom + 1, g.bottom) - q.top);
			std::vector<uint32_t> px(size_t(b) * mh);
			for (int y = 0; y < mh; y++) for (int x = 0; x < b; x++) px[size_t(y) * b + x] = pix(q.left + x, q.top + y);
			std::vector<uint8_t> maske = tnMarkenMaske(px, b, mh, grund, tinte, l.d.px);
			l.marke.clear(); l.markeH = 0;
			if (!maske.empty() && !nvdaFarbe) {
				long sr = 0, sg = 0, sb = 0; int n = 0; const int schwelle = std::max(40, dmax * 9 / 10);
				for (int y = 0; y < int(q.bottom - q.top) && y < mh; y++) for (int x = 0; x < b; x++) {
					if (maske[size_t(y) * b + x]) continue;
					const uint32_t p = px[size_t(y) * b + x]; if (abstand(p) >= schwelle) { sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255; n++; }
				}
				if (n > 0) { tinte[0] = float(sr) / n / 255.0f; tinte[1] = float(sg) / n / 255.0f; tinte[2] = float(sb) / n / 255.0f; maske = tnMarkenMaske(px, b, mh, grund, tinte, l.d.px); }
			}
			if (!maske.empty()) { l.marke.resize(px.size()); l.markeH = mh; for (size_t i = 0; i < px.size(); i++) l.marke[i] = (px[i] & 0xFFFFFFu) | (uint32_t(maske[i]) << 24); }
		}
		for (int i = 0; i < 3; i++) { l.grund[i] = grund[i]; l.tinte[i] = tinte[i]; }
		l.bereit = true;
	}
};
