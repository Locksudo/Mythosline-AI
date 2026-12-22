// Helpers shared by the carry-over tests (BRIEF-S7-11): the two versions of The Salt Road and edited
// copies of them, a report as the command prints it, and a carried save written to disk.
#pragma once
#include <filesystem>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#include "road.hpp"
#include "engine/carry.hpp"
#include "engine/loader.hpp"
#include "engine/save.hpp"

namespace carry_test {

// The experience in `dir`, which must build with no problems.
inline Game game_in(const fs::path& dir) {
    const Experience exp = load_experience(dir);
    std::vector<Problem> problems;
    Game game = build_game(exp, problems);
    for (const Problem& p : problems) std::cerr << dir.generic_string() << ": " << format_problem(p) << '\n';
    CHECK(problems.empty());
    return game;
}

// "road_then", as it was when its chronicle was played, or "road_now".
inline fs::path road_dir(const std::string& version) {
    return fs::path("experiences") / version;
}

// A copy of road_now in `to`, for a test to edit.
inline fs::path copy_road_now(const fs::path& to) {
    fs::copy(road_dir("road_now"), to, fs::copy_options::recursive);
    return to;
}

// Replaces the first `from` in the file `path` by `to`; it must be there.
inline void edit(const fs::path& path, const std::string& from, const std::string& to) {
    write_bytes(path, replaced(read_bytes(path), from, to));
}

// The report's lines, as the command prints them.
inline Lines report_of(const Carried& carried) {
    Lines out;
    for (const CarryLine& line : carried.lines) {
        const char* const word = line.kind == CarryLine::Kind::Missing   ? "missing: "
                                 : line.kind == CarryLine::Kind::LeftOut ? "left out: "
                                                                         : "kept: ";
        out.push_back(word + line.what + ": " + line.text);
    }
    return out;
}

// Writes what was worked out as a save in `dir`, as the command does.
inline void write_carried(const fs::path& dir, const Carried& carried) {
    CHECK(carried.possible);
    SaveWriter::create_with_log(dir, carried.header, carried.records, carried.snapshot, carried.start);
}

// Copies a save but for its lock file, which on Windows cannot be read while the save is open.
inline void copy_save(const fs::path& from, const fs::path& to) {
    fs::create_directories(to);
    for (const fs::directory_entry& file : fs::directory_iterator(from)) {
        if (file.path().filename() != "lock") fs::copy_file(file.path(), to / file.path().filename());
    }
}

// Every value of the entity `id`, as values_text (made.hpp) writes them.
inline std::string values_of(const Snapshot& s, const std::string& id) {
    const auto e = s.entities.find(id);
    return e == s.entities.end() ? "no " + id : values_text(e->second.values);
}

inline Lines ids_of(const Snapshot& s) {
    Lines out;
    for (const auto& [id, e] : s.entities) out.push_back(id);
    return out;
}

}  // namespace carry_test
