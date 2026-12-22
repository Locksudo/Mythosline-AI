// Which results the narrator is shown (BRIEF-S7-07, test 1; D-111), over tests/session/fixtures/made (a
// copy of tests/game/fixtures/made) with its two players, and again with Wren's alone. The brief's
// Results holds an action seen by everyone; one seen by its owner only when that owner is the one
// player's character; and none seen by the Storyteller only, one owned by a character no player plays,
// or, at a table of two, one player's own. Whatever the brief holds, the thinker gets the call's
// result, the save its rolls and the listener its action, and the brief says nothing of what was left
// out. The opening and the closing action follow the same rule, over tests/game/fixtures/sessions
// (read where it is), with action.wake and action.dawn made the Storyteller's alone in memory.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kLine = "I watch the door.";
const std::string kBeat = "Marcus keeps the door.";

// `game` with Wren's player alone: Ash is then a character no player plays, as Marcus is.
Game with_wren_alone(Game game) {
    game.players = {kWren};
    return game;
}

// The arguments of action.check, action.sense and action.spot, which take the same three.
std::string check_args(const std::string& character) {
    return R"({"character":")" + character + R"(","pool":["attribute.wits","skill.awareness"],"difficulty":2})";
}

// The brief's Results, heading included: the lines from the one that begins "Results" up to the blank
// line before the thinker's fields.
std::string results_of(const std::string& brief) {
    const std::size_t from = brief.find("\nResults");
    const std::size_t to = brief.find("\n\nBeat:\n");
    CHECK(from != std::string::npos && to != std::string::npos && from < to);
    if (from == std::string::npos || to == std::string::npos || to < from) return "";
    return brief.substr(from + 1, to - from);
}

// Keeps every applied action the listener is told of.
struct Actions {
    std::vector<AppliedAction> told;
    TurnListener listener() {
        TurnListener l;
        l.on_action = [this](const AppliedAction& a) { told.push_back(a); };
        return l;
    }
};

std::size_t rolls_in(const Lines& log) {
    std::size_t n = 0;
    for (const std::string& line : log) n += starts_with(line, R"({"t":"roll",)") ? 1 : 0;
    return n;
}

struct Case {
    std::string name;       // the case's save directory
    std::string action;
    std::string args;
    std::string owner;      // whose player the listener is told may see it
    std::size_t rolls;      // how many rolls the call logs
    bool shown_to_one;      // the brief holds the result when Wren's player plays alone
    bool shown_to_two;      // ... and when Ash's plays too
};

const std::vector<Case> kCases = {
    {"everyone", "action.check", check_args("character.marcus"), "", 2, true, true},
    // Wren plays in both games. Ash is another player's character at a table of two, and at a table of
    // one a character no player plays, as Marcus is at both.
    {"owner_wren", "action.sense", check_args(kWren), kWren, 2, true, false},
    {"owner_ash", "action.sense", check_args(kAsh), kAsh, 2, false, false},
    {"owner_marcus", "action.sense", check_args("character.marcus"), "character.marcus", 2, false, false},
    {"storyteller", "action.spot", check_args(kWren), "", 2, false, false},
    {"storyteller_no_dice", "action.learn", R"({"character":"character.wren","fact":"fact.marcus_debt"})", "", 0, false,
     false},
};

// Plays one turn of `game` whose thinker makes the case's call and then hands over a brief.
void check_case(const Game& game, const Case& c, bool shown) {
    TempDir dir(c.name + (game.players.size() == 1 ? "_one" : "_two"));
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());
    model.push(ask({call("c1", c.action, c.args)}));
    push_narration(model, kBeat);
    Actions actions;
    const TurnResult turn = session.play_turn(kWren, kLine, actions.listener());

    // The listener is told of the action, with whose it is, and the save holds its rolls.
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(actions.told.size(), std::size_t{1});
    if (actions.told.size() != 1) return;
    const AppliedAction& told = actions.told[0];
    CHECK_EQ(told.name, c.action);
    CHECK_EQ(told.owner, c.owner);
    CHECK(told.result_json.size() > 2);
    CHECK_EQ(rolls_in(log_lines(dir.path())), c.rolls);

    // The thinker is given the result, whoever may see it.
    CHECK_EQ(turn.call_results.size(), std::size_t{1});
    CHECK_EQ(model.requests().size(), std::size_t{2});
    if (turn.call_results.size() != 1 || model.requests().size() != 2) return;
    CHECK_STARTS(turn.call_results[0], R"({"ok":true,"result":)" + told.result_json);
    const std::vector<ToolResult> given = results_in(model.requests()[1].messages.back());
    CHECK_EQ(given.size(), std::size_t{1});
    if (!given.empty()) CHECK_EQ(given[0].content, turn.call_results[0]);

    // The brief holds it as the listener was told it, or reads as if the action had not been called;
    // and the brief is all the narrator is sent.
    CHECK_EQ(results_of(turn.brief), shown ? "Results:\n- " + c.action + ": " + told.result_json + "\n"
                                           : std::string("Results: none\n"));
    CHECK_EQ(model.narrator.requests().size(), std::size_t{1});
    if (model.narrator.requests().size() != 1) return;
    const Request& narrated = model.narrator.requests()[0];
    CHECK_EQ(only_text(narrated.messages[0]), turn.brief);
    CHECK_EQ(contains(render(narrated), c.action), shown);
    CHECK_EQ(contains(render(narrated), told.result_json), shown);
}

void each_audience() {
    const Game two = made_game();
    const Game one = with_wren_alone(two);
    CHECK_EQ(two.players.size(), std::size_t{2});
    for (const Case& c : kCases) {
        check_case(one, c, c.shown_to_one);
        check_case(two, c, c.shown_to_two);
    }
}

// Several actions in one turn, over two of the thinker's replies: Results keeps those every player may
// see, in the order they were applied, with the hidden ones among them left out.
void hidden_among_seen() {
    const Game two = made_game();
    const Game one = with_wren_alone(two);
    for (const Game* game : {&one, &two}) {
        Scripted model;
        Session session(*game, model.roles(), Dice::seeded(kSeed));
        model.push(ask({call("c1", "action.spot", check_args(kWren)), call("c2", "action.check", check_args(kWren)),
                        call("c3", "action.sense", check_args(kWren))}));
        model.push(ask({call("c4", "action.sense", check_args(kAsh)),
                        call("c5", "action.move", R"({"to":"scene.court"})")}));
        push_narration(model, kBeat);
        Actions actions;
        const TurnResult turn = session.play_turn(kWren, kLine, actions.listener());
        CHECK_EQ(actions.told.size(), std::size_t{5});
        if (actions.told.size() != 5) return;
        std::string expected = "Results:\n- action.check: " + actions.told[1].result_json + "\n";
        if (game == &one) expected += "- action.sense: " + actions.told[2].result_json + "\n";
        expected += "- action.move: {\"scene\":\"scene.court\"}\n";
        CHECK_EQ(results_of(turn.brief), expected);
    }
}

// The opening and the closing action, seen by every player or by none.
void opening_and_closing() {
    for (const bool alone : {true, false}) {
        for (const bool hidden : {false, true}) {
            Game game = alone ? with_wren_alone(sessions_game()) : sessions_game();
            if (hidden) {
                game.actions.at("action.wake").audience = Audience::Storyteller;
                game.actions.at("action.dawn").audience = Audience::Storyteller;
            }
            Scripted model;
            Session session(game, model.roles(), Dice::seeded(kSessionSeed));

            // Four opens Wren's Hunger; the thinker is told of it either way.
            Actions actions;
            push_narration(model, "The night begins.");
            const TurnResult opened = session.open(actions.listener());
            const std::string risen = R"({"risen":["character.wren"]})";
            CHECK_EQ(actions.told.size(), std::size_t{1});
            CHECK(contains(line_of(model.requests().back()),
                           "The engine ran action.wake as the session opens: {\"ok\":true,\"result\":" + risen));
            CHECK_EQ(results_of(opened.brief),
                     hidden ? std::string("Results: none\n") : "Results:\n- action.wake: " + risen + "\n");

            push_narration(model, "Dawn comes.");
            const TurnResult closed = session.close(actions.listener());
            CHECK_EQ(actions.told.size(), std::size_t{2});
            CHECK(contains(line_of(model.requests().back()),
                           R"(The engine ran action.dawn as the session closes: {"ok":true,"result":{"night":2})"));
            CHECK_EQ(results_of(closed.brief), std::string(hidden ? "Results: none\n"
                                                                  : "Results:\n- action.dawn: {\"night\":2}\n"));
            CHECK_EQ(contains(render(model.narrator.requests().front()), "action.wake"), !hidden);
            CHECK_EQ(contains(render(model.narrator.requests().back()), "action.dawn"), !hidden);
        }
    }
}

}  // namespace

int main() {
    run("each_audience", each_audience);
    run("hidden_among_seen", hidden_among_seen);
    run("opening_and_closing", opening_and_closing);
    return test_result();
}
