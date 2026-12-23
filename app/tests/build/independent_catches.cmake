# app_independent_catches: cmake/independent.cmake passes a small good example, and fails on each of
# a set of bad ones, with a message that names the file and says what is wrong with it.
#
#   cmake -DSCRIPT=<independent.cmake> -DQT_HEADERS=<directory> -DWORK=<directory> \
#         -P independent_catches.cmake
#
# Each example is a directory of its own under WORK, made again on every run: the good example, with
# one file more.
cmake_minimum_required(VERSION 3.20)

set(failed "")

# Makes the good example in <directory>, with <file> added to it holding <text>, and runs the script
# on it. Sets `result` to its exit code and `output` to all it printed.
function(check directory file text)
    set(app "${WORK}/${directory}/app")
    file(REMOVE_RECURSE "${app}")
    file(WRITE "${app}/CMakeLists.txt" "\
# A comment may name engine_loader.
target_link_libraries(app_core PUBLIC Qt6::Core)
target_link_libraries(app_screens
    PUBLIC app_core Qt6::Widgets)
target_include_directories(app_core PUBLIC \${CMAKE_CURRENT_SOURCE_DIR})
app_add_test(app_one SOURCES one.cpp LINK app_screens)
")
    file(WRITE "${app}/cmake/app_test.cmake" "\
set(examples \"\${PROJECT_SOURCE_DIR}/examples\")
set(program $<TARGET_FILE:mythosline>)
target_link_libraries(\${name} PRIVATE \${arg_LINK} Qt6::Test)
")
    file(WRITE "${app}/core/table.cpp" "\
#include <QString>
#include <QtCore/QList>
#include <vector>
#include \"core/table.hpp\"
")
    file(WRITE "${app}/screens/window.cpp" "\
#include <QWidget>
#include \"../core/table.hpp\"
")
    file(WRITE "${app}/${file}" "${text}\n")
    execute_process(COMMAND ${CMAKE_COMMAND} -DAPP=${app} -DQT_HEADERS=${QT_HEADERS} -P ${SCRIPT}
                    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    set(result "${result}" PARENT_SCOPE)
    set(output "${output}" PARENT_SCOPE)
endfunction()

check(good core/more.cpp "#include <QObject>")
if(NOT result EQUAL 0)
    string(APPEND failed "the good example does not pass:\n${output}\n")
endif()

# bad(<name> <file> <text> <what the message says after the file's name>)
function(bad name file text says)
    check(${name} ${file} "${text}")
    string(FIND "${output}" "app/${file}: ${says}" at)
    if(result EQUAL 0)
        set(failed "${failed}${name}: passes\n" PARENT_SCOPE)
    elseif(at EQUAL -1)
        set(failed "${failed}${name}: does not say 'app/${file}: ${says}':\n${output}\n"
            PARENT_SCOPE)
    endif()
endfunction()

# What a file includes.
bad(engine_header screens/bad.cpp "#include \"engine/loader/loader.hpp\""
    "includes an engine header")
bad(leaves_app core/bad.hpp "#include \"../../src/cli/messages.hpp\""
    "includes a path that leaves app/")
bad(leaves_app_in_brackets tests/bad.cpp "  # include <../client/protocol.hpp>"
    "includes a path that leaves app/")
bad(absolute screens/bad.cpp "#include \"/usr/include/zlib.h\"" "includes an absolute path")
bad(absolute_on_windows screens/bad.cpp "#include <C:/include/zlib.h>" "includes an absolute path")
bad(widgets_in_core core/bad.cpp "#include <QWidget>" "includes a header of Qt's Widgets module")
bad(widgets_module_in_core core/deep/bad.cpp "#include <QtWidgets/QLabel>"
    "includes a header of Qt's Widgets module")
bad(gui_in_core core/bad.hpp "#include <QColor>" "includes a header of Qt's Gui module")

# What a CMake file names and links.
bad(engine_library core/CMakeLists.txt "target_link_libraries(app_core PUBLIC engine_loader)"
    "names engine_loader")
bad(other_library screens/CMakeLists.txt "target_link_libraries(app_screens PUBLIC nlohmann_json)"
    "links nlohmann_json to app_screens")
bad(other_library_in_test tests/CMakeLists.txt
    "app_add_test(app_x SOURCES x.cpp LINK httplib WINDOWED)"
    "links httplib to app_x")
bad(other_qt_module cmake/more.cmake "target_link_libraries(app_screens\n    PRIVATE Qt6::Network)"
    "links Qt6::Network to app_screens")
bad(widgets_library_in_core core/CMakeLists.txt
    "target_link_libraries(app_core PRIVATE Qt6::Widgets)"
    "links Qt6::Widgets to app_core")
bad(variable tests/CMakeLists.txt "target_link_libraries(app_x PRIVATE \${libraries})"
    "links \${libraries} to app_x")
bad(other_way tests/CMakeLists.txt "link_libraries(curl)" "links in a way that cannot be checked")
bad(engine_program tests/CMakeLists.txt "set(program $<TARGET_FILE:mythosline>)"
    "names a target that is not the app's")
bad(source_tree tests/CMakeLists.txt "set(examples \${CMAKE_SOURCE_DIR}/examples)"
    "names a path that leaves app/")
bad(parent_directory tests/CMakeLists.txt "add_subdirectory(../client client)"
    "names a path that leaves app/")

if(NOT failed STREQUAL "")
    message("${failed}")
    message(FATAL_ERROR "independent.cmake does not catch what it should: see above")
endif()
