// load_experience: reads an experience directory into Documents, scripts and a content hash.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

#include "engine/hash.hpp"
#include "engine/loader.hpp"
#include "path_rules.hpp"

namespace engine {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view toml_extension = ".toml";
constexpr std::string_view lua_extension = ".lua";

// A .toml or .lua file found by the walk.
struct FoundFile {
    std::string relative;  // '/' separators
    fs::path path;
};

// UTF-8 on both platforms. A name the platform cannot convert becomes U+FFFD, which then fails
// the naming rule and is reported, instead of throwing.
std::string utf8_name(const fs::path& name) {
    try {
        const std::u8string u8 = name.u8string();
        return std::string(u8.begin(), u8.end());
    } catch (...) {
        return "\xEF\xBF\xBD";
    }
}

Problem problem_at_file(const std::string& relative, std::string message) {
    return Problem{SourcePos{relative, 1, 1}, std::move(message)};
}

// A directory the walk is inside: the one being read and every one above it.
struct OpenDirectory {
    fs::path path;
    std::string relative;  // empty for the root
};

// Visits entries sorted by name (byte order), skips names starting with '.', and keeps only .toml
// and .lua files. Links to directories are followed on both platforms: libstdc++ on Windows reports
// a junction as a plain directory (is_symlink() is false), so refusing links could not behave the
// same on both. A directory that is the same directory as one the walk is inside (a link cycle) is
// reported and not entered; fs::equivalent compares file identities on both platforms.
void walk(const fs::path& dir, const std::string& relative_dir, std::vector<OpenDirectory>& open,
          std::vector<FoundFile>& found, std::vector<Problem>& problems) {
    std::error_code ec;
    fs::directory_iterator it(dir, ec);
    if (ec) {
        problems.push_back(problem_at_file(relative_dir, "cannot read this directory"));
        return;
    }
    open.push_back(OpenDirectory{dir, relative_dir});

    std::vector<std::pair<std::string, fs::directory_entry>> entries;
    for (; it != fs::directory_iterator(); it.increment(ec)) {
        entries.emplace_back(utf8_name(it->path().filename()), *it);
    }
    if (ec) problems.push_back(problem_at_file(relative_dir, "cannot read this directory"));
    std::sort(entries.begin(), entries.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    for (const auto& [name, entry] : entries) {
        if (name.empty() || name[0] == '.') continue;
        const std::string relative = relative_dir.empty() ? name : relative_dir + "/" + name;

        std::error_code status_ec;
        const fs::file_status status = entry.status(status_ec);
        if (status_ec) {
            // A link that leads nowhere, or (on Windows) a path longer than the platform allows.
            problems.push_back(problem_at_file(relative, "cannot read this file or directory"));
            continue;
        }
        if (fs::is_directory(status)) {
            const OpenDirectory* same = nullptr;
            bool unknown = false;
            for (const OpenDirectory& above : open) {
                std::error_code same_ec;
                if (fs::equivalent(entry.path(), above.path, same_ec)) same = &above;
                if (same_ec) unknown = true;
                if (same || unknown) break;
            }
            if (unknown) {
                problems.push_back(problem_at_file(relative, "cannot read this directory"));
            } else if (same) {
                const std::string target =
                    same->relative.empty() ? "the experience root" : "'" + same->relative + "'";
                problems.push_back(problem_at_file(
                    relative, "this directory leads back to " + target + ", which contains it, so it is not read"));
            } else {
                walk(entry.path(), relative, open, found, problems);
            }
        } else if (fs::is_regular_file(status)) {
            if (std::string_view(name).ends_with(toml_extension) ||
                std::string_view(name).ends_with(lua_extension)) {
                found.push_back(FoundFile{relative, entry.path()});
            }
        }
    }
    open.pop_back();
}

std::optional<std::string> read_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad()) return std::nullopt;
    return bytes;
}

std::string crlf_to_lf(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') continue;
        out.push_back(text[i]);
    }
    return out;
}

std::string_view strip_bom(std::string_view text) {
    constexpr std::string_view bom = "\xEF\xBB\xBF";
    if (text.starts_with(bom)) text.remove_prefix(bom.size());
    return text;
}

std::string_view parent_directory(std::string_view relative) {
    const std::size_t slash = relative.rfind('/');
    return slash == std::string_view::npos ? std::string_view{} : relative.substr(0, slash);
}

// One directory per kind. Documents are sorted by path, so the first document met from a
// directory is that directory's first file.
void check_kind_directories(const std::vector<Document>& documents, std::vector<Problem>& problems) {
    std::map<std::string, std::string> first_directory;  // kind -> directory
    std::map<std::string, bool> reported;                // directory -> already reported
    for (const Document& doc : documents) {
        if (doc.role != FileRole::Entity) continue;
        const std::string directory(parent_directory(doc.path));
        const auto [it, inserted] = first_directory.emplace(doc.kind, directory);
        if (inserted || it->second == directory) continue;
        if (reported[directory]) continue;
        reported[directory] = true;
        problems.push_back(problem_at_file(
            doc.path, "kind '" + doc.kind + "' already comes from directory '" + it->second +
                          "'; each kind of entity must live in one directory"));
    }
}

// Entity files other than schemas and actions hold scalars and arrays of scalars only.
void check_flat(const Document& doc, std::vector<Problem>& problems) {
    if (doc.role != FileRole::Entity || doc.kind == "schema" || doc.kind == "action") return;
    for (std::size_t i = 0; i < doc.root.keys.size() && i < doc.root.values.size(); ++i) {
        const Node& value = doc.root.values[i];
        const std::string& key = doc.root.keys[i];
        bool table = std::holds_alternative<NodeTable>(value.data);
        bool nested_array = false;
        if (const auto* array = std::get_if<NodeArray>(&value.data)) {
            for (const Node& item : array->items) {
                if (std::holds_alternative<NodeTable>(item.data)) table = true;
                if (std::holds_alternative<NodeArray>(item.data)) nested_array = true;
            }
        }
        if (table) {
            problems.push_back(Problem{
                value.key_pos, "entity files must be flat: '" + key +
                                   "' is a table; to name a value with a dot, quote the key, as in "
                                   "\"attribute.charisma\" = 3"});
        } else if (nested_array) {
            problems.push_back(
                Problem{value.key_pos, "entity files must be flat: '" + key + "' is an array of arrays"});
        }
    }
}

}  // namespace

Experience load_experience(const std::filesystem::path& root) {
    std::error_code ec;
    if (!fs::is_directory(root, ec) || ec) {
        throw std::runtime_error("'" + utf8_name(root) + "' is not a readable directory");
    }
    {
        fs::directory_iterator probe(root, ec);
        if (ec) throw std::runtime_error("'" + utf8_name(root) + "' is not a readable directory");
    }

    Experience exp;
    exp.root = root;

    std::vector<FoundFile> found;
    std::vector<OpenDirectory> open;
    walk(root, "", open, found, exp.problems);
    // The walk is sorted name by name; sort again by whole path so every list below is in byte order.
    std::sort(found.begin(), found.end(),
              [](const FoundFile& a, const FoundFile& b) { return a.relative < b.relative; });

    std::uint64_t hash = fnv1a64("");
    bool has_experience_file = false;

    for (const FoundFile& file : found) {
        const bool is_toml = std::string_view(file.relative).ends_with(toml_extension);
        if (file.relative == "experience.toml") has_experience_file = true;

        const std::optional<std::string> bytes = read_bytes(file.path);
        if (!bytes) {
            exp.problems.push_back(problem_at_file(file.relative, "cannot read this file"));
            continue;
        }
        const std::string text = crlf_to_lf(is_toml ? strip_bom(*bytes) : std::string_view(*bytes));

        // Test cases and the rule file change nothing in play, so editing them never stops a save
        // being continued (design sections 9 and 18).
        if (!loader_detail::is_under_tests(file.relative) && file.relative != "lint.toml") {
            hash = fnv1a64(file.relative, hash);
            hash = fnv1a64(std::string_view("\0", 1), hash);
            hash = fnv1a64(text, hash);
            hash = fnv1a64(std::string_view("\0", 1), hash);
        }

        if (is_toml) {
            PathInfo info = classify_path(file.relative);
            if (!info.error.empty()) {
                exp.problems.push_back(problem_at_file(file.relative, std::move(info.error)));
                continue;
            }
            Document doc;
            doc.path = file.relative;
            doc.role = info.role;
            doc.kind = std::move(info.kind);
            doc.id = std::move(info.id);
            doc.root = parse_toml(text, file.relative, exp.problems);
            check_flat(doc, exp.problems);
            exp.documents.push_back(std::move(doc));
        } else {
            if (const std::optional<std::string> bad = loader_detail::first_bad_name(file.relative, lua_extension)) {
                exp.problems.push_back(problem_at_file(file.relative, loader_detail::bad_name_message(*bad)));
                continue;
            }
            exp.scripts.emplace(file.relative, text);
        }
    }

    if (!has_experience_file) {
        exp.problems.push_back(problem_at_file("experience.toml", "missing experience.toml"));
    }
    check_kind_directories(exp.documents, exp.problems);

    exp.content_hash = to_hex16(hash);
    sort_problems(exp.problems);
    return exp;
}

}  // namespace engine
