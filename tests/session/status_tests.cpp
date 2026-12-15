// Status lines a player may see (BRIEF-S6-12, test 2), over tests/game/fixtures/sessions (BRIEF-S6-08),
// read where it is: its five status lines are each player's Hunger and clan, the night, the current
// scene's title and Marcus's attitude. visible_status gives each player their own Hunger and clan,
// the night and the scene, and never Marcus's attitude, which only the Storyteller sees; and after a
// turn whose actions lower Wren's Hunger and move the scene, the lines follow the store.
#include <string>
#include <vector>

#include "made.hpp"
#include "engine/dice.hpp"

namespace {

using namespace made_test;

// The fixture tests/game/fixtures/sessions, from this test's folder (tests/session).
Game sessions_game() {
    const Experience exp = load_experience(fs::path("..") / "game" / "fixtures" / "sessions");
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "fixture sessions: " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

// "<label>: <text>" for each line, and which value each shows.
Lines shown(const std::vector<StatusLine>& lines) {
    Lines out;
    for (const StatusLine& l : lines) out.push_back(l.label + ": " + l.text + " (" + l.entity + "." + l.value + ")");
    return out;
}

void each_player_sees_their_own() {
    const Game game = sessions_game();
    CHECK_EQ(game.status.size(), 5u);  // Marcus's line is in the experience, for no player
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));
    CHECK_EQ(session.scene(), std::string("scene.elysium_gate"));

    CHECK_LINES(shown(visible_status(game, session.store(), kWren, session.scene())),
                (Lines{"Hunger: 2 (character.wren.hunger)", "Clan: Toreador (character.wren.clan)",
                       "Night: 1 (chronicle.main.night)", "Scene: The Gate of Elysium (scene.elysium_gate.title)"}));
    CHECK_LINES(shown(visible_status(game, session.store(), kAsh, session.scene())),
                (Lines{"Hunger: 1 (character.ash.hunger)", "Clan: Nosferatu (character.ash.clan)",
                       "Night: 1 (chronicle.main.night)", "Scene: The Gate of Elysium (scene.elysium_gate.title)"}));
    // status_lines itself holds Marcus's attitude: visible_status is what leaves it out.
    CHECK_EQ(status_lines(game, session.store(), kWren, session.scene()).size(), 5u);
    // Marcus is no player character: no line of his own reaches anyone.
    CHECK_LINES(shown(visible_status(game, session.store(), "character.marcus", session.scene())), Lines{});

    // Wren feeds (Hunger 2 to 1) and the scene moves to the court; the lines follow once the turn ends.
    model.push(ask({call("feed", "action.feed", R"({"character":"character.wren","amount":1})"),
                    call("move", "action.move", R"({"to":"scene.court"})")}));
    push_narration(model, narrator, "You drink, and the court opens before you.");
    session.play_turn(kWren, "I feed, then we go in.");
    CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 1);
    CHECK_EQ(session.scene(), std::string("scene.court"));
    CHECK_LINES(shown(visible_status(game, session.store(), kWren, session.scene())),
                (Lines{"Hunger: 1 (character.wren.hunger)", "Clan: Toreador (character.wren.clan)",
                       "Night: 1 (chronicle.main.night)", "Scene: The Prince's Court (scene.court.title)"}));
    CHECK_LINES(shown(visible_status(game, session.store(), kAsh, session.scene())),
                (Lines{"Hunger: 1 (character.ash.hunger)", "Clan: Nosferatu (character.ash.clan)",
                       "Night: 1 (chronicle.main.night)", "Scene: The Prince's Court (scene.court.title)"}));
}

}  // namespace

int main() {
    run("each_player_sees_their_own", each_player_sees_their_own);
    return test_result();
}
