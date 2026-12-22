# agents_parallel: stage five's third "done when" (design sections 2 and 18, D-019). Three stand-in
# agents build one experience at once, each in its own copy of the sample made from the same
# starting point, as three agents on their own branches or worktrees would. Each checks with
# `mythosline owns` that it stayed in its own part, by the owners table in the sample's experience.toml;
# one of them, on purpose, did not. Then the three copies are merged, and the result must validate
# with no warning and pass every test case. Nothing here needs the network or an API key.
#
# The three agents and their changes. Each change is the files under
# tests/acceptance/agents/<agent>/, written over the agent's copy at the same paths:
#   rules-agent    adds a skill, Subterfuge (rules/skills/subterfuge.toml); declares its rating on
#                  every character, with a default of 0, in rules/schema/character.toml, which is
#                  what refers to it; rewrites the line of rules/actions/feed.lua that works out the
#                  Hunger after feeding, giving the same result for every Hunger and amount; and
#                  adds rules/tests/subterfuge.toml, a check whose pool uses the new skill.
#   setting-agent  rewrites the text of fact.prince (setting/facts/prince.toml) and adds nothing: a
#                  new fact would be referred to by nothing until the characters' agent cited it.
#   scenes-agent   rewrites the description of the one scene (scenes/elysium_gate.toml), adds
#                  scenes/tests/stage_door.toml, which plays it, and also rewrites Marcus's concept
#                  to suit it in characters/marcus.toml, a file characters-agent owns: the planted
#                  breach, which its own `owns` must report.
# The engine has one scene per session today and nothing would refer to a second, so no agent adds
# one.
#
# A file an agent changes, rather than adds, is a whole copy of the sample's file with the agent's
# edit made in it, so a later change to that file in the sample would be undone by the agent's copy.
# tests/acceptance/agents/<agent>.base guards against that: it holds the line `mythosline snapshot`
# prints for each such file as the sample had it when the agent's copy was made, and step 2 fails if
# the sample's file has changed since. Then make the sample's change in the agent's copy too, and
# take the new line from `mythosline snapshot examples/v5_sample`.
#
# The steps, in a scratch directory WORK that is replaced on every run. Every program is run with
# WORK as its current directory, and is given each copy by its name there, as an agent working
# beside the others would give it. Steps 2 to 6 are run agent by agent for each step in turn, as
# three agents working at once on copies that share nothing would interleave them.
#   1. The sample is copied to start/, and start/ to rules_copy/, setting_copy/ and scenes_copy/.
#   2. Each agent takes a snapshot of its copy: `mythosline snapshot <copy> > <agent>.snapshot`.
#   3. Each agent makes its change. Every file it writes must be new or differ from start/'s.
#   4. Each agent runs `mythosline owns <copy> --as <agent> --since <agent>.snapshot`. rules-agent and
#      setting-agent must print exactly "no paths outside <agent>'s part" and exit 0; scenes-agent
#      must print exactly "characters/marcus.toml: owned by characters-agent, not scenes-agent" and
#      "1 path outside scenes-agent's part", and exit 1.
#   5. Each agent runs `mythosline owns <copy> --as <agent>` with, on standard input, the paths it wrote,
#      relative to WORK, as its own record of its work would give them: the same output and exit code
#      as step 4.
#   6. Each agent runs `mythosline validate <copy> --only <its directory> --strict`: exactly
#      "no problems", exit 0.
#   7. The copies are merged into merged/: a copy of start/ with every file an agent added or changed
#      copied in, and every file it removed removed. No two agents may have changed the same path.
#   8. `mythosline validate merged --strict` prints exactly "no problems" and exits 0, and
#      `mythosline test merged` exits 0 with a last line "<n> tests: <n> passed, 0 failed", <n> being
#      the sample's test cases and the agents' new ones together.
# The first step that fails stops the script, naming the step and the agent, with what the engine
# printed on standard output and standard error and its exit code.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DAGENTS=<dir>   tests/acceptance/agents
#   -DWORK=<dir>     the scratch directory, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
foreach(required AGENTS WORK)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "agents_parallel.cmake needs -D${required}=...")
    endif()
endforeach()

# Each agent, the copy it works in and the directory of the experience it owns, in step order.
set(agents rules-agent setting-agent scenes-agent)
set(rules-agent_copy rules_copy)
set(rules-agent_part rules)
set(setting-agent_copy setting_copy)
set(setting-agent_part setting)
set(scenes-agent_copy scenes_copy)
set(scenes-agent_part scenes)

# What step 4 and step 5 must print for each agent, and the exit code.
set(rules-agent_owns "no paths outside rules-agent's part\n")
set(rules-agent_owns_code 0)
set(setting-agent_owns "no paths outside setting-agent's part\n")
set(setting-agent_owns_code 0)
set(scenes-agent_owns "characters/marcus.toml: owned by characters-agent, not scenes-agent\n1 path outside scenes-agent's part\n")
set(scenes-agent_owns_code 1)

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(WRITE "${WORK}/no_input.txt" "")

# work_run(<prefix> <input file> <argument>...): runs the engine once in WORK with the arguments,
# the input file as its standard input and no ANTHROPIC_API_KEY, and sets <prefix>_out and
# <prefix>_err to what it printed, each \r\n turned into \n, and <prefix>_code to its exit code.
function(work_run prefix input)
    unset(ENV{ANTHROPIC_API_KEY})
    execute_process(
        COMMAND "${ENGINE}" ${ARGN}
        WORKING_DIRECTORY "${WORK}"
        INPUT_FILE "${input}"
        RESULT_VARIABLE code
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err
    )
    string(REPLACE "\r\n" "\n" out "${out}")
    string(REPLACE "\r\n" "\n" err "${err}")
    set(${prefix}_out "${out}" PARENT_SCOPE)
    set(${prefix}_err "${err}" PARENT_SCOPE)
    set(${prefix}_code "${code}" PARENT_SCOPE)
endfunction()

# step_failed(<step> <what was expected> <prefix>): stops the script, naming the step, with what was
# expected and what the engine printed, from <prefix>_out, <prefix>_err and <prefix>_code.
function(step_failed step expected prefix)
    # As it is: FATAL_ERROR would rewrap the engine's lines.
    message("${step} failed: expected ${expected}\n--- exit code ${${prefix}_code}; standard output ---\n${${prefix}_out}--- standard error ---\n${${prefix}_err}--- end ---")
    message(FATAL_ERROR "${step} failed: see above (the copies are in ${WORK})")
endfunction()

# expect_run(<step> <prefix> <expected output> <expected code>): fails the step unless the run in
# <prefix> printed exactly the expected output, nothing on standard error, and exited with the code.
function(expect_run step prefix expected code)
    if(NOT ${prefix}_out STREQUAL expected OR NOT ${prefix}_err STREQUAL "" OR NOT ${prefix}_code STREQUAL code)
        step_failed("${step}" "exit code ${code} and nothing on standard error, with exactly this on standard output:\n${expected}" ${prefix})
    endif()
endfunction()

# files_in(<variable> <dir>): every ordinary file under dir, as a path relative to it with '/'
# separators, sorted.
function(files_in variable dir)
    file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${dir}" "${dir}/*")
    list(SORT files)
    set(${variable} "${files}" PARENT_SCOPE)
endfunction()

# same_file(<variable> <a> <b>): true if both files exist and hold the same bytes.
function(same_file variable a b)
    set(same FALSE)
    if(EXISTS "${a}" AND EXISTS "${b}")
        file(SHA256 "${a}" hash_a)
        file(SHA256 "${b}" hash_b)
        if(hash_a STREQUAL hash_b)
            set(same TRUE)
        endif()
    endif()
    set(${variable} ${same} PARENT_SCOPE)
endfunction()

# copy_over(<source file> <destination file>): writes the source file's bytes over the destination,
# making its directory if need be, and fails unless the destination then holds them. file(COPY) on
# its own will not do: it leaves a file alone if one with the same modification time is already
# there, which a fresh checkout gives an agent's file and the sample's file it replaces.
function(copy_over source destination)
    get_filename_component(directory "${destination}" DIRECTORY)
    file(REMOVE "${destination}")
    file(COPY "${source}" DESTINATION "${directory}")
    same_file(copied "${source}" "${destination}")
    if(NOT copied)
        message(FATAL_ERROR "could not copy ${source} to ${destination}")
    endif()
endfunction()

# 1. The starting point, and one copy of it for each agent.
file(COPY "${SAMPLE}/" DESTINATION "${WORK}/start")
if(NOT EXISTS "${WORK}/start/experience.toml")
    message(FATAL_ERROR "1. the sample was not copied to ${WORK}/start")
endif()
foreach(agent IN LISTS agents)
    file(COPY "${WORK}/start/" DESTINATION "${WORK}/${${agent}_copy}")
endforeach()

# 2. Each agent's snapshot, which must show every file it is about to change as its .base file has it.
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    unset(ENV{ANTHROPIC_API_KEY})
    execute_process(
        COMMAND "${ENGINE}" snapshot ${copy}
        WORKING_DIRECTORY "${WORK}"
        INPUT_FILE "${WORK}/no_input.txt"
        RESULT_VARIABLE snapshot_code
        OUTPUT_FILE "${WORK}/${agent}.snapshot"
        ERROR_VARIABLE snapshot_err
    )
    file(READ "${WORK}/${agent}.snapshot" snapshot_out)
    string(REPLACE "\r\n" "\n" snapshot_out "${snapshot_out}")
    if(NOT snapshot_code STREQUAL "0" OR NOT snapshot_err STREQUAL "" OR snapshot_out STREQUAL "")
        step_failed("2. ${agent}: mythosline snapshot ${copy} > ${agent}.snapshot"
                    "exit code 0, a line per file and nothing on standard error" snapshot)
    endif()
    file(STRINGS "${AGENTS}/${agent}.base" base_lines REGEX "^[0-9a-f]+ ")
    if(base_lines STREQUAL "")
        message(FATAL_ERROR "2. ${agent}: ${AGENTS}/${agent}.base names no file")
    endif()
    foreach(base_line IN LISTS base_lines)
        string(FIND "\n${snapshot_out}" "\n${base_line}\n" found)
        if(found EQUAL -1)
            string(REGEX REPLACE "^[0-9a-f]+ " "" path "${base_line}")
            message(FATAL_ERROR "2. ${agent}: the sample's ${path} has changed since "
                    "tests/acceptance/agents/${agent}/${path} was made from it, and writing the agent's "
                    "copy over it would undo that change. Make the sample's change in the agent's copy "
                    "too, then put the file's line from `mythosline snapshot examples/v5_sample` in "
                    "tests/acceptance/agents/${agent}.base.")
        endif()
    endforeach()
endforeach()

# 3. Each agent's change, written over its copy. A file that matched start/'s would change nothing,
# and the checks after it would prove less than they claim.
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    files_in(written "${AGENTS}/${agent}")
    if(written STREQUAL "")
        message(FATAL_ERROR "3. ${agent}: ${AGENTS}/${agent} holds no file")
    endif()
    set(${agent}_list "")
    foreach(path IN LISTS written)
        same_file(unchanged "${AGENTS}/${agent}/${path}" "${WORK}/start/${path}")
        if(unchanged)
            message(FATAL_ERROR "3. ${agent}: tests/acceptance/agents/${agent}/${path} is the same as the sample's, so it changes nothing")
        endif()
        copy_over("${AGENTS}/${agent}/${path}" "${WORK}/${copy}/${path}")
        string(APPEND ${agent}_list "${copy}/${path}\n")
    endforeach()
    # The agent's own record of what it wrote, for step 5.
    file(WRITE "${WORK}/${agent}.written" "${${agent}_list}")
endforeach()

# 4. Each agent's check against its snapshot.
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    work_run(owns "${WORK}/no_input.txt" owns ${copy} --as ${agent} --since ${agent}.snapshot)
    expect_run("4. ${agent}: mythosline owns ${copy} --as ${agent} --since ${agent}.snapshot"
               owns "${${agent}_owns}" ${${agent}_owns_code})
endforeach()

# 5. The same check from the agent's own list of the paths it wrote.
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    work_run(owns "${WORK}/${agent}.written" owns ${copy} --as ${agent})
    expect_run("5. ${agent}: mythosline owns ${copy} --as ${agent} < ${agent}.written"
               owns "${${agent}_owns}" ${${agent}_owns_code})
endforeach()

# 6. Each agent validates its own part, warnings included.
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    set(part ${${agent}_part})
    work_run(validate "${WORK}/no_input.txt" validate ${copy} --only ${part} --strict)
    expect_run("6. ${agent}: mythosline validate ${copy} --only ${part} --strict" validate "no problems\n" 0)
endforeach()

# 7. The merge: start/, with each agent's added and changed files copied in and its removed files
# removed. Each path may be changed by one agent only.
file(COPY "${WORK}/start/" DESTINATION "${WORK}/merged")
files_in(start_files "${WORK}/start")
set(changed_by_anyone "")
set(added_tests 0)
foreach(agent IN LISTS agents)
    set(copy ${${agent}_copy})
    files_in(copy_files "${WORK}/${copy}")
    set(changed "")
    foreach(path IN LISTS copy_files)
        same_file(unchanged "${WORK}/${copy}/${path}" "${WORK}/start/${path}")
        if(NOT unchanged)
            list(APPEND changed "${path}")
            if(NOT path IN_LIST start_files AND path MATCHES "(^|/)tests/[^/]+\\.toml$")
                math(EXPR added_tests "${added_tests} + 1")
            endif()
            copy_over("${WORK}/${copy}/${path}" "${WORK}/merged/${path}")
        endif()
    endforeach()
    foreach(path IN LISTS start_files)
        if(NOT path IN_LIST copy_files)
            list(APPEND changed "${path}")
            file(REMOVE "${WORK}/merged/${path}")
        endif()
    endforeach()
    foreach(path IN LISTS changed)
        if(path IN_LIST changed_by_anyone)
            message(FATAL_ERROR "7. ${agent} changed ${path}, which another agent changed too: the merge would lose one change")
        endif()
    endforeach()
    list(APPEND changed_by_anyone ${changed})
endforeach()

# 8. The merged experience validates with no warning and passes every test case, old and new.
work_run(validate "${WORK}/no_input.txt" validate merged --strict)
expect_run("8. mythosline validate merged --strict" validate "no problems\n" 0)

set(start_tests "${start_files}")
list(FILTER start_tests INCLUDE REGEX "(^|/)tests/[^/]+\\.toml$")
list(LENGTH start_tests sample_tests)
math(EXPR all_tests "${sample_tests} + ${added_tests}")
work_run(test "${WORK}/no_input.txt" test merged)
string(REGEX REPLACE "\n$" "" test_trimmed "${test_out}")
string(FIND "${test_trimmed}" "\n" last_newline REVERSE)
math(EXPR last_start "${last_newline} + 1")
string(SUBSTRING "${test_trimmed}" ${last_start} -1 test_last)
set(expected_last "${all_tests} tests: ${all_tests} passed, 0 failed")
if(NOT test_code STREQUAL "0" OR NOT test_err STREQUAL "" OR NOT test_last STREQUAL expected_last)
    step_failed("8. mythosline test merged"
                "exit code 0, nothing on standard error, and a last line \"${expected_last}\" (${sample_tests} of the sample's test cases and ${added_tests} the agents added)"
                test)
endif()

list(LENGTH changed_by_anyone merged_changes)
message("three agents worked at once; each owns check reported what it should; the merge of their ${merged_changes} changed files validates and passes ${all_tests} test cases")
file(REMOVE_RECURSE "${WORK}")
