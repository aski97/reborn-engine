# =============================================================================
# reborn_add_windows_resources(<target> NAME <name> ICON <file.ico>)
#
# Puts into <target>'s .exe what Windows shows of it without running it:
# the icon (Explorer, shortcuts, a pinned taskbar button), which the engine gives
# to the program's windows too, and the version block (Properties > Details,
# Task Manager's name). <name> is the one people read ("Blink"); the version is
# the project's. The icon's path is relative to the calling CMakeLists.txt, or
# absolute.
#
# Nothing on other systems: their executables carry no icon. On Linux the engine
# and the applications menu read icon.png in the program's assets.
# =============================================================================
function(reborn_add_windows_resources target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "NAME;ICON" "")
    if(NOT arg_NAME OR NOT arg_ICON)
        message(FATAL_ERROR "reborn_add_windows_resources(${target}): NAME and ICON are required")
    endif()
    get_filename_component(resource_icon "${arg_ICON}" ABSOLUTE)
    if(NOT EXISTS "${resource_icon}")
        message(FATAL_ERROR "reborn_add_windows_resources(${target}): no file ${resource_icon}")
    endif()
    if(NOT WIN32)
        return()
    endif()

    set(resource_name "${arg_NAME}")
    set(script ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc)
    configure_file(${PROJECT_SOURCE_DIR}/cmake/app.rc.in ${script} @ONLY)
    # The resource compiler's dependency scan follows #include, not the icon: without this a
    # changed icon would not reach the executable.
    #
    # -C65001: the script is UTF-8, not the system's code page. Told to the compiler, not in the
    # script: llvm-rc ignores #pragma code_page.
    set_source_files_properties(${script} PROPERTIES
        OBJECT_DEPENDS "${resource_icon}"
        COMPILE_OPTIONS "-C65001"
    )
    target_sources(${target} PRIVATE ${script})
endfunction()
