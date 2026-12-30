# SPDX-FileCopyrightText: 2026 RiftWii contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build the two Rift64 downloads from clean Wii builds."""
import argparse
import hashlib
from pathlib import Path
import re
import xml.etree.ElementTree as ET
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
APP = ROOT / "release/apps/rift64"
README = """Rift64 {version} for Wii

Extract this ZIP to the root of your SD card. Keep your existing rift64
folder when updating. Start Rift64 from the Homebrew Channel or RiftWii.
Put games (.z64, .n64 or .v64) in rift64/roms on SD or USB. Your progress
goes in rift64/saves. No games are included.

Choose Load ROM, select a game and choose Play Game. Pause with X + Y
on a GameCube controller, Home on a Classic Controller or 1 + 2 on a
Wii Remote. Change buttons under Settings > Input > Configure Buttons.
Save the layout to a slot. Choose it under Input > Startup Slot and use
General > Save Settings to load that slot next time.

Under Settings > Audio, turn Match Game Pitch off for steadier pitch.
Slow games may still have gaps in the sound.

To share diagnostics, open Settings > General > Send a Problem Report.
Read the prompt before you send. Anyone with the link can read the report.
Scan the QR code or share the link with the person helping you. If you
are offline, look for rift64/report.txt after a send attempt. Never share
your settings or seed.bin.
{profile}
Rift64 requests hardware access to return to apps/riftwii/boot.dol on
your SD card or USB drive. It builds on not64 by Extrems, Wii64 / Cube64
by the Wii64 team and Mupen64. HTTPS uses BearSSL by Thomas Pornin.
See Rift64-LICENSE.txt for the GNU GPL version 3 and the BearSSL license.
Rift64 source and credits (GPL version 3 or later)
https://github.com/RiftWii/rift64/tree/rift64-{version}
"""
PROFILE = """
Speed test build

Choose Recompiler and play for at least 15 seconds. Return to the menu.
Send a problem report or share rift64/profile.txt with the name of the
game and where you tested it. The next play session replaces the file.
Use Rift64-Wii-Latest.zip to switch back to the normal build.
"""


def check_build(path, profile, version):
    data = path.read_bytes()
    if (b"Rift64 performance sample" in data) != profile:
        raise ValueError(f"Unexpected profiling mode in {path}")
    for marker in (f"Rift64/{version}", "Rift64 Problem Report", "dpaste.com",
                   "api.mclo.gs", "paste.c-net.org"):
        if marker.encode() not in data:
            raise ValueError(f"{path} is missing {marker}")
    for test in (b"localhost", b"Rift64 fixture", b"Rift64Test", b"LocalReport64"):
        if test in data:
            raise ValueError(f"Test build supplied as {path}")
    return data


def package(target, program, profile, version):
    # Keep the same paths and empty directories the Rift Store installs.
    files = {"apps/rift64/boot.dol": program}
    for name in ("icon.png", "meta.xml", "riftwii-emulator.ini"):
        files[f"apps/rift64/{name}"] = (APP / name).read_bytes()
    files["rift64/roms/"] = b""
    files["rift64/saves/"] = b""
    files["Rift64-README.txt"] = README.format(
        version=version, profile=PROFILE if profile else "").encode()
    files["Rift64-LICENSE.txt"] = (
        (ROOT / "LICENSE").read_bytes() + b"\n\nBearSSL 0.6\n\n" +
        (ROOT / "vendor-bearssl/LICENSE.txt").read_bytes()
    )
    # Fixed ZIP metadata makes the same pair of inputs reproducible.
    with ZipFile(target, "w") as archive:
        for path, contents in files.items():
            info = ZipInfo(path)
            info.create_system = 3
            if info.is_dir():
                info.external_attr = (0o40755 << 16) | 0x10
            else:
                info.external_attr = 0o100644 << 16
                info.compress_type = ZIP_DEFLATED
            archive.writestr(info, contents, compresslevel=9)
    with ZipFile(target) as archive:
        if archive.namelist() != list(files) or archive.testzip() is not None:
            raise ValueError(f"Could not verify {target}")
        for path, contents in files.items():
            if archive.read(path) != contents:
                raise ValueError(f"Contents differ for {path}")
    print(hashlib.sha256(target.read_bytes()).hexdigest(), target.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path)
    parser.add_argument("profile", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()

    version = ET.parse(APP / "meta.xml").findtext("version")
    header = (ROOT / "main/rift64_version.h").read_text(encoding="utf-8")
    if not version or not re.search(
        rf'^#define RIFT64_VERSION "{re.escape(version)}"$', header, re.MULTILINE
    ):
        raise ValueError("Version mismatch between meta.xml and rift64_version.h")
    player = check_build(args.player, False, version)
    profile = check_build(args.profile, True, version)
    args.out.mkdir(parents=True, exist_ok=True)
    package(args.out / "Rift64-Wii-Latest.zip", player, False, version)
    package(args.out / "Rift64-Wii-Profile.zip", profile, True, version)


if __name__ == "__main__":
    main()
