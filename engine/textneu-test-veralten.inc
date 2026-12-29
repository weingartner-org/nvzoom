// Copyright (C) 2026 Johannes Weingartner
// SPDX-License-Identifier: GPL-2.0-or-later
		// ---------- 3. Veralten (Quelle ändert sich) ----------
		{
			const double z = 8, ox = faelle[0].x - 6, oy = faelle[0].y - 6;
			laufListe({ 0 });   // nur Lauf 0: die Ansicht (240 x 135 Quellpixel) zeigt sonst auch Lauf 1
			lm_setzeTextNeuAn(1);
			lm_setzeTextNeu(nullptr, 0); const auto ohne = lauf(ox, oy, z, 0, 0);
			const RECT lr{ faelle[0].x, faelle[0].y, faelle[0].x + lagen[0].breite, faelle[0].y + lagen[0].hoehe };
			setzeListe(); const auto frisch = lauf(ox, oy, z, 0, 0);
			pruefe(!gleich(frisch, ohne) && mTn.laufBereit(0), "Veralten: frischer Lauf wird gezeichnet (" + std::to_string(unterschiede(frisch, ohne)) + " Pixel anders)");
			// Hilfen: die Quelle ändern (wie der Bildschirm sich ändert) und dasselbe der "Erfassung" melden
			auto setzeQuelle = [&](const std::vector<uint32_t>& q) { freigeben(mKopieSicht); freigeben(mKopie); quelleAnlegen(q.data()); };
			auto mitBalken = [&](int x0, int x1) { std::vector<uint32_t> q = quelle; for (int y = lr.top; y < lr.bottom; y++) for (int x = x0; x < x1; x++) q[size_t(y) * B + x] = (~q[size_t(y) * B + x]) | 0xFF000000u; return q; };
			const RECT weit{ 1000, 800, 1100, 900 };
			mTn.schmutz(&weit, 1, false, B, H);
			pruefe(gleich(lauf(ox, oy, z, 0, 0), frisch) && !mTn.laufVeraltet(0), "Veralten: Änderung weit weg lässt den Lauf stehen");
			const RECT imLauf{ lr.left + 4, lr.top, lr.left + 30, lr.bottom };
			mTn.schmutz(&imLauf, 1, false, B, H);
			pruefe(gleich(lauf(ox, oy, z, 0, 0), frisch) && !mTn.laufVeraltet(0), "Veralten: Änderungs-Meldung im Lauf, aber die Pixel sind gleich geblieben (die Anwendung hat dasselbe neu gezeichnet) -> Lauf bleibt gültig");
			// Schreibmarke: ein umkehrender Balken über die ganze Zeilenhöhe in der Quelle; die Maschine setzt ihn über dem Text wieder ein
			const int balkenX = lr.left + 20;
			const RECT balkenRect{ balkenX, lr.top, balkenX + 2, lr.bottom };
			setzeQuelle(mitBalken(balkenX, balkenX + 2));
			lm_setzeTextNeu(nullptr, 0); const auto pixelMitBalken = lauf(ox, oy, z, 0, 0);   // so sieht das Pixelbild mit Schreibmarke aus
			setzeListe(); lauf(ox, oy, z, 0, 0);                                              // gelesen MIT Balken (Schreibmarke an)
			setzeQuelle(quelle); mTn.schmutz(&balkenRect, 1, false, B, H);
			const auto balkenAus = lauf(ox, oy, z, 0, 0);                                      // Schreibmarke aus: Kippen erkannt
			pruefe(!mTn.laufVeraltet(0) && mTn.laufBereit(0) && !gleich(balkenAus, ohne), "Schreibmarke: nach dem Blinken (Balken weg) ist der Lauf nicht veraltet und der Text steht weiter (" + std::to_string(unterschiede(balkenAus, ohne)) + " Pixel anders als das Pixelbild)");
			setzeQuelle(mitBalken(balkenX, balkenX + 2)); mTn.schmutz(&balkenRect, 1, false, B, H);
			const auto balkenAn = lauf(ox, oy, z, 0, 0);
			// An der Balkenstelle steht eine scharf gezeichnete, umkehrende Schreibmarke (überwiegend dunkel auf weißem Grund, Schrift darin hell), daneben der neue Text
			const int bx0 = int(std::lround((balkenX - ox) * z)), bx1 = int(std::lround((balkenX + 2 - ox) * z)), by0 = int(std::lround((lr.top - oy) * z)), by1 = int(std::lround((lr.bottom - oy) * z));
			size_t imBalkenDunkel = 0, imBalkenAlle = 0, ausserhalbAnders = 0, ohneDunkel = 0;
			auto dunkel = [](uint32_t p) { return ((p >> 16) & 255) + ((p >> 8) & 255) + (p & 255) < 3 * 100; };
			for (int y = by0; y < by1; y++) for (int x = bx0; x < bx1; x++) { imBalkenAlle++; imBalkenDunkel += dunkel(balkenAn[size_t(y) * B + x]); ohneDunkel += dunkel(balkenAus[size_t(y) * B + x]); }
			for (int y = by0; y < by1; y++) for (int x = 0; x < B; x++) if ((x < bx0 || x >= bx1) && balkenAn[size_t(y) * B + x] != pixelMitBalken[size_t(y) * B + x]) ausserhalbAnders++;
			pruefe(!mTn.laufVeraltet(0) && imBalkenAlle > 0 && imBalkenDunkel * 100 >= imBalkenAlle * 60 && ohneDunkel * 100 < imBalkenAlle * 40 && ausserhalbAnders > 1000,
				"Schreibmarke an: der Lauf bleibt gültig, an der Balkenstelle steht eine scharfe umkehrende Schreibmarke (" + std::to_string(imBalkenDunkel) + " von " + std::to_string(imBalkenAlle) +
				" Pixel dunkel; ohne Marke " + std::to_string(ohneDunkel) + "), daneben der neue Text (" + std::to_string(ausserhalbAnders) + " Pixel anders)");
			// Gegenprobe: ausgeschaltet fehlt der Balken (Text ohne Balken)
			setzeQuelle(quelle); mTn.schmutz(&balkenRect, 1, false, B, H);
			pruefe(gleich(lauf(ox, oy, z, 0, 0), balkenAus) && !mTn.laufVeraltet(0), "Gegenprobe Schreibmarke aus: das Bild ist wieder genau das ohne Balken");
			// dicke Schreibmarke (Windows: Dicke einstellbar bis 20 Pixel)
			{ const RECT dick{ lr.left + 10, lr.top, lr.left + 22, lr.bottom }; setzeQuelle(mitBalken(dick.left, dick.right)); mTn.schmutz(&dick, 1, false, B, H); }
			lauf(ox, oy, z, 0, 0);
			pruefe(!mTn.laufVeraltet(0), "Schreibmarke: auch eine 12 Pixel dicke Schreibmarke macht den Lauf nicht veraltet");
			setzeQuelle(quelle);
			// Getipptes Zeichen: Pixel in Glyphenform ändern sich -> veraltet, zu sehen ist das Pixelbild
			mTn.testTeilAus(true);   // hier wie bis 0.9.6: ein geändertes Zeichen verwirft den ganzen Lauf
			setzeListe(); lauf(ox, oy, z, 0, 0);
			std::vector<uint32_t> getippt = quelle;
			for (int y = lr.top + 2; y < lr.bottom - 2; y++) for (int x = lr.left + 8; x < lr.left + 16; x++) if (((x + y) & 1) == 0) getippt[size_t(y) * B + x] = 0xFF000000u;
			setzeQuelle(getippt); { const RECT tippen{ lr.left + 8, lr.top + 2, lr.left + 16, lr.bottom - 2 }; mTn.schmutz(&tippen, 1, false, B, H); }
			const auto nachTippen = lauf(ox, oy, z, 0, 0);
			const bool tippenVeraltet = mTn.laufVeraltet(0);
			lm_setzeTextNeu(nullptr, 0); const auto ohneGetippt = lauf(ox, oy, z, 0, 0);
			pruefe(gleich(nachTippen, ohneGetippt) && tippenVeraltet, "Veralten: ein getipptes Zeichen (Pixel in Glyphenform) macht den Lauf veraltet - zu sehen ist wieder das Pixelbild (bitgleich wie ohne Läufe)");
			mTn.testTeilAus(false);
			{ // seit 29.12.2026: rechts vom getippten Zeichen bleibt der Text glatt stehen, an der Stelle selbst ist das Pixelbild zu sehen
				setzeQuelle(quelle); setzeListe(); lauf(ox, oy, z, 0, 0);
				setzeQuelle(getippt); const RECT tippen{ lr.left + 8, lr.top + 2, lr.left + 16, lr.bottom - 2 }; mTn.schmutz(&tippen, 1, false, B, H);
				const auto teilBild = lauf(ox, oy, z, 0, 0); const TnTeilung tt = mTn.laufTeilung(0);
				int falschStelle = 0, falschRechts = 0; const int s0 = int((lr.left + std::max(8, tt.links) - ox) * z) + 1, s1 = int((lr.left + 16 - ox) * z) - 1, r0 = int((lr.left + tt.ab - ox) * z) + 1, r1 = int((lr.right - ox) * z) - 1, y0 = int((lr.top - oy) * z) + 1, y1 = int((lr.bottom - oy) * z) - 1;
				for (int y = std::max(0, y0); y < std::min(H, y1); y++) for (int x = 0; x < B; x++) { const size_t k = size_t(y) * B + x; if (x >= s0 && x < s1) falschStelle += teilBild[k] != ohneGetippt[k]; if (tt.ab >= 0 && x >= r0 && x < r1) falschRechts += teilBild[k] != frisch[k]; }
				pruefe(!mTn.laufVeraltet(0) && tt.ab >= 16 && tt.dx == 0.0f && falschStelle == 0 && falschRechts == 0, "Tippen: rechts vom neuen Zeichen (ab Spalte " + std::to_string(tt.ab) + ") steht weiter die glatte Schrift, an der Stelle selbst das Pixelbild (falsch " + std::to_string(falschStelle) + " / " + std::to_string(falschRechts) + ")");
				setzeQuelle(quelle); mTn.schmutz(&tippen, 1, false, B, H); pruefe(gleich(lauf(ox, oy, z, 0, 0), frisch), "Tippen: wieder gelöscht -> sofort das alte glatte Bild"); setzeQuelle(getippt);
			}
			// nach dem nächsten lm_setzeTextNeu (Stand von jetzt, liest die neuen Pixel als Grundlage) wird er wieder gezeichnet
			setzeListe(); const auto neuGesetzt = lauf(ox, oy, z, 0, 0);
			pruefe(!gleich(neuGesetzt, ohneGetippt) && !mTn.laufVeraltet(0), "Veralten: nach dem nächsten lm_setzeTextNeu (Stand von jetzt) wird der Lauf wieder gezeichnet");
			// Gegenprobe: ohne Änderungs-Meldung würde der Lauf trotz geänderter Pixel weitergezeichnet (der Schutz ist die Meldung der Erfassung)
			std::vector<uint32_t> getippt2 = quelle;
			for (int y = lr.top + 2; y < lr.bottom - 2; y++) for (int x = lr.left + 20; x < lr.left + 28; x++) if (((x + y) & 1) == 0) getippt2[size_t(y) * B + x] = 0xFF000000u;
			setzeQuelle(getippt2);
			pruefe(!mTn.laufVeraltet(0) && !gleich(lauf(ox, oy, z, 0, 0), ohneGetippt), "Gegenprobe: ohne Änderungs-Meldung der Erfassung bleibt der Lauf gültig (die Meldung ist der Schutz)");
			setzeQuelle(quelle);
			// Stand: NVDA hat VOR einer Änderung im Lauf gelesen -> der Lauf ist von Anfang an veraltet; mit dem Stand von nach der Änderung nicht
			lm_setzeTextNeu(nullptr, 0); const auto ohneStand = lauf(ox, oy, z, 0, 0);
			const uint64_t vorher = lm_holeBildStand();
			const RECT wieder{ lr.left + 8, lr.top + 2, lr.left + 18, lr.top + 8 };
			mTn.schmutz(&wieder, 1, false, B, H);
			setzeListe(vorher); const auto mitAltemStand = lauf(ox, oy, z, 0, 0);
			pruefe(gleich(mitAltemStand, ohneStand) && mTn.laufVeraltet(0), "Veralten: Liste, die auf einem Stand VOR einer Änderung im Lauf gelesen wurde, ist sofort veraltet (Gelesen und Bild passen nicht zusammen)");
			setzeListe(); const auto mitNeuemStand = lauf(ox, oy, z, 0, 0);
			pruefe(gleich(mitNeuemStand, frisch), "Gegenprobe: dieselbe Liste mit dem Stand von nach der Änderung wird gezeichnet");
			// Abbild zum Stand: gemeldete Änderung, aber die Pixel sind gleich (Windows meldet auch Änderungen verdeckter Fenster) -> gültig
			{
				const uint64_t s1 = lm_holeBildStand(); mTn.vorNeuemBild(mGeraet, mKontext, mKopie);
				mTn.schmutz(&wieder, 1, false, B, H);
				setzeListe(s1); const auto mitAbbild = lauf(ox, oy, z, 0, 0);
				pruefe(gleich(mitAbbild, frisch) && !mTn.laufVeraltet(0), "Abbild zum Stand: Änderungs-Meldung im Lauf seit dem Lesen, Pixel unverändert -> der Lauf wird gezeichnet (nicht veraltet)");
				const uint64_t s2 = lm_holeBildStand(); mTn.vorNeuemBild(mGeraet, mKontext, mKopie);
				setzeQuelle(getippt); { const RECT tippen{ lr.left + 8, lr.top + 2, lr.left + 16, lr.bottom - 2 }; mTn.schmutz(&tippen, 1, false, B, H); }
				setzeListe(s2); lauf(ox, oy, z, 0, 0);
				pruefe(mTn.laufVeraltet(0), "Gegenprobe Abbild: seit dem Lesen wirklich getippt (Pixel anders als im Abbild) -> veraltet");
				setzeQuelle(quelle);
			}
			// Befund B (09.11.): während des Sammelns fragt das Add-on den Stand weiter ab (Ruhe erkennen). Mit lm_holeBildStandNur bleibt das Abbild beim Stand des Lesebeginns;
			// mit lm_holeBildStand (alter Weg) wandert es auf den neueren Stand, und der Lauf gilt trotz unveränderter Pixel als veraltet.
			for (int alterWeg = 0; alterWeg <= 1; alterWeg++) {
				const uint64_t s = lm_holeBildStand(); mTn.vorNeuemBild(mGeraet, mKontext, mKopie);   // Lesebeginn: Abbild zu s
				mTn.schmutz(&wieder, 1, false, B, H);                                                  // Schreibmarke blinkt, Pixel des Laufs gleich
				if (alterWeg) lm_holeBildStand(); else lm_holeBildStandNur();                           // Takt während des Sammelns
				mTn.vorNeuemBild(mGeraet, mKontext, mKopie);                                           // nächstes Bild der Erfassung
				mTn.schmutz(&wieder, 1, false, B, H);
				setzeListe(s); const auto bild = lauf(ox, oy, z, 0, 0);
				if (!alterWeg) pruefe(gleich(bild, frisch) && !mTn.laufVeraltet(0), "Abbild bleibt beim Lesebeginn: Stand zwischendurch nur nachgesehen (lm_holeBildStandNur) -> Lauf gezeichnet, nicht veraltet");
				else pruefe(mTn.laufVeraltet(0), "Gegenprobe: Stand zwischendurch mit lm_holeBildStand geholt -> Abbild gewandert, Lauf trotz gleicher Pixel veraltet (der Fehler vom 09.11.)");
			}
			lm_setzeTextNeu(nullptr, 0);
		}

