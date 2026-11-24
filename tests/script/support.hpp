// Shared by the script host tests (BRIEF-S1-06): a small V5-flavoured schema and store written in
// C++, value shorthands, and a loader that reports problems.
#pragma once
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace script_test {

using namespace engine;

inline Value I(std::int64_t v) { return Value{v}; }
inline Value B(bool v) { return Value{v}; }
inline Value T(std::string v) { return Value{std::move(v)}; }
inline Value R(std::string id) { return Value{Ref{std::move(id)}}; }
inline Value L(List items) { return Value{std::move(items)}; }

inline ValueDecl decl(std::string name, ValueKind kind, std::optional<std::int64_t> min = std::nullopt,
                      std::optional<std::int64_t> max = std::nullopt) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    d.min = min;
    d.max = max;
    return d;
}

inline ValueDecl list_of(std::string name, ValueKind items) {
    ValueDecl d = decl(std::move(name), ValueKind::List);
    d.items = items;
    return d;
}

// One kind, "character": two attributes and a skill rated 1..5 / 0..5, Hunger 0..5, and one value
// of every other kind.
inline Schema schema() {
    KindSchema k;
    k.kind = "character";
    for (ValueDecl d : {
             decl("attribute.strength", ValueKind::Integer, 1, 5),
             decl("attribute.dexterity", ValueKind::Integer, 1, 5),
             decl("skill.brawl", ValueKind::Integer, 0, 5),
             decl("hunger", ValueKind::Integer, 0, 5),
             decl("awake", ValueKind::Boolean),
             decl("name", ValueKind::Text),
             decl("mentor", ValueKind::Reference),
             list_of("conditions", ValueKind::Text),
             list_of("allies", ValueKind::Reference),
         }) {
        std::string name = d.name;
        k.values.emplace(std::move(name), std::move(d));
    }
    Schema s;
    s.kinds.emplace("character", std::move(k));
    return s;
}

inline Entity character(std::string id, std::int64_t strength, std::int64_t brawl, std::int64_t hunger,
                        std::string name, std::string mentor) {
    Entity e;
    e.id = std::move(id);
    e.kind = "character";
    e.values = {
        {"attribute.strength", I(strength)},
        {"attribute.dexterity", I(2)},
        {"skill.brawl", I(brawl)},
        {"hunger", I(hunger)},
        {"awake", B(false)},
        {"name", T(std::move(name))},
        {"mentor", R(std::move(mentor))},
        {"conditions", L({})},
        {"allies", L({})},
    };
    return e;
}

// character.marcus: Strength 3, Brawl 2, Hunger 2. character.lena: Strength 2, Brawl 1, Hunger 1.
inline Store make_store() {
    Store store(schema());
    CHECK_EQ(store.insert(character("character.marcus", 3, 2, 2, "Marcus", "character.lena")), "");
    CHECK_EQ(store.insert(character("character.lena", 2, 1, 1, "Lena", "character.marcus")), "");
    return store;
}

inline std::string problems_text(const std::vector<Problem>& problems) {
    std::string out;
    for (const Problem& p : problems) out += format_problem(p) + "\n";
    return out;
}

// Loads a script that must load cleanly.
inline void load_ok(ScriptHost& host, const std::string& path, const std::string& source) {
    const std::vector<Problem> problems = host.load(path, source);
    CHECK_EQ(problems_text(problems), "");
}

// Loads `source` into a fresh host and runs it with no arguments and the given dice.
inline ActionOutcome run_once(const std::string& source, Store& store, std::vector<int> dice = {}) {
    ScriptHost host;
    load_ok(host, "rules/once.lua", source);
    Dice d = Dice::from_list(std::move(dice));
    return host.run("rules/once.lua", {}, store, d);
}

}  // namespace script_test
