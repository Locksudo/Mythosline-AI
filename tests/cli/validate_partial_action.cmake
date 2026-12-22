# cli_validate_partial_action (BRIEF-S5-05; design section 18, D-026): an action file with a problem
# of its own leaves its script's check of parameters undone, as a note at the script's 1:1, and the
# script is still loaded. Run with cmake -P from tests/cli, so fixtures are at fixtures/<name>.
#
#   -DENGINE=<path>    the engine executable
#   -DSCRATCH=<dir>    where each run's output is caught; removed after the runs
#
# Two runs of `validate <fixture> --only rules`, each checked by run_engine.cmake: on
# fixtures/partial_action, whose rules/actions/check.toml declares a parameter of an unknown kind,
# the problem and the note (expected/validate_partial_action.txt); and on
# fixtures/partial_action_script, the same with a Lua syntax error in rules/actions/check.lua, which
# adds that problem and so shows the script was loaded (expected/validate_partial_action_script.txt).
# Both exit with code 1.
cmake_minimum_required(VERSION 3.20)

foreach(required ENGINE SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "validate_partial_action.cmake needs -D${required}=...")
    endif()
endforeach()

set(failed "")
foreach(fixture partial_action partial_action_script)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DENGINE=${ENGINE}" "-DARGS=validate|fixtures/${fixture}|--only|rules" -DEXIT=1
                "-DSCRATCH=${SCRATCH}/${fixture}" "-DSTDOUT=${CMAKE_CURRENT_LIST_DIR}/expected/validate_${fixture}.txt"
                -P "${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake"
        RESULT_VARIABLE code
    )
    if(NOT "${code}" STREQUAL "0")
        string(APPEND failed " ${fixture}")
    endif()
endforeach()
file(REMOVE_RECURSE "${SCRATCH}")

if(NOT failed STREQUAL "")
    message(FATAL_ERROR "mythosline validate --only rules failed on:${failed} (see above)")
endif()
