# chronicle_scale_within_budget: the second part of the chronicle-scale test (BRIEF-S6-19, choice 1;
# design section 12), run after acceptance_chronicle_scale, which writes the grown copy of the V5
# starter and its chronicle (CTest's FIXTURES_REQUIRED). `mythosline test <it> --stats` passes, the
# chronicle, scenes/tests/chronicle.toml, among its test cases, and its two stats lines are within the
# design's hardware budget (DESIGN.md section 3): peak resident memory under 100 MB, and the slowest
# turn, not counting a model call (the scripted backend answers at once), under 50 ms. The chronicle's
# 204 turns carry their token figures, so the engine folds where it folded in the first part, and the
# test case's context_at_most holds every turn's estimate to the budget of 60,000 tokens.
#
# The slowest turn it prints is timed once, by the clock on the wall, so a machine that pauses or a disk
# that is busy with other files can put a turn over the limit that the engine plays well within it. When
# it is over, acceptance_chronicle_turn_times plays the same test cases again, up to ten times, timing
# each turn, and every turn must take less than the same 50 ms in at least one play. The work is the
# same in every play, so a turn that is itself too slow is too slow each time, and still fails.
#   -DENGINE=<path>     the engine executable
#   -DSAMPLE=<dir>      examples/v5_sample (not used; run_engine.cmake asks for it)
#   -DCHRONICLE=<dir>   the grown experience acceptance_chronicle_scale wrote
#   -DTURN_TIMES=<path> the acceptance_chronicle_turn_times executable
#   -DWORK=<dir>        a scratch directory for it, replaced
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

foreach(required CHRONICLE TURN_TIMES WORK)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()
if(NOT EXISTS "${CHRONICLE}/scenes/tests/chronicle.toml")
    message(FATAL_ERROR "${CHRONICLE}/scenes/tests/chronicle.toml is missing: run acceptance_chronicle_scale first")
endif()

set(memory_budget_mb 100)
set(turn_budget_ms 50)
set(most_plays 10)

engine_run(out code test "${CHRONICLE}" --stats)
string(REGEX REPLACE "\n$" "" shown "${out}")
message("${shown}")  # shown with ctest -V, so the figures can be read on every platform
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "test --stats exited with ${code}, expected 0")
endif()
if(NOT out MATCHES "(^|\n)PASS scenes/tests/chronicle\\.toml \\(state [0-9a-f]+\\)\n")
    message(FATAL_ERROR "test printed no PASS line for scenes/tests/chronicle.toml")
endif()

# The program prints the peak in whole megabytes, rounded up, and the slowest turn in milliseconds
# with one decimal, as within_budget.cmake reads them.
if(NOT out MATCHES "\npeak memory: ([0-9]+) MB\nslowest turn: ([0-9]+)\\.([0-9]) ms\n$")
    message(FATAL_ERROR "the output does not end in the two stats lines")
endif()
set(memory_mb "${CMAKE_MATCH_1}")
set(turn_whole_ms "${CMAKE_MATCH_2}")
set(turn_ms "${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")

if(memory_mb EQUAL 0)
    message(FATAL_ERROR "peak memory: the engine could not read it (0 MB)")
endif()
if(NOT memory_mb LESS memory_budget_mb)
    message(FATAL_ERROR "peak memory ${memory_mb} MB is not under the budget of ${memory_budget_mb} MB")
endif()
if(turn_whole_ms LESS turn_budget_ms)
    return()
endif()

# A pause, or a slow turn? Play them again and see whether the same turn is slow each time.
message("slowest turn ${turn_ms} ms is not under the budget of ${turn_budget_ms} ms: timing each turn again")
execute_process(
    COMMAND "${TURN_TIMES}" "${CHRONICLE}" "${WORK}" ${turn_budget_ms} ${most_plays}
    RESULT_VARIABLE code
    OUTPUT_VARIABLE again
    ERROR_VARIABLE again
)
string(REPLACE "\r\n" "\n" again "${again}")
string(REGEX REPLACE "\n$" "" shown "${again}")
message("${shown}")
if(code STREQUAL "1")
    message(FATAL_ERROR "a turn is not under the budget of ${turn_budget_ms} ms in any of ${most_plays} plays")
elseif(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_chronicle_turn_times exited with ${code}, expected 0")
endif()
# What it timed is what `mythosline test` passed: the same test cases, ending in the same states.
string(REGEX MATCHALL "PASS [^\n]+ \\(state [0-9a-f]+\\)\n" passed "${out}")
string(REPLACE ";" "" passed "${passed}")
string(REPLACE "PASS " "" passed "${passed}")
string(FIND "${again}" "${passed}play 1: " at)
if(NOT at EQUAL 0)
    message(FATAL_ERROR "acceptance_chronicle_turn_times did not play the test cases that test passed")
endif()
