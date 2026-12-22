// Private to the command-line program: a test case (BRIEF-S1-09's format, with BRIEF-S2-06's
// budget keys, BRIEF-S4-05's `by`, BRIEF-S6-10's `narrator`, BRIEF-S6-13's `[opening]`, `close`
// and `open`, BRIEF-S6-14's `correct`, and BRIEF-S7-09's `fail` and `retry`) read from the loader's
// Node tree, the check of one tool result against what a test case expects, and the run of one test case.
// nlohmann/json stays in test_case.cpp.
#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "cli.hpp"
#include "engine/doc.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "engine/value.hpp"

namespace engine::cli {

// One [expect] entry: value `value` of entity `entity` must equal `expected` after the last turn.
struct ExpectedValue {
    std::string key;     // as written: "character.marcus.hunger"
    std::string entity;  // "character.marcus"
    std::string value;   // "hunger"
    Value expected;      // converted by the value's declaration
    SourcePos pos;       // the key
};

// The two budget numbers a session is played with (SessionOptions). Each is empty when its key is
// left out, so the experience's own number, or else the engine's default, holds.
struct TestBudget {
    std::optional<std::int64_t> context_tokens;  // at least 1000
    std::optional<std::int64_t> session_tokens;  // at least 1
};

// A turn's `correct` (BRIEF-S6-14, choice 11): the turn corrected, and the note.
struct TestCorrection {
    int turn = 0;
    std::string note;
};

struct TestTurn {
    std::string player;
    SourcePos pos;                     // the turn's table: where failures of the whole turn are reported
    SourcePos model_pos;               // its `model` key: where too many or too few replies are reported
    std::vector<Response> replies;     // one per element of `model`, in order; none only if budget_spent
    std::vector<const Node*> results;  // the elements of `results`, in the Document's tree

    std::optional<Response> summary;   // the reply to the summary call made at the start of the turn
    SourcePos summary_pos;             // its key
    std::optional<int> folded;         // the turns folded into the summary at the start of the turn
    SourcePos folded_pos;
    std::optional<std::vector<std::string>> notices;  // the turn's notices, exactly and in order
    SourcePos notices_pos;
    bool budget_spent = false;         // the session's ceiling stops a call in this turn
    SourcePos budget_spent_pos;        // its key; the turn's table if it is left out
    // Before the turn, the session is ended and continued from its save, with the test case's
    // budget, any number given here replacing the test case's own. A failure to continue it is
    // reported at the turn.
    std::optional<TestBudget> resume;
    // The player whose line `player` is (design section 16): the turn's `by`, or, when the
    // experience has one player character and the turn names none, that one.
    std::string by;
    SourcePos by_pos;  // its key; the turn's table if it is left out
    // The narrator's canned reply (BRIEF-S6-10, choice 13): given only on a turn one of whose `model`
    // replies calls engine.narrate.
    std::optional<Response> narrator{};
    SourcePos narrator_pos{};  // its key; the turn's `model` key if it is left out
    // Sessions (BRIEF-S6-13, choice 10): `close = true`, a closing turn, played by Session::close;
    // `open = true`, the opening of the next session in the turn after a closing turn, played by
    // Session::open once any `resume` is done. Neither has a player's line.
    bool close = false;
    bool open = false;
    // A correction (BRIEF-S6-14, choice 11), played by Session::correct as the player of `by`, once
    // any `resume` is done. Its `model`, `narrator`, `notices` and `results` are the replay's when it
    // rewrites the latest turn; a correction recorded only is given none.
    std::optional<TestCorrection> correct{};
    // Canned failures (BRIEF-S7-09, choice 8), each the reason its call fails with: `{ fail = "…" }` as
    // the last of `model`, after `replies`, or as the whole of `narrator` or `summary`.
    std::optional<std::string> model_failure{};
    std::optional<std::string> narrator_failure{};
    std::optional<std::string> summary_failure{};
    // `retry = true` (BRIEF-S7-09, choice 9): the turn that waits, played again by Session::retry once
    // any `resume` is done. It has no player's line of its own.
    bool retry = false;

    // Whether a call that plays the turn fails, so that the turn is put back and plays none (choice 10).
    bool fails() const { return model_failure || narrator_failure; }
};

struct TestCase {
    std::string start;                  // empty: the game's start scene
    std::optional<std::uint64_t> seed;  // seeded dice, or else the list `dice`
    std::vector<int> dice;
    TestBudget budget;                  // the top-level `context_tokens` and `session_tokens`
    std::optional<std::int64_t> context_at_most;  // the most any turn's context estimate may be
    std::vector<TestTurn> turns;
    std::vector<ExpectedValue> expect;
    // [opening] (BRIEF-S6-13, choice 10): for an experience with [session], the session's opening,
    // played by Session::open before the first turn, with the keys of a turn but `player`, `by`,
    // `correct`, `close`, `resume`, `open` and `retry`.
    std::optional<TestTurn> opening{};
};

// Reads the test case `doc` of a runnable experience. Appends a problem for everything wrong with
// the file; the test case may be run only if none were appended.
TestCase read_test_case(const Document& doc, const CheckedExperience& checked, std::vector<Problem>& problems);

// A scripted backend for each role (BRIEF-S6-10, choice 13), each with its own queue: the thinker's
// filled from each turn's `model`, the narrator's from its `narrator`, the summary's from its `summary`.
struct ScriptedRoles {
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;

    ModelRoles roles() { return ModelRoles{&thinker, &narrator, &summary}; }

    // Keeps no request any of them receives, for a run that never reads them: a long chronicle's come
    // to tens of megabytes (BRIEF-S7-08, choice 10).
    void keep_no_requests() {
        thinker.keep_requests(false);
        narrator.keep_requests(false);
        summary.keep_requests(false);
    }
};

// Queues `turn`'s canned replies and failures, each role's in its own backend, after those queued before.
void queue_replies(const TestTurn& turn, ScriptedRoles& backends);

// Runs a test case that read_test_case found no problem in, with `backends` (empty) as the model.
// Appends its failures; sets `digest` to the final state's digest if every turn ran; raises
// `slowest` to the longest play_turn call. The test case's file is `path`. A test case with a
// `resume` is played with a save, in a new directory under std::filesystem::temp_directory_path()
// that is removed, with everything in it, before this returns. Whether `backends` keep the requests
// they receive is the caller's to say: some tests read them afterwards.
void run_test_case(const Game& game, const TestCase& test, const std::string& path, ScriptedRoles& backends,
                   std::vector<Problem>& failures, std::string& digest, std::chrono::steady_clock::duration& slowest);

// Compares the tool result `actual` (JSON text the session wrote; null if the turn had no such
// result) with the expected table `expected`, as a subset. Appends a failure for each difference,
// at the position of the expected key, its message starting with `prefix`.
void check_result(const Node& expected, const std::string* actual, const std::string& prefix,
                  std::vector<Problem>& failures);

// `items` as a JSON array of strings, on one line: ["one","two"].
std::string json_array(const std::vector<std::string>& items);

}  // namespace engine::cli
