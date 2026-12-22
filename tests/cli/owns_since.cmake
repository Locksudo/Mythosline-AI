# cli_owns_since (BRIEF-S5-03): an agent's changes found from a snapshot, and the same changes given
# as a list. Run with cmake -P from tests/cli, so the fixture is at fixtures/owned.
#
#   -DENGINE=<path>    the engine executable
#   -DSCRATCH=<dir>    where the copy of the experience and the snapshot are made; removed after
#
# It copies fixtures/owned into SCRATCH and snapshots the copy into a file beside it (a snapshot
# inside would itself show as a change). Then, as the rules agent, it changes a rules script, adds
# a scene, removes a character, and edits experience.toml to give `scenes` to itself. owns --since
# must report the removed character and experience.toml, and nothing else: the rules script is the
# agent's, and so is the new scene by the table as it now stands, but the change to the table is
# still outside its part. The same four paths, given on standard input as absolute paths, must give
# the same report. Output is checked as run_engine.cmake checks it: no carriage return, and every
# line exactly as expected.
cmake_minimum_required(VERSION 3.20)

foreach(required ENGINE SCRATCH)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "owns_since.cmake needs -D${required}=...")
    endif()
endforeach()

set(expected "characters/marcus.toml: owned by characters-agent, not rules-agent
experience.toml: owned by lead-agent, not rules-agent
2 paths outside rules-agent's part
")

set(failed "")

# Runs the engine with `args` (a list), standard input from `input`, and checks its exit code and
# its output: standard output `want_out`, standard error empty.
function(check_run label want_code want_out input)
    execute_process(
        COMMAND "${ENGINE}" ${ARGN}
        INPUT_FILE "${input}"
        RESULT_VARIABLE code
        OUTPUT_FILE "${SCRATCH}/stdout"
        ERROR_FILE "${SCRATCH}/stderr"
    )
    set(problems "")
    file(READ "${SCRATCH}/stdout" out HEX)
    if(out MATCHES "^(..)*0d")
        string(APPEND problems "standard output has a carriage return\n")
    endif()
    file(READ "${SCRATCH}/stdout" out)
    file(READ "${SCRATCH}/stderr" err)
    if(NOT "${code}" STREQUAL "${want_code}")
        string(APPEND problems "exit code ${code}, expected ${want_code}\n")
    endif()
    if(NOT "${out}" STREQUAL "${want_out}")
        string(APPEND problems "standard output differs\n--- expected ---\n${want_out}--- actual ---\n${out}--- end ---\n")
    endif()
    if(NOT "${err}" STREQUAL "")
        string(APPEND problems "standard error is not empty\n--- actual ---\n${err}--- end ---\n")
    endif()
    if(NOT problems STREQUAL "")
        set(failed "${failed}${label}:\n${problems}" PARENT_SCOPE)
    endif()
endfunction()

set(copy "${SCRATCH}/copy")
set(snapshot "${SCRATCH}/before.txt")
set(empty "${CMAKE_CURRENT_LIST_DIR}/input/empty.txt")
file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")
file(COPY "${CMAKE_CURRENT_LIST_DIR}/fixtures/owned/" DESTINATION "${copy}")

# The snapshot, beside the copy.
execute_process(
    COMMAND "${ENGINE}" snapshot "${copy}"
    INPUT_FILE "${empty}"
    RESULT_VARIABLE code
    OUTPUT_FILE "${snapshot}"
    ERROR_VARIABLE err
)
if(NOT code STREQUAL "0" OR NOT err STREQUAL "")
    message(FATAL_ERROR "mythosline snapshot ${copy}: exit code ${code}\n${err}")
endif()
file(STRINGS "${snapshot}" lines)
list(LENGTH lines count)
if(count EQUAL 0)
    message(FATAL_ERROR "mythosline snapshot ${copy} wrote nothing")
endif()

# The rules agent's work: a changed script, a new scene, a removed character, and the owners table
# edited to give `scenes` to the rules agent.
file(APPEND "${copy}/rules/actions/check.lua" "-- a line the rules agent added\n")
file(WRITE "${copy}/scenes/dock.toml" "title = \"The dock\"\n")
file(REMOVE "${copy}/characters/marcus.toml")
file(READ "${copy}/experience.toml" table)
string(REPLACE "scenes = \"scenes-agent\"" "scenes = \"rules-agent\"" edited "${table}")
if(edited STREQUAL table)
    message(FATAL_ERROR "fixtures/owned/experience.toml no longer gives scenes to scenes-agent")
endif()
file(WRITE "${copy}/experience.toml" "${edited}")

check_run("owns --since" 1 "${expected}" "${empty}" owns "${copy}" --as rules-agent --since "${snapshot}")

# The same four paths on standard input, absolute, in another order.
file(WRITE "${SCRATCH}/changed.txt"
     "${copy}/scenes/dock.toml\n"
     "${copy}/experience.toml\n"
     "${copy}/rules/actions/check.lua\n"
     "${copy}/characters/marcus.toml\n")
check_run("owns with the paths on standard input" 1 "${expected}" "${SCRATCH}/changed.txt"
          owns "${copy}" --as rules-agent)

file(REMOVE_RECURSE "${SCRATCH}")
if(NOT failed STREQUAL "")
    message("${failed}")
    message(FATAL_ERROR "cli_owns_since: see above")
endif()
