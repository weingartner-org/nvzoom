# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Prozessor schonen beim Mausbewegen (24.12.2026). Gemessen am Laptop (4-fach, Maus fährt über Text, % eines Kerns): die Lupe selbst 2-4,
# NVDA fragt bei JEDER Mausmeldung das Objekt unter dem Zeiger ab 13-18, die Stimme liest jeden überfahrenen Text an rund 19.
# Solange die Lupe läuft, werden diese Abfragen gebündelt: höchstens alle 110 ms, beim schnellen Wischen erst, wenn die Maus langsamer wird
# (spätestens nach 250 ms). Bleibt die Maus stehen, kommt die letzte Abfrage gleich danach - es geht keine Stelle verloren, an der man anhält.
# Die Lupe selbst folgt der Maus ohne NVDA und bleibt davon unberührt. Selbstprüfung: python -I mausruhe.py
import math
import time

ABSTAND_S = 0.110   # kleinster Abstand zweier Abfragen (bis 0.9.6: 0,08; eine Abfrage kostet NVDA im Browser rund 15 ms)
SPAETESTENS_S = 0.250   # so lange höchstens warten, wenn die Maus schnell bleibt
NACHSEHEN_S = 0.040   # schnelle Maus: so bald wieder nachsehen
SCHNELL_PX_S = 500.0   # ab hier kann niemand mitlesen (bei 4-fach laufen 2000 Bildpunkte je Sekunde vorbei)


def schnellGrenze(zoom: float) -> float:
	"""Grenze in Bildschirmpunkten je Sekunde: es zählt, wie schnell das vergrößerte Bild läuft (ab 1000 Bildpunkten je Sekunde liest niemand mit)."""
	return max(200.0, min(SCHNELL_PX_S, 1000.0 / max(1.0, zoom)))


class Buendler:
	"""Reine Entscheidung: jetzt abfragen (0.0) oder in so vielen Sekunden wieder nachsehen."""

	def __init__(self) -> None:
		self._zuletzt = -1.0e9
		self._ort = None
		self._ortZeit = 0.0
		self._tempo = 0.0
		self.grenze = SCHNELL_PX_S

	def warten(self, jetzt: float, ort: tuple) -> float:
		if self._ort is None:
			self._ort, self._ortZeit = ort, jetzt
		seit = jetzt - self._ortZeit
		if seit >= 0.010:   # Tempo nur über eine brauchbare Zeitspanne
			self._tempo = math.hypot(ort[0] - self._ort[0], ort[1] - self._ort[1]) / seit
			self._ort, self._ortZeit = ort, jetzt
		vergangen = jetzt - self._zuletzt
		if vergangen < ABSTAND_S:
			return max(0.001, ABSTAND_S - vergangen)
		if self._tempo > self.grenze and vergangen < SPAETESTENS_S:
			return max(0.001, min(NACHSEHEN_S, SPAETESTENS_S - vergangen))
		self._zuletzt = jetzt
		return 0.0


_original = None
_eigene = None
_buendler = None
_geplant = False


def an(zoom=None) -> None:
	"""NVDAs Mausabfrage bündeln (solange die Lupe läuft). Passt NVDA nicht (andere Fassung), bleibt alles wie es ist. zoom: Funktion, die die Vergrößerung nennt."""
	global _original, _eigene, _buendler
	if _original is not None:
		return
	import config
	import core
	import mouseHandler
	import wx

	if not all(hasattr(mouseHandler, n) for n in ("pumpAll", "mouseMoved", "curMousePos")):
		return
	original = mouseHandler.pumpAll
	_buendler = Buendler()

	def nachsehen() -> None:
		global _geplant
		_geplant = False
		core.requestPump()

	def pumpAll() -> None:
		global _geplant
		try:
			# Töne für die Mausposition (NVDA-Einstellung) sollen fließend bleiben
			if mouseHandler.mouseMoved and not config.conf["mouse"]["audioCoordinatesOnMouseMove"]:
				if zoom is not None:
					_buendler.grenze = schnellGrenze(float(zoom()))
				pause = _buendler.warten(time.monotonic(), tuple(mouseHandler.curMousePos))
				if pause > 0.0:
					if not _geplant:
						_geplant = True
						wx.CallLater(max(1, int(math.ceil(pause * 1000.0))), nachsehen)
					return   # mouseMoved bleibt gesetzt: die Abfrage wird nachgeholt
		except Exception:
			pass
		original()

	_original, _eigene = original, pumpAll
	mouseHandler.pumpAll = pumpAll


def aus() -> None:
	global _original, _eigene
	if _original is None:
		return
	import core
	import mouseHandler

	if mouseHandler.pumpAll is _eigene:   # hat inzwischen ein anderes Add-on eingehängt: dessen Kette nicht zerreißen (der Bündler läuft dann weiter)
		mouseHandler.pumpAll = _original
		_original = _eigene = None
		core.requestPump()   # eine zurückgehaltene Abfrage gleich nachholen


def _selbstpruefung() -> None:
	def fahrt(dauer, tempo, takt=1 / 60, halt=1.0):
		"""Maus fährt mit tempo (px/s), hält dann an; liefert die Abfragen (Zeit, Ort)."""
		b, aus_, t, offen, wieder = Buendler(), [], 100.0, False, 0.0
		ende = t + dauer
		naechste = t
		while t < ende + halt:
			ort = (int((min(t, ende) - 100.0) * tempo), 0)
			ereignis = t >= naechste and t <= ende
			if ereignis:
				offen, naechste = True, naechste + takt
			if offen and (ereignis or t >= wieder):
				pause = b.warten(t, ort)
				if pause == 0.0:
					aus_.append((t - 100.0, ort[0])); offen = False
				else:
					wieder = min(wieder, t + pause) if wieder > t else t + pause
			t += 0.001
		assert not offen, "die letzte Abfrage fehlt"
		return aus_

	assert schnellGrenze(1.0) == 500.0 == schnellGrenze(2.0) and schnellGrenze(4.0) == 250.0 and schnellGrenze(16.0) == 200.0
	langsam = fahrt(3.0, 100.0)
	assert 20 <= len(langsam) <= 3.0 / ABSTAND_S + 2, len(langsam)   # dazu die erste und die letzte
	schnell = fahrt(3.0, 1200.0)
	assert 10 <= len(schnell) <= 15, len(schnell)
	for f, tempo in ((langsam, 100.0), (schnell, 1200.0)):
		assert f[0][0] < 0.02, "die erste Bewegung muss sofort gelten"
		assert f[-1][1] >= int(3.0 * tempo) - 2, ("Halteort fehlt", f[-1])
		assert f[-1][0] <= 3.0 + 0.130, ("nach dem Halt zu spät", f[-1])
		assert max(b[0] - a[0] for a, b in zip(f, f[1:])) <= SPAETESTENS_S + 0.02
	b = Buendler(); assert b.warten(5.0, (1, 1)) == 0.0 and b.warten(5.01, (1, 1)) > 0.0 and b.warten(6.0, (900, 900)) == 0.0
	print("mausruhe: alle Prüfungen bestanden", len(langsam), len(schnell))


if __name__ == "__main__":
	_selbstpruefung()
