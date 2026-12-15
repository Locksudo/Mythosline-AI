// Stage six's schema keys (BRIEF-S6-01; design section 8): every problem validate gives for the
// top-level keys creatable, index, pronoun, voice, fade and seen_through, and for a value's alias,
// max_length and max_items, each at its line and column, on experiences built in memory; a size
// limit broken by an authored value and by a default; seen_through checked against the schema of
// every player character's kind, and a note in its place when that schema file has a problem.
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
using game_test::expect_notes;
using game_test::expect_problems;
using game_test::make_experience;

// A small good experience: one player character, a scene, and an NPC kind whose top level each
// test fills in (npc()).
Files base() {
    Files f;
    f["experience.toml"] =
        "name = \"Keys\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.wren\"]\n";
    f["rules/schema/character.toml"] =
        "[values.name]\n"          // 1
        "kind = \"text\"\n"        // 2
        "\n"                       // 3
        "[values.knows]\n"         // 4
        "kind = \"list\"\n"        // 5
        "items = \"reference\"\n"  // 6
        "default = []\n";          // 7
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n";
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n";
    f["characters/wren.toml"] = "name = \"Wren\"\nknows = [\"fact.prince\"]\n";
    f["scenes/gate.toml"] = "title = \"The Gate\"\n";
    f["setting/facts/prince.toml"] = "text = \"The Prince rules here.\"\n";
    return f;
}

// rules/schema/npc.toml: `head` (its top-level keys, one per line), then four values: a text, an
// integer, a boolean and a list of texts.
std::string npc(const std::string& head) {
    return head +
           "\n"
           "[values.epithet]\n"
           "kind = \"text\"\n"
           "default = \"\"\n"
           "\n"
           "[values.age]\n"
           "kind = \"integer\"\n"
           "default = 0\n"
           "\n"
           "[values.gone]\n"
           "kind = \"boolean\"\n"
           "default = false\n"
           "\n"
           "[values.names]\n"
           "kind = \"list\"\n"
           "items = \"text\"\n"
           "default = []\n";
}

Files with(Files files, const std::string& path, const std::string& text) {
    files[path] = text;
    return files;
}

// Builds `files`, checks the problems (and, if given, the notes) are exactly those expected, and
// returns the Game built.
Game expect(const Files& files, const std::vector<std::string>& expected, const char* test,
            const std::vector<std::string>& expected_notes = {}) {
    const Experience exp = make_experience(files);
    std::vector<Problem> problems;
    std::vector<Note> notes;
    Game game = build_game(exp, problems, &notes);
    expect_problems(problems, expected, test);
    expect_notes(notes, expected_notes, test);
    return game;
}

Game expect_npc(const std::string& head, const std::vector<std::string>& expected, const char* test) {
    return expect(with(base(), "rules/schema/npc.toml", npc(head)), expected, test);
}

const KindSchema& npc_of(const Game& game) {
    static const KindSchema none;
    const auto it = game.schema.kinds.find("npc");
    CHECK(it != game.schema.kinds.end());
    return it == game.schema.kinds.end() ? none : it->second;
}

const char* const F = "rules/schema/npc.toml:";

// --- The top level ---------------------------------------------------------------------------

void test_good_keys() {
    const Game game = expect_npc(
        "creatable = true\n"
        "index = \"epithet\"\n"
        "pronoun = \"epithet\"\n"
        "voice = \"epithet\"\n"
        "fade = \"gone\"\n",
        {}, "good_keys");
    const KindSchema& k = npc_of(game);
    CHECK(k.creatable);
    CHECK(k.indexed);
    CHECK_EQ(k.index, "epithet");
    CHECK_EQ(k.pronoun, "epithet");
    CHECK_EQ(k.voice, "epithet");
    CHECK_EQ(k.fade, "gone");
    CHECK_EQ(k.seen_through, "");
    CHECK(k.order == (std::vector<std::string>{"epithet", "age", "gone", "names"}));

    const Game unindexed = expect_npc("creatable = false\nindex = false\n", {}, "index_false");
    const KindSchema& none = npc_of(unindexed);
    CHECK(!none.creatable);
    CHECK(!none.indexed);
    CHECK_EQ(none.index, "");

    // Without the keys, the defaults.
    const Game bare = expect_npc("", {}, "no_keys");
    const KindSchema& plain = npc_of(bare);
    CHECK(!plain.creatable);
    CHECK(plain.indexed);
    CHECK_EQ(plain.index, "");
    CHECK_EQ(plain.pronoun, "");
    CHECK_EQ(plain.voice, "");
    CHECK_EQ(plain.fade, "");
}

void test_creatable() {
    const Game game = expect_npc("creatable = 3\n", {std::string(F) + "1:13: expected boolean, got integer"}, "creatable_integer");
    CHECK(!npc_of(game).creatable);
    expect_npc("creatable = \"yes\"\n", {std::string(F) + "1:13: expected boolean, got string"}, "creatable_text");
}

void test_index() {
    expect_npc("index = 3\n", {std::string(F) + "1:9: 'index' must name a text value or be false"}, "index_integer");
    const Game truth = expect_npc("index = true\n", {std::string(F) + "1:9: 'index' must name a text value or be false"},
                                  "index_true");
    CHECK(npc_of(truth).indexed);
    expect_npc("index = [\"epithet\"]\n", {std::string(F) + "1:9: 'index' must name a text value or be false"},
               "index_array");
    const Game missing = expect_npc("index = \"title\"\n",
                                    {std::string(F) + "1:9: 'index' names 'title', which is not a value of kind 'npc'"},
                                    "index_undeclared");
    CHECK_EQ(npc_of(missing).index, "");
    expect_npc("index = \"age\"\n", {std::string(F) + "1:9: 'index' names 'age', which is an integer, not a text"},
               "index_integer_value");
    expect_npc("index = \"names\"\n", {std::string(F) + "1:9: 'index' names 'names', which is a list, not a text"},
               "index_list_value");
}

void test_pronoun_and_voice() {
    for (const std::string key : {"pronoun", "voice"}) {
        const std::string col = key == "pronoun" ? "1:11: " : "1:9: ";
        const std::string test = key + "_problems";
        expect_npc(key + " = \"accent\"\n",
                   {std::string(F) + col + "'" + key + "' names 'accent', which is not a value of kind 'npc'"},
                   test.c_str());
        expect_npc(key + " = \"gone\"\n",
                   {std::string(F) + col + "'" + key + "' names 'gone', which is a boolean, not a text"}, test.c_str());
        expect_npc(key + " = \"age\"\n",
                   {std::string(F) + col + "'" + key + "' names 'age', which is an integer, not a text"}, test.c_str());
        expect_npc(key + " = 1\n", {std::string(F) + col + "expected text, got integer"}, test.c_str());
        expect_npc(key + " = false\n", {std::string(F) + col + "expected text, got boolean"}, test.c_str());
    }
}

void test_fade() {
    expect_npc("fade = \"faded\"\n", {std::string(F) + "1:8: 'fade' names 'faded', which is not a value of kind 'npc'"},
               "fade_undeclared");
    const Game text = expect_npc("fade = \"epithet\"\n",
                                 {std::string(F) + "1:8: 'fade' names 'epithet', which is a text, not a boolean"},
                                 "fade_text");
    CHECK_EQ(npc_of(text).fade, "");
    expect_npc("fade = \"age\"\n", {std::string(F) + "1:8: 'fade' names 'age', which is an integer, not a boolean"},
               "fade_integer");
    expect_npc("fade = true\n", {std::string(F) + "1:8: expected text, got boolean"}, "fade_not_text");
}

// A key naming a value whose declaration could not be used gets no second problem.
void test_names_an_unusable_value() {
    expect(with(base(), "rules/schema/npc.toml",
                "index = \"epithet\"\n"
                "fade = \"gone\"\n"
                "\n"
                "[values.epithet]\n"
                "kind = \"words\"\n"
                "\n"
                "[values.gone]\n"
                "default = false\n"),
           {std::string(F) + "5:8: unknown kind 'words'", std::string(F) + "7:9: missing key 'kind'"},
           "names_an_unusable_value");
}

// --- A value's declaration -------------------------------------------------------------------

// rules/schema/npc.toml with one value, `name`, declared by `body`.
Files with_value(const std::string& body) {
    return with(base(), "rules/schema/npc.toml", "[values.v]\n" + body);
}

void test_alias() {
    // Allowed on a text and on a list of texts, wherever `items` stands.
    Game game = expect(with_value("kind = \"text\"\nalias = true\n"), {}, "alias_text");
    CHECK(npc_of(game).values.count("v") == 1 && npc_of(game).values.at("v").alias);
    game = expect(with_value("kind = \"list\"\nalias = true\nitems = \"text\"\n"), {}, "alias_list_of_texts");
    CHECK(npc_of(game).values.count("v") == 1 && npc_of(game).values.at("v").alias);
    game = expect(with_value("kind = \"text\"\nalias = false\n"), {}, "alias_false");
    CHECK(npc_of(game).values.count("v") == 1 && !npc_of(game).values.at("v").alias);

    const std::string not_allowed = std::string(F) + "3:1: 'alias' is only allowed for text values and lists of texts";
    expect(with_value("kind = \"integer\"\nalias = true\n"), {not_allowed}, "alias_integer");
    expect(with_value("kind = \"boolean\"\nalias = true\n"), {not_allowed}, "alias_boolean");
    expect(with_value("kind = \"reference\"\nalias = true\n"), {not_allowed}, "alias_reference");
    expect(with_value("kind = \"list\"\nalias = true\nitems = \"reference\"\n"), {not_allowed}, "alias_list_of_references");
    expect(with_value("kind = \"text\"\nalias = \"yes\"\n"), {std::string(F) + "3:9: expected boolean, got string"},
           "alias_not_boolean");
}

void test_max_length() {
    Game game = expect(with_value("kind = \"text\"\nmax_length = 1\n"), {}, "max_length_one");
    CHECK(npc_of(game).values.at("v").max_length == std::optional<std::int64_t>(1));
    expect(with_value("kind = \"integer\"\nmax_length = 10\n"),
           {std::string(F) + "3:1: 'max_length' is only allowed for text values"}, "max_length_integer");
    expect(with_value("kind = \"list\"\nitems = \"text\"\nmax_length = 10\n"),
           {std::string(F) + "4:1: 'max_length' is only allowed for text values"}, "max_length_list_of_texts");
    game = expect(with_value("kind = \"text\"\nmax_length = 0\n"), {std::string(F) + "3:14: 'max_length' must be at least 1"},
                  "max_length_zero");
    CHECK(!npc_of(game).values.at("v").max_length);
    expect(with_value("kind = \"text\"\nmax_length = -5\n"), {std::string(F) + "3:14: 'max_length' must be at least 1"},
           "max_length_negative");
    expect(with_value("kind = \"text\"\nmax_length = \"80\"\n"), {std::string(F) + "3:14: expected integer, got string"},
           "max_length_text");
    expect(with_value("kind = \"text\"\nmax_length = 8.5\n"), {std::string(F) + "3:14: expected a whole number"},
           "max_length_float");
}

void test_max_items() {
    Game game = expect(with_value("kind = \"list\"\nitems = \"integer\"\nmax_items = 0\n"), {}, "max_items_zero");
    CHECK(npc_of(game).values.at("v").max_items == std::optional<std::int64_t>(0));
    expect(with_value("kind = \"text\"\nmax_items = 2\n"), {std::string(F) + "3:1: 'max_items' is only allowed for lists"},
           "max_items_text");
    expect(with_value("kind = \"list\"\nitems = \"text\"\nmax_items = -1\n"),
           {std::string(F) + "4:13: 'max_items' must be at least 0"}, "max_items_negative");
    expect(with_value("kind = \"list\"\nitems = \"text\"\nmax_items = true\n"),
           {std::string(F) + "4:13: expected integer, got boolean"}, "max_items_boolean");
}

void test_not_for_parameters() {
    Files files = base();
    files["rules/actions/say.toml"] =
        "description = \"Say something.\"\n"  // 1
        "script = \"say.lua\"\n"              // 2
        "\n"                                  // 3
        "[params.words]\n"                    // 4
        "kind = \"text\"\n"                   // 5
        "alias = true\n"                      // 6
        "max_length = 10\n"                   // 7
        "\n"                                  // 8
        "[params.whom]\n"                     // 9
        "kind = \"list\"\n"                   // 10
        "items = \"reference\"\n"             // 11
        "max_items = 2\n";                    // 12
    files["rules/actions/say.lua"] = "function run(words, whom)\n  return {}\nend\n";
    expect(files,
           {"rules/actions/say.toml:6:1: 'alias' is not allowed for parameters",
            "rules/actions/say.toml:7:1: 'max_length' is not allowed for parameters",
            "rules/actions/say.toml:12:1: 'max_items' is not allowed for parameters"},
           "not_for_parameters");
}

// A size limit broken by an authored value, prefixed with the value's name, and by a default,
// unprefixed, as a default's other problems are.
void test_limits_broken() {
    Files files = base();
    files["rules/schema/npc.toml"] =
        "[values.epithet]\n"      // 1
        "kind = \"text\"\n"       // 2
        "max_length = 5\n"        // 3
        "\n"                      // 4
        "[values.names]\n"        // 5
        "kind = \"list\"\n"       // 6
        "items = \"text\"\n"      // 7
        "max_items = 1\n"         // 8
        "default = []\n";         // 9
    files["npcs/vesna.toml"] =
        "epithet = \"the archivist\"\n"   // 1
        "names = [\"Vesna\", \"V\"]\n";   // 2
    files["npcs/otto.toml"] = "epithet = \"\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\"\n";  // five code points: accepted
    files["scenes/gate.toml"] = "title = \"The Gate\"\n";
    expect(files,
           {"npcs/vesna.toml:1:11: epithet: the text is 13 characters long, above the maximum 5",
            "npcs/vesna.toml:2:9: names: the list has 2 items, above the maximum 1"},
           "authored_limits");

    files["rules/schema/npc.toml"] =
        "[values.epithet]\n"           // 1
        "kind = \"text\"\n"            // 2
        "max_length = 3\n"             // 3
        "default = \"nobody\"\n"       // 4
        "\n"                           // 5
        "[values.names]\n"             // 6
        "kind = \"list\"\n"            // 7
        "items = \"text\"\n"           // 8
        "max_items = 0\n"              // 9
        "default = [\"x\"]\n";         // 10
    files.erase("npcs/vesna.toml");
    files.erase("npcs/otto.toml");
    expect(files,
           {"rules/schema/npc.toml:4:11: the text is 6 characters long, above the maximum 3",
            "rules/schema/npc.toml:10:11: the list has 1 items, above the maximum 0"},
           "default_limits");
}

// --- seen_through ----------------------------------------------------------------------------

// The fact's file is not checked against fact.toml when fact.toml has a problem of its own, its
// seen_through's included (the partial build, design section 18).
const char* const fact_unchecked = "setting/facts/prince.toml:1:1: depends on rules/schema/fact.toml";

// fact.toml names `knows`; the players are Wren (a character) and, with `two_kinds`, Tom (a
// hireling), whose schema is `hireling`.
Files seen_through(bool two_kinds, const std::string& hireling) {
    Files files = base();
    files["rules/schema/fact.toml"] =
        "audience = \"storyteller\"\n"  // 1
        "seen_through = \"knows\"\n"    // 2
        "\n"                            // 3
        "[values.text]\n"               // 4
        "kind = \"text\"\n";            // 5
    if (two_kinds) {
        files["experience.toml"] =
            "name = \"Keys\"\n"
            "start = \"scene.gate\"\n"
            "storyteller = \"You are the Storyteller.\"\n"
            "players = [\"character.wren\", \"hireling.tom\"]\n";
        files["rules/schema/hireling.toml"] = hireling;
        files["hirelings/tom.toml"] = "name = \"Tom\"\n";
    }
    return files;
}

const char* const hireling_without_knows =
    "[values.name]\n"
    "kind = \"text\"\n";

void test_seen_through_good() {
    Game game = expect(seen_through(false, ""), {}, "seen_through_one_kind");
    CHECK_EQ(game.schema.kinds.at("fact").seen_through, "knows");
    game = expect(seen_through(true,
                               "[values.name]\n"
                               "kind = \"text\"\n"
                               "\n"
                               "[values.knows]\n"
                               "kind = \"list\"\n"
                               "items = \"reference\"\n"
                               "default = []\n"),
                  {}, "seen_through_two_kinds");
    CHECK_EQ(game.schema.kinds.at("fact").seen_through, "knows");
}

void test_seen_through_problems() {
    // The hireling's kind lacks the list: one problem, for that kind alone.
    Game game = expect(seen_through(true, hireling_without_knows),
                       {"rules/schema/fact.toml:2:16: 'seen_through' names 'knows', which is not a list of references in "
                        "kind 'hireling'"},
                       "seen_through_one_kind_lacks", {fact_unchecked});
    CHECK_EQ(game.schema.kinds.at("fact").seen_through, "");

    // A list of texts is not a list of references; nor is a reference.
    expect(seen_through(true,
                        "[values.name]\n"
                        "kind = \"text\"\n"
                        "\n"
                        "[values.knows]\n"
                        "kind = \"list\"\n"
                        "items = \"text\"\n"
                        "default = []\n"),
           {"rules/schema/fact.toml:2:16: 'seen_through' names 'knows', which is not a list of references in kind "
            "'hireling'"},
           "seen_through_list_of_texts", {fact_unchecked});
    expect(seen_through(true,
                        "[values.name]\n"
                        "kind = \"text\"\n"
                        "\n"
                        "[values.knows]\n"
                        "kind = \"reference\"\n"
                        "default = \"fact.prince\"\n"),
           {"rules/schema/fact.toml:2:16: 'seen_through' names 'knows', which is not a list of references in kind "
            "'hireling'"},
           "seen_through_reference", {fact_unchecked});

    // Both kinds lack it: one problem each, in kind order.
    Files files = seen_through(true, hireling_without_knows);
    files["rules/schema/fact.toml"].replace(files["rules/schema/fact.toml"].find("\"knows\""), 7, "\"secrets\"");
    expect(files,
           {"rules/schema/fact.toml:2:16: 'seen_through' names 'secrets', which is not a list of references in kind "
            "'character'",
            "rules/schema/fact.toml:2:16: 'seen_through' names 'secrets', which is not a list of references in kind "
            "'hireling'"},
           "seen_through_both_lack", {fact_unchecked});

    // Not a text.
    files = seen_through(false, "");
    files["rules/schema/fact.toml"].replace(files["rules/schema/fact.toml"].find("\"knows\""), 7, "3");
    expect(files, {"rules/schema/fact.toml:2:16: expected text, got integer"}, "seen_through_not_text", {fact_unchecked});

    // A kind that no player plays need not hold the list.
    files = seen_through(false, "");
    files["rules/schema/npc.toml"] = npc("");
    expect(files, {}, "seen_through_other_kinds");
}

// The hireling's schema file has a problem of its own: a note in place of the check against it,
// and the check against the character's schema is still made.
void test_seen_through_note() {
    const std::string broken = std::string(hireling_without_knows) + "mood = \"grim\"\n";
    expect(seen_through(true, broken), {"rules/schema/hireling.toml:3:1: unknown key 'mood'"}, "seen_through_note",
           {"hirelings/tom.toml:1:1: depends on rules/schema/hireling.toml",
            "rules/schema/fact.toml:2:16: depends on rules/schema/hireling.toml"});

    Files files = seen_through(true, broken);
    files["rules/schema/fact.toml"].replace(files["rules/schema/fact.toml"].find("\"knows\""), 7, "\"secrets\"");
    expect(files,
           {"rules/schema/fact.toml:2:16: 'seen_through' names 'secrets', which is not a list of references in kind "
            "'character'",
            "rules/schema/hireling.toml:3:1: unknown key 'mood'"},
           "seen_through_note_and_problem",
           {"hirelings/tom.toml:1:1: depends on rules/schema/hireling.toml",
            "rules/schema/fact.toml:2:16: depends on rules/schema/hireling.toml", fact_unchecked});
}

}  // namespace

int main() {
    test_good_keys();
    test_creatable();
    test_index();
    test_pronoun_and_voice();
    test_fade();
    test_names_an_unusable_value();
    test_alias();
    test_max_length();
    test_max_items();
    test_not_for_parameters();
    test_limits_broken();
    test_seen_through_good();
    test_seen_through_problems();
    test_seen_through_note();
    return test_result();
}
