# What every game has (icon, assets, package, tests) is in cmake/RebornGame.cmake.
reborn_add_game(seedling
    NAME "Seedling"
    COMMENT "Walk a garden, plant, water and harvest"
    LAYERS
        src/seedling_art.c
        src/seedling_hints.c
        src/seedling_input.c
        src/seedling_interface.c
        src/seedling_map.c
        src/seedling_music.c
        src/seedling_names.c
        src/seedling_page.c
        src/seedling_rules.c
        src/seedling_save.c
        src/seedling_scene.c
        src/seedling_settings.c
        src/seedling_sound.c
        src/seedling_texts.c
        src/seedling_title.c
        src/seedling_trade.c
        src/seedling_tuning.c
        src/seedling_view.c
    SOURCES
        src/seedling_game.c
        src/main.c
    TESTS
        tests/test_seedling_economy.c
        tests/test_seedling_hints.c
        tests/test_seedling_input.c
        tests/test_seedling_interface.c
        tests/test_seedling_map.c
        tests/test_seedling_music.c
        tests/test_seedling_page.c
        tests/test_seedling_rules.c
        tests/test_seedling_save.c
        tests/test_seedling_scene.c
        tests/test_seedling_settings.c
        tests/test_seedling_sound.c
        tests/test_seedling_texts.c
        tests/test_seedling_title.c
        tests/test_seedling_trade.c
        tests/test_seedling_tuning.c
        tests/test_seedling_view.c
        tests/texts_fixture.c
)
# Its texts in two languages, its garden a map in Tiled's format.
target_link_libraries(seedling PRIVATE Reborn::Localization Reborn::Tilemap)
if(REBORN_BUILD_TESTS)
    target_link_libraries(seedling_tests PRIVATE Reborn::Localization Reborn::Tilemap)
    # The map and the font are loaded by an asset manager on a window with the null renderer, which the
    # interface is drawn on too.
    target_sources(seedling_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/support/assets_fixture.c
        ${PROJECT_SOURCE_DIR}/tests/support/folders.c
        ${PROJECT_SOURCE_DIR}/tests/support/window_fixture.c
    )
    target_include_directories(seedling_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/support
        ${PROJECT_SOURCE_DIR}/engine/src
    )
    # The game's own files: the tests read its numbers, its map and its texts.
    reborn_add_assets(seedling_tests assets)
    # Two games played whole: under ASan, on a busy machine, they can outlast the presets' timeout.
    # Read by CTest after the list of the tests, which is only known once they are built.
    set(economy_limit ${CMAKE_CURRENT_BINARY_DIR}/seedling_economy_limit.cmake)
    file(WRITE ${economy_limit}
        "set_tests_properties(seedling_economy.sprinklers_pay_back PROPERTIES TIMEOUT 180)\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES ${economy_limit})
endif()
