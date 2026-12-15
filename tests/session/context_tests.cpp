// Context and cost in the session (BRIEF-S2-05): the layout of what the model is sent, the cautious
// estimate of its size, folding old turns into the summary, counting tokens against the session's
// ceiling, and keeping the summary and the total in the save so that a resume carries on exactly.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/save.hpp"
#include "engine/session.hpp"

using namespace session_test;

namespace {

constexpr std::uint64_t kSeed = 2026;
const std::string kMarcus = R"("character":"character.marcus")";
const std::string kGuard = "character.guard";    // the gate fixture's one player character
const std::string kGoblin = "character.goblin";  // the crypt fixture's

const std::string kNotSummarised =
    "The story so far could not be summarised; earlier turns are sent in full this turn.";
const std::string kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";
const std::string kFoldInstructions =
    "Fold the turns below into the story so far. Write the new story so far in a few short paragraphs, in the past "
    "tense: who did what, what was agreed, promised, learned or left unresolved. Leave out dice, numbers and any value "
    "the engine keeps in the state; they are given to you exactly every turn. Do not call any tool. Reply with the new "
    "story so far and nothing else.";
const std::string kNothingYet = "(Nothing yet: every earlier turn follows in full.)";

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

bool ends_with(const std::string& text, const std::string& end) {
    return text.size() >= end.size() && text.compare(text.size() - end.size(), end.size(), end) == 0;
}

// The brief's cautious estimate of a text: its bytes divided by 3, rounded up.
std::int64_t est(const std::string& text) {
    return static_cast<std::int64_t>((text.size() + 2) / 3);
}

// The estimate of a request when no call has reported a figure yet: the system text, every text
// block of every message, and 50 for each tool plus its name, its description and its input schema.
std::int64_t first_estimate(const Request& r) {
    std::int64_t total = est(r.system);
    for (const Message& m : r.messages) {
        for (const Block& block : m.blocks) {
            if (const auto* t = std::get_if<TextBlock>(&block)) total += est(t->text);
        }
    }
    for (const ToolDef& tool : r.tools) total += 50 + est(tool.name) + est(tool.description) + est(tool.input_schema);
    return total;
}

// `r` reporting `input` and `output` tokens.
Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

std::string set_args(const std::string& entity, const std::string& value, const std::string& to) {
    return R"({"entity":")" + entity + R"(","value":")" + value + R"(","to":)" + to + "}";
}

// A summary call is sent one message: the fold instructions and what to fold.
bool is_summary_request(const Request& r) {
    return r.messages.size() == 1 &&
           only_text(r.messages[0]).compare(0, kFoldInstructions.size(), kFoldInstructions) == 0;
}

// A request's tools as text, so that two requests' tools can be compared.
std::string tools_text(const Request& r) {
    Request tools_only;
    tools_only.tools = r.tools;
    return render(tools_only);
}

// What a turn did, as one line, so that two runs' turns can be compared.
std::string summary_of(const TurnResult& turn) {
    std::string out = "narration=" + turn.narration + " notices=";
    for (const Notice& n : turn.notices) out += "[" + n.text + "]";
    out += " calls=" + std::to_string(turn.model_calls) + " applied=" + std::to_string(turn.applied_calls) +
           " rejected=" + std::to_string(turn.rejected_calls) + " summary_call=" + (turn.summary_call ? "1" : "0") +
           " folded=" + std::to_string(turn.folded_turns) + " estimate=" + std::to_string(turn.context_estimate) +
           " tokens=" + std::to_string(turn.tokens_used) + " spent=" + (turn.budget_spent ? "1" : "0");
    return out;
}

SessionOptions budget_of(std::int64_t context_tokens) {
    SessionOptions opts;
    opts.context_tokens = context_tokens;
    return opts;
}

// Three turns that report little, then one that reports past a budget of 1000: with a window of
// three, the next turn folds the first. The session has used 2000 tokens.
const std::vector<std::string> kThreeInputs = {"I approach the gate.", "I give my name.", "I wait."};
const std::vector<std::string> kThreeNarrations = {"The guard watches.", "He asks your name.", "He lets you wait."};

void push_three_turns(ScriptedBackend& model, ScriptedBackend& narrator) {
    push_narration(model, narrator, kThreeNarrations[0], 400, 20);
    push_narration(model, narrator, kThreeNarrations[1], 420, 20);
    push_narration(model, narrator, kThreeNarrations[2], 1100, 40);
}

void play_three_turns(Session& session) {
    for (const std::string& input : kThreeInputs) session.play_turn(kGuard, input);
}

// ---- The layout ----

void layout_of_a_five_turn_session() {
    Table t("gate", Dice::from_list({3}));
    // 1: a Rouse check raises Hunger to 3; 2: the guard's attitude; 3: nothing; 4: the mood; 5: nothing.
    t.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."));
    t.model.push(narrate("The Beast stirs."));
    t.narrator.push(say("Marcus calls on the blood.\n\nThe Beast stirs."));  // the narration as it was
    t.model.push(ask({call("c2", "engine.set_value", set_args("character.guard", "attitude", "-1"))}));
    push_narration(t, "The guard scowls.");
    push_narration(t, "Time passes.");
    t.model.push(ask({call("c3", "engine.set_value", set_args("scene.gate", "mood", R"("tense")"))}));
    push_narration(t, "The air tightens.");
    push_narration(t, "The gate stays shut.");
    for (const char* input : {"I steady myself.", "I glare.", "I wait.", "I pace.", "I knock."}) {
        t.s().play_turn(kGuard, input);
    }

    const std::vector<Request>& sent = t.model.requests();
    CHECK_EQ(sent.size(), std::size_t{8});
    if (sent.size() != 8) return;

    // The system text: the same bytes in every request, ending with the index of the entities the
    // session began with (no schema names an index value, so each line is an ID alone), and holding
    // no value.
    for (const Request& r : sent) CHECK_EQ(r.system, sent[0].system);
    const std::string& system = sent[0].system;
    CHECK(ends_with(system, "\n\n## The index\n- attribute.charisma\n- character.guard\n- character.marcus\n"
                            "- scene.gate\n- skill.persuasion\n"));
    CHECK(!contains(system, "hunger"));
    CHECK(!contains(system, "## Current scene"));
    CHECK(!contains(system, "## The setting when the session began"));

    // Every request carries the turn's fresh part as the first of two text blocks of the newest player
    // message, which follows the window, and the messages alternate user and assistant.
    for (std::size_t n = 0; n < sent.size(); ++n) {
        const Request& r = sent[n];
        CHECK_STARTS(fresh_of(r), "## Current scene: scene.gate\n");
        const std::size_t at = fresh_at(r);
        CHECK(at < r.messages.size());
        if (at < r.messages.size()) CHECK_EQ(r.messages[at].blocks.size(), std::size_t{2});
        for (std::size_t i = 0; i < r.messages.size(); ++i) {
            if (i % 2 == 0) CHECK(r.messages[i].role == Role::User);
            if (i % 2 == 1) CHECK(r.messages[i].role == Role::Assistant);
        }
    }
    // After the window: the five turns' first calls have 0, 1, 2, 3 and 4 earlier turns before it.
    CHECK_EQ(fresh_at(sent[0]), std::size_t{0});
    CHECK_EQ(fresh_at(sent[2]), std::size_t{2});
    CHECK_EQ(fresh_at(sent[4]), std::size_t{4});
    CHECK_EQ(fresh_at(sent[5]), std::size_t{6});
    CHECK_EQ(fresh_at(sent[7]), std::size_t{8});

    // Within a turn the fresh part does not change: turns 1, 2 and 4 made two calls each.
    CHECK_EQ(fresh_of(sent[1]), fresh_of(sent[0]));
    CHECK_EQ(fresh_of(sent[3]), fresh_of(sent[2]));
    CHECK_EQ(fresh_of(sent[6]), fresh_of(sent[5]));

    // The cards hold every value as it is now, every turn however long ago it changed.
    const auto card_of = [](const Request& r, const std::string& id) { return card_in(present_of(fresh_of(r)), id); };
    CHECK(contains(card_of(sent[0], "character.marcus"), "\nhunger = 2\n"));
    CHECK(contains(card_of(sent[2], "character.marcus"), "\nhunger = 3\n"));
    CHECK(contains(card_of(sent[4], "character.marcus"), "\nhunger = 3\n"));
    CHECK(contains(card_of(sent[4], "character.guard"), "\nattitude = -1\n"));
    CHECK(contains(card_of(sent[5], "scene.gate"), "\nmood = \"calm\"\n"));
    CHECK_EQ(fresh_of(sent[7]), std::string("## Current scene: scene.gate\n"
                                            "\n"
                                            "## Present\n"
                                            "### scene.gate\n"
                                            "title = \"The Elysium Gate\"\n"
                                            "cast = [character.marcus, character.guard]\n"
                                            "lit = true\n"
                                            "mood = \"tense\"\n"
                                            "spotlight = character.marcus\n"
                                            "\n"
                                            "### character.marcus\n"
                                            "name = \"Marcus\"\n"
                                            "nickname = \"\"\n"
                                            "hunger = 3\n"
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
                                            "attitude = -1\n"
                                            "Cited by: scene.gate\n"
                                            "\n"
                                            "## Made since the session began\n"
                                            "(Nothing yet.)\n"
                                            "\n"
                                            "## The story so far\n"
                                            "(Nothing yet: every earlier turn follows in full.)\n"));

    // Before the fresh part, every earlier turn word for word; after it, the player's new input.
    CHECK_EQ(render_turns(sent[7]), std::string("user text: I steady myself.\n"
                                                "assistant text: Marcus calls on the blood.\n\nThe Beast stirs.\n"
                                                "user text: I glare.\n"
                                                "assistant text: The guard scowls.\n"
                                                "user text: I wait.\n"
                                                "assistant text: Time passes.\n"
                                                "user text: I pace.\n"
                                                "assistant text: The air tightens.\n"
                                                "user text: I knock.\n"));
}

// The opposite check: a d20 game's hit points are in the same places in the same way.
void d20_state_in_the_same_place() {
    Table t("crypt", Dice::from_list({15, 4}));
    t.model.push(ask({call("c1", "action.attack", R"({"target":"character.goblin","bonus":2})")}));
    push_narration(t, "Your blade finds the goblin.");
    push_narration(t, "The goblin snarls.");
    t.s().play_turn(kGoblin, "I attack the goblin.");
    t.s().play_turn(kGoblin, "I wait.");
    const Request& last = t.model.requests().back();
    CHECK(ends_with(last.system, "\n## The index\n- character.goblin\n- scene.crypt\n"));
    CHECK_STARTS(fresh_of(last), "## Current scene: scene.crypt\n\n## Present\n"
                                 "### scene.crypt\ntitle = \"The Sunken Crypt\"\n\n"
                                 "### character.goblin\nname = \"Goblin\"\nhit_points = 3\narmour = 12\n\n");
}

// ---- Folding ----

void no_folding_under_budget() {
    Table t("gate", Dice::from_list({}));
    for (int n = 1; n <= 6; ++n) push_narration(t, "Turn " + std::to_string(n) + ".", 500, 50);
    for (int n = 1; n <= 6; ++n) {
        const TurnResult turn = t.s().play_turn(kGuard, "I wait, " + std::to_string(n) + ".");
        CHECK(!turn.summary_call);
        CHECK_EQ(turn.folded_turns, 0);
        CHECK(turn.notices.empty());
        CHECK_EQ(turn.tokens_used, std::int64_t{550});
    }
    CHECK_EQ(t.model.requests().size(), std::size_t{6});
    CHECK_EQ(t.model.requests().back().messages.size(), std::size_t{11});  // five earlier turns, then the input
    CHECK_EQ(t.s().summary(), std::string());
    CHECK_EQ(t.s().tokens_used(), std::int64_t{3300});
}

void folding() {
    SessionOptions opts = budget_of(1000);
    opts.summary_max_tokens = 300;
    Table t("gate", Dice::from_list({}), opts);
    // Four turns, the fourth reporting past the budget, so that the fifth folds with four in the window.
    push_narration(t, "The guard watches.", 400, 20);
    push_narration(t, "He asks your name.", 420, 20);
    push_narration(t, "He lets you wait.", 450, 20);
    push_narration(t, "Nothing happens.", 1100, 40);
    for (const char* input : {"I approach the gate.", "I give my name.", "I wait.", "I wait longer."}) {
        const TurnResult turn = t.s().play_turn(kGuard, input);
        CHECK(!turn.summary_call);
    }

    const std::string first = "Marcus came to the gate and gave his name.";
    t.model.push(counted(say(first), 600, 15));  // the summary
    push_narration(t, "The gate creaks.", 700, 30);
    std::size_t before = t.model.requests().size();
    const TurnResult fifth = t.s().play_turn(kGuard, "I knock.");
    // Folding the oldest leaves the estimate above three quarters of the budget, so a second is
    // folded too; then only 2 remain.
    CHECK(fifth.summary_call);
    CHECK_EQ(fifth.folded_turns, 2);
    CHECK_EQ(fifth.model_calls, 1);
    CHECK(fifth.notices.empty());
    CHECK_EQ(fifth.narration, std::string("The gate creaks."));
    CHECK_EQ(fifth.tokens_used, std::int64_t{615 + 730});
    // Folding stopped at the 2 most recent turns, so the estimate is still above the budget. It adds the
    // previous turn's narration, which the narrator wrote (BRIEF-S6-10, choice 10).
    CHECK_EQ(fifth.context_estimate, 1140 + est("I knock.") + est("Nothing happens.") - est("I approach the gate.") -
                                         est("The guard watches.") - est("I give my name.") - est("He asks your name.") +
                                         est(first));
    CHECK(fifth.context_estimate > 1000);
    CHECK_EQ(t.s().summary(), first);

    std::vector<Request> sent = t.model.requests();
    CHECK_EQ(sent.size(), before + 2);
    if (sent.size() != before + 2) return;
    const Request& fold = sent[before];
    CHECK_EQ(fold.system, sent[0].system);
    CHECK_EQ(tools_text(fold), tools_text(sent[0]));
    CHECK_EQ(fold.max_tokens, 300);
    CHECK_EQ(fold.messages.size(), std::size_t{1});
    CHECK_EQ(fold.messages.at(0).blocks.size(), std::size_t{1});
    CHECK(fold.messages.at(0).role == Role::User);
    CHECK_EQ(only_text(fold.messages.at(0)), kFoldInstructions +
                                                 "\n\n## The story so far\n(Nothing yet.)\n\n## The turns to fold\n"
                                                 "### Turn 1\nPlayer: I approach the gate.\n"
                                                 "Storyteller: The guard watches.\n"
                                                 "### Turn 2\nPlayer: I give my name.\n"
                                                 "Storyteller: He asks your name.\n");
    const Request& own = sent[before + 1];
    CHECK_EQ(own.max_tokens, 16000);
    CHECK(ends_with(fresh_of(own), "\n## The story so far\n" + first + "\n"));
    CHECK_EQ(render_turns(own), std::string("user text: I wait.\n"
                                            "assistant text: He lets you wait.\n"
                                            "user text: I wait longer.\n"
                                            "assistant text: Nothing happens.\n"
                                            "user text: I knock.\n"));

    // Turn 6 reports past the budget again: turn 7 folds the oldest two of the four in the window,
    // numbered from the session's start, into the story so far it is given.
    push_narration(t, "The gate creaks again.", 1100, 30);
    const TurnResult sixth = t.s().play_turn(kGuard, "I knock again.");
    CHECK(!sixth.summary_call);
    const std::string second = "Marcus waited at the gate.";
    t.model.push(counted(say(second), 650, 10));  // the summary
    push_narration(t, "Silence.", 700, 10);
    before = t.model.requests().size();
    const TurnResult seventh = t.s().play_turn(kGuard, "I leave.");
    CHECK(seventh.summary_call);
    CHECK_EQ(seventh.folded_turns, 2);
    CHECK_EQ(t.s().summary(), second);
    sent = t.model.requests();
    CHECK_EQ(sent.size(), before + 2);
    if (sent.size() != before + 2) return;
    CHECK_EQ(only_text(sent[before].messages.at(0)), kFoldInstructions + "\n\n## The story so far\n" + first +
                                                         "\n\n## The turns to fold\n"
                                                         "### Turn 3\nPlayer: I wait.\n"
                                                         "Storyteller: He lets you wait.\n"
                                                         "### Turn 4\nPlayer: I wait longer.\n"
                                                         "Storyteller: Nothing happens.\n");
    CHECK(ends_with(fresh_of(sent[before + 1]), "\n## The story so far\n" + second + "\n"));
    CHECK_EQ(render_turns(sent[before + 1]), std::string("user text: I knock.\n"
                                                        "assistant text: The gate creaks.\n"
                                                        "user text: I knock again.\n"
                                                        "assistant text: The gate creaks again.\n"
                                                        "user text: I leave.\n"));
}

// Past the budget with one or two earlier turns: nothing is folded, and the estimate is left above it.
void a_window_of_two_is_not_folded() {
    Table t("gate", Dice::from_list({}), budget_of(1000));
    push_narration(t, "The guard watches.", 1500, 20);
    push_narration(t, "He asks your name.", 1600, 20);
    push_narration(t, "He lets you wait.", 1700, 20);
    t.s().play_turn(kGuard, "I approach the gate.");
    for (const char* input : {"I give my name.", "I wait."}) {
        const TurnResult turn = t.s().play_turn(kGuard, input);
        CHECK(!turn.summary_call);
        CHECK_EQ(turn.folded_turns, 0);
        CHECK(turn.context_estimate > 1000);
        CHECK(turn.notices.empty());
    }
    CHECK_EQ(t.model.requests().size(), std::size_t{3});
}

void folding_stops_at_three_quarters_of_the_budget() {
    Table t("gate", Dice::from_list({}), budget_of(1000));
    const std::string long_narration(900, 'x');  // an estimate of 300 on its own
    push_narration(t, long_narration, 400, 300);
    push_narration(t, "He asks your name.", 720, 20);
    push_narration(t, "He lets you wait.", 750, 20);
    push_narration(t, "Nothing happens.", 980, 20);
    for (const char* input : {"I approach the gate.", "I give my name.", "I wait.", "I wait longer."}) {
        t.s().play_turn(kGuard, input);
    }
    t.model.push(counted(say("Marcus came to the gate."), 500, 10));  // the summary
    push_narration(t, "The gate creaks.", 600, 20);
    const TurnResult turn = t.s().play_turn(kGuard, "I knock.");
    // Folding the first turn brings the estimate to three quarters of the budget or under, so only
    // it is folded, though the window holds four.
    CHECK(turn.summary_call);
    CHECK_EQ(turn.folded_turns, 1);
    const std::int64_t estimated =
        1000 + est("I knock.") + est("Nothing happens.") - est("I approach the gate.") - est(long_narration);
    CHECK(estimated <= 750);
    CHECK_EQ(turn.context_estimate, estimated + est("Marcus came to the gate."));
    CHECK(turn.context_estimate <= 1000);
    CHECK_STARTS(render_turns(t.model.requests().back()), "user text: I give my name.\n");
}

// A summary reply that is refused, one with no text (only a tool call, which is not run: the dice
// list is empty), and a call that throws: the turn is played with the window as it was.
void a_failed_summary() {
    const auto expect_not_folded = [](Table& t, const TurnResult& turn) {
        CHECK(turn.summary_call);
        CHECK_EQ(turn.folded_turns, 0);
        CHECK_EQ(t.s().summary(), std::string());
        CHECK_EQ(turn.context_estimate, 1140 + est("I knock.") + est("He lets you wait."));
        const Request& own = t.model.requests().back();
        CHECK(!is_summary_request(own));
        CHECK(contains(fresh_of(own), "\n## The story so far\n" + kNothingYet + "\n"));
        CHECK_EQ(render_turns(own), std::string("user text: I approach the gate.\n"
                                                "assistant text: The guard watches.\n"
                                                "user text: I give my name.\n"
                                                "assistant text: He asks your name.\n"
                                                "user text: I wait.\n"
                                                "assistant text: He lets you wait.\n"
                                                "user text: I knock.\n"));
    };

    {
        Table t("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(t.model, t.narrator);
        play_three_turns(t.s());
        t.model.push(counted(say("I will not.", StopReason::Refused), 300, 5));  // the summary
        push_narration(t, "The gate creaks.", 700, 30);
        const TurnResult turn = t.s().play_turn(kGuard, "I knock.");
        expect_not_folded(t, turn);
        CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::SummaryFailed, kNotSummarised}}));
        CHECK_EQ(turn.narration, std::string("The gate creaks."));
        CHECK_EQ(turn.model_calls, 1);
        CHECK_EQ(turn.tokens_used, std::int64_t{305 + 730});  // the refused reply is counted
    }
    {
        Table t("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(t.model, t.narrator);
        play_three_turns(t.s());
        const std::string before = t.store().digest();
        t.model.push(counted(ask({call("s1", "action.rouse", "{" + kMarcus + "}")}), 300, 5));  // the summary
        push_narration(t, "The gate creaks.", 700, 30);
        const TurnResult turn = t.s().play_turn(kGuard, "I knock.");
        expect_not_folded(t, turn);
        CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::SummaryFailed, kNotSummarised}}));
        CHECK_EQ(turn.narration, std::string("The gate creaks."));
        CHECK(turn.call_results.empty());
        CHECK_EQ(t.store().digest(), before);
    }
    {
        Table t("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(t.model, t.narrator);
        play_three_turns(t.s());
        const TurnResult turn = t.s().play_turn(kGuard, "I knock.");  // no replies left: both calls throw
        expect_not_folded(t, turn);
        CHECK(turn.notices ==
              (std::vector<Notice>{{NoticeKind::SummaryFailed, kNotSummarised},
                                   {NoticeKind::ModelUnreachable,
                                    "The Storyteller could not be reached: scripted replies exhausted"}}));
        CHECK_EQ(turn.model_calls, 1);
        CHECK_EQ(turn.tokens_used, std::int64_t{0});
        CHECK_EQ(t.model.requests().size(), std::size_t{5});
        if (t.model.requests().size() == 5) CHECK(is_summary_request(t.model.requests()[3]));
    }
}

// A summary reply that is not valid UTF-8 is made valid as narration is, so the save can hold it
// and the model is sent the same text.
void a_summary_that_is_not_utf8() {
    const Game game = load_game("gate");
    TempDir tmp("context_summary_not_utf8");
    const fs::path dir = tmp / "save";
    const std::string valid = "caf\xEF\xBF\xBD au lait";
    Scripted model;
    {
        Session session(game, model.roles(), Dice::seeded(kSeed), budget_of(1000), dir);
        push_three_turns(model, model.narrator);
        play_three_turns(session);
        model.push(counted(say("caf\xC3 au lait"), 300, 5));  // the summary
        push_narration(model, "The gate creaks.");
        const TurnResult turn = session.play_turn(kGuard, "I knock.");
        CHECK_EQ(turn.folded_turns, 1);
        CHECK(turn.notices.empty());
        CHECK_EQ(turn.narration, std::string("The gate creaks."));
        CHECK_EQ(session.summary(), valid);
    }
    CHECK(contains(fresh_of(model.requests().back()), "\n## The story so far\n" + valid + "\n"));
    std::vector<std::string> summaries;
    for (const LogRecord& r : load_save(dir).records) {
        if (r.type == RecordType::Summary) summaries.push_back(r.text);
    }
    CHECK(summaries == std::vector<std::string>{valid});
}

// ---- The estimate ----

void the_estimate() {
    Table t("gate", Dice::from_list({}));
    push_narration(t, "The guard watches.", 900, 25);
    // Turn 2 changes three values, so turn 3's fresh part grows, its cards holding the longer values;
    // turn 3 puts them back, so turn 4's shrinks, and a fresh part that shrank adds nothing.
    t.model.push(counted(ask({call("c1", "engine.set_value", set_args("character.guard", "attitude", "-2")),
                              call("c2", "engine.set_value", set_args("character.marcus", "attitude", "2")),
                              call("c3", "engine.set_value",
                                   set_args("scene.gate", "mood", R"("wary, with every lamp turned to the gate")"))}),
                         950, 30));
    push_narration(t, "Tempers rise.", 1000, 20);
    t.model.push(counted(ask({call("c4", "engine.set_value", set_args("character.guard", "attitude", "0")),
                              call("c5", "engine.set_value", set_args("character.marcus", "attitude", "0")),
                              call("c6", "engine.set_value", set_args("scene.gate", "mood", R"("calm")"))}),
                         1050, 30));
    push_narration(t, "Tempers cool.", 1100, 20);
    push_narration(t, "Quiet.", 1200, 5);

    const TurnResult first = t.s().play_turn(kGuard, "I approach the gate.");
    const std::vector<Request>& sent = t.model.requests();
    // No figure reported yet: from the bytes of the request.
    CHECK_EQ(first.context_estimate, first_estimate(sent.at(0)));
    CHECK(first.context_estimate > 0);

    // Later: the last reported figure, the new input, how much the fresh part grew, and the previous
    // turn's narration, which the narrator wrote (BRIEF-S6-10, choice 10).
    const TurnResult second = t.s().play_turn(kGuard, "I argue.");
    CHECK_EQ(second.context_estimate, 925 + est("I argue.") + est("The guard watches."));
    const TurnResult third = t.s().play_turn(kGuard, "I apologise.");
    const std::int64_t grew = est(fresh_of(sent.at(3))) - est(fresh_of(sent.at(1)));
    CHECK(grew > 0);
    CHECK_EQ(third.context_estimate, 1020 + est("I apologise.") + grew + est("Tempers rise."));
    const TurnResult fourth = t.s().play_turn(kGuard, "I wait.");
    CHECK(est(fresh_of(sent.at(5))) < est(fresh_of(sent.at(3))));
    CHECK_EQ(fourth.context_estimate, 1120 + est("I wait.") + est("Tempers cool."));

    CHECK_EQ(first.tokens_used, std::int64_t{925});
    CHECK_EQ(second.tokens_used, std::int64_t{980 + 1020});
    CHECK_EQ(fourth.tokens_used, std::int64_t{1205});
    CHECK_EQ(t.s().tokens_used(), std::int64_t{925 + 980 + 1020 + 1080 + 1120 + 1205});
}

// A stand-in for a provider in a long session: the scripted replies, each reporting the request it
// answers at a third of its bytes as its input and its own text the same way as its output, so that
// the figures follow what is really sent; it writes each summary itself.
class MeasuredBackend : public ModelBackend {
public:
    ScriptedBackend scripted;
    int summaries = 0;

    Response complete(const Request& req, const TextFunction& on_text) override {
        Response r;
        if (is_summary_request(req)) {
            ++summaries;
            r = say("Marcus came to the gate and waited; this is summary " + std::to_string(summaries) + ".");
            requests_.push_back(req);
        } else {
            r = scripted.complete(req, on_text);
            requests_.push_back(req);
        }
        std::string text;
        for (const Block& block : r.content) {
            if (const auto* t = std::get_if<TextBlock>(&block)) text += t->text;
        }
        r.input_tokens = static_cast<int>(est(render(req)));
        r.output_tokens = static_cast<int>(est(text));
        return r;
    }

    const std::vector<Request>& requests() const { return requests_; }

private:
    std::vector<Request> requests_;
};

// The stage-two long session in small: with figures that follow what is sent, every turn's
// estimate after folding is within the budget, with no margin, and old turns are folded more than
// once; the Hunger raised in the first turn is on Marcus's card in every later turn, exactly.
void a_long_session_stays_within_its_budget() {
    const Game game = load_game("gate");
    MeasuredBackend model;
    ScriptedBackend narrator;
    const std::int64_t budget = 2000;
    Session session(game, ModelRoles{&model, &narrator, &model}, Dice::from_list({3}), budget_of(budget));
    model.scripted.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."));
    model.scripted.push(narrate("The Beast stirs."));
    narrator.push(say("Marcus calls on the blood.\n\nThe Beast stirs."));
    const std::string padding(280, '.');
    for (int n = 2; n <= 24; ++n) push_narration(model.scripted, narrator, "Turn " + std::to_string(n) + " passes" + padding);

    int folds = 0;
    for (int n = 1; n <= 24; ++n) {
        const std::size_t before = model.requests().size();
        const TurnResult turn = session.play_turn(kGuard, "I wait, turn " + std::to_string(n) + ".");
        CHECK(turn.context_estimate <= budget);
        if (turn.context_estimate > budget) std::cerr << "    turn " << n << ": " << turn.context_estimate << '\n';
        CHECK(turn.notices.empty());
        if (turn.folded_turns > 0) ++folds;
        for (std::size_t i = before; i < model.requests().size(); ++i) {
            const Request& r = model.requests()[i];
            if (is_summary_request(r) || n == 1) continue;
            CHECK(contains(card_in(present_of(fresh_of(r)), "character.marcus"), "\nhunger = 3\n"));
            if (n >= 3) CHECK(r.messages.size() >= 5);  // never fewer than the 2 most recent earlier turns
        }
    }
    CHECK(folds >= 2);
    CHECK_EQ(model.summaries, folds);
    CHECK_EQ(model.scripted.remaining(), std::size_t{0});
    CHECK_EQ(narrator.remaining(), std::size_t{0});
}

// ---- The ceiling ----

void the_ceiling() {
    SessionOptions opts;
    opts.session_tokens = 1000;
    Table t("gate", Dice::from_list({3}), opts);
    t.model.push(counted(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains."), 500, 100));
    t.model.push(narrate("The Beast stirs."));  // still made: 600 so far is under 1000
    // The narrator's call is made too, and its figures take the total past the ceiling.
    t.narrator.push(counted(say("Marcus strains.\n\nThe Beast stirs."), 350, 100));
    t.model.push(say("Never sent."));
    const TurnResult first = t.s().play_turn(kGuard, "I steady myself.");
    CHECK(!first.budget_spent);
    CHECK(first.notices.empty());
    CHECK_EQ(first.model_calls, 2);
    CHECK_EQ(first.tokens_used, std::int64_t{1050});
    CHECK_EQ(t.s().tokens_used(), std::int64_t{1050});

    for (const char* input : {"I wait.", "I wait again."}) {
        const TurnResult turn = t.s().play_turn(kGuard, input);
        CHECK(turn.budget_spent);
        CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::BudgetSpent, kBudgetSpent}}));
        CHECK_EQ(turn.model_calls, 0);
        CHECK_EQ(turn.narration, std::string());
        CHECK_EQ(turn.tokens_used, std::int64_t{0});
    }
    CHECK_EQ(t.model.requests().size(), std::size_t{2});
    CHECK_EQ(t.model.remaining(), std::size_t{1});
    CHECK_EQ(t.s().tokens_used(), std::int64_t{1050});
}

void the_ceiling_in_the_middle_of_a_turn() {
    SessionOptions opts;
    opts.session_tokens = 600;
    Table t("gate", Dice::from_list({3}), opts);
    t.model.push(counted(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains."), 500, 100));
    t.model.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I steady myself.");
    // Reaching the ceiling exactly is enough: the call that answers the tool call is not made, so no
    // brief is handed over and the narration is empty; the reply's text is the thinker's.
    CHECK(turn.budget_spent);
    CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::BudgetSpent, kBudgetSpent}}));
    CHECK_EQ(turn.narration, std::string());
    CHECK_EQ(turn.thinker_text, std::string("Marcus strains."));
    CHECK_EQ(turn.model_calls, 1);
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(integer_of(t.store(), "character.marcus", "hunger"), 3);
    CHECK_EQ(t.model.remaining(), std::size_t{1});
}

void the_ceiling_counts_and_stops_summary_calls() {
    SessionOptions opts = budget_of(1000);
    opts.session_tokens = 2305;  // the three turns' 2000 and the summary call's 305
    Table t("gate", Dice::from_list({}), opts);
    push_three_turns(t.model, t.narrator);
    play_three_turns(t.s());
    t.model.push(counted(say("Marcus came to the gate."), 300, 5));  // the summary
    t.model.push(say("Never sent."));
    const TurnResult fourth = t.s().play_turn(kGuard, "I knock.");
    CHECK(fourth.summary_call);
    CHECK_EQ(fourth.folded_turns, 1);
    CHECK_EQ(fourth.tokens_used, std::int64_t{305});
    CHECK(fourth.budget_spent);
    CHECK(fourth.notices == (std::vector<Notice>{{NoticeKind::BudgetSpent, kBudgetSpent}}));
    CHECK_EQ(fourth.model_calls, 0);
    CHECK_EQ(fourth.narration, std::string());
    CHECK_EQ(t.s().tokens_used(), std::int64_t{2305});
    CHECK_EQ(t.s().summary(), std::string("Marcus came to the gate."));

    // The next turn would fold again, but the summary call is stopped as well.
    const std::size_t sent = t.model.requests().size();
    const TurnResult fifth = t.s().play_turn(kGuard, "I knock again.");
    CHECK(!fifth.summary_call);
    CHECK_EQ(fifth.folded_turns, 0);
    CHECK(fifth.context_estimate > 1000);
    CHECK(fifth.budget_spent);
    CHECK(fifth.notices == (std::vector<Notice>{{NoticeKind::BudgetSpent, kBudgetSpent}}));
    CHECK_EQ(t.model.requests().size(), sent);
}

// ---- Overrides and options ----

void budget_overrides() {
    struct Case {
        std::optional<std::int64_t> option;  // SessionOptions::context_tokens
        std::optional<std::int64_t> game;    // Game::budget.context_tokens
        int reported;                        // what the third turn's reply reports
        bool folds;
        int line;
    };
    const Case cases[] = {
        {std::nullopt, 1000, 1100, true, __LINE__},        // the game's budget
        {5000, 1000, 1100, false, __LINE__},               // the option beats it
        {1000, 5000, 1100, true, __LINE__},
        // the default: 60000 + est("I knock.") + est("He lets you wait."), the previous narration
        {std::nullopt, std::nullopt, 60000, true, __LINE__},
        {std::nullopt, std::nullopt, 59991, false, __LINE__},  // 59991 + 3 + 6 is 60000, not above it
        {std::nullopt, 70000, 60000, false, __LINE__},
    };
    for (const Case& c : cases) {
        SessionOptions opts;
        opts.context_tokens = c.option;
        Table t("gate", Dice::from_list({}));
        t.game.budget.context_tokens = c.game;
        t.session.emplace(t.game, roles(t.model, t.narrator), Dice::from_list({}), opts);
        push_narration(t, "The guard watches.");
        push_narration(t, "He asks your name.");
        push_narration(t, "He lets you wait.", c.reported, 0);
        play_three_turns(t.s());
        if (c.folds) t.model.push(say("Marcus came to the gate."));  // the summary
        push_narration(t, "The gate creaks.");
        const TurnResult turn = t.s().play_turn(kGuard, "I knock.");
        if (turn.summary_call != c.folds) std::cerr << "budget_overrides: the case at line " << c.line << '\n';
        CHECK_EQ(turn.summary_call, c.folds);
        CHECK_EQ(turn.context_estimate, c.reported + est("I knock.") + est("He lets you wait.") -
                                            (c.folds ? est("I approach the gate.") +
                                                                                     est("The guard watches.") -
                                                                                     est("Marcus came to the gate.")
                                                                               : 0));
        CHECK_EQ(t.model.remaining(), std::size_t{0});
        CHECK_EQ(t.narrator.remaining(), std::size_t{0});
    }

    // The ceiling: the option beats the game's.
    for (const bool option : {false, true}) {
        SessionOptions opts;
        if (option) opts.session_tokens = 10000;
        Table t("gate", Dice::from_list({}));
        t.game.budget.session_tokens = 100;
        t.session.emplace(t.game, roles(t.model, t.narrator), Dice::from_list({}), opts);
        t.model.push(narrate("The guard watches."));
        t.narrator.push(counted(say("The guard watches."), 400, 20));  // the narrator's call passes the ceiling
        push_narration(t, "He nods.");
        t.s().play_turn(kGuard, "I approach the gate.");
        const TurnResult turn = t.s().play_turn(kGuard, "I bow.");
        CHECK_EQ(turn.budget_spent, !option);
    }
}

void options_that_cannot_work() {
    const Game game = load_game("gate");
    ScriptedBackend model;
    SessionOptions opts;
    opts.context_tokens = 999;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("context_tokens must be at least 1000, not 999"));
    opts = {};
    opts.session_tokens = 0;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("session_tokens must be at least 1, not 0"));
    opts = {};
    opts.summary_max_tokens = 0;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, model, Dice::from_list({}), opts)),
             std::string("summary_max_tokens must be at least 1, not 0"));
    // The smallest of each is allowed.
    opts = {};
    opts.context_tokens = 1000;
    opts.session_tokens = 1;
    opts.summary_max_tokens = 1;
    Session session(game, model, Dice::from_list({}), opts);
    CHECK_EQ(session.tokens_used(), std::int64_t{0});
    CHECK_EQ(session.summary(), std::string());
}

// ---- Saving and resuming ----

// The eight turns of the saved session. Turn 3's reply reports past the budget of 1000, so turn 4
// folds turn 1; turn 5's does too, so turn 6 folds turns 2 and 3. Turn 5 changes the mood, so the
// fresh part grows between turns 5 and 6, across a resume after turn 5.
const std::vector<std::string> kSavedInputs = {
    "I approach the gate.", "I ask to be let in.", "I wait.",   "I smile.",
    "I insist.",            "I slip away to feed.", "I come back.", "I knock.",
};

void push_saved_turn(Scripted& model, int n) {
    const std::string check = R"(,"pool":["attribute.charisma","skill.persuasion"],"difficulty":2})";
    const std::string attitude = set_args("character.marcus", "attitude", "1");
    const std::string mood = set_args("scene.gate", "mood", R"("tense, and the lamps are turned up")");
    switch (n) {
        case 1:
            model.push(counted(ask({call("t1", "action.rouse", "{" + kMarcus + "}")}, "Marcus calls on the blood."),
                               300, 20));
            model.push(counted(narrate("The Beast stirs."), 400, 20));
            model.narrator.push(say("Marcus calls on the blood.\n\nThe Beast stirs."));  // the narration as it was
            break;
        case 2:
            model.push(counted(ask({call("t2", "action.check", "{" + kMarcus + check)}), 300, 20));
            push_narration(model, "The guard hesitates.", 450, 20);
            break;
        case 3:
            push_narration(model, "Time passes.", 1100, 40);
            break;
        case 4:
            model.push(counted(say("Marcus came to the gate, and the blood stirred."), 500, 20));  // the summary
            model.push(counted(ask({call("t4", "engine.set_value", attitude)}), 300, 10));
            push_narration(model, "He warms to you.", 600, 20);
            break;
        case 5:
            model.push(counted(ask({call("t5", "engine.set_value", mood)}), 300, 10));
            push_narration(model, "The gate groans.", 1150, 30);
            break;
        case 6:
            model.push(counted(say("Marcus came to the gate and asked to be let in; the guard hesitated."), 520,
                               30));  // the summary
            model.push(counted(ask({call("t6", "action.feed", "{" + kMarcus + R"(,"amount":1})")}), 300, 10));
            push_narration(model, "Marcus feeds in the shadows.", 600, 20);
            break;
        case 7:
            push_narration(model, "The guard looks up.", 650, 20);
            break;
        case 8:
            push_narration(model, "The gate opens.", 700, 20);
            break;
    }
}

std::vector<TurnResult> play_saved(Session& session, Scripted& model, int from, int to) {
    std::vector<TurnResult> out;
    for (int n = from; n <= to; ++n) {
        push_saved_turn(model, n);
        out.push_back(session.play_turn(kGuard, kSavedInputs[static_cast<std::size_t>(n - 1)]));
    }
    return out;
}

std::vector<std::string> rendered(const std::vector<Request>& requests, std::size_t from) {
    std::vector<std::string> out;
    for (std::size_t i = from; i < requests.size(); ++i) out.push_back(render(requests[i]));
    return out;
}

void save_and_resume() {
    const Game game = load_game("gate");
    TempDir tmp("context_save_and_resume");
    const fs::path a = tmp / "a";

    // Uninterrupted, noting the summary, the total and the requests sent after each turn.
    Scripted whole_model;
    Session whole(game, whole_model.roles(), Dice::seeded(kSeed), budget_of(1000), a);
    std::vector<TurnResult> whole_turns;
    std::vector<std::string> summary_after;
    std::vector<std::int64_t> tokens_after;
    std::vector<std::size_t> requests_after;
    for (int n = 1; n <= 8; ++n) {
        whole_turns.push_back(play_saved(whole, whole_model, n, n).front());
        summary_after.push_back(whole.summary());
        tokens_after.push_back(whole.tokens_used());
        requests_after.push_back(whole_model.requests().size());
    }
    CHECK_EQ(whole_turns[3].folded_turns, 1);  // turn 4
    CHECK_EQ(whole_turns[5].folded_turns, 2);  // turn 6
    CHECK(!summary_after[4].empty());
    CHECK(summary_after[5] != summary_after[4]);

    // Stop, resume, and play the rest: after turn 5, with one fold in the save and turn 5's change
    // of mood growing the next fresh part across the resume; and after turn 6, with two folds in
    // the save, so that the resume must take the summary and the turns it covers from the last.
    for (const int stop : {5, 6}) {
        const fs::path b = tmp / ("b" + std::to_string(stop));
        {
            Scripted model;
            Session first(game, model.roles(), Dice::seeded(kSeed), budget_of(1000), b);
            play_saved(first, model, 1, stop);
        }
        std::size_t summaries = 0;
        for (const std::string& line : lines_of(read_bytes(b / "log.jsonl"))) {
            if (line.compare(0, 15, R"({"t":"summary",)") == 0) ++summaries;
        }
        CHECK_EQ(summaries, std::size_t(stop == 5 ? 1 : 2));

        const std::size_t done = static_cast<std::size_t>(stop);
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), b, budget_of(1000));
        CHECK_EQ(resumed.summary(), summary_after[done - 1]);  // read back from the save, with no call
        CHECK_EQ(resumed.tokens_used(), tokens_after[done - 1]);
        CHECK(model.requests().empty());
        const std::vector<TurnResult> split = play_saved(resumed, model, stop + 1, 8);

        CHECK_EQ(split.size(), whole_turns.size() - done);
        for (std::size_t i = 0; i < split.size() && done + i < whole_turns.size(); ++i) {
            CHECK_EQ(summary_of(split[i]), summary_of(whole_turns[done + i]));
        }
        // The same requests, the window and the summary in them included, and no extra summary call.
        CHECK(rendered(model.requests(), 0) == rendered(whole_model.requests(), requests_after[done - 1]));
        CHECK_EQ(resumed.summary(), whole.summary());
        CHECK_EQ(resumed.tokens_used(), whole.tokens_used());
        CHECK_EQ(resumed.store().digest(), whole.store().digest());
        CHECK_EQ(read_bytes(b / "log.jsonl"), read_bytes(a / "log.jsonl"));
        CHECK_EQ(read_bytes(b / "snapshot.json"), read_bytes(a / "snapshot.json"));
    }

    // Turn 4's records, in the brief's order: Player; the summary call's Usage and the Summary; the
    // turn's calls, each Usage before its records; Brief, the narrator's Usage and Narration.
    const std::vector<std::string> lines = lines_of(read_bytes(a / "log.jsonl"));
    std::size_t at = 0;
    const std::string smile = R"({"t":"player","turn":4,"player":"character.guard","text":"I smile."})";
    while (at < lines.size() && lines[at] != smile) ++at;
    CHECK(at + 8 < lines.size());
    if (at + 8 >= lines.size()) return;
    CHECK_EQ(lines[at + 1], std::string(R"({"t":"usage","call":"summary","input":500,"output":20})"));
    CHECK_EQ(lines[at + 2],
             std::string(R"({"t":"summary","folded":1,"text":"Marcus came to the gate, and the blood stirred."})"));
    CHECK_EQ(lines[at + 3], std::string(R"({"t":"usage","call":"turn","input":300,"output":10})"));
    CHECK_STARTS(lines[at + 4], R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude")");
    CHECK_EQ(lines[at + 5], std::string(R"({"t":"usage","call":"turn","input":600,"output":20})"));
    CHECK_STARTS(lines[at + 6], R"({"t":"brief","text":"Scene: scene.gate)");
    CHECK_EQ(lines[at + 7], std::string(R"({"t":"usage","call":"narrator","input":0,"output":0})"));
    CHECK_EQ(lines[at + 8], std::string(R"({"t":"narration","text":"He warms to you."})"));
}

// Turn 4 folds, then its own call fails, so the last call in the save is a summary call: a resume
// takes the last reported figure from turn 3's call, as a session that never stopped does.
void resume_after_a_summary_call_was_the_last() {
    const Game game = load_game("gate");
    TempDir tmp("context_summary_last");
    const auto four_turns = [&](Session& session, Scripted& model) {
        push_three_turns(model, model.narrator);
        play_three_turns(session);
        model.push(counted(say("Marcus came to the gate."), 300, 5));  // the summary; then the turn's call throws
        const TurnResult turn = session.play_turn(kGuard, "I knock.");
        CHECK_EQ(turn.folded_turns, 1);
        CHECK_EQ(turn.model_calls, 1);
        CHECK_EQ(turn.notices.size(), std::size_t{1});
    };
    const auto fifth = [](Session& session, Scripted& model) {
        model.push(counted(say("Marcus waited."), 300, 5));  // the summary
        push_narration(model, "The gate creaks.", 700, 30);
        return session.play_turn(kGuard, "I knock again.");
    };

    Scripted whole_model;
    Session whole(game, whole_model.roles(), Dice::seeded(kSeed), budget_of(1000), tmp / "a");
    four_turns(whole, whole_model);
    const TurnResult expected = fifth(whole, whole_model);
    CHECK(expected.summary_call);  // 1140 from turn 3, not the summary call's 305

    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), budget_of(1000), tmp / "b");
        four_turns(first, model);
    }
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), tmp / "b", budget_of(1000));
    CHECK_EQ(summary_of(fifth(resumed, model)), summary_of(expected));
    CHECK_EQ(read_bytes(tmp / "b" / "log.jsonl"), read_bytes(tmp / "a" / "log.jsonl"));
}

void resume_with_a_higher_ceiling() {
    const Game game = load_game("gate");
    TempDir tmp("context_higher_ceiling");
    const fs::path dir = tmp / "save";
    SessionOptions low;
    low.session_tokens = 500;
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), low, dir);
        model.push(narrate("The guard watches."));
        model.narrator.push(counted(say("The guard watches."), 450, 50));  // the narrator's call reaches the ceiling
        first.play_turn(kGuard, "I approach the gate.");
        const TurnResult stopped = first.play_turn(kGuard, "I wait.");
        CHECK(stopped.budget_spent);
    }
    // The stopped turn is written as a turn whose model loop ended: its Player record, an empty
    // Narration, and the snapshot after them; the thinker was not called, so there is no Brief.
    std::vector<std::string> lines = lines_of(read_bytes(dir / "log.jsonl"));
    CHECK_EQ(lines.size(), std::size_t{7});
    if (lines.size() > 2) CHECK_STARTS(lines[2], R"({"t":"brief","text":"Scene: scene.gate)");
    if (lines.size() > 2) lines[2] = "(brief)";
    CHECK(lines == (std::vector<std::string>{
                       R"({"t":"player","turn":1,"player":"character.guard","text":"I approach the gate."})",
                       R"({"t":"usage","call":"turn","input":0,"output":0})",
                       "(brief)",
                       R"({"t":"usage","call":"narrator","input":450,"output":50})",
                       R"({"t":"narration","text":"The guard watches."})",
                       R"({"t":"player","turn":2,"player":"character.guard","text":"I wait."})",
                       R"({"t":"narration","text":""})",
                   }));
    CHECK_EQ(load_save(dir).snapshot.log_position, std::size_t{7});
    {
        // The total is read back from the save, so the same ceiling still holds.
        Scripted model;
        Session again = Session::resume(game, model.roles(), dir, low);
        CHECK_EQ(again.tokens_used(), std::int64_t{500});
        const TurnResult turn = again.play_turn(kGuard, "Hello?");
        CHECK(turn.budget_spent);
        CHECK(model.requests().empty());
    }
    SessionOptions high;
    high.session_tokens = 2000;
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir, high);
    push_narration(model, "The gate opens.", 600, 20);
    const TurnResult turn = resumed.play_turn(kGuard, "I knock.");
    CHECK(!turn.budget_spent);
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.narration, std::string("The gate opens."));
    CHECK_EQ(resumed.tokens_used(), std::int64_t{1120});
    CHECK_EQ(model.requests().size(), std::size_t{1});
    if (model.requests().size() == 1) {
        CHECK_EQ(render_turns(model.requests()[0]), std::string("user text: I approach the gate.\n"
                                                                "assistant text: The guard watches.\n"
                                                                "user text: I wait.\n"
                                                                "assistant text: (no narration)\n"
                                                                "user text: Hello?\n"
                                                                "assistant text: (no narration)\n"
                                                                "user text: I knock.\n"));
    }
}

void a_summary_that_covers_too_many_turns() {
    const Game game = load_game("gate");
    TempDir tmp("context_too_many_turns");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), budget_of(1000), dir);
        push_three_turns(model, model.narrator);
        play_three_turns(first);
        model.push(counted(say("Marcus came to the gate."), 300, 5));  // the summary
        push_narration(model, "The gate creaks.", 700, 30);
        const TurnResult turn = first.play_turn(kGuard, "I knock.");
        CHECK_EQ(turn.folded_turns, 1);
    }
    std::vector<std::string> lines = lines_of(read_bytes(dir / "log.jsonl"));
    std::size_t at = 0;
    while (at < lines.size() && lines[at].compare(0, 15, R"({"t":"summary",)") != 0) ++at;
    CHECK(at < lines.size());
    if (at >= lines.size()) return;
    CHECK_EQ(lines[at], std::string(R"({"t":"summary","folded":1,"text":"Marcus came to the gate."})"));
    lines[at] = replaced(lines[at], "\"folded\":1", "\"folded\":5");
    std::string log;
    for (const std::string& line : lines) log += line + "\n";
    write_bytes(dir / "log.jsonl", log);
    ScriptedBackend model;
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model, dir)),
             "the save does not replay: log line " + std::to_string(at + 1) +
                 ": the summary covers 5 turns, but only 4 came before it");
}

void a_save_with_no_summary_or_usage() {
    // A stage-one save has neither record, nor a Brief record: one is made by taking them out of a new
    // save's log.
    const Game game = load_game("gate");
    TempDir tmp("context_stage_one");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        const std::string initial = read_bytes(dir / "snapshot.json");
        push_narration(model, "The guard watches.", 900, 30);
        first.play_turn(kGuard, "I approach the gate.");
        write_bytes(dir / "snapshot.json", initial);
    }
    std::string log;
    for (const std::string& line : lines_of(read_bytes(dir / "log.jsonl"))) {
        if (line.compare(0, 12, R"({"t":"usage")") != 0 && line.compare(0, 12, R"({"t":"brief")") != 0) {
            log += line + "\n";
        }
    }
    CHECK_EQ(log, std::string("{\"t\":\"player\",\"turn\":1,\"player\":\"character.guard\","
                              "\"text\":\"I approach the gate.\"}\n"
                              "{\"t\":\"narration\",\"text\":\"The guard watches.\"}\n"));
    write_bytes(dir / "log.jsonl", log);

    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(resumed.summary(), std::string());
    CHECK_EQ(resumed.tokens_used(), std::int64_t{0});
    push_narration(model, "He nods.", 950, 10);
    const TurnResult turn = resumed.play_turn(kGuard, "I bow.");
    // No reported figure to start from: the estimate is from the bytes of the request.
    CHECK_EQ(turn.context_estimate, first_estimate(model.requests().at(0)));
    CHECK_EQ(resumed.tokens_used(), std::int64_t{960});
}

}  // namespace

int main() {
    run("layout_of_a_five_turn_session", layout_of_a_five_turn_session);
    run("d20_state_in_the_same_place", d20_state_in_the_same_place);
    run("no_folding_under_budget", no_folding_under_budget);
    run("folding", folding);
    run("a_window_of_two_is_not_folded", a_window_of_two_is_not_folded);
    run("folding_stops_at_three_quarters_of_the_budget", folding_stops_at_three_quarters_of_the_budget);
    run("a_failed_summary", a_failed_summary);
    run("a_summary_that_is_not_utf8", a_summary_that_is_not_utf8);
    run("the_estimate", the_estimate);
    run("a_long_session_stays_within_its_budget", a_long_session_stays_within_its_budget);
    run("the_ceiling", the_ceiling);
    run("the_ceiling_in_the_middle_of_a_turn", the_ceiling_in_the_middle_of_a_turn);
    run("the_ceiling_counts_and_stops_summary_calls", the_ceiling_counts_and_stops_summary_calls);
    run("budget_overrides", budget_overrides);
    run("options_that_cannot_work", options_that_cannot_work);
    run("save_and_resume", save_and_resume);
    run("resume_after_a_summary_call_was_the_last", resume_after_a_summary_call_was_the_last);
    run("resume_with_a_higher_ceiling", resume_with_a_higher_ceiling);
    run("a_summary_that_covers_too_many_turns", a_summary_that_covers_too_many_turns);
    run("a_save_with_no_summary_or_usage", a_save_with_no_summary_or_usage);
    return test_result();
}
