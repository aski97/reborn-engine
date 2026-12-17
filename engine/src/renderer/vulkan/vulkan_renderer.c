/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Renderer, Vulkan backend (ADR 0013): the table renderer/renderer_backend.h
 * describes.
 */
#include "renderer/vulkan/vulkan_renderer.h"

#include <reborn/core/log.h>

#include "renderer/vulkan/vulkan_image.h"
#include "renderer/vulkan/vulkan_surface.h"

/*
 * Every Vulkan object that exists, in reverse order of creation: each one
 * needs the one created before it. What was never created is zeroed and
 * skipped, so a startup that failed halfway uses this too.
 */
static void renderer_destroy_objects(rb_vk_renderer *renderer) {
    if (renderer->device.handle != VK_NULL_HANDLE) {
        /* Frames still on the GPU use the frame objects and the swapchain's images. */
        renderer->device.vk.vkDeviceWaitIdle(renderer->device.handle);
        for (u32 i = 0; i < RB_VK_FRAMES_IN_FLIGHT; ++i) {
            rb_vk_frame_deinit(&renderer->frames[i], &renderer->device);
        }
        rb_vk_capture_deinit(&renderer->capture, &renderer->device);
        rb_vk_pipelines_deinit(&renderer->pipelines, &renderer->device);
        rb_vk_swapchain_deinit(&renderer->swapchain, &renderer->device);
        rb_vk_textures_deinit(&renderer->textures, &renderer->device);
    }
    rb_vk_device_deinit(&renderer->device);
    if (renderer->surface != VK_NULL_HANDLE) {
        renderer->instance.vk.vkDestroySurfaceKHR(renderer->instance.handle, renderer->surface,
                                                  NULL);
        renderer->surface = VK_NULL_HANDLE;
    }
    rb_vk_instance_deinit(&renderer->instance);
}

/*
 * The pipelines bake in the format of the images they draw into: built with the
 * first swapchain, rebuilt only if a later one comes with another format. True
 * while there is no swapchain (nothing to draw into, nothing to build for).
 */
static bool renderer_fit_pipelines(rb_vk_renderer *renderer) {
    VkFormat format = renderer->swapchain.format.format;
    if (renderer->swapchain.handle == VK_NULL_HANDLE ||
        format == renderer->pipelines.color_format) {
        return true;
    }
    if (renderer->pipelines.layout != VK_NULL_HANDLE) {
        /* Frames still on the GPU may use them. Rare: a driver changing formats. */
        renderer->device.vk.vkDeviceWaitIdle(renderer->device.handle);
        rb_vk_pipelines_deinit(&renderer->pipelines, &renderer->device);
    }
    return rb_vk_pipelines_init(&renderer->pipelines, &renderer->device, format,
                                renderer->textures.set_layout);
}

static bool renderer_startup(void *state, const rb_renderer_backend_desc *desc,
                             u32 *max_texture_size) {
    rb_vk_renderer *renderer = state;
    rb_allocator    allocator = desc->allocator;
    renderer->allocator = allocator;
    renderer->vsync = desc->vsync;
    renderer->built_width = desc->window_width;
    renderer->built_height = desc->window_height;

    /* Each step runs only if the previous ones succeeded; each failure is logged where it happens.
     */
    bool ok = rb_vk_loader_open(&renderer->loader);
    ok = ok && rb_vk_instance_init(&renderer->instance, &renderer->loader, allocator,
                                   rb_vk_surface_extension(), desc->validation, &renderer->debug);
    ok = ok && rb_vk_surface_create(&renderer->surface, &renderer->loader, &renderer->instance,
                                    &desc->window);
    ok = ok &&
         rb_vk_device_init(&renderer->device, &renderer->instance, allocator, renderer->surface);
    ok = ok && rb_vk_textures_init(&renderer->textures, &renderer->device);
    ok = ok && rb_vk_swapchain_init(&renderer->swapchain, &renderer->instance, &renderer->device,
                                    renderer->surface, allocator, desc->window_width,
                                    desc->window_height, renderer->vsync);
    ok = ok && renderer_fit_pipelines(renderer);
    for (u32 i = 0; ok && i < RB_VK_FRAMES_IN_FLIGHT; ++i) {
        ok = rb_vk_frame_init(&renderer->frames[i], &renderer->device);
    }
    if (!ok) {
        renderer_destroy_objects(renderer);
        rb_vk_loader_close(&renderer->loader);
        return false;
    }
    *max_texture_size = renderer->device.properties.limits.maxImageDimension2D;
    return true;
}

/* Errors are bugs; warnings deserve a look; a clean run says so, proving validation ran. */
static void renderer_log_validation(const rb_vk_debug *debug) {
    const rb_renderer_validation_stats *stats = &debug->stats;
    if (!stats->enabled) {
        return;
    }
    if (stats->errors > 0) {
        RB_LOG_ERROR("Vulkan validation: %u errors, %u warnings", stats->errors, stats->warnings);
    } else if (stats->warnings > 0) {
        RB_LOG_WARN("Vulkan validation: %u warnings", stats->warnings);
    } else {
        RB_LOG_INFO("Vulkan validation: no errors or warnings");
    }
}

static void renderer_shutdown(void *state) {
    rb_vk_renderer *renderer = state;
    /* Destruction first: its own messages count too. */
    renderer_destroy_objects(renderer);
    renderer_log_validation(&renderer->debug);
    rb_vk_loader_close(&renderer->loader);
}

static rb_renderer_validation_stats renderer_get_validation_stats(const void *state) {
    const rb_vk_renderer *renderer = state;
    return renderer->debug.stats;
}

/* Through the resize's path: a frame between begin and end keeps the images it uses. */
static void renderer_set_vsync(void *state, rb_vsync vsync) {
    rb_vk_renderer *renderer = state;
    renderer->vsync = vsync;
    renderer->swapchain_stale = true;
}

static rb_renderer_info renderer_get_info(const void *state) {
    const rb_vk_renderer  *renderer = state;
    const rb_vk_swapchain *swapchain = &renderer->swapchain;
    bool                   has_swapchain = swapchain->handle != VK_NULL_HANDLE;
    const char *mode = has_swapchain ? rb_vk_present_mode_name(swapchain->present_mode) : "none";
    return (rb_renderer_info){
        .gpu_name = renderer->device.properties.deviceName,
        .gpu_type = rb_vk_device_type_name(renderer->device.properties.deviceType),
        /* Modes the engine never asks for, from extensions: not named, still not "none". */
        .present_mode = mode != NULL ? mode : "other",
        .width = has_swapchain ? swapchain->extent.width : 0,
        .height = has_swapchain ? swapchain->extent.height : 0,
        .image_count = has_swapchain ? swapchain->image_count : 0,
    };
}

/* ============================================================================
 * Draws
 * ========================================================================== */

static void renderer_set_space(void *state, const rb_renderer_space *space) {
    rb_vk_renderer               *renderer = state;
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkCommandBuffer               commands = renderer->frames[renderer->frame_index].commands;
    VkExtent2D                    extent = renderer->swapchain.extent;
    /*
     * The viewport is always the whole image (ADR 0034): the projection puts
     * the field where it belongs, so a field partly off the image, larger than
     * maxViewportDimensions or with no pixels needs no viewport of its own. The
     * scissor, which may be empty, keeps the draws inside the field.
     */
    VkViewport viewport = {
        .width = (f32)extent.width,
        .height = (f32)extent.height,
        .maxDepth = 1.0f,
    };
    VkRect2D scissor = {
        .offset = {space->clip.x, space->clip.y},
        .extent = {space->clip.width, space->clip.height},
    };
    vk->vkCmdSetViewport(commands, 0, 1, &viewport);
    vk->vkCmdSetScissor(commands, 0, 1, &scissor);
    /*
     * Only the view: the rest is pushed with each draw. The pipelines share
     * the layout and the view's offset, so it serves quads and circles alike.
     */
    f32 pushed[4] = {space->scale.x, space->scale.y, space->offset.x, space->offset.y};
    _Static_assert(sizeof(pushed) == sizeof(((rb_vk_quad_push *)0)->view), "the whole view");
    vk->vkCmdPushConstants(commands, renderer->pipelines.layout, RB_VK_PUSH_STAGES,
                           offsetof(rb_vk_quad_push, view), sizeof(pushed), pushed);
}

/*
 * Binds `pipeline` unless the last draw used it already. The pushed view, the
 * viewport, the scissor and the texture set stay: the pipelines share their
 * layout, and viewport and scissor are dynamic in all.
 */
static void renderer_use_pipeline(rb_vk_renderer *renderer, VkCommandBuffer commands,
                                  VkPipeline pipeline) {
    if (pipeline != renderer->bound_pipeline) {
        renderer->device.vk.vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        renderer->bound_pipeline = pipeline;
    }
}

/*
 * Binds the texture's set if the last draw used another, pushes the quad, draws
 * six vertices. Only a quad with rounded corners or a border goes through the
 * shader that measures its edges: text and plain sprites, most of a frame, do
 * not pay for it.
 */
static void renderer_draw_quad(void *state, const rb_renderer_quad *quad) {
    rb_vk_renderer               *renderer = state;
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkCommandBuffer               commands = renderer->frames[renderer->frame_index].commands;
    const rb_sprite_edges        *edges = quad->edges;
    renderer_use_pipeline(renderer, commands,
                          edges != NULL ? renderer->pipelines.quad_edges
                                        : renderer->pipelines.quad);
    VkDescriptorSet set = renderer->textures.slots[quad->texture].set;
    if (set != renderer->bound_set) {
        /* Set 0 of the pipeline layout (ADR 0017, D1); it stays bound across draws. */
        vk->vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    renderer->pipelines.layout, 0, 1, &set, 0, NULL);
        renderer->bound_set = set;
    }
    rb_color        color = quad->color;
    rb_vk_quad_push push = {
        .color = {color.r, color.g, color.b, color.a},
        .origin = {quad->corners.origin.x, quad->corners.origin.y},
        .axis_x = {quad->corners.axis_x.x, quad->corners.axis_x.y},
        .axis_y = {quad->corners.axis_y.x, quad->corners.axis_y.y},
        .uv_offset = {quad->uv.x, quad->uv.y},
        .uv_size = {quad->uv.width, quad->uv.height},
    };
    u32 push_size = RB_VK_QUAD_PUSH_SIZE;
    if (edges != NULL) {
        rb_color border = edges->border_color;
        push.size[0] = edges->size.x;
        push.size[1] = edges->size.y;
        push.border_color[0] = border.r;
        push.border_color[1] = border.g;
        push.border_color[2] = border.b;
        push.border_color[3] = border.a;
        push.corner_radius = edges->corner_radius;
        push.border_width = edges->border_width;
        push.pixel = quad->pixel_size;
        push_size = RB_VK_QUAD_EDGES_PUSH_SIZE;
    }
    /* From `color` on: the view pushed by the last change of space stays. */
    vk->vkCmdPushConstants(commands, renderer->pipelines.layout, RB_VK_PUSH_STAGES,
                           RB_VK_QUAD_PUSH_OFFSET, push_size, push.color);
    /* Six vertices, two triangles: the vertex shader builds them from the quad (F1). */
    vk->vkCmdDraw(commands, 6, 1, 0, 0);
}

static void renderer_draw_circle(void *state, const rb_circle_shape *shape, rb_color color) {
    rb_vk_renderer               *renderer = state;
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkCommandBuffer               commands = renderer->frames[renderer->frame_index].commands;
    renderer_use_pipeline(renderer, commands, renderer->pipelines.circle);
    rb_vk_circle_push push = {
        .color = {color.r, color.g, color.b, color.a},
        .center = {shape->center.x, shape->center.y},
        .outer = shape->outer,
        .inner = shape->inner,
        .middle = {shape->middle.x, shape->middle.y},
        .half_sweep = {shape->half_sweep.x, shape->half_sweep.y},
        .extent = shape->extent,
    };
    /* From `color` on, like a quad: the view pushed by the last change of space stays. */
    vk->vkCmdPushConstants(commands, renderer->pipelines.layout, RB_VK_PUSH_STAGES,
                           RB_VK_CIRCLE_PUSH_OFFSET, RB_VK_CIRCLE_PUSH_SIZE, push.color);
    /* The square around the center: two triangles, built by the vertex shader. */
    vk->vkCmdDraw(commands, 6, 1, 0, 0);
}

/* ============================================================================
 * Textures (ADR 0017)
 * ========================================================================== */

/*
 * Inside a frame too: the upload is submitted and waited for on its own, before
 * the frame being recorded is submitted.
 */
static bool renderer_create_texture(void *state, u32 slot, const rb_texture_desc *desc) {
    rb_vk_renderer *renderer = state;
    return rb_vk_textures_add(&renderer->textures, &renderer->device, slot, desc);
}

static void renderer_destroy_texture(void *state, u32 slot) {
    rb_vk_renderer *renderer = state;
    /* Frames still on the GPU may use it (G1: a stall, fine for rare destructions). */
    renderer->device.vk.vkDeviceWaitIdle(renderer->device.handle);
    rb_vk_textures_remove(&renderer->textures, &renderer->device, slot);
}

/* ============================================================================
 * Frames
 * ========================================================================== */

/*
 * An error no rebuild can fix: logged once, then every begin returns false.
 * Out of date and suboptimal never get here.
 */
static void renderer_fail(rb_vk_renderer *renderer, const char *call, VkResult result) {
    RB_LOG_ERROR("%s failed: %s; the renderer stops drawing", call, rb_vk_result_name(result));
    renderer->failed = true;
}

/*
 * The swapchain fits the window, or the window cannot have one. False when
 * there is nothing to draw into: no pixels, a failed rebuild.
 */
static bool renderer_fit_swapchain(rb_vk_renderer *renderer, u32 width, u32 height) {
    bool resized = width != renderer->built_width || height != renderer->built_height;
    if (resized || renderer->swapchain_stale) {
        renderer->built_width = width;
        renderer->built_height = height;
        renderer->swapchain_stale = false;
        /* A failure is logged and leaves no swapchain: checked below. */
        (void)rb_vk_swapchain_init(&renderer->swapchain, &renderer->instance, &renderer->device,
                                   renderer->surface, renderer->allocator, width, height,
                                   renderer->vsync);
        if (!renderer_fit_pipelines(renderer)) {
            RB_LOG_ERROR("No pipelines for the new swapchain; the renderer stops drawing");
            renderer->failed = true;
            return false;
        }
    }
    return renderer->swapchain.handle != VK_NULL_HANDLE;
}

/* The image is acquired: from here on the frame must reach the present (ADR 0013, V1). */
static bool renderer_record_begin(rb_vk_renderer *renderer, const rb_vk_frame *frame,
                                  rb_color clear) {
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkCommandBufferBeginInfo      begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        /* Recorded every frame, submitted once: lets the driver skip reuse bookkeeping. */
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VkResult result = vk->vkBeginCommandBuffer(frame->commands, &begin);
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkBeginCommandBuffer", result);
        return false;
    }
    /*
     * UNDEFINED: the old content is not needed, the clear overwrites it. The
     * source stage is the one the submit waits for the acquire semaphore at:
     * the transition happens only once the presentation engine let go of the
     * image.
     */
    rb_vk_image_transition(&renderer->device, frame->commands,
                           renderer->swapchain.images[renderer->image_index],
                           &(rb_vk_image_transition_desc){
                               .old_layout = VK_IMAGE_LAYOUT_UNDEFINED,
                               .new_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               .dst_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               .dst_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                           });

    VkRenderingAttachmentInfo color = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageView = renderer->swapchain.views[renderer->image_index],
        .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        /* Linear values: the sRGB image encodes them on write (ADR 0013, P1). */
        .clearValue = {.color = {.float32 = {clear.r, clear.g, clear.b, clear.a}}},
    };
    VkRenderingInfo rendering = {
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea = {.offset = {0, 0}, .extent = renderer->swapchain.extent},
        .layerCount = 1,
        .colorAttachmentCount = 1,
        .pColorAttachments = &color,
    };
    vk->vkCmdBeginRendering(frame->commands, &rendering);

    /*
     * A new command buffer has nothing bound. The quad pipeline first, as most
     * draws are plain quads: its layout is the one the view is pushed through,
     * and the other pipelines share it. The first draw binds its texture.
     */
    vk->vkCmdBindPipeline(frame->commands, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          renderer->pipelines.quad);
    renderer->bound_pipeline = renderer->pipelines.quad;
    renderer->bound_set = VK_NULL_HANDLE;
    return true;
}

static bool renderer_begin_frame(void *state, const rb_renderer_frame_desc *desc, u32 *width,
                                 u32 *height) {
    rb_vk_renderer *renderer = state;
    if (renderer->failed ||
        !renderer_fit_swapchain(renderer, desc->window_width, desc->window_height)) {
        return false;
    }
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkDevice                      device = renderer->device.handle;
    rb_vk_frame                  *frame = &renderer->frames[renderer->frame_index];

    /* The GPU must be done with this copy's last submit before it is reused. */
    VkResult result = vk->vkWaitForFences(device, 1, &frame->done, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkWaitForFences", result);
        return false;
    }

    /* Blocks while every image is taken: with FIFO, this is where vsync paces the loop. */
    result =
        vk->vkAcquireNextImageKHR(device, renderer->swapchain.handle, UINT64_MAX,
                                  frame->image_acquired, VK_NULL_HANDLE, &renderer->image_index);
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        /* No image and the semaphore stays unsignaled: skip, the next begin rebuilds. */
        renderer->swapchain_stale = true;
        return false;
    }
    if (result == VK_SUBOPTIMAL_KHR) {
        /* Usable, but no longer a perfect fit: show this one, rebuild at the next begin. */
        renderer->swapchain_stale = true;
    } else if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkAcquireNextImageKHR", result);
        return false;
    }

    /*
     * Reset only now that a submit will follow: resetting before an acquire
     * that fails would leave a fence nobody signals, and the next wait on it
     * would never return.
     */
    result = vk->vkResetFences(device, 1, &frame->done);
    if (result == VK_SUCCESS) {
        result = vk->vkResetCommandPool(device, frame->command_pool, 0);
    }
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "Resetting the frame", result);
        return false;
    }
    if (!renderer_record_begin(renderer, frame, desc->clear_color)) {
        return false;
    }
    *width = renderer->swapchain.extent.width;
    *height = renderer->swapchain.extent.height;
    return true;
}

/* ============================================================================
 * Frame capture (ADR 0024)
 * ========================================================================== */

static void renderer_capture_frame(void *state) {
    rb_vk_renderer *renderer = state;
    renderer->capture.requested = true;
    /* Until this capture finishes, the last one's pixels no longer stand for "the last frame". */
    renderer->capture.valid = false;
    renderer->capture.image = (rb_image){0};
}

static const rb_image *renderer_get_captured_image(const void *state) {
    const rb_vk_renderer *renderer = state;
    return renderer->capture.valid ? &renderer->capture.image : NULL;
}

/*
 * The end of the frame's commands: the image left ready for the present, with
 * the copy of a booked capture on the way. True when the copy was recorded.
 */
static bool renderer_record_end(rb_vk_renderer *renderer, VkCommandBuffer commands) {
    bool booked = renderer->capture.requested;
    renderer->capture.requested = false;
    if (booked) {
        if (!renderer->swapchain.capturable) {
            RB_LOG_ERROR("Capture: the window's images cannot be copied on this GPU");
        } else if (rb_vk_capture_record(&renderer->capture, &renderer->device, commands,
                                        renderer->swapchain.images[renderer->image_index],
                                        renderer->swapchain.format.format,
                                        renderer->swapchain.extent)) {
            return true;
        }
    }
    /* No destination: the present waits on the semaphore, which orders it after this. */
    rb_vk_image_transition(&renderer->device, commands,
                           renderer->swapchain.images[renderer->image_index],
                           &(rb_vk_image_transition_desc){
                               .old_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                               .new_layout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                               .src_stage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                               .src_access = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                           });
    return false;
}

/*
 * After the frame's submit: waits for the GPU to finish it (a stall, the price
 * of a capture), then reads the copy back.
 */
static void renderer_finish_capture(rb_vk_renderer *renderer, const rb_vk_frame *frame) {
    const rb_vk_device_functions *vk = &renderer->device.vk;
    VkResult                      result =
        vk->vkWaitForFences(renderer->device.handle, 1, &frame->done, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkWaitForFences", result);
        /* The device is lost or out of memory: the copy will never be read. */
        rb_vk_capture_cancel(&renderer->capture, &renderer->device);
        return;
    }
    if (rb_vk_capture_finish(&renderer->capture, &renderer->device)) {
        RB_LOG_DEBUG("Frame captured: %ux%u", renderer->capture.image.width,
                     renderer->capture.image.height);
    }
}

static void renderer_end_frame(void *state) {
    rb_vk_renderer               *renderer = state;
    const rb_vk_device_functions *vk = &renderer->device.vk;
    rb_vk_frame                  *frame = &renderer->frames[renderer->frame_index];
    VkSemaphore                   rendered = renderer->swapchain.rendered[renderer->image_index];
    renderer->frame_index = (renderer->frame_index + 1) % RB_VK_FRAMES_IN_FLIGHT;

    vk->vkCmdEndRendering(frame->commands);
    bool     capturing = renderer_record_end(renderer, frame->commands);
    VkResult result = vk->vkEndCommandBuffer(frame->commands);
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkEndCommandBuffer", result);
        if (capturing) {
            rb_vk_capture_cancel(&renderer->capture, &renderer->device);
        }
        return;
    }

    VkSemaphoreSubmitInfo wait = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = frame->image_acquired,
        /* Only color output waits for the image: earlier stages may start at once. */
        .stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
    };
    VkSemaphoreSubmitInfo signal = {
        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO,
        .semaphore = rendered,
        /* Everything, the final layout transition included, before the present. */
        .stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
    };
    VkCommandBufferSubmitInfo commands = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
        .commandBuffer = frame->commands,
    };
    VkSubmitInfo2 submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
        .waitSemaphoreInfoCount = 1,
        .pWaitSemaphoreInfos = &wait,
        .commandBufferInfoCount = 1,
        .pCommandBufferInfos = &commands,
        .signalSemaphoreInfoCount = 1,
        .pSignalSemaphoreInfos = &signal,
    };
    result = vk->vkQueueSubmit2(renderer->device.queue, 1, &submit, frame->done);
    if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkQueueSubmit2", result);
        if (capturing) {
            rb_vk_capture_cancel(&renderer->capture, &renderer->device);
        }
        return;
    }

    VkPresentInfoKHR present = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &rendered,
        .swapchainCount = 1,
        .pSwapchains = &renderer->swapchain.handle,
        .pImageIndices = &renderer->image_index,
    };
    result = vk->vkQueuePresentKHR(renderer->device.queue, &present);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        renderer->swapchain_stale = true;
    } else if (result != VK_SUCCESS) {
        renderer_fail(renderer, "vkQueuePresentKHR", result);
    }
    /*
     * After the present, not before: the frame reaches the screen as usual, and
     * the copy, already submitted, does not depend on what the present did.
     */
    if (capturing) {
        renderer_finish_capture(renderer, frame);
    }
}

/* ============================================================================
 * The table
 * ========================================================================== */

const rb_renderer_backend RB_RENDERER_BACKEND_VULKAN = {
    .name = "vulkan",
    .state_size = sizeof(rb_vk_renderer),
    .startup = renderer_startup,
    .shutdown = renderer_shutdown,
    .begin_frame = renderer_begin_frame,
    .end_frame = renderer_end_frame,
    .set_space = renderer_set_space,
    .draw_quad = renderer_draw_quad,
    .draw_circle = renderer_draw_circle,
    .create_texture = renderer_create_texture,
    .destroy_texture = renderer_destroy_texture,
    .set_vsync = renderer_set_vsync,
    .capture_frame = renderer_capture_frame,
    .get_captured_image = renderer_get_captured_image,
    .get_info = renderer_get_info,
    .get_validation_stats = renderer_get_validation_stats,
};
