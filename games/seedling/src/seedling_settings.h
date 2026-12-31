/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * How the player wants the game on this computer, and which garden was played last, in a file of
 * its own beside the gardens': a garden copied elsewhere, or begun again, takes nothing of it. To
 * JSON and back without a disk (seedling_settings_write, seedling_settings_read), then the file.
 */
#ifndef SEEDLING_SETTINGS_H
#define SEEDLING_SETTINGS_H

#include <reborn/core/json.h>
#include <reborn/core/string.h>

/* Zeroed, the defaults, but for the volumes: silent. */
typedef struct seedling_settings {
    /* One of SEEDLING_LANGUAGES, chosen by the player. None: the system's, whichever it is then. */
    rb_string language;
    u32       music;   /* 0 (silent) to 100 (as recorded), the default */
    u32       effects; /* the same, and the birds with them */
    bool      fullscreen;
    bool      plays_unfocused; /* the garden goes on while another window has the focus */
    u32       slot; /* of the garden played last: the title goes on with it if it is there */
} seedling_settings;

/* As an object, its version first, into a writer that has nothing yet. */
void seedling_settings_write(const seedling_settings *settings, rb_json_writer *writer);

/*
 * From a document's top value: what is missing, of another type, or a volume, a language or a slot
 * that cannot be is its default, by itself. NULL: all of them.
 */
seedling_settings seedling_settings_read(const rb_json_value *root);

/* From settings.json, under the saves root; the defaults when it is not there or damaged (logged).
 */
seedling_settings seedling_settings_load(void);

/* To settings.json, in the background. False (logged) when it could not even be prepared. */
bool seedling_settings_store(const seedling_settings *settings);

#endif /* SEEDLING_SETTINGS_H */
