// `mythosline test`: runs every test case of an experience with fixed dice and a scripted backend for
// each role (BRIEF-S6-10): the thinker's, the narrator's and the summary's. From BRIEF-S6-13 a test
// case of an experience with [session] plays its [opening] first, and a turn may close the session
// or open the next one. From BRIEF-S6-14 a turn may correct an earlier one, which plays the replay
// when the correction rewrites the latest turn. From BRIEF-S7-09 a canned reply may be a failure, which
// puts its turn back, and a turn may play the one put back again.
//
// A test stops at the first turn that leaves the session somewhere the test does not describe: a
// summary call made or not made against the test, the session's ceiling spent or not against it,
// the thinker's or the narrator's replies left over or missing, a turn that threw, or a session that
// did not come back from its save as it went in. Its later turns and [expect] are then not checked. A difference in what the
// turn folded, its context estimate, its notices or its `results` does not stop it, since the
// session is still where it should be.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "engine/dice.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"
#include "platform.hpp"
#include "test_case.hpp"

namespace engine::cli {

namespace {

using Clock = std::chrono::steady_clock;

std::string turn_prefix(std::size_t k) {
    return "turn " + std::to_string(k) + ": ";
}

// "<n> tests: <p> passed, <f> failed", with "1 test" for one.
std::string summary(std::size_t passed, std::size_t failed) {
    const std::size_t n = passed + failed;
    return std::to_string(n) + (n == 1 ? " test: " : " tests: ") + std::to_string(passed) + " passed, " +
           std::to_string(failed) + " failed";
}

// Milliseconds with one decimal place, written without the C library so no locale can change the point.
std::string milliseconds(Clock::duration d) {
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(d).count();
    const auto tenths = (us + 50) / 100;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

// "<n> turns", with "1 turn" for one.
std::string turns(int n) {
    return std::to_string(n) + (n == 1 ? " turn" : " turns");
}

// A test case's start scene and budget, with `replace`'s numbers in place of the test case's own.
SessionOptions session_options(const TestCase& test, const TestBudget& replace) {
    SessionOptions opts;
    opts.start_scene = test.start;
    opts.context_tokens = replace.context_tokens ? replace.context_tokens : test.budget.context_tokens;
    opts.session_tokens = replace.session_tokens ? replace.session_tokens : test.budget.session_tokens;
    return opts;
}

// The directory a test case's save is kept in, removed with everything in it when the test ends,
// whether it passed or failed; an error in the removal is ignored. Empty until one is made.
class SaveDirectory {
public:
    SaveDirectory() = default;
    SaveDirectory(const SaveDirectory&) = delete;
    SaveDirectory& operator=(const SaveDirectory&) = delete;
    ~SaveDirectory() {
        if (path_.empty()) return;
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }

    // Makes a new, empty directory "engine-test-<16 hexadecimal digits>" under the system's
    // temporary directory. Naming it is outside the turn logic, so it may read the environment
    // and a random source. Returns "", or the reason it could not be made.
    std::string make() {
        try {
            std::error_code ec;
            const std::filesystem::path temp = std::filesystem::temp_directory_path(ec);
            if (ec) return ec.message();
            std::random_device device;
            const std::uint64_t bits = (static_cast<std::uint64_t>(device()) << 32) ^ device();
            const char* const digits = "0123456789abcdef";
            std::string name = "engine-test-";
            for (int shift = 60; shift >= 0; shift -= 4) name += digits[(bits >> shift) & 0xf];
            const std::filesystem::path dir = temp / name;
            if (!std::filesystem::create_directory(dir, ec)) return ec ? ec.message() : "it already exists";
            path_ = dir;  // only now is it this test's to remove
            return "";
        } catch (const std::exception& e) {  // no random source, above all
            return e.what();
        }
    }

    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

// Checks one played turn against `turn`, appending failures that start with `prefix`. `pushed` and
// `narrator_pushed` count the thinker's and the narrator's replies pushed so far. Returns false when
// the test must stop.
//
// Checks 1 to 3 each leave the session somewhere the test does not describe; only the first that
// fails is reported, since each scripted backend answers in order and a call made or missed shifts
// every reply after it in its queue. The session puts back a turn whose scripted backend's replies are
// exhausted (a summary call's makes the notice summary_failed), so running out shows as a call with no
// reply left to answer it. A canned failure is a reply like any other here.
bool check_turn(const TestTurn& turn, const TestCase& test, const TurnResult& result, const std::string& prefix,
                const ScriptedRoles& backends, std::size_t pushed, std::size_t narrator_pushed,
                std::vector<Problem>& failures) {
    bool stop = true;
    const bool summary = turn.summary || turn.summary_failure;
    if (summary && !result.summary_call) {
        failures.push_back(
            Problem{turn.summary_pos, prefix + "the test gives a summary reply, but the engine made no summary call"});
    } else if (!summary && result.summary_call) {
        failures.push_back(
            Problem{turn.pos, prefix + "the engine made a summary call, but the test gives no summary reply"});
    } else if (result.budget_spent && !turn.budget_spent) {
        failures.push_back(Problem{turn.budget_spent_pos, prefix + "the session's model budget was spent"});
    } else if (!result.budget_spent && turn.budget_spent) {
        failures.push_back(Problem{turn.budget_spent_pos, prefix + "expected the session's model budget to be spent"});
    } else if (backends.thinker.calls() > pushed) {
        failures.push_back(
            Problem{turn.model_pos, prefix + "the engine asked the model for more replies than the test gives"});
    } else if (backends.thinker.remaining() > 0) {
        // The brief's wording for every count, one included: the output is a contract.
        failures.push_back(Problem{turn.model_pos, prefix + std::to_string(backends.thinker.remaining()) +
                                                       " canned replies were not used"});
    } else if (backends.narrator.calls() > narrator_pushed) {
        failures.push_back(Problem{turn.narrator_pos,
                                   prefix + "the engine asked the narrator for more replies than the test gives"});
    } else if (backends.narrator.remaining() > 0) {
        failures.push_back(Problem{turn.narrator_pos, prefix + std::to_string(backends.narrator.remaining()) +
                                                          " canned narrator replies were not used"});
    } else {
        stop = false;
    }

    if (turn.folded && *turn.folded != result.folded_turns) {
        failures.push_back(Problem{turn.folded_pos, prefix + "expected " + turns(*turn.folded) +
                                                        " folded into the summary, got " +
                                                        std::to_string(result.folded_turns)});
    }
    if (test.context_at_most && result.context_estimate > *test.context_at_most) {
        failures.push_back(Problem{turn.pos, prefix + "the estimated context is " +
                                                 std::to_string(result.context_estimate) +
                                                 " tokens, more than the test's context_at_most of " +
                                                 std::to_string(*test.context_at_most)});
    }
    if (turn.notices) {
        // A test case lists the notices' texts only.
        std::vector<std::string> texts;
        for (const Notice& notice : result.notices) texts.push_back(notice.text);
        if (*turn.notices != texts) {
            failures.push_back(Problem{turn.notices_pos, prefix + "expected the notices " + json_array(*turn.notices) +
                                                             ", got " + json_array(texts)});
        }
    }
    for (std::size_t i = 0; i < turn.results.size(); ++i) {
        const std::string* actual = i < result.call_results.size() ? &result.call_results[i] : nullptr;
        check_result(*turn.results[i], actual, prefix + "result " + std::to_string(i + 1) + ": ", failures);
    }
    return !stop;
}

}  // namespace

void run_test_case(const Game& game, const TestCase& test, const std::string& path, ScriptedRoles& backends,
                   std::vector<Problem>& failures, std::string& digest, Clock::duration& slowest) {
    const SessionOptions opts = session_options(test, TestBudget{});
    bool resumes = false;
    for (const TestTurn& turn : test.turns) resumes = resumes || turn.resume.has_value();

    // Made before the session, so the session has closed its files when the directory is removed.
    SaveDirectory save;
    if (resumes) {
        const std::string reason = save.make();
        if (!reason.empty()) {
            failures.push_back(Problem{SourcePos{path, 1, 1}, "could not make a save directory for the test: " + reason});
            return;
        }
    }

    std::optional<Session> session;
    try {
        Dice dice = test.seed ? Dice::seeded(*test.seed) : Dice::from_list(test.dice);
        session.emplace(game, backends.roles(), std::move(dice), opts, save.path());  // no save if the path is empty
    } catch (const std::exception& e) {
        // read_test_case has checked the start scene, and check_experience the scripts.
        failures.push_back(Problem{SourcePos{path, 1, 1}, e.what()});
        return;
    }

    std::size_t pushed = 0;           // the thinker's replies and failures pushed so far, over every turn
    std::size_t narrator_pushed = 0;  // the narrator's

    // Plays `turn`, whose failures start with `prefix`: a player's line, or an opening or closing
    // (BRIEF-S6-13, choice 10), or the turn that waits (BRIEF-S7-09, choice 9). Each role's replies go to
    // its own backend (BRIEF-S6-10, choice 13).
    // Returns false when the test must stop: the session is somewhere the test does not describe.
    const auto play = [&](const TestTurn& turn, const std::string& prefix, bool opening) {
        queue_replies(turn, backends);
        pushed += turn.replies.size() + (turn.model_failure ? 1 : 0);
        if (turn.narrator || turn.narrator_failure) ++narrator_pushed;

        TurnResult result;
        const Clock::time_point start = Clock::now();
        try {
            if (opening) {
                result = session->open();
            } else if (turn.retry) {
                result = session->retry();  // throws, saying so, when no turn waits
            } else if (turn.correct) {
                result = session->correct(turn.by, turn.correct->turn, turn.correct->note).turn;
            } else if (turn.close) {
                result = session->close();
            } else {
                result = session->play_turn(turn.by, turn.player);
            }
        } catch (const std::exception& e) {  // a DiceError: the dice list ran out, or a value does not fit;
                                             // or a correction or a retry the session refused
            const Clock::duration took = Clock::now() - start;
            if (took > slowest) slowest = took;
            failures.push_back(Problem{turn.pos, prefix + e.what()});
            return false;
        }
        const Clock::duration took = Clock::now() - start;
        if (took > slowest) slowest = took;
        return check_turn(turn, test, result, prefix, backends, pushed, narrator_pushed, failures);
    };

    if (test.opening && !play(*test.opening, "opening: ", true)) return;
    for (std::size_t k = 1; k <= test.turns.size(); ++k) {
        const TestTurn& turn = test.turns[k - 1];

        // The session ended and continued from its save, which must give back what went in.
        if (turn.resume) {
            const std::string summary = session->summary();
            const std::int64_t total = session->tokens_total();
            session.reset();
            try {
                session.emplace(
                    Session::resume(game, backends.roles(), save.path(), session_options(test, *turn.resume)));
            } catch (const std::exception& e) {
                failures.push_back(Problem{turn.pos, turn_prefix(k) + e.what()});
                return;
            }
            if (session->summary() != summary) {
                failures.push_back(
                    Problem{turn.pos, turn_prefix(k) + "the summary read back from the save differs from the one written"});
                return;
            }
            if (session->tokens_total() != total) {
                failures.push_back(Problem{turn.pos, turn_prefix(k) + "the token total read back from the save is " +
                                                         std::to_string(session->tokens_total()) + ", not " +
                                                         std::to_string(total)});
                return;
            }
        }

        // A turn with open = true opens the next session, once any resume is done (choice 10).
        if (!play(turn, turn_prefix(k), turn.open)) return;
    }

    const Store& store = session->store();
    for (const ExpectedValue& e : test.expect) {
        // read_test_case found the entity in the game, or else accepted it as one that could be made
        // in play (BRIEF-S6-05).
        if (store.find(e.entity) == nullptr) {
            failures.push_back(Problem{e.pos, "expected " + e.key + " = " + to_display(e.expected) + ", but " +
                                                  e.entity + " was not made"});
            continue;
        }
        const Value* actual = store.get(e.entity, e.value);
        if (actual == nullptr) {
            // The store holds every declared value of every entity.
            failures.push_back(Problem{e.pos, "unknown value '" + e.key + "'"});
        } else if (!(*actual == e.expected)) {
            failures.push_back(
                Problem{e.pos, "expected " + e.key + " = " + to_display(e.expected) + ", got " + to_display(*actual)});
        }
    }
    digest = store.digest();
}

int run_tests(const std::filesystem::path& experience, const std::string& only, bool stats, Output& out) {
    const CheckedExperience checked = check_experience(experience);
    if (!checked.runnable) {
        for (const Problem& p : checked.problems) out.line(format_problem(p));
        out.line("tests not run: the experience has problems");
        return 1;
    }

    std::size_t passed = 0;
    std::size_t failed = 0;
    Clock::duration slowest = Clock::duration::zero();
    for (const Document& doc : checked.exp.documents) {  // sorted by path
        if (doc.role != FileRole::TestCase || !in_directory(doc.path, only)) continue;

        // The loader found no problem in the file (the experience is runnable); these are the test case's own.
        std::vector<Problem> problems;
        const TestCase test = read_test_case(doc, checked, problems);

        std::vector<Problem> failures;
        std::string digest;
        if (problems.empty()) {
            ScriptedRoles backends;
            backends.keep_no_requests();
            run_test_case(checked.game, test, doc.path, backends, failures, digest, slowest);
        } else {
            sort_problems(problems);
            failures = std::move(problems);
        }

        if (failures.empty()) {
            out.line("PASS " + doc.path + " (state " + digest + ")");
            ++passed;
        } else {
            out.line("FAIL " + doc.path);
            for (const Problem& f : failures) out.line(format_problem(f));
            ++failed;
        }
    }

    out.line(summary(passed, failed));
    if (stats) print_stats(slowest, out);
    return failed == 0 && passed > 0 ? 0 : 1;
}

void print_stats(Clock::duration slowest, Output& out) {
    out.line("peak memory: " + std::to_string(platform::peak_memory_mb()) + " MB");
    out.line("slowest turn: " + milliseconds(slowest) + " ms");
}

}  // namespace engine::cli
