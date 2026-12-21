/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * A frame's memory, in blocks: one that is full stays where it is, since draws
 * already recorded read from it, and the writes go on in the next.
 */
#include "renderer/vulkan/vulkan_stream.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <string.h>

void rb_vk_stream_deinit(rb_vk_stream *stream, const rb_vk_device *device) {
    RB_ASSERT(stream != NULL && device != NULL);
    for (u32 i = 0; i < stream->block_count; ++i) {
        rb_vk_buffer_unmap(&stream->blocks[i], device);
        rb_vk_buffer_deinit(&stream->blocks[i], device);
    }
    memset(stream, 0, sizeof(*stream));
}

void rb_vk_stream_reset(rb_vk_stream *stream) {
    RB_ASSERT(stream != NULL);
    stream->current = 0;
    stream->used = 0;
}

static bool stream_add_block(rb_vk_stream *stream, const rb_vk_device *device) {
    u32 index = stream->block_count;
    if (index == RB_VK_STREAM_MAX_BLOCKS) {
        RB_LOG_ERROR("A frame draws more than its memory holds (%u blocks)", index);
        return false;
    }
    VkDeviceSize  size = (VkDeviceSize)RB_VK_STREAM_BLOCK_SIZE << index;
    rb_vk_buffer *block = &stream->blocks[index];
    if (!rb_vk_buffer_init_host(block, device, size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT)) {
        return false;
    }
    /* Mapped for good: the GPU may read a part while the CPU writes another. */
    stream->mapped[index] = rb_vk_buffer_map(block, device);
    if (stream->mapped[index] == NULL) {
        rb_vk_buffer_deinit(block, device);
        return false;
    }
    ++stream->block_count;
    RB_LOG_DEBUG("Frame memory: block %u, %llu KiB", index, (unsigned long long)(size >> 10));
    return true;
}

bool rb_vk_stream_write(rb_vk_stream *stream, const rb_vk_device *device, const void *data,
                        VkDeviceSize size, VkBuffer *buffer, VkDeviceSize *offset) {
    RB_ASSERT(stream != NULL && device != NULL && data != NULL);
    RB_ASSERT(buffer != NULL && offset != NULL);
    /* The vertex input reads f32 at addresses that are multiples of their size. */
    RB_ASSERT(size > 0 && size <= RB_VK_STREAM_BLOCK_SIZE && size % sizeof(f32) == 0);
    u32          current = stream->current;
    VkDeviceSize used = stream->used;
    if (current < stream->block_count && size > stream->blocks[current].size - used) {
        ++current;
        used = 0;
    }
    if (current == stream->block_count && !stream_add_block(stream, device)) {
        return false;
    }
    memcpy(stream->mapped[current] + used, data, (usize)size);
    *buffer = stream->blocks[current].handle;
    *offset = used;
    stream->current = current;
    stream->used = used + size;
    return true;
}
