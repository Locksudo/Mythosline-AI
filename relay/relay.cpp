// The relay's session (relay.hpp, design section 19).
#include "relay.hpp"

#include <charconv>
#include <chrono>
#include <limits>
#include <memory>
#include <system_error>
#include <utility>

#include <json.hpp>

#include "lines.hpp"
#include "system.hpp"

namespace relay {

namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Json = nlohmann::ordered_json;  // keeps a message's fields in the order the engine wrote them

// cpp-httplib's pool: eight players with two streams each, plus their lines. Each open stream holds
// one thread until it closes.
constexpr std::size_t kPoolThreads = 24;
// The longest line a player may send, in bytes.
constexpr std::size_t kMaxLineBytes = 4000;
// How often a stream waiting for its next message wakes, to see whether its browser is still there.
constexpr auto kPollInterval = 50ms;
// How long a stream may have nothing to send before it sends a comment line, so that a proxy in front
// does not drop the quiet connection.
constexpr auto kQuietInterval = 15s;
// How long the server waits for the open streams to close once the session has ended.
constexpr auto kStopLimit = 2s;

constexpr std::size_t kNoSeat = static_cast<std::size_t>(-1);
// The host's place in the queue of lines, for its close (BRIEF-S6-16, choice 3).
constexpr std::size_t kHost = kNoSeat - 1;

const char* const kEnded = "The session is over.";
const char* const kEmptyLine = "The line is empty.";
const char* const kLongLine = "The line is longer than 4,000 bytes.";
const char* const kBudgetSpent = "The session's model budget is spent, so no more lines can be played.";
const char* const kClosing = "The session is closing, so no more lines can be played.";
// A correction's refusals (BRIEF-S6-16, choice 1).
const char* const kUnreadableCorrection = "The correction could not be read: give a turn number and a note.";
const char* const kLongCorrection = "The correction is longer than 4,000 bytes.";
const char* const kBudgetSpentCorrection = "The session's model budget is spent, so no more corrections can be made.";
const char* const kClosingCorrection = "The session is closing, so no more corrections can be made.";

// The host's close, as the relay writes it to the engine.
const char* const kCloseMessage = R"({"type":"close"})";

// The relay's own message to a seat: {"type":"relay","kind":<kind>,"text":<text>}.
std::string relay_message(const char* kind, const char* text) {
    Json message;
    message["type"] = "relay";
    message["kind"] = kind;
    message["text"] = text;
    return message.dump();
}

// The one kind of message the relay sends the engine, built from the seat's character and the line
// as received; bytes that are not UTF-8 become U+FFFD.
std::string turn_message(const std::string& character, const std::string& text) {
    Json turn;
    turn["type"] = "turn";
    turn["player"] = character;
    turn["text"] = text;
    return turn.dump(-1, ' ', false, Json::error_handler_t::replace);
}

bool is_blank(char c) {
    return c == ' ' || c == '\t';
}

// The `correct` message the relay builds from a body posted to a seat's correct path (BRIEF-S6-16,
// choice 1): a JSON object holding exactly `turn`, a whole number of 1 or more, and `note`, a string
// with something in it besides spaces and tabs, as the engine counts them. The note is passed on
// as it was posted. False, with `out` untouched, if the body is not such an object.
bool correct_message(const std::string& character, const std::string& body, std::string& out) {
    const nlohmann::json posted = nlohmann::json::parse(body, nullptr, false);  // ill-formed UTF-8 is not JSON
    if (posted.is_discarded() || !posted.is_object() || posted.size() != 2) return false;
    const auto turn = posted.find("turn");
    const auto note = posted.find("note");
    if (turn == posted.end() || note == posted.end()) return false;
    // A whole number in JSON: an integer, never one written with a fraction or an exponent.
    std::uint64_t number = 0;
    if (turn->is_number_unsigned()) {
        number = turn->get<std::uint64_t>();
    } else if (turn->is_number_integer()) {
        const auto signed_number = turn->get<std::int64_t>();
        if (signed_number < 1) return false;
        number = static_cast<std::uint64_t>(signed_number);
    } else {
        return false;
    }
    if (number < 1 || !note->is_string()) return false;
    const std::string& text = note->get_ref<const std::string&>();
    bool blank = true;
    for (const char c : text) blank = blank && is_blank(c);
    if (blank) return false;
    Json correct;
    correct["type"] = "correct";
    correct["player"] = character;
    correct["turn"] = number;
    correct["note"] = text;
    out = correct.dump(-1, ' ', false, Json::error_handler_t::replace);
    return true;
}

// The messages that answer a line, each sent to every player, one copy after another (design
// section 15): a `turn` is answered with turn_start; from stage six a `correct` with correction or
// turn_replaced, and a `close` with closing. The first copy of each takes the first entry off the
// queue. An `opening` answers no line.
bool answers_a_line(const std::string& type) {
    return type == "turn_start" || type == "correction" || type == "turn_replaced" || type == "closing";
}

// A value as the host reads it on standard error: a string as it is, anything else as JSON.
std::string as_text(const Json& value) {
    return value.is_string() ? value.get<std::string>() : value.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// A narration flag as the relay writes it on its standard error, for the host (BRIEF-S6-16, choice
// 4): "flag: turn <n>: <kind>: <words joined by ", ">".
std::string flag_line(const Json& message) {
    std::string line = "flag: turn ";
    if (const auto turn = message.find("turn"); turn != message.end()) line += as_text(*turn);
    line += ": ";
    if (const auto kind = message.find("kind"); kind != message.end()) line += as_text(*kind);
    line += ": ";
    if (const auto words = message.find("words"); words != message.end()) {
        if (words->is_array()) {
            bool first = true;
            for (const Json& word : *words) {
                if (!first) line += ", ";
                line += as_text(word);
                first = false;
            }
        } else {
            line += as_text(*words);
        }
    }
    return line + "\n";
}

// A message's string field, or an empty string if it has none.
std::string string_field(const Json& message, const char* name) {
    const auto it = message.find(name);
    return it != message.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// `ready` and `turn_end` as a seat receives them: without the state digest, every other field in
// its order.
std::string without_digest(Json message) {
    message.erase("digest");
    return message.dump(-1, ' ', false, Json::error_handler_t::replace);
}

bool reports_budget_spent(const Json& message) {
    const auto budget = message.find("budget");
    if (budget == message.end() || !budget->is_object()) return false;
    const auto spent = budget->find("spent");
    return spent != budget->end() && spent->is_boolean() && spent->get<bool>();
}

std::string hexadecimal(const unsigned char* bytes, std::size_t size) {
    static const char kDigits[] = "0123456789abcdef";
    std::string text;
    for (std::size_t i = 0; i < size; ++i) {
        text += kDigits[bytes[i] >> 4];
        text += kDigits[bytes[i] & 0x0F];
    }
    return text;
}

// A Last-Event-ID that is a whole number: decimal digits only.
bool whole_number(const std::string& text, std::size_t& value) {
    if (text.empty()) return false;
    std::uint64_t n = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, n);
    if (ec == std::errc::result_out_of_range) {
        bool digits = true;
        for (const char c : text) digits = digits && c >= '0' && c <= '9';
        if (!digits) return false;
        value = std::numeric_limits<std::size_t>::max();
        return true;
    }
    if (ec != std::errc() || ptr != end) return false;
    value = n > std::numeric_limits<std::size_t>::max() ? std::numeric_limits<std::size_t>::max()
                                                        : static_cast<std::size_t>(n);
    return true;
}

void warn(const std::string& what, const std::string& line) {
    client::platform::write_error("mythosline-relay: " + what + ": " + line + "\n");
}

// One open stream: where it has got to in its seat's messages, and when it last sent anything.
struct Stream {
    std::size_t seat = 0;
    std::size_t next = 0;  // index in Seat::messages of the next message to send
    Clock::time_point last_sent = Clock::now();
};

}  // namespace

Relay::Relay(std::string page) : page_(std::move(page)) {
    server_.new_task_queue = [] { return new httplib::ThreadPool(kPoolThreads); };
    server_.set_socket_options(
        [](socket_t socket) { system::listening_socket_options(static_cast<std::uintptr_t>(socket)); });
    // So that a key is kept in no cache and sent to no other site.
    server_.set_default_headers({{"Cache-Control", "no-store"}, {"Referrer-Policy", "no-referrer"}});
    // Once the session is over, every request is answered 410 Gone.
    server_.set_pre_routing_handler([this](const httplib::Request&, httplib::Response& res) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!ended_) return httplib::Server::HandlerResponse::Unhandled;
        res.status = httplib::StatusCode::Gone_410;
        return httplib::Server::HandlerResponse::Handled;
    });
    server_.Get("/play/:key", [this](const httplib::Request& req, httplib::Response& res) { serve_page(req, res); });
    server_.Get("/play/:key/events",
                [this](const httplib::Request& req, httplib::Response& res) { serve_events(req, res); });
    server_.Post("/play/:key/line",
                 [this](const httplib::Request& req, httplib::Response& res) { serve_line(req, res); });
    server_.Post("/play/:key/correct",
                 [this](const httplib::Request& req, httplib::Response& res) { serve_correct(req, res); });
    // Any other request finds no route, and cpp-httplib answers 404 with an empty body.
}

Relay::~Relay() {
    if (listener_.joinable()) {
        server_.stop();
        listener_.join();
    }
}

bool Relay::bind(const std::string& address, int port, int& bound, std::string& reason) {
    system::clear_socket_error();
    if (port == 0) {
        bound = server_.bind_to_any_port(address);
    } else {
        bound = server_.bind_to_port(address, port) ? port : -1;
    }
    if (bound > 0) return true;
    reason = system::socket_error();
    if (reason.empty()) reason = "the address cannot be used";
    return false;
}

int Relay::run(client::platform::Engine& engine, std::FILE* log, const std::string& base, bool stats) {
    {
        std::lock_guard<std::mutex> writing(write_mutex_);
        engine_ = &engine;
    }
    log_ = log;
    base_ = base;

    // The host ends the session by ending the relay's standard input, typing /quit there, or
    // interrupting the relay, and from BRIEF-S6-16 closes it by typing /close there. Neither thread
    // is joined: the relay exits without waiting for them.
    system::watch_interrupts([this] { host_end(); });
    std::thread([this] {
        std::string line;
        bool echoed_end = false;
        while (client::platform::read_input_line(line, echoed_end)) {
            if (line == "/quit") break;
            if (line == "/close") host_close();
        }
        host_end();
    }).detach();

    client::LineReader lines([&engine](char* buffer, std::size_t size) { return engine.read(buffer, size); });
    std::string line;
    while (lines.next(line)) {
        this->log("< ", line);
        handle(line);
    }
    end_session();

    {
        std::lock_guard<std::mutex> writing(write_mutex_);
        if (!input_closed_) {
            engine.close_input();
            input_closed_ = true;
        }
    }
    std::int64_t code = engine.wait();
    if (stats) {
        client::platform::write_error("relay peak memory: " + std::to_string(system::peak_memory_mb()) + " MB\n");
    }
    if (key_failed_ || code < 0) return 1;
    // A session nobody could join has failed, whatever the engine's code.
    if (!seats_known_ && code == 0) return 1;
    return static_cast<int>(code);
}

void Relay::host_end() {
    std::lock_guard<std::mutex> writing(write_mutex_);
    if (engine_ == nullptr || input_closed_) return;
    engine_->close_input();
    input_closed_ = true;
}

void Relay::host_close() {
    std::lock_guard<std::mutex> writing(write_mutex_);
    if (engine_ == nullptr || input_closed_) return;  // the session is already ending
    bool already = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_) return;
        already = closing_;
        if (!already) {
            closing_ = true;
            // Queued before it is written, so the engine's answer always finds it.
            queue_.push_back(kHost);
        }
    }
    if (already) {
        client::platform::write_error("mythosline-relay: the session is already closing\n");
        return;
    }
    write_queued(kCloseMessage);
}

void Relay::handle(const std::string& line) {
    const Json message = Json::parse(line, nullptr, false);
    const bool is_object = !message.is_discarded() && message.is_object();
    const std::string type = is_object ? string_field(message, "type") : std::string();
    // The first copy of an answer to a line, sent one copy to each player, one after another. A run
    // holds one copy for each player, so that two corrections recorded one after the other, with
    // nothing between them, are two runs.
    bool first_copy = false;
    if (answers_a_line(type)) {
        if (type == run_type_ && run_left_ > 0) {
            --run_left_;
        } else {
            first_copy = true;
            run_type_ = type;
            run_left_ = players_ > 0 ? players_ - 1 : 0;
        }
    } else {
        run_type_.clear();
        run_left_ = 0;
    }

    if (unseated_) return;  // nobody can join; the engine is ending
    if (!seats_known_) {
        if (type == "ready") {
            const std::string viewer = string_field(message, "viewer");
            if (viewer.empty()) {
                warn("a ready message that names no viewer, so no seat can be made", line);
                unseated_ = true;
                host_end();
                return;
            }
            readies_.emplace_back(viewer, without_digest(message));
            return;
        }
        // The run of ready has ended, here. If the session failed instead, nobody can join it: the
        // engine has said why on its standard error, which is the relay's.
        if (type == "error" && string_field(message, "kind") == "failed") {
            unseated_ = true;
            return;
        }
        if (!seat_players()) {
            unseated_ = true;
            return;
        }
    }

    if (!is_object) {
        warn("a line from the engine that is not a JSON object", line);
        return;
    }
    if (type == "error") {
        const std::string kind = string_field(message, "kind");
        if (kind == "bad_message") {
            // The engine answers each line it reads, in order, so this refuses the oldest line sent
            // and not yet answered: it goes to that line's seat alone.
            std::size_t seat = kNoSeat;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (!queue_.empty()) {
                    seat = queue_.front();
                    queue_.pop_front();
                }
            }
            if (seat == kNoSeat) {
                warn("the engine refused a line the relay has not sent", line);
                return;
            }
            if (seat == kHost) {
                // The host's close is refused: the seats may play on, and the host is told.
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    closing_ = false;
                }
                warn("the engine refused the host's close", line);
                return;
            }
            add(seat, line);
        } else if (kind == "failed") {
            add_to_every_seat(line);
        } else {
            warn("an error of a kind the relay does not know, sent to no seat", line);
        }
        return;
    }
    if (type == "flag") {
        // A narration flag is for the host (BRIEF-S6-16, choice 4): it names no viewer and goes to no
        // seat. The log already holds it whole, as it holds every line read from the engine.
        client::platform::write_error(flag_line(message));
        return;
    }
    if (first_copy) {
        // The engine has answered the oldest line sent and not yet answered: a turn has begun, a
        // correction is recorded or a rewrite has begun, or the session is closing. Every player
        // receives the answer, so nothing more is done with the line's seat, or the host's.
        std::lock_guard<std::mutex> lock(mutex_);
        if (!queue_.empty()) queue_.pop_front();
    }

    const std::string viewer = string_field(message, "viewer");
    if (viewer.empty()) {
        warn("a message that names no viewer, sent to no seat", line);
        return;
    }
    const auto seat = by_character_.find(viewer);
    if (seat == by_character_.end()) {
        warn("a message for a viewer who has no seat, sent to no seat", line);
        return;
    }
    if (type == "turn_end" && reports_budget_spent(message)) {
        std::lock_guard<std::mutex> lock(mutex_);
        budget_spent_ = true;
    }
    add(seat->second, type == "ready" || type == "turn_end" ? without_digest(message) : line);
}

bool Relay::seat_players() {
    if (readies_.empty()) {
        client::platform::write_error("mythosline-relay: the engine's output does not begin with ready, so no seat can be made\n");
        host_end();
        return false;
    }
    std::vector<Seat> seats;
    std::map<std::string, std::size_t> by_key;
    std::map<std::string, std::size_t> by_character;
    for (auto& [viewer, ready] : readies_) {
        if (by_character.count(viewer) != 0) {
            warn("a second ready for one viewer, sent to no seat", ready);
            continue;
        }
        unsigned char bytes[16];
        std::string reason;
        if (!system::random_bytes(bytes, sizeof bytes, reason)) {
            client::platform::write_error("mythosline-relay: cannot make a key: " + reason + "\n");
            key_failed_ = true;
            host_end();
            return false;
        }
        Seat seat;
        seat.character = viewer;
        seat.key = hexadecimal(bytes, sizeof bytes);
        seat.messages.push_back(std::move(ready));
        by_key[seat.key] = seats.size();
        by_character[viewer] = seats.size();
        seats.push_back(std::move(seat));
    }
    players_ = readies_.size();
    readies_.clear();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        seats_ = std::move(seats);
        by_key_ = std::move(by_key);
        by_character_ = std::move(by_character);
        seats_known_ = true;
    }

    listener_ = std::thread([this] { server_.listen_after_bind(); });
    server_.wait_until_ready();
    listening_ = true;

    std::string links;
    for (const Seat& seat : seats_) links += seat.character + " " + base_ + "/play/" + seat.key + "\n";
    client::platform::write_output(links);
    return true;
}

void Relay::end_session() {
    const std::string ended = relay_message("ended", kEnded);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (Seat& seat : seats_) seat.messages.push_back(ended);
        ended_ = true;
    }
    changed_.notify_all();
    if (!listening_) return;
    {
        // Each open stream sends what is left of its seat's messages, `ended` last, and closes.
        std::unique_lock<std::mutex> lock(mutex_);
        changed_.wait_for(lock, kStopLimit, [this] { return open_streams_ == 0; });
        stopping_ = true;
    }
    changed_.notify_all();
    server_.stop();
    listener_.join();
}

void Relay::add(std::size_t seat, std::string message) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        seats_[seat].messages.push_back(std::move(message));
    }
    changed_.notify_all();
}

void Relay::add_to_every_seat(const std::string& message) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (Seat& seat : seats_) seat.messages.push_back(message);
    }
    changed_.notify_all();
}

void Relay::log(const char* mark, const std::string& line) {
    std::lock_guard<std::mutex> lock(log_mutex_);
    if (log_ == nullptr) return;
    std::fputs(mark, log_);
    std::fwrite(line.data(), 1, line.size(), log_);
    std::fputc('\n', log_);
    std::fflush(log_);
}

std::size_t Relay::find(const httplib::Request& req, const char* rest) {
    const auto key = req.path_params.find("key");
    if (key == req.path_params.end()) return kNoSeat;
    // Exactly the path, as cpp-httplib's routes also match it with a '/' after it.
    if (req.path != "/play/" + key->second + rest) return kNoSeat;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto seat = by_key_.find(key->second);
    return seat == by_key_.end() ? kNoSeat : seat->second;
}

void Relay::serve_page(const httplib::Request& req, httplib::Response& res) {
    if (find(req, "") == kNoSeat) {
        res.status = httplib::StatusCode::NotFound_404;
        return;
    }
    res.set_content(page_, "text/html; charset=utf-8");
}

void Relay::serve_events(const httplib::Request& req, httplib::Response& res) {
    const std::size_t seat = find(req, "/events");
    if (seat == kNoSeat) {
        res.status = httplib::StatusCode::NotFound_404;
        return;
    }
    auto stream = std::make_shared<Stream>();
    stream->seat = seat;
    // A browser that reconnects names the last message it received; carry on after it.
    std::size_t last = 0;
    if (whole_number(req.get_header_value("Last-Event-ID"), last)) stream->next = last;
    // So that a proxy such as nginx passes each message on at once.
    res.set_header("X-Accel-Buffering", "no");
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++open_streams_;
    }
    // cpp-httplib sends the status line and headers, then calls the provider again and again, on
    // this request's thread, until it returns false or calls done(). The releaser is called once
    // the response is over, however it ended.
    res.set_chunked_content_provider(
        "text/event-stream",
        [this, stream](std::size_t /*offset*/, httplib::DataSink& sink) {
            std::string text;
            bool finished = false;
            bool stopping = false;
            {
                std::unique_lock<std::mutex> lock(mutex_);
                const std::vector<std::string>& messages = seats_[stream->seat].messages;
                changed_.wait_for(lock, kPollInterval,
                                  [&] { return stopping_ || ended_ || messages.size() > stream->next; });
                for (; stream->next < messages.size(); ++stream->next) {
                    text += "id: " + std::to_string(stream->next + 1) + "\n";
                    text += "data: " + messages[stream->next] + "\n\n";
                }
                finished = ended_;  // and every message, `ended` the last, is in `text` or sent
                stopping = stopping_;
            }
            const auto now = Clock::now();
            if (!text.empty()) {
                // The lock is not held here, so a slow browser holds up nobody else.
                if (!sink.write(text.data(), text.size())) return false;
                stream->last_sent = now;
            }
            if (finished || stopping) {
                sink.done();
                return true;
            }
            if (text.empty()) {
                if (!sink.is_writable()) return false;  // the browser has gone
                if (now - stream->last_sent >= kQuietInterval) {
                    static const std::string kComment = ": keep-alive\n\n";
                    if (!sink.write(kComment.data(), kComment.size())) return false;
                    stream->last_sent = now;
                }
            }
            return true;
        },
        [this](bool /*success*/) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                --open_streams_;
            }
            changed_.notify_all();
        });
}

void Relay::serve_line(const httplib::Request& req, httplib::Response& res) {
    const std::size_t seat = find(req, "/line");
    if (seat == kNoSeat) {
        res.status = httplib::StatusCode::NotFound_404;
        return;
    }
    // One line at a time, so that the order of the queue is the order of writing.
    std::lock_guard<std::mutex> writing(write_mutex_);
    const char* refusal = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_ || input_closed_) {
            res.status = httplib::StatusCode::Gone_410;
            return;
        }
        if (req.body.empty()) {
            res.status = httplib::StatusCode::BadRequest_400;
            refusal = kEmptyLine;
        } else if (req.body.size() > kMaxLineBytes) {
            res.status = httplib::StatusCode::BadRequest_400;
            refusal = kLongLine;
        } else if (budget_spent_) {
            // A turn sent now would record the line and call no model.
            res.status = httplib::StatusCode::Conflict_409;
            refusal = kBudgetSpent;
        } else if (closing_) {
            // The engine reads nothing after the host's close.
            res.status = httplib::StatusCode::Conflict_409;
            refusal = kClosing;
        }
        if (refusal != nullptr) {
            seats_[seat].messages.push_back(relay_message("refused", refusal));
        } else {
            // Queued before it is written, so the engine's answer always finds it.
            queue_.push_back(seat);
        }
    }
    if (refusal != nullptr) {
        changed_.notify_all();
        return;
    }
    if (!write_queued(turn_message(seats_[seat].character, req.body))) {
        res.status = httplib::StatusCode::Gone_410;
        return;
    }
    res.status = httplib::StatusCode::Accepted_202;
}

void Relay::serve_correct(const httplib::Request& req, httplib::Response& res) {
    const std::size_t seat = find(req, "/correct");
    if (seat == kNoSeat) {
        res.status = httplib::StatusCode::NotFound_404;
        return;
    }
    // One line at a time, as for lines, so that the order of the queue is the order of writing.
    std::lock_guard<std::mutex> writing(write_mutex_);
    std::string correct;
    const char* refusal = nullptr;
    if (req.body.size() > kMaxLineBytes) {
        refusal = kLongCorrection;
    } else if (!correct_message(seats_[seat].character, req.body, correct)) {
        refusal = kUnreadableCorrection;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (ended_ || input_closed_) {
            res.status = httplib::StatusCode::Gone_410;
            return;
        }
        if (refusal != nullptr) {
            res.status = httplib::StatusCode::BadRequest_400;
        } else if (budget_spent_) {
            res.status = httplib::StatusCode::Conflict_409;
            refusal = kBudgetSpentCorrection;
        } else if (closing_) {
            res.status = httplib::StatusCode::Conflict_409;
            refusal = kClosingCorrection;
        }
        if (refusal != nullptr) {
            seats_[seat].messages.push_back(relay_message("refused", refusal));
        } else {
            queue_.push_back(seat);
        }
    }
    if (refusal != nullptr) {
        changed_.notify_all();
        return;
    }
    if (!write_queued(correct)) {
        res.status = httplib::StatusCode::Gone_410;
        return;
    }
    // Accepted, as a line is (BRIEF-S6-16, choice 1).
    res.status = httplib::StatusCode::Accepted_202;
}

bool Relay::write_queued(const std::string& message) {
    log("> ", message);
    if (engine_->write(message + "\n")) return true;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!queue_.empty()) queue_.pop_back();
    }
    engine_->close_input();
    input_closed_ = true;
    return false;
}

}  // namespace relay
