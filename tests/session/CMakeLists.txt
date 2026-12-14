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
