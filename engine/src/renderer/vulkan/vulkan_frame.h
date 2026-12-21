/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Frames in flight.
 *
 * While the GPU draws one frame, the CPU records the next: each frame being
 * recorded or drawn needs its own command buffer, memory for its shapes and
 * synchronization objects, so they come in RB_VK_FRAMES_IN_FLIGHT copies, used
 * in turn. The fence of a copy says when the GPU is done with it, so the CPU can
 * reuse it.
 */
#ifndef RB_RENDERER_VULKAN_VULKAN_FRAME_H
#define RB_RENDERER_VULKAN_VULKAN_FRAME_H

#include <reborn/core/defines.h>

#include "renderer/vulkan/vulkan_device.h"
#include "renderer/vulkan/vulkan_stream.h"

/* Enough for the CPU and the GPU to work at once: one more could add a frame of delay. */
#define RB_VK_FRAMES_IN_FLIGHT 2u

typedef struct rb_vk_frame {
    /* Reset whole at the start of the frame: it frees what the last use recorded. */
    VkCommandPool   command_pool;
    VkCommandBuffer commands; /* allocated from command_pool, freed with it */
    /* What the commands' draws read: the shapes. Reset with the pool. */
    rb_vk_stream shapes;
    /* Acquire signals it when the image is ready; the submit waits on it. */
    VkSemaphore image_acquired;
    /*
     * Signaled when the GPU has executed the frame's submit. Created signaled:
     * the first wait on a copy that was never submitted returns at once.
     */
    VkFence done;
} rb_vk_frame;

/* False (logged): *frame holds what was created, for rb_vk_frame_deinit. */
bool rb_vk_frame_init(rb_vk_frame *frame, const rb_vk_device *device);

/*
 * The GPU must be done with the frame (device idle, or its fence waited).
 * Zeroes *frame; VK_NULL_HANDLE members are skipped.
 */
void rb_vk_frame_deinit(rb_vk_frame *frame, const rb_vk_device *device);

#endif /* RB_RENDERER_VULKAN_VULKAN_FRAME_H */
