# Stage-one acceptance (BRIEF-S1-10): the built engine run on the sample experience,
# examples/v5_sample, by one cmake -P script per test. None needs the network or an API key; each
# script removes ANTHROPIC_API_KEY from the engine's environment. The live check with a key is done
# by hand, from LIVE_CHECK.md.
set(acceptance_sample ${PROJECT_SOURCE_DIR}/examples/v5_sample)

# acceptance_test(<name> [-D<variable>=<value>]...): runs <name>.cmake with the engine's path,
# the sample's path and any further definitions.
function(acceptance_test name)
    add_test(NAME ${name}
             COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:engine> -DSAMPLE=${acceptance_sample} ${ARGN}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${name} PROPERTIES LABELS acceptance)
endfunction()

# validate passes on the sample.
acceptance_test(sample_validates)

# validate reports a broken reference in a copy of the sample with the right file, line and column.
acceptance_test(broken_reference_reported -DWORK=${CMAKE_CURRENT_BINARY_DIR}/broken_reference)

# test passes on the sample, and prints exactly expected_test_output.txt, state digests included:
# the same file on Windows and Linux.
acceptance_test(sample_tests_pass -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_test_output.txt)

# test --stats stays within the design's hardware budget (section 3).
acceptance_test(within_budget)

# Stage-three acceptance (BRIEF-S3-06): the client, which links nothing of the engine, played
# against the built engine's `serve --scripted` on the sample's test cases, through
# run_client.cmake. None sets an API key: run_client.cmake removes ANTHROPIC_API_KEY from what the
# client and the engine inherit, so nothing can reach the network.
#
# acceptance_player_lines <experience> <test case> <output file> writes a test case's player
# lines. It is a test helper, not part of the engine or the client: it reaches the command-line
# program's code (cli.hpp, test_case.hpp) through engine_cli, as tests/cli does.
add_executable(acceptance_player_lines player_lines.cpp)
target_include_directories(acceptance_player_lines PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_link_libraries(acceptance_player_lines PRIVATE engine_cli engine_warnings)

# client_acceptance_test(<name> [-D<variable>=<value>]...): acceptance_test with the client, the
# helper and a scratch directory of its own in the build tree, replaced on every run. A client or
# an engine that waits for a line that never comes fails here, not after CTest's default of 25
# minutes.
function(client_acceptance_test name)
    acceptance_test(${name} -DCLIENT=$<TARGET_FILE:engine-client> -DLINES=$<TARGET_FILE:acceptance_player_lines>
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/${name} ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
endfunction()

# The client plays the stage-one scene, scenes/tests/gate_guard.toml, through serve --scripted: it
# prints exactly expected_client_gate_guard.txt, ending on the digest engine test prints for it,
# and its --log file shows the narration sent in pieces.
client_acceptance_test(client_plays_gate_guard -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_client_gate_guard.txt)

# Every sample test case that serve can play ends on the same digest through the client as under
# engine test; session_ceiling.toml, which continues from its save part way through, is skipped.
client_acceptance_test(serve_digests_match)

# serve --stats, through the client, on the longest sample session stays within the design's
# hardware budget (section 3).
client_acceptance_test(serve_within_budget)
