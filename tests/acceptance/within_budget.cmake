# within_budget: `mythosline test examples/v5_sample --stats` passes, and its two stats lines are within
# the design's hardware budget (DESIGN.md section 3): peak resident memory under 100 MB, and the
# slowest turn, not counting a model call (the scripted backend answers at once), under 50 ms.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

set(memory_budget_mb 100)
set(turn_budget_ms 50)

engine_run(out code test "${SAMPLE}" --stats)
string(REGEX REPLACE "\n$" "" shown "${out}")
message("${shown}")  # shown with ctest -V, so the figures can be read on every platform
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "test --stats exited with ${code}, expected 0")
endif()

# The program prints the peak in whole megabytes, rounded up, and the slowest turn in milliseconds
# with one decimal.
if(NOT out MATCHES "\npeak memory: ([0-9]+) MB\nslowest turn: ([0-9]+)\\.([0-9]) ms\n$")
    message(FATAL_ERROR "the output does not end in the two stats lines")
endif()
set(memory_mb "${CMAKE_MATCH_1}")
set(turn_whole_ms "${CMAKE_MATCH_2}")
set(turn_ms "${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")

# 0 is what the program prints when it cannot read the figure, which would prove nothing.
if(memory_mb EQUAL 0)
    message(FATAL_ERROR "peak memory: the engine could not read it (0 MB)")
endif()
if(NOT memory_mb LESS memory_budget_mb)
    message(FATAL_ERROR "peak memory ${memory_mb} MB is not under the budget of ${memory_budget_mb} MB")
endif()
# Under 50 ms with one decimal is a whole part under 50: 49.9 is, 50.0 is not.
if(NOT turn_whole_ms LESS turn_budget_ms)
    message(FATAL_ERROR "slowest turn ${turn_ms} ms is not under the budget of ${turn_budget_ms} ms")
endif()
