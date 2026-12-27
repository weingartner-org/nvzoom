# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
"""Text als Tondatei speichern (27.12.2026, Schicht Umschalt+J): der markierte Text, sonst die ganze Seite, als MP3 im Ordner Musik\\NVZoom.
Gesprochen wird mit den Stimmen von Windows, ohne Internet. Benutzt NVDA selbst eine Windows-Stimme, ist es genau diese; sonst eine in der Sprache von NVDA.
Windows schreibt zuerst eine WAV-Datei, die Maschine macht daraus MP3 (lm_wavNachMp3); geht das nicht (Windows "N"), bleibt die WAV-Datei.
Reine Logik unten geprüft: python -I tondatei.py"""

from __future__ import annotations

import os
import re
import threading

ZEICHEN_MAX = 400_000  # etwa sechs Stunden; mehr wird abgeschnitten und angesagt
STUECK = 1500  # so viele Zeichen je Auftrag an die Stimme: dazwischen lässt sich abbrechen
KBIT = 96  # Sprache, eine Spur
_ONECORE = "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech_OneCore\\Voices"
_FORMAT_44K_16_MONO = 34  # SAFT44kHz16BitMono: der MP3-Encoder von Windows nimmt 32, 44,1 und 48 kHz


def dateiStamm(titel: str) -> str:
	"""Dateiname aus dem Titel des Fensters: ohne verbotene Zeichen, höchstens 60 Zeichen."""
	t = re.sub(r'[<>:"/\\|?*\x00-\x1f\u200b-\u200f\u202a-\u202e]+', " ", titel or "")
	t = re.sub(r"\s+", " ", t)
	t = re.sub(r"(?i)( - (persönlich|personal|profil \d+|profile \d+))? [-–—] (microsoft edge|google chrome|mozilla firefox|brave|vivaldi|opera|duckduckgo|editor|notepad|word|libreoffice writer)$", "", t)  # Programmname stört im Dateinamen
	t = t.strip(" .")[:60].strip(" .")
	if not t or re.fullmatch(r"(?i)(con|prn|aux|nul|com\d|lpt\d)(\..*)?", t):
		return "Text"
	return t


def stuecke(text: str, laenge: int = STUECK) -> list[str]:
	"""Zerlegt den Text an Absätzen, sonst an Satzenden, sonst an Leerzeichen; nichts geht verloren außer Leerraum."""
	aus, rest = [], (text or "").strip()
	while len(rest) > laenge:
		kopf = rest[:laenge]
		schnitt = max(kopf.rfind("\n"), -1)
		if schnitt < laenge // 3:
			schnitt = max(kopf.rfind(z) for z in (". ", "! ", "? ", ".\n"))
			schnitt = schnitt + 1 if schnitt >= laenge // 3 else kopf.rfind(" ")
		if schnitt <= 0:
			schnitt = laenge
		aus.append(rest[:schnitt].strip())
		rest = rest[schnitt:].strip()
	if rest:
		aus.append(rest)
	return [s for s in aus if s]


def waehleStimme(liste, bevorzugt: str | None, sprache: str) -> int:
	"""liste = [(Kennung, Windows-Sprachnummern)]; Ergebnis: Stelle der Stimme. Erst NVDAs eigene, dann Sprache mit Land, dann Sprache, sonst -1 (Standard)."""
	if bevorzugt:
		for i, (kennung, _s) in enumerate(liste):
			if kennung.lower() == bevorzugt.lower():
				return i
	import locale

	voll = [n for n, name in locale.windows_locale.items() if name.lower() == sprache.lower().replace("-", "_")]
	kurz = {n & 0x3FF for n, name in locale.windows_locale.items() if name.lower().split("_")[0] == sprache.lower().replace("-", "_").split("_")[0]}
	for passt in (lambda n: n in voll, lambda n: (n & 0x3FF) in kurz):
		for i, (_k, nummern) in enumerate(liste):
			if any(passt(n) for n in nummern):
				return i
	return -1


class Auftrag:
	"""Schreibt in einem eigenen Faden. fertig(pfad | None, grund) kommt genau einmal, aus diesem Faden; grund: "" gut, "abbruch", sonst der Fehlertext."""

	def __init__(self, text: str, ordner: str, titel: str, nachMp3, fertig, stimme: str | None = None, sprache: str = "de", fortschritt=None):
		self._text, self._ordner, self._titel, self._nachMp3, self._fertig = text, ordner, titel, nachMp3, fertig
		self._wunsch, self._sprache, self._fortschritt = stimme, sprache, fortschritt
		self._stopp = threading.Event()
		self.stimmeName = ""
		self._faden = threading.Thread(target=self._lauf, name="NVZoom-Tondatei", daemon=True)

	def start(self) -> None:
		self._faden.start()

	def stopp(self) -> None:
		self._stopp.set()

	def laeuft(self) -> bool:
		return self._faden.is_alive()

	def _stimmen(self):
		import comtypes.client

		aus = []
		for quelle in (_ONECORE, "HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Speech\\Voices"):
			try:
				kategorie = comtypes.client.CreateObject("SAPI.SpObjectTokenCategory", dynamic=True)
				kategorie.SetId(quelle, False)
				alle = kategorie.EnumerateTokens()
				for i in range(alle.Count):
					t = alle.Item(i)
					nummern = [int(n, 16) for n in t.GetAttribute("Language").split(";") if n.strip()]
					aus.append((t.Id, nummern, t))
			except Exception:
				continue  # diese Sammlung gibt es hier nicht
		return aus

	def _lauf(self) -> None:
		import comtypes
		import comtypes.client

		comtypes.CoInitialize()
		pfad, grund, wav = None, "", None
		stimme = strom = alle = None
		try:
			from .lupenbild import freierPfad

			os.makedirs(self._ordner, exist_ok=True)
			stamm = dateiStamm(self._titel)
			wav = freierPfad(self._ordner, stamm + ".wav")
			stimme = comtypes.client.CreateObject("SAPI.SpVoice", dynamic=True)
			alle = self._stimmen()
			nr = waehleStimme([(k, n) for k, n, _t in alle], self._wunsch, self._sprache)
			if nr >= 0:
				stimme.Voice = alle[nr][2]
			self.stimmeName = stimme.Voice.GetDescription()
			strom = comtypes.client.CreateObject("SAPI.SpFileStream", dynamic=True)
			strom.Format.Type = _FORMAT_44K_16_MONO
			strom.Open(wav, 3, False)
			try:
				stimme.AllowAudioOutputFormatChangesOnNextSet = False
				stimme.AudioOutputStream = strom
				teile = stuecke(self._text)
				for i, teil in enumerate(teile):
					if self._stopp.is_set():
						grund = "abbruch"
						break
					stimme.Speak(teil, 16)  # 16 = Text, kein XML
					if self._fortschritt:
						self._fortschritt((i + 1) / len(teile))
			finally:
				strom.Close()
			if not grund:
				mp3 = freierPfad(self._ordner, stamm + ".mp3")
				if self._nachMp3(wav, mp3) and os.path.isfile(mp3) and os.path.getsize(mp3) > 0:
					pfad = mp3
				else:
					pfad, wav = wav, None  # die WAV-Datei bleibt
					if os.path.isfile(mp3):
						os.remove(mp3)
		except Exception as e:
			grund = repr(e)
		finally:
			stimme = strom = alle = None
			if wav and os.path.isfile(wav):
				try:
					os.remove(wav)
				except OSError:
					pass
			try:
				comtypes.CoUninitialize()
			finally:
				self._fertig(pfad, grund)


def _selbstpruefung() -> None:
	assert dateiStamm('Haus: "Tür" / a|b?.txt - Editor') == "Haus Tür a b .txt"
	assert dateiStamm("Der Wald - Persönlich - Microsoft\u200b Edge") == dateiStamm("Der Wald — Mozilla Firefox") == dateiStamm("Der Wald") == "Der Wald" and dateiStamm("Editor") == "Editor"
	assert dateiStamm("") == dateiStamm("con") == dateiStamm(" .. ") == "Text" and len(dateiStamm("x" * 200)) == 60
	assert stuecke("") == [] and stuecke(" eins ") == ["eins"]
	t = "Das ist ein Satz. " * 500
	s = stuecke(t)
	assert all(len(x) <= STUECK for x in s) and "".join("".join(x.split()) for x in s) == "".join(t.split()) and all(x.endswith(".") for x in s)
	assert [len(x) for x in stuecke("y" * 3100)] == [1500, 1500, 100]
	L = [("HK\\en", [0x409]), ("HK\\de", [0x407]), ("HK\\at", [0xC07])]
	assert waehleStimme(L, "hk\\EN", "de_DE") == 0 and waehleStimme(L, None, "de_AT") == 2 and waehleStimme(L, "fehlt", "de") == 1
	assert waehleStimme(L, None, "fr_FR") == -1 and waehleStimme([], None, "de") == -1
	print("tondatei.py: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
