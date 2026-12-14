// The relay's session (BRIEF-S5-06, design section 19): the seats, the routing of the engine's
// messages to them, the HTTP server through which each player plays their seat, the lines sent to
// the engine, and how the session ends. main.cpp reads the command line and starts it.
#pragma once
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <httplib.h>

#include "platform.hpp"

namespace relay {

class Relay {
public:
    // `page` is served at /play/<key>, as read when the relay started.
    explicit Relay(std::string page);
    ~Relay();
    Relay(const Relay&) = delete;
    Relay& operator=(const Relay&) = delete;

    // Binds the listening socket to `address` and `port`, before the engine starts; port 0 lets the
    // system choose a free one. Sets `bound` to the port bound. False if it cannot, with a reason.
    bool bind(const std::string& address, int port, int& bound, std::string& reason);

    // Runs the session with the engine started (its input and output are pipes) until its output
    // ends: makes the seats and their keys from the run of `ready` at its start, prints one link
    // per seat on standard output, each `<base>/play/<key>`, serves them, and routes every message.
    // `log` (may be null) records every line read from and written to the engine. Returns the
    // relay's exit code.
    int run(client::platform::Engine& engine, std::FILE* log, const std::string& base, bool stats);

    // The host has ended the session: closes the engine's standard input, once, so that the engine
    // plays and saves the turns already sent and exits. Any thread may call it.
    void host_end();

private:
    struct Seat {
        std::string character;              // the seat's player character's ID
        std::string key;                    // 32 lower-case hexadecimal digits
        std::vector<std::string> messages;  // message n is messages[n - 1]; kept for the session
    };

    // One line from the engine, handled in order on run()'s thread.
    void handle(const std::string& line);
    // The run of `ready` at the start of the engine's output has ended: makes the keys, starts
    // serving and prints the links. False if no seat can be made.
    bool seat_players();
    // The engine's output has ended: every seat is told, every stream closes and the server stops.
    void end_session();
    void add(std::size_t seat, std::string message);
    void add_to_every_seat(const std::string& message);
    void log(const char* mark, const std::string& line);

    // The HTTP requests, on cpp-httplib's threads.
    // The seat a request's key names, if its path is exactly /play/<key> and `rest`; else npos.
    std::size_t find(const httplib::Request& req, const char* rest);
    void serve_page(const httplib::Request& req, httplib::Response& res);
    void serve_events(const httplib::Request& req, httplib::Response& res);
    void serve_line(const httplib::Request& req, httplib::Response& res);

    std::string page_;
    std::string base_;  // where the printed links begin
    httplib::Server server_;
    std::thread listener_;
    bool listening_ = false;

    // Guards everything below it but the engine and the log, which have locks of their own.
    std::mutex mutex_;
    std::condition_variable changed_;  // a message was added, a stream closed or the session ended
    std::vector<Seat> seats_;          // fixed once seats_known_
    std::map<std::string, std::size_t> by_key_;
    std::map<std::string, std::size_t> by_character_;
    bool seats_known_ = false;
    std::deque<std::size_t> queue_;  // the seat of each line sent and not yet answered, in order
    bool budget_spent_ = false;
    bool ended_ = false;     // the session is over: every seat has its `ended` message
    bool stopping_ = false;  // the server is stopping: every stream ends now
    std::size_t open_streams_ = 0;

    // Only run()'s thread reads these.
    std::vector<std::pair<std::string, std::string>> readies_;  // the run of ready: viewer, message
    bool unseated_ = false;      // no seat could be made, so no link is printed
    bool key_failed_ = false;    // the random source failed
    bool after_turn_start_ = false;  // the last line read was a turn_start

    // Writing to the engine, one line at a time, in the order of the queue.
    std::mutex write_mutex_;
    client::platform::Engine* engine_ = nullptr;
    bool input_closed_ = false;

    std::mutex log_mutex_;
    std::FILE* log_ = nullptr;
};

}  // namespace relay
