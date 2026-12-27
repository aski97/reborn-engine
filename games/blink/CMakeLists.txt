# What every game has (icon, assets, package, tests) is in cmake/RebornGame.cmake.
reborn_add_game(blink
    NAME "Blink"
    COMMENT "Click the square before it vanishes"
    LAYERS
        src/blink_input.c
        src/blink_rules.c
        src/blink_save.c
        src/blink_settings.c
        src/blink_sound.c
        src/blink_view.c
    SOURCES
        src/blink_game.c
        src/main.c
    TESTS
        tests/test_blink_input.c
        tests/test_blink_rules.c
        tests/test_blink_save.c
        tests/test_blink_settings.c
        tests/test_blink_sound.c
        tests/test_blink_view.c
)
