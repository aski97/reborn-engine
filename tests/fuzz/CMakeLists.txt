# Fuzzers: programs that feed a decoder files changed at random (scripts/linux-build, -Fuzz). libFuzzer
# has the `main`.
add_executable(fuzz_png fuzz_png.c)
target_include_directories(fuzz_png PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
target_link_libraries(fuzz_png PRIVATE Reborn::Engine)
target_link_options(fuzz_png PRIVATE -fsanitize=fuzzer)
reborn_set_compiler_options(fuzz_png)
