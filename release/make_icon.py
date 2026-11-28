# SPDX-FileCopyrightText: 2026 RiftWii contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws Rift64's Homebrew Channel icon (128x48, apps/rift64/icon.png).

    py -3.13 release/make_icon.py <menu font .ttf> release/apps/rift64/icon.png

The font is RiftWii's menu font (apps/riftwii/font.ttf from a RiftWii zip,
SIL Open Font License), so the picture carries no font of unclear license.
"""
import sys

from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT = 128, 48
BACKGROUND_TOP = (24, 36, 72)
BACKGROUND_BOTTOM = (10, 16, 36)
WORD_COLOR = (245, 248, 255)
NUMBER_COLOR = (74, 140, 240)


def main(font_path, out_path):
    scale = 4  # drawn large, then shrunk for smooth edges
    big = Image.new("RGBA", (WIDTH * scale, HEIGHT * scale))
    draw = ImageDraw.Draw(big)
    for row in range(HEIGHT * scale):
        mix = row / (HEIGHT * scale - 1)
        color = tuple(round(a + (b - a) * mix) for a, b in zip(BACKGROUND_TOP, BACKGROUND_BOTTOM))
        draw.line([(0, row), (WIDTH * scale, row)], fill=color + (255,))
    mask = Image.new("L", big.size, 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, big.width - 1, big.height - 1], radius=10 * scale, fill=255)
    big.putalpha(mask)

    font = ImageFont.truetype(font_path, 26 * scale)
    word, number = "Rift", "64"
    word_width = draw.textlength(word, font=font)
    total = word_width + draw.textlength(number, font=font)
    left = (big.width - total) / 2
    top = big.height / 2
    draw.text((left, top), word, font=font, fill=WORD_COLOR, anchor="lm")
    draw.text((left + word_width, top), number, font=font, fill=NUMBER_COLOR, anchor="lm")

    big.resize((WIDTH, HEIGHT), Image.LANCZOS).save(out_path)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
