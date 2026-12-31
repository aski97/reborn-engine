# -----------------------------------------------------------------------------
# reborn-cmd: sends command lines to a game started with --listen
# -----------------------------------------------------------------------------

add_executable(reborn-cmd reborn-cmd/reborn_cmd.c)
target_link_libraries(reborn-cmd PRIVATE Reborn::Engine)
# The engine's sockets and its UTF-8 command line live behind internal headers
# (core/os/os_socket.h, os_file.h): reused, not rewritten, so the client and the server
# share one implementation per OS.
target_include_directories(reborn-cmd PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
reborn_set_compiler_options(reborn-cmd)

# -----------------------------------------------------------------------------
# reborn-qoa: makes a game's music files from WAV ones
# -----------------------------------------------------------------------------

add_executable(reborn-qoa reborn-qoa/reborn_qoa.c)
target_link_libraries(reborn-qoa PRIVATE Reborn::Engine)
# The decoders and the encoder are the engine's own, behind internal headers.
target_include_directories(reborn-qoa PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
reborn_set_compiler_options(reborn-qoa)
