// What the relay's C++ tests share (support.hpp).
#include "support.hpp"

#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

#include "lines.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace relay_test {

namespace {

std::string test_name = "relay test";

// Reads a whole string as a decimal number; nothing else is a number.
std::optional<std::uint64_t> parse_number(const std::string& text) {
    std::uint64_t value = 0;
    const char* end = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(text.data(), end, value);
    if (text.empty() || ec != std::errc() || ptr != end) return std::nullopt;
    return value;
}

// While it lives, a program started gets `path` as its standard error: the window is only as long
// as the start, so this program's own messages are not caught in it.
class ErrorToFile {
public:
    explicit ErrorToFile(const std::string& path) {
        if (path.empty()) return;
#ifdef _WIN32
        // The program started gets a copy of the standard error handle; the C library's own
        // standard error, which this program writes to, keeps the handle it had.
        file_ = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        require(file_ != INVALID_HANDLE_VALUE, "cannot write " + path);
        saved_ = GetStdHandle(STD_ERROR_HANDLE);
        SetStdHandle(STD_ERROR_HANDLE, file_);
#else
        const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        require(fd >= 0, "cannot write " + path);
        std::fflush(stderr);
        saved_ = ::fcntl(2, F_DUPFD_CLOEXEC, 3);
        ::dup2(fd, 2);
        ::close(fd);
#endif
        active_ = true;
    }

    ~ErrorToFile() {
        if (!active_) return;
#ifdef _WIN32
        SetStdHandle(STD_ERROR_HANDLE, saved_);
        CloseHandle(file_);
#else
        ::dup2(saved_, 2);
        ::close(saved_);
#endif
    }

    ErrorToFile(const ErrorToFile&) = delete;
    ErrorToFile& operator=(const ErrorToFile&) = delete;

private:
    bool active_ = false;
#ifdef _WIN32
    HANDLE file_ = INVALID_HANDLE_VALUE;
    HANDLE saved_ = nullptr;
#else
    int saved_ = -1;
#endif
};

}  // namespace

// ---------------------------------------------------------------------------------------------
// Reporting

void start_test(const std::string& name) {
    test_name = name;
    client::platform::prepare();
}

void fail(const std::string& what) {
    std::cout << std::flush;
    std::cerr << test_name << ": FAILED: " << what << "\n" << std::flush;
    // Streams, child processes and their readers may still be running on other threads. Leave at
    // once rather than run destructors that would wait for them.
    std::_Exit(1);
}

void require(bool condition, const std::string& what) {
    if (!condition) fail(what);
}

void note(const std::string& text) {
    std::cout << text << "\n" << std::flush;
}

// ---------------------------------------------------------------------------------------------
// Files

std::string read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    require(static_cast<bool>(in), "cannot read " + path);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void write_file(const std::string& path, const std::string& text) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    require(static_cast<bool>(out.flush()), "cannot write " + path);
}

void fresh_directory(const std::string& path) {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    std::filesystem::create_directories(path, ec);
    require(!ec && std::filesystem::is_directory(path), "cannot make the directory " + path);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        start = end + 1;
    }
    return lines;
}

void forget_api_key() {
#ifdef _WIN32
    _putenv("ANTHROPIC_API_KEY=");
#else
    ::unsetenv("ANTHROPIC_API_KEY");
#endif
}

std::size_t count_text(const std::string& in, const std::string& text) {
    if (text.empty()) return 0;
    std::size_t count = 0;
    for (std::size_t at = in.find(text); at != std::string::npos; at = in.find(text, at + text.size())) ++count;
    return count;
}

std::vector<std::string> log_lines(const std::string& path, const std::string& mark) {
    std::vector<std::string> lines;
    for (const std::string& line : split_lines(read_file(path))) {
        if (line.rfind(mark, 0) == 0) lines.push_back(line.substr(mark.size()));
    }
    return lines;
}

bool wait_for_text(const std::string& path, const std::string& text, std::size_t count, Clock::duration limit) {
    const auto until = Clock::now() + limit;
    for (;;) {
        std::ifstream in(path, std::ios::binary);
        const std::string content = in ? std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>())
                                       : std::string();
        if (count_text(content, text) >= count) return true;
        if (Clock::now() >= until) return false;
        std::this_thread::sleep_for(10ms);
    }
}

// ---------------------------------------------------------------------------------------------
// Child processes

Child::Child(const std::string& program, const std::vector<std::string>& args, const std::string& error_file) {
    std::string reason;
    bool started = false;
    {
        ErrorToFile redirected(error_file);
        started = process_.start(program, args, reason);
    }
    require(started, "cannot start " + program + ": " + reason);
    reader_ = std::thread([this] {
        client::LineReader lines([this](char* buffer, std::size_t size) { return process_.read(buffer, size); });
        std::string line;
        while (lines.next(line)) {
            std::lock_guard<std::mutex> lock(mutex_);
            lines_.push_back(line);
            changed_.notify_all();
        }
        std::lock_guard<std::mutex> lock(mutex_);
        ended_ = true;
        changed_.notify_all();
    });
}

Child::~Child() {
    if (!finished_) {
        process_.close_input();
        if (reader_.joinable()) reader_.join();
        process_.wait();
    }
}

bool Child::wait_lines(std::size_t count, Clock::duration limit) {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, limit, [&] { return lines_.size() >= count; });
}

std::vector<std::string> Child::lines() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lines_;
}

bool Child::write(const std::string& bytes) {
    return process_.write(bytes);
}

void Child::close_input() {
    process_.close_input();
}

std::int64_t Child::finish(Clock::duration limit, const std::string& what) {
    {
        std::unique_lock<std::mutex> lock(mutex_);
        require(changed_.wait_for(lock, limit, [&] { return ended_; }),
                what + ": its standard output was still open after the time allowed");
    }
    reader_.join();
    finished_ = true;
    return process_.wait();
}

Link parse_link(const std::string& line, const std::string& what) {
    // <character> http://127.0.0.1:<port>/play/<key>
    const std::size_t space = line.find(' ');
    const std::string prefix = "http://" + host() + ":";
    require(space != std::string::npos && line.compare(space + 1, prefix.size(), prefix) == 0,
            what + ": '" + line + "' is not a link to " + host());
    Link link;
    link.character = line.substr(0, space);
    const std::size_t port_at = space + 1 + prefix.size();
    const std::size_t slash = line.find('/', port_at);
    require(slash != std::string::npos, what + ": '" + line + "' has no path");
    const auto port = parse_number(line.substr(port_at, slash - port_at));
    require(port && *port > 0 && *port <= 65535, what + ": '" + line + "' has no port");
    link.port = static_cast<int>(*port);
    const std::string play = "/play/";
    require(line.compare(slash, play.size(), play) == 0, what + ": '" + line + "' is not a /play/ link");
    link.key = line.substr(slash + play.size());
    require(link.key.size() == 32 && link.key.find_first_not_of("0123456789abcdef") == std::string::npos,
            what + ": the key in '" + line + "' is not 32 lower-case hexadecimal digits");
    return link;
}

// ---------------------------------------------------------------------------------------------
// HTTP

const std::string& host() {
    static const std::string kHost = "127.0.0.1";
    return kHost;
}

std::unique_ptr<httplib::Client> request_client(int port) {
    auto client = std::make_unique<httplib::Client>(host(), port);
    client->set_connection_timeout(2s);
    client->set_read_timeout(2s);
    client->set_write_timeout(2s);
    return client;
}

int post_line(int port, const std::string& key, const std::string& body) {
    auto client = request_client(port);
    const auto result = client->Post("/play/" + key + "/line", body, "text/plain; charset=utf-8");
    return result ? result->status : 0;
}

int post_correct(int port, const std::string& key, const std::string& body) {
    auto client = request_client(port);
    const auto result = client->Post("/play/" + key + "/correct", body, "application/json");
    return result ? result->status : 0;
}

int post_retry(int port, const std::string& key, const std::string& body) {
    auto client = request_client(port);
    const auto result = client->Post("/play/" + key + "/retry", body, "text/plain; charset=utf-8");
    return result ? result->status : 0;
}

void require_status(int status, int expected, const std::string& what) {
    require(status == expected, what + " was answered " + std::to_string(status) + ", expected " +
                                    std::to_string(expected));
}

std::string status_of(const httplib::Result& result) {
    return result ? std::to_string(result->status) : "no answer (" + httplib::to_string(result.error()) + ")";
}

Stream::Stream(int port, const std::string& key, const std::string& last_event_id)
    : client_(host(), port), path_("/play/" + key + "/events") {
    client_.set_connection_timeout(2s);
    // The relay sends a comment line after 15 quiet seconds, so a stream silent for longer has hung.
    client_.set_read_timeout(20s);
    if (!last_event_id.empty()) request_headers_.emplace("Last-Event-ID", last_event_id);
    thread_ = std::thread([this] { run(); });
}

Stream::~Stream() {
    close();
}

void Stream::require_open(const std::string& what) {
    require(wait([this] { return opened_ || ended_; }, 5s), what + ": the stream did not open within 5 s");
    std::lock_guard<std::mutex> lock(mutex_);
    require(opened_, what + ": the stream ended before it opened (" + httplib::to_string(error_) + ")");
    require(status_ == 200, what + ": the stream was answered " + std::to_string(status_) + ", not 200");
    const auto type = response_headers_.find("Content-Type");
    require(type != response_headers_.end() && type->second == "text/event-stream",
            what + ": the stream's Content-Type is not text/event-stream");
}

template <typename Predicate>
bool Stream::wait(Predicate done, Clock::duration limit) {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, limit, done);
}

bool Stream::wait_for(const std::function<bool(const std::vector<Event>&)>& done, Clock::duration limit) {
    return wait([&] { return done(events_); }, limit);
}

bool Stream::wait_type(const std::string& type, std::size_t count, Clock::duration limit) {
    return wait([&] { return count_type(events_, type) >= count; }, limit);
}

bool Stream::wait_ended(Clock::duration limit) {
    return wait([this] { return ended_; }, limit);
}

std::vector<Event> Stream::events() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return events_;
}

std::string Stream::header(const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = response_headers_.find(name);
    return it == response_headers_.end() ? std::string() : it->second;
}

std::string Stream::problem() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return problem_;
}

void Stream::close() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        closing_ = true;
    }
    client_.stop();
    if (thread_.joinable()) thread_.join();
}

void Stream::run() {
    auto result = client_.Get(
        path_, request_headers_,
        [this](const httplib::Response& res) {
            std::lock_guard<std::mutex> lock(mutex_);
            opened_ = true;
            status_ = res.status;
            response_headers_ = res.headers;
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
void Stream::take(const char* data, std::size_t size) {
    pending_.append(data, size);
    std::size_t end = 0;
    while ((end = pending_.find("\n\n")) != std::string::npos) {
        const std::string block = pending_.substr(0, end);
        pending_.erase(0, end + 2);
        if (block == ": keep-alive") continue;
        const auto newline = block.find('\n');
        const std::string first = block.substr(0, newline);
        const std::string second = newline == std::string::npos ? std::string() : block.substr(newline + 1);
        const auto id = first.rfind("id: ", 0) == 0 ? parse_number(first.substr(4)) : std::nullopt;
        if (!id || second.rfind("data: ", 0) != 0 || second.find('\n') != std::string::npos) {
            if (problem_.empty()) problem_ = "unexpected text in the stream: \"" + block + "\"";
            continue;
        }
        Event event;
        event.id = *id;
        event.data = second.substr(6);
        event.message = nlohmann::json::parse(event.data, nullptr, false);
        if ((event.message.is_discarded() || !event.message.is_object()) && problem_.empty()) {
            problem_ = "event " + std::to_string(event.id) + "'s data is not a JSON object: " + event.data;
        }
        events_.push_back(std::move(event));
    }
}

std::size_t count_type(const std::vector<Event>& events, const std::string& type) {
    std::size_t count = 0;
    for (const Event& event : events) {
        if (type_of(event.message) == type) ++count;
    }
    return count;
}

void require_numbered(const std::vector<Event>& events, std::uint64_t first, const std::string& what) {
    for (std::size_t i = 0; i < events.size(); ++i) {
        require(events[i].id == first + i, what + ": message " + std::to_string(i + 1) + " is numbered " +
                                               std::to_string(events[i].id) + ", expected " +
                                               std::to_string(first + i));
        require(events[i].message.is_object(), what + ": message " + std::to_string(events[i].id) +
                                                   " is not a JSON object: " + events[i].data);
    }
}

std::vector<nlohmann::json> messages_of(const Stream& stream, const std::string& what) {
    require(stream.problem().empty(), what + ": " + stream.problem());
    const std::vector<Event> events = stream.events();
    require_numbered(events, 1, what);
    std::vector<nlohmann::json> messages;
    for (const Event& event : events) messages.push_back(event.message);
    return messages;
}

std::string type_of(const nlohmann::json& message) {
    return message.is_object() ? message.value("type", std::string()) : std::string();
}

nlohmann::json relay_message(const std::string& kind, const std::string& text) {
    return nlohmann::json{{"type", "relay"}, {"kind", kind}, {"text", text}};
}

nlohmann::json as_a_seat_receives(nlohmann::json message) {
    message.erase("digest");
    if (type_of(message) == "turn_end") message.erase("flags");
    return message;
}

void require_same_messages(const std::vector<nlohmann::json>& actual, const std::vector<nlohmann::json>& expected,
                           const std::string& what) {
    const std::size_t n = actual.size() < expected.size() ? actual.size() : expected.size();
    for (std::size_t i = 0; i < n; ++i) {
        require(actual[i] == expected[i], what + ": message " + std::to_string(i + 1) + " differs\n  expected: " +
                                              expected[i].dump() + "\n  received: " + actual[i].dump());
    }
    require(actual.size() == expected.size(), what + ": " + std::to_string(actual.size()) +
                                                  " messages received, expected " + std::to_string(expected.size()));
}

}  // namespace relay_test
