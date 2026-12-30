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

1. Choose **Load ROM**, then **SD Card** or **USB Drive**, and pick your game.
2. Choose **Play Game**. After you pause, choose **Resume Game** to continue.
3. To get back to the menu, press the menu combo:

   | Controller | Menu combo |
   | --- | --- |
   | GameCube controller | X + Y |
   | Classic Controller | Home on the controller, or Home or 1 + 2 on its Wii Remote |
   | Wii Remote and Nunchuk | 1 + 2 |

USB GameCube adapters work on Wii and Wii U, including the Wii U's front ports. Their pads act as GameCube controllers (X + Y for the menu).

Use the game's own save feature first. Returning to the menu writes that
progress to the selected device if automatic saving is on. You can also
choose **Current ROM > Save Game**. When switching games with unsaved
progress, you can save first. If you decline or the save fails, choose
**Cancel** at the second question to keep playing. **OK** opens the other
game and loses progress since your last save.

Pick an N64 game in RiftWii to open it in Rift64. Quitting returns you to
RiftWii. **Return to RiftWii** on the main menu does the same.

<p align="center">
  <img src="docs/screenshots/games.png" width="400" alt="Choosing a game">
  <img src="docs/screenshots/current-rom.png" width="400" alt="The Current ROM screen">
</p>

## Saves and save states

When a game opens, Rift64 loads each readable save separately. If a
Controller Pak save is damaged, the game can still use its own save.
**Current ROM > Load Save File** loads the set together. A read error
leaves your current progress alone. Save pending progress first.

On SD or USB, the first write over a damaged file keeps the original
beside it as `.old`, then `.old1` and so on if needed. A missing main file
can load from its `.bak` after an interrupted write. Leave space for a
second copy. For games with a 4 Kbit EEPROM, you can import a 512-byte
`.eep` file. The next save uses the usual 2,048 bytes.

For a snapshot, open **Current ROM > Save States**. Pick a slot from
0 to 9 and check the date from the Wii clock. Choose **Save State**
or **Load State**, then resume play to finish. Changing the slot after
choosing the action leaves that action on the original slot. Check the
menu again for a write error before turning off the console.

Verified cartridges keep the old filenames in `rift64/saves`. Other games
get the two header CRCs added to the name. The first load can copy an older
shared save or slot. A state from another version of a game can crash it.
Use the game's own save to move progress between versions. Mods with the
same title, region and unchanged CRCs can still share files.

## Cheats

Open **Current ROM > Cheats** to see both filenames if no list is found.
Put one text file in `rift64/cheats` on the device used for game settings.
For US Super Mario 64, use `635A2BFF-8B022326.txt` or `SUPER MARIO 64(U).txt`.
Rift64 tries the CRC name first. Match codes to your exact game version.

```text
[Many lives]
8033B21D 0064
```

Reopen the game. Press A on a name to switch it on or off and B to return.
Use **Next page** and **Previous page** for longer lists. Choices are
saved beside the list by full name and codes. Adding or reordering entries
keeps existing choices. Codes start a few seconds after boot. Turning one
off stops further writes. Restart to clear changes to memory. Back up
saves before using cheats.

Use a bracketed name, then one eight-digit address and four-digit value
per line separated by spaces or tabs. Long names appear shortened and
non-ASCII characters appear as `?`. Blank lines and comments starting
with `#`, `;` or `//` are fine. Keep the file within 64 KiB, 128 cheats
and 2,048 operations after expanding repeats. The menu counts skipped
cheats, including duplicates and groups with a bad or unsupported line.

Use 80/81 or A0/A1 for byte or halfword writes,
D0/D1 for equal or D2/D3 for unequal followed by one write, or 50 followed
by one write to repeat it. Halfwords need even addresses. Button codes
(88/89) aren't supported. No code files are included.

## Change your buttons

Open **Settings > Input > Configure Buttons**. The D-pad and C buttons
each have their own column. Press Down from **D-Down** to reach **D-Right**.
Press A to choose a new control or B to leave the current one alone.
**Next Pad** switches players. **Defaults** restores the current player's
buttons without changing the saved slots.

1. Pick a slot and choose **Save** to write the layout to SD or USB.
2. To use it every time, pick the same slot under **Input > Startup Slot**.
3. Choose **General > Save Settings** and select the device you start from.

**Assign Controllers** lets you choose who plays on each port. Choose a
Memory Pak or Rumble Pak for each player under **Controller Paks**.
**Save All Layouts** copies all controller slots to the device you choose.

<p align="center">
  <img src="docs/screenshots/buttons.png" width="400" alt="The button mapping screen">
  <img src="docs/screenshots/buttons-dropdown.png" width="400" alt="Picking a button from the list">
</p>

## Settings worth knowing

Press Left or Right on the tabs to change pages. Press Down to browse a
page and A to see the available choices.

- Leave **General > CPU Emulator** on **Recompiler** for speed. Try
  **Interpreter** if a game won't start.
- **General > Game Timing** controls how quickly the N64 clock advances per
  instruction. Leave **Current ROM > Game timing** on **Automatic** to use
  the game's recommended setting.
- **General > Save Settings** keeps your settings for next time.
- **Video > Smooth Textures** turns on the 2xSaI filter. **Screen as Texture**
  lets games reuse a rendered picture in another scene.
- **Audio > Speed Limit** can follow the video clock or wait only when a
  frame was drawn.
- Turn **Audio > Match Game Pitch** off to keep the pitch steady when
  emulation speed changes. If the game runs slowly, sound can still cut out.
- **Saves** lets you turn automatic loading and saving on or off and choose
  the default save type.
  To back up your progress, quit Rift64 and copy the `rift64/saves` folder.

<p align="center"><img src="docs/screenshots/settings.png" width="400" alt="The Settings screen"></p>

## Send a problem report

After a problem, return to the menu and choose **Settings > General >
Send a Problem Report**. Pressing Up from the General tab takes you there.
Read the prompt and choose **Send** to upload. **Cancel** is selected first.
You can also report a problem after restarting Rift64.

Rift64 keeps a short record of recent events in `rift64/session.bin`.
The report includes the current and previous sessions, game title and IDs,
console details, settings, controls and any speed sample. It leaves out
game files, saves, file paths and network settings.

Rift64 tries dpaste.com first, then mclo.gs or paste.c-net.org if needed.
**Anyone with the link can read the report.** Scan the QR code or copy
the link and share it with the person helping you. Sending a report also
tries to save `rift64/report.txt` on your device. If you are offline, you
can share that file instead. Keep `seed.bin` private.

<p align="center"><img src="docs/screenshots/problem-report.png" width="540" alt="The confirmation before a Rift64 Problem Report is sent"></p>

## Help us test speed

**Rift64-Wii-Profile.zip** (on the same release) is a test build that writes
a speed report to `rift64/profile.txt`. Play for 15 seconds or more, go back
to the menu, and send a problem report or share that file with the game's
name. The next play session replaces the speed sample.

## Build it yourself

You need devkitPro's devkitPPC and libogc2 with its libfat.

```sh
make -f Makefile.rift64 -j8                    # rift64.dol
make -f Makefile.rift64 -j8 RIFT64_PROFILE=1   # the speed-test build
```

To prepare both downloads, keep a copy of each build's `rift64.dol` and
run `python tools/package_release.py player.dol profile.dol --out dist`.
The script checks the builds and packages only the files needed by players.

## License and credits

Rift64 is free software under the GNU GPL, version 3 or later
([LICENSE](LICENSE)). It's built on [not64](https://github.com/extremscorner/not64)
by Extrems, which comes from Wii64 / Cube64 (tehpola, sepp256, emu_kidid and
the Wii64 team) and Mupen64. Most of their code is "GPL version 2 or any
later version" ([LICENCE.TXT](LICENCE.TXT)); each file's header says which
applies. The old Wii64 readme is in [README](README).

The GameCube adapter driver comes from RiftWii and is based on [wup-028-bslug](https://github.com/Chadderz121/wup-028-bslug) by Alex Chadwick (MIT).

Problem reports use RiftWii's QR code generator and certificate list, and
BearSSL for HTTPS. See [credits](CREDITS.md) and [third-party notices](NOTICE.md).

Rift64's logo, icons and menu "R" are its own, drawn by
`tools/make_branding.py` and `tools/make_logo_model.py`; they're in
[release/branding](release/branding). Rift64 includes no games and no
Nintendo files.
