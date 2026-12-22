# chronicle_scale_within_budget: the second part of the chronicle-scale test (BRIEF-S6-19, choice 1;
# design section 12), run after acceptance_chronicle_scale, which writes the grown copy of the V5
# starter and its chronicle (CTest's FIXTURES_REQUIRED). `mythosline test <it> --stats` passes, the
# chronicle, scenes/tests/chronicle.toml, among its test cases, and its two stats lines are within the
# design's hardware budget (DESIGN.md section 3): peak resident memory under 100 MB, and the slowest
# turn, not counting a model call (the scripted backend answers at once), under 50 ms. The chronicle's
# 204 turns carry their token figures, so the engine folds where it folded in the first part, and the
# test case's context_at_most holds every turn's estimate to the budget of 60,000 tokens.
#   -DENGINE=<path>     the engine executable
#   -DSAMPLE=<dir>      examples/v5_sample (not used; run_engine.cmake asks for it)
#   -DCHRONICLE=<dir>   the grown experience acceptance_chronicle_scale wrote
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

if(NOT DEFINED CHRONICLE)
    message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -DCHRONICLE=...")
endif()
if(NOT EXISTS "${CHRONICLE}/scenes/tests/chronicle.toml")
    message(FATAL_ERROR "${CHRONICLE}/scenes/tests/chronicle.toml is missing: run acceptance_chronicle_scale first")
endif()

set(memory_budget_mb 100)
set(turn_budget_ms 50)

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
if(NOT turn_whole_ms LESS turn_budget_ms)
    message(FATAL_ERROR "slowest turn ${turn_ms} ms is not under the budget of ${turn_budget_ms} ms")
endif()
