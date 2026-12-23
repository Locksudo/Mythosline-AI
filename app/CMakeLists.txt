# The desktop app (app/DESIGN.md): the program mythosline-app, a window in which a person plays. The
# top-level CMakeLists.txt adds this directory only with -DENGINE_APP=ON, so without it nothing here
# is read and Qt is never looked for.
#
#   app_core       core/: the windowless part, which links Qt's Core module and nothing else
#   app_screens    screens/ but for main.cpp: a library, so that the tests can link it
#   mythosline-app the program
#
# The app stands alone: it includes no header of the engine's and links none of its libraries. The
# test app_independent (cmake/independent.cmake) checks this directory for that.
find_package(Qt6 6.4 QUIET COMPONENTS Core Gui Widgets Test)
if(NOT Qt6_FOUND)
    if(Qt6_VERSION)
        set(app_qt_found "Qt ${Qt6_VERSION} was found, but not with all of those modules:\n")
        string(APPEND app_qt_found "${Qt6_NOT_FOUND_MESSAGE}\n")
    elseif(Qt6_CONSIDERED_VERSIONS)
        list(JOIN Qt6_CONSIDERED_VERSIONS ", " app_qt_found)
        set(app_qt_found "Qt ${app_qt_found} was found, which is too old.")
    else()
        set(app_qt_found "No Qt 6 was found.")
    endif()
    message(FATAL_ERROR
            "The desktop app (ENGINE_APP) needs Qt 6.4 or later, with its modules Core, Gui, "
            "Widgets and Test. ${app_qt_found}\n"
            "Install one of these packages, then run this command again:\n"
            "  Ubuntu 24.04, Debian 12 or later:  qt6-base-dev\n"
            "  MSYS2, UCRT64 environment:         mingw-w64-ucrt-x86_64-qt6-base\n"
            "The engine alone, built without -DENGINE_APP=ON, needs no Qt.")
endif()
message(STATUS "The desktop app is built with Qt ${Qt6_VERSION}")

# For everything under app/, its tests included.
set(CMAKE_AUTOMOC ON)
add_compile_definitions(QT_NO_CAST_FROM_ASCII QT_NO_KEYWORDS)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
endif()

# Headers are listed beside their sources, so that AUTOMOC reads them.
add_library(app_core STATIC
    core/launch.cpp core/launch.hpp
    core/programs.cpp core/programs.hpp
    core/session.cpp core/session.hpp
    core/settings.cpp core/settings.hpp
    core/start.cpp core/start.hpp
    core/table.cpp core/table.hpp
)
target_include_directories(app_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(app_core PUBLIC Qt6::Core)

add_library(app_screens STATIC
    screens/main_window.cpp screens/main_window.hpp
    screens/play_screen.cpp screens/play_screen.hpp
    screens/settings_panel.cpp screens/settings_panel.hpp
    screens/start_panel.cpp screens/start_panel.hpp
    screens/story_view.cpp screens/story_view.hpp
)
target_link_libraries(app_screens PUBLIC app_core Qt6::Widgets)

# build/mythosline-app (mythosline-app.exe on Windows), at the top of the build tree beside
# mythosline, where the app looks for the engine first. The generator expression stops a
# multi-configuration generator from adding a per-configuration directory. On Windows it is a
# program of the graphical kind, for which no console is opened; it carries no manifest of its own,
# as Qt reads the command line as UTF-16 and so needs no UTF-8 code page.
add_executable(mythosline-app screens/main.cpp)
target_link_libraries(mythosline-app PRIVATE app_screens)
set_target_properties(mythosline-app PROPERTIES
    WIN32_EXECUTABLE ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>"
)

include(cmake/app_test.cmake)
set(app_independent_script "${CMAKE_CURRENT_SOURCE_DIR}/cmake/independent.cmake")
add_subdirectory(tests)
