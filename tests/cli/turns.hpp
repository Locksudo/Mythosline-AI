// Helpers shared by BRIEF-S7-10's tests of serve and play: canned replies that report what they used, a
// session served in-process with each role's scripted backend, and its messages, as sent and parsed.
#pragma once
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "cli.hpp"
#include "engine/scripted_backend.hpp"
#include "test_case.hpp"

namespace turns_test {

using namespace engine;
using namespace engine::cli;
using json = nlohmann::json;

const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";
const std::string kUnreachable = "The Storyteller could not be reached: timed out";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

inline std::string file_text(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    CHECK(file.good());
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

// ---- Canned replies ----

inline Response say(std::string text) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = StopReason::Finished;
    return r;
}

inline Response call(std::string name, std::string args_json) {
    Response r;
    r.content.emplace_back(ToolCall{"call_1", std::move(name), std::move(args_json)});
    r.stop = StopReason::ToolUse;
    return r;
}

// The thinker's call to engine.narrate with `beat`.
inline Response narrate(const std::string& beat) {
    return call("engine.narrate", json({{"beat", beat}}).dump());
}

// `r`, answered by `model` and reporting a prompt of `input` tokens, of which `cached` were read from a
// cache and `written` written to one, and a reply of `output`.
inline Response counted(Response r, std::string model, int input, int cached, int written, int output) {
    r.model = std::move(model);
    r.input_tokens = input;
    r.cached_tokens = cached;
    r.written_tokens = written;
    r.output_tokens = output;
    return r;
}

// A turn that says `text` and does nothing else: the thinker's call and the narrator's.
inline void push_told(ScriptedRoles& models, const std::string& text) {
    models.thinker.push(narrate(text));
    models.narrator.push(say(text));
}

// ---- Serving ----

struct Served {
    int code = 0;
    std::string raw;               // standard output
    std::vector<std::string> lines;
    std::vector<json> messages;    // the lines, parsed
    std::string err;               // standard error
};

inline void read_messages(Served& served) {
    std::istringstream in(served.raw);
    for (std::string line; std::getline(in, line);) {
        json m = json::parse(line, nullptr, false);
        CHECK(m.is_object());
        if (!m.is_object()) continue;
        served.lines.push_back(line);
        served.messages.push_back(std::move(m));
    }
}

// `mythosline serve` with `opts`, given `input`.
inline Served run(const ServeOptions& opts, const std::string& input) {
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    StringOutput err;
    Served served;
    served.code = run_serve(opts, in, out, err);
    served.raw = out.text;
    served.err = err.text;
    read_messages(served);
    return served;
}

// `mythosline serve <experience> --scripted <test case>`, given `input`.
inline Served run_scripted(const std::string& experience, const std::string& test_case, const std::string& input) {
    ServeOptions opts;
    opts.play.experience = experience;
    opts.scripted_text = test_case;
    opts.scripted = test_case;
    return run(opts, input);
}

// The message loop on `session`, given `input`.
inline Served run_session(const Game& game, Session& session, bool continued, const std::string& input) {
    std::istringstream in_stream(input);
    StreamInput in(in_stream);
    StringOutput out;
    Served served;
    served.code = serve_session(game, session, continued, in, out);
    served.raw = out.text;
    read_messages(served);
    return served;
}

// One run of a live serve on the save `dir`, as run_serve makes it, but with `models`: a new session with
// seed 1, or the one saved there continued.
inline Served run_saved(const Game& game, ScriptedRoles& models, const std::filesystem::path& dir,
                        const std::string& input) {
    PlayOptions opts;
    opts.save = dir;
    opts.save_text = "the save";
    opts.seed = 1;
    bool continued = false;
    Session session = open_session(game, models.roles(), opts, continued);
    return run_session(game, session, continued, input);
}

inline std::string turn_line(const std::string& player, const std::string& text) {
    return "{\"type\":\"turn\",\"player\":\"" + player + "\",\"text\":\"" + text + "\"}\n";
}

const std::string kRetry = "{\"type\":\"retry\"}\n";
const std::string kClose = "{\"type\":\"close\"}\n";

// The messages of `type` to `viewer`, in order; an empty viewer takes those that name none.
inline std::vector<json> sent(const Served& served, const std::string& type, const std::string& viewer) {
    std::vector<json> out;
    for (const json& m : served.messages) {
        if (m.value("type", "") == type && m.value("viewer", "") == viewer) out.push_back(m);
    }
    return out;
}

// The texts of the error messages, in order, each after its kind and a space.
inline std::vector<std::string> errors(const Served& served) {
    std::vector<std::string> out;
    for (const json& m : sent(served, "error", "")) out.push_back(m.value("kind", "") + " " + m.value("text", ""));
    return out;
}

inline void check_lines(const std::vector<std::string>& got, const std::vector<std::string>& expected) {
    CHECK(got == expected);
    if (got == expected) return;
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

// ---- Saves ----

// An empty path under `root`, this test's own folder of the build tree.
inline std::filesystem::path fresh_dir(const std::filesystem::path& root, const std::string& name) {
    const std::filesystem::path dir = root / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir.parent_path());
    return dir;
}

}  // namespace turns_test
