// Why a save was not continued, and what trying left behind (BRIEF-S7-08, test 4; design section 9,
// D-123), over tests/session/fixtures/gate. Every refusal of Session::resume says in SaveError::why what
// kind of reason it is, for a program to act on. The save's lock is taken before anything is read and
// held while the session lives, so a save that this program has open already is refused as Open, whatever
// else is wrong with it, until the first session ends. A directory that is refused has no file it had not
// before, a lock file least of all; and a refusal keeps no lock.
#include <algorithm>
#include <cstddef>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "made.hpp"

namespace {

using namespace made_test;

const std::string kGuard = "character.guard";

const char* problem_name(SaveProblem why) {
    switch (why) {
        case SaveProblem::Other: return "Other";
        case SaveProblem::Older: return "Older";
        case SaveProblem::Newer: return "Newer";
        case SaveProblem::Open: return "Open";
        case SaveProblem::Unreadable: return "Unreadable";
        case SaveProblem::Changed: return "Changed";
    }
    return "?";
}

// What is in `dir`: each file's name and bytes, by name; nothing if there is no such directory.
Lines files_in(const fs::path& dir) {
    Lines out;
    if (!fs::exists(dir)) return out;
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        out.push_back(e.path().filename().generic_string() + ": " + read_bytes(e.path()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Resumes `dir`, which must be refused for `why`, in `words` unless they are empty, and left as it was.
void check_refused(const Game& game, const fs::path& dir, SaveProblem why, const std::string& words,
                   const std::string& what) {
    const bool there = fs::exists(dir);
    const Lines before = files_in(dir);
    Scripted model;
    std::optional<SaveProblem> got;
    std::string said;
    try {
        const Session session = Session::resume(game, model.roles(), dir);
    } catch (const SaveError& e) {
        got = e.why;
        said = e.what();
    }
    if (got != why || (!words.empty() && said != words)) {
        CHECK(!"refused for this reason, in these words");
        std::cerr << "    " << what << ": " << (got ? problem_name(*got) : "not refused") << ", expected "
                  << problem_name(why) << "\n    said:     " << said << "\n    expected: " << words << '\n';
    }
    CHECK_EQ(fs::exists(dir), there);
    CHECK_LINES(files_in(dir), before);
}

// A save of one turn whose Rouse check rolls a die. Returns the snapshot it began with.
std::string save_one_turn(const Game& game, const fs::path& dir) {
    Scripted model;
    Session session(game, model.roles(), Dice::seeded(kSeed), {}, dir);
    const std::string start = read_bytes(dir / "snapshot.json");
    model.push(ask({call("c1", "action.rouse", R"({"character":"character.marcus"})")}));
    push_narration(model, "The blood answers.");
    session.play_turn(kGuard, "I approach the gate.");
    return start;
}

// Each thing that can be wrong with a save: once with its lock file, and once without one, as a copy made
// by hand may be. Neither is given a file it had not.
void every_refusal() {
    const Game game = load_game("gate");
    TempDir tmp("resume_reasons");
    const fs::path good = tmp / "good";
    const std::string start = save_one_turn(game, good);
    Game changed = game;
    changed.content_hash = "ffffffffffffffff";

    const auto edit = [](const std::string& file, const std::string& from, const std::string& to) {
        return [=](const fs::path& dir) { write_bytes(dir / file, replaced(read_bytes(dir / file), from, to)); };
    };
    // The log replayed from its start, its one roll changed.
    const auto another_die = [&](const fs::path& dir) {
        write_bytes(dir / "snapshot.json", start);
        fs::remove(dir / "snapshot_before.json");
        const std::string log = read_bytes(dir / "log.jsonl");
        const std::string key = R"("tag":"rouse","dice":[)";
        const std::size_t at = log.find(key);
        CHECK(at != std::string::npos);
        if (at == std::string::npos) return;
        const std::size_t end = log.find(']', at);
        const std::string die = log.substr(at + key.size(), end - at - key.size());
        write_bytes(dir / "log.jsonl", replaced(log, key + die, key + (die == "1" ? "2" : "1")));
    };
    const auto even_inc = [](const fs::path& dir) {
        const std::string snapshot = read_bytes(dir / "snapshot.json");
        const std::string key = "\"inc\":\"";
        const std::size_t at = snapshot.find(key);
        CHECK(at != std::string::npos);
        if (at == std::string::npos) return;
        write_bytes(dir / "snapshot.json",
                    replaced(snapshot, snapshot.substr(at, key.size() + 16), key + "0000000000000002"));
    };

    struct Case {
        std::string name;
        std::function<void(const fs::path&)> spoil;
        const Game* game;
        SaveProblem why;
        std::string words;
    };
    const std::vector<Case> cases = {
        {"another experience", [](const fs::path&) {}, &changed, SaveProblem::Changed,
         "the experience has changed since this save was made (save " + game.content_hash +
             ", experience ffffffffffffffff); 'mythosline carry' makes a new save from it"},
        {"format 1", edit("header.json", "\"format\":4", "\"format\":1"), &game, SaveProblem::Older,
         "header.json: save format 1 was made before stage four; this engine reads only format 4"},
        {"format 2", edit("header.json", "\"format\":4", "\"format\":2"), &game, SaveProblem::Older,
         "header.json: save format 2 was made before stage six; this engine reads only format 4"},
        {"format 5", edit("header.json", "\"format\":4", "\"format\":5"), &game, SaveProblem::Newer,
         "header.json: save format 5 was made by a newer version; this one reads format 4"},
        {"a header cut short", [](const fs::path& dir) { write_bytes(dir / "header.json", "{\"format\":"); }, &game,
         SaveProblem::Unreadable, ""},
        {"no log", [](const fs::path& dir) { fs::remove(dir / "log.jsonl"); }, &game, SaveProblem::Unreadable, ""},
        {"a log line that is no record", edit("log.jsonl", R"({"t":"roll")", R"({"t":"rolls")"), &game,
         SaveProblem::Unreadable, ""},
        {"a log that does not replay", another_die, &game, SaveProblem::Unreadable, ""},
        {"a line with no turn",
         [](const fs::path& dir) {
             write_bytes(dir / "log.jsonl", read_bytes(dir / "log.jsonl") + narration_line("Again.") + "\n");
         },
         &game, SaveProblem::Unreadable,
         "the save does not replay: log line 10: a narration with no player input before it"},
        {"a snapshot the schema refuses",
         edit("snapshot.json", "\"attribute.charisma\": 3", "\"attribute.charisma\": 9"), &game,
         SaveProblem::Unreadable, ""},
        {"a dice state that is none", even_inc, &game, SaveProblem::Unreadable, ""},
        {"a start scene there is none of", edit("header.json", "\"scene.gate\"", "\"scene.nowhere\""), &game,
         SaveProblem::Unreadable, "the save's start scene 'scene.nowhere' is not a scene in this experience"},
    };
    int n = 0;
    for (const Case& c : cases) {
        for (const bool with_lock : {true, false}) {
            const fs::path dir = tmp / ("case_" + std::to_string(n++));
            fs::copy(good, dir);
            c.spoil(dir);
            if (!with_lock) fs::remove(dir / "lock");
            check_refused(*c.game, dir, c.why, c.words, c.name);
            // No lock is left held by the refusal, so another program could still have the save.
            if (with_lock) CHECK(SaveLock::take(dir).held());
        }
    }
}

// Directories that hold no format-4 save, which are never given a lock file.
void not_a_save() {
    const Game game = load_game("gate");
    TempDir tmp("resume_not_a_save");
    check_refused(game, tmp / "missing", SaveProblem::Unreadable, "", "no directory");
    fs::create_directories(tmp / "empty");
    check_refused(game, tmp / "empty", SaveProblem::Unreadable, "", "an empty directory");
    fs::create_directories(tmp / "photographs");
    write_bytes(tmp / "photographs" / "gate.jpg", "not really");
    check_refused(game, tmp / "photographs", SaveProblem::Unreadable, "", "some other directory");

    // A save of format 3, as stage six left one: no lock file, and no starting values.
    const fs::path three = tmp / "format_three";
    save_one_turn(game, three);
    fs::remove(three / "lock");
    fs::remove(three / "snapshot_start.json");
    write_bytes(three / "header.json", replaced(read_bytes(three / "header.json"), "\"format\":4", "\"format\":3"));
    check_refused(game, three, SaveProblem::Older,
                  "header.json: save format 3 was made before stage seven; 'mythosline carry' makes a new save from it",
                  "format 3");
}

// One session at a time: the one that made the save, then one that continued it.
void already_open() {
    const Game game = load_game("gate");
    Game changed = game;
    changed.content_hash = "ffffffffffffffff";
    TempDir tmp("resume_open");
    const fs::path dir = tmp / "save";
    const std::string open_already = "the save in " + dir.generic_string() + " is open in another program";
    std::string digest;
    {
        Scripted model;
        Session first(game, model.roles(), Dice::seeded(kSeed), {}, dir);
        check_refused(game, dir, SaveProblem::Open, open_already, "open in the session that made it");
        // It is refused before it is read: what else is wrong with it does not come up.
        check_refused(changed, dir, SaveProblem::Open, open_already, "open, and of another experience");
        push_narration(model, "The guard nods.");
        first.play_turn(kGuard, "I nod.");
        digest = first.store().digest();
    }
    {
        Scripted model;
        Session second = Session::resume(game, model.roles(), dir);
        CHECK_EQ(second.store().digest(), digest);
        check_refused(game, dir, SaveProblem::Open, open_already, "open in a session that continued it");
        push_narration(model, "The guard nods again.");
        CHECK_EQ(second.play_turn(kGuard, "I nod again.").turn, 2);
        // The lock goes with the session, wherever it is moved to.
        const Session moved = std::move(second);
        check_refused(game, dir, SaveProblem::Open, open_already, "open in a session that was moved");
    }
    // A save with no lock file, copied by hand, is given one as it is opened, and is held as any other.
    fs::remove(dir / "lock");
    Scripted model;
    std::optional<Session> third;
    third.emplace(Session::resume(game, model.roles(), dir));
    CHECK_EQ(third->latest_turn(), 2);
    CHECK(fs::exists(dir / "lock"));
    check_refused(game, dir, SaveProblem::Open, open_already, "open in a session that made its lock file");
    third.reset();
    CHECK_EQ(Session::resume(game, model.roles(), dir).latest_turn(), 2);
}

}  // namespace

int main() {
    run("every_refusal", every_refusal);
    run("not_a_save", not_a_save);
    run("already_open", already_open);
    return test_result();
}
