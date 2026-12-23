// acceptance_chronicle_turn_times: tells a turn that is slow from a machine that paused, for
// chronicle_scale_within_budget.cmake (design sections 3 and 12).
//
//   acceptance_chronicle_turn_times <experience> <work directory> <limit in ms> <most plays>
//
// `mythosline test --stats` times each turn once, on the clock on the wall. That is the engine's own
// time, its save's writes included, plus whatever else the machine was doing: a runner that stands
// still for a tenth of a second, or a disk busy with someone else's files, is counted against the turn
// it falls in. A test case is played the same way every time, to the byte (design section 12), so the
// engine's own share of a turn comes back in every play, and a pause does not.
//
// So this plays every test case of the experience, as `mythosline test` plays them, and times each turn
// (openings and closings are turns too). While any turn has yet to take less than the limit, it plays
// them all again, up to <most plays> times. A turn's time is its fastest play. Nothing is averaged and no
// turn is left out: one turn that is at the limit or over it in every play fails the program, and so does
// anything the engine itself waits for each time it plays that turn, the disk included.
//
// It prints a line for each test case, "<path> (state <digest>)", as `mythosline test` prints it after
// PASS, so that the caller can check that these are the plays `mythosline test` passed; then the slowest
// turn of each play; then the slowest turn by its fastest play.
//
// The work directory is replaced, and holds the save of the test case being played.
//
// Exit codes: 0 every turn took less than the limit in some play, 1 some turn did not (each is named), 2
// could not run.
//
// A test helper, not part of the engine: it reaches the command-line program's code (cli.hpp,
// test_case.hpp) through engine_cli, as acceptance_player_lines does.
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "engine/dice.hpp"
#include "engine/problem.hpp"
#include "engine/session.hpp"
#include "test_case.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

using Clock = std::chrono::steady_clock;

struct Case {
    std::string path;
    TestCase test;
};

struct TurnTime {
    std::string name;  // "scenes/tests/chronicle.toml, turn 12"
    Clock::duration took{};
};

std::string milliseconds(Clock::duration d) {
    const auto tenths = std::chrono::duration_cast<std::chrono::microseconds>(d).count() / 100;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " ms";
}

// The test cases of `checked`, in the order `mythosline test` plays them.
std::vector<Case> read_cases(const CheckedExperience& checked) {
    if (!checked.runnable) throw std::runtime_error("the experience has " + problem_count(checked.problems.size()));
    std::vector<Case> cases;
    for (const Document& doc : checked.exp.documents) {
        if (doc.role != FileRole::TestCase) continue;
        std::vector<Problem> problems;
        TestCase test = read_test_case(doc, checked, problems);
        if (!problems.empty()) throw std::runtime_error(format_problem(problems.front()));
        cases.push_back(Case{doc.path, std::move(test)});
    }
    if (cases.empty()) throw std::runtime_error("the experience has no test case");
    return cases;
}

SessionOptions session_options(const TestCase& test, const TestBudget& replace) {
    SessionOptions opts;
    opts.start_scene = test.start;
    opts.context_tokens = replace.context_tokens ? replace.context_tokens : test.budget.context_tokens;
    opts.session_tokens = replace.session_tokens ? replace.session_tokens : test.budget.session_tokens;
    return opts;
}

// Plays `c` as run_test_case (test_runner.cpp) does, with a save only when a turn continues from one,
// and adds each turn's time to `times`. Returns the final state's digest.
std::string play(const Game& game, const Case& c, const fs::path& work, std::vector<TurnTime>& times) {
    fs::remove_all(work);
    fs::path save;
    if (std::any_of(c.test.turns.begin(), c.test.turns.end(), [](const TestTurn& t) { return t.resume.has_value(); })) {
        save = work / "save";
        fs::create_directories(save);
    }

    ScriptedRoles backends;
    backends.keep_no_requests();
    std::optional<Session> session;
    session.emplace(game, backends.roles(), c.test.seed ? Dice::seeded(*c.test.seed) : Dice::from_list(c.test.dice),
                    session_options(c.test, TestBudget{}), save);

    const auto time_turn = [&](const TestTurn& turn, const std::string& name, bool opening) {
        queue_replies(turn, backends);
        const Clock::time_point start = Clock::now();
        if (opening) {
            session->open();
        } else if (turn.retry) {
            session->retry();
        } else if (turn.correct) {
            session->correct(turn.by, turn.correct->turn, turn.correct->note);
        } else if (turn.close) {
            session->close();
        } else {
            session->play_turn(turn.by, turn.player);
        }
        times.push_back(TurnTime{c.path + ", " + name, Clock::now() - start});
    };

    if (c.test.opening) time_turn(*c.test.opening, "the opening", true);
    for (std::size_t k = 0; k < c.test.turns.size(); ++k) {
        const TestTurn& turn = c.test.turns[k];
        if (turn.resume) {
            session.reset();
            session.emplace(Session::resume(game, backends.roles(), save, session_options(c.test, *turn.resume)));
        }
        time_turn(turn, "turn " + std::to_string(k + 1), turn.open);
    }
    return session->store().digest();
}

const TurnTime& slowest(const std::vector<TurnTime>& times) {
    return *std::max_element(times.begin(), times.end(),
                             [](const TurnTime& a, const TurnTime& b) { return a.took < b.took; });
}

int run(const fs::path& experience, const fs::path& work, int limit_ms, int most_plays) {
    const Clock::duration limit = std::chrono::milliseconds(limit_ms);
    const auto over = [&](const TurnTime& t) { return t.took >= limit; };
    const CheckedExperience checked = check_experience(experience);
    const std::vector<Case> cases = read_cases(checked);

    std::vector<std::string> digests;  // the first play's
    std::vector<TurnTime> fastest;     // each turn's, over the plays so far
    int plays = 0;
    do {
        ++plays;
        std::vector<TurnTime> times;
        for (std::size_t i = 0; i < cases.size(); ++i) {
            const std::string digest = play(checked.game, cases[i], work, times);
            if (plays == 1) {
                digests.push_back(digest);
                std::cout << cases[i].path << " (state " << digest << ")\n";
            } else if (digest != digests[i]) {
                throw std::runtime_error(cases[i].path + " ended in another state in play " + std::to_string(plays));
            }
        }
        if (times.empty()) throw std::runtime_error("the test cases have no turn");
        const TurnTime& worst = slowest(times);
        std::cout << "play " << plays << ": " << std::count_if(times.begin(), times.end(), over) << " of "
                  << times.size() << " turns at " << limit_ms << " ms or more; the slowest took "
                  << milliseconds(worst.took) << " (" << worst.name << ")\n";
        if (plays == 1) {
            fastest = std::move(times);
        } else {
            for (std::size_t i = 0; i < fastest.size(); ++i) fastest[i].took = std::min(fastest[i].took, times[i].took);
        }
    } while (plays < most_plays && std::any_of(fastest.begin(), fastest.end(), over));
    fs::remove_all(work);

    const TurnTime& worst = slowest(fastest);
    std::cout << "slowest turn, by its fastest of " << plays << (plays == 1 ? " play: " : " plays: ")
              << milliseconds(worst.took) << " (" << worst.name << ")\n";
    int failed = 0;
    for (const TurnTime& t : fastest) {
        if (!over(t)) continue;
        std::cout << "FAIL " << t.name << " took " << limit_ms << " ms or more in every play, "
                  << milliseconds(t.took) << " at its fastest\n";
        ++failed;
    }
    return failed == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 5) throw std::runtime_error("needs <experience> <work directory> <limit in ms> <most plays>");
        return run(fs::path(argv[1]), fs::path(argv[2]), std::stoi(argv[3]), std::stoi(argv[4]));
    } catch (const std::exception& e) {
        std::cout << "acceptance_chronicle_turn_times: " << e.what() << "\n";
        return 2;
    }
}
