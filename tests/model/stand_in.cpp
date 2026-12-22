#include "stand_in.hpp"

#include <httplib.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <thread>

namespace engine_test {
namespace {

using namespace std::chrono_literals;

const std::string kHost = "127.0.0.1";
// How often a silent stream looks whether its client has gone or the server is stopping.
constexpr auto kPollInterval = 20ms;

bool same_name(const std::string& a, const std::string& b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [&](char x, char y) { return lower(x) == lower(y); });
}

}  // namespace

std::size_t Seen::header_count(const std::string& name) const {
    return static_cast<std::size_t>(
        std::count_if(headers.begin(), headers.end(), [&](const auto& h) { return same_name(h.first, name); }));
}

std::string Seen::header(const std::string& name) const {
    for (const auto& [key, value] : headers) {
        if (same_name(key, name)) return value;
    }
    return {};
}

struct StandIn::State {
    std::vector<Answer> answers;
    httplib::Server server;
    int port = 0;
    std::thread thread;

    mutable std::mutex mutex;         // guards `seen` and `stopping`
    std::condition_variable changed;  // the server is stopping
    std::vector<Seen> seen;
    bool stopping = false;

    void answer(const httplib::Request& req, httplib::Response& res);
    void stream(const Answer& given, httplib::Response& res);
    // Waits a moment; false once the server is stopping.
    bool wait() {
        std::unique_lock<std::mutex> lock(mutex);
        return !changed.wait_for(lock, kPollInterval, [&] { return stopping; });
    }
};

void StandIn::State::answer(const httplib::Request& req, httplib::Response& res) {
    std::size_t number = 0;
    {
        std::lock_guard<std::mutex> lock(mutex);
        number = seen.size();
        seen.push_back(Seen{req.method, req.target, {req.headers.begin(), req.headers.end()}, req.body});
    }
    const Answer& given = answers[std::min(number, answers.size() - 1)];
    res.status = given.status;
    for (const auto& [name, value] : given.headers) res.set_header(name, value);
    if (given.way == Answer::Way::Whole) res.set_content(given.body, "application/json");
    else stream(given, res);
}

// cpp-httplib calls the provider again and again, on this request's thread: true with nothing written
// asks to be called again, done() ends the stream properly, and false closes the connection at once.
void StandIn::State::stream(const Answer& given, httplib::Response& res) {
    res.set_chunked_content_provider(
        "text/event-stream", [this, &given](std::size_t offset, httplib::DataSink& sink) {
            if (offset == 0 && !given.body.empty()) return sink.write(given.body.data(), given.body.size());
            switch (given.way) {
            case Answer::Way::BreaksOff: return false;
            case Answer::Way::FallsSilent: return sink.is_writable() && wait();
            default: sink.done(); return true;
            }
        });
}

StandIn::StandIn(std::vector<Answer> answers) : state_(std::make_unique<State>()) {
    if (answers.empty()) throw std::logic_error("the stand-in has no answer to give");
    State& s = *state_;
    s.answers = std::move(answers);
    const auto handler = [&s](const httplib::Request& req, httplib::Response& res) { s.answer(req, res); };
    s.server.Get(".*", handler);
    s.server.Post(".*", handler);
    s.port = s.server.bind_to_any_port(kHost);
    if (s.port <= 0) throw std::runtime_error("the stand-in could not bind to a free port on " + kHost);
    s.thread = std::thread([&s] { s.server.listen_after_bind(); });
    s.server.wait_until_ready();
}

StandIn::~StandIn() {
    State& s = *state_;
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.stopping = true;
    }
    s.changed.notify_all();
    s.server.stop();
    s.thread.join();
}

std::string StandIn::base_url() const {
    return "http://" + kHost + ":" + std::to_string(state_->port);
}

std::vector<Seen> StandIn::seen() const {
    std::lock_guard<std::mutex> lock(state_->mutex);
    return state_->seen;
}

}  // namespace engine_test
