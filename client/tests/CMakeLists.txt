# The client's tests (BRIEF-S3-02), label client. Most client_<name> tests run mythosline-client once
# through run_client.cmake from this directory, mostly against the stand-in engine playing
# scripts/<script>, with its standard input from input/<file>, and compare what it prints with
# expected/<file>; the same expected files serve both platforms. Three do not: client_independent
# checks that the client stands alone, client_protocol plays sessions over a stand-in channel with
# no process, and client_terminal (POSIX only) runs the client on a pseudo-terminal. No test uses
# the network. Through run_client.cmake, what the client prints and its --log file are read only
# once it has exited; client_terminal waits for each prompt to show, so it sees the prompt flushed,
# but no test sees narration flushed piece by piece: a live session through the client shows that
# (LIVE_CHECK.md part 3, BRIEF-S3-06).
add_executable(client_fake_engine fake_engine.cpp)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(client_fake_engine PRIVATE -Wall -Wextra)
endif()

set(client_tmp ${CMAKE_CURRENT_BINARY_DIR}/tmp)

# client_test(<name> <exit code> [ARGS <argument>...] [STDIN <file>] [STDOUT <file>] [STDERR <file>]
#             [STDERR_MATCHES <regex>] [LOG <file>])
# In ARGS, <fake> is the stand-in engine and <log> the path of the --log file, compared with
# expected/<LOG>. An argument may end in a backslash only if it is the last. STDOUT may be an
# absolute path, for an expected file that is configured.
function(client_test name exit_code)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "STDIN;STDOUT;STDERR;STDERR_MATCHES;LOG" "ARGS")
    string(REPLACE ";" "|" args "${arg_ARGS}")
    set(options -DCLIENT=$<TARGET_FILE:mythosline-client> -DFAKE=$<TARGET_FILE:client_fake_engine>
                -DEXIT=${exit_code} -DSCRATCH=${client_tmp}/${name})
    if(arg_STDIN)
        list(APPEND options -DSTDIN=${CMAKE_CURRENT_SOURCE_DIR}/input/${arg_STDIN})
    endif()
    if(arg_STDOUT AND IS_ABSOLUTE "${arg_STDOUT}")
        list(APPEND options -DSTDOUT=${arg_STDOUT})
    elseif(arg_STDOUT)
        list(APPEND options -DSTDOUT=${CMAKE_CURRENT_SOURCE_DIR}/expected/${arg_STDOUT})
    endif()
    if(arg_STDERR)
        list(APPEND options -DSTDERR=${CMAKE_CURRENT_SOURCE_DIR}/expected/${arg_STDERR})
    endif()
    if(arg_STDERR_MATCHES)
        list(APPEND options "-DSTDERR_MATCHES=${arg_STDERR_MATCHES}")
    endif()
    if(arg_LOG)
        list(APPEND options -DLOG=${CMAKE_CURRENT_SOURCE_DIR}/expected/${arg_LOG})
    endif()
    # The arguments are one quoted argument of their own, so one ending in a backslash is not put
    # before a ';' in a list.
    add_test(NAME client_${name}
             COMMAND ${CMAKE_COMMAND} ${options} "-DARGS=${args}" -P ${CMAKE_CURRENT_SOURCE_DIR}/run_client.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    # A client or stand-in that waits for a line that never comes fails here, not after CTest's
    # default of 25 minutes.
    set_tests_properties(client_${name} PROPERTIES LABELS client TIMEOUT 60)
endfunction()

# 1. A scene played, with its --log file. A line counts as received when the client reads it, so
#    the state sent straight after ready is logged after the turn: the client reads it only once
#    the player's line is sent.
client_test(scene 0 ARGS --log <log> <fake> scripts/scene.txt STDIN scene.txt STDOUT scene.txt LOG scene.log)
# 2. A reply withdrawn by a discard, then replies a blank line apart, and none after a discard.
client_test(replies 0 ARGS <fake> scripts/replies.txt STDIN replies.txt STDOUT replies.txt)
# 3. A turn's narration printed when no piece of it was shown.
client_test(narration 0 ARGS <fake> scripts/narration.txt STDIN narration.txt STDOUT narration.txt)
# 4. Summaries of one and of two turns, and a summary that failed.
client_test(summary 0 ARGS <fake> scripts/summary.txt STDIN summary.txt STDOUT summary.txt)
# 5. A line the engine refuses, with no turn_end; the next turn plays.
client_test(refused_line 0 ARGS <fake> scripts/refused_line.txt STDIN refused_line.txt STDOUT refused_line.txt)
# 6. The session cannot start: no prompt, and its input is never read.
client_test(cannot_start 1 ARGS <fake> scripts/cannot_start.txt STDIN cannot_start.txt STDOUT cannot_start.txt)
# 7. The session fails part-way, after a turn that ended.
client_test(fails_part_way 1 ARGS <fake> scripts/fails_part_way.txt STDIN fails_part_way.txt
            STDOUT fails_part_way.txt)
# 8. The engine stops part-way through a turn.
client_test(stops_part_way 1 ARGS <fake> scripts/stops_part_way.txt STDIN stops_part_way.txt
            STDOUT stops_part_way.txt)
# 9. The engine stops before it writes anything.
client_test(stops_at_once 1 ARGS <fake> scripts/stops_at_once.txt STDOUT stops_at_once.txt)
# 10. The player's lines: blank ones skipped, the rest sent exactly as typed, bytes that are not
#     UTF-8 as U+FFFD, and nothing after /quit.
client_test(player_lines 0 ARGS <fake> scripts/player_lines.txt STDIN player_lines.txt STDOUT player_lines.txt)
# 11. What the client ignores, with its --log file, which shows each \r\n line read as a \n one.
client_test(ignored 0 ARGS --log <log> <fake> scripts/ignored.txt STDIN ignored.txt STDOUT ignored.txt
            LOG ignored.log)
# 12. A continued session, and a line the engine sends after its input is closed.
client_test(continued 0 ARGS <fake> scripts/continued.txt STDOUT continued.txt)
# 13. Serve arguments passed through exactly, the Windows command line's quoting included.
client_test(arguments 0
            ARGS <fake> scripts/arguments.txt --scripted "two words" "say \"hi\"" "a\\\"b" "tab\there" "C:\\some dir\\"
            STDOUT arguments.txt)
# 14. Usage: --help, and each usage error.
client_test(help 0 ARGS --help STDOUT help.txt)
client_test(usage_no_arguments 2 STDERR usage_no_arguments.txt)
client_test(usage_no_experience 2 ARGS --log <log> <fake> STDERR usage_no_experience.txt)
client_test(usage_unknown_option 2 ARGS --frob <fake> scripts/scene.txt STDERR usage_unknown_option.txt)
client_test(usage_log_no_value 2 ARGS --log STDERR usage_log_no_value.txt)
client_test(usage_log_twice 2 ARGS --log <log> --log <log> <fake> scripts/scene.txt STDERR usage_log_twice.txt)
# 15. An engine that cannot be started, and a --log file that cannot be written: one line on
#     standard error each, whose reason is the operating system's and so differs between platforms.
client_test(no_engine 1 ARGS no-such-dir/no-such-engine scripts/scene.txt
            STDERR_MATCHES "^mythosline-client: cannot start 'no-such-dir/no-such-engine': .+$")
client_test(log_cannot_open 1 ARGS --log no-such-dir/log.txt <fake> scripts/scene.txt
            STDERR_MATCHES "^mythosline-client: cannot write 'no-such-dir/log.txt': .+$")
# 16. The client stands alone.
add_test(NAME client_independent COMMAND ${CMAKE_COMMAND} -P ${CMAKE_CURRENT_SOURCE_DIR}/independent.cmake)
set_tests_properties(client_independent PROPERTIES LABELS client)

# Fields missing or of the wrong type, read as empty.
client_test(fields 1 ARGS <fake> scripts/fields.txt STDIN fields.txt STDOUT fields.txt)
# The engine's standard error passed straight through: the stand-in's own failed check.
client_test(passed_stderr 1 ARGS <fake> scripts/passed_stderr.txt STDIN passed_stderr.txt STDOUT passed_stderr.txt
            STDERR passed_stderr.err)
# An engine that exits with 0 after ready, so the turn sent finds it gone, whether the write fails
# or the output ends first.
client_test(gone_after_ready 0 ARGS <fake> scripts/gone_after_ready.txt STDIN gone_after_ready.txt STDOUT gone_after_ready.txt)
# A write to the engine that fails every run, as the stand-in has closed its standard input: on
# Linux the client lives on through it, SIGPIPE ignored, and on both it reads no more.
client_test(write_fails 0 ARGS <fake> scripts/write_fails.txt STDIN write_fails.txt STDOUT write_fails.txt)
# An engine that exits with 0 without sending ready: the client exits with 1.
client_test(no_ready 1 ARGS <fake> scripts/no_ready.txt STDOUT no_ready.txt)
# A line of any length: one of more than 100000 bytes, ending in \r\n. The text is put into the
# script and the expected output when they are configured, as files that long are not kept here.
string(REPEAT "Rain falls on the gate. " 5000 client_long_text)
string(APPEND client_long_text "The rain stops.")
set(client_long ${CMAKE_CURRENT_BINARY_DIR}/long_line)
configure_file(scripts/long_line.txt ${client_long}/script.txt @ONLY)
configure_file(expected/long_line.txt ${client_long}/expected.txt @ONLY)
client_test(long_line 0 ARGS <fake> ${client_long}/script.txt STDIN long_line.txt STDOUT ${client_long}/expected.txt)

# One empty line between two replies when an action or a notice line came between them, and the
# brief's two line ends when nothing did, after a reply ending in a line feed too (Kale, 2026-11-25).
client_test(between_replies 0 ARGS <fake> scripts/between_replies.txt STDIN between_replies.txt
            STDOUT between_replies.txt)
# At a terminal the player's echoed Enter has ended the prompt's line (Kale, 2026-11-25), which no
# test through a pipe can show: protocol_test.cpp plays sessions over a stand-in channel that says
# whether each line was echoed. client/CMakeLists.txt builds it.
add_test(NAME client_protocol COMMAND client_protocol_test)
set_tests_properties(client_protocol PROPERTIES LABELS client TIMEOUT 60)
# The same at a real POSIX terminal: terminal_test.cpp runs mythosline-client with its standard input on
# a pseudo-terminal, its standard output on it or in a file, so the check of both streams and of
# the line's end is the client's own. A Windows console cannot be driven so; it is checked by hand.
if(NOT WIN32)
    add_executable(client_terminal_test terminal_test.cpp)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(client_terminal_test PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME client_terminal
             COMMAND client_terminal_test $<TARGET_FILE:mythosline-client> $<TARGET_FILE:client_fake_engine>
                     ${CMAKE_CURRENT_BINARY_DIR}/terminal_output.txt
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(client_terminal PROPERTIES LABELS client TIMEOUT 60)
endif()

# A group session at one terminal (BRIEF-S4-03): the first ready lists two or more player
# characters, each typed line begins with the name of the character who speaks it and a colon,
# and each message, sent once to each player who may see it, is shown once. Every copy is in the
# order of the player characters, as protocol 2 sends it. client_protocol also plays two group
# sessions over its stand-in channel, with echoed lines.
# 1. A solo session at protocol 2: scripts/scene.txt as protocol 2 sends it, printed exactly as
#    test 1 prints it, and its turn sent naming no player.
client_test(solo_protocol_2 0 ARGS <fake> scripts/solo_protocol_2.txt STDIN scene.txt STDOUT scene.txt)
# 2. A group scene, with its --log file, which holds every copy.
client_test(group_scene 0 ARGS --log <log> <fake> scripts/group_scene.txt STDIN group_scene.txt
            STDOUT group_scene.txt LOG group_scene.log)
# 3. The lines typed in a group session: those refused, and how those sent are read.
client_test(group_lines 0 ARGS <fake> scripts/group_lines.txt STDIN group_lines.txt STDOUT group_lines.txt)
# 4. Two player characters whose names clash, each named by its whole ID.
client_test(group_names 0 ARGS <fake> scripts/group_names.txt STDIN group_names.txt STDOUT group_names.txt)
# 5. Three player characters: the marks, the hint, and the runs of copies that make two actions.
client_test(group_three 0 ARGS <fake> scripts/group_three.txt STDIN group_three.txt STDOUT group_three.txt)
# 6. The engine stops between the first player's copy of turn_end and the last one's.
client_test(group_ends_part_way 1 ARGS <fake> scripts/group_ends_part_way.txt STDIN group_ends_part_way.txt
            STDOUT group_ends_part_way.txt)
# 7. A continued group session.
client_test(group_continued 0 ARGS <fake> scripts/group_continued.txt STDOUT group_continued.txt)

# Protocol 3 (BRIEF-S6-15): a session's opening and closing, corrections, a rewritten turn, status
# lines and narration flags. Each test plays several sessions, each its own case, through
# run_client_cases.cmake: case <name> plays scripts/<name>.txt against the stand-in engine, with
# its standard input from input/<name>.txt if there is one, and must print expected/<name>.txt and
# exit with 0. The stand-in's `>` lines check every line the client sends, so a case also fails if
# the client sends a message it should not, or a line in place of nothing. Before each prompt the
# client reads what is due and no more: the opening that ready announces, all of a turn begun, and
# the flags its turn_end counts (BRIEF-S7-13). Lines after those, as each state is, it reads once the
# next line is sent.
# client_cases(<name> <case>...)
function(client_cases name)
    string(REPLACE ";" "|" cases "${ARGN}")
    add_test(NAME client_${name}
             COMMAND ${CMAKE_COMMAND} -DCLIENT=$<TARGET_FILE:mythosline-client> -DFAKE=$<TARGET_FILE:client_fake_engine>
                     -DSCRATCH=${client_tmp}/${name} -DCASES=${cases}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/run_client_cases.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(client_${name} PROPERTIES LABELS client TIMEOUT 120)
endfunction()
# 1. An opening shown before the first prompt, solo and in a group, its status lines after it;
#    /close sending close, shown with its closing turn, after which the client sends nothing more
#    and exits 0 as the engine does; a closing with "turn":null, which ends the session at once;
#    and an opening that ready does not announce, as an older engine sends it, which comes after the
#    first line is sent and whose turn_end is not taken as the end of that line's turn.
client_cases(opening_closing opening_solo opening_group closing_none opening_late)
# 2. /correct, solo and in a group, with a turn's number and without, sending the right correct
#    message; each mistake, which sends nothing; a correction recorded, a rewritten turn and a
#    rewrite that fails, with and without narration of its own to withdraw; and a correct the
#    engine refuses.
client_cases(corrections correct_solo correct_group)
# 3. Status lines after ready and after each turn, solo and in a group, where a player with none
#    has no line; and a flag of each kind after the turn's narration, before the blank line that
#    ends the turn.
client_cases(status_flags status_solo status_group)

# A turn the model never answered, put back and played again, and the end of the waits on the clock
# (BRIEF-S7-13).
# 1. A player's turn put back after some narration, and /retry, which plays it; then one put back
#    twice, a correction of the turn before it, and another line in its place, after which /retry is
#    refused.
client_cases(put_back put_back)
# 2. The same in a group session, with a line of the other player's that waits in ready, and /retry
#    typed with no name.
client_cases(put_back_group put_back_group)
# 3. The opening put back, solo and in a group: nothing typed but /retry is sent until it is played.
client_cases(put_back_opening put_back_opening put_back_opening_group)
# 4. /close, put back: the client still prompts, and /retry closes.
client_cases(put_back_closing put_back_closing)
# 5. Each form of ready's waiting: a player's turn, solo and in a group; a closing; and none.
client_cases(waiting waiting_turn waiting_group waiting_closing waiting_none)
# 6. A turn's flags read, however late, before the prompt, as many as its turn_end counts; and those
#    an older engine does not count shown with the next line's answer.
client_cases(flags_counted flags_counted flags_uncounted)
