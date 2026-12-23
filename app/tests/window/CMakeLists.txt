# The tests of the window, the start panel, the settings and the checks before a start
# (BRIEF-AP1-03).

# app_fake_program: a stand-in for `mythosline --version` and `mythosline describe`, and for other
# programs that behave or misbehave. The comment at the top of its source says how it is told what
# to do.
add_executable(app_fake_program fake_program.cpp)

# app_programs: running a program and reading its answer, and finding the engine.
app_add_test(app_programs SOURCES programs_test.cpp LINK app_core)
# app_start: the checks before a session, with the stand-in and with mythosline itself.
app_add_test(app_start SOURCES start_test.cpp LINK app_core)
# app_settings: the settings file. app_launch: the command line.
app_add_test(app_settings SOURCES settings_test.cpp LINK app_core)
app_add_test(app_launch SOURCES launch_test.cpp LINK app_core)
# app_window: the window itself, on the offscreen display.
app_add_test(app_window SOURCES window_test.cpp LINK app_screens)

set_property(TEST app_programs app_start app_window APPEND PROPERTY
             ENVIRONMENT "APP_FAKE_PROGRAM=$<TARGET_FILE:app_fake_program>")
