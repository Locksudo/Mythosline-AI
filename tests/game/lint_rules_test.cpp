// The rule file, lint.toml (BRIEF-S5-07; design section 18, D-060): build_game reads its rules into
// Game::lint_rules and reports its problems; find_warnings gives each breach of a rule as a warning
// at its place, ending with the rule's line and its message. Experiences are built in memory from a
// small one with nothing to warn of (base()).
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::Files;
using game_test::expect_notes;
using game_test::expect_problems;
using game_test::make_experience;

// No owners table, so no entry is warned of; the player character is in `players`, Marcus in the
// scene's cast and the scene is `start`.
Files base() {
    Files f;
    f["experience.toml"] =
        "name = \"Ruled\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.wren\"]\n";
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.concept]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.hunger]\n"
        "kind = \"integer\"\n"
        "default = 1\n"
        "\n"
        "[values.knows]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.cast]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n";
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n";
    f["characters/wren.toml"] =
        "name = \"Wren\"\n"
        "concept = \"A courier\"\n"
        "knows = [\"fact.prince\"]\n";
    f["characters/marcus.toml"] =
        "name = \"Marcus\"\n"
        "concept = \"The gatekeeper\"\n";
    f["scenes/gate.toml"] =
        "title = \"The Gate\"\n"
        "cast = [\"character.marcus\", \"character.wren\"]\n";
    f["setting/facts/prince.toml"] = "text = \"The Prince rules here.\"\n";
    f["scenes/tests/gate.toml"] =
        "[[turn]]\n"
        "player = \"I wait.\"\n"
        "model = [ { text = \"You wait.\" } ]\n";
    return f;
}

struct Built {
    Game game;
    std::vector<Problem> problems;
    std::vector<Note> notes;
    std::vector<std::string> warnings;  // "<file>:<line>:<column>: <message>"
};

Built build(const Files& files) {
    Built b;
    const Experience exp = make_experience(files);
    b.game = build_game(exp, b.problems, &b.notes);
    std::set<std::string> with_problems;
    for (const Problem& p : b.problems) with_problems.insert(p.pos.file);
    for (const Warning& w : find_warnings(exp, b.game, with_problems)) {
        b.warnings.push_back(w.pos.file + ':' + std::to_string(w.pos.line) + ':' + std::to_string(w.pos.column) +
                             ": " + w.message);
    }
    return b;
}

Built with_rules(const std::string& lint) {
    Files f = base();
    f["lint.toml"] = lint;
    return build(f);
}

void expect_warnings(const Built& b, const std::vector<std::string>& expected, const char* test) {
    CHECK(b.warnings == expected);
    if (b.warnings != expected) {
        std::cerr << "  in " << test << '\n';
        for (const std::string& line : expected) std::cerr << "    expected: " << line << '\n';
        for (const std::string& line : b.warnings) std::cerr << "    got:      " << line << '\n';
    }
}

void test_none() {
    const Built b = build(base());
    expect_problems(b.problems, {}, "none");
    expect_warnings(b, {}, "none");
    CHECK(b.game.lint_rules.empty());
}

void test_breaches() {
    // Each kind of breach at its place, with the rule's line, with a message and without one. Wren
    // leaves her Hunger to the schema's default, which `require` counts as missing.
    const Built b = with_rules(
        "[[rule]]\n"                               // 1
        "files = \"characters/*.toml\"\n"          // 2
        "require = [\"knows\", \"hunger\"]\n"      // 3
        "message = \"State it.\"\n"                // 4
        "\n"                                       // 5
        "[[rule]]\n"                               // 6
        "files = \"characters/*.toml\"\n"          // 7
        "name = \"w*\"\n"                          // 8
        "\n"                                       // 9
        "  [[rule]]\n"                             // 10
        "files = \"scenes/*.toml\"\n"              // 11
        "max_length = { title = 5 }\n"             // 12
        "max_items = { cast = 1 }\n"               // 13
        "message = \"Keep a scene small.\"\n");    // 14
    expect_problems(b.problems, {}, "breaches");
    CHECK_EQ(b.game.lint_rules.size(), std::size_t{3});
    if (b.game.lint_rules.size() == 3) {
        CHECK_EQ(b.game.lint_rules[0].line, 1);
        CHECK_EQ(b.game.lint_rules[1].line, 6);
        CHECK_EQ(b.game.lint_rules[2].line, 10);
        CHECK(b.game.lint_rules[0].require == (std::vector<std::string>{"knows", "hunger"}));
        CHECK(b.game.lint_rules[1].name == std::optional<std::string>("w*"));
        CHECK_EQ(b.game.lint_rules[1].message, std::string());
        CHECK_EQ(b.game.lint_rules[2].max_length.at("title"), std::int64_t{5});
        CHECK_EQ(b.game.lint_rules[2].max_items.at("cast"), std::int64_t{1});
    }
    expect_warnings(b,
                    {
                        "characters/marcus.toml:1:1: missing 'hunger' (lint.toml:1): State it.",
                        "characters/marcus.toml:1:1: missing 'knows' (lint.toml:1): State it.",
                        "characters/marcus.toml:1:1: the name 'marcus' does not match 'w*' (lint.toml:6)",
                        "characters/wren.toml:1:1: missing 'hunger' (lint.toml:1): State it.",
                        "scenes/gate.toml:1:9: 'title' is 8 characters long, more than 5 (lint.toml:10): Keep a scene "
                        "small.",
                        "scenes/gate.toml:2:8: 'cast' has 2 items, more than 1 (lint.toml:10): Keep a scene small.",
                    },
                    "breaches");

    // At the limit is no breach; a value of another kind is not measured.
    const Built limits = with_rules(
        "[[rule]]\n"
        "files = \"scenes/*.toml\"\n"
        "max_length = { title = 8, cast = 1 }\n"
        "max_items = { cast = 2, title = 0 }\n");
    expect_problems(limits.problems, {}, "limits");
    expect_warnings(limits, {}, "limits");
}

void test_code_points() {
    // "Zoë" is three characters in four bytes, "Renée" five in six.
    Files f = base();
    f["characters/wren.toml"] =
        "name = \"Wren\"\n"
        "concept = \"Zo\xC3\xAB\"\n"
        "knows = [\"fact.prince\"]\n";
    f["characters/marcus.toml"] =
        "name = \"Marcus\"\n"
        "concept = \"Ren\xC3\xA9" "e\"\n";
    f["lint.toml"] =
        "[[rule]]\n"
        "files = \"characters/*.toml\"\n"
        "max_length = { concept = 3 }\n";
    const Built b = build(f);
    expect_problems(b.problems, {}, "code_points");
    expect_warnings(b, {"characters/marcus.toml:2:11: 'concept' is 5 characters long, more than 3 (lint.toml:1)"},
                    "code_points");
}

// The files a pattern covers, seen through a `name` no file matches: each covered file is warned.
std::vector<std::string> covered_by(const std::string& files) {
    const Built b = with_rules("[[rule]]\nfiles = \"" + files + "\"\nname = \"x\"\n");
    expect_problems(b.problems, {}, files.c_str());
    std::vector<std::string> out;
    for (const std::string& w : b.warnings) out.push_back(w.substr(0, w.find(':')));
    return out;
}

// The files whose names a `name` pattern refuses, among the characters.
std::vector<std::string> refused_by(const std::string& name) {
    const Built b = with_rules("[[rule]]\nfiles = \"characters/*.toml\"\nname = \"" + name + "\"\n");
    expect_problems(b.problems, {}, name.c_str());
    std::vector<std::string> out;
    for (const std::string& w : b.warnings) out.push_back(w.substr(0, w.find(':')));
    return out;
}

void test_patterns() {
    using V = std::vector<std::string>;
    // `*` stands for any run of characters within one name, none included, never for a '/'.
    CHECK(covered_by("setting/*.toml") == V{});
    CHECK(covered_by("setting/*/*.toml") == V{"setting/facts/prince.toml"});
    CHECK(covered_by("*/*.toml") == (V{"characters/marcus.toml", "characters/wren.toml", "scenes/gate.toml"}));
    CHECK(covered_by("characters/wren*.toml") == V{"characters/wren.toml"});
    // `?` stands for one character; anything else for itself.
    CHECK(covered_by("characters/????.toml") == V{"characters/wren.toml"});
    CHECK(covered_by("characters/marcus.toml") == V{"characters/marcus.toml"});
    CHECK(covered_by("characters/Marcus.toml") == V{});
    // Several stars in one name.
    CHECK(covered_by("*s/*a*c*.toml") == V{"characters/marcus.toml"});
    CHECK(covered_by("*/**.toml") == (V{"characters/marcus.toml", "characters/wren.toml", "scenes/gate.toml"}));
    // Rules cover entity files only: not experience.toml, lint.toml or a test case.
    CHECK(covered_by("*.toml") == V{});
    CHECK(covered_by("scenes/tests/*.toml") == V{});

    // `name` is matched against the file's name without .toml.
    CHECK(refused_by("*r*n*") == V{"characters/marcus.toml"});
    CHECK(refused_by("?ren") == V{"characters/marcus.toml"});
    CHECK(refused_by("*") == V{});
    CHECK(refused_by("wren") == V{"characters/marcus.toml"});
    CHECK(refused_by("wren.toml") == (V{"characters/marcus.toml", "characters/wren.toml"}));

    // A long name with many stars that cannot match is answered at once.
    const std::string stars(200, '*');
    CHECK(refused_by(stars + "z") == (V{"characters/marcus.toml", "characters/wren.toml"}));
}

// lint.toml with problems: exactly `expected`, and no rule applied, so the guard rule at its top,
// which Marcus breaches, gives no warning.
void expect_refused(const std::string& rest, const std::vector<std::string>& expected, const char* test) {
    const Built b = with_rules(
        "[[rule]]\n"                       // 1
        "files = \"characters/*.toml\"\n"  // 2
        "require = [\"knows\"]\n"          // 3
        "\n" +                             // 4
        rest);                             // from line 5
    expect_problems(b.problems, expected, test);
    CHECK(b.game.lint_rules.empty());
    expect_warnings(b, {}, test);
}

// The same for a whole lint.toml of its own, with no rule to apply or one that Marcus breaches.
void expect_refused_whole(const std::string& lint, const std::vector<std::string>& expected, const char* test) {
    const Built b = with_rules(lint);
    expect_problems(b.problems, expected, test);
    CHECK(b.game.lint_rules.empty());
    expect_warnings(b, {}, test);
}

void test_problems() {
    expect_refused_whole("colour = \"red\"\n\n[[rule]]\nfiles = \"characters/*.toml\"\nrequire = [\"knows\"]\n",
                         {"lint.toml:1:1: unknown key 'colour'"}, "unknown_key_top");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nname = \"x\"\nlevel = 2\n",
                   {"lint.toml:8:1: unknown key 'level' in a rule"}, "unknown_key_rule");
    expect_refused("[[rule]]\nname = \"x\"\n", {"lint.toml:5:1: missing key 'files'"}, "missing_files");
    expect_refused(
        "[[rule]]\nfiles = \"scenes/*.toml\"\nmessage = \"Why.\"\n",
        {"lint.toml:5:1: a rule must check something: give it 'require', 'name', 'max_length' or 'max_items'"},
        "nothing_to_check");

    // Each pattern that cannot be used, at the pattern.
    const std::vector<std::pair<std::string, std::string>> bad_files = {
        {"", "it is empty"},
        {"characters\\\\*.toml", "it holds '\\'; names are separated by '/'"},
        {"/characters/*.toml", "it begins or ends with '/'"},
        {"characters/", "it begins or ends with '/'"},
        {"characters//*.toml", "it holds an empty name ('//')"},
        {"./characters/*.toml", "it holds the name '.'"},
        {"characters/../scenes/*.toml", "it holds the name '..'"},
    };
    for (const auto& [pattern, reason] : bad_files) {
        std::string shown = pattern;  // as TOML reads it: "\\" is one backslash
        if (const std::size_t at = shown.find("\\\\"); at != std::string::npos) shown.replace(at, 2, "\\");
        expect_refused("[[rule]]\nfiles = \"" + pattern + "\"\nname = \"x\"\n",
                       {"lint.toml:6:9: bad pattern '" + shown + "': " + reason}, pattern.c_str());
    }
    const std::vector<std::pair<std::string, std::string>> bad_names = {
        {"", "it is empty"},
        {"m\\\\x", "it holds '\\'; names are separated by '/'"},
        {"characters/m*", "it holds '/', which no file's name does"},
        {".", "it is the name '.'"},
        {"..", "it is the name '..'"},
    };
    for (const auto& [pattern, reason] : bad_names) {
        std::string shown = pattern;
        if (const std::size_t at = shown.find("\\\\"); at != std::string::npos) shown.replace(at, 2, "\\");
        expect_refused("[[rule]]\nfiles = \"characters/*.toml\"\nname = \"" + pattern + "\"\n",
                       {"lint.toml:7:8: bad pattern '" + shown + "': " + reason}, pattern.c_str());
    }

    // A value name no schema declares, wherever it is named.
    expect_refused(
        "[[rule]]\n"
        "files = \"characters/*.toml\"\n"
        "require = [\"name\", \"clan\"]\n"
        "max_length = { clan = 10 }\n"
        "max_items = { allies = 2 }\n",
        {
            "lint.toml:7:20: no schema declares a value 'clan'",
            "lint.toml:8:16: no schema declares a value 'clan'",
            "lint.toml:9:15: no schema declares a value 'allies'",
        },
        "undeclared");

    // Values of the wrong type, worded as the builder words them.
    expect_refused("[[rule]]\nfiles = 3\nname = \"x\"\n", {"lint.toml:6:9: expected text, got integer"}, "files_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nname = [\"x\"]\n", {"lint.toml:7:8: expected text, got array"},
                   "name_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nrequire = \"title\"\n",
                   {"lint.toml:7:11: expected list, got string"}, "require_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nrequire = [\"title\", 2]\n",
                   {"lint.toml:7:21: expected text, got integer"}, "require_item_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_length = 5\n", {"lint.toml:7:1: 'max_length' must be a table"},
                   "max_length_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_items = [1]\n", {"lint.toml:7:1: 'max_items' must be a table"},
                   "max_items_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_length = { title = \"5\" }\n",
                   {"lint.toml:7:24: expected integer, got string"}, "max_length_value_type");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_length = { title = 5.5 }\n",
                   {"lint.toml:7:24: expected a whole number"}, "max_length_float");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_length = { title = 0 }\n",
                   {"lint.toml:7:24: 'title' must be at least 1, not 0"}, "max_length_zero");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nmax_items = { cast = -1 }\n",
                   {"lint.toml:7:22: 'cast' must be at least 0, not -1"}, "max_items_negative");
    expect_refused("[[rule]]\nfiles = \"scenes/*.toml\"\nname = \"x\"\nmessage = 1\n",
                   {"lint.toml:8:11: expected text, got integer"}, "message_type");
    expect_refused_whole("rule = 1\n", {"lint.toml:1:1: 'rule' must be an array of tables"}, "rule_type");
    expect_refused_whole("rule = [1, \"x\"]\n",
                         {
                             "lint.toml:1:9: 'rule' must be an array of tables",
                             "lint.toml:1:12: 'rule' must be an array of tables",
                         },
                         "rule_items_type");
    expect_refused_whole("[rule]\nfiles = \"characters/*.toml\"\nrequire = [\"knows\"]\n",
                         {"lint.toml:1:2: 'rule' must be an array of tables"}, "rule_table");

    // A syntax error: the loader's problem alone, and no rule applied.
    expect_refused("[[rule]]\nfiles = \n", {"lint.toml:6:9: error while parsing key-value pair: expected value, saw '\\n'"}, "syntax_error");
}

void test_zero_items_allowed() {
    // max_items may be 0; and a rule whose files match nothing is no problem.
    const Built b = with_rules(
        "[[rule]]\n"
        "files = \"characters/*.toml\"\n"
        "max_items = { knows = 0 }\n"
        "\n"
        "[[rule]]\n"
        "files = \"places/*.toml\"\n"
        "require = [\"title\"]\n");
    expect_problems(b.problems, {}, "zero_items");
    expect_warnings(b, {"characters/wren.toml:3:9: 'knows' has 1 items, more than 0 (lint.toml:1)"}, "zero_items");
}

void test_schema_with_problems() {
    // A value name no schema declares while a schema file has problems may be declared by what
    // could not be read: a note, not a problem, and the rule file's rules are still read. The
    // file with problems is left out, so its entities get notes of their own and no warning.
    Files f = base();
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"words\"\n";
    f["lint.toml"] =
        "[[rule]]\n"
        "files = \"characters/*.toml\"\n"
        "require = [\"clan\"]\n";
    const Built b = build(f);
    expect_problems(b.problems, {"rules/schema/fact.toml:2:8: unknown kind 'words'"}, "schema_with_problems");
    expect_notes(b.notes,
                 {
                     "lint.toml:3:12: depends on rules/schema/fact.toml",
                     "setting/facts/prince.toml:1:1: depends on rules/schema/fact.toml",
                 },
                 "schema_with_problems");
    CHECK_EQ(b.game.lint_rules.size(), std::size_t{1});
    // Both characters breach it; a breach is no file's problem, and they have none of their own.
    expect_warnings(b,
                    {
                        "characters/marcus.toml:1:1: missing 'clan' (lint.toml:1)",
                        "characters/wren.toml:1:1: missing 'clan' (lint.toml:1)",
                    },
                    "schema_with_problems");
}

}  // namespace

int main() {
    test_none();
    test_breaches();
    test_code_points();
    test_patterns();
    test_problems();
    test_zero_items_allowed();
    test_schema_with_problems();
    return test_result();
}
