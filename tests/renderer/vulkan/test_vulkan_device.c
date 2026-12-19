/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * GPU ranking, and the names for logs. Pure: no GPU needed. Choosing a real
 * device needs a window, see test_vulkan_renderer.c.
 */
#include "rb_test.h"

#include "renderer/vulkan/vulkan_device.h"

RB_TEST(vulkan_device, discrete_before_integrated_before_virtual_before_cpu) {
    RB_EXPECT(rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) >
              rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU));
    RB_EXPECT(rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) >
              rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU));
    RB_EXPECT(rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) >
              rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_CPU));
    RB_EXPECT(rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_CPU) >
              rb_vk_device_type_rank(VK_PHYSICAL_DEVICE_TYPE_OTHER));
}

RB_TEST(vulkan_device, type_names) {
    RB_EXPECT_EQ_STR(rb_vk_device_type_name(VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU), "discrete");
    RB_EXPECT_EQ_STR(rb_vk_device_type_name(VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU), "integrated");
    RB_EXPECT_EQ_STR(rb_vk_device_type_name(VK_PHYSICAL_DEVICE_TYPE_CPU), "CPU");
    RB_EXPECT_EQ_STR(rb_vk_device_type_name(VK_PHYSICAL_DEVICE_TYPE_OTHER), "other");
}

/* What acquiring, presenting and creating a swapchain can fail with, besides the core's codes. */
RB_TEST(vulkan_device, result_names_cover_the_windows_errors) {
    RB_EXPECT_EQ_STR(rb_vk_result_name(VK_ERROR_DEVICE_LOST), "VK_ERROR_DEVICE_LOST");
    RB_EXPECT_EQ_STR(rb_vk_result_name(VK_ERROR_SURFACE_LOST_KHR), "VK_ERROR_SURFACE_LOST_KHR");
    RB_EXPECT_EQ_STR(rb_vk_result_name(VK_ERROR_NATIVE_WINDOW_IN_USE_KHR),
                     "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR");
    RB_EXPECT_EQ_STR(rb_vk_result_name(VK_ERROR_OUT_OF_DATE_KHR), "VK_ERROR_OUT_OF_DATE_KHR");
    RB_EXPECT_EQ_STR(rb_vk_result_name(VK_SUBOPTIMAL_KHR), "VK_SUBOPTIMAL_KHR");
}
