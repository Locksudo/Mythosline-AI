// The story goes on as it was (BRIEF-S7-11, test 3): a chronicle of two sessions with whispers, folds, a
// turn played again and a flag, left in three ways: with a turn that waits, cut off by a crash in the
// middle of a turn, and closed. Each is carried over to road_now, and then continued beside the old save
// with the old files: both show the same turns, summary, counts and waiting turn, and draw the same dice.
// (No save has both a waiting turn and a turn cut off: the first line of the later one lets the earlier go.)
#include <cstddef>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

#include "carried.hpp"
#include "put_back.hpp"

using namespace carry_test;
using put_back_test::Models;
using put_back_test::push_told;
using put_back_test::Shown;

namespace {

const std::string kFirstSummary = "Mira and Tam left the inn in the rain.";
const std::string kSecondSummary = "They woke at the mill, and the wheel would not move.";
const std::string kTamLine = "I look for the way out.";

// The last reply of a turn's thinker and its narration, reporting so much that the next turn folds.
void push_full(Models& m, const std::string& text) {
    push_told(m, text, 5000, 40);
}

// Turns 1 to 5, the first session: turn 3 fills the window, turn 4 folds, and turn 5 closes.
void play_first(Session& s, Models& m) {
    push_told(m, "Rain on the inn's roof.");
    check_played(s.open());
    m.thinker.push(ask({whisper(kTam, "The innkeeper lied."), roll(kMira, 12), count(kMira, "purse", 3)}));
    push_told(m, "You set out into the rain.");
    check_played(s.play_turn(kMira, "I pay and go."));
    m.thinker.push(ask({create("scene", "mill", R"({"title":"The old mill","present":["character.tam"]})"),
                        write("journey.main", "scene", "scene.mill")}));
    push_full(m, "You find a mill.");
    check_played(s.play_turn(kTam, "I look for somewhere dry."));
    m.thinker.push(put_back_test::counted(say(kFirstSummary), 300, 25));
    push_told(m, "The mill is dry enough.");
    CHECK(s.play_turn(kMira, "I bar the door.").folded_turns > 0);
    CHECK_EQ(s.summary(), kFirstSummary);
    m.thinker.push(ask({create("camp_log", "first", R"({"title":"To the mill"})")}));
    push_told(m, "You sleep.");
    check_played(s.close());
}

// Turns 6 to 9, of the second session: turn 7 is played, and again at Mira's word, turn 8 fills the
// window and makes a ruling, and turn 9 folds and leaves a flag.
void play_second(Session& s, Models& m) {
    push_told(m, "The wheel turns.");
    check_played(s.open());
    CHECK_EQ(s.summary(), std::string());
    m.thinker.push(ask({roll(kMira, 12), whisper(kMira, "The pin is loose.")}));
    push_told(m, "Mira lifts the wheel.");
    check_played(s.play_turn(kMira, "I lift the wheel."));
    m.thinker.push(ask({roll(kMira, 18), whisper(kTam, "She is weaker than she says.")}));
    push_told(m, "The wheel does not move.");
    CHECK(s.correct(kMira, 7, "It is stone: that should be harder.").finished);
    m.thinker.push(ask({create("ruling", "stone", R"({"words":"Stone is hard.","applies_to":["action.roll"]})"),
                        whisper(kTam, "There is another door.")}));
    push_full(m, "Tam looks at the stone.");
    check_played(s.play_turn(kTam, "I look at the stone."));
    m.thinker.push(put_back_test::counted(say(kSecondSummary), 300, 25));
    m.thinker.push(ask({count(kTam, "might", 1), whisper(kMira, "You know that voice.")}));
    m.thinker.push(narrate("Mira hears a voice."));
    m.narrator.push(say("Mira hears a voice call for old Cassius Rook."));
    const TurnResult flagged = s.play_turn(kMira, "I listen at the door.");
    check_played(flagged);
    CHECK_EQ(flagged.flags.size(), std::size_t{1});
    CHECK(flagged.folded_turns > 0);
    CHECK_EQ(s.summary(), kSecondSummary);
}

// The thinker's reply of the turn that comes last: it rolls, and changes a value.
Response last_reply() {
    return put_back_test::counted(ask({roll(kTam, 8), count(kTam, "luck", 2)}), 450, 30);
}

void push_last(Models& m) {
    m.thinker.push(last_reply());
    push_told(m, "Tam finds the way out.");
}

SessionOptions small_window() {
    SessionOptions opts;
    opts.context_tokens = 4000;
    return opts;
}

// Plays the chronicle in `dir`, and then `end`.
void play_in(const Game& then, const fs::path& dir, const std::function<void(Session&, Models&)>& end) {
    {
        Models m;
        Session s(then, m.roles(), Dice::seeded(kRoadSeed), small_window(), dir);
        play_first(s, m);
    }
    Models m;
    Session s = Session::resume(then, m.roles(), dir, small_window());
    play_second(s, m);
    end(s, m);
}

// What the thinker was sent in every call but what the files say: the turns, the line and what the turn's
// calls came to, what was made since the session began, the summary, the last session's record, the
// whispers of the window, and what it was told of the flags and corrections since.
std::string sent(const ScriptedBackend& model) {
    std::string out;
    for (const Request& r : model.requests()) {
        out += render_turns(r);
        const std::string fresh = fresh_of(r);
        for (const char* const heading :
             {"## Made since the session began", "## The story so far", "## The last session's record",
              "## Whispers in the turns below", "## Told since the last turn"}) {
            out += sessions_test::section_of(fresh, heading);
        }
    }
    return out;
}

struct Table {
    const Game& game;
    fs::path dir;
    Models models{};
    std::optional<Session> session{};

    Session& open_it() {
        session.reset();
        session.emplace(Session::resume(game, models.roles(), dir));
        return *session;
    }
};

// Continues the old save with the old files and the new save with the new, and plays `next` on both.
void goes_on_the_same(Table& before, Table& after, TurnResult (*next)(Session&, Models&)) {
    Session& a = before.open_it();
    Session& b = after.open_it();
    const Shown was = put_back_test::shown(a);
    Shown is = put_back_test::shown(b);
    CHECK(is.digest != was.digest);  // the store holds what the new files say
    is.digest = was.digest;
    put_back_test::check_same(is, was);

    TurnResult x = next(a, before.models);
    const TurnResult y = next(b, after.models);
    check_played(x);
    CHECK(!x.call_results.empty());
    x.context_estimate = y.context_estimate;  // the new files' cards are not as long as the old ones'
    put_back_test::check_same_turn(y, x);
    const std::string told = sent(after.models.thinker);
    CHECK_EQ(told, sent(before.models.thinker));
    std::cout << "==== what the thinker was sent of the story ====\n" << told << "==== end ====\n";
    CHECK_EQ(b.tokens_total(), a.tokens_total());
    CHECK_EQ(b.latest_turn(), a.latest_turn());
}

TurnResult tams_turn(Session& s, Models& m) {
    push_last(m);
    return s.play_turn(kTam, kTamLine);
}
TurnResult the_same_again(Session& s, Models& m) {
    push_last(m);
    return s.retry();
}
TurnResult third_opening(Session& s, Models& m) {
    m.thinker.push(ask({roll(kTam, 8)}));
    push_told(m, "Evening.");
    return s.open();
}

const std::string kNote = "The door was barred: it should be harder.";

// The latest turn of a carried save, `player`'s own, is corrected and not played again; the first new
// turn can be, in the same run and in a later one.
void corrected(const Game& now, const fs::path& carried, const fs::path& tmp, const std::string& player) {
    for (const bool later : {false, true}) {
        const fs::path dir = tmp / (later ? "corrected_later" : "corrected");
        copy_save(carried, dir);
        Table table{now, dir};
        Session* s = &table.open_it();
        const int latest = s->latest_turn();
        const CorrectionResult recorded = s->correct(player, latest, kNote);
        CHECK(!recorded.rewrite);
        CHECK_EQ(table.models.thinker.requests().size(), std::size_t{0});

        CHECK_EQ(tams_turn(*s, table.models).turn, latest + 1);
        const std::string luck = display_of(s->store(), kTam, "luck");
        if (later) s = &table.open_it();
        push_last(table.models);
        const CorrectionResult again = s->correct(kTam, latest + 1, kNote);
        CHECK(again.rewrite && again.finished);
        CHECK_EQ(display_of(s->store(), kTam, "luck"), luck);  // undone, and done again
        CHECK_EQ(s->latest_turn(), latest + 1);
    }
}

// Carries `dir` over to road_now in `to`. No line of the old log is lost, one undone included.
void carry_to(const Game& now, const fs::path& dir, const fs::path& to) {
    write_carried(to, carry(now, load_save(dir)));
    const Lines lines = log_lines(to);
    CHECK_LINES(Lines(lines.begin(), lines.end() - 1), log_lines(dir));
    CHECK(starts_with(lines.back(), R"({"t":"carried",)"));
    CHECK(!fs::exists(to / "snapshot_before.json"));
}

void a_turn_that_waits(const Game& then, const Game& now) {
    TempDir tmp("waits");
    play_in(then, tmp / "old", [](Session& s, Models& m) {
        m.thinker.push(last_reply());
        m.fail();
        CHECK(s.play_turn(kTam, kTamLine).put_back);
    });
    carry_to(now, tmp / "old", tmp / "new");
    copy_save(tmp / "new", tmp / "carried");
    Table before{then, tmp / "old"};
    Table after{now, tmp / "new"};
    goes_on_the_same(before, after, the_same_again);
    // The turn that waits was undone, so the latest is Mira's before it.
    corrected(now, tmp / "carried", tmp.path(), kMira);
}

void a_crash_in_the_last_turn(const Game& then, const Game& now) {
    TempDir tmp("crash");
    std::string latest;
    std::string before_it;
    play_in(then, tmp / "whole", [&](Session& s, Models& m) {
        latest = read_bytes(tmp / "whole" / "snapshot.json");
        before_it = read_bytes(tmp / "whole" / "snapshot_before.json");
        tams_turn(s, m);
    });
    // As a crash after the turn's roll would have left the save: the log ends there, and the snapshots
    // are those of the turn before.
    copy_save(tmp / "whole", tmp / "old");
    Lines log = log_lines(tmp / "old");
    while (!starts_with(log.back(), R"({"t":"roll",)")) log.pop_back();
    write_bytes(tmp / "old" / "log.jsonl", joined_lines(log));
    write_bytes(tmp / "old" / "snapshot.json", latest);
    write_bytes(tmp / "old" / "snapshot_before.json", before_it);

    carry_to(now, tmp / "old", tmp / "new");
    copy_save(tmp / "new", tmp / "carried");
    Table before{then, tmp / "old"};
    Table after{now, tmp / "new"};
    goes_on_the_same(before, after, tams_turn);
    corrected(now, tmp / "carried", tmp.path(), kTam);
}

void a_closed_session(const Game& then, const Game& now) {
    TempDir tmp("closed");
    play_in(then, tmp / "old", [](Session& s, Models& m) {
        push_told(m, "Night.");
        check_played(s.close());
    });
    carry_to(now, tmp / "old", tmp / "new");
    Table before{then, tmp / "old"};
    Table after{now, tmp / "new"};
    goes_on_the_same(before, after, third_opening);
}

}  // namespace

int main() {
    run("story", [] {
        const Game then = game_in(road_dir("road_then"));
        const Game now = game_in(road_dir("road_now"));
        a_turn_that_waits(then, now);
        a_crash_in_the_last_turn(then, now);
        a_closed_session(then, now);
    });
    return test_result();
}
