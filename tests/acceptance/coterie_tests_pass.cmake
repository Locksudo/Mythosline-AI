# coterie_tests_pass: stage four's third "done when", for mythosline test: `mythosline test
# examples/v5_coterie` exits 0 and prints exactly expected_coterie_test_output.txt, state digests
# included. Its two test cases are scenes/tests/coterie.toml, whose digest coterie_served and
# client_plays_coterie compare with what serve ends on, and scenes/tests/coterie_resume.toml, which
# continues from its save part way through (resume) after a whisper, so named turns and whispers
# survive a save and a resume. The same file is expected on Windows and on Linux.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample
#   -DCOTERIE=<dir>    examples/v5_coterie
#   -DEXPECTED=<file>  expected_coterie_test_output.txt
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
foreach(required COTERIE EXPECTED)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")

engine_run(out code test "${COTERIE}")
engine_expect("the output of test" "${expected}" "${out}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "test exited with ${code}, expected 0")
endif()
