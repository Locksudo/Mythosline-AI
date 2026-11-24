// parse_toml: TOML text into the engine's Node tree, with positions and problems.
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "check.hpp"
#include "engine/loader.hpp"

namespace {

using engine::Node;
using engine::NodeArray;
using engine::NodeTable;
using engine::Problem;
using engine::format_problem;
using engine::parse_toml;

std::string where(const engine::SourcePos& p) {
    return p.file + ':' + std::to_string(p.line) + ':' + std::to_string(p.column);
}

const Node& at(const NodeTable& t, std::string_view key) {
    static const Node missing{};
    const Node* n = t.find(key);
    CHECK(n != nullptr);
    return n ? *n : missing;
}

const NodeTable& table_of(const Node& n) {
    static const NodeTable empty{};
    CHECK(std::holds_alternative<NodeTable>(n.data));
    const auto* t = std::get_if<NodeTable>(&n.data);
    return t ? *t : empty;
}

const NodeArray& array_of(const Node& n) {
    static const NodeArray empty{};
    CHECK(std::holds_alternative<NodeArray>(n.data));
    const auto* a = std::get_if<NodeArray>(&n.data);
    return a ? *a : empty;
}

void test_positions() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml("name = \"Marcus\"\n\n  hunger = 2\n", "characters/marcus.toml", problems);
    CHECK(problems.empty());
    const Node& hunger = at(t, "hunger");
    CHECK_EQ(where(hunger.key_pos), std::string("characters/marcus.toml:3:3"));
    CHECK_EQ(where(hunger.pos), std::string("characters/marcus.toml:3:12"));
    const Node& name = at(t, "name");
    CHECK_EQ(where(name.key_pos), std::string("characters/marcus.toml:1:1"));
    CHECK_EQ(where(name.pos), std::string("characters/marcus.toml:1:8"));
}

void test_columns_count_code_points() {
    std::vector<Problem> problems;
    // "é" is two bytes but one column.
    const NodeTable t = parse_toml("\"\xC3\xA9t\xC3\xA9\" = 1\n", "f.toml", problems);
    CHECK(problems.empty());
    CHECK_EQ(where(at(t, "\xC3\xA9t\xC3\xA9").pos), std::string("f.toml:1:9"));
}

void test_scalar_types() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml(
        "i = 42\n"
        "neg = -7\n"
        "big = 9223372036854775807\n"
        "small = -9223372036854775808\n"
        "f = 1.5\n"
        "whole_float = 2.0\n"
        "yes = true\n"
        "no = false\n"
        "s = 'literal'\n"
        "multi = \"\"\"\nline one\nline two\"\"\"\n",
        "f.toml", problems);
    CHECK(problems.empty());
    CHECK(std::get<std::int64_t>(at(t, "i").data) == 42);
    CHECK(std::get<std::int64_t>(at(t, "neg").data) == -7);
    CHECK(std::get<std::int64_t>(at(t, "big").data) == std::numeric_limits<std::int64_t>::max());
    CHECK(std::get<std::int64_t>(at(t, "small").data) == std::numeric_limits<std::int64_t>::min());
    CHECK(std::get<double>(at(t, "f").data) == 1.5);
    CHECK(std::holds_alternative<double>(at(t, "whole_float").data));
    CHECK(std::get<bool>(at(t, "yes").data) == true);
    CHECK(std::get<bool>(at(t, "no").data) == false);
    CHECK_EQ(std::get<std::string>(at(t, "s").data), std::string("literal"));
    CHECK_EQ(std::get<std::string>(at(t, "multi").data), std::string("line one\nline two"));
}

void test_keys_in_file_order() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml(
        "zeta = 1\n"
        "alpha = 2\n"
        "\"quoted.key\" = 3\n"
        "mid = 4\n"
        "[b_table]\n"
        "y = 1\n"
        "x = 2\n"
        "[a_table]\n"
        "q = 1\n",
        "f.toml", problems);
    CHECK(problems.empty());
    const std::vector<std::string> expected = {"zeta", "alpha", "quoted.key", "mid", "b_table", "a_table"};
    CHECK(t.keys == expected);
    CHECK_EQ(t.values.size(), expected.size());
    const NodeTable& b = table_of(at(t, "b_table"));
    CHECK(b.keys == (std::vector<std::string>{"y", "x"}));
    // A table from a header: the key is at its name, the value at the '['.
    CHECK_EQ(where(at(t, "b_table").key_pos), std::string("f.toml:5:2"));
    CHECK_EQ(where(at(t, "b_table").pos), std::string("f.toml:5:1"));
}

void test_tables_and_arrays() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml(
        "list = [1, \"two\", 3.0]\n"
        "inline = { b = 1, a = 2 }\n"
        "dotted.inner = true\n"
        "[[items]]\n"
        "label = \"knife\"\n"
        "[[items]]\n"
        "label = \"rope\"\n",
        "f.toml", problems);
    CHECK(problems.empty());

    const NodeArray& list = array_of(at(t, "list"));
    CHECK_EQ(list.items.size(), std::size_t{3});
    if (list.items.size() == 3) {
        CHECK(std::get<std::int64_t>(list.items[0].data) == 1);
        CHECK_EQ(std::get<std::string>(list.items[1].data), std::string("two"));
        CHECK(std::get<double>(list.items[2].data) == 3.0);
        // Array elements: key_pos equals pos.
        CHECK_EQ(where(list.items[1].pos), std::string("f.toml:1:12"));
        CHECK_EQ(where(list.items[1].key_pos), where(list.items[1].pos));
    }

    const NodeTable& inl = table_of(at(t, "inline"));
    CHECK(inl.keys == (std::vector<std::string>{"b", "a"}));
    CHECK_EQ(where(at(inl, "a").key_pos), std::string("f.toml:2:19"));
    CHECK_EQ(where(at(inl, "a").pos), std::string("f.toml:2:23"));

    const NodeTable& dotted = table_of(at(t, "dotted"));
    CHECK(std::get<bool>(at(dotted, "inner").data) == true);
    CHECK_EQ(where(at(t, "dotted").key_pos), std::string("f.toml:3:1"));
    CHECK_EQ(where(at(dotted, "inner").key_pos), std::string("f.toml:3:8"));

    const NodeArray& items = array_of(at(t, "items"));
    CHECK_EQ(items.items.size(), std::size_t{2});
    if (items.items.size() == 2) {
        CHECK_EQ(std::get<std::string>(at(table_of(items.items[1]), "label").data), std::string("rope"));
        CHECK_EQ(where(items.items[1].pos), std::string("f.toml:6:1"));
    }
}

void test_syntax_error() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml("title = \"x\"\nmood = \"tense\"\nvisitors \"none\"\n", "scenes/broken.toml", problems);
    CHECK(t.keys.empty());
    CHECK(t.values.empty());
    CHECK_EQ(problems.size(), std::size_t{1});
    if (!problems.empty()) {
        CHECK_EQ(format_problem(problems[0]),
                 std::string("scenes/broken.toml:3:10: error while parsing key-value pair: expected '=', saw '\"'"));
    }
}

void test_other_errors() {
    struct Case {
        std::string_view text;
        std::string expected;
    };
    const Case cases[] = {
        {"a = 1\na = 2\n", "f.toml:2:1: error while parsing key-value pair: cannot redefine existing integer 'a'"},
        {"x = 9223372036854775808\n",
         "f.toml:1:5: error while parsing decimal integer: '9223372036854775808' is not representable as a "
         "signed 64-bit integer"},
        {"name = \"open\n",
         "f.toml:1:13: error while parsing string: unescaped control characters other than TAB (U+0009) are "
         "prohibited, saw '\\n'"},
    };
    for (const Case& c : cases) {
        std::vector<Problem> problems;
        parse_toml(c.text, "f.toml", problems);
        CHECK_EQ(problems.size(), std::size_t{1});
        if (!problems.empty()) CHECK_EQ(format_problem(problems[0]), c.expected);
    }
}

void test_problems_are_appended() {
    std::vector<Problem> problems;
    problems.push_back(Problem{{"earlier.toml", 1, 1}, "already here"});
    parse_toml("x = \n", "f.toml", problems);
    CHECK_EQ(problems.size(), std::size_t{2});
    if (problems.size() == 2) {
        CHECK_EQ(problems[0].message, std::string("already here"));
        CHECK_EQ(problems[1].pos.file, std::string("f.toml"));
    }
}

void test_dates_and_times() {
    std::vector<Problem> problems;
    const NodeTable t = parse_toml(
        "title = \"Dated\"\n"
        "when = 1979-05-27\n"
        "times = [07:32:00, 1]\n"
        "at = { day = 1979-05-27T07:32:00Z, room = \"hall\" }\n"
        "local = 1979-05-27T07:32:00\n",
        "scenes/dated.toml", problems);
    CHECK(t.keys == (std::vector<std::string>{"title", "times", "at"}));
    CHECK_EQ(array_of(at(t, "times")).items.size(), std::size_t{1});
    CHECK(table_of(at(t, "at")).keys == (std::vector<std::string>{"room"}));
    CHECK_EQ(problems.size(), std::size_t{4});
    if (problems.size() == 4) {
        CHECK_EQ(format_problem(problems[0]), std::string("scenes/dated.toml:2:8: dates and times are not supported"));
        CHECK_EQ(format_problem(problems[1]), std::string("scenes/dated.toml:3:10: dates and times are not supported"));
        CHECK_EQ(format_problem(problems[2]), std::string("scenes/dated.toml:4:14: dates and times are not supported"));
        CHECK_EQ(format_problem(problems[3]), std::string("scenes/dated.toml:5:9: dates and times are not supported"));
    }
}

void test_empty_and_comment_only() {
    std::vector<Problem> problems;
    CHECK(parse_toml("", "f.toml", problems).keys.empty());
    CHECK(parse_toml("# only a comment\n\n", "f.toml", problems).keys.empty());
    CHECK(problems.empty());
}

void test_byte_order_mark_and_crlf() {
    // The loader strips these before parsing; parse_toml accepts them anyway.
    std::vector<Problem> problems;
    const NodeTable t = parse_toml("\xEF\xBB\xBFx = 1\r\ny = 2\r\n", "f.toml", problems);
    CHECK(problems.empty());
    CHECK(t.keys == (std::vector<std::string>{"x", "y"}));
    CHECK_EQ(where(at(t, "y").pos), std::string("f.toml:2:5"));
}

}  // namespace

int main() {
    test_positions();
    test_columns_count_code_points();
    test_scalar_types();
    test_keys_in_file_order();
    test_tables_and_arrays();
    test_syntax_error();
    test_other_errors();
    test_problems_are_appended();
    test_dates_and_times();
    test_empty_and_comment_only();
    test_byte_order_mark_and_crlf();
    return test_result();
}
