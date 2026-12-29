/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The renderer over any backend: the rules of the public functions, the spaces,
 * the shapes and their batches.
 */
#include "renderer/renderer_state.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <math.h>
#include <stddef.h>

#include "renderer/renderer_internal.h"

/* The first is the default. */
static const rb_renderer_backend *const RENDERER_BACKENDS[] = {
    &RB_RENDERER_BACKEND_VULKAN,
    &RB_RENDERER_BACKEND_NULL,
};

/* Past the slots the handles name: a single white pixel, the texture of a plain quad. */
#define RENDERER_WHITE_SLOT RB_RENDERER_MAX_TEXTURES

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

/* NULL (logged) when no backend has that name. */
static const rb_renderer_backend *renderer_find_backend(rb_string name) {
    if (name.data == NULL) {
        return RENDERER_BACKENDS[0];
    }
    for (usize i = 0; i < RB_ARRAY_COUNT(RENDERER_BACKENDS); ++i) {
        if (rb_string_equals(RENDERER_BACKENDS[i]->name, name)) {
            return RENDERER_BACKENDS[i];
        }
    }
    RB_LOG_ERROR("Renderer: no backend \"" RB_STRING_FMT "\"", RB_STRING_ARG(name));
    return NULL;
}

bool rb_renderer_config_validate(const rb_renderer_config *config) {
    RB_ASSERT(config != NULL);
    bool ok = renderer_find_backend(config->backend) != NULL;
    if ((u32)config->vsync >= RB_VSYNC_COUNT) {
        RB_LOG_ERROR("Renderer: vsync %d is not an rb_vsync", (int)config->vsync);
        ok = false;
    }
    return ok;
}

static void renderer_free(rb_renderer *renderer) {
    rb_allocator allocator = renderer->allocator;
    if (renderer->backend_state != NULL) {
        rb_free(allocator, renderer->backend_state, renderer->backend->state_size,
                _Alignof(max_align_t), RB_MEMORY_TAG_RENDERER);
    }
    RB_FREE_TYPE(allocator, renderer, rb_renderer, RB_MEMORY_TAG_RENDERER);
}

/* The size is already known to be allowed. False (logged) when the backend cannot. */
static bool renderer_fill_slot(rb_renderer *renderer, u32 slot, const rb_texture_desc *desc) {
    if (!renderer->backend->create_texture(renderer->backend_state, slot, desc)) {
        return false;
    }
    renderer->texture_sizes[slot] = (rb_renderer_texture_size){desc->width, desc->height};
    return true;
}

static bool renderer_start_backend(rb_renderer *renderer, const rb_renderer_config *config) {
    rb_window_size           size = rb_window_get_size(renderer->platform, renderer->window);
    rb_renderer_backend_desc desc = {
        .allocator = renderer->allocator,
        .window_width = size.pixel_width,
        .window_height = size.pixel_height,
        .validation = config->validation,
        .vsync = config->vsync,
    };
    if (!rb_window_get_native(renderer->platform, renderer->window, &desc.window)) {
        return false;
    }
    const rb_renderer_backend *backend = renderer->backend;
    if (!backend->startup(renderer->backend_state, &desc, &renderer->max_texture_size)) {
        return false;
    }
    static const u8 white[4] = {255, 255, 255, 255};
    if (!renderer_fill_slot(renderer, RENDERER_WHITE_SLOT,
                            &(rb_texture_desc){.width = 1, .height = 1, .pixels = white})) {
        backend->shutdown(renderer->backend_state);
        return false;
    }
    return true;
}

rb_renderer *rb_renderer_startup_on(const rb_renderer_backend *backend, rb_allocator allocator,
                                    const rb_renderer_config *config, const rb_platform *platform,
                                    rb_window window) {
    RB_ASSERT(backend != NULL);
    RB_ASSERT(allocator.vtable != NULL);
    RB_ASSERT(config != NULL);
    RB_ASSERT((u32)config->vsync < RB_VSYNC_COUNT);
    RB_ASSERT(platform != NULL);
    rb_renderer *renderer = RB_ALLOC_TYPE(allocator, rb_renderer, RB_MEMORY_TAG_RENDERER);
    if (renderer == NULL) {
        return NULL;
    }
    renderer->allocator = allocator;
    renderer->backend = backend;
    renderer->platform = platform;
    renderer->window = window;
    renderer->vsync = config->vsync;
    /* Dark gray, not black: a window showing the clear differs from one that shows nothing. */
    renderer->clear_color = rb_color_srgb(0.1f, 0.1f, 0.1f, 1.0f);
    /* Cannot fail: the capacity is a valid constant. */
    (void)rb_handle_pool_init(&renderer->textures, renderer->texture_generations,
                              renderer->texture_free_slots, RB_RENDERER_MAX_TEXTURES);
    renderer->backend_state =
        rb_alloc(allocator, backend->state_size, _Alignof(max_align_t), RB_MEMORY_TAG_RENDERER);
    if (renderer->backend_state == NULL || !renderer_start_backend(renderer, config)) {
        renderer_free(renderer);
        return NULL;
    }
    return renderer;
}

rb_renderer *rb_renderer_startup(rb_allocator allocator, const rb_renderer_config *config,
                                 const rb_platform *platform, rb_window window) {
    RB_ASSERT(config != NULL);
    const rb_renderer_backend *backend = renderer_find_backend(config->backend);
    if (backend == NULL) {
        return NULL;
    }
    return rb_renderer_startup_on(backend, allocator, config, platform, window);
}

void rb_renderer_shutdown(rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    u32 alive = rb_handle_pool_get_count(&renderer->textures);
    if (alive > 0) {
        /* Not a leak: the game may leave its textures to the renderer's shutdown. */
        RB_LOG_DEBUG("Freeing %u textures still alive", alive);
    }
    renderer->backend->shutdown(renderer->backend_state);
    RB_LOG_DEBUG("Renderer shut down");
    renderer_free(renderer);
}

/* ============================================================================
 * State
 * ========================================================================== */

rb_renderer_validation_stats rb_renderer_get_validation_stats(const rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    return renderer->backend->get_validation_stats(renderer->backend_state);
}

rb_renderer_info rb_renderer_get_info(const rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    rb_renderer_info info = renderer->backend->get_info(renderer->backend_state);
    info.backend = renderer->backend->name;
    info.vsync = renderer->vsync;
    info.texture_count = rb_handle_pool_get_count(&renderer->textures);
    return info;
}

void rb_renderer_set_vsync(rb_renderer *renderer, rb_vsync vsync) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT((u32)vsync < RB_VSYNC_COUNT);
    if (vsync == renderer->vsync) {
        return;
    }
    RB_LOG_INFO("Vsync " RB_STRING_FMT " asked for: from the next frame",
                RB_STRING_ARG(rb_vsync_name(vsync)));
    renderer->vsync = vsync;
    renderer->backend->set_vsync(renderer->backend_state, vsync);
}

void rb_renderer_set_clear_color(rb_renderer *renderer, rb_color color) {
    RB_ASSERT(renderer != NULL);
    renderer->clear_color = color;
}

rb_renderer_frame_counts rb_renderer_get_frame_counts(const rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    return renderer->counts;
}

/* ============================================================================
 * Batches
 * ========================================================================== */

/* Hands the open batch to the backend: before anything its shapes must not see. */
static void renderer_flush(rb_renderer *renderer) {
    if (renderer->batch_count == 0) {
        return;
    }
    renderer->backend->draw_batch(renderer->backend_state,
                                  &(rb_renderer_batch){.shape = renderer->batch_shape,
                                                       .count = renderer->batch_count,
                                                       .texture = renderer->batch_texture,
                                                       .records = &renderer->batch_records});
    ++renderer->counts.batches;
    renderer->batch_count = 0;
}

/*
 * The index of a new shape among the batch's records, for the caller to fill.
 * The shapes are never put in another order, since each covers those before it:
 * one that differs from the last ends the batch, even if an earlier one was alike.
 */
static u32 renderer_add_shape(rb_renderer *renderer, rb_renderer_shape shape, u32 texture) {
    if (shape != renderer->batch_shape || texture != renderer->batch_texture ||
        renderer->batch_count == RB_RENDERER_MAX_BATCH_SHAPES) {
        renderer_flush(renderer);
    }
    renderer->batch_shape = shape;
    renderer->batch_texture = texture;
    ++renderer->counts.draws;
    return renderer->batch_count++;
}

/* ============================================================================
 * Spaces
 * ========================================================================== */

/*
 * One axis of a camera's field cut to the clip, which is inside the image: a
 * scissor may not begin before it. An axis wholly outside is left with no pixels.
 */
static void renderer_clip_axis(i32 *start, u32 *size, i32 clip_start, u32 clip_size) {
    i64 clip_end = (i64)clip_start + (i64)clip_size;
    i64 from = *start > clip_start ? *start : clip_start;
    i64 to = (i64)*start + (i64)*size;
    to = to < clip_end ? to : clip_end;
    *start = (i32)(from < clip_end ? from : clip_end);
    *size = to > from ? (u32)(to - from) : 0;
}

/* Tells the backend the space and the clip the next draws are in. */
static void renderer_use_space(rb_renderer *renderer) {
    /* What was drawn so far belongs to the space it was drawn in. */
    renderer_flush(renderer);
    rb_renderer_space        space = renderer->space;
    const rb_camera2d_field *clip = &renderer->clip;
    renderer_clip_axis(&space.clip.x, &space.clip.width, clip->x, clip->width);
    renderer_clip_axis(&space.clip.y, &space.clip.height, clip->y, clip->height);
    renderer->backend->set_space(renderer->backend_state, &space);
}

/* The camera's space; NULL: the whole image, in pixels. */
static void renderer_set_space(rb_renderer *renderer, const rb_camera2d *camera) {
    u32               width = renderer->frame_width;
    u32               height = renderer->frame_height;
    rb_camera2d_field field = {0, 0, width, height};
    rb_mat4           view = rb_mat4_ortho(0.0f, (f32)width, 0.0f, (f32)height);
    renderer->pixel_size = 1.0f;
    if (camera != NULL) {
        field = rb_camera2d_field_rect(camera, width, height);
        view = rb_camera2d_projection(camera, width, height);
        /* 0 for a field with no pixels: the empty clip draws nothing anyway. */
        renderer->pixel_size = rb_camera2d_pixel_size(camera, width, height);
    }
    /* A 2D space only stretches and moves: of the matrix, the scale and the offset say it all. */
    renderer->space = (rb_renderer_space){
        .scale = {view.m[0], view.m[5]}, .offset = {view.m[12], view.m[13]}, .clip = field};
}

void rb_renderer_set_camera(rb_renderer *renderer, const rb_camera2d *camera) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(renderer->draws_allowed);
    renderer_set_space(renderer, camera);
    renderer_use_space(renderer);
}

/* Where `at` falls on an axis `limit` pixels long, at a whole pixel; 0 for what is not a number. */
static i32 renderer_pixel_edge(f32 at, f32 scale, f32 offset, u32 limit) {
    f32 pixel = (at * scale + offset + 1.0f) * 0.5f * (f32)limit;
    if (!(pixel > 0.0f)) {
        return 0;
    }
    return pixel < (f32)limit ? (i32)lroundf(pixel) : (i32)limit;
}

void rb_renderer_set_clip(rb_renderer *renderer, const rb_rect *rect) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(renderer->draws_allowed);
    u32               width = renderer->frame_width;
    u32               height = renderer->frame_height;
    rb_camera2d_field clip = {0, 0, width, height};
    if (rect != NULL) {
        const rb_vec2 scale = renderer->space.scale;
        const rb_vec2 offset = renderer->space.offset;
        /* Each edge rounded, not the size: two clips side by side leave no gap. */
        i32 left = renderer_pixel_edge(rect->x, scale.x, offset.x, width);
        i32 top = renderer_pixel_edge(rect->y, scale.y, offset.y, height);
        i32 right = renderer_pixel_edge(rect->x + rect->width, scale.x, offset.x, width);
        i32 bottom = renderer_pixel_edge(rect->y + rect->height, scale.y, offset.y, height);
        clip = (rb_camera2d_field){left, top, right > left ? (u32)(right - left) : 0,
                                   bottom > top ? (u32)(bottom - top) : 0};
    }
    const rb_camera2d_field *now = &renderer->clip;
    if (clip.x == now->x && clip.y == now->y && clip.width == now->width &&
        clip.height == now->height) {
        return; /* set for each of a panel's widgets, it does not end the batch at each */
    }
    renderer->clip = clip;
    renderer_use_space(renderer);
}

/* ============================================================================
 * Frames
 * ========================================================================== */

bool rb_renderer_begin_frame(rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(!renderer->in_frame);
    if (rb_window_is_minimized(renderer->platform, renderer->window)) {
        return false;
    }
    /* As of the last pump: a resize whose event was dropped from the queue is still seen. */
    rb_window_size         size = rb_window_get_size(renderer->platform, renderer->window);
    rb_renderer_frame_desc desc = {
        .window_width = size.pixel_width,
        .window_height = size.pixel_height,
        .clear_color = renderer->clear_color,
    };
    if (!renderer->backend->begin_frame(renderer->backend_state, &desc, &renderer->frame_width,
                                        &renderer->frame_height)) {
        return false;
    }
    renderer->in_frame = true;
    renderer->draws_allowed = true;
    renderer->counts = (rb_renderer_frame_counts){0};
    /* Window pixels and no clip until the game says so: what it forgets lasts one frame at most. */
    renderer_set_space(renderer, NULL);
    renderer->clip = (rb_camera2d_field){0, 0, renderer->frame_width, renderer->frame_height};
    renderer_use_space(renderer);
    return true;
}

void rb_renderer_set_draws_allowed(rb_renderer *renderer, bool allowed) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(renderer->in_frame);
    renderer->draws_allowed = allowed;
}

void rb_renderer_end_frame(rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(renderer->in_frame);
    renderer->in_frame = false;
    renderer->draws_allowed = false;
    renderer_flush(renderer);
    renderer->backend->end_frame(renderer->backend_state);
}

void rb_renderer_capture_frame(rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    /* The copy is made when the frame ends: there must be one. */
    RB_ASSERT(renderer->draws_allowed);
    renderer->backend->capture_frame(renderer->backend_state);
}

const rb_image *rb_renderer_get_captured_image(const rb_renderer *renderer) {
    RB_ASSERT(renderer != NULL);
    return renderer->backend->get_captured_image(renderer->backend_state);
}

/* ============================================================================
 * Draws
 * ========================================================================== */

static void renderer_add_quad(rb_renderer *renderer, u32 texture, const rb_renderer_quad *quad) {
    u32 index = renderer_add_shape(renderer, RB_RENDERER_SHAPE_QUAD, texture);
    renderer->batch_records.quads[index] = *quad;
}

/* The one path of every quad. */
void rb_renderer_draw_sprite(rb_renderer *renderer, const rb_sprite *sprite) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(sprite != NULL);
    RB_ASSERT(renderer->draws_allowed);
    /*
     * A zero or stale handle gets the white texture, which texture times color
     * leaves as it is: a plain quad, never a freed texture. A source lands
     * outside its single pixel, but past the edge that pixel repeats.
     */
    u32                      slot = rb_handle_pool_is_valid(&renderer->textures, sprite->texture.id)
                                        ? rb_handle_index(sprite->texture.id)
                                        : RENDERER_WHITE_SLOT;
    rb_renderer_texture_size texture = renderer->texture_sizes[slot];
    rb_rect                  source = rb_sprite_source(sprite, texture.width, texture.height);
    if (rb_sprite_is_sliced(sprite)) {
        rb_sprite_piece pieces[RB_SPRITE_MAX_PIECES];
        u32             count = rb_sprite_pieces_make(sprite, source, pieces);
        for (u32 i = 0; i < count; ++i) {
            renderer_add_quad(renderer, slot,
                              &(rb_renderer_quad){.corners = pieces[i].corners,
                                                  .source = pieces[i].source,
                                                  .color = sprite->color});
        }
        return;
    }
    rb_renderer_quad quad = {
        .corners = rb_sprite_quad_make(rb_sprite_rect(sprite), sprite->rotation),
        .source = source,
        .color = sprite->color,
    };
    /*
     * Only a quad with rounded corners or a border goes where its edges are
     * measured: text and plain sprites, most of a frame, do not pay for it.
     */
    rb_sprite_edges edges;
    if (rb_sprite_edges_make(sprite, &edges)) {
        u32 index = renderer_add_shape(renderer, RB_RENDERER_SHAPE_EDGED_QUAD, slot);
        renderer->batch_records.edged_quads[index] = (rb_renderer_edged_quad){
            .quad = quad, .edges = edges, .pixel_size = renderer->pixel_size};
    } else {
        renderer_add_quad(renderer, slot, &quad);
    }
}

void rb_renderer_draw_quad(rb_renderer *renderer, f32 x, f32 y, f32 width, f32 height,
                           rb_color color) {
    rb_renderer_draw_sprite(renderer, &(rb_sprite){.rect = {x, y, width, height}, .color = color});
}

void rb_renderer_draw_circle(rb_renderer *renderer, const rb_circle *circle) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(circle != NULL);
    RB_ASSERT(renderer->draws_allowed);
    rb_circle_shape shape;
    if (rb_circle_shape_make(circle, renderer->pixel_size, &shape)) {
        u32 index = renderer_add_shape(renderer, RB_RENDERER_SHAPE_CIRCLE, 0);
        renderer->batch_records.circles[index] =
            (rb_renderer_circle){.shape = shape, .color = circle->color};
    }
}

/* ============================================================================
 * Textures
 * ========================================================================== */

rb_texture rb_texture_create(rb_renderer *renderer, const rb_texture_desc *desc) {
    RB_ASSERT(renderer != NULL);
    RB_ASSERT(desc != NULL && desc->pixels != NULL);
    RB_ASSERT(desc->filter == RB_TEXTURE_FILTER_NEAREST ||
              desc->filter == RB_TEXTURE_FILTER_LINEAR);
    u32 limit = renderer->max_texture_size;
    if (desc->width == 0 || desc->height == 0 || desc->width > limit || desc->height > limit) {
        RB_LOG_ERROR("Texture size %ux%u not allowed: 1 to %u pixels per side", desc->width,
                     desc->height, limit);
        return (rb_texture){0};
    }
    u32 id = rb_handle_pool_alloc(&renderer->textures);
    if (id == RB_HANDLE_INVALID) {
        RB_LOG_ERROR("No free texture slot: %u alive (RB_RENDERER_MAX_TEXTURES)",
                     rb_handle_pool_get_count(&renderer->textures));
        return (rb_texture){0};
    }
    if (!renderer_fill_slot(renderer, rb_handle_index(id), desc)) {
        rb_handle_pool_free(&renderer->textures, id);
        return (rb_texture){0};
    }
    RB_LOG_DEBUG("Texture 0x%08x created: %ux%u, %s", id, desc->width, desc->height,
                 desc->filter == RB_TEXTURE_FILTER_NEAREST ? "nearest" : "linear");
    return (rb_texture){id};
}

void rb_texture_destroy(rb_renderer *renderer, rb_texture texture) {
    RB_ASSERT(renderer != NULL);
    /*
     * The frame being drawn may already use this one, and no wait covers
     * unsubmitted work. One begun ahead of the updates has drawn nothing yet:
     * they may destroy.
     */
    RB_ASSERT(!renderer->draws_allowed);
    if (!rb_handle_pool_is_valid(&renderer->textures, texture.id)) {
        return;
    }
    renderer->backend->destroy_texture(renderer->backend_state, rb_handle_index(texture.id));
    rb_handle_pool_free(&renderer->textures, texture.id);
    RB_LOG_DEBUG("Texture 0x%08x destroyed", texture.id);
}

bool rb_texture_is_valid(const rb_renderer *renderer, rb_texture texture) {
    RB_ASSERT(renderer != NULL);
    return rb_handle_pool_is_valid(&renderer->textures, texture.id);
}

rb_vec2 rb_texture_get_size(const rb_renderer *renderer, rb_texture texture) {
    if (!rb_texture_is_valid(renderer, texture)) {
        return (rb_vec2){0};
    }
    rb_renderer_texture_size size = renderer->texture_sizes[rb_handle_index(texture.id)];
    return (rb_vec2){(f32)size.width, (f32)size.height};
}
