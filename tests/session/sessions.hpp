// Helpers shared by the sessions tests (BRIEF-S6-13): the fixture tests/game/fixtures/sessions
// (BRIEF-S6-08), read where it is, whose sessions open with action.wake (one rouse die for each
// player character, Wren first) and close with action.dawn (the night moves on by 1), and whose
// record kind is session_record; the two instruction lines; a listener that writes down the openings
// and closings it is told of; and the parts of a request these tests look at.
#pragma once
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "made.hpp"
#include "engine/dice.hpp"

namespace sessions_test {

using namespace made_test;

// The seed of every seeded session here. Its first four dice are 4, 9, 4 and 1: the first opening's
// action.wake raises Wren's Hunger from 2 to 3 and leaves Ash's at 1; the second's raises both, when
// nothing else has rolled in between.
constexpr std::uint64_t kSessionSeed = 7;

const std::string kOpeningLine =
    "(The session opens, and no player has spoken. Open it: give the date and the time, what is due, and a short "
    "recap of the last session from its record. Then hand over the brief.)";
const std::string kClosingLine =
    "(The session closes, and no player has spoken. Close it: give out what the session earned, move offstage "
    "threads on, mark to fade each entity made in this session that is not worth carrying forward, and make this "
    "session's record with engine.create, of kind session_record, from the story so far. Then hand over the brief.)";
const std::string kSessionSentence =
    "A session opens and closes with a turn of its own: the engine tells you which, and what to do in it.";

// The fixture tests/game/fixtures/sessions, from this test's folder (tests/session).
inline Game sessions_game() {
    const Experience exp = load_experience(fs::path("..") / "game" / "fixtures" / "sessions");
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << "fixture sessions: " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

// The opening and closing lines of the save's log.
inline std::string opening_line(int turn) {
    return R"({"t":"opening","turn":)" + std::to_string(turn) + "}";
}
inline std::string closing_line(int turn) {
    return R"({"t":"closing","turn":)" + std::to_string(turn) + "}";
}

// The arguments of the Storyteller's engine.create of a session's record.
inline std::string record_args(const std::string& name, const std::string& title) {
    return create_args("session_record", name, R"({"title":")" + title + R"("})");
}

// Writes down, one line each, what Recorder writes down and the openings and closings a listener is
// told of: "opening <n>", "closing <n>", or "closing none" for a close with no [session].
struct SessionRecorder : Recorder {
    TurnListener listener() {
        TurnListener l = Recorder::listener();
        l.on_opening = [this](int turn) { lines.push_back("opening " + std::to_string(turn)); };
        l.on_closing = [this](std::optional<int> turn) {
            lines.push_back("closing " + (turn ? std::to_string(*turn) : std::string("none")));
        };
        return l;
    }
};

// The text the newest message of `r` sends after the fresh part: the line a turn plays (for an
// opening or a closing, its instruction line, and what its action came to).
inline std::string line_of(const Request& r) {
    const std::size_t at = fresh_at(r);
    if (at == r.messages.size() || r.messages[at].blocks.size() < 2) return "";
    const auto* t = std::get_if<TextBlock>(&r.messages[at].blocks[1]);
    return t != nullptr ? t->text : "";
}

// The text of a fresh part's section `heading` (such as "## The story so far"), up to the next
// section or the end; "" if there is none.
inline std::string section_of(const std::string& fresh, const std::string& heading) {
    const std::string from = heading + "\n";
    std::size_t a = fresh.compare(0, from.size(), from) == 0 ? 0 : fresh.find("\n" + from);
    if (a == std::string::npos) return "";
    if (a != 0) ++a;
    a += from.size();
    const std::size_t b = fresh.find("\n## ", a);
    return fresh.substr(a, b == std::string::npos ? std::string::npos : b + 1 - a);
}

}  // namespace sessions_test
