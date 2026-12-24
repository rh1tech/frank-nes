# release_matrix.sh — the release variants, "BOARD OUTPUT": every video output
# frank-sdk has for the board among HDMI, VGA (vga: HSTX, vgapio: PIO),
# composite (the 8-pin DAC) and cvbs (one-pin composite).
# Not here: UKTailwind (TW), which does not run 504 MHz.
# Sourced by release.sh.
# SPDX-License-Identifier: GPL-3.0-or-later
VARIANTS=()
for b in M2 M1 Z0 DV OP NA NB FZ FN OL AF PB; do VARIANTS+=("$b hdmi"); done
VARIANTS+=("M2 vga" "M2 vgapio" "OP vga" "OP vgapio" "PB vga" "PB vgapio"
           "M1 vgapio" "DV vgapio" "Z0 vgapio"
           "M2 composite" "M1 composite" "PB cvbs")
