/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * What the system knows of who uses it.
 *
 *   char      name[RB_SYSTEM_LANGUAGE_MAX];
 *   rb_string language;
 *   for (u32 i = 0; (language = rb_system_get_language(i, name, sizeof(name))).length > 0; ++i) {
 *       if (...) { break; }     // the first of the player's languages that the game has
 *   }
 */
#ifndef RB_CORE_SYSTEM_H
#define RB_CORE_SYSTEM_H

#include <reborn/core/defines.h>
#include <reborn/core/string.h>

/** Bytes enough for the name of any language. */
#define RB_SYSTEM_LANGUAGE_MAX 85u

/**
 * One of the languages the user of this computer reads, from the one preferred: the one the
 * system speaks, those chosen after it, what the system itself falls back to. Not the one its
 * dates and numbers are written in, which may be another.
 *
 * It asks the system at each call, which may take some milliseconds: for the start and for a
 * settings page, not for each frame.
 *
 * @param index 0 is the first; no language comes twice
 * @param out where it is written; RB_SYSTEM_LANGUAGE_MAX is enough for any
 * @return in `out`, the language and, if the system says it, the script and the country: "it",
 *     "it-IT", "zh-Hans-CN". Empty past the last one, also at 0 where none was ever chosen, as on
 *     a server; and (logged) when it does not fit in a smaller `out`
 */
RB_API rb_string rb_system_get_language(u32 index, char *out, usize size);

#endif /* RB_CORE_SYSTEM_H */
