#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Builds and runs tools/host/test_input.c: the badge's input, settings and
# save-file code on the PC, with the BSP's and the kit's own headers.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out=$root/build/host
mkdir -p "$out/scratch"
bsp=$root/managed_components/badgeteam__badge-bsp
hid=$root/managed_components/badgeteam__hid-host/include
[ -d "$bsp" ] || { echo "managed_components is missing: run 'make build' once" >&2; exit 2; }
gcc -O1 -g -Wall -Wextra -Werror -I "$root/tools/host/stubs" -I "$bsp" -I "$hid" \
    -I "$root/port-kit/components/tpk_badge_hid/include" -I "$root/main" -I "$root/components/picodrive/port" \
    -o "$out/test_input" "$root/tools/host/test_input.c" "$root/main/input.c" "$root/main/settings.c" "$root/main/safefile.c"
"$out/test_input" "$out/scratch"
