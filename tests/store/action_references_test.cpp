// References to actions (BRIEF-S7-06; design section 8, D-105): with actions in the schema, a Set,
// an Add and a Create accept a reference to one, single and in a list, and refuse one that names no
// action and no entity, or a schema, in the words every unknown reference has; an action is still
// no entity; and with none in the schema, everything is as it was.
#include <map>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "stage_six.hpp"

namespace {

using namespace engine;
using namespace store_test;

using Values = std::map<std::string, Value>;

// ruling: how a rule is read, and what it is about. person: someone who knows rulings, and is shown
// them through what they know.
Schema schema(bool with_actions) {
    Schema s;
    KindSchema ruling = kind_schema("ruling", {
                                                  text("words"),
                                                  decl("rule", ValueKind::Reference),
                                                  list_of("about", ValueKind::Reference, 3, L({})),
                                              });
    ruling.seen_through = "knows";
    add_kind(s, std::move(ruling));
    add_kind(s, kind_schema("person", {list_of("knows", ValueKind::Reference, std::nullopt, L({}))}));
    if (with_actions) s.actions = {"action.check", "action.rest"};
    return s;
}

Store store(bool with_actions = true) {
    Store s(schema(with_actions));
    CHECK_EQ(s.insert(Entity{"person.marcus", "person", {{"knows", L({})}}}), "");
    CHECK_EQ(s.insert(Entity{"ruling.haste", "ruling",
                             {{"about", L({})}, {"rule", R("person.marcus")}, {"words", T("No one hurries.")}}}),
             "");
    return s;
}

void test_may_refer_to() {
    const Store s = store();
    CHECK(s.may_refer_to("person.marcus"));
    CHECK(s.may_refer_to("action.check"));
    CHECK(s.may_refer_to("action.rest"));
    CHECK(!s.may_refer_to("action.nope"));
    CHECK(!s.may_refer_to("person.nobody"));
    CHECK(!s.may_refer_to("schema.person"));
    CHECK(!s.may_refer_to("action"));
    CHECK(!s.may_refer_to(""));

    // An action is no entity: it is not found, holds nothing, and is not listed.
    CHECK(s.find("action.check") == nullptr);
    CHECK(s.get("action.check", "words") == nullptr);
    CHECK(s.ids() == (std::vector<std::string>{"person.marcus", "ruling.haste"}));
}

void test_set() {
    Store s = store();
    CHECK_EQ(s.apply(op(OpType::Set, "ruling.haste", "rule", R("action.check"))), "");
    CHECK(*s.get("ruling.haste", "rule") == R("action.check"));
    CHECK_EQ(s.apply(op(OpType::Set, "ruling.haste", "about", L({R("action.rest"), R("person.marcus")}))), "");
    CHECK(*s.get("ruling.haste", "about") == L({R("action.rest"), R("person.marcus")}));

    refused(s, op(OpType::Set, "ruling.haste", "rule", R("action.nope")),
            "ruling.haste.rule: unknown reference 'action.nope'");
    refused(s, op(OpType::Set, "ruling.haste", "rule", R("person.nobody")),
            "ruling.haste.rule: unknown reference 'person.nobody'");
    refused(s, op(OpType::Set, "ruling.haste", "rule", R("schema.ruling")),
            "ruling.haste.rule: unknown reference 'schema.ruling'");
    refused(s, op(OpType::Set, "ruling.haste", "about", L({R("action.check"), R("action.nope")})),
            "ruling.haste.about: element 2: unknown reference 'action.nope'");
    // An action's ID as a text is no reference.
    refused(s, op(OpType::Set, "ruling.haste", "rule", T("action.check")),
            "ruling.haste.rule: expected a reference, got text");
    // Nothing can be changed on an action.
    refused(s, op(OpType::Set, "action.check", "words", T("Changed.")),
            "action.check.words: unknown entity 'action.check'");
}

void test_add_and_remove() {
    Store s = store();
    CHECK_EQ(s.apply(op(OpType::Add, "ruling.haste", "about", R("action.check"))), "");
    CHECK_EQ(s.apply(op(OpType::Add, "ruling.haste", "about", R("person.marcus"))), "");
    CHECK(*s.get("ruling.haste", "about") == L({R("action.check"), R("person.marcus")}));
    refused(s, op(OpType::Add, "ruling.haste", "about", R("action.nope")),
            "ruling.haste.about: unknown reference 'action.nope'");
    refused(s, op(OpType::Add, "ruling.haste", "about", R("schema.person")),
            "ruling.haste.about: unknown reference 'schema.person'");
    CHECK_EQ(s.apply(op(OpType::Remove, "ruling.haste", "about", R("action.check"))), "");
    CHECK(*s.get("ruling.haste", "about") == L({R("person.marcus")}));

    // In a list named by a kind's seen_through, a ruling stays once it is there, since a player may
    // have seen it. An action shows nothing through the list, so it may be taken out.
    CHECK_EQ(s.apply(op(OpType::Set, "person.marcus", "knows", L({R("action.check"), R("ruling.haste")}))), "");
    CHECK_EQ(s.apply(op(OpType::Remove, "person.marcus", "knows", R("action.check"))), "");
    refused(s, op(OpType::Remove, "person.marcus", "knows", R("ruling.haste")),
            "person.marcus.knows: 'ruling.haste' cannot be taken out of person.marcus.knows: a player who has seen it "
            "through this list keeps it");
}

void test_create() {
    Store s = store();
    Op out;
    CHECK_EQ(s.make_create("ruling", "pools",
                           {{"words", T("Two traits.")},
                            {"rule", R("action.check")},
                            {"about", L({R("action.rest"), R("person.marcus")})}},
                           out),
             "");
    CHECK_EQ(s.apply(out), "");
    CHECK(*s.get("ruling.pools", "rule") == R("action.check"));
    CHECK(*s.get("ruling.pools", "about") == L({R("action.rest"), R("person.marcus")}));

    // Refused by make_create, and by apply for one read back from a save, in the same words.
    const auto both_refuse = [&s](const Values& values, const std::string& reason) {
        Op untouched;
        CHECK_EQ(s.make_create("ruling", "bad", values, untouched), reason);
        CHECK(untouched == Op{});
        refused(s, create("ruling.bad", "ruling", values), reason);
    };
    const Value words = T("A ruling.");
    both_refuse({{"words", words}, {"rule", R("action.nope")}, {"about", L({})}},
                "ruling.bad: rule: unknown reference 'action.nope'");
    both_refuse({{"words", words}, {"rule", R("schema.ruling")}, {"about", L({})}},
                "ruling.bad: rule: unknown reference 'schema.ruling'");
    both_refuse({{"words", words}, {"rule", R("person.nobody")}, {"about", L({})}},
                "ruling.bad: rule: unknown reference 'person.nobody'");
    both_refuse({{"words", words}, {"rule", R("action.check")}, {"about", L({R("action.rest"), R("action.nope")})}},
                "ruling.bad: about: element 2: unknown reference 'action.nope'");
}

// A schema made with no actions, as before stage seven: no reference may name one.
void test_without_actions() {
    Store s = store(false);
    CHECK(!s.may_refer_to("action.check"));
    CHECK(s.may_refer_to("person.marcus"));
    CHECK_EQ(s.digest(), store(true).digest());  // the actions are no part of the state
    refused(s, op(OpType::Set, "ruling.haste", "rule", R("action.check")),
            "ruling.haste.rule: unknown reference 'action.check'");
    refused(s, op(OpType::Add, "ruling.haste", "about", R("action.check")),
            "ruling.haste.about: unknown reference 'action.check'");
    refused(s,
            create("ruling.bad", "ruling",
                   {{"about", L({R("action.check")})}, {"rule", R("person.marcus")}, {"words", T("A ruling.")}}),
            "ruling.bad: about: element 1: unknown reference 'action.check'");
    CHECK_EQ(s.apply(op(OpType::Add, "ruling.haste", "about", R("person.marcus"))), "");
}

}  // namespace

int main() {
    test_may_refer_to();
    test_set();
    test_add_and_remove();
    test_create();
    test_without_actions();
    return test_result();
}
