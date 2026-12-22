# sample_partial: stage five's second "done when" (design sections 2 and 18, D-026), on the real
# sample: an agent's part is still checked while another agent's part is broken. Two copies of the
# sample are made in WORK; the sample itself is never touched.
#
# On the first, a line that is not TOML is added at the end of scenes/elysium_gate.toml, the sample's
# one scene:
#   - `mythosline validate <copy> --only rules` prints exactly "no problems" and exits 0: the rules'
#     files and scripts are checked, and are clean, while scenes/ is broken;
#   - `mythosline validate <copy> --only scenes` prints exactly the syntax error, at the added line, and
#     "1 problem", and exits 1;
#   - `mythosline validate <copy>` prints the same syntax error, any notes, and a count line starting
#     "1 problem", and exits 1;
#   - `mythosline test <copy>` refuses, as it does for any experience with a problem: its last line is
#     "tests not run: the experience has problems", and it exits 1.
# On the second, rules/schema/character.toml gains a value declared with a kind that does not exist:
#   - `mythosline validate <copy> --only characters` prints, for each file under characters/ in turn,
#     one note that it could not be checked because it depends on rules/schema/character.toml, then
#     "no problems, <n> notes", and exits 0.
# The line and column of the syntax error's message are worked out here; its wording is the TOML
# parser's, so it is taken from the --only scenes run and only its line is checked.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DWORK=<dir>     where the copies are made, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED WORK)
    message(FATAL_ERROR "sample_partial.cmake needs -DWORK=...")
endif()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# expect_code(<what was run> <code> <expected code> <output>): fails, showing the output, if the
# exit code is not the one expected.
function(expect_code what code expected output)
    if(NOT code STREQUAL expected)
        message("${what} printed:\n${output}--- end ---")
        message(FATAL_ERROR "${what} exited with ${code}, expected ${expected}: see above")
    endif()
endfunction()

# The first copy: a syntax error in the one scene file.
set(broken_scene "${WORK}/scene_broken")
set(scene_path scenes/elysium_gate.toml)
file(COPY "${SAMPLE}/" DESTINATION "${broken_scene}")
file(READ "${broken_scene}/${scene_path}" scene)
string(REPLACE "\r\n" "\n" scene "${scene}")
if(NOT scene MATCHES "\n$")
    message(FATAL_ERROR "the sample's ${scene_path} does not end with a line feed")
endif()
string(REGEX MATCHALL "\n" newlines "${scene}")
list(LENGTH newlines line)
math(EXPR line "${line} + 1")  # the line added below
file(WRITE "${broken_scene}/${scene_path}" "${scene}this is not toml\n")

# validate --only rules: clean while scenes/ is broken.
engine_run(out code validate "${broken_scene}" --only rules)
engine_expect("the output of validate --only rules, with scenes/ broken" "no problems\n" "${out}")
expect_code("validate --only rules" "${code}" 0 "${out}")

# validate --only scenes: the syntax error, at the added line, and nothing else.
engine_run(out code validate "${broken_scene}" --only scenes)
expect_code("validate --only scenes" "${code}" 1 "${out}")
string(REPLACE "." "\\." scene_pattern "${scene_path}")
if(NOT out MATCHES "^(${scene_pattern}:${line}:[0-9]+: [^\n]+)\n1 problem\n$")
    message("the output of validate --only scenes:\n${out}--- end ---")
    message(FATAL_ERROR "validate --only scenes did not print exactly one problem, at ${scene_path}:${line}, then \"1 problem\": see above")
endif()
set(syntax_error "${CMAKE_MATCH_1}")

# validate: the same syntax error once, any notes, and a count line starting "1 problem".
engine_run(out code validate "${broken_scene}")
expect_code("validate" "${code}" 1 "${out}")
string(FIND "${out}" "${syntax_error}\n" at)
string(REPLACE "${syntax_error}\n" "" rest "${out}")
string(LENGTH "${out}" out_length)
string(LENGTH "${rest}" rest_length)
string(LENGTH "${syntax_error}\n" error_length)
math(EXPR removed "${out_length} - ${rest_length}")
if(at EQUAL -1 OR NOT removed EQUAL error_length
   OR NOT rest MATCHES "^([^\n]+:[0-9]+:[0-9]+: note: [^\n]+\n)*1 problem(, [0-9]+ notes?)?\n$")
    message("the output of validate:\n${out}--- end ---")
    message(FATAL_ERROR "validate did not print the syntax error once (${syntax_error}), any notes, and a count line starting \"1 problem\": see above")
endif()

# test: refused, as for any experience with a problem.
engine_run(out code test "${broken_scene}")
expect_code("test" "${code}" 1 "${out}")
if(NOT out MATCHES "(^|\n)tests not run: the experience has problems\n$")
    message("the output of test:\n${out}--- end ---")
    message(FATAL_ERROR "test did not end \"tests not run: the experience has problems\": see above")
endif()

# The second copy: a value of a kind that does not exist in the characters' schema.
set(broken_schema "${WORK}/schema_broken")
set(schema_path rules/schema/character.toml)
file(COPY "${SAMPLE}/" DESTINATION "${broken_schema}")
file(READ "${broken_schema}/${schema_path}" schema)
file(WRITE "${broken_schema}/${schema_path}" "${schema}\n[values.bloodline]\nkind = \"colour\"\n")

# validate --only characters: one note per character file, each depending on the broken schema.
file(GLOB characters LIST_DIRECTORIES false RELATIVE "${broken_schema}" "${broken_schema}/characters/*.toml")
list(SORT characters)
list(LENGTH characters count)
if(count EQUAL 0)
    message(FATAL_ERROR "the sample has no file under characters/")
endif()
set(expected "^")
foreach(character IN LISTS characters)
    string(REPLACE "." "\\." character_pattern "${character}")
    string(APPEND expected "${character_pattern}:[0-9]+:[0-9]+: note: could not check: depends on rules/schema/character\\.toml, which has problems\n")
endforeach()
if(count EQUAL 1)
    string(APPEND expected "no problems, 1 note\n$")
else()
    string(APPEND expected "no problems, ${count} notes\n$")
endif()
engine_run(out code validate "${broken_schema}" --only characters)
expect_code("validate --only characters, with ${schema_path} broken" "${code}" 0 "${out}")
if(NOT out MATCHES "${expected}")
    message("the output of validate --only characters, with ${schema_path} broken:\n${out}--- end ---")
    message(FATAL_ERROR "validate --only characters did not print one note for each of ${characters}, each depending on ${schema_path}, then \"no problems, ${count} notes\": see above")
endif()

message("--only rules is clean with scenes/ broken; --only characters notes ${count} files with ${schema_path} broken")
file(REMOVE_RECURSE "${WORK}")
