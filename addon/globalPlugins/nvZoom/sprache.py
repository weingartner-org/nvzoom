# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom: Übersetzung der Oberfläche (gettext), mit Englisch als Rückfall.
#
# Die Quelltexte im Code sind DEUTSCH und dienen zugleich als Schlüssel (msgid). Wer NVDA auf Deutsch benutzt, bekommt die Texte unverändert.
# Wer eine andere Sprache benutzt, bekommt die Übersetzung aus locale/<sprache>/LC_MESSAGES/nvda.mo (gleicher Ort und Name wie bei jedem
# NVDA-Add-on); gibt es für diese Sprache keine, wird Englisch (locale/en) genommen. Das kann addonHandler.initTranslation() NICHT:
# fehlt dort die Sprache, fällt es auf die msgid zurück, also auf Deutsch. Darum lädt dieses Modul die .mo selbst.
#
# Benutzung in jedem Modul:
#     try:
#         from .sprache import _, N_, ngettext
#     except ImportError:  # als Skript gestartet (python -I modul.py): Texte bleiben, wie sie sind
#         _ = N_ = lambda s: s
#         ngettext = lambda s, p, n: s if n == 1 else p
#
#   _("Text")            übersetzt sofort (zur Laufzeit aufrufen, nicht beim Einlesen des Moduls für Konstanten)
#   N_("Text")           markiert nur für das Sammeln (Werkzeug werkzeug/uebersetzung.py) und gibt den Text unverändert zurück.
#                        Für Namenslisten, die in der Konfiguration gespeichert oder verglichen werden: gespeichert wird immer der
#                        deutsche Name; übersetzt wird erst bei der Anzeige mit _(name).
#   ngettext(e, m, n)    Einzahl/Mehrzahl
#   pgettext(kontext, t) gleicher Text, anderer Sinn (Kontext erscheint nur in der .po)
# Dieses Modul braucht kein NVDA: ohne NVDA (Prüfskripte) bleibt alles deutsch, außer man ruft lade() mit einer Sprache auf.

from __future__ import annotations

import gettext
import os

DOMAENE = "nvda"  # wie bei NVDA-Add-ons üblich: locale/<sprache>/LC_MESSAGES/nvda.mo
RUECKFALL = "en"
QUELLSPRACHE = "de"  # Sprache der Quelltexte: hier wird nichts übersetzt

# Wurzel des Add-ons (…/globalPlugins/nvZoom/sprache.py -> …/locale), dort liegt locale/
_ORDNER = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "locale"))

_uebersetzer: gettext.NullTranslations | None = None
_sprache: str = ""


def nvdaSprache() -> str:
	"""Sprache von NVDA ("de", "en", "pt_BR" ...); ohne NVDA leer (dann bleibt es deutsch)."""
	try:
		import languageHandler

		return str(languageHandler.getLanguage() or "")
	except Exception:
		return ""


def kandidaten(sprache: str) -> list[str]:
	"""Reihenfolge, in der nach einer .mo gesucht wird: "pt_BR" -> pt_BR, pt, dann der Rückfall Englisch."""
	sprache = (sprache or "").replace("-", "_")
	liste: list[str] = []
	for k in (sprache, sprache.split("_")[0], RUECKFALL):
		if k and k not in liste:
			liste.append(k)
	return liste


def _lade(sprache: str, ordner: str) -> tuple[gettext.NullTranslations, str]:
	basis = sprache.replace("-", "_").split("_")[0].lower()
	if basis == QUELLSPRACHE or not sprache:
		return gettext.NullTranslations(), QUELLSPRACHE
	for k in kandidaten(sprache):
		try:
			with open(os.path.join(ordner, k, "LC_MESSAGES", DOMAENE + ".mo"), "rb") as f:
				return gettext.GNUTranslations(f), k
		except Exception:
			continue
	return gettext.NullTranslations(), QUELLSPRACHE  # gar keine .mo gefunden: deutsche Quelltexte


def lade(sprache: str | None = None, ordner: str | None = None) -> str:
	"""Übersetzung (neu) laden und die gewählte Sprache zurückgeben. Ohne Angabe: Sprache von NVDA. Für Prüfungen auch mit eigenem Ordner."""
	global _uebersetzer, _sprache
	_uebersetzer, _sprache = _lade(nvdaSprache() if sprache is None else sprache, ordner or _ORDNER)
	return _sprache


def gewaehlteSprache() -> str:
	if _uebersetzer is None:
		lade()
	return _sprache


def _t() -> gettext.NullTranslations:
	if _uebersetzer is None:
		lade()
	return _uebersetzer  # type: ignore[return-value]


def _(text: str) -> str:
	return _t().gettext(text)


def N_(text: str) -> str:
	"""Nur markieren (für Konstanten); übersetzt wird später mit _()."""
	return text


def ngettext(einzahl: str, mehrzahl: str, n: int) -> str:
	return _t().ngettext(einzahl, mehrzahl, n)


def pgettext(kontext: str, text: str) -> str:
	return _t().pgettext(kontext, text)
