#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Mark each cursor's hot spot in its SVG, for NewGUI's BCursor::FromSvg().

Reads hotspots.json (written by build_cursors.py) and puts into every SVG of
cursor-22px/ and svg/ that has a hot spot a circle of radius 0, which draws
nothing:

    <circle id="ngui.hotspot" cx="3" cy="3" r="0"/>

cx and cy are in the SVG's user units, at the center of the hot spot pixel:
hotspots.json gives the pixel at 22 x 22 (its top left corner).

- cursor-22px/ (for NewGUI): the view box tells how many units a pixel has
  (44 units on 22 pixels: 2).
- svg/ (the 64-unit originals, source material): Haiku's app_server draws
  them at 32 pixels and keeps the top left 22 x 22, so a pixel is 64 / 32 = 2
  units there too, whatever size the file itself names. Both variants get the
  same cx and cy.

An existing circle with that id is replaced, so the script can run again. A
cursor without a hot spot (VerticalText, no cursor of Haiku's app_server)
gets none; NewGUI then takes the top left pixel.

Usage: set_hotspots.py [<cursor directory>]
       (default: the directory above this script)
"""

import json
import os
import re
import sys

HOTSPOT_ID = "ngui.hotspot"
# Units per pixel of the originals in svg/ as Haiku shows them: 64 units on
# 32 pixels (CursorManager::_RenderVectorCursor).
HAIKU_UNITS_PER_PIXEL = 64 / 32
CIRCLE = re.compile(r'\n?<circle id="' + re.escape(HOTSPOT_ID) + r'"[^>]*/>')


def number(text):
    """A number as SVG writes it, without a needless fraction."""
    value = float(text) if isinstance(text, str) else text
    return str(int(value)) if value == int(value) else repr(value)


def units_per_pixel(svg):
    """User units per pixel: view box width over width."""
    root = re.search(r"<svg\b[^>]*>", svg)
    if root is None:
        raise ValueError("no <svg> element")
    tag = root.group(0)
    view_box = re.search(r'viewBox="([^"]*)"', tag)
    width = re.search(r'\swidth="([0-9.]+)(px)?"', tag)
    if view_box is None or width is None:
        raise ValueError("no viewBox or width on <svg>")
    box = [float(v) for v in view_box.group(1).replace(",", " ").split()]
    if len(box) != 4 or float(width.group(1)) <= 0:
        raise ValueError("bad viewBox or width")
    return box[2] / float(width.group(1))


def with_hotspot(svg, pixel, scale=None):
    """svg without an old hot spot circle, and with the one of pixel (or none);
    scale is the units per pixel, by default from the SVG's view box and width."""
    svg = CIRCLE.sub("", svg)
    if pixel is None:
        return svg
    if scale is None:
        scale = units_per_pixel(svg)
    cx = (pixel[0] + 0.5) * scale
    cy = (pixel[1] + 0.5) * scale
    circle = f'<circle id="{HOTSPOT_ID}" cx="{number(cx)}" cy="{number(cy)}" r="0"/>'
    end = svg.rfind("</svg>")
    if end < 0:
        raise ValueError("no </svg>")
    return svg[:end] + circle + "\n" + svg[end:]


def main():
    directory = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), os.pardir)
    with open(os.path.join(directory, "hotspots.json"), encoding="utf-8") as file:
        hotspots = json.load(file)
    variants = [("cursor-22px", None), ("svg", HAIKU_UNITS_PER_PIXEL)]
    for name in sorted(hotspots):
        pixel = hotspots[name]["hotspot_px_at_22"]
        for folder, scale in variants:
            path = os.path.join(directory, folder, name + ".svg")
            with open(path, encoding="utf-8") as file:
                svg = file.read()
            result = with_hotspot(svg, pixel, scale)
            if result != svg:
                with open(path, "w", encoding="utf-8", newline="\n") as file:
                    file.write(result)
        print(f"{name}: " + (f"hot spot pixel {pixel[0]}, {pixel[1]}" if pixel
            else "no hot spot"))


if __name__ == "__main__":
    main()
