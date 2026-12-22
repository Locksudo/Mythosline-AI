#include "engine/save.hpp"

#include <cerrno>
#include <chrono>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "files.hpp"
#include "format.hpp"

namespace engine {

namespace fs = std::filesystem;
using save_detail::FormatError;
using save_detail::MayPass;
using save_detail::path_text;

namespace {

const std::string kHeader = "header.json";
const std::string kSnapshot = "snapshot.json";
const std::string kSnapshotBefore = "snapshot_before.json";  // the snapshot before the latest (stage six)
const std::string kSnapshotStart = "snapshot_start.json";    // the files' starting values (stage seven)
const std::string kLog = "log.jsonl";

// How often load_save tries to read a save that another program may be playing, and how long it
// waits in between.
constexpr int kTries = 3;
constexpr std::chrono::milliseconds kPause{25};

// Something that cannot be written.
[[noreturn]] void fail(const std::string& message) {
    throw SaveError(message);
}

// Something that was read and cannot be used.
[[noreturn]] void refuse(const std::string& message, SaveProblem why = SaveProblem::Unreadable) {
    throw SaveError(message, why);
}

// Writes `<name>.tmp` in `dir` completely, then, if `keep_as` is given and `<name>` exists, replaces
// `<keep_as>` with `<name>`; then replaces `<name>` with `<name>.tmp`. A crash between the two
// replacements leaves no `<name>`, only `<keep_as>`, which load_save then reads in its place.
void write_replacing(const fs::path& dir, const std::string& name, const std::string& text,
                     const std::string& keep_as = "") {
    const fs::path target = dir / name;
    const fs::path tmp = dir / (name + ".tmp");
    save_detail::write_file(tmp, text, name);
    try {
        if (!keep_as.empty()) {
            std::error_code ec;
            const fs::file_status st = fs::status(target, ec);
            if (ec && st.type() != fs::file_type::not_found) {
                fail(name + ": cannot write: cannot look for " + path_text(target) + ": " + ec.message());
            }
            if (st.type() != fs::file_type::not_found) replace_file(target, dir / keep_as);
        }
        replace_file(tmp, target);
    } catch (const SaveError&) {
        std::error_code ignored;
        fs::remove(tmp, ignored);
        throw;
    }
}

// The log, open to append to.
std::FILE* open_log(const fs::path& dir) {
    std::FILE* log = save_detail::open_file(dir / kLog, "ab");
    if (!log) fail(kLog + ": cannot open " + path_text(dir / kLog) + ": " + save_detail::errno_text(errno));
    return log;
}

std::string past_the_end(std::size_t position, std::size_t lines) {
    return "log_position " + std::to_string(position) + " is past the end of " + kLog +
           ", which has " + std::to_string(lines) + " complete lines";
}

// A snapshot may reflect only lines the log already holds.
void check_position(const Snapshot& s, std::size_t lines) {
    if (s.log_position > lines) fail(kSnapshot + ": cannot write: " + past_the_end(s.log_position, lines));
}

// Whether `p` exists; a path that cannot be looked at is taken to exist, so that reading it reports why.
bool present(const fs::path& p) {
    std::error_code ec;
    const fs::file_status st = fs::status(p, ec);
    return st.type() != fs::file_type::not_found;
}

SaveHeader read_header(const fs::path& dir, bool older_too) {
    try {
        return save_detail::decode_header(save_detail::read_file(dir / kHeader, kHeader), older_too);
    } catch (const FormatError& e) {
        refuse(kHeader + ": " + e.what(), e.why);
    }
}

Snapshot read_snapshot(const fs::path& dir, const std::string& name) {
    try {
        return save_detail::decode_snapshot(save_detail::read_file(dir / name, name));
    } catch (const FormatError& e) {
        refuse(name + ": " + e.what());
    }
}

// Refuses a directory that is not a save in the format this engine writes.
void check_is_save(const fs::path& dir) {
    if (!present(dir / kLog)) save_detail::read_file(dir / kLog, kLog);  // throws, saying why
    read_header(dir, false);
}

// `n + 1` in decimal, for any n, the largest std::size_t included.
std::string plus_one(std::size_t n) {
    std::string digits = std::to_string(n);
    for (auto it = digits.rbegin(); it != digits.rend(); ++it) {
        if (*it != '9') {
            ++*it;
            return digits;
        }
        *it = '0';
    }
    return "1" + digits;
}

template <typename Encode, typename Data>
std::string encode(const std::string& name, Encode&& encoder, const Data& data) {
    try {
        return encoder(data);
    } catch (const FormatError& e) {
        fail(name + ": cannot write: " + e.what());
    }
}

}  // namespace

SaveWriter SaveWriter::create(const fs::path& dir, const SaveHeader& h, const Snapshot& s) {
    return create_with_log(dir, h, {}, s, s);
}

SaveWriter SaveWriter::create_with_log(const fs::path& dir, const SaveHeader& h,
                                       const std::vector<LogRecord>& records, const Snapshot& s,
                                       const Snapshot& start) {
    SaveWriter w;
    w.lines_ = records.size();
    w.encoder_ = std::make_unique<save_detail::SnapshotEncoder>();

    // Everything that can be refused for its content is refused before anything is written.
    check_position(s, w.lines_);
    const std::string header_text = encode(kHeader, save_detail::encode_header, h);
    const auto encode_snapshot = [&w](const Snapshot& x) { return w.encoder_->encode(x); };
    const std::string snapshot_text = encode(kSnapshot, encode_snapshot, s);
    const std::string start_text = encode(kSnapshotStart, encode_snapshot, start);
    std::string log_text;
    for (const LogRecord& r : records) log_text += encode(kLog, save_detail::encode_record, r);

    std::error_code ec;
    const fs::file_status st = fs::status(dir, ec);
    if (st.type() == fs::file_type::not_found) {
        fs::create_directories(dir, ec);
        if (ec) fail("cannot create the save directory " + path_text(dir) + ": " + ec.message());
    } else if (ec) {
        fail("cannot create a save in " + path_text(dir) + ": " + ec.message());
    } else if (!fs::is_directory(st)) {
        fail("cannot create a save in " + path_text(dir) + ": it exists and is not a directory");
    } else {
        const bool empty = fs::is_empty(dir, ec);
        if (ec) fail("cannot create a save in " + path_text(dir) + ": " + ec.message());
        if (!empty) fail("cannot create a save in " + path_text(dir) + ": the directory is not empty");
    }

    w.lock_ = SaveLock::take(dir);
    write_replacing(dir, kSnapshotStart, start_text);
    write_replacing(dir, kSnapshot, snapshot_text);
    save_detail::write_file(dir / kLog, log_text, kLog);
    w.log_ = open_log(dir);
    // Last, so that a directory with a header is a whole save.
    write_replacing(dir, kHeader, header_text);
    w.dir_ = dir;
    return w;
}

SaveWriter SaveWriter::open(const fs::path& dir) {
    // Before the lock is taken, so that a directory that is refused gets no lock file.
    check_is_save(dir);
    return open(dir, SaveLock::take(dir));
}

SaveWriter SaveWriter::open(const fs::path& dir, SaveLock lock) {
    if (!lock.held()) fail("the save in " + path_text(dir) + " cannot be opened for writing without its lock");
    check_is_save(dir);
    const fs::path log = dir / kLog;
    const save_detail::LineCount count = save_detail::count_lines(log, kLog);
    if (count.complete_bytes < count.bytes) {
        // A crash mid-append left a line without its '\n'. Cut it off, so that the next record
        // starts on a fresh line.
        std::error_code ec;
        fs::resize_file(log, count.complete_bytes, ec);
        if (ec) {
            fail(kLog + ": cannot cut the incomplete last line of " + path_text(log) + ": " +
                 ec.message());
        }
    }
    SaveWriter w;
    w.lock_ = std::move(lock);
    w.log_ = open_log(dir);
    w.dir_ = dir;
    w.lines_ = count.lines;
    w.encoder_ = std::make_unique<save_detail::SnapshotEncoder>();
    return w;
}

void SaveWriter::append(const LogRecord& r) {
    if (!log_) fail(kLog + ": the save is not open for writing");
    std::string line = encode(kLog, save_detail::encode_record, r);
    if (holding_) {
        held_.push_back(std::move(line));
        return;
    }
    write_line(line);
}

void SaveWriter::write_line(const std::string& line) {
    int e = 0;
    if (std::fwrite(line.data(), 1, line.size(), log_) != line.size()) e = errno;
    if (std::fflush(log_) != 0 && e == 0) e = errno;
    if (e != 0) {
        // Part of the line may have reached the file. Writing on after it would join two records,
        // so the writer closes; SaveWriter::open cuts the partial line off.
        std::fclose(log_);
        log_ = nullptr;
        fail(kLog + ": cannot write to " + path_text(dir_ / kLog) + ": " +
             save_detail::errno_text(e) + "; the save must be opened again");
    }
    ++lines_;
}

std::string SaveWriter::snapshot_text(const Snapshot& s) {
    if (dir_.empty()) fail(kSnapshot + ": the save is not open for writing");
    if (holding_) fail(kSnapshot + ": lines are held");
    check_position(s, lines_);
    return encode(kSnapshot, [this](const Snapshot& x) { return encoder_->encode(x); }, s);
}

void SaveWriter::write_snapshot(const Snapshot& s) {
    write_replacing(dir_, kSnapshot, snapshot_text(s), kSnapshotBefore);
}

void SaveWriter::replace_snapshot(const Snapshot& s) {
    write_replacing(dir_, kSnapshot, snapshot_text(s));
}

std::size_t SaveWriter::log_lines() const {
    return lines_;
}

void SaveWriter::hold() {
    if (holding_) fail(kLog + ": lines are already held");
    holding_ = true;
}

void SaveWriter::release() {
    // The lines are taken first, so that a line that cannot be written ends the holding with the
    // rest unwritten, as append() ends the writer.
    std::vector<std::string> lines = std::exchange(held_, {});
    holding_ = false;
    for (const std::string& line : lines) {
        if (!log_) fail(kLog + ": the save is not open for writing");
        write_line(line);
    }
}

void SaveWriter::drop() {
    held_.clear();
    holding_ = false;
}

bool SaveWriter::holding() const {
    return holding_;
}

SaveWriter::SaveWriter(SaveWriter&& other) noexcept
    : lock_(std::move(other.lock_)),
      dir_(std::move(other.dir_)),
      log_(std::exchange(other.log_, nullptr)),
      lines_(std::exchange(other.lines_, 0)),
      holding_(std::exchange(other.holding_, false)),
      held_(std::exchange(other.held_, {})),
      encoder_(std::move(other.encoder_)) {
    other.dir_.clear();
}

SaveWriter& SaveWriter::operator=(SaveWriter&& other) noexcept {
    if (this != &other) {
        if (log_) std::fclose(log_);
        lock_ = std::move(other.lock_);
        dir_ = std::move(other.dir_);
        other.dir_.clear();
        log_ = std::exchange(other.log_, nullptr);
        lines_ = std::exchange(other.lines_, 0);
        holding_ = std::exchange(other.holding_, false);
        held_ = std::exchange(other.held_, {});
        encoder_ = std::move(other.encoder_);
    }
    return *this;
}

SaveWriter::~SaveWriter() {
    // Held lines are dropped: they were never written.
    if (log_) std::fclose(log_);
}

namespace {

// One try at reading the save. Another program may be playing it, so the files are read in an order
// that keeps them in step: snapshot_before.json before the snapshot.json that a writer moves there,
// and the log, which only grows, after both.
LoadedSave read_save(const fs::path& dir, bool older_too, bool last_try) {
    LoadedSave out;

    // The header comes first: a save of another format may hold other files.
    out.header = read_header(dir, older_too);

    // Two snapshots from stage six: snapshot.json, and the one before it. With no snapshot.json
    // but a snapshot_before.json, write_snapshot stopped between its two replacements; the log, which
    // is never cut, holds everything since, so snapshot_before.json is read as the snapshot. A
    // program that is playing the save is between the two only for a moment, so that is the last
    // try's to do.
    if (present(dir / kSnapshotBefore)) out.before = read_snapshot(dir, kSnapshotBefore);
    std::string snapshot_name = kSnapshot;
    try {
        out.snapshot = read_snapshot(dir, kSnapshot);
    } catch (const MayPass& e) {
        if (!last_try || !out.before || !e.missing) throw;
        snapshot_name = kSnapshotBefore;
        out.snapshot = std::move(*out.before);
        out.before.reset();
    }
    if (out.before && out.before->log_position > out.snapshot.log_position) {
        throw MayPass(kSnapshotBefore + ": log position " + std::to_string(out.before->log_position) +
                      " is past the snapshot's " + std::to_string(out.snapshot.log_position));
    }
    // The files' starting values came with format 4.
    if (out.header.format >= 4) out.start = read_snapshot(dir, kSnapshotStart);

    const std::string log = save_detail::read_file(dir / kLog, kLog);
    std::size_t start = 0;
    std::size_t line_number = 0;
    for (;;) {
        const std::size_t end = log.find('\n', start);
        if (end == std::string::npos) break;  // nothing left, or an incomplete last line
        ++line_number;
        std::string_view line(log.data() + start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        try {
            out.records.push_back(save_detail::decode_record(line));
        } catch (const FormatError& e) {
            refuse(kLog + " line " + std::to_string(line_number) + ": " + e.what());
        }
        const LogRecord& r = out.records.back();
        if ((r.type == RecordType::Replaced || r.type == RecordType::PutBack) && r.from >= line_number - 1) {
            // The first of those lines is line from + 1, counted from 1; it must come before this one.
            refuse(kLog + " line " + std::to_string(line_number) + ": the " +
                   (r.type == RecordType::Replaced ? "replaced lines" : "lines put back") + " start at line " +
                   plus_one(r.from) + ", which is not before this one");
        }
        start = end + 1;
    }

    if (out.snapshot.log_position > out.records.size()) {
        refuse(snapshot_name + ": " + past_the_end(out.snapshot.log_position, out.records.size()));
    }
    return out;
}

}  // namespace

LoadedSave load_save(const fs::path& dir, bool older_too) {
    for (int tried = 1;; ++tried) {
        try {
            return read_save(dir, older_too, tried == kTries);
        } catch (const MayPass&) {
            if (tried == kTries) throw;
        }
        std::this_thread::sleep_for(kPause);
    }
}

std::vector<bool> undone_lines(const std::vector<LogRecord>& records) {
    std::vector<bool> undone(records.size(), false);
    for (std::size_t i = 0; i < records.size(); ++i) {
        const LogRecord& r = records[i];
        if (r.type != RecordType::Replaced && r.type != RecordType::PutBack) continue;
        for (std::size_t j = r.from; j < i; ++j) undone[j] = true;  // load_save: from < i
    }
    return undone;
}

bool taken_among(const Snapshot& s, const std::vector<bool>& undone) {
    return s.log_position > 0 && s.log_position <= undone.size() && undone[s.log_position - 1];
}

const Snapshot* standing_snapshot(const LoadedSave& save, const std::vector<bool>& undone) {
    if (!taken_among(save.snapshot, undone)) return &save.snapshot;
    if (save.before && !taken_among(*save.before, undone)) return &*save.before;
    return nullptr;
}

}  // namespace engine
