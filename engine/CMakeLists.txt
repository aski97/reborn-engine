# -----------------------------------------------------------------------------
# Generated headers
# -----------------------------------------------------------------------------

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/include/reborn/core/version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/reborn/core/version.h
)

# -----------------------------------------------------------------------------
# Sources
# -----------------------------------------------------------------------------

set(REBORN_SOURCES
    src/app/app.c
    src/app/app_assets.c
    src/app/app_audio.c
    src/app/app_commands.c
    src/app/app_failure.c
    src/app/app_input.c
    src/app/app_renderer.c
    src/app/app_screen.c
    src/app/app_stats.c
    src/app/app_window.c
    src/app/frame_stats.c
    src/app/frame_timing.c
    src/app/input_queue.c
    src/asset/assets.c
    src/audio/audio.c
    src/audio/audio_capture.c
    src/audio/audio_load.c
    src/audio/audio_mixer.c
    src/audio/audio_sounds.c
    src/audio/audio_tone.c
    src/audio/null/null_audio.c
    src/audio/qoa_read.c
    src/audio/qoa_write.c
    src/audio/resample.c
    src/audio/wav.c
    src/command/command.c
    src/command/command_script.c
    src/command/command_server.c
    src/core/assert.c
    src/core/checksum.c
    src/core/color.c
    src/core/compression/deflate.c
    src/core/compression/inflate.c
    src/core/compression/zlib.c
    src/core/containers/handle_pool.c
    src/core/containers/hash_map.c
    src/core/containers/ring.c
    src/core/containers/spsc_ring.c
    src/core/file/file.c
    src/core/file/file_writer.c
    src/core/hash.c
    src/core/json/json_file.c
    src/core/json/json_read.c
    src/core/json/json_write.c
    src/core/log.c
    src/core/math/random.c
    src/core/memory/allocator.c
    src/core/memory/arena.c
    src/core/memory/heap_allocator.c
    src/core/memory/tracking.c
    src/core/os/clock.c
    src/core/string.c
    src/core/system.c
    src/core/text_writer.c
    src/core/thread.c
    src/core/utf8.c
    src/core/version.c
    src/image/image.c
    src/image/png_read.c
    src/image/png_write.c
    src/platform/input.c
    src/platform/platform.c
    src/renderer/animation.c
    src/renderer/camera2d.c
    src/renderer/circle.c
    src/renderer/null/null_renderer.c
    src/renderer/premultiply.c
    src/renderer/renderer.c
    src/renderer/sprite.c
    src/renderer/sprite_sheet.c
    src/renderer/vsync.c
    src/renderer/vulkan/vulkan_capture.c
    src/renderer/vulkan/vulkan_debug.c
    src/renderer/vulkan/vulkan_device.c
    src/renderer/vulkan/vulkan_frame.c
    src/renderer/vulkan/vulkan_image.c
    src/renderer/vulkan/vulkan_instance.c
    src/renderer/vulkan/vulkan_loader.c
    src/renderer/vulkan/vulkan_memory.c
    src/renderer/vulkan/vulkan_pipeline.c
    src/renderer/vulkan/vulkan_renderer.c
    src/renderer/vulkan/vulkan_result.c
    src/renderer/vulkan/vulkan_stream.c
    src/renderer/vulkan/vulkan_swapchain.c
    src/renderer/vulkan/vulkan_texture.c
    src/text/font.c
    src/text/font_atlas.c
    src/text/font_builtin.c
    src/text/font_image.c
    src/text/text.c
    src/ui/ui.c
)

# One backend per OS, chosen here rather than with #ifdef in the sources.
if(WIN32)
    list(APPEND REBORN_SOURCES
        src/audio/audio_backends_win32.c
        src/audio/wasapi/wasapi_audio.c
        src/core/os/win32/win32_clock.c
        src/core/os/win32/win32_console.c
        src/core/os/win32/win32_error.c
        src/core/os/win32/win32_file.c
        src/core/os/win32/win32_language.c
        src/core/os/win32/win32_library.c
        src/core/os/win32/win32_memory.c
        src/core/os/win32/win32_semaphore.c
        src/core/os/win32/win32_socket.c
        src/core/os/win32/win32_thread.c
        src/core/os/win32/win32_utf8.c
        src/platform/win32/win32_input.c
        src/platform/win32/win32_platform.c
        src/renderer/vulkan/vulkan_surface_win32.c
    )
elseif(LINUX)
    list(APPEND REBORN_SOURCES
        src/audio/audio_backends_linux.c
        src/audio/pulse/pulse_audio.c
        src/core/os/linux/linux_clock.c
        src/core/os/linux/linux_console.c
        src/core/os/linux/linux_file.c
        src/core/os/linux/linux_language.c
        src/core/os/linux/linux_library.c
        src/core/os/linux/linux_memory.c
        src/core/os/linux/linux_semaphore.c
        src/core/os/linux/linux_socket.c
        src/core/os/linux/linux_thread.c
        src/platform/linux/xlib_icon.c
        src/platform/linux/xlib_input.c
        src/platform/linux/xlib_platform.c
        src/renderer/vulkan/vulkan_surface_xlib.c
    )
endif()

# -----------------------------------------------------------------------------
# Shaders
# -----------------------------------------------------------------------------

# GLSL compiled to SPIR-V at build time by glslc: from the Vulkan SDK on Windows, from the `glslc`
# package on Linux. REQUIRED stops at configure time when it is missing.
find_package(Vulkan REQUIRED COMPONENTS glslc)

set(REBORN_SHADERS
    src/renderer/vulkan/shaders/quad.vert
    src/renderer/vulkan/shaders/quad.frag
    src/renderer/vulkan/shaders/quad_edges.vert
    src/renderer/vulkan/shaders/quad_edges.frag
    src/renderer/vulkan/shaders/circle.vert
    src/renderer/vulkan/shaders/circle.frag
)

# Each shader becomes `<name>.inc`, the SPIR-V words as a C initializer list (-mfmt=c), included
# by the renderer: no file to find at run time. The depfile lists the files a shader
# #includes (quad.glsl, view.glsl...), so editing one recompiles every shader that includes it.
set(REBORN_SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated/shaders)
set(REBORN_SHADER_OUTPUTS)
foreach(shader IN LISTS REBORN_SHADERS)
    get_filename_component(shader_name ${shader} NAME)
    set(shader_output ${REBORN_SHADER_DIR}/${shader_name}.inc)
    add_custom_command(
        OUTPUT ${shader_output}
        COMMAND Vulkan::glslc --target-env=vulkan1.3 -Werror -mfmt=c
            -MD -MF ${shader_output}.d
            -o ${shader_output} ${CMAKE_CURRENT_SOURCE_DIR}/${shader}
        DEPENDS ${shader}
        DEPFILE ${shader_output}.d
        COMMENT "Compiling shader ${shader_name}"
        VERBATIM
    )
    list(APPEND REBORN_SHADER_OUTPUTS ${shader_output})
endforeach()

# -----------------------------------------------------------------------------
# Library
# -----------------------------------------------------------------------------

add_library(reborn STATIC ${REBORN_SOURCES} ${REBORN_SHADER_OUTPUTS})
add_library(Reborn::Engine ALIAS reborn)

target_include_directories(reborn
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_BINARY_DIR}/generated
    PRIVATE
        # Internal headers: reachable by engine sources, invisible to consumers.
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        # Compiled shaders, included by the renderer only.
        ${REBORN_SHADER_DIR}
)

if(WIN32)
    # CMake's default library list already contains these, but it is a toolchain convenience:
    # linking them explicitly keeps the dependency visible.
    # ws2_32 is Winsock, for the command server; not in the default list.
    # shell32 (CommandLineToArgvW) is opened at run time, only when it is needed.
    # ole32 is COM, through which WASAPI is reached.
    # runtimeobject is the Windows Runtime, which alone has the languages the user chose.
    target_link_libraries(reborn PRIVATE user32 gdi32 ws2_32 ole32 runtimeobject)
elseif(LINUX)
    # Xlib (`libx11-dev`), the only library linked besides the C library's own. REQUIRED stops at
    # configure time with a clear message when it is missing, instead of a compile error later.
    find_package(X11 REQUIRED)
    # dlopen lives in libc since glibc 2.34; CMAKE_DL_LIBS names libdl for older ones.
    target_link_libraries(reborn PRIVATE X11::X11 ${CMAKE_DL_LIBS})
    # glibc keeps the C math functions in a separate libm. PUBLIC: reborn/core/math.h's inline
    # functions call sqrtf, sinf and cosf from the code that includes it.
    target_link_libraries(reborn PUBLIC m)
    # POSIX threads. In libc since glibc 2.34; Threads::Threads adds -pthread,
    # which older ones need, and works either way.
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    target_link_libraries(reborn PRIVATE Threads::Threads)
    # PulseAudio's headers only (`libpulse-dev`): libpulse is opened at run time, so a
    # machine without it runs silent instead of refusing to start.
    find_path(REBORN_PULSE_INCLUDE_DIR pulse/stream.h REQUIRED)
    target_include_directories(reborn PRIVATE ${REBORN_PULSE_INCLUDE_DIR})
endif()

# Headers only: from the Vulkan SDK on Windows (VULKAN_SDK), from `libvulkan-dev` on Linux. Not
# Vulkan::Vulkan: the loader is opened at run time, so the executable starts and reports a missing
# Vulkan itself.
find_package(Vulkan REQUIRED)
target_link_libraries(reborn PRIVATE Vulkan::Headers)

reborn_set_compiler_options(reborn)
