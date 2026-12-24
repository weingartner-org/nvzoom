# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - Hinweis "NVDA ist nicht installiert" (mobiles NVDA) als Fenster, das nichts sperrt.
# Bis 0.2.36 war es ein sperrender Windows-Dialog: das Bedienfenster lag darüber, reagierte auf nichts und NVDA schwieg - es sah nach Absturz aus.
from __future__ import annotations

import wx

from .sprache import _


class InstallHinweis(wx.Dialog):
	"""Mit Show() zeigen. beiAntwort(installieren: bool, nieMehr: bool) kommt genau einmal, nach dem Schließen."""

	def __init__(self, eltern, text: str, titel: str, beiAntwort) -> None:
		super().__init__(eltern, title=titel, style=wx.DEFAULT_DIALOG_STYLE | wx.STAY_ON_TOP)
		self._beiAntwort = beiAntwort
		haupt = wx.BoxSizer(wx.VERTICAL)
		satz = wx.StaticText(self, label=text)
		satz.Wrap(self.FromDIP(520))
		haupt.Add(satz, 0, wx.ALL, self.FromDIP(16))
		self._nie = wx.CheckBox(self, label=_("&Nicht mehr fragen"))
		zeile = wx.BoxSizer(wx.HORIZONTAL)
		ja = wx.Button(self, wx.ID_YES, label=_("Jetzt &installieren"))
		spaeter = wx.Button(self, wx.ID_CANCEL, label=_("&Später"))
		zeile.Add(ja, 0, wx.RIGHT, self.FromDIP(8))
		zeile.Add(spaeter)
		haupt.Add(self._nie, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM, self.FromDIP(16))
		haupt.Add(zeile, 0, wx.LEFT | wx.RIGHT | wx.BOTTOM | wx.ALIGN_RIGHT, self.FromDIP(16))
		ja.SetDefault()
		self.SetEscapeId(wx.ID_CANCEL)
		ja.Bind(wx.EVT_BUTTON, lambda e: self._fertig(True))
		spaeter.Bind(wx.EVT_BUTTON, lambda e: self._fertig(False))
		self.Bind(wx.EVT_CLOSE, lambda e: self._fertig(False))
		self.SetSizerAndFit(haupt)
		self.CentreOnScreen()
		ja.SetFocus()

	def _fertig(self, installieren: bool) -> None:
		fn, self._beiAntwort = self._beiAntwort, None
		if fn is None:
			return
		nie = self._nie.GetValue()
		self.Destroy()
		wx.CallAfter(fn, installieren, nie)
