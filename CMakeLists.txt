cmake_minimum_required(VERSION 3.20)
project(mythosline LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Windows programs carry a manifest that declares UTF-8 as their active code page, built with the
# resource compiler (BRIEF-S5-04, D-027): engine_utf8_manifest(<target>), from cmake/.
if(WIN32)
    enable_language(RC)
endif()
include(cmake/utf8_manifest.cmake)

# What each program prints with --version (BRIEF-S7-16): a release's version, which its job takes from
# the tag, and "dev" in any other build. It is also part of an archive's name, so only characters that
# are safe in one are allowed.
set(ENGINE_VERSION "dev" CACHE STRING "The version the programs print with --version")
if(NOT ENGINE_VERSION MATCHES "^[0-9A-Za-z][0-9A-Za-z._+-]*$")
    message(FATAL_ERROR "ENGINE_VERSION is '${ENGINE_VERSION}': letters, digits, '.', '_', '+' and '-' only")
endif()

# Whether the Anthropic backend is built with libcurl (BRIEF-S1-04). Tests never need it.
option(ENGINE_ANTHROPIC "Build the Anthropic backend with libcurl" ON)

# Warnings for engine code. Every part links this; third-party targets do not.
add_library(engine_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(engine_warnings INTERFACE -Wall -Wextra)
endif()

enable_testing()

add_subdirectory(third_party)
add_subdirectory(src/common)
add_subdirectory(src/loader)
add_subdirectory(src/store)
add_subdirectory(src/dice)
add_subdirectory(src/model)
add_subdirectory(src/save)
add_subdirectory(src/script)
add_subdirectory(src/game)
add_subdirectory(src/session)
add_subdirectory(src/carry)
add_subdirectory(src/cli)
add_subdirectory(tests/support)
add_subdirectory(tests/skeleton)
add_subdirectory(tests/loader)
add_subdirectory(tests/store)
add_subdirectory(tests/dice)
add_subdirectory(tests/model)
add_subdirectory(tests/save)
add_subdirectory(tests/script)
add_subdirectory(tests/game)
add_subdirectory(tests/session)
add_subdirectory(tests/carry)
add_subdirectory(tests/cli)
add_subdirectory(tests/acceptance)
add_subdirectory(client)
add_subdirectory(relay)

# The UTF-8 manifest in each Windows program (BRIEF-S5-04): the relay's as soon as BRIEF-S5-06 makes
# its target. Then the Windows-only tests of it, last, so that they see every program.
engine_utf8_manifest(mythosline)
engine_utf8_manifest(mythosline-client)
if(TARGET mythosline-relay)
    engine_utf8_manifest(mythosline-relay)
endif()
if(WIN32)
    add_subdirectory(tests/windows)
endif()

# The desktop app (BRIEF-AP1-01, app/DESIGN.md): off unless asked for, and then nothing under app/ is
# read and Qt is never looked for.
option(ENGINE_APP "Build the desktop app, which needs Qt 6.4 or later" OFF)
if(ENGINE_APP)
    add_subdirectory(app)
endif()

# Once every program has its target: the tests of --version and of the release's archive
# (BRIEF-S7-16), then what is installed.
add_subdirectory(tests/packaging)
include(cmake/install.cmake)
