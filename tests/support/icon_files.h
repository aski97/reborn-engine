/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * An application's icon files against the icon its code draws (ADR 0050).
 * The same picture lives twice, in <name>.ico and <name>.png (what the systems
 * show while the game is not running) and in the function that draws the window
 * icon: a change to one of them must reach the other.
 *
 *   RB_TEST(blink_view, icon_files_show_the_drawn_icon) {
 *       rb_test_icon_files_check("blink", blink_view_draw_icon);
 *   }
 *
 * The files come from the test executable's assets: reborn_add_icon_test in
 * cmake/RebornTesting.cmake copies them there and adds these sources.
 */
#ifndef RB_TEST_ICON_FILES_H
#define RB_TEST_ICON_FILES_H

#include <reborn/core/defines.h>

/* An icon `side` pixels wide into `pixels`: RGBA, rows from the top. */
typedef void (*rb_test_icon_draw)(u32 side, u8 *pixels);

/*
 * Reports a failed check when a file is missing or malformed, the .ico lacks
 * one of its sizes, or an image differs from what `draw` draws.
 */
void rb_test_icon_files_check(const char *name, rb_test_icon_draw draw);

#endif /* RB_TEST_ICON_FILES_H */
