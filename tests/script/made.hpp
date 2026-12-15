// Shared by the engine.create tests (BRIEF-S6-03): the fixture `made`, copied byte for byte from
// tests/game/fixtures/made (BRIEF-S6-01) to fixtures/made here, loaded and built as the engine
// builds an experience, and a store holding its entities as a session starts with them.
//
// The kinds these tests make: `person` (creatable: epithet, with no default; pronoun, voice and
// notes, defaulting to ""; attitude, -3..3, defaulting to 0) and `promise` (not creatable: words,
// at most 120 characters, and owed_to, a reference, with no default; witnesses, a list of at most 2
// references, defaulting to []; faded, defaulting to false).
#pragma once
#include <string>
#include <vector>

#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "support.hpp"

namespace script_test {

inline Game made_game() {
    const Experience exp = load_experience("fixtures/made");
    std::vector<Problem> problems;  // build_game adds the loader's own
    std::vector<Note> notes;
    Game game = build_game(exp, problems, &notes);
    CHECK_EQ(problems_text(problems), "");
    CHECK(notes.empty());
    return game;
}

// A store holding every entity of `game`, as a session starts.
inline Store made_store(const Game& game) {
    Store store(game.schema);
    for (const Entity& e : game.entities) CHECK_EQ(store.insert(e), "");
    return store;
}

// The fixture's own action script, rules/actions/swear.lua, loaded into `host`.
inline void load_swear(ScriptHost& host, const Game& game) {
    const auto it = game.scripts.find("rules/actions/swear.lua");
    CHECK(it != game.scripts.end());
    if (it != game.scripts.end()) load_ok(host, it->first, it->second);
}

}  // namespace script_test
