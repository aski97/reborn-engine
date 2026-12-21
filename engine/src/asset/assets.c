/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The asset manager: a table of what is loaded, searched by path. The textures
 * and the sounds themselves are the renderer's and the audio's.
 */
#include "asset/assets_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/image/image.h>

#include <string.h>

typedef struct assets_entry {
    rb_string         path; /* a copy, the manager's */
    rb_asset_kind     kind;
    rb_texture        texture;
    rb_texture_filter filter;
    rb_sound          sound;
    u32               requests;
} assets_entry;

struct rb_assets {
    rb_allocator allocator;
    rb_renderer *renderer;
    rb_audio    *audio;
    assets_entry entries[RB_ASSETS_MAX_COUNT];
    u32          count;
};

/* ============================================================================
 * Startup and shutdown
 * ========================================================================== */

rb_assets *rb_assets_startup(rb_allocator allocator, rb_renderer *renderer, rb_audio *audio) {
    RB_ASSERT(renderer != NULL && audio != NULL);
    rb_assets *assets = RB_ALLOC_TYPE(allocator, rb_assets, RB_MEMORY_TAG_ASSET);
    if (assets == NULL) {
        return NULL;
    }
    assets->allocator = allocator;
    assets->renderer = renderer;
    assets->audio = audio;
    return assets;
}

static void assets_free_path(rb_assets *assets, rb_string path) {
    /* The cast drops the const of a view: the bytes are the manager's own. */
    rb_free(assets->allocator, (void *)path.data, path.length, 1, RB_MEMORY_TAG_ASSET);
}

void rb_assets_shutdown(rb_assets *assets) {
    if (assets == NULL) {
        return;
    }
    for (u32 i = 0; i < assets->count; ++i) {
        assets_free_path(assets, assets->entries[i].path);
    }
    RB_FREE_TYPE(assets->allocator, assets, rb_assets, RB_MEMORY_TAG_ASSET);
}

/* ============================================================================
 * The table
 * ========================================================================== */

/*
 * The entry with the path, the kind and the filter of `wanted`; NULL when it is
 * not in the table. One by one: a game asks while it loads, not at every frame.
 */
static assets_entry *assets_find(rb_assets *assets, const assets_entry *wanted) {
    for (u32 i = 0; i < assets->count; ++i) {
        assets_entry *entry = &assets->entries[i];
        if (entry->kind == wanted->kind && entry->filter == wanted->filter &&
            rb_string_equals(entry->path, wanted->path)) {
            return entry;
        }
    }
    return NULL;
}

/* A new entry with its own copy of the path; NULL (logged) when there is no room. */
static assets_entry *assets_add(rb_assets *assets, const assets_entry *wanted) {
    if (assets->count == RB_ASSETS_MAX_COUNT) {
        RB_LOG_ERROR("Asset \"" RB_STRING_FMT "\" refused, %u loaded already",
                     RB_STRING_ARG(wanted->path), assets->count);
        return NULL;
    }
    char *path = rb_alloc_uninit(assets->allocator, wanted->path.length, 1, RB_MEMORY_TAG_ASSET);
    if (path == NULL) {
        return NULL;
    }
    memcpy(path, wanted->path.data, wanted->path.length);
    assets_entry *entry = &assets->entries[assets->count++];
    *entry = *wanted;
    entry->path = (rb_string){path, wanted->path.length};
    return entry;
}

/* ============================================================================
 * Loading
 * ========================================================================== */

static rb_texture assets_read_texture(rb_assets *assets, rb_string path, rb_texture_filter filter) {
    rb_image_data file;
    if (!rb_image_load(path, &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &file)) {
        return (rb_texture){0};
    }
    rb_texture texture =
        rb_texture_create(assets->renderer, &(rb_texture_desc){.width = file.image.width,
                                                               .height = file.image.height,
                                                               .pixels = file.image.pixels,
                                                               .filter = filter});
    rb_image_data_free(&file);
    return texture;
}

/* False when nobody has loaded it, or someone destroyed it by hand. */
static bool assets_is_loaded(const rb_assets *assets, const assets_entry *entry) {
    return entry->kind == RB_ASSET_KIND_TEXTURE
               ? rb_texture_is_valid(assets->renderer, entry->texture)
               : rb_sound_is_valid(assets->audio, entry->sound);
}

/*
 * The entry of what was asked for, loaded now if it was not. NULL (logged) on
 * failure, the table as it was.
 */
static const assets_entry *assets_request(rb_assets *assets, const assets_entry *wanted) {
    RB_ASSERT(assets != NULL);
    RB_ASSERT(wanted->path.data != NULL);
    assets_entry *entry = assets_find(assets, wanted);
    bool          added = entry == NULL;
    if (added) {
        entry = assets_add(assets, wanted);
        if (entry == NULL) {
            return NULL;
        }
    }
    if (!assets_is_loaded(assets, entry)) {
        if (entry->kind == RB_ASSET_KIND_TEXTURE) {
            entry->texture = assets_read_texture(assets, entry->path, entry->filter);
        } else {
            entry->sound = rb_sound_load(assets->audio, entry->path,
                                         &(rb_sound_load_desc){.root = RB_FILE_ROOT_ASSETS});
        }
        if (!assets_is_loaded(assets, entry)) {
            if (added) {
                assets_free_path(assets, entry->path);
                --assets->count;
            }
            return NULL;
        }
        RB_LOG_DEBUG("Asset \"" RB_STRING_FMT "\" loaded", RB_STRING_ARG(entry->path));
    }
    ++entry->requests;
    return entry;
}

rb_texture rb_assets_load_texture(rb_assets *assets, rb_string path,
                                  const rb_asset_texture_desc *desc) {
    const assets_entry *entry = assets_request(
        assets, &(assets_entry){.path = path,
                                .kind = RB_ASSET_KIND_TEXTURE,
                                .filter = desc != NULL ? desc->filter : RB_TEXTURE_FILTER_NEAREST});
    return entry != NULL ? entry->texture : (rb_texture){0};
}

rb_sound rb_assets_load_sound(rb_assets *assets, rb_string path, const rb_asset_sound_desc *desc) {
    RB_UNUSED(desc);
    const assets_entry *entry =
        assets_request(assets, &(assets_entry){.path = path, .kind = RB_ASSET_KIND_SOUND});
    return entry != NULL ? entry->sound : (rb_sound){0};
}

/* ============================================================================
 * What is loaded
 * ========================================================================== */

rb_string rb_asset_kind_name(rb_asset_kind kind) {
    static const rb_string names[RB_ASSET_KIND_COUNT] = {
        [RB_ASSET_KIND_TEXTURE] = RB_STRING("texture"),
        [RB_ASSET_KIND_SOUND] = RB_STRING("sound"),
    };
    return (u32)kind < RB_ASSET_KIND_COUNT ? names[kind] : RB_STRING("unknown");
}

/* 0 for one destroyed by hand. */
static u64 assets_bytes(const rb_assets *assets, const assets_entry *entry) {
    if (entry->kind == RB_ASSET_KIND_TEXTURE) {
        rb_vec2 size = rb_texture_get_size(assets->renderer, entry->texture);
        return (u64)size.x * (u64)size.y * 4u;
    }
    rb_sound_info info;
    (void)rb_sound_get_info(assets->audio, entry->sound, &info); /* zeroed when it fails */
    return (u64)info.frames * info.channels * sizeof(f32);
}

u32 rb_assets_get_infos(const rb_assets *assets, rb_asset_info *out, u32 capacity) {
    RB_ASSERT(assets != NULL && (out != NULL || capacity == 0));
    u32 count = assets->count < capacity ? assets->count : capacity;
    for (u32 i = 0; i < count; ++i) {
        const assets_entry *entry = &assets->entries[i];
        out[i] = (rb_asset_info){.path = entry->path,
                                 .kind = entry->kind,
                                 .texture = entry->texture,
                                 .filter = entry->filter,
                                 .sound = entry->sound,
                                 .bytes = assets_bytes(assets, entry),
                                 .requests = entry->requests};
    }
    return count;
}
