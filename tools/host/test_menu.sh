#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# Builds and runs tools/host/test_menu.c: PicoDrive's menu (main/gamemenu.c)
# with the port kit's tpk_menu on the PC, played through the BSP's own input
# events and the kit's own gamepad report by the kit's scripted badge.
#   tools/host/test_menu.sh [folder for pictures]
# Every picture that the menu draws in parts is compared with the whole page
# drawn anew (TPK_MENU_CHECK_DRAW).
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out=$root/build/host
mkdir -p "$out/menu-scratch"
bsp=$root/managed_components/badgeteam__badge-bsp
hid=$root/managed_components/badgeteam__hid-host/include
menu=$root/port-kit/components/tpk_menu
[ -d "$bsp" ] || { echo "managed_components is missing: run 'make build' once" >&2; exit 2; }
gcc -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -DTPK_MENU_COUNT_PIXELS -DTPK_MENU_CHECK_DRAW \
    -I "$menu/test/stubs" -I "$bsp" -I "$hid" -I "$root/port-kit/components/tpk_badge_hid/include" \
    -I "$menu/include" -I "$menu/src" -I "$menu/test" -I "$root/main" \
    -o "$out/test_menu" "$root/tools/host/test_menu.c" "$root/main/gamemenu.c" "$root/main/settings.c" \
    "$root/main/safefile.c" "$menu/src/tpk_menu.c" "$menu/src/tpk_menu_draw.c" "$menu/src/tpk_menu_font.c"
if [ -n "$1" ]; then
    mkdir -p "$1"
    "$out/test_menu" "$out/menu-scratch" "$1"
    # PNG beside each picture, when Python has PIL
    python3 - "$1" <<'PY' || true
import pathlib, sys
from PIL import Image
for p in sorted(pathlib.Path(sys.argv[1]).glob("*.ppm")):
    Image.open(p).save(p.with_suffix(".png"))
    p.unlink()
PY
else
    "$out/test_menu" "$out/menu-scratch"
fi
