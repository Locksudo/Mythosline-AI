# Runs one of the app's test programs, for app_add_test (app_test.cmake), which cannot empty the
# test's directory before each run by itself.
#
#   cmake -DPROGRAM=<program> -DWORK=<directory> -P run_test.cmake
#
# Empties <directory>, making it if need be, then runs <program> and fails unless it exits with 0.
cmake_minimum_required(VERSION 3.20)

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
execute_process(COMMAND "${PROGRAM}" RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "${PROGRAM} ended with: ${result}")
endif()
