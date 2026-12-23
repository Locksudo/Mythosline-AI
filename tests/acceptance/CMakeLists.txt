# Stage-one acceptance (BRIEF-S1-10): the built engine run on the sample experience,
# examples/v5_sample, by one cmake -P script per test. None needs the network or an API key; each
# script removes ANTHROPIC_API_KEY from the engine's environment. The live check with a key is done
# by hand, from LIVE_CHECK.md.
set(acceptance_sample ${PROJECT_SOURCE_DIR}/examples/v5_sample)

# acceptance_test(<name> [-D<variable>=<value>]...): runs <name>.cmake with the engine's path,
# the sample's path and any further definitions.
function(acceptance_test name)
    add_test(NAME ${name}
             COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline> -DSAMPLE=${acceptance_sample} ${ARGN}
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
# acceptance_player_lines <experience> <test case> <output file> [--turns] writes a test case's
# player lines, as a person types them into the client or, with --turns, as API turn messages. It
# is a test helper, not part of the engine or the client: it reaches the command-line program's
# code (cli.hpp, test_case.hpp) through engine_cli, as tests/cli does, and links nlohmann/json
# itself, which engine_cli keeps private, to write the turn messages.
add_executable(acceptance_player_lines player_lines.cpp)
target_include_directories(acceptance_player_lines PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_link_libraries(acceptance_player_lines PRIVATE engine_cli engine_warnings nlohmann_json)

# client_acceptance_test(<name> [-D<variable>=<value>]...): acceptance_test with the client, the
# helper and a scratch directory of its own in the build tree, replaced on every run. A client or
# an engine that waits for a line that never comes fails here, not after CTest's default of 25
# minutes.
function(client_acceptance_test name)
    acceptance_test(${name} -DCLIENT=$<TARGET_FILE:mythosline-client> -DLINES=$<TARGET_FILE:acceptance_player_lines>
                    -DWORK=${CMAKE_CURRENT_BINARY_DIR}/${name} ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 300)
endfunction()

# The client plays the stage-one scene, scenes/tests/gate_guard.toml, through serve --scripted: it
# prints exactly expected_client_gate_guard.txt, ending on the digest mythosline test prints for it,
# and its --log file shows the narration sent in pieces.
client_acceptance_test(client_plays_gate_guard -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_client_gate_guard.txt)

# Every sample test case that serve can play ends on the same digest through the client as under
# mythosline test; session_ceiling.toml, which continues from its save part way through, is skipped.
client_acceptance_test(serve_digests_match)

# serve --stats, through the client, on the longest sample session stays within the design's
# hardware budget (section 3).
client_acceptance_test(serve_within_budget)

# Stage-four acceptance (BRIEF-S4-07): the two-player example, examples/v5_coterie, and the
# sample's secrets, through the built engine and the built client. None sets an API key.
set(acceptance_coterie ${PROJECT_SOURCE_DIR}/examples/v5_coterie)

# validate passes on the two-player example.
acceptance_test(coterie_validates -DCOTERIE=${acceptance_coterie})

# The two-player example's rules/ is an exact copy of the sample's, but for rules/tests/.
acceptance_test(coterie_rules_match -DCOTERIE=${acceptance_coterie})

# test passes on the two-player example, resume included, and prints exactly
# expected_coterie_test_output.txt.
acceptance_test(coterie_tests_pass -DCOTERIE=${acceptance_coterie}
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_coterie_test_output.txt)

# serve --scripted, with no client, plays scenes/tests/coterie.toml's turns: it prints exactly
# expected_coterie_served.jsonl, ends on the digest mythosline test prints, and sends no player a
# secret that is not theirs. It runs no client, but needs the helper and a scratch directory.
client_acceptance_test(coterie_served -DCOTERIE=${acceptance_coterie}
                       -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_coterie_served.jsonl)

# The client plays scenes/tests/coterie.toml at one terminal, both players' lines typed in turn: it
# prints exactly expected_client_coterie.txt, each message once.
client_acceptance_test(client_plays_coterie -DCOTERIE=${acceptance_coterie}
                       -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_client_coterie.txt)

# serve --stats, through the client, on scenes/tests/coterie.toml stays within the design's
# hardware budget (section 3).
client_acceptance_test(coterie_serve_within_budget -DCOTERIE=${acceptance_coterie})

# serve --scripted, with no client, keeps the sample's secrets from its one player on
# scenes/tests/gate_guard.toml and scenes/tests/secrets.toml. It runs no client, but needs the
# helper and a scratch directory.
client_acceptance_test(sample_served_secrets)

# Stage-five acceptance (BRIEF-S5-09): authoring by several agents at once (design section 18). None
# sets an API key.

# Three stand-in agents change their own copies of the sample at once, from the same starting point,
# and each checks itself with mythosline owns, from its snapshot and from its own list of the paths it
# wrote: scenes-agent also changed characters/marcus.toml, and owns reports exactly that file. Each
# validates its own part with --strict, and the copies, merged, validate with --strict and pass every
# test case. The agents' changes are under agents/.
acceptance_test(agents_parallel -DAGENTS=${CMAKE_CURRENT_SOURCE_DIR}/agents
                -DWORK=${CMAKE_CURRENT_BINARY_DIR}/agents_parallel)

# validate --strict passes on the sample, and on the two-player example: no problem and no warning.
acceptance_test(sample_validates_strict)
acceptance_test(coterie_validates_strict -DCOTERIE=${acceptance_coterie})

# In a copy of the sample with a syntax error in its scene, validate --only rules is clean, and
# --only scenes, validate and test report the error; in a copy whose characters' schema has a
# problem, validate --only characters notes each character file it could not check, and exits 0.
acceptance_test(sample_partial -DWORK=${CMAKE_CURRENT_BINARY_DIR}/sample_partial)

# Stage-six acceptance (BRIEF-S6-19): the V5 starter, examples/v5_starter, and the chronicle-scale
# test (design section 12). None sets an API key.
set(acceptance_starter ${PROJECT_SOURCE_DIR}/examples/v5_starter)

# acceptance_chronicle_scale <starter> <work directory> writes a copy of the starter grown to 1,000
# more entities in its files into the work directory's experience/, plays a long scripted chronicle
# on it in process (four sessions of 51 turns, with moves, made entities, look-ups and folds), and
# fails unless the engine's estimate of every turn is within the context budget of 60,000 tokens,
# every request to every role (a third of its bytes as the Anthropic backend would send it) is within
# 1% over it, for the growth within a turn that the estimate measures only at its start (Kale's call
# on BRIEF-S6-19), and every session folds. It then writes the same
# chronicle, every canned reply with its token figures, as experience/scenes/tests/chronicle.toml.
# Like acceptance_player_lines, it reaches the command-line program's code through engine_cli.
add_executable(acceptance_chronicle_scale chronicle_scale.cpp)
target_include_directories(acceptance_chronicle_scale PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_link_libraries(acceptance_chronicle_scale PRIVATE engine_cli engine_warnings nlohmann_json)
set(acceptance_chronicle ${CMAKE_CURRENT_BINARY_DIR}/chronicle_scale)
add_test(NAME acceptance_chronicle_scale
         COMMAND acceptance_chronicle_scale ${acceptance_starter} ${acceptance_chronicle}
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(acceptance_chronicle_scale PROPERTIES LABELS acceptance FIXTURES_SETUP chronicle_scale
                     TIMEOUT 600)

# acceptance_chronicle_turn_times <experience> <work directory> <limit in ms> <most plays> plays every
# test case of an experience, timing each turn, until each has taken less than the limit in some play:
# a turn over it in every play is slow, and one over it now and then met a pause of the machine's. Like
# acceptance_player_lines, it reaches the command-line program's code through engine_cli.
add_executable(acceptance_chronicle_turn_times chronicle_turn_times.cpp)
target_include_directories(acceptance_chronicle_turn_times PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_link_libraries(acceptance_chronicle_turn_times PRIVATE engine_cli engine_warnings)

# mythosline test --stats on the grown experience, the chronicle included, passes within the design's
# hardware budget (section 3): peak memory under 100 MB, slowest turn under 50 ms, by the program's own
# figure or, when that is over, by each turn's fastest of up to ten more plays.
acceptance_test(chronicle_scale_within_budget -DCHRONICLE=${acceptance_chronicle}/experience
                -DTURN_TIMES=$<TARGET_FILE:acceptance_chronicle_turn_times>
                -DWORK=${acceptance_chronicle}/turn_times)
set_tests_properties(chronicle_scale_within_budget PROPERTIES FIXTURES_REQUIRED chronicle_scale TIMEOUT 600)

# The second look can fail: no turn takes less than 0 ms, so on the starter every turn is named, after
# both of the two plays it is allowed.
add_test(NAME chronicle_turn_times_refuses
         COMMAND acceptance_chronicle_turn_times ${acceptance_starter}
                 ${CMAKE_CURRENT_BINARY_DIR}/chronicle_turn_times_refuses 0 2
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(chronicle_turn_times_refuses PROPERTIES LABELS acceptance
                     PASS_REGULAR_EXPRESSION "play 2: .*FAIL scenes/tests/session_zero.toml, turn 1 took 0 ms or more in every play")

# validate --strict passes on the starter: no problem and no warning.
acceptance_test(starter_validates_strict -DSTARTER=${acceptance_starter})

# test passes on the starter, its session zero, the resume and the session after it included, and
# prints exactly expected_starter_test_output.txt.
acceptance_test(starter_tests_pass -DSTARTER=${acceptance_starter}
                -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_starter_test_output.txt)

# serve --scripted, with no client, plays the starter's session zero up to its closing,
# scenes/tests/served.toml, sent its turns and its close: it ends on the digest mythosline test prints, and
# sends the player nothing only the Storyteller sees. It runs no client, but needs the helper and a
# scratch directory.
client_acceptance_test(starter_served -DSTARTER=${acceptance_starter})
