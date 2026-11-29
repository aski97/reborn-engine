/*
 * Hall 3.2, random numbers (ADR 0019): the seed, points at random spots in
 * random hues, and a histogram of integers in [0, 16), bars about level since
 * every value is equally likely. Drawn again each frame from the seed alone:
 * if the sequence changed between frames, the points would flicker.
 */
#include "sandbox.h"

#include <stdio.h>

#include <reborn/clock.h>
#include <reborn/log.h>
#include <reborn/random.h>

#define RANDOM_SIDE    256.0f /* the scatter's square */
#define RANDOM_TOP     64.0f
#define RANDOM_POINTS  1024u
#define RANDOM_BINS    16u
#define RANDOM_DRAWS   16384u /* 1024 per bin on average */
#define RANDOM_BARS_X  304.0f
#define RANDOM_BAR_MAX 200.0f /* units for 1.5 times the average */

/* Different on every run, and logged: that number repeats the run. */
static void random_init(sandbox_state *game, rb_app *app) {
    (void)app;
    game->random.seed = rb_time_now();
    game->random.previous_seed = game->random.seed;
    RB_LOG_INFO("Random seed: %llu", (unsigned long long)game->random.seed);
}

static void random_update(sandbox_state *game, rb_app *app, f32 dt) {
    (void)dt;
    rb_platform_state *platform = rb_app_platform(app);
    sandbox_random    *random = &game->random;
    if (rb_key_was_pressed(platform, RB_KEY_R)) {
        random->previous_seed = random->seed;
        random->seed = rb_time_now();
        RB_LOG_INFO("Random seed: %llu (R)", (unsigned long long)random->seed);
    }
    if (rb_key_was_pressed(platform, RB_KEY_B)) {
        u64 seed = random->seed;
        random->seed = random->previous_seed;
        random->previous_seed = seed;
        RB_LOG_INFO("Random seed: %llu, back to the previous one (B)",
                    (unsigned long long)random->seed);
    }
}

static void random_draw(const sandbox_state *game, const sandbox_view *view) {
    rb_renderer *renderer = view->renderer;
    const f32    left = SANDBOX_HALL_MARGIN;
    const f32    bottom = RANDOM_TOP + RANDOM_SIDE;
    rb_rng       rng = rb_rng_create(game->random.seed);

    if (view->font != NULL) {
        char seed[40];
        snprintf(seed, sizeof(seed), "SEED %llu", (unsigned long long)game->random.seed);
        rb_text_style value = sandbox_style(view->font, 2.0f * SANDBOX_FONT_SIZE, SANDBOX_WHITE);
        rb_text_draw(renderer, left, 40.0f, &value, seed);
        rb_text_style caption = sandbox_style(view->font, SANDBOX_FONT_SIZE, SANDBOX_GRAY);
        rb_text_draw(renderer, left, bottom + 8.0f, &caption, "1024 points from the seed");
        rb_text_draw(renderer, RANDOM_BARS_X, bottom + 8.0f, &caption,
                     "16384 integers in [0, 16): one bar each");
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
    const f32 width = SANDBOX_HALL_WIDTH - SANDBOX_HALL_MARGIN - RANDOM_BARS_X;
    const f32 average = (f32)RANDOM_DRAWS / (f32)RANDOM_BINS;
    const f32 bar_width = width / (f32)RANDOM_BINS;
    sandbox_draw_panel(renderer, RANDOM_BARS_X, RANDOM_TOP, width, RANDOM_SIDE);
    for (u32 i = 0; i < RANDOM_BINS; ++i) {
        f32 bar = (f32)counts[i] / (average * 1.5f) * RANDOM_BAR_MAX;
        bar = bar < RANDOM_BAR_MAX ? bar : RANDOM_BAR_MAX;
        rb_renderer_draw_quad(renderer, RANDOM_BARS_X + (f32)i * bar_width, bottom - bar,
                              bar_width - 2.0f, bar, rb_color_srgb(0.4f, 0.75f, 1.0f, 1.0f));
    }
    /* The average's level: the bars should hover around it. */
    rb_renderer_draw_quad(renderer, RANDOM_BARS_X, bottom - RANDOM_BAR_MAX / 1.5f, width, 1.0f,
                          rb_color_srgb(1.0f, 1.0f, 1.0f, 0.5f));
}

const sandbox_hall sandbox_hall_random = {
    .name = "random",
    .title = "RANDOM NUMBERS",
    .keys = "R new seed  B the previous",
    .init = random_init,
    .update = random_update,
    .draw = random_draw,
};
