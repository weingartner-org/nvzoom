# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Suchtreffer groß zeigen (28.12.2026): kein eigenes Suchfenster. NVDAs Suche (NVDA+Strg+F, NVDA+F3, NVDA+Umschalt+F3) bleibt, wie sie ist. Findet sie
# etwas, kommt die Stelle in die Mitte der Lupe und bekommt die Wort-Marke. Die Schreibmarke steht dann schon dort: Mitlesen (NVDA+Z, D) liest von da weiter.
# Dafür wird CursorManager.doFindText umhüllt (NVDA meldet einen Treffer sonst nirgends) und beim Beenden zurückgegeben. Selbstprüfung: python -I suchtreffer.py
import re

ABSTAND_MS = 150  # Browser rollen erst nach dem Setzen der Schreibmarke zum Treffer: so oft nachsehen
VERSUCHE = 12
BLEIBT_MS = 400  # solange die Marke steht: ist die Schreibmarke noch dort, hat sich die Seite bewegt?


def gleicherText(gelesen, gesucht) -> bool:
	"""Steht an der Schreibmarke wirklich der gesuchte Text? Groß und klein sowie Zwischenräume zählen nicht (NVDA sucht genauso)."""
	def n(t):
		return re.sub(r"\s+", " ", (t or "").replace("\xa0", " ")).strip().casefold()
	return bool(n(gesucht)) and n(gelesen) == n(gesucht)


def ruhig(vorher, jetzt, toleranz: int = 2) -> bool:
	"""Liegt das Rechteck noch dort, wo es beim letzten Nachsehen lag? Dann hat die Seite fertig gerollt."""
	return vorher is not None and jetzt is not None and all(abs(a - b) <= toleranz for a, b in zip(vorher, jetzt))


def _log():
	from logHandler import log
	return log


class Suchtreffer:
	def __init__(self, plugin) -> None:
		self._plugin = plugin
		self._alt = None
		self._lauf = 0
		self._marke = False
		self.letzter = {}  # für Tests

	def anmelden(self) -> None:
		import cursorManager

		klasse = cursorManager.CursorManager
		alt = klasse.doFindText
		ich = self

		def doFindText(selbst, text, *args, **kwargs):
			ergebnis = alt(selbst, text, *args, **kwargs)
			try:
				ich._gesucht(selbst, text)
			except Exception:
				_log().debugWarning("NVZoom: Suchtreffer nicht gezeigt", exc_info=True)
			return ergebnis
		self._alt, self._neu = alt, doFindText
		klasse.doFindText = doFindText

	def abmelden(self) -> None:
		self._lauf += 1
		self._wegMarke()
		if self._alt is not None:
			import cursorManager

			if cursorManager.CursorManager.doFindText is self._neu:  # hat ein anderes Add-on danach umhüllt, bleibt die Kette ganz
				cursorManager.CursorManager.doFindText = self._alt
			self._alt = None

	def _gesucht(self, dokument, text) -> None:
		if not text or self._plugin._dll is None or not self._plugin._laeuft():
			return
		self._lauf += 1
		if self._marke:
			self._wegMarke()
		import wx

		wx.CallLater(ABSTAND_MS, self._suche, self._lauf, dokument, text, None, 0)

	def _stelle(self, dokument, text):
		"""Der Treffer an der Schreibmarke als TextInfo; None, wenn dort etwas anderes steht (nicht gefunden)."""
		import textInfos

		info = dokument.makeTextInfo(textInfos.POSITION_CARET)
		info.collapse()
		info.move(textInfos.UNIT_CHARACTER, len(text), endPoint="end")
		return info if gleicherText(info.text, text) else None

	def _suche(self, lauf: int, dokument, text, vorher, versuch: int) -> None:
		from . import mitlesen
		import wx

		if lauf != self._lauf or not self._plugin._laeuft():
			return
		try:
			info = self._stelle(dokument, text)
			r = mitlesen._rechteckVon(info, text) if info is not None else None
		except Exception:
			_log().debugWarning("NVZoom: Suchtreffer nicht lesbar", exc_info=True)
			return
		if info is None:
			self.letzter = {"text": text, "gefunden": False}
			return
		brauchbar = r is not None and mitlesen.rechteckGueltig(r, mitlesen._bildschirm(), 1.0)
		if not brauchbar or not ruhig(vorher, r):
			if versuch < VERSUCHE:
				wx.CallLater(ABSTAND_MS, self._suche, lauf, dokument, text, r, versuch + 1)
			return
		self._zeige(r)
		self.letzter = {"text": text, "gefunden": True, "rechteck": list(r), "versuche": versuch}
		if self._marke:
			wx.CallLater(BLEIBT_MS, self._wache, lauf, dokument, text, r)

	def _zeige(self, r) -> None:
		leser = self._plugin._mitleser
		if leser.laeuft:  # liest das Mitlesen gerade, gehört ihm die Marke
			return
		x, y = (r[0] + r[2]) // 2, (r[1] + r[3]) // 2
		self._plugin._dll.lm_setzeFokus(int(x), int(y))
		if not self._marke:
			leser._richteMarkeEin()
			self._marke = True
		leser._setzeMarke(r)

	def _wache(self, lauf: int, dokument, text, r) -> None:
		"""Marke mitnehmen, wenn die Seite rollt; weg damit, sobald die Schreibmarke weiterzieht, ein anderes Fenster vorn ist oder das Mitlesen beginnt."""
		import wx

		if lauf != self._lauf or not self._marke:
			return
		leser = self._plugin._mitleser
		if leser.laeuft:
			self._marke = False  # Mitlesen hat die Marke übernommen und räumt sie selbst weg
			return
		if not self._plugin._laeuft():
			self._marke = False
			return
		try:
			import api
			from . import mitlesen

			fokus = api.getFocusObject()
			info = self._stelle(dokument, text) if getattr(fokus, "treeInterceptor", None) is dokument or fokus is dokument else None
			neu = mitlesen._rechteckVon(info, text) if info is not None else None
		except Exception:
			neu = None
		if neu is None:
			self._wegMarke()
			return
		if not ruhig(r, neu):
			leser._setzeMarke(neu)
		wx.CallLater(BLEIBT_MS, self._wache, lauf, dokument, text, neu)

	def _wegMarke(self) -> None:
		if self._marke:
			self._marke = False
			if not self._plugin._mitleser.laeuft:
				self._plugin._mitleser._raeumeMarke()


def _selbstpruefung() -> None:
	assert gleicherText("Haus", "haus") and gleicherText("rote\xa0 Karte", "rote karte") and not gleicherText("Hausr", "haus") and not gleicherText("", "") and not gleicherText(None, "x")
	assert ruhig((1, 2, 3, 4), (2, 2, 3, 4)) and not ruhig((1, 2, 3, 4), (1, 9, 3, 11)) and not ruhig(None, (1, 2, 3, 4)) and not ruhig((1, 2, 3, 4), None)
	print("suchtreffer.py: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
