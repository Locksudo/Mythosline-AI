# The relay (design section 19, BRIEF-S5-06): mythosline-relay, a separate program that starts
# `mythosline serve` as a child process and lets each player play their seat from a web browser over
# HTTP. Like the client, it includes no engine header and links none of the engine's libraries:
# only client_platform (the client's code for starting the engine), the vendored nlohmann/json and
# cpp-httplib, and on Windows bcrypt for its keys. It sets its own warnings. The test
# relay_independent checks this directory for all of that. Exactly one of the two system files is
# compiled.
if(WIN32)
    set(relay_system system_windows.cpp)
else()
    set(relay_system system_posix.cpp)
endif()

add_executable(mythosline-relay main.cpp relay.cpp ${relay_system})
# For --version (BRIEF-S7-16).
set_source_files_properties(main.cpp PROPERTIES COMPILE_DEFINITIONS "ENGINE_VERSION=\"${ENGINE_VERSION}\"")
target_link_libraries(mythosline-relay PRIVATE client_platform nlohmann_json httplib)
if(WIN32)
    target_link_libraries(mythosline-relay PRIVATE bcrypt)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mythosline-relay PRIVATE -Wall -Wextra)
endif()
# build/mythosline-relay (mythosline-relay.exe on Windows), at the top of the build tree beside mythosline, as
# for mythosline-client. The generator expression stops a multi-configuration generator from adding a
# per-configuration directory.
set_target_properties(mythosline-relay PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>")

# The page, copied beside the relay as page.html whenever it changes: the relay reads it from there
# when --page is not given. An install puts it in share/mythosline/, where the relay looks next
# (BRIEF-S7-16).
set(relay_page_built ${CMAKE_BINARY_DIR}/page.html)
add_custom_command(OUTPUT ${relay_page_built}
                   COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/page.html ${relay_page_built}
                   DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/page.html
                   COMMENT "Copying the relay's page beside mythosline-relay"
                   VERBATIM)
add_custom_target(relay_page ALL DEPENDS ${relay_page_built})
add_dependencies(mythosline-relay relay_page)

add_subdirectory(tests)
