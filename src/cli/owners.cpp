// `mythosline snapshot` and `mythosline owns` (BRIEF-S5-03; design section 18, D-019): how an authoring
// agent shows that it changed only the files it owns. Neither reads version control.
//
// Both list an experience's files with one walk: every ordinary file at any depth, in byte order of
// the whole path, skipping names that start with '.' as the loader does, following links to
// directories and refusing a directory that is the same as one the walk is inside. Each file is
// hashed with fnv1a64 over its bytes exactly as read, so any edit shows, a changed line ending too.
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "engine/game.hpp"
#include "engine/hash.hpp"
#include "engine/loader.hpp"
#include "engine/problem.hpp"

namespace engine::cli {
namespace {

namespace fs = std::filesystem;

// UTF-8 on both platforms, as the loader names files. A name the platform cannot convert becomes
// U+FFFD, as in the loader, instead of throwing.
std::string utf8_of(const fs::path& path) {
    try {
        const std::u8string u8 = path.u8string();
        return std::string(u8.begin(), u8.end());
    } catch (...) {
        return "\xEF\xBF\xBD";
    }
}

// The same, with '/' between names on Windows as elsewhere.
std::string generic_utf8_of(const fs::path& path) {
    try {
        const std::u8string u8 = path.generic_u8string();
        return std::string(u8.begin(), u8.end());
    } catch (...) {
        return "\xEF\xBF\xBD";
    }
}

std::string in_quotes(std::string_view text) {
    return "'" + std::string(text) + "'";
}

// "cannot read '<path>': <reason>"
std::string cannot_read(std::string_view path, std::string_view reason) {
    return "cannot read " + in_quotes(path) + ": " + std::string(reason);
}

// A directory the walk is inside: the one being read and every one above it.
struct OpenDirectory {
    fs::path path;
    std::string relative;  // empty for the root
};

// What the walk found: each file's path from the experience root ('/' separators) and on disk.
// `error` is empty, or the one thing that stopped it, as snapshot prints it after "mythosline: ".
struct Walk {
    std::vector<std::pair<std::string, fs::path>> files;
    std::string error;
};

// Reads one directory, in byte order of names, and walks into each directory in it. Stops at the
// first entry that cannot be read. `shown` is how the directory is named in a message: its path
// from the root, or for the root itself the experience as given.
void walk(const fs::path& dir, const std::string& relative_dir, const std::string& shown,
          std::vector<OpenDirectory>& open, Walk& w) {
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (ec) {
        w.error = cannot_read(shown, ec.message());
        return;
    }
    std::vector<std::pair<std::string, fs::directory_entry>> entries;
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        entries.emplace_back(utf8_of(it->path().filename()), *it);
    }
    if (ec) {
        w.error = cannot_read(shown, ec.message());
        return;
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.first < b.first; });

    open.push_back(OpenDirectory{dir, relative_dir});
    for (const auto& [name, entry] : entries) {
        if (name.empty() || name[0] == '.') continue;
        const std::string relative = relative_dir.empty() ? name : relative_dir + "/" + name;

        std::error_code status_ec;
        const fs::file_status status = entry.status(status_ec);
        if (status_ec) {
            // A link that leads nowhere, or (on Windows) a path longer than the platform allows.
            w.error = cannot_read(relative, status_ec.message());
            return;
        }
        if (fs::is_directory(status)) {
            for (const OpenDirectory& above : open) {
                std::error_code same_ec;
                const bool same = fs::equivalent(entry.path(), above.path, same_ec);
                if (same_ec) {
                    w.error = cannot_read(relative, same_ec.message());
                    return;
                }
                if (same) {
                    w.error = in_quotes(relative) + " links back to a directory above it";
                    return;
                }
            }
            walk(entry.path(), relative, relative, open, w);
            if (!w.error.empty()) return;
        } else if (fs::is_regular_file(status)) {
            w.files.emplace_back(relative, entry.path());
        }
        // Anything else (a socket, a device, a pipe) is not a file an agent writes: skipped.
    }
    open.pop_back();
}

// fnv1a64 over the file's bytes exactly as read, or nullopt with `reason` set.
std::optional<std::uint64_t> hash_file(const fs::path& path, std::string& buffer, std::string& reason) {
    errno = 0;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        const int e = errno;
        reason = e != 0 ? std::generic_category().message(e) : std::string("it cannot be opened");
        return std::nullopt;
    }
    std::uint64_t h = fnv1a64("");
    for (;;) {
        in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize n = in.gcount();
        if (n > 0) h = fnv1a64(std::string_view(buffer.data(), static_cast<std::size_t>(n)), h);
        if (!in) break;
    }
    if (in.bad()) {
        reason = "it cannot be read to the end";
        return std::nullopt;
    }
    return h;
}

// Every file of the experience by its path from the root ('/' separators), with its hash, sorted by
// path in byte order. Returns "" or the one thing that stopped it, as snapshot prints it after
// "mythosline: ".
std::string list_files(const fs::path& root, std::map<std::string, std::uint64_t>& files) {
    const std::string shown = utf8_of(root);
    std::error_code ec;
    const fs::file_status status = fs::status(root, ec);
    if (ec) return cannot_read(shown, ec.message());
    if (!fs::is_directory(status)) return cannot_read(shown, "not a directory");

    Walk w;
    std::vector<OpenDirectory> open;
    walk(root, "", shown, open, w);
    if (!w.error.empty()) return w.error;

    std::string buffer(std::size_t{1} << 16, '\0');
    for (const auto& [relative, path] : w.files) {
        std::string reason;
        const std::optional<std::uint64_t> h = hash_file(path, buffer, reason);
        if (!h) return cannot_read(relative, reason);
        files.emplace(relative, *h);
    }
    return "";
}

// A usage error found once owns has read the experience or the snapshot: one line on standard
// error, nothing on standard output, exit code 2, as main.cpp answers one on the command line.
int owns_usage_error(Output& err, const std::string& reason) {
    err.line("mythosline: " + reason + "; usage: " + kOwnsUsage);
    return 2;
}

bool is_lower_hex(std::string_view text) {
    return std::all_of(text.begin(), text.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

// Reads a snapshot as snapshot writes it into `files`. Returns "" or the reason for a usage error.
std::string read_snapshot(const fs::path& path, const std::string& shown, std::map<std::string, std::string>& files) {
    errno = 0;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        const int e = errno;
        return cannot_read(shown, e != 0 ? std::generic_category().message(e) : std::string("it cannot be opened"));
    }
    std::string line;
    std::size_t number = 0;
    while (std::getline(in, line)) {
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // 16 lower-case hexadecimal digits, one space, and a path of at least one byte.
        if (line.size() < 18 || line[16] != ' ' || !is_lower_hex(std::string_view(line).substr(0, 16))) {
            return "line " + std::to_string(number) + " of " + in_quotes(shown) + " is not a hash and a path";
        }
        files.emplace(line.substr(17), line.substr(0, 16));
    }
    if (in.bad()) return cannot_read(shown, "it cannot be read to the end");
    return "";
}

// A path made absolute and lexically normal, with no separator at its end (but for a root such as
// "/" or "C:\"), so that lexically_relative compares names only. Throws what fs::absolute throws.
fs::path normal_absolute(const fs::path& path) {
    fs::path p = fs::absolute(path).lexically_normal();
    while (!p.has_filename() && p.has_relative_path()) p = p.parent_path();
    return p;
}

// "<n> <one>" or "<n> <many>": "1 path", "3 paths".
std::string counted(std::size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

}  // namespace

int run_snapshot(const std::filesystem::path& experience, Output& out, Output& err) {
    std::map<std::string, std::uint64_t> files;
    const std::string error = list_files(experience, files);
    if (!error.empty()) {
        err.line("mythosline: " + error);
        return 1;
    }
    for (const auto& [path, hash] : files) out.line(to_hex16(hash) + " " + path);
    return 0;
}

int run_owns(const OwnsOptions& opts, Input& in, Output& out, Output& err) {
    // The snapshot first: a mistake in it is a mistake on the command line.
    std::map<std::string, std::string> before;
    if (opts.since) {
        const std::string reason = read_snapshot(*opts.since, opts.since_text, before);
        if (!reason.empty()) return owns_usage_error(err, reason);
    }

    // The owners, from the experience built as validate builds it. Only experience.toml's problems
    // count: the owners table is the whole of what owns needs.
    {
        std::error_code ec;
        const fs::file_status status = fs::status(opts.experience, ec);
        const std::string shown = utf8_of(opts.experience);
        if (ec || !fs::is_directory(status)) {
            err.line("mythosline: " + cannot_read(shown, ec ? ec.message() : std::string("not a directory")));
            return 1;
        }
    }
    const Experience exp = load_experience(opts.experience);
    std::vector<Problem> problems;
    const Game game = build_game(exp, problems);
    bool broken = false;
    for (const Problem& p : problems) {
        if (p.pos.file != "experience.toml") continue;
        out.line(format_problem(p));
        broken = true;
    }
    if (broken) {
        out.line("cannot check ownership: experience.toml has problems");
        return 1;
    }
    const bool known = std::any_of(game.owners.begin(), game.owners.end(),
                                   [&](const auto& entry) { return entry.second == opts.owner; });
    if (!known) return owns_usage_error(err, "no owner " + in_quotes(opts.owner) + " in the owners table");

    // The changed paths, from the experience's root, with no duplicate, in byte order.
    std::set<std::string> changed;
    std::set<std::string> skipped;  // paths outside the experience, each counted once
    if (opts.since) {
        std::map<std::string, std::uint64_t> now;
        const std::string error = list_files(opts.experience, now);
        if (!error.empty()) {
            err.line("mythosline: " + error);
            return 1;
        }
        for (const auto& [path, hash] : now) {
            const auto was = before.find(path);
            if (was == before.end() || was->second != to_hex16(hash)) changed.insert(path);
        }
        for (const auto& [path, hash] : before) {
            if (now.find(path) == now.end()) changed.insert(path);
        }
    } else {
        const fs::path root = normal_absolute(opts.experience);
        std::string line;
        while (in.read_line(line)) {
            if (line.find_first_not_of(" \t") == std::string::npos) continue;  // a blank line
            fs::path absolute;
            try {
                absolute = normal_absolute(fs::path(std::u8string(line.begin(), line.end())));
            } catch (const std::exception&) {
                // Not a path on this platform (on Windows, bytes that are not UTF-8), so it names no
                // file in the experience, whose every name is listed in UTF-8.
                skipped.insert(std::string(1, '\0') + line);
                continue;
            }
            const fs::path relative = absolute.lexically_relative(root);
            if (relative.empty() || relative == "." || *relative.begin() == "..") {
                skipped.insert(generic_utf8_of(absolute));
                continue;
            }
            changed.insert(generic_utf8_of(relative));
        }
    }

    std::size_t outside = 0;
    for (const std::string& path : changed) {
        const std::string* owner = owner_of(game, path);
        if (owner != nullptr && *owner == opts.owner) continue;
        out.line(path + ": owned by " + (owner != nullptr ? *owner : std::string("no one")) + ", not " + opts.owner);
        ++outside;
    }
    if (!skipped.empty()) out.line(counted(skipped.size(), "path", "paths") + " outside the experience skipped");
    const std::string part = " outside " + opts.owner + "'s part";
    out.line(outside == 0 ? "no paths" + part : counted(outside, "path", "paths") + part);
    return outside == 0 ? 0 : 1;
}

}  // namespace engine::cli
