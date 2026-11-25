// Helpers shared by the session tests (BRIEF-S1-08): fixture games, canned model replies, what a
// request held, and temporary save directories.
#pragma once
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

#ifndef SESSION_TEST_TMP
#error "SESSION_TEST_TMP must name the build-tree folder for this test's temporary directories"
#endif

namespace session_test {

namespace fs = std::filesystem;
using namespace engine;

// The fixture experience tests/session/fixtures/<name>, which must build with no problems.
inline Game load_game(const std::string& name) {
    const Experience exp = load_experience(fs::path("fixtures") / name);
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "fixture " << name << ": " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

// A fixture game, a scripted model and a session over them, kept in one place so that the
// session's pointers to the game and the model stay valid. Push replies before playing a turn.
struct Table {
    Game game;
    ScriptedBackend model;
    std::optional<Session> session;

    Table(const std::string& fixture, Dice dice, SessionOptions opts = {}) : game(load_game(fixture)) {
        session.emplace(game, model, std::move(dice), std::move(opts));
    }
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

    Session& s() { return *session; }
    const Store& store() const { return session->store(); }
};

// ---- Canned replies ----

inline ToolCall call(std::string id, std::string name, std::string args) {
    return ToolCall{std::move(id), std::move(name), std::move(args)};
}

// A reply of text alone.
inline Response say(std::string text, StopReason stop = StopReason::Finished) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = stop;
    return r;
}

// A reply asking for tool calls, with text before them unless `text` is empty.
inline Response ask(std::vector<ToolCall> calls, std::string text = "") {
    Response r;
    if (!text.empty()) r.content.emplace_back(TextBlock{std::move(text)});
    for (ToolCall& c : calls) r.content.emplace_back(std::move(c));
    r.stop = StopReason::ToolUse;
    return r;
}

// ---- What a request held ----

inline const char* role_name(Role role) {
    return role == Role::User ? "user" : "assistant";
}

// Every block of a message, one per line.
inline std::string render(const Message& m) {
    std::string out;
    for (const Block& block : m.blocks) {
        out += role_name(m.role);
        if (const auto* t = std::get_if<TextBlock>(&block)) {
            out += " text: " + t->text;
        } else if (const auto* c = std::get_if<ToolCall>(&block)) {
            out += " call " + c->id + " " + c->name + " " + c->args_json;
        } else if (const auto* r = std::get_if<ToolResult>(&block)) {
            out += " result " + r->call_id + (r->is_error ? " error " : " ok ") + r->content;
        } else if (const auto* o = std::get_if<OpaqueBlock>(&block)) {
            out += " opaque " + o->provider + " " + o->data;
        }
        out += '\n';
    }
    return out;
}

// The whole request, so two requests can be compared as text.
inline std::string render(const Request& r) {
    std::string out = "system:\n" + r.system + "messages:\n";
    for (const Message& m : r.messages) out += "--\n" + render(m);
    out += "tools:\n";
    for (const ToolDef& t : r.tools) {
        out += t.name + " (";
        for (const ValueDecl& p : t.params) out += p.name + " " + kind_name(p.kind) + ",";
        out += ") " + t.description + "\n";
    }
    out += "max_tokens: " + std::to_string(r.max_tokens) + "\n";
    return out;
}

// The turn's opening block (BRIEF-S2-05): the first text block of the request's first message, or
// "" if that is not a text block.
inline std::string opening_of(const Request& r) {
    if (r.messages.empty() || r.messages[0].blocks.empty()) return "";
    const auto* t = std::get_if<TextBlock>(&r.messages[0].blocks[0]);
    return t != nullptr ? t->text : "";
}

// Every message of the request, one block per line, with the opening block left out: the turns
// of the window, the player's input, and the exchanges of the turn so far.
inline std::string render_turns(const Request& r) {
    std::string out;
    for (std::size_t i = 0; i < r.messages.size(); ++i) {
        Message m = r.messages[i];
        if (i == 0 && !m.blocks.empty()) m.blocks.erase(m.blocks.begin());
        out += render(m);
    }
    return out;
}

// The text of a message made of one text block, or "" otherwise.
inline std::string only_text(const Message& m) {
    if (m.blocks.size() != 1) return "";
    const auto* t = std::get_if<TextBlock>(&m.blocks[0]);
    return t != nullptr ? t->text : "";
}

// The tool result blocks of a message.
inline std::vector<ToolResult> results_in(const Message& m) {
    std::vector<ToolResult> out;
    for (const Block& block : m.blocks) {
        if (const auto* r = std::get_if<ToolResult>(&block)) out.push_back(*r);
    }
    return out;
}

inline std::int64_t integer_of(const Store& store, const std::string& id, const std::string& value) {
    const Value* v = store.get(id, value);
    const auto* i = v != nullptr ? std::get_if<std::int64_t>(&v->data) : nullptr;
    CHECK(i != nullptr);
    return i != nullptr ? *i : -1000;
}

inline std::string display_of(const Store& store, const std::string& id, const std::string& value) {
    const Value* v = store.get(id, value);
    CHECK(v != nullptr);
    return v != nullptr ? to_display(*v) : "";
}

// ---- Files ----

// A fresh directory under the build tree for one test, removed when the test ends. Declare it
// before any Session that saves into it, so the session closes its log before the directory goes.
class TempDir {
public:
    explicit TempDir(const std::string& name) : path_(fs::path(u8"" SESSION_TEST_TMP) / name) {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
        fs::create_directories(path_);
    }
    ~TempDir() {
        std::error_code ignored;
        fs::remove_all(path_, ignored);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const fs::path& path() const { return path_; }
    fs::path operator/(const std::string& name) const { return path_ / name; }

private:
    fs::path path_;
};

inline std::string read_bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

inline void write_bytes(const fs::path& p, std::string_view bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

inline std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        out.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return out;
}

// `text` with its first `from` replaced by `to`; checks that `from` is there.
inline std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) {
        std::cerr << "    '" << from << "' is not in:\n" << text << '\n';
        return text;
    }
    return text.replace(at, from.size(), to);
}

// ---- Running tests ----

// Runs one test, counting an exception that escapes it as a failure.
inline void run(const char* name, void (*test)()) {
    try {
        test();
    } catch (const std::exception& e) {
        std::cerr << name << ": unexpected exception: " << e.what() << '\n';
        ++engine_test::failures();
    }
}

// Runs `f`, which must throw E, and returns the message ("" if it did not throw E).
template <typename E, typename F>
std::string error_from(F&& f, const char* expr, const char* file, int line) {
    try {
        f();
    } catch (const E& e) {
        return e.what();
    } catch (const std::exception& e) {
        engine_test::fail(expr, file, line);
        std::cerr << "    threw another exception: " << e.what() << '\n';
        return "";
    }
    engine_test::fail(expr, file, line);
    std::cerr << "    did not throw\n";
    return "";
}

inline void check_starts(const std::string& text, std::string_view prefix, const char* expr, const char* file,
                         int line) {
    if (text.compare(0, prefix.size(), prefix) == 0) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    text: " << text << "\n    does not start with: " << prefix << '\n';
}

}  // namespace session_test

#define ERROR_FROM(type, expr) \
    ::session_test::error_from<type>([&] { expr; }, #type " from " #expr, __FILE__, __LINE__)
#define CHECK_STARTS(text, prefix) \
    ::session_test::check_starts((text), (prefix), #text " starts with " #prefix, __FILE__, __LINE__)
