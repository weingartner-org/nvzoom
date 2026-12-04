# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Grafiktreiber vorwärmen (Dirigent Runde 8, 30.11.2026, Punkt B "Qualität direkt nach dem Installieren")
#
# Belegt am Schul-Laptop (Intel-Grafik, ergebnisse-pc/pruefstand/r8): Unsere Shader kommen fertig aus dem Paket (lib/shader, 35/35 in ~30 ms).
# Den Maschinencode für die Grafikkarte übersetzt aber der TREIBER selbst, und er merkt ihn sich je Programm (nvda.exe) in einem eigenen
# Zwischenspeicher - in ZWEI Stufen:
#   1. Start mit neuen Shadern: erstes Bild nach 1,6-2,3 s statt 0,1 s, danach ~12 s Treiberarbeit im Hintergrund.
#   2. Start: das Anlegen der Shader blockiert ~19-20 s (die Lupe käme so lange nicht), auch nach einer Pause.
#   ab dem 3. Start: volle Qualität nach 0,1-0,7 s.
# Jede neue NVZoom-Fassung mit geänderten Shadern (und jedes Treiber-Update) fängt wieder bei 1. an.
# Abhilfe: im selben Programm (nvda.exe) die Shader so oft unsichtbar anlegen, bis es schnell geht (lm_messeStart, eigene DLL-Kopie, damit
# nichts an der laufenden Lupe hängt). Gemessen: die Blockade dabei friert eine gleichzeitig laufende Lupe NICHT ein.
# Aufrufer: installTasks.onInstall (beim Installieren, vor dem NVDA-Neustart) und das Plugin 60 s nach seinem Start (Rückfall,
# z. B. nach einem Treiber-Update oder wenn das Paket ohne NVDA-Dialog entpackt wurde). Ist alles warm, kostet das eine Messung (~0,1-0,3 s).
#
# Nur Standardbibliothek (auch installTasks lädt diese Datei, dort gibt es das Plugin-Paket noch nicht).

import ctypes
import os
import shutil
import tempfile
import threading
import time

WARM_MS = 1500.0  # eine Messung (Anlegen + erstes Bild + Abbau) unter dieser Zeit = der Treiber hat alles
HOECHSTENS = 4  # gemessen: kalt braucht es 3 Läufe (Stufe 1, Stufe 2, Kontrolle)
_ORDNER = "nvZoom-vorwaermen"


def waermeSchleife(messe, hoechstens=HOECHSTENS, warmMs=WARM_MS):
	"""Ruft messe() (-> (fehler, dauerMs)) so oft, bis ein Lauf schnell war. Rückgabe: (warm, liste der (fehler, dauerMs))."""
	laeufe = []
	for _i in range(max(1, int(hoechstens))):
		fehler, dauer = messe()
		laeufe.append((fehler, dauer))
		if fehler != 0:
			return False, laeufe  # keine Grafikkarte o. Ä.: Wiederholen hilft nicht
		if dauer < warmMs:
			return True, laeufe
	return False, laeufe


def _dllKopie(dllPfad):
	"""Kopie der DLL unter eigenem Namen (eigene globale Werte, das Original im Add-on-Ordner bleibt unverriegelt). Alte Kopien werden aufgeräumt."""
	ordner = os.path.join(tempfile.gettempdir(), _ORDNER)
	os.makedirs(ordner, exist_ok=True)
	for name in os.listdir(ordner):
		try:
			os.remove(os.path.join(ordner, name))  # noch geladene Kopien (anderer Prozess) lassen sich nicht löschen - egal
		except OSError:
			pass
	ziel = os.path.join(ordner, f"lupenmaschine-{os.getpid()}-{int(time.time() * 1000)}.dll")
	shutil.copyfile(dllPfad, ziel)
	return ziel


def vorwaermen(dllPfad, paketOrdner, hoechstens=HOECHSTENS, warmMs=WARM_MS, breite=1920, hoehe=1080):
	"""Wärmt den Treiber-Zwischenspeicher dieses Programms für die Shader der DLL vor. Schreibt nichts außer dem Treiber-Zwischenspeicher
	(Shader nur aus dem Paket lesen). Rückgabe: dict mit warm, laeufe [(fehler, ms)], sekunden."""
	t0 = time.perf_counter()
	dll = ctypes.CDLL(_dllKopie(dllPfad))
	dll.lm_setzeShaderPaket.argtypes = [ctypes.c_wchar_p, ctypes.c_int]
	dll.lm_setzeShaderPaket.restype = None
	dll.lm_messeStart.argtypes = [ctypes.POINTER(ctypes.c_double), ctypes.c_int, ctypes.c_int]
	dll.lm_messeStart.restype = ctypes.c_int
	dll.lm_setzeShaderPaket(paketOrdner if paketOrdner and os.path.isdir(paketOrdner) else None, 1)

	def messe():
		w = (ctypes.c_double * 5)()
		s = time.perf_counter()
		r = dll.lm_messeStart(w, int(breite), int(hoehe))
		return r, (time.perf_counter() - s) * 1000.0

	warm, laeufe = waermeSchleife(messe, hoechstens, warmMs)
	return {"warm": warm, "laeufe": laeufe, "sekunden": time.perf_counter() - t0}


def vorwaermenMitFrist(dllPfad, paketOrdner, frist=90.0, **k):
	"""Wie vorwaermen, in einem eigenen Faden (niedrige Priorität); wartet höchstens frist Sekunden. Rückgabe: dict oder None (Frist um,
	der Faden arbeitet weiter) bzw. {"fehler": text}."""
	ergebnis = {}

	def arbeit():
		try:
			ctypes.windll.kernel32.SetThreadPriority(ctypes.windll.kernel32.GetCurrentThread(), -1)  # THREAD_PRIORITY_BELOW_NORMAL
		except Exception:
			pass
		try:
			ergebnis.update(vorwaermen(dllPfad, paketOrdner, **k))
		except Exception as e:  # nie etwas nach außen werfen: Vorwärmen ist nur eine Verbesserung
			ergebnis["fehler"] = repr(e)

	f = threading.Thread(target=arbeit, name="NVZoom-Vorwaermen", daemon=True)
	f.start()
	if frist is None:
		return f
	f.join(frist)
	return dict(ergebnis) if not f.is_alive() else None


def bericht(e):
	"""Kurzer Text fürs NVDA-Protokoll."""
	if e is None:
		return "noch nicht fertig (Frist um, läuft im Hintergrund weiter)"
	if "fehler" in e:
		return "Fehler " + e["fehler"]
	return "{} nach {:.1f} s, Läufe {}".format("warm" if e["warm"] else "NICHT warm", e["sekunden"], ", ".join(f"{ms:.0f} ms" + (f" (Fehler {f})" if f else "") for f, ms in e["laeufe"]))


def _selbstpruefung():
	ok = 0
	# kalt: Stufe 1 (13 s), Stufe 2 (20 s), dann schnell -> 3 Läufe, warm
	folge = iter([(0, 13800.0), (0, 20100.0), (0, 180.0), (0, 150.0)])
	warm, l = waermeSchleife(lambda: next(folge))
	assert warm and len(l) == 3, (warm, l); ok += 1
	# schon warm -> 1 Lauf
	warm, l = waermeSchleife(lambda: (0, 120.0))
	assert warm and len(l) == 1; ok += 1
	# Fehler (keine Grafikkarte) -> sofort Schluss, nicht warm
	warm, l = waermeSchleife(lambda: (-2005270524, 50.0))
	assert not warm and len(l) == 1; ok += 1
	# Gegenprobe: bleibt langsam -> höchstens HOECHSTENS Läufe, nicht warm
	warm, l = waermeSchleife(lambda: (0, 20000.0))
	assert not warm and len(l) == HOECHSTENS; ok += 1
	assert bericht(None).startswith("noch nicht") and bericht({"fehler": "x"}) == "Fehler x"; ok += 1
	assert bericht({"warm": True, "sekunden": 34.0, "laeufe": [(0, 13800.0), (0, 180.0)]}) == "warm nach 34.0 s, Läufe 13800 ms, 180 ms"; ok += 1
	print(f"vorwaermen: {ok}/{ok} Prüfungen gut")


if __name__ == "__main__":
	_selbstpruefung()
