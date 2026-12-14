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

# DIAGNOSTIC, TO BE REVERTED (BRIEF-S5-04): what windows_manifest prints, in the build log, as the
# workflow's ctest shows a test's output only when it fails.
add_dependencies(windows_manifest_check engine engine-client)
add_custom_command(TARGET windows_manifest_check POST_BUILD
                   COMMAND windows_manifest_check ${windows_programs}
                   COMMENT "DIAG windows_manifest_check on the programs")
