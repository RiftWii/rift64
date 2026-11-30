# SPDX-FileCopyrightText: 2026 RiftWii contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Builds the menu's spinning 3D "R" (libgui/LogoModel.h) from the same
outline, rift and colours as Rift64's emblem in tools/make_branding.py.

    py -3.13 tools/make_logo_model.py

Needs shapely 2.1 or newer. The front face is cut into flat pieces that
never overlap (blue body, red curve and leg, the rift's dark edge and its
white line), each also cut at the gradient's stops, so the Wii only blends
colours between vertices where the picture's gradient is a straight line.
The sides are striped through the extrusion's navy, yellow and green, and
the back is dark.
"""
import math
import pathlib
import re

from shapely import constrained_delaunay_triangles
from shapely.geometry import LineString, Polygon, box
from shapely.geometry.polygon import orient
from shapely.ops import unary_union

import make_branding as brand

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "libgui" / "LogoModel.h"

UNITS_PER_GRID = 4.0   # the R is 10 grid units high, 40 model units
DEPTH = 10.0           # model units, front to back
CRACK_DARK = 0.34      # half widths, in grid units
CRACK_WHITE = 0.13

# The emblem's gradients (offset, colour), top to bottom of the letter.
BLUE = [(0, "#9cc0ff"), (0.45, brand.BLUE), (0.55, "#1238b0"), (1, "#0a2378")]
RED = [(0, "#ff8a7a"), (0.45, brand.RED), (0.55, "#c8101c"), (1, "#8e0612")]
# The extrusion's bands from the front: (start, end) as parts of the depth.
SIDES = [(0.0, 0.3, brand.NAVY), (0.3, 0.6, brand.YELLOW), (0.6, 0.9, brand.GREEN),
         (0.9, 1.0, brand.INK)]


def path_points(d):
    """Points of a path made of absolute M, L, H and V commands."""
    points, x, y = [], 0.0, 0.0
    for command, args in re.findall(r"([MLHVZ])([^MLHVZ]*)", d):
        numbers = [float(v) for v in re.findall(r"-?\d*\.?\d+", args)]
        if command in "ML":
            x, y = numbers
        elif command == "H":
            x = numbers[0]
        elif command == "V":
            y = numbers[0]
        else:
            continue
        points.append((x, y))
    return points


def rgb(colour):
    return tuple(int(colour[i:i + 2], 16) for i in (1, 3, 5))


def gradient_at(stops, t):
    for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
        if t <= t1:
            mix = 0 if t1 == t0 else (t - t0) / (t1 - t0)
            a, b = rgb(c0), rgb(c1)
            return tuple(round(a[i] + (b[i] - a[i]) * mix) for i in range(3))
    return rgb(stops[-1][1])


def bands(shape, stops):
    """`shape` cut at the gradient's stops, so colours are linear in each piece."""
    cuts = [t * 10 for t, _ in stops]
    pieces = []
    for top, bottom in zip(cuts, cuts[1:]):
        piece = shape.intersection(box(-5, top, 15, bottom))
        if not piece.is_empty:
            pieces.append(piece)
    return pieces


def polygons(geometry):
    if geometry.is_empty:
        return []
    if geometry.geom_type == "Polygon":
        return [geometry]
    return [g for g in geometry.geoms if g.geom_type == "Polygon"]


def triangles(geometry):
    """Triangles of `geometry`, each counter-clockwise in x and y, so a
    front face (+z) and its back (reversed) point outward."""
    result = []
    for polygon in polygons(geometry):
        for triangle in constrained_delaunay_triangles(polygon).geoms:
            a, b, c = list(triangle.exterior.coords)[:3]
            area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
            result.append([a, b, c] if area > 0 else [a, c, b])
    return result


def main():
    # Outline counter-clockwise and the hole clockwise: the solid is always on
    # the left of an edge, so each side quad below faces outward.
    letter = orient(Polygon(path_points(brand.GLYPHS["R"][1]), [path_points(brand.GLYPHS["R"][2])]), 1.0)
    left = Polygon(path_points(brand.EMBLEM_LEFT))
    right = Polygon(path_points(brand.EMBLEM_RIGHT))
    crack = LineString(path_points(brand.EMBLEM_CRACK))
    dark = crack.buffer(CRACK_DARK, join_style="mitre").intersection(letter)
    white = crack.buffer(CRACK_WHITE, join_style="mitre").intersection(letter)

    # Front pieces: (geometry, gradient stops or a flat colour).
    front = []
    for shape, stops in ((letter.intersection(left).difference(dark), BLUE),
                         (letter.intersection(right).difference(dark), RED)):
        for piece in bands(shape, stops):
            front.append((piece, stops))
    front.append((dark.difference(white), brand.INK))
    front.append((white, "#ffffff"))

    slant = math.tan(math.radians(brand.EMBLEM_SLANT))
    minx, miny, maxx, maxy = letter.bounds
    # Centre of the slanted letter, so it swings around its middle.
    centre_x = (minx + maxx + slant * (miny + maxy)) / 2
    centre_y = (miny + maxy) / 2

    def model(x, y):
        """Grid to model units: centred and slanted, y still growing downward
        as in the menu's view."""
        return ((x + slant * y - centre_x) * UNITS_PER_GRID, (y - centre_y) * UNITS_PER_GRID)

    def colour_for(fill, y):
        return rgb(fill) if isinstance(fill, str) else gradient_at(fill, y / 10)

    face_vertices = []
    for geometry, fill in front:
        for triangle in triangles(geometry):
            for x, y in triangle:
                face_vertices.append((*model(x, y), DEPTH / 2, colour_for(fill, y)))
    back_vertices = []
    for triangle in triangles(letter):
        for x, y in reversed(triangle):
            back_vertices.append((*model(x, y), -DEPTH / 2, rgb(brand.INK)))

    side_vertices = []
    rings = [letter.exterior] + list(letter.interiors)
    for ring in rings:
        points = list(ring.coords)
        for (x0, y0), (x1, y1) in zip(points, points[1:]):
            for start, end, colour in SIDES:
                near = DEPTH / 2 - DEPTH * start
                far = DEPTH / 2 - DEPTH * end
                for (x, y), z in (((x0, y0), far), ((x1, y1), far), ((x1, y1), near), ((x0, y0), near)):
                    side_vertices.append((*model(x, y), z, rgb(colour)))

    def table(name, vertices):
        rows = [f"\t{{{x:8.3f}f, {y:8.3f}f, {z:6.2f}f, 0x{c[0]:02x}, 0x{c[1]:02x}, 0x{c[2]:02x}}},"
                for x, y, z, c in vertices]
        return f"const LogoVertex {name}[] = {{\n" + "\n".join(rows) + "\n};\n"

    width = (maxx - minx + abs(slant) * (maxy - miny)) * UNITS_PER_GRID
    text = (
        "/**\n"
        " * Rift64 - LogoModel.h\n"
        " * Copyright (C) 2026 RiftWii contributors\n"
        " *\n"
        " * The menu's 3D \"R\", made by tools/make_logo_model.py from the emblem in\n"
        " * tools/make_branding.py. Do not edit by hand: change the script and run it.\n"
        " *\n"
        " * This program is free software: you can redistribute it and/or modify\n"
        " * it under the terms of the GNU General Public License as published by\n"
        " * the Free Software Foundation, either version 3 of the License, or (at\n"
        " * your option) any later version.\n"
        "**/\n"
        "// SPDX-License-Identifier: GPL-3.0-or-later\n\n"
        "#ifndef LOGO_MODEL_H\n#define LOGO_MODEL_H\n\n"
        "// Model units, y down as in the menu view, centred; colours are RGB.\n"
        "struct LogoVertex { float x, y, z; unsigned char r, g, b; };\n\n"
        f"const float LOGO_MODEL_WIDTH = {width:.2f}f, LOGO_MODEL_HEIGHT = {10 * UNITS_PER_GRID:.2f}f;\n\n"
        "// Triangles: the back, then the front (blue and red pieces and the rift).\n"
        "// Every face winds counter-clockwise seen from outside; the menu culls\n"
        "// the ones facing away and draws the sides first, the front last.\n"
        + table("LOGO_TRIANGLES", back_vertices + face_vertices)
        + "\n// Quads: the sides, striped from the front to the back.\n"
        + table("LOGO_QUADS", side_vertices)
        + "\n#endif\n")
    OUTPUT.write_text(text, encoding="utf-8", newline="\n")
    print(f"{OUTPUT.name}: {len(face_vertices + back_vertices) // 3} triangles, "
          f"{len(side_vertices) // 4} quads, {width:.1f} wide")


if __name__ == "__main__":
    main()
