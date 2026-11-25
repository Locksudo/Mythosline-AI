// The play console (BRIEF-S1-09) with the scripted backend: a new session saved as it goes, a
// session continued from its save, lines that are ignored or refused, notices, and the save errors
// that stop it. Runs from tests/cli, so the experience is fixtures/good.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

#include "check.hpp"
#include "cli.hpp"
#include "engine/scripted_backend.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// An empty path under this test's own folder of the build tree, which main() removes at the end.
fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::path(CLI_TEST_TMP) / name;
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    return dir;
}

Response text_reply(std::string text, StopReason stop = StopReason::Finished) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = stop;
    return r;
}

Response call_reply(std::string name, std::string args_json) {
    Response r;
    r.content.emplace_back(ToolCall{"call_1", std::move(name), std::move(args_json)});
    r.stop = StopReason::ToolUse;
    return r;
}

PlayOptions options(const fs::path& save, std::uint64_t seed) {
    PlayOptions o;
    o.experience = "fixtures/good";
    o.save = save;
    o.save_text = "the save";
    o.seed = seed;
    return o;
}

int play(const Game& game, ScriptedBackend& backend, const PlayOptions& o, const std::string& input,
         std::string& output) {
    std::istringstream in(input);
    StreamInput lines(in);
    StringOutput out;
    const int code = play_session(game, backend, o, lines, out);
    output = out.text;
    return code;
}

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

// A new session, then the same save continued: blank lines are ignored, a line that is not valid
// UTF-8 is refused with a notice and nothing sent, /quit and the end of input both end with 0.
void new_then_continued() {
    const CheckedExperience c = check_experience("fixtures/good");
    CHECK(c.runnable);
    const fs::path save = fresh_dir("continued");

    ScriptedBackend first;
    first.push(call_reply("action.rouse", R"({"character":"character.marcus"})"));
    first.push(text_reply("The blood stirs."));
    std::string out;
    const int code = play(c.game, first, options(save, 2026),
                          "\n   \nI call on the blood.\r\n\xC3\x28 is not text\n/quit\nnever read\n", out);
    CHECK_EQ(code, 0);
    CHECK_EQ(out,
             "New session saved in the save.\n"
             "scene.gate\n"
             "> > > The blood stirs.\n"
             "\n"
             "> [That line was not sent: the player's input is not valid UTF-8 (byte 1).]\n"
             "\n"
             "> ");
    CHECK_EQ(first.requests().size(), 2u);  // the call, then its narration; the refused line sent nothing
    CHECK_EQ(first.remaining(), 0u);
    CHECK(fs::exists(save / "header.json"));

    // Seed 2026's first die is 5, so the Rouse check raised Marcus's Hunger to 3 (rules/tests/
    // rouse_seeded.toml in the fixture shows the same). A different seed changes nothing now.
    ScriptedBackend second;
    second.push(text_reply("The night goes on."));
    const int again = play(c.game, second, options(save, 7), "Again.\n", out);
    CHECK_EQ(again, 0);
    CHECK_EQ(out,
             "Continuing the saved session.\n"
             "scene.gate\n"
             "> The night goes on.\n"
             "\n"
             "> \n");
    CHECK_EQ(second.requests().size(), 1u);
    if (second.requests().size() == 1) {
        const Request& r = second.requests()[0];
        CHECK_EQ(r.messages.size(), 3u);  // the first turn's player and narration, then this line
        CHECK(!r.messages.empty() && !r.messages[0].blocks.empty() &&
              std::holds_alternative<TextBlock>(r.messages[0].blocks[0]) &&
              contains(std::get<TextBlock>(r.messages[0].blocks[0]).text, "\ncharacter.marcus.hunger = 3\n"));
    }
}

// The session's notices are printed in square brackets, each on its line; a turn with no
// narration leaves only the blank line after it.
void notices() {
    const CheckedExperience c = check_experience("fixtures/good");
    const fs::path save = fresh_dir("notices");
    ScriptedBackend backend;
    backend.push(text_reply("", StopReason::Refused));
    std::string out;
    const int code = play(c.game, backend, options(save, 1), "Hello.\nHello again.\n", out);
    CHECK_EQ(code, 0);
    CHECK_EQ(out,
             "New session saved in the save.\n"
             "scene.gate\n"
             "> [The Storyteller could not continue this turn.]\n"
             "\n"
             "> [The Storyteller could not be reached: scripted replies exhausted]\n"
             "\n"
             "> \n");
}

// A save made from other experience files: the SaveError's message, exit code 1, nothing played.
void changed_experience() {
    const CheckedExperience c = check_experience("fixtures/good");
    const fs::path save = fresh_dir("changed");
    ScriptedBackend backend;
    std::string out;
    CHECK_EQ(play(c.game, backend, options(save, 1), "", out), 0);

    Game changed = c.game;
    changed.content_hash = "0123456789abcdef";
    CHECK_EQ(play(changed, backend, options(save, 1), "Hello.\n", out), 1);
    CHECK_EQ(out, "the experience has changed since this save was made (save " + c.game.content_hash +
                      ", experience 0123456789abcdef)\n");
    CHECK_EQ(backend.requests().size(), 0u);
}

// A directory that holds files but no save is not overwritten.
void not_a_save() {
    const CheckedExperience c = check_experience("fixtures/good");
    const fs::path save = fresh_dir("not_a_save");
    fs::create_directories(save);
    std::ofstream(save / "notes.txt", std::ios::binary) << "mine\n";
    ScriptedBackend backend;
    std::string out;
    CHECK_EQ(play(c.game, backend, options(save, 1), "Hello.\n", out), 1);
    CHECK(out.rfind("cannot create a save in ", 0) == 0);
    CHECK(contains(out, ": the directory is not empty\n"));
    CHECK(!contains(out, "New session"));
    CHECK(!fs::exists(save / "header.json"));
}

// Lines from a file or pipe: a trailing '\r' is removed, nothing else.
void stream_input() {
    std::istringstream in("one\r\n two \n\r\nlast");
    StreamInput lines(in);
    std::string line;
    CHECK(lines.read_line(line));
    CHECK_EQ(line, "one");
    CHECK(lines.read_line(line));
    CHECK_EQ(line, " two ");
    CHECK(lines.read_line(line));
    CHECK_EQ(line, "");
    CHECK(lines.read_line(line));
    CHECK_EQ(line, "last");
    CHECK(!lines.read_line(line));
}

}  // namespace

int main() {
    new_then_continued();
    notices();
    changed_experience();
    not_a_save();
    stream_input();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);  // every save the checks made
    return test_result();
}
