// relay_endings (BRIEF-S5-06, test 3): how a session through the relay ends, how lines are refused
// and paired with the engine's refusals, and the relay's command line, against the client's
// stand-in engine playing the scripts in relay/tests/scripts/.
//
//   relay_endings <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>
//
// 1. An engine that fails before any ready, and one that exits with 0 having sent nothing: no link
//    is printed, and the relay exits with 1.
// 2. An engine that seats two players and then fails: each seat's stream receives the failed
//    error and then `ended`, and the relay exits with the engine's 1.
// 3. An engine whose second turn_end reports the budget spent: the next line gets 409 and a refused
//    message on its seat's stream, and nothing is written to the engine.
// 4. A bad_message paired with its line while three lines from three seats wait in the queue; the
//    host ends this session by typing /quit.
// 5. The command line: usage errors (exit 2), a page that cannot be read (exit 1, no engine
//    started), an address in use (exit 1), an engine that cannot be started (exit 1), and --help.
// 6. On POSIX only: SIGINT sent to the relay while a turn is under way makes it close the engine's
//    input; the stand-in finishes the turn, every seat receives `ended`, and the relay exits with
//    the engine's code.
#include <map>
#include <string>
#include <vector>

#include "support.hpp"

#ifndef _WIN32
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "lines.hpp"

extern char** environ;
#endif

using namespace relay_test;
using nlohmann::json;

namespace {

const std::string kUsage =
    "mythosline-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats] "
    "<engine> <experience> [<serve argument>...]";

std::string relay_program;
std::string fake;
std::string scripts;
std::string work;

// What each viewer is sent in a script: every message the stand-in writes that names a viewer, as a
// seat receives it, less the digest.
std::map<std::string, std::vector<json>> script_messages(const std::string& script) {
    std::map<std::string, std::vector<json>> messages;
    for (const std::string& line : split_lines(read_file(scripts + "/" + script))) {
        if (line.rfind("< ", 0) != 0) continue;
        const json message = json::parse(line.substr(2));
        if (message.contains("viewer")) messages[message["viewer"].get<std::string>()].push_back(without_digest(message));
    }
    return messages;
}

std::vector<json> messages_of(const Stream& stream, const std::string& what) {
    require(stream.problem().empty(), what + ": " + stream.problem());
    const std::vector<Event> events = stream.events();
    require_numbered(events, 1, what);
    std::vector<json> messages;
    for (const Event& event : events) messages.push_back(event.message);
    return messages;
}

std::vector<std::string> sent_lines(const std::string& log) {
    std::vector<std::string> sent;
    for (const std::string& line : split_lines(read_file(log))) {
        if (line.rfind("> ", 0) == 0) sent.push_back(line.substr(2));
    }
    return sent;
}

// A relay started on the stand-in playing `script`, on a free port, whose links have been printed.
struct Session {
    std::unique_ptr<Child> relay;
    std::vector<Link> links;
    int port = 0;
};

Session start_session(const std::string& script, std::size_t seats, const std::vector<std::string>& options,
                      const std::string& what) {
    Session session;
    std::vector<std::string> args{"--port", "0"};
    args.insert(args.end(), options.begin(), options.end());
    args.push_back(fake);
    args.push_back(scripts + "/" + script);
    session.relay = std::make_unique<Child>(relay_program, args);
    require(session.relay->wait_lines(seats, 30s), what + ": the relay did not print " + std::to_string(seats) +
                                                       " links within 30 s");
    for (const std::string& line : session.relay->lines()) session.links.push_back(parse_link(line, what));
    session.port = session.links.front().port;
    return session;
}

// One stream per seat, each open with its ready and state received.
std::vector<std::unique_ptr<Stream>> join_all(const Session& session, const std::string& what) {
    std::vector<std::unique_ptr<Stream>> streams;
    for (const Link& link : session.links) {
        streams.push_back(std::make_unique<Stream>(session.port, link.key));
        streams.back()->require_open(what + ", " + link.character + "'s stream");
        require(streams.back()->wait_type("state", 1, 10s), what + ": " + link.character + " received no state");
    }
    return streams;
}

void require_ended(const std::vector<std::unique_ptr<Stream>>& streams, const std::string& what) {
    for (const auto& stream : streams) {
        require(stream->wait_ended(10s), what + ": a stream was still open 10 s after the session ended");
    }
}

// 1.
void check_cannot_start() {
    for (const char* script : {"failed_before_ready.txt", "no_ready.txt"}) {
        const std::string what = std::string("check 1 (") + script + ")";
        Child relay(relay_program, {"--port", "0", fake, scripts + "/" + script});
        const std::int64_t code = relay.finish(30s, what + ", the relay");
        require(code == 1, what + ": the relay exited with " + std::to_string(code) + ", expected 1");
        require(relay.lines().empty(), what + ": the relay printed a link");
    }
    note("check 1 passed: no link printed and exit code 1, for an engine that failed before ready and one "
         "that sent nothing");
}

// 2.
void check_failed_after_seats() {
    const std::string what = "check 2 (the session fails after seating)";
    const std::string script = "failed_after_seats.txt";
    Session session = start_session(script, 2, {}, what);
    auto streams = join_all(session, what);
    require(post_line(session.port, session.links[0].key, "I open the door.") == 202,
            what + ": Wren's line was not answered 202");
    require_ended(streams, what);
    const std::int64_t code = session.relay->finish(30s, what + ", the relay");
    require(code == 1, what + ": the relay exited with " + std::to_string(code) + ", expected the engine's 1");

    auto expected = script_messages(script);
    const json failed = {{"type", "error"}, {"kind", "failed"}, {"text", "The save could not be written."}};
    for (std::size_t i = 0; i < 2; ++i) {
        const std::string& character = session.links[i].character;
        std::vector<json> wanted = expected[character];
        wanted.push_back(failed);
        wanted.push_back(relay_message("ended", "The session is over."));
        require_same_messages(messages_of(*streams[i], what), wanted, what + ", " + character);
    }
    note("check 2 passed: each seat received the failed error, then ended; exit code 1");
}

// 3.
void check_budget_spent() {
    const std::string what = "check 3 (the budget spent)";
    const std::string script = "budget_spent.txt";
    const std::string log = work + "/budget_spent.log";
    Session session = start_session(script, 2, {"--log", log}, what);
    auto streams = join_all(session, what);
    const std::string& wren = session.links[0].key;
    const std::string& ash = session.links[1].key;
    require(post_line(session.port, wren, "First.") == 202, what + ": the first line was not answered 202");
    require(streams[0]->wait_type("turn_end", 1, 10s), what + ": the first turn did not end");
    require(post_line(session.port, ash, "Second.") == 202, what + ": the second line was not answered 202");
    require(streams[0]->wait_type("turn_end", 2, 10s) && streams[1]->wait_type("turn_end", 2, 10s),
            what + ": the second turn did not end");
    const int status = post_line(session.port, wren, "Third.");
    require(status == 409, what + ": the line after the budget was spent was answered " + std::to_string(status) +
                               ", expected 409");
    require(streams[0]->wait_type("relay", 1, 10s), what + ": Wren's stream did not receive the refusal");
    session.relay->close_input();
    require_ended(streams, what);
    const std::int64_t code = session.relay->finish(30s, what + ", the relay");
    require(code == 0, what + ": the relay exited with " + std::to_string(code) + ", expected 0");

    auto expected = script_messages(script);
    const json ended = relay_message("ended", "The session is over.");
    std::vector<json> wren_wanted = expected["character.wren"];
    wren_wanted.push_back(
        relay_message("refused", "The session's model budget is spent, so no more lines can be played."));
    wren_wanted.push_back(ended);
    std::vector<json> ash_wanted = expected["character.ash"];
    ash_wanted.push_back(ended);
    require_same_messages(messages_of(*streams[0], what), wren_wanted, what + ", Wren");
    require_same_messages(messages_of(*streams[1], what), ash_wanted, what + ", Ash");
    require(sent_lines(log).size() == 2, what + ": the log shows " + std::to_string(sent_lines(log).size()) +
                                             " lines written to the engine, expected 2");
    note("check 3 passed: 409 and a refusal to Wren alone, and nothing written to the engine");
}

// 4.
void check_queue() {
    const std::string what = "check 4 (three lines queued)";
    const std::string script = "queue.txt";
    const std::string log = work + "/queue.log";
    Session session = start_session(script, 3, {"--log", log}, what);
    auto streams = join_all(session, what);
    const char* const texts[] = {"One.", "Two.", "Three."};
    for (std::size_t i = 0; i < 3; ++i) {
        require(post_line(session.port, session.links[i].key, texts[i]) == 202,
                what + ": " + session.links[i].character + "'s line was not answered 202");
    }
    for (const auto& stream : streams) {
        require(stream->wait_type("turn_end", 2, 10s), what + ": a seat did not receive both turns");
    }
    require(session.relay->write("/quit\n"), what + ": cannot type /quit at the relay");
    require_ended(streams, what);
    const std::int64_t code = session.relay->finish(30s, what + ", the relay");
    require(code == 0, what + ": the relay exited with " + std::to_string(code) + ", expected 0");

    auto expected = script_messages(script);
    const json ended = relay_message("ended", "The session is over.");
    const json refusal = {{"type", "error"}, {"kind", "bad_message"}, {"text", "The line is not a message the engine knows."}};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::string& character = session.links[i].character;
        std::vector<json> wanted = expected[character];
        if (character == "character.ash") {
            // After his ready, state and the first turn's start and end.
            wanted.insert(wanted.begin() + 4, refusal);
        }
        wanted.push_back(ended);
        require_same_messages(messages_of(*streams[i], what), wanted, what + ", " + character);
    }
    const auto sent = sent_lines(log);
    require(sent.size() == 3, what + ": the log shows " + std::to_string(sent.size()) + " lines sent, expected 3");
    for (std::size_t i = 0; i < 3; ++i) {
        const json turn = json::parse(sent[i]);
        require(turn == json{{"type", "turn"}, {"player", session.links[i].character}, {"text", texts[i]}},
                what + ": line " + std::to_string(i + 1) + " sent is " + sent[i]);
    }
    note("check 4 passed: the engine's refusal of the second of three queued lines reached Ash alone; /quit ended it");
}

// 5.
void check_command_line() {
    const std::string what = "check 5 (the command line)";
    const auto run = [&](const std::vector<std::string>& args, std::int64_t expected_code, const std::string& name) {
        const std::string error_file = work + "/" + name + ".err";
        Child relay(relay_program, args, error_file);
        const std::int64_t code = relay.finish(30s, what + ", " + name);
        require(code == expected_code, what + ": " + name + ": the relay exited with " + std::to_string(code) +
                                           ", expected " + std::to_string(expected_code));
        require(relay.lines().empty(), what + ": " + name + ": the relay printed on standard output");
        return read_file(error_file);
    };
    const auto require_one_line = [&](const std::string& error, const std::string& start, const std::string& name) {
        require(error.rfind(start, 0) == 0 && error.find('\n') == error.size() - 1,
                what + ": " + name + ": standard error is not one line starting \"" + start + "\":\n" + error);
    };
    const auto require_usage = [&](const std::string& error, const std::string& reason, const std::string& name) {
        require(error == "mythosline-relay: " + reason + "; usage: " + kUsage + "\n",
                what + ": " + name + ": standard error is not the usage error expected:\n" + error);
    };

    require_usage(run({fake}, 2, "no_experience"), "missing <experience>", "no <experience>");
    require_usage(run({"--frob", fake, "x"}, 2, "unknown_option"), "unknown option '--frob'", "an unknown option");
    require_usage(run({"--port", "70000", fake, "x"}, 2, "port_too_large"),
                  "'--port' needs a whole number from 0 to 65535, not '70000'", "--port 70000");
    require_usage(run({"--port", "0", "--port", "0", fake, "x"}, 2, "port_twice"), "'--port' is given twice",
                  "--port twice");

    // The page is read before the engine starts: an engine that cannot be started is not reported.
    const std::string page = work + "/no-such-page.html";
    require_one_line(run({"--page", page, "no-such-dir/no-such-engine", "x"}, 1, "no_page"),
                     "mythosline-relay: cannot read the page '" + page + "': ", "a missing --page");

    // A second relay on a port the first is listening on.
    {
        Session first = start_session("one_seat.txt", 1, {}, what + ", the first relay");
        const std::string port = std::to_string(first.port);
        require_one_line(run({"--port", port, fake, scripts + "/one_seat.txt"}, 1, "port_in_use"),
                         "mythosline-relay: cannot listen on 127.0.0.1:" + port + ": ", "a port in use");
        first.relay->close_input();
        require(first.relay->finish(30s, what + ", the first relay") == 0, what + ": the first relay did not exit with 0");
    }

    require_one_line(run({"--port", "0", "no-such-dir/no-such-engine", "x"}, 1, "no_engine"),
                     "mythosline-relay: cannot start 'no-such-dir/no-such-engine': ", "an engine that cannot be started");

    Child help(relay_program, {"--help"});
    const std::int64_t code = help.finish(30s, what + ", --help");
    require(code == 0, what + ": --help exited with " + std::to_string(code));
    const auto lines = help.lines();
    require(lines.size() == 8 && lines[0] == kUsage && lines[1] == "mythosline-relay --help",
            what + ": --help did not print the two usage lines and six options");
    for (const char* option : {"--listen", "--port", "--url", "--page", "--log", "--stats"}) {
        bool found = false;
        for (std::size_t i = 2; i < lines.size(); ++i) found = found || lines[i].rfind(std::string("  ") + option, 0) == 0;
        require(found, what + ": --help has no line for " + option);
    }
    note("check 5 passed: four usage errors (2), a missing page, a port in use and a missing engine (1), and --help (0)");
}

#ifndef _WIN32
// 6. The relay is started here with posix_spawn rather than through client_platform, which does not
// give the process's ID that kill() needs.
void check_interrupt() {
    const std::string what = "check 6 (SIGINT)";
    const std::string script = "interrupt.txt";
    int to_relay[2];
    int from_relay[2];
    require(::pipe2(to_relay, O_CLOEXEC) == 0 && ::pipe2(from_relay, O_CLOEXEC) == 0, what + ": cannot make pipes");
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, to_relay[0], 0);
    posix_spawn_file_actions_adddup2(&actions, from_relay[1], 1);
    std::vector<std::string> args{relay_program, "--port", "0", fake, scripts + "/" + script};
    std::vector<char*> argv;
    for (std::string& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);
    pid_t pid = -1;
    const int error = ::posix_spawn(&pid, relay_program.c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(to_relay[0]);
    ::close(from_relay[1]);
    require(error == 0, what + ": cannot start the relay");

    // Its links, from its standard output.
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::string> lines;
    bool output_ended = false;
    std::thread reader([&] {
        client::LineReader reader([&](char* buffer, std::size_t size) {
            for (;;) {
                const ssize_t got = ::read(from_relay[0], buffer, size);
                if (got >= 0) return static_cast<std::size_t>(got);
                if (errno != EINTR) return std::size_t{0};
            }
        });
        std::string line;
        while (reader.next(line)) {
            std::lock_guard<std::mutex> lock(mutex);
            lines.push_back(line);
            changed.notify_all();
        }
        std::lock_guard<std::mutex> lock(mutex);
        output_ended = true;
        changed.notify_all();
    });
    std::vector<Link> links;
    {
        std::unique_lock<std::mutex> lock(mutex);
        require(changed.wait_for(lock, 30s, [&] { return lines.size() >= 2; }), what + ": no two links within 30 s");
        for (const std::string& line : lines) links.push_back(parse_link(line, what));
    }
    std::vector<std::unique_ptr<Stream>> streams;
    for (const Link& link : links) {
        streams.push_back(std::make_unique<Stream>(links[0].port, link.key));
        streams.back()->require_open(what + ", " + link.character + "'s stream");
    }
    require(post_line(links[0].port, links[1].key, "Wait.") == 202, what + ": Ash's line was not answered 202");
    for (const auto& stream : streams) {
        require(stream->wait_type("turn_start", 1, 10s), what + ": the turn did not start");
    }
    // The stand-in is now waiting for its input to end, part-way through the turn.
    require(::kill(pid, SIGINT) == 0, what + ": cannot send SIGINT to the relay");
    require_ended(streams, what);
    {
        std::unique_lock<std::mutex> lock(mutex);
        require(changed.wait_for(lock, 30s, [&] { return output_ended; }), what + ": the relay did not exit within 30 s");
    }
    reader.join();
    int status = 0;
    pid_t done = -1;
    do {
        done = ::waitpid(pid, &status, 0);
    } while (done < 0 && errno == EINTR);
    ::close(to_relay[1]);
    ::close(from_relay[0]);
    require(done == pid && WIFEXITED(status), what + ": the relay did not exit normally (a signal ended it)");
    require(WEXITSTATUS(status) == 0, what + ": the relay exited with " + std::to_string(WEXITSTATUS(status)) +
                                          ", expected the engine's 0");

    auto expected = script_messages(script);
    for (std::size_t i = 0; i < 2; ++i) {
        std::vector<json> wanted = expected[links[i].character];
        wanted.push_back(relay_message("ended", "The session is over."));
        require_same_messages(messages_of(*streams[i], what), wanted, what + ", " + links[i].character);
    }
    note("check 6 passed: SIGINT closed the engine's input, the turn finished, every seat received ended; exit code 0");
}
#endif

}  // namespace

int main(int argc, char** argv) {
    start_test("relay_endings");
    require(argc == 5, "usage: relay_endings <mythosline-relay> <stand-in engine> <scripts directory> <scratch directory>");
    forget_api_key();
    relay_program = argv[1];
    fake = argv[2];
    scripts = argv[3];
    work = argv[4];
    fresh_directory(work);

    check_cannot_start();
    check_failed_after_seats();
    check_budget_spent();
    check_queue();
    check_command_line();
#ifndef _WIN32
    check_interrupt();
#else
    note("check 6 is POSIX only: a Windows console's Ctrl+C cannot be sent to the relay alone from a test");
#endif
    note("relay_endings: all checks passed");
    return 0;
}
