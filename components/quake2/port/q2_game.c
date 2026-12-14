// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The game code that goes with the game folder.
//
// On a PC, Sys_GetGameAPI() loads game.so from the game folder: baseq2,
// xatrix (The Reckoning) or rogue (Ground Zero). Here all three are in the
// binary: the base game in this component, the mission packs in
// components/quake2_xatrix and components/quake2_rogue, each with its own
// GetGameAPI renamed (q2_game_pack.cmake). Sys_GetGameAPI() is wrapped
// (-Wl,--wrap, CMakeLists.txt). The server calls it at each new map, after
// the game folder is set.

#include <string.h>
#include <strings.h>
#include "qcommon/qcommon.h"

void* __real_Sys_GetGameAPI(void* parms);
void* GetGameAPI_xatrix(void* import);
void* GetGameAPI_rogue(void* import);

void* __wrap_Sys_GetGameAPI(void* parms) {
    const char* dir   = FS_Gamedir();
    const char* slash = strrchr(dir, '/');
    const char* name  = slash != NULL ? slash + 1 : dir;
    if (strcasecmp(name, "xatrix") == 0) {
        Com_Printf("Game code: The Reckoning (xatrix)\n");
        return GetGameAPI_xatrix(parms);
    }
    if (strcasecmp(name, "rogue") == 0) {
        Com_Printf("Game code: Ground Zero (rogue)\n");
        return GetGameAPI_rogue(parms);
    }
    return __real_Sys_GetGameAPI(parms);
}
