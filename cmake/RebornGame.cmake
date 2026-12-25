# =============================================================================
# reborn_add_game(<target> NAME <name> COMMENT <text>
#                 LAYERS <source>... SOURCES <source>... TESTS <source>...)
#
# One of our games, whole: the executable <target> on the engine, its tests and
# its package. Called by games/<target>/CMakeLists.txt, which says only what is
# its own:
#
#   NAME      what people read: the window's title (RB_GAME_NAME in the code),
#             Windows' Task Manager, Linux's applications menu
#   COMMENT   one line on the game, shown by Linux's applications menu
#   LAYERS    the sources the game shares with its tests
#   SOURCES   the game's alone: the glue and main()
#   TESTS     the tests' sources, built with LAYERS into <target>_tests
#
# The other files have the same place in every game, under the calling folder:
#
#   icon/<target>.ico         the icon on Windows, put into the executable
#   assets/icon.png           the same icon on Linux, 256x256
#   assets/                   what the game reads; CREDITS.md says who made it
#   package/README.txt        for the player
#   tests/replay/             the recorded session, with the assets of its own if it needs any
#
# <target> and <target>_tests are ordinary targets: after the call a game adds
# to them what no other game needs.
# =============================================================================
function(reborn_add_game target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "NAME;COMMENT" "LAYERS;SOURCES;TESTS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "reborn_add_game(${target}): unknown: ${arg_UNPARSED_ARGUMENTS}")
    endif()
    foreach(parameter IN ITEMS NAME COMMENT LAYERS SOURCES TESTS)
        if(NOT arg_${parameter})
            message(FATAL_ERROR "reborn_add_game(${target}): ${parameter} is required")
        endif()
    endforeach()
    # Checked here: the package's files would be missed only by cpack, long after.
    foreach(file IN ITEMS
            icon/${target}.ico assets/icon.png assets/CREDITS.md package/README.txt)
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
            message(FATAL_ERROR
                "reborn_add_game(${target}): no file ${CMAKE_CURRENT_SOURCE_DIR}/${file}")
        endif()
    endforeach()

    add_executable(${target} ${arg_LAYERS} ${arg_SOURCES})
    target_link_libraries(${target} PRIVATE Reborn::Engine)
    target_compile_definitions(${target} PRIVATE "RB_GAME_NAME=\"${arg_NAME}\"")
    reborn_set_compiler_options(${target})
    reborn_hide_console(${target})
    reborn_add_windows_resources(${target} NAME "${arg_NAME}" ICON icon/${target}.ico)
    reborn_add_assets(${target} assets)
    reborn_add_game_package(${target}
        NAME "${arg_NAME}"
        COMMENT "${arg_COMMENT}"
        README package/README.txt
        FILES assets/CREDITS.md
    )

    if(REBORN_BUILD_TESTS)
        reborn_add_test_executable(${target}_tests ${arg_LAYERS} ${arg_TESTS})
        target_include_directories(${target}_tests PRIVATE src)
        reborn_add_replay_test(${target})
    endif()
endfunction()
