# SPDX-FileCopyrightText: 2026 Vittorio Belardo
# SPDX-License-Identifier: MIT
"""What is drawn by code: the ground, whose tiles join on every side, and what is larger than a
cell."""
import math
import random

from canvas import Canvas, mix

CELL = 16

# ----------------------------------------------------------------------------
# Ground: a tile for each way its neighbors can be
# ----------------------------------------------------------------------------

# The sides and corners of a cell, a bit each; a corner counts only between two sides that are
# there.
N, E, S, W, NE, SE, SW, NW = (1 << i for i in range(8))
AROUND = {N: (0, -1), E: (1, 0), S: (0, 1), W: (-1, 0),
          NE: (1, -1), SE: (1, 1), SW: (-1, 1), NW: (-1, -1)}


def joins(inside, x, y):
    """Which neighbors of a cell are of its own ground, for `region`."""
    mask = sum(bit for bit, (i, j) in AROUND.items() if inside(x + i, y + j))
    for corner, sides in ((NE, N | E), (SE, S | E), (SW, S | W), (NW, N | W)):
        if mask & sides != sides:
            mask &= ~corner
    return mask


def region(mask, inset, wobble, corner):
    """Whether a pixel of the tile, or one just outside it, is of this ground: a wavy edge `inset`
    pixels in, the same at the ends of every tile, and round corners."""
    def edge(at):
        return inset + round(wobble * math.sin(math.pi * 2 * (at + 0.5) / CELL))

    def inside(x, y):
        far_x, far_y = CELL - 1 - x, CELL - 1 - y
        if (not mask & N and y < edge(x)) or (not mask & S and far_y < edge(x + 5)) or \
                (not mask & W and x < edge(y)) or (not mask & E and far_x < edge(y + 5)):
            return False
        for sides, bit, i, j in ((N | W, NW, x, y), (N | E, NE, far_x, y),
                                 (S | W, SW, x, far_y), (S | E, SE, far_x, far_y)):
            if mask & sides == 0:
                di, dj = corner + inset - i - 0.5, corner + inset - j - 0.5
                if di > 0 and dj > 0 and di * di + dj * dj > corner * corner:
                    return False
            elif mask & sides == sides and not mask & bit and i < inset and j < inset:
                return False
        return True
    return inside


def shade(palette, mask):
    """Grass a little darker, in patches and under the trees."""
    grass, inside = palette["grass"], region(mask, 3, 2, 6)
    tile = Canvas(CELL, CELL, grass[1])
    dark = mix(grass[1], grass[2], 0.5)
    for y in range(CELL):
        for x in range(CELL):
            if inside(x, y):
                tile.put(x, y, dark)
    return tile


def field(palette, mask, variant):
    """The ground of the player's land and of the lots: dry grass, with crumbs of earth."""
    grass, ramp, inside = palette["grass"], palette["field"], region(mask, 1, 1, 4)
    tile = Canvas(CELL, CELL, grass[1])
    edge = mix(ramp[1], grass[3], 0.6)
    for y in range(CELL):
        for x in range(CELL):
            if inside(x, y):
                tile.put(x, y, ramp[1] if inside(x, y - 1) else edge)
    rnd = random.Random(variant * 5 + 3)
    for color, most in ((ramp[2], 3), (ramp[2], 3), (ramp[0], 3), (ramp[3], 2)):
        tile.rect(rnd.randint(2, 11), rnd.randint(3, 12), rnd.randint(2, most), 1, color)
    return tile


def path(palette, mask, variant):
    grass, ramp, inside = palette["grass"], palette["path"], region(mask, 3, 1.4, 5)
    tile = Canvas(CELL, CELL, grass[1])
    for y in range(CELL):
        for x in range(CELL):
            if not inside(x, y):
                continue
            color = ramp[1]
            if not inside(x, y - 1):
                color = grass[3]
            elif not inside(x, y - 2):
                color = ramp[3]
            elif not inside(x, y + 1):
                color = ramp[0]
            elif not inside(x - 1, y) or not inside(x + 1, y):
                color = ramp[2]
            tile.put(x, y, color)
    rnd = random.Random(variant * 7 + 1)
    for _ in range((0, 2, 3, 2)[variant]):
        x, y = rnd.randint(1, 11), rnd.randint(5, 10)
        if rnd.random() < 0.5:
            tile.rect(x, y, 2, 1, ramp[0])
            tile.put(x + 1, y + 1, ramp[2])
        else:
            tile.rect(x, y, rnd.randint(2, 4), 1, ramp[2])
    return tile


POND_FRAMES = 4


def pond(palette, mask, variant, frame=0):
    """In a field. `variant`: 0, or 1 and 2, with ripples, which need water on every side. In its
    frames the ripples go to and fro, each variant its own way; glints run along the banks, gaps
    along the foam."""
    around, bank, ramp = palette["field"], palette["path"], palette["water"]
    land, water = region(mask, 1, 0.8, 5), region(mask, 3, 0.8, 5)
    tile = Canvas(CELL, CELL, around[1])
    for y in range(CELL):
        for x in range(CELL):
            if water(x, y):
                deep = water(x, y - 3) and water(x - 2, y) and water(x + 2, y)
                runs = ((x + y) // 2 - frame) % POND_FRAMES == 0
                near = ramp[0 if runs else 1]
                color = ramp[3] if not water(x, y - 2) else ramp[2] if deep else near
                if not water(x, y + 1):
                    color = ramp[1 if runs else 0]
                tile.put(x, y, color)
            elif land(x, y):
                tile.put(x, y, bank[3] if not land(x, y - 1) else bank[2])
    if variant:
        moved = (0, 1, 2, 1)[(frame + 2 * (variant - 1)) % POND_FRAMES]
        for x, y, width in ((3, 4, 4), (9, 11, 3)) if variant == 1 else ((8, 6, 5),):
            x += moved
            tile.rect(x, y, width, 1, ramp[1])
            tile.put(x + 1, y, ramp[0])
            tile.rect(x + 1, y + 1, width - 2, 1, ramp[3])
    return tile


def tufts(palette):
    """Over the grass, by themselves."""
    light, _, dark, deep = palette["grass"]
    tiles = []
    for places in (((3, 4, 0), (10, 11, 1)), ((9, 5, 0),), ((2, 10, 1), (11, 3, 2)), ((6, 8, 2),)):
        tile = Canvas(CELL, CELL)
        for x, y, kind in places:
            if kind == 0:
                for i, j in ((0, 0), (1, 1), (3, 0), (2, 1)):
                    tile.put(x + i, y + j, dark)
                tile.put(x + 1, y, light)
            elif kind == 1:
                for i, j in ((0, 0), (1, 1), (2, 0)):
                    tile.put(x + i, y + j, light)
            else:
                for i, j, color in ((0, 1, deep), (0, 0, dark), (2, 1, deep), (3, 0, dark)):
                    tile.put(x + i, y + j, color)
        tiles.append(tile)
    return tiles


def flowers(palette):
    """As the tufts, one or two a tile."""
    tiles = []
    for name, x, y, x2, y2 in (("cream", 3, 4, 10, 10), ("violet", 9, 4, 4, 11),
                               ("red", 6, 7, 6, 7)):
        tile = Canvas(CELL, CELL)
        for cx, cy in {(x, y), (x2, y2)}:
            for i, j in ((0, -1), (-1, 0), (1, 0), (0, 1)):
                tile.put(cx + i, cy + j, palette[name][0])
            tile.put(cx, cy, palette["orange"][0])
            tile.put(cx, cy + 2, palette["grass"][2])
        tiles.append(tile)
    return tiles


def soil(palette, ramp_name, mask):
    """Hoed, joined with the cells hoed at its four sides into one bed."""
    ramp = palette[ramp_name]

    def inside(x, y):
        far_x, far_y = CELL - 1 - x, CELL - 1 - y
        if (y < 0 and not mask & N) or (far_y < 0 and not mask & S) or \
                (x < 0 and not mask & W) or (far_x < 0 and not mask & E):
            return False
        return all(mask & sides or i + j >= 3 for sides, i, j in (
            (N | W, x, y), (N | E, far_x, y), (S | W, x, far_y), (S | E, far_x, far_y)))

    tile = Canvas(CELL, CELL)
    for y in range(CELL):
        for x in range(CELL):
            if not inside(x, y):
                continue
            clod = (x // 4 + y // 8 * 2) % 4 == 0
            furrow = y % 8
            shades = (2, 1 if clod else 0, 1, 1, 2, 2, 3 if clod else 2, 2 if clod else 3)
            color = ramp[shades[furrow]]
            if not all(inside(x + i, y + j) for i, j in ((0, 1), (1, 0), (-1, 0), (0, -1))):
                color = ramp[3]
            tile.put(x, y, color)
    return tile


def fence(palette, sides):
    """A post, and the rails to the sides it joins."""
    wood = palette["wood"]
    big = Canvas(CELL * 3, CELL * 3)
    ox, oy = CELL, CELL
    for side, y0, y1 in ((N, -CELL, 9), (S, 9, CELL * 2)):
        if sides & side:
            for x, i in ((6, 0), (7, 1), (8, 2)):
                big.rect(ox + x, oy + y0, 1, y1 - y0, wood[i])
    for side, x0, x1 in ((W, -CELL, 8), (E, 8, CELL * 2)):
        if sides & side:
            for y, i in ((4, 0), (5, 1), (6, 2), (9, 0), (10, 1), (11, 2)):
                big.rect(ox + x0, oy + y, x1 - x0, 1, wood[i])
    posts = [(0, 0)] + [(i * CELL, j * CELL) for side, (i, j) in AROUND.items()
                        if side & sides & (N | E | S | W)]
    for i, j in sorted(posts, key=lambda post: post[1]):
        big.rect(ox + i + 6, oy + j + 2, 4, 12, wood[1])
        big.rect(ox + i + 6, oy + j + 2, 1, 12, wood[0])
        big.rect(ox + i + 9, oy + j + 2, 1, 12, wood[3])
        big.rect(ox + i + 6, oy + j + 1, 4, 1, wood[0])
    return big.outlined().crop(ox, oy, CELL, CELL)


def blocked():
    """Marks what is solid, for who opens the map in Tiled: the game never draws it."""
    tile = Canvas(CELL, CELL)
    for i in range(CELL):
        tile.put(i, i, (220, 40, 60, 160))
        tile.put(CELL - 1 - i, i, (220, 40, 60, 160))
    return tile


# ----------------------------------------------------------------------------
# Props: standing on the bottom of a canvas large enough for each, whose empty sides are cut
# ----------------------------------------------------------------------------

PROP_WIDTH, PROP_HEIGHT = 64, 80
PROP_BELOW = 3  # pixels under what stands, for its shadow
FLOOR = PROP_HEIGHT - PROP_BELOW - 1  # the row of the outline under it
MIDDLE = PROP_WIDTH // 2


def stand(figure, half_shadow, depth=3):
    return figure.outlined().shadowed(MIDDLE, FLOOR - 0.5, half_shadow, depth)


def puff(canvas, ramp, cx, cy, r):
    """A round tuft of leaves, a little flat, lit from the top left."""
    for y in range(int(cy - r - 1), int(cy + r + 2)):
        for x in range(int(cx - r - 1), int(cx + r + 2)):
            dx, dy = x + 0.5 - cx, (y + 0.5 - cy) / 0.88
            if dx * dx + dy * dy > r * r:
                continue
            light = math.hypot(dx + r * 0.34, dy + r * 0.42) / r
            canvas.put(x, y, ramp[0 if light < 0.42 else 1 if light < 0.88 else
                                  2 if light < 1.2 else 3])


def leaves(canvas, ramp, seed, count, box):
    """Single leaves, a shade lighter than what is under them."""
    rnd = random.Random(seed)
    x0, y0, x1, y1 = box
    for _ in range(count):
        x, y = rnd.randint(x0, x1), rnd.randint(y0, y1)
        if canvas.get(x, y) in ramp and canvas.get(x + 1, y) in ramp:
            i = ramp.index(canvas.get(x, y))
            canvas.rect(x, y, 2, 1, ramp[max(0, i - 1)])
            if canvas.get(x, y + 1) in ramp:
                canvas.put(x, y + 1, ramp[min(3, i + 1)])


def tree(palette, puffs, seed):
    """Two cells tall: it hides the one behind it and no more. `puffs`: x from the middle, height,
    radius."""
    figure, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"]
    for y in range(FLOOR - 10, FLOOR):
        half = 2 if y < FLOOR - 2 else 3
        for x in range(MIDDLE - half, MIDDLE + half):
            figure.put(x, y, wood[1 if x < MIDDLE - 1 else 2 if x < MIDDLE + 1 else 3])
    figure.rect(MIDDLE - 2, FLOOR - 9, 4, 3, wood[3])
    for x, height, r in puffs:
        puff(figure, palette["leaf"], MIDDLE + x, FLOOR - height, r)
    leaves(figure, palette["leaf"], seed, 12, (MIDDLE - 10, FLOOR - 29, MIDDLE + 9, FLOOR - 8))
    return stand(figure, 8)


def pine(palette, height):
    figure, ramp, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["pine"], palette["wood"]
    for y in range(FLOOR - 5, FLOOR):
        for x in range(MIDDLE - 2, MIDDLE + 2):
            figure.put(x, y, wood[1 if x < MIDDLE - 1 else 2 if x < MIDDLE + 1 else 3])
    tiers, top = 4, FLOOR - height + 1
    step = (height - 11) / tiers
    for tier in reversed(range(tiers)):
        size = round(step) + 6
        for j in range(size):
            half = min(10.5, 1.0 + tier * 1.2 + j * (0.5 + 0.08 * tier))
            y = top + round(tier * step) + j
            for x in range(PROP_WIDTH):
                dx = x + 0.5 - MIDDLE
                if abs(dx) > half or y >= FLOOR - 3 or (j == size - 1 and (x + tier) % 3 == 0):
                    continue
                side = dx / half
                i = 0 if side < -0.45 and j > 1 else 1 if side < 0.2 else 2
                figure.put(x, y, ramp[min(3, i + (j >= size - 3))])
    return stand(figure, 8)


def bush(palette, puffs, seed, berries=()):
    figure = Canvas(PROP_WIDTH, PROP_HEIGHT)
    for x, height, r in puffs:
        puff(figure, palette["leaf"], MIDDLE + x, FLOOR - height, r)
    leaves(figure, palette["leaf"], seed, 6, (MIDDLE - 9, FLOOR - 13, MIDDLE + 8, FLOOR - 3))
    for x, height in berries:
        figure.put(MIDDLE + x, FLOOR - height, palette["red"][1])
        figure.put(MIDDLE + x, FLOOR - height - 1, palette["red"][0])
    # What went under the floor is cut: the shadow has room there.
    figure.rows[FLOOR:] = [[None] * PROP_WIDTH for _ in range(PROP_HEIGHT - FLOOR)]
    return stand(figure, 9, 2.5)


# What is painted on the signs: 3x5 pixels, only the letters they use.
SIGN_LETTERS = {
    "A": ("###", "#.#", "###", "#.#", "#.#"), "C": ("###", "#..", "#..", "#..", "###"),
    "D": ("##.", "#.#", "#.#", "#.#", "##."), "E": ("###", "#..", "##.", "#..", "###"),
    "F": ("###", "#..", "##.", "#..", "#.."), "G": ("###", "#..", "#.#", "#.#", "###"),
    "H": ("#.#", "#.#", "###", "#.#", "#.#"), "L": ("#..", "#..", "#..", "#..", "###"),
    "N": ("##.", "#.#", "#.#", "#.#", "#.#"), "O": ("###", "#.#", "#.#", "#.#", "###"),
    "P": ("###", "#.#", "###", "#..", "#.."), "R": ("##.", "#.#", "##.", "#.#", "#.#"),
    "S": ("###", "#..", "###", "..#", "###"),
}


def letters(c, text, x, y, color):
    for letter in text:
        for j, row in enumerate(SIGN_LETTERS[letter]):
            for i, key in enumerate(row):
                if key == "#":
                    c.put(x + i, y + j, color)
        x += 4


def sign(c, palette, x, y, width, height, ramp="cream"):
    """A board in its frame, to be painted on: its face begins a pixel inside."""
    c.rect(x, y, width, height, palette["wood"][3])
    c.rect(x + 1, y + 1, width - 2, height - 2, palette[ramp][1])
    c.rect(x + 1, y + 1, width - 2, 1, palette[ramp][0])
    c.rect(x + 1, y + height - 2, width - 2, 1, palette[ramp][2])


def small_carrot(c, palette, x, y):
    c.rect(x + 1, y, 1, 2, palette["leaf"][1])
    c.put(x, y, palette["leaf"][1])
    c.put(x + 2, y, palette["leaf"][1])
    c.rect(x, y + 2, 3, 2, palette["orange"][1])
    c.rect(x + 1, y + 4, 1, 2, palette["orange"][2])


def small_tulip(c, palette, x, y):
    c.rect(x, y, 3, 3, palette["red"][1])
    c.put(x + 1, y, palette["red"][0])
    c.rect(x + 1, y + 3, 1, 3, palette["leaf"][2])
    c.put(x, y + 4, palette["leaf"][1])


def weathered(c, palette):
    """What years outdoors leave of the colors, on the whole canvas: gray wood, washed-out paint."""
    for row in c.rows:
        for x, color in enumerate(row):
            if color is not None:
                gray = round(sum(color[:3]) / 3)
                row[x] = mix(mix(color, (gray, gray, gray), 0.6), palette["stone"][3], 0.22)


def tall_grass(c, palette, x, floor, heights):
    """Blades side by side from `x`, each as high as its number: 0 leaves a gap."""
    for i, height in enumerate(heights):
        for j in range(height):
            c.put(x + i, floor - 1 - j, palette["leaf"][3 if j == 0 else 2 if j < height - 2 else 1])


def stall(palette, closed=False, abandoned=False):
    """Three cells wide, its sign over the awning. Its shelves are empty: the game draws what is on
    them. Closed, the awning is rolled up and boards cover them. Abandoned, which is closed too, it
    has lost its colors and half a board, and the weeds have grown up to the counter."""
    width, height = 48, 38
    c, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"]
    left, top = MIDDLE - width // 2, FLOOR - height
    for x in (2, 44):
        c.rect(left + x, top + 10, 2, 26, wood[1])
        c.rect(left + x + 1, top + 10, 1, 26, wood[3])
    c.rect(left + 4, top + 12, 40, 14, wood[3])
    c.rect(left + 4, top + 12, 40, 5, mix(wood[3], palette["dark"][3], 0.4))
    c.rect(left + 4, top + 19, 40, 1, wood[2])
    for x in range(width):
        ramp = palette["cream" if x // 6 % 2 else "red"]
        if closed:
            for y in range(1 if x in (0, width - 1) else 0, 5 if x in (0, width - 1) else 6):
                c.put(left + x, top + 5 + y, ramp[(0, 1, 1, 2, 2, 3)[y]])
            continue
        for y in range(1 if x in (0, width - 1) else 0, 13):
            c.put(left + x, top + y, ramp[0 if y < 3 else 1 if y < 10 else 2])
        if x % 6 not in (0, 5):
            c.put(left + x, top + 13, ramp[2])
        if x % 6 in (2, 3):
            c.put(left + x, top + 14, ramp[2])
    # Nailed by hand: no two begin and end at the same place.
    for y, start, end in ((12, 3, 47), (17, 1, 26 if abandoned else 45)) if closed else ():
        c.rect(left + start, top + y, end - start, 4, wood[1])
        c.rect(left + start, top + y, end - start, 1, wood[0])
        c.rect(left + start, top + y + 3, end - start, 1, wood[2])
        for x in (4, 43):
            if x < end:
                c.put(left + x, top + y + 1, palette["stone"][3])
    c.rect(left, top + 23, width, 15, wood[1])
    c.rect(left, top + 23, width, 2, wood[0])
    c.rect(left, top + 25, width, 1, wood[3])
    for x in range(7, width, 8):
        c.rect(left + x, top + 26, 1, 12, wood[2])
    c.rect(left, top + 36, width, 2, wood[2])
    # The sign, as high as the awning lets it: closed, on longer posts.
    for x in (12, 34):
        c.rect(left + x, top - 3, 2, 8 if closed else 3, wood[2])
    sign(c, palette, left + 6, top - 12, 36, 10)
    small_carrot(c, palette, left + 8, top - 10)
    letters(c, "FRESH", left + 14, top - 10, wood[3])
    small_tulip(c, palette, left + 37, top - 10)
    # Hung on the counter, on the right: who works at the stall covers only part of it.
    words = "CLOSED" if closed else "OPEN"
    board = 4 * len(words) + 3
    sign(c, palette, left + 46 - board, top + 27, board, 9)
    letters(c, words, left + 48 - board, top + 29, palette["red" if closed else "leaf"][2])
    if abandoned:
        weathered(c, palette)
        tall_grass(c, palette, left, FLOOR, (4, 7, 10, 6, 9, 5, 3, 0, 0, 3, 6, 4, 0, 2, 5, 8, 5, 3))
        tall_grass(c, palette, left + 25, FLOOR, (2, 4, 3, 0, 0, 0, 3, 6, 4, 2, 0, 4, 7, 5, 9, 12,
                                                  8, 10, 6, 11, 7, 5, 3))
    return stand(c, 26, 2.5)


def well(palette):
    width, height = 22, 32
    c, wood, red = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"], palette["red"]
    stone, water = palette["stone"], palette["water"]
    left, top = MIDDLE - width // 2, FLOOR - height
    for x in (3, 17):
        c.rect(left + x, top + 8, 2, 14, wood[1])
        c.rect(left + x + 1, top + 8, 1, 14, wood[3])
    for j in range(9):
        for x in range(8 - j, 14 + j):
            c.put(left + x, top + j, red[1 if j % 3 else 2 if (x + j) % 4 else 3])
        c.put(left + 8 - j, top + j, red[0])
    c.rect(left, top + 8, width, 1, red[3])
    c.rect(left + 5, top + 11, 12, 1, wood[0])
    c.rect(left + 10, top + 12, 1, 4, palette["cream"][2])
    for y in range(16, height):
        for x in range(1, 21):
            dx = (x + 0.5 - 11) / 10
            rim = ((y + 0.5 - 20) / 4) ** 2 + dx * dx
            if rim <= 0.62:
                color = water[1 if y < 20 else 2]
            elif rim <= 1:
                color = stone[0]
            elif abs(dx) <= 1 and 20 <= y <= 27 + 4 * math.sqrt(1 - dx * dx):
                row = (y - 20) // 3
                seam = (y - 20) % 3 == 2 or (x + row * 3) % 6 == 0
                color = stone[3 if seam else 1 if dx < 0.25 else 2]
            else:
                continue
            c.put(left + x, top + y, color)
    c.rect(left + 6, top + 19, 2, 1, water[0])
    c.rect(left + 9, top + 15, 4, 3, wood[2])
    c.rect(left + 9, top + 15, 1, 3, wood[0])
    return stand(c, 12)


def barn(palette):
    """Three cells wide, five deep."""
    c, wood, red = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"], palette["red"]
    cream = palette["cream"]
    left, top = MIDDLE - 23, FLOOR - 72
    # The roof seen from above, then the front: a wall that ends in a point.
    for y in range(0, 50):
        rise = max(0, 14 - y)
        for x in range(rise, 46 - rise):
            tile = (y + (x // 4 % 2)) % 5
            side = 0 if x < 23 else 1
            c.put(left + x, top + y, wood[min(3, side + (2 if tile == 0 else 1))])
    c.rect(left + 22, top + 2, 2, 28, wood[0])
    for y in range(28, 72):
        half = min(21, 2 + (y - 28) * 1.15)
        for x in range(46):
            dx = x + 0.5 - 23
            if abs(dx) <= half:
                plank = (x + 1) % 5 == 0
                c.put(left + x, top + y, red[2 if plank else 1])
    for j in range(20):
        half = 2 + j * 1.15
        for thick in range(3):
            for x in (23 - half - thick, 22 + half + thick):
                c.put(left + round(x), top + 28 + j, cream[1 if thick < 2 else 2])
    c.rect(left + 2, top + 47, 42, 2, cream[1])
    c.rect(left + 2, top + 49, 42, 1, red[3])
    c.rect(left + 18, top + 36, 10, 8, cream[1])
    c.rect(left + 19, top + 37, 8, 6, mix(wood[3], palette["dark"][3], 0.4))
    c.rect(left + 12, top + 52, 22, 20, cream[1])
    for x0 in (13, 23):
        c.rect(left + x0, top + 53, 10, 19, red[2])
        for j in range(19):
            x = round(j * 9 / 18)
            c.put(left + x0 + x, top + 53 + j, cream[1])
            c.put(left + x0 + 9 - x, top + 53 + j, cream[1])
        c.rect(left + x0, top + 62, 10, 1, cream[1])
    c.rect(left + 22, top + 53, 2, 19, cream[2])
    return stand(c, 25)


def crate(palette):
    c, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"]
    left, top = MIDDLE - 7, FLOOR - 13
    c.rect(left, top, 14, 13, wood[1])
    c.rect(left, top, 14, 3, wood[0])
    c.rect(left, top + 3, 14, 1, wood[3])
    c.rect(left, top + 8, 14, 1, wood[2])
    c.rect(left, top + 12, 14, 1, wood[2])
    for x in (0, 12):
        c.rect(left + x, top + 4, 2, 9, wood[0 if x == 0 else 2])
    for x, y in ((0, 5), (12, 5), (0, 10), (12, 10)):
        c.put(left + x + 1, top + y, wood[3])
    return stand(c, 8, 2.5)


def hay(palette):
    c, ramp = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["hay"]
    left, top = MIDDLE - 7, FLOOR - 13
    rnd = random.Random(4)
    for y in range(13):
        for x in range(14):
            if (x in (0, 13)) and y in (0, 12):
                continue
            straw = rnd.random()
            i = 0 if y < 4 else 1
            c.put(left + x, top + y, ramp[i + (straw < 0.22) - (straw > 0.9 and i > 0)])
    c.rect(left, top + 4, 14, 1, ramp[2])
    for x in (3, 10):
        c.rect(left + x, top, 1, 13, palette["red"][2])
    c.rect(left + 1, top + 12, 12, 1, ramp[3])
    return stand(c, 8, 2.5)


def barrel(palette):
    c, wood, stone = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"], palette["stone"]
    top = FLOOR - 16
    for y in range(16):
        half = 5 if y in (0, 1, 14, 15) else 6
        for x in range(-half, half):
            i = 0 if x < -half + 2 else 1 if x < 1 else 2 if x < half - 2 else 3
            c.put(MIDDLE + x, top + y, stone[min(3, i + 1)] if y in (5, 12) else wood[i])
    for x in range(-5, 5):
        for y in range(0, 4):
            if ((x + 0.5) / 5) ** 2 + ((y - 1.5) / 2) ** 2 <= 1:
                c.put(MIDDLE + x, top + y, palette["water"][1 if y < 2 else 2])
    return stand(c, 7, 2.5)


def rocks(palette):
    c, ramp = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["stone"]
    for x, height, r in ((3, 5, 5), (-4, 3, 3.6)):
        puff(c, ramp, MIDDLE + x, FLOOR - height, r)
    c.rows[FLOOR:] = [[None] * PROP_WIDTH for _ in range(PROP_HEIGHT - FLOOR)]
    c.rect(MIDDLE + 1, FLOOR - 2, 3, 1, palette["leaf"][2])
    c.put(MIDDLE + 2, FLOOR - 3, palette["leaf"][1])
    return stand(c, 9, 2.5)


def shop(palette):
    """Three cells wide: a house with a counter under an awning, seeds and tools in its window."""
    width, height = 46, 52
    c, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"]
    roof, cream, leaf = palette["denim"], palette["cream"], palette["leaf"]
    left, top = MIDDLE - width // 2, FLOOR - height
    c.rect(left + 34, top - 2, 6, 9, palette["stone"][1])
    c.rect(left + 34, top - 2, 6, 2, palette["stone"][0])
    c.rect(left + 38, top, 2, 7, palette["stone"][2])
    for y in range(20):
        rise = max(0, 6 - y // 2)
        for x in range(rise, width - rise):
            tile = (y + (x // 4 % 2) * 2) % 5
            c.put(left + x, top + y, roof[0 if y == 0 else 3 if tile == 4 else 1 if tile < 2 else 2])
    c.rect(left, top + 20, width, 1, roof[3])
    # The wall, its corners and its foot of wood.
    c.rect(left + 2, top + 21, width - 4, height - 21, cream[1])
    c.rect(left + 2, top + 21, width - 4, 1, cream[3])
    for x in (2, width - 4):
        c.rect(left + x, top + 21, 2, height - 21, wood[1])
    c.rect(left + 2, top + height - 3, width - 4, 3, wood[2])
    # The door, on the right.
    c.rect(left + 32, top + 30, 9, 22, wood[3])
    c.rect(left + 33, top + 31, 7, 21, wood[1])
    c.rect(left + 34, top + 32, 5, 6, palette["water"][1])
    c.rect(left + 34, top + 32, 5, 1, palette["water"][0])
    c.put(left + 34, top + 43, palette["hat"][1])
    # The window: a plant, a packet, a can on the counter.
    c.rect(left + 6, top + 31, 24, 13, wood[3])
    c.rect(left + 7, top + 32, 22, 11, mix(wood[3], palette["dark"][3], 0.4))
    c.rect(left + 5, top + 43, 26, 3, wood[0])
    c.rect(left + 5, top + 45, 26, 1, wood[2])
    for x, y in ((9, 38), (10, 37), (11, 39), (12, 37), (13, 38), (11, 38)):
        c.put(left + x, top + y, leaf[0 if y == 37 else 1])
    c.rect(left + 9, top + 40, 5, 3, palette["orange"][2])
    c.rect(left + 16, top + 37, 5, 6, cream[0])
    c.rect(left + 16, top + 37, 5, 1, palette["red"][1])
    c.rect(left + 18, top + 40, 1, 2, palette["orange"][1])
    c.rect(left + 23, top + 39, 5, 4, palette["denim"][1])
    c.rect(left + 24, top + 37, 3, 1, palette["denim"][0])
    c.rect(left + 23, top + 38, 1, 1, palette["denim"][0])
    c.rect(left + 27, top + 38, 1, 1, palette["denim"][0])
    for x in range(28):
        ramp = cream if x // 4 % 2 else leaf
        for y in range(7):
            c.put(left + 4 + x, top + 26 + y, ramp[0 if y < 2 else 1 if y < 5 else 2])
        if x % 4 in (1, 2):
            c.put(left + 4 + x, top + 33, ramp[2])
    # The sign on the roof, a sprout beside the words.
    sign(c, palette, left + 4, top + 4, 38, 16)
    letters(c, "GARDEN", left + 16, top + 6, leaf[3])
    letters(c, "SHOP", left + 20, top + 13, leaf[3])
    c.rect(left + 9, top + 10, 2, 7, leaf[2])
    for x, y in ((6, 8), (7, 8), (7, 9), (8, 9), (8, 10), (13, 8), (12, 8), (12, 9), (11, 9),
                 (11, 10)):
        c.put(left + x, top + y, leaf[1])
    # Flowers at the foot of the window.
    c.rect(left + 6, top + 47, 24, 3, wood[1])
    c.rect(left + 6, top + 49, 24, 1, wood[2])
    for x in range(24):
        c.put(left + 6 + x, top + 46, leaf[1 if x % 3 else 2])
        if x % 4 == 1:
            c.put(left + 6 + x, top + 45, palette[("red", "hat", "cream")[x // 4 % 3]][1])
    return stand(c, 25, 2.5)


def signpost(palette, leftward=False):
    """By the road, the way to the shop; turned the other way, its words are not mirrored."""
    c, wood = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"]
    top = FLOOR - 24
    c.rect(MIDDLE - 1, top, 2, 24, wood[1])
    c.rect(MIDDLE, top, 1, 24, wood[3])
    for y in range(9):
        point = min(y, 8 - y)
        for x in range(-10, 9 + point):
            at = MIDDLE - 1 - x if leftward else MIDDLE + x
            c.put(at, top + 2 + y, wood[0 if y == 0 else 2 if y == 8 else 1])
    letters(c, "SHOP", MIDDLE - (9 if leftward else 8), top + 4, palette["cream"][0])
    for x in (-3, 2):
        c.rect(MIDDLE + x, FLOOR - 2, 1, 2, palette["leaf"][1])
    return stand(c, 6, 2)


def easel(palette):
    """A blackboard on its legs, before the shop: what is sold, in chalk."""
    c, wood, slate = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["wood"], palette["dark"]
    left, top = MIDDLE - 7, FLOOR - 18
    for x in (1, 11):
        c.rect(left + x, top + 14, 2, 4, wood[2])
    c.rect(left, top, 14, 15, wood[1])
    c.rect(left, top, 14, 1, wood[0])
    c.rect(left + 1, top + 1, 12, 13, slate[2])
    small_carrot(c, palette, left + 2, top + 3)
    small_tulip(c, palette, left + 9, top + 3)
    chalk = palette["cream"][1]
    c.rect(left + 6, top + 4, 2, 1, chalk)
    c.rect(left + 6, top + 6, 2, 1, chalk)
    c.rect(left + 3, top + 11, 8, 1, chalk)
    return stand(c, 8, 2)


def mushrooms(palette):
    c, red, cream = Canvas(PROP_WIDTH, PROP_HEIGHT), palette["red"], palette["cream"]
    for x, height, r in ((2, 9, 4), (-4, 5, 3)):
        c.rect(MIDDLE + x - 1, FLOOR - height + 2, 3, height - 2, cream[1])
        c.rect(MIDDLE + x + 1, FLOOR - height + 2, 1, height - 2, cream[3])
        for j in range(r):
            half = (2, 3, 4, 4)[j] if r == 4 else (1, 2, 3)[j]
            c.rect(MIDDLE + x - half, FLOOR - height - 1 + j, half * 2 + 1, 1,
                   red[1 if j < r - 1 else 2])
        c.put(MIDDLE + x - 1, FLOOR - height, cream[0])
        c.put(MIDDLE + x + 2, FLOOR - height + 1, cream[0])
    return stand(c, 7, 2.5)


def props(palette):
    """Every prop, in the order of seedling_prop."""
    return {
        "tree_1": tree(palette, ((-5, 14, 5.5), (5, 14, 5.5), (0, 13, 6), (-5, 20, 5.5),
                                 (5, 20, 5.5), (0, 24, 6)), 1),
        "tree_2": tree(palette, ((6, 15, 5.5), (-5, 13, 5), (0, 14, 6), (5, 22, 5.5),
                                 (-4, 20, 6), (1, 25, 5)), 2),
        "pine": pine(palette, 34),
        "bush": bush(palette, ((-6, 5, 4.6), (6, 5, 4.6), (0, 6, 5.4), (-1, 9, 4.6)), 3,
                     ((-5, 7), (2, 10), (6, 5), (-1, 4))),
        "hedge": bush(palette, ((-5, 6, 5.4), (6, 5, 5.2), (0, 5, 5.4), (1, 9, 5.4)), 5),
        "stall": stall(palette),
        "well": well(palette),
        "barn": barn(palette),
        "crate": crate(palette),
        "hay": hay(palette),
        "barrel": barrel(palette),
        "rocks": rocks(palette),
        "mushrooms": mushrooms(palette),
        "stall_closed": stall(palette, closed=True),
        "shop": shop(palette),
        "signpost": signpost(palette),
        "signpost_left": signpost(palette, leftward=True),
        "easel": easel(palette),
        "stall_abandoned": stall(palette, closed=True, abandoned=True),
    }
