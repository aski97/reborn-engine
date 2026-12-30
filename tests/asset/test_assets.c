/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * The asset manager: a file asked for twice is loaded once, a failure leaves
 * nothing. On the null renderer and the null audio, with the tests' own assets.
 */
#include "rb_test.h"

#include <stdio.h>
#include <string.h>

#include <reborn/image/image.h>

#include "asset/assets_internal.h"
#include "assets_fixture.h"
#include "core/os/os_file.h"
#include "failing_allocator.h"
#include "wav_bytes.h"

#define TEST_IMAGE RB_STRING("images/rgba.png") /* 64x48 */
#define TEST_OTHER RB_STRING("images/palette4.png")

static u32 textures_alive(const rb_test_assets *test) {
    return rb_renderer_get_info(test->window.renderer).texture_count;
}

/*
 * Where a file the tests write goes, for the system. One left by a run that was
 * stopped is removed.
 */
static bool prepare_file(const char *name, char *full, usize size) {
    char      data[RB_FILE_PATH_MAX];
    rb_string root = rb_file_root_path(RB_FILE_ROOT_ASSETS, data, sizeof(data));
    if (root.data == NULL) {
        return false;
    }
    int length = snprintf(full, size, RB_STRING_FMT "%s", RB_STRING_ARG(root), name);
    if (length <= 0 || (usize)length >= size) {
        return false;
    }
    rb_os_file_remove(full);
    return true;
}

/* A sound, which the tests' assets do not have: 50 silent frames, stereo, at 48 kHz. */
static bool write_sound(const char *full) {
    u8    file[512];
    u8    data[200] = {0};
    usize bytes = rb_test_wav_build(file, sizeof(file),
                                    &(rb_test_wav_desc){.format = 1,
                                                        .channels = 2,
                                                        .rate = 48000,
                                                        .bits = 16,
                                                        .data = data,
                                                        .data_size = sizeof(data)});
    return bytes > 0 && rb_file_write(rb_string_from_cstr(full), file, bytes, NULL);
}

/* A font of cells of 4x5, a full block in each but the space's. */
static bool write_font(const char *full) {
    static u8 pixels[64 * 30 * 4];
    memset(pixels, 255, sizeof(pixels));
    for (u32 y = 0; y < 5; ++y) {
        memset(&pixels[(usize)y * 64 * 4], 0, 4 * 4);
    }
    rb_image image = {.width = 64, .height = 30, .pixels = pixels};
    return rb_image_write_png(&image, rb_string_from_cstr(full), rb_heap_allocator(), NULL);
}

RB_TEST(assets, an_image_asked_for_twice_is_one_texture) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    /* From another text with the same letters: the paths are compared, not where they are. */
    char       path[] = "images/rgba.png";
    rb_texture first = rb_assets_load_texture(test.assets, rb_string_from_cstr(path), NULL);
    memset(path, 'x', sizeof(path) - 1);
    rb_texture again = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_texture other = rb_assets_load_texture(test.assets, TEST_OTHER, NULL);
    RB_EXPECT(rb_texture_is_valid(test.window.renderer, first));
    RB_EXPECT_EQ_UINT(again.id, first.id);
    RB_EXPECT(other.id != 0 && other.id != first.id);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 2);
    rb_test_assets_close(&test);
}

RB_TEST(assets, another_filter_is_another_texture) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    const rb_asset_texture_desc linear = {.filter = RB_TEXTURE_FILTER_LINEAR};
    rb_texture                  sharp = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_texture                  smooth = rb_assets_load_texture(test.assets, TEST_IMAGE, &linear);
    RB_EXPECT(smooth.id != 0 && smooth.id != sharp.id);
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, TEST_IMAGE, &linear).id, smooth.id);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 2);
    rb_test_assets_close(&test);
}

RB_TEST(assets, a_sound_asked_for_twice_is_one_sound) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    char full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_file("test_assets_twice.wav", full, sizeof(full)));
    RB_REQUIRE(write_sound(full));
    rb_string path = RB_STRING("test_assets_twice.wav");
    rb_sound  first = rb_assets_load_sound(test.assets, path, NULL);
    /* Without its file: the second request does not read it. */
    rb_os_file_remove(full);
    rb_sound again = rb_assets_load_sound(test.assets, path, NULL);
    RB_EXPECT(rb_sound_is_valid(test.audio, first));
    RB_EXPECT_EQ_UINT(again.id, first.id);
    RB_EXPECT_EQ_UINT(rb_audio_get_stats(test.audio).sounds, 1);
    rb_asset_info info;
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, &info, 1), 1);
    RB_EXPECT_EQ_INT(info.kind, RB_ASSET_SOUND);
    RB_EXPECT_EQ_UINT(info.sound.id, first.id);
    RB_EXPECT_EQ_UINT(info.texture.id, 0);
    RB_EXPECT_EQ_UINT(info.bytes, 50 * 2 * sizeof(f32));
    rb_test_assets_close(&test);
}

RB_TEST(assets, a_font_asked_for_twice_is_one_font) {
    rb_test_assets test;
    usize          assets = rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    usize before = rb_memory_get_stats(RB_MEMORY_TAG_TEXT).live_blocks;
    usize images = rb_memory_get_stats(RB_MEMORY_TAG_IMAGE).live_blocks;
    char  full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_file("test_assets_font.png", full, sizeof(full)));
    RB_REQUIRE(write_font(full));
    const rb_string          path = RB_STRING("test_assets_font.png");
    const rb_asset_font_desc spaced = {
        .baseline = 4, .space_width = 2, .spacing = 1, .line_gap = 3};
    const rb_font *first = rb_assets_load_font(test.assets, path, &spaced);
    RB_REQUIRE(first != NULL);
    RB_EXPECT(rb_assets_load_font(test.assets, path, &spaced) == first);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 1);

    /* The description reaches the font. */
    rb_font_metrics metrics = rb_font_get_metrics(first);
    RB_EXPECT_NEAR(metrics.ascent, 4.0, 0.0);
    RB_EXPECT_NEAR(metrics.descent, 1.0, 0.0);
    RB_EXPECT_NEAR(metrics.line_gap, 3.0, 0.0);
    RB_EXPECT_NEAR(rb_font_get_glyph(first, 'A').advance, 5.0, 0.0);
    RB_EXPECT_NEAR(rb_font_get_glyph(first, ' ').advance, 3.0, 0.0);

    /* Any field another: another font. As an image, the same file is a texture beside them. */
    rb_asset_font_desc others[] = {spaced, spaced, spaced, spaced};
    others[0].baseline = 5;
    others[1].space_width = 0;
    others[2].spacing = 0;
    others[3].line_gap = 0;
    for (u32 i = 0; i < RB_ARRAY_COUNT(others); ++i) {
        const rb_font *other = rb_assets_load_font(test.assets, path, &others[i]);
        RB_EXPECT(other != NULL && other != first);
    }
    RB_EXPECT(rb_assets_load_font(test.assets, path, NULL) != NULL);
    /* The characters are compared, and copied: the caller's go. */
    char               characters[] = RB_FONT_ASCII;
    rb_asset_font_desc listed = spaced;
    listed.characters = (rb_string){characters, sizeof(characters) - 1};
    characters[0] = '\t'; /* in place of the space */
    const rb_font *other = rb_assets_load_font(test.assets, path, &listed);
    RB_REQUIRE(other != NULL && other != first);
    RB_EXPECT_NEAR(rb_font_get_glyph(other, ' ').advance, 5.0, 0.0); /* not listed: missing */
    characters[0] = '\r';
    const rb_font *another = rb_assets_load_font(test.assets, path, &listed);
    RB_EXPECT(another != NULL && another != other);
    characters[0] = '\t';
    RB_EXPECT(rb_assets_load_font(test.assets, path, &listed) == other);
    RB_EXPECT(rb_assets_load_texture(test.assets, path, NULL).id != 0);
    rb_os_file_remove(full);

    rb_asset_info infos[9];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 9), 9);
    RB_EXPECT_EQ_INT(infos[0].kind, RB_ASSET_FONT);
    RB_EXPECT(infos[0].font == first);
    RB_EXPECT_EQ_UINT(infos[0].texture.id, 0);
    RB_EXPECT_EQ_UINT(infos[0].sound.id, 0);
    RB_EXPECT_EQ_UINT(infos[0].requests, 2);
    rb_vec2 atlas = rb_texture_get_size(test.window.renderer, rb_font_get_atlas(first));
    RB_EXPECT(atlas.x > 0.0f && atlas.y > 0.0f);
    RB_EXPECT_EQ_UINT(infos[0].bytes, (u64)atlas.x * (u64)atlas.y * 4);
    RB_EXPECT(infos[8].font == NULL);
    /* What the files were read into is not kept. */
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_IMAGE).live_blocks, images);
    rb_test_assets_close(&test);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_TEXT).live_blocks, before);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks, assets);
}

RB_TEST(assets, what_cannot_be_loaded_is_not_kept) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    usize before = rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks;
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, RB_STRING("images/missing.png"), NULL).id,
                      0);
    /* A file that is there, and is neither an image nor a sound. */
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, RB_STRING("città.txt"), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING("città.txt"), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING(""), NULL).id, 0);
    RB_EXPECT(rb_assets_load_font(test.assets, RB_STRING("images/missing.png"), NULL) == NULL);
    /* An image, but not of a font. */
    RB_EXPECT(rb_assets_load_font(test.assets, TEST_IMAGE, NULL) == NULL);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, NULL, 0), 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks, before);

    /* Asked again once it is there, it is loaded. */
    char full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_file("test_assets_late.wav", full, sizeof(full)));
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING("test_assets_late.wav"), NULL).id,
                      0);
    RB_REQUIRE(write_sound(full));
    RB_EXPECT(rb_assets_load_sound(test.assets, RB_STRING("test_assets_late.wav"), NULL).id != 0);
    rb_os_file_remove(full);
    rb_test_assets_close(&test);
}

/* Against the rules, but a zero handle for the rest of the run would be worse. */
RB_TEST(assets, a_texture_destroyed_by_hand_is_loaded_again) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    rb_texture first = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_texture_destroy(test.window.renderer, first);
    rb_asset_info infos[2];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 2), 1);
    RB_EXPECT_EQ_UINT(infos[0].bytes, 0);
    rb_texture again = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    RB_EXPECT(rb_texture_is_valid(test.window.renderer, again));
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 2), 1);
    RB_EXPECT_EQ_UINT(infos[0].texture.id, again.id);
    rb_test_assets_close(&test);
}

/* Its file gone meanwhile, it stays in the table, and so do the ones after it. */
RB_TEST(assets, a_sound_destroyed_by_hand_is_loaded_again_when_it_can) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    rb_string path = RB_STRING("test_assets_by_hand.wav");
    char      full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_file("test_assets_by_hand.wav", full, sizeof(full)));
    RB_REQUIRE(write_sound(full));
    rb_sound_destroy(test.audio, rb_assets_load_sound(test.assets, path, NULL));
    rb_texture after = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);

    rb_os_file_remove(full);
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, path, NULL).id, 0);
    rb_asset_info infos[3];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 3), 2);
    RB_EXPECT_EQ_STR(infos[0].path, path);
    RB_EXPECT_EQ_UINT(infos[0].requests, 1);
    RB_EXPECT_EQ_UINT(infos[1].texture.id, after.id);

    RB_REQUIRE(write_sound(full));
    RB_EXPECT(rb_sound_is_valid(test.audio, rb_assets_load_sound(test.assets, path, NULL)));
    rb_os_file_remove(full);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, infos, 3), 2);
    rb_test_assets_close(&test);
}

/*
 * One image by as many paths as the table holds: nine bits, each written "./" or
 * ".//". Destroyed by hand, so the renderer always has room and only the table
 * can refuse.
 */
RB_TEST(assets, a_full_table_refuses_and_keeps_what_it_has) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    for (u32 i = 0; i < RB_ASSETS_MAX_COUNT; ++i) {
        char  path[64] = "images/";
        usize length = strlen(path);
        for (u32 value = i, bit = 0; bit < 9; ++bit, value >>= 1) {
            length += (usize)snprintf(path + length, sizeof(path) - length, "%s",
                                      (value & 1u) != 0 ? ".//" : "./");
        }
        snprintf(path + length, sizeof(path) - length, "palette4.png");
        rb_texture texture = rb_assets_load_texture(test.assets, rb_string_from_cstr(path), NULL);
        RB_REQUIRE(texture.id != 0);
        rb_texture_destroy(test.window.renderer, texture);
    }
    static rb_asset_info infos[RB_ASSETS_MAX_COUNT];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, RB_ASSETS_MAX_COUNT),
                       RB_ASSETS_MAX_COUNT);
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, TEST_IMAGE, NULL).id, 0);
    /* What it has can still be asked for. */
    RB_EXPECT(rb_assets_load_texture(test.assets, infos[0].path, NULL).id != 0);
    rb_test_assets_close(&test);
}

RB_TEST(assets, the_infos_tell_what_is_loaded) {
    rb_test_assets test;
    RB_REQUIRE(rb_test_assets_open(&test, rb_heap_allocator()));
    rb_texture first = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_assets_load_texture(test.assets, TEST_OTHER,
                           &(rb_asset_texture_desc){.filter = RB_TEXTURE_FILTER_LINEAR});
    rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_asset_info infos[3];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 3), 2);
    RB_EXPECT_EQ_STR(infos[0].path, TEST_IMAGE);
    RB_EXPECT_EQ_INT(infos[0].kind, RB_ASSET_TEXTURE);
    RB_EXPECT_EQ_UINT(infos[0].texture.id, first.id);
    RB_EXPECT_EQ_INT(infos[0].filter, RB_TEXTURE_FILTER_NEAREST);
    RB_EXPECT_EQ_UINT(infos[0].sound.id, 0);
    RB_EXPECT_EQ_UINT(infos[0].bytes, 64 * 48 * 4);
    RB_EXPECT_EQ_UINT(infos[0].requests, 2);
    RB_EXPECT_EQ_STR(infos[1].path, TEST_OTHER);
    RB_EXPECT_EQ_INT(infos[1].filter, RB_TEXTURE_FILTER_LINEAR);
    RB_EXPECT_EQ_UINT(infos[1].requests, 1);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, infos, 1), 1);
    rb_test_assets_close(&test);
}

RB_TEST(assets, the_kinds_have_names) {
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_TEXTURE), "texture");
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_SOUND), "sound");
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_FONT), "font");
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_COUNT), "unknown");
}

/* The manager, then the copy of the path, then of a font's characters: each refused in turn. */
RB_TEST(assets, out_of_memory_leaves_nothing) {
    rb_failing_allocator failing;
    rb_test_assets       test;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    RB_EXPECT(!rb_test_assets_open(&test, rb_failing_allocator_get(&failing)));
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);

    rb_failing_allocator_init(&failing, rb_heap_allocator(), 2);
    RB_REQUIRE(rb_test_assets_open(&test, rb_failing_allocator_get(&failing)));
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, TEST_IMAGE, NULL).id, 0);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 0);
    RB_EXPECT(rb_assets_load_texture(test.assets, TEST_IMAGE, NULL).id != 0);
    rb_test_assets_close(&test);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);

    rb_failing_allocator_init(&failing, rb_heap_allocator(), 3);
    RB_REQUIRE(rb_test_assets_open(&test, rb_failing_allocator_get(&failing)));
    RB_EXPECT(rb_assets_load_font(test.assets, TEST_IMAGE,
                                  &(rb_asset_font_desc){.characters = RB_STRING("0123")}) == NULL);
    RB_EXPECT_EQ_UINT(failing.failure_count, 1);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, NULL, 0), 0);
    rb_test_assets_close(&test);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
}
