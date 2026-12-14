// The path rules: a file's role, kind and ID come from where it sits in the experience.
#include "path_rules.hpp"

#include <cstddef>
#include <vector>

#include "engine/loader.hpp"

namespace engine {
namespace loader_detail {
namespace {

constexpr std::string_view toml_extension = ".toml";

std::vector<std::string_view> split_path(std::string_view path) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t slash = path.find('/', start);
        if (slash == std::string_view::npos) {
            parts.push_back(path.substr(start));
            return parts;
        }
        parts.push_back(path.substr(start, slash - start));
        start = slash + 1;
    }
}

}  // namespace

bool is_valid_name(std::string_view name) {
    if (name.empty() || name[0] < 'a' || name[0] > 'z') return false;
    for (char c : name) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

std::string bad_name_message(std::string_view name) {
    return "names must use lower-case letters, digits and underscores, starting with a letter: '" +
           std::string(name) + "'";
}

bool is_under_tests(std::string_view relative_path) {
    const std::vector<std::string_view> parts = split_path(relative_path);
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        if (parts[i] == "tests") return true;
    }
    return false;
}

std::optional<std::string> first_bad_name(std::string_view relative_path, std::string_view extension) {
    const std::vector<std::string_view> parts = split_path(relative_path);
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        if (!is_valid_name(parts[i])) return std::string(parts[i]);
    }
    std::string_view stem = parts.back();
    if (stem.ends_with(extension)) stem.remove_suffix(extension.size());
    if (!is_valid_name(stem)) return std::string(stem);
    return std::nullopt;
}

}  // namespace loader_detail

PathInfo classify_path(std::string_view relative_path) {
    using namespace loader_detail;
    PathInfo info;

    if (!relative_path.ends_with(toml_extension)) {
        info.error = "'" + std::string(relative_path) + "' is not a .toml file";
        return info;
    }

    const std::vector<std::string_view> parts = split_path(relative_path);

    // Rules 1 and 2: the top level holds experience.toml and, if the experience has one, its rule
    // file lint.toml (design section 18, D-060), and no other .toml file.
    if (parts.size() == 1) {
        if (relative_path == "experience.toml") {
            info.role = FileRole::Experience;
        } else if (relative_path == "lint.toml") {
            info.role = FileRole::Lint;
        } else {
            info.error =
                "files at the top level must be experience.toml or lint.toml; put content in a domain directory";
        }
        return info;
    }

    // Rule 5: every directory and the file name.
    if (const std::optional<std::string> bad = first_bad_name(relative_path, toml_extension)) {
        info.error = bad_name_message(*bad);
        return info;
    }

    // Rule 3: anything under a directory named "tests" is a test case.
    if (is_under_tests(relative_path)) {
        info.role = FileRole::TestCase;
        return info;
    }

    // Rule 4: the kind is the containing directory, with one trailing 's' removed.
    std::string kind(parts[parts.size() - 2]);
    if (kind.size() > 1 && kind.back() == 's') kind.pop_back();

    // Rule 6.
    if (kind == "engine") {
        info.error = "the kind 'engine' is reserved for the engine";
        return info;
    }

    std::string_view stem = parts.back();
    stem.remove_suffix(toml_extension.size());
    info.role = FileRole::Entity;
    info.id = kind + "." + std::string(stem);
    info.kind = std::move(kind);
    return info;
}

}  // namespace engine
