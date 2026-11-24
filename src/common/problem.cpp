#include "engine/problem.hpp"

#include <algorithm>
#include <tuple>

namespace engine {

std::string format_problem(const Problem& p) {
    return p.pos.file + ':' + std::to_string(p.pos.line) + ':' + std::to_string(p.pos.column) +
           ": " + p.message;
}

// std::string compares through char_traits<char>, which orders as unsigned char: byte order.
void sort_problems(std::vector<Problem>& problems) {
    std::sort(problems.begin(), problems.end(), [](const Problem& a, const Problem& b) {
        return std::tie(a.pos.file, a.pos.line, a.pos.column, a.message) <
               std::tie(b.pos.file, b.pos.line, b.pos.column, b.message);
    });
}

}  // namespace engine
