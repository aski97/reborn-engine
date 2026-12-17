add_executable(sandbox
    src/common.c
    src/gallery.c
    src/game.c
    src/hall_audio.c
    src/hall_mixer.c
    src/hall_camera.c
    src/hall_capture.c
    src/hall_circles.c
    src/hall_commands.c
    src/hall_corners.c
    src/hall_files.c
    src/hall_hash_map.c
    src/hall_json.c
    src/hall_latency.c
    src/hall_quads.c
    src/hall_random.c
    src/hall_saves.c
    src/hall_text.c
    src/hall_threads.c
    src/hall_ui.c
    src/hall_vsync.c
    src/hall_vectors.c
    src/hall_wav.c
    src/hud.c
    src/main.c
)

target_link_libraries(sandbox PRIVATE Reborn::Engine)

reborn_set_compiler_options(sandbox)

# The icon and the version Explorer shows (ADR 0050).
reborn_add_windows_resources(sandbox NAME "Reborn Sandbox" ICON icon/sandbox.ico)

# sandbox/assets/ next to the executable, in bin/assets/sandbox/ (ADR 0032).
reborn_add_assets(sandbox assets)

# A recorded session must show every hall as it did (ADR 0055).
if(REBORN_BUILD_TESTS)
    reborn_add_replay_test(sandbox)
endif()
