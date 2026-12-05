# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# Problem melden - dieselbe Datei in NVTable, NVZoom und NVSpiegel (immer alle drei gleich halten).
# GNU General Public License, Version 2 oder später.
#
# Schickt eine Meldung an openlearnspace.org (dieselbe Annahme wie "Melden" auf der Plattform).
# Nichts geht ohne den Knopf "Senden" hinaus. Das NVDA-Protokoll nur, wenn es angekreuzt ist,
# und auch dann nur Fehler, Warnungen und Zeilen des Add-ons - nie Tasten oder Gesprochenes.
#
# Die Texte stehen hier selbst (nicht in .po), damit die Datei in allen drei Add-ons gleich bleibt.

import json
import re
import threading
import urllib.error
import urllib.request

ADRESSE = "https://openlearnspace.org/api/sensorik/rueckmeldung"
MAX_TEXT = 4000
MAX_TECHNIK = 6000  # so viel legt der Server ab; länger würde das JSON zerschnitten
SPRACHEN = ("de", "en", "es", "fr", "it")

TEXTE = {
	"menue": ("{name}: Problem melden...", "{name}: Report a problem...", "{name}: informar de un problema...", "{name} : signaler un problème...", "{name}: segnala un problema..."),
	"befehl": ("Ein Problem oder einen Wunsch zu {name} melden", "Report a problem or a wish about {name}", "Informar de un problema o deseo sobre {name}", "Signaler un problème ou un souhait sur {name}", "Segnala un problema o un desiderio su {name}"),
	"titel": ("{name} - Problem melden", "{name} - Report a problem", "{name} - Informar de un problema", "{name} - Signaler un problème", "{name} - Segnala un problema"),
	"art": ("&Art der Meldung:", "&Type of report:", "&Tipo de mensaje:", "&Type de message :", "&Tipo di segnalazione:"),
	"fehler": ("Etwas funktioniert nicht", "Something does not work", "Algo no funciona", "Quelque chose ne fonctionne pas", "Qualcosa non funziona"),
	"wunsch": ("Ich wünsche mir etwas", "I have a wish", "Tengo un deseo", "J'ai un souhait", "Ho un desiderio"),
	"text": ("&Was ist passiert? Was hätten Sie erwartet?", "&What happened? What did you expect?", "&¿Qué ha pasado? ¿Qué esperaba?", "&Que s'est-il passé ? Qu'attendiez-vous ?", "&Che cosa è successo? Che cosa si aspettava?"),
	"mail": ("&E-Mail für Rückfragen (freiwillig):", "&E-mail for questions (optional):", "&Correo para preguntas (opcional):", "&E-mail pour des questions (facultatif) :", "&E-mail per domande (facoltativa):"),
	"protokoll": ("&Fehler aus dem NVDA-Protokoll mitschicken", "&Include errors from the NVDA log", "&Incluir errores del registro de NVDA", "&Joindre les erreurs du journal NVDA", "&Allega gli errori dal registro di NVDA"),
	"hinweis": (
		"Mitgeschickt werden die Versionen von Add-on, NVDA und Windows, die Sprache, die Braillezeile und die Sprachausgabe. Empfänger: openlearnspace.org.",
		"Sent along: versions of the add-on, NVDA and Windows, language, braille display and synthesizer. Recipient: openlearnspace.org.",
		"Se envían las versiones del complemento, NVDA y Windows, el idioma, la línea braille y el sintetizador. Destinatario: openlearnspace.org.",
		"Sont joints : les versions du module, de NVDA et de Windows, la langue, la plage braille et le synthétiseur. Destinataire : openlearnspace.org.",
		"Vengono inviati: versioni del componente, di NVDA e di Windows, lingua, display braille e sintetizzatore. Destinatario: openlearnspace.org.",
	),
	"senden": ("&Senden", "&Send", "&Enviar", "&Envoyer", "&Invia"),
	"abbrechen": ("Abbrechen", "Cancel", "Cancelar", "Annuler", "Annulla"),
	"leer": ("Bitte zuerst beschreiben, worum es geht.", "Please describe the problem first.", "Describa primero el problema.", "Décrivez d'abord le problème.", "Descriva prima il problema."),
	"sendet": ("Wird gesendet", "Sending", "Enviando", "Envoi en cours", "Invio in corso"),
	"danke": ("Danke, die Meldung ist angekommen.", "Thank you, your report has arrived.", "Gracias, su mensaje ha llegado.", "Merci, votre message est arrivé.", "Grazie, la segnalazione è arrivata."),
	"zuviele": ("Gerade kommen zu viele Meldungen. Bitte in einer Stunde noch einmal.", "Too many reports right now. Please try again in an hour.", "Ahora llegan demasiados mensajes. Inténtelo de nuevo en una hora.", "Trop de messages en ce moment. Réessayez dans une heure.", "Troppe segnalazioni in questo momento. Riprovi tra un'ora."),
	"misslungen": (
		"Die Meldung konnte nicht gesendet werden. Ihr Text bleibt stehen. Notfalls an service@openlearnspace.org schreiben.",
		"The report could not be sent. Your text is kept. If necessary, write to service@openlearnspace.org.",
		"No se pudo enviar el mensaje. Su texto se conserva. Si es necesario, escriba a service@openlearnspace.org.",
		"Le message n'a pas pu être envoyé. Votre texte est conservé. Au besoin, écrivez à service@openlearnspace.org.",
		"Non è stato possibile inviare la segnalazione. Il testo resta. In caso, scriva a service@openlearnspace.org.",
	),
}

# Kopfzeile eines Eintrags im NVDA-Protokoll: "ERROR - modul.funktion (12:00:00.000) - Faden (1):"
KOPF = re.compile(r"^(DEBUG|IO|DEBUGWARNING|INFO|WARNING|ERROR|CRITICAL) - (.*)$")

_fenster = None


def sprache():
	try:
		import languageHandler

		kurz = str(languageHandler.getLanguage() or "").split("_")[0].lower()
	except Exception:
		kurz = ""
	return kurz if kurz in SPRACHEN else "en"


def t(schluessel, **werte):
	return TEXTE[schluessel][SPRACHEN.index(sprache())].format(**werte)


def protokollAuszug(protokoll, addon, hoechstens):
	"""Fehler und Warnungen, dazu Einträge des Add-ons. Nie IO (Tasten, Gesprochenes, Braille).

	Es gelten die letzten Zeichen: Der jüngste Fehler ist meist der gemeldete.
	"""
	eintraege, behalten = [], False
	for zeile in protokoll.splitlines():
		kopf = KOPF.match(zeile)
		if kopf:
			stufe, rest = kopf.groups()
			behalten = stufe in ("ERROR", "CRITICAL", "WARNING") or (stufe != "IO" and addon.lower() in rest.lower())
		if behalten:
			eintraege.append(zeile)
	return "\n".join(eintraege)[-hoechstens:] if hoechstens > 0 else ""


def technikText(angaben, protokoll="", addon=""):
	"""Die Angaben als JSON, das sicher in MAX_TECHNIK passt."""
	angaben = {k: str(v)[:200] for k, v in angaben.items()}
	platz = MAX_TECHNIK - len(json.dumps(angaben, ensure_ascii=False)) - 100
	while protokoll and platz > 0:
		auszug = protokollAuszug(protokoll, addon, platz)
		ganz = json.dumps(dict(angaben, protokoll=auszug), ensure_ascii=False)
		if len(ganz) <= MAX_TECHNIK:
			return ganz
		platz -= len(ganz) - MAX_TECHNIK + 100  # Maskierungen machen JSON länger
	return json.dumps(angaben, ensure_ascii=False)


def nachricht(addon, anzeige, text, art, mail, technik):
	return {
		"text": text.strip()[:MAX_TEXT],
		"art": "wunsch" if art == "wunsch" else "fehler",
		"herkunft": anzeige,
		"seite": "nvda-addon:" + addon,
		"adresse": mail.strip()[:200],
		"technik": technik,
	}


def senden(daten, oeffnen=urllib.request.urlopen):
	"""Gibt den Schlüssel der Rückmeldung zurück: danke, zuviele oder misslungen."""
	anfrage = urllib.request.Request(
		ADRESSE,
		data=json.dumps(daten).encode("utf-8"),
		headers={"Content-Type": "application/json", "User-Agent": "NVDA-Addon-Melden"},
		method="POST",
	)
	try:
		with oeffnen(anfrage, timeout=30) as antwort:
			return "danke" if json.loads(antwort.read(10000).decode("utf-8")).get("ok") else "misslungen"
	except urllib.error.HTTPError as fehler:
		return "zuviele" if fehler.code == 429 else "misslungen"
	except Exception:
		return "misslungen"


# --- Ab hier nur noch in NVDA --------------------------------------------------


def angaben(addon):
	"""Was ohne Ankreuzen mitgeht. Jede Angabe für sich: Fehlt eine, kommt die Meldung trotzdem an."""
	import addonHandler

	def versuche(holen):
		try:
			return holen()
		except Exception:
			return "?"

	def zeile():
		import braille

		anzeige = braille.handler.display
		return f"{anzeige.name}, {anzeige.numCells} Zellen"

	def stimme():
		import synthDriverHandler

		return synthDriverHandler.getSynth().name

	def nvda():
		import buildVersion

		return buildVersion.version

	def windows():
		import winVersion

		return str(winVersion.getWinVer())

	return {
		"addon": addon,
		"version": versuche(lambda: addonHandler.getCodeAddon().manifest["version"]),
		"nvda": versuche(nvda),
		"windows": versuche(windows),
		"sprache": versuche(sprache),
		"braillezeile": versuche(zeile),
		"sprachausgabe": versuche(stimme),
	}


def protokollLesen():
	try:
		import globalVars

		with open(globalVars.appArgs.logFileName, "rb") as datei:
			datei.seek(0, 2)
			datei.seek(max(0, datei.tell() - 500_000))
			return datei.read().decode("utf-8", "replace")
	except Exception:
		return ""


def erlaubt():
	"""Nicht auf Anmelde- und UAC-Bildschirm."""
	import globalVars

	return not globalVars.appArgs.secure


def oeffnen(addon, anzeige):
	"""Öffnet das Meldefenster (oder holt das offene nach vorn). Aus jedem Faden aufrufbar."""
	import wx

	wx.CallAfter(_zeigen, addon, anzeige)


def menueAnlegen(addon, anzeige):
	"""Eintrag im NVDA-Menü Werkzeuge. Gibt ihn zurück, für menueEntfernen."""
	if not erlaubt():
		return None
	try:
		import gui
		import wx

		symbol = gui.mainFrame.sysTrayIcon
		eintrag = symbol.toolsMenu.Append(wx.ID_ANY, t("menue", name=anzeige))
		symbol.Bind(wx.EVT_MENU, lambda e: oeffnen(addon, anzeige), eintrag)
		return eintrag
	except Exception:
		from logHandler import log

		log.debugWarning(f"{addon}: Menüeintrag Melden nicht angelegt", exc_info=True)
		return None


def menueEntfernen(eintrag):
	if eintrag is None:
		return
	try:
		import gui

		gui.mainFrame.sysTrayIcon.toolsMenu.Remove(eintrag)
	except Exception:
		pass


def _zeigen(addon, anzeige):
	global _fenster
	import gui
	import wx
	from gui import guiHelper

	if not erlaubt():
		return
	if _fenster:
		_fenster.Raise()
		_fenster.SetFocus()
		return

	dialog = wx.Dialog(gui.mainFrame, title=t("titel", name=anzeige))
	aussen = wx.BoxSizer(wx.VERTICAL)
	innen = guiHelper.BoxSizerHelper(dialog, orientation=wx.VERTICAL)
	art = innen.addLabeledControl(t("art"), wx.Choice, choices=[t("fehler"), t("wunsch")])
	art.SetSelection(0)
	text = innen.addLabeledControl(t("text"), wx.TextCtrl, style=wx.TE_MULTILINE, size=(500, 150))
	text.SetMaxLength(MAX_TEXT)
	mail = innen.addLabeledControl(t("mail"), wx.TextCtrl)
	mitProtokoll = innen.addItem(wx.CheckBox(dialog, label=t("protokoll")))
	hinweis = innen.addItem(wx.StaticText(dialog, label=t("hinweis")))
	hinweis.Wrap(500)
	knoepfe = wx.StdDialogButtonSizer()
	sendeKnopf = wx.Button(dialog, wx.ID_OK, t("senden"))
	sendeKnopf.SetDefault()
	zuKnopf = wx.Button(dialog, wx.ID_CANCEL, t("abbrechen"))
	knoepfe.AddButton(sendeKnopf)
	knoepfe.AddButton(zuKnopf)
	knoepfe.Realize()
	innen.addItem(knoepfe)
	aussen.Add(innen.sizer, border=guiHelper.BORDER_FOR_DIALOGS, flag=wx.ALL)
	dialog.SetSizerAndFit(aussen)

	def schliessen(evt=None):
		global _fenster
		_fenster = None
		dialog.Destroy()

	def fertig(ergebnis):
		offen = _fenster is dialog
		if offen and ergebnis != "danke":
			sendeKnopf.Enable()
		gui.messageBox(t(ergebnis), t("titel", name=anzeige), wx.OK, dialog if offen else gui.mainFrame)
		if ergebnis == "danke" and _fenster is dialog:
			schliessen()
		elif _fenster is dialog:
			text.SetFocus()

	def abschicken(evt):
		import ui

		if not text.GetValue().strip():
			gui.messageBox(t("leer"), t("titel", name=anzeige), wx.OK, dialog)
			text.SetFocus()
			return
		sendeKnopf.Disable()
		ui.message(t("sendet"))
		daten = nachricht(
			addon,
			anzeige,
			text.GetValue(),
			"wunsch" if art.GetSelection() == 1 else "fehler",
			mail.GetValue(),
			technikText(angaben(addon), protokollLesen() if mitProtokoll.GetValue() else "", addon),
		)
		threading.Thread(target=lambda: wx.CallAfter(fertig, senden(daten)), daemon=True).start()

	sendeKnopf.Bind(wx.EVT_BUTTON, abschicken)
	zuKnopf.Bind(wx.EVT_BUTTON, schliessen)
	dialog.Bind(wx.EVT_CLOSE, schliessen)
	dialog.SetEscapeId(wx.ID_CANCEL)

	_fenster = dialog
	gui.mainFrame.prePopup()
	dialog.CentreOnScreen()
	dialog.Show()
	gui.mainFrame.postPopup()
	text.SetFocus()
