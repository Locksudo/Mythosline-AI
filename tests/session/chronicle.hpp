// Helpers shared by the tests of a chronicle that is read back (BRIEF-S7-12), here and in tests/cli: one
// story over tests/game/fixtures/sessions that has in it everything a save can hold, with what a listener
// was told as it was played, to hold what is read against.
//
//   turn 1, an opening: action.wake rolls for both.
//   turn 2, Wren's: actions that every player sees, that Ash's alone sees and that no player sees, one
//     whose script fails, a whisper to Wren, and a narration that names somebody recorded nowhere, a flag.
//   turn 3, Ash's: put back after it had done a great deal, then played again; Wren corrects turn 2, which
//     is recorded; Ash corrects turn 3, which is played again; and Wren corrects it too, which is recorded.
//   turn 4, a closing, which folds the oldest turns and makes the session's record.
//   turn 5, an opening, in a second run.
//   turn 6, Wren's, cut off as the Storyteller whispers: the run ends there.
//   turn 7, Ash's, in a third run: put back, and it waits.
#pragma once
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "put_back.hpp"

namespace chronicle_test {

using namespace put_back_test;

const std::string kThinkerModel = "thinker-one";
const std::string kSecondThinkerModel = "thinker-two";
const std::string kNarratorModel = "narrator-one";
const std::string kSummaryModel = "summary-one";

// What only the Storyteller may see, in the story and in the store as it ends: no player's view may hold
// any of it.
inline Lines storyteller_only() {
    return {
        "action.spot",                        // an action no player sees, and one that Marcus's player would
        "action.learn",
        "Cassius Rook\"]",                    // the words of a flag
        "possible_leak", "unrecorded",        // and its kinds
        "Lucien Grey, the Baron",             // Marcus's allegiance
        "attitude",                           // what he and person.ilse feel
        "session_record.night_one",           // the session's record
        "The first night",
    };
}

// What was undone, which no view may hold: the turn that was put back, the first telling of turn 3, and the
// turn that waits.
inline Lines undone() {
    return {"He lies.",   "scene.court\"}",         "action.contest", "person.ilse", "Safe passage.",
            "A car idles", "Ash finds nothing.",    "Do not trust her."};
}

// `r`, answered by `model`, which reports a prompt of `input` tokens, of which `cached` were read from a
// cache and `written` written to one, and a reply of `output`.
inline Response used(Response r, const std::string& model, int input, int cached, int written, int output) {
    r.model = model;
    r.input_tokens = input;
    r.cached_tokens = cached;
    r.written_tokens = written;
    r.output_tokens = output;
    return r;
}

// The two calls that end a turn, the thinker's, which hands over `beat`, and the narrator's, which says
// `text`; a name the beat does not hold is flagged.
inline void push_end_of(Models& m, const std::string& beat, const std::string& text,
                        const std::string& thinker = kThinkerModel, int input = 400) {
    m.thinker.push(used(narrate(beat), thinker, input, 200, 0, 40));
    m.narrator.push(used(say(text), kNarratorModel, 60, 0, 10, 20));
}
inline void push_end(Models& m, const std::string& text, const std::string& thinker = kThinkerModel,
                     int input = 400) {
    push_end_of(m, text, text, thinker, input);
}

inline std::string check_with(const std::string& character, const std::string& trait, const std::string& skill,
                              int difficulty) {
    return R"({"character":")" + character + R"(","pool":["attribute.)" + trait + R"(","skill.)" + skill +
           R"("],"difficulty":)" + std::to_string(difficulty) + "}";
}

inline std::string whisper_args(const std::string& player, const std::string& text) {
    return R"({"player":")" + player + R"(","text":")" + text + R"("})";
}

// Writes the story down from what a listener is told and what each turn returns, as whoever ran the session
// saw it: what read_chronicle must give back.
struct Live {
    std::vector<ChronicleTurn> turns;

    TurnListener listener() {
        TurnListener l;
        l.on_opening = [this](int turn) {
            turns.push_back(ChronicleTurn{.kind = WaitingTurn::Kind::Opening, .turn = turn});
        };
        l.on_closing = [this](std::optional<int> turn) {
            turns.push_back(ChronicleTurn{.kind = WaitingTurn::Kind::Closing, .turn = turn.value_or(0)});
        };
        l.on_action = [this](const AppliedAction& action) {
            turns.back().events.push_back(ChronicleEvent{action, std::nullopt});
        };
        l.on_whisper = [this](const std::string& player, const std::string& text) {
            turns.back().events.push_back(ChronicleEvent{std::nullopt, std::pair(player, text)});
        };
        l.on_correction = [this](int turn, const std::string& by, const std::string& note) {
            turns.back().corrections.push_back(ChronicleCorrection{turn, by, note, false});
        };
        l.on_turn_replaced = [this](int turn, const std::string& by, const std::string& note, const std::string&,
                                    const std::string&) {
            ChronicleTurn& replaced = turns.back();
            replaced.events.clear();
            replaced.flags.clear();
            replaced.corrections.push_back(ChronicleCorrection{turn, by, note, true});
        };
        return l;
    }
    // A player's turn is about to be played: no listener is told of its line.
    void line(const std::string& player, const std::string& text) {
        turns.push_back(ChronicleTurn{.turn = static_cast<int>(turns.size()) + 1, .player = player, .line = text});
    }
    // The turn is over.
    void ended(const TurnResult& result) {
        if (result.put_back) {
            turns.pop_back();
            return;
        }
        turns.back().narration = result.narration;
        turns.back().flags = result.flags;
    }
};

// A turn as lines of text, so that two can be compared and a difference read.
inline Lines turn_lines(const ChronicleTurn& turn) {
    const char* const kinds[] = {"player", "opening", "closing"};
    Lines out{"turn " + std::to_string(turn.turn) + " " + kinds[static_cast<int>(turn.kind)] + " [" + turn.player +
              "] [" + turn.line + "]"};
    for (const ChronicleEvent& event : turn.events) {
        CHECK(event.action.has_value() != event.whisper.has_value());
        if (event.whisper) out.push_back("whisper to " + event.whisper->first + ": " + event.whisper->second);
        if (!event.action) continue;
        const AppliedAction& a = *event.action;
        out.push_back("action " + a.name + " owner [" + a.owner + "] " + a.args_json + " gave " + a.result_json);
        for (const RollRecord& roll : a.rolls) {
            std::string dice;
            for (const int die : roll.dice) dice += " " + std::to_string(die);
            out.push_back("  " + std::to_string(roll.count) + "d" + std::to_string(roll.sides) + " " + roll.tag + ":" +
                          dice);
        }
    }
    out.push_back("narration: " + turn.narration);
    for (const NarrationFlag& flag : turn.flags) {
        std::string words;
        for (const std::string& word : flag.words) words += " [" + word + "]";
        out.push_back("flag " + flag.kind + ":" + words);
    }
    for (const ChronicleCorrection& c : turn.corrections) {
        out.push_back("correction of turn " + std::to_string(c.turn) + " by " + c.by + ": " + c.note +
                      (c.rewrote ? " (rewrote)" : ""));
    }
    return out;
}

inline Lines story_lines(const std::vector<ChronicleTurn>& turns) {
    Lines out;
    for (const ChronicleTurn& turn : turns) {
        for (std::string& line : turn_lines(turn)) out.push_back(std::move(line));
    }
    return out;
}

// Turns 1 to 4: the first run.
inline void play_first_night(const Game& game, const fs::path& dir, Live& live) {
    Models m;
    const TurnListener l = live.listener();
    Session s(game, m.roles(), Dice::seeded(kSessionSeed), case_options(), dir);
    push_end(m, "The two of you wake as the night begins.");
    live.ended(s.open(l));

    live.line(kWren, kWrenLine);
    m.thinker.push(used(ask({call("a1", "action.check", check_args(kWren, 2)),
                             call("a2", "action.sense", check_with(kAsh, "wits", "awareness", 2)),
                             call("a3", "action.spot", check_with("character.marcus", "wits", "awareness", 3)),
                             call("a4", "action.damage",
                                  R"({"character":"character.wren","tracker":"luck","kind":"superficial","amount":1})"),
                             call("a5", "engine.whisper", whisper_args(kWren, "Marcus is lying about the list.")),
                             call("a6", "action.learn", R"({"character":"character.wren","fact":"fact.marcus_debt"})"),
                             call("a7", "engine.set_value", set_args("character.marcus", "attitude", "-1"))},
                            "Marcus is afraid."),
                        kThinkerModel, 500, 0, 200, 50));
    push_end_of(m, "Marcus says nothing.", "Marcus looks past you to old Cassius Rook, and says nothing.");
    live.ended(s.play_turn(kWren, kWrenLine, l));
    CHECK_EQ(live.turns.back().flags.size(), std::size_t{1});

    live.line(kAsh, kAshLine);
    m.thinker.push(used(ask({call("b1", "action.contest",
                                  R"({"actor":"character.ash","actor_pool":["attribute.charisma"],)"
                                  R"("target":"character.marcus","target_pool":["attribute.resolve"]})"),
                             call("b2", "action.rouse", R"({"character":"character.ash"})"),
                             call("b3", "engine.create", create_args("person", "ilse", kIlseValues)),
                             call("b4", "action.swear", swear_promise(kAsh, kWren, "passage", "Safe passage.")),
                             call("b5", "engine.whisper", whisper_args(kWren, "He lies.")),
                             call("b6", "action.move", R"({"to":"scene.court"})")}),
                        kThinkerModel, 510, 200, 0, 60));
    m.fail();
    live.ended(s.play_turn(kAsh, kAshLine, l));
    CHECK_EQ(live.turns.size(), std::size_t{2});

    live.line(kAsh, kAshLine);
    m.thinker.push(used(ask({call("c1", "action.check", check_args(kAsh, 2)),
                             call("c2", "engine.whisper", whisper_args(kAsh, "A car idles at the corner."))}),
                        kThinkerModel, 520, 200, 0, 30));
    push_end(m, "Ash finds nothing.");
    live.ended(s.retry(l));
    CHECK(!s.correct(kWren, 2, "Marcus looked at nobody.", l).rewrite);

    m.thinker.push(used(ask({call("d1", "action.rouse", R"({"character":"character.ash"})"),
                             call("d2", "engine.whisper", whisper_args(kAsh, "You hear a second heartbeat below.")),
                             call("d3", "action.swear", swear_promise(kAsh, kWren, "roofs", "I will watch from above."))}),
                        kThinkerModel, 530, 200, 0, 35));
    push_end(m, "Rain falls on the roof where Ash waits.", kThinkerModel, 1700);
    const CorrectionResult rewrite = s.correct(kAsh, 3, "I was on the roof.", l);
    CHECK(rewrite.rewrite && rewrite.finished);
    live.ended(rewrite.turn);
    CHECK(!s.correct(kWren, 3, "It was not raining.", l).rewrite);

    m.thinker.push(used(say(kStory), kSummaryModel, 300, 0, 0, 25));
    m.thinker.push(used(ask({call("e1", "engine.create", record_args("night_one", "The first night"))}), kThinkerModel,
                        600, 200, 0, 60));
    push_end(m, "Dawn comes.");
    const TurnResult closing = s.close(l);
    CHECK(closing.summary_call && closing.folded_turns > 0);
    live.ended(closing);
}

// Turns 5 and 6: the second run, which ends while the Storyteller whispers, as a crash would end it.
inline void play_until_cut_off(const Game& game, const fs::path& dir, Live& live) {
    Models m;
    Session s = Session::resume(game, m.roles(), dir, case_options());
    push_end(m, "Night falls again.", kSecondThinkerModel);
    live.ended(s.open(live.listener()));

    live.line(kWren, "I follow the car.");
    m.thinker.push(used(ask({call("f1", "action.rouse", R"({"character":"character.wren"})"),
                             call("f2", "engine.whisper", whisper_args(kWren, "It turns towards the docks."))}),
                        kSecondThinkerModel, 540, 200, 0, 30));
    TurnListener stops = live.listener();
    const auto whispered = stops.on_whisper;
    stops.on_whisper = [&](const std::string& player, const std::string& text) {
        whispered(player, text);
        throw std::runtime_error("cut off");
    };
    bool cut_off = false;
    try {
        s.play_turn(kWren, "I follow the car.", stops);
    } catch (const std::runtime_error&) {
        cut_off = true;
    }
    CHECK(cut_off);
}

// Turn 7: the third run, whose only turn is put back and waits.
inline void play_until_waiting(const Game& game, const fs::path& dir, Live& live) {
    Models m;
    Session s = Session::resume(game, m.roles(), dir, case_options());
    live.line(kAsh, "I call out to Wren.");
    m.thinker.push(used(ask({call("g1", "action.check", check_args(kAsh, 1)),
                             call("g2", "engine.whisper", whisper_args(kAsh, "Do not trust her."))}),
                        kSecondThinkerModel, 550, 200, 0, 30));
    m.fail();
    const TurnResult turn = s.play_turn(kAsh, "I call out to Wren.", live.listener());
    CHECK(turn.put_back);
    live.ended(turn);
}

// The whole story, saved in `dir`.
inline Live play_story(const Game& game, const fs::path& dir) {
    Live live;
    play_first_night(game, dir, live);
    play_until_cut_off(game, dir, live);
    play_until_waiting(game, dir, live);
    return live;
}

}  // namespace chronicle_test
