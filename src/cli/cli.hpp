// Private to the command-line program (BRIEF-S1-09): what main.cpp calls, and what the tests reach.
//
// Everything the program prints goes to standard output, except a usage error, which goes to
// standard error. Text is UTF-8 and every line ends in '\n'.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/doc.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"

namespace engine::cli {

// Where the program's text goes: standard output, or a string in a test.
class Output {
public:
    virtual ~Output() = default;
    virtual void write(std::string_view text) = 0;
    virtual void flush() {}
    void line(std::string_view text);  // `text`, then '\n'
};

// Where play reads the player's lines from.
class Input {
public:
    virtual ~Input() = default;
    // One line, without its line ending. False at the end of input.
    virtual bool read_line(std::string& line) = 0;
};

// Standard output (stream 1) or standard error (stream 2). A Windows console is written through
// its wide-character interface, so UTF-8 text shows correctly whatever the console's code page;
// a file or pipe gets the bytes, with '\n' line endings on Windows as on Linux.
class StdOutput : public Output {
public:
    explicit StdOutput(int stream);
    void write(std::string_view text) override;
    void flush() override;
private:
    int stream_;
};

// Lines of bytes from a stream (a file, a pipe, or a test's string), each without a trailing '\r'.
class StreamInput : public Input {
public:
    explicit StreamInput(std::istream& in) : in_(in) {}
    bool read_line(std::string& line) override;
private:
    std::istream& in_;
};

// Standard input. A Windows console hands a program text in its own code page, so it is read
// through the console's wide-character interface and turned into UTF-8; anything else (a file, a
// pipe, any terminal on Linux) is read as bytes, as StreamInput reads them.
class StdInput : public Input {
public:
    StdInput();
    bool read_line(std::string& line) override;
private:
    bool console_;
};

// An experience loaded, built, and its scripts loaded into a fresh ScriptHost.
struct CheckedExperience {
    Experience exp;
    Game game;
    std::vector<Problem> problems;  // every problem found, sorted
    // No problem at all, so the game can be run. A problem the loader finds in a test-case file
    // (a syntax error, a date) counts too: test and play stop on it, as on any other.
    bool runnable = false;
};

// load_experience, build_game, and, if the game built with no problems, load_scripts.
// Throws std::runtime_error if `root` is not a readable directory.
CheckedExperience check_experience(const std::filesystem::path& root);

// Whether the relative path `path` is in `directory` (`--only`): it starts with "<directory>/".
// An empty `directory` holds every path.
bool in_directory(std::string_view path, std::string_view directory);

// "no problems", "1 problem", "<n> problems"
std::string problem_count(std::size_t n);

// The subcommands. Each returns the program's exit code.
int run_validate(const std::filesystem::path& experience, const std::string& only, Output& out);
int run_tests(const std::filesystem::path& experience, const std::string& only, bool stats, Output& out);

struct PlayOptions {
    std::filesystem::path experience;
    std::filesystem::path save;
    std::string save_text;               // the save directory as given, for the message
    std::optional<std::uint64_t> seed;   // none: a seed from std::random_device
    std::optional<std::string> model;    // none: AnthropicConfig's default
};
int run_play(const PlayOptions& opts, Input& in, Output& out);

// The console itself, once the experience is checked and the backend made: opens or continues the
// save, then plays a turn for each line the player types. Tests run it with the scripted backend.
int play_session(const Game& game, ModelBackend& model, const PlayOptions& opts, Input& in, Output& out);

}  // namespace engine::cli
