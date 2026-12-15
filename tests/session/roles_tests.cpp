// A backend for each role (BRIEF-S6-10, test 3), on the gate fixture: a summary call goes to the
// summary's backend, the thinker's calls to the thinker's and the narrator's to the narrator's, in
// a new session and a resumed one; the single-backend constructor answers all three from one queue
// in the order the calls are made; and a missing backend is refused with its words.
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "made.hpp"
#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/model.hpp"
#include "engine/scripted_backend.hpp"
#include "engine/session.hpp"

using namespace made_test;

namespace {

const std::string kGuard = "character.guard";  // the gate fixture's one player character
const std::string kFoldStart = "Fold the turns below into the story so far.";
const std::string kNarratorStart = "You are the narrator of a tabletop role-playing game.";

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

bool is_summary_request(const Request& r) {
    return r.messages.size() == 1 && starts_with(only_text(r.messages[0]), kFoldStart);
}

bool is_narrator_request(const Request& r) {
    return starts_with(r.system, kNarratorStart) && r.tools.empty();
}

bool is_thinker_request(const Request& r) {
    return !r.tools.empty() && r.tools.back().name == "engine.narrate";
}

// Three turns that report little, then one past a context budget of 1000, so that the fourth turn
// folds the first, with its summary call first (as in listener_tests.cpp).
const std::vector<std::string> kInputs = {"I approach the gate.", "I give my name.", "I wait.", "I knock."};

struct Three {
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    ModelRoles roles() { return ModelRoles{&thinker, &narrator, &summary}; }
};

void push_turn(ScriptedBackend& thinker, ScriptedBackend& narrator, const std::string& text, int input, int output) {
    thinker.push(counted(narrate(text), input, output));
    narrator.push(say(text));
}

void each_role_its_own() {
    TempDir tmp("roles_each");
    const fs::path dir = tmp / "save";
    const Game game = load_game("gate");
    SessionOptions opts;
    opts.context_tokens = 1000;
    {
        Three b;
        Session session(game, b.roles(), Dice::seeded(kSeed), opts, dir);
        push_turn(b.thinker, b.narrator, "The guard watches.", 400, 20);
        push_turn(b.thinker, b.narrator, "He asks your name.", 420, 20);
        push_turn(b.thinker, b.narrator, "He lets you wait.", 1100, 40);
        b.summary.push(counted(say("Marcus came to the gate."), 300, 5));
        push_turn(b.thinker, b.narrator, "The gate creaks.", 700, 30);
        std::vector<TurnResult> turns;
        for (const std::string& input : kInputs) turns.push_back(session.play_turn(kGuard, input));
        CHECK(turns.back().summary_call && turns.back().folded_turns == 1);
        CHECK_EQ(session.summary(), std::string("Marcus came to the gate."));
        CHECK_EQ(turns.back().narration, std::string("The gate creaks."));

        CHECK_EQ(b.summary.requests().size(), std::size_t{1});
        for (const Request& r : b.summary.requests()) CHECK(is_summary_request(r));
        CHECK_EQ(b.thinker.requests().size(), std::size_t{4});
        for (const Request& r : b.thinker.requests()) CHECK(is_thinker_request(r) && !is_summary_request(r));
        CHECK_EQ(b.narrator.requests().size(), std::size_t{4});
        for (const Request& r : b.narrator.requests()) CHECK(is_narrator_request(r));
        CHECK_EQ(b.thinker.remaining() + b.narrator.remaining() + b.summary.remaining(), std::size_t{0});
        // Every call's tokens count, the narrator's and the summary's included.
        CHECK_EQ(session.tokens_used(), 420 + 440 + 1140 + 305 + 730);
    }

    // Resumed with backends of its own: each role's calls go to its backend again.
    Three b;
    Session resumed = Session::resume(game, b.roles(), dir, opts);
    CHECK_EQ(resumed.tokens_used(), 420 + 440 + 1140 + 305 + 730);
    push_turn(b.thinker, b.narrator, "Silence.", 600, 10);
    const TurnResult turn = resumed.play_turn(kGuard, "I leave.");
    CHECK_EQ(turn.narration, std::string("Silence."));
    CHECK(!turn.summary_call);
    CHECK_EQ(b.thinker.requests().size(), std::size_t{1});
    CHECK_EQ(b.narrator.requests().size(), std::size_t{1});
    CHECK(b.summary.requests().empty());
}

// One backend for all three roles: it answers every call from one queue, in the order the calls are
// made: the summary call, then the thinker's, then the narrator's.
void one_backend_for_all() {
    const Game game = load_game("gate");
    SessionOptions opts;
    opts.context_tokens = 1000;
    ScriptedBackend model;
    Session session(game, model, Dice::from_list({}), opts);
    push_narration(model, model, "The guard watches.", 400, 20);
    push_narration(model, model, "He asks your name.", 420, 20);
    push_narration(model, model, "He lets you wait.", 1100, 40);
    model.push(counted(say("Marcus came to the gate."), 300, 5));
    push_narration(model, model, "The gate creaks.", 700, 30);
    std::vector<TurnResult> turns;
    for (const std::string& input : kInputs) turns.push_back(session.play_turn(kGuard, input));
    CHECK(turns.back().summary_call && turns.back().folded_turns == 1);
    CHECK_EQ(turns.back().narration, std::string("The gate creaks."));
    CHECK_EQ(model.remaining(), std::size_t{0});

    const std::vector<Request>& sent = model.requests();
    CHECK_EQ(sent.size(), std::size_t{9});
    if (sent.size() != 9) return;
    for (std::size_t i : {0, 2, 4, 7}) CHECK(is_thinker_request(sent[i]));
    for (std::size_t i : {1, 3, 5, 8}) CHECK(is_narrator_request(sent[i]));
    CHECK(is_summary_request(sent[6]));
}

// A missing backend is refused, by the constructor and by resume, with its words.
void a_missing_backend() {
    const Game game = load_game("gate");
    ScriptedBackend a;
    ScriptedBackend b;
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, ModelRoles{nullptr, &a, &b}, Dice::from_list({}))),
             std::string("the thinker's backend is missing"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, ModelRoles{&a, nullptr, &b}, Dice::from_list({}))),
             std::string("the narrator's backend is missing"));
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session(game, ModelRoles{&a, &b, nullptr}, Dice::from_list({}))),
             std::string("the summary's backend is missing"));

    TempDir tmp("roles_missing");
    const fs::path dir = tmp / "save";
    {
        Session session(game, ModelRoles{&a, &b, &a}, Dice::seeded(kSeed), {}, dir);
        push_narration(a, b, "The guard watches.");
        session.play_turn(kGuard, "I wait.");
    }
    CHECK_EQ(ERROR_FROM(std::invalid_argument, Session::resume(game, ModelRoles{&a, nullptr, &a}, dir)),
             std::string("the narrator's backend is missing"));
}

}  // namespace

int main() {
    run("each_role_its_own", each_role_its_own);
    run("one_backend_for_all", one_backend_for_all);
    run("a_missing_backend", a_missing_backend);
    return test_result();
}
