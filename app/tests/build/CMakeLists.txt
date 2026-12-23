# The tests of the app's build (BRIEF-AP1-01): that the app stands alone, and that Qt works here.

# app_independent: what the files under app/ include and link. app_independent_catches: that the
# same script fails on small bad examples, made in the build directory.
set(qt_headers "")
foreach(directory IN LISTS Qt6Core_INCLUDE_DIRS)
    if(IS_DIRECTORY "${directory}/QtCore")
        set(qt_headers "${directory}")
    endif()
endforeach()
add_test(NAME app_independent
         COMMAND ${CMAKE_COMMAND} -DQT_HEADERS=${qt_headers} -P ${app_independent_script})
add_test(NAME app_independent_catches
         COMMAND ${CMAKE_COMMAND} -DQT_HEADERS=${qt_headers} -DSCRIPT=${app_independent_script}
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/independent_catches
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/independent_catches.cmake)
set_tests_properties(app_independent app_independent_catches PROPERTIES LABELS app TIMEOUT 60)

# app_qt_version: the Qt it runs with is at least the one it was built with, and 6.4.
app_add_test(app_qt_version SOURCES qt_version_test.cpp LINK Qt6::Core)

# app_window_opens: the window, on the offscreen display.
app_add_test(app_window_opens SOURCES window_opens_test.cpp LINK app_screens)

# app_child_no_console: a program with no console of its own, as mythosline-app is on Windows,
# starts one that would show a console window if it were given one, as the engine would.
add_executable(app_console_child console_child.cpp)
app_add_test(app_child_no_console SOURCES child_no_console_test.cpp LINK Qt6::Core WINDOWED)
set_property(TEST app_child_no_console APPEND PROPERTY
             ENVIRONMENT "APP_CONSOLE_CHILD=$<TARGET_FILE:app_console_child>")
