// include/engine/save.hpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "engine/dice.hpp"
#include "engine/store.hpp"

namespace engine {

// The format this engine writes, and the only one it plays (design section 9). load_save also reads
// the one before it, when asked to, so that a save can be carried over.
inline constexpr int kSaveFormat = 4;

struct SaveHeader {
    int format = kSaveFormat;
    std::string experience;    // the experience's name
    std::string content_hash;  // Experience::content_hash when the save was made
    std::string start_scene;   // scene ID the session plays in
    friend bool operator==(const SaveHeader&, const SaveHeader&) = default;
};

struct Snapshot {
    std::size_t log_position = 0;              // number of log lines already reflected in `entities`
    Pcg32::State rng;                          // dice state at that point
    std::map<std::string, Entity> entities;    // the whole store, by ID
    friend bool operator==(const Snapshot&, const Snapshot&) = default;
};

enum class RecordType { Op, Roll, Player, Narration, Summary, Usage, Whisper,
                        Brief, Flag, Opening, Closing, Correction, Replaced,
                        Action, PutBack, Carried };

// One line of the operation log.
struct LogRecord {
    RecordType type = RecordType::Op;
    Op op;                       // Op
    int count = 0;               // Roll
    int sides = 0;               // Roll
    std::string tag;             // Roll: label the script gave, may be empty
    std::vector<int> dice;       // Roll: the results
    std::string text;            // Player: what the player typed; Narration: what the Storyteller said;
                                 // Summary: the whole summary as it now stands; Whisper: what the
                                 // Storyteller told that player; Brief: the brief the engine wrote
                                 // for the narrator, empty when the thinker handed over none
    int folded = 0;              // Summary: how many turns, from the session's first, the summary now covers
    bool summary_call = false;   // Usage: the call made the summary, rather than playing a turn
    std::int64_t input_tokens = 0;   // Usage: the whole prompt, cached tokens included
    std::int64_t output_tokens = 0;  // Usage
    std::string player;          // Player: the player character whose line `text` is; Whisper: the
                                 // player character whose player heard it
    int turn = 0;                // Player, Flag, Opening, Closing, Correction, Replaced, PutBack: the
                                 // turn's number, from 1 across the save (format 3)
    bool narrator_call = false;      // Usage: the call was the narrator's (stage six)
    std::string thinker;             // Brief: the thinker's own text in the turn
    std::string flag_kind;           // Flag: "possible_leak" or "unrecorded"
    std::vector<std::string> words;  // Flag: the words found, in the order found
    std::string by;                  // Correction: the player character who made it
    std::string note;                // Correction: why
    bool rewrite = false;            // Correction: it rewrote the turn
    std::size_t from = 0;            // Replaced, PutBack: the log position of the first line replaced
                                     // or put back
    // ---- Format 4 (stage seven) ----
    std::string name;                // Action: the action's ID
    std::string args_json;           // Action: its arguments, a JSON object
    std::string result_json;         // Action: what its script returned, any JSON value, `null` when it
                                     // returned nothing; unused with `error`
    std::string error;               // Action: why its script failed; empty when it did not
    bool by_kind = false;            // Usage: `model`, `cached_tokens` and `written_tokens` are known;
                                     // the three are unused when it is not set
    std::string model;               // Usage: the model that answered; may be empty
    std::int64_t cached_tokens = 0;  // Usage: the part of input_tokens read from a cache
    std::int64_t written_tokens = 0; // Usage: the part of input_tokens written to a cache
    std::string reason;              // PutBack: why the call failed
    int from_format = 0;             // Carried: the format of the save it came from
    std::string from_hash;           // Carried: that save's content hash
    friend bool operator==(const LogRecord&, const LogRecord&) = default;
};

// Why a save cannot be used, for a program to act on; the text is for people.
enum class SaveProblem {
    Other,       // anything else, a failure to write included
    Older,       // the save is in a format older than this engine plays
    Newer,       // the save is in a format newer than this engine knows
    Open,        // another program has the save open, or this one has already
    Unreadable,  // the save is damaged, or is not a save
    Changed,     // the experience's files are not the ones the save was made with
};

struct SaveError : std::runtime_error {
    explicit SaveError(const std::string& what, SaveProblem why = SaveProblem::Other)
        : std::runtime_error(what), why(why) {}
    SaveProblem why;
};

// The right to write to a save, held until this object ends or the program does, however it ends.
// The operating system holds it, on the empty file `lock` inside the save, which is made when a save
// is first opened for writing and never deleted. It is for programs on one machine: a save on a
// network drive may not honour it. Reading a save takes no lock.
class SaveLock {
public:
    SaveLock() = default;  // holds nothing
    // Throws SaveError(Open) if another program, or this one, holds it already.
    static SaveLock take(const std::filesystem::path& dir);
    // As take, but makes no file: holds nothing when the save has no lock file, as a format-3 save has not.
    static SaveLock take_if_there(const std::filesystem::path& dir);
    bool held() const;

    SaveLock(SaveLock&&) noexcept;
    SaveLock& operator=(SaveLock&&) noexcept;
    SaveLock(const SaveLock&) = delete;
    SaveLock& operator=(const SaveLock&) = delete;
    ~SaveLock();

private:
    // The open lock file: a file descriptor, or a HANDLE on Windows. Both have -1 for none.
    std::intptr_t file_ = -1;

    static SaveLock lock_file(const std::filesystem::path& dir, bool make);
};

namespace save_detail {
class SnapshotEncoder;  // src/save/format.hpp
}

// Writes to one save, whose lock it holds until it ends.
class SaveWriter {
public:
    // Creates `dir` (which must not exist, or be empty) as a save with an empty log: its lock file,
    // snapshot_start.json and snapshot.json, both holding `s`, log.jsonl, and last header.json, so that
    // a directory with a header is a whole save.
    static SaveWriter create(const std::filesystem::path& dir, const SaveHeader& h, const Snapshot& s);
    // Makes a save that already has a log, for carrying one over, in the order create does.
    // `s.log_position` may be anywhere up to the number of records. Writes no snapshot_before.json.
    static SaveWriter create_with_log(const std::filesystem::path& dir, const SaveHeader& h,
                                      const std::vector<LogRecord>& records, const Snapshot& s,
                                      const Snapshot& start);
    // Opens an existing save, in this engine's format, to append to its log. Throws SaveError(Open)
    // if the save is open for writing already.
    static SaveWriter open(const std::filesystem::path& dir);
    static SaveWriter open(const std::filesystem::path& dir, SaveLock lock);  // `lock` is this save's, and held

    void append(const LogRecord& r);         // writes one line and flushes it before returning
    // Writes snapshot.json.tmp; then, if snapshot.json exists, replaces snapshot_before.json with it;
    // then replaces snapshot.json with snapshot.json.tmp. So the save keeps the snapshot from before
    // the latest one beside it (design section 9, from stage six).
    void write_snapshot(const Snapshot& s);
    // Writes `s` over snapshot.json as write_snapshot did before stage six, leaving
    // snapshot_before.json as it is. For a rewrite of the latest turn (design section 16), whose
    // turn replaces the latest turn rather than following it.
    void replace_snapshot(const Snapshot& s);
    std::size_t log_lines() const;           // complete lines in log.jsonl; a held line counts once released

    // From now until release() or drop(), append() checks and encodes each record as now but keeps
    // its line in memory instead of writing it. Throws SaveError if already holding.
    void hold();
    // Writes every held line, in order, each flushed as append() flushes it, and stops holding.
    void release();
    // Forgets every held line, writes nothing, and stops holding.
    void drop();
    bool holding() const;

    SaveWriter(SaveWriter&&) noexcept;
    SaveWriter& operator=(SaveWriter&&) noexcept;
    SaveWriter(const SaveWriter&) = delete;
    SaveWriter& operator=(const SaveWriter&) = delete;
    ~SaveWriter();

private:
    SaveWriter() = default;
    SaveLock lock_;
    std::filesystem::path dir_;
    std::FILE* log_ = nullptr;
    std::size_t lines_ = 0;
    bool holding_ = false;
    std::vector<std::string> held_;  // lines kept while holding, each ending in '\n'
    std::unique_ptr<save_detail::SnapshotEncoder> encoder_;  // of every snapshot this writer writes

    void write_line(const std::string& line);  // writes and flushes one line, counting it
    std::string snapshot_text(const Snapshot& s);  // refuses one that cannot be written now
};

struct LoadedSave {
    SaveHeader header;
    Snapshot snapshot;
    std::vector<LogRecord> records;  // every complete line of log.jsonl, in order
    std::optional<Snapshot> before{};  // snapshot_before.json, when the file exists (stage six)
    std::optional<Snapshot> start{};   // snapshot_start.json; always there in a format-4 save
};

// Reads header.json, snapshot.json, snapshot_start.json, every complete line of log.jsonl and, when it
// exists, snapshot_before.json. If snapshot.json does not exist but snapshot_before.json does (a crash
// part-way through write_snapshot), reads snapshot_before.json as the snapshot and leaves `before`
// empty. Reads only kSaveFormat, or with `older_too` format 3 as well, which has no starting values;
// `header.format` says which it found.
//
// Takes no lock and changes nothing, so a save can be read while it is played. The reader may then
// meet a file at the moment it is replaced, so when a file is missing or cannot be opened, or the two
// snapshots disagree, it begins again, up to three times in all with a short pause between.
LoadedSave load_save(const std::filesystem::path& dir, bool older_too = false);  // throws SaveError

// Which lines of a log still stand, for whoever reads one (design section 9; BRIEF-S7-09): for each
// line, whether a later `replaced` or `put_back` line undid it. Usage lines are marked like any other,
// and the reader counts them all the same.
std::vector<bool> undone_lines(const std::vector<LogRecord>& records);
// Whether `s` was taken among undone lines: it then holds what they did, and cannot be used.
bool taken_among(const Snapshot& s, const std::vector<bool>& undone);
// The snapshot to rebuild the store from: the latest, or the one before it when the latest was taken
// among undone lines; nullptr when neither can be used.
const Snapshot* standing_snapshot(const LoadedSave& save, const std::vector<bool>& undone);

// Replaces `to` with `from` in one step, on both target platforms, even if `to` exists. On Windows a
// file that another program is reading cannot be replaced, so a replacement refused for that is
// tried again for up to one second.
void replace_file(const std::filesystem::path& from, const std::filesystem::path& to);  // throws SaveError

}  // namespace engine
