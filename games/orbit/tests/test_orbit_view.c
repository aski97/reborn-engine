/*
 * Orbit's view layer without a window: drawing between two states
 * (ADR 0030), the effects, the HUD's scale (ADR 0021) and the window icon
 * (ADR 0020).
 */
#include "rb_test.h"

#include "orbit_view.h"

#define EXPECT_F32_NEAR(a, b, eps) RB_EXPECT_NEAR((f64)(a), (f64)(b), (f64)(eps))

static orbit_state any_state(void) {
    orbit_state state;
    orbit_start(&state, &orbit_default_tuning, 1);
    return state;
}

/* ============================================================================
 * Blending
 * ========================================================================== */

RB_TEST(orbit_view, blend_draws_alpha_of_the_way_between_two_states) {
    orbit_state previous = any_state();
    orbit_state current = previous;
    previous.ball = (rb_vec2){8.0f, 4.0f};
    current.ball = (rb_vec2){8.2f, 3.9f};
    previous.ring_radius = 3.0f;
    current.ring_radius = 2.9f;
    previous.arc_angle = 0.5f;
    current.arc_angle = 0.7f;
    orbit_pose pose = orbit_view_blend(&previous, &current, 0.25f);
    EXPECT_F32_NEAR(pose.ball.x, 8.05f, 1e-5f);
    EXPECT_F32_NEAR(pose.ball.y, 3.975f, 1e-5f);
    EXPECT_F32_NEAR(pose.ring_radius, 2.975f, 1e-5f);
    EXPECT_F32_NEAR(pose.arc_angle, 0.55f, 1e-5f);
    /* 0 is the previous state, exactly: what a jump sets both to. */
    pose = orbit_view_blend(&previous, &current, 0.0f);
    EXPECT_F32_NEAR(pose.ball.x, 8.0f, 0.0f);
    EXPECT_F32_NEAR(pose.arc_angle, 0.5f, 0.0f);
}

/* Across +-pi the arc goes the shorter way: halfway from 3.10 to -3.10 is pi, not 0. */
RB_TEST(orbit_view, blend_turns_the_arc_the_shorter_way) {
    orbit_state previous = any_state();
    orbit_state current = previous;
    previous.arc_angle = 3.10f;
    current.arc_angle = -3.10f;
    orbit_pose pose = orbit_view_blend(&previous, &current, 0.5f);
    EXPECT_F32_NEAR(fabsf(pose.arc_angle), RB_PI, 1e-5f);
    /* And the other way round. */
    pose = orbit_view_blend(&current, &previous, 0.25f);
    EXPECT_F32_NEAR(pose.arc_angle, rb_angle_wrap(-3.10f - 0.25f * (2.0f * RB_PI - 6.2f)), 1e-5f);
}

/* ============================================================================
 * Effects
 * ========================================================================== */

static orbit_events one_event(orbit_event event) {
    orbit_events events = {.count = 1};
    events.items[0] = event;
    return events;
}

static const orbit_events no_events = {0};

static u32 effects_of(const orbit_view *view, orbit_effect_type type) {
    u32 count = 0;
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        count += view->effects[i].type == type;
    }
    return count;
}

/* Where the ball touched: its center at the contact, pushed out by its radius. */
RB_TEST(orbit_view, a_bounce_sparks_where_the_ball_touched_and_flashes_the_arc) {
    orbit_view   view = {0};
    orbit_state  state = any_state();
    orbit_events events = one_event(
        (orbit_event){.type = ORBIT_EVENT_BOUNCED, .point = {8.0f, 0.82f}, .angle = -RB_PI * 0.5f});
    orbit_view_update(&view, &state, &events, 0.0f);
    RB_REQUIRE_EQ_UINT(effects_of(&view, ORBIT_EFFECT_SPARK), 1);
    EXPECT_F32_NEAR(view.effects[0].point.x, 8.0f, 1e-5f);
    EXPECT_F32_NEAR(view.effects[0].point.y, 0.82f - orbit_default_tuning.ball_radius, 1e-5f);
    RB_EXPECT(view.arc_flash > 0.0f);
}

RB_TEST(orbit_view, a_miss_bursts_and_effects_end_with_time) {
    orbit_view   view = {0};
    orbit_state  state = any_state();
    orbit_events events = one_event((orbit_event){.type = ORBIT_EVENT_MISSED, .angle = 0.0f});
    orbit_view_update(&view, &state, &events, 0.0f);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_BURST), 1);
    orbit_view_update(&view, &state, &no_events, 0.3f);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_BURST), 1);
    orbit_view_update(&view, &state, &no_events, 0.3f);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_BURST), 0);
}

/* Paused, the effects hold: the picture under PAUSED is the one the player left. */
RB_TEST(orbit_view, paused_the_effects_hold) {
    orbit_view   view = {0};
    orbit_state  state = any_state();
    orbit_events events = one_event((orbit_event){.type = ORBIT_EVENT_BOUNCED});
    orbit_view_update(&view, &state, &events, 0.0f);
    state.paused = true;
    orbit_view_update(&view, &state, &no_events, 10.0f);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_SPARK), 1);
    RB_EXPECT(view.arc_flash > 0.0f);
}

/* Full: the newest takes the place of the one nearest its end. */
RB_TEST(orbit_view, a_full_view_gives_up_the_oldest_effect) {
    orbit_view  view = {0};
    orbit_state state = any_state();
    for (u32 i = 0; i < ORBIT_MAX_EFFECTS; ++i) {
        orbit_events events = one_event((orbit_event){.type = ORBIT_EVENT_BOUNCED});
        orbit_view_update(&view, &state, &events, 0.01f);
    }
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_SPARK), ORBIT_MAX_EFFECTS);
    orbit_events events = one_event((orbit_event){.type = ORBIT_EVENT_MISSED});
    orbit_view_update(&view, &state, &events, 0.0f);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_BURST), 1);
    RB_EXPECT_EQ_UINT(effects_of(&view, ORBIT_EFFECT_SPARK), ORBIT_MAX_EFFECTS - 1);
}

/* ============================================================================
 * HUD and icon
 * ========================================================================== */

RB_TEST(orbit_view, hud_scale_is_one_per_180_pixels_at_least_one) {
    EXPECT_F32_NEAR(orbit_view_hud_scale(720.0f), 4.0f, 0.0f);
    EXPECT_F32_NEAR(orbit_view_hud_scale(1080.0f), 6.0f, 0.0f);
    EXPECT_F32_NEAR(orbit_view_hud_scale(719.0f), 3.0f, 0.0f);
    EXPECT_F32_NEAR(orbit_view_hud_scale(359.0f), 1.0f, 0.0f);
    EXPECT_F32_NEAR(orbit_view_hud_scale(0.0f), 1.0f, 0.0f);
}

static const u8 *pixel(const u8 *pixels, u32 side, u32 x, u32 y) {
    return &pixels[(y * side + x) * 4];
}

RB_TEST(orbit_view, icon_shows_a_ball_an_arc_and_a_ring_on_a_rounded_tile) {
    static u8 pixels[32 * 32 * 4];
    orbit_view_draw_icon(32, pixels);
    /* Outside the rounded corner: transparent. */
    RB_EXPECT_EQ_UINT(pixel(pixels, 32, 0, 0)[3], 0);
    /* The ball, right of and below the middle: yellow, opaque. */
    const u8 *ball = pixel(pixels, 32, 19, 18);
    RB_EXPECT_EQ_UINT(ball[0], 255);
    RB_EXPECT_EQ_UINT(ball[1], 217);
    RB_EXPECT_EQ_UINT(ball[3], 255);
    /* The arc, along the top. */
    const u8 *arc = pixel(pixels, 32, 16, 5);
    RB_EXPECT_EQ_UINT(arc[0], 77);
    RB_EXPECT_EQ_UINT(arc[2], 255);
    /* The ring, at the bottom: lighter than the tile, darker than the border. */
    const u8 *ring = pixel(pixels, 32, 16, 25);
    RB_EXPECT(ring[0] > 50 && ring[0] < 90);
    /* The middle of the left edge: the light border. */
    RB_EXPECT_EQ_UINT(pixel(pixels, 32, 0, 16)[0], 96);
}

/* Same picture at every size: the small one is not a crop of the large one. */
RB_TEST(orbit_view, icon_scales_with_its_side) {
    static u8 small[16 * 16 * 4];
    static u8 large[64 * 64 * 4];
    orbit_view_draw_icon(16, small);
    orbit_view_draw_icon(64, large);
    RB_EXPECT_EQ_UINT(pixel(large, 64, 38, 37)[0], 255);
    RB_EXPECT_EQ_UINT(pixel(large, 64, 32, 10)[0], 77);
    RB_EXPECT_EQ_UINT(pixel(small, 16, 0, 0)[3], 0);
    RB_EXPECT_EQ_UINT(pixel(large, 64, 0, 0)[3], 0);
    /* At 16 pixels the ball still shows: its middle pixel is mostly yellow. */
    RB_EXPECT(pixel(small, 16, 9, 9)[0] > 200);
}
