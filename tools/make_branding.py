# SPDX-FileCopyrightText: 2026 RiftWii contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws Rift64's logo, icon, profile picture, Homebrew Channel icon and
GitHub preview as SVG, and renders them to PNG with headless Chrome.

    py -3.13 tools/make_branding.py [output folder] [chrome.exe]

The letters are Rift64's own block shapes on a 10-unit grid (no font), in
the bright red, yellow, green and blue of late-90s console art. The output
goes to release/branding/ unless another folder is given; the Homebrew
Channel icon is also written to release/apps/rift64/icon.png then.
"""
import os
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_OUT = ROOT / "release" / "branding"
DEFAULT_CHROME = "C:/Program Files/Google/Chrome/Application/chrome.exe"

RED, YELLOW, GREEN, BLUE = "#e8202a", "#ffc21a", "#14a64a", "#1d4fd8"
NAVY, INK = "#0a1240", "#050a26"

# Each glyph: (advance width, outline, holes). Outline and holes are drawn
# together with the even-odd rule, so a hole is cut out of the face.
GLYPHS = {
    "R": (9.6, "M0,0 H7 L9.2,2.2 V4.7 L7.9,6 L9.6,10 H6.3 L5,6.8 H3 V10 H0 Z",
         "M3,2.4 H5.6 L6.2,3 V3.9 L5.6,4.5 H3 Z"),
    "I": (3, "M0,0 H3 V10 H0 Z", ""),
    "F": (8, "M0,0 H8 V2.6 H3 V3.9 H7 V6.4 H3 V10 H0 Z", ""),
    "T": (9, "M0,0 H9 V2.6 H6 V10 H3 V2.6 H0 Z", ""),
    "6": (9, "M2,0 H8.6 V2.6 H3 V3.7 H7 L9,5.7 V8 L7,10 H2 L0,8 V2 Z",
         "M3,5.8 H5.6 L6.1,6.3 V7.4 L5.6,7.9 H3 Z"),
    "4": (9, "M4.4,0 H7.6 V5.8 H9 V8.2 H7.6 V10 H4.8 V8.2 H0 V5.4 Z",
         "M2.9,5.8 H4.8 V3.1 Z"),
}
GAP = 0.9

# The emblem's rift runs from the top right corner, through the bowl's
# curve, down the gap between the stem and the leg, so the R still reads as
# one letter: blue body (left of the rift), red curve and leg (right of it).
# tools/make_logo_model.py builds the menu's 3D R from the same shapes.
EMBLEM_CRACK = "M10,0.6 L7.4,3.6 L8.3,4.8 L5.5,7.3 L5.8,11"
EMBLEM_LEFT = "M-3,-3 H12.6 L7.4,3.6 L8.3,4.8 L5.5,7.3 L5.8,13 H-3 Z"
EMBLEM_RIGHT = "M12.6,-3 H14 V13 H5.8 L5.5,7.3 L8.3,4.8 L7.4,3.6 Z"
EMBLEM_SLANT = -8  # degrees
# The extrusion: how many copies, and how far back each one sits.
DEPTH = 9
STEP = (0.11, 0.13)
ITALIC = -11  # degrees of slant


def glyph_d(letter):
    _, outline, holes = GLYPHS[letter]
    return (outline + " " + holes).strip()


def word_layout(text):
    """Returns [(x offset, letter)] and the word's width in grid units."""
    placed, x = [], 0.0
    for letter in text:
        placed.append((x, letter))
        x += GLYPHS[letter][0] + GAP
    return placed, x - GAP


def word_size(text):
    """The drawn size of block_word(text) in grid units, slant included."""
    _, width = word_layout(text)
    slant = 10 * abs(ITALIC) / 57.3
    return width + slant + DEPTH * STEP[0] + 1.4, 10 + DEPTH * STEP[1] + 1.4


def block_word(text, fills, uid):
    """An SVG group for `text` in grid units: a solid extrusion down and to
    the right, dark holes, then the face (one gradient per letter) with a
    dark outline and a thin light edge."""
    placed, _ = word_layout(text)
    layers = []
    for i in range(DEPTH, 0, -1):
        shade = INK if i > DEPTH // 2 else NAVY
        for x, letter in placed:
            layers.append(f'<path transform="translate({x + STEP[0] * i:.3f},{STEP[1] * i:.3f})" '
                          f'd="{GLYPHS[letter][1]}" fill="{shade}" stroke="{shade}" stroke-width=".55" '
                          f'stroke-linejoin="round"/>')
    for (x, letter), fill in zip(placed, fills):
        d = glyph_d(letter)
        outline = GLYPHS[letter][1]
        layers.append(f'<path transform="translate({x},0)" d="{outline}" fill="none" stroke="{INK}" '
                      f'stroke-width="1.1" stroke-linejoin="round"/>')
        if GLYPHS[letter][2]:
            layers.append(f'<path transform="translate({x},0)" d="{GLYPHS[letter][2]}" fill="{INK}"/>')
        layers.append(f'<path transform="translate({x},0)" d="{d}" fill="url(#{fill})" fill-rule="evenodd"/>')
        layers.append(f'<g transform="translate({x},0)" clip-path="url(#{uid}-{letter})">'
                      f'<path transform="translate(-.07,-.07)" d="{d}" fill="none" stroke="#ffffff" '
                      f'stroke-opacity=".6" stroke-width=".2" stroke-linejoin="round"/></g>')
    clips = "".join(f'<clipPath id="{uid}-{letter}"><path d="{glyph_d(letter)}" clip-rule="evenodd"/></clipPath>'
                    for letter in sorted(set(text)))
    slant = 10 * abs(ITALIC) / 57.3
    return (f'<defs>{clips}</defs><g transform="translate({slant + 0.7:.2f},0.7) skewX({ITALIC})">'
            + "".join(layers) + "</g>")


def wordmark_height(width):
    """Height in pixels of RIFT64 fitted to `width` pixels."""
    word_w, word_h = word_size("RIFT64")
    return word_h * width / word_w


def wordmark(width, x, y, uid="w"):
    """RIFT64 fitted to `width` pixels with its top left at (x, y)."""
    word_w, word_h = word_size("RIFT64")
    scale = width / word_w
    body = block_word("RIFT64", ["gold", "gold", "gold", "gold", "red", "blue"], uid)
    return f'<g transform="translate({x:.1f},{y:.1f}) scale({scale:.4f})">{body}</g>', word_h * scale


def emblem(size, x, y):
    """The R on its own, split by a glowing rift (blue left, red right),
    with yellow and green in its extrusion, fitted to a `size` pixel box."""
    r = glyph_d("R")
    outline, holes = GLYPHS["R"][1], GLYPHS["R"][2]
    crack, left, right = EMBLEM_CRACK, EMBLEM_LEFT, EMBLEM_RIGHT
    depth = 10
    layers = ['<defs><clipPath id="em-r"><path d="' + r + '" clip-rule="evenodd"/></clipPath>'
              '<clipPath id="em-left"><path d="' + left + '"/></clipPath>'
              '<clipPath id="em-right"><path d="' + right + '"/></clipPath></defs>']
    for i in range(depth, 0, -1):
        if i == depth:
            shade = INK
        elif i > 6:
            shade = GREEN
        elif i > 3:
            shade = YELLOW
        else:
            shade = NAVY
        layers.append(f'<path transform="translate({0.13 * i:.2f},{0.15 * i:.2f})" d="{outline}" '
                      f'fill="{shade}" stroke="{shade}" stroke-width=".5" stroke-linejoin="round"/>')
    layers.append(f'<path d="{outline}" fill="none" stroke="{INK}" stroke-width="1.1" stroke-linejoin="round"/>')
    layers.append(f'<path d="{holes}" fill="{INK}"/>')
    layers.append(f'<g clip-path="url(#em-left)"><path d="{r}" fill="url(#blue)" fill-rule="evenodd"/></g>')
    layers.append(f'<g clip-path="url(#em-right)"><path d="{r}" fill="url(#red)" fill-rule="evenodd"/></g>')
    layers.append(f'<g clip-path="url(#em-r)">'
                  f'<path d="{crack}" fill="none" stroke="#7fd3ff" stroke-width="1.3" opacity=".45"/>'
                  f'<path d="{crack}" fill="none" stroke="{INK}" stroke-width=".7"/>'
                  f'<path d="{crack}" fill="none" stroke="#ffffff" stroke-width=".28"/>'
                  f'<path transform="translate(-.07,-.07)" d="{r}" fill="none" stroke="#fff" '
                  f'stroke-opacity=".55" stroke-width=".2"/></g>')
    # Drawn size: 9.6 wide plus slant and extrusion, 10 tall plus extrusion.
    box = 13.2
    scale = size / box
    return (f'<g transform="translate({x:.1f},{y:.1f}) scale({scale:.4f}) translate(1.9,1.0) skewX({EMBLEM_SLANT})">'
            + "".join(layers) + "</g>")


GRADIENTS = f"""
<linearGradient id="gold" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#fff6b0"/><stop offset=".45" stop-color="{YELLOW}"/>
  <stop offset=".55" stop-color="#ff9d00"/><stop offset="1" stop-color="#ff6a00"/></linearGradient>
<linearGradient id="red" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#ff8a7a"/><stop offset=".45" stop-color="{RED}"/>
  <stop offset=".55" stop-color="#c8101c"/><stop offset="1" stop-color="#8e0612"/></linearGradient>
<linearGradient id="blue" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#9cc0ff"/><stop offset=".45" stop-color="{BLUE}"/>
  <stop offset=".55" stop-color="#1238b0"/><stop offset="1" stop-color="#0a2378"/></linearGradient>
<linearGradient id="night" x1="0" y1="0" x2="0" y2="1">
  <stop offset="0" stop-color="#1a2a8a"/><stop offset=".6" stop-color="{NAVY}"/>
  <stop offset="1" stop-color="#03061c"/></linearGradient>
<radialGradient id="glow" cx=".5" cy=".42" r=".6">
  <stop offset="0" stop-color="#3f7bff" stop-opacity=".55"/>
  <stop offset="1" stop-color="#3f7bff" stop-opacity="0"/></radialGradient>
"""


def backdrop(width, height, radius=0):
    """Night-blue backdrop with a perspective grid floor, like a 90s title screen."""
    horizon = height * 0.62
    lines = []
    for i in range(-14, 15):
        lines.append(f'<line x1="{width / 2 + i * width * 0.02:.1f}" y1="{horizon:.1f}" '
                     f'x2="{width / 2 + i * width * 0.16:.1f}" y2="{height}"/>')
    y, gap = horizon, height * 0.012
    while y < height:
        lines.append(f'<line x1="0" y1="{y:.1f}" x2="{width}" y2="{y:.1f}"/>')
        gap *= 1.35
        y += gap
    return (f'<defs><clipPath id="bd"><rect width="{width}" height="{height}" rx="{radius}"/></clipPath></defs>'
            f'<rect width="{width}" height="{height}" rx="{radius}" fill="url(#night)"/>'
            f'<g clip-path="url(#bd)"><rect width="{width}" height="{height}" fill="url(#glow)"/>'
            f'<g stroke="#4f7dff" stroke-opacity=".35" stroke-width="{max(1.0, width / 640):.1f}">'
            + "".join(lines) + "</g></g>")


def svg(width, height, body):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
            f'viewBox="0 0 {width} {height}"><defs>{GRADIENTS}</defs>{body}</svg>')


def assets():
    """name: (width, height, final size, SVG markup)."""
    out = {}
    word, _ = wordmark(780, 300, (300 - wordmark_height(780)) / 2)
    out["rift64-logo.png"] = (1100, 300, None, svg(1100, 300, emblem(280, 10, 10) + word))
    word, word_h = wordmark(1000, 10, 10)
    out["rift64-wordmark.png"] = (1020, int(word_h + 20), None, svg(1020, int(word_h + 20), word))
    out["rift64-icon.png"] = (512, 512, None, svg(512, 512, emblem(470, 21, 21)))
    out["rift64-profile.png"] = (512, 512, None, svg(512, 512, backdrop(512, 512) + emblem(400, 56, 50)))
    # Homebrew Channel icon: drawn at 4x (512x192) and shrunk to 128x48.
    word, _ = wordmark(330, 166, (192 - wordmark_height(330)) / 2)
    out["icon.png"] = (512, 192, (128, 48), svg(512, 192, backdrop(512, 192, 30) + emblem(170, 6, 11) + word))
    # GitHub link preview.
    word, _ = wordmark(900, 190, 170)
    tag = ('<text x="640" y="500" text-anchor="middle" font-family="Segoe UI, Arial, sans-serif" '
           'font-weight="700" font-size="42" fill="#dfe8ff">Fast Nintendo 64 emulation for the Wii</text>')
    out["rift64-social.png"] = (1280, 640, None, svg(1280, 640, backdrop(1280, 640) + word + tag))
    return out


def render(name, width, height, final, markup, workdir, out, chrome):
    html = workdir / (name + ".html")
    html.write_text('<html><body style="margin:0;background:transparent">' + markup + "</body></html>",
                    encoding="utf-8")
    shot = workdir / (name + ".2x.png")
    subprocess.run([chrome, "--headless=new", "--disable-gpu", "--hide-scrollbars",
                    "--default-background-color=00000000", "--force-device-scale-factor=2",
                    f"--window-size={width},{height}", f"--screenshot={shot}", html.as_uri()],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    image = Image.open(shot).convert("RGBA")
    image = image.resize(final or (width, height), Image.LANCZOS)
    image.save(out / name, optimize=True)


def main():
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_OUT
    chrome = sys.argv[2] if len(sys.argv) > 2 else DEFAULT_CHROME
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        for name, (width, height, final, markup) in assets().items():
            render(name, width, height, final, markup, pathlib.Path(temp), out, chrome)
            print(name, os.path.getsize(out / name))
    if out == DEFAULT_OUT:
        (ROOT / "release" / "apps" / "rift64" / "icon.png").write_bytes((out / "icon.png").read_bytes())


if __name__ == "__main__":
    main()
