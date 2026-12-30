# =============================================================================
# Script mode (cmake -P): plays again the recorded session of a game, or of the sandbox, and compares
# what comes out with its reference. Run by reborn_add_replay_test.
#
#   -D GAME=<path>       the game's executable
#   -D CHECK=<path>      reborn_replay_check
#   -D REFERENCE=<dir>   session.txt, replies.jsonl, the save, the captures; assets/, if there is
#                        one, holds files the session plays with in place of the game's, and saves/
#                        what the player's folder has before it
#   -D RESULTS=<dir>     emptied, then filled with what the game gives, under the same names
#   -D WORK=<dir>        emptied, then the player's folder, the log and the copy of the game played
#   -D LIMIT=<seconds>   for the game to play the session and quit
# =============================================================================

file(REMOVE_RECURSE "${RESULTS}" "${WORK}")
file(MAKE_DIRECTORY "${RESULTS}" "${WORK}")

# A copy of the game, whose assets the reference's own can replace: a number tuned in the game's
# file is no change of the code, and must not ask for a new reference.
cmake_path(GET GAME PARENT_PATH game_dir)
cmake_path(GET GAME FILENAME game_file)
cmake_path(GET GAME STEM LAST_ONLY game_name)
file(COPY "${GAME}" DESTINATION "${WORK}/game")
file(COPY "${game_dir}/assets/${game_name}" DESTINATION "${WORK}/game/assets")
if(IS_DIRECTORY "${REFERENCE}/assets")
    # Not file(COPY): it leaves a file that is there already with the same time, to the second.
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${REFERENCE}/assets" "${WORK}/game/assets/${game_name}"
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()

if(IS_DIRECTORY "${REFERENCE}/saves")
    file(COPY "${REFERENCE}/saves/" DESTINATION "${WORK}")
endif()

# lavapipe alone, whatever GPU the machine has: the captures are its pixels.
set(ENV{VK_LOADER_DRIVERS_SELECT} "*lvp*")

execute_process(
    COMMAND "${WORK}/game/${game_file}" --script "${REFERENCE}/session.txt" --save-dir "${WORK}"
    WORKING_DIRECTORY "${RESULTS}"
    OUTPUT_FILE "${RESULTS}/replies.jsonl"
    ERROR_FILE "${WORK}/stderr.txt"
    RESULT_VARIABLE game_result
    TIMEOUT ${LIMIT}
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

# The same files on both sides, but for what the session is played with.
file(GLOB expected RELATIVE "${REFERENCE}" "${REFERENCE}/*")
list(REMOVE_ITEM expected session.txt assets saves)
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
