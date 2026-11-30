#!/usr/bin/env python3
"""Build the menu's transparent GX RGB5A3 controller texture with Pillow."""

import argparse
import hashlib
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw


# Nintendo-64-Controller-Gray-Flat.jpg, released into the public domain.
# https://commons.wikimedia.org/wiki/File:Nintendo-64-Controller-Gray-Flat.jpg
SOURCE_SHA1 = "4407addcb9b1fc068e14e1ab9fb916901966bd30"
TEXTURE_SIZE = (192, 188)


def cut_out_controller(source):
    # Work above the final texture resolution so the resampler softens the edge.
    image = Image.open(source).convert("RGB").resize((1120, 1103), Image.Resampling.LANCZOS)
    red, green, blue = image.split()
    darkest_channel = ImageChops.darker(red, ImageChops.darker(green, blue))
    mask = darkest_channel.point(lambda value: 0 if value >= 239 else 255)

    # Remove the cable above the shell and retain the connected controller shape.
    ImageDraw.Draw(mask).polygon([(0, 0), (1120, 0), (1120, 46), (0, 46)], fill=0)
    ImageDraw.floodfill(mask, (560, 385), 128)
    mask = mask.point(lambda value: 255 if value == 128 else 0)
    image.putalpha(mask)

    # Leave a transparent border for GX's linear filtering.
    image = image.crop((14, 40, 1106, 1092))
    image.thumbnail((188, 184), Image.Resampling.LANCZOS)
    texture = Image.new("RGBA", TEXTURE_SIZE)
    x = (texture.width - image.width) // 2
    y = (texture.height - image.height) // 2
    texture.paste(image, (x, y))
    return texture


def encode_rgb5a3(image):
    """Pack big-endian RGB5A3 in GX's 4 by 4 tile order."""
    pixels = image.load()
    texture = bytearray()
    for tile_y in range(0, image.height, 4):
        for tile_x in range(0, image.width, 4):
            for y in range(tile_y, tile_y + 4):
                for x in range(tile_x, tile_x + 4):
                    red, green, blue, alpha = pixels[x, y]
                    if alpha >= 240:
                        value = 0x8000 | (red >> 3) << 10 | (green >> 3) << 5 | blue >> 3
                    else:
                        value = (alpha >> 5) << 12 | (red >> 4) << 8 | (green >> 4) << 4 | blue >> 4
                    texture.extend(value.to_bytes(2, "big"))
    return texture


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="Original Commons JPEG")
    parser.add_argument(
        "output", type=Path, nargs="?", default=Path("menu/resources/cntrlN64Photo.tx")
    )
    args = parser.parse_args()

    if hashlib.sha1(args.source.read_bytes()).hexdigest() != SOURCE_SHA1:
        parser.error("source must be the original Nintendo-64-Controller-Gray-Flat.jpg")
    args.output.write_bytes(encode_rgb5a3(cut_out_controller(args.source)))


if __name__ == "__main__":
    main()
