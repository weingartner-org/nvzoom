# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Textansicht (wie ZoomTexts Textansicht "Prompter" und "Ticker"): der Text eines Dokuments oder der Zwischenablage in großer Schrift.
#
# Prompter: Zeilen umgebrochen, das gesprochene Wort ist hervorgehoben, das Fenster rollt mit. Ticker: eine Zeile läuft von rechts nach links.
# Vorgelesen wird mit der Mitlesen-Mechanik (mitlesen.py, Listenmodus mit Rückruf je Wort). Hier steht die Steuerung (Pause, Sprünge, Schriftgröße)
# und die reine Rechenlogik; das Fenster selbst (wx) steht in textansichtfenster.py und wird erst beim Öffnen geladen.
# Reine Logik wird unten geprüft:  python -I textansicht.py

from __future__ import annotations

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

# ---------- Einstellungen ----------

# Namen (deutsch = Schlüssel); zur Anzeige mit _() übersetzen
ART_NAMEN = (N_("Prompter (Zeilen mit Hervorhebung)"), N_("Ticker (eine Zeile läuft)"))
ART_PROMPTER, ART_TICKER = 0, 1
PLATZ_NAMEN = (N_("Vollbild"), N_("Untere Hälfte des Bildschirms"))
PLATZ_VOLL, PLATZ_UNTEN = 0, 1
GROESSE_MIN, GROESSE_MAX, GROESSE_STANDARD, GROESSE_SCHRITT = 24, 96, 48, 4
SCHRIFTEN = ("Arial", "Segoe UI", "Verdana", "Tahoma", "Atkinson Hyperlegible")
TEXT_MAX = 200000  # so viele Zeichen höchstens (längerer Text wird abgeschnitten)
TICKER_MAX = 30000  # Zeichen der Ticker-Zeile (die Zeile wird für die Anzeige gemessen)
NEUSTART_MAX = 6  # so oft darf eine fremde Sprachunterbrechung in NEUSTART_FENSTER_S Sekunden zum Neustart führen, dann bleibt es bei "Pause"
NEUSTART_FENSTER_S = 10.0
NEUSTART_WARTEN_MS = 350
START_WARTEN_MS = 900  # so lange nach dem Öffnen des Fensters beginnt die Sprache (NVDA sagt erst den Fenstertitel)

CONFSPEC = {
	# Textansicht (textansicht.py): Art 0 Prompter / 1 Ticker, Platz 0 Vollbild / 1 untere Hälfte, Schrift, Größe in Punkt, Farbpaar (Name wie bei der Lesezeile)
	"textansichtArt": "integer(min=0, max=1, default=0)",
	"textansichtPlatz": "integer(min=0, max=1, default=0)",
	"textansichtSchrift": "string(default=\"Arial\")",
	"textansichtGroesse": "integer(min=24, max=96, default=48)",
	"textansichtFarbpaar": "string(default=\"Gelb auf Schwarz\")",
	"textansichtVorlesen": "boolean(default=True)",
	# Hintergrundleser (hintergrundleser.py): Zwischenablage in der Textansicht zeigen (sonst nur Sprache); zusätzlich als Audiodatei speichern (Windows-SAPI)
	"zwischenablageAnzeigen": "boolean(default=True)",
	"zwischenablageAudiodatei": "boolean(default=False)",
}


def artBegrenze(wert) -> int:
	try:
		return ART_TICKER if int(wert) == ART_TICKER else ART_PROMPTER
	except (TypeError, ValueError):
		return ART_PROMPTER


def platzBegrenze(wert) -> int:
	try:
		return PLATZ_UNTEN if int(wert) == PLATZ_UNTEN else PLATZ_VOLL
	except (TypeError, ValueError):
		return PLATZ_VOLL


def groesseBegrenze(wert) -> int:
	try:
		return max(GROESSE_MIN, min(GROESSE_MAX, int(wert)))
	except (TypeError, ValueError):
		return GROESSE_STANDARD


def groesseSchritt(groesse, richtung: int) -> int:
	"""Eine Stufe größer (richtung > 0) oder kleiner (< 0), in Schritten von 4 Punkt und innerhalb von 24 bis 96."""
	return groesseBegrenze(groesseBegrenze(groesse) + (GROESSE_SCHRITT if richtung > 0 else -GROESSE_SCHRITT))


def schriftListe(aktuell: str = "") -> list[str]:
	liste = list(SCHRIFTEN)
	if aktuell and aktuell not in liste:
		liste.append(aktuell)
	return liste


# ---------- Text und Wörter ----------


def normalisiereText(text) -> str:
	"""Einheitliche Zeilenenden (\\n; das Textfeld von Windows zählt \\r\\n als ein Zeichen), harte Leerzeichen und Steuerzeichen weg, am Ende gekürzt."""
	if not isinstance(text, str):
		return ""
	text = text.replace("\r\n", "\n").replace("\r", "\n").replace(" ", " ").replace(" ", "\n").replace(" ", "\n")
	text = "".join(c for c in text if c == "\n" or c == "\t" or ord(c) >= 32)
	return text.strip()[:TEXT_MAX]


def utf16Positionen(text: str, woerter) -> list[tuple[int, int]]:
	"""Anfang und Ende jedes Worts in UTF-16-Einheiten (so zählt das Textfeld von Windows; Zeichen außerhalb der Grundebene zählen doppelt).
	woerter: Folge von Objekten mit start, ende (Versatz im Python-Text, aufsteigend)."""
	aus = []
	zusatz = 0  # bisher gezählte Zusatzeinheiten
	i = 0
	for w in woerter:
		while i < w.start:
			if ord(text[i]) > 0xFFFF:
				zusatz += 1
			i += 1
		a = w.start + zusatz
		z2 = zusatz
		j = i
		while j < w.ende:
			if ord(text[j]) > 0xFFFF:
				z2 += 1
			j += 1
		aus.append((a, w.ende + z2))
		i, zusatz = j, z2
	return aus


def tickerZeile(woerter) -> tuple[str, list[tuple[int, int]]]:
	"""Die Ticker-Zeile (Wörter mit einem Leerzeichen verbunden, höchstens TICKER_MAX Zeichen) und Anfang/Ende jedes Worts darin.
	Wörter, die nicht mehr hineinpassen, fehlen in der Liste (sie sind nur im Prompter und in der Sprache)."""
	teile: list[str] = []
	spannen: list[tuple[int, int]] = []
	pos = 0
	for w in woerter:
		t = w.text
		if pos + len(t) > TICKER_MAX:
			break
		spannen.append((pos, pos + len(t)))
		teile.append(t)
		pos += len(t) + 1
	return " ".join(teile), spannen


def tickerZiel(wortLinks: float, fensterBreite: float, anteil: float = 0.3) -> float:
	"""Wie weit die Zeile nach links geschoben sein soll, damit das Wort bei `anteil` der Fensterbreite steht (nie weniger als 0)."""
	return max(0.0, wortLinks - fensterBreite * anteil)


def tickerSchritt(aktuell: float, ziel: float, faktor: float = 0.2) -> float:
	"""Ein Schritt der sanften Bewegung zum Ziel; die letzten Pixel springt sie."""
	d = ziel - aktuell
	if abs(d) < 1.0:
		return ziel
	return aktuell + d * faktor


def sichtbareZeichen(rechteKanten, links: float, rechts: float) -> tuple[int, int]:
	"""Welche Zeichen (von, bis) der Zeile sind zwischen den Pixeln links und rechts zu sehen? rechteKanten[k] = rechte Kante des Zeichens k."""
	import bisect

	n = len(rechteKanten)
	if n == 0:
		return 0, 0
	a = bisect.bisect_right(rechteKanten, links)
	b = bisect.bisect_left(rechteKanten, rechts) + 1
	return max(0, a - 1), min(n, b + 1)


def fensterRechteck(bildschirm, platz: int) -> tuple[int, int, int, int]:
	"""Rechteck (links, oben, breite, hoehe) der Textansicht auf dem Bildschirm (links, oben, rechts, unten): ganz oder untere Hälfte."""
	l, o, r, u = (int(v) for v in bildschirm)
	b, h = r - l, u - o
	if platzBegrenze(platz) == PLATZ_UNTEN:
		return (l, o + h // 2, b, h - h // 2)
	return (l, o, b, h)


def farbeHex(farbe: int) -> str:
	return f"#{farbe & 0xFFFFFF:06X}"


# ---------- Die Steuerung (NVDA, nur im laufenden NVDA) ----------


def _log():
	from logHandler import log

	return log


class Textansicht:
	"""Eine Textansicht (höchstens eine zugleich). Gehört zum GlobalPlugin (plugin._textansicht)."""

	def __init__(self, plugin) -> None:
		self._p = plugin
		self._fenster = None
		self._woerter = []
		self._saetze: list[int] = []
		self._index = 0  # das Wort, das zuletzt gesprochen bzw. angezeigt wurde
		self._soll = "aus"  # "spricht", "pause" oder "aus" (ohne Vorlesen)
		self._befehl = 0  # zählt jede Eingabe des Nutzers: ein geplanter Neustart nach fremdem Abbruch gilt nur, wenn dazwischen nichts kam
		self._neustarts: list[float] = []
		self._geschlossen = True
		self._text = ""

	@property
	def offen(self) -> bool:
		return self._fenster is not None and not self._geschlossen

	# --- Öffnen und Schließen ---

	def zeige(self, text, vorlesen: bool = True, ab: int = 0) -> bool:
		"""Text in der Textansicht zeigen (und vorlesen). False, wenn kein Text da ist."""
		import config
		import ui
		import wx

		from . import logik, mitlesen

		text = normalisiereText(text)
		woerter = mitlesen.zerlegeWoerter(text)
		if not woerter:
			ui.message(_("Kein Text zum Anzeigen"))
			return False
		self.schliessen(leise=True)
		einst = config.conf["nvZoom"]
		paar = logik.farbpaarNachName(str(einst["lesezeileFarbpaar"]))  # Farbpaar und Schrift wie die Lesezeile
		try:
			from . import textansichtfenster

			self._woerter = woerter
			self._saetze = mitlesen.satzNummern(woerter)
			self._text = text
			self._index = max(0, min(int(ab), len(woerter) - 1))
			self._geschlossen = False
			self._soll = "spricht" if vorlesen else "aus"
			self._befehl += 1
			self._neustarts = []
			self._fenster = textansichtfenster.TextFenster(
				self, text, woerter, utf16Positionen(text, woerter), tickerZeile(woerter),
				art=artBegrenze(einst["textansichtArt"]), platz=platzBegrenze(einst["textansichtPlatz"]),
				schrift=str(einst["lesezeileSchrift"]), groesse=groesseBegrenze(einst["textansichtGroesse"]),
				schriftFarbe=farbeHex(paar.schrift), grundFarbe=farbeHex(paar.grund), markeFarbe=farbeHex(paar.marke), mitSprache=vorlesen,
			)
			self._fenster.zeigen()
			self._fenster.zeigeWort(self._index)
			self._lupeEinfach(True)
		except Exception:
			_log().error("NVZoom: Textansicht nicht geöffnet", exc_info=True)
			self._geschlossen = True
			self._fenster = None
			ui.message(_("Die Textansicht konnte nicht geöffnet werden"))
			return False
		if vorlesen:
			wx.CallLater(START_WARTEN_MS, self._starteSprache, self._befehl, self._index)
		return True

	def schliessen(self, leise: bool = False) -> None:
		"""Fenster zu, Sprache aus. Sicher mehrfach aufrufbar."""
		fenster, self._fenster = self._fenster, None
		war = not self._geschlossen
		self._geschlossen = True
		self._soll = "aus"
		self._befehl += 1
		try:
			if self._p._mitleser.listeAktiv or self._p._mitleser.pausiert:
				self._p._mitleser.stoppe(ansagen=True, grund="ersetzt")
		except Exception:
			_log().debugWarning("NVZoom: Vorlesen beim Schließen der Textansicht nicht beendet", exc_info=True)
		if fenster is not None:
			try:
				fenster.endgueltig = True
				fenster.Close()
			except Exception:
				_log().debugWarning("NVZoom: Fenster der Textansicht nicht geschlossen", exc_info=True)
		if war:
			self._lupeEinfach(False)
		if war and not leise:
			import ui

			ui.message(_("Textansicht geschlossen"))

	def _lupeEinfach(self, an: bool) -> None:
		"""Solange die Textansicht offen ist, zeigt die Lupe 1-fach: die große Schrift wurde sonst noch einmal vergrößert und lief über den
		Rand (Volltest 27.10.; ZoomText zeigt seine Textansicht auch unvergrößert). Die Einstellung "zoom" bleibt unverändert."""
		try:
			p = self._p
			if p._dll is not None and p._laeuft():
				p._dll.lm_setzeZoom(1.0 if an else float(p._einstellungen["zoom"]))
		except Exception:
			_log().debugWarning("NVZoom: Zoom für die Textansicht nicht umgestellt", exc_info=True)

	# --- Sprache ---

	def _starteSprache(self, befehl: int, ab: int) -> None:
		if self._geschlossen or befehl != self._befehl or self._soll != "spricht":
			return
		liste = [(w.text, None) for w in self._woerter]
		ok = self._p._mitleser.starteListe(
			liste, ab=ab, beiWort=self._beiWort, beiEnde=self._beiEnde, beiAbbruch=self._beiAbbruch,
			tolerant=True, marke=False, folgen=False,
		)
		if not ok:
			self._soll = "pause"
			self._zeigeStatus(_("Pause"))

	def _beiWort(self, nummer: int) -> None:
		if self._geschlossen:
			return
		self._index = nummer
		if self._fenster is not None:
			self._fenster.zeigeWort(nummer)

	def _beiEnde(self, grund: str) -> None:
		if self._geschlossen:
			return
		if grund == "ende":
			self._soll = "aus"
			self._zeigeStatus(_("Ende des Textes"))
		elif grund == "gestoppt":  # z. B. mit der Taste D beendet
			self._soll = "pause"
			self._zeigeStatus(_("Pause"))

	def _beiAbbruch(self) -> None:
		"""NVDA hat die Sprache abgebrochen, ohne dass wir es waren (Taste im Fenster, Ansage). Kurz warten; kam keine Eingabe, geht es am Wort weiter."""
		if self._geschlossen or self._soll != "spricht":
			return
		import wx

		wx.CallLater(NEUSTART_WARTEN_MS, self._nachAbbruch, self._befehl)

	def _nachAbbruch(self, befehl: int) -> None:
		import time

		import ui

		if self._geschlossen or befehl != self._befehl or self._soll != "spricht":
			return
		jetzt = time.monotonic()
		self._neustarts = [t for t in self._neustarts if jetzt - t < NEUSTART_FENSTER_S] + [jetzt]
		if len(self._neustarts) > NEUSTART_MAX:  # etwas bricht dauernd ab: nicht in einer Schleife weitermachen
			self._soll = "pause"
			self._zeigeStatus(_("Pause"))
			ui.message(_("Vorlesen angehalten. Leertaste setzt es fort."))
			return
		self._p._mitleser.springeListe(max(self._index, self._p._mitleser.letztesWort))

	def _zeigeStatus(self, text: str) -> None:
		if self._fenster is not None:
			self._fenster.zeigeStatus(text)

	# --- Eingaben aus dem Fenster ---

	def leertaste(self) -> None:
		import ui

		self._befehl += 1
		m = self._p._mitleser
		if self._soll == "spricht":
			self._soll = "pause"
			m.pausiere()
			self._zeigeStatus(_("Pause"))
			ui.message(_("Pause"))
		elif self._soll == "pause":
			self._soll = "spricht"
			self._zeigeStatus(_("Liest"))
			if m.listeAktiv or m.pausiert:
				m.springeListe(self._index)
			else:
				self._starteSprache(self._befehl, self._index)
		else:  # ohne Vorlesen: der Ticker läuft oder steht
			if self._fenster is not None:
				ui.message(_("Weiter") if self._fenster.tickerUmschalten() else _("Pause"))

	def _springe(self, index: int) -> None:
		import ui

		self._befehl += 1
		index = max(0, min(int(index), len(self._woerter) - 1))
		self._index = index
		if self._fenster is not None:
			self._fenster.zeigeWort(index)
		if self._soll == "spricht":
			self._p._mitleser.springeListe(index)
		else:  # Pause oder ohne Vorlesen: das Wort nur nennen
			ui.message(self._woerter[index].text)

	def wortVor(self) -> None:
		self._springe(self._index + 1)

	def wortZurueck(self) -> None:
		self._springe(self._index - 1)

	def satzVor(self) -> None:
		from . import mitlesen

		self._springe(mitlesen.naechsterSatzStart(self._saetze, self._index))

	def satzZurueck(self) -> None:
		from . import mitlesen

		self._springe(mitlesen.vorigerSatzStart(self._saetze, self._index))

	def groesser(self) -> None:
		self._groesse(1)

	def kleiner(self) -> None:
		self._groesse(-1)

	def _groesse(self, richtung: int) -> None:
		import config
		import ui

		einst = config.conf["nvZoom"]
		neu = groesseSchritt(einst["textansichtGroesse"], richtung)
		if neu == groesseBegrenze(einst["textansichtGroesse"]):
			ui.message(_("{groesse} Punkt, das ist die Grenze").format(groesse=neu))
			return
		einst["textansichtGroesse"] = neu
		if self._fenster is not None:
			self._fenster.setzeGroesse(neu, self._index)
		ui.message(_("{groesse} Punkt").format(groesse=neu))

	def hilfe(self) -> None:
		import ui

		ui.message(_("Leertaste: Pause und weiter. Pfeil links und rechts: ein Wort zurück und vor. Pfeil hoch und runter: ein Satz zurück und vor. "
			"Plus und Minus: Schriftgröße. Escape: schließen."))

	def aufraeumen(self) -> None:
		self.schliessen(leise=True)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	from collections import namedtuple

	W = namedtuple("W", "start ende text")
	# Einstellungen
	assert [artBegrenze(x) for x in (0, 1, 5, "x", None)] == [0, 1, 0, 0, 0] and [platzBegrenze(x) for x in (0, 1, 7, None)] == [0, 1, 0, 0]
	assert groesseBegrenze(10) == 24 and groesseBegrenze(200) == 96 and groesseBegrenze("x") == 48 and groesseBegrenze(60) == 60
	assert groesseSchritt(48, 1) == 52 and groesseSchritt(48, -1) == 44 and groesseSchritt(96, 1) == 96 and groesseSchritt(24, -1) == 24 and groesseSchritt(94, 1) == 96
	assert schriftListe("Arial") == list(SCHRIFTEN) and schriftListe("Comic")[-1] == "Comic" and len(schriftListe("Comic")) == len(SCHRIFTEN) + 1
	for schluessel, spec in CONFSPEC.items():
		assert spec.split("(")[0] in ("integer", "string", "boolean") and "default=" in spec, schluessel
	# Text
	assert normalisiereText("a\r\nb\rc d\x00e f ") == "a\nb\nc de\nf" and normalisiereText(None) == "" and normalisiereText("  \n ") == ""
	assert len(normalisiereText("x" * (TEXT_MAX + 5))) == TEXT_MAX
	# UTF-16: ein Zeichen außerhalb der Grundebene zählt doppelt
	t = "ab \U0001F600 cd"
	ws = [W(0, 2, "ab"), W(3, 4, "\U0001F600"), W(5, 7, "cd")]
	assert utf16Positionen(t, ws) == [(0, 2), (3, 5), (6, 8)], utf16Positionen(t, ws)
	assert utf16Positionen("hallo welt", [W(0, 5, "hallo"), W(6, 10, "welt")]) == [(0, 5), (6, 10)] and utf16Positionen("", []) == []
	# Ticker-Zeile
	zeile, spannen = tickerZeile([W(0, 2, "ab"), W(3, 6, "cde"), W(7, 8, "f")])
	assert zeile == "ab cde f" and spannen == [(0, 2), (3, 6), (7, 8)] and all(zeile[a:b] == w for (a, b), w in zip(spannen, ("ab", "cde", "f")))
	lang = [W(0, 1000, "x" * 1000)] * 40
	z2, s2 = tickerZeile(lang)
	assert len(s2) == 29 and len(z2) <= TICKER_MAX, (len(s2), len(z2))
	assert tickerZeile([]) == ("", [])
	# Ticker-Bewegung
	assert tickerZiel(1000, 1920) == 1000 - 576 and tickerZiel(100, 1920) == 0.0
	assert tickerSchritt(0, 100) == 20.0 and tickerSchritt(99.5, 100) == 100 and tickerSchritt(100, 0) == 80.0
	x = 0.0
	for _i in range(60):
		x = tickerSchritt(x, 500.0)
	assert x == 500.0, x  # erreicht das Ziel
	kanten = [10, 20, 30, 40, 50, 60]
	assert sichtbareZeichen(kanten, 25, 45) == (1, 6) and sichtbareZeichen([], 0, 10) == (0, 0) and sichtbareZeichen(kanten, 0, 1000) == (0, 6)
	# Fensterlage
	assert fensterRechteck((0, 0, 3840, 2160), PLATZ_VOLL) == (0, 0, 3840, 2160) and fensterRechteck((0, 0, 3840, 2160), PLATZ_UNTEN) == (0, 1080, 3840, 1080)
	assert fensterRechteck((-1920, 0, 0, 1081), 1) == (-1920, 540, 1920, 541) and farbeHex(0xFFEB3B) == "#FFEB3B" and farbeHex(5) == "#000005"
	print("textansicht.py: alle Prüfungen bestanden")
