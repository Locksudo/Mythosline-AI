// The command-line program (BRIEF-S1-09): reads the arguments and runs one subcommand. main.cpp
// gives it the program's two streams; tests call it with strings (BRIEF-S6-11).
//
//   mythosline validate <experience> [--only <directory>] [--strict]
//   mythosline test <experience> [--only <directory>] [--stats]
//   mythosline play <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>]
//               [--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>]
//   mythosline serve <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>]
//                [--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>] [--stats]
//   mythosline serve <experience> --scripted <test case> [--stats]
//   mythosline snapshot <experience>
//   mythosline owns <experience> --as <owner> [--since <snapshot>]
//   mythosline corrections <save>
//   mythosline carry <experience> --from <save> [--to <new save>]
//   mythosline chronicle <experience> <save> [--as <player> | --storyteller]
//   mythosline describe <experience>
//   mythosline check-key [--model [<role>=]<name>]...
//   mythosline --version
//   mythosline --help
//
// Exit codes: 0 no problems, 1 problems (or a failed test or session, for validate --strict a
// warning, for owns a path outside the owner's part, a save that carry cannot carry over or chronicle
// cannot read, or a key that check-key finds is not accepted), 2 a usage error. A usage error is one
// line on standard error, and nothing goes to standard output. Otherwise everything goes to standard
// output, except that serve and chronicle write only their messages there and their text for people to
// standard error (BRIEF-S3-05, BRIEF-S7-12), describe writes only its line of JSON there and any
// problems to standard error, and snapshot and owns write why they could not read a file to standard
// error (BRIEF-S5-03).
//
// --model, --effort and --reply-tokens may each be given more than once: once for every role and
// once for each role named before an equals sign (BRIEF-S6-11, roles.hpp).
#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/game.hpp"
#include "engine/save.hpp"
#include "messages.hpp"
#include "platform.hpp"
#include "roles.hpp"

namespace engine::cli {

namespace {

const char* const kValidateUsage = "mythosline validate <experience> [--only <directory>] [--strict]";
const char* const kTestUsage = "mythosline test <experience> [--only <directory>] [--stats]";
const char* const kPlayUsage =
    "mythosline play <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>] "
    "[--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>]";
const char* const kServeLiveUsage =
    "mythosline serve <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>] "
    "[--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>] [--stats]";
const char* const kServeScriptedUsage = "mythosline serve <experience> --scripted <test case> [--stats]";
const char* const kVersionUsage = "mythosline --version";
const char* const kAnyUsage =
    "mythosline validate|test|play|serve|snapshot|owns|carry|chronicle|describe <experience> [options], or "
    "mythosline --help";

// The usage of a subcommand, or "" if there is no such subcommand.
std::string usage_of(const std::string& command) {
    if (command == "validate") return kValidateUsage;
    if (command == "test") return kTestUsage;
    if (command == "play") return kPlayUsage;
    if (command == "serve") return std::string(kServeLiveUsage) + ", or " + kServeScriptedUsage;
    if (command == "snapshot") return kSnapshotUsage;
    if (command == "owns") return kOwnsUsage;
    if (command == "corrections") return kCorrectionsUsage;
    if (command == "carry") return kCarryUsage;
    if (command == "chronicle") return kChronicleUsage;
    if (command == "describe") return kDescribeUsage;
    if (command == "check-key") return kCheckKeyUsage;
    return "";
}

int usage_error(Output& err, const std::string& reason, const std::string& usage) {
    err.line("mythosline: " + reason + "; usage: " + usage);
    return 2;
}

void print_help(Output& out) {
    out.line(std::string("usage: ") + kValidateUsage);
    out.line(std::string("       ") + kTestUsage);
    out.line(std::string("       ") + kPlayUsage);
    out.line(std::string("       ") + kServeLiveUsage);
    out.line(std::string("       ") + kServeScriptedUsage);
    out.line(std::string("       ") + kSnapshotUsage);
    out.line(std::string("       ") + kOwnsUsage);
    out.line(std::string("       ") + kCorrectionsUsage);
    out.line(std::string("       ") + kCarryUsage);
    out.line(std::string("       ") + kChronicleUsage);
    out.line(std::string("       ") + kDescribeUsage);
    out.line(std::string("       ") + kCheckKeyUsage);
    out.line("       mythosline --version");
    out.line("       mythosline --help");
    out.line("");
    out.line("validate  check an experience without running it; each problem is printed as");
    out.line("          file:line:column: message, each warning (something probably a mistake that");
    out.line("          does not stop it working) as file:line:column: warning: message, then a count");
    out.line("test      run the experience's test cases (any .toml under a directory named tests)");
    out.line("          with fixed dice and canned model replies, without a network");
    out.line("play      play an experience with one player character at this console, against the");
    out.line("          Anthropic backend, with the API key in ANTHROPIC_API_KEY. Type /quit to stop,");
    out.line("          /close to end the session with its closing turn, /correct [turn] <note> to correct");
    out.line("          a turn, or /retry to play again a turn the model never answered");
    out.line("serve     run one session for a front-end, which sends and receives JSON messages, one");
    out.line("          per line, on standard input and output; against the Anthropic backend, or with");
    out.line("          --scripted on a test case's dice and canned replies, without a network");
    out.line("snapshot  write the hash and path of every file in the experience, one per line, for");
    out.line("          owns --since to compare against; keep it outside the experience");
    out.line("owns      report every changed path outside one owner's part of the experience, by");
    out.line("          experience.toml's [owners] table as it stands now; the changed paths are read");
    out.line("          from standard input, one per line, or worked out with --since");
    out.line("corrections");
    out.line("          list every correction recorded in a save, by turn: who made it, its note and");
    out.line("          whether it played the turn again; and every narration flag, as a candidate");
    out.line("          correction. It reads the save alone and changes nothing");
    out.line("carry     make a new save from an old one, so that a chronicle goes on after its experience's");
    out.line("          files, or the save format, have changed: what play changed is kept, and the rest");
    out.line("          comes from the files as they now stand. It prints what is missing, left out, or kept");
    out.line("          against a changed file. The old save is only read");
    out.line("chronicle write a saved chronicle, story included, as one player may see it, or the Storyteller,");
    out.line("          as JSON messages of the shapes serve sends, one per line. The save is only read, and");
    out.line("          may be one that is being played");
    out.line("describe  write what values the experience's entities have, with their types and limits, as");
    out.line("          one line of JSON");
    out.line("check-key ask the provider whether it accepts the API key in ANTHROPIC_API_KEY, and whether the");
    out.line("          key may use the roles' models, and print accepted, refused or unreachable, and why.");
    out.line("          It sends no prompt");
    out.line("");
    out.line("--version             print this program's version, and the versions of the front-end API and the save");
    out.line("                      format it writes, on one line; nothing else may be given with it");
    out.line("--only <directory>    validate: report only the problems in files under this directory");
    out.line("                      of the experience; test: run only the test cases under it");
    out.line("--strict              validate: fail on any warning printed, as on a problem");
    out.line("--stats               test: after the summary, print the peak memory and the slowest turn;");
    out.line("                      serve: write them to standard error when the session ends");
    out.line("--save <directory>    where the session is saved; a save already there is continued");
    out.line("--seed <n>            the dice seed of a new session (default: a random one)");
    const ChosenRoles d = default_roles();
    out.line("--model [<role>=]<id> the Anthropic model, for every role or for the role named before '='");
    out.line("                      (default: " + d.thinker.model + " for every role)");
    out.line("--effort [<role>=]<level>");
    out.line("                      how deeply the model reasons: low, medium, high, xhigh or max, for every");
    out.line("                      role or for the role named (default: thinker " + d.thinker.effort + ", narrator " +
             d.narrator.effort + ",");
    out.line("                      summary " + d.summary.effort + ")");
    out.line("--reply-tokens [<role>=]<n>");
    out.line("                      the longest reply in tokens, its reasoning included, from 1 to 1000000, for");
    out.line("                      every role or for the role named (default: thinker " +
             std::to_string(d.thinker.reply_tokens) + ", narrator " + std::to_string(d.narrator.reply_tokens) +
             ",");
    out.line("                      summary " + std::to_string(d.summary.reply_tokens) + ")");
    out.line("--context-tokens <n>  the context budget per model call, in tokens (default: the experience's, else " +
             std::to_string(engine::kDefaultContextTokens) + ")");
    out.line("--session-tokens <n>  the most tokens a session may use (default: the experience's, else no limit)");
    out.line("--scripted <test case>");
    out.line("                      serve: play the session on this test case's dice and canned replies");
    out.line("--as <owner>          owns: the owner whose part every changed path must be in, as the");
    out.line("                      owners table names it");
    out.line("--as <player>         chronicle: the player character whose player's view to write, such as");
    out.line("                      character.player; not needed when there is only one");
    out.line("--storyteller         chronicle: write the Storyteller's view, which hides nothing and so gives");
    out.line("                      the story's secrets away");
    out.line("--since <snapshot>    owns: take as changed every file added, removed or changed since this");
    out.line("                      snapshot, instead of reading the paths from standard input");
    out.line("--from <save>         carry: the save to carry over");
    out.line("--to <new save>       carry: where the new save is written, a directory that does not exist or is");
    out.line("                      empty; without it, carry only prints its report");
    out.line("");
    out.line("The roles, in play and serve: the thinker plays the turn and calls the tools, the narrator writes");
    out.line("what the players read, and the summary folds old turns into the session's summary. --model,");
    out.line("--effort and --reply-tokens may each be given once for every role and once for each role, and a");
    out.line("role's own value wins. check-key takes --model in the same way.");
    out.line("");
    out.line("Exit codes: 0 no problems, 1 problems, a failed test or a failed session, a warning with");
    out.line("--strict, a path outside the owner's part, a save that cannot be carried over or read, or a key");
    out.line("that is not accepted, 2 a usage error.");
}

// A whole number from 0 to 2^64 - 1, digits only.
std::optional<std::uint64_t> read_seed(const std::string& text) {
    if (text.empty()) return std::nullopt;
    for (char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
    }
    std::uint64_t n = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, n);
    if (ec != std::errc() || ptr != end) return std::nullopt;
    return n;
}

// A whole number from `least` to 2^63 - 1, digits only: a token count.
std::optional<std::int64_t> read_tokens(const std::string& text, std::int64_t least) {
    if (text.empty()) return std::nullopt;
    for (char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
    }
    std::int64_t n = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, n);
    if (ec != std::errc() || ptr != end || n < least) return std::nullopt;
    return n;
}

const std::int64_t kLeastContextTokens = 1000;  // SessionOptions::context_tokens
const std::int64_t kLeastSessionTokens = 1;     // SessionOptions::session_tokens

// The usage error for a token count that read_tokens refuses.
std::string tokens_reason(const char* option, std::int64_t least, const std::string& text) {
    return std::string("'") + option + "' needs a whole number from " + std::to_string(least) +
           " to 9223372036854775807, not '" + text + "'";
}

struct Arguments {
    std::string command;
    std::optional<std::string> experience;
    std::optional<std::string> only;
    std::optional<std::string> save;   // --save, or chronicle's second argument
    std::optional<std::string> seed;
    RoleOptions roles;    // --model, --effort and --reply-tokens, each value in the order given
    ChosenRoles chosen;   // worked out from `roles` once parse has checked them
    std::optional<std::string> context_tokens;
    std::optional<std::string> session_tokens;
    std::optional<std::string> scripted;
    std::optional<std::string> as;     // owns, chronicle
    std::optional<std::string> since;  // owns
    std::optional<std::string> from;   // carry
    std::optional<std::string> to;     // carry
    bool stats = false;
    bool strict = false;       // validate
    bool storyteller = false;  // chronicle
};

// Fills `args` from argv; returns "" or the reason for a usage error.
std::string parse(const std::vector<std::string>& argv, Arguments& args) {
    args.command = argv[0];
    const bool serve = args.command == "serve";
    const bool play = args.command == "play" || serve;  // serve takes play's options
    const bool owns = args.command == "owns";
    const bool carry = args.command == "carry";
    const bool chronicle = args.command == "chronicle";
    const bool check_key = args.command == "check-key";
    for (std::size_t i = 1; i < argv.size(); ++i) {
        const std::string& a = argv[i];
        std::optional<std::string>* slot = nullptr;
        std::vector<std::string>* list = nullptr;  // an option that may be given more than once
        if (a == "--only" && (args.command == "validate" || args.command == "test")) {
            slot = &args.only;
        } else if (a == "--save" && play) {
            slot = &args.save;
        } else if (a == "--seed" && play) {
            slot = &args.seed;
        } else if (a == "--model" && (play || check_key)) {
            list = &args.roles.model;
        } else if (a == "--effort" && play) {
            list = &args.roles.effort;
        } else if (a == "--reply-tokens" && play) {
            list = &args.roles.reply_tokens;
        } else if (a == "--context-tokens" && play) {
            slot = &args.context_tokens;
        } else if (a == "--session-tokens" && play) {
            slot = &args.session_tokens;
        } else if (a == "--scripted" && serve) {
            slot = &args.scripted;
        } else if (a == "--as" && (owns || chronicle)) {
            slot = &args.as;
        } else if (a == "--since" && owns) {
            slot = &args.since;
        } else if (a == "--from" && carry) {
            slot = &args.from;
        } else if (a == "--to" && carry) {
            slot = &args.to;
        } else if (a == "--stats" && (args.command == "test" || serve)) {
            if (args.stats) return "'--stats' is given twice";
            args.stats = true;
            continue;
        } else if (a == "--strict" && args.command == "validate") {
            if (args.strict) return "'--strict' is given twice";
            args.strict = true;
            continue;
        } else if (a == "--storyteller" && chronicle) {
            if (args.storyteller) return "'--storyteller' is given twice";
            args.storyteller = true;
            continue;
        } else if (!a.empty() && a[0] == '-') {
            return "unknown option '" + a + "'";
        } else {
            std::optional<std::string>& path = chronicle && args.experience ? args.save : args.experience;
            if (path || check_key) return "unexpected argument '" + a + "'";
            path = a;
            continue;
        }
        if (list != nullptr) {
            // Given twice for one role, or for every role, is choose_roles' to find.
            if (i + 1 >= argv.size()) return "'" + a + "' needs a value";
            list->push_back(argv[++i]);
            continue;
        }
        if (*slot) return "'" + a + "' is given twice";
        if (i + 1 >= argv.size()) return "'" + a + "' needs a value";
        *slot = argv[++i];
    }

    if (check_key) return choose_roles(args.roles, args.chosen);
    if (!args.experience) return args.command == "corrections" ? "missing <save>" : "missing <experience>";
    if (chronicle) {
        if (!args.save) return "missing <save>";
        if (args.as && args.storyteller) return "'--storyteller' cannot be given with '--as'";
        return "";
    }
    if (args.only) {
        while (!args.only->empty() && args.only->back() == '/') args.only->pop_back();  // a trailing '/' is ignored
        if (args.only->empty()) return "'--only' needs a directory of the experience";
    }
    if (owns) {
        if (!args.as) return "owns needs '--as <owner>'";
        if (args.since && args.since->empty()) return "'--since' needs a snapshot";
        return "";
    }
    if (carry) {
        if (!args.from) return "carry needs '--from <save>'";
        if (args.from->empty()) return "'--from' needs a save";
        if (args.to && args.to->empty()) return "'--to' needs a directory";
        return "";
    }
    if (serve) {
        if (!args.save && !args.scripted) return "serve needs '--save <directory>' or '--scripted <test case>'";
        if (args.scripted) {
            // The test case decides each of these (D-042), and a scripted session has no model to choose
            // for any role (BRIEF-S6-11).
            const std::pair<const char*, bool> decided[] = {
                {"--save", args.save.has_value()},
                {"--seed", args.seed.has_value()},
                {"--model", !args.roles.model.empty()},
                {"--effort", !args.roles.effort.empty()},
                {"--reply-tokens", !args.roles.reply_tokens.empty()},
                {"--context-tokens", args.context_tokens.has_value()},
                {"--session-tokens", args.session_tokens.has_value()},
            };
            for (const auto& [option, given] : decided) {
                if (given) return std::string("'--scripted' cannot be given with '") + option + "'";
            }
            if (args.scripted->empty()) return "'--scripted' needs a test case";
            return "";
        }
    }
    if (play) {
        if (!args.save) return "play needs '--save <directory>'";
        if (args.save->empty()) return "'--save' needs a directory";
        if (args.seed && !read_seed(*args.seed)) {
            return "'--seed' needs a whole number from 0 to 18446744073709551615, not '" + *args.seed + "'";
        }
        // Each role's model, effort and reply limit, before the budget numbers (BRIEF-S6-11, choice 3).
        const std::string roles_reason = choose_roles(args.roles, args.chosen);
        if (!roles_reason.empty()) return roles_reason;
        if (args.context_tokens && !read_tokens(*args.context_tokens, kLeastContextTokens)) {
            return tokens_reason("--context-tokens", kLeastContextTokens, *args.context_tokens);
        }
        if (args.session_tokens && !read_tokens(*args.session_tokens, kLeastSessionTokens)) {
            return tokens_reason("--session-tokens", kLeastSessionTokens, *args.session_tokens);
        }
    }
    return "";
}

// The experience and play's options, as parse has checked them; the save is empty if none is given.
PlayOptions play_options(const Arguments& args) {
    PlayOptions opts;
    opts.experience = std::filesystem::path(*args.experience);
    if (args.save) {
        opts.save = std::filesystem::path(*args.save);
        opts.save_text = *args.save;
    }
    if (args.seed) opts.seed = read_seed(*args.seed);
    opts.roles = args.chosen;
    if (args.context_tokens) opts.context_tokens = read_tokens(*args.context_tokens, kLeastContextTokens);
    if (args.session_tokens) opts.session_tokens = read_tokens(*args.session_tokens, kLeastSessionTokens);
    return opts;
}

// serve keeps every failure inside its messages, since its standard output carries messages only:
// an argument that cannot be made a path (on Windows, one whose bytes are not UTF-8) is a session
// that cannot start, answered as run_serve answers its own.
int serve_command(const Arguments& args, Output& out, Output& err) {
    platform::ignore_broken_pipe();  // a front-end that has gone does not stop the turns already sent
    ServeOptions opts;
    StartReason reason = StartReason::Experience;  // what the path being made is for
    try {
        opts.play.experience = std::filesystem::path(*args.experience);
        reason = StartReason::Other;  // the save's
        opts.play = play_options(args);
        if (args.scripted) {
            reason = StartReason::TestCase;
            opts.scripted = std::filesystem::path(*args.scripted);
            opts.scripted_text = *args.scripted;
        }
    } catch (const std::exception& e) {
        return serve_not_started(out, err, reason, e.what());
    } catch (...) {
        return serve_not_started(out, err, reason, "the session stopped on an unexpected error");
    }
    opts.stats = args.stats;
    StdInput in;
    return run_serve(opts, in, out, err);  // catches everything itself
}

// snapshot and owns keep their standard output for what they report, so every failure goes to
// standard error: an argument that cannot be made a path (on Windows, one whose bytes are not
// UTF-8) is a directory or snapshot that cannot be read, and anything thrown is caught here.
int snapshot_command(const Arguments& args, Output& out, Output& err) {
    try {
        std::filesystem::path experience;
        try {
            experience = std::filesystem::path(*args.experience);
        } catch (const std::exception& e) {
            err.line("mythosline: cannot read '" + *args.experience + "': " + e.what());
            return 1;
        }
        return run_snapshot(experience, out, err);
    } catch (const std::exception& e) {
        err.line(std::string("mythosline: ") + e.what());
    } catch (...) {
        err.line("mythosline: the program stopped on an unexpected error");
    }
    return 1;
}

int owns_command(const Arguments& args, Output& out, Output& err) {
    try {
        OwnsOptions opts;
        opts.owner = *args.as;
        if (args.since) {
            opts.since_text = *args.since;
            try {
                opts.since = std::filesystem::path(*args.since);
            } catch (const std::exception& e) {
                return usage_error(err, "cannot read '" + *args.since + "': " + e.what(), kOwnsUsage);
            }
        }
        try {
            opts.experience = std::filesystem::path(*args.experience);
        } catch (const std::exception& e) {
            err.line("mythosline: cannot read '" + *args.experience + "': " + e.what());
            return 1;
        }
        StdInput in;  // not read with --since
        return run_owns(opts, in, out, err);
    } catch (const std::exception& e) {
        err.line(std::string("mythosline: ") + e.what());
    } catch (...) {
        err.line("mythosline: the program stopped on an unexpected error");
    }
    return 1;
}

int carry_command(const Arguments& args, Output& out) {
    CarryOptions opts;
    opts.experience = std::filesystem::path(*args.experience);
    opts.from = std::filesystem::path(*args.from);
    if (args.to) {
        opts.to = std::filesystem::path(*args.to);
        opts.to_text = *args.to;
    }
    return run_carry(opts, out);
}

// chronicle keeps every failure inside its messages, as serve does.
int chronicle_command(const Arguments& args, Output& out, Output& err) {
    ChronicleOptions opts;
    StartReason reason = StartReason::Experience;  // what the path being made is for
    try {
        opts.experience = std::filesystem::path(*args.experience);
        reason = StartReason::SaveUnreadable;
        opts.save = std::filesystem::path(*args.save);
    } catch (const std::exception& e) {
        return serve_not_started(out, err, reason, e.what());
    }
    opts.as = args.as;
    opts.storyteller = args.storyteller;
    return run_chronicle(opts, out, err);
}

// describe keeps its standard output for the description, so every failure goes to standard error.
int describe_command(const Arguments& args, Output& out, Output& err) {
    try {
        return run_describe(std::filesystem::path(*args.experience), out, err);
    } catch (const std::exception& e) {
        err.line(e.what());
    }
    return 1;
}

int run(const Arguments& args, Output& out, Output& err) {
    if (args.command == "serve") return serve_command(args, out, err);  // before any path is made
    if (args.command == "snapshot") return snapshot_command(args, out, err);
    if (args.command == "owns") return owns_command(args, out, err);
    if (args.command == "carry") return carry_command(args, out);
    if (args.command == "chronicle") return chronicle_command(args, out, err);
    if (args.command == "describe") return describe_command(args, out, err);
    if (args.command == "check-key") return run_check_key(args.chosen, anthropic_check_key, out);
    const std::filesystem::path experience(*args.experience);
    const std::string only = args.only ? *args.only : std::string();
    if (args.command == "validate") return run_validate(experience, only, out, args.strict);
    if (args.command == "corrections") return run_corrections(experience, out);  // the save
    if (args.command == "test") return run_tests(experience, only, args.stats, out);

    StdInput in;
    return run_play(play_options(args), in, out);
}

}  // namespace

int run_command_line(const std::vector<std::string>& argv_list, Output& out, Output& err) {
    if (std::find(argv_list.begin(), argv_list.end(), "--version") != argv_list.end()) {
        if (argv_list.size() > 1) return usage_error(err, "'--version' cannot be given with anything else", kVersionUsage);
        out.line("mythosline " ENGINE_VERSION " (protocol " + std::to_string(kProtocol) + ", save format " +
                 std::to_string(kSaveFormat) + ")");
        out.flush();
        return 0;
    }
    for (const std::string& a : argv_list) {
        if (a == "--help") {
            print_help(out);
            out.flush();
            return 0;
        }
    }
    if (argv_list.empty()) return usage_error(err, "no subcommand", kAnyUsage);

    const std::string& command = argv_list[0];
    const std::string usage = usage_of(command);
    if (usage.empty()) return usage_error(err, "unknown subcommand '" + command + "'", kAnyUsage);

    Arguments args;
    const std::string reason = parse(argv_list, args);
    if (!reason.empty()) return usage_error(err, reason, usage);

    try {
        const int code = run(args, out, err);
        out.flush();
        return code;
    } catch (const std::exception& e) {  // the experience is not a readable directory, above all
        out.line(e.what());
        out.flush();
        return 1;
    } catch (...) {
        out.line("the program stopped on an unexpected error");
        out.flush();
        return 1;
    }
}

}  // namespace engine::cli
