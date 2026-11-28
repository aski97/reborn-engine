# -----------------------------------------------------------------------------
# Game
# -----------------------------------------------------------------------------

# Every layer but the glue and main(): the game and its tests share them.
set(ORBIT_LAYERS
    src/orbit_input.c
    src/orbit_rules.c
    src/orbit_view.c
)

add_executable(orbit
    ${ORBIT_LAYERS}
    src/orbit_game.c
    src/main.c
)
target_link_libraries(orbit PRIVATE Reborn::Engine)
reborn_set_compiler_options(orbit)

# -----------------------------------------------------------------------------
# Tests
# -----------------------------------------------------------------------------

# Rules, input, the view's blending, effects and icon, without a window: Linux container too.
if(REBORN_BUILD_TESTS)
    reborn_add_test_executable(orbit_tests
        ${ORBIT_LAYERS}
        tests/test_orbit_input.c
        tests/test_orbit_rules.c
        tests/test_orbit_view.c
    )
    target_include_directories(orbit_tests PRIVATE src)
endif()
