// Drückt eine Tastenkombination wie von Hand, z. B. "insert+alt+z" (Insert = NVDA-Taste).
// Für automatische Tests des Add-ons in NVDA. Mehrere Kombinationen nacheinander: je ein Argument.
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

static WORD taste(const std::wstring& n) {
	struct { const wchar_t* name; WORD vk; } t[] = { { L"insert", VK_INSERT }, { L"alt", VK_MENU }, { L"shift", VK_SHIFT },
		{ L"control", VK_CONTROL }, { L"pageup", VK_PRIOR }, { L"pagedown", VK_NEXT }, { L"tab", VK_TAB }, { L"enter", VK_RETURN },
		{ L"escape", VK_ESCAPE }, { L"down", VK_DOWN }, { L"up", VK_UP }, { L"left", VK_LEFT }, { L"right", VK_RIGHT },
		{ L"end", VK_END }, { L"home", VK_HOME }, { L"capslock", VK_CAPITAL }, { L"numpadplus", VK_ADD }, { L"numpadminus", VK_SUBTRACT },
		{ L"space", VK_SPACE } };
	for (auto& e : t) if (n == e.name) return e.vk;
	if (n.size() == 1 && iswalnum(n[0])) return (WORD)towupper(n[0]);
	return 0;
}

static void senden(WORD vk, bool los) {
	INPUT i{}; i.type = INPUT_KEYBOARD; i.ki.wVk = vk;
	i.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
	i.ki.dwFlags = (los ? KEYEVENTF_KEYUP : 0);
	if (vk == VK_INSERT || vk == VK_PRIOR || vk == VK_NEXT || vk == VK_END || vk == VK_HOME || (vk >= VK_LEFT && vk <= VK_DOWN)) i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
	SendInput(1, &i, sizeof(i));
	Sleep(30);
}

int wmain(int argc, wchar_t** argv) {
	for (int a = 1; a < argc; a++) {
		std::vector<WORD> folge; std::wstring s = argv[a], teil;
		for (size_t p = 0; p <= s.size(); p++) {
			if (p == s.size() || s[p] == L'+') { WORD vk = taste(teil); if (!vk) { fwprintf(stderr, L"Unbekannte Taste: %ls\n", teil.c_str()); return 2; } folge.push_back(vk); teil.clear(); }
			else teil += (wchar_t)towlower(s[p]);
		}
		for (WORD vk : folge) senden(vk, false);
		for (auto it = folge.rbegin(); it != folge.rend(); ++it) senden(*it, true);
		Sleep(400);
	}
	return 0;
}
