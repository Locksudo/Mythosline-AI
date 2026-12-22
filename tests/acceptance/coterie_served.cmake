# coterie_served: stage four's second "done when", and the serve half of its third. `mythosline serve
# examples/v5_coterie --scripted scenes/tests/coterie.toml`, with no client, is sent the test case's
# four turns, two by each player, as acceptance_player_lines writes them with --turns, and passes
# if
#   - it exits 0 with nothing on standard error;
#   - its standard output is exactly expected_coterie_served.jsonl, checked by hand against the
#     design's tables of who is sent what (sections 15 and 17): each player's copy of a message,
#     Wren's first and then Ash's, a value or an action to its audience only, a whisper to the one
#     player it names, and turn_start, the narration, the notice, the budget and turn_end to both;
#   - the digest of the last turn_end sent to each player is the one `mythosline test` prints for
#     coterie.toml, so the session ends on the same state through serve as through mythosline test;
#   - no secret leaks, on every line, by its viewer: no line for Wren holds Ash's clan or Ash's
#     whisper, and no line for Ash holds Wren's clan, fact.marcus_debt or Wren's whisper; no line at
#     all holds Marcus's clan, his allegiance's words, the Prince's name in fact.prince's text,
#     "attitude", "allegiance", action.spot or action.learn; action.sense is in no line for Wren;
#     each whisper's text is in exactly one line; and every line but an error names character.wren
#     or character.ash as its viewer.
# The secret words are the coterie's own; each is checked to be in its file first, so that a word
# spelled otherwise there fails here instead of passing unseen. No network: the replies are the test
# case's, and ANTHROPIC_API_KEY is removed.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample
#   -DCOTERIE=<dir>    examples/v5_coterie
#   -DCLIENT=<path>    mythosline-client (not run)
#   -DLINES=<path>     acceptance_player_lines
#   -DWORK=<dir>       a scratch directory, in the build tree; replaced on every run
#   -DEXPECTED=<file>  expected_coterie_served.jsonl
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)
foreach(required COTERIE EXPECTED)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

set(case scenes/tests/coterie.toml)
set(wren character.wren)
set(ash character.ash)
set(wren_whisper "A man in a long coat across the street has been watching you since you arrived.")
set(ash_whisper "Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him.")

# The secrets, each where BRIEF-S4-06 wrote it: <file>|<word>.
set(secret_sources
    "characters/ash.toml|Nosferatu"
    "characters/wren.toml|Toreador"
    "characters/marcus.toml|Ventrue"
    "characters/marcus.toml|Lucien Grey"
    "setting/facts/marcus_debt.toml|blood debt"
    "setting/facts/prince.toml|Cornelius Vey"
    "${case}|${wren_whisper}"
    "${case}|${ash_whisper}")
foreach(source IN LISTS secret_sources)
    string(FIND "${source}" "|" bar)
    string(SUBSTRING "${source}" 0 ${bar} path)
    math(EXPR word_start "${bar} + 1")
    string(SUBSTRING "${source}" ${word_start} -1 word)
    file(READ "${COTERIE}/${path}" text)
    string(FIND "${text}" "${word}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "${path} does not hold '${word}': the secrets checked here are not the coterie's")
    endif()
endforeach()

# Words no line may hold, whoever its viewer; and words no line for one player may hold.
set(nobody_words Ventrue "Lucien Grey" "blood debt" "Cornelius Vey" "\"attitude\"" "\"allegiance\"" action.spot
    action.learn)
set(not_for_${wren} Nosferatu "${ash_whisper}" action.sense)
set(not_for_${ash} Toreador fact.marcus_debt "${wren_whisper}")

engine_test_digests(EXPERIENCE "${COTERIE}")
if(NOT DEFINED engine_test_digest_${case})
    message(FATAL_ERROR "mythosline test printed no PASS line for ${case}")
endif()
set(digest "${engine_test_digest_${case}}")

# 1. The test case's turns, as API messages.
player_lines(code err "${COTERIE}/${case}" "${WORK}/turns.jsonl" EXPERIENCE "${COTERIE}" TURNS)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines --turns on ${case} exited with ${code}, expected 0:\n${err}")
endif()

# 2. serve, with no client.
serve_run(run "${COTERIE}/${case}" "${WORK}/turns.jsonl" EXPERIENCE "${COTERIE}")

# 3. What it printed.
set(failed "")
if(NOT run_code STREQUAL "0")
    string(APPEND failed "exit code ${run_code}, expected 0\n")
endif()
if(NOT run_err STREQUAL "")
    string(APPEND failed "standard error is not empty:\n${run_err}--- end ---\n")
endif()
file(READ "${EXPECTED}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
if(NOT run_out STREQUAL expected)
    string(APPEND failed "standard output differs\n--- expected ---\n${expected}--- actual ---\n${run_out}--- end ---\n")
endif()

# 4. Every line, read one at a time with string(JSON), as a line can hold a ';', which would split a
# CMake list.
set(served "${run_out}")
set(line_number 0)
set(wren_whisper_lines 0)
set(ash_whisper_lines 0)
set(last_digest_${wren} "")
set(last_digest_${ash} "")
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

    foreach(word IN LISTS nobody_words)
        string(FIND "${line}" "${word}" at)
        if(NOT at EQUAL -1)
            string(APPEND failed "line ${line_number} holds ${word}, which no player may see: ${line}\n")
        endif()
    endforeach()
    string(FIND "${line}" "${wren_whisper}" at)
    if(NOT at EQUAL -1)
        math(EXPR wren_whisper_lines "${wren_whisper_lines} + 1")
    endif()
    string(FIND "${line}" "${ash_whisper}" at)
    if(NOT at EQUAL -1)
        math(EXPR ash_whisper_lines "${ash_whisper_lines} + 1")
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
    if(json_error OR NOT (viewer STREQUAL wren OR viewer STREQUAL ash))
        string(APPEND failed "line ${line_number} does not name ${wren} or ${ash} as its viewer: ${line}\n")
        continue()
    endif()
    foreach(word IN LISTS not_for_${viewer})
        string(FIND "${line}" "${word}" at)
        if(NOT at EQUAL -1)
            string(APPEND failed "line ${line_number}, for ${viewer}, holds ${word}: ${line}\n")
        endif()
    endforeach()
    if(type STREQUAL "turn_end")
        string(JSON last_digest_${viewer} GET "${line}" digest)
    endif()
endwhile()

if(NOT wren_whisper_lines EQUAL 1)
    string(APPEND failed "Wren's whisper is in ${wren_whisper_lines} lines, expected 1\n")
endif()
if(NOT ash_whisper_lines EQUAL 1)
    string(APPEND failed "Ash's whisper is in ${ash_whisper_lines} lines, expected 1\n")
endif()
foreach(viewer IN ITEMS ${wren} ${ash})
    if(NOT last_digest_${viewer} STREQUAL digest)
        string(APPEND failed "the last turn_end for ${viewer} has the digest '${last_digest_${viewer}}', not '${digest}' as mythosline test prints\n")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "serve on ${case}: see above")
endif()
message("${line_number} lines served; both players' last turn_end has state ${digest}")
file(REMOVE_RECURSE "${WORK}")
