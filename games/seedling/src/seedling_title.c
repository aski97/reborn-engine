/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* Where each thing on the title screen is at a time, and their drawing. */
#include "seedling_title.h"

#include <math.h>

#include <reborn/core/assert.h>

#define TITLE_TURN 6.2831853071795864769 /* a whole one, in radians */

/* From -1 to 1, once every `period` seconds, from `phase` of a turn. */
static f32 title_wave(f64 time, f64 period, f64 phase) {
    return (f32)sin((time / period + phase) * TITLE_TURN);
}

/* ============================================================================
 * Over the garden
 * ========================================================================== */

/* World units. Below the road, so that it stays over the panel with the road at the top. */
#define TITLE_BELOW_ROAD 36.0f
#define TITLE_ASIDE      130.0f
#define TITLE_ALONG      26.0f

/* The middle of the loop. */
static rb_vec2 title_middle(const seedling_ground *ground) {
    const seedling_land *land = &ground->land;
    f32                  y = ground->road.to_x > ground->road.from_x
                                 ? ground->road.y + TITLE_BELOW_ROAD
                                 : ((f32)land->first.y + (f32)land->height * 0.5f) * SEEDLING_CELL;
    return (rb_vec2){((f32)land->first.x + (f32)land->width * 0.5f) * SEEDLING_CELL, y};
}

rb_vec2 seedling_title_center(const seedling_ground *ground, f64 time) {
    RB_ASSERT(ground != NULL);
    rb_vec2 middle = title_middle(ground);
    /* An eight on its side: twice down and up for each round. */
    return (rb_vec2){middle.x + TITLE_ASIDE * title_wave(time, 88.0, 0.0),
                     middle.y + TITLE_ALONG * title_wave(time, 44.0, 0.0)};
}

/* One sets out this often, sooner or later by the second: not in step. */
#define TITLE_WALKER_SECONDS 8.0
#define TITLE_WALKER_UNEVEN  2.5

seedling_people seedling_title_people(const seedling_state *state, f64 time) {
    RB_ASSERT(state != NULL);
    const seedling_road *road = &state->ground.road;
    const f32            speed = state->tuning.customer_speed;
    seedling_people      people = {.farmer = state->farmer};
    if (road->to_x <= road->from_x || speed <= 0.0f) {
        return people;
    }
    /* Counted from long before: at once the road is as busy as later. */
    const f64 crossing = (f64)((road->to_x - road->from_x) / speed);
    const f64 before = ceil(crossing / TITLE_WALKER_SECONDS) + 1.0;
    for (f64 id = floor(time / TITLE_WALKER_SECONDS) + before + 1.0;
         id >= 0.0 && people.customer_count < SEEDLING_MAX_CUSTOMERS; id -= 1.0) {
        f64 left = (id - before) * TITLE_WALKER_SECONDS + TITLE_WALKER_UNEVEN * sin(id * 2.4);
        f64 walked = time - left;
        if (walked > crossing) {
            break;
        }
        if (walked >= 0.0) {
            people.customers[people.customer_count++] =
                (seedling_customer){.phase = SEEDLING_CUSTOMER_PHASE_LEAVING,
                                    .id = (u32)id,
                                    .wants = SEEDLING_PLANT_CARROT,
                                    .count = 1,
                                    .x = road->from_x + (f32)walked * speed,
                                    .time = (f32)walked};
        }
    }
    return people;
}

/* A turn for each that falls far from those before: spread around, in no order that shows. */
#define TITLE_SPREAD 0.618

/* World units: how far from the middle of the loop they are at home, and fly from there. */
#define TITLE_HOME_ASIDE 210.0f
#define TITLE_HOME_ALONG 88.0f

seedling_butterfly seedling_title_butterfly(const seedling_ground *ground, u32 index, f64 time) {
    RB_ASSERT(ground != NULL && index < SEEDLING_TITLE_BUTTERFLIES);
    const f64 own = (f64)index * TITLE_SPREAD;
    rb_vec2   middle = title_middle(ground);
    rb_vec2   home = {middle.x + TITLE_HOME_ASIDE * (f32)(2.0 * (own - floor(own)) - 1.0),
                      middle.y + TITLE_HOME_ALONG * title_wave(0.0, 1.0, own * 1.7)};
    /* A long way round, and a flutter on it. */
    rb_vec2 at = {home.x + 44.0f * title_wave(time, 17.0 + own, own) +
                      9.0f * title_wave(time, 3.1, own),
                  home.y + 26.0f * title_wave(time, 11.0 + own, own * 2.0) +
                      5.0f * title_wave(time, 1.3, own)};
    f64     beat = time * 5.0 + own;
    return (seedling_butterfly){
        .at = at, .open = beat - floor(beat) < 0.55, .color = index % SEEDLING_TITLE_COLORS};
}

#define TITLE_CLOUD_SPEED 11.0 /* world units per second */

static seedling_piece title_cloud_piece(u32 index) {
    return index % 2 == 0 ? SEEDLING_PIECE_CLOUD_1 : SEEDLING_PIECE_CLOUD_2;
}

rb_rect seedling_title_cloud(const seedling_ground *ground, u32 index, f64 time) {
    RB_ASSERT(ground != NULL && index < SEEDLING_TITLE_CLOUDS);
    const rb_rect source = SEEDLING_PIECES[title_cloud_piece(index)].source;
    const f64     own = (f64)index * TITLE_SPREAD;
    /* As far as it goes before it is back: the garden, and itself hidden at one side. */
    f64 round = (f64)((f32)ground->width * SEEDLING_CELL + source.width);
    f64 x = (f64)index / SEEDLING_TITLE_CLOUDS * round + time * TITLE_CLOUD_SPEED;
    x -= floor(x / round) * round;
    f64 lane = own - floor(own);
    return (rb_rect){(f32)x - source.width,
                     title_middle(ground).y + (f32)(lane * 250.0 - 125.0) - source.height * 0.5f,
                     source.width, source.height};
}

/* ============================================================================
 * The game's name
 * ========================================================================== */

/* Seconds: the first letter is out, the next one follows, each takes, the sprout begins. */
#define TITLE_LETTER_FIRST 0.35
#define TITLE_LETTER_NEXT  0.11
#define TITLE_LETTER_TAKES 0.55
#define TITLE_SPROUT_FROM  1.75

/* How high it is, up to 1: a little past it, then back, as what springs up. */
static f32 title_grown(f64 time, f64 from) {
    f32 part = rb_clamp((f32)((time - from) / TITLE_LETTER_TAKES), 0.0f, 1.0f) - 1.0f;
    return 1.0f + part * part * (2.70158f * part + 1.70158f);
}

/* In pixels of the art. The letters stand in the bed, which covers their feet. */
#define TITLE_LETTERS_LEFT   4.0f
#define TITLE_LETTERS_FEET   36.0f
#define TITLE_SPROUT_LETTER  5u
#define TITLE_SPROUT_IN_FOOT 1.0f

seedling_title_piece seedling_title_get_piece(u32 index, f64 time) {
    static const seedling_piece LETTERS[SEEDLING_TITLE_PIECES] = {
        SEEDLING_PIECE_LETTER_S, SEEDLING_PIECE_LETTER_E, SEEDLING_PIECE_LETTER_E,
        SEEDLING_PIECE_LETTER_D, SEEDLING_PIECE_LETTER_L, SEEDLING_PIECE_LETTER_I,
        SEEDLING_PIECE_LETTER_N, SEEDLING_PIECE_LETTER_G, SEEDLING_PIECE_LETTER_SPROUT,
    };
    RB_ASSERT(index < SEEDLING_TITLE_PIECES);
    const bool    sprout = index == SEEDLING_TITLE_PIECES - 1u;
    const u32     letter = sprout ? TITLE_SPROUT_LETTER : index;
    const rb_rect source = SEEDLING_PIECES[LETTERS[index]].source;
    f32           x = TITLE_LETTERS_LEFT;
    for (u32 i = 0; i < letter; ++i) {
        x += SEEDLING_PIECES[LETTERS[i]].source.width;
    }
    /* Once up, a wave goes along them now and then: a pixel, never more. */
    f64 out = TITLE_LETTER_FIRST + TITLE_LETTER_NEXT * (f64)letter;
    f32 lift = title_grown(time, out) >= 1.0f && time > TITLE_SPROUT_FROM + 1.0
                   ? fmaxf(roundf(1.4f * title_wave(time - 0.16 * (f64)letter, 3.2, 0.0)), 0.0f)
                   : 0.0f;
    f32 feet = TITLE_LETTERS_FEET - lift;
    f32 grown = fmaxf(title_grown(time, sprout ? TITLE_SPROUT_FROM : out), 0.0f);
    if (sprout) {
        const rb_rect under = SEEDLING_PIECES[LETTERS[letter]].source;
        x += (under.width - source.width) * 0.5f;
        feet += TITLE_SPROUT_IN_FOOT - under.height;
    }
    f32 height = source.height * grown;
    return (seedling_title_piece){.piece = LETTERS[index],
                                  .rect = {x, feet - height, source.width, height}};
}

/* ============================================================================
 * Drawing
 * ========================================================================== */

/* World units: how far below a butterfly its shadow is, on the ground. */
#define TITLE_SHADOW_BELOW 9.0f

static void title_draw_butterfly(const seedling_art *art, const seedling_butterfly *butterfly,
                                 rb_renderer *renderer) {
    const rb_color colors[SEEDLING_TITLE_COLORS] = {
        rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f), rb_color_srgb(1.0f, 0.86f, 0.45f, 1.0f),
        rb_color_srgb(0.72f, 0.86f, 1.0f, 1.0f), rb_color_srgb(1.0f, 0.74f, 0.78f, 1.0f)};
    seedling_piece piece =
        butterfly->open ? SEEDLING_PIECE_BUTTERFLY_OPEN : SEEDLING_PIECE_BUTTERFLY_CLOSED;
    const rb_rect source = SEEDLING_PIECES[piece].source;
    f32           shadow = butterfly->open ? 5.0f : 3.0f;
    rb_renderer_draw_quad(renderer, butterfly->at.x - shadow * 0.5f,
                          butterfly->at.y + TITLE_SHADOW_BELOW, shadow, 2.0f,
                          rb_color_srgb(0.16f, 0.13f, 0.2f, 0.22f));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {butterfly->at.x - source.width * 0.5f,
                                                            butterfly->at.y - source.height * 0.5f,
                                                            source.width, source.height},
                                                   .texture = art->pieces,
                                                   .source = source,
                                                   .color = colors[butterfly->color]});
}

void seedling_title_draw_air(const seedling_art *art, const seedling_ground *ground,
                             const rb_camera2d *camera, f64 time, rb_renderer *renderer) {
    RB_ASSERT(art != NULL && ground != NULL && camera != NULL);
    rb_renderer_set_camera(renderer, camera);
    for (u32 i = 0; i < SEEDLING_TITLE_CLOUDS; ++i) {
        seedling_art_draw_piece(art, title_cloud_piece(i), seedling_title_cloud(ground, i, time),
                                1.0f, renderer);
    }
    for (u32 i = 0; i < SEEDLING_TITLE_BUTTERFLIES; ++i) {
        seedling_butterfly butterfly = seedling_title_butterfly(ground, i, time);
        title_draw_butterfly(art, &butterfly, renderer);
    }
    rb_renderer_set_camera(renderer, NULL);
}

void seedling_title_draw_logo(const seedling_art *art, rb_rect rect, f64 time,
                              rb_renderer *renderer) {
    RB_ASSERT(art != NULL);
    const rb_rect bed = SEEDLING_PIECES[SEEDLING_PIECE_LETTER_BED].source;
    const f32     unit = rect.width / bed.width;
    for (u32 i = 0; i < SEEDLING_TITLE_PIECES; ++i) {
        seedling_title_piece piece = seedling_title_get_piece(i, time);
        if (piece.rect.height > 0.0f) {
            seedling_art_draw_piece(art, piece.piece,
                                    (rb_rect){rect.x + piece.rect.x * unit,
                                              rect.y + piece.rect.y * unit, piece.rect.width * unit,
                                              piece.rect.height * unit},
                                    unit, renderer);
        }
    }
    /* Last, over their feet: they come out of it. */
    seedling_art_draw_piece(
        art, SEEDLING_PIECE_LETTER_BED,
        (rb_rect){rect.x, rect.y + rect.height - bed.height * unit, rect.width, bed.height * unit},
        unit, renderer);
}
