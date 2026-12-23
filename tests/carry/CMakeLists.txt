# Carrying a save over (BRIEF-S7-11). Each test runs from this directory, on experiences/road_then and
# road_now, a small d20 experience before and after its author changed it, and on the saves of save
# format 3 in saves/, which the engine of stage six made and which are never made again: a change to a
# file of road_then would leave saves/road_stage_six made with another experience. The other of those two
# saves is of examples/v5_starter, and is carried over to it as it now is.
engine_add_test(carry_values carry values_tests.cpp LIBS engine_carry engine_session engine_loader)
engine_add_test(carry_missing carry missing_tests.cpp LIBS engine_cli engine_carry engine_session engine_loader)
engine_add_test(carry_story carry story_tests.cpp LIBS engine_carry engine_session engine_loader)
engine_add_test(carry_format_three carry format_three_tests.cpp LIBS engine_carry engine_session engine_loader)
engine_add_test(carry_starter_new_sheet carry new_sheet_tests.cpp LIBS engine_carry engine_session engine_loader)
engine_add_test(carry_command carry command_tests.cpp LIBS engine_cli)

# The chronicle is played with the session tests' helpers (tests/session).
foreach(test carry_values carry_missing carry_story carry_format_three carry_starter_new_sheet)
    target_include_directories(${test} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../session)
    target_compile_definitions(${test} PRIVATE
        SESSION_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()

# The two that run the command do it in-process. carry_command starts itself again as the program that
# has a save open, with the save tests' helpers (tests/save).
foreach(test carry_missing carry_command)
    target_include_directories(${test} PRIVATE ${PROJECT_SOURCE_DIR}/src/cli)
endforeach()
target_include_directories(carry_command PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../save)
target_compile_definitions(carry_command PRIVATE
    SAVE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/carry_command")
