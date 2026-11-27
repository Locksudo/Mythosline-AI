# Game builder tests (BRIEF-S1-07). Each runs from this directory, so fixtures are at fixtures/<name>.
engine_add_test(game_good_fixtures game good_fixtures_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_problems game problems_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_loader_problems game loader_problems_test.cpp LIBS engine_game engine_loader)
engine_add_test(game_audience game audience_test.cpp LIBS engine_game)
