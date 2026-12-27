# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Lupenbild speichern (Rückmeldung 11.11.2026: "Man kann mit Vergrößerung keine Screenshots machen. Könnte die Lupe das evtl. leisten?").
# Das Lupenfenster ist absichtlich von Bildschirmfotos ausgenommen (sonst sähe die Lupe sich selbst), darum zeigt die Druck-Taste die Lupe nicht.
# Die Maschine legt ihr eigenes Bild als BMP ab (lm_speichereBild, 32 Bit, BGRA). Dieses Modul macht daraus ein PNG im Ordner "Bilder\NVZoom"
# und die Daten für die Zwischenablage (CF_DIB und "PNG"). Alles außer der Zwischenablage und dem Bilder-Ordner ist reine Logik ohne Windows.
# Prüfen: python -I lupenbild.py

import os
import struct
import time
import zlib

ORDNER_NAME = "NVZoom"
_BMP_KOPF = 14 + 40  # BITMAPFILEHEADER + BITMAPINFOHEADER


def dateiName(zeit: float | None = None) -> str:
	"""Dateiname mit Datum und Uhrzeit, sprachneutral und sortierbar: "NVZoom 2026-11-12 14.30.05.png"."""
	return time.strftime("NVZoom %Y-%m-%d %H.%M.%S.png", time.localtime(time.time() if zeit is None else zeit))


def freierPfad(ordner: str, name: str) -> str:
	"""Pfad im Ordner, der noch nicht belegt ist (zweites Bild in derselben Sekunde: "... (2).png")."""
	pfad = os.path.join(ordner, name)
	stamm, endung = os.path.splitext(name)
	n = 2
	while os.path.exists(pfad):
		pfad = os.path.join(ordner, f"{stamm} ({n}){endung}")
		n += 1
	return pfad


def bilderOrdner() -> str:
	"""Der Ordner "Bilder" des Benutzers, darin "NVZoom"."""
	# FOLDERID_Pictures {33E28130-4E1E-4676-835A-98395C3BC3BB}
	return _bekannterOrdner((0x33E28130, 0x4E1E, 0x4676, (0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xBB)), "Pictures")


def musikOrdner() -> str:
	"""Der Ordner "Musik" des Benutzers, darin "NVZoom" (Tondateien)."""
	# FOLDERID_Music {4BD8D571-6D19-48D3-BE97-422220080E43}
	return _bekannterOrdner((0x4BD8D571, 0x6D19, 0x48D3, (0xBE, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0E, 0x43)), "Music")


def _bekannterOrdner(guid, rueckfall: str) -> str:
	"""Auch richtig, wenn der Ordner z. B. nach OneDrive umgeleitet ist. Rückfall: %USERPROFILE%\\<rueckfall>."""
	basis = None
	try:
		import ctypes
		from ctypes import wintypes

		class _GUID(ctypes.Structure):
			_fields_ = [("Data1", wintypes.DWORD), ("Data2", wintypes.WORD), ("Data3", wintypes.WORD), ("Data4", ctypes.c_ubyte * 8)]

		kennung = _GUID(guid[0], guid[1], guid[2], (ctypes.c_ubyte * 8)(*guid[3]))
		shell32, ole32 = ctypes.WinDLL("shell32"), ctypes.WinDLL("ole32")  # eigene Instanzen: NVDAs windll-Funktionen bleiben unberührt
		shell32.SHGetKnownFolderPath.argtypes = (ctypes.POINTER(_GUID), wintypes.DWORD, wintypes.HANDLE, ctypes.POINTER(ctypes.c_wchar_p))
		shell32.SHGetKnownFolderPath.restype = ctypes.c_long
		ole32.CoTaskMemFree.argtypes = (ctypes.c_void_p,)
		zeiger = ctypes.c_wchar_p()
		if shell32.SHGetKnownFolderPath(ctypes.byref(kennung), 0, None, ctypes.byref(zeiger)) == 0 and zeiger.value:
			basis = zeiger.value
		ole32.CoTaskMemFree(ctypes.cast(zeiger, ctypes.c_void_p))
	except Exception:
		basis = None
	if not basis:
		basis = os.path.join(os.environ.get("USERPROFILE") or os.path.expanduser("~"), rueckfall)
	return os.path.join(basis, ORDNER_NAME)


def _bmpKopf(daten: bytes):
	"""Kopf eines BMP der Maschine prüfen: (Breite, Höhe, Zeilen von oben?, Bytes je Bildpunkt, Bytes je Zeile, Versatz) oder None (unvollständig/fremd)."""
	if len(daten) < _BMP_KOPF or daten[:2] != b"BM":
		return None
	groesse, = struct.unpack_from("<I", daten, 2)
	versatz, = struct.unpack_from("<I", daten, 10)
	_kopf, b, h, _ebenen, bits, kompression = struct.unpack_from("<IiiHHI", daten, 14)
	if bits not in (24, 32) or kompression != 0 or b <= 0 or h == 0:
		return None
	je = bits // 8
	zeile = (b * je + 3) & ~3
	if len(daten) < max(groesse, versatz + zeile * abs(h)):
		return None
	return b, abs(h), h < 0, je, zeile, versatz


def liesBmp(daten: bytes):
	"""BMP der Maschine (32 Bit BGRA oder 24 Bit BGR, oben-unten oder unten-oben, unkomprimiert) -> (Breite, Höhe, RGB-Zeilen von oben).
	None, wenn die Datei (noch) nicht vollständig oder kein solches BMP ist - die Maschine schreibt sie im Zeichenfaden, während NVDA wartet."""
	kopf = _bmpKopf(daten)
	if kopf is None:
		return None
	b, h, oben, je, zeile, versatz = kopf
	rgb = bytearray(b * h * 3)
	for y in range(h):
		quelle = y if oben else h - 1 - y
		roh = daten[versatz + quelle * zeile: versatz + quelle * zeile + b * je]
		ziel = y * b * 3
		rgb[ziel + 0: ziel + b * 3: 3] = roh[2::je]
		rgb[ziel + 1: ziel + b * 3: 3] = roh[1::je]
		rgb[ziel + 2: ziel + b * 3: 3] = roh[0::je]
	return b, h, bytes(rgb)


def _png_block(art: bytes, inhalt: bytes) -> bytes:
	return struct.pack(">I", len(inhalt)) + art + inhalt + struct.pack(">I", zlib.crc32(art + inhalt) & 0xFFFFFFFF)


def pngAus(b: int, h: int, rgb: bytes) -> bytes:
	"""RGB (8 Bit je Kanal, ohne Alpha: der Alphakanal der Maschine ist nicht festgelegt) als PNG."""
	zeile = b * 3
	roh = bytearray()
	for y in range(h):
		roh.append(0)  # Filter "keiner"
		roh += rgb[y * zeile:(y + 1) * zeile]
	return (b"\x89PNG\r\n\x1a\n" + _png_block(b"IHDR", struct.pack(">IIBBBBB", b, h, 8, 2, 0, 0, 0))
		+ _png_block(b"IDAT", zlib.compress(bytes(roh), 6)) + _png_block(b"IEND", b""))


def dibAus(b: int, h: int, rgb: bytes) -> bytes:
	"""Dasselbe Bild als CF_DIB für die Zwischenablage: 24 Bit, Zeilen von unten (so lesen es alle Programme richtig)."""
	zeile = (b * 3 + 3) & ~3
	kopf = struct.pack("<IiiHHIIiiII", 40, b, h, 1, 24, 0, zeile * h, 3780, 3780, 0, 0)
	aus = bytearray(kopf)
	fuell = bytes(zeile - b * 3)
	for y in range(h - 1, -1, -1):
		z = bytearray(rgb[y * b * 3:(y + 1) * b * 3])
		z[0::3], z[2::3] = z[2::3], z[0::3]  # RGB -> BGR
		aus += z + fuell
	return bytes(aus)


def verarbeite(daten: bytes, ordner: str, zeit: float | None = None):
	"""Im Hintergrund: BMP der Maschine -> PNG in ordner (wird angelegt) + Daten für die Zwischenablage. Rückgabe: (Pfad, PNG, DIB) oder None."""
	bild = liesBmp(daten)
	if bild is None:
		return None
	b, h, rgb = bild
	png = pngAus(b, h, rgb)
	os.makedirs(ordner, exist_ok=True)
	pfad = freierPfad(ordner, dateiName(zeit))
	with open(pfad, "xb") as datei:
		datei.write(png)
	return pfad, png, dibAus(b, h, rgb)


def liesFertig(pfad: str):
	"""Inhalt der Datei der Maschine, sobald sie vollständig geschrieben ist; sonst None (fehlt noch, ist gesperrt oder halb geschrieben)."""
	try:
		with open(pfad, "rb") as datei:
			daten = datei.read()
	except OSError:
		return None
	return daten if _bmpKopf(daten) is not None else None  # nur den Kopf prüfen (läuft im NVDA-Hauptfaden)


def inZwischenablage(dib: bytes, png: bytes | None = None) -> bool:
	"""Legt das Bild in die Windows-Zwischenablage (CF_DIB, dazu "PNG" für Programme, die es verlustfrei nehmen). True bei Erfolg."""
	import ctypes
	from ctypes import wintypes

	user32, kernel32 = ctypes.WinDLL("user32"), ctypes.WinDLL("kernel32")  # eigene Instanzen: NVDAs windll-Funktionen bleiben unberührt
	user32.OpenClipboard.argtypes = (wintypes.HWND,)
	user32.SetClipboardData.argtypes = (wintypes.UINT, wintypes.HANDLE)
	user32.SetClipboardData.restype = wintypes.HANDLE
	user32.RegisterClipboardFormatW.argtypes = (wintypes.LPCWSTR,)
	user32.RegisterClipboardFormatW.restype = wintypes.UINT
	kernel32.GlobalAlloc.argtypes = (wintypes.UINT, ctypes.c_size_t)
	kernel32.GlobalAlloc.restype = wintypes.HGLOBAL
	kernel32.GlobalLock.argtypes = (wintypes.HGLOBAL,)
	kernel32.GlobalLock.restype = ctypes.c_void_p
	kernel32.GlobalUnlock.argtypes = (wintypes.HGLOBAL,)
	kernel32.GlobalFree.argtypes = (wintypes.HGLOBAL,)

	def ablegen(format_: int, inhalt: bytes) -> bool:
		speicher = kernel32.GlobalAlloc(0x0002, len(inhalt))  # GMEM_MOVEABLE
		if not speicher:
			return False
		ziel = kernel32.GlobalLock(speicher)
		if not ziel:
			kernel32.GlobalFree(speicher)
			return False
		ctypes.memmove(ziel, inhalt, len(inhalt))
		kernel32.GlobalUnlock(speicher)
		if not user32.SetClipboardData(format_, speicher):
			kernel32.GlobalFree(speicher)  # gehört nur bei Erfolg der Zwischenablage
			return False
		return True

	for _versuch in range(5):  # ein anderes Programm kann die Zwischenablage kurz offen halten
		if user32.OpenClipboard(None):
			break
		time.sleep(0.05)
	else:
		return False
	try:
		user32.EmptyClipboard()
		ok = ablegen(8, dib)  # CF_DIB
		if ok and png:
			formatPng = user32.RegisterClipboardFormatW("PNG")
			if formatPng:
				ablegen(formatPng, png)
		return ok
	finally:
		user32.CloseClipboard()


# ---------- Prüfungen (ohne Windows) ----------

def _bmpWieMaschine(b: int, h: int, bgra: bytes) -> bytes:
	"""So schreibt die Maschine (schreibeBmp in lupenmaschine.cpp): 32 Bit, biHeight negativ (Zeilen von oben), ohne Lücken."""
	versatz = _BMP_KOPF
	return (struct.pack("<2sIHHI", b"BM", versatz + b * h * 4, 0, 0, versatz)
		+ struct.pack("<IiiHHIIiiII", 40, b, -h, 1, 32, 0, 0, 0, 0, 0, 0) + bgra)


def _pngLesen(png: bytes):
	"""Kleiner PNG-Leser für die Prüfung (nur Farbtyp 2, 8 Bit, Filter 0)."""
	assert png[:8] == b"\x89PNG\r\n\x1a\n"
	i, idat, kopf = 8, b"", None
	while i < len(png):
		laenge, = struct.unpack_from(">I", png, i)
		art, inhalt = png[i + 4:i + 8], png[i + 8:i + 8 + laenge]
		crc, = struct.unpack_from(">I", png, i + 8 + laenge)
		assert crc == zlib.crc32(art + inhalt) & 0xFFFFFFFF, art
		if art == b"IHDR":
			kopf = struct.unpack(">IIBBBBB", inhalt)
		elif art == b"IDAT":
			idat += inhalt
		i += 12 + laenge
	b, h, tiefe, farbtyp = kopf[:4]
	assert tiefe == 8 and farbtyp == 2
	roh = zlib.decompress(idat)
	aus = bytearray()
	for y in range(h):
		assert roh[y * (b * 3 + 1)] == 0
		aus += roh[y * (b * 3 + 1) + 1:(y + 1) * (b * 3 + 1)]
	return b, h, bytes(aus)


if __name__ == "__main__":
	import tempfile

	# 3x2 Bildpunkte: oben Rot, Grün, Blau; unten Weiß, Schwarz, Grau. Alpha absichtlich 0 (wie oft im Bild der Maschine)
	oben = [(255, 0, 0), (0, 255, 0), (0, 0, 255)]
	unten = [(255, 255, 255), (0, 0, 0), (128, 128, 128)]
	bgra = b"".join(bytes((bl, g, r, 0)) for r, g, bl in oben + unten)
	bmp = _bmpWieMaschine(3, 2, bgra)
	b, h, rgb = liesBmp(bmp)
	assert (b, h) == (3, 2) and rgb == bytes(v for p in oben + unten for v in p), rgb
	# Halb geschriebene Datei: noch nicht fertig
	assert liesBmp(bmp[:-1]) is None and liesBmp(bmp[:30]) is None and liesBmp(b"") is None and liesBmp(b"XX" + bmp[2:]) is None
	# PNG: dieselben Bildpunkte, kein Alpha (Alpha 0 der Maschine darf das Bild nicht durchsichtig machen)
	assert _pngLesen(pngAus(b, h, rgb)) == (3, 2, rgb)
	# Zeilen von unten (24 Bit, mit Füllbytes) liest es auch
	zeile = 3 * 3 + 3
	daten24 = b"".join(bytes(v for r, g, bl in z for v in (bl, g, r)) + b"\0\0\0" for z in (unten, oben))
	bmp24 = struct.pack("<2sIHHI", b"BM", _BMP_KOPF + zeile * 2, 0, 0, _BMP_KOPF) + struct.pack("<IiiHHIIiiII", 40, 3, 2, 1, 24, 0, 0, 0, 0, 0, 0) + daten24
	assert liesBmp(bmp24) == (3, 2, rgb)
	# DIB für die Zwischenablage: 24 Bit, Zeilen von unten, BGR, auf 4 Byte aufgefüllt
	dib = dibAus(b, h, rgb)
	assert struct.unpack_from("<IiiHH", dib, 0) == (40, 3, 2, 1, 24) and len(dib) == 40 + zeile * 2
	assert dib[40:43] == bytes((255, 255, 255)) and dib[40 + zeile:43 + zeile] == bytes((0, 0, 255)), "erste Zeile = untere, BGR: Rot = 0,0,255"
	# Dateiname, freier Pfad, ganze Verarbeitung
	zeit = time.mktime((2026, 11, 12, 14, 30, 5, 0, 0, -1))
	assert dateiName(zeit) == "NVZoom 2026-11-12 14.30.05.png", dateiName(zeit)
	with tempfile.TemporaryDirectory() as t:
		ziel = os.path.join(t, "Bilder", ORDNER_NAME)
		pfad, png, dib2 = verarbeite(bmp, ziel, zeit)
		assert pfad == os.path.join(ziel, "NVZoom 2026-11-12 14.30.05.png") and dib2 == dib
		with open(pfad, "rb") as f:
			assert _pngLesen(f.read()) == (3, 2, rgb)
		pfad2 = verarbeite(bmp, ziel, zeit)[0]
		assert pfad2.endswith("NVZoom 2026-11-12 14.30.05 (2).png"), "zweites Bild in derselben Sekunde überschreibt nicht"
		assert verarbeite(bmp[:-4], ziel, zeit) is None
		roh = os.path.join(t, "roh.bmp")
		assert liesFertig(roh) is None, "fehlt noch"
		with open(roh, "wb") as f:
			f.write(bmp[:60])
		assert liesFertig(roh) is None, "halb geschrieben"
		with open(roh, "wb") as f:
			f.write(bmp)
		assert liesFertig(roh) == bmp
	# Größe einer 4K-Lupe: schnell genug für den Hintergrund
	b4, h4 = 3840, 2160
	start = time.monotonic()
	bild4 = liesBmp(_bmpWieMaschine(b4, h4, bytes(b4 * h4 * 4)))
	png4 = pngAus(*bild4)
	dauer = time.monotonic() - start
	assert _pngLesen(png4)[:2] == (b4, h4)
	print(f"lupenbild.py: alle Prüfungen bestanden (4K: {dauer:.2f} s, PNG {len(png4) // 1024} KB)")
