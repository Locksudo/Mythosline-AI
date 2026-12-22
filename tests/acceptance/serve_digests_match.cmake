# serve_digests_match: stage three's second "done when". For each test case `mythosline test
# <sample>` prints, in its order, acceptance_player_lines writes its player lines; a test case it
# refuses with exit code 3, as one that continues from its save part way through, is skipped, and
# for any other the client plays it through `mythosline serve --scripted` with those lines on its
# standard input. A run passes if the client exits 0 with nothing on standard error and its last
# line is `State digest: <d>`, with <d> the digest `mythosline test` prints for that file, and if its
# --log file shows a `turn_end` received for each of the lines, at least one: two test cases end
# on the digest they start on, so without that count a run that played none of their turns, or
# had every line refused, would pass too. The test passes only if every run passed, 8 test cases
# were played, and the one skipped is scenes/tests/session_ceiling.toml, so that a test case
# skipped by mistake cannot pass unseen.
# Each test case's result is printed on a line, shown with `ctest -V`. No network: the replies are
# the test cases', and ANTHROPIC_API_KEY is removed.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DCLIENT=<path>  mythosline-client
#   -DLINES=<path>   acceptance_player_lines
#   -DWORK=<dir>     a scratch directory, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)

set(expected_played 8)
set(expected_skipped scenes/tests/session_ceiling.toml)

engine_test_digests()

set(played 0)
set(skipped "")
set(failed "")
foreach(case IN LISTS engine_test_cases)
    set(digest "${engine_test_digest_${case}}")
    set(lines "${WORK}/lines.txt")
    file(REMOVE "${lines}")
    player_lines(code err "${SAMPLE}/${case}" "${lines}")
    if(code STREQUAL "3")
        if(EXISTS "${lines}")
            string(APPEND failed "${case}: acceptance_player_lines exited with 3 but wrote its lines\n")
        endif()
        list(APPEND skipped "${case}")
        message("skipped ${case}: it continues from its save")
        continue()
    endif()
    if(NOT code STREQUAL "0")
        string(APPEND failed "${case}: acceptance_player_lines exited with ${code}, expected 0 or 3:\n${err}")
        message("failed ${case}: its player lines could not be written")
        continue()
    endif()

    set(log "${WORK}/client.log")
    file(REMOVE "${log}")
    client_run(run "${SAMPLE}/${case}" "${lines}" LOG "${log}")
    set(why "")
    # The lines sent, one to a line feed, and the turn_ends received, one to a "< " line of the log.
    file(READ "${lines}" sent)
    string(REGEX REPLACE "[^\n]+" "" sent "${sent}")
    string(LENGTH "${sent}" sent)
    set(turn_ends 0)
    if(EXISTS "${log}")
        read_caught("${log}" logged log_cr)
        string(REGEX MATCHALL "\n< {\"type\":\"turn_end\"" received "\n${logged}")
        list(LENGTH received turn_ends)
    endif()
    if(sent EQUAL 0)
        string(APPEND why "acceptance_player_lines wrote no line; ")
    elseif(NOT turn_ends EQUAL sent)
        string(APPEND why "${turn_ends} turn_end messages for ${sent} player lines; ")
    endif()
    if(NOT run_code STREQUAL "0")
        string(APPEND why "exit code ${run_code}, expected 0; ")
    endif()
    if(NOT run_err STREQUAL "")
        string(APPEND why "standard error is not empty; ")
    endif()
    last_line(last "${run_out}")
    if(NOT last STREQUAL "State digest: ${digest}")
        string(APPEND why "the last line is '${last}', not 'State digest: ${digest}'; ")
    endif()
    if(why STREQUAL "")
        math(EXPR played "${played} + 1")
        message("played ${case} (state ${digest})")
    else()
        string(REGEX REPLACE "; $" "" why "${why}")
        string(APPEND failed "${case}: ${why}\n--- standard output ---\n${run_out}--- standard error ---\n${run_err}"
                             "--- end ---\n")
        message("failed ${case}: ${why}")
    endif()
endforeach()

if(NOT played EQUAL expected_played)
    string(APPEND failed "${played} test cases were played, expected ${expected_played}\n")
endif()
if(NOT skipped STREQUAL expected_skipped)
    string(REPLACE ";" ", " shown "${skipped}")
    string(APPEND failed "the test cases skipped are '${shown}', expected '${expected_skipped}'\n")
endif()
if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "the served digests do not match mythosline test's: see above")
endif()
file(REMOVE_RECURSE "${WORK}")
