// Helpers shared by the save tests.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/save.hpp"

#ifndef SAVE_TEST_TMP
#error "SAVE_TEST_TMP must name the build-tree folder for this test's temporary directories"
#endif

namespace save_test {

namespace fs = std::filesystem;

// Where TempDir puts the directory `name`; a child process finds its parent's directory by it.
inline fs::path temp_path(const std::string& name) {
    return fs::path(u8"" SAVE_TEST_TMP) / name;
}

// A fresh directory under the build tree for one test, removed when the test ends.
// Declare it before any SaveWriter, so the writer closes its log before the directory goes.
class TempDir {
public:
    explicit TempDir(const std::string& name) : path_(temp_path(name)) {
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

inline void append_bytes(const fs::path& p, std::string_view bytes) {
    std::ofstream out(p, std::ios::binary | std::ios::app);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

// Runs one test, counting an exception that escapes it as a failure.
inline void run(const char* name, void (*test)()) {
    try {
        test();
    } catch (const std::exception& e) {
        std::cerr << name << ": unexpected exception: " << e.what() << '\n';
        ++engine_test::failures();
    }
}

// Runs `f`, which must throw SaveError, and returns the message ("" if it did not throw).
template <typename F>
std::string save_error(F&& f, const char* expr, const char* file, int line) {
    try {
        f();
    } catch (const engine::SaveError& e) {
        return e.what();
    } catch (const std::exception& e) {
        engine_test::fail(expr, file, line);
        std::cerr << "    threw something other than SaveError: " << e.what() << '\n';
        return "";
    }
    engine_test::fail(expr, file, line);
    std::cerr << "    did not throw SaveError\n";
    return "";
}

// Runs `f`, which must throw SaveError, and returns why (Other if it did not throw).
template <typename F>
engine::SaveProblem save_problem(F&& f, const char* expr, const char* file, int line) {
    try {
        f();
    } catch (const engine::SaveError& e) {
        return e.why;
    }
    engine_test::fail(expr, file, line);
    std::cerr << "    did not throw SaveError\n";
    return engine::SaveProblem::Other;
}

inline void check_contains(const std::string& text, std::string_view part, const char* expr,
                           const char* file, int line) {
    if (text.find(part) != std::string::npos) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    text: " << text << "\n    lacks: " << part << '\n';
}

inline void check_starts(const std::string& text, std::string_view prefix, const char* expr,
                         const char* file, int line) {
    if (text.compare(0, prefix.size(), prefix) == 0) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    text: " << text << "\n    does not start with: " << prefix << '\n';
}

inline void check_ends(const std::string& text, std::string_view suffix, const char* expr,
                       const char* file, int line) {
    if (text.size() >= suffix.size() &&
        text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return;
    }
    engine_test::fail(expr, file, line);
    std::cerr << "    text: " << text << "\n    does not end with: " << suffix << '\n';
}

// ---- Values ----

inline engine::Value integer(std::int64_t n) {
    engine::Value v;
    v.data.emplace<std::int64_t>(n);
    return v;
}

inline engine::Value boolean(bool b) {
    engine::Value v;
    v.data.emplace<bool>(b);
    return v;
}

inline engine::Value text(std::string s) {
    engine::Value v;
    v.data.emplace<std::string>(std::move(s));
    return v;
}

inline engine::Value ref(std::string id) {
    engine::Value v;
    v.data.emplace<engine::Ref>(engine::Ref{std::move(id)});
    return v;
}

inline engine::Value list(engine::List items) {
    engine::Value v;
    v.data.emplace<engine::List>(std::move(items));
    return v;
}

// ---- Records ----

inline engine::LogRecord op(engine::OpType type, std::string entity, std::string value,
                            engine::Value arg) {
    engine::LogRecord r;
    r.type = engine::RecordType::Op;
    r.op.type = type;
    r.op.entity = std::move(entity);
    r.op.value = std::move(value);
    r.op.arg = std::move(arg);
    return r;
}

inline engine::LogRecord roll(int count, int sides, std::string tag, std::vector<int> dice) {
    engine::LogRecord r;
    r.type = engine::RecordType::Roll;
    r.count = count;
    r.sides = sides;
    r.tag = std::move(tag);
    r.dice = std::move(dice);
    return r;
}

// A player's line; `who` is the player character whose line it is, and may be empty; `turn` is the
// turn's number, which a player line carries from format 3 (BRIEF-S6-04).
inline engine::LogRecord player(std::string said, std::string who = "", int turn = 1) {
    engine::LogRecord r;
    r.type = engine::RecordType::Player;
    r.text = std::move(said);
    r.player = std::move(who);
    r.turn = turn;
    return r;
}

// What the Storyteller told one player privately; `who` is that player's character.
inline engine::LogRecord whisper(std::string told, std::string who) {
    engine::LogRecord r;
    r.type = engine::RecordType::Whisper;
    r.text = std::move(told);
    r.player = std::move(who);
    return r;
}

inline engine::LogRecord narration(std::string said) {
    engine::LogRecord r;
    r.type = engine::RecordType::Narration;
    r.text = std::move(said);
    return r;
}

inline engine::LogRecord summary(int folded, std::string story) {
    engine::LogRecord r;
    r.type = engine::RecordType::Summary;
    r.folded = folded;
    r.text = std::move(story);
    return r;
}

inline engine::LogRecord usage(bool summary_call, std::int64_t input, std::int64_t output) {
    engine::LogRecord r;
    r.type = engine::RecordType::Usage;
    r.summary_call = summary_call;
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// ---- Stage six's records (BRIEF-S6-09) ----

inline engine::LogRecord narrator_usage(std::int64_t input, std::int64_t output) {
    engine::LogRecord r = usage(false, input, output);
    r.narrator_call = true;
    return r;
}

inline engine::LogRecord brief(std::string for_narrator, std::string thinker) {
    engine::LogRecord r;
    r.type = engine::RecordType::Brief;
    r.text = std::move(for_narrator);
    r.thinker = std::move(thinker);
    return r;
}

inline engine::LogRecord flag(int turn, std::string kind, std::vector<std::string> words) {
    engine::LogRecord r;
    r.type = engine::RecordType::Flag;
    r.turn = turn;
    r.flag_kind = std::move(kind);
    r.words = std::move(words);
    return r;
}

inline engine::LogRecord opening(int turn) {
    engine::LogRecord r;
    r.type = engine::RecordType::Opening;
    r.turn = turn;
    return r;
}

inline engine::LogRecord closing(int turn) {
    engine::LogRecord r;
    r.type = engine::RecordType::Closing;
    r.turn = turn;
    return r;
}

inline engine::LogRecord correction(int turn, std::string by, std::string note, bool rewrite) {
    engine::LogRecord r;
    r.type = engine::RecordType::Correction;
    r.turn = turn;
    r.by = std::move(by);
    r.note = std::move(note);
    r.rewrite = rewrite;
    return r;
}

inline engine::LogRecord replaced(int turn, std::size_t from) {
    engine::LogRecord r;
    r.type = engine::RecordType::Replaced;
    r.turn = turn;
    r.from = from;
    return r;
}

// ---- Stage seven's records (BRIEF-S7-04) ----

// An action that ran; `args` and `result` are JSON.
inline engine::LogRecord action(std::string name, std::string args, std::string result) {
    engine::LogRecord r;
    r.type = engine::RecordType::Action;
    r.name = std::move(name);
    r.args_json = std::move(args);
    r.result_json = std::move(result);
    return r;
}

// An action whose script failed.
inline engine::LogRecord failed_action(std::string name, std::string args, std::string error) {
    engine::LogRecord r = action(std::move(name), std::move(args), "");
    r.error = std::move(error);
    return r;
}

// `r`, a usage record, with its tokens by kind.
inline engine::LogRecord by_kind(engine::LogRecord r, std::string model, std::int64_t cached,
                                 std::int64_t written) {
    r.by_kind = true;
    r.model = std::move(model);
    r.cached_tokens = cached;
    r.written_tokens = written;
    return r;
}

inline engine::LogRecord put_back(int turn, std::size_t from, std::string reason) {
    engine::LogRecord r;
    r.type = engine::RecordType::PutBack;
    r.turn = turn;
    r.from = from;
    r.reason = std::move(reason);
    return r;
}

inline engine::LogRecord carried(int format, std::string content_hash) {
    engine::LogRecord r;
    r.type = engine::RecordType::Carried;
    r.from_format = format;
    r.from_hash = std::move(content_hash);
    return r;
}

// ---- Saves ----

inline engine::SaveHeader sample_header() {
    engine::SaveHeader h;
    h.experience = "V5 Sample";
    h.content_hash = "0123456789abcdef";
    h.start_scene = "scene.elysium_gate";
    return h;
}

// Turns the save in `dir`, whose log must hold only lines of format 3, into a save of that format:
// its header says so, and it has neither starting values nor a lock file.
inline void make_format_three(const fs::path& dir) {
    std::string header = read_bytes(dir / "header.json");
    const std::string now = "{\"format\":4,";
    if (header.compare(0, now.size(), now) != 0) engine_test::fail("a header of format 4", __FILE__, __LINE__);
    write_bytes(dir / "header.json", "{\"format\":3," + header.substr(now.size()));
    fs::remove(dir / "snapshot_start.json");
    fs::remove(dir / "lock");
}

// The names in a directory, in order.
inline std::vector<std::string> files_in(const fs::path& dir) {
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(dir)) {
        names.push_back(entry.path().filename().generic_string());
    }
    std::sort(names.begin(), names.end());
    return names;
}

inline engine::Entity entity(std::string id, std::string kind,
                             std::map<std::string, engine::Value> values) {
    return engine::Entity{std::move(id), std::move(kind), std::move(values)};
}

inline engine::Snapshot snapshot_of(std::size_t log_position, engine::Pcg32::State rng,
                                    std::vector<engine::Entity> entities) {
    engine::Snapshot s;
    s.log_position = log_position;
    s.rng = rng;
    for (auto& e : entities) {
        std::string id = e.id;
        s.entities.emplace(std::move(id), std::move(e));
    }
    return s;
}

}  // namespace save_test

#define SAVE_ERROR(expr) ::save_test::save_error([&] { expr; }, "SaveError from " #expr, __FILE__, __LINE__)
#define SAVE_PROBLEM(expr) \
    ::save_test::save_problem([&] { expr; }, "SaveError from " #expr, __FILE__, __LINE__)
#define CHECK_CONTAINS(text, part) \
    ::save_test::check_contains((text), (part), #text " contains " #part, __FILE__, __LINE__)
#define CHECK_STARTS(text, prefix) \
    ::save_test::check_starts((text), (prefix), #text " starts with " #prefix, __FILE__, __LINE__)
#define CHECK_ENDS(text, suffix) \
    ::save_test::check_ends((text), (suffix), #text " ends with " #suffix, __FILE__, __LINE__)
