# =============================================================================
# reborn_package_platform(<out_var>)
#
# The platform part of a package's name: windows-x64, linux-x64, linux-arm64.
# CMAKE_SYSTEM_PROCESSOR says AMD64 on Windows and x86_64 on Linux: one name
# for both.
# =============================================================================
function(reborn_package_platform out_var)
    if(WIN32)
        set(os windows)
    else()
        set(os linux)
    endif()
    string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" arch)
    if(arch MATCHES "^(amd64|x86_64)$")
        set(arch x64)
    elseif(arch MATCHES "^(arm64|aarch64)$")
        set(arch arm64)
    endif()
    set(${out_var} ${os}-${arch} PARENT_SCOPE)
endfunction()

# =============================================================================
# reborn_add_game_package(<target> README <file> [FILES <file>...])
#
# Puts a game into a package a player downloads (ADR 0050): one CPack
# component named after <target>, which becomes one archive,
# <target>-<version>-<platform>.zip on Windows (.tar.gz on Linux):
#
#   <target>-<version>-<platform>/
#       <target>(.exe)
#       assets/<target>/...   the folder given to reborn_add_assets, as in bin/
#       README.txt            <file> after README: for the player, not the developer
#       LICENSE               the repository's
#       ...                   every file after FILES (credits, release notes...)
#
# The layout is the build's (bin/): the executable finds its assets the same way
# in both (ADR 0032). A file after FILES that lies in the assets folder goes to
# the top only, not twice. Paths are relative to the calling CMakeLists.txt, or
# absolute. Call it after reborn_add_assets.
# =============================================================================
function(reborn_add_game_package target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "README" "FILES")
    if(NOT arg_README)
        message(FATAL_ERROR "reborn_add_game_package(${target}): README <file> is required")
    endif()

    # The folder at the top of the archive, named as the archive: extracting it never scatters
    # files around. Ours rather than CPack's, which would name it after the project.
    reborn_package_platform(platform)
    set(package ${target}-${PROJECT_VERSION}-${platform})
    set_property(GLOBAL PROPERTY REBORN_PACKAGE_NAME_${target} ${package})

    install(TARGETS ${target} RUNTIME DESTINATION ${package} COMPONENT ${target})
    get_filename_component(readme "${arg_README}" ABSOLUTE)
    install(FILES "${readme}" DESTINATION ${package} RENAME README.txt COMPONENT ${target})
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION ${package} COMPONENT ${target})

    get_target_property(asset_source ${target} REBORN_ASSET_SOURCE_DIR)
    set(exclusions)
    foreach(file IN LISTS arg_FILES)
        get_filename_component(file "${file}" ABSOLUTE)
        install(FILES "${file}" DESTINATION ${package} COMPONENT ${target})
        if(asset_source)
            file(RELATIVE_PATH inside "${asset_source}" "${file}")
            if(NOT inside MATCHES "^\\.\\./")
                # install(DIRECTORY) matches the regex against the full path: its dots and
                # brackets must stay literal.
                string(REGEX REPLACE "([][+.*()^$?|\\])" "\\\\\\1" literal "${file}")
                list(APPEND exclusions REGEX "^${literal}$" EXCLUDE)
            endif()
        endif()
    endforeach()

    if(asset_source)
        get_target_property(asset_folder ${target} REBORN_ASSET_FOLDER)
        # The trailing slash copies the folder's contents, not the folder itself.
        install(DIRECTORY "${asset_source}/" DESTINATION ${package}/assets/${asset_folder}
                COMPONENT ${target} ${exclusions})
    endif()

    # reborn_configure_packages turns this list into CPack's components.
    set_property(GLOBAL APPEND PROPERTY REBORN_GAME_PACKAGES ${target})
endfunction()

# =============================================================================
# reborn_configure_packages()
#
# CPack, one archive per game registered by reborn_add_game_package, in
# build/<preset>/packages/. Called once, from the top-level CMakeLists.txt,
# after every game's folder.
# =============================================================================
function(reborn_configure_packages)
    get_property(games GLOBAL PROPERTY REBORN_GAME_PACKAGES)
    if(NOT games)
        return()
    endif()

    # Archives, the format each system opens without extra tools (the executable bit kept on
    # Linux). Installers are another generator, later.
    if(WIN32)
        set(CPACK_GENERATOR ZIP)
    else()
        set(CPACK_GENERATOR TGZ)
    endif()
    set(CPACK_PACKAGE_NAME ${PROJECT_NAME})
    set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
    set(CPACK_PACKAGE_DIRECTORY ${PROJECT_BINARY_DIR}/packages)
    # One archive per component, each holding only its game.
    set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
    set(CPACK_COMPONENTS_ALL ${games})
    # The install rules already put everything under the archive's own folder.
    set(CPACK_COMPONENT_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    # Symbols are of no use to a player and weigh on Linux; nothing to strip on Windows,
    # where they would live in separate files (none in release builds).
    set(CPACK_STRIP_FILES ON)
    foreach(game IN LISTS games)
        string(TOUPPER ${game} upper)
        get_property(package GLOBAL PROPERTY REBORN_PACKAGE_NAME_${game})
        set(CPACK_ARCHIVE_${upper}_FILE_NAME ${package})
    endforeach()

    include(CPack)
endfunction()
