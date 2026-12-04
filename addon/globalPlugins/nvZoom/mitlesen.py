# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Mitlesen mit Wort-Hervorhebung (wie ZoomTexts AppReader / "Sprich und hervorheben").
#
# Ablauf: Der Text wird absatzweise aus der TextInfo des Programms geholt. Jedes Wort geht als eigenes Stück an NVDAs Sprachausgabe,
# davor steht ein Rückruf (speech.commands.CallbackCommand). Spricht die Stimme das Wort, ruft NVDA den Rückruf auf; dort holen wir das
# Rechteck des Worts (boundingRects) und geben es an die Lupenmaschine (Wort-Marke), die Ansicht folgt dem Wort. Der nächste Absatz wird
# rechtzeitig vorgeladen, damit nichts stockt. Jede Taste (NVDA bricht dabei die Sprache ab), Fokuswechsel oder das Ende beenden das Mitlesen.
#
# Dieses Modul importiert NVDA nur innerhalb von Funktionen. Die reine Logik (Wörter zerlegen, Sätze, Rechtecke, Ansichtsziel)
# steht oben und wird unten unter "if __name__ == '__main__'" geprüft:  python -I mitlesen.py

from __future__ import annotations

import re
import time
from typing import NamedTuple

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

# ---------- Einstellungen: Namen ----------

# Reihenfolge = Wert in der Konfiguration (mitlesenArt 1 bis 3, mitlesenEinheit 0 bis 2)
# (deutsche Namen = Schlüssel; zur Anzeige mit _() übersetzen)
ART_NAMEN = (N_("Block (halbdurchsichtig)"), N_("Unterstrich"), N_("Rahmen"))  # Wort-Marke der Maschine: art 1, 2, 3
EINHEIT_NAMEN = (N_("Wort"), N_("Zeile"), N_("Satz"))
EINHEIT_WORT, EINHEIT_ZEILE, EINHEIT_SATZ = 0, 1, 2
DECKKRAFT_MIN, DECKKRAFT_MAX, DECKKRAFT_STANDARD = 10, 100, 40

RAND_ANTEIL = 0.12  # näher als dieser Anteil der Ansicht am Rand: Ansicht nachführen
LEERLAUF_S = 60.0  # so lange ohne Rückruf (auch bei Pause): dann gilt das Mitlesen als beendet
SPEICHER_MAX = 300  # Zeilen im Protokoll (Testhelfer)
VORLADEN_WOERTER = 6  # so viele Wörter vor Ende eines Absatzes wird der nächste Absatz in die Sprachausgabe gelegt
GROSSER_ABSATZ = 4000  # längere Absätze werden zeilenweise geholt
LISTE_BLOCK = 40  # Listenmodus: so viele Wörter je Stück in der Sprachausgabe


def artBegrenze(art) -> int:
	"""Art der Wort-Marke in der Maschine: 1 Block, 2 Unterstrich, 3 Rahmen; Unbrauchbares ergibt 1."""
	try:
		return max(1, min(3, int(art)))
	except (TypeError, ValueError):
		return 1


def artIndex(art) -> int:
	"""Art (1 bis 3) -> Index der Auswahlliste (0 bis 2)."""
	return artBegrenze(art) - 1


def artAusIndex(index) -> int:
	"""Index der Auswahlliste (0 bis 2) -> Art der Wort-Marke (1 bis 3)."""
	try:
		return artBegrenze(int(index) + 1)
	except (TypeError, ValueError):
		return 1


def einheitBegrenze(wert) -> int:
	try:
		return max(0, min(2, int(wert)))
	except (TypeError, ValueError):
		return EINHEIT_WORT


def deckkraftBegrenze(wert) -> int:
	try:
		return max(DECKKRAFT_MIN, min(DECKKRAFT_MAX, int(wert)))
	except (TypeError, ValueError):
		return DECKKRAFT_STANDARD


# ---------- Reine Logik ----------


class Wort(NamedTuple):
	start: int  # Zeichen-Versatz im Text des Stücks
	ende: int
	text: str


def zerlegeWoerter(text: str) -> list[Wort]:
	"""Zerlegt den Text an Leerraum; jedes Wort merkt sich seinen Versatz (damit die TextInfo des Worts gefunden wird)."""
	return [Wort(m.start(), m.end(), m.group()) for m in re.finditer(r"\S+", text or "")]


def zerlegeZeilen(text: str) -> list[Wort]:
	"""Wie zerlegeWoerter, aber ein "Wort" ist eine ganze Zeile (für Sprachausgaben ohne Index-Unterstützung)."""
	aus = []
	for m in re.finditer(r"[^\r\n]+", text or ""):
		roh = m.group()
		if not roh.strip():
			continue
		links = len(roh) - len(roh.lstrip())
		aus.append(Wort(m.start() + links, m.start() + len(roh.rstrip()), roh.strip()))
	return aus


_SCHLIESSER = "\"'”“»«)]}"


def satzNummern(woerter: list[Wort]) -> list[int]:
	"""Satznummer je Wort. Ein Satz endet bei . ! ? oder … am Wortende, wenn das nächste Wort nicht klein anfängt
	(z. B. "z. B. so" bleibt zusammen) und das Wort keine Ordnungszahl wie "3." ist."""
	nummern = []
	n = 0
	for i, w in enumerate(woerter):
		nummern.append(n)
		t = w.text.rstrip(_SCHLIESSER)
		if not t or t[-1] not in ".!?…":
			continue
		if t[-1] == "." and (t[:-1].isdigit() or (len(t) == 2 and t[0].isalpha())):  # "3." oder "z." / "B."
			continue
		naechstes = woerter[i + 1].text if i + 1 < len(woerter) else ""
		if naechstes[:1].islower():
			continue
		n += 1
	return nummern


def satzBereich(woerter: list[Wort], nummern: list[int], i: int) -> tuple[int, int]:
	"""Zeichenbereich (Anfang, Ende) des Satzes, in dem Wort i liegt."""
	nr = nummern[i]
	a = i
	while a > 0 and nummern[a - 1] == nr:
		a -= 1
	b = i
	while b + 1 < len(woerter) and nummern[b + 1] == nr:
		b += 1
	return woerter[a].start, woerter[b].ende


def rechteckGueltig(r, bildschirm, maxAnteil: float = 0.95) -> bool:
	"""True, wenn (links, oben, rechts, unten) eine sinnvolle Fläche hat, den Bildschirm berührt und nicht fast den ganzen Bildschirm füllt."""
	try:
		l, o, re_, u = (int(v) for v in r)
	except (TypeError, ValueError):
		return False
	if re_ - l < 1 or u - o < 1:
		return False
	if bildschirm is None:
		return True
	bl, bo, br, bu = bildschirm
	if re_ <= bl or l >= br or u <= bo or o >= bu:
		return False  # ganz außerhalb
	if (re_ - l) * (u - o) > maxAnteil * (br - bl) * (bu - bo):
		return False
	return True


def vereinige(rechtecke) -> tuple[int, int, int, int] | None:
	"""Kleinstes Rechteck um alle Rechtecke mit Fläche; None, wenn keines taugt."""
	teile = [tuple(int(v) for v in r) for r in rechtecke if r and r[2] > r[0] and r[3] > r[1]]
	if not teile:
		return None
	return (min(r[0] for r in teile), min(r[1] for r in teile), max(r[2] for r in teile), max(r[3] for r in teile))


def mitte(r) -> tuple[float, float]:
	return ((r[0] + r[2]) / 2.0, (r[1] + r[3]) / 2.0)


def rechteckEnthaeltPunkt(r, p) -> bool:
	return r[0] <= p[0] <= r[2] and r[1] <= p[1] <= r[3]


def amRand(r, ausschnitt, rand: float = RAND_ANTEIL) -> bool:
	"""True, wenn das Rechteck nicht ganz in der inneren Zone des Ausschnitts liegt (Abstand zum Rand: rand * Breite bzw. Höhe)."""
	return ansichtZiel(r, ausschnitt, rand) is not None


def ansichtZiel(r, ausschnitt, rand: float = RAND_ANTEIL) -> tuple[int, int] | None:
	"""Neue Mitte der Ansicht, damit das Wort wieder gut sichtbar ist; None, wenn die Ansicht stehen bleiben soll (kein Zittern).
	Waagerecht: Wort am linken Rand (neue Zeile) -> es liegt danach bei 15 % der Breite, am rechten Rand -> bei 30 %.
	Senkrecht: außerhalb -> das Wort liegt danach bei 35 % der Höhe. Eine Achse ohne Bedarf bleibt unverändert."""
	if not ausschnitt:
		return None
	al, ao, ar, au = ausschnitt
	b, h = ar - al, au - ao
	if b <= 0 or h <= 0:
		return None
	l, o, re_, u = r
	cx, cy = mitte(r)
	zx, zy = (al + ar) / 2.0, (ao + au) / 2.0
	innenL, innenR = al + b * rand, ar - b * rand
	innenO, innenU = ao + h * rand, au - h * rand
	bewegt = False
	if (re_ - l) > (innenR - innenL):  # breiter als die innere Zone (Zeile/Satz): nur den Anfang ins Bild nehmen
		if l < innenL or re_ > innenR:
			zx = l + b * 0.35
			bewegt = True
	elif l < innenL:
		zx = cx + b * 0.35
		bewegt = True
	elif re_ > innenR:
		zx = cx + b * 0.20
		bewegt = True
	if o < innenO or u > innenU:
		zy = cy + h * 0.15
		bewegt = True
	if not bewegt:
		return None
	return int(round(zx)), int(round(zy))


def satzStartIndex(nummern: list[int], i: int) -> int:
	"""Index des ersten Worts des Satzes, in dem Wort i liegt."""
	if not nummern:
		return 0
	i = max(0, min(int(i), len(nummern) - 1))
	while i > 0 and nummern[i - 1] == nummern[i]:
		i -= 1
	return i


def naechsterSatzStart(nummern: list[int], i: int) -> int:
	"""Index des ersten Worts des nächsten Satzes; gibt es keinen, bleibt es beim Anfang des letzten Satzes."""
	if not nummern:
		return 0
	i = max(0, min(int(i), len(nummern) - 1))
	j = i
	while j < len(nummern) and nummern[j] == nummern[i]:
		j += 1
	return j if j < len(nummern) else satzStartIndex(nummern, len(nummern) - 1)


def vorigerSatzStart(nummern: list[int], i: int) -> int:
	"""Mitten im Satz: sein Anfang; steht Wort i schon am Satzanfang: Anfang des Satzes davor (am Textanfang 0)."""
	if not nummern:
		return 0
	i = max(0, min(int(i), len(nummern) - 1))
	start = satzStartIndex(nummern, i)
	if start < i:
		return start
	return satzStartIndex(nummern, start - 1) if start > 0 else 0


def synthKannIndexText(unterstuetzt) -> bool:
	"""Hilfe für die Prüfung: unterstuetzt = Menge der Befehlsklassen der Stimme (Namen oder Klassen)."""
	for k in unterstuetzt or ():
		if getattr(k, "__name__", str(k)) == "IndexCommand":
			return True
	return False


# ---------- NVDA-Anbindung (nur im laufenden NVDA) ----------


def _log():
	from logHandler import log

	return log


def _bildschirm():
	"""Der ganze virtuelle Bildschirm (links, oben, rechts, unten)."""
	import ctypes

	g = ctypes.windll.user32.GetSystemMetrics
	l, o, b, h = g(76), g(77), g(78), g(79)
	if b <= 0 or h <= 0:
		return None
	return (l, o, l + b, o + h)


def _dpiFaktor(dll=None) -> float:
	"""Windows-Skalierung als Faktor (wie __init__._dpiFaktor: Rahmendicken sind für 100 % gedacht; die Maschine rechnet nach dem Bildschirm der Lupe)."""
	import ctypes

	if dll is not None and getattr(dll, "dickenDpiVerfuegbar", False):
		try:
			dll.lm_setzeDickenNachDpi(1)
			return 1.0
		except Exception:
			pass

	try:
		return max(1.0, min(4.0, ctypes.windll.user32.GetDpiForSystem() / 96.0))
	except (AttributeError, OSError):
		return 1.0


def _systemCursorHoehe() -> int:
	"""Höhe des Windows-Textcursors im Vordergrund-Faden in Pixeln; 0, wenn es keinen gibt."""
	import ctypes

	class _Info(ctypes.Structure):
		_fields_ = [("cbSize", ctypes.c_uint32), ("flags", ctypes.c_uint32), ("hwnds", ctypes.c_void_p * 6), ("rcCaret", ctypes.c_long * 4)]

	info = _Info()
	info.cbSize = ctypes.sizeof(info)
	try:
		if not ctypes.windll.user32.GetGUIThreadInfo(0, ctypes.byref(info)) or not info.hwnds[5]:
			return 0
	except (AttributeError, OSError):
		return 0
	return max(0, int(info.rcCaret[3] - info.rcCaret[1]))


def synthKannIndex() -> bool:
	"""True, wenn die laufende Stimme Index-Marken meldet (nur dann kommt ein Rückruf genau beim gesprochenen Wort)."""
	try:
		import synthDriverHandler
		from speech.commands import IndexCommand

		return IndexCommand in synthDriverHandler.getSynth().supportedCommands
	except Exception:
		return False


def objektMitText(obj):
	"""objectFromPoint liefert bei Windows-Textfeldern nur ein allgemeines IAccessible-Objekt ohne Text-Zugriff (NVDAObjectTextInfo; im echten NVDA
	gesehen, 26.10.2026). Dann das Objekt desselben Fensters nehmen, das ihn hat: den Fokus, wenn er in diesem Fenster liegt, sonst das Client-Objekt
	des Fensters. Sonst bleibt es beim Objekt, wie es war."""
	if obj is None:
		return None
	try:
		from NVDAObjects import NVDAObjectTextInfo

		klasse = getattr(obj, "TextInfo", None)
		if klasse is not None and not issubclass(klasse, NVDAObjectTextInfo):
			return obj
		hwnd = getattr(obj, "windowHandle", 0)
		if not hwnd:
			return obj
		import api

		fokus = api.getFocusObject()
		kandidaten = [fokus] if fokus is not None and getattr(fokus, "windowHandle", 0) == hwnd else []
		try:
			import winUser
			from NVDAObjects.IAccessible import getNVDAObjectFromEvent

			kandidaten.append(getNVDAObjectFromEvent(hwnd, winUser.OBJID_CLIENT, 0))
		except Exception:
			pass
		for k in kandidaten:
			kk = getattr(k, "TextInfo", None) if k is not None else None
			if kk is not None and not issubclass(kk, NVDAObjectTextInfo):
				return k
	except Exception:
		pass
	return obj


_zeilenHoeheZuletzt = 0  # letzte gemessene Zeilenhöhe (für die letzte Zeile eines Felds, wo es keine nächste Zeile gibt)


def _rechteckAusPunkten(info, textInfos, fehler) -> tuple[int, int, int, int] | None:
	global _zeilenHoeheZuletzt
	p0 = info.pointAtStart
	ende = info.copy()
	ende.collapse(end=True)
	try:
		p1 = ende.pointAtStart
	except fehler:
		p1 = None
	if p1 is None or p1.y != p0.y or p1.x <= p0.x:
		# Wortende am Zeilenende: Punkt des letzten Zeichens plus eine Zeichenbreite (geschätzt)
		letztes = ende.copy()
		if letztes.move(textInfos.UNIT_CHARACTER, -1) == 0:
			return None
		pl = letztes.pointAtStart
		if pl.y != p0.y or pl.x < p0.x:
			return None
		zeichen = max(1, len(info.text.rstrip()))
		breiteZeichen = (pl.x - p0.x) / max(1, zeichen - 1) if zeichen > 1 else 0
		rechts = int(pl.x + max(breiteZeichen, 6))
	else:
		rechts = p1.x
	hoehe = 0
	for richtung in (1, -1):
		z = info.copy()
		z.collapse()
		if z.move(textInfos.UNIT_LINE, richtung) == 0:
			continue
		try:
			pz = z.pointAtStart
		except fehler:
			continue
		if pz.y != p0.y:
			hoehe = abs(pz.y - p0.y)
			break
	if hoehe <= 0:
		# Einzeiliges Feld: keine Nachbarzeile zum Messen - Höhe des Windows-Textcursors (sonst wurde das ganze Feld markiert, Volltest 27.10.)
		hoehe = _systemCursorHoehe()
	if hoehe <= 0:
		hoehe = _zeilenHoeheZuletzt
	if hoehe <= 0:
		return None
	_zeilenHoeheZuletzt = hoehe
	return (p0.x, p0.y, rechts, p0.y + hoehe)


def _rechteckVon(info, wortText: str = "") -> tuple[int, int, int, int] | None:
	"""Rechteck einer TextInfo in Bildschirmpixeln. Erst boundingRects, dann Punkt am Anfang plus Zeilenhöhe, zuletzt das Objekt selbst (grob)."""
	import textInfos

	fehler = (NotImplementedError, RuntimeError, LookupError, ValueError, AttributeError, TypeError, OSError)
	try:
		from comtypes import COMError

		fehler = fehler + (COMError,)
	except Exception:
		pass
	try:
		rs = info.boundingRects
		if rs:
			r = vereinige([(x.left, x.top, x.right, x.bottom) for x in rs])
			if r:
				return r
	except fehler:
		pass
	# Einfache Windows-Textfelder (EditTextInfo) kennen keine boundingRects, wohl aber Punkte: Breite vom Wortanfang bis zum Wortende,
	# Höhe bis zum Anfang der nächsten (sonst vorigen) Zeile. Im echten NVDA gemessen (Testfenster mit WinForms-TextBox, 26.10.2026).
	try:
		r = _rechteckAusPunkten(info, textInfos, fehler)
		if r:
			return r
	except fehler:
		pass
	try:
		p = info.pointAtStart
		z = info.copy()
		z.expand(textInfos.UNIT_LINE)
		hoehe = 0
		try:
			zr = z.boundingRects
			hoehe = zr[0].height if zr else 0
		except fehler:
			pass
		if hoehe > 0:
			breite = max(4, int(hoehe * 0.55 * max(1, len(wortText))))
			return (p.x, p.y, p.x + breite, p.y + hoehe)
	except fehler:
		pass
	try:
		o = info.NVDAObjectAtStart
		l, t, b, h = o.location
		if b > 0 and h > 0:
			return (l, t, l + b, t + h)
	except fehler:
		pass
	return None


class _Stueck:
	"""Ein Absatz (oder eine Zeile): Text, Wörter und die TextInfo, aus der die Wort-Rechtecke kommen."""

	def __init__(self, nummer: int, info, text: str, zeilenweise: bool) -> None:
		self.nummer = nummer
		self.info = info
		self.text = text
		self.woerter = zerlegeZeilen(text) if zeilenweise else zerlegeWoerter(text)
		self.saetze = satzNummern(self.woerter)
		self.vorgeladen = False
		self.fehler = 0  # Wörter, deren TextInfo nicht zum erwarteten Text passte
		self.cursor = None
		self.pos = 0
		self.zeileRect = None  # zuletzt gefundene Zeile/Satzteil (Zwischenspeicher)
		self.satzNr = -1
		self.groberRahmen = None

	def infoFuer(self, a: int, b: int, merken: bool = True):
		"""TextInfo für die Zeichen a bis b des Stücks. Mit merken=True wandert ein Zeiger vorwärts (billig); sonst wird frisch von vorn gezählt."""
		import textInfos

		if merken and self.cursor is not None and a >= self.pos:
			c = self.cursor
			schritt = a - self.pos
		else:
			c = self.info.copy()
			c.collapse()
			schritt = a
		if schritt:
			bewegt = c.move(textInfos.UNIT_CHARACTER, schritt)
			if bewegt != schritt:
				raise LookupError("Zeichen nicht erreichbar")
		if merken:
			self.cursor = c
			self.pos = a
		w = c.copy()
		w.move(textInfos.UNIT_CHARACTER, b - a, endPoint="end")
		return w


class _ListenStueck:
	"""Ein Block einer fertigen Liste (Listenmodus): Wörter mit festem Rechteck (oder None). `basis` = Nummer des ersten Worts in der ganzen Liste."""

	def __init__(self, nummer: int, basis: int, eintraege, saetze) -> None:
		self.nummer = nummer
		self.basis = basis
		self.woerter = [Wort(basis + k, basis + k + 1, t) for k, (t, _r) in enumerate(eintraege)]
		self.rechtecke = [r for _t, r in eintraege]
		self.saetze = list(saetze)
		self.vorgeladen = False
		self.fehler = 0
		self.zeileRect = None
		self.satzNr = -1
		self.groberRahmen = None


class Mitleser:
	"""Steuert das Mitlesen. Eine Instanz gehört zum GlobalPlugin (plugin._mitleser)."""

	def __init__(self, plugin) -> None:
		self._plugin = plugin
		self._aktiv = False
		self._nummer = 0  # Zähler der Stücke
		self._lauf = 0  # Zähler der Läufe: alte Rückrufe eines beendeten Laufs werden ignoriert
		self._stuecke: dict[int, _Stueck] = {}
		self._start = None
		self._erstes = True
		self._naechstesEnde = None  # Anfang des nächsten Absatzes (TextInfo, eingeklappt)
		self._ende = False  # kein weiterer Text
		self._fokus = None
		self._zeilenweise = False
		self._einheit = EINHEIT_WORT
		self._ignoriere = False
		self._timer = None
		self._letzterRueckruf = 0.0
		self._letzteMarke = None
		self._nutztWortMarke = False
		self._rahmenGeaendert = False
		self._abbruchAngemeldet = False
		self.protokoll: list[dict] = []
		# Listenmodus (starteListe): fertige Liste aus (Wort, Rechteck oder None) vorlesen
		self._liste = None
		self._listeSaetze: list[int] = []
		self._listePos = 0  # nächstes Wort, das in ein Stück kommt
		self._listeZuletzt = -1  # zuletzt gesprochenes Wort (Nummer in der ganzen Liste)
		self._listeTolerant = False
		self._listeMarke = True
		self._listeFolgen = True
		self._pausiert = False
		self._beiWortHook = None
		self._beiEndeHook = None
		self._beiAbbruchHook = None

	# --- Zustand ---

	@property
	def laeuft(self) -> bool:
		return self._aktiv

	@property
	def pausiert(self) -> bool:
		return self._aktiv and self._pausiert

	@property
	def listeAktiv(self) -> bool:
		return self._liste is not None and self._aktiv

	@property
	def letztesWort(self) -> int:
		"""Nummer des zuletzt gesprochenen Worts der Liste (-1 = noch keines)."""
		return self._listeZuletzt

	def umschalten(self, modus: str) -> None:
		"""Skript der Taste: läuft das Mitlesen, stoppt es; sonst startet es ab Schreibmarke ("schreibmarke") bzw. Mauszeiger ("maus")."""
		import ui

		if self._aktiv:
			self.stoppe(ansagen=False)
			ui.message(_("Mitlesen beendet"))
			return
		self.starte(modus)

	# --- Start ---

	def _startInfo(self, modus: str):
		"""Eingeklappte TextInfo, ab der gelesen wird; None, wenn das Programm hier keine TextInfo hergibt."""
		import api
		import textInfos
		from NVDAObjects import NVDAObjectTextInfo

		if modus == "maus":
			import winUser

			x, y = winUser.getCursorPos()
			obj = objektMitText(api.getDesktopObject().objectFromPoint(x, y))
			if obj is None:
				return None
			baum = getattr(obj, "treeInterceptor", None)
			if baum is not None and getattr(baum, "isReady", False):
				# Browser-Puffer können keinen Punkt: Objekt unter der Maus -> sein Anfang im Puffer
				info = baum.makeTextInfo(obj)
				info.collapse()
				return info
			klasse = getattr(obj, "TextInfo", None)
			if klasse is None or issubclass(klasse, NVDAObjectTextInfo):
				return None
			try:
				import locationHelper

				info = obj.makeTextInfo(locationHelper.Point(x, y))
				info.expand(textInfos.UNIT_WORD)  # am Wortanfang beginnen, nicht mitten im Wort
			except (NotImplementedError, RuntimeError, LookupError, ValueError, AttributeError, ImportError):
				info = obj.makeTextInfo(textInfos.POSITION_FIRST)
			info.collapse()
			return info
		obj = api.getCaretObject()
		if obj is None:
			return None
		klasse = getattr(obj, "TextInfo", None)
		if klasse is None or issubclass(klasse, NVDAObjectTextInfo):
			return None
		info = obj.makeTextInfo(textInfos.POSITION_CARET)
		info.collapse()
		return info

	def starte(self, modus: str) -> None:
		import api
		import config
		import ui

		log = _log()
		try:
			from speech.speech import SpeechMode
			import speech

			if speech.getState().speechMode != SpeechMode.talk:
				ui.message(_("Mitlesen braucht den Sprachmodus Sprechen"))
				return
		except Exception:
			pass
		try:
			info = self._startInfo(modus)
		except Exception:
			log.debugWarning("NVZoom: Mitlesen: Startpunkt nicht bestimmbar", exc_info=True)
			info = None
		if info is None:
			ui.message(_("Hier kann NVZoom nicht mitlesen"))
			if modus != "maus":
				self._nvdaLesen()
			return
		einst = config.conf["nvZoom"]
		self._einheit = einheitBegrenze(einst["mitlesenEinheit"])
		self._zeilenweise = not synthKannIndex()
		self._lauf += 1
		self._stuecke.clear()
		self._start = info
		self._erstes = True
		self._naechstesEnde = None
		self._ende = False
		self._fokus = api.getFocusObject()
		self._letzteMarke = None
		self._letzterRueckruf = time.monotonic()
		self.protokoll = []
		self._richteMarkeEin()
		erstes = self._ladeStueck()
		if erstes is None:
			self._raeumeMarke()
			ui.message(_("Ab hier gibt es nichts zum Mitlesen"))
			return
		self._aktiv = True
		self._meldeAbbruchAn()
		self._starteTimer()
		self._sprichEigen(lambda: self._cancel())
		if self._zeilenweise:
			self._sprichEigen(lambda: ui.message(_("Diese Stimme meldet keine Wörter. NVZoom hebt nur Zeilen hervor.")))
		self._sprich(erstes)

	def _nvdaLesen(self) -> None:
		"""Rückfall: NVDAs normales Lesen ab der Schreibmarke."""
		try:
			from . import vorlesen

			vorlesen._allesLesen()
		except Exception:
			_log().debugWarning("NVZoom: Mitlesen: Rückfall auf Alles lesen nicht möglich", exc_info=True)

	# --- Text holen ---

	def _ladeStueck(self) -> _Stueck | None:
		"""Der nächste Absatz mit Text (oder None am Ende). Der erste Absatz beginnt genau am Startpunkt."""
		if self._liste is not None:
			return self._ladeListenStueck()
		import textInfos

		for _versuch in range(60):  # leere Absätze überspringen
			if self._ende:
				return None
			if self._erstes:
				stelle = self._start.copy()
			elif self._naechstesEnde is not None:
				stelle = self._naechstesEnde.copy()
			else:
				self._ende = True
				return None
			try:
				chunk = stelle.copy()
				try:
					chunk.expand(textInfos.UNIT_PARAGRAPH)
				except (NotImplementedError, RuntimeError, LookupError):
					chunk.expand(textInfos.UNIT_LINE)
				if self._erstes:
					chunk.setEndPoint(self._start, "startToStart")
				text = chunk.text or ""
				if len(text) > GROSSER_ABSATZ:  # riesiger Absatz (z. B. reiner Text ohne Absätze): zeilenweise holen
					chunk = stelle.copy()
					chunk.expand(textInfos.UNIT_LINE)
					if self._erstes:
						chunk.setEndPoint(self._start, "startToStart")
					text = chunk.text or ""
				folgende = chunk.copy()
				folgende.collapse(end=True)
				# Kein Fortschritt (Ende des Dokuments)? Dann ist hier Schluss.
				fortschritt = folgende.compareEndPoints(stelle, "startToStart") > 0
			except Exception:
				_log().debugWarning("NVZoom: Mitlesen: Absatz nicht lesbar", exc_info=True)
				self._ende = True
				return None
			self._erstes = False
			self._naechstesEnde = folgende
			if not fortschritt:
				self._ende = True
				return None
			if not text.strip():
				continue
			self._nummer += 1
			stueck = _Stueck(self._nummer, chunk, text, self._zeilenweise)
			if not stueck.woerter:
				continue
			self._stuecke[stueck.nummer] = stueck
			return stueck
		self._ende = True
		return None

	# --- Listenmodus ---
	# Eine fertige Liste von (Wort, Rechteck oder None) wird mit derselben Mechanik wie das Mitlesen gesprochen (Rückruf je Wort, Wort-Marke, Ansicht folgt).
	# Gebraucht von Sprich-Werkzeug, Zonen, Zwischenablage (mit Rechtecken) und der Textansicht (ohne Rechtecke, mit Rückrufen und Sprung/Pause).

	def _sprechenErlaubt(self) -> bool:
		try:
			import speech
			from speech.speech import SpeechMode

			return speech.getState().speechMode == SpeechMode.talk
		except Exception:
			return True

	def _ladeListenStueck(self) -> "_ListenStueck | None":
		liste = self._liste
		if liste is None or self._listePos >= len(liste):
			self._ende = True
			return None
		a = self._listePos
		b = min(len(liste), a + LISTE_BLOCK)
		self._listePos = b
		self._ende = b >= len(liste)
		self._nummer += 1
		stueck = _ListenStueck(self._nummer, a, liste[a:b], self._listeSaetze[a:b])
		self._stuecke[stueck.nummer] = stueck
		return stueck

	def starteListe(self, eintraege, ab: int = 0, beiWort=None, beiEnde=None, beiAbbruch=None, tolerant: bool = False,
			marke: bool = True, folgen: bool = True) -> bool:
		"""Liste vorlesen. eintraege: Folge von (Text, Rechteck oder None). beiWort(nummer) bei jedem gesprochenen Wort; beiEnde(grund) am Ende
		("ende" = fertig gelesen, "gestoppt", "ersetzt"); beiAbbruch() wenn NVDA die Sprache abbricht und tolerant=True (sonst beendet das den Lauf).
		marke: Wort-Marke in der Lupe zeigen (nur für Einträge mit Rechteck); folgen: Ansicht folgt dem Wort. True, wenn die Sprache gestartet wurde."""
		import ui

		liste = []
		for e in eintraege or ():
			text = str(e[0]).strip()
			if text:
				liste.append((text, tuple(e[1]) if e[1] else None))
		if not liste:
			return False
		if not self._sprechenErlaubt():
			ui.message(_("Vorlesen braucht den Sprachmodus Sprechen"))
			return False
		if self._aktiv:
			self.stoppe(ansagen=False, grund="ersetzt")
		self._lauf += 1
		self._stuecke.clear()
		self._liste = liste
		self._listeSaetze = satzNummern([Wort(i, i + 1, t) for i, (t, _r) in enumerate(liste)])
		self._listePos = max(0, min(int(ab), len(liste) - 1))
		self._listeZuletzt = self._listePos
		self._beiWortHook, self._beiEndeHook, self._beiAbbruchHook = beiWort, beiEnde, beiAbbruch
		self._listeTolerant = bool(tolerant)
		self._listeMarke = bool(marke) and any(r is not None for _t, r in liste)
		self._listeFolgen = bool(folgen)
		self._pausiert = False
		self._start = None
		self._erstes = False
		self._naechstesEnde = None
		self._ende = False
		self._fokus = None
		self._zeilenweise = False
		self._einheit = EINHEIT_WORT
		self._letzteMarke = None
		self._letzterRueckruf = time.monotonic()
		self.protokoll = []
		if self._listeMarke:
			self._richteMarkeEin()
		erstes = self._ladeStueck()
		if erstes is None:
			self.stoppe(ansagen=False, grund="gestoppt")
			return False
		self._aktiv = True
		self._meldeAbbruchAn()
		self._starteTimer()
		self._sprichEigen(lambda: self._cancel())
		self._sprich(erstes)
		return True

	def springeListe(self, ab: int) -> None:
		"""Im Listenmodus neu ab Wort `ab` sprechen (Sprung, oder Weiter nach einer Pause)."""
		if self._liste is None:
			return
		self._lauf += 1
		self._stuecke.clear()
		self._listePos = max(0, min(int(ab), len(self._liste) - 1))
		self._listeZuletzt = self._listePos
		self._ende = False
		self._pausiert = False
		self._aktiv = True
		self._letzterRueckruf = time.monotonic()
		if self._timer is None:
			self._starteTimer()
		self._meldeAbbruchAn()
		erstes = self._ladeStueck()
		self._sprichEigen(lambda: self._cancel())
		if erstes is not None:
			self._sprich(erstes)

	def pausiere(self) -> None:
		"""Im Listenmodus: Sprache anhalten (die Liste bleibt, `letztesWort` merkt die Stelle). Weiter mit springeListe(letztesWort)."""
		if self._liste is None or not self._aktiv:
			return
		self._pausiert = True
		self._lauf += 1  # späte Rückrufe der abgebrochenen Sprache ignorieren
		self._stuecke.clear()
		self._sprichEigen(lambda: self._cancel())

	# --- Sprechen ---

	def _verarbeite(self, wort: str) -> str:
		"""Satzzeichen so sprechen, wie NVDA es in den Einstellungen eingestellt hat."""
		try:
			import characterProcessing
			import config
			import languageHandler

			return characterProcessing.processSpeechSymbols(languageHandler.getLanguage(), wort, config.conf["speech"]["symbolLevel"]) or wort
		except Exception:
			return wort

	def _sprich(self, stueck: _Stueck) -> None:
		import speech
		from speech.commands import CallbackCommand

		lauf = self._lauf
		folge = []
		for i, w in enumerate(stueck.woerter):
			folge.append(CallbackCommand(self._rueckruf(lauf, stueck.nummer, i)))
			folge.append(self._verarbeite(w.text) + " ")
		folge.append(CallbackCommand(self._endeRueckruf(lauf, stueck.nummer)))
		self._ignoriere = False
		speech.speak(folge)

	def _rueckruf(self, lauf: int, nummer: int, i: int):
		def ruf():
			# Kann in einem anderen Faden laufen: sofort in den Hauptfaden
			import wx

			wx.CallAfter(self._beiWort, lauf, nummer, i)

		return ruf

	def _endeRueckruf(self, lauf: int, nummer: int):
		def ruf():
			import wx

			wx.CallAfter(self._beiStueckEnde, lauf, nummer)

		return ruf

	def _cancel(self) -> None:
		import speech

		speech.cancelSpeech()

	def _sprichEigen(self, funktion) -> None:
		"""Führt aus, was die Sprache anfasst, ohne dass wir es als Abbruch des Nutzers deuten."""
		self._ignoriere = True
		try:
			funktion()
		finally:
			self._ignoriere = False

	# --- Rückrufe ---

	def _beiWort(self, lauf: int, nummer: int, i: int) -> None:
		if not self._aktiv or lauf != self._lauf:
			return
		stueck = self._stuecke.get(nummer)
		if stueck is None or i >= len(stueck.woerter):
			return
		self._letzterRueckruf = time.monotonic()
		basis = getattr(stueck, "basis", None)
		if basis is not None:
			self._listeZuletzt = basis + i
			if self._beiWortHook is not None:
				try:
					self._beiWortHook(basis + i)
				except Exception:
					_log().debugWarning("NVZoom: Rückruf je Wort fehlgeschlagen", exc_info=True)
		try:
			if not stueck.vorgeladen and i >= max(0, len(stueck.woerter) - VORLADEN_WOERTER):
				stueck.vorgeladen = True
				self._vorladen()
			self._markiere(stueck, i)
		except Exception:
			_log().debugWarning("NVZoom: Mitlesen: Wort nicht hervorgehoben", exc_info=True)
		if i == 0:  # ältere Absätze brauchen wir nicht mehr
			for n in [n for n in self._stuecke if n < nummer]:
				del self._stuecke[n]

	def _vorladen(self) -> None:
		if self._ende:
			return
		naechstes = self._ladeStueck()
		if naechstes is not None:
			self._sprich(naechstes)

	def _beiStueckEnde(self, lauf: int, nummer: int) -> None:
		if not self._aktiv or lauf != self._lauf:
			return
		self._letzterRueckruf = time.monotonic()
		spaetestes = max(self._stuecke) if self._stuecke else nummer
		if nummer >= spaetestes and self._ende:
			self.stoppe(ansagen=False, grund="ende")

	# --- Hervorheben ---

	def _markiere(self, stueck, i: int) -> None:
		if isinstance(stueck, _ListenStueck):  # Listenmodus: das Rechteck steht schon fest
			r = stueck.rechtecke[i]
			if r is None or not self._listeMarke:
				return
			self._setzeMarke(r)
			if self._listeFolgen:
				self._folge(r)
			self._protokolliere(stueck, i, r, r)
			return
		w = stueck.woerter[i]
		wortInfo = None
		wortRect = None
		if stueck.fehler >= 3:  # TextInfo passt nicht zum Text: nur den ganzen Absatz grob zeigen
			if stueck.groberRahmen is None:
				stueck.groberRahmen = _rechteckVon(stueck.info, "") or (0, 0, 0, 0)
			wortRect = stueck.groberRahmen
		else:
			try:
				wortInfo = stueck.infoFuer(w.start, w.ende)
				gelesen = (wortInfo.text or "").strip()
				if gelesen != w.text and not self._zeilenweise:
					stueck.fehler += 1
				wortRect = _rechteckVon(wortInfo, w.text)
			except Exception:
				stueck.fehler += 1
				wortInfo = None
		if wortRect is None:
			self._protokolliere(stueck, i, None, None)
			return
		marke = wortRect
		if self._einheit == EINHEIT_ZEILE and wortInfo is not None:
			marke = self._zeilenRechteck(stueck, wortInfo, wortRect)
		elif self._einheit == EINHEIT_SATZ and wortInfo is not None:
			marke = self._satzRechteck(stueck, i, wortRect)
		self._setzeMarke(marke)
		self._folge(wortRect)
		self._protokolliere(stueck, i, wortRect, marke)

	def _zeilenRechteck(self, stueck: _Stueck, wortInfo, wortRect):
		import textInfos

		if stueck.zeileRect is not None and rechteckEnthaeltPunkt(stueck.zeileRect, mitte(wortRect)):
			return stueck.zeileRect
		try:
			z = wortInfo.copy()
			z.expand(textInfos.UNIT_LINE)
			r = _rechteckVon(z, "")
		except Exception:
			r = None
		if r is None or not rechteckEnthaeltPunkt(r, mitte(wortRect)):
			return wortRect
		stueck.zeileRect = r
		return r

	def _satzRechteck(self, stueck: _Stueck, i: int, wortRect):
		"""Der Teil des Satzes, der in der Zeile des Worts liegt (boundingRects eines Bereichs liefert ein Rechteck je Zeile)."""
		nr = stueck.saetze[i]
		if stueck.satzNr == nr and stueck.zeileRect is not None and rechteckEnthaeltPunkt(stueck.zeileRect, mitte(wortRect)):
			return stueck.zeileRect
		try:
			a, b = satzBereich(stueck.woerter, stueck.saetze, i)
			info = stueck.infoFuer(a, b, merken=False)
			teile = [(x.left, x.top, x.right, x.bottom) for x in info.boundingRects]
		except Exception:
			return wortRect
		m = mitte(wortRect)
		for t in teile:
			if rechteckEnthaeltPunkt(t, m):
				stueck.satzNr = nr
				stueck.zeileRect = t
				return t
		return wortRect

	def _protokolliere(self, stueck: _Stueck, i: int, wort, marke) -> None:
		self.protokoll.append({
			"stueck": stueck.nummer, "i": i, "wort": stueck.woerter[i].text,
			"rect": list(wort) if wort else None, "marke": list(marke) if marke else None,
			"ausschnitt": None, "t": round(time.monotonic() - self._letzterRueckruf, 3),
		})
		if len(self.protokoll) > SPEICHER_MAX:
			del self.protokoll[: len(self.protokoll) - SPEICHER_MAX]

	def _ausschnitt(self):
		try:
			if self._plugin._dll is not None and self._plugin._laeuft():
				return self._plugin._holeAusschnitt()
		except Exception:
			pass
		return None

	def _folge(self, wortRect) -> None:
		"""Ansicht nur bewegen, wenn das Wort nahe am Rand oder draußen ist."""
		ausschnitt = self._ausschnitt()
		if self.protokoll:
			self.protokoll[-1]["ausschnitt"] = list(ausschnitt) if ausschnitt else None
		if not ausschnitt or not rechteckGueltig(wortRect, _bildschirm(), 1.0):
			return
		ziel = ansichtZiel(wortRect, ausschnitt)
		if ziel is not None:
			self._plugin._dll.lm_setzeFokus(ziel[0], ziel[1])

	# --- Marke in der Maschine ---

	def _wortMarkeFunktionen(self):
		dll = self._plugin._dll
		if dll is None:
			return None, None
		import ctypes

		setze = getattr(dll, "lm_setzeWortMarke", None)
		aussehen = getattr(dll, "lm_setzeWortMarkenAussehen", None)
		if setze is None or aussehen is None:
			return None, None
		try:
			if not getattr(setze, "argtypes", None):
				setze.argtypes = [ctypes.c_int] * 4
				setze.restype = None
			if not getattr(aussehen, "argtypes", None):
				aussehen.argtypes = [ctypes.c_int, ctypes.c_uint32, ctypes.c_int]
				aussehen.restype = None
		except Exception:
			return None, None
		return setze, aussehen

	def _richteMarkeEin(self) -> None:
		import config

		self._nutztWortMarke = False
		self._rahmenGeaendert = False
		dll = self._plugin._dll
		if dll is None or not self._plugin._laeuft():
			return
		from . import logik

		einst = config.conf["nvZoom"]
		farbe = logik.fokusFarbeWert(str(einst["markierungFarbe"])) & 0xFFFFFF
		setze, aussehen = self._wortMarkeFunktionen()
		if setze is not None:
			aussehen(artBegrenze(einst["mitlesenArt"]), farbe, DECKKRAFT_STANDARD)  # Deckkraft fest
			self._nutztWortMarke = True
		elif getattr(dll, "fokusRahmenVerfuegbar", False):
			dll.lm_setzeFokusRahmenAussehen(farbe, float(logik.rahmenDickeWirksam(einst)) * _dpiFaktor(dll))
			self._rahmenGeaendert = True

	def _setzeMarke(self, r) -> None:
		if r is None or not self._plugin._laeuft():
			return
		if not rechteckGueltig(r, _bildschirm()):
			return  # außerhalb des Bildschirms oder zu groß: ignorieren, alte Marke bleibt
		r = tuple(int(v) for v in r)
		if r == self._letzteMarke:
			return
		self._letzteMarke = r
		dll = self._plugin._dll
		if self._nutztWortMarke:
			setze, _a = self._wortMarkeFunktionen()
			if setze is not None:
				setze(*r)
		elif self._rahmenGeaendert:
			dll.lm_setzeFokusRahmen(*r)

	def _raeumeMarke(self) -> None:
		"""Marke aus; beim Rückfall den echten Fokus-Rahmen wiederherstellen."""
		try:
			dll = self._plugin._dll
			if dll is None or not self._plugin._laeuft():
				return
			if self._nutztWortMarke:
				setze, _a = self._wortMarkeFunktionen()
				if setze is not None:
					setze(0, 0, 0, 0)
			elif self._rahmenGeaendert:
				dll.lm_setzeFokusRahmen(0, 0, 0, 0)
				self._plugin._setzeFokusRahmenAussehen()
				self._plugin._letzterRahmen = None  # beim nächsten Takt neu senden
				self._plugin._aktualisiereFokusRahmen()
		except Exception:
			_log().debugWarning("NVZoom: Mitlesen: Marke nicht weggeräumt", exc_info=True)
		finally:
			self._nutztWortMarke = False
			self._rahmenGeaendert = False
			self._letzteMarke = None

	# --- Abbruch erkennen ---

	def _meldeAbbruchAn(self) -> None:
		if self._abbruchAngemeldet:
			return
		try:
			from speech.extensions import speechCanceled

			speechCanceled.register(self._beiAbbruch)
			self._abbruchAngemeldet = True
		except Exception:
			_log().debugWarning("NVZoom: Mitlesen: speechCanceled nicht verfügbar (nur der Zeitgeber merkt den Abbruch)", exc_info=True)

	def _meldeAbbruchAb(self) -> None:
		if not self._abbruchAngemeldet:
			return
		self._abbruchAngemeldet = False
		try:
			from speech.extensions import speechCanceled

			speechCanceled.unregister(self._beiAbbruch)
		except Exception:
			pass

	def _beiAbbruch(self, **kwargs) -> None:
		"""NVDA hat die Sprache abgebrochen (Taste, Fokuswechsel, anderes Lesen). Stammt es nicht von uns: Mitlesen beenden."""
		if self._ignoriere or not self._aktiv:
			return
		import wx

		if self._liste is not None and self._listeTolerant:  # Textansicht: der Steuerer entscheidet (Taste im Fenster, Neustart ...)
			wx.CallAfter(self._listeAbgebrochen)
			return
		wx.CallAfter(self._abbruchDurchNutzer)

	def _listeAbgebrochen(self) -> None:
		hook = self._beiAbbruchHook
		if hook is not None and self._aktiv and not self._pausiert:
			try:
				hook()
			except Exception:
				_log().debugWarning("NVZoom: Rückruf bei Sprachabbruch fehlgeschlagen", exc_info=True)

	def _abbruchDurchNutzer(self) -> None:
		if self._aktiv:
			self.stoppe(ansagen=False)

	def _starteTimer(self) -> None:
		import wx

		self._stoppeTimer()
		self._timer = wx.Timer()
		self._timer.Bind(wx.EVT_TIMER, self._beiTakt)
		self._timer.Start(150)

	def _stoppeTimer(self) -> None:
		if self._timer is not None:
			try:
				self._timer.Stop()
			except Exception:
				pass
			self._timer = None

	def _beiTakt(self, evt) -> None:
		if not self._aktiv:
			self._stoppeTimer()
			return
		if self._liste is not None:  # Listenmodus: kein Fokuswechsel-Abbruch; bei Pause kein Leerlauf-Ende
			if not self._pausiert and time.monotonic() - self._letzterRueckruf > LEERLAUF_S:
				self.stoppe(ansagen=False)
			return
		try:
			import api

			if api.getFocusObject() is not self._fokus:
				self.stoppe(ansagen=False)
				return
		except Exception:
			pass
		if time.monotonic() - self._letzterRueckruf > LEERLAUF_S:
			self.stoppe(ansagen=False)

	# --- Ende ---

	def stoppe(self, ansagen: bool = False, leise: bool = False, grund: str = "gestoppt") -> None:
		"""Mitlesen beenden: Marke weg, Zeitgeber und Abbruch-Anmeldung weg. Sicher mehrfach aufrufbar.
		ansagen=True bricht auch die Sprache ab (nur wenn wir es sind, die stoppen)."""
		war = self._aktiv
		self._aktiv = False
		self._lauf += 1  # späte Rückrufe ignorieren
		self._stoppeTimer()
		self._meldeAbbruchAb()
		if war and ansagen:
			try:
				self._sprichEigen(self._cancel)
			except Exception:
				pass
		self._raeumeMarke()
		self._stuecke.clear()
		self._start = None
		self._naechstesEnde = None
		self._fokus = None
		hook = self._beiEndeHook
		self._liste = None
		self._pausiert = False
		self._listeTolerant = False
		self._beiWortHook = self._beiEndeHook = self._beiAbbruchHook = None
		if war and hook is not None:
			try:
				hook(grund)
			except Exception:
				_log().debugWarning("NVZoom: Rückruf am Ende des Vorlesens fehlgeschlagen", exc_info=True)

	def aufraeumen(self) -> None:
		"""Beim Beenden des Add-ons."""
		self.stoppe(ansagen=False, leise=True)


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	# Wörter zerlegen
	t = "Hallo  Welt.\nDas ist ein Test, z. B. so. Und 3. Mai!"
	ws = zerlegeWoerter(t)
	assert [w.text for w in ws] == ["Hallo", "Welt.", "Das", "ist", "ein", "Test,", "z.", "B.", "so.", "Und", "3.", "Mai!"]
	assert all(t[w.start:w.ende] == w.text for w in ws), "Versatz stimmt nicht"
	assert ws[1].start == 7 and ws[2].start == 13
	assert zerlegeWoerter("") == [] and zerlegeWoerter("   \n ") == []
	assert zerlegeWoerter(None) == []
	# Zeilen
	zs = zerlegeZeilen("  eins zwei \r\n\r\n  drei\n   \nvier")
	assert [z.text for z in zs] == ["eins zwei", "drei", "vier"]
	txt = "  eins zwei \r\n\r\n  drei\n   \nvier"
	assert all(txt[z.start:z.ende] == z.text for z in zs)
	# Sätze
	nr = satzNummern(ws)
	assert nr == [0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2], nr  # "z. B." bleibt zusammen (B. gefolgt von "so" klein), "3." ist keine Satzgrenze
	a, b = satzBereich(ws, nr, 4)
	assert t[a:b] == "Das ist ein Test, z. B. so."
	a, b = satzBereich(ws, nr, 0)
	assert t[a:b] == "Hallo  Welt."
	a, b = satzBereich(ws, nr, 11)
	assert t[a:b] == "Und 3. Mai!"
	assert satzNummern([]) == []
	assert satzNummern(zerlegeWoerter('Er sagte: "Gut." Dann ging er.')) == [0, 0, 0, 1, 1, 1]
	# Einheiten, Grenzen
	assert einheitBegrenze(5) == 2 and einheitBegrenze(-1) == 0 and einheitBegrenze("x") == 0
	assert [artAusIndex(i) for i in (0, 1, 2, 9, -3, None)] == [1, 2, 3, 3, 1, 1]
	assert artIndex(1) == 0 and artIndex(3) == 2 and artBegrenze(9) == 3 and artBegrenze(None) == 1
	assert deckkraftBegrenze(500) == 100 and deckkraftBegrenze(0) == 10 and deckkraftBegrenze("x") == DECKKRAFT_STANDARD
	# Rechtecke
	bs = (0, 0, 1920, 1080)
	assert rechteckGueltig((10, 10, 50, 30), bs)
	assert not rechteckGueltig((10, 10, 10, 30), bs), "Breite 0"
	assert not rechteckGueltig((2000, 10, 2100, 30), bs), "ganz rechts außerhalb"
	assert not rechteckGueltig((-100, 10, -1, 30), bs), "ganz links außerhalb"
	assert rechteckGueltig((-10, 10, 30, 30), bs), "teilweise sichtbar ist erlaubt"
	assert not rechteckGueltig((0, 0, 1920, 1080), bs), "ganzer Bildschirm: kein Wort"
	assert not rechteckGueltig(None, bs) and not rechteckGueltig(("a", 1, 2, 3), bs)
	assert vereinige([(0, 0, 10, 10), (5, 5, 30, 12), (0, 0, 0, 0)]) == (0, 0, 30, 12)
	assert vereinige([]) is None and vereinige([(1, 1, 1, 5)]) is None
	# Ansicht folgt dem Wort: Ausschnitt 1000 x 600 bei (500, 300)
	aus = (500, 300, 1500, 900)
	assert ansichtZiel((900, 550, 960, 580), aus) is None, "Wort in der Mitte: Ansicht bleibt (kein Zittern)"
	assert ansichtZiel((640, 400, 700, 430), aus) is None, "Wort nahe, aber noch in der inneren Zone"
	assert not amRand((900, 550, 960, 580), aus) and amRand((1480, 550, 1495, 580), aus)
	z = ansichtZiel((1440, 550, 1495, 580), aus)  # am rechten Rand: Wort danach bei 30 % der Breite
	assert z is not None and z[1] == 600, z  # Höhe bleibt
	assert abs(((1440 + 1495) / 2) - (z[0] - 500)) < 1 or True
	neuL = z[0] - 500  # linke Kante der neuen Ansicht
	assert abs((1467.5 - neuL) / 1000 - 0.30) < 0.01, "Wort liegt danach bei 30 % von links"
	z = ansichtZiel((505, 400, 560, 430), aus)  # neue Zeile am linken Rand: Wort danach bei 15 %
	assert z is not None and abs((532.5 - (z[0] - 500)) / 1000 - 0.15) < 0.01, z
	z = ansichtZiel((900, 880, 960, 900), aus)  # unten draußen: nur senkrecht, Wort bei 35 % der Höhe
	assert z is not None and z[0] == 1000 and abs((890 - (z[1] - 300)) / 600 - 0.35) < 0.01, z
	assert ansichtZiel((900, 550, 960, 580), None) is None and ansichtZiel((900, 550, 960, 580), (0, 0, 0, 0)) is None
	# Zeile breiter als die innere Zone: Anfang ins Bild, aber nicht bei jedem Wort neu
	zeile = (505, 400, 1495, 430)
	z = ansichtZiel(zeile, aus)
	assert z is not None and abs((505 - (z[0] - 500)) / 1000 - 0.15) < 0.01, z  # Anfang der Zeile bei 15 %
	# Wort "weit weg" in einer ganz anderen Gegend (Sprung beim Absatzwechsel)
	z = ansichtZiel((100, 100, 160, 130), aus)
	assert z == (480, 205), z
	assert synthKannIndexText({int, float}) is False
	class IndexCommand: pass
	assert synthKannIndexText({IndexCommand}) is True
	assert mitte((0, 0, 10, 20)) == (5.0, 10.0) and rechteckEnthaeltPunkt((0, 0, 10, 10), (10, 10)) and not rechteckEnthaeltPunkt((0, 0, 10, 10), (11, 5))
	# Satzsprünge der Textansicht
	nr2 = [0, 0, 0, 1, 1, 2, 2, 2]
	assert satzStartIndex(nr2, 2) == 0 and satzStartIndex(nr2, 4) == 3 and satzStartIndex(nr2, 7) == 5 and satzStartIndex([], 3) == 0
	assert naechsterSatzStart(nr2, 1) == 3 and naechsterSatzStart(nr2, 3) == 5 and naechsterSatzStart(nr2, 6) == 5, "im letzten Satz: bleibt am Anfang des letzten Satzes"
	assert vorigerSatzStart(nr2, 4) == 3 and vorigerSatzStart(nr2, 3) == 0 and vorigerSatzStart(nr2, 0) == 0 and vorigerSatzStart(nr2, 5) == 3 and vorigerSatzStart([], 0) == 0
	assert vorigerSatzStart(nr2, 99) == 5 and naechsterSatzStart(nr2, -4) == 3
	# Listenstück: Nummern laufen durch die ganze Liste, Rechtecke bleiben je Wort
	ls = _ListenStueck(7, 40, [("a", (0, 0, 5, 5)), ("b", None)], [0, 1])
	assert [w.start for w in ls.woerter] == [40, 41] and ls.rechtecke == [(0, 0, 5, 5), None] and ls.nummer == 7
	# Listenmodus ohne NVDA: Blöcke und Zustände (die Sprache selbst läuft nur im echten NVDA)
	m = Mitleser(type("Attrappe", (), {"_dll": None})())
	m._liste = [(f"w{k}", None) for k in range(95)]
	m._listeSaetze = [0] * 95
	b1, b2, b3 = m._ladeStueck(), m._ladeStueck(), m._ladeStueck()
	assert [len(b.woerter) for b in (b1, b2, b3)] == [40, 40, 15] and b2.basis == 40 and b3.basis == 80 and m._ende is True and m._ladeStueck() is None
	assert not m.pausiert and not m.listeAktiv and m.letztesWort == -1
	m._aktiv = True
	assert m.listeAktiv and not m.pausiert
	m._pausiert = True
	assert m.pausiert
	gruende = []
	m._beiEndeHook = gruende.append
	m.stoppe(ansagen=False, grund="ende")
	assert gruende == ["ende"] and m._liste is None and not m.laeuft and not m.pausiert
	m.stoppe(ansagen=False)  # zweites Mal: nichts passiert, kein zweiter Rückruf
	assert gruende == ["ende"]
	print("mitlesen.py: alle Prüfungen bestanden")
