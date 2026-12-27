# What every game has (icon, assets, package, tests) is in cmake/RebornGame.cmake.
reborn_add_game(orbit
    NAME "Orbit"
    COMMENT "Turn the arc to keep the ball inside the ring"
    LAYERS
        src/orbit_input.c
        src/orbit_rules.c
        src/orbit_save.c
        src/orbit_settings.c
        src/orbit_sound.c
        src/orbit_view.c
    SOURCES
        src/orbit_game.c
        src/main.c
    TESTS
        tests/test_orbit_input.c
        tests/test_orbit_rules.c
        tests/test_orbit_save.c
        tests/test_orbit_settings.c
        tests/test_orbit_sound.c
        tests/test_orbit_view.c
)
