// What a chronicle cannot do without (BRIEF-S7-11, test 2): each thing taken out of a copy of road_now on
// its own, and then all at once, against the chronicle saves/road_stage_six. Nothing is carried over
// then, and the command writes nothing.
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "carried.hpp"
#include "cli.hpp"

using namespace carry_test;

namespace {

const fs::path kSave = "saves/road_stage_six";

struct Edit {
    const char* name;
    void (*make)(const fs::path& experience);
    Lines missing;
};

void no_tam(const fs::path& e) {
    edit(e / "experience.toml", R"(players = ["character.mira", "character.tam"])", R"(players = ["character.mira"])");
}
void no_kind(const fs::path& e) {
    fs::remove(e / "rules/schema/ruling.toml");
}
void id_taken(const fs::path& e) {
    fs::create_directories(e / "pledges");
    write_bytes(e / "pledges/salt.toml", "words = \"Salt for all.\"\nmade_by = \"character.mira\"\n");
}
// The files name no scene value now, so the scene being played is the one the save says it started on.
void no_scene(const fs::path& e) {
    edit(e / "experience.toml", "scene = { of = \"journey.main\", value = \"scene\" }\n", "");
    edit(e / "experience.toml", R"(start = "scene.inn")", R"(start = "scene.ford")");
    edit(e / "journey/main.toml", "scene.inn", "scene.ford");
    edit(e / "rules/schema/character.toml", "default = \"scene.inn\"", "default = \"scene.ford\"");
    fs::remove(e / "scenes/inn.toml");
}
void no_place_for_a_value(const fs::path& e) {
    edit(e / "rules/schema/pledge.toml", "[values.words]\nkind = \"text\"\n",
         "[values.words]\nkind = \"text\"\nmax_length = 10\n\n[values.witness]\nkind = \"reference\"\n");
}
void no_session(const fs::path& e) {
    edit(e / "experience.toml",
         "[session]\nopening = \"action.set_out\"\nclosing = \"action.make_camp\"\nrecord = \"camp_log\"\n", "");
}

const std::vector<Edit>& edits() {
    static const std::vector<Edit> all = {
        {"session", no_session,
         {"missing: [session]: the story has an opening or a closing turn, and experience.toml has no [session] now"}},
        {"player", no_tam,
         {"missing: character.tam: it is a player's character in the story, and the experience does not list it in "
          "players now"}},
        {"id", id_taken,
         {"missing: pledge.salt: it was made in play, and a file of the experience has its ID now"}},
        {"value", no_place_for_a_value,
         {"missing: pledge.salt.witness: the save has no such value, and 'pledge' gives it no default",
          "missing: pledge.salt.words: the text is 25 characters long, above the maximum 10, and 'pledge' gives it no "
          "default"}},
        {"kind", no_kind,
         {"missing: ruling.tolls: it was made in play, and the experience has no kind 'ruling' now"}},
        {"scene", no_scene,
         {"missing: scene.inn: it is the scene being played, and the experience has no such scene now"}},
    };
    return all;
}

Lines missing_of(const Carried& carried) {
    Lines out;
    for (const std::string& line : report_of(carried)) {
        if (starts_with(line, "missing: ")) out.push_back(line);
    }
    return out;
}

class StringOutput : public cli::Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// Runs the command with --to, which must refuse with the report's lines and the count, and write nothing.
void nothing_is_written(const fs::path& experience, const fs::path& to, const Carried& carried, int missing) {
    StringOutput out;
    StringOutput err;
    CHECK_EQ(cli::run_command_line({"carry", experience.string(), "--from", kSave.string(), "--to", to.string()}, out,
                                   err),
             1);
    CHECK_EQ(out.text, joined_lines(report_of(carried)) + "cannot be carried over: " + std::to_string(missing) +
                           " missing\n");
    CHECK_EQ(err.text, std::string());
    CHECK(!fs::exists(to));
}

void one_at_a_time() {
    TempDir tmp("one_at_a_time");
    const LoadedSave old = load_save(kSave, true);
    CHECK(carry(game_in(road_dir("road_now")), old).possible);
    for (const Edit& e : edits()) {
        const fs::path experience = copy_road_now(tmp / e.name);
        e.make(experience);
        const Carried carried = carry(game_in(experience), old);
        CHECK(!carried.possible);
        CHECK_LINES(missing_of(carried), e.missing);
        // The missing come first, and then what the report always says.
        CHECK(starts_with(report_of(carried).front(), "missing: "));
        CHECK(starts_with(report_of(carried).back(), "kept: "));
        nothing_is_written(experience, tmp / "new", carried, static_cast<int>(e.missing.size()));
    }
}

void all_at_once() {
    TempDir tmp("all_at_once");
    const fs::path experience = copy_road_now(tmp / "road");
    Lines expected;
    for (const Edit& e : edits()) {
        // A file of a pledge would need the values that the pledge made in play has not: its ID is taken
        // after them here.
        e.make(experience);
        // pledge.salt cannot be kept whatever its values are, once a file has its ID.
        if (std::string(e.name) != "value") expected.insert(expected.end(), e.missing.begin(), e.missing.end());
    }
    write_bytes(experience / "pledges/salt.toml",
                "words = \"Salt.\"\nmade_by = \"character.mira\"\nwitness = \"character.mira\"\n");
    const Carried carried = carry(game_in(experience), load_save(kSave, true));
    CHECK_LINES(missing_of(carried), expected);
    nothing_is_written(experience, tmp / "new", carried, static_cast<int>(expected.size()));
}

// Without a scene value the save's start scene is the one being played. With one, the scene it names
// is, and a start scene that is gone is not missed.
void the_scene() {
    TempDir tmp("the_scene");
    const LoadedSave old = load_save(kSave, true);
    const fs::path experience = copy_road_now(tmp / "road");
    edit(experience / "experience.toml", "scene = { of = \"journey.main\", value = \"scene\" }\n", "");
    CHECK_EQ(carry(game_in(experience), old).header.start_scene, "scene.inn");

    const fs::path elsewhere = copy_road_now(tmp / "elsewhere");
    edit(elsewhere / "experience.toml", R"(start = "scene.inn")", R"(start = "scene.ford")");
    edit(elsewhere / "journey/main.toml", "scene.inn", "scene.ford");
    edit(elsewhere / "rules/schema/character.toml", "default = \"scene.inn\"", "default = \"scene.ford\"");
    fs::remove(elsewhere / "scenes/inn.toml");
    const Carried carried = carry(game_in(elsewhere), old);
    CHECK(carried.possible);
    CHECK_EQ(carried.header.start_scene, "scene.mill");  // made in play, and where the story is

    // The scene the story moved to is gone from the files: the value that names it is left out like any
    // other, and the story goes on where the files start it.
    LoadedSave at_the_ford = old;
    LogRecord moved;
    moved.op = Op{OpType::Set, "journey.main", "scene", Value{Ref{"scene.ford"}}};
    at_the_ford.records.push_back(moved);
    const fs::path no_ford = copy_road_now(tmp / "no_ford");
    fs::remove(no_ford / "scenes/ford.toml");
    const Carried moved_back = carry(game_in(no_ford), at_the_ford);
    CHECK(moved_back.possible);
    CHECK(contains(joined_lines(report_of(moved_back)),
                   "left out: journey.main.scene: unknown reference 'scene.ford'\n"));
    CHECK_EQ(values_of(moved_back.snapshot, "journey.main"), "day=2 scene=scene.inn weather=\"clear\"");
}

// A player who never wrote a line: Tam, told something in the first story, and the maker of a correction
// in the second. A whisper in a turn that was put back was never told.
void a_player_with_no_line() {
    TempDir tmp("no_line");
    const Game then = game_in(road_dir("road_then"));
    const fs::path experience = copy_road_now(tmp / "road");
    no_tam(experience);
    const Game now = game_in(experience);
    const Lines tam_is_missing = edits()[1].missing;
    {
        Scripted model;
        Session s(then, model.roles(), Dice::seeded(kRoadSeed), {}, tmp / "whispered");
        push_narration(model, "Morning.");
        s.open();
        model.push(ask({whisper(kTam, "Something moves.")}));
        model.push_failure("timed out");
        CHECK(s.play_turn(kMira, "I listen.").put_back);
        CHECK_LINES(missing_of(carry(now, load_save(tmp / "whispered"))), Lines{});
        push_turn(model, model.narrator, {whisper(kTam, "Something moves.")}, "The wind turns.");
        check_played(s.retry());
        CHECK_LINES(missing_of(carry(now, load_save(tmp / "whispered"))), tam_is_missing);
    }
    Scripted model;
    Session s(then, model.roles(), Dice::seeded(kRoadSeed), {}, tmp / "corrected");
    push_narration(model, "Morning.");
    s.open();
    push_narration(model, "The wind turns.");
    s.play_turn(kMira, "I listen.");
    CHECK(!s.correct(kTam, 2, "It was still.").rewrite);
    CHECK_LINES(missing_of(carry(now, load_save(tmp / "corrected"))), tam_is_missing);
}

}  // namespace

int main() {
    run("one_at_a_time", one_at_a_time);
    run("all_at_once", all_at_once);
    run("the_scene", the_scene);
    run("a_player_with_no_line", a_player_with_no_line);
    return test_result();
}
