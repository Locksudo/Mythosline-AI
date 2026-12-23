# How the app's tests are added. app/CMakeLists.txt includes this file.
#
#   app_add_test(<name> SOURCES <file>... [LINK <library>...] [WINDOWED])
#
# makes the program <name> from its sources, which hold its main() (QTEST_MAIN and its like), links
# the libraries given and Qt6::Test, and registers it with CTest under the same name, with the label
# `app` and a limit of 60 seconds. <name> begins with app_. WINDOWED makes it, on Windows, a program
# of the graphical kind, which has no console of its own.
#
# The test runs with these variables in its environment:
#
#   QT_QPA_PLATFORM   offscreen: Qt's display that draws into memory
#   QT_FORCE_STDERR_LOGGING
#                     1: without it a test prints nothing on Windows when it is run with no console,
#                     as on GitHub, and a failure would not say what failed
#   APP_ENGINE        the path of the program mythosline
#   APP_EXAMPLES      the directory examples
#   APP_TEST_DATA     the directory app/tests/data
#   APP_TEST_WORK     a directory in the build directory, empty at the start of each run, and the
#                     only place the test may write in
#
# A test that needs more adds it, in the CMakeLists.txt that made the test:
#
#   set_property(TEST <name> APPEND PROPERTY ENVIRONMENT "APP_FAKE=$<TARGET_FILE:app_fake>")
#
# The program mythosline and the directory examples are the only things outside app/ that anything
# here may name, and only this file may name them (independent.cmake).
set(app_test_examples "${PROJECT_SOURCE_DIR}/examples")
set(app_test_data "${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
set(app_test_runner "${CMAKE_CURRENT_LIST_DIR}/run_test.cmake")

function(app_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "WINDOWED" "" "SOURCES;LINK")
    if(NOT name MATCHES "^app_" OR NOT arg_SOURCES OR arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR
                "Use app_add_test(app_<name> SOURCES <file>... [LINK <library>...] [WINDOWED])")
    endif()
    add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} PRIVATE ${arg_LINK} Qt6::Test)
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE ${arg_WINDOWED})

    set(work "${CMAKE_CURRENT_BINARY_DIR}/${name}_work")
    add_test(NAME ${name}
             COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${name}> -DWORK=${work}
                     -P ${app_test_runner})
    set(environment
        "QT_QPA_PLATFORM=offscreen"
        "QT_FORCE_STDERR_LOGGING=1"
        "APP_ENGINE=$<TARGET_FILE:mythosline>"
        "APP_EXAMPLES=${app_test_examples}"
        "APP_TEST_DATA=${app_test_data}"
        "APP_TEST_WORK=${work}"
    )
    set_tests_properties(${name} PROPERTIES LABELS app TIMEOUT 60 ENVIRONMENT "${environment}")
endfunction()
