# SPDX-FileCopyrightText: 2026 Vittorio Belardo
# SPDX-License-Identifier: MIT
"""Pixels: a canvas to draw on, the palette, PNG and ICO files. No library but Python's own."""
import struct
import zlib

OUTLINE = (46, 26, 36)  # what the outlines tend to
SHADOW = (38, 48, 62, 84)


def mix(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3)) + (255,)


def read_palette(path):
    """Four colors a material, from the light to the dark."""
    palette = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        words = line.split(";")[0].split()
        if words:
            palette[words[0]] = [(*bytes.fromhex(word), 255) for word in words[1:]]
    return palette


class Canvas:
    """Pixels as (r, g, b, a), None where there is nothing."""

    def __init__(self, width, height, fill=None):
        self.width, self.height = width, height
        self.rows = [[fill] * width for _ in range(height)]

    def get(self, x, y):
        inside = 0 <= x < self.width and 0 <= y < self.height
        return self.rows[y][x] if inside else None

    def put(self, x, y, color):
        if color is not None and 0 <= x < self.width and 0 <= y < self.height:
            self.rows[y][x] = color

    def rect(self, x, y, width, height, color):
        for j in range(y, y + height):
            for i in range(x, x + width):
                self.put(i, j, color)

    def blit(self, other, x, y):
        for j in range(other.height):
            for i in range(other.width):
                self.put(x + i, y + j, other.rows[j][i])

    def crop(self, x, y, width, height):
        out = Canvas(width, height)
        out.blit(self, -x, -y)
        return out

    def outlined(self):
        """With a pixel around the figure: the darkest color it touches, darker still."""
        out = self.crop(0, 0, self.width, self.height)
        for y in range(self.height):
            for x in range(self.width):
                if self.get(x, y) is None:
                    near = [self.get(x + i, y + j) for i, j in ((0, 1), (1, 0), (-1, 0), (0, -1))]
                    near = [color for color in near if color is not None]
                    if near:
                        out.put(x, y, mix(min(near, key=lambda c: sum(c[:3])), OUTLINE, 0.62))
        return out

    def shadowed(self, center_x, center_y, half_width, half_height):
        """With an oval shadow on the ground, under the figure."""
        out = Canvas(self.width, self.height)
        for y in range(self.height):
            for x in range(self.width):
                dx, dy = (x + 0.5 - center_x) / half_width, (y + 0.5 - center_y) / half_height
                if dx * dx + dy * dy <= 1:
                    out.put(x, y, SHADOW)
        out.blit(self, 0, 0)
        return out

    def png(self):
        raw = b"".join(b"\0" + b"".join(bytes(color or (0, 0, 0, 0)) for color in row)
                       for row in self.rows)

        def chunk(name, data):
            return (struct.pack(">I", len(data)) + name + data +
                    struct.pack(">I", zlib.crc32(name + data)))

        head = struct.pack(">IIBBBBB", self.width, self.height, 8, 6, 0, 0, 0)
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))

    def resized(self, size):
        """Square, to any size: each pixel the average of what it covers, its edges sharp when the
        size is a multiple."""
        out = Canvas(size, size)
        if size % self.width == 0 and self.width == self.height:
            times = size // self.width
            out.rows = [[color for color in row for _ in range(times)]
                        for row in self.rows for _ in range(times)]
            return out
        for y in range(size):
            for x in range(size):
                total, weight = [0.0] * 4, 0.0
                x0, x1 = x * self.width / size, (x + 1) * self.width / size
                y0, y1 = y * self.height / size, (y + 1) * self.height / size
                for j in range(int(y0), min(self.height, int(y1) + 1)):
                    for i in range(int(x0), min(self.width, int(x1) + 1)):
                        part = (min(x1, i + 1) - max(x0, i)) * (min(y1, j + 1) - max(y0, j))
                        color = self.get(i, j) or (0, 0, 0, 0)
                        weight += part
                        total[3] += part * color[3]
                        for k in range(3):
                            total[k] += part * color[3] * color[k]
                if total[3] > 0:
                    out.put(x, y, tuple(round(total[k] / total[3]) for k in range(3)) +
                            (round(total[3] / weight),))
        return out


def ico(picture, sizes):
    """Bitmaps for the small sizes, a PNG at 256: what every Windows reads."""
    images = []
    for size in sizes:
        image = picture.resized(size)
        if size >= 256:
            images.append(image.png())
            continue
        pixels = b"".join(bytes((c[2], c[1], c[0], c[3])) if c else b"\0\0\0\0"
                          for row in reversed(image.rows) for c in row)
        mask = bytes((size + 31) // 32 * 4 * size)
        images.append(struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0,
                                  len(pixels) + len(mask), 0, 0, 0, 0) + pixels + mask)
    out, at = struct.pack("<HHH", 0, 1, len(images)), 6 + 16 * len(images)
    for size, data in zip(sizes, images):
        out += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), at)
        at += len(data)
    return out + b"".join(images)
