// acceptance_player_lines (BRIEF-S3-06): writes the player's lines of one of an experience's test
// cases, one a line, so that a front-end can send them to `engine serve --scripted` and play the
// session `engine test` plays. The lines count towards the context estimate, so they decide when a
// fold happens: copying them by hand could change the session.
//
//   acceptance_player_lines <experience> <test case> <output file>
//
// The test case is found as `engine serve --scripted` finds it, and read as `engine test` reads it.
// Exit codes: 0 the lines are written, each followed by '\n'; 3 the test case has a turn with
// `resume`, so serve cannot play it, and nothing is written; 1 anything else wrong, with one line
// on standard error saying which, and nothing written.
//
// A test helper, not part of the engine or the client: it reaches the command-line program's code
// through engine_cli, as tests/cli does. The client itself still links nothing of the engine.
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cli.hpp"
#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "test_case.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

int fail(Output& err, const std::string& reason) {
    err.line("acceptance_player_lines: " + reason);
    err.flush();
    return 1;
}

// The test case `path` names, as serve.cpp's find_test_case finds it: one of the experience's
// documents whose role is TestCase, at `path` made relative to the experience's directory and
// written with '/'. Null if there is none.
const Document* find_test_case(const CheckedExperience& checked, const fs::path& experience, const fs::path& path) {
    std::error_code ec;
    const fs::path relative = fs::relative(path, experience, ec);
    if (ec) return nullptr;
    const std::string wanted = relative.generic_string();
    for (const Document& doc : checked.exp.documents) {
        if (doc.role == FileRole::TestCase && doc.path == wanted) return &doc;
    }
    return nullptr;
}

std::string_view trimmed(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t");
    if (begin == std::string_view::npos) return std::string_view();
    const std::size_t end = text.find_last_not_of(" \t");
    return text.substr(begin, end - begin + 1);
}

// Why the client could not send `line` as it is, as engine-client reads a line of its standard
// input: one ends at a line feed, a carriage return before it is dropped, a line that is blank
// once spaces and tabs are trimmed is skipped, and "/quit" ends the session. "" if it can.
std::string unsendable(const std::string& line) {
    if (line.find('\n') != std::string::npos) return "holds a line feed";
    if (line.find('\r') != std::string::npos) return "holds a carriage return";
    const std::string_view command = trimmed(line);
    if (command.empty()) return "is blank";
    if (command == "/quit") return "is /quit";
    return "";
}

int run(const std::string& experience_text, const std::string& test_text, const std::string& output_text,
        Output& err) {
    const fs::path experience(experience_text);
    const CheckedExperience checked = check_experience(experience);
    if (!checked.runnable) {
        return fail(err, "the experience has " + problem_count(checked.problems.size()) + ", the first: " +
                             format_problem(checked.problems.front()));
    }
    const Document* doc = find_test_case(checked, experience, fs::path(test_text));
    if (doc == nullptr) return fail(err, "'" + test_text + "' is not a test case of the experience");

    std::vector<Problem> problems;
    const TestCase test = read_test_case(*doc, checked, problems);
    if (!problems.empty()) {
        sort_problems(problems);
        return fail(err, "the test case has " + problem_count(problems.size()) + ", the first: " +
                             format_problem(problems.front()));
    }

    std::string lines;
    for (std::size_t k = 0; k < test.turns.size(); ++k) {
        const TestTurn& turn = test.turns[k];
        if (turn.resume) {
            err.line("acceptance_player_lines: " + doc->path + " continues from its save at turn " +
                     std::to_string(k + 1) + ", so serve cannot play it");
            err.flush();
            return 3;
        }
    }
    for (std::size_t k = 0; k < test.turns.size(); ++k) {
        const std::string reason = unsendable(test.turns[k].player);
        if (!reason.empty()) {
            return fail(err, doc->path + ": turn " + std::to_string(k + 1) + "'s player line " + reason +
                                 ", so the client could not send it as it is");
        }
        lines += test.turns[k].player;
        lines += '\n';
    }

    const fs::path output(output_text);
    std::ofstream file(output, std::ios::binary | std::ios::trunc);
    if (!file) return fail(err, "cannot write '" + output_text + "'");
    file.write(lines.data(), static_cast<std::streamsize>(lines.size()));
    file.close();
    if (!file) return fail(err, "cannot write '" + output_text + "'");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    StdOutput err(2);
    if (argc != 4) return fail(err, "usage: acceptance_player_lines <experience> <test case> <output file>");
    try {
        return run(argv[1], argv[2], argv[3], err);
    } catch (const std::exception& e) {  // the experience is not a readable directory, above all
        return fail(err, e.what());
    } catch (...) {
        return fail(err, "stopped on an unexpected error");
    }
}
