// The latest turn rewritten (BRIEF-S6-14, test 2), on tests/session/fixtures/made (a copy of
// tests/game/fixtures/made), saved with a seed, and again with a dice list. Wren's turn checks her
// Charisma + Persuasion against difficulty 2, makes person.ilse and has her learn fact.marcus_debt,
// whose text her player then sees through her knows. Wren corrects it: the replay checks against
// difficulty 4 with the same dice, makes no one and teaches nothing, so person.ilse is gone, the fact
// is no longer seen by Wren's player, and ilse can be made again. The save holds the replaced and
// correction lines and the replay's; snapshot_before.json is unchanged and snapshot.json holds the
// replay's end. The same turn is rewritten twice, the second replay making ilse again; a session
// continued from the save equals one that never stopped, in store, dice, window, summary and tokens.
// The rewritten turn's log lines are printed, for the report.
#include <cstddef>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "made.hpp"
#include "engine/game.hpp"

namespace {

using namespace made_test;

const std::string kLine = "I tell Marcus the Prince is expecting me.";
const std::string kNarration = "Marcus hears Wren out, and lets slip whom he serves.";
const std::string kNote = "Marcus is wary tonight: that should have been hard, difficulty 4, and he says nothing.";
const std::string kReplayNarration = "Marcus hears Wren out, and does not move from the door.";
const std::string kNote2 = "Not that hard: difficulty 3, and the ferryman's widow is there.";
const std::string kReplay2Narration = "Marcus hears Wren out; behind him, a woman waits by the water.";

std::string check_args(const std::string& character, int difficulty) {
    return R"({"character":")" + character + R"(","pool":["attribute.charisma","skill.persuasion"],"difficulty":)" +
           std::to_string(difficulty) + "}";
}

// The part of an action's result from its rolls on: the dice it rolled.
std::string rolls_of(const std::string& result) {
    const std::size_t at = result.find(R"("rolls":)");
    CHECK(at != std::string::npos);
    return at == std::string::npos ? "" : result.substr(at);
}

bool wren_sees_the_debt(const Game& game, const Store& store) {
    const Entity* fact = store.find("fact.marcus_debt");
    CHECK(fact != nullptr);
    if (fact == nullptr) return false;
    const std::vector<std::string> viewers = viewers_of_value(game, store, *fact, "text");
    for (const std::string& v : viewers) {
        if (v == kWren) return true;
    }
    return false;
}

// The original turn 1: the check against 2, ilse made, the fact learned, narrated.
void push_original(Scripted& model) {
    model.push(ask({call("c1", "action.check", check_args(kWren, 2)),
                    call("c2", "engine.create", create_args("person", "ilse", kIlseValues)),
                    call("c3", "action.learn", R"({"character":"character.wren","fact":"fact.marcus_debt"})")}));
    push_narration(model, kNarration);
}

// The first replay: the check against 4, narrated.
void push_replay(Scripted& model) {
    model.push(ask({call("r1", "action.check", check_args(kWren, 4))}));
    push_narration(model, kReplayNarration);
}

// The second replay: the check against 3, and ilse made again.
void push_replay2(Scripted& model) {
    model.push(ask({call("s1", "action.check", check_args(kWren, 3)),
                    call("s2", "engine.create", create_args("person", "ilse", kIlseValues))}));
    push_narration(model, kReplay2Narration);
}

// Turn 2, Ash's: a check of his own, so the dice after the rewrites show.
void push_turn2(Scripted& model) {
    model.push(ask({call("a1", "action.check", check_args(kAsh, 2))}));
    push_narration(model, "Ash talks the doorman round.");
}

const std::string kTurn2 = "I try my luck with the doorman.";

std::string correction_line(const std::string& note) {
    return R"({"t":"correction","turn":1,"by":"character.wren","note":)" + json_text(note) + R"(,"rewrite":true})";
}

// What a session leaves for the comparison of a continued run with one that never stopped.
struct End {
    std::string digest;
    std::string last_request;  // the thinker's last request, rendered: the window and the fresh part
    std::string turn2_result;  // Ash's check: the dice drawn after the rewrites
    std::string summary;
    std::int64_t tokens = 0;
};

void rewritten_with_a_seed() {
    TempDir dir("seeded");
    const Game game = made_game();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());

    push_original(model);
    const TurnResult original = session.play_turn(kWren, kLine);
    CHECK_EQ(original.turn, 1);
    CHECK_EQ(original.call_results.size(), std::size_t{3});
    if (original.call_results.size() != 3) return;
    CHECK(contains(original.call_results[0], R"("difficulty":2)"));
    CHECK(session.store().find("person.ilse") != nullptr);
    CHECK(wren_sees_the_debt(game, session.store()));
    const Lines played = log_lines(dir.path());
    const std::string before = read_bytes(dir / "snapshot_before.json");
    CHECK(!before.empty());
    CHECK_EQ(played.front(), player_line(1, kWren, kLine));

    // Wren corrects her turn: it is played again from just after its player line.
    push_replay(model);
    Recorder told;
    const CorrectionResult c = session.correct(kWren, 1, kNote, told.listener());
    CHECK(c.rewrite);
    CHECK(c.finished);
    CHECK_EQ(c.turn.turn, 1);
    CHECK_EQ(c.turn.narration, kReplayNarration);
    CHECK(c.turn.notices.empty());
    CHECK_EQ(session.latest_turn(), 1);
    CHECK_EQ(c.turn.call_results.size(), std::size_t{1});
    if (c.turn.call_results.size() != 1) return;
    // The same dice, against 4.
    CHECK(contains(c.turn.call_results[0], R"("difficulty":4)"));
    CHECK_EQ(rolls_of(c.turn.call_results[0]), rolls_of(original.call_results[0]));
    CHECK_LINES(told.lines, (Lines{"action action.check"}));
    // What the original turn made and taught is gone.
    CHECK(session.store().find("person.ilse") == nullptr);
    CHECK_EQ(display_of(session.store(), kWren, "knows"), std::string("[fact.prince]"));
    CHECK(!wren_sees_the_debt(game, session.store()));

    // The replay's request: the same window and line, and its fresh part ends with the correction.
    const Request& first = model.requests()[0];
    const Request& replay = model.requests()[2];
    CHECK_EQ(render_turns(replay), render_turns(first));
    CHECK(contains(fresh_of(replay), "\n## Told since the last turn\n- Turn 1: corrected by character.wren (the turn "
                                     "was played again): " + kNote + "\n\n## This turn is being played again\n"));

    // The save: the original turn, the replaced line, the correction and the replay, whose check has a
    // line of its own, with the new difficulty and what the same dice came to against it.
    const std::string& checked = c.turn.call_results[0];
    const std::string before_result = R"({"ok":true,"result":)";
    CHECK(starts_with(checked, before_result));
    const std::string replayed_check =
        action_line("action.check", check_args(kWren, 4),
                    checked.substr(before_result.size(), checked.find(R"(,"rolls":)") - before_result.size()));
    const Lines saved = log_lines(dir.path());
    CHECK_EQ(saved.size(), played.size() + 2 + 8);
    CHECK_LINES(Lines(saved.begin(), saved.begin() + static_cast<std::ptrdiff_t>(played.size())), played);
    CHECK_LINES(briefs_marked(log_lines_from(dir.path(), played.size())),
                (Lines{R"({"t":"replaced","turn":1,"from":1})", correction_line(kNote), kUsage,
                       replayed_check,
                       saved[3], saved[4],  // the same two rolls, of normal and Hunger dice
                       kUsage, kBriefMark, kNarratorUsage, narration_line(kReplayNarration)}));
    CHECK(starts_with(saved[2], R"({"t":"action","name":"action.check",)"));
    CHECK(starts_with(saved[3], R"({"t":"roll",)"));
    CHECK(starts_with(saved[4], R"({"t":"roll",)"));
    // snapshot_before.json still holds the turn's start; snapshot.json holds the replay's end.
    CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);
    const LoadedSave loaded = load_save(dir.path());
    CHECK_EQ(loaded.snapshot.log_position, saved.size());
    CHECK_EQ(loaded.snapshot.entities.size(), session.store().ids().size());
    for (const std::string& id : session.store().ids()) {
        const auto it = loaded.snapshot.entities.find(id);
        CHECK(it != loaded.snapshot.entities.end() && it->second == *session.store().find(id));
    }
    CHECK(loaded.snapshot.entities.find("person.ilse") == loaded.snapshot.entities.end());

    std::cout << "==== The rewritten turn's log lines, as saved (turn 1, then its rewrite) ====\n"
              << joined_lines(saved) << "==== end ====\n";

    // The same turn rewritten again, from the same place: ilse can be made again.
    push_replay2(model);
    const std::size_t lines_before = saved.size();
    const CorrectionResult c2 = session.correct(kWren, 1, kNote2);
    CHECK(c2.rewrite);
    CHECK(c2.finished);
    CHECK_EQ(c2.turn.call_results.size(), std::size_t{2});
    if (c2.turn.call_results.size() != 2) return;
    CHECK_EQ(rolls_of(c2.turn.call_results[0]), rolls_of(original.call_results[0]));
    CHECK(contains(c2.turn.call_results[1], R"("ok":true)"));
    CHECK(session.store().find("person.ilse") != nullptr);
    CHECK(!wren_sees_the_debt(game, session.store()));
    const Lines twice = log_lines_from(dir.path(), lines_before);
    CHECK_EQ(twice.size(), std::size_t{2 + 9});
    if (twice.size() != 11) return;
    CHECK_EQ(twice[0], std::string(R"({"t":"replaced","turn":1,"from":1})"));
    CHECK_EQ(twice[1], correction_line(kNote2));
    CHECK_EQ(twice[6], kIlseLine);
    // The second replay is told of this correction alone: the first was played in the turn it replaced.
    const std::string fresh2 = fresh_of(model.requests()[4]);
    CHECK(contains(fresh2, "- Turn 1: corrected by character.wren (the turn was played again): " + kNote2 + "\n"));
    CHECK(!contains(fresh2, kNote + "\n"));
    CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);
}

// Plays the turn, the two rewrites and Ash's turn, continuing the session from its save at `stop`
// (0: never; 1: after the original turn; 2: after the first rewrite; 3: after the second).
End played_with_a_stop(int stop, const std::string& name) {
    TempDir dir(name);
    const Game game = made_game();
    Scripted model;
    std::optional<Session> session;
    session.emplace(game, model.roles(), Dice::seeded(kSeed), SessionOptions{}, dir.path());
    const auto stop_here = [&](int at) {
        if (stop != at) return;
        session.reset();
        session.emplace(Session::resume(game, model.roles(), dir.path()));
    };
    push_original(model);
    session->play_turn(kWren, kLine);
    stop_here(1);
    push_replay(model);
    CHECK(session->correct(kWren, 1, kNote).finished);
    stop_here(2);
    push_replay2(model);
    CHECK(session->correct(kWren, 1, kNote2).finished);
    stop_here(3);
    push_turn2(model);
    const TurnResult t2 = session->play_turn(kAsh, kTurn2);
    CHECK_EQ(t2.turn, 2);
    End end;
    end.digest = session->store().digest();
    end.last_request = render(model.requests().back());
    end.turn2_result = t2.call_results.empty() ? "" : t2.call_results[0];
    end.summary = session->summary();
    end.tokens = session->tokens_used();
    return end;
}

void resumed_equals_never_stopped() {
    const End whole = played_with_a_stop(0, "whole");
    CHECK(!whole.turn2_result.empty());
    CHECK(contains(whole.last_request, kReplay2Narration));
    CHECK(!contains(whole.last_request, kNarration));
    CHECK(!contains(whole.last_request, kReplayNarration));
    for (int stop = 1; stop <= 3; ++stop) {
        const End split = played_with_a_stop(stop, "split" + std::to_string(stop));
        CHECK_EQ(split.digest, whole.digest);
        CHECK_EQ(split.last_request, whole.last_request);
        CHECK_EQ(split.turn2_result, whole.turn2_result);
        CHECK_EQ(split.summary, whole.summary);
        CHECK_EQ(split.tokens, whole.tokens);
    }
}

// Tokens: every call is counted, the replaced turn's and the replays' alike, in memory and after a resume.
void tokens_counted() {
    TempDir dir("tokens");
    const Game game = made_game();
    Scripted model;
    std::int64_t total = 0;
    {
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir.path());
        Response r = ask({call("c1", "action.check", check_args(kWren, 2))});
        r.input_tokens = 100;
        r.output_tokens = 10;
        model.push(std::move(r));
        push_narration(model, kNarration, 120, 12);
        session.play_turn(kWren, kLine);
        CHECK_EQ(session.tokens_used(), 242);
        Response again = ask({call("r1", "action.check", check_args(kWren, 4))});
        again.input_tokens = 200;
        again.output_tokens = 20;
        model.push(std::move(again));
        push_narration(model, kReplayNarration, 220, 22);
        CHECK(session.correct(kWren, 1, kNote).finished);
        CHECK_EQ(session.tokens_used(), 242 + 462);
        total = session.tokens_used();
    }
    Scripted again;
    const Session resumed = Session::resume(game, again.roles(), dir.path());
    CHECK_EQ(resumed.tokens_used(), total);
}

// With a dice list: the replay draws the same dice from the list, and the next turn the ones after them.
void rewritten_with_a_dice_list() {
    const Game game = made_game();
    Scripted model;
    // Wren rolls 3 normal and 2 Hunger dice; Ash 2 normal and 1 Hunger die.
    Session session(game, model.roles(), Dice::from_list({7, 8, 3, 9, 1, 6, 2, 5}));
    push_original(model);
    const TurnResult original = session.play_turn(kWren, kLine);
    CHECK_EQ(original.call_results.size(), std::size_t{3});
    if (original.call_results.empty()) return;
    CHECK(contains(original.call_results[0], R"("normal":[7,8,3])"));
    CHECK(contains(original.call_results[0], R"("passed":true)"));

    push_replay(model);
    const CorrectionResult c = session.correct(kWren, 1, kNote);
    CHECK(c.finished);
    CHECK_EQ(c.turn.call_results.size(), std::size_t{1});
    if (c.turn.call_results.empty()) return;
    CHECK_EQ(rolls_of(c.turn.call_results[0]), rolls_of(original.call_results[0]));
    CHECK(contains(c.turn.call_results[0], R"("passed":false)"));  // three successes against 4
    CHECK(session.store().find("person.ilse") == nullptr);
    CHECK(!wren_sees_the_debt(game, session.store()));

    push_replay2(model);
    const CorrectionResult c2 = session.correct(kWren, 1, kNote2);
    CHECK(c2.finished);
    CHECK(!c2.turn.call_results.empty() &&
          rolls_of(c2.turn.call_results[0]) == rolls_of(original.call_results[0]));

    push_turn2(model);
    const TurnResult t2 = session.play_turn(kAsh, kTurn2);
    CHECK_EQ(t2.call_results.size(), std::size_t{1});
    if (t2.call_results.empty()) return;
    CHECK(contains(t2.call_results[0], R"("normal":[6,2])"));
    CHECK(contains(t2.call_results[0], R"("hunger":[5])"));
}

}  // namespace

int main() {
    run("rewritten_with_a_seed", rewritten_with_a_seed);
    run("resumed_equals_never_stopped", resumed_equals_never_stopped);
    run("tokens_counted", tokens_counted);
    run("rewritten_with_a_dice_list", rewritten_with_a_dice_list);
    return test_result();
}
