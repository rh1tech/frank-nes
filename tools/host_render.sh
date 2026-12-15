#!/bin/bash
# frank-nes — the menu screens rendered on this machine (no board needed),
# through the firmware's own drawing code, as PNGs.
#
#   tools/host_render.sh [OUT_DIR] [COVER.555] [DESCR.txt]   (default build-host-ui/)
#
# Both colour sets: HSTX (M2 ...) and PIO (M1, Z0: the DC-balanced levels).
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
OUT=${1:-build-host-ui}
mkdir -p "$OUT"
U=src/ui
cc -O1 -g -Wall -Wno-unused-function -Isrc -I$U -I$U/fonts \
    tools/host_render.c $U/gfx.c $U/palette.c $U/fonts.c $U/pixfont.c $U/theme.c $U/ui_core.c \
    $U/art.c $U/browser_view.c $U/ui_demo.c $U/settings_ui.c $U/padview.c $U/welcome.c $U/padart.c src/app/settings.c -lm -o "$OUT/host_render"
"$OUT/host_render" "$OUT" "$2" "$3"
FN_PIO=1 "$OUT/host_render" "$OUT" "$2" "$3"
python3 - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for p in glob.glob(os.path.join(sys.argv[1], "*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
echo "PNGs in $OUT/"
