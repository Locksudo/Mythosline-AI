// build_game on the two good fixtures, a V5-flavoured one and a d20-flavoured one: no problems, and
// a Game holding the settings, schemas, actions and entities, with defaults filled in, and an empty
// Budget, since neither sets one.
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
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

Value I(std::int64_t v) { return Value{v}; }
Value B(bool v) {
    Value out;
    out.data.emplace<bool>(v);
    return out;
}
Value T(std::string v) { return Value{std::move(v)}; }
Value R(std::string id) { return Value{Ref{std::move(id)}}; }
Value L(List items) { return Value{std::move(items)}; }

std::string where(const SourcePos& p) {
    return p.file + ':' + std::to_string(p.line) + ':' + std::to_string(p.column);
}

std::vector<std::string> entity_ids(const Game& game) {
    std::vector<std::string> ids;
    for (const Entity& e : game.entities) ids.push_back(e.id);
    return ids;
}

const Entity* find_entity(const Game& game, const std::string& id) {
    for (const Entity& e : game.entities) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

// Neither fixture names an audience, so every value and every action is seen by everyone, and no
// action names an owner.
void expect_all_seen_by_everyone(const Game& game) {
    for (const auto& [kind, schema] : game.schema.kinds) {
        for (const auto& [name, decl] : schema.values) {
            CHECK(decl.audience == Audience::Everyone);
            if (decl.audience != Audience::Everyone) std::cerr << "    " << kind << "." << name << '\n';
        }
    }
    for (const auto& [id, action] : game.actions) {
        CHECK(action.audience == Audience::Everyone);
        CHECK_EQ(action.owner, "");
        for (const auto& [name, param] : action.params) CHECK(param.audience == Audience::Everyone);
    }
}

// Every entity is accepted by a Store built from the game's schema, as a session will build it.
void expect_store_accepts(const Game& game) {
    Store store(game.schema);
    for (const Entity& e : game.entities) {
        const std::string reason = store.insert(e);
        CHECK_EQ(reason, "");
    }
    CHECK_EQ(store.ids().size(), game.entities.size());
}

void expect_entity(const Game& game, const std::string& id, const std::string& kind,
                   const std::map<std::string, Value>& values) {
    const Entity* e = find_entity(game, id);
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK_EQ(e->kind, kind);
    CHECK(e->values == values);
    if (e->values != values) {
        for (const auto& [name, value] : e->values) std::cerr << "    got " << name << " = " << to_display(value) << '\n';
    }
}

void test_v5_good() {
    const Experience exp = load_experience("fixtures/v5_good");
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "v5_good");

    CHECK_EQ(game.name, "Elysium Gate");
    CHECK_EQ(game.start_scene, "scene.elysium_gate");
    CHECK_EQ(game.storyteller, "You are the Storyteller of a Vampire: The Masquerade chronicle.\n");
    CHECK_EQ(game.content_hash, exp.content_hash);
    CHECK_EQ(game.content_hash.size(), std::size_t{16});
    CHECK(game.scripts == exp.scripts);
    CHECK_EQ(game.scripts.size(), std::size_t{1});
    CHECK(game.scripts.count("rules/actions/check.lua") == 1);
    // "docs" holds only a README.md, which the loader does not read; it is still a directory of the experience.
    const std::map<std::string, std::string> owners = {
        {"characters", "characters-agent"},
        {"docs", "docs-agent"},
        {"rules", "rules-agent"},
        {"scenes", "scenes-agent"},
        {"setting", "setting-agent"},
    };
    CHECK(game.owners == owners);
    CHECK(!game.budget.context_tokens);  // no [budget]
    CHECK(!game.budget.session_tokens);
    CHECK(game.players == (std::vector<std::string>{"character.marcus"}));
    expect_all_seen_by_everyone(game);

    // One KindSchema per schema file.
    std::vector<std::string> kinds;
    for (const auto& [kind, schema] : game.schema.kinds) {
        kinds.push_back(kind);
        CHECK_EQ(schema.kind, kind);
    }
    CHECK(kinds == (std::vector<std::string>{"attribute", "character", "fact", "scene", "skill"}));
    CHECK_EQ(game.schema.kinds.at("character").values.size(), std::size_t{10});

    const ValueDecl* hunger = game.schema.find("character", "hunger");
    CHECK(hunger != nullptr);
    if (hunger != nullptr) {
        CHECK_EQ(hunger->name, "hunger");
        CHECK(hunger->kind == ValueKind::Integer);
        CHECK(hunger->min == std::optional<std::int64_t>(0));
        CHECK(hunger->max == std::optional<std::int64_t>(5));
        CHECK(hunger->default_value == std::optional<Value>(I(1)));
        CHECK(!hunger->storyteller);
        CHECK(!hunger->items);
        CHECK_EQ(where(hunger->pos), "rules/schema/character.toml:6:9");
    }
    const ValueDecl* charisma = game.schema.find("character", "attribute.charisma");
    CHECK(charisma != nullptr);
    if (charisma != nullptr) CHECK_EQ(where(charisma->pos), "rules/schema/character.toml:26:9");
    const ValueDecl* health_size = game.schema.find("character", "health_size");
    CHECK(health_size != nullptr);
    if (health_size != nullptr) {
        CHECK(health_size->min == std::optional<std::int64_t>(1));
        CHECK(!health_size->max);
        CHECK(!health_size->default_value);
    }
    const ValueDecl* attitude = game.schema.find("character", "attitude");
    CHECK(attitude != nullptr);
    if (attitude != nullptr) {
        CHECK(attitude->storyteller);
        CHECK(attitude->min == std::optional<std::int64_t>(-3));
    }
    const ValueDecl* knows = game.schema.find("character", "knows");
    CHECK(knows != nullptr);
    if (knows != nullptr) {
        CHECK(knows->kind == ValueKind::List);
        CHECK(knows->items == std::optional<ValueKind>(ValueKind::Reference));
        CHECK(knows->default_value == std::optional<Value>(L({})));
    }
    const ValueDecl* mood = game.schema.find("scene", "mood");
    CHECK(mood != nullptr);
    if (mood != nullptr) {
        CHECK(mood->kind == ValueKind::Text);
        CHECK(mood->storyteller);
        CHECK(mood->default_value == std::optional<Value>(T("calm")));
    }

    // One ActionDecl per action file, its script resolved from the action file's directory.
    CHECK_EQ(game.actions.size(), std::size_t{1});
    const auto check = game.actions.find("action.check");
    CHECK(check != game.actions.end());
    if (check != game.actions.end()) {
        const ActionDecl& a = check->second;
        CHECK_EQ(a.id, "action.check");
        CHECK_EQ(a.description, "Roll a dice pool formed from the named traits against a difficulty.");
        CHECK_EQ(a.script, "rules/actions/check.lua");
        CHECK_EQ(where(a.pos), "rules/actions/check.toml:2:1");
        CHECK_EQ(a.params.size(), std::size_t{2});
        const auto pool = a.params.find("pool");
        CHECK(pool != a.params.end());
        if (pool != a.params.end()) {
            CHECK_EQ(pool->second.name, "pool");
            CHECK(pool->second.kind == ValueKind::List);
            CHECK(pool->second.items == std::optional<ValueKind>(ValueKind::Reference));
            CHECK(!pool->second.default_value);
            CHECK(!pool->second.storyteller);
            CHECK_EQ(where(pool->second.pos), "rules/actions/check.toml:4:9");
        }
        const auto difficulty = a.params.find("difficulty");
        CHECK(difficulty != a.params.end());
        if (difficulty != a.params.end()) {
            CHECK(difficulty->second.kind == ValueKind::Integer);
            CHECK(difficulty->second.min == std::optional<std::int64_t>(1));
            CHECK(!difficulty->second.max);
        }
    }

    // Every entity but schemas and actions, sorted by ID (not by path), defaults filled in.
    CHECK(entity_ids(game) == (std::vector<std::string>{"attribute.charisma", "attribute.strength",
                                                         "character.marcus", "character.sofia", "fact.prince",
                                                         "scene.elysium_gate", "skill.persuasion"}));
    expect_entity(game, "character.marcus", "character",
                  {{"name", T("Marcus")},
                   {"hunger", I(2)},
                   {"health_size", I(7)},
                   {"health_superficial", I(1)},
                   {"health_aggravated", I(0)},
                   {"attribute.charisma", I(3)},
                   {"attribute.strength", I(1)},
                   {"skill.persuasion", I(2)},
                   {"attitude", I(0)},
                   {"knows", L({R("fact.prince")})}});
    expect_entity(game, "character.sofia", "character",
                  {{"name", T("Sofia")},
                   {"hunger", I(1)},
                   {"health_size", I(6)},
                   {"health_superficial", I(0)},
                   {"health_aggravated", I(0)},
                   {"attribute.charisma", I(1)},
                   {"attribute.strength", I(1)},
                   {"skill.persuasion", I(0)},
                   {"attitude", I(0)},
                   {"knows", L({})}});
    expect_entity(game, "scene.elysium_gate", "scene",
                  {{"title", T("The Elysium Gate")},
                   {"cast", L({R("character.marcus"), R("character.sofia")})},
                   {"mood", T("calm")}});
    expect_entity(game, "attribute.charisma", "attribute",
                  {{"label", T("Charisma")}, {"description", T("Charm, persuasion and force of personality.")}});
    expect_entity(game, "fact.prince", "fact", {{"text", T("The Prince holds court at the Elysium.")}});

    expect_store_accepts(game);
}

void test_d20_good() {
    const Experience exp = load_experience("fixtures/d20_good");
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "d20_good");

    CHECK_EQ(game.name, "The Sunken Crypt");
    CHECK_EQ(game.start_scene, "scene.crypt");
    CHECK_EQ(game.storyteller, "You are the game master of a d20 dungeon crawl.");
    CHECK_EQ(game.content_hash, exp.content_hash);
    CHECK(game.owners.empty());
    CHECK(!game.budget.context_tokens);  // no [budget]
    CHECK(!game.budget.session_tokens);
    CHECK(game.scripts == exp.scripts);
    CHECK(game.players == (std::vector<std::string>{"character.aria"}));
    expect_all_seen_by_everyone(game);

    CHECK_EQ(game.schema.kinds.size(), std::size_t{2});
    CHECK_EQ(game.schema.kinds.at("character").values.size(), std::size_t{11});
    const ValueDecl* strength = game.schema.find("character", "strength");
    CHECK(strength != nullptr);
    if (strength != nullptr) {
        CHECK(strength->min == std::optional<std::int64_t>(1));
        CHECK(strength->max == std::optional<std::int64_t>(30));
        CHECK(strength->default_value == std::optional<Value>(I(10)));
        CHECK_EQ(where(strength->pos), "rules/schema/character.toml:6:1");
    }
    const ValueDecl* lit = game.schema.find("scene", "lit");
    CHECK(lit != nullptr);
    if (lit != nullptr) {
        CHECK(lit->kind == ValueKind::Boolean);
        CHECK(lit->storyteller);
        CHECK(lit->default_value == std::optional<Value>(B(true)));
    }

    // "../scripts/attack.lua" from rules/actions is rules/scripts/attack.lua; "./rest.lua" is beside its file.
    CHECK_EQ(game.actions.size(), std::size_t{2});
    if (game.actions.count("action.attack") == 1) {
        const ActionDecl& attack = game.actions.at("action.attack");
        CHECK_EQ(attack.script, "rules/scripts/attack.lua");
        CHECK_EQ(where(attack.pos), "rules/actions/attack.toml:2:1");
        CHECK_EQ(attack.params.size(), std::size_t{2});
        if (attack.params.count("target") == 1) CHECK(attack.params.at("target").kind == ValueKind::Reference);
        if (attack.params.count("bonus") == 1) {
            CHECK(attack.params.at("bonus").min == std::optional<std::int64_t>(-5));
            CHECK(attack.params.at("bonus").max == std::optional<std::int64_t>(20));
        }
    } else {
        CHECK(game.actions.count("action.attack") == 1);
    }
    if (game.actions.count("action.rest") == 1) {
        const ActionDecl& rest = game.actions.at("action.rest");
        CHECK_EQ(rest.script, "rules/actions/rest.lua");
        CHECK_EQ(rest.description, "Take a short rest.");
        CHECK(rest.params.empty());
        CHECK_EQ(where(rest.pos), "rules/actions/rest.toml:3:1");
    } else {
        CHECK(game.actions.count("action.rest") == 1);
    }

    CHECK(entity_ids(game) == (std::vector<std::string>{"character.aria", "character.goblin", "scene.crypt"}));
    expect_entity(game, "character.aria", "character",
                  {{"name", T("Aria")},
                   {"hit_points", I(12)},
                   {"max_hit_points", I(12)},
                   {"strength", I(16)},
                   {"dexterity", I(14)},
                   {"constitution", I(10)},
                   {"intelligence", I(10)},
                   {"wisdom", I(10)},
                   {"charisma", I(10)},
                   {"conditions", L({T("inspired")})},
                   {"hostile", B(false)}});
    expect_entity(game, "character.goblin", "character",
                  {{"name", T("Goblin")},
                   {"hit_points", I(7)},
                   {"max_hit_points", I(7)},
                   {"strength", I(10)},
                   {"dexterity", I(14)},
                   {"constitution", I(10)},
                   {"intelligence", I(10)},
                   {"wisdom", I(10)},
                   {"charisma", I(10)},
                   {"conditions", L({})},
                   {"hostile", B(true)}});
    expect_entity(game, "scene.crypt", "scene",
                  {{"title", T("The Sunken Crypt")},
                   {"present", L({R("character.aria"), R("character.goblin")})},
                   {"lit", B(true)}});

    expect_store_accepts(game);
}

// build_game appends: what the caller's vector held before stays first and unchanged.
void test_appends_after_existing_problems() {
    Experience exp = load_experience("fixtures/d20_good");
    exp.problems.push_back(Problem{SourcePos{"characters/aria.toml", 1, 1}, "from the loader"});
    std::vector<Problem> problems = {Problem{SourcePos{"zzz.toml", 9, 9}, "already here"}};
    build_game(exp, problems);
    expect_problems(problems, {"zzz.toml:9:9: already here", "characters/aria.toml:1:1: from the loader"},
                    "appends_after_existing_problems");
}

}  // namespace

int main() {
    test_v5_good();
    test_d20_good();
    test_appends_after_existing_problems();
    return test_result();
}
