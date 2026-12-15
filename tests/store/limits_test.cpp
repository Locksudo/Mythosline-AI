// Size limits (BRIEF-S6-01; design section 8, D-091 item 5): a text's max_length, counted in
// Unicode code points, and a list's max_items, in check_value and on every operation that can pass
// them: set, create and add. A limit reached is accepted; one past it is refused with the reason.
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>

#include "check.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"
#include "stage_six.hpp"

namespace {

using namespace engine;
using namespace store_test;

// `n` copies of `unit`.
std::string repeat(std::string_view unit, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < n; ++i) out += unit;
    return out;
}

const std::string e_acute = "\xC3\xA9";  // U+00E9, two bytes in UTF-8

const std::function<bool(std::string_view)> any = [](std::string_view) { return true; };

Schema schema() {
    Schema s;
    add_kind(s, kind_schema("person", {
                                          text("epithet"),
                                          text("notes", 80, T("")),
                                          list_of("names", ValueKind::Text, std::nullopt, L({})),
                                      }));
    add_kind(s, kind_schema("promise", {
                                           text("words", 120),
                                           list_of("witnesses", ValueKind::Reference, 2, L({})),
                                           list_of("sealed", ValueKind::Integer, 0, L({})),
                                       }));
    return s;
}

Store store() {
    Store s(schema());
    CHECK_EQ(s.insert(Entity{"person.marcus", "person",
                             {{"epithet", T("the gatekeeper")}, {"names", L({})}, {"notes", T("")}}}),
             "");
    CHECK_EQ(s.insert(Entity{"person.vesna", "person",
                             {{"epithet", T("the archivist")}, {"names", L({})}, {"notes", T("")}}}),
             "");
    CHECK_EQ(s.insert(Entity{"person.lucien", "person",
                             {{"epithet", T("the baron")}, {"names", L({})}, {"notes", T("")}}}),
             "");
    CHECK_EQ(s.insert(Entity{"promise.passage", "promise",
                             {{"sealed", L({})}, {"witnesses", L({R("person.marcus")})}, {"words", T("Safe passage.")}}}),
             "");
    return s;
}

void test_check_value_text() {
    ValueDecl notes = text("notes", 80);
    // 80 two-byte characters: 160 bytes, but 80 code points.
    const Value eighty = T(repeat(e_acute, 80));
    CHECK_EQ(check_value(notes, eighty, any), "");
    notes.max_length = 79;
    CHECK_EQ(check_value(notes, eighty, any), "the text is 80 characters long, above the maximum 79");
    notes.max_length = 80;
    CHECK_EQ(check_value(notes, T(repeat(e_acute, 81)), any), "the text is 81 characters long, above the maximum 80");
    CHECK_EQ(check_value(notes, T(repeat("a", 80)), any), "");
    CHECK_EQ(check_value(notes, T(repeat("a", 81)), any), "the text is 81 characters long, above the maximum 80");
    // Three- and four-byte characters count as one each, and a byte that starts no valid sequence
    // counts as one on its own.
    notes.max_length = 2;
    CHECK_EQ(check_value(notes, T("\xE2\x82\xAC\xF0\x9F\x8C\x99"), any), "");  // a euro sign and a crescent moon
    CHECK_EQ(check_value(notes, T("\xFF\xFF\xFF"), any), "the text is 3 characters long, above the maximum 2");
    notes.max_length = 1;
    CHECK_EQ(check_value(notes, T(""), any), "");
    // The limit comes after the existing checks.
    CHECK_EQ(check_value(notes, I(3), any), "expected a text, got integer");
    // Without a limit, any length.
    CHECK_EQ(check_value(text("epithet"), T(repeat(e_acute, 10000)), any), "");
}

void test_check_value_list() {
    ValueDecl witnesses = list_of("witnesses", ValueKind::Reference, 2);
    CHECK_EQ(check_value(witnesses, L({}), any), "");
    CHECK_EQ(check_value(witnesses, L({R("a.b"), R("a.c")}), any), "");
    CHECK_EQ(check_value(witnesses, L({R("a.b"), R("a.c"), R("a.d")}), any),
             "the list has 3 items, above the maximum 2");
    // An element of the wrong kind is reported first.
    CHECK_EQ(check_value(witnesses, L({R("a.b"), R("a.c"), I(1)}), any), "element 3: expected a reference, got integer");
    const ValueDecl sealed = list_of("sealed", ValueKind::Integer, 0);
    CHECK_EQ(check_value(sealed, L({}), any), "");
    CHECK_EQ(check_value(sealed, L({I(1)}), any), "the list has 1 items, above the maximum 0");
    // A list of texts has no max_length: only max_items applies to it.
    ValueDecl names = list_of("names", ValueKind::Text);
    names.max_length = 1;
    CHECK_EQ(check_value(names, L({T("long enough")}), any), "");
}

void test_set() {
    Store s = store();
    CHECK_EQ(s.apply(op(OpType::Set, "person.marcus", "notes", T(repeat(e_acute, 80)))), "");
    refused(s, op(OpType::Set, "person.marcus", "notes", T(repeat(e_acute, 81))),
            "person.marcus.notes: the text is 81 characters long, above the maximum 80");
    CHECK_EQ(s.apply(op(OpType::Set, "promise.passage", "witnesses", L({R("person.marcus"), R("person.vesna")}))), "");
    refused(s,
            op(OpType::Set, "promise.passage", "witnesses",
               L({R("person.marcus"), R("person.vesna"), R("person.lucien")})),
            "promise.passage.witnesses: the list has 3 items, above the maximum 2");
    CHECK_EQ(s.apply(op(OpType::Set, "promise.passage", "sealed", L({}))), "");
    refused(s, op(OpType::Set, "promise.passage", "sealed", L({I(1)})),
            "promise.passage.sealed: the list has 1 items, above the maximum 0");
    // Shortening is always allowed.
    CHECK_EQ(s.apply(op(OpType::Set, "promise.passage", "witnesses", L({}))), "");
}

void test_create() {
    Store s = store();
    Op out;
    CHECK_EQ(s.make_create("person", "ilse", {{"epithet", T("x")}, {"notes", T(repeat(e_acute, 80))}}, out), "");
    CHECK_EQ(s.apply(out), "");
    Op untouched;
    CHECK_EQ(s.make_create("person", "otto", {{"epithet", T("x")}, {"notes", T(repeat(e_acute, 81))}}, untouched),
             "person.otto: notes: the text is 81 characters long, above the maximum 80");
    refused(s, create("person.otto", "person", {{"epithet", T("x")}, {"names", L({})}, {"notes", T(repeat("n", 81))}}),
            "person.otto: notes: the text is 81 characters long, above the maximum 80");
    const Value two = L({R("person.marcus"), R("person.vesna")});
    const Value three = L({R("person.marcus"), R("person.vesna"), R("person.lucien")});
    CHECK_EQ(s.make_create("promise", "favour", {{"words", T("A favour.")}, {"witnesses", two}}, out), "");
    CHECK_EQ(s.apply(out), "");
    CHECK_EQ(s.make_create("promise", "boon", {{"words", T("A boon.")}, {"witnesses", three}}, untouched),
             "promise.boon: witnesses: the list has 3 items, above the maximum 2");
    refused(s, create("promise.boon", "promise", {{"sealed", L({})}, {"witnesses", three}, {"words", T("A boon.")}}),
            "promise.boon: witnesses: the list has 3 items, above the maximum 2");
    CHECK_EQ(s.make_create("promise", "boon", {{"words", T("A boon.")}, {"sealed", L({I(1)})}}, untouched),
             "promise.boon: sealed: the list has 1 items, above the maximum 0");
    CHECK_EQ(s.make_create("promise", "boon", {{"words", T(repeat("w", 121))}}, untouched),
             "promise.boon: words: the text is 121 characters long, above the maximum 120");
    CHECK_EQ(s.make_create("promise", "boon", {{"words", T(repeat("w", 120))}}, out), "");
}

void test_add() {
    Store s = store();
    // One witness to start; the second reaches the limit, the third passes it.
    CHECK_EQ(s.apply(op(OpType::Add, "promise.passage", "witnesses", R("person.vesna"))), "");
    CHECK(*s.get("promise.passage", "witnesses") == L({R("person.marcus"), R("person.vesna")}));
    refused(s, op(OpType::Add, "promise.passage", "witnesses", R("person.lucien")),
            "promise.passage.witnesses: the list would have 3 items, above the maximum 2");
    // An element of the wrong kind is still reported as before.
    refused(s, op(OpType::Add, "promise.passage", "witnesses", I(1)),
            "promise.passage.witnesses: expected a reference, got integer");
    // After a remove there is room again.
    CHECK_EQ(s.apply(op(OpType::Remove, "promise.passage", "witnesses", R("person.marcus"))), "");
    CHECK_EQ(s.apply(op(OpType::Add, "promise.passage", "witnesses", R("person.lucien"))), "");
    // max_items = 0: nothing can be added.
    refused(s, op(OpType::Add, "promise.passage", "sealed", I(1)),
            "promise.passage.sealed: the list would have 1 items, above the maximum 0");
    // A list with no limit grows as before.
    for (int i = 0; i < 50; ++i) CHECK_EQ(s.apply(op(OpType::Add, "person.marcus", "names", T("Marcus"))), "");
}

}  // namespace

int main() {
    test_check_value_text();
    test_check_value_list();
    test_set();
    test_create();
    test_add();
    return test_result();
}
