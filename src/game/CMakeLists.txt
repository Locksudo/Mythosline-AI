# The game builder (BRIEF-S1-07): checks a loaded experience and turns it into a Game.
add_library(engine_game STATIC
    audience.cpp
    declarations.cpp
    game.cpp
)
target_link_libraries(engine_game
    PUBLIC engine_store engine_common
    PRIVATE engine_warnings
)
