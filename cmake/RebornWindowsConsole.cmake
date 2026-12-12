# =============================================================================
# reborn_hide_console(<target>)
#
# Windows opens a console window for a program marked as a console one, the
# default, when nothing it was started from has one: a double click. Release
# builds of <target> are marked as window programs instead (ADR 0050); started
# from a terminal they write to it all the same (rb_app_run joins its console).
# Debug builds keep the console: their log is read there. Nothing on Linux,
# which has no such mark.
# =============================================================================
function(reborn_hide_console target)
    if(NOT WIN32)
        return()
    endif()
    set_target_properties(${target} PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    # A window program starts from WinMain by default: ours keeps its main.
    target_link_options(${target} PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:LINKER:/ENTRY:mainCRTStartup>)
endfunction()
