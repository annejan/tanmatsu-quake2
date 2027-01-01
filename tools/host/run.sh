#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Plays Quake II on a PC from a script (port/autorun.h), with a made-up
# gamepad whose reports go through the port kit's own decoder:
#
#   tools/host/run.sh <folder with baseq2/pak0.pak> <script> [the engine's arguments]
#
# The folder must be one to write in: config.cfg, the saved games and the
# pictures (shots/) go there. It needs managed_components/: build for the
# badge once. And gcc -m32: the engine is made for 32 bits. The base game
# only, without the mission packs' code.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
data=$(cd "$1" && pwd)
script=$2
shift 2
out=$root/build/host
mkdir -p "$out"
engine=$root/components/quake2/esp32-quake2/components/quake2/source
port=$root/components/quake2/port
kit=$root/port-kit/components
managed=$root/managed_components
include=(-I "$root/tools/host/stubs" -I "$port" -I "$managed/badgeteam__badge-bsp" -I "$managed/badgeteam__hid-host/include"
    -I "$managed/espressif__usb_host_hid/include" -I "$kit/tpk_badge_hid/include" -I "$kit/tpk_crashlog/include"
    -I "$root/components/p4_memcpy" -I "$root/port-kit/test/stubs" -iquote "$engine")
flags=(-m32 -O1 -g -D_GNU_SOURCE -fno-strict-aliasing -fcommon -std=gnu11 "${include[@]}")
old=(-w -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types)
# The engine's lists of files, as the badge's build has them. The files with a
# fix in the badge's build are here as they are.
list() { sed -n "/^set($1/,/^)/p" "$root/components/quake2/CMakeLists.txt" | grep -o '[a-z_0-9/]*\.c' | sed "s#^#$2#"; }
objects=()
for name in $(list engine_srcs "") client/snd_mix.c client/snd_mem.c qcommon/cmodel.c other/q_hunk.c $(list ref_soft_srcs ref_soft/) $(list game_srcs game/); do
    object=$out/${name//\//_}.o
    objects+=("$object")
    [ "$object" -nt "$engine/$name" ] || gcc "${flags[@]}" "${old[@]}" -DQUAKE_MEMSIZE="(32*1024*1024)" -c "$engine/$name" -o "$object"
done
gcc "${flags[@]}" "${old[@]}" -c "$port/q2_menu.c" -o "$out/q2_menu.o"
wrap=IN_Move,--wrap=handle_gamepad_event,--wrap=decode_descriptor_register_driver,--wrap=Sys_Error,--wrap=Sys_Quit,--wrap=Sys_FindFirst,--wrap=Sys_FindNext,--wrap=Sys_FindClose
gcc "${flags[@]}" -Wall -Wno-unused -Wl,--wrap=$wrap -o "$out/quake2" \
    "$root/tools/host/main.c" "$port"/{autorun,usb_pad,usb_pad_test,usb_pad_log,q2_pad,q2_input,q2_sys,q2_vid}.c \
    "$kit/tpk_badge_hid/src/badge_hid_drivers.c" "$managed"/badgeteam__hid-host/src/hid_{gamepad,layout}.c "$out/q2_menu.o" "${objects[@]}" -lm
cp "$script" "$data/autorun.txt"
"$out/quake2" "$data" "$@"
