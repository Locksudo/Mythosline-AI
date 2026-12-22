# Runs mythosline-client once and checks what it did (BRIEF-S3-02), in the manner of
# tests/cli/run_engine.cmake. Run with cmake -P from client/tests, so a script's path is
# scripts/<name>.
#
#   -DCLIENT=<path>          mythosline-client
#   -DFAKE=<path>            the stand-in engine, client_fake_engine: put for each <fake> in ARGS
#   -DARGS=<a|b|c>           the client's arguments, separated by '|' (a ';' would split the add_test
#                            command); <log> in them is the path of the --log file
#   -DEXIT=<n>               the exit code it must return
#   -DSCRATCH=<dir>          where its output and its --log file are caught; removed after the run
#   -DSTDIN=<file>           its standard input; without it, input/empty.txt
#   -DSTDOUT=<file>          what standard output must be; without it, standard output must be empty
#   -DSTDERR=<file>          what standard error must be; without it, standard error must be empty
#   -DSTDERR_MATCHES=<regex> in place of STDERR: standard error must be one line, whose text without
#                            its \n matches this regular expression
#   -DLOG=<file>             what the --log file must be; the file is made, holding stale lines,
#                            before the run
#
# Output is compared after turning \r\n into \n, though the client writes \n on Windows too: a
# carriage return in standard output, standard error or the --log file is a failure of its own.
# Each is caught in a file, as execute_process's OUTPUT_VARIABLE drops the \r of every \r\n and
# would hide one. ANTHROPIC_API_KEY is removed from the environment the client and the stand-in
# inherit.
cmake_minimum_required(VERSION 3.20)  # current policies: if() does not dereference quoted text

foreach(required CLIENT FAKE EXIT SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "run_client.cmake needs -D${required}=...")
    endif()
endforeach()
unset(ENV{ANTHROPIC_API_KEY})

file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")
set(log "${SCRATCH}/log")
# A --log file that is compared exists before the run, holding more stale bytes than the expected
# file, so that a client that appends to it, or writes over it without emptying it, fails.
if(DEFINED LOG)
    file(SIZE "${LOG}" expected_size)
    math(EXPR stale_count "${expected_size} / 6 + 2")
    string(REPEAT "stale\n" ${stale_count} stale)
    file(WRITE "${log}" "${stale}")
endif()

# An argument may end in a backslash only if it is the last: a list cannot hold "\;" otherwise.
set(args "")
string(REPLACE "|" ";" given "${ARGS}")
foreach(a IN LISTS given)
    string(REPLACE "<fake>" "${FAKE}" a "${a}")
    string(REPLACE "<log>" "${log}" a "${a}")
    list(APPEND args "${a}")
endforeach()

if(DEFINED STDIN)
    set(input "${STDIN}")
else()
    set(input "${CMAKE_CURRENT_LIST_DIR}/input/empty.txt")
endif()

execute_process(
    COMMAND "${CLIENT}" ${args}
    INPUT_FILE "${input}"
    RESULT_VARIABLE code
    OUTPUT_FILE "${SCRATCH}/stdout"
    ERROR_FILE "${SCRATCH}/stderr"
)
set(failed "")

# Reads `file` into `variable` with \r\n turned into \n, first failing on any carriage return in
# it: read as hexadecimal, since a plain file(READ) drops the \r of a \r\n too, and split into one
# list item a byte, since a regular expression repeated over every byte of a long output runs out
# of stack.
function(read_caught label file variable)
    file(READ "${file}" bytes HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "\\1;" bytes "${bytes}")
    list(FIND bytes "0d" carriage_return)
    if(NOT carriage_return EQUAL -1)
        set(failed "${failed}${label} has a carriage return\n" PARENT_SCOPE)
    endif()
    file(READ "${file}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    set(${variable} "${text}" PARENT_SCOPE)
endfunction()

read_caught("standard output" "${SCRATCH}/stdout" out)
read_caught("standard error" "${SCRATCH}/stderr" err)
set(logged "")
if(DEFINED LOG)
    if(EXISTS "${log}")
        read_caught("the --log file" "${log}" logged)
    else()
        string(APPEND failed "there is no --log file\n")
    endif()
endif()
file(REMOVE_RECURSE "${SCRATCH}")

if(NOT "${code}" STREQUAL "${EXIT}")
    string(APPEND failed "exit code ${code}, expected ${EXIT}\n")
endif()

# Compares `actual` with the file `expected_file`, or with nothing if no file is given.
function(compare_output label actual expected_file)
    set(expected "")
    if(NOT "${expected_file}" STREQUAL "")
        file(READ "${expected_file}" expected)
        string(REPLACE "\r\n" "\n" expected "${expected}")
    endif()
    if(NOT "${actual}" STREQUAL "${expected}")
        set(failed "${failed}${label} differs\n--- expected ---\n${expected}--- actual ---\n${actual}--- end ---\n"
            PARENT_SCOPE)
    endif()
endfunction()

if(NOT DEFINED STDOUT)
    set(STDOUT "")
endif()
compare_output("standard output" "${out}" "${STDOUT}")
if(DEFINED STDERR_MATCHES)
    # One line, ending in \n, that matches it without its \n.
    string(REGEX REPLACE "\n$" "" one_line "${err}")
    string(FIND "${one_line}" "\n" inner_line_end)
    if(one_line STREQUAL err OR NOT inner_line_end EQUAL -1 OR NOT one_line MATCHES "${STDERR_MATCHES}")
        string(APPEND failed "standard error is not one line that matches ${STDERR_MATCHES}\n"
                             "--- actual ---\n${err}--- end ---\n")
    endif()
else()
    if(NOT DEFINED STDERR)
        set(STDERR "")
    endif()
    compare_output("standard error" "${err}" "${STDERR}")
endif()
if(DEFINED LOG)
    compare_output("the --log file" "${logged}" "${LOG}")
endif()

if(NOT failed STREQUAL "")
    string(REPLACE "|" " " shown "${ARGS}")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "mythosline-client ${shown}: see above")
endif()
