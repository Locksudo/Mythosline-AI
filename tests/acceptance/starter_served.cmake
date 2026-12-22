# starter_served: the starter's session zero through the API. `mythosline serve examples/v5_starter
# --scripted scenes/tests/served.toml`, with no client, is sent that test case's lines as
# acceptance_player_lines writes them with --turns, its closing turn as {"type":"close"}, and ends on
# the digest `mythosline test` prints for it. served.toml is session zero up to and including its closing:
# serve ends the session at a closing and cannot continue a save part way through a test case, so it
# cannot play scenes/tests/session_zero.toml, whose resume and second session `mythosline test` plays
# (starter_tests_pass). The run passes if
#   - it exits 0 with nothing on standard error;
#   - every line but an error names "viewer":"character.player", and its one `ready` holds
#     "protocol":3;
#   - it sends one `opening`, then a `turn_end` for each of the test case's turns, the opening and the
#     closing included, then one `closing`, in that order of first appearance; the last `turn_end`'s
#     digest is the one `mythosline test` prints for served.toml;
#   - no line holds a value only the Storyteller sees: the character's want or need, a person's clan,
#     want, need or notes, or anything of the session's record.
# No network: the replies are the test case's, and ANTHROPIC_API_KEY is removed.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample (not used; run_engine.cmake asks for it)
#   -DSTARTER=<dir>    examples/v5_starter
#   -DCLIENT=<path>    mythosline-client (not run)
#   -DLINES=<path>     acceptance_player_lines
#   -DWORK=<dir>       a scratch directory, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)

if(NOT DEFINED STARTER)
    message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -DSTARTER=...")
endif()

set(case scenes/tests/served.toml)
set(player character.player)
# The opening, four players' turns and the closing.
set(turns_played 6)
# Texts only the Storyteller sees, each checked to be in the starter's files first, so that a change
# to the starter cannot leave this test checking for nothing.
set(secrets
    "To keep working nights at the ambulance station"
    "To accept what she is before it costs a patient their life"
    "To keep his gym out of the Prince's politics"
    "To admit he turned Mara for company"
    "A seat on the Prince's council")
file(READ "${STARTER}/${case}" case_text)
foreach(secret IN LISTS secrets)
    string(FIND "${case_text}" "${secret}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "${case} does not hold '${secret}': the secrets checked here are not the starter's")
    endif()
endforeach()

engine_test_digests(EXPERIENCE "${STARTER}")
if(NOT DEFINED engine_test_digest_${case})
    message(FATAL_ERROR "mythosline test printed no PASS line for ${case}")
endif()
set(digest "${engine_test_digest_${case}}")

player_lines(code err "${STARTER}/${case}" "${WORK}/turns.jsonl" EXPERIENCE "${STARTER}" TURNS)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines --turns on ${case} exited with ${code}, expected 0:\n${err}")
endif()
file(READ "${WORK}/turns.jsonl" sent)
if(NOT sent MATCHES "\n{\"type\":\"close\"}\n$")
    message(FATAL_ERROR "the lines written for ${case} do not end in {\"type\":\"close\"}:\n${sent}")
endif()

serve_run(run "${STARTER}/${case}" "${WORK}/turns.jsonl" EXPERIENCE "${STARTER}")

set(failed "")
if(NOT run_code STREQUAL "0")
    string(APPEND failed "exit code ${run_code}, expected 0\n")
endif()
if(NOT run_err STREQUAL "")
    string(APPEND failed "standard error is not empty:\n${run_err}--- end ---\n")
endif()

set(served "${run_out}")
set(line_number 0)
set(readies 0)
set(order "")  # the first appearance of opening, turn_end and closing, in order
set(turn_ends 0)
set(last_digest "")
while(NOT served STREQUAL "")
    string(FIND "${served}" "\n" line_end)
    if(line_end EQUAL -1)
        string(APPEND failed "standard output does not end in a line feed\n")
        break()
    endif()
    string(SUBSTRING "${served}" 0 ${line_end} line)
    math(EXPR rest "${line_end} + 1")
    string(SUBSTRING "${served}" ${rest} -1 served)
    math(EXPR line_number "${line_number} + 1")

    foreach(secret IN LISTS secrets)
        string(FIND "${line}" "${secret}" at)
        if(NOT at EQUAL -1)
            string(APPEND failed "line ${line_number} holds '${secret}', which only the Storyteller sees: ${line}\n")
        endif()
    endforeach()
    string(FIND "${line}" "session_record." at)
    if(NOT at EQUAL -1)
        string(APPEND failed "line ${line_number} names the session's record, which only the Storyteller sees: ${line}\n")
    endif()

    string(JSON type ERROR_VARIABLE json_error GET "${line}" type)
    if(json_error)
        string(APPEND failed "line ${line_number} is not a message with a type: ${line}\n")
        continue()
    endif()
    if(type STREQUAL "error")
        continue()  # for the front-end itself, naming no viewer
    endif()
    string(JSON viewer ERROR_VARIABLE json_error GET "${line}" viewer)
    if(json_error OR NOT viewer STREQUAL player)
        string(APPEND failed "line ${line_number} does not name \"viewer\":\"${player}\": ${line}\n")
    endif()

    if(type STREQUAL "ready")
        math(EXPR readies "${readies} + 1")
        string(JSON protocol_type ERROR_VARIABLE json_error TYPE "${line}" protocol)
        set(protocol "")
        if(NOT json_error)
            string(JSON protocol GET "${line}" protocol)
        endif()
        if(NOT protocol_type STREQUAL "NUMBER" OR NOT protocol STREQUAL "3")
            string(APPEND failed "ready does not hold \"protocol\":3: ${line}\n")
        endif()
    elseif(type STREQUAL "change")
        # A value only the Storyteller sees is never sent; the character's own clan is its player's.
        string(JSON entity GET "${line}" entity)
        string(JSON value GET "${line}" value)
        if(value MATCHES "^(want|need|notes)$" OR (value STREQUAL "clan" AND NOT entity STREQUAL player))
            string(APPEND failed "line ${line_number} sends ${entity}'s ${value}: ${line}\n")
        endif()
    elseif(type STREQUAL "opening" OR type STREQUAL "closing")
        list(APPEND order "${type}")
    elseif(type STREQUAL "turn_end")
        math(EXPR turn_ends "${turn_ends} + 1")
        if(NOT "turn_end" IN_LIST order)
            list(APPEND order turn_end)
        endif()
        string(JSON last_digest GET "${line}" digest)
    endif()
endwhile()

if(NOT readies EQUAL 1)
    string(APPEND failed "${readies} ready messages, expected 1\n")
endif()
if(NOT order STREQUAL "opening;turn_end;closing")
    string(APPEND failed "opening, turn_end and closing first came in the order '${order}', expected 'opening;turn_end;closing'\n")
endif()
if(NOT turn_ends EQUAL turns_played)
    string(APPEND failed "${turn_ends} turn_end messages, expected ${turns_played}\n")
endif()
if(NOT last_digest STREQUAL digest)
    string(APPEND failed "the last turn_end has the digest '${last_digest}', not '${digest}' as mythosline test prints\n")
endif()

if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "serve on ${case}: see above")
endif()
message("${line_number} lines served; the last turn_end has state ${digest}, as mythosline test prints")
file(REMOVE_RECURSE "${WORK}")
