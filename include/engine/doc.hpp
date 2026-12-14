// include/engine/doc.hpp
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "engine/problem.hpp"

namespace engine {

// A TOML value as read from a file, with where it came from. toml++ types never leave the loader.
struct Node;

struct NodeArray {
    std::vector<Node> items;
};

struct NodeTable {
    std::vector<std::string> keys;  // in the order they appear in the file
    std::vector<Node> values;       // values[i] belongs to keys[i]
    const Node* find(std::string_view key) const;  // nullptr if absent
};

struct Node {
    std::variant<std::int64_t, double, bool, std::string, NodeArray, NodeTable> data;
    SourcePos pos;      // position of the value
    SourcePos key_pos;  // position of the key that names it; equal to pos for array elements
};

enum class FileRole {
    Experience,  // experience.toml at the root
    Entity,      // one entity; has an ID
    TestCase,    // any .toml file under a directory named "tests"
    Lint         // lint.toml at the root: the experience's rule file (design section 18); no kind or ID
};

struct Document {
    std::string path;   // relative to the root, '/' separators
    FileRole role = FileRole::Entity;
    std::string kind;   // "scene" for entities, empty otherwise
    std::string id;     // "scene.elysium_gate" for entities, empty otherwise
    NodeTable root;
};

struct Experience {
    std::filesystem::path root;
    std::vector<Document> documents;             // sorted by path (byte order)
    std::map<std::string, std::string> scripts;  // relative path of each .lua file -> its text
    std::string content_hash;                    // 16 lower-case hex digits; not of test cases or lint.toml
    std::vector<Problem> problems;               // problems found while reading; sorted
    const Document* find(std::string_view id) const;  // entity by ID, nullptr if none
};

}  // namespace engine
