// Corrections recorded and the opening rewritten (BRIEF-S6-14, test 1). On the coterie
// (examples/v5_coterie), saved: a correction of an older turn, and one of the latest turn by the
// player who did not play it, are each recorded only, with a correction line and on_correction,
// and change nothing else; the next turn's fresh part tells the Storyteller of both, in log order,
// and the turn after it of neither; the engine's instructions say what a correction asks of the
// Storyteller; and a correction the session refuses throws before anything is saved or told. Over
// tests/game/fixtures/sessions with seed 7, the opening turn is rewritten at the correction of a
// player who did not play it: its action runs again from the turn's start with the same dice, and
// the replay takes the opening's place.
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kCorrectionsSentence =
    "When a player corrects a turn, the engine tells you at the start of the next turn: put it right in the story "
    "and with ordinary calls; the dice already rolled stand.";

const std::string kNote1 = "Wren never drew her knife; she kept her hands open.";
const std::string kNote2 = "Ash was already inside, not at the door.";

std::string correction_line(int turn, const std::string& by, const std::string& note, bool rewrite) {
    return R"({"t":"correction","turn":)" + std::to_string(turn) + R"(,"by":")" + by + R"(","note":)" +
           json_text(note) + R"(,"rewrite":)" + (rewrite ? "true" : "false") + "}";
}

// Writes down what a listener is told of corrections, besides what SessionRecorder writes down.
struct CorrectionRecorder : SessionRecorder {
    TurnListener listener() {
        TurnListener l = SessionRecorder::listener();
        l.on_correction = [this](int turn, const std::string& by, const std::string& note) {
            lines.push_back("correction " + std::to_string(turn) + " by " + by + ": " + note);
        };
        l.on_turn_replaced = [this](int turn, const std::string& by, const std::string& note,
                                    const std::string& player, const std::string& line) {
            lines.push_back("replaced " + std::to_string(turn) + " by " + by + ": " + note + " [" + player + "] " +
                            line);
        };
        l.on_discard = [this](int turn) { lines.push_back("discard " + std::to_string(turn)); };
        return l;
    }
};

void recorded_only() {
    TempDir dir("recorded_only");
    const Game game = example_game("v5_coterie");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());

    push_narration(model, "Marcus watches Wren come up the steps.");
    CHECK_EQ(session.play_turn(kWren, "I walk up to the door, knife in hand.").turn, 1);
    push_narration(model, "Ash waits a pace behind.");
    CHECK_EQ(session.play_turn(kAsh, "I hang back by the door.").turn, 2);
    CHECK(contains(model.requests()[0].system, kCorrectionsSentence + "\n"));

    const std::string digest = session.store().digest();
    const std::size_t lines_before = log_lines(dir.path()).size();
    const std::size_t requests_before = model.requests().size();

    // An older turn, corrected by its own player: recorded only.
    CorrectionRecorder told1;
    const CorrectionResult c1 = session.correct(kWren, 1, kNote1, told1.listener());
    CHECK(!c1.rewrite);
    CHECK(!c1.finished);
    CHECK_EQ(c1.turn.turn, 0);
    CHECK_LINES(told1.lines, (Lines{"correction 1 by character.wren: " + kNote1}));

    // The latest turn, corrected by the player who did not play it: recorded only.
    CorrectionRecorder told2;
    const CorrectionResult c2 = session.correct(kWren, 2, kNote2, told2.listener());
    CHECK(!c2.rewrite);
    CHECK(!c2.finished);
    CHECK_LINES(told2.lines, (Lines{"correction 2 by character.wren: " + kNote2}));

    // Nothing else changed: no model call, no turn, the store as it was; one line each in the log.
    CHECK_EQ(model.requests().size(), requests_before);
    CHECK_EQ(model.narrator.requests().size(), std::size_t{2});
    CHECK_EQ(session.latest_turn(), 2);
    CHECK_EQ(session.store().digest(), digest);
    CHECK_LINES(log_lines_from(dir.path(), lines_before),
                (Lines{correction_line(1, kWren, kNote1, false), correction_line(2, kWren, kNote2, false)}));

    // The next turn's fresh part names both, in log order, and the turn after names neither.
    push_narration(model, "Marcus lets them both in.");
    CHECK_EQ(session.play_turn(kAsh, "We go in.").turn, 3);
    const std::string fresh3 = fresh_of(model.requests().back());
    CHECK(contains(fresh3, "\n## Told since the last turn\n- Turn 1: corrected by character.wren: " + kNote1 +
                               "\n- Turn 2: corrected by character.wren: " + kNote2 + "\n"));
    CHECK(!contains(fresh3, "## This turn is being played again"));
    push_narration(model, "The hall is quiet.");
    session.play_turn(kWren, "I look around.");
    CHECK(!contains(fresh_of(model.requests().back()), "## Told since the last turn"));

    // A resumed session tells nothing again: the corrections were told before its latest narration.
    const Lines saved = log_lines(dir.path());
    const std::string last_digest = session.store().digest();
    { const Session ended = std::move(session); }  // a save is open in one session at a time
    Scripted again;
    Session resumed = Session::resume(game, again.roles(), dir.path());
    CHECK_EQ(resumed.store().digest(), last_digest);
    push_narration(again, "Somewhere a clock strikes.");
    resumed.play_turn(kAsh, "I listen.");
    CHECK(!contains(fresh_of(again.requests().back()), "## Told since the last turn"));
    CHECK_EQ(log_lines(dir.path()).size(), saved.size() + 5);  // the turn's lines, no correction among them
}

// Corrections recorded, then the session resumed before the next turn: the next turn is told of them
// as it would have been.
void recorded_then_resumed() {
    TempDir dir("recorded_then_resumed");
    const Game game = example_game("v5_coterie");
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());
        push_narration(model, "Marcus watches Wren come up the steps.");
        session.play_turn(kWren, "I walk up to the door, knife in hand.");
        session.correct(kAsh, 1, kNote1);
    }
    Scripted model;
    Session session = Session::resume(game, model.roles(), dir.path());
    push_narration(model, "Marcus nods.");
    session.play_turn(kAsh, "I follow her.");
    CHECK(contains(fresh_of(model.requests().back()),
                   "\n## Told since the last turn\n- Turn 1: corrected by character.ash: " + kNote1 + "\n"));
}

void refused() {
    TempDir dir("refused");
    const Game game = example_game("v5_coterie");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());

    // Before any turn there is none to correct.
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 1, kNote1)),
             std::string("there is no turn 1 to correct: the latest is turn 0"));

    push_narration(model, "Marcus watches Wren come up the steps.");
    session.play_turn(kWren, "I walk up to the door.");
    const Lines saved = log_lines(dir.path());

    CorrectionRecorder told;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct("character.marcus", 1, kNote1, told.listener())),
             std::string("'character.marcus' is not a player character of this experience"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 0, kNote1, told.listener())),
             std::string("there is no turn 0 to correct: the latest is turn 1"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 2, kNote1, told.listener())),
             std::string("there is no turn 2 to correct: the latest is turn 1"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 1, "", told.listener())),
             std::string("the note is empty"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 1, " \t ", told.listener())),
             std::string("the note is empty"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, session.correct(kWren, 1, "bad \xff byte", told.listener())),
             std::string("the note is not valid UTF-8 (byte 5)"));
    CHECK_LINES(told.lines, Lines{});
    CHECK_LINES(log_lines(dir.path()), saved);

    // The coterie has no [session]: close() plays nothing, and the session is then closed.
    session.close();
    CHECK_EQ(ERROR_FROM(std::logic_error, session.correct(kWren, 1, kNote1, told.listener())),
             std::string("the session is closed: no turn can be corrected after it"));
    CHECK_LINES(told.lines, Lines{});
    CHECK_LINES(log_lines(dir.path()), saved);
}

const std::string kOpeningNarration = "The two of you wake as the night begins.";
const std::string kReplayNarration = "The two of you wake, Ash first, as the night begins.";
const std::string kOpeningNote = "Ash wakes first: she sleeps lighter than Wren.";
const std::string kWakeOutcome =
    "\n\nThe engine ran action.wake as the session opens: "
    R"({"ok":true,"result":{"risen":["character.wren"]},"rolls":[)"
    R"({"sides":10,"tag":"rouse","dice":[4]},{"sides":10,"tag":"rouse","dice":[9]}]})";

void opening_rewritten() {
    TempDir dir("opening_rewritten");
    const Game game = sessions_game();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir.path());

    push_narration(model, kOpeningNarration);
    CHECK_EQ(session.open().turn, 1);
    CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 3);
    const Lines opened = log_lines(dir.path());
    const std::string before = read_bytes(dir / "snapshot_before.json");

    // Ash played no line in the opening, and any player's correction rewrites it.
    push_narration(model, kReplayNarration);
    CorrectionRecorder told;
    const CorrectionResult c = session.correct(kAsh, 1, kOpeningNote, told.listener());
    CHECK(c.rewrite);
    CHECK(c.finished);
    CHECK_EQ(c.turn.turn, 1);
    CHECK_EQ(c.turn.narration, kReplayNarration);
    // The rewrite is told first, with the opening's instruction line and no player; the opening is not
    // told again; action.wake runs again from the turn's start, with the same dice.
    CHECK_LINES(told.lines, (Lines{"replaced 1 by character.ash: " + kOpeningNote + " [] " + kOpeningLine,
                                   "action action.wake", "op adjust character.wren.hunger = 3"}));
    CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 3);
    CHECK_EQ(integer_of(session.store(), kAsh, "hunger"), 1);
    CHECK(!session.needs_opening());
    CHECK_EQ(session.latest_turn(), 1);

    CHECK_EQ(model.requests().size(), std::size_t{2});
    if (model.requests().size() != 2) return;
    const Request& replay = model.requests()[1];
    CHECK_EQ(line_of(replay), kOpeningLine + kWakeOutcome);
    CHECK_EQ(line_of(replay), line_of(model.requests()[0]));
    const std::string fresh = fresh_of(replay);
    const std::string again = "\n## Told since the last turn\n- Turn 1: corrected by character.ash (the turn was "
                              "played again): " + kOpeningNote + "\n\n## This turn is being played again\n"
                              "character.ash corrected it: " + kOpeningNote + "\nPlay it again from the same line, "
                              "putting right what the note says. The dice will fall as they fell before.\n";
    CHECK(fresh.size() >= again.size() && fresh.compare(fresh.size() - again.size(), again.size(), again) == 0);
    CHECK_EQ(fresh.substr(0, fresh.size() - again.size()), fresh_of(model.requests()[0]));
    CHECK(contains(only_text(model.narrator.requests()[1].messages[0]), "Player: none (the session opens)"));

    // The save: the opening's lines, the replaced line from just after the opening line, the
    // correction, and the replay's lines; snapshot_before.json still holds the turn's start.
    const Lines all = log_lines(dir.path());
    CHECK_EQ(all.size(), opened.size() + 2 + (opened.size() - 1));
    CHECK_LINES(Lines(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(opened.size())), opened);
    CHECK_EQ(all[opened.size()], std::string(R"({"t":"replaced","turn":1,"from":1})"));
    CHECK_EQ(all[opened.size() + 1], correction_line(1, kAsh, kOpeningNote, true));
    Lines replayed = briefs_marked(Lines(opened.begin() + 1, opened.end()));  // the same dice and calls
    replayed.back() = narration_line(kReplayNarration);
    CHECK_LINES(briefs_marked(log_lines_from(dir.path(), opened.size() + 2)), replayed);
    CHECK_EQ(all.back(), narration_line(kReplayNarration));
    CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);

    // Wren corrects it too, and it is played again from the same place.
    push_narration(model, kOpeningNarration);
    const CorrectionResult c2 = session.correct(kWren, 1, "As it was, please.");
    CHECK(c2.rewrite);
    CHECK(c2.finished);
    CHECK_EQ(c2.turn.narration, kOpeningNarration);
    CHECK_EQ(log_lines(dir.path())[all.size()], std::string(R"({"t":"replaced","turn":1,"from":1})"));
    CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 3);

    // The session continued from its save is where this one was.
    const std::string last_digest = session.store().digest();
    { const Session ended = std::move(session); }  // a save is open in one session at a time
    Scripted again2;
    Session resumed = Session::resume(game, again2.roles(), dir.path());
    CHECK_EQ(resumed.store().digest(), last_digest);
    CHECK_EQ(resumed.latest_turn(), 1);
    CHECK(!resumed.needs_opening());
}

}  // namespace

int main() {
    run("recorded_only", recorded_only);
    run("recorded_then_resumed", recorded_then_resumed);
    run("refused", refused);
    run("opening_rewritten", opening_rewritten);
    return test_result();
}
