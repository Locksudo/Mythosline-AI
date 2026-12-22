# Carrying a save over to an experience's files as they now stand, and to the newest save format
# (BRIEF-S7-11). nlohmann/json is private: only the .cpp file includes it.
add_library(engine_carry STATIC
    carry.cpp
)
target_link_libraries(engine_carry
    PUBLIC engine_game engine_save engine_store engine_dice engine_common
    PRIVATE engine_warnings nlohmann_json
)
