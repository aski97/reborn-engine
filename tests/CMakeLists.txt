# -----------------------------------------------------------------------------
# Test executable
# -----------------------------------------------------------------------------

# The runner, compiler options and CTest discovery come from
# cmake/RebornTesting.cmake, shared with the games' tests.
reborn_add_test_executable(reborn_tests
    app/test_app.c
    app/test_app_connection.c
    app/test_app_failure.c
    app/test_app_run.c
    app/test_app_stats.c
    app/test_frame_stats.c
    app/test_frame_timing.c
    app/test_input_queue.c
    asset/test_assets.c
    audio/test_audio.c
    audio/test_audio_load.c
    audio/test_audio_mixer.c
    audio/test_audio_tone.c
    audio/test_qoa.c
    audio/test_resample.c
    audio/test_wav.c
    command/test_command.c
    command/test_command_script.c
    command/test_command_server.c
    core/compression/test_deflate.c
    core/compression/test_inflate.c
    core/compression/test_zlib.c
    core/containers/test_handle_pool.c
    core/containers/test_hash_map.c
    core/containers/test_ring.c
    core/containers/test_spsc_ring.c
    core/file/test_file.c
    core/file/test_file_writer.c
    core/json/test_json_file.c
    core/json/test_json_read.c
    core/json/test_json_write.c
    core/math/test_math.c
    core/math/test_random.c
    core/memory/test_allocator.c
    core/memory/test_arena.c
    core/memory/test_heap_allocator.c
    core/memory/test_tracking.c
    core/os/test_clock.c
    core/os/test_library.c
    core/os/test_memory.c
    core/os/test_semaphore.c
    core/test_assert.c
    core/test_assert_disabled.c
    core/test_bytes.c
    core/test_checksum.c
    core/test_color.c
    core/test_hash.c
    core/test_log.c
    core/test_string.c
    core/test_system.c
    core/test_thread.c
    core/test_utf8.c
    core/test_version.c
    image/test_image.c
    image/test_png_read.c
    image/test_png_write.c
    platform/test_input.c
    platform/test_platform.c
    platform/test_window.c
    renderer/test_animation.c
    renderer/test_camera2d.c
    renderer/test_circle.c
    renderer/test_premultiply.c
    renderer/test_renderer.c
    renderer/test_sprite.c
    renderer/test_sprite_sheet.c
    renderer/test_vsync.c
    renderer/vulkan/test_vulkan_capture.c
    renderer/vulkan/test_vulkan_debug.c
    renderer/vulkan/test_vulkan_device.c
    renderer/vulkan/test_vulkan_instance.c
    renderer/vulkan/test_vulkan_loader.c
    renderer/vulkan/test_vulkan_memory.c
    renderer/vulkan/test_vulkan_renderer.c
    renderer/vulkan/test_vulkan_stream.c
    renderer/vulkan/test_vulkan_swapchain.c
    replay/replay_compare.c
    replay/test_replay_compare.c
    text/test_font.c
    text/test_font_atlas.c
    text/test_font_builtin.c
    text/test_font_image.c
    text/test_text.c
    ui/test_ui.c
    # Test helpers and their own tests.
    support/assets_fixture.c
    support/common_fixture.c
    support/failing_allocator.c
    support/folders.c
    support/png_bytes.c
    support/test_failing_allocator.c
    support/wav_bytes.c
    support/window_fixture.c
)

# Backend tests: only the backend of the target OS is in the engine.
if(WIN32)
    target_sources(reborn_tests PRIVATE
        core/os/win32/test_win32_file.c
        core/os/win32/test_win32_utf8.c
        platform/win32/test_win32_input.c
        platform/win32/test_win32_platform.c
        platform/win32/test_win32_resources.c
    )
    # Read back by test_win32_resources.c: the accent must survive the resource compiler.
    reborn_add_windows_resources(reborn_tests
        NAME "Reborn tests, città"
        ICON ${PROJECT_SOURCE_DIR}/sandbox/icon/sandbox.ico
    )
elseif(LINUX)
    target_sources(reborn_tests PRIVATE
        audio/pulse/test_pulse_audio.c
        core/os/linux/test_linux_file.c
        core/os/linux/test_linux_language.c
        platform/linux/test_xlib_icon.c
        platform/linux/test_xlib_input.c
        platform/linux/test_xlib_platform.c
    )
endif()

# Files the tests read from their asset folder, bin/assets/reborn_tests/.
reborn_add_assets(reborn_tests assets)

target_include_directories(reborn_tests PRIVATE
    support
    # Tests may exercise internal headers, not just the public API.
    ${PROJECT_SOURCE_DIR}/engine/src
)

# Vulkan::Headers: the renderer's internal headers include vulkan.h. Found again here because
# imported targets are visible only in the directory that found them and its subdirectories, and
# tests/ is a sibling of engine/.
find_package(Vulkan REQUIRED)
target_link_libraries(reborn_tests PRIVATE Vulkan::Headers)

# -----------------------------------------------------------------------------
# Scripts
# -----------------------------------------------------------------------------

# In shell, like the scripts they check: run on Linux, the CI's included.
if(LINUX)
    add_test(NAME release_notes.section
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/package/test_release_notes.sh
            ${PROJECT_SOURCE_DIR}/scripts/release-notes.sh)
    add_test(NAME toolchain.versions_agree
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/package/test_toolchain_versions.sh
            ${PROJECT_SOURCE_DIR})
    # What the compiler does not see in the sources, then the check itself on a small project.
    add_test(NAME source_rules.followed
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/source/check_source_rules.sh
            ${PROJECT_SOURCE_DIR})
    add_test(NAME source_rules.check_finds_what_breaks_them
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/source/test_check_source_rules.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/source/check_source_rules.sh)
    # What the documents and the comments name is still in the code, then the check itself.
    add_test(NAME doc_names.found
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/source/check_doc_names.sh
            ${PROJECT_SOURCE_DIR})
    add_test(NAME doc_names.check_finds_what_is_gone
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/source/test_check_doc_names.sh
            ${CMAKE_CURRENT_SOURCE_DIR}/source/check_doc_names.sh)
    # The pages themselves are made by the CI, which has Doxygen.
    add_test(NAME api_docs.comments_are_turned_into_doxygens
        COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/source/test_api_comments.sh
            ${PROJECT_SOURCE_DIR}/docs/api/comments.awk)
endif()

# -----------------------------------------------------------------------------
# Replays
# -----------------------------------------------------------------------------

# Compares a replayed session with its reference: run by each game's replay test.
if(REBORN_REPLAY_TESTS)
    add_executable(reborn_replay_check
        replay/replay_check.c
        replay/replay_compare.c
    )
    # It decodes PNG images from memory: an internal header of the engine.
    target_include_directories(reborn_replay_check PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
    target_link_libraries(reborn_replay_check PRIVATE Reborn::Engine)
    reborn_set_compiler_options(reborn_replay_check)
endif()
