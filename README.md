# Rift64

Rift64 plays Nintendo 64 games on the Wii (and a Wii U in Wii mode). It is
the N64 emulator that [RiftWii](https://github.com/KakarottoCake/Riftwii)
lists your N64 games with and starts them in, and it also runs on its own
from the Homebrew Channel.

It is built on [not64](https://github.com/extremscorner/not64) by Extrems,
which comes from Wii64 / Cube64 (tehpola, sepp256, emu_kidid and the Wii64
team) and Mupen64.

## What Rift64 adds

- Speed: 3D lighting is worked out only for the points a triangle really
  uses, hidden triangles are dropped early (as the N64 does), vertices and
  colours use the Wii CPU's paired maths, and the recompiler skips idle
  loops and runs more instructions directly instead of falling back to the
  slow path.
- Newer N64 graphics code (F3DZEX, F3DEX3) used by Ocarina of Time,
  Majora's Mask and many modern ROM hacks.
- Large ROMs stream from the SD card or USB drive, so big hacks fit.
- Per-game timing and save-type settings, built in.
- A restyled menu, controller mapping from a drop-down, and a Return to
  RiftWii button. Games RiftWii starts go straight back to RiftWii when
  you quit.

## Installing

1. Download `Rift64-Wii-Latest.zip` from the
   [releases](https://github.com/RiftWii/not64/releases) (or install Rift64
   from the Rift Store in RiftWii).
2. Extract it to the root of your SD card.
3. Put your games (`.z64`, `.n64`, `.v64`) in `sd:/rift64/roms` (or
   `usb:/rift64/roms`). Saves go in `sd:/rift64/saves`.

`Rift64-Wii-Profile.zip` is a test build that writes a speed report to
`rift64/profile.txt`; you only need it if you are helping test speed.

## Building

You need devkitPro's devkitPPC and libogc2 with its libfat.

```sh
make -f Makefile.rift64 -j8                    # rift64.dol
make -f Makefile.rift64 clean
make -f Makefile.rift64 -j8 RIFT64_PROFILE=1   # the speed-report build
```

The Makefile does not track header changes; run `make -f Makefile.rift64
clean` after editing a header.

## License

Rift64 as a whole is free software under the GNU General Public License,
version 3 or later (see [LICENSE](LICENSE)). Most of the code comes from
Wii64 and Mupen64 under "GPL version 2 or (at your option) any later
version" ([LICENCE.TXT](LICENCE.TXT) has that text); a few Rift64 files are
GPL-3.0-or-later only, so the combined program is GPL-3.0-or-later. Each
file's header says which applies.

The old Wii64 readme is kept in [README](README). Wii64/Cube64 and their
logos are trademarks of Team Wii64; Rift64 does not use them.

Rift64 includes no games and no Nintendo files.
