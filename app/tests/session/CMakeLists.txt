# The tests of the session without a window (BRIEF-AP1-02).

# app_fake_engine: the stand-in for mythosline that a test gives a script to (fake_engine.cpp says
# how). A test finds it by APP_FAKE_ENGINE, set as below.
add_executable(app_fake_engine fake_engine.cpp)

# app_table: what a session looks like, from messages alone.
app_add_test(app_table SOURCES table_test.cpp LINK app_core)

# app_session: a run of the stand-in, from its start to every way it can end.
app_add_test(app_session SOURCES session_test.cpp watch.hpp LINK app_core)
add_dependencies(app_session app_fake_engine)
set_property(TEST app_session APPEND PROPERTY
             ENVIRONMENT "APP_FAKE_ENGINE=$<TARGET_FILE:app_fake_engine>")

# app_session_engine: whole scenes on the engine itself, each ending on the digest that
# `mythosline test` prints for it.
app_add_test(app_session_engine SOURCES session_engine_test.cpp watch.hpp LINK app_core)
