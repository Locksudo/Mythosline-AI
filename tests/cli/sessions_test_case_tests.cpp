// Sessions in test cases (BRIEF-S6-13, test 4), from tests/cli. On fixtures/sessions, a test case with
// [opening], a turn, `close = true`, then `open = true` with `resume = true` and another turn passes
// with the state it expects, and so does one that closes and is not continued; each is read as the
// session's opening, a closing and the next opening, played from the queues in file order. Each
// problem of choice 10 is printed with its file, line and column, there and on fixtures/sessionless,
// which has no [session], where a closing plays nothing and must be the last turn.
#include <chrono>
#include <cstddef>
#include <iostream>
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
const char* const kSessionless = "fixtures/sessionless";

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

// `mythosline test --only <directory>` on `experience`: its exit code and what it printed.
int run_only(const char* experience, const char* directory, std::string& printed) {
    StringOutput out;
    const int code = run_tests(experience, directory, false, out);
    printed = out.text;
    return code;
}

// The text of the second block of the newest message of `r`: the line the thinker is sent.
std::string line_of(const Request& r) {
    if (r.messages.empty() || r.messages.back().blocks.size() < 2) return "";
    const auto* t = std::get_if<TextBlock>(&r.messages.back().blocks[1]);
    return t != nullptr ? t->text : "";
}

bool starts_with(std::string_view text, std::string_view prefix) {
    return text.compare(0, prefix.size(), prefix) == 0;
}

// Both test cases pass, with the state each expects: the second session's opening after a resume.
void passes() {
    std::string printed;
    CHECK_EQ(run_only(kSessions, "scenes", printed), 0);
    CHECK_EQ(printed, std::string("PASS scenes/tests/served.toml (state c149f0246afd6692)\n"
                                  "PASS scenes/tests/sessions.toml (state c40a123efa5a08e6)\n"
                                  "2 tests: 2 passed, 0 failed\n"));
    // With no [session], a closing plays nothing, and the test case ends with it.
    CHECK_EQ(run_only(kSessionless, "scenes", printed), 0);
    CHECK_EQ(printed, std::string("PASS scenes/tests/closed.toml (state 89dae7ff9b5ea269)\n"
                                  "1 test: 1 passed, 0 failed\n"));
}

// What sessions.toml is read as, and the thinker's requests when it is played: the opening, Wren's
// turn, the closing, the next opening once the save is continued, and Ash's turn, each from the
// queues in file order.
void read_and_played() {
    const CheckedExperience c = check_experience(kSessions);
    CHECK(c.runnable);
    const Document* doc = find_document(c.exp, "scenes/tests/sessions.toml");
    CHECK(doc != nullptr);
    if (doc == nullptr) return;
    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, c, problems);
    CHECK(problems.empty());
    CHECK(test.opening.has_value());
    CHECK_EQ(test.turns.size(), std::size_t{4});
    if (!test.opening || test.turns.size() != 4) return;
    CHECK(!test.opening->open && !test.opening->close && test.opening->narrator.has_value());
    CHECK(!test.turns[0].close && !test.turns[0].open && test.turns[0].by == "character.wren");
    CHECK(test.turns[1].close && !test.turns[1].open && test.turns[1].player.empty() && test.turns[1].by.empty());
    CHECK(test.turns[2].open && !test.turns[2].close && test.turns[2].resume.has_value());
    CHECK(!test.turns[3].close && !test.turns[3].open && test.turns[3].by == "character.ash");
    // The opening's replies are turn 0's.
    CHECK_EQ(test.opening->replies.size(), std::size_t{1});
    if (test.opening->replies.size() == 1 && !test.opening->replies[0].content.empty()) {
        const auto* call = std::get_if<ToolCall>(&test.opening->replies[0].content[0]);
        CHECK(call != nullptr && call->id == "call_0_1" && call->name == "engine.narrate");
    }

    ScriptedRoles backends;
    std::vector<Problem> failures;
    std::string digest;
    std::chrono::steady_clock::duration slowest{};
    run_test_case(c.game, test, doc->path, backends, failures, digest, slowest);
    CHECK(failures.empty());
    for (const Problem& f : failures) std::cerr << format_problem(f) << '\n';
    CHECK_EQ(digest, std::string("c40a123efa5a08e6"));
    const std::vector<Request>& asked = backends.thinker.requests();
    // Two requests each for Wren's turn and the closing, whose first replies call engine.create.
    CHECK_EQ(asked.size(), std::size_t{7});
    CHECK_EQ(backends.narrator.requests().size(), std::size_t{5});
    CHECK(backends.summary.requests().empty());
    if (asked.size() != 7) return;
    CHECK(starts_with(line_of(asked[0]), "(The session opens, and no player has spoken."));
    CHECK(starts_with(line_of(asked[1]), "character.wren: I knock at the stage door."));
    CHECK(starts_with(line_of(asked[3]), "(The session closes, and no player has spoken."));
    CHECK(starts_with(line_of(asked[5]), "(The session opens, and no player has spoken."));
    CHECK_EQ(line_of(asked[6]), std::string("character.ash: I wait by the door."));
    // The closing is sent the entity made in the session.
    const std::string& closing_fresh = std::get<TextBlock>(asked[3].messages.back().blocks[0]).text;
    CHECK(closing_fresh.find("## Made since the session began\n") != std::string::npos);
    CHECK(closing_fresh.find("person.doorman") != std::string::npos);
    // The second opening carries the first session's record; the window starts empty with its summary.
    const std::string& fresh = std::get<TextBlock>(asked[5].messages.back().blocks[0]).text;
    CHECK(fresh.find("## The last session's record\n### session_record.night_one\n") != std::string::npos);
    CHECK(fresh.find("## Made since the session began\n(Nothing yet.)\n") != std::string::npos);
    CHECK_EQ(asked[5].messages.size(), std::size_t{1});
    CHECK(asked[5].system.find("- session_record.night_one: The first night at the gate\n") != std::string::npos);
    CHECK(asked[0].system.find("session_record.night_one") == std::string::npos);
}

// Each problem of choice 10, at its key, with the file, line and column.
void problems() {
    std::string printed;
    CHECK_EQ(run_only(kSessions, "problems", printed), 1);
    CHECK_EQ(printed, std::string("FAIL problems/tests/a_keys.toml\n"
                                  "problems/tests/a_keys.toml:5:1: an opening takes no 'player'\n"
                                  "problems/tests/a_keys.toml:11:1: 'close' must be true\n"
                                  "problems/tests/a_keys.toml:16:1: a closing turn takes no 'player'\n"
                                  "problems/tests/a_keys.toml:17:1: a closing turn takes no 'by'\n"
                                  "problems/tests/a_keys.toml:18:1: a closing turn takes no 'correct'\n"
                                  "problems/tests/a_keys.toml:21:1: the turn after a closing turn must have "
                                  "open = true\n"
                                  "problems/tests/a_keys.toml:27:1: 'open' is only for the turn after a closing "
                                  "turn\n"
                                  "FAIL problems/tests/b_no_opening.toml\n"
                                  "problems/tests/b_no_opening.toml:5:3: the session opens first: give its "
                                  "replies in '[opening]'\n"
                                  "2 tests: 0 passed, 2 failed\n"));
    CHECK_EQ(run_only(kSessionless, "problems", printed), 1);
    CHECK_EQ(printed, std::string("FAIL problems/tests/session_keys.toml\n"
                                  "problems/tests/session_keys.toml:5:2: '[opening]' is for an experience with "
                                  "[session]\n"
                                  "problems/tests/session_keys.toml:9:1: with no [session], a closing turn must "
                                  "be the last\n"
                                  "problems/tests/session_keys.toml:10:1: with no [session], a closing turn takes "
                                  "no 'model'\n"
                                  "1 test: 0 passed, 1 failed\n"));
}

}  // namespace

int main() {
    passes();
    read_and_played();
    problems();
    return test_result();
}
