# Runs mythosline-client once for each of several cases, each through run_client.cmake against the
# stand-in engine, and fails if any case fails, after running them all (BRIEF-S6-15: each of its
# three tests is one CTest test that plays several sessions). Run with cmake -P from client/tests.
#
#   -DCLIENT=<path>        mythosline-client
#   -DFAKE=<path>          the stand-in engine, client_fake_engine
#   -DSCRATCH=<dir>        where each case's output is caught, in a directory of its own
#   -DCASES=<a|b|c>        the cases, separated by '|'. Case <name> plays scripts/<name>.txt with its
#                          standard input from input/<name>.txt, or from input/empty.txt if there
#                          is none, and must print exactly expected/<name>.txt and exit with 0
cmake_minimum_required(VERSION 3.20)

foreach(required CLIENT FAKE SCRATCH CASES)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "run_client_cases.cmake needs -D${required}=...")
    endif()
endforeach()

string(REPLACE "|" ";" cases "${CASES}")
set(failed "")
foreach(name IN LISTS cases)
    set(options -DCLIENT=${CLIENT} -DFAKE=${FAKE} -DEXIT=0 -DSCRATCH=${SCRATCH}/${name}
                -DSTDOUT=${CMAKE_CURRENT_LIST_DIR}/expected/${name}.txt)
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/input/${name}.txt")
        list(APPEND options -DSTDIN=${CMAKE_CURRENT_LIST_DIR}/input/${name}.txt)
    endif()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" ${options} "-DARGS=<fake>|scripts/${name}.txt"
                -P "${CMAKE_CURRENT_LIST_DIR}/run_client.cmake"
        RESULT_VARIABLE code
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(code EQUAL 0)
        message("PASS ${name}")
    else()
        message("FAIL ${name}\n${out}${err}")
        list(APPEND failed "${name}")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    string(REPLACE ";" ", " failed "${failed}")
    message(FATAL_ERROR "cases failed: ${failed}")
endif()
