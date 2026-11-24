#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/doc.hpp"
#include "engine/hash.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/value.hpp"

using namespace engine;

namespace {

Problem problem(std::string file, int line, int column, std::string message) {
    return Problem{SourcePos{std::move(file), line, column}, std::move(message)};
}

void test_problems() {
    CHECK_EQ(format_problem(problem("scenes/elysium_gate.toml", 14, 9,
                                    "unknown reference 'character.marcuss'")),
             std::string("scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'"));

    std::vector<Problem> ps = {
        problem("b.toml", 1, 1, "x"),
        problem("a.toml", 10, 1, "x"),
        problem("a.toml", 2, 7, "x"),
        problem("a.toml", 2, 3, "z"),
        problem("a.toml", 2, 3, "a"),
        problem("\xC3\xA9.toml", 1, 1, "x"),  // a byte above 0x7f sorts after every ASCII byte
        problem("B.toml", 1, 1, "x"),         // 'B' (0x42) sorts before 'a' (0x61)
    };
    sort_problems(ps);
    std::vector<std::string> got;
    for (const auto& p : ps) got.push_back(format_problem(p));
    std::vector<std::string> want = {
        "B.toml:1:1: x",  "a.toml:2:3: a", "a.toml:2:3: z", "a.toml:2:7: x",
        "a.toml:10:1: x", "b.toml:1:1: x", "\xC3\xA9.toml:1:1: x",
    };
    CHECK(got == want);
}

void test_hash() {
    CHECK_EQ(fnv1a64(""), 0xcbf29ce484222325ull);
    CHECK_EQ(fnv1a64("a"), 0xaf63dc4c8601ec8cull);
    CHECK_EQ(fnv1a64("b", fnv1a64("a")), fnv1a64("ab"));
    CHECK_EQ(to_hex16(255), std::string("00000000000000ff"));
    CHECK_EQ(to_hex16(0xcbf29ce484222325ull), std::string("cbf29ce484222325"));
}

void test_values() {
    const Value integer{std::int64_t{3}};
    const Value negative{std::int64_t{-12}};
    const Value lowest{std::numeric_limits<std::int64_t>::min()};
    const Value yes{true};
    const Value no{false};
    const Value text{std::string("a \"quoted\" text")};
    const Value slash{std::string("a\\b")};
    const Value ref{Ref{"character.marcus"}};
    const Value list{List{Value{std::int64_t{1}}, Value{std::int64_t{2}}}};
    const Value mixed{List{Value{std::string("x")}, Value{Ref{"y.z"}}, Value{true}}};
    const Value empty{List{}};

    CHECK(integer.kind() == ValueKind::Integer);
    CHECK(yes.kind() == ValueKind::Boolean);
    CHECK(text.kind() == ValueKind::Text);
    CHECK(ref.kind() == ValueKind::Reference);
    CHECK(list.kind() == ValueKind::List);

    CHECK_EQ(to_display(integer), std::string("3"));
    CHECK_EQ(to_display(negative), std::string("-12"));
    CHECK_EQ(to_display(lowest), std::string("-9223372036854775808"));
    CHECK_EQ(to_display(yes), std::string("true"));
    CHECK_EQ(to_display(no), std::string("false"));
    CHECK_EQ(to_display(text), std::string("\"a \\\"quoted\\\" text\""));
    CHECK_EQ(to_display(slash), std::string("\"a\\\\b\""));
    CHECK_EQ(to_display(ref), std::string("character.marcus"));
    CHECK_EQ(to_display(list), std::string("[1, 2]"));
    CHECK_EQ(to_display(mixed), std::string("[\"x\", y.z, true]"));
    CHECK_EQ(to_display(empty), std::string("[]"));

    const ValueKind all[] = {ValueKind::Integer, ValueKind::Boolean, ValueKind::Text,
                             ValueKind::Reference, ValueKind::List};
    for (ValueKind k : all) {
        ValueKind parsed = ValueKind::Integer;
        CHECK(parse_kind_name(kind_name(k), parsed));
        CHECK(parsed == k);
    }
    CHECK_EQ(std::string(kind_name(ValueKind::Reference)), std::string("reference"));
    ValueKind untouched = ValueKind::Boolean;
    CHECK(!parse_kind_name("float", untouched));
    CHECK(!parse_kind_name("Integer", untouched));
    CHECK(untouched == ValueKind::Boolean);
}

void test_schema() {
    Schema schema;
    KindSchema character{"character", {}};
    ValueDecl hunger;
    hunger.name = "hunger";
    hunger.max = 5;
    character.values["hunger"] = hunger;
    schema.kinds["character"] = character;

    const ValueDecl* found = schema.find("character", "hunger");
    CHECK(found != nullptr);
    if (found) CHECK(found->max == std::int64_t{5});
    CHECK(schema.find("character", "humanity") == nullptr);
    CHECK(schema.find("scene", "hunger") == nullptr);
}

void test_docs() {
    NodeTable table;
    table.keys = {"name", "start"};
    table.values = {Node{std::string("Gate"), {}, {}}, Node{std::int64_t{1}, {}, {}}};
    const Node* start = table.find("start");
    CHECK(start != nullptr);
    if (start) CHECK(std::get<std::int64_t>(start->data) == 1);
    CHECK(table.find("missing") == nullptr);

    Experience exp;
    Document root;
    root.path = "experience.toml";
    root.role = FileRole::Experience;
    Document scene;
    scene.path = "scenes/elysium_gate.toml";
    scene.kind = "scene";
    scene.id = "scene.elysium_gate";
    exp.documents = {root, scene};

    const Document* found = exp.find("scene.elysium_gate");
    CHECK(found != nullptr);
    if (found) CHECK_EQ(found->path, std::string("scenes/elysium_gate.toml"));
    CHECK(exp.find("scene.missing") == nullptr);
    CHECK(exp.find("") == nullptr);  // the experience file has an empty ID but is not an entity
}

}  // namespace

int main() {
    test_problems();
    test_hash();
    test_values();
    test_schema();
    test_docs();
    return test_result();
}
