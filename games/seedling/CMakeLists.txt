# What every game has (icon, assets, package, tests) is in cmake/RebornGame.cmake.
reborn_add_game(seedling
    NAME "Seedling"
    COMMENT "Walk a garden, plant, water and harvest"
    LAYERS
        src/seedling_art.c
        src/seedling_input.c
        src/seedling_interface.c
        src/seedling_map.c
        src/seedling_names.c
        src/seedling_page.c
        src/seedling_rules.c
        src/seedling_trade.c
        src/seedling_tuning.c
        src/seedling_view.c
    SOURCES
        src/seedling_game.c
        src/main.c
    TESTS
        tests/test_seedling_economy.c
        tests/test_seedling_input.c
        tests/test_seedling_interface.c
        tests/test_seedling_map.c
        tests/test_seedling_page.c
        tests/test_seedling_rules.c
        tests/test_seedling_trade.c
        tests/test_seedling_tuning.c
        tests/test_seedling_view.c
)
# The garden is a map in Tiled's format.
target_link_libraries(seedling PRIVATE Reborn::Tilemap)
if(REBORN_BUILD_TESTS)
    target_link_libraries(seedling_tests PRIVATE Reborn::Tilemap)
    # The map is loaded by an asset manager on a window with the null renderer.
    target_sources(seedling_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/support/assets_fixture.c
        ${PROJECT_SOURCE_DIR}/tests/support/window_fixture.c
    )
    target_include_directories(seedling_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/tests/support
        ${PROJECT_SOURCE_DIR}/engine/src
    )
    # The game's own files: the tests read its numbers and its map.
    reborn_add_assets(seedling_tests assets)
endif()
