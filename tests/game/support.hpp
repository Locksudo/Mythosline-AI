// Helpers shared by the game builder's tests.
#pragma once
#include <cstddef>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "engine/problem.hpp"

namespace game_test {

// Files of an experience by relative path ('/' separators). std::map iterates in byte order, the
// order load_experience sorts documents in.
using Files = std::map<std::string, std::string>;

// The experience load_experience would read from `files`, built in memory: each .toml file is
// classified and parsed with the loader's own classify_path and parse_toml, and each .lua file
// becomes a script. Only the loader's whole-directory checks (one directory per kind, flat entity
// files, a missing experience.toml) are left out; tests of those use fixture directories.
inline engine::Experience make_experience(const Files& files) {
    engine::Experience exp;
    for (const auto& [path, text] : files) {
        if (std::string_view(path).ends_with(".lua")) {
            exp.scripts.emplace(path, text);
            continue;
        }
        engine::PathInfo info = engine::classify_path(path);
        if (!info.error.empty()) {
            exp.problems.push_back(engine::Problem{engine::SourcePos{path, 1, 1}, info.error});
            continue;
        }
        engine::Document doc;
        doc.path = path;
        doc.role = info.role;
        doc.kind = info.kind;
        doc.id = info.id;
        doc.root = engine::parse_toml(text, path, exp.problems);
        exp.documents.push_back(std::move(doc));
    }
    exp.content_hash = "0123456789abcdef";
    engine::sort_problems(exp.problems);
    return exp;
}

inline std::vector<std::string> formatted(const std::vector<engine::Problem>& problems) {
    std::vector<std::string> out;
    for (const engine::Problem& p : problems) out.push_back(engine::format_problem(p));
    return out;
}

// Checks that `problems`, formatted, are exactly `expected`, and prints both lists if not.
inline void expect_problems(const std::vector<engine::Problem>& problems,
                            const std::vector<std::string>& expected, const char* test) {
    const std::vector<std::string> got = formatted(problems);
    CHECK(got == expected);
    if (got != expected) {
        std::cerr << "  in " << test << '\n';
        for (const std::string& line : expected) std::cerr << "    expected: " << line << '\n';
        for (const std::string& line : got) std::cerr << "    got:      " << line << '\n';
    }
}

// Notes as "<file>:<line>:<column>: depends on <file>".
inline std::vector<std::string> formatted_notes(const std::vector<engine::Note>& notes) {
    std::vector<std::string> out;
    for (const engine::Note& n : notes) {
        out.push_back(n.pos.file + ':' + std::to_string(n.pos.line) + ':' + std::to_string(n.pos.column) +
                      ": depends on " + n.depends_on);
    }
    return out;
}

// Checks that `notes`, formatted by formatted_notes, are exactly `expected`, and prints both lists if not.
inline void expect_notes(const std::vector<engine::Note>& notes, const std::vector<std::string>& expected,
                         const char* test) {
    const std::vector<std::string> got = formatted_notes(notes);
    CHECK(got == expected);
    if (got != expected) {
        std::cerr << "  in " << test << " (notes)\n";
        for (const std::string& line : expected) std::cerr << "    expected: " << line << '\n';
        for (const std::string& line : got) std::cerr << "    got:      " << line << '\n';
    }
}

}  // namespace game_test
