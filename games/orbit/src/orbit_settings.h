/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's settings layer: how the player wants the game to run on this PC, in a
 * file apart from the progress, so that one can be lost, reset or copied to
 * another PC without the other. The settings become a JSON document and back
 * (orbit_settings_write, orbit_settings_read: pure, tested without a disk);
 * then the engine reads and writes the file. Who applies them is the glue.
 *
 *   orbit_settings settings = orbit_settings_load();   // init
 *   rb_audio_set_volume(audio, orbit_settings_volume_db(&settings));
 */
#ifndef ORBIT_SETTINGS_H
#define ORBIT_SETTINGS_H

#include <reborn/core/json.h>

/* Not ready when zeroed: the defaults are those orbit_settings_read gives for NULL. */
typedef struct orbit_settings {
    u32  volume;     /* 0 (silent) to 100 (as recorded), the default */
    bool vsync;      /* on by default */
    bool fullscreen; /* off by default */
    u32  shake;      /* the camera's, 0 (still) to 100, the default */
} orbit_settings;

/* The settings as an object, its version first, into a writer that has nothing yet. */
void orbit_settings_write(const orbit_settings *settings, rb_json_writer *writer);

/*
 * The settings in a document's top value: a key missing or of another type at
 * its default, a percentage above 100 at 100. So NULL (no file yet, or one not
 * JSON) gives the defaults.
 */
orbit_settings orbit_settings_read(const rb_json_value *root);

/* The volume for the audio, in decibels: 100 is 0 dB, 50 sounds about half as loud. */
f32 orbit_settings_volume_db(const orbit_settings *settings);

/*
 * The settings in settings.json, under the saves root; the defaults when there
 * is none or it cannot be read (logged).
 */
orbit_settings orbit_settings_load(void);

/*
 * Writes settings.json in the background, pretty, for people to read. False
 * (logged) when it cannot be asked for; what the disk refuses is only logged.
 */
bool orbit_settings_store(const orbit_settings *settings);

#endif /* ORBIT_SETTINGS_H */
