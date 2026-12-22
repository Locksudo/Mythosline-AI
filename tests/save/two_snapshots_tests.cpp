// Two snapshots (BRIEF-S6-09, design section 9): from format 3 a save keeps the snapshot from before the
// latest one in snapshot_before.json, so that the latest turn can be rewritten. write_snapshot moves
// snapshot.json there before putting the new one in place; replace_snapshot leaves it as it is;
// load_save gives it as LoadedSave::before, refuses one past the snapshot, and reads it as the
// snapshot when a crash left no snapshot.json.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kSnapshotFile = "snapshot.json";
const fs::path kBeforeFile = "snapshot_before.json";

std::vector<std::string> names_in(const fs::path& dir) {
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(dir)) {
        names.push_back(entry.path().filename().generic_string());
    }
    std::sort(names.begin(), names.end());
    return names;
}

Snapshot marcus_at(std::size_t log_position, std::int64_t attitude, Pcg32::State rng) {
    return snapshot_of(log_position, rng,
                       {entity("character.marcus", "character", {{"attitude", integer(attitude)}})});
}

LogRecord set_attitude(std::int64_t to) {
    return op(OpType::Set, "character.marcus", "attitude", integer(to));
}

// A save of three lines, created with `start`, as a session starts one.
SaveWriter three_lines(const fs::path& dir, const Snapshot& start) {
    SaveWriter w = SaveWriter::create(dir, sample_header(), start);
    w.append(set_attitude(1));
    w.append(set_attitude(2));
    w.append(set_attitude(3));
    return w;
}

const Snapshot kStart = marcus_at(0, 0, {1, 3});
const Snapshot kFirst = marcus_at(1, 1, {5, 7});
const Snapshot kSecond = marcus_at(2, 2, {0xfedcba9876543210ull, 0x0123456789abcdefull});
const Snapshot kThird = marcus_at(3, 3, {9, 11});

// After create there is no snapshot_before.json, and load_save gives no `before`.
void none_after_create() {
    TempDir t("after_create");
    const fs::path dir = t / "save";
    SaveWriter w = three_lines(dir, kStart);
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_start.json"}));
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == kStart);
    CHECK(!loaded.before.has_value());
}

// Each write_snapshot keeps the snapshot it replaces, byte for byte, as snapshot_before.json.
void kept_by_write_snapshot() {
    TempDir t("kept");
    const fs::path dir = t / "save";
    SaveWriter w = three_lines(dir, kStart);

    const std::string start_bytes = read_bytes(dir / kSnapshotFile);
    w.write_snapshot(kFirst);
    CHECK_EQ(read_bytes(dir / kBeforeFile), start_bytes);
    LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == kFirst);
    CHECK(loaded.before.has_value() && *loaded.before == kStart);

    const std::string first_bytes = read_bytes(dir / kSnapshotFile);
    w.write_snapshot(kSecond);
    CHECK_EQ(read_bytes(dir / kBeforeFile), first_bytes);
    loaded = load_save(dir);
    CHECK(loaded.snapshot == kSecond);
    CHECK(loaded.before.has_value() && *loaded.before == kFirst);

    // No .tmp file is left behind.
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_before.json", "snapshot_start.json"}));

    // A writer opened on the save, once the first has ended, goes on in the same way.
    { SaveWriter ended = std::move(w); }
    SaveWriter again = SaveWriter::open(dir);
    again.write_snapshot(kThird);
    loaded = load_save(dir);
    CHECK(loaded.snapshot == kThird);
    CHECK(loaded.before.has_value() && *loaded.before == kSecond);
}

// replace_snapshot changes the snapshot and leaves snapshot_before.json as it is, whether or not
// there is one.
void replace_snapshot_leaves_before() {
    TempDir t("replace");
    const fs::path dir = t / "save";
    SaveWriter w = three_lines(dir, kStart);

    w.replace_snapshot(kFirst);
    LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == kFirst);
    CHECK(!loaded.before.has_value());
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_start.json"}));

    w.write_snapshot(kSecond);
    const std::string before_bytes = read_bytes(dir / kBeforeFile);
    w.replace_snapshot(kThird);
    CHECK_EQ(read_bytes(dir / kBeforeFile), before_bytes);
    loaded = load_save(dir);
    CHECK(loaded.snapshot == kThird);
    CHECK(loaded.before.has_value() && *loaded.before == kFirst);
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_before.json", "snapshot_start.json"}));

    // It checks its snapshot as write_snapshot does, and changes nothing when it refuses one.
    CHECK_EQ(SAVE_ERROR(w.replace_snapshot(marcus_at(4, 4, {1, 3}))),
             std::string("snapshot.json: cannot write: log_position 4 is past the end of log.jsonl, "
                         "which has 3 complete lines"));
    loaded = load_save(dir);
    CHECK(loaded.snapshot == kThird);
    CHECK(loaded.before.has_value() && *loaded.before == kFirst);
}

// A crash between write_snapshot's two replacements leaves snapshot_before.json and no
// snapshot.json: load_save reads snapshot_before.json as the snapshot, with no `before`, and the log
// holds everything since.
void before_read_when_snapshot_missing() {
    TempDir t("missing");
    const fs::path dir = t / "save";
    {
        SaveWriter w = three_lines(dir, kStart);
        w.write_snapshot(kFirst);
        w.write_snapshot(kSecond);
    }
    fs::remove(dir / kSnapshotFile);
    LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == kFirst);
    CHECK(!loaded.before.has_value());
    CHECK_EQ(loaded.records.size(), std::size_t{3});

    // The next snapshot puts snapshot.json back; there was none to keep, so snapshot_before.json
    // is as the crash left it.
    {
        SaveWriter w = SaveWriter::open(dir);
        w.write_snapshot(kThird);
    }
    loaded = load_save(dir);
    CHECK(loaded.snapshot == kThird);
    CHECK(loaded.before.has_value() && *loaded.before == kFirst);

    // Read as the snapshot, it is checked as the snapshot is, under its own name.
    fs::remove(dir / kSnapshotFile);
    write_bytes(dir / kBeforeFile, "{");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot_before.json: malformed JSON: ");
    write_bytes(dir / kBeforeFile,
                R"({"log_position":4,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{}})"
                "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("snapshot_before.json: log_position 4 is past the end of log.jsonl, "
                         "which has 3 complete lines"));

    // With neither file, the snapshot is refused as before.
    fs::remove(dir / kBeforeFile);
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot.json: cannot read ");
}

// A `before` past the snapshot is refused; one at the snapshot's position is not.
void before_past_the_snapshot_refused() {
    TempDir t("past");
    const fs::path dir = t / "save";
    {
        SaveWriter w = three_lines(dir, kStart);
        w.write_snapshot(kFirst);
        w.write_snapshot(kSecond);
    }
    // snapshot_before.json is at 1; put snapshot.json back to the start, at 0.
    {
        TempDir u("past_source");
        const fs::path src = u / "save";
        SaveWriter w = three_lines(src, kStart);
        write_bytes(dir / kSnapshotFile, read_bytes(src / kSnapshotFile));
    }
    CHECK_EQ(SAVE_ERROR(load_save(dir)),
             std::string("snapshot_before.json: log position 1 is past the snapshot's 0"));

    // At the same position as the snapshot, it loads.
    write_bytes(dir / kSnapshotFile, read_bytes(dir / kBeforeFile));
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.snapshot == kFirst);
    CHECK(loaded.before.has_value() && *loaded.before == kFirst);

    // A snapshot_before.json that cannot be read is refused under its own name.
    write_bytes(dir / kBeforeFile, "{");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot_before.json: malformed JSON: ");
    write_bytes(dir / kBeforeFile,
                R"({"log_position":0,"rng":{"state":"0000000000000000","inc":"0000000000000000"},"entities":{},"turn":1})"
                "\n");
    CHECK_EQ(SAVE_ERROR(load_save(dir)), std::string("snapshot_before.json: unknown field 'turn'"));
}

}  // namespace

int main() {
    run("none_after_create", none_after_create);
    run("kept_by_write_snapshot", kept_by_write_snapshot);
    run("replace_snapshot_leaves_before", replace_snapshot_leaves_before);
    run("before_read_when_snapshot_missing", before_read_when_snapshot_missing);
    run("before_past_the_snapshot_refused", before_past_the_snapshot_refused);
    return test_result();
}
