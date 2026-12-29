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
std::atomic<int> gTnFett{ 0 };   // Schalter "Fette Schrift": neu gezeichneter Text mit kräftigeren Strichen, Lage und Breite bleiben
constexpr float TN_FETT = 0.022f;   // so viel wächst ein Strich nach jeder Seite, je Schriftgröße (Segoe UI: Stamm 0,09 -> 0,134; Fettschnitt 0,15)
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
std::wstring gTnSchriftOrdner; std::atomic<int> gTnSchriftOrdnerNr{ 0 };   // siehe lm_setzeSchriftOrdner (gTnSperre)
std::atomic<int> gTnGerollt{ 0 };                // zählt Läufe, die beim Scrollen mitgewandert sind (lm_holeTextNeuGerollt): dann fehlen am Rand neue Zeilen
std::atomic<int> gTnInfoUs{ 0 };                  // Dauer des letzten Durchgangs (Prozessor-Seite) in Mikrosekunden

// ---------- reine Funktionen (im Selbsttest einzeln geprüft) ----------

// Um wie viele Pixel liegt das Bild (soll) gegen die Probezeichnung (ist) verschoben? Vergleicht die Tinte je Zeile bzw. Spalte in Viertelpixeln bis +-weit.
// 0 bei zu wenig Tinte. Der Browser meldet Rechtecke nur auf ganze Pixel gerundet; ohne den Ausgleich sitzen Nachbarstücke bei 8-fach bis 8 Pixel versetzt.
inline float tnVersatz(const std::vector<float>& ist, const std::vector<float>& soll, float weit) {
	const int n = int(ist.size()); if (n < 4 || soll.size() != ist.size()) return 0;
	double si = 0, ss = 0; for (int i = 0; i < n; i++) { si += ist[size_t(i)]; ss += soll[size_t(i)]; }
	if (si < 1 || ss < 1) return 0;
	const double k = ss / si; double best = 1e300; float wahl = 0;
	auto wert = [&](float x) { const int i = int(std::floor(x)); const float f = x - float(i); auto g = [&](int j) { return j >= 0 && j < n ? ist[size_t(j)] : 0.0f; }; return g(i) * (1 - f) + g(i + 1) * f; };
	for (int q = 0; q <= int(weit * 4); q++) for (int v : { q, -q }) {
		const float d = float(v) * 0.25f; double fehler = 0;
		for (int i = 0; i < n; i++) { const double e = wert(float(i) - d) * k - soll[size_t(i)]; fehler += e * e; }
		if (fehler < best * 0.98) { best = fehler; wahl = d; }   // bei Gleichstand die kleinere Verschiebung
	}
	return wahl;
}

// Gerollt? Sucht den Streifen `alt` (b x h, eine Textzeile) Punkt für Punkt gleich in `neu` (b x hn, dessen Zeile 0 liegt um `oben` Zeilen über der alten Lage).
// Liefert alle passenden Verschiebungen (nach unten positiv, ohne 0), die kleinste zuerst. Leere oder fast leere Streifen passen überall und zählen nicht.
inline std::vector<int> tnRollen(const std::vector<uint32_t>& alt, int b, int h, const std::vector<uint32_t>& neu, int hn, int oben) {
	std::vector<int> aus; if (b < 8 || h < 6 || hn < h || alt.size() != size_t(b) * h || neu.size() != size_t(b) * hn) return aus;
	auto reihe = [&](const std::vector<uint32_t>& v, int y) { uint64_t q = 14695981039346656037ull; for (int x = 0; x < b; x++) { q ^= v[size_t(y) * b + x] & 0xFFFFFFu; q *= 1099511628211ull; } return q; };
	std::vector<uint64_t> a(static_cast<size_t>(h)), n(static_cast<size_t>(hn));
	for (int y = 0; y < h; y++) a[size_t(y)] = reihe(alt, y);
	int wechsel = 0; for (int y = 1; y < h; y++) wechsel += a[size_t(y)] != a[size_t(y - 1)];
	if (wechsel < 5) return aus;
	for (int y = 0; y < hn; y++) n[size_t(y)] = reihe(neu, y);
	for (int y = 0; y + h <= hn; y++) if (y != oben && std::equal(a.begin(), a.end(), n.begin() + y)) aus.push_back(y - oben);
	std::sort(aus.begin(), aus.end(), [](int x, int y) { return std::abs(x) < std::abs(y); });
	return aus;
}

// Unterstreichung (Verweise im Browser): Bildzeilen ab der Grundlinie, in denen lange waagrechte Stücke stehen. weg = Abstand je Pixel zum Grund (b x h).
// Ein Stück zählt ab 0,6 Schrifthöhen (Unterlängen wie bei "ggg" sind kürzer), eine Zeile ab 55 % ihrer Breite (Browser lassen bei p und g Lücken).
inline std::vector<RECT> tnUnterstreichung(const std::vector<int>& weg, int b, int h, int abZeile, float px) {
	std::vector<RECT> aus; const int mindest = std::max(4, std::min(b * 55 / 100, int(px * 0.6f)));
	for (int y = std::max(0, abZeile); y < h; y++) {
		std::vector<RECT> zeile; int summe = 0;
		for (int x = 0; x < b;) {
			if (weg[size_t(y) * b + x] < 24) { x++; continue; }
			int e = x; while (e < b && weg[size_t(y) * b + e] >= 24) e++;
			if (e - x >= mindest) { zeile.push_back(RECT{ x, y, e, y + 1 }); summe += e - x; }
			x = e;
		}
		if (summe * 100 >= b * 55) for (const RECT& z : zeile) {
			bool dran = false;
			for (RECT& a : aus) if (a.left == z.left && a.right == z.right && a.bottom == z.top) { a.bottom = z.bottom; dran = true; break; }
			if (!dran) aus.push_back(z);
		}
	}
	return aus;
}

// Gitterlinien einer Tabelle am Rand des Laufs (LibreOffice Calc, 25.12.2026): einfarbige Zeilen oder Spalten, die außerhalb des Laufs weitergehen. Das Neuzeichnen übermalte sie.
// px: (b + 2) x (h + 2) Pixel, der Lauf mit einem Pixel Rand; g: Grund (0..255). Gesucht wird nur in den äußersten drei Zeilen/Spalten und der Zeile darunter (sie wird mit übermalt).
inline std::vector<RECT> tnGitter(const std::vector<uint32_t>& px, int b, int h, const int g[3]) {
	std::vector<RECT> aus; const int B = b + 2; if (b < 1 || h < 8 || px.size() != size_t(B) * size_t(h + 2)) return aus;
	auto weit = [](uint32_t p, int r, int gg, int bb) { return std::max({ std::abs(int((p >> 16) & 255) - r), std::abs(int((p >> 8) & 255) - gg), std::abs(int(p & 255) - bb) }); };
	auto linie = [&](int x, int y, int dx, int dy, int n) {
		const uint32_t c = px[size_t(y) * B + x]; if (weit(c, g[0], g[1], g[2]) < 24) return false;
		for (int k = 1; k < n; k++) if (weit(px[size_t(y + dy * k) * B + x + dx * k], int((c >> 16) & 255), int((c >> 8) & 255), int(c & 255)) > 10) return false;
		return true; };
	for (int y : { 0, 1, 2, h - 3, h - 2, h - 1, h }) if (linie(0, y + 1, 1, 0, b + 2)) aus.push_back(RECT{ 0, y, b, y + 1 });
	if (b >= 6) for (int x : { 0, 1, 2, b - 3, b - 2, b - 1 }) if (linie(x + 1, 0, 0, 1, h + 2)) aus.push_back(RECT{ x, 0, x + 1, h });
	return aus;
}

// Tinte aus den Pixeln, wenn das Programm keine Farbe nennt: je Farbkanal der Wert mit der vollsten Deckung. Bei ClearType erreicht oft kein einzelnes Pixel alle drei Kanäle,
// das Mittel der dunkelsten machte einzelne Ziffern violett (Calc, 25.12.2026). werte: Pixel der Schrift ohne Markierungen; tinte: bisherige Schätzung.
inline void tnTinteJeKanal(const std::vector<uint32_t>& werte, const float grund[3], float tinte[3]) {
	if (werte.size() < 12) return;
	for (int i = 0; i < 3; i++) {
		const bool dunkler = tinte[i] < grund[i]; std::vector<int> v; v.reserve(werte.size());
		for (uint32_t p : werte) v.push_back(int((p >> (16 - 8 * i)) & 255));
		const size_t k = std::min<size_t>(2, v.size() - 1);   // das drittstärkste: ein einzelner Ausreißer zählt nicht
		if (dunkler) std::nth_element(v.begin(), v.begin() + k, v.end()); else std::nth_element(v.begin(), v.begin() + k, v.end(), [](int a, int b) { return a > b; });
		const float neu = float(v[k]) / 255.0f;
		if (std::fabs(neu - tinte[i]) < 0.35f) tinte[i] = neu;
	}
	// Ohne genannte Farbe ist es fast immer Schwarz oder Weiß ("automatisch"). Bei zwei, drei Buchstaben erreicht ein Kanal die volle Deckung trotzdem nicht: „ig“ war dunkelblau
	// (0, 0, 81; Calc, 26.12.2026). Sind zwei Kanäle ganz gedeckt und der dritte zu gut 60 %, gilt er auch als gedeckt.
	for (float voll : { 0.0f, 1.0f }) {
		int ganz = 0, fast = 0;
		for (int i = 0; i < 3; i++) if (std::fabs(grund[i] - voll) > 0.85f) { const float d = std::fabs(tinte[i] - voll); ganz += d < 0.04f; fast += d < 0.38f; }
		if (ganz >= 2 && fast == 3) for (int i = 0; i < 3; i++) tinte[i] = voll;
	}
}

// Berührt ein Änderungs-Rechteck (Quell-Koordinaten) das Rechteck eines Laufs?
inline bool tnSchmutzTrifft(const RECT& lauf, const RECT& s) {
	if (s.right <= s.left || s.bottom <= s.top) return false;
	return s.left < lauf.right && s.right > lauf.left && s.top < lauf.bottom && s.bottom > lauf.top;
}

// Nur ganz am oberen oder unteren Rand (Zeilen o..u von h) geändert: Schreibmarke oder Unterlänge der Nachbarzeile. Eigener Text ändert immer mehr (29.12.2026)
inline bool tnNurRand(int o, int u, int h) { const int band = std::max(2, h / 10); return h >= 12 && ((o == 0 && u < band) || (u == h - 1 && o >= h - band)); }

// Was hat sich im Lauf (b x h Pixel) geändert? 0 = nichts, 1 = nur die blinkende Schreibmarke (dann bleibt der Lauf gültig; box = ihr Rechteck im Lauf),
// 2 = etwas anderes. Die Schreibmarke ist ein ausgefülltes, schmales (bis 64 Pixel, einstellbare Dicke), mindestens 60 % hohes Rechteck, in dem JEDES Pixel
// kippt (Windows zeichnet sie umkehrend). Ein getipptes Zeichen oder verschobener Text ändert dagegen Pixel in einer Glyphenform (nicht gefüllt) oder breiter.
inline int tnAenderung(const std::vector<uint32_t>& alt, const std::vector<uint32_t>& neu, int b, int h, RECT* box = nullptr) {
	if (b <= 0 || h <= 0 || alt.size() != neu.size() || alt.size() != size_t(b) * size_t(h)) return 2;
	int l = b, r = -1, o = h, u = -1; int64_t n = 0;
	for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (((alt[size_t(y) * b + x] ^ neu[size_t(y) * b + x]) & 0xFFFFFF) != 0) { l = std::min(l, x); r = std::max(r, x); o = std::min(o, y); u = std::max(u, y); n++; }
	if (n == 0) return 0;
	const int bw = r - l + 1, bh = u - o + 1;
	if (tnNurRand(o, u, h)) return 0;
	if (bw <= 64 && bw * 100 <= b * 60 && bh * 100 >= h * 60 && n * 100 >= int64_t(bw) * bh * 90) { if (box) *box = RECT{ l, o, r + 1, u + 1 }; return 1; }
	return 2;
}

// ---- Tippen in einer Zeile (29.12.2026). Vorher verwarf ein einziger neuer Buchstabe die glatte Fassung der GANZEN Zeile: sie sprang bei jedem Tastendruck
// zwischen glatt und Pixelbild hin und her. Jetzt bleibt links stehen, was Punkt für Punkt gleich ist, und der Text rechts davon rückt mit.
inline int tnInk(uint32_t p, const int g[3]) { return std::max({ std::abs(int((p >> 16) & 255) - g[0]), std::abs(int((p >> 8) & 255) - g[1]), std::abs(int(p & 255) - g[2]) }); }
// Nur die Schreibmarke ist gewandert: jede geänderte Spalte kippt über mindestens 60 % der Höhe am Stück, höchstens zwei schmale Gruppen. box = wo sie jetzt steht (leer: nicht im Lauf).
inline bool tnMarkeGewandert(const std::vector<uint32_t>& alt, const std::vector<uint32_t>& neu, int b, int h, const int g[3], RECT& box) {
	box = RECT{ 0, 0, 0, 0 }; int gruppen = 0, vor = -9, breit = 0;
	for (int x = 0; x < b; x++) {
		int o = h, u = -1, n = 0, fern = 0;
		for (int y = 0; y < h; y++) { const uint32_t p = neu[size_t(y) * b + x]; if (((alt[size_t(y) * b + x] ^ p) & 0xFFFFFF) != 0) { o = std::min(o, y); u = y; n++; fern += tnInk(p, g) >= 100; } }
		if (!n || tnNurRand(o, u, h)) continue;
		if ((u - o + 1) * 100 < h * 60 || n * 100 < (u - o + 1) * 90) return false;
		if (x != vor + 1) { if (++gruppen > 2) return false; breit = 0; }
		vor = x; if (++breit > 64) return false;
		if (fern * 100 >= n * 70) box = box.right > box.left ? RECT{ box.left, std::min<LONG>(box.top, o), x + 1, std::max<LONG>(box.bottom, u + 1) } : RECT{ x, o, x + 1, u + 1 };
	}
	return gruppen > 0 && box.right - box.left <= 64;
}
// alt: Lauf (b x h) beim Lesen, neu: jetzt, bn >= b Spalten breit. links: Spalten 0..links sind unverändert. ab..bis: Spalten des alten Bildes, die jetzt um dx verschoben dastehen.
struct TnTeilung { int links = 0, ab = -1, bis = 0; float dx = 0; };
inline TnTeilung tnTeilen(const std::vector<uint32_t>& alt, const std::vector<uint32_t>& neu, int b, int bn, int h, const int g[3]) {
	TnTeilung t; if (b < 4 || h < 6 || bn < b || alt.size() != size_t(b) * h || neu.size() != size_t(bn) * h) return t;
	int l = b, r = -1;
	for (int x = 0; x < b; x++) { int o = h, u = -1; for (int y = 0; y < h; y++) if (((alt[size_t(y) * b + x] ^ neu[size_t(y) * bn + x]) & 0xFFFFFF) != 0) { o = std::min(o, y); u = y; } if (u >= 0 && !tnNurRand(o, u, h)) { l = std::min(l, x); r = x; } }
	if (r < 0) { t.links = b; return t; }
	auto leer = [&](int x) { for (int y = 0; y < h; y++) if (tnInk(alt[size_t(y) * b + x], g) >= 24) return false; return true; };
	auto voll = [&](const std::vector<uint32_t>& v, int w, int x) { int n = 0; for (int y = 0; y < h; y++) n += tnInk(v[size_t(y) * w + x], g) >= 100; return n * 100 >= h * 85; };
	int c = l; while (c > 0 && !leer(c - 1)) c--;   // nur an einer Lücke zwischen zwei Buchstaben trennen
	t.links = c >= 3 ? c : 0;
	const int mind = std::max(4, h / 3);
	{ int x = r + 1; while (x < b && !leer(x)) x++; if (b - x >= mind) { t.ab = x; t.bis = b; return t; } }   // rechts der Änderung steht alles, wo es war
	int x0 = l; bool marke = false; for (int n = 0; n < 64 && x0 < b && voll(alt, b, x0); n++) { x0++; marke = true; }
	if (!marke) x0 = c;   // der neue Buchstabe beginnt vielleicht genau wie der alte: ab der Lücke davor vergleichen
	if (b - x0 < mind) return t;
	// waagrecht leicht geglättet: dieselben Buchstaben stehen nach dem Verschieben oft um einen Bruchteil eines Pixels anders im Raster
	auto glatt = [&](const std::vector<uint32_t>& v, int w) { std::vector<float> k(v.size()); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { auto p = [&](int xx) { return float(tnInk(v[size_t(y) * w + std::clamp(xx, 0, w - 1)], g)); }; k[size_t(y) * w + x] = 0.25f * p(x - 1) + 0.5f * p(x) + 0.25f * p(x + 1); } return k; };
	const std::vector<float> A = glatt(alt, b), N = glatt(neu, bn);
	std::vector<float> pa(size_t(b), 0.0f), pn(size_t(bn), 0.0f);
	for (int y = 0; y < h; y++) { for (int x = 0; x < b; x++) pa[size_t(x)] += A[size_t(y) * b + x]; for (int x = 0; x < bn; x++) pn[size_t(x)] += N[size_t(y) * bn + x]; }
	auto kosten = [&](float d) {   // Unterschied der Spaltensummen, bezogen auf die Tinte; der neue Text muss mindestens zur Hälfte im gelesenen Bild liegen
		double e = 0, s = 0, alle = 0;
		for (int x = x0; x < b; x++) { alle += pa[size_t(x)]; const float q = float(x) + d; const int i = int(std::floor(q)); if (i < t.links || i + 1 >= bn) continue; const float f = q - float(i); e += std::fabs(pa[size_t(x)] - (pn[size_t(i)] * (1 - f) + pn[size_t(i) + 1] * f)); s += pa[size_t(x)]; }
		return s > 0 && s * 2 >= alle ? e / s : 1e9;
	};
	const int weit = 4 * h; double best = 1e9; float dx = 0;
	for (int d = 1; d <= weit; d++) for (int v : { d, -d }) { const double k = kosten(float(v)); if (k < best * 0.98) { best = k; dx = float(v); } }
	if (best > 0.5) return t;
	{ const float m = dx; for (float f : { -0.75f, -0.5f, -0.25f, 0.25f, 0.5f, 0.75f }) { const double k = kosten(m + f); if (k < best * 0.98) { best = k; dx = m + f; } } }
	if (dx < 0) { x0 = std::max(x0, int(std::lround(float(t.links) - dx))); while (x0 < b && x0 > 0 && !leer(x0) && !leer(x0 - 1)) x0++; if (b - x0 < mind) return t; }   // gelöscht: das Weggefallene steht im alten Bild noch dazwischen
	int bis = x0;   // stückweise genau vergleichen: beim ersten Stück, das nicht passt (Umbruch, andere Änderung), ist Schluss
	while (bis < b) {
		const int e1 = std::min(b, bis + h); double e = 0, s = 0; bool drin = true;
		for (int x = bis; x < e1 && drin; x++) { const float q = float(x) + dx; const int i = int(std::floor(q)); if (i < 0 || i + 1 >= bn) { drin = false; break; } const float f = q - float(i);
			for (int y = 0; y < h; y++) { const float a = A[size_t(y) * b + x], n = N[size_t(y) * bn + i] * (1 - f) + N[size_t(y) * bn + i + 1] * f; e += std::fabs(a - n); s += a; } }
		if (!drin || e > 0.42 * s + 1.5 * h * (e1 - bis)) break;
		bis = e1;
	}
	if (bis < b) while (bis > x0 && !leer(bis)) bis--;
	while (x0 < bis && std::lround(float(x0) + dx) >= 0 && voll(neu, bn, int(std::lround(float(x0) + dx))) && !voll(alt, b, x0)) x0++;   // die Schreibmarke steht jetzt genau davor
	if (bis - x0 >= mind && (bis - x0) * 2 >= b - x0) { t.ab = x0; t.bis = bis; t.dx = dx; }
	return t;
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
// Unterlängen der Zeile darüber (g, j, p), die oben in das Rechteck dieses Laufs ragen (Editor mit Consolas, 28.12.2026): so viele Bildzeilen ab oben, höchstens 3, enthalten
// Tinte, wo der eigene Text (probe) keine hat. Die Fläche des Laufs beginnt erst darunter, sonst schneidet sie dem g den Bauch ab. Steht dort auch eigene Tinte (enge Zeile): 0.
inline int tnFremdOben(const std::vector<int>& ab, const std::vector<uint8_t>& probe, int b, int h, int dmax) {
	int aus = 0;
	for (int y = 0; y < std::min(3, h / 4); y++) {
		int fremd = 0, eigen = 0;
		for (int x = 0; x < b; x++) {
			for (int k = y; k <= std::min(h - 1, y + 1); k++) eigen += probe[size_t(k) * b + x] > 40;
			fremd += ab[size_t(y) * b + x] * 4 > dmax;
		}
		if (fremd == 0 || eigen > 0) break;
		aus = y + 1;
	}
	return aus;
}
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

inline float tnKlemme(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
inline float tnLum(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

// Was steht im Lauf AUSSER dem Text? (25.12.2026, Word: durchgestrichen, teilweise unterstrichen, Marker, Leerzeichen-Punkte - alles wurde übermalt.)
// weg = Abstand je Pixel zum Grund, probe = Deckung des neu gezeichneten Texts (0..255) in Originalgröße, ohne = schon erklärte Pixel (Welle, Unterstreichung).
struct TnRest {
	std::vector<RECT> striche;                       // lange waagrechte Linien, je Bildzeile ein Stück: werden über den Text gelegt
	struct Punkt { float x, y, r; };
	std::vector<Punkt> punkte;                       // Formatierungszeichen: der Punkt, mit dem Word ein Leerzeichen zeigt
	RECT schreibmarke{ 0, 0, 0, 0 };
	bool fremd = false, fehlt = false;               // etwas Unbekanntes steht da / vom Text ist etwas nicht zu sehen: nicht neu zeichnen
};
// Schreibmarke im Bild (umkehrender Balken): Spalten, in denen Bild und Text fast überall verschieden sind.
inline RECT tnSchreibmarke(const std::vector<int>& weg, const std::vector<uint8_t>& probe, int b, int h) {
	auto voll = [&](int x) { int n = 0; for (int y = 0; y < h; y++) n += (weg[size_t(y) * b + x] >= 100) != (probe[size_t(y) * b + x] > 128); return n * 100 >= h * 78; };
	for (int x = 0; x < b;) {
		if (!voll(x)) { x++; continue; }
		int e = x + 1; for (int k = e; k < b && k - e <= 2; k++) if (voll(k)) e = k + 1;   // bis zwei Spalten unklar: geglättete Kante eines senkrechten Strichs unter der Marke
		if (e - x <= 64 && (e - x) * 100 <= b * 60) return RECT{ x, 0, e, h };
		x = e;
	}
	return RECT{ 0, 0, 0, 0 };
}
inline TnRest tnRest(const std::vector<int>& weg, const std::vector<uint8_t>& probe, const std::vector<uint8_t>& ohne, int b, int h, float px, int dmax) {
	TnRest aus; const size_t N = size_t(b) * size_t(h);
	if (b <= 0 || h <= 0 || weg.size() != N || probe.size() != N || ohne.size() != N || dmax <= 0) return aus;
	aus.schreibmarke = tnSchreibmarke(weg, probe, b, h);
	const RECT& sm = aus.schreibmarke;
	std::vector<uint8_t> bild(N, 0), weit(N, 0), text(N, 0);
	for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) {
		const size_t i = size_t(y) * b + x; if (sm.right > sm.left && x >= sm.left - 1 && x <= sm.right) continue;
		bild[i] = weg[i] >= 28 && !ohne[i]; text[i] = probe[i] > 60;
	}
	auto breiter = [&](const std::vector<uint8_t>& v, int dx, int dy) {
		std::vector<uint8_t> a(N, 0), c(N, 0);
		for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (v[size_t(y) * b + x]) for (int k = std::max(0, x - dx); k <= std::min(b - 1, x + dx); k++) a[size_t(y) * b + k] = 1;
		for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (a[size_t(y) * b + x]) for (int k = std::max(0, y - dy); k <= std::min(h - 1, y + dy); k++) c[size_t(k) * b + x] = 1;
		return c; };
	// Linien: lange lückenlose Stücke, die der Text dort nicht hat
	const int lang = std::max(8, int(px * 0.9f)), ab = std::max(3, int(px * 0.2f) + 1);
	for (int y = 0; y < h; y++) for (int x = 0; x < b;) {
		if (!bild[size_t(y) * b + x] || weg[size_t(y) * b + x] < 40) { x++; continue; }
		int e = x, imText = 0, nahe = 0, freiMin = 1 << 20, freiMax = 0, frei = 0, stark = 0;
		while (e < b && bild[size_t(y) * b + e] && weg[size_t(y) * b + e] >= 40) {
			const size_t i = size_t(y) * b + e; stark = std::max(stark, weg[i]); bool leer = true; for (int k : { y - ab, y + ab }) leer = leer && (k < 0 || k >= h || weg[size_t(k) * b + e] * 2 < weg[i]);   // darüber und darunter Grund: ein senkrechter Strich ist keine Linie
			for (int k = std::max(0, y - 2); k <= std::min(h - 1, y + 2); k++) leer = leer && probe[size_t(k) * b + e] <= 8;
			if (leer) { frei++; freiMin = std::min(freiMin, weg[i]); freiMax = std::max(freiMax, weg[i]); }
			imText += text[i]; nahe += text[i] || (y > 0 && text[i - b]) || (y + 1 < h && text[i + b]); e++; }
		// nahe: Der Text darf eine Zeile höher oder tiefer liegen als im Bild. Bei "gt" berühren sich die Querstriche und sahen dann wie eine Linie aus (Editor, 150 %).
		// frei: Zwischen den Buchstaben hat eine Linie überall dieselbe Farbe. Farbsäume eng stehender Buchstaben ("nen" in einem Kontrollfeld) sind verschieden stark oder viel schwächer als die Schrift, und ein Querstrich zwei Zeilen neben dem gerechneten ist kein freies Stück (26.12.2026).
		if (e - x >= lang && imText * 100 < (e - x) * 70 && nahe * 100 < (e - x) * 85 && frei >= 2 && frei * 100 >= (e - x) * 15 && freiMin * 100 >= freiMax * 65 && freiMin * 100 >= stark * 45) aus.striche.push_back(RECT{ x, y, e, y + 1 });
		x = e;
	}
	{ // zu viele Zeilen übereinander: eine Fläche (Marker, Schattierung), keine Linie
		int dicht = 0; for (int x = 0; x < b; x += std::max(1, lang / 3)) { int n = 0; for (const RECT& s : aus.striche) n += x >= s.left && x < s.right; dicht = std::max(dicht, n); }
		if (dicht > std::max(4, int(px * 0.3f))) { aus.fremd = true; return aus; }
	}
	for (const RECT& s : aus.striche) for (int y = std::max<int>(0, s.top - 1); y <= std::min<int>(h - 1, s.top + 1); y++) for (int x = std::max<int>(0, s.left - 1); x < std::min<int>(b, s.right + 1); x++) weit[size_t(y) * b + x] = 1;
	// zusammenhängende Stücke einer Maske
	struct Stueck { int l, o, r, u, n; double s, sx, sy; std::vector<int> wo; };
	auto stuecke = [&](const std::vector<uint8_t>& v) {
		std::vector<Stueck> liste; std::vector<uint8_t> da(N, 0); std::vector<int> stapel;
		for (size_t i0 = 0; i0 < N; i0++) {
			if (!v[i0] || da[i0]) continue;
			Stueck k{ b, h, -1, -1, 0, 0, 0, 0, {} }; stapel.assign(1, int(i0)); da[i0] = 1;
			while (!stapel.empty()) {
				const int i = stapel.back(); stapel.pop_back(); const int x = i % b, y = i / b; const double w = std::min(1.0, double(weg[size_t(i)]) / dmax);
				k.l = std::min(k.l, x); k.r = std::max(k.r, x + 1); k.o = std::min(k.o, y); k.u = std::max(k.u, y + 1); k.n++; k.s += w; k.sx += w * (x + 0.5); k.sy += w * (y + 0.5); k.wo.push_back(i);
				for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= b || yy >= h) continue; const size_t j = size_t(yy) * b + xx; if (v[j] && !da[j]) { da[j] = 1; stapel.push_back(int(j)); } }
			}
			liste.push_back(std::move(k));
		}
		return liste; };
	// Punkte in den Leerzeichen: kleine runde Flecken in Spalten, in denen der Text nichts hat
	std::vector<uint8_t> spalte(size_t(b), 0); for (int y = 0; y < h; y++) for (int x = 0; x < b; x++) if (text[size_t(y) * b + x]) spalte[size_t(x)] = 1;
	for (const Stueck& k : stuecke(bild)) {
		const int bw = k.r - k.l, bh = k.u - k.o; if (k.s <= 0 || std::max(bw, bh) > std::max(3, int(px * 0.35f)) || k.o * 100 < h * 25 || k.u * 100 > h * 88) continue;
		const int mx = int(k.sx / k.s); bool links = false, rechts = false;
		if (mx < 0 || mx >= b || spalte[size_t(mx)] || k.s < 0.4 * bw * bh || std::abs(bw - bh) > 2) continue;
		for (int x = 0; x < mx; x++) links = links || spalte[size_t(x)]; for (int x = mx; x < b; x++) rechts = rechts || spalte[size_t(x)];
		if (!links || !rechts) continue;
		aus.punkte.push_back({ float(k.sx / k.s), float(k.sy / k.s), float(std::sqrt(k.s / 3.14159265)) });
		for (int i : k.wo) weit[size_t(i)] = 1;
	}
	auto auffaellig = [&](const std::vector<uint8_t>& v) { for (const Stueck& k : stuecke(v)) if ((k.n >= std::max(8, int(px * px * 0.04f)) && std::max(k.r - k.l, k.u - k.o) >= int(px * 0.3f)) || k.n >= int(px * px * 0.25f)) return true; return false; };
	const auto nahText = breiter(text, 3, 2); std::vector<uint8_t> v(N);
	for (size_t i = 0; i < N; i++) v[i] = bild[i] && !nahText[i] && !weit[i];
	aus.fremd = auffaellig(v);
	for (size_t i = 0; i < N; i++) v[i] = weg[i] >= 28;
	const auto nahBild = breiter(v, 3, 2);
	for (size_t i = 0; i < N; i++) v[i] = text[i] && probe[i] > 128 && !nahBild[i];
	aus.fehlt = auffaellig(v);
	return aus;
}

// Markierungen im Lauf, die das Neuzeichnen sonst übermalen würde (rote Rechtschreib-Welle, blaue Grammatik-Linie): Pixel weit weg von der Linie Grund-Tinte
// (also weder Grund noch Schrift noch Kantenmischung), die ein BREITES, FLACHES Band im unteren Teil des Laufs bilden. ClearType-Farbsäume an den Buchstaben
// liegen über die ganze Schrifthöhe verteilt und fallen damit heraus. px: b x h Pixel (0xAARRGGBB), g/t: Grund und Tinte (0..1).
// Rückgabe: Deckung je Pixel (0..255), leer = keine Markierung.
// farbe (falls gewünscht): je Pixel die reine Farbe der Linie. Word zeichnet die Welle geglättet; mit den Mischfarben und nur den kräftigen Pixeln wurde sie zu losen Punkten (25.12.2026).
inline std::vector<uint8_t> tnMarkenMaske(const std::vector<uint32_t>& px, int b, int h, const float g[3], const float t[3], float schriftPx, std::vector<uint32_t>* farbe = nullptr) {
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
	struct Bin { int n = 0; long r = 0, gg = 0, bb = 0; std::map<int, int> zeilen; bool flach = false; };
	std::map<int, Bin> bins;
	for (int y = unten0; y < h; y++) for (int x = 0; x < b; x++) {
		const uint32_t p = px[size_t(y) * b + x]; if (ab[size_t(y) * b + x] < 70.0f) continue;
		Bin& bn = bins[int(((p >> 20) & 15) << 8 | ((p >> 12) & 15) << 4 | ((p >> 4) & 15))]; bn.n++; bn.r += (p >> 16) & 255; bn.gg += (p >> 8) & 255; bn.bb += p & 255; bn.zeilen[y]++;
	}
	const int minLaenge = std::max(6, int(0.3f * schriftPx));
	std::vector<Bin> kand; for (auto& kv : bins) kand.push_back(kv.second);
	std::sort(kand.begin(), kand.end(), [](const Bin& x, const Bin& y) { return x.n > y.n; });
	// Eine dünne helle Welle hat weniger Pixel als die Farbsäume von ClearType und ging unter (Calc, 26.12.2026). Sie steht aber in höchstens vier Zeilen,
	// Farbsäume in der ganzen Schrifthöhe: solche flachen Farben kommen zu den drei häufigsten dazu.
	for (Bin& k : kand) for (auto& z : k.zeilen) { int n = 0; for (int d = 0; d < 4; d++) { const auto f = k.zeilen.find(z.first + d); if (f != k.zeilen.end()) n += f->second; } k.flach = k.flach || n * 100 >= k.n * 85; }
	{ std::vector<Bin> wahl(kand.begin(), kand.begin() + std::min<size_t>(3, kand.size())); int dazu = 0;
	  for (size_t i = 3; i < kand.size() && dazu < 3; i++) if (kand[i].flach && kand[i].n >= minLaenge) { wahl.push_back(kand[i]); dazu++; }
	  kand.swap(wahl); }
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
			// 25.12.2026 (LibreOffice): Eine hohe Welle (5 Zeilen) hat keine dichte Zeile und wurde übermalt. Sie zählt auch, wenn sie lang ist, fast jede Spalte berührt und
			// ohne Sprünge weiterläuft - ClearType-Säume springen von Buchstabe zu Buchstabe.
			bool welle = false;
			if (len >= int(1.5f * schriftPx)) {
				int belegt = 0, paare = 0, glatt = 0; float vor = -1.0f;
				for (int kk = x0; kk < x1; kk++) {
					int n = 0, sy = 0; for (int y = unten0; y < h; y++) if (m(kk, y)) { n++; sy += y; }
					if (n == 0) { vor = -1.0f; continue; }
					const float mitte = float(sy) / n; belegt++;
					if (vor >= 0) { paare++; glatt += std::fabs(mitte - vor) <= 1.25f ? 1 : 0; }
					vor = mitte;
				}
				welle = belegt * 10 >= len * 8 && glatt * 10 >= paare * 9;
			}
			if (k.flach && !welle && len >= int(1.5f * schriftPx) && dichteste * 10 >= len * 4) { int belegt = 0; for (int kk = x0; kk < x1; kk++) belegt += spalte[size_t(kk)]; welle = belegt * 10 >= len * 8; }
			if (bandO < 0 || (dichteste * 2 < len && !welle)) continue;   // eine Linie ist dicht: in ihrer dichtesten Zeile mindestens die Hälfte der Spalten (Säume an Buchstaben: ein Drittel)
			if (bandU - bandO + 1 > std::max(4, int(h * 0.3f))) continue;   // zu hoch für eine Linie: Schrift (Farbsäume)
			for (int y = bandO; y <= bandU; y++) for (int kk = x0; kk < x1; kk++) imBand += m(kk, y);
			for (int y = 0; y < unten0; y++) for (int kk = x0; kk < x1; kk++) oben += m(kk, y);
			if (oben * 2 > imBand) continue;   // dieselbe Farbe oben genauso häufig: Schrift (Säume), keine Linie
			if (imBand < len) continue;        // im Mittel mindestens ein Pixel je Spalte
			if (aus.empty()) aus.assign(px.size(), 0);
			// Unterlängen (p, g) teilen eine hohe Welle in Stücke, die allein zu kurz wären: vom erkannten Stück aus über kleine Lücken weitergehen
			int m0 = x0, m1 = x1;
			if (welle) {
				const int sprungMax = std::max(4, int(0.35f * schriftPx));
				auto imStreifen = [&](int kk) { for (int y = std::max(0, bandO - 1); y <= std::min(h - 1, bandU + 1); y++) if (m(kk, y)) return true; return false; };
				for (int kk = x1, l = 0; kk < b && l <= sprungMax; kk++) { if (imStreifen(kk)) { m1 = kk + 1; l = 0; } else l++; }
				for (int kk = x0 - 1, l = 0; kk >= 0 && l <= sprungMax; kk--) { if (imStreifen(kk)) { m0 = kk; l = 0; } else l++; }
			}
			// Ist die Linie einmal sicher, gehören auch die übrigen Stücke derselben Farbe auf derselben Höhe dazu (nächstes Wort, Rest nach einer Unterlänge); Farbsäume sind nur ein, zwei Spalten breit.
			for (int kk = 0; kk < b;) {
				auto da = [&](int k2) { for (int y = std::max(0, bandO - 1); y <= std::min(h - 1, bandU + 1); y++) if (m(k2, y)) return true; return false; };
				if (!da(kk)) { kk++; continue; }
				int e = kk + 1; for (int k2 = e; k2 < b && k2 - e <= 2; k2++) if (da(k2)) e = k2 + 1;
				if (e - kk >= std::max(6, minLaenge / 2)) { m0 = std::min(m0, kk); m1 = std::max(m1, e); }
				kk = e;
			}
			const int y0 = std::max(0, bandO - 1), y1 = std::min(h - 1, bandU + 1);
			for (int y = y0; y <= y1; y++) for (int kk = m0; kk < m1; kk++) {
				if (!m(kk, y)) continue;
				const float a = (ab[size_t(y) * b + kk] - 35.0f) / 45.0f;
				aus[size_t(y) * b + kk] = std::max(aus[size_t(y) * b + kk], uint8_t(255.0f * (a < 0 ? 0 : a > 1 ? 1 : a)));
			}
			if (farbe) {
				if (farbe->empty()) { *farbe = px; for (uint32_t& p : *farbe) p &= 0xFFFFFFu; }
				auto nahe = [&](int kk, int y) { for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { const int xx = kk + dx, yy = y + dy; if (xx >= 0 && xx < b && yy >= unten0 && yy < h && m(xx, yy)) return true; } return false; };
				// Reine Linienfarbe: die kräftigsten Pixel in RICHTUNG der gefundenen Farbe. Die häufigste Farbe ist oft schon eine Mischung mit dem Grund; die vollen Pixel an den Spitzen der Welle fehlten dann.
				const float R[3] = { kr - G[0], kg - G[1], kb - G[2] }; const float rl = std::sqrt(R[0] * R[0] + R[1] * R[1] + R[2] * R[2]);
				const int f0 = std::max(unten0, y0 - 1), f1 = std::min(h - 1, y1 + 1);
				auto weitIn = [&](int kk, int y) {   // Abstand vom Grund entlang der Linienfarbe, -1 = andere Farbe
					const uint32_t p = px[size_t(y) * b + kk]; const float P[3] = { float((p >> 16) & 255) - G[0], float((p >> 8) & 255) - G[1], float(p & 255) - G[2] };
					const float w = (P[0] * R[0] + P[1] * R[1] + P[2] * R[2]) / rl; float rest = 0; for (int i = 0; i < 3; i++) rest += (P[i] - w * R[i] / rl) * (P[i] - w * R[i] / rl);
					return w > 0 && rest <= 45.0f * 45.0f ? w : -1.0f;
				};
				float wMax = 0; for (int y = f0; y <= f1 && rl > 1; y++) for (int kk = m0; kk < m1; kk++) if (nahe(kk, y)) wMax = std::max(wMax, weitIn(kk, y));
				float K[3] = { 0, 0, 0 }; int n = 0;
				for (int y = f0; y <= f1 && wMax > 1; y++) for (int kk = m0; kk < m1; kk++) if (nahe(kk, y) && weitIn(kk, y) >= wMax * 0.9f) { const uint32_t p = px[size_t(y) * b + kk]; K[0] += float((p >> 16) & 255); K[1] += float((p >> 8) & 255); K[2] += float(p & 255); n++; }
				if (n > 0) {
					for (float& v : K) v /= float(n);
					const float V[3] = { K[0] - G[0], K[1] - G[1], K[2] - G[2] }; const float vv = V[0] * V[0] + V[1] * V[1] + V[2] * V[2];
					const uint32_t rein = uint32_t(std::lround(K[0])) << 16 | uint32_t(std::lround(K[1])) << 8 | uint32_t(std::lround(K[2]));
					for (int y = f0; y <= f1 && vv > 1; y++) for (int kk = m0; kk < m1; kk++) {
						if (!nahe(kk, y)) continue;
						const uint32_t p = px[size_t(y) * b + kk]; const float P[3] = { float((p >> 16) & 255) - G[0], float((p >> 8) & 255) - G[1], float(p & 255) - G[2] };
						const float a = tnKlemme((P[0] * V[0] + P[1] * V[1] + P[2] * V[2]) / vv);
						float rest = 0; for (int i = 0; i < 3; i++) rest += (P[i] - a * V[i]) * (P[i] - a * V[i]);
						if (rest > 45.0f * 45.0f || a < 0.04f) continue;   // Schrift unter der Linie: bleibt wie oben
						aus[size_t(y) * b + kk] = uint8_t(std::lround(255.0f * a)); (*farbe)[size_t(y) * b + kk] = rein;
					}
				}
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
	else if (f.filter == 5) { double r = c[0], g = c[1], b = c[2]; helligkeitInvertiert(r, g, b); o[0] = float(r); o[1] = float(g); o[2] = float(b); }   // fehlte bis 0.9.4: weißer Kasten um neu gezeichnete Schrift
	else if (f.filter == 6) { for (int i = 0; i < 3; i++) o[i] = f.zweiSchrift[i] + (f.zweiGrund[i] - f.zweiSchrift[i]) * tnSat(l); }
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
	~TextNeu() { geraetWeg(); if (mFertig) CloseHandle(mFertig); }

	// Der Bildschirm hat sich geändert (neues Bild): Änderungs-Rechtecke in Quell-Koordinaten (Bildschirm-relativ). n = 0 und alles = true: ganzer Bildschirm.
	void schmutz(const RECT* r, int n, bool alles, int breite, int hoehe) {
		const uint64_t gen = ++gTnBildGen;
		Verlauf v; v.gen = gen;
		if (alles) v.r.push_back(RECT{ 0, 0, breite, hoehe });
		else for (int i = 0; i < n; i++) v.r.push_back(r[i]);
		// Berührte Läufe: nicht gleich veraltet, sondern beim nächsten Zeichnen mit der Referenz vergleichen (Schreibmarke, gleiches Neuzeichnen der Anwendung = unverändert).
		for (auto& l : mLaeufe) if (l.bereit && !l.veraltet && (!l.abgelehnt || l.formAbgelehnt) && gen > mStand) for (const RECT& s : v.r) if (tnSchmutzTrifft(l.flaeche(), s)) { l.pruefen = true; break; }
		mVerlauf.push_back(std::move(v));
		while (mVerlauf.size() > TN_VERLAUF_MAX) { mVerlaufAlt = mVerlauf.front().gen; mVerlauf.pop_front(); }
	}

	// Gerät oder Fabrik werden abgebaut (Bildschirmwechsel, Stopp): alles Gebundene weg. Die Läufe werden beim nächsten Durchgang
	// neu aufgenommen; da die Änderungs-Rechtecke des alten Bildschirms nichts mehr bedeuten, gilt alles Ältere als veraltet.
	void geraetWeg() {
		for (auto& e : mCache) if (e.second.layout) e.second.layout->Release();
		mCache.clear(); officeFreigeben();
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
			for (const Lauf& l : mLaeufe) { if (l.abgelehnt) abgelehnt++; else if (l.veraltet || (l.teil && !l.behalten)) veraltet++; else if (l.bereit) bereit++; }
			gTnInfoGesetzt = int(mLaeufe.size()); gTnInfoBereit = bereit; gTnInfoVeraltet = veraltet; gTnInfoAbgelehnt = abgelehnt;
		}
		uint64_t h = 14695981039346656037ull;
		auto misch = [&](uint64_t v) { h ^= v; h *= 1099511628211ull; };
		for (const Lauf& l : mLaeufe) {
			if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || l.teil || !l.bereit) continue;   // nur an der Form (Schriftart, Breite, Buchstabenform) gescheitert: für das Wissen genügen Rechteck und Farben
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

	// Der Text eines Laufs mit dem gesetzten Pinsel (Transformation: Quell-Pixel). "Fette Schrift": derselbe Text noch achtmal ringsum versetzt - jeder Strich
	// wächst nach allen Seiten gleich, Zeichenabstände und Zeilenbreite bleiben. Schon fetter Text wächst nur halb, sonst laufen die Innenräume zu.
	template <class L> void textMalen(const TnKontext& c, const L& l, float sx) {
		c.d2d->DrawTextLayout(D2D1::Point2F(0, 0), l.layout, c.pinsel, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
		if (!gTnFett.load()) return;
		const float w = l.d.px * TN_FETT * (l.d.gewicht >= 600 ? 0.5f : 1.0f), s = w * 0.7071f;
		const float weg[8][2] = { { w, 0 }, { -w, 0 }, { 0, w }, { 0, -w }, { s, s }, { s, -s }, { -s, s }, { -s, -s } };
		for (const auto& v : weg) c.d2d->DrawTextLayout(D2D1::Point2F(v[0] / sx, v[1]), l.layout, c.pinsel, D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
	}

	// Zeichnet alle sichtbaren, frischen Läufe. Rückgabe: Anzahl gezeichneter Läufe. Der Aufrufer stellt danach den Direct3D-Zustand wieder her.
	int zeichnen(const TnKontext& c, float ox, float oy, float z, const TnFilterWerte& f, const std::vector<RECT>& ausnahmen) {
		if (!gTnAn.load() || z < TN_MIN_ZOOM || gTnAnzahl.load() <= 0 || !c.d2d || !c.pinsel || !c.dw || !c.kopie) return 0;
		LARGE_INTEGER q0, q1, fr; QueryPerformanceFrequency(&fr); QueryPerformanceCounter(&q0);
		aufnehmen(c);
		pruefeVeraenderte(c);
		struct Z { const Lauf* l; int a, b, cc, d; float ox; };    // Ausgabe-Rechteck (links, oben, rechts, unten), Ursprung (bei mitgerücktem Text verschoben)
		std::vector<Z> zl;
		for (const Lauf& l : mLaeufe) for (int stueck = 0; stueck < (l.teil ? 2 : 1); stueck++) {
			if (l.abgelehnt || l.veraltet || !l.bereit) continue;
			if (l.teil && (stueck == 0 ? l.t.links <= 0 : (l.t.ab < 0 || (l.t.dx != 0 && GetTickCount64() - l.teilSeit > 2000)))) continue;   // Mitgerücktes ist nur ähnlich, nicht gleich: nach 2 s ohne neues Lesen wieder das Pixelbild
			const float ql = float(l.quell.left) + (l.teil && stueck == 1 ? float(l.t.ab) + l.t.dx : 0.0f), qr = !l.teil ? float(l.quell.right) : float(l.quell.left) + (stueck == 0 ? float(l.t.links) : float(l.t.bis) + l.t.dx);
			const int a = int(std::floor((ql - ox) * z + 0.5f)), b = int(std::floor((l.quell.top - oy) * z + 0.5f));
			const int cc = int(std::floor((qr - ox) * z + 0.5f)), d = int(std::floor((l.quell.bottom + 1 - oy) * z + 0.5f));   // 1 Quellpixel nach unten dazu: Unterlängen (g, p, y) reichen oft knapp aus dem Zeilenrechteck; der Rand ist als einfarbig geprüft
			if (cc <= 0 || d <= 0 || a >= c.ausB || b >= c.ausH || cc <= a || d <= b) continue;   // nicht in der Ansicht
			bool inAusnahme = false;
			for (const RECT& e : ausnahmen) if (l.quell.left < e.right && l.quell.right > e.left && l.quell.top < e.bottom && l.quell.bottom > e.top) { inAusnahme = true; break; }
			if (inAusnahme) continue;
			zl.push_back({ &l, a, b, cc, d, l.teil && stueck == 1 ? ox - l.t.dx : ox });
		}
		int gezeichnet = 0;
		if (!zl.empty()) {
			c.kontext->OMSetRenderTargets(0, nullptr, nullptr);   // Direct2D braucht das Ziel für sich
			c.d2d->BeginDraw();
			c.d2d->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);   // nie ClearType im vergrößerten Bild
			if (!mSchriftArt || mSchriftArtDw != c.dw) {   // auch senkrecht glätten: die Voreinstellung lässt waagrechte Kanten kleiner Schrift treppig (24.12.2026)
				if (mSchriftArt) { mSchriftArt->Release(); mSchriftArt = nullptr; }
				// Ohne den Zusatzkontrast, den Windows grauer Schrift ab Werk gibt (1,0): er macht die Buchstaben fetter als das Original (Formtreue bei 4-fach 0,841 statt 0,865)
				IDWriteFactory2* f2 = nullptr; IDWriteRenderingParams2* art = nullptr;
				if (SUCCEEDED(c.dw->QueryInterface(__uuidof(IDWriteFactory2), reinterpret_cast<void**>(&f2)))) {
					if (SUCCEEDED(f2->CreateCustomRenderingParams(1.8f, 0.5f, 0.0f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_GRID_FIT_MODE_DEFAULT, &art))) mSchriftArt = art;
					f2->Release();
				}
				if (!mSchriftArt && FAILED(c.dw->CreateCustomRenderingParams(1.8f, 0.5f, 0.0f, DWRITE_PIXEL_GEOMETRY_FLAT, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, &mSchriftArt))) mSchriftArt = nullptr;
				mSchriftArtDw = c.dw;
			}
			c.d2d->SetTextRenderingParams(mSchriftArt);
			// Erst alle Flächen, dann alle Texte: sonst malt die Fläche der nächsten Zeile über die Unterlängen dieser Zeile (28.12.2026)
			for (const Z& e : zl) {
				const Lauf& l = *e.l; float g[3], og[3]; for (int i = 0; i < 3; i++) g[i] = l.grund[i];
				tnFilter(g, f, tnLum(g), og, g);
				c.pinsel->SetColor(D2D1::ColorF(og[0], og[1], og[2], 1.0f));
				const float oben = l.obenFrei > 0 ? std::floor((float(l.quell.top + l.obenFrei) - oy) * z + 0.5f) : float(e.b);
				c.d2d->FillRectangle(D2D1::RectF(float(e.a), oben, float(e.cc), float(e.d)), c.pinsel);
			}
			for (const Z& e : zl) {
				const Lauf& l = *e.l; const float ox = e.ox;
				float g[3], t[3], og[3], ot[3];
				for (int i = 0; i < 3; i++) { g[i] = l.grund[i]; t[i] = l.tinte[i]; }
				const float umg = tnLum(g);
				tnFilter(g, f, umg, og, g); tnFilter(t, f, umg, ot, g);
				c.d2d->PushAxisAlignedClip(D2D1::RectF(float(e.a), float(e.b), float(e.cc), float(e.d) + l.d.px * 0.2f * z), D2D1_ANTIALIAS_MODE_ALIASED);   // Unterlängen dürfen unten hinausragen
				// Text: Layout in Quell-Pixeln, mit dem Zoom skaliert; waagrecht so, dass er genau in die Laufbreite passt. Grundlinie auf die von NVDA.
				const float sx = l.d.b / l.layoutB;
				const float obenQuell = l.d.grundlinie > 0 ? float(l.d.grundlinie - c.bildschirm.top) - l.grundlinie1x
				                                          : float(l.quell.top) + (float(l.quell.bottom - l.quell.top) - l.zeileH) * 0.5f;
				const float lx = (float(l.quell.left) + l.versatzX - ox) * z, ly = (obenQuell + l.versatzY - oy) * z;
				c.d2d->SetTransform(D2D1::Matrix3x2F::Scale(z * sx, z) * D2D1::Matrix3x2F::Translation(lx, ly));
				c.pinsel->SetColor(D2D1::ColorF(ot[0], ot[1], ot[2], 1.0f));
				textMalen(c, l, sx);
				c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
				for (const auto& u : l.strich) {
					float in[3] = { u.second[0], u.second[1], u.second[2] }, o[3];
					tnFilter(in, f, umg, o, l.grund);
					c.pinsel->SetColor(D2D1::ColorF(o[0], o[1], o[2], 1.0f));
					auto rund = [](float v) { return std::floor(v + 0.5f); };
					c.d2d->FillRectangle(D2D1::RectF(rund((float(l.quell.left + u.first.left) - ox) * z), rund((float(l.quell.top + u.first.top) - oy) * z),
						rund((float(l.quell.left + u.first.right) - ox) * z), rund((float(l.quell.top + u.first.bottom) - oy) * z)), c.pinsel);
				}
				if (!l.punkte.empty()) {
					c.pinsel->SetColor(D2D1::ColorF(ot[0], ot[1], ot[2], 1.0f));
					for (const auto& p : l.punkte) c.d2d->FillEllipse(D2D1::Ellipse(D2D1::Point2F((float(l.quell.left) + p.x - ox) * z, (float(l.quell.top) + p.y - oy) * z), p.r * z, p.r * z), c.pinsel);
				}
				if (l.markeH > 0) markeZeichnen(c, l, f, umg, ox, oy, z);   // Rechtschreib-Welle über den neuen Text legen
				// Schreibmarke (sichtbar gerade): wie Windows sie zeichnet - umkehrend: Balken in umgekehrter Grundfarbe, der Text darin in umgekehrter Schriftfarbe,
				// scharf neu gezeichnet. (Früher wurde das Pixelbild zurückkopiert: bei breiter Marke - Windows-Einstellung Textcursor-Stärke - ein grauer,
				// verwaschener Kasten mit schemenhaftem Buchstaben.)
				if (l.caretAn && !l.teil && l.caretBox.right > l.caretBox.left) {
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
					textMalen(c, l, sx);
					c.d2d->SetTransform(D2D1::Matrix3x2F::Identity());
					c.d2d->PopAxisAlignedClip();
				}
				c.d2d->PopAxisAlignedClip();
				gezeichnet++;
			}
			c.d2d->SetTextRenderingParams(nullptr);
			c.d2d->EndDraw();
		}
		int bereit = 0, veraltet = 0, abgelehnt = 0;
		for (const Lauf& l : mLaeufe) { if (l.abgelehnt) abgelehnt++; else if (l.veraltet || (l.teil && !l.behalten)) veraltet++; else if (l.bereit) bereit++; }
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
	void testTeilAus(bool aus) { mTestTeilAus = aus; }
	TnTeilung laufTeilung(int i) const { return i >= 0 && i < int(mLaeufe.size()) && mLaeufe[size_t(i)].teil ? mLaeufe[size_t(i)].t : TnTeilung{}; }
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
		std::wstring textRoh;          // Text wie geliefert (d.text ist für das Layout bereinigt)
		RECT quell{};                  // Quell-Koordinaten (Bildschirm-relativ)
		bool bereit = false, veraltet = false, abgelehnt = false;
		bool formAbgelehnt = false;    // abgelehnt NUR für das Neuzeichnen (Schriftart fehlt, Breite, Buchstabenform); Grund und Farben sind geprüft, der Lauf dient dem Textwissen von "zweifarbig"
		std::vector<std::pair<RECT, std::array<float, 3>>> strich;   // Unterstreichung: Stücke im Lauf (Quellpixel ab quell) mit Farbe
		std::vector<TnRest::Punkt> punkte;   // Leerzeichen-Punkte (Formatierungszeichen), Quellpixel ab quell
		std::vector<uint32_t> marke; int markeH = 0;   // Markierungen (Rechtschreib-Welle) zum Überlagern: Farbe | Deckung << 24, b x markeH Quellpixel ab quell.top
		mutable ID2D1Bitmap* markeBmp = nullptr; mutable float markeSchluessel = -1; mutable int markeOben = 0, markeUnten = 0;   // daraus gebaute Direct2D-Bitmap (gefiltert) und ihr Filter-Schlüssel
		int obenFrei = 0;                     // Bildzeilen oben, die der Zeile darüber gehören (tnFremdOben)
		float versatzX = 0, versatzY = 0;     // Lage gegen die Bildpixel ausgerichtet (tnVersatz), Quellpixel
		float gestalt = -1;                   // Formvergleich mit dem Bild (tnGestaltWert), -1 = nicht geprüft
		bool schnappPruefen = false;          // beim Aufnehmen: seit dem Stand gemeldete Änderung - Pixel gegen das Abbild vom Stand vergleichen
		bool pruefen = false;                 // ein Änderungs-Rechteck hat den Lauf berührt: vor dem nächsten Zeichnen die Pixel mit der Referenz vergleichen
		std::vector<uint32_t> ref;            // Pixel des Rechtecks zum Zeitpunkt des Setzens (leer: zu groß)
		RECT caretBox{ 0, 0, 0, 0 };          // Quell-Koordinaten: wo die blinkende Schreibmarke im Lauf liegt (erst bekannt, wenn sie einmal geblinkt hat)
		bool caretAn = false;                 // Schreibmarke ist gerade sichtbar: sie wird über dem neu gezeichneten Text wieder eingesetzt
		bool teil = false, behalten = false; TnTeilung t; uint64_t teilSeit = 0;   // getippt: nur noch links und rechts der Stelle gültig (tnTeilen). behalten: gilt weiter, bis die neue Liste dort etwas Gültiges hat
		RECT flaeche() const { RECT f = quell; if (teil && t.ab >= 0) f.right = std::max<LONG>(f.right, quell.left + LONG(std::ceil(float(t.bis) + t.dx))); return f; }
		const char* ablehnung = "";
		float grund[3] = { 1, 1, 1 }, tinte[3] = { 0, 0, 0 };
		uint64_t summe = 0;
		IDWriteTextLayout* layout = nullptr;   // gehört dem Zwischenspeicher
		float layoutB = 0, grundlinie1x = 0, zeileH = 0;
	};
	struct CacheEintrag { IDWriteTextLayout* layout = nullptr; float breite = 0, grundlinie = 0, hoehe = 0; };

	bool mTestTeilAus = GetEnvironmentVariableW(L"FREIELUPE_TEIL_ALT", nullptr, 0) > 0;   // Gegenprobe: ein geändertes Zeichen verwirft den ganzen Lauf (bis 0.9.6)
	std::vector<Lauf> mLaeufe; uint64_t mStand = 0; uint32_t mGesehen = 0xFFFFFFFFu;
	std::deque<Verlauf> mVerlauf; uint64_t mVerlaufAlt = 0;
	bool mEinmaligTeuer = false;  // in diesem Bild wurde eine neue Liste aufgenommen (Pixel zurückgelesen, Layouts gebaut): zählt nicht für den Leistungswächter
	ID3D11Texture2D* mSchnapp = nullptr; uint64_t mSchnappGen = 0;   // Abbild des Bildschirms zum Stand mSchnappGen (siehe vorNeuemBild)
	std::string mVeraltetGrund; // für lm_holeTextNeuGruende: was den letzten Lauf beim Aufnehmen veralten ließ
	std::map<std::wstring, CacheEintrag> mCache; IDWriteFactory* mDw = nullptr;
	int mBreitenArt = 0;   // Browser: > 0 = genaue Buchstabenbreiten, < 0 = auf Pixel gerundet. Lange Zeilen zeigen es, bei kurzen Wörtern passt oft beides
	IDWriteRenderingParams* mSchriftArt = nullptr; IDWriteFactory* mSchriftArtDw = nullptr;
	ID3D11Texture2D* mLager = nullptr; int mLagerB = 0, mLagerH = 0;
	size_t mRefSumme = 0;                  // Pixel aller Referenzkopien
	ID3D11Texture2D* mScratch = nullptr;   // Kopie der Ausgabe-Größe zum Sichern der Schreibmarke

	// Office lädt seine Hausschriften (Aptos, seit 2023 Vorgabe in Word, Excel und Outlook) nur für sich selbst in einen eigenen Ordner; Windows kennt sie nicht.
	// Fehlt eine Schriftart, wird sie dort gesucht (nur gelesen).
	struct OfficeSchrift { IDWriteFontCollection* sammlung = nullptr; std::wstring familie; DWRITE_FONT_STRETCH dehnung = DWRITE_FONT_STRETCH_NORMAL; };
	std::map<std::wstring, OfficeSchrift> mOffice; int mOrdnerNr = 0;
	void officeFreigeben() { for (auto& o : mOffice) if (o.second.sammlung) o.second.sammlung->Release(); mOffice.clear(); }
	const OfficeSchrift& officeSchrift(IDWriteFactory* dw, const std::wstring& art) {
		if (const int nr = gTnSchriftOrdnerNr.load(); nr != mOrdnerNr) {   // anderes Programm: vergeblich Gesuchtes noch einmal suchen
			mOrdnerNr = nr;
			for (auto i = mOffice.begin(); i != mOffice.end();) i = i->second.sammlung ? std::next(i) : mOffice.erase(i);
			for (auto i = mCache.begin(); i != mCache.end();) i = i->second.layout ? std::next(i) : mCache.erase(i);
		}
		auto it = mOffice.find(art); if (it != mOffice.end()) return it->second;
		OfficeSchrift& o = mOffice[art];
		wchar_t lokal[MAX_PATH]; const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", lokal, MAX_PATH);
		if (n == 0 || n >= MAX_PATH || art.empty() || art.find_first_of(L"\\/:*?\"<>|") != std::wstring::npos || art[0] == L'.') return o;
		std::wstring ordner = std::wstring(lokal) + L"\\Microsoft\\FontCache\\4\\CloudFonts\\" + art + L"\\";
		IDWriteFactory5* f5 = nullptr; IDWriteFontSetBuilder1* bau = nullptr; IDWriteFontSet* satz = nullptr; IDWriteFontCollection1* sammlung = nullptr;
		WIN32_FIND_DATAW fd; HANDLE suche = FindFirstFileW((ordner + L"*.ttf").c_str(), &fd);
		if (suche == INVALID_HANDLE_VALUE) {   // neben dem Programm (Windows Terminal bringt CascadiaMono.ttf mit)
			{ std::lock_guard<std::mutex> g(gTnSperre); if (gTnSchriftOrdner.empty()) return o; ordner = gTnSchriftOrdner + L"\\"; }
			std::wstring datei; for (wchar_t z : art) if (z != L' ') datei += z;
			suche = FindFirstFileW((ordner + datei + L"*.ttf").c_str(), &fd);
			if (suche == INVALID_HANDLE_VALUE) return o;
		}
		if (SUCCEEDED(dw->QueryInterface(__uuidof(IDWriteFactory5), reinterpret_cast<void**>(&f5))) && SUCCEEDED(f5->CreateFontSetBuilder(&bau))) {
			do {
				IDWriteFontFile* datei = nullptr;
				if (SUCCEEDED(f5->CreateFontFileReference((ordner + fd.cFileName).c_str(), nullptr, &datei))) { bau->AddFontFile(datei); datei->Release(); }
			} while (FindNextFileW(suche, &fd));
			if (SUCCEEDED(bau->CreateFontSet(&satz)) && SUCCEEDED(f5->CreateFontCollectionFromFontSet(satz, &sammlung)) && sammlung->GetFontFamilyCount() > 0) {
				UINT32 idx = 0; BOOL da = FALSE; if (FAILED(sammlung->FindFamilyName(art.c_str(), &idx, &da)) || !da) idx = 0;   // schmale Schnitte stehen unter dem Namen der Stammfamilie
				IDWriteFontFamily* fam = nullptr; IDWriteLocalizedStrings* namen = nullptr; IDWriteFont* erste = nullptr; wchar_t name[128];
				if (SUCCEEDED(static_cast<IDWriteFontCollection*>(sammlung)->GetFontFamily(idx, &fam)) && SUCCEEDED(fam->GetFamilyNames(&namen)) && SUCCEEDED(namen->GetString(0, name, 128)) && SUCCEEDED(fam->GetFont(0, &erste))) {
					o.familie = name; o.dehnung = erste->GetStretch(); o.sammlung = sammlung; sammlung = nullptr;
				}
				if (erste) erste->Release(); if (namen) namen->Release(); if (fam) fam->Release();
			}
		}
		FindClose(suche);
		if (sammlung) sammlung->Release(); if (satz) satz->Release(); if (bau) bau->Release(); if (f5) f5->Release();
		return o;
	}

	// Layout zu einem Lauf: zwei Fassungen (GDI-kompatibel = Breiten wie Windows-GDI sie rundet; natürlich = DirectWrite), die zur Laufbreite
	// besser passende gewinnt. Größe in Quell-Pixeln (em). Rückgabe false: Schriftart fehlt oder Layout nicht baubar.
	bool layoutHolen(IDWriteFactory* dw, const TnLaufDaten& d, CacheEintrag& aus) {
		std::wstring schluessel = d.art + L"\x1f" + std::to_wstring(int(d.px * 100)) + L"\x1f" + std::to_wstring(d.gewicht) + L"\x1f" + std::to_wstring(d.kursiv) + L"\x1f" + std::to_wstring(d.b) + L"\x1f" + d.text;
		const bool browser = d.grundlinie <= 0, kurz = browser && d.text.size() < 16;
		if (kurz) schluessel += mBreitenArt > 0 ? L"\x1fn" : mBreitenArt < 0 ? L"\x1fg" : L"\x1f?";
		auto it = mCache.find(schluessel);
		if (it != mCache.end()) { aus = it->second; return aus.layout != nullptr; }
		if (mCache.size() > 1200) { for (auto& e : mCache) if (e.second.layout) e.second.layout->Release(); mCache.clear(); }
		CacheEintrag neu;
		IDWriteFontCollection* sammlung = nullptr; UINT32 idx = 0; BOOL da = FALSE;
		if (SUCCEEDED(dw->GetSystemFontCollection(&sammlung, FALSE)) && sammlung) { sammlung->FindFamilyName(d.art.c_str(), &idx, &da); sammlung->Release(); }
		const OfficeSchrift* office = da ? nullptr : &officeSchrift(dw, d.art);
		if (office && office->sammlung) da = TRUE;
		if (da) {
			IDWriteTextFormat* fmt = nullptr;
			const int gew = std::max(100, std::min(900, d.gewicht));
			if (SUCCEEDED(dw->CreateTextFormat(office ? office->familie.c_str() : d.art.c_str(), office ? office->sammlung : nullptr, DWRITE_FONT_WEIGHT(gew), d.kursiv ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL,
				office ? office->dehnung : DWRITE_FONT_STRETCH_NORMAL, d.px, L"de-de", &fmt)) && fmt) {
				fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
				IDWriteTextLayout* l1 = nullptr; IDWriteTextLayout* l2 = nullptr;
				dw->CreateTextLayout(d.text.c_str(), UINT32(d.text.size()), fmt, 100000.0f, 1000.0f, &l1);
				dw->CreateGdiCompatibleTextLayout(d.text.c_str(), UINT32(d.text.size()), fmt, 100000.0f, 1000.0f, 1.0f, nullptr, FALSE, &l2);
				auto breite = [](IDWriteTextLayout* l) { DWRITE_TEXT_METRICS m{}; return (l && SUCCEEDED(l->GetMetrics(&m))) ? m.widthIncludingTrailingWhitespace : 0.0f; };
				const float b1 = breite(l1), b2 = breite(l2);
				IDWriteTextLayout* wahl = nullptr; float bw = 0;
				const float f1 = std::fabs(b1 - d.b), f2 = std::fabs(b2 - d.b);
				if (l1 && l2 && browser && !kurz && std::fabs(f1 - f2) >= 1.0f) mBreitenArt = std::max(-8, std::min(8, mBreitenArt + (f1 < f2 ? 1 : -1)));
				const bool gdi = kurz && mBreitenArt != 0 && f1 <= 1.5f && f2 <= 1.5f ? mBreitenArt < 0 : f2 <= f1;
				if (l1 && l2) { if (gdi) { wahl = l2; bw = b2; l1->Release(); } else { wahl = l1; bw = b1; l2->Release(); } }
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
			mCache.clear(); officeFreigeben(); mDw = c.dw; mGesehen = 0xFFFFFFFFu;
		}
		const uint32_t zaehler = gTnZaehler.load();
		if (zaehler == mGesehen) return;
		std::vector<TnLaufDaten> liste; uint64_t stand;
		{ std::lock_guard<std::mutex> g(gTnSperre); liste = gTnListe; stand = gTnListeStand; }
		mGesehen = zaehler; mStand = stand; mVeraltetGrund.clear(); mEinmaligTeuer = true;
		markenFreigeben();
		// Was bisher gilt und am Bild noch stimmt, bleibt, bis die neue Liste dort etwas Gültiges hat: der Browser meldet die Lagen nach dem Scrollen verspätet,
		// die neue Liste ist dann kurz falsch (24.12.2026). Eine leere Liste (Lupe aus, anderes Fenster) räumt alles. Layouts gehören dem Zwischenspeicher.
		std::vector<Lauf> bisher;
		if (!liste.empty() && mCache.size() + liste.size() * 2 < 1100) for (Lauf& l : mLaeufe) if (l.bereit && !l.abgelehnt && !l.veraltet && !l.ref.empty() && l.d.grundlinie <= 0) bisher.push_back(std::move(l));
		mLaeufe.clear(); mLaeufe.reserve(liste.size() + bisher.size());
		mRefSumme = 0;
		for (const TnLaufDaten& d : liste) if (d.grundlinie <= 0 && d.text.size() >= 16) { CacheEintrag e; layoutHolen(c.dw, d, e); }   // lange Zeilen zuerst: sie bestimmen mBreitenArt
		// Hinkt die ganze Liste hinterher? Mitgewanderte Zeilen (am Bild bestätigt) mit gleichem Text zeigen, um wie viel: die Mehrheit gilt für alle.
		if (!bisher.empty()) {
			std::map<int, int> stimmen; int alle = 0;
			for (const Lauf& a : bisher) {
				if (a.teil) continue;
				int treffer = 0, dy = 0;
				for (const TnLaufDaten& d : liste) if (d.x == a.d.x && d.b == a.d.b && d.h == a.d.h && d.text == a.textRoh) { treffer++; dy = a.d.y - d.y; }
				if (treffer == 1) { stimmen[dy]++; alle++; }   // mehrfach gleicher Text sagt nichts
			}
			for (const auto& v : stimmen) if (v.first != 0 && v.second * 2 > alle) { for (TnLaufDaten& d : liste) d.y += v.first; gTnGerollt++; break; }   // gTnGerollt: später noch einmal lesen
		}
		for (auto& d : liste) {
			bool doppelt = false;   // zweimal dieselbe Zeile in der Liste: übereinander gezeichnet würde sie fetter
			for (const Lauf& a : mLaeufe) if (a.d.y == d.y && a.d.x == d.x && a.d.b == d.b && a.d.h == d.h && a.textRoh == d.text) { doppelt = true; break; }
			if (doppelt) continue;
			{ // unverändert dabei und am Bild noch gültig: nicht noch einmal auslesen und prüfen
				size_t i = 0; for (; i < bisher.size(); i++) { const TnLaufDaten& a = bisher[i].d; if (!bisher[i].teil && a.y == d.y && a.x == d.x && a.b == d.b && a.h == d.h && a.farbe == d.farbe && a.gewicht == d.gewicht && a.kursiv == d.kursiv && a.art == d.art && bisher[i].textRoh == d.text) break; }
				if (i < bisher.size()) { mRefSumme += bisher[i].ref.size(); mLaeufe.push_back(std::move(bisher[i])); bisher.erase(bisher.begin() + long(i)); continue; }
			}
			Lauf l; l.d = d; l.textRoh = d.text;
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
		auslesen(c);
		pruefeGestalt(c);
		pruefeGegenAbbild(c);
		const size_t neue = mLaeufe.size();
		for (Lauf& a : bisher) {
			bool ersetzt = mLaeufe.size() >= size_t(TN_MAX_LAEUFE);
			for (size_t i = 0; i < neue && !ersetzt; i++) { const Lauf& l = mLaeufe[i]; if (!l.bereit || l.abgelehnt || l.veraltet || !tnSchmutzTrifft(a.quell, l.quell)) continue;
				const LONG gemeinsam = std::min(a.quell.bottom, l.quell.bottom) - std::max(a.quell.top, l.quell.top);   // die Rechtecke von Nachbarzeilen überlappen oft um ein, zwei Bildzeilen: das ersetzt nichts
				if (mTestTeilAus || gemeinsam * 2 > std::min(a.quell.bottom - a.quell.top, l.quell.bottom - l.quell.top)) ersetzt = true; }
			if (!ersetzt) { a.behalten = true; mLaeufe.push_back(std::move(a)); }
		}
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
			const int gr = int(l.grund[0] * 255 + 0.5f), gg = int(l.grund[1] * 255 + 0.5f), gb = int(l.grund[2] * 255 + 0.5f);
			int dmax = 0; std::vector<int> ab(r.size());
			for (size_t k = 0; k < ab.size(); k++) { const uint32_t p = l.ref[k]; ab[k] = std::max({ std::abs(int((p >> 16) & 255) - gr), std::abs(int((p >> 8) & 255) - gg), std::abs(int(p & 255) - gb) }); dmax = std::max(dmax, ab[k]); }
			const int schwelle = std::max(40, dmax * 45 / 100);
			for (size_t k = 0; k < ab.size(); k++) s[k] = ab[k] >= schwelle;
			for (const auto& u : l.strich) for (int y = u.first.top; y < u.first.bottom && y < t.h; y++) for (int x = u.first.left; x < u.first.right; x++) s[size_t(y) * t.b + x] = 0;   // Unterstreichung auch nicht
			for (int y = 0; y < t.h && l.markeH > 0; y++) for (int x = 0; x < t.b; x++) if ((l.marke[size_t(y) * t.b + x] >> 24) > 0) s[size_t(y) * t.b + x] = 0;   // Rechtschreib-Welle ist keine Schrift
			auto alpha = [&](int x, int y) { return x >= 0 && x < t.b && y >= 0 && y < t.h ? int(m.bits[size_t(t.y + y) * m.pitch + size_t(t.x + x) * 4 + 3]) : 0; };
			if (l.d.grundlinie <= 0) {   // Lage an den Bildpixeln ausrichten; die Grundlinie sitzt bei Windows und Browsern auf ganzen Pixeln
				std::vector<float> zi(size_t(t.h), 0.0f), zs(size_t(t.h), 0.0f), si(size_t(t.b), 0.0f), ss(size_t(t.b), 0.0f);
				std::vector<uint8_t> ohne(ab.size(), 0);
				for (const auto& u : l.strich) for (int y = u.first.top; y < u.first.bottom && y < t.h; y++) for (int x = u.first.left; x < u.first.right; x++) ohne[size_t(y) * t.b + x] = 1;
				for (int y = 0; y < t.h; y++) for (int x = 0; x < t.b; x++) {
					const float a = float(alpha(x, y)) / 255.0f, w = ohne[size_t(y) * t.b + x] ? 0.0f : std::min(1.0f, float(ab[size_t(y) * t.b + x]) / float(std::max(1, dmax)));
					zi[size_t(y)] += a; zs[size_t(y)] += w; si[size_t(x)] += a; ss[size_t(x)] += w;
				}
				const float oben = (float(t.h) - l.zeileH) * 0.5f;
				l.versatzY = std::floor(oben + l.grundlinie1x + tnVersatz(zi, zs, 2.5f) + 0.5f) - (oben + l.grundlinie1x);
				l.versatzX = tnVersatz(si, ss, 1.0f);
			}
			const int vx = int(std::floor(l.versatzX + 0.5f)), vy = int(std::floor(l.versatzY + 0.5f));
			std::vector<uint8_t> probe(ab.size());
			for (int y = 0; y < t.h; y++) for (int x = 0; x < t.b; x++) { const int a = alpha(x - vx, y - vy); probe[size_t(y) * t.b + x] = uint8_t(a); r[size_t(y) * t.b + x] = a > 128; }
			const RECT sm = tnSchreibmarke(ab, probe, t.b, t.h);   // unter der Schreibmarke ist nichts zu vergleichen
			for (int y = 0; y < t.h; y++) for (int x = sm.left; x < sm.right; x++) r[size_t(y) * t.b + x] = s[size_t(y) * t.b + x] = 0;
			l.obenFrei = tnFremdOben(ab, probe, t.b, t.h, dmax);
			for (int k = 0; k < l.obenFrei * t.b; k++) s[size_t(k)] = 0;
			l.gestalt = tnGestaltWert(r, s, t.b, t.h);
			if (l.gestalt < TN_GESTALT_MIN) formAbweisen(t.i, "Text passt nicht zum Bild (Buchstabenform)");
			else if (!restPruefen(l, ab, probe, t.b, t.h, dmax)) formAbweisen(t.i, "Im Bild steht mehr oder weniger als der Text (Marker, Zeichen)");
			else { mGestaltMin = std::min(mGestaltMin, l.gestalt); mGestaltSumme += l.gestalt; mGestaltAnzahl++; }
		}
		mGestaltLesen->Unmap();
		{ std::lock_guard<std::mutex> g(gTnGruendeSperre); gTnGestaltInfo = gestaltStatus() + "; "; }
	}

	// Linien, Leerzeichen-Punkte und Schreibmarke des Laufs übernehmen; false: im Bild steht noch etwas anderes, dann bleibt das Pixelbild.
	bool restPruefen(Lauf& l, const std::vector<int>& ab, const std::vector<uint8_t>& probe, int b, int h, int dmax) {
		std::vector<uint8_t> ohne(ab.size(), 0);
		auto weg = [&](int x0, int y0, int x1, int y1) { for (int y = std::max(0, y0); y < std::min(h, y1); y++) for (int x = std::max(0, x0); x < std::min(b, x1); x++) ohne[size_t(y) * b + x] = 1; };
		weg(0, 0, b, l.obenFrei);
		for (const auto& u : l.strich) weg(u.first.left - 1, u.first.top - 1, u.first.right + 1, u.first.bottom + 1);
		for (int y = 0; y < std::min(h, l.markeH); y++) for (int x = 0; x < b; x++) if ((l.marke[size_t(y) * b + x] >> 24) > 0) weg(x - 2, y - 2, x + 3, y + 3);
		// Eine "Unterstreichung", die im gerechneten Text selbst steht, ist der Querstrich eines Buchstabens (die 4 in einer Tabellenzelle)
		l.strich.erase(std::remove_if(l.strich.begin(), l.strich.end(), [&](const auto& u) {
			const RECT& s = u.first; if (s.right - s.left <= s.bottom - s.top || s.top < 1 || s.bottom >= h) return false;
			int im = 0; for (int x = s.left; x < s.right; x++) { bool da = false; for (int y = s.top - 1; y <= s.bottom; y++) da = da || probe[size_t(y) * b + x] > 60; im += da; }
			return im * 100 >= (s.right - s.left) * 70; }), l.strich.end());
		const TnRest rest = tnRest(ab, probe, ohne, b, h, l.d.px, dmax);
		if (rest.fremd || rest.fehlt) return false;
		for (const RECT& s : rest.striche) {
			double f[3] = { 0, 0, 0 }; int n = 0;
			for (int runde = 0; runde < 2 && n == 0; runde++) for (int x = s.left; x < s.right; x++) {   // Farbe neben den Buchstaben messen
				const size_t i = size_t(s.top) * b + x; if (runde == 0 && probe[i] > 20) continue;
				const uint32_t p = l.ref[i]; f[0] += (p >> 16) & 255; f[1] += (p >> 8) & 255; f[2] += p & 255; n++;
			}
			if (n > 0) l.strich.push_back({ s, { float(f[0] / n / 255), float(f[1] / n / 255), float(f[2] / n / 255) } });
		}
		l.punkte = rest.punkte;
		if (!l.punkte.empty() && l.layout && l.layoutB > 0) {   // in die Mitte der Lücke, wie sie neu gezeichnet wird (Word verteilt die Buchstaben etwas anders: der Punkt klebte sonst am Wort)
			const float sx = l.d.b / l.layoutB; std::vector<float> mitten;
			for (size_t i = 0; i < l.d.text.size(); i++) if (l.d.text[i] == L' ') {
				float x0 = 0, x1 = 0, y = 0; DWRITE_HIT_TEST_METRICS m{};
				if (SUCCEEDED(l.layout->HitTestTextPosition(UINT32(i), FALSE, &x0, &y, &m)) && SUCCEEDED(l.layout->HitTestTextPosition(UINT32(i), TRUE, &x1, &y, &m))) mitten.push_back((x0 + x1) * 0.5f * sx + l.versatzX);
			}
			for (auto& p : l.punkte) { float best = p.x, weit = l.d.px * 0.3f; for (float v : mitten) if (std::fabs(v - p.x) < weit) { weit = std::fabs(v - p.x); best = v; } p.x = best; }
		}
		const RECT& m = rest.schreibmarke;
		if (m.right > m.left) { l.caretBox = RECT{ l.quell.left + m.left, l.quell.top + m.top, l.quell.left + m.right, l.quell.top + m.bottom }; l.caretAn = true; }
		return true;
	}

	// Läufe mit gemeldeter Änderung seit dem Stand: ihre Pixel im Abbild (Stand) gegen jetzt (Referenz aus dem Auslesen). Gleich oder nur die blinkende
	// Schreibmarke: gültig. Sonst (oder nicht vergleichbar) veraltet - NVDA hat dann etwas gelesen, das nicht mehr zu sehen ist.
	void pruefeGegenAbbild(const TnKontext& c) {
		std::vector<Teil> teile; std::vector<size_t> weg, gerollt;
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
			RECT wo{}; const int gr[3] = { int(l.grund[0] * 255 + 0.5f), int(l.grund[1] * 255 + 0.5f), int(l.grund[2] * 255 + 0.5f) };
			if (tnAenderung(damals, l.ref, b, h) == 2 && (mTestTeilAus || !tnMarkeGewandert(damals, l.ref, b, h, gr, wo))) { l.veraltet = true; mVeraltetGrund = "Pixel seit dem Stand geändert"; gerollt.push_back(t.idx); }
		}, mSchnapp);
		if (!ok) for (const Teil& t : teile) mLaeufe[t.idx].veraltet = true;
		for (size_t i : weg) mLaeufe[i].veraltet = true;
		if (!gerollt.empty()) rolleMit(c, gerollt, mSchnapp);   // während des Lesens gescrollt: stand die Zeile im Abbild genauso, nur woanders, ist sie nicht veraltet
	}

	struct Teil { size_t idx; RECT g; int dx = 0, dy = 0; };

	// Zurücklesen ohne Leerlauf: ein gewöhnliches Map wartet beim Scrollen je Bild rund 11 ms auf die Grafikkarte (gemessen 24.12.2026) und fragt dabei ständig nach.
	// Hier schläft der Faden, bis die Grafikkarte sich meldet (EnqueueSetEvent); geht das nicht oder dauert es über 100 ms, wartet der Treiber wie bisher.
	HANDLE mFertig = nullptr;
	HRESULT mapGeduldig(ID3D11DeviceContext* kontext, ID3D11Resource* was, D3D11_MAPPED_SUBRESOURCE* ms) {
		if (!mFertig) mFertig = CreateEventW(nullptr, FALSE, FALSE, nullptr);
		ID3D11Device* g = nullptr; kontext->GetDevice(&g);
		IDXGIDevice2* d = nullptr;
		if (mFertig && g && SUCCEEDED(g->QueryInterface(__uuidof(IDXGIDevice2), reinterpret_cast<void**>(&d)))) {
			ResetEvent(mFertig);
			if (SUCCEEDED(d->EnqueueSetEvent(mFertig)) && WaitForSingleObject(mFertig, 100) == WAIT_TIMEOUT) { CloseHandle(mFertig); mFertig = nullptr; }   // die späte Meldung darf kein späteres Warten verkürzen
			d->Release();
		}
		if (g) g->Release();
		return kontext->Map(was, 0, D3D11_MAP_READ, 0, ms);
	}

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
		if (FAILED(mapGeduldig(c.kontext, mLager, &ms))) { for (auto& t : ok) weg.push_back(t.idx); return false; }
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
		std::vector<Teil> teile; std::vector<size_t> weg, gerollt;
		for (size_t i = 0; i < mLaeufe.size(); i++) {
			Lauf& l = mLaeufe[i]; if (!l.pruefen) continue;
			l.pruefen = false;
			if ((l.abgelehnt && !l.formAbgelehnt) || l.veraltet || !l.bereit) continue;
			if (l.ref.empty()) { l.veraltet = true; continue; }   // zu groß für eine Referenz: jede Berührung zählt
			RECT g = l.quell; if (!mTestTeilAus) g.right = std::max<LONG>(g.right, std::min<LONG>({ LONG(c.breite), g.right + 4 * (g.bottom - g.top), g.left + 4000 }));   // rechts daneben: dorthin rückt der Text beim Tippen
			teile.push_back({ i, g });
		}
		if (teile.empty()) return;
		const bool ok = leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) {
			Lauf& l = mLaeufe[t.idx];
			const int b = int(l.quell.right - l.quell.left), h = int(l.quell.bottom - l.quell.top), bn = int(t.g.right - t.g.left);
			std::vector<uint32_t> neu(size_t(b) * h);
			for (int y = 0; y < h; y++) memcpy(&neu[size_t(y) * b], daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4, size_t(b) * 4);
			RECT box{};
			int art = tnAenderung(l.ref, neu, b, h, &box);
			if (art == 2 && !mTestTeilAus) {
				const int gr[3] = { int(l.grund[0] * 255 + 0.5f), int(l.grund[1] * 255 + 0.5f), int(l.grund[2] * 255 + 0.5f) };
				if (tnMarkeGewandert(l.ref, neu, b, h, gr, box)) art = 1;
				else {
					std::vector<uint32_t> weit(size_t(bn) * h);
					for (int y = 0; y < h; y++) memcpy(&weit[size_t(y) * bn], daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4, size_t(bn) * 4);
					const TnTeilung vor = l.teil ? l.t : TnTeilung{};
					l.t = tnTeilen(l.ref, weit, b, bn, h, gr);
					if (l.t.links > 0 || l.t.ab >= 0) { if (!l.teil || vor.dx != l.t.dx) l.teilSeit = GetTickCount64(); l.teil = true; l.behalten = false; return; }
				}
			}
			l.teil = false;
			if (art == 2) { l.veraltet = true; gerollt.push_back(t.idx); return; }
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
		if (!gerollt.empty()) rolleMit(c, gerollt);
	}

	// Beim Scrollen wandern die Läufe mit, statt bis zum nächsten Lesen als Pixelbild zu erscheinen (24.12.2026). Bis zu drei Zeilen dienen als Anker:
	// steht ihr Bild unverändert weiter oben oder unten? Dann jeden Lauf an der neuen Stelle ganz vergleichen - nur wer Punkt für Punkt gleich ist, gilt weiter.
	// Mit quelle (Abbild vom Lesebeginn) wird nur nachgesehen, ob die Zeile dort schon genauso stand; der Lauf bleibt, wo er ist.
	void rolleMit(const TnKontext& c, const std::vector<size_t>& kandidaten, ID3D11Texture2D* quelle = nullptr) {
		constexpr int STREIFEN = 160, WEIT = 700;
		std::vector<size_t> k = kandidaten; std::vector<size_t> weg;
		k.erase(std::remove_if(k.begin(), k.end(), [&](size_t i) { const Lauf& l = mLaeufe[i]; return l.ref.empty() || l.abgelehnt; }), k.end());
		if (k.empty()) return;
		std::vector<size_t> anker = k;
		std::stable_sort(anker.begin(), anker.end(), [&](size_t a, size_t b) { return mLaeufe[a].quell.right - mLaeufe[a].quell.left > mLaeufe[b].quell.right - mLaeufe[b].quell.left; });
		if (anker.size() > 3) anker.resize(3);
		std::vector<Teil> teile;
		for (size_t i : anker) {
			const RECT& q = mLaeufe[i].quell;
			teile.push_back({ i, RECT{ q.left, std::max<LONG>(0, q.top - WEIT), std::min<LONG>(q.right, q.left + STREIFEN), std::min<LONG>(c.hoehe, q.bottom + WEIT) } });
		}
		std::map<int, int> stimmen;
		leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) {
			const Lauf& l = mLaeufe[t.idx];
			const int b = int(t.g.right - t.g.left), hn = int(t.g.bottom - t.g.top), h = int(l.quell.bottom - l.quell.top), lb = int(l.quell.right - l.quell.left);
			std::vector<uint32_t> neu(size_t(b) * hn), alt(size_t(b) * h);
			for (int y = 0; y < hn; y++) memcpy(&neu[size_t(y) * b], daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4, size_t(b) * 4);
			for (int y = 0; y < h; y++) memcpy(&alt[size_t(y) * b], &l.ref[size_t(y) * lb], size_t(b) * 4);
			for (int d : tnRollen(alt, b, h, neu, hn, int(l.quell.top - t.g.top))) stimmen[d]++;
		}, quelle);
		int dy = 0, meiste = 0;
		for (const auto& s : stimmen) if (s.second > meiste || (s.second == meiste && std::abs(s.first) < std::abs(dy))) { meiste = s.second; dy = s.first; }
		if (!meiste) return;
		teile.clear(); weg.clear();
		for (size_t i : k) {
			RECT q = mLaeufe[i].quell; q.top += dy; q.bottom += dy;
			if (q.top >= 0 && q.bottom <= c.hoehe) teile.push_back({ i, q });
		}
		if (teile.empty()) return;
		leseTeile(c, teile, weg, [&](const Teil& t, const uint8_t* daten, UINT pitch) {
			Lauf& l = mLaeufe[t.idx];
			const int b = int(t.g.right - t.g.left), h = int(t.g.bottom - t.g.top);
			for (int y = 0; y < h; y++) {
				const uint32_t* z = (const uint32_t*)(daten + size_t(t.dy + y) * pitch + size_t(t.dx) * 4);
				for (int x = 0; x < b; x++) if ((z[x] ^ l.ref[size_t(y) * b + x]) & 0xFFFFFFu) return;   // anders: bleibt veraltet
			}
			if (quelle) { l.veraltet = false; return; }
			l.quell = t.g; l.d.y += dy; if (l.d.grundlinie > 0) l.d.grundlinie += dy;
			if (l.caretBox.right > l.caretBox.left) { l.caretBox.top += dy; l.caretBox.bottom += dy; }
			l.veraltet = false; gTnGerollt++;
		}, quelle);
	}

	// Die Markierungen eines Laufs vergrößert (weich) über den neu gezeichneten Text legen; Farben durch denselben Filter wie Text und Pixelbild.
	void markeZeichnen(const TnKontext& c, const Lauf& l, const TnFilterWerte& f, float umg, float ox, float oy, float z) {
		const float schluessel = float(f.filter) * 1000.0f + f.faAktiv * 7.0f + f.faH * 13.0f + f.faK * 17.0f + f.faS * 19.0f + f.toenSt * 23.0f + f.toen[0] * 29.0f + f.toen[1] * 31.0f + f.toen[2] * 37.0f
			+ f.zweiSchrift[0] * 41.0f + f.zweiSchrift[1] * 43.0f + f.zweiSchrift[2] * 47.0f + f.zweiGrund[0] * 53.0f + f.zweiGrund[1] * 59.0f + f.zweiGrund[2] * 61.0f;
		const int b = int(l.quell.right - l.quell.left);
		if (l.markeBmp && l.markeSchluessel != schluessel) { l.markeBmp->Release(); l.markeBmp = nullptr; }
		if (!l.markeBmp) {
			// Vierfach vergrößert mit scharfer Kante: nur weich vergrößert wirkte die dünne geglättete Welle von Word blass neben der scharfen Schrift (25.12.2026).
			int y0 = l.markeH, y1 = 0;
			for (int y = 0; y < l.markeH; y++) for (int x = 0; x < b; x++) if (l.marke[size_t(y) * b + x] >> 24) { y0 = std::min(y0, y); y1 = std::max(y1, y + 1); }
			if (y1 <= y0) return;
			y0 = std::max(0, y0 - 1); y1 = std::min(l.markeH, y1 + 1); l.markeOben = y0; l.markeUnten = y1;
			const int n = b * 4 <= 16000 ? 4 : 1, bb = b * n, bh = (y1 - y0) * n;
			std::vector<uint32_t> bgra(size_t(bb) * bh, 0);
			for (int y = 0; y < bh; y++) for (int x = 0; x < bb; x++) {
				const float qx = (float(x) + 0.5f) / n - 0.5f, qy = (float(y) + 0.5f) / n - 0.5f + float(y0); const int ix = int(std::floor(qx)), iy = int(std::floor(qy));
				float a = 0, in[3] = { 0, 0, 0 };
				for (int k = 0; k < 4; k++) {
					const int xx = std::clamp(ix + (k & 1), 0, b - 1), yy = std::clamp(iy + (k >> 1), 0, l.markeH - 1); const uint32_t p = l.marke[size_t(yy) * b + xx]; if (!(p >> 24)) continue;
					const float w = ((k & 1) ? qx - ix : 1 - qx + ix) * ((k >> 1) ? qy - iy : 1 - qy + iy) * float(p >> 24) / 255.0f;
					a += w; in[0] += w * float((p >> 16) & 255); in[1] += w * float((p >> 8) & 255); in[2] += w * float(p & 255);
				}
				if (a <= 0.01f) continue;
				float o[3]; for (float& v : in) v /= a * 255.0f;
				tnFilter(in, f, umg, o, l.grund);
				if (n > 1) a = tnSmooth(0.15f, 0.5f, a);
				auto k = [&](float v) { return uint32_t(std::lround(tnSat(v) * a * 255.0f)); };
				bgra[size_t(y) * bb + x] = (uint32_t(std::lround(a * 255.0f)) << 24) | (k(o[0]) << 16) | (k(o[1]) << 8) | k(o[2]);
			}
			const D2D1_BITMAP_PROPERTIES bp = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
			const HRESULT hr = c.d2d->CreateBitmap(D2D1::SizeU(UINT32(bb), UINT32(bh)), bgra.data(), UINT32(bb) * 4, &bp, &l.markeBmp);
			if (FAILED(hr)) { mMarkenHr = hr; l.markeBmp = nullptr; return; }
			l.markeSchluessel = schluessel;
		}
		const D2D1_RECT_F ziel = D2D1::RectF((float(l.quell.left) - ox) * z, (float(l.quell.top + l.markeOben) - oy) * z, (float(l.quell.right) - ox) * z, (float(l.quell.top + l.markeUnten) - oy) * z);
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
			if (best && best->n < ringN * 0.6) {   // Tabellenzelle: am Rand liegen Grund und EINE Linienfarbe (Gitter), sonst nichts - dann entscheidet das Innere (26.12.2026)
				const Bin* zwei = nullptr; for (auto& b : bins) if (&b.second != best && (!zwei || b.second.n > zwei->n)) zwei = &b.second;
				std::map<uint32_t, int> innen; int n = 0;
				for (int y = q.top; y < q.bottom; y++) for (int x = q.left; x < q.right; x++) { const uint32_t p = pix(x, y); innen[(((p >> 19) & 31) << 10) | (((p >> 11) & 31) << 5) | ((p >> 3) & 31)]++; n++; }
				uint32_t haupt = 0; int hn = 0; for (auto& e : innen) if (e.second > hn) { hn = e.second; haupt = e.first; }
				const auto da = bins.find(haupt);
				if (zwei && best->n + zwei->n >= ringN * 0.85 && hn * 2 >= n && da != bins.end() && (&da->second == best || &da->second == zwei)) { best = &da->second; ringN = 0; }
			}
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
		{ // Unterstreichung (Verweise): das Neuzeichnen übermalt sie sonst
			const int b = int(q.right - q.left), hh = int(q.bottom - q.top);
			std::vector<int> weg(size_t(b) * hh);
			for (int y = 0; y < hh; y++) for (int x = 0; x < b; x++) weg[size_t(y) * b + x] = abstand(pix(q.left + x, q.top + y));
			const float oben = l.d.grundlinie > 0 ? 0.0f : (float(hh) - l.zeileH) * 0.5f;   // ohne gemeldete Grundlinie ist sie nur auf etwa 2 Pixel bekannt: ab dort suchen, sonst fehlt die Linie und der Verweis blieb Pixelbild (26.12.2026)
			l.strich.clear();
			if (l.layout) for (const RECT& u : tnUnterstreichung(weg, b, hh, int(oben + l.grundlinie1x) + (l.d.grundlinie > 0 ? 1 : -2), l.d.px)) {
				const uint32_t p = pix(q.left + (u.left + u.right) / 2, q.top + u.top);
				l.strich.push_back({ u, { ((p >> 16) & 255) / 255.0f, ((p >> 8) & 255) / 255.0f, (p & 255) / 255.0f } });
			}
		}
		if (g.left < q.left && g.top < q.top && g.right > q.right && g.bottom > q.bottom) {
			const int b = int(q.right - q.left), hh = int(q.bottom - q.top); std::vector<uint32_t> mr(size_t(b + 2) * (hh + 2)); const int gf[3] = { gr, gg, gb };
			for (int y = 0; y < hh + 2; y++) for (int x = 0; x < b + 2; x++) mr[size_t(y) * (b + 2) + x] = pix(q.left - 1 + x, q.top - 1 + y);
			for (const RECT& u : tnGitter(mr, b, hh, gf)) {
				bool da = false; for (const auto& v : l.strich) da = da || (v.first.top <= u.top && v.first.bottom >= u.bottom && v.first.left <= u.left && v.first.right >= u.right);
				if (da) continue;
				const uint32_t p = pix(q.left + (u.left + u.right) / 2, q.top + (u.top + u.bottom) / 2);
				l.strich.push_back({ u, { ((p >> 16) & 255) / 255.0f, ((p >> 8) & 255) / 255.0f, (p & 255) / 255.0f } });
			}
		}
		// Markierungen (Rechtschreib-Welle) suchen: im Rechteck plus der Zeile darunter, die das Neuzeichnen mit übermalt. Gemessen gegen die Schriftfarbe von NVDA, wenn
		// sie gilt - die abgetastete ist durch eine rote Welle auf Weiß selbst rötlich (die Welle ist so "weit vom Grund" wie schwarze Schrift); dann wird sie ohne
		// die Markierungs-Pixel neu gemittelt.
		{
			const int b = int(q.right - q.left), mh = int(std::min<LONG>(q.bottom + 1, g.bottom) - q.top);
			std::vector<uint32_t> px(size_t(b) * mh);
			for (int y = 0; y < mh; y++) for (int x = 0; x < b; x++) px[size_t(y) * b + x] = pix(q.left + x, q.top + y);
			if (!nvdaFarbe) {   // erst die Tinte je Kanal: mit der groben Schätzung (Mittel der dunkelsten Pixel) galten dunkle Farbsäume in „fertig“ als blaue Linie (Calc, 26.12.2026)
				std::vector<uint32_t> werte; const int schwelle = std::max(40, dmax / 2); for (uint32_t p : px) if (abstand(p) >= schwelle) werte.push_back(p);
				tnTinteJeKanal(werte, grund, tinte);
			}
			std::vector<uint32_t> farbe; std::vector<uint8_t> maske = tnMarkenMaske(px, b, mh, grund, tinte, l.d.px, &farbe);
			l.marke.clear(); l.markeH = 0;
			if (!maske.empty() && !nvdaFarbe) {
				long sr = 0, sg = 0, sb = 0; int n = 0; const int schwelle = std::max(40, dmax * 9 / 10);
				for (int y = 0; y < int(q.bottom - q.top) && y < mh; y++) for (int x = 0; x < b; x++) {
					if (maske[size_t(y) * b + x]) continue;
					const uint32_t p = px[size_t(y) * b + x]; if (abstand(p) >= schwelle) { sr += (p >> 16) & 255; sg += (p >> 8) & 255; sb += p & 255; n++; }
				}
				if (n > 0) { tinte[0] = float(sr) / n / 255.0f; tinte[1] = float(sg) / n / 255.0f; tinte[2] = float(sb) / n / 255.0f; farbe.clear(); maske = tnMarkenMaske(px, b, mh, grund, tinte, l.d.px, &farbe); }
			}
			if (!maske.empty()) { l.marke.resize(px.size()); l.markeH = mh; for (size_t i = 0; i < px.size(); i++) l.marke[i] = (farbe[i] & 0xFFFFFFu) | (uint32_t(maske[i]) << 24); }
		}
		if (!nvdaFarbe) {
			const int b = int(q.right - q.left), hh = int(q.bottom - q.top); std::vector<uint32_t> werte; const int schwelle = std::max(40, dmax / 2);
			std::vector<uint8_t> weg(size_t(b) * hh, 0);
			for (const auto& u : l.strich) for (int y = std::max<int>(0, u.first.top); y < std::min<int>(hh, u.first.bottom); y++) for (int x = std::max<int>(0, u.first.left); x < std::min<int>(b, u.first.right); x++) weg[size_t(y) * b + x] = 1;
			for (int y = 0; y < hh; y++) for (int x = 0; x < b; x++) {
				if (weg[size_t(y) * b + x] || (y < l.markeH && (l.marke[size_t(y) * b + x] >> 24))) continue;
				const uint32_t p = pix(q.left + x, q.top + y); if (abstand(p) >= schwelle) werte.push_back(p);
			}
			tnTinteJeKanal(werte, grund, tinte);
		}
		for (int i = 0; i < 3; i++) { l.grund[i] = grund[i]; l.tinte[i] = tinte[i]; }
		l.bereit = true;
	}
};
