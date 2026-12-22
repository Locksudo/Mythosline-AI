// A turn whose call to the model fails is put back (BRIEF-S7-09, test 1), over
// tests/game/fixtures/sessions: a player's turn, an opening and a closing, each failing at the thinker's
// first call, at its second, after it rolled, changed values, made entities, whispered and moved the
// scene, and at the narrator's after some text; with no save, and with one. Each time the session is
// as it was before the turn: a second session, which never played it, shows the same, and the next turn
// of the two is the same down to the dice and the request to the thinker. What stands is the tokens
// counted, the turn that waits and its lines in the save, which end with a put_back line.
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

#include "put_back.hpp"

namespace {

using namespace put_back_test;
using Kind = WaitingTurn::Kind;

enum class Fails { ThinkerFirst, ThinkerSecond, Narrator };

// What a session has played before the turn under test: nothing before an opening.
void play_before(Kind kind, Session& s, Models& m) {
    if (kind != Kind::Opening) open_and_knock(s, m);
}

TurnResult play_it(Kind kind, Session& s, const TurnListener& listener = {}) {
    switch (kind) {
        case Kind::Opening:
            return s.open(listener);
        case Kind::Closing:
            return s.close(listener);
        case Kind::Player:
            break;
    }
    return s.play_turn(kWren, kWrenLine, listener);
}

void put_back(const Game& game, Kind kind, Fails fails, bool saved) {
    TempDir tmp("put_back");
    const fs::path dir = saved ? tmp / "save" : fs::path();
    Models model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir);
    play_before(kind, session, model);
    Models never;
    Session control(game, never.roles(), Dice::seeded(kSessionSeed));
    play_before(kind, control, never);

    const Shown before = shown(session);
    CHECK(!before.waiting.has_value());
    const Lines log_before = saved ? log_lines(dir) : Lines{};
    const std::string snapshot = saved ? read_bytes(dir / "snapshot.json") : "";
    const std::string snapshot_before = saved ? read_bytes(dir / "snapshot_before.json") : "";

    if (fails != Fails::ThinkerFirst) model.thinker.push(busy());
    if (fails == Fails::Narrator) {
        model.thinker.push(counted(narrate("Marcus steps aside."), 520, 25));
        model.narrator.break_off({"Marcus ", "steps "});
    } else {
        model.fail();
    }
    Heard heard;
    const TurnResult turn = play_it(kind, session, heard.listener(session));

    // The turn's result.
    const std::int64_t used = fails == Fails::ThinkerFirst ? 0 : fails == Fails::ThinkerSecond ? 550 : 1095;
    CHECK(turn.put_back);
    CHECK_EQ(turn.turn, before.latest_turn + 1);
    CHECK_EQ(turn.narration, std::string());
    CHECK_EQ(turn.brief, std::string());
    CHECK_EQ(turn.thinker_text, std::string());
    CHECK(turn.flags.empty());
    CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::ModelUnreachable, kUnreachable}}));
    CHECK_EQ(turn.tokens_used, used);
    CHECK_EQ(turn.call_results.size(), std::size_t{fails == Fails::ThinkerFirst ? 0u : 7u});
    CHECK_EQ(turn.rejected_calls, 0);

    // What the listener was told last: the text withdrawn, if any had been passed on, then the notice,
    // when the store was already as it was before the turn.
    Lines last;
    if (fails == Fails::Narrator) last = {"text 3 Marcus ", "text 3 steps ", "discard 3"};
    last.push_back("notice " + kUnreachable);
    CHECK(heard.lines.size() >= last.size());
    if (heard.lines.size() >= last.size()) {
        CHECK_LINES(Lines(heard.lines.end() - static_cast<std::ptrdiff_t>(last.size()), heard.lines.end()), last);
    }
    CHECK(heard.digests == std::vector<std::string>{before.digest});

    // The session: as before the turn, but for the tokens and what waits.
    const Shown after = shown(session);
    check_same_table(after, before);
    CHECK_EQ(after.tokens_total, before.tokens_total + used);
    CHECK_EQ(after.tokens_used, before.tokens_used + used);
    CHECK_EQ(waiting_text(after.waiting),
             kind == Kind::Player    ? "player [character.wren] [" + kWrenLine + "] " + kReason
             : kind == Kind::Opening ? "opening [] [] " + kReason
                                     : "closing [] [] " + kReason);
    if (kind == Kind::Opening) {
        // Nothing is played before it (choice 7).
        CHECK_EQ(ERROR_FROM(std::logic_error, session.play_turn(kWren, kWrenLine)),
                 std::string("the session's opening waits to be played again: no turn can be played before it"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.correct(kWren, 1, "No.")),
                 std::string("the session's opening waits to be played again: no turn can be corrected before it"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.close()),
                 std::string("no session is open, so none can close: play open() first"));
    }

    // The save: the turn's lines stay, marked as put back, and both snapshots are left as they were.
    if (saved) {
        const Lines log = log_lines(dir);
        CHECK(log.size() > log_before.size() + 1);
        CHECK_LINES(Lines(log.begin(), log.begin() + static_cast<std::ptrdiff_t>(log_before.size())), log_before);
        CHECK_EQ(log.back(), put_back_line(turn.turn, log_before.size()));
        for (const std::string& line : log_lines_from(dir, log_before.size())) {
            CHECK(!starts_with(line, R"({"t":"narration")"));
        }
        CHECK_EQ(read_bytes(dir / "snapshot.json"), snapshot);
        CHECK_EQ(read_bytes(dir / "snapshot_before.json"), snapshot_before);
    }

    // The turn before can still be rewritten, as in the session that never played this one.
    if (kind == Kind::Player) {
        for (Models* m : {&model, &never}) {
            m->thinker.push(counted(ask({call("w1", "action.check", check_args(kWren, 3))}), 470, 20));
            push_told(*m, "No one answers.");
        }
        const CorrectionResult a = session.correct(kWren, 2, "Nobody keeps that door.");
        const CorrectionResult b = control.correct(kWren, 2, "Nobody keeps that door.");
        CHECK(a.finished && b.finished);
        check_same_turn(a.turn, b.turn);
        CHECK_EQ(render(model.thinker.requests().back()), render(never.thinker.requests().back()));
    }

    // The next turn: the same dice, the same request and the same end in both.
    push_busy(model);
    push_busy(never);
    const TurnResult again = play_it(kind, session);
    const TurnResult first = play_it(kind, control);
    CHECK(!again.put_back);
    CHECK_EQ(again.turn, turn.turn);
    check_same_turn(again, first);
    check_same_table(shown(session), shown(control));
    CHECK(!session.waiting().has_value());
    CHECK_EQ(render(model.thinker.requests().back()), render(never.thinker.requests().back()));
}

void each_turn_at_each_call() {
    const Game game = sessions_game();
    for (const Kind kind : {Kind::Player, Kind::Opening, Kind::Closing}) {
        for (const Fails fails : {Fails::ThinkerFirst, Fails::ThinkerSecond, Fails::Narrator}) {
            for (const bool saved : {false, true}) {
                const int failed = engine_test::failures();
                put_back(game, kind, fails, saved);
                if (engine_test::failures() > failed) {
                    std::cerr << "  in kind " << static_cast<int>(kind) << ", failing at " << static_cast<int>(fails)
                              << (saved ? ", saved\n" : ", not saved\n");
                }
            }
        }
    }
}

// A backend's error with no text, and one that is not valid UTF-8: the save has a reason it can hold, and
// the notice is worded as it always was.
void a_reason_the_save_can_hold() {
    const Game game = sessions_game();
    TempDir tmp("reasons");
    const fs::path dir = tmp / "save";
    Models model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir);
    model.thinker.push_failure("");
    CHECK(session.open().put_back);
    CHECK_EQ(waiting_text(session.waiting()), std::string("opening [] [] the model gave no reason"));
    CHECK_EQ(log_lines(dir).back(), put_back_line(1, 0, "the model gave no reason"));
    model.thinker.push_failure("caf\xE9");
    const TurnResult turn = session.retry();
    CHECK(turn.notices.size() == 1 && turn.notices[0].text == "The Storyteller could not be reached: caf\xE9");
    CHECK_EQ(waiting_text(session.waiting()), std::string("opening [] [] caf\xEF\xBF\xBD"));
}

}  // namespace

int main() {
    run("each_turn_at_each_call", each_turn_at_each_call);
    run("a_reason_the_save_can_hold", a_reason_the_save_can_hold);
    return test_result();
}
