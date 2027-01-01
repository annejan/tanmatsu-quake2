// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The engine's menus, with one function more: the name of the menu on the
// screen. The gamepad (q2_pad.c) needs to know when the controls menu waits
// for a key, and when the game asks whether to quit; the rest is for test
// runs. Most of the menus are static, so it must be in the same file.

#include "client/menu.c"

const char *M_Which (void)
{
	static const struct { const char *(*key) (int key); const char *name; } menus[] = {
		{M_Main_Key, "main"}, {Game_MenuKey, "game"}, {LoadGame_MenuKey, "load"}, {SaveGame_MenuKey, "save"},
		{Options_MenuKey, "options"}, {Multiplayer_MenuKey, "multiplayer"}, {StartServer_MenuKey, "server"},
		{M_Quit_Key, "quit"}, {M_Credits_Key, "credits"},
	};
	int i;

	if (m_keyfunc == Keys_MenuKey)
		return bind_grab ? "keys grab" : "keys";
	for (i=0 ; i<(int)(sizeof(menus)/sizeof(menus[0])) ; i++)
		if (m_keyfunc == menus[i].key)
			return menus[i].name;
	return "other";
}
