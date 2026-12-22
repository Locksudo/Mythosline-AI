// References to actions in play (BRIEF-S7-06; design sections 7 and 8, D-105), over
// tests/session/fixtures/rulings: the Storyteller makes a ruling about an action and an entity, an
// action takes an action's ID as a reference argument, and both survive a save and a resume; a
// reference that names nothing is refused everywhere in the same words, in a tool call, a snapshot
// and a log line; and an action is still no entity: it has no card, no look-up finds it, it is never
// the current scene, and in a list that shows entities to a player it shows nothing.
#include <cstddef>
#include <string>
#include <vector>

#include "look.hpp"

using namespace made_test;

namespace {

const std::string kRoom = "scene.reading_room";

// The arguments of an action.cite call.
std::string cite_args(const std::string& entity, const std::string& what) {
    return R"({"entity":")" + entity + R"(","what":")" + what + R"("})";
}

// The values of ruling.whispers, about an action and an entity.
const std::string kWhispers =
    R"({"about":["action.search","character.wren"],"reason":"A trade.","words":"A whispered search is slower."})";

// The card of ruling.whispers, as made: each ID is shown as any reference's is.
const std::string kWhispersCard =
    "### ruling.whispers\n"
    "words = \"A whispered search is slower.\"\n"
    "about = [action.search, character.wren]\n"
    "Storyteller only:\n"
    "reason = \"A trade.\"\n";

// Plays one turn in which the Storyteller makes `calls`, and returns what they came to.
TurnResult play(Session& session, Scripted& model, std::vector<ToolCall> calls) {
    model.push(ask(std::move(calls)));
    push_narration(model, "The lamps burn low.");
    return session.play_turn(kWren, "I read on.");
}

// The IDs of the players who may see the value `value` of `id`, as the session's store now is.
std::vector<std::string> viewers(const Game& game, const Session& session, const std::string& id,
                                 const std::string& value) {
    const Entity* e = session.store().find(id);
    CHECK(e != nullptr);
    return e != nullptr ? viewers_of_value(game, session.store(), *e, value) : std::vector<std::string>{};
}

// The ruling made, the argument taken, and a resume that finds both.
void made_saved_and_continued() {
    const Game game = load_game("rulings");
    TempDir tmp("action_references");
    const fs::path dir = tmp / "save";
    std::string digest;
    std::string initial;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        initial = read_bytes(dir / "snapshot.json");
        const TurnResult first =
            play(session, model, {call("c1", "engine.create", create_args("ruling", "whispers", kWhispers))});
        CHECK(first.call_results == Lines{R"({"ok":true,"id":"ruling.whispers"})"});
        CHECK_EQ(display_of(session.store(), "ruling.whispers", "about"), "[action.search, character.wren]");
        CHECK(contains(joined_lines(log_lines(dir)),
                       R"("about":[{"ref":"action.search"},{"ref":"character.wren"}])"));

        const TurnResult second = play(session, model, {call("c2", "action.cite", cite_args(kRoom, "action.cite"))});
        CHECK(second.call_results == Lines{R"({"ok":true,"result":{"cited":"action.cite"},"rolls":[]})"});
        CHECK_EQ(display_of(session.store(), kRoom, "about"), "[action.cite]");
        digest = session.store().digest();
    }

    // From the snapshot of the last turn, whose references are checked once every entity is in.
    {
        Scripted model;
        Session resumed = Session::resume(game, model.roles(), dir);
        CHECK_EQ(resumed.store().digest(), digest);
        CHECK_EQ(display_of(resumed.store(), "ruling.whispers", "about"), "[action.search, character.wren]");
        CHECK_EQ(display_of(resumed.store(), kRoom, "about"), "[action.cite]");
        CHECK_EQ(display_of(resumed.store(), "ruling.lamps", "about"), "[action.search, scene.reading_room]");
    }

    // From the snapshot of the session's start: the create and the add are replayed from the log.
    write_bytes(dir / "snapshot.json", initial);
    fs::remove(dir / "snapshot_before.json");  // none was kept before the start
    Scripted model;
    Session replayed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(replayed.store().digest(), digest);
    const TurnResult next =
        play(replayed, model, {call("c3", "action.cite", cite_args("ruling.whispers", "action.cite"))});
    CHECK_EQ(next.rejected_calls, 0);
    CHECK_EQ(display_of(replayed.store(), "ruling.whispers", "about"), "[action.search, character.wren, action.cite]");
}

// A reference that names no action and no entity, or a schema, in each kind of call.
void refused_in_a_call() {
    const Game game = load_game("rulings");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    const std::string digest = session.store().digest();
    const auto refuses = [&](const char* tool, const std::string& args, const std::string& reason) {
        const TurnResult turn = play(session, model, {call("c1", tool, args)});
        CHECK(turn.call_results == Lines{rejection(reason)});
        CHECK_EQ(turn.rejected_calls, 1);
        CHECK_EQ(session.store().digest(), digest);
    };
    for (const std::string id : {"action.nope", "schema.ruling", "character.nobody"}) {
        const std::string unknown = "unknown reference '" + id + "'";
        refuses("engine.create",
                create_args("ruling", "x", R"({"about":["action.search",")" + id + R"("],"words":"A ruling."})"),
                "ruling.x: about: element 2: " + unknown);
        refuses("action.cite", cite_args(kRoom, id), "parameter 'what': " + unknown);
        refuses("engine.set_value", set_args("chronicle.main", "scene", id), "chronicle.main.scene: " + unknown);
    }
    // An action holds no values, so none can be set on it, by the Storyteller or by a script.
    refuses("engine.set_value", set_args("action.search", "scene", kRoom),
            "parameter 'entity': unknown reference 'action.search'");
    const TurnResult turn = play(session, model, {call("c1", "action.cite", cite_args("action.search", kRoom))});
    CHECK_EQ(turn.rejected_calls, 1);
    CHECK(turn.call_results.size() == 1 &&
          contains(turn.call_results[0], "action.search.about: unknown entity 'action.search'"));
    CHECK_EQ(session.store().digest(), digest);
}

// A save edited to name an action the experience does not have, in its snapshot or its log.
void refused_in_a_save() {
    const Game game = load_game("rulings");
    TempDir tmp("action_references_refused");
    const fs::path dir = tmp / "save";
    std::string initial;
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        initial = read_bytes(dir / "snapshot.json");
        play(session, model, {call("c1", "engine.create", create_args("ruling", "whispers", kWhispers))});
    }
    // As it is written both in a snapshot and in a log line.
    const std::string good = R"([{"ref":"action.search"},{"ref":"character.wren"}])";
    const std::string bad = R"([{"ref":"action.nope"},{"ref":"character.wren"}])";
    Scripted model;

    const std::string snapshot = read_bytes(dir / "snapshot.json");
    write_bytes(dir / "snapshot.json", replaced(snapshot, good, bad));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save's snapshot cannot be used: entity 'ruling.whispers': about: element 1: unknown "
                         "reference 'action.nope'"));

    write_bytes(dir / "snapshot.json", initial);
    fs::remove(dir / "snapshot_before.json");
    const std::string log = read_bytes(dir / "log.jsonl");
    write_bytes(dir / "log.jsonl", replaced(log, good, bad));
    CHECK_EQ(ERROR_FROM(SaveError, Session::resume(game, model.roles(), dir)),
             std::string("the save does not replay: log line 3: ruling.whispers: about: element 1: unknown reference "
                         "'action.nope'"));

    // Put back as it was, it opens.
    write_bytes(dir / "log.jsonl", log);
    const Session opened = Session::resume(game, model.roles(), dir);
    CHECK_EQ(display_of(opened.store(), "ruling.whispers", "about"), "[action.search, character.wren]");
}

// The card of an entity that names an action, and no card, look-up, or index line for the action.
void no_card_of_an_action() {
    const Game game = load_game("rulings");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    play(session, model, {call("c1", "engine.create", create_args("ruling", "whispers", kWhispers)),
                          call("c2", "action.cite", cite_args(kRoom, "action.search")),
                          call("c3", "action.cite", cite_args(kRoom, "ruling.whispers"))});

    const TurnResult looks = play(session, model, {call("c4", "engine.look", look_id("action.search")),
                                                   call("c5", "engine.look", look_words({"action.search"})),
                                                   call("c6", "engine.look", look_id("ruling.whispers"))});
    CHECK_EQ(looks.call_results.size(), std::size_t{3});
    if (looks.call_results.size() == 3) {
        CHECK_EQ(look_result(looks.call_results[0]), "nothing found under: action.search");
        CHECK_EQ(look_result(looks.call_results[1]), "nothing found under: action.search");
        CHECK_TEXT(look_result(looks.call_results[2]), kWhispersCard + "Cited by: scene.reading_room\n\n");
    }

    // The scene names the action and the ruling: the ruling's card is there, and nothing of the action.
    const std::string fresh = fresh_of(model.requests().back());
    const std::string present = present_of(fresh);
    CHECK_LINES(headings(present), (Lines{kRoom, "ruling.whispers", kWren}));
    CHECK_TEXT(card_in(present, "ruling.whispers"), kWhispersCard + "Cited by: scene.reading_room\n");
    CHECK(contains(card_in(present, kRoom), "about = [action.search, ruling.whispers]\n"));
    CHECK(!contains(model.requests().back().system, "- action."));  // no line of the index
    CHECK(!contains(fresh, "- action."));
}

// An action named where the current scene is kept is not a scene, so play stays where it was.
void never_the_current_scene() {
    const Game game = load_game("rulings");
    TempDir tmp("action_references_scene");
    const fs::path dir = tmp / "save";
    {
        Scripted model;
        Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        const std::string args = set_args("chronicle.main", "scene", "action.search");
        const TurnResult set = play(session, model, {call("c1", "engine.set_value", args)});
        CHECK_EQ(set.rejected_calls, 0);
        CHECK_EQ(display_of(session.store(), "chronicle.main", "scene"), "action.search");
        CHECK_EQ(session.scene(), kRoom);
        play(session, model, {call("c2", "action.search", "{}")});
        CHECK(starts_with(fresh_of(model.requests().back()), "## Current scene: " + kRoom + "\n"));
    }
    Scripted model;
    const Session resumed = Session::resume(game, model.roles(), dir);
    CHECK_EQ(resumed.scene(), kRoom);
}

// A ruling's reason is shown to a player whose character's `about` names the ruling; an action
// there shows them nothing.
void shows_a_player_nothing() {
    const Game game = load_game("rulings");
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed));
    CHECK(viewers(game, session, "ruling.lamps", "reason").empty());
    CHECK_EQ(play(session, model, {call("c1", "action.cite", cite_args(kWren, "action.search"))}).rejected_calls, 0);
    CHECK_EQ(display_of(session.store(), kWren, "about"), "[action.search]");
    CHECK(viewers(game, session, "ruling.lamps", "reason").empty());
    CHECK_EQ(play(session, model, {call("c2", "action.cite", cite_args(kWren, "ruling.lamps"))}).rejected_calls, 0);
    CHECK(viewers(game, session, "ruling.lamps", "reason") == std::vector<std::string>{kWren});
}

}  // namespace

int main() {
    run("made_saved_and_continued", made_saved_and_continued);
    run("refused_in_a_call", refused_in_a_call);
    run("refused_in_a_save", refused_in_a_save);
    run("no_card_of_an_action", no_card_of_an_action);
    run("never_the_current_scene", never_the_current_scene);
    run("shows_a_player_nothing", shows_a_player_nothing);
    return test_result();
}
