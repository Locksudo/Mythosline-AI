// Narration flags and status lines in play (BRIEF-S6-12, test 4): play_session, with scripted
// backends for the three roles, on fixtures/status_solo, one player character. It prints Wren's own
// status lines once before the first prompt and again after each turn, following the store, and
// never Marcus's attitude, which only the Storyteller sees; and after a turn whose narration names
// what is recorded nowhere, a line for the host before the status line.
#include <filesystem>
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

Response text_reply(std::string text) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = StopReason::Finished;
    return r;
}

Response call_reply(std::string name, std::string args_json) {
    Response r;
    r.content.emplace_back(ToolCall{"call_1", std::move(name), std::move(args_json)});
    r.stop = StopReason::ToolUse;
    return r;
}

// An empty path under this test's own folder of the build tree, removed at the end.
fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::path(CLI_TEST_TMP) / name;
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    return dir;
}

void played() {
    const CheckedExperience checked = check_experience("fixtures/status_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;

    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    // Turn 1: Hunger rises to 3, and the narration names Lisbon and 1897, which nothing records.
    thinker.push(call_reply("engine.set_value", R"({"entity":"character.wren","value":"hunger","to":"3"})"));
    thinker.push(call_reply("engine.narrate", R"({"beat":"The door stays shut."})"));
    narrator.push(text_reply("The door stays shut. A voice inside says the boat for Lisbon left in 1897."));
    // Turn 2: nothing to flag, and the lines are as turn 1 left them.
    thinker.push(call_reply("engine.narrate", R"({"beat":"The rain goes on."})"));
    narrator.push(text_reply("The rain goes on, and Wren waits."));

    PlayOptions opts;
    opts.experience = "fixtures/status_solo";
    opts.save = fresh_dir("play");
    opts.save_text = "the save";
    opts.seed = 1;
    std::istringstream in_stream("I knock at the stage door.\nI wait.\n");
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(checked.game, ModelRoles{&thinker, &narrator, &summary}, opts, in, out), 0);
    CHECK(thinker.requests().size() == 3 && narrator.requests().size() == 2 && summary.requests().empty());

    const std::string expected =
        "New session saved in the save.\n"
        "scene.alley\n"
        "[Hunger: 1 | Clan: Toreador | Scene: The Alley]\n"
        "> The door stays shut. A voice inside says the boat for Lisbon left in 1897.\n"
        "[For the host: turn 1's narration names what is recorded nowhere: Lisbon, 1897]\n"
        "[Hunger: 3 | Clan: Toreador | Scene: The Alley]\n"
        "\n"
        "> The rain goes on, and Wren waits.\n"
        "[Hunger: 3 | Clan: Toreador | Scene: The Alley]\n"
        "\n"
        "> \n";
    CHECK_EQ(out.text, expected);

    // A continued session shows the lines from its save before the first prompt.
    ScriptedBackend again;
    std::istringstream none("");
    StreamInput no_input(none);
    StringOutput continued;
    CHECK_EQ(play_session(checked.game, again, opts, no_input, continued), 0);
    CHECK_EQ(continued.text, std::string("Continuing the saved session.\n"
                                         "scene.alley\n"
                                         "[Hunger: 3 | Clan: Toreador | Scene: The Alley]\n"
                                         "> \n"));
    std::error_code ignored;
    fs::remove_all(opts.save, ignored);
}

// A possible leak, printed in its own words: Marcus's attitude is no player's, so its number, written
// in the narration, is found only there.
void possible_leak() {
    const CheckedExperience checked = check_experience("fixtures/status_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    thinker.push(call_reply("engine.set_value", R"({"entity":"character.marcus","value":"attitude","to":"-2"})"));
    thinker.push(call_reply("engine.narrate", R"({"beat":"Marcus does not look up."})"));
    narrator.push(text_reply("Marcus does not look up. His mood, -2 on any scale, shows."));

    PlayOptions opts;
    opts.experience = "fixtures/status_solo";
    opts.save = fresh_dir("leak");
    opts.save_text = "the save";
    opts.seed = 1;
    std::istringstream in_stream("Hello?\n");
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(checked.game, ModelRoles{&thinker, &narrator, &thinker}, opts, in, out), 0);
    CHECK_EQ(out.text, std::string("New session saved in the save.\n"
                                   "scene.alley\n"
                                   "[Hunger: 1 | Clan: Toreador | Scene: The Alley]\n"
                                   "> Marcus does not look up. His mood, -2 on any scale, shows.\n"
                                   "[For the host: turn 1's narration may reveal a secret: 2]\n"
                                   "[Hunger: 1 | Clan: Toreador | Scene: The Alley]\n"
                                   "\n"
                                   "> \n"));
    std::error_code ignored;
    fs::remove_all(opts.save, ignored);
}

}  // namespace

int main() {
    played();
    possible_leak();
    return test_result();
}
