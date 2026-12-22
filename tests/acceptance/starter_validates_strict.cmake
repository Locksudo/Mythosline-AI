# starter_validates_strict: stage six's fifth "done when" (design section 2), its first half:
# `mythosline validate examples/v5_starter --strict` prints "no problems" and exits 0, so no file has a
# problem and none of the engine's seven warnings, the two of stage six included, or the starter's own
# lint.toml rules gives a warning.
#   -DENGINE=<path>   the engine executable
#   -DSAMPLE=<dir>    examples/v5_sample (not used; run_engine.cmake asks for it)
#   -DSTARTER=<dir>   examples/v5_starter
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED STARTER)
    message(FATAL_ERROR "starter_validates_strict.cmake needs -DSTARTER=...")
endif()
engine_run(out code validate "${STARTER}" --strict)
engine_expect("the output of validate --strict" "no problems\n" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "validate --strict exited with ${code}, expected 0")
endif()
