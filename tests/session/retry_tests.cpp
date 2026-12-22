// A turn that was put back, played again (BRIEF-S7-09, test 2), over tests/game/fixtures/sessions: the
// same line with the same dice in the same order, seeded and from a list; put back a second time and
// played a third; let go by another player's line, which draws the dice it would have drawn; still
// waiting after a correction, recorded or a rewrite of the turn before; put back after a fold, which is
// made again; an opening after a closing that emptied the summary; and a closing, by close and by retry.
// The log of a turn put back and played again is printed, for the report.
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

#include "put_back.hpp"

namespace {

using namespace put_back_test;

const std::string kWrenWaits = "player [character.wren] [" + kWrenLine + "] " + kReason;

// The rolls among `lines`, in order.
Lines rolls_in(const Lines& lines) {
    Lines out;
    for (const std::string& line : lines) {
        if (starts_with(line, R"({"t":"roll")")) out.push_back(line);
    }
    return out;
}

void the_same_dice() {
    const Game game = sessions_game();
    TempDir tmp("same_dice");
    const fs::path dir = tmp / "save";
    Models m;
    Session s = case_session(game, m, dir);
    open_and_knock(s, m);
    const std::size_t from = log_lines(dir).size();
    const TurnResult failed = busy_put_back(s, m);
    CHECK_EQ(waiting_text(s.waiting()), kWrenWaits);
    const std::size_t again_from = log_lines(dir).size();

    push_busy(m);
    Heard heard;
    const TurnResult again = s.retry(heard.listener(s));
    CHECK(!again.put_back);
    CHECK_EQ(again.turn, 3);
    CHECK_EQ(again.narration, std::string("Marcus steps aside."));
    CHECK(again.call_results == failed.call_results);
    CHECK(!heard.lines.empty() && heard.lines[0] == "action action.check");
    CHECK_EQ(s.latest_turn(), 3);
    CHECK(!s.waiting().has_value());
    CHECK_EQ(s.scene(), std::string("scene.court"));

    // Its first line is written again, with the same number and text, and its rolls are the same.
    const Lines log = log_lines(dir);
    CHECK_EQ(log[from], player_line(3, kWren, kWrenLine));
    CHECK_EQ(log[again_from], log[from]);
    CHECK_EQ(log[again_from - 1], put_back_line(3, from));
    const Lines first_rolls = rolls_in(Lines(log.begin() + static_cast<std::ptrdiff_t>(from),
                                             log.begin() + static_cast<std::ptrdiff_t>(again_from)));
    CHECK_EQ(first_rolls.size(), std::size_t{3});  // the check's normal and Hunger dice, and the rouse die
    CHECK_LINES(rolls_in(log_lines_from(dir, again_from)), first_rolls);

    CHECK_EQ(ERROR_FROM(std::logic_error, s.retry()), std::string("no turn is waiting to be played again"));

    std::cout << "==== A turn put back, then played again: its lines in log.jsonl ====\n"
              << joined_lines(log_lines_from(dir, from)) << "==== end ====\n";
}

// A list of dice is rewound: it holds each die once, and the turn draws them twice.
void a_list_of_dice() {
    const Game game = sessions_game();
    Models m;
    Session s(game, m.roles(), Dice::from_list({4, 9, 7, 8, 10, 2, 6, 3}));
    push_told(m, "The two of you wake.");
    s.open();  // two dice, which raise Wren's Hunger to 3
    const TurnResult failed = busy_put_back(s, m);  // five for the check and one for the rouse
    CHECK(failed.put_back);
    push_busy(m);
    const TurnResult again = s.retry();
    CHECK(again.call_results == failed.call_results);
    CHECK_EQ(again.applied_calls, 7);
}

void put_back_twice() {
    const Game game = sessions_game();
    TempDir tmp("twice");
    Models m;
    Session s = failed_twice(game, m, tmp / "save");
    CHECK_EQ(waiting_text(s.waiting()), kWrenWaits);
    CHECK_EQ(s.latest_turn(), 2);
    const TurnResult third = next_retry(s, m);
    CHECK_EQ(third.turn, 3);
    CHECK_EQ(third.applied_calls, 7);
    CHECK(!s.waiting().has_value());
}

// Ash's line takes the turn's number and its dice, and nothing waits after it, nor when it is put back
// itself, but for itself.
void another_line_instead() {
    const Game game = sessions_game();
    TempDir tmp("another");
    Models m;
    Session s = waits(game, m, tmp / "save");
    const TurnResult other = next_line(s, m);
    CHECK_EQ(other.turn, 3);
    CHECK(!s.waiting().has_value());
    CHECK(s.store().find("person.ilse") == nullptr);
    CHECK_EQ(ERROR_FROM(std::logic_error, s.retry()), std::string("no turn is waiting to be played again"));

    Models n;
    Session control = case_session(game, n, tmp / "control");
    open_and_knock(control, n);
    check_same_turn(other, next_line(control, n));

    Models k;
    Session t = waits(game, k, tmp / "failed");
    k.fail();
    CHECK(t.play_turn(kAsh, kAshLine).put_back);
    CHECK_EQ(waiting_text(t.waiting()), "player [character.ash] [" + kAshLine + "] " + kReason);
}

// The line that waits can be passed back to play_turn as it stands.
void the_waiting_line_itself() {
    const Game game = sessions_game();
    TempDir tmp("itself");
    Models m;
    Session s = waits(game, m, tmp / "save");
    push_busy(m);
    const TurnResult turn = s.play_turn(s.waiting()->player, s.waiting()->line);
    CHECK(!turn.put_back);
    const std::string log = joined_lines(log_lines(tmp / "save"));
    const std::string first = player_line(3, kWren, kWrenLine);
    CHECK(log.find(first) != log.rfind(first));  // once as it was put back, and once more, whole
}

void corrections_leave_it_waiting() {
    const Game game = sessions_game();
    {
        TempDir tmp("recorded");
        Models m;
        Session s = correction_recorded(game, m, tmp / "save");
        CHECK_EQ(waiting_text(s.waiting()), kWrenWaits);
        const TurnResult turn = next_retry(s, m);
        CHECK_EQ(turn.turn, 3);
        // The Storyteller is told of the flag and then of the correction.
        const std::string fresh = fresh_of(m.thinker.requests().back());
        CHECK(contains(section_of(fresh, "## Told since the last turn"), "Cassius, Rook"));
        CHECK(contains(section_of(fresh, "## Told since the last turn"), "The doorman is a woman."));
    }
    {
        // The turn before is the latest, so its own player rewrites it; then the one that waits is
        // played from where the table stands: the rewrite's check drew dice, and made nobody.
        TempDir tmp("rewritten");
        Models m;
        Session s = turn_before_rewritten(game, m, tmp / "save");
        CHECK_EQ(waiting_text(s.waiting()), kWrenWaits);
        CHECK_EQ(s.latest_turn(), 2);
        CHECK(s.store().find("person.doorman") == nullptr);
        const TurnResult turn = next_retry(s, m);
        CHECK_EQ(turn.turn, 3);
        CHECK_EQ(turn.applied_calls, 7);
        CHECK(contains(render_turns(m.thinker.requests().back()), "assistant text: No one answers.\n"));
    }
    {
        // A rewrite whose call fails leaves the original turn in place, and the other waiting.
        TempDir tmp("not_rewritten");
        Models m;
        Session s = rewrite_failed(game, m, tmp / "save");
        CHECK_EQ(waiting_text(s.waiting()), kWrenWaits);
        CHECK(s.store().find("person.doorman") != nullptr);
        CHECK_EQ(next_retry(s, m).applied_calls, 7);
    }
}

void after_a_fold_was_undone() {
    const Game game = sessions_game();
    TempDir tmp("fold");
    Models m;
    Session s = after_a_fold(game, m, tmp / "save");
    CHECK_EQ(s.summary(), std::string());  // the fold is undone with the turn
    const std::int64_t total = s.tokens_total();
    const TurnResult again = next_folds_again(s, m);
    CHECK(again.summary_call);
    CHECK(again.folded_turns > 0);
    CHECK_EQ(s.summary(), kStory);
    CHECK_EQ(s.tokens_total(), total + again.tokens_used);
    CHECK_EQ(again.tokens_used, std::int64_t{325 + 550 + 440 + 80});
}

void an_opening_that_emptied_the_summary() {
    const Game game = sessions_game();
    TempDir tmp("opening");
    Models m;
    Session s = second_opening(game, m, tmp / "save");
    CHECK_EQ(waiting_text(s.waiting()), "opening [] [] " + kReason);
    CHECK(s.needs_opening());
    CHECK_EQ(s.summary(), kStory);  // as the closing left it
    CHECK_EQ(s.latest_turn(), 4);
    const Request failed = m.thinker.requests().back();
    const TurnResult again = next_opening(s, m);
    CHECK_EQ(again.turn, 5);
    CHECK(!s.needs_opening());
    CHECK_EQ(s.summary(), std::string());
    // The same request: the index of what the session began with, the record's card, and an empty window.
    CHECK_EQ(render(m.thinker.requests().back()), render(failed));
    // open() plays it again too.
    TempDir tmp2("opening_open");
    Models n;
    Session t = second_opening(game, n, tmp2 / "save");
    push_told(n, "Night falls again.");
    CHECK(!t.open().put_back);
    CHECK_EQ(t.store().digest(), s.store().digest());
}

void a_closing_put_back() {
    const Game game = sessions_game();
    std::string digest;
    for (const bool by_retry : {true, false}) {
        TempDir tmp("closing");
        Models m;
        Session s = closing_waits(game, m, tmp / "save");
        CHECK_EQ(waiting_text(s.waiting()), "closing [] [] " + kReason);
        CHECK(!s.closed());
        CHECK(!s.needs_opening());  // the session is still open
        CHECK(s.store().find("session_record.night_one") == nullptr);
        TurnResult again;
        if (by_retry) {
            again = next_closing(s, m);
        } else {
            m.thinker.push(ask({call("r1", "engine.create", record_args("night_one", "The first night"))}));
            push_told(m, "Dawn comes.");
            again = s.close();
        }
        CHECK(!again.put_back);
        CHECK_EQ(again.turn, 3);
        CHECK(s.closed());
        CHECK(!s.waiting().has_value());
        CHECK(s.store().find("session_record.night_one") != nullptr);
        if (digest.empty()) digest = s.store().digest();
        CHECK_EQ(s.store().digest(), digest);
        CHECK_EQ(ERROR_FROM(std::logic_error, s.retry()),
                 std::string("the session is closed: no turn can be played again after it"));
    }
    // A player's line instead: the session goes on, and nothing waits.
    TempDir tmp("closing_let_go");
    Models m;
    Session s = closing_waits(game, m, tmp / "save");
    CHECK_EQ(next_line(s, m).turn, 3);
    CHECK(!s.waiting().has_value());
    CHECK(!s.closed());
}

}  // namespace

int main() {
    run("the_same_dice", the_same_dice);
    run("a_list_of_dice", a_list_of_dice);
    run("put_back_twice", put_back_twice);
    run("another_line_instead", another_line_instead);
    run("the_waiting_line_itself", the_waiting_line_itself);
    run("corrections_leave_it_waiting", corrections_leave_it_waiting);
    run("after_a_fold_was_undone", after_a_fold_was_undone);
    run("an_opening_that_emptied_the_summary", an_opening_that_emptied_the_summary);
    run("a_closing_put_back", a_closing_put_back);
    return test_result();
}
