// A session opened and closed (BRIEF-S6-13, test 1), over tests/game/fixtures/sessions with seed 7
// and a context budget of 1000 tokens. A new session needs an opening; open() writes the opening
// line, runs action.wake (its rolls and Hunger), sends the thinker its instruction line and what the
// action came to, and is narrated. Two player turns follow, Wren's making the doorman; the second
// reports past the budget, so the closing folds the opening into the summary. close() runs
// action.dawn, sends the thinker its instruction line and the entity made in the session, and the
// thinker's engine.create makes a session_record; then closed(), and play_turn, open and close throw.
// The save continued needs an opening, and its open() empties the summary and the window, lists the
// record in the system text's index, and carries its card in the fresh part; turn numbers run on
// across both sessions. The two openings' requests to the thinker are printed, for the report.
#include <iostream>
#include <stdexcept>
#include <string>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kDoormanValues = R"({"epithet":"the doorman","pronoun":"he"})";
const std::string kSummary = "The two of you woke at the gate of Elysium.";

void opened_and_closed() {
    TempDir dir("open_close");
    const Game game = sessions_game();
    SessionOptions opts;
    opts.context_tokens = 1000;

    Scripted model;
    std::string first_opening;  // the first opening's request to the thinker, rendered
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), opts, dir.path());
        CHECK(session.needs_opening());
        CHECK(!session.closed());
        CHECK_EQ(session.latest_turn(), 0);

        // Turn 1, the opening: action.wake rolls 4 for Wren (Hunger 2 to 3) and 9 for Ash.
        SessionRecorder opening;
        push_narration(model, "The two of you wake as the night begins.");
        const TurnResult opened = session.open(opening.listener());
        CHECK_EQ(opened.turn, 1);
        CHECK_EQ(opened.narration, std::string("The two of you wake as the night begins."));
        CHECK_EQ(opened.applied_calls, 1);
        CHECK(!session.needs_opening());
        CHECK_LINES(opening.lines, (Lines{"opening 1", "action action.wake", "op adjust character.wren.hunger = 3"}));
        CHECK_EQ(integer_of(session.store(), kWren, "hunger"), 3);
        CHECK_EQ(integer_of(session.store(), kAsh, "hunger"), 1);
        CHECK_EQ(model.requests().size(), std::size_t{1});
        if (model.requests().size() != 1) return;
        const Request& r1 = model.requests()[0];
        first_opening = render(r1);
        CHECK_EQ(line_of(r1), kOpeningLine + "\n\nThe engine ran action.wake as the session opens: " +
                                  R"({"ok":true,"result":{"risen":["character.wren"]},"rolls":[)"
                                  R"({"sides":10,"tag":"rouse","dice":[4]},{"sides":10,"tag":"rouse","dice":[9]}]})");
        CHECK_EQ(r1.messages.size(), std::size_t{1});  // nothing played before it
        CHECK(contains(r1.system, kSessionSentence));
        CHECK(!contains(fresh_of(r1), "## The last session's record"));
        CHECK_EQ(section_of(fresh_of(r1), "## Made since the session began"), std::string("(Nothing yet.)\n\n"));
        // The narrator's brief names no player.
        CHECK(contains(only_text(model.narrator.requests()[0].messages[0]), "Player: none (the session opens)"));

        // Turn 2, Wren's: the Storyteller makes the doorman.
        model.push(ask({call("c1", "engine.create", create_args("person", "doorman", kDoormanValues))}));
        push_narration(model, "The doorman opens the door a crack.");
        CHECK_EQ(session.play_turn(kWren, "I knock at the stage door.").turn, 2);
        // Turn 3, Ash's, reports past the budget of 1000.
        push_narration(model, "The doorman watches you wait.", 1100, 40);
        CHECK_EQ(session.play_turn(kAsh, "I wait by the door.").turn, 3);

        // Turn 4, the closing: the opening is folded first, then action.dawn moves the night to 2, then
        // the Storyteller makes the record.
        model.push(say(kSummary));
        model.push(ask({call("c2", "engine.create", record_args("night_one", "The first night at the gate"))}));
        push_narration(model, "Dawn comes, and the two of you seek shelter.");
        SessionRecorder closing;
        const std::size_t before = model.requests().size();
        const TurnResult closed = session.close(closing.listener());
        CHECK_EQ(closed.turn, 4);
        CHECK_EQ(closed.folded_turns, 1);
        CHECK(closed.summary_call);
        CHECK_EQ(session.summary(), kSummary);
        CHECK_LINES(closing.lines,
                    (Lines{"closing 4", "action action.dawn", "op adjust chronicle.main.night = 2",
                           "create session_record.night_one (session_record) summary=\"\" "
                           "title=\"The first night at the gate\""}));
        CHECK(session.closed());
        // No session is open, so the save's next run needs an opening; this run plays nothing more.
        CHECK(session.needs_opening());
        CHECK_EQ(integer_of(session.store(), "chronicle.main", "night"), 2);
        CHECK_EQ(model.requests().size(), before + 3);  // the summary call and the thinker's two
        if (model.requests().size() != before + 3) return;
        const Request& r4 = model.requests()[before + 1];
        CHECK_EQ(line_of(r4), kClosingLine + "\n\nThe engine ran action.dawn as the session closes: " +
                                  R"({"ok":true,"result":{"night":2},"rolls":[]})");
        CHECK_EQ(section_of(fresh_of(r4), "## Made since the session began"),
                 std::string("- person.doorman: the doorman\n\n"));
        CHECK_EQ(section_of(fresh_of(r4), "## The story so far"), kSummary + "\n");
        CHECK(contains(only_text(model.narrator.requests().back().messages[0]), "Player: none (the session closes)"));

        // Closed: nothing more is played in this run.
        CHECK_EQ(ERROR_FROM(std::logic_error, session.play_turn(kWren, "Wait!")),
                 std::string("the session is closed: no turn can be played after it"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.open()),
                 std::string("the session is closed: it cannot be opened again in this run"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.close()), std::string("the session is closed already"));
        CHECK_EQ(session.latest_turn(), 4);
    }
    const Lines first_log = log_lines(dir.path());

    // The next session: the save continued needs an opening, turn 5.
    Scripted again;
    Session session = Session::resume(game, again.roles(), dir.path(), opts);
    CHECK(session.needs_opening());
    CHECK(!session.closed());
    CHECK_EQ(session.latest_turn(), 4);
    CHECK_EQ(session.summary(), kSummary);
    push_narration(again, "The second night begins at the stage door.");
    SessionRecorder opening;
    const TurnResult opened = session.open(opening.listener());
    CHECK_EQ(opened.turn, 5);
    CHECK_EQ(session.summary(), std::string());
    // action.wake's dice, 4 and 1, raise both.
    CHECK_LINES(opening.lines, (Lines{"opening 5", "action action.wake", "op adjust character.wren.hunger = 4",
                                      "op adjust character.ash.hunger = 2"}));
    CHECK_LINES(briefs_marked(log_lines_from(dir.path(), first_log.size())),
                (Lines{opening_line(5), R"({"t":"summary","folded":4,"text":""})",
                       action_line("action.wake", "{}", R"({"risen":["character.wren","character.ash"]})"),
                       R"({"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[4]})",
                       R"({"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[1]})",
                       R"({"t":"op","op":"adjust","entity":"character.wren","value":"hunger","arg":1})",
                       R"({"t":"op","op":"adjust","entity":"character.ash","value":"hunger","arg":1})", kUsage,
                       kBriefMark, kNarratorUsage, narration_line("The second night begins at the stage door.")}));
    CHECK_EQ(again.requests().size(), std::size_t{1});
    if (again.requests().size() != 1) return;
    const Request r5 = again.requests()[0];  // a copy: the next turn adds to requests()
    // The window starts empty: the newest message is the only one.
    CHECK_EQ(r5.messages.size(), std::size_t{1});
    CHECK_EQ(line_of(r5), kOpeningLine + "\n\nThe engine ran action.wake as the session opens: " +
                              R"({"ok":true,"result":{"risen":["character.wren","character.ash"]},"rolls":[)"
                              R"({"sides":10,"tag":"rouse","dice":[4]},{"sides":10,"tag":"rouse","dice":[1]}]})");
    // The index is the store as the second session began: the record and the doorman are in it.
    CHECK(contains(r5.system, "- session_record.night_one: The first night at the gate\n"));
    CHECK(contains(r5.system, "- person.doorman: the doorman\n"));
    CHECK(!contains(model.requests()[0].system, "person.doorman"));
    const std::string fresh = fresh_of(r5);
    CHECK_EQ(section_of(fresh, "## Made since the session began"), std::string("(Nothing yet.)\n\n"));
    CHECK_EQ(section_of(fresh, "## The story so far"),
             std::string("(Nothing yet: every earlier turn follows in full.)\n\n"));
    CHECK(contains(section_of(fresh, "## The last session's record"),
                   "### session_record.night_one\n"));
    CHECK(contains(section_of(fresh, "## The last session's record"), "The first night at the gate"));

    // Turn 6, Ash's, in the second session, with the opening in its window.
    push_narration(again, "The doorman watches you wait.");
    CHECK_EQ(session.play_turn(kAsh, "I wait again.").turn, 6);
    CHECK_EQ(again.requests().back().messages.size(), std::size_t{3});
    CHECK(contains(render(again.requests().back()), "user text: " + kOpeningLine + "\n"));

    // For the report: the two openings' requests to the thinker.
    std::cout << "==== The first session's opening (turn 1): the request to the thinker ====\n"
              << first_opening << "==== The next session's opening (turn 5): the request to the thinker ====\n"
              << render(r5) << "==== end ====\n";
}

}  // namespace

int main() {
    run("opened_and_closed", opened_and_closed);
    return test_result();
}
