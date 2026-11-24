# The script host (BRIEF-S1-06): Lua 5.5 in a sandbox. Lua's headers are included only here.
add_library(engine_script STATIC
    engine_lib.cpp
    lua_values.cpp
    script_host.cpp
)
target_include_directories(engine_script PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(engine_script
    PUBLIC engine_store engine_dice engine_common
    PRIVATE engine_warnings lua nlohmann_json
)
