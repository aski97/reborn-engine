/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Tiled's JSON (.tmj) read into a map. The document is walked twice: once to
 * check it and count what it holds, then, with one block of the right size, to
 * copy it there. The first walk finds every reason to refuse but those only
 * the whole map tells, checked at the end, so the second cannot fail.
 *
 * What changes the game and is not read refuses the map, with the reason; what
 * only the editor uses (terrains, its settings, colors of its own) is skipped.
 */
#include "tilemap_internal.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <reborn/core/file.h>

typedef struct tiled_counts {
    u32   tilesets;
    u32   layers;
    u32   objects;
    u32   animations;
    u32   frames;
    usize cells;
    usize text; /* bytes of the names and paths */
} tiled_counts;

typedef struct tiled_reader {
    char        *error;
    rb_string    path; /* the map's: its images start from its folder */
    tiled_counts counts;
    rb_tilemap  *map; /* filled on the second walk; NULL while counting */
    /* The block's room for the animations and their frames, taken in turn on the second walk. */
    rb_tilemap_animation *animations;
    rb_tilemap_frame     *frames;
    u32                  *cells; /* the block's room for every layer's cells, on the second walk */
    char                 *text;  /* the block's room for the names and paths, taken in turn */
    u32                   width; /* the map's, in cells: each layer's must be the same */
    u32                   height;
} tiled_reader;

/* At most `max` bytes of a text, none of its characters cut: the log must stay valid UTF-8. */
static rb_string tiled_prefix(rb_string text, usize max) {
    if (text.length <= max) {
        return text;
    }
    /* The first byte left out: one that continues a character (10xxxxxx) belongs to the cut. */
    while (max > 0 && ((u8)text.data[max] & 0xC0u) == 0x80u) {
        --max;
    }
    return rb_string_slice(text, 0, max);
}

/* The same, for a RB_STRING_FMT. */
#define TILED_ARG(text, max) RB_STRING_ARG(tiled_prefix((text), (max)))

static bool tiled_fail(tiled_reader *r, const char *fmt, ...) RB_PRINTF_FORMAT(2, 3);
static bool tiled_fail(tiled_reader *r, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(r->error, RB_TILEMAP_ERROR_MAX, fmt, args);
    va_end(args);
    return false;
}

/* ============================================================================
 * Values
 * ========================================================================== */

static rb_string tiled_string(const rb_json_value *object, rb_string key) {
    return rb_json_get_string(rb_json_find(object, key), RB_STRING(""));
}

static bool tiled_has(const rb_json_value *object, rb_string key) {
    return rb_json_find(object, key) != NULL;
}

/* A whole number of at least `min`, which must be there. */
static bool tiled_u32(tiled_reader *r, const rb_json_value *object, const char *what, rb_string key,
                      u32 min, u32 *out) {
    const rb_json_value *value = rb_json_find(object, key);
    if (value == NULL) {
        return tiled_fail(r, "%s: no \"" RB_STRING_FMT "\"", what, RB_STRING_ARG(key));
    }
    /* Two fallbacks: they differ only when the value is not a whole number that fits. */
    u32 number = rb_json_get_u32(value, 0);
    if (number != rb_json_get_u32(value, 1) || number < min) {
        return tiled_fail(r, "%s: \"" RB_STRING_FMT "\" is not a whole number of %u or more", what,
                          RB_STRING_ARG(key), min);
    }
    *out = number;
    return true;
}

/* A number that may be missing; `fallback` then. */
static bool tiled_f32(tiled_reader *r, const rb_json_value *object, const char *what, rb_string key,
                      f32 fallback, f32 *out) {
    const rb_json_value *value = rb_json_find(object, key);
    if (value == NULL) {
        *out = fallback;
        return true;
    }
    f32 number = rb_json_get_f32(value, NAN);
    if (!isfinite(number)) {
        return tiled_fail(r, "%s: \"" RB_STRING_FMT "\" is not a number", what, RB_STRING_ARG(key));
    }
    *out = number;
    return true;
}

/* What the map does not read yet, refused when it holds anything. */
static bool tiled_refuse_properties(tiled_reader *r, const rb_json_value *object,
                                    const char *what) {
    if (rb_json_get_count(rb_json_find(object, RB_STRING("properties"))) > 0) {
        return tiled_fail(r, "%s: properties are not read yet", what);
    }
    return true;
}

/* The class of a map, a layer or a tileset; an object's is read. */
static bool tiled_refuse_class(tiled_reader *r, const rb_json_value *object, const char *what) {
    if (tiled_string(object, RB_STRING("class")).length > 0) {
        return tiled_fail(r, "%s: a class is not read yet", what);
    }
    return true;
}

/* A copy in the map's block on the second walk; counted on the first. */
static rb_string tiled_copy(tiled_reader *r, rb_string text) {
    if (r->map == NULL) {
        r->counts.text += text.length;
        return RB_STRING_NONE;
    }
    if (text.length == 0) {
        return RB_STRING("");
    }
    char *copy = r->text;
    memcpy(copy, text.data, text.length);
    r->text += text.length;
    return (rb_string){copy, text.length};
}

/* ============================================================================
 * Paths
 * ========================================================================== */

static bool tiled_is_separator(char c) {
    return c == '/' || c == '\\';
}

/* One segment more on `out`, or one less for "..": false when it would climb above the assets. */
static bool tiled_path_step(rb_string segment, char *out, usize capacity, usize *length) {
    if (segment.length == 0 || rb_string_equals(segment, RB_STRING("."))) {
        return true;
    }
    if (rb_string_equals(segment, RB_STRING(".."))) {
        if (*length == 0) {
            return false;
        }
        while (*length > 0 && out[*length - 1] != '/') {
            --*length;
        }
        /* The separator before the segment goes with it. */
        if (*length > 0) {
            --*length;
        }
        return true;
    }
    usize needed = *length + (*length > 0 ? 1 : 0) + segment.length;
    if (needed > capacity) {
        return false;
    }
    if (*length > 0) {
        out[(*length)++] = '/';
    }
    memcpy(out + *length, segment.data, segment.length);
    *length += segment.length;
    return true;
}

/* Every segment of `text`, its last one too when `last` is true (a file's name is not a folder). */
static bool tiled_path_walk(rb_string text, bool last, char *out, usize capacity, usize *length) {
    usize start = 0;
    for (usize i = 0; i <= text.length; ++i) {
        bool end = i == text.length;
        if (!end && !tiled_is_separator(text.data[i])) {
            continue;
        }
        if (end && !last) {
            break;
        }
        if (!tiled_path_step(rb_string_slice(text, start, i - start), out, capacity, length)) {
            return false;
        }
        start = i + 1;
    }
    return true;
}

rb_string rb_tiled_resolve_path(rb_string path, rb_string relative, char *out, usize capacity) {
    /* Absolute: from the root of a disk, a drive ("C:") or a place on the network ("http:"). */
    if (relative.length == 0 || tiled_is_separator(relative.data[0]) ||
        memchr(relative.data, ':', relative.length) != NULL) {
        return RB_STRING_NONE;
    }
    usize length = 0;
    if (!tiled_path_walk(path, false, out, capacity, &length) ||
        !tiled_path_walk(relative, true, out, capacity, &length) || length == 0) {
        return RB_STRING_NONE;
    }
    return (rb_string){out, length};
}

/* ============================================================================
 * Tilesets
 * ========================================================================== */

/* Whether a tile holds something of its own that a game would use, and is not read. */
static bool tiled_tile_has_data(const rb_json_value *tile) {
    /* What is read, then how the editor picks among tiles, and what it paints them for. */
    static const rb_string KNOWN[] = {RB_STRING("id"), RB_STRING("animation"),
                                      RB_STRING("probability"), RB_STRING("terrain")};
    for (const rb_json_value *v = rb_json_first(tile); v != NULL; v = rb_json_next(v)) {
        bool known = false;
        for (u32 i = 0; i < RB_ARRAY_COUNT(KNOWN); ++i) {
            known = known || rb_string_equals(rb_json_get_key(v), KNOWN[i]);
        }
        if (!known) {
            return true;
        }
    }
    return false;
}

/* A tile's animation, if it has one: its frames, then its place among the tileset's. */
static bool tiled_animation(tiled_reader *r, const rb_json_value *tile, const char *what,
                            rb_tilemap_tileset *tileset) {
    const rb_json_value *frames = rb_json_find(tile, RB_STRING("animation"));
    if (frames != NULL && rb_json_get_type(frames) != RB_JSON_ARRAY) {
        return tiled_fail(r, "%s: a tile's \"animation\" is not an array", what);
    }
    if (rb_json_get_count(frames) == 0) {
        return true;
    }
    rb_tilemap_animation animation = {.frames = r->frames};
    if (!tiled_u32(r, tile, what, RB_STRING("id"), 0, &animation.tile)) {
        return false;
    }
    u64 end = 0;
    for (const rb_json_value *f = rb_json_first(frames); f != NULL; f = rb_json_next(f)) {
        rb_tilemap_frame frame = {0};
        u32              duration = 0;
        if (!tiled_u32(r, f, what, RB_STRING("tileid"), 0, &frame.tile) ||
            !tiled_u32(r, f, what, RB_STRING("duration"), 1, &duration)) {
            return false;
        }
        if (frame.tile >= tileset->tile_count) {
            return tiled_fail(r, "%s: tile %u is animated with tile %u, which is not there", what,
                              animation.tile, frame.tile);
        }
        end += duration;
        frame.end = end;
        ++animation.frame_count;
        if (r->map != NULL) {
            *r->frames++ = frame;
        }
    }
    if (r->map == NULL) {
        ++r->counts.animations;
        r->counts.frames += animation.frame_count;
        return true;
    }
    /* Kept by tile, to be found fast: Tiled writes them so, another program may not. */
    u32 at = tileset->animation_count++;
    for (; at > 0 && tileset->animations[at - 1].tile > animation.tile; --at) {
        tileset->animations[at] = tileset->animations[at - 1];
    }
    tileset->animations[at] = animation;
    ++r->animations;
    return true;
}

static bool tiled_tileset(tiled_reader *r, const rb_json_value *json, u32 index) {
    char what[64];
    snprintf(what, sizeof(what), "tileset %u", index);
    if (tiled_has(json, RB_STRING("source"))) {
        return tiled_fail(
            r, "%s: tilesets in files of their own (\"" RB_STRING_FMT "\") are not read yet", what,
            TILED_ARG(tiled_string(json, RB_STRING("source")), 80));
    }
    rb_string name = tiled_string(json, RB_STRING("name"));
    snprintf(what, sizeof(what), "tileset \"" RB_STRING_FMT "\"", TILED_ARG(name, 40));
    if (!tiled_has(json, RB_STRING("image"))) {
        return tiled_fail(r, "%s: tilesets of separate images are not read yet", what);
    }
    for (const rb_json_value *tile = rb_json_first(rb_json_find(json, RB_STRING("tiles")));
         tile != NULL; tile = rb_json_next(tile)) {
        if (tiled_tile_has_data(tile)) {
            return tiled_fail(r, "%s: a tile's own data (class, collision) is not read yet", what);
        }
    }
    if (tiled_has(json, RB_STRING("transparentcolor"))) {
        return tiled_fail(r, "%s: a transparent color is not read yet", what);
    }
    rb_string render_size = tiled_string(json, RB_STRING("tilerendersize"));
    if (render_size.length > 0 && !rb_string_equals(render_size, RB_STRING("tile"))) {
        return tiled_fail(r, "%s: tiles drawn at the grid's size are not read yet", what);
    }
    if (!tiled_refuse_class(r, json, what) || !tiled_refuse_properties(r, json, what)) {
        return false;
    }

    rb_tilemap_tileset tileset = {0};
    u32                width = 0;
    u32                height = 0;
    u32                margin = 0;
    u32                spacing = 0;
    if (!tiled_u32(r, json, what, RB_STRING("firstgid"), 1, &tileset.first_tile) ||
        !tiled_u32(r, json, what, RB_STRING("tilecount"), 1, &tileset.tile_count) ||
        !tiled_u32(r, json, what, RB_STRING("columns"), 1, &tileset.columns) ||
        !tiled_u32(r, json, what, RB_STRING("tilewidth"), 1, &width) ||
        !tiled_u32(r, json, what, RB_STRING("tileheight"), 1, &height)) {
        return false;
    }
    if ((tiled_has(json, RB_STRING("margin")) &&
         !tiled_u32(r, json, what, RB_STRING("margin"), 0, &margin)) ||
        (tiled_has(json, RB_STRING("spacing")) &&
         !tiled_u32(r, json, what, RB_STRING("spacing"), 0, &spacing))) {
        return false;
    }
    if (tileset.first_tile > RB_TILEMAP_TILE_MASK ||
        tileset.tile_count > RB_TILEMAP_TILE_MASK - tileset.first_tile + 1) {
        return tiled_fail(r, "%s: its tiles go past the numbers a cell can hold", what);
    }
    tileset.animations = r->animations;
    for (const rb_json_value *tile = rb_json_first(rb_json_find(json, RB_STRING("tiles")));
         tile != NULL; tile = rb_json_next(tile)) {
        if (!tiled_animation(r, tile, what, &tileset)) {
            return false;
        }
    }
    const rb_json_value *offset = rb_json_find(json, RB_STRING("tileoffset"));
    if (!tiled_f32(r, offset, what, RB_STRING("x"), 0.0f, &tileset.offset.x) ||
        !tiled_f32(r, offset, what, RB_STRING("y"), 0.0f, &tileset.offset.y)) {
        return false;
    }
    tileset.tile_size = (rb_vec2){(f32)width, (f32)height};
    tileset.margin = (f32)margin;
    tileset.spacing = (f32)spacing;

    char      full[RB_FILE_PATH_MAX];
    rb_string image = tiled_string(json, RB_STRING("image"));
    rb_string resolved = rb_tiled_resolve_path(r->path, image, full, sizeof(full));
    if (resolved.length == 0) {
        return tiled_fail(
            r, "%s: the image \"" RB_STRING_FMT "\" is not a path inside the assets' folder", what,
            TILED_ARG(image, 80));
    }
    tileset.image = tiled_copy(r, resolved);

    if (r->map == NULL) {
        ++r->counts.tilesets;
        return true;
    }
    rb_tilemap *map = r->map;
    map->tilesets[map->tileset_count++] = tileset;
    return true;
}

/* ============================================================================
 * Layers
 * ========================================================================== */

static bool tiled_cells(tiled_reader *r, const rb_json_value *json, const char *what,
                        rb_tilemap_layer *layer) {
    rb_string encoding = tiled_string(json, RB_STRING("encoding"));
    if (encoding.length > 0 && !rb_string_equals(encoding, RB_STRING("csv"))) {
        return tiled_fail(r, "%s: cells written as " RB_STRING_FMT " are not read yet", what,
                          TILED_ARG(encoding, 40));
    }
    if (tiled_has(json, RB_STRING("chunks"))) {
        return tiled_fail(r, "%s: infinite maps are not read yet", what);
    }
    u32 width = 0;
    u32 height = 0;
    if (!tiled_u32(r, json, what, RB_STRING("width"), 1, &width) ||
        !tiled_u32(r, json, what, RB_STRING("height"), 1, &height)) {
        return false;
    }
    if (width != r->width || height != r->height) {
        return tiled_fail(r, "%s: %u x %u cells, the map %u x %u", what, width, height, r->width,
                          r->height);
    }
    const rb_json_value *data = rb_json_find(json, RB_STRING("data"));
    usize                count = (usize)width * height;
    if (rb_json_get_type(data) != RB_JSON_ARRAY || rb_json_get_count(data) != count) {
        return tiled_fail(r, "%s: \"data\" is not an array of %u x %u cells", what, width, height);
    }
    u32 *cells = NULL;
    if (r->map == NULL) {
        r->counts.cells += count;
    } else {
        cells = r->cells + r->counts.cells;
        r->counts.cells += count;
        layer->cells = cells;
    }
    usize index = 0;
    for (const rb_json_value *cell = rb_json_first(data); cell != NULL;
         cell = rb_json_next(cell), ++index) {
        u32 number = rb_json_get_u32(cell, 0);
        if (number != rb_json_get_u32(cell, 1)) {
            return tiled_fail(r, "%s: cell %zu is not a whole number", what, index);
        }
        if (cells != NULL) {
            cells[index] = number;
        }
    }
    return true;
}

static bool tiled_object(tiled_reader *r, const rb_json_value *json, u32 layer) {
    char what[96];
    u32  id = 0;
    snprintf(what, sizeof(what), "an object of layer %u", layer);
    if (!tiled_u32(r, json, what, RB_STRING("id"), 0, &id)) {
        return false;
    }
    snprintf(what, sizeof(what), "object %u", id);
    if (tiled_has(json, RB_STRING("template"))) {
        return tiled_fail(r, "%s: templates are not read yet", what);
    }
    static const char *const SHAPES[] = {"gid",     "ellipse",  "capsule",
                                         "polygon", "polyline", "text"};
    static const char *const NAMES[] = {"tile",    "ellipse",  "capsule",
                                        "polygon", "polyline", "text"};
    for (u32 i = 0; i < RB_ARRAY_COUNT(SHAPES); ++i) {
        const rb_json_value *shape = rb_json_find(json, rb_string_from_cstr(SHAPES[i]));
        /* "ellipse": false is no ellipse: Tiled reads it so too, though it never writes it. */
        if (shape != NULL &&
            !(rb_json_get_type(shape) == RB_JSON_BOOL && !rb_json_get_bool(shape, false))) {
            return tiled_fail(r, "%s: objects of the shape \"%s\" are not read yet", what,
                              NAMES[i]);
        }
    }
    if (!tiled_refuse_properties(r, json, what)) {
        return false;
    }

    rb_tilemap_object object = {.id = id, .layer = layer};
    f32               degrees = 0.0f;
    f32               opacity = 1.0f;
    if (!tiled_f32(r, json, what, RB_STRING("x"), 0.0f, &object.rect.x) ||
        !tiled_f32(r, json, what, RB_STRING("y"), 0.0f, &object.rect.y) ||
        !tiled_f32(r, json, what, RB_STRING("width"), 0.0f, &object.rect.width) ||
        !tiled_f32(r, json, what, RB_STRING("height"), 0.0f, &object.rect.height) ||
        !tiled_f32(r, json, what, RB_STRING("rotation"), 0.0f, &degrees) ||
        !tiled_f32(r, json, what, RB_STRING("opacity"), 1.0f, &opacity)) {
        return false;
    }
    if (opacity != 1.0f) {
        return tiled_fail(r, "%s: an object's opacity is not read yet", what);
    }
    object.rotation = degrees * (RB_PI / 180.0f);
    object.visible = rb_json_get_bool(rb_json_find(json, RB_STRING("visible")), true);
    if (rb_json_get_bool(rb_json_find(json, RB_STRING("point")), false)) {
        object.shape = RB_TILEMAP_OBJECT_SHAPE_POINT;
        object.rect.width = 0.0f;
        object.rect.height = 0.0f;
    }
    object.name = tiled_copy(r, tiled_string(json, RB_STRING("name")));
    /* Tiled 1.9 wrote "class" where the others write "type". */
    rb_string class_name = tiled_string(json, RB_STRING("class"));
    object.class_name =
        tiled_copy(r, class_name.length > 0 ? class_name : tiled_string(json, RB_STRING("type")));
    if (r->map == NULL) {
        ++r->counts.objects;
        return true;
    }
    r->map->objects[r->map->object_count++] = object;
    return true;
}

static bool tiled_layer(tiled_reader *r, const rb_json_value *json, u32 index) {
    rb_string name = tiled_string(json, RB_STRING("name"));
    char      what[80];
    snprintf(what, sizeof(what), "layer \"" RB_STRING_FMT "\"", TILED_ARG(name, 48));
    rb_string type = tiled_string(json, RB_STRING("type"));
    if (rb_string_equals(type, RB_STRING("imagelayer"))) {
        return tiled_fail(r, "%s: image layers are not read yet", what);
    }
    if (rb_string_equals(type, RB_STRING("group"))) {
        return tiled_fail(r, "%s: groups of layers are not read yet", what);
    }
    bool tiles = rb_string_equals(type, RB_STRING("tilelayer"));
    if (!tiles && !rb_string_equals(type, RB_STRING("objectgroup"))) {
        return tiled_fail(r, "%s: \"type\" is not a kind of layer", what);
    }
    f32 offset_x = 0.0f;
    f32 offset_y = 0.0f;
    f32 parallax_x = 1.0f;
    f32 parallax_y = 1.0f;
    f32 opacity = 1.0f;
    if (!tiled_f32(r, json, what, RB_STRING("offsetx"), 0.0f, &offset_x) ||
        !tiled_f32(r, json, what, RB_STRING("offsety"), 0.0f, &offset_y) ||
        !tiled_f32(r, json, what, RB_STRING("parallaxx"), 1.0f, &parallax_x) ||
        !tiled_f32(r, json, what, RB_STRING("parallaxy"), 1.0f, &parallax_y) ||
        !tiled_f32(r, json, what, RB_STRING("opacity"), 1.0f, &opacity)) {
        return false;
    }
    if (offset_x != 0.0f || offset_y != 0.0f) {
        return tiled_fail(r, "%s: an offset is not read yet", what);
    }
    if (parallax_x != 1.0f || parallax_y != 1.0f) {
        return tiled_fail(r, "%s: parallax is not read yet", what);
    }
    if (tiled_has(json, RB_STRING("tintcolor"))) {
        return tiled_fail(r, "%s: a tint is not read yet", what);
    }
    rb_string blend = tiled_string(json, RB_STRING("mode"));
    if (blend.length > 0 && !rb_string_equals(blend, RB_STRING("normal"))) {
        return tiled_fail(r, "%s: the blend mode \"" RB_STRING_FMT "\" is not read yet", what,
                          TILED_ARG(blend, 40));
    }
    if (!tiled_refuse_class(r, json, what) || !tiled_refuse_properties(r, json, what)) {
        return false;
    }

    rb_tilemap_layer layer = {
        .info = {.kind = tiles ? RB_TILEMAP_LAYER_TILES : RB_TILEMAP_LAYER_OBJECTS,
                 .visible = rb_json_get_bool(rb_json_find(json, RB_STRING("visible")), true),
                 .opacity = rb_clamp(opacity, 0.0f, 1.0f)},
    };
    if (tiles) {
        if (!tiled_cells(r, json, what, &layer)) {
            return false;
        }
    } else {
        const rb_json_value *objects = rb_json_find(json, RB_STRING("objects"));
        if (rb_json_get_type(objects) != RB_JSON_ARRAY) {
            return tiled_fail(r, "%s: \"objects\" is not an array", what);
        }
        for (const rb_json_value *object = rb_json_first(objects); object != NULL;
             object = rb_json_next(object)) {
            if (!tiled_object(r, object, index)) {
                return false;
            }
        }
    }
    layer.info.name = tiled_copy(r, name);
    if (r->map == NULL) {
        ++r->counts.layers;
        return true;
    }
    r->map->layers[index] = layer;
    return true;
}

/* ============================================================================
 * The map
 * ========================================================================== */

static bool tiled_map(tiled_reader *r, const rb_json_value *root) {
    if (!rb_string_equals(tiled_string(root, RB_STRING("type")), RB_STRING("map"))) {
        return tiled_fail(r, "not a map: Tiled's JSON says \"type\": \"map\"");
    }
    rb_string orientation = tiled_string(root, RB_STRING("orientation"));
    if (!rb_string_equals(orientation, RB_STRING("orthogonal"))) {
        return tiled_fail(r, "maps of the orientation \"" RB_STRING_FMT "\" are not read yet",
                          TILED_ARG(orientation, 40));
    }
    if (rb_json_get_bool(rb_json_find(root, RB_STRING("infinite")), false)) {
        return tiled_fail(r, "infinite maps are not read yet");
    }
    rb_string order = tiled_string(root, RB_STRING("renderorder"));
    if (order.length > 0 && !rb_string_equals(order, RB_STRING("right-down"))) {
        return tiled_fail(
            r, "the order \"" RB_STRING_FMT "\" of the cells is not read yet: right-down is",
            TILED_ARG(order, 40));
    }
    if (!tiled_refuse_class(r, root, "the map") || !tiled_refuse_properties(r, root, "the map")) {
        return false;
    }
    u32 width = 0;
    u32 height = 0;
    u32 cell_width = 0;
    u32 cell_height = 0;
    if (!tiled_u32(r, root, "the map", RB_STRING("width"), 1, &width) ||
        !tiled_u32(r, root, "the map", RB_STRING("height"), 1, &height) ||
        !tiled_u32(r, root, "the map", RB_STRING("tilewidth"), 1, &cell_width) ||
        !tiled_u32(r, root, "the map", RB_STRING("tileheight"), 1, &cell_height)) {
        return false;
    }
    if (width > RB_TILEMAP_SIDE_MAX || height > RB_TILEMAP_SIDE_MAX) {
        return tiled_fail(r, "the map: %u x %u cells, more than %u a side", width, height,
                          RB_TILEMAP_SIDE_MAX);
    }
    r->width = width;
    r->height = height;
    if (r->map != NULL) {
        r->map->width = width;
        r->map->height = height;
        r->map->cell_size = (rb_vec2){(f32)cell_width, (f32)cell_height};
    }

    const rb_json_value *tilesets = rb_json_find(root, RB_STRING("tilesets"));
    const rb_json_value *layers = rb_json_find(root, RB_STRING("layers"));
    if (rb_json_get_type(tilesets) != RB_JSON_ARRAY || rb_json_get_type(layers) != RB_JSON_ARRAY) {
        return tiled_fail(r, "the map: \"tilesets\" and \"layers\" are not both arrays");
    }
    u32 index = 0;
    for (const rb_json_value *t = rb_json_first(tilesets); t != NULL; t = rb_json_next(t)) {
        if (!tiled_tileset(r, t, index++)) {
            return false;
        }
    }
    index = 0;
    for (const rb_json_value *l = rb_json_first(layers); l != NULL; l = rb_json_next(l)) {
        if (!tiled_layer(r, l, index++)) {
            return false;
        }
    }
    return true;
}

/* ============================================================================
 * Checks on the whole
 * ========================================================================== */

/* What only the whole tells: the tilesets in order, each cell's tile in one of them. */
static bool tiled_check(tiled_reader *r, rb_tilemap *map) {
    for (u32 i = 1; i < map->tileset_count; ++i) {
        const rb_tilemap_tileset *before = &map->tilesets[i - 1];
        if (map->tilesets[i].first_tile < before->first_tile + before->tile_count) {
            return tiled_fail(r, "tileset %u: its tiles' numbers overlap those of the one before",
                              i);
        }
    }
    for (u32 l = 0; l < map->layer_count; ++l) {
        const rb_tilemap_layer *layer = &map->layers[l];
        if (layer->cells == NULL) {
            continue;
        }
        for (u32 y = 0; y < map->height; ++y) {
            for (u32 x = 0; x < map->width; ++x) {
                u32 number = layer->cells[(usize)y * map->width + x];
                u32 tile = number & RB_TILEMAP_TILE_MASK;
                if (tile == 0) {
                    continue;
                }
                const rb_tilemap_tileset *tileset = rb_tilemap_tileset_of(map, tile);
                if (tileset == NULL) {
                    return tiled_fail(
                        r, "layer \"" RB_STRING_FMT "\", cell (%u, %u): tile %u is in no tileset",
                        TILED_ARG(layer->info.name, 48), x, y, tile);
                }
                if ((number & RB_TILEMAP_FLIP_DIAGONAL) != 0 &&
                    tileset->tile_size.x != tileset->tile_size.y) {
                    return tiled_fail(r,
                                      "layer \"" RB_STRING_FMT
                                      "\", cell (%u, %u): a tile turned on its "
                                      "diagonal must be square",
                                      TILED_ARG(layer->info.name, 48), x, y);
                }
            }
        }
    }
    return true;
}

/* How far the tiles reach out of their cells: their size, standing on the bottom-left corner. */
static rb_tilemap_reach tiled_reach(const rb_tilemap *map) {
    rb_tilemap_reach reach = {0.0f, 0.0f, map->cell_size.x, map->cell_size.y};
    for (u32 i = 0; i < map->tileset_count; ++i) {
        const rb_tilemap_tileset *t = &map->tilesets[i];
        f32                       left = t->offset.x;
        f32                       top = map->cell_size.y - t->tile_size.y + t->offset.y;
        reach.left = left < reach.left ? left : reach.left;
        reach.top = top < reach.top ? top : reach.top;
        reach.right = left + t->tile_size.x > reach.right ? left + t->tile_size.x : reach.right;
        reach.bottom = top + t->tile_size.y > reach.bottom ? top + t->tile_size.y : reach.bottom;
    }
    return reach;
}

/*
 * Where a part goes in the map's block: after the ones before, on its alignment. Laid out by
 * hand, not with an arena: an arena leaves room between its allocations in some builds (ASan's),
 * and the block is measured to the byte.
 */
static usize tiled_place(usize *size, usize bytes, usize align) {
    usize at = (*size + align - 1) & ~(align - 1);
    *size = at + bytes;
    return at;
}

#define TILED_PLACE(size, T, count) tiled_place((size), sizeof(T) * (usize)(count), _Alignof(T))

rb_tilemap *rb_tiled_read(const rb_json_value *root, rb_string path, rb_allocator allocator,
                          char error[RB_TILEMAP_ERROR_MAX]) {
    error[0] = '\0';
    tiled_reader r = {.error = error, .path = path};
    if (!tiled_map(&r, root)) {
        return NULL;
    }
    tiled_counts counts = r.counts;
    usize        size = 0;
    TILED_PLACE(&size, rb_tilemap, 1); /* first: the block's start */
    usize tilesets = TILED_PLACE(&size, rb_tilemap_tileset, counts.tilesets);
    usize layers = TILED_PLACE(&size, rb_tilemap_layer, counts.layers);
    usize objects = TILED_PLACE(&size, rb_tilemap_object, counts.objects);
    usize animations = TILED_PLACE(&size, rb_tilemap_animation, counts.animations);
    usize frames = TILED_PLACE(&size, rb_tilemap_frame, counts.frames);
    usize cells = TILED_PLACE(&size, u32, counts.cells);
    usize text = tiled_place(&size, counts.text, 1);
    u8   *block = rb_alloc(allocator, size, _Alignof(rb_tilemap), RB_MEMORY_TAG_MODULE);
    if (block == NULL) {
        tiled_fail(&r, "out of memory for %zu bytes", size);
        return NULL;
    }
    rb_tilemap *map = (rb_tilemap *)block;
    map->allocator = allocator;
    map->block_size = size;
    map->tilesets = (rb_tilemap_tileset *)(block + tilesets);
    map->layers = (rb_tilemap_layer *)(block + layers);
    map->objects = (rb_tilemap_object *)(block + objects);
    map->layer_count = counts.layers;

    r = (tiled_reader){.error = error,
                       .path = path,
                       .map = map,
                       .animations = (rb_tilemap_animation *)(block + animations),
                       .frames = (rb_tilemap_frame *)(block + frames),
                       .cells = (u32 *)(block + cells),
                       .text = (char *)(block + text)};
    bool read = tiled_map(&r, root);
    RB_ASSERT(read);
    RB_ASSERT(r.text == (char *)block + size); /* both walks saw the same names */
    (void)read;
    map->reach = tiled_reach(map);
    if (!tiled_check(&r, map)) {
        rb_tilemap_destroy(map);
        return NULL;
    }
    return map;
}
