// A model, an effort and a reply limit for each role (BRIEF-S6-11; design sections 11 and 13): the
// settings choose_roles works out from --model, --effort and --reply-tokens, defaults filled in; the
// mistakes `mythosline play` and `mythosline serve` report for them, in their words, with exit code 2, and
// their refusal alongside --scripted; --help; the reply limits reaching the session for each role; and
// the Model use: line adding up the three backends. The command line is run in-process through
// run_command_line, as main() runs it, and never gets as far as the API key or standard input: every
// run is given an experience that stops it before either (play: fixtures/table, which has two player
// characters; serve: fixtures/broken_ref, which has a problem; serve --scripted: a test case that does
// not exist), so that a usage error the command line failed to find would fail the test, never make a
// call or wait for input. Runs from tests/cli.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "check.hpp"
#include "cli.hpp"
#include "engine/anthropic_backend.hpp"
#include "engine/scripted_backend.hpp"
#include "roles.hpp"

namespace fs = std::filesystem;
using namespace engine;
using namespace engine::cli;

namespace {

class StringOutput : public Output {
public:
    std::string text;
    void write(std::string_view s) override { text += s; }
};

// An empty path under this test's own folder of the build tree, which main() removes at the end.
fs::path fresh_dir(const std::string& name) {
    const fs::path dir = fs::path(CLI_TEST_TMP) / name;
    fs::remove_all(dir);
    fs::create_directories(dir.parent_path());
    return dir;
}

bool contains(const std::string& text, std::string_view part) {
    return text.find(part) != std::string::npos;
}

bool same(const RoleSettings& a, const RoleSettings& b) {
    return a.model == b.model && a.effort == b.effort && a.reply_tokens == b.reply_tokens;
}

// One role's three settings, checked where the test names them.
#define CHECK_ROLE(got, want_model, want_effort, want_tokens) \
    do {                                                      \
        CHECK_EQ((got).model, std::string(want_model));       \
        CHECK_EQ((got).effort, std::string(want_effort));     \
        CHECK_EQ((got).reply_tokens, (want_tokens));          \
    } while (false)

const char* const kOpus = "claude-opus-5-5";
const char* const kFable = "claude-fable-5-2";
const char* const kSonnet = "claude-sonnet-5-5";

// choose_roles on the three lists, which must hold no mistake.
ChosenRoles chosen_from(std::vector<std::string> model, std::vector<std::string> effort = {},
                        std::vector<std::string> reply_tokens = {}) {
    RoleOptions given;
    given.model = std::move(model);
    given.effort = std::move(effort);
    given.reply_tokens = std::move(reply_tokens);
    ChosenRoles chosen;
    CHECK_EQ(choose_roles(given, chosen), std::string());
    return chosen;
}

// 1. No option: the defaults of choice 2.
void defaults() {
    const ChosenRoles d = default_roles();
    CHECK_ROLE(d.thinker, kOpus, "medium", 16000);
    CHECK_ROLE(d.narrator, kOpus, "low", 16000);
    CHECK_ROLE(d.summary, kOpus, "medium", 1024);

    const ChosenRoles none = chosen_from({});
    CHECK(same(none.thinker, d.thinker) && same(none.narrator, d.narrator) && same(none.summary, d.summary));

    // PlayOptions starts with them, and they are the session's own reply limits.
    const PlayOptions o;
    CHECK(same(o.roles.thinker, d.thinker) && same(o.roles.narrator, d.narrator) && same(o.roles.summary, d.summary));
    const SessionOptions s;
    CHECK_EQ(s.max_tokens, d.thinker.reply_tokens);
    CHECK_EQ(s.narrator_max_tokens, d.narrator.reply_tokens);
    CHECK_EQ(s.summary_max_tokens, d.summary.reply_tokens);
    CHECK_EQ(AnthropicConfig().model, std::string(kOpus));
}

// 2. One value for every role; 3. a value for one role in each option; 4. both, in either order.
void values() {
    const ChosenRoles fable = chosen_from({kFable});
    CHECK_ROLE(fable.thinker, kFable, "medium", 16000);
    CHECK_ROLE(fable.narrator, kFable, "low", 16000);
    CHECK_ROLE(fable.summary, kFable, "medium", 1024);

    const ChosenRoles one_each = chosen_from({"thinker=claude-fable-5-2"}, {"narrator=high"}, {"summary=2048"});
    CHECK_ROLE(one_each.thinker, kFable, "medium", 16000);
    CHECK_ROLE(one_each.narrator, kOpus, "high", 16000);
    CHECK_ROLE(one_each.summary, kOpus, "medium", 2048);

    // A role's own value wins over the value for every role, whichever was given first.
    for (const bool every_first : {true, false}) {
        auto order = [every_first](std::string every, std::string one) {
            return every_first ? std::vector<std::string>{every, one} : std::vector<std::string>{one, every};
        };
        const ChosenRoles c = chosen_from(order(kSonnet, "narrator=claude-haiku-5-5"), order("xhigh", "summary=low"),
                                          order("8000", "thinker=32000"));
        CHECK_ROLE(c.thinker, kSonnet, "xhigh", 32000);
        CHECK_ROLE(c.narrator, "claude-haiku-5-5", "xhigh", 8000);
        CHECK_ROLE(c.summary, kSonnet, "low", 8000);
    }

    // Every role named, and every role too: the value for every role is used by none of them.
    const ChosenRoles all = chosen_from({"summary=s", "x", "narrator=n", "thinker=t"}, {"max", "thinker=low"},
                                        {"1", "summary=1000000"});
    CHECK_ROLE(all.thinker, "t", "low", 1);
    CHECK_ROLE(all.narrator, "n", "max", 1);
    CHECK_ROLE(all.summary, "s", "max", 1000000);

    // Every effort word, and a model ID taken as it is: only an empty one is refused. The value is what
    // follows the first '='.
    for (const char* level : {"low", "medium", "high", "xhigh", "max"}) {
        CHECK_EQ(chosen_from({}, {level}).narrator.effort, std::string(level));
    }
    CHECK_EQ(chosen_from({"narrator=a=b"}).narrator.model, std::string("a=b"));
    CHECK_EQ(chosen_from({}, {}, {"thinker=0016000"}).thinker.reply_tokens, 16000);
}

// What choose_roles says of `given`; `chosen` must be left as it was.
std::string mistake(const RoleOptions& given) {
    ChosenRoles chosen = default_roles();
    chosen.thinker.model = "unchanged";
    const std::string reason = choose_roles(given, chosen);
    CHECK_EQ(chosen.thinker.model, std::string("unchanged"));
    return reason;
}

RoleOptions options_of(std::vector<std::string> model, std::vector<std::string> effort = {},
                       std::vector<std::string> reply_tokens = {}) {
    RoleOptions given;
    given.model = std::move(model);
    given.effort = std::move(effort);
    given.reply_tokens = std::move(reply_tokens);
    return given;
}

const std::string kNoRole = ": the roles are thinker, narrator and summary";

// The mistakes of choice 3 from choose_roles itself, and the order they are looked for in: a role
// that does not exist, then a role given twice, then the values, --model's before --effort's before
// --reply-tokens'; within one kind, --model, --effort and --reply-tokens in turn.
void mistakes() {
    CHECK_EQ(mistake(options_of({"writer=x"})), "'--model' names no role 'writer'" + kNoRole);
    CHECK_EQ(mistake(options_of({}, {"=low"})), "'--effort' names no role ''" + kNoRole);
    CHECK_EQ(mistake(options_of({}, {}, {"Summary=10"})), "'--reply-tokens' names no role 'Summary'" + kNoRole);
    CHECK_EQ(mistake(options_of({"narrator=a", "narrator=b"})), std::string("'--model' is given twice for the narrator"));
    CHECK_EQ(mistake(options_of({}, {"low", "high"})), std::string("'--effort' is given twice for every role"));
    CHECK_EQ(mistake(options_of({}, {}, {"thinker=1", "summary=2", "thinker=3"})),
             std::string("'--reply-tokens' is given twice for the thinker"));
    CHECK_EQ(mistake(options_of({""})), std::string("'--model' needs a model ID"));
    CHECK_EQ(mistake(options_of({"summary="})), std::string("'--model' needs a model ID"));
    for (const char* effort : {"adaptive", "Low", "", "narrator=none"}) {
        const std::string value = std::string(effort).rfind("narrator=", 0) == 0 ? "none" : effort;
        CHECK_EQ(mistake(options_of({}, {effort})),
                 "'--effort' must be low, medium, high, xhigh or max, not '" + value + "'");
    }
    for (const char* tokens : {"0", "1000001", "+5", "1e4", "-1", "", "99999999999999999999"}) {
        CHECK_EQ(mistake(options_of({}, {}, {std::string("summary=") + tokens})),
                 "'--reply-tokens' must be a whole number from 1 to 1000000, not '" + std::string(tokens) + "'");
    }

    // The order.
    CHECK_EQ(mistake(options_of({"x=y"}, {"bogus"})), "'--model' names no role 'x'" + kNoRole);
    CHECK_EQ(mistake(options_of({}, {"x=low"}, {"y=1"})), "'--effort' names no role 'x'" + kNoRole);
    CHECK_EQ(mistake(options_of({"a", "b"}, {"bogus"}, {"0"})), std::string("'--model' is given twice for every role"));
    CHECK_EQ(mistake(options_of({"a", "b"}, {"x=low"})), "'--effort' names no role 'x'" + kNoRole);
    CHECK_EQ(mistake(options_of({""}, {"bogus"}, {"0"})), std::string("'--model' needs a model ID"));
    CHECK_EQ(mistake(options_of({"ok"}, {"bogus"}, {"0"})),
             std::string("'--effort' must be low, medium, high, xhigh or max, not 'bogus'"));
    CHECK_EQ(mistake(options_of({"ok"}, {"low"}, {"0", "thinker=0"})),
             std::string("'--reply-tokens' must be a whole number from 1 to 1000000, not '0'"));
}

struct Run {
    int code = -1;
    std::string out;
    std::string err;
};

Run run(const std::vector<std::string>& args) {
    StringOutput out;
    StringOutput err;
    Run r;
    r.code = run_command_line(args, out, err);
    r.out = out.text;
    r.err = err.text;
    return r;
}

const std::string kPlayUsage =
    "mythosline play <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>] "
    "[--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>]";
const std::string kServeUsage =
    "mythosline serve <experience> --save <directory> [--seed <n>] [--model <id>] [--effort <level>] "
    "[--reply-tokens <n>] [--context-tokens <n>] [--session-tokens <n>] [--stats], or "
    "mythosline serve <experience> --scripted <test case> [--stats]";

// `extra` after "<command> <experience> --save <dir>", for play and for serve: exit code 2, the one
// line of `reason` on standard error, nothing on standard output, and no save made.
void refused(const std::vector<std::string>& extra, const std::string& reason) {
    for (const char* command : {"play", "serve"}) {
        const fs::path save = fresh_dir(std::string(command) + "_refused");
        const char* experience = std::string(command) == "play" ? "fixtures/table" : "fixtures/broken_ref";
        std::vector<std::string> args = {command, experience, "--save", save.string()};
        args.insert(args.end(), extra.begin(), extra.end());
        const Run r = run(args);
        const std::string usage = std::string(command) == "play" ? kPlayUsage : kServeUsage;
        CHECK_EQ(r.code, 2);
        CHECK_EQ(r.err, "mythosline: " + reason + "; usage: " + usage + "\n");
        CHECK_EQ(r.out, std::string());
        CHECK(!fs::exists(save));
    }
}

// The mistakes of choice 3, from mythosline play and mythosline serve, in their words.
void command_line_mistakes() {
    refused({"--model"}, "'--model' needs a value");
    refused({"--model", "x", "--effort"}, "'--effort' needs a value");
    refused({"--reply-tokens"}, "'--reply-tokens' needs a value");
    refused({"--model", "writer=claude-opus-5-5"}, "'--model' names no role 'writer'" + kNoRole);
    refused({"--effort", "=low"}, "'--effort' names no role ''" + kNoRole);
    refused({"--reply-tokens", "Summary=10"}, "'--reply-tokens' names no role 'Summary'" + kNoRole);
    // The brief's own case: the narrator's model given twice, refused before the API key is looked for.
    refused({"--model", "narrator=claude-sonnet-5-5", "--model", "narrator=x"},
            "'--model' is given twice for the narrator");
    refused({"--effort", "low", "--effort", "high"}, "'--effort' is given twice for every role");
    refused({"--reply-tokens", "thinker=10", "--reply-tokens", "summary=20", "--reply-tokens", "thinker=30"},
            "'--reply-tokens' is given twice for the thinker");
    refused({"--model", ""}, "'--model' needs a model ID");
    refused({"--model", "summary="}, "'--model' needs a model ID");
    refused({"--effort", "adaptive"}, "'--effort' must be low, medium, high, xhigh or max, not 'adaptive'");
    refused({"--effort", "narrator=Low"}, "'--effort' must be low, medium, high, xhigh or max, not 'Low'");
    refused({"--reply-tokens", "0"}, "'--reply-tokens' must be a whole number from 1 to 1000000, not '0'");
    refused({"--reply-tokens", "summary=1000001"},
            "'--reply-tokens' must be a whole number from 1 to 1000000, not '1000001'");
    refused({"--reply-tokens", "narrator=+5"}, "'--reply-tokens' must be a whole number from 1 to 1000000, not '+5'");

    // Their order, and their place among the other checks: after the seed's, before the budget numbers'.
    refused({"--effort", "bogus", "--model", "x=y"}, "'--model' names no role 'x'" + kNoRole);
    refused({"--reply-tokens", "0", "--model", "a", "--model", "b"}, "'--model' is given twice for every role");
    refused({"--reply-tokens", "0", "--effort", "bogus", "--model", ""}, "'--model' needs a model ID");
    refused({"--seed", "12abc", "--model", "x=y"},
            "'--seed' needs a whole number from 0 to 18446744073709551615, not '12abc'");
    refused({"--context-tokens", "5", "--model", "x=y"}, "'--model' names no role 'x'" + kNoRole);

    // The options are play's and serve's alone.
    for (const char* option : {"--model", "--effort", "--reply-tokens"}) {
        const Run r = run({"test", "fixtures/broken_ref", option, "low"});
        CHECK_EQ(r.code, 2);
        CHECK_EQ(r.err, "mythosline: unknown option '" + std::string(option) +
                            "'; usage: mythosline test <experience> [--only <directory>] [--stats]\n");
    }
}

// With --scripted, each of the three is refused as --model is, before any check of its value, in the
// fixed order of the options the test case decides.
void with_scripted() {
    const std::string missing = "fixtures/serve/scenes/tests/no_such_case.toml";
    const auto scripted = [&](const std::vector<std::string>& extra, const char* option) {
        std::vector<std::string> args = {"serve", "fixtures/serve", "--scripted", missing};
        args.insert(args.end(), extra.begin(), extra.end());
        const Run r = run(args);
        CHECK_EQ(r.code, 2);
        CHECK_EQ(r.err, "mythosline: '--scripted' cannot be given with '" + std::string(option) + "'; usage: " +
                            kServeUsage + "\n");
        CHECK_EQ(r.out, std::string());
    };
    scripted({"--model", "claude-opus-5-5"}, "--model");
    scripted({"--model", "narrator=x", "--model", "narrator=y"}, "--model");
    scripted({"--effort", "low"}, "--effort");
    scripted({"--effort", "bogus"}, "--effort");
    scripted({"--reply-tokens", "narrator=2048"}, "--reply-tokens");
    scripted({"--reply-tokens", "0"}, "--reply-tokens");
    scripted({"--reply-tokens", "5", "--effort", "low"}, "--effort");
    scripted({"--session-tokens", "5", "--reply-tokens", "5"}, "--reply-tokens");
    scripted({"--effort", "low", "--seed", "1"}, "--seed");
}

// Options with no mistake are taken: play and serve go on to the experience, and stop there, on one
// that play cannot play and one that has problems, before the API key would be looked for.
void accepted() {
    const std::vector<std::string> extra = {"--model", kFable, "--model", "narrator=claude-sonnet-5-5",
                                            "--effort", "xhigh", "--effort", "summary=max",
                                            "--reply-tokens", "1", "--reply-tokens", "summary=1000000"};
    const fs::path play_save = fresh_dir("play_accepted");
    std::vector<std::string> play = {"play", "fixtures/table", "--save", play_save.string()};
    play.insert(play.end(), extra.begin(), extra.end());
    const Run p = run(play);
    CHECK_EQ(p.code, 1);
    CHECK_EQ(p.err, std::string());
    CHECK(p.out.rfind("play is for one player, and this experience has 2 player characters", 0) == 0);
    CHECK(!fs::exists(play_save));

    const fs::path serve_save = fresh_dir("serve_accepted");
    std::vector<std::string> serve = {"serve", "fixtures/broken_ref", "--save", serve_save.string()};
    serve.insert(serve.end(), extra.begin(), extra.end());
    const Run s = run(serve);
    CHECK_EQ(s.code, 1);
    CHECK(s.out.rfind("{\"type\":\"error\",", 0) == 0);
    CHECK(contains(s.err, "the experience has problems"));
    CHECK(!fs::exists(serve_save));
}

// --help lists the three options, the roles and the defaults of choice 2.
void help() {
    for (const std::vector<std::string>& args :
         {std::vector<std::string>{"--help"}, std::vector<std::string>{"play", "--help"},
          std::vector<std::string>{"serve", "fixtures/good", "--model", "x=y", "--help"}}) {
        const Run r = run(args);
        CHECK_EQ(r.code, 0);
        CHECK_EQ(r.err, std::string());
        for (const char* part :
             {"[--model <id>] [--effort <level>] [--reply-tokens <n>]",
              "\n--model [<role>=]<id> the Anthropic model, for every role or for the role named before '='\n"
              "                      (default: claude-opus-5-5 for every role)\n",
              "\n--effort [<role>=]<level>\n"
              "                      how deeply the model reasons: low, medium, high, xhigh or max, for every\n"
              "                      role or for the role named (default: thinker medium, narrator low,\n"
              "                      summary medium)\n",
              "\n--reply-tokens [<role>=]<n>\n"
              "                      the longest reply in tokens, its reasoning included, from 1 to 1000000, for\n"
              "                      every role or for the role named (default: thinker 16000, narrator 16000,\n"
              "                      summary 1024)\n",
              "the thinker plays the turn and calls the tools, the narrator writes\nwhat the players read, and the "
              "summary folds old turns"}) {
            CHECK(contains(r.out, part));
        }
    }
}

Response text_reply(std::string text) {
    Response r;
    r.content.emplace_back(TextBlock{std::move(text)});
    r.stop = StopReason::Finished;
    return r;
}

Response narrate_reply(const std::string& beat) {
    Response r;
    r.content.emplace_back(ToolCall{"call_1", "engine.narrate", "{\"beat\":\"" + beat + "\"}"});
    r.stop = StopReason::ToolUse;
    return r;
}

PlayOptions play_options(const fs::path& save, const ChosenRoles& roles) {
    PlayOptions o;
    o.experience = "fixtures/good";
    o.save = save;
    o.save_text = "the save";
    o.seed = 1;
    o.roles = roles;
    return o;
}

int play(const Game& game, ModelRoles roles, const std::function<AnthropicUsage()>& tally, const PlayOptions& o,
         const std::string& input, std::string& output) {
    std::istringstream in(input);
    StreamInput lines(in);
    StringOutput out;
    const int code = play_and_report(game, roles, tally, o, lines, out);
    output = out.text;
    return code;
}

// Each role's reply limit reaches its own calls, in a new session and a continued one (whose fold
// makes the summary's call), each role played by its own backend; the Model use: line adds up the
// three tallies, read once the session has ended.
void reply_limits_and_model_use() {
    const CheckedExperience c = check_experience("fixtures/good");
    CHECK(c.runnable);
    const ChosenRoles chosen = chosen_from({}, {}, {"2000", "narrator=3000", "summary=500"});
    PlayOptions o = play_options(fresh_dir("reply_limits"), chosen);

    // Three turns whose figures fold nothing under the default budget (as cli_console's context_tokens).
    ScriptedBackend thinker;
    ScriptedBackend narrator;
    ScriptedBackend summary;
    const std::tuple<const char*, int, int> replies[] = {{"One.", 300, 60}, {"Two.", 520, 60}, {"Three.", 900, 150}};
    for (const auto& [text, input, output] : replies) {
        Response narrate = narrate_reply(text);
        narrate.input_tokens = input;
        narrate.output_tokens = output;
        thinker.push(std::move(narrate));
        narrator.push(text_reply(text));
    }
    AnthropicUsage tallies[3];
    bool read_after = false;
    const auto tally = [&] {
        read_after = thinker.remaining() == 0 && narrator.remaining() == 0;
        return add_usage(add_usage(tallies[0], tallies[1]), tallies[2]);
    };
    std::string out;
    CHECK_EQ(play(c.game, ModelRoles{&thinker, &narrator, &summary}, tally, o, "I wait.\nI wait longer.\nI listen.\n",
                  out),
             0);
    CHECK(read_after);
    CHECK(!contains(out, "Model use:"));  // no call counted
    CHECK_EQ(thinker.requests().size(), 3u);
    CHECK_EQ(narrator.requests().size(), 3u);
    CHECK(summary.requests().empty());
    for (const Request& r : thinker.requests()) CHECK_EQ(r.max_tokens, 2000);
    for (const Request& r : narrator.requests()) CHECK_EQ(r.max_tokens, 3000);

    // Continued with a budget of 1000: the summary's call comes first, with its own limit.
    o.context_tokens = 1000;
    ScriptedBackend thinker2;
    ScriptedBackend narrator2;
    ScriptedBackend summary2;
    summary2.push(text_reply("You waited at the gate."));
    thinker2.push(narrate_reply("The gate stays shut."));
    narrator2.push(text_reply("The gate stays shut."));
    tallies[0].calls = 1;
    tallies[0].input_tokens = 100;
    tallies[0].output_tokens = 10;
    tallies[1].calls = 1;
    tallies[1].input_tokens = 200;
    tallies[1].cache_write_tokens = 50;
    tallies[1].cache_read_tokens = 20;
    tallies[1].output_tokens = 30;
    CHECK_EQ(play(c.game, ModelRoles{&thinker2, &narrator2, &summary2}, tally, o, "I knock.\n", out), 0);
    CHECK_EQ(out, "Continuing the saved session.\n"
                  "scene.gate\n"
                  "> The gate stays shut.\n"
                  "\n"
                  "> \n"
                  "Model use: 2 calls, 370 input tokens (20 read from the cache, 50 written to it), 40 output tokens.\n");
    CHECK_EQ(summary2.requests().size(), 1u);
    CHECK_EQ(thinker2.requests().size(), 1u);
    CHECK_EQ(narrator2.requests().size(), 1u);
    if (summary2.requests().size() == 1) CHECK_EQ(summary2.requests()[0].max_tokens, 500);
    if (thinker2.requests().size() == 1) CHECK_EQ(thinker2.requests()[0].max_tokens, 2000);
    if (narrator2.requests().size() == 1) CHECK_EQ(narrator2.requests()[0].max_tokens, 3000);
}

// The three tallies added up, figure by figure, each held at its largest instead of overflowing.
void usage_added_up() {
    AnthropicUsage a;
    a.calls = 2;
    a.input_tokens = 10;
    a.cache_write_tokens = 20;
    a.cache_read_tokens = 30;
    a.output_tokens = 40;
    AnthropicUsage b;
    b.calls = 1;
    b.input_tokens = 1;
    b.cache_write_tokens = 2;
    b.cache_read_tokens = 3;
    b.output_tokens = 4;
    const AnthropicUsage sum = add_usage(add_usage(a, b), AnthropicUsage{});
    CHECK_EQ(usage_line(sum),
             "Model use: 3 calls, 66 input tokens (33 read from the cache, 22 written to it), 44 output tokens.");

    AnthropicUsage most;
    most.calls = 2147483647;
    most.input_tokens = 9223372036854775807;
    most.cache_write_tokens = 9223372036854775807;
    most.cache_read_tokens = 9223372036854775807;
    most.output_tokens = 9223372036854775807;
    const AnthropicUsage held = add_usage(most, a);
    CHECK_EQ(held.calls, 2147483647);
    CHECK_EQ(held.input_tokens, std::int64_t{9223372036854775807});
    CHECK_EQ(held.cache_write_tokens, std::int64_t{9223372036854775807});
    CHECK_EQ(held.cache_read_tokens, std::int64_t{9223372036854775807});
    CHECK_EQ(held.output_tokens, std::int64_t{9223372036854775807});
}

// Each role's AnthropicConfig carries the key and its role's model and effort, and so does the body
// sent with it; the three backends of a live session are three objects, even when all three roles are
// configured alike, and their tally starts empty. Nothing here makes a call.
void backends() {
    const ChosenRoles chosen = chosen_from({"narrator=claude-sonnet-5-5"}, {"thinker=high"});
    const AnthropicConfig thinker = role_config("not-a-real-key", chosen.thinker);
    CHECK_EQ(thinker.api_key, std::string("not-a-real-key"));
    CHECK_EQ(thinker.model, std::string(kOpus));
    CHECK_EQ(thinker.effort, std::string("high"));
    CHECK_EQ(thinker.base_url, AnthropicConfig().base_url);
    const AnthropicConfig narrator = role_config("not-a-real-key", chosen.narrator);
    CHECK_EQ(narrator.model, std::string(kSonnet));
    CHECK_EQ(narrator.effort, std::string("low"));

    Request req;
    req.max_tokens = chosen.narrator.reply_tokens;
    req.messages.push_back(Message{Role::User, {TextBlock{"The brief."}}});
    const std::string body = anthropic_request_json(req, narrator);
    CHECK(body.rfind(R"({"model":"claude-sonnet-5-5","max_tokens":16000,"output_config":{"effort":"low"},)", 0) == 0);
    CHECK(!contains(body, "not-a-real-key"));

    for (const ChosenRoles& roles : {chosen, default_roles()}) {
        RoleBackends live("not-a-real-key", roles);
        const ModelRoles r = live.roles();
        CHECK(r.thinker != nullptr && r.narrator != nullptr && r.summary != nullptr);
        CHECK(r.thinker != r.narrator && r.narrator != r.summary && r.thinker != r.summary);
        CHECK_EQ(live.usage().calls, 0);
        CHECK_EQ(usage_line(live.usage()),
                 "Model use: 0 calls, 0 input tokens (0 read from the cache, 0 written to it), 0 output tokens.");
    }
}

}  // namespace

int main() {
    defaults();
    values();
    mistakes();
    command_line_mistakes();
    with_scripted();
    accepted();
    help();
    reply_limits_and_model_use();
    usage_added_up();
    backends();
    std::error_code ignored;
    fs::remove_all(CLI_TEST_TMP, ignored);  // every save the checks made
    return test_result();
}
