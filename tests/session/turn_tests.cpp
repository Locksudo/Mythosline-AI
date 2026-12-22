// The turn loop (BRIEF-S1-08): what the model is sent, how each tool call is checked, run and
// answered, and how each stop reason and limit ends a turn. No test here saves. From stage six
// (BRIEF-S6-10) a turn's last reply of the thinker hands over a brief through engine.narrate and the
// narrator's reply, from t.narrator, is the narration; t.model answers the thinker's calls.
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/script_host.hpp"
#include "engine/session.hpp"

using namespace session_test;

namespace {

const std::string kHowToAct =
    "You run the game, and a narrator writes what the players read. Anything the rules decide, ask the engine for "
    "with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or "
    "work around it. No player reads your own text. When the turn's other calls are done, call engine.narrate once, "
    "with the brief: the narrator sees the brief and nothing else, so give it everything the narration needs and "
    "nothing a player must not learn. The engine adds to the brief the result of each action that every player may "
    "see, and of no other: for a hidden one, write only what the players' characters would notice. Never write into "
    "the brief words, choices or feelings for a player's character beyond what their own player's line gives, nor a "
    "secret that the players' characters do not know. Write no rules brackets, asides or status block. Each turn begins with the cards of the current scene, of everyone and everything it names, and of "
    "every player character, written by the engine from the game's state, so they are exact: where the story so far "
    "disagrees with a card, the card is right. Everything else is one line of the index, or of the entities made "
    "since the session began: call engine.look with an entity's ID, or with words, to read its card. A look-up that "
    "finds nothing means only that nothing was found under those words, not that the thing does not exist. When a "
    "player corrects a turn, the engine tells you at the start of the next turn: put it right in the story and with "
    "ordinary calls; the dice already rolled stand.\n";

const std::string kMarcus = R"("character":"character.marcus")";
const std::string kGuard = "character.guard";  // the gate fixture's one player character

// The gate fixture's system text, from BRIEF-S6-06's choice 4 with the players section of
// BRIEF-S4-04: the same for the whole session. No schema names an index value, so each line of the
// index is an ID alone.
const std::string kGateSystem =
    "You are the Storyteller of a Vampire: The Masquerade chronicle.\n"
    "\n"
    "## How to act\n" +
    kHowToAct +
    "\n"
    "## The players\n"
    "One player plays character.guard.\n"
    "\n"
    "## The index\n"
    "- attribute.charisma\n"
    "- character.guard\n"
    "- character.marcus\n"
    "- scene.gate\n"
    "- skill.persuasion\n";

// The gate fixture's part sent fresh on the first turn (BRIEF-S6-06, choice 5): the scene's card,
// those of the two characters its cast names, each once (Marcus is its spotlight too, and the guard
// is the player character), each with its values in schema order; nothing made; no summary yet.
// Nothing is marked: every value is seen by the one player.
const std::string kGateFresh =
    "## Current scene: scene.gate\n"
    "\n"
    "## Present\n"
    "### scene.gate\n"
    "title = \"The Elysium Gate\"\n"
    "cast = [character.marcus, character.guard]\n"
    "lit = true\n"
    "mood = \"calm\"\n"
    "spotlight = character.marcus\n"
    "\n"
    "### character.marcus\n"
    "name = \"Marcus\"\n"
    "nickname = \"\"\n"
    "hunger = 2\n"
    "attribute.charisma = 3\n"
    "skill.persuasion = 2\n"
    "attitude = 0\n"
    "Cited by: scene.gate\n"
    "\n"
    "### character.guard\n"
    "name = \"Gate Guard\"\n"
    "nickname = \"\"\n"
    "hunger = 1\n"
    "attribute.charisma = 1\n"
    "skill.persuasion = 0\n"
    "attitude = 0\n"
    "Cited by: scene.gate\n"
    "\n"
    "## Made since the session began\n"
    "(Nothing yet.)\n"
    "\n"
    "## The story so far\n"
    "(Nothing yet: every earlier turn follows in full.)\n";

std::string rejection(const std::string& error) {
    return R"({"ok":false,"error":")" + error + R"("})";
}

// ---- A valid call, and what the model is sent ----

void valid_call_then_narration() {
    Table t("gate", Dice::from_list({3}));
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."));
    t.model.push(narrate("The Beast stirs."));
    t.narrator.push(say("Marcus calls on the blood.\n\nThe Beast stirs."));

    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK_EQ(turn.narration, std::string("Marcus calls on the blood.\n\nThe Beast stirs."));
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.rejected_calls, 0);
    CHECK_EQ(turn.model_calls, 2);
    const std::string result = R"({"ok":true,"result":{"die":3,"hunger":3},"rolls":[{"sides":10,"tag":"rouse","dice":[3]}]})";
    CHECK(turn.call_results == std::vector<std::string>{result});
    CHECK_EQ(integer_of(t.store(), "character.marcus", "hunger"), 3);  // the script raised it

    const std::vector<Request>& sent = t.model.requests();
    CHECK_EQ(sent.size(), std::size_t{2});
    if (sent.size() != 2) return;
    // The fresh part is built once for the turn: the second call still shows Marcus's Hunger as 2,
    // though it is now 3.
    CHECK_EQ(sent[0].system, kGateSystem);
    CHECK_EQ(sent[1].system, sent[0].system);
    CHECK_EQ(sent[0].max_tokens, 16000);
    CHECK_EQ(sent[0].messages.size(), std::size_t{1});
    CHECK_EQ(render(sent[0].messages[0]), "user text: " + kGateFresh + "\nuser text: I steady myself.\n");
    CHECK_EQ(render(sent[1].messages[0]), render(sent[0].messages[0]));

    CHECK_EQ(sent[1].messages.size(), std::size_t{3});
    if (sent[1].messages.size() != 3) return;
    CHECK_EQ(render(sent[1].messages[1]),
             "assistant text: Marcus calls on the blood.\nassistant call c1 action.rouse {" + kMarcus + "}\n");
    const std::vector<ToolResult> results = results_in(sent[1].messages[2]);
    CHECK(sent[1].messages[2].role == Role::User);
    CHECK_EQ(results.size(), std::size_t{1});
    if (results.size() != 1) return;
    CHECK_EQ(results[0].call_id, std::string("c1"));
    CHECK_EQ(results[0].content, result);
    CHECK(!results[0].is_error);
}

void tools_offered() {
    Table t("gate", Dice::from_list({}));
    t.model.push(narrate("Nothing happens."));
    t.narrator.push(say("Nothing happens."));
    t.s().play_turn(kGuard, "I wait.");
    const std::vector<ToolDef>& tools = t.model.requests().at(0).tools;
    std::vector<std::string> names;
    for (const ToolDef& tool : tools) names.push_back(tool.name);
    CHECK(names == (std::vector<std::string>{"action.check", "action.feed", "action.nickname", "action.ritual",
                                             "action.rouse", "engine.set_value", "engine.look", "engine.narrate"}));
    if (tools.size() != 8) return;

    CHECK_EQ(tools[0].description,
             std::string("Roll a V5 dice pool: the character's ratings in the named traits, against a difficulty."));
    std::vector<std::string> params;
    for (const ValueDecl& p : tools[0].params) params.push_back(p.name);
    CHECK(params == (std::vector<std::string>{"character", "difficulty", "pool"}));  // name order
    CHECK(tools[0].params[1].min == 1 && tools[0].params[1].max == 10);
    CHECK(tools[0].params[2].kind == ValueKind::List && tools[0].params[2].items == ValueKind::Reference);

    const ToolDef& set = tools[5];
    CHECK_EQ(set.description,
             std::string("Set a value that no rule decides, as you judge the story calls for, such as a character's "
                         "attitude. Give the entity's ID in 'entity', the value's name in 'value', and the new value "
                         "written out in 'to', such as 2, true or wary. The values you may set: character.attitude "
                         "(integer from -3 to 3), scene.lit (boolean), scene.mood (text), scene.spotlight "
                         "(reference)."));
    CHECK_EQ(set.params.size(), std::size_t{3});
    if (set.params.size() != 3) return;
    CHECK(set.params[0].name == "entity" && set.params[0].kind == ValueKind::Reference);
    CHECK(set.params[1].name == "value" && set.params[1].kind == ValueKind::Text);
    CHECK(set.params[2].name == "to" && set.params[2].kind == ValueKind::Text);
}

void earlier_turns_are_plain_text() {
    SessionOptions opts;
    opts.max_tokens = 512;
    Table t("gate", Dice::from_list({8}), opts);
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."));
    t.model.push(narrate("Nothing stirs."));
    t.narrator.push(say("Marcus calls on the blood.\n\nNothing stirs."));
    t.model.push(narrate("I will not."));
    t.narrator.push(say("I will not.", StopReason::Refused));  // turn 2: no narration
    t.model.push(narrate("The gate creaks."));
    t.narrator.push(say("The gate creaks."));
    t.s().play_turn(kGuard, "I steady myself.");
    t.s().play_turn(kGuard, "I wait.");
    t.s().play_turn(kGuard, "I knock.");

    const Request& last = t.model.requests().back();
    CHECK_EQ(last.max_tokens, 512);
    CHECK_EQ(render_turns(last), std::string("user text: I steady myself.\n"
                                   "assistant text: Marcus calls on the blood.\n\nNothing stirs.\n"
                                   "user text: I wait.\n"
                                   "assistant text: (no narration)\n"
                                   "user text: I knock.\n"));
    CHECK_EQ(t.s().scene(), std::string("scene.gate"));
}

void start_scene() {
    const Game game = load_game("gate");
    ScriptedBackend model;
    SessionOptions opts;
    opts.start_scene = "character.marcus";
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("the start scene 'character.marcus' is not a scene in this game"));
    opts.start_scene = "scene.nowhere";
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("the start scene 'scene.nowhere' is not a scene in this game"));
    opts.start_scene = "scene.gate";
    Session session(game, model, Dice::from_list({}), opts);
    CHECK_EQ(session.scene(), std::string("scene.gate"));
}

void options_that_cannot_work() {
    const Game game = load_game("gate");
    ScriptedBackend model;
    SessionOptions opts;
    opts.max_tokens = 0;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("max_tokens must be at least 1, not 0"));
    opts = {};
    opts.retry_limit = -1;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("retry_limit must be at least 0, not -1"));
    opts = {};
    opts.max_model_calls = 0;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("max_model_calls must be at least 1, not 0"));
}

// ---- Bad arguments: rejected, and state unchanged ----

// One call with `args` to `name`, which must be rejected with `error` before anything runs: the
// dice list is empty, so a run that rolled would throw.
void expect_rejected(const std::string& name, const std::string& args, const std::string& error, int line) {
    Table t("gate", Dice::from_list({}));
    t.model.push(ask({call("c1", name, args)}));
    t.model.push(narrate("The guard waits."));
    t.narrator.push(say("The guard waits."));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I talk to the guard.");
    if (turn.call_results != std::vector<std::string>{rejection(error)}) {
        std::cerr << "expect_rejected at line " << line << ": " << args << '\n';
    }
    CHECK(turn.call_results == std::vector<std::string>{rejection(error)});
    if (!turn.call_results.empty()) CHECK_EQ(turn.call_results[0], rejection(error));
    CHECK_EQ(t.store().digest(), before);
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.applied_calls, 0);
    CHECK_EQ(turn.narration, std::string("The guard waits."));
    const std::vector<ToolResult> results = results_in(t.model.requests().back().messages.back());
    CHECK(results.size() == 1 && results[0].is_error && results[0].call_id == "c1");
}

#define REJECTED(name, args, error) expect_rejected((name), (args), (error), __LINE__)

void missing_parameter() {
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"]})", "missing parameter 'difficulty'");
    REJECTED("action.check", "{}", "missing parameter 'character'");
}

void unknown_parameter() {
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"],"difficulty":2,"bonus":1})",
             "unknown parameter 'bonus'");
}

void wrong_type() {
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"],"difficulty":"two"})",
             "parameter 'difficulty': expected an integer");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"],"difficulty":2.0})",
             "parameter 'difficulty': expected an integer");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":"attribute.charisma","difficulty":2})",
             "parameter 'pool': expected a list");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma",3],"difficulty":2})",
             "parameter 'pool': element 2: expected a reference");
    REJECTED("action.check", R"({"character":true,"pool":[],"difficulty":2})",
             "parameter 'character': expected a reference");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":[],"difficulty":18446744073709551615})",
             "parameter 'difficulty': the integer 18446744073709551615 does not fit in 64 bits");
    REJECTED("action.nickname", "{" + kMarcus + R"(,"name":7})", "parameter 'name': expected a text");
}

void out_of_range() {
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"],"difficulty":0})",
             "parameter 'difficulty': 0 is below the minimum 1");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma"],"difficulty":11})",
             "parameter 'difficulty': 11 is above the maximum 10");
}

void unknown_reference() {
    REJECTED("action.check", R"({"character":"character.nobody","pool":["attribute.charisma"],"difficulty":2})",
             "parameter 'character': unknown reference 'character.nobody'");
    REJECTED("action.check", "{" + kMarcus + R"(,"pool":["attribute.charisma","attribute.wits"],"difficulty":2})",
             "parameter 'pool': element 2: unknown reference 'attribute.wits'");
}

void not_an_object_or_not_an_action() {
    REJECTED("action.check", "[1, 2]", "the arguments are not a JSON object");
    REJECTED("action.check", "{", "the arguments are not a JSON object");
    REJECTED("action.check", "", "the arguments are not a JSON object");
    REJECTED("action.check", R"({"difficulty":1e400})", "the arguments are not a JSON object");
    REJECTED("action.fly", "{}", "unknown action 'action.fly'");
}

// ---- Scripts that fail ----

void script_fails() {
    Table t("gate", Dice::from_list({7, 2}));
    t.model.push(ask({call("c1", "action.ritual", "{" + kMarcus + "}")}));
    t.model.push(narrate("The circle breaks."));
    t.narrator.push(say("The circle breaks."));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I begin the ritual.");
    // The script raised Hunger before failing; the change is not kept, but its dice are reported.
    CHECK(turn.call_results == std::vector<std::string>{
                                   R"({"ok":false,"error":"rules/actions/ritual.lua:6: the ritual is broken",)"
                                   R"("rolls":[{"sides":10,"tag":"ritual","dice":[7,2]}]})"});
    CHECK_EQ(t.store().digest(), before);
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.applied_calls, 0);
    const std::vector<ToolResult> results = results_in(t.model.requests().back().messages.back());
    CHECK(results.size() == 1 && results[0].is_error);
}

void schema_refuses_an_operation() {
    Table t("gate", Dice::from_list({8}));
    t.model.push(ask({call("c1", "action.feed", "{" + kMarcus + R"(,"amount":3})")}));
    t.model.push(narrate("He finds no one."));
    t.narrator.push(say("He finds no one."));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I hunt.");
    CHECK(turn.call_results ==
          std::vector<std::string>{R"({"ok":false,"error":"rules/actions/feed.lua:5: character.marcus.hunger: -1 )"
                                   R"(is below the minimum 0","rolls":[{"sides":10,"tag":"hunt","dice":[8]}]})"});
    CHECK_EQ(t.store().digest(), before);
    CHECK_EQ(turn.rejected_calls, 1);
}

void script_writes_text_that_is_not_utf8() {
    // "Ærin" starts with the two bytes C3 86, so the script keeps C3 alone.
    Table t("gate", Dice::from_list({6, 4}));
    t.model.push(ask({call("c1", "action.nickname", "{" + kMarcus + R"(,"name":"Marcus"})"),
                      call("c2", "action.nickname", R"({"character":"character.guard","name":"Ærin"})")}));
    t.model.push(narrate("Names are given."));
    t.narrator.push(say("Names are given."));
    const TurnResult turn = t.s().play_turn(kGuard, "We trade names.");
    CHECK_EQ(turn.call_results.size(), std::size_t{2});
    if (turn.call_results.size() != 2) return;
    CHECK_EQ(turn.call_results[0],
             std::string(R"({"ok":true,"result":{"impression":6},"rolls":[{"sides":10,"tag":"M","dice":[6]}]})"));
    // The roll's tag is half a character too: it is reported with U+FFFD in its place.
    CHECK_EQ(turn.call_results[1],
             std::string(R"({"ok":false,"error":"character.guard.nickname: the script wrote text that is not valid )"
                         R"(UTF-8","rolls":[{"sides":10,"tag":")"
                         "\xEF\xBF\xBD"
                         R"(","dice":[4]}]})"));
    CHECK_EQ(display_of(t.store(), "character.marcus", "nickname"), std::string("\"M.\""));
    CHECK_EQ(display_of(t.store(), "character.guard", "nickname"), std::string("\"\""));
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.rejected_calls, 1);
}

// ---- engine.set_value ----

std::string set_args(const std::string& entity, const std::string& value, const std::string& to) {
    return R"({"entity":")" + entity + R"(","value":")" + value + R"(","to":)" + to + "}";
}

void set_value_on_writable_values() {
    Table t("gate", Dice::from_list({}));
    t.model.push(ask({
        call("c1", "engine.set_value", set_args("character.marcus", "attitude", R"("2")")),
        call("c2", "engine.set_value", set_args("scene.gate", "lit", "false")),
        call("c3", "engine.set_value", set_args("scene.gate", "mood", R"("tense")")),
        call("c4", "engine.set_value", set_args("scene.gate", "spotlight", R"("character.guard")")),
        call("c5", "engine.set_value", set_args("character.guard", "attitude", "-1")),
        call("c6", "engine.set_value", set_args("character.marcus", "attitude", R"("-3")")),
        call("c7", "engine.set_value", set_args("scene.gate", "lit", R"("true")")),
    }));
    t.model.push(narrate("The mood shifts."));
    t.narrator.push(say("The mood shifts."));
    const TurnResult turn = t.s().play_turn(kGuard, "I glare at the guard.");
    CHECK(turn.call_results == std::vector<std::string>(7, R"({"ok":true})"));
    CHECK_EQ(turn.applied_calls, 7);
    CHECK_EQ(turn.rejected_calls, 0);
    CHECK_EQ(integer_of(t.store(), "character.marcus", "attitude"), -3);
    CHECK_EQ(integer_of(t.store(), "character.guard", "attitude"), -1);
    CHECK_EQ(display_of(t.store(), "scene.gate", "lit"), std::string("true"));
    CHECK_EQ(display_of(t.store(), "scene.gate", "mood"), std::string("\"tense\""));
    CHECK_EQ(display_of(t.store(), "scene.gate", "spotlight"), std::string("character.guard"));
}

void set_value_on_values_not_marked_writable() {
    REJECTED("engine.set_value", set_args("character.marcus", "hunger", R"("0")"),
             "'hunger' cannot be set by the Storyteller");
    REJECTED("engine.set_value", set_args("character.marcus", "wings", R"("2")"),
             "'wings' cannot be set by the Storyteller");
    REJECTED("engine.set_value", set_args("scene.gate", "cast", R"("character.marcus")"),
             "'cast' cannot be set by the Storyteller");
}

void set_value_of_the_wrong_kind() {
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", R"("friendly")"),
             "parameter 'to': expected an integer");
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", R"(" 2")"),
             "parameter 'to': expected an integer");
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", "2.5"),
             "parameter 'to': expected an integer");
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", "true"),
             "parameter 'to': expected an integer");
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", R"("99999999999999999999")"),
             "parameter 'to': the integer 99999999999999999999 does not fit in 64 bits");
    REJECTED("engine.set_value", set_args("scene.gate", "lit", R"("maybe")"), "parameter 'to': expected a boolean");
    REJECTED("engine.set_value", set_args("scene.gate", "lit", "1"), "parameter 'to': expected a boolean");
    REJECTED("engine.set_value", set_args("scene.gate", "mood", "3"), "parameter 'to': expected a text");
    REJECTED("engine.set_value", set_args("scene.gate", "spotlight", "[]"), "parameter 'to': expected a reference");
    // The kind fits, and the store refuses the value.
    REJECTED("engine.set_value", set_args("character.marcus", "attitude", R"("4")"),
             "character.marcus.attitude: 4 is above the maximum 3");
    REJECTED("engine.set_value", set_args("scene.gate", "spotlight", R"("character.nobody")"),
             "scene.gate.spotlight: unknown reference 'character.nobody'");
}

void set_value_arguments() {
    REJECTED("engine.set_value", set_args("character.nobody", "attitude", R"("1")"),
             "parameter 'entity': unknown reference 'character.nobody'");
    REJECTED("engine.set_value", R"({"entity":3,"value":"attitude","to":"1"})",
             "parameter 'entity': expected a reference");
    REJECTED("engine.set_value", R"({"entity":"character.marcus","value":["attitude"],"to":"1"})",
             "parameter 'value': expected a text");
    REJECTED("engine.set_value", R"({"entity":"character.marcus","value":"attitude"})", "missing parameter 'to'");
    REJECTED("engine.set_value", R"({"entity":"character.marcus","value":"attitude","to":"1","why":"x"})",
             "unknown parameter 'why'");
    REJECTED("engine.set_value", "[]", "the arguments are not a JSON object");
}

void set_value_on_a_list() {
    // build_game refuses `storyteller` on a list, so this game is changed by hand.
    Game game = load_game("gate");
    game.schema.kinds.at("scene").values.at("cast").storyteller = true;
    ScriptedBackend model;
    model.push(ask({call("c1", "engine.set_value", set_args("scene.gate", "cast", R"("character.marcus")"))}));
    model.push(narrate("Nothing changes."));
    ScriptedBackend narrator;
    narrator.push(say("Nothing changes."));
    Session session(game, roles(model, narrator), Dice::from_list({}));
    const TurnResult turn = session.play_turn(kGuard, "I wait.");
    CHECK(turn.call_results ==
          std::vector<std::string>{rejection("'cast' is a list and cannot be set by the Storyteller")});
    // A list is not offered as writable.
    const std::string& description = model.requests().at(0).tools.at(0).description;
    CHECK(description.find("scene.cast") == std::string::npos);
}

// ---- Stop reasons and limits ----

void retry_limit() {
    Table t("gate", Dice::from_list({}));  // the default limit: 3
    t.model.push(ask({call("c1", "action.fly", "{}"), call("c2", "action.fly", "{}")}, "One."));
    t.model.push(ask({call("c3", "action.fly", "{}")}, "Two."));  // 3 rejected: not yet over
    t.model.push(ask({call("c4", "action.fly", "{}")}, "Three."));
    t.model.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I fly.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::TooManyRejected,
                               "Too many of the Storyteller's requests were refused; the turn has ended."}}));
    CHECK_EQ(turn.rejected_calls, 4);
    CHECK_EQ(turn.model_calls, 3);
    CHECK_EQ(turn.call_results.size(), std::size_t{4});
    CHECK_EQ(turn.narration, std::string());  // no brief, so no narration (BRIEF-S6-10)
    CHECK_EQ(turn.thinker_text, std::string("One.\n\nTwo.\n\nThree."));
    CHECK_EQ(t.model.remaining(), std::size_t{1});
}

void retry_limit_counts_failed_scripts() {
    SessionOptions opts;
    opts.retry_limit = 0;
    Table t("gate", Dice::from_list({1, 1}), opts);
    t.model.push(ask({call("c1", "action.ritual", "{" + kMarcus + "}")}));
    t.model.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I begin the ritual.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::TooManyRejected,
                               "Too many of the Storyteller's requests were refused; the turn has ended."}}));
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.model_calls, 1);
}

void model_call_limit() {
    SessionOptions opts;
    opts.max_model_calls = 2;
    Table t("gate", Dice::from_list({7, 7}), opts);
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "One."));
    t.model.push(ask({call("c2", "action.rouse", "{" + kMarcus + "}")}, "Two."));
    t.model.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::TooManyCalls,
                               "The Storyteller made too many requests in one turn; the turn has ended."}}));
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(turn.applied_calls, 2);
    CHECK_EQ(turn.narration, std::string());  // no brief, so no narration (BRIEF-S6-10)
    CHECK_EQ(turn.thinker_text, std::string("One.\n\nTwo."));
    CHECK_EQ(t.model.remaining(), std::size_t{1});
}

void model_call_limit_reached_by_a_finished_turn() {
    // The last call allowed ends the turn itself, so the limit was never passed.
    SessionOptions opts;
    opts.max_model_calls = 2;
    Table t("gate", Dice::from_list({7}), opts);
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "One."));
    t.model.push(narrate("Two."));
    t.narrator.push(say("One.\n\nTwo."));
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.narration, std::string("One.\n\nTwo."));
    CHECK_EQ(t.model.remaining(), std::size_t{0});
}

void refused() {
    Table t("gate", Dice::from_list({}));
    t.model.push(narrate("I will not."));
    t.narrator.push(say("I will not.", StopReason::Refused));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I bite the guard.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::Refused, "The Storyteller could not continue this turn."}}));
    CHECK_EQ(turn.narration, std::string());
    CHECK_EQ(turn.model_calls, 1);
    CHECK_EQ(t.store().digest(), before);
}

void refused_after_a_call() {
    Table t("gate", Dice::from_list({3}));
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains."));
    t.model.push(narrate("No more."));
    t.narrator.push(say("No more.", StopReason::Refused));
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::Refused, "The Storyteller could not continue this turn."}}));
    // The narrator's refused reply is discarded, and the thinker's text is its own (BRIEF-S6-10).
    CHECK_EQ(turn.narration, std::string());
    CHECK_EQ(turn.thinker_text, std::string("Marcus strains."));
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(integer_of(t.store(), "character.marcus", "hunger"), 3);
}

void paused() {
    Table t("gate", Dice::from_list({}));
    Response pause;
    pause.content.emplace_back(TextBlock{"Let me think."});
    pause.content.emplace_back(OpaqueBlock{"anthropic", R"({"type":"thinking","thinking":"hm","signature":"abc"})"});
    pause.stop = StopReason::Paused;
    t.model.push(std::move(pause));
    t.model.push(narrate("The guard nods."));
    t.narrator.push(say("Let me think.\n\nThe guard nods."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.model_calls, 2);
    // A paused reply's text is the thinker's: the provider resumes without repeating it.
    CHECK_EQ(turn.narration, std::string("Let me think.\n\nThe guard nods."));
    CHECK_EQ(turn.thinker_text, std::string("Let me think."));
    const std::vector<Request>& sent = t.model.requests();
    CHECK_EQ(sent.size(), std::size_t{2});
    if (sent.size() != 2) return;
    CHECK_EQ(sent[1].system, sent[0].system);
    CHECK_EQ(sent[1].messages.size(), std::size_t{2});
    if (sent[1].messages.size() != 2) return;
    CHECK_EQ(render(sent[1].messages[1]),
             std::string("assistant text: Let me think.\n"
                         R"(assistant opaque anthropic {"type":"thinking","thinking":"hm","signature":"abc"})"
                         "\n"));
}

void tool_use_hands_back_opaque_blocks() {
    // Reasoning before the text and between two calls goes back unchanged and in place, and is
    // never narrated.
    Table t("gate", Dice::from_list({8, 9}));
    const std::string first = R"({"type":"thinking","thinking":"a rouse","signature":"s1"})";
    const std::string second = R"({"type":"redacted_thinking","data":"xyz"})";
    Response reply;
    reply.content.emplace_back(OpaqueBlock{"anthropic", first});
    reply.content.emplace_back(TextBlock{"Marcus calls on the blood."});
    reply.content.emplace_back(call("c1", "action.rouse", "{" + kMarcus + "}"));
    reply.content.emplace_back(OpaqueBlock{"anthropic", second});
    reply.content.emplace_back(call("c2", "action.rouse", "{" + kMarcus + "}"));
    reply.stop = StopReason::ToolUse;
    t.model.push(std::move(reply));
    t.model.push(narrate("The Beast stays quiet."));
    t.narrator.push(say("Marcus calls on the blood.\n\nThe Beast stays quiet."));
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK_EQ(turn.narration, std::string("Marcus calls on the blood.\n\nThe Beast stays quiet."));
    CHECK_EQ(turn.applied_calls, 2);
    const std::vector<Request>& sent = t.model.requests();
    CHECK_EQ(sent.size(), std::size_t{2});
    if (sent.size() != 2) return;
    CHECK_EQ(sent[1].messages.size(), std::size_t{3});
    if (sent[1].messages.size() != 3) return;
    const std::string handed_back = "assistant opaque anthropic " + first + "\n" +
                                    "assistant text: Marcus calls on the blood.\n" +
                                    "assistant call c1 action.rouse {" + kMarcus + "}\n" +
                                    "assistant opaque anthropic " + second + "\n" +
                                    "assistant call c2 action.rouse {" + kMarcus + "}\n";
    CHECK_EQ(render(sent[1].messages[1]), handed_back);
    const std::vector<ToolResult> results = results_in(sent[1].messages[2]);
    CHECK(results.size() == 2 && results[0].call_id == "c1" && results[1].call_id == "c2");
}

void max_tokens() {
    Table t("gate", Dice::from_list({}));  // a call that ran would need a die
    Response cut;
    cut.content.emplace_back(TextBlock{"The guard begins to"});
    cut.content.emplace_back(call("c1", "action.rouse", "{" + kMarcus + "}"));
    cut.stop = StopReason::MaxTokens;
    t.model.push(std::move(cut));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(turn.notices ==
          (std::vector<Notice>{{NoticeKind::CutShort, "The Storyteller's reply was cut short."}}));
    CHECK_EQ(turn.narration, std::string());  // the thinker was cut short: no brief (BRIEF-S6-10, choice 7)
    CHECK_EQ(turn.thinker_text, std::string("The guard begins to"));
    CHECK(turn.call_results.empty());
    CHECK_EQ(turn.applied_calls, 0);
    CHECK_EQ(turn.rejected_calls, 0);
    CHECK_EQ(turn.model_calls, 1);
    CHECK_EQ(t.store().digest(), before);
}

void model_error() {
    Table t("gate", Dice::from_list({}));  // no replies: the scripted backend throws ModelError
    const TurnResult turn = t.s().play_turn(kGuard, "Hello?");
    CHECK(turn.notices ==
          (std::vector<Notice>{
              {NoticeKind::ModelUnreachable, "The Storyteller could not be reached: scripted replies exhausted"}}));
    CHECK_EQ(turn.narration, std::string());
    CHECK_EQ(turn.model_calls, 1);
    CHECK(turn.put_back);
}

// What the turn did before the call that failed is undone (BRIEF-S7-09): session_put_back has the rest.
void model_error_after_a_call() {
    Table t("gate", Dice::from_list({3}));
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains."));
    const std::string before = t.store().digest();
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    CHECK(turn.notices ==
          (std::vector<Notice>{
              {NoticeKind::ModelUnreachable, "The Storyteller could not be reached: scripted replies exhausted"}}));
    CHECK_EQ(turn.narration, std::string());
    CHECK(turn.put_back);
    CHECK_EQ(turn.thinker_text, std::string());  // empty in a turn that was put back
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(t.store().digest(), before);
}

// A reply that stops for tool use but holds no call hands over no brief, so the thinker is asked
// once more (BRIEF-S6-10, choice 6).
void tool_use_without_calls() {
    Table t("gate", Dice::from_list({}));
    t.model.push(say("Done, really.", StopReason::ToolUse));
    t.model.push(narrate("Done, really."));
    t.narrator.push(say("Done, really."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK_EQ(turn.narration, std::string("Done, really."));
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.model_calls, 2);
}

void dice_error_propagates() {
    Table t("gate", Dice::from_list({}));
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}));
    const std::string before = t.store().digest();
    CHECK_EQ(ERROR_FROM(DiceError, t.s().play_turn(kGuard, "I steady myself.")),
             std::string("the dice list ran out: 1 dice wanted, 0 left"));
    CHECK_EQ(t.store().digest(), before);
}

// ---- Text that is not UTF-8 ----

void player_input_that_is_not_utf8() {
    Table t("gate", Dice::from_list({}));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, t.s().play_turn(kGuard, "caf\xe9")),
             std::string("the player's input is not valid UTF-8 (byte 4)"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, t.s().play_turn(kGuard, "\xc0\xaf")),
             std::string("the player's input is not valid UTF-8 (byte 1)"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, t.s().play_turn(kGuard, "ab\xe2\x82")),
             std::string("the player's input is not valid UTF-8 (byte 3)"));
    CHECK(t.model.requests().empty());  // nothing was sent

    t.model.push(narrate("Bienvenue."));
    t.narrator.push(say("Bienvenue."));
    t.s().play_turn(kGuard, "caf\xc3\xa9");  // café, valid
    CHECK_EQ(t.model.requests().size(), std::size_t{1});
    if (t.model.requests().size() == 1) {
        CHECK_EQ(t.model.requests()[0].messages.size(), std::size_t{1});  // no trace of the refused turns
    }
}

void narration_that_is_not_utf8() {
    Table t("gate", Dice::from_list({}));
    t.model.push(narrate("caf\xc3\xa9 au lait"));  // a call's arguments are JSON, which holds only UTF-8
    t.narrator.push(say("caf\xe9 au lait"));
    t.model.push(narrate("Oui."));
    t.narrator.push(say("Oui."));
    const TurnResult turn = t.s().play_turn(kGuard, "I order.");
    CHECK_EQ(turn.narration, std::string("caf\xEF\xBF\xBD au lait"));
    t.s().play_turn(kGuard, "Again.");
    CHECK_EQ(only_text(t.model.requests().back().messages.at(1)), std::string("caf\xEF\xBF\xBD au lait"));
}

// ---- Scripts and the opposite check ----

void load_scripts_mismatch() {
    const Game game = load_game("mismatch");
    ScriptHost host;
    std::vector<std::string> got;
    for (const Problem& p : load_scripts(game, host)) got.push_back(format_problem(p));
    // broken.lua is shared by two actions and loaded once, so its problem is reported once.
    const std::vector<std::string> expected = {
        "rules/actions/broken.lua:3:1: ')' expected near 'return'",
        "rules/actions/check.toml:2:1: script parameters (pool, target) do not match the action's parameters "
        "(difficulty, target)",
    };
    CHECK(got == expected);
    if (got != expected) {
        for (const std::string& line : got) std::cerr << "    got: " << line << '\n';
    }
    CHECK(host.run_params("rules/actions/social.lua") == std::vector<std::string>{"target"});

    ScriptedBackend model;
    CHECK_EQ(ERROR_FROM(std::runtime_error, Session(game, model, Dice::from_list({}))),
             "the game's scripts do not load:\n" + expected[0] + "\n" + expected[1]);

    ScriptHost gate_host;
    CHECK(load_scripts(load_game("gate"), gate_host).empty());
}

void d20_attack() {
    Table t("crypt", Dice::from_list({15, 4}));
    t.model.push(ask({call("c1", "action.attack", R"({"target":"character.goblin","bonus":2})"),
                      call("c2", "engine.set_value", set_args("character.goblin", "hit_points", "0"))}));
    t.model.push(narrate("Your blade finds the goblin."));
    t.narrator.push(say("Your blade finds the goblin."));
    const TurnResult turn = t.s().play_turn("character.goblin", "I attack the goblin.");  // crypt's player
    CHECK_EQ(turn.call_results.size(), std::size_t{2});
    if (turn.call_results.size() != 2) return;
    CHECK_EQ(turn.call_results[0],
             std::string(R"({"ok":true,"result":{"damage":4,"hit":true,"total":17},"rolls":[{"sides":20,"tag":"attack",)"
                         R"("dice":[15]},{"sides":6,"tag":"damage","dice":[4]}]})"));
    // No value of this game is writable, so engine.set_value is not offered; engine.look and
    // engine.narrate always are.
    CHECK_EQ(turn.call_results[1], rejection("unknown action 'engine.set_value'"));
    CHECK_EQ(integer_of(t.store(), "character.goblin", "hit_points"), 3);
    const std::vector<ToolDef>& tools = t.model.requests().at(0).tools;
    CHECK(tools.size() == 3 && tools[0].name == "action.attack" && tools[1].name == "engine.look" &&
          tools[2].name == "engine.narrate");
}

}  // namespace

int main() {
    run("valid_call_then_narration", valid_call_then_narration);
    run("tools_offered", tools_offered);
    run("earlier_turns_are_plain_text", earlier_turns_are_plain_text);
    run("start_scene", start_scene);
    run("options_that_cannot_work", options_that_cannot_work);
    run("missing_parameter", missing_parameter);
    run("unknown_parameter", unknown_parameter);
    run("wrong_type", wrong_type);
    run("out_of_range", out_of_range);
    run("unknown_reference", unknown_reference);
    run("not_an_object_or_not_an_action", not_an_object_or_not_an_action);
    run("script_fails", script_fails);
    run("schema_refuses_an_operation", schema_refuses_an_operation);
    run("script_writes_text_that_is_not_utf8", script_writes_text_that_is_not_utf8);
    run("set_value_on_writable_values", set_value_on_writable_values);
    run("set_value_on_values_not_marked_writable", set_value_on_values_not_marked_writable);
    run("set_value_of_the_wrong_kind", set_value_of_the_wrong_kind);
    run("set_value_arguments", set_value_arguments);
    run("set_value_on_a_list", set_value_on_a_list);
    run("retry_limit", retry_limit);
    run("retry_limit_counts_failed_scripts", retry_limit_counts_failed_scripts);
    run("model_call_limit", model_call_limit);
    run("model_call_limit_reached_by_a_finished_turn", model_call_limit_reached_by_a_finished_turn);
    run("refused", refused);
    run("refused_after_a_call", refused_after_a_call);
    run("paused", paused);
    run("tool_use_hands_back_opaque_blocks", tool_use_hands_back_opaque_blocks);
    run("max_tokens", max_tokens);
    run("model_error", model_error);
    run("model_error_after_a_call", model_error_after_a_call);
    run("tool_use_without_calls", tool_use_without_calls);
    run("dice_error_propagates", dice_error_propagates);
    run("player_input_that_is_not_utf8", player_input_that_is_not_utf8);
    run("narration_that_is_not_utf8", narration_that_is_not_utf8);
    run("load_scripts_mismatch", load_scripts_mismatch);
    run("d20_attack", d20_attack);
    return test_result();
}
