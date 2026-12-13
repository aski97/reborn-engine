# -----------------------------------------------------------------------------
# Game
# -----------------------------------------------------------------------------

# Every layer but the glue and main(): the game and its tests share them.
set(ORBIT_LAYERS
    src/orbit_input.c
    src/orbit_rules.c
    src/orbit_save.c
    src/orbit_sound.c
    src/orbit_view.c
)

add_executable(orbit
    ${ORBIT_LAYERS}
    src/orbit_game.c
    src/main.c
)
target_link_libraries(orbit PRIVATE Reborn::Engine)
reborn_set_compiler_options(orbit)
# A release build started with a double click opens no console window (ADR 0050).
reborn_hide_console(orbit)
# The icon and the version Explorer shows (ADR 0050).
reborn_add_windows_resources(orbit NAME "Orbit" ICON icon/orbit.ico)
# The sounds, next to the executable: bin/assets/orbit/sounds/ (ADR 0032).
reborn_add_assets(orbit assets)
# The archive a player downloads (ADR 0050): cpack --preset release.
reborn_add_game_package(orbit
    README package/README.txt
    DESKTOP package/orbit.desktop
    ICON icon/orbit.png
    FILES assets/CREDITS.md
)

# -----------------------------------------------------------------------------
# Tests
# -----------------------------------------------------------------------------

# Rules, input, the view's blending, effects and icon, the sounds' cues, the save's document,
# without a window or a device: Linux container too.
if(REBORN_BUILD_TESTS)
    reborn_add_test_executable(orbit_tests
        ${ORBIT_LAYERS}
        tests/test_orbit_input.c
        tests/test_orbit_rules.c
        tests/test_orbit_save.c
        tests/test_orbit_sound.c
        tests/test_orbit_view.c
    )
    target_include_directories(orbit_tests PRIVATE src)
    # The icon's files must show what the view draws for the window.
    reborn_add_icon_test(orbit_tests icon)
    # A recorded session must play as it did (ADR 0055).
    reborn_add_replay_test(orbit)
endif()
