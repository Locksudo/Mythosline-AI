// Stage six's two warnings (BRIEF-S6-17; design section 18, D-060; D-091, items 9 and 17):
// "names no entity", for a word shaped like an ID that names nothing, and "no pronoun", for an
// entity of a kind with a pronoun value that has none. Each at its place, with its words, and no
// other, on experiences built in memory and on disk, and on the command-line tests' warnings
// fixture; what is ID-shaped and what is not; what is not read for it; an entity made in play,
// which validate does not know; and neither warning in a file with a problem of its own, while
// both are given in the other files.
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

// experience.toml with `storyteller` on line 3 and, if `narrator` is not empty, `narrator` on line 5.
// No owners table, so no entry is warned of.
std::string experience(const std::string& storyteller, const std::string& narrator = "") {
    std::string text =
        "name = \"Warned\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"" + storyteller + "\"\n"
        "players = [\"character.wren\"]\n";
    if (!narrator.empty()) text += "narrator = \"" + narrator + "\"\n";
    return text;
}

// A small experience with nothing to warn of. Its people have a kind whose schema names a pronoun
// value, and the one person writes hers. The player character is named in `players`, the start
// scene as `start`, the fact by Wren's `knows` and the person by the gate's cast.
Files base() {
    Files f;
    f["experience.toml"] = experience("You are the Storyteller.");
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.knows]\n"
        "kind = \"list\"\n"
        "items = \"reference\"\n"
        "default = []\n"
        "\n"
        "[values.notes]\n"
        "kind = \"list\"\n"
        "items = \"text\"\n"
        "default = []\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.cast]\n"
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
    f["rules/schema/person.toml"] =
        "pronoun = \"pronoun\"\n"
        "\n"
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.pronoun]\n"
        "kind = \"text\"\n"
        "default = \"\"\n"
        "\n"
        "[values.about]\n"
        "kind = \"text\"\n"
        "default = \"\"\n";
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
    f["scenes/gate.toml"] =
        "title = \"The Gate\"\n"
        "cast = [\"character.wren\", \"person.sire\"]\n";
    f["setting/facts/prince.toml"] = "text = \"The Prince rules here.\"\n";
    f["setting/persons/sire.toml"] =
        "name = \"Lucretia\"\n"
        "pronoun = \"she\"\n";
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

// Builds `exp` and gives its warnings as "<file>:<line>:<column>: <message>", with every file that
// has a problem (the loader's are among the builder's).
std::vector<std::string> warnings_of(const Experience& exp) {
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    std::set<std::string> with_problems;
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

// The fixture of BRIEF-S6-17's choice 5, which validate's own test prints: a `storyteller` naming
// one entity that exists and one that does not; a text value naming a gone entity at the end of a
// sentence; a list of texts with one; words whose first part is no declared kind, which give
// nothing; and a kind with `pronoun`, with one entity that leaves it out, one that writes it empty
// and one that writes it. Stage five's five warnings are there too, unchanged.
void test_fixture() {
    expect(warnings_of(load_experience("../cli/fixtures/warnings")),
           {
               "experience.toml:8:1: names no entity 'person.prince'",
               "experience.toml:11:1: no owner for 'experience.toml'",
               "rules/actions/rest.toml:1:1: no test case calls this action",
               "rules/actions/unused.lua:1:1: no action uses this script",
               "scenes/haven.toml:1:1: nothing refers to this entity",
               "scenes/haven.toml:3:8: empty text",
               "setting/persons/ally.toml:5:11: empty text",
               "setting/persons/ally.toml:5:11: no pronoun: 'pronoun' is empty",
               "setting/persons/ally.toml:6:45: names no entity 'person.hunter'",
               "setting/persons/rival.toml:1:1: no pronoun: 'pronoun' is left out",
               "setting/persons/sire.toml:6:9: names no entity 'person.elder'",
           },
           "fixture");
}

void test_storyteller_and_narrator() {
    // At each key's line and column; each distinct word once for each text it is in, so
    // person.sheriff once in `storyteller`; and the entities that exist give nothing.
    Files f = base();
    f["experience.toml"] =
        experience("Wren is character.wren; the Sheriff is person.sheriff, and person.sheriff hunts her.",
                   "Never say fact.gone or person.sheriff aloud; the gate is scene.gate.");
    expect_both("storyteller_and_narrator", f,
                {
                    "experience.toml:3:1: names no entity 'person.sheriff'",
                    "experience.toml:5:1: names no entity 'fact.gone'",
                    "experience.toml:5:1: names no entity 'person.sheriff'",
                });
}

void test_text_values() {
    // A text value, at the value, the dot that ends its sentence dropped; each text of a list at
    // its item, a word given again in a second text; a reference value or list is not read as text.
    Files f = base();
    f["scenes/gate.toml"] =
        "title = \"The Gate, where character.wren waits for person.envoy.\"\n"
        "cast = [\"character.wren\", \"person.sire\"]\n"
        "tags = [\"night\", \"home of person.envoy\", \"watched by fact.spy and fact.spy\"]\n";
    expect_both("text_values", f,
                {
                    "scenes/gate.toml:1:9: names no entity 'person.envoy'",
                    "scenes/gate.toml:3:18: names no entity 'person.envoy'",
                    "scenes/gate.toml:3:42: names no entity 'fact.spy'",
                });
}

void test_id_shaped() {
    // A run of lower-case letters, digits, underscores and dots, taken whole, its end dots dropped,
    // is ID-shaped when it is two names joined by one dot and the first is a declared kind:
    // .fact.gone. is fact.gone, fact.x2_y is a name, and character.toml is ID-shaped since
    // `character` is a kind. Not ID-shaped: fact..double (two dots), fact.Gone (the run is "fact."),
    // Fact.upper (the run starts at "act"), 2fact.x and fact._x (not names), rules.schema.fact
    // (three names), clan.ventrue (no such kind) and e.g. (no kind `e`). scene.gate exists.
    Files f = base();
    f["setting/facts/prince.toml"] =
        "text = \"Kept by .fact.gone. and fact..double, fact.Gone, Fact.upper, 2fact.x, fact._x, fact.x2_y, "
        "rules.schema.fact, clan.ventrue, e.g. scene.gate.\"\n";
    f["characters/wren.toml"] =
        "name = \"Wren\"\n"
        "knows = [\"fact.prince\"]\n"
        "notes = [\"Her file is character.toml.\"]\n";
    expect_both("id_shaped", f,
                {
                    "characters/wren.toml:3:10: names no entity 'character.toml'",
                    "setting/facts/prince.toml:1:8: names no entity 'fact.gone'",
                    "setting/facts/prince.toml:1:8: names no entity 'fact.x2_y'",
                });

    // With a kind `e` declared, "e.g." is ID-shaped, and names nothing.
    Files with_e = f;
    with_e["rules/schema/e.toml"] =
        "[values.label]\n"
        "kind = \"text\"\n";
    expect_both("id_shaped_e", with_e,
                {
                    "characters/wren.toml:3:10: names no entity 'character.toml'",
                    "setting/facts/prince.toml:1:8: names no entity 'e.g'",
                    "setting/facts/prince.toml:1:8: names no entity 'fact.gone'",
                    "setting/facts/prince.toml:1:8: names no entity 'fact.x2_y'",
                });
}

void test_not_read() {
    // Schema files (a default an entity takes is not its file's text either), action files, scripts,
    // test cases and lint.toml are not read for it.
    Files f = base();
    f["rules/schema/fact.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.source]\n"
        "kind = \"text\"\n"
        "default = \"Told by fact.gone.\"\n";
    f["rules/actions/check.toml"] =
        "description = \"A check against fact.gone.\"\n"
        "script = \"check.lua\"\n"
        "\n"
        "[params.character]\n"
        "kind = \"reference\"\n";
    f["rules/actions/check.lua"] = "-- See fact.gone.\nfunction run(character)\n  return {}\nend\n";
    f["rules/tests/check.toml"] =
        "[[turn]]\n"
        "player = \"I ask about fact.gone.\"\n"
        "model = [\n"
        "  { call = \"action.check\", args = { character = \"character.wren\" } },\n"
        "  { text = \"Nobody speaks of fact.gone.\" },\n"
        "]\n";
    f["lint.toml"] =
        "[[rule]]\n"
        "files = \"nowhere/*.toml\"\n"
        "require = [\"text\"]\n"
        "message = \"See fact.gone.\"\n";
    expect_both("not_read", f, {});
}

void test_made_in_play() {
    // A test case's engine.create makes person.newcomer in play, but validate does not play test
    // cases, so the Storyteller's text that names it is given the warning.
    Files f = base();
    f["experience.toml"] = experience("Watch for person.newcomer.");
    f["scenes/tests/newcomer.toml"] =
        "[[turn]]\n"
        "player = \"Who is that?\"\n"
        "model = [\n"
        "  { call = \"engine.create\", args = { kind = \"person\", name = \"newcomer\", values = { name = \"Ilse\", "
        "pronoun = \"she\" } } },\n"
        "  { call = \"action.check\", args = { character = \"character.wren\" } },\n"
        "  { text = \"A stranger.\" },\n"
        "]\n";
    expect_both("made_in_play", f, {"experience.toml:3:1: names no entity 'person.newcomer'"});
}

void test_pronoun() {
    // Its own value or its schema's default, as built; blank once spaces, tabs and line ends are
    // trimmed: "is empty" at the value when the file writes it (with "empty text" there too), and
    // "is left out" at 1:1 when it does not. A kind whose default is not empty, and a kind with no
    // pronoun value, give nothing.
    Files f = base();
    f["rules/schema/contact.toml"] =
        "pronoun = \"pronoun\"\n"
        "\n"
        "[values.pronoun]\n"
        "kind = \"text\"\n"
        "default = \"they\"\n";
    f["scenes/gate.toml"] =
        "title = \"The Gate\"\n"
        "cast = [\"character.wren\", \"person.sire\", \"person.ally\", \"person.rival\", \"person.ghoul\", "
        "\"contact.fixer\", \"contact.mole\"]\n";
    f["setting/persons/ally.toml"] = "name = \"Beckett\"\n";
    f["setting/persons/rival.toml"] =
        "name = \"Vane\"\n"
        "pronoun = \"\"\n";
    f["setting/persons/ghoul.toml"] =
        "name = \"Renfield\"\n"
        "pronoun = \" \\t \"\n";
    f["setting/contacts/fixer.toml"] = "";
    f["setting/contacts/mole.toml"] = "pronoun = \"\"\n";
    expect_both("pronoun", f,
                {
                    "setting/contacts/mole.toml:1:11: empty text",
                    "setting/contacts/mole.toml:1:11: no pronoun: 'pronoun' is empty",
                    "setting/persons/ally.toml:1:1: no pronoun: 'pronoun' is left out",
                    "setting/persons/ghoul.toml:2:11: empty text",
                    "setting/persons/ghoul.toml:2:11: no pronoun: 'pronoun' is empty",
                    "setting/persons/rival.toml:2:11: empty text",
                    "setting/persons/rival.toml:2:11: no pronoun: 'pronoun' is empty",
                });
}

void test_file_with_problem() {
    // Neither warning in a file with a problem of its own (here a key its kind does not declare), in
    // an entity's file or in experience.toml; both are given in the other files all the same, since
    // neither looks across the whole experience.
    Files f = base();
    f["scenes/gate.toml"] =
        "title = \"The Gate, where person.envoy waits.\"\n"
        "cast = [\"character.wren\", \"person.sire\", \"person.ally\", \"person.rival\"]\n";
    f["setting/persons/ally.toml"] =
        "name = \"Beckett\"\n"
        "about = \"Owes fact.debt.\"\n"
        "colour = \"red\"\n";
    f["setting/persons/rival.toml"] =
        "name = \"Vane\"\n"
        "about = \"Hunts person.envoy.\"\n";
    expect_both("problem_elsewhere", f,
                {
                    "scenes/gate.toml:1:9: names no entity 'person.envoy'",
                    "setting/persons/rival.toml:1:1: no pronoun: 'pronoun' is left out",
                    "setting/persons/rival.toml:2:9: names no entity 'person.envoy'",
                });

    Files broken_experience = f;
    broken_experience["experience.toml"] = experience("Watch for person.envoy.", "Never name fact.debt.") +
                                           "colour = \"red\"\n";
    expect_both("problem_in_experience", broken_experience,
                {
                    "scenes/gate.toml:1:9: names no entity 'person.envoy'",
                    "setting/persons/rival.toml:1:1: no pronoun: 'pronoun' is left out",
                    "setting/persons/rival.toml:2:9: names no entity 'person.envoy'",
                });
}

void test_partial_build() {
    // With a problem in the person schema, every person is left out of the build: none is given
    // either warning, since which of its values are texts, and what its pronoun is as built, are
    // the schema's to say; and a text elsewhere naming one is given nothing, since its ID resolves.
    Files f = base();
    f["rules/schema/person.toml"] += "\n[values.mood]\nkind = \"colour\"\n";
    f["scenes/gate.toml"] =
        "title = \"The Gate, where person.sire waits for person.envoy.\"\n"
        "cast = [\"character.wren\", \"person.sire\"]\n";
    f["setting/persons/sire.toml"] =
        "name = \"Lucretia\"\n"
        "about = \"Sire of person.elder.\"\n";
    expect_both("partial_build", f, {"scenes/gate.toml:1:9: names no entity 'person.envoy'"});
}

}  // namespace

int main() {
    test_none();
    test_fixture();
    test_storyteller_and_narrator();
    test_text_values();
    test_id_shaped();
    test_not_read();
    test_made_in_play();
    test_pronoun();
    test_file_with_problem();
    test_partial_build();
    return test_result();
}
