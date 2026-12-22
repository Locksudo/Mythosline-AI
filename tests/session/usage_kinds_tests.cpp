// What each call used, by kind and by model (BRIEF-S7-08, test 2; design section 14, D-113), over
// tests/session/fixtures/made, with canned replies that name two models and report tokens read from a
// cache and written to one. The save's usage lines hold each call's four figures and its model; a turn's
// result holds one entry for each role and model that answered, in the order of their first calls, and
// they add up to the turn's tokens. For a plain turn, whose thinker one model answers and then another;
// for one with a summary call; for a rewrite, whose entries are the replay's alone; and for figures and
// a name a save could not hold.
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

namespace {

using namespace made_test;

const std::string kLarge = "model-large";
const std::string kSmall = "model-small";

// `r` as `model` answers it, with `input` tokens, `cached` and `written` of them read from a cache and
// written to one, and `output`.
Response used(Response r, const std::string& model, int input, int cached, int written, int output) {
    r.model = model;
    r.input_tokens = input;
    r.cached_tokens = cached;
    r.written_tokens = written;
    r.output_tokens = output;
    return r;
}

std::string text_of_usage(const std::vector<RoleUsage>& usage) {
    std::string out;
    for (const RoleUsage& u : usage) {
        out += u.role + " " + u.model + ": " + std::to_string(u.calls) + " calls, fresh " + std::to_string(u.fresh) +
               ", cached " + std::to_string(u.cached) + ", written " + std::to_string(u.written) + ", output " +
               std::to_string(u.output) + "\n";
    }
    return out;
}

// The turn's entries are `expected`, and add up to the turn's tokens.
void check_usage(const TurnResult& turn, const std::vector<RoleUsage>& expected) {
    CHECK_EQ(text_of_usage(turn.usage), text_of_usage(expected));
    CHECK(turn.usage == expected);
    std::int64_t sum = 0;
    for (const RoleUsage& u : turn.usage) sum += u.fresh + u.cached + u.written + u.output;
    CHECK_EQ(sum, turn.tokens_used);
}

// The usage lines of `lines`, in order.
Lines usage_lines(const Lines& lines) {
    Lines out;
    for (const std::string& line : lines) {
        if (starts_with(line, R"({"t":"usage",)")) out.push_back(line);
    }
    return out;
}

// Three calls of the thinker, the second answered by the smaller model, and one failed call of the
// narrator's: only a call that was answered is counted.
void a_plain_turn() {
    TempDir tmp("usage_plain");
    const fs::path dir = tmp / "save";
    const Game game = made_game();
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        model.push(used(ask({call("c1", "engine.look", look_id("character.marcus"))}), kLarge, 1000, 0, 900, 10));
        model.push(used(ask({call("c2", "engine.look", look_id(kAsh))}), kSmall, 1100, 0, 0, 20));
        model.push(used(narrate("Marcus nods."), kLarge, 1200, 900, 250, 30));
        model.narrator.push(used(say("Marcus nods."), kSmall, 300, 100, 0, 40));
        const TurnResult t = session.play_turn(kWren, "I greet Marcus.");
        CHECK(t.notices.empty());
        check_usage(t, {{"thinker", kLarge, 2, 150, 900, 1150, 40},
                        {"thinker", kSmall, 1, 1100, 0, 0, 20},
                        {"narrator", kSmall, 1, 200, 100, 0, 40}});
        CHECK_EQ(t.tokens_used, 1010 + 1120 + 1230 + 340);
        CHECK_EQ(session.tokens_used(), t.tokens_used);
        CHECK_LINES(usage_lines(log_lines(dir)),
                    (Lines{usage_line("turn", 1000, 10, 0, 900, kLarge), usage_line("turn", 1100, 20, 0, 0, kSmall),
                           usage_line("turn", 1200, 30, 900, 250, kLarge),
                           usage_line("narrator", 300, 40, 100, 0, kSmall)}));

        // The narrator cannot be reached: its call used nothing and has no entry and no line.
        const std::size_t before = log_lines(dir).size();
        model.push(used(narrate("Marcus waits."), kLarge, 1300, 1200, 0, 5));
        model.narrator.push_failure("no route to the model");
        const TurnResult failed = session.play_turn(kAsh, "I wait too.");
        CHECK_EQ(failed.notices.size(), std::size_t{1});
        check_usage(failed, {{"thinker", kLarge, 1, 100, 1200, 0, 5}});
        CHECK_LINES(usage_lines(log_lines_from(dir, before)),
                    (Lines{usage_line("turn", 1300, 5, 1200, 0, kLarge)}));
        CHECK_EQ(session.tokens_used(), t.tokens_used + 1305);
    }
    // Read back, the lines are what was written, and the total is the same.
    const LoadedSave saved = load_save(dir);
    std::vector<LogRecord> calls;
    for (const LogRecord& r : saved.records) {
        if (r.type == RecordType::Usage) calls.push_back(r);
    }
    CHECK_EQ(calls.size(), std::size_t{5});
    if (calls.size() == 5) {
        CHECK(calls[2].by_kind);
        CHECK_EQ(calls[2].model, kLarge);
        CHECK_EQ(calls[2].cached_tokens, 900);
        CHECK_EQ(calls[2].written_tokens, 250);
    }
    Scripted model;
    CHECK_EQ(Session::resume(game, model.roles(), dir).tokens_total(), 1010 + 1120 + 1230 + 340 + 1305);
}

// A turn that folds: the summary call is the turn's first, so its entry comes first.
void a_turn_with_a_summary_call() {
    TempDir tmp("usage_summary");
    const fs::path dir = tmp / "save";
    const Game game = made_game();
    SessionOptions opts;
    opts.context_tokens = 1000;
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    Session session(game, ModelRoles{&thinker, &narrator, &summary}, Dice::seeded(kSeed), opts, dir);
    for (int n = 1; n <= 3; ++n) {
        // The third turn's thinker reports more than the budget, so that the fourth folds the first.
        thinker.push(used(narrate("Rain."), kLarge, n == 3 ? 1100 : 100, 0, 0, 10));
        narrator.push(say("Rain."));
        CHECK_EQ(session.play_turn(kWren, "I wait.").folded_turns, 0);
    }
    const std::size_t before = log_lines(dir).size();
    summary.push(used(say("They waited in the rain."), kSmall, 400, 50, 60, 12));
    thinker.push(used(narrate("Still raining."), kLarge, 700, 500, 100, 9));
    narrator.push(used(say("Still raining."), kLarge, 80, 0, 0, 7));
    const std::int64_t total = session.tokens_used();
    const TurnResult t = session.play_turn(kAsh, "I wait as well.");
    CHECK(t.summary_call);
    CHECK_EQ(t.folded_turns, 1);
    check_usage(t, {{"summary", kSmall, 1, 290, 50, 60, 12},
                    {"thinker", kLarge, 1, 100, 500, 100, 9},
                    {"narrator", kLarge, 1, 80, 0, 0, 7}});
    CHECK_EQ(session.tokens_used(), total + 412 + 709 + 87);
    CHECK_LINES(usage_lines(log_lines_from(dir, before)),
                (Lines{usage_line("summary", 400, 12, 50, 60, kSmall), usage_line("turn", 700, 9, 500, 100, kLarge),
                       usage_line("narrator", 80, 7, 0, 0, kLarge)}));
}

// A rewrite: the result's entries are the replay's; the session's count holds the turn's too. One whose
// replay cannot finish, and one ended by an exception, still say what they used.
void a_rewrite() {
    TempDir tmp("usage_rewrite");
    const fs::path dir = tmp / "save";
    const Game game = made_game();
    std::int64_t total = 0;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        model.push(used(narrate("Marcus nods."), kLarge, 1000, 0, 900, 10));
        model.narrator.push(used(say("Marcus nods."), kLarge, 100, 0, 0, 20));
        total = session.play_turn(kWren, "I greet Marcus.").tokens_used;
        CHECK_EQ(total, 1130);

        model.push(used(narrate("Marcus scowls."), kSmall, 1100, 900, 100, 11));
        model.narrator.push(used(say("Marcus scowls."), kLarge, 110, 0, 50, 21));
        const std::size_t before = log_lines(dir).size();
        const CorrectionResult c = session.correct(kWren, 1, "Marcus is in a foul mood.");
        CHECK(c.finished);
        check_usage(c.turn, {{"thinker", kSmall, 1, 100, 900, 100, 11}, {"narrator", kLarge, 1, 60, 0, 50, 21}});
        total += c.turn.tokens_used;
        CHECK_EQ(session.tokens_used(), total);
        CHECK_LINES(usage_lines(log_lines_from(dir, before)),
                    (Lines{usage_line("turn", 1100, 11, 900, 100, kSmall),
                           usage_line("narrator", 110, 21, 0, 50, kLarge)}));

        // The narrator refuses, so the turn stands as it was; what the replay used is told and counted.
        model.push(used(narrate("Marcus shouts."), kLarge, 1200, 1000, 0, 12));
        model.narrator.push(used(say("", StopReason::Refused), kSmall, 120, 0, 0, 0));
        const CorrectionResult refused = session.correct(kWren, 1, "He shouts.");
        CHECK(!refused.finished);
        check_usage(refused.turn, {{"thinker", kLarge, 1, 200, 1000, 0, 12}, {"narrator", kSmall, 1, 120, 0, 0, 0}});
        total += refused.turn.tokens_used;
        CHECK_EQ(session.tokens_used(), total);

        // The front-end fails while the replay's narration reaches it: the exception passes on, the turn
        // stands as it was, and the one call that had been answered is in the count and in the save.
        const std::size_t lines = log_lines(dir).size();
        model.push(used(narrate("Marcus sighs."), kLarge, 1300, 1000, 0, 13));
        model.narrator.push(used(say("Marcus sighs."), kSmall, 130, 0, 0, 23));
        TurnListener listener;
        listener.on_text = [](int, std::string_view) { throw std::runtime_error("the front-end has gone"); };
        CHECK_EQ(ERROR_FROM(std::runtime_error, session.correct(kWren, 1, "He sighs.", listener)),
                 std::string("the front-end has gone"));
        total += 1313;
        CHECK_EQ(session.tokens_used(), total);
        CHECK_EQ(session.tokens_total(), total);
        CHECK_LINES(log_lines_from(dir, lines), (Lines{usage_line("turn", 1300, 13, 1000, 0, kLarge)}));
    }
    Scripted model;
    CHECK_EQ(Session::resume(game, model.roles(), dir).tokens_used(), total);
}

// A dice list that runs out part way through a replay, in a session that is not saved: the call that
// asked for the dice was answered, and stays in the count.
void a_rewrite_out_of_dice() {
    const Game game = made_game();
    Scripted model;
    Session session(game, model.roles(), Dice::from_list({7}));
    const auto rouse = [](const std::string& id) {
        return call(id, "action.rouse", R"({"character":"character.wren"})");
    };
    model.push(used(ask({rouse("c1")}), kLarge, 100, 0, 0, 1));
    push_narration(model, "The blood answers.");
    session.play_turn(kWren, "I call on the blood.");
    CHECK_EQ(session.tokens_used(), 101);
    model.push(used(ask({rouse("r1"), rouse("r2")}), kLarge, 200, 0, 0, 2));
    ERROR_FROM(DiceError, session.correct(kWren, 1, "Twice, not once."));
    CHECK_EQ(session.tokens_used(), 303);
    CHECK_EQ(session.tokens_total(), 303);
    CHECK_EQ(session.latest_turn(), 1);
}

// Figures that do not fit together, and a name that is not valid UTF-8: brought to the nearest a save can
// hold, so that a provider's slip does not end the session.
void figures_that_do_not_fit() {
    TempDir tmp("usage_odd");
    const fs::path dir = tmp / "save";
    const Game game = made_game();
    std::int64_t total = 0;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        model.push(used(ask({call("c1", "engine.look", look_id(kAsh))}), "", 100, 70, 80, 5));
        model.push(used(ask({call("c2", "engine.look", look_id(kAsh))}), "", 100, 170, -5, -1));
        model.push(used(narrate("Ash nods."), "", -100, 10, 10, 5));
        model.narrator.push(used(say("Ash nods."), "half \xC3", 10, -1, -1, 1));
        const TurnResult t = session.play_turn(kWren, "I look at Ash.");
        check_usage(t, {{"thinker", "", 3, 0, 170, 30, 10}, {"narrator", "half \xEF\xBF\xBD", 1, 10, 0, 0, 1}});
        total = t.tokens_used;
        CHECK_EQ(total, 221);
        CHECK_LINES(usage_lines(log_lines(dir)),
                    (Lines{usage_line("turn", 100, 5, 70, 30), usage_line("turn", 100, 0, 100, 0),
                           usage_line("turn", 0, 5), usage_line("narrator", 10, 1, 0, 0, "half \xEF\xBF\xBD")}));
    }
    Scripted model;
    CHECK_EQ(Session::resume(game, model.roles(), dir).tokens_total(), total);
}

}  // namespace

int main() {
    run("a_plain_turn", a_plain_turn);
    run("a_turn_with_a_summary_call", a_turn_with_a_summary_call);
    run("a_rewrite", a_rewrite);
    run("a_rewrite_out_of_dice", a_rewrite_out_of_dice);
    run("figures_that_do_not_fit", figures_that_do_not_fit);
    return test_result();
}
