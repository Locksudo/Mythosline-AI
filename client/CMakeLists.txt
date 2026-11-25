# The text client (BRIEF-S3-02): engine-client, a separate program that starts `engine serve` as a
# child process and talks to it in JSON lines. It includes no engine header and links none of the
# engine's libraries, only the vendored nlohmann/json, and it sets its own warnings; the test
# client_independent checks this directory for all of that. Exactly one of the two platform files
# is compiled.
if(WIN32)
    set(client_platform platform_windows.cpp)
else()
    set(client_platform platform_posix.cpp)
endif()

add_executable(engine-client main.cpp protocol.cpp lines.cpp ${client_platform})
target_link_libraries(engine-client PRIVATE nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(engine-client PRIVATE -Wall -Wextra)
endif()
# build/engine-client (engine-client.exe on Windows), at the top of the build tree beside engine.
# The generator expression stops a multi-configuration generator from adding a per-configuration
# directory.
set_target_properties(engine-client PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>")

# The session over a stand-in channel, with no process (test client_protocol): the one way a test
# on both platforms can stand for a terminal, where the player's Enter is echoed. Its source is
# under tests/; it is built here, beside protocol.cpp and lines.cpp, as it compiles them too.
add_executable(client_protocol_test tests/protocol_test.cpp protocol.cpp lines.cpp)
target_include_directories(client_protocol_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(client_protocol_test PRIVATE nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(client_protocol_test PRIVATE -Wall -Wextra)
endif()

add_subdirectory(tests)
