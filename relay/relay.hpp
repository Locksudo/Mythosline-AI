// The relay's session (BRIEF-S5-06, design section 19): the seats, the routing of the engine's
// messages to them, the HTTP server through which each player plays their seat, the lines sent to
// the engine, and how the session ends. main.cpp reads the command line and starts it. From
// BRIEF-S6-16 it speaks protocol 3: a fourth path through which a seat's player corrects a turn,
// `/close` at the relay's standard input for the host, the new answers paired with the queue of
// lines, and narration flags kept from every seat and given to the host. From BRIEF-S7-14 a fifth path,
// and `/retry` at the relay's standard input, ask for a turn that was put back to be played again, and
// a closing that was put back leaves the session open.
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
    // `log` (may be null) records every line read from and written to the engine. The host types
    // `/quit` at the relay's standard input to end the session, from BRIEF-S6-16 `/close` to close it,
    // or from BRIEF-S7-14 `/retry` to have the turn that was put back played again. Returns the relay's
    // exit code.
    int run(client::platform::Engine& engine, std::FILE* log, const std::string& base, bool stats);

    // The host has ended the session: closes the engine's standard input, once, so that the engine
    // plays and saves the turns already sent and exits. Any thread may call it.
    void host_end();

    // The host closes the session (BRIEF-S6-16, choice 3): writes {"type":"close"} to the engine and
    // queues the host in place of a seat. The engine answers with `closing` to every player, plays
    // the closing turn, if the experience has one, and exits, which ends the relay. From then on the
    // relay refuses every seat's lines, corrections and retries, unless the engine refuses the close,
    // or from stage seven until the closing turn is put back. Any thread may call it.
    void host_close();

    // The host asks for the turn that was put back to be played again (BRIEF-S7-14, choice 3): writes
    // {"type":"retry"} to the engine and queues the host in place of a seat. A refusal, the relay's or
    // the engine's, goes to standard error. Any thread may call it.
    void host_retry();

private:
    struct Seat {
        std::string character;              // the seat's player character's ID
        std::string key;                    // 32 lower-case hexadecimal digits
        std::vector<std::string> messages;  // message n is messages[n - 1]; kept for the session
    };

    // One line from the engine, handled in order on run()'s thread.
    void handle(const std::string& line);
    // Writes `message`, whose entry is already at the back of the queue, to the engine, with
    // write_mutex_ held. If the engine can no longer be written to, takes the entry off again,
    // closes the engine's input and returns false.
    bool write_queued(const std::string& message);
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
    void serve_correct(const httplib::Request& req, httplib::Response& res);
    void serve_retry(const httplib::Request& req, httplib::Response& res);
    // Ends each of those three: sends the engine `message`, `seat`'s, and answers 202, or refuses it.
    // `refusal` is what is wrong with the request itself, null if nothing is (400); `budget_spent` and
    // `closing` are the words for a session that takes no more (409). A refusal goes to that seat
    // alone, as a `refused` message. Once the session is over, it only answers 410.
    void pass_on(std::size_t seat, const std::string& message, const char* refusal, const char* budget_spent,
                 const char* closing, httplib::Response& res);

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
    // The seat of each line, correction or retry sent and not yet answered, in order; the host's close
    // and retry are queued as kHostClose and kHostRetry.
    std::deque<std::size_t> queue_;
    bool budget_spent_ = false;
    // The host's close is sent, or a retry was answered by the closing; until the engine refuses the
    // close or puts the closing turn back.
    bool closing_ = false;
    bool ended_ = false;     // the session is over: every seat has its `ended` message
    bool stopping_ = false;  // the server is stopping: every stream ends now
    std::size_t open_streams_ = 0;

    // Only run()'s thread reads these.
    std::vector<std::pair<std::string, std::string>> readies_;  // the run of ready: viewer, message
    bool unseated_ = false;      // no seat could be made, so no link is printed
    bool key_failed_ = false;    // the random source failed
    std::size_t players_ = 0;    // how many `ready` messages began the output: one for each player
    bool opening_announced_ = false;  // `ready` announced an opening turn, which has not begun yet
    // The run of copies of an answer to a line or of a turn_end, one copy for each player, that the
    // last line read belongs to: its type, and how many more copies it may still hold. Empty after any
    // other message.
    std::string run_type_;
    std::size_t run_left_ = 0;

    // Writing to the engine, one line at a time, in the order of the queue.
    std::mutex write_mutex_;
    client::platform::Engine* engine_ = nullptr;
    bool input_closed_ = false;

    std::mutex log_mutex_;
    std::FILE* log_ = nullptr;
};

}  // namespace relay
