add_library(engine_dice STATIC
    dice.cpp
)
target_link_libraries(engine_dice PUBLIC engine_common PRIVATE engine_warnings)
