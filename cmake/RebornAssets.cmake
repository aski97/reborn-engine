# =============================================================================
# reborn_add_assets(<target> <folder>)
#
# Copies every file under <folder> (relative to the calling CMakeLists.txt, or
# absolute), sub-folders kept, to <target's runtime output directory>/assets/
# <target's output name>/ (ADR 0032): the folder RB_FILE_ROOT_ASSETS names for
# that executable. A file is copied again when it changes, before <target>
# builds; nothing is recompiled. CONFIGURE_DEPENDS re-runs the listing at every
# build, so an added file is picked up without re-running CMake by hand. A file
# deleted from <folder> stays in the output until a clean build.
# =============================================================================
function(reborn_add_assets target folder)
    get_filename_component(source_dir "${folder}" ABSOLUTE)
    if(NOT IS_DIRECTORY "${source_dir}")
        message(FATAL_ERROR "reborn_add_assets(${target}): no folder ${source_dir}")
    endif()

    # Read from the target, not from CMAKE_RUNTIME_OUTPUT_DIRECTORY: a target may set its own.
    # OUTPUT may not use target-dependent generator expressions, hence the properties.
    get_target_property(output_dir ${target} RUNTIME_OUTPUT_DIRECTORY)
    if(NOT output_dir)
        set(output_dir ${CMAKE_CURRENT_BINARY_DIR})
    endif()
    get_target_property(output_name ${target} OUTPUT_NAME)
    if(NOT output_name)
        set(output_name ${target})
    endif()
    set(asset_dir ${output_dir}/assets/${output_name})

    file(GLOB_RECURSE assets CONFIGURE_DEPENDS RELATIVE "${source_dir}" "${source_dir}/*")
    set(copies)
    foreach(asset IN LISTS assets)
        set(copy ${asset_dir}/${asset})
        # copy_if_different creates the missing folders of a single destination file.
        add_custom_command(
            OUTPUT ${copy}
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${source_dir}/${asset} ${copy}
            DEPENDS ${source_dir}/${asset}
            COMMENT "Copying asset ${output_name}/${asset}"
            VERBATIM
        )
        list(APPEND copies ${copy})
    endforeach()

    # Where the assets come from and the folder under assets/ they go to, for whoever copies them
    # elsewhere too (reborn_add_game_package).
    set_target_properties(${target} PROPERTIES
        REBORN_ASSET_SOURCE_DIR "${source_dir}"
        REBORN_ASSET_FOLDER ${output_name})

    add_custom_target(${target}_assets DEPENDS ${copies})
    add_dependencies(${target} ${target}_assets)
endfunction()
