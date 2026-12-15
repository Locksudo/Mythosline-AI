# The game builder (BRIEF-S1-07): checks a loaded experience and turns it into a Game; and the
# warnings validate gives on it, lint.toml's included (BRIEF-S5-07); and the status lines one player
# is shown (BRIEF-S6-08).
add_library(engine_game STATIC
    audience.cpp
    declarations.cpp
    game.cpp
    lint.cpp
    status.cpp
    warnings.cpp
)
target_link_libraries(engine_game
    PUBLIC engine_store engine_common
    PRIVATE engine_warnings
)
