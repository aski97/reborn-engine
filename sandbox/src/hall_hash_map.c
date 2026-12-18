/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 5.4, the hash map: a live map whose keys are names ("item42") through
 * their hash. Every slot is a cell, colored by how far the key sits past its
 * home slot: runs of collisions show as warm streaks. E adds a key (held: ten a
 * second), O removes one at random and says how many keys the backward shift
 * moved, Z starts over to watch the map double again.
 *
 * The names' numbers sit in a packed array; the map holds each name's index
 * in it. Removing swaps the last name into the hole, so the moved name's value
 * is set again: what any data packed in an array needs when the map indexes it.
 */
#include "sandbox.h"

#include <stdio.h>
#include <string.h>

#include <reborn/core/hash.h>
#include <reborn/core/log.h>

#define HASH_MAP_COLUMNS 32u
#define HASH_MAP_CELL    19.0f /* 32 cells fill the hall's width between its margins */
#define HASH_MAP_TOP     56.0f
#define HASH_MAP_STATS   228.0f
#define HASH_MAP_REPEAT  6u /* steps between two keys while E is held */

/* ============================================================================
 * Keys
 * ========================================================================== */

static void hash_map_name(u32 id, char *out, usize size) {
    snprintf(out, size, "item%u", id);
}

static u64 hash_map_key(u32 id) {
    char name[16];
    hash_map_name(id, name, sizeof(name));
    return rb_hash_cstr(name);
}

static u32 hash_map_slot_of(const rb_hash_map *map, u64 key) {
    for (u32 i = 0; i < map->slot_count; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(map, i);
        if (slot.used && slot.key == key) {
            return i;
        }
    }
    return map->slot_count;
}

static void hash_map_start(sandbox_hash_map *hash_map) {
    rb_hash_map_deinit(&hash_map->map);
    /* No capacity: the first key allocates 8 slots, and every doubling shows. */
    bool ready = rb_hash_map_init(&hash_map->map, &(rb_hash_map_desc){.tag = RB_MEMORY_TAG_GAME});
    RB_ASSERT(ready); /* nothing to allocate yet: it cannot fail */
    (void)ready;
    hash_map->count = 0;
    hash_map->doublings = 0;
    hash_map->last_slot = UINT32_MAX;
    snprintf(hash_map->last, sizeof(hash_map->last), "E adds a key");
}

static void hash_map_add(sandbox_hash_map *hash_map) {
    if (hash_map->count == SANDBOX_HASH_MAP_KEYS) {
        snprintf(hash_map->last, sizeof(hash_map->last), "full for this hall: %u keys",
                 SANDBOX_HASH_MAP_KEYS);
        return;
    }
    u32 id = hash_map->next_id++;
    u64 key = hash_map_key(id);
    u32 slots = hash_map->map.slot_count;
    if (!rb_hash_map_set(&hash_map->map, key, hash_map->count)) {
        snprintf(hash_map->last, sizeof(hash_map->last), "no memory to grow");
        return;
    }
    hash_map->ids[hash_map->count++] = id;
    if (slots != 0 && hash_map->map.slot_count != slots) {
        ++hash_map->doublings;
        RB_LOG_INFO("Hash map: %u keys, doubled to %u slots", hash_map->count,
                    hash_map->map.slot_count);
    }
    hash_map->last_slot = hash_map_slot_of(&hash_map->map, key);
    rb_hash_map_slot slot = rb_hash_map_get_slot(&hash_map->map, hash_map->last_slot);
    char             name[16];
    hash_map_name(id, name, sizeof(name));
    snprintf(hash_map->last, sizeof(hash_map->last), "+ %s  %016llx  slot %u, %u past home", name,
             (unsigned long long)key, hash_map->last_slot, slot.distance);
}

static void hash_map_remove(sandbox_hash_map *hash_map) {
    if (hash_map->count == 0) {
        snprintf(hash_map->last, sizeof(hash_map->last), "nothing to remove");
        return;
    }
    rb_hash_map *map = &hash_map->map;
    /* The layout before, to count the keys the backward shift moves. */
    u64 keys[SANDBOX_HASH_MAP_SLOTS];
    u8  used[SANDBOX_HASH_MAP_SLOTS];
    memcpy(keys, map->keys, map->slot_count * sizeof(u64));
    memcpy(used, map->used, map->slot_count);

    u32  index = rb_rng_range_u32(&hash_map->rng, 0, hash_map->count);
    u32  id = hash_map->ids[index];
    bool removed = rb_hash_map_remove(map, hash_map_key(id));
    RB_ASSERT(removed);
    (void)removed;
    /* The last name fills the hole in the packed array: its index in the map changes with it. */
    u32 last_id = hash_map->ids[--hash_map->count];
    if (index != hash_map->count) {
        hash_map->ids[index] = last_id;
        rb_hash_map_set(map, hash_map_key(last_id), index); /* a replace: never grows */
    }

    u32 moved = 0;
    for (u32 i = 0; i < map->slot_count; ++i) {
        moved += map->used[i] != 0 && (used[i] == 0 || keys[i] != map->keys[i]) ? 1u : 0u;
    }
    hash_map->last_slot = UINT32_MAX;
    char name[16];
    hash_map_name(id, name, sizeof(name));
    snprintf(hash_map->last, sizeof(hash_map->last), "- %s  %u key%s moved back", name, moved,
             moved == 1 ? "" : "s");
}

/* ============================================================================
 * Hall
 * ========================================================================== */

static void hash_map_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->hash_map.rng = rb_rng_make(38);
    hash_map_start(&game->hash_map);
}

static void hash_map_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_hash_map_deinit(&game->hash_map.map);
}

static void hash_map_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    rb_platform      *platform = rb_app_get_platform(app);
    sandbox_hash_map *hash_map = &game->hash_map;
    if (rb_key_was_pressed(platform, RB_KEY_E)) {
        hash_map->held_steps = 0;
        hash_map_add(hash_map);
    } else if (rb_key_is_down(platform, RB_KEY_E) &&
               ++hash_map->held_steps % HASH_MAP_REPEAT == 0) {
        hash_map_add(hash_map);
    }
    if (rb_key_was_pressed(platform, RB_KEY_O)) {
        hash_map_remove(hash_map);
    }
    if (rb_key_was_pressed(platform, RB_KEY_Z)) {
        hash_map_start(hash_map);
        RB_LOG_INFO("Hash map: started over (Z)");
    }
}

/* Green at home, then yellow, orange, red from 3 slots past it: steps the eye tells apart. */
static rb_color hash_map_color(u32 distance) {
    static const f32 hues[] = {0.33f, 0.16f, 0.08f, 0.0f};
    u32              last = RB_ARRAY_COUNT(hues) - 1;
    return sandbox_hsv(hues[distance < last ? distance : last], 0.75f, 0.95f);
}

static void hash_map_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer            *renderer = view->renderer;
    const sandbox_hash_map *hash_map = &game->hash_map;
    const rb_hash_map      *map = &hash_map->map;
    const f32               left = SANDBOX_HALL_MARGIN;
    rb_text_style           caption = {0};
    rb_text_style           digit = {0};
    if (view->font != NULL) {
        caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        digit = sandbox_style(view->font, SANDBOX_FONT_SIZE, rb_color_srgb(0, 0, 0, 0.8f));
        digit.align_x = RB_TEXT_ALIGN_CENTER;
        digit.align_y = RB_TEXT_ALIGN_MIDDLE;
        rb_text_draw(
            renderer, left, 40.0f, &caption,
            "names \"item<n>\" through rb_hash_cstr; a number: slots past home, + from 10");
    }

    /* Rows of 32 cells, as many as the slots need (8 slots: a quarter of a row). */
    u32 rows = (map->slot_count + HASH_MAP_COLUMNS - 1) / HASH_MAP_COLUMNS;
    sandbox_draw_panel(renderer, left, HASH_MAP_TOP, HASH_MAP_COLUMNS * HASH_MAP_CELL,
                       (f32)(rows > 0 ? rows : 1) * HASH_MAP_CELL);
    u32 longest = 0;
    u64 total = 0;
    for (u32 i = 0; i < map->slot_count; ++i) {
        f32              x = left + (f32)(i % HASH_MAP_COLUMNS) * HASH_MAP_CELL;
        f32              y = HASH_MAP_TOP + (f32)(i / HASH_MAP_COLUMNS) * HASH_MAP_CELL;
        rb_hash_map_slot slot = rb_hash_map_get_slot(map, i);
        if (i == hash_map->last_slot) {
            rb_renderer_draw_quad(renderer, x - 1.0f, y - 1.0f, HASH_MAP_CELL + 1.0f,
                                  HASH_MAP_CELL + 1.0f, SANDBOX_WHITE);
        }
        rb_color color =
            slot.used ? hash_map_color(slot.distance) : rb_color_srgb(0.25f, 0.25f, 0.3f, 1.0f);
        rb_renderer_draw_quad(renderer, x + 1.0f, y + 1.0f, HASH_MAP_CELL - 3.0f,
                              HASH_MAP_CELL - 3.0f, color);
        if (slot.used) {
            longest = slot.distance > longest ? slot.distance : longest;
            total += slot.distance;
            if (slot.distance > 0 && view->font != NULL) {
                char number[8];
                /* One glyph a cell, clear of its edges: "+" from 10 on. */
                snprintf(number, sizeof(number), slot.distance < 10 ? "%u" : "+", slot.distance);
                rb_text_draw(renderer, x + HASH_MAP_CELL * 0.5f - 0.5f, y + HASH_MAP_CELL * 0.5f,
                             &digit, number);
            }
        }
    }
    if (view->font == NULL) {
        return;
    }

    sandbox_draw_panel(renderer, left, HASH_MAP_STATS - 8.0f, HASH_MAP_COLUMNS * HASH_MAP_CELL,
                       96.0f);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    char          line[96];
    u32           load = map->slot_count > 0 ? (u32)((u64)map->count * 100u / map->slot_count) : 0u;
    snprintf(line, sizeof(line), "KEYS %u  SLOTS %u  LOAD %u%%", map->count, map->slot_count, load);
    rb_text_draw(renderer, left + 8.0f, HASH_MAP_STATS, &value, line);
    snprintf(line, sizeof(line), "DOUBLINGS %u  LONGEST %u  AVERAGE %.2f", hash_map->doublings,
             longest, map->count > 0 ? (f64)total / (f64)map->count : 0.0);
    rb_text_draw(renderer, left + 8.0f, HASH_MAP_STATS + 24.0f, &value, line);
    rb_text_style last = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_draw(renderer, left + 8.0f, HASH_MAP_STATS + 48.0f, &last, hash_map->last);
    rb_text_draw(renderer, left + 8.0f, HASH_MAP_STATS + 72.0f, &caption,
                 "it doubles before passing three quarters: the streaks break up");
}

const sandbox_hall SANDBOX_HALL_HASH_MAP = {
    .name = "hashmap",
    .title = "HASH MAP",
    .keys = "E add (hold)  O remove  Z start over",
    .init = hash_map_init,
    .shutdown = hash_map_shutdown,
    .update = hash_map_update,
    .draw = hash_map_draw,
};
