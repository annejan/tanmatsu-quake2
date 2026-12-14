// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A map that loads while the client still draws.
//
// ESP32_QUAKE2's SV_SpawnServer() calls Q_MapLoading() (port_esp32.c) first:
// it frees the renderer's models, the world too, to make room for the new
// map. On a PC the old map stays until the new one is there. The client
// draws nothing during a load because of the loading plaque
// (SCR_BeginLoadingPlaque()), but that does not come up with the console
// down. Typing "map space" in the console while playing space (the badge,
// build 6, 2026-12-14) then drew a frame with the freed world:
// "Mod_PointInLeaf: bad model". So the screen stops here, as the plaque
// does, until the client has the new map (cl_ents.c, SCR_EndLoadingPlaque()).
// Q_MapLoading() is wrapped (-Wl,--wrap, CMakeLists.txt).

#include "client/client.h"

void __real_Q_MapLoading(void);

void __wrap_Q_MapLoading(void) {
    if (cls.state == ca_active && !cls.disable_screen) {
        cls.disable_screen     = Sys_Milliseconds();
        cls.disable_servercount = cl.servercount;
    }
    __real_Q_MapLoading();
}
