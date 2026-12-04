# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Sprich-Werkzeug (wie ZoomTexts "Sprich-Werkzeug"): einen Bereich des Bildschirms wählen, der dann vorgelesen wird.
#
# Ein durchsichtiges Fenster liegt über dem ganzen Bildschirm (auswahlfenster.py). Mit der Maus einen Bereich aufziehen, oder mit der Tastatur:
# Pfeile verschieben einen Rahmen, Umschalt+Pfeile ändern seine Größe, Eingabe = fertig, Escape = abbrechen. Dann wird der Text im Bereich
# gesammelt (NVDA-Objekte, sonst Windows-Texterkennung) und mit Wort-Hervorhebung vorgelesen (lesehilfe.liesUndSprich).
# Das Auswahlfenster liegt auf dem echten Bildschirm und wird NICHT von der Lupe ausgenommen: man sieht es vergrößert. Alle Koordinaten sind
# echte Bildschirmpixel (die Lupe bildet die Maus vergrößert ab, die Koordinaten des Fensters bleiben die echten).
# Reine Rechenlogik wird unten geprüft:  python -I sprichwerkzeug.py

from __future__ import annotations

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

SCHRITT_KLEIN = 20  # Pixel je Pfeiltaste
SCHRITT_GROSS = 100  # mit Strg
ZUG_MINDEST = 6  # ein Zug kleiner als das (in Pixeln) gilt als Klick
KLICK_BREITE, KLICK_HOEHE = 240, 60  # Bereich um einen Klick
START_BREITE, START_HOEHE = 480, 200  # Rahmen, wenn man mit der Tastatur beginnt
RAHMEN_MINDEST = 24

ANLEITUNG = N_("Sprich-Werkzeug. Bereich mit der Maus aufziehen, oder mit den Pfeiltasten einen Rahmen verschieben, "
	"Umschalt und Pfeiltasten ändern die Größe, Strg macht größere Schritte. Eingabe liest vor, Escape bricht ab.")


def _halte(r, bildschirm):
	"""Rechteck in den Bildschirm schieben (Größe bleibt, solange sie hineinpasst)."""
	bl, bo, br, bu = bildschirm
	l, o, rr, u = r
	b, h = min(rr - l, br - bl), min(u - o, bu - bo)
	l = max(bl, min(l, br - b))
	o = max(bo, min(o, bu - h))
	return (int(l), int(o), int(l + b), int(o + h))


def rahmenStart(maus, bildschirm, breite: int = START_BREITE, hoehe: int = START_HOEHE):
	"""Startrahmen um die Mausposition (im Bildschirm gehalten)."""
	x, y = maus
	return _halte((x - breite // 2, y - hoehe // 2, x + breite // 2, y + hoehe // 2), bildschirm)


def rahmenVerschieben(r, dx: int, dy: int, bildschirm):
	return _halte((r[0] + dx, r[1] + dy, r[2] + dx, r[3] + dy), bildschirm)


def rahmenGroesse(r, dw: int, dh: int, bildschirm, mindest: int = RAHMEN_MINDEST):
	"""Rechte und untere Kante verschieben (Größe ändern); nie kleiner als `mindest`, nie über den Bildschirm hinaus."""
	l, o, rr, u = r
	rr = max(l + mindest, min(rr + dw, bildschirm[2]))
	u = max(o + mindest, min(u + dh, bildschirm[3]))
	return (int(l), int(o), int(rr), int(u))


def tastenSchritt(strg: bool) -> int:
	return SCHRITT_GROSS if strg else SCHRITT_KLEIN


def klickBereich(p, bildschirm, breite: int = KLICK_BREITE, hoehe: int = KLICK_HOEHE):
	"""Ein Klick ohne Ziehen: ein flacher Bereich um den Punkt (ein Wort oder eine Zeile)."""
	return rahmenStart(p, bildschirm, breite, hoehe)


def bereichAusZug(a, b, bildschirm):
	"""Von Punkt a nach Punkt b gezogen -> Bereich im Bildschirm; ein sehr kurzer Zug ist ein Klick."""
	l, o, r, u = (min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1]))
	if r - l < ZUG_MINDEST and u - o < ZUG_MINDEST:
		return klickBereich(b, bildschirm)
	bl, bo, br, bu = bildschirm
	return (int(max(bl, l)), int(max(bo, o)), int(min(br, r)), int(min(bu, u)))


def beschreibung(r) -> str:
	return _("{breite} mal {hoehe} Pixel bei {x}, {y}").format(breite=r[2] - r[0], hoehe=r[3] - r[1], x=r[0], y=r[1])


# ---------- NVDA-Anbindung ----------

_offen = None  # das gerade offene Auswahlfenster (eines zugleich)


def waehleBereich(beiFertig, titel: str | None = None, anleitung: str | None = None) -> bool:
	"""Zeigt das Auswahlfenster. titel/anleitung sind deutsche Texte (mit N_ markiert) und werden hier übersetzt. beiFertig(rechteck) mit dem gewählten Bereich, oder beiFertig(None) bei Abbruch. False, wenn schon eines offen ist."""
	global _offen
	import ui

	from . import mitlesen

	if _offen is not None:
		# Nur ein wirklich noch offenes Fenster sperrt: wurde es von außen geschlossen (ohne Rückruf), blieb Q sonst bis zum NVDA-Neustart
		# gesperrt ("Das Sprich-Werkzeug ist schon offen", Volltest 27.10.)
		try:
			lebt = bool(_offen) and _offen.IsShown() and not getattr(_offen, "_fertig", False)
		except RuntimeError:
			lebt = False
		if lebt:
			return False
		_offen = None
	titel = _(titel) if titel else _("NVZoom Sprich-Werkzeug")
	anleitung = _(anleitung if anleitung else ANLEITUNG)
	bildschirm = mitlesen._bildschirm()
	if bildschirm is None:
		ui.message(_("Der Bildschirm ist nicht lesbar"))
		return False

	def fertig(r):
		global _offen
		_offen = None
		beiFertig(r)

	from . import auswahlfenster

	_offen = auswahlfenster.AuswahlFenster(bildschirm, fertig, titel, anleitung)
	_offen.zeigen()
	ui.message(anleitung)
	return True


def abbrechen() -> None:
	"""Offenes Auswahlfenster schließen (beim Beenden des Add-ons)."""
	global _offen
	f, _offen = _offen, None
	if f is not None:
		try:
			f.abbrechen()
		except Exception:
			pass


def starte(plugin) -> None:
	"""Taste Q in der Schicht: Bereich wählen und vorlesen."""
	import ui
	import wx

	from . import lesehilfe

	if plugin._mitleser.laeuft:
		plugin._mitleser.stoppe(ansagen=True)

	def beiFertig(r):
		if r is None:
			ui.message(_("Abgebrochen"))
			return
		# Das Auswahlfenster erst verschwinden lassen, damit weder seine Fläche noch ein Rest davon in der Texterkennung landet
		wx.CallLater(300, lesehilfe.liesUndSprich, plugin, r)

	if not waehleBereich(beiFertig):
		ui.message(_("Das Sprich-Werkzeug ist schon offen"))


# ---------- Prüfungen (ohne NVDA) ----------

if __name__ == "__main__":
	bs = (0, 0, 1920, 1080)
	# Startrahmen um die Maus, im Bildschirm gehalten
	assert rahmenStart((960, 540), bs) == (720, 440, 1200, 640)
	assert rahmenStart((0, 0), bs) == (0, 0, 480, 200) and rahmenStart((1920, 1080), bs) == (1440, 880, 1920, 1080)
	assert rahmenStart((50, 50), (-1920, 0, 0, 1080)) == (-480, 0, 0, 200), "Maus rechts neben dem zweiten Bildschirm: Rahmen bleibt auf ihm"
	assert rahmenStart((5000, 5000), bs, 100, 50) == (1820, 1030, 1920, 1080)
	# Verschieben hält den Rahmen im Bildschirm
	r = (100, 100, 400, 300)
	assert rahmenVerschieben(r, 20, -20, bs) == (120, 80, 420, 280) and rahmenVerschieben(r, -500, 0, bs) == (0, 100, 300, 300)
	assert rahmenVerschieben(r, 0, 5000, bs) == (100, 880, 400, 1080) and rahmenVerschieben(r, 3000, 0, bs)[2] == 1920
	# Größe ändern: rechte/untere Kante, mindestens 24 Pixel, höchstens bis zum Bildschirmrand
	assert rahmenGroesse(r, 20, 40, bs) == (100, 100, 420, 340) and rahmenGroesse(r, -1000, -1000, bs) == (100, 100, 124, 124)
	assert rahmenGroesse(r, 5000, 5000, bs) == (100, 100, 1920, 1080)
	assert tastenSchritt(False) == 20 and tastenSchritt(True) == 100
	# Ziehen: beliebige Richtung, Rand abgeschnitten, kurzer Zug = Klick
	assert bereichAusZug((300, 400), (100, 200), bs) == (100, 200, 300, 400)
	assert bereichAusZug((-50, -50), (2500, 100), bs) == (0, 0, 1920, 100)
	k = bereichAusZug((500, 500), (502, 503), bs)
	assert k == klickBereich((502, 503), bs) == (382, 473, 622, 533), k
	assert bereichAusZug((10, 10), (400, 12), bs) == (10, 10, 400, 12), "breit und flach ist ein echter Zug (eine Zeile)"
	assert beschreibung((10, 20, 110, 70)) == "100 mal 50 Pixel bei 10, 20"
	print("sprichwerkzeug.py: alle Prüfungen bestanden")
