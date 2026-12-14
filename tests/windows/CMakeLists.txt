# Windows names (BRIEF-S5-04, design section 3, D-027): the tests of the UTF-8 manifest that
# cmake/utf8_manifest.cmake builds into every Windows program. The top-level CMakeLists.txt adds
# this directory last, on Windows only, so these tests see every program and do not exist on Linux.
# Neither needs the network or an API key.

# windows_manifest: each program carries exactly one manifest, and it declares UTF-8 as the active
# code page. manifest_check is built only for this test; it reads each program's resources as data,
# without running it. The relay is checked once BRIEF-S5-06 has made its target.
add_executable(windows_manifest_check manifest_check.cpp)
target_link_libraries(windows_manifest_check PRIVATE engine_warnings shell32)
set(windows_programs $<TARGET_FILE:engine> $<TARGET_FILE:engine-client>)
if(TARGET engine-relay)
    list(APPEND windows_programs $<TARGET_FILE:engine-relay>)
endif()
add_test(NAME windows_manifest COMMAND windows_manifest_check ${windows_programs})
set_tests_properties(windows_manifest PROPERTIES LABELS windows)

# windows_utf8_paths: the engine and the client work on a copy of the sample under a directory named
# in Greek and Japanese, neither in code page 1252. It reuses the acceptance tests' helpers,
# tests/acceptance/run_client.cmake and the program acceptance_player_lines, and has their time
# limit. BRIEF-S5-09 adds the relay's leg.
add_test(NAME windows_utf8_paths
         COMMAND ${CMAKE_COMMAND}
                 -DENGINE=$<TARGET_FILE:engine>
                 -DCLIENT=$<TARGET_FILE:engine-client>
                 -DLINES=$<TARGET_FILE:acceptance_player_lines>
                 -DSAMPLE=${PROJECT_SOURCE_DIR}/examples/v5_sample
                 -DACCEPTANCE=${PROJECT_SOURCE_DIR}/tests/acceptance
                 -DWORK=${CMAKE_CURRENT_BINARY_DIR}/utf8_paths
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/utf8_paths.cmake
         WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(windows_utf8_paths PROPERTIES LABELS windows TIMEOUT 300)

# DIAGNOSTIC, TO BE REVERTED (BRIEF-S5-04): the toolchain's versions, MSYS2's default manifest, and
# what the linker does with a manifest in language 0 beside it, printed in the configure log.
set(diag "${CMAKE_CURRENT_BINARY_DIR}/diag")
file(MAKE_DIRECTORY "${diag}")
execute_process(COMMAND pacman -Q mingw-w64-ucrt-x86_64-windows-default-manifest mingw-w64-ucrt-x86_64-binutils
                        mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-crt mingw-w64-ucrt-x86_64-cmake
                OUTPUT_VARIABLE o ERROR_VARIABLE o)
message(STATUS "DIAG pacman -Q:\n${o}")
execute_process(COMMAND "${CMAKE_CXX_COMPILER}" --version OUTPUT_VARIABLE o ERROR_VARIABLE o)
message(STATUS "DIAG ${CMAKE_CXX_COMPILER} --version:\n${o}")
execute_process(COMMAND "${CMAKE_LINKER}" --version OUTPUT_VARIABLE o ERROR_VARIABLE o)
message(STATUS "DIAG ${CMAKE_LINKER} --version:\n${o}")
execute_process(COMMAND "${CMAKE_RC_COMPILER}" --version OUTPUT_VARIABLE o ERROR_VARIABLE o)
message(STATUS "DIAG ${CMAKE_RC_COMPILER} --version:\n${o}")
execute_process(COMMAND "${CMAKE_CXX_COMPILER}" -print-file-name=default-manifest.o
                OUTPUT_VARIABLE default_manifest OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND "${CMAKE_RC_COMPILER}" -i "${default_manifest}" -J coff -O rc OUTPUT_VARIABLE o ERROR_VARIABLE o)
message(STATUS "DIAG ${default_manifest}:\n${o}")
file(WRITE "${diag}/hello.c" "int main(void) { return 0; }\n")
foreach(language "0, 0" "9, 1")
    string(REPLACE ", " "_" tag "${language}")
    file(WRITE "${diag}/lang${tag}.rc" "LANGUAGE ${language}\n1 24 \"${PROJECT_SOURCE_DIR}/cmake/utf8.manifest\"\n")
    execute_process(COMMAND "${CMAKE_RC_COMPILER}" -O coff "lang${tag}.rc" "lang${tag}.o" WORKING_DIRECTORY "${diag}"
                    RESULT_VARIABLE r OUTPUT_VARIABLE o ERROR_VARIABLE o)
    message(STATUS "DIAG windres lang ${language}: ${r} ${o}")
    execute_process(COMMAND "${CMAKE_C_COMPILER}" hello.c "lang${tag}.o" -o "lang${tag}.exe" WORKING_DIRECTORY "${diag}"
                    RESULT_VARIABLE r OUTPUT_VARIABLE o ERROR_VARIABLE o)
    message(STATUS "DIAG link with manifest in LANGUAGE ${language}: exit ${r}\n${o}")
    if(r EQUAL 0)
        execute_process(COMMAND "${CMAKE_RC_COMPILER}" -i "lang${tag}.exe" -J coff -O rc WORKING_DIRECTORY "${diag}"
                        OUTPUT_VARIABLE o ERROR_VARIABLE o)
        string(REGEX MATCHALL "LANGUAGE [0-9x, ]+|activeCodePage|asInvoker|1 24" kept "${o}")
        message(STATUS "DIAG resources of lang${tag}.exe: ${kept}")
    endif()
    execute_process(COMMAND "${CMAKE_C_COMPILER}" hello.c "lang${tag}.o" -o "lang${tag}_v.exe" -Wl,--verbose
                    WORKING_DIRECTORY "${diag}" OUTPUT_VARIABLE o ERROR_VARIABLE o)
    string(REGEX MATCHALL "[^\n]*(default-manifest|lang${tag}\\.o)[^\n]*" order "${o}")
    message(STATUS "DIAG link order: ${order}")
endforeach()
