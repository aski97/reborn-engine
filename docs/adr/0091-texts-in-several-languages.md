# 0091 — Texts in several languages: a module, a JSON file for each

- **Status:** Accepted
- **Date:** 2026-12-30

## Context
Seedling is to be played in English and in Italian. Its texts are in the code, many composed with
`rb_string_format`: "Shelves for %u, and a customer every %g seconds, who buys up to %u." Replacing the
words is not enough:
- **The order of the values** changes with the language, and `printf` takes them in the order they are
  passed. A format read from a file is not checked by the compiler either: a `%s` where a number was
  passed can crash the game.
- **Plurals** follow each language's rules: English and Italian have two forms, Japanese one, Russian
  more.
- **Sentences made of pieces** ("buy" and a name) break on articles and genders.
- **Numbers:** 7.5 is written 7,5 in Italian.

We translate, for now; a team that does it by trade may come later, with programs of its own. The keys
and the files are then what is hard to change.

## Options
**A. Where it lives**
1. A module, `modules/localization/` — an ordinary game does without it (Blink, Orbit), no part of the
   engine needs it: `ui` and `text` are given strings already composed.
2. In `text` — nothing to link; in every game what one uses.

**B. Where the texts are**
1. Tables in C, an array for each language — nothing to read or to miss; who translates must compile.
2. A JSON file for each language, by keys — the parser is there; a file can be sent to who translates.
3. gettext's `.po` files, whose key is the English text — many editors; a new parser, and an English
   text corrected loses its translations.
4. MessageFormat 2 or Fluent — genders, cases, any selection inside the text; a language to parse, for
   some tens of sentences.

**C. The key in the code**
1. A string, `"shop.title"` — a new text is a line in each file; a misspelled key is found when it is
   shown.
2. An `enum` with a table of names — the compiler finds it; each text is declared in two more places.

**D. The values inside a text**
1. By name, `{count}`, from an array of names and values — any order, some left out; a parser of ours,
   small.
2. By position, `{0}` — shorter; who translates does not know what it stands for.

**E. The languages in memory**
1. All, from the start — a few KB each; changing is immediate, and a text already taken stays valid.
2. Only the one in use — less memory; every text kept by the game breaks at a change.

**F. The first language**
1. The system's, if the game has it; then the player's choice — what players expect; tests must say
   which they want.
2. Always English — the same everywhere; the Italian player has to find the settings page first.

## Decision
**A1, B2, C1, D1, E1, F1.**

`assets/texts/it.json`:
```json
{
    "shop.title": "Il negozio",
    "stall.sold": { "one": "{count} pezzo venduto", "other": "{count} pezzi venduti" }
}
```
```c
rb_string title = rb_localization_get(texts, RB_STRING("shop.title"));

rb_localization_arg args[] = {{.name = RB_STRING("count"), .number = sold}};
rb_string line = rb_localization_format(texts, frame, RB_STRING("stall.sold"), args, 1);
```
- **Keys** are flat and say where the text is, not what it says: they stay when the English changes.
- **A text is a whole sentence.** A name goes inside it only where every language can take it as it is.
- **Plurals:** an object whose keys are the categories of Unicode's CLDR (`zero`, `one`, `two`, `few`,
  `many`, `other`), `other` always there. The value named `count` chooses, by the language's rule. A
  sentence with two counted things waits for its user.
- **A language's rules**, its plural and its decimal mark, are a table in the module: English and
  Italian now. A language that is not in it is refused. Italian's `many`, for whole millions, is left
  out.
- **What is missing:** a text not in the language is shown in the first one the game lists, its
  reference; not there either, its key is shown. Logged once each. A translation's file that cannot be
  read leaves its language out; the reference's fails the load.
- **Notes for who translates** are in the reference's file, under the key with a `@` in front:
  `"@stall.open": "The button that opens the stall: a verb"`. The game ignores them.
- **`rb_localization_check`** compares each language with the reference: keys missing or too many,
  values with other names, plural forms missing, a language that could not be read. A game calls it
  in a test.
- **A value not given** leaves its `{name}` as it is written, to be seen, and is logged once.
- **Numbers** have two decimals at the most, none if whole; the plural follows the number as it is
  written.
- **The interface**, in `<reborn/localization/localization.h>`:

| Function | What |
|---|---|
| `rb_localization_load`, `rb_localization_destroy` | The languages the game lists, from a folder of its assets; the first is the reference |
| `rb_localization_set_language`, `rb_localization_get_language` | The one in use, by its code (`it`). The system's `it-IT` finds `it` |
| `rb_localization_get` | A text as it is written, valid until the destroy |
| `rb_localization_format` | A text with its values, in an arena |
| `rb_localization_check` | How many differences there are, each logged |

- **In the engine**, as a game in one language may want them too:
  - The letters beyond ASCII of a font from an image
    ([ADR 0092](0092-the-characters-of-a-font-from-an-image.md)).
  - The system's language, among the system's services in `core`
    ([ADR 0059](0059-os-services-and-native-handles.md)).
- **The game's:** which languages, the texts, the row on the settings page, the choice kept in
  `settings.json`.
- **Never translated:** the log, the commands, the names in their replies and those of the widgets. A
  reply that tells what is on screen has it as the player reads it.

## Consequences
- What a game calls a thing (`carrot`, in commands, files and widgets) and what it shows are two texts.
  Seedling's `seedling_plant_name` and the like were both: they stay as the first, the second
  comes from the files.
- The format of the files is known to the module alone. For a team that works on `.po` files or on a
  platform of its own, a script converts them; the keys and the code stay.
- A replay and a test choose their language: the system's would change their images from a PC to
  another.
- Words painted in images are not reached: Seedling's signs (`FRESH`, `OPEN`, `CLOSED`, `GARDEN`,
  `SHOP`) stay in English in every language.
- A translation is often longer: rows and buttons are tried in every language.
- Languages written from right to left, or with thousands of characters, need work in `text` first.
