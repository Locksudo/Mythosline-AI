// `engine validate`, and the check of an experience that `test` and `play` start with.
#include <cstddef>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "cli.hpp"
#include "engine/loader.hpp"
#include "engine/script_host.hpp"
#include "engine/session.hpp"

namespace engine::cli {

void Output::line(std::string_view text) {
    write(text);
    write("\n");
}

CheckedExperience check_experience(const std::filesystem::path& root) {
    CheckedExperience c;
    c.exp = load_experience(root);
    c.game = build_game(c.exp, c.problems);  // the loader's problems too, a test case's among them

    if (c.problems.empty()) {
        ScriptHost host;
        std::vector<Problem> found = load_scripts(c.game, host);
        c.problems.insert(c.problems.end(), std::make_move_iterator(found.begin()),
                          std::make_move_iterator(found.end()));
    }
    c.runnable = c.problems.empty();
    sort_problems(c.problems);
    return c;
}

bool in_directory(std::string_view path, std::string_view directory) {
    if (directory.empty()) return true;
    return path.size() > directory.size() && path.substr(0, directory.size()) == directory &&
           path[directory.size()] == '/';
}

std::string problem_count(std::size_t n) {
    if (n == 0) return "no problems";
    if (n == 1) return "1 problem";
    return std::to_string(n) + " problems";
}

int run_validate(const std::filesystem::path& experience, const std::string& only, Output& out) {
    const CheckedExperience c = check_experience(experience);
    std::size_t printed = 0;
    for (const Problem& p : c.problems) {
        if (!in_directory(p.pos.file, only)) continue;  // the whole experience is still checked
        out.line(format_problem(p));
        ++printed;
    }
    out.line(problem_count(printed));
    return printed == 0 ? 0 : 1;
}

}  // namespace engine::cli
