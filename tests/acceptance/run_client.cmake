# Included by each stage-three and stage-four acceptance script (BRIEF-S3-06, BRIEF-S4-07): runs
# the client, or the engine alone, against the built engine's `serve --scripted` on one of an
# experience's test cases, runs the helper that writes a test case's player lines, and reads the
# digests `mythosline test` prints. Each takes the experience with EXPERIENCE <dir>, and uses the sample
# without it. Includes run_engine.cmake, so ENGINE, SAMPLE, engine_run and engine_expect are there
# too.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DCLIENT=<path>  mythosline-client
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

# engine_test_digests([EXPERIENCE <dir>]): runs `mythosline test <experience>` once through
# engine_run, which must exit 0, and reads its `PASS <path> (state <digest>)` lines: sets
# engine_test_cases to the paths in the order printed, and engine_test_digest_<path> to each one's
# digest. These are the digests "that mythosline test prints". The experience is the sample unless
# EXPERIENCE gives another.
macro(engine_test_digests)
    cmake_parse_arguments(engine_test_arg "" "EXPERIENCE" "" ${ARGN})
    if(DEFINED engine_test_arg_EXPERIENCE)
        set(engine_test_experience "${engine_test_arg_EXPERIENCE}")
    else()
        set(engine_test_experience "${SAMPLE}")
    endif()
    engine_run(engine_test_out engine_test_code test "${engine_test_experience}")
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

# player_lines(<code variable> <error variable> <test case> <output file> [EXPERIENCE <dir>]
#              [TURNS]): runs the helper on the experience, the sample unless EXPERIENCE gives
# another, and the test case, which writes the test case's player lines to the output file: as a
# person types them into the client, or with TURNS as API `turn` messages for `mythosline serve`. Sets
# the two variables to its exit code (0 written, 3 it continues from its save, 1 anything else) and
# to what it wrote on standard error.
function(player_lines code_var err_var test_case output)
    cmake_parse_arguments(PARSE_ARGV 4 arg "TURNS" "EXPERIENCE" "")
    set(experience "${SAMPLE}")
    if(DEFINED arg_EXPERIENCE)
        set(experience "${arg_EXPERIENCE}")
    endif()
    set(turns "")
    if(arg_TURNS)
        set(turns --turns)
    endif()
    execute_process(
        COMMAND "${LINES}" "${experience}" "${test_case}" "${output}" ${turns}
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

# caught_run(<prefix> <program name> <input file> <command>...): runs the command once, with the
# input file as its standard input and no ANTHROPIC_API_KEY in its environment, so no run can reach
# the network. Standard output and standard error are caught in files, as execute_process's
# OUTPUT_VARIABLE drops the \r of every \r\n and would hide one. A carriage return in either fails
# the script; otherwise sets <prefix>_out and <prefix>_err to them, with \r\n turned into \n, and
# <prefix>_code to the exit code.
function(caught_run prefix name input)
    unset(ENV{ANTHROPIC_API_KEY})
    execute_process(
        COMMAND ${ARGN}
        INPUT_FILE "${input}"
        RESULT_VARIABLE code
        OUTPUT_FILE "${WORK}/stdout"
        ERROR_FILE "${WORK}/stderr"
    )
    read_caught("${WORK}/stdout" out out_cr)
    read_caught("${WORK}/stderr" err err_cr)
    set(args "${ARGN}")
    list(REMOVE_AT args 0)
    string(REPLACE ";" " " shown "${args}")
    if(out_cr)
        message(FATAL_ERROR "${name} ${shown}: standard output has a carriage return")
    endif()
    if(err_cr)
        message(FATAL_ERROR "${name} ${shown}: standard error has a carriage return")
    endif()
    set(${prefix}_out "${out}" PARENT_SCOPE)
    set(${prefix}_err "${err}" PARENT_SCOPE)
    set(${prefix}_code "${code}" PARENT_SCOPE)
endfunction()

# client_run(<prefix> <test case> <input file> [LOG <file>] [STATS] [EXPERIENCE <dir>])
# Runs `<client> [--log <file>] <engine> <experience> --scripted <test case> [--stats]` once through
# caught_run, the experience the sample unless EXPERIENCE gives another, with the input file as its
# standard input and no ANTHROPIC_API_KEY in the environment the client passes on to the engine.
# Sets <prefix>_out, <prefix>_err and <prefix>_code as caught_run does.
function(client_run prefix test_case input)
    cmake_parse_arguments(PARSE_ARGV 3 arg "STATS" "LOG;EXPERIENCE" "")
    set(experience "${SAMPLE}")
    if(DEFINED arg_EXPERIENCE)
        set(experience "${arg_EXPERIENCE}")
    endif()
    set(args "")
    if(DEFINED arg_LOG)
        list(APPEND args --log "${arg_LOG}")
    endif()
    list(APPEND args "${ENGINE}" "${experience}" --scripted "${test_case}")
    if(arg_STATS)
        list(APPEND args --stats)
    endif()
    caught_run(run mythosline-client "${input}" "${CLIENT}" ${args})
    set(${prefix}_out "${run_out}" PARENT_SCOPE)
    set(${prefix}_err "${run_err}" PARENT_SCOPE)
    set(${prefix}_code "${run_code}" PARENT_SCOPE)
endfunction()

# serve_run(<prefix> <test case> <input file> [EXPERIENCE <dir>])
# Runs `<engine> serve <experience> --scripted <test case>` once through caught_run, the
# experience the sample unless EXPERIENCE gives another, with the input file, the test case's turns
# as player_lines writes them with TURNS, as its standard input: the engine alone, with no client
# between it and the script. Sets <prefix>_out, <prefix>_err and <prefix>_code as caught_run does.
function(serve_run prefix test_case input)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "EXPERIENCE" "")
    set(experience "${SAMPLE}")
    if(DEFINED arg_EXPERIENCE)
        set(experience "${arg_EXPERIENCE}")
    endif()
    caught_run(run mythosline "${input}" "${ENGINE}" serve "${experience}" --scripted "${test_case}")
    set(${prefix}_out "${run_out}" PARENT_SCOPE)
    set(${prefix}_err "${run_err}" PARENT_SCOPE)
    set(${prefix}_code "${run_code}" PARENT_SCOPE)
endfunction()

# last_line(<variable> <text>): the last line of `text`, without its \n.
function(last_line variable text)
    string(REGEX REPLACE "\n$" "" text "${text}")
    string(FIND "${text}" "\n" last_end REVERSE)
    math(EXPR start "${last_end} + 1")
    string(SUBSTRING "${text}" ${start} -1 line)
    set(${variable} "${line}" PARENT_SCOPE)
endfunction()
