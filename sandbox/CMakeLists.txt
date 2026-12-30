add_executable(sandbox
    src/common.c
    src/gallery.c
    src/game.c
    src/hall_assets.c
    src/hall_audio.c
    src/hall_camera.c
    src/hall_circles.c
    src/hall_corners.c
    src/hall_frame.c
    src/hall_languages.c
    src/hall_outside.c
    src/hall_quads.c
    src/hall_random.c
    src/hall_scroll.c
    src/hall_slices.c
    src/hall_sliders.c
    src/hall_sounds.c
    src/hall_sprites.c
    src/hall_text.c
    src/hall_tilemap.c
    src/hall_ui.c
    src/hall_vectors.c
    src/hall_wrap.c
    src/hud.c
    src/look.c
    src/main.c
)

# The tile maps and the languages halls each show a module.
target_link_libraries(sandbox PRIVATE Reborn::Engine Reborn::Localization Reborn::Tilemap)

reborn_set_compiler_options(sandbox)

# The icon and the version Explorer shows.
reborn_add_windows_resources(sandbox NAME "Reborn Sandbox" ICON icon/sandbox.ico)

# sandbox/assets/ next to the executable, in bin/assets/sandbox/.
reborn_add_assets(sandbox assets)

# A recorded session must show every hall as it did.
if(REBORN_BUILD_TESTS)
    reborn_add_replay_test(sandbox)
endif()
