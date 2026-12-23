// A character made on the V5 starter's first, smaller sheet gains the rest of the full one (BRIEF-S7-15):
// saves/starter_stage_six, a chronicle of the starter as stage six left it, is carried over to
// examples/v5_starter and played on. A test case of the starter's own cannot show this, since it starts
// from the starter's files, in which no character is made.
#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "carried.hpp"

using namespace carry_test;

namespace {

const std::string kPlayer = "character.player";

Game starter() {
    return game_in(fs::path("..") / ".." / "examples" / "v5_starter");
}

// The save carried over to the starter as it now is, in `dir`. Nothing of it may be left out.
void carry_edda(const Game& now, const LoadedSave& old, const fs::path& dir) {
    const Carried carried = carry(now, old);
    const Lines report = report_of(carried);
    CHECK(std::all_of(report.begin(), report.end(), [](const std::string& l) { return starts_with(l, "kept: "); }));
    // The ruling made in play named its actions in texts; the kind's declaration makes them references.
    CHECK(carried.snapshot.entities.at("ruling.quay_truce").values.at("applies_to") ==
          (Value{List{Value{Ref{"action.feed"}}, Value{Ref{"action.check"}}}}));
    write_carried(dir, carried);
}

// ---- The call ----

struct Choices {
    std::string attribute_4 = "dexterity";
    Lines attributes_3 = {"charisma", "stamina", "composure"};
    std::string attribute_1 = "resolve";
    // The balanced spread.
    Lines skills_4;
    Lines skills_3 = {"craft", "insight", "academics"};
    Lines skills_2 = {"persuasion", "occult", "investigation", "stealth", "etiquette"};
    Lines skills_1 = {"awareness", "larceny", "drive", "streetwise", "politics", "finance", "melee"};
};

std::string ids(const std::string& kind, const Lines& names) {
    std::string out = "[";
    for (const std::string& name : names) out += (out.size() > 1 ? ",\"" : "\"") + kind + "." + name + "\"";
    return out + "]";
}

// action.create_character with `c`, and with the five texts blank: they are not looked at.
ToolCall rated(const Choices& c) {
    return call("m", "action.create_character",
                R"({"name":"","concept":"","clan":" ","pronoun":"","voice":"","attribute_4":"attribute.)" + c.attribute_4 +
                    R"(","attributes_3":)" + ids("attribute", c.attributes_3) + R"(,"attribute_1":"attribute.)" +
                    c.attribute_1 + R"(","skills_4":)" + ids("skill", c.skills_4) + R"(,"skills_3":)" +
                    ids("skill", c.skills_3) + R"(,"skills_2":)" + ids("skill", c.skills_2) + R"(,"skills_1":)" +
                    ids("skill", c.skills_1) + "}");
}

ToolCall damage(const std::string& tracker, const std::string& kind, int amount) {
    return call("d", "action.damage",
                R"({"character":"character.player","tracker":")" + tracker + R"(","kind":")" + kind + R"(","amount":)" +
                    std::to_string(amount) + "}");
}

// Plays a turn of one call, and gives that call's result.
std::string result_of(Session& s, Scripted& model, ToolCall made) {
    push_turn(model, model.narrator, {std::move(made)}, "The lamp gutters.");
    const TurnResult turn = s.play_turn(kPlayer, "I take stock of myself.");
    CHECK_EQ(turn.call_results.size(), 1u);
    return turn.call_results.empty() ? std::string() : turn.call_results.front();
}

// What the action answers: the error, from its line in create_character.lua on, or the character made.
std::string refused(const std::string& error) {
    return R"({"ok":false,"error":"rules/actions/create_character.lua:)" + error + R"(","rolls":[]})";
}

std::string made_her(int health, int willpower) {
    return R"({"ok":true,"result":{"health":)" + std::to_string(health) + R"(,"name":"Edda Marsh","willpower":)" +
           std::to_string(willpower) + R"(},"rolls":[]})";
}

// ---- What the chronicle is ----

using Values = std::map<std::string, Value>;

Values player_of(const Session& s) {
    return s.store().find(kPlayer)->values;
}

// The character's values that the action writes, with the old ones it must leave as they were.
void check_rated(const Values& before, const Values& after, const Choices& c, int health, int willpower) {
    Values expected = before;
    for (auto& [name, value] : expected) {
        if (starts_with(name, "attribute.")) value = Value{std::int64_t{2}};
        if (starts_with(name, "skill.")) value = Value{std::int64_t{0}};
    }
    const auto rate = [&expected](const std::string& kind, const Lines& names, std::int64_t rating) {
        for (const std::string& name : names) expected.at(kind + "." + name) = Value{rating};
    };
    rate("attribute", {c.attribute_4}, 4);
    rate("attribute", c.attributes_3, 3);
    rate("attribute", {c.attribute_1}, 1);
    rate("skill", c.skills_4, 4);
    rate("skill", c.skills_3, 3);
    rate("skill", c.skills_2, 2);
    rate("skill", c.skills_1, 1);
    for (const char* old : {"attribute.charisma", "attribute.wits", "attribute.resolve", "skill.awareness",
                            "skill.intimidation", "skill.persuasion"}) {
        CHECK_EQ(to_display(expected.at(old)), to_display(before.at(old)));
    }
    expected.at("health_max") = Value{std::int64_t{health}};
    expected.at("willpower_max") = Value{std::int64_t{willpower}};
    expected.at("full_sheet") = Value{true};
    CHECK_EQ(values_text(after), values_text(expected));
}

// Every entity the chronicle made is as it was, but for what its kind has gained since, and for the
// references that were texts.
void check_made_kept(const Game& now, const LoadedSave& old, const Session& s) {
    int made = 0;
    for (const auto& [id, entity] : old.snapshot.entities) {
        const bool authored = std::any_of(now.entities.begin(), now.entities.end(),
                                          [&id = id](const Entity& e) { return e.id == id; });
        if (authored) continue;
        ++made;
        const Entity* kept = s.store().find(id);
        CHECK(kept != nullptr);
        if (kept == nullptr) continue;
        for (const auto& [name, value] : entity.values) {
            if (name != "applies_to") CHECK_EQ(to_display(kept->values.at(name)), to_display(value));
        }
    }
    CHECK_EQ(made, 7);
    CHECK_EQ(display_of(s.store(), "promise.thale_errand", "broken"), "false");
}

// ---- The tests ----

void the_rest_of_the_sheet() {
    TempDir tmp("rest");
    const Game now = starter();
    const LoadedSave old = load_save("saves/starter_stage_six", true);
    carry_edda(now, old, tmp / "new");
    Scripted model;
    std::optional<Session> open(Session::resume(now, model.roles(), tmp / "new"));
    Session& s = *open;
    const Values carried = player_of(s);
    CHECK_EQ(to_display(carried.at("created")), "true");
    CHECK_EQ(to_display(carried.at("full_sheet")), "false");
    CHECK_EQ(to_display(carried.at("attribute.stamina")), "1");  // the files' own, until she is rated
    CHECK_EQ(to_display(carried.at("skill.craft")), "0");

    // An attribute, and then a skill, that would move from the rating she has.
    Choices moved;
    std::swap(moved.attribute_4, moved.attributes_3[0]);
    CHECK_EQ(result_of(s, model, rated(moved)),
             refused("150: 'attribute.charisma' is already rated 3 and keeps that rating, not 4"));
    moved = Choices();
    moved.skills_1[1] = "intimidation";
    CHECK_EQ(result_of(s, model, rated(moved)),
             refused("150: 'skill.intimidation' is already rated 0 and keeps that rating, not 1"));
    CHECK_EQ(values_text(player_of(s)), values_text(carried));

    // Health was 3 and Wits, 5; it is Stamina and 3 now, and the two points of damage stay. Willpower was
    // Charisma and Resolve, 4; it is Composure and Resolve now, 4 as before. The texts are as they were.
    CHECK_EQ(result_of(s, model, rated(Choices())), made_her(6, 4));
    const Values full = player_of(s);
    check_rated(carried, full, Choices(), 6, 4);
    CHECK_EQ(to_display(full.at("health_superficial")), "2");
    CHECK_EQ(to_display(full.at("voice")), to_display(old.snapshot.entities.at(kPlayer).values.at("voice")));

    CHECK_EQ(result_of(s, model, rated(Choices())),
             refused("115: character.player is already made: action.create_character makes the character once"));
    CHECK_EQ(values_text(player_of(s)), values_text(full));
    CHECK_EQ(s.latest_turn(), 13);

    // And so the save has it.
    open.reset();
    const Session again = Session::resume(now, model.roles(), tmp / "new");
    CHECK_EQ(values_text(player_of(again)), values_text(full));
    check_made_kept(now, old, again);
}

// Health cannot shrink for her, since no attribute but Resolve may be at 1; Willpower does, from four
// boxes to three, with Composure at 2. She fills it with `marked` first, and `superficial` and
// `aggravated` are what is left of that.
void damage_gives_way(const char* name, const std::vector<ToolCall>& marked, const std::string& superficial,
                      const std::string& aggravated) {
    TempDir tmp(name);
    const Game now = starter();
    carry_edda(now, load_save("saves/starter_stage_six", true), tmp / "new");
    Scripted model;
    Session s = Session::resume(now, model.roles(), tmp / "new");
    push_turn(model, model.narrator, marked, "It has been a long night.");
    check_played(s.play_turn(kPlayer, "I sit with what I have done."));
    CHECK_EQ(integer_of(s.store(), kPlayer, "willpower_superficial") +
                 integer_of(s.store(), kPlayer, "willpower_aggravated"),
             4);

    Values before = player_of(s);
    Choices choices;
    choices.attributes_3[2] = "intelligence";
    CHECK_EQ(result_of(s, model, rated(choices)), made_her(6, 3));
    CHECK_EQ(display_of(s.store(), kPlayer, "willpower_superficial"), superficial);
    CHECK_EQ(display_of(s.store(), kPlayer, "willpower_aggravated"), aggravated);
    before.at("willpower_superficial") = *s.store().get(kPlayer, "willpower_superficial");
    before.at("willpower_aggravated") = *s.store().get(kPlayer, "willpower_aggravated");
    check_rated(before, player_of(s), choices, 6, 3);
}

void superficial_damage_gives_way_first() {
    damage_gives_way("superficial", {damage("willpower", "superficial", 2), damage("willpower", "aggravated", 2)}, "1", "2");
}

void then_aggravated() {
    damage_gives_way("aggravated", {damage("willpower", "aggravated", 4)}, "0", "3");
}

}  // namespace

int main() {
    run("the_rest_of_the_sheet", the_rest_of_the_sheet);
    run("superficial_damage_gives_way_first", superficial_damage_gives_way_first);
    run("then_aggravated", then_aggravated);
    return test_result();
}
