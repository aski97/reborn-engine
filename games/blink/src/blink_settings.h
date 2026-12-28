/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's settings layer: how the player wants the game to run on this PC, in a
 * file apart from the progress, so that one can be lost, reset or copied to
 * another PC without the other. The settings become a JSON document and back
 * (blink_settings_write, blink_settings_read: pure, tested without a disk);
 * then the engine reads and writes the file. Who applies them is the glue.
 *
 *   blink_settings settings = blink_settings_load();   // init
 *   rb_audio_set_volume(audio, blink_settings_volume_db(&settings));
 */
#ifndef BLINK_SETTINGS_H
#define BLINK_SETTINGS_H

#include <reborn/core/json.h>

/* Not ready when zeroed: the defaults are those blink_settings_read gives for NULL. */
typedef struct blink_settings {
    u32  volume;     /* 0 (silent) to 100 (as recorded), the default */
    bool vsync;      /* on by default */
    bool fullscreen; /* off by default */
    u32  shake;      /* the camera's, 0 (still) to 100, the default */
} blink_settings;

/* The settings as an object, its version first, into a writer that has nothing yet. */
void blink_settings_write(const blink_settings *settings, rb_json_writer *writer);

/*
 * The settings in a document's top value: a key missing or of another type at
 * its default, a percentage above 100 at 100. So NULL (no file yet, or one not
 * JSON) gives the defaults.
 */
blink_settings blink_settings_read(const rb_json_value *root);

/* The volume for the audio, in decibels: 100 is 0 dB, 50 sounds about half as loud. */
f32 blink_settings_volume_db(const blink_settings *settings);

/*
 * The settings in settings.json, under the saves root; the defaults when there
 * is none or it cannot be read (logged).
 */
blink_settings blink_settings_load(void);

/*
 * Writes settings.json in the background, pretty, for people to read. False
 * (logged) when it cannot be asked for; what the disk refuses is only logged.
 */
bool blink_settings_store(const blink_settings *settings);

#endif /* BLINK_SETTINGS_H */
