/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 3.2, random numbers (ADR 0019, 0042): the seed, points at random spots
 * in random hues; a histogram of integers in [0, 16), bars about level since
 * every value is equally likely; below it, draws by weights 1, 2, 4 and 8,
 * each bar beside a line at the share it should get. Drawn again each frame
 * from the seed alone: if the sequence changed between frames, the points
 * would flicker.
 */
#include "sandbox.h"

#include <math.h>
#include <stdio.h>

#include <reborn/command/command.h>
#include <reborn/core/clock.h>
#include <reborn/core/log.h>
#include <reborn/core/random.h>

#define RANDOM_SIDE    256.0f /* the scatter's square */
#define RANDOM_TOP     64.0f
#define RANDOM_POINTS  1024u
#define RANDOM_BINS    16u
#define RANDOM_DRAWS   16384u /* 1024 per bin on average */
#define RANDOM_BARS_X  304.0f
#define RANDOM_PANEL   120.0f /* each histogram's height: two in the scatter's */
#define RANDOM_BAR_MAX 96.0f  /* units for the tallest bar expected, times 1.25 */
#define RANDOM_LABEL   12.0f  /* a histogram's caption, inside its panel */

/* The weighted histogram: 15000 draws, 1000 for each unit of weight. */
static const u32 RANDOM_WEIGHTS[] = {1, 2, 4, 8};
#define RANDOM_WEIGHTED_DRAWS 15000u

/* Logged with what asked for it: sandbox.seed with that number repeats the picture. */
static void random_set_seed(sandbox_random *random, u64 seed, const char *from) {
    random->previous_seed = random->seed;
    random->seed = seed;
    RB_LOG_INFO("Random seed: %llu (%s)", (unsigned long long)seed, from);
}

static void cmd_seed(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    sandbox_state *game = state;
    u64            seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    random_set_seed(&game->random, seed, "sandbox.seed");
    rb_json_write_u64(rb_command_reply_get_json(reply), "seed", seed);
}

static const rb_command_desc RANDOM_SEED_COMMAND = {
    "sandbox.seed", "<n>", "the random hall's numbers from this seed", 1, 1, cmd_seed};

/* Different on every run. */
static void random_init(sandbox_state *game, rb_app *app) {
    /* A failure is logged; the sandbox goes on without that command. */
    rb_app_register_command(app, &RANDOM_SEED_COMMAND);
    game->random.seed = rb_time_now();
    game->random.previous_seed = game->random.seed;
    RB_LOG_INFO("Random seed: %llu", (unsigned long long)game->random.seed);
}

static void random_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    rb_platform    *platform = rb_app_get_platform(app);
    sandbox_random *random = &game->random;
    if (rb_key_was_pressed(platform, RB_KEY_R)) {
        random_set_seed(random, rb_time_now(), "R");
    }
    if (rb_key_was_pressed(platform, RB_KEY_B)) {
        random_set_seed(random, random->previous_seed, "B, the previous one");
    }
}

/*
 * Bars of `counts` in a panel at `top`, scaled so the largest expected one
 * fills four fifths of it; a yellow line across each bar at what it should
 * reach. Bars too tall for the panel stop at its top.
 */
static void random_draw_histogram(const sandbox_view *view, f32 top, const u32 *counts,
                                  const u32 *expected, u32 bins, const char *label) {
    rb_renderer *renderer = view->renderer;
    const f32    width = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - RANDOM_BARS_X;
    const f32    bottom = top + RANDOM_PANEL;
    const f32    bar_width = width / (f32)bins;
    u32          largest = 0;
    for (u32 i = 0; i < bins; ++i) {
        largest = expected[i] > largest ? expected[i] : largest;
    }
    const f32 scale = RANDOM_BAR_MAX / ((f32)largest * 1.25f);
    sandbox_draw_panel(renderer, RANDOM_BARS_X, top, width, RANDOM_PANEL);
    for (u32 i = 0; i < bins; ++i) {
        f32 x = RANDOM_BARS_X + (f32)i * bar_width;
        f32 bar = fminf((f32)counts[i] * scale, RANDOM_PANEL - RANDOM_LABEL);
        rb_renderer_draw_quad(renderer, x, bottom - bar, bar_width - 2.0f, bar,
                              rb_color_srgb(0.4f, 0.75f, 1.0f, 1.0f));
        rb_renderer_draw_quad(renderer, x, bottom - (f32)expected[i] * scale - 1.0f,
                              bar_width - 2.0f, 2.0f, SANDBOX_YELLOW);
    }
    if (view->font != NULL) {
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, RANDOM_BARS_X + 4.0f, top + 3.0f, &caption, label);
    }
}

static void random_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    bottom = RANDOM_TOP + RANDOM_SIDE;
    rb_rng       rng = rb_rng_make(game->random.seed);

    if (view->font != NULL) {
        char seed[40];
        snprintf(seed, sizeof(seed), "SEED %llu", (unsigned long long)game->random.seed);
        rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
        rb_text_draw(renderer, left, 40.0f, &value, seed);
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, left, bottom + 8.0f, &caption, "1024 points from the seed");
        rb_text_draw(renderer, RANDOM_BARS_X, bottom + 8.0f, &caption,
                     "lines: what each bar should reach");
    }

    sandbox_draw_panel(renderer, left, RANDOM_TOP, RANDOM_SIDE, RANDOM_SIDE);
    for (u32 i = 0; i < RANDOM_POINTS; ++i) {
        f32 x = rb_rng_range_f32(&rng, 0.0f, RANDOM_SIDE - 2.0f);
        f32 y = rb_rng_range_f32(&rng, 0.0f, RANDOM_SIDE - 2.0f);
        rb_renderer_draw_quad(renderer, left + x, RANDOM_TOP + y, 2.0f, 2.0f,
                              sandbox_hsv(rb_rng_f32(&rng), 0.6f, 1.0f));
    }

    u32 counts[RANDOM_BINS] = {0};
    for (u32 i = 0; i < RANDOM_DRAWS; ++i) {
        ++counts[rb_rng_range_u32(&rng, 0, RANDOM_BINS)];
    }
    u32 expected[RANDOM_BINS];
    for (u32 i = 0; i < RANDOM_BINS; ++i) {
        expected[i] = RANDOM_DRAWS / RANDOM_BINS;
    }
    random_draw_histogram(view, RANDOM_TOP, counts, expected, RANDOM_BINS,
                          "16384 integers in [0, 16)");

    u32 weighted[RB_ARRAY_COUNT(RANDOM_WEIGHTS)] = {0};
    u32 shares[RB_ARRAY_COUNT(RANDOM_WEIGHTS)];
    u32 total = 0;
    for (u32 i = 0; i < RB_ARRAY_COUNT(RANDOM_WEIGHTS); ++i) {
        total += RANDOM_WEIGHTS[i];
    }
    for (u32 i = 0; i < RANDOM_WEIGHTED_DRAWS; ++i) {
        ++weighted[rb_rng_pick_weighted(&rng, RANDOM_WEIGHTS, RB_ARRAY_COUNT(RANDOM_WEIGHTS))];
    }
    for (u32 i = 0; i < RB_ARRAY_COUNT(RANDOM_WEIGHTS); ++i) {
        shares[i] = RANDOM_WEIGHTED_DRAWS / total * RANDOM_WEIGHTS[i];
    }
    random_draw_histogram(view, bottom - RANDOM_PANEL, weighted, shares,
                          RB_ARRAY_COUNT(RANDOM_WEIGHTS), "15000 draws by weights 1, 2, 4, 8");
}

const sandbox_hall SANDBOX_HALL_RANDOM = {
    .name = "random",
    .title = "RANDOM NUMBERS",
    .keys = "R new seed  B the previous",
    .init = random_init,
    .update = random_update,
    .draw = random_draw,
};
