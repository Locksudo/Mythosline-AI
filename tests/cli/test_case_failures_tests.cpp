// Failures in test cases (BRIEF-S7-09, test 4), from tests/cli. On fixtures/sessions's failures/tests, a
// canned reply that is a failure puts its turn back, a player's, an opening or a closing, and a turn with
// `retry = true` plays it again: retried.toml, seeded and continued from its save while a turn waits, ends
// in the state of sessions.toml, whose calls all answer; let_go.toml, with a list of dice, plays other
// turns instead. On fixtures/corrections's, a turn that rolled is played again with a list of dice. A
// summary call may fail too, and its turn goes on. Each problem of choices 8 to 10 is printed with its
// file, line and column, and a retry when no turn waits fails the test where it stands.
#include <chrono>
#include <cstddef>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/model.hpp"
#include "test_case.hpp"

using namespace engine;
using namespace engine::cli;

namespace {

const char* const kSessions = "fixtures/sessions";
const char* const kCorrections = "fixtures/corrections";
const char* const kBudget = "fixtures/budget";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// `mythosline test --only <directory>` on `experience`: its exit code and what it printed.
int run_only(const char* experience, const char* directory, std::string& printed) {
    StringOutput out;
    const int code = run_tests(experience, directory, false, out);
    printed = out.text;
    return code;
}

// The test case at `path`, read from the experience's documents with no problem.
std::optional<TestCase> read(const CheckedExperience& c, std::string_view path) {
    for (const Document& doc : c.exp.documents) {
        if (doc.path != path) continue;
        std::vector<Problem> problems;
        TestCase test = read_test_case(doc, c, problems);
        CHECK(problems.empty());
        for (const Problem& p : problems) std::cerr << format_problem(p) << '\n';
        return test;
    }
    CHECK(false);
    return std::nullopt;
}

struct Ran {
    std::vector<std::string> failures;
    std::string digest;
};

Ran run_case(const CheckedExperience& c, const TestCase& test, const std::string& path, ScriptedRoles& backends) {
    std::vector<Problem> failures;
    Ran out;
    std::chrono::steady_clock::duration slowest{};
    run_test_case(c.game, test, path, backends, failures, out.digest, slowest);
    for (const Problem& f : failures) out.failures.push_back(f.message);
    return out;
}

// What request `r` sends, as one text: its system text, then each message's blocks in order.
std::string sent(const Request& r) {
    std::string out = r.system;
    for (const Message& m : r.messages) {
        out += m.role == Role::User ? "\n<user>" : "\n<assistant>";
        for (const Block& block : m.blocks) {
            out += '\n';
            if (const auto* text = std::get_if<TextBlock>(&block)) out += text->text;
            if (const auto* call = std::get_if<ToolCall>(&block)) out += call->name + ' ' + call->args_json;
            if (const auto* result = std::get_if<ToolResult>(&block)) out += result->content;
        }
    }
    return out;
}

// Each test case passes. retried.toml's state is that of scenes/tests/sessions.toml, in cli_test_sessions.
void passes() {
    std::string printed;
    CHECK_EQ(run_only(kSessions, "failures", printed), 0);
    CHECK_EQ(printed, std::string("PASS failures/tests/let_go.toml (state 877d4cbe2e325712)\n"
                                  "PASS failures/tests/retried.toml (state c40a123efa5a08e6)\n"
                                  "PASS failures/tests/served.toml (state 877d4cbe2e325712)\n"
                                  "PASS failures/tests/unopened.toml (state 7496fd6dbea74bec)\n"
                                  "4 tests: 4 passed, 0 failed\n"));
    CHECK_EQ(run_only(kCorrections, "failures", printed), 0);
    CHECK_EQ(printed, std::string("PASS failures/tests/listed_dice.toml (state 8e8053d6ffaa4af3)\n"
                                  "1 test: 1 passed, 0 failed\n"));
}

// What retried.toml is read as, and that each turn played again sends the model what the first try sent.
void read_and_played() {
    const CheckedExperience c = check_experience(kSessions);
    CHECK(c.runnable);
    const std::string path = "failures/tests/retried.toml";
    const std::optional<TestCase> read_case = read(c, path);
    if (!read_case) return;
    const TestCase& test = *read_case;
    CHECK(test.opening.has_value());
    CHECK_EQ(test.turns.size(), std::size_t{9});
    if (!test.opening || test.turns.size() != 9) return;
    // [opening]: the whole of `model` is one failure.
    CHECK(test.opening->replies.empty() && test.opening->model_failure == "timed out" && test.opening->fails());
    CHECK(!test.opening->narrator_failure && !test.opening->summary_failure && !test.opening->retry);
    // Its retry, on the first [[turn]], which `resume` is allowed on: the save holds the turn put back.
    CHECK(test.turns[0].retry && test.turns[0].resume.has_value() && !test.turns[0].fails());
    CHECK(!test.turns[0].open && !test.turns[0].close && test.turns[0].by.empty() && test.turns[0].player.empty());
    // A failure after a reply, and one at the narrator's call.
    CHECK(test.turns[1].replies.size() == 1 && test.turns[1].model_failure == "the provider is overloaded");
    CHECK(test.turns[2].retry && test.turns[2].replies.size() == 2 && !test.turns[2].model_failure);
    CHECK(test.turns[2].narrator_failure == "the connection was lost" && !test.turns[2].narrator);
    CHECK(test.turns[2].fails() && !test.turns[3].fails());
    CHECK(test.turns[4].close && !test.turns[4].retry && test.turns[4].narrator_failure == "timed out");
    CHECK(test.turns[5].retry && !test.turns[5].close);
    CHECK(test.turns[6].open && test.turns[6].model_failure == "timed out" && test.turns[7].retry);

    ScriptedRoles backends;
    const Ran ran = run_case(c, test, path, backends);
    CHECK(ran.failures.empty());
    for (const std::string& f : ran.failures) std::cerr << f << '\n';
    CHECK_EQ(ran.digest, std::string("c40a123efa5a08e6"));
    CHECK_EQ(backends.thinker.remaining() + backends.narrator.remaining(), std::size_t{0});
    // The thinker's requests, by the turn that made them: the opening's failed call and its retry's; Wren's
    // turn's two, twice, then two more; the closing's two, twice; the second opening's, twice; and Ash's.
    const std::vector<Request>& asked = backends.thinker.requests();
    CHECK_EQ(asked.size(), std::size_t{15});
    CHECK_EQ(backends.narrator.requests().size(), std::size_t{7});
    if (asked.size() != 15) return;
    CHECK_EQ(sent(asked[1]), sent(asked[0]));
    CHECK_EQ(sent(asked[4]), sent(asked[2]));
    CHECK_EQ(sent(asked[6]), sent(asked[2]));
    // The second calls too: `sent` leaves out the canned calls' IDs, which name the test case's turn.
    CHECK_EQ(sent(asked[5]), sent(asked[3]));
    CHECK_EQ(sent(asked[7]), sent(asked[3]));
    CHECK_EQ(sent(asked[10]), sent(asked[8]));
    CHECK_EQ(sent(asked[13]), sent(asked[12]));
}

// A failed summary call puts nothing back: the turn goes on without folding, with its notice, and so a
// test case gives it a `summary` as it gives any other. fixtures/budget's resume.toml folds on turn 4.
void a_failed_summary() {
    const CheckedExperience c = check_experience(kBudget);
    CHECK(c.runnable);
    const std::string path = "scenes/tests/resume.toml";
    const std::optional<TestCase> read_case = read(c, path);
    if (!read_case || read_case->turns.size() < 4 || !read_case->turns[3].summary) {
        CHECK(false);
        return;
    }
    TestCase failed = *read_case;
    failed.turns.resize(4);
    failed.expect.clear();
    failed.context_at_most.reset();  // nothing is folded, so the turn is over it
    TestTurn& fourth = failed.turns[3];
    fourth.summary.reset();
    fourth.summary_failure = "timed out";
    fourth.folded = 0;
    CHECK(!fourth.fails());
    ScriptedRoles backends;
    const Ran ran = run_case(c, failed, path, backends);
    CHECK(ran.failures.empty());
    for (const std::string& f : ran.failures) std::cerr << f << '\n';
    CHECK_EQ(backends.summary.requests().size(), std::size_t{1});
    CHECK_EQ(backends.thinker.requests().size(), std::size_t{4});

    // A summary's failure that no call asks for is a reply left over, as any summary is.
    TestCase unasked = failed;
    unasked.turns[1].summary_failure = "timed out";
    ScriptedRoles others;
    CHECK(run_case(c, unasked, path, others).failures ==
          (std::vector<std::string>{"turn 2: the test gives a summary reply, but the engine made no summary call"}));

    // A turn put back after its fold: the retry folds again, so it is given the summary again.
    TestCase folded = *read_case;
    folded.turns.resize(4);
    folded.expect.clear();
    TestTurn first_try = folded.turns[3];
    first_try.replies.clear();
    first_try.narrator.reset();
    first_try.model_failure = "timed out";
    first_try.summary->input_tokens = 0;  // the test case's ceiling is near
    first_try.summary->output_tokens = 0;
    folded.turns.insert(folded.turns.end() - 1, first_try);
    folded.turns[4].retry = true;
    folded.turns[4].player.clear();
    folded.turns[4].by.clear();
    ScriptedRoles again;
    const Ran refolded = run_case(c, folded, path, again);
    CHECK(refolded.failures.empty());
    for (const std::string& f : refolded.failures) std::cerr << f << '\n';
    const std::vector<Request>& summaries = again.summary.requests();
    CHECK(summaries.size() == 2 && sent(summaries[0]) == sent(summaries[1]));
}

// Running out of canned replies is a failed call too, but the test case does not say so: the runner stops
// there with the words it used before (choice 11). And a failure the turn never reaches is left over.
void out_of_replies() {
    const CheckedExperience c = check_experience(kSessions);
    const std::string path = "failures/tests/retried.toml";
    const std::optional<TestCase> read_case = read(c, path);
    if (!read_case || read_case->turns.size() != 9) return;
    TestCase none = *read_case;
    none.turns[1].model_failure.reset();
    none.turns[1].notices.reset();
    ScriptedRoles backends;
    CHECK(run_case(c, none, path, backends).failures ==
          (std::vector<std::string>{"turn 2: the engine asked the model for more replies than the test gives"}));

    TestCase over = *read_case;
    over.turns[1].narrator_failure = "timed out";
    ScriptedRoles others;
    CHECK(run_case(c, over, path, others).failures ==
          (std::vector<std::string>{"turn 2: 1 canned narrator replies were not used"}));
}

// Each problem of choices 8 to 10, at its key or its turn, and a retry when nothing waits.
void problems() {
    std::string printed;
    CHECK_EQ(run_only(kSessions, "failure_problems", printed), 1);
    const std::string a = "failure_problems/tests/a_failures.toml";
    const std::string b = "failure_problems/tests/b_retries.toml";
    const std::string after = "failure_problems/tests/c_after_an_opening.toml";
    const std::string d = "failure_problems/tests/d_counts.toml";
    const std::string nothing = "failure_problems/tests/e_nothing_waits.toml";
    const std::string last = ": a canned failure must be the last reply of 'model'\n";
    const std::string empty = ": 'fail' must be a text that is not empty\n";
    // Choice 8: what a canned failure is.
    std::string expected = "FAIL " + a + "\n" + a + ":12:5" + last + a + ":21:5" + last + a + ":28:12" + empty + a +
                           ":33:12" + empty + a + ":38:32: a canned failure takes no 'input_tokens'\n" + a +
                           ":38:51: a canned failure takes no 'call'\n" + a +
                           ":44:34: a canned failure takes no 'text'\n" + a +
                           ":49:13: a canned failure takes no 'text'\n" + a + ":49:31" + empty;
    // Choice 9: what a retried turn takes.
    expected += "FAIL " + b + "\n" + b + ":5:1: an opening takes no 'retry'\n" + b + ":12:1: 'retry' must be true\n";
    const char* const refused[] = {"player", "by", "correct", "close", "open"};
    for (std::size_t i = 0; i < std::size(refused); ++i) {
        expected += b + ":" + std::to_string(18 + i) + ":1: a retried turn takes no '" + refused[i] + "'\n";
    }
    // Choice 10: the turn after an opening that fails; the turns a correction may name; and the turn after a
    // closing that fails, which is a player's, and after its retry, which opens a session.
    expected += "FAIL " + after + "\n" + after +
                ":7:1: the turn after an opening whose call fails must have retry = true\n";
    expected += "FAIL " + d + "\n" + d + ":17:13: 'turn' must be the number of a turn already played\n" + d +
                ":32:1: missing key 'by': every turn of an experience with more than one player character names its "
                "player\n" + d + ":32:1: missing key 'player'\n" + d +
                ":33:1: 'open' is only for the turn after a closing turn\n" + d +
                ":46:1: the turn after a closing turn must have open = true\n";
    expected += "FAIL " + nothing + "\n" + nothing + ":9:1: turn 1: no turn is waiting to be played again\n";
    expected += "5 tests: 0 passed, 5 failed\n";
    CHECK_EQ(printed, expected);
}

}  // namespace

int main() {
    passes();
    read_and_played();
    a_failed_summary();
    out_of_replies();
    problems();
    return test_result();
}
