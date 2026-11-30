<h1 align="center"><img src="release/branding/rift64-logo.png" width="560" alt="Rift64"></h1>

A fast Nintendo 64 emulator for the Wii and the Wii U's Wii mode. It's the
emulator [RiftWii](https://github.com/KakarottoCake/Riftwii) starts your N64
games in, and it also runs on its own from the Homebrew Channel.

<p align="center"><img src="docs/screenshots/main.png" width="640" alt="Rift64's main menu with a game loaded"></p>

## Get started

1. Download **Rift64-Wii-Latest.zip** from the
   [latest release](https://github.com/RiftWii/rift64/releases/latest), or
   install Rift64 from the Rift Store in RiftWii.
2. Extract it to the root of your SD card.
3. Put your games (`.z64`, `.n64` or `.v64`) in `rift64/roms` on the SD
   card or USB drive.

## Play a game

1. Choose **Load ROM**, then **Load from SD** (or **Load from FAT** for a
   USB drive), and pick your game.
2. Choose **Play Game**.
3. To get back to the menu, press the menu combo:

   | Controller | Menu combo |
   | --- | --- |
   | GameCube controller | X + Y |
   | Classic Controller | Home, or Home or 1 + 2 on its Wii Remote |
   | Wii Remote and Nunchuk | 1 + 2 |

USB GameCube adapters work on Wii and Wii U, including the Wii U's front ports. Their pads act as GameCube controllers (X + Y for the menu).

Your game saves itself when you go back to the menu. **Current ROM** has
save states, a restart button and this game's own settings.

From RiftWii, just pick an N64 game: it opens in Rift64 and goes back to
RiftWii when you quit. **Return to RiftWii** on the main menu does the same.

<p align="center">
  <img src="docs/screenshots/games.png" width="400" alt="Choosing a game">
  <img src="docs/screenshots/current-rom.png" width="400" alt="The Current ROM screen">
</p>

## Change your buttons

Go to **Settings > Input > Configure Buttons**. Press any N64 button on the
screen and pick what it should be from the list. **Next Pad** switches
controllers. Press **Save** to keep the layout in a slot, then **Save
Configuration** on the Input tab so it's still there next time.

<p align="center">
  <img src="docs/screenshots/buttons.png" width="400" alt="The button mapping screen">
  <img src="docs/screenshots/buttons-dropdown.png" width="400" alt="Picking a button from the list">
</p>

## Settings worth knowing

- **General > CPU Emulator:** keep it on **Recompiler** (fast). Use
  **Interpreter** only if a game won't start.
- **General > Save Settings:** keeps your settings for next time.
- **Saves:** turn automatic saving off, or copy and delete saves.

<p align="center"><img src="docs/screenshots/settings.png" width="400" alt="The Settings screen"></p>

## Help us test speed

**Rift64-Wii-Profile.zip** (on the same release) is a test build that writes
a speed report to `rift64/profile.txt`. Play for 15 seconds or more, go back
to the menu, and send us the file with the game's name.

## Build it yourself

You need devkitPro's devkitPPC and libogc2 with its libfat.

```sh
make -f Makefile.rift64 -j8                    # rift64.dol
make -f Makefile.rift64 clean                  # after you change a header
make -f Makefile.rift64 -j8 RIFT64_PROFILE=1   # the speed-test build
```

## License and credits

Rift64 is free software under the GNU GPL, version 3 or later
([LICENSE](LICENSE)). It's built on [not64](https://github.com/extremscorner/not64)
by Extrems, which comes from Wii64 / Cube64 (tehpola, sepp256, emu_kidid and
the Wii64 team) and Mupen64. Most of their code is "GPL version 2 or any
later version" ([LICENCE.TXT](LICENCE.TXT)); each file's header says which
applies. The old Wii64 readme is in [README](README).

The GameCube adapter driver comes from RiftWii and is based on [wup-028-bslug](https://github.com/Chadderz121/wup-028-bslug) by Alex Chadwick (MIT).

Rift64's logo, icons and menu "R" are its own, drawn by
`tools/make_branding.py` and `tools/make_logo_model.py`; they're in
[release/branding](release/branding). Rift64 includes no games and no
Nintendo files.
