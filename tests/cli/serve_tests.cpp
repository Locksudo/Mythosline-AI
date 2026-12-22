// serve's message loop (BRIEF-S3-05) with the scripted backend: each message written as one line and
// flushed before the next, in every served case too, input lines ending in \r\n, a turn's text as
// sent, escaping and UTF-8, a reply and a reason that are not valid UTF-8, a session that fails
// part-way, a live-style session continued from its save, the ceiling in force, and, at protocol 2
// (BRIEF-S4-05), no secret sent to a player at a table of two who may not see it. Runs from
// tests/cli, so the experiences are fixtures/serve, fixtures/good and fixtures/table, and the lines
// in are input/.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/dice.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "test_case.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;
using Clock = std::chrono::steady_clock;

namespace {

// Records each write and each flush, in the order they happen.
class RecordingOutput : public Output {
public:
    struct Event {
        bool flush = false;
        std::string text;  // a write's text
    };
    std::vector<Event> events;

    void write(std::string_view s) override { events.push_back(Event{false, std::string(s)}); }
    void flush() override { events.push_back(Event{true, std::string()}); }

    // Every write, joined.
    std::string text() const {
        std::string all;
        for (const Event& e : events) all += e.text;
        return all;
    }
    // The lines written, each without its '\n'.
    std::vector<std::string> lines() const {
        std::vector<std::string> out;
        std::istringstream in(text());
        std::string line;
        while (std::getline(in, line)) out.push_back(line);
        return out;
    }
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
// escapes; serve's single backend then answers the narrator's call with the next reply queued.
Response narrate_reply(const std::string& beat) {
    return call_reply("engine.narrate", "{\"beat\":\"" + beat + "\"}");
}

// A narration as one backend gives it: the thinker's call to engine.narrate, then the narrator's
// reply, `text` (BRIEF-S6-10, choice 14).
void push_narration(ScriptedBackend& backend, const std::string& text) {
    backend.push(narrate_reply(text));
    backend.push(text_reply(text));
}

const CheckedExperience& serve_fixture() {
    static const CheckedExperience c = check_experience("fixtures/serve");
    return c;
}

// Plays `input` through serve_session, with a new session of `game` on `backend` and `dice`, unsaved.
int serve(const Game& game, ScriptedBackend& backend, Dice dice, const std::string& input, RecordingOutput& out,
          Clock::duration* slowest = nullptr) {
    Session session(game, backend, std::move(dice));
    std::istringstream in(input);
    StreamInput lines(in);
    return serve_session(game, session, false, lines, out, slowest);
}

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

bool starts_with(std::string_view text, std::string_view start) {
    return text.substr(0, start.size()) == start;
}

// Every message is one write of one whole line, a JSON object with its type first, and a flush
// follows it before the next is written. Returns the messages' types, in order.
std::vector<std::string> checked_messages(const RecordingOutput& out) {
    const std::string_view start = "{\"type\":\"";
    std::vector<std::string> types;
    CHECK_EQ(out.events.size() % 2, 0u);
    for (std::size_t i = 0; i + 1 < out.events.size(); i += 2) {
        const RecordingOutput::Event& w = out.events[i];
        CHECK(!w.flush);
        CHECK(starts_with(w.text, start));
        CHECK(w.text.size() >= 3 && w.text.compare(w.text.size() - 2, 2, "}\n") == 0);
        CHECK_EQ(w.text.find('\n'), w.text.size() - 1);  // the line feed that ends it, and no other
        CHECK(out.events[i + 1].flush);
        const std::size_t end = w.text.find('"', start.size());
        if (end != std::string::npos) types.push_back(w.text.substr(start.size(), end - start.size()));
    }
    return types;
}

const char* const kTurn = "{\"type\":\"turn\",\"text\":\"I wait.\"}\n";

// The action case's replies, a refused line, and a second turn: every message is one write of one
// whole line, a JSON object with its type first, and a flush follows it before the next is written.
// The slowest turn is raised from nothing, and a longer one already given is kept.
void one_line_each() {
    const CheckedExperience& c = serve_fixture();
    CHECK(c.runnable);
    const auto push_all = [](ScriptedBackend& backend) {
        backend.push(call_reply("action.hunt", R"({"prey":"a rat","character":"character.vesna"})"));
        backend.push(call_reply("engine.set_value", R"({"entity":"scene.crypt","value":"mood","to":"uneasy"})"));
        push_narration(backend, "The rat is enough for now.");
        push_narration(backend, "Darkness.");
    };
    const std::string input = std::string(kTurn) + "not json\n" + kTurn;

    ScriptedBackend backend;
    push_all(backend);
    RecordingOutput out;
    Clock::duration slowest = Clock::duration::zero();
    CHECK_EQ(serve(c.game, backend, Dice::from_list({7, 3, 9}), input, out, &slowest), 0);
    CHECK(slowest > Clock::duration::zero());

    CHECK(out.events.size() >= 2 * 15);  // ready, state, an action, four changes, a change, pieces, ...
    checked_messages(out);
    const std::vector<std::string> lines = out.lines();
    CHECK(lines.size() > 2 && starts_with(lines[0], "{\"type\":\"ready\",") &&
          starts_with(lines[1], "{\"type\":\"state\","));
    CHECK(!lines.empty() && starts_with(lines.back(), "{\"type\":\"turn_end\",\"viewer\":\"character.vesna\","
                                                      "\"turn\":2,\"narration\":\"Darkness.\","));

    ScriptedBackend again;
    push_all(again);
    RecordingOutput same;
    Clock::duration longest = std::chrono::hours(1);
    CHECK_EQ(serve(c.game, again, Dice::from_list({7, 3, 9}), input, same, &longest), 0);
    CHECK(longest == std::chrono::hours(1));
    CHECK_EQ(same.text(), out.text());
}

// Every served case of the message files, played through run_serve on its lines in: each message,
// of all eleven types between them, is one line, written at once and flushed before the next. Nothing
// goes to standard error.
void every_case_flushed() {
    const char* const cases[][2] = {
        {"scenes", "pieces"},  {"scenes", "action"},  {"scenes", "refused"},   {"scenes", "fold"},
        {"scenes", "notices"}, {"scenes", "ceiling"}, {"scenes", "bad_lines"}, {"failing", "dice_run_out"},
    };
    std::set<std::string> seen;
    for (const auto& [dir, name] : cases) {
        ServeOptions opts;
        opts.play.experience = "fixtures/serve";
        opts.scripted_text = std::string("fixtures/serve/") + dir + "/tests/" + name + ".toml";
        opts.scripted = opts.scripted_text;
        std::ifstream file(std::string("input/serve_") + name + ".jsonl", std::ios::binary);
        CHECK(file.good());
        StreamInput in(file);
        RecordingOutput out;
        RecordingOutput err;
        CHECK_EQ(run_serve(opts, in, out, err), std::string_view(dir) == "failing" ? 1 : 0);
        CHECK(err.events.empty());
        for (std::string& type : checked_messages(out)) seen.insert(std::move(type));
    }
    const std::set<std::string> all = {"ready",  "state",  "turn_start", "summarising", "text",  "discard",
                                       "action", "change", "notice",     "turn_end",    "error"};
    CHECK(seen == all);
}

// Lines ending in \r\n are read as if they ended in \n: an empty line is refused the same way, and
// the turns are played the same.
void crlf_input() {
    const CheckedExperience& c = serve_fixture();
    const auto run = [&](const std::string& input) {
        ScriptedBackend backend;
        push_narration(backend, "Time passes.");
        push_narration(backend, "More time passes.");
        RecordingOutput out;
        CHECK_EQ(serve(c.game, backend, Dice::seeded(1), input, out), 0);
        return out.text();
    };
    const std::string lf = run("{\"type\":\"turn\",\"text\":\"I wait.\"}\n\n{\"type\":\"turn\",\"text\":\"Again.\"}\n");
    const std::string crlf =
        run("{\"type\":\"turn\",\"text\":\"I wait.\"}\r\n\r\n{\"type\":\"turn\",\"text\":\"Again.\"}\r\n");
    CHECK_EQ(crlf, lf);
    CHECK(contains(lf, "{\"type\":\"error\",\"kind\":\"bad_message\",\"text\":\"the line is not a JSON object\"}\n"));
    CHECK(contains(lf, "\"narration\":\"Time passes.\""));
    CHECK(contains(lf, "\"narration\":\"More time passes.\""));
    CHECK(lf.find('\r') == std::string::npos);
}

// A turn's text reaches the model exactly as sent: only the check for an empty turn trims it. The
// thinker's request is the first; the narrator's, the second, is sent the brief.
void text_as_sent() {
    const CheckedExperience& c = serve_fixture();
    ScriptedBackend backend;
    push_narration(backend, "Time passes.");
    RecordingOutput out;
    CHECK_EQ(serve(c.game, backend, Dice::seeded(1), "{\"type\":\"turn\",\"text\":\"  I wait.\\t \"}\n", out), 0);
    CHECK_EQ(backend.requests().size(), 2u);
    const std::vector<Message> none;
    const std::vector<Message>& messages = backend.requests().empty() ? none : backend.requests()[0].messages;
    const bool text_last = !messages.empty() && !messages.back().blocks.empty() &&
                           std::holds_alternative<TextBlock>(messages.back().blocks.back());
    CHECK(text_last);
    if (text_last) CHECK_EQ(std::get<TextBlock>(messages.back().blocks.back()).text, "  I wait.\t ");
}

// A quote, a backslash and a tab in a piece are escaped; a narration holding a blank line is one
// line, its line feeds escaped, and so is a piece holding them; é and an emoji are written as UTF-8,
// never as \u escapes. The narration is the narrator's one reply, numbered 3, one past the thinker's
// two calls (BRIEF-S6-10).
void escaping_and_utf8() {
    const CheckedExperience& c = serve_fixture();
    const std::string narration = "He said \"no\", \\ then\ttabbed. \xC3\xA9 \xF0\x9F\x98\x80\n\nDone.";
    ScriptedBackend backend;
    backend.push(text_reply("He said \"no\", \\ then\ttabbed. \xC3\xA9 \xF0\x9F\x98\x80", StopReason::Paused));
    backend.push(narrate_reply("Done."));
    backend.push(text_reply(narration));
    RecordingOutput out;
    CHECK_EQ(serve(c.game, backend, Dice::seeded(1), kTurn, out), 0);
    const std::vector<std::string> lines = out.lines();
    CHECK_EQ(lines.size(), 2u + 1u + 7u + 1u);  // ready, state, turn_start, seven pieces, turn_end
    if (lines.size() == 11) {
        CHECK_EQ(lines[2], "{\"type\":\"turn_start\",\"viewer\":\"character.vesna\",\"turn\":1,"
                           "\"player\":\"character.vesna\",\"text\":\"I wait.\"}");
        CHECK_EQ(lines[3], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"He \"}");
        CHECK_EQ(lines[4], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"said \"}");
        CHECK_EQ(lines[5], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"\\\"no\\\", \"}");
        CHECK_EQ(lines[6], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"\\\\ \"}");
        CHECK_EQ(lines[7],
                 "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"then\\ttabbed. \"}");
        CHECK_EQ(lines[8], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,\"text\":\"\xC3\xA9 \"}");
        CHECK_EQ(lines[9], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":3,"
                           "\"text\":\"\xF0\x9F\x98\x80\\n\\nDone.\"}");
        CHECK(starts_with(lines[10], "{\"type\":\"turn_end\",\"viewer\":\"character.vesna\",\"turn\":1,"
                                     "\"narration\":\"He said "
                                     "\\\"no\\\", \\\\ then\\ttabbed. \xC3\xA9 \xF0\x9F\x98\x80\\n\\nDone.\","
                                     "\"budget\":"));
    }
    CHECK(!contains(out.text(), "\\u"));
}

// A canned narrator reply whose text is not valid UTF-8: the pieces and the narration hold U+FFFD in
// its place. The narration is reply 2, one past the thinker's call.
void invalid_utf8_reply() {
    const CheckedExperience& c = serve_fixture();
    ScriptedBackend backend;
    backend.push(narrate_reply("Bad byte."));
    backend.push(text_reply("Bad \xFF byte."));
    RecordingOutput out;
    CHECK_EQ(serve(c.game, backend, Dice::seeded(1), kTurn, out), 0);
    const std::vector<std::string> lines = out.lines();
    CHECK_EQ(lines.size(), 2u + 1u + 3u + 1u);  // ready, state, turn_start, three pieces, turn_end
    if (lines.size() == 7) {
        CHECK_EQ(lines[3], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":2,\"text\":\"Bad \"}");
        CHECK_EQ(lines[4], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":2,\"text\":\"\xEF\xBF\xBD \"}");
        CHECK_EQ(lines[5], "{\"type\":\"text\",\"viewer\":\"character.vesna\",\"reply\":2,\"text\":\"byte.\"}");
        CHECK(starts_with(lines[6], "{\"type\":\"turn_end\",\"viewer\":\"character.vesna\",\"turn\":1,"
                                    "\"narration\":\"Bad \xEF\xBF\xBD byte.\","));
    }
}

// A reason that is not valid UTF-8 (on Linux, a --scripted path given with a 0xFF byte puts one in
// a reason): standard error gets it as it is, and the failed error, written with the replace error
// handler, holds U+FFFD in its place, as one line, flushed.
void reason_not_utf8() {
    RecordingOutput out;
    RecordingOutput err;
    CHECK_EQ(serve_not_started(out, err, StartReason::Other, "bad \xFF byte"), 1);
    CHECK_EQ(checked_messages(out).size(), 1u);
    CHECK_EQ(out.text(), "{\"type\":\"error\",\"kind\":\"failed\",\"text\":\"bad \xEF\xBF\xBD byte\","
                         "\"reason\":\"other\"}\n");
    CHECK_EQ(err.text(), "bad \xFF byte\n");
}

// A session that fails part-way: its dice list is empty, so the Rouse check throws a DiceError.
// The error of kind failed is the last message, the code is 1, and the next line is never read.
void fails_part_way() {
    const CheckedExperience& c = serve_fixture();
    ScriptedBackend backend;
    backend.push(call_reply("action.rouse", R"({"character":"character.vesna"})"));
    backend.push(text_reply("Never sent."));
    backend.push(text_reply("Never sent either."));
    RecordingOutput out;
    CHECK_EQ(serve(c.game, backend, Dice::from_list({}), std::string(kTurn) + kTurn, out), 1);
    const std::vector<std::string> lines = out.lines();
    CHECK_EQ(lines.size(), 4u);  // ready, state, the turn's turn_start, the error
    if (lines.size() == 4) {
        CHECK_EQ(lines[3],
                 "{\"type\":\"error\",\"kind\":\"failed\",\"text\":\"the dice list ran out: 1 dice wanted, 0 left\"}");
    }
    CHECK_EQ(backend.remaining(), 2u);
}

// A live-style session saved in a directory, then the same session continued from its save:
// "continued" is false, then true, and the tokens used are carried over.
void continued_from_save() {
    const CheckedExperience& c = serve_fixture();
    PlayOptions opts;
    opts.experience = "fixtures/serve";
    opts.save = fresh_dir("continued");
    opts.save_text = "the save";
    opts.seed = 1;

    {
        ScriptedBackend backend;
        Response narrate = narrate_reply("Time passes.");
        narrate.input_tokens = 100;
        narrate.output_tokens = 20;
        backend.push(std::move(narrate));
        backend.push(text_reply("Time passes."));
        bool continued = true;
        Session session = open_session(c.game, backend, opts, continued);
        CHECK(!continued);
        std::istringstream in(kTurn);
        StreamInput lines(in);
        RecordingOutput out;
        CHECK_EQ(serve_session(c.game, session, continued, lines, out), 0);
        const std::vector<std::string> sent = out.lines();
        CHECK(!sent.empty() &&
              starts_with(sent[0], "{\"type\":\"ready\",\"viewer\":\"character.vesna\",\"protocol\":3,\"experience\":"
                                   "\"Serve Crypt\",\"scene\":\"scene.crypt\",\"continued\":false,\"players\":"
                                   "[\"character.vesna\"],\"budget\":{\"used\":0,\"ceiling\":500000,"));
        CHECK(!sent.empty() && contains(sent[0], ",\"turn\":0,\"opening\":false,\"waiting\":null,\"status\":[]}"));
        // No turn played yet, none waiting, and no status lines.
        CHECK(!sent.empty() && contains(sent.back(), "\"budget\":{\"used\":120,\"ceiling\":500000,\"spent\":false,\"total\":120}"));
    }
    CHECK(fs::exists(opts.save / "header.json"));

    ScriptedBackend backend;
    bool continued = false;
    Session session = open_session(c.game, backend, opts, continued);
    CHECK(continued);
    std::istringstream in("");
    StreamInput lines(in);
    RecordingOutput out;
    CHECK_EQ(serve_session(c.game, session, continued, lines, out), 0);
    const std::vector<std::string> sent = out.lines();
    CHECK_EQ(sent.size(), 2u);  // ready and state; the end of input ends the session
    CHECK(!sent.empty() && starts_with(sent[0], "{\"type\":\"ready\",\"viewer\":\"character.vesna\",\"protocol\":3,"
                                                "\"experience\":\"Serve Crypt\",\"scene\":\"scene.crypt\","
                                                "\"continued\":true,\"players\":[\"character.vesna\"],"
                                                "\"budget\":{\"used\":120,\"ceiling\":500000,\"spent\":false,\"total\":120},"
                                                "\"digest\":\""));
    // The latest turn, played before the resume; no status lines.
    CHECK(!sent.empty() && contains(sent[0], ",\"turn\":1,\"opening\":false,\"waiting\":null,\"status\":[]}"));
    CHECK(backend.requests().empty());
}

// The ceiling in force: an experience whose session_tokens is set gives that ceiling, one with none
// gives null; spent is false either way before any call.
void ceiling_in_force() {
    const auto ready_of = [](const Game& game) {
        ScriptedBackend backend;
        RecordingOutput out;
        CHECK_EQ(serve(game, backend, Dice::seeded(1), "", out), 0);
        const std::vector<std::string> lines = out.lines();
        return lines.empty() ? std::string() : lines[0];
    };
    CHECK(contains(ready_of(serve_fixture().game), ",\"budget\":{\"used\":0,\"ceiling\":500000,\"spent\":false,\"total\":0},"));
    const CheckedExperience good = check_experience("fixtures/good");
    CHECK(good.runnable);
    CHECK(!good.game.budget.session_tokens.has_value());
    CHECK(contains(ready_of(good.game), ",\"budget\":{\"used\":0,\"ceiling\":null,\"spent\":false,\"total\":0},"));
}

// The viewer a message names straight after its type, or "" if it names none, as an error does.
std::string viewer_of(const std::string& line) {
    const std::string_view start = "{\"type\":\"";
    const std::string_view key = "\",\"viewer\":\"";
    if (!starts_with(line, start)) return "";
    const std::size_t type_end = line.find('"', start.size());
    if (type_end == std::string::npos || line.compare(type_end, key.size(), key) != 0) return "";
    const std::size_t from = type_end + key.size();
    const std::size_t end = line.find('"', from);
    return end == std::string::npos ? "" : line.substr(from, end - from);
}

// fixtures/table's table.toml, its four lines served through serve_session on its dice and canned
// replies (BRIEF-S4-05): every copy of every message is one line flushed before the next, every line
// but an error names a viewer, Wren or Ash, and no player is sent what they may not see. Each clan
// reaches only its own player, and Marcus's no one; neither the fact, the attitude, the spot nor the
// whisper of the refused reply reaches anyone; each whisper reaches its own player once; and Ash's
// senses never reach Wren.
void no_secret_leaks() {
    const CheckedExperience c = check_experience("fixtures/table");
    CHECK(c.runnable);
    const Document* doc = nullptr;
    for (const Document& d : c.exp.documents) {
        if (d.path == "scenes/tests/table.toml") doc = &d;
    }
    CHECK(doc != nullptr);
    if (doc == nullptr) return;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, c, problems);
    CHECK(problems.empty());
    ScriptedBackend backend;
    for (const TestTurn& turn : test.turns) {
        if (turn.summary) backend.push(*turn.summary);
        for (const Response& reply : turn.replies) backend.push(reply);
        if (turn.narrator) backend.push(*turn.narrator);  // one backend answers the narrator's call next
    }
    std::ifstream file("input/serve_table.jsonl", std::ios::binary);
    CHECK(file.good());
    std::stringstream input;
    input << file.rdbuf();

    RecordingOutput out;
    CHECK_EQ(serve(c.game, backend, Dice::from_list(test.dice), input.str(), out), 0);
    CHECK_EQ(backend.remaining(), 0u);  // every turn played, so every reply was asked for
    // Every copy of every message, the whispers included, is one line flushed before the next.
    const std::vector<std::string> types = checked_messages(out);
    CHECK(std::find(types.begin(), types.end(), "whisper") != types.end());
    const std::vector<std::string> lines = out.lines();
    CHECK(!lines.empty());
    std::size_t roof = 0;
    std::size_t coat = 0;
    for (const std::string& line : lines) {
        const auto expect = [&line](bool ok, const char* what) {
            if (!ok) std::cerr << "    " << what << ": " << line << '\n';
            CHECK(ok);
        };
        const std::string viewer = viewer_of(line);
        const bool wren = viewer == "character.wren";
        const bool ash = viewer == "character.ash";
        if (!starts_with(line, "{\"type\":\"error\",")) expect(wren || ash, "no viewer at the table");
        if (wren) {
            expect(!contains(line, "Nosferatu"), "Ash's clan sent to Wren");
            expect(!contains(line, "action.sense"), "a sense action sent to Wren");
        }
        if (ash) expect(!contains(line, "Toreador"), "Wren's clan sent to Ash");
        for (const char* secret :
             {"Ventrue", "owes the Prince", "\"attitude\"", "action.spot", "This is never sent."}) {
            expect(!contains(line, secret), secret);
        }
        if (contains(line, "Someone is watching from the roof.")) {
            ++roof;
            expect(ash, "Ash's whisper sent to another");
        }
        if (contains(line, "A figure in a long coat")) {
            ++coat;
            expect(wren, "Wren's whisper sent to another");
        }
    }
    CHECK_EQ(roof, 1u);
    CHECK_EQ(coat, 1u);
}

}  // namespace

int main() {
    one_line_each();
    every_case_flushed();
    crlf_input();
    text_as_sent();
    escaping_and_utf8();
    invalid_utf8_reply();
    reason_not_utf8();
    fails_part_way();
    continued_from_save();
    ceiling_in_force();
    no_secret_leaks();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);  // every save the checks made
    return test_result();
}
