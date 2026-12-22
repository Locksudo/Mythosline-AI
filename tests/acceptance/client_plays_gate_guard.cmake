# client_plays_gate_guard: stage three's first "done when". The client, which links nothing of the
# engine, starts `mythosline serve --scripted` on the stage-one scene's test case,
# scenes/tests/gate_guard.toml, sends its one player line, written by acceptance_player_lines, and
# passes if
#   - it exits 0 with nothing on standard error;
#   - its standard output is exactly expected_client_gate_guard.txt, whose last line is
#     `State digest: <d>`, with <d> the digest `mythosline test` prints for gate_guard.toml;
#   - in its --log file, the narration, reply 4, came in at least two `text` messages, whose texts
#     joined in order are the narration of the one `turn_end`; and that turn_end's digest is <d>.
# No network: the replies are the test case's, and ANTHROPIC_API_KEY is removed.
#   -DENGINE=<path>    the engine executable
#   -DSAMPLE=<dir>     examples/v5_sample
#   -DCLIENT=<path>    mythosline-client
#   -DLINES=<path>     acceptance_player_lines
#   -DWORK=<dir>       a scratch directory, in the build tree; replaced on every run
#   -DEXPECTED=<file>  expected_client_gate_guard.txt
include(${CMAKE_CURRENT_LIST_DIR}/run_client.cmake)
if(NOT DEFINED EXPECTED)
    message(FATAL_ERROR "client_plays_gate_guard.cmake needs -DEXPECTED=...")
endif()

set(case scenes/tests/gate_guard.toml)
set(narration_reply 4)  # the narrator's reply, one past the thinker's three: two tool calls, then engine.narrate

engine_test_digests()
if(NOT DEFINED engine_test_digest_${case})
    message(FATAL_ERROR "mythosline test printed no PASS line for ${case}")
endif()
set(digest "${engine_test_digest_${case}}")

# 1. The test case's player line.
player_lines(code err "${SAMPLE}/${case}" "${WORK}/lines.txt")
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "acceptance_player_lines on ${case} exited with ${code}, expected 0:\n${err}")
endif()

# 2. The client, with --log.
set(log "${WORK}/client.log")
client_run(run "${SAMPLE}/${case}" "${WORK}/lines.txt" LOG "${log}")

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

# 4. The --log file: the lines received, each after "< ", read one at a time with string(JSON), as
# a line can hold a ';', which would split a CMake list.
if(EXISTS "${log}")
    read_caught("${log}" logged log_cr)
    if(log_cr)
        string(APPEND failed "the --log file has a carriage return\n")
    endif()
else()
    set(logged "")
    string(APPEND failed "there is no --log file\n")
endif()
set(pieces 0)
set(joined "")
set(turn_ends 0)
set(narration "")
set(end_digest "")
while(NOT logged STREQUAL "")
    string(FIND "${logged}" "\n" line_end)
    if(line_end EQUAL -1)
        string(APPEND failed "the --log file does not end in a line feed\n")
        break()
    endif()
    string(SUBSTRING "${logged}" 0 ${line_end} line)
    math(EXPR rest "${line_end} + 1")
    string(SUBSTRING "${logged}" ${rest} -1 logged)
    if(NOT line MATCHES "^< ")
        continue()  # a line sent, "> " and the turn
    endif()
    string(SUBSTRING "${line}" 2 -1 received)
    string(JSON type ERROR_VARIABLE json_error GET "${received}" type)
    if(json_error)
        string(APPEND failed "a line received is not a message with a type: ${line}\n")
        continue()
    endif()
    if(type STREQUAL "text")
        string(JSON reply ERROR_VARIABLE json_error GET "${received}" reply)
        if(NOT json_error AND reply STREQUAL "${narration_reply}")
            string(JSON piece GET "${received}" text)
            string(APPEND joined "${piece}")
            math(EXPR pieces "${pieces} + 1")
        endif()
    elseif(type STREQUAL "turn_end")
        math(EXPR turn_ends "${turn_ends} + 1")
        string(JSON narration GET "${received}" narration)
        string(JSON end_digest GET "${received}" digest)
    endif()
endwhile()
if(NOT turn_ends EQUAL 1)
    string(APPEND failed "the --log file holds ${turn_ends} turn_end messages, expected 1\n")
endif()
if(pieces LESS 2)
    string(APPEND failed "reply ${narration_reply} came in ${pieces} text messages, expected at least 2\n")
endif()
if(NOT joined STREQUAL narration)
    string(APPEND failed "reply ${narration_reply}'s text messages joined are\n  ${joined}\nbut the turn_end's narration is\n  ${narration}\n")
endif()
if(NOT end_digest STREQUAL digest)
    string(APPEND failed "the turn_end's digest is '${end_digest}', not '${digest}' as mythosline test prints\n")
endif()

if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the output's lines
    message(FATAL_ERROR "the client on ${case}: see above")
endif()
message("reply ${narration_reply} came in ${pieces} text messages; state ${digest}")
file(REMOVE_RECURSE "${WORK}")
