// Who is present (BRIEF-S6-06, test 2; design section 14): each turn's fresh part carries the cards of
// the current scene, then of every entity the scene refers to through a reference value or a list of
// references, in the order its schema declares the values and each list holds its items, then of
// every player character, in the order of the experience's players; each once, at its first place.
// An ID that names no entity is left out, and what a present entity refers to is not present.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kGate = "scene.elysium_gate";
const std::string kCourt = "scene.court";
const std::string kMarcus = "character.marcus";

// The IDs of the cards in the request's fresh part, in order.
Lines present_ids(const Request& r) {
    return headings(present_of(fresh_of(r)));
}

// At Elysium's gate the scene names Marcus, so his card follows the scene's, then Wren's and Ash's.
// After action.move to the court, which names no one, the next turn's are the court's and the player
// characters'. Marcus refers to two facts, which are not present: only one level deep.
void at_the_gate_then_at_court() {
    const Game game = made_game();
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));
    model.push(ask({call("c1", "action.move", R"({"to":"scene.court"})")}));
    push_narration(model, narrator, "You are shown into the court.");
    push_narration(model, narrator, "The Prince is not here yet.");
    session.play_turn(kWren, "We ask to be let in.");
    session.play_turn(kAsh, "I look for the Prince.");

    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{3});
    if (sent.size() != 3) return;
    CHECK_LINES(present_ids(sent[0]), (Lines{kGate, kMarcus, kWren, kAsh}));
    CHECK_LINES(present_ids(sent[1]), present_ids(sent[0]));  // the same for every call of the turn
    CHECK_LINES(present_ids(sent[2]), (Lines{kCourt, kWren, kAsh}));
    CHECK_STARTS(fresh_of(sent[2]), "## Current scene: scene.court\n\n## Present\n### scene.court\n");
    CHECK(!contains(present_of(fresh_of(sent[0])), "### fact."));
}

// The scene's kind declares a second reference value, `host`, before `characters`, so the entity it
// names comes before those the list names, though "characters" sorts first; the list's own order is
// kept; Marcus, named twice and the scene's host as well, is there once, at his first place; Ash,
// named by the scene, is not named again among the player characters; and an ID that names no entity
// (an entity the store does not hold, which a game built from files never has) is left out.
void in_schema_order_each_once() {
    Game game = made_game();
    KindSchema& scene = game.schema.kinds.at("scene");
    ValueDecl host;
    host.name = "host";
    host.kind = ValueKind::Reference;
    scene.values.emplace("host", host);
    scene.order = {"title", "description", "host", "characters"};
    for (Entity& e : game.entities) {
        if (e.kind != "scene") continue;
        e.values["host"].data = Ref{kMarcus};
        if (e.id == kGate) {
            List cast;
            for (const char* id : {"character.ash", "character.nobody", "character.marcus", "chronicle.main"}) {
                cast.push_back(Value{Ref{id}});
            }
            e.values["characters"].data = std::move(cast);
        }
    }
    ScriptedBackend model;
    ScriptedBackend narrator;
    Session session(game, roles(model, narrator), Dice::seeded(kSeed));
    push_narration(model, narrator, "Rain falls.");
    session.play_turn(kWren, "I wait.");
    CHECK_EQ(model.requests().size(), std::size_t{1});
    if (model.requests().empty()) return;
    CHECK_LINES(present_ids(model.requests()[0]), (Lines{kGate, kMarcus, kAsh, "chronicle.main", kWren}));
    CHECK(!contains(fresh_of(model.requests()[0]), "### character.nobody"));
    // The scene's own card still shows what it names.
    CHECK(contains(card_in(present_of(fresh_of(model.requests()[0])), kGate),
                   "\nhost = character.marcus\ncharacters = [character.ash, character.nobody, character.marcus, "
                   "chronicle.main]\n"));
}

}  // namespace

int main() {
    run("at_the_gate_then_at_court", at_the_gate_then_at_court);
    run("in_schema_order_each_once", in_schema_order_each_once);
    return test_result();
}
