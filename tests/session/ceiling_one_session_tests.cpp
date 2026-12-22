// The ceiling on tokens counts one session (BRIEF-S7-08, test 3; design section 14, D-112), over
// tests/game/fixtures/sessions: nothing before the opening; every call from the opening on, a rewritten
// turn's and the rewrite's alike, across a stop and a resume; nothing again after a resume that follows a
// closing, so that a second session has the whole ceiling. A closing turn is played in full with the
// ceiling passed, its fold included, where an ordinary turn is not played at all, and the limit of model
// calls still ends it. In an experience with no [session], over tests/session/fixtures/made, the whole
// save is counted, as before.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";

SessionOptions options(std::int64_t ceiling, int context = 60000) {
    SessionOptions opts;
    opts.session_tokens = ceiling;
    opts.context_tokens = context;
    return opts;
}

// A turn that ended at once: no call of any role, the budget_spent notice, and no narration.
void check_not_played(const TurnResult& t, const Scripted& model) {
    CHECK(t.budget_spent);
    CHECK_EQ(t.model_calls, 0);
    CHECK(!t.summary_call);
    CHECK_EQ(t.narration, std::string());
    CHECK(t.notices == (std::vector<Notice>{Notice{NoticeKind::BudgetSpent, kBudgetSpent}}));
    CHECK(t.usage.empty());
    CHECK_EQ(model.calls(), std::size_t{0});
    CHECK_EQ(model.narrator.calls(), std::size_t{0});
}

// Two sessions of one save, each stopped and continued part way through.
void one_session_at_a_time() {
    TempDir tmp("ceiling_two_sessions");
    const fs::path dir = tmp / "save";
    const Game game = sessions_game();
    const SessionOptions opts = options(1000);
    Scripted model;
    std::optional<Session> session;
    session.emplace(game, model.roles(), Dice::seeded(kSessionSeed), opts, dir);
    const auto check_counts = [&](std::int64_t counted, std::int64_t total) {
        CHECK_EQ(session->tokens_used(), counted);
        CHECK_EQ(session->tokens_total(), total);
    };
    const auto stop_and_continue = [&] {
        session.reset();
        session.emplace(Session::resume(game, model.roles(), dir, opts));
    };

    // Nothing before the opening, on a new save or on one continued before its first turn.
    check_counts(0, 0);
    stop_and_continue();
    check_counts(0, 0);
    CHECK(session->needs_opening());

    push_narration(model, "The two of you wake.", 100, 10);
    session->open();
    check_counts(110, 110);
    push_narration(model, "No one answers.", 200, 20);
    session->play_turn(kWren, "I knock.");
    check_counts(330, 330);
    stop_and_continue();
    CHECK(!session->needs_opening());
    check_counts(330, 330);

    // A turn and its rewrite, both counted, and both still counted after a resume.
    push_narration(model, "The door stays shut.", 100, 10);
    session->play_turn(kAsh, "I try the handle.");
    push_narration(model, "The door opens a crack.", 100, 10);
    CHECK(session->correct(kAsh, 3, "It was never locked.").finished);
    check_counts(550, 550);
    stop_and_continue();
    check_counts(550, 550);

    // The closing is part of its session; what follows a closed session is a new count.
    push_narration(model, "Dawn comes.", 50, 5);
    session->close();
    check_counts(605, 605);
    stop_and_continue();
    CHECK(session->needs_opening());
    check_counts(0, 605);

    // The second session has the whole ceiling: 990 tokens of it are used, and no call is held back.
    push_narration(model, "The second night begins.", 500, 0);
    CHECK(session->open().notices.empty());
    check_counts(500, 1105);
    push_narration(model, "The third narration.", 490, 0);
    CHECK(session->play_turn(kWren, "I knock again.").notices.empty());
    check_counts(990, 1595);
    stop_and_continue();
    check_counts(990, 1595);

    // The opening rewritten, in a third session: its count began with its first playing, not its second.
    push_narration(model, "Dawn comes again.", 5, 0);
    session->close();
    stop_and_continue();
    push_narration(model, "The third night begins.", 40, 0);
    session->open();
    push_narration(model, "The third night begins in rain.", 30, 0);
    CHECK(session->correct(kWren, session->latest_turn(), "It is raining.").finished);
    check_counts(70, 1670);
    stop_and_continue();
    check_counts(70, 1670);
}

// Closed and continued in one run: the closing's own turn_end still shows the session it closed.
void after_a_closing_in_the_same_run() {
    const Game game = sessions_game();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed), options(1000));
    push_narration(model, "The two of you wake.", 100, 10);
    session.open();
    push_narration(model, "Dawn comes.", 50, 5);
    session.close();
    CHECK(session.closed());
    CHECK_EQ(session.tokens_used(), 165);
    CHECK_EQ(session.tokens_total(), 165);
}

// The ceiling is passed. An ordinary turn makes no call; the closing makes them all: its fold's, the
// thinker's, which makes the session's record, and the narrator's.
void a_closing_past_the_ceiling() {
    TempDir tmp("ceiling_closing");
    const fs::path dir = tmp / "save";
    const fs::path ordinary = tmp / "ordinary";
    const Game game = sessions_game();
    const SessionOptions opts = options(1200, 1000);
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), opts, dir);
        push_narration(model, "The two of you wake.");
        session.open();
        push_narration(model, "No one answers.");
        session.play_turn(kWren, "I knock.");
        // The thinker reports more than the context budget, so the next turn folds; the narrator's
        // tokens take the session past its ceiling.
        Response brief = narrate("The doorman watches.");
        brief.input_tokens = 1100;
        brief.output_tokens = 40;
        model.push(std::move(brief));
        Response narration = say("The doorman watches you wait.");
        narration.input_tokens = 100;
        model.narrator.push(std::move(narration));
        CHECK(session.play_turn(kAsh, "I wait.").notices.empty());
        CHECK_EQ(session.tokens_used(), 1240);
    }
    fs::copy(dir, ordinary);

    // An ordinary turn: no fold, no thinker, no narrator.
    {
        Scripted unused;
        Session session = Session::resume(game, unused.roles(), ordinary, opts);
        CHECK_EQ(session.tokens_used(), 1240);
        check_not_played(session.play_turn(kWren, "I knock once more."), unused);
        CHECK_EQ(session.tokens_used(), 1240);
    }

    // The closing turn, from the same place.
    Scripted closing;
    Session session = Session::resume(game, closing.roles(), dir, opts);
    Response story = say("They woke, and waited at the gate.");
    story.input_tokens = 300;
    closing.push(std::move(story));
    Response record = ask({call("c1", "engine.create", record_args("first_night", "The first night"))});
    record.input_tokens = 500;
    closing.push(std::move(record));
    push_narration(closing, "Dawn comes.", 600, 6);
    const TurnResult t = session.close();
    CHECK(!t.budget_spent);
    CHECK(t.notices.empty());
    CHECK_EQ(t.narration, std::string("Dawn comes."));
    CHECK(t.summary_call);
    CHECK_EQ(t.folded_turns, 1);
    CHECK_EQ(session.summary(), std::string("They woke, and waited at the gate."));
    CHECK(session.store().find("session_record.first_night") != nullptr);
    CHECK_EQ(closing.remaining(), std::size_t{0});
    CHECK_EQ(closing.narrator.remaining(), std::size_t{0});
    CHECK_EQ(session.tokens_used(), 1240 + 300 + 500 + 606);
    { const Session ended = std::move(session); }  // a save is open in one session at a time

    // And the session after it starts with nothing counted, its record made.
    Scripted next;
    Session second = Session::resume(game, next.roles(), dir, opts);
    CHECK_EQ(second.tokens_used(), 0);
    push_narration(next, "The second night begins.");
    CHECK(second.open().notices.empty());
    CHECK(contains(fresh_of(next.requests()[0]), "## The last session's record"));
}

// A closing whose thinker never hands over a brief ends at the limit of model calls, ceiling or none.
void a_closing_still_ends() {
    const Game game = sessions_game();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSessionSeed), options(10));
    push_narration(model, "The two of you wake.", 5, 5);
    CHECK(session.open().budget_spent);
    for (int n = 0; n < 9; ++n) {
        model.push(ask({call("c" + std::to_string(n), "engine.look", look_id(kWren))}));
    }
    const std::size_t before = model.calls();
    const TurnResult t = session.close();
    CHECK_EQ(model.calls() - before, std::size_t{8});
    CHECK_EQ(t.notices.size(), std::size_t{1});
    CHECK(!t.notices.empty() && t.notices[0].kind == NoticeKind::TooManyCalls);
    CHECK(!t.budget_spent);
}

// A front-end that plays a turn with no session open, which `mythosline` never does: no session is there
// for the ceiling to count, so the turn counts towards the save's total alone.
void a_turn_outside_any_session() {
    TempDir tmp("ceiling_outside");
    const fs::path dir = tmp / "save";
    const Game game = sessions_game();
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), options(1000), dir);
        push_narration(model, "No one answers.", 200, 20);
        session.play_turn(kWren, "I knock.");
        CHECK_EQ(session.tokens_used(), 0);
        CHECK_EQ(session.tokens_total(), 220);
    }
    const Session resumed = Session::resume(game, model.roles(), dir, options(1000));
    CHECK_EQ(resumed.tokens_used(), 0);
    CHECK_EQ(resumed.tokens_total(), 220);
}

// With no [session], the count is the whole save's, across resumes, and reaching the ceiling stops the
// turn, as before.
void with_no_sessions() {
    TempDir tmp("ceiling_no_sessions");
    const fs::path dir = tmp / "save";
    const Game game = made_game();
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), options(1000), dir);
        CHECK_EQ(session.tokens_used(), 0);
        push_narration(model, "Marcus nods.", 400, 40);
        session.play_turn(kWren, "I greet Marcus.");
        CHECK_EQ(session.tokens_used(), 440);
        CHECK_EQ(session.tokens_total(), 440);
    }
    {
        Scripted model;
        Session session = Session::resume(game, model.roles(), dir, options(1000));
        CHECK_EQ(session.tokens_used(), 440);
        push_narration(model, "Marcus waits.", 540, 20);
        const TurnResult t = session.play_turn(kAsh, "I say nothing.");
        CHECK(t.budget_spent);  // reached before the narrator's call
        CHECK_EQ(session.tokens_used(), 1000);
        CHECK_EQ(session.tokens_total(), 1000);
        // A close plays no turn here, and starts no new count.
        session.close();
        CHECK_EQ(session.tokens_used(), 1000);
    }
    Scripted model;
    Session session = Session::resume(game, model.roles(), dir, options(1000));
    CHECK_EQ(session.tokens_used(), 1000);
    check_not_played(session.play_turn(kWren, "I ask again."), model);
}

}  // namespace

int main() {
    run("one_session_at_a_time", one_session_at_a_time);
    run("after_a_closing_in_the_same_run", after_a_closing_in_the_same_run);
    run("a_closing_past_the_ceiling", a_closing_past_the_ceiling);
    run("a_closing_still_ends", a_closing_still_ends);
    run("a_turn_outside_any_session", a_turn_outside_any_session);
    run("with_no_sessions", with_no_sessions);
    return test_result();
}
