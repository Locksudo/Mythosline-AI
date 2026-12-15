engine_add_test(script_host script script_host_tests.cpp LIBS engine_script)
engine_add_test(script_sandbox script script_sandbox_tests.cpp LIBS engine_script)
engine_add_test(script_fresh_state script fresh_state_tests.cpp LIBS engine_script)
engine_add_test(script_run_cost script run_cost_tests.cpp LIBS engine_script)

# script_run_cost reads the solo sample's V5 check from the source tree.
target_compile_definitions(script_run_cost PRIVATE
    SCRIPT_TEST_CHECK_LUA="${PROJECT_SOURCE_DIR}/examples/v5_sample/rules/actions/check.lua")

# engine.create (BRIEF-S6-03), on fixtures/made: a byte-for-byte copy of tests/game/fixtures/made
# (BRIEF-S6-01), loaded and built as the engine builds an experience.
engine_add_test(script_create script create_test.cpp LIBS engine_script engine_game engine_loader)
engine_add_test(script_create_refused script create_refused_test.cpp LIBS engine_script engine_game engine_loader)
engine_add_test(script_create_fresh script create_fresh_test.cpp LIBS engine_script engine_game engine_loader)
