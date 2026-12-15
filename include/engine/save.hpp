// include/engine/save.hpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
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

enum class RecordType { Op, Roll, Player, Narration, Summary, Usage, Whisper };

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
                                 // Storyteller told that player
    int folded = 0;              // Summary: how many turns, from the session's first, the summary now covers
    bool summary_call = false;   // Usage: the call made the summary, rather than playing a turn
    std::int64_t input_tokens = 0;   // Usage: the whole prompt, cached tokens included
    std::int64_t output_tokens = 0;  // Usage
    std::string player;          // Player: the player character whose line `text` is; Whisper: the
                                 // player character whose player heard it
    int turn = 0;                // Player: the turn's number, from 1 across the save (format 3)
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
    void write_snapshot(const Snapshot& s);  // writes snapshot.json.tmp, then replaces snapshot.json
    std::size_t log_lines() const;           // complete lines in log.jsonl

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
};

struct LoadedSave {
    SaveHeader header;
    Snapshot snapshot;
    std::vector<LogRecord> records;  // every complete line of log.jsonl, in order
};

LoadedSave load_save(const std::filesystem::path& dir);  // throws SaveError

// Replaces `to` with `from` in one step, on both target platforms, even if `to` exists.
void replace_file(const std::filesystem::path& from, const std::filesystem::path& to);  // throws SaveError

}  // namespace engine
