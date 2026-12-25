/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Blink's save layer: what outlives a session, in the player's saves folder.
 * The progress becomes a JSON document and back (blink_save_write,
 * blink_save_read: pure, tested without a disk), and the step's events say when
 * it must be written (blink_save_wanted); then the engine reads and writes the
 * file. Like the view, it reads the rules and never changes them.
 *
 *   blink_progress progress = blink_save_load();      // init, before blink_start
 *   if (blink_save_wanted(&events)) {                 // once per step, after blink_step
 *       blink_save_store(&state.progress);
 *   }
 */
#ifndef BLINK_SAVE_H
#define BLINK_SAVE_H

#include <reborn/core/json.h>

#include "blink_rules.h"

/*
 * The progress as an object, its version first, into a writer that has
 * nothing yet: the best score, the coins, and the items owned by name, "on" or
 * "off".
 */
void blink_save_write(const blink_progress *progress, rb_json_writer *writer);

/*
 * The progress in a document's top value: each key missing or of another
 * type at its default (zero), so NULL (no file yet, or one not JSON) reads as
 * a first run.
 */
blink_progress blink_save_read(const rb_json_value *root);

/*
 * A step's events ask for a write: at game over, the best score beaten or
 * coins earned; in the shop, an item bought or switched.
 */
bool blink_save_wanted(const blink_events *events);

/*
 * The progress in save.json, under the saves root; a first run's when there
 * is none or it cannot be read (logged).
 */
blink_progress blink_save_load(void);

/*
 * Writes save.json in the background, pretty, for people to read. False (logged)
 * when it cannot be asked for; what the disk refuses is only logged.
 */
bool blink_save_store(const blink_progress *progress);

#endif /* BLINK_SAVE_H */
