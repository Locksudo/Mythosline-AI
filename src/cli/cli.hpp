// Private to the command-line program (BRIEF-S1-09): what main.cpp calls, and what the tests reach.
//
// Everything the program prints goes to standard output, except a usage error, which goes to
// standard error, and what serve, chronicle and describe write for people (BRIEF-S3-05, BRIEF-S7-12),
// since their standard output is for a program to read. Text is UTF-8 and every line ends in '\n'.
#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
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
#include "engine/save.hpp"
#include "engine/session.hpp"
#include "roles.hpp"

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
    // Every check that could not be made because it needed a file with problems, sorted (design
    // section 18, D-026). Never a problem: only validate prints them.
    std::vector<Note> notes;
};

// load_experience, build_game (the partial build), and load_scripts, which loads every script an
// action names whatever problems other files have, told which files have problems.
// Throws std::runtime_error if `root` is not a readable directory.
CheckedExperience check_experience(const std::filesystem::path& root);

// Whether the relative path `path` is in `directory` (`--only`): it starts with "<directory>/".
// An empty `directory` holds every path.
bool in_directory(std::string_view path, std::string_view directory);

// "no problems", "1 problem", "<n> problems"
std::string problem_count(std::size_t n);

// "<file>:<line>:<column>: note: could not check: depends on <file>, which has problems"
std::string format_note(const Note& note);

// "<file>:<line>:<column>: warning: <message>"
std::string format_warning(const Warning& warning);

// The last line of validate: problem_count(problems), then ", 1 note" or ", <n> notes" only when a
// note was printed, then ", 1 warning" or ", <n> warnings" only when a warning was printed, so a run
// with no note and no warning ends as it always has.
std::string count_line(std::size_t problems, std::size_t notes, std::size_t warnings = 0);

// The whole program but for its streams (main.cpp gives it standard output and standard error):
// `args` are the program's arguments without its own name. Prints --help, or --version ("mythosline
// <version> (protocol <n>, save format <n>)", BRIEF-S7-16), or a usage error as one line on `err`
// ("mythosline: <reason>; usage: <usage>", exit code 2, nothing on `out`), or runs one subcommand (play
// and serve reading standard input). Returns the exit code.
int run_command_line(const std::vector<std::string>& args, Output& out, Output& err);

// The subcommands. Each returns the program's exit code. validate's is 1 if it printed a problem,
// or, with `strict`, a warning (design section 18, D-060); else 0.
int run_validate(const std::filesystem::path& experience, const std::string& only, Output& out, bool strict = false);
int run_tests(const std::filesystem::path& experience, const std::string& only, bool stats, Output& out);

// The usage of snapshot and owns (BRIEF-S5-03), for main.cpp and for the usage errors owns finds
// once it has read the owners table or the snapshot.
inline constexpr const char* kSnapshotUsage = "mythosline snapshot <experience>";
inline constexpr const char* kOwnsUsage = "mythosline owns <experience> --as <owner> [--since <snapshot>]";

// mythosline snapshot (design section 18, D-019): for every ordinary file in the experience, at any
// depth, in byte order of the path, one line on `out`: the 16 hexadecimal digits of fnv1a64 over
// its bytes as read, a space, and its path from the experience root with '/' separators. Names
// starting with '.' are skipped; links to directories are followed. If the experience, or anything
// in it, cannot be read, or a directory links back to one above it, nothing goes to `out`, one line
// saying why goes to `err` ("mythosline: cannot read '<path>': <reason>"), and it returns 1; else 0.
int run_snapshot(const std::filesystem::path& experience, Output& out, Output& err);

// mythosline corrections (design section 13, D-084; BRIEF-S6-14, choice 10): reads the save in `save`,
// with no experience, and prints on `out`, in log order, one line for each correction line, "turn
// <n>: correction by <by>, the turn played again: <note>" or "turn <n>: correction by <by>: <note>",
// and one for each flag line, "turn <n>: narration flag, a candidate correction: possible leak:
// <words>" (or "unrecorded: <words>"), the words joined by ", "; then "<k> corrections, <m> flags",
// singular when 1. Changes nothing. A save it cannot read is reported on `out` as play reports one,
// and it returns 1; else 0.
// The save may be of format 3 too: the command replays nothing, so it needs no new save (BRIEF-S7-11).
inline constexpr const char* kCorrectionsUsage = "mythosline corrections <save>";
int run_corrections(const std::filesystem::path& save, Output& out);

struct CarryOptions {
    std::filesystem::path experience;
    std::filesystem::path from;                 // --from: the save to carry over
    std::string to_text;                        // --to as given, for messages
    std::optional<std::filesystem::path> to;    // --to: the new save; none: only the report
};

// mythosline carry (design sections 9 and 13, D-092; BRIEF-S7-11): works out a new save from the one in
// `from`, of format 3 or 4, for the experience's files as they now stand (engine/carry.hpp), and prints
// one line on `out` for each thing missing, left out or kept against a changed file, then a count; with
// `to`, which must not exist or be an empty directory, writes the new save there. The old save is
// locked, if it has a lock file, and read; nothing is ever written into it. Returns 0 when nothing is
// missing, and the save, if one was asked for, is written; else 1, having written nothing. An experience
// with problems and a save that cannot be read are reported as play reports them.
inline constexpr const char* kCarryUsage = "mythosline carry <experience> --from <save> [--to <new save>]";
int run_carry(const CarryOptions& opts, Output& out);

struct ChronicleOptions {
    std::filesystem::path experience;
    std::filesystem::path save;
    std::optional<std::string> as;  // --as: the player character whose player's view it is
    bool storyteller = false;       // --storyteller: the Storyteller's view; never with `as`
};

// mythosline chronicle (design sections 13, 15 and 17, D-113; BRIEF-S7-12): reads the save, without
// playing it, and writes on `out`, in messages of the front-end API, what one viewer may see of it: one
// `chronicle`, one `state`, then each turn as it now stands. It takes no lock and writes nothing into the
// save. Whatever stops it is said as serve says why a session cannot start: one error of kind failed, with
// a reason, on `out`, and text for people on `err`; `as` naming no player character, or left out where
// there are two or more, is one such failure. Never throws. Returns 0, or 1 on a failure.
inline constexpr const char* kChronicleUsage =
    "mythosline chronicle <experience> <save> [--as <player> | --storyteller]";
int run_chronicle(const ChronicleOptions& opts, Output& out, Output& err);

// mythosline describe (design sections 13 and 15, D-113; BRIEF-S7-12, choice 10): writes on `out`, as one
// line of JSON, what values each kind of the experience's entities has. An experience that is not there
// or has problems writes nothing on `out`, and what is wrong on `err`, as validate words it. Returns 0,
// or 1 on a failure.
inline constexpr const char* kDescribeUsage = "mythosline describe <experience>";
int run_describe(const std::filesystem::path& experience, Output& out, Output& err);

// Asks the provider whether it accepts a key for some models: anthropic_check_key, or a test's own.
using AskAboutKey = std::function<KeyCheck(const AnthropicConfig& config, const std::vector<std::string>& models)>;

// mythosline check-key (design section 13, D-113; BRIEF-S7-12, choice 11): asks with `ask` about the key in
// ANTHROPIC_API_KEY and each different model of `roles`, and prints one line on `out`: "accepted",
// "refused: <reason>" or "unreachable: <reason>". With no key set it asks nothing and is refused. Returns
// 0 when the key is accepted, else 1.
inline constexpr const char* kCheckKeyUsage = "mythosline check-key [--model [<role>=]<name>]...";
int run_check_key(const ChosenRoles& roles, const AskAboutKey& ask, Output& out);

struct OwnsOptions {
    std::filesystem::path experience;
    std::string owner;                            // --as, as the owners table names it
    std::optional<std::filesystem::path> since;   // --since: the snapshot; none: paths from `in`
    std::string since_text;                       // the snapshot as given, for messages
};

// mythosline owns (design section 18, D-019): takes the owners table of the experience as it stands now
// and the changed paths (from `in`, one per line, relative to the current directory or absolute,
// or with `since`, every file added, removed or changed since the snapshot), and prints on `out`
// one line for each changed path outside the owner's part, then the count of paths outside the
// experience that were skipped (if any), then the count of paths outside the part. Returns 0 when
// there is none, 1 when there is any or experience.toml has problems (printed on `out`) or a file
// cannot be read (on `err`), and 2 for a usage error found in the table or the snapshot (on `err`).
int run_owns(const OwnsOptions& opts, Input& in, Output& out, Output& err);

// The two lines of --stats, for test and serve alike: "peak memory: <n> MB", the process's peak
// resident memory so far, and "slowest turn: <ms> ms", `slowest` with one decimal place.
void print_stats(std::chrono::steady_clock::duration slowest, Output& out);

struct PlayOptions {
    std::filesystem::path experience;
    std::filesystem::path save;
    std::string save_text;               // the save directory as given, for the message
    std::optional<std::uint64_t> seed;   // none: a seed from std::random_device
    // SessionOptions' budget numbers, for a new session and a continued one alike; none: the
    // experience's, else the engine's default.
    std::optional<std::int64_t> context_tokens;  // at least 1000
    std::optional<std::int64_t> session_tokens;  // at least 1
    // Each role's model, effort and reply limit (BRIEF-S6-11), defaults filled in. The reply limits
    // become SessionOptions' max_tokens, narrator_max_tokens and summary_max_tokens; the models and
    // efforts go into each role's AnthropicConfig (RoleBackends).
    ChosenRoles roles = default_roles();
};
// Checks the experience, refuses one with more than one player character (play is for one person at
// a terminal), makes the three Anthropic backends (RoleBackends), and runs play_and_report with their
// tallies added up.
int run_play(const PlayOptions& opts, Input& in, Output& out);

// The session play and a live serve run: the one saved in opts.save, continued if
// <save>/header.json exists (`continued` is then set true), else a new one saved there with
// opts.seed or a random seed (`continued` set false). The budget numbers and the three reply limits
// of `opts` hold for both. Throws what Session's constructor and Session::resume throw, SaveError
// above all.
Session open_session(const Game& game, ModelRoles roles, const PlayOptions& opts, bool& continued);
// As above, with `model` playing all three roles.
Session open_session(const Game& game, ModelBackend& model, const PlayOptions& opts, bool& continued);

// The console itself, once the experience is checked and the backends made: opens or continues the
// save, then plays a turn for each line the player types, as the one player character. It is only
// ever given an experience with one. Tests run it with the scripted backend.
int play_session(const Game& game, ModelRoles roles, const PlayOptions& opts, Input& in, Output& out);
// As above, with `model` playing all three roles.
int play_session(const Game& game, ModelBackend& model, const PlayOptions& opts, Input& in, Output& out);

// play_session, then, whatever came of it, usage_line(usage()) on a line of its own if it counts a
// call. `usage` is called after the session, so it may add up tallies that grew as the backends were
// called. Returns play_session's code.
int play_and_report(const Game& game, ModelRoles roles, const std::function<AnthropicUsage()>& usage,
                    const PlayOptions& opts, Input& in, Output& out);
// As above, with `model` playing all three roles and `usage` read after the session.
int play_and_report(const Game& game, ModelBackend& model, const AnthropicUsage& usage, const PlayOptions& opts,
                    Input& in, Output& out);

// "Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it),
// <output> output tokens." on one line, with "1 call" for one; <input> is the whole prompt, so the sum
// of the tally's input_tokens, cache_write_tokens and cache_read_tokens. For a live session the tally
// is the three role backends' added up (add_usage).
std::string usage_line(const AnthropicUsage& usage);

// Two tallies added up, figure by figure, each held at the largest 64-bit count (and calls at the
// largest int) instead of overflowing, as a backend holds its own.
AnthropicUsage add_usage(const AnthropicUsage& a, const AnthropicUsage& b);

struct ServeOptions {
    PlayOptions play;                  // the experience, and for a live session its save and options
    std::filesystem::path scripted;    // --scripted: the test case; empty for a live session
    std::string scripted_text;         // the test case as given, for messages
    bool stats = false;                // --stats
};

// mythosline serve: starts the session (live against the Anthropic backend, or scripted on a test
// case), then runs serve_session. Messages go to `out`; text for people (problems, the reason a
// session could not start, a live session's usage_line once it has made a call, --stats) to `err`.
// Never throws. Returns the exit code.
int run_serve(const ServeOptions& opts, Input& in, Output& out, Output& err);

// Why a session cannot start (design section 15, D-113; BRIEF-S7-10, choice 8), for a front-end to act
// on: each has one fixed word, the `reason` of the failed error sent in place of ready, whose text is
// for people.
enum class StartReason {
    Experience,         // the experience is not there, or has problems
    ExperienceChanged,  // its files are not the ones the save was made with
    SaveOlder,          // the save is in a format older than this engine plays
    SaveNewer,          // the save is in a format newer than this engine knows
    SaveOpen,           // another program has the save open
    SaveUnreadable,     // the save is damaged, or is not a save
    NoKey,              // ANTHROPIC_API_KEY is not set
    TestCase,           // --scripted names no test case, one with problems, or one that cannot be served
    Other,              // anything else, a build with no Anthropic backend included
};
const char* reason_word(StartReason reason);  // such as "experience_changed"
// The reason a save that cannot be used gives, from SaveError::why.
StartReason reason_of(SaveProblem problem);

// A serve session, or a chronicle, that cannot start for `reason`, found before run_serve or run_chronicle
// is called (the paths from the command line): `text` on `err` and one error of kind failed on `out`, as
// both answer a start failure of their own. Never throws. Returns 1.
int serve_not_started(Output& out, Output& err, StartReason reason, const std::string& text) noexcept;

// The message loop once the session is made, at protocol 3: sends ready and state; plays a new
// session's opening, when Session::needs_opening (BRIEF-S6-13); then plays a turn for each turn
// message, records or rewrites a turn for each correct message (BRIEF-S6-14) and plays the turn that
// waits again for each retry message (BRIEF-S7-10), until the input ends or a closing has been played
// (returns 0), or the session fails (returns 1). A turn that is put back, an opening or a closing
// included, ends nothing.
// Every message but an error is sent once to each player who may see it (design section 17), in the
// order of game.players, naming that player as its viewer. If `slowest` is not null, raises it to
// the longest turn. Tests run it with the scripted backend.
int serve_session(const Game& game, Session& session, bool continued, Input& in, Output& out,
                  std::chrono::steady_clock::duration* slowest = nullptr);

}  // namespace engine::cli
