# The SD card

Copy what is in this folder to the root of a FAT32 or exFAT card. A release's
`sdcard_A_BB.zip` has it all, `nes/metadata.bin` included (not kept in git:
`release.sh` makes it). Put your games
(`.nes` files) in `/nes` or any folder under it.

```
nes/
  metadata.bin      box art and descriptions of 2719 games, by ROM CRC32
  palettes/         custom.pal: your own palette (Settings > Picture > Palette > Custom)
  cheats/           Game Genie codes, one file a game
  overrides/        settings for one game only
```

frank-nes makes the rest itself, hidden: `/nes/.settings`, `/nes/.crc` (the CRCs
of the ROMs it has seen) and `/nes/.save` (save states). The browser does not
list `metadata`, `palettes`, `cheats` or `overrides` among the games.

## metadata.bin

One file in place of murmnes's `metadata/` folders. `tools/mkmeta.py` makes it
from a ScreenScraper download in that layout:

```
tools/mkmeta.py METADATA_DIR nes/metadata.bin
```

A game is found by the CRC32 of its ROM after the 16-byte iNES header. A game
the file does not know shows its file name and a cartridge drawing.

## palettes/custom.pal

64 colours, 3 bytes each (R, G, B): 192 bytes, as FCEUX, Mesen and Nestopia
save them. Longer files (512 colours with the emphasis variants) are read for
their first 64.

## cheats/GAME.txt

`GAME` is the ROM's file name without `.nes`. One Game Genie code a line (6 or
8 letters); a line starting with `#` is a comment. The codes go in when the game
is loaded and stay through a reset.

```
# Contra (USA).txt
IPVGZGZE
SLAIUZ
```

## overrides/GAME.ini

Lines of the settings file (`/nes/.settings`) that apply to this game only.
While a game has overrides, changes made in its settings are not saved, and the
usual settings are back once it is left.

```
# Castlevania (USA).ini
palette = PVM monitor
mode = dendy
sprite_limit = off
```

Keys: `palette`, `overscan` (0, 8, 16), `sprite_limit`, `crt` (Off, Scanlines,
Scanlines + grille), `crt_strength` (0..10), `bg_disabled`, `audio_eq`,
`lowpass` (0..10), `chan_mute` (hex, bit 0 pulse 1 .. bit 4 DMC),
`expansion_muted`, `mode` (nes, dendy), `turbo_a` and `turbo_b` (0, 10, 15,
30), and the controls (`player_*`, `map_*`) as `/nes/.settings` writes them.
