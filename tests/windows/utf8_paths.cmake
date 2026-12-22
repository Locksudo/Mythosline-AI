# windows_utf8_paths (BRIEF-S5-04, BRIEF-S5-09, design section 2's stage-five "done when", D-027):
# the engine, the client and the relay work on an experience named by a path holding characters
# outside code page 1252. It makes <WORK>/Αθήνα-東京/ afresh (Greek and Japanese), copies
# examples/v5_sample into it as v5_sample, and then, with no ANTHROPIC_API_KEY in any program's
# environment:
#   1. `mythosline validate <copy>` prints "no problems" and exits 0;
#   2. `mythosline test <copy>` prints exactly tests/acceptance/expected_test_output.txt and exits 0;
#   3. `mythosline-client <engine> <copy> --scripted <copy>/scenes/tests/gate_guard.toml`, given the
#      test case's player line on standard input, prints exactly
#      tests/acceptance/expected_client_gate_guard.txt, with nothing on standard error, and exits 0;
#   4. `mythosline-relay --port 0 <engine> <copy> --scripted <copy>/scenes/tests/gate_guard.toml`, with
#      an empty standard input, prints exactly one line on standard output,
#      `character.player http://127.0.0.1:<port>/play/<32 lower-case hexadecimal digits>`, nothing on
#      standard error, and exits 0. The relay prints a link only once the engine it started has sent
#      `ready`, so the line shows that the relay started the engine from the path and the engine read
#      the experience there; the end of the relay's input then ends the session.
# The player line is written by acceptance_player_lines run on the sample in its own directory, not
# the copy, as that helper has no manifest of its own. Every step is run, and each one that fails is
# named with what its program printed.
#
# CMake passes arguments to a program as UTF-16, and the C runtime hands main() a narrow command
# line made from them in the program's active code page: UTF-8 with the manifest, the machine's own
# code page (1252 on the workflow's runner) without it, where these names cannot be written.
#   -DENGINE=<path>      the engine executable
#   -DCLIENT=<path>      mythosline-client
#   -DRELAY=<path>       mythosline-relay
#   -DLINES=<path>       acceptance_player_lines
#   -DSAMPLE=<dir>       examples/v5_sample
#   -DACCEPTANCE=<dir>   tests/acceptance, for its helpers and expected outputs
#   -DWORK=<dir>         a scratch directory, in the build tree; replaced on every run
cmake_minimum_required(VERSION 3.20)
foreach(required ACCEPTANCE RELAY)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "utf8_paths.cmake needs -D${required}=...")
    endif()
endforeach()
# engine_run, caught_run, client_run and player_lines; makes WORK empty.
include("${ACCEPTANCE}/run_client.cmake")

set(named "${WORK}/Αθήνα-東京")
set(copy "${named}/v5_sample")
set(case scenes/tests/gate_guard.toml)
file(MAKE_DIRECTORY "${named}")
file(COPY "${SAMPLE}" DESTINATION "${named}")
if(NOT EXISTS "${copy}/experience.toml")
    message(FATAL_ERROR "the sample was not copied to ${copy}")
endif()
file(WRITE "${WORK}/no_input.txt" "")

set(failed "")
# step_failed(<step> <what was wrong> <prefix>): records a failed step with what its program
# printed, from <prefix>_out and <prefix>_err.
function(step_failed step what prefix)
    set(failed "${failed}${step}: ${what}\n--- standard output ---\n${${prefix}_out}--- standard error ---\n${${prefix}_err}--- end ---\n" PARENT_SCOPE)
endfunction()

# 1. validate.
caught_run(validate mythosline "${WORK}/no_input.txt" "${ENGINE}" validate "${copy}")
if(NOT validate_code STREQUAL "0" OR NOT validate_out STREQUAL "no problems\n" OR NOT validate_err STREQUAL "")
    step_failed("1. mythosline validate <copy>" "exit code ${validate_code}; expected 0, \"no problems\" and nothing on standard error" validate)
endif()

# 2. test.
file(READ "${ACCEPTANCE}/expected_test_output.txt" expected_test)
string(REPLACE "\r\n" "\n" expected_test "${expected_test}")
caught_run(test mythosline "${WORK}/no_input.txt" "${ENGINE}" test "${copy}")
if(NOT test_code STREQUAL "0" OR NOT test_out STREQUAL expected_test OR NOT test_err STREQUAL "")
    step_failed("2. mythosline test <copy>" "exit code ${test_code}; expected 0, exactly expected_test_output.txt and nothing on standard error" test)
endif()

# 3. The client, with the player line written from the sample itself.
player_lines(lines_code lines_err "${SAMPLE}/${case}" "${WORK}/lines.txt")
if(NOT lines_code STREQUAL "0")
    string(APPEND failed "3. acceptance_player_lines on the sample's ${case} exited with ${lines_code}, expected 0:\n${lines_err}")
else()
    file(READ "${ACCEPTANCE}/expected_client_gate_guard.txt" expected_client)
    string(REPLACE "\r\n" "\n" expected_client "${expected_client}")
    client_run(client "${copy}/${case}" "${WORK}/lines.txt" EXPERIENCE "${copy}")
    if(NOT client_code STREQUAL "0" OR NOT client_out STREQUAL expected_client OR NOT client_err STREQUAL "")
        step_failed("3. mythosline-client <engine> <copy> --scripted <copy>/${case}" "exit code ${client_code}; expected 0, exactly expected_client_gate_guard.txt and nothing on standard error" client)
    endif()
endif()

# 4. The relay, which starts the engine on the copy and prints the player's link once it is ready.
# CMake's regular expressions have no {n}, so the 32 digits are written out.
string(REPEAT "[0-9a-f]" 32 key_pattern)
caught_run(relay mythosline-relay "${WORK}/no_input.txt" "${RELAY}" --port 0 "${ENGINE}" "${copy}" --scripted "${copy}/${case}")
if(NOT relay_code STREQUAL "0" OR NOT relay_err STREQUAL ""
   OR NOT relay_out MATCHES "^character\\.player http://127\\.0\\.0\\.1:[1-9][0-9]*/play/${key_pattern}\n$")
    step_failed("4. mythosline-relay --port 0 <engine> <copy> --scripted <copy>/${case}" "exit code ${relay_code}; expected 0, exactly one line \"character.player http://127.0.0.1:<port>/play/<key>\" and nothing on standard error" relay)
endif()

if(NOT failed STREQUAL "")
    message("the copy: ${copy}\n${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "the engine, the client or the relay failed on a path outside code page 1252: see above")
endif()
message("validate, test, the client and the relay passed on ${copy}")
file(REMOVE_RECURSE "${WORK}")
