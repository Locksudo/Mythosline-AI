# The command-line program (BRIEF-S1-09). Everything but main() is the static library engine_cli,
# so the tests can run the console and serve (BRIEF-S3-05) with the scripted backend, and the
# command line itself (BRIEF-S6-11) with strings.
# nlohmann/json is private: only .cpp files include it, some of them through messages.hpp. Only
# stats.cpp includes <windows.h>, so psapi is linked on Windows.
add_library(engine_cli STATIC
    carry.cpp
    check_key.cpp
    chronicle.cpp
    command_line.cpp
    console.cpp
    corrections.cpp
    describe.cpp
    messages.cpp
    owners.cpp
    roles.cpp
    serve.cpp
    stats.cpp
    test_case.cpp
    test_runner.cpp
    validate.cpp
)
target_link_libraries(engine_cli
    PUBLIC engine_carry engine_session engine_loader engine_game engine_script engine_save engine_model
           engine_store engine_dice engine_common
    PRIVATE engine_warnings nlohmann_json
)
if(WIN32)
    target_link_libraries(engine_cli PRIVATE psapi)
endif()
# For --version (BRIEF-S7-16). One file's alone, so that a new version compiles nothing else again.
set_source_files_properties(command_line.cpp PROPERTIES COMPILE_DEFINITIONS "ENGINE_VERSION=\"${ENGINE_VERSION}\"")

# build/mythosline (mythosline.exe on Windows), at the top of the build tree. The generator expression
# stops a multi-configuration generator from adding a per-configuration directory.
add_executable(mythosline main.cpp)
target_link_libraries(mythosline PRIVATE engine_cli engine_warnings)
set_target_properties(mythosline PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}$<0:>")
