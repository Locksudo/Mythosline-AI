#include "engine/save.hpp"

#include <cerrno>
#include <string_view>
#include <system_error>
#include <utility>

#include "files.hpp"
#include "format.hpp"

namespace engine {

namespace fs = std::filesystem;
using save_detail::FormatError;
using save_detail::path_text;

namespace {

const std::string kHeader = "header.json";
const std::string kSnapshot = "snapshot.json";
const std::string kSnapshotBefore = "snapshot_before.json";  // the snapshot before the latest (stage six)
const std::string kLog = "log.jsonl";

[[noreturn]] void fail(const std::string& message) {
    throw SaveError(message);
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

[[noreturn]] void log_open_failed(const fs::path& dir, const char* verb, int e) {
    fail(kLog + ": cannot " + verb + " " + path_text(dir / kLog) + ": " + save_detail::errno_text(e));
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

Snapshot read_snapshot(const fs::path& dir, const std::string& name) {
    try {
        return save_detail::decode_snapshot(save_detail::read_file(dir / name, name));
    } catch (const FormatError& e) {
        fail(name + ": " + e.what());
    }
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
    // Everything that can be refused for its content is refused before anything is written.
    check_position(s, 0);
    const std::string header_text = encode(kHeader, save_detail::encode_header, h);
    const std::string snapshot_text = encode(kSnapshot, save_detail::encode_snapshot, s);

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

    write_replacing(dir, kHeader, header_text);
    write_replacing(dir, kSnapshot, snapshot_text);

    SaveWriter w;
    w.log_ = save_detail::open_file(dir / kLog, "ab");
    if (!w.log_) log_open_failed(dir, "create", errno);
    w.dir_ = dir;
    w.lines_ = 0;
    return w;
}

SaveWriter SaveWriter::open(const fs::path& dir) {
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
    w.log_ = save_detail::open_file(log, "ab");
    if (!w.log_) log_open_failed(dir, "open", errno);
    w.dir_ = dir;
    w.lines_ = count.lines;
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

void SaveWriter::write_snapshot(const Snapshot& s) {
    if (dir_.empty()) fail(kSnapshot + ": the save is not open for writing");
    if (holding_) fail(kSnapshot + ": lines are held");
    check_position(s, lines_);
    write_replacing(dir_, kSnapshot, encode(kSnapshot, save_detail::encode_snapshot, s), kSnapshotBefore);
}

void SaveWriter::replace_snapshot(const Snapshot& s) {
    if (dir_.empty()) fail(kSnapshot + ": the save is not open for writing");
    if (holding_) fail(kSnapshot + ": lines are held");
    check_position(s, lines_);
    write_replacing(dir_, kSnapshot, encode(kSnapshot, save_detail::encode_snapshot, s));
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
    : dir_(std::move(other.dir_)),
      log_(std::exchange(other.log_, nullptr)),
      lines_(std::exchange(other.lines_, 0)),
      holding_(std::exchange(other.holding_, false)),
      held_(std::exchange(other.held_, {})) {
    other.dir_.clear();
}

SaveWriter& SaveWriter::operator=(SaveWriter&& other) noexcept {
    if (this != &other) {
        if (log_) std::fclose(log_);
        dir_ = std::move(other.dir_);
        other.dir_.clear();
        log_ = std::exchange(other.log_, nullptr);
        lines_ = std::exchange(other.lines_, 0);
        holding_ = std::exchange(other.holding_, false);
        held_ = std::exchange(other.held_, {});
    }
    return *this;
}

SaveWriter::~SaveWriter() {
    // Held lines are dropped: they were never written.
    if (log_) std::fclose(log_);
}

LoadedSave load_save(const fs::path& dir) {
    LoadedSave out;

    // The header comes first: a save of another format may hold other files.
    try {
        out.header = save_detail::decode_header(save_detail::read_file(dir / kHeader, kHeader));
    } catch (const FormatError& e) {
        fail(kHeader + ": " + e.what());
    }

    // Two snapshots from stage six: snapshot.json, and the one before it. With no snapshot.json
    // but a snapshot_before.json, write_snapshot stopped between its two replacements; the log, which
    // is never cut, holds everything since, so snapshot_before.json is read as the snapshot.
    const bool snapshot_missing = !present(dir / kSnapshot) && present(dir / kSnapshotBefore);
    const std::string& snapshot_name = snapshot_missing ? kSnapshotBefore : kSnapshot;
    out.snapshot = read_snapshot(dir, snapshot_name);
    if (!snapshot_missing && present(dir / kSnapshotBefore)) {
        out.before = read_snapshot(dir, kSnapshotBefore);
        if (out.before->log_position > out.snapshot.log_position) {
            fail(kSnapshotBefore + ": log position " + std::to_string(out.before->log_position) +
                 " is past the snapshot's " + std::to_string(out.snapshot.log_position));
        }
    }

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
            fail(kLog + " line " + std::to_string(line_number) + ": " + e.what());
        }
        const LogRecord& r = out.records.back();
        if (r.type == RecordType::Replaced && r.from >= line_number - 1) {
            // The first line replaced is line from + 1, counted from 1; it must come before this one.
            fail(kLog + " line " + std::to_string(line_number) + ": the replaced lines start at line " +
                 plus_one(r.from) + ", which is not before this one");
        }
        start = end + 1;
    }

    if (out.snapshot.log_position > out.records.size()) {
        fail(snapshot_name + ": " + past_the_end(out.snapshot.log_position, out.records.size()));
    }
    return out;
}

}  // namespace engine
