// SaveWriter and replace_file: replacing files in one step, appending, and recovering after a crash.
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace engine;
using namespace save_test;

namespace {

const fs::path kHeaderFile = "header.json";
const fs::path kSnapshotFile = "snapshot.json";
const fs::path kLogFile = "log.jsonl";

std::vector<std::string> names_in(const fs::path& dir) {
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(dir)) {
        names.push_back(entry.path().filename().generic_string());
    }
    std::sort(names.begin(), names.end());
    return names;
}

std::ptrdiff_t newlines(const std::string& bytes) {
    return std::count(bytes.begin(), bytes.end(), '\n');
}

Snapshot marcus_at(std::size_t log_position, std::int64_t attitude, Pcg32::State rng) {
    return snapshot_of(log_position, rng,
                       {entity("character.marcus", "character", {{"attitude", integer(attitude)}})});
}

void test_replace_existing() {
    TempDir t("replace_existing");
    write_bytes(t / "a.txt", "new\n");
    write_bytes(t / "b.txt", "old, and longer than the new text\n");
    replace_file(t / "a.txt", t / "b.txt");
    CHECK_EQ(read_bytes(t / "b.txt"), std::string("new\n"));
    CHECK(!fs::exists(t / "a.txt"));

    // And again over the file it just replaced.
    write_bytes(t / "c.txt", "newer\n");
    replace_file(t / "c.txt", t / "b.txt");
    CHECK_EQ(read_bytes(t / "b.txt"), std::string("newer\n"));
    CHECK(!fs::exists(t / "c.txt"));
    CHECK(names_in(t.path()) == std::vector<std::string>{"b.txt"});
}

void test_replace_new() {
    TempDir t("replace_new");
    write_bytes(t / "a.txt", "contents\n");
    CHECK(!fs::exists(t / "b.txt"));
    replace_file(t / "a.txt", t / "b.txt");
    CHECK_EQ(read_bytes(t / "b.txt"), std::string("contents\n"));
    CHECK(!fs::exists(t / "a.txt"));
}

void test_replace_failure() {
    TempDir t("replace_failure");
    write_bytes(t / "b.txt", "kept\n");
    const std::string message = SAVE_ERROR(replace_file(t / "missing.txt", t / "b.txt"));
    CHECK_STARTS(message, "cannot replace ");
    CHECK_CONTAINS(message, "/b.txt with ");
    CHECK_CONTAINS(message, "/missing.txt: ");
    // The operating system's reason for the missing source, read straight after the failed call.
#ifdef _WIN32
    // ERROR_FILE_NOT_FOUND. The system's text (in the system's language) comes before the code,
    // which is put in parentheses only when that text is not empty.
    CHECK_ENDS(message, " (Windows error 2)");
    CHECK(message.find("/missing.txt:  (") == std::string::npos);
#else
    CHECK_ENDS(message, "/missing.txt: " + std::generic_category().message(ENOENT));
#endif
    CHECK_EQ(read_bytes(t / "b.txt"), std::string("kept\n"));
}

// The Windows rename check: snapshot.json is replaced while it exists, twice in a row.
void test_snapshot_twice() {
    TempDir t("snapshot_twice");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0, {1, 3}));
    w.append(op(OpType::Set, "character.marcus", "attitude", integer(1)));
    w.append(op(OpType::Set, "character.marcus", "attitude", integer(2)));

    const Snapshot first = marcus_at(1, 1, {5, 7});
    const Snapshot second = marcus_at(2, 2, {0xfedcba9876543210ull, 0x0123456789abcdefull});
    w.write_snapshot(first);
    CHECK(load_save(dir).snapshot == first);
    w.write_snapshot(second);
    CHECK(load_save(dir).snapshot == second);

    // No .tmp file is left behind. From stage six the snapshot before the latest is kept beside it
    // (BRIEF-S6-09), so the second replacement replaced snapshot_before.json too.
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_before.json", "snapshot_start.json"}));
}

void test_open_after_crash() {
    TempDir t("crash");
    const fs::path dir = t / "save";
    const fs::path log = dir / kLogFile;
    std::vector<LogRecord> records = {player("I knock."), narration("Nobody answers.")};
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const auto& r : records) w.append(r);
    }
    const std::string clean = read_bytes(log);
    append_bytes(log, R"({"t":"player","turn":1,"player":"","text":"I kno)");  // the process died mid-append

    CHECK(load_save(dir).records == records);  // the partial line is ignored
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), std::size_t{2});
        CHECK_EQ(read_bytes(log), clean);  // and cut off
        w.append(player("I knock again."));
        CHECK_EQ(w.log_lines(), std::size_t{3});
    }
    records.push_back(player("I knock again."));
    CHECK(load_save(dir).records == records);
    const std::string bytes = read_bytes(log);
    CHECK_EQ(bytes, clean + R"({"t":"player","turn":1,"player":"","text":"I knock again."})" "\n");
    CHECK_EQ(newlines(bytes), std::ptrdiff_t{3});
}

void test_open_partial_only() {
    TempDir t("partial_only");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    write_bytes(dir / kLogFile, R"({"t":"narr)");
    CHECK(load_save(dir).records.empty());
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), std::size_t{0});
        CHECK_EQ(read_bytes(dir / kLogFile), std::string());
        w.append(narration("Rain."));
    }
    CHECK_EQ(read_bytes(dir / kLogFile), std::string(R"({"t":"narration","text":"Rain."})" "\n"));
    CHECK(load_save(dir).records == std::vector<LogRecord>{narration("Rain.")});
}

void test_open_counts_lines() {
    TempDir t("open_counts");
    const fs::path dir = t / "save";
    { SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{}); }
    // Lines written elsewhere with "\r\n" endings count the same.
    write_bytes(dir / kLogFile,
                "{\"t\":\"player\",\"turn\":1,\"player\":\"\",\"text\":\"I knock.\"}\r\n"
                "{\"t\":\"narration\",\"text\":\"Nobody answers.\"}\r\n");
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), std::size_t{2});
        w.append(player("I leave."));
        CHECK_EQ(w.log_lines(), std::size_t{3});
        w.write_snapshot(snapshot_of(3, {}, {}));
    }
    const LoadedSave loaded = load_save(dir);
    CHECK(loaded.records == (std::vector<LogRecord>{player("I knock."), narration("Nobody answers."),
                                                    player("I leave.")}));
    CHECK_EQ(loaded.snapshot.log_position, std::size_t{3});
}

void test_create_refuses_non_empty() {
    TempDir t("create_refuses");
    const SaveHeader h = sample_header();

    fs::create_directories(t / "full");
    write_bytes(t / "full" / "notes.txt", "keep me\n");
    const std::string message = SAVE_ERROR(SaveWriter::create(t / "full", h, Snapshot{}));
    CHECK_STARTS(message, "cannot create a save in ");
    CHECK_CONTAINS(message, "/full: the directory is not empty");
    CHECK(names_in(t / "full") == std::vector<std::string>{"notes.txt"});
    CHECK_EQ(read_bytes(t / "full" / "notes.txt"), std::string("keep me\n"));

    // A second create over a save is refused the same way.
    { SaveWriter w = SaveWriter::create(t / "save", h, Snapshot{}); }
    CHECK_CONTAINS(SAVE_ERROR(SaveWriter::create(t / "save", h, Snapshot{})), "not empty");

    write_bytes(t / "file", "x");
    CHECK_CONTAINS(SAVE_ERROR(SaveWriter::create(t / "file", h, Snapshot{})),
                   "/file: it exists and is not a directory");

    // An empty directory is accepted, and missing parents are made.
    fs::create_directories(t / "empty");
    { SaveWriter w = SaveWriter::create(t / "empty", h, Snapshot{}); }
    CHECK(load_save(t / "empty").header == h);
    { SaveWriter w = SaveWriter::create(t / "a" / "b" / "save", h, Snapshot{}); }
    CHECK(load_save(t / "a" / "b" / "save").header == h);
    CHECK(names_in(t / "empty") == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                             "snapshot_start.json"}));
    CHECK_EQ(read_bytes(t / "empty" / kLogFile), std::string());
}

void test_open_missing() {
    TempDir t("open_missing");
    CHECK_STARTS(SAVE_ERROR(SaveWriter::open(t / "nothing")), "log.jsonl: cannot read ");
    CHECK(!fs::exists(t / "nothing"));
}

void test_moved_writer() {
    TempDir t("moved");
    SaveWriter a = SaveWriter::create(t / "one", sample_header(), Snapshot{});
    a.append(player("first"));
    SaveWriter b = std::move(a);
    b.append(player("second"));
    CHECK_EQ(b.log_lines(), std::size_t{2});
    CHECK_EQ(a.log_lines(), std::size_t{0});
    CHECK_STARTS(SAVE_ERROR(a.append(player("lost"))), "log.jsonl: the save is not open for writing");
    CHECK_STARTS(SAVE_ERROR(a.write_snapshot(Snapshot{})),
                 "snapshot.json: the save is not open for writing");

    SaveWriter c = SaveWriter::create(t / "two", sample_header(), Snapshot{});
    c = std::move(b);  // closes the log of "two"
    c.append(player("third"));
    CHECK_EQ(c.log_lines(), std::size_t{3});
    c.write_snapshot(snapshot_of(3, {}, {}));
    CHECK_EQ(load_save(t / "one").records.size(), std::size_t{3});
    CHECK_EQ(load_save(t / "one").snapshot.log_position, std::size_t{3});
    CHECK_EQ(read_bytes(t / "two" / kLogFile), std::string());
}

void test_refused_writes_change_nothing() {
    TempDir t("refused");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), marcus_at(0, 0, {}));
    w.append(player("I knock."));
    const std::string log = read_bytes(dir / kLogFile);
    const std::string snapshot = read_bytes(dir / kSnapshotFile);

    // A list inside a list, and text that is not UTF-8, cannot be written.
    CHECK_EQ(SAVE_ERROR(w.append(op(OpType::Set, "character.marcus", "attitude",
                                    list({list({integer(1)})})))),
             std::string("log.jsonl: cannot write: a list cannot contain a list"));
    const std::string bad_text = SAVE_ERROR(w.append(player("caf\xE9")));
    CHECK_STARTS(bad_text, "log.jsonl: cannot write: ");
    CHECK_CONTAINS(bad_text, "UTF-8");
    CHECK_EQ(w.log_lines(), std::size_t{1});
    CHECK_EQ(read_bytes(dir / kLogFile), log);

    // Snapshots: an entity filed under another ID, a bad value, a position past the log's end.
    Snapshot misfiled;
    misfiled.entities.emplace("character.marcus", entity("character.lucia", "character", {}));
    CHECK_EQ(SAVE_ERROR(w.write_snapshot(misfiled)),
             std::string("snapshot.json: cannot write: the entity stored under 'character.marcus' "
                         "has the ID 'character.lucia'"));
    CHECK_EQ(SAVE_ERROR(w.write_snapshot(snapshot_of(
                 0, {}, {entity("character.marcus", "character",
                                {{"ranks", list({integer(1), list({})})}})}))),
             std::string("snapshot.json: cannot write: entity 'character.marcus': value 'ranks': "
                         "a list cannot contain a list"));
    CHECK_STARTS(SAVE_ERROR(w.write_snapshot(
                     snapshot_of(0, {}, {entity("character.\xFF", "character", {})}))),
                 "snapshot.json: cannot write: ");
    CHECK_EQ(SAVE_ERROR(w.write_snapshot(marcus_at(2, 0, {}))),
             std::string("snapshot.json: cannot write: log_position 2 is past the end of log.jsonl, "
                         "which has 1 complete lines"));
    CHECK_EQ(read_bytes(dir / kSnapshotFile), snapshot);
    CHECK(names_in(dir) == (std::vector<std::string>{"header.json", "lock", "log.jsonl", "snapshot.json",
                                                     "snapshot_start.json"}));

    // The writer is still usable.
    w.append(narration("Nobody answers."));
    w.write_snapshot(marcus_at(2, 5, {}));
    const LoadedSave loaded = load_save(dir);
    CHECK_EQ(loaded.records.size(), std::size_t{2});
    CHECK(loaded.snapshot == marcus_at(2, 5, {}));

    // create refuses a first snapshot that claims log lines, before making anything.
    CHECK_EQ(SAVE_ERROR(SaveWriter::create(t / "other", sample_header(), marcus_at(1, 0, {}))),
             std::string("snapshot.json: cannot write: log_position 1 is past the end of log.jsonl, "
                         "which has 0 complete lines"));
    CHECK(!fs::exists(t / "other"));
}

// Summary, usage and whisper records are appended among the others and read back in order, also
// after the save is opened again to go on, as a resumed session does.
void test_summary_and_usage_in_order() {
    TempDir t("summary_usage_order");
    const fs::path dir = t / "save";
    std::vector<LogRecord> records = {
        player("I show Marcus the seal.", "character.wren"),
        roll(3, 10, "hunger", {8, 3, 1}),
        op(OpType::Adjust, "character.marcus", "attitude", integer(1)),
        whisper("Marcus's hands shake as he takes the seal.", "character.wren"),
        narration("Marcus bows and opens the gate."),
        usage(false, 5120, 312),
        usage(true, 4800, 140),
        summary(1, "Wren reached the gate and showed Marcus the Prince's seal."),
    };
    {
        SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
        for (const auto& r : records) w.append(r);
        CHECK_EQ(w.log_lines(), records.size());
    }
    CHECK(load_save(dir).records == records);

    const std::vector<LogRecord> later = {
        player("I walk on.", "character.wren"),
        whisper("Someone follows you in.", "character.wren"),
        narration("The hall is quiet."),
        usage(false, 5400, 96),
        usage(true, 5000, 150),
        summary(2, "Wren passed the gate into the quiet hall."),
    };
    {
        SaveWriter w = SaveWriter::open(dir);
        CHECK_EQ(w.log_lines(), records.size());
        for (const auto& r : later) w.append(r);
        records.insert(records.end(), later.begin(), later.end());
        CHECK_EQ(w.log_lines(), records.size());
    }
    const LoadedSave loaded = load_save(dir);
    CHECK_EQ(loaded.records.size(), records.size());
    CHECK(loaded.records == records);
    // Both whispers, each where it was appended: the fourth line, and the second after reopening.
    const std::size_t first = 3;
    const std::size_t second = 9;
    CHECK(loaded.records.size() > second && loaded.records[first].type == RecordType::Whisper &&
          loaded.records[second].type == RecordType::Whisper);
    const std::string bytes = read_bytes(dir / kLogFile);
    CHECK_EQ(newlines(bytes), static_cast<std::ptrdiff_t>(records.size()));
    CHECK_CONTAINS(bytes, R"({"t":"whisper","player":"character.wren","text":"Someone follows you in."})" "\n");
}

// A summary that covers no turn, a negative token count and summary text that is not UTF-8 are
// refused before anything reaches the log.
void test_refused_summary_and_usage() {
    TempDir t("refused_summary_usage");
    const fs::path dir = t / "save";
    SaveWriter w = SaveWriter::create(dir, sample_header(), Snapshot{});
    w.append(summary(1, "Wren reached the gate."));
    const std::string log = read_bytes(dir / kLogFile);

    CHECK_EQ(SAVE_ERROR(w.append(summary(0, "Nothing yet."))),
             std::string("log.jsonl: cannot write: 'folded' must be at least 1"));
    CHECK_EQ(SAVE_ERROR(w.append(summary(-1, "Nothing yet."))),
             std::string("log.jsonl: cannot write: 'folded' must be at least 1"));
    CHECK_EQ(SAVE_ERROR(w.append(usage(false, -1, 312))),
             std::string("log.jsonl: cannot write: 'input' must not be negative"));
    CHECK_EQ(SAVE_ERROR(w.append(usage(true, 4800, -140))),
             std::string("log.jsonl: cannot write: 'output' must not be negative"));
    const std::string bad_text = SAVE_ERROR(w.append(summary(2, "Wren met the caf\xE9 owner.")));
    CHECK_STARTS(bad_text, "log.jsonl: cannot write: ");
    CHECK_CONTAINS(bad_text, "UTF-8");
    CHECK_EQ(w.log_lines(), std::size_t{1});
    CHECK_EQ(read_bytes(dir / kLogFile), log);

    // The writer is still usable.
    w.append(usage(true, 4800, 140));
    CHECK(load_save(dir).records ==
          (std::vector<LogRecord>{summary(1, "Wren reached the gate."), usage(true, 4800, 140)}));
}

}  // namespace

int main() {
    run("replace_existing", test_replace_existing);
    run("replace_new", test_replace_new);
    run("replace_failure", test_replace_failure);
    run("snapshot_twice", test_snapshot_twice);
    run("open_after_crash", test_open_after_crash);
    run("open_partial_only", test_open_partial_only);
    run("open_counts_lines", test_open_counts_lines);
    run("create_refuses_non_empty", test_create_refuses_non_empty);
    run("open_missing", test_open_missing);
    run("moved_writer", test_moved_writer);
    run("refused_writes_change_nothing", test_refused_writes_change_nothing);
    run("summary_and_usage_in_order", test_summary_and_usage_in_order);
    run("refused_summary_and_usage", test_refused_summary_and_usage);
    return test_result();
}
