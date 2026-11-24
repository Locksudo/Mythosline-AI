engine_add_test(save_format save format_tests.cpp LIBS engine_save)
engine_add_test(save_writer save writer_tests.cpp LIBS engine_save)

# Each test executable makes its temporary directories under its own folder of the build tree.
foreach(test save_format save_writer)
    target_compile_definitions(${test} PRIVATE
        SAVE_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/tmp/${test}")
endforeach()
