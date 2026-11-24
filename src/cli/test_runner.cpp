// `engine test`: runs every test case of an experience with fixed dice and the scripted backend.
//
// A test stops at the first turn that leaves the session somewhere the test does not describe:
// replies left over or missing, or a turn that threw. Its later turns and [expect] are then not
// checked. A `results` difference does not stop it, since the session is still where it should be.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>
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

}  // namespace

void run_test_case(const Game& game, const TestCase& test, const std::string& path, ScriptedBackend& backend,
                   std::vector<Problem>& failures, std::string& digest, Clock::duration& slowest) {
    SessionOptions opts;
    opts.start_scene = test.start;
    std::optional<Session> session;
    try {
        Dice dice = test.seed ? Dice::seeded(*test.seed) : Dice::from_list(test.dice);
        session.emplace(game, backend, std::move(dice), opts);
    } catch (const std::exception& e) {
        // read_test_case has checked the start scene, and check_experience the scripts.
        failures.push_back(Problem{SourcePos{path, 1, 1}, e.what()});
        return;
    }

    std::size_t pushed = 0;  // replies pushed so far, over every turn
    for (std::size_t k = 1; k <= test.turns.size(); ++k) {
        const TestTurn& turn = test.turns[k - 1];
        for (const Response& reply : turn.replies) backend.push(reply);
        pushed += turn.replies.size();

        TurnResult result;
        const Clock::time_point start = Clock::now();
        try {
            result = session->play_turn(turn.player);
        } catch (const std::exception& e) {  // a DiceError: the dice list ran out, or a value does not fit
            const Clock::duration took = Clock::now() - start;
            if (took > slowest) slowest = took;
            failures.push_back(Problem{turn.pos, turn_prefix(k) + e.what()});
            return;
        }
        const Clock::duration took = Clock::now() - start;
        if (took > slowest) slowest = took;

        // The session turns the scripted backend's "replies exhausted" into a notice and ends the
        // turn, so running out shows as a request with no reply left to answer it.
        bool stop = false;
        if (backend.requests().size() > pushed) {
            failures.push_back(Problem{
                turn.model_pos, turn_prefix(k) + "the engine asked the model for more replies than the test gives"});
            stop = true;
        } else if (backend.remaining() > 0) {
            // The brief's wording for every count, one included: the output is a contract.
            failures.push_back(Problem{turn.model_pos, turn_prefix(k) + std::to_string(backend.remaining()) +
                                                           " canned replies were not used"});
            stop = true;
        }
        for (std::size_t i = 0; i < turn.results.size(); ++i) {
            const std::string* actual = i < result.call_results.size() ? &result.call_results[i] : nullptr;
            check_result(*turn.results[i], actual, turn_prefix(k) + "result " + std::to_string(i + 1) + ": ", failures);
        }
        if (stop) return;
    }

    const Store& store = session->store();
    for (const ExpectedValue& e : test.expect) {
        const Value* actual = store.get(e.entity, e.value);
        if (actual == nullptr) {
            // read_test_case found it in the game; the store holds every declared value of every entity.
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
            ScriptedBackend backend;
            run_test_case(checked.game, test, doc.path, backend, failures, digest, slowest);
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
    if (stats) {
        out.line("peak memory: " + std::to_string(platform::peak_memory_mb()) + " MB");
        out.line("slowest turn: " + milliseconds(slowest) + " ms");
    }
    return failed == 0 && passed > 0 ? 0 : 1;
}

}  // namespace engine::cli
