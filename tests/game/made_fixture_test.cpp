// The fixture `made` (BRIEF-S6-01), which later briefs of stage six copy: it builds with no problem,
// and its Game holds stage six's keys as its files give them: the current scene's value, the kinds
// the Storyteller may make, index lines, pronouns and voices, a value that fades, facts seen through
// a character's knows, aliases, size limits, and each kind's values in the order its file declares
// them.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/store.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::expect_problems;
using Names = std::vector<std::string>;

void test_made() {
    const Experience exp = load_experience("fixtures/made");
    std::vector<Problem> problems;
    std::vector<Note> notes;
    const Game game = build_game(exp, problems, &notes);
    expect_problems(problems, {}, "made");
    CHECK(notes.empty());

    CHECK_EQ(game.start_scene, "scene.elysium_gate");
    CHECK(game.scene.has_value());
    if (game.scene) {
        CHECK_EQ(game.scene->of, "chronicle.main");
        CHECK_EQ(game.scene->value, "scene");
    }
    CHECK(game.players == (Names{"character.wren", "character.ash"}));
    CHECK_EQ(game.owners.at("chronicle"), "setting-agent");

    const auto& kinds = game.schema.kinds;
    Names names;
    for (const auto& [kind, schema] : kinds) names.push_back(kind);
    CHECK(names == (Names{"attribute", "character", "chronicle", "fact", "person", "promise", "scene", "skill"}));

    const KindSchema& person = kinds.at("person");
    CHECK(person.creatable);
    CHECK(person.indexed);
    CHECK_EQ(person.index, "epithet");
    CHECK_EQ(person.pronoun, "pronoun");
    CHECK_EQ(person.voice, "voice");
    CHECK_EQ(person.fade, "");
    CHECK_EQ(person.seen_through, "");
    CHECK(person.order == (Names{"epithet", "pronoun", "voice", "attitude", "notes"}));
    CHECK(person.values.at("epithet").alias);
    CHECK(!person.values.at("pronoun").alias);
    CHECK(person.values.at("notes").max_length == std::optional<std::int64_t>(80));
    CHECK(!person.values.at("epithet").max_length);
    CHECK(person.values.at("notes").audience == Audience::Storyteller);
    CHECK(person.values.at("attitude").storyteller);

    const KindSchema& promise = kinds.at("promise");
    CHECK(!promise.creatable);
    CHECK_EQ(promise.index, "words");
    CHECK_EQ(promise.fade, "faded");
    CHECK_EQ(promise.pronoun, "");
    CHECK(promise.order == (Names{"words", "owed_to", "witnesses", "faded"}));
    CHECK(promise.values.at("witnesses").max_items == std::optional<std::int64_t>(2));
    CHECK(promise.values.at("words").max_length == std::optional<std::int64_t>(120));

    const KindSchema& fact = kinds.at("fact");
    CHECK_EQ(fact.seen_through, "knows");
    CHECK(!fact.creatable);
    CHECK_EQ(fact.index, "");
    CHECK(fact.indexed);

    const KindSchema& chronicle = kinds.at("chronicle");
    CHECK(chronicle.order == (Names{"scene", "night"}));
    CHECK(chronicle.values.at("scene").kind == ValueKind::Reference);
    CHECK(chronicle.values.at("scene").storyteller);

    // The character's order is its file's, traits included, not name order.
    const KindSchema& character = kinds.at("character");
    CHECK_EQ(character.order.size(), character.values.size());
    if (!character.order.empty()) CHECK_EQ(character.order.front(), "name");
    if (!character.order.empty()) CHECK_EQ(character.order.back(), "knows");

    // The chronicle starts on the start scene, and the starting store takes every entity.
    Store store(game.schema);
    for (const Entity& e : game.entities) CHECK_EQ(store.insert(e), "");
    const Value* scene = store.get("chronicle.main", "scene");
    CHECK(scene != nullptr);
    if (scene != nullptr) CHECK(*scene == Value{Ref{"scene.elysium_gate"}});
    const Value* night = store.get("chronicle.main", "night");
    CHECK(night != nullptr);
    if (night != nullptr) CHECK(*night == Value{std::int64_t{1}});
    CHECK(store.find("scene.court") != nullptr);

    // The two new actions, with their parameters.
    CHECK(game.actions.count("action.swear") == 1);
    CHECK(game.actions.count("action.move") == 1);
    if (game.actions.count("action.swear") == 1) {
        const ActionDecl& swear = game.actions.at("action.swear");
        CHECK_EQ(swear.script, "rules/actions/swear.lua");
        CHECK(swear.audience == Audience::Everyone);
        CHECK_EQ(swear.params.size(), std::size_t{4});
    }
    if (game.actions.count("action.move") == 1) {
        const ActionDecl& move = game.actions.at("action.move");
        CHECK_EQ(move.script, "rules/actions/move.lua");
        CHECK_EQ(move.params.size(), std::size_t{1});
    }
}

}  // namespace

int main() {
    test_made();
    return test_result();
}
