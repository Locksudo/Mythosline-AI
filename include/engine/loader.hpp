// include/engine/loader.hpp
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "engine/doc.hpp"

namespace engine {

// Reads every file under `root`. Problems in the experience never throw; they are returned in
// Experience::problems. Throws std::runtime_error only if `root` is not a readable directory.
// The content hash covers every file read except test cases and lint.toml, which change nothing
// in play.
Experience load_experience(const std::filesystem::path& root);

// Parses TOML text as if it were the file `file` (a relative path used in positions).
// Parse problems are appended to `problems`. Used by the loader and by other parts' tests.
NodeTable parse_toml(std::string_view text, std::string_view file, std::vector<Problem>& problems);

// The path rules on their own, for tests. `relative_path` uses '/' separators.
struct PathInfo {
    FileRole role = FileRole::Entity;
    std::string kind;   // entities only
    std::string id;     // entities only
    std::string error;  // non-empty if the path breaks a rule; the other fields are then unspecified
};
PathInfo classify_path(std::string_view relative_path);

}  // namespace engine
