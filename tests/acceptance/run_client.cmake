# Included by each stage-three acceptance script (BRIEF-S3-06): runs the client against the built
# engine's `serve --scripted` on one of the sample's test cases, runs the helper that writes a test
# case's player lines, and reads the digests `engine test` prints. Includes run_engine.cmake, so
# ENGINE, SAMPLE, engine_run and engine_expect are there too.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DCLIENT=<path>  engine-client
#   -DLINES=<path>   acceptance_player_lines
#   -DWORK=<dir>     the script's scratch directory, in the build tree; made empty here
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

foreach(required CLIENT LINES WORK)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# engine_test_digests(): runs `engine test <sample>` once through engine_run, which must exit 0,
# and reads its `PASS <path> (state <digest>)` lines: sets engine_test_cases to the paths in the
# order printed, and engine_test_digest_<path> to each one's digest. These are the digests "that
# engine test prints".
macro(engine_test_digests)
    engine_run(engine_test_out engine_test_code test "${SAMPLE}")
    if(NOT engine_test_code STREQUAL "0")
        message(FATAL_ERROR "test exited with ${engine_test_code}, expected 0:\n${engine_test_out}")
    endif()
    set(engine_test_cases "")
    string(REGEX MATCHALL "PASS [^\n]+ \\(state [0-9a-f]+\\)\n" engine_test_lines "${engine_test_out}")
    foreach(engine_test_line IN LISTS engine_test_lines)
        if(NOT engine_test_line MATCHES "^PASS ([^\n]+) \\(state ([0-9a-f]+)\\)\n$")
            message(FATAL_ERROR "cannot read '${engine_test_line}'")
        endif()
        list(APPEND engine_test_cases "${CMAKE_MATCH_1}")
        set("engine_test_digest_${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
    endforeach()
    if(engine_test_cases STREQUAL "")
        message(FATAL_ERROR "test printed no PASS line:\n${engine_test_out}")
    endif()
endmacro()

# player_lines(<code variable> <error variable> <test case> <output file>): runs the helper on the
# sample and the test case, which writes the test case's player lines to the output file. Sets the
# two variables to its exit code (0 written, 3 it continues from its save, 1 anything else) and to
# what it wrote on standard error.
function(player_lines code_var err_var test_case output)
    execute_process(
        COMMAND "${LINES}" "${SAMPLE}" "${test_case}" "${output}"
        RESULT_VARIABLE code
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
    )
    if(NOT out STREQUAL "")
        message(FATAL_ERROR "acceptance_player_lines wrote to standard output:\n${out}")
    endif()
    set(${code_var} "${code}" PARENT_SCOPE)
    set(${err_var} "${err}" PARENT_SCOPE)
endfunction()

# Reads `file` into `variable` with each \r\n turned into \n, and sets `cr_variable` true if the
# file holds a carriage return anywhere: read as hexadecimal, split into one list item a byte, since
# a regular expression repeated over every byte of a long output runs out of stack.
function(read_caught file variable cr_variable)
    file(READ "${file}" bytes HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "\\1;" bytes "${bytes}")
    list(FIND bytes "0d" carriage_return)
    if(carriage_return EQUAL -1)
        set(${cr_variable} FALSE PARENT_SCOPE)
    else()
        set(${cr_variable} TRUE PARENT_SCOPE)
    endif()
    file(READ "${file}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    set(${variable} "${text}" PARENT_SCOPE)
endfunction()

# client_run(<prefix> <test case> <input file> [LOG <file>] [STATS])
# Runs `<client> [--log <file>] <engine> <sample> --scripted <test case> [--stats]` once, with the
# input file as its standard input and no ANTHROPIC_API_KEY in the environment the client passes on
# to the engine, so no run can reach the network. Standard output and standard error are caught in
# files, as execute_process's OUTPUT_VARIABLE drops the \r of every \r\n and would hide one. A
# carriage return in either fails the script; otherwise sets <prefix>_out and <prefix>_err to them,
# with \r\n turned into \n, and <prefix>_code to the exit code.
function(client_run prefix test_case input)
    cmake_parse_arguments(PARSE_ARGV 3 arg "STATS" "LOG" "")
    unset(ENV{ANTHROPIC_API_KEY})
    set(args "")
    if(DEFINED arg_LOG)
        list(APPEND args --log "${arg_LOG}")
    endif()
    list(APPEND args "${ENGINE}" "${SAMPLE}" --scripted "${test_case}")
    if(arg_STATS)
        list(APPEND args --stats)
    endif()
    execute_process(
        COMMAND "${CLIENT}" ${args}
        INPUT_FILE "${input}"
        RESULT_VARIABLE code
        OUTPUT_FILE "${WORK}/stdout"
        ERROR_FILE "${WORK}/stderr"
    )
    read_caught("${WORK}/stdout" out out_cr)
    read_caught("${WORK}/stderr" err err_cr)
    string(REPLACE ";" " " shown "${args}")
    if(out_cr)
        message(FATAL_ERROR "engine-client ${shown}: standard output has a carriage return")
    endif()
    if(err_cr)
        message(FATAL_ERROR "engine-client ${shown}: standard error has a carriage return")
    endif()
    set(${prefix}_out "${out}" PARENT_SCOPE)
    set(${prefix}_err "${err}" PARENT_SCOPE)
    set(${prefix}_code "${code}" PARENT_SCOPE)
endfunction()

# last_line(<variable> <text>): the last line of `text`, without its \n.
function(last_line variable text)
    string(REGEX REPLACE "\n$" "" text "${text}")
    string(FIND "${text}" "\n" last_end REVERSE)
    math(EXPR start "${last_end} + 1")
    string(SUBSTRING "${text}" ${start} -1 line)
    set(${variable} "${line}" PARENT_SCOPE)
endfunction()
