# SPDX-FileCopyrightText: 2026 Vittorio Belardo
# SPDX-License-Identifier: MIT
"""Seedling's art, from its sources in this folder to the files the game reads.

    python games/seedling/art/build.py                   # everything, in a few seconds
    python games/seedling/art/build.py --preview <file>  # the garden too, whole, as a PNG

What to change:
    palette.txt   the colors
    figures.txt   what fits a cell: plants, obstacles, tools, seeds
    farmer.txt    the farmer
    customers.txt the customers
    font.txt      the letters of the interface
    interface.txt its panels, buttons, bars and coins
    garden.txt    the map: the ground, what stands on it, the places
    shapes.py     what is drawn by code: the ground's tiles, the trees, the buildings
    title.py      the game's name, and what crosses the garden behind it

What it writes, never changed by hand:
    ../assets/images/{tiles,farmer,customers,props,font,interface}.png
    ../assets/maps/garden.tmj    ../assets/icon.png    ../icon/seedling.ico
    ../src/seedling_sheets.h     for the code: the pictures' names, where the props and the
                                 interface's pieces are, the font's characters, measures
                                 and colors

A new figure needs its text, then a name in the code. The build of the game does not run
this: what is written is in the repository. Python 3.9 or later, no packages.
"""
import argparse
import json
import pathlib
import random

import shapes
import title
from canvas import Canvas, ico, read_palette
from shapes import CELL, E, N, PROP_BELOW, PROP_HEIGHT, PROP_WIDTH, S, W

ART = pathlib.Path(__file__).resolve().parent
GAME = ART.parent

KEYS = {
    "l": ("leaf", 0), "L": ("leaf", 1), "m": ("leaf", 2), "M": ("leaf", 3),
    "w": ("wood", 0), "W": ("wood", 1), "x": ("wood", 2), "X": ("wood", 3),
    "a": ("stone", 0), "A": ("stone", 1), "n": ("stone", 2), "N": ("stone", 3),
    "g": ("orange", 0), "G": ("orange", 1), "f": ("orange", 2), "F": ("orange", 3),
    "p": ("red", 0), "P": ("red", 1), "d": ("red", 2), "D": ("red", 3),
    "c": ("cream", 0), "C": ("cream", 1), "e": ("cream", 2), "E": ("cream", 3),
    "s": ("skin", 0), "S": ("skin", 1), "z": ("skin", 2), "Z": ("skin", 3),
    "i": ("water", 0), "I": ("water", 1), "j": ("water", 2), "J": ("water", 3),
    "o": ("denim", 0), "O": ("denim", 1), "u": ("denim", 2), "U": ("denim", 3),
    "v": ("violet", 0), "V": ("violet", 1), "q": ("violet", 2), "Q": ("violet", 3),
    "r": ("hair", 0), "R": ("hair", 1), "t": ("hair", 2), "T": ("hair", 3),
    "h": ("hat", 0), "H": ("hat", 1), "y": ("hat", 2), "Y": ("hat", 3),
    "b": ("boot", 0), "B": ("boot", 1),
    "1": ("withered", 0), "2": ("withered", 1), "3": ("withered", 2), "4": ("withered", 3),
    "K": ("dark", 0), "k": ("dark", 1),
}


# ----------------------------------------------------------------------------
# Figures from text
# ----------------------------------------------------------------------------

def read_texts(path):
    """By name, in the order of the file: the options and the rows of each figure."""
    texts, rows = {}, None
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if line.startswith("="):
            name, *words = line[1:].split() or [""]
            if not name.isidentifier() or name in texts:
                raise SystemExit(f"{path.name}:{number}: '{name}' is no name, or is there twice")
            if len(words) % 2 or not all(word.isdecimal() for word in words[1::2]):
                raise SystemExit(f"{path.name}:{number}: {name}: after each option goes its "
                                 f"number, 0 or more")
            rows = []
            texts[name] = (dict(zip(words[::2], map(int, words[1::2]))), rows)
        elif line.strip() and not line.startswith(";"):
            if rows is None:
                raise SystemExit(f"{path.name}:{number}: a row before the first name")
            rows.append(line.rstrip())
    for name, (_, rows) in texts.items():
        if not rows:
            raise SystemExit(f"{path.name}: {name} has no rows")
    return texts


def read_figures(path, palette, width, height, every=None):
    """By name, in the order of the file: each one standing on the bottom of its cell. `every`: the
    options all of them have."""
    figures = {}
    for name, (options, rows) in read_texts(path).items():
        options = {**(every or {}), **options}
        figures[name] = make_figure(path, name, options, rows, palette, width, height)
        if "sway" in options:
            top = height - 1 - options.get("up", 0) - len(rows)
            figures[f"{name}+sway"] = leaning(figures[name], top + options["sway"])
    return figures


def make_figure(path, name, options, rows, palette, width, height):
    columns = max(map(len, rows))
    left, top = (width - columns) // 2, height - 1 - options.get("up", 0) - len(rows)
    if left < 0 or top < 0:
        raise SystemExit(f"{path.name}: {name} does not fit {width}x{height}")
    figure = Canvas(width, height)
    draw_rows(figure, path, name, rows, palette, left, top)
    figure = figure.outlined()
    if "shadow" in options:
        figure = figure.shadowed(width / 2, height - 1.5 - options.get("up", 0),
                                 options["shadow"], 2)
    return figure


def draw_rows(figure, path, name, rows, palette, left, top):
    for y, row in enumerate(rows):
        for x, key in enumerate(row):
            if key in KEYS:
                ramp, shade = KEYS[key]
                figure.put(left + x, top + y, palette[ramp][shade])
            elif key != ".":
                raise SystemExit(f"{path.name}: {name}, row {y + 1}: no color for '{key}'")


def leaning(figure, below):
    """The rows above `below` a pixel to the right."""
    out = Canvas(figure.width, figure.height)
    for y, row in enumerate(figure.rows):
        out.rows[y] = [None] + row[:-1] if y < below else list(row)
    return out


def sheet(cells, columns):
    width, height = cells[0].width, cells[0].height
    out = Canvas(columns * width, -(-len(cells) // columns) * height)
    for i, cell in enumerate(cells):
        out.blit(cell, i % columns * width, i // columns * height)
    return out


def pack(pictures):
    """An atlas: pictures of any size close together, in rows, the tallest first. The image, and
    where the top left of each is. Nothing between them: the engine draws no pixel outside a
    sprite's region."""
    order = sorted(range(len(pictures)), key=lambda i: (-pictures[i].height, -pictures[i].width, i))

    def place(width):
        spots, x, y, row = [None] * len(pictures), 0, 0, 0
        for i in order:
            if x + pictures[i].width > width:
                x, y, row = 0, y + row, 0
            spots[i] = (x, y)
            x, row = x + pictures[i].width, max(row, pictures[i].height)
        return width, y + row, spots

    widest, whole = max(p.width for p in pictures), sum(p.width for p in pictures)
    # The smallest image that is no strip, to be looked at whole; of those as small, the nearest
    # to a square.
    made = [place(width) for width in range(widest, whole + 1)]
    width, height, spots = min(made, key=lambda m: (max(m[:2]) > 2 * min(m[:2]), m[0] * m[1],
                                                    abs(m[0] - m[1])))
    out = Canvas(width, height)
    for picture, spot in zip(pictures, spots):
        out.blit(picture, *spot)
    return out, spots


# ----------------------------------------------------------------------------
# The interface's pieces
# ----------------------------------------------------------------------------

PIECE_SIDES = ("left", "top", "right", "bottom")


def read_pieces(path, palette):
    """By name: the piece, no larger than what is drawn, and its cuts."""
    pieces = {}
    for name, (options, rows) in read_texts(path).items():
        around = options.pop("outline", 0)
        cuts = [options.pop(side, 0) for side in PIECE_SIDES]
        if options or around > 1:
            raise SystemExit(f"{path.name}: {name}: the options are outline, 0 or 1, and "
                             f"{', '.join(PIECE_SIDES)}")
        columns = len(rows[0])
        if any(len(row) != columns for row in rows):
            raise SystemExit(f"{path.name}: {name}: rows of different lengths")
        piece = Canvas(columns + 2 * around, len(rows) + 2 * around)
        draw_rows(piece, path, name, rows, palette, around, around)
        # What is left between the cuts is what stretches.
        if cuts[0] + cuts[2] >= piece.width or cuts[1] + cuts[3] >= piece.height:
            raise SystemExit(f"{path.name}: {name}: nothing left between the cuts")
        pieces[name] = (piece.outlined() if around else piece, cuts)
    return pieces


# ----------------------------------------------------------------------------
# The font
# ----------------------------------------------------------------------------

FONT_WIDTH, FONT_HEIGHT, FONT_COLUMNS = 8, 10, 16
# What the image does not say, for the code: see rb_asset_font_desc.
FONT_BASELINE, FONT_SPACE, FONT_SPACING, FONT_LINE_GAP = 8, 3, 1, 1
# On paper: the outlines' brown, and a lighter one.
INK, INK_FADED = ("dark", 0), ("wood", 2)


def read_font(path):
    """The cells in their order, the missing glyph's last, and the characters after ASCII."""
    glyphs, names = {}, []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if line.startswith("= "):
            names = line[2:].split()
            glyphs.update((name, []) for name in names)
        elif line.strip() and not line.startswith(";"):
            words = line.split()
            if len(words) != len(names) or any(len(word) != FONT_WIDTH or set(word) - set("#.")
                                               for word in words):
                raise SystemExit(f"{path.name}:{number}: not {len(names)} rows of {FONT_WIDTH}")
            for name, word in zip(names, words):
                glyphs[name].append(word)
    order, basic = list(glyphs), ["space", *map(chr, range(33, 127))]
    if (order[:len(basic)] != basic or order[-1] != "missing" or
            any(len(rows) != FONT_HEIGHT for rows in glyphs.values())):
        raise SystemExit(f"{path.name}: not all of ASCII in order, then the others, then "
                         f"'missing', {FONT_HEIGHT} rows each")
    others = order[len(basic):-1]
    if any(len(name) != 1 for name in others):
        raise SystemExit(f"{path.name}: a name after ASCII that is not a character")
    widths = {max(row.rfind("#") for row in glyphs[digit]) for digit in "0123456789"}
    if len(widths) != 1:
        raise SystemExit(f"{path.name}: the digits are not all of one width")
    cells = []
    for rows in glyphs.values():
        cell = Canvas(FONT_WIDTH, FONT_HEIGHT)
        cell.rows = [[(255, 255, 255, 255) if key == "#" else None for key in row] for row in rows]
        cells.append(cell)
    return cells, "".join(others)


# ----------------------------------------------------------------------------
# The map
# ----------------------------------------------------------------------------

OBSTACLES = {"w": "weeds", "T": "trees", "o": "stones", "U": "trunks", "B": "boulders",
             "b": "brambles"}
OBSTACLE_TILES = {"w": "weeds", "o": "stone", "U": "trunk", "B": "boulder", "b": "brambles"}
PROPS = {"P": "pine", "u": "bush", "m": "mushrooms", "r": "rocks", "H": "hay",
         "R": "barrel", "W": "well", "C": "crate", "S": "stall", "A": "barn",
         "G": "shop", ">": "signpost", "<": "signpost_left", "E": "easel"}
GROUND = ".=~#s"


def read_garden(path):
    grid, places = [], []
    for line in path.read_text(encoding="utf-8").splitlines():
        words = line.split()
        if not words or line.startswith(";"):
            continue
        if len(words) == 1:
            unknown = set(line) - set(GROUND) - set(OBSTACLES) - set(PROPS)
            if unknown or grid and len(line) != len(grid[0]):
                raise SystemExit(f"{path.name}: row {len(grid) + 1}: length {len(line)}, "
                                 f"unknown: {sorted(unknown)}")
            grid.append(line)
        else:
            places.append((words[0], [int(word) for word in words[1:]]))
    return grid, places


class Garden:
    """The map's layers, whose tiles for the ground are added to the sheet as they are met."""

    def __init__(self, grid, places, palette, tiles, prop_names):
        self.grid, self.palette, self.tiles, self.prop_names = grid, palette, tiles, prop_names
        self.width, self.height = len(grid[0]), len(grid)
        self.fields = [numbers for name, numbers in places if name in ("land", "lot")]
        self.added = {}
        self.animations = {}  # by tile, its frames: both from 0
        self.tufts, self.flowers = shapes.tufts(palette), shapes.flowers(palette)
        rnd = random.Random(11)
        self.patches = [(rnd.uniform(0, self.width), rnd.uniform(0, self.height),
                         rnd.uniform(2.0, 4.2)) for _ in range(34)]

    def at(self, x, y):
        """Past the edge, what is at the edge."""
        return self.grid[max(0, min(y, self.height - 1))][max(0, min(x, self.width - 1))]

    def is_field(self, x, y):
        """The player's land, or a lot's: what can be worked looks like no other ground."""
        return any(left <= x < left + width and top <= y < top + height
                   for left, top, width, height in self.fields)

    def is_shaded(self, x, y):
        if self.at(x, y) == "#":
            return True
        if self.is_field(x, y):
            return False
        if any(self.at(x + i, y + j) in "=~" for i in (-1, 0, 1) for j in (-1, 0, 1)):
            return False
        return any(((x - px) / 1.5) ** 2 + (y - py) ** 2 < r * r for px, py, r in self.patches)

    @staticmethod
    def random_at(what, x, y):
        """Each cell its own: one changed on the map leaves the others as they are."""
        return random.Random(f"{what} {x} {y}")

    def tile(self, name, draw):
        """The number in Tiled, from 1, of a tile drawn the first time it is asked for."""
        if name not in self.added:
            self.added[name] = len(self.tiles)
            self.tiles[name] = draw()
        return self.added[name] + 1

    def ground(self, x, y):
        kind = self.at(x, y)
        if kind in "=~":
            mask = shapes.joins(lambda i, j: self.at(i, j) == kind, x, y)
            surrounded = mask & (N | E | S | W) == N | E | S | W
            name, variants = ("path", 4) if kind == "=" else ("pond", 3 if surrounded else 1)
            variant = self.random_at("ground", x, y).randrange(variants)
            if kind == "~":
                return self.pond(mask, variant)
            return self.tile(f"{name}_{mask}_{variant}",
                             lambda: shapes.path(self.palette, mask, variant))
        if self.is_field(x, y):
            mask = shapes.joins(self.is_field, x, y)
            variant = self.random_at("ground", x, y).randrange(5)
            return self.tile(f"field_{mask}_{variant}",
                             lambda: shapes.field(self.palette, mask, variant))
        if not self.is_shaded(x, y):
            return self.tile("grass", lambda: Canvas(CELL, CELL, self.palette["grass"][1]))
        mask = shapes.joins(self.is_shaded, x, y)
        return self.tile(f"shade_{mask}", lambda: shapes.shade(self.palette, mask))

    def pond(self, mask, variant):
        """Animated where its frames differ: the first is the tile itself."""
        frames = [shapes.pond(self.palette, mask, variant, i) for i in range(shapes.POND_FRAMES)]
        name = f"pond_{mask}_{variant}"
        number = self.tile(name, lambda: frames[0])
        if any(frame.rows != frames[0].rows for frame in frames):
            self.animations[number - 1] = [number - 1] + [
                self.tile(f"{name}+{i}", lambda: frames[i]) - 1 for i in range(1, len(frames))]
        return number

    def detail(self, x, y):
        if self.at(x, y) != "." or self.is_field(x, y):
            return 0
        rnd = self.random_at("details", x, y)
        chance = rnd.random()
        if chance < 0.12:
            name, tiles = "flowers", self.flowers
        elif chance < 0.5:
            name, tiles = "tufts", self.tufts
        else:
            return 0
        pick = rnd.randrange(len(tiles))
        return self.tile(f"{name}_{pick}", lambda: tiles[pick])

    def prop(self, x, y):
        kind = self.at(x, y)
        if kind == "#":
            # Low where the wood ends above: what is behind it must be seen.
            if self.at(x, y - 1) != "#":
                name = "hedge"
            elif self.at(x, y - 2) != "#":
                name = ("tree_1", "tree_2")[(x * 7 + y * 3) % 2]
            else:
                name = ("pine", "tree_1", "pine", "tree_2", "tree_1")[(x * 7 + y * 13 + x * y) % 5]
        elif kind in PROPS:
            name = PROPS[kind]
        elif kind == "T":
            name = "tree_1"
        else:
            return None
        return self.prop_names.index(name)


def make_layers(grid, places, palette, tiles, prop_names):
    """By name, the numbers of the cells' tiles; the animations. Adds the ground's to `tiles`."""
    garden = Garden(grid, places, palette, tiles, prop_names)
    cells = [(x, y) for y in range(garden.height) for x in range(garden.width)]
    names = list(tiles)
    solid = names.index("solid") + 1
    layers = [("ground", [garden.ground(x, y) for x, y in cells]),
              ("details", [garden.detail(x, y) for x, y in cells])]
    first_prop = names.index("props") + 1

    def standing(x, y, wanted):
        prop = garden.prop(x, y) if wanted(grid[y][x]) else None
        return 0 if prop is None else first_prop + prop

    for key, name in OBSTACLES.items():
        if key == "T":
            data = [standing(x, y, lambda kind: kind == "T") for x, y in cells]
        else:
            number = names.index(OBSTACLE_TILES[key]) + 1
            data = [number if grid[y][x] == key else 0 for x, y in cells]
        layers.append((name, data))
    layers.append(("props", [standing(x, y, lambda kind: kind != "T") for x, y in cells]))
    layers.append(("solid", [solid if grid[y][x] in "~#s" or grid[y][x] in PROPS else 0
                             for x, y in cells]))
    return layers, garden.animations


POND_FRAME_MS = 300
TILE_COLUMNS = 16
PERSON_HEIGHT = CELL * 2
# After the first cell of each way of the farmer, and of each customer: a row of the sheet.
FARMER_CELLS = ("", "_step_1", "_step_2", "_raised", "_struck")
CUSTOMER_CELLS = ("", "_step_1", "_step_2", "_back")


def make_map(layers, animations, width, height, places, tile_count):
    """Tiled's JSON, a row of cells a line."""
    animated = [{"id": tile, "animation": [{"duration": POND_FRAME_MS, "tileid": frame}
                                           for frame in frames]}
                for tile, frames in sorted(animations.items())]
    objects = []
    for i, (name, numbers) in enumerate(places):
        point = len(numbers) == 2
        rect = (*numbers, 0, 0) if point else (number * CELL for number in numbers)
        objects.append({"id": i + 1, "name": name, "type": "",
                        **dict(zip(("x", "y", "width", "height"), rect)), "rotation": 0,
                        "visible": True, **({"point": True} if point else {})})
    head = {"type": "map", "version": "1.10", "tiledversion": "1.11.0",
            "orientation": "orthogonal", "renderorder": "right-down", "infinite": False,
            "compressionlevel": -1, "width": width, "height": height,
            "tilewidth": CELL, "tileheight": CELL, "nextlayerid": len(layers) + 2,
            "nextobjectid": len(objects) + 1,
            "tilesets": [
                {"firstgid": 1, "name": "tiles", "image": "../images/tiles.png",
                 "imagewidth": TILE_COLUMNS * CELL,
                 "imageheight": -(-tile_count // TILE_COLUMNS) * CELL,
                 "tilewidth": CELL, "tileheight": CELL, "columns": TILE_COLUMNS,
                 "tilecount": tile_count, "margin": 0, "spacing": 0, "tiles": animated}]}
    lines = [f" {json.dumps(key)}: {json.dumps(value)}," for key, value in head.items()]
    lines.append(' "layers": [')
    for i, (name, data) in enumerate(layers):
        meta = {"id": i + 1, "name": name, "type": "tilelayer", "x": 0, "y": 0,
                "width": width, "height": height, "opacity": 1,
                "visible": name != "solid"}
        rows = [", ".join(map(str, data[at:at + width])) for at in range(0, len(data), width)]
        lines.append("  " + json.dumps(meta)[:-1] + ', "data": [\n   ' + ",\n   ".join(rows) +
                     "]},")
    meta = {"id": len(layers) + 1, "name": "objects", "type": "objectgroup", "x": 0, "y": 0,
            "opacity": 1, "visible": True, "draworder": "topdown"}
    lines.append("  " + json.dumps(meta)[:-1] + ', "objects": [\n   ' +
                 ",\n   ".join(map(json.dumps, objects)) + "]}")
    return "{\n" + "\n".join(lines) + "\n ]\n}\n"


# ----------------------------------------------------------------------------
# The header
# ----------------------------------------------------------------------------

def make_header(tiles, named, farmer, customers, props, prop_spots, pieces, piece_spots,
                font_characters, palette):
    # With their numbers: those that only follow another, with a "+", have no name of their own.
    def values(prefix, names, count):
        return "".join(f"    SEEDLING_{prefix}_{name.upper()} = {i},\n"
                       for i, name in enumerate(names) if "+" not in name) + count

    def prop_region(name, prop, foot, spot):
        source, point = (", ".join(f"{n}.0f" for n in numbers)
                         for numbers in ((*spot, prop.width, prop.height), foot))
        return f"    [SEEDLING_PROP_{name.upper()}] = {{{{{source}}}, {{{point}}}}},"

    prop_regions = "\n".join(prop_region(name, *prop, spot)
                             for (name, prop), spot in zip(props.items(), prop_spots))
    # How far the largest go out of the cell they stand on.
    aside = max(max(foot[0], prop.width - foot[0]) for prop, foot in props.values()) - CELL // 2
    above = max(foot[1] for _, foot in props.values()) - CELL
    below = max(prop.height - foot[1] for prop, foot in props.values())

    def region(name, piece, cuts, spot):
        source, cut = (", ".join(f"{n}.0f" for n in four)
                       for four in ((*spot, piece.width, piece.height), cuts))
        return f"    [SEEDLING_PIECE_{name.upper()}] = {{{{{source}}}, {{{cut}}}}},"

    regions = "\n".join(region(name, *piece, spot)
                        for (name, piece), spot in zip(pieces.items(), piece_spots))

    def color(ramp, shade):
        red, green, blue, _ = palette[ramp][shade]
        return f"rb_color_srgb({red / 255:.3f}f, {green / 255:.3f}f, {blue / 255:.3f}f, 1.0f)"

    return f"""/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The pictures of Seedling's sheets, by name, where those of a size of their own are in their
 * image, the measures and colors of the font. Written by art/build.py: change the art, not this.
 */
#ifndef SEEDLING_SHEETS_H
#define SEEDLING_SHEETS_H

#include <reborn/core/color.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>

/*
 * images/tiles.png: cells of {CELL}x{CELL}. After a soil's first, which stands alone, those joined with
 * the hoed cells around: up 1, right 2, down 4, left 8, added up. After a living plant or the
 * weeds, the same leaning in the wind. From SEEDLING_TILE_PROPS, a sign in the map for each
 * seedling_prop, never drawn by the game. After those with a name, the map's ground, the pond in
 * its frames.
 */
#define SEEDLING_TILE_COLUMNS {TILE_COLUMNS}
typedef enum seedling_tile {{
{values("TILE", named, f"    SEEDLING_TILE_COUNT = {len(tiles)},")}
}} seedling_tile;

/*
 * images/farmer.png: cells of {CELL}x{PERSON_HEIGHT}. After each way standing: its two steps, the arms
 * raised, the blow struck.
 */
#define SEEDLING_PERSON_HEIGHT  {PERSON_HEIGHT}.0f
#define SEEDLING_FARMER_COLUMNS {len(FARMER_CELLS)}
typedef enum seedling_farmer_cell {{
{values("FARMER_CELL", farmer, f"    SEEDLING_FARMER_CELL_COUNT = {len(farmer)},")}
}} seedling_farmer_cell;

/*
 * images/customers.png: as large. A row for each, who walks to the right: standing, the two steps,
 * from the back.
 */
#define SEEDLING_CUSTOMER_COLUMNS {len(CUSTOMER_CELLS)}
typedef enum seedling_customer_cell {{
{values("CUSTOMER_CELL", customers, f"    SEEDLING_CUSTOMER_CELL_COUNT = {len(customers)},")}
}} seedling_customer_cell;

/* images/props.png: what stands on a cell and may be larger, an atlas. */
typedef enum seedling_prop {{
{values("PROP", props, f"    SEEDLING_PROP_COUNT = {len(props)},")}
}} seedling_prop;

typedef struct seedling_prop_region {{
    rb_rect source;
    rb_vec2 foot; /* from its top left, what goes to the middle of its cell's bottom edge */
}} seedling_prop_region;

static const seedling_prop_region SEEDLING_PROPS[SEEDLING_PROP_COUNT] = {{
{prop_regions}
}};

/* How far the largest go out of the cell they stand on. */
#define SEEDLING_PROP_ASIDE {aside}.0f
#define SEEDLING_PROP_ABOVE {above}.0f
#define SEEDLING_PROP_BELOW {below}.0f

/* images/font.png, for rb_assets_load_font. */
#define SEEDLING_FONT_CHARACTERS RB_FONT_ASCII "{font_characters}"
#define SEEDLING_FONT_BASELINE   {FONT_BASELINE}
#define SEEDLING_FONT_SPACE      {FONT_SPACE}
#define SEEDLING_FONT_SPACING    {FONT_SPACING}
#define SEEDLING_FONT_LINE_GAP   {FONT_LINE_GAP}

/* The letters on paper; faded, for what cannot be had now. */
#define SEEDLING_INK       {color(*INK)}
#define SEEDLING_INK_FADED {color(*INK_FADED)}

/*
 * images/interface.png: panels, buttons, bars, coins, the title's letters and what crosses the
 * garden behind them, an atlas: each of a size of its own.
 */
typedef enum seedling_piece {{
{values("PIECE", pieces, f"    SEEDLING_PIECE_COUNT = {len(pieces)},")}
}} seedling_piece;

/* Where a piece is in the image, and where a frame is cut in nine to be drawn at any size. */
typedef struct seedling_piece_region {{
    rb_rect         source;
    rb_sprite_slice slice; /* all 0: no cuts, stretched whole */
}} seedling_piece_region;

static const seedling_piece_region SEEDLING_PIECES[SEEDLING_PIECE_COUNT] = {{
{regions}
}};

#endif /* SEEDLING_SHEETS_H */
"""


# ----------------------------------------------------------------------------

def make_tiles(palette, props):
    """Those the code knows by name: the ground's come after, with the map."""
    tiles = read_figures(ART / "figures.txt", palette, CELL, CELL)
    # How far after the first: the sides it joins, as N, E, S and W are numbered.
    for ramp, name in (("soil", "soil_dry"), ("wet", "soil_wet")):
        for mask in range(16):
            tiles[f"{name}+{mask}" if mask else name] = shapes.soil(palette, ramp, mask)
    for name, sides in (("top_left", E | S), ("top", E | W), ("top_right", W | S), ("left", N | S),
                        ("right", N | S), ("bottom_left", N | E), ("bottom", E | W),
                        ("bottom_right", N | W)):
        tiles[f"fence_{name}"] = shapes.fence(palette, sides)
    tiles["solid"] = shapes.blocked()
    # Tiled wants cells all of one size: in the map a small copy stands for each prop.
    for i, (prop, _) in enumerate(props.values()):
        size = max(prop.width, prop.height)
        square = Canvas(size, size)
        square.blit(prop, (size - prop.width) // 2, size - prop.height)
        tiles[f"props+{i}" if i else "props"] = square.resized(CELL)
    return tiles


def make_props(palette):
    """By name: the prop, no larger than what is drawn, and the point in it that goes to the middle
    of its cell's bottom edge."""
    props = {}
    for name, whole in shapes.props(palette).items():
        ys = [y for y, row in enumerate(whole.rows) if any(row)]
        xs = [x for x in range(whole.width) if any(row[x] for row in whole.rows)]
        prop = whole.crop(xs[0], ys[0], xs[-1] - xs[0] + 1, ys[-1] - ys[0] + 1)
        props[name] = prop, (PROP_WIDTH // 2 - xs[0], PROP_HEIGHT - PROP_BELOW - ys[0])
    return props


def read_people(path, palette, cells):
    """The code adds to the first cell of each: the others, `cells`, must follow it."""
    figures = read_figures(path, palette, CELL, PERSON_HEIGHT, {"shadow": 7})
    names = [name for name in figures if "_" not in name]
    if list(figures) != [name + cell for name in names for cell in cells]:
        raise SystemExit(f"{path.name}: each needs, in order: <name>{', <name>'.join(cells)}")
    return figures


def preview(layers, tiles, props, width):
    """A look at the map: the garden at the start, without the fences, with the stall open and the
    trees to chop all of one shape."""
    tile_list, prop_list = list(tiles.values()), list(props.values())
    first_prop = list(tiles).index("props")
    out = Canvas(width * CELL, len(layers[0][1]) // width * CELL, (0, 0, 0, 255))

    def over(cell, left, top):
        for y in range(cell.height):
            for x in range(cell.width):
                color, under = cell.rows[y][x], out.get(left + x, top + y)
                if color and under:
                    a = color[3] / 255
                    out.put(left + x, top + y, tuple(round(color[k] * a + under[k] * (1 - a))
                                                     for k in range(3)) + (255,))
    for flat in (True, False):
        for i in range(len(layers[0][1])):
            for name, data in layers:
                if data[i] and name != "solid" and (name in ("ground", "details")) == flat:
                    x, y = i % width * CELL, (i // width + 1) * CELL
                    prop = data[i] - 1 - first_prop
                    if 0 <= prop < len(prop_list):
                        picture, foot = prop_list[prop]
                        over(picture, x + CELL // 2 - foot[0], y - foot[1])
                    else:
                        over(tile_list[data[i] - 1], x, y - CELL)
    return out


def main():
    parser = argparse.ArgumentParser(description="Makes Seedling's images, icon and map.")
    parser.add_argument("--preview", type=pathlib.Path, help="the whole garden, as a PNG")
    options = parser.parse_args()

    palette = read_palette(ART / "palette.txt")
    props = make_props(palette)
    props_image, prop_spots = pack([prop for prop, _ in props.values()])
    tiles = make_tiles(palette, props)
    named = list(tiles)
    farmer = read_people(ART / "farmer.txt", palette, FARMER_CELLS)
    customers = read_people(ART / "customers.txt", palette, CUSTOMER_CELLS)
    pieces = {**read_pieces(ART / "interface.txt", palette), **title.pieces(palette)}
    font, font_characters = read_font(ART / "font.txt")
    interface, piece_spots = pack([piece for piece, _ in pieces.values()])
    grid, places = read_garden(ART / "garden.txt")
    layers, animations = make_layers(grid, places, palette, tiles, list(props))
    garden = make_map(layers, animations, len(grid[0]), len(grid), places, len(tiles))

    # The farmer to the shoulders.
    down = farmer["down"]
    top = next(y for y, row in enumerate(down.rows) if any(row))
    portrait = down.crop(0, top, CELL, CELL)
    images = GAME / "assets" / "images"
    files = {
        images / "tiles.png": sheet(list(tiles.values()), TILE_COLUMNS).png(),
        images / "farmer.png": sheet(list(farmer.values()), len(FARMER_CELLS)).png(),
        images / "customers.png": sheet(list(customers.values()), len(CUSTOMER_CELLS)).png(),
        images / "props.png": props_image.png(),
        images / "font.png": sheet(font, FONT_COLUMNS).png(),
        images / "interface.png": interface.png(),
        GAME / "assets" / "icon.png": portrait.resized(256).png(),
        GAME / "icon" / "seedling.ico": ico(portrait, (16, 20, 24, 32, 40, 48, 64, 256)),
        GAME / "assets" / "maps" / "garden.tmj": garden.encode(),
        GAME / "src" / "seedling_sheets.h": make_header(
            tiles, named, farmer, customers, props, prop_spots, pieces, piece_spots,
            font_characters, palette).encode(),
    }
    if options.preview:
        files[options.preview] = preview(layers, tiles, props, len(grid[0])).png()
    for path, data in files.items():
        if not path.exists() or path.read_bytes() != data:
            path.write_bytes(data)
            print("written:", path)
    print(f"{len(tiles)} tiles, {len(farmer)} of the farmer, "
          f"{len(customers)} of the customers, {len(props)} props, "
          f"{len(pieces)} pieces of the interface")


if __name__ == "__main__":
    main()
