// experience.toml's `scene` (BRIEF-S6-01; design sections 7 and 8, D-076): the reference value
// that holds the current scene. Every problem validate gives for it, each at its line and column;
// notes in place of the checks that need a file with problems; an experience without it builds as
// before, with no Game::scene; and the entity it names is not given "nothing refers to this entity".
#include <algorithm>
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

const char* const head =
    "name = \"Scene\"\n"                            // 1
    "start = \"scene.gate\"\n"                      // 2
    "storyteller = \"You are the Storyteller.\"\n"  // 3
    "players = [\"character.wren\"]\n";             // 4

const char* const good_scene = "scene = { of = \"chronicle.main\", value = \"scene\" }\n";  // 5

Files base(const std::string& scene_line = good_scene) {
    Files f;
    f["experience.toml"] = std::string(head) + scene_line;
    f["rules/schema/chronicle.toml"] =
        "[values.scene]\n"        // 1
        "kind = \"reference\"\n"  // 2
        "storyteller = true\n"    // 3
        "\n"                      // 4
        "[values.night]\n"        // 5
        "kind = \"integer\"\n"    // 6
        "default = 1\n";          // 7
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.home]\n"
        "kind = \"reference\"\n"
        "default = \"scene.court\"\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n";
    f["chronicle/main.toml"] = "scene = \"scene.gate\"\n";
    f["characters/wren.toml"] = "name = \"Wren\"\n";
    f["scenes/gate.toml"] = "title = \"The Gate\"\n";
    f["scenes/court.toml"] = "title = \"The Court\"\n";
    return f;
}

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

std::string at(const std::string& where, const std::string& message) {
    return "experience.toml:" + where + ": " + message;
}

void test_good() {
    const Game game = expect(base(), {}, "good");
    CHECK(game.scene.has_value());
    if (game.scene) {
        CHECK_EQ(game.scene->of, "chronicle.main");
        CHECK_EQ(game.scene->value, "scene");
    }
    // Any entity but a schema or an action may hold it, a scene's included.
    Files files = base("scene = { of = \"character.wren\", value = \"home\" }\n");
    files["rules/schema/character.toml"].replace(files["rules/schema/character.toml"].find("scene.court"), 11,
                                                 "scene.gate");
    const Game wren = expect(files, {}, "held_by_character");
    CHECK(wren.scene.has_value() && wren.scene->of == "character.wren" && wren.scene->value == "home");
}

void test_without() {
    const Game game = expect(base(""), {}, "without");
    CHECK(!game.scene.has_value());
    CHECK_EQ(game.start_scene, "scene.gate");
}

void test_shape() {
    expect(base("scene = \"chronicle.main\"\n"), {at("5:1", "'scene' must be a table with 'of' and 'value'")},
           "not_a_table");
    expect(base("scene = [\"chronicle.main\", \"scene\"]\n"), {at("5:1", "'scene' must be a table with 'of' and 'value'")},
           "an_array");
    Game game = expect(base("scene = { of = \"chronicle.main\" }\n"), {at("5:9", "missing key 'value'")}, "missing_value");
    CHECK(!game.scene.has_value());
    expect(base("scene = { value = \"scene\" }\n"), {at("5:9", "missing key 'of'")}, "missing_of");
    expect(base("scene = {}\n"), {at("5:9", "missing key 'of'"), at("5:9", "missing key 'value'")}, "missing_both");
    expect(base("scene = { of = \"chronicle.main\", value = \"scene\", at = \"x\" }\n"), {at("5:51", "unknown key 'at'")},
           "unknown_key");
    expect(base("scene = { of = 3, value = \"scene\" }\n"), {at("5:16", "expected reference, got integer")}, "of_not_text");
    expect(base("scene = { of = \"chronicle.main\", value = 3 }\n"), {at("5:42", "expected text, got integer")},
           "value_not_text");
}

void test_of() {
    expect(base("scene = { of = \"chronicle.other\", value = \"scene\" }\n"),
           {at("5:16", "unknown reference 'chronicle.other'")}, "of_unknown");
    expect(base("scene = { of = \"schema.chronicle\", value = \"scene\" }\n"),
           {at("5:16", "'schema.chronicle' is a schema, which cannot hold the scene")}, "of_schema");
    Files files = base("scene = { of = \"action.move\", value = \"scene\" }\n");
    files["rules/actions/move.toml"] = "description = \"Move.\"\nscript = \"move.lua\"\n";
    files["rules/actions/move.lua"] = "function run()\n  return {}\nend\n";
    expect(files, {at("5:16", "'action.move' is an action, which cannot hold the scene")}, "of_action");
}

void test_value() {
    expect(base("scene = { of = \"chronicle.main\", value = \"night\" }\n"),
           {at("5:42", "'scene' names 'night', which is not a reference value of kind 'chronicle'")}, "value_integer");
    expect(base("scene = { of = \"chronicle.main\", value = \"where\" }\n"),
           {at("5:42", "'scene' names 'where', which is not a reference value of kind 'chronicle'")}, "value_undeclared");
    expect(base("scene = { of = \"scene.gate\", value = \"title\" }\n"),
           {at("5:38", "'scene' names 'title', which is not a reference value of kind 'scene'")}, "value_on_a_scene");
}

void test_must_start_as_start() {
    Files files = base();
    files["chronicle/main.toml"] = "scene = \"scene.court\"\n";
    expect(files,
           {at("5:42", "the current scene, chronicle.main.scene, must start as 'scene.gate', the experience's start")},
           "file_names_another_scene");

    // From the schema's default, when the entity's file leaves the value out.
    files = base("scene = { of = \"character.wren\", value = \"home\" }\n");
    expect(files,
           {at("5:42", "the current scene, character.wren.home, must start as 'scene.gate', the experience's start")},
           "default_names_another_scene");

    // Nothing is said of it when `start` has a problem of its own.
    files = base();
    files["experience.toml"].replace(files["experience.toml"].find("\"scene.gate\""), 12, "\"scene.nowhere\"");
    expect(files, {at("2:9", "unknown reference 'scene.nowhere'")}, "start_has_a_problem");
}

// A check that needs a file with problems gives a note in its place.
void test_notes() {
    Files files = base();
    files["rules/schema/chronicle.toml"] += "\n[values.mood]\nkind = \"feeling\"\n";
    expect(files, {"rules/schema/chronicle.toml:10:8: unknown kind 'feeling'"}, "schema_has_a_problem",
           {"chronicle/main.toml:1:1: depends on rules/schema/chronicle.toml",
            "experience.toml:5:42: depends on rules/schema/chronicle.toml"});

    files = base();
    files["chronicle/main.toml"] = "scene = \"scene.court\"\nweather = \"rain\"\n";
    expect(files, {"chronicle/main.toml:2:1: 'weather' is not a value of kind 'chronicle'"}, "entity_has_a_problem",
           {"experience.toml:5:42: depends on chronicle/main.toml"});
}

// "nothing refers to this entity" is not given to the entity `scene` names; without `scene`, the
// same entity, named by nothing else, is given it.
void test_warning() {
    for (const bool named : {true, false}) {
        const Experience exp = make_experience(base(named ? good_scene : ""));
        std::vector<Problem> problems;
        const Game game = build_game(exp, problems);
        CHECK(problems.empty());
        std::vector<std::string> warned;
        for (const Warning& w : find_warnings(exp, game, {})) {
            if (w.message == "nothing refers to this entity") warned.push_back(w.pos.file);
        }
        const bool chronicle = std::find(warned.begin(), warned.end(), "chronicle/main.toml") != warned.end();
        CHECK_EQ(chronicle, !named);
    }
}

}  // namespace

int main() {
    test_good();
    test_without();
    test_shape();
    test_of();
    test_value();
    test_must_start_as_start();
    test_notes();
    test_warning();
    return test_result();
}
