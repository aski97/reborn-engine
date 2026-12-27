/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The Vulkan backend on a real window: startup, frames, textures, every kind of
 * draw, and the pixels it gives, read back from captures. Needs a display, a
 * Vulkan 1.3 driver and the validation layers.
 */
#include "rb_test.h"

#include <math.h>
#include <string.h>

#include <reborn/text/font.h>

#include "failing_allocator.h"
#include "renderer/renderer_internal.h"
#include "renderer/renderer_state.h"
#include "renderer/vulkan/vulkan_image.h"
#include "renderer/vulkan/vulkan_renderer.h"
#include "window_fixture.h"

/* The Vulkan objects behind the renderer. */
static rb_vk_renderer *vk(rb_renderer *renderer) {
    return renderer->backend_state;
}

/* ============================================================================
 * Startup
 * ========================================================================== */

/* On a window already open, so that a test chooses the allocator and sees a failure. */
static rb_renderer *start(const rb_test_window *test, rb_allocator allocator, bool validation) {
    return rb_renderer_startup(allocator, &(rb_renderer_config){.validation = validation},
                               test->platform, test->window);
}

/* The default backend; vsync asks for FIFO, which every driver offers. */
RB_TEST(vulkan_renderer, info_describes_gpu_and_swapchain) {
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    rb_renderer *renderer = start(&test, rb_heap_allocator(), false);
    RB_EXPECT(renderer != NULL);
    if (renderer != NULL) {
        rb_renderer_info info = rb_renderer_get_info(renderer);
        RB_REQUIRE(info.gpu_name.data != NULL && info.gpu_type.data != NULL &&
                   info.present_mode.data != NULL);
        RB_EXPECT_EQ_STR(info.backend, "vulkan");
        RB_EXPECT(info.gpu_name.length > 0);
        RB_EXPECT_EQ_STR(info.present_mode, "FIFO");
        RB_EXPECT_EQ_INT(info.vsync, RB_VSYNC_ON);
        rb_window_size size = rb_window_get_size(test.platform, test.window);
        RB_EXPECT_EQ_UINT(info.width, size.pixel_width);
        RB_EXPECT_EQ_UINT(info.height, size.pixel_height);
        RB_EXPECT(info.image_count >= 2);
        RB_EXPECT(!rb_renderer_get_validation_stats(renderer).enabled);
        rb_renderer_shutdown(renderer);
    }
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, starts_with_validation_and_no_errors) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(rb_renderer_get_validation_stats(renderer).enabled);
    rb_test_window_close(&test); /* which expects no errors */
}

/*
 * A texture's upload, its last barrier waiting for the copy and then not: the
 * layer must see the difference, or it would miss a barrier forgotten in the
 * renderer. Recorded, never submitted. Under a debugger this stops in the
 * callback, as designed.
 */
RB_TEST(vulkan_renderer, a_missing_barrier_is_a_validation_error) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    const rb_vk_device  *device = &vk(renderer)->device;
    const rb_vk_texture *white = &vk(renderer)->textures.slots[RB_RENDERER_MAX_TEXTURES];
    VkDeviceSize         size = (VkDeviceSize)white->width * white->height * 4;
    rb_vk_buffer         staging;
    RB_REQUIRE(rb_vk_buffer_init_host(&staging, device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT));
    VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .queueFamilyIndex = device->queue_family,
    };
    VkCommandPool pool = VK_NULL_HANDLE;
    RB_REQUIRE(device->vk.vkCreateCommandPool(device->handle, &pool_info, NULL, &pool) ==
               VK_SUCCESS);
    for (u32 missing = 0; missing < 2; ++missing) {
        VkCommandBufferAllocateInfo buffer_info = {
            .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
            .commandPool = pool,
            .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            .commandBufferCount = 1,
        };
        VkCommandBuffer commands = VK_NULL_HANDLE;
        RB_REQUIRE(device->vk.vkAllocateCommandBuffers(device->handle, &buffer_info, &commands) ==
                   VK_SUCCESS);
        VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        RB_REQUIRE(device->vk.vkBeginCommandBuffer(commands, &begin) == VK_SUCCESS);
        rb_vk_image_transition(device, commands, white->image,
                               &(rb_vk_image_transition_desc){
                                   .new_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .dst_stage = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dst_access = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                               });
        VkBufferImageCopy region = {
            .imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .layerCount = 1},
            .imageExtent = {white->width, white->height, 1},
        };
        device->vk.vkCmdCopyBufferToImage(commands, staging.handle, white->image,
                                          VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        rb_vk_image_transition_desc next = {
            .old_layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            .new_layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            .dst_stage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            .dst_access = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        };
        if (!missing) {
            next.src_stage = VK_PIPELINE_STAGE_2_COPY_BIT;
            next.src_access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        }
        rb_vk_image_transition(device, commands, white->image, &next);
        RB_EXPECT_EQ_UINT(rb_renderer_get_validation_stats(renderer).errors, missing);
        RB_EXPECT(device->vk.vkEndCommandBuffer(commands) == VK_SUCCESS);
    }
    device->vk.vkDestroyCommandPool(device->handle, pool, NULL);
    rb_vk_buffer_deinit(&staging, device);
    vk(renderer)->debug.stats.errors = 0; /* the one made on purpose: the close expects none */
    rb_test_window_close(&test);
}

/*
 * Every allocation fails once: the states, and the temporary lists of layers,
 * extensions, GPUs, queue families, formats. Each failure must unwind
 * everything created before it.
 */
RB_TEST(vulkan_renderer, every_failed_allocation_leaves_nothing) {
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    for (u32 n = 1;; ++n) {
        rb_failing_allocator failing;
        rb_failing_allocator_init(&failing, rb_heap_allocator(), n);
        rb_renderer *renderer = start(&test, rb_failing_allocator_get(&failing), true);
        if (renderer == NULL) {
            RB_EXPECT_EQ_UINT(failing.failure_count, 1);
            RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
            if (failing.failure_count != 1) {
                break; /* failed for another reason: looping would never end */
            }
            continue;
        }
        RB_EXPECT_EQ_UINT(rb_renderer_get_validation_stats(renderer).errors, 0);
        rb_renderer_shutdown(renderer);
        RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
        /* n went past the last allocation: every one of them has failed once. */
        RB_EXPECT_EQ_UINT(failing.failure_count, 0);
        RB_EXPECT(n > 1);
        break;
    }
    rb_test_window_close(&test);
}

/* ============================================================================
 * Device, swapchain and frames
 * ========================================================================== */

RB_TEST(vulkan_renderer, device_table_and_queue_are_loaded) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(vk(renderer)->surface != VK_NULL_HANDLE);
    RB_EXPECT(vk(renderer)->device.handle != VK_NULL_HANDLE);
    RB_EXPECT(vk(renderer)->device.queue != VK_NULL_HANDLE);
    RB_EXPECT(vk(renderer)->device.properties.apiVersion >= VK_API_VERSION_1_3);
#define TEST_EXPECT_LOADED(fn) RB_EXPECT(vk(renderer)->device.vk.fn != NULL);
    RB_VK_DEVICE_FUNCTIONS(TEST_EXPECT_LOADED)
    RB_VK_SWAPCHAIN_FUNCTIONS(TEST_EXPECT_LOADED)
#undef TEST_EXPECT_LOADED
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, swapchain_matches_the_window) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_window_size         size = rb_window_get_size(test.platform, test.window);
    const rb_vk_swapchain *swapchain = &vk(renderer)->swapchain;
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
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, recreating_replaces_the_swapchain) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = vk(renderer)->swapchain.handle;
    rb_window_size size = rb_window_get_size(test.platform, test.window);
    RB_EXPECT(rb_vk_swapchain_init(&vk(renderer)->swapchain, &vk(renderer)->instance,
                                   &vk(renderer)->device, vk(renderer)->surface,
                                   rb_heap_allocator(), size.pixel_width, size.pixel_height,
                                   RB_VSYNC_ON));
    RB_EXPECT(vk(renderer)->swapchain.handle != VK_NULL_HANDLE);
    RB_EXPECT(vk(renderer)->swapchain.handle != first);
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, frames_in_flight_are_created) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < RB_VK_FRAMES_IN_FLIGHT; ++i) {
        const rb_vk_frame *frame = &vk(renderer)->frames[i];
        RB_EXPECT(frame->command_pool != VK_NULL_HANDLE);
        RB_EXPECT(frame->commands != VK_NULL_HANDLE);
        RB_EXPECT(frame->image_acquired != VK_NULL_HANDLE);
        RB_EXPECT(frame->done != VK_NULL_HANDLE);
    }
    for (u32 i = 0; i < vk(renderer)->swapchain.image_count; ++i) {
        RB_EXPECT(vk(renderer)->swapchain.rendered[i] != VK_NULL_HANDLE);
    }
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, begin_frame_shows_a_visible_window) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = vk(renderer)->swapchain.handle;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(renderer->in_frame);
    /* Same size: nothing to rebuild. */
    RB_EXPECT(vk(renderer)->swapchain.handle == first);
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!renderer->in_frame);
    rb_test_window_close(&test);
}

/*
 * More frames than copies and than images: every copy and every image is
 * reused, the case where a missing wait or a shared semaphore shows up in
 * the validation layers.
 */
RB_TEST(vulkan_renderer, frames_cycle_through_their_copies) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < 3 * RB_VK_SWAPCHAIN_MAX_IMAGES; ++i) {
        RB_EXPECT_EQ_UINT(vk(renderer)->frame_index, i % RB_VK_FRAMES_IN_FLIGHT);
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        RB_EXPECT(vk(renderer)->image_index < vk(renderer)->swapchain.image_count);
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* Pretends the swapchain was built for another size, as after a resize. */
RB_TEST(vulkan_renderer, begin_frame_rebuilds_when_the_size_changed) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    /* A frame first: the rebuild must also wait for frames still on the GPU. */
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    VkSwapchainKHR first = vk(renderer)->swapchain.handle;
    vk(renderer)->built_width += 1;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(vk(renderer)->swapchain.handle != first);
    rb_window_size size = rb_window_get_size(test.platform, test.window);
    RB_EXPECT_EQ_UINT(vk(renderer)->built_width, size.pixel_width);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/* As after VK_ERROR_OUT_OF_DATE_KHR or VK_SUBOPTIMAL_KHR, at the same size. */
RB_TEST(vulkan_renderer, begin_frame_rebuilds_a_stale_swapchain) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = vk(renderer)->swapchain.handle;
    vk(renderer)->swapchain_stale = true;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(vk(renderer)->swapchain.handle != first);
    RB_EXPECT(!vk(renderer)->swapchain_stale);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/* The request waits for the next frame, whose begin builds the swapchain for it. */
RB_TEST(vulkan_renderer, set_vsync_rebuilds_at_the_next_frame) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    VkSwapchainKHR first = vk(renderer)->swapchain.handle;
    rb_renderer_set_vsync(renderer, RB_VSYNC_ON); /* already asked for: nothing to rebuild */
    RB_EXPECT(!vk(renderer)->swapchain_stale);
    rb_renderer_set_vsync(renderer, RB_VSYNC_OFF);
    RB_EXPECT(vk(renderer)->swapchain.handle == first);
    RB_EXPECT_EQ_INT(rb_renderer_get_info(renderer).vsync, RB_VSYNC_OFF);
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT(vk(renderer)->swapchain.handle != first);
    rb_renderer_end_frame(renderer);
    rb_renderer_set_vsync(renderer, RB_VSYNC_ON);
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    RB_EXPECT_EQ_INT(vk(renderer)->swapchain.present_mode, VK_PRESENT_MODE_FIFO_KHR);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, a_failed_renderer_shows_nothing) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    vk(renderer)->failed = true;
    RB_EXPECT(!rb_renderer_begin_frame(renderer));
    RB_EXPECT(!renderer->in_frame);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Pipeline and quads
 * ========================================================================== */

RB_TEST(vulkan_renderer, pipelines_are_built_for_the_swapchain_format) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT(vk(renderer)->pipelines.layout != VK_NULL_HANDLE);
    for (u32 i = 0; i < RB_RENDERER_SHAPE_COUNT; ++i) {
        RB_EXPECT(vk(renderer)->pipelines.shapes[i] != VK_NULL_HANDLE);
    }
    RB_EXPECT_EQ_INT(vk(renderer)->pipelines.color_format, vk(renderer)->swapchain.format.format);
    rb_test_window_close(&test);
}

/* As if a rebuilt swapchain came with another format: the pipelines follow it. */
RB_TEST(vulkan_renderer, a_new_swapchain_format_rebuilds_the_pipelines) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    VkPipeline first = vk(renderer)->pipelines.shapes[RB_RENDERER_SHAPE_QUAD];
    vk(renderer)->pipelines.color_format = VK_FORMAT_R8G8B8A8_UNORM;
    vk(renderer)->swapchain_stale = true;
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    for (u32 i = 0; i < RB_RENDERER_SHAPE_COUNT; ++i) {
        RB_EXPECT(vk(renderer)->pipelines.shapes[i] != VK_NULL_HANDLE);
    }
    RB_EXPECT(vk(renderer)->pipelines.shapes[RB_RENDERER_SHAPE_QUAD] != first);
    RB_EXPECT_EQ_INT(vk(renderer)->pipelines.color_format, vk(renderer)->swapchain.format.format);
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test);
}

/*
 * Every kind of quad a game may send, over more frames than copies: partly or
 * wholly outside the window, empty, fractional, translucent. Validation would
 * report a draw without a pipeline, viewport, view or buffer of records.
 */
RB_TEST(vulkan_renderer, quads_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* ============================================================================
 * 2D camera
 * ========================================================================== */

/*
 * World, then pixels, then world again within each frame: viewport, scissor
 * and the view change between draws. Validation would report a bad viewport
 * or a push outside the layout's range.
 */
RB_TEST(vulkan_renderer, camera_switches_spaces_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* A field so flat it rounds to no pixels: an empty scissor, nothing drawn. */
RB_TEST(vulkan_renderer, an_empty_field_draws_nothing_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_camera2d camera = rb_camera2d_make((rb_vec2){0.0f, 0.0f}, (rb_vec2){10000.0f, 1.0f});
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_set_camera(renderer, &camera);
    rb_renderer_draw_quad(renderer, -10.0f, -1.0f, 20.0f, 2.0f,
                          rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f));
    rb_renderer_end_frame(renderer);
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/*
 * Viewports partly off the window, larger than any device's viewport limit,
 * wholly off it and empty: the viewport stays the whole image, the scissor is
 * clipped to it. Validation would report a negative scissor offset or a
 * viewport beyond maxViewportDimensions.
 */
RB_TEST(vulkan_renderer, camera_viewports_anywhere_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Textures
 * ========================================================================== */

/* 2x2: red, green / blue, half-transparent white. */
static const u8 TEST_PIXELS[2 * 2 * 4] = {
    255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128,
};

static rb_texture create_test_texture(rb_renderer *renderer, rb_texture_filter filter) {
    return rb_texture_create(
        renderer,
        &(rb_texture_desc){.width = 2, .height = 2, .pixels = TEST_PIXELS, .filter = filter});
}

RB_TEST(vulkan_renderer, startup_creates_the_shared_texture_objects) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    const rb_vk_textures *textures = &vk(renderer)->textures;
    RB_EXPECT(textures->set_layout != VK_NULL_HANDLE);
    RB_EXPECT(textures->pool != VK_NULL_HANDLE);
    RB_EXPECT(textures->samplers[RB_TEXTURE_FILTER_NEAREST] != VK_NULL_HANDLE);
    RB_EXPECT(textures->samplers[RB_TEXTURE_FILTER_LINEAR] != VK_NULL_HANDLE);
    RB_EXPECT_EQ_UINT(renderer->max_texture_size,
                      vk(renderer)->device.properties.limits.maxImageDimension2D);
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, a_texture_has_its_objects_until_destroyed) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    RB_REQUIRE(texture.id != 0);
    const rb_vk_texture *slot = &vk(renderer)->textures.slots[rb_handle_index(texture.id)];
    RB_EXPECT(slot->image != VK_NULL_HANDLE && slot->memory != VK_NULL_HANDLE);
    RB_EXPECT(slot->view != VK_NULL_HANDLE && slot->set != VK_NULL_HANDLE);
    RB_EXPECT_EQ_UINT(slot->width, 2);
    RB_EXPECT_EQ_UINT(slot->height, 2);
    rb_texture_destroy(renderer, texture);
    RB_EXPECT(slot->image == VK_NULL_HANDLE && slot->set == VK_NULL_HANDLE);
    rb_test_window_close(&test);
}

/* At least the pixels: how much the GPU adds to them is its own affair. */
RB_TEST(vulkan_renderer, info_has_the_memory_of_the_textures_alive) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    static const u8  pixels[64 * 32 * 4];
    rb_renderer_info before = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(before.texture_count, 0);
    RB_EXPECT(before.texture_bytes >= 4); /* the white pixel */
    rb_texture texture = rb_texture_create(
        renderer, &(rb_texture_desc){.width = 64, .height = 32, .pixels = pixels});
    RB_REQUIRE(texture.id != 0);
    rb_renderer_info with = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(with.texture_count, 1);
    RB_EXPECT(with.texture_bytes >= before.texture_bytes + sizeof(pixels));
    rb_texture_destroy(renderer, texture);
    rb_renderer_info after = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(after.texture_count, 0);
    RB_EXPECT_EQ_UINT(after.texture_bytes, before.texture_bytes);
    rb_test_window_close(&test);
}

/* A block for each frame in flight, made by its first draw and kept. */
RB_TEST(vulkan_renderer, info_has_the_memory_of_the_frames_shapes) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).buffer_count, 0);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(renderer).buffer_bytes, 0);
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT; ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_draw_quad(renderer, 1.0f, 1.0f, 5.0f, 5.0f, rb_color_srgb(1, 0, 0, 1));
        rb_renderer_end_frame(renderer);
    }
    rb_renderer_info info = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(info.buffer_count, RB_VK_FRAMES_IN_FLIGHT);
    RB_EXPECT(info.buffer_bytes >= (u64)RB_VK_FRAMES_IN_FLIGHT * RB_VK_STREAM_BLOCK_SIZE);
    rb_test_window_close(&test);
}

/* The driver's functions, and the allocations made through them and not yet freed. */
static PFN_vkAllocateMemory g_allocate_memory;
static PFN_vkFreeMemory     g_free_memory;
static u32                  g_live_allocations;

static VkResult VKAPI_CALL allocate_counted(VkDevice device, const VkMemoryAllocateInfo *info,
                                            const VkAllocationCallbacks *callbacks,
                                            VkDeviceMemory              *memory) {
    VkResult result = g_allocate_memory(device, info, callbacks, memory);
    g_live_allocations += result == VK_SUCCESS ? 1u : 0u;
    return result;
}

static void VKAPI_CALL free_counted(VkDevice device, VkDeviceMemory memory,
                                    const VkAllocationCallbacks *callbacks) {
    g_free_memory(device, memory, callbacks);
    --g_live_allocations;
}

/* An upload's buffer and a capture's are given back: what is left is all in the info. */
RB_TEST(vulkan_renderer, info_misses_no_memory_allocated) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    /* From here on: the white texture is already there, and not in the info's count either. */
    rb_vk_device_functions *functions = &vk(renderer)->device.vk;
    g_allocate_memory = functions->vkAllocateMemory;
    g_free_memory = functions->vkFreeMemory;
    g_live_allocations = 0;
    functions->vkAllocateMemory = allocate_counted;
    functions->vkFreeMemory = free_counted;

    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    RB_EXPECT(texture.id != 0);
    RB_EXPECT_EQ_UINT(g_live_allocations, 1);
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT; ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_draw_quad(renderer, 1.0f, 1.0f, 5.0f, 5.0f, rb_color_srgb(1, 0, 0, 1));
        rb_renderer_capture_frame(renderer);
        rb_renderer_end_frame(renderer);
        RB_EXPECT(rb_renderer_get_captured_image(renderer) != NULL);
    }
    rb_renderer_info info = rb_renderer_get_info(renderer);
    RB_EXPECT_EQ_UINT(g_live_allocations, info.texture_count + info.buffer_count);
    rb_texture_destroy(renderer, texture);
    RB_EXPECT_EQ_UINT(g_live_allocations, info.buffer_count);

    functions->vkAllocateMemory = g_allocate_memory;
    functions->vkFreeMemory = g_free_memory;
    rb_test_window_close(&test);
}

/*
 * The previous frame drew with it and may still be on the GPU: validation would
 * report it in use.
 */
RB_TEST(vulkan_renderer, a_begun_frame_destroys_a_texture_before_it_draws) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_sprite sprite = {.rect = {0.0f, 0.0f, 10.0f, 10.0f},
                        .texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST),
                        .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)};
    for (u32 i = 0; i < 2 * RB_VK_FRAMES_IN_FLIGHT + 1; ++i) {
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_set_draws_allowed(renderer, false); /* as the app does during the updates */
        rb_texture old = sprite.texture;
        rb_texture_destroy(renderer, old);
        RB_EXPECT(!rb_texture_is_valid(renderer, old));
        sprite.texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
        rb_renderer_set_draws_allowed(renderer, true);
        rb_renderer_draw_sprite(renderer, &sprite);
        rb_renderer_end_frame(renderer);
    }
    rb_test_window_close(&test);
}

/* Every slot taken: the next one fails, a freed slot is handed out again. */
RB_TEST(vulkan_renderer, textures_fill_every_slot) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    static rb_texture textures[RB_RENDERER_MAX_TEXTURES];
    for (u32 i = 0; i < RB_RENDERER_MAX_TEXTURES; ++i) {
        textures[i] = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
        RB_EXPECT(textures[i].id != 0);
    }
    RB_EXPECT_EQ_UINT(create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR).id, 0);
    rb_texture_destroy(renderer, textures[7]);
    rb_texture again = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    RB_EXPECT(again.id != 0 && again.id != textures[7].id);
    /* The rest is left to shutdown, as a game may. */
    rb_test_window_close(&test);
}

/*
 * Plain and textured quads mixed, both filters, a texture created inside a
 * frame, zero and stale handles, over more frames than copies: validation
 * would report a draw without a set, a set in the wrong layout, an image not
 * yet uploaded.
 */
RB_TEST(vulkan_renderer, textured_quads_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_texture nearest = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture linear = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture_destroy(renderer, stale);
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/*
 * Regions: one texel, the whole texture, past its edge, mirrored by a negative
 * size, on a zero and a stale handle, in pixels and through a camera.
 */
RB_TEST(vulkan_renderer, texture_regions_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture_destroy(renderer, stale);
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Sprites
 * ========================================================================== */

/*
 * Every kind of sprite: upright and turned (a huge angle too), plain,
 * textured, with a region and mirrored, on a zero and a stale handle, with no
 * color, in pixels and through a camera. Validation would report a draw without
 * a set.
 */
RB_TEST(vulkan_renderer, sprites_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_texture texture = create_test_texture(renderer, RB_TEXTURE_FILTER_LINEAR);
    rb_texture stale = create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST);
    rb_texture_destroy(renderer, stale);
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* A font's atlas and its glyphs, across frames. */
RB_TEST(vulkan_renderer, glyphs_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_font *font = rb_font_create_builtin(rb_heap_allocator(), renderer);
    RB_REQUIRE(font != NULL);
    rb_color white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    for (u32 frame = 0; frame < 3; ++frame) {
        if (!rb_renderer_begin_frame(renderer)) {
            RB_EXPECT(false);
            break;
        }
        f32 pen = 10.0f;
        for (const char *c = "Score 120"; *c != '\0'; ++c) {
            rb_glyph glyph = rb_font_get_glyph(font, (u8)*c);
            rb_renderer_draw_sprite(
                renderer,
                &(rb_sprite){.rect = {pen + glyph.offset.x * 2.0f, 40.0f + glyph.offset.y * 2.0f,
                                      glyph.source.width * 2.0f, glyph.source.height * 2.0f},
                             .texture = rb_font_get_atlas(font),
                             .source = glyph.source,
                             .color = white});
            pen += glyph.advance * 2.0f;
        }
        rb_renderer_end_frame(renderer);
    }
    rb_font_destroy(font);
    rb_test_window_close(&test);
}

/* Destroying the shared objects with textures alive frees them too: validation sees no leak. */
RB_TEST(vulkan_renderer, destroying_the_textures_frees_those_alive) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    for (u32 i = 0; i < 3; ++i) {
        RB_EXPECT(create_test_texture(renderer, RB_TEXTURE_FILTER_NEAREST).id != 0);
    }
    /* The pipeline keeps no reference to the set layout once built: destroying it is allowed. */
    rb_vk_textures_deinit(&vk(renderer)->textures, &vk(renderer)->device);
    for (u32 i = 0; i < RB_RENDERER_TEXTURE_SLOTS; ++i) {
        RB_EXPECT(vk(renderer)->textures.slots[i].image == VK_NULL_HANDLE);
    }
    RB_EXPECT(vk(renderer)->textures.pool == VK_NULL_HANDLE);
    /* Shutdown finds them zeroed and skips them. */
    rb_test_window_close(&test);
}

/* ============================================================================
 * Circles
 * ========================================================================== */

/*
 * Every kind of circle: disc, ring, arc, sector, tiny, larger than the window,
 * out of it, with nothing to draw, with every default out of range; mixed with
 * textured sprites, so the pipelines switch back and forth with a set bound;
 * in pixels, through a camera, through a field with no pixels. Validation
 * would report a draw that reads past its records, or whose pipeline layout does
 * not match what is bound.
 */
RB_TEST(vulkan_renderer, circles_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/*
 * Rounded corners and borders of every size, out of range too, turned and
 * textured; mixed with plain quads and circles, so each pipeline follows each
 * other one; in pixels, through a camera, through a field with no pixels.
 */
RB_TEST(vulkan_renderer, sprites_with_edges_are_drawn_without_validation_messages) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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
    RB_EXPECT(!vk(renderer)->failed);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Frame capture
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
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    /* Every desktop driver we run on offers it; without it the feature is gone. */
    RB_EXPECT(vk(renderer)->swapchain.capturable);
    RB_EXPECT(rb_vk_capture_supports(vk(renderer)->swapchain.format.format));
    rb_test_window_close(&test);
}

RB_TEST(vulkan_renderer, nothing_captured_until_asked) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    RB_EXPECT(rb_renderer_get_captured_image(renderer) == NULL);
    rb_test_window_close(&test);
}

/*
 * The clear color and a quad come back as the window shows them: sRGB bytes,
 * RGBA order whatever the swapchain's, opaque, at the swapchain's size.
 */
RB_TEST(vulkan_renderer, a_captured_frame_holds_what_was_drawn) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.2f, 0.4f, 0.6f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    /* Drawn after the booking: still in the capture, taken when the frame ends. */
    rb_renderer_draw_quad(renderer, 8.0f, 8.0f, 16.0f, 16.0f,
                          rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f));
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    RB_EXPECT_EQ_UINT(image->width, vk(renderer)->swapchain.extent.width);
    RB_EXPECT_EQ_UINT(image->height, vk(renderer)->swapchain.extent.height);
    static const u8 clear[4] = {51, 102, 153, 255};
    static const u8 red[4] = {255, 0, 0, 255};
    RB_EXPECT(pixel_near(image, 16, 16, red, 0));
    RB_EXPECT(pixel_near(image, 4, 4, clear, 1));
    RB_EXPECT(pixel_near(image, image->width - 1, image->height - 1, clear, 1));
    rb_test_window_close(&test);
}

/*
 * More than the frame's first block of memory holds, for more frames than
 * copies: the blocks are written again. The last quad drawn is over the others,
 * in every batch.
 */
RB_TEST(vulkan_renderer, a_captured_frame_of_many_batches_loses_none) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    const u32       per_block = RB_VK_STREAM_BLOCK_SIZE / (u32)sizeof(rb_renderer_quad);
    static const u8 black[4] = {0, 0, 0, 255};
    static const u8 colors[2][4] = {{255, 0, 0, 255}, {0, 0, 255, 255}};
    for (u32 frame = 0; frame < RB_VK_FRAMES_IN_FLIGHT + 2; ++frame) {
        rb_color color = frame % 2 == 0 ? rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f)
                                        : rb_color_srgb(0.0f, 0.0f, 1.0f, 1.0f);
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_capture_frame(renderer);
        /* One pixel each, along the first 64 columns; what is past the last row starts again. */
        for (u32 i = 0; i < 2 * per_block; ++i) {
            rb_renderer_draw_quad(renderer, (f32)(i % 64), (f32)(i / 64 % 100), 1.0f, 1.0f, color);
        }
        rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 8.0f, 8.0f, rb_color_srgb(0, 0, 0, 1));
        rb_renderer_end_frame(renderer);
        const rb_image *image = rb_renderer_get_captured_image(renderer);
        RB_REQUIRE(image != NULL);
        RB_EXPECT(pixel_near(image, 4, 4, black, 0));
        for (u32 i = 0; i < 6400; ++i) {
            u32 x = i % 64;
            u32 y = i / 64;
            if (x < 8 && y < 8) {
                continue;
            }
            if (!pixel_near(image, x, y, colors[frame % 2], 0)) {
                RB_EXPECT(!"a quad is missing");
                break;
            }
        }
    }
    for (u32 i = 0; i < RB_VK_FRAMES_IN_FLIGHT; ++i) {
        RB_EXPECT_EQ_UINT(vk(renderer)->frames[i].shapes.block_count, 2);
    }
    rb_test_window_close(&test);
}

/* Each kind among the others, one over the other: the order is that of the calls. */
RB_TEST(vulkan_renderer, captured_shapes_cover_those_drawn_before) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_color red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    rb_color green = rb_color_srgb(0.0f, 1.0f, 0.0f, 1.0f);
    rb_color blue = rb_color_srgb(0.0f, 0.0f, 1.0f, 1.0f);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_draw_quad(renderer, 0.0f, 0.0f, 80.0f, 80.0f, red);
    rb_renderer_draw_circle(
        renderer, &(rb_circle){.center = {40.0f, 40.0f}, .radius = 30.0f, .color = green});
    rb_renderer_draw_sprite(
        renderer,
        &(rb_sprite){.rect = {25.0f, 25.0f, 30.0f, 30.0f}, .corner_radius = 4.0f, .color = blue});
    rb_renderer_draw_quad(renderer, 35.0f, 35.0f, 10.0f, 10.0f, red);
    rb_renderer_end_frame(renderer);
    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 red_pixel[4] = {255, 0, 0, 255};
    static const u8 green_pixel[4] = {0, 255, 0, 255};
    static const u8 blue_pixel[4] = {0, 0, 255, 255};
    RB_EXPECT(pixel_near(image, 2, 2, red_pixel, 0));
    RB_EXPECT(pixel_near(image, 40, 15, green_pixel, 0));
    RB_EXPECT(pixel_near(image, 40, 28, blue_pixel, 0));
    RB_EXPECT(pixel_near(image, 40, 40, red_pixel, 0));
    rb_test_window_close(&test);
}

/* Half of the quad's light and half of the white under it. */
RB_TEST(vulkan_renderer, a_translucent_quad_lets_the_background_through) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_draw_quad(renderer, 8.0f, 8.0f, 16.0f, 16.0f,
                          rb_color_linear(0.5f, 0.0f, 0.0f, 0.5f));
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    /* In light: red 0.75, green and blue 0.5. */
    static const u8 mixed[4] = {225, 188, 188, 255};
    RB_EXPECT(pixel_near(image, 16, 16, mixed, 1));
    rb_test_window_close(&test);
}

/*
 * The middle between an opaque orange pixel and a transparent one, enlarged with
 * the linear filter over white: half orange and half white. The transparent one
 * holds green, which must not show: not black, whose light is zero anyway.
 */
RB_TEST(vulkan_renderer, transparent_pixels_do_not_color_an_edge) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    static const u8 pixels[] = {255, 128, 0, 255, 0, 255, 0, 0};
    rb_sprite       sprite = {.rect = {0.0f, 0.0f, 200.0f, 100.0f},
                              .texture = rb_texture_create(
                                  renderer, &(rb_texture_desc){.width = 2,
                                                               .height = 1,
                                                               .pixels = pixels,
                                                               .filter = RB_TEXTURE_FILTER_LINEAR}),
                              .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)};
    rb_renderer_set_clear_color(renderer, rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_draw_sprite(renderer, &sprite);
    /* The shader of the rounded corners blends by itself: it must agree. */
    sprite.rect.y = 120.0f;
    sprite.corner_radius = 4.0f;
    rb_renderer_draw_sprite(renderer, &sprite);
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    /* In light: red 1, green (0.216 + 1) / 2, blue 1 / 2. */
    static const u8 middle[4] = {255, 205, 188, 255};
    RB_EXPECT(pixel_near(image, 100, 50, middle, 3));
    RB_EXPECT(pixel_near(image, 100, 170, middle, 3));
    rb_texture_destroy(renderer, sprite.texture);
    rb_test_window_close(&test);
}

/*
 * A cell of 4x4 green pixels among red ones, drawn 6 times as large at every
 * quarter of a pixel, with either filter: no red must show, not even where a
 * pixel's center falls right on an edge of the quad, on whichever side of the
 * window a flip or a turn brings the cell's. The texture is 12 pixels wide, so
 * that a position in it is not exact as a fraction of its size.
 */
RB_TEST(vulkan_renderer, a_sprite_never_shows_what_is_beside_its_region) {
    static const struct {
        f32  quarter_turns;
        f32  side;
        f32  corner_radius;
        bool flip;
    } cases[] = {{0.0f, 24.0f, 0.0f, false}, {1.0f, 24.0f, 0.0f, false},
                 {2.0f, 24.0f, 0.0f, false}, {3.0f, 24.0f, 0.0f, false},
                 {0.0f, 24.0f, 0.0f, true},  {1.0f, 24.0f, 0.0f, true},
                 {0.3f, 24.0f, 0.0f, true},  {0.0f, -24.0f, 0.0f, false},
                 {0.0f, 24.0f, 6.0f, false}, {2.0f, 24.0f, 6.0f, true}};
    static const rb_texture_filter filters[] = {RB_TEXTURE_FILTER_NEAREST,
                                                RB_TEXTURE_FILTER_LINEAR};
    u8                             pixels[12 * 12 * 4];
    for (u32 i = 0; i < 12 * 12; ++i) {
        bool inside = i % 12 / 4 == 1 && i / 12 / 4 == 1;
        memcpy(&pixels[i * 4], inside ? (const u8[]){0, 255, 0, 255} : (const u8[]){255, 0, 0, 255},
               4);
    }
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    for (usize f = 0; f < RB_ARRAY_COUNT(filters); ++f) {
        rb_texture texture = rb_texture_create(
            renderer,
            &(rb_texture_desc){.width = 12, .height = 12, .pixels = pixels, .filter = filters[f]});
        RB_REQUIRE(rb_renderer_begin_frame(renderer));
        rb_renderer_capture_frame(renderer);
        for (u32 i = 0; i < RB_ARRAY_COUNT(cases) * 4; ++i) {
            /* Four squares for each case, a quarter of a pixel further each time, in rows of 8. */
            u32 c = i / 4;
            f32 shift = 0.25f * (f32)(i % 4);
            rb_renderer_draw_sprite(renderer,
                                    &(rb_sprite){.rect = {20.0f + 40.0f * (f32)(i % 8) + shift,
                                                          20.0f + 40.0f * (f32)(i / 8) + shift,
                                                          cases[c].side, cases[c].side},
                                                 .centered = true,
                                                 .rotation = cases[c].quarter_turns * RB_PI * 0.5f,
                                                 .texture = texture,
                                                 .source = {4.0f, 4.0f, 4.0f, 4.0f},
                                                 .flip_x = cases[c].flip,
                                                 .flip_y = cases[c].flip,
                                                 .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f),
                                                 .corner_radius = cases[c].corner_radius});
        }
        rb_renderer_end_frame(renderer);

        const rb_image *image = rb_renderer_get_captured_image(renderer);
        RB_REQUIRE(image != NULL);
        u32 reds = 0;
        u32 greens = 0;
        for (u32 i = 0; i < image->width * image->height; ++i) {
            reds += image->pixels[i * 4] > 0 ? 1u : 0u;
            greens += image->pixels[i * 4 + 1] == 255 ? 1u : 0u;
        }
        RB_EXPECT_EQ_UINT(reds, 0);
        /* The squares were drawn, whole: 576 pixels each, less with round corners. */
        RB_EXPECT(greens > RB_ARRAY_COUNT(cases) * 4 * 500);
        rb_texture_destroy(renderer, texture);
    }
    rb_test_window_close(&test);
}

/*
 * An image of 4x4, a different gray for each pixel, cut a pixel from every side
 * and drawn 3 times as large: the corners are 3x3 blocks of one gray wherever the
 * panel ends, a side keeps its two grays along the edge, no gap is left between.
 */
RB_TEST(vulkan_renderer, a_captured_sprite_cut_in_nine_keeps_its_corners) {
    u8 pixels[4 * 4 * 4];
    for (u32 i = 0; i < 16; ++i) {
        u8 gray = (u8)(90 + i * 10);
        memcpy(&pixels[i * 4], (const u8[]){gray, gray, gray, 255}, 4);
    }
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    rb_renderer_set_clear_color(renderer, rb_color_srgb(0.0f, 0.0f, 0.0f, 1.0f));
    rb_texture texture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = 4, .height = 4, .pixels = pixels});
    static const rb_rect panel = {20.0f, 30.0f, 101.0f, 47.0f};
    rb_sprite            sprite = {.rect = panel,
                                   .texture = texture,
                                   .slice = {1.0f, 1.0f, 1.0f, 1.0f},
                                   .slice_scale = 3.0f,
                                   .color = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f)};
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_draw_sprite(renderer, &sprite);
    /* Turned, only for the gaps. */
    sprite.rect.x = 170.0f;
    sprite.rotation = 0.4f;
    rb_renderer_draw_sprite(renderer, &sprite);
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    const u32 left = 20, top = 30, right = 120, bottom = 76; /* the last pixels inside */
    static const struct {
        u32 dx; /* from the corner, inward */
        u32 dy;
    } inside[] = {{0, 0}, {2, 0}, {0, 2}, {2, 2}};
    for (usize i = 0; i < RB_ARRAY_COUNT(inside); ++i) {
        u32 x = inside[i].dx, y = inside[i].dy;
        RB_EXPECT(pixel_near(image, left + x, top + y, (const u8[]){90, 90, 90, 255}, 1));
        RB_EXPECT(pixel_near(image, right - x, top + y, (const u8[]){120, 120, 120, 255}, 1));
        RB_EXPECT(pixel_near(image, left + x, bottom - y, (const u8[]){210, 210, 210, 255}, 1));
        RB_EXPECT(pixel_near(image, right - x, bottom - y, (const u8[]){240, 240, 240, 255}, 1));
    }
    /* Just past the corner, the top side; then the middle, a quarter of the way in. */
    RB_EXPECT(pixel_near(image, left + 3, top + 2, (const u8[]){100, 100, 100, 255}, 1));
    RB_EXPECT(pixel_near(image, right - 3, top + 2, (const u8[]){110, 110, 110, 255}, 1));
    RB_EXPECT(pixel_near(image, left + 25, top + 12, (const u8[]){140, 140, 140, 255}, 1));
    RB_EXPECT(pixel_near(image, left - 1, top, (const u8[]){0, 0, 0, 255}, 0));
    RB_EXPECT(pixel_near(image, right + 1, bottom, (const u8[]){0, 0, 0, 255}, 0));
    u32 lit = 0;
    for (u32 y = 0; y < image->height; ++y) {
        for (u32 x = 0; x < 145 && x < image->width; ++x) {
            lit += image->pixels[(y * image->width + x) * 4] > 0 ? 1u : 0u;
        }
    }
    RB_EXPECT_EQ_UINT(lit, 101 * 47);
    /* On each row of the turned one, no dark pixel between the first and the last lit. */
    u32 gaps = 0;
    for (u32 y = 0; y < image->height; ++y) {
        const u8 *row = &image->pixels[y * image->width * 4];
        u32       first = image->width, last = 0;
        for (u32 x = 145; x < image->width; ++x) {
            if (row[x * 4] > 0) {
                first = x < first ? x : first;
                last = x;
            }
        }
        for (u32 x = first; x < last; ++x) {
            gaps += row[x * 4] == 0 ? 1u : 0u;
        }
    }
    RB_EXPECT_EQ_UINT(gaps, 0);
    rb_texture_destroy(renderer, texture);
    rb_test_window_close(&test);
}

/*
 * A camera with a viewport: a 16x9 field in a 32x18 viewport at (40, 20), so 2
 * pixels per unit. The quad covering the field fills x 40..71, y 20..37; the
 * one at (-2, -2), outside the area shown, is clipped away.
 */
RB_TEST(vulkan_renderer, a_captured_viewport_holds_its_field) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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

    const rb_image *image = rb_renderer_get_captured_image(renderer);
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
    rb_test_window_close(&test);
}

/*
 * Sprites turned a quarter, clockwise, about their centers, as the
 * window shows them. A 40 x 10 bar centered on (30, 30) stands up: x 25..35,
 * y 10..50. The 2x2 test texture (red, green / blue, white), 40 x 40 centered
 * on (220, 120), turns with its quad: red moves from the top left to the top
 * right, blue from the bottom left to the top left.
 */
RB_TEST(vulkan_renderer, a_captured_sprite_turns_about_its_center) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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

    const rb_image *image = rb_renderer_get_captured_image(renderer);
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
    rb_test_window_close(&test);
}

/*
 * Circles as the window shows them. Centers on (x.5, y.5), so the
 * pixel centers of row y sit level with them. A red disc of radius 30 at
 * (60.5, 60.5): in its row, pixel 89's center is a pixel inside the edge
 * (covered), 90's on it (half covered), 91's a pixel outside (empty). Half of
 * red over the clear color, mixed in linear light: red
 * 0.5 * 1 + 0.5 * 0.033 = 0.517, green 0.5 * 0.133, blue 0.5 * 0.318, which
 * the sRGB image stores as 191, 73, 111. A white ring of radius 30, 6 thick,
 * at (160.5, 60.5): empty in the middle. A white arc of radius 30, 10 thick,
 * a quarter turn, at (260.5, 60.5): its middle along +x, then one turned a
 * quarter clockwise at (260.5, 170.5), its middle pointing down. A white
 * sector, half a turn, at (60.5, 170.5): the right half of a disc.
 */
RB_TEST(vulkan_renderer, captured_circles_are_round_with_soft_edges) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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

    const rb_image *image = rb_renderer_get_captured_image(renderer);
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
    rb_test_window_close(&test);
}

/*
 * Rounded corners and borders as the window shows them, over black: a channel
 * half covered, or of alpha 0.5, is stored as 188, half the light in sRGB.
 */
RB_TEST(vulkan_renderer, captured_sprites_have_rounded_corners_and_borders) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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

    const rb_image *image = rb_renderer_get_captured_image(renderer);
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
    rb_test_window_close(&test);
}

/*
 * Through a camera radius and border are in its units, the fading edge still a
 * pixel: 2 pixels a unit here, so the 8 x 5 sprite at (2, 2) fills x 44..59,
 * y 24..33, sharp on whole pixels, its border of one unit 2 pixels wide.
 */
RB_TEST(vulkan_renderer, captured_borders_follow_the_camera) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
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

    const rb_image *image = rb_renderer_get_captured_image(renderer);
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
    rb_test_window_close(&test);
}

/*
 * 21 pixels high, so one row has its center on the middle line. A border of 10.5 leaves nothing
 * inside; one of 10.25 half a pixel, so that row is half border and half fill.
 */
RB_TEST(vulkan_renderer, captured_borders_meet_in_the_middle) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    const rb_color   red = rb_color_srgb(1.0f, 0.0f, 0.0f, 1.0f);
    const rb_color   white = rb_color_srgb(1.0f, 1.0f, 1.0f, 1.0f);
    static const f32 widths[] = {10.5f, 10.25f, 30.0f};
    for (u32 i = 0; i < RB_ARRAY_COUNT(widths); ++i) {
        rb_renderer_draw_sprite(renderer,
                                &(rb_sprite){.rect = {10.0f, 10.0f + 30.0f * (f32)i, 60.0f, 21.0f},
                                             .color = red,
                                             .border_width = widths[i],
                                             .border_color = white});
    }
    rb_renderer_end_frame(renderer);

    const rb_image *image = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(image != NULL);
    static const u8 all_white[4] = {255, 255, 255, 255};
    static const u8 half_red[4] = {255, 188, 188, 255};
    for (u32 y = 10; y < 31; ++y) {
        RB_EXPECT(pixel_near(image, 40, y, all_white, 0));
        RB_EXPECT(pixel_near(image, 40, y + 60, all_white, 0));
    }
    RB_EXPECT(pixel_near(image, 40, 49, all_white, 0));
    RB_EXPECT(pixel_near(image, 40, 50, half_red, 1));
    RB_EXPECT(pixel_near(image, 40, 51, all_white, 0));
    rb_test_window_close(&test);
}

/* ============================================================================
 * A wait that fails
 *
 * Out of memory, not a lost device: the GPU goes on, and what it uses must not
 * be destroyed. The validation layers see it when it is, at the latest when the
 * window closes.
 * ========================================================================== */

static VkResult VKAPI_CALL wait_out_of_memory(VkDevice device, u32 count, const VkFence *fences,
                                              VkBool32 all, u64 timeout) {
    (void)device;
    (void)count;
    (void)fences;
    (void)all;
    (void)timeout;
    return VK_ERROR_OUT_OF_HOST_MEMORY;
}

RB_TEST(vulkan_renderer, an_upload_whose_wait_fails_destroys_nothing_in_use) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    PFN_vkWaitForFences wait = vk(renderer)->device.vk.vkWaitForFences;
    vk(renderer)->device.vk.vkWaitForFences = wait_out_of_memory;
    static const u8 pixels[4] = {255, 255, 255, 255};
    rb_texture      texture =
        rb_texture_create(renderer, &(rb_texture_desc){.width = 1, .height = 1, .pixels = pixels});
    vk(renderer)->device.vk.vkWaitForFences = wait;
    RB_EXPECT(!rb_texture_is_valid(renderer, texture));
    /* One texture lost, not the renderer. */
    RB_EXPECT(rb_renderer_begin_frame(renderer));
    rb_renderer_end_frame(renderer);
    rb_test_window_close(&test); /* which expects no errors */
}

RB_TEST(vulkan_renderer, a_capture_whose_wait_fails_destroys_nothing_in_use) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    PFN_vkWaitForFences wait = vk(renderer)->device.vk.vkWaitForFences;
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    vk(renderer)->device.vk.vkWaitForFences = wait_out_of_memory;
    rb_renderer_end_frame(renderer);
    vk(renderer)->device.vk.vkWaitForFences = wait;
    RB_EXPECT(rb_renderer_get_captured_image(renderer) == NULL);
    RB_EXPECT(!rb_renderer_begin_frame(renderer)); /* stopped, as after any error of its own */
    rb_test_window_close(&test);                   /* which expects no errors */
}

/* A booking is for one frame: the next frame is not captured, the last capture stays. */
RB_TEST(vulkan_renderer, a_capture_is_for_one_frame) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    rb_renderer_capture_frame(renderer);
    rb_renderer_end_frame(renderer);
    const rb_image *first = rb_renderer_get_captured_image(renderer);
    RB_REQUIRE(first != NULL);
    for (u32 i = 0; i < 4; ++i) {
        if (!rb_renderer_begin_frame(renderer)) {
            continue;
        }
        RB_EXPECT(!vk(renderer)->capture.requested);
        rb_renderer_end_frame(renderer);
    }
    RB_EXPECT(rb_renderer_get_captured_image(renderer) == first);
    RB_EXPECT(vk(renderer)->capture.buffer.handle == VK_NULL_HANDLE);
    rb_test_window_close(&test);
}
