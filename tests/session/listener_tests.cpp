// The session listener and notice kinds (BRIEF-S3-04): what a listener is told as a turn is played,
// in the order things happen, and that a turn plays exactly the same with no listener. Since stage
// six (BRIEF-S6-10) only the narrator's reply is streamed, numbered one past the thinker's calls; the
// thinker's replies are never streamed.
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "support.hpp"
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/script_host.hpp"
#include "engine/session.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

using namespace session_test;

namespace {

using Lines = std::vector<std::string>;

constexpr std::uint64_t kSeed = 2026;
const std::string kMarcus = R"("character":"character.marcus")";
const std::string kGuard = "character.guard";  // the gate fixture's one player character
// A Rouse check on Marcus that rolls a 3, as the recorder writes it.
const std::string kRouse =
    R"(action action.rouse {"character":"character.marcus"} {"die":3,"hunger":3} roll rouse 1d10 [3])";

// The seven notices' fixed texts (design section 15).
const std::string kRefused = "The Storyteller could not continue this turn.";
const std::string kCutShort = "The Storyteller's reply was cut short.";
const std::string kUnreachable = "The Storyteller could not be reached: ";
const std::string kTooManyRejected = "Too many of the Storyteller's requests were refused; the turn has ended.";
const std::string kTooManyCalls = "The Storyteller made too many requests in one turn; the turn has ended.";
const std::string kNoBrief = "The Storyteller could not finish this turn.";
const std::string kSummaryFailed =
    "The story so far could not be summarised; earlier turns are sent in full this turn.";
const std::string kBudgetSpent =
    "The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.";
const std::string kExhausted = kUnreachable + "scripted replies exhausted";

const char* notice_kind(NoticeKind kind) {
    switch (kind) {
        case NoticeKind::Refused: return "Refused";
        case NoticeKind::CutShort: return "CutShort";
        case NoticeKind::ModelUnreachable: return "ModelUnreachable";
        case NoticeKind::TooManyRejected: return "TooManyRejected";
        case NoticeKind::TooManyCalls: return "TooManyCalls";
        case NoticeKind::SummaryFailed: return "SummaryFailed";
        case NoticeKind::BudgetSpent: return "BudgetSpent";
        case NoticeKind::NoBrief: return "NoBrief";
        case NoticeKind::RewriteFailed: return "RewriteFailed";
    }
    return "?";
}

const char* op_name(OpType type) {
    switch (type) {
        case OpType::Set: return "set";
        case OpType::Adjust: return "adjust";
        case OpType::Add: return "add";
        case OpType::Remove: return "remove";
        case OpType::Create: return "create";
    }
    return "?";
}

std::string dice_text(const std::vector<int>& dice) {
    std::string out = "[";
    for (std::size_t i = 0; i < dice.size(); ++i) out += (i > 0 ? ", " : "") + std::to_string(dice[i]);
    return out + "]";
}

std::string notice_line(const Notice& n) {
    return std::string("notice ") + notice_kind(n.kind) + " " + n.text;
}

// Records every call a listener receives as one line of text, such as `text 1 "Marcus "`.
struct Recorder {
    Lines lines;

    // A listener with every member set, each adding its line. The recorder must outlive it.
    TurnListener listener() {
        TurnListener l;
        l.on_summarising = [this](int turns) { lines.push_back("summarising " + std::to_string(turns)); };
        l.on_text = [this](int reply, std::string_view piece) {
            lines.push_back("text " + std::to_string(reply) + " \"" + std::string(piece) + "\"");
        };
        l.on_discard = [this](int reply) { lines.push_back("discard " + std::to_string(reply)); };
        l.on_action = [this](const AppliedAction& a) {
            std::string line = "action " + a.name + " " + a.args_json + " " + a.result_json;
            for (const RollRecord& r : a.rolls) {
                line += " roll " + r.tag + " " + std::to_string(r.count) + "d" + std::to_string(r.sides) + " " +
                        dice_text(r.dice);
            }
            lines.push_back(line);
        };
        l.on_operation = [this](const Op& op, const Value& now) {
            lines.push_back(std::string("operation ") + op_name(op.type) + " " + op.entity + "." + op.value + " " +
                            to_display(op.arg) + " -> " + to_display(now));
        };
        l.on_notice = [this](const Notice& n) { lines.push_back(notice_line(n)); };
        return l;
    }

    // The lines that start with `prefix`, in order.
    Lines starting(std::string_view prefix) const {
        Lines out;
        for (const std::string& line : lines) {
            if (line.compare(0, prefix.size(), prefix) == 0) out.push_back(line);
        }
        return out;
    }
};

void check_lines(const Lines& got, const Lines& expected, const char* expr, const char* file, int line) {
    if (got == expected) return;
    engine_test::fail(expr, file, line);
    std::cerr << "    got:\n";
    for (const std::string& l : got) std::cerr << "      " << l << '\n';
    std::cerr << "    expected:\n";
    for (const std::string& l : expected) std::cerr << "      " << l << '\n';
}

#define CHECK_LINES(got, expected) check_lines((got), (expected), #got " == " #expected, __FILE__, __LINE__)

// The turn's notices as the recorder writes them.
Lines notice_lines(const TurnResult& turn) {
    Lines out;
    for (const Notice& n : turn.notices) out.push_back(notice_line(n));
    return out;
}

// Everything a turn result holds, so that two can be compared.
std::string describe(const TurnResult& turn) {
    std::string out = "narration=" + turn.narration + "\nnotices=";
    for (const Notice& n : turn.notices) out += "[" + notice_line(n) + "]";
    out += "\ncall_results=";
    for (const std::string& r : turn.call_results) out += "[" + r + "]";
    out += "\napplied=" + std::to_string(turn.applied_calls) + " rejected=" + std::to_string(turn.rejected_calls) +
           " calls=" + std::to_string(turn.model_calls) + " summary_call=" + (turn.summary_call ? "1" : "0") +
           " folded=" + std::to_string(turn.folded_turns) + " estimate=" + std::to_string(turn.context_estimate) +
           " tokens=" + std::to_string(turn.tokens_used) + " spent=" + (turn.budget_spent ? "1" : "0") + "\n";
    return out;
}

// ---- A model that can fail part-way ----

// Stands in for the model: canned replies, passed on through a ScriptedBackend (which passes their
// text in pieces, a piece ending after each space, when it is given a function), and failures that
// pass some pieces and then throw ModelError. Records every request and whether each call was given
// a text function. With nothing left it throws ModelError("scripted replies exhausted").
class Backend : public ModelBackend {
public:
    void push(Response r) { steps_.emplace_back(std::move(r)); }

    // The next call passes `pieces` to its text function, if it was given one, then throws
    // ModelError(`error`).
    void fail(Lines pieces, std::string error) { steps_.emplace_back(Failure{std::move(pieces), std::move(error)}); }

    // From now on each call also adds a line to `lines` as it starts: `call` if it was given no
    // text function, `call streamed` if it was given one, so that a check can place the calls
    // among a recorder's lines.
    void log_to(Lines* lines) { log_ = lines; }

    Response complete(const Request& req, const TextFunction& on_text) override {
        given_.push_back(static_cast<bool>(on_text));
        if (log_ != nullptr) log_->push_back(on_text ? "call streamed" : "call");
        requests_.push_back(req);
        if (steps_.empty()) throw ModelError("scripted replies exhausted");
        Step step = std::move(steps_.front());
        steps_.pop_front();
        if (const auto* failure = std::get_if<Failure>(&step)) {
            if (on_text) {
                for (const std::string& piece : failure->pieces) on_text(piece);
            }
            throw ModelError(failure->error);
        }
        scripted_.push(std::get<Response>(std::move(step)));
        return scripted_.complete(req, on_text);
    }

    const std::vector<bool>& given() const { return given_; }
    const std::vector<Request>& requests() const { return requests_; }
    std::size_t remaining() const { return steps_.size(); }

private:
    struct Failure {
        Lines pieces;
        std::string error;
    };
    using Step = std::variant<Response, Failure>;

    std::deque<Step> steps_;
    ScriptedBackend scripted_;
    std::vector<bool> given_;
    std::vector<Request> requests_;
    Lines* log_ = nullptr;
};

// A fixture game, two of the backends above and a session over them, kept in one place so that the
// session's pointers stay valid: `model` answers the thinker's and the summary calls, `narrator` the
// narrator's (BRIEF-S6-10).
struct Bench {
    Game game;
    Backend model;
    Backend narrator;
    std::optional<Session> session;

    Bench(const std::string& fixture, Dice dice, SessionOptions opts = {}, const fs::path& save_dir = {})
        : game(load_game(fixture)) {
        session.emplace(game, ModelRoles{&model, &narrator, &model}, std::move(dice), std::move(opts), save_dir);
    }
    Bench(const Bench&) = delete;
    Bench& operator=(const Bench&) = delete;

    Session& s() { return *session; }
    const Store& store() const { return session->store(); }
};

Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// A narration (BRIEF-S6-10, choice 14): the thinker's call to engine.narrate, reporting `input` and
// `output` tokens as the reply it stands for did, and the narrator's reply `text`, reporting none.
void push_narration(Bench& b, const std::string& text, int input = 0, int output = 0) {
    b.model.push(counted(narrate(text), input, output));
    b.narrator.push(say(text));
}

// A narrator's reply that stops as `stop` does, after the thinker's call to engine.narrate (choice 14:
// a refused or cut-short reply moves to the narrator).
void push_narrator_stop(Bench& b, const std::string& text, StopReason stop) {
    b.model.push(narrate(text));
    b.narrator.push(say(text, stop));
}

// A narrator's call that passes `pieces` and then fails, after the thinker's call to engine.narrate.
void push_narrator_failure(Bench& b, Lines pieces, std::string error) {
    std::string beat;
    for (const std::string& piece : pieces) beat += piece;
    b.model.push(narrate(beat.empty() ? std::string("Nothing.") : beat));
    b.narrator.fail(std::move(pieces), std::move(error));
}

SessionOptions budget_of(std::int64_t context_tokens) {
    SessionOptions opts;
    opts.context_tokens = context_tokens;
    return opts;
}

std::string set_args(const std::string& entity, const std::string& value, const std::string& to) {
    return R"({"entity":")" + entity + R"(","value":")" + value + R"(","to":)" + to + "}";
}

// Three turns that report little, then one that reports past a context budget of 1000: with a
// window of three, the next turn folds the first (as in context_tests.cpp).
const Lines kThreeInputs = {"I approach the gate.", "I give my name.", "I wait."};

void push_three_turns(Bench& b) {
    push_narration(b, "The guard watches.", 400, 20);
    push_narration(b, "He asks your name.", 420, 20);
    push_narration(b, "He lets you wait.", 1100, 40);
}

void play_three_turns(Session& session) {
    for (const std::string& input : kThreeInputs) session.play_turn(kGuard, input);
}

// Four turns, the fourth reporting past the budget, as in context_tests.cpp's folding().
const Lines kFourInputs = {"I approach the gate.", "I give my name.", "I wait.", "I wait longer."};

void play_four_turns(Session& session) {
    for (const std::string& input : kFourInputs) session.play_turn(kGuard, input);
}

// Every file of a save, by its path inside the save's directory.
std::map<std::string, std::string> files_in(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(dir)) {
        if (entry.is_regular_file()) out[fs::relative(entry.path(), dir).generic_string()] = read_bytes(entry.path());
    }
    return out;
}

// ---- 1. Nothing changes without a listener ----

// Seven turns over the gate: a call to an action and a direct write; a refusal; a reply cut short;
// a fold, then a pause; a failure part-way through a reply; a rejected call; and a spent ceiling.
// The refusal, the reply cut short and the failure are the narrator's; the sixth turn's narrator
// call takes the total past the ceiling, so that the seventh is stopped.
const Lines kSevenInputs = {"I steady myself.", "I bite the guard.", "I wait.",     "I knock.",
                            "I step in.",       "I fly.",            "I wait again."};

void push_seven_turns(Bench& b) {
    b.model.push(counted(ask({call("c1", "action.rouse", "{" + kMarcus + "}"),
                              call("c2", "engine.set_value", set_args("character.guard", "attitude", "-1"))},
                             "Marcus calls on the blood. "),
                         300, 10));
    b.model.push(counted(narrate("The Beast stirs."), 400, 20));
    b.narrator.push(say("Marcus calls on the blood. \n\nThe Beast stirs."));
    b.model.push(counted(narrate("I will not do that."), 420, 20));
    b.narrator.push(say("I will not do that.", StopReason::Refused));
    b.model.push(counted(narrate("The guard begins to"), 1100, 40));
    b.narrator.push(say("The guard begins to", StopReason::MaxTokens));
    b.model.push(counted(say("Marcus came to the gate."), 300, 5));  // the summary
    b.model.push(counted(say("Let me think. ", StopReason::Paused), 500, 10));
    b.model.push(counted(narrate("The gate opens."), 600, 20));
    b.narrator.push(say("Let me think. \n\nThe gate opens."));
    push_narrator_failure(b, {"The ", "floor "}, "connection dropped");
    b.model.push(counted(ask({call("c3", "action.fly", "{}")}, "He hesitates. "), 1000, 5));
    b.model.push(narrate("Night falls."));
    b.narrator.push(counted(say("He hesitates. \n\nNight falls."), 1000, 5));
}

struct Run {
    std::vector<TurnResult> turns;
    std::string digest;
    std::vector<std::string> requests;  // each request the model was sent, then each the narrator was, rendered
    std::map<std::string, std::string> save;
};

Run play_seven(const fs::path& dir, const TurnListener* listener) {
    SessionOptions opts = budget_of(1000);
    opts.session_tokens = 5000;
    Run run;
    {
        Bench b("gate", Dice::seeded(kSeed), opts, dir);
        push_seven_turns(b);
        for (const std::string& input : kSevenInputs) {
            run.turns.push_back(listener != nullptr ? b.s().play_turn(kGuard, input, *listener)
                                                    : b.s().play_turn(kGuard, input));
        }
        run.digest = b.store().digest();
        for (const Request& r : b.model.requests()) run.requests.push_back(render(r));
        for (const Request& r : b.narrator.requests()) run.requests.push_back(render(r));
        CHECK_EQ(b.model.remaining(), std::size_t{0});
        CHECK_EQ(b.narrator.remaining(), std::size_t{0});
    }
    run.save = files_in(dir);  // once the session has closed its log
    return run;
}

void nothing_changes_without_a_listener() {
    TempDir tmp("listener_same");
    const Run plain = play_seven(tmp / "plain", nullptr);
    Recorder r;
    const TurnListener listener = r.listener();
    const Run heard = play_seven(tmp / "heard", &listener);

    CHECK_EQ(plain.turns.size(), kSevenInputs.size());
    CHECK_EQ(heard.turns.size(), plain.turns.size());
    for (std::size_t i = 0; i < plain.turns.size() && i < heard.turns.size(); ++i) {
        CHECK_EQ(describe(heard.turns[i]), describe(plain.turns[i]));
    }
    CHECK_EQ(heard.digest, plain.digest);
    CHECK(heard.requests == plain.requests);
    CHECK(heard.save == plain.save);
    CHECK(!plain.save.empty());

    // The turns are the ones intended, and the listener was told of each kind of thing.
    if (plain.turns.size() == kSevenInputs.size()) {
        CHECK_EQ(plain.turns[0].applied_calls, 2);
        CHECK_EQ(plain.turns[0].narration, std::string("Marcus calls on the blood. \n\nThe Beast stirs."));
        CHECK(plain.turns[5].notices.empty());
        CHECK(plain.turns[3].summary_call && plain.turns[3].folded_turns == 1);
        CHECK(plain.turns[4].notices ==
              (std::vector<Notice>{{NoticeKind::ModelUnreachable, kUnreachable + "connection dropped"}}));
        CHECK_EQ(plain.turns[5].rejected_calls, 1);
        CHECK(plain.turns[6].budget_spent);
    }
    CHECK_LINES(r.starting("summarising"), (Lines{"summarising 1"}));
    CHECK_LINES(r.starting("discard"), (Lines{"discard 2", "discard 2"}));
    CHECK_EQ(r.starting("action").size(), std::size_t{1});
    CHECK_EQ(r.starting("operation").size(), std::size_t{2});
    CHECK_LINES(r.starting("notice"),
                (Lines{"notice Refused " + kRefused, "notice CutShort " + kCutShort,
                       "notice ModelUnreachable " + kUnreachable + "connection dropped",
                       "notice BudgetSpent " + kBudgetSpent}));
}

// ---- 2. Pieces ----

void pieces() {
    {
        // The narration is the reply one past the thinker's one call.
        Bench b("gate", Dice::from_list({}));
        push_narration(b, "Marcus turns the letter over.");
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I read.", r.listener());
        CHECK_LINES(r.lines, (Lines{R"(text 2 "Marcus ")", R"(text 2 "turns ")", R"(text 2 "the ")",
                                    R"(text 2 "letter ")", R"(text 2 "over.")"}));
        CHECK_EQ(turn.narration, std::string("Marcus turns the letter over."));
        CHECK(b.model.given() == std::vector<bool>{false});
        CHECK(b.narrator.given() == std::vector<bool>{true});
    }
    {
        // The thinker's text is not streamed: the action comes first, then the narration.
        Bench b("gate", Dice::from_list({3}));
        b.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "You knock. "));
        b.model.push(narrate("The door opens."));
        b.narrator.push(say("You knock. \n\nThe door opens."));
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK_LINES(r.lines,
                    (Lines{kRouse, "operation adjust character.marcus.hunger 1 -> 3", R"(text 3 "You ")",
                           R"(text 3 "knock. ")", "text 3 \"\n\nThe \"", R"(text 3 "door ")", R"(text 3 "opens.")"}));
        CHECK_EQ(turn.narration, std::string("You knock. \n\nThe door opens."));
        CHECK_EQ(turn.thinker_text, std::string("You knock. "));
        CHECK(b.model.given() == (std::vector<bool>{false, false}));
        CHECK(b.narrator.given() == std::vector<bool>{true});
    }
    {
        // Each piece is made valid as the narration is, so the pieces still join to the narration;
        // an empty piece is not passed on.
        Bench b("gate", Dice::from_list({}));
        b.model.push(narrate("A coffee."));
        b.narrator.push(say("caf\xe9 au lait"));
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I order.", r.listener());
        CHECK_LINES(r.lines, (Lines{"text 2 \"caf\xEF\xBF\xBD \"", R"(text 2 "au ")", R"(text 2 "lait")"}));
        CHECK_EQ(turn.narration, std::string("caf\xEF\xBF\xBD au lait"));

        push_narrator_failure(b, {"", "The ", ""}, "connection dropped");
        Recorder again;
        b.s().play_turn(kGuard, "Again.", again.listener());
        CHECK_LINES(again.lines, (Lines{R"(text 2 "The ")", "discard 2",
                                        "notice ModelUnreachable " + kUnreachable + "connection dropped"}));
    }
}

// ---- 3. The order of a full turn ----

void order_of_a_full_turn() {
    // Marcus: Composure 3 and Hunger 2, so one normal die and two Hunger dice; one success against 2
    // fails, so Willpower falls by one and Hunger rises twice. The Thrall has no Willpower left, so
    // its check fails the whole action after rolling its one Hunger die.
    Bench b("vigil", Dice::from_list({7, 3, 2, 5}));
    const std::string spaced = R"({ "character": "character.marcus", "difficulty": 2 })";
    b.model.push(ask({call("c1", "action.resist", spaced), call("c2", "action.fly", "{}"),
                      call("c3", "action.resist", R"({"character":"character.marcus","difficulty":0})"),
                      call("c4", "action.resist", R"({"character":"character.thrall","difficulty":1})"),
                      call("c5", "engine.set_value", set_args("character.marcus", "attitude", R"("-2")"))}));
    push_narration(b, "The Beast subsides.");
    Recorder r;
    const TurnResult turn = b.s().play_turn("character.marcus", "I hold on.", r.listener());  // vigil's player
    CHECK_LINES(r.lines,
                (Lines{"action action.resist " + spaced +
                           R"( {"passed":false,"successes":1} roll normal 1d10 [7] roll hunger 2d10 [3, 2])",
                       "operation adjust character.marcus.willpower -1 -> 4",
                       "operation adjust character.marcus.hunger 1 -> 3",
                       "operation adjust character.marcus.hunger 1 -> 4",
                       "operation set character.marcus.attitude -2 -> -2", R"(text 3 "The ")", R"(text 3 "Beast ")",
                       R"(text 3 "subsides.")"}));
    CHECK_EQ(turn.applied_calls, 2);
    CHECK_EQ(turn.rejected_calls, 3);
    CHECK_EQ(turn.call_results.size(), std::size_t{5});
    if (!turn.call_results.empty()) {
        CHECK_EQ(turn.call_results[0], std::string(R"({"ok":true,"result":{"passed":false,"successes":1},"rolls":[)"
                                                   R"({"sides":10,"tag":"normal","dice":[7]},)"
                                                   R"({"sides":10,"tag":"hunger","dice":[3,2]}]})"));
    }
    CHECK_EQ(integer_of(b.store(), "character.marcus", "willpower"), 4);
    CHECK_EQ(integer_of(b.store(), "character.marcus", "hunger"), 4);
    CHECK_EQ(integer_of(b.store(), "character.marcus", "attitude"), -2);
    CHECK_EQ(integer_of(b.store(), "character.thrall", "hunger"), 1);
}

// The calls the brief lists as rejected send nothing: text a script wrote that is not valid UTF-8,
// and an engine.set_value on a value the Storyteller may not set.
void rejected_calls_send_nothing() {
    Bench b("gate", Dice::from_list({4}));
    b.model.push(ask({call("c1", "action.nickname", R"({"character":"character.guard","name":"Ærin"})"),
                      call("c2", "engine.set_value", set_args("character.marcus", "hunger", R"("0")"))},
                     "Names are traded. "));
    b.model.push(narrate("The guard shrugs."));
    b.narrator.push(say("Names are traded. \n\nThe guard shrugs."));
    Recorder r;
    const TurnResult turn = b.s().play_turn(kGuard, "We trade names.", r.listener());
    CHECK_LINES(r.lines, (Lines{R"(text 3 "Names ")", R"(text 3 "are ")", R"(text 3 "traded. ")",
                                "text 3 \"\n\nThe \"", R"(text 3 "guard ")", R"(text 3 "shrugs.")"}));
    CHECK_EQ(turn.rejected_calls, 2);
    CHECK_EQ(turn.applied_calls, 0);
}

// The opposite check: a d20 attack reaches the listener the same way, with one roll of 20 sides.
void a_d20_attack() {
    Bench b("crypt", Dice::from_list({15, 4}));
    b.model.push(ask({call("c1", "action.attack", R"({"target":"character.goblin","bonus":2})")}));
    push_narration(b, "Down it goes.");
    Recorder r;
    b.s().play_turn("character.goblin", "I attack the goblin.", r.listener());  // crypt's player
    CHECK_LINES(r.lines, (Lines{R"(action action.attack {"target":"character.goblin","bonus":2} )"
                                R"({"damage":4,"hit":true,"total":17} roll attack 1d20 [15] roll damage 1d6 [4])",
                                "operation adjust character.goblin.hit_points -4 -> 3", R"(text 3 "Down ")",
                                R"(text 3 "it ")", R"(text 3 "goes.")"}));
}

// ---- 4. Refused ----

void refused() {
    {
        // The narrator refuses part way through its reply, which is dropped.
        Bench b("gate", Dice::from_list({}));
        push_narrator_stop(b, "I will not.", StopReason::Refused);
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I bite the guard.", r.listener());
        CHECK_LINES(r.lines, (Lines{R"(text 2 "I ")", R"(text 2 "will ")", R"(text 2 "not.")", "discard 2",
                                    "notice Refused " + kRefused}));
        CHECK_EQ(turn.narration, std::string());
    }
    {
        // The thinker refuses, with no text and then with some: nothing of it was streamed, so
        // nothing is discarded, and the narrator is not called.
        Bench b("gate", Dice::from_list({}));
        Response silent;
        silent.stop = StopReason::Refused;
        b.model.push(std::move(silent));
        Recorder r;
        b.s().play_turn(kGuard, "I bite the guard.", r.listener());
        CHECK_LINES(r.lines, (Lines{"notice Refused " + kRefused}));

        b.model.push(say("I will not.", StopReason::Refused));
        Recorder again;
        const TurnResult turn = b.s().play_turn(kGuard, "I bite the guard again.", again.listener());
        CHECK_LINES(again.lines, (Lines{"notice Refused " + kRefused}));
        CHECK_EQ(turn.thinker_text, std::string());
        CHECK(b.narrator.requests().empty());
    }
    {
        // The narration is dropped, and the action applied before it stands (D-029). The thinker's
        // text was never narration, so the turn has none.
        Bench b("gate", Dice::from_list({3}));
        b.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains. "));
        push_narrator_stop(b, "No more.", StopReason::Refused);
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I steady myself.", r.listener());
        CHECK_LINES(r.lines,
                    (Lines{kRouse, "operation adjust character.marcus.hunger 1 -> 3", R"(text 3 "No ")",
                           R"(text 3 "more.")", "discard 3", "notice Refused " + kRefused}));
        CHECK_EQ(turn.narration, std::string());
        CHECK_EQ(turn.thinker_text, std::string("Marcus strains. "));
        CHECK_EQ(integer_of(b.store(), "character.marcus", "hunger"), 3);
    }
}

// ---- 5. Failed part-way ----

void failed_part_way() {
    {
        Bench b("gate", Dice::from_list({}));
        push_narrator_failure(b, {"The ", "gate "}, "connection dropped");
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK_LINES(r.lines, (Lines{R"(text 2 "The ")", R"(text 2 "gate ")", "discard 2",
                                    "notice ModelUnreachable " + kUnreachable + "connection dropped"}));
        CHECK(turn.notices ==
              (std::vector<Notice>{{NoticeKind::ModelUnreachable, kUnreachable + "connection dropped"}}));
        CHECK_EQ(turn.narration, std::string());
        CHECK(turn.put_back);
    }
    {
        // The thinker's call fails, which is never streamed.
        Bench b("gate", Dice::from_list({}));
        b.model.fail({}, "timed out");
        Recorder r;
        b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK_LINES(r.lines, (Lines{"notice ModelUnreachable " + kUnreachable + "timed out"}));

        Recorder exhausted;  // no replies left: ModelError before anything is passed
        b.s().play_turn(kGuard, "I knock again.", exhausted.listener());
        CHECK_LINES(exhausted.lines, (Lines{"notice ModelUnreachable " + kExhausted}));

        // Only an empty piece before the failure: nothing reached on_text, so nothing is discarded.
        push_narrator_failure(b, {""}, "connection dropped");
        Recorder empty;
        b.s().play_turn(kGuard, "I knock once more.", empty.listener());
        CHECK_LINES(empty.lines, (Lines{"notice ModelUnreachable " + kUnreachable + "connection dropped"}));
    }
}

// ---- 6. Kept replies ----

void kept_replies() {
    {
        Bench b("gate", Dice::from_list({}));
        push_narrator_stop(b, "The guard begins to", StopReason::MaxTokens);
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I wait.", r.listener());
        CHECK_LINES(r.lines, (Lines{R"(text 2 "The ")", R"(text 2 "guard ")", R"(text 2 "begins ")",
                                    R"(text 2 "to")", "notice CutShort " + kCutShort}));
        CHECK_EQ(turn.narration, std::string("The guard begins to"));
    }
    {
        // The thinker pauses and goes on; only the narration is streamed.
        Bench b("gate", Dice::from_list({}));
        b.model.push(say("Let me think. ", StopReason::Paused));
        b.model.push(narrate("The guard nods."));
        b.narrator.push(say("Let me think. \n\nThe guard nods."));
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I wait.", r.listener());
        CHECK_LINES(r.lines, (Lines{R"(text 3 "Let ")", R"(text 3 "me ")", R"(text 3 "think. ")",
                                    "text 3 \"\n\nThe \"", R"(text 3 "guard ")", R"(text 3 "nods.")"}));
        CHECK_EQ(turn.narration, std::string("Let me think. \n\nThe guard nods."));
        CHECK(turn.notices.empty());
    }
}

// ---- 7. The summary call ----

// A summary call is sent one message, which starts with the fold instructions.
bool is_summary_request(const Request& r) {
    const std::string start = "Fold the turns below into the story so far.";
    return r.messages.size() == 1 && only_text(r.messages[0]).compare(0, start.size(), start) == 0;
}

void the_summary_call() {
    {
        Bench b("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(b);
        play_three_turns(b.s());
        b.model.push(counted(say("Marcus came to the gate."), 300, 5));
        push_narration(b, "The gate creaks.", 700, 30);
        Recorder r;
        b.model.log_to(&r.lines);
        b.narrator.log_to(&r.lines);
        const TurnResult turn = b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK_EQ(turn.folded_turns, 1);
        // on_summarising comes before the summary call, which is given no function, as the thinker's
        // call is; the narrator's call is given one.
        CHECK_LINES(r.lines, (Lines{"summarising 1", "call", "call", "call streamed", R"(text 2 "The ")",
                                    R"(text 2 "gate ")", R"(text 2 "creaks.")"}));
        // The three turns before were played with no listener.
        CHECK(b.model.given() == (std::vector<bool>{false, false, false, false, false}));
        CHECK(b.narrator.given() == (std::vector<bool>{false, false, false, true}));
        CHECK_EQ(b.model.requests().size(), std::size_t{5});
        if (b.model.requests().size() == 5) {
            CHECK(is_summary_request(b.model.requests()[3]));
            CHECK(!is_summary_request(b.model.requests()[4]));
        }
    }
    {
        // A summary call that fails part-way passes nothing, since it is given no function.
        Bench b("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(b);
        play_three_turns(b.s());
        b.model.fail({"Marcus ", "came "}, "connection dropped");
        b.model.push(counted(ask({call("c1", "engine.set_value", set_args("scene.gate", "mood", R"("tense")"))},
                                 "The gate creaks. "),
                             700, 30));
        b.model.push(narrate("Silence."));
        b.narrator.push(say("The gate creaks. \n\nSilence."));
        Recorder r;
        b.model.log_to(&r.lines);
        b.narrator.log_to(&r.lines);
        const TurnResult turn = b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK_EQ(turn.folded_turns, 0);
        CHECK_LINES(r.lines, (Lines{"summarising 1", "call", "notice SummaryFailed " + kSummaryFailed, "call",
                                    "operation set scene.gate.mood \"tense\" -> \"tense\"", "call", "call streamed",
                                    R"(text 3 "The ")", R"(text 3 "gate ")", R"(text 3 "creaks. ")",
                                    "text 3 \"\n\nSilence.\""}));
        CHECK(b.model.given() == (std::vector<bool>{false, false, false, false, false, false}));
        CHECK(b.narrator.given() == (std::vector<bool>{false, false, false, true}));
    }
    {
        // The number is the turns chosen for this fold: two at once with none folded before, then
        // two more with two folded already (as in context_tests.cpp's folding()).
        Bench b("gate", Dice::from_list({}), budget_of(1000));
        push_narration(b, "The guard watches.", 400, 20);
        push_narration(b, "He asks your name.", 420, 20);
        push_narration(b, "He lets you wait.", 450, 20);
        push_narration(b, "Nothing happens.", 1100, 40);
        play_four_turns(b.s());
        b.model.push(counted(say("Marcus came to the gate and gave his name."), 600, 15));
        push_narration(b, "The gate creaks.", 700, 30);
        Recorder fifth;
        CHECK_EQ(b.s().play_turn(kGuard, "I knock.", fifth.listener()).folded_turns, 2);
        CHECK_LINES(fifth.lines,
                    (Lines{"summarising 2", R"(text 2 "The ")", R"(text 2 "gate ")", R"(text 2 "creaks.")"}));

        push_narration(b, "The gate creaks again.", 1100, 30);
        CHECK(!b.s().play_turn(kGuard, "I knock again.").summary_call);
        b.model.push(counted(say("Marcus waited at the gate."), 650, 10));
        push_narration(b, "Silence.", 700, 10);
        Recorder seventh;
        CHECK_EQ(b.s().play_turn(kGuard, "I leave.", seventh.listener()).folded_turns, 2);
        CHECK_LINES(seventh.lines, (Lines{"summarising 2", R"(text 2 "Silence.")"}));
        CHECK_EQ(b.model.remaining(), std::size_t{0});
        CHECK_EQ(b.narrator.remaining(), std::size_t{0});
    }
    {
        // Folding stops at three quarters of the budget, so one turn is chosen though four are in
        // the window (as in context_tests.cpp's folding_stops_at_three_quarters_of_the_budget).
        Bench b("gate", Dice::from_list({}), budget_of(1000));
        push_narration(b, std::string(900, 'x'), 400, 300);
        push_narration(b, "He asks your name.", 720, 20);
        push_narration(b, "He lets you wait.", 750, 20);
        push_narration(b, "Nothing happens.", 980, 20);
        play_four_turns(b.s());
        b.model.push(counted(say("Marcus came to the gate."), 500, 10));
        push_narration(b, "The gate creaks.", 600, 20);
        Recorder r;
        CHECK_EQ(b.s().play_turn(kGuard, "I knock.", r.listener()).folded_turns, 1);
        CHECK_LINES(r.starting("summarising"), (Lines{"summarising 1"}));
    }
}

// ---- 8. Every notice kind ----

// Plays one turn with a recorder and checks that the notices it was told of are the turn's, in
// order, and that they are `expected`.
void expect_notices(Bench& b, const std::string& input, const std::vector<Notice>& expected, int line) {
    Recorder r;
    const TurnResult turn = b.s().play_turn(kGuard, input, r.listener());
    if (turn.notices != expected) std::cerr << "expect_notices at line " << line << '\n';
    CHECK(turn.notices == expected);
    CHECK_LINES(r.starting("notice"), notice_lines(turn));
}

#define EXPECT_NOTICES(bench, input, expected) expect_notices((bench), (input), (expected), __LINE__)

void every_notice_kind() {
    {
        Bench b("gate", Dice::from_list({}));
        push_narrator_stop(b, "No.", StopReason::Refused);
        EXPECT_NOTICES(b, "I bite.", (std::vector<Notice>{{NoticeKind::Refused, kRefused}}));
    }
    {
        Bench b("gate", Dice::from_list({}));
        push_narrator_stop(b, "The guard", StopReason::MaxTokens);
        EXPECT_NOTICES(b, "I wait.", (std::vector<Notice>{{NoticeKind::CutShort, kCutShort}}));
    }
    {
        // Two replies with no call to engine.narrate: the thinker is asked once more, then the turn
        // ends with no brief.
        Bench b("gate", Dice::from_list({}));
        b.model.push(say("The guard waits."));
        b.model.push(say("Still the guard waits."));
        EXPECT_NOTICES(b, "I wait.", (std::vector<Notice>{{NoticeKind::NoBrief, kNoBrief}}));
    }
    {
        Bench b("gate", Dice::from_list({}));
        EXPECT_NOTICES(b, "Hello?", (std::vector<Notice>{{NoticeKind::ModelUnreachable, kExhausted}}));
    }
    {
        SessionOptions opts;
        opts.retry_limit = 0;
        Bench b("gate", Dice::from_list({}), opts);
        b.model.push(ask({call("c1", "action.fly", "{}")}));
        EXPECT_NOTICES(b, "I fly.", (std::vector<Notice>{{NoticeKind::TooManyRejected, kTooManyRejected}}));
    }
    {
        SessionOptions opts;
        opts.max_model_calls = 1;
        Bench b("gate", Dice::from_list({7}), opts);
        b.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}));
        EXPECT_NOTICES(b, "I steady myself.", (std::vector<Notice>{{NoticeKind::TooManyCalls, kTooManyCalls}}));
    }
    {
        // No replies left after three turns: the summary call and the turn's call both fail.
        Bench b("gate", Dice::from_list({}), budget_of(1000));
        push_three_turns(b);
        play_three_turns(b.s());
        EXPECT_NOTICES(b, "I knock.",
                       (std::vector<Notice>{{NoticeKind::SummaryFailed, kSummaryFailed},
                                            {NoticeKind::ModelUnreachable, kExhausted}}));
    }
    {
        // The three turns use 2000 tokens, the third turn's narrator call spending the ceiling of
        // 2000. The next would fold, but no call is made, not even the summary call, and nothing
        // reaches on_text.
        SessionOptions opts = budget_of(1000);
        opts.session_tokens = 2000;
        Bench b("gate", Dice::from_list({}), opts);
        push_narration(b, "The guard watches.", 400, 20);
        push_narration(b, "He asks your name.", 420, 20);
        b.model.push(counted(narrate("He lets you wait."), 1100, 0));
        b.narrator.push(counted(say("He lets you wait."), 0, 40));
        play_three_turns(b.s());
        CHECK_EQ(b.s().tokens_used(), 2000);
        push_narration(b, "Never sent.");
        const std::size_t sent = b.model.requests().size();
        const std::size_t narrated = b.narrator.requests().size();
        Recorder r;
        const TurnResult turn = b.s().play_turn(kGuard, "I knock.", r.listener());
        CHECK(turn.notices == (std::vector<Notice>{{NoticeKind::BudgetSpent, kBudgetSpent}}));
        CHECK(turn.budget_spent);
        CHECK(!turn.summary_call);
        CHECK_LINES(r.lines, (Lines{"notice BudgetSpent " + kBudgetSpent}));
        CHECK_EQ(b.model.requests().size(), sent);
        CHECK_EQ(b.narrator.requests().size(), narrated);
    }
}

// ---- 9. No on_text ----

void no_on_text() {
    Bench b("gate", Dice::from_list({3}));
    b.model.push(ask({call("c1", "action.rouse", "{" + kMarcus + "}")}, "Marcus strains. "));
    push_narrator_stop(b, "No more.", StopReason::Refused);
    push_narrator_failure(b, {"The ", "gate "}, "connection dropped");
    Recorder r;
    TurnListener listener = r.listener();
    listener.on_text = nullptr;
    b.s().play_turn(kGuard, "I steady myself.", listener);
    b.s().play_turn(kGuard, "I knock.", listener);
    CHECK_LINES(r.lines,
                (Lines{kRouse, "operation adjust character.marcus.hunger 1 -> 3", "notice Refused " + kRefused,
                       "notice ModelUnreachable " + kUnreachable + "connection dropped"}));
    CHECK(b.model.given() == (std::vector<bool>{false, false, false}));
    CHECK(b.narrator.given() == (std::vector<bool>{false, false}));
}

// An empty member is never called: a listener with on_text but no on_discard hears a refused reply
// and a reply that failed part-way, and each turn plays on to its notice.
void on_text_without_on_discard() {
    Bench b("gate", Dice::from_list({}));
    push_narrator_stop(b, "I will not.", StopReason::Refused);
    push_narrator_failure(b, {"The "}, "connection dropped");
    Recorder r;
    const TurnListener full = r.listener();
    TurnListener listener;
    listener.on_text = full.on_text;
    listener.on_notice = full.on_notice;
    const TurnResult refused = b.s().play_turn(kGuard, "I bite the guard.", listener);
    const TurnResult dropped = b.s().play_turn(kGuard, "I knock.", listener);
    CHECK_LINES(r.lines, (Lines{R"(text 2 "I ")", R"(text 2 "will ")", R"(text 2 "not.")", "notice Refused " + kRefused,
                                R"(text 2 "The ")", "notice ModelUnreachable " + kUnreachable + "connection dropped"}));
    CHECK(refused.notices == (std::vector<Notice>{{NoticeKind::Refused, kRefused}}));
    CHECK(dropped.notices ==
          (std::vector<Notice>{{NoticeKind::ModelUnreachable, kUnreachable + "connection dropped"}}));
    CHECK_EQ(refused.narration, std::string());
    CHECK_EQ(dropped.narration, std::string());
    CHECK(b.model.given() == (std::vector<bool>{false, false}));
    CHECK(b.narrator.given() == (std::vector<bool>{true, true}));
}

// ---- 10. The ceiling in force ----

void ceiling() {
    Game game = load_game("gate");
    ScriptedBackend model;
    CHECK(!Session(game, model, Dice::from_list({})).ceiling().has_value());

    SessionOptions opts;
    opts.session_tokens = 300;
    CHECK(Session(game, model, Dice::from_list({}), opts).ceiling() == std::optional<std::int64_t>(300));

    game.budget.session_tokens = 5000;
    CHECK(Session(game, model, Dice::from_list({})).ceiling() == std::optional<std::int64_t>(5000));
    CHECK(Session(game, model, Dice::from_list({}), opts).ceiling() == std::optional<std::int64_t>(300));
}

// ---- A listener that throws ----

// An exception from a listener passes out of play_turn as it was thrown, even a ModelError from
// on_text, which the session would otherwise take for the model failing.
void a_listener_that_throws() {
    {
        Bench b("gate", Dice::from_list({}));
        push_narration(b, "The guard nods.");
        TurnListener listener;
        listener.on_text = [](int, std::string_view) { throw ModelError("the front-end went away"); };
        CHECK_EQ(ERROR_FROM(ModelError, b.s().play_turn(kGuard, "I wait.", listener)),
                 std::string("the front-end went away"));
    }
    {
        Bench b("gate", Dice::from_list({}));
        b.model.push(say("No.", StopReason::Refused));
        TurnListener listener;
        listener.on_notice = [](const Notice&) { throw std::runtime_error("cannot write"); };
        CHECK_EQ(ERROR_FROM(std::runtime_error, b.s().play_turn(kGuard, "I bite.", listener)),
                 std::string("cannot write"));
    }
}

}  // namespace

int main() {
    run("nothing_changes_without_a_listener", nothing_changes_without_a_listener);
    run("pieces", pieces);
    run("order_of_a_full_turn", order_of_a_full_turn);
    run("rejected_calls_send_nothing", rejected_calls_send_nothing);
    run("a_d20_attack", a_d20_attack);
    run("refused", refused);
    run("failed_part_way", failed_part_way);
    run("kept_replies", kept_replies);
    run("the_summary_call", the_summary_call);
    run("every_notice_kind", every_notice_kind);
    run("no_on_text", no_on_text);
    run("on_text_without_on_discard", on_text_without_on_discard);
    run("ceiling", ceiling);
    run("a_listener_that_throws", a_listener_that_throws);
    return test_result();
}
