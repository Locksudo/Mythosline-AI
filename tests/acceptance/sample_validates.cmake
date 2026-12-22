# sample_validates: `mythosline validate examples/v5_sample` prints "no problems" and exits 0.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

engine_run(out code validate "${SAMPLE}")
engine_expect("the output of validate" "no problems\n" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "validate exited with ${code}, expected 0")
endif()
