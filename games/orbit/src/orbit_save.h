/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Orbit's save layer: what outlives a session, the best score, in the player's
 * saves folder. The progress becomes a JSON document and back
 * (orbit_save_write, orbit_save_read: pure, tested without a disk), and the
 * step's events say when it must be written (orbit_save_wanted); then the
 * engine reads and writes the file. Like the view, it reads the rules and never
 * changes them.
 *
 *   orbit_progress progress = orbit_save_load();      // init, before orbit_start
 *   if (orbit_save_wanted(&events)) {                 // once per step, after orbit_step
 *       orbit_save_store(&state.progress);
 *   }
 */
#ifndef ORBIT_SAVE_H
#define ORBIT_SAVE_H

#include <reborn/core/json.h>

#include "orbit_rules.h"

/* The progress as an object, its version first, into a writer that has nothing yet. */
void orbit_save_write(const orbit_progress *progress, rb_json_writer *writer);

/*
 * The progress in a document's top value: each key missing or of another
 * type at its default (zero), so NULL (no file yet, or one not JSON) reads as
 * a first run.
 */
orbit_progress orbit_save_read(const rb_json_value *root);

/* A step's events ask for a write: the game over that beat the best score. */
bool orbit_save_wanted(const orbit_events *events);

/*
 * The progress in save.json, under the saves root; a first run's when there
 * is none or it cannot be read (logged).
 */
orbit_progress orbit_save_load(void);

/*
 * Writes save.json in the background, pretty, for people to read. False (logged)
 * when it cannot be asked for; what the disk refuses is only logged.
 */
bool orbit_save_store(const orbit_progress *progress);

#endif /* ORBIT_SAVE_H */
