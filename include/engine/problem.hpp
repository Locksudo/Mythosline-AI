// include/engine/problem.hpp
#pragma once
#include <string>
#include <vector>

namespace engine {

// A position in a file of an experience. Lines and columns count from 1.
struct SourcePos {
    std::string file;  // relative to the experience root, '/' separators, e.g. "scenes/elysium_gate.toml"
    int line = 1;
    int column = 1;
};

// One problem found in an experience.
struct Problem {
    SourcePos pos;
    std::string message;  // starts lower-case, names in single quotes: "unknown reference 'character.marcuss'"
};

// "scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'"
std::string format_problem(const Problem&);

// Sorts by file, then line, then column, then message (byte order), so output is the same on every platform.
void sort_problems(std::vector<Problem>&);

}  // namespace engine
