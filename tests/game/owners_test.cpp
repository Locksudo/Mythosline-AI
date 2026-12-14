// The owners table (BRIEF-S5-03; design section 18, D-019): a key may name any entry at the top
// level of an experience, a directory or a file, experience.toml included, and a key naming
// nothing there is a problem; owner_of gives the owner of a path by its first name. Experiences
// are built in memory and on disk, under this test's own folder of the build tree.
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "check.hpp"
#include "engine/game.hpp"
#include "engine/loader.hpp"
#include "support.hpp"

#ifndef GAME_TEST_TMP
#error "GAME_TEST_TMP must name the build-tree folder for this test's temporary directories"
#endif

namespace {

namespace fs = std::filesystem;
using namespace engine;
using game_test::expect_problems;
using game_test::Files;
using game_test::make_experience;

const char* const experience_head =
    "name = \"Owned\"\n"                         // 1
    "start = \"scene.gate\"\n"                   // 2
    "storyteller = \"You are the Storyteller.\"\n"  // 3
    "players = [\"character.marcus\"]\n"         // 4
    "\n"                                         // 5
    "[owners]\n";                                // 6; the owners from line 7

// A small good experience whose owners table is `owners`, written from line 7 of experience.toml.
Files base(const std::string& owners) {
    Files f;
    f["experience.toml"] = std::string(experience_head) + owners;
    f["rules/schema/character.toml"] =
        "[values.name]\n"
        "kind = \"text\"\n";
    f["rules/schema/scene.toml"] =
        "[values.title]\n"
        "kind = \"text\"\n";
    f["characters/marcus.toml"] = "name = \"Marcus\"\n";
    f["scenes/gate.toml"] = "title = \"The gate\"\n";
    return f;
}

// Writes `files` under a fresh directory `name` of this test's folder, and returns it.
fs::path write_on_disk(const std::string& name, const Files& files) {
    const fs::path root = fs::path(u8"" GAME_TEST_TMP) / name;
    std::error_code ec;
    fs::remove_all(root, ec);
    for (const auto& [path, text] : files) {
        const fs::path file = root / fs::path(path);
        fs::create_directories(file.parent_path());
        std::ofstream out(file, std::ios::binary);
        out << text;
    }
    return root;
}

Game build(const Experience& exp, const std::vector<std::string>& expected, const char* test) {
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    expect_problems(problems, expected, test);
    return game;
}

std::string owner_or_none(const Game& game, std::string_view path) {
    const std::string* owner = owner_of(game, path);
    return owner == nullptr ? std::string("(none)") : *owner;
}

// In memory, the entries at the top level are the first names of the paths the loader read: a
// directory, experience.toml itself, and a script at the top level are all there to own.
void test_in_memory_accepted() {
    Files files = base(
        "\"experience.toml\" = \"lead-agent\"\n"
        "\"tools.lua\" = \"lead-agent\"\n"
        "rules = \"rules-agent\"\n"
        "scenes = \"scenes-agent\"\n"
        "characters = \"characters-agent\"\n");
    files["tools.lua"] = "return {}\n";
    const Game game = build(make_experience(files), {}, "in_memory_accepted");
    CHECK_EQ(game.owners.size(), std::size_t{5});
    CHECK_EQ(owner_or_none(game, "experience.toml"), "lead-agent");
    CHECK_EQ(owner_or_none(game, "tools.lua"), "lead-agent");
    CHECK_EQ(owner_or_none(game, "rules/schema/scene.toml"), "rules-agent");
}

// A key naming nothing, one with a '/', and one starting with '.' each name no entry at the top
// level, even where a path the loader read starts with it.
void test_in_memory_refused() {
    Files files = base(
        "lore = \"lore-agent\"\n"                    // 7
        "\"rules/schema\" = \"rules-agent\"\n"       // 8
        "\".hidden\" = \"lead-agent\"\n"             // 9
        "\"README.md\" = \"lead-agent\"\n");         // 10: in memory only files the loader read count
    files[".hidden/notes.lua"] = "return {}\n";
    build(make_experience(files),
          {"experience.toml:7:1: nothing named 'lore' at the top level to own",
           "experience.toml:8:1: nothing named 'rules/schema' at the top level to own",
           "experience.toml:9:1: nothing named '.hidden' at the top level to own",
           "experience.toml:10:1: nothing named 'README.md' at the top level to own"},
          "in_memory_refused");
}

// On disk, every entry at the top level counts, whatever it holds and whether or not the loader
// reads it: a README.md, a directory with no .toml or .lua file, and experience.toml.
void test_on_disk_accepted() {
    Files files = base(
        "\"experience.toml\" = \"lead-agent\"\n"
        "\"README.md\" = \"lead-agent\"\n"
        "art = \"art-agent\"\n"
        "rules = \"rules-agent\"\n"
        "scenes = \"scenes-agent\"\n"
        "characters = \"characters-agent\"\n");
    files["README.md"] = "# Owned\n";
    files["art/gate.png"] = "not really a picture\n";
    const fs::path root = write_on_disk("accepted", files);
    const Experience exp = load_experience(root);
    const Game game = build(exp, {}, "on_disk_accepted");
    CHECK_EQ(game.owners.size(), std::size_t{6});

    // owner_of: a file at the top level, a file deep in a directory, a directory itself, and paths
    // whose first name no key covers.
    CHECK_EQ(owner_or_none(game, "README.md"), "lead-agent");
    CHECK_EQ(owner_or_none(game, "experience.toml"), "lead-agent");
    CHECK_EQ(owner_or_none(game, "art/gate.png"), "art-agent");
    CHECK_EQ(owner_or_none(game, "rules/schema/character.toml"), "rules-agent");
    CHECK_EQ(owner_or_none(game, "scenes"), "scenes-agent");
    CHECK(owner_of(game, "setting/facts/prince.toml") == nullptr);
    CHECK(owner_of(game, "rulesx/schema/scene.toml") == nullptr);
    CHECK(owner_of(game, "lint.toml") == nullptr);
    CHECK(owner_of(game, "") == nullptr);
}

// On disk, names starting with '.' are skipped as the loader skips them, files and directories
// alike, so they name nothing to own; nor does a key with a '/', though the directory is there.
void test_on_disk_refused() {
    Files files = base(
        "\".hidden\" = \"lead-agent\"\n"             // 7
        "\".notes\" = \"lead-agent\"\n"              // 8
        "\"rules/schema\" = \"rules-agent\"\n"       // 9
        "lore = \"lore-agent\"\n");                  // 10
    files[".hidden/x.txt"] = "x\n";
    files[".notes"] = "x\n";
    const fs::path root = write_on_disk("refused", files);
    build(load_experience(root),
          {"experience.toml:7:1: nothing named '.hidden' at the top level to own",
           "experience.toml:8:1: nothing named '.notes' at the top level to own",
           "experience.toml:9:1: nothing named 'rules/schema' at the top level to own",
           "experience.toml:10:1: nothing named 'lore' at the top level to own"},
          "on_disk_refused");
}

// With no table there are no owners: owner_of gives none for any path.
void test_no_table() {
    Files files = base("");
    files["experience.toml"] =
        "name = \"Owned\"\n"
        "start = \"scene.gate\"\n"
        "storyteller = \"You are the Storyteller.\"\n"
        "players = [\"character.marcus\"]\n";
    const Game game = build(make_experience(files), {}, "no_table");
    CHECK(game.owners.empty());
    CHECK(owner_of(game, "experience.toml") == nullptr);
    CHECK(owner_of(game, "rules/schema/scene.toml") == nullptr);
}

}  // namespace

int main() {
    test_in_memory_accepted();
    test_in_memory_refused();
    test_on_disk_accepted();
    test_on_disk_refused();
    test_no_table();
    std::error_code ignored;
    fs::remove_all(fs::path(u8"" GAME_TEST_TMP), ignored);
    return test_result();
}
