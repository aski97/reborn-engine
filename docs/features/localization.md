# Localization

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.5.0 (2026-12-30) |
| **Code** | the module `modules/localization/`: `include/reborn/localization/localization.h`, `src/`; in the engine, `engine/include/reborn/core/system.h` |
| **ADRs** | [0091](../adr/0091-texts-in-several-languages.md), [0092](../adr/0092-the-characters-of-a-font-from-an-image.md), [0093](../adr/0093-the-systems-language.md) |

## Summary
A game's texts in several languages, outside the code: a file for each language, a key for each text.
The plurals and the numbers follow the language's rules. A module: a game in one language writes its
texts where it draws them.

## API
`assets/texts/en.json`, and the same keys in `it.json`:
```json
{
    "shop.title": "The shop",
    "@shop.title": "A note for who translates: the sign over the door",
    "stall.sold": { "one": "{count} piece sold", "other": "{count} pieces sold" }
}
```
```cmake
target_link_libraries(my_game PRIVATE Reborn::Localization)
```
```c
static const rb_string LANGUAGES[] = {RB_STRING("en"), RB_STRING("it")};
rb_localization *texts = rb_localization_load(&(rb_localization_desc){
    .folder = RB_STRING("texts"), .languages = LANGUAGES,
    .language_count = RB_ARRAY_COUNT(LANGUAGES)});
if (texts == NULL) { return false; }                      /* the log says why */

/* The first of the player's languages that the game has. */
char name[RB_SYSTEM_LANGUAGE_MAX];
for (u32 i = 0;; ++i) {
    rb_string language = rb_system_get_language(i, name, sizeof(name));
    if (language.length == 0 || rb_localization_set_language(texts, language)) { break; }
}

rb_string           title = rb_localization_get(texts, RB_STRING("shop.title"));
rb_localization_arg args[] = {{.name = RB_STRING("count"), .number = sold}};
rb_string line = rb_localization_format(texts, rb_app_get_frame_arena(app),
                                        RB_STRING("stall.sold"), args, 1);
```

## Spec
- **A key** says where the text is, not what it says: it stays when the words change. **A text** is a
  whole sentence: one made of pieces breaks on another language's order and genders.
- **Values:** `{name}` stands for one the game gives, a text or a number. One not given stays as it is
  written, to be seen, and is logged once.
- **Plurals:** an object with a text for each of Unicode's categories the language has, `other`
  always. The value named `count` chooses.
- **Numbers** are written as the language does, with two decimals at most: 7.5 in English, 7,5 in
  Italian.
- **Languages known:** English (`en`) and Italian (`it`). Another needs its rules in the module.
- **The first language listed is the reference:** a text missing in another comes from it; one missing
  there too shows its key. Each is logged once. A translation that cannot be read is left out; without
  the reference the load fails.
- **Changing language** is immediate. The texts already asked for stay valid, in the old one.
- **`rb_localization_check`** compares every language with the reference (keys, names of the values,
  plurals) and counts the differences: a line in a game's test, and no translation is forgotten.
- **The system's languages:** `rb_system_get_language`, from the one preferred; `it-IT` finds `it`. It
  asks the system each time: for the start, not for each frame.
- **Letters with accents** need a font that has them: `rb_asset_font_desc.characters`
  ([font.md](font.md)); the engine's own is ASCII.
- Not translated: the log, the commands, the names in their replies.
- **Not yet:** languages written from right to left or with thousands of characters, dates, a
  sentence with two plurals.

## Design
- `src/language.c`: a file into texts, and the table of the languages' rules (plural, decimal mark).
  `src/localization.c`: the language in use, its fallback, the composition.
- A language keeps its JSON document, whose strings are the texts, and a hash map from a key to its
  place. Memory: `RB_MEMORY_TAG_MODULE`.
- The languages of the system: `GetUserPreferredUILanguages` and the like on Windows, the
  environment's on Linux, one form for both (`core/os/`).

## History
| Version | What it brought |
|---|---|
| v0.5.0 | Texts by key, values, plurals, English and Italian; the system's languages |
