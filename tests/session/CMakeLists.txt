# Session tests (BRIEF-S1-08). Each runs from this directory, so fixtures are at fixtures/<name>.
engine_add_test(session_turns session turn_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_saves session save_tests.cpp LIBS engine_session engine_loader)

# Context and cost (BRIEF-S2-05): the layout, the estimate, folding, the ceiling, and resuming them.
engine_add_test(session_context session context_tests.cpp LIBS engine_session engine_loader)

# The listener and notice kinds (BRIEF-S3-04): what a front-end is told as a turn is played.
engine_add_test(session_listener session listener_tests.cpp LIBS engine_session engine_loader)

# Group play (BRIEF-S4-04): named turns, the marks on secret values, whispers, and resuming them.
engine_add_test(session_group session group_tests.cpp LIBS engine_session engine_loader)

# Reaches the private helpers in src/session/session_detail.hpp.
engine_add_test(session_utf8 session utf8_tests.cpp LIBS engine_session)
target_include_directories(session_utf8 PRIVATE ${PROJECT_SOURCE_DIR}/src/session)
engine_add_test(session_load_scripts_partial session load_scripts_tests.cpp LIBS engine_session engine_loader)

# Each test executable makes its temporary directories under its own folder of the build tree.
foreach(test session_turns session_saves session_context session_listener session_group)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six (BRIEF-S6-04): the Storyteller's engine.create, made entities told to the listener, the
# current scene kept in the store, and turn numbers, over tests/session/fixtures/made (a copy of
# tests/game/fixtures/made).
engine_add_test(session_create_tool session create_tool_tests.cpp LIBS engine_session engine_loader nlohmann_json)
target_include_directories(session_create_tool PRIVATE ${PROJECT_SOURCE_DIR}/src/session)
engine_add_test(session_create_refused session create_refused_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_create_by_script session create_by_script_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_create_resume session create_resume_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_scene_value session scene_value_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_turn_numbers session turn_numbers_tests.cpp LIBS engine_session engine_loader)
foreach(test session_create_tool session_create_refused session_create_by_script session_create_resume
             session_scene_value session_turn_numbers)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six's second phase (BRIEF-S6-06): cards, who is present, the index, engine.look, the new
# layout, and a long session over many entities, over tests/session/fixtures/made.
engine_add_test(session_cards session cards_tests.cpp LIBS engine_session engine_loader nlohmann_json)
engine_add_test(session_present session present_tests.cpp LIBS engine_session engine_loader nlohmann_json)
engine_add_test(session_index session index_tests.cpp LIBS engine_session engine_loader nlohmann_json)
engine_add_test(session_look session look_tests.cpp LIBS engine_session engine_loader nlohmann_json)
engine_add_test(session_layout session layout_tests.cpp LIBS engine_session engine_loader nlohmann_json)
engine_add_test(session_long_play session long_play_tests.cpp LIBS engine_session engine_loader nlohmann_json)
foreach(test session_cards session_present session_index session_look session_layout session_long_play)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six's third phase (BRIEF-S6-10): the thinker and the narrator, engine.narrate's checks, and a
# backend for each role.
engine_add_test(session_thinker_narrator session thinker_narrator_tests.cpp LIBS engine_session engine_loader
                nlohmann_json)
engine_add_test(session_narrate_checks session narrate_checks_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_roles session roles_tests.cpp LIBS engine_session engine_loader)
foreach(test session_thinker_narrator session_narrate_checks session_roles)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six's third phase (BRIEF-S6-12): the narration check, its flags saved and told to the
# Storyteller in the next turn, over tests/session/fixtures/made; and the status lines each player
# may see, over tests/game/fixtures/sessions (BRIEF-S6-08), read where it is.
engine_add_test(session_narration_check session narration_check_tests.cpp LIBS engine_session engine_loader)
target_include_directories(session_narration_check PRIVATE ${PROJECT_SOURCE_DIR}/src/session)
engine_add_test(session_status session status_tests.cpp LIBS engine_session engine_loader)
foreach(test session_narration_check session_status)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six's fourth phase (BRIEF-S6-13): sessions, over tests/game/fixtures/sessions (BRIEF-S6-08),
# read where it is: a session opened and closed, its record made, and the next session's opening; a
# summary and window kept by a closing that made no record, a run continued with no opening, the
# ceiling at an opening, and an opening action that fails; and the coterie, which has no [session].
engine_add_test(session_open_close session open_close_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_open_kept session open_kept_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_without_sessions session without_sessions_tests.cpp LIBS engine_session engine_loader)
foreach(test session_open_close session_open_kept session_without_sessions)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage six's fourth phase (BRIEF-S6-14): corrections recorded and told, the latest turn rewritten and
# continued from its save, and a rewrite that cannot finish; over the coterie, tests/game/fixtures/sessions
# (read where it is) and tests/session/fixtures/made.
engine_add_test(session_corrections session corrections_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_rewrite session rewrite_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_rewrite_failed session rewrite_failed_tests.cpp LIBS engine_session engine_loader)
foreach(test session_corrections session_rewrite session_rewrite_failed)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage seven (BRIEF-S7-06): references to actions, made, saved and continued, over
# tests/session/fixtures/rulings.
engine_add_test(session_action_references session action_references_tests.cpp LIBS engine_session engine_loader
                nlohmann_json)
target_compile_definitions(session_action_references PRIVATE
    SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/session_action_references")

# Stage seven (BRIEF-S7-07): which actions' results the brief holds, by who may see them, over
# tests/session/fixtures/made and tests/game/fixtures/sessions (read where it is); and the narration
# check, which reads past marks around words and counts earlier narration as seen.
engine_add_test(session_brief_audience session brief_audience_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_narration_marks session narration_marks_tests.cpp LIBS engine_session engine_loader)
target_include_directories(session_narration_marks PRIVATE ${PROJECT_SOURCE_DIR}/src/session)
foreach(test session_brief_audience session_narration_marks)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage seven (BRIEF-S7-08): the line each action leaves in the save, and each call's tokens by kind and
# by model; the ceiling, which counts one session; and why a save was not continued, and what trying left
# behind. Over tests/session/fixtures/gate and made, and tests/game/fixtures/sessions (read where it is).
engine_add_test(session_action_lines session action_lines_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_usage_kinds session usage_kinds_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_ceiling_one_session session ceiling_one_session_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_resume_reasons session resume_reasons_tests.cpp LIBS engine_session engine_loader)
foreach(test session_action_lines session_usage_kinds session_ceiling_one_session session_resume_reasons)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage seven (BRIEF-S7-09): a turn whose call to the model fails, put back; played again, or let go; and
# both continued from the save. Over tests/game/fixtures/sessions (read where it is).
engine_add_test(session_put_back session put_back_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_retry session retry_tests.cpp LIBS engine_session engine_loader)
engine_add_test(session_put_back_resume session put_back_resume_tests.cpp LIBS engine_session engine_loader)
foreach(test session_put_back session_retry session_put_back_resume)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# Stage seven (BRIEF-S7-12): a save read and not played, over tests/game/fixtures/sessions (read where it
# is) and tests/session/fixtures/gate. The story it reads is chronicle.hpp's, which tests/cli uses too.
engine_add_test(session_read_chronicle session read_chronicle_tests.cpp LIBS engine_session engine_loader)
target_compile_definitions(session_read_chronicle PRIVATE
    SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/session_read_chronicle")
