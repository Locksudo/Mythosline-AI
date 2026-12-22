# coterie_validates_strict: stage five's first "done when" (design sections 2 and 18, D-060), for the
# two-player example: `mythosline validate examples/v5_coterie --strict` prints "no problems" and exits
# 0, as sample_validates_strict proves for the sample.
#   -DENGINE=<path>   the engine executable
#   -DSAMPLE=<dir>    examples/v5_sample
#   -DCOTERIE=<dir>   examples/v5_coterie
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED COTERIE)
    message(FATAL_ERROR "coterie_validates_strict.cmake needs -DCOTERIE=...")
endif()

engine_run(out code validate "${COTERIE}" --strict)
engine_expect("the output of validate --strict" "no problems\n" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "validate --strict exited with ${code}, expected 0")
endif()
