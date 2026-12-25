# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Hat NVDA UIAccess? (Rückmeldung Heike 18.12.2026: Startmenü, Taskleisten-Vorschau und QuickInfos erschienen klein über der Lupe.)
#
# Das Lupenfenster liegt nur dann über Startmenü, Suche, Taskleisten-Vorschau und QuickInfos, wenn es im UIAccess-Band entsteht - und das darf nur ein
# Prozess mit UIAccess: ein INSTALLIERTES NVDA (nvda.exe aus "Programme"). Läuft NVDA als vorübergehende Kopie (Installationsprogramm "Weiter ausführen"),
# tragbar oder über nvda_noUIAccess.exe, landet die Lupe im normalen Fensterband (1); Windows legt dann Startmenü und Shell-Oberflächen (höhere Bänder)
# und neu erscheinende "immer oben"-Fenster über sie. Gemessen am BBI-Laptop 18.12. (C:\FreieLupe\heike-18dez\baender.ps1): installiertes NVDA ->
# Lupe Band 2 ganz oben, QuickInfo (Xaml PopupHost, Band 1) darunter; nvda_noUIAccess -> Lupe Band 1. Beheben kann das nur die Installation von NVDA;
# NVZoom sagt es darum einmal je NVDA-Sitzung beim Einschalten der Lupe an und nennt es in der Systeminfo.
import ctypes
from ctypes import wintypes

_TOKEN_QUERY = 0x0008
_TokenUIAccess = 26


def hatUIAccess() -> bool | None:
	"""True/False: hat dieser Prozess UIAccess? None: nicht feststellbar (dann wird nichts gewarnt)."""
	try:
		k32 = ctypes.WinDLL("kernel32", use_last_error=True)
		adv = ctypes.WinDLL("advapi32", use_last_error=True)
		k32.GetCurrentProcess.restype = wintypes.HANDLE
		adv.OpenProcessToken.argtypes = (wintypes.HANDLE, wintypes.DWORD, ctypes.POINTER(wintypes.HANDLE))
		adv.GetTokenInformation.argtypes = (wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD))
		token = wintypes.HANDLE()
		if not adv.OpenProcessToken(k32.GetCurrentProcess(), _TOKEN_QUERY, ctypes.byref(token)):
			return None
		try:
			wert = wintypes.DWORD(0)
			laenge = wintypes.DWORD(0)
			if not adv.GetTokenInformation(token, _TokenUIAccess, ctypes.byref(wert), ctypes.sizeof(wert), ctypes.byref(laenge)):
				return None
			return bool(wert.value)
		finally:
			k32.CloseHandle(token)
	except Exception:
		return None


def warnungNoetig(uiAccess: bool | None, schonGewarnt: bool, sicherModus: bool) -> bool:
	"""Warnen nur, wenn sicher KEIN UIAccess vorliegt, noch nicht gewarnt wurde und nicht auf dem Anmeldebildschirm (dort läuft NVDA als Dienst-Kopie)."""
	return uiAccess is False and not schonGewarnt and not sicherModus


def wasTun(uiAccess: bool | None, schonGewarnt: bool, sicherModus: bool, installierbar: bool, frageAus: bool) -> str:
	"""0.2.34: "nichts", "sagen" (nur ansagen, wie bisher) oder "fragen" (Dialog mit Knopf "Jetzt installieren").
	Fragen nur, wenn diese NVDA-Kopie sich selbst installieren kann (mobil oder vorübergehende Kopie; nicht das installierte NVDA über
	nvda_noUIAccess.exe, nicht die Store-Fassung). "Nicht mehr fragen" (frageAus) schweigt ganz - auch die Ansage, sonst hört z. B. ein Schul-PC
	ohne Administratorrechte sie bei jedem Start."""
	if not warnungNoetig(uiAccess, schonGewarnt, sicherModus) or frageAus:
		return "nichts"
	return "fragen" if installierbar else "sagen"


if __name__ == "__main__":
	# Selbstprüfung: ein normales Python hat KEIN UIAccess (Gegenprobe zur Messung im installierten NVDA)
	assert hatUIAccess() is False, hatUIAccess()
	assert warnungNoetig(False, False, False) is True
	assert warnungNoetig(True, False, False) is False, "installiertes NVDA: keine Warnung"
	assert warnungNoetig(None, False, False) is False, "unklar: lieber schweigen"
	assert warnungNoetig(False, True, False) is False, "nur einmal je Sitzung"
	assert warnungNoetig(False, False, True) is False, "Anmeldebildschirm: nicht warnen"
	assert wasTun(False, False, False, True, False) == "fragen", "mobil/vorübergehend: Installation anbieten"
	assert wasTun(False, False, False, False, False) == "sagen", "installiert, aber ohne UIAccess gestartet: nur sagen"
	assert wasTun(False, False, False, True, True) == "nichts", "nicht mehr fragen: ganz still"
	assert wasTun(True, False, False, True, False) == "nichts", "installiertes NVDA: nichts"
	assert wasTun(None, False, False, True, False) == "nichts" and wasTun(False, True, False, True, False) == "nichts"
	assert wasTun(False, False, True, True, False) == "nichts", "Anmeldebildschirm: nichts"
	print("uiaccess.py: alle Prüfungen bestanden")
