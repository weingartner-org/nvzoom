# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Install-Aufgaben (NVDA ruft onInstall beim Installieren des Pakets auf, auch beim Aktualisieren über den Add-on-Store)
#
# Das Add-on hieß früher freieLupe. NVDA kennt Add-ons nur über den Namen: Das neue Add-on nvZoom ersetzt das alte also nicht von selbst,
# beide würden geladen. Hier wird das alte zum Entfernen beim nächsten NVDA-Start markiert (derselbe Weg wie "Entfernen" im Add-on-Manager).
# Dieselbe Prüfung läuft noch einmal beim Start des Plugins (globalPlugins/nvZoom/umbenennung.py). Die gespeicherten Einstellungen
# übernimmt das Plugin beim ersten Start selbst.


def onInstall():
	try:
		import addonHandler

		for addon in addonHandler.getAvailableAddons():
			if str(addon.name).lower() == "freielupe" and not getattr(addon, "isPendingRemove", False):
				addon.requestRemove()
	except Exception:
		try:
			from logHandler import log

			log.error("NVZoom: Altes Add-on freieLupe nicht zum Entfernen markiert", exc_info=True)
		except Exception:
			pass
	try:
		text = _shaderVorwaermen()
		try:
			from logHandler import log

			log.info("NVZoom: Grafiktreiber beim Installieren vorgewärmt: " + text)
		except Exception:
			pass
	except Exception:
		try:
			from logHandler import log

			log.error("NVZoom: Vorwärmen beim Installieren gescheitert", exc_info=True)
		except Exception:
			pass


def _shaderVorwaermen():
	"""Dirigent Runde 8 (Punkt B): Der Grafiktreiber übersetzt neue Shader beim ersten Start selbst (Intel: 1. Start ~14 s Nacharbeit,
	2. Start ~20 s Blockade). Hier, noch im laufenden nvda.exe, wird das unsichtbar erledigt, damit die Lupe nach dem Neustart sofort scharf ist.
	Siehe globalPlugins/nvZoom/vorwaermen.py. Höchstens 90 s; danach läuft es im Hintergrund weiter, bis NVDA neu startet."""
	import importlib.util
	import os

	basis = os.path.dirname(os.path.abspath(__file__))
	plugin = os.path.join(basis, "globalPlugins", "nvZoom")
	spec = importlib.util.spec_from_file_location("nvZoomVorwaermenInstall", os.path.join(plugin, "vorwaermen.py"))
	modul = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(modul)
	e = modul.vorwaermenMitFrist(os.path.join(plugin, "lib", "lupenmaschine.dll"), os.path.join(plugin, "lib", "shader"), frist=90.0)
	return modul.bericht(e)
