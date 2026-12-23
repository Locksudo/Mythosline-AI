# The text client (BRIEF-S3-02): mythosline-client, a separate program that starts `mythosline serve` as a
# child process and talks to it in JSON lines. It includes no engine header and links none of the
# engine's libraries, only the vendored nlohmann/json and its own client_platform, and it sets its
# own warnings; the test client_independent checks this directory for all of that.
#
# client_platform (BRIEF-S5-06): what differs between the platforms (platform.hpp), with exactly
# one of the two platform files compiled, and the line reader they use (lines.hpp). The client and
# the relay (relay/) both link it to start `mythosline serve`; it stays outside the engine.
if(WIN32)
    set(client_platform_source platform_windows.cpp)
else()
    set(client_platform_source platform_posix.cpp)
endif()
add_library(client_platform STATIC ${client_platform_source} lines.cpp)
target_include_directories(client_platform PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(client_platform PRIVATE -Wall -Wextra)
endif()

add_executable(mythosline-client main.cpp protocol.cpp)
# For --version (BRIEF-S7-16).
set_source_files_properties(main.cpp PROPERTIES COMPILE_DEFINITIONS "ENGINE_VERSION=\"${ENGINE_VERSION}\"")
target_link_libraries(mythosline-client PRIVATE client_platform nlohmann_json)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mythosline-client PRIVATE -Wall -Wextra)
endif()
# build/mythosline-client (mythosline-client.exe on Windows), at the top of the build tree beside mythosline.
# The generator expression stops a multi-configuration generator from adding a per-configuration
# directory.
set_target_properties(mythosline-client PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>")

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
