// Helpers shared by the tests of a turn that is put back (BRIEF-S7-09), over tests/game/fixtures/sessions
// (sessions.hpp): backends whose calls can fail, the narrator's after some of its text; a reply that does
// everything a turn can do; what a session shows whoever runs it; and the cases session_retry plays and
// session_put_back_resume continues from their saves.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sessions.hpp"

namespace put_back_test {

using namespace sessions_test;

const std::string kReason = "timed out";
const std::string kUnreachable = "The Storyteller could not be reached: " + kReason;

// ---- The model ----

// A scripted narrator one of whose calls can break off part-way, as a streamed one can.
class BreakingNarrator : public ScriptedBackend {
public:
    // The next call passes on `pieces`, then fails with kReason.
    void break_off(std::vector<std::string> pieces) { broken_ = std::move(pieces); }
    Response complete(const Request& request, const TextFunction& on_text) override {
        if (!broken_) return ScriptedBackend::complete(request, on_text);
        const std::vector<std::string> pieces = std::move(*broken_);
        broken_.reset();
        for (const std::string& piece : pieces) {
            if (on_text) on_text(piece);
        }
        throw ModelError(kReason);
    }

private:
    std::optional<std::vector<std::string>> broken_;
};

// The thinker, which also answers the summary calls, and the narrator.
struct Models {
    ScriptedBackend thinker;
    BreakingNarrator narrator;
    ModelRoles roles() { return ModelRoles{&thinker, &narrator, &thinker}; }
    void fail() { thinker.push_failure(kReason); }
};

inline Response counted(Response r, int input, int output) {
    r.input_tokens = input;
    r.output_tokens = output;
    return r;
}

// A narration of `text`, whose two calls report tokens.
inline void push_told(Models& m, const std::string& text, int input = 400, int output = 40) {
    m.thinker.push(counted(narrate(text), input, output));
    m.narrator.push(counted(say(text), 60, 20));
}

inline std::string check_args(const std::string& character, int difficulty) {
    return R"({"character":")" + character + R"(","pool":["attribute.charisma","skill.persuasion"],"difficulty":)" +
           std::to_string(difficulty) + "}";
}

// A reply whose calls do everything a turn can: a check and a rouse check roll, Hunger and Marcus's
// attitude change, the Storyteller makes person.ilse and a script promise.passage, Wren's player is
// told something, and the story moves to another scene.
inline Response busy() {
    return counted(ask({call("b1", "action.check", check_args(kWren, 2)),
                        call("b2", "action.rouse", R"({"character":"character.ash"})"),
                        call("b3", "engine.set_value", set_args("character.marcus", "attitude", "2")),
                        call("b4", "engine.create", create_args("person", "ilse", kIlseValues)),
                        call("b5", "action.swear", swear_promise(kAsh, kWren, "passage", "Safe passage.")),
                        call("b6", "engine.whisper", R"({"player":"character.wren","text":"He lies."})"),
                        call("b7", "action.move", R"({"to":"scene.court"})")},
                       "The gate gives."),
                   500, 50);
}

// ---- What is heard and shown ----

// Writes down everything a listener is told that says what a turn did, and the state digest of the
// session's store when each notice was given.
struct Heard : SessionRecorder {
    std::vector<std::string> digests;

    TurnListener listener(const Session& session) {
        TurnListener l = SessionRecorder::listener();
        l.on_summarising = [this](int turns) { lines.push_back("summarising " + std::to_string(turns)); };
        l.on_text = [this](int reply, std::string_view piece) {
            lines.push_back("text " + std::to_string(reply) + " " + std::string(piece));
        };
        l.on_discard = [this](int reply) { lines.push_back("discard " + std::to_string(reply)); };
        l.on_whisper = [this](const std::string& player, const std::string&) {
            lines.push_back("whisper " + player);
        };
        l.on_notice = [this, &session](const Notice& n) {
            lines.push_back("notice " + n.text);
            digests.push_back(session.store().digest());
        };
        return l;
    }
};

// All a session shows whoever runs it between two turns.
struct Shown {
    std::string digest;
    std::string scene;
    std::string summary;
    int latest_turn = 0;
    bool needs_opening = false;
    bool closed = false;
    std::optional<WaitingTurn> waiting;
    std::int64_t tokens_used = 0;
    std::int64_t tokens_total = 0;
};

inline Shown shown(const Session& s) {
    return Shown{s.store().digest(), s.scene(),  s.summary(),   s.latest_turn(), s.needs_opening(),
                 s.closed(),         s.waiting(), s.tokens_used(), s.tokens_total()};
}

inline std::string waiting_text(const std::optional<WaitingTurn>& w) {
    if (!w) return "nothing waits";
    const char* const kinds[] = {"player", "opening", "closing"};
    return std::string(kinds[static_cast<int>(w->kind)]) + " [" + w->player + "] [" + w->line + "] " + w->reason;
}

// `a` and `b` but for what stands when a turn is put back: the tokens and what waits.
inline void check_same_table(const Shown& a, const Shown& b) {
    CHECK_EQ(a.digest, b.digest);
    CHECK_EQ(a.scene, b.scene);
    CHECK_EQ(a.summary, b.summary);
    CHECK_EQ(a.latest_turn, b.latest_turn);
    CHECK_EQ(a.needs_opening, b.needs_opening);
    CHECK_EQ(a.closed, b.closed);
}

inline void check_same(const Shown& a, const Shown& b) {
    check_same_table(a, b);
    CHECK_EQ(waiting_text(a.waiting), waiting_text(b.waiting));
    CHECK_EQ(a.tokens_used, b.tokens_used);
    CHECK_EQ(a.tokens_total, b.tokens_total);
}

// Two turns that did the same: the results hold the dice each rolled.
inline void check_same_turn(const TurnResult& a, const TurnResult& b) {
    CHECK_EQ(a.turn, b.turn);
    CHECK_EQ(a.put_back, b.put_back);
    CHECK_EQ(a.narration, b.narration);
    CHECK_EQ(a.brief, b.brief);
    CHECK(a.call_results == b.call_results);
    CHECK(a.notices == b.notices);
    CHECK_EQ(a.context_estimate, b.context_estimate);
    CHECK_EQ(a.folded_turns, b.folded_turns);
}

inline std::string put_back_line(int turn, std::size_t from, const std::string& reason = kReason) {
    return R"({"t":"put_back","turn":)" + std::to_string(turn) + R"(,"from":)" + std::to_string(from) +
           R"(,"reason":")" + reason + R"("})";
}

// ---- Cases ----

// How each case's session is played: its budget is small enough for a fold once a turn reports enough.
inline SessionOptions case_options() {
    SessionOptions opts;
    opts.context_tokens = 1500;
    return opts;
}

const std::string kWrenLine = "I tell Marcus the Prince is expecting me.";
const std::string kAshLine = "I watch the alley.";
const std::string kStory = "The two of you woke, and Wren knocked at the stage door.";

// Turn 1, the opening, and turn 2, Wren's, which makes the doorman and names somebody recorded nowhere,
// so that a flag is left for the next turn to tell the Storyteller of.
inline void open_and_knock(Session& s, Models& m) {
    push_told(m, "The two of you wake as the night begins.");
    s.open();
    m.thinker.push(counted(
        ask({call("d1", "engine.create", create_args("person", "doorman", R"({"epithet":"the doorman"})"))}), 450, 30));
    m.thinker.push(counted(narrate("The doorman nods."), 400, 40));
    m.narrator.push(counted(say("The doorman nods to old Cassius Rook."), 60, 20));
    CHECK_EQ(s.play_turn(kWren, "I knock at the stage door.").flags.size(), std::size_t{1});
}

// Turn 3, Wren's, does everything and is put back: the thinker's second call fails.
inline TurnResult busy_put_back(Session& s, Models& m, const TurnListener& listener = {}) {
    m.thinker.push(busy());
    m.fail();
    return s.play_turn(kWren, kWrenLine, listener);
}

// What the model answers when the turn that does everything is not cut off.
inline void push_busy(Models& m) {
    m.thinker.push(busy());
    push_told(m, "Marcus steps aside.");
}

struct Case {
    const char* name;
    // Plays a session saved in `dir` up to where the case is.
    Session (*play)(const Game& game, Models& m, const fs::path& dir);
    // Plays the session's next turn.
    TurnResult (*next)(Session& s, Models& m);
};

inline Session case_session(const Game& game, Models& m, const fs::path& dir) {
    return Session(game, m.roles(), Dice::seeded(kSessionSeed), case_options(), dir);
}

inline TurnResult next_retry(Session& s, Models& m) {
    push_busy(m);
    return s.retry();
}

// Ash's turn, whose check shows the dice drawn before it.
inline TurnResult next_line(Session& s, Models& m) {
    m.thinker.push(counted(ask({call("n1", "action.check", check_args(kAsh, 2))}), 480, 20));
    push_told(m, "Ash finds nothing.");
    return s.play_turn(kAsh, kAshLine);
}

inline Session waits(const Game& game, Models& m, const fs::path& dir) {
    Session s = case_session(game, m, dir);
    open_and_knock(s, m);
    CHECK(busy_put_back(s, m).put_back);
    return s;
}

inline Session played_again(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    CHECK(!next_retry(s, m).put_back);
    return s;
}

inline Session failed_twice(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    m.thinker.push(busy());
    m.thinker.push(counted(narrate("Marcus steps aside."), 520, 25));
    m.narrator.break_off({"Marcus "});
    CHECK(s.retry().put_back);
    return s;
}

inline Session another_line(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    CHECK(!next_line(s, m).put_back);
    return s;
}

inline Session correction_recorded(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    CHECK(!s.correct(kAsh, 2, "The doorman is a woman.").rewrite);
    return s;
}

inline Session turn_before_rewritten(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    m.thinker.push(counted(ask({call("w1", "action.check", check_args(kWren, 3))}), 470, 20));
    push_told(m, "No one answers.", 480, 30);
    CHECK(s.correct(kWren, 2, "Nobody keeps that door.").finished);
    return s;
}

inline Session rewrite_failed(const Game& game, Models& m, const fs::path& dir) {
    Session s = waits(game, m, dir);
    m.thinker.push(counted(ask({call("w1", "action.check", check_args(kWren, 3))}), 470, 20));
    m.fail();
    const CorrectionResult c = s.correct(kWren, 2, "Nobody keeps that door.");
    CHECK(c.rewrite && !c.finished && !c.turn.put_back);
    return s;
}

// Turn 3 reports past the budget, so turn 4 folds the oldest before its call fails.
inline Session after_a_fold(const Game& game, Models& m, const fs::path& dir) {
    Session s = case_session(game, m, dir);
    open_and_knock(s, m);
    push_told(m, "Rain falls.", 1700, 50);
    s.play_turn(kAsh, kAshLine);
    m.thinker.push(counted(say(kStory), 300, 25));  // the summary
    m.thinker.push(busy());
    m.fail();
    const TurnResult turn = s.play_turn(kWren, kWrenLine);
    CHECK(turn.put_back && turn.folded_turns > 0);
    return s;
}

inline TurnResult next_folds_again(Session& s, Models& m) {
    m.thinker.push(counted(say(kStory), 300, 25));
    return next_retry(s, m);
}

// The second session's opening, after a closing that folded and made a record, so that the opening
// empties the summary before its call fails. Its first run ends with the closing.
inline Session second_opening(const Game& game, Models& m, const fs::path& dir) {
    {
        Session first = case_session(game, m, dir);
        open_and_knock(first, m);
        push_told(m, "Rain falls.", 1700, 50);
        first.play_turn(kAsh, kAshLine);
        m.thinker.push(counted(say(kStory), 300, 25));
        m.thinker.push(counted(ask({call("r1", "engine.create", record_args("night_one", "The first night"))}), 600, 60));
        push_told(m, "Dawn comes.");
        CHECK(!first.close().put_back);
        CHECK(first.closed());
        CHECK_EQ(first.summary(), kStory);
    }
    Session s = Session::resume(game, m.roles(), dir, case_options());
    m.thinker.push(counted(narrate("Night falls again."), 520, 25));
    m.narrator.break_off({"Night ", "falls "});
    CHECK(s.open().put_back);
    return s;
}

inline TurnResult next_opening(Session& s, Models& m) {
    push_told(m, "Night falls again.");
    return s.retry();
}

inline Session closing_waits(const Game& game, Models& m, const fs::path& dir) {
    Session s = case_session(game, m, dir);
    open_and_knock(s, m);
    m.thinker.push(counted(ask({call("r1", "engine.create", record_args("night_one", "The first night"))}), 600, 60));
    m.fail();
    CHECK(s.close().put_back);
    return s;
}

inline TurnResult next_closing(Session& s, Models& m) {
    m.thinker.push(counted(ask({call("r1", "engine.create", record_args("night_one", "The first night"))}), 600, 60));
    push_told(m, "Dawn comes.");
    return s.retry();
}

// Every case of session_retry, each with the turn that shows how its session goes on.
inline const std::vector<Case>& cases() {
    static const std::vector<Case> all = {
        {"waits", waits, next_retry},
        {"waits_then_another_line", waits, next_line},
        {"played_again", played_again, next_line},
        {"failed_twice", failed_twice, next_retry},
        {"another_line", another_line, next_line},
        {"correction_recorded", correction_recorded, next_retry},
        {"turn_before_rewritten", turn_before_rewritten, next_retry},
        {"rewrite_failed", rewrite_failed, next_retry},
        {"after_a_fold", after_a_fold, next_folds_again},
        {"second_opening", second_opening, next_opening},
        {"closing_waits", closing_waits, next_closing},
    };
    return all;
}

}  // namespace put_back_test
