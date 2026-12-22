# sample_validates_strict: stage five's first "done when" (design sections 2 and 18, D-060), for the
# sample: `mythosline validate examples/v5_sample --strict` prints "no problems" and exits 0, so no file
# has a problem and none of the five fixed warnings or the sample's own lint.toml rules gives a
# warning.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)

engine_run(out code validate "${SAMPLE}" --strict)
engine_expect("the output of validate --strict" "no problems\n" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "validate --strict exited with ${code}, expected 0")
endif()
