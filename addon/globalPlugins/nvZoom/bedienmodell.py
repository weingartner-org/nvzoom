# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Bedienfenster: reine Logik ohne wx und ohne NVDA (Farbthemen, Symbole, Texte), damit sie sich mit
# "python -I bedienmodell.py" prüfen lässt. Das Fenster selbst steht in bedienfenster.py.

from __future__ import annotations

import re
from typing import NamedTuple

try:
	from .sprache import _, N_, ngettext
except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
	_ = N_ = lambda s: s
	ngettext = lambda s, p, n: s if n == 1 else p

# ---------- Farbthemen ----------


class Thema(NamedTuple):
	grund: str  # Fenstergrund
	flaeche: str  # Kopf, Fuß, Zoom-Block, Listen
	kachel: str
	kachelAn: str  # Kachel, deren Funktion an ist
	linie: str
	text: str
	akzent: str
	akzentText: str  # Text auf dem Akzent
	fokus: str  # Fokus-Ring der Tastatur


THEMEN: dict[str, Thema] = {
	N_("Dunkel"): Thema("#0B0E13", "#141922", "#1B222D", "#2E2A10", "#3A4556", "#F4F6FA", "#FFD23F", "#111111", "#4DA3FF"),
	N_("Hell"): Thema("#F3F5F8", "#FFFFFF", "#FFFFFF", "#E3ECFF", "#8D99A8", "#0E1621", "#0B4FD6", "#FFFFFF", "#C2410C"),
	N_("Gelb auf Schwarz"): Thema("#000000", "#000000", "#000000", "#000000", "#FFFF00", "#FFFF00", "#FFFF00", "#000000", "#FFFFFF"),
}
THEMA_NAMEN = tuple(THEMEN)
THEMA_AUTO = N_("automatisch")  # folgt Windows: hell, dunkel oder hoher Kontrast
THEMA_WAHL = (THEMA_AUTO,) + THEMA_NAMEN  # Auswahl auf der Einstellungsseite; gespeichert wird der deutsche Name


def windowsThema() -> str:
	"""Thema, das zu den Einstellungen von Windows passt: hoher Kontrast = "Gelb auf Schwarz", sonst nach "Apps im hellen/dunklen Modus"; bei Fehlern "Dunkel"."""
	try:
		import ctypes

		class _HC(ctypes.Structure):
			_fields_ = [("cbSize", ctypes.c_uint), ("dwFlags", ctypes.c_uint), ("lpszDefaultScheme", ctypes.c_wchar_p)]

		hc = _HC(ctypes.sizeof(_HC), 0, None)
		if ctypes.windll.user32.SystemParametersInfoW(0x42, hc.cbSize, ctypes.byref(hc), 0) and hc.dwFlags & 1:  # SPI_GETHIGHCONTRAST, HCF_HIGHCONTRASTON
			return "Gelb auf Schwarz"
	except Exception:
		pass
	try:
		import winreg

		with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize") as schluessel:
			hell, _art = winreg.QueryValueEx(schluessel, "AppsUseLightTheme")
		return "Hell" if int(hell) else "Dunkel"
	except Exception:
		return "Dunkel"


def thema(name: str) -> Thema:
	if str(name) == "automatisch":
		name = windowsThema()
	return THEMEN.get(str(name), THEMEN["Dunkel"])


def farbe(hexText: str) -> tuple[int, int, int]:
	"""'#RRGGBB' -> (r, g, b)."""
	h = hexText.lstrip("#")
	return int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16)


def _helligkeit(rgb) -> float:
	def kanal(c: int) -> float:
		c = c / 255
		return c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4

	r, g, b = (kanal(c) for c in rgb)
	return 0.2126 * r + 0.7152 * g + 0.0722 * b


def kontrast(a: str, b: str) -> float:
	"""Kontrastverhältnis nach WCAG (1 bis 21)."""
	la, lb = sorted((_helligkeit(farbe(a)), _helligkeit(farbe(b))), reverse=True)
	return (la + 0.05) / (lb + 0.05)


# ---------- Symbole: 24er-Raster, Linienzüge im SVG-Pfadformat (ohne Bögen) plus Kreise ----------

SYMBOLE: dict[str, tuple[str, tuple[tuple[float, float, float], ...]]] = {
	"ansicht": ("M3 5h18v12H3z M8 21h8 M12 17v4", ()),
	"teilung": ("M3 5h18v14H3z M14 5v14", ()),
	"buch": ("M3 5h7l2 2v13l-2-2H3z M21 5h-7l-2 2v13l2-2h7z", ()),
	"farben": ("M12 3v18 M12 7h6 M12 11h8 M12 15h7", ((12, 12, 9),)),
	"glaettung": ("M3 12c3-6 6-6 9 0s6 6 9 0", ()),
	"schrift": ("M5 20L12 4l7 16 M8 14h8", ()),
	"lesezeile": ("M4 7h16 M4 12h16 M4 17h10", ()),
	"uebersicht": ("M3 4h18v16H3z M9 9h7v6H9z", ()),
	"lokator": ("M3 5h18v14H3z M12 8v8 M8 12h8", ()),
	"einfrieren": ("M12 2v20 M3.5 7l17 10 M3.5 17l17-10", ()),
	"maus": ("M5 3l14 8-6 2-2 6z", ()),
	"tropfen": ("M12 3c4 5 6 8 6 11c0 3.3-2.7 6-6 6s-6-2.7-6-6c0-3 2-6 6-11z", ()),
	"finder": ("", ((12, 12, 9), (12, 12, 4))),
	"marke": ("M9 4h6 M9 20h6 M12 4v16", ()),
	"fokus": ("M4 9V4h5 M15 4h5v5 M20 15v5h-5 M9 20H4v-5", ()),
	"mitfuehren": ("M4 12h14 M13 6l6 6-6 6", ()),
	"gleiten": ("M3 17c4 0 6-10 10-10s5 4 8 4", ()),
	"farbpaar": ("M3 3h11v11H3z M10 10h11v11H10z", ()),
	"hell": ("M12 2v2 M12 20v2 M2 12h2 M20 12h2 M5 5l1.5 1.5 M17.5 17.5L19 19 M5 19l1.5-1.5 M17.5 6.5L19 5", ((12, 12, 4),)),
	"kontrast": ("M12 3v18", ((12, 12, 9),)),
	"toenung": ("M3 3h18v18H3z M3 21L21 3", ()),
	"ausnehmen": ("M3 5h18v14H3z M3 9h18 M9 14h6", ()),
	"beleg": ("M4 8h4l2-3h4l2 3h4v11H4z", ((12, 14, 3),)),
	"status": ("M4 10v4 M8 7v10 M12 4v16 M16 7v10 M20 10v4", ()),
	"messwerte": ("M4 18c0-4.4 3.6-8 8-8s8 3.6 8 8 M12 18l4-6", ()),
	"qualitaet": ("M12 3l2.6 5.6 6 .7-4.5 4.1 1.2 6L12 16.6 6.7 19.4l1.2-6L3.4 9.3l6-.7z", ()),
	"rad": ("M8 3h8v18H8z M12 7v3", ()),
	"kamera": ("M3 7h4l2-3h6l2 3h4v13H3z", ((12, 13, 4),)),
	"ton": ("M9 18V5l11-2v13", ((6.5, 18, 2.5), (17.5, 16, 2.5))),
	"tasten": ("M3 6h18v12H3z M7 10h1 M11 10h1 M15 10h1 M7 14h10", ()),
	"holen": ("M12 3v18 M3 12h18 M9 6l3-3 3 3 M9 18l3 3 3-3", ()),
	"einstellungen": ("M4 6h9 M17 6h3 M4 12h3 M11 12h9 M4 18h11 M19 18h1 M15 4v4 M9 10v4 M17 16v4", ()),
	"liest": ("M4 9h4l5-4v14l-5-4H4z M16 9c1.3 1.3 1.3 4.7 0 6 M18.5 6.5c3 3 3 8 0 11", ()),
	"sprachmodus": ("M4 5h16v11H9l-5 4z M8 10h8", ()),
	"laut": ("M4 9h4l5-4v14l-5-4H4z M17 12h4 M19 10v4", ()),
	"stimme": ("M5 20c1-4 4-6 7-6s6 2 7 6", ((12, 8, 4),)),
	"satz": ("M8 5v8 M8 18v1 M14 7c0-2.7 5-2.7 5 0s-2.5 2.5-2.5 5v1 M16.5 18v1", ()),
	"lupe": ("M15 15l6 6 M7.5 10h5 M10 7.5v5", ((10, 10, 6.5),)),
	"zwischenablage": ("M8 4h8v3H8z M6 5H4v16h16V5h-2 M8 12h8 M8 16h6", ()),
}

_TEIL = re.compile(r"[A-DF-Za-df-z]|-?(?:\d+\.?\d*|\.\d+)(?:[eE]-?\d+)?")  # jeder Buchstabe außer e/E (Exponent)


def pfadTeile(d: str) -> list[list[tuple]]:
	"""SVG-Pfad (M, L, H, V, C, S, Z, groß und klein) -> Teilzüge aus ("M", x, y), ("L", x, y), ("C", x1, y1, x2, y2, x, y), ("Z",)."""
	teile: list[list[tuple]] = []
	zug: list[tuple] = []
	tokens = _TEIL.findall(d or "")
	i = 0
	befehl = ""
	x = y = sx = sy = 0.0
	letzteC: tuple[float, float] | None = None

	def zahl() -> float:
		nonlocal i
		if i >= len(tokens) or tokens[i].isalpha():
			raise ValueError(f"Zahl fehlt im Pfad: {d!r}")
		wert = float(tokens[i])
		i += 1
		return wert

	while i < len(tokens):
		if tokens[i].isalpha():
			befehl = tokens[i]
			i += 1
			if befehl in "Zz":
				if zug:
					zug.append(("Z",))
				x, y = sx, sy
				letzteC = None
				continue
		elif not befehl:
			raise ValueError(f"Pfad beginnt ohne Befehl: {d!r}")
		rel = befehl.islower()
		b = befehl.upper()
		if b == "M":
			nx, ny = zahl(), zahl()
			if rel:
				nx, ny = x + nx, y + ny
			if zug:
				teile.append(zug)
			zug = [("M", nx, ny)]
			x, y, sx, sy = nx, ny, nx, ny
			befehl = "l" if rel else "L"  # weitere Paare nach M sind Linien
			letzteC = None
		elif b == "L":
			nx, ny = zahl(), zahl()
			if rel:
				nx, ny = x + nx, y + ny
			zug.append(("L", nx, ny))
			x, y = nx, ny
			letzteC = None
		elif b == "H":
			nx = zahl()
			x = x + nx if rel else nx
			zug.append(("L", x, y))
			letzteC = None
		elif b == "V":
			ny = zahl()
			y = y + ny if rel else ny
			zug.append(("L", x, y))
			letzteC = None
		elif b in "CS":
			if b == "C":
				x1, y1 = zahl(), zahl()
				if rel:
					x1, y1 = x + x1, y + y1
			else:  # S: erster Stützpunkt = Spiegelung des letzten
				x1, y1 = (2 * x - letzteC[0], 2 * y - letzteC[1]) if letzteC else (x, y)
			x2, y2, nx, ny = zahl(), zahl(), zahl(), zahl()
			if rel:
				x2, y2, nx, ny = x + x2, y + y2, x + nx, y + ny
			zug.append(("C", x1, y1, x2, y2, nx, ny))
			letzteC = (x2, y2)
			x, y = nx, ny
		else:
			raise ValueError(f"Pfadbefehl {befehl!r} wird nicht unterstützt")
	if zug:
		teile.append(zug)
	return teile


# ---------- Texte ----------

# Die Taste steht fest in der Kachel (Rückmeldung 27.11.: kein Namensschild mehr beim Darüberfahren). Damit auch lange Tasten hineinpassen,
# werden Pfeiltasten in der Anzeige zu Pfeilen; NVDA sagt weiter die ganze Taste (vollTaste).
_PFEILE = (("Pfeil runter", "↓"), ("Pfeil hoch", "↑"), ("Pfeil links", "←"), ("Pfeil rechts", "→"),
	("Down arrow", "↓"), ("Up arrow", "↑"), ("Left arrow", "←"), ("Right arrow", "→"))


def tasteAnzeige(taste: str) -> str:
	"""Taste, wie sie in der Kachel steht: "NVDA+Pfeil runter" -> "NVDA+↓"; leer bleibt leer."""
	for lang, kurz in _PFEILE:
		taste = taste.replace(lang, kurz)
	return taste


def vollTaste(taste: str) -> str:
	"""Ganze Tastenfolge zum Ansagen: Schichttasten wirken nur nach NVDA+Z (Rückmeldung 27.10.: "Taste C" allein gedrückt tat nichts).
	Tasten, die schon mit NVDA+ beginnen (NVDA-eigene Befehle), bleiben, wie sie sind."""
	if not taste or taste.startswith("NVDA+"):
		return taste
	taste = taste.replace("⇧", _("Umschalt+"))  # das Zeichen in der Kachel-Ecke liest NVDA nicht als "Umschalt" vor
	return _("NVDA+Z, dann {taste}").format(taste=taste)


def zugangsName(name: str, wert: str) -> str:
	"""Was NVDA für eine Kachel sagt: "Ansicht: Vollbild"."""
	return f"{name}: {wert}" if wert else name


def zoomAnzeige(zoom: float) -> str:
	"""4.0 -> "4×", 1.25 -> "1,25×" (englisch "1.25×": Dezimalzeichen steht als Text "," in der .po)."""
	text = f"{zoom:.2f}".rstrip("0").rstrip(".").replace(".", _(","))
	return text + "×"


ZOOM_SCHNELL = (2.0, 4.0, 8.0, 16.0)


# ---------- Fokus-Ring und schwebender Knopf ----------


def ringRechteck(b: float, h: float, radius: float, d: float) -> tuple[float, float, float, float, float]:
	"""Fokus-Ring der Dicke d AUSSEN um ein Element der Größe b x h mit äußerem Eckenradius `radius` (Ursprung des Elements = 0, 0).
	Gibt (x, y, Breite, Höhe, Radius) der MITTELLINIE des Rings zurück: innen bündig am Umriss des Elements, außen d weiter, Ecken mit Radius + d."""
	return (-d / 2, -d / 2, b + d, h + d, radius + d / 2)


def knopfLageLesen(text: str) -> tuple[int, int] | None:
	"""Gemerkte Lage des schwebenden Knopfs "x,y" (Bildschirm-Pixel); alles andere (leer, Unsinn) -> None."""
	try:
		x, y = (int(t) for t in str(text).split(","))
		return x, y
	except (ValueError, TypeError):
		return None


def knopfLageText(x: int, y: int) -> str:
	return f"{int(x)},{int(y)}"


def knopfBegrenzen(x: int, y: int, g: int, flaechen) -> tuple[int, int]:
	"""Knopf (g x g, linke obere Ecke x, y) ganz in die Bildschirmfläche legen, deren Rechteck (links, oben, rechts, unten) seinem Mittelpunkt am nächsten ist."""
	cx, cy = x + g / 2, y + g / 2

	def abstand(f) -> float:
		dx = max(f[0] - cx, 0, cx - f[2])
		dy = max(f[1] - cy, 0, cy - f[3])
		return dx * dx + dy * dy

	l, o, r, u = min(flaechen, key=abstand)
	return min(max(x, l), max(l, r - g)), min(max(y, o), max(o, u - g))


def knopfStandard(flaeche, g: int, rand: int) -> tuple[int, int]:
	"""Standardlage: rechts oben in der Arbeitsfläche des Hauptbildschirms."""
	l, o, r, u = flaeche
	return r - g - rand, o + rand

# ---------- Auswahlliste einer Kachel (selbst gezeichnet, ersetzt das Windows-Menü) ----------


def listeTaste(taste: str, markiert: int, n: int, seite: int = 5) -> tuple[str, int | None] | None:
	"""Was eine Taste in der Auswahlliste tut. taste: hoch, runter, pos1, ende, bildHoch, bildRunter, eingabe, leer, escape, f4.
	Antwort: ("bewege", neuer Index), ("waehle", Index), ("schliessen", None) oder None (nichts zu tun). Die Liste springt nicht über die Ränder."""
	if taste in ("escape", "f4"):
		return ("schliessen", None)
	if n <= 0:
		return None
	m = markiert if 0 <= markiert < n else 0
	if taste in ("eingabe", "leer"):
		return ("waehle", m)
	ziel = {"hoch": m - 1, "runter": m + 1, "pos1": 0, "ende": n - 1, "bildHoch": m - max(1, seite - 1), "bildRunter": m + max(1, seite - 1)}.get(taste)
	if ziel is None:
		return None
	ziel = min(max(ziel, 0), n - 1)
	return ("bewege", ziel) if ziel != markiert else None


def listeBuchstabe(texte, markiert: int, zeichen: str) -> int | None:
	"""Anfangsbuchstabe: der nächste Eintrag NACH dem markierten (rundherum), der mit dem Zeichen beginnt; gleicher Buchstabe mehrfach = der Reihe nach."""
	c = zeichen.casefold()
	n = len(texte)
	if not c or n == 0:
		return None
	for schritt in range(1, n + 1):
		i = (markiert + schritt) % n
		if texte[i].casefold().startswith(c):
			return i if i != markiert else None
	return None


def listeLage(kachel, breite: int, hoehe: int, flaeche, luecke: int = 4) -> tuple[int, int, int, int]:
	"""Rechteck (x, y, Breite, Höhe) der Liste in Bildschirmpixeln. kachel und flaeche: (links, oben, rechts, unten). Die Liste hängt links bündig unter der Kachel,
	ist mindestens so breit wie sie, bleibt ganz in der Arbeitsfläche; passt sie unten nicht, geht sie nach oben; passt sie nirgends ganz, wird sie dort niedriger, wo mehr Platz ist (sie scrollt)."""
	l, o, r, u = flaeche
	kl, ko, kr, ku = kachel
	b = max(1, min(max(breite, kr - kl), r - l))
	x = min(max(kl, l), r - b)
	unten, oben = u - ku - luecke, ko - o - luecke
	if hoehe <= unten:
		return x, ku + luecke, b, hoehe
	if hoehe <= oben:
		return x, ko - luecke - hoehe, b, hoehe
	if unten >= oben:
		return x, ku + luecke, b, max(1, unten)
	return x, o, b, max(1, oben)


if __name__ == "__main__":
	# Kontrast: Text und Akzent müssen in jedem Thema lesbar sein (WCAG AA 4,5:1), Fokus-Ring sichtbar (3:1)
	for n, t in THEMEN.items():
		for vorne, hinten in ((t.text, t.grund), (t.text, t.kachel), (t.text, t.kachelAn), (t.text, t.flaeche), (t.akzentText, t.akzent)):
			assert kontrast(vorne, hinten) >= 4.5, (n, vorne, hinten, kontrast(vorne, hinten))
		assert kontrast(t.fokus, t.grund) >= 3 and kontrast(t.akzent, t.grund) >= 3, n
		assert kontrast(t.linie, t.kachel) >= 1.4, n  # Kachelrand erkennbar
		assert kontrast(t.fokus, t.flaeche) >= 3, n  # Fokus-Ring liegt jetzt außen auf Fenstergrund, Kopf und Zoom-Block
	assert kontrast("#000000", "#FFFFFF") > 20.9 and abs(kontrast("#777777", "#777777") - 1) < 1e-9
	# Pfade: alle Symbole lesbar, Koordinaten im Raster
	for n, (d, kreise) in SYMBOLE.items():
		teile = pfadTeile(d)
		assert teile or kreise, n
		for zug in teile:
			assert zug[0][0] == "M", n
			for schritt in zug:
				for wert in schritt[1:]:
					assert -1 <= wert <= 25, (n, schritt)
	assert pfadTeile("M3 5h18v12H3z") == [[("M", 3, 5), ("L", 21, 5), ("L", 21, 17), ("L", 3, 17), ("Z",)]]
	assert pfadTeile("M5 3l14 8-6 2") == [[("M", 5, 3), ("L", 19, 11), ("L", 13, 13)]]
	assert pfadTeile("M3 12c3-6 6-6 9 0s6 6 9 0") == [[("M", 3, 12), ("C", 6, 6, 9, 6, 12, 12), ("C", 15, 18, 18, 18, 21, 12)]]
	_s = pfadTeile("M12 3l2.6 5.6 6 .7")[0][2]
	assert _s[0] == "L" and abs(_s[1] - 20.6) < 1e-9 and abs(_s[2] - 9.3) < 1e-9, _s
	try:
		pfadTeile("M0 0a1 1 0 0 0 1 1")
		raise AssertionError("Bogen hätte abgelehnt werden müssen")
	except ValueError:
		pass
	# Texte
	assert tasteAnzeige("NVDA+Pfeil runter") == "NVDA+↓" and tasteAnzeige("NVDA+Down arrow") == "NVDA+↓" and tasteAnzeige("Pfeil hoch") == "↑"
	assert tasteAnzeige("Z") == "Z" and tasteAnzeige("D, ⇧D") == "D, ⇧D" and tasteAnzeige("Strg+T") == "Strg+T" and tasteAnzeige("") == ""
	assert vollTaste("⇧O") == "NVDA+Z, dann Umschalt+O" and vollTaste("Z") == "NVDA+Z, dann Z" and vollTaste("") == "" and vollTaste("NVDA+Pfeil runter") == "NVDA+Pfeil runter"
	assert zugangsName("Ansicht", "Vollbild") == "Ansicht: Vollbild" and zugangsName("Lupe", "") == "Lupe"
	assert zoomAnzeige(4.0) == "4×" and zoomAnzeige(1.25) == "1,25×" and zoomAnzeige(2.5) == "2,5×" and zoomAnzeige(16) == "16×"
	# Fokus-Ring außen: innen bündig am Element, außen genau d weiter, Ecken laufen parallel (Radius + d)
	for (b, h, r, d) in ((176, 112, 12, 5), (352, 224, 24, 10), (66, 30, 10, 3)):
		x, y, rb, rh, rr = ringRechteck(b, h, r, d)
		assert (x + d / 2, y + d / 2, x + rb - d / 2, y + rh - d / 2) == (0, 0, b, h), (b, h)  # innere Kante = Umriss des Elements
		assert (x - d / 2, y - d / 2, x + rb + d / 2, y + rh + d / 2) == (-d, -d, b + d, h + d)  # äußere Kante = Element + d
		assert rr - d / 2 == r and rr + d / 2 == r + d
	assert ringRechteck(100, 50, 10, 4) != ringRechteck(100, 50, 10, 5)  # Gegenprobe: andere Dicke, anderer Ring
	# Lage des schwebenden Knopfs
	assert knopfLageLesen("1800,24") == (1800, 24) and knopfLageLesen("-30,5") == (-30, 5) and knopfLageLesen("") is None and knopfLageLesen("a,b") is None and knopfLageLesen("1,2,3") is None and knopfLageLesen(None) is None
	assert knopfLageLesen(knopfLageText(12, -7)) == (12, -7)
	_bs = [(0, 0, 2560, 1560)]
	assert knopfBegrenzen(2500, 10, 112, _bs) == (2448, 10) and knopfBegrenzen(-50, -50, 112, _bs) == (0, 0) and knopfBegrenzen(100, 200, 112, _bs) == (100, 200) and knopfBegrenzen(100, 5000, 112, _bs) == (100, 1448)
	_zwei = [(0, 0, 1920, 1080), (1920, 0, 3840, 1080)]
	assert knopfBegrenzen(1900, 40, 100, _zwei) == (1920, 40) and knopfBegrenzen(1850, 40, 100, _zwei) == (1820, 40) and knopfBegrenzen(5000, 40, 100, _zwei) == (3740, 40)  # nach Mittelpunkt: 1950 -> zweiter Bildschirm, 1900 -> erster
	assert knopfStandard((0, 0, 2560, 1560), 112, 48) == (2400, 48) and knopfStandard((0, 40, 1920, 1080), 56, 24) == (1840, 64)
	assert thema("gibt es nicht") == THEMEN["Dunkel"] and thema("Hell").grund == "#F3F5F8"
	assert thema("automatisch") in THEMEN.values() and windowsThema() in THEMEN and THEMA_WAHL[0] == "automatisch" and THEMA_WAHL[1:] == THEMA_NAMEN
	# Auswahlliste: Tasten, Anfangsbuchstabe, Lage
	assert listeTaste("runter", 1, 5) == ("bewege", 2) and listeTaste("hoch", 1, 5) == ("bewege", 0) and listeTaste("hoch", 0, 5) is None and listeTaste("runter", 4, 5) is None
	assert listeTaste("pos1", 3, 5) == ("bewege", 0) and listeTaste("ende", 1, 5) == ("bewege", 4) and listeTaste("pos1", 0, 5) is None
	assert listeTaste("bildRunter", 0, 20, 6) == ("bewege", 5) and listeTaste("bildRunter", 18, 20, 6) == ("bewege", 19) and listeTaste("bildHoch", 3, 20, 6) == ("bewege", 0)
	assert listeTaste("eingabe", 2, 5) == ("waehle", 2) and listeTaste("leer", 4, 5) == ("waehle", 4) and listeTaste("eingabe", -1, 5) == ("waehle", 0) and listeTaste("eingabe", 0, 0) is None
	assert listeTaste("escape", 2, 5) == ("schliessen", None) and listeTaste("f4", 2, 5) == ("schliessen", None) and listeTaste("escape", 0, 0) == ("schliessen", None) and listeTaste("x", 1, 5) is None
	_t = ["Aus", "Oben", "Rechts", "Unten", "Links", "Ohne"]
	assert listeBuchstabe(_t, 0, "r") == 2 and listeBuchstabe(_t, 2, "r") is None and listeBuchstabe(_t, 0, "O") == 1 and listeBuchstabe(_t, 1, "o") == 5 and listeBuchstabe(_t, 5, "o") == 1
	assert listeBuchstabe(_t, 0, "x") is None and listeBuchstabe(_t, 0, "") is None and listeBuchstabe([], 0, "a") is None
	_fl = (0, 0, 1000, 800)
	assert listeLage((100, 100, 300, 200), 150, 200, _fl) == (100, 204, 200, 200)  # unter der Kachel, mindestens so breit wie sie
	assert listeLage((100, 100, 300, 200), 400, 200, _fl) == (100, 204, 400, 200)  # breiter als die Kachel
	assert listeLage((900, 100, 980, 200), 400, 200, _fl) == (600, 204, 400, 200)  # am rechten Rand: nach links geschoben
	assert listeLage((100, 600, 300, 700), 250, 200, _fl) == (100, 396, 250, 200)  # unten kein Platz (96): nach oben
	assert listeLage((100, 300, 300, 400), 250, 700, _fl) == (100, 404, 250, 396)  # nirgends ganz: niedriger, dort wo mehr Platz ist, scrollt
	assert listeLage((100, 500, 300, 600), 250, 700, _fl) == (100, 0, 250, 496)
	assert listeLage((0, 0, 5000, 100), 100, 50, _fl)[2] == 1000  # nie breiter als die Arbeitsfläche
	# Kein Reiter hat mehr Kacheln als Platz (27.12.2026: Kamera und Tondatei verdrängten still zwei andere)
	import ast as _ast, os as _os
	with open(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), "bedienfenster.py"), encoding="utf-8") as _f:
		_baum = _ast.parse(_f.read())
	_platz = next(_ast.literal_eval(n.value) for n in _ast.walk(_baum) if isinstance(n, _ast.Assign) and getattr(n.targets[0], "id", "") == "_KACHELN")
	_reiter = next(n for n in _ast.walk(_baum) if isinstance(n, _ast.Dict) and {"lupe", "werkzeuge"} <= {getattr(k, "value", None) for k in n.keys})
	_zahl = {k.value: len(v.elts) for k, v in zip(_reiter.keys, _reiter.values)}
	assert _zahl["lupe"] and max(_zahl.values()) <= _platz, _zahl
	print("bedienmodell.py: alle Prüfungen bestanden")
