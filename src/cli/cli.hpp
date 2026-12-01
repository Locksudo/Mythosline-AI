// Private to the command-line program (BRIEF-S1-09): what main.cpp calls, and what the tests reach.
//
// Everything the program prints goes to standard output, except a usage error, which goes to
// standard error, and what serve writes for people (BRIEF-S3-05), since its standard output
// carries messages only. Text is UTF-8 and every line ends in '\n'.
#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <istream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "engine/anthropic_backend.hpp"
#include "engine/doc.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/problem.hpp"
#include "engine/session.hpp"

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

// The two lines of --stats, for test and serve alike: "peak memory: <n> MB", the process's peak
// resident memory so far, and "slowest turn: <ms> ms", `slowest` with one decimal place.
void print_stats(std::chrono::steady_clock::duration slowest, Output& out);

struct PlayOptions {
    std::filesystem::path experience;
    std::filesystem::path save;
    std::string save_text;               // the save directory as given, for the message
    std::optional<std::uint64_t> seed;   // none: a seed from std::random_device
    std::optional<std::string> model;    // none: AnthropicConfig's default
    // SessionOptions' budget numbers, for a new session and a continued one alike; none: the
    // experience's, else the engine's default.
    std::optional<std::int64_t> context_tokens;  // at least 1000
    std::optional<std::int64_t> session_tokens;  // at least 1
};
// Checks the experience, refuses one with more than one player character (play is for one person at
// a terminal), makes the Anthropic backend, and runs play_and_report with its tally.
int run_play(const PlayOptions& opts, Input& in, Output& out);

// The session play and a live serve run: the one saved in opts.save, continued if
// <save>/header.json exists (`continued` is then set true), else a new one saved there with
// opts.seed or a random seed (`continued` set false). The budget numbers of `opts` hold for both.
// Throws what Session's constructor and Session::resume throw, SaveError above all.
Session open_session(const Game& game, ModelBackend& model, const PlayOptions& opts, bool& continued);

// The console itself, once the experience is checked and the backend made: opens or continues the
// save, then plays a turn for each line the player types, as the one player character. It is only
// ever given an experience with one. Tests run it with the scripted backend.
int play_session(const Game& game, ModelBackend& model, const PlayOptions& opts, Input& in, Output& out);

// play_session, then, whatever came of it, usage_line(usage) on a line of its own if `usage`
// counts a call. `usage` is read after the session, so it may be a tally that grows as `model`
// is called. Returns play_session's code.
int play_and_report(const Game& game, ModelBackend& model, const AnthropicUsage& usage, const PlayOptions& opts,
                    Input& in, Output& out);

// "Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it),
// <output> output tokens." on one line, with "1 call" for one; <input> is the whole prompt, so the sum
// of the tally's input_tokens, cache_write_tokens and cache_read_tokens.
std::string usage_line(const AnthropicUsage& usage);

struct ServeOptions {
    PlayOptions play;                  // the experience, and for a live session its save and options
    std::filesystem::path scripted;    // --scripted: the test case; empty for a live session
    std::string scripted_text;         // the test case as given, for messages
    bool stats = false;                // --stats
};

// engine serve: starts the session (live against the Anthropic backend, or scripted on a test
// case), then runs serve_session. Messages go to `out`; text for people (problems, the reason a
// session could not start, a live session's usage_line once it has made a call, --stats) to `err`.
// Never throws. Returns the exit code.
int run_serve(const ServeOptions& opts, Input& in, Output& out, Output& err);

// A serve session that cannot start for `reason`, found before run_serve is called (main.cpp's
// paths from the command line): the reason on `err` and one error of kind failed on `out`, as
// run_serve answers a start failure of its own. Never throws. Returns 1.
int serve_not_started(Output& out, Output& err, const std::string& reason) noexcept;

// The message loop once the session is made, at protocol 2: sends ready and state, then plays a
// turn for each turn message, until the input ends (returns 0) or the session fails (returns 1).
// Every message but an error is sent once to each player who may see it (design section 17), in the
// order of game.players, naming that player as its viewer. If `slowest` is not null, raises it to
// the longest turn. Tests run it with the scripted backend.
int serve_session(const Game& game, Session& session, bool continued, Input& in, Output& out,
                  std::chrono::steady_clock::duration* slowest = nullptr);

}  // namespace engine::cli
