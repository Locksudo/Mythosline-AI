// engine.narrate's checks and the turn around it (BRIEF-S6-10, test 2), on the gate fixture: each
// rejection of choice 4 with its reason, counted towards the retry limit; engine.narrate handled
// after the reply's other calls, and a second one in a reply ignored; a reply with no tool call
// asked once more, and a second ending the turn with no_brief; a thinker cut short; a narrator that
// refuses part-way or cannot be reached; a ceiling the thinker's calls reach, so that the narrator
// is not called; and the limit of eight thinker calls, which the narrator's call is not counted in.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "made.hpp"
#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/model.hpp"
#include "engine/session.hpp"

using namespace made_test;

namespace {

const std::string kGuard = "character.guard";  // the gate fixture's one player character
const std::string kRouse = R"({"character":"character.marcus"})";

const std::string kRefused = "The Storyteller could not continue this turn.";
const std::string kCutShort = "The Storyteller's reply was cut short.";
const std::string kUnreachable = "The Storyteller could not be reached: ";
const std::string kTooManyRejected = "Too many of the Storyteller's requests were refused; the turn has ended.";
const std::string kTooManyCalls = "The Storyteller made too many requests in one turn; the turn has ended.";
const std::string kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";
const std::string kNoBrief = "The Storyteller could not finish this turn.";
const std::string kAskAgain = "Hand over this turn's brief with engine.narrate.";

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

Response with_stop(Response r, StopReason stop) {
    r.stop = stop;
    return r;
}

Response narrate_args(const std::string& args, const std::string& id = "n1") {
    return ask({call(id, "engine.narrate", args)});
}

std::vector<std::string> notice_texts(const TurnResult& turn) {
    std::vector<std::string> out;
    for (const Notice& n : turn.notices) out.push_back(n.text);
    return out;
}

// Writes down the narration's pieces, discards and notices.
struct Heard {
    Lines lines;
    TurnListener listener() {
        TurnListener l;
        l.on_text = [this](int reply, std::string_view piece) {
            lines.push_back("text " + std::to_string(reply) + " \"" + std::string(piece) + "\"");
        };
        l.on_discard = [this](int reply) { lines.push_back("discard " + std::to_string(reply)); };
        l.on_notice = [this](const Notice& n) { lines.push_back("notice " + n.text); };
        return l;
    }
};

// ---- 1. Each rejection, with its reason ----

// One call to engine.narrate with `args`, rejected for `reason`, then a brief that is handed over.
void expect_rejected(const std::string& args, const std::string& reason, int line) {
    Table t("gate", Dice::from_list({}));
    t.model.push(narrate_args(args));
    push_narration(t, "The guard waits.");
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    if (turn.call_results != std::vector<std::string>{rejection(reason)}) {
        std::cerr << "expect_rejected at line " << line << ": " << args << '\n';
    }
    CHECK(turn.call_results == std::vector<std::string>{rejection(reason)});
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK_EQ(turn.applied_calls, 0);
    CHECK_EQ(turn.model_calls, 2);
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.narration, std::string("The guard waits."));
    // The rejection is the call's tool result, as any rejected call's is.
    CHECK_EQ(t.model.requests().size(), std::size_t{2});
    if (t.model.requests().size() == 2) {
        const std::vector<ToolResult> results = results_in(t.model.requests()[1].messages.back());
        CHECK(results.size() == 1 && results[0].call_id == "n1" && results[0].is_error &&
              results[0].content == rejection(reason));
    }
}

#define REJECTED(args, reason) expect_rejected((args), (reason), __LINE__)

void each_rejection() {
    REJECTED("[]", "the arguments are not a JSON object");
    REJECTED("{", "the arguments are not a JSON object");
    REJECTED(R"({"beat":"x","tone":"grim"})", "unknown parameter 'tone'");
    REJECTED(R"({"spoken":["Marcus says: \"No.\""]})", "missing parameter 'beat'");
    REJECTED("{}", "missing parameter 'beat'");
    REJECTED(R"({"beat":3})", "parameter 'beat': expected a text");
    REJECTED(R"({"beat":"x","subtext":["a"]})", "parameter 'subtext': expected a text");
    REJECTED(R"({"beat":" \t\n "})", "parameter 'beat': the beat is empty");
    REJECTED(R"({"beat":"x","spoken":"Marcus says: \"No.\""})", "parameter 'spoken': expected a list of texts");
    REJECTED(R"({"beat":"x","never":[1]})", "parameter 'never': expected a list of texts");
    REJECTED(R"({"beat":"x","spoken":[" "]})", "parameter 'spoken': an item is empty");
    REJECTED(R"({"beat":"x","never":["Name him.",""]})", "parameter 'never': an item is empty");
    // In the order of choice 4: an unknown parameter first, then the beat, then the kinds.
    REJECTED(R"({"tone":"grim","beat":3})", "unknown parameter 'tone'");
    REJECTED(R"({"beat":"","subtext":7})", "parameter 'subtext': expected a text");
    REJECTED(R"({"beat":"","spoken":[""]})", "parameter 'beat': the beat is empty");

    // An empty subtext and empty lists are accepted, and leave their sections out.
    Table t("gate", Dice::from_list({}));
    t.model.push(narrate_args(R"({"beat":"The guard waits.","spoken":[],"subtext":"","never":[]})"));
    t.narrator.push(say("The guard waits."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(turn.call_results.empty());
    CHECK_EQ(turn.rejected_calls, 0);
    CHECK_EQ(turn.brief, std::string("Scene: scene.gate\nPresent: none\nPlayer: I wait.\nResults: none\n\n"
                                     "Beat:\nThe guard waits.\n"));
}

// Rejected calls to engine.narrate count towards the retry limit (3): the fourth ends the turn with
// too_many_rejected and no brief, and the narrator is not called.
void counted_towards_the_retry_limit() {
    Table t("gate", Dice::from_list({}));
    for (int i = 0; i < 4; ++i) t.model.push(narrate_args("{}", "n" + std::to_string(i)));
    t.narrator.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK_EQ(turn.rejected_calls, 4);
    CHECK(notice_texts(turn) == std::vector<std::string>{kTooManyRejected});
    CHECK_EQ(turn.brief, std::string());
    CHECK_EQ(turn.narration, std::string());
    CHECK(t.narrator.requests().empty());

    // Three are not too many: the brief that follows them is handed over.
    Table u("gate", Dice::from_list({}));
    for (int i = 0; i < 3; ++i) u.model.push(narrate_args("{}", "n" + std::to_string(i)));
    push_narration(u, "The guard waits.");
    const TurnResult three = u.s().play_turn(kGuard, "I wait.");
    CHECK_EQ(three.rejected_calls, 3);
    CHECK(three.notices.empty());
    CHECK_EQ(three.narration, std::string("The guard waits."));
}

// ---- 2. The order of a reply's calls ----

// engine.narrate before a call to an action in the same reply: the action is handled first, so its
// result is in the brief; the call to engine.narrate gets no tool result and is not counted.
void narrate_after_the_other_calls() {
    Table t("gate", Dice::from_list({3}));
    t.model.push(ask({call("n1", "engine.narrate", R"({"beat":"Marcus strains."})"),
                      call("c1", "action.rouse", kRouse)}));
    t.narrator.push(say("Marcus strains against the hunger."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK_EQ(turn.applied_calls, 1);
    CHECK_EQ(turn.rejected_calls, 0);
    CHECK_EQ(turn.model_calls, 1);
    CHECK(turn.call_results ==
          std::vector<std::string>{R"({"ok":true,"result":{"die":3,"hunger":3},"rolls":[{"sides":10,"tag":"rouse",)"
                                   R"("dice":[3]}]})"});
    CHECK_EQ(integer_of(t.store(), "character.marcus", "hunger"), 3);
    CHECK(contains(turn.brief, "\nResults:\n- action.rouse: {\"die\":3,\"hunger\":3}\n\nBeat:\nMarcus strains.\n"));
    CHECK_EQ(turn.narration, std::string("Marcus strains against the hunger."));
}

// A second call to engine.narrate in the reply is ignored once one is accepted; one rejected before
// it does not stop a later one from being accepted.
void a_second_narrate_ignored() {
    {
        Table t("gate", Dice::from_list({}));
        t.model.push(ask({call("n1", "engine.narrate", R"({"beat":"First."})"),
                          call("n2", "engine.narrate", R"({"beat":"Second."})")}));
        t.narrator.push(say("First."));
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
        CHECK(turn.call_results.empty());
        CHECK_EQ(turn.applied_calls, 0);
        CHECK_EQ(turn.rejected_calls, 0);
        CHECK(contains(turn.brief, "\nBeat:\nFirst.\n"));
        CHECK(!contains(turn.brief, "Second."));
        CHECK_EQ(t.narrator.requests().size(), std::size_t{1});
    }
    {
        Table t("gate", Dice::from_list({}));
        t.model.push(ask({call("n1", "engine.narrate", "{}"), call("n2", "engine.narrate", R"({"beat":"Second."})")}));
        t.narrator.push(say("Second."));
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
        CHECK(turn.call_results == std::vector<std::string>{rejection("missing parameter 'beat'")});
        CHECK_EQ(turn.rejected_calls, 1);
        CHECK_EQ(turn.model_calls, 1);
        CHECK(contains(turn.brief, "\nBeat:\nSecond.\n"));
        CHECK_EQ(turn.narration, std::string("Second."));
    }
}

// ---- 3. Asked once more ----

void asked_once_more() {
    Table t("gate", Dice::from_list({}));
    t.model.push(say("Let me think about the guard."));
    push_narration(t, "The guard nods.");
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(turn.notices.empty());
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(turn.narration, std::string("The guard nods."));
    CHECK_EQ(turn.thinker_text, std::string("Let me think about the guard."));
    CHECK_EQ(t.model.requests().size(), std::size_t{2});
    if (t.model.requests().size() == 2) {
        const std::vector<Message>& first = t.model.requests()[0].messages;
        const std::vector<Message>& again = t.model.requests()[1].messages;
        // The first request's messages, then the reply, then the one message of choice 6.
        CHECK_EQ(again.size(), first.size() + 2);
        if (again.size() == first.size() + 2) {
            const Message& reply = again[again.size() - 2];
            CHECK(reply.role == Role::Assistant);
            CHECK_EQ(only_text(reply), std::string("Let me think about the guard."));
            const Message& ask_again = again.back();
            CHECK(ask_again.role == Role::User);
            CHECK_EQ(ask_again.blocks.size(), std::size_t{1});
            CHECK_EQ(only_text(ask_again), kAskAgain);
        }
    }
}

// A second reply with no tool call ends the thinker's part with no_brief, and the narrator is not
// called.
void no_brief() {
    Table t("gate", Dice::from_list({}));
    t.model.push(say("The guard."));
    t.model.push(say("Still the guard."));
    t.narrator.push(say("Never sent."));
    Heard heard;
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.", heard.listener());
    CHECK(notice_texts(turn) == std::vector<std::string>{kNoBrief});
    CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::NoBrief);
    CHECK_LINES(heard.lines, (Lines{"notice " + kNoBrief}));
    CHECK_EQ(turn.model_calls, 2);
    CHECK_EQ(turn.brief, std::string());
    CHECK_EQ(turn.thinker_text, std::string("The guard.\n\nStill the guard."));
    CHECK_EQ(turn.narration, std::string());
    CHECK(t.narrator.requests().empty());
}

// ---- 4. The thinker's other stops ----

// Cut short: its calls are not handled, and the turn ends with cut_short alone.
void thinker_cut_short() {
    Table t("gate", Dice::from_list({3}));
    t.model.push(with_stop(ask({call("c1", "action.rouse", kRouse), call("n1", "engine.narrate", R"({"beat":"x"})")}),
                           StopReason::MaxTokens));
    t.narrator.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(notice_texts(turn) == std::vector<std::string>{kCutShort});
    CHECK_EQ(turn.applied_calls, 0);
    CHECK(turn.call_results.empty());
    CHECK_EQ(integer_of(t.store(), "character.marcus", "hunger"), 2);
    CHECK_EQ(turn.brief, std::string());
    CHECK_EQ(turn.narration, std::string());
    CHECK(t.narrator.requests().empty());
}

// ---- 5. The narrator's stops ----

void narrator_refused_and_unreachable() {
    {
        // Refused part-way: what was streamed is discarded, and the turn has no narration.
        Table t("gate", Dice::from_list({}));
        t.model.push(narrate("The guard turns away."));
        t.narrator.push(say("The guard turns", StopReason::Refused));
        Heard heard;
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.", heard.listener());
        CHECK_LINES(heard.lines, (Lines{R"(text 2 "The ")", R"(text 2 "guard ")", R"(text 2 "turns")", "discard 2",
                                        "notice " + kRefused}));
        CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::Refused);
        CHECK_EQ(turn.narration, std::string());
        CHECK(contains(turn.brief, "\nBeat:\nThe guard turns away.\n"));
    }
    {
        // Unreachable: nothing was streamed, so nothing is discarded, and the turn is put back
        // (BRIEF-S7-09).
        Table t("gate", Dice::from_list({}));
        t.model.push(narrate("The guard turns away."));
        Heard heard;
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.", heard.listener());
        const std::string unreachable = kUnreachable + "scripted replies exhausted";
        CHECK_LINES(heard.lines, (Lines{"notice " + unreachable}));
        CHECK(turn.notices.size() == 1 && turn.notices[0].kind == NoticeKind::ModelUnreachable);
        CHECK_EQ(turn.narration, std::string());
        CHECK(turn.put_back);
        CHECK_EQ(turn.brief, std::string());
        CHECK_EQ(t.narrator.requests().size(), std::size_t{1});
    }
}

// ---- 6. The ceiling ----

// The thinker's calls reach the session's ceiling: the brief is written, but the narrator is not
// called, and the turn is spent.
void ceiling_reached_by_the_thinker() {
    SessionOptions opts;
    opts.session_tokens = 100;
    Table t("gate", Dice::from_list({}), opts);
    t.model.push(counted(narrate("The guard waits."), 90, 10));
    t.narrator.push(say("Never sent."));
    const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
    CHECK(notice_texts(turn) == std::vector<std::string>{kBudgetSpent});
    CHECK(turn.budget_spent);
    CHECK_EQ(turn.tokens_used, 100);
    CHECK(contains(turn.brief, "\nBeat:\nThe guard waits.\n"));
    CHECK_EQ(turn.narration, std::string());
    CHECK(t.narrator.requests().empty());
}

// ---- 7. The limit of model calls ----

// The thinker may be called eight times in a turn; the narrator's call is not counted.
void the_limit_of_calls() {
    {
        // Seven paused replies, then the brief at the eighth call: the narrator is still called.
        Table t("gate", Dice::from_list({}));
        for (int i = 0; i < 7; ++i) t.model.push(say("Thinking. ", StopReason::Paused));
        push_narration(t, "The guard waits.");
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
        CHECK(turn.notices.empty());
        CHECK_EQ(turn.model_calls, 8);
        CHECK_EQ(turn.narration, std::string("The guard waits."));
        CHECK_EQ(t.narrator.requests().size(), std::size_t{1});
    }
    {
        // Eight paused replies: the turn ends with too_many_calls before a ninth call, with no brief.
        Table t("gate", Dice::from_list({}));
        for (int i = 0; i < 8; ++i) t.model.push(say("Thinking. ", StopReason::Paused));
        push_narration(t, "Never sent.");
        const TurnResult turn = t.s().play_turn(kGuard, "I wait.");
        CHECK(notice_texts(turn) == std::vector<std::string>{kTooManyCalls});
        CHECK_EQ(turn.model_calls, 8);
        CHECK_EQ(t.model.requests().size(), std::size_t{8});
        CHECK_EQ(turn.brief, std::string());
        CHECK_EQ(turn.narration, std::string());
        CHECK(t.narrator.requests().empty());
    }
}

}  // namespace

int main() {
    run("each_rejection", each_rejection);
    run("counted_towards_the_retry_limit", counted_towards_the_retry_limit);
    run("narrate_after_the_other_calls", narrate_after_the_other_calls);
    run("a_second_narrate_ignored", a_second_narrate_ignored);
    run("asked_once_more", asked_once_more);
    run("no_brief", no_brief);
    run("thinker_cut_short", thinker_cut_short);
    run("narrator_refused_and_unreachable", narrator_refused_and_unreachable);
    run("ceiling_reached_by_the_thinker", ceiling_reached_by_the_thinker);
    run("the_limit_of_calls", the_limit_of_calls);
    return test_result();
}
