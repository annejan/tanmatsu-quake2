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
#  - client/snd_mix.c is built from a copy with one fix (below);
#  - the arena is 15 MB instead of 16 (QUAKE_MEMSIZE, below).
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
    client/console.c client/keys.c client/menu.c client/qmenu.c
    client/snd_dma.c client/snd_mem.c
    server/sv_ccmds.c server/sv_ents.c server/sv_game.c server/sv_init.c
    server/sv_main.c server/sv_send.c server/sv_user.c server/sv_world.c
    qcommon/cmd.c qcommon/cmodel.c qcommon/common.c qcommon/crc.c
    qcommon/cvar.c qcommon/files.c qcommon/md4.c qcommon/net_chan.c
    qcommon/pmove.c
    other/glob.c other/q_arena.c other/q_hunk.c other/q_system.c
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
    port/crashlog.c
    port/display.c
    port/q2_cd.c
    port/q2_files.c
    port/q2_input.c
    port/q2_snd.c
    port/q2_sys.c
    port/q2_tanmatsu.c
    port/q2_vid.c
    port/sdlog.c
    port/stb_vorbis.c
    port/usb_mouse.c
)

idf_component_register(
    SRCS ${engine_srcs} ${ref_soft_srcs} ${game_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_REQUIRES
        badge-bsp
        badge_hid
        bootloader_support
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
set_source_files_properties(${engine_srcs} ${game_srcs} PROPERTIES COMPILE_OPTIONS "${old_c}")
# The renderer is the hot path: upstream builds it with these flags.
set_source_files_properties(${ref_soft_srcs} PROPERTIES COMPILE_OPTIONS
    "${old_c};-O3;-funroll-loops;-fno-math-errno;-fno-stack-protector")

# The copy of snd_mix.c includes "client.h" and "snd_loc.h" from its own
# folder, which is now another one.
set_property(SOURCE ${snd_mix_copy} APPEND PROPERTY COMPILE_OPTIONS "-iquote${E}/client")

# The engine's arena in PSRAM (other/q_system.c): 15 MB instead of 16. The
# first level uses 12.5 MB of it; with 16 MB, 1.3 MB of PSRAM was left in
# play, too little for a music track and its decoder (1 to 1.5 MB).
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
    "-Wl,--wrap=fclose")

if(NOT Q_RELEASE)
    # port/crashlog.c keeps the registers of a crash for the next run.
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
endif()
