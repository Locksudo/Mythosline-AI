# cli_validate_stage_six_warnings (BRIEF-S6-17; design section 18, D-060): what validate prints for
# stage six's two warnings, "names no entity" and "no pronoun". Run with cmake -P from tests/cli, as
# the command-line tests are, so the fixture is at fixtures/warnings.
#
#   -DENGINE=<path>    the engine executable
#   -DSCRATCH=<dir>    where each run's output is caught; removed after the runs
#
# Two runs of `validate fixtures/warnings`, each checked by tests/cli/run_engine.cmake against
# expected/validate_warnings.txt, which holds all seven warnings, each as
# file:line:column: warning: message: without --strict, exit code 0; with it, exit code 1.
#
# It is registered from tests/game/CMakeLists.txt with the cli label, since BRIEF-S6-17 may change
# tests/game/** and tests/cli/fixtures/warnings/** but not tests/cli/CMakeLists.txt.
cmake_minimum_required(VERSION 3.20)

foreach(required ENGINE SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "validate_stage_six_warnings.cmake needs -D${required}=...")
    endif()
endforeach()

get_filename_component(cli_dir "${CMAKE_CURRENT_LIST_DIR}/../cli" ABSOLUTE)
set(failed "")
foreach(run "plain|validate|fixtures/warnings|0" "strict|validate|fixtures/warnings|--strict|1")
    string(REPLACE "|" ";" parts "${run}")
    list(POP_FRONT parts name)
    list(POP_BACK parts exit_code)
    string(REPLACE ";" "|" args "${parts}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DENGINE=${ENGINE}" "-DARGS=${args}" "-DEXIT=${exit_code}"
                "-DSCRATCH=${SCRATCH}/${name}" "-DSTDOUT=${cli_dir}/expected/validate_warnings.txt"
                -P "${cli_dir}/run_engine.cmake"
        RESULT_VARIABLE code
    )
    if(NOT "${code}" STREQUAL "0")
        string(APPEND failed " ${name}")
    endif()
endforeach()
file(REMOVE_RECURSE "${SCRATCH}")

if(NOT failed STREQUAL "")
    message(FATAL_ERROR "mythosline validate fixtures/warnings failed in the run(s):${failed} (see above)")
endif()
