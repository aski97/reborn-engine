# Fuzzers: programs that feed a decoder files changed at random (scripts/linux-build, -Fuzz). libFuzzer
# has the `main`.
foreach(fuzzer fuzz_png fuzz_qoa)
    add_executable(${fuzzer} ${fuzzer}.c)
    target_include_directories(${fuzzer} PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
    target_link_libraries(${fuzzer} PRIVATE Reborn::Engine)
    target_link_options(${fuzzer} PRIVATE -fsanitize=fuzzer)
    reborn_set_compiler_options(${fuzzer})
endforeach()
