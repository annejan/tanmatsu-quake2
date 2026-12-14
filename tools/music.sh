#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Makes Quake II's music small for the badge.
#
# The game streams a track from the card and decodes it while it plays
# (components/quake2/port/cd_ogg.c). The GOG release's tracks are 44100 Hz
# Ogg Vorbis of 5 to 8 MB; this makes them 22050 Hz Ogg Vorbis of about
# 64 kbit/s: about 1 MB each, less work for the decoder, and on the badge's
# speaker no different. Those are the files that were played on the badge.
#
# Usage: tools/music.sh FROM TO
#   FROM  a folder with track02.ogg to track21.ogg (Track02.ogg and so on
#         from the GOG installer's app/music; 12 to 21 are the mission
#         packs'), or with track02.wav and the rest
#   TO    the folder to write them to: /quake2/music on the SD card
#
# Needs ffmpeg with libvorbis.

set -euo pipefail

if [ $# -ne 2 ]; then
    echo "Usage: $0 FROM TO" >&2
    exit 2
fi
from=$1
to=$2
mkdir -p "$to"

shopt -s nullglob nocaseglob
found=0
for src in "$from"/track[0-9][0-9].ogg "$from"/track[0-9][0-9].wav "$from"/track[0-9][0-9].flac; do
    name=$(basename "$src")
    out="$to/$(echo "${name%.*}" | tr 'A-Z' 'a-z').ogg"
    echo "$name -> $out"
    ffmpeg -hide_banner -loglevel error -y -i "$src" -vn -ar 22050 -ac 2 -c:a libvorbis -q:a 1 "$out"
    found=$((found + 1))
done

if [ "$found" -eq 0 ]; then
    echo "No trackNN.ogg, .wav or .flac in $from" >&2
    exit 1
fi
du -ch "$to"/track*.ogg | tail -1
