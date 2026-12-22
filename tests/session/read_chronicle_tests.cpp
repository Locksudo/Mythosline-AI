// A save read and not played (BRIEF-S7-12, test 1; design section 15, D-113). The story of chronicle.hpp
// holds two sessions, whispers, actions that some or all players see and that none does, one that failed, a
// rewrite, corrections that rewrote nothing, a turn cut off by a crash and one that was put back and waits.
// Read back, its turns are what a listener was told as they were played, and its store, scene, counts and
// waiting turn are those of a session continued from the save, before the last turn and after it. A save can
// be read while a session has it open, and reading changes nothing in it. The rolls of an action whose
// script failed are given to no other. And a save that a session refuses is refused in the same words.
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "chronicle.hpp"

namespace {

using namespace chronicle_test;

Lines usage_lines(const std::vector<RoleUsage>& usage) {
    Lines out;
    for (const RoleUsage& u : usage) {
        out.push_back(u.role + " " + u.model + ": " + std::to_string(u.calls) + " calls, " + std::to_string(u.fresh) +
                      " fresh, " + std::to_string(u.cached) + " cached, " + std::to_string(u.written) + " written, " +
                      std::to_string(u.output) + " out");
    }
    return out;
}

// The file names of a save and what is in each, but for the lock, which Windows lets no one else read
// while it is held.
std::map<std::string, std::string> files_of(const fs::path& dir) {
    std::map<std::string, std::string> out;
    for (const fs::directory_entry& e : fs::directory_iterator(dir)) {
        const std::string name = e.path().filename().string();
        out[name] = name == "lock" ? std::string() : read_bytes(e.path());
    }
    return out;
}

void copy_save(const fs::path& from, const fs::path& to) {
    fs::create_directories(to);
    for (const fs::directory_entry& e : fs::directory_iterator(from)) {
        if (e.path().filename() != "lock") fs::copy_file(e.path(), to / e.path().filename());
    }
}

// The turns of a request's window: each one's line, as sent, and its narration.
Lines window_of(const Request& r) {
    Lines out;
    for (std::size_t i = 0; i < fresh_at(r); ++i) out.push_back(only_text(r.messages[i]));
    return out;
}

// What `turn` is sent as in the window.
Lines sent_as(const ChronicleTurn& turn) {
    const std::string narration = turn.narration.empty() ? "(no narration)" : turn.narration;
    switch (turn.kind) {
        case WaitingTurn::Kind::Opening:
            return {kOpeningLine, narration};
        case WaitingTurn::Kind::Closing:
            return {kClosingLine, narration};
        case WaitingTurn::Kind::Player:
            break;
    }
    return {turn.player + ": " + turn.line, narration};
}

// `read` and a session continued from a copy of the save in `dir` say the same, and so do its turns and
// those the continued session sends the model when it plays another.
void check_same_as_resumed(const Game& game, const Chronicle& read, const fs::path& dir, const fs::path& copy) {
    copy_save(dir, copy);
    Models m;
    Session s = Session::resume(game, m.roles(), copy, case_options());
    CHECK_EQ(read.store.digest(), s.store().digest());
    CHECK_EQ(read.scene, s.scene());
    CHECK_EQ(read.latest_turn, s.latest_turn());
    CHECK_EQ(read.session_open, !s.needs_opening());
    CHECK_EQ(waiting_text(read.waiting), waiting_text(s.waiting()));
    CHECK_EQ(read.tokens_used, s.tokens_used());
    CHECK_EQ(read.tokens_total, s.tokens_total());

    push_told(m, "Nothing stirs.");
    CHECK(!s.play_turn(kWren, "I wait.").put_back);
    const Lines window = window_of(m.thinker.requests().front());
    const std::size_t in_window = window.size() / 2;
    CHECK(in_window >= 2 && in_window <= read.turns.size());
    if (in_window > read.turns.size()) return;
    Lines last;
    for (std::size_t i = read.turns.size() - in_window; i < read.turns.size(); ++i) {
        for (std::string& line : sent_as(read.turns[i])) last.push_back(std::move(line));
    }
    CHECK_LINES(window, last);
}

void a_story_read_back() {
    const TempDir tmp("story");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    Live live;
    play_first_night(game, dir, live);
    play_until_cut_off(game, dir, live);

    const Chronicle cut_off = read_chronicle(game, dir);
    CHECK_LINES(story_lines(cut_off.turns), story_lines(live.turns));
    CHECK_EQ(cut_off.turns.size(), std::size_t{6});
    CHECK_EQ(cut_off.latest_turn, 6);
    CHECK(cut_off.session_open);
    CHECK_EQ(waiting_text(cut_off.waiting), "nothing waits");
    check_same_as_resumed(game, cut_off, dir, tmp.path() / "cut_off");

    play_until_waiting(game, dir, live);
    const Chronicle read = read_chronicle(game, dir);
    CHECK_LINES(story_lines(read.turns), story_lines(live.turns));
    CHECK_LINES(story_lines(read.turns), story_lines(cut_off.turns));
    CHECK_EQ(read.latest_turn, 6);
    CHECK_EQ(waiting_text(read.waiting), "player [character.ash] [I call out to Wren.] timed out");
    check_same_as_resumed(game, read, dir, tmp.path() / "waiting");

    // Every call of the save, those of a turn that was put back or played again included, in the order of
    // each role and model's first; and together they are the whole save's tokens.
    CHECK_LINES(usage_lines(read.usage),
                (Lines{"thinker thinker-one: 10 calls, 3960 fresh, 1800 cached, 200 written, 435 out",
                       "narrator narrator-one: 6 calls, 300 fresh, 0 cached, 60 written, 120 out",
                       "summary summary-one: 1 calls, 300 fresh, 0 cached, 0 written, 25 out",
                       "thinker thinker-two: 3 calls, 890 fresh, 600 cached, 0 written, 100 out"}));
    CHECK_LINES(usage_lines(read.older), Lines{});
    std::int64_t total = 0;
    for (const RoleUsage& u : read.usage) total += u.fresh + u.cached + u.written + u.output;
    CHECK_EQ(total, read.tokens_total);
    CHECK(read.tokens_used > 0 && read.tokens_used < read.tokens_total);
}

// The turns as they stand, one by one: what a listener was told is a check on the reader only as far as the
// story holds what it says it does.
void what_the_turns_hold() {
    const TempDir tmp("turns");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    play_story(game, dir);
    const std::vector<ChronicleTurn> turns = read_chronicle(game, dir).turns;
    CHECK_EQ(turns.size(), std::size_t{6});
    if (turns.size() != 6) return;

    Lines names;
    for (const ChronicleTurn& turn : turns) {
        std::string line = std::to_string(turn.turn) + ":";
        for (const ChronicleEvent& e : turn.events) {
            line += e.whisper ? " whisper" : " " + e.action->name + (e.action->owner.empty() ? "" : "*") + "/" +
                                                 std::to_string(e.action->rolls.size());
        }
        line += " flags " + std::to_string(turn.flags.size()) + " corrections";
        for (const ChronicleCorrection& c : turn.corrections) {
            line += " " + std::to_string(c.turn) + (c.rewrote ? "r" : "");
        }
        names.push_back(line);
    }
    CHECK_LINES(names,
                (Lines{"1: action.wake/2 flags 0 corrections",
                       "2: action.check/2 action.sense*/2 action.spot/2 whisper action.learn/0 flags 1 corrections",
                       "3: action.rouse/1 whisper action.swear/0 flags 0 corrections 2 3r 3",
                       "4: action.dawn/0 flags 0 corrections", "5: action.wake/2 flags 0 corrections",
                       "6: action.rouse/1 whisper flags 0 corrections"}));
    CHECK_EQ(turns[1].events[1].action->owner, kAsh);
    CHECK_EQ(turns[2].narration, "Rain falls on the roof where Ash waits.");
    CHECK_EQ(turns[3].line, "");
    CHECK_EQ(turns[5].narration, "");
    const std::string all = joined_lines(story_lines(turns));
    for (const std::string& text : undone()) CHECK(!contains(all, text));
}

void read_while_it_is_open() {
    const TempDir tmp("open");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    const Live live = play_story(game, dir);
    {
        Models m;
        const Session open = Session::resume(game, m.roles(), dir, case_options());
        const auto before = files_of(dir);
        const Chronicle read = read_chronicle(game, dir);
        CHECK_LINES(story_lines(read.turns), story_lines(live.turns));
        CHECK_EQ(read.store.digest(), open.store().digest());
        CHECK(files_of(dir) == before);
    }
    // A save that has no lock file, since nobody opened this copy of it, has none after it is read.
    const fs::path copy = tmp.path() / "copy";
    copy_save(dir, copy);
    const auto before = files_of(copy);
    CHECK_EQ(before.count("lock"), std::size_t{0});
    read_chronicle(game, copy);
    CHECK(files_of(copy) == before);
}

// action.ritual rolls two dice and then fails. Neither it nor its dice are in the turn, and least of all in
// the action before it.
void rolls_of_a_failed_action() {
    const TempDir tmp("failed");
    const Game game = load_game("gate");
    const fs::path dir = tmp.path() / "save";
    Models m;
    Session s(game, m.roles(), Dice::seeded(kSessionSeed), {}, dir);
    m.thinker.push(ask({call("r1", "action.rouse", R"({"character":"character.marcus"})"),
                        call("r2", "action.ritual", R"({"character":"character.marcus"})"),
                        call("r3", "action.rouse", R"({"character":"character.marcus"})")}));
    push_told(m, "The guard blinks.");
    const TurnResult turn = s.play_turn("character.guard", "I watch him.");
    CHECK_EQ(turn.rejected_calls, 1);
    const Chronicle read = read_chronicle(game, dir);
    CHECK_EQ(read.turns.size(), std::size_t{1});
    CHECK_EQ(read.turns[0].events.size(), std::size_t{2});
    for (const ChronicleEvent& e : read.turns[0].events) {
        CHECK_EQ(e.action->name, "action.rouse");
        CHECK_EQ(e.action->rolls.size(), std::size_t{1});
    }
    // Seed 7 draws 4, then the ritual's 9 and 4, then 1.
    CHECK(read.turns[0].events[0].action->rolls[0].dice == std::vector<int>{4});
    CHECK(read.turns[0].events[1].action->rolls[0].dice == std::vector<int>{1});
}

// What `f` throws, or "no refusal".
template <typename F>
std::string refusal(F f) {
    try {
        f();
    } catch (const SaveError& e) {
        return std::to_string(static_cast<int>(e.why)) + " " + e.what();
    }
    return "no refusal";
}

void refused_in_the_same_words() {
    const TempDir tmp("refused");
    const Game game = sessions_game();
    const fs::path dir = tmp.path() / "save";
    play_story(game, dir);

    const auto damaged = [&](const std::string& name, const std::string& file, const std::string& from,
                             const std::string& to) {
        const fs::path copy = tmp.path() / name;
        copy_save(dir, copy);
        std::string text = read_bytes(copy / file);
        const std::size_t at = text.find(from);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) text.replace(at, from.size(), to);
        write_bytes(copy / file, text);
        return copy;
    };
    const std::vector<std::pair<SaveProblem, fs::path>> cases = {
        {SaveProblem::Unreadable, tmp.path() / "nowhere"},
        {SaveProblem::Older, damaged("older", "header.json", "\"format\":4", "\"format\":3")},
        {SaveProblem::Newer, damaged("newer", "header.json", "\"format\":4", "\"format\":5")},
        {SaveProblem::Changed, damaged("changed", "header.json", game.content_hash, std::string(16, '0'))},
        {SaveProblem::Unreadable, damaged("no_player", "log.jsonl", "\"player\":\"character.ash\"",
                                          "\"player\":\"character.marcus\"")},
        {SaveProblem::Unreadable, damaged("no_line", "log.jsonl", "{\"t\":\"player\",\"turn\":2",
                                          "{\"t\":\"player\",\"turn\":4")},
        {SaveProblem::Unreadable, damaged("not_json", "log.jsonl", "{\"t\":\"opening\"", "{\"t\":\"opening")},
    };
    for (const auto& [why, save] : cases) {
        const std::string read = refusal([&] { read_chronicle(game, save); });
        Models m;
        const std::string resumed = refusal([&] { Session::resume(game, m.roles(), save, case_options()); });
        CHECK_EQ(read, resumed);
        CHECK_EQ(read.substr(0, 1), std::to_string(static_cast<int>(why)));
    }
}

}  // namespace

int main() {
    run("a_story_read_back", a_story_read_back);
    run("what_the_turns_hold", what_the_turns_hold);
    run("read_while_it_is_open", read_while_it_is_open);
    run("rolls_of_a_failed_action", rolls_of_a_failed_action);
    run("refused_in_the_same_words", refused_in_the_same_words);
    return test_result();
}
