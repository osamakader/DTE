#!/usr/bin/env python3
"""Generates the application icon (SVG plus PNG renderings) from one
geometry, so the scalable and bitmap icons always match.

Usage: tools/make_icon.py [output-dir]   (default: resources/icons)
Needs Pillow for the PNGs (pip install pillow).
"""

import os
import sys

NAME = "device-tree-explorer"
CANVAS = 256
BACKGROUND = "#1f4e79"
EDGE = "#ffffff"
EDGE_WIDTH = 12
CORNER_RADIUS = 48
NODE_RADIUS = 21
PNG_SIZES = [16, 24, 32, 48, 64, 128, 256]

# (x, y, colour) of each node, and edges as (parent, child) indices
NODES = [
    (128, 62, "#ffb000"),   # root
    (64, 134, "#ffffff"),
    (128, 134, "#ffffff"),
    (192, 134, "#ffffff"),
    (64, 202, "#7fd3ff"),
    (164, 202, "#7fd3ff"),
    (218, 202, "#7fd3ff"),
]
EDGES = [(0, 1), (0, 2), (0, 3), (1, 4), (3, 5), (3, 6)]


def svg():
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{CANVAS}" height="{CANVAS}" '
        f'viewBox="0 0 {CANVAS} {CANVAS}">',
        f'  <rect x="8" y="8" width="{CANVAS - 16}" height="{CANVAS - 16}" rx="{CORNER_RADIUS}" '
        f'fill="{BACKGROUND}"/>',
        f'  <g stroke="{EDGE}" stroke-width="{EDGE_WIDTH}" stroke-linecap="round">',
    ]
    for a, b in EDGES:
        (x1, y1, _), (x2, y2, _) = NODES[a], NODES[b]
        parts.append(f'    <line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}"/>')
    parts.append("  </g>")
    for x, y, colour in NODES:
        parts.append(f'  <circle cx="{x}" cy="{y}" r="{NODE_RADIUS}" fill="{colour}" '
                     f'stroke="{BACKGROUND}" stroke-width="6"/>')
    parts.append("</svg>")
    return "\n".join(parts) + "\n"


def png(size):
    from PIL import Image, ImageDraw

    scale = 4 * size / CANVAS  # draw large, then downsample for anti-aliasing
    big = Image.new("RGBA", (size * 4, size * 4), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    s = lambda v: v * scale
    d.rounded_rectangle([s(8), s(8), s(CANVAS - 8), s(CANVAS - 8)], radius=s(CORNER_RADIUS), fill=BACKGROUND)
    for a, b in EDGES:
        (x1, y1, _), (x2, y2, _) = NODES[a], NODES[b]
        d.line([s(x1), s(y1), s(x2), s(y2)], fill=EDGE, width=max(1, round(s(EDGE_WIDTH))))
        for x, y in ((x1, y1), (x2, y2)):  # round caps
            r = s(EDGE_WIDTH) / 2
            d.ellipse([s(x) - r, s(y) - r, s(x) + r, s(y) + r], fill=EDGE)
    for x, y, colour in NODES:
        outer, inner = s(NODE_RADIUS + 3), s(NODE_RADIUS - 3)
        d.ellipse([s(x) - outer, s(y) - outer, s(x) + outer, s(y) + outer], fill=BACKGROUND)
        d.ellipse([s(x) - inner, s(y) - inner, s(x) + inner, s(y) + inner], fill=colour)
    return big.resize((size, size), Image.LANCZOS)


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "resources", "icons")
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, f"{NAME}.svg"), "w") as f:
        f.write(svg())
    for size in PNG_SIZES:
        png(size).save(os.path.join(out, f"{NAME}-{size}.png"), optimize=True)
    print(f"wrote {NAME}.svg and {len(PNG_SIZES)} PNGs to {os.path.normpath(out)}")


if __name__ == "__main__":
    main()
