// Saving a session and resuming it (BRIEF-S1-08): a resumed session continues exactly as one that
// never stopped, and a save that cannot be used is refused with a SaveError.
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"

using namespace session_test;

namespace {

constexpr std::uint64_t kSeed = 2026;
const std::string kMarcus = R"("character":"character.marcus")";
const std::string kGuard = "character.guard";  // the gate fixture's one player character

// What the player says in each of the five turns.
const std::vector<std::string> kInputs = {
    "I approach the gate.", "I ask to be let in.", "I slip away to feed.", "I come back.", "I insist.",
};

// The model's replies for turn `n` (1 to 5). Hunger starts at 2 and only a Rouse check raises it,
// so feeding 1 never fails, whatever the dice.
void push_turn(Scripted& model, int n) {
    const std::string check = R"(,"pool":["attribute.charisma","skill.persuasion"],"difficulty":2})";
    switch (n) {
        case 1:
            model.push(ask({call("t1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."));
            model.push(narrate("The Beast stirs."));
            model.narrator.push(say("Marcus calls on the blood.\n\nThe Beast stirs."));  // the narration as it was
            break;
        case 2:
            model.push(ask({call("t2", "action.check", "{" + kMarcus + check)}));
            push_narration(model, "The guard hesitates.");
            break;
        case 3:
            model.push(ask({call("t3a", "engine.set_value",
                                 R"({"entity":"character.marcus","value":"attitude","to":"1"})"),
                            call("t3b", "action.feed", "{" + kMarcus + R"(,"amount":1})")}));
            push_narration(model, "Marcus feeds in the shadows.");
            break;
        case 4:
            model.push(ask({call("t4", "action.rouse", "{" + kMarcus + "}")}, "The blood answers."));
            model.push(narrate("Hunger gnaws."));
            model.narrator.push(say("The blood answers.\n\nHunger gnaws."));
            break;
        case 5:
            model.push(ask({call("t5a", "action.check", "{" + kMarcus + check),
                            call("t5b", "engine.set_value", R"({"entity":"scene.gate","value":"mood","to":"tense"})")}));
            push_narration(model, "The gate opens.");
            break;
    }
}

// Plays turns `from` to `to` (1-based) and returns their results.
std::vector<TurnResult> play(Session& session, Scripted& model, int from, int to) {
    std::vector<TurnResult> out;
    for (int n = from; n <= to; ++n) {
        push_turn(model, n);
        out.push_back(session.play_turn(kGuard, kInputs[static_cast<std::size_t>(n - 1)]));
    }
    return out;
}

struct Run {
    std::string digest;
    std::string last_request;
    std::vector<TurnResult> turns;  // the last two
};

// Five turns with no stop, saved into `dir`.
Run uninterrupted(const Game& game, const fs::path& dir) {
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    std::vector<TurnResult> turns = play(session, model, 1, 5);
    Run run;
    run.digest = session.store().digest();
    run.last_request = render(model.requests().back());
    run.turns.assign(turns.begin() + 3, turns.end());
    return run;
}

void expect_same(const Run& a, const Run& b, const fs::path& dir_a, const fs::path& dir_b) {
    CHECK_EQ(b.digest, a.digest);
    CHECK_EQ(b.last_request, a.last_request);
    CHECK_EQ(read_bytes(dir_b / "log.jsonl"), read_bytes(dir_a / "log.jsonl"));
    CHECK_EQ(read_bytes(dir_b / "snapshot.json"), read_bytes(dir_a / "snapshot.json"));
    CHECK_EQ(read_bytes(dir_b / "header.json"), read_bytes(dir_a / "header.json"));
    CHECK_EQ(b.turns.size(), a.turns.size());
    for (std::size_t i = 0; i < a.turns.size() && i < b.turns.size(); ++i) {
        CHECK_EQ(b.turns[i].narration, a.turns[i].narration);
        CHECK(b.turns[i].call_results == a.turns[i].call_results);
    }
}

// ---- Save, stop and continue ----

void save_stop_and_continue() {
    const Game game = load_game("gate");
    TempDir tmp("save_stop_and_continue");
    const fs::path a = tmp / "a";
    const fs::path b = tmp / "b";
    const Run whole = uninterrupted(game, a);

    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, b);
        play(first, model, 1, 3);
    }  // the session is gone
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), b);
    CHECK_EQ(resumed.scene(), std::string("scene.gate"));
    Run split;
    split.turns = play(resumed, model, 4, 5);
    split.digest = resumed.store().digest();
    split.last_request = render(model.requests().back());
    expect_same(whole, split, a, b);

    // The comparison is not of empty things: the log holds every kind of record.
    const LoadedSave saved = load_save(b);
    std::size_t rolls = 0;
    std::size_t ops = 0;
    for (const LogRecord& r : saved.records) {
        rolls += r.type == RecordType::Roll ? 1 : 0;
        ops += r.type == RecordType::Op ? 1 : 0;
    }
    CHECK(rolls >= 6);  // two Rouse checks, a feed, and two checks of two rolls each
    CHECK(ops >= 3);    // two set_value calls and a feed
    CHECK_EQ(saved.snapshot.log_position, saved.records.size());  // a snapshot after every turn
    CHECK(whole.last_request.find("user text: I come back.") != std::string::npos);
}

void resume_replays_the_log_after_the_snapshot() {
    const Game game = load_game("gate");
    TempDir tmp("resume_replays");
    const fs::path a = tmp / "a";
    const fs::path c = tmp / "c";
    const Run whole = uninterrupted(game, a);

    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, c);
        const std::string initial = read_bytes(c / "snapshot.json");
        play(first, model, 1, 3);
        write_bytes(c / "snapshot.json", initial);  // as if no snapshot had been written since,
        fs::remove(c / "snapshot_before.json");     // so none kept before it either (BRIEF-S6-09)
    }
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), c);  // replays three turns' operations and dice
    Run split;
    split.turns = play(resumed, model, 4, 5);
    split.digest = resumed.store().digest();
    split.last_request = render(model.requests().back());
    expect_same(whole, split, a, c);
}

void resume_after_a_turn_cut_off() {
    const Game game = load_game("gate");
    TempDir tmp("turn_cut_off");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        play(first, model, 1, 1);
    }
    // A crash after the Player record of a second turn, and in the middle of a third line.
    std::string log = read_bytes(dir / "log.jsonl");
    const std::size_t lines = lines_of(log).size();
    write_bytes(dir / "log.jsonl",
                log + "{\"t\":\"player\",\"turn\":2,\"player\":\"character.guard\",\"text\":\"I wait.\"}\n"
                      "{\"t\":\"pla");

    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    push_narration(model, "Time passes.");
    resumed.play_turn(kGuard, "I look around.");
    CHECK_EQ(render_turns(model.requests().back()),
             std::string("user text: I approach the gate.\n"
                         "assistant text: Marcus calls on the blood.\n\nThe Beast stirs.\n"
                         "user text: I wait.\n"
                         "assistant text: (no narration)\n"
                         "user text: I look around.\n"));
    // The partial line was cut off before the new turn was appended: the cut-off turn's Player
    // record, then the new turn's Player, Usage, Brief, the narrator's Usage and Narration.
    const LoadedSave saved = load_save(dir);
    CHECK_EQ(saved.records.size(), lines + 6);
    CHECK(saved.records.back().type == RecordType::Narration && saved.records.back().text == "Time passes.");
}

// ---- Saves that cannot be used ----

// A save of one turn of turn 1 (a Rouse check), with the snapshot put back to the start so that
// resume replays the turn. Returns the log's lines.
std::vector<std::string> save_one_rouse(const Game& game, const fs::path& dir) {
    Scripted model;
    Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    const std::string initial = read_bytes(dir / "snapshot.json");
    play(first, model, 1, 1);
    write_bytes(dir / "snapshot.json", initial);
    return lines_of(read_bytes(dir / "log.jsonl"));
}

std::string joined_lines(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& line : lines) out += line + "\n";
    return out;
}

void changed_experience() {
    const Game game = load_game("gate");
    TempDir tmp("changed_experience");
    const fs::path dir = tmp / "save";
    save_one_rouse(game, dir);
    Game changed = game;
    changed.content_hash = "ffffffffffffffff";
    Scripted model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(changed, model.roles(), dir)),
             "the experience has changed since this save was made (save " + game.content_hash +
                 ", experience ffffffffffffffff); 'mythosline carry' makes a new save from it");
}

void roll_that_no_longer_matches() {
    const Game game = load_game("gate");
    TempDir tmp("roll_mismatch");
    const fs::path dir = tmp / "save";
    std::vector<std::string> lines = save_one_rouse(game, dir);
    CHECK(lines.size() >= 5);
    if (lines.size() < 5) return;
    // Line 4, after the Player record, the first call's Usage record and the Action record, is the
    // Rouse check's roll:
    // {"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[N]}
    const std::string prefix = R"({"t":"roll","count":1,"sides":10,"tag":"rouse","dice":[)";
    CHECK_EQ(lines[3].substr(0, prefix.size()), prefix);
    const std::string die = lines[3].substr(prefix.size(), lines[3].size() - prefix.size() - 2);
    const std::string other = std::to_string(std::stoi(die) % 10 + 1);
    lines[3] = prefix + other + "]}";
    write_bytes(dir / "log.jsonl", joined_lines(lines));
    Scripted model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             "the save does not replay: log line 4: re-rolling 1d10 gives [" + die + "], but the log has [" + other +
                 "]");

    lines[3] = R"({"t":"roll","count":101,"sides":10,"tag":"rouse","dice":[1]})";
    write_bytes(dir / "log.jsonl", joined_lines(lines));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save does not replay: log line 4: dice count 101 is outside 0..100"));
}

void operation_that_no_longer_applies() {
    const Game game = load_game("gate");
    TempDir tmp("op_mismatch");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        const std::string initial = read_bytes(dir / "snapshot.json");
        model.push(ask({call("c1", "engine.set_value", R"({"entity":"character.marcus","value":"attitude","to":"1"})")}));
        push_narration(model, "He warms to you.");
        first.play_turn(kGuard, "I smile.");
        write_bytes(dir / "snapshot.json", initial);
    }
    std::vector<std::string> lines = lines_of(read_bytes(dir / "log.jsonl"));
    CHECK(lines.size() == 7);  // Player, Usage, Op, Usage, Brief, the narrator's Usage, Narration
    if (lines.size() != 7) return;
    CHECK_EQ(lines[2], std::string(R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})"));
    lines[2] = replaced(lines[2], "\"arg\":1", "\"arg\":7");
    write_bytes(dir / "log.jsonl", joined_lines(lines));
    Scripted model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save does not replay: log line 3: character.marcus.attitude: 7 is above the maximum 3"));
}

void narration_with_no_player_input() {
    const Game game = load_game("gate");
    TempDir tmp("lone_narration");
    const fs::path dir = tmp / "save";
    const std::vector<std::string> lines = save_one_rouse(game, dir);
    write_bytes(dir / "log.jsonl", joined_lines(lines) + "{\"t\":\"narration\",\"text\":\"Again.\"}\n");
    Scripted model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             "the save does not replay: log line " + std::to_string(lines.size() + 1) +
                 ": a narration with no player input before it");
}

void dice_state_that_cannot_be_used() {
    const Game game = load_game("gate");
    TempDir tmp("even_inc");
    const fs::path dir = tmp / "save";
    save_one_rouse(game, dir);
    const std::string snapshot = read_bytes(dir / "snapshot.json");
    const std::string key = "\"inc\":\"";
    const std::size_t at = snapshot.find(key);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    const std::string inc = snapshot.substr(at, key.size() + 16);
    write_bytes(dir / "snapshot.json", replaced(snapshot, inc, key + "0000000000000002"));
    Scripted model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save's dice state cannot be used: dice state inc 0000000000000002 is even; a PCG32 "
                         "stream's inc is always odd"));
}

void snapshot_that_cannot_be_used() {
    const Game game = load_game("gate");
    TempDir tmp("bad_snapshot");
    const fs::path dir = tmp / "save";
    save_one_rouse(game, dir);
    const std::string snapshot = read_bytes(dir / "snapshot.json");
    Scripted model;

    write_bytes(dir / "snapshot.json", replaced(snapshot, "\"hunger\": 2", "\"hunger\": 9"));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save's snapshot cannot be used: entity 'character.marcus': hunger: 9 is above the "
                         "maximum 5"));

    write_bytes(dir / "snapshot.json", replaced(snapshot, "\"spotlight\": {\"ref\":\"character.marcus\"}",
                                                "\"spotlight\": {\"ref\":\"character.nobody\"}"));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save's snapshot cannot be used: entity 'scene.gate': spotlight: unknown reference "
                         "'character.nobody'"));

    write_bytes(dir / "snapshot.json", snapshot);
    const std::string header = read_bytes(dir / "header.json");
    write_bytes(dir / "header.json", replaced(header, "\"scene.gate\"", "\"scene.nowhere\""));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save's start scene 'scene.nowhere' is not a scene in this experience"));
}

void save_that_cannot_be_read() {
    const Game game = load_game("gate");
    TempDir tmp("no_save");
    Scripted model;
    CHECK_STARTS(ERROR_FROM(SaveError, Session::resume(game, model.roles(), tmp / "missing")), "header.json: cannot read ");
}

// A save made before stage four is refused by its format (BRIEF-S4-04), before its content hash is
// compared, so a format-1 save of a changed experience still names its format.
void save_of_format_1() {
    const Game game = load_game("gate");
    TempDir tmp("format_1");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        play(first, model, 1, 1);
    }
    const std::string header = read_bytes(dir / "header.json");
    const std::string old = replaced(header, "\"format\":4", "\"format\":1");
    const std::string expected =
        "header.json: save format 1 was made before stage four; this engine reads only format 4";
    Scripted model;
    write_bytes(dir / "header.json", old);
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)), expected);
    write_bytes(dir / "header.json", replaced(old, game.content_hash, "ffffffffffffffff"));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)), expected);
}

// ---- What is saved ----

void a_dice_list_cannot_be_saved() {
    const Game game = load_game("gate");
    TempDir tmp("dice_list");
    Scripted model;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model.roles(), Dice::from_list({1}), {}, tmp / "save")),
             std::string("a session can be saved only with seeded dice, not a dice list"));
    CHECK(!fs::exists(tmp / "save"));
}

void what_a_turn_writes() {
    const Game game = load_game("gate");
    TempDir tmp("what_a_turn_writes");
    const fs::path dir = tmp / "save";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    const LoadedSave start = load_save(dir);
    CHECK_EQ(start.header.experience, std::string("Elysium Gate"));
    CHECK_EQ(start.header.content_hash, game.content_hash);
    CHECK_EQ(start.header.start_scene, std::string("scene.gate"));
    CHECK_EQ(start.snapshot.log_position, std::size_t{0});
    CHECK(start.snapshot.rng == Dice::seeded(kSeed).rng_state());
    CHECK_EQ(start.snapshot.entities.size(), game.entities.size());
    CHECK(start.records.empty());

    model.push(ask({call("c1", "action.ritual", "{" + kMarcus + "}"),
                    call("c2", "engine.set_value", R"({"entity":"scene.gate","value":"lit","to":false})")},
                   "The circle is drawn."));
    model.push(narrate("It fails."));
    model.narrator.push(say("The circle is drawn.\n\nIt fails."));
    session.play_turn(kGuard, "I begin the ritual.");
    const std::vector<std::string> lines = lines_of(read_bytes(dir / "log.jsonl"));
    CHECK_EQ(lines.size(), std::size_t{9});
    if (lines.size() != 9) return;
    CHECK_EQ(lines[0],
             std::string(R"({"t":"player","turn":1,"player":"character.guard","text":"I begin the ritual."})"));
    // Each call's Usage record comes before the records of its tool calls (BRIEF-S2-05).
    CHECK_EQ(lines[1], usage_line("turn", 0, 0));
    // The failed ritual's line has the reason, and its dice follow it; its operation is not logged
    // (BRIEF-S7-08).
    CHECK_STARTS(lines[2], R"({"t":"action","name":"action.ritual","args":{"character":"character.marcus"},"error":")");
    CHECK(lines[2].find("the ritual is broken") != std::string::npos);
    CHECK_STARTS(lines[3], R"({"t":"roll","count":2,"sides":10,"tag":"ritual","dice":[)");
    CHECK_EQ(lines[4], std::string(R"({"t":"op","op":"set","entity":"scene.gate","value":"lit","arg":false})"));
    CHECK_EQ(lines[5], usage_line("turn", 0, 0));
    // Then the Brief record, with the thinker's text, the narrator's Usage record and the Narration
    // record (BRIEF-S6-10).
    CHECK_STARTS(lines[6], R"({"t":"brief","text":"Scene: scene.gate)");
    const std::string brief_end = R"(\n\nBeat:\nIt fails.\n","thinker":"The circle is drawn."})";
    CHECK_EQ(lines[6].substr(lines[6].size() > brief_end.size() ? lines[6].size() - brief_end.size() : 0), brief_end);
    CHECK_EQ(lines[7], usage_line("narrator", 0, 0));
    CHECK_EQ(lines[8], std::string(R"({"t":"narration","text":"The circle is drawn.\n\nIt fails."})"));
    const LoadedSave after = load_save(dir);
    CHECK_EQ(after.snapshot.log_position, std::size_t{9});
}

// The turn is put back (BRIEF-S7-09): the save says so, and the next turn, whatever it is, takes its
// number and never hears of it.
void a_turn_the_model_never_answered() {
    const Game game = load_game("gate");
    TempDir tmp("never_answered");
    const fs::path dir = tmp / "save";
    {
        Scripted model;  // no replies
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        session.play_turn(kGuard, "Hello?");
    }
    CHECK_EQ(read_bytes(dir / "log.jsonl"),
             std::string("{\"t\":\"player\",\"turn\":1,\"player\":\"character.guard\",\"text\":\"Hello?\"}\n"
                         "{\"t\":\"put_back\",\"turn\":1,\"from\":0,\"reason\":\"scripted replies exhausted\"}\n"));
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    push_narration(model, "Yes?");
    CHECK_EQ(resumed.play_turn(kGuard, "Is anyone there?").turn, 1);
    CHECK_EQ(render_turns(model.requests().back()), std::string("user text: Is anyone there?\n"));
}

void text_that_is_not_utf8_is_never_logged() {
    const Game game = load_game("gate");
    TempDir tmp("utf8");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        CHECK_EQ(ERROR_FROM(std::invalid_argument, session.play_turn(kGuard, "caf\xe9")),
                 std::string("the player's input is not valid UTF-8 (byte 4)"));
        CHECK_EQ(read_bytes(dir / "log.jsonl"), std::string());  // not even the Player record

        model.push(ask({call("c1", "action.nickname", R"({"character":"character.guard","name":"Ærin"})")}));
        model.push(narrate("caf\xC3\xA9 au lait"));
        model.narrator.push(say("caf\xe9 au lait"));  // the narrator's text is not valid UTF-8
        const TurnResult turn = session.play_turn(kGuard, "We trade names.");
        CHECK_EQ(turn.narration, std::string("caf\xEF\xBF\xBD au lait"));
        CHECK_EQ(turn.rejected_calls, 1);
    }
    const std::vector<std::string> lines = lines_of(read_bytes(dir / "log.jsonl"));
    // Player, Usage, Action, Roll, Usage, Brief, the narrator's Usage, Narration: no Op record for the
    // nickname that was not kept.
    CHECK_EQ(lines.size(), std::size_t{8});
    if (lines.size() != 8) return;
    CHECK_EQ(lines[2], failed_action_line("action.nickname", R"({"character":"character.guard","name":"Ærin"})",
                                          "character.guard.nickname: the script wrote text that is not valid UTF-8"));
    CHECK_STARTS(lines[3], "{\"t\":\"roll\",\"count\":1,\"sides\":10,\"tag\":\"\xEF\xBF\xBD\",\"dice\":[");
    CHECK_EQ(lines[7], std::string("{\"t\":\"narration\",\"text\":\"caf\xEF\xBF\xBD au lait\"}"));

    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(display_of(resumed.store(), "character.guard", "nickname"), std::string("\"\""));
    push_narration(model, "Oui.");
    resumed.play_turn(kGuard, "Again.");
    CHECK_EQ(only_text(model.requests().back().messages.at(1)), std::string("caf\xEF\xBF\xBD au lait"));
}

}  // namespace

int main() {
    run("save_stop_and_continue", save_stop_and_continue);
    run("resume_replays_the_log_after_the_snapshot", resume_replays_the_log_after_the_snapshot);
    run("resume_after_a_turn_cut_off", resume_after_a_turn_cut_off);
    run("changed_experience", changed_experience);
    run("roll_that_no_longer_matches", roll_that_no_longer_matches);
    run("operation_that_no_longer_applies", operation_that_no_longer_applies);
    run("narration_with_no_player_input", narration_with_no_player_input);
    run("dice_state_that_cannot_be_used", dice_state_that_cannot_be_used);
    run("snapshot_that_cannot_be_used", snapshot_that_cannot_be_used);
    run("save_that_cannot_be_read", save_that_cannot_be_read);
    run("save_of_format_1", save_of_format_1);
    run("a_dice_list_cannot_be_saved", a_dice_list_cannot_be_saved);
    run("what_a_turn_writes", what_a_turn_writes);
    run("a_turn_the_model_never_answered", a_turn_the_model_never_answered);
    run("text_that_is_not_utf8_is_never_logged", text_that_is_not_utf8_is_never_logged);
    return test_result();
}
