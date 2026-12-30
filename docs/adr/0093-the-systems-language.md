# 0093 — The system's language: all those the user reads, one at a time

- **Status:** Accepted
- **Date:** 2026-12-30

## Context
A game in several languages starts in the player's ([ADR 0091](0091-texts-in-several-languages.md)):
who has to look for the settings page in a language they do not read may not find it. The system knows
it already, and is to be asked by the engine, among its services in `core`
([ADR 0059](0059-os-services-and-native-handles.md)).

Both systems have more than one answer. Windows keeps apart the language it speaks, the list of those
the user chose, and the one that dates and numbers are written in. Linux has variables in the
environment, one of which, `LANGUAGE`, is a list.

## Options
**A. What the function gives**
1. The preferred language alone — the simplest; who reads German, then Italian, gets English from a
   game that has English and Italian.
2. All of them in order, one at each call — the game takes the first it has; a few lines more, and
   adding it later would change the function under its callers.

**B. Where Windows' come from**
1. `GetUserPreferredUILanguages` — one call; it gives the language Windows speaks, then Windows' own
   fallback, English as a rule: the others the user chose are not there.
2. The Windows Runtime's `GlobalizationPreferences` too — the real list; COM and a library of the
   system's more to link.
3. The registry — the same list in a few lines; a place nobody promises to keep.

## Decision
**A2, B2.** In `<reborn/core/system.h>`:

```c
char      name[RB_SYSTEM_LANGUAGE_MAX];
rb_string language;
for (u32 i = 0; (language = rb_system_get_language(i, name, sizeof(name))).length > 0; ++i) {
    if (rb_localization_set_language(texts, language)) {
        break;
    }
}
```
- **The form is one on both systems**, `it` or `it-IT`: Linux's encoding and variant are dropped
  (`it_IT.UTF-8@euro`). A language comes once. `C` and `POSIX` are no language.
- **Windows:** the language it speaks, then the list, then its fallback. The language of dates and
  numbers is left out: who has an English Windows with Italian dates expects games in English.
- **Linux:** as gettext does: `LC_ALL`, `LC_MESSAGES` or `LANG` says whether a translation is wanted,
  `LANGUAGE` comes before it.
- **Nothing** is an answer too: a server, a container.

## Consequences
- The system is asked at each call, a few milliseconds on Windows: at the start, not at each frame.
- A replay says its language first: the machine's would change its images.
- Choosing by the script or the country (`zh-Hans`, `pt-BR`) is for who has such texts: the name is
  given whole.
