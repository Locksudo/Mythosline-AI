engine_add_test(save_format save format_tests.cpp LIBS engine_save)
engine_add_test(save_writer save writer_tests.cpp LIBS engine_save)
# Stage six (BRIEF-S6-02): format 3, and the create operation's line in the log.
engine_add_test(save_format_three save format_three_tests.cpp LIBS engine_save)
engine_add_test(save_create_record save create_record_tests.cpp LIBS engine_save engine_store)
# BRIEF-S6-04: a player line's turn number.
engine_add_test(save_turn_field save turn_field_tests.cpp LIBS engine_save)

# Each test executable makes its temporary directories under its own folder of the build tree.
foreach(test save_format save_writer save_format_three save_create_record save_turn_field)
    target_compile_definitions(${test} PRIVATE
        SAVE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()
