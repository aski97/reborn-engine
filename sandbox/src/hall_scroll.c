/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 2.5, panels that scroll: on the left eight rows in room for five, which
 * are buttons; on the right a ring, a farmer who turns and a line of large text,
 * wider and higher than their panel, which scrolls both ways. The wheel moves the
 * one it is over, a drag its bars. Enter gives the rows the arrows: the panel
 * follows the one with the focus.
 *
 * The engine says how far each panel is asked to go, the hall keeps it. Every row
 * is drawn whole and cut by the renderer's clip: C takes the clip off, and what
 * the panels hide comes out.
 */
#include "look.h"
#include "sandbox.h"

#include <reborn/core/log.h>
#include <reborn/renderer/sprite_sheet.h>

#define SCROLL_TOP    112.0f
#define SCROLL_HEIGHT 120.0f
#define SCROLL_BAR    10.0f
#define SCROLL_ROWS   8u
#define SCROLL_ROW    24.0f /* five in the panel; a notch of the wheel */
#define SCROLL_ICON   16.0f

#define SCROLL_TURN_S 10u /* the farmer's, in seconds of game time */

static const rb_rect SCROLL_LIST = {SANDBOX_HALL_MARGIN, SCROLL_TOP, 240.0f, SCROLL_HEIGHT};
static const rb_rect SCROLL_SHAPES = {384.0f, SCROLL_TOP, 192.0f, SCROLL_HEIGHT};
static const rb_vec2 SCROLL_SHAPES_SIZE = {264.0f, 192.0f};

static const rb_sprite_sheet SCROLL_SHEET = {
    .columns = 12, .cell_width = 16.0f, .cell_height = 16.0f};

#define SCROLL_FARMER 6u  /* standing */
#define SCROLL_FIRST  12u /* of the plants, one a row */

/* Each widget's `action`: a row's is its number, below these. */
typedef enum scroll_action {
    SCROLL_ACTION_ROWS = SCROLL_ROWS,
    SCROLL_ACTION_SHAPES,
} scroll_action;

static void scroll_list(const sandbox_scroll *hall, const sandbox_view *view, rb_ui_list *out) {
    *out = (rb_ui_list){.keys = view->keys};
    rb_rect rows = rb_ui_list_scroll_begin(
        out, SCROLL_LIST, RB_STRING("rows"), SCROLL_ACTION_ROWS,
        &(rb_ui_scroll_desc){.content = {0.0f, SCROLL_ROW * (f32)SCROLL_ROWS},
                             .scroll = hall->rows,
                             .bar_width = SCROLL_BAR,
                             .wheel_step = SCROLL_ROW});
    /* A unit is one of the hall's: the cuts are in them already. */
    const rb_ui_layout layout = {.unit = 1.0f};
    for (u32 i = 0; i < SCROLL_ROWS; ++i) {
        rb_rect row = rb_ui_layout_cut(&layout, &rows, RB_UI_SIDE_TOP, SCROLL_ROW, 0.0f);
        rb_ui_list_add_button(out, row, rb_string_format(view->frame, "row%u", i + 1), i)->label =
            rb_string_format(view->frame, "Row %u of %u", i + 1, SCROLL_ROWS);
    }
    rb_ui_list_scroll_end(out);
    rb_ui_list_scroll_begin(out, SCROLL_SHAPES, RB_STRING("shapes"), SCROLL_ACTION_SHAPES,
                            &(rb_ui_scroll_desc){.content = SCROLL_SHAPES_SIZE,
                                                 .scroll = hall->shapes,
                                                 .bar_width = SCROLL_BAR});
    rb_ui_list_scroll_end(out);
}

/* ============================================================================
 * Input
 * ========================================================================== */

/* What comes of an event, for the hall to keep. */
static void scroll_apply(sandbox_scroll *hall, const rb_ui_response *response) {
    if (response->changed != NULL) {
        bool rows = response->changed->action == SCROLL_ACTION_ROWS;
        *(rows ? &hall->rows : &hall->shapes) = response->scroll;
    }
    if (response->pressed != NULL) {
        hall->taken = response->pressed->action + 1;
        RB_LOG_INFO("Row %u of the panel pressed", hall->taken);
    }
}

static bool scroll_event(sandbox_state *game, const sandbox_view *view, const rb_event *ev) {
    sandbox_scroll *hall = &game->scroll;
    rb_ui_list      list;
    scroll_list(hall, view, &list);
    rb_ui_response response = rb_ui_handle_event(&hall->ui, &list, ev);
    scroll_apply(hall, &response);
    return response.taken;
}

static void scroll_click(sandbox_state *game, const sandbox_view *view) {
    sandbox_scroll *hall = &game->scroll;
    rb_ui_list      list;
    scroll_list(hall, view, &list);
    rb_ui_response response =
        sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_PRESSED, view->mouse, false);
    scroll_apply(hall, &response);
}

static void scroll_move(sandbox_state *game, const sandbox_view *view) {
    rb_event ev = {.type = RB_EVENT_MOUSE_MOVED, .move = {(i32)view->mouse.x, (i32)view->mouse.y}};
    scroll_event(game, view, &ev);
}

static void scroll_release(sandbox_state *game, const sandbox_view *view, bool canceled) {
    sandbox_scroll *hall = &game->scroll;
    rb_ui_list      list;
    scroll_list(hall, view, &list);
    rb_ui_response response =
        sandbox_ui_button(&hall->ui, &list, RB_EVENT_MOUSE_BUTTON_RELEASED, view->mouse, canceled);
    scroll_apply(hall, &response);
}

static bool scroll_wheel(sandbox_state *game, const sandbox_view *view, rb_mouse_wheel wheel) {
    /* The gallery may have brought the hall under a mouse that did not move. */
    scroll_move(game, view);
    rb_event ev = {.type = RB_EVENT_MOUSE_WHEEL, .wheel = wheel};
    return scroll_event(game, view, &ev);
}

static void scroll_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    if (key == RB_KEY_C) {
        game->scroll.off = !game->scroll.off;
        RB_LOG_INFO("The clip on the panels: %s (C)", game->scroll.off ? "off" : "on");
    }
}

static void scroll_init(sandbox_state *game, rb_app *app) {
    game->scroll.sheet =
        rb_assets_load_texture(rb_app_get_assets(app), RB_STRING("images/seedling.png"), NULL);
    game->scroll.shapes = (rb_vec2){40.0f, 40.0f};
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* Whole, wherever it falls: what is out of the panel is the clip's business. */
static void scroll_draw_row(const sandbox_scroll *hall, const sandbox_view *view,
                            const rb_ui_widget *row, rb_ui_state state) {
    const u32     index = row->action;
    const rb_rect r = row->rect;
    const f32     middle = r.y + r.height * 0.5f;
    rb_color      face = state == RB_UI_STATE_HELD      ? rb_color_srgb(0.15f, 0.40f, 0.30f, 1.0f)
                         : state == RB_UI_STATE_FOCUSED ? rb_color_srgb(0.24f, 0.36f, 0.58f, 1.0f)
                         : index % 2 == 0               ? rb_color_srgb(0.16f, 0.22f, 0.32f, 1.0f)
                                                        : rb_color_srgb(0.12f, 0.16f, 0.24f, 1.0f);
    rb_renderer_draw_quad(view->renderer, r.x, r.y, r.width, r.height, face);
    rb_renderer_draw_sprite(
        view->renderer,
        &(rb_sprite){.rect = {r.x + 8.0f, middle - SCROLL_ICON * 0.5f, SCROLL_ICON, SCROLL_ICON},
                     .texture = hall->sheet,
                     .source = rb_sprite_sheet_cell_region(&SCROLL_SHEET, SCROLL_FIRST + index),
                     .color = SANDBOX_WHITE});
    if (view->font != NULL) {
        rb_text_style style = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_WHITE);
        style.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(view->renderer, r.x + 32.0f, middle, &style, row->label);
    }
    /* Full on the row pressed last, a ring on the others. */
    bool taken = hall->taken == index + 1;
    rb_renderer_draw_circle(
        view->renderer, &(rb_circle){.center = {r.x + r.width - 16.0f, middle},
                                     .radius = 6.0f,
                                     .thickness = taken ? 0.0f : 2.0f,
                                     .color = sandbox_hsv((f32)index / SCROLL_ROWS, 0.7f, 1.0f)});
}

static void scroll_draw_shapes(const sandbox_scroll *hall, const sandbox_view *view, rb_rect all) {
    const rb_vec2 middle = rb_rect_center(all);
    const f32     turn = sandbox_game_phase(view->app, view->alpha, SCROLL_TURN_S);
    rb_renderer_draw_circle(
        view->renderer,
        &(rb_circle){.center = middle, .radius = 84.0f, .thickness = 12.0f, .color = SANDBOX_BLUE});
    rb_renderer_draw_sprite(
        view->renderer,
        &(rb_sprite){.rect = {middle.x, middle.y, 128.0f, 128.0f},
                     .centered = true,
                     .rotation = turn * 2.0f * RB_PI,
                     .texture = hall->sheet,
                     .source = rb_sprite_sheet_cell_region(&SCROLL_SHEET, SCROLL_FARMER),
                     .color = SANDBOX_WHITE});
    if (view->font != NULL) {
        rb_text_style style = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
        style.align_x = RB_TEXT_ALIGN_CENTER;
        style.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(view->renderer, middle.x, middle.y + 32.0f, &style,
                     RB_STRING("CUT IN A LETTER"));
    }
}

/* Under a panel, how far it is and how far it can go. */
static void scroll_draw_place(const sandbox_view *view, const rb_ui_widget *panel) {
    sandbox_caption(view, panel->rect.x, panel->rect.y + panel->rect.height + 8.0f,
                    RB_TEXT_ALIGN_LEFT,
                    rb_string_format(view->frame, "scrolled %.0f,%.0f of %.0f,%.0f",
                                     (double)panel->scroll.x, (double)panel->scroll.y,
                                     (double)(panel->content.width - panel->view.width),
                                     (double)(panel->content.height - panel->view.height)));
}

static void scroll_draw(const sandbox_state *game, const sandbox_view *view) {
    const sandbox_scroll *hall = &game->scroll;
    rb_renderer          *renderer = view->renderer;
    rb_ui_list            list;
    scroll_list(hall, view, &list);
    rb_ui ui = hall->ui;
    ui.mouse = view->mouse;
    ui.has_mouse = view->mouse_inside;

    const rb_rect shapes = SCROLL_SHAPES;
    sandbox_draw_panel(renderer, shapes.x, shapes.y, shapes.width, shapes.height);
    sandbox_look look = {
        .renderer = renderer, .font = view->font, .sheet = game->look_sheet, .unit = 1.0f};
    for (u32 i = 0; i < list.count; ++i) {
        const rb_ui_widget *widget = &list.items[i];
        const rb_ui_widget *panel = rb_ui_list_get_panel(&list, widget);
        rb_ui_state         state = rb_ui_get_state(&ui, &list, widget);
        if (widget->kind != RB_UI_WIDGET_SCROLL) {
            rb_renderer_set_clip(renderer, panel == NULL || hall->off ? NULL : &panel->view);
            scroll_draw_row(hall, view, widget, state);
            continue;
        }
        if (widget->action == SCROLL_ACTION_SHAPES) {
            rb_renderer_set_clip(renderer, hall->off ? NULL : &widget->view);
            scroll_draw_shapes(hall, view, widget->content);
        }
        rb_renderer_set_clip(renderer, NULL);
        const rb_rect r = widget->rect;
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {r.x - 1.0f, r.y - 1.0f,
                                                                r.width + 2.0f, r.height + 2.0f},
                                                       .border_width = 1.0f,
                                                       .border_color = SANDBOX_YELLOW});
        sandbox_look_draw_widget(&look, widget, state);
        scroll_draw_place(view, widget);
    }
    rb_renderer_set_clip(renderer, NULL);

    sandbox_caption(view, SANDBOX_HALL_MARGIN, 300.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("The wheel scrolls the panel it is over, a drag its bars. Enter"));
    sandbox_caption(view, SANDBOX_HALL_MARGIN, 312.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("gives the rows the arrows: the panel follows. Every row is drawn"));
    sandbox_caption(view, SANDBOX_HALL_MARGIN, 324.0f, RB_TEXT_ALIGN_LEFT,
                    RB_STRING("whole: the clip shows what is inside, C takes it off."));
}

const sandbox_hall SANDBOX_HALL_SCROLL = {
    .name = RB_STRING("scroll"),
    .title = RB_STRING("PANELS THAT SCROLL"),
    .keys = RB_STRING("the mouse, or Enter   C clip"),
    .init = scroll_init,
    .draw = scroll_draw,
    .key = scroll_key,
    .widgets_key = scroll_event,
    .click = scroll_click,
    .move = scroll_move,
    .release = scroll_release,
    .wheel = scroll_wheel,
};
