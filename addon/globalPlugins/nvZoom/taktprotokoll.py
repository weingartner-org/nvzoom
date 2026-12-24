# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bildprotokoll (0.2.35): 15 Sekunden lang je gezeichnetem Bild ein paar Zahlen der laufenden Lupe (LmTaktBild in lupenmaschine.h) als CSV auf den Desktop.
# Für Rückmeldungen wie "es flimmert": bisher ging das nur mit dem Mess-Paket, also mit einer zweiten Lupe statt der, die flimmert. Nur Zahlen, keine Texte, keine Bilder.
# Selbstprüfung: python -I taktprotokoll.py
import ctypes
import os
import struct

DAUER_S = 15
_HOECHSTENS = 32768  # so viele Bilder hebt die Maschine auf
FORM = "<3d6i2d2i2I18i"  # genau LmTaktBild (lupenmaschine.h); neue Felder dort am Ende auch hier anfügen
SPALTEN = (
	"ms", "gpuMs", "cpuMs", "kachelnScharf", "kachelnBillig", "kachelnSichtbar", "maxAlter", "weg", "reserve", "kostenKachelMs", "kostenVorstufeMs",
	"erfassungGanz", "geaendertKpx", "dxgiPresent", "dxgiRefresh", "billigKpx", "vgGeprueft", "vgVerworfen", "vgZuSpaet", "vgWarteUs",
	"ungueltigGrund", "ungueltigFeld", "altBehalten", "vgOffen", "vgNachgeholt", "vgAbgelaufen", "vgAntwortGeaendert", "vgFehler", "vgAlterMs", "vgStill",
	"meldRechtecke", "meldKpx", "meldGanz",
)
GROESSE = struct.calcsize(FORM)


def starten(dll) -> None:
	dll.lm_setzeTaktProtokoll(1)


def holen(dll) -> bytes:
	"""Aufzeichnung beenden; Rohdaten aller Bilder."""
	puffer = ctypes.create_string_buffer(_HOECHSTENS * GROESSE)
	anzahl = max(0, min(int(dll.lm_holeTaktProtokoll(puffer, _HOECHSTENS)), _HOECHSTENS))
	dll.lm_setzeTaktProtokoll(0)
	return ctypes.string_at(puffer, anzahl * GROESSE)


def alsCsv(roh: bytes, kopf: dict) -> str:
	"""Eine Kopfzeile mit Angaben (# name=wert ...), dann je Bild eine Zeile; die Zeit zählt ab dem ersten Bild."""
	zeilen = ["# " + " ".join(f"{k}={v}" for k, v in kopf.items()), ";".join(SPALTEN)]
	erstes = None
	for werte in struct.iter_unpack(FORM, roh):
		if erstes is None:
			erstes = werte[0]
		werte = (werte[0] - erstes, *werte[1:])
		zeilen.append(";".join(f"{w:.3f}" if isinstance(w, float) else str(w) for w in werte))
	return "\r\n".join(zeilen) + "\r\n"


def schreiben(ordner: str, name: str, text: str) -> str:
	pfad = os.path.join(ordner, name)
	with open(pfad, "w", encoding="utf-8", newline="") as f:
		f.write(text)
	return pfad


def _selbstpruefung() -> None:
	assert len(SPALTEN) == 3 + 6 + 2 + 2 + 2 + 18 == len(struct.unpack(FORM, bytes(GROESSE))), "Spalten passen nicht zum Format"
	assert GROESSE == 152, GROESSE
	eins = struct.pack(FORM, 1000.0, -1.0, 2.5, *range(6), 0.1, 0.2, 7, 8, 9, 10, *range(18))
	zwei = struct.pack(FORM, 1016.5, 3.0, 2.5, *range(6), 0.1, 0.2, 7, 8, 9, 10, *range(18))
	z = alsCsv(eins + zwei, {"version": "x", "zoom": 14.0}).splitlines()
	assert z[0] == "# version=x zoom=14.0" and z[1].split(";")[0] == "ms" and len(z) == 4
	assert z[2].startswith("0.000;-1.000;2.500;0;") and z[3].startswith("16.500;3.000;") and z[3].endswith(";17")
	assert len(z[3].split(";")) == len(SPALTEN)

	class Dll:  # noch kein Bild gezeichnet
		def lm_setzeTaktProtokoll(self, an): self.an = an
		def lm_holeTaktProtokoll(self, puffer, n): return 0
	assert holen(Dll()) == b""
	print("taktprotokoll: alle Prüfungen bestanden")


if __name__ == "__main__":
	_selbstpruefung()
