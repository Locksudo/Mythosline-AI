// The play console (BRIEF-S1-09) with the scripted backend: a new session saved as it goes, a
// session continued from its save, lines that are ignored or refused, notices, and the save errors
// that stop it; the budget options for new and continued sessions, and the line of model use
// (BRIEF-S2-06). Runs from tests/cli, so the experience is fixtures/good.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>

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

// The thinker's call to engine.narrate with `beat` (BRIEF-S6-10), which holds no character that JSON
// escapes; play's single backend then answers the narrator's call with the next reply queued.
Response narrate_reply(const std::string& beat) {
    return call_reply("engine.narrate", "{\"beat\":\"" + beat + "\"}");
}

// A narration as one backend gives it: the thinker's call to engine.narrate, then the narrator's
// reply, `text` (BRIEF-S6-10, choice 14).
void push_narration(ScriptedBackend& backend, const std::string& text) {
    backend.push(narrate_reply(text));
    backend.push(text_reply(text));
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
    push_narration(first, "The blood stirs.");
    std::string out;
    const int code = play(c.game, first, options(save, 2026),
                          "\n   \nI call on the blood.\r\n\xC3\x28 is not text\n/quit\nnever read\n", out);
    CHECK_EQ(code, 0);
    CHECK_EQ(out,
             "New session saved in the save.\n"
             "scene.gate\n"
             "> > > [action.rouse: rouse 5]\n"
             "The blood stirs.\n"
             "\n"
             "> [That line was not sent: the player's input is not valid UTF-8 (byte 1).]\n"
             "\n"
             "> ");
    CHECK_EQ(first.requests().size(), 3u);  // the call, the brief, the narration; the refused line sent nothing
    CHECK_EQ(first.remaining(), 0u);
    CHECK(fs::exists(save / "header.json"));

    // Seed 2026's first die is 5, so the Rouse check raised Marcus's Hunger to 3 (rules/tests/
    // rouse_seeded.toml in the fixture shows the same). A different seed changes nothing now.
    ScriptedBackend second;
    push_narration(second, "The night goes on.");
    const int again = play(c.game, second, options(save, 7), "Again.\n", out);
    CHECK_EQ(again, 0);
    CHECK_EQ(out,
             "Continuing the saved session.\n"
             "scene.gate\n"
             "> The night goes on.\n"
             "\n"
             "> \n");
    CHECK_EQ(second.requests().size(), 2u);  // the thinker's, then the narrator's
    if (second.requests().size() == 2) {
        const Request& r = second.requests()[0];
        CHECK_EQ(r.messages.size(), 3u);  // the first turn's player and narration, then this line
        // Marcus's card, in the part sent fresh each turn before this line (BRIEF-S6-06).
        CHECK(!r.messages.empty() && !r.messages.back().blocks.empty() &&
              std::holds_alternative<TextBlock>(r.messages.back().blocks[0]) &&
              contains(std::get<TextBlock>(r.messages.back().blocks[0]).text,
                       "\n### character.marcus\nname = \"Marcus\"\nhunger = 3\n"));
    }
}

// The session's notices are printed in square brackets, each on its line; a turn with no
// narration leaves only the blank line after it.
void notices() {
    const CheckedExperience c = check_experience("fixtures/good");
    const fs::path save = fresh_dir("notices");
    ScriptedBackend backend;
    backend.push(narrate_reply("Nothing answers."));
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
             "[That turn was put back. Type /retry to play it again, or type another line.]\n"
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
                      ", experience 0123456789abcdef); 'mythosline carry' makes a new save from it\n");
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

Response counted_reply(std::string text, int input_tokens, int output_tokens) {
    Response r = text_reply(std::move(text));
    r.input_tokens = input_tokens;
    r.output_tokens = output_tokens;
    return r;
}

const char* const kSpent =
    "[The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]\n";

// --session-tokens reaches a new session, whose ceiling stops it with the notice. Continued with
// the same ceiling it is still spent, since the save keeps the total; with a higher one it plays on.
void session_tokens() {
    const CheckedExperience c = check_experience("fixtures/good");
    const fs::path save = fresh_dir("session_tokens");
    PlayOptions o = options(save, 1);
    o.session_tokens = 100;

    ScriptedBackend first;
    first.push(narrate_reply("Time passes."));
    first.push(counted_reply("Time passes.", 90, 20));  // the narrator's call takes the total past 100
    std::string out;
    CHECK_EQ(play(c.game, first, o, "I wait.\nI wait longer.\n", out), 0);
    CHECK_EQ(out, std::string("New session saved in the save.\n"
                              "scene.gate\n"
                              "> Time passes.\n"
                              "\n"
                              "> ") +
                      kSpent +
                      "\n"
                      "> \n");
    CHECK_EQ(first.requests().size(), 2u);

    ScriptedBackend same;
    CHECK_EQ(play(c.game, same, o, "Again.\n", out), 0);
    CHECK_EQ(out, std::string("Continuing the saved session.\n"
                              "scene.gate\n"
                              "> ") +
                      kSpent +
                      "\n"
                      "> \n");
    CHECK(same.requests().empty());

    o.session_tokens = 1000;
    ScriptedBackend higher;
    push_narration(higher, "The night goes on.");
    CHECK_EQ(play(c.game, higher, o, "Again.\n", out), 0);
    CHECK_EQ(out,
             "Continuing the saved session.\n"
             "scene.gate\n"
             "> The night goes on.\n"
             "\n"
             "> \n");
    CHECK_EQ(higher.requests().size(), 2u);
}

// --context-tokens reaches a continued session: three turns whose last reply reports 1050 tokens
// fold nothing under the experience's default budget, continued or not, but continued with a
// budget of 1000 the next turn first makes a summary call, which the player does not see.
void context_tokens() {
    const CheckedExperience c = check_experience("fixtures/good");
    CHECK(!c.game.budget.context_tokens.has_value());  // the default budget, 60000, holds
    const fs::path save = fresh_dir("context_tokens");
    PlayOptions o = options(save, 1);

    ScriptedBackend first;
    const std::tuple<const char*, int, int> replies[] = {{"One.", 300, 60}, {"Two.", 520, 60}, {"Three.", 900, 150}};
    for (const auto& [text, input, output] : replies) {
        Response narrate = narrate_reply(text);
        narrate.input_tokens = input;
        narrate.output_tokens = output;
        first.push(std::move(narrate));
        first.push(text_reply(text));
    }
    std::string out;
    CHECK_EQ(play(c.game, first, o, "I wait.\nI wait longer.\nI listen.\n", out), 0);
    CHECK_EQ(first.requests().size(), 6u);

    ScriptedBackend unchanged;
    Response four = narrate_reply("Four.");
    four.input_tokens = 900;
    four.output_tokens = 150;
    unchanged.push(std::move(four));
    unchanged.push(text_reply("Four."));
    CHECK_EQ(play(c.game, unchanged, o, "I wait again.\n", out), 0);
    CHECK_EQ(unchanged.requests().size(), 2u);
    if (unchanged.requests().size() == 2) {
        CHECK_EQ(unchanged.requests()[0].max_tokens, 16000);  // the thinker's limit
        CHECK_EQ(unchanged.requests()[1].max_tokens, 16000);  // the narrator's
    }

    o.context_tokens = 1000;
    ScriptedBackend folding;
    folding.push(text_reply("You waited at the gate."));
    push_narration(folding, "The gate stays shut.");
    CHECK_EQ(play(c.game, folding, o, "I knock.\n", out), 0);
    CHECK_EQ(out,
             "Continuing the saved session.\n"
             "scene.gate\n"
             "> The gate stays shut.\n"
             "\n"
             "> \n");
    CHECK_EQ(folding.requests().size(), 3u);  // the summary's, the thinker's and the narrator's
    if (folding.requests().size() == 3) {
        const Request& summary = folding.requests()[0];
        CHECK_EQ(summary.max_tokens, 1024);  // SessionOptions::summary_max_tokens
        CHECK(!summary.messages.empty() && !summary.messages[0].blocks.empty() &&
              std::holds_alternative<TextBlock>(summary.messages[0].blocks[0]) &&
              std::get<TextBlock>(summary.messages[0].blocks[0]).text.rfind("Fold the turns below", 0) == 0);
        // The summary, in the part sent fresh each turn before the line (BRIEF-S6-06).
        const Request& turn = folding.requests()[1];
        CHECK(!turn.messages.empty() && !turn.messages.back().blocks.empty() &&
              std::holds_alternative<TextBlock>(turn.messages.back().blocks[0]) &&
              contains(std::get<TextBlock>(turn.messages.back().blocks[0]).text, "You waited at the gate."));
    }
}

// The line at the end of play: the whole prompt is the three input figures added up, which here
// need 64 bits; "1 call" for one; a sum past the largest count is held there.
void usage_lines() {
    AnthropicUsage several;
    several.calls = 3;
    several.input_tokens = 1200;
    several.cache_write_tokens = 4000000000;
    several.cache_read_tokens = 8000000000;
    several.output_tokens = 5000000000;
    CHECK_EQ(usage_line(several),
             "Model use: 3 calls, 12000001200 input tokens (8000000000 read from the cache, 4000000000 written to "
             "it), 5000000000 output tokens.");

    AnthropicUsage one;
    one.calls = 1;
    one.input_tokens = 2500;
    one.output_tokens = 300;
    CHECK_EQ(usage_line(one),
             "Model use: 1 call, 2500 input tokens (0 read from the cache, 0 written to it), 300 output tokens.");

    AnthropicUsage most;
    most.calls = 2;
    most.input_tokens = 1;
    most.cache_write_tokens = 9223372036854775807;
    most.cache_read_tokens = 9223372036854775807;
    most.output_tokens = 9223372036854775807;
    CHECK_EQ(usage_line(most),
             "Model use: 2 calls, 9223372036854775807 input tokens (9223372036854775807 read from the cache, "
             "9223372036854775807 written to it), 9223372036854775807 output tokens.");
}

// play_and_report: after the session, whatever came of it, the line of model use if the tally
// counts a call, on a line of its own even when /quit left the prompt's line open, as it does with
// input from a file or pipe, which nothing echoes. With no call counted, the output is play's alone.
void model_use_after_play() {
    const CheckedExperience c = check_experience("fixtures/good");
    AnthropicUsage one;
    one.calls = 1;
    one.input_tokens = 2500;
    one.output_tokens = 300;
    const std::string used =
        "Model use: 1 call, 2500 input tokens (0 read from the cache, 0 written to it), 300 output tokens.\n";
    const std::string played = "New session saved in the save.\n"
                               "scene.gate\n"
                               "> Time passes.\n"
                               "\n"
                               "> ";

    const auto report = [&](const fs::path& save, const std::string& input, const AnthropicUsage& usage,
                            std::string& output) {
        ScriptedBackend backend;
        push_narration(backend, "Time passes.");
        std::istringstream in(input);
        StreamInput lines(in);
        StringOutput out;
        const int code = play_and_report(c.game, backend, usage, options(save, 1), lines, out);
        output = out.text;
        return code;
    };

    std::string out;
    CHECK_EQ(report(fresh_dir("report_quit"), "I wait.\n/quit\n", one, out), 0);
    CHECK_EQ(out, played + "\n" + used);
    CHECK_EQ(report(fresh_dir("report_end"), "I wait.\n", one, out), 0);
    CHECK_EQ(out, played + "\n" + used);  // the end of input has ended the prompt's line already
    CHECK_EQ(report(fresh_dir("report_none"), "I wait.\n/quit\n", AnthropicUsage{}, out), 0);
    CHECK_EQ(out, played);

    const fs::path taken = fresh_dir("report_taken");
    fs::create_directories(taken);
    std::ofstream(taken / "notes.txt", std::ios::binary) << "mine\n";
    CHECK_EQ(report(taken, "I wait.\n", one, out), 1);
    CHECK(out.rfind("cannot create a save in ", 0) == 0);
    CHECK(out.size() > used.size() && out.compare(out.size() - used.size(), used.size(), used) == 0 &&
          out[out.size() - used.size() - 1] == '\n');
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
    session_tokens();
    context_tokens();
    usage_lines();
    model_use_after_play();
    stream_input();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);  // every save the checks made
    return test_result();
}
