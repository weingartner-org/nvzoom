"""Sprachbefehle (27.12.2026): feste Wörter steuern die Lupe. Erkennung mit der Spracherkennung von Windows (SAPI 5), ohne Internet; nichts wird gespeichert.
Das Mikrofon ist nur offen, solange `Zuhoerer` läuft: nach der Taste höchstens `DAUER` Sekunden, bis zum ersten erkannten Befehl. Ab Werk aus.
Reine Logik und Erkennung; was ein Befehl tut, steht im Add-on (Name der Aktion = script_<aktion>, "zoom:<n>" = feste Vergrößerung)."""

import threading

DAUER = 6.0  # Sekunden, die nach der Taste zugehört wird
SICHER = (0.40, 0.60)  # Deutsch, Englisch: ab dieser Sicherheit (0..1) gilt ein Befehl; gemessen mit probe/windows/sprachbefehle-test.py

# Aktion -> (deutsche Wörter, englische Wörter); das erste Wort steht in der Hilfe
BEFEHLE: dict[str, tuple[tuple[str, ...], tuple[str, ...]]] = {
	"zoomHoeher": (("größer", "vergrößern"), ("bigger", "zoom in")),
	"zoomNiedriger": (("kleiner", "verkleinern"), ("smaller", "zoom out")),
	"zoomUmschalten": (("ohne Vergrößerung", "normale Größe"), ("no magnification", "normal size")),
	"lupeAn": (("Lupe an", "Lupe einschalten"), ("magnifier on", "turn on magnifier")),
	"lupeAus": (("Lupe aus", "Lupe ausschalten"), ("magnifier off", "turn off magnifier")),
	"smartUmschalten": (("Farben umkehren", "Farben invertieren"), ("invert colors", "invert colours")),
	"naechsterFilter": (("nächste Farbe", "Farbe wechseln"), ("next color", "change color")),
	"zeigerFinden": (("Maus finden", "wo ist die Maus"), ("find mouse", "where is the mouse")),
	"zeigerGroesse": (("Mauszeiger Größe",), ("pointer size",)),
	"teilenUmschalten": (("Bildschirm teilen",), ("split screen",)),
	"programmHinueber": (("anderer Bildschirm",), ("other screen",)),
	"uebersichtUmschalten": (("Übersicht",), ("overview",)),
	"einfrierenUmschalten": (("Bild einfrieren",), ("freeze picture", "freeze image")),
	"fokusRahmenUmschalten": (("Rahmen umschalten",), ("toggle frame",)),
	"mitteSpringen": (("zur Mitte",), ("go to center",)),
	"verschiebenHoch": (("nach oben",), ("move up",)),
	"verschiebenRunter": (("nach unten",), ("move down",)),
	"verschiebenLinks": (("nach links",), ("move left",)),
	"verschiebenRechts": (("nach rechts",), ("move right",)),
	"mitlesenSchreibmarke": (("vorlesen",), ("read aloud",)),
	"kamera": (("Kamera",), ("camera",)),
	"bedienfenster": (("Bedienfenster",), ("control window",)),
	"status": (("Status ansagen",), ("say status",)),
	"sprachHilfe": (("Hilfe", "welche Befehle"), ("help", "which commands")),
	"zoom:2": (("Zoom zwei",), ("zoom two",)),
	"zoom:3": (("Zoom drei",), ("zoom three",)),
	"zoom:4": (("Zoom vier",), ("zoom four",)),
	"zoom:6": (("Zoom sechs",), ("zoom six",)),
	"zoom:8": (("Zoom acht",), ("zoom eight",)),
	"zoom:10": (("Zoom zehn",), ("zoom ten",)),
	"zoom:16": (("Zoom sechzehn",), ("zoom sixteen",)),
}

# Fangen auf, was kein Befehl ist: ohne sie nimmt die Erkennung bei Lärm oder ähnlichen Wörtern den nächstbesten Befehl
FUELLER = (
	("klein", "kleines", "groß", "Maus", "Lupe", "Farbe", "Farben", "Bildschirm", "Zoom", "Bild", "Rahmen", "Hause", "nach Hause", "oben", "unten", "links", "rechts", "Mitte", "ja", "nein", "bitte", "danke",
		"guten Morgen", "und", "was", "wie", "wo", "hier", "heute", "morgen", "gut", "ich", "du", "das", "wir", "hilfst du", "sag mal", "komm", "warte", "ach so", "genau", "Pause", "Schule", "lesen", "laut"),
	("big", "small", "mouse", "magnifier", "color", "colors", "screen", "zoom", "picture", "frame", "move", "go", "go home", "up", "down", "left", "right", "center", "yes", "no", "please", "thank you", "good morning",
		"and", "what", "how", "where", "here", "today", "good", "I", "you", "we", "that", "helpful", "come on", "wait", "exactly", "break", "school", "read", "loud", "open", "book", "size", "control", "status"),
)


def saetze(deutsch: bool) -> list[tuple[str, str]]:
	"""(gesprochene Wörter, Aktion)"""
	return [(w, aktion) for aktion, beide in BEFEHLE.items() for w in beide[0 if deutsch else 1]]


def hilfeWoerter(deutsch: bool) -> list[str]:
	return [beide[0 if deutsch else 1][0] for beide in BEFEHLE.values()]


def _speechLib():
	from comInterfaces import SpeechLib
	return SpeechLib


def erkennerListe(deutsch: bool) -> list:
	"""Installierte Erkenner von Windows für die Sprache (Token), der des Windows-Gebiets zuerst; leer = nicht installiert."""
	import comtypes.client
	alle = comtypes.client.CreateObject("SAPI.SpInprocRecognizer").GetRecognizers()
	aus = []
	for i in range(alle.Count):
		t = alle.Item(i)
		for teil in t.GetAttribute("Language").split(";"):
			try:
				if int(teil, 16) & 0x3FF == (7 if deutsch else 9):
					aus.append(t)
					break
			except ValueError:
				pass
	return aus


def _nachrichten() -> None:
	"""Fensternachrichten dieses Fadens verteilen: SAPI meldet Ereignisse über ein verstecktes Fenster (comtypes PumpEvents verteilt diese nicht)."""
	import ctypes
	from ctypes import wintypes
	u, m = ctypes.WinDLL("user32"), wintypes.MSG()
	while u.PeekMessageW(ctypes.byref(m), None, 0, 0, 1):
		u.TranslateMessage(ctypes.byref(m))
		u.DispatchMessageW(ctypes.byref(m))


class _Ereignisse:
	"""Empfänger der SAPI-Ereignisse (Namen gibt SAPI vor)."""

	def __init__(self, ziel):
		self.ziel = ziel

	def _ISpeechRecoContextEvents_Recognition(self, _strom, _stelle, _art, ergebnis):
		self.ziel._erkannt(ergebnis)

	def _ISpeechRecoContextEvents_FalseRecognition(self, _strom, _stelle, _ergebnis):
		self.ziel.unklar += 1

	def _ISpeechRecoContextEvents_EndStream(self, *_a):
		self.ziel._stromEnde = True


class Zuhoerer:
	"""Hört in einem eigenen Faden zu. fertig(aktion | None, grund) kommt genau einmal, aus diesem Faden; grund: "" verstanden, "nichts", "unklar", "abbruch",
	"keineSprache", "keinMikrofon", sonst der Fehlertext."""

	def __init__(self, deutsch: bool, fertig, dauer: float = DAUER, datei: str | None = None, bereit=None):
		self._deutsch, self._fertig, self._dauer, self._datei, self._bereit = deutsch, fertig, dauer, datei, bereit
		self._stopp = threading.Event()
		self._aktion = None
		self._stromEnde = False
		self.unklar = 0
		self.alle: list[tuple[str, float]] = []  # für den Test: (Wörter, Sicherheit)
		self._faden = threading.Thread(target=self._lauf, name="NVZoom-Sprachbefehle", daemon=True)

	def start(self) -> None:
		self._faden.start()

	def stopp(self) -> None:
		self._stopp.set()

	def laeuft(self) -> bool:
		return self._faden.is_alive()

	def _erkannt(self, ergebnis) -> None:
		SL = _speechLib()
		info = ergebnis.QueryInterface(SL.ISpeechRecoResult).PhraseInfo
		text = info.GetText()
		werte = [float(info.Elements.Item(i).EngineConfidence) for i in range(info.Elements.Count)]
		wert = sum(werte) / len(werte)
		self.alle.append((text, wert))
		if text in self._tafel and wert >= SICHER[0 if self._deutsch else 1] and self._aktion is None:
			self._aktion = self._tafel[text]
		else:
			self.unklar += 1

	def _lauf(self) -> None:
		import time

		import comtypes
		import comtypes.client
		comtypes.CoInitialize()
		aktion, grund = None, ""
		erkenner = zusammenhang = grammatik = verbindung = None
		try:
			token = erkennerListe(self._deutsch)
			if not token:
				grund = "keineSprache"
				return
			SL = _speechLib()
			erkenner = comtypes.client.CreateObject("SAPI.SpInprocRecognizer", interface=SL.ISpeechRecognizer)
			erkenner.Recognizer = token[0]
			if self._datei:
				strom = comtypes.client.CreateObject("SAPI.SpFileStream", interface=SL.ISpeechFileStream)
				strom.Open(self._datei)
				erkenner.AudioInputStream = strom
			else:
				eingaenge = erkenner.GetAudioInputs()
				if not eingaenge.Count:
					grund = "keinMikrofon"
					return
				erkenner.AudioInput = eingaenge.Item(0)
			zusammenhang = erkenner.CreateRecoContext()
			verbindung = comtypes.client.GetEvents(zusammenhang, _Ereignisse(self), interface=SL._ISpeechRecoContextEvents)
			grammatik = zusammenhang.CreateGrammar(0)
			regel = grammatik.Rules.Add("befehle", 1 | 32, 1)  # oberste Regel, zur Laufzeit gebaut
			self._tafel = {}
			for nr, (woerter, was) in enumerate(saetze(self._deutsch), 1):
				regel.InitialState.AddWordTransition(None, woerter, " ", 1, woerter, nr, nr, 1.0)
				self._tafel[woerter] = was
			for woerter in FUELLER[0 if self._deutsch else 1]:
				regel.InitialState.AddWordTransition(None, woerter, " ", 1, "", 0, 0, 1.0)
			grammatik.Rules.Commit()
			grammatik.CmdSetRuleState("befehle", 1)
			if self._bereit:
				self._bereit()
			ende = time.monotonic() + self._dauer
			while self._aktion is None and not self._stopp.is_set() and not self._stromEnde and time.monotonic() < ende:
				_nachrichten()
				time.sleep(0.02)
			aktion = self._aktion
			grund = "" if aktion else "abbruch" if self._stopp.is_set() else "unklar" if self.unklar else "nichts"
		except Exception as e:
			grund = repr(e)
		finally:
			try:
				if grammatik is not None:
					grammatik.CmdSetRuleState("befehle", 0)
				if erkenner is not None:
					erkenner.State = 0  # Mikrofon zu, bevor irgendetwas anderes geschieht
			except Exception:
				pass
			verbindung = grammatik = zusammenhang = erkenner = None
			try:
				comtypes.CoUninitialize()
			finally:
				self._fertig(aktion, grund)


def _selbstpruefung() -> None:
	for deutsch in (True, False):
		w = [s.lower() for s, _a in saetze(deutsch)]
		assert len(w) == len(set(w)), "Wort doppelt"
		assert not set(w) & {f.lower() for f in FUELLER[0 if deutsch else 1]}, "Füllwort ist ein Befehl"
		assert len(hilfeWoerter(deutsch)) == len(BEFEHLE)
	assert all(a.count(":") <= 1 for a in BEFEHLE)
	print("sprachbefehle: alles gut")


if __name__ == "__main__":
	_selbstpruefung()
