// mythosline-relay (BRIEF-S5-06, design section 19): lets players on other machines join one session
// from a web browser. It starts `mythosline serve` as a child process, as the text client does, prints
// one secret join link per player character, and serves each seat over plain HTTP.
//
//   mythosline-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>]
//                [--stats] <engine> <experience> [<serve argument>...]
//   mythosline-relay --version
//   mythosline-relay --help
//
// <engine> is run with `serve <experience> [<serve argument>...]`. The relay's own options come
// before it: the first argument that does not start with "--" is <engine>. Exit codes: the
// engine's, once players could be seated; 1 if the relay could not start or nobody could be
// seated; 2 for a usage error.
//
// A separate program outside the engine: it includes no engine header and links nothing of the
// engine's, only client_platform (to start the engine), nlohmann/json and cpp-httplib, so it knows
// the engine by its messages alone.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <optional>
#include <string>
#include <vector>

#include "platform.hpp"
#include "relay.hpp"
#include "system.hpp"

namespace {

namespace platform = client::platform;

const char* const kUsage =
    "mythosline-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats] "
    "<engine> <experience> [<serve argument>...]";

const char* const kHelp =
    "  --listen <address>  listen on this address (default 127.0.0.1, this machine only; 0.0.0.0 for every network)\n"
    "  --port <port>       listen on this port, 0 to 65535 (default 8080; 0 picks a free port)\n"
    "  --url <base>        begin the printed links with this public address, such as an HTTPS reverse proxy's\n"
    "  --page <file>       serve this page (default page.html, beside mythosline-relay or in an install's share/mythosline/)\n"
    "  --log <file>        record every line read from and written to the engine in this file\n"
    "  --stats             when the session ends, print the relay's peak memory on standard error\n";

int usage_error(const std::string& reason) {
    platform::write_error("mythosline-relay: " + reason + "; usage: " + kUsage + "\n");
    return 2;
}

int fail(const std::string& reason) {
    platform::write_error("mythosline-relay: " + reason + "\n");
    return 1;
}

// A port: decimal digits only, 0 to 65535.
std::optional<int> parse_port(const std::string& text) {
    if (text.empty() || text.size() > 5) return std::nullopt;
    int port = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return std::nullopt;
        port = port * 10 + (c - '0');
    }
    if (port > 65535) return std::nullopt;
    return port;
}

// The local machine only: 127.0.0.1, any other 127.x.x.x, ::1 or localhost.
bool is_loopback(const std::string& address) {
    if (address == "::1") return true;
    std::string lower;
    for (const char c : address) lower += c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    if (lower == "localhost") return true;
    if (address.rfind("127.", 0) != 0) return false;
    for (const char c : address) {
        if (c != '.' && (c < '0' || c > '9')) return false;
    }
    return true;
}

struct Options {
    std::optional<std::string> listen;
    std::optional<std::string> port;
    std::optional<std::string> url;
    std::optional<std::string> page;
    std::optional<std::string> log;
    bool stats = false;
};

int run(const std::vector<std::string>& args) {
    if (std::find(args.begin(), args.end(), "--version") != args.end()) {
        if (args.size() > 1) return usage_error("'--version' cannot be given with anything else");
        platform::write_output("mythosline-relay " ENGINE_VERSION "\n");
        return 0;
    }
    Options options;
    std::size_t i = 0;
    for (; i < args.size() && args[i].rfind("--", 0) == 0; ++i) {
        const std::string& a = args[i];
        if (a == "--help") {
            platform::write_output(std::string(kUsage) + "\nmythosline-relay --version\nmythosline-relay --help\n" + kHelp);
            return 0;
        }
        if (a == "--stats") {
            if (options.stats) return usage_error("'--stats' is given twice");
            options.stats = true;
            continue;
        }
        std::optional<std::string>* value = a == "--listen" ? &options.listen
                                            : a == "--port" ? &options.port
                                            : a == "--url"  ? &options.url
                                            : a == "--page" ? &options.page
                                            : a == "--log"  ? &options.log
                                                            : nullptr;
        if (value == nullptr) return usage_error("unknown option '" + a + "'");
        if (value->has_value()) return usage_error("'" + a + "' is given twice");
        if (i + 1 >= args.size()) return usage_error("'" + a + "' needs a value");
        *value = args[++i];
    }
    if (i >= args.size()) return usage_error("missing <engine>");
    const std::string& program = args[i++];
    if (i >= args.size()) return usage_error("missing <experience>");
    std::vector<std::string> serve{"serve"};
    serve.insert(serve.end(), args.begin() + static_cast<std::ptrdiff_t>(i), args.end());

    const std::string address = options.listen.value_or("127.0.0.1");
    if (address.empty()) return usage_error("'--listen' needs an address");
    int port = 8080;
    if (options.port) {
        const auto parsed = parse_port(*options.port);
        if (!parsed) return usage_error("'--port' needs a whole number from 0 to 65535, not '" + *options.port + "'");
        port = *parsed;
    }

    // Before the engine starts, in this order: the page, the address, the warning.
    std::string page;
    std::string reason;
    if (options.page) {
        if (!relay::system::read_file(*options.page, page, reason)) {
            return fail("cannot read the page '" + *options.page + "': " + reason);
        }
    } else if (!relay::system::read_own_page(page, reason)) {
        return fail("cannot read the relay's page: " + reason);
    }

    relay::Relay relay(page);
    int bound = 0;
    if (!relay.bind(address, port, bound, reason)) {
        return fail("cannot listen on " + address + ":" + std::to_string(port) + ": " + reason);
    }
    const std::string url = options.url.value_or("");
    if (!is_loopback(address) && url.rfind("https://", 0) != 0) {
        platform::write_error("mythosline-relay: warning: listening on " + address + ":" + std::to_string(bound) +
                              ", beyond this machine, over plain HTTP: keys and lines will cross the network "
                              "unencrypted unless an HTTPS reverse proxy in front is named with --url\n");
    }

    std::FILE* log = nullptr;
    if (options.log) {
        log = platform::open_log(*options.log, reason);
        if (log == nullptr) return fail("cannot write '" + *options.log + "': " + reason);
    }
    platform::Engine engine;
    // In a process group of its own, so that an interrupt reaches the relay alone, which then
    // closes the engine's input and lets it finish the turns already sent.
    if (!engine.start(program, serve, reason, true)) {
        if (log != nullptr) std::fclose(log);
        return fail("cannot start '" + program + "': " + reason);
    }

    std::string base;
    if (options.url) {
        base = url;
        while (!base.empty() && base.back() == '/') base.pop_back();
    } else {
        // An IPv6 address is put in brackets, as an address in a link must be.
        const bool ipv6 = address.find(':') != std::string::npos;
        base = "http://" + (ipv6 ? "[" + address + "]" : address) + ":" + std::to_string(bound);
    }
    const int code = relay.run(engine, log, base, options.stats);
    if (log != nullptr) std::fclose(log);
    // Leave at once: the threads that read the relay's own input and watch for interrupts may still
    // be waiting, and are not joined.
    std::fflush(nullptr);
    std::_Exit(code);
}

}  // namespace

int main(int argc, char** argv) {
    client::platform::prepare();
    const std::vector<std::string> args(argv + (argc > 0 ? 1 : 0), argv + (argc > 0 ? argc : 0));
    try {
        return run(args);
    } catch (const std::exception& e) {
        client::platform::write_error(std::string("mythosline-relay: ") + e.what() + "\n");
        return 1;
    }
}
