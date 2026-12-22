# Game builder tests (BRIEF-S1-07). Each runs from this directory, so fixtures are at fixtures/<name>.
engine_add_test(game_good_fixtures game good_fixtures_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_problems game problems_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_loader_problems game loader_problems_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_audience game audience_test.cpp LIBS engine_game)
# The owners table and owner_of (BRIEF-S5-03), in memory and on disk under the build tree.
engine_add_test(game_owners game owners_test.cpp LIBS engine_game engine_loader)
target_compile_definitions(game_owners PRIVATE GAME_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/game_owners")
# The partial build (BRIEF-S5-05): files with problems left out, notes in their place.
engine_add_test(game_partial game partial_test.cpp LIBS engine_game engine_loader)
# The five fixed warnings (BRIEF-S5-07), in memory and on disk under the build tree.
engine_add_test(game_warnings game warnings_test.cpp LIBS engine_game engine_loader)
target_compile_definitions(game_warnings PRIVATE GAME_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/game_warnings")
# The rule file, lint.toml (BRIEF-S5-07): its rules read, each breach a warning, and its problems.
engine_add_test(game_lint_rules game lint_rules_test.cpp LIBS engine_game engine_loader)
# Stage six (BRIEF-S6-01): the fixture `made`, the new schema keys, experience.toml's `scene`, and
# viewers_of_value.
engine_add_test(game_made_fixture game made_fixture_test.cpp LIBS engine_game engine_loader engine_store)
engine_add_test(game_stage_six_keys game stage_six_keys_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_scene_value game scene_value_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_viewers_of_value game viewers_of_value_test.cpp LIBS engine_game engine_loader engine_store)
# Stage six (BRIEF-S6-08): experience.toml's narrator, [[status]] and [session], on the fixture
# `sessions` and in memory; and status_lines.
engine_add_test(game_stage_six_session_keys game session_keys_test.cpp LIBS engine_game engine_loader)
target_compile_definitions(game_stage_six_session_keys PRIVATE
    GAME_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/game_stage_six_session_keys")
engine_add_test(game_status_lines game status_lines_test.cpp LIBS engine_game engine_loader engine_store)
# Stage six's two warnings (BRIEF-S6-17): "names no entity" and "no pronoun", in memory, on disk
# under the build tree, and on the command-line tests' warnings fixture (../cli/fixtures/warnings).
engine_add_test(game_warnings_stage_six game warnings_stage_six_test.cpp LIBS engine_game engine_loader)
target_compile_definitions(game_warnings_stage_six PRIVATE
    GAME_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/game_warnings_stage_six")
# What validate prints for them (BRIEF-S6-17): validate on tests/cli/fixtures/warnings prints all
# seven warnings as file:line:column: warning: message and exits 0, and with --strict exits 1. A
# command-line test, with the cli label, run from tests/cli as the others are; it is registered here
# because tests/cli/CMakeLists.txt is not among the files BRIEF-S6-17 may change.
add_test(NAME cli_validate_stage_six_warnings
         COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline>
                 "-DSCRATCH=${CMAKE_CURRENT_BINARY_DIR}/tmp/cli_validate_stage_six_warnings"
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_stage_six_warnings.cmake
         WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}/tests/cli)
set_tests_properties(cli_validate_stage_six_warnings PROPERTIES LABELS cli)
