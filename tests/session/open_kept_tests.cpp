// What an opening keeps and when one is needed (BRIEF-S6-13, test 2), over
// tests/game/fixtures/sessions with seed 7. A closing that makes no record leaves the next opening's
// summary and window as they were: no summary line, and the turns of the last session still sent. A
// run ended without close() is continued with no opening, its turns numbered on. The ceiling counts
// one session (BRIEF-S7-08), so an opening has the whole of it to spend, whatever the session before
// used; one that spends it in its thinker's call is saved with no narration and a budget_spent notice,
// the narrator never called, and what action.wake did stands. An opening action whose script fails keeps nothing
// it did, and its reason is given to the thinker in place of a result.
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kSummary = "The two of you woke at the gate of Elysium.";
const std::string kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";

// A closing that makes no record: the summary and the window go on into the next session.
void no_record_keeps_the_story() {
    TempDir dir("no_record");
    const Game game = sessions_game();
    SessionOptions opts;
    opts.context_tokens = 1000;
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), opts, dir.path());
        push_narration(model, "The two of you wake as the night begins.");
        session.open();
        push_narration(model, "No one answers.");
        session.play_turn(kWren, "I knock at the stage door.");
        push_narration(model, "The doorman watches you wait.", 1100, 40);  // past the budget
        session.play_turn(kAsh, "I wait by the door.");
        // The closing folds the opening, and the Storyteller makes no record.
        model.push(say(kSummary));
        push_narration(model, "Dawn comes.");
        const TurnResult closed = session.close();
        CHECK_EQ(closed.turn, 4);
        CHECK_EQ(closed.folded_turns, 1);
        CHECK_EQ(session.summary(), kSummary);
    }
    const std::size_t logged = log_lines(dir.path()).size();

    Scripted again;
    Session session = Session::resume(game, again.roles(), dir.path(), opts);
    CHECK(session.needs_opening());
    push_narration(again, "The second night begins.");
    const TurnResult opened = session.open();
    CHECK_EQ(opened.turn, 5);
    CHECK_EQ(opened.folded_turns, 0);
    CHECK_EQ(session.summary(), kSummary);
    // No summary line: the opening line, then action.wake's, its dice and Hunger.
    const Lines tail = log_lines_from(dir.path(), logged);
    CHECK(tail.size() > 2 && tail[0] == opening_line(5) &&
          starts_with(tail[1], R"({"t":"action","name":"action.wake","args":{},"result":)") &&
          starts_with(tail[2], R"({"t":"roll",)"));
    CHECK_EQ(again.requests().size(), std::size_t{1});
    if (again.requests().size() != 1) return;
    const Request& r = again.requests()[0];
    CHECK_EQ(section_of(fresh_of(r), "## The story so far"), kSummary + "\n");
    CHECK(!contains(fresh_of(r), "## The last session's record"));
    // The window: Wren's turn, Ash's and the closing, each its line and its narration, then the opening.
    CHECK_EQ(r.messages.size(), std::size_t{7});
    const std::string turns = render_turns(r);
    CHECK(contains(turns, "user text: character.wren: I knock at the stage door.\nassistant text: No one answers.\n"));
    CHECK(contains(turns, "user text: " + kClosingLine + "\nassistant text: Dawn comes.\n"));
    CHECK(!contains(turns, "The two of you wake as the night begins."));
}

// A run that ends without close() leaves its session open: the save continues with no opening.
void continued_with_no_opening() {
    TempDir dir("continued");
    const Game game = sessions_game();
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir.path());
        push_narration(model, "The two of you wake as the night begins.");
        session.open();
        push_narration(model, "No one answers.");
        session.play_turn(kWren, "I knock at the stage door.");
    }
    const std::size_t logged = log_lines(dir.path()).size();
    Scripted again;
    Session session = Session::resume(game, again.roles(), dir.path());
    CHECK(!session.needs_opening());
    CHECK(!session.closed());
    CHECK_EQ(session.latest_turn(), 2);
    CHECK_EQ(ERROR_FROM(std::logic_error, session.open()),
             std::string("a session is open already"));
    push_narration(again, "The doorman watches you wait.");
    CHECK_EQ(session.play_turn(kAsh, "I wait by the door.").turn, 3);
    const Lines tail = log_lines_from(dir.path(), logged);
    CHECK(!tail.empty() && tail[0] == player_line(3, kAsh, "I wait by the door."));
    // The opening is still in the window, as its instruction line.
    CHECK(contains(render_turns(again.requests().back()), "user text: " + kOpeningLine + "\n"));
}

// The ceiling reached within an opening: action.wake runs, and the turn is saved with no narration.
void ceiling_at_an_opening() {
    TempDir dir("ceiling");
    const Game game = sessions_game();
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir.path());
        push_narration(model, "The two of you wake as the night begins.", 50, 10);
        session.open();
        push_narration(model, "Dawn comes.");
        session.close();
        CHECK_EQ(session.tokens_used(), 60);
    }
    const std::size_t logged = log_lines(dir.path()).size();
    SessionOptions opts;
    opts.session_tokens = 60;
    Scripted again;
    Session session = Session::resume(game, again.roles(), dir.path(), opts);
    CHECK(session.needs_opening());
    // The first session's 60 are not counted: the thinker is called, and its own 60 are the ceiling.
    CHECK_EQ(session.tokens_used(), 0);
    push_narration(again, "The second night begins.", 50, 10);
    SessionRecorder told;
    const TurnResult opened = session.open(told.listener());
    CHECK_EQ(opened.turn, 3);
    CHECK(opened.budget_spent);
    CHECK_EQ(opened.narration, std::string());
    CHECK(opened.notices == (std::vector<Notice>{Notice{NoticeKind::BudgetSpent, kBudgetSpent}}));
    CHECK_EQ(again.requests().size(), std::size_t{1});
    CHECK(again.narrator.requests().empty());
    // action.wake's second pair of dice, 4 and 1, raise both.
    CHECK_LINES(told.lines, (Lines{"opening 3", "action action.wake", "op adjust character.wren.hunger = 4",
                                   "op adjust character.ash.hunger = 2", "notice " + kBudgetSpent}));
    CHECK_LINES(briefs_marked(log_lines_from(dir.path(), logged)),
                (Lines{opening_line(3),
                       action_line("action.wake", "{}", R"({"risen":["character.wren","character.ash"]})"),
                       R"({"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[4]})",
                       R"({"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[1]})",
                       R"({"t":"op","op":"adjust","entity":"character.wren","value":"hunger","arg":1})",
                       R"({"t":"op","op":"adjust","entity":"character.ash","value":"hunger","arg":1})",
                       usage_line("turn", 50, 10), kBriefMark, narration_line("")}));
    CHECK(!session.needs_opening());
    // The turn was saved: the save continues from it, with the session open and the Hunger risen.
    { const Session ended = std::move(session); }  // a save is open in one session at a time
    Scripted third;
    Session continued = Session::resume(game, third.roles(), dir.path(), opts);
    CHECK(!continued.needs_opening());
    CHECK_EQ(continued.latest_turn(), 3);
    CHECK_EQ(integer_of(continued.store(), kAsh, "hunger"), 2);
}

// An opening action whose script fails: nothing it did is kept, and the thinker is given its reason.
void failed_opening_action() {
    Game game = sessions_game();
    game.scripts[game.actions.at("action.wake").script] =
        "function run()\n"
        "  engine.adjust(\"character.wren\", \"hunger\", 1)\n"
        "  error(\"the sun is still up\")\n"
        "end\n";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed));
    SessionRecorder told;
    push_narration(model, "The two of you wake late.");
    const TurnResult opened = session.open(told.listener());
    CHECK_EQ(opened.turn, 1);
    CHECK_EQ(opened.applied_calls, 0);
    CHECK_EQ(opened.rejected_calls, 0);
    CHECK_EQ(opened.narration, std::string("The two of you wake late."));
    CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 2);
    CHECK_LINES(told.lines, (Lines{"opening 1"}));
    CHECK_EQ(model.requests().size(), std::size_t{1});
    if (model.requests().empty()) return;
    const std::string line = line_of(model.requests()[0]);
    CHECK(starts_with(line, kOpeningLine + "\n\nThe engine ran action.wake as the session opens: {\"ok\":false,"));
    CHECK(contains(line, "the sun is still up"));
}

}  // namespace

int main() {
    run("no_record_keeps_the_story", no_record_keeps_the_story);
    run("continued_with_no_opening", continued_with_no_opening);
    run("ceiling_at_an_opening", ceiling_at_an_opening);
    run("failed_opening_action", failed_opening_action);
    return test_result();
}
