# 0092 — The characters of a font from an image: listed in the order of their cells

- **Status:** Accepted
- **Date:** 2026-12-30

## Context
A font from an image has ASCII alone, in a grid of 16 columns and 6 rows
([ADR 0087](0087-a-font-from-an-image.md)). Seedling is to be played in Italian too
([ADR 0091](0091-texts-in-several-languages.md)), which needs `à è é ì ò ù` and their capitals. Text is
decoded from UTF-8 already: `è` becomes its codepoint, 232, and the font has no glyph for it.

An image holds pixels: which character a cell is has to come from somewhere else.

## Options
**A. Where it comes from**
1. A list of all the characters, in the order of the cells — one rule for any font, one of digits
   alone too; ASCII to be written each time, unless the engine gives it a name.
2. A list of those after ASCII, whose 6 rows stay as they are — short to write; two rules, the missing
   glyph in the middle of the image, and no font without ASCII.
3. A fixed block of Unicode after ASCII (Latin-1, 96 cells) — nothing to list; most cells empty, and
   Polish still out.
4. A file beside the image, with each character's code and place, as BMFont's — right for a font
   that a program exports; ours is drawn by hand, on a grid that says the place by itself.

**B. A list and a drawing that do not agree**
1. Refused, where it can be told — each letter after the difference would be another.
2. Drawn as it comes.

## Decision
**A1, B1.**
```c
&(rb_asset_font_desc){.characters = RB_STRING(RB_FONT_ASCII "àèéìòùÀÈÉÌÒÙ"), .baseline = 8, ...}
```
- **`RB_FONT_ASCII`** is a literal: C joins two written one after the other.
- **Empty** is ASCII: the images made so far stay good.
- **After the last character** comes the glyph for what is missing, then nothing. The rows are as many
  as it takes.
- **Refused, with the reason:** a character listed twice, a list that is not UTF-8, a size that is not
  that of its rows, the missing glyph's cell empty, something drawn after it. The last two find a
  character too many or too few in either, when the rows are the same.
- **At most 255** (`RB_FONT_MAX_CHARACTERS`): the alphabets with accents, not Chinese or Japanese, which
  need glyphs made as they are asked for.
- **Inside,** a font keeps its codepoints sorted and searches them by halves, for every source.
- **The engine's own font** stays ASCII: its tools and the games that use it are in English.

## Consequences
- A font may have no space: it is then a missing character, as any other.
- Seedling's list is written by the script that makes its image, from the same file: they cannot
  differ. Its capitals with an accent are a row shorter than the others, so that no line of the
  interface gets taller.
- A TrueType font says by itself which characters it has: it will have no such list.
