// Corrections in test cases (BRIEF-S6-14, test 6), from tests/cli, on fixtures/corrections. Its two
// test cases with `correct` turns pass with the state each expects: served.toml (two corrections
// recorded only, a rewrite, and a rewrite that cannot finish) and corrected.toml (a correction
// recorded only, a rewrite, the session continued from its save, and the same turn rewritten again).
// Replies given for a correction recorded only fail the test as unused replies do, and none for one
// that rewrites as missing replies do. Each problem of choice 11 is printed with its file, line and
// column.
#include <chrono>
#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/model.hpp"
#include "test_case.hpp"

using namespace engine;
using namespace engine::cli;

namespace {

const char* const kFixture = "fixtures/corrections";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

int run_only(const char* directory, std::string& printed) {
    StringOutput out;
    const int code = run_tests(kFixture, directory, false, out);
    printed = out.text;
    return code;
}

void passes() {
    std::string printed;
    CHECK_EQ(run_only("scenes", printed), 0);
    CHECK_EQ(printed, std::string("PASS scenes/tests/corrected.toml (state 84b31c4a4045aada)\n"
                                  "PASS scenes/tests/served.toml (state 8e8053d6ffaa4af3)\n"
                                  "2 tests: 2 passed, 0 failed\n"));
}

// corrected.toml as read: its corrections, and what each turn holds.
TestCase read_corrected(const CheckedExperience& c, std::string& path) {
    std::vector<Problem> problems;
    for (const Document& doc : c.exp.documents) {
        if (doc.path != "scenes/tests/corrected.toml") continue;
        path = doc.path;
        TestCase test = read_test_case(doc, c, problems);
        CHECK(problems.empty());
        return test;
    }
    CHECK(false);
    return TestCase{};
}

std::vector<std::string> failures_of(const CheckedExperience& c, const TestCase& test, const std::string& path) {
    ScriptedRoles backends;
    std::vector<Problem> failures;
    std::string digest;
    std::chrono::steady_clock::duration slowest{};
    run_test_case(c.game, test, path, backends, failures, digest, slowest);
    std::vector<std::string> out;
    for (const Problem& p : failures) out.push_back(p.message);
    return out;
}

void read_and_played() {
    const CheckedExperience c = check_experience(kFixture);
    CHECK(c.runnable);
    std::string path;
    const TestCase test = read_corrected(c, path);
    CHECK_EQ(test.turns.size(), std::size_t{5});
    if (test.turns.size() != 5) return;
    CHECK(!test.turns[0].correct.has_value());
    CHECK(test.turns[1].correct.has_value() && test.turns[1].correct->turn == 1 &&
          test.turns[1].correct->note == "Wren was polite about it." && test.turns[1].by == "character.ash");
    CHECK(test.turns[1].replies.empty() && !test.turns[1].narrator.has_value());
    CHECK(test.turns[2].correct.has_value() && test.turns[2].replies.size() == 2 && test.turns[2].narrator);
    CHECK(test.turns[3].correct.has_value() && test.turns[3].resume.has_value());
    CHECK(test.turns[1].player.empty() && test.turns[2].player.empty());
    CHECK(failures_of(c, test, path).empty());

    // A correction recorded only, given a reply: the reply is left over.
    TestCase given = test;
    given.turns[1].replies = given.turns[2].replies;
    CHECK(failures_of(c, given, path) == (std::vector<std::string>{"turn 2: 2 canned replies were not used"}));

    // A correction that rewrites, given none: the replay asks for one the test does not give.
    TestCase none = test;
    none.turns[2].replies.clear();
    none.turns[2].narrator.reset();
    none.turns[2].results.clear();
    CHECK(failures_of(c, none, path) ==
          (std::vector<std::string>{"turn 3: the engine asked the model for more replies than the test gives"}));
}

// Each problem of choice 11, at its key, with the file, line and column.
void problems() {
    std::string printed;
    CHECK_EQ(run_only("problems", printed), 1);
    const std::string not_played = "'turn' must be the number of a turn already played\n";
    const std::string empty_note = "'note' must be a string that is not empty\n";
    const std::string at = "problems/tests/correct_keys.toml:";
    CHECK_EQ(printed, "FAIL problems/tests/correct_keys.toml\n" + at + "11:1: a correction takes no 'player'\n" + at +
                          "16:13: " + not_played + at + "20:13: " + not_played + at + "24:13: " + not_played + at +
                          "28:1: " + not_played + at + "32:23: " + empty_note + at + "36:23: " + empty_note + at +
                          "40:1: " + empty_note + at + "44:1: 'correct' must be a table\n" + at +
                          "48:41: unknown key 'why'\n" + at + "49:1: a correction takes no 'summary'\n" +
                          "1 test: 0 passed, 1 failed\n");
}

}  // namespace

int main() {
    passes();
    read_and_played();
    problems();
    return test_result();
}
