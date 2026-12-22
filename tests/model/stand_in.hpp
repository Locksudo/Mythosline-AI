// A stand-in for the model provider (design section 12, D-116): a small web server on a free port of
// 127.0.0.1 that gives the answers it was told to give, in order, and remembers every request it
// received. stand_in.cpp builds it from the vendored cpp-httplib, and is the only file of the engine or
// its tests that includes it; model_provider_failures and model_check_key share it.
#pragma once
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace engine_test {

// One request as it arrived.
struct Seen {
    std::string method;  // "GET" or "POST"
    std::string path;    // as sent, any query string included
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;

    // How many times the header `name` (in any case) was sent, and its first value ("" if none was).
    std::size_t header_count(const std::string& name) const;
    std::string header(const std::string& name) const;
};

// What the stand-in answers with.
struct Answer {
    enum class Way {
        Whole,      // status, headers and body at once, as JSON
        Stream,     // the body as server-sent events, and then the stream's proper end
        BreaksOff,  // the body as server-sent events, and then the connection is closed part-way
        FallsSilent // the body as server-sent events, and then nothing, the connection left open
    };
    int status = 200;
    std::string body;
    Way way = Way::Whole;
    std::vector<std::pair<std::string, std::string>> headers{};  // beside the content type
};

class StandIn {
public:
    // Starts listening. Request n gets answers[n]; every request past the last gets the last one again.
    explicit StandIn(std::vector<Answer> answers);
    ~StandIn();  // stops, ending any stream still open
    StandIn(const StandIn&) = delete;
    StandIn& operator=(const StandIn&) = delete;

    std::string base_url() const;     // "http://127.0.0.1:<port>"
    std::vector<Seen> seen() const;   // every request received so far, in order

private:
    struct State;
    std::unique_ptr<State> state_;
};

}  // namespace engine_test
