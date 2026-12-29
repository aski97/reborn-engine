/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Reborn's own look for an interface: panels and widgets from one painted sheet,
 * dark and quiet, to stay over a game without competing with it. Made for the
 * engine's tools; a game draws its own.
 *
 * It knows nothing of the sandbox: only the renderer, the text and the widgets.
 *
 *   sandbox_look look = {.renderer = renderer, .font = font, .sheet = sheet, .unit = layout.unit};
 *   sandbox_look_draw_panel(&look, panel, RB_STRING("SETTINGS"));
 *   for (u32 i = 0; i < list.count; ++i) {
 *       sandbox_look_draw_widget(&look, &list.items[i],
 *                                rb_ui_get_state(&ui, &list, &list.items[i]));
 *   }
 */
#ifndef SANDBOX_LOOK_H
#define SANDBOX_LOOK_H

#include <reborn/core/math.h>
#include <reborn/core/string.h>
#include <reborn/renderer/renderer.h>
#include <reborn/text/font.h>
#include <reborn/ui/ui.h>

/* The sheet, in the assets: pixel art, for the nearest filter. */
#define SANDBOX_LOOK_SHEET "images/look.png"

/* What the look draws with: a plain value, made where it is used. */
typedef struct sandbox_look {
    rb_renderer   *renderer;
    const rb_font *font;  /* NULL: no text */
    rb_texture     sheet; /* zero: plain dark rectangles, the states not told apart */
    f32            unit;  /* a pixel of the sheet and of the font, in the current space; above 0 */
} sandbox_look;

/*
 * A panel, opaque. With a title it has a bar at its top, 15 units high with the
 * frame: the title, or what fits of it, then the icon's four squares. It must then
 * be at least 16 units wide and high.
 */
void sandbox_look_draw_panel(const sandbox_look *look, rb_rect rect, rb_string title);

/*
 * A widget of any kind. The label of a button is inside it, a check box's beside
 * the box; a slider's is not drawn: each screen has its own place for it. Of a
 * panel that scrolls, its bars.
 */
void sandbox_look_draw_widget(const sandbox_look *look, const rb_ui_widget *widget,
                              rb_ui_state state);

#endif /* SANDBOX_LOOK_H */
