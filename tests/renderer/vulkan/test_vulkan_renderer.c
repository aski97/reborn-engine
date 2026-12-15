/*
 * Device, swapchain, frames and the quad and circle pipelines on a real window
 * (ADR 0013, J–W; ADR 0015; ADR 0029). Same needs as test_renderer.c.
 */
#include "rb_test.h"

#include <reborn/platform.h>

#include <math.h>

#include "renderer/renderer_internal.h"
#include "renderer/vulkan/vulkan_renderer.h"

static rb_platform_state *platform;
static rb_window          window;

static rb_renderer *start(rb_vsync vsync) {
    platform = rb_platform_startup(rb_heap_allocator());
    if (platform == NULL) {
        return NULL;
    }
    window = rb_window_create(
        platform, &(rb_window_desc){.title = "Vulkan renderer test", .width = 320, .height = 240});
    rb_renderer *renderer = NULL;
    if (rb_window_is_valid(platform, window)) {
        renderer = rb_renderer_startup(rb_heap_allocator(),
                                       &(rb_renderer_config){.validation = true, .vsync = vsync},
                                       platform, window);
        if (renderer != NULL) {
            return renderer;
        }
        rb_window_destroy(platform, window);
    }
    rb_platform_shutdown(platform);
    return NULL;
}

static void stop(rb_renderer *renderer) {
    rb_renderer_shutdown(renderer);
    rb_window_destroy(platform, window);
    rb_platform_shutdown(platform);
}

/* RB_EXPECT_NEAR compares f64: the casts make the promotion of f32 explicit. */
#define EXPECT_F32_NEAR(a, b, eps) RB_EXPECT_NEAR((f64)(a), (f64)(b), (f64)(eps))

static void expect_no_validation_messages(const rb_renderer *renderer) {
    rb_renderer_validation_stats stats = rb_renderer_get_validation_stats(renderer);
    RB_EXPECT_EQ_UINT(stats.errors, 0);
    RB_EXPECT_EQ_UINT(stats.warnings, 0);
}

RB_TEST(vulkan_renderer, device_table_and_queue_are_loaded) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(renderer->surface != VK_NULL_HANDLE);
    RB_EXPECT(renderer->device.handle != VK_NULL_HANDLE);
    RB_EXPECT(renderer->device.queue != VK_NULL_HANDLE);
    RB_EXPECT(renderer->device.properties.apiVersion >= VK_API_VERSION_1_3);
#define TEST_EXPECT_LOADED(fn) RB_EXPECT(renderer->device.vk.fn != NULL);
    RB_VK_DEVICE_FUNCTIONS(TEST_EXPECT_LOADED)
    RB_VK_SWAPCHAIN_FUNCTIONS(TEST_EXPECT_LOADED)
#undef TEST_EXPECT_LOADED
    stop(renderer);
}

RB_TEST(vulkan_renderer, swapchain_matches_the_window) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_window_size         size = rb_window_get_size(platform, window);
    const rb_vk_swapchain *swapchain = &renderer->swapchain;
    RB_EXPECT(swapchain->handle != VK_NULL_HANDLE);
    RB_EXPECT_EQ_UINT(swapchain->extent.width, size.pixel_width);
    RB_EXPECT_EQ_UINT(swapchain->extent.height, size.pixel_height);
    RB_EXPECT_EQ_INT(swapchain->present_mode, VK_PRESENT_MODE_FIFO_KHR);
    RB_EXPECT_EQ_INT(swapchain->format.colorSpace, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
    RB_EXPECT(swapchain->image_count >= 2);
    for (u32 i = 0; i < swapchain->image_count; ++i) {
        RB_EXPECT(swapchain->images[i] != VK_NULL_HANDLE);
        RB_EXPECT(swapchain->views[i] != VK_NULL_HANDLE);
    }
    expect_no_validation_messages(renderer);
    stop(renderer);
}

RB_TEST(vulkan_renderer, recreating_replaces_the_swapchain) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = renderer->swapchain.handle;
    rb_window_size size = rb_window_get_size(platform, window);
    RB_EXPECT(rb_vk_swapchain_create(&renderer->swapchain, &renderer->instance, &renderer->device,
                                     renderer->surface, rb_heap_allocator(), size.pixel_width,
                                     size.pixel_height, RB_VSYNC_ON));
    RB_EXPECT(renderer->swapchain.handle != VK_NULL_HANDLE);
    RB_EXPECT(renderer->swapchain.handle != first);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

RB_TEST(vulkan_renderer, frames_in_flight_are_created) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < RB_VK_FRAMES_IN_FLIGHT; ++i) {
        const rb_vk_frame *frame = &renderer->frames[i];
        RB_EXPECT(frame->command_pool != VK_NULL_HANDLE);
        RB_EXPECT(frame->commands != VK_NULL_HANDLE);
        RB_EXPECT(frame->image_acquired != VK_NULL_HANDLE);
        RB_EXPECT(frame->done != VK_NULL_HANDLE);
    }
    for (u32 i = 0; i < renderer->swapchain.image_count; ++i) {
        RB_EXPECT(renderer->swapchain.rendered[i] != VK_NULL_HANDLE);
    }
    stop(renderer);
}

RB_TEST(vulkan_renderer, begin_frame_shows_a_visible_window) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = renderer->swapchain.handle;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->in_frame);
    /* Same size: nothing to rebuild. */
    RB_EXPECT(renderer->swapchain.handle == first);
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!renderer->in_frame);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * More frames than copies and than images: every copy and every image is
 * reused, the case where a missing wait or a shared semaphore shows up in
 * the validation layers.
 */
RB_TEST(vulkan_renderer, frames_cycle_through_their_copies) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < 3 * RB_VK_SWAPCHAIN_MAX_IMAGES; ++i) {
        RB_EXPECT_EQ_UINT(renderer->frame_index, i % RB_VK_FRAMES_IN_FLIGHT);
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        RB_EXPECT(renderer->image_index < renderer->swapchain.image_count);
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* Pretends the swapchain was built for another size, as after a resize. */
RB_TEST(vulkan_renderer, begin_frame_rebuilds_when_the_size_changed) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    /* A frame first: the rebuild must also wait for frames still on the GPU. */
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    VkSwapchainKHR first = renderer->swapchain.handle;
    renderer->built_width += 1;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->swapchain.handle != first);
    rb_window_size size = rb_window_get_size(platform, window);
    RB_EXPECT_EQ_UINT(renderer->built_width, size.pixel_width);
    rb_renderer_end_frame(renderer);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* As after VK_ERROR_OUT_OF_DATE_KHR or VK_SUBOPTIMAL_KHR, at the same size. */
RB_TEST(vulkan_renderer, begin_frame_rebuilds_a_stale_swapchain) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = renderer->swapchain.handle;
    renderer->swapchain_stale = true;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->swapchain.handle != first);
    RB_EXPECT(!renderer->swapchain_stale);
    rb_renderer_end_frame(renderer);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ADR 0039: the request waits for the next frame, whose begin builds the swapchain for it. */
RB_TEST(vulkan_renderer, set_vsync_rebuilds_at_the_next_frame) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = renderer->swapchain.handle;
    rb_renderer_set_vsync(renderer, RB_VSYNC_ON); /* already asked for: nothing to rebuild */
    RB_EXPECT(!renderer->swapchain_stale);
    rb_renderer_set_vsync(renderer, RB_VSYNC_OFF);
    RB_EXPECT(renderer->swapchain.handle == first);
    RB_EXPECT_EQ_INT(rb_renderer_get_info(renderer).vsync, RB_VSYNC_OFF);
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->swapchain.handle != first);
    rb_renderer_end_frame(renderer);
    rb_renderer_set_vsync(renderer, RB_VSYNC_ON);
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT_EQ_INT(renderer->swapchain.present_mode, VK_PRESENT_MODE_FIFO_KHR);
    rb_renderer_end_frame(renderer);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

RB_TEST(vulkan_renderer, a_failed_renderer_shows_nothing) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    renderer->failed = true;
    RB_EXPECT(!rb_renderer_begin_frame(renderer));
    RB_EXPECT(!renderer->in_frame);
    stop(renderer);
}

RB_TEST(vulkan_renderer, clear_color_is_kept_linear) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.5f, 0.0f, 1.0f, 1.0f));
    EXPECT_F32_NEAR(renderer->clear_color.r, 0.214041f, 1e-5f);
    EXPECT_F32_NEAR(renderer->clear_color.g, 0.0f, 1e-7f);
    EXPECT_F32_NEAR(renderer->clear_color.b, 1.0f, 1e-6f);
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ============================================================================
 * Pipeline and quads (ADR 0015)
 * ========================================================================== */

RB_TEST(vulkan_renderer, pipelines_are_built_for_the_swapchain_format) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(renderer->pipelines.layout != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.quad != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.quad_edges != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.circle != VK_NULL_HANDLE);
    RB_EXPECT_EQ_INT(renderer->pipelines.color_format, renderer->swapchain.format.format);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* As if a rebuilt swapchain came with another format: the pipelines follow it. */
RB_TEST(vulkan_renderer, a_new_swapchain_format_rebuilds_the_pipelines) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    VkPipeline first = renderer->pipelines.quad;
    renderer->pipelines.color_format = VK_FORMAT_R8G8B8A8_UNORM;
    renderer->swapchain_stale = true;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->pipelines.quad != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.quad_edges != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.circle != VK_NULL_HANDLE);
    RB_EXPECT(renderer->pipelines.quad != first);
    RB_EXPECT_EQ_INT(renderer->pipelines.color_format, renderer->swapchain.format.format);
    rb_renderer_end_frame(renderer);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Every kind of quad a game may send, over more frames than copies: partly or
 * wholly outside the window, empty, fractional, translucent. Validation would
 * report a draw without a pipeline, viewport or push constants.
 */
RB_TEST(vulkan_renderer, quads_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_color red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        rb_renderer_draw_quad(renderer, 10.0f, 10.0f, 50.0f, 50.0f, red);
        rb_renderer_draw_quad(renderer, -20.0f, -20.0f, 40.0f, 40.0f, red);
        rb_renderer_draw_quad(renderer, 1000.0f, 1000.0f, 40.0f, 40.0f, red);
        rb_renderer_draw_quad(renderer, 30.0f, 30.0f, 0.0f, 0.0f, red);
        rb_renderer_draw_quad(renderer, 12.25f, 7.5f, 33.75f, 20.5f,
                              rb_color_srgb(0.0f, 0.5f, 1.0f, 0.5f));
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ============================================================================
 * 2D camera (ADR 0016)
 * ========================================================================== */

/*
 * World, then pixels, then world again within each frame: viewport, scissor
 * and the view change between draws. Validation would report a bad viewport
 * or a push outside the layout's range.
 */
RB_TEST(vulkan_renderer, camera_switches_spaces_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    /* 4:3 window, 16:9 field: bars above and below. */
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    rb_color    red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 16.0f, 9.0f, red);
        rb_renderer_draw_quad(renderer, -1.0f, 8.5f, 2.0f, 2.0f, red); /* across the field's edge */
        rb_renderer_set_camera(renderer, NULL);
        rb_renderer_draw_quad(renderer, 10.0f, 10.0f, 50.0f, 20.0f, red);
        camera.zoom = 2.0f;
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_quad(renderer, 7.5f, 4.0f, 1.0f, 1.0f, red);
        camera.zoom = 1.0f;
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* A field so flat it rounds to no pixels: an empty scissor, nothing drawn. */
RB_TEST(vulkan_renderer, an_empty_field_draws_nothing_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){10000.0f, 1.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_draw_quad(renderer, -10.0f, -1.0f, 20.0f, 2.0f,
                          rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f));
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Viewports (ADR 0034) partly off the window, larger than any device's
 * viewport limit, wholly off it and empty: the viewport stays the whole image,
 * the scissor is clipped to it. Validation would report a negative scissor
 * offset or a viewport beyond maxViewportDimensions.
 */
RB_TEST(vulkan_renderer, camera_viewports_anywhere_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_camera2d   camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    const rb_rect viewports[] = {
        {-100.0f, -50.0f, 300.0f, 200.0f},  {-40000.0f, -30000.0f, 80000.0f, 60000.0f},
        {5000.0f, 5000.0f, 100.0f, 100.0f}, {-500.0f, 10.0f, 100.0f, 100.0f},
        {10.0f, 10.0f, 0.2f, 50.0f},
    };
    rb_color red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    for (u32 i = 0; i < RB_ARRAY_COUNT(viewports); ++i) {
        camera.viewport = viewports[i];
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 16.0f, 9.0f, red);
        rb_renderer_draw_circle(renderer,
                                &(rb_circle){.center = {8.0f, 4.5f}, .radius = 2.0f, .color = red});
    }
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ============================================================================
 * Textures (ADR 0017)
 * ========================================================================== */

/* 2x2: red, green / blue, half-transparent white. */
static const u8 test_pixels[2 * 2 * 4] = {
    255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128,
};

static rb_texture create_test_texture(rb_renderer *renderer, rb_texture_filter filter) {
    return rb_renderer_create_texture(
        renderer,
        &(rb_texture_desc){.width = 2, .height = 2, .pixels = test_pixels, .filter = filter});
}

RB_TEST(vulkan_renderer, startup_creates_the_shared_texture_objects) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    const rb_vk_textures *textures = &renderer->textures;
    RB_EXPECT(textures->set_layout != VK_NULL_HANDLE);
    RB_EXPECT(textures->pool != VK_NULL_HANDLE);
    RB_EXPECT(textures->samplers[RB_TEXTURE_FILTER_NEAREST] != VK_NULL_HANDLE);
    RB_EXPECT(textures->samplers[RB_TEXTURE_FILTER_LINEAR] != VK_NULL_HANDLE);
    RB_EXPECT(textures->white.image != VK_NULL_HANDLE);
    RB_EXPECT(textures->white.set != VK_NULL_HANDLE);
    RB_EXPECT_EQ_UINT(textures->white.width, 1);
    RB_EXPECT_EQ_UINT(rb_handle_pool_count(&textures->handles), 0);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

RB_TEST(vulkan_renderer, a_texture_lives_until_destroyed) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    RB_EXPECT(texture.id != 0);
    RB_EXPECT(rb_renderer_texture_is_valid(renderer, texture));
    const rb_vk_texture *slot = rb_vk_textures_get(&renderer->textures, texture.id);
    RB_EXPECT(slot != &renderer->textures.white);
    RB_EXPECT(slot->image != VK_NULL_HANDLE && slot->memory != VK_NULL_HANDLE);
    RB_EXPECT(slot->view != VK_NULL_HANDLE && slot->set != VK_NULL_HANDLE);
    RB_EXPECT_EQ_UINT(slot->width, 2);
    RB_EXPECT_EQ_UINT(slot->height, 2);

    rb_renderer_destroy_texture(renderer, texture);
    RB_EXPECT(!rb_renderer_texture_is_valid(renderer, texture));
    /* Stale now: the white texture stands in, a second destroy is ignored. */
    RB_EXPECT(rb_vk_textures_get(&renderer->textures, texture.id) == &renderer->textures.white);
    rb_renderer_destroy_texture(renderer, texture);
    rb_renderer_destroy_texture(renderer, (rb_texture){0});
    RB_EXPECT(!rb_renderer_texture_is_valid(renderer, (rb_texture){0}));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* The previous frame drew with it and may still be on the GPU: validation would report it in use.
 */
RB_TEST(vulkan_renderer, a_begun_frame_destroys_a_texture_before_it_draws) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_sprite sprite = {.rect = {0.0f, 0.0f, 10.0f, 10.0f},
                        .texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST),
                        .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)};
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_texture old = sprite.texture;
        rb_renderer_destroy_texture(renderer, old);
        RB_EXPECT(!rb_renderer_texture_is_valid(renderer, old));
        sprite.texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
        rb_renderer_draw_sprite(renderer, &sprite);
        rb_renderer_end_frame(renderer);
    }
    expect_no_validation_messages(renderer);
    stop(renderer);
}

RB_TEST(vulkan_renderer, a_texture_size_outside_the_limits_fails) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    u32 limit = renderer->device.properties.limits.maxImageDimension2D;
    u32 sizes[][2] = {{0, 2}, {2, 0}, {limit + 1, 1}, {1, limit + 1}};
    for (usize i = 0; i < RB_ARRAY_COUNT(sizes); ++i) {
        /* Rejected before the pixels are read: two pixels are enough. */
        rb_texture texture = rb_renderer_create_texture(
            renderer,
            &(rb_texture_desc){.width = sizes[i][0], .height = sizes[i][1], .pixels = test_pixels});
        RB_EXPECT_EQ_UINT(texture.id, 0);
    }
    RB_EXPECT_EQ_UINT(rb_handle_pool_count(&renderer->textures.handles), 0);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* Every slot taken: the next one fails, a freed slot is handed out again. */
RB_TEST(vulkan_renderer, textures_fill_every_slot) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    static rb_texture textures[RB_RENDERER_MAX_TEXTURES];
    for (u32 i = 0; i < RB_RENDERER_MAX_TEXTURES; ++i) {
        textures[i] = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
        RB_EXPECT(textures[i].id != 0);
    }
    RB_EXPECT_EQ_UINT(create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR).id, 0);
    rb_renderer_destroy_texture(renderer, textures[7]);
    rb_texture again = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    RB_EXPECT(again.id != 0 && again.id != textures[7].id);
    expect_no_validation_messages(renderer);
    /* The rest is left to shutdown, as a game may. */
    stop(renderer);
}

/*
 * Plain and textured quads mixed, both filters, a texture created inside a
 * frame, zero and stale handles, over more frames than copies: validation
 * would report a draw without a set, a set in the wrong layout, an image not
 * yet uploaded.
 */
RB_TEST(vulkan_renderer, textured_quads_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture nearest = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture linear = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_renderer_destroy_texture(renderer, stale);
    rb_color   white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_texture late = {0};
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 20.0f, 20.0f, white);
        rb_renderer_draw_sprite(
            renderer,
            &(rb_sprite){.rect = {20.0f, 0.0f, 64.0f, 64.0f}, .texture = nearest, .color = white});
        rb_renderer_draw_sprite(
            renderer,
            &(rb_sprite){.rect = {90.0f, 0.0f, 64.0f, 64.0f}, .texture = nearest, .color = white});
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = {20.0f, 70.0f, 64.0f, 64.0f},
                                             .texture = linear,
                                             .color = rb_color_srgb(1.0f, 0.5f, 0.5f, 0.5f)});
        rb_renderer_draw_quad(renderer, 0.0f, 30.0f, 10.0f, 10.0f, white);
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {160.0f, 0.0f, 10.0f, 10.0f},
                                                       .texture = (rb_texture){0},
                                                       .color = white});
        rb_renderer_draw_sprite(
            renderer,
            &(rb_sprite){.rect = {160.0f, 20.0f, 10.0f, 10.0f}, .texture = stale, .color = white});
        if (i == 1) {
            late = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
            RB_EXPECT(late.id != 0);
        }
        if (late.id != 0) {
            rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {200.0f, 100.0f, 32.0f, 32.0f},
                                                           .texture = late,
                                                           .color = white});
        }
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Regions (ADR 0018): one texel, the whole texture, past its edge, mirrored
 * by a negative size, on a zero and a stale handle, in pixels and through a
 * camera. Validation would report the push constants overflowing their range.
 */
RB_TEST(vulkan_renderer, texture_regions_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_renderer_destroy_texture(renderer, stale);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    rb_color    white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_rect     regions[] = {
        {1.0f, 0.0f, 1.0f, 1.0f},  {0.0f, 0.0f, 2.0f, 2.0f},  {1.5f, 1.5f, 4.0f, 4.0f},
        {2.0f, 0.0f, -2.0f, 2.0f}, {0.25f, 0.5f, 0.5f, 0.5f},
    };
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        for (u32 r = 0; r < sizeof(regions) / sizeof(regions[0]); ++r) {
            rb_renderer_draw_sprite(renderer,
                                    &(rb_sprite){.rect = {(f32)r * 40.0f, 0.0f, 32.0f, 32.0f},
                                                 .texture = texture,
                                                 .source = regions[r],
                                                 .color = white});
        }
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {0.0f, 40.0f, 10.0f, 10.0f},
                                                       .texture = (rb_texture){0},
                                                       .source = regions[0],
                                                       .color = white});
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {20.0f, 40.0f, 10.0f, 10.0f},
                                                       .texture = stale,
                                                       .source = regions[0],
                                                       .color = white});
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {1.0f, 1.0f, 2.0f, 2.0f},
                                                       .texture = texture,
                                                       .source = regions[1],
                                                       .color = white});
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ============================================================================
 * Sprites (ADR 0027)
 * ========================================================================== */

/*
 * Every kind of sprite: upright and turned (a huge angle too), plain,
 * textured, with a region and mirrored, on a zero and a stale handle, with no
 * color, in pixels and through a camera. Validation would report the push
 * constants overflowing their range or a draw without a set.
 */
RB_TEST(vulkan_renderer, sprites_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_renderer_destroy_texture(renderer, stale);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    rb_color    white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_sprite   sprites[] = {
        {.rect = {10.0f, 10.0f, 40.0f, 20.0f}, .color = white},
        {.rect = {60.0f, 10.0f, 40.0f, 20.0f}, .rotation = 0.7f, .color = white},
        {.rect = {110.0f, 10.0f, 40.0f, 20.0f}, .rotation = -12345.0f, .color = white},
        {.rect = {10.0f, 60.0f, 32.0f, 32.0f},
         .rotation = 1.0f,
         .texture = texture,
         .color = white},
        {.rect = {60.0f, 60.0f, 32.0f, 32.0f},
         .rotation = 2.0f,
         .texture = texture,
         .source = {1.0f, 0.0f, 1.0f, 1.0f},
         .color = white},
        {.rect = {110.0f, 60.0f, 32.0f, 32.0f},
         .texture = texture,
         .source = {2.0f, 0.0f, -2.0f, 2.0f},
         .color = white},
        {.rect = {160.0f, 60.0f, 16.0f, 16.0f}, .rotation = 0.5f, .texture = stale, .color = white},
        {.rect = {200.0f, 60.0f, 16.0f, 16.0f}, .rotation = 0.5f}, /* no color: invisible */
        {.rect = {-20.0f, -20.0f, 60.0f, 10.0f}, .rotation = 0.3f, .color = white}, /* outside */
    };
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        for (usize s = 0; s < sizeof(sprites) / sizeof(sprites[0]); ++s) {
            rb_renderer_draw_sprite(renderer, &sprites[s]);
        }
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {7.0f, 4.0f, 2.0f, 1.0f},
                                                       .rotation = RB_PI / 4.0f,
                                                       .texture = texture,
                                                       .color = white});
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* Destroying the shared objects with textures alive frees them too: validation sees no leak. */
RB_TEST(vulkan_renderer, destroying_the_textures_frees_those_alive) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT(create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST).id != 0);
    }
    /* The pipeline keeps no reference to the set layout once built: destroying it is allowed. */
    rb_vk_textures_destroy(&renderer->textures, &renderer->device);
    RB_EXPECT_EQ_UINT(rb_handle_pool_count(&renderer->textures.handles), 0);
    RB_EXPECT(renderer->textures.pool == VK_NULL_HANDLE);
    expect_no_validation_messages(renderer);
    /* Shutdown finds them zeroed and skips them. */
    stop(renderer);
}

/* ============================================================================
 * Circles (ADR 0029)
 * ========================================================================== */

/*
 * Every kind of circle: disc, ring, arc, sector, tiny, larger than the window,
 * out of it, with nothing to draw, with every default out of range; mixed with
 * textured sprites, so the pipelines switch back and forth with a set bound;
 * in pixels, through a camera, through a field with no pixels. Validation
 * would report push constants outside the shared range, or a draw whose
 * pipeline layout does not match what is bound.
 */
RB_TEST(vulkan_renderer, circles_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture  texture = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    rb_camera2d flat = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){10000.0f, 1.0f});
    rb_color    white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_circle   circles[] = {
        {.center = {40.0f, 40.0f}, .radius = 20.0f, .color = white},
        {.center = {100.0f, 40.0f}, .radius = 20.0f, .thickness = 3.0f, .color = white},
        {.center = {160.0f, 40.0f},
         .radius = 20.0f,
         .thickness = 6.0f,
         .rotation = 1.0f,
         .sweep = 2.0f,
         .color = white},
        {.center = {220.0f, 40.0f}, .radius = 20.0f, .sweep = -1.0f, .color = white},
        {.center = {280.0f, 40.0f}, .radius = 0.3f, .color = white},
        {.center = {160.0f, 120.0f}, .radius = 1000.0f, .thickness = 999.0f, .color = white},
        {.center = {-50.0f, -50.0f}, .radius = 20.0f, .color = white}, /* outside */
        {.center = {40.0f, 100.0f}, .radius = 0.0f, .color = white},   /* nothing */
        {.center = {40.0f, 100.0f}, .radius = NAN, .color = white},    /* nothing */
        {.center = {100.0f, 100.0f}, .radius = 20.0f},                 /* no color: invisible */
        {.center = {160.0f, 100.0f},
         .radius = 20.0f,
         .thickness = 40.0f,
         .rotation = -12345.0f,
         .sweep = 7.0f,
         .color = white},
    };
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        for (usize c = 0; c < sizeof(circles) / sizeof(circles[0]); ++c) {
            rb_renderer_draw_circle(renderer, &circles[c]);
            rb_renderer_draw_sprite(renderer,
                                    &(rb_sprite){.rect = {(f32)c * 20.0f, 200.0f, 16.0f, 16.0f},
                                                 .texture = texture,
                                                 .color = white});
        }
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = {8.0f, 4.5f},
                                                       .radius = 2.0f,
                                                       .thickness = 0.05f,
                                                       .color = white});
        rb_renderer_draw_quad(renderer, 7.0f, 4.0f, 2.0f, 1.0f, white);
        rb_renderer_draw_circle(renderer, &(rb_circle){.center = {8.0f, 4.5f},
                                                       .radius = 1.0f,
                                                       .rotation = RB_PI,
                                                       .sweep = RB_PI / 3.0f,
                                                       .color = white});
        rb_renderer_set_camera(renderer, &flat);
        rb_renderer_draw_circle(renderer, &(rb_circle){.radius = 1.0f, .color = white});
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Rounded corners and borders of every size, out of range too, turned and
 * textured; mixed with plain quads and circles, so each pipeline follows each
 * other one; in pixels, through a camera, through a field with no pixels.
 */
RB_TEST(vulkan_renderer, sprites_with_edges_are_drawn_without_validation_messages) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture  texture = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    rb_camera2d flat = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){10000.0f, 1.0f});
    rb_color    white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_sprite   unit = {.rect = {1.0f, 1.0f, 1.0f, 1.0f}, .color = white, .corner_radius = 0.5f};
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        for (u32 s = 0; s < 12; ++s) {
            rb_sprite sprite = {.rect = {(f32)s * 20.0f, 20.0f, 16.0f, 10.0f},
                                .rotation = (f32)s,
                                .texture = texture,
                                .color = white,
                                .corner_radius = (f32)s - 1.0f,
                                .border_width = (f32)(s % 4) * 3.0f,
                                .border_color = white};
            rb_renderer_draw_sprite(renderer, &sprite);
            rb_renderer_draw_quad(renderer, (f32)s * 20.0f, 40.0f, 10.0f, 10.0f, white);
            rb_renderer_draw_sprite(renderer, &sprite);
            rb_renderer_draw_circle(
                renderer, &(rb_circle){.center = {50.0f, 80.0f}, .radius = 5.0f, .color = white});
        }
        rb_renderer_set_camera(renderer, &camera);
        rb_renderer_draw_sprite(renderer, &unit);
        rb_renderer_set_camera(renderer, &flat);
        rb_renderer_draw_sprite(renderer, &unit);
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!renderer->failed);
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* ============================================================================
 * Frame capture (ADR 0024)
 * ========================================================================== */

/* Channel `c` of pixel (x, y) in a captured image, within `eps` of `expected`. */
static bool pixel_near(const rb_image *image, u32 x, u32 y, const u8 expected[4], int eps) {
    const u8 *p = image->pixels + ((usize)y * image->width + x) * 4;
    for (int c = 0; c < 4; ++c) {
        int diff = (int)p[c] - expected[c];
        if (diff < -eps || diff > eps) {
            return false;
        }
    }
    return true;
}

RB_TEST(vulkan_renderer, swapchain_images_can_be_captured) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    /* Every desktop driver we run on offers it; without it the feature is gone. */
    RB_EXPECT(renderer->swapchain.capturable);
    RB_EXPECT(rb_vk_capture_supports(renderer->swapchain.format.format));
    stop(renderer);
}

RB_TEST(vulkan_renderer, nothing_captured_until_asked) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    RB_EXPECT(rb_renderer_captured_image(renderer) == NULL);
    stop(renderer);
}

/*
 * The clear color and a quad come back as the window shows them: sRGB bytes,
 * RGBA order whatever the swapchain's, opaque, at the swapchain's size.
 */
RB_TEST(vulkan_renderer, a_captured_frame_holds_what_was_drawn) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.2f, 0.4f, 0.6f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    /* Drawn after the booking: still in the capture, taken when the frame ends. */
    rb_renderer_draw_quad(renderer, 8.0f, 8.0f, 16.0f, 16.0f,
                          rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f));
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    RB_EXPECT_EQ_UINT(image->width, renderer->swapchain.extent.width);
    RB_EXPECT_EQ_UINT(image->height, renderer->swapchain.extent.height);
    static const u8 clear[4] = {51, 102, 153, 255};
    static const u8 red[4] = {255, 0, 0, 255};
    RB_EXPECT(pixel_near(image, 16, 16, red, 0));
    RB_EXPECT(pixel_near(image, 4, 4, clear, 1));
    RB_EXPECT(pixel_near(image, image->width - 1, image->height - 1, clear, 1));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * A camera with a viewport (ADR 0034): a 16x9 field in a 32x18 viewport at
 * (40, 20), so 2 pixels per unit. The quad covering the field fills x 40..71,
 * y 20..37; the one at (-2, -2), outside the area shown, is clipped away.
 */
RB_TEST(vulkan_renderer, a_captured_viewport_holds_its_field) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.2f, 0.4f, 0.6f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    camera.viewport = (rb_rect){40.0f, 20.0f, 32.0f, 18.0f};
    rb_renderer_set_camera(renderer, &camera);
    rb_color red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 16.0f, 9.0f, red);
    rb_renderer_draw_quad(renderer, -2.0f, -2.0f, 1.0f, 1.0f, red);
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 clear[4] = {51, 102, 153, 255};
    static const u8 red_bytes[4] = {255, 0, 0, 255};
    RB_EXPECT(pixel_near(image, 40, 20, red_bytes, 0));
    RB_EXPECT(pixel_near(image, 71, 37, red_bytes, 0));
    RB_EXPECT(pixel_near(image, 39, 20, clear, 1));
    RB_EXPECT(pixel_near(image, 72, 37, clear, 1));
    RB_EXPECT(pixel_near(image, 40, 19, clear, 1));
    RB_EXPECT(pixel_near(image, 40, 38, clear, 1));
    RB_EXPECT(pixel_near(image, 36, 16, clear, 1));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Sprites turned a quarter, clockwise, about their centers (ADR 0027), as the
 * window shows them. A 40 x 10 bar centered on (30, 30) stands up: x 25..35,
 * y 10..50. The 2x2 test texture (red, green / blue, white), 40 x 40 centered
 * on (220, 120), turns with its quad: red moves from the top left to the top
 * right, blue from the bottom left to the top left.
 */
RB_TEST(vulkan_renderer, a_captured_sprite_turns_about_its_center) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.2f, 0.4f, 0.6f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {10.0f, 25.0f, 40.0f, 10.0f},
                                                   .rotation = RB_PI / 2.0f,
                                                   .color = white});
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {200.0f, 100.0f, 40.0f, 40.0f},
                                                   .rotation = RB_PI / 2.0f,
                                                   .texture = texture,
                                                   .color = white});
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 clear[4] = {51, 102, 153, 255};
    static const u8 opaque_white[4] = {255, 255, 255, 255};
    static const u8 red[4] = {255, 0, 0, 255};
    static const u8 green[4] = {0, 255, 0, 255};
    static const u8 blue[4] = {0, 0, 255, 255};
    /* Standing: drawn along y, not along x where it lay upright. */
    RB_EXPECT(pixel_near(image, 30, 12, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 30, 47, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 13, 30, clear, 1));
    RB_EXPECT(pixel_near(image, 46, 30, clear, 1));
    /* The texture's quadrants, a quarter turn clockwise. */
    RB_EXPECT(pixel_near(image, 210, 110, blue, 0));
    RB_EXPECT(pixel_near(image, 230, 110, red, 0));
    RB_EXPECT(pixel_near(image, 230, 130, green, 0));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Circles as the window shows them (ADR 0029). Centers on (x.5, y.5), so the
 * pixel centers of row y sit level with them. A red disc of radius 30 at
 * (60.5, 60.5): in its row, pixel 89's center is a pixel inside the edge
 * (covered), 90's on it (half covered), 91's a pixel outside (empty). Half of
 * red over the clear color, mixed in linear light (ADR 0013, P1): red
 * 0.5 * 1 + 0.5 * 0.033 = 0.517, green 0.5 * 0.133, blue 0.5 * 0.318, which
 * the sRGB image stores as 191, 73, 111. A white ring of radius 30, 6 thick,
 * at (160.5, 60.5): empty in the middle. A white arc of radius 30, 10 thick,
 * a quarter turn, at (260.5, 60.5): its middle along +x, then one turned a
 * quarter clockwise at (260.5, 170.5), its middle pointing down. A white
 * sector, half a turn, at (60.5, 170.5): the right half of a disc.
 */
RB_TEST(vulkan_renderer, captured_circles_are_round_with_soft_edges) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.2f, 0.4f, 0.6f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = {60.5f, 60.5f},
                                                   .radius = 30.0f,
                                                   .color = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f)});
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = {160.5f, 60.5f},
                                                   .radius = 30.0f,
                                                   .thickness = 6.0f,
                                                   .color = white});
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = {260.5f, 60.5f},
                                                   .radius = 30.0f,
                                                   .thickness = 10.0f,
                                                   .sweep = RB_PI / 2.0f,
                                                   .color = white});
    rb_renderer_draw_circle(renderer, &(rb_circle){.center = {260.5f, 170.5f},
                                                   .radius = 30.0f,
                                                   .thickness = 10.0f,
                                                   .rotation = RB_PI / 2.0f,
                                                   .sweep = RB_PI / 2.0f,
                                                   .color = white});
    rb_renderer_draw_circle(
        renderer,
        &(rb_circle){.center = {60.5f, 170.5f}, .radius = 30.0f, .sweep = RB_PI, .color = white});
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 clear[4] = {51, 102, 153, 255};
    static const u8 red[4] = {255, 0, 0, 255};
    static const u8 opaque_white[4] = {255, 255, 255, 255};
    static const u8 half_red[4] = {191, 73, 111, 255};
    /* The disc and its edge, fading over one pixel. */
    RB_EXPECT(pixel_near(image, 60, 60, red, 0));
    RB_EXPECT(pixel_near(image, 60, 32, red, 0));
    RB_EXPECT(pixel_near(image, 89, 60, red, 0));
    RB_EXPECT(pixel_near(image, 90, 60, half_red, 2));
    RB_EXPECT(pixel_near(image, 91, 60, clear, 1));
    /* Round: on the diagonal, 20 * sqrt(2) (28.3) is in, 22 * sqrt(2) (31.1) out. */
    RB_EXPECT(pixel_near(image, 60 + 20, 60 + 20, red, 0));
    RB_EXPECT(pixel_near(image, 60 + 22, 60 + 22, clear, 1));
    /* The ring: its band, and the clear color inside it. */
    RB_EXPECT(pixel_near(image, 160 + 27, 60, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 160, 60 - 27, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 160 + 20, 60, clear, 1));
    RB_EXPECT(pixel_near(image, 160, 60, clear, 1));
    /* The arc: within 45 degrees of +x, on its band, and nowhere else. */
    RB_EXPECT(pixel_near(image, 260 + 25, 60, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 260 + 21, 60 + 12, opaque_white, 0)); /* about 30 degrees */
    RB_EXPECT(pixel_near(image, 260 + 12, 60 + 21, clear, 1));        /* about 60 degrees */
    RB_EXPECT(pixel_near(image, 260, 60 + 25, clear, 1));
    RB_EXPECT(pixel_near(image, 260 - 25, 60, clear, 1));
    /* Turned a quarter clockwise: down the screen. */
    RB_EXPECT(pixel_near(image, 260, 170 + 25, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 260 + 25, 170, clear, 1));
    RB_EXPECT(pixel_near(image, 260, 170 - 25, clear, 1));
    /* The sector: the right half, cut along the vertical through its center. */
    RB_EXPECT(pixel_near(image, 60 + 15, 170, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 60 + 10, 170 - 10, opaque_white, 0));
    RB_EXPECT(pixel_near(image, 60 - 15, 170, clear, 1));
    RB_EXPECT(pixel_near(image, 60 - 10, 170 - 10, clear, 1));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Rounded corners and borders as the window shows them, over black: a channel
 * half covered, or of alpha 0.5, is stored as 188, half the light in sRGB.
 */
RB_TEST(vulkan_renderer, captured_sprites_have_rounded_corners_and_borders) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    /* Nearest: its red quarter is one color up to the edge of the green one and the blue one. */
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    const rb_color red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    const rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    const rb_color half = rb_color_srgb(1.0f, 1.0f, 1.0f, 0.5f);
    /* Round ends, translucent: one even shape, 100 x 20 at (10, 10). */
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){.rect = {10.0f, 10.0f, 100.0f, 20.0f}, .color = half, .corner_radius = 10.0f});
    /* Square, a translucent border 4 wide over an opaque fill. */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {130.0f, 10.0f, 40.0f, 40.0f},
                                                   .color = red,
                                                   .border_width = 4.0f,
                                                   .border_color = half});
    /* A border alone, its corners rounded. */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {190.0f, 10.0f, 40.0f, 40.0f},
                                                   .corner_radius = 12.0f,
                                                   .border_width = 4.0f,
                                                   .border_color = red});
    /* A quarter of the texture, its corners cut: the rest of it must not show at the edges. */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {10.5f, 70.5f, 40.0f, 40.0f},
                                                   .texture = texture,
                                                   .source = {0.0f, 0.0f, 1.0f, 1.0f},
                                                   .color = white,
                                                   .corner_radius = 12.0f});
    /* 60 x 20 turned a quarter: 20 x 60, around (150, 100). */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {120.0f, 90.0f, 60.0f, 20.0f},
                                                   .rotation = RB_PI * 0.5f,
                                                   .color = red,
                                                   .corner_radius = 10.0f});
    /* Off the pixel grid, an opaque border over another color. */
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {190.5f, 70.5f, 40.0f, 40.0f},
                                                   .color = red,
                                                   .border_width = 4.0f,
                                                   .border_color = white});
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 black[4] = {0, 0, 0, 255};
    static const u8 half_white[4] = {188, 188, 188, 255};
    static const u8 full_red[4] = {255, 0, 0, 255};
    static const u8 half_red[4] = {188, 0, 0, 255};
    static const u8 over_red[4] = {255, 188, 188, 255};
    /* Even where two discs and a quad would overlap, up to the sides, sharp on whole pixels. */
    for (u32 x = 14; x < 106; ++x) {
        RB_EXPECT(pixel_near(image, x, 20, half_white, 1));
    }
    RB_EXPECT(pixel_near(image, 60, 10, half_white, 1));
    RB_EXPECT(pixel_near(image, 60, 9, black, 0));
    RB_EXPECT(pixel_near(image, 60, 29, half_white, 1));
    RB_EXPECT(pixel_near(image, 60, 30, black, 0));
    RB_EXPECT(pixel_near(image, 11, 11, black, 0)); /* outside the round end */
    RB_EXPECT(pixel_near(image, 108, 28, black, 0));
    /* The fill shows through the border, the same at a corner and along a side. */
    RB_EXPECT(pixel_near(image, 130, 10, over_red, 1));
    RB_EXPECT(pixel_near(image, 133, 30, over_red, 1));
    RB_EXPECT(pixel_near(image, 134, 30, full_red, 0));
    RB_EXPECT(pixel_near(image, 134, 14, full_red, 0));
    RB_EXPECT(pixel_near(image, 129, 30, black, 0));
    /* Empty inside, empty out of its corners. */
    RB_EXPECT(pixel_near(image, 210, 10, full_red, 0));
    RB_EXPECT(pixel_near(image, 210, 13, full_red, 0));
    RB_EXPECT(pixel_near(image, 210, 14, black, 0));
    RB_EXPECT(pixel_near(image, 210, 30, black, 0));
    RB_EXPECT(pixel_near(image, 191, 11, black, 0));
    /* Off the pixel grid, the pixels on its edges are half covered, and all red. */
    RB_EXPECT(pixel_near(image, 30, 90, full_red, 0));
    RB_EXPECT(pixel_near(image, 10, 90, half_red, 1));
    RB_EXPECT(pixel_near(image, 50, 90, half_red, 1));
    RB_EXPECT(pixel_near(image, 30, 110, half_red, 1));
    RB_EXPECT(pixel_near(image, 12, 72, black, 0));
    /* Standing up, its round ends at the top and at the bottom. */
    RB_EXPECT(pixel_near(image, 150, 72, full_red, 0));
    RB_EXPECT(pixel_near(image, 150, 127, full_red, 0));
    RB_EXPECT(pixel_near(image, 141, 71, black, 0));
    RB_EXPECT(pixel_near(image, 165, 100, black, 0));
    /* Where the border fades out there is no red: the fill does not show around it. */
    RB_EXPECT(pixel_near(image, 190, 90, half_white, 1));
    RB_EXPECT(pixel_near(image, 230, 90, half_white, 1));
    RB_EXPECT(pixel_near(image, 210, 90, full_red, 0));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/*
 * Through a camera radius and border are in its units, the fading edge still a
 * pixel: 2 pixels a unit here, so the 8 x 5 sprite at (2, 2) fills x 44..59,
 * y 24..33, sharp on whole pixels, its border of one unit 2 pixels wide.
 */
RB_TEST(vulkan_renderer, captured_borders_follow_the_camera) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){8.0f, 4.5f}, (rb_vec2){16.0f, 9.0f});
    camera.viewport = (rb_rect){40.0f, 20.0f, 32.0f, 18.0f};
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_draw_sprite(renderer,
                            &(rb_sprite){.rect = {2.0f, 2.0f, 8.0f, 5.0f},
                                         .color = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f),
                                         .border_width = 1.0f,
                                         .border_color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)});
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 black[4] = {0, 0, 0, 255};
    static const u8 white[4] = {255, 255, 255, 255};
    static const u8 red[4] = {255, 0, 0, 255};
    RB_EXPECT(pixel_near(image, 43, 28, black, 0));
    RB_EXPECT(pixel_near(image, 44, 28, white, 0));
    RB_EXPECT(pixel_near(image, 45, 28, white, 0));
    RB_EXPECT(pixel_near(image, 46, 28, red, 0));
    RB_EXPECT(pixel_near(image, 59, 33, white, 0));
    RB_EXPECT(pixel_near(image, 60, 33, black, 0));
    expect_no_validation_messages(renderer);
    stop(renderer);
}

/* A booking is for one frame: the next frame is not captured, the last capture stays. */
RB_TEST(vulkan_renderer, a_capture_is_for_one_frame) {
    rb_renderer *renderer = start(RB_VSYNC_ON);
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_end_frame(renderer);
    const rb_image *first = rb_renderer_captured_image(renderer);
    RB_REQUIRE(first != NULL);
    for (u32 i = 0; i < 4; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            continue;
        }
        RB_EXPECT(!renderer->capture.requested);
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(rb_renderer_captured_image(renderer) == first);
    RB_EXPECT(renderer->capture.buffer.handle == VK_NULL_HANDLE);
    expect_no_validation_messages(renderer);
    stop(renderer);
}
