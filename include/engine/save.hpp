// include/engine/save.hpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include "engine/dice.hpp"
#include "engine/store.hpp"

namespace engine {

// The format this engine writes, and the only one it reads (design section 9).
inline constexpr int kSaveFormat = 3;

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
                        Brief, Flag, Opening, Closing, Correction, Replaced };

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
    int turn = 0;                // Player, Flag, Opening, Closing, Correction, Replaced: the turn's
                                 // number, from 1 across the save (format 3)
    bool narrator_call = false;      // Usage: the call was the narrator's (stage six)
    std::string thinker;             // Brief: the thinker's own text in the turn
    std::string flag_kind;           // Flag: "possible_leak" or "unrecorded"
    std::vector<std::string> words;  // Flag: the words found, in the order found
    std::string by;                  // Correction: the player character who made it
    std::string note;                // Correction: why
    bool rewrite = false;            // Correction: it rewrote the turn
    std::size_t from = 0;            // Replaced: the log position of the first line replaced
    friend bool operator==(const LogRecord&, const LogRecord&) = default;
};

struct SaveError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class SaveWriter {
public:
    // Creates `dir` (which must not exist, or be empty) with header.json, snapshot.json and an empty log.jsonl.
    static SaveWriter create(const std::filesystem::path& dir, const SaveHeader& h, const Snapshot& s);
    // Opens an existing save to append to its log.
    static SaveWriter open(const std::filesystem::path& dir);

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
    std::filesystem::path dir_;
    std::FILE* log_ = nullptr;
    std::size_t lines_ = 0;
    bool holding_ = false;
    std::vector<std::string> held_;  // lines kept while holding, each ending in '\n'

    void write_line(const std::string& line);  // writes and flushes one line, counting it
};

struct LoadedSave {
    SaveHeader header;
    Snapshot snapshot;
    std::vector<LogRecord> records;  // every complete line of log.jsonl, in order
    std::optional<Snapshot> before{};  // snapshot_before.json, when the file exists (stage six)
};

// Reads header.json, snapshot.json, every complete line of log.jsonl and, when it exists,
// snapshot_before.json. If snapshot.json does not exist but snapshot_before.json does (a crash part-way
// through write_snapshot), reads snapshot_before.json as the snapshot and leaves `before` empty.
LoadedSave load_save(const std::filesystem::path& dir);  // throws SaveError

// Replaces `to` with `from` in one step, on both target platforms, even if `to` exists.
void replace_file(const std::filesystem::path& from, const std::filesystem::path& to);  // throws SaveError

}  // namespace engine
