# A game's texts in several languages: a JSON file for each, found by key.
add_library(reborn_localization STATIC
    src/language.c
    src/localization.c
)
add_library(Reborn::Localization ALIAS reborn_localization)

target_include_directories(reborn_localization
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)
# PUBLIC: its header includes the engine's.
target_link_libraries(reborn_localization PUBLIC Reborn::Engine)
reborn_set_compiler_options(reborn_localization)

if(REBORN_BUILD_TESTS)
    reborn_add_test_executable(reborn_localization_tests
        tests/test_localization.c
        tests/test_localization_check.c
        # An allocator that fails.
        ${PROJECT_SOURCE_DIR}/tests/support/failing_allocator.c
    )
    target_link_libraries(reborn_localization_tests PRIVATE Reborn::Localization)
    target_include_directories(reborn_localization_tests PRIVATE
        src
        ${PROJECT_SOURCE_DIR}/tests/support
    )
    # Languages to load, one of them broken, in bin/assets/reborn_localization_tests/.
    reborn_add_assets(reborn_localization_tests tests/assets)
endif()
