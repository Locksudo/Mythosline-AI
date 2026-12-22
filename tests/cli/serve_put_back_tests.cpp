// Turns put back and played again, served (BRIEF-S7-10, test 1): whole sessions, message by message.
//
// - expected/serve_put_back_turn.jsonl: a player's turn, on fixtures/corrections's put_back.toml, whose
//   narrator sends some text before its call fails; the turn is played again, and a turn that waits is
//   played after the one before it is corrected twice, once recorded only and once rewritten. A retry is
//   refused before the first turn, once nothing waits and at the end. A canned failure sends no text, so
//   the narrator here is the test case's own but for the text it sends first; run as `mythosline serve
//   --scripted`, the test case gives the same messages but for that text and its discard.
// - expected/serve_put_back_opening.jsonl: an opening, on fixtures/sessions's let_go.toml. While it waits,
//   every other message is refused; then it is played again, Wren's turn is put back, and Ash's line is
//   played in its place, after which nothing waits.
// - expected/serve_put_back_closing.jsonl: a closing, on fixtures/sessions's served.toml, after which the
//   session goes on, and whose retry ends it.
//
// In each, whatever its file says, a turn put back ends as choice 6 has it, with the digest and the status
// lines of before the turn, and rolls the same dice when it is played again.
#include <cstddef>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "turns.hpp"

using namespace turns_test;

namespace {

// What the narrator had sent when its first call failed: one piece, which no canned reply sends.
const std::string kSent = "Marcus hears ";

// The test case's own narrator, but for kSent, sent before the first of its canned failures.
class BreakingNarrator : public ModelBackend {
public:
    explicit BreakingNarrator(ScriptedBackend& scripted) : scripted_(scripted) {}
    Response complete(const Request& request, const TextFunction& on_text) override {
        if (!std::exchange(broken_, true) && on_text) on_text(kSent);
        return scripted_.complete(request, on_text);
    }

private:
    ScriptedBackend& scripted_;
    bool broken_ = false;
};

void check_file(const Served& served, const std::string& name) {
    const std::string expected = file_text("expected/" + name);
    CHECK(served.raw == expected);
    if (served.raw != expected) {
        std::cerr << "--- expected/" << name << " ---\n" << expected << "--- actual ---\n" << served.raw << "--- end ---\n";
    }
}

// Every turn_end with put_back is the end of a turn undone: it follows a notice, says nothing, and has the
// digest and status lines its viewer was last sent before the turn; and each player's state follows it.
// Returns how many turns were put back.
std::size_t check_undone(const Served& served) {
    const std::vector<json>& all = served.messages;
    std::size_t put_back = 0;
    std::vector<json> before(2);  // each player's latest ready or turn_end
    for (std::size_t i = 0; i < all.size(); ++i) {
        const json& m = all[i];
        const std::string type = m.at("type");
        if (type != "ready" && type != "turn_end") continue;
        json& last = before[m.at("viewer") == kWren ? 0 : 1];
        if (type == "turn_end" && m.at("put_back") == true) {
            CHECK_EQ(m.at("narration"), json(""));
            CHECK_EQ(m.at("flags"), json(0));
            CHECK_EQ(m.at("digest"), last.at("digest"));
            CHECK_EQ(m.at("status"), last.at("status"));
            if (m.at("viewer") == kWren) {
                ++put_back;
                CHECK(i >= 2 && i + 3 < all.size());
                if (i < 2 || i + 3 >= all.size()) return put_back;
                for (const std::size_t n : {i - 2, i - 1}) {
                    CHECK_EQ(all[n].at("type"), json("notice"));
                    CHECK_EQ(all[n].at("kind"), json("model_unreachable"));
                }
                CHECK_EQ(all[i + 1].at("type"), json("turn_end"));
                CHECK(all[i + 2].at("type") == "state" && all[i + 2].at("viewer") == kWren);
                CHECK(all[i + 3].at("type") == "state" && all[i + 3].at("viewer") == kAsh);
            }
        }
        last = m;
    }
    return put_back;
}

void a_players_turn() {
    const std::string test_case = "served/tests/put_back.toml";
    const CheckedExperience c = check_experience("fixtures/corrections");
    CHECK(c.runnable);
    std::optional<TestCase> test;
    for (const Document& doc : c.exp.documents) {
        std::vector<Problem> problems;
        if (doc.path == test_case) test = read_test_case(doc, c, problems);
        CHECK(problems.empty());
    }
    CHECK(test.has_value());
    if (!test) return;
    const std::string input = file_text("input/serve_put_back_turn.jsonl");

    ScriptedRoles models;
    for (const TestTurn& turn : test->turns) queue_replies(turn, models);
    BreakingNarrator narrator(models.narrator);
    Session session(c.game, ModelRoles{&models.thinker, &narrator, &models.summary}, Dice::from_list(test->dice));
    const Served served = run_session(c.game, session, false, input);
    CHECK_EQ(served.code, 0);
    CHECK_EQ(models.thinker.remaining() + models.narrator.remaining(), std::size_t{0});
    check_file(served, "serve_put_back_turn.jsonl");
    CHECK_EQ(check_undone(served), std::size_t{2});

    // The check, made twice with the same dice, and a third time, in the rewrite, against another difficulty.
    std::vector<json> checks;
    for (const json& m : sent(served, "action", kWren)) {
        if (m.at("name") == "action.check") checks.push_back(m);
    }
    CHECK_EQ(checks.size(), std::size_t{3});
    if (checks.size() == 3) {
        CHECK_EQ(checks[0], checks[1]);
        CHECK_EQ(checks[0].at("rolls"), checks[2].at("rolls"));
    }

    // As a program: the same, but that nothing was sent before the call failed, so nothing is withdrawn.
    std::string without;
    std::size_t left_out = 0;
    for (std::size_t i = 0; i < served.lines.size(); ++i) {
        const json& m = served.messages[i];
        if (m.at("type") == "discard" || (m.at("type") == "text" && m.at("text") == kSent)) {
            ++left_out;
        } else {
            without += served.lines[i] + "\n";
        }
    }
    CHECK_EQ(left_out, std::size_t{4});  // each of the two, to each player
    const Served scripted = run_scripted("fixtures/corrections", "fixtures/corrections/" + test_case, input);
    CHECK_EQ(scripted.code, 0);
    CHECK_EQ(scripted.err, std::string());
    CHECK_EQ(scripted.raw, without);
}

void an_opening() {
    const Served served = run_scripted("fixtures/sessions", "fixtures/sessions/failures/tests/let_go.toml",
                                       file_text("input/serve_put_back_opening.jsonl"));
    CHECK_EQ(served.code, 0);
    CHECK_EQ(served.err, std::string());
    check_file(served, "serve_put_back_opening.jsonl");
    CHECK_EQ(check_undone(served), std::size_t{2});
    const std::string waits = "bad_message the session's opening has not been played yet; send retry";
    const std::string nothing = "bad_message no turn is waiting to be played again";
    check_lines(errors(served), {waits, waits, waits, waits, "bad_message the line is not a JSON object", nothing,
                                 nothing});
}

void a_closing() {
    const Served served = run_scripted("fixtures/sessions", "fixtures/sessions/failures/tests/served.toml",
                                       file_text("input/serve_put_back_closing.jsonl"));
    CHECK_EQ(served.code, 0);
    CHECK_EQ(served.err, std::string());
    check_file(served, "serve_put_back_closing.jsonl");
    CHECK_EQ(check_undone(served), std::size_t{1});
    // The retry's closing ends the session: the last message is its turn_end, and the line after it is not read.
    CHECK(!served.messages.empty() && served.messages.back().at("type") == "turn_end" &&
          served.messages.back().at("put_back") == false && served.messages.back().at("turn") == 2);
}

// An opening put back twice, then the end of input: the run ends as any does, and the save, had there
// been one, would still hold the opening.
void an_opening_never_played() {
    const Served served = run_scripted("fixtures/sessions", "fixtures/sessions/failures/tests/unopened.toml", kRetry);
    CHECK_EQ(served.code, 0);
    CHECK_EQ(check_undone(served), std::size_t{2});
    CHECK_EQ(sent(served, "opening", kAsh).size(), std::size_t{2});
    CHECK(errors(served).empty());
}

}  // namespace

int main() {
    a_players_turn();
    an_opening();
    a_closing();
    an_opening_never_played();
    return test_result();
}
