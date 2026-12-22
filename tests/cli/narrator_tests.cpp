// A test case's `narrator` (BRIEF-S6-10, test 4), on fixtures/narrator, from tests/cli: as a text and
// as a table, each read as a canned reply of `model` is but with no call, and played from the
// narrator's own queue, so the test cases pass; each problem of choice 13 printed with its file, line
// and column; and a turn missing its narrator reply, and one whose narrator reply is left over,
// failing with the narrator's words.
#include <chrono>
#include <cstddef>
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

const char* const kFixture = "fixtures/narrator";

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

const Document* find_document(const Experience& exp, std::string_view path) {
    for (const Document& doc : exp.documents) {
        if (doc.path == path) return &doc;
    }
    return nullptr;
}

std::string text_of(const Response& r) {
    std::string out;
    for (const Block& block : r.content) {
        if (const auto* t = std::get_if<TextBlock>(&block)) out += t->text;
    }
    return out;
}

bool has_call(const Response& r) {
    for (const Block& block : r.content) {
        if (std::holds_alternative<ToolCall>(block)) return true;
    }
    return false;
}

// `mythosline test --only <directory>` on the fixture: its exit code and what it printed.
int run_only(const char* directory, std::string& printed) {
    StringOutput out;
    const int code = run_tests(kFixture, directory, false, out);
    printed = out.text;
    return code;
}

// The two test cases that pass: one with `narrator` as a text, one with it as a table.
void passes() {
    std::string printed;
    CHECK_EQ(run_only("scenes", printed), 0);
    CHECK_EQ(printed, std::string("PASS scenes/tests/as_table.toml (state 434d7708d19090eb)\n"
                                  "PASS scenes/tests/as_text.toml (state c303c1ca426e6db3)\n"
                                  "2 tests: 2 passed, 0 failed\n"));
}

// What each `narrator` becomes: a reply with its text and no call, its stop (finished if none is
// given) and its token figures; and, played, the narrator's queue gives one reply to each call.
void read_and_played() {
    const CheckedExperience c = check_experience(kFixture);
    CHECK(c.runnable);
    const Document* doc = find_document(c.exp, "scenes/tests/as_table.toml");
    CHECK(doc != nullptr);
    if (doc == nullptr) return;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, c, problems);
    CHECK(problems.empty());
    CHECK_EQ(test.turns.size(), std::size_t{4});
    if (test.turns.size() != 4) return;
    const StopReason stops[] = {StopReason::Finished, StopReason::MaxTokens, StopReason::Paused, StopReason::Refused};
    const char* const texts[] = {"The air in the hall grows tense.", "No one", "Footsteps, far off.", "Not this."};
    for (std::size_t i = 0; i < 4; ++i) {
        const TestTurn& turn = test.turns[i];
        CHECK(turn.narrator.has_value());
        if (!turn.narrator) continue;
        CHECK_EQ(text_of(*turn.narrator), std::string(texts[i]));
        CHECK(!has_call(*turn.narrator));
        CHECK(turn.narrator->stop == stops[i]);
    }
    CHECK_EQ(test.turns[0].narrator->input_tokens, 300);
    CHECK_EQ(test.turns[0].narrator->output_tokens, 40);
    CHECK_EQ(test.turns[1].narrator->input_tokens, 0);

    const Document* text_doc = find_document(c.exp, "scenes/tests/as_text.toml");
    CHECK(text_doc != nullptr);
    if (text_doc != nullptr) {
        const TestCase as_text = read_test_case(*text_doc, c, problems);
        CHECK(problems.empty());
        CHECK(as_text.turns.size() == 1 && as_text.turns[0].narrator.has_value());
        if (as_text.turns.size() == 1 && as_text.turns[0].narrator) {
            CHECK_EQ(text_of(*as_text.turns[0].narrator),
                     std::string("Time passes in the long hall. \"Wait,\" says the steward."));
            CHECK(as_text.turns[0].narrator->stop == StopReason::Finished);
        }
    }

    // Played: the thinker's replies from `model`, the narrator's from `narrator`, each queue used up.
    ScriptedRoles backends;
    std::vector<Problem> failures;
    std::string digest;
    std::chrono::steady_clock::duration slowest{};
    run_test_case(c.game, test, doc->path, backends, failures, digest, slowest);
    CHECK(failures.empty());
    CHECK_EQ(digest, std::string("434d7708d19090eb"));
    CHECK_EQ(backends.thinker.requests().size(), std::size_t{5});
    CHECK_EQ(backends.narrator.requests().size(), std::size_t{4});
    CHECK(backends.summary.requests().empty());
    CHECK_EQ(backends.thinker.remaining() + backends.narrator.remaining(), std::size_t{0});
    for (const Request& r : backends.narrator.requests()) {
        CHECK(r.tools.empty());
        CHECK_EQ(r.messages.size(), std::size_t{1});
    }
}

// Each problem of choice 13, at its key, with the file, line and column.
void problems() {
    std::string printed;
    CHECK_EQ(run_only("problems", printed), 1);
    CHECK_EQ(printed, std::string("FAIL problems/tests/narrator_keys.toml\n"
                                  "problems/tests/narrator_keys.toml:9:29: 'narrator' must not hold a call\n"
                                  "problems/tests/narrator_keys.toml:9:51: 'narrator' must not hold a call\n"
                                  "problems/tests/narrator_keys.toml:14:1: 'narrator' needs a call to engine.narrate "
                                  "in 'model'\n"
                                  "problems/tests/narrator_keys.toml:19:1: 'narrator' must be a text or a table\n"
                                  "1 test: 0 passed, 1 failed\n"));
}

// A turn missing its narrator reply, at its `model` key; and one whose narrator reply is left over,
// at its `narrator` key.
void failing() {
    std::string printed;
    CHECK_EQ(run_only("failing", printed), 1);
    CHECK_EQ(printed, std::string("FAIL failing/tests/a_missing.toml\n"
                                  "failing/tests/a_missing.toml:6:1: turn 1: the engine asked the narrator for more "
                                  "replies than the test gives\n"
                                  "FAIL failing/tests/b_left_over.toml\n"
                                  "failing/tests/b_left_over.toml:8:1: turn 1: 1 canned narrator replies were not used\n"
                                  "2 tests: 0 passed, 2 failed\n"));
}

}  // namespace

int main() {
    passes();
    read_and_played();
    problems();
    failing();
    return test_result();
}
