# The app stands alone (app/DESIGN.md, section 4), as the client does
# (client/tests/independent.cmake).
#
#   cmake -DQT_HEADERS=<directory> [-DAPP=<directory>] -P independent.cmake
#
#   QT_HEADERS   the directory that holds Qt's QtCore, QtGui and QtWidgets
#   APP          the app's directory; without it, the one above this script's
#
# It fails, naming the file, if
#
# - any file includes a path that names engine/, that is absolute or that leaves app/;
# - a file in core/ includes a header of Qt's Gui or Widgets modules;
# - a CMakeLists.txt or a .cmake file names a target that begins with the engine's prefix (engine
#   and an underscore), names in a generator expression a target that is not the app's, or names a
#   path that leaves app/, by a parent-directory component or by the source tree's top;
# - one of those files links, in target_link_libraries() or in the LINK part of app_add_test(),
#   anything but Qt6::Core, Qt6::Gui, Qt6::Widgets, Qt6::Test and targets that begin with app_, or
#   links to app_core anything but Qt6::Core. A variable there cannot be checked, and fails, as does
#   any other way of linking.
#
# app_test.cmake alone may name the program mythosline and the directory examples, which its tests
# are given. Lines of a CMake file that are only a comment are not read; nor are this script and its
# own test, independent_catches.cmake, which have to spell out what is refused.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED APP)
    get_filename_component(APP "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
endif()
get_filename_component(APP "${APP}" ABSOLUTE)
foreach(module Core Gui Widgets)
    if(NOT IS_DIRECTORY "${QT_HEADERS}/Qt${module}")
        message(FATAL_ERROR "QT_HEADERS is '${QT_HEADERS}', which holds no Qt${module}")
    endif()
endforeach()
set(failed "")

file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${APP}" "${APP}/*")
if(NOT "CMakeLists.txt" IN_LIST files)
    string(APPEND failed "${APP}/CMakeLists.txt is missing\n")
endif()

# What every file includes.
foreach(file IN LISTS files)
    file(STRINGS "${APP}/${file}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]")
    foreach(line IN LISTS lines)
        string(REGEX MATCH "include[ \t]*([<\"])([^>\"]*)" matched "${line}")
        set(path "${CMAKE_MATCH_2}")
        # A path in quotes is looked for beside the file first, and one in brackets only from app/.
        set(base "${APP}")
        if(CMAKE_MATCH_1 STREQUAL "\"")
            get_filename_component(base "${APP}/${file}" DIRECTORY)
        endif()
        get_filename_component(full "${path}" ABSOLUTE BASE_DIR "${base}")
        string(FIND "${full}/" "${APP}/" at)
        if(path MATCHES "engine/")
            string(APPEND failed "app/${file}: includes an engine header: ${path}\n")
        elseif(path MATCHES "^([/\\\\]|[A-Za-z]:)")
            string(APPEND failed "app/${file}: includes an absolute path: ${path}\n")
        elseif(NOT at EQUAL 0)
            string(APPEND failed "app/${file}: includes a path that leaves app/: ${path}\n")
        endif()
        if(file MATCHES "^core/")
            foreach(module Gui Widgets)
                if(path MATCHES "^Qt${module}/" OR EXISTS "${QT_HEADERS}/Qt${module}/${path}")
                    string(APPEND failed
                           "app/${file}: includes a header of Qt's ${module} module: ${path}\n")
                endif()
            endforeach()
        endif()
    endforeach()
endforeach()

# What every CMake file names and links.
set(cmake_files ${files})
list(FILTER cmake_files INCLUDE REGEX "(^|/)CMakeLists[.]txt$|[.]cmake$")
list(REMOVE_ITEM cmake_files cmake/independent.cmake tests/build/independent_catches.cmake)
foreach(file IN LISTS cmake_files)
    file(READ "${APP}/${file}" text)
    string(REGEX REPLACE "(^|\n)[ \t]*#[^\n]*" "\\1" text "${text}")
    set(link_variables "")
    if(file STREQUAL "cmake/app_test.cmake")
        string(REPLACE "$<TARGET_FILE:mythosline>" "" text "${text}")
        string(REPLACE "\${PROJECT_SOURCE_DIR}/examples" "" text "${text}")
        set(link_variables "\${arg_LINK}")  # what app_add_test was given, which is checked there
    endif()

    if(text MATCHES "(^|[^A-Za-z0-9_.+-])(engine_[A-Za-z0-9_.+-]*)")
        string(APPEND failed "app/${file}: names ${CMAKE_MATCH_2}\n")
    endif()
    string(REGEX MATCHALL "\\$<TARGET_[A-Z_]+:[^>,]+" expressions "${text}")
    foreach(expression IN LISTS expressions)
        if(NOT expression MATCHES ":(app_[A-Za-z0-9_]+|mythosline-app|Qt6::.*|\\\${.*)$")
            string(APPEND failed
                   "app/${file}: names a target that is not the app's: ${expression}>\n")
        endif()
    endforeach()
    if(text MATCHES "(^|[ \t\r\n\"'(;:<=/\\\\])[.][.]([ \t\r\n\"');>/\\\\]|$)")
        string(APPEND failed "app/${file}: names a path that leaves app/: a parent directory\n")
    endif()
    string(REGEX MATCHALL "\\\${([A-Za-z0-9_]*SOURCE_DIR|CMAKE_HOME_DIRECTORY)}" tops "${text}")
    list(REMOVE_ITEM tops "\${CMAKE_CURRENT_SOURCE_DIR}")
    if(tops)
        list(GET tops 0 top)
        string(APPEND failed "app/${file}: names a path that leaves app/: ${top}\n")
    endif()

    set(links "(target_link_libraries|app_add_test)[ \t\r\n]*\\([^)]*\\)")
    string(REGEX MATCHALL "${links}" calls "${text}")
    foreach(call IN LISTS calls)
        string(REGEX MATCH "^([a-z_]+)[ \t\r\n]*\\((.*)\\)$" matched "${call}")
        set(command "${CMAKE_MATCH_1}")
        separate_arguments(items UNIX_COMMAND "${CMAKE_MATCH_2}")
        list(POP_FRONT items target)
        set(allowed "Qt6::(Core|Gui|Widgets|Test)|app_[A-Za-z0-9_]+")
        if(target STREQUAL "app_core")
            set(allowed "Qt6::Core")
        endif()
        set(linking TRUE)
        if(command STREQUAL "app_add_test")
            set(linking FALSE)
        endif()
        foreach(item IN LISTS items)
            if(item MATCHES "^(PRIVATE|PUBLIC|INTERFACE)$")
                continue()
            elseif(command STREQUAL "app_add_test" AND item MATCHES "^(SOURCES|LINK|WINDOWED)$")
                set(linking FALSE)
                if(item STREQUAL "LINK")
                    set(linking TRUE)
                endif()
            elseif(linking AND NOT item MATCHES "^(${allowed})$"
                   AND NOT item IN_LIST link_variables)
                string(APPEND failed "app/${file}: links ${item} to ${target}\n")
            endif()
        endforeach()
    endforeach()
    # What is left names no other way of linking: link_libraries(), the LINK_LIBRARIES properties,
    # or either command in another case.
    string(REGEX REPLACE "${links}" "" rest "${text}")
    string(TOLOWER "${rest}" rest)
    if(rest MATCHES "[a-z_]*link_libraries")
        string(APPEND failed
               "app/${file}: links in a way that cannot be checked: ${CMAKE_MATCH_0}\n")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    message("${failed}")
    message(FATAL_ERROR "app/ does not stand alone: see above")
endif()
list(LENGTH files file_count)
list(LENGTH cmake_files cmake_file_count)
message("app/ stands alone: ${file_count} files checked, ${cmake_file_count} of them CMake's")
