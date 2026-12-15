// experience.toml's last three stage-six keys (BRIEF-S6-08; design sections 7, 15 and 16): the
// narrator's text, the status lines and [session]. The fixture `sessions` builds with no problem and
// its Game holds what it says; the fixture with the three keys taken out builds with all three
// empty; and every problem validate gives for them, each at its line and column, on experiences
// built in memory, with a note in place of each check that needs a file with problems.
#include <filesystem>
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
using game_test::expect_notes;
using game_test::expect_problems;
using game_test::make_experience;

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

bool same(const StatusDecl& line, const char* label, const char* of, const char* value) {
    return line.label == label && line.of == of && line.value == value;
}

// --- The fixture ------------------------------------------------------------------------------

void test_fixture() {
    const Experience exp = load_experience("fixtures/sessions");
    std::vector<Problem> problems;
    std::vector<Note> notes;
    const Game game = build_game(exp, problems, &notes);
    expect_problems(problems, {}, "fixture");
    CHECK(notes.empty());

    CHECK_EQ(game.narrator,
             "Write in the second person and the present tense, in British English, in a few short paragraphs. "
             "End each beat on what the players' characters face next.\n");
    CHECK_EQ(game.status.size(), 5u);
    if (game.status.size() == 5) {
        CHECK(same(game.status[0], "Hunger", "player", "hunger"));
        CHECK(same(game.status[1], "Clan", "player", "clan"));
        CHECK(same(game.status[2], "Night", "chronicle.main", "night"));
        CHECK(same(game.status[3], "Scene", "scene", "title"));
        CHECK(same(game.status[4], "Marcus", "character.marcus", "attitude"));
    }
    CHECK(game.session.has_value());
    if (game.session) {
        CHECK_EQ(game.session->opening, "action.wake");
        CHECK_EQ(game.session->closing, "action.dawn");
        CHECK_EQ(game.session->record, "session_record");
    }
    // What the fixture adds besides the three keys.
    const KindSchema& record = game.schema.kinds.at("session_record");
    CHECK(record.creatable);
    CHECK_EQ(record.index, "title");
    CHECK(game.actions.at("action.wake").params.empty());
    CHECK(game.actions.at("action.dawn").params.empty());
    CHECK(game.actions.at("action.wake").audience == Audience::Everyone);
}

// A copy of the fixture, in a scratch directory under the build tree, with experience.toml as
// `made` has it, which is the same file without the three keys.
void test_fixture_without_keys() {
    const fs::path root = fs::path(u8"" GAME_TEST_TMP) / "without_keys";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root);
    fs::copy("fixtures/sessions", root, fs::copy_options::recursive);
    fs::copy_file("fixtures/made/experience.toml", root / "experience.toml", fs::copy_options::overwrite_existing);

    const Experience exp = load_experience(root);
    std::vector<Problem> problems;
    std::vector<Note> notes;
    const Game game = build_game(exp, problems, &notes);
    expect_problems(problems, {}, "fixture_without_keys");
    CHECK(notes.empty());
    CHECK(game.narrator.empty());
    CHECK(game.status.empty());
    CHECK(!game.session.has_value());
    CHECK_EQ(game.players.size(), 2u);
    CHECK(game.actions.count("action.wake") == 1);
    fs::remove_all(fs::path(u8"" GAME_TEST_TMP), ec);
}

// --- Problems, in a small experience built in memory ---------------------------------------------

// Two player characters of the kind `character` and one of the kind `ghoul`; a scene; a chronicle;
// a creatable kind `record` and a kind `note` that is not; actions wake and dawn with no
// parameters, and feed with one. experience.toml is `head` and then `tail`, from line 5.
const char* const head =
    "name = \"Keys\"\n"                                                     // 1
    "start = \"scene.gate\"\n"                                              // 2
    "storyteller = \"You are the Storyteller.\"\n"                          // 3
    "players = [\"character.wren\", \"ghoul.renfield\", \"character.ash\"]\n";  // 4

Files base(const std::string& tail) {
    Files f;
    f["experience.toml"] = std::string(head) + tail;
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n"
        "\n"
        "[values.hunger]\n"
        "kind = \"integer\"\n"
        "default = 1\n";
    f["rules/schema/ghoul.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n";
    f["rules/schema/chronicle.toml"] =
        "[values.night]\n"
        "kind = \"integer\"\n"
        "default = 1\n";
    f["rules/schema/record.toml"] =
        "creatable = true\n"
        "\n"
        "[values.title]\n"
        "kind = \"text\"\n";
    f["rules/schema/note.toml"] =
        "[values.text]\n"
        "kind = \"text\"\n";
    f["rules/actions/wake.toml"] = "description = \"Wake.\"\nscript = \"wake.lua\"\n";
    f["rules/actions/wake.lua"] = "function run() return {} end\n";
    f["rules/actions/dawn.toml"] = "description = \"Dawn.\"\nscript = \"dawn.lua\"\n";
    f["rules/actions/dawn.lua"] = "function run() return {} end\n";
    f["rules/actions/feed.toml"] =
        "description = \"Feed.\"\n"
        "script = \"feed.lua\"\n"
        "\n"
        "[params.amount]\n"
        "kind = \"integer\"\n";
    f["rules/actions/feed.lua"] = "function run(amount) return {} end\n";
    f["characters/wren.toml"] = "name = \"Wren\"\n";
    f["characters/ash.toml"] = "name = \"Ash\"\n";
    f["ghouls/renfield.toml"] = "name = \"Renfield\"\n";
    f["scenes/gate.toml"] = "title = \"The Gate\"\n";
    f["chronicle/main.toml"] = "night = 2\n";
    return f;
}

std::string at(const std::string& where, const std::string& message) {
    return "experience.toml:" + where + ": " + message;
}

const char* const good_session =
    "[session]\n"                  // 5
    "opening = \"action.wake\"\n"  // 6
    "closing = \"action.dawn\"\n"  // 7
    "record = \"record\"\n";       // 8

// One [[status]] table from line 5: `label`, `of` and `value` as written (each a whole line, or
// left out when empty), then `extra`.
std::string status(const std::string& label, const std::string& of, const std::string& value,
                   const std::string& extra = "") {
    std::string out = "[[status]]\n";
    if (!label.empty()) out += "label = " + label + "\n";
    if (!of.empty()) out += "of = " + of + "\n";
    if (!value.empty()) out += "value = " + value + "\n";
    return out + extra;
}

void test_small_good() {
    const Game game = expect(base(std::string("narrator = \"Be brief.\"\n") + good_session +
                                  "\n"
                                  "[[status]]\n"
                                  "label = \"Name\"\n"
                                  "of = \"player\"\n"
                                  "value = \"name\"\n"
                                  "\n"
                                  "[[status]]\n"
                                  "label = \"Night\"\n"
                                  "of = \"chronicle.main\"\n"
                                  "value = \"night\"\n"
                                  "\n"
                                  "[[status]]\n"
                                  "label = \"Where\"\n"
                                  "of = \"scene\"\n"
                                  "value = \"title\"\n"),
                             {}, "small_good");
    CHECK_EQ(game.narrator, "Be brief.");
    CHECK_EQ(game.status.size(), 3u);
    if (game.status.size() == 3) {
        CHECK(same(game.status[0], "Name", "player", "name"));
        CHECK(same(game.status[1], "Night", "chronicle.main", "night"));
        CHECK(same(game.status[2], "Where", "scene", "title"));
    }
    CHECK(game.session.has_value());
    if (game.session) {
        CHECK_EQ(game.session->opening, "action.wake");
        CHECK_EQ(game.session->closing, "action.dawn");
        CHECK_EQ(game.session->record, "record");
    }

    // An empty array of status lines is no status line; the same table written inline is the same.
    const Game inline_session = expect(
        base("status = []\nsession = { opening = \"action.wake\", closing = \"action.wake\", record = \"record\" }\n"),
        {}, "small_inline");
    CHECK(inline_session.status.empty());
    CHECK(inline_session.session.has_value());
}

void test_narrator_problem() {
    const Game game = expect(base("narrator = 3\n"), {at("5:12", "expected text, got integer")}, "narrator_type");
    CHECK(game.narrator.empty());
}

void test_status_problems() {
    // Not an array of tables.
    expect(base("status = 1\n"), {at("5:1", "'status' must be an array of tables")}, "status_type");
    expect(base("status = [1, \"x\"]\n"),
           {at("5:11", "'status' must be an array of tables"), at("5:14", "'status' must be an array of tables")},
           "status_items_type");
    expect(base("[status]\nlabel = \"Hunger\"\nof = \"player\"\nvalue = \"hunger\"\n"),
           {at("5:2", "'status' must be an array of tables")}, "status_table");

    // The table's own keys.
    Game game = expect(base(status("\"Hunger\"", "\"player\"", "\"hunger\"", "colour = \"red\"\n")),
                       {at("9:1", "unknown key 'colour'")}, "status_unknown_key");
    CHECK(game.status.empty());
    expect(base(status("\"Hunger\"", "", "")),
           {at("5:1", "missing key 'of'"), at("5:1", "missing key 'value'")}, "status_missing_keys");
    expect(base(status("", "\"player\"", "\"hunger\"")), {at("5:1", "missing key 'label'")}, "status_missing_label");
    expect(base(status("1", "2", "true")),
           {at("6:9", "expected text, got integer"), at("7:6", "expected text, got integer"),
            at("8:9", "expected text, got boolean")},
           "status_types");
    expect(base(status("\" \\t \"", "\"player\"", "\"hunger\"")), {at("6:9", "'label' must not be empty")},
           "status_blank_label");
    expect(base(status("\"\"", "\"player\"", "\"hunger\"")), {at("6:9", "'label' must not be empty")},
           "status_empty_label");

    // `of` and `value`.
    expect(base(status("\"Who\"", "\"character.nobody\"", "\"name\"")),
           {at("7:6", "unknown reference 'character.nobody'")}, "status_unknown_of");
    expect(base(status("\"Who\"", "\"Player\"", "\"name\"")), {at("7:6", "unknown reference 'Player'")},
           "status_of_word");
    expect(base(status("\"Date\"", "\"chronicle.main\"", "\"date\"")),
           {at("8:9", "'value' names 'date', which is not a value of kind 'chronicle'")}, "status_value_entity");
    expect(base(status("\"Mood\"", "\"scene\"", "\"mood\"")),
           {at("8:9", "'value' names 'mood', which is not a value of kind 'scene'")}, "status_value_scene");
    // Each player character's kind once, in the order of `players`: Wren and Ash share a kind.
    expect(base(status("\"Hunger\"", "\"player\"", "\"hunger\"")),
           {at("8:9", "'value' names 'hunger', which is not a value of kind 'ghoul'")}, "status_value_one_kind");
    expect(base(status("\"Blood\"", "\"player\"", "\"blood\"")),
           {at("8:9", "'value' names 'blood', which is not a value of kind 'character'"),
            at("8:9", "'value' names 'blood', which is not a value of kind 'ghoul'")},
           "status_value_both_kinds");

    // Only the lines with no problem of their own are kept, in the order written.
    game = expect(base(status("\"Name\"", "\"player\"", "\"name\"") + "\n" +
                       "[[status]]\nlabel = \"Date\"\nof = \"chronicle.main\"\nvalue = \"date\"\n\n" +
                       "[[status]]\nlabel = \"Night\"\nof = \"chronicle.main\"\nvalue = \"night\"\n"),
                  {at("13:9", "'value' names 'date', which is not a value of kind 'chronicle'")}, "status_kept");
    CHECK_EQ(game.status.size(), 2u);
    if (game.status.size() == 2) {
        CHECK(same(game.status[0], "Name", "player", "name"));
        CHECK(same(game.status[1], "Night", "chronicle.main", "night"));
    }
}

void test_status_notes() {
    // A schema file with problems: the check that needs it is not made, and a note takes its place,
    // at `value`. The line itself has no problem, so it is kept.
    Files f = base(status("\"Night\"", "\"chronicle.main\"", "\"night\""));
    f["rules/schema/chronicle.toml"] = "colour = \"red\"\n\n[values.night]\nkind = \"integer\"\ndefault = 1\n";
    Game game = expect(f, {"rules/schema/chronicle.toml:1:1: unknown key 'colour'"}, "status_note_entity",
                       {"chronicle/main.toml:1:1: depends on rules/schema/chronicle.toml",
                        "experience.toml:8:9: depends on rules/schema/chronicle.toml"});
    CHECK_EQ(game.status.size(), 1u);

    // For `player`: a note for the kind whose schema has problems, and the other kind still checked.
    f = base(status("\"Blood\"", "\"player\"", "\"blood\""));
    f["rules/schema/ghoul.toml"] = "colour = \"red\"\n\n[values.name]\nkind = \"text\"\n";
    expect(f,
           {at("8:9", "'value' names 'blood', which is not a value of kind 'character'"),
            "rules/schema/ghoul.toml:1:1: unknown key 'colour'"},
           "status_note_player",
           {"experience.toml:8:9: depends on rules/schema/ghoul.toml",
            "ghouls/renfield.toml:1:1: depends on rules/schema/ghoul.toml"});

    // For `scene`.
    f = base(status("\"Where\"", "\"scene\"", "\"title\""));
    f["rules/schema/scene.toml"] = "[values.title]\nkind = \"txt\"\n";
    game = expect(f, {"rules/schema/scene.toml:2:8: unknown kind 'txt'"}, "status_note_scene",
                  {"experience.toml:8:9: depends on rules/schema/scene.toml",
                   "scenes/gate.toml:1:1: depends on rules/schema/scene.toml"});
    CHECK_EQ(game.status.size(), 1u);
}

void test_session_problems() {
    // Not a table.
    expect(base("session = 1\n"), {at("5:1", "'session' must be a table with 'opening', 'closing' and 'record'")},
           "session_type");
    expect(base("[[session]]\nopening = \"action.wake\"\n"),
           {at("5:3", "'session' must be a table with 'opening', 'closing' and 'record'")}, "session_array");

    // Its keys.
    Game game = expect(base(std::string(good_session) + "mood = \"grim\"\n"), {at("9:1", "unknown key 'mood'")},
                       "session_unknown_key");
    CHECK(!game.session.has_value());
    expect(base("[session]\nopening = \"action.wake\"\n"),
           {at("5:1", "missing key 'closing'"), at("5:1", "missing key 'record'")}, "session_missing_keys");
    game = expect(base("[session]\nopening = 1\nclosing = true\nrecord = [\"record\"]\n"),
                  {at("6:11", "expected text, got integer"), at("7:11", "expected text, got boolean"),
                   at("8:10", "expected text, got array")},
                  "session_types");
    CHECK(!game.session.has_value());

    // `opening` and `closing`.
    game = expect(base("[session]\nopening = \"action.sleep\"\nclosing = \"scene.gate\"\nrecord = \"record\"\n"),
                  {at("6:11", "unknown reference 'action.sleep'"), at("7:11", "'scene.gate' is not an action")},
                  "session_actions");
    CHECK(!game.session.has_value());
    game = expect(base("[session]\nopening = \"action.feed\"\nclosing = \"action.feed\"\nrecord = \"record\"\n"),
                  {at("6:11", "'action.feed' must take no parameters, as an opening or closing action does"),
                   at("7:11", "'action.feed' must take no parameters, as an opening or closing action does")},
                  "session_params");
    CHECK(!game.session.has_value());

    // `record`.
    game = expect(base("[session]\nopening = \"action.wake\"\nclosing = \"action.dawn\"\nrecord = \"diary\"\n"),
                  {at("8:10", "no schema declares kind 'diary'")}, "session_record_no_schema");
    CHECK(!game.session.has_value());
    game = expect(base("[session]\nopening = \"action.wake\"\nclosing = \"action.dawn\"\nrecord = \"note\"\n"),
                  {at("8:10", "kind 'note' must be creatable, since the Storyteller makes each session's record "
                              "with engine.create")},
                  "session_record_not_creatable");
    CHECK(!game.session.has_value());
}

void test_session_notes() {
    // An action file with problems: whether it takes a parameter is not checked, and a note takes
    // its place, at the key's value. So is the record kind's schema file.
    Files f = base(good_session);
    f["rules/actions/wake.toml"] = "description = \"Wake.\"\nscript = \"wake.lua\"\ncolour = \"red\"\n";
    f["rules/schema/record.toml"] = "creatable = \"yes\"\n\n[values.title]\nkind = \"text\"\n";
    const Game game = expect(f,
                             {"rules/actions/wake.toml:3:1: unknown key 'colour'",
                              "rules/schema/record.toml:1:13: expected boolean, got string"},
                             "session_notes",
                             {"experience.toml:6:11: depends on rules/actions/wake.toml",
                              "experience.toml:8:10: depends on rules/schema/record.toml"});
    // The table itself has no problem of its own.
    CHECK(game.session.has_value());
}

}  // namespace

int main() {
    test_fixture();
    test_fixture_without_keys();
    test_small_good();
    test_narrator_problem();
    test_status_problems();
    test_status_notes();
    test_session_problems();
    test_session_notes();
    return test_result();
}
