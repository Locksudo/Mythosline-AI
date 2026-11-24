# Command-line tests (BRIEF-S1-09). Each cli_<name> test runs the built engine through
# run_engine.cmake from this directory, so fixtures are at fixtures/<name>, and compares its output
# with expected/<file>. cli_console runs the play console itself with the scripted backend.
set(cli_tmp ${CMAKE_CURRENT_BINARY_DIR}/tmp)

# cli_test(<name> <exit code> ARGS <arguments>... [STDOUT <file>] [STDERR <file>] [STDIN <file>]
#          [ABSENT <path>] [API_KEY <text>] [STATS])
function(cli_test name exit_code)
    cmake_parse_arguments(PARSE_ARGV 2 arg "STATS" "STDOUT;STDERR;STDIN;ABSENT;API_KEY" "ARGS")
    string(REPLACE ";" "|" args "${arg_ARGS}")
    set(command ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:engine> "-DARGS=${args}" -DEXIT=${exit_code}
                "-DSCRATCH=${cli_tmp}/output/${name}")
    if(arg_STDOUT)
        list(APPEND command -DSTDOUT=${CMAKE_CURRENT_SOURCE_DIR}/expected/${arg_STDOUT})
    endif()
    if(arg_STDERR)
        list(APPEND command -DSTDERR=${CMAKE_CURRENT_SOURCE_DIR}/expected/${arg_STDERR})
    endif()
    if(arg_STDIN)
        list(APPEND command -DSTDIN=${CMAKE_CURRENT_SOURCE_DIR}/input/${arg_STDIN})
    endif()
    if(arg_ABSENT)
        list(APPEND command -DABSENT=${arg_ABSENT})
    endif()
    if(arg_API_KEY)
        list(APPEND command -DAPI_KEY=${arg_API_KEY})
    endif()
    if(arg_STATS)
        list(APPEND command -DSTATS=ON)
    endif()
    list(APPEND command -P ${CMAKE_CURRENT_SOURCE_DIR}/run_engine.cmake)
    add_test(NAME cli_${name} COMMAND ${command} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(cli_${name} PROPERTIES LABELS cli)
endfunction()

# --help, and usage errors: one line on standard error, exit code 2.
cli_test(help 0 ARGS --help STDOUT help.txt)
cli_test(usage_no_arguments 2 STDERR usage_no_arguments.txt)
cli_test(usage_subcommand 2 ARGS frob fixtures/good STDERR usage_subcommand.txt)
cli_test(usage_option 2 ARGS validate fixtures/good --frob STDERR usage_option.txt)
cli_test(usage_option_of_test 2 ARGS validate fixtures/good --stats STDERR usage_option_of_test.txt)
cli_test(usage_no_experience 2 ARGS test --stats STDERR usage_no_experience.txt)
cli_test(usage_no_value 2 ARGS validate fixtures/good --only STDERR usage_no_value.txt)
cli_test(usage_given_twice 2 ARGS validate fixtures/good --only scenes --only rules STDERR usage_given_twice.txt)
cli_test(usage_two_experiences 2 ARGS validate fixtures/good fixtures/mixed STDERR usage_two_experiences.txt)
cli_test(usage_play_no_save 2 ARGS play fixtures/good STDERR usage_play_no_save.txt)
cli_test(usage_play_bad_seed 2 ARGS play fixtures/good --save ${cli_tmp}/bad_seed --seed 12abc
         STDERR usage_play_bad_seed.txt ABSENT ${cli_tmp}/bad_seed)

# validate
cli_test(validate_good 0 ARGS validate fixtures/good STDOUT no_problems.txt)
cli_test(validate_broken_ref 1 ARGS validate fixtures/broken_ref STDOUT validate_broken_ref.txt)
cli_test(validate_broken_ref_only_other 0 ARGS validate fixtures/broken_ref --only characters STDOUT no_problems.txt)
cli_test(validate_broken_ref_only_own 1 ARGS validate fixtures/broken_ref --only scenes/ STDOUT validate_broken_ref.txt)
cli_test(validate_broken_ref_only_prefix 0 ARGS validate fixtures/broken_ref --only scene STDOUT no_problems.txt)
cli_test(validate_mismatch 1 ARGS validate fixtures/mismatch STDOUT validate_mismatch.txt)
cli_test(validate_broken_test 1 ARGS validate fixtures/broken_test STDOUT validate_broken_test.txt)
cli_test(validate_mixed 0 ARGS validate fixtures/mixed STDOUT no_problems.txt)
cli_test(validate_missing 1 ARGS validate fixtures/missing STDOUT validate_missing.txt)

# test
cli_test(test_good 0 ARGS test fixtures/good STDOUT test_good.txt)
cli_test(test_good_stats 0 ARGS test fixtures/good --stats STDOUT test_good.txt STATS)
cli_test(test_mixed 1 ARGS test fixtures/mixed STDOUT test_mixed.txt)
cli_test(test_mixed_only 1 ARGS test fixtures/mixed --only scenes STDOUT test_mixed_only.txt)
cli_test(test_mixed_only_one 1 ARGS test fixtures/mixed --only rules STDOUT test_mixed_only_one.txt)
cli_test(test_no_tests 1 ARGS test fixtures/good --only characters STDOUT test_no_tests.txt)
cli_test(test_broken_ref 1 ARGS test fixtures/broken_ref STDOUT test_broken_ref.txt)
cli_test(test_broken_ref_only_other 1 ARGS test fixtures/broken_ref --only characters STDOUT test_broken_ref.txt)
cli_test(test_broken_test 1 ARGS test fixtures/broken_test STDOUT test_broken_test.txt)

# play: no network here, so only what it does before it would call the model. The live check is
# done by hand (BRIEF-S1-10); cli_console covers the console with the scripted backend.
cli_test(play_no_key 1 ARGS play fixtures/good --save ${cli_tmp}/play_no_key STDIN play.txt
         STDOUT play_no_key.txt ABSENT ${cli_tmp}/play_no_key)
cli_test(play_broken_ref 1 ARGS play fixtures/broken_ref --save ${cli_tmp}/play_broken_ref STDIN play.txt
         STDOUT play_broken_ref.txt ABSENT ${cli_tmp}/play_broken_ref)
cli_test(play_broken_test 1 ARGS play fixtures/broken_test --save ${cli_tmp}/play_broken_test STDIN play.txt
         STDOUT play_broken_test.txt ABSENT ${cli_tmp}/play_broken_test)
if(NOT ENGINE_ANTHROPIC)
    # A key, but no backend to use it with: safe only because this build has no HTTP call at all.
    cli_test(play_no_backend 1 ARGS play fixtures/good --save ${cli_tmp}/play_no_backend STDIN play.txt
             API_KEY not-a-real-key STDOUT play_no_backend.txt ABSENT ${cli_tmp}/play_no_backend)
endif()

# The console loop, new and continued sessions, and refused input, with the scripted backend.
engine_add_test(cli_console cli console_tests.cpp LIBS engine_cli)
target_include_directories(cli_console PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_console PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_console")

# What a test case's replies become, and a run of one, seen from the scripted backend: the start
# scene a test case names, the stop reasons, and the IDs of its tool calls.
engine_add_test(cli_test_case cli test_case_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_case PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
