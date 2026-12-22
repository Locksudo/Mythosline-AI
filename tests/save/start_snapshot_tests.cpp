// The files' starting values (BRIEF-S7-04, design section 9): snapshot_start.json is written once,
// when a save is made, and a save in this format is not read without it. A save can be made with a log
// already in it, and header.json is written last, so that a directory without one is not a save.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kSnapshotFile = "snapshot.json";
const fs::path kStartFile = "snapshot_start.json";

Snapshot marcus_at(std::size_t log_position, std::int64_t attitude) {
    return snapshot_of(log_position, {5, 7},
                       {entity("character.marcus", "character", {{"attitude", integer(attitude)}})});
}

LogRecord set_attitude(std::int64_t to) {
    return op(OpType::Set, "character.marcus", "attitude", integer(to));
}

// The same as the first snapshot, and never written again.
void written_once() {
    TempDir t("once");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0));
    const std::string start = read_bytes(dir / kStartFile);
    CHECK(!start.empty());
    CHECK_EQ(start, read_bytes(dir / kSnapshotFile));
    LoadedSave loaded = load_save(dir);
    CHECK(loaded.start.has_value() && *loaded.start == marcus_at(0, 0));

    for (int turn = 1; turn <= 3; ++turn) {
        w.append(set_attitude(turn));
        w.write_snapshot(marcus_at(static_cast<std::size_t>(turn), turn));
        CHECK_EQ(read_bytes(dir / kStartFile), start);
    }
    w.replace_snapshot(marcus_at(3, 5));
    CHECK_EQ(read_bytes(dir / kStartFile), start);
    loaded = load_save(dir);
    CHECK(loaded.snapshot == marcus_at(3, 5));
    CHECK(loaded.start.has_value() && *loaded.start == marcus_at(0, 0));
}

// A save in this format without its starting values, or with ones that cannot be read, is damaged.
void missing_is_refused() {
    TempDir t("missing");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0)); }
    write_bytes(dir / kStartFile, "{");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "snapshot_start.json: malformed JSON: ");
    CHECK(SAVE_PROBLEM(load_save(dir)) == SaveProblem::Unreadable);
    fs::remove(dir / kStartFile);
    for (const bool older_too : {false, true}) {
        CHECK_STARTS(SAVE_ERROR(load_save(dir, older_too)), "snapshot_start.json: cannot read ");
        CHECK(SAVE_PROBLEM(load_save(dir, older_too)) == SaveProblem::Unreadable);
    }
}

// A save made with a log: its records in order, a snapshot part-way through them, starting values of
// its own and no snapshot_before.json. Its writer goes on from the log's end.
void made_with_a_log() {
    TempDir t("with_log");
    const fs::path dir = t / "save";
    std::vector<LogRecord> records = {
        player("I knock.", "character.wren", 1),
        set_attitude(1),
        narration("The gate opens."),
        usage(false, 5120, 312),
        carried(3, "4e000df1ad60445e"),
    };
    {
        SaveWriter w = SaveWriter::create_with_log(dir, sample_header(), records, marcus_at(2, 1), marcus_at(0, 4));
        CHECK_EQ(w.log_lines(), records.size());
        const LoadedSave loaded = load_save(dir);
        CHECK(loaded.header == sample_header());
        CHECK(loaded.records == records);
        CHECK(loaded.snapshot == marcus_at(2, 1));
        CHECK(loaded.start.has_value() && *loaded.start == marcus_at(0, 4));
        CHECK(!loaded.before.has_value());
        CHECK(files_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                         "snapshot_start.json"}));

        w.append(set_attitude(2));
        w.write_snapshot(marcus_at(6, 2));
        records.push_back(set_attitude(2));
    }
    const LoadedSave later = load_save(dir);
    CHECK(later.records == records);
    CHECK(later.snapshot == marcus_at(6, 2));
    CHECK(later.before.has_value() && *later.before == marcus_at(2, 1));
    CHECK(later.start.has_value() && *later.start == marcus_at(0, 4));

    // Its log is the one that a writer appending each record writes.
    {
        SaveWriter w = SaveWriter::create(t / "appended", sample_header(), marcus_at(0, 4));
        for (const LogRecord& r : records) w.append(r);
    }
    CHECK_EQ(read_bytes(dir / "log.jsonl"), read_bytes(t / "appended" / "log.jsonl"));

    // A snapshot at the log's end, and one before its first line.
    { SaveWriter w = SaveWriter::create_with_log(t / "end", sample_header(), records, marcus_at(6, 2), marcus_at(0, 4)); }
    CHECK_EQ(load_save(t / "end").snapshot.log_position, std::size_t{6});
    { SaveWriter w = SaveWriter::create_with_log(t / "first", sample_header(), records, marcus_at(0, 0), marcus_at(0, 0)); }
    CHECK_EQ(load_save(t / "first").snapshot.log_position, std::size_t{0});
}

// What cannot be written is refused before the directory is made.
void refused_before_anything_is_written() {
    TempDir t("refused");
    const std::vector<LogRecord> two = {player("I knock.", "character.wren", 1), narration("The gate opens.")};
    const fs::path dir = t / "save";
    CHECK_EQ(SAVE_ERROR(SaveWriter::create_with_log(dir, sample_header(), two, marcus_at(3, 0), marcus_at(0, 0))),
             std::string("snapshot.json: cannot write: log_position 3 is past the end of log.jsonl, "
                         "which has 2 complete lines"));
    CHECK_EQ(SAVE_ERROR(SaveWriter::create_with_log(dir, sample_header(), {carried(0, "")}, marcus_at(0, 0),
                                                    marcus_at(0, 0))),
             std::string("log.jsonl: cannot write: 'format' must be at least 1"));
    Snapshot misfiled;
    misfiled.entities.emplace("character.marcus", entity("character.lucia", "character", {}));
    CHECK_EQ(SAVE_ERROR(SaveWriter::create_with_log(dir, sample_header(), two, marcus_at(0, 0), misfiled)),
             std::string("snapshot_start.json: cannot write: the entity stored under 'character.marcus' "
                         "has the ID 'character.lucia'"));
    CHECK(!fs::exists(dir));
}

// header.json is written last, so a stop part-way leaves a directory without one, which is not a save.
void no_header_no_save() {
    TempDir t("no_header");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0)); }
    fs::remove(dir / "header.json");
    CHECK_STARTS(SAVE_ERROR(load_save(dir)), "header.json: cannot read ");
    CHECK(SAVE_PROBLEM(load_save(dir)) == SaveProblem::Unreadable);
    CHECK_STARTS(SAVE_ERROR(SaveWriter::open(dir)), "header.json: cannot read ");
}

}  // namespace

int main() {
    run("written_once", written_once);
    run("missing_is_refused", missing_is_refused);
    run("made_with_a_log", made_with_a_log);
    run("refused_before_anything_is_written", refused_before_anything_is_written);
    run("no_header_no_save", no_header_no_save);
    return test_result();
}
