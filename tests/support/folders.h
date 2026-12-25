/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Folders a test leaves behind: the engine creates them and never removes one.
 */
#ifndef RB_TEST_FOLDERS_H
#define RB_TEST_FOLDERS_H

#include <reborn/core/defines.h>

/*
 * Removes `path` ("saves/game/slot"), then each folder it is in, up to the
 * first: a test that checks they are created starts without them, whatever an
 * earlier run left. False when the first is still there, a file in it for one.
 */
bool rb_test_remove_folders(const char *path);

#endif /* RB_TEST_FOLDERS_H */
