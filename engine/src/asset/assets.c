/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The asset manager: a table of what is loaded, searched by path. The textures
 * and the sounds themselves are the renderer's and the audio's; the fonts are its own.
 */
#include "asset/assets_internal.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/image/image.h>

#include <string.h>

#include "text/font_image.h"

typedef struct assets_entry {
    rb_string          path; /* a copy, the manager's */
    rb_asset_kind      kind;
    rb_texture         texture;
    rb_texture_filter  filter;
    rb_sound           sound;
    rb_asset_font_desc font_desc; /* its characters a copy too */
    rb_font           *font;
    u32                requests;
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

/* `*text` becomes a copy, the manager's; false (logged) when there is no memory. */
static bool assets_copy_text(rb_assets *assets, rb_string *text) {
    if (text->length == 0) {
        *text = RB_STRING(""); /* nothing to copy, nor to free */
        return true;
    }
    char *copy = rb_alloc_uninit(assets->allocator, text->length, 1, RB_MEMORY_TAG_ASSET);
    if (copy == NULL) {
        return false;
    }
    memcpy(copy, text->data, text->length);
    *text = (rb_string){copy, text->length};
    return true;
}

static void assets_free_texts(rb_assets *assets, const assets_entry *entry) {
    const rb_string texts[] = {entry->path, entry->font_desc.characters};
    for (u32 i = 0; i < RB_ARRAY_COUNT(texts); ++i) {
        if (texts[i].length != 0) {
            /* The cast drops the const of a view: the bytes are the manager's own. */
            rb_free(assets->allocator, (void *)texts[i].data, texts[i].length, 1,
                    RB_MEMORY_TAG_ASSET);
        }
    }
}

void rb_assets_shutdown(rb_assets *assets) {
    if (assets == NULL) {
        return;
    }
    for (u32 i = 0; i < assets->count; ++i) {
        rb_font_destroy(assets->entries[i].font);
        assets_free_texts(assets, &assets->entries[i]);
    }
    RB_FREE_TYPE(assets->allocator, assets, rb_assets, RB_MEMORY_TAG_ASSET);
}

/* ============================================================================
 * The table
 * ========================================================================== */

static bool assets_same_font_desc(const rb_asset_font_desc *a, const rb_asset_font_desc *b) {
    return a->baseline == b->baseline && a->space_width == b->space_width &&
           a->spacing == b->spacing && a->line_gap == b->line_gap &&
           rb_string_equals(a->characters, b->characters);
}

/*
 * The entry with the path, the kind and the description of `wanted`; NULL when it
 * is not in the table. One by one: a game asks while it loads, not at every frame.
 */
static assets_entry *assets_find(rb_assets *assets, const assets_entry *wanted) {
    for (u32 i = 0; i < assets->count; ++i) {
        assets_entry *entry = &assets->entries[i];
        if (entry->kind == wanted->kind && entry->filter == wanted->filter &&
            assets_same_font_desc(&entry->font_desc, &wanted->font_desc) &&
            rb_string_equals(entry->path, wanted->path)) {
            return entry;
        }
    }
    return NULL;
}

/* A new entry with its own copy of the texts; NULL (logged) when there is no room. */
static assets_entry *assets_add(rb_assets *assets, const assets_entry *wanted) {
    if (assets->count == RB_ASSETS_MAX_COUNT) {
        RB_LOG_ERROR("Asset \"" RB_STRING_FMT "\" refused, %u loaded already",
                     RB_STRING_ARG(wanted->path), assets->count);
        return NULL;
    }
    assets_entry added = *wanted;
    if (!assets_copy_text(assets, &added.path)) {
        return NULL;
    }
    if (!assets_copy_text(assets, &added.font_desc.characters)) {
        added.font_desc.characters = RB_STRING_NONE; /* still the caller's */
        assets_free_texts(assets, &added);
        return NULL;
    }
    assets_entry *entry = &assets->entries[assets->count++];
    *entry = added;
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

static rb_font *assets_read_font(rb_assets *assets, rb_string path,
                                 const rb_asset_font_desc *desc) {
    rb_image_data file;
    if (!rb_image_load(path, &(rb_image_load_desc){.root = RB_FILE_ROOT_ASSETS}, &file)) {
        return NULL;
    }
    rb_font *font =
        rb_font_create_from_image(assets->allocator, assets->renderer, &file.image,
                                  &(rb_font_image_desc){.characters = desc->characters,
                                                        .baseline = desc->baseline,
                                                        .space_width = desc->space_width,
                                                        .spacing = desc->spacing,
                                                        .line_gap = desc->line_gap},
                                  path);
    rb_image_data_free(&file);
    return font;
}

/* False when nobody has loaded it, or someone destroyed it by hand. */
static bool assets_is_loaded(const rb_assets *assets, const assets_entry *entry) {
    switch (entry->kind) {
    case RB_ASSET_TEXTURE:
        return rb_texture_is_valid(assets->renderer, entry->texture);
    case RB_ASSET_SOUND:
        return rb_sound_is_valid(assets->audio, entry->sound);
    case RB_ASSET_FONT:
        return entry->font != NULL;
    case RB_ASSET_COUNT:
        break;
    }
    return false;
}

static void assets_read(rb_assets *assets, assets_entry *entry) {
    switch (entry->kind) {
    case RB_ASSET_TEXTURE:
        entry->texture = assets_read_texture(assets, entry->path, entry->filter);
        break;
    case RB_ASSET_SOUND:
        entry->sound = rb_sound_load(assets->audio, entry->path,
                                     &(rb_sound_load_desc){.root = RB_FILE_ROOT_ASSETS});
        break;
    case RB_ASSET_FONT:
        entry->font = assets_read_font(assets, entry->path, &entry->font_desc);
        break;
    case RB_ASSET_COUNT:
        break;
    }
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
        assets_read(assets, entry);
        if (!assets_is_loaded(assets, entry)) {
            if (added) {
                assets_free_texts(assets, entry);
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
                                .kind = RB_ASSET_TEXTURE,
                                .filter = desc != NULL ? desc->filter : RB_TEXTURE_FILTER_NEAREST});
    return entry != NULL ? entry->texture : (rb_texture){0};
}

rb_sound rb_assets_load_sound(rb_assets *assets, rb_string path, const rb_asset_sound_desc *desc) {
    RB_UNUSED(desc);
    const assets_entry *entry =
        assets_request(assets, &(assets_entry){.path = path, .kind = RB_ASSET_SOUND});
    return entry != NULL ? entry->sound : (rb_sound){0};
}

const rb_font *rb_assets_load_font(rb_assets *assets, rb_string path,
                                   const rb_asset_font_desc *desc) {
    const assets_entry *entry = assets_request(
        assets, &(assets_entry){.path = path,
                                .kind = RB_ASSET_FONT,
                                .font_desc = desc != NULL ? *desc : (rb_asset_font_desc){0}});
    return entry != NULL ? entry->font : NULL;
}

/* ============================================================================
 * What is loaded
 * ========================================================================== */

rb_string rb_asset_kind_name(rb_asset_kind kind) {
    static const rb_string names[RB_ASSET_COUNT] = {
        [RB_ASSET_TEXTURE] = RB_STRING("texture"),
        [RB_ASSET_SOUND] = RB_STRING("sound"),
        [RB_ASSET_FONT] = RB_STRING("font"),
    };
    return (u32)kind < RB_ASSET_COUNT ? names[kind] : RB_STRING("unknown");
}

/* 0 for one destroyed by hand. */
static u64 assets_bytes(const rb_assets *assets, const assets_entry *entry) {
    if (entry->kind != RB_ASSET_SOUND) {
        rb_texture texture =
            entry->kind == RB_ASSET_FONT ? rb_font_get_atlas(entry->font) : entry->texture;
        rb_vec2 size = rb_texture_get_size(assets->renderer, texture);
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
                                 .font = entry->font,
                                 .bytes = assets_bytes(assets, entry),
                                 .requests = entry->requests};
    }
    return count;
}
