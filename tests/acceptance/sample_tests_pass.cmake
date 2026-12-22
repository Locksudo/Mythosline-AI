# sample_tests_pass: `mythosline test examples/v5_sample` exits 0 and prints exactly
# expected_test_output.txt, state digests included. The same file is expected on Windows and on
# Linux, so this test passing on both is the proof that the result is the same on both. Every
# line of that file was printed by the engine; a digest that differs on one platform is a bug in
# the engine, not in the file.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample
#   -DEXPECTED=<file>  expected_test_output.txt
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED EXPECTED)
    message(FATAL_ERROR "sample_tests_pass.cmake needs -DEXPECTED=...")
endif()

file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")

engine_run(out code test "${SAMPLE}")
engine_expect("the output of test" "${expected}" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "test exited with ${code}, expected 0")
endif()
