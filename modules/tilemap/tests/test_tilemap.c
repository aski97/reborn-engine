/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The map drawn and loaded: which cells an area reaches, the sprite of each
 * cell, how many are drawn; a file's map with its images from the asset
 * manager, on the null renderer and the null audio.
 */
#include "rb_test.h"

#include <math.h>

#include <reborn/core/json.h>

#include "assets_fixture.h"
#include "renderer/renderer_backend.h"
#include "renderer/renderer_internal.h"
#include "tilemap_internal.h"

/*
 * 4 x 3 cells of 16. "sheet": 16 x 16 tiles with a margin of 1 and a spacing of
 * 2, from 1; "big": 32 x 32 tiles, from 13, standing on their cell's corner.
 */
static const char MAP[] =
    "{\"type\":\"map\",\"orientation\":\"orthogonal\",\"width\":4,\"height\":3,"
    "\"tilewidth\":16,\"tileheight\":16,"
    "\"tilesets\":["
    "{\"firstgid\":1,\"name\":\"sheet\",\"image\":\"sheet.png\",\"tilewidth\":16,"
    "\"tileheight\":16,\"columns\":4,\"tilecount\":12,\"margin\":1,\"spacing\":2,"
    /* The tile numbered 7 shows 7, 8, then 12; its neighbour, listed before it, 1 and 2. */
    "\"tiles\":[{\"id\":7,\"animation\":[{\"tileid\":0,\"duration\":50},"
    "{\"tileid\":1,\"duration\":50}]},{\"id\":6,\"animation\":[{\"tileid\":6,"
    "\"duration\":100},{\"tileid\":7,\"duration\":200},{\"tileid\":11,"
    "\"duration\":100}]}]},"
    "{\"firstgid\":13,\"name\":\"big\",\"image\":\"big.png\",\"tilewidth\":32,"
    "\"tileheight\":32,\"columns\":2,\"tilecount\":2,"
    "\"tiles\":[{\"id\":0,\"animation\":[{\"tileid\":0,\"duration\":100},"
    "{\"tileid\":1,\"duration\":100}]}]}],"
    "\"layers\":["
    "{\"name\":\"ground\",\"type\":\"tilelayer\",\"width\":4,\"height\":3,\"opacity\":0.5,"
    "\"data\":[1,2,0,0, 7,0,0,0, 13,0,0,0]}]}";

static rb_tilemap *read_map(void) {
    rb_json_doc *doc = rb_json_parse(((rb_string){MAP, sizeof(MAP) - 1}), NULL);
    RB_EXPECT(doc != NULL);
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        rb_tiled_read(rb_json_get_root(doc), RB_STRING("a.tmj"), rb_heap_allocator(), error);
    RB_EXPECT_EQ_STR(error, "");
    rb_json_free(doc);
    return map;
}

#define EXPECT_RANGE(r, fx, fy, lx, ly)                                                            \
    do {                                                                                           \
        RB_EXPECT_EQ_INT((r).first_x, (fx));                                                       \
        RB_EXPECT_EQ_INT((r).first_y, (fy));                                                       \
        RB_EXPECT_EQ_INT((r).last_x, (lx));                                                        \
        RB_EXPECT_EQ_INT((r).last_y, (ly));                                                        \
    } while (0)

/* ============================================================================
 * The cells an area reaches
 * ========================================================================== */

/* A tile of "big" rises 16 above its cell and reaches 16 to its right. */
RB_TEST(tilemap, an_area_reaches_the_cells_whose_tiles_touch_it) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    /* Cell (2, 1) exactly: the tiles one left and one below may rise into it. */
    EXPECT_RANGE(rb_tilemap_range_of_area(map, (rb_rect){32.0f, 16.0f, 16.0f, 16.0f}), 1, 1, 2, 2);
    /* A part of cell (1, 0), the first row: nothing above it. */
    EXPECT_RANGE(rb_tilemap_range_of_area(map, (rb_rect){20.0f, 2.0f, 4.0f, 4.0f}), 0, 0, 1, 1);
    rb_tilemap_destroy(map);
}

RB_TEST(tilemap, an_area_outside_the_map_reaches_no_cell) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    rb_tilemap_range left = rb_tilemap_range_of_area(map, (rb_rect){-100.0f, 0.0f, 50.0f, 10.0f});
    RB_EXPECT(left.last_x < left.first_x);
    rb_tilemap_range below = rb_tilemap_range_of_area(map, (rb_rect){0.0f, 200.0f, 50.0f, 10.0f});
    RB_EXPECT(below.last_y < below.first_y);
    rb_tilemap_range far = rb_tilemap_range_of_area(map, (rb_rect){1e30f, 1e30f, 1.0f, 1.0f});
    RB_EXPECT(far.last_x < far.first_x);
    rb_tilemap_destroy(map);
}

RB_TEST(tilemap, an_area_without_size_reaches_every_cell) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    EXPECT_RANGE(rb_tilemap_range_of_area(map, (rb_rect){0}), 0, 0, 3, 2);
    EXPECT_RANGE(rb_tilemap_range_of_area(map, (rb_rect){5.0f, 5.0f, NAN, 3.0f}), 0, 0, 3, 2);
    EXPECT_RANGE(rb_tilemap_range_of_area(map, (rb_rect){-1e30f, -1e30f, 2e30f, 2e30f}), 0, 0, 3,
                 2);
    rb_tilemap_destroy(map);
}

/* ============================================================================
 * The sprite of a cell
 * ========================================================================== */

RB_TEST(tilemap, a_cell_shows_its_region_of_the_sheet) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    rb_sprite sprite;
    /* Tile 7: the third column of the second row, past the margin and the spacings between. */
    RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 0, 1, 0.0f, &sprite));
    RB_EXPECT_RECT_NEAR(sprite.rect, 0.0f, 16.0f, 16.0f, 16.0f, 0.0f);
    RB_EXPECT_RECT_NEAR(sprite.source, 37.0f, 19.0f, 16.0f, 16.0f, 0.0f);
    RB_EXPECT_NEAR(sprite.color.a, 0.5f, 0.0f);
    RB_EXPECT_NEAR(sprite.color.r, 1.0f, 0.0f);
    RB_EXPECT(!sprite.flip_x && !sprite.flip_y && sprite.rotation == 0.0f);
    RB_EXPECT(!rb_tilemap_cell_sprite(map, &map->layers[0], 2, 0, 0.0f, &sprite));
    RB_EXPECT(!rb_tilemap_cell_sprite(map, &map->layers[0], -1, 0, 0.0f, &sprite));
    rb_tilemap_destroy(map);
}

/* What the image must hold: the margin once, the spacing between the tiles alone. */
RB_TEST(tilemap, a_tileset_reaches_as_far_as_its_last_column_and_row) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    /* 4 x 3 of 16: 1 + 4 * 16 + 3 * 2, 1 + 3 * 16 + 2 * 2. */
    RB_EXPECT_VEC2_NEAR(rb_tilemap_tileset_extent(&map->tilesets[0]), 71.0f, 53.0f, 0.0f);
    RB_EXPECT_VEC2_NEAR(rb_tilemap_tileset_extent(&map->tilesets[1]), 64.0f, 32.0f, 0.0f);
    /* A last row not full counts whole; one tile alone, one column. */
    map->tilesets[0].tile_count = 9;
    RB_EXPECT_VEC2_NEAR(rb_tilemap_tileset_extent(&map->tilesets[0]), 71.0f, 53.0f, 0.0f);
    map->tilesets[0].tile_count = 1;
    RB_EXPECT_VEC2_NEAR(rb_tilemap_tileset_extent(&map->tilesets[0]), 17.0f, 17.0f, 0.0f);
    rb_tilemap_destroy(map);
}

/* Tiled's "tileoffset" moves every tile of its tileset, and the cells an area reaches with them. */
RB_TEST(tilemap, a_tilesets_offset_moves_its_tiles) {
    static const char OFFSET[] =
        "{\"type\":\"map\",\"orientation\":\"orthogonal\",\"width\":4,\"height\":3,"
        "\"tilewidth\":16,\"tileheight\":16,"
        "\"tilesets\":[{\"firstgid\":1,\"name\":\"sheet\",\"image\":\"sheet.png\","
        "\"tilewidth\":16,\"tileheight\":16,\"columns\":4,\"tilecount\":12,"
        "\"tileoffset\":{\"x\":-8,\"y\":4}}],"
        "\"layers\":[{\"name\":\"ground\",\"type\":\"tilelayer\",\"width\":4,\"height\":3,"
        "\"data\":[0,0,0,0, 0,5,0,0, 0,0,0,0]}]}";
    rb_json_doc *doc = rb_json_parse(((rb_string){OFFSET, sizeof(OFFSET) - 1}), NULL);
    RB_REQUIRE(doc != NULL);
    char        error[RB_TILEMAP_ERROR_MAX];
    rb_tilemap *map =
        rb_tiled_read(rb_json_get_root(doc), RB_STRING("a.tmj"), rb_heap_allocator(), error);
    rb_json_free(doc);
    RB_REQUIRE(map != NULL);
    rb_sprite sprite;
    RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 1, 1, 0.0f, &sprite));
    RB_EXPECT_RECT_NEAR(sprite.rect, 8.0f, 20.0f, 16.0f, 16.0f, 0.0f);
    /* A piece of cell (0, 2) by the grid, where the tile of (1, 1) was moved: it reaches (1, 1). */
    rb_tilemap_range range = rb_tilemap_range_of_area(map, (rb_rect){8.0f, 32.0f, 2.0f, 2.0f});
    RB_EXPECT(range.first_x <= 1 && range.last_x >= 1);
    RB_EXPECT(range.first_y <= 1 && range.last_y >= 1);
    rb_tilemap_destroy(map);
}

RB_TEST(tilemap, a_tile_larger_than_its_cell_stands_on_its_bottom_left_corner) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    rb_sprite sprite;
    RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 0, 2, 0.0f, &sprite));
    RB_EXPECT_RECT_NEAR(sprite.rect, 0.0f, 16.0f, 32.0f, 32.0f, 0.0f);
    RB_EXPECT_RECT_NEAR(sprite.source, 0.0f, 0.0f, 32.0f, 32.0f, 0.0f);
    rb_tilemap_destroy(map);
}

/* Where a point of the tile, from its center, goes as Tiled flips it: the diagonal first. */
static rb_vec2 tiled_flip(rb_vec2 p, bool x, bool y, bool diagonal) {
    if (diagonal) {
        p = (rb_vec2){p.y, p.x};
    }
    if (x) {
        p.x = -p.x;
    }
    if (y) {
        p.y = -p.y;
    }
    return p;
}

/* And as a sprite does: mirrored, then turned clockwise on a screen whose y points down. */
static rb_vec2 sprite_flip(rb_vec2 p, const rb_sprite *sprite) {
    if (sprite->flip_x) {
        p.x = -p.x;
    }
    if (sprite->flip_y) {
        p.y = -p.y;
    }
    return rb_vec2_rotate(p, sprite->rotation);
}

RB_TEST(tilemap, a_flipped_cell_is_drawn_as_tiled_shows_it) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    u32 *cells = (u32 *)map->layers[0].cells;
    /* Two corners and a point on no axis: together they tell every turn and mirror apart. */
    const rb_vec2 points[] = {{-8.0f, -8.0f}, {8.0f, -8.0f}, {3.0f, -5.0f}};
    for (u32 flags = 0; flags < 8; ++flags) {
        bool x = (flags & 1) != 0;
        bool y = (flags & 2) != 0;
        bool diagonal = (flags & 4) != 0;
        cells[0] = 1u | (x ? RB_TILEMAP_FLIP_X : 0) | (y ? RB_TILEMAP_FLIP_Y : 0) |
                   (diagonal ? RB_TILEMAP_FLIP_DIAGONAL : 0);
        rb_sprite sprite;
        RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 0, 0, 0.0f, &sprite));
        for (u32 i = 0; i < RB_ARRAY_COUNT(points); ++i) {
            rb_vec2 expected = tiled_flip(points[i], x, y, diagonal);
            RB_EXPECT_VEC2_NEAR(sprite_flip(points[i], &sprite), expected.x, expected.y, 1e-5f);
        }
    }
    rb_tilemap_destroy(map);
}

/* ============================================================================
 * Animated tiles
 * ========================================================================== */

RB_TEST(tilemap, an_animated_tile_shows_each_frame_for_its_time) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    const rb_tilemap_tileset *sheet = &map->tilesets[0];
    const struct {
        f32 time;
        u32 tile;
    } cases[] = {
        {0.0f, 6},   {0.05f, 6},    {0.15f, 7},
        {0.25f, 7},  {0.35f, 11},   {0.45f, 6}, /* again from the first */
        {40.15f, 7}, {-0.05f, 11},              /* before the start, backward */
        {NAN, 6},    {INFINITY, 6},
    };
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(sheet, 6, cases[i].time), cases[i].tile);
    }
    /* Each tile its own, a frame not animated in its turn; the others are themselves. */
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(sheet, 7, 0.0f), 0);
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(sheet, 7, 0.075f), 1);
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(sheet, 5, 0.15f), 5);
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(sheet, 8, 0.15f), 8);
    /* The other tileset has its own. */
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(&map->tilesets[1], 0, 0.15f), 1);
    RB_EXPECT_EQ_UINT(rb_tilemap_tile_at(&map->tilesets[1], 1, 0.15f), 1);
    rb_tilemap_destroy(map);
}

/* The place stays the cell's, the picture is the frame's; what the cell holds does not change. */
RB_TEST(tilemap, an_animated_cell_takes_its_frames_region) {
    rb_tilemap *map = read_map();
    RB_REQUIRE(map != NULL);
    rb_sprite first;
    rb_sprite later;
    RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 0, 1, 0.0f, &first));
    RB_REQUIRE(rb_tilemap_cell_sprite(map, &map->layers[0], 0, 1, 0.35f, &later));
    RB_EXPECT_NEAR(later.rect.x, first.rect.x, 0.0f);
    RB_EXPECT_NEAR(later.rect.y, first.rect.y, 0.0f);
    /* Tile 11: column 3, row 2, with a margin of 1 and a spacing of 2. */
    RB_EXPECT_NEAR(later.source.x, 1.0f + 3.0f * 18.0f, 0.0f);
    RB_EXPECT_NEAR(later.source.y, 1.0f + 2.0f * 18.0f, 0.0f);
    RB_EXPECT_EQ_UINT(rb_tilemap_get_cell(map, 0, 0, 1).tile, 7);
    rb_tilemap_destroy(map);
}

/* The region of the first quad of the last batch drawn. */
static rb_rect g_drawn_source;

static void keep_source(void *state, const rb_renderer_batch *batch) {
    (void)state;
    g_drawn_source = batch->records->quads[0].source;
}

RB_TEST(tilemap, a_layer_is_drawn_at_the_time_given) {
    rb_renderer_backend backend = RB_RENDERER_BACKEND_NULL;
    backend.draw_batch = keep_source;
    rb_test_window test;
    RB_REQUIRE(rb_test_window_open(&test));
    test.renderer = rb_renderer_startup_on(&backend, rb_heap_allocator(), &(rb_renderer_config){0},
                                           test.platform, test.window);
    rb_tilemap *map = read_map();
    RB_REQUIRE(test.renderer != NULL && map != NULL);
    /* Cell (0, 1), the first of those drawn: tile 6 of the sheet, then 11. */
    const struct {
        f32 time;
        f32 x;
        f32 y;
    } cases[] = {{0.0f, 37.0f, 19.0f}, {0.35f, 55.0f, 37.0f}};
    for (u32 i = 0; i < RB_ARRAY_COUNT(cases); ++i) {
        const rb_tilemap_draw_desc desc = {.area = {2.0f, 20.0f, 4.0f, 4.0f},
                                           .time = cases[i].time};
        RB_REQUIRE(rb_renderer_begin_frame(test.renderer));
        rb_tilemap_draw_layer(map, test.renderer, 0, &desc);
        rb_renderer_end_frame(test.renderer);
        RB_EXPECT_RECT_NEAR(g_drawn_source, cases[i].x, cases[i].y, 16.0f, 16.0f, 0.0f);
    }
    rb_tilemap_destroy(map);
    rb_test_window_close(&test);
}

/* ============================================================================
 * Loading and drawing
 * ========================================================================== */

RB_TEST(tilemap, a_maps_images_come_from_the_asset_manager) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    rb_tilemap *map =
        rb_tilemap_load(test.assets, test.window.renderer, RB_STRING("maps/small.tmj"), NULL);
    RB_REQUIRE(map != NULL);
    rb_texture sheet = rb_assets_load_texture(test.assets, RB_STRING("images/sheet.png"), NULL);
    RB_EXPECT(rb_texture_is_valid(test.window.renderer, sheet));
    /* Both tilesets cut the same image: one texture. */
    RB_REQUIRE_EQ_UINT(map->tileset_count, 2);
    RB_EXPECT_EQ_UINT(map->tilesets[0].texture.id, sheet.id);
    RB_EXPECT_EQ_UINT(map->tilesets[1].texture.id, sheet.id);
    RB_EXPECT_EQ_UINT(rb_renderer_get_info(test.window.renderer).texture_count, 1);
    rb_tilemap_info info = rb_tilemap_get_info(map);
    RB_EXPECT_EQ_UINT(info.layer_count, 3);
    RB_EXPECT_EQ_UINT(info.object_count, 1);
    RB_EXPECT_EQ_STR(rb_tilemap_get_object(map, 0)->name, "start");
    rb_tilemap_destroy(map);
    /* The texture stays: others may be drawing with it. */
    RB_EXPECT(rb_texture_is_valid(test.window.renderer, sheet));
    rb_test_assets_close(&test);
}

RB_TEST(tilemap, a_map_that_cannot_be_loaded_leaves_nothing) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    usize before = rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks;
    RB_EXPECT(rb_tilemap_load(test.assets, test.window.renderer,
                              RB_STRING("maps/missing_image.tmj"), NULL) == NULL);
    RB_EXPECT(rb_tilemap_load(test.assets, test.window.renderer, RB_STRING("maps/none.tmj"),
                              NULL) == NULL);
    RB_EXPECT(rb_tilemap_load(test.assets, test.window.renderer, RB_STRING("images/sheet.png"),
                              NULL) == NULL);
    /* Five columns of 16 in an image 64 wide. */
    RB_EXPECT(rb_tilemap_load(test.assets, test.window.renderer,
                              RB_STRING("maps/image_too_small.tmj"), NULL) == NULL);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_MODULE).live_blocks, before);
    rb_test_assets_close(&test);
}

RB_TEST(tilemap, a_layer_draws_the_cells_its_area_reaches) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    rb_tilemap *map =
        rb_tilemap_load(test.assets, test.window.renderer, RB_STRING("maps/small.tmj"), NULL);
    RB_REQUIRE(map != NULL);
    rb_renderer *renderer = test.window.renderer;
    u32          ground = rb_tilemap_find_layer(map, RB_STRING("ground"));
    RB_REQUIRE(rb_renderer_begin_frame(renderer));
    /* Five cells of six hold a tile. */
    RB_EXPECT_EQ_UINT(rb_tilemap_draw_layer(map, renderer, ground, NULL), 5);
    RB_EXPECT_EQ_UINT(rb_tilemap_draw_layer(map, renderer, ground, &(rb_tilemap_draw_desc){0}), 5);
    /* The first cell, and the big tile of (2, 1) that rises into the row above. */
    const rb_tilemap_draw_desc corner = {.area = {0.0f, 0.0f, 8.0f, 8.0f}};
    RB_EXPECT_EQ_UINT(rb_tilemap_draw_layer(map, renderer, ground, &corner), 1);
    const rb_tilemap_draw_desc right = {.area = {40.0f, 0.0f, 4.0f, 4.0f}};
    RB_EXPECT_EQ_UINT(rb_tilemap_draw_layer(map, renderer, ground, &right), 1);
    /* Hidden in Tiled, of objects, or none: nothing. */
    RB_EXPECT_EQ_UINT(
        rb_tilemap_draw_layer(map, renderer, rb_tilemap_find_layer(map, RB_STRING("hidden")), NULL),
        0);
    RB_EXPECT_EQ_UINT(
        rb_tilemap_draw_layer(map, renderer, rb_tilemap_find_layer(map, RB_STRING("places")), NULL),
        0);
    RB_EXPECT_EQ_UINT(rb_tilemap_draw_layer(map, renderer, RB_TILEMAP_NONE, NULL), 0);
    rb_renderer_end_frame(renderer);
    rb_tilemap_destroy(map);
    rb_test_assets_close(&test);
}
