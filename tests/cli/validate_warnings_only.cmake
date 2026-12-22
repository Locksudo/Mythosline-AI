# cli_validate_warnings_only (BRIEF-S5-07; design section 18, D-060): --strict fails only on the
# warnings --only prints. Run with cmake -P from tests/cli, so fixtures are at fixtures/<name>.
#
#   -DENGINE=<path>    the engine executable
#   -DSCRATCH=<dir>    where each run's output is caught; removed after the runs
#
# Two runs of `validate fixtures/warnings --strict`, each checked by run_engine.cmake: with
# `--only rules`, only the two warnings in rules/ (expected/validate_warnings_only_rules.txt), exit
# code 1; and with `--only characters`, a directory that holds none of the fixture's five warnings,
# `no problems` (expected/no_problems.txt), exit code 0.
cmake_minimum_required(VERSION 3.20)

foreach(required ENGINE SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "validate_warnings_only.cmake needs -D${required}=...")
    endif()
endforeach()

set(failed "")
foreach(run "rules|1|validate_warnings_only_rules.txt" "characters|0|no_problems.txt")
    string(REPLACE "|" ";" parts "${run}")
    list(GET parts 0 directory)
    list(GET parts 1 exit_code)
    list(GET parts 2 expected)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DENGINE=${ENGINE}" "-DARGS=validate|fixtures/warnings|--only|${directory}|--strict"
                "-DEXIT=${exit_code}" "-DSCRATCH=${SCRATCH}/${directory}" "-DSTDOUT=${CMAKE_CURRENT_LIST_DIR}/expected/${expected}"
                -P "${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake"
        RESULT_VARIABLE code
    )
    if(NOT "${code}" STREQUAL "0")
        string(APPEND failed " --only ${directory}")
    endif()
endforeach()
file(REMOVE_RECURSE "${SCRATCH}")

if(NOT failed STREQUAL "")
    message(FATAL_ERROR "mythosline validate fixtures/warnings --strict failed with:${failed} (see above)")
endif()
