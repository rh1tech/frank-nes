#!/bin/bash
# frank-nes — build for one board: ./build.sh [BOARD] [OUTPUT] [-clean] [-uart]
#   BOARD: M2 M1 Z0 DV OP NA NB FZ FN OL AF PB (default M2), or HOST (SDL2 on this machine)
#   OUTPUT: hdmi (default), vga (HSTX), vgapio (VGA on PIO), composite, cvbs (one-pin
#   composite); which board has which: tools/release_matrix.sh. -uart: console on the UART
# Output: build-<board>[-<output>]/<board>_frank-nes.uf2
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")"
BOARD=M2; CLEAN=0; CONSOLE=""; OUT=hdmi
for a in "$@"; do
    case $a in
        -clean) CLEAN=1 ;;
        -uart) CONSOLE="-DFRANK_CONSOLE=uart" ;;
        -usb) CONSOLE="-DFRANK_CONSOLE=usb" ;;
        -h|--help) sed -n 2,6p "$0"; exit 0 ;;
        hdmi|vga|vgapio|composite|cvbs) OUT=$a ;;
        *) BOARD=$(echo "$a" | tr a-z A-Z) ;;
    esac
done
if [ "$BOARD" = HOST ]; then   # the firmware on SDL2, on this machine (frank-sdk/host)
    B=build-host; [ $CLEAN = 1 ] && rm -rf "$B"
    cmake -S "${FRANK_SDK:-frank-sdk}/host" -B "$B" -DAPP_DIR="$PWD" && cmake --build "$B"
    echo "$B/frank_app [-sd DIR]"; exit 0
fi
B=build-$(echo "$BOARD" | tr A-Z a-z)
[ $OUT = hdmi ] || B=$B-$OUT
case $OUT in
    vga) VIDEO="-DFRANK_VIDEO_OUT=vga -DFRANK_VGA_BACKEND=hstx" ;;
    vgapio) VIDEO="-DFRANK_VIDEO_OUT=vga -DFRANK_VGA_BACKEND=pio" ;;
    *) VIDEO="-DFRANK_VIDEO_OUT=$OUT" ;;
esac
[ $CLEAN = 1 ] && rm -rf "$B"
: "${PICO_SDK_PATH:=$HOME/pico/pico-sdk}"
cmake -S . -B "$B" -G Ninja -DFRANK_BOARD="$BOARD" -DPICO_SDK_PATH="$PICO_SDK_PATH" $VIDEO $CONSOLE ${FRANK_SDK:+-DFRANK_SDK=$FRANK_SDK}
cmake --build "$B"
ls -1 "$B"/*.uf2
