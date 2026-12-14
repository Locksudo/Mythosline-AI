// The five fixed warnings (BRIEF-S5-07; design section 18, D-060): each at its place, and no other,
// on experiences built in memory and on disk; the two that look across the whole experience
// withheld while any file has a problem, and the others only in the file with the problem; and no
// warning 1 for what the experience names by other means than a reference.
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "support.hpp"

#ifndef GAME_TEST_TMP
#error "GAME_TEST_TMP must name the build-tree folder for this test's temporary directories"
#endif

namespace {

namespace fs = std::filesystem;
using namespace engine;
using game_test::Files;
using game_test::make_experience;

const char* const experience_head =
    "name = \"Warned\"\n"                           // 1
    "start = \"scene.gate\"\n"                      // 2
    "storyteller = \"You are the Storyteller.\"\n"  // 3
    "players = [\"character.wren\"]\n"              // 4
    "\n";                                           // 5

const char* const all_owners =
    "[owners]\n"                              // 6
    "\"experience.toml\" = \"lead-agent\"\n"  // 7
    "rules = \"rules-agent\"\n"               // 8
    "setting = \"setting-agent\"\n"           // 9
    "scenes = \"scenes-agent\"\n"             // 10
    "characters = \"characters-agent\"\n";    // 11

// A small experience with nothing to warn of. Nothing names a schema or an action; the player
// character is named only in `players`, the start scene only as `start`, and the trait
// attribute.wits only as the name of a value the character schema declares. A schema's text is its
// declarations, so its empty default for `mood` is not an empty text.
Files base() {
    Files f;
    f["experience.toml"] = std::string(experience_head) + all_owners;
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.\"attribute.wits\"]\n"
        "kind = \"integer\"\n"
        "default = 1\n"
        "\n"
        "[values.knows]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n"
        "\n"
        "[values.mood]\n"
        "kind = \"text\"\n"
        "default = \"\"\n";
    f["rules/schema/attribute.toml"] =
        "[values.label]\n"
        "kind = \"text\"\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.cast]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n"
        "\n"
        "[values.exits]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n"
        "\n"
        "[values.tags]\n"
        "kind = \"list\"\n"
        "items = \"text\"\n"
        "default = []\n";
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n";
    f["rules/attributes/wits.toml"] = "label = \"Wits\"\n";
    f["rules/actions/check.toml"] =
        "description = \"A check.\"\n"
        "script = \"check.lua\"\n"
        "\n"
        "[params.character]\n"
        "kind = \"reference\"\n";
    f["rules/actions/check.lua"] = "function run(character)\n  return {}\nend\n";
    f["rules/tests/check.toml"] =
        "[[turn]]\n"
        "player = \"I try.\"\n"
        "model = [\n"
        "  { call = \"action.check\", args = { character = \"character.wren\" } },\n"
        "  { text = \"You manage it.\" },\n"
        "]\n";
    f["characters/wren.toml"] =
        "name = \"Wren\"\n"
        "knows = [\"fact.prince\"]\n";
    f["characters/marcus.toml"] = "name = \"Marcus\"\n";
    f["scenes/gate.toml"] =
        "title = \"The Gate\"\n"
        "cast = [\"character.marcus\"]\n";
    f["setting/facts/prince.toml"] = "text = \"The Prince rules here.\"\n";
    return f;
}

// Writes `files` under a fresh directory `name` of this test's folder, and returns it.
fs::path write_on_disk(const std::string& name, const Files& files) {
    const fs::path root = fs::path(u8"" GAME_TEST_TMP) / name;
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
    for (const auto& [path, text] : files) {
        const fs::path file = root / fs::path(path);
        fs::create_directories(file.parent_path());
        std::ofstream out(file, std::ios::binary);
        out << text;
    }
    return root;
}

// Builds `exp` and gives its warnings as "<file>:<line>:<column>: <message>", with the files that
// have problems: the builder's, and any in `script_problems` (as load_scripts would find them).
std::vector<std::string> warnings_of(const Experience& exp, const std::set<std::string>& script_problems = {}) {
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    std::set<std::string> with_problems = script_problems;
    for (const Problem& p : problems) with_problems.insert(p.pos.file);
    std::vector<std::string> out;
    for (const Warning& w : find_warnings(exp, game, with_problems)) {
        out.push_back(w.pos.file + ':' + std::to_string(w.pos.line) + ':' + std::to_string(w.pos.column) + ": " +
                      w.message);
    }
    return out;
}

void expect(const std::vector<std::string>& got, const std::vector<std::string>& expected, const char* test) {
    CHECK(got == expected);
    if (got != expected) {
        std::cerr << "  in " << test << '\n';
        for (const std::string& line : expected) std::cerr << "    expected: " << line << '\n';
        for (const std::string& line : got) std::cerr << "    got:      " << line << '\n';
    }
}

// The same files built in memory and on disk give the same warnings.
void expect_both(const std::string& name, const Files& files, const std::vector<std::string>& expected) {
    expect(warnings_of(make_experience(files)), expected, (name + " (in memory)").c_str());
    expect(warnings_of(load_experience(write_on_disk(name, files))), expected, (name + " (on disk)").c_str());
}

void test_none() {
    expect_both("none", base(), {});
}

void test_nothing_refers() {
    // Naming itself does not count, and neither does a test case.
    Files f = base();
    f["scenes/haven.toml"] =
        "title = \"The Haven\"\n"
        "exits = [\"scene.haven\"]\n";
    f["scenes/tests/haven.toml"] =
        "start = \"scene.haven\"\n"
        "\n"
        "[[turn]]\n"
        "player = \"I rest.\"\n"
        "model = [ { call = \"action.check\", args = { character = \"character.wren\" } } ]\n";
    expect_both("nothing_refers", f, {"scenes/haven.toml:1:1: nothing refers to this entity"});

    // Another file names it: as an item of a list of references,
    Files exits = f;
    exits["scenes/gate.toml"] += "exits = [\"scene.haven\"]\n";
    expect_both("referred_by_list", exits, {});

    // or as a schema's default, which names it from the schema file.
    Files by_default = f;
    by_default["rules/schema/character.toml"] +=
        "\n"
        "[values.home]\n"
        "kind = \"reference\"\n"
        "default = \"scene.haven\"\n";
    expect_both("referred_by_default", by_default, {});
}

void test_no_action_uses() {
    Files f = base();
    f["rules/actions/spare.lua"] = "function run()\n  return {}\nend\n";
    expect_both("no_action_uses", f, {"rules/actions/spare.lua:1:1: no action uses this script"});
}

void test_no_test_case_calls() {
    Files f = base();
    f["rules/actions/rest.toml"] =
        "description = \"Rest.\"\n"
        "script = \"check.lua\"\n"
        "\n"
        "[params.character]\n"
        "kind = \"reference\"\n";
    expect_both("no_test_case_calls", f, {"rules/actions/rest.toml:1:1: no test case calls this action"});
}

void test_empty_text() {
    // A value, an item of a list (any mix of spaces, tabs and line ends) and an action's description;
    // not experience.toml's own text, which is not an entity's.
    Files f = base();
    f["scenes/gate.toml"] =
        "title = \" \\t \"\n"
        "cast = [\"character.marcus\"]\n"
        "tags = [\"night\", \"\\n \"]\n";
    f["rules/actions/check.toml"] =
        "description = \"\"\n"
        "script = \"check.lua\"\n"
        "\n"
        "[params.character]\n"
        "kind = \"reference\"\n";
    f["experience.toml"] =
        "name = \"Warned\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \" \"\n"
        "players = [\"character.wren\"]\n"
        "\n" +
        std::string(all_owners);
    expect_both("empty_text", f,
                {
                    "rules/actions/check.toml:1:15: empty text",
                    "scenes/gate.toml:1:9: empty text",
                    "scenes/gate.toml:3:18: empty text",
                });
}

void test_no_owner() {
    // A directory and a file left out of the table: each at the table's header.
    Files f = base();
    f["experience.toml"] = std::string(experience_head) +
                           "[owners]\n"
                           "rules = \"rules-agent\"\n"
                           "setting = \"setting-agent\"\n"
                           "characters = \"characters-agent\"\n";
    expect_both("no_owner", f,
                {
                    "experience.toml:6:1: no owner for 'experience.toml'",
                    "experience.toml:6:1: no owner for 'scenes'",
                });

    // On disk, an entry the loader does not read is still one to own: a README.md, and a directory
    // holding nothing.
    const fs::path root = write_on_disk("no_owner_on_disk", base());
    std::ofstream(root / "README.md", std::ios::binary) << "About it.\n";
    fs::create_directories(root / "drafts");
    expect(warnings_of(load_experience(root)),
           {
               "experience.toml:6:1: no owner for 'README.md'",
               "experience.toml:6:1: no owner for 'drafts'",
           },
           "no_owner_on_disk");

    // No owners table: no owners, by design, and no warning.
    Files none = base();
    none["experience.toml"] = experience_head;
    expect_both("no_owners_table", none, {});
    const fs::path bare = write_on_disk("no_owners_table_readme", none);
    std::ofstream(bare / "README.md", std::ios::binary) << "About it.\n";
    expect(warnings_of(load_experience(bare)), {}, "no_owners_table_readme");
}

// One of each warning, and a fact with a problem of its own (a value its kind does not declare)
// and an empty text of its own.
Files all_five() {
    Files f = base();
    f["experience.toml"] = std::string(experience_head) +
                           "[owners]\n"
                           "rules = \"rules-agent\"\n"
                           "setting = \"setting-agent\"\n"
                           "scenes = \"scenes-agent\"\n"
                           "characters = \"characters-agent\"\n";
    f["scenes/haven.toml"] = "title = \"The Haven\"\n";
    f["rules/actions/spare.lua"] = "function run()\n  return {}\nend\n";
    f["rules/actions/rest.toml"] =
        "description = \"Rest.\"\n"
        "script = \"check.lua\"\n"
        "\n"
        "[params.character]\n"
        "kind = \"reference\"\n";
    f["scenes/gate.toml"] =
        "title = \"\"\n"
        "cast = [\"character.marcus\"]\n";
    return f;
}

void test_withheld() {
    const Files clean = all_five();
    expect_both("all_five", clean,
                {
                    "experience.toml:6:1: no owner for 'experience.toml'",
                    "rules/actions/rest.toml:1:1: no test case calls this action",
                    "rules/actions/spare.lua:1:1: no action uses this script",
                    "scenes/gate.toml:1:9: empty text",
                    "scenes/haven.toml:1:1: nothing refers to this entity",
                });

    // A problem in one file: the first and third are withheld everywhere, and the others only in
    // that file, whose empty text is not reported.
    Files broken = clean;
    broken["setting/facts/prince.toml"] =
        "text = \"\"\n"
        "colour = \"red\"\n";
    expect_both("withheld", broken,
                {
                    "experience.toml:6:1: no owner for 'experience.toml'",
                    "rules/actions/spare.lua:1:1: no action uses this script",
                    "scenes/gate.toml:1:9: empty text",
                });

    // A script with a problem of its own (as load_scripts reports one) is not given the second.
    expect(warnings_of(make_experience(clean), {"rules/actions/spare.lua"}),
           {
               "experience.toml:6:1: no owner for 'experience.toml'",
               "scenes/gate.toml:1:9: empty text",
           },
           "script_with_problem");

    // A problem in experience.toml withholds the fifth, which is given there.
    Files experience = clean;
    experience["experience.toml"] += "\ncolour = \"red\"\n";
    expect_both("experience_with_problem", experience,
                {
                    "rules/actions/spare.lua:1:1: no action uses this script",
                    "scenes/gate.toml:1:9: empty text",
                });
}

}  // namespace

int main() {
    test_none();
    test_nothing_refers();
    test_no_action_uses();
    test_no_test_case_calls();
    test_empty_text();
    test_no_owner();
    test_withheld();
    return test_result();
}
