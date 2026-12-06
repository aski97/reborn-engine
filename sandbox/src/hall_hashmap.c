/*
 * Hall 5.4, the hash map (ADR 0038): a live map whose keys are names
 * ("item42") through their hash. Every slot is a cell, colored by how far the
 * key sits past its home slot: runs of collisions show as warm streaks. E adds
 * a key (held: ten a second), O removes one at random and shows the keys the
 * backward shift moved, Z starts over to watch the map double again.
 *
 * The names' numbers sit in a packed array; the map holds each name's index
 * in it. Removing swaps the last name into the hole, so the moved name's value
 * is set again: what any data packed in an array needs when the map indexes it.
 */
#include "sandbox.h"

#include <stdio.h>
#include <string.h>

#include <reborn/hash.h>
#include <reborn/log.h>

#define HASHMAP_COLUMNS 32u
#define HASHMAP_CELL    19.0f /* 32 cells fill the hall's width between its margins */
#define HASHMAP_TOP     56.0f
#define HASHMAP_STATS   228.0f
#define HASHMAP_REPEAT  6u /* steps between two keys while E is held */

/* ============================================================================
 * Keys
 * ========================================================================== */

static void hashmap_name(u32 id, char *out, usize size) {
    snprintf(out, size, "item%u", id);
}

static u64 hashmap_key(u32 id) {
    char name[16];
    hashmap_name(id, name, sizeof(name));
    return rb_hash_cstr(name);
}

static u32 hashmap_slot_of(const rb_hash_map *map, u64 key) {
    for (u32 i = 0; i < map->slot_count; ++i) {
        rb_hash_map_slot slot = rb_hash_map_get_slot(map, i);
        if (slot.used && slot.key == key) {
            return i;
        }
    }
    return map->slot_count;
}

static void hashmap_start(sandbox_hashmap *hashmap) {
    rb_hash_map_destroy(&hashmap->map);
    /* No capacity: the first key allocates 8 slots, and every doubling shows. */
    bool ready = rb_hash_map_init(&hashmap->map, &(rb_hash_map_desc){.tag = RB_MEMORY_TAG_GAME});
    RB_ASSERT(ready); /* nothing to allocate yet: it cannot fail */
    (void)ready;
    hashmap->count = 0;
    hashmap->doublings = 0;
    hashmap->last_slot = UINT32_MAX;
    snprintf(hashmap->last, sizeof(hashmap->last), "E adds a key");
}

static void hashmap_add(sandbox_hashmap *hashmap) {
    if (hashmap->count == SANDBOX_HASHMAP_KEYS) {
        snprintf(hashmap->last, sizeof(hashmap->last), "full for this hall: %u keys",
                 SANDBOX_HASHMAP_KEYS);
        return;
    }
    u32 id = hashmap->next_id++;
    u64 key = hashmap_key(id);
    u32 slots = hashmap->map.slot_count;
    if (!rb_hash_map_set(&hashmap->map, key, hashmap->count)) {
        snprintf(hashmap->last, sizeof(hashmap->last), "no memory to grow");
        return;
    }
    hashmap->ids[hashmap->count++] = id;
    if (slots != 0 && hashmap->map.slot_count != slots) {
        ++hashmap->doublings;
        RB_LOG_INFO("Hash map: %u keys, doubled to %u slots", hashmap->count,
                    hashmap->map.slot_count);
    }
    hashmap->last_slot = hashmap_slot_of(&hashmap->map, key);
    rb_hash_map_slot slot = rb_hash_map_get_slot(&hashmap->map, hashmap->last_slot);
    char             name[16];
    hashmap_name(id, name, sizeof(name));
    snprintf(hashmap->last, sizeof(hashmap->last), "+ %s  %016llx  slot %u, %u past home", name,
             (unsigned long long)key, hashmap->last_slot, slot.distance);
}

static void hashmap_remove(sandbox_hashmap *hashmap) {
    if (hashmap->count == 0) {
        snprintf(hashmap->last, sizeof(hashmap->last), "nothing to remove");
        return;
    }
    rb_hash_map *map = &hashmap->map;
    /* The layout before, to count the keys the backward shift moves. */
    u64 keys[SANDBOX_HASHMAP_SLOTS];
    u8  used[SANDBOX_HASHMAP_SLOTS];
    memcpy(keys, map->keys, map->slot_count * sizeof(u64));
    memcpy(used, map->used, map->slot_count);

    u32  index = rb_rng_range_u32(&hashmap->rng, 0, hashmap->count);
    u32  id = hashmap->ids[index];
    bool removed = rb_hash_map_remove(map, hashmap_key(id));
    RB_ASSERT(removed);
    (void)removed;
    /* The last name fills the hole in the packed array: its index in the map changes with it. */
    u32 last_id = hashmap->ids[--hashmap->count];
    if (index != hashmap->count) {
        hashmap->ids[index] = last_id;
        rb_hash_map_set(map, hashmap_key(last_id), index); /* a replace: never grows */
    }

    u32 moved = 0;
    for (u32 i = 0; i < map->slot_count; ++i) {
        moved += map->used[i] != 0 && (used[i] == 0 || keys[i] != map->keys[i]) ? 1u : 0u;
    }
    hashmap->last_slot = UINT32_MAX;
    char name[16];
    hashmap_name(id, name, sizeof(name));
    snprintf(hashmap->last, sizeof(hashmap->last), "- %s  %u key%s moved back", name, moved,
             moved == 1 ? "" : "s");
}

/* ============================================================================
 * Hall
 * ========================================================================== */

static void hashmap_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->hashmap.rng = rb_rng_create(38);
    hashmap_start(&game->hashmap);
}

static void hashmap_shutdown(sandbox_state *game, rb_app *app) {
    (void)app;
    rb_hash_map_destroy(&game->hashmap.map);
}

static void hashmap_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    rb_platform_state *platform = rb_app_platform(app);
    sandbox_hashmap   *hashmap = &game->hashmap;
    if (rb_key_was_pressed(platform, RB_KEY_E)) {
        hashmap->held_steps = 0;
        hashmap_add(hashmap);
    } else if (rb_key_is_down(platform, RB_KEY_E) && ++hashmap->held_steps % HASHMAP_REPEAT == 0) {
        hashmap_add(hashmap);
    }
    if (rb_key_was_pressed(platform, RB_KEY_O)) {
        hashmap_remove(hashmap);
    }
    if (rb_key_was_pressed(platform, RB_KEY_Z)) {
        hashmap_start(hashmap);
        RB_LOG_INFO("Hash map: started over (Z)");
    }
}

/* Green at home, then yellow, orange, red from 3 slots past it: steps the eye tells apart. */
static rb_color hashmap_color(u32 distance) {
    static const f32 hues[] = {0.33f, 0.16f, 0.08f, 0.0f};
    u32              last = RB_ARRAY_COUNT(hues) - 1;
    return sandbox_hsv(hues[distance < last ? distance : last], 0.75f, 0.95f);
}

static void hashmap_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer           *renderer = view->renderer;
    const sandbox_hashmap *hashmap = &game->hashmap;
    const rb_hash_map     *map = &hashmap->map;
    const f32              left = SANDBOX_HALL_MARGIN;
    rb_text_style          caption = {0};
    rb_text_style          digit = {0};
    if (view->font != NULL) {
        caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        digit = sandbox_style(view->font, SANDBOX_FONT_SIZE, rb_color_srgb(0, 0, 0, 0.8f));
        digit.align_x = RB_TEXT_CENTER;
        digit.align_y = RB_TEXT_MIDDLE;
        rb_text_draw(renderer, left, 40.0f, &caption,
                     "keys: names \"item<n>\" through rb_hash_cstr; a number: slots past home, + "
                     "10 or more");
    }

    /* Rows of 32 cells, as many as the slots need (8 slots: a quarter of a row). */
    u32 rows = (map->slot_count + HASHMAP_COLUMNS - 1) / HASHMAP_COLUMNS;
    sandbox_draw_panel(renderer, left, HASHMAP_TOP, HASHMAP_COLUMNS * HASHMAP_CELL,
                       (f32)(rows > 0 ? rows : 1) * HASHMAP_CELL);
    u32 longest = 0;
    u64 total = 0;
    for (u32 i = 0; i < map->slot_count; ++i) {
        f32              x = left + (f32)(i % HASHMAP_COLUMNS) * HASHMAP_CELL;
        f32              y = HASHMAP_TOP + (f32)(i / HASHMAP_COLUMNS) * HASHMAP_CELL;
        rb_hash_map_slot slot = rb_hash_map_get_slot(map, i);
        if (i == hashmap->last_slot) {
            rb_renderer_draw_quad(renderer, x - 1.0f, y - 1.0f, HASHMAP_CELL + 1.0f,
                                  HASHMAP_CELL + 1.0f, SANDBOX_WHITE);
        }
        rb_color color =
            slot.used ? hashmap_color(slot.distance) : rb_color_srgb(0.25f, 0.25f, 0.3f, 1.0f);
        rb_renderer_draw_quad(renderer, x + 1.0f, y + 1.0f, HASHMAP_CELL - 3.0f,
                              HASHMAP_CELL - 3.0f, color);
        if (slot.used) {
            longest = slot.distance > longest ? slot.distance : longest;
            total += slot.distance;
            if (slot.distance > 0 && view->font != NULL) {
                char number[8];
                /* One glyph fits a cell: "+" from 10 on. */
                snprintf(number, sizeof(number), slot.distance < 10 ? "%u" : "+", slot.distance);
                rb_text_draw(renderer, x + HASHMAP_CELL * 0.5f - 0.5f, y + HASHMAP_CELL * 0.5f,
                             &digit, number);
            }
        }
    }
    if (view->font == NULL) {
        return;
    }

    sandbox_draw_panel(renderer, left, HASHMAP_STATS - 8.0f, HASHMAP_COLUMNS * HASHMAP_CELL, 96.0f);
    rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
    char          line[96];
    u32           load = map->slot_count > 0 ? (u32)((u64)map->count * 100u / map->slot_count) : 0u;
    snprintf(line, sizeof(line), "KEYS %u  SLOTS %u  LOAD %u%%", map->count, map->slot_count, load);
    rb_text_draw(renderer, left + 8.0f, HASHMAP_STATS, &value, line);
    snprintf(line, sizeof(line), "DOUBLINGS %u  LONGEST %u  AVERAGE %.2f", hashmap->doublings,
             longest, map->count > 0 ? (f64)total / (f64)map->count : 0.0);
    rb_text_draw(renderer, left + 8.0f, HASHMAP_STATS + 24.0f, &value, line);
    rb_text_style last = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_YELLOW);
    rb_text_draw(renderer, left + 8.0f, HASHMAP_STATS + 48.0f, &last, hashmap->last);
    rb_text_draw(renderer, left + 8.0f, HASHMAP_STATS + 72.0f, &caption,
                 "it doubles before passing three quarters: the streaks break up");
}

const sandbox_hall sandbox_hall_hashmap = {
    .name = "hashmap",
    .title = "HASH MAP",
    .keys = "E add (hold)  O remove  Z start over",
    .init = hashmap_init,
    .shutdown = hashmap_shutdown,
    .update = hashmap_update,
    .draw = hashmap_draw,
};
