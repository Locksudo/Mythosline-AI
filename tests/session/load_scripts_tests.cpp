// load_scripts told which files have problems (BRIEF-S5-05; design section 18, D-026). Every script
// an action names is loaded and checked whatever its action's file holds; the comparison of a
// script's parameters with its action's needs the action's file, so with that file marked it gives
// a note at the script's 1:1 instead. With nothing marked, it behaves as it always has.
//
// The fixture is tests/session/fixtures/mismatch, which builds with no problems: check.lua's
// parameters are not check.toml's; broken.lua, shared by curse.toml and hex.toml, has a syntax
// error; social.lua, shared by charm.toml and taunt.toml, matches both.
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/problem.hpp"
#include "engine/script_host.hpp"
#include "engine/session.hpp"

namespace {

using namespace engine;

const std::string kBrokenSyntax = "rules/actions/broken.lua:3:1: ')' expected near 'return'";
const std::string kCheckMismatch =
    "rules/actions/check.toml:2:1: script parameters (pool, target) do not match the action's parameters "
    "(difficulty, target)";

Game mismatch_game() {
    const Experience exp = load_experience(std::filesystem::path("fixtures") / "mismatch");
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "fixture mismatch: " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

std::vector<std::string> lines(const std::vector<Problem>& problems) {
    std::vector<std::string> out;
    for (const Problem& p : problems) out.push_back(format_problem(p));
    return out;
}

std::vector<std::string> lines(const std::vector<Note>& notes) {
    std::vector<std::string> out;
    for (const Note& n : notes) {
        out.push_back(n.pos.file + ':' + std::to_string(n.pos.line) + ':' + std::to_string(n.pos.column) +
                      ": depends on " + n.depends_on);
    }
    return out;
}

void expect(const std::vector<std::string>& got, const std::vector<std::string>& want, const char* what) {
    CHECK(got == want);
    if (got != want) {
        std::cerr << "  " << what << '\n';
        for (const std::string& line : want) std::cerr << "    expected: " << line << '\n';
        for (const std::string& line : got) std::cerr << "    got:      " << line << '\n';
    }
}

// Nothing marked: the same problems as before this brief, and no note, with or without `notes`.
void nothing_marked() {
    const Game game = mismatch_game();
    {
        ScriptHost host;
        expect(lines(load_scripts(game, host)), {kBrokenSyntax, kCheckMismatch}, "defaults");
    }
    ScriptHost host;
    std::vector<Note> notes;
    expect(lines(load_scripts(game, host, {}, &notes)), {kBrokenSyntax, kCheckMismatch}, "nothing marked");
    CHECK(notes.empty());
    CHECK(host.run_params("rules/actions/check.lua") == (std::vector<std::string>{"target", "pool"}));
}

// check.toml marked: check.lua is still loaded, and its comparison is a note instead of a problem.
void action_file_marked() {
    const Game game = mismatch_game();
    ScriptHost host;
    std::vector<Note> notes;
    const std::set<std::string> marked = {"rules/actions/check.toml"};
    expect(lines(load_scripts(game, host, marked, &notes)), {kBrokenSyntax}, "check.toml marked");
    expect(lines(notes), {"rules/actions/check.lua:1:1: depends on rules/actions/check.toml"}, "check.toml marked");
    CHECK(host.run_params("rules/actions/check.lua") == (std::vector<std::string>{"target", "pool"}));

    // With `notes` null the problems are the same, and nothing is recorded anywhere.
    ScriptHost quiet;
    expect(lines(load_scripts(game, quiet, marked)), {kBrokenSyntax}, "check.toml marked, notes null");
}

// curse.toml marked: broken.lua is still loaded and its syntax error still reported, and the
// comparison that needed curse.toml is a note, though it could not have been made anyway.
void load_problem_still_reported() {
    const Game game = mismatch_game();
    ScriptHost host;
    std::vector<Note> notes;
    expect(lines(load_scripts(game, host, {"rules/actions/curse.toml"}, &notes)), {kBrokenSyntax, kCheckMismatch},
           "curse.toml marked");
    expect(lines(notes), {"rules/actions/broken.lua:1:1: depends on rules/actions/curse.toml"}, "curse.toml marked");
}

// One note for each pair of script and action file: two marked files sharing social.lua give two,
// sorted by the file each needed; a second action in the same file gives no second note.
void one_note_per_pair() {
    const Game game = mismatch_game();
    ScriptHost host;
    std::vector<Note> notes;
    expect(lines(load_scripts(game, host, {"rules/actions/taunt.toml", "rules/actions/charm.toml"}, &notes)),
           {kBrokenSyntax, kCheckMismatch}, "charm.toml and taunt.toml marked");
    expect(lines(notes),
           {"rules/actions/social.lua:1:1: depends on rules/actions/charm.toml",
            "rules/actions/social.lua:1:1: depends on rules/actions/taunt.toml"},
           "charm.toml and taunt.toml marked");
    CHECK(host.run_params("rules/actions/social.lua") == std::vector<std::string>{"target"});

    Game twice = game;
    ActionDecl again = twice.actions.at("action.check");
    again.id = "action.check_again";
    twice.actions.emplace(again.id, again);
    ScriptHost twice_host;
    std::vector<Note> twice_notes;
    load_scripts(twice, twice_host, {"rules/actions/check.toml"}, &twice_notes);
    expect(lines(twice_notes), {"rules/actions/check.lua:1:1: depends on rules/actions/check.toml"},
           "two actions in one marked file");
}

// An action whose script is not there (build_game has reported it in the action's file, which is
// so marked) gives no note: there is no script to put it in. Two such actions, and one whose
// `script` value could not be read (an empty path), give none either.
void missing_script_no_note() {
    Game game = mismatch_game();
    ActionDecl lost;
    lost.id = "action.lost";
    lost.script = "rules/actions/lost.lua";
    lost.pos = SourcePos{"rules/actions/lost.toml", 2, 1};
    ActionDecl also_lost = lost;
    also_lost.id = "action.also_lost";
    also_lost.pos = SourcePos{"rules/actions/also_lost.toml", 2, 1};
    ActionDecl unread;
    unread.id = "action.unread";
    unread.pos = SourcePos{"rules/actions/unread.toml", 1, 1};
    game.actions.emplace(lost.id, lost);
    game.actions.emplace(also_lost.id, also_lost);
    game.actions.emplace(unread.id, unread);
    ScriptHost host;
    std::vector<Note> notes;
    expect(lines(load_scripts(game, host,
                              {"rules/actions/lost.toml", "rules/actions/also_lost.toml", "rules/actions/unread.toml"},
                              &notes)),
           {kBrokenSyntax, kCheckMismatch}, "missing scripts");
    expect(lines(notes), {}, "missing scripts");
}

}  // namespace

int main() {
    nothing_marked();
    action_file_marked();
    load_problem_still_reported();
    one_note_per_pair();
    missing_script_no_note();
    return test_result();
}
