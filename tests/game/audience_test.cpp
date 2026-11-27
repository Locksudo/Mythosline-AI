// viewers_of on Games built by hand: which players may see something of each audience, in the
// order of Game::players. It reads nothing but the players.
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"

namespace {

using namespace engine;
using Ids = std::vector<std::string>;

Game with_players(Ids players) {
    Game game;
    game.players = std::move(players);
    return game;
}

void test_three_players() {
    const Game game = with_players({"character.wren", "character.ash", "character.vesna"});
    CHECK(viewers_of(game, Audience::Everyone, "") == (Ids{"character.wren", "character.ash", "character.vesna"}));
    CHECK(viewers_of(game, Audience::Everyone, "character.ash") ==
          (Ids{"character.wren", "character.ash", "character.vesna"}));
    CHECK(viewers_of(game, Audience::Storyteller, "").empty());
    CHECK(viewers_of(game, Audience::Storyteller, "character.ash").empty());
    CHECK(viewers_of(game, Audience::Owner, "character.ash") == (Ids{"character.ash"}));
    CHECK(viewers_of(game, Audience::Owner, "character.marcus").empty());  // not a player character
    CHECK(viewers_of(game, Audience::Owner, "").empty());
}

void test_one_player() {
    const Game game = with_players({"character.player"});
    CHECK(viewers_of(game, Audience::Owner, "character.player") == (Ids{"character.player"}));
    CHECK(viewers_of(game, Audience::Everyone, "character.marcus") == (Ids{"character.player"}));
    CHECK(viewers_of(game, Audience::Owner, "character.marcus").empty());
}

void test_no_players() {
    const Game game;
    CHECK(viewers_of(game, Audience::Everyone, "").empty());
    CHECK(viewers_of(game, Audience::Owner, "character.ash").empty());
}

}  // namespace

int main() {
    test_three_players();
    test_one_player();
    test_no_players();
    return test_result();
}
