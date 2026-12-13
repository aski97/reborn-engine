# -----------------------------------------------------------------------------
# Game
# -----------------------------------------------------------------------------

# Every layer but the glue and main(): the game and its tests share them.
set(BLINK_LAYERS
    src/blink_input.c
    src/blink_rules.c
    src/blink_save.c
    src/blink_sound.c
    src/blink_view.c
)

add_executable(blink
    ${BLINK_LAYERS}
    src/blink_game.c
    src/main.c
)
target_link_libraries(blink PRIVATE Reborn::Engine)
reborn_set_compiler_options(blink)
# A release build started with a double click opens no console window (ADR 0050).
reborn_hide_console(blink)
# The icon and the version Explorer shows (ADR 0050).
reborn_add_windows_resources(blink NAME "Blink" ICON icon/blink.ico)
# The sounds, next to the executable: bin/assets/blink/sounds/ (ADR 0032).
reborn_add_assets(blink assets)
# The archive a player downloads (ADR 0050): cpack --preset release.
reborn_add_game_package(blink
    README package/README.txt
    DESKTOP package/blink.desktop
    ICON icon/blink.png
    FILES assets/CREDITS.md
)

# -----------------------------------------------------------------------------
# Tests
# -----------------------------------------------------------------------------

# The rules, the input mapping, the icon, the sounds' cues and the save's document, without a
# window, a device or a file: they run in the Linux container too.
if(REBORN_BUILD_TESTS)
    reborn_add_test_executable(blink_tests
        ${BLINK_LAYERS}
        tests/test_blink_input.c
        tests/test_blink_rules.c
        tests/test_blink_save.c
        tests/test_blink_sound.c
        tests/test_blink_view.c
    )
    target_include_directories(blink_tests PRIVATE src)
    # The icon's files must show what the view draws for the window.
    reborn_add_icon_test(blink_tests icon)
    # A recorded session must play as it did (ADR 0055).
    reborn_add_replay_test(blink)
endif()
