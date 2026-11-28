add_executable(sandbox
    src/game.c
    src/main.c
)

target_link_libraries(sandbox PRIVATE Reborn::Engine)

reborn_set_compiler_options(sandbox)

# sandbox/assets/ next to the executable, in bin/assets/sandbox/ (ADR 0032).
reborn_add_assets(sandbox assets)
