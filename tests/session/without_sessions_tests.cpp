// An experience with no [session] (BRIEF-S6-13, test 3): examples/v5_coterie. It needs no opening, and
// open() throws; its turns play as before. close() plays nothing and writes nothing: it returns a
// TurnResult whose turn is 0, tells the listener of a closing with no turn, and leaves the session
// closed, so that play_turn, open and close then throw. A save continued after it needs no opening.
#include <stdexcept>
#include <string>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

void no_sessions() {
    TempDir dir("coterie");
    const Game game = example_game("v5_coterie");
    CHECK(!game.session.has_value());
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());
        CHECK(!session.needs_opening());
        CHECK_EQ(ERROR_FROM(std::logic_error, session.open()),
                 std::string("this experience has no [session], so no session opens"));
        push_narration(model, "The gate stays shut.");
        CHECK_EQ(session.play_turn(kWren, "I wait.").turn, 1);
        const Lines before = log_lines(dir.path());

        SessionRecorder told;
        const TurnResult closed = session.close(told.listener());
        CHECK_EQ(closed.turn, 0);
        CHECK_EQ(closed.narration, std::string());
        CHECK(closed.notices.empty());
        CHECK_EQ(closed.model_calls, 0);
        CHECK_LINES(told.lines, (Lines{"closing none"}));
        CHECK_LINES(log_lines(dir.path()), before);  // nothing written
        CHECK_EQ(model.requests().size(), std::size_t{1});
        CHECK(session.closed());
        CHECK(!session.needs_opening());
        CHECK_EQ(session.latest_turn(), 1);

        CHECK_EQ(ERROR_FROM(std::logic_error, session.play_turn(kAsh, "Wait!")),
                 std::string("the session is closed: no turn can be played after it"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.close()),
                 std::string("the session is closed already"));
        CHECK_EQ(ERROR_FROM(std::logic_error, session.open()),
                 std::string("the session is closed: it cannot be opened again in this run"));
    }
    // The save goes on as before: no opening, the next turn numbered on.
    Scripted again;
    Session session = Session::resume(game, again.roles(), dir.path());
    CHECK(!session.needs_opening());
    CHECK(!session.closed());
    push_narration(again, "Marcus looks up.");
    CHECK_EQ(session.play_turn(kAsh, "I knock.").turn, 2);
}

}  // namespace

int main() {
    run("no_sessions", no_sessions);
    return test_result();
}
