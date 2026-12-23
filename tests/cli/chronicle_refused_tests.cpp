// Why a chronicle cannot be read (BRIEF-S7-12, test 3; choice 9): in place of its first message, one error
// of kind failed on standard output, whose last field is the reason's fixed word, as serve gives it, with the
// same text for people on standard error; and exit code 1. Three of the nine reasons cannot arise:
// save_open, since it takes no lock; no_key, since it needs none; and test_case. And the mistakes in its
// command line, which are exit code 2.
#include <filesystem>
#include <string>
#include <vector>

#include "chronicle.hpp"
#include "command.hpp"

namespace {

using namespace chronicle_test;
using turns_test::json;
using turns_test::mythosline;
using turns_test::Ran;

const std::string kSessions = "../game/fixtures/sessions";

// The run could not start for `reason`, and its text holds `part`.
void check_refused(const Ran& ran, const std::string& reason, const std::string& part) {
    CHECK_EQ(ran.code, 1);
    const std::vector<json> messages = turns_test::messages_in(ran.out);
    CHECK_EQ(messages.size(), std::size_t{1});
    if (messages.size() != 1) return;
    const std::string text = messages[0].value("text", "");
    CHECK_EQ(ran.out, "{\"type\":\"error\",\"kind\":\"failed\",\"text\":" + json(text).dump() + ",\"reason\":\"" +
                          reason + "\"}\n");
    CHECK(contains(text, part));
    const std::vector<std::string> said = turns_test::lines_in(ran.err);
    CHECK(!said.empty() && said.back() == text);
}

void each_reason() {
    const TempDir tmp("reasons");
    const Game game = sessions_game();
    const std::string save = (tmp.path() / "save").generic_string();
    play_story(game, save);
    const std::vector<std::string> as_wren = {"--as", kWren};
    const auto chronicle = [&](const std::string& experience, const std::string& dir,
                               const std::vector<std::string>& options) {
        std::vector<std::string> args = {"chronicle", experience, dir};
        args.insert(args.end(), options.begin(), options.end());
        return mythosline(args);
    };
    // A copy of the save with the first `from` in its file `name` replaced by `to`.
    const auto changed = [&](const std::string& copy, const std::string& name, const std::string& from,
                             const std::string& to) {
        const fs::path dir = tmp.path() / copy;
        fs::copy(save, dir);
        write_bytes(dir / name, replaced(read_bytes(dir / name), from, to));
        return dir.generic_string();
    };

    check_refused(chronicle("fixtures/nowhere", save, as_wren), "experience", "fixtures/nowhere");
    const Ran broken = chronicle("fixtures/broken_ref", save, as_wren);
    check_refused(broken, "experience", "the experience has problems");
    CHECK_EQ(broken.err,
             "scenes/elysium_gate.toml:2:9: unknown reference 'character.marcuss'\nthe experience has problems\n");
    check_refused(chronicle("fixtures/made", save, as_wren), "experience_changed", "mythosline carry");
    check_refused(chronicle(kSessions, changed("older", "header.json", "\"format\":4", "\"format\":3"), as_wren),
                  "save_older", "mythosline carry");
    check_refused(chronicle(kSessions, changed("newer", "header.json", "\"format\":4", "\"format\":5"), as_wren),
                  "save_newer", "5");
    check_refused(chronicle(kSessions, (tmp.path() / "nowhere").generic_string(), as_wren), "save_unreadable", "");
    CHECK(!fs::exists(tmp.path() / "nowhere"));
    check_refused(chronicle(kSessions,
                            changed("damaged", "log.jsonl", R"("t":"player","turn":2)", R"("t":"player","turn":4)"),
                            as_wren),
                  "save_unreadable", "turn 4 follows turn 1");

    // Choice 9's two: a viewer who is no player character, and none named where there are two.
    check_refused(chronicle(kSessions, save, {"--as", "character.marcus"}), "other",
                  "'character.marcus' is not a player character of this experience");
    check_refused(chronicle(kSessions, save, {}), "other", "'--as <player>' or '--storyteller'");
    CHECK_EQ(chronicle(kSessions, save, as_wren).code, 0);
}

void mistakes_in_the_command_line() {
    const std::string usage = "; usage: mythosline chronicle <experience> <save> [--as <player> | --storyteller]\n";
    const auto check = [&](std::vector<std::string> args, const std::string& reason) {
        args.insert(args.begin(), "chronicle");
        const Ran ran = mythosline(args);
        CHECK_EQ(ran.code, 2);
        CHECK_EQ(ran.out, "");
        CHECK_EQ(ran.err, "mythosline: " + reason + usage);
    };
    check({}, "missing <experience>");
    check({kSessions}, "missing <save>");
    check({kSessions, "save", "another"}, "unexpected argument 'another'");
    check({kSessions, "save", "--as"}, "'--as' needs a value");
    check({kSessions, "save", "--as", kWren, "--as", kAsh}, "'--as' is given twice");
    check({kSessions, "save", "--storyteller", "--storyteller"}, "'--storyteller' is given twice");
    check({kSessions, "save", "--storyteller", "--as", kWren}, "'--storyteller' cannot be given with '--as'");
    check({kSessions, "save", "--save", "save"}, "unknown option '--save'");
    // The Storyteller's view is this command's alone.
    CHECK_EQ(mythosline({"serve", kSessions, "--save", "save", "--storyteller"}).code, 2);
}

}  // namespace

int main() {
    run("each_reason", each_reason);
    run("mistakes_in_the_command_line", mistakes_in_the_command_line);
    return test_result();
}
