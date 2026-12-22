# client_plays_coterie: stage four's sixth "done when". The client, which links nothing of the
# engine, starts `mythosline serve --scripted` on the two-player test case, scenes/tests/coterie.toml,
# and plays it at one terminal: its standard input is the test case's lines as a person types them,
# each beginning with the whole ID of the character who speaks it and a colon, written by
# acceptance_player_lines, two by each player in turn. It passes if
#   - it exits 0 with nothing on standard error;
#   - its standard output is exactly expected_client_coterie.txt, checked by hand against the
#     client's rules for a group session (BRIEF-S4-03): each message shown once, an action sent to
#     one player only marked with that player's name, and each whisper as [Whisper for <name>: ...];
#     its last line is `State digest: <d>`, with <d> the digest `mythosline test` prints for
#     coterie.toml;
#   - in its --log file, eight turn_end messages were received, two copies for each of the four
#     turns; each of the two whispers was received once, by the player it names; and four turn
#     messages were sent, each naming its player, character.wren, character.ash, character.wren
#     and character.ash as the test case's `by` does: exactly the test case's turns as
#     acceptance_player_lines writes them with --turns, in order.
# No network: the replies are the test case's, and ANTHROPIC_API_KEY is removed.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample
#   -DCOTERIE=<dir>    examples/v5_coterie
#   -DCLIENT=<path>    mythosline-client
#   -DLINES=<path>     acceptance_player_lines
#   -DWORK=<dir>       a scratch directory, in the build tree; replaced on every run
#   -DEXPECTED=<file>  expected_client_coterie.txt
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)
foreach(required COTERIE EXPECTED)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

set(case scenes/tests/coterie.toml)
set(expected_turn_ends 8)  # two players, four turns
# The players of the four turns, by the test case's `by`.
set(expected_players character.wren character.ash character.wren character.ash)
string(REPLACE ";" ", " expected_players_shown "${expected_players}")
set(wren_whisper "A man in a long coat across the street has been watching you since you arrived.")
set(ash_whisper "Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him.")

engine_test_digests(EXPERIENCE "${COTERIE}")
if(NOT DEFINED engine_test_digest_${case})
    message(FATAL_ERROR "mythosline test printed no PASS line for ${case}")
endif()
set(digest "${engine_test_digest_${case}}")

# 1. The lines a person types, and the turn messages the client should send for them.
player_lines(code err "${COTERIE}/${case}" "${WORK}/lines.txt" EXPERIENCE "${COTERIE}")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines on ${case} exited with ${code}, expected 0:\n${err}")
endif()
player_lines(code err "${COTERIE}/${case}" "${WORK}/turns.jsonl" EXPERIENCE "${COTERIE}" TURNS)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines --turns on ${case} exited with ${code}, expected 0:\n${err}")
endif()
file(READ "${WORK}/turns.jsonl" turns)

# 2. The client, with --log.
set(log "${WORK}/client.log")
client_run(run "${COTERIE}/${case}" "${WORK}/lines.txt" LOG "${log}" EXPERIENCE "${COTERIE}")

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
last_line(last "${run_out}")
if(NOT last STREQUAL "State digest: ${digest}")
    string(APPEND failed "the last line is '${last}', not 'State digest: ${digest}' as mythosline test prints\n")
endif()

# 4. The --log file: each line sent after "> ", each received after "< ", read one at a time with
# string(JSON), as a line can hold a ';', which would split a CMake list.
if(EXISTS "${log}")
    read_caught("${log}" logged log_cr)
    if(log_cr)
        string(APPEND failed "the --log file has a carriage return\n")
    endif()
else()
    set(logged "")
    string(APPEND failed "there is no --log file\n")
endif()
set(sent "")
set(sent_players "")
set(turn_ends 0)
set(whispers 0)
set(wren_whispers 0)
set(ash_whispers 0)
while(NOT logged STREQUAL "")
    string(FIND "${logged}" "\n" line_end)
    if(line_end EQUAL -1)
        string(APPEND failed "the --log file does not end in a line feed\n")
        break()
    endif()
    string(SUBSTRING "${logged}" 0 ${line_end} line)
    math(EXPR rest "${line_end} + 1")
    string(SUBSTRING "${logged}" ${rest} -1 logged)
    string(SUBSTRING "${line}" 2 -1 message)
    if(line MATCHES "^> ")
        string(APPEND sent "${message}\n")
        string(JSON player ERROR_VARIABLE json_error GET "${message}" player)
        if(json_error)
            set(player "(none)")
        endif()
        list(APPEND sent_players "${player}")
        continue()
    endif()
    if(NOT line MATCHES "^< ")
        string(APPEND failed "a line of the --log file is neither sent nor received: ${line}\n")
        continue()
    endif()
    string(JSON type ERROR_VARIABLE json_error GET "${message}" type)
    if(json_error)
        string(APPEND failed "a line received is not a message with a type: ${line}\n")
        continue()
    endif()
    if(type STREQUAL "turn_end")
        math(EXPR turn_ends "${turn_ends} + 1")
    elseif(type STREQUAL "whisper")
        math(EXPR whispers "${whispers} + 1")
        string(JSON viewer GET "${message}" viewer)
        string(JSON text GET "${message}" text)
        if(viewer STREQUAL "character.wren" AND text STREQUAL wren_whisper)
            math(EXPR wren_whispers "${wren_whispers} + 1")
        elseif(viewer STREQUAL "character.ash" AND text STREQUAL ash_whisper)
            math(EXPR ash_whispers "${ash_whispers} + 1")
        else()
            string(APPEND failed "a whisper received is not one of the test case's, to its player: ${line}\n")
        endif()
    endif()
endwhile()
if(NOT turn_ends EQUAL expected_turn_ends)
    string(APPEND failed "the --log file holds ${turn_ends} turn_end messages received, expected ${expected_turn_ends}\n")
endif()
if(NOT wren_whispers EQUAL 1 OR NOT ash_whispers EQUAL 1 OR NOT whispers EQUAL 2)
    string(APPEND failed "the --log file holds ${whispers} whispers received, ${wren_whispers} of Wren's and ${ash_whispers} of Ash's; expected each of the two once\n")
endif()
string(REGEX MATCHALL "\n" turn_count "${turns}")
list(LENGTH turn_count turn_count)
if(NOT turn_count EQUAL 4)
    string(APPEND failed "acceptance_player_lines --turns wrote ${turn_count} turns, expected 4\n")
endif()
if(NOT sent STREQUAL turns)
    string(APPEND failed "the lines sent are not the test case's turns, each naming its player\n--- expected ---\n${turns}--- sent ---\n${sent}--- end ---\n")
endif()
if(NOT sent_players STREQUAL expected_players)
    string(REPLACE ";" ", " shown "${sent_players}")
    string(APPEND failed "the turns sent name the players ${shown}, expected ${expected_players_shown}\n")
endif()

if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "the client on ${case}: see above")
endif()
message("${turn_ends} turn_end messages and ${whispers} whispers received, ${turn_count} turns sent; state ${digest}")
file(REMOVE_RECURSE "${WORK}")
