// What the relay's C++ tests share (BRIEF-S5-06): reporting, programs run as child processes
// through client_platform, and a browser's side of the relay's HTTP interface through cpp-httplib's
// own client. Every wait has a limit of its own, so a hang fails the check that waited instead of
// waiting for CTest's timeout. Nothing reaches beyond the local machine.
#pragma once
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <httplib.h>
#include <json.hpp>

#include "platform.hpp"

namespace relay_test {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// ---------------------------------------------------------------------------------------------
// Reporting

// Names the test in what fail() prints; called first.
void start_test(const std::string& name);
// Prints what failed on standard error and leaves at once with code 1, without waiting for the
// threads that may still be running.
[[noreturn]] void fail(const std::string& what);
void require(bool condition, const std::string& what);
// Progress, shown by `ctest --verbose` or `--output-on-failure`.
void note(const std::string& text);

// ---------------------------------------------------------------------------------------------
// Files

std::string read_file(const std::string& path);
void write_file(const std::string& path, const std::string& text);
// An empty directory at `path`, made afresh.
void fresh_directory(const std::string& path);
// The lines of `text`, each without its '\n'.
std::vector<std::string> split_lines(const std::string& text);
// Removes ANTHROPIC_API_KEY from this process's environment, so that no program it starts can
// reach the model.
void forget_api_key();
// Waits until the file at `path` holds `text` `count` times or more, reading it again every few
// milliseconds; a file not yet made holds nothing. From BRIEF-S6-16, for what the relay writes on
// its standard error and in its log.
bool wait_for_text(const std::string& path, const std::string& text, std::size_t count, Clock::duration limit);
// How many times `text` is in `in`.
std::size_t count_text(const std::string& in, const std::string& text);
// The lines of the relay's log at `path` that begin with `mark`, "> " for what it sent the engine or
// "< " for what it read from it, each without the mark.
std::vector<std::string> log_lines(const std::string& path, const std::string& mark);

// ---------------------------------------------------------------------------------------------
// Child processes

// A program run through client_platform, with pipes to its standard input and output. Its standard
// output is read into lines on a thread of its own. Its standard error is this program's, or the
// file `error_file` if one is given.
class Child {
public:
    Child(const std::string& program, const std::vector<std::string>& args, const std::string& error_file = {});
    ~Child();
    Child(const Child&) = delete;
    Child& operator=(const Child&) = delete;

    bool wait_lines(std::size_t count, Clock::duration limit);
    std::vector<std::string> lines() const;
    bool write(const std::string& bytes);
    void close_input();
    // Waits for its standard output to end and for it to exit, and returns its exit code; fails
    // the test, saying `what`, if that takes longer than `limit`.
    std::int64_t finish(Clock::duration limit, const std::string& what);

private:
    client::platform::Engine process_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<std::string> lines_;
    bool ended_ = false;
    bool finished_ = false;
    std::thread reader_;
};

// One join link printed by the relay: `<character> http://127.0.0.1:<port>/play/<key>`.
struct Link {
    std::string character;
    int port = 0;
    std::string key;
};
Link parse_link(const std::string& line, const std::string& what);

// ---------------------------------------------------------------------------------------------
// HTTP

const std::string& host();
// A client for single requests, each of which may take two seconds at most.
std::unique_ptr<httplib::Client> request_client(int port);
// POSTs `body` to /play/<key>/line and returns the status, or 0 if there was no answer.
int post_line(int port, const std::string& key, const std::string& body);
// From BRIEF-S6-16: POSTs `body` to /play/<key>/correct, as JSON, and returns the status, or 0 if
// there was no answer.
int post_correct(int port, const std::string& key, const std::string& body);
// From BRIEF-S7-14: POSTs to /play/<key>/retry, with no body unless one is given, and returns the
// status, or 0 if there was no answer.
int post_retry(int port, const std::string& key, const std::string& body = {});
// Requires that a request, named by `what`, was answered `expected`.
void require_status(int status, int expected, const std::string& what);
std::string status_of(const httplib::Result& result);

// One message received on a stream: its event's number, its data, and the data parsed.
struct Event {
    std::uint64_t id = 0;
    std::string data;
    nlohmann::json message;
};

// Holds GET /play/<key>/events open on a thread of its own, as a browser tab does, and collects
// the events it receives.
class Stream {
public:
    Stream(int port, const std::string& key, const std::string& last_event_id = {});
    ~Stream();
    Stream(const Stream&) = delete;
    Stream& operator=(const Stream&) = delete;

    // Waits for the response's status line and headers, and requires a 200 with the type of a
    // stream of server-sent events.
    void require_open(const std::string& what);
    // Waits until `done` is true of the events received so far.
    bool wait_for(const std::function<bool(const std::vector<Event>&)>& done, Clock::duration limit);
    // Waits until the stream has received `count` messages of type `type`.
    bool wait_type(const std::string& type, std::size_t count, Clock::duration limit);
    // Waits until the response has ended, from the relay's side.
    bool wait_ended(Clock::duration limit);
    std::vector<Event> events() const;
    // A response header, once the stream is open.
    std::string header(const std::string& name) const;
    // Text received that was neither an event nor a comment line, in the form the relay sends.
    std::string problem() const;
    // Closes the stream from the browser's side, as closing a tab does, and joins the thread.
    void close();

private:
    template <typename Predicate>
    bool wait(Predicate done, Clock::duration limit);
    void run();
    void take(const char* data, std::size_t size);

    httplib::Client client_;
    std::string path_;
    httplib::Headers request_headers_;

    mutable std::mutex mutex_;  // guards everything below
    std::condition_variable changed_;
    bool closing_ = false;
    bool opened_ = false;
    bool ended_ = false;
    int status_ = 0;
    httplib::Headers response_headers_;
    std::string pending_;  // received, not yet a whole block
    std::vector<Event> events_;
    std::string problem_;
    httplib::Error error_ = httplib::Error::Success;

    std::thread thread_;  // last, so it starts once everything it uses exists
};

// How many messages of type `type` are among `events`.
std::size_t count_type(const std::vector<Event>& events, const std::string& type);

// Requires that `events` are numbered first, first + 1, and so on, and that no data line failed to
// parse as a JSON object.
void require_numbered(const std::vector<Event>& events, std::uint64_t first, const std::string& what);

// Every message the stream has received, once each event is checked as by require_numbered from 1.
std::vector<nlohmann::json> messages_of(const Stream& stream, const std::string& what);

// A message's type, or an empty string if it has none.
std::string type_of(const nlohmann::json& message);

// The relay's own message of kind `kind` with `text`, as parsed JSON.
nlohmann::json relay_message(const std::string& kind, const std::string& text);

// The engine's `message` as a seat is sent it, as parsed JSON: without its digest and, from BRIEF-S7-14,
// a turn_end without its flags.
nlohmann::json as_a_seat_receives(nlohmann::json message);

// Compares two lists of messages as parsed JSON, in order, and says where they first differ.
void require_same_messages(const std::vector<nlohmann::json>& actual, const std::vector<nlohmann::json>& expected,
                           const std::string& what);

}  // namespace relay_test
