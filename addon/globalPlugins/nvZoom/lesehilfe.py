# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - gemeinsame Hilfen für die Lesewerkzeuge (Sprich-Werkzeug, Zonen, Zwischenablage, Textansicht).
#
# Hier steht (1) reine Rechenlogik für Rechtecke und Text (oben, mit Prüfungen unter "__main__") und (2) alles, was NVDA anfasst:
# Text in einem Bildschirmbereich einsammeln (NVDA-Objekte und TextInfo), sonst Windows-Texterkennung (OCR), und ein kleiner
# Bild-Fingerabdruck für "Änderungen melden". NVDA wird nur innerhalb von Funktionen geladen:  python -I lesehilfe.py

from __future__ import annotations

import time
from typing import NamedTuple

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

# ---------- Rechtecke ----------


def rechteckAusPunkten(a, b) -> tuple[int, int, int, int]:
	"""Zwei Eckpunkte (x, y) in beliebiger Reihenfolge -> (links, oben, rechts, unten)."""
	return (int(min(a[0], b[0])), int(min(a[1], b[1])), int(max(a[0], b[0])), int(max(a[1], b[1])))


def flaeche(r) -> int:
	return max(0, int(r[2]) - int(r[0])) * max(0, int(r[3]) - int(r[1]))


def schnitt(a, b):
	"""Überschneidung zweier Rechtecke; None, wenn sie sich nicht überdecken."""
	l, o, r, u = max(a[0], b[0]), max(a[1], b[1]), min(a[2], b[2]), min(a[3], b[3])
	if r <= l or u <= o:
		return None
	return (l, o, r, u)


def anteilIn(r, bereich) -> float:
	"""Welcher Anteil der Fläche von r liegt im Bereich (0 bis 1)? Ein Rechteck ohne Fläche zählt 1, wenn seine Mitte im Bereich liegt."""
	f = flaeche(r)
	if f <= 0:
		m = mitte(r)
		return 1.0 if bereich[0] <= m[0] <= bereich[2] and bereich[1] <= m[1] <= bereich[3] else 0.0
	s = schnitt(r, bereich)
	return flaeche(s) / f if s else 0.0


def mitte(r) -> tuple[float, float]:
	return ((r[0] + r[2]) / 2.0, (r[1] + r[3]) / 2.0)


def mitteIn(r, bereich, rand: int = 2) -> bool:
	m = mitte(r)
	return bereich[0] - rand <= m[0] <= bereich[2] + rand and bereich[1] - rand <= m[1] <= bereich[3] + rand


def rechteckGueltigBereich(r, mindest: int = 4) -> bool:
	try:
		return int(r[2]) - int(r[0]) >= mindest and int(r[3]) - int(r[1]) >= mindest
	except (TypeError, ValueError, IndexError):
		return False


def rasterPunkte(r, schritt: int = 40, maximal: int = 150) -> list[tuple[int, int]]:
	"""Punkte (Mitten der Rasterfelder) im Bereich, von oben nach unten und von links nach rechts. Mindestens ein Punkt (die Mitte).
	Wird der Bereich so groß, dass es über `maximal` Punkte gäbe, wächst der Abstand."""
	l, o, rr, u = (int(v) for v in r)
	b, h = max(1, rr - l), max(1, u - o)
	schritt = max(8, int(schritt))
	while (b // schritt + 1) * (h // schritt + 1) > maximal:
		schritt = int(schritt * 1.25) + 1
	nx, ny = max(1, round(b / schritt)), max(1, round(h / schritt))
	return [(int(l + (i + 0.5) * b / nx), int(o + (j + 0.5) * h / ny)) for j in range(ny) for i in range(nx)]


# ---------- Text-Einträge: (Wort, Rechteck) ----------


class Eintrag(NamedTuple):
	text: str
	rect: tuple | None  # (links, oben, rechts, unten) in Bildschirmpixeln oder None


def ordneEintraege(eintraege) -> list[Eintrag]:
	"""Lesereihenfolge: Zeilen von oben nach unten, in der Zeile von links nach rechts. Eine Zeile umfasst alle Einträge, deren Mitte
	in der senkrechten Spanne der ersten Eintrags der Zeile liegt. Einträge ohne Rechteck bleiben in ihrer Reihenfolge am Ende."""
	mit = [e for e in eintraege if e.rect is not None]
	ohne = [e for e in eintraege if e.rect is None]
	mit.sort(key=lambda e: (e.rect[1], e.rect[0]))
	zeilen: list[list[Eintrag]] = []
	for e in mit:
		cy = (e.rect[1] + e.rect[3]) / 2.0
		for z in zeilen:
			r0 = z[0].rect
			if r0[1] <= cy <= r0[3]:
				z.append(e)
				break
		else:
			zeilen.append([e])
	aus: list[Eintrag] = []
	for z in zeilen:
		aus.extend(sorted(z, key=lambda e: e.rect[0]))
	return aus + ohne


def entdopple(eintraege) -> list[Eintrag]:
	"""Gleicher Text am gleichen Ort (z. B. von zwei Rasterpunkten gefunden) nur einmal."""
	gesehen = set()
	aus = []
	for e in eintraege:
		schluessel = (e.text, tuple(e.rect) if e.rect else None)
		if schluessel in gesehen:
			continue
		gesehen.add(schluessel)
		aus.append(e)
	return aus


def woerterAufRechteck(text: str, rect) -> list[Eintrag]:
	"""Verteilt die Wörter eines Textes nach Zeichenzahl über die Breite des Rechtecks (wenn kein Wort sein eigenes Rechteck hat)."""
	import re

	treffer = list(re.finditer(r"\S+", text or ""))
	if not treffer:
		return []
	if rect is None or flaeche(rect) <= 0:
		return [Eintrag(m.group(), None) for m in treffer]
	l, o, r, u = rect
	gesamt = max(1, len(text))
	aus = []
	for m in treffer:
		a = int(round(l + (r - l) * m.start() / gesamt))
		b = int(round(l + (r - l) * m.end() / gesamt))
		aus.append(Eintrag(m.group(), (a, o, max(a + 1, b), u)))
	return aus


def alsText(eintraege) -> str:
	return " ".join(e.text for e in eintraege)


def woerterAusOcr(woerter, umrechnen) -> list[Eintrag]:
	"""woerter: Liste von Wörterbüchern mit text, x, y, width, height (Bildpixel); umrechnen(x, y, b, h) -> (links, oben, breite, hoehe) in Bildschirmpixeln."""
	aus = []
	for w in woerter or ():
		try:
			text = str(w["text"]).strip()
			if not text:
				continue
			l, o, b, h = umrechnen(w["x"], w["y"], w["width"], w["height"])
			aus.append(Eintrag(text, (int(l), int(o), int(l + max(1, b)), int(o + max(1, h)))))
		except (KeyError, TypeError, ValueError):
			continue
	return aus


def probeAusBytes(roh: bytes, schritt: int = 52) -> bytes:
	"""Kleine Stichprobe aus den Pixelbytes (jedes `schritt`-te Byte); reicht für "hat sich etwas geändert?" und ist billig."""
	return bytes(roh[::max(1, schritt)])


# ---------- NVDA-Anbindung (nur im laufenden NVDA) ----------

TEXT_BUDGET_S = 1.5  # so lange darf das Einsammeln von Text höchstens dauern
ZEILEN_MAX = 80
WOERTER_MAX = 1500


def _log():
	from logHandler import log

	return log


def _fehlerArten():
	fehler = (NotImplementedError, RuntimeError, LookupError, ValueError, AttributeError, TypeError, OSError)
	try:
		from comtypes import COMError

		fehler = fehler + (COMError,)
	except Exception:
		pass
	return fehler


def objektRechteck(obj):
	try:
		l, t, b, h = obj.location
		if b > 0 and h > 0:
			return (int(l), int(t), int(l + b), int(t + h))
	except _fehlerArten():
		pass
	return None


def _zeilenWoerter(info, text: str):
	"""Wörter einer Zeilen-TextInfo mit eigenem Rechteck (Zeichen für Zeichen weiterrücken wie beim Mitlesen). Fällt bei Fehlern auf Verteilung zurück."""
	from . import mitlesen

	zeilenRect = mitlesen._rechteckVon(info, text)
	stueck = mitlesen._Stueck(0, info, text, False)
	aus = []
	fehlschlaege = 0
	for w in stueck.woerter[:300]:
		try:
			wi = stueck.infoFuer(w.start, w.ende)
			r = mitlesen._rechteckVon(wi, w.text)
		except Exception:
			r = None
		if r is None:
			fehlschlaege += 1
			if fehlschlaege >= 3:
				return woerterAufRechteck(text, zeilenRect)
			continue
		aus.append(Eintrag(w.text, r))
	return aus or woerterAufRechteck(text, zeilenRect)


def _sammleTextObjekt(obj, x: int, y: int, bereich, aus: list, start: float, budget: float) -> None:
	"""Zeilen eines Textfelds/Dokuments, die den Bereich berühren: ab dem Punkt erst nach oben, dann nach unten, solange die Zeilen im Bereich liegen."""
	import textInfos
	import locationHelper

	fehler = _fehlerArten()
	from . import mitlesen

	try:
		info = obj.makeTextInfo(locationHelper.Point(x, y))
		info.expand(textInfos.UNIT_LINE)
	except fehler:
		return
	zeilen = []  # (Info, Text, Rechteck)
	oben = info.copy()
	for _i in range(ZEILEN_MAX):  # nach oben
		if time.monotonic() - start > budget:
			break
		r = mitlesen._rechteckVon(oben, "")
		if r is not None and r[3] <= bereich[1]:
			break  # diese Zeile liegt ganz über dem Bereich
		zeilen.insert(0, oben.copy())
		z = oben.copy()
		z.collapse()
		try:
			if z.move(textInfos.UNIT_LINE, -1) == 0:
				break
			z.expand(textInfos.UNIT_LINE)
		except fehler:
			break
		oben = z
	unten = info.copy()
	for _i in range(ZEILEN_MAX):  # nach unten (die Startzeile ist schon in der Liste, wenn sie nicht über dem Bereich lag)
		if time.monotonic() - start > budget:
			break
		z = unten.copy()
		z.collapse()
		try:
			if z.move(textInfos.UNIT_LINE, 1) == 0:
				break  # Ende des Dokuments
			z.expand(textInfos.UNIT_LINE)
		except fehler:
			break
		r = mitlesen._rechteckVon(z, "")
		if r is not None and r[1] >= bereich[3]:
			break  # ganz unter dem Bereich
		zeilen.append(z.copy())
		unten = z
	for z in zeilen:
		if len(aus) >= WOERTER_MAX or time.monotonic() - start > budget:
			return
		try:
			roh = z.text or ""
		except fehler:
			continue
		text = roh.strip()
		if not text:
			continue
		r = mitlesen._rechteckVon(z, text)
		if r is None or anteilIn(r, bereich) <= 0:
			continue
		aus.extend(_zeilenWoerter(z, roh))  # mit Leerraum am Anfang: die Zeichenversätze zählen ab dem Anfang der Zeile


def _sammleObjektText(obj, bereich, aus: list) -> None:
	"""Objekt ohne eigene Textansicht (Schaltfläche, Beschriftung, Link ...): Name oder Wert, das Rechteck des Objekts."""
	r = objektRechteck(obj)
	if r is None or flaeche(r) > 6 * max(1, flaeche(bereich)) or anteilIn(r, bereich) < 0.3:
		return
	text = ""
	for quelle in ("name", "value"):
		try:
			t = getattr(obj, quelle, None)
		except _fehlerArten():
			t = None
		if isinstance(t, str) and t.strip():
			text = t.strip()
			break
	if text:
		aus.extend(woerterAufRechteck(text, r))


def sammleText(bereich, budget: float = TEXT_BUDGET_S) -> list[Eintrag]:
	"""Text im Bildschirmbereich (links, oben, rechts, unten), ohne OCR: NVDA-Objekte unter einem Punktraster; Textfelder und Dokumente zeilenweise
	mit Wort-Rechtecken, alles andere mit Name/Wert und Objekt-Rechteck. Nur Wörter, deren Mitte im Bereich liegt. Leere Liste, wenn nichts gefunden wurde."""
	import api

	fehler = _fehlerArten()
	log = _log()
	start = time.monotonic()
	roh: list[Eintrag] = []
	gesehen = set()
	try:
		wurzel = api.getDesktopObject()
	except fehler:
		return []
	from NVDAObjects import NVDAObjectTextInfo
	from . import mitlesen

	for x, y in rasterPunkte(bereich):
		if time.monotonic() - start > budget or len(roh) >= WOERTER_MAX:
			break
		try:
			obj = mitlesen.objektMitText(wurzel.objectFromPoint(x, y))
		except fehler:
			continue
		if obj is None:
			continue
		try:
			schluessel = (getattr(obj, "windowHandle", 0), tuple(obj.location or ()), str(getattr(obj, "role", "")))
		except fehler:
			schluessel = (id(obj),)
		if schluessel in gesehen:
			continue
		gesehen.add(schluessel)
		try:
			klasse = getattr(obj, "TextInfo", None)
			baum = getattr(obj, "treeInterceptor", None)
			echterText = klasse is not None and not issubclass(klasse, NVDAObjectTextInfo) and not (baum is not None and getattr(baum, "isReady", False))
			if echterText:
				vorher = len(roh)
				_sammleTextObjekt(obj, x, y, bereich, roh, start, budget)
				if len(roh) > vorher:
					continue
			_sammleObjektText(obj, bereich, roh)
		except Exception:
			log.debugWarning("NVZoom: Text im Bereich nicht lesbar", exc_info=True)
	roh = [e for e in roh if e.rect is None or mitteIn(e.rect, bereich)]
	return ordneEintraege(entdopple(roh))


def ocrBereich(bereich, beiErgebnis) -> None:
	"""Windows-Texterkennung auf dem Bildschirmbereich. beiErgebnis(liste_von_Eintraegen oder None, fehlertext). Wird im Hauptfaden aufgerufen.
	Angenommene NVDA-Schnittstelle (nicht im echten NVDA geprüft): contentRecog.uwpOcr.UwpOcr(), contentRecog.RecogImageInfo.createFromRecognizer,
	screenBitmap.ScreenBitmap(...).captureImage, recognizer.recognize(pixels, imageInfo, onResult); das Ergebnis hat .data (Zeilen von Wörtern mit x, y, width, height, text)."""
	import wx

	l, o, r, u = (int(v) for v in bereich)
	b, h = r - l, u - o
	if b < 8 or h < 8:
		beiErgebnis(None, _("Der Bereich ist zu klein für die Texterkennung"))
		return
	try:
		import screenBitmap
		from contentRecog import RecogImageInfo, uwpOcr

		erkenner = uwpOcr.UwpOcr()
		info = RecogImageInfo.createFromRecognizer(l, o, b, h, erkenner)
		bw = int(getattr(info, "recogWidth", b))
		bh = int(getattr(info, "recogHeight", h))
		pixel = screenBitmap.ScreenBitmap(bw, bh).captureImage(l, o, b, h)
	except Exception as e:
		_log().debugWarning("NVZoom: Texterkennung nicht vorbereitet", exc_info=True)
		beiErgebnis(None, _("Die Windows-Texterkennung ist nicht verfügbar"))
		return
	fertig = []

	def ergebnis(res):
		if fertig:
			return
		fertig.append(True)
		_erkenner = erkenner  # Erkenner bleibt bis zum Ergebnis erhalten
		if isinstance(res, Exception):
			wx.CallAfter(beiErgebnis, None, _("Die Texterkennung ist fehlgeschlagen"))
			return
		try:
			woerter = []
			daten = getattr(res, "data", None)
			if daten:
				for zeile in daten:
					woerter.extend(zeile)
			else:
				woerter = list(getattr(res, "words", []))
			liste = woerterAusOcr(
				woerter,
				lambda x, y, bb, hh: (info.convertXToScreen(x), info.convertYToScreen(y), info.convertWidthToScreen(bb), info.convertHeightToScreen(hh)),
			)
		except Exception:
			_log().debugWarning("NVZoom: Ergebnis der Texterkennung nicht lesbar", exc_info=True)
			wx.CallAfter(beiErgebnis, None, _("Das Ergebnis der Texterkennung war nicht lesbar"))
			return
		wx.CallAfter(beiErgebnis, ordneEintraege(entdopple(liste)), "")

	try:
		erkenner.recognize(pixel, info, ergebnis)
	except Exception:
		_log().debugWarning("NVZoom: Texterkennung nicht gestartet", exc_info=True)
		beiErgebnis(None, _("Die Texterkennung konnte nicht starten"))


def bildFingerabdruck(bereich) -> bytes | None:
	"""Kleine Stichprobe der Pixel im Bereich (für "hat sich etwas geändert?"); None, wenn das Bild nicht zu holen ist."""
	try:
		import ctypes
		import screenBitmap

		l, o, r, u = (int(v) for v in bereich)
		b, h = r - l, u - o
		if b < 2 or h < 2:
			return None
		px = screenBitmap.ScreenBitmap(b, h).captureImage(l, o, b, h)
		try:
			roh = bytes(memoryview(px).cast("B"))
		except (TypeError, ValueError):
			roh = ctypes.string_at(ctypes.addressof(px), ctypes.sizeof(px))
		return probeAusBytes(roh)
	except Exception:
		return None


def liesUndSprich(plugin, bereich, vorspann: str = "", beiNichts=None) -> None:
	"""Text im Bereich vorlesen (Mitlesen-Mechanik mit Wort-Hervorhebung): erst NVDA-Objekte, sonst Texterkennung.
	vorspann wird vor dem Text gesprochen (z. B. der Name einer Zone). beiNichts() wird gerufen, wenn nichts zu lesen war (sonst Ansage)."""
	import ui

	def lies(eintraege):
		if vorspann:
			eintraege = [Eintrag(w, None) for w in vorspann.split()] + list(eintraege)
		plugin._mitleser.starteListe(eintraege)

	def nichts(grund: str = ""):
		if beiNichts is not None:
			beiNichts()
		else:
			ui.message(grund or _("Im Bereich wurde kein Text gefunden"))

	try:
		gefunden = sammleText(bereich)
	except Exception:
		_log().debugWarning("NVZoom: Text im Bereich nicht gesammelt", exc_info=True)
		gefunden = []
	if gefunden:
		lies(gefunden)
		return
	ui.message(_("Kein Text gefunden, versuche die Texterkennung"))

	def beiOcr(liste, fehlertext):
		if not liste:
			nichts(fehlertext or _("Auch die Texterkennung fand keinen Text"))
			return
		lies(liste)

	ocrBereich(bereich, beiOcr)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	assert rechteckAusPunkten((10, 20), (5, 30)) == (5, 20, 10, 30) and rechteckAusPunkten((1, 1), (1, 1)) == (1, 1, 1, 1)
	assert flaeche((0, 0, 10, 5)) == 50 and flaeche((5, 5, 5, 9)) == 0 and flaeche((9, 9, 1, 1)) == 0
	assert schnitt((0, 0, 10, 10), (5, 5, 20, 20)) == (5, 5, 10, 10) and schnitt((0, 0, 10, 10), (10, 0, 20, 10)) is None
	assert anteilIn((0, 0, 10, 10), (0, 0, 100, 100)) == 1.0 and anteilIn((0, 0, 10, 10), (5, 0, 100, 100)) == 0.5
	assert anteilIn((200, 0, 210, 10), (0, 0, 100, 100)) == 0.0 and anteilIn((50, 50, 50, 50), (0, 0, 100, 100)) == 1.0
	assert mitteIn((10, 10, 20, 20), (0, 0, 100, 100)) and not mitteIn((200, 10, 220, 20), (0, 0, 100, 100)) and mitteIn((101, 50, 103, 52), (0, 0, 100, 100))
	assert rechteckGueltigBereich((0, 0, 4, 4)) and not rechteckGueltigBereich((0, 0, 3, 40)) and not rechteckGueltigBereich(None)
	# Raster: Punkte liegen im Bereich, Reihenfolge Zeile für Zeile, Obergrenze, Mindestens ein Punkt
	p = rasterPunkte((100, 200, 500, 400), 40)
	assert all(100 <= x <= 500 and 200 <= y <= 400 for x, y in p) and p == sorted(p, key=lambda q: (q[1], q[0]))
	assert len(p) == 10 * 5, len(p)  # 400/40 = 10 Spalten, 200/40 = 5 Zeilen
	assert len(rasterPunkte((0, 0, 3840, 2160), 40, 150)) <= 150 and len(rasterPunkte((0, 0, 3840, 2160), 40, 150)) > 20
	assert rasterPunkte((10, 10, 12, 12)) == [(11, 11)] and len(rasterPunkte((5, 5, 5, 5))) == 1
	# Reihenfolge: zwei Zeilen, wirr gemischt
	E = Eintrag
	wirr = [E("c", (10, 40, 30, 60)), E("b", (50, 10, 70, 30)), E("a", (10, 12, 30, 32)), E("d", (50, 42, 70, 62)), E("x", None)]
	assert [e.text for e in ordneEintraege(wirr)] == ["a", "b", "c", "d", "x"]
	assert ordneEintraege([]) == []
	assert [e.text for e in ordneEintraege([E("rechts", (100, 10, 150, 30)), E("links", (0, 12, 50, 32))])] == ["links", "rechts"]
	assert entdopple([E("a", (1, 2, 3, 4)), E("a", (1, 2, 3, 4)), E("a", (5, 2, 7, 4)), E("b", None), E("b", None)]) == [E("a", (1, 2, 3, 4)), E("a", (5, 2, 7, 4)), E("b", None)]
	# Wörter auf ein Rechteck verteilen
	w = woerterAufRechteck("ab cd", (0, 0, 50, 10))
	assert [e.text for e in w] == ["ab", "cd"] and w[0].rect[0] == 0 and w[1].rect[2] == 50 and w[0].rect[2] <= w[1].rect[0], w
	assert woerterAufRechteck("   ", (0, 0, 5, 5)) == [] and woerterAufRechteck("x y", None) == [E("x", None), E("y", None)]
	assert alsText([E("a", None), E("b", None)]) == "a b"
	# OCR-Wörter umrechnen (Bildpixel -> Bildschirm: mal 0,5 plus Versatz)
	ocr = woerterAusOcr([{"text": "Hallo", "x": 10, "y": 20, "width": 100, "height": 30}, {"text": " ", "x": 0, "y": 0, "width": 1, "height": 1}, {"kaputt": 1}],
		lambda x, y, b, h: (1000 + x * 0.5, 500 + y * 0.5, b * 0.5, h * 0.5))
	assert ocr == [E("Hallo", (1005, 510, 1055, 525))], ocr
	assert woerterAusOcr(None, lambda *a: a) == []
	assert probeAusBytes(bytes(range(256)) * 4, 52)[:3] == bytes([0, 52, 104]) and probeAusBytes(b"abc", 1) == b"abc" and probeAusBytes(b"abc", 0) == b"abc"
	print("lesehilfe.py: alle Prüfungen bestanden")
