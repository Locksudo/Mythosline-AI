// The command-line program (BRIEF-S1-09): reads the arguments and runs one subcommand.
//
//   engine validate <experience> [--only <directory>]
//   engine test <experience> [--only <directory>] [--stats]
//   engine play <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>]
//               [--session-tokens <n>]
//   engine --help
//
// Exit codes: 0 no problems, 1 problems (or a failed test), 2 a usage error. A usage error is one
// line on standard error; everything else goes to standard output.
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/game.hpp"

namespace {

using namespace engine::cli;

const char* const kValidateUsage = "engine validate <experience> [--only <directory>]";
const char* const kTestUsage = "engine test <experience> [--only <directory>] [--stats]";
const char* const kPlayUsage =
    "engine play <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] "
    "[--session-tokens <n>]";
const char* const kAnyUsage = "engine validate|test|play <experience> [options], or engine --help";

int usage_error(Output& err, const std::string& reason, const char* usage) {
    err.line("engine: " + reason + "; usage: " + usage);
    return 2;
}

void print_help(Output& out) {
    out.line(std::string("usage: ") + kValidateUsage);
    out.line(std::string("       ") + kTestUsage);
    out.line(std::string("       ") + kPlayUsage);
    out.line("       engine --help");
    out.line("");
    out.line("validate  check an experience without running it; each problem is printed as");
    out.line("          file:line:column: message, then a count");
    out.line("test      run the experience's test cases (any .toml under a directory named tests)");
    out.line("          with fixed dice and canned model replies, without a network");
    out.line("play      play the experience at this console against the Anthropic backend, with");
    out.line("          the API key in ANTHROPIC_API_KEY; type /quit to stop");
    out.line("");
    out.line("--only <directory>    validate: report only the problems in files under this directory");
    out.line("                      of the experience; test: run only the test cases under it");
    out.line("--stats               after the summary, print the peak memory and the slowest turn");
    out.line("--save <directory>    where the session is saved; a save already there is continued");
    out.line("--seed <n>            the dice seed of a new session (default: a random one)");
    out.line("--model <id>          the Anthropic model (default: " + engine::AnthropicConfig().model + ")");
    out.line("--context-tokens <n>  the context budget per model call, in tokens (default: the experience's, else " +
             std::to_string(engine::kDefaultContextTokens) + ")");
    out.line("--session-tokens <n>  the most tokens a session may use (default: the experience's, else no limit)");
    out.line("");
    out.line("Exit codes: 0 no problems, 1 problems or a failed test, 2 a usage error.");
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
    std::optional<std::string> save;
    std::optional<std::string> seed;
    std::optional<std::string> model;
    std::optional<std::string> context_tokens;
    std::optional<std::string> session_tokens;
    bool stats = false;
};

// Fills `args` from argv; returns "" or the reason for a usage error.
std::string parse(const std::vector<std::string>& argv, Arguments& args) {
    args.command = argv[0];
    const bool play = args.command == "play";
    for (std::size_t i = 1; i < argv.size(); ++i) {
        const std::string& a = argv[i];
        std::optional<std::string>* slot = nullptr;
        if (a == "--only" && !play) {
            slot = &args.only;
        } else if (a == "--save" && play) {
            slot = &args.save;
        } else if (a == "--seed" && play) {
            slot = &args.seed;
        } else if (a == "--model" && play) {
            slot = &args.model;
        } else if (a == "--context-tokens" && play) {
            slot = &args.context_tokens;
        } else if (a == "--session-tokens" && play) {
            slot = &args.session_tokens;
        } else if (a == "--stats" && args.command == "test") {
            if (args.stats) return "'--stats' is given twice";
            args.stats = true;
            continue;
        } else if (!a.empty() && a[0] == '-') {
            return "unknown option '" + a + "'";
        } else {
            if (args.experience) return "unexpected argument '" + a + "'";
            args.experience = a;
            continue;
        }
        if (*slot) return "'" + a + "' is given twice";
        if (i + 1 >= argv.size()) return "'" + a + "' needs a value";
        *slot = argv[++i];
    }

    if (!args.experience) return "missing <experience>";
    if (args.only) {
        while (!args.only->empty() && args.only->back() == '/') args.only->pop_back();  // a trailing '/' is ignored
        if (args.only->empty()) return "'--only' needs a directory of the experience";
    }
    if (play) {
        if (!args.save) return "play needs '--save <directory>'";
        if (args.save->empty()) return "'--save' needs a directory";
        if (args.seed && !read_seed(*args.seed)) {
            return "'--seed' needs a whole number from 0 to 18446744073709551615, not '" + *args.seed + "'";
        }
        if (args.model && args.model->empty()) return "'--model' needs a model ID";
        if (args.context_tokens && !read_tokens(*args.context_tokens, kLeastContextTokens)) {
            return tokens_reason("--context-tokens", kLeastContextTokens, *args.context_tokens);
        }
        if (args.session_tokens && !read_tokens(*args.session_tokens, kLeastSessionTokens)) {
            return tokens_reason("--session-tokens", kLeastSessionTokens, *args.session_tokens);
        }
    }
    return "";
}

int run(const Arguments& args, Output& out) {
    const std::filesystem::path experience(*args.experience);
    const std::string only = args.only ? *args.only : std::string();
    if (args.command == "validate") return run_validate(experience, only, out);
    if (args.command == "test") return run_tests(experience, only, args.stats, out);

    PlayOptions opts;
    opts.experience = experience;
    opts.save = std::filesystem::path(*args.save);
    opts.save_text = *args.save;
    if (args.seed) opts.seed = read_seed(*args.seed);
    opts.model = args.model;
    if (args.context_tokens) opts.context_tokens = read_tokens(*args.context_tokens, kLeastContextTokens);
    if (args.session_tokens) opts.session_tokens = read_tokens(*args.session_tokens, kLeastSessionTokens);
    StdInput in;
    return run_play(opts, in, out);
}

}  // namespace

int main(int argc, char** argv) {
    StdOutput out(1);
    StdOutput err(2);
    const std::vector<std::string> argv_list(argv + (argc > 0 ? 1 : 0), argv + (argc > 0 ? argc : 0));
    for (const std::string& a : argv_list) {
        if (a == "--help") {
            print_help(out);
            return 0;
        }
    }
    if (argv_list.empty()) return usage_error(err, "no subcommand", kAnyUsage);

    const std::string& command = argv_list[0];
    const char* usage = command == "validate" ? kValidateUsage
                        : command == "test"   ? kTestUsage
                        : command == "play"   ? kPlayUsage
                                              : nullptr;
    if (usage == nullptr) return usage_error(err, "unknown subcommand '" + command + "'", kAnyUsage);

    Arguments args;
    const std::string reason = parse(argv_list, args);
    if (!reason.empty()) return usage_error(err, reason, usage);

    try {
        const int code = run(args, out);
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
