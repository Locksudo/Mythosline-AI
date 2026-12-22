// Held lines (BRIEF-S6-09): from SaveWriter::hold() until release() or drop(), append() checks and
// encodes each record as before but keeps its line in memory, so that a rewrite of the latest turn
// that cannot finish leaves no trace in the log (design section 16). log_lines() counts written lines
// only; a snapshot is refused while lines are held; a writer destroyed while holding drops them.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kSnapshotFile = "snapshot.json";
const fs::path kLogFile = "log.jsonl";

const std::string kKnockLine = R"({"t":"player","turn":1,"player":"character.wren","text":"I knock."})" "\n";

// Three records a rewrite writes, and their lines.
const std::vector<LogRecord> kHeld = {
    replaced(1, 0),
    correction(1, "character.wren", "Marcus is wary.", true),
    narration("Marcus does not move."),
};
const std::string kHeldLines =
    R"({"t":"replaced","turn":1,"from":0})" "\n"
    R"({"t":"correction","turn":1,"by":"character.wren","note":"Marcus is wary.","rewrite":true})" "\n"
    R"({"t":"narration","text":"Marcus does not move."})" "\n";

// A save holding one player's line.
SaveWriter knocked(const fs::path& dir) {
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(player("I knock.", "character.wren", 1));
    return w;
}

Snapshot at(std::size_t log_position) {
    Snapshot s;
    s.log_position = log_position;
    return s;
}

// While holding, appended records leave log.jsonl and log_lines() as they were; release() writes them
// in order and counts them.
void held_then_released() {
    TempDir t("released");
    const fs::path dir = t / "save";
    SaveWriter w = knocked(dir);
    CHECK(!w.holding());

    w.hold();
    CHECK(w.holding());
    for (const LogRecord& r : kHeld) w.append(r);
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine);
    CHECK_EQ(w.log_lines(), std::size_t{1});
    CHECK_EQ(load_save(dir).records.size(), std::size_t{1});

    w.release();
    CHECK(!w.holding());
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + kHeldLines);
    CHECK_EQ(w.log_lines(), std::size_t{4});
    std::vector<LogRecord> all = {player("I knock.", "character.wren", 1)};
    all.insert(all.end(), kHeld.begin(), kHeld.end());
    CHECK(load_save(dir).records == all);

    // Lines are written straight away again, and a snapshot may reflect the released ones.
    w.append(narration("Rain."));
    CHECK_EQ(w.log_lines(), std::size_t{5});
    w.write_snapshot(at(5));
    CHECK_EQ(load_save(dir).snapshot.log_position, std::size_t{5});

    // A writer opened on the save, once the first has ended, counts the released lines.
    { SaveWriter ended = std::move(w); }
    SaveWriter again = SaveWriter::open(dir);
    CHECK_EQ(again.log_lines(), std::size_t{5});
}

// hold() then drop() writes nothing; the writer goes on.
void held_then_dropped() {
    TempDir t("dropped");
    const fs::path dir = t / "save";
    SaveWriter w = knocked(dir);
    w.hold();
    for (const LogRecord& r : kHeld) w.append(r);
    w.drop();
    CHECK(!w.holding());
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine);
    CHECK_EQ(w.log_lines(), std::size_t{1});

    // Nothing dropped comes back with a later release.
    w.hold();
    w.append(narration("Rain."));
    w.release();
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + R"({"t":"narration","text":"Rain."})" "\n");
    CHECK_EQ(w.log_lines(), std::size_t{2});

    // Holding nothing, release() and drop() write nothing and leave the writer as it was.
    w.release();
    w.drop();
    w.hold();
    w.release();
    CHECK(!w.holding());
    CHECK_EQ(w.log_lines(), std::size_t{2});
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + R"({"t":"narration","text":"Rain."})" "\n");
}

// A record the writer refuses is refused at append() while holding too, and is not held.
void refused_while_holding() {
    TempDir t("refused");
    const fs::path dir = t / "save";
    SaveWriter w = knocked(dir);
    w.hold();
    w.append(kHeld.at(0));
    CHECK_EQ(SAVE_ERROR(w.append(flag(1, "possible_leak", {}))),
             std::string("log.jsonl: cannot write: 'words' must hold at least one word"));
    CHECK_EQ(SAVE_ERROR(w.append(correction(0, "character.wren", "Wrong.", false))),
             std::string("log.jsonl: cannot write: 'turn' must be at least 1"));
    CHECK_EQ(SAVE_ERROR(w.append(narration("\xff"))).rfind("log.jsonl: cannot write: ", 0), std::size_t{0});
    CHECK(w.holding());
    w.append(kHeld.at(1));
    w.release();
    CHECK_EQ(read_bytes(dir / kLogFile),
             kKnockLine + R"({"t":"replaced","turn":1,"from":0})" "\n" +
                 R"({"t":"correction","turn":1,"by":"character.wren","note":"Marcus is wary.","rewrite":true})" "\n");
    CHECK_EQ(w.log_lines(), std::size_t{3});
}

// hold() twice is refused, and the lines already held stay held.
void hold_twice_refused() {
    TempDir t("twice");
    const fs::path dir = t / "save";
    SaveWriter w = knocked(dir);
    w.hold();
    w.append(kHeld.at(0));
    CHECK_EQ(SAVE_ERROR(w.hold()), std::string("log.jsonl: lines are already held"));
    CHECK(w.holding());
    w.append(kHeld.at(1));
    w.append(kHeld.at(2));
    w.release();
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + kHeldLines);
}

// A snapshot, kept or replacing, is refused while lines are held, and nothing is written.
void snapshot_refused_while_holding() {
    TempDir t("snapshot");
    const fs::path dir = t / "save";
    SaveWriter w = knocked(dir);
    w.write_snapshot(at(1));
    const std::string snapshot = read_bytes(dir / kSnapshotFile);
    const std::string before = read_bytes(dir / "snapshot_before.json");

    w.hold();
    w.append(kHeld.at(0));
    CHECK_EQ(SAVE_ERROR(w.write_snapshot(at(1))), std::string("snapshot.json: lines are held"));
    CHECK_EQ(SAVE_ERROR(w.replace_snapshot(at(1))), std::string("snapshot.json: lines are held"));
    CHECK_EQ(read_bytes(dir / kSnapshotFile), snapshot);
    CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);
    CHECK(!fs::exists(dir / "snapshot.json.tmp"));
    CHECK(w.holding());

    // Once released, the snapshot may be written.
    w.release();
    w.replace_snapshot(at(2));
    CHECK_EQ(load_save(dir).snapshot.log_position, std::size_t{2});
    CHECK_EQ(read_bytes(dir / "snapshot_before.json"), before);
}

// A writer destroyed while holding drops its held lines; a moved writer takes them with it.
void destroyed_while_holding() {
    TempDir t("destroyed");
    const fs::path dir = t / "save";
    {
        SaveWriter w = knocked(dir);
        w.hold();
        for (const LogRecord& r : kHeld) w.append(r);
    }
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine);
    CHECK_EQ(load_save(dir).records.size(), std::size_t{1});

    SaveWriter w = SaveWriter::open(dir);
    w.hold();
    w.append(kHeld.at(0));
    SaveWriter moved = std::move(w);
    CHECK(moved.holding());
    moved.append(kHeld.at(1));
    moved.append(kHeld.at(2));
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine);
    moved.release();
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + kHeldLines);
    CHECK_EQ(moved.log_lines(), std::size_t{4});

    SaveWriter assigned = knocked(t / "other");
    moved.hold();
    moved.append(narration("Rain."));
    assigned = std::move(moved);
    CHECK(assigned.holding());
    assigned.drop();
    CHECK_EQ(read_bytes(dir / kLogFile), kKnockLine + kHeldLines);
    CHECK_EQ(assigned.log_lines(), std::size_t{4});
}

}  // namespace

int main() {
    run("held_then_released", held_then_released);
    run("held_then_dropped", held_then_dropped);
    run("refused_while_holding", refused_while_holding);
    run("hold_twice_refused", hold_twice_refused);
    run("snapshot_refused_while_holding", snapshot_refused_while_holding);
    run("destroyed_while_holding", destroyed_while_holding);
    return test_result();
}
