// relay_stream_proof (BRIEF-S5-02): proves, on both target platforms, that the vendored cpp-httplib
// does what the relay (design section 19) needs before the relay is built on it.
//
// One program plays both sides. ProofServer stands for the relay with fixed keys: each key is a
// seat holding its messages in memory, numbered from 1, and the lines posted to it. It serves the
// relay's three paths from a pool of 24 threads on 127.0.0.1:
//
//   GET  /play/<key>         a fixed HTML page
//   GET  /play/<key>/events  the seat's messages as server-sent events, kept open
//   POST /play/<key>/line    one line of UTF-8 text, as the body
//
// The main thread drives it with cpp-httplib's own client: StreamClient holds one stream open on a
// thread of its own, as a browser tab does, and plain httplib::Client calls send lines and fetch
// the page. The checks run in order; the first that fails prints what failed on standard error
// and exits with code 1. Every wait has a limit of its own, so a hang fails the check instead of
// waiting for CTest's timeout. Nothing reaches beyond the local machine.

#include <httplib.h>
#include <json.hpp>

#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// How long a stream may have nothing to send before it sends a comment line, so that a proxy does
// not drop the quiet connection. The relay's is 15 seconds; the proof's is short so the test is
// quick.
constexpr auto kQuietInterval = 200ms;
// How often a stream that is waiting for its next message wakes to check whether its browser is
// still there and whether the server is stopping, so that neither leaves a thread waiting.
constexpr auto kPollInterval = 50ms;
// The relay's pool: eight players with two streams each, plus their lines.
constexpr std::size_t kPoolThreads = 24;
// The longest line the relay accepts, in bytes.
constexpr std::size_t kMaxLineBytes = 4000;

const std::string kHost = "127.0.0.1";
const std::string kPage =
    "<!DOCTYPE html>\n"
    "<html><head><meta charset=\"utf-8\"><title>relay_stream_proof</title></head>\n"
    "<body><p>The relay's page goes here.</p></body></html>\n";

// ---------------------------------------------------------------------------------------------
// Reporting

[[noreturn]] void fail(const std::string& what) {
    std::cout << std::flush;
    std::cerr << "relay_stream_proof: FAILED: " << what << "\n" << std::flush;
    // Streams and the server may still be running on other threads. Leave at once rather than run
    // destructors that would wait for them.
    std::_Exit(1);
}

void require(bool condition, const std::string& what) {
    if (!condition) {
        fail(what);
    }
}

// Progress, shown by `ctest --verbose`.
void note(const std::string& text) { std::cout << text << "\n" << std::flush; }

std::string milliseconds(Clock::duration d) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(2);
    out << std::chrono::duration<double, std::milli>(d).count() << " ms";
    return out.str();
}

// One message for a seat: a line of JSON.
std::string message(std::uint64_t n) { return nlohmann::json{{"n", n}}.dump(); }

// Reads a whole string as a decimal number; nothing else is a number.
std::optional<std::uint64_t> parse_number(const std::string& text) {
    std::uint64_t value = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (text.empty() || ec != std::errc() || ptr != end) {
        return std::nullopt;
    }
    return value;
}

// ---------------------------------------------------------------------------------------------
// The server in the proof: the relay with fixed keys

class ProofServer {
public:
    explicit ProofServer(const std::vector<std::string>& keys) {
        for (const auto& key : keys) {
            seats_[key];
        }
        server_.Get("/play/:key", [this](const httplib::Request& req, httplib::Response& res) {
            serve_page(req, res);
        });
        server_.Get("/play/:key/events", [this](const httplib::Request& req, httplib::Response& res) {
            serve_events(req, res);
        });
        server_.Post("/play/:key/line", [this](const httplib::Request& req, httplib::Response& res) {
            serve_line(req, res);
        });
        // Any other path finds no route, and cpp-httplib answers 404 with an empty body.

        // DIAGNOSTIC (to be reverted): RELAY_PROOF_TCP_NODELAY=1 turns off Nagle's algorithm.
        if (std::getenv("RELAY_PROOF_TCP_NODELAY") != nullptr) {
            server_.set_tcp_nodelay(true);
        }
        // Each open stream holds one of these threads until it closes.
        server_.new_task_queue = [] { return new httplib::ThreadPool(kPoolThreads); };
    }

    ProofServer(const ProofServer&) = delete;
    ProofServer& operator=(const ProofServer&) = delete;

    ~ProofServer() {
        if (thread_.joinable()) {
            stop(2s);
        }
    }

    // Binds 127.0.0.1 on a port the operating system chooses, starts listening on a thread of its
    // own, and returns the port.
    int start() {
        const int port = server_.bind_to_any_port(kHost);
        require(port > 0, "the server could not bind to a free port on " + kHost);
        listen_result_ = listened_.get_future();
        thread_ = std::thread([this] { listened_.set_value(server_.listen_after_bind()); });
        server_.wait_until_ready();
        require(server_.is_running(), "the server did not start listening");
        return port;
    }

    // Stops the server as the relay will: tell every waiting stream, then stop listening. Returns
    // whether listen() returned within the limit, and joins the server's thread if it did.
    bool stop(Clock::duration limit) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        changed_.notify_all();
        server_.stop();
        if (listen_result_.wait_for(limit) != std::future_status::ready) {
            return false;
        }
        listen_returned_ = listen_result_.get();
        thread_.join();
        return true;
    }

    // What listen_after_bind() returned, once stop() has joined the server's thread.
    bool listen_returned() const { return listen_returned_; }

    void add_message(const std::string& key, const std::string& json) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            seats_.at(key).messages.push_back(json);
        }
        changed_.notify_all();
    }

    std::size_t message_count(const std::string& key) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return seats_.at(key).messages.size();
    }

    std::vector<std::string> lines(const std::string& key) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return seats_.at(key).lines;
    }

    std::size_t line_count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::size_t count = 0;
        for (const auto& [key, seat] : seats_) {
            count += seat.lines.size();
        }
        return count;
    }

private:
    struct Seat {
        std::vector<std::string> messages; // message n is messages[n - 1]
        std::vector<std::string> lines;    // as received, in order
    };

    // One open stream: where it has got to, and when it last sent anything.
    struct Stream {
        std::size_t next = 0; // index in Seat::messages of the next message to send
        Clock::time_point last_sent = Clock::now();
    };

    // The seat a request's key names, or nullptr for a key the server did not make. The set of
    // seats is fixed once the server is built, so finding one needs no lock.
    Seat* find(const httplib::Request& req) {
        const auto it = seats_.find(req.path_params.at("key"));
        return it == seats_.end() ? nullptr : &it->second;
    }

    void serve_page(const httplib::Request& req, httplib::Response& res) {
        if (find(req) == nullptr) {
            res.status = httplib::StatusCode::NotFound_404;
            return;
        }
        res.set_content(kPage, "text/html; charset=utf-8");
    }

    void serve_events(const httplib::Request& req, httplib::Response& res) {
        Seat* seat = find(req);
        if (seat == nullptr) {
            res.status = httplib::StatusCode::NotFound_404;
            return;
        }
        auto stream = std::make_shared<Stream>();
        // A browser that reconnects names the last event it received; carry on after it.
        if (const auto last = parse_number(req.get_header_value("Last-Event-ID"))) {
            stream->next = static_cast<std::size_t>(*last);
        }
        // cpp-httplib sends the status line and headers, then calls the provider again and again,
        // on this request's thread, for as long as it returns true and has not been told done().
        res.set_chunked_content_provider(
            "text/event-stream", [this, seat, stream](std::size_t /*offset*/, httplib::DataSink& sink) {
                return send_more(*seat, *stream, sink);
            });
    }

    // One call of a stream's provider: wait a short while for news, send what there is, return.
    // Returning false ends the stream at once; done() ends it cleanly.
    bool send_more(Seat& seat, Stream& stream, httplib::DataSink& sink) {
        std::string text;
        bool stopping = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            changed_.wait_for(lock, kPollInterval,
                              [&] { return stopping_ || seat.messages.size() > stream.next; });
            stopping = stopping_;
            for (; stream.next < seat.messages.size(); ++stream.next) {
                text += "id: " + std::to_string(stream.next + 1) + "\n";
                text += "data: " + seat.messages[stream.next] + "\n\n";
            }
        }
        if (stopping) {
            sink.done();
            return true;
        }
        const auto now = Clock::now();
        if (text.empty()) {
            if (!sink.is_writable()) {
                return false; // the browser has gone
            }
            if (now - stream.last_sent < kQuietInterval) {
                return true;
            }
            text = ": keep-alive\n\n";
        }
        // The lock is not held here, so a slow browser holds up nobody else.
        if (!sink.write(text.data(), text.size())) {
            return false;
        }
        stream.last_sent = now;
        return true;
    }

    void serve_line(const httplib::Request& req, httplib::Response& res) {
        Seat* seat = find(req);
        if (seat == nullptr) {
            res.status = httplib::StatusCode::NotFound_404;
            return;
        }
        if (req.body.empty() || req.body.size() > kMaxLineBytes) {
            res.status = httplib::StatusCode::BadRequest_400;
            return;
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            seat->lines.push_back(req.body);
        }
        res.status = httplib::StatusCode::Accepted_202;
    }

    httplib::Server server_;
    std::map<std::string, Seat> seats_; // the keys are fixed once built; their contents are not
    mutable std::mutex mutex_;          // guards every seat's messages and lines, and stopping_
    std::condition_variable changed_;   // a message was added, or the server is stopping
    bool stopping_ = false;
    std::thread thread_;
    std::promise<bool> listened_;
    std::future<bool> listen_result_;
    bool listen_returned_ = false;
};

// ---------------------------------------------------------------------------------------------
// One browser's stream

// Holds GET /play/<key>/events open on a thread of its own, with cpp-httplib's client, and
// collects the events and comment lines it receives. Every wait has a limit.
class StreamClient {
public:
    struct Event {
        std::uint64_t id = 0;
        std::string data;
    };

    StreamClient(int port, const std::string& key, const std::string& last_event_id = {})
        : client_(kHost, port), path_("/play/" + key + "/events") {
        client_.set_connection_timeout(2s);
        // Comment lines arrive every kQuietInterval, so a stream silent for this long has hung.
        client_.set_read_timeout(5s);
        if (!last_event_id.empty()) {
            headers_.emplace("Last-Event-ID", last_event_id);
        }
        thread_ = std::thread([this] { run(); });
    }

    StreamClient(const StreamClient&) = delete;
    StreamClient& operator=(const StreamClient&) = delete;

    ~StreamClient() { close(); }

    // Waits for the response's status line and headers, and requires a 200 with the type of a
    // stream of server-sent events.
    void require_open(const std::string& what) {
        require(wait([this] { return opened_ || ended_; }, 2s), what + ": the stream did not open within 2 s");
        std::lock_guard<std::mutex> lock(mutex_);
        require(opened_, what + ": the stream ended before it opened (" + httplib::to_string(error_) + ")");
        require(status_ == 200, what + ": the stream was answered " + std::to_string(status_) + ", not 200");
        require(content_type_ == "text/event-stream",
                what + ": the stream's Content-Type was \"" + content_type_ + "\", not \"text/event-stream\"");
    }

    bool wait_events(std::size_t count, Clock::duration limit) {
        return wait([&] { return events_.size() >= count; }, limit);
    }

    bool wait_comments(std::size_t count, Clock::duration limit) {
        return wait([&] { return comments_ >= count; }, limit);
    }

    bool wait_ended(Clock::duration limit) {
        return wait([&] { return ended_; }, limit);
    }

    std::vector<Event> events() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_;
    }

    // Text received that was neither an event nor a comment line, in the form the relay sends.
    std::string problem() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return problem_;
    }

    // How the client's Get ended, once wait_ended() is true.
    httplib::Error error() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return error_;
    }

    // Closes the stream from the browser's side, as closing a tab does, and joins the thread.
    void close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closing_ = true;
        }
        client_.stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

private:
    template <typename Predicate>
    bool wait(Predicate done, Clock::duration limit) {
        std::unique_lock<std::mutex> lock(mutex_);
        return changed_.wait_for(lock, limit, done);
    }

    void run() {
        auto result = client_.Get(
            path_, headers_,
            [this](const httplib::Response& res) {
                std::lock_guard<std::mutex> lock(mutex_);
                opened_ = true;
                status_ = res.status;
                content_type_ = res.get_header_value("Content-Type");
                changed_.notify_all();
                return !closing_;
            },
            [this](const char* data, std::size_t size) {
                std::lock_guard<std::mutex> lock(mutex_);
                take(data, size);
                changed_.notify_all();
                return !closing_;
            });
        std::lock_guard<std::mutex> lock(mutex_);
        error_ = result.error();
        ended_ = true;
        changed_.notify_all();
    }

    // Splits the text received so far into blocks ending in a blank line. Each must be an event
    // ("id: <n>", then "data: <json>") or the comment line ": keep-alive". Called with mutex_ held.
    void take(const char* data, std::size_t size) {
        pending_.append(data, size);
        std::size_t end = 0;
        while ((end = pending_.find("\n\n")) != std::string::npos) {
            const std::string block = pending_.substr(0, end);
            pending_.erase(0, end + 2);
            if (block == ": keep-alive") {
                ++comments_;
                continue;
            }
            const auto newline = block.find('\n');
            const std::string first = block.substr(0, newline);
            const std::string second = newline == std::string::npos ? std::string() : block.substr(newline + 1);
            const auto id = first.rfind("id: ", 0) == 0 ? parse_number(first.substr(4)) : std::nullopt;
            if (!id || second.rfind("data: ", 0) != 0 || second.find('\n') != std::string::npos) {
                if (problem_.empty()) {
                    problem_ = "unexpected text in the stream: \"" + block + "\"";
                }
                continue;
            }
            events_.push_back({*id, second.substr(6)});
        }
    }

    httplib::Client client_;
    std::string path_;
    httplib::Headers headers_;

    mutable std::mutex mutex_; // guards everything below
    std::condition_variable changed_;
    bool closing_ = false;
    bool opened_ = false;
    bool ended_ = false;
    int status_ = 0;
    std::string content_type_;
    std::string pending_; // received, not yet a whole block
    std::vector<Event> events_;
    std::size_t comments_ = 0;
    std::string problem_;
    httplib::Error error_ = httplib::Error::Success;

    std::thread thread_; // last, so it starts once everything it uses exists
};

// Requires that a stream has received exactly the events first..last, with their messages.
void require_events(const StreamClient& stream, std::uint64_t first, std::uint64_t last, const std::string& what) {
    const auto events = stream.events();
    require(stream.problem().empty(), what + ": " + stream.problem());
    require(events.size() == last - first + 1, what + ": received " + std::to_string(events.size()) +
                                                   " events, expected " + std::to_string(last - first + 1));
    for (std::uint64_t n = first; n <= last; ++n) {
        const auto& event = events[n - first];
        require(event.id == n, what + ": event " + std::to_string(n - first + 1) + " had id " + std::to_string(event.id) +
                                   ", expected " + std::to_string(n));
        require(event.data == message(n), what + ": event " + std::to_string(n) + " carried " + event.data +
                                              ", expected " + message(n));
        require(nlohmann::json::accept(event.data), what + ": event " + std::to_string(n) + "'s data is not JSON");
    }
}

// A client for single requests, which may not take longer than two seconds.
std::unique_ptr<httplib::Client> request_client(int port) {
    auto client = std::make_unique<httplib::Client>(kHost, port);
    client->set_connection_timeout(2s);
    client->set_read_timeout(2s);
    client->set_write_timeout(2s);
    return client;
}

std::string status_of(const httplib::Result& result) {
    return result ? std::to_string(result->status) : "no answer (" + httplib::to_string(result.error()) + ")";
}

// ---------------------------------------------------------------------------------------------
// The checks

// 1. Each event is sent as soon as it exists, not when the response ends.
void check_streaming(ProofServer& server, int port, const std::string& key) {
    const std::string what = "check 1 (streaming, not buffering)";
    server.add_message(key, message(1));
    const auto opening = Clock::now();
    StreamClient stream(port, key);
    stream.require_open(what);
    note("check 1: headers arrived " + milliseconds(Clock::now() - opening) + " after opening");
    require(stream.wait_events(1, 2s), what + ": event 1 did not arrive within 2 s");
    note("check 1: event 1 arrived " + milliseconds(Clock::now() - opening) + " after opening");
    require_events(stream, 1, 1, what);
    for (std::uint64_t n = 2; n <= 3; ++n) {
        const auto added = Clock::now();
        server.add_message(key, message(n));
        require(stream.wait_events(n, 2s), what + ": event " + std::to_string(n) + " did not arrive within 2 s");
        note("check 1: event " + std::to_string(n) + " arrived " + milliseconds(Clock::now() - added) +
             " after it was added");
        require_events(stream, 1, n, what);
    }
    stream.close();
    note("check 1 passed: streaming, not buffering");
}

// 2. A client that reconnects naming the last event it received gets only what follows.
void check_reconnecting(ProofServer& server, int port, const std::string& key) {
    const std::string what = "check 2 (reconnecting)";
    StreamClient stream(port, key, "2");
    stream.require_open(what);
    require(stream.wait_events(1, 2s), what + ": event 3 did not arrive within 2 s");
    require_events(stream, 3, 3, what);
    server.add_message(key, message(4));
    require(stream.wait_events(2, 2s), what + ": event 4 did not arrive within 2 s");
    require_events(stream, 3, 4, what);
    stream.close();
    note("check 2 passed: reconnecting with Last-Event-ID: 2 gave events 3 and 4 only");
}

// 3. Two streams for one seat each receive everything.
void check_two_streams(ProofServer& server, int port, const std::string& key) {
    const std::string what = "check 3 (two streams for one seat)";
    StreamClient first(port, key);
    StreamClient second(port, key);
    first.require_open(what + ", first stream");
    second.require_open(what + ", second stream");
    require(first.wait_events(4, 2s) && second.wait_events(4, 2s), what + ": events 1 to 4 did not arrive within 2 s");
    server.add_message(key, message(5));
    require(first.wait_events(5, 2s), what + ": the first stream did not receive event 5 within 2 s");
    require(second.wait_events(5, 2s), what + ": the second stream did not receive event 5 within 2 s");
    require_events(first, 1, 5, what + ", first stream");
    require_events(second, 1, 5, what + ", second stream");
    first.close();
    second.close();
    note("check 3 passed: two streams for one seat both received event 5");
}

// 4. Lines: recorded byte for byte, refused when empty or too long.
void check_lines(ProofServer& server, int port, const std::string& key) {
    const std::string what = "check 4 (lines)";
    const std::string path = "/play/" + key + "/line";
    const std::string ascii = "I step out of the shadows and ask Marcus what he wants.";
    // "Καλημέρα, こんにちは 🦇" in UTF-8, written as bytes so the source file's encoding cannot change it.
    const std::string utf8 =
        "\xCE\x9A\xCE\xB1\xCE\xBB\xCE\xB7\xCE\xBC\xCE\xAD\xCF\x81\xCE\xB1\x2C\x20"
        "\xE3\x81\x93\xE3\x82\x93\xE3\x81\xAB\xE3\x81\xA1\xE3\x81\xAF\x20\xF0\x9F\xA6\x87";
    const std::string empty;
    const std::string too_long(kMaxLineBytes + 1, 'x');

    auto client = request_client(port);
    const struct {
        const char* name;
        const std::string& body;
        int status;
    } posts[] = {
        {"a line of plain ASCII", ascii, 202},
        {"a line of Greek, Japanese and an emoji", utf8, 202},
        {"an empty body", empty, 400},
        {"a body of 4,001 bytes", too_long, 400},
    };
    for (const auto& post : posts) {
        const auto sent = Clock::now();
        const auto result = client->Post(path, post.body, "text/plain; charset=utf-8");
        note(std::string("check 4: ") + post.name + " answered in " + milliseconds(Clock::now() - sent));
        require(result && result->status == post.status, what + ": " + post.name + " was answered " +
                                                             status_of(result) + ", expected " +
                                                             std::to_string(post.status));
    }
    const auto recorded = server.lines(key);
    require(recorded.size() == 2, what + ": " + std::to_string(recorded.size()) + " lines were recorded, expected 2");
    require(recorded[0] == ascii, what + ": the ASCII line was not recorded byte for byte");
    require(recorded[1] == utf8, what + ": the UTF-8 line was not recorded byte for byte");
    note("check 4 passed: two lines answered 202 and recorded byte for byte; empty and 4,001-byte bodies answered 400");
}

// 5. A key the server did not make is answered 404 with an empty body, and changes nothing.
void check_wrong_key(ProofServer& server, int port, const std::string& unknown_key) {
    const std::string what = "check 5 (a wrong key)";
    const auto lines_before = server.line_count();
    auto client = request_client(port);
    const auto require_404 = [&](const httplib::Result& result, const std::string& request) {
        require(result && result->status == 404, what + ": " + request + " was answered " + status_of(result) +
                                                     ", expected 404");
        require(result->body.empty(), what + ": " + request + " was answered with a body");
    };
    require_404(client->Get("/play/" + unknown_key), "GET /play/<wrong key>");
    require_404(client->Get("/play/" + unknown_key + "/events"), "GET /play/<wrong key>/events");
    require_404(client->Post("/play/" + unknown_key + "/line", "hello", "text/plain; charset=utf-8"),
                "POST /play/<wrong key>/line");
    require_404(client->Get("/somewhere/else"), "GET /somewhere/else");
    require(server.line_count() == lines_before, what + ": a line was recorded");
    note("check 5 passed: a wrong key, and another path, answered 404 with an empty body");
}

// 6. The page.
void check_page(int port, const std::string& key) {
    const std::string what = "check 6 (the page)";
    auto client = request_client(port);
    const auto result = client->Get("/play/" + key);
    require(result && result->status == 200, what + ": GET /play/<key> was answered " + status_of(result));
    require(result->body == kPage, what + ": the page's bytes differ");
    const auto type = result->get_header_value("Content-Type");
    require(type == "text/html; charset=utf-8", what + ": the page's Content-Type was \"" + type + "\"");
    note("check 6 passed: the page, with its exact bytes and content type");
}

// 7. A stream with nothing to send sends a comment line, and still sends events afterwards.
void check_quiet_stream(ProofServer& server, int port, const std::string& key) {
    const std::string what = "check 7 (a quiet stream)";
    require(server.message_count(key) == 0, what + ": the seat already has messages");
    const auto opened = Clock::now();
    StreamClient stream(port, key);
    stream.require_open(what);
    require(stream.wait_comments(1, 1s), what + ": no comment line within 1 s");
    note("check 7: the first comment line arrived " + milliseconds(Clock::now() - opened) + " after opening");
    require(stream.events().empty(), what + ": an event arrived on an empty seat");
    for (std::uint64_t n = 1; n <= 2; ++n) {
        server.add_message(key, message(n));
        require(stream.wait_events(n, 2s), what + ": event " + std::to_string(n) + " did not arrive within 2 s");
    }
    require_events(stream, 1, 2, what);
    stream.close();
    note("check 7 passed: a quiet stream received a comment line, then events 1 and 2");
}

// 8. Eight seats with two streams each, and a line for each seat beside them.
void check_eight_seats(ProofServer& server, int port, const std::vector<std::string>& keys) {
    const std::string what = "check 8 (eight seats, two streams each)";
    std::vector<std::unique_ptr<StreamClient>> streams;
    std::vector<std::uint64_t> held; // messages each seat holds before the check adds one
    for (const auto& key : keys) {
        held.push_back(server.message_count(key));
        for (int copy = 0; copy < 2; ++copy) {
            streams.push_back(std::make_unique<StreamClient>(port, key));
        }
    }
    for (std::size_t i = 0; i < streams.size(); ++i) {
        const auto seat = i / 2;
        streams[i]->require_open(what + ", stream " + std::to_string(i + 1));
        require(streams[i]->wait_events(held[seat], 2s), what + ": stream " + std::to_string(i + 1) +
                                                             " did not receive its seat's earlier messages");
    }
    note("check 8: 16 streams open");

    auto poster = request_client(port);
    for (std::size_t seat = 0; seat < keys.size(); ++seat) {
        const std::string line = "a line for seat " + std::to_string(seat + 1);
        const auto sent = Clock::now();
        const auto result = poster->Post("/play/" + keys[seat] + "/line", line, "text/plain; charset=utf-8");
        const auto took = Clock::now() - sent;
        require(result && result->status == 202, what + ": the line for seat " + std::to_string(seat + 1) +
                                                     " was answered " + status_of(result));
        note("check 8: line " + std::to_string(seat + 1) + " answered in " + milliseconds(took));
        require(took < 2s, what + ": the line for seat " + std::to_string(seat + 1) + " took " + milliseconds(took));
        const auto recorded = server.lines(keys[seat]);
        require(!recorded.empty() && recorded.back() == line,
                what + ": the line for seat " + std::to_string(seat + 1) + " was not recorded");
    }
    note("check 8: eight lines answered 202 beside the open streams");

    const auto added = Clock::now();
    for (std::size_t seat = 0; seat < keys.size(); ++seat) {
        server.add_message(keys[seat], message(held[seat] + 1));
    }
    for (std::size_t i = 0; i < streams.size(); ++i) {
        const auto seat = i / 2;
        const auto expected = held[seat] + 1;
        require(streams[i]->wait_events(expected, 2s), what + ": stream " + std::to_string(i + 1) +
                                                           " did not receive its seat's new message within 2 s");
        require_events(*streams[i], 1, expected, what + ", stream " + std::to_string(i + 1));
    }
    note("check 8: all 16 streams had their new message " + milliseconds(Clock::now() - added) + " after it was added");
    for (auto& stream : streams) {
        stream->close();
    }
    note("check 8 passed: each of the 16 streams received its seat's new message");
}

// 9. Stopping the server with streams open: nothing hangs, and every stream ends.
void check_stopping(ProofServer& server, int port, const std::vector<std::string>& keys) {
    const std::string what = "check 9 (stopping with streams open)";
    std::vector<std::unique_ptr<StreamClient>> streams;
    streams.push_back(std::make_unique<StreamClient>(port, keys[0]));
    streams.push_back(std::make_unique<StreamClient>(port, keys[0]));
    streams.push_back(std::make_unique<StreamClient>(port, keys[1]));
    for (std::size_t i = 0; i < streams.size(); ++i) {
        streams[i]->require_open(what + ", stream " + std::to_string(i + 1));
    }

    const auto stopped = Clock::now();
    require(server.stop(2s), what + ": listen() did not return within 2 s of stop()");
    note("check 9: listen() returned " + std::string(server.listen_returned() ? "true" : "false") +
         " and the server's thread was joined " + milliseconds(Clock::now() - stopped) + " after stop()");
    for (std::size_t i = 0; i < streams.size(); ++i) {
        const auto left = 2s - (Clock::now() - stopped);
        require(streams[i]->wait_ended(left > Clock::duration::zero() ? left : Clock::duration::zero()),
                what + ": stream " + std::to_string(i + 1) + " was still open 2 s after stop()");
        note("check 9: stream " + std::to_string(i + 1) + " ended (" + httplib::to_string(streams[i]->error()) +
             ") " + milliseconds(Clock::now() - stopped) + " after stop()");
    }
    for (auto& stream : streams) {
        stream->close();
    }
    note("check 9 passed: the server stopped and every open stream ended");
}

} // namespace

int main() {
    // Fixed keys, each 32 lower-case hexadecimal characters, as the relay's will be. Keys A and B
    // serve checks 1 to 7; check 8 needs eight seats, so the server knows eight from the start.
    const std::vector<std::string> keys = {
        "8b0e7153bf7c3706d85c524e44006655", "9a6656c90bd5482a90a29b9fa5ff5180",
        "bc0dbc0e15637ebb8e3b91d26ab4a829", "a95249f512c17b8ed411fa644d35db41",
        "d94e5efaf89fc43c5fa52f8b2b19b8f8", "9a50f8a8e9bb8bdb5eba456bf92d5d98",
        "065e5751f75143a5f61debc267b0bc8d", "3b1939a9b4ddbe45cf642b0c3a4acdd7",
    };
    const std::string& key_a = keys[0];
    const std::string& key_b = keys[1];
    const std::string unknown_key = "0f1e2d3c4b5a69788796a5b4c3d2e1f0";

    const auto began = Clock::now();
    ProofServer server(keys);
    const int port = server.start();
    note("cpp-httplib " CPPHTTPLIB_VERSION ", listening on " + kHost + ":" + std::to_string(port) + " with " +
         std::to_string(kPoolThreads) + " threads");

    note(std::string("TCP_NODELAY: ") + (std::getenv("RELAY_PROOF_TCP_NODELAY") ? "on" : "off (default)"));
    auto t = Clock::now();
    const auto lap = [&](const char* name) { note(std::string(name) + " took " + milliseconds(Clock::now() - t)); t = Clock::now(); };
    check_streaming(server, port, key_a); lap("check 1");
    check_reconnecting(server, port, key_a); lap("check 2");
    check_two_streams(server, port, key_a); lap("check 3");
    check_lines(server, port, key_b); lap("check 4");
    check_wrong_key(server, port, unknown_key); lap("check 5");
    check_page(port, key_a); lap("check 6");
    check_quiet_stream(server, port, key_b); lap("check 7");
    check_eight_seats(server, port, keys); lap("check 8");
    check_stopping(server, port, keys); lap("check 9");

    note("all nine checks took " + milliseconds(Clock::now() - began));
    note("relay_stream_proof: all checks passed");
    return 0;
}
