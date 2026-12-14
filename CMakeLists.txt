cmake_minimum_required(VERSION 3.20)
project(ttrpg_engine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Windows programs carry a manifest that declares UTF-8 as their active code page, built with the
# resource compiler (BRIEF-S5-04, D-027): engine_utf8_manifest(<target>), from cmake/.
if(WIN32)
    enable_language(RC)
endif()
include(cmake/utf8_manifest.cmake)

# DIAGNOSTIC, TO BE REVERTED (BRIEF-S5-04): the Windows checks once in a build without libcurl.
set(ENGINE_ANTHROPIC OFF CACHE BOOL "DIAGNOSTIC" FORCE)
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
add_subdirectory(tests/cli)
add_subdirectory(tests/acceptance)
add_subdirectory(client)
add_subdirectory(relay)

# The UTF-8 manifest in each Windows program (BRIEF-S5-04): the relay's as soon as BRIEF-S5-06 makes
# its target. Then the Windows-only tests of it, last, so that they see every program.
engine_utf8_manifest(engine)
engine_utf8_manifest(engine-client)
if(TARGET engine-relay)
    engine_utf8_manifest(engine-relay)
endif()
if(WIN32)
    add_subdirectory(tests/windows)
endif()
