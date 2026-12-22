# Included by each acceptance script: runs the built engine and hands back what it printed.
cmake_minimum_required(VERSION 3.20)  # current policies: if() does not dereference quoted text

foreach(required ENGINE SAMPLE)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

# engine_run(<output variable> <exit code variable> <argument>...)
# Runs the engine with the arguments and no ANTHROPIC_API_KEY, so nothing it does can reach the
# network. Sets the output variable to its standard output with each \r\n turned into \n, and the
# exit code variable to its exit code. Anything on standard error fails the run: validate and test
# write only to standard output.
function(engine_run output_var code_var)
    unset(ENV{ANTHROPIC_API_KEY})
    execute_process(
        COMMAND "${ENGINE}" ${ARGN}
        RESULT_VARIABLE code
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
    )
    string(REPLACE "\r\n" "\n" out "${out}")
    if(NOT err STREQUAL "")
        string(REPLACE ";" " " shown "${ARGN}")
        message(FATAL_ERROR "mythosline ${shown} wrote to standard error:\n${err}")
    endif()
    set(${output_var} "${out}" PARENT_SCOPE)
    set(${code_var} "${code}" PARENT_SCOPE)
endfunction()

# engine_expect(<label> <expected text> <actual text>): fails, showing both, if they differ.
function(engine_expect label expected actual)
    if(NOT actual STREQUAL expected)
        message("${label} differs\n--- expected ---\n${expected}--- actual ---\n${actual}--- end ---")
        message(FATAL_ERROR "${label} differs: see above")
    endif()
endfunction()
