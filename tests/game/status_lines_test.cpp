// status_lines (BRIEF-S6-08; design section 15, D-085): each player's status lines from the store,
// in the order experience.toml lists them, with `player` standing for that player's character and
// `scene` for the current scene; each value turned to text as section 15 says; and a line whose
// entity the store does not hold left out.
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/store.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::expect_problems;

// The store as the game's entities make it, before any turn.
Store store_of(const Game& game) {
    Store store(game.schema);
    for (const Entity& entity : game.entities) {
        const std::string refused = store.insert(entity);
        CHECK_EQ(refused, "");
    }
    return store;
}

bool same(const StatusLine& line, const char* label, const char* entity, const char* value, const char* text) {
    const bool ok = line.label == label && line.entity == entity && line.value == value && line.text == text;
    if (!ok) {
        std::cerr << "  got: " << line.label << " | " << line.entity << " | " << line.value << " | " << line.text
                  << '\n';
    }
    return ok;
}

void test_fixture() {
    const Experience exp = load_experience("fixtures/sessions");
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "fixture");
    const Store store = store_of(game);

    std::vector<StatusLine> lines = status_lines(game, store, "character.wren", "scene.elysium_gate");
    CHECK_EQ(lines.size(), 5u);
    if (lines.size() == 5) {
        CHECK(same(lines[0], "Hunger", "character.wren", "hunger", "2"));
        CHECK(same(lines[1], "Clan", "character.wren", "clan", "Toreador"));
        CHECK(same(lines[2], "Night", "chronicle.main", "night", "1"));
        CHECK(same(lines[3], "Scene", "scene.elysium_gate", "title", "The Gate of Elysium"));
        // Seen by the Storyteller only: status_lines gives it, and a caller filtering by audience
        // (viewers_of_value) shows it to no player.
        CHECK(same(lines[4], "Marcus", "character.marcus", "attitude", "0"));
        CHECK(viewers_of_value(game, store, *store.find("character.marcus"), "attitude").empty());
    }

    // Ash's own lines name Ash.
    lines = status_lines(game, store, "character.ash", "scene.elysium_gate");
    CHECK_EQ(lines.size(), 5u);
    if (lines.size() == 5) {
        CHECK(same(lines[0], "Hunger", "character.ash", "hunger", "1"));
        CHECK(same(lines[1], "Clan", "character.ash", "clan", "Nosferatu"));
        CHECK(same(lines[2], "Night", "chronicle.main", "night", "1"));
    }

    // Another current scene.
    lines = status_lines(game, store, "character.wren", "scene.court");
    CHECK_EQ(lines.size(), 5u);
    if (lines.size() == 5) CHECK(same(lines[3], "Scene", "scene.court", "title", "The Prince's Court"));

    // An entity the store does not hold leaves its line out: here the scene, and then the player.
    lines = status_lines(game, store, "character.wren", "scene.nowhere");
    CHECK_EQ(lines.size(), 4u);
    if (lines.size() == 4) CHECK(same(lines[3], "Marcus", "character.marcus", "attitude", "0"));
    lines = status_lines(game, store, "character.nobody", "scene.court");
    CHECK_EQ(lines.size(), 3u);
    if (lines.size() == 3) CHECK(same(lines[0], "Night", "chronicle.main", "night", "1"));

    // No status lines, no lines.
    Game none = game;
    none.status.clear();
    CHECK(status_lines(none, store, "character.wren", "scene.court").empty());
}

// Each kind of value turned to text, on a small game built here.
void test_text() {
    Game game;
    KindSchema kind;
    kind.kind = "thing";
    const auto declare = [&kind](const char* name, ValueKind k, ValueKind items = ValueKind::Text) {
        ValueDecl decl;
        decl.name = name;
        decl.kind = k;
        if (k == ValueKind::List) decl.items = items;
        kind.values.emplace(name, decl);
        kind.order.push_back(name);
    };
    declare("count", ValueKind::Integer);
    declare("debt", ValueKind::Integer);
    declare("awake", ValueKind::Boolean);
    declare("asleep", ValueKind::Boolean);
    declare("motto", ValueKind::Text);
    declare("blank", ValueKind::Text);
    declare("home", ValueKind::Reference);
    declare("words", ValueKind::List, ValueKind::Text);
    declare("none", ValueKind::List, ValueKind::Text);
    declare("rolls", ValueKind::List, ValueKind::Integer);
    declare("flags", ValueKind::List, ValueKind::Boolean);
    declare("known", ValueKind::List, ValueKind::Reference);
    game.schema.kinds.emplace("thing", kind);
    game.players = {"thing.one"};

    Entity one;
    one.id = "thing.one";
    one.kind = "thing";
    one.values["count"] = Value{std::int64_t{42}};
    one.values["debt"] = Value{std::int64_t{-3}};
    one.values["awake"] = Value{true};
    one.values["asleep"] = Value{false};
    one.values["motto"] = Value{std::string("Ever onward, quietly")};
    one.values["blank"] = Value{std::string("")};
    one.values["home"] = Value{Ref{"thing.one"}};
    one.values["words"] = Value{List{Value{std::string("a")}, Value{std::string("b")}}};
    one.values["none"] = Value{List{}};
    one.values["rolls"] = Value{List{Value{std::int64_t{7}}, Value{std::int64_t{-1}}, Value{std::int64_t{10}}}};
    one.values["flags"] = Value{List{Value{true}, Value{false}}};
    one.values["known"] = Value{List{Value{Ref{"thing.one"}}}};
    Store store(game.schema);
    CHECK_EQ(store.insert(one), "");

    const std::vector<std::pair<const char*, const char*>> want = {
        {"count", "42"},  {"debt", "-3"},       {"awake", "yes"},          {"asleep", "no"},
        {"motto", "Ever onward, quietly"},      {"blank", ""},             {"home", "thing.one"},
        {"words", "a, b"}, {"none", ""},         {"rolls", "7, -1, 10"},    {"flags", "yes, no"},
        {"known", "thing.one"},
    };
    for (const auto& [value, text] : want) {
        game.status.push_back(StatusDecl{value, "player", value});
    }
    // An entity's ID and `scene` too, and a value the entity does not hold.
    game.status.push_back(StatusDecl{"Here", "scene", "motto"});
    game.status.push_back(StatusDecl{"Named", "thing.one", "count"});
    game.status.push_back(StatusDecl{"Missing", "thing.one", "colour"});

    const std::vector<StatusLine> lines = status_lines(game, store, "thing.one", "thing.one");
    CHECK_EQ(lines.size(), want.size() + 2);
    if (lines.size() != want.size() + 2) return;
    for (std::size_t i = 0; i < want.size(); ++i) {
        CHECK(same(lines[i], want[i].first, "thing.one", want[i].first, want[i].second));
    }
    CHECK(same(lines[want.size()], "Here", "thing.one", "motto", "Ever onward, quietly"));
    CHECK(same(lines[want.size() + 1], "Named", "thing.one", "count", "42"));
}

}  // namespace

int main() {
    test_fixture();
    test_text();
    return test_result();
}
