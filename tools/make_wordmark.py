#!/usr/bin/env python3
"""Build packaging/gameshub-wordmark.svg: the app icon beside "Games Hub".

The lettering is drawn here, not set in a font: each letter is a handful of
round-capped strokes of one width. ROADMAP.md § Standing rules forbids a
third-party font in this repository, and a font's glyphs converted to
outlines are still that font. Being paths, the logo needs no font installed.
The icon is packaging/gameshub.svg, embedded as it is.

Made for the projects hub website's landing-page card, which wants a
wordmark that reads on a dark panel. Re-running this is byte-identical.

Run from the repository root:
    python3 tools/make_wordmark.py
"""

import re
from pathlib import Path

ICON = Path("packaging/gameshub.svg")
OUT = Path("packaging/gameshub-wordmark.svg")

HEIGHT = 200      # the whole logo; the icon fills it
ICON_SIZE = 200
GAP = 26          # icon to lettering
CAP = 66          # cap height, and the ascender of b
XH = 48           # x-height
# Names avoid single capitals H, V, M, A, R: those are SVG path commands, and
# the f-strings below put both kinds side by side.
STROKE = 11       # stroke width
HALF = STROKE / 2  # a stroke's centre sits this far inside the letter's box
TRACK = 10        # space between letters
# Two lines, so the logo comes out near 3:1 rather than 5:1. Caps run
# 22-88 and 112-178: a 24-unit gap, centred on the icon.
LINES = [("Games", "#f5f3ec", 88), ("Hub", "#f2b13c", 178)]  # the icon's cream and gold

# radius of every lowercase bowl, measured to the stroke centre
BOWL_R = (XH - STROKE) / 2
BX = HALF + BOWL_R  # x of a bowl's centre
BY = -XH / 2  # y of a bowl's centre; y runs down from the baseline at 0


def n(v):
    """A coordinate, printed short and identically on every run."""
    return f"{v:.2f}".rstrip("0").rstrip(".")


def pt(x, y):
    return f"{n(x)},{n(y)}"


def arc(r, large, sweep, x, y):
    return f"A{n(r)},{n(r)} 0 {large} {sweep} {pt(x, y)}"


def bowl():
    return f'<circle cx="{n(BX)}" cy="{n(BY)}" r="{n(BOWL_R)}"/>'


def letter_G():
    r = (CAP - STROKE) / 2
    cx, cy = HALF + r, -CAP / 2
    k = r * 0.7071  # sin 45 degrees: the opening's upper corner
    d = (f"M{pt(cx + k, cy - k)} {arc(r, 1, 0, cx + r, cy)} "
         f"H{n(cx + 3)}")
    return f'<path d="{d}"/>', 2 * r + STROKE


def letter_a():
    stem = BX + BOWL_R
    return (bowl() + f'<path d="M{pt(stem, -XH + HALF)} V{n(-HALF)}"/>',
            2 * BOWL_R + STROKE)


def letter_m():
    r = 13  # arch radius, chosen by eye
    x1, x2, x3 = HALF, HALF + 2 * r, HALF + 4 * r
    top = -XH + HALF + r  # arch centres, so the arches meet the x-height
    d = (f"M{pt(x1, -XH + HALF)} V{n(-HALF)} "
         f"M{pt(x1, top)} {arc(r, 0, 1, x2, top)} V{n(-HALF)} "
         f"M{pt(x2, top)} {arc(r, 0, 1, x3, top)} V{n(-HALF)}")
    return f'<path d="{d}"/>', 4 * r + STROKE


def letter_e():
    k = BOWL_R * 0.7071  # sin 45 degrees: where the stroke ends
    d = (f"M{pt(HALF, BY)} H{n(BX + BOWL_R)} "
         f"{arc(BOWL_R, 1, 0, BX + k, BY + k)}")
    return f'<path d="{d}"/>', 2 * BOWL_R + STROKE


def letter_s():
    # 0.866 is cos 30 degrees and 0.5 is sin 30: the stroke ends sit 30 degrees
    # off the horizontal.
    # Two half-ovals, one over the other, meeting at the middle.
    rx, ry = BOWL_R - 1, (XH - STROKE) / 4
    cx = BX - 1
    top, low = -XH + HALF + ry, -HALF - ry
    d = (f"M{pt(cx + rx * 0.866, top - ry * 0.5)} "
         f"A{n(rx)},{n(ry)} 0 1 0 {pt(cx, BY)} "
         f"A{n(rx)},{n(ry)} 0 1 1 {pt(cx - rx * 0.866, low + ry * 0.5)}")
    return f'<path d="{d}"/>', 2 * BOWL_R + STROKE - 2


def letter_H():
    # 44 is the distance between the two stems, chosen by eye.
    x1, x2 = HALF, HALF + 44
    d = (f"M{pt(x1, -CAP + HALF)} V{n(-HALF)} M{pt(x2, -CAP + HALF)} V{n(-HALF)} "
         f"M{pt(x1, -CAP / 2)} H{n(x2)}")
    return f'<path d="{d}"/>', 44 + STROKE


def letter_u():
    d = (f"M{pt(HALF, -XH + HALF)} V{n(BY)} {arc(BOWL_R, 0, 0, BX + BOWL_R, BY)} "
         f"M{pt(BX + BOWL_R, -XH + HALF)} V{n(-HALF)}")
    return f'<path d="{d}"/>', 2 * BOWL_R + STROKE


def letter_b():
    return (bowl() + f'<path d="M{pt(HALF, -CAP + HALF)} V{n(-HALF)}"/>',
            2 * BOWL_R + STROKE)


LETTERS = {"G": letter_G, "a": letter_a, "m": letter_m, "e": letter_e,
           "s": letter_s, "H": letter_H, "u": letter_u, "b": letter_b}


def line(text, colour, baseline, x0):
    """One line of lettering as an SVG group, and the x where it ends."""
    parts = []
    x = x0
    for ch in text:
        shape, width = LETTERS[ch]()
        parts.append(f'<g transform="translate({pt(x, baseline)})">{shape}</g>')
        x += width + TRACK
    group = (f'  <g fill="none" stroke="{colour}" stroke-width="{n(STROKE)}" '
             f'stroke-linecap="round" stroke-linejoin="round">'
             + "".join(parts) + "</g>")
    return group, x - TRACK


def main():
    x0 = ICON_SIZE + GAP
    groups = []
    right = x0
    for text, colour, baseline in LINES:
        group, end = line(text, colour, baseline, x0)
        groups.append(group)
        right = max(right, end)
    width = round(right + 4)

    # UTF-8 and \n on every machine, so the output is byte-identical wherever
    # it is made, as the file it writes declares UTF-8.
    icon = ICON.read_text(encoding="utf-8")
    inner = re.search(r"<svg[^>]*>(.*)</svg>", icon, re.S).group(1)

    OUT.write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {width} {HEIGHT}" '
        f'width="{width}" height="{HEIGHT}">\n'
        "  <title>Games Hub</title>\n"
        # A group, not a nested <svg>: SVG Tiny readers such as Qt's skip those.
        f'  <g transform="scale({ICON_SIZE / 128:g})">{inner}</g>\n'
        + "\n".join(groups)
        + "\n</svg>\n",
        encoding="utf-8",
        newline="\n",
    )
    print(f"{OUT} {width}x{HEIGHT}")


if __name__ == "__main__":
    main()
