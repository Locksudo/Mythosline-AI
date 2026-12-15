// Helpers shared by stage six's session tests (BRIEF-S6-04): the fixture tests/session/fixtures/made
// (a byte-for-byte copy of tests/game/fixtures/made: the coterie with a chronicle that holds the
// current scene, people the Storyteller can make, promises a script makes, and a second scene), a
// listener that writes down what it is told, and the lines of a save's log.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace made_test {

using namespace session_test;
using Lines = std::vector<std::string>;

constexpr std::uint64_t kSeed = 2026;
const std::string kWren = "character.wren";
const std::string kAsh = "character.ash";

// The fixture's game, which must build with no problems.
inline Game made_game() {
    return load_game("made");
}

// The example experience examples/<name>, from this test's folder (tests/session).
inline Game example_game(const std::string& name) {
    const Experience exp = load_experience(fs::path("..") / ".." / "examples" / name);
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "example " << name << ": " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

// The arguments of an engine.create call: `values` is a JSON object's text.
inline std::string create_args(const std::string& kind, const std::string& name, const std::string& values) {
    return R"({"kind":")" + kind + R"(","name":")" + name + R"(","values":)" + values + "}";
}

// The values the tests give person.ilse, and the line the save writes for her (BRIEF-S6-02's example).
const std::string kIlseValues = R"({"epithet":"the ferryman's widow","pronoun":"she","voice":"slow and dry"})";
const std::string kIlseLine =
    R"({"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,)"
    R"("epithet":"the ferryman's widow","notes":"","pronoun":"she","voice":"slow and dry"}})";

// The arguments of an engine.look call (BRIEF-S6-06): by an entity's ID, or by words.
inline std::string look_id(const std::string& id) {
    return R"({"id":")" + id + R"("})";
}
inline std::string look_words(const std::vector<std::string>& words) {
    std::string out = R"({"words":[)";
    for (std::size_t i = 0; i < words.size(); ++i) out += (i > 0 ? ",\"" : "\"") + words[i] + "\"";
    return out + "]}";
}

// The arguments of an action.swear call: `by` swears `words` to `to`, as promise.<name>.
inline std::string swear_promise(const std::string& by, const std::string& to, const std::string& name,
                              const std::string& words) {
    return R"({"by":")" + by + R"(","to":")" + to + R"(","name":")" + name + R"(","words":")" + words + R"("})";
}

// The arguments of an engine.set_value call.
inline std::string set_args(const std::string& entity, const std::string& value, const std::string& to) {
    return R"({"entity":")" + entity + R"(","value":")" + value + R"(","to":")" + to + R"("})";
}

inline std::string rejection(const std::string& error) {
    return R"({"ok":false,"error":")" + error + R"("})";
}

// "name=<to_display>" for every value, in name order, separated by spaces.
inline std::string values_text(const std::map<std::string, Value>& values) {
    std::string out;
    for (const auto& [name, value] : values) {
        if (!out.empty()) out += ' ';
        out += name + "=" + to_display(value);
    }
    return out;
}

inline const char* op_name(OpType type) {
    switch (type) {
        case OpType::Set: return "set";
        case OpType::Adjust: return "adjust";
        case OpType::Add: return "add";
        case OpType::Remove: return "remove";
        case OpType::Create: return "create";
    }
    return "?";
}

// Writes down, one line each, the calls a listener receives that these tests look at: an applied
// action, an entity made, an operation applied, and a notice.
struct Recorder {
    Lines lines;
    std::vector<Op> created;  // each operation on_create was given

    TurnListener listener() {
        TurnListener l;
        l.on_action = [this](const AppliedAction& a) { lines.push_back("action " + a.name); };
        l.on_create = [this](const Op& op) {
            lines.push_back("create " + op.entity + " (" + op.kind + ") " + values_text(op.values));
            created.push_back(op);
        };
        l.on_operation = [this](const Op& op, const Value& now) {
            lines.push_back(std::string("op ") + op_name(op.type) + " " + op.entity + "." + op.value + " = " +
                            to_display(now));
        };
        l.on_notice = [this](const Notice& n) { lines.push_back("notice " + n.text); };
        return l;
    }
};

inline void check_lines(const Lines& got, const Lines& expected, const char* expr, const char* file, int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

inline Lines log_lines(const fs::path& dir) {
    return lines_of(read_bytes(dir / "log.jsonl"));
}

// The log's lines from `from` (0-based) on.
inline Lines log_lines_from(const fs::path& dir, std::size_t from) {
    const Lines all = log_lines(dir);
    return from < all.size() ? Lines(all.begin() + static_cast<std::ptrdiff_t>(from), all.end()) : Lines{};
}

inline std::string joined_lines(const Lines& lines) {
    std::string out;
    for (const std::string& line : lines) out += line + "\n";
    return out;
}

inline bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

inline bool starts_with(std::string_view text, std::string_view prefix) {
    return text.compare(0, prefix.size(), prefix) == 0;
}

// The usage line of a call of the scripted model, which reports no tokens.
const std::string kUsage = R"({"t":"usage","call":"turn","input":0,"output":0})";

inline std::string player_line(int turn, const std::string& player, const std::string& text) {
    return R"({"t":"player","turn":)" + std::to_string(turn) + R"(,"player":")" + player + R"(","text":")" + text +
           R"("})";
}

inline std::string narration_line(const std::string& text) {
    return R"({"t":"narration","text":")" + text + R"("})";
}

// The usage line of a narrator's call of the scripted model, which reports no tokens (BRIEF-S6-10).
const std::string kNarratorUsage = R"({"t":"usage","call":"narrator","input":0,"output":0})";

// The brief line of a turn whose thinker was called (BRIEF-S6-10, choice 11): the brief, empty when
// none was handed over, and the thinker's text, both as JSON strings without their quotes.
inline std::string brief_line(const std::string& brief, const std::string& thinker) {
    return R"({"t":"brief","text":")" + brief + R"(","thinker":")" + thinker + R"("})";
}

// What briefs_marked() puts in place of a brief line.
const std::string kBriefMark = "(brief)";

// `lines` with each brief line as kBriefMark: its text is the whole brief the engine wrote, which
// session_thinker_narrator checks word for word, so a test of something else checks only its place.
inline Lines briefs_marked(Lines lines) {
    for (std::string& line : lines) {
        if (line.rfind(R"({"t":"brief",)", 0) == 0) line = kBriefMark;
    }
    return lines;
}

}  // namespace made_test

#define CHECK_LINES(got, expected) \
    ::made_test::check_lines((got), (expected), #got " == " #expected, __FILE__, __LINE__)
