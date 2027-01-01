#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Writes metadata/LICENSE, the licence file that goes into the app
# repository package with the binary: the overview and the GNU General
# Public License (LICENSE), then the full text of every other licence in
# LICENSES/. MIT, BSD-2-Clause and Apache-2.0 ask that their text travel
# with the binary. After the pattern of tanmatsu-devilutionx.
#   tools/mklicense.sh

set -euo pipefail
cd "$(dirname "$0")/.."

out=metadata/LICENSE
{
    cat LICENSE
    for f in LICENSES/*.txt; do
        id=$(basename "$f" .txt)
        case "$id" in
            # LICENSE already holds the GPL version 2; Beerware is only in
            # ESP32_QUAKE2's USB helper and OFL-1.1 in the port kit's menu, which
            # the app does not build.
            GPL-2.0-only|GPL-2.0-or-later|Beerware|OFL-1.1) continue ;;
        esac
        printf '\n\n==============================================================================\n%s\n==============================================================================\n\n' "$id"
        cat "$f"
    done
} > "$out"
echo "$out: $(wc -c < "$out") bytes"
