// `mythosline corrections <save>` (BRIEF-S6-14, test 5), through run_command_line. A save is made of the
// session test 4 serves (fixtures/corrections's served.toml, seeded, through serve_session with a
// session that saves): the command lists, in log order, its four corrections (one that played the
// turn again, and three recorded only, the last a rewrite that could not finish) and the two narration
// flags of Ash's turn, then the count. On a save with neither, "0 corrections, 0 flags"; on a
// directory that is not a save, the error and exit code 1; and --help lists the command.
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/dice.hpp"
#include "engine/session.hpp"
#include "test_case.hpp"

using namespace engine;
using namespace engine::cli;
namespace fs = std::filesystem;

namespace {

const char* const kFixture = "fixtures/corrections";
const char* const kServed = "scenes/tests/served.toml";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// An empty path under this test's own folder of the build tree.
fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::path(CLI_TEST_TMP) / name;
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    return dir;
}

// Serves `input` to a session of served.toml, as serve --scripted does, but saved in `dir`.
void serve_saved(const fs::path& dir, const std::string& input) {
    const CheckedExperience checked = check_experience(kFixture);
    CHECK(checked.runnable);
    const Document* doc = nullptr;
    for (const Document& d : checked.exp.documents) {
        if (d.path == kServed) doc = &d;
    }
    CHECK(doc != nullptr);
    if (doc == nullptr) return;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, checked, problems);
    CHECK(problems.empty());
    CHECK(test.seed.has_value());
    if (!test.seed) return;
    ScriptedRoles backends;
    for (const TestTurn& turn : test.turns) {
        for (const Response& reply : turn.replies) backends.thinker.push(reply);
        if (turn.narrator) backends.narrator.push(*turn.narrator);
    }
    Session session(checked.game, backends.roles(), Dice::seeded(*test.seed), SessionOptions{}, dir);
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(serve_session(checked.game, session, false, in, out), 0);
}

int corrections(const fs::path& dir, std::string& printed, std::string& errors) {
    StringOutput out;
    StringOutput err;
    const int code = run_command_line({"corrections", dir.string()}, out, err);
    printed = out.text;
    errors = err.text;
    return code;
}

void listed() {
    const fs::path dir = fresh_dir("served");
    serve_saved(dir,
                R"({"type":"turn","player":"character.wren","text":"I tell Marcus the Prince is expecting me."})" "\n"
                R"({"type":"correct","player":"character.wren","turn":1,"note":"Marcus is wary tonight: that should )"
                R"(have been hard, and he says nothing."})" "\n"
                R"({"type":"turn","player":"character.ash","text":"I wait by the door."})" "\n"
                R"({"type":"correct","player":"character.ash","turn":1,"note":"Wren was polite about it."})" "\n"
                R"({"type":"correct","player":"character.wren","turn":2,"note":"Ash was under the lamp, not by the )"
                R"(door."})" "\n"
                R"({"type":"correct","player":"character.ash","turn":2,"note":"I waited under the lamp."})" "\n");
    std::string printed;
    std::string errors;
    CHECK_EQ(corrections(dir, printed, errors), 0);
    CHECK_EQ(errors, std::string());
    CHECK_EQ(printed,
             std::string("turn 1: correction by character.wren, the turn played again: Marcus is wary tonight: that "
                         "should have been hard, and he says nothing.\n"
                         "turn 2: narration flag, a candidate correction: possible leak: Lucien\n"
                         "turn 2: narration flag, a candidate correction: unrecorded: Lisbon\n"
                         "turn 1: correction by character.ash: Wren was polite about it.\n"
                         "turn 2: correction by character.wren: Ash was under the lamp, not by the door.\n"
                         "turn 2: correction by character.ash: I waited under the lamp.\n"
                         "4 corrections, 2 flags\n"));
    std::cout << "==== mythosline corrections on the save of test 4's session ====\n" << printed << "==== end ====\n";
    fs::remove_all(dir);
}

void none() {
    const fs::path dir = fresh_dir("none");
    serve_saved(dir, R"({"type":"turn","player":"character.wren","text":"I tell Marcus the Prince is expecting me."})"
                     "\n");
    std::string printed;
    std::string errors;
    CHECK_EQ(corrections(dir, printed, errors), 0);
    CHECK_EQ(printed, std::string("0 corrections, 0 flags\n"));
    CHECK_EQ(errors, std::string());
    fs::remove_all(dir);
}

void not_a_save() {
    std::string printed;
    std::string errors;
    CHECK_EQ(corrections(kFixture, printed, errors), 1);
    const std::string expected_start = "header.json: cannot read fixtures/corrections/header.json: ";
    CHECK_EQ(printed.compare(0, expected_start.size(), expected_start), 0);
    CHECK_EQ(printed.find('\n'), printed.size() - 1);  // one line
    CHECK_EQ(errors, std::string());

    // A missing save is a usage error, as for the other subcommands.
    StringOutput out;
    StringOutput err;
    CHECK_EQ(run_command_line({"corrections"}, out, err), 2);
    CHECK_EQ(err.text, std::string("mythosline: missing <save>; usage: mythosline corrections <save>\n"));
}

void help_lists_it() {
    StringOutput out;
    StringOutput err;
    CHECK_EQ(run_command_line({"--help"}, out, err), 0);
    CHECK(out.text.find("       mythosline corrections <save>\n") != std::string::npos);
    CHECK(out.text.find("\ncorrections\n          list every correction recorded in a save") != std::string::npos);
}

}  // namespace

int main() {
    listed();
    none();
    not_a_save();
    help_lists_it();
    return test_result();
}
