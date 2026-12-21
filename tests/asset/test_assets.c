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

#include "asset/assets_internal.h"
#include "audio/audio_internal.h"
#include "core/os/os_file.h"
#include "failing_allocator.h"
#include "wav_bytes.h"
#include "window_fixture.h"

#define TEST_IMAGE RB_STRING("images/rgba.png") /* 64x48 */
#define TEST_OTHER RB_STRING("images/palette4.png")

typedef struct assets_test {
    rb_test_window window;
    rb_audio      *audio;
    rb_assets     *assets;
} assets_test;

static void assets_test_close(assets_test *test) {
    rb_assets_shutdown(test->assets);
    rb_audio_shutdown(test->audio);
    rb_test_window_close(&test->window);
}

/* False leaves nothing open. */
static bool assets_test_open(assets_test *test, rb_allocator allocator) {
    *test = (assets_test){0};
    if (rb_test_window_open_renderer(&test->window, "null") == NULL) {
        return false;
    }
    test->audio = rb_audio_startup(rb_heap_allocator(),
                                   &(rb_audio_config){.backend = RB_STRING("null")}, NULL);
    if (test->audio != NULL) {
        test->assets = rb_assets_startup(allocator, test->window.renderer, test->audio);
    }
    if (test->assets == NULL) {
        assets_test_close(test);
        return false;
    }
    return true;
}

static u32 textures_alive(const assets_test *test) {
    return rb_renderer_get_info(test->window.renderer).texture_count;
}

/*
 * Where a sound the tests write goes, for the system. One left by a run that was
 * stopped is removed.
 */
static bool prepare_sound(const char *name, char *full, usize size) {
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

/* The only asset the tests do not find ready: 50 silent frames, stereo, at 48 kHz. */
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

RB_TEST(assets, an_image_asked_for_twice_is_one_texture) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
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
    assets_test_close(&test);
}

RB_TEST(assets, another_filter_is_another_texture) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    const rb_asset_texture_desc linear = {.filter = RB_TEXTURE_FILTER_LINEAR};
    rb_texture                  sharp = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_texture                  smooth = rb_assets_load_texture(test.assets, TEST_IMAGE, &linear);
    RB_EXPECT(smooth.id != 0 && smooth.id != sharp.id);
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, TEST_IMAGE, &linear).id, smooth.id);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 2);
    assets_test_close(&test);
}

RB_TEST(assets, a_sound_asked_for_twice_is_one_sound) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    char full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_sound("test_assets_twice.wav", full, sizeof(full)));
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
    RB_EXPECT_EQ_INT(info.kind, RB_ASSET_KIND_SOUND);
    RB_EXPECT_EQ_UINT(info.sound.id, first.id);
    RB_EXPECT_EQ_UINT(info.texture.id, 0);
    RB_EXPECT_EQ_UINT(info.bytes, 50 * 2 * sizeof(f32));
    assets_test_close(&test);
}

RB_TEST(assets, what_cannot_be_loaded_is_not_kept) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    usize before = rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks;
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, RB_STRING("images/missing.png"), NULL).id,
                      0);
    /* A file that is there, and is neither an image nor a sound. */
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, RB_STRING("città.txt"), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING("città.txt"), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING(""), NULL).id, 0);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, NULL, 0), 0);
    RB_EXPECT_EQ_UINT(rb_memory_get_stats(RB_MEMORY_TAG_ASSET).live_blocks, before);

    /* Asked again once it is there, it is loaded. */
    char full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_sound("test_assets_late.wav", full, sizeof(full)));
    RB_EXPECT_EQ_UINT(rb_assets_load_sound(test.assets, RB_STRING("test_assets_late.wav"), NULL).id,
                      0);
    RB_REQUIRE(write_sound(full));
    RB_EXPECT(rb_assets_load_sound(test.assets, RB_STRING("test_assets_late.wav"), NULL).id != 0);
    rb_os_file_remove(full);
    assets_test_close(&test);
}

/* Against the rules, but a zero handle for the rest of the run would be worse. */
RB_TEST(assets, a_texture_destroyed_by_hand_is_loaded_again) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    rb_texture first = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_texture_destroy(test.window.renderer, first);
    rb_asset_info infos[2];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 2), 1);
    RB_EXPECT_EQ_UINT(infos[0].bytes, 0);
    rb_texture again = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    RB_EXPECT(rb_texture_is_valid(test.window.renderer, again));
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 2), 1);
    RB_EXPECT_EQ_UINT(infos[0].texture.id, again.id);
    assets_test_close(&test);
}

/* Its file gone meanwhile, it stays in the table, and so do the ones after it. */
RB_TEST(assets, a_sound_destroyed_by_hand_is_loaded_again_when_it_can) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    rb_string path = RB_STRING("test_assets_by_hand.wav");
    char      full[RB_FILE_PATH_MAX];
    RB_REQUIRE(prepare_sound("test_assets_by_hand.wav", full, sizeof(full)));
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
    assets_test_close(&test);
}

/*
 * One image by as many paths as the table holds: nine bits, each written "./" or
 * ".//". Destroyed by hand, so the renderer always has room and only the table
 * can refuse.
 */
RB_TEST(assets, a_full_table_refuses_and_keeps_what_it_has) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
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
    assets_test_close(&test);
}

RB_TEST(assets, the_infos_tell_what_is_loaded) {
    assets_test test;
    RB_REQUIRE(assets_test_open(&test, rb_heap_allocator()));
    rb_texture first = rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_assets_load_texture(test.assets, TEST_OTHER,
                           &(rb_asset_texture_desc){.filter = RB_TEXTURE_FILTER_LINEAR});
    rb_assets_load_texture(test.assets, TEST_IMAGE, NULL);
    rb_asset_info infos[3];
    RB_REQUIRE_EQ_UINT(rb_assets_get_infos(test.assets, infos, 3), 2);
    RB_EXPECT_EQ_STR(infos[0].path, TEST_IMAGE);
    RB_EXPECT_EQ_INT(infos[0].kind, RB_ASSET_KIND_TEXTURE);
    RB_EXPECT_EQ_UINT(infos[0].texture.id, first.id);
    RB_EXPECT_EQ_INT(infos[0].filter, RB_TEXTURE_FILTER_NEAREST);
    RB_EXPECT_EQ_UINT(infos[0].sound.id, 0);
    RB_EXPECT_EQ_UINT(infos[0].bytes, 64 * 48 * 4);
    RB_EXPECT_EQ_UINT(infos[0].requests, 2);
    RB_EXPECT_EQ_STR(infos[1].path, TEST_OTHER);
    RB_EXPECT_EQ_INT(infos[1].filter, RB_TEXTURE_FILTER_LINEAR);
    RB_EXPECT_EQ_UINT(infos[1].requests, 1);
    RB_EXPECT_EQ_UINT(rb_assets_get_infos(test.assets, infos, 1), 1);
    assets_test_close(&test);
}

RB_TEST(assets, the_kinds_have_names) {
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_KIND_TEXTURE), "texture");
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_KIND_SOUND), "sound");
    RB_EXPECT_EQ_STR(rb_asset_kind_name(RB_ASSET_KIND_COUNT), "unknown");
}

/* The manager, then the copy of the path: each refused in turn. */
RB_TEST(assets, out_of_memory_leaves_nothing) {
    rb_failing_allocator failing;
    assets_test          test;
    rb_failing_allocator_init(&failing, rb_heap_allocator(), 1);
    RB_EXPECT(!assets_test_open(&test, rb_failing_allocator_get(&failing)));
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);

    rb_failing_allocator_init(&failing, rb_heap_allocator(), 2);
    RB_REQUIRE(assets_test_open(&test, rb_failing_allocator_get(&failing)));
    RB_EXPECT_EQ_UINT(rb_assets_load_texture(test.assets, TEST_IMAGE, NULL).id, 0);
    RB_EXPECT_EQ_UINT(textures_alive(&test), 0);
    RB_EXPECT(rb_assets_load_texture(test.assets, TEST_IMAGE, NULL).id != 0);
    assets_test_close(&test);
    RB_EXPECT_EQ_UINT(failing.live_bytes, 0);
}
