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

1. Choose **Load ROM**, then **Load from SD** (or **Load from USB** for a
   USB drive), and pick your game.
2. Choose **Play Game**.
3. To get back to the menu, press the menu combo:

   | Controller | Menu combo |
   | --- | --- |
   | GameCube controller | X + Y |
   | Classic Controller | Home, or Home or 1 + 2 on its Wii Remote |
   | Wii Remote and Nunchuk | 1 + 2 |

USB GameCube adapters work on Wii and Wii U, including the Wii U's front ports. Their pads act as GameCube controllers (X + Y for the menu).

Use the game's own save feature first. Returning to the menu writes that
progress to the selected device if automatic saving is on. You can also
choose **Current ROM > Save Game**. If a save fails when switching games,
your game stays open. Check the device and try saving again.

From RiftWii, just pick an N64 game: it opens in Rift64 and goes back to
RiftWii when you quit. **Return to RiftWii** on the main menu does the same.

<p align="center">
  <img src="docs/screenshots/games.png" width="400" alt="Choosing a game">
  <img src="docs/screenshots/current-rom.png" width="400" alt="The Current ROM screen">
</p>

## Saves and save states

**Current ROM > Load Save File** reads the game's save and controller paks.
Save pending progress first. A missing or incomplete file alone won't reset
your game. If a write was interrupted and the main file is missing, Rift64
looks for its `.bak` copy. Leave space for a second copy while saving.

For a snapshot, choose **Current ROM**, press **Slot** to cycle through
slots 0 to 9 and check the date from the Wii clock. Choose **Save State**
or **Load State**, then resume play to finish. Changing the slot after
choosing the action leaves that action on the original slot. Check the
menu again for a write error before turning off the console.

Verified cartridges keep the old filenames in `rift64/saves`. Other games
get the two header CRCs added to the name. The first load can copy an older
shared save or slot. A state from another version of a game can crash it.
Use the game's own save to move progress between versions. Mods with the
same title, region and unchanged CRCs can still share files.

## Cheats

Open **Current ROM > Cheats** to see the filename for a game without codes.
Create that text file in `rift64/cheats` on the SD card or USB drive used
for game settings. Use codes for the exact version of your game. For example,
`635A2BFF-8B022326.txt` for the US release of Super Mario 64 can contain

```text
[Many lives]
8033B21D 0064
```

Reopen the game. Press A on a name to switch it on or off and B to return.
Choices are saved beside the list. Editing the list resets them. Codes
start a few seconds after boot. Turning one off stops further writes.
Restart to clear changes to memory. Back up saves before using cheats.

Use plain ASCII, one bracketed name per group (up to 24 characters), then
one eight-digit address and four-digit value per line with one space between.
Blank lines and lines starting with `#` are fine. The whole file must fit
in 8 KiB with up to 10 groups and 256 operations after expanding repeats.
A bad line disables the list. Use 80/81 or A0/A1 for byte or halfword writes,
D0/D1 for equal or D2/D3 for unequal followed by one write, or 50 followed
by one write to repeat it. Halfwords need even addresses. Button codes
(88/89) aren't supported. No code files are included.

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
- **General > Game Timing** controls how quickly the N64 clock advances per
  instruction. Leave **Current ROM > Game timing** on **Automatic** to use
  the game's recommended setting.
- **General > Save Settings** keeps your settings for next time.
- **Video > Smooth Textures** turns on the 2xSaI filter. **Screen as Texture**
  lets games reuse a rendered picture in another scene.
- **Audio > Speed Limit** can follow the video clock or wait only when a
  frame was drawn.
- **Saves** lets you turn automatic loading and saving on or off and choose
  the default save type. **Copy Saves** and **Delete Saves** are unavailable.
  To back up your progress, quit Rift64 and copy the `rift64/saves` folder.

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
