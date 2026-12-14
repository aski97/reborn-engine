# =============================================================================
# reborn_add_test_executable(<target> <sources>...)
#
# A test executable built on rb_test.h (ADR 0004): the framework's runner plus
# <sources>, the project's compiler options, and one CTest entry per test,
# discovered after every build. Used by the engine's tests and by each game's.
#
# Test sources are compiled straight into the executable, never into a static
# library: the linker drops library objects nothing references, and a test
# file is referenced only by its own constructor, so its tests would vanish
# without any error.
# =============================================================================
function(reborn_add_test_executable target)
    add_executable(${target} ${PROJECT_SOURCE_DIR}/tests/framework/rb_test.c ${ARGN})
    target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/tests/framework)
    target_link_libraries(${target} PRIVATE Reborn::Engine)
    reborn_set_compiler_options(${target})

    # After every build, ask the executable for its tests and write one add_test()
    # per test, so CTest runs each one in its own process. Doing it at build time
    # (not configure time) means adding a test never requires re-running CMake.
    set(test_list_file ${CMAKE_CURRENT_BINARY_DIR}/${target}_list.cmake)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            -D TEST_EXECUTABLE=$<TARGET_FILE:${target}>
            -D OUTPUT_FILE=${test_list_file}
            -P ${PROJECT_SOURCE_DIR}/cmake/RebornDiscoverTests.cmake
        VERBATIM
    )

    # CTest includes this file on every run. The list does not exist until the
    # first build: in that case register a test that fails with a clear name,
    # instead of letting CTest abort on a missing include.
    set(test_include_file ${CMAKE_CURRENT_BINARY_DIR}/${target}_include.cmake)
    file(WRITE ${test_include_file}
"if(EXISTS \"${test_list_file}\")
    include(\"${test_list_file}\")
else()
    add_test(${target}_NOT_BUILT ${target}_NOT_BUILT)
endif()
")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES ${test_include_file})
endfunction()

# =============================================================================
# reborn_add_png_reader(<target>)
#
# Compiles the tests' PNG reader (tests/support/png_read.h) into <target>. It
# needs the engine's checksums, which are internal: an engine DLL does not
# export them, so they are compiled in, and only these files see the internal
# headers.
# =============================================================================
function(reborn_add_png_reader target)
    set(support ${PROJECT_SOURCE_DIR}/tests/support)
    set(engine_src ${PROJECT_SOURCE_DIR}/engine/src)
    set(sources
        ${support}/inflate.c
        ${support}/png_read.c
        ${engine_src}/core/checksum.c
    )
    set_source_files_properties(${sources} PROPERTIES INCLUDE_DIRECTORIES ${engine_src})
    target_sources(${target} PRIVATE ${sources})
    target_include_directories(${target} PRIVATE ${support})
endfunction()

# =============================================================================
# reborn_add_icon_test(<target> <folder>)
#
# What a test executable needs to check an application's icon files against the
# icon its code draws (tests/support/icon_files.h, ADR 0050): the helper's
# sources, and the files of <folder>, copied where the test reads them.
# =============================================================================
function(reborn_add_icon_test target folder)
    target_sources(${target} PRIVATE ${PROJECT_SOURCE_DIR}/tests/support/icon_files.c)
    reborn_add_png_reader(${target})
    reborn_add_assets(${target} ${folder})
endfunction()

# =============================================================================
# reborn_add_replay_test(<game>)
#
# The test <game>_replay.session: the game plays the session recorded in
# tests/replay/ of its folder and must give the replies, the captures and the
# save kept there (ADR 0055). Only with REBORN_REPLAY_TESTS: the reference is
# what the Linux container gives, its math library and its software Vulkan
# driver included, and another machine rounds differently.
# =============================================================================
function(reborn_add_replay_test game)
    if(NOT REBORN_REPLAY_TESTS)
        return()
    endif()
    add_test(NAME ${game}_replay.session
        COMMAND ${CMAKE_COMMAND}
            -D GAME=$<TARGET_FILE:${game}>
            -D CHECK=$<TARGET_FILE:reborn_replay_check>
            -D REFERENCE=${CMAKE_CURRENT_SOURCE_DIR}/tests/replay
            -D RESULTS=${CMAKE_BINARY_DIR}/replay/${game}
            -D WORK=${CMAKE_CURRENT_BINARY_DIR}/replay
            -D LIMIT=120
            -P ${PROJECT_SOURCE_DIR}/cmake/RebornReplay.cmake
    )
    # Under ASan, on a busy machine, a session can outlast the presets' timeout. Longer than LIMIT,
    # so that a game that never reaches the session's `quit` still gets to show its log.
    set_tests_properties(${game}_replay.session PROPERTIES TIMEOUT 150)
endfunction()
