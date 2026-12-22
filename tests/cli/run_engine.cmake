# Runs the built engine once and checks what it did (BRIEF-S1-09). Run with cmake -P from
# tests/cli, so fixture paths are fixtures/<name>.
#
#   -DENGINE=<path>    the engine executable
#   -DARGS=<a|b|c>     its arguments, separated by '|' (a ';' would split the add_test command)
#   -DEXIT=<n>         the exit code it must return
#   -DSCRATCH=<dir>    where its output is caught, in files; removed after the run
#   -DSTDOUT=<file>    what standard output must be; without it, standard output must be empty
#   -DSTDERR=<file>    what standard error must be; without it, standard error must be empty
#   -DSTDIN=<file>     standard input; without it, input/empty.txt
#   -DSTATS=ON         standard output must end in the two --stats lines, checked by their form
#                      and then left out of the comparison, as their numbers vary
#   -DSTATS_STDERR=ON  the same for standard error, where serve writes them (BRIEF-S3-05)
#   -DSTART_FAILURE=<reason>
#                      serve could not start, for a reason whose text differs between platforms:
#                      standard error must be one line, and standard output one error of kind
#                      failed holding it (BRIEF-S3-05) and the reason's word (BRIEF-S7-10); STDOUT and
#                      STDERR are not given with it
#   -DABSENT=<path>    removed before the run, and must not exist after it
#   -DAPI_KEY=<text>   ANTHROPIC_API_KEY for the run; only for a build without the Anthropic backend,
#                      or for a run that stops before it could call the model (BRIEF-S6-05)
#   -DCOPY_FROM=<dir> -DCOPY_TO=<dir>
#                      COPY_TO is replaced by a copy of the files in COPY_FROM before the run, must
#                      hold exactly those files, each unchanged, after it, and is then removed
#                      (BRIEF-S6-05: a save the engine must refuse and leave as it was)
#
# Output is compared after turning \r\n into \n, as the brief asks, though the program writes \n on
# Windows too: a carriage return in its raw output is a failure of its own. The output is caught in
# files because execute_process's OUTPUT_VARIABLE drops the \r of every \r\n, and would hide one.
# Without API_KEY, ANTHROPIC_API_KEY is removed from the environment, so no test can reach the
# network.
cmake_minimum_required(VERSION 3.20)  # current policies: if() does not dereference quoted text

foreach(required ENGINE EXIT SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "run_engine.cmake needs -D${required}=...")
    endif()
endforeach()

string(REPLACE "|" ";" args "${ARGS}")
if(DEFINED API_KEY)
    set(ENV{ANTHROPIC_API_KEY} "${API_KEY}")
else()
    unset(ENV{ANTHROPIC_API_KEY})
endif()

if(DEFINED ABSENT)
    file(REMOVE_RECURSE "${ABSENT}")
endif()

if(DEFINED COPY_FROM)
    file(REMOVE_RECURSE "${COPY_TO}")
    file(MAKE_DIRECTORY "${COPY_TO}")
    file(GLOB copied_files RELATIVE "${COPY_FROM}" "${COPY_FROM}/*")
    list(SORT copied_files)
    foreach(copied IN LISTS copied_files)
        file(COPY_FILE "${COPY_FROM}/${copied}" "${COPY_TO}/${copied}")
    endforeach()
endif()

if(DEFINED STDIN)
    set(input "${STDIN}")
else()
    set(input "${CMAKE_CURRENT_LIST_DIR}/input/empty.txt")
endif()

file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")
execute_process(
    COMMAND "${ENGINE}" ${args}
    INPUT_FILE "${input}"
    RESULT_VARIABLE code
    OUTPUT_FILE "${SCRATCH}/stdout"
    ERROR_FILE "${SCRATCH}/stderr"
)
set(failed "")
# As hexadecimal, since a plain file(READ) drops the \r of a \r\n too: a 0d byte is a carriage return.
file(READ "${SCRATCH}/stdout" out HEX)
if(out MATCHES "^(..)*0d")
    string(APPEND failed "standard output has a carriage return\n")
endif()
file(READ "${SCRATCH}/stderr" err HEX)
if(err MATCHES "^(..)*0d")
    string(APPEND failed "standard error has a carriage return\n")
endif()
file(READ "${SCRATCH}/stdout" out)
file(READ "${SCRATCH}/stderr" err)
file(REMOVE_RECURSE "${SCRATCH}")
string(REPLACE "\r\n" "\n" out "${out}")
string(REPLACE "\r\n" "\n" err "${err}")

if(NOT "${code}" STREQUAL "${EXIT}")
    string(APPEND failed "exit code ${code}, expected ${EXIT}\n")
endif()

# The two --stats lines at the end of a stream: at least 1 MB, as it is rounded up, and under the
# design's budget of 100 MB.
set(stats_lines "peak memory: [1-9][0-9]? MB\nslowest turn: [0-9]+\\.[0-9] ms\n$")
if(STATS)
    if(out MATCHES "^(.*\n)?${stats_lines}")
        set(out "${CMAKE_MATCH_1}")
    else()
        string(APPEND failed "standard output does not end in the two --stats lines\n")
    endif()
endif()
if(STATS_STDERR)
    if(err MATCHES "^(.*\n)?${stats_lines}")
        set(err "${CMAKE_MATCH_1}")
    else()
        string(APPEND failed "standard error does not end in the two --stats lines\n")
    endif()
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
if(NOT DEFINED STDERR)
    set(STDERR "")
endif()
if(DEFINED START_FAILURE)
    # The reason holds no quote and no backslash, so the JSON string is the line itself.
    if(err MATCHES "^([^\n\"\\]+)\n$")
        set(wanted "{\"type\":\"error\",\"kind\":\"failed\",\"text\":\"${CMAKE_MATCH_1}\",\"reason\":\"${START_FAILURE}\"}\n")
        if(NOT out STREQUAL wanted)
            string(APPEND failed "standard output is not one error of kind failed holding standard error's line\n"
                   "--- actual ---\n${out}--- end ---\n")
        endif()
    else()
        string(APPEND failed "standard error is not one line\n--- actual ---\n${err}--- end ---\n")
    endif()
else()
    compare_output("standard output" "${out}" "${STDOUT}")
    compare_output("standard error" "${err}" "${STDERR}")
endif()

if(DEFINED ABSENT AND EXISTS "${ABSENT}")
    string(APPEND failed "${ABSENT} exists after the run\n")
endif()

if(DEFINED COPY_FROM)
    file(GLOB left RELATIVE "${COPY_TO}" "${COPY_TO}/*")
    list(SORT left)
    if(NOT left STREQUAL copied_files)
        string(APPEND failed "${COPY_TO} holds ${left} after the run, not ${copied_files}\n")
    endif()
    foreach(copied IN LISTS copied_files)
        file(READ "${COPY_FROM}/${copied}" before HEX)
        set(after "")
        if(EXISTS "${COPY_TO}/${copied}")
            file(READ "${COPY_TO}/${copied}" after HEX)
        endif()
        if(NOT after STREQUAL before)
            string(APPEND failed "${COPY_TO}/${copied} changed in the run\n")
        endif()
    endforeach()
    file(REMOVE_RECURSE "${COPY_TO}")
endif()

if(NOT failed STREQUAL "")
    string(REPLACE "|" " " shown "${ARGS}")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "mythosline ${shown}: see above")
endif()
