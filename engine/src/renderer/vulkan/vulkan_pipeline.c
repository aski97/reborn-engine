/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Graphics pipelines: one fixed-function state; for each shape its shaders and
 * how they read its record.
 */
#include "renderer/vulkan/vulkan_pipeline.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>

#include <stddef.h>
#include <string.h>

/*
 * SPIR-V compiled at build time by glslc: each file is a brace-enclosed list of
 * 32-bit words, `{0x07230203, ...}`, generated into the build folder from
 * engine/src/renderer/vulkan/shaders/.
 */
static const u32 QUAD_VERTEX_SPIRV[] =
#include "quad.vert.inc"
    ;
static const u32 QUAD_FRAGMENT_SPIRV[] =
#include "quad.frag.inc"
    ;
static const u32 QUAD_EDGES_VERTEX_SPIRV[] =
#include "quad_edges.vert.inc"
    ;
static const u32 QUAD_EDGES_FRAGMENT_SPIRV[] =
#include "quad_edges.frag.inc"
    ;
static const u32 CIRCLE_VERTEX_SPIRV[] =
#include "circle.vert.inc"
    ;
static const u32 CIRCLE_FRAGMENT_SPIRV[] =
#include "circle.frag.inc"
    ;

/*
 * Where in a record each input of the vertex shader is, by its `location`. A
 * wrong one would draw garbage without any error: the offsets are taken from the
 * structs, the locations are to be kept as in the shaders.
 */
#define ATTRIBUTE(at, components, type, field)                                                     \
    {.location = (at), .format = (components), .offset = (u32)offsetof(type, field)}
#define F32X1 VK_FORMAT_R32_SFLOAT
#define F32X2 VK_FORMAT_R32G32_SFLOAT
#define F32X4 VK_FORMAT_R32G32B32A32_SFLOAT

/* shaders/quad.glsl */
static const VkVertexInputAttributeDescription QUAD_ATTRIBUTES[] = {
    ATTRIBUTE(0, F32X2, rb_renderer_quad, corners.origin),
    ATTRIBUTE(1, F32X2, rb_renderer_quad, corners.axis_x),
    ATTRIBUTE(2, F32X2, rb_renderer_quad, corners.axis_y),
    ATTRIBUTE(3, F32X4, rb_renderer_quad, source),
    ATTRIBUTE(4, F32X4, rb_renderer_quad, color),
};

/* shaders/quad.glsl, then shaders/quad_edges.vert */
static const VkVertexInputAttributeDescription EDGED_QUAD_ATTRIBUTES[] = {
    ATTRIBUTE(0, F32X2, rb_renderer_edged_quad, quad.corners.origin),
    ATTRIBUTE(1, F32X2, rb_renderer_edged_quad, quad.corners.axis_x),
    ATTRIBUTE(2, F32X2, rb_renderer_edged_quad, quad.corners.axis_y),
    ATTRIBUTE(3, F32X4, rb_renderer_edged_quad, quad.source),
    ATTRIBUTE(4, F32X4, rb_renderer_edged_quad, quad.color),
    ATTRIBUTE(5, F32X2, rb_renderer_edged_quad, edges.size),
    ATTRIBUTE(6, F32X2, rb_renderer_edged_quad, edges.corner_radius), /* and border_width */
    ATTRIBUTE(7, F32X4, rb_renderer_edged_quad, edges.border_color),
    ATTRIBUTE(8, F32X1, rb_renderer_edged_quad, pixel_size),
};
_Static_assert(offsetof(rb_sprite_edges, border_width) ==
                   offsetof(rb_sprite_edges, corner_radius) + sizeof(f32),
               "read as one pair");

/* shaders/circle.vert */
static const VkVertexInputAttributeDescription CIRCLE_ATTRIBUTES[] = {
    ATTRIBUTE(0, F32X2, rb_renderer_circle, shape.center),
    ATTRIBUTE(1, F32X2, rb_renderer_circle, shape.outer), /* and inner */
    ATTRIBUTE(2, F32X2, rb_renderer_circle, shape.middle),
    ATTRIBUTE(3, F32X2, rb_renderer_circle, shape.half_sweep),
    ATTRIBUTE(4, F32X1, rb_renderer_circle, shape.extent),
    ATTRIBUTE(5, F32X4, rb_renderer_circle, color),
};
_Static_assert(offsetof(rb_circle_shape, inner) == offsetof(rb_circle_shape, outer) + sizeof(f32),
               "read as one pair");

/* What tells a shape's pipeline from the others. */
typedef struct pipeline_shape {
    const char                              *name; /* for the log */
    const u32                               *vertex_code;
    usize                                    vertex_size; /* bytes */
    const u32                               *fragment_code;
    usize                                    fragment_size;
    const VkVertexInputAttributeDescription *attributes;
    u32                                      attribute_count;
    u32                                      record_size; /* bytes from one shape to the next */
} pipeline_shape;

static const pipeline_shape PIPELINE_SHAPES[RB_RENDERER_SHAPE_COUNT] = {
    [RB_RENDERER_SHAPE_QUAD] = {"quad", QUAD_VERTEX_SPIRV, sizeof(QUAD_VERTEX_SPIRV),
                                QUAD_FRAGMENT_SPIRV, sizeof(QUAD_FRAGMENT_SPIRV), QUAD_ATTRIBUTES,
                                RB_ARRAY_COUNT(QUAD_ATTRIBUTES), sizeof(rb_renderer_quad)},
    [RB_RENDERER_SHAPE_EDGED_QUAD] = {"quad edges", QUAD_EDGES_VERTEX_SPIRV,
                                      sizeof(QUAD_EDGES_VERTEX_SPIRV), QUAD_EDGES_FRAGMENT_SPIRV,
                                      sizeof(QUAD_EDGES_FRAGMENT_SPIRV), EDGED_QUAD_ATTRIBUTES,
                                      RB_ARRAY_COUNT(EDGED_QUAD_ATTRIBUTES),
                                      sizeof(rb_renderer_edged_quad)},
    [RB_RENDERER_SHAPE_CIRCLE] = {"circle", CIRCLE_VERTEX_SPIRV, sizeof(CIRCLE_VERTEX_SPIRV),
                                  CIRCLE_FRAGMENT_SPIRV, sizeof(CIRCLE_FRAGMENT_SPIRV),
                                  CIRCLE_ATTRIBUTES, RB_ARRAY_COUNT(CIRCLE_ATTRIBUTES),
                                  sizeof(rb_renderer_circle)},
};

/* Needed only while the pipeline is created: the driver compiles the code into the pipeline. */
static VkShaderModule pipeline_create_module(const rb_vk_device *device, const u32 *code,
                                             usize size, const char *name) {
    VkShaderModuleCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = size, /* bytes, not words */
        .pCode = code,
    };
    VkShaderModule module = VK_NULL_HANDLE;
    VkResult       result = device->vk.vkCreateShaderModule(device->handle, &info, NULL, &module);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateShaderModule (%s) failed: %s", name, rb_vk_result_name(result));
        return VK_NULL_HANDLE;
    }
    return module;
}

static bool pipeline_create_layout(rb_vk_pipelines *pipelines, const rb_vk_device *device,
                                   VkDescriptorSetLayout texture_layout) {
    /* The vertex shaders place the shapes; nothing after them needs the space. */
    VkPushConstantRange push = {
        .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
        .offset = 0,
        .size = RB_VK_VIEW_PUSH_SIZE,
    };
    VkPipelineLayoutCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        /* Set 0: the texture the quad's fragment shader samples; circles sample none. */
        .setLayoutCount = 1,
        .pSetLayouts = &texture_layout,
        .pushConstantRangeCount = 1,
        .pPushConstantRanges = &push,
    };
    VkResult result =
        device->vk.vkCreatePipelineLayout(device->handle, &info, NULL, &pipelines->layout);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreatePipelineLayout failed: %s", rb_vk_result_name(result));
        pipelines->layout = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

/*
 * One pipeline: the same fixed-function state for every shape (triangles from
 * gl_VertexIndex, premultiplied alpha, dynamic viewport and scissor); only the
 * shaders and the record they read differ.
 */
static bool pipeline_create_handle(const rb_vk_pipelines *pipelines, const rb_vk_device *device,
                                   const pipeline_shape *shape, VkShaderModule vertex,
                                   VkShaderModule fragment, VkPipeline *handle) {
    VkPipelineShaderStageCreateInfo stages[2] = {
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vertex,
            .pName = "main",
        },
        {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = fragment,
            .pName = "main",
        },
    };
    /*
     * The buffer holds a record per shape, not per vertex: the GPU moves to the
     * next one when it has drawn the shape's vertices (an instance), which the
     * vertex shader makes from gl_VertexIndex and the record.
     */
    VkVertexInputBindingDescription records = {
        .binding = 0,
        .stride = shape->record_size,
        .inputRate = VK_VERTEX_INPUT_RATE_INSTANCE,
    };
    VkPipelineVertexInputStateCreateInfo vertex_input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &records,
        .vertexAttributeDescriptionCount = shape->attribute_count,
        .pVertexAttributeDescriptions = shape->attributes,
    };
    VkPipelineInputAssemblyStateCreateInfo input_assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        /* Every 3 vertices make one triangle, none shared. */
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    /* Counts only: the rectangles are dynamic state. */
    VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    VkPipelineRasterizationStateCreateInfo rasterization = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        /* 2D has no back side: a triangle is drawn whichever way its vertices turn. */
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    /* No antialiasing: circles and quads with edges compute their own coverage. */
    VkPipelineMultisampleStateCreateInfo multisample = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    /*
     * Premultiplied alpha: new + old * (1 - a), the shaders giving colors
     * already multiplied by their alpha. The image's own alpha is not shown by
     * the window, so its blend only needs to be sane.
     */
    VkPipelineColorBlendAttachmentState blend_attachment = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blend_attachment,
    };
    /* The window and the space change: set among the commands, not by a new pipeline. */
    VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = RB_ARRAY_COUNT(dynamic_states),
        .pDynamicStates = dynamic_states,
    };
    /* Dynamic rendering: the formats replace a render pass. */
    VkPipelineRenderingCreateInfo rendering = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &pipelines->color_format,
    };
    VkGraphicsPipelineCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .pNext = &rendering,
        .stageCount = RB_ARRAY_COUNT(stages),
        .pStages = stages,
        .pVertexInputState = &vertex_input,
        .pInputAssemblyState = &input_assembly,
        .pViewportState = &viewport,
        .pRasterizationState = &rasterization,
        .pMultisampleState = &multisample,
        .pColorBlendState = &blend,
        .pDynamicState = &dynamic,
        .layout = pipelines->layout,
    };
    /* No pipeline cache: few pipelines, and desktop drivers usually keep one of their own. */
    VkResult result = device->vk.vkCreateGraphicsPipelines(device->handle, VK_NULL_HANDLE, 1, &info,
                                                           NULL, handle);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateGraphicsPipelines failed: %s", rb_vk_result_name(result));
        *handle = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

static bool pipeline_create(const rb_vk_pipelines *pipelines, const rb_vk_device *device,
                            const pipeline_shape *shape, VkPipeline *handle) {
    VkShaderModule vertex =
        pipeline_create_module(device, shape->vertex_code, shape->vertex_size, shape->name);
    VkShaderModule fragment =
        pipeline_create_module(device, shape->fragment_code, shape->fragment_size, shape->name);
    bool ok = vertex != VK_NULL_HANDLE && fragment != VK_NULL_HANDLE &&
              pipeline_create_handle(pipelines, device, shape, vertex, fragment, handle);
    if (fragment != VK_NULL_HANDLE) {
        device->vk.vkDestroyShaderModule(device->handle, fragment, NULL);
    }
    if (vertex != VK_NULL_HANDLE) {
        device->vk.vkDestroyShaderModule(device->handle, vertex, NULL);
    }
    return ok;
}

bool rb_vk_pipelines_init(rb_vk_pipelines *pipelines, const rb_vk_device *device,
                          VkFormat color_format, VkDescriptorSetLayout texture_layout) {
    RB_ASSERT(pipelines != NULL && device != NULL && device->handle != VK_NULL_HANDLE);
    RB_ASSERT(texture_layout != VK_NULL_HANDLE);
    memset(pipelines, 0, sizeof(*pipelines));
    pipelines->color_format = color_format;

    bool ok = pipeline_create_layout(pipelines, device, texture_layout);
    for (u32 i = 0; ok && i < RB_RENDERER_SHAPE_COUNT; ++i) {
        ok = pipeline_create(pipelines, device, &PIPELINE_SHAPES[i], &pipelines->shapes[i]);
    }
    if (!ok) {
        rb_vk_pipelines_deinit(pipelines, device);
    }
    return ok;
}

void rb_vk_pipelines_deinit(rb_vk_pipelines *pipelines, const rb_vk_device *device) {
    RB_ASSERT(pipelines != NULL && device != NULL);
    for (u32 i = 0; i < RB_RENDERER_SHAPE_COUNT; ++i) {
        if (pipelines->shapes[i] != VK_NULL_HANDLE) {
            device->vk.vkDestroyPipeline(device->handle, pipelines->shapes[i], NULL);
        }
    }
    if (pipelines->layout != VK_NULL_HANDLE) {
        device->vk.vkDestroyPipelineLayout(device->handle, pipelines->layout, NULL);
    }
    memset(pipelines, 0, sizeof(*pipelines));
}
