<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-nes

An NES emulator for the RP2350 boards with 8 MB of PSRAM: QuickNES (Shay Green,
the libretro fork, 55 mappers, the VRC7's FM sound by emu2413) as murmnes,
frank-nes v1, had it, with new menus at 640×480 in 256 colours. HDMI (HSTX or
PIO), VGA and composite TV, sound over HDMI or the board's own output, NES and
SNES pads, USB pads and keyboards, the games on an SD card. The board code is
[frank-sdk](https://github.com/rh1tech/frank-sdk) (the `frank-sdk` submodule).

frank-nes v2 is a rewrite of the firmware around the same emulation core; v1
(murmnes) is kept on the `v1-archive` branch, with its releases.

Images are `<target>_frank-nes_<output>_A_BB.uf2`, one for each video output:
`hdmi`, `vga` (HSTX), `vgapio` (VGA on PIO; try it if `vga` does not suit your
monitor), `composite` (the 8-pin DAC) and `cvbs` (one-pin composite, NTSC).

| Board | Target | Outputs | Status |
|---|---|---|---|
| FRANK M2 (Murmulator 2.0 pinout), FRANK PGA rev A | `M2` | `hdmi` `vga` `vgapio` `composite` | `hdmi` tested; the others run a game at full speed on the board, picture not seen yet |
| FRANK PGA rev B | `PB` | `hdmi` `vga` `vgapio` `cvbs` | `hdmi` tested; `cvbs` runs a game at full speed on the board, picture not seen yet; VGA not run yet |
| Murmulator 1.x with a Pico 2 | `M1` | `hdmi` (PIO) `vgapio` `composite` | builds, not run yet |
| Waveshare RP2350-PiZero | `Z0` | `hdmi` (PIO) `vgapio` | `hdmi` tested |
| Pimoroni Pico DV Demo Base with a Pico Plus 2 | `DV` | `hdmi` (PIO) `vgapio` | builds, not run yet |
| Olimex PICO-PC with a Pico 2 | `OP` (was `PC`) | `hdmi` `vga` `vgapio` | builds, not run yet |
| Olimex RP2350pc | `OL` | `hdmi` | builds, not run yet |
| FRANK Next rev A / rev B | `NA`, `NB` | `hdmi` | builds, not run yet |
| FRANK Z0 | `FZ` | `hdmi` | builds, not run yet |
| FRANK Nano | `FN` | `hdmi` | builds, not run yet |
| Adafruit Fruit Jam | `AF` | `hdmi` | builds, not run yet |

| | |
|---|---|
| CPU | RP2350 at 504 MHz (1.65 V; from 252 at a cold start, 378 with PIO HDMI; `cvbs` 501, fixed), both cores |
| Memory | 520 KB SRAM (the menus' frame and the game's in one 300 KB arena), 8 MB PSRAM (the ROM, the box art, the save states' pictures), 16 MB flash |
| Video | the NES's 256×240 stretched to the width of 320×240 (4:3, no bars at the sides) shown 2×2 at 640×480@60; the menus in 640×480; the CRT look (scanlines, an aperture grille); `cvbs` is 320×240: the menus halved, no CRT look |
| Sound | the 2A03's five channels and the cartridges' (Konami VRC6 and VRC7, Namco 163, Sunsoft 5B) at 44.1 kHz, over HDMI or the board's DAC (I2S, a codec, PWM) |
| Input | NES and SNES pads, USB pads (up to 4) and keyboards, PS/2 keyboards |
| Data | `.nes` (iNES, NES 2.0) in `/nes/` on a FAT32/exFAT card |

<p align="center">
  <img src="screenshots/welcome.png" width="32%" alt="The welcome screen" />
  <img src="screenshots/browser.png" width="32%" alt="The games" />
  <img src="screenshots/settings.png" width="32%" alt="The settings" />
</p>

## Installing

1. Copy `sdcard/` to the root of the card (`release/sdcard_A_BB.zip` of a
   release has it) and your games into `/nes`. Box art is not included:
   `tools/mkmeta.py` makes `metadata.bin` from a ScreenScraper download of
   your own.
2. Flash your board's `<board>_frank-nes_<output>_A_BB.uf2`: hold BOOTSEL, plug in,
   copy the UF2 to the drive.

`sdcard/README.md` has the card's layout: the settings, the save states, your
own palette (`/nes/palettes/custom.pal`), Game Genie codes
(`/nes/cheats/`), a game's own settings (`/nes/overrides/`), the box art.

## Using it

The welcome screen, then the browser: folders and games on the left, the
chosen game's box art and facts on the right. In a game, **Select + Start**
(or F12, Esc, a pad's Home) opens the menu over the paused game: resume, save
and load states (four a game, each with its picture), reset, settings, quit.

**Settings**: *Picture* (the palette: 10 built in and your own; overscan,
the sprite limit, the background, the CRT look), *Sound* (the output, volume,
tone, softening, the cartridge's sound; each channel on or off), *Controls*
(which input plays as which player, turbo A and B, the button mapping, drawn
on an NES pad), *System* (the CPU, PSRAM and flash clocks, NTSC or Dendy, the
welcome screen). DEL held at power-on brings the picture back to plain DVI,
the sound to the board's output and the clocks to their defaults.

## Building

Needs the Pico SDK 2.2.0 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU
toolchain 14, CMake, Ninja and Python 3.

```
git clone --recursive https://github.com/rh1tech/frank-nes
./build.sh M2          # build-m2/m2_frank-nes.uf2; M2 M1 Z0 DV OP NA NB FZ FN OL AF PB
./build.sh M2 vga      # another output: vga, vgapio, composite, cvbs (tools/release_matrix.sh)
./build.sh M2 -uart    # the console on the UART (the native USB free for a USB host)
./flash.sh M2          # ~BOOT~ over the USB console, picotool; or copy the UF2 in BOOTSEL
./release.sh [A.BB]    # every board's and output's UF2 and the card's zip in release/
```

The release images take the native USB port as the USB host and put the
console on the UART. `FRANK_SDK=<dir>` builds against another frank-sdk
checkout; `-DNES_DEFS="NAME=1"` adds definitions for bench variants.

## How it works

- **Two cores.** Core 0 runs the menus and QuickNES, one frame per vertical
  blank (a Dendy/PAL game five of six); core 1 runs the video output.
- **Memory.** The ROM is read from the card into PSRAM and run in place.
  One 640×480 arena in SRAM holds QuickNES's frame buffers while a game runs
  and the menus' frame while they are shown.
- **The menus** are drawn at 640×480 in 256 colours (anti-aliased Inter
  text, fades), on every output frank-sdk has: HSTX and PIO HDMI (all 256
  colours, DC-balanced), VGA and composite.
- **The CRT look** shows the game at 640×480: each pixel 2×2, the second
  line of each pair a darker copy, the grille tinting the columns.

## Development

The dev build has a console on the native USB (CDC): `~BOOT~` reboots into
BOOTSEL (`./flash.sh`), `~C help~` lists the commands (`load PATH`, `ls`,
`stat`, `vol`, `aout`, `ui card`; frank-sdk's `put`, `get`, `prof`).
`frank` (frank-sdk's `mcp/` tools) wraps it: `frank cmd M2 'stat'`.
`tools/host_render.sh` renders the menus on the desktop (no board needed).

## Credits

The NES
- **Nintendo**: the Nintendo Entertainment System (1983)

The emulation core
- **Shay Green (blargg)**: QuickNES and Blip_Buffer; the
  [libretro team](https://github.com/libretro/QuickNES_Core) for its fork
- **Mitsutaka Okazaki**, xodnizel: emu2413, the VRC7's YM2413 (OPLL)

Libraries and drivers
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board code (clocks,
  PSRAM, the console, recovery, HDMI, VGA and composite, the sound, the
  microSD, USB and PIO-USB, NES pads, PS/2); its own credits (pico-spec's
  drivers by DnCraptor, pico-infones's pad driver by shuichitakano, FatFs by
  ChaN, TinyUSB by Ha Thach and more) are in its README and
  `docs/provenance.md`
- **fhoedemakers**: [pico-infonesPlus](https://github.com/fhoedemakers/pico-infonesPlus), the game metadata
- **Rasmus Andersson**: the [Inter](https://rsms.me/inter/) typeface of the menus

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech):
  murmnes and frank-nes, the menus (after frank-kickstart). Sister emulators:
  [frank-snes](https://github.com/rh1tech/frank-snes),
  [frank-genesis](https://github.com/rh1tech/frank-genesis).

## Licenses

- Our code is **GPL-3.0-or-later** (`LICENSE`).
- `src/core/quicknes/` is QuickNES under the **LGPL-2.1-or-later**;
  `src/core/emu2413/` keeps its own notice.
- `fonts/` is Inter under the SIL Open Font License 1.1 (`fonts/OFL.txt`).
- `frank-sdk` (the submodule) is MIT; its third-party code keeps its own
  licences, listed in its LICENSE.
- NES games are their owners'; none is included.
