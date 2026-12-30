# SPDX-FileCopyrightText: 2026 Vittorio Belardo
# SPDX-License-Identifier: MIT
"""What the title screen adds to the interface's pieces: the letters of the game's name, the bed
they grow from, the sprout on the I; the butterflies and the shadows of the clouds that cross the
garden behind them."""
import math
import random

from canvas import SHADOW, Canvas, mix

# As wide as they are; the code puts them one beside the other.
LETTERS = {
    "s": ("..##########.", ".############", "#############", "#############", "####.........",
          "####.........", "####.........", "###########..", "############.", "#############",
          ".############", ".........####", ".........####", ".........####", "#############",
          "#############", "############.", ".##########.."),
    "e": (".############", "#############", "#############", "#############", "####.........",
          "####.........", "####.........", "##########...", "###########..", "###########..",
          "##########...", "####.........", "####.........", "####.........", "#############",
          "#############", "#############", ".############"),
    "d": ("##########...", "############.", "############.", "#############", "####....#####",
          "####.....####", "####.....####", "####.....####", "####.....####", "####.....####",
          "####.....####", "####.....####", "####.....####", "####....#####", "#############",
          "############.", "############.", "##########..."),
    "l": ("####.........", "####.........", "####.........", "####.........", "####.........",
          "####.........", "####.........", "####.........", "####.........", "####.........",
          "####.........", "####.........", "####.........", "####.........", "#############",
          "#############", "#############", "############."),
    "i": ("####",) * 18,
    "n": ("####......####", "#####.....####", "######....####", "######....####", "#######...####",
          "#######...####", "########..####", "########..####", "####.####.####", "####.####.####",
          "####..########", "####..########", "####...#######", "####...#######", "####....######",
          "####....######", "####.....#####", "####......####"),
    "g": ("..##########.", ".############", "#############", "#############", "####.........",
          "####.........", "####.........", "####...######", "####...######", "####...######",
          "####...######", "####.....####", "####.....####", "####.....####", "#############",
          "#############", ".############", "..##########."),
}

SPROUT = (
    "..lll......lll..",
    ".llLLl....lLLll.",
    "llLLLLl..lLLLLll",
    "lLLLLLLllLLLLLLm",
    ".mLLLLLmmLLLLLm.",
    "..mmmmmLLmmmmm..",
    ".......Lm.......",
    ".......Lm.......",
    ".......Lm.......",
)

BUTTERFLIES = {
    "open": ("cc...cc", "ccc.ccc", "cCceccC", ".cCeCc.", "..cec..", ".cC.Cc."),
    "closed": ("..c.c..", "..c.c..", "..cec..", "..CeC..", "..cec..", "..C.C.."),
}


def letter(palette, rows):
    """A light face, from cream to orange toward the ground, on a side two pixels deep."""
    face = [palette["cream"][0]] * 5 + [palette["hat"][0]] * 5 + [palette["orange"][0]] * 4 + \
           [palette["orange"][1]] * 4
    deep = 2
    out = Canvas(len(rows[0]) + 2, len(rows) + deep + 2)
    for y, row in enumerate(rows):
        for x, key in enumerate(row):
            if key == "#":
                for down in range(1, deep + 1):
                    out.put(x + 1, y + 1 + down, palette["orange"][2])
    for y, row in enumerate(rows):
        for x, key in enumerate(row):
            if key == "#":
                lit = y == 0 or rows[y - 1][x] != "#"
                out.put(x + 1, y + 1, mix(face[y], (255, 255, 255), 0.6) if lit else face[y])
    # One dark color all around: over grass and flowers, a light one would be lost.
    around = out.outlined()
    for y in range(out.height):
        for x in range(out.width):
            if out.get(x, y) is None and around.get(x, y) is not None:
                around.put(x, y, palette["dark"][0])
    return around


def figure(palette, rows, keys):
    out = Canvas(len(rows[0]) + 2, len(rows) + 2)
    for y, row in enumerate(rows):
        for x, key in enumerate(row):
            if key != ".":
                ramp, shade = keys[key]
                out.put(x + 1, y + 1, palette[ramp][shade])
    return out.outlined()


def bed(palette, width):
    """Hoed soil, a mound with clods and some blades of grass at its feet."""
    height, chance = 11, random.Random(5)
    out = Canvas(width + 2, height + 2)
    for x in range(width):
        end = min(x, width - 1 - x)
        top = max(0, 5 - end) + round(0.8 + 0.8 * math.sin(x * 0.55))
        for y in range(top, height):
            shade = 0 if y <= top + 1 else 1 if y < height - 3 else 2
            out.put(x + 1, y + 1, palette["soil"][shade])
    for _ in range(width // 4):
        x, y = chance.randrange(4, width - 6), chance.randrange(4, height - 2)
        out.rect(x + 1, y + 1, 3, 1, palette["soil"][3])
        out.rect(x + 1, y, 2, 1, palette["soil"][0])
    for _ in range(width // 7):
        x = chance.randrange(1, width - 3)
        for blade, tall in ((0, 2), (1, 4), (2, 3)):
            out.rect(x + blade + 1, height + 1 - tall, 1, tall, palette["leaf"][1 + blade % 2])
    return out.outlined()


def cloud(width, height, seed):
    """The shadow of one, on the ground: ovals together."""
    chance = random.Random(seed)
    puffs = [(width * at, height * (0.62 - 0.24 * math.sin(math.pi * at) * chance.uniform(0.6, 1)),
              width * 0.13, height * chance.uniform(0.26, 0.36))
             for at in (0.14, 0.28, 0.42, 0.57, 0.72, 0.86)]
    puffs.append((width * 0.5, height * 0.72, width * 0.44, height * 0.26))
    out = Canvas(width, height)
    for y in range(height):
        for x in range(width):
            if any(((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1 for cx, cy, rx, ry in puffs):
                out.put(x, y, (*SHADOW[:3], 46))
    return out


def pieces(palette):
    """By name, each with no cuts."""
    out = {f"letter_{name}": letter(palette, rows) for name, rows in LETTERS.items()}
    out["letter_bed"] = bed(palette, 128)
    out["letter_sprout"] = figure(palette, SPROUT,
                                  {"l": ("leaf", 0), "L": ("leaf", 1), "m": ("leaf", 2)})
    for name, rows in BUTTERFLIES.items():
        out[f"butterfly_{name}"] = figure(palette, rows, {"c": ("cream", 0), "C": ("cream", 2), "e": ("dark", 0)})
    out["cloud_1"] = cloud(120, 56, 1)
    out["cloud_2"] = cloud(88, 44, 4)
    return {name: (piece, [0] * 4) for name, piece in out.items()}
