// acceptance_player_lines (BRIEF-S3-06, BRIEF-S4-07, BRIEF-S6-19): writes the player's lines of one of an
// experience's test cases, one a line, so that a front-end can send them to
// `mythosline serve --scripted` and play the session `mythosline test` plays. The lines count towards the
// context estimate, so they decide when a fold happens: copying them by hand could change the
// session.
//
//   acceptance_player_lines <experience> <test case> <output file> [--turns]
//
// Without --turns it writes what a person would type into the client: each turn's line as it is
// in an experience with one player character, and `<by>: <line>` (the whole ID of the turn's
// player, a colon, a space, the line) in one with two or more, the group form the client reads
// (BRIEF-S4-03). With --turns it writes one API `turn` message a line,
// {"type":"turn","player":"<by>","text":"<line>"}, keys in that order, compact, with `player`
// always given, for sending to `mythosline serve` without the client; the player and the line are
// written as JSON strings, escaped as the client escapes them. From BRIEF-S6-19, a closing turn
// (`close = true`) is written with --turns as {"type":"close"}, the API's close; `mythosline serve` plays
// the test case's [opening] itself, before it reads a line. From BRIEF-S7-10, a turn played again
// (`retry = true`) is written with --turns as {"type":"retry"}, the API's retry. Without --turns a
// closing turn and a turn played again, and in either form a correction (`correct`), are refused, naming
// the turn.
//
// The test case is found as `mythosline serve --scripted` finds it, and read as `mythosline test` reads it.
// Exit codes: 0 the lines are written, each followed by '\n'; 3 the test case has a turn with
// `resume`, so serve cannot play it, and nothing is written; 1 anything else wrong, a line that
// could not be sent as it is included, with one line on standard error saying which, and nothing
// written.
//
// A test helper, not part of the engine or the client: it reaches the command-line program's code
// through engine_cli, as tests/cli does, and links nlohmann/json itself, which engine_cli keeps
// private. The client itself still links nothing of the engine.
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <json.hpp>

#include "cli.hpp"
#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "test_case.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

const char* const kUsage = "usage: acceptance_player_lines <experience> <test case> <output file> [--turns]";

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

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

std::string_view trimmed(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t");
    if (begin == std::string_view::npos) return std::string_view();
    const std::size_t end = text.find_last_not_of(" \t");
    return text.substr(begin, end - begin + 1);
}

// Why the client could not send `line` as it is, as mythosline-client reads a line of its standard
// input: one ends at a line feed, a carriage return before it is dropped, a line that is blank
// once spaces and tabs are trimmed is skipped, and "/quit" ends the session. In a group session
// (`group`), where the line is typed after its player's ID and a colon, the client takes the text
// from the first character after the colon that is not a space or a tab, so a line that begins
// with one would lose it, and one that is blank is refused; "/quit" after the colon is sent as a
// line. "" if it can.
std::string unsendable(const std::string& line, bool group) {
    if (line.find('\n') != std::string::npos) return "holds a line feed";
    if (line.find('\r') != std::string::npos) return "holds a carriage return";
    const std::string_view command = trimmed(line);
    if (command.empty()) return "is blank";
    if (group) {
        if (is_blank(line.front())) return "begins with a space or a tab";
    } else if (command == "/quit") {
        return "is /quit";
    }
    return "";
}

// Why `mythosline serve` would refuse `line` sent in a turn message, as it reads one: text that is
// empty or only spaces and tabs. A line feed or a carriage return is escaped in the JSON string,
// so it reaches serve as it is. "" if it would not.
std::string unservable(const std::string& line) {
    if (trimmed(line).empty()) return "is blank";
    return "";
}

// {"type":"turn","player":"<by>","text":"<line>"}, in that order, as the client writes a group
// session's turn: compact, with non-ASCII text as UTF-8 and any bytes that are not valid UTF-8 as
// U+FFFD.
std::string turn_message(const std::string& by, const std::string& line) {
    nlohmann::ordered_json turn;
    turn["type"] = "turn";
    turn["player"] = by;
    turn["text"] = line;
    return turn.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}

int run(const std::string& experience_text, const std::string& test_text, const std::string& output_text,
        bool turns, Output& err) {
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
    // Two or more player characters: the client plays a group session, and each line names its
    // player.
    const bool group = checked.game.players.size() >= 2;
    for (std::size_t k = 0; k < test.turns.size(); ++k) {
        const TestTurn& turn = test.turns[k];
        if (turn.correct) {
            return fail(err, doc->path + ": turn " + std::to_string(k + 1) +
                                 " is a correction, which acceptance_player_lines does not write");
        }
        if (turn.close) {
            if (!turns) {
                return fail(err, doc->path + ": turn " + std::to_string(k + 1) +
                                     " is a closing turn, which only --turns writes");
            }
            lines += "{\"type\":\"close\"}\n";
            continue;
        }
        if (turn.retry) {
            if (!turns) {
                return fail(err, doc->path + ": turn " + std::to_string(k + 1) +
                                     " is a turn played again, which only --turns writes");
            }
            lines += "{\"type\":\"retry\"}\n";
            continue;
        }
        if (turns) {
            const std::string reason = unservable(turn.player);
            if (!reason.empty()) {
                return fail(err, doc->path + ": turn " + std::to_string(k + 1) + "'s player line " + reason +
                                     ", so serve would refuse it");
            }
            lines += turn_message(turn.by, turn.player);
        } else {
            const std::string reason = unsendable(turn.player, group);
            if (!reason.empty()) {
                return fail(err, doc->path + ": turn " + std::to_string(k + 1) + "'s player line " + reason +
                                     ", so the client could not send it as it is");
            }
            if (group) {
                lines += turn.by;
                lines += ": ";
            }
            lines += turn.player;
        }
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
    bool turns = false;
    if (argc == 5 && std::string_view(argv[4]) == "--turns") {
        turns = true;
    } else if (argc != 4) {
        return fail(err, kUsage);
    }
    try {
        return run(argv[1], argv[2], argv[3], turns, err);
    } catch (const std::exception& e) {  // the experience is not a readable directory, above all
        return fail(err, e.what());
    } catch (...) {
        return fail(err, "stopped on an unexpected error");
    }
}
