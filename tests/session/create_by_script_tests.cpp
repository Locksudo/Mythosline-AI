// An entity made by an action's script (BRIEF-S6-04, test 3): the log holds the run's roll lines,
// then its operations in the order the script ran, the create among them; the listener is told of
// the action, then of the entity through on_create, then of each later operation through
// on_operation, never of the create through on_operation.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

using namespace made_test;

namespace {

const std::string kSwear = "rules/actions/swear.lua";

std::string swear_args(const std::string& name, const std::string& words) {
    return R"({"by":"character.wren","to":"character.marcus","name":")" + name + R"(","words":")" + words + R"("})";
}

// The fixture's own swear.lua: one create, no die and no later operation.
void the_fixture_s_swear() {
    const Game game = made_game();
    TempDir tmp("create_by_script");
    const fs::path dir = tmp / "save";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    model.push(ask({call("c1", "action.swear", swear_args("safe_passage", "I will see you through the gate."))}));
    push_narration(model, "Wren gives her word.");
    Recorder r;
    const TurnResult turn = session.play_turn(kWren, "I swear it.", r.listener());

    CHECK(turn.call_results ==
          std::vector<std::string>{R"({"ok":true,"result":{"promise":"promise.safe_passage"},"rolls":[]})"});
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_LINES(briefs_marked(log_lines(dir)),
                (Lines{player_line(1, kWren, "I swear it."), kUsage,
                       action_line("action.swear", swear_args("safe_passage", "I will see you through the gate."),
                                   R"({"promise":"promise.safe_passage"})"),
                       R"({"t":"op","op":"create","entity":"promise.safe_passage","kind":"promise","values":{)"
                       R"("faded":false,"owed_to":{"ref":"character.marcus"},"witnesses":[{"ref":"character.wren"}],)"
                       R"("words":"I will see you through the gate."}})",
                       kUsage, kBriefMark, kNarratorUsage, narration_line("Wren gives her word.")}));
    CHECK_LINES(r.lines, (Lines{"action action.swear",
                                "create promise.safe_passage (promise) faded=false owed_to=character.marcus "
                                "witnesses=[character.wren] words=\"I will see you through the gate.\""}));
    CHECK(session.store().find("promise.safe_passage") != nullptr);
}

// A script that changes another entity, rolls, makes a promise and then changes it: the action's line
// first, then every roll line, then each operation in the order the script ran it.
void operations_in_the_order_run() {
    Game game = made_game();
    game.scripts.at(kSwear) =
        "function run(by, to, name, words)\n"
        "  engine.set(\"chronicle.main\", \"night\", 2)\n"
        "  local die = engine.roll(1, 10, \"oath\")[1]\n"
        "  local promise = engine.create(\"promise\", name, { words = words, owed_to = to, witnesses = { by } })\n"
        "  engine.add(promise, \"witnesses\", to)\n"
        "  engine.set(promise, \"faded\", true)\n"
        "  return { promise = promise, die = die }\n"
        "end\n";
    TempDir tmp("create_by_script_order");
    const fs::path dir = tmp / "save";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    model.push(ask({call("c1", "action.swear", swear_args("oath", "Never again."))}));
    push_narration(model, "It is sworn.");
    Recorder r;
    const TurnResult turn = session.play_turn(kWren, "I swear.", r.listener());
    CHECK_EQ(turn.applied_calls, 1);

    const Lines lines = briefs_marked(log_lines(dir));
    CHECK_EQ(lines.size(), std::size_t{12});
    if (lines.size() != 12) return;
    CHECK_STARTS(lines[2], R"({"t":"action","name":"action.swear","args":)" + swear_args("oath", "Never again.") +
                               R"(,"result":{"die":)");
    CHECK_STARTS(lines[3], R"({"t":"roll","count":1,"sides":10,"tag":"oath","dice":[)");
    CHECK_LINES(Lines(lines.begin() + 4, lines.end()),
                (Lines{R"({"t":"op","op":"set","entity":"chronicle.main","value":"night","arg":2})",
                       R"({"t":"op","op":"create","entity":"promise.oath","kind":"promise","values":{"faded":false,)"
                       R"("owed_to":{"ref":"character.marcus"},"witnesses":[{"ref":"character.wren"}],)"
                       R"("words":"Never again."}})",
                       R"({"t":"op","op":"add","entity":"promise.oath","value":"witnesses",)"
                       R"("arg":{"ref":"character.marcus"}})",
                       R"({"t":"op","op":"set","entity":"promise.oath","value":"faded","arg":true})", kUsage,
                       kBriefMark, kNarratorUsage, narration_line("It is sworn.")}));
    // on_create has the values the promise was made with; the later operations, each value after it.
    CHECK_LINES(r.lines,
                (Lines{"action action.swear", "op set chronicle.main.night = 2",
                       "create promise.oath (promise) faded=false owed_to=character.marcus witnesses=[character.wren] "
                       "words=\"Never again.\"",
                       "op add promise.oath.witnesses = [character.wren, character.marcus]",
                       "op set promise.oath.faded = true"}));

    // A resume replays the lines to the same store.
    const std::string digest = session.store().digest();
    { const Session ended = std::move(session); }  // a save is open in one session at a time
    ScriptedBackend again;
    const Session resumed = Session::resume(game, again, dir);
    CHECK_EQ(resumed.store().digest(), digest);
}

// A script that makes an entity with text a save cannot hold fails, as any such write does: only
// its line, with the reason, and its dice are logged, and the listener is told nothing.
void text_that_is_not_utf8() {
    Game game = made_game();
    game.scripts.at(kSwear) =
        "function run(by, to, name, words)\n"
        "  engine.roll(1, 10, \"oath\")\n"
        "  engine.create(\"promise\", name, { words = string.sub(\"\xC3\xA9\", 1, 1), owed_to = to, witnesses = { by } })\n"
        "  return {}\n"
        "end\n";
    TempDir tmp("create_by_script_utf8");
    const fs::path dir = tmp / "save";
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    const std::string digest = session.store().digest();
    model.push(ask({call("c1", "action.swear", swear_args("cut", "Half."))}));
    push_narration(model, "The words will not come.");
    Recorder r;
    const TurnResult turn = session.play_turn(kWren, "I swear.", r.listener());
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.call_results.size(), std::size_t{1});
    if (!turn.call_results.empty()) {
        CHECK_STARTS(turn.call_results[0],
                     R"({"ok":false,"error":"promise.cut.words: the script wrote text that is not valid UTF-8",)");
    }
    CHECK_LINES(r.lines, Lines{});
    CHECK(session.store().find("promise.cut") == nullptr);
    CHECK_EQ(session.store().digest(), digest);
    const Lines lines = log_lines(dir);
    // Player, Usage, Action, Roll, Usage, Brief, the narrator's Usage, Narration
    CHECK_EQ(lines.size(), std::size_t{8});
    if (lines.size() != 8) return;
    CHECK_EQ(lines[2], failed_action_line("action.swear", swear_args("cut", "Half."),
                                          "promise.cut.words: the script wrote text that is not valid UTF-8"));
    CHECK_STARTS(lines[3], R"({"t":"roll","count":1,"sides":10,"tag":"oath","dice":[)");
}

}  // namespace

int main() {
    run("the_fixture_s_swear", the_fixture_s_swear);
    run("operations_in_the_order_run", operations_in_the_order_run);
    run("text_that_is_not_utf8", text_that_is_not_utf8);
    return test_result();
}
