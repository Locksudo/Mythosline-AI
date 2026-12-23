# The session and turn loop (BRIEF-S1-08). nlohmann/json is private: only .cpp files include it.
add_library(engine_session STATIC
    cards.cpp
    narrate.cpp
    narration_check.cpp
    prompt.cpp
    read_save.cpp
    session.cpp
    tool_calls.cpp
    utf8.cpp
)
target_link_libraries(engine_session
    PUBLIC engine_game engine_script engine_save engine_model engine_store engine_dice engine_common
    PRIVATE engine_warnings nlohmann_json
)
