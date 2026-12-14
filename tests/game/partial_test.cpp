// The partial build (BRIEF-S5-05; design section 18, D-026): a file with a problem of its own is left
// out, its ID still resolves, a check in another file that needs what it says becomes one note for
// each pair of files, and everything else is checked as usual. Experiences are built in memory from
// a small good one (base()), and every build is made twice, to check that with `notes` null the
// problems are the same.
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/problem.hpp"
#include "support.hpp"

namespace {

using namespace engine;
using game_test::Files;
using game_test::expect_notes;
using game_test::expect_problems;
using game_test::formatted;
using game_test::make_experience;

Files base() {
    Files f;
    f["experience.toml"] =
        "name = \"Partial\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.marcus\"]\n";
    f["rules/schema/character.toml"] =
        "[values.name]\n"       // 1
        "kind = \"text\"\n"     // 2
        "\n"                    // 3
        "[values.hunger]\n"     // 4
        "kind = \"integer\"\n"  // 5
        "min = 0\n"             // 6
        "max = 5\n"             // 7
        "default = 1\n";        // 8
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
    f["characters/marcus.toml"] =
        "# The player's character.\n"  // 1
        "name = \"Marcus\"\n"          // 2
        "hunger = 2\n";                // 3
    f["characters/guard.toml"] = "name = \"Gate Guard\"\n";
    f["scenes/gate.toml"] =
        "title = \"The Gate\"\n"
        "cast = [\"character.marcus\", \"character.guard\"]\n";
    f["facts/prince.toml"] = "text = \"The Prince rules here.\"\n";
    return f;
}

// A character schema whose `name` is declared with a kind that does not exist: a problem of its own.
const char* const kBrokenCharacterSchema =
    "[values.name]\n"       // 1
    "kind = \"words\"\n"    // 2
    "\n"                    // 3
    "[values.hunger]\n"     // 4
    "kind = \"integer\"\n"  // 5
    "min = 0\n"             // 6
    "max = 5\n"             // 7
    "default = 1\n";        // 8

const char* const kSchemaProblem = "rules/schema/character.toml:2:8: unknown kind 'words'";

// Characters that a clean schema finds three problems in: Marcus's hunger above its maximum and a
// value the kind does not declare, and the guard's missing name.
Files with_bad_characters(Files f) {
    f["characters/marcus.toml"] =
        "# The player's character.\n"  // 1
        "name = \"Marcus\"\n"          // 2
        "hunger = 9\n"                 // 3
        "mood = \"calm\"\n";           // 4
    f["characters/guard.toml"] = "# Nothing but a comment.\n";
    return f;
}

struct Built {
    std::vector<Problem> problems;
    std::vector<Note> notes;
};

Built build(const Files& files, const char* test) {
    const Experience exp = make_experience(files);
    Built b;
    build_game(exp, b.problems, &b.notes);
    std::vector<Problem> without_notes;
    build_game(exp, without_notes);
    expect_problems(without_notes, formatted(b.problems), test);  // the same build with `notes` null
    return b;
}

void test_base_is_clean() {
    const Built b = build(base(), "base_is_clean");
    expect_problems(b.problems, {}, "base_is_clean");
    expect_notes(b.notes, {}, "base_is_clean");
}

// With the schema clean, the characters' values are checked and their problems found.
void test_clean_schema_checks_values() {
    const Built b = build(with_bad_characters(base()), "clean_schema_checks_values");
    expect_problems(b.problems,
                    {"characters/guard.toml:1:1: missing value 'name'",
                     "characters/marcus.toml:3:10: hunger: 9 is above the maximum 5",
                     "characters/marcus.toml:4:1: 'mood' is not a value of kind 'character'"},
                    "clean_schema_checks_values");
    expect_notes(b.notes, {}, "clean_schema_checks_values");
}

// The same characters with the schema broken: one note per character file, at its first key (or at
// 1:1 when it has none), and no problem in either. Marcus's three checks that needed the schema add
// no second note.
void test_schema_with_problem_gives_notes() {
    Files f = with_bad_characters(base());
    f["rules/schema/character.toml"] = kBrokenCharacterSchema;
    const Built b = build(f, "schema_with_problem_gives_notes");
    expect_problems(b.problems, {kSchemaProblem}, "schema_with_problem_gives_notes");
    expect_notes(b.notes,
                 {"characters/guard.toml:1:1: depends on rules/schema/character.toml",
                  "characters/marcus.toml:2:1: depends on rules/schema/character.toml"},
                 "schema_with_problem_gives_notes");
}

// A schema emptied by a syntax error has problems too, so its kind's entities get notes.
void test_unreadable_schema_gives_notes() {
    Files f = base();
    f["rules/schema/character.toml"] = "[values.name\nkind = \"text\"\n";
    const Built b = build(f, "unreadable_schema_gives_notes");
    CHECK_EQ(b.problems.size(), std::size_t{1});
    if (!b.problems.empty()) CHECK_EQ(b.problems[0].pos.file, std::string("rules/schema/character.toml"));
    expect_notes(b.notes,
                 {"characters/guard.toml:1:1: depends on rules/schema/character.toml",
                  "characters/marcus.toml:2:1: depends on rules/schema/character.toml"},
                 "unreadable_schema_gives_notes");
}

// A reference to an entity whose file has problems still resolves, since IDs come from paths: the
// scene's cast, experience.toml's players and start give no "unknown reference", and nothing needs
// what the broken file says, so there is no note.
void test_reference_to_broken_file_resolves() {
    Files f = base();
    f["characters/marcus.toml"] = "name = \"Marcus\"\nhunger = [2\n";
    f["scenes/gate.toml"] = "title = \"The Gate\"\ncast = [\"character.marcus\"]\n";
    f["experience.toml"] =
        "name = \"Partial\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.marcus\", \"character.guard\"]\n";
    const Built b = build(f, "reference_to_broken_file_resolves");
    CHECK_EQ(b.problems.size(), std::size_t{1});
    if (!b.problems.empty()) CHECK_EQ(b.problems[0].pos.file, std::string("characters/marcus.toml"));
    expect_notes(b.notes, {}, "reference_to_broken_file_resolves");

    // The start scene's own file broken: start still names a scene.
    Files g = base();
    g["scenes/gate.toml"] = "title = \"The Gate\"\ncast = [\"character.marcus\" \"character.guard\"]\n";
    const Built c = build(g, "start_scene_broken");
    CHECK_EQ(c.problems.size(), std::size_t{1});
    if (!c.problems.empty()) CHECK_EQ(c.problems[0].pos.file, std::string("scenes/gate.toml"));
    expect_notes(c.notes, {}, "start_scene_broken");
}

// An entity file whose schema is clean is still checked fully next to the ones whose schema is
// broken, and its references to them resolve.
void test_clean_kind_checked_beside_broken() {
    Files f = with_bad_characters(base());
    f["rules/schema/character.toml"] = kBrokenCharacterSchema;
    f["facts/prince.toml"] = "text = 3\n";
    f["scenes/gate.toml"] = "title = \"The Gate\"\ncast = [\"character.marcus\", \"character.nobody\"]\n";
    const Built b = build(f, "clean_kind_checked_beside_broken");
    expect_problems(b.problems,
                    {"facts/prince.toml:1:8: expected text, got integer", kSchemaProblem,
                     "scenes/gate.toml:2:29: unknown reference 'character.nobody'"},
                    "clean_kind_checked_beside_broken");
    expect_notes(b.notes,
                 {"characters/guard.toml:1:1: depends on rules/schema/character.toml",
                  "characters/marcus.toml:2:1: depends on rules/schema/character.toml"},
                 "clean_kind_checked_beside_broken");
}

// Notes already in the vector stay where they are; this build's follow them, sorted.
void test_notes_appended() {
    Files f = base();
    f["rules/schema/character.toml"] = kBrokenCharacterSchema;
    const Experience exp = make_experience(f);
    std::vector<Problem> problems;
    std::vector<Note> notes = {Note{SourcePos{"zzz.toml", 9, 9}, "earlier.toml"}};
    build_game(exp, problems, &notes);
    expect_notes(notes,
                 {"zzz.toml:9:9: depends on earlier.toml",
                  "characters/guard.toml:1:1: depends on rules/schema/character.toml",
                  "characters/marcus.toml:2:1: depends on rules/schema/character.toml"},
                 "notes_appended");
}

}  // namespace

int main() {
    test_base_is_clean();
    test_clean_schema_checks_values();
    test_schema_with_problem_gives_notes();
    test_unreadable_schema_gives_notes();
    test_reference_to_broken_file_resolves();
    test_clean_kind_checked_beside_broken();
    test_notes_appended();
    return test_result();
}
