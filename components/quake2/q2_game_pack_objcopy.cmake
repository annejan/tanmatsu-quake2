# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Run by q2_game_pack.cmake (cmake -P) on a mission pack's game code, after
# ld -r made one object of it: writes OUT from IN with objcopy.
#   -DOBJDUMP= -DOBJCOPY= -DNAME=xatrix -DIN=xatrix_all.o -DOUT=xatrix_game.o
#
# - Every name is local except GetGameAPI, which becomes GetGameAPI_<NAME>.
# - The zeroed data (.bss, .sbss) goes to PSRAM: .ext_ram.bss.* is the
#   section that ESP-IDF's linker script puts there. Internal RAM has no
#   room for it (about 44 KB a pack; the badge, build 8: 124 KB of internal
#   RAM free in play).
# - The monsters' animation tables (<monster>_frames_<x>, <monster>_move_<x>:
#   76 KB in xatrix, 68 KB in rogue) go to flash as read-only data. The game
#   code never writes them (no assignment to one in either pack). The rest of
#   .data (about 8 KB a pack) stays in internal RAM.

cmake_minimum_required(VERSION 3.16)

execute_process(COMMAND ${OBJDUMP} -h ${IN} OUTPUT_VARIABLE table RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "objdump -h ${IN} failed")
endif()

set(args --redefine-sym GetGameAPI=GetGameAPI_${NAME} --keep-global-symbol=GetGameAPI_${NAME})
set(to_psram 0)
set(to_flash 0)
string(REPLACE "\n" ";" lines "${table}")
foreach(line IN LISTS lines)
    set(section "")
    if(line MATCHES "^ *[0-9]+ ([^ ]+) +[0-9a-f]+")
        set(section "${CMAKE_MATCH_1}")
    endif()
    if(section MATCHES "^\\.s?bss(\\..*)?$")
        list(APPEND args --rename-section "${section}=.ext_ram.bss.${NAME}${CMAKE_MATCH_1}")
        math(EXPR to_psram "${to_psram} + 1")
    elseif(section MATCHES "^\\.s?data\\.(.*_(frames|move)_.*)$")
        list(APPEND args --rename-section "${section}=.rodata.${NAME}.${CMAKE_MATCH_1},alloc,load,readonly,data,contents")
        math(EXPR to_flash "${to_flash} + 1")
    endif()
endforeach()

execute_process(COMMAND ${OBJCOPY} ${args} ${IN} ${OUT} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "objcopy for the ${NAME} game code failed")
endif()
message(STATUS "${NAME} game code: ${to_psram} sections to PSRAM, ${to_flash} tables to flash")
