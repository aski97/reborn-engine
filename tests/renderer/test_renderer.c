/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The renderer over any backend: what reaches it, what never does. On the null
 * backend, and on one of the test's own that writes down what it is given: a
 * window is enough, no GPU. What ends up on the screen is in test_vulkan_renderer.c.
 */
#include "rb_test.h"

#include <math.h>

#include <reborn/core/clock.h>

#include "failing_allocator.h"
#include "platform/platform_internal.h"
#include "renderer/renderer_internal.h"
#include "renderer/renderer_state.h"
#include "window_fixture.h"

/* ============================================================================
 * Recording backend
 *
 * Its frames are 200 x 100 pixels, whatever the window's size.
 * ========================================================================== */

#define RECORD_WIDTH            200
#define RECORD_HEIGHT           100
#define RECORD_TEXTURE_SIZE_MAX 64

#define RECORD_MAX_BATCHES 16

typedef struct record_batch {
    rb_renderer_shape shape;
    u32               texture;
    u32               count;
    f32               scale; /* of the space it was drawn in */
    u32               clip_width;
} record_batch;

typedef struct record_state {
    rb_renderer_frame_desc frame;
    rb_renderer_space      space;
    /* The batches since the backend started, the first RECORD_MAX_BATCHES. */
    record_batch batches[RECORD_MAX_BATCHES];
    u32          batch_count;
    /* The last shape of each kind. */
    rb_renderer_quad       quad;
    rb_renderer_edged_quad edged_quad;
    rb_renderer_circle     circle;
    u32                    vsync_changes;
    bool                   filled[RB_RENDERER_TEXTURE_SLOTS];
} record_state;

/* What a backend that cannot start is asked: its state is gone by then. */
static u32  g_record_startups;
static u32  g_record_shutdowns;
static bool g_record_startup_fails;
static bool g_record_texture_fails;

static bool record_startup(void *state, const rb_renderer_backend_desc *desc,
                           u32 *max_texture_size) {
    (void)state;
    (void)desc;
    ++g_record_startups;
    *max_texture_size = RECORD_TEXTURE_SIZE_MAX;
    return !g_record_startup_fails;
}

static void record_shutdown(void *state) {
    (void)state;
    ++g_record_shutdowns;
}

static bool record_begin_frame(void *state, const rb_renderer_frame_desc *desc, u32 *width,
                               u32 *height) {
    record_state *record = state;
    record->frame = *desc;
    *width = RECORD_WIDTH;
    *height = RECORD_HEIGHT;
    return true;
}

static void record_end_frame(void *state) {
    (void)state;
}

static void record_set_space(void *state, const rb_renderer_space *space) {
    record_state *record = state;
    record->space = *space;
}

static void record_draw_batch(void *state, const rb_renderer_batch *batch) {
    record_state *record = state;
    RB_REQUIRE(batch->count > 0 && batch->count <= RB_RENDERER_MAX_BATCH_SHAPES);
    if (record->batch_count < RECORD_MAX_BATCHES) {
        record->batches[record->batch_count] =
            (record_batch){batch->shape, batch->texture, batch->count, record->space.scale.x,
                           record->space.clip.width};
    }
    ++record->batch_count;
    u32 last = batch->count - 1;
    if (batch->shape == RB_RENDERER_SHAPE_QUAD) {
        record->quad = batch->records->quads[last];
    } else if (batch->shape == RB_RENDERER_SHAPE_EDGED_QUAD) {
        record->edged_quad = batch->records->edged_quads[last];
    } else {
        record->circle = batch->records->circles[last];
    }
}

static bool record_create_texture(void *state, u32 slot, const rb_texture_desc *desc) {
    (void)desc;
    record_state *record = state;
    RB_EXPECT(!record->filled[slot]);
    record->filled[slot] = !g_record_texture_fails;
    return !g_record_texture_fails;
}

static void record_destroy_texture(void *state, u32 slot) {
    record_state *record = state;
    RB_EXPECT(record->filled[slot]);
    record->filled[slot] = false;
}

static void record_set_vsync(void *state, rb_vsync vsync) {
    (void)vsync;
    record_state *record = state;
    ++record->vsync_changes;
}

static void record_capture_frame(void *state) {
    (void)state;
}

static const rb_image *record_get_captured_image(const void *state) {
    (void)state;
    return NULL;
}

static rb_renderer_info record_get_info(const void *state) {
    (void)state;
    return (rb_renderer_info){0};
}

static rb_renderer_validation_stats record_get_validation_stats(const void *state) {
    (void)state;
    return (rb_renderer_validation_stats){0};
}

static const rb_renderer_backend RECORD_BACKEND = {
    .name = RB_STRING("record"),
    .state_size = sizeof(record_state),
    .startup = record_startup,
    .shutdown = record_shutdown,
    .begin_frame = record_begin_frame,
    .end_frame = record_end_frame,
    .set_space = record_set_space,
    .draw_batch = record_draw_batch,
    .create_texture = record_create_texture,
    .destroy_texture = record_destroy_texture,
    .set_vsync = record_set_vsync,
    .capture_frame = record_capture_frame,
    .get_captured_image = record_get_captured_image,
    .get_info = record_get_info,
    .get_validation_stats = record_get_validation_stats,
};

/* A window with the recording backend on it; NULL leaves nothing open. Closed by the fixture. */
static rb_renderer *open_recording(rb_test_window *test) {
    g_record_startups = 0;
    g_record_shutdowns = 0;
    g_record_startup_fails = false;
    g_record_texture_fails = false;
    if (!rb_test_window_open(test)) {
        return NULL;
    }
    test->renderer = rb_renderer_startup_on(&RECORD_BACKEND, rb_heap_allocator(),
                                            &(rb_renderer_config){0}, test->platform, test->window);
    if (test->renderer == NULL) {
        rb_test_window_close(test);
    }
    return test->renderer;
}

static const record_state *recorded(const rb_renderer *renderer) {
    return renderer->backend_state;
}

static const u8 PIXELS[4 * 4 * 4];

static rb_texture create_texture(rb_renderer *renderer, u32 width, u32 height) {
    return rb_texture_create(
        renderer, &(rb_texture_desc){.width = width, .height = height, .pixels = PIXELS});
}

/* ============================================================================
 * Startup
 * ========================================================================== */

RB_TEST(renderer, a_backend_that_does_not_exist_fails) {
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    RB_EXPECT(rb_renderer_startup(rb_heap_allocator(),
                                  &(rb_renderer_config){.backend = RB_STRING("paper")},
                                  test.platform, test.window) == NULL);
    rb_test_window_close(&test);
}

/* A window destroyed before startup: a logged failure, not a crash. */
RB_TEST(renderer, stale_window_fails) {
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    rb_window_destroy(test.platform, test.window);
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    RB_EXPECT(rb_renderer_startup(rb_failing_allocator_get(&counting),
                                  &(rb_renderer_config){.backend = RB_STRING("null")},
                                  test.platform, test.window) == NULL);
    RB_EXPECT_EQ_UINT(counting.live_bytes, 0);
    rb_platform_shutdown(test.platform);
}

/* The renderer's own two allocations; a backend's are its tests'. */
RB_TEST(renderer, every_failed_allocation_leaves_nothing) {
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    for (u32 n = 1; n <= 3; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_renderer *renderer = rb_renderer_startup(
            rb_failing_allocator_get(&failing), &(rb_renderer_config){.backend = RB_STRING("null")},
            test.platform, test.window);
        RB_EXPECT_EQ_INT(renderer != NULL, n == 3);
        if (renderer != NULL) {
            rb_renderer_shutdown(renderer);
        }
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    }
    rb_test_window_close(&test);
}

/* Shut down only when it had started: by a failed startup it has already cleaned up. */
RB_TEST(renderer, a_backend_that_fails_leaves_nothing) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_failing_allocator counting;
    rb_failing_allocator_init(&counting, rb_heap_allocator(), 0);
    rb_allocator allocator = rb_failing_allocator_get(&counting);

    g_record_startup_fails = true;
    RB_EXPECT(rb_renderer_startup_on(&RECORD_BACKEND, allocator, &(rb_renderer_config){0},
                                     test.platform, test.window) == NULL);
    RB_EXPECT_EQ_UINT(g_record_startups, 2);
    RB_EXPECT_EQ_UINT(g_record_shutdowns, 0);

    g_record_startup_fails = false;
    g_record_texture_fails = true;
    RB_EXPECT(rb_renderer_startup_on(&RECORD_BACKEND, allocator, &(rb_renderer_config){0},
                                     test.platform, test.window) == NULL);
    RB_EXPECT_EQ_UINT(g_record_shutdowns, 1);
    RB_EXPECT_EQ_UINT(counting.live_bytes, 0);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Null backend
 * ========================================================================== */

RB_TEST(renderer, the_null_backend_runs_frames_and_draws_nothing) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_draw_quad(renderer, 10.0f, 10.0f, 50.0f, 50.0f, rb_color_srgb(1, 0, 0, 1));
    rb_renderer_draw_circle(renderer, &(rb_circle){.radius = 5.0f});
    rb_renderer_capture_frame(renderer);
    rb_renderer_end_frame(renderer);
    RB_EXPECT(rb_renderer_get_captured_image(renderer) == NULL);

    rb_renderer_info info = rb_renderer_get_info(renderer);
    rb_window_size   size = rb_window_get_size(test.platform, test.window);
    RB_EXPECT_EQ_STR(info.backend, "null");
    RB_EXPECT_EQ_STR(info.gpu_name, "none");
    RB_EXPECT_EQ_STR(info.present_mode, "none");
    RB_EXPECT_EQ_UINT(info.width, size.pixel_width);
    RB_EXPECT_EQ_UINT(info.height, size.pixel_height);
    RB_EXPECT(!rb_renderer_get_validation_stats(renderer).enabled);
    rb_test_window_close(&test);
}

RB_TEST(renderer, the_null_backend_begins_no_frame_without_pixels) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    rb_platform_common_window_resized(rb_platform_common_of(test.platform), test.window.id,
                                      (rb_window_size){0});
    RB_EXPECT(!rb_renderer_begin_frame(renderer));
    rb_test_window_close(&test);
}

/* Only from below: a busy machine may make it take longer, never shorter. */
RB_TEST(renderer, the_null_backend_paces_the_loop_with_vsync) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    u64 start = rb_time_now();
    for (u32 i = 0; i < 7; ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_end_frame(renderer);
    }
    /* Six refreshes of a 60 Hz monitor between the first frame and the seventh. */
    RB_EXPECT(rb_time_now() - start >= 6 * (RB_NS_PER_S / 60));
    rb_test_window_close(&test);
}

/* ============================================================================
 * Frames and spaces
 * ========================================================================== */

RB_TEST(renderer, a_frame_begins_with_the_window_size_and_the_linear_clear_color) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.5f, 0.0f, 1.0f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    const rb_renderer_frame_desc *frame = &recorded(renderer)->frame;
    rb_window_size                size = rb_window_get_size(test.platform, test.window);
    RB_EXPECT_EQ_UINT(frame->window_width, size.pixel_width);
    RB_EXPECT_EQ_UINT(frame->window_height, size.pixel_height);
    RB_EXPECT_NEAR(frame->clear_color.r, 0.214041f, 1e-5f);
    RB_EXPECT_NEAR(frame->clear_color.g, 0.0f, 1e-7f);
    RB_EXPECT_NEAR(frame->clear_color.b, 1.0f, 1e-6f);
    rb_test_window_close(&test);
}

/* Its size may still be the old one: what stops the frame is that nobody sees it. */
RB_TEST(renderer, a_minimized_window_begins_no_frame) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_platform_common *common = rb_platform_common_of(test.platform);
    rb_platform_common_window_minimized(common, test.window.id, true);
    RB_EXPECT(!rb_renderer_begin_frame(renderer));
    /* The backend was not even asked. */
    RB_EXPECT_EQ_UINT(recorded(renderer)->frame.window_width, 0);
    rb_platform_common_window_minimized(common, test.window.id, false);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/* From the begin to the end, unless held back; what one frame leaves does not reach the next. */
RB_TEST(renderer, draws_are_allowed_inside_a_frame_unless_held_back) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(!renderer->draws_allowed);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_set_draws_allowed(renderer, false);
    RB_EXPECT(!renderer->draws_allowed);
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->draws_allowed);
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!renderer->draws_allowed);
    rb_test_window_close(&test);
}

static void expect_pixel_space(const rb_renderer *renderer) {
    const rb_renderer_space *space = &recorded(renderer)->space;
    RB_EXPECT_VEC2_NEAR(space->scale, 2.0f / RECORD_WIDTH, 2.0f / RECORD_HEIGHT, 1e-6f);
    RB_EXPECT_VEC2_NEAR(space->offset, -1.0f, -1.0f, 1e-6f);
    RB_EXPECT_EQ_INT(space->clip.x, 0);
    RB_EXPECT_EQ_INT(space->clip.y, 0);
    RB_EXPECT_EQ_UINT(space->clip.width, RECORD_WIDTH);
    RB_EXPECT_EQ_UINT(space->clip.height, RECORD_HEIGHT);
}

/* The frame's size, not the window's, is what pixels are measured in. */
RB_TEST(renderer, every_frame_begins_in_pixels) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){2.0f, 1.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    expect_pixel_space(renderer);
    rb_renderer_set_camera(renderer, &camera);
    RB_EXPECT_VEC2_NEAR(recorded(renderer)->space.scale, 1.0f, 2.0f, 1e-6f);
    rb_renderer_set_camera(renderer, NULL);
    expect_pixel_space(renderer);
    /* Forgotten at the end of the frame: the next one does not inherit it. */
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    expect_pixel_space(renderer);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/* A GPU refuses a clip that begins before the image: it is cut, down to no pixels. */
RB_TEST(renderer, a_viewport_is_clipped_to_the_frame) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    static const struct {
        rb_rect           viewport;
        rb_camera2d_field clip;
    } cases[] = {
        {{20.0f, 10.0f, 50.0f, 50.0f}, {20, 10, 50, 50}},
        {{-30.0f, -10.0f, 50.0f, 50.0f}, {0, 0, 20, 40}},
        {{180.0f, 90.0f, 50.0f, 50.0f}, {180, 90, 20, 10}},
        {{-500.0f, 10.0f, 50.0f, 50.0f}, {0, 10, 0, 50}},
        {{500.0f, 10.0f, 50.0f, 50.0f}, {RECORD_WIDTH, 10, 0, 50}},
    };
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    for (usize i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){1.0f, 1.0f});
        camera.viewport = cases[i].viewport;
        rb_renderer_set_camera(renderer, &camera);
        rb_camera2d_field clip = recorded(renderer)->space.clip;
        RB_EXPECT_EQ_INT(clip.x, cases[i].clip.x);
        RB_EXPECT_EQ_INT(clip.y, cases[i].clip.y);
        RB_EXPECT_EQ_UINT(clip.width, cases[i].clip.width);
        RB_EXPECT_EQ_UINT(clip.height, cases[i].clip.height);
    }
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

static void expect_clip(const rb_renderer *renderer, i32 x, i32 y, u32 width, u32 height) {
    rb_camera2d_field clip = recorded(renderer)->space.clip;
    RB_EXPECT_EQ_INT(clip.x, x);
    RB_EXPECT_EQ_INT(clip.y, y);
    RB_EXPECT_EQ_UINT(clip.width, width);
    RB_EXPECT_EQ_UINT(clip.height, height);
}

RB_TEST(renderer, a_clip_is_whole_pixels_inside_the_frame) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    static const struct {
        rb_rect           rect;
        rb_camera2d_field clip;
    } cases[] = {
        {{20.0f, 10.0f, 50.0f, 40.0f}, {20, 10, 50, 40}},
        {{20.4f, 9.6f, 50.4f, 40.0f}, {20, 10, 51, 40}}, /* the right edge, at 70.8, goes to 71 */
        {{-30.0f, 90.0f, 50.0f, 50.0f}, {0, 90, 20, 10}},
        {{500.0f, 10.0f, 50.0f, 50.0f}, {RECORD_WIDTH, 10, 0, 50}},
        {{20.0f, 10.0f, 0.0f, 40.0f}, {20, 10, 0, 40}},
        {{20.0f, 10.0f, -5.0f, 40.0f}, {20, 10, 0, 40}},
        {{-1e30f, -1e30f, 2e30f, 2e30f}, {0, 0, RECORD_WIDTH, RECORD_HEIGHT}},
        {{NAN, 10.0f, 50.0f, 40.0f}, {0, 10, 0, 40}},
    };
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    for (usize i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        const rb_camera2d_field *clip = &cases[i].clip;
        rb_renderer_set_clip(renderer, &cases[i].rect);
        expect_clip(renderer, clip->x, clip->y, clip->width, clip->height);
    }
    rb_renderer_set_clip(renderer, NULL);
    expect_pixel_space(renderer);
    /* Forgotten at the end of the frame. */
    rb_renderer_set_clip(renderer, &cases[0].rect);
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    expect_pixel_space(renderer);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/* A field of 100 x 100 pixels at (50, 0), 10 units a side: a unit is 10 pixels. */
RB_TEST(renderer, a_clip_is_in_the_space_it_is_set_in_and_stays_there) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){5.0f, 5.0f}, (rb_vec2){10.0f, 10.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_set_clip(renderer, &(rb_rect){1.0f, 2.0f, 4.0f, 3.0f});
    expect_clip(renderer, 60, 20, 40, 30);
    /* Another space: the same pixels. */
    rb_renderer_set_camera(renderer, NULL);
    expect_clip(renderer, 60, 20, 40, 30);
    RB_EXPECT_VEC2_NEAR(recorded(renderer)->space.scale, 2.0f / RECORD_WIDTH, 2.0f / RECORD_HEIGHT,
                        1e-6f);

    /* Half on the bars: only what the camera shows. The clip itself is still whole. */
    rb_renderer_set_clip(renderer, &(rb_rect){20.0f, 10.0f, 60.0f, 50.0f});
    rb_renderer_set_camera(renderer, &camera);
    expect_clip(renderer, 50, 10, 30, 50);
    rb_renderer_set_camera(renderer, NULL);
    expect_clip(renderer, 20, 10, 60, 50);
    /* On the bars alone: nothing. */
    rb_renderer_set_clip(renderer, &(rb_rect){0.0f, 0.0f, 40.0f, 50.0f});
    rb_renderer_set_camera(renderer, &camera);
    RB_EXPECT_EQ_UINT(recorded(renderer)->space.clip.width, 0);
    /* Without one, the camera's field again. */
    rb_renderer_set_clip(renderer, NULL);
    expect_clip(renderer, 50, 0, 100, 100);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

RB_TEST(renderer, the_backend_hears_of_vsync_only_when_it_changes) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_vsync(renderer, RB_VSYNC_ON);
    RB_EXPECT_EQ_UINT(recorded(renderer)->vsync_changes, 0);
    rb_renderer_set_vsync(renderer, RB_VSYNC_OFF);
    rb_renderer_set_vsync(renderer, RB_VSYNC_OFF);
    RB_EXPECT_EQ_UINT(recorded(renderer)->vsync_changes, 1);
    RB_EXPECT_EQ_INT(rb_renderer_get_info(renderer).vsync, RB_VSYNC_OFF);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Textures
 * ========================================================================== */

RB_TEST(renderer, a_texture_lives_until_destroyed) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_texture(renderer, 2, 2);
    RB_EXPECT(texture.id != 0);
    RB_EXPECT(rb_texture_is_valid(renderer, texture));
    RB_EXPECT(recorded(renderer)->filled[rb_handle_index(texture.id)]);

    rb_texture_destroy(renderer, texture);
    RB_EXPECT(!rb_texture_is_valid(renderer, texture));
    RB_EXPECT(!recorded(renderer)->filled[rb_handle_index(texture.id)]);
    /* Stale now: a second destroy never reaches the backend, nor does a zero handle. */
    rb_texture_destroy(renderer, texture);
    rb_texture_destroy(renderer, (rb_texture){0});
    RB_EXPECT(!rb_texture_is_valid(renderer, (rb_texture){0}));
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_texture_knows_its_size_while_it_lives) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_texture(renderer, 4, 2);
    RB_EXPECT_VEC2_NEAR(rb_texture_get_size(renderer, texture), 4.0f, 2.0f, 0.0f);
    RB_EXPECT_VEC2_NEAR(rb_texture_get_size(renderer, (rb_texture){0}), 0.0f, 0.0f, 0.0f);
    rb_texture_destroy(renderer, texture);
    RB_EXPECT_VEC2_NEAR(rb_texture_get_size(renderer, texture), 0.0f, 0.0f, 0.0f);
    rb_test_window_close(&test);
}

/* Those a game made, not the renderer's white one; without a GPU too. */
RB_TEST(renderer, the_info_counts_the_textures_alive) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "null");
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).texture_count, 0);
    rb_texture       first = create_texture(renderer, 4, 4);
    rb_texture       second = create_texture(renderer, 2, 2);
    rb_renderer_info info = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(info.texture_count, 2);
    RB_EXPECT_EQ_UINT(info.texture_bytes, 0);
    rb_texture_destroy(renderer, first);
    rb_texture_destroy(renderer, first); /* stale: counted once */
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).texture_count, 1);
    rb_texture_destroy(renderer, second);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).texture_count, 0);
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_texture_that_cannot_be_made_takes_no_slot) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    const u32 over = RECORD_TEXTURE_SIZE_MAX + 1;
    const u32 sizes[][2] = {{0, 2}, {2, 0}, {over, 1}, {1, over}};
    for (usize i = 0; i < RB_ARRAY_COUNT(sizes); ++i) {
        /* Refused before the pixels are read. */
        RB_EXPECT_EQ_UINT(create_texture(renderer, sizes[i][0], sizes[i][1]).id, 0);
    }
    g_record_texture_fails = true;
    RB_EXPECT_EQ_UINT(create_texture(renderer, 2, 2).id, 0);
    RB_EXPECT_EQ_UINT(rb_handle_pool_get_count(&renderer->textures), 0);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Draws
 * ========================================================================== */

/* Zero and stale handles get the same slot, which no game's texture can have. */
RB_TEST(renderer, a_sprite_without_a_texture_is_drawn_with_the_white_one) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture stale = create_texture(renderer, 4, 4);
    rb_texture_destroy(renderer, stale);
    const rb_texture none[] = {{0}, stale};
    for (u32 i = 0; i < RB_ARRAY_COUNT(none); ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = {1.0f, 2.0f, 3.0f, 4.0f}, .texture = none[i]});
        rb_renderer_end_frame(renderer);
        RB_REQUIRE(recorded(renderer)->batch_count == i + 1);
        const record_batch *batch = &recorded(renderer)->batches[i];
        RB_EXPECT_EQ_INT(batch->shape, RB_RENDERER_SHAPE_QUAD);
        RB_EXPECT_EQ_UINT(batch->texture, RB_RENDERER_MAX_TEXTURES);
        RB_EXPECT(recorded(renderer)->filled[batch->texture]);
        RB_EXPECT_RECT_NEAR(recorded(renderer)->quad.source, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f);
    }
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_sprite_shows_its_region_of_its_texture) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    (void)create_texture(renderer, 2, 2);
    rb_texture texture = create_texture(renderer, 4, 2);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {1.0f, 2.0f, 30.0f, 40.0f},
                                                   .texture = texture,
                                                   .source = {1.0f, 1.0f, 2.0f, 1.0f}});
    rb_renderer_end_frame(renderer);
    const rb_renderer_quad *quad = &recorded(renderer)->quad;
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[0].texture, rb_handle_index(texture.id));
    RB_EXPECT_RECT_NEAR(quad->source, 1.0f, 1.0f, 2.0f, 1.0f, 0.0f);
    RB_EXPECT_VEC2_NEAR(quad->corners.origin, 1.0f, 2.0f, 1e-6f);
    RB_EXPECT_VEC2_NEAR(quad->corners.axis_x, 30.0f, 0.0f, 1e-6f);
    RB_EXPECT_VEC2_NEAR(quad->corners.axis_y, 0.0f, 40.0f, 1e-6f);
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_sprite_is_placed_by_its_center_and_flipped) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_texture(renderer, 4, 2);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {50.0f, 40.0f, 30.0f, 20.0f},
                                                   .centered = true,
                                                   .texture = texture,
                                                   .source = {1.0f, 0.0f, 1.0f, 1.0f},
                                                   .flip_x = true});
    rb_renderer_end_frame(renderer);
    const rb_renderer_quad *quad = &recorded(renderer)->quad;
    RB_EXPECT_RECT_NEAR(quad->source, 2.0f, 0.0f, -1.0f, 1.0f, 0.0f);
    RB_EXPECT_VEC2_NEAR(quad->corners.origin, 35.0f, 30.0f, 1e-6f);
    RB_EXPECT_VEC2_NEAR(quad->corners.axis_x, 30.0f, 0.0f, 1e-6f);
    rb_test_window_close(&test);
}

/* Through a camera 2 units wide over 200 pixels, a pixel is a hundredth of a unit. */
RB_TEST(renderer, soft_edges_know_the_size_of_a_pixel) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_sprite   rounded = {.rect = {0.0f, 0.0f, 1.0f, 1.0f}, .corner_radius = 0.25f};
    rb_circle   circle = {.radius = 0.5f};
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){2.0f, 1.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_draw_sprite(renderer, &rounded);
    rb_renderer_set_camera(renderer, &camera);
    RB_EXPECT_NEAR(recorded(renderer)->edged_quad.pixel_size, 1.0f, 1e-6f);
    rb_renderer_draw_sprite(renderer, &rounded);
    rb_renderer_draw_circle(renderer, &circle);
    /* With no radius there is nothing to draw: the backend is not asked. */
    rb_renderer_draw_circle(renderer, &(rb_circle){0});
    rb_renderer_end_frame(renderer);
    RB_EXPECT_NEAR(recorded(renderer)->edged_quad.edges.corner_radius, 0.25f, 1e-6f);
    RB_EXPECT_NEAR(recorded(renderer)->edged_quad.pixel_size, 0.01f, 1e-6f);
    RB_EXPECT_NEAR(recorded(renderer)->circle.shape.extent, 0.51f, 1e-6f);
    RB_REQUIRE(recorded(renderer)->batch_count == 3);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[2].count, 1);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Batches
 * ========================================================================== */

static void draw_textured(rb_renderer *renderer, rb_texture texture) {
    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = {0.0f, 0.0f, 8.0f, 8.0f}, .texture = texture});
}

/* Another kind of shape, another texture: a new batch, and never a different order. */
RB_TEST(renderer, shapes_alike_in_a_row_share_a_batch) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture a = create_texture(renderer, 4, 4);
    rb_texture b = create_texture(renderer, 4, 4);
    rb_sprite  bordered = {.rect = {0.0f, 0.0f, 8.0f, 8.0f}, .texture = b, .border_width = 1.0f};
    rb_circle  circle = {.radius = 4.0f};
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    draw_textured(renderer, a);
    draw_textured(renderer, a);
    draw_textured(renderer, a);
    draw_textured(renderer, b);
    rb_renderer_draw_sprite(renderer, &bordered);
    rb_renderer_draw_sprite(renderer, &bordered);
    rb_renderer_draw_circle(renderer, &circle);
    rb_renderer_draw_circle(renderer, &circle);
    draw_textured(renderer, a);
    rb_renderer_end_frame(renderer);

    const u32          slot_a = rb_handle_index(a.id);
    const u32          slot_b = rb_handle_index(b.id);
    const record_batch expected[] = {
        {.shape = RB_RENDERER_SHAPE_QUAD, .texture = slot_a, .count = 3},
        {.shape = RB_RENDERER_SHAPE_QUAD, .texture = slot_b, .count = 1},
        {.shape = RB_RENDERER_SHAPE_EDGED_QUAD, .texture = slot_b, .count = 2},
        {.shape = RB_RENDERER_SHAPE_CIRCLE, .texture = 0, .count = 2},
        {.shape = RB_RENDERER_SHAPE_QUAD, .texture = slot_a, .count = 1},
    };
    RB_REQUIRE(recorded(renderer)->batch_count == RB_ARRAY_COUNT(expected));
    for (usize i = 0; i < RB_ARRAY_COUNT(expected); ++i) {
        RB_EXPECT_EQ_INT(recorded(renderer)->batches[i].shape, expected[i].shape);
        RB_EXPECT_EQ_UINT(recorded(renderer)->batches[i].texture, expected[i].texture);
        RB_EXPECT_EQ_UINT(recorded(renderer)->batches[i].count, expected[i].count);
    }
    rb_renderer_frame_counts counts = rb_renderer_get_frame_counts(renderer);
    RB_EXPECT_EQ_UINT(counts.draws, 9);
    RB_EXPECT_EQ_UINT(counts.batches, RB_ARRAY_COUNT(expected));
    rb_test_window_close(&test);
}

/* Its frame is painted: rounded corners and a border would send it to the other shader. */
RB_TEST(renderer, a_sprite_cut_in_nine_is_nine_quads_of_one_batch) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_texture(renderer, 4, 4);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    draw_textured(renderer, texture);
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {10.0f, 10.0f, 30.0f, 20.0f},
                                                   .texture = texture,
                                                   .slice = {1.0f, 1.0f, 1.0f, 1.0f},
                                                   .slice_scale = 3.0f,
                                                   .color = {0.5f, 0.25f, 1.0f, 0.75f},
                                                   .corner_radius = 4.0f,
                                                   .border_width = 1.0f});
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(recorded(renderer)->batch_count == 1);
    RB_EXPECT_EQ_INT(recorded(renderer)->batches[0].shape, RB_RENDERER_SHAPE_QUAD);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[0].count, 10);
    /* The last one: the bottom-right corner. */
    const rb_renderer_quad *quad = &recorded(renderer)->quad;
    RB_EXPECT_RECT_NEAR(quad->source, 3.0f, 3.0f, 1.0f, 1.0f, 0.0f);
    RB_EXPECT_VEC2_NEAR(quad->corners.origin, 37.0f, 27.0f, 1e-6f);
    RB_EXPECT(quad->color.r == 0.5f && quad->color.g == 0.25f);
    RB_EXPECT(quad->color.b == 1.0f && quad->color.a == 0.75f);
    rb_test_window_close(&test);
}

/* Its shapes would otherwise show in the space set after them. */
RB_TEST(renderer, a_batch_is_drawn_in_the_space_of_its_shapes) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture  texture = create_texture(renderer, 4, 4);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){2.0f, 1.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    draw_textured(renderer, texture);
    rb_renderer_set_camera(renderer, &camera);
    draw_textured(renderer, texture);
    /* Two changes with nothing drawn in between: no empty batch. */
    rb_renderer_set_camera(renderer, NULL);
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(recorded(renderer)->batch_count == 2);
    RB_EXPECT_NEAR(recorded(renderer)->batches[0].scale, 2.0f / RECORD_WIDTH, 1e-6f);
    RB_EXPECT_NEAR(recorded(renderer)->batches[1].scale, 1.0f, 1e-6f);
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_batch_is_cut_by_the_clip_of_its_shapes) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_texture(renderer, 4, 4);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    draw_textured(renderer, texture);
    rb_renderer_set_clip(renderer, &(rb_rect){20.0f, 10.0f, 50.0f, 40.0f});
    draw_textured(renderer, texture);
    /* The same again is no change: the batch goes on. */
    rb_renderer_set_clip(renderer, &(rb_rect){20.0f, 10.0f, 50.0f, 40.0f});
    draw_textured(renderer, texture);
    rb_renderer_set_clip(renderer, NULL);
    draw_textured(renderer, texture);
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(recorded(renderer)->batch_count == 3);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[0].clip_width, RECORD_WIDTH);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[1].clip_width, 50);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[1].count, 2);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[2].clip_width, RECORD_WIDTH);
    rb_test_window_close(&test);
}

RB_TEST(renderer, a_full_batch_is_followed_by_another) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    const u32 count = 2 * RB_RENDERER_MAX_BATCH_SHAPES + 1;
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    for (u32 i = 0; i < count; ++i) {
        rb_renderer_draw_quad(renderer, (f32)i, 0.0f, 1.0f, 1.0f, (rb_color){0});
    }
    rb_renderer_end_frame(renderer);
    RB_REQUIRE(recorded(renderer)->batch_count == 3);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[0].count, RB_RENDERER_MAX_BATCH_SHAPES);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[1].count, RB_RENDERER_MAX_BATCH_SHAPES);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batches[2].count, 1);
    RB_EXPECT_NEAR(recorded(renderer)->quad.corners.origin.x, (f32)(count - 1), 0.0f);
    rb_test_window_close(&test);
}

RB_TEST(renderer, the_counts_are_of_one_frame) {
    rb_test_window test;
    rb_renderer   *renderer = open_recording(&test);
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 1.0f, 1.0f, (rb_color){0});
    rb_renderer_end_frame(renderer);
    RB_EXPECT_EQ_UINT(rb_renderer_get_frame_counts(renderer).draws, 1);
    RB_EXPECT_EQ_UINT(rb_renderer_get_frame_counts(renderer).batches, 1);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    RB_EXPECT_EQ_UINT(rb_renderer_get_frame_counts(renderer).draws, 0);
    RB_EXPECT_EQ_UINT(rb_renderer_get_frame_counts(renderer).batches, 0);
    RB_EXPECT_EQ_UINT(recorded(renderer)->batch_count, 1);
    rb_test_window_close(&test);
}
