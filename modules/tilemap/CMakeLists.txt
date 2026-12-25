# Tile maps made with Tiled: read, read back, drawn.
add_library(reborn_tilemap STATIC
    src/tiled.c
    src/tilemap.c
)
add_library(Reborn::Tilemap ALIAS reborn_tilemap)

target_include_directories(reborn_tilemap
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
# PUBLIC: its header includes the engine's.
target_link_libraries(reborn_tilemap PUBLIC Reborn::Engine)
reborn_set_compiler_options(reborn_tilemap)

if(REBORN_BUILD_TESTS)
    reborn_add_test_executable(reborn_tilemap_tests
        tests/test_tiled.c
        tests/test_tilemap.c
        # An allocator that fails, and an asset manager on a window with the null renderer.
        ${PROJECT_SOURCE_DIR}/tests/support/assets_fixture.c
        ${PROJECT_SOURCE_DIR}/tests/support/failing_allocator.c
        ${PROJECT_SOURCE_DIR}/tests/support/window_fixture.c
    )
    target_link_libraries(reborn_tilemap_tests PRIVATE Reborn::Tilemap)
    target_include_directories(reborn_tilemap_tests PRIVATE
        src
        ${PROJECT_SOURCE_DIR}/tests/support
        # The fixtures start what the app starts, and the tests begin the renderer's frames.
        ${PROJECT_SOURCE_DIR}/engine/src
    )
    # Maps and the images of their tilesets, in bin/assets/reborn_tilemap_tests/.
    reborn_add_assets(reborn_tilemap_tests tests/assets)
endif()
