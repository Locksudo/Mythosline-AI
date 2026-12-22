# starter_tests_pass: `mythosline test examples/v5_starter` exits 0 and prints exactly
# expected_starter_test_output.txt, state digests included: the starter's scripted session zero
# (scenes/tests/session_zero.toml), a session on the world it made after a resume, and every other
# test case pass, with the same digests on Windows and on Linux, as sample_tests_pass proves for the
# sample.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample (not used; run_engine.cmake asks for it)
#   -DSTARTER=<dir>    examples/v5_starter
#   -DEXPECTED=<file>  expected_starter_test_output.txt
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
foreach(required STARTER EXPECTED)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "starter_tests_pass.cmake needs -D${required}=...")
    endif()
endforeach()
file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
engine_run(out code test "${STARTER}")
engine_expect("the output of test" "${expected}" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "test exited with ${code}, expected 0")
endif()
