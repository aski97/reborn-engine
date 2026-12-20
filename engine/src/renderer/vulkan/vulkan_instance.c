/*
 * SPDX-FileCopyrightText: 2026 Vittorio Belardo
 * SPDX-License-Identifier: MIT
 */

/*
 * Vulkan instance: what is installed is checked first, then enabled.
 */
#include "renderer/vulkan/vulkan_instance.h"

#include <reborn/core/assert.h>
#include <reborn/core/log.h>
#include <reborn/core/version.h>

#include <string.h>

/* ============================================================================
 * What the installation offers
 *
 * Both queries follow Vulkan's two-call pattern: ask for the count, allocate,
 * ask again for the items. False only when the list cannot be read (no
 * memory, logged); `*found` says whether `name` is in it.
 * ========================================================================== */

static bool instance_has_layer(const rb_vk_loader *loader, rb_allocator allocator, const char *name,
                               bool *found) {
    *found = false;
    u32      count = 0;
    VkResult result = loader->global.vkEnumerateInstanceLayerProperties(&count, NULL);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkEnumerateInstanceLayerProperties failed: %s", rb_vk_result_name(result));
        return false;
    }
    if (count == 0) {
        return true;
    }
    VkLayerProperties *layers =
        RB_ALLOC_ARRAY(allocator, VkLayerProperties, count, RB_MEMORY_TAG_RENDERER);
    if (layers == NULL) {
        return false;
    }
    /* Fewer if a layer was uninstalled in between; VK_INCOMPLETE if one was installed. */
    u32 listed = count;
    result = loader->global.vkEnumerateInstanceLayerProperties(&listed, layers);
    bool ok = result == VK_SUCCESS || result == VK_INCOMPLETE;
    if (!ok) {
        RB_LOG_ERROR("vkEnumerateInstanceLayerProperties failed: %s", rb_vk_result_name(result));
    }
    for (u32 i = 0; ok && i < listed; ++i) {
        if (strcmp(layers[i].layerName, name) == 0) {
            *found = true;
            break;
        }
    }
    RB_FREE_ARRAY(allocator, layers, VkLayerProperties, count, RB_MEMORY_TAG_RENDERER);
    return ok;
}

/*
 * Extensions of `layer`; with NULL those of the loader and of the implicit
 * layers, not those of optional layers.
 */
static bool instance_has_extension(const rb_vk_loader *loader, rb_allocator allocator,
                                   const char *layer, const char *name, bool *found) {
    *found = false;
    u32      count = 0;
    VkResult result = loader->global.vkEnumerateInstanceExtensionProperties(layer, &count, NULL);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkEnumerateInstanceExtensionProperties failed: %s",
                     rb_vk_result_name(result));
        return false;
    }
    if (count == 0) {
        return true;
    }
    VkExtensionProperties *extensions =
        RB_ALLOC_ARRAY(allocator, VkExtensionProperties, count, RB_MEMORY_TAG_RENDERER);
    if (extensions == NULL) {
        return false;
    }
    u32 listed = count;
    result = loader->global.vkEnumerateInstanceExtensionProperties(layer, &listed, extensions);
    bool ok = result == VK_SUCCESS || result == VK_INCOMPLETE;
    if (!ok) {
        RB_LOG_ERROR("vkEnumerateInstanceExtensionProperties failed: %s",
                     rb_vk_result_name(result));
    }
    for (u32 i = 0; ok && i < listed; ++i) {
        if (strcmp(extensions[i].extensionName, name) == 0) {
            *found = true;
            break;
        }
    }
    RB_FREE_ARRAY(allocator, extensions, VkExtensionProperties, count, RB_MEMORY_TAG_RENDERER);
    return ok;
}

/* What of validation is installed. */
typedef struct instance_validation {
    bool available;
    bool barriers; /* the layer can look for missing barriers */
} instance_validation;

/*
 * Whether validation can run: the layer checks, VK_EXT_debug_utils delivers
 * its messages to us. Without the extension the layer would print to stdout,
 * outside the log and the counters. False only when a list cannot be read.
 */
static bool instance_validation_find(const rb_vk_loader *loader, rb_allocator allocator,
                                     instance_validation *validation) {
    *validation = (instance_validation){0};
    bool has_layer;
    bool has_extension;
    if (!instance_has_layer(loader, allocator, RB_VK_VALIDATION_LAYER, &has_layer) ||
        !instance_has_extension(loader, allocator, NULL, VK_EXT_DEBUG_UTILS_EXTENSION_NAME,
                                &has_extension)) {
        return false;
    }
    if (!has_layer) {
        RB_LOG_WARN("Vulkan validation requested but " RB_VK_VALIDATION_LAYER
                    " is not installed (Vulkan SDK, vulkan-validationlayers): running without");
    } else if (!has_extension) {
        RB_LOG_WARN("Vulkan validation requested but " VK_EXT_DEBUG_UTILS_EXTENSION_NAME
                    " is missing: running without");
    }
    validation->available = has_layer && has_extension;
    if (!validation->available) {
        return true;
    }
    if (!instance_has_extension(loader, allocator, RB_VK_VALIDATION_LAYER,
                                VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME, &validation->barriers)) {
        return false;
    }
    if (!validation->barriers) {
        RB_LOG_WARN("Vulkan validation will not see missing barriers: the installed layer "
                    "lacks " VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }
    return true;
}

/*
 * Whether the instance can present: VK_KHR_surface for the common surface
 * functions, `extension` for the OS. Unlike validation there is nothing to fall
 * back to, so a missing one is an error. False when an extension is missing or
 * the list cannot be read (logged).
 */
static bool instance_surface_available(const rb_vk_loader *loader, rb_allocator allocator,
                                       const char *extension) {
    const char *names[] = {VK_KHR_SURFACE_EXTENSION_NAME, extension};
    for (usize i = 0; i < RB_ARRAY_COUNT(names); ++i) {
        bool found;
        if (!instance_has_extension(loader, allocator, NULL, names[i], &found)) {
            return false;
        }
        if (!found) {
            RB_LOG_ERROR("Vulkan cannot present to a window: %s is missing (update the GPU "
                         "driver)",
                         names[i]);
            return false;
        }
    }
    return true;
}

/* ============================================================================
 * Creation and destruction
 * ========================================================================== */

/* After vkCreateInstance: the instance table, then the messenger. False (logged) on failure. */
static bool instance_finish(rb_vk_instance *instance, const rb_vk_loader *loader, bool surface,
                            bool validation, rb_vk_debug *debug) {
    bool complete = true;
#define INSTANCE_LOAD_FUNCTION(fn)                                                                 \
    instance->vk.fn = (PFN_##fn)loader->vkGetInstanceProcAddr(instance->handle, #fn);              \
    if (instance->vk.fn == NULL) {                                                                 \
        RB_LOG_ERROR("Vulkan instance lacks " #fn);                                                \
        complete = false;                                                                          \
    }
    RB_VK_INSTANCE_FUNCTIONS(INSTANCE_LOAD_FUNCTION)
    if (surface) {
        RB_VK_SURFACE_FUNCTIONS(INSTANCE_LOAD_FUNCTION)
    }
    if (validation) {
        RB_VK_DEBUG_UTILS_FUNCTIONS(INSTANCE_LOAD_FUNCTION)
    }
#undef INSTANCE_LOAD_FUNCTION
    if (!complete) {
        return false;
    }
    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT info = rb_vk_debug_messenger_info(debug);
        VkResult result = instance->vk.vkCreateDebugUtilsMessengerEXT(instance->handle, &info, NULL,
                                                                      &instance->messenger);
        if (result != VK_SUCCESS) {
            RB_LOG_ERROR("vkCreateDebugUtilsMessengerEXT failed: %s", rb_vk_result_name(result));
            instance->messenger = VK_NULL_HANDLE;
            return false;
        }
    }
    return true;
}

bool rb_vk_instance_init(rb_vk_instance *instance, const rb_vk_loader *loader,
                         rb_allocator allocator, const char *surface_extension, bool validation,
                         rb_vk_debug *debug) {
    RB_ASSERT(instance != NULL && loader != NULL && debug != NULL);
    memset(instance, 0, sizeof(*instance));
    debug->stats.enabled = false;

    u32 version = rb_vk_loader_get_instance_version(loader);
    if (version < VK_API_VERSION_1_3) {
        RB_LOG_ERROR("Vulkan 1.3 is required, the installed loader offers %u.%u: update the GPU "
                     "driver",
                     VK_API_VERSION_MAJOR(version), VK_API_VERSION_MINOR(version));
        return false;
    }

    if (surface_extension != NULL &&
        !instance_surface_available(loader, allocator, surface_extension)) {
        return false;
    }

    /* Requested, and installed. */
    instance_validation use = {0};
    if (validation && !instance_validation_find(loader, allocator, &use)) {
        return false;
    }

    /* Drivers may tune themselves for the engines they know. */
    VkApplicationInfo app_info = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pEngineName = "Reborn",
        .engineVersion =
            VK_MAKE_API_VERSION(0, RB_VERSION_MAJOR, RB_VERSION_MINOR, RB_VERSION_PATCH),
        /* The highest version the engine uses: device functions above it must not be called. */
        .apiVersion = VK_API_VERSION_1_3,
    };
    const char *layers[] = {RB_VK_VALIDATION_LAYER};
    const char *extensions[4];
    u32         extension_count = 0;
    if (surface_extension != NULL) {
        extensions[extension_count++] = VK_KHR_SURFACE_EXTENSION_NAME;
        extensions[extension_count++] = surface_extension;
    }
    if (use.available) {
        extensions[extension_count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    }
    if (use.barriers) {
        extensions[extension_count++] = VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME;
    }
    /*
     * The messenger needs an instance to exist; chained here, the same callback
     * also checks vkCreateInstance and vkDestroyInstance themselves.
     */
    VkDebugUtilsMessengerCreateInfoEXT messenger_info = rb_vk_debug_messenger_info(debug);
    /*
     * The layer looks for missing barriers only when asked: two accesses to the
     * same memory that nothing keeps in order, right on the GPUs that happen to
     * run them so and wrong now and then on the others. Asked through the older
     * of the two extensions that can: the headers of every Vulkan 1.3 have it.
     */
    const VkValidationFeatureEnableEXT barriers =
        VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT features_info = {
        .sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT,
        .enabledValidationFeatureCount = 1,
        .pEnabledValidationFeatures = &barriers,
    };
    if (use.barriers) {
        messenger_info.pNext = &features_info;
    }
    VkInstanceCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pNext = use.available ? &messenger_info : NULL,
        .pApplicationInfo = &app_info,
        .enabledLayerCount = use.available ? (u32)RB_ARRAY_COUNT(layers) : 0,
        .ppEnabledLayerNames = layers,
        .enabledExtensionCount = extension_count,
        .ppEnabledExtensionNames = extensions,
    };
    VkResult result = loader->global.vkCreateInstance(&info, NULL, &instance->handle);
    if (result != VK_SUCCESS) {
        RB_LOG_ERROR("vkCreateInstance failed: %s%s", rb_vk_result_name(result),
                     result == VK_ERROR_INCOMPATIBLE_DRIVER
                         ? " (no Vulkan 1.3 driver: install or update the GPU driver)"
                         : "");
        memset(instance, 0, sizeof(*instance));
        return false;
    }
    if (!instance_finish(instance, loader, surface_extension != NULL, use.available, debug)) {
        rb_vk_instance_deinit(instance);
        return false;
    }
    debug->stats.enabled = use.available;
    RB_LOG_INFO("Vulkan instance created: API 1.3, %s, validation %s",
                surface_extension != NULL ? surface_extension : "no surface",
                use.available ? "on" : "off");
    return true;
}

void rb_vk_instance_deinit(rb_vk_instance *instance) {
    RB_ASSERT(instance != NULL);
    if (instance->messenger != VK_NULL_HANDLE) {
        instance->vk.vkDestroyDebugUtilsMessengerEXT(instance->handle, instance->messenger, NULL);
    }
    if (instance->handle != VK_NULL_HANDLE) {
        /* Missing only from a broken loader, already logged: the instance cannot be freed then. */
        if (instance->vk.vkDestroyInstance != NULL) {
            instance->vk.vkDestroyInstance(instance->handle, NULL);
        }
    }
    memset(instance, 0, sizeof(*instance));
}
