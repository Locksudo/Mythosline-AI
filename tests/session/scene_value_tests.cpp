// The current scene kept in the store (BRIEF-S6-04, test 5): where experience.toml names a scene
// value, each turn is played in the scene it names when the turn starts, or in the scene before
// when it names no scene; scene() follows it, a resume finds it again, and a start scene given as
// an option is written to it as the log's first line. Where no scene value is named, the session
// keeps the scene it started on.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "made.hpp"

using namespace made_test;

namespace {

const std::string kGate = "scene.elysium_gate";
const std::string kCourt = "scene.court";
const std::string kMove = R"({"to":"scene.court"})";
const std::string kToWren = R"({"entity":"chronicle.main","value":"scene","to":"character.wren"})";
const std::string kSetCourt =
    R"({"t":"op","op":"set","entity":"chronicle.main","value":"scene","arg":{"ref":"scene.court"}})";

std::string scene_heading(const std::string& scene) {
    return "## Current scene: " + scene + "\n";
}

// The model's replies for turn `n`: 1 moves to the court, 2 points the value at a character, 3 makes
// someone (so that turn 4's state grows from turn 3's), and later turns make no call.
void push_turn(Scripted& model, int n) {
    if (n == 1) {
        model.push(ask({call("t1", "action.move", kMove)}));
        push_narration(model, "You are shown into the court.");
    } else if (n == 2) {
        model.push(ask({call("t2", "engine.set_value", kToWren)}));
        push_narration(model, "All eyes turn to Wren.");
    } else if (n == 3) {
        model.push(ask({call("t3", "engine.create", create_args("person", "ilse", kIlseValues))}));
        push_narration(model, "A petitioner steps forward.");
    } else {
        push_narration(model, "The court murmurs.");
    }
}

std::vector<TurnResult> play(Session& session, Scripted& model, int from, int to) {
    std::vector<TurnResult> out;
    for (int n = from; n <= to; ++n) {
        push_turn(model, n);
        out.push_back(session.play_turn(kWren, "Turn " + std::to_string(n) + "."));
        CHECK_EQ(out.back().rejected_calls, 0);
    }
    return out;
}

std::string scene_value(const Store& store) {
    return display_of(store, "chronicle.main", "scene");
}

void moved_by_an_action_and_held_by_a_non_scene() {
    const Game game = made_game();
    TempDir tmp("scene_value");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, tmp / "save");
    CHECK_EQ(session.scene(), kGate);

    play(session, model, 1, 1);
    CHECK_EQ(session.scene(), kCourt);
    CHECK(starts_with(fresh_of(model.requests().front()), scene_heading(kGate)));

    // The value names a character: the next turn stays in the court, and so does scene().
    play(session, model, 2, 2);
    CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kCourt)));
    CHECK_EQ(scene_value(session.store()), std::string("character.wren"));
    CHECK_EQ(session.scene(), kCourt);
    play(session, model, 3, 3);
    CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kCourt)));
    CHECK_EQ(session.scene(), kCourt);
}

// A continued save resumes in the scene its store names, and in the scene before where it names
// none; and the next turn is sent exactly what it would have been sent with no stop, its estimate
// included, which grows from the size of the last turn's opening block, its scene's values included.
void continued_in_the_scene_the_store_names() {
    const Game game = made_game();
    TempDir tmp("scene_value_resume");
    std::vector<TurnResult> whole;
    std::string whole_request;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, tmp / "a");
        whole = play(session, model, 1, 4);
        whole_request = render(model.requests().back());
    }

    // Stopped after turn 1: the store names the court.
    {
        const fs::path dir = tmp / "b";
        {
            Scripted model;
            Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
            play(first, model, 1, 1);
        }
        CHECK_EQ(load_save(dir).header.start_scene, kGate);
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), dir);
        CHECK_EQ(resumed.scene(), kCourt);
        const std::vector<TurnResult> rest = play(resumed, model, 2, 4);
        CHECK_EQ(rest.back().context_estimate, whole.back().context_estimate);
        CHECK_EQ(render(model.requests().back()), whole_request);
    }

    // Stopped after turn 3: the store names a character, so the scene is the one before, the court.
    {
        const fs::path dir = tmp / "c";
        {
            Scripted model;
            Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
            play(first, model, 1, 3);
        }
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), dir);
        CHECK_EQ(resumed.scene(), kCourt);
        const std::vector<TurnResult> rest = play(resumed, model, 4, 4);
        CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kCourt)));
        CHECK_EQ(rest.back().context_estimate, whole.back().context_estimate);
        CHECK_EQ(render(model.requests().back()), whole_request);
    }
}

// A start scene given as an option is written to the value as the log's first line, before any turn.
void a_start_scene_given_as_an_option() {
    const Game game = made_game();
    TempDir tmp("scene_value_start");
    const fs::path dir = tmp / "save";
    SessionOptions opts;
    opts.start_scene = kCourt;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), opts, dir);
        CHECK_EQ(session.scene(), kCourt);
        CHECK_EQ(scene_value(session.store()), kCourt);
        const LoadedSave start = load_save(dir);
        CHECK_EQ(start.header.start_scene, kCourt);
        CHECK_EQ(start.snapshot.log_position, std::size_t{0});  // the snapshot is of the game's start
        CHECK_LINES(log_lines(dir), (Lines{kSetCourt}));

        Recorder r;
        push_narration(model, "The court murmurs.");
        session.play_turn(kWren, "I look around.", r.listener());
        CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kCourt)));
        CHECK_LINES(r.lines, Lines{});
    }
    CHECK_EQ(log_lines(dir).at(0), kSetCourt);
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(resumed.scene(), kCourt);
    push_narration(model, "Still the court.");
    resumed.play_turn(kAsh, "I wait.");
    CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kCourt)));

    // The same before any turn and with the snapshot of the game's start: the line is replayed.
    TempDir tmp2("scene_value_start_only");
    {
        ScriptedBackend unused;
        Session session(game, unused, Dice::seeded(kSeed), opts, tmp2 / "save");
    }
    ScriptedBackend again;
    const Session only = Session::resume(game, again, tmp2 / "save");
    CHECK_EQ(only.scene(), kCourt);
    CHECK_EQ(scene_value(only.store()), kCourt);

    // An option naming the scene the value already names writes nothing; nor does an unsaved session log.
    TempDir tmp3("scene_value_start_same");
    SessionOptions same;
    same.start_scene = kGate;
    {
        ScriptedBackend unused;
        Session session(game, unused, Dice::seeded(kSeed), same, tmp3 / "save");
        CHECK_EQ(session.scene(), kGate);
    }
    CHECK(log_lines(tmp3 / "save").empty());
    ScriptedBackend unsaved_model;
    const Session unsaved(game, unsaved_model, Dice::seeded(kSeed), opts);
    CHECK_EQ(unsaved.scene(), kCourt);
    CHECK_EQ(scene_value(unsaved.store()), kCourt);
}

// Where experience.toml names no scene value, the session keeps the scene it started on, whatever
// the store holds.
void no_scene_value_named() {
    Game game = made_game();
    game.scene.reset();
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    play(session, model, 1, 1);
    CHECK_EQ(scene_value(session.store()), kCourt);
    CHECK_EQ(session.scene(), kGate);
    play(session, model, 4, 4);
    CHECK(starts_with(fresh_of(model.requests().back()), scene_heading(kGate)));

    // Nor is a start scene given as an option written anywhere.
    TempDir tmp("scene_value_none");
    SessionOptions opts;
    opts.start_scene = kCourt;
    {
        ScriptedBackend unused;
        const Session started(game, unused, Dice::seeded(kSeed), opts, tmp / "save");
        CHECK_EQ(started.scene(), kCourt);
        CHECK_EQ(scene_value(started.store()), kGate);
    }
    CHECK(log_lines(tmp / "save").empty());

    // The coterie names no scene value either: its one scene throughout.
    const Game coterie = example_game("v5_coterie");
    CHECK(!coterie.scene);
    Scripted coterie_model;
    Session played(coterie, coterie_model.roles(), Dice::seeded(kSeed));
    push_narration(coterie_model, "Rain falls.");
    played.play_turn(kWren, "I wait.");
    CHECK_EQ(played.scene(), kGate);
}

}  // namespace

int main() {
    run("moved_by_an_action_and_held_by_a_non_scene", moved_by_an_action_and_held_by_a_non_scene);
    run("continued_in_the_scene_the_store_names", continued_in_the_scene_the_store_names);
    run("a_start_scene_given_as_an_option", a_start_scene_given_as_an_option);
    run("no_scene_value_named", no_scene_value_named);
    return test_result();
}
