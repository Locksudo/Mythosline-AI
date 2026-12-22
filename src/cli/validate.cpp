// `mythosline validate`, and the check of an experience that `test` and `play` start with.
#include <algorithm>
#include <cstddef>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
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
    c.game = build_game(c.exp, c.problems, &c.notes);  // the loader's problems too, a test case's among them

    // Scripts are loaded whatever problems other files have (design section 18, D-026): a check of a
    // script that needs a file with problems becomes a note.
    std::set<std::string> with_problems;
    for (const Problem& p : c.problems) with_problems.insert(p.pos.file);
    ScriptHost host;
    std::vector<Problem> found = load_scripts(c.game, host, with_problems, &c.notes);
    c.problems.insert(c.problems.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));

    c.runnable = c.problems.empty();
    sort_problems(c.problems);
    sort_notes(c.notes);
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

std::string format_note(const Note& note) {
    return note.pos.file + ':' + std::to_string(note.pos.line) + ':' + std::to_string(note.pos.column) +
           ": note: could not check: depends on " + note.depends_on + ", which has problems";
}

std::string format_warning(const Warning& warning) {
    return warning.pos.file + ':' + std::to_string(warning.pos.line) + ':' + std::to_string(warning.pos.column) +
           ": warning: " + warning.message;
}

std::string count_line(std::size_t problems, std::size_t notes, std::size_t warnings) {
    std::string line = problem_count(problems);
    if (notes == 1) {
        line += ", 1 note";
    } else if (notes > 1) {
        line += ", " + std::to_string(notes) + " notes";
    }
    if (warnings == 1) {
        line += ", 1 warning";
    } else if (warnings > 1) {
        line += ", " + std::to_string(warnings) + " warnings";
    }
    return line;
}

namespace {

// One line of validate's report. Lines are printed in order of file, line and column, and at the
// same place by `rank`: a problem, then a note, then a warning.
struct ReportLine {
    const SourcePos* pos;
    int rank;
    std::string text;
};

constexpr int kProblemRank = 0;
constexpr int kNoteRank = 1;
constexpr int kWarningRank = 2;

}  // namespace

int run_validate(const std::filesystem::path& experience, const std::string& only, Output& out, bool strict) {
    const CheckedExperience c = check_experience(experience);
    std::set<std::string> with_problems;
    for (const Problem& p : c.problems) with_problems.insert(p.pos.file);
    const std::vector<Warning> warnings = find_warnings(c.exp, c.game, with_problems);
    // The whole experience is still checked; --only limits what is printed, and so what --strict
    // fails on.
    std::vector<ReportLine> lines;
    std::size_t problems = 0;
    std::size_t notes = 0;
    std::size_t warned = 0;
    for (const Problem& p : c.problems) {
        if (!in_directory(p.pos.file, only)) continue;
        lines.push_back(ReportLine{&p.pos, kProblemRank, format_problem(p)});
        ++problems;
    }
    for (const Note& n : c.notes) {
        if (!in_directory(n.pos.file, only)) continue;
        lines.push_back(ReportLine{&n.pos, kNoteRank, format_note(n)});
        ++notes;
    }
    for (const Warning& w : warnings) {
        if (!in_directory(w.pos.file, only)) continue;
        lines.push_back(ReportLine{&w.pos, kWarningRank, format_warning(w)});
        ++warned;
    }
    // Stable, so that each kind keeps its own order (a problem's message, a note's file) at one place.
    std::stable_sort(lines.begin(), lines.end(), [](const ReportLine& a, const ReportLine& b) {
        return std::tie(a.pos->file, a.pos->line, a.pos->column, a.rank) <
               std::tie(b.pos->file, b.pos->line, b.pos->column, b.rank);
    });
    for (const ReportLine& l : lines) out.line(l.text);
    out.line(count_line(problems, notes, warned));
    return problems == 0 && (!strict || warned == 0) ? 0 : 1;
}

}  // namespace engine::cli
