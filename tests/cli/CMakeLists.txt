# Command-line tests (BRIEF-S1-09). Each cli_<name> test runs the built engine through
# run_engine.cmake from this directory, so fixtures are at fixtures/<name>, and compares its output
# with expected/<file>. cli_console runs the play console itself with the scripted backend.
set(cli_tmp ${CMAKE_CURRENT_BINARY_DIR}/tmp)

# cli_test(<name> <exit code> ARGS <arguments>... [STDOUT <file>] [STDERR <file>] [STDIN <file>]
#          [ABSENT <path>] [API_KEY <text>] [COPY <from> <to>] [STATS] [STATS_STDERR]
#          [START_FAILURE <reason>])
function(cli_test name exit_code)
    cmake_parse_arguments(PARSE_ARGV 2 arg "STATS;STATS_STDERR"
                          "STDOUT;STDERR;STDIN;ABSENT;API_KEY;START_FAILURE" "ARGS;COPY")
    string(REPLACE ";" "|" args "${arg_ARGS}")
    set(command ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline> "-DARGS=${args}" -DEXIT=${exit_code}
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
    if(arg_COPY)
        list(LENGTH arg_COPY copy_length)
        if(NOT copy_length EQUAL 2)
            message(FATAL_ERROR "cli_test(${name}): COPY takes a directory to copy and where to copy it")
        endif()
        list(GET arg_COPY 0 copy_from)
        list(GET arg_COPY 1 copy_to)
        list(APPEND command -DCOPY_FROM=${CMAKE_CURRENT_SOURCE_DIR}/${copy_from} -DCOPY_TO=${copy_to})
    endif()
    if(arg_STATS)
        list(APPEND command -DSTATS=ON)
    endif()
    if(arg_STATS_STDERR)
        list(APPEND command -DSTATS_STDERR=ON)
    endif()
    if(arg_START_FAILURE)
        list(APPEND command -DSTART_FAILURE=${arg_START_FAILURE})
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
# The two budget options of play (BRIEF-S2-06): digits only, within their ranges, play only.
cli_test(usage_play_context_tokens_low 2 ARGS play fixtures/good --save ${cli_tmp}/context_low --context-tokens 999
         STDERR usage_play_context_tokens_low.txt ABSENT ${cli_tmp}/context_low)
cli_test(usage_play_context_tokens_high 2
         ARGS play fixtures/good --save ${cli_tmp}/context_high --context-tokens 9223372036854775808
         STDERR usage_play_context_tokens_high.txt ABSENT ${cli_tmp}/context_high)
cli_test(usage_play_session_tokens_zero 2 ARGS play fixtures/good --save ${cli_tmp}/session_zero --session-tokens 0
         STDERR usage_play_session_tokens_zero.txt ABSENT ${cli_tmp}/session_zero)
cli_test(usage_play_session_tokens_sign 2 ARGS play fixtures/good --save ${cli_tmp}/session_sign --session-tokens +5
         STDERR usage_play_session_tokens_sign.txt ABSENT ${cli_tmp}/session_sign)
cli_test(usage_play_tokens_twice 2
         ARGS play fixtures/good --save ${cli_tmp}/tokens_twice --session-tokens 5 --session-tokens 6
         STDERR usage_play_tokens_twice.txt ABSENT ${cli_tmp}/tokens_twice)
cli_test(usage_play_tokens_no_value 2 ARGS play fixtures/good --save ${cli_tmp}/tokens_no_value --context-tokens
         STDERR usage_play_tokens_no_value.txt ABSENT ${cli_tmp}/tokens_no_value)
cli_test(usage_test_play_option 2 ARGS test fixtures/good --context-tokens 1000 STDERR usage_test_play_option.txt)
cli_test(usage_validate_play_option 2 ARGS validate fixtures/good --session-tokens 5
         STDERR usage_validate_play_option.txt)

# validate. From BRIEF-S5-07 validate also gives warnings, which change no exit code without
# --strict: the good experience leaves experience.toml out of its owners table, and nothing but a
# test case names scene.haven; mixed's rouse action is called by none of its test cases; and in
# table, nothing names Marcus or the debt.
cli_test(validate_good 0 ARGS validate fixtures/good STDOUT validate_good.txt)
cli_test(validate_broken_ref 1 ARGS validate fixtures/broken_ref STDOUT validate_broken_ref.txt)
cli_test(validate_broken_ref_only_other 0 ARGS validate fixtures/broken_ref --only characters STDOUT no_problems.txt)
cli_test(validate_broken_ref_only_own 1 ARGS validate fixtures/broken_ref --only scenes/ STDOUT validate_broken_ref.txt)
cli_test(validate_broken_ref_only_prefix 0 ARGS validate fixtures/broken_ref --only scene STDOUT no_problems.txt)
cli_test(validate_mismatch 1 ARGS validate fixtures/mismatch STDOUT validate_mismatch.txt)
cli_test(validate_broken_test 1 ARGS validate fixtures/broken_test STDOUT validate_broken_test.txt)
cli_test(validate_mixed 0 ARGS validate fixtures/mixed STDOUT validate_mixed.txt)
cli_test(validate_missing 1 ARGS validate fixtures/missing STDOUT validate_missing.txt)
# validate does not read a test case's keys, so problems in its budget keys are test's to report.
cli_test(validate_budget 0 ARGS validate fixtures/budget STDOUT no_problems.txt)
# The table (BRIEF-S4-05), two player characters; nor are problems in a turn's `by` validate's.
cli_test(validate_table 0 ARGS validate fixtures/table STDOUT validate_table.txt)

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
# Budgets, token counts and summaries in test cases (BRIEF-S2-06): runs that pass, a failure of
# each check after a turn, and the reader's problems with the new keys.
cli_test(test_budget_passes 0 ARGS test fixtures/budget --only scenes STDOUT test_budget_passes.txt)
cli_test(test_budget_failing 1 ARGS test fixtures/budget --only failing STDOUT test_budget_failing.txt)
cli_test(test_budget_problems 1 ARGS test fixtures/budget --only problems STDOUT test_budget_problems.txt)
# Group play in test cases (BRIEF-S4-05): each turn played as the player its `by` names, and the
# reader's three problems with `by`.
cli_test(test_table 0 ARGS test fixtures/table --only scenes STDOUT test_table.txt)
cli_test(test_table_problems 1 ARGS test fixtures/table --only problems STDOUT test_table_problems.txt)

# Owners, snapshot and owns (BRIEF-S5-03; design section 18): a fixture that names an owner for every
# entry at its top level, files included, validates; its snapshot is the same on both platforms
# (files are checked out with \n line ends); and owns reports each changed path outside one owner's
# part, from standard input or (owns_since.cmake) from a snapshot. Every entry has an owner, so the
# one warning is scene.haven's, which only a test case names.
cli_test(validate_owned 0 ARGS validate fixtures/owned STDOUT validate_owned.txt)
cli_test(snapshot_owned 0 ARGS snapshot fixtures/owned STDOUT snapshot_owned.txt)
cli_test(owns_inside 0 ARGS owns fixtures/owned --as rules-agent STDIN owns_inside.txt STDOUT owns_inside.txt)
cli_test(owns_outside 1 ARGS owns fixtures/owned --as rules-agent STDIN owns_outside.txt STDOUT owns_outside.txt)
add_test(NAME cli_owns_since
         COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline> "-DSCRATCH=${cli_tmp}/output/owns_since"
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/owns_since.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cli_owns_since PROPERTIES LABELS cli)
cli_test(owns_unknown_owner 2 ARGS owns fixtures/owned --as nobody-agent STDERR owns_unknown_owner.txt)
cli_test(owns_no_table 2 ARGS owns fixtures/budget --as rules-agent STDERR owns_no_table.txt)
cli_test(usage_owns_no_as 2 ARGS owns fixtures/owned STDERR usage_owns_no_as.txt)
cli_test(owns_bad_snapshot 2 ARGS owns fixtures/owned --as rules-agent --since input/bad_snapshot.txt
         STDERR owns_bad_snapshot.txt)
cli_test(owns_broken_owners 1 ARGS owns fixtures/broken_owners --as rules-agent STDOUT owns_broken_owners.txt)

# Checking one part while another is broken (BRIEF-S5-05; design section 18, D-026). Each fixture is
# a copy of fixtures/good with a small change:
# - partial_scenes: scenes/gate.toml has a TOML syntax error (a missing comma in `cast`).
# - partial_script: as partial_scenes, and rules/actions/feed.lua has a Lua syntax error.
# - partial_schema: rules/schema/character.toml declares `name` with a kind that does not exist, so
#   both characters' value checks are left out, each with a note.
# - partial_action: rules/actions/check.toml declares the parameter `difficulty` with a kind that
#   does not exist; rules/actions/check.lua is unchanged.
# - partial_action_script: as partial_action, and check.lua has a Lua syntax error.
# The rules directory is checked, scripts included, while scenes/ is broken; a script's own mistakes
# are found whatever else is broken; --only scenes shows the broken file's problem.
cli_test(validate_partial_rules_clean 0 ARGS validate fixtures/partial_scenes --only rules STDOUT no_problems.txt)
cli_test(validate_partial_rules_script 1 ARGS validate fixtures/partial_script --only rules
         STDOUT validate_partial_rules_script.txt)
cli_test(validate_partial_scenes 1 ARGS validate fixtures/partial_scenes --only scenes
         STDOUT validate_partial_scenes.txt)
# A note for each character, which needed the schema file with a problem; notes never count, so the
# characters' own run exits with code 0, and a full run reports the schema file's problem.
cli_test(validate_partial_note 0 ARGS validate fixtures/partial_schema --only characters
         STDOUT validate_partial_note.txt)
cli_test(validate_partial_full 1 ARGS validate fixtures/partial_schema STDOUT validate_partial_full.txt)
# The action file's problem and a note at its script's 1:1; then, with a syntax error in the script
# too, that problem as well, since the script is loaded whatever its action file holds.
add_test(NAME cli_validate_partial_action
         COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline> "-DSCRATCH=${cli_tmp}/output/validate_partial_action"
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_partial_action.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cli_validate_partial_action PROPERTIES LABELS cli)
# test still needs an experience with no problem at all, --only included: it prints the problems,
# and no notes.
cli_test(test_partial_refused 1 ARGS test fixtures/partial_scenes --only rules STDOUT test_partial_refused.txt)

# Warnings and the rule file (BRIEF-S5-07; design section 18, D-060). Warnings print as
# file:line:column: warning: message, among the problems and notes in order of place, and are
# counted at the end; they change the exit code only with --strict, and then only those printed.
# - warnings: fixtures/good, which already leaves experience.toml out of its owners table (no
#   owner) and names scene.haven only in a test case (nothing refers to this entity), with a
#   script no action names (rules/actions/unused.lua), an action no test case calls
#   (rules/actions/rest.toml) and an empty text (scenes/haven.toml's mood): the five warnings.
# - warnings_broken: warnings with a TOML syntax error in scenes/gate.toml. The two warnings that
#   look across the whole experience (nothing refers to this entity; no test case calls this
#   action) are withheld while any file has a problem; the other three are given outside the
#   broken file.
# - lint: fixtures/good with a lint.toml whose four rules each find one breach (require, which
#   counts a value left to its default as missing; name; max_length; max_items; the second rule
#   with no message), and nothing else to warn of: no haven, and an owner for every entry.
# - lint_bad: lint with a lint.toml holding an unknown key, a pattern with an empty name and a
#   value name no schema declares: three problems, and no rule applied, so no breach is reported.
# - budget has no owners table, so it has no owners and no entry is warned of.
cli_test(validate_warnings 0 ARGS validate fixtures/warnings STDOUT validate_warnings.txt)
cli_test(validate_warnings_strict 1 ARGS validate fixtures/warnings --strict STDOUT validate_warnings.txt)
add_test(NAME cli_validate_warnings_only
         COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:mythosline> "-DSCRATCH=${cli_tmp}/output/validate_warnings_only"
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/validate_warnings_only.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(cli_validate_warnings_only PROPERTIES LABELS cli)
cli_test(validate_warnings_with_problem 1 ARGS validate fixtures/warnings_broken STDOUT validate_warnings_broken.txt)
cli_test(validate_lint 0 ARGS validate fixtures/lint STDOUT validate_lint.txt)
cli_test(validate_lint_strict 1 ARGS validate fixtures/lint --strict STDOUT validate_lint.txt)
cli_test(validate_lint_problems 1 ARGS validate fixtures/lint_bad STDOUT validate_lint_bad.txt)
cli_test(validate_no_owners_table 0 ARGS validate fixtures/budget --strict STDOUT no_problems.txt)
# --strict is validate's alone.
cli_test(usage_strict 2 ARGS test fixtures/good --strict STDERR usage_strict.txt)

# play: no network here, so only what it does before it would call the model. The live check is
# done by hand (BRIEF-S1-10); cli_console covers the console with the scripted backend.
cli_test(play_no_key 1 ARGS play fixtures/good --save ${cli_tmp}/play_no_key STDIN play.txt
         STDOUT play_no_key.txt ABSENT ${cli_tmp}/play_no_key)
cli_test(play_broken_ref 1 ARGS play fixtures/broken_ref --save ${cli_tmp}/play_broken_ref STDIN play.txt
         STDOUT play_broken_ref.txt ABSENT ${cli_tmp}/play_broken_ref)
cli_test(play_broken_test 1 ARGS play fixtures/broken_test --save ${cli_tmp}/play_broken_test STDIN play.txt
         STDOUT play_broken_test.txt ABSENT ${cli_tmp}/play_broken_test)
# Both budget options at the ends of their ranges are taken; the key is then the first thing missing.
cli_test(play_tokens_no_key 1
         ARGS play fixtures/good --save ${cli_tmp}/play_tokens_no_key --context-tokens 1000
              --session-tokens 9223372036854775807
         STDIN play.txt STDOUT play_no_key.txt ABSENT ${cli_tmp}/play_tokens_no_key)
# play is for one player (BRIEF-S4-05): an experience with two player characters is refused before
# the key is looked for, and no save is made.
cli_test(play_table 1 ARGS play fixtures/table --save ${cli_tmp}/play_table STDIN play.txt
         STDOUT play_table.txt ABSENT ${cli_tmp}/play_table)
if(NOT ENGINE_ANTHROPIC)
    # A key, but no backend to use it with: safe only because this build has no HTTP call at all.
    cli_test(play_no_backend 1 ARGS play fixtures/good --save ${cli_tmp}/play_no_backend STDIN play.txt
             API_KEY not-a-real-key STDOUT play_no_backend.txt ABSENT ${cli_tmp}/play_no_backend)
endif()

# serve (BRIEF-S3-05). The fixture's test cases pass under mythosline test, and each ends on the digest
# of the last turn_end of its served run below.
cli_test(serve_fixture_tests 0 ARGS test fixtures/serve --only scenes STDOUT serve_fixture_tests.txt)

# Served runs: files of message lines in (input/) and the lines expected out (expected/), the API's
# contract. Each sends its test case's player lines, and some send more.
foreach(case pieces action refused fold notices ceiling bad_lines)
    cli_test(serve_${case} 0 ARGS serve fixtures/serve --scripted fixtures/serve/scenes/tests/${case}.toml
             STDIN serve_${case}.jsonl STDOUT serve_${case}.jsonl)
endforeach()
cli_test(serve_dice_run_out 1 ARGS serve fixtures/serve --scripted fixtures/serve/failing/tests/dice_run_out.toml
         STDIN serve_dice_run_out.jsonl STDOUT serve_dice_run_out.jsonl)
# Protocol 3 opened (BRIEF-S6-05). fixtures/made is tests/game/fixtures/made byte for byte, with
# five test cases of its own under scenes/tests/: an entity made by the Storyteller's engine.create
# and by an action's script, made entities refused, the current scene moved by an action, and a
# fact seen through Wren's knows once she learns it. Each passes under mythosline test, and each served
# run sends a made entity's values to the players who may see them, in its schema's order, and,
# in learn_reveals, the fact's text to Wren alone straight after the change of her knows.
cli_test(made_tests 0 ARGS test fixtures/made --only scenes STDOUT made_tests.txt)
foreach(case made_by_tool made_by_script made_refused scene_move learn_reveals)
    cli_test(serve_made_${case} 0 ARGS serve fixtures/made --scripted fixtures/made/scenes/tests/${case}.toml
             STDIN serve_${case}.jsonl STDOUT serve_${case}.jsonl)
endforeach()
# A change whose value refers to an action (BRIEF-S7-08; D-105), on fixtures/action_reference: it
# reaches the players who may see the value, and nothing follows it, since an action is no entity;
# where the same list names a ruling, which is one, its values follow. The last turn_end's digest is
# mythosline test's for cited.toml.
cli_test(serve_action_reference 0
         ARGS serve fixtures/action_reference --scripted fixtures/action_reference/scenes/tests/cited.toml
         STDIN serve_action_reference.jsonl STDOUT serve_action_reference.jsonl)
# Protocol 2 (BRIEF-S4-05). A turn naming its player in a solo session: the one player character
# plays, named or not, and a turn naming anything else is refused.
cli_test(serve_named 0 ARGS serve fixtures/serve --scripted fixtures/serve/scenes/tests/bad_lines.toml
         STDIN serve_named.jsonl STDOUT serve_named.jsonl)
# A table of two: each message sent once to each player who may see it, in the order of the
# experience's players, and nothing else; the last turn_end's digest is mythosline test's for table.toml.
cli_test(serve_table 0 ARGS serve fixtures/table --scripted fixtures/table/scenes/tests/table.toml
         STDIN serve_table.jsonl STDOUT serve_table.jsonl)
# Turns refused for their player (none named, not a string, not a player character) or their empty
# text, then the test case's turn by Wren.
cli_test(serve_table_bad_lines 0 ARGS serve fixtures/table --scripted fixtures/table/scenes/tests/bad_lines.toml
         STDIN serve_table_bad_lines.jsonl STDOUT serve_table_bad_lines.jsonl)
# --stats: the figures go to standard error, after everything else, so standard output is unchanged,
# whether the session ends with code 0 or 1.
cli_test(serve_stats 0 ARGS serve fixtures/serve --scripted fixtures/serve/scenes/tests/pieces.toml --stats
         STDIN serve_pieces.jsonl STDOUT serve_pieces.jsonl STATS_STDERR)
cli_test(serve_dice_run_out_stats 1
         ARGS serve fixtures/serve --scripted fixtures/serve/failing/tests/dice_run_out.toml --stats
         STDIN serve_dice_run_out.jsonl STDOUT serve_dice_run_out.jsonl STATS_STDERR)

# A session that cannot start: the problems and the reason on standard error, one error of kind
# failed on standard output, no ready, and no save made.
cli_test(serve_broken_ref 1 ARGS serve fixtures/broken_ref --save ${cli_tmp}/serve_broken_ref
         STDOUT serve_broken_ref.jsonl STDERR serve_broken_ref.txt ABSENT ${cli_tmp}/serve_broken_ref)
cli_test(serve_no_key 1 ARGS serve fixtures/good --save ${cli_tmp}/serve_no_key
         STDOUT serve_no_key.jsonl STDERR play_no_key.txt ABSENT ${cli_tmp}/serve_no_key)
if(NOT ENGINE_ANTHROPIC)
    # A key, but no backend to use it with: safe only because this build has no HTTP call at all.
    cli_test(serve_no_backend 1 ARGS serve fixtures/good --save ${cli_tmp}/serve_no_backend API_KEY not-a-real-key
             STDOUT serve_no_backend.jsonl STDERR play_no_backend.txt ABSENT ${cli_tmp}/serve_no_backend)
endif()
cli_test(serve_not_a_test_case 1 ARGS serve fixtures/good --scripted fixtures/good/scenes/gate.toml
         STDOUT serve_not_a_test_case.jsonl STDERR serve_not_a_test_case.txt)
cli_test(serve_outside 1 ARGS serve fixtures/good --scripted fixtures/budget/scenes/tests/fold.toml
         STDOUT serve_outside.jsonl STDERR serve_outside.txt)
cli_test(serve_test_case_problems 1 ARGS serve fixtures/budget --scripted fixtures/budget/problems/tests/types.toml
         STDOUT serve_test_case_problems.jsonl STDERR serve_test_case_problems.txt)
cli_test(serve_resume 1 ARGS serve fixtures/budget --scripted fixtures/budget/scenes/tests/resume.toml
         STDOUT serve_resume.jsonl STDERR serve_resume.txt)
if(ENGINE_ANTHROPIC)
    # A save of format 2 (BRIEF-S6-05): fixtures/format_two_save is fixtures/good saved after one turn
    # by the engine as it stood before stage six. A copy of it is refused, with the save format's
    # message, before ready and before any turn, so no model call can be made and the key is never
    # used; the copy is left as it was. Only with the backend: without it, serve refuses for that
    # first (serve_no_backend).
    cli_test(serve_format_two 1 ARGS serve fixtures/good --save ${cli_tmp}/format_two_save API_KEY not-a-real-key
             STDOUT serve_format_two.jsonl STDERR serve_format_two.txt
             COPY fixtures/format_two_save ${cli_tmp}/format_two_save)
endif()
# A path with a non-ASCII letter: on Windows, where the command line arrives in the ANSI code page,
# it cannot be made a path at all; elsewhere it names no file. Either way serve cannot start, and
# says why in its one failed error, which START_FAILURE checks by its form.
cli_test(serve_non_ascii_experience 1 ARGS serve fixtures/café --scripted fixtures/good/x.toml
         START_FAILURE experience)
cli_test(serve_non_ascii_test_case 1 ARGS serve fixtures/good --scripted fixtures/good/café.toml
         START_FAILURE test_case)

# serve's usage errors. --scripted "" is not here: run_engine.cmake cannot pass an empty argument.
set(pieces_case fixtures/serve/scenes/tests/pieces.toml)
cli_test(usage_serve_no_save 2 ARGS serve fixtures/good STDERR usage_serve_no_save.txt)
cli_test(usage_serve_scripted_save 2
         ARGS serve fixtures/serve --scripted ${pieces_case} --save ${cli_tmp}/scripted_save
         STDERR usage_serve_scripted_save.txt ABSENT ${cli_tmp}/scripted_save)
cli_test(usage_serve_scripted_seed 2 ARGS serve fixtures/serve --scripted ${pieces_case} --seed 1
         STDERR usage_serve_scripted_seed.txt)
cli_test(usage_serve_scripted_model 2 ARGS serve fixtures/serve --model claude-opus-5-5 --scripted ${pieces_case}
         STDERR usage_serve_scripted_model.txt)
cli_test(usage_serve_scripted_context_tokens 2
         ARGS serve fixtures/serve --scripted ${pieces_case} --context-tokens 1000
         STDERR usage_serve_scripted_context_tokens.txt)
cli_test(usage_serve_scripted_session_tokens 2
         ARGS serve fixtures/serve --scripted ${pieces_case} --session-tokens 5
         STDERR usage_serve_scripted_session_tokens.txt)
# The first of the five in their fixed order is named, not the first given, and before any check of
# their values.
cli_test(usage_serve_scripted_first 2
         ARGS serve fixtures/serve --session-tokens 0 --model x --scripted ${pieces_case}
         STDERR usage_serve_scripted_model.txt)
cli_test(usage_serve_scripted_twice 2 ARGS serve fixtures/serve --scripted ${pieces_case} --scripted ${pieces_case}
         STDERR usage_serve_scripted_twice.txt)
cli_test(usage_serve_scripted_no_value 2 ARGS serve fixtures/serve --scripted STDERR usage_serve_scripted_no_value.txt)
cli_test(usage_serve_stats_twice 2 ARGS serve fixtures/serve --stats --scripted ${pieces_case} --stats
         STDERR usage_serve_stats_twice.txt)
cli_test(usage_serve_option 2 ARGS serve fixtures/serve --scripted ${pieces_case} --only scenes
         STDERR usage_serve_option.txt)
cli_test(usage_serve_two_experiences 2 ARGS serve fixtures/serve fixtures/good --scripted ${pieces_case}
         STDERR usage_serve_two_experiences.txt)
cli_test(usage_serve_bad_seed 2 ARGS serve fixtures/good --save ${cli_tmp}/serve_bad_seed --seed 12abc
         STDERR usage_serve_bad_seed.txt ABSENT ${cli_tmp}/serve_bad_seed)
cli_test(usage_serve_session_tokens_zero 2
         ARGS serve fixtures/good --save ${cli_tmp}/serve_tokens_zero --session-tokens 0
         STDERR usage_serve_session_tokens_zero.txt ABSENT ${cli_tmp}/serve_tokens_zero)
cli_test(usage_play_scripted 2 ARGS play fixtures/good --save ${cli_tmp}/play_scripted --scripted ${pieces_case}
         STDERR usage_play_scripted.txt ABSENT ${cli_tmp}/play_scripted)

# The message loop itself with the scripted backend: each message one line and flushed, \r\n input,
# escaping and UTF-8, a reply that is not valid UTF-8, a session continued from its save, the
# ceiling in force, and no secret sent to a player who may not see it (BRIEF-S4-05).
engine_add_test(cli_serve cli serve_tests.cpp LIBS engine_cli)
target_include_directories(cli_serve PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_serve PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_serve")

# The console loop, new and continued sessions, refused input, and the budget options, with the
# scripted backend; and the line of model use printed at the end of play.
engine_add_test(cli_console cli console_tests.cpp LIBS engine_cli)
target_include_directories(cli_console PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_console PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_console")

# What a test case's replies become, and a run of one, seen from the scripted backend: the start
# scene a test case names, the stop reasons, the IDs of its tool calls, the token counts, the
# summary reply, the save directory of a test case that resumes, and the player of each turn
# (BRIEF-S4-05).
engine_add_test(cli_test_case cli test_case_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_case PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_test_case PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_test_case")

# A test case's `narrator` (BRIEF-S6-10): as a text and as a table, its problems at file, line and
# column, and a narrator reply missing or left over, on fixtures/narrator.
engine_add_test(cli_test_narrator cli narrator_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_narrator PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)

# serve --scripted on the samples' converted test cases (BRIEF-S6-10): the narration's text messages
# numbered one past the thinker's calls, none for the thinker's replies, and mythosline test's digest.
engine_add_test(cli_serve_narrator cli serve_narrator_tests.cpp LIBS engine_cli nlohmann_json)
target_include_directories(cli_serve_narrator PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)

# A model, an effort and a reply limit for each role (BRIEF-S6-11): the settings worked out from
# --model, --effort and --reply-tokens, defaults filled in; play's and serve's mistakes with them, in
# their words, and their refusal with --scripted, run in-process through run_command_line; --help; each
# role's reply limit reaching its calls; and the Model use: line adding up the three backends.
engine_add_test(cli_role_options cli role_options_tests.cpp LIBS engine_cli)
target_include_directories(cli_role_options PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_role_options PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_role_options")

# Narration flags and status lines (BRIEF-S6-12): serve --scripted on fixtures/status (a table of
# two) sends one flag, naming no viewer, after the flagged turn's turn_end copies, and each player's
# ready and turn_end hold that player's own status lines; play on fixtures/status_solo prints the
# status line before the first prompt and after each turn, and a line for the host after a flagged one.
engine_add_test(cli_serve_flags_status cli serve_flags_status_tests.cpp LIBS engine_cli nlohmann_json)
target_include_directories(cli_serve_flags_status PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
engine_add_test(cli_play_flags_status cli play_flags_status_tests.cpp LIBS engine_cli)
target_include_directories(cli_play_flags_status PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_play_flags_status PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_play_flags_status")

# Sessions (BRIEF-S6-13): a test case's [opening], `close = true` and `open = true` with `resume =
# true`, on fixtures/sessions, and each of their problems at file, line and column, there and on
# fixtures/sessionless; serve --scripted playing the opening before any line, answering close with
# closing and the closing turn and then ending, and on the coterie answering close with "turn":null;
# play on fixtures/sessions_solo playing the opening before the first prompt, and /close.
engine_add_test(cli_test_sessions cli sessions_test_case_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_sessions PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
engine_add_test(cli_serve_sessions cli serve_sessions_tests.cpp LIBS engine_cli nlohmann_json)
target_include_directories(cli_serve_sessions PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
engine_add_test(cli_play_close cli play_close_tests.cpp LIBS engine_cli)
target_include_directories(cli_play_close PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_play_close PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_play_close")

# Corrections and the rewrite of the latest turn (BRIEF-S6-14), on fixtures/corrections (a copy of
# tests/game/fixtures/made with test cases that correct turns): serve --scripted answering each correct
# with one of bad_message, correction or turn_replaced, a rewrite's replay and fresh state, and one that
# cannot finish, and play's /correct on fixtures/sessions_solo; mythosline corrections on a save of that session, on one with none and on a directory
# that is not a save; and test cases with `correct` turns, and each problem of their keys.
engine_add_test(cli_serve_corrections cli serve_corrections_tests.cpp LIBS engine_cli nlohmann_json)
target_include_directories(cli_serve_corrections PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_serve_corrections PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_serve_corrections")
engine_add_test(cli_corrections_command cli corrections_command_tests.cpp LIBS engine_cli)
target_include_directories(cli_corrections_command PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
target_compile_definitions(cli_corrections_command PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_corrections_command")
# A save of format 3, which only corrections and carry still read (BRIEF-S7-11): the V5 starter's
# chronicle that the engine of stage six made, with a turn played again, a flag and a correction.
cli_test(corrections_format_three 0 ARGS corrections ../carry/saves/starter_stage_six
         STDOUT corrections_format_three.txt)
engine_add_test(cli_test_correct cli test_correct_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_correct PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)

# Canned failures and turns played again (BRIEF-S7-09): `fail` in a test case's `model`, `narrator` and
# `summary`, and `retry = true`, on failures/tests in fixtures/sessions and fixtures/corrections and on
# fixtures/budget; and each of their problems, on fixtures/sessions's failure_problems/tests.
engine_add_test(cli_test_case_failures cli test_case_failures_tests.cpp LIBS engine_cli)
target_include_directories(cli_test_case_failures PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)

# The front-end API's additions, and play's dice and /retry (BRIEF-S7-10), with the helpers in turns.hpp.
# Served: whole sessions in expected/serve_put_back_*.jsonl, given input/'s files of the same names, in
# which a player's turn, an opening and a closing are put back and played again; what ready says of a save
# in which a turn waits; the word for each reason a session cannot start; and what each turn used, the
# session's tokens and the save's, and the flags that follow. In play: the dice of the actions the player
# may see, on fixtures/rolls, and what it says of a turn that waits.
foreach(name serve_put_back serve_waiting serve_reasons serve_usage play_rolls play_retry)
    engine_add_test(cli_${name} cli ${name}_tests.cpp LIBS engine_cli nlohmann_json)
    target_include_directories(cli_${name} PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
    target_compile_definitions(cli_${name} PRIVATE CLI_TEST_TMP="${cli_tmp}/cli_${name}")
endforeach()

# A saved chronicle read back, an experience's values described, and the API key checked (BRIEF-S7-12),
# through the command line, with the helpers in command.hpp. The chronicle is the story of
# tests/session/chronicle.hpp, over tests/game/fixtures/sessions; expected/chronicle_*.jsonl hold it whole for
# each viewer. The carried one also reads tests/carry's Salt Road. fixtures/described has schemas with every
# key a value may have, and expected/describe_*.json hold whole descriptions, but none of examples/v5_starter,
# whose sheet changes. check-key asks a stand-in.
foreach(name chronicle_views chronicle_refused chronicle_carried describe check_key)
    engine_add_test(cli_${name} cli ${name}_tests.cpp LIBS engine_cli nlohmann_json)
    target_include_directories(cli_${name} PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
endforeach()
foreach(name chronicle_views chronicle_refused chronicle_carried)
    target_include_directories(cli_${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests/session)
    target_compile_definitions(cli_${name} PRIVATE SESSION_TEST_TMP="${cli_tmp}/cli_${name}")
endforeach()
