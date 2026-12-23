// Saves of save format 3 (BRIEF-S7-11, test 4), made by the engine of stage six: the chronicle of
// road.hpp, and one of the V5 starter as it was then. Each is carried over to its experience as it now
// stands and played on for a turn.
#include <algorithm>
#include <cstddef>
#include <string>

#include "carried.hpp"

using namespace carry_test;

namespace {

void the_road() {
    TempDir tmp("road");
    // The save's experience is road_then as it is here: only so do these lines hold what they should.
    const LoadedSave old = load_save("saves/road_stage_six", true);
    CHECK_EQ(old.header.format, 3);
    CHECK(!old.start);
    CHECK_EQ(old.header.content_hash, game_in(road_dir("road_then")).content_hash);

    // Without what the files said then, a line for each value that play and the files now differ in: so
    // for three that the files did not change (might, day and scene) and not for luck, which play made
    // what the files now say.
    const Game now = game_in(road_dir("road_now"));
    const Carried carried = carry(now, old);
    CHECK_LINES(report_of(carried),
                (Lines{
                    "left out: character.mira.oath: 'oath' is not a value of 'character'",
                    "left out: character.mira.pack: element 2: unknown reference 'item.map'",
                    "left out: character.mira.purse: 310 is above the maximum 200",
                    "left out: character.mira.scars: expected a text, got integer",
                    "left out: character.tam.bound_for: unknown reference 'the old mill'",
                    "left out: character.tam.knacks: element 1: unknown reference 'action.juggle'",
                    "left out: character.tam.mood: the text is 27 characters long, above the maximum 20",
                    "left out: pledge.salt.sealed_with: 'sealed_with' is not a value of 'pledge'",
                    "left out: pledge.salt.worth: 80 is above the maximum 50",
                    "left out: rumour.toll.heard: the experience has no 'rumour.toll' now",
                    R"(kept: character.mira.bound_for: "scene.ford" from play; the files now start it at "scene.inn")",
                    "kept: character.mira.hit_points: 7 from play; the files now start it at 15",
                    R"(kept: character.mira.knacks: ["action.roll","action.count"] from play; the files now start it )"
                    R"(at ["action.roll"])",
                    R"(kept: character.mira.tale: "She crossed the ford in flood with the lantern in her teeth… )"
                    R"(from play; the files now start it at "Nobody has told it yet.")",
                    "kept: character.tam.luck: 0 from play; the files now start it at 1",
                    "kept: character.tam.might: 2 from play; the files now start it at 1",
                    R"(kept: character.tam.pack: ["item.lantern"] from play; the files now start it at )"
                    R"(["item.rope","item.blanket"])",
                    "kept: journey.main.day: 2 from play; the files now start it at 1",
                    R"(kept: journey.main.scene: "scene.mill" from play; the files now start it at "scene.inn")",
                }));
    CHECK_EQ(carried.values_changed, 11);
    CHECK_EQ(carried.entities_made, 4);

    write_carried(tmp / "new", carried);
    CHECK_EQ(load_save(tmp / "new").header.format, 4);
    CHECK_EQ(carried.records.back().from_format, 3);
    Scripted model;
    Session s = Session::resume(now, model.roles(), tmp / "new");
    CHECK_EQ(s.latest_turn(), 7);
    CHECK_EQ(s.tokens_total(), std::int64_t{13890});
    CHECK_EQ(s.scene(), "scene.mill");
    CHECK(!s.needs_opening());
    push_turn(model, model.narrator, {roll(kTam, 8), count(kTam, "hit_points", -1)}, "Tam ducks out.");
    check_played(s.play_turn(kTam, "I go first."));
    CHECK_EQ(display_of(s.store(), kTam, "hit_points"), "7");  // from the 8 the files now give him
    CHECK_EQ(s.latest_turn(), 8);
}

void the_starter() {
    TempDir tmp("starter");
    const LoadedSave old = load_save("saves/starter_stage_six", true);
    CHECK_EQ(old.header.format, 3);
    const Game now = game_in(fs::path("..") / ".." / "examples" / "v5_starter");
    CHECK(old.header.content_hash != now.content_hash);
    const Carried carried = carry(now, old);
    CHECK(carried.possible);
    const Lines report = report_of(carried);
    CHECK(std::all_of(report.begin(), report.end(), [](const std::string& l) { return starts_with(l, "kept: "); }));
    CHECK(contains(joined_lines(report),
                   R"(kept: character.player.name: "Edda Marsh" from play; the files now start it at "")"));
    CHECK_EQ(carried.values_changed, 26);
    CHECK_EQ(carried.entities_made, 7);
    // The ruling made in play had texts in applies_to; the starter declares it a list of references now.
    CHECK(carried.snapshot.entities.at("ruling.quay_truce").values.at("applies_to") ==
          (Value{List{Value{Ref{"action.feed"}}, Value{Ref{"action.check"}}}}));

    write_carried(tmp / "new", carried);
    Scripted model;
    Session s = Session::resume(now, model.roles(), tmp / "new");
    CHECK_EQ(s.latest_turn(), 9);
    CHECK_EQ(s.tokens_total(), std::int64_t{103670});
    CHECK_EQ(s.scene(), "scene.sail_loft");
    CHECK(!s.needs_opening());
    push_turn(model, model.narrator,
              {call("a", "action.check",
                    R"({"character":"character.player","pool":["attribute.wits","skill.awareness"],"difficulty":1})"),
               set("promise.thale_errand", "kept", "true")},
              "The parcel is where you left it.");
    const TurnResult turn = s.play_turn("character.player", "I carry the parcel, as I said I would.");
    check_played(turn);
    // The Storyteller still reads the ruling, the second session's turns, and what was corrected and flagged.
    const Request& request = model.requests().front();
    // The ruling stands with what was made since the session began, and not in the index, until a session
    // next opens: the log's own line that made it, which the index is worked out from, still holds texts.
    CHECK(contains(fresh_of(request), "- ruling.quay_truce: Nobody feeds on the quays between the bridges"));
    CHECK(contains(render_turns(request), "Chain lines, a mill mark"));
    CHECK(!contains(render_turns(request), "Small feet are already running"));  // that playing was replaced
    CHECK(contains(fresh_of(request), "Dilys told me in the pilot house, not in the loft."));
    CHECK(contains(fresh_of(request), "Marlowe"));
    CHECK_EQ(display_of(s.store(), "character.player", "health_superficial"), "2");
    CHECK_EQ(s.latest_turn(), 10);
}

}  // namespace

int main() {
    run("the_road", the_road);
    run("the_starter", the_starter);
    return test_result();
}
