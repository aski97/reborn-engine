# What every game has (icon, assets, package, tests) is in cmake/RebornGame.cmake.
reborn_add_game(seedling
    NAME "Seedling"
    COMMENT "Walk a garden, plant, water and harvest"
    LAYERS
        src/seedling_input.c
        src/seedling_map.c
        src/seedling_rules.c
        src/seedling_tuning.c
        src/seedling_view.c
    SOURCES
        src/seedling_game.c
        src/main.c
    TESTS
        tests/test_seedling_input.c
        tests/test_seedling_rules.c
        tests/test_seedling_tuning.c
        tests/test_seedling_view.c
)
# The garden is a map made with Tiled.
target_link_libraries(seedling PRIVATE Reborn::Tilemap)
if(REBORN_BUILD_TESTS)
    target_link_libraries(seedling_tests PRIVATE Reborn::Tilemap)
    # The game's own files: a test reads its numbers.
    reborn_add_assets(seedling_tests assets)
endif()
