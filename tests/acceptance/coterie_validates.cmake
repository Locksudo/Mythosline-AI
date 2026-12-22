# coterie_validates: stage four's first "done when", for the two-player example: `mythosline validate
# examples/v5_coterie` prints "no problems" and exits 0, as sample_validates proves for the sample.
#   -DENGINE=<path>   the engine executable
#   -DSAMPLE=<dir>    examples/v5_sample
#   -DCOTERIE=<dir>   examples/v5_coterie
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED COTERIE)
    message(FATAL_ERROR "coterie_validates.cmake needs -DCOTERIE=...")
endif()

engine_run(out code validate "${COTERIE}")
engine_expect("the output of validate" "no problems\n" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "validate exited with ${code}, expected 0")
endif()
