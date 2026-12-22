// A turn put back, and played again by a later run (BRIEF-S7-09, test 3): from the save of each case of
// session_retry (put_back.hpp), a continued session shows what the one that never stopped shows, its
// turn that waits and its tokens included, and plays the next turn the same way: the same request to the
// thinker, the same dice and the same end. A save that stopped between a rewrite's lines and its
// snapshot, with a turn put back among the lines the rewrite replaced, is continued from the snapshot
// before. The turn before one that was put back can still be rewritten in the later run. A log with a
// wrong put_back line is refused.
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

#include "put_back.hpp"

namespace {

using namespace put_back_test;

// The save in `from`, which a session may have open, as `to`, in place of any there: all but the lock
// file, which Windows does not let another open.
void copy_save(const fs::path& from, const fs::path& to) {
    fs::remove_all(to);
    fs::create_directories(to);
    for (const auto& entry : fs::directory_iterator(from)) {
        if (entry.path().filename() == "lock") continue;
        write_bytes(to / entry.path().filename(), read_bytes(entry.path()));
    }
}

void check_goes_on_the_same(Session& stopped, Models& later, Session& never_stopped, Models& m,
                            TurnResult (*next)(Session&, Models&)) {
    check_same(shown(stopped), shown(never_stopped));
    const TurnResult a = next(stopped, later);
    const TurnResult b = next(never_stopped, m);
    CHECK(!a.put_back);
    check_same_turn(a, b);
    check_same(shown(stopped), shown(never_stopped));
    CHECK(!later.thinker.requests().empty());
    if (later.thinker.requests().empty()) return;
    CHECK_EQ(render(later.thinker.requests().back()), render(m.thinker.requests().back()));
}

void each_case_continued() {
    const Game game = sessions_game();
    for (const Case& c : cases()) {
        const int failed = engine_test::failures();
        TempDir tmp(c.name);
        Models m;
        Session never_stopped = c.play(game, m, tmp / "save");
        copy_save(tmp / "save", tmp / "copy");
        Models later;
        Session stopped = Session::resume(game, later.roles(), tmp / "copy", case_options());
        check_goes_on_the_same(stopped, later, never_stopped, m, c.next);
        // Both saves hold the same lines and end with the same snapshot.
        CHECK_LINES(log_lines(tmp / "copy"), log_lines(tmp / "save"));
        CHECK_EQ(read_bytes(tmp / "copy" / "snapshot.json"), read_bytes(tmp / "save" / "snapshot.json"));
        if (engine_test::failures() > failed) std::cerr << "  in the case " << c.name << '\n';
    }
}

// The turn before the one put back is the latest again, with its replay point rebuilt from the save.
void the_turn_before_rewritten_later() {
    const Game game = sessions_game();
    TempDir tmp("rewritten_later");
    Models m;
    Session never_stopped = waits(game, m, tmp / "save");
    copy_save(tmp / "save", tmp / "copy");
    Models later;
    Session stopped = Session::resume(game, later.roles(), tmp / "copy", case_options());
    for (const auto& [s, models] : {std::pair{&stopped, &later}, std::pair{&never_stopped, &m}}) {
        models->thinker.push(counted(ask({call("w1", "action.check", check_args(kWren, 3))}), 470, 20));
        push_told(*models, "No one answers.", 480, 30);
        CHECK(s->correct(kWren, 2, "Nobody keeps that door.").finished);
    }
    CHECK_EQ(render(later.thinker.requests().back()), render(m.thinker.requests().back()));
    check_goes_on_the_same(stopped, later, never_stopped, m, next_retry);
}

// Stopped after the rewrite's lines and before its snapshot: snapshot.json is the one from before the
// rewrite, which was taken among lines undone since, so the one before it is read.
void stopped_before_the_rewrites_snapshot() {
    const Game game = sessions_game();
    TempDir tmp("no_snapshot");
    Models m;
    std::string snapshot;
    {
        Models n;
        Session s = waits(game, n, tmp / "first");
        snapshot = read_bytes(tmp / "first" / "snapshot.json");
    }
    Session never_stopped = turn_before_rewritten(game, m, tmp / "save");
    copy_save(tmp / "save", tmp / "copy");
    CHECK(read_bytes(tmp / "copy" / "snapshot.json") != snapshot);
    write_bytes(tmp / "copy" / "snapshot.json", snapshot);
    Models later;
    Session stopped = Session::resume(game, later.roles(), tmp / "copy", case_options());
    check_goes_on_the_same(stopped, later, never_stopped, m, next_retry);
}

void a_wrong_line_refused() {
    const Game game = sessions_game();
    TempDir tmp("wrong");
    {
        Models m;
        const Session s = waits(game, m, tmp / "save");
    }
    const Lines log = log_lines(tmp / "save");
    const std::size_t at = log.size() - 1;  // the put_back line
    std::size_t first = 0;                  // the first line of the turn it puts back, turn 3
    while (first < at && log[first] != player_line(3, kWren, kWrenLine)) ++first;
    CHECK_EQ(log[at], put_back_line(3, first));

    // `lines` as the log of the save `from`, with what a resume says of it.
    const auto resumed = [&](const Lines& lines, const std::string& from = "save") -> std::string {
        copy_save(tmp / from, tmp / "copy");
        write_bytes(tmp / "copy" / "log.jsonl", joined_lines(lines));
        Models m;
        try {
            Session::resume(game, m.roles(), tmp / "copy", case_options());
            return "continued";
        } catch (const SaveError& e) {
            CHECK(e.why == SaveProblem::Unreadable);
            return e.what();
        }
    };
    const auto with = [&](const std::string& line) {
        Lines lines = log;
        lines[at] = line;
        return lines;
    };
    const std::string refused = "the save does not replay: log line ";
    const std::string three = ": turn 3 is put back, but it is not the latest turn from its first line";
    CHECK_EQ(resumed(log), std::string("continued"));
    // Not the latest turn; not from its first line, after it and before it.
    CHECK_EQ(resumed(with(put_back_line(2, first))),
             refused + std::to_string(at + 1) + ": turn 2 is put back, but it is not the latest turn from its first line");
    CHECK_EQ(resumed(with(put_back_line(3, first + 1))), refused + std::to_string(at + 1) + three);
    CHECK_EQ(resumed(with(put_back_line(3, first - 1))), refused + std::to_string(at + 1) + three);
    // Twice over: once it is put back it is no turn of the save.
    Lines twice = log;
    twice.push_back(put_back_line(3, first));
    CHECK_EQ(resumed(twice), refused + std::to_string(at + 2) + three);
    // The first line of a turn that was put back is checked as any other: its player and its number.
    Lines nobody = log;
    nobody[first] = player_line(3, "character.marcus", kWrenLine);
    CHECK_EQ(resumed(nobody),
             refused + std::to_string(first + 1) + ": 'character.marcus' is not a player character");
    Lines misnumbered = log;
    misnumbered[first] = player_line(4, kWren, kWrenLine);
    misnumbered[at] = put_back_line(4, first);
    CHECK_EQ(resumed(misnumbered), refused + std::to_string(first + 1) + ": turn 4 follows turn 2");
    // With no turn before it.
    {
        Models m;
        const Session s = case_session(game, m, tmp / "new");
    }
    CHECK_EQ(resumed(Lines{R"({"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1})",
                           put_back_line(1, 0)},
                     "new"),
             refused + "2: turn 1 is put back, but it is not the latest turn from its first line");
}

}  // namespace

int main() {
    run("each_case_continued", each_case_continued);
    run("the_turn_before_rewritten_later", the_turn_before_rewritten_later);
    run("stopped_before_the_rewrites_snapshot", stopped_before_the_rewrites_snapshot);
    run("a_wrong_line_refused", a_wrong_line_refused);
    return test_result();
}
