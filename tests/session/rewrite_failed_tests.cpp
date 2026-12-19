// A rewrite that cannot finish (BRIEF-S6-14, test 3), on tests/session/fixtures/made with a seed and a
// save. Wren's turn checks against difficulty 2 and makes person.ilse; Wren corrects it, and the replay
// ends four ways that do not keep a narrator's reply: its narrator refused (after streaming some
// text), its thinker unreachable, the session's ceiling reached, and no brief. Each puts the original
// turn back (its store, its narration, the dice after it), writes the correction as recorded only
// with a usage line for each call the replay made, tells a discard for any narration streamed, and
// ends the turn's notices with rewrite_failed alone. The session's total of tokens counts the
// replay's calls, in memory and after a resume; the next turn is told of the correction as recorded
// only, and draws the dice a session with no correction would.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "made.hpp"

namespace {

using namespace made_test;

const std::string kRewriteFailed =
    "The turn could not be replayed; it stands as it was, and the correction is recorded.";
const std::string kLine = "I tell Marcus the Prince is expecting me.";
const std::string kNarration = "Marcus hears Wren out and waves her through.";
const std::string kNote = "Marcus is wary tonight: difficulty 4.";
const std::string kAshLine = "I follow her in.";

std::string check_args(const std::string& character, int difficulty) {
    return R"({"character":")" + character + R"(","pool":["attribute.charisma","skill.persuasion"],"difficulty":)" +
           std::to_string(difficulty) + "}";
}

std::string usage_line(const std::string& call, int input, int output) {
    return R"({"t":"usage","call":")" + call + R"(","input":)" + std::to_string(input) + R"(,"output":)" +
           std::to_string(output) + "}";
}

Response with_tokens(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// Canned replies, and failures that throw ModelError. Records every request. With nothing left it
// throws ModelError("scripted replies exhausted").
class Backend : public ModelBackend {
public:
    void push(Response r) { steps_.emplace_back(std::move(r)); }
    void fail(std::string error) { steps_.emplace_back(std::move(error)); }

    Response complete(const Request& req, const TextFunction& on_text) override {
        requests_.push_back(req);
        if (steps_.empty()) throw ModelError("scripted replies exhausted");
        Step step = std::move(steps_.front());
        steps_.pop_front();
        if (const auto* error = std::get_if<std::string>(&step)) throw ModelError(*error);
        scripted_.push(std::get<Response>(std::move(step)));
        return scripted_.complete(req, on_text);
    }

    const std::vector<Request>& requests() const { return requests_; }
    std::size_t remaining() const { return steps_.size(); }

private:
    using Step = std::variant<Response, std::string>;
    std::deque<Step> steps_;
    ScriptedBackend scripted_;
    std::vector<Request> requests_;
};

struct Models {
    Backend thinker;
    Backend narrator;
    ModelRoles roles() { return ModelRoles{&thinker, &narrator, &thinker}; }
};

// Wren's turn: a check against 2 and ilse made, 110 tokens; narrated, 132 more.
void push_original(Models& m) {
    m.thinker.push(with_tokens(ask({call("c1", "action.check", check_args(kWren, 2)),
                                     call("c2", "engine.create", create_args("person", "ilse", kIlseValues))}),
                               100, 10));
    m.thinker.push(with_tokens(narrate(kNarration), 120, 12));
    m.narrator.push(say(kNarration));
}

// Ash's turn: a check of his own, which shows the dice drawn after Wren's turn.
void push_ash(Models& m) {
    m.thinker.push(ask({call("a1", "action.check", check_args(kAsh, 2))}));
    m.thinker.push(narrate("Ash slips in behind her."));
    m.narrator.push(say("Ash slips in behind her."));
}

// What a session with no correction draws in Ash's turn.
std::string ash_check_with_no_correction() {
    TempDir dir("no_correction");
    const Game game = made_game();
    Models m;
    Session session(game, m.roles(), Dice::seeded(kSeed), {}, dir.path());
    push_original(m);
    session.play_turn(kWren, kLine);
    push_ash(m);
    const TurnResult t = session.play_turn(kAsh, kAshLine);
    CHECK_EQ(t.call_results.size(), std::size_t{1});
    return t.call_results.empty() ? "" : t.call_results[0];
}

struct Case {
    std::string name;
    std::function<void(Models&)> push_replay;  // the replay's replies and failures
    Lines usage;                               // the usage lines the replay's calls write
    std::int64_t tokens = 0;                   // what they used
    bool discard = false;                      // the replay streamed narration, and a discard is told
    std::optional<std::int64_t> ceiling{};
};

void failed(const Case& c, const std::string& ash_check) {
    std::cerr << "-- " << c.name << '\n';
    TempDir dir(c.name);
    const Game game = made_game();
    Models m;
    SessionOptions opts;
    opts.session_tokens = c.ceiling;
    std::int64_t total = 0;
    {
        Session session(game, m.roles(), Dice::seeded(kSeed), opts, dir.path());
        push_original(m);
        const TurnResult original = session.play_turn(kWren, kLine);
        CHECK_EQ(original.narration, kNarration);
        CHECK_EQ(session.tokens_used(), 242);
        const std::string digest = session.store().digest();
        const Lines played = log_lines(dir.path());
        const std::string snapshot = read_bytes(dir / "snapshot.json");
        const std::string before = read_bytes(dir / "snapshot_before.json");

        c.push_replay(m);
        Lines told;
        TurnListener listener;
        listener.on_text = [&](int, std::string_view) {};
        listener.on_discard = [&](int turn) { told.push_back("discard " + std::to_string(turn)); };
        listener.on_notice = [&](const Notice& n) { told.push_back("notice " + n.text); };
        listener.on_correction = [&](int, const std::string&, const std::string&) { told.push_back("correction"); };
        listener.on_turn_replaced = [&](int turn, const std::string&, const std::string&, const std::string&,
                                        const std::string&) { told.push_back("replaced " + std::to_string(turn)); };
        const CorrectionResult r = session.correct(kWren, 1, kNote, listener);
        CHECK(r.rewrite);
        CHECK(!r.finished);
        CHECK_EQ(r.turn.turn, 1);
        CHECK_EQ(r.turn.narration, kNarration);
        CHECK(r.turn.notices == (std::vector<Notice>{{NoticeKind::RewriteFailed, kRewriteFailed}}));
        Lines expected_told{"replaced 1"};
        // The narrator's reply is numbered as in any turn, one more than the replay's calls to the thinker.
    if (c.discard) expected_told.push_back("discard 3");
        expected_told.push_back("notice " + kRewriteFailed);
        CHECK_LINES(told, expected_told);
        CHECK_EQ(m.thinker.remaining(), std::size_t{0});
        CHECK_EQ(m.narrator.remaining(), std::size_t{0});

        // The original turn stands: its store, and nothing of the replay in the save but the correction,
        // recorded only, and the replay's usage lines.
        CHECK_EQ(session.store().digest(), digest);
        CHECK(session.store().find("person.ilse") != nullptr);
        CHECK_EQ(session.latest_turn(), 1);
        Lines expected = played;
        expected.push_back(R"({"t":"correction","turn":1,"by":"character.wren","note":)" + json_text(kNote) +
                           R"(,"rewrite":false})");
        expected.insert(expected.end(), c.usage.begin(), c.usage.end());
        CHECK_LINES(log_lines(dir.path()), expected);
        CHECK_EQ(read_bytes(dir / "snapshot.json"), snapshot);
        CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);
        CHECK_EQ(session.tokens_used(), 242 + c.tokens);
        total = session.tokens_used();

        // The next turn is told of the correction as recorded only, and draws the dice it would have.
        if (!c.ceiling) {
            push_ash(m);
            const TurnResult ash = session.play_turn(kAsh, kAshLine);
            CHECK_EQ(ash.turn, 2);
            CHECK(contains(fresh_of(m.thinker.requests()[m.thinker.requests().size() - 2]),
                           "\n## Told since the last turn\n- Turn 1: corrected by character.wren: " + kNote + "\n"));
            CHECK(!ash.call_results.empty() && ash.call_results[0] == ash_check);
            total = session.tokens_used();
        }
    }

    // Continued from its save, the session counts the replay's calls too.
    Models again;
    const Session resumed = Session::resume(game, again.roles(), dir.path(), opts);
    CHECK_EQ(resumed.tokens_used(), total);
    CHECK(resumed.store().find("person.ilse") != nullptr);
}

void each_way_a_replay_fails() {
    const std::string ash_check = ash_check_with_no_correction();
    CHECK(!ash_check.empty());

    // The narrator refuses, after streaming some of its reply.
    failed(Case{"narrator_refused",
                [](Models& m) {
                    m.thinker.push(with_tokens(ask({call("r1", "action.check", check_args(kWren, 4))}), 200, 20));
                    m.thinker.push(with_tokens(narrate("Marcus will not let her pass."), 220, 22));
                    m.narrator.push(with_tokens(say("Marcus will not", StopReason::Refused), 30, 3));
                },
                Lines{usage_line("turn", 200, 20), usage_line("turn", 220, 22), usage_line("narrator", 30, 3)}, 495,
                true},
           ash_check);

    // The thinker cannot be reached, after one reply.
    failed(Case{"thinker_unreachable",
                [](Models& m) {
                    m.thinker.push(with_tokens(ask({call("r1", "action.check", check_args(kWren, 4))}), 200, 20));
                    m.thinker.fail("connection dropped");
                },
                Lines{usage_line("turn", 200, 20)}, 220, false},
           ash_check);

    // The session's ceiling of 1000 is reached by the replay's first reply: no call follows it.
    failed(Case{"ceiling",
                [](Models& m) {
                    m.thinker.push(with_tokens(ask({call("r1", "action.check", check_args(kWren, 4))}), 750, 10));
                },
                Lines{usage_line("turn", 750, 10)}, 760, false, 1000},
           ash_check);

    // The thinker hands over no brief, though asked once more.
    failed(Case{"no_brief",
                [](Models& m) {
                    m.thinker.push(with_tokens(say("Marcus considers her."), 50, 5));
                    m.thinker.push(with_tokens(say("He still considers her."), 60, 6));
                },
                Lines{usage_line("turn", 50, 5), usage_line("turn", 60, 6)}, 121, false},
           ash_check);
}

}  // namespace

int main() {
    run("each_way_a_replay_fails", each_way_a_replay_fails);
    return test_result();
}
