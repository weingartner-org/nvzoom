# Copyright (C) 2026 Johannes Weingartner
# SPDX-License-Identifier: GPL-2.0-or-later
# NVZoom - eigene Taskleisten-Gruppe für das Bedienfenster.
# Windows gruppiert Fenster in der Taskleiste nach Programm: das Bedienfenster gehört zu nvda.exe und zeigte darum NVDAs Logo statt seines
# eigenen Icons (Rückmeldung 28.10.). Mit einer eigenen AppUserModelID (PKEY_AppUserModel_ID) am Fenster bekommt es einen eigenen Knopf mit dem
# Icon des Fensters (WM_SETICON / SetIcons).

from __future__ import annotations

import ctypes
from ctypes import wintypes

KENNUNG = "NVAccess.NVDA.NVZoom.Bedienfenster"


class _GUID(ctypes.Structure):
	_fields_ = [("Data1", wintypes.DWORD), ("Data2", wintypes.WORD), ("Data3", wintypes.WORD), ("Data4", ctypes.c_ubyte * 8)]


class _PROPERTYKEY(ctypes.Structure):
	_fields_ = [("fmtid", _GUID), ("pid", wintypes.DWORD)]


class _PROPVARIANT(ctypes.Structure):
	_fields_ = [("vt", ctypes.c_ushort), ("r1", ctypes.c_ushort), ("r2", ctypes.c_ushort), ("r3", ctypes.c_ushort),
		("wert", ctypes.c_void_p), ("rest", ctypes.c_void_p)]


def _guid(text: str) -> _GUID:
	g = _GUID()
	ctypes.oledll.ole32.CLSIDFromString(ctypes.c_wchar_p("{" + text + "}"), ctypes.byref(g))
	return g


_VT_EMPTY, _VT_LPWSTR = 0, 31
_IID_IPROPERTYSTORE = "886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"
_PKEY_APPUSERMODEL = "9F4C2855-9F79-4B39-A8D0-E1D42DE1D5F3"
_PID_ID = 5


def setzeKennung(hwnd: int, kennung: str | None = KENNUNG) -> bool:
	"""Eigene AppUserModelID am Fenster setzen (kennung None: wieder entfernen). True bei Erfolg."""
	store = ctypes.c_void_p()
	shell32 = ctypes.windll.shell32
	shell32.SHGetPropertyStoreForWindow.argtypes = [wintypes.HWND, ctypes.POINTER(_GUID), ctypes.POINTER(ctypes.c_void_p)]
	shell32.SHGetPropertyStoreForWindow.restype = ctypes.c_long
	iid = _guid(_IID_IPROPERTYSTORE)
	if shell32.SHGetPropertyStoreForWindow(hwnd, ctypes.byref(iid), ctypes.byref(store)) < 0 or not store.value:
		return False
	vtbl = ctypes.cast(ctypes.cast(store, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
	# IPropertyStore: 0 QueryInterface, 1 AddRef, 2 Release, 3 GetCount, 4 GetAt, 5 GetValue, 6 SetValue, 7 Commit
	setValue = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, ctypes.POINTER(_PROPERTYKEY), ctypes.POINTER(_PROPVARIANT))(vtbl[6])
	commit = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p)(vtbl[7])
	release = ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p)(vtbl[2])
	try:
		schluessel = _PROPERTYKEY(_guid(_PKEY_APPUSERMODEL), _PID_ID)
		text = ctypes.c_wchar_p(kennung) if kennung else None
		wert = _PROPVARIANT(vt=_VT_LPWSTR if kennung else _VT_EMPTY, wert=ctypes.cast(text, ctypes.c_void_p).value if text else None)
		ok = setValue(store, ctypes.byref(schluessel), ctypes.byref(wert)) >= 0
		return ok and commit(store) >= 0
	finally:
		release(store)
