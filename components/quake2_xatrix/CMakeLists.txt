# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The Reckoning, Quake II's mission pack: Yamagi Quake II's game code (xatrix/, an
# unchanged submodule). See components/quake2/q2_game_pack.cmake.

include(${CMAKE_CURRENT_LIST_DIR}/../quake2/q2_game_pack.cmake)
q2_game_pack(xatrix ${CMAKE_CURRENT_LIST_DIR}/xatrix)
