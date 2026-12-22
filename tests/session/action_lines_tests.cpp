// The line an action leaves in the save (BRIEF-S7-08, test 1; design section 9, D-111), over
// tests/session/fixtures/gate and, for a session's own actions, tests/game/fixtures/sessions, with seed
// 7, whose first ten-sided dice are 4, 9, 4 and 1. A run of an action that rolls and changes a value: its
// line, with the arguments the model gave and what the script returned, then its rolls, then its
// operations. One whose script fails after a roll: its line, with the reason, then its rolls, and no
// operation. A call refused before any script ran: no line. An opening's and a closing's actions: as the
// Storyteller's, with no arguments. And the words of an odd script, which a save could not hold as they
// are. After each, a session continued from the save, from its latest snapshot and again with the turn
// played over from its log, equals one that never stopped.
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace {

using namespace sessions_test;

const std::string kGuard = "character.guard";
const std::string kFeedArgs = R"({"character":"character.marcus","amount":1})";
const std::string kRitualArgs = R"({"character":"character.marcus"})";

std::string die_line(int face, const std::string& tag) {
    return R"({"t":"roll","count":1,"sides":10,"tag":")" + tag + R"(","dice":[)" + std::to_string(face) + "]}";
}

std::string hunger_line(const std::string& id, int by) {
    return R"({"t":"op","op":"adjust","entity":")" + id + R"(","value":"hunger","arg":)" + std::to_string(by) + "}";
}

// What a session leaves for the comparison of a continued run with one that never stopped.
struct End {
    std::string digest;
    std::string result;  // the next turn's Rouse check: the dice drawn after the turn
    std::string request;
    std::int64_t tokens = 0;
    friend bool operator==(const End&, const End&) = default;
};

// One more turn, by `player`, in which `character` rouses the blood.
End next_turn(Session& session, Scripted& model, const std::string& player, const std::string& character) {
    model.push(ask({call("next", "action.rouse", R"({"character":")" + character + R"("})")}));
    push_narration(model, "The night goes on.");
    const TurnResult t = session.play_turn(player, "I wait.");
    CHECK_EQ(t.call_results.size(), std::size_t{1});
    CHECK(!t.call_results.empty() && contains(t.call_results[0], R"("ok":true)"));
    return End{session.store().digest(), t.call_results.empty() ? "" : t.call_results[0],
               render(model.requests().back()), session.tokens_total()};
}

// Copies the save in `from`, which a session has open, to a new directory `to`: every file but the lock,
// which Windows lets no one else read while it is held.
void copy_save(const fs::path& from, const fs::path& to) {
    fs::create_directories(to);
    for (const fs::directory_entry& e : fs::directory_iterator(from)) {
        if (e.path().filename() != "lock") fs::copy_file(e.path(), to / e.path().filename());
    }
}

// Plays `turn` on a new session saved under `name`, checks its lines with `check`, and then the next turn
// three times: on that session, on one continued from its save, and on one continued from the save as a
// crash before the turn's snapshot would have left it, whose turn is played over from the log alone.
void played_and_continued(const Game& game, const std::string& name, const std::string& player,
                          const std::string& character, const std::function<void(Session&, Scripted&)>& turn,
                          const std::function<void(const Lines&)>& check) {
    TempDir tmp("action_lines_" + name);
    const fs::path dir = tmp / "save";
    const fs::path copy = tmp / "copy";
    const fs::path crashed = tmp / "crashed";
    End whole;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir);
        const std::string start = read_bytes(dir / "snapshot.json");
        turn(session, model);
        check(log_lines(dir));
        copy_save(dir, copy);
        copy_save(dir, crashed);
        write_bytes(crashed / "snapshot.json", start);
        fs::remove(crashed / "snapshot_before.json");
        whole = next_turn(session, model, player, character);
    }
    for (const fs::path& save : {copy, crashed}) {
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), save);
        const End end = next_turn(resumed, model, player, character);
        CHECK_EQ(end.digest, whole.digest);
        CHECK_EQ(end.result, whole.result);
        CHECK_EQ(end.request, whole.request);
        CHECK_EQ(end.tokens, whole.tokens);
        // The log goes on from the same lines, so the two logs are the same to the last line.
        CHECK_LINES(log_lines(save), log_lines(dir));
    }
}

// Feeding: one die for how the hunt went, then Marcus's Hunger falls from 2 to 1.
void an_action_that_rolls_and_changes() {
    played_and_continued(
        load_game("gate"), "applied", kGuard, "character.marcus",
        [](Session& session, Scripted& model) {
            model.push(ask({call("c1", "action.feed", kFeedArgs)}));
            push_narration(model, "Marcus feeds.");
            const TurnResult t = session.play_turn(kGuard, "I look away.");
            CHECK(t.call_results == Lines{R"({"ok":true,"result":{"hunger":1,"hunt":4},)"
                                          R"("rolls":[{"sides":10,"tag":"hunt","dice":[4]}]})"});
        },
        [](const Lines& log) {
            CHECK_LINES(briefs_marked(log),
                        (Lines{player_line(1, kGuard, "I look away."), kUsage,
                               action_line("action.feed", kFeedArgs, R"({"hunger":1,"hunt":4})"),
                               die_line(4, "hunt"), hunger_line("character.marcus", -1), kUsage, kBriefMark,
                               kNarratorUsage, narration_line("Marcus feeds.")}));
        });
}

// The ritual rolls two dice and raises Hunger, then fails: its reason, its dice, and no operation.
void an_action_whose_script_fails() {
    played_and_continued(
        load_game("gate"), "failed", kGuard, "character.marcus",
        [](Session& session, Scripted& model) {
            model.push(ask({call("c1", "action.ritual", kRitualArgs), call("c2", "action.feed", kFeedArgs)}));
            push_narration(model, "The ritual gutters out.");
            const TurnResult t = session.play_turn(kGuard, "I watch.");
            CHECK_EQ(t.applied_calls, 1);
            CHECK_EQ(t.rejected_calls, 1);
        },
        [](const Lines& log) {
            CHECK_LINES(briefs_marked(log),
                        (Lines{player_line(1, kGuard, "I watch."), kUsage,
                               failed_action_line("action.ritual", kRitualArgs,
                                                  "rules/actions/ritual.lua:6: the ritual is broken"),
                               R"({"t":"roll","count":2,"sides":10,"tag":"ritual","dice":[4,9]})",
                               action_line("action.feed", kFeedArgs, R"({"hunger":1,"hunt":4})"),
                               die_line(4, "hunt"), hunger_line("character.marcus", -1), kUsage, kBriefMark,
                               kNarratorUsage, narration_line("The ritual gutters out.")}));
        });
}

// Calls refused before a script ran: an argument out of range, one missing, one that names nothing, and
// an action there is none of. And a built-in tool's, which is no action. None leaves an action line.
void a_call_refused() {
    played_and_continued(
        load_game("gate"), "refused", kGuard, "character.marcus",
        [](Session& session, Scripted& model) {
            model.push(ask({call("c1", "action.feed", R"({"character":"character.marcus","amount":9})"),
                            call("c2", "action.feed", R"({"character":"character.marcus"})"),
                            call("c3", "action.rouse", R"({"character":"character.nobody"})")}));
            model.push(ask({call("c4", "engine.set_value", set_args("character.marcus", "attitude", "1"))}));
            push_narration(model, "Nothing comes of it.");
            const TurnResult t = session.play_turn(kGuard, "I wait to see.");
            CHECK_EQ(t.applied_calls, 1);
            CHECK_EQ(t.rejected_calls, 3);
        },
        [](const Lines& log) {
            CHECK_LINES(briefs_marked(log),
                        (Lines{player_line(1, kGuard, "I wait to see."), kUsage, kUsage,
                               R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})",
                               kUsage, kBriefMark, kNarratorUsage, narration_line("Nothing comes of it.")}));
        });
}

// A session's opening action, with no arguments, straight after the opening line; and its closing one,
// whose run rolls nothing.
void a_sessions_own_actions() {
    const Game game = sessions_game();
    const Lines opening = {opening_line(1), action_line("action.wake", "{}", R"({"risen":["character.wren"]})"),
                           die_line(4, "rouse"), die_line(9, "rouse"), hunger_line(kWren, 1), kUsage, kBriefMark,
                           kNarratorUsage, narration_line("The two of you wake.")};
    played_and_continued(
        game, "opening", kWren, kWren,
        [](Session& session, Scripted& model) {
            push_narration(model, "The two of you wake.");
            session.open();
        },
        [&](const Lines& log) { CHECK_LINES(briefs_marked(log), opening); });

    TempDir tmp("action_lines_closing");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSessionSeed), {}, dir);
        push_narration(model, "The two of you wake.");
        session.open();
        push_narration(model, "Dawn comes.");
        session.close();
    }
    CHECK_LINES(briefs_marked(log_lines_from(dir, opening.size())),
                (Lines{closing_line(2), action_line("action.dawn", "{}", R"({"night":2})"),
                       R"({"t":"op","op":"adjust","entity":"chronicle.main","value":"night","arg":1})", kUsage,
                       kBriefMark, kNarratorUsage, narration_line("Dawn comes.")}));
    Scripted model;
    const Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(integer_of(resumed.store(), "chronicle.main", "night"), 2);
    CHECK(resumed.needs_opening());
}

// An opening action whose script fails after a roll: its line holds the reason, and the turn goes on.
void an_opening_action_that_fails() {
    Game game = sessions_game();
    game.scripts[game.actions.at("action.wake").script] =
        "function run()\n"
        "  engine.roll(1, 10, \"rouse\")\n"
        "  engine.adjust(\"character.wren\", \"hunger\", 1)\n"
        "  error(\"the sun is still up\")\n"
        "end\n";
    played_and_continued(
        game, "opening_failed", kWren, kWren,
        [](Session& session, Scripted& model) {
            push_narration(model, "The two of you wake late.");
            session.open();
        },
        [](const Lines& log) {
            CHECK_LINES(briefs_marked(log),
                        (Lines{opening_line(1),
                               failed_action_line("action.wake", "{}", "rules/actions/wake.lua:4: the sun is still up"),
                               die_line(4, "rouse"), kUsage, kBriefMark, kNarratorUsage,
                               narration_line("The two of you wake late.")}));
        });
}

// What a script may do that a save could not hold as it is: raise an error with no text, which an action
// line would take for a run that succeeded, or one that is not valid UTF-8. And a script that returns
// nothing leaves null.
void odd_scripts() {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"error(\"\", 0)", failed_action_line("action.ritual", kRitualArgs, "the script gave no reason")},
        {"error(\"half \\xC3\", 0)", failed_action_line("action.ritual", kRitualArgs, "half \xEF\xBF\xBD")},
        {"return", action_line("action.ritual", kRitualArgs, "null")},
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        Game game = load_game("gate");
        game.scripts[game.actions.at("action.ritual").script] =
            "function run(character)\n  engine.roll(1, 10, \"ritual\")\n  " + cases[i].first + "\nend\n";
        played_and_continued(
            game, "odd_" + std::to_string(i), kGuard, "character.marcus",
            [](Session& session, Scripted& model) {
                model.push(ask({call("c1", "action.ritual", kRitualArgs)}));
                push_narration(model, "It is over.");
                session.play_turn(kGuard, "I watch.");
            },
            [&](const Lines& log) {
                CHECK_LINES(briefs_marked(log),
                            (Lines{player_line(1, kGuard, "I watch."), kUsage, cases[i].second,
                                   die_line(4, "ritual"), kUsage, kBriefMark, kNarratorUsage,
                                   narration_line("It is over.")}));
            });
    }
}

}  // namespace

int main() {
    run("an_action_that_rolls_and_changes", an_action_that_rolls_and_changes);
    run("an_action_whose_script_fails", an_action_whose_script_fails);
    run("a_call_refused", a_call_refused);
    run("a_sessions_own_actions", a_sessions_own_actions);
    run("an_opening_action_that_fails", an_opening_action_that_fails);
    run("odd_scripts", odd_scripts);
    return test_result();
}
