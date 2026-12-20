/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Hall 3.2, random numbers: the seed, points at random spots in random hues; a
 * histogram of integers in [0, 16), bars about level since every value is
 * equally likely; below it, draws by weights 1, 2, 4 and 8; a line across each
 * bar where it should reach. Last, the noise of the same seed, moving on game
 * time: random too, but each value near the one before. The numbers are drawn
 * again each frame from the seed alone: if the sequence changed between frames,
 * the points would flicker.
 */
#include "sandbox.h"

#include <math.h>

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
#define RANDOM_PANEL   80.0f /* each panel on the right: three in the scatter's height */
#define RANDOM_GAP     8.0f  /* between two of them */
#define RANDOM_BAR_MAX 64.0f /* units for 1.25 times the tallest bar expected */
#define RANDOM_LABEL   12.0f /* a panel's caption, inside it */

/* The noise: how much of it the panel shows, how fast it moves. */
#define RANDOM_NOISE_SPAN  16.0f /* values across the panel */
#define RANDOM_NOISE_SPEED 2.0f  /* values a second */
#define RANDOM_NOISE_DOTS  320u

/* The weighted histogram: 15000 draws, 1000 for each unit of weight. */
static const u32 RANDOM_WEIGHTS[] = {1, 2, 4, 8};
#define RANDOM_WEIGHTED_DRAWS 15000u

/* Logged with what asked for it: sandbox.seed with that number repeats the picture. */
static void random_set_seed(sandbox_random *random, u64 seed, rb_string from) {
    random->previous_seed = random->seed;
    random->seed = seed;
    RB_LOG_INFO("Random seed: %llu (" RB_STRING_FMT ")", (unsigned long long)seed,
                RB_STRING_ARG(from));
}

static void cmd_seed(void *state, rb_app *app, const rb_command_args *args,
                     rb_command_reply *reply) {
    (void)app;
    sandbox_state *game = state;
    u64            seed;
    if (!rb_command_arg_u64(args, 0, &seed, reply)) {
        return;
    }
    random_set_seed(&game->random, seed, RB_STRING("sandbox.seed"));
    rb_json_write_u64(rb_command_reply_get_json(reply), RB_STRING("seed"), seed);
}

static const rb_command_desc RANDOM_SEED_COMMAND = {
    RB_STRING("sandbox.seed"),
    RB_STRING("<n>"),
    RB_STRING("the random hall's numbers from this seed"),
    1,
    1,
    cmd_seed};

/* Different on every run. */
static void random_init(sandbox_state *game, rb_app *app) {
    /* A failure is logged; the sandbox goes on without that command. */
    rb_app_register_command(app, &RANDOM_SEED_COMMAND);
    game->random.seed = rb_time_now();
    game->random.previous_seed = game->random.seed;
    RB_LOG_INFO("Random seed: %llu", (unsigned long long)game->random.seed);
}

static void random_key(sandbox_state *game, rb_app *app, rb_key key) {
    (void)app;
    sandbox_random *random = &game->random;
    if (key == RB_KEY_R) {
        random_set_seed(random, rb_time_now(), RB_STRING("R"));
    } else if (key == RB_KEY_B) {
        random_set_seed(random, random->previous_seed, RB_STRING("B, the previous one"));
    }
}

/*
 * Bars of `counts` in a panel at `top`, scaled so the largest expected one
 * takes about two thirds of it; a yellow line across each bar at what it should
 * reach. Bars too tall stop under the panel's label.
 */
static void random_draw_histogram(const sandbox_view *view, f32 top, const u32 *counts,
                                  const u32 *expected, u32 bins, rb_string label) {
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

/* The noise as dots, the newest value on the right. */
static void random_draw_noise(const sandbox_view *view, f32 top, u32 seed) {
    rb_renderer *renderer = view->renderer;
    const f32    width = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - RANDOM_BARS_X;
    const f32    reach = (RANDOM_PANEL - RANDOM_LABEL) * 0.5f - 2.0f;
    const f32    middle = top + RANDOM_PANEL - reach - 2.0f;
    f64          steps = (f64)rb_app_get_step_index(view->app) + view->alpha;
    f32          newest = (f32)(steps / SANDBOX_UPDATE_RATE) * RANDOM_NOISE_SPEED;
    sandbox_draw_panel(renderer, RANDOM_BARS_X, top, width, RANDOM_PANEL);
    rb_renderer_draw_quad(renderer, RANDOM_BARS_X, middle, width, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.15f));
    for (u32 i = 0; i < RANDOM_NOISE_DOTS; ++i) {
        f32 share = (f32)i / (f32)(RANDOM_NOISE_DOTS - 1);
        f32 value = rb_noise_1d(seed, newest - RANDOM_NOISE_SPAN * (1.0f - share));
        rb_renderer_draw_quad(renderer, RANDOM_BARS_X + share * (width - 2.0f),
                              middle - value * reach - 1.0f, 2.0f, 2.0f,
                              rb_color_srgb(0.4f, 0.75f, 1.0f, 1.0f));
    }
    if (view->font != NULL) {
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, RANDOM_BARS_X + 4.0f, top + 3.0f, &caption,
                     RB_STRING("smooth noise of the seed, over time"));
    }
}

static void random_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    bottom = RANDOM_TOP + RANDOM_SIDE;
    rb_rng       rng = rb_rng_make(game->random.seed);

    if (view->font != NULL) {
        rb_string seed =
            rb_string_format(view->frame, "SEED %llu", (unsigned long long)game->random.seed);
        rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
        rb_text_draw(renderer, left, 40.0f, &value, seed);
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, left, bottom + 8.0f, &caption,
                     RB_STRING("1024 points from the seed"));
        rb_text_draw(renderer, RANDOM_BARS_X, bottom + 8.0f, &caption,
                     RB_STRING("yellow: what each bar should reach"));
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
                          RB_STRING("16384 integers in [0, 16)"));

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
    random_draw_histogram(view, RANDOM_TOP + RANDOM_PANEL + RANDOM_GAP, weighted, shares,
                          RB_ARRAY_COUNT(RANDOM_WEIGHTS),
                          RB_STRING("15000 draws by weights 1, 2, 4, 8"));
    random_draw_noise(view, bottom - RANDOM_PANEL, (u32)game->random.seed);
}

const sandbox_hall SANDBOX_HALL_RANDOM = {
    .name = RB_STRING("random"),
    .title = RB_STRING("RANDOM NUMBERS"),
    .keys = RB_STRING("R new seed  B the previous"),
    .init = random_init,
    .draw = random_draw,
    .key = random_key,
};
