// Which lines of a log still stand, and which snapshot goes with them (BRIEF-S7-09, choice 7, test 5).
// undone_lines marks every line from the `from` of a `replaced` or a `put_back` line up to that line, which
// itself stands: on a log with neither, with a rewrite, with a turn put back, with one put back inside the
// lines a rewrite replaced, and with two put back in a row. standing_snapshot gives the latest snapshot, or
// the one before it when the latest holds what undone lines did, or nullptr when both do. The answers are
// the same from a save read back from disk.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

// The numbers of the lines `log` has undone, from 0, as a log position counts them.
std::vector<std::size_t> undone_in(const std::vector<LogRecord>& log) {
    const std::vector<bool> undone = undone_lines(log);
    CHECK_EQ(undone.size(), log.size());
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < undone.size(); ++i) {
        if (undone[i]) out.push_back(i);
    }
    return out;
}

using Lines = std::vector<std::size_t>;

Snapshot at(std::size_t log_position) {
    return snapshot_of(log_position, {1, 3},
                       {entity("character.marcus", "character",
                               {{"attitude", integer(static_cast<std::int64_t>(log_position))}})});
}

// Which of a save's two snapshots is chosen.
enum class Chosen { Latest, Before, Neither };

// The snapshot chosen for `log` when the latest was taken at `latest` and the one before it at `before`.
Chosen chosen(const std::vector<LogRecord>& log, std::size_t latest, std::size_t before) {
    LoadedSave save;
    save.header = sample_header();
    save.snapshot = at(latest);
    save.records = log;
    save.before = at(before);
    const Snapshot* s = standing_snapshot(save, undone_lines(log));
    if (s == nullptr) return Chosen::Neither;
    CHECK(s == &save.snapshot || s == &*save.before);  // one of the save's own, not a copy
    return s == &save.snapshot ? Chosen::Latest : Chosen::Before;
}

LogRecord hunger(std::int64_t to) {
    return op(OpType::Set, "character.wren", "hunger", integer(to));
}

// One turn that was played to its end.
std::vector<LogRecord> first_turn() {
    return {player("I knock.", "character.wren", 1), hunger(1), narration("Marcus opens the door.")};  // 0, 1, 2
}

void add(std::vector<LogRecord>& log, std::vector<LogRecord> more) {
    for (LogRecord& r : more) log.push_back(std::move(r));
}

// Nothing undone: every line stands, and the latest snapshot is chosen wherever it was taken.
void nothing_undone() {
    CHECK(undone_lines({}).empty());
    const std::vector<LogRecord> log = first_turn();
    CHECK(undone_in(log).empty());
    CHECK(chosen(log, 0, 0) == Chosen::Latest);
    CHECK(chosen(log, 2, 0) == Chosen::Latest);
    CHECK(chosen(log, 3, 0) == Chosen::Latest);
}

// A rewrite: turn 2's lines are replaced, and the replay after the `replaced` line stands.
void a_rewrite() {
    std::vector<LogRecord> log = first_turn();
    add(log, {player("I go in.", "character.wren", 2), hunger(2), narration("It is dark."),   // 3, 4, 5
              replaced(2, 3), correction(2, "character.wren", "The lamps are lit.", true),     // 6, 7
              hunger(3), narration("The lamps are lit.")});                                    // 8, 9
    CHECK(undone_in(log) == (Lines{3, 4, 5}));
    // Taken at the replay's end, as a rewrite that finished leaves it: the latest stands.
    CHECK(chosen(log, 10, 3) == Chosen::Latest);
    // Taken at the original's end, as a crash before the replay's own leaves it: the one before it.
    CHECK(chosen(log, 6, 3) == Chosen::Before);
    CHECK(chosen(log, 4, 3) == Chosen::Before);
    // Both taken among the replaced lines.
    CHECK(chosen(log, 6, 5) == Chosen::Neither);
}

// A turn put back: its lines are undone, the one that says so is not, and what follows stands.
void a_turn_put_back() {
    std::vector<LogRecord> log = first_turn();
    add(log, {player("I go in.", "character.wren", 2), usage(false, 900, 40), hunger(2),  // 3, 4, 5
              put_back(2, 3, "timed out")});                                               // 6
    CHECK(undone_in(log) == (Lines{3, 4, 5}));  // the usage line too: a reader counts it all the same
    // The usual case: no snapshot was taken in the turn, and the latest is at the end of turn 1.
    CHECK(chosen(log, 3, 0) == Chosen::Latest);
    // A snapshot at the turn's first line holds nothing of it; one line on, it does.
    CHECK(chosen(log, 4, 3) == Chosen::Before);
    CHECK(chosen(log, 6, 3) == Chosen::Before);
    CHECK(chosen(log, 6, 4) == Chosen::Neither);
    // One taken after the put_back line holds the state as the turn found it.
    CHECK(chosen(log, 7, 4) == Chosen::Latest);

    // The turn played again, from the next line, under the same number.
    add(log, {player("I go in.", "character.wren", 2), hunger(3), narration("It is dark.")});  // 7, 8, 9
    CHECK(undone_in(log) == (Lines{3, 4, 5}));
    CHECK(chosen(log, 10, 3) == Chosen::Latest);

    // Put back at its first line, before anything else was written; and the very first line of a save.
    CHECK(undone_in({player("I knock."), put_back(1, 0, "timed out")}) == (Lines{0}));
    CHECK(undone_in({opening(1), hunger(1), put_back(1, 0, "timed out")}) == (Lines{0, 1}));
    CHECK(chosen({opening(1), hunger(1), put_back(1, 0, "timed out")}, 0, 0) == Chosen::Latest);
}

// A turn put back inside the lines of a rewrite: turn 2 was put back once and then played, and it was
// the played one that was rewritten. The rewrite's lines begin after the put_back line; a log whose
// `replaced` line reaches back over a put_back line undoes that line with the rest.
void put_back_inside_a_rewrite() {
    std::vector<LogRecord> log = first_turn();
    add(log, {player("I go in.", "character.wren", 2), hunger(2), put_back(2, 3, "timed out"),  // 3, 4, 5
              player("I go in.", "character.wren", 2), hunger(3), narration("It is dark.")});   // 6, 7, 8
    std::vector<LogRecord> after = log;
    add(after, {replaced(2, 6), correction(2, "character.wren", "The lamps are lit.", true),   // 9, 10
                hunger(4), narration("The lamps are lit.")});                                   // 11, 12
    CHECK(undone_in(after) == (Lines{3, 4, 6, 7, 8}));
    CHECK(chosen(after, 13, 3) == Chosen::Latest);
    CHECK(chosen(after, 9, 3) == Chosen::Before);
    CHECK(chosen(after, 9, 6) == Chosen::Before);  // taken after the put_back line, which stands
    CHECK(chosen(after, 9, 5) == Chosen::Neither);  // taken inside the turn that was put back

    std::vector<LogRecord> over = log;
    add(over, {replaced(2, 3), correction(2, "character.wren", "The lamps are lit.", true),  // 9, 10
               narration("The lamps are lit.")});                                             // 11
    CHECK(undone_in(over) == (Lines{3, 4, 5, 6, 7, 8}));
    CHECK(chosen(over, 9, 3) == Chosen::Before);
    CHECK(chosen(over, 9, 6) == Chosen::Neither);  // now the put_back line is undone as well
}

// Two put back in a row: both turns' lines are undone, and the two lines that say so stand.
void two_in_a_row() {
    std::vector<LogRecord> log = first_turn();
    add(log, {player("I go in.", "character.wren", 2), hunger(2), put_back(2, 3, "timed out"),    // 3, 4, 5
              player("I go in.", "character.wren", 2), hunger(3), put_back(2, 6, "overloaded")});  // 6, 7, 8
    CHECK(undone_in(log) == (Lines{3, 4, 6, 7}));
    CHECK(chosen(log, 3, 0) == Chosen::Latest);
    CHECK(chosen(log, 6, 3) == Chosen::Latest);   // taken between the two
    CHECK(chosen(log, 8, 6) == Chosen::Before);
    CHECK(chosen(log, 8, 3) == Chosen::Before);
    CHECK(chosen(log, 8, 5) == Chosen::Neither);  // one in each of the turns put back
    CHECK(chosen(log, 9, 5) == Chosen::Latest);
}

// taken_among, by itself: a snapshot at position 0 holds no line, and one at N holds the N lines before it.
void taken_among_undone_lines() {
    const std::vector<bool> undone{false, true, true, false};
    CHECK(!taken_among(at(0), undone));
    CHECK(!taken_among(at(1), undone));
    CHECK(taken_among(at(2), undone));
    CHECK(taken_among(at(3), undone));
    CHECK(!taken_among(at(4), undone));
    CHECK(!taken_among(at(0), {}));
}

// A save with only one snapshot, and the same answers from one written to disk and read back.
void from_a_save() {
    LoadedSave one;
    one.records = {player("I knock."), hunger(2), put_back(1, 0, "timed out")};
    one.snapshot = at(2);
    CHECK(standing_snapshot(one, undone_lines(one.records)) == nullptr);
    one.snapshot = at(0);
    CHECK(standing_snapshot(one, undone_lines(one.records)) == &one.snapshot);

    TempDir t("from_a_save");
    const fs::path dir = t / "save";
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), at(0));
        for (const LogRecord& r : first_turn()) w.append(r);
        w.write_snapshot(at(3));
        w.append(player("I go in.", "character.wren", 2));
        w.append(hunger(2));
        w.write_snapshot(at(5));
        w.append(put_back(2, 3, "timed out"));
    }
    const LoadedSave loaded = load_save(dir);
    CHECK(undone_in(loaded.records) == (Lines{3, 4}));
    const Snapshot* s = standing_snapshot(loaded, undone_lines(loaded.records));
    CHECK(s != nullptr && *s == at(3));
}

}  // namespace

int main() {
    run("nothing_undone", nothing_undone);
    run("a_rewrite", a_rewrite);
    run("a_turn_put_back", a_turn_put_back);
    run("put_back_inside_a_rewrite", put_back_inside_a_rewrite);
    run("two_in_a_row", two_in_a_row);
    run("taken_among_undone_lines", taken_among_undone_lines);
    run("from_a_save", from_a_save);
    return test_result();
}
