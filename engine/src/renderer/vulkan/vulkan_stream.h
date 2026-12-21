/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Memory the CPU fills while it records a frame and the GPU reads when it draws
 * it: the shapes of the batches, one after the other.
 *
 *   rb_vk_stream_reset(&stream);   // the GPU is done with the frame that filled it
 *   rb_vk_stream_write(&stream, device, records, size, &buffer, &offset);
 *   ... draws that read `buffer` from `offset` on ...
 *
 * One per frame in flight: the GPU still reads one frame's while the CPU writes
 * the next one's.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_STREAM_H
#define RB_RENDERER_VULKAN_VULKAN_STREAM_H

#include <reborn/core/defines.h>

#include "renderer/vulkan/vulkan_memory.h"

/* The first block's size, and the most a write may take. */
#define RB_VK_STREAM_BLOCK_SIZE (256u * 1024u)
/* Each block is twice the one before: together 1 GiB, which no frame gets near. */
#define RB_VK_STREAM_MAX_BLOCKS 12u

/* Zeroed: empty and ready. A block is made when a write first needs it, and stays. */
typedef struct rb_vk_stream {
    rb_vk_buffer blocks[RB_VK_STREAM_MAX_BLOCKS];
    u8          *mapped[RB_VK_STREAM_MAX_BLOCKS]; /* their memory, as the CPU sees it */
    u32          block_count;
    u32          current; /* the block being filled */
    VkDeviceSize used;    /* bytes of it */
} rb_vk_stream;

/* The GPU must be done with it. Zeroes *stream; a zeroed stream is ignored. */
void rb_vk_stream_deinit(rb_vk_stream *stream, const rb_vk_device *device);

/* Starts from the beginning again, on the same blocks. The GPU must be done with what is there. */
void rb_vk_stream_reset(rb_vk_stream *stream);

/*
 * Copies `size` bytes (a multiple of 4, RB_VK_STREAM_BLOCK_SIZE at most) where the
 * vertex input can read them: in `*buffer`, from `*offset` on. The GPU sees them
 * in what is submitted afterwards. False (logged) when there is no memory left:
 * nothing changes.
 */
bool rb_vk_stream_write(rb_vk_stream *stream, const rb_vk_device *device, const void *data,
                        VkDeviceSize size, VkBuffer *buffer, VkDeviceSize *offset);

#endif /* RB_RENDERER_VULKAN_VULKAN_STREAM_H */
