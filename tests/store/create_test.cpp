// The fifth operation, Create (BRIEF-S6-01; design section 8, D-075), on a schema built in memory:
// make_create fills in defaults and gives an operation that applies; every refusal, each with its
// exact text, from make_create and from apply with an Op built by hand, in the order the first that
// applies is given; references to entities already there, and not to the entity itself; and
// transactions.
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

// person: someone made in play, with one value that has no default. promise: references and a
// list of them. scene: what a reference can name.
Schema schema() {
    Schema s;
    add_kind(s, kind_schema("person", {
                                          text("epithet"),
                                          text("pronoun", std::nullopt, T("")),
                                          integer("attitude", -3, 3, I(0)),
                                      }));
    add_kind(s, kind_schema("promise", {
                                           text("words"),
                                           decl("owed_to", ValueKind::Reference),
                                           list_of("witnesses", ValueKind::Reference, std::nullopt, L({})),
                                           decl("faded", ValueKind::Boolean, B(false)),
                                       }));
    add_kind(s, kind_schema("scene", {text("title")}));
    return s;
}

Store store() {
    Store s(schema());
    CHECK_EQ(s.insert(Entity{"scene.gate", "scene", {{"title", T("The Gate")}}}), "");
    CHECK_EQ(s.insert(Entity{"person.marcus", "person",
                             {{"attitude", I(0)}, {"epithet", T("the gatekeeper")}, {"pronoun", T("he")}}}),
             "");
    return s;
}

using Values = std::map<std::string, Value>;

// make_create must refuse with `reason`, leave `out` as it was, and change nothing.
void make_refused(const Store& s, const std::string& kind, const std::string& name, const Values& given,
                  const std::string& reason) {
    Op out = op(OpType::Set, "untouched", "untouched", I(7));
    const Op before = out;
    const std::string digest = s.digest();
    CHECK_EQ(s.make_create(kind, name, given, out), reason);
    CHECK(out == before);
    CHECK_EQ(s.digest(), digest);
}

void test_made_and_applied() {
    Store s = store();
    const std::string before = s.digest();
    Op out;
    CHECK_EQ(s.make_create("person", "vesna", {{"epithet", T("the archivist")}}, out), "");
    CHECK(out.type == OpType::Create);
    CHECK_EQ(out.entity, "person.vesna");
    CHECK_EQ(out.kind, "person");
    CHECK_EQ(out.value, "");
    CHECK(out.arg == Value{});
    // Every value the kind declares: the one given, and the defaults filled in.
    CHECK(out.values == (Values{{"attitude", I(0)}, {"epithet", T("the archivist")}, {"pronoun", T("")}}));
    CHECK(s.find("person.vesna") == nullptr);  // make_create changes nothing
    CHECK_EQ(s.digest(), before);

    CHECK_EQ(s.apply(out), "");
    const Entity* vesna = s.find("person.vesna");
    CHECK(vesna != nullptr);
    if (vesna != nullptr) {
        CHECK_EQ(vesna->id, "person.vesna");
        CHECK_EQ(vesna->kind, "person");
        CHECK(vesna->values == out.values);
    }
    CHECK(*s.get("person.vesna", "pronoun") == T(""));
    CHECK(s.ids() == (std::vector<std::string>{"person.marcus", "person.vesna", "scene.gate"}));
    CHECK(s.digest() != before);

    // A given value takes the place of its default.
    CHECK_EQ(s.make_create("person", "lucien", {{"epithet", T("the baron")}, {"attitude", I(-2)}}, out), "");
    CHECK(out.values == (Values{{"attitude", I(-2)}, {"epithet", T("the baron")}, {"pronoun", T("")}}));

    // A made entity is then an entity like any other.
    CHECK_EQ(s.apply(op(OpType::Adjust, "person.vesna", "attitude", I(2))), "");
    CHECK(*s.get("person.vesna", "attitude") == I(2));
    refused(s, op(OpType::Adjust, "person.vesna", "attitude", I(2)), "person.vesna.attitude: 4 is above the maximum 3");
}

void test_make_create_refusals() {
    const Store s = store();
    const Values epithet = {{"epithet", T("the archivist")}};
    make_refused(s, "ghost", "vesna", epithet, "ghost.vesna: no schema declares kind 'ghost'");
    make_refused(s, "ghost", "Vesna", epithet, "ghost.Vesna: no schema declares kind 'ghost'");  // kind first
    const std::string rule = "names must use lower-case letters, digits and underscores, starting with a letter: ";
    make_refused(s, "person", "Vesna", epithet, "person.Vesna: " + rule + "'Vesna'");
    make_refused(s, "person", "2nd", epithet, "person.2nd: " + rule + "'2nd'");
    make_refused(s, "person", "the-archivist", epithet, "person.the-archivist: " + rule + "'the-archivist'");
    make_refused(s, "person", "v.esna", epithet, "person.v.esna: " + rule + "'v.esna'");
    make_refused(s, "person", "", epithet, "person.: " + rule + "''");
    make_refused(s, "person", "marcus", epithet, "person.marcus: 'person.marcus' is already taken");
    make_refused(s, "person", "marcus", {{"mood", T("wary")}}, "person.marcus: 'person.marcus' is already taken");
    make_refused(s, "scene", "gate", {{"title", T("Again")}}, "scene.gate: 'scene.gate' is already taken");
    // An undeclared value, the first in name order.
    make_refused(s, "person", "vesna", {{"epithet", T("x")}, {"mood", T("wary")}, {"age", I(3)}},
                 "person.vesna: 'age' is not a value of kind 'person'");
    make_refused(s, "person", "vesna", {{"mood", T("wary")}}, "person.vesna: 'mood' is not a value of kind 'person'");
    // Missing only when there is no default.
    make_refused(s, "person", "vesna", {}, "person.vesna: missing value 'epithet'");
    make_refused(s, "promise", "oath", {{"faded", B(true)}}, "promise.oath: missing value 'owed_to'");
    // A value that breaks its declaration, the first in name order, with check_value's reason.
    make_refused(s, "person", "vesna", {{"epithet", T("x")}, {"attitude", I(4)}},
                 "person.vesna: attitude: 4 is above the maximum 3");
    make_refused(s, "person", "vesna", {{"epithet", I(3)}, {"attitude", I(-4)}},
                 "person.vesna: attitude: -4 is below the minimum -3");
    make_refused(s, "person", "vesna", {{"epithet", I(3)}}, "person.vesna: epithet: expected a text, got integer");
    make_refused(s, "promise", "oath", {{"words", T("Safe passage.")}, {"owed_to", R("person.nobody")}},
                 "promise.oath: owed_to: unknown reference 'person.nobody'");
    make_refused(s, "promise", "oath",
                 {{"words", T("Safe passage.")}, {"owed_to", R("person.marcus")}, {"witnesses", L({R("scene.gate"), I(2)})}},
                 "promise.oath: witnesses: element 2: expected a reference, got integer");
}

void test_apply_refusals() {
    Store s = store();
    const Values full = {{"attitude", I(0)}, {"epithet", T("the archivist")}, {"pronoun", T("")}};
    refused(s, create("ghost.vesna", "ghost", full), "ghost.vesna: no schema declares kind 'ghost'");
    const std::string rule = "names must use lower-case letters, digits and underscores, starting with a letter: ";
    refused(s, create("person.Vesna", "person", full), "person.Vesna: " + rule + "'Vesna'");
    refused(s, create("person.", "person", full), "person.: " + rule + "''");
    // An ID that does not begin with "<kind>.": the whole of it is named.
    refused(s, create("people.vesna", "person", full), "people.vesna: " + rule + "'people.vesna'");
    refused(s, create("vesna", "person", full), "vesna: " + rule + "'vesna'");
    refused(s, create("person.marcus", "person", full), "person.marcus: 'person.marcus' is already taken");
    Values extra = full;
    extra["mood"] = T("wary");
    extra["age"] = I(30);
    refused(s, create("person.vesna", "person", extra), "person.vesna: 'age' is not a value of kind 'person'");
    // apply fills in nothing: a value left out is missing, default or not; the first in name order.
    refused(s, create("person.vesna", "person", {{"epithet", T("the archivist")}}),
            "person.vesna: missing value 'attitude'");
    refused(s, create("person.vesna", "person", {{"epithet", T("the archivist")}, {"attitude", I(0)}}),
            "person.vesna: missing value 'pronoun'");
    // Missing is given before a value that does not fit.
    refused(s, create("person.vesna", "person", {{"epithet", I(1)}, {"attitude", I(9)}}),
            "person.vesna: missing value 'pronoun'");
    Values bad = full;
    bad["attitude"] = I(9);
    bad["epithet"] = I(1);
    refused(s, create("person.vesna", "person", bad), "person.vesna: attitude: 9 is above the maximum 3");
    bad["attitude"] = I(0);
    refused(s, create("person.vesna", "person", bad), "person.vesna: epithet: expected a text, got integer");
    CHECK_EQ(s.apply(create("person.vesna", "person", full)), "");
    CHECK(s.find("person.vesna") != nullptr);
}

void test_references() {
    Store s = store();
    Op out;
    // A made entity may refer to any entity already in the store, authored or made.
    CHECK_EQ(s.make_create("promise", "passage",
                           {{"words", T("Safe passage.")}, {"owed_to", R("person.marcus")},
                            {"witnesses", L({R("scene.gate")})}},
                           out),
             "");
    CHECK_EQ(s.apply(out), "");
    CHECK_EQ(s.make_create("promise", "favour",
                           {{"words", T("A favour.")}, {"owed_to", R("promise.passage")}}, out),
             "");
    CHECK_EQ(s.apply(out), "");
    // Not to itself, as a reference or in a list.
    make_refused(s, "promise", "loop", {{"words", T("Round.")}, {"owed_to", R("promise.loop")}},
                 "promise.loop: owed_to: unknown reference 'promise.loop'");
    make_refused(s, "promise", "loop",
                 {{"words", T("Round.")}, {"owed_to", R("person.marcus")}, {"witnesses", L({R("promise.loop")})}},
                 "promise.loop: witnesses: element 1: unknown reference 'promise.loop'");
    refused(s,
            create("promise.loop", "promise",
                   {{"faded", B(false)}, {"owed_to", R("promise.loop")}, {"witnesses", L({})}, {"words", T("Round.")}}),
            "promise.loop: owed_to: unknown reference 'promise.loop'");
}

void test_transactions() {
    Store s = store();
    const std::string before = s.digest();
    Op made;
    CHECK_EQ(s.make_create("person", "vesna", {{"epithet", T("the archivist")}}, made), "");

    // Rolled back: the entity is gone.
    s.begin();
    CHECK_EQ(s.apply(made), "");
    CHECK(s.find("person.vesna") != nullptr);
    CHECK_EQ(s.apply(op(OpType::Set, "person.vesna", "pronoun", T("she"))), "");
    s.rollback();
    CHECK(s.find("person.vesna") == nullptr);
    CHECK_EQ(s.digest(), before);
    CHECK(s.ids() == (std::vector<std::string>{"person.marcus", "scene.gate"}));

    // Committed: the Create is recorded like any other operation, in order.
    s.begin();
    CHECK_EQ(s.apply(made), "");
    const Op pronoun = op(OpType::Set, "person.vesna", "pronoun", T("she"));
    CHECK_EQ(s.apply(pronoun), "");
    refused(s, made, "person.vesna: 'person.vesna' is already taken");  // a refused one is not recorded
    const std::vector<Op> ops = s.commit();
    CHECK_EQ(ops.size(), std::size_t{2});
    if (ops.size() == 2) {
        CHECK(ops[0] == made);
        CHECK(ops[1] == pronoun);
    }
    CHECK(s.find("person.vesna") != nullptr);
    const std::string after = s.digest();
    CHECK(after != before);

    // A second create of the same ID, through either route.
    refused(s, made, "person.vesna: 'person.vesna' is already taken");
    make_refused(s, "person", "vesna", {{"epithet", T("again")}}, "person.vesna: 'person.vesna' is already taken");
    CHECK_EQ(s.digest(), after);

    // A store that replays the log reaches the same state.
    Store replay = store();
    for (const Op& o : ops) CHECK_EQ(replay.apply(o), "");
    CHECK_EQ(replay.digest(), after);
}

}  // namespace

int main() {
    test_made_and_applied();
    test_make_create_refusals();
    test_apply_refusals();
    test_references();
    test_transactions();
    return test_result();
}
