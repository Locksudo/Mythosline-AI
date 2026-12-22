// What carry keeps, leaves out and takes from the files (BRIEF-S7-11, test 1), on The Salt Road: its
// chronicle (road.hpp) played by this engine on road_then, a turn put back after it, and carried over to
// road_now. Then the new save is played, and carried over again, to the same files and to a third
// version of them. And a log that does not replay is refused.
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "carried.hpp"

using namespace carry_test;

namespace {

LogRecord op_record(Op op) {
    LogRecord r;
    r.type = RecordType::Op;
    r.op = std::move(op);
    return r;
}

// Plays the chronicle in `dir`, and after it a turn of Mira's, who turns towards the mill made in play,
// and one of Tam's that is put back: what it did to his hit points does not count as play.
void play_the_road(const Game& game, const fs::path& dir) {
    {
        Scripted model;
        Session s(game, model.roles(), Dice::seeded(kRoadSeed), {}, dir);
        play_first_session(s, model, model.narrator);
    }
    Scripted model;
    Session s = Session::resume(game, model.roles(), dir);
    play_second_session(s, model, model.narrator);
    push_turn(model, model.narrator, {write(kMira, "bound_for", "scene.mill")}, "Mira turns back.");
    check_played(s.play_turn(kMira, "I turn back to the mill."));
    model.push(ask({count(kTam, "hit_points", -3)}));
    model.push_failure("timed out");
    CHECK(s.play_turn(kTam, "I climb after her.").put_back);
}

const std::string kTaleKept =
    R"(tale="She crossed the ford in flood with the lantern in her teeth, crying \"Allée!\" all the way.")";
const std::string kTaleShown = R"("She crossed the ford in flood with the lantern in her teeth… from play;)";

void the_values(const Game& now, const LoadedSave& old) {
    const Carried carried = carry(now, old);
    CHECK_LINES(report_of(carried),
                (Lines{
                    // Its name is gone; an item of the list is; it is over its range; of another kind; it
                    // names nothing; an item names nothing; and over its length.
                    "left out: character.mira.oath: 'oath' is not a value of 'character'",
                    "left out: character.mira.pack: element 2: unknown reference 'item.map'",
                    "left out: character.mira.purse: 310 is above the maximum 200",
                    "left out: character.mira.scars: expected a text, got integer",
                    "left out: character.tam.bound_for: unknown reference 'the old mill'",
                    "left out: character.tam.knacks: element 1: unknown reference 'action.juggle'",
                    "left out: character.tam.mood: the text is 27 characters long, above the maximum 20",
                    // Two values of an entity made in play, which take their schema's defaults.
                    "left out: pledge.salt.sealed_with: 'sealed_with' is not a value of 'pledge'",
                    "left out: pledge.salt.worth: 80 is above the maximum 50",
                    // An entity the files no longer have; rumour.salt, which play never touched, goes unsaid.
                    "left out: rumour.toll.heard: the experience has no 'rumour.toll' now",
                    // The files changed these too. Tam's luck is what it was when the story began, and
                    // Mira's is what the files now say: play touched both, so both are play's.
                    "kept: character.mira.hit_points: 7 from play; the files now start it at 15, not 12",
                    "kept: character.mira.luck: 1 from play; the files now start it at 1, not 0",
                    "kept: character.mira.tale: " + kTaleShown +
                        R"( the files now start it at "Nobody has told it yet.", not "")",
                    "kept: character.tam.luck: 0 from play; the files now start it at 1, not 0",
                    R"(kept: character.tam.pack: ["item.lantern"] from play; the files now start it at )"
                    R"(["item.rope","item.blanket"], not ["item.rope"])",
                }));
    CHECK(carried.possible);
    CHECK_EQ(carried.values_changed, 11);
    CHECK_EQ(carried.entities_made, 4);

    // The store: what play never changed is the files', and so are might, which only a turn played again
    // had changed, Tam's hit points, which only the turn put back had, and saves, which is new.
    const Snapshot& s = carried.snapshot;
    CHECK_EQ(values_of(s, kMira),
             R"(bound_for=scene.mill hit_points=7 knacks=[action.roll, action.count] luck=1 might=3 mood="" )"
             R"(name="Mira" pack=[item.rope] purse=20 saves=3 scars="none to speak of" )" + kTaleKept);
    CHECK_EQ(values_of(s, kTam),
             R"(bound_for=scene.inn hit_points=8 knacks=[] luck=0 might=2 mood="" name="Tam" pack=[item.lantern] )"
             R"(purse=25 saves=3 scars="none to speak of" tale="Nobody has told it yet.")");
    CHECK_EQ(values_of(s, "journey.main"), R"(day=2 scene=scene.mill weather="clear")");
    CHECK_EQ(values_of(s, "pledge.salt"),
             R"(kept=false made_by=character.tam words="A sack of salt by spring." worth=1)");
    CHECK_EQ(values_of(s, "ruling.tolls"),
             R"(applies_to=[action.roll] words="A toll is haggled over once, not twice.")");
    CHECK_LINES(ids_of(s), (Lines{"camp_log.first", "character.mira", "character.tam", "item.blanket", "item.lantern",
                                  "item.rope", "journey.main", "pledge.salt", "ruling.tolls", "scene.ford",
                                  "scene.inn", "scene.mill"}));

    // A text that names an action or an entity is a reference now, one made in play included.
    const auto& mira = s.entities.at(kMira).values;
    CHECK(mira.at("bound_for") == Value{Ref{"scene.mill"}});
    CHECK(mira.at("knacks") == (Value{List{Value{Ref{"action.roll"}}, Value{Ref{"action.count"}}}}));
    CHECK(s.entities.at("ruling.tolls").values.at("applies_to") == Value{List{Value{Ref{"action.roll"}}}});

    // The start snapshot is the files' own store, and so the next carry-over knows what they said.
    CHECK_LINES(ids_of(carried.start), (Lines{"character.mira", "character.tam", "item.blanket", "item.lantern",
                                              "item.rope", "journey.main", "scene.ford", "scene.inn"}));
    for (const Entity& e : now.entities) CHECK(carried.start.entities.at(e.id) == e);
    CHECK_EQ(carried.start.log_position, std::size_t{0});

    // The log is the old one, every line of it, and a carried line; the snapshot is taken at its end.
    CHECK_EQ(carried.records.size(), old.records.size() + 1);
    CHECK(std::equal(old.records.begin(), old.records.end(), carried.records.begin()));
    LogRecord last;
    last.type = RecordType::Carried;
    last.from_format = 4;
    last.from_hash = old.header.content_hash;
    CHECK(carried.records.back() == last);
    CHECK_EQ(s.log_position, carried.records.size());
    CHECK(carried.header == (SaveHeader{kSaveFormat, "The Salt Road", now.content_hash, "scene.inn"}));
}

// The same save again: what was left out the first time is the files' now, and is not from play.
void carried_twice(const Game& now, const LoadedSave& old, const fs::path& tmp) {
    write_carried(tmp / "second", carry(now, old));
    const LoadedSave second = load_save(tmp / "second");
    const Carried again = carry(now, second);
    CHECK_LINES(report_of(again), Lines{});
    // Mira's luck and the weather are play's, but equal to what the files said at the first carry-over.
    CHECK_EQ(again.values_changed, 9);
    CHECK_EQ(again.entities_made, 4);
    CHECK(again.snapshot.entities == second.snapshot.entities);
    CHECK_EQ(again.records.size(), old.records.size() + 2);

    // Play touches three values that were left out: one ends where it began, which counts all the same,
    // since that was after the carry-over.
    {
        Scripted model;
        Session s = Session::resume(now, model.roles(), tmp / "second");
        push_turn(model, model.narrator,
                  {count(kMira, "purse", 5), write(kTam, "mood", "low"), write(kTam, "mood", ""),
                   gain(kMira, "pack", "item.blanket")},
                  "She packs.");
        check_played(s.play_turn(kMira, "I pack."));
    }

    // A third version of the files. Mira's scars were left out, and no play since: the files' own.
    const fs::path third = copy_road_now(tmp / "road_third");
    edit(third / "characters/mira.toml", "purse = 20", "purse = 40\nscars = \"one, on the left hand\"\nluck = 4");
    edit(third / "characters/mira.toml", "hit_points = 15", "hit_points = 18");
    edit(third / "characters/tam.toml", "purse = 25", "purse = 30\nmood = \"wary\"");
    const Carried last = carry(game_in(third), load_save(tmp / "second"));
    CHECK_LINES(report_of(last),
                (Lines{
                    "kept: character.mira.hit_points: 7 from play; the files now start it at 18, not 15",
                    "kept: character.mira.purse: 25 from play; the files now start it at 40, not 20",
                    R"(kept: character.tam.mood: "" from play; the files now start it at "wary", not "")",
                }));
    CHECK_EQ(last.values_changed, 12);
    CHECK_EQ(values_of(last.snapshot, kMira),
             R"(bound_for=scene.mill hit_points=7 knacks=[action.roll, action.count] luck=4 might=3 mood="" )"
             R"(name="Mira" pack=[item.rope, item.blanket] purse=25 saves=3 scars="one, on the left hand" )" + kTaleKept);
    CHECK(contains(values_of(last.snapshot, kTam), R"( mood="" name="Tam" pack=[item.lantern] purse=30 )"));
}

// A damaged log is refused with the line at fault, and an experience no file of which changed is
// carried over with nothing said.
void does_not_replay(const Game& then, const Game& now, const LoadedSave& old) {
    const Carried same = carry(then, old);
    CHECK_LINES(report_of(same), Lines{});
    CHECK(same.possible);

    const auto damaged = [&old](LogRecord r) {
        LoadedSave save = old;
        save.records.push_back(std::move(r));
        return save;
    };
    const std::string at = "the save does not replay: log line " + std::to_string(old.records.size() + 1) + ": ";
    const auto reason = [&now](const LoadedSave& save) { return ERROR_FROM(SaveError, carry(now, save)); };
    CHECK_EQ(reason(damaged(op_record(Op{OpType::Set, "character.nobody", "name", Value{std::string("No one")}}))),
             at + "character.nobody.name: unknown entity 'character.nobody'");
    CHECK_EQ(reason(damaged(op_record(Op{OpType::Remove, kTam, "pack", Value{Ref{"item.rope"}}}))),
             at + "character.tam.pack: 'item.rope' is not in the list");
    CHECK_EQ(reason(damaged(op_record(Op{OpType::Adjust, kTam, "name", Value{std::int64_t{1}}}))),
             at + "character.tam.name: only an integer is adjusted, by an integer");
    LogRecord roll;
    roll.type = RecordType::Roll;
    roll.count = 1;
    roll.sides = 20;
    roll.dice = {21};
    const std::string rolled = reason(damaged(roll));
    CHECK_STARTS(rolled, at + "re-rolling 1d20 gives [");
    CHECK(contains(rolled, "], but the log has [21]"));
}

}  // namespace

int main() {
    run("carry_values", [] {
        TempDir tmp("carry_values");
        const Game then = game_in(road_dir("road_then"));
        const Game now = game_in(road_dir("road_now"));
        play_the_road(then, tmp / "old");
        const LoadedSave old = load_save(tmp / "old");
        the_values(now, old);
        carried_twice(now, old, tmp.path());
        does_not_replay(then, now, old);
    });
    return test_result();
}
