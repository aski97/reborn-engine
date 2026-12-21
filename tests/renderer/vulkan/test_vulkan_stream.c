/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/* A frame's memory: where the writes land, on the device of a renderer that draws nothing. */
#include "rb_test.h"

#include <string.h>

#include "renderer/renderer_state.h"
#include "renderer/vulkan/vulkan_renderer.h"
#include "window_fixture.h"

static const f32 DATA[RB_VK_STREAM_BLOCK_SIZE / sizeof(f32)] = {1.0f, 2.0f, 3.0f};

RB_TEST(vulkan_stream, writes_follow_one_another_and_move_to_a_larger_block) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    const rb_vk_device *device = &((rb_vk_renderer *)renderer->backend_state)->device;
    rb_vk_stream        stream = {0};
    VkBuffer            first, buffer;
    VkDeviceSize        offset;
    RB_REQUIRE(rb_vk_stream_write(&stream, device, DATA, 12, &first, &offset));
    RB_EXPECT_EQ_UINT(offset, 0);
    RB_REQUIRE(rb_vk_stream_write(&stream, device, DATA, 8, &buffer, &offset));
    RB_EXPECT(buffer == first);
    RB_EXPECT_EQ_UINT(offset, 12);
    RB_EXPECT(memcmp(stream.mapped[0], DATA, 12) == 0);
    RB_EXPECT(memcmp(stream.mapped[0] + 12, DATA, 8) == 0);

    /* It does not fit in what is left: whole in the next, what is written stays. */
    RB_REQUIRE(
        rb_vk_stream_write(&stream, device, DATA, RB_VK_STREAM_BLOCK_SIZE, &buffer, &offset));
    RB_EXPECT(buffer != first);
    RB_EXPECT_EQ_UINT(offset, 0);
    RB_EXPECT_EQ_UINT(stream.block_count, 2);
    RB_EXPECT_EQ_UINT(stream.blocks[1].size, 2 * RB_VK_STREAM_BLOCK_SIZE);
    RB_EXPECT(memcmp(stream.mapped[0], DATA, 12) == 0);
    /* The second holds another as large. */
    RB_REQUIRE(
        rb_vk_stream_write(&stream, device, DATA, RB_VK_STREAM_BLOCK_SIZE, &buffer, &offset));
    RB_EXPECT_EQ_UINT(offset, RB_VK_STREAM_BLOCK_SIZE);
    RB_EXPECT_EQ_UINT(stream.block_count, 2);

    rb_vk_stream_deinit(&stream, device);
    RB_EXPECT_EQ_UINT(stream.block_count, 0);
    rb_test_window_close(&test);
}

RB_TEST(vulkan_stream, a_reset_writes_the_same_blocks_again) {
    rb_test_window test;
    rb_renderer   *renderer = rb_test_window_open_renderer(&test, "vulkan");
    RB_REQUIRE(renderer != NULL);
    const rb_vk_device *device = &((rb_vk_renderer *)renderer->backend_state)->device;
    rb_vk_stream        stream = {0};
    VkBuffer            first, buffer;
    VkDeviceSize        offset;
    for (u32 pass = 0; pass < 2; ++pass) {
        rb_vk_stream_reset(&stream);
        RB_REQUIRE(rb_vk_stream_write(&stream, device, DATA, 4, &buffer, &offset));
        RB_EXPECT(pass == 0 || buffer == first);
        RB_EXPECT_EQ_UINT(offset, 0);
        first = buffer;
        RB_REQUIRE(
            rb_vk_stream_write(&stream, device, DATA, RB_VK_STREAM_BLOCK_SIZE, &buffer, &offset));
        RB_EXPECT_EQ_UINT(stream.block_count, 2);
    }
    rb_vk_stream_deinit(&stream, device);
    rb_test_window_close(&test);
}
