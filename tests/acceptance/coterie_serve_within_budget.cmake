# coterie_serve_within_budget: stage four's last "done when", its hardware budget: "mythosline serve
# stays within the hardware budget in section 3 playing the two-player test case". As
# serve_within_budget does for the sample's longest session, the client plays the two-player test
# case, scenes/tests/coterie.toml, through `mythosline serve --scripted ... --stats`, with the lines a
# person types at one terminal, written by acceptance_player_lines. It passes if the client exits 0,
# its last line is `State digest: <d>` with <d> the digest `mythosline test` prints for the file, so the
# whole session was played, and its standard error, which carries the engine's, is the two stats
# lines serve writes when the session ends, within the design's hardware budget (DESIGN.md section
# 3): the engine's peak resident memory above 0 and under 100 MB, and its slowest turn, not
# counting a model call (the scripted backend answers at once), under 50 ms in whole milliseconds.
# Both figures are the engine's own, with every message copied to each player who may see it; the
# client's memory is not counted. They are printed, shown with `ctest -V`, so they can be read on
# every platform.
#
# A turn is timed by the clock on the wall, so a machine that pauses can put one over the limit that the
# engine plays well within it. When the slowest turn is over, the session is played again, a second
# later, up to ten times in all, and one whole play must have every turn under the same 50 ms. The work
# is the same in every play, so a turn that is itself too slow is too slow each time, and still fails.
#
# A real machine of 1 virtual CPU and 512 MB is not available to CTest, so this test, like
# within_budget, proves the budget on the machine that runs the tests.
#   -DENGINE=<path>   the engine executable
#   -DSAMPLE=<dir>    examples/v5_sample
#   -DCOTERIE=<dir>   examples/v5_coterie
#   -DCLIENT=<path>   mythosline-client
#   -DLINES=<path>    acceptance_player_lines
#   -DWORK=<dir>      a scratch directory, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)
if(NOT DEFINED COTERIE)
    message(FATAL_ERROR "coterie_serve_within_budget.cmake needs -DCOTERIE=...")
endif()

set(memory_budget_mb 100)
set(turn_budget_ms 50)
set(most_plays 10)
set(case scenes/tests/coterie.toml)

engine_test_digests(EXPERIENCE "${COTERIE}")
if(NOT DEFINED engine_test_digest_${case})
    message(FATAL_ERROR "mythosline test printed no PASS line for ${case}")
endif()
set(digest "${engine_test_digest_${case}}")

player_lines(code err "${COTERIE}/${case}" "${WORK}/lines.txt" EXPERIENCE "${COTERIE}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines on ${case} exited with ${code}, expected 0:\n${err}")
endif()

foreach(play RANGE 1 ${most_plays})
    client_run(run "${COTERIE}/${case}" "${WORK}/lines.txt" STATS EXPERIENCE "${COTERIE}")
    string(REGEX REPLACE "\n$" "" shown "${run_err}")
    message("${shown}")  # the two figures, shown with ctest -V
    if(NOT run_code STREQUAL "0")
        message(FATAL_ERROR "the client exited with ${run_code}, expected 0\n"
                            "--- standard output ---\n${run_out}--- end ---")
    endif()
    last_line(last "${run_out}")
    if(NOT last STREQUAL "State digest: ${digest}")
        message(FATAL_ERROR "the last line is '${last}', not 'State digest: ${digest}' as mythosline test prints")
    endif()

    # serve writes the peak in whole megabytes, rounded up, and the slowest turn in milliseconds with
    # one decimal, as test --stats does; nothing else is on standard error.
    if(NOT run_err MATCHES "^peak memory: ([0-9]+) MB\nslowest turn: ([0-9]+)\\.([0-9]) ms\n$")
        message(FATAL_ERROR "standard error is not the two stats lines")
    endif()
    set(memory_mb "${CMAKE_MATCH_1}")
    set(turn_whole_ms "${CMAKE_MATCH_2}")
    set(turn_ms "${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")

    # 0 is what the engine writes when it cannot read the figure, which would prove nothing.
    if(memory_mb EQUAL 0)
        message(FATAL_ERROR "peak memory: the engine could not read it (0 MB)")
    endif()
    if(NOT memory_mb LESS memory_budget_mb)
        message(FATAL_ERROR "peak memory ${memory_mb} MB is not under the budget of ${memory_budget_mb} MB")
    endif()
    # Under 50 ms with one decimal is a whole part under 50: 49.9 is, 50.0 is not.
    if(turn_whole_ms LESS turn_budget_ms)
        break()
    endif()
    message("play ${play}: slowest turn ${turn_ms} ms is not under the budget of ${turn_budget_ms} ms")
    if(play EQUAL most_plays)
        message(FATAL_ERROR "no play of ${most_plays} has its slowest turn under the budget of ${turn_budget_ms} ms")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 1)
endforeach()
file(REMOVE_RECURSE "${WORK}")
