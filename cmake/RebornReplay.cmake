# =============================================================================
# Script mode (cmake -P): plays again the recorded session of a game, or of the sandbox, and compares
# what comes out with its reference (ADR 0055). Run by reborn_add_replay_test.
#
#   -D GAME=<path>       the game's executable
#   -D CHECK=<path>      reborn_replay_check
#   -D REFERENCE=<dir>   session.txt, replies.jsonl, the save, the captures
#   -D RESULTS=<dir>     emptied, then filled with what the game gives, under the same names
#   -D WORK=<dir>        emptied, then the player's folder and the log
# =============================================================================

file(REMOVE_RECURSE "${RESULTS}" "${WORK}")
file(MAKE_DIRECTORY "${RESULTS}" "${WORK}")

# lavapipe alone, whatever GPU the machine has: the captures are its pixels.
set(ENV{VK_LOADER_DRIVERS_SELECT} "*lvp*")

# Shorter than CTest's timeout (60 s, CMakePresets.json), so that a game that never reaches the
# session's `quit` still gets to show its log.
execute_process(
    COMMAND "${GAME}" --script "${REFERENCE}/session.txt" --save-dir "${WORK}"
    WORKING_DIRECTORY "${RESULTS}"
    OUTPUT_FILE "${RESULTS}/replies.jsonl"
    ERROR_FILE "${WORK}/stderr.txt"
    RESULT_VARIABLE game_result
    TIMEOUT 50
)
if(NOT game_result EQUAL 0)
    file(READ "${WORK}/stderr.txt" log)
    string(LENGTH "${log}" length)
    if(length GREATER 4000)
        math(EXPR start "${length} - 4000")
        string(SUBSTRING "${log}" ${start} -1 log)
    endif()
    message(FATAL_ERROR "The session did not end well (${game_result}). The log's end:\n${log}")
endif()
# What the game saved, whatever name it gives the file.
file(GLOB saves "${WORK}/*.json")
if(saves)
    file(COPY ${saves} DESTINATION "${RESULTS}")
endif()

# The same files on both sides.
file(GLOB expected RELATIVE "${REFERENCE}" "${REFERENCE}/*")
list(REMOVE_ITEM expected session.txt)
file(GLOB actual RELATIVE "${RESULTS}" "${RESULTS}/*")
set(missing ${expected})
list(REMOVE_ITEM missing ${actual})
set(new ${actual})
list(REMOVE_ITEM new ${expected})
set(common ${expected})
list(REMOVE_ITEM common ${missing})

set(failed FALSE)
if(missing)
    message("In the reference, not in the results: ${missing}")
    set(failed TRUE)
endif()
if(new)
    message("In the results, not in the reference: ${new}")
    set(failed TRUE)
endif()
if(common)
    execute_process(
        COMMAND "${CHECK}" "${REFERENCE}" "${RESULTS}" ${common}
        RESULT_VARIABLE check_result
    )
    if(NOT check_result EQUAL 0)
        set(failed TRUE)
    endif()
endif()
if(failed)
    message(FATAL_ERROR "The session does not play as its reference (docs/features/replay-tests.md):\n"
        "  results    ${RESULTS}\n  reference  ${REFERENCE}")
endif()
