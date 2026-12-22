// One test per problem build_game reports, each checking the exact format_problem lines. Each test
// starts from a small good experience built in memory (base()) and changes one or two files, so it
// also checks that the one mistake gives no other problem. Positions are those of the loader's own
// parse_toml; columns count Unicode code points.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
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
using game_test::expect_problems;
using game_test::make_experience;

Files base() {
    Files f;
    f["experience.toml"] =
        "name = \"Base\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.marcus\"]\n";
    f["rules/schema/character.toml"] =
        "[values.name]\n"                 // 1
        "kind = \"text\"\n"               // 2
        "\n"                              // 3
        "[values.hunger]\n"               // 4
        "kind = \"integer\"\n"            // 5
        "min = 0\n"                       // 6
        "max = 5\n"                       // 7
        "default = 1\n"                   // 8
        "\n"                              // 9
        "[values.\"attribute.charisma\"]\n"  // 10
        "kind = \"integer\"\n"            // 11
        "min = 0\n"                       // 12
        "max = 5\n"                       // 13
        "\n"                              // 14
        "[values.knows]\n"                // 15
        "kind = \"list\"\n"               // 16
        "items = \"reference\"\n"         // 17
        "default = []\n";                 // 18
    f["rules/schema/scene.toml"] =
        "[values.title]\n"                // 1
        "kind = \"text\"\n"               // 2
        "\n"                              // 3
        "[values.cast]\n"                 // 4
        "kind = \"list\"\n"               // 5
        "items = \"reference\"\n"         // 6
        "default = []\n"                  // 7
        "\n"                              // 8
        "[values.leader]\n"               // 9
        "kind = \"reference\"\n"          // 10
        "default = \"character.marcus\"\n";  // 11
    f["rules/schema/attribute.toml"] =
        "[values.label]\n"
        "kind = \"text\"\n";
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n";
    f["rules/attributes/charisma.toml"] = "label = \"Charisma\"\n";
    f["rules/actions/check.toml"] =
        "description = \"Roll a pool against a difficulty.\"\n"  // 1
        "script = \"check.lua\"\n"        // 2
        "\n"                              // 3
        "[params.pool]\n"                 // 4
        "kind = \"list\"\n"               // 5
        "items = \"reference\"\n"         // 6
        "\n"                              // 7
        "[params.difficulty]\n"           // 8
        "kind = \"integer\"\n"            // 9
        "min = 1\n";                      // 10
    f["rules/actions/check.lua"] = "return function(args) return {} end\n";
    f["characters/marcus.toml"] =
        "name = \"Marcus\"\n"
        "\"attribute.charisma\" = 3\n";
    f["scenes/gate.toml"] =
        "title = \"The gate\"\n"
        "cast = [\"character.marcus\"]\n";
    f["setting/facts/prince.toml"] = "text = \"The Prince holds court.\"\n";
    return f;
}

Files with(Files files, const std::string& path, const std::string& text) {
    files[path] = text;
    return files;
}

// Builds `files`, checks the problems are exactly `expected`, and returns the Game built.
Game expect(const Files& files, const std::vector<std::string>& expected, const char* test) {
    const Experience exp = make_experience(files);
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    expect_problems(problems, expected, test);
    return game;
}

const std::string marcus_name = "name = \"Marcus\"\n";

// --- the base itself ------------------------------------------------------------------------

void test_base_is_good() {
    const Experience exp = make_experience(base());
    CHECK(exp.problems.empty());
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "base_is_good");
    CHECK_EQ(game.entities.size(), std::size_t{4});
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
    CHECK(game.players == (std::vector<std::string>{"character.marcus"}));
}

// --- experience.toml ------------------------------------------------------------------------

void test_experience_missing_keys() {
    expect(with(base(), "experience.toml", "[owners]\nrules = \"rules-agent\"\n"),
           {"experience.toml:1:1: missing key 'name'", "experience.toml:1:1: missing key 'players'",
            "experience.toml:1:1: missing key 'start'", "experience.toml:1:1: missing key 'storyteller'"},
           "experience_missing_keys");
}

void test_experience_unknown_key() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n"
                "version = 2\n"),
           {"experience.toml:5:1: unknown key 'version'"}, "experience_unknown_key");
}

void test_experience_wrong_types() {
    expect(with(base(), "experience.toml",
                "name = 3\n"
                "start = 5\n"
                "storyteller = [\"a\"]\n"
                "players = [\"character.marcus\"]\n"),
           {"experience.toml:1:8: expected text, got integer", "experience.toml:2:9: expected reference, got integer",
            "experience.toml:3:15: expected text, got array"},
           "experience_wrong_types");
}

void test_start_unknown_reference() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gat\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n"),
           {"experience.toml:2:9: unknown reference 'scene.gat'"}, "start_unknown_reference");
}

void test_start_not_a_scene() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"character.marcus\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n"),
           {"experience.toml:2:9: 'character.marcus' is not a scene"}, "start_not_a_scene");
}

void test_owners() {
    // "tools" holds only a script, which is enough to make it a directory of the experience.
    Files files = with(base(), "experience.toml",
                       "name = \"Base\"\n"
                       "start = \"scene.gate\"\n"
                       "storyteller = \"You are the Storyteller.\"\n"
                       "players = [\"character.marcus\"]\n"
                       "\n"
                       "[owners]\n"
                       "rules = \"rules-agent\"\n"
                       "lore = \"lore-agent\"\n"
                       "scenes = 3\n"
                       "tools = \"tools-agent\"\n"
                       "\"rules/actions\" = \"actions-agent\"\n");
    files["tools/util.lua"] = "return {}\n";
    expect(files,
           {"experience.toml:8:1: nothing named 'lore' at the top level to own",
            "experience.toml:9:10: expected text, got integer",
            "experience.toml:11:1: nothing named 'rules/actions' at the top level to own"},
           "owners");
}

void test_owners_not_a_table() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n"
                "owners = \"everyone\"\n"),
           {"experience.toml:5:1: 'owners' must be a table"}, "owners_not_a_table");
}

// --- experience.toml's players --------------------------------------------------------------

// base()'s experience.toml with `players` written as given on line 4, where every value starts at
// column 11 and its first element at column 12.
Files with_players(const std::string& players) {
    return with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = " + players + "\n");
}

// Test 1: left out, it is missing like the other keys (with them in test_experience_missing_keys);
// in a file with a syntax error nothing is reported missing.
void test_players_missing() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"),
           {"experience.toml:1:1: missing key 'players'"}, "players_missing");

    const Experience exp = make_experience(with(base(), "experience.toml", "name = \"Base\n"));
    CHECK_EQ(exp.problems.size(), std::size_t{1});  // the syntax error
    std::vector<Problem> problems;
    build_game(exp, problems);
    expect_problems(problems, game_test::formatted(exp.problems), "players_syntax_error");
}

void test_players_not_a_list() {
    const Game game = expect(with_players("\"character.marcus\""),
                             {"experience.toml:4:11: expected list, got string"}, "players_not_a_list");
    CHECK(game.players.empty());
    expect(with_players("{ id = \"character.marcus\" }"), {"experience.toml:4:11: expected list, got table"},
           "players_table");
}

void test_players_empty() {
    expect(with_players("[]"), {"experience.toml:4:11: 'players' must name at least one player character"},
           "players_empty");
}

void test_players_not_a_reference() {
    expect(with_players("[3]"), {"experience.toml:4:12: expected reference, got integer"},
           "players_not_a_reference");
}

void test_players_unknown_reference() {
    expect(with_players("[\"character.marcuss\"]"),
           {"experience.toml:4:12: unknown reference 'character.marcuss'"}, "players_unknown_reference");
}

void test_players_schema_or_action() {
    const Game game = expect(with_players("[\"schema.character\", \"action.check\"]"),
                             {"experience.toml:4:12: 'schema.character' is a schema, which no player can play",
                              "experience.toml:4:32: 'action.check' is an action, which no player can play"},
                             "players_schema_or_action");
    CHECK(game.players.empty());
}

void test_players_listed_twice() {
    const Game game = expect(with_players("[\"character.marcus\", \"character.marcus\"]"),
                             {"experience.toml:4:32: 'character.marcus' is listed twice"}, "players_listed_twice");
    CHECK(game.players == (std::vector<std::string>{"character.marcus"}));
    // A repeat is the last row checked: an element refused for anything else is not called a repeat.
    const Game refused = expect(with_players("[\"character.nobody\", \"character.nobody\", \"schema.scene\", "
                                             "\"schema.scene\"]"),
                                {"experience.toml:4:12: unknown reference 'character.nobody'",
                                 "experience.toml:4:32: unknown reference 'character.nobody'",
                                 "experience.toml:4:52: 'schema.scene' is a schema, which no player can play",
                                 "experience.toml:4:68: 'schema.scene' is a schema, which no player can play"},
                                "players_refused_twice");
    CHECK(refused.players.empty());
}

// Test 2: each element is checked on its own, and one that passes after one that fails is kept.
void test_players_each_element() {
    const Game game = expect(with_players("[\"character.nobody\", 7, \"character.marcus\"]"),
                             {"experience.toml:4:12: unknown reference 'character.nobody'",
                              "experience.toml:4:32: expected reference, got integer"},
                             "players_each_element");
    CHECK(game.players == (std::vector<std::string>{"character.marcus"}));
}

// Test 3: an entry may be of any kind but a schema or an action.
void test_players_any_kind() {
    const Game scene = expect(with_players("[\"scene.gate\"]"), {}, "players_scene");
    CHECK(scene.players == (std::vector<std::string>{"scene.gate"}));
    const Game fact = expect(with_players("[\"fact.prince\"]"), {}, "players_fact");
    CHECK(fact.players == (std::vector<std::string>{"fact.prince"}));
    // Several, in the file's order.
    const Game several = expect(with_players("[\"fact.prince\", \"character.marcus\", \"scene.gate\"]"), {},
                                "players_several");
    CHECK(several.players == (std::vector<std::string>{"fact.prince", "character.marcus", "scene.gate"}));
}

// --- experience.toml's [budget] -------------------------------------------------------------

// base()'s experience.toml with `budget` after its four lines, so the [budget] table starts at line 5.
Files with_budget(const std::string& budget) {
    return with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n" +
                    budget);
}

void test_default_context_tokens() {
    CHECK_EQ(kDefaultContextTokens, std::int64_t{60000});  // D-035: a change to the default is deliberate
}

void test_budget_both_keys() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 80000\n"
                                         "session_tokens = 2000000\n"),
                             {}, "budget_both_keys");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(80000));
    CHECK(game.budget.session_tokens == std::optional<std::int64_t>(2000000));
}

void test_budget_one_key() {
    // A key left out leaves its field empty; the session, not the builder, supplies the default.
    const Game game = expect(with_budget("[budget]\nsession_tokens = 500000\n"), {}, "budget_one_key");
    CHECK(!game.budget.context_tokens);
    CHECK(game.budget.session_tokens == std::optional<std::int64_t>(500000));
}

void test_budget_boundaries() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 1000\n"
                                         "session_tokens = 1\n"),
                             {}, "budget_boundaries");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(1000));
    CHECK(game.budget.session_tokens == std::optional<std::int64_t>(1));
}

void test_budget_not_a_table() {
    const Game game = expect(with_budget("budget = 60000\n"),
                             {"experience.toml:5:1: 'budget' must be a table"}, "budget_not_a_table");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_budget_unknown_key() {
    // The key beside it is still read.
    const Game game = expect(with_budget("[budget]\n"                // 5
                                         "context_tokens = 80000\n"  // 6
                                         "max_tokens = 4096\n"),     // 7
                             {"experience.toml:7:1: unknown key 'max_tokens'"}, "budget_unknown_key");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(80000));
    CHECK(!game.budget.session_tokens);
}

void test_budget_string() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = \"60000\"\n"
                                         "session_tokens = \"2000000\"\n"),
                             {"experience.toml:6:18: expected integer, got string",
                              "experience.toml:7:18: expected integer, got string"},
                             "budget_string");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_budget_float() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 60000.0\n"
                                         "session_tokens = 1.5\n"),
                             {"experience.toml:6:18: expected a whole number",
                              "experience.toml:7:18: expected a whole number"},
                             "budget_float");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_context_tokens_too_small() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 999\n"
                                         "session_tokens = 2000000\n"),
                             {"experience.toml:6:18: 'context_tokens' must be at least 1000, not 999"},
                             "context_tokens_too_small");
    CHECK(!game.budget.context_tokens);
    CHECK(game.budget.session_tokens == std::optional<std::int64_t>(2000000));
}

void test_session_tokens_too_small() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 80000\n"
                                         "session_tokens = 0\n"),
                             {"experience.toml:7:18: 'session_tokens' must be at least 1, not 0"},
                             "session_tokens_too_small");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(80000));
    CHECK(!game.budget.session_tokens);
}

void test_budget_problems_sorted() {
    // The missing key is found after the budget, but sorts first, at the file.
    expect(with(base(), "experience.toml",
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "players = [\"character.marcus\"]\n"
                "budget = { context_tokens = -5, session_tokens = 0 }\n"),
           {"experience.toml:1:1: missing key 'name'",
            "experience.toml:4:29: 'context_tokens' must be at least 1000, not -5",
            "experience.toml:4:50: 'session_tokens' must be at least 1, not 0"},
           "budget_problems_sorted");
}

// --- schema files ---------------------------------------------------------------------------

void test_kind_cannot_have_schema() {
    Files files = base();
    files["rules/schema/action.toml"] = "[values.label]\nkind = \"text\"\n";
    files["rules/schema/engine.toml"] = "[values.label]\nkind = \"text\"\n";
    files["rules/schema/schema.toml"] = "[values.label]\nkind = \"text\"\n";
    expect(files,
           {"rules/schema/action.toml:1:1: kind 'action' cannot have a schema",
            "rules/schema/engine.toml:1:1: kind 'engine' cannot have a schema",
            "rules/schema/schema.toml:1:1: kind 'schema' cannot have a schema"},
           "kind_cannot_have_schema");
}

void test_schema_unknown_key() {
    expect(with(base(), "rules/schema/fact.toml",
                "[values.text]\n"
                "kind = \"text\"\n"
                "\n"
                "[value.source]\n"
                "kind = \"text\"\n"),
           {"rules/schema/fact.toml:4:2: unknown key 'value'"}, "schema_unknown_key");
}

void test_values_not_a_table() {
    // The fact entity's value is then not reported as undeclared: the schema is the one problem.
    expect(with(base(), "rules/schema/fact.toml", "values = [\"text\"]\n"),
           {"rules/schema/fact.toml:1:1: 'values' must be a table"}, "values_not_a_table");
}

void test_declaration_not_a_table() {
    expect(with(base(), "rules/schema/fact.toml", "[values]\ntext = \"text\"\n"),
           {"rules/schema/fact.toml:2:1: 'text' must be a table"}, "declaration_not_a_table");
}

void test_declaration_unknown_key() {
    expect(with(base(), "rules/schema/attribute.toml",
                "[values.label]\n"
                "kind = \"text\"\n"
                "label = \"Label\"\n"),
           {"rules/schema/attribute.toml:3:1: unknown key 'label'"}, "declaration_unknown_key");
}

void test_declaration_missing_kind() {
    expect(with(base(), "rules/schema/attribute.toml", "[values.label]\nstoryteller = true\n"),
           {"rules/schema/attribute.toml:1:9: missing key 'kind'"}, "declaration_missing_kind");
}

void test_declaration_unknown_kind() {
    Files files = with(base(), "rules/schema/attribute.toml", "[values.label]\nkind = \"string\"\n");
    files["rules/schema/fact.toml"] = "[values.text]\nkind = 3\n";
    expect(files,
           {"rules/schema/attribute.toml:2:8: unknown kind 'string'", "rules/schema/fact.toml:2:8: expected text, got integer"},
           "declaration_unknown_kind");
}

void test_key_not_allowed_for_kind() {
    Files files = with(base(), "rules/schema/attribute.toml",
                       "[values.label]\n"
                       "kind = \"text\"\n"
                       "min = 0\n"
                       "max = 9\n"
                       "items = \"text\"\n"
                       "storyteller = true\n");
    files["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"list\"\n"
        "items = \"text\"\n"
        "storyteller = true\n";
    files["setting/facts/prince.toml"] = "text = [\"The Prince holds court.\"]\n";
    expect(files,
           {"rules/schema/attribute.toml:3:1: 'min' is only allowed for integers",
            "rules/schema/attribute.toml:4:1: 'max' is only allowed for integers",
            "rules/schema/attribute.toml:5:1: 'items' is only allowed for lists",
            "rules/schema/fact.toml:4:1: 'storyteller' is not allowed for lists"},
           "key_not_allowed_for_kind");
}

void test_min_above_max() {
    expect(with(base(), "rules/schema/character.toml",
                "[values.name]\n"
                "kind = \"text\"\n"
                "\n"
                "[values.hunger]\n"
                "kind = \"integer\"\n"
                "min = 5\n"
                "max = 3\n"
                "default = 4\n"
                "\n"
                "[values.\"attribute.charisma\"]\n"
                "kind = \"integer\"\n"),
           {"rules/schema/character.toml:6:7: 'min' 5 is above 'max' 3"}, "min_above_max");
}

void test_list_missing_items() {
    expect(with(base(), "rules/schema/scene.toml",
                "[values.title]\n"
                "kind = \"text\"\n"
                "\n"
                "[values.cast]\n"
                "kind = \"list\"\n"),
           {"rules/schema/scene.toml:4:9: missing key 'items'"}, "list_missing_items");
}

void test_list_bad_items() {
    Files files = with(base(), "rules/schema/scene.toml",
                       "[values.title]\n"
                       "kind = \"text\"\n"
                       "\n"
                       "[values.cast]\n"
                       "kind = \"list\"\n"
                       "items = \"character\"\n");
    files["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"list\"\n"
        "items = \"list\"\n";
    expect(files,
           {"rules/schema/fact.toml:3:9: a list cannot contain a list",
            "rules/schema/scene.toml:6:9: unknown kind 'character'"},
           "list_bad_items");
}

void test_declaration_key_types() {
    expect(with(base(), "rules/schema/character.toml",
                "[values.name]\n"
                "kind = \"text\"\n"
                "storyteller = \"yes\"\n"
                "\n"
                "[values.hunger]\n"
                "kind = \"integer\"\n"
                "min = \"0\"\n"
                "max = 5.5\n"
                "default = 1\n"
                "\n"
                "[values.\"attribute.charisma\"]\n"
                "kind = \"integer\"\n"),
           {"rules/schema/character.toml:3:15: expected boolean, got string",
            "rules/schema/character.toml:7:7: expected integer, got string",
            "rules/schema/character.toml:8:7: expected a whole number"},
           "declaration_key_types");
}

// The default is checked like a value: check_value's reason, at the value, with no prefix.
void test_default_does_not_fit() {
    // Marcus leaves hunger out; he is not also reported as missing it.
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("default = 1"), 11, "default = 9");
    expect(files, {"rules/schema/character.toml:8:11: 9 is above the maximum 5"}, "default_does_not_fit");
}

void test_default_wrong_type() {
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("default = 1"), 11, "default = \"1\"");
    std::string& scene = files["rules/schema/scene.toml"];
    scene.replace(scene.find("default = []"), 12, "default = [\"character.marcus\", 1.5]");
    expect(files,
           {"rules/schema/character.toml:8:11: expected integer, got string",
            "rules/schema/scene.toml:7:32: expected reference, got float"},
           "default_wrong_type");
}

void test_default_whole_number() {
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("default = 1"), 11, "default = 1.0");
    expect(files, {"rules/schema/character.toml:8:11: expected a whole number"}, "default_whole_number");
}

void test_default_unknown_reference() {
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("default = []"), 12, "default = [\"fact.prince\", \"fact.nope\"]");
    std::string& scene = files["rules/schema/scene.toml"];
    scene.replace(scene.find("default = \"character.marcus\""), 28, "default = \"character.nobody\"");
    expect(files,
           {"rules/schema/character.toml:18:27: unknown reference 'fact.nope'",
            "rules/schema/scene.toml:11:11: unknown reference 'character.nobody'"},
           "default_unknown_reference");
}

// A value named by an entity ID (a rating per trait) must name an existing entity.
void test_value_name_unknown_reference() {
    Files files = base();
    files["rules/schema/character.toml"] +=
        "\n"                           // 19
        "[values.\"attribute.wits\"]\n"  // 20
        "kind = \"integer\"\n"
        "default = 1\n";
    expect(files, {"rules/schema/character.toml:20:9: unknown reference 'attribute.wits'"},
           "value_name_unknown_reference");
}

void test_value_name_bad() {
    Files files = base();
    files["rules/schema/character.toml"] +=
        "\n"                     // 19
        "[values.Clan]\n"        // 20
        "kind = \"text\"\n"
        "default = \"\"\n"
        "\n"                     // 23
        "[values._secret]\n"     // 24: every character is allowed, but not as the first
        "kind = \"text\"\n"
        "default = \"\"\n"
        "\n"                     // 27
        "[values.\"2nd\"]\n"     // 28
        "kind = \"text\"\n"
        "default = \"\"\n";
    const std::string rule =
        "value names must use lower-case letters, digits and underscores, starting with a letter, or be an entity ID: ";
    expect(files,
           {"rules/schema/character.toml:20:9: " + rule + "'Clan'",
            "rules/schema/character.toml:24:9: " + rule + "'_secret'",
            "rules/schema/character.toml:28:9: " + rule + "'2nd'"},
           "value_name_bad");
}

// min may equal max: a value with one allowed number.
void test_min_equal_to_max() {
    Files files = base();
    files["rules/schema/attribute.toml"] +=
        "\n"
        "[values.level]\n"
        "kind = \"integer\"\n"
        "min = 3\n"
        "max = 3\n"
        "default = 3\n";
    const Experience exp = make_experience(files);
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "min_equal_to_max");
    const ValueDecl* level = game.schema.find("attribute", "level");
    CHECK(level != nullptr);
    if (level != nullptr) {
        CHECK(level->min == std::optional<std::int64_t>(3));
        CHECK(level->max == std::optional<std::int64_t>(3));
        CHECK(level->default_value == std::optional<Value>(Value{std::int64_t{3}}));
    }
}

// A Document no loader would make (a schema whose ID has no dot) does not make build_game throw.
void test_schema_id_without_dot() {
    Experience exp = make_experience(base());
    Document odd;
    odd.path = "rules/schema/odd.toml";
    odd.kind = "schema";
    odd.id = "schema";
    exp.documents.push_back(odd);
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    expect_problems(problems, {}, "schema_id_without_dot");
    CHECK_EQ(game.schema.kinds.size(), std::size_t{4});
}

// A declaration that cannot be used is reported once, not again in every entity that uses it.
void test_unusable_declaration_reported_once() {
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("kind = \"integer\"\nmin = 0\nmax = 5\ndefault = 1"), 16, "kind = \"number\"");
    files["characters/marcus.toml"] = marcus_name + "\"attribute.charisma\" = 3\nhunger = \"very\"\n";
    files["characters/sofia.toml"] = "name = \"Sofia\"\n\"attribute.charisma\" = 2\n";
    expect(files, {"rules/schema/character.toml:5:8: unknown kind 'number'"}, "unusable_declaration_reported_once");
}

// --- audiences in schema files --------------------------------------------------------------

// The resolved audience of a declared value, or nullopt if it is not declared.
std::optional<Audience> audience_of(const Game& game, const char* kind, const char* value) {
    const ValueDecl* decl = game.schema.find(kind, value);
    if (decl == nullptr) return std::nullopt;
    return decl->audience;
}

void test_value_audience_not_text() {
    const Game game = expect(with(base(), "rules/schema/fact.toml",
                                  "[values.text]\n"
                                  "kind = \"text\"\n"
                                  "audience = 3\n"),
                             {"rules/schema/fact.toml:3:12: expected text, got integer"}, "value_audience_not_text");
    CHECK(audience_of(game, "fact", "text") == std::optional<Audience>(Audience::Everyone));
}

// A refused audience resolves as if it were not there: here to the file's default.
void test_value_audience_unknown() {
    const Game game = expect(with(base(), "rules/schema/fact.toml",
                                  "audience = \"storyteller\"\n"
                                  "\n"
                                  "[values.text]\n"
                                  "kind = \"text\"\n"
                                  "audience = \"players\"\n"),
                             {"rules/schema/fact.toml:5:12: unknown audience 'players': it must be everyone, owner "
                              "or storyteller"},
                             "value_audience_unknown");
    CHECK(audience_of(game, "fact", "text") == std::optional<Audience>(Audience::Storyteller));
}

void test_schema_audience_not_text() {
    const Game game = expect(with(base(), "rules/schema/fact.toml",
                                  "audience = true\n"
                                  "\n"
                                  "[values.text]\n"
                                  "kind = \"text\"\n"),
                             {"rules/schema/fact.toml:1:12: expected text, got boolean"}, "schema_audience_not_text");
    CHECK(audience_of(game, "fact", "text") == std::optional<Audience>(Audience::Everyone));
}

// The words are exact: "Owner" is not "owner". A refused default resolves as if it were not there.
void test_schema_audience_unknown() {
    const Game game = expect(with(base(), "rules/schema/fact.toml",
                                  "audience = \"Owner\"\n"
                                  "\n"
                                  "[values.text]\n"
                                  "kind = \"text\"\n"),
                             {"rules/schema/fact.toml:1:12: unknown audience 'Owner': it must be everyone, owner or "
                              "storyteller"},
                             "schema_audience_unknown");
    CHECK(audience_of(game, "fact", "text") == std::optional<Audience>(Audience::Everyone));
}

// Test 4: a value's own audience, else its file's, else Everyone; on a list as on any kind, and
// independent of `storyteller`.
void test_value_audiences_resolve() {
    Files files = base();
    std::string& schema = files["rules/schema/character.toml"];
    schema = "audience = \"owner\"\n\n" + schema;
    schema.replace(schema.find("default = 1"), 11, "default = 1\naudience = \"storyteller\"\nstoryteller = true");
    schema.replace(schema.find("default = []"), 12, "default = []\naudience = \"everyone\"");
    const Game game = expect(files, {}, "value_audiences_resolve");
    CHECK(audience_of(game, "character", "hunger") == std::optional<Audience>(Audience::Storyteller));
    CHECK(audience_of(game, "character", "name") == std::optional<Audience>(Audience::Owner));
    CHECK(audience_of(game, "character", "attribute.charisma") == std::optional<Audience>(Audience::Owner));
    CHECK(audience_of(game, "character", "knows") == std::optional<Audience>(Audience::Everyone));
    const ValueDecl* hunger = game.schema.find("character", "hunger");
    CHECK(hunger != nullptr && hunger->storyteller);
    // No file default: a value naming none is seen by everyone.
    CHECK(audience_of(game, "scene", "title") == std::optional<Audience>(Audience::Everyone));
    CHECK(audience_of(game, "scene", "cast") == std::optional<Audience>(Audience::Everyone));

    // Each word, on a value of a file with no default.
    const Game words = expect(with(base(), "rules/schema/scene.toml",
                                   "[values.title]\n"
                                   "kind = \"text\"\n"
                                   "audience = \"owner\"\n"
                                   "\n"
                                   "[values.cast]\n"
                                   "kind = \"list\"\n"
                                   "items = \"reference\"\n"
                                   "default = []\n"
                                   "audience = \"storyteller\"\n"
                                   "\n"
                                   "[values.leader]\n"
                                   "kind = \"reference\"\n"
                                   "default = \"character.marcus\"\n"
                                   "audience = \"everyone\"\n"),
                              {}, "value_audience_words");
    CHECK(audience_of(words, "scene", "title") == std::optional<Audience>(Audience::Owner));
    CHECK(audience_of(words, "scene", "cast") == std::optional<Audience>(Audience::Storyteller));
    CHECK(audience_of(words, "scene", "leader") == std::optional<Audience>(Audience::Everyone));
}

// --- action files ---------------------------------------------------------------------------

void test_no_such_script() {
    Files files = with(base(), "rules/actions/check.toml",
                       "description = \"Roll a pool against a difficulty.\"\n"
                       "script = \"chek.lua\"\n");
    files["rules/actions/up.toml"] = "description = \"Up.\"\nscript = \"../check.lua\"\n";
    // Above the root and back down to the real script: a resolver that stopped at the root would accept it.
    files["rules/actions/out.toml"] = "description = \"Out.\"\nscript = \"../../../rules/actions/check.lua\"\n";
    files["rules/actions/root.toml"] = "description = \"Root.\"\nscript = \"/rules/actions/check.lua\"\n";
    // These name a directory, not a file.
    files["rules/actions/slash.toml"] = "description = \"Slash.\"\nscript = \"check.lua/\"\n";
    files["rules/actions/dot.toml"] = "description = \"Dot.\"\nscript = \"check.lua/.\"\n";
    files["rules/actions/fine.toml"] = "description = \"Fine.\"\nscript = \"../actions/./check.lua\"\n";
    expect(files,
           {"rules/actions/check.toml:2:10: no such script 'chek.lua'",
            "rules/actions/dot.toml:2:10: no such script 'check.lua/.'",
            "rules/actions/out.toml:2:10: no such script '../../../rules/actions/check.lua'",
            "rules/actions/root.toml:2:10: no such script '/rules/actions/check.lua'",
            "rules/actions/slash.toml:2:10: no such script 'check.lua/'",
            "rules/actions/up.toml:2:10: no such script '../check.lua'"},
           "no_such_script");
}

void test_action_missing_keys() {
    expect(with(base(), "rules/actions/check.toml", "[params.pool]\nkind = \"integer\"\n"),
           {"rules/actions/check.toml:1:1: missing key 'description'",
            "rules/actions/check.toml:1:1: missing key 'script'"},
           "action_missing_keys");
}

void test_action_unknown_key_and_types() {
    expect(with(base(), "rules/actions/check.toml",
                "description = 3\n"
                "script = true\n"
                "label = \"Check\"\n"),
           {"rules/actions/check.toml:1:15: expected text, got integer",
            "rules/actions/check.toml:2:10: expected text, got boolean",
            "rules/actions/check.toml:3:1: unknown key 'label'"},
           "action_unknown_key_and_types");
}

void test_params_not_a_table() {
    expect(with(base(), "rules/actions/check.toml",
                "description = \"Roll a pool against a difficulty.\"\n"
                "script = \"check.lua\"\n"
                "params = [\"pool\"]\n"),
           {"rules/actions/check.toml:3:1: 'params' must be a table"}, "params_not_a_table");
}

void test_param_default_and_storyteller() {
    expect(with(base(), "rules/actions/check.toml",
                "description = \"Roll a pool against a difficulty.\"\n"
                "script = \"check.lua\"\n"
                "\n"
                "[params.difficulty]\n"
                "kind = \"integer\"\n"
                "default = 2\n"
                "storyteller = true\n"),
           {"rules/actions/check.toml:6:1: 'default' is not allowed for parameters",
            "rules/actions/check.toml:7:1: 'storyteller' is not allowed for parameters"},
           "param_default_and_storyteller");
}

// Parameters are declarations like a schema's, with the same checks.
void test_param_declarations() {
    expect(with(base(), "rules/actions/check.toml",
                "description = \"Roll a pool against a difficulty.\"\n"
                "script = \"check.lua\"\n"
                "\n"
                "[params]\n"
                "pool = \"list\"\n"
                "difficulty = { kind = \"number\", mni = 1 }\n"
                "target = { kind = \"text\", min = 1 }\n"),
           {"rules/actions/check.toml:5:1: 'pool' must be a table",
            "rules/actions/check.toml:6:23: unknown kind 'number'",
            "rules/actions/check.toml:6:33: unknown key 'mni'",
            "rules/actions/check.toml:7:27: 'min' is only allowed for integers"},
           "param_declarations");
}

// Test 5: a parameter has no audience; the parameter is still usable, and seen by everyone.
void test_param_audience() {
    const Game game = expect(with(base(), "rules/actions/check.toml",
                                  "description = \"Roll a pool against a difficulty.\"\n"
                                  "script = \"check.lua\"\n"
                                  "\n"
                                  "[params.difficulty]\n"
                                  "kind = \"integer\"\n"
                                  "audience = \"owner\"\n"),
                             {"rules/actions/check.toml:6:1: 'audience' is not allowed for parameters"},
                             "param_audience");
    const auto check = game.actions.find("action.check");
    CHECK(check != game.actions.end());
    if (check != game.actions.end()) {
        const auto difficulty = check->second.params.find("difficulty");
        CHECK(difficulty != check->second.params.end());
        if (difficulty != check->second.params.end()) CHECK(difficulty->second.audience == Audience::Everyone);
    }
}

// --- audiences on actions -------------------------------------------------------------------

// One parameter of each kind; `character` is the one an owner names.
const std::string sense_params =
    "[params.character]\n"
    "kind = \"reference\"\n"
    "\n"
    "[params.pool]\n"
    "kind = \"list\"\n"
    "items = \"reference\"\n"
    "\n"
    "[params.difficulty]\n"
    "kind = \"integer\"\n"
    "min = 1\n"
    "\n"
    "[params.loud]\n"
    "kind = \"boolean\"\n"
    "\n"
    "[params.note]\n"
    "kind = \"text\"\n";

// base() with rules/actions/check.toml holding its description and script on lines 1 and 2, `head`
// from line 3, a blank line, and `params`.
Files with_check(const std::string& head, const std::string& params = sense_params) {
    return with(base(), "rules/actions/check.toml",
                "description = \"Roll a pool against a difficulty.\"\n"
                "script = \"check.lua\"\n" +
                    head + "\n" + params);
}

// action.check's audience and owner are `audience` and `owner`.
void expect_visibility(const Game& game, Audience audience, const std::string& owner, const char* test) {
    const auto check = game.actions.find("action.check");
    CHECK(check != game.actions.end());
    if (check == game.actions.end()) return;
    const bool same = check->second.audience == audience && check->second.owner == owner;
    CHECK(same);
    if (!same) std::cerr << "  in " << test << ": owner '" << check->second.owner << "'\n";
}

void test_action_audience_not_text() {
    const Game game = expect(with_check("audience = 3\n"),
                             {"rules/actions/check.toml:3:12: expected text, got integer"}, "action_audience_not_text");
    expect_visibility(game, Audience::Everyone, "", "action_audience_not_text");
}

void test_action_audience_unknown() {
    const Game game = expect(with_check("audience = \"players\"\n"),
                             {"rules/actions/check.toml:3:12: unknown audience 'players': it must be everyone, "
                              "owner or storyteller"},
                             "action_audience_unknown");
    expect_visibility(game, Audience::Everyone, "", "action_audience_unknown");
}

void test_action_storyteller_audience() {
    const Game game = expect(with_check("audience = \"storyteller\"\n"), {}, "action_storyteller_audience");
    expect_visibility(game, Audience::Storyteller, "", "action_storyteller_audience");
}

void test_owner_not_text() {
    const Game game = expect(with_check("audience = \"owner\"\n"
                                        "owner = 3\n"),
                             {"rules/actions/check.toml:4:9: expected text, got integer"}, "owner_not_text");
    expect_visibility(game, Audience::Owner, "", "owner_not_text");
    // The first row that applies, before 'allowed only with'.
    const Game everyone = expect(with_check("audience = \"everyone\"\n"
                                            "owner = 3\n"),
                                 {"rules/actions/check.toml:4:9: expected text, got integer"},
                                 "owner_not_text_with_everyone");
    expect_visibility(everyone, Audience::Everyone, "", "owner_not_text_with_everyone");
}

// Named otherwise or left out; the first problem that applies is the only one, so an owner that
// also names no parameter gets just this.
void test_owner_without_owner_audience() {
    const Game everyone = expect(with_check("audience = \"everyone\"\n"
                                            "owner = \"character\"\n"),
                                 {"rules/actions/check.toml:4:1: 'owner' is allowed only with audience = \"owner\""},
                                 "owner_with_everyone");
    expect_visibility(everyone, Audience::Everyone, "", "owner_with_everyone");
    const Game storyteller = expect(with_check("audience = \"storyteller\"\n"
                                               "owner = \"charcter\"\n"),
                                    {"rules/actions/check.toml:4:1: 'owner' is allowed only with audience = \"owner\""},
                                    "owner_with_storyteller");
    expect_visibility(storyteller, Audience::Storyteller, "", "owner_with_storyteller");
    const Game none = expect(with_check("owner = \"character\"\n"),
                             {"rules/actions/check.toml:3:1: 'owner' is allowed only with audience = \"owner\""},
                             "owner_without_audience");
    expect_visibility(none, Audience::Everyone, "", "owner_without_audience");
}

void test_owner_missing() {
    const Game game = expect(with_check("audience = \"owner\"\n"),
                             {"rules/actions/check.toml:3:1: an action seen by its owner must name its owner parameter "
                              "with 'owner'"},
                             "owner_missing");
    expect_visibility(game, Audience::Owner, "", "owner_missing");
}

void test_owner_names_no_parameter() {
    const Game game = expect(with_check("audience = \"owner\"\n"
                                        "owner = \"charcter\"\n"),
                             {"rules/actions/check.toml:4:9: 'owner' names no parameter 'charcter'"},
                             "owner_names_no_parameter");
    expect_visibility(game, Audience::Owner, "", "owner_names_no_parameter");
    // An action with no `params` at all.
    expect(with_check("audience = \"owner\"\n"
                      "owner = \"character\"\n",
                      ""),
           {"rules/actions/check.toml:4:9: 'owner' names no parameter 'character'"}, "owner_with_no_params");
}

// The kind as kind_name gives it, with "an" before integer.
void test_owner_not_a_reference() {
    const std::string head = "audience = \"owner\"\n";
    const std::string rule = "rules/actions/check.toml:4:9: 'owner' must name a reference parameter, and ";
    expect(with_check(head + "owner = \"difficulty\"\n"), {rule + "'difficulty' is an integer"}, "owner_integer");
    expect(with_check(head + "owner = \"pool\"\n"), {rule + "'pool' is a list"}, "owner_list");
    expect(with_check(head + "owner = \"loud\"\n"), {rule + "'loud' is a boolean"}, "owner_boolean");
    const Game game = expect(with_check(head + "owner = \"note\"\n"), {rule + "'note' is a text"}, "owner_text");
    expect_visibility(game, Audience::Owner, "", "owner_text");
}

// Test 6.
void test_action_audiences_build() {
    const Game owner = expect(with_check("audience = \"owner\"\n"
                                         "owner = \"character\"\n"),
                              {}, "action_seen_by_owner");
    expect_visibility(owner, Audience::Owner, "character", "action_seen_by_owner");
    const Game everyone = expect(with_check("audience = \"everyone\"\n"), {}, "action_seen_by_everyone");
    expect_visibility(everyone, Audience::Everyone, "", "action_seen_by_everyone");
    const Game none = expect(base(), {}, "action_naming_no_audience");
    expect_visibility(none, Audience::Everyone, "", "action_naming_no_audience");
}

// Test 7: a parameter that could not be used, and `params` refused, are each reported once.
void test_owner_problems_not_repeated() {
    const std::string head = "audience = \"owner\"\n"   // 3
                             "owner = \"character\"\n";  // 4
    const Game unknown_kind = expect(with_check(head,
                                                "[params.character]\n"  // 6
                                                "kind = \"person\"\n"),  // 7
                                     {"rules/actions/check.toml:7:8: unknown kind 'person'"}, "owner_unknown_kind");
    expect_visibility(unknown_kind, Audience::Owner, "", "owner_unknown_kind");
    expect(with_check(head,
                      "[params]\n"                     // 6
                      "character = \"reference\"\n"),  // 7
           {"rules/actions/check.toml:7:1: 'character' must be a table"}, "owner_param_not_a_table");
    const Game refused = expect(with_check(head + "params = [\"character\"]\n", ""),
                                {"rules/actions/check.toml:5:1: 'params' must be a table"}, "owner_params_refused");
    expect_visibility(refused, Audience::Owner, "", "owner_params_refused");

    // None at all in these two cases, whichever row of the owner table would apply.
    const std::string params_refused = "params = [\"character\"]\n";
    expect(with_check("audience = \"owner\"\n"
                      "owner = 5\n" +
                          params_refused,
                      ""),
           {"rules/actions/check.toml:5:1: 'params' must be a table"}, "owner_not_text_params_refused");
    const Game everyone = expect(with_check("audience = \"everyone\"\n"
                                            "owner = \"character\"\n" +
                                                params_refused,
                                            ""),
                                 {"rules/actions/check.toml:5:1: 'params' must be a table"},
                                 "owner_with_everyone_params_refused");
    expect_visibility(everyone, Audience::Everyone, "", "owner_with_everyone_params_refused");
    expect(with_check("owner = \"character\"\n" + params_refused, ""),
           {"rules/actions/check.toml:4:1: 'params' must be a table"}, "owner_without_audience_params_refused");
    const Game missing = expect(with_check("audience = \"owner\"\n" + params_refused, ""),
                                {"rules/actions/check.toml:4:1: 'params' must be a table"},
                                "owner_missing_params_refused");
    expect_visibility(missing, Audience::Owner, "", "owner_missing_params_refused");
    const Game unusable_everyone = expect(with_check("audience = \"everyone\"\n"
                                                     "owner = \"character\"\n",
                                                     "[params.character]\n"  // 6
                                                     "kind = \"person\"\n"),  // 7
                                          {"rules/actions/check.toml:7:8: unknown kind 'person'"},
                                          "owner_with_everyone_unknown_kind");
    expect_visibility(unusable_everyone, Audience::Everyone, "", "owner_with_everyone_unknown_kind");
}

// Test 8: what the audience should have been is not known, so `owner` is not reported against it.
void test_owner_with_audience_refused() {
    const Game game = expect(with_check("audience = \"onwer\"\n"
                                        "owner = \"character\"\n"),
                             {"rules/actions/check.toml:3:12: unknown audience 'onwer': it must be everyone, owner or "
                              "storyteller"},
                             "owner_with_audience_refused");
    expect_visibility(game, Audience::Everyone, "", "owner_with_audience_refused");
    // Only the 'allowed only with' row is held back: an owner naming no parameter is still reported.
    expect(with_check("audience = \"onwer\"\n"
                      "owner = \"nosuch\"\n"),
           {"rules/actions/check.toml:3:12: unknown audience 'onwer': it must be everyone, owner or storyteller",
            "rules/actions/check.toml:4:9: 'owner' names no parameter 'nosuch'"},
           "owner_nosuch_with_audience_refused");
}

// A file the loader left a date out of reports nothing missing that the date may have held: an
// action's `owner`, its audience or the parameter it names, or the elements of `players`.
void test_lossy_files_report_nothing_missing() {
    expect(with_check("audience = \"owner\"\n"
                      "owner = 1979-05-27\n"),
           {"rules/actions/check.toml:4:9: dates and times are not supported"}, "lossy_owner");
    const Game audience = expect(with_check("audience = 1979-05-27\n"
                                            "owner = \"character\"\n"),
                                 {"rules/actions/check.toml:3:12: dates and times are not supported"},
                                 "lossy_audience");
    expect_visibility(audience, Audience::Everyone, "", "lossy_audience");
    expect(with_check("audience = \"owner\"\n"
                      "owner = \"character\"\n",
                      "[params]\n"
                      "character = 1979-05-27\n"),
           {"rules/actions/check.toml:7:13: dates and times are not supported"}, "lossy_owner_parameter");
    const Game game = expect(with_players("[1979-05-27]"),
                             {"experience.toml:4:12: dates and times are not supported"}, "lossy_players");
    CHECK(game.players.empty());
}

// --- other entities -------------------------------------------------------------------------

void test_no_schema_for_kind() {
    expect(with(base(), "items/knife.toml", "label = \"Knife\"\n"),
           {"items/knife.toml:1:1: no schema declares kind 'item'"}, "no_schema_for_kind");
}

void test_undeclared_value() {
    expect(with(base(), "characters/marcus.toml", marcus_name + "\"attribute.charisma\" = 3\nclan = \"Toreador\"\n"),
           {"characters/marcus.toml:3:1: 'clan' is not a value of kind 'character'"}, "undeclared_value");
}

void test_missing_value() {
    expect(with(base(), "characters/marcus.toml", "\"attribute.charisma\" = 3\n"),
           {"characters/marcus.toml:1:1: missing value 'name'"}, "missing_value");
}

void test_wrong_types() {
    Files files = with(base(), "characters/marcus.toml",
                       "name = true\n"
                       "\"attribute.charisma\" = \"three\"\n"
                       "hunger = 1.5\n"
                       "knows = \"fact.prince\"\n");
    files["scenes/gate.toml"] =
        "title = [\"The gate\"]\n"
        "cast = [\"character.marcus\", 7, false]\n"
        "leader = 1\n";
    expect(files,
           {"characters/marcus.toml:1:8: expected text, got boolean",
            "characters/marcus.toml:2:24: expected integer, got string",
            "characters/marcus.toml:3:10: expected a whole number",
            "characters/marcus.toml:4:9: expected list, got string",
            "scenes/gate.toml:1:9: expected text, got array",
            "scenes/gate.toml:2:29: expected reference, got integer",
            "scenes/gate.toml:2:32: expected reference, got boolean",
            "scenes/gate.toml:3:10: expected reference, got integer"},
           "wrong_types");
}

// The design's case: a scene citing character.marcuss, reported at the reference itself.
void test_unknown_reference() {
    expect(with(base(), "scenes/elysium_gate.toml",
                "title = \"The Elysium Gate\"\n"
                "leader = \"character.marcuss\"\n"
                "cast = [\"character.marcus\", \"character.marcuss\"]\n"),
           {"scenes/elysium_gate.toml:2:10: unknown reference 'character.marcuss'",
            "scenes/elysium_gate.toml:3:29: unknown reference 'character.marcuss'"},
           "unknown_reference");
}

// A wrong element in a list does not hide a dangling reference beside it, in a value or a default.
void test_unknown_reference_beside_wrong_type() {
    Files files = with(base(), "scenes/gate.toml",
                       "title = \"The gate\"\n"
                       "cast = [\"character.marcuss\", 7]\n");
    std::string& schema = files["rules/schema/character.toml"];
    schema.replace(schema.find("default = []"), 12, "default = [\"fact.nope\", false]");
    expect(files,
           {"rules/schema/character.toml:18:12: unknown reference 'fact.nope'",
            "rules/schema/character.toml:18:25: expected reference, got boolean",
            "scenes/gate.toml:2:9: unknown reference 'character.marcuss'",
            "scenes/gate.toml:2:30: expected reference, got integer"},
           "unknown_reference_beside_wrong_type");
}

// An experience built in memory has had no flatness check, so a table where a value belongs is a
// wrong type here, and the Game is never one that Store::insert refuses with no problem reported.
void test_not_flat_unreported() {
    expect(with(base(), "characters/marcus.toml",
                marcus_name +
                    "\"attribute.charisma\" = 3\n"
                    "hunger = { now = 1 }\n"),
           {"characters/marcus.toml:3:10: expected integer, got table"}, "not_flat_unreported");
}

// A value may refer to an action, though it is no entity, but not to a schema, which no save could
// hold a reference to (stage seven, D-105): a schema's ID is unknown like any other, in an entity's
// value, a default and the name of a value per trait.
void test_reference_to_schema_and_action() {
    expect(with(base(), "scenes/gate.toml",
                "title = \"The gate\"\n"
                "cast = [\"schema.character\", \"action.check\", \"rules.check\"]\n"),
           {"scenes/gate.toml:2:9: unknown reference 'schema.character'",
            "scenes/gate.toml:2:45: unknown reference 'rules.check'"},
           "reference_to_schema_and_action");

    Files files = base();
    files["rules/schema/fact.toml"] +=
        "\n"
        "[values.about]\n"
        "kind = \"reference\"\n"
        "default = \"schema.scene\"\n"
        "\n"
        "[values.\"schema.scene\"]\n"
        "kind = \"integer\"\n"
        "default = 0\n";
    expect(files,
           {"rules/schema/fact.toml:6:11: unknown reference 'schema.scene'",
            "rules/schema/fact.toml:8:9: unknown reference 'schema.scene'"},
           "default_and_value_name_naming_a_schema");
}

// The schema a Game carries knows the experience's actions, and nothing else, so that the store
// lets a reference name one: every action file's ID, one whose file has a problem included, as
// that still resolves in the files beside it.
void test_schema_knows_the_actions() {
    using Ids = std::set<std::string, std::less<>>;
    Files files = base();
    files["rules/actions/rest.toml"] = "description = \"Rest.\"\nscript = \"check.lua\"\n";
    files["scenes/gate.toml"] = "title = \"The gate\"\ncast = [\"action.check\", \"character.marcus\"]\n";
    const Game game = expect(files, {}, "schema_knows_the_actions");
    CHECK(game.schema.actions == (Ids{"action.check", "action.rest"}));
    Store store(game.schema);
    for (const Entity& e : game.entities) CHECK_EQ(store.insert(e), "");
    CHECK(store.may_refer_to("action.check"));
    CHECK(store.may_refer_to("character.marcus"));
    CHECK(!store.may_refer_to("schema.character"));
    CHECK(!store.may_refer_to("action.nope"));

    files["rules/actions/rest.toml"] = "description = \"Rest.\"\nscript = \"nap.lua\"\n";
    files["scenes/gate.toml"] = "title = \"The gate\"\ncast = [\"action.rest\"]\n";
    const Game partial = expect(files, {"rules/actions/rest.toml:2:10: no such script 'nap.lua'"},
                                "schema_knows_an_action_with_a_problem");
    CHECK(partial.schema.actions == (Ids{"action.check", "action.rest"}));
}

// "caf\xC3\xA9" (cafe with an e-acute) is four code points and five bytes: the second reference is
// at column 38, not 39.
void test_reference_columns_count_code_points() {
    expect(with(base(), "characters/marcus.toml",
                marcus_name + "\"attribute.charisma\" = 3\n"
                              "knows = [\"fact.caf\xC3\xA9\", \"fact.prince\", \"fact.nope\"]\n"),
           {"characters/marcus.toml:3:10: unknown reference 'fact.caf\xC3\xA9'",
            "characters/marcus.toml:3:38: unknown reference 'fact.nope'"},
           "reference_columns_count_code_points");
}

void test_out_of_range() {
    expect(with(base(), "characters/marcus.toml",
                marcus_name +
                    "\"attribute.charisma\" = -1\n"
                    "hunger = 7\n"),
           {"characters/marcus.toml:2:24: attribute.charisma: -1 is below the minimum 0",
            "characters/marcus.toml:3:10: hunger: 7 is above the maximum 5"},
           "out_of_range");
}

// --- several at once ------------------------------------------------------------------------

// A fixture with problems in several files, one of them found by the loader: every one is
// reported, in sorted order.
void test_several_problems_sorted() {
    const Experience exp = load_experience("fixtures/several_problems");
    std::vector<Problem> problems;
    std::vector<Note> notes;
    build_game(exp, problems, &notes);
    // From stage five the character's two problems (hunger above its maximum, and 'fact.sherif') are
    // not found: its kind's schema file has a problem, so its values are not checked, and a note
    // says so (design section 18, D-026).
    expect_problems(problems,
                    {"experience.toml:1:1: missing key 'storyteller'",
                     "experience.toml:6:1: nothing named 'lore' at the top level to own",
                     "rules/actions/check.toml:2:10: no such script 'chek.lua'",
                     "rules/schema/character.toml:9:9: unknown reference 'attribute.wits'",
                     "scenes/Old_Gate.toml:1:1: names must use lower-case letters, digits and underscores, "
                     "starting with a letter: 'Old_Gate'",
                     "scenes/elysium_gate.toml:2:9: unknown reference 'character.marcuss'"},
                    "several_problems_sorted");
    game_test::expect_notes(notes, {"characters/marcus.toml:1:1: depends on rules/schema/character.toml"},
                            "several_problems_sorted");
}

}  // namespace

int main() {
    test_base_is_good();

    test_experience_missing_keys();
    test_experience_unknown_key();
    test_experience_wrong_types();
    test_start_unknown_reference();
    test_start_not_a_scene();
    test_owners();
    test_owners_not_a_table();

    test_players_missing();
    test_players_not_a_list();
    test_players_empty();
    test_players_not_a_reference();
    test_players_unknown_reference();
    test_players_schema_or_action();
    test_players_listed_twice();
    test_players_each_element();
    test_players_any_kind();

    test_default_context_tokens();
    test_budget_both_keys();
    test_budget_one_key();
    test_budget_boundaries();
    test_budget_not_a_table();
    test_budget_unknown_key();
    test_budget_string();
    test_budget_float();
    test_context_tokens_too_small();
    test_session_tokens_too_small();
    test_budget_problems_sorted();

    test_kind_cannot_have_schema();
    test_schema_unknown_key();
    test_values_not_a_table();
    test_declaration_not_a_table();
    test_declaration_unknown_key();
    test_declaration_missing_kind();
    test_declaration_unknown_kind();
    test_key_not_allowed_for_kind();
    test_min_above_max();
    test_list_missing_items();
    test_list_bad_items();
    test_declaration_key_types();
    test_default_does_not_fit();
    test_default_wrong_type();
    test_default_whole_number();
    test_default_unknown_reference();
    test_value_name_unknown_reference();
    test_value_name_bad();
    test_min_equal_to_max();
    test_schema_id_without_dot();
    test_unusable_declaration_reported_once();

    test_value_audience_not_text();
    test_value_audience_unknown();
    test_schema_audience_not_text();
    test_schema_audience_unknown();
    test_value_audiences_resolve();

    test_no_such_script();
    test_action_missing_keys();
    test_action_unknown_key_and_types();
    test_params_not_a_table();
    test_param_default_and_storyteller();
    test_param_declarations();
    test_param_audience();

    test_action_audience_not_text();
    test_action_audience_unknown();
    test_action_storyteller_audience();
    test_owner_not_text();
    test_owner_without_owner_audience();
    test_owner_missing();
    test_owner_names_no_parameter();
    test_owner_not_a_reference();
    test_action_audiences_build();
    test_owner_problems_not_repeated();
    test_owner_with_audience_refused();
    test_lossy_files_report_nothing_missing();

    test_no_schema_for_kind();
    test_undeclared_value();
    test_missing_value();
    test_wrong_types();
    test_unknown_reference();
    test_unknown_reference_beside_wrong_type();
    test_not_flat_unreported();
    test_reference_to_schema_and_action();
    test_schema_knows_the_actions();
    test_reference_columns_count_code_points();
    test_out_of_range();

    test_several_problems_sorted();
    return test_result();
}
