# The tests that prove the app's first stage (BRIEF-AP1-05). Both use the finished window as its
# user would, with no key and no call to a model.

# app_held_engine: a stand-in for mythosline whose turn ends only once its input has ended. The
# comment at the top of its source says what it answers.
add_executable(app_held_engine held_engine.cpp)

# app_acceptance: whole scripted scenes on the engine itself, and what else the stage promised.
app_add_test(app_acceptance SOURCES acceptance_test.cpp user.hpp LINK app_screens)
add_dependencies(app_acceptance app_held_engine app_fake_program)
set_property(TEST app_acceptance APPEND PROPERTY
             ENVIRONMENT "APP_HELD_ENGINE=$<TARGET_FILE:app_held_engine>"
                         "APP_FAKE_PROGRAM=$<TARGET_FILE:app_fake_program>")

# app_memory: the most memory the app has held, printed. It has no limit yet (app/DECISIONS.md,
# A-021, item 10). `ctest -R app_memory -V` shows the figures.
app_add_test(app_memory SOURCES memory_test.cpp user.hpp LINK app_screens)
