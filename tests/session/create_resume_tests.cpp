// Made entities saved and continued (BRIEF-S6-04, test 4): entities made by the Storyteller's tool
// and by an action's script survive a save and a resume, a snapshot older than a create line
// replays it, and a continued session cannot make the same name again.
#include <cstddef>
#include <string>
#include <vector>

#include "made.hpp"

using namespace made_test;

namespace {

const std::string kSwearArgs =
    R"({"by":"character.wren","to":"character.marcus","name":"safe_passage","words":"I will see you through."})";

// The model's replies for turn `n`, 1 to 4: Ilse by the tool, a promise by a script, Tomas by the tool,
// and a turn that makes nothing.
void push_turn(Scripted& model, int n) {
    switch (n) {
        case 1:
            model.push(ask({call("t1", "engine.create", create_args("person", "ilse", kIlseValues))}));
            push_narration(model, "A woman waits by the water.");
            break;
        case 2:
            model.push(ask({call("t2", "action.swear", kSwearArgs)}));
            push_narration(model, "Wren gives her word.");
            break;
        case 3:
            model.push(ask({call("t3", "engine.create",
                                 create_args("person", "tomas", R"({"epithet":"the ferryman","attitude":-1})"))}));
            push_narration(model, "Her brother joins her.");
            break;
        default:
            push_narration(model, "The river runs on.");
            break;
    }
}

const std::vector<std::string> kInputs = {"Who is she?", "I swear it.", "Who is he?", "We cross."};

void play(Session& session, Scripted& model, int from, int to) {
    for (int n = from; n <= to; ++n) {
        push_turn(model, n);
        const TurnResult turn =
            session.play_turn(n % 2 == 1 ? kWren : kAsh, kInputs[static_cast<std::size_t>(n - 1)]);
        CHECK_EQ(turn.rejected_calls, 0);
    }
}

struct Whole {
    std::string digest_after_two;
    std::string digest;
    std::string log;
    std::string snapshot;
};

Whole uninterrupted(const Game& game, const fs::path& dir) {
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    Whole w;
    play(session, model, 1, 2);
    w.digest_after_two = session.store().digest();
    play(session, model, 3, 4);
    w.digest = session.store().digest();
    w.log = read_bytes(dir / "log.jsonl");
    w.snapshot = read_bytes(dir / "snapshot.json");
    return w;
}

// Plays turns 3 and 4 on a continued save and checks it ends as the uninterrupted one did.
void finish_and_compare(const Game& game, const fs::path& dir, const Whole& whole) {
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(resumed.store().digest(), whole.digest_after_two);
    CHECK(resumed.store().find("person.ilse") != nullptr);
    CHECK(resumed.store().find("promise.safe_passage") != nullptr);
    play(resumed, model, 3, 4);
    CHECK_EQ(resumed.store().digest(), whole.digest);
    CHECK_EQ(read_bytes(dir / "log.jsonl"), whole.log);
    CHECK_EQ(read_bytes(dir / "snapshot.json"), whole.snapshot);
}

void saved_and_continued() {
    const Game game = made_game();
    TempDir tmp("create_resume");
    const Whole whole = uninterrupted(game, tmp / "a");
    CHECK(whole.digest_after_two != whole.digest);

    // Stopped after two turns: the snapshot holds both made entities.
    const fs::path b = tmp / "b";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, b);
        play(first, model, 1, 2);
        CHECK_EQ(first.store().digest(), whole.digest_after_two);
    }
    const LoadedSave saved = load_save(b);
    CHECK(saved.snapshot.entities.count("person.ilse") == 1);
    CHECK(saved.snapshot.entities.count("promise.safe_passage") == 1);
    finish_and_compare(game, b, whole);
}

void snapshot_before_the_create_lines() {
    const Game game = made_game();
    TempDir tmp("create_resume_replay");
    const Whole whole = uninterrupted(game, tmp / "a");

    // The snapshot put back to the session's start: both create lines are replayed.
    const fs::path c = tmp / "c";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, c);
        const std::string initial = read_bytes(c / "snapshot.json");
        play(first, model, 1, 2);
        write_bytes(c / "snapshot.json", initial);
        fs::remove(c / "snapshot_before.json");  // no snapshot kept before the start (BRIEF-S6-09)
    }
    CHECK(load_save(c).snapshot.entities.count("person.ilse") == 0);
    finish_and_compare(game, c, whole);

    // The snapshot put back to the end of turn 1: the script's create line is replayed.
    const fs::path d = tmp / "d";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, d);
        play(first, model, 1, 1);
        const std::string after_one = read_bytes(d / "snapshot.json");
        play(first, model, 2, 2);
        write_bytes(d / "snapshot.json", after_one);
    }
    const LoadedSave cut = load_save(d);
    CHECK(cut.snapshot.entities.count("person.ilse") == 1);
    CHECK(cut.snapshot.entities.count("promise.safe_passage") == 0);
    finish_and_compare(game, d, whole);
}

void the_same_name_again() {
    const Game game = made_game();
    TempDir tmp("create_resume_again");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        play(first, model, 1, 2);
    }
    Scripted model;
    Session resumed = Session::resume(game, model.roles(), dir);
    const std::string digest = resumed.store().digest();
    model.push(ask({call("c1", "engine.create", create_args("person", "ilse", kIlseValues)),
                    call("c2", "action.swear", kSwearArgs)}));
    push_narration(model, "Nothing new.");
    Recorder r;
    const TurnResult turn = resumed.play_turn(kWren, "Again.", r.listener());
    CHECK_EQ(turn.rejected_calls, 2);
    CHECK_EQ(turn.call_results.size(), std::size_t{2});
    if (turn.call_results.size() == 2) {
        CHECK_EQ(turn.call_results[0], rejection("person.ilse: 'person.ilse' is already taken"));
        CHECK(contains(turn.call_results[1], "promise.safe_passage: 'promise.safe_passage' is already taken"));
    }
    CHECK_LINES(r.lines, Lines{});
    CHECK_EQ(resumed.store().digest(), digest);
}

}  // namespace

int main() {
    run("saved_and_continued", saved_and_continued);
    run("snapshot_before_the_create_lines", snapshot_before_the_create_lines);
    run("the_same_name_again", the_same_name_again);
    return test_result();
}
