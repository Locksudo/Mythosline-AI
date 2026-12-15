// What is seen through a list stays seen (BRIEF-S6-01; design section 17, D-080): the store refuses
// a remove, or a set, that would take an entity out of a list named by its kind's `seen_through`,
// on any entity that holds such a list, a player character's or not, since the store does not know
// who plays whom. An entity of another kind may leave the same list, and the kind's entities may
// leave any other list.
#include <string>

#include "check.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "stage_six.hpp"

namespace {

using namespace engine;
using namespace store_test;

// fact names `knows` with seen_through; rumour names nothing. character and coterie both hold a
// list called `knows`, and character also `suspects`.
Schema schema() {
    Schema s;
    add_kind(s, kind_schema("character", {
                                             text("name"),
                                             list_of("knows", ValueKind::Reference, std::nullopt, L({})),
                                             list_of("suspects", ValueKind::Reference, std::nullopt, L({})),
                                         }));
    add_kind(s, kind_schema("coterie", {list_of("knows", ValueKind::Reference, std::nullopt, L({}))}));
    KindSchema fact = kind_schema("fact", {text("text")});
    fact.seen_through = "knows";
    add_kind(s, fact);
    add_kind(s, kind_schema("rumour", {text("text")}));
    return s;
}

Entity character(std::string id, std::string name, List knows, List suspects = {}) {
    return Entity{std::move(id), "character",
                  {{"knows", L(std::move(knows))}, {"name", T(std::move(name))}, {"suspects", L(std::move(suspects))}}};
}

// Wren plays; Marcus does not, but the store cannot tell them apart.
Store store() {
    Store s(schema());
    CHECK_EQ(s.insert(Entity{"fact.prince", "fact", {{"text", T("The Prince rules here.")}}}), "");
    CHECK_EQ(s.insert(Entity{"fact.debt", "fact", {{"text", T("Marcus owes the Baron.")}}}), "");
    CHECK_EQ(s.insert(Entity{"rumour.ball", "rumour", {{"text", T("A ball at midnight.")}}}), "");
    CHECK_EQ(s.insert(character("character.wren", "Wren", {R("fact.prince")}, {R("fact.debt")})), "");
    CHECK_EQ(s.insert(character("character.marcus", "Marcus", {R("fact.prince"), R("fact.debt"), R("rumour.ball")})), "");
    CHECK_EQ(s.insert(Entity{"coterie.gate", "coterie", {{"knows", L({R("fact.prince"), R("rumour.ball")})}}}), "");
    return s;
}

std::string kept(const std::string& holder, const std::string& id) {
    return holder + ".knows: '" + id + "' cannot be taken out of " + holder +
           ".knows: a player who has seen it through this list keeps it";
}

void test_remove() {
    Store s = store();
    refused(s, op(OpType::Remove, "character.wren", "knows", R("fact.prince")), kept("character.wren", "fact.prince"));
    refused(s, op(OpType::Remove, "character.marcus", "knows", R("fact.debt")), kept("character.marcus", "fact.debt"));
    refused(s, op(OpType::Remove, "coterie.gate", "knows", R("fact.prince")), kept("coterie.gate", "fact.prince"));
    // An entity of another kind leaves the same list.
    CHECK_EQ(s.apply(op(OpType::Remove, "character.marcus", "knows", R("rumour.ball"))), "");
    CHECK_EQ(s.apply(op(OpType::Remove, "coterie.gate", "knows", R("rumour.ball"))), "");
    // A fact leaves a list that seen_through does not name.
    CHECK_EQ(s.apply(op(OpType::Remove, "character.wren", "suspects", R("fact.debt"))), "");
    // Something not in the list is reported as before.
    refused(s, op(OpType::Remove, "character.wren", "knows", R("fact.debt")),
            "character.wren.knows: 'fact.debt' is not in character.wren.knows");
    // Adding stays allowed.
    CHECK_EQ(s.apply(op(OpType::Add, "character.wren", "knows", R("fact.debt"))), "");
    refused(s, op(OpType::Remove, "character.wren", "knows", R("fact.debt")), kept("character.wren", "fact.debt"));
}

void test_set() {
    Store s = store();
    refused(s, op(OpType::Set, "character.wren", "knows", L({})), kept("character.wren", "fact.prince"));
    refused(s, op(OpType::Set, "character.marcus", "knows", L({R("fact.prince"), R("rumour.ball")})),
            kept("character.marcus", "fact.debt"));
    // With two dropped, the first in the list's order is named.
    refused(s, op(OpType::Set, "character.marcus", "knows", L({R("rumour.ball")})), kept("character.marcus", "fact.prince"));
    refused(s, op(OpType::Set, "coterie.gate", "knows", L({R("rumour.ball")})), kept("coterie.gate", "fact.prince"));
    // Keeping it, in any order, and adding to it, is accepted.
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "knows", L({R("fact.prince")}))), "");
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "knows", L({R("fact.debt"), R("fact.prince")}))), "");
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "knows", L({R("fact.prince"), R("fact.debt"), R("rumour.ball")}))),
             "");
    // Dropping only an entity of another kind is accepted.
    CHECK_EQ(s.apply(op(OpType::Set, "character.marcus", "knows", L({R("fact.debt"), R("fact.prince")}))), "");
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "knows", L({R("fact.prince"), R("fact.debt")}))), "");
    // Another list is not kept.
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "suspects", L({}))), "");
    // A set that breaks the schema gives that reason first.
    refused(s, op(OpType::Set, "character.wren", "knows", L({I(1)})), "character.wren.knows: element 1: expected a reference, got integer");
}

void test_two_copies() {
    Store s = store();
    CHECK_EQ(s.apply(op(OpType::Add, "character.wren", "knows", R("fact.prince"))), "");
    CHECK(*s.get("character.wren", "knows") == L({R("fact.prince"), R("fact.prince")}));
    // A remove would leave one copy, and is still refused.
    refused(s, op(OpType::Remove, "character.wren", "knows", R("fact.prince")), kept("character.wren", "fact.prince"));
    // So is a set that holds it fewer times than the list does now.
    refused(s, op(OpType::Set, "character.wren", "knows", L({R("fact.prince")})), kept("character.wren", "fact.prince"));
    CHECK_EQ(s.apply(op(OpType::Set, "character.wren", "knows", L({R("fact.prince"), R("fact.debt"), R("fact.prince")}))),
             "");
}

}  // namespace

int main() {
    test_remove();
    test_set();
    test_two_copies();
    return test_result();
}
