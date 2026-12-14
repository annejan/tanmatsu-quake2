# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A mission pack's game code as an ESP-IDF component beside the engine:
# Yamagi Quake II's xatrix (The Reckoning) or rogue (Ground Zero), from an
# unchanged submodule. On a PC each game is a library of its own that the
# engine loads; here all three are linked into one binary.
#
# The packs and the base game (in components/quake2) define the same names:
# GetGameAPI, SP_monster_soldier, Com_Printf and hundreds more. So, after
# the library is built, its objects become one object (ld -r) in which
# every name is local except GetGameAPI, renamed to GetGameAPI_<name>
# (objcopy, q2_game_pack_objcopy.cmake, which also moves the pack's data out
# of internal RAM). port/q2_game.c calls the one that goes with the game
# folder. The names the pack takes from outside (the C library) stay as
# they are.
#
# shared/rand.c is not built: its KISS generator keeps a table of 16 MB
# (QARY, 0x200000 times 8 bytes). port/q2_game_rand.c is built instead.

macro(q2_game_pack name src)
    file(GLOB_RECURSE pack_srcs ${src}/src/*.c)
    list(FILTER pack_srcs EXCLUDE REGEX "/shared/rand\\.c$")
    if(NOT pack_srcs)
        message(FATAL_ERROR "The ${name} game code is missing. Run: git submodule update --init --recursive")
    endif()

    idf_component_register(
        SRCS ${pack_srcs} ${CMAKE_CURRENT_LIST_DIR}/../quake2/port/q2_game_rand.c)

    # Someone else's code: no warnings. YQ2OSTYPE and YQ2ARCH go into save
    # games, which a game refuses when they differ.
    target_compile_options(${COMPONENT_LIB} PRIVATE -w -std=gnu11 -fno-strict-aliasing)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        YQ2OSTYPE="Tanmatsu" YQ2ARCH="riscv32")

    set(pack_all ${CMAKE_CURRENT_BINARY_DIR}/${name}_all.o)
    set(pack_game ${CMAKE_CURRENT_BINARY_DIR}/${name}_game.o)
    add_custom_command(TARGET ${COMPONENT_LIB} POST_BUILD
        COMMAND ${CMAKE_LINKER} -r --whole-archive $<TARGET_FILE:${COMPONENT_LIB}> -o ${pack_all}
        COMMAND ${CMAKE_COMMAND} -DOBJDUMP=${CMAKE_OBJDUMP} -DOBJCOPY=${CMAKE_OBJCOPY}
                -DNAME=${name} -DIN=${pack_all} -DOUT=${pack_game}
                -P ${CMAKE_CURRENT_LIST_DIR}/../quake2/q2_game_pack_objcopy.cmake
        COMMAND ${CMAKE_COMMAND} -E rm -f $<TARGET_FILE:${COMPONENT_LIB}>
        COMMAND ${CMAKE_AR} rcs $<TARGET_FILE:${COMPONENT_LIB}> ${pack_game}
        COMMENT "Hiding the names of the ${name} game code"
        VERBATIM)
endmacro()
