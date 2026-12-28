/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Tiled's JSON read into a map: what is read, what is refused and why, the
 * images' paths. From texts written here: no file, no window.
 */
#include "rb_test.h"

#include <string.h>

#include <reborn/core/json.h>

#include "failing_allocator.h"
#include "tilemap_internal.h"

/*
 * 3 x 2 cells of 16: a layer of tiles from a sheet of 4 x 3, one of its cells
 * flipped, and a layer of objects. Each piece the tests change appears once.
 */
static const char MAP[] =
    "{\"type\":\"map\",\"orientation\":\"orthogonal\",\"renderorder\":\"right-down\","
    "\"infinite\":false,\"width\":3,\"height\":2,\"tilewidth\":16,\"tileheight\":16,"
    "\"editorsettings\":{\"export\":{\"format\":\"json\"}},"
    "\"tilesets\":[{\"firstgid\":1,\"name\":\"sheet\",\"image\":\"../images/sheet.png\","
    "\"imagewidth\":64,\"imageheight\":48,\"tilewidth\":16,\"tileheight\":16,\"columns\":4,"
    "\"tilecount\":12,\"margin\":0,\"spacing\":0}],"
    "\"layers\":["
    "{\"id\":1,\"name\":\"ground\",\"type\":\"tilelayer\",\"x\":0,\"y\":0,\"width\":3,"
    "\"height\":2,\"opacity\":1,\"visible\":true,\"data\":[1,2,0,5,2147483654,0]},"
    "{\"id\":2,\"name\":\"places\",\"type\":\"objectgroup\",\"draworder\":\"topdown\","
    "\"objects\":["
    "{\"id\":1,\"name\":\"start\",\"type\":\"\",\"x\":24.5,\"y\":8,\"width\":0,\"height\":0,"
    "\"rotation\":0,\"visible\":true,\"point\":true},"
    "{\"id\":7,\"name\":\"plot\",\"class\":\"land\",\"x\":0,\"y\":16,\"width\":32,"
    "\"height\":16,\"rotation\":90,\"visible\":false,\"ellipse\":false}]}]}";

#define MAP_PATH RB_STRING("maps/garden.tmj")

/* MAP with `find` replaced by `replace`: it must be there once. */
static rb_string map_with(char *out, usize capacity, const char *find, const char *replace) {
    const char *at = strstr(MAP, find);
    RB_EXPECT(at != NULL && strstr(at + 1, find) == NULL);
    if (at == NULL) {
        return RB_STRING_NONE;
    }
    usize before = (usize)(at - MAP);
    usize find_length = strlen(find);
    usize replace_length = strlen(replace);
    usize length = sizeof(MAP) - 1 - find_length + replace_length;
    RB_EXPECT(length < capacity);
    if (length >= capacity) {
        return RB_STRING_NONE;
    }
    memcpy(out, MAP, before);
    memcpy(out + before, replace, replace_length);
    memcpy(out + before + replace_length, at + find_length, sizeof(MAP) - before - find_length);
    return (rb_string){out, length};
}

/* The text read as a map on the heap; NULL with the reason in `error`. */
static rb_tilemap *read_text(rb_string text, char error[RB_TILEMAP_ERROR_MAX]) {
    rb_json_doc *doc = rb_json_parse(text, NULL);
    RB_EXPECT(doc != NULL);
    rb_tilemap *map = rb_tiled_read(rb_json_get_root(doc), MAP_PATH, rb_heap_allocator(), error);
    rb_json_free(doc);
    return map;
}

static rb_tilemap *read_map(void) {
    char error[RB_TILEMAP_ERROR_MAX];
    return read_text(((rb_string){MAP, sizeof(MAP) - 1}), error);
}

/* ============================================================================
 * What is read
 * ========================================================================== */

RB_TEST(tiled, a_map_tells_its_size_and_what_it_holds) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    rb_tilemap_info info = rb_tilemap_get_info(map);
    RB_EXPECT_EQ_UINT(info.width, 3);
    RB_EXPECT_EQ_UINT(info.height, 2);
    RB_EXPECT_VEC2_NEAR(info.cell_size, 16.0f, 16.0f, 0.0f);
    RB_EXPECT_EQ_UINT(info.layer_count, 2);
    RB_EXPECT_EQ_UINT(info.object_count, 2);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, layers_are_found_by_name_in_their_order) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    RB_EXPECT_EQ_UINT(rb_tilemap_find_layer(map, RB_STRING("ground")), 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_find_layer(map, RB_STRING("places")), 1);
    RB_EXPECT_EQ_UINT(rb_tilemap_find_layer(map, RB_STRING("Ground")), RB_TILEMAP_NONE);
    rb_tilemap_layer_info ground = rb_tilemap_get_layer_info(map, 0);
    RB_EXPECT_EQ_STR(ground.name, "ground");
    RB_EXPECT_EQ_INT(ground.kind, RB_TILEMAP_LAYER_TILES);
    RB_EXPECT(ground.visible);
    RB_EXPECT_NEAR(ground.opacity, 1.0f, 0.0f);
    RB_EXPECT_EQ_INT(rb_tilemap_get_layer_info(map, 1).kind, RB_TILEMAP_LAYER_OBJECTS);
    /* A name the file no longer holds: nothing, not a crash. */
    rb_tilemap_layer_info none = rb_tilemap_get_layer_info(map, RB_TILEMAP_NONE);
    RB_EXPECT_EQ_UINT(none.name.length, 0);
    RB_EXPECT(!none.visible);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, a_layers_opacity_stays_from_0_to_1) {
    char        text[sizeof(MAP) + 64];
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        read_text(map_with(text, sizeof(text), "\"opacity\":1,", "\"opacity\":2.5,"), error);
    RB_REQUIRE(map != NULL);
    RB_EXPECT_NEAR(rb_tilemap_get_layer_info(map, 0).opacity, 1.0f, 0.0f);
    rb_tilemap_destroy(map);
    map = read_text(map_with(text, sizeof(text), "\"opacity\":1,", "\"opacity\":-1,"), error);
    RB_REQUIRE(map != NULL);
    RB_EXPECT_NEAR(rb_tilemap_get_layer_info(map, 0).opacity, 0.0f, 0.0f);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, a_cell_holds_its_tile_with_the_flips_taken_off) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 0, 0).tile, 1);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 1, 0).tile, 2);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 0, 1).tile, 5);
    /* 2147483654 is 6 with the top bit: left and right swapped. */
    rb_tilemap_cell flipped = rb_tilemap_get_cell(map, 0, 1, 1);
    RB_EXPECT_EQ_UINT(flipped.tile, 6);
    RB_EXPECT(flipped.flip_x && !flipped.flip_y && !flipped.flip_diagonal);
    rb_tilemap_cell empty = rb_tilemap_get_cell(map, 0, 2, 0);
    RB_EXPECT(empty.tile == 0 && !empty.flip_x);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, a_cell_outside_the_map_or_its_tiles_is_empty) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, -1, 0).tile, 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 0, -1).tile, 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 3, 0).tile, 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 0, 2).tile, 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 1, 0, 0).tile, 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, RB_TILEMAP_NONE, 0, 0).tile, 0);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, objects_keep_their_place_name_class_and_turn) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    const rb_tilemap_object *start = rb_tilemap_get_object(map, 0);
    RB_REQUIRE(start != NULL);
    RB_EXPECT_EQ_UINT(start->id, 1);
    RB_EXPECT_EQ_STR(start->name, "start");
    RB_EXPECT_EQ_STR(start->class_name, "");
    RB_EXPECT_EQ_INT(start->shape, RB_TILEMAP_OBJECT_SHAPE_POINT);
    RB_EXPECT_RECT_NEAR(start->rect, 24.5f, 8.0f, 0.0f, 0.0f, 0.0f);
    RB_EXPECT(start->visible);
    RB_EXPECT_EQ_UINT(start->layer, 1);

    const rb_tilemap_object *plot = rb_tilemap_get_object(map, 1);
    RB_REQUIRE(plot != NULL);
    RB_EXPECT_EQ_UINT(plot->id, 7);
    RB_EXPECT_EQ_STR(plot->class_name, "land");
    RB_EXPECT_EQ_INT(plot->shape, RB_TILEMAP_OBJECT_SHAPE_RECT);
    RB_EXPECT_RECT_NEAR(plot->rect, 0.0f, 16.0f, 32.0f, 16.0f, 0.0f);
    RB_EXPECT_NEAR(plot->rotation, RB_PI * 0.5f, 1e-6f);
    RB_EXPECT(!plot->visible);
    RB_EXPECT(rb_tilemap_get_object(map, 2) == NULL);
    rb_tilemap_destroy(map);
}

/* A point has no size, whatever the file says. */
RB_TEST(tiled, a_point_has_no_size) {
    char        text[sizeof(MAP) + 64];
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map = read_text(
        map_with(text, sizeof(text), "\"width\":0,\"height\":0,", "\"width\":5,\"height\":3,"),
        error);
    RB_REQUIRE(map != NULL);
    RB_EXPECT_RECT_NEAR(rb_tilemap_get_object(map, 0)->rect, 24.5f, 8.0f, 0.0f, 0.0f, 0.0f);
    rb_tilemap_destroy(map);
}

/* The other name Tiled gives an object's kind, in the files of 1.8 and 1.10. */
RB_TEST(tiled, an_objects_class_may_be_called_type) {
    char        text[sizeof(MAP) + 64];
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        read_text(map_with(text, sizeof(text), "\"class\":\"land\"", "\"type\":\"land\""), error);
    RB_REQUIRE(map != NULL);
    RB_EXPECT_EQ_STR(rb_tilemap_get_object(map, 1)->class_name, "land");
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, a_tilesets_image_is_found_from_the_maps_folder) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    RB_REQUIRE_EQ_UINT(map->tileset_count, 1);
    RB_EXPECT_EQ_STR(map->tilesets[0].image, "images/sheet.png");
    RB_EXPECT_EQ_UINT(map->tilesets[0].texture.id, 0);
    rb_tilemap_destroy(map);
}

/* Terrains, grids, settings and a tile's chance to be picked change nothing in a game. */
RB_TEST(tiled, what_only_the_editor_uses_is_skipped) {
    char        text[sizeof(MAP) + 256];
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        read_text(map_with(text, sizeof(text), "\"spacing\":0}",
                           "\"spacing\":0,\"wangsets\":[{\"name\":\"w\"}],"
                           "\"tiles\":[{\"id\":3,\"probability\":0.5,\"animation\":[]}],"
                           "\"grid\":{\"orientation\":\"orthogonal\",\"width\":1,\"height\":1}}"),
                  error);
    RB_EXPECT(map != NULL);
    rb_tilemap_destroy(map);
}

RB_TEST(tiled, the_map_is_one_block_given_back_whole) {
    rb_memory_stats before = rb_memory_get_stats(RB_MEMORY_TAG_MODULE);
    rb_tilemap     *map = read_map();
    RB_REQUIRE(map != NULL);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks,
                      before.live_blocks + 1);
    rb_tilemap_destroy(map);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks, before.live_blocks);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_bytes, before.live_bytes);
    rb_tilemap_destroy(NULL);
}

RB_TEST(tiled, no_memory_for_the_map_is_a_reason) {
    rb_json_doc *doc = rb_json_parse(((rb_string){MAP, sizeof(MAP) - 1}), NULL);
    RB_REQUIRE(doc != NULL);
    rb_failing_allocator failing;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        rb_tiled_read(rb_json_get_root(doc), MAP_PATH, rb_failing_allocator_get(&failing), error);
    RB_EXPECT(map == NULL);
    RB_EXPECT(strstr(error, "out of memory") != NULL);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
    rb_json_free(doc);
}

/* ============================================================================
 * What is refused
 * ========================================================================== */

typedef struct refused_case {
    const char *find;
    const char *replace;
    const char *reason; /* a part of the error */
} refused_case;

static const refused_case REFUSED[] = {
    {"\"type\":\"map\"", "\"type\":\"tileset\"", "not a map"},
    {"\"orthogonal\"", "\"isometric\"", "orientation \"isometric\" are not read yet"},
    {"\"infinite\":false", "\"infinite\":true", "infinite maps are not read yet"},
    {"\"right-down\"", "\"left-up\"", "order \"left-up\""},
    {"\"width\":3,\"height\":2,\"tilewidth\"", "\"width\":3,\"height\":0,\"tilewidth\"",
     "\"height\" is not a whole number of 1 or more"},
    {"\"width\":3,\"height\":2,\"tilewidth\"", "\"width\":16385,\"height\":2,\"tilewidth\"",
     "more than 16384 a side"},
    {"\"width\":3,\"height\":2,\"tilewidth\"", "\"width\":3,\"height\":16385,\"tilewidth\"",
     "more than 16384 a side"},
    {"\"infinite\":false", "\"infinite\":false,\"class\":\"cave\"", "the map: a class"},
    {"\"tileheight\":16,\"editorsettings\"",
     "\"tileheight\":16,\"properties\":[{\"name\":\"a\",\"type\":\"int\",\"value\":1}],"
     "\"editorsettings\"",
     "the map: properties are not read yet"},
    /* Tilesets */
    {"\"margin\":0", "\"margin\":-1", "\"margin\" is not a whole number of 0 or more"},
    {"\"firstgid\":1,", "\"firstgid\":1,\"source\":\"a.tsj\",",
     "files of their own (\"a.tsj\") are not read yet"},
    {"\"image\":\"../images/sheet.png\",", "", "\"sheet\": tilesets of separate images"},
    {"\"spacing\":0}", "\"spacing\":0,\"tiles\":[{\"id\":0,\"type\":\"rock\"}]}",
     "a tile's own data"},
    {"\"spacing\":0}", "\"spacing\":0,\"tiles\":[{\"id\":0,\"animation\":\"x\"}]}",
     "a tile's \"animation\" is not an array"},
    {"\"spacing\":0}",
     "\"spacing\":0,\"tiles\":[{\"id\":0,\"animation\":[{\"tileid\":12,\"duration\":100}]}]}",
     "tile 0 is animated with tile 12, which is not there"},
    {"\"spacing\":0}",
     "\"spacing\":0,\"tiles\":[{\"id\":0,\"animation\":[{\"tileid\":1,\"duration\":0}]}]}",
     "\"duration\" is not a whole number of 1 or more"},
    {"\"spacing\":0}", "\"spacing\":0,\"tiles\":[{\"id\":0,\"animation\":[{\"duration\":100}]}]}",
     "no \"tileid\""},
    {"\"spacing\":0}",
     "\"spacing\":0,\"tiles\":[{\"animation\":[{\"tileid\":1,\"duration\":100}]}]}", "no \"id\""},
    {"\"spacing\":0}", "\"spacing\":0,\"class\":\"rocks\"}", "\"sheet\": a class"},
    {"\"firstgid\":1,", "\"firstgid\":268435445,", "past the numbers a cell can hold"},
    {"\"spacing\":0}", "\"spacing\":0,\"transparentcolor\":\"#ff00ff\"}", "transparent color"},
    {"\"spacing\":0}", "\"spacing\":0,\"tilerendersize\":\"grid\"}", "the grid's size"},
    {"\"tilecount\":12", "\"tilecount\":0", "\"tilecount\" is not a whole number of 1 or more"},
    {"\"image\":\"../images/sheet.png\"", "\"image\":\"../../sheet.png\"",
     "\"../../sheet.png\" is not a path inside the assets' folder"},
    {"\"spacing\":0}]",
     "\"spacing\":0},{\"firstgid\":5,\"name\":\"b\",\"image\":\"b.png\",\"tilewidth\":16,"
     "\"tileheight\":16,\"columns\":4,\"tilecount\":4}]",
     "tileset 1: its tiles' numbers overlap"},
    /* Layers */
    {"\"type\":\"tilelayer\"", "\"type\":\"imagelayer\"", "\"ground\": image layers"},
    {"\"type\":\"tilelayer\"", "\"type\":\"group\"", "\"ground\": groups of layers"},
    {"\"type\":\"tilelayer\"", "\"type\":\"cave\"", "not a kind of layer"},
    {"\"opacity\":1,", "\"opacity\":1,\"offsetx\":4,", "\"ground\": an offset"},
    {"\"opacity\":1,", "\"opacity\":1,\"offsety\":4,", "\"ground\": an offset"},
    {"\"opacity\":1,", "\"opacity\":1,\"parallaxx\":0.5,", "parallax"},
    {"\"opacity\":1,", "\"opacity\":1,\"parallaxy\":0.5,", "parallax"},
    {"\"opacity\":1,", "\"opacity\":1,\"mode\":\"multiply\",", "the blend mode \"multiply\""},
    {"\"opacity\":1,", "\"opacity\":1,\"class\":\"cave\",", "\"ground\": a class"},
    {"\"opacity\":1,", "\"opacity\":1,\"tintcolor\":\"#ff0000\",", "a tint"},
    {"\"opacity\":1,", "\"opacity\":1,\"encoding\":\"base64\",", "cells written as base64"},
    {"\"opacity\":1,", "\"opacity\":1,\"chunks\":[],", "infinite maps"},
    {"\"opacity\":1,", "\"opacity\":1,\"properties\":[{\"name\":\"a\",\"value\":1}],",
     "\"ground\": properties"},
    {"\"x\":0,\"y\":0,\"width\":3,\"height\":2", "\"x\":0,\"y\":0,\"width\":4,\"height\":2",
     "4 x 2 cells, the map 3 x 2"},
    {"\"x\":0,\"y\":0,\"width\":3,\"height\":2", "\"x\":0,\"y\":0,\"width\":3,\"height\":3",
     "3 x 3 cells, the map 3 x 2"},
    {"[1,2,0,5,2147483654,0]", "[1,2,0,5]", "not an array of 3 x 2 cells"},
    {"[1,2,0,5,2147483654,0]", "[1,2,0,5,2147483654,0,0]", "not an array of 3 x 2 cells"},
    {"[1,2,0,5,2147483654,0]", "[1,2,0,5,2.5,0]", "cell 4 is not a whole number"},
    {"[1,2,0,5,2147483654,0]", "[1,2,0,5,13,0]", "cell (1, 1): tile 13 is in no tileset"},
    /* Objects */
    {"\"point\":true", "\"point\":true,\"template\":\"a.tx\"", "object 1: templates"},
    {"\"point\":true", "\"ellipse\":true", "the shape \"ellipse\""},
    {"\"point\":true", "\"capsule\":true", "the shape \"capsule\""},
    {"\"point\":true", "\"point\":true,\"opacity\":0.5", "object 1: an object's opacity"},
    {"\"point\":true", "\"polygon\":[{\"x\":0,\"y\":0}]", "the shape \"polygon\""},
    {"\"point\":true", "\"polyline\":[{\"x\":0,\"y\":0}]", "the shape \"polyline\""},
    {"\"point\":true", "\"text\":{\"text\":\"hi\"}", "the shape \"text\""},
    {"\"point\":true", "\"gid\":1", "the shape \"tile\""},
    {"\"point\":true", "\"point\":true,\"properties\":[{\"name\":\"a\",\"value\":1}]",
     "object 1: properties"},
    {"\"x\":24.5", "\"x\":\"far\"", "\"x\" is not a number"},
};

RB_TEST(tiled, what_is_not_read_is_refused_with_its_reason) {
    usize before = rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks;
    for (u32 i = 0; i < RB_ARRAY_COUNT(REFUSED); ++i) {
        const refused_case *c = &REFUSED[i];
        char                text[sizeof(MAP) + 256];
        char                error[RB_TILEMAP_ERROR_MAX];
        rb_string           changed = map_with(text, sizeof(text), c->find, c->replace);
        RB_REQUIRE(changed.length > 0);
        rb_tilemap *map = read_text(changed, error);
        RB_EXPECT(map == NULL);
        rb_tilemap_destroy(map);
        if (strstr(error, c->reason) == NULL) {
            RB_EXPECT_EQ_STR(error, c->reason);
        }
    }
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks, before);
}

/* Left by Tiled in a map that was hexagonal: it means nothing in an orthogonal one. */
RB_TEST(tiled, a_hexagonal_maps_bit_is_ignored) {
    char        text[sizeof(MAP) + 64];
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map = read_text(map_with(text, sizeof(text), "2147483654", "2415919110"), error);
    RB_REQUIRE(map != NULL);
    rb_tilemap_cell cell = rb_tilemap_get_cell(map, 0, 1, 1);
    RB_EXPECT_EQ_UINT(cell.tile, 6);
    RB_EXPECT(cell.flip_x && !cell.flip_y && !cell.flip_diagonal);
    rb_tilemap_destroy(map);
}

/* The reason goes to the log, which others read as UTF-8. */
RB_TEST(tiled, a_long_name_is_cut_between_two_characters) {
    char text[sizeof(MAP) + 256];
    char error[RB_TILEMAP_ERROR_MAX];
    /* 47 bytes, then letters of two (U+00E9): the limit, 48, falls inside the first. */
#define TEN "aaaaaaaaaa"
    rb_string changed =
        map_with(text, sizeof(text), "\"ground\",\"type\":\"tilelayer\"",
                 "\"" TEN TEN TEN TEN "aaaaaaa\xC3\xA9\xC3\xA9\",\"type\":\"cave\"");
    RB_EXPECT(read_text(changed, error) == NULL);
    RB_EXPECT(strstr(error, "\"" TEN TEN TEN TEN "aaaaaaa\":") != NULL);
#undef TEN
}

/* Square tiles may turn on their diagonal; others would change their size. */
RB_TEST(tiled, a_tile_turned_on_its_diagonal_must_be_square) {
    char        first[sizeof(MAP) + 64];
    rb_string   square = map_with(first, sizeof(first), "2147483654", "536870918");
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map = read_text(square, error);
    RB_EXPECT(map != NULL);
    RB_EXPECT(rb_tilemap_get_cell(map, 0, 1, 1).flip_diagonal);
    rb_tilemap_destroy(map);

    char  second[sizeof(MAP) + 64];
    char *at = strstr(first, "\"tilewidth\":16,\"tileheight\":16,\"columns\"");
    RB_REQUIRE(at != NULL);
    memcpy(second, first, square.length + 1);
    second[(at - first) + 13] = '8'; /* the tileset's width: 18 */
    map = read_text((rb_string){second, square.length}, error);
    RB_EXPECT(map == NULL);
    RB_EXPECT(strstr(error, "cell (1, 1): a tile turned on its diagonal must be square") != NULL);
}

/* ============================================================================
 * Paths
 * ========================================================================== */

static void expect_path(const char *path, const char *relative, const char *expected) {
    char      out[64];
    rb_string resolved = rb_tiled_resolve_path(rb_string_from_cstr(path),
                                               rb_string_from_cstr(relative), out, sizeof(out));
    RB_EXPECT_EQ_STR(resolved, expected);
}

RB_TEST(tiled, a_path_goes_from_the_files_folder) {
    expect_path("maps/garden.tmj", "../images/a.png", "images/a.png");
    expect_path("garden.tmj", "a.png", "a.png");
    expect_path("maps/garden.tmj", "a.png", "maps/a.png");
    expect_path("maps/sub/garden.tmj", "./../x/./y.png", "maps/x/y.png");
    expect_path("maps\\garden.tmj", "..\\images\\a.png", "images/a.png");
    expect_path("maps//garden.tmj", "..//a.png", "a.png");
}

RB_TEST(tiled, a_path_outside_the_assets_is_none) {
    expect_path("garden.tmj", "../a.png", NULL);
    expect_path("maps/garden.tmj", "../../a.png", NULL);
    expect_path("maps/garden.tmj", "/a.png", NULL);
    expect_path("maps/garden.tmj", "\\a.png", NULL);
    expect_path("maps/garden.tmj", "C:/a.png", NULL);
    expect_path("maps/garden.tmj", "", NULL);
    expect_path("maps/garden.tmj", "..", NULL);
}

RB_TEST(tiled, a_path_too_long_is_none) {
    char      out[8];
    rb_string resolved =
        rb_tiled_resolve_path(RB_STRING("maps/a.tmj"), RB_STRING("abc.png"), out, sizeof(out));
    RB_EXPECT_EQ_UINT(resolved.length, 0);
    /* Exactly the room there is, then a byte more. */
    resolved = rb_tiled_resolve_path(RB_STRING("a.tmj"), RB_STRING("abcd.png"), out, sizeof(out));
    RB_EXPECT_EQ_STR(resolved, "abcd.png");
    resolved = rb_tiled_resolve_path(RB_STRING("a.tmj"), RB_STRING("abcde.png"), out, sizeof(out));
    RB_EXPECT_EQ_UINT(resolved.length, 0);
}
