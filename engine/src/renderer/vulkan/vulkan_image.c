/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Layout changes and views of images.
 */
#include "renderer/vulkan/vulkan_image.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

static const VkImageSubresourceRange IMAGE_WHOLE = {
    .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
    .levelCount = 1,
    .layerCount = 1,
};

void rb_vk_image_transition(const rb_vk_device *device, VkCommandBuffer commands, VkImage image,
                            const rb_vk_image_transition_desc *desc) {
    RB_ASSERT(device != NULL && commands != VK_NULL_HANDLE && image != VK_NULL_HANDLE);
    RB_ASSERT(desc != NULL);
    VkImageMemoryBarrier2 barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = desc->src_stage,
        .srcAccessMask = desc->src_access,
        .dstStageMask = desc->dst_stage,
        .dstAccessMask = desc->dst_access,
        .oldLayout = desc->old_layout,
        .newLayout = desc->new_layout,
        /* The renderer has one queue: no ownership to hand over. */
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image,
        .subresourceRange = IMAGE_WHOLE,
    };
    VkDependencyInfo dependency = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &barrier,
    };
    device->vk.vkCmdPipelineBarrier2(commands, &dependency);
}

bool rb_vk_image_view_create(const rb_vk_device *device, VkImage image, VkFormat format,
                             const char *what, VkImageView *view) {
    RB_ASSERT(device != NULL && image != VK_NULL_HANDLE && what != NULL && view != NULL);
    /* Zeroed components are VK_COMPONENT_SWIZZLE_IDENTITY: channels as they are. */
    VkImageViewCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
        .image = image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = format,
        .subresourceRange = IMAGE_WHOLE,
    };
    VkResult result = device->vk.vkCreateImageView(device->handle, &info, NULL, view);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateImageView (%s) failed: %s", what, rb_vk_result_name(result));
        *view = VK_NULL_HANDLE;
        return false;
    }
    return true;
}
