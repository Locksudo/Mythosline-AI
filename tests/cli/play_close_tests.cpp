// Sessions in play (BRIEF-S6-13, test 6): play_session, with scripted backends for the three roles,
// on fixtures/sessions_solo, one player character and a [session]. A new session's opening is
// played and its dice and narration printed, with Wren's status line, before the first prompt; a turn of
// Wren's; then /close plays the closing turn, whose record the Storyteller makes, prints its
// narration, and ends play, reading no more lines. Continuing that save needs a new opening, played
// before the first prompt again. With seed 1, the first opening's rouse die leaves Wren's Hunger at 2
// and the second's raises it to 3. On fixtures/status_solo, which has no [session], there is no
// opening and /close prints "[The session is closed.]" and ends. An opening whose call fails is put back,
// and no line is played before it: the next run plays it; a closing put back leaves the session open, and
// /close plays it again (BRIEF-S7-09). play_retry_tests.cpp plays each with /retry (BRIEF-S7-10).
#include <cstddef>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <variant>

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

// Whether request `r` holds `text` anywhere in its messages.
bool holds(const Request& r, const std::string& text) {
    for (const Message& m : r.messages) {
        for (const Block& block : m.blocks) {
            if (const auto* t = std::get_if<TextBlock>(&block)) {
                if (t->text.find(text) != std::string::npos) return true;
            }
        }
    }
    return false;
}

void opened_and_closed() {
    const CheckedExperience checked = check_experience("fixtures/sessions_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;

    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    // The opening: action.wake rolls Wren's rouse die first, then the Storyteller opens.
    thinker.push(call_reply("engine.narrate", R"({"beat":"Wren wakes as the night begins."})"));
    narrator.push(text_reply("Wren wakes as the night begins."));
    // A turn of Wren's.
    thinker.push(call_reply("engine.narrate", R"({"beat":"No one answers."})"));
    narrator.push(text_reply("No one answers the door."));
    // The closing: action.dawn moves the night on, then the Storyteller makes the session's record.
    thinker.push(call_reply("engine.create",
                            R"({"kind":"session_record","name":"night_one","values":{"title":"The first night"}})"));
    thinker.push(call_reply("engine.narrate", R"({"beat":"Dawn comes."})"));
    narrator.push(text_reply("Dawn comes, and Wren sleeps."));

    PlayOptions opts;
    opts.experience = "fixtures/sessions_solo";
    opts.save = fresh_dir("play");
    opts.save_text = "the save";
    opts.seed = 1;
    // The line after /close is never read.
    std::istringstream in_stream("I knock at the stage door.\n/close\nI knock again.\n");
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(checked.game, ModelRoles{&thinker, &narrator, &summary}, opts, in, out), 0);
    CHECK(thinker.requests().size() == 4 && narrator.requests().size() == 3 && summary.requests().empty());
    if (thinker.requests().size() == 4) {
        CHECK(holds(thinker.requests()[0], "(The session opens, and no player has spoken."));
        CHECK(holds(thinker.requests()[2], "(The session closes, and no player has spoken."));
    }

    const std::string expected =
        "New session saved in the save.\n"
        "scene.elysium_gate\n"
        "[action.wake: rouse 8]\n"
        "Wren wakes as the night begins.\n"
        "[Hunger: 2 | Night: 1]\n"
        "\n"
        "> No one answers the door.\n"
        "[Hunger: 2 | Night: 1]\n"
        "\n"
        "> Dawn comes, and Wren sleeps.\n"
        "[Hunger: 2 | Night: 2]\n"
        "\n";
    CHECK_EQ(out.text, expected);

    // The save goes on in a new session, which opens before the first prompt.
    ScriptedBackend again;
    again.push(call_reply("engine.narrate", R"({"beat":"Wren wakes again."})"));
    again.push(text_reply("Wren wakes again, a night older."));
    std::istringstream none("");
    StreamInput no_input(none);
    StringOutput continued;
    CHECK_EQ(play_session(checked.game, again, opts, no_input, continued), 0);
    // One backend plays every role here: its first request is the thinker's, for the opening.
    CHECK_EQ(again.requests().size(), std::size_t{2});
    if (!again.requests().empty()) {
        CHECK(holds(again.requests()[0], "(The session opens, and no player has spoken."));
        CHECK(holds(again.requests()[0], "## The last session's record\n### session_record.night_one\n"));
    }
    CHECK_EQ(continued.text, std::string("Continuing the saved session.\n"
                                         "scene.elysium_gate\n"
                                         "[action.wake: rouse 1]\n"
                                         "Wren wakes again, a night older.\n"
                                         "[Hunger: 3 | Night: 2]\n"
                                         "\n"
                                         "> \n"));
    std::error_code ignored;
    fs::remove_all(opts.save, ignored);
}

// Calls that fail (BRIEF-S7-09). The first run's opening is put back, so its line is not played, and the
// run ends with its input. The next plays the same opening; its first /close fails at the narrator's call,
// so the line after it is read and answered, and the second /close ends the session. The night moved on
// only once.
void put_back() {
    const CheckedExperience checked = check_experience("fixtures/sessions_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;
    PlayOptions opts;
    opts.experience = "fixtures/sessions_solo";
    opts.save = fresh_dir("put_back");
    opts.save_text = "the save";
    opts.seed = 1;

    ScriptedBackend silent;
    silent.push_failure("timed out");
    std::istringstream refused("I knock at the stage door.\n");
    StreamInput first(refused);
    StringOutput out;
    const std::string not_open =
        "[The session has not opened yet. Type /retry to play its opening again, or /quit to stop.]\n";
    CHECK_EQ(play_session(checked.game, silent, opts, first, out), 0);
    CHECK_EQ(silent.requests().size(), std::size_t{1});
    CHECK_EQ(out.text, std::string("New session saved in the save.\n"
                                   "scene.elysium_gate\n"
                                   "[action.wake: rouse 8]\n"
                                   "[The Storyteller could not be reached: timed out]\n" +
                                   not_open +
                                   "[Hunger: 2 | Night: 1]\n"
                                   "\n"
                                   "> " + not_open + "> \n"));

    ScriptedBackend backend;  // one for every role
    backend.push(call_reply("engine.narrate", R"({"beat":"Wren wakes."})"));
    backend.push(text_reply("Wren wakes as the night begins."));
    backend.push(call_reply("engine.narrate", R"({"beat":"Dawn comes."})"));
    backend.push_failure("timed out");
    backend.push(call_reply("engine.narrate", R"({"beat":"No one answers."})"));
    backend.push(text_reply("No one answers the door."));
    backend.push(call_reply("engine.narrate", R"({"beat":"Dawn comes."})"));
    backend.push(text_reply("Dawn comes, and Wren sleeps."));
    std::istringstream in_stream("/close\nI knock at the stage door.\n/close\nI knock again.\n");
    StreamInput in(in_stream);
    StringOutput continued;
    CHECK_EQ(play_session(checked.game, backend, opts, in, continued), 0);
    CHECK_EQ(backend.remaining(), std::size_t{0});
    CHECK_EQ(continued.text, std::string("Continuing the saved session.\n"
                                         "scene.elysium_gate\n"
                                         "[action.wake: rouse 8]\n"
                                         "Wren wakes as the night begins.\n"
                                         "[Hunger: 2 | Night: 1]\n"
                                         "\n"
                                         "> [The Storyteller could not be reached: timed out]\n"
                                         "[The session is still open. Type /retry to close it again, or /quit to stop.]\n"
                                         "[Hunger: 2 | Night: 1]\n"
                                         "\n"
                                         "> No one answers the door.\n"
                                         "[Hunger: 2 | Night: 1]\n"
                                         "\n"
                                         "> Dawn comes, and Wren sleeps.\n"
                                         "[Hunger: 2 | Night: 2]\n"
                                         "\n"));
    std::error_code ignored;
    fs::remove_all(opts.save, ignored);
}

// With no [session]: no opening, and /close ends play with a line of its own and no turn.
void no_sessions() {
    const CheckedExperience checked = check_experience("fixtures/status_solo");
    CHECK(checked.runnable);
    if (!checked.runnable) return;
    ScriptedBackend backend;
    PlayOptions opts;
    opts.experience = "fixtures/status_solo";
    opts.save = fresh_dir("no_sessions");
    opts.save_text = "the save";
    opts.seed = 1;
    std::istringstream in_stream("/close\nHello?\n");
    StreamInput in(in_stream);
    StringOutput out;
    CHECK_EQ(play_session(checked.game, backend, opts, in, out), 0);
    CHECK(backend.requests().empty());
    CHECK_EQ(out.text, std::string("New session saved in the save.\n"
                                   "scene.alley\n"
                                   "[Hunger: 1 | Clan: Toreador | Scene: The Alley]\n"
                                   "> [The session is closed.]\n"));
    std::error_code ignored;
    fs::remove_all(opts.save, ignored);
}

}  // namespace

int main() {
    opened_and_closed();
    put_back();
    no_sessions();
    return test_result();
}
