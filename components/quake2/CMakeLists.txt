# Quake II as an ESP-IDF component.
#
# The engine comes from the esp32-quake2/ submodule (alexkid77/ESP32_QUAKE2),
# unchanged: id Software's Quake II as quake2generic (ozkl/quake2generic),
# with the software renderer, the game code linked in, and alexkid77's work
# for the ESP32-P4 (a PSRAM arena, internal RAM for the hot buffers, unrolled
# span drawers). This file lists the
# sources of that repository's components/quake2/CMakeLists.txt, with these
# differences:
#  - null/cd_null.c is out: port/q2_cd.c plays the music from Ogg files;
#  - the platform calls that its main/ has for Espressif's board come from
#    port/: q2_vid.c (QG_DrawFrame, QG_SetPalette), q2_input.c (QG_GetKey,
#    QG_GetMouseMove), q2_snd.c (SNDDMA_*) and q2_tanmatsu.c (the task, the
#    clock, the way out);
#  - Sys_Error() and Sys_Quit() of other/q_system.c end in _Exit(): they are
#    wrapped (-Wl,--wrap) to go back to the launcher instead, and
#    Sys_FindFirst() and the rest are wrapped to list files on the card;
#  - fopen() and fclose() are wrapped to keep the PAK files open
#    (port/q2_files.c);
#  - p4_memcpy() and p4_memset() are the C library's (components/p4_memcpy
#    of this repository, not of the submodule: its code has no licence);
#  - client/snd_mix.c, client/snd_mem.c and qcommon/cmodel.c are built
#    from copies with a fix each (below);
#  - client/menu.c is built through port/q2_menu.c, which adds a function;
#  - IN_Move() is wrapped (port/q2_pad.c): the gamepad's sticks;
#  - Q_MapLoading() is wrapped (port/q2_map.c), and FS_LoadFile() and
#    Hunk_Begin() (port/q2_bigfile.c);
#  - other/q_hunk.c is built from a copy with a larger pool (below);
#  - the arena is 15 MB instead of 16 (QUAKE_MEMSIZE, below);
#  - Sys_GetGameAPI() is wrapped (port/q2_game.c) to start the game code
#    of a mission pack: components/quake2_xatrix and components/quake2_rogue.
#
# port_esp32.c, the engine's video driver and porting glue, is built as it
# is: it draws 320x240 pictures, which port/display.c scales by 2.

set(E ${CMAKE_CURRENT_LIST_DIR}/esp32-quake2/components/quake2/source)

if(NOT EXISTS ${E}/qcommon/common.c)
    message(FATAL_ERROR "The Quake II engine is missing. Run: git submodule update --init --recursive")
endif()

set(ref_soft_srcs
    r_aclip.c r_alias.c r_bsp.c r_draw.c r_edge.c r_image.c r_light.c
    r_main.c r_misc.c r_model.c r_part.c r_poly.c r_polyse.c r_rast.c
    r_scan.c r_sprite.c r_surf.c
)
list(TRANSFORM ref_soft_srcs PREPEND ${E}/ref_soft/)

set(engine_srcs
    client/cl_cin.c client/cl_ents.c client/cl_fx.c client/cl_input.c
    client/cl_inv.c client/cl_main.c client/cl_newfx.c client/cl_parse.c
    client/cl_pred.c client/cl_scrn.c client/cl_tent.c client/cl_view.c
    client/console.c client/keys.c client/qmenu.c
    client/snd_dma.c
    server/sv_ccmds.c server/sv_ents.c server/sv_game.c server/sv_init.c
    server/sv_main.c server/sv_send.c server/sv_user.c server/sv_world.c
    qcommon/cmd.c qcommon/common.c qcommon/crc.c
    qcommon/cvar.c qcommon/files.c qcommon/md4.c qcommon/net_chan.c
    qcommon/pmove.c
    other/glob.c other/q_arena.c other/q_system.c
    other/vid_lib.c other/vid_menu.c
    net/net_udp.c
    port_esp32.c
)
list(TRANSFORM engine_srcs PREPEND ${E}/)

# client/snd_mix.c, with the volume of 8-bit sounds fixed. Its
# S_PaintChannelFrom8() picks the row of the scale table with
# ch->leftvol >> 11, as in id's 3.19 source; a volume is at most 255, so the
# row is always 0, which is all zeros. On a PC that C code was not used (the
# x86 assembly was). id's 3.21 has >> 3, with ZOID's comment: ">>11 didn't
# make much sense as it would always be zero". Quake II loads every sound as
# 8 bits (s_loadas8bit 1), so without this the game has no sound effects at
# all: the badge, build 3, 2026-12-14. The copy is made at configure time,
# and the build stops when the line is not found, after a submodule update.
set(snd_mix_src ${E}/client/snd_mix.c)
set(snd_mix_copy ${CMAKE_CURRENT_BINARY_DIR}/snd_mix.c)
file(READ ${snd_mix_src} snd_mix_text)
foreach(side left right)
    set(old "snd_scaletable[ ch->${side}vol >> 11]")
    string(FIND "${snd_mix_text}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "client/snd_mix.c changed: '${old}' is not there. Check the fix in components/quake2/CMakeLists.txt.")
    endif()
    string(REPLACE "${old}" "snd_scaletable[ ch->${side}vol >> 3]" snd_mix_text "${snd_mix_text}")
endforeach()
configure_file(${snd_mix_src} ${snd_mix_copy}.in COPYONLY)  # reconfigure when it changes
file(WRITE ${snd_mix_copy} "${snd_mix_text}")
list(APPEND engine_srcs ${snd_mix_copy})

# client/snd_mem.c, with the zone block of a sound as large as what is
# stored in it. S_LoadSound() takes the size from the file's sample width,
# but ResampleSfx() stores 1 byte a sample when s_loadas8bit is 1, which is
# Quake II's default: a 16-bit file left half of its block unused, as in
# id's source. Nearly every sound of the game and the packs is 16-bit at
# 22050 Hz. On rhangar1 (Ground Zero) the zone grew to 11.3 MB of the 15 MB
# arena while the map loaded, and its textures no longer fitted (the
# badge, build 13, 2026-12-15). The copy is made at configure time, and the
# build stops when the line is not found, after a submodule update.
set(snd_mem_src ${E}/client/snd_mem.c)
set(snd_mem_copy ${CMAKE_CURRENT_BINARY_DIR}/snd_mem.c)
file(READ ${snd_mem_src} snd_mem_text)
set(old "len = len * info.width * info.channels;")
string(FIND "${snd_mem_text}" "${old}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "client/snd_mem.c changed: '${old}' is not there. Check the fix in components/quake2/CMakeLists.txt.")
endif()
string(REPLACE "${old}" "len = len * (s_loadas8bit->value ? 1 : info.width) * info.channels;  // components/quake2/CMakeLists.txt" snd_mem_text "${snd_mem_text}")
configure_file(${snd_mem_src} ${snd_mem_copy}.in COPYONLY)  # reconfigure when it changes
file(WRITE ${snd_mem_copy} "${snd_mem_text}")
list(APPEND engine_srcs ${snd_mem_copy})

# qcommon/cmodel.c, the server's copy of the map, with other limits for its
# tables (static, in PSRAM). ESP32_QUAKE2 halved id's limits in
# qcommon/qfiles.h. Two maps of the game have more brush sides than that:
# command has 35151 and hangar2 36077, so they stopped with "Map has too
# many planes" (sic: id's message for brush sides; the badge, build 6,
# 2026-12-14). Three other tables have far more room than any map needs.
# The largest counts in the maps of the game and of both mission packs
# (pak0.pak of baseq2, xatrix and rogue, counted on the PC):
#   brush sides 36077 (hangar2)  limit 32768 -> 40960   +64 KB
#   planes      17816 (xswamp)   limit 32768 -> 20480  -240 KB
#   nodes        9507 (xswamp)   limit 32768 -> 12288  -246 KB
#   leafs        9542 (xswamp)   limit 32768 -> 12288  -320 KB
#   visibility 826503 (xreactor) limit 0x80000 -> 0xD0000  +320 KB
#   texinfo      5313 (rammo2)   limit  4096 ->  5632   +86 KB
# The renderer loads the map itself (ref_soft/r_model.c, into the hunk) and
# does not use these limits. The limits are set after the includes, so only
# this file's tables change; the build stops when the include is not found.
set(cmodel_src ${E}/qcommon/cmodel.c)
set(cmodel_copy ${CMAKE_CURRENT_BINARY_DIR}/cmodel.c)
file(READ ${cmodel_src} cmodel_text)
set(cmodel_anchor "#include \"qcommon.h\"\n")
string(FIND "${cmodel_text}" "${cmodel_anchor}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "qcommon/cmodel.c changed: '#include \"qcommon.h\"' is not there. Check the limits in components/quake2/CMakeLists.txt.")
endif()
string(REPLACE "${cmodel_anchor}" "${cmodel_anchor}
// Limits of this port: components/quake2/CMakeLists.txt.
#undef MAX_MAP_BRUSHSIDES
#define MAX_MAP_BRUSHSIDES 40960
#undef MAX_MAP_PLANES
#define MAX_MAP_PLANES 20480
#undef MAX_MAP_NODES
#define MAX_MAP_NODES 12288
#undef MAX_MAP_LEAFS
#define MAX_MAP_LEAFS 12288
#undef MAX_MAP_VISIBILITY
#define MAX_MAP_VISIBILITY 0xD0000
#undef MAX_MAP_TEXINFO
#define MAX_MAP_TEXINFO 5632
" cmodel_text "${cmodel_text}")
configure_file(${cmodel_src} ${cmodel_copy}.in COPYONLY)  # reconfigure when it changes
file(WRITE ${cmodel_copy} "${cmodel_text}")
list(APPEND engine_srcs ${cmodel_copy})

# other/q_hunk.c, the renderer's model memory: a static pool in PSRAM of
# 8.5 MB instead of 7. A map file goes to its top while it loads
# (port/q2_bigfile.c), and the world goes under it: about as large as the
# file. The largest map file of the game, space.bsp, is 3.1 MB, and 7 MB
# was 100 KB short; the half MB came from the arena (QUAKE_MEMSIZE, below).
# The mission packs' largest, rhangar1.bsp, is 3.98 MB, with a world of
# about 4.15 MB: one MB more, from the PSRAM heap, which had 2.0 MB free
# while it loaded (the badge, build 11, 2026-12-15).
# port/q2_bigfile.c gets the same size.
set(hunk_pool_size "(17*512*1024)")
set(hunk_src ${E}/other/q_hunk.c)
set(hunk_copy ${CMAKE_CURRENT_BINARY_DIR}/q_hunk.c)
file(READ ${hunk_src} hunk_text)
set(old "#define HUNK_POOL_SIZE (7 * 1024 * 1024)")
string(FIND "${hunk_text}" "${old}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "other/q_hunk.c changed: '${old}' is not there. Check the pool size in components/quake2/CMakeLists.txt.")
endif()
string(REPLACE "${old}" "#define HUNK_POOL_SIZE ${hunk_pool_size}  // components/quake2/CMakeLists.txt" hunk_text "${hunk_text}")
configure_file(${hunk_src} ${hunk_copy}.in COPYONLY)  # reconfigure when it changes
file(WRITE ${hunk_copy} "${hunk_text}")
list(APPEND engine_srcs ${hunk_copy})

# The game itself (baseq2's gamex86.dll on a PC), linked in.
set(game_srcs
    g_ai.c g_chase.c g_cmds.c g_combat.c g_func.c g_items.c g_main.c
    g_misc.c g_monster.c g_phys.c g_save.c g_spawn.c g_svcmds.c g_target.c
    g_trigger.c g_turret.c g_utils.c g_weapon.c m_actor.c m_berserk.c
    m_boss2.c m_boss3.c m_boss31.c m_boss32.c m_brain.c m_chick.c m_flash.c
    m_flipper.c m_float.c m_flyer.c m_gladiator.c m_gunner.c m_hover.c
    m_infantry.c m_insane.c m_medic.c m_move.c m_mutant.c m_parasite.c
    m_soldier.c m_supertank.c m_tank.c p_client.c p_hud.c p_trail.c
    p_view.c p_weapon.c q_shared.c
)
list(TRANSFORM game_srcs PREPEND ${E}/game/)

set(port_srcs
    port/audio.c
    port/cd_ogg.c
    port/display.c
    port/q2_cd.c
    port/q2_files.c
    port/q2_bigfile.c port/q2_game.c port/q2_input.c port/q2_map.c port/q2_memstat.c
    port/q2_menu.c port/q2_pad.c
    port/q2_snd.c
    port/q2_sys.c
    port/q2_tanmatsu.c
    port/q2_vid.c
    port/sdlog.c
    port/stb_vorbis.c
    port/usb_mouse.c
    port/usb_pad.c
)
if(NOT Q_RELEASE)
    # Test runs from a script on the card, with a made-up gamepad
    list(APPEND port_srcs port/autorun.c port/usb_pad_test.c port/usb_pad_log.c)
endif()

idf_component_register(
    SRCS ${engine_srcs} ${ref_soft_srcs} ${game_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_REQUIRES
        badge-bsp
        esp_driver_i2s
        esp_driver_ppa
        esp_lcd
        esp_mm
        esp_pm
        esp_timer
        esp_system
        fatfs
        freertos
        lwip
        p4_memcpy
        quake2_rogue
        quake2_xatrix
        tpk_badge_hid
        tpk_crashlog
    LDFRAGMENTS linker.lf
)

# The engine includes its headers from its source folder ("client/keys.h",
# "qcommon/qcommon.h"), and so do the port's files. -iquote: only for
# #include "...", so that the engine's names do not hide a system header.
target_compile_options(${COMPONENT_LIB} PRIVATE "-iquote${E}")

# GCC 15 compiles C23 by default. The engine is C of 1997, with functions
# declared as f() and called with arguments: C11 for the whole component.
target_compile_options(${COMPONENT_LIB} PRIVATE "-std=gnu11")

# q2_vid.c reads the 8-bit picture and writes the RGB565 one 32 bits at a
# time, as the sibling ports do.
target_compile_options(${COMPONENT_LIB} PRIVATE "-fno-strict-aliasing")

# The engine: no warnings, and the old ways of C that newer compilers stop at
# are allowed.
set(old_c "-w;-Wno-error=implicit-function-declaration;-Wno-error=int-conversion;-Wno-error=incompatible-pointer-types;-fno-strict-aliasing")
set_source_files_properties(${engine_srcs} ${game_srcs} port/q2_menu.c PROPERTIES COMPILE_OPTIONS "${old_c}")
# The renderer is the hot path: upstream builds it with these flags.
set_source_files_properties(${ref_soft_srcs} PROPERTIES COMPILE_OPTIONS
    "${old_c};-O3;-funroll-loops;-fno-math-errno;-fno-stack-protector")

# The copy of snd_mix.c includes "client.h" and "snd_loc.h" from its own
# folder, which is now another one.
set_property(SOURCE ${snd_mix_copy} APPEND PROPERTY COMPILE_OPTIONS "-iquote${E}/client")
set_property(SOURCE ${snd_mem_copy} APPEND PROPERTY COMPILE_OPTIONS "-iquote${E}/client")
set_property(SOURCE ${cmodel_copy} APPEND PROPERTY COMPILE_OPTIONS "-iquote${E}/qcommon")
set_property(SOURCE ${hunk_copy} APPEND PROPERTY COMPILE_OPTIONS "-iquote${E}/other")
set_property(SOURCE port/q2_bigfile.c APPEND PROPERTY COMPILE_DEFINITIONS "Q2_HUNK_POOL_SIZE=${hunk_pool_size}")

# The engine's arena in PSRAM (other/q_system.c): 15 MB instead of 16.
# The music needs about 400 KB of PSRAM outside the arena (port/cd_ogg.c);
# with 16 MB, 1.3 MB was left in play. With 15 MB power2 ran out of arena
# (the badge, build 6), when the map files of 3 MB still went to the arena;
# they go to the hunk pool now (port/q2_bigfile.c). Build 7, with 15.5 MB:
# at least 1966 KB of the arena free in play, on base1. Half a MB of it
# went to the hunk pool (above).
set_property(SOURCE ${E}/other/q_system.c APPEND PROPERTY COMPILE_DEFINITIONS "QUAKE_MEMSIZE=(15*1024*1024)")

# stb_vorbis is one large file of someone else's: no warnings either.
set_source_files_properties(port/stb_vorbis.c PROPERTIES COMPILE_OPTIONS "-w")

# other/q_system.c ends the program with _Exit(); port/q2_sys.c takes over.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=Sys_Error"
    "-Wl,--wrap=Sys_Quit"
    "-Wl,--wrap=Sys_FindFirst"
    "-Wl,--wrap=Sys_FindNext"
    "-Wl,--wrap=Sys_FindClose"
    "-Wl,--wrap=fopen"
    "-Wl,--wrap=fclose"
    "-Wl,--wrap=Q_MapLoading"
    "-Wl,--wrap=FS_LoadFile"
    "-Wl,--wrap=Hunk_Begin"
    "-Wl,--wrap=Sys_GetGameAPI"
    "-Wl,--wrap=IN_Move")
if(NOT Q_RELEASE)
    # port/usb_pad_log.c
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=hid_host_device_start"
        "-Wl,--wrap=decode_descriptor_register_driver"
        "-Wl,--wrap=handle_gamepad_event"
        "-Wl,--wrap=handle_mouse_event")
endif()
