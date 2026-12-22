// Turn numbers (BRIEF-S6-04, test 6): every turn is numbered from 1 across the whole save, whatever
// comes of it, unless it is put back, when the next has its number (BRIEF-S7-09); the number is on the
// turn's player line, in TurnResult::turn and in latest_turn(); a continued save goes on from its
// latest turn, and one whose turns are not numbered 1, 2, 3 and so on in order is refused.
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

using namespace made_test;

namespace {

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// The player lines of the save in `dir`.
Lines player_lines(const fs::path& dir) {
    Lines out;
    for (const std::string& line : log_lines(dir)) {
        if (starts_with(line, R"({"t":"player")")) out.push_back(line);
    }
    return out;
}

void numbered_across_the_save() {
    const Game game = made_game();
    TempDir tmp("turn_numbers");
    const fs::path dir = tmp / "save";
    {
        ScriptedBackend model;
        Session session(game, model, Dice::seeded(kSeed), {}, dir);
        CHECK_EQ(session.latest_turn(), 0);
        const std::vector<std::string> players = {kWren, kAsh, kWren};
        for (int n = 1; n <= 3; ++n) {
            push_narration(model, "Rain falls.");
            const TurnResult turn = session.play_turn(players[static_cast<std::size_t>(n - 1)], "I wait.");
            CHECK_EQ(turn.turn, n);
            CHECK_EQ(session.latest_turn(), n);
        }
    }
    CHECK_LINES(player_lines(dir), (Lines{player_line(1, kWren, "I wait."), player_line(2, kAsh, "I wait."),
                                          player_line(3, kWren, "I wait.")}));

    // A continued save goes on from 4.
    ScriptedBackend model;
    Session resumed = Session::resume(game, model, dir);
    CHECK_EQ(resumed.latest_turn(), 3);
    push_narration(model, "The door opens.");
    const TurnResult fourth = resumed.play_turn(kAsh, "I go in.");
    CHECK_EQ(fourth.turn, 4);
    CHECK_EQ(resumed.latest_turn(), 4);
    CHECK_EQ(player_lines(dir).back(), player_line(4, kAsh, "I go in."));
    { const Session ended = std::move(resumed); }  // a save is open in one session at a time
    ScriptedBackend again;
    Session later = Session::resume(game, again, dir);
    CHECK_EQ(later.latest_turn(), 4);

    // A line no player character speaks is refused before anything is logged, and takes no number.
    CHECK_EQ(ERROR_FROM(std::invalid_argument, later.play_turn("character.marcus", "I wait.")),
             std::string("'character.marcus' is not a player character of this experience"));
    CHECK_EQ(later.latest_turn(), 4);
    push_narration(again, "Rain falls.");
    CHECK_EQ(later.play_turn(kWren, "I wait.").turn, 5);
}

// A turn ended by a refusal, too many rejected calls or a spent budget still takes its number, saved or
// not. One ended by a failed call is put back and gives its number up, so the next turn has it
// (BRIEF-S7-09).
void every_turn_takes_its_number() {
    const Game game = made_game();
    TempDir tmp("turn_numbers_ended");
    const fs::path dir = tmp / "save";
    SessionOptions opts;
    opts.session_tokens = 1000;
    ScriptedBackend model;
    Session session(game, model, Dice::seeded(kSeed), opts, dir);

    model.push(narrate("No."));
    model.push(say("No.", StopReason::Refused));  // the narrator refuses
    TurnResult turn = session.play_turn(kWren, "Turn one.");
    CHECK_EQ(turn.turn, 1);
    CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::Refused);

    turn = session.play_turn(kWren, "Turn two.");  // no reply queued: the call fails
    CHECK_EQ(turn.turn, 2);
    CHECK(turn.put_back);
    CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::ModelUnreachable);
    CHECK_EQ(session.latest_turn(), 1);

    std::vector<ToolCall> calls;
    for (int i = 1; i <= 4; ++i) calls.push_back(call("c" + std::to_string(i), "action.nothing", "{}"));
    model.push(counted(ask(calls), 900, 200));
    turn = session.play_turn(kWren, "Turn three.");
    CHECK_EQ(turn.turn, 2);
    CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::TooManyRejected);

    turn = session.play_turn(kWren, "Turn four.");  // 1,100 tokens used of 1,000
    CHECK_EQ(turn.turn, 3);
    CHECK(turn.budget_spent);
    CHECK_EQ(session.latest_turn(), 3);
    CHECK_LINES(player_lines(dir), (Lines{player_line(1, kWren, "Turn one."), player_line(2, kWren, "Turn two."),
                                          player_line(2, kWren, "Turn three."),
                                          player_line(3, kWren, "Turn four.")}));
    { const Session ended = std::move(session); }  // a save is open in one session at a time
    ScriptedBackend again;
    CHECK_EQ(Session::resume(game, again, dir, opts).latest_turn(), 3);

    // A session that is not saved numbers its turns too.
    Table t("made", Dice::seeded(kSeed));
    CHECK_EQ(t.s().latest_turn(), 0);
    push_narration(t, "Rain falls.");
    CHECK_EQ(t.s().play_turn(kAsh, "I wait.").turn, 1);
    CHECK_EQ(t.s().play_turn(kAsh, "I wait.").turn, 2);  // no reply queued: put back
    CHECK_EQ(t.s().latest_turn(), 1);
    t.model.push(narrate("No."));
    t.narrator.push(say("No.", StopReason::Refused));
    CHECK_EQ(t.s().play_turn(kAsh, "I wait.").turn, 2);
    CHECK_EQ(t.s().latest_turn(), 2);
}

void turns_out_of_order_are_refused() {
    const Game game = made_game();
    TempDir tmp("turn_numbers_refused");
    const fs::path dir = tmp / "save";
    {
        ScriptedBackend model;
        Session session(game, model, Dice::seeded(kSeed), {}, dir);
        for (int n = 1; n <= 3; ++n) {
            push_narration(model, "Rain falls.");
            session.play_turn(kWren, "I wait.");
        }
    }
    const Lines lines = log_lines(dir);
    // Player, Usage, Brief, the narrator's Usage and Narration for each turn.
    CHECK_EQ(lines.size(), std::size_t{15});
    if (lines.size() != 15) return;
    const auto refused = [&](const Lines& edited) {
        write_bytes(dir / "log.jsonl", joined_lines(edited));
        ScriptedBackend model;
        return ERROR_FROM(SaveError, Session::resume(game, model, dir));
    };

    Lines edited = lines;
    edited[5] = player_line(3, kWren, "I wait.");
    CHECK_EQ(refused(edited), std::string("the save does not replay: log line 6: turn 3 follows turn 1"));

    edited = lines;
    edited[0] = player_line(2, kWren, "I wait.");
    CHECK_EQ(refused(edited), std::string("the save does not replay: log line 1: turn 2 comes first"));

    edited = lines;
    edited[10] = player_line(2, kWren, "I wait.");
    CHECK_EQ(refused(edited), std::string("the save does not replay: log line 11: turn 2 follows turn 2"));

    edited = lines;
    edited[10] = player_line(1, kWren, "I wait.");
    CHECK_EQ(refused(edited), std::string("the save does not replay: log line 11: turn 1 follows turn 2"));

    // A line with no number at all is refused by the reader, with the line's number.
    edited = lines;
    edited[5] = R"({"t":"player","player":"character.wren","text":"I wait."})";
    CHECK_EQ(refused(edited), std::string("log.jsonl line 6: field 'turn' is missing"));

    // As written, the save continues.
    write_bytes(dir / "log.jsonl", joined_lines(lines));
    ScriptedBackend model;
    CHECK_EQ(Session::resume(game, model, dir).latest_turn(), 3);
}

}  // namespace

int main() {
    run("numbered_across_the_save", numbered_across_the_save);
    run("every_turn_takes_its_number", every_turn_takes_its_number);
    run("turns_out_of_order_are_refused", turns_out_of_order_are_refused);
    return test_result();
}
