// The chronicle of The Salt Road (tests/carry/experiences/road_then) that the carry-over tests carry
// (BRIEF-S7-11): two sessions of two players, in which each value that road_now changes the rules of is
// changed in play. The save tests/carry/saves/road_stage_six holds this same story as the engine of
// stage six played and saved it. What of it is for which rule is said beside each call.
#pragma once
#include <cstdint>
#include <string>

#include "made.hpp"

namespace carry_test {

using namespace made_test;

constexpr std::uint64_t kRoadSeed = 41;
const std::string kMira = "character.mira";
const std::string kTam = "character.tam";

// Longer than a line of the report shows, with a quotation mark and letters outside ASCII in it.
const std::string kTale = "She crossed the ford in flood with the lantern in her teeth, crying \"Allée!\" all the way.";

// ---- Calls ----

inline ToolCall write(const std::string& of, const std::string& value, const std::string& to) {
    return call("w", "action.write", "{\"of\":\"" + of + "\",\"value\":\"" + value + "\",\"to\":" + json_text(to) + "}");
}
inline ToolCall count(const std::string& of, const std::string& value, int amount) {
    return call("c", "action.count",
                R"({"of":")" + of + R"(","value":")" + value + R"(","amount":)" + std::to_string(amount) + "}");
}
inline ToolCall gain(const std::string& of, const std::string& value, const std::string& item) {
    return call("g", "action.gain",
                R"({"of":")" + of + R"(","value":")" + value + R"(","item":")" + item + R"("})");
}
inline ToolCall lose(const std::string& of, const std::string& value, const std::string& item) {
    return call("l", "action.lose",
                R"({"of":")" + of + R"(","value":")" + value + R"(","item":")" + item + R"("})");
}
inline ToolCall roll(const std::string& character, int target) {
    return call("r", "action.roll", R"({"character":")" + character + R"(","target":)" + std::to_string(target) + "}");
}
inline ToolCall create(const std::string& kind, const std::string& name, const std::string& values) {
    return call("e", "engine.create", create_args(kind, name, values));
}
inline ToolCall set(const std::string& of, const std::string& value, const std::string& to) {
    return call("s", "engine.set_value", set_args(of, value, to));
}
inline ToolCall whisper(const std::string& player, const std::string& text) {
    return call("p", "engine.whisper", R"({"player":")" + player + R"(","text":)" + json_text(text) + "}");
}

// Checks that every call of a turn was accepted.
inline void check_played(const TurnResult& turn) {
    CHECK_EQ(turn.rejected_calls, 0);
    for (const std::string& result : turn.call_results) {
        CHECK(starts_with(result, R"({"ok":true)"));
        if (!starts_with(result, R"({"ok":true)")) std::cerr << "    " << result << '\n';
    }
}

// ---- The story ----

// One turn's replies: the thinker's `calls`, then a narration.
inline void push_turn(ScriptedBackend& thinker, ScriptedBackend& narrator, std::vector<ToolCall> calls,
                      const std::string& narration, int input = 900) {
    Response asked = ask(std::move(calls));
    asked.input_tokens = input;
    asked.output_tokens = 90;
    thinker.push(std::move(asked));
    push_narration(thinker, narrator, narration, input + 100, 40);
}

// Turns 1 to 4: the first session.
inline void play_first_session(Session& s, ScriptedBackend& thinker, ScriptedBackend& narrator) {
    push_narration(thinker, narrator, "The two of you set out from the inn.", 800, 30);
    check_played(s.open());

    push_turn(thinker, narrator,
              {
                  count(kMira, "hit_points", -5),        // the files' own start changes too: kept, and said
                  count(kMira, "purse", 300),            // over the new limit: left out
                  write(kMira, "oath", "To see the sea before winter."),  // its name is gone: left out
                  gain(kMira, "pack", "item.map"),       // one item of the list is gone: left out whole
                  gain(kMira, "pack", "item.lantern"),
                  write(kMira, "bound_for", "scene.ford"),    // a text that becomes a reference
                  gain(kMira, "knacks", "action.count"),      // a list of texts that becomes one of references
                  count(kMira, "scars", 1),              // of another kind now: left out
                  write(kMira, "tale", kTale),           // kept, and too long to show whole
                  count(kMira, "luck", 1),               // what the files now say, from play
              },
              "Mira wades in.");
    check_played(s.play_turn(kMira, "I wade into the ford before the rain comes."));

    push_turn(thinker, narrator,
              {
                  count(kTam, "luck", 1),                // back where it began, but play has touched it
                  count(kTam, "luck", -1),
                  count(kTam, "might", 1),               // the files are as they were: kept, and nothing said
                  write(kTam, "mood", "cheerful against all reason"),  // over the new length: left out
                  write(kTam, "bound_for", "the old mill"),            // a text that names nothing: left out
                  gain(kTam, "knacks", "action.juggle"),  // an item that names nothing: the list is left out
                  lose(kTam, "pack", "item.rope"),       // a list both changed: play's is kept whole, and said
                  gain(kTam, "pack", "item.lantern"),
                  set("rumour.toll", "heard", "true"),   // its entity is gone: left out
                  create("pledge", "salt",               // made in play: worth is over the new limit, and
                         R"({"words":"A sack of salt by spring.","made_by":"character.tam",)"  // sealed_with
                         R"("worth":"80","sealed_with":"wax"})"),                             // is gone
                  create("ruling", "tolls",
                         R"({"words":"A toll is haggled over once, not twice.","applies_to":["action.roll"]})"),
                  create("scene", "mill", R"({"title":"The old mill","present":["character.tam"]})"),
                  write("journey.main", "scene", "scene.mill"),  // the scene being played was made in play
                  whisper(kTam, "The miller knows your face."),
              },
              "Tam finds the mill.");
    check_played(s.play_turn(kTam, "I look for somewhere dry."));

    push_turn(thinker, narrator, {create("camp_log", "first", R"({"title":"The ford and the mill"})")},
              "You make camp in the mill.");
    check_played(s.close());
}

// Turns 5 to 7: the second session, which is left open. Mira's turn 6 is played, and then played again at
// her word: in its first playing she grew stronger, and in its second she did not. Tam corrects turn 5,
// which is no longer the latest: that is recorded only.
inline void play_second_session(Session& s, ScriptedBackend& thinker, ScriptedBackend& narrator) {
    push_narration(thinker, narrator, "Morning, and the wheel turns.", 850, 30);
    check_played(s.open());

    push_turn(thinker, narrator, {roll(kMira, 12), count(kMira, "might", 1)}, "Mira lifts the wheel.");
    check_played(s.play_turn(kMira, "I lift the wheel off its pin."));
    push_turn(thinker, narrator, {roll(kMira, 18)}, "The wheel does not move.");
    const CorrectionResult again = s.correct(kMira, 6, "That wheel is stone: it should be much harder.");
    CHECK(again.rewrite && again.finished);
    check_played(again.turn);

    push_turn(thinker, narrator, {roll(kTam, 8), whisper(kMira, "Tam is hiding something.")}, "Tam finds the way out.");
    check_played(s.play_turn(kTam, "I look for the way out."));
    CHECK(!s.correct(kTam, 5, "It was evening, not morning.").rewrite);
}

}  // namespace carry_test
