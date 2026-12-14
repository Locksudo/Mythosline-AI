// lint.toml (BRIEF-S5-07; design section 18, D-060): the one file besides experience.toml allowed
// at the top level of an experience, read as a document with the role Lint, no kind and no ID; any
// other .toml file there is still a problem, with the message that now names both; and the rule
// file is not part of the content hash, as test cases are not, so editing it never stops a save
// being continued. Experiences are written at run time under the build tree (LOADER_SCRATCH_DIR).
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include "check.hpp"
#include "engine/loader.hpp"

#ifndef LOADER_SCRATCH_DIR
#error "LOADER_SCRATCH_DIR must name a writable directory in the build tree"
#endif

namespace {

namespace fs = std::filesystem;
using engine::Document;
using engine::Experience;
using engine::FileRole;
using engine::PathInfo;
using engine::Problem;
using engine::classify_path;
using engine::format_problem;
using engine::load_experience;

const std::string top =
    "files at the top level must be experience.toml or lint.toml; put content in a domain directory";

const char* const rule_file =
    "[[rule]]\n"
    "files = \"scenes/*.toml\"\n"
    "require = [\"title\"]\n";

fs::path scratch(const std::string& name) {
    const fs::path dir = fs::path(LOADER_SCRATCH_DIR) / "lint" / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

void write_file(const fs::path& path, std::string_view bytes) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    CHECK(static_cast<bool>(out));
}

// A small experience with no problem, and no lint.toml.
fs::path small_experience(const std::string& name) {
    const fs::path dir = scratch(name);
    write_file(dir / "experience.toml", "name = \"Lint\"\n");
    write_file(dir / "scenes/start.toml", "title = \"Start\"\n");
    return dir;
}

std::vector<std::string> formatted(const std::vector<Problem>& problems) {
    std::vector<std::string> out;
    for (const Problem& p : problems) out.push_back(format_problem(p));
    return out;
}

void expect_problems(const Experience& exp, const std::vector<std::string>& expected) {
    const std::vector<std::string> got = formatted(exp.problems);
    CHECK(got == expected);
    if (got != expected) {
        for (const std::string& line : got) std::cerr << "    got: " << line << '\n';
    }
}

std::string where(const engine::SourcePos& p) {
    return p.file + ':' + std::to_string(p.line) + ':' + std::to_string(p.column);
}

const Document* document_at(const Experience& exp, std::string_view path) {
    for (const Document& doc : exp.documents) {
        if (doc.path == path) return &doc;
    }
    return nullptr;
}

void test_classify() {
    const PathInfo lint = classify_path("lint.toml");
    CHECK_EQ(lint.error, std::string());
    CHECK(lint.role == FileRole::Lint);
    CHECK_EQ(lint.kind, std::string());
    CHECK_EQ(lint.id, std::string());

    // Any other .toml file at the top level gets the new message; a lint.toml deeper down is an
    // ordinary entity, and one under tests/ a test case.
    for (const char* path : {"notes.toml", "Lint.toml", "lint_rules.toml", "experience_lint.toml"}) {
        const PathInfo info = classify_path(path);
        CHECK_EQ(info.error, top);
    }
    const PathInfo deeper = classify_path("scenes/lint.toml");
    CHECK_EQ(deeper.error, std::string());
    CHECK(deeper.role == FileRole::Entity);
    CHECK_EQ(deeper.id, std::string("scene.lint"));
    CHECK(classify_path("scenes/tests/lint.toml").role == FileRole::TestCase);
}

void test_loaded() {
    const fs::path dir = small_experience("loaded");
    write_file(dir / "lint.toml", rule_file);
    write_file(dir / "notes.toml", "x = 1\n");
    const Experience exp = load_experience(dir);
    expect_problems(exp, {"notes.toml:1:1: " + top});

    const Document* lint = document_at(exp, "lint.toml");
    CHECK(lint != nullptr);
    if (lint == nullptr) return;
    CHECK(lint->role == FileRole::Lint);
    CHECK_EQ(lint->kind, std::string());
    CHECK_EQ(lint->id, std::string());
    CHECK(lint->root.find("rule") != nullptr);
    // It has no ID, so no entity is found by it.
    CHECK(exp.find("lint") == nullptr);
    CHECK(document_at(exp, "notes.toml") == nullptr);  // a file that breaks a path rule is not stored

    // A syntax error in it is reported at its place, as in any file.
    fs::remove(dir / "notes.toml");
    write_file(dir / "lint.toml", "[[rule]]\nfiles = \n");
    const Experience broken = load_experience(dir);
    CHECK_EQ(broken.problems.size(), std::size_t{1});
    if (broken.problems.size() == 1) CHECK_EQ(where(broken.problems[0].pos), std::string("lint.toml:2:9"));
}

void test_content_hash() {
    const fs::path dir = small_experience("hash");
    const std::string without = load_experience(dir).content_hash;

    write_file(dir / "lint.toml", rule_file);
    const Experience with = load_experience(dir);
    expect_problems(with, {});
    CHECK_EQ(with.content_hash, without);

    write_file(dir / "lint.toml",
               "[[rule]]\n"
               "files = \"characters/*.toml\"\n"
               "max_length = { concept = 120 }\n"
               "message = \"A concept is one line.\"\n");
    const Experience other = load_experience(dir);
    expect_problems(other, {});
    CHECK_EQ(other.content_hash, without);

    // The hash still covers everything else: a change to a scene changes it.
    write_file(dir / "scenes/start.toml", "title = \"The start\"\n");
    CHECK(load_experience(dir).content_hash != without);
}

}  // namespace

int main() {
    test_classify();
    test_loaded();
    test_content_hash();
    return test_result();
}
