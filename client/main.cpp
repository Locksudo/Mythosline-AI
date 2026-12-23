// mythosline-client, the text client (BRIEF-S3-02): starts `mythosline serve` as a child process, sends
// the player's lines and shows the session as it happens.
//
//   mythosline-client [--log <file>] <engine> <experience> [<serve argument>...]
//   mythosline-client --version
//   mythosline-client --help
//
// <engine> is run with `serve <experience> [<serve argument>...]`. The client's own options come
// before it: the first argument that does not start with "--" is <engine>. Exit codes: 0 if the
// session was ready and the engine exited with 0, 1 otherwise, 2 for a usage error.
//
// A separate program: it includes no engine header and links nothing of the engine's, only the
// vendored nlohmann/json, so it knows the engine by its messages alone.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "lines.hpp"
#include "platform.hpp"
#include "protocol.hpp"

namespace {

using namespace client;

const char* const kUsage = "mythosline-client [--log <file>] <engine> <experience> [<serve argument>...]";

// What a player may type at the prompt besides a line of play, shown by --help (BRIEF-S6-15,
// choice 7; BRIEF-S7-13). In a group session a line of play begins with the name of the character
// who speaks it and a colon, and so does a correction, after the command.
const char* const kCommands =
    "\n"
    "At the prompt:\n"
    "  /quit                            stop playing, leaving the session open\n"
    "  /close                           close the session, with its closing turn if it has one\n"
    "  /retry                           play again a turn the Storyteller never answered\n"
    "  /correct [turn] <note>           correct a turn, the latest if no number is given\n"
    "  /correct <name>: [turn] <note>   the same in a group session, for the player named\n";

int usage_error(const std::string& reason) {
    platform::write_error("mythosline-client: " + reason + "; usage: " + kUsage + "\n");
    return 2;
}

// The engine's pipes, with every line sent written to the --log file as "> " and the line, and
// every line received as "< " and the line. A line is received when the session reads it.
class EngineChannel final : public Channel {
public:
    EngineChannel(platform::Engine& engine, std::FILE* log)
        : engine_(engine), log_(log), lines_([&engine](char* buffer, std::size_t size) {
              return engine.read(buffer, size);
          }) {}

    bool read_line(std::string& line) override {
        if (!lines_.next(line)) return false;
        log("< ", line);
        return true;
    }

    bool send_line(const std::string& line) override {
        log("> ", line);
        return engine_.write(line + "\n");
    }

    void close_input() override { engine_.close_input(); }
    std::int64_t wait() override { return engine_.wait(); }
    bool read_player_line(std::string& line, bool& echoed_end) override {
        return platform::read_input_line(line, echoed_end);
    }
    void write(std::string_view text) override { platform::write_output(text); }

private:
    void log(const char* mark, const std::string& line) {
        if (log_ == nullptr) return;
        std::fputs(mark, log_);
        std::fwrite(line.data(), 1, line.size(), log_);
        std::fputc('\n', log_);
        std::fflush(log_);
    }

    platform::Engine& engine_;
    std::FILE* log_;
    LineReader lines_;
};

int run(const std::vector<std::string>& args) {
    if (std::find(args.begin(), args.end(), "--version") != args.end()) {
        if (args.size() > 1) return usage_error("'--version' cannot be given with anything else");
        platform::write_output("mythosline-client " ENGINE_VERSION "\n");
        return 0;
    }
    std::optional<std::string> log_path;
    std::size_t i = 0;
    for (; i < args.size() && args[i].rfind("--", 0) == 0; ++i) {
        const std::string& a = args[i];
        if (a == "--help") {
            platform::write_output(std::string(kUsage) + "\nmythosline-client --version\nmythosline-client --help\n" + kCommands);
            return 0;
        }
        if (a != "--log") return usage_error("unknown option '" + a + "'");
        if (log_path) return usage_error("'--log' is given twice");
        if (i + 1 >= args.size()) return usage_error("'--log' needs a value");
        log_path = args[++i];
    }
    if (i >= args.size()) return usage_error("missing <engine>");
    const std::string& program = args[i++];
    if (i >= args.size()) return usage_error("missing <experience>");
    std::vector<std::string> serve{"serve"};
    serve.insert(serve.end(), args.begin() + static_cast<std::ptrdiff_t>(i), args.end());

    std::string reason;
    std::FILE* log = nullptr;
    if (log_path) {
        log = platform::open_log(*log_path, reason);
        if (log == nullptr) {
            platform::write_error("mythosline-client: cannot write '" + *log_path + "': " + reason + "\n");
            return 1;
        }
    }
    platform::Engine engine;
    if (!engine.start(program, serve, reason)) {
        platform::write_error("mythosline-client: cannot start '" + program + "': " + reason + "\n");
        if (log != nullptr) std::fclose(log);
        return 1;
    }
    EngineChannel channel(engine, log);
    const int code = run_session(channel);
    if (log != nullptr) std::fclose(log);
    return code;
}

}  // namespace

int main(int argc, char** argv) {
    client::platform::prepare();
    const std::vector<std::string> args(argv + (argc > 0 ? 1 : 0), argv + (argc > 0 ? argc : 0));
    try {
        return run(args);
    } catch (const std::exception& e) {
        client::platform::write_error(std::string("mythosline-client: ") + e.what() + "\n");
        return 1;
    }
}
