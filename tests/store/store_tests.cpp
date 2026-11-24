// Tests for check_value and the entity store (BRIEF-S1-03). Schemas are built here in C++:
// a small V5-flavoured one and a d20-flavoured one, to show the store needs nothing system-specific.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/hash.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

using namespace engine;

namespace {

constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t kMin = std::numeric_limits<std::int64_t>::min();

// --- Values ---------------------------------------------------------------------------------

Value I(std::int64_t v) { return Value{v}; }
Value B(bool v) { return Value{v}; }
Value T(std::string v) { return Value{std::move(v)}; }
Value R(std::string id) { return Value{Ref{std::move(id)}}; }
Value L(List items) { return Value{std::move(items)}; }

// --- Declarations ---------------------------------------------------------------------------

ValueDecl decl(std::string name, ValueKind kind) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    return d;
}

ValueDecl integer(std::string name, std::optional<std::int64_t> min = std::nullopt,
                  std::optional<std::int64_t> max = std::nullopt) {
    ValueDecl d = decl(std::move(name), ValueKind::Integer);
    d.min = min;
    d.max = max;
    return d;
}

ValueDecl list_of(std::string name, ValueKind items) {
    ValueDecl d = decl(std::move(name), ValueKind::List);
    d.items = items;
    return d;
}

KindSchema kind_schema(std::string kind, std::vector<ValueDecl> decls) {
    KindSchema k;
    k.kind = std::move(kind);
    for (auto& d : decls) {
        std::string name = d.name;
        k.values.emplace(std::move(name), std::move(d));
    }
    return k;
}

void add_kind(Schema& s, KindSchema k) {
    std::string name = k.kind;
    s.kinds.emplace(std::move(name), std::move(k));
}

// V5: Hunger is one integer 0..5; a Health tracker is three integers (size, superficial,
// aggravated). There is no tracker type.
Schema v5_schema() {
    Schema s;
    add_kind(s, kind_schema("character",
                            {
                                integer("attribute.strength", 1, 5),
                                decl("clan", ValueKind::Reference),
                                decl("concept", ValueKind::Text),
                                list_of("disciplines", ValueKind::Reference),
                                decl("frenzied", ValueKind::Boolean),
                                integer("health_aggravated", 0, 15),
                                integer("health_size", 1, 15),
                                integer("health_superficial", 0, 15),
                                integer("hunger", 0, 5),
                            }));
    add_kind(s, kind_schema("clan", {decl("bane", ValueKind::Text)}));
    add_kind(s, kind_schema("discipline", {decl("description", ValueKind::Text)}));
    return s;
}

// d20: hit points, ability scores and a list of conditions, in the same store.
Schema d20_schema() {
    Schema s;
    add_kind(s, kind_schema("creature",
                            {
                                integer("ac", 0, 40),
                                decl("alive", ValueKind::Boolean),
                                list_of("conditions", ValueKind::Text),
                                integer("hp"),
                                decl("name", ValueKind::Text),
                                decl("target", ValueKind::Reference),
                            }));
    return s;
}

Entity player() {
    return Entity{"character.player",
                  "character",
                  {
                      {"attribute.strength", I(2)},
                      {"clan", R("clan.brujah")},
                      {"concept", T("Bouncer")},
                      {"disciplines", L({})},
                      {"frenzied", B(false)},
                      {"health_aggravated", I(0)},
                      {"health_size", I(5)},
                      {"health_superficial", I(0)},
                      {"hunger", I(1)},
                  }};
}

Entity clan(std::string id) {
    return Entity{std::move(id), "clan", {{"bane", T("Violence")}}};
}

Entity discipline(std::string id) {
    return Entity{std::move(id), "discipline", {{"description", T("")}}};
}

Store v5_store() {
    Store s(v5_schema());
    CHECK_EQ(s.insert(clan("clan.brujah")), std::string());
    CHECK_EQ(s.insert(clan("clan.ventrue")), std::string());
    CHECK_EQ(s.insert(discipline("discipline.celerity")), std::string());
    CHECK_EQ(s.insert(discipline("discipline.potence")), std::string());
    CHECK_EQ(s.insert(player()), std::string());
    return s;
}

Entity creature(std::string id, std::int64_t ac, bool alive, List conditions, std::int64_t hp,
                std::string name, std::string target) {
    return Entity{std::move(id),
                  "creature",
                  {
                      {"ac", I(ac)},
                      {"alive", B(alive)},
                      {"conditions", L(std::move(conditions))},
                      {"hp", I(hp)},
                      {"name", T(std::move(name))},
                      {"target", R(std::move(target))},
                  }};
}

Entity goblin() {
    return creature("creature.goblin", 13, true, {T("prone"), T("frightened")}, -3,
                    "Grik \"the\" Small", "creature.hero");
}

Entity hero() {
    return creature("creature.hero", 18, false, {}, 27, "Ada", "creature.goblin");
}

Store d20_store() {
    Store s(d20_schema());
    CHECK_EQ(s.insert(goblin()), std::string());
    CHECK_EQ(s.insert(hero()), std::string());
    return s;
}

Op op(OpType type, std::string entity, std::string value, Value arg) {
    return Op{type, std::move(entity), std::move(value), std::move(arg)};
}

// Applies an operation that must be refused with `reason`, and checks it changed nothing.
void refused(Store& s, const Op& o, const std::string& reason) {
    const std::string before = s.digest();
    const Entity* e = s.find(o.entity);
    const std::optional<Entity> copy = e ? std::optional<Entity>(*e) : std::nullopt;
    const std::vector<std::string> ids = s.ids();
    CHECK_EQ(s.apply(o), reason);
    CHECK_EQ(s.digest(), before);
    CHECK(s.ids() == ids);
    if (copy) {
        CHECK(s.find(o.entity) != nullptr);
        if (s.find(o.entity) != nullptr) CHECK(*s.find(o.entity) == *copy);
    }
}

// --- check_value ----------------------------------------------------------------------------

void test_check_value_integer() {
    const auto none = [](std::string_view) { return false; };
    const ValueDecl hunger = integer("hunger", 0, 5);
    const ValueDecl strength = integer("attribute.strength", 1, 5);
    CHECK_EQ(check_value(strength, I(1), none), std::string());
    CHECK_EQ(check_value(strength, I(3), none), std::string());
    CHECK_EQ(check_value(strength, I(5), none), std::string());
    CHECK_EQ(check_value(strength, I(0), none), std::string("0 is below the minimum 1"));
    CHECK_EQ(check_value(strength, I(6), none), std::string("6 is above the maximum 5"));
    CHECK_EQ(check_value(hunger, I(-1), none), std::string("-1 is below the minimum 0"));
    CHECK_EQ(check_value(strength, I(kMin), none),
             std::string("-9223372036854775808 is below the minimum 1"));

    const ValueDecl only_min = integer("xp", 0);
    CHECK_EQ(check_value(only_min, I(kMax), none), std::string());
    CHECK_EQ(check_value(only_min, I(-5), none), std::string("-5 is below the minimum 0"));
    const ValueDecl only_max = integer("debt", std::nullopt, 10);
    CHECK_EQ(check_value(only_max, I(kMin), none), std::string());
    CHECK_EQ(check_value(only_max, I(11), none), std::string("11 is above the maximum 10"));
    const ValueDecl unbounded = integer("hp");
    CHECK_EQ(check_value(unbounded, I(kMin), none), std::string());
    CHECK_EQ(check_value(unbounded, I(kMax), none), std::string());
}

void test_check_value_kinds() {
    const auto all = [](std::string_view) { return true; };
    const ValueDecl i = integer("hunger", 0, 5);
    const ValueDecl b = decl("frenzied", ValueKind::Boolean);
    const ValueDecl t = decl("concept", ValueKind::Text);
    const ValueDecl r = decl("clan", ValueKind::Reference);
    const ValueDecl l = list_of("disciplines", ValueKind::Reference);

    CHECK_EQ(check_value(b, B(true), all), std::string());
    CHECK_EQ(check_value(b, B(false), all), std::string());
    CHECK_EQ(check_value(t, T(""), all), std::string());
    CHECK_EQ(check_value(t, T("a \"quoted\" text"), all), std::string());
    CHECK_EQ(check_value(r, R("clan.brujah"), all), std::string());
    CHECK_EQ(check_value(l, L({}), all), std::string());

    CHECK_EQ(check_value(i, T("3"), all), std::string("expected an integer, got text"));
    CHECK_EQ(check_value(i, B(true), all), std::string("expected an integer, got boolean"));
    CHECK_EQ(check_value(b, I(1), all), std::string("expected a boolean, got integer"));
    CHECK_EQ(check_value(t, B(true), all), std::string("expected a text, got boolean"));
    CHECK_EQ(check_value(t, R("clan.brujah"), all), std::string("expected a text, got reference"));
    CHECK_EQ(check_value(r, T("clan.brujah"), all), std::string("expected a reference, got text"));
    CHECK_EQ(check_value(l, R("discipline.potence"), all),
             std::string("expected a list, got reference"));
    CHECK_EQ(check_value(i, L({I(3)}), all), std::string("expected an integer, got list"));
}

void test_check_value_references() {
    const std::set<std::string, std::less<>> known = {"clan.brujah", "discipline.potence",
                                                      "discipline.celerity"};
    std::vector<std::string> asked;
    const auto exists = [&](std::string_view id) {
        asked.emplace_back(id);
        return known.find(id) != known.end();
    };
    const ValueDecl r = decl("clan", ValueKind::Reference);
    CHECK_EQ(check_value(r, R("clan.brujah"), exists), std::string());
    CHECK_EQ(check_value(r, R("clan.nope"), exists), std::string("unknown reference 'clan.nope'"));
    CHECK(asked == (std::vector<std::string>{"clan.brujah", "clan.nope"}));

    // Values that are not references never consult `exists`.
    asked.clear();
    CHECK_EQ(check_value(decl("concept", ValueKind::Text), T("clan.nope"), exists), std::string());
    CHECK_EQ(check_value(list_of("convictions", ValueKind::Text), L({T("clan.nope")}), exists),
             std::string());
    CHECK(asked.empty());
}

void test_check_value_lists() {
    const std::set<std::string, std::less<>> known = {"discipline.potence", "discipline.celerity"};
    const auto exists = [&](std::string_view id) { return known.find(id) != known.end(); };
    const ValueDecl refs = list_of("disciplines", ValueKind::Reference);
    const ValueDecl ints = list_of("rolls", ValueKind::Integer);
    const ValueDecl texts = list_of("conditions", ValueKind::Text);
    const ValueDecl bools = list_of("flags", ValueKind::Boolean);

    CHECK_EQ(check_value(refs, L({R("discipline.potence"), R("discipline.celerity")}), exists),
             std::string());
    CHECK_EQ(check_value(ints, L({I(1), I(-2), I(kMax)}), exists), std::string());
    CHECK_EQ(check_value(texts, L({T("prone"), T("prone")}), exists), std::string());
    CHECK_EQ(check_value(bools, L({B(true), B(false)}), exists), std::string());

    CHECK_EQ(check_value(refs, L({R("discipline.potence"), T("discipline.celerity")}), exists),
             std::string("element 2: expected a reference, got text"));
    CHECK_EQ(check_value(refs, L({R("discipline.potence"), R("discipline.nope")}), exists),
             std::string("element 2: unknown reference 'discipline.nope'"));
    CHECK_EQ(check_value(refs, L({R("discipline.nope"), T("x")}), exists),
             std::string("element 1: unknown reference 'discipline.nope'"));
    CHECK_EQ(check_value(ints, L({I(1), I(2), T("3")}), exists),
             std::string("element 3: expected an integer, got text"));
    CHECK_EQ(check_value(texts, L({B(true)}), exists),
             std::string("element 1: expected a text, got boolean"));
    CHECK_EQ(check_value(bools, L({B(true), I(0)}), exists),
             std::string("element 2: expected a boolean, got integer"));

    // A list never holds a list.
    CHECK_EQ(check_value(ints, L({I(1), L({I(2)})}), exists),
             std::string("element 2: expected an integer, got list"));
    const ValueDecl untyped = decl("anything", ValueKind::List);  // no `items`
    CHECK_EQ(check_value(untyped, L({I(1), T("a")}), exists), std::string());
    CHECK_EQ(check_value(untyped, L({I(1), L({})}), exists),
             std::string("element 2: a list cannot contain a list"));
    CHECK_EQ(check_value(untyped, L({R("discipline.nope")}), exists),
             std::string("element 1: unknown reference 'discipline.nope'"));
}

// --- insert, find, get, ids -----------------------------------------------------------------

void test_insert() {
    Store s = v5_store();
    CHECK(s.find("character.player") != nullptr);
    if (const Entity* e = s.find("character.player")) CHECK(*e == player());
    CHECK(s.get("character.player", "hunger") != nullptr);
    if (const Value* v = s.get("character.player", "hunger")) CHECK(*v == I(1));
    CHECK_EQ(s.schema().kinds.size(), std::size_t{3});

    const std::string before = s.digest();
    const std::vector<std::string> ids = s.ids();

    CHECK_EQ(s.insert(Entity{"ghost.casper", "ghost", {}}), std::string("no schema for kind 'ghost'"));
    CHECK_EQ(s.insert(player()), std::string("duplicate entity 'character.player'"));
    CHECK_EQ(s.insert(Entity{"character.player", "clan", {{"bane", T("x")}}}),
             std::string("duplicate entity 'character.player'"));

    Entity missing = player();
    missing.id = "character.missing";
    missing.values.erase("hunger");
    CHECK_EQ(s.insert(missing), std::string("missing value 'hunger'"));

    Entity extra = player();
    extra.id = "character.extra";
    extra.values["blood"] = I(3);
    CHECK_EQ(s.insert(extra), std::string("'blood' is not a value of kind 'character'"));

    Entity too_hungry = player();
    too_hungry.id = "character.hungry";
    too_hungry.values["hunger"] = I(6);
    CHECK_EQ(s.insert(too_hungry), std::string("hunger: 6 is above the maximum 5"));

    Entity weak = player();
    weak.id = "character.weak";
    weak.values["attribute.strength"] = I(0);
    CHECK_EQ(s.insert(weak), std::string("attribute.strength: 0 is below the minimum 1"));

    Entity wrong_kind = player();
    wrong_kind.id = "character.wrong";
    wrong_kind.values["concept"] = I(7);
    CHECK_EQ(s.insert(wrong_kind), std::string("concept: expected a text, got integer"));

    Entity bad_element = player();
    bad_element.id = "character.bad";
    bad_element.values["disciplines"] = L({R("discipline.potence"), T("discipline.celerity")});
    CHECK_EQ(s.insert(bad_element), std::string("disciplines: element 2: expected a reference, got text"));

    // Nothing refused reached the store.
    CHECK_EQ(s.digest(), before);
    CHECK(s.ids() == ids);
    CHECK(s.find("character.missing") == nullptr);
    CHECK(s.find("character.hungry") == nullptr);

    // References are not checked on insert: entities arrive one at a time.
    Entity early = player();
    early.id = "character.early";
    early.values["clan"] = R("clan.not_loaded_yet");
    early.values["disciplines"] = L({R("discipline.not_loaded_yet")});
    CHECK_EQ(s.insert(early), std::string());
    CHECK(s.find("character.early") != nullptr);
}

void test_find_get_ids() {
    Store s(v5_schema());
    CHECK(s.ids().empty());
    CHECK(s.find("clan.brujah") == nullptr);
    CHECK_EQ(s.insert(clan("clan.ventrue")), std::string());
    CHECK_EQ(s.insert(player()), std::string());
    CHECK_EQ(s.insert(clan("clan.brujah")), std::string());
    CHECK_EQ(s.insert(clan("clan.Malkavian")), std::string());  // 'M' (0x4d) sorts before 'b' (0x62)
    CHECK(s.ids() == (std::vector<std::string>{"character.player", "clan.Malkavian", "clan.brujah",
                                               "clan.ventrue"}));

    CHECK(s.find("clan.nope") == nullptr);
    CHECK(s.get("clan.nope", "bane") == nullptr);
    CHECK(s.get("clan.brujah", "hunger") == nullptr);
    CHECK(s.get("character.player", "bane") == nullptr);
    CHECK(s.get("clan.brujah", "bane") != nullptr);
    if (const Value* v = s.get("clan.brujah", "bane")) CHECK(*v == T("Violence"));
    const std::string id = "character.player";
    CHECK(s.find(std::string_view(id).substr(0, 16)) != nullptr);
    CHECK(s.find(std::string_view(id).substr(0, 15)) == nullptr);
}

// --- apply ----------------------------------------------------------------------------------

void test_apply_set() {
    Store s = v5_store();
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "hunger", I(3))), std::string());
    CHECK(*s.get("character.player", "hunger") == I(3));
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "frenzied", B(true))), std::string());
    CHECK(*s.get("character.player", "frenzied") == B(true));
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "concept", T("Former boxer"))), std::string());
    CHECK(*s.get("character.player", "concept") == T("Former boxer"));
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "clan", R("clan.ventrue"))), std::string());
    CHECK(*s.get("character.player", "clan") == R("clan.ventrue"));
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "disciplines",
                        L({R("discipline.potence"), R("discipline.celerity")}))),
             std::string());
    CHECK(*s.get("character.player", "disciplines") ==
          L({R("discipline.potence"), R("discipline.celerity")}));

    refused(s, op(OpType::Set, "character.player", "hunger", I(6)),
            "character.player.hunger: 6 is above the maximum 5");
    refused(s, op(OpType::Set, "character.player", "hunger", I(-1)),
            "character.player.hunger: -1 is below the minimum 0");
    refused(s, op(OpType::Set, "character.player", "hunger", T("2")),
            "character.player.hunger: expected an integer, got text");
    refused(s, op(OpType::Set, "character.player", "frenzied", I(1)),
            "character.player.frenzied: expected a boolean, got integer");
    refused(s, op(OpType::Set, "character.player", "clan", R("clan.nope")),
            "character.player.clan: unknown reference 'clan.nope'");
    refused(s, op(OpType::Set, "character.player", "clan", T("clan.brujah")),
            "character.player.clan: expected a reference, got text");
    refused(s, op(OpType::Set, "character.player", "disciplines",
                  L({R("discipline.potence"), R("discipline.nope")})),
            "character.player.disciplines: element 2: unknown reference 'discipline.nope'");
    refused(s, op(OpType::Set, "character.player", "disciplines", R("discipline.potence")),
            "character.player.disciplines: expected a list, got reference");
}

void test_apply_unknown() {
    Store s = v5_store();
    refused(s, op(OpType::Set, "character.nobody", "hunger", I(1)),
            "character.nobody.hunger: unknown entity 'character.nobody'");
    refused(s, op(OpType::Adjust, "character.nobody", "hunger", I(1)),
            "character.nobody.hunger: unknown entity 'character.nobody'");
    refused(s, op(OpType::Set, "character.player", "blood", I(1)),
            "character.player.blood: 'blood' is not a value of 'character.player'");
    refused(s, op(OpType::Remove, "character.player", "blood", I(1)),
            "character.player.blood: 'blood' is not a value of 'character.player'");
    // Declared for another kind, not for this entity's kind.
    refused(s, op(OpType::Set, "character.player", "bane", T("x")),
            "character.player.bane: 'bane' is not a value of 'character.player'");
}

void test_apply_adjust() {
    Store s = v5_store();
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "hunger", I(2))), std::string());
    CHECK(*s.get("character.player", "hunger") == I(3));
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "hunger", I(-3))), std::string());
    CHECK(*s.get("character.player", "hunger") == I(0));
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "hunger", I(0))), std::string());
    CHECK(*s.get("character.player", "hunger") == I(0));
    refused(s, op(OpType::Adjust, "character.player", "hunger", I(-1)),
            "character.player.hunger: -1 is below the minimum 0");
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "hunger", I(5))), std::string());
    refused(s, op(OpType::Adjust, "character.player", "hunger", I(1)),
            "character.player.hunger: 6 is above the maximum 5");

    // Two kinds of damage on a Health tracker: three integers, no tracker type.
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "health_superficial", I(3))), std::string());
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "health_aggravated", I(1))), std::string());
    CHECK(*s.get("character.player", "health_superficial") == I(3));
    CHECK(*s.get("character.player", "health_aggravated") == I(1));

    refused(s, op(OpType::Adjust, "character.player", "concept", I(1)),
            "character.player.concept: cannot adjust 'concept': it is not an integer");
    refused(s, op(OpType::Adjust, "character.player", "frenzied", I(1)),
            "character.player.frenzied: cannot adjust 'frenzied': it is not an integer");
    refused(s, op(OpType::Adjust, "character.player", "disciplines", I(1)),
            "character.player.disciplines: cannot adjust 'disciplines': it is not an integer");
    refused(s, op(OpType::Adjust, "character.player", "hunger", T("1")),
            "character.player.hunger: expected an integer amount, got text");
    refused(s, op(OpType::Adjust, "character.player", "hunger", B(true)),
            "character.player.hunger: expected an integer amount, got boolean");
}

void test_apply_adjust_overflow() {
    Store s = d20_store();
    CHECK_EQ(s.apply(op(OpType::Set, "creature.hero", "hp", I(kMax - 1))), std::string());
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(1))), std::string());
    CHECK(*s.get("creature.hero", "hp") == I(kMax));
    refused(s, op(OpType::Adjust, "creature.hero", "hp", I(1)),
            "creature.hero.hp: adjusting 9223372036854775807 by 1 overflows a 64-bit integer");
    refused(s, op(OpType::Adjust, "creature.hero", "hp", I(kMax)),
            "creature.hero.hp: adjusting 9223372036854775807 by 9223372036854775807 overflows a 64-bit integer");
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(kMin))), std::string());
    CHECK(*s.get("creature.hero", "hp") == I(-1));
    refused(s, op(OpType::Adjust, "creature.hero", "hp", I(kMin)),
            "creature.hero.hp: adjusting -1 by -9223372036854775808 overflows a 64-bit integer");

    CHECK_EQ(s.apply(op(OpType::Set, "creature.hero", "hp", I(kMin + 1))), std::string());
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(-1))), std::string());
    CHECK(*s.get("creature.hero", "hp") == I(kMin));
    refused(s, op(OpType::Adjust, "creature.hero", "hp", I(-1)),
            "creature.hero.hp: adjusting -9223372036854775808 by -1 overflows a 64-bit integer");
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(kMax))), std::string());
    CHECK(*s.get("creature.hero", "hp") == I(-1));

    // A bounded value still overflows before its range is checked.
    CHECK_EQ(s.apply(op(OpType::Set, "creature.hero", "ac", I(40))), std::string());
    refused(s, op(OpType::Adjust, "creature.hero", "ac", I(kMax)),
            "creature.hero.ac: adjusting 40 by 9223372036854775807 overflows a 64-bit integer");
    refused(s, op(OpType::Adjust, "creature.hero", "ac", I(1)),
            "creature.hero.ac: 41 is above the maximum 40");
}

void test_apply_add() {
    Store s = v5_store();
    CHECK_EQ(s.apply(op(OpType::Add, "character.player", "disciplines", R("discipline.potence"))),
             std::string());
    CHECK_EQ(s.apply(op(OpType::Add, "character.player", "disciplines", R("discipline.celerity"))),
             std::string());
    CHECK(*s.get("character.player", "disciplines") ==
          L({R("discipline.potence"), R("discipline.celerity")}));
    // Lists may hold the same element twice.
    CHECK_EQ(s.apply(op(OpType::Add, "character.player", "disciplines", R("discipline.potence"))),
             std::string());
    CHECK(*s.get("character.player", "disciplines") ==
          L({R("discipline.potence"), R("discipline.celerity"), R("discipline.potence")}));

    refused(s, op(OpType::Add, "character.player", "disciplines", R("discipline.nope")),
            "character.player.disciplines: unknown reference 'discipline.nope'");
    refused(s, op(OpType::Add, "character.player", "disciplines", T("discipline.potence")),
            "character.player.disciplines: expected a reference, got text");
    refused(s, op(OpType::Add, "character.player", "disciplines", L({R("discipline.potence")})),
            "character.player.disciplines: expected a reference, got list");
    refused(s, op(OpType::Add, "character.player", "hunger", I(1)),
            "character.player.hunger: cannot add to 'hunger': it is not a list");
    refused(s, op(OpType::Add, "character.player", "clan", R("clan.brujah")),
            "character.player.clan: cannot add to 'clan': it is not a list");

    Store d = d20_store();
    CHECK_EQ(d.apply(op(OpType::Add, "creature.hero", "conditions", T("blinded"))), std::string());
    CHECK(*d.get("creature.hero", "conditions") == L({T("blinded")}));
    refused(d, op(OpType::Add, "creature.hero", "conditions", I(1)),
            "creature.hero.conditions: expected a text, got integer");
}

void test_apply_remove() {
    Store s = d20_store();
    CHECK_EQ(s.apply(op(OpType::Add, "creature.goblin", "conditions", T("prone"))), std::string());
    CHECK(*s.get("creature.goblin", "conditions") == L({T("prone"), T("frightened"), T("prone")}));
    // Only the first equal element goes.
    CHECK_EQ(s.apply(op(OpType::Remove, "creature.goblin", "conditions", T("prone"))), std::string());
    CHECK(*s.get("creature.goblin", "conditions") == L({T("frightened"), T("prone")}));
    CHECK_EQ(s.apply(op(OpType::Remove, "creature.goblin", "conditions", T("prone"))), std::string());
    CHECK(*s.get("creature.goblin", "conditions") == L({T("frightened")}));

    refused(s, op(OpType::Remove, "creature.goblin", "conditions", T("grappled")),
            "creature.goblin.conditions: '\"grappled\"' is not in creature.goblin.conditions");
    refused(s, op(OpType::Remove, "creature.goblin", "conditions", I(1)),
            "creature.goblin.conditions: '1' is not in creature.goblin.conditions");
    refused(s, op(OpType::Remove, "creature.goblin", "hp", I(-3)),
            "creature.goblin.hp: cannot remove from 'hp': it is not a list");
    refused(s, op(OpType::Remove, "creature.goblin", "name", T("Grik")),
            "creature.goblin.name: cannot remove from 'name': it is not a list");

    CHECK_EQ(s.apply(op(OpType::Remove, "creature.goblin", "conditions", T("frightened"))), std::string());
    CHECK(*s.get("creature.goblin", "conditions") == L({}));
    refused(s, op(OpType::Remove, "creature.goblin", "conditions", T("frightened")),
            "creature.goblin.conditions: '\"frightened\"' is not in creature.goblin.conditions");

    Store v = v5_store();
    CHECK_EQ(v.apply(op(OpType::Add, "character.player", "disciplines", R("discipline.potence"))),
             std::string());
    refused(v, op(OpType::Remove, "character.player", "disciplines", R("discipline.celerity")),
            "character.player.disciplines: 'discipline.celerity' is not in character.player.disciplines");
    CHECK_EQ(v.apply(op(OpType::Remove, "character.player", "disciplines", R("discipline.potence"))),
             std::string());
    CHECK(*v.get("character.player", "disciplines") == L({}));
}

// --- transactions ---------------------------------------------------------------------------

void test_transaction_commit() {
    Store s = v5_store();
    CHECK(!s.in_transaction());
    // Operations outside a transaction are not recorded anywhere.
    CHECK_EQ(s.apply(op(OpType::Set, "character.player", "hunger", I(2))), std::string());

    s.begin();
    CHECK(s.in_transaction());
    const std::vector<Op> ops = {
        op(OpType::Adjust, "character.player", "hunger", I(1)),
        op(OpType::Add, "character.player", "disciplines", R("discipline.potence")),
        op(OpType::Set, "character.player", "concept", T("Night-club bouncer")),
    };
    CHECK_EQ(s.apply(ops[0]), std::string());
    // A refused operation is not recorded.
    CHECK_EQ(s.apply(op(OpType::Adjust, "character.player", "hunger", I(10))),
             std::string("character.player.hunger: 13 is above the maximum 5"));
    CHECK_EQ(s.apply(ops[1]), std::string());
    CHECK_EQ(s.apply(ops[2]), std::string());
    const std::vector<Op> got = s.commit();
    CHECK(got == ops);
    CHECK_EQ(got.size(), std::size_t{3});
    CHECK(!s.in_transaction());
    CHECK(*s.get("character.player", "hunger") == I(3));
    CHECK(*s.get("character.player", "disciplines") == L({R("discipline.potence")}));
    CHECK(*s.get("character.player", "concept") == T("Night-club bouncer"));

    // A new transaction starts with nothing recorded.
    s.begin();
    CHECK(s.commit().empty());
}

void test_transaction_rollback() {
    Store s = d20_store();
    const std::string before = s.digest();
    const Entity goblin_before = *s.find("creature.goblin");
    s.begin();
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.goblin", "hp", I(-7))), std::string());
    CHECK_EQ(s.apply(op(OpType::Remove, "creature.goblin", "conditions", T("prone"))), std::string());
    CHECK_EQ(s.apply(op(OpType::Set, "creature.goblin", "alive", B(false))), std::string());
    CHECK(s.digest() != before);
    s.rollback();
    CHECK(!s.in_transaction());
    CHECK_EQ(s.digest(), before);
    CHECK(*s.find("creature.goblin") == goblin_before);

    // After a rollback, the next transaction records only its own operations.
    s.begin();
    const Op one = op(OpType::Set, "creature.hero", "ac", I(20));
    CHECK_EQ(s.apply(one), std::string());
    CHECK(s.commit() == std::vector<Op>{one});
}

void test_transaction_misuse() {
    Store s = v5_store();
    bool threw = false;
    try {
        s.commit();
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);

    threw = false;
    try {
        s.rollback();
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);

    s.begin();
    const Op one = op(OpType::Adjust, "character.player", "hunger", I(1));
    CHECK_EQ(s.apply(one), std::string());
    threw = false;
    try {
        s.begin();
    } catch (const std::logic_error&) {
        threw = true;
    }
    CHECK(threw);
    // The open transaction is untouched by the refused begin().
    CHECK(s.in_transaction());
    CHECK(s.commit() == std::vector<Op>{one});
}

// --- digest ---------------------------------------------------------------------------------

void test_digest() {
    CHECK_EQ(Store(v5_schema()).digest(), std::string("cbf29ce484222325"));

    const std::string text =
        "creature.goblin.ac = 13\n"
        "creature.goblin.alive = true\n"
        "creature.goblin.conditions = [\"prone\", \"frightened\"]\n"
        "creature.goblin.hp = -3\n"
        "creature.goblin.name = \"Grik \\\"the\\\" Small\"\n"
        "creature.goblin.target = creature.hero\n"
        "creature.hero.ac = 18\n"
        "creature.hero.alive = false\n"
        "creature.hero.conditions = []\n"
        "creature.hero.hp = 27\n"
        "creature.hero.name = \"Ada\"\n"
        "creature.hero.target = creature.goblin\n";
    Store s = d20_store();
    CHECK_EQ(s.digest(), to_hex16(fnv1a64(text)));
    // Written in by hand, so a change to the digest format is noticed on every platform.
    CHECK_EQ(s.digest(), std::string("2330a19a8c9d0e2a"));

    // Insertion order does not matter.
    Store reversed(d20_schema());
    CHECK_EQ(reversed.insert(hero()), std::string());
    CHECK_EQ(reversed.insert(goblin()), std::string());
    CHECK_EQ(reversed.digest(), std::string("2330a19a8c9d0e2a"));

    // A change moves the digest; undoing it brings it back.
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(-5))), std::string());
    CHECK(s.digest() != std::string("2330a19a8c9d0e2a"));
    CHECK_EQ(s.apply(op(OpType::Adjust, "creature.hero", "hp", I(5))), std::string());
    CHECK_EQ(s.digest(), std::string("2330a19a8c9d0e2a"));
}

}  // namespace

int main() {
    test_check_value_integer();
    test_check_value_kinds();
    test_check_value_references();
    test_check_value_lists();
    test_insert();
    test_find_get_ids();
    test_apply_set();
    test_apply_unknown();
    test_apply_adjust();
    test_apply_adjust_overflow();
    test_apply_add();
    test_apply_remove();
    test_transaction_commit();
    test_transaction_rollback();
    test_transaction_misuse();
    test_digest();
    return test_result();
}
