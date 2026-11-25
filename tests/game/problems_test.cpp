// One test per problem build_game reports, each checking the exact format_problem lines. Each test
// starts from a small good experience built in memory (base()) and changes one or two files, so it
// also checks that the one mistake gives no other problem. Positions are those of the loader's own
// parse_toml; columns count Unicode code points.
#include <cstddef>
#include <cstdint>
#include <optional>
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
        "storyteller = \"You are the Storyteller.\"\n";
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
}

// --- experience.toml ------------------------------------------------------------------------

void test_experience_missing_keys() {
    expect(with(base(), "experience.toml", "[owners]\nrules = \"rules-agent\"\n"),
           {"experience.toml:1:1: missing key 'name'", "experience.toml:1:1: missing key 'start'",
            "experience.toml:1:1: missing key 'storyteller'"},
           "experience_missing_keys");
}

void test_experience_unknown_key() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "version = 2\n"),
           {"experience.toml:4:1: unknown key 'version'"}, "experience_unknown_key");
}

void test_experience_wrong_types() {
    expect(with(base(), "experience.toml",
                "name = 3\n"
                "start = 5\n"
                "storyteller = [\"a\"]\n"),
           {"experience.toml:1:8: expected text, got integer", "experience.toml:2:9: expected reference, got integer",
            "experience.toml:3:15: expected text, got array"},
           "experience_wrong_types");
}

void test_start_unknown_reference() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gat\"\n"
                "storyteller = \"You are the Storyteller.\"\n"),
           {"experience.toml:2:9: unknown reference 'scene.gat'"}, "start_unknown_reference");
}

void test_start_not_a_scene() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"character.marcus\"\n"
                "storyteller = \"You are the Storyteller.\"\n"),
           {"experience.toml:2:9: 'character.marcus' is not a scene"}, "start_not_a_scene");
}

void test_owners() {
    // "tools" holds only a script, which is enough to make it a directory of the experience.
    Files files = with(base(), "experience.toml",
                       "name = \"Base\"\n"
                       "start = \"scene.gate\"\n"
                       "storyteller = \"You are the Storyteller.\"\n"
                       "\n"
                       "[owners]\n"
                       "rules = \"rules-agent\"\n"
                       "lore = \"lore-agent\"\n"
                       "scenes = 3\n"
                       "tools = \"tools-agent\"\n"
                       "\"rules/actions\" = \"actions-agent\"\n");
    files["tools/util.lua"] = "return {}\n";
    expect(files,
           {"experience.toml:7:1: no directory 'lore' to own", "experience.toml:8:10: expected text, got integer",
            "experience.toml:10:1: no directory 'rules/actions' to own"},
           "owners");
}

void test_owners_not_a_table() {
    expect(with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "owners = \"everyone\"\n"),
           {"experience.toml:4:1: 'owners' must be a table"}, "owners_not_a_table");
}

// --- experience.toml's [budget] -------------------------------------------------------------

// base()'s experience.toml with `budget` after its three lines, so the [budget] table starts at line 4.
Files with_budget(const std::string& budget) {
    return with(base(), "experience.toml",
                "name = \"Base\"\n"
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n" +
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
                             {"experience.toml:4:1: 'budget' must be a table"}, "budget_not_a_table");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_budget_unknown_key() {
    // The key beside it is still read.
    const Game game = expect(with_budget("[budget]\n"                // 4
                                         "context_tokens = 80000\n"  // 5
                                         "max_tokens = 4096\n"),     // 6
                             {"experience.toml:6:1: unknown key 'max_tokens'"}, "budget_unknown_key");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(80000));
    CHECK(!game.budget.session_tokens);
}

void test_budget_string() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = \"60000\"\n"
                                         "session_tokens = \"2000000\"\n"),
                             {"experience.toml:5:18: expected integer, got string",
                              "experience.toml:6:18: expected integer, got string"},
                             "budget_string");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_budget_float() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 60000.0\n"
                                         "session_tokens = 1.5\n"),
                             {"experience.toml:5:18: expected a whole number",
                              "experience.toml:6:18: expected a whole number"},
                             "budget_float");
    CHECK(!game.budget.context_tokens);
    CHECK(!game.budget.session_tokens);
}

void test_context_tokens_too_small() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 999\n"
                                         "session_tokens = 2000000\n"),
                             {"experience.toml:5:18: 'context_tokens' must be at least 1000, not 999"},
                             "context_tokens_too_small");
    CHECK(!game.budget.context_tokens);
    CHECK(game.budget.session_tokens == std::optional<std::int64_t>(2000000));
}

void test_session_tokens_too_small() {
    const Game game = expect(with_budget("[budget]\n"
                                         "context_tokens = 80000\n"
                                         "session_tokens = 0\n"),
                             {"experience.toml:6:18: 'session_tokens' must be at least 1, not 0"},
                             "session_tokens_too_small");
    CHECK(game.budget.context_tokens == std::optional<std::int64_t>(80000));
    CHECK(!game.budget.session_tokens);
}

void test_budget_problems_sorted() {
    // The missing key is found after the budget, but sorts first, at the file.
    expect(with(base(), "experience.toml",
                "start = \"scene.gate\"\n"
                "storyteller = \"You are the Storyteller.\"\n"
                "budget = { context_tokens = -5, session_tokens = 0 }\n"),
           {"experience.toml:1:1: missing key 'name'",
            "experience.toml:3:29: 'context_tokens' must be at least 1000, not -5",
            "experience.toml:3:50: 'session_tokens' must be at least 1, not 0"},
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

// Schemas and actions are entities too, so a value may refer to them.
void test_reference_to_schema_and_action() {
    expect(with(base(), "scenes/gate.toml",
                "title = \"The gate\"\n"
                "cast = [\"schema.character\", \"action.check\", \"rules.check\"]\n"),
           {"scenes/gate.toml:2:45: unknown reference 'rules.check'"}, "reference_to_schema_and_action");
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
    build_game(exp, problems);
    expect_problems(problems,
                    {"characters/marcus.toml:2:10: hunger: 7 is above the maximum 5",
                     "characters/marcus.toml:3:25: unknown reference 'fact.sherif'",
                     "experience.toml:1:1: missing key 'storyteller'",
                     "experience.toml:6:1: no directory 'lore' to own",
                     "rules/actions/check.toml:2:10: no such script 'chek.lua'",
                     "rules/schema/character.toml:9:9: unknown reference 'attribute.wits'",
                     "scenes/Old_Gate.toml:1:1: names must use lower-case letters, digits and underscores, "
                     "starting with a letter: 'Old_Gate'",
                     "scenes/elysium_gate.toml:2:9: unknown reference 'character.marcuss'"},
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

    test_no_such_script();
    test_action_missing_keys();
    test_action_unknown_key_and_types();
    test_params_not_a_table();
    test_param_default_and_storyteller();
    test_param_declarations();

    test_no_schema_for_kind();
    test_undeclared_value();
    test_missing_value();
    test_wrong_types();
    test_unknown_reference();
    test_unknown_reference_beside_wrong_type();
    test_not_flat_unreported();
    test_reference_to_schema_and_action();
    test_reference_columns_count_code_points();
    test_out_of_range();

    test_several_problems_sorted();
    return test_result();
}
