// The check of an API key (BRIEF-S7-05, choice 5 and test 4; design section 13, D-113) against a
// stand-in on the local machine: what is asked, how often, and what is made of each answer. The rows
// that send nothing are in model_anthropic_backend, which runs in both builds. The key is made up, and
// nothing leaves 127.0.0.1.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"
#include "stand_in.hpp"

using namespace engine;
using engine_test::Answer;
using engine_test::Seen;
using engine_test::StandIn;

namespace {

const std::string kKey = "sk-ant-made-up-key";
const std::string kThinker = "claude-opus-5-6";
const std::string kNarrator = "claude-sonnet-5-6";
const std::string kSummary = "claude-haiku-5-5";

Answer description(const std::string& model) {
    Answer a;
    a.body = R"({"type":"model","id":")" + model + R"(","display_name":"A model"})";
    return a;
}

// An error as the API words it, asking for no wait before another try.
Answer error(int status, const std::string& type, const std::string& message) {
    Answer a;
    a.status = status;
    a.body = R"({"type":"error","error":{"type":")" + type + R"(","message":")" + message + R"("}})";
    a.headers = {{"retry-after", "0"}};
    return a;
}

AnthropicConfig config(const std::string& base_url) {
    AnthropicConfig cfg;
    cfg.api_key = kKey;
    cfg.base_url = base_url;
    cfg.timeout_seconds = 10;
    return cfg;
}

// Every check goes through here, so the made-up key is looked for in every reason given, and only an
// accepted key has none.
KeyCheck check(const AnthropicConfig& cfg, const std::vector<std::string>& models) {
    const KeyCheck k = anthropic_check_key(cfg, models);
    CHECK(k.reason.find(kKey) == std::string::npos);
    CHECK_EQ(k.reason.empty(), k.state == KeyState::Accepted);
    return k;
}

std::vector<std::string> paths(const StandIn& provider) {
    std::vector<std::string> out;
    for (const Seen& s : provider.seen()) out.push_back(s.path);
    return out;
}

using Paths = std::vector<std::string>;

void accepted() {
    StandIn provider({description(kThinker), description(kNarrator)});
    // A '/' at the end of the base URL is dropped, as it is for a real call.
    CHECK(check(config(provider.base_url() + "/"), {kThinker, kNarrator}).state == KeyState::Accepted);
    CHECK((paths(provider) == Paths{"/v1/models/" + kThinker, "/v1/models/" + kNarrator}));
    for (const Seen& s : provider.seen()) {
        CHECK_EQ(s.method, std::string("GET"));
        CHECK_EQ(s.header_count("x-api-key"), std::size_t{1});
        CHECK_EQ(s.header("x-api-key"), kKey);
        CHECK_EQ(s.header_count("anthropic-version"), std::size_t{1});
        CHECK_EQ(s.header("anthropic-version"), std::string("2026-10-21"));
        // No prompt goes with it, nor anything about one.
        CHECK_EQ(s.header_count("content-type"), std::size_t{0});
        CHECK_EQ(s.body, std::string());
    }
}

// Roles that share a model are asked about once, wherever they stand.
void each_model_once() {
    StandIn same({description(kThinker)});
    CHECK(check(config(same.base_url()), {kThinker, kThinker}).state == KeyState::Accepted);
    CHECK((paths(same) == Paths{"/v1/models/" + kThinker}));

    StandIn apart({description(kThinker)});
    CHECK(check(config(apart.base_url()), {kThinker, kNarrator, kThinker}).state == KeyState::Accepted);
    CHECK((paths(apart) == Paths{"/v1/models/" + kThinker, "/v1/models/" + kNarrator}));
}

// Any status from 400 to 499 but 429 refuses, at the first try and with the provider's reason.
void refused() {
    StandIn bad_key({error(401, "authentication_error", "invalid x-api-key")});
    const KeyCheck k = check(config(bad_key.base_url()), {kThinker, kNarrator});
    CHECK(k.state == KeyState::Refused);
    CHECK_EQ(k.reason, std::string("Anthropic API error 401: invalid x-api-key"));
    CHECK((paths(bad_key) == Paths{"/v1/models/" + kThinker}));  // and the next model is not asked about

    // The second of three models is the one this key may not use.
    StandIn bad_model({description(kThinker), error(404, "not_found_error", "model: " + kNarrator)});
    const KeyCheck m = check(config(bad_model.base_url()), {kThinker, kNarrator, kSummary});
    CHECK(m.state == KeyState::Refused);
    CHECK_EQ(m.reason, "Anthropic API error 404: model: " + kNarrator);
    CHECK((paths(bad_model) == Paths{"/v1/models/" + kThinker, "/v1/models/" + kNarrator}));

    for (const int status : {400, 402, 403, 428, 430, 499}) {
        StandIn provider({error(status, "some_error", "no")});
        const KeyCheck r = check(config(provider.base_url()), {kThinker});
        CHECK(r.state == KeyState::Refused);
        CHECK_EQ(r.reason, "Anthropic API error " + std::to_string(status) + ": no");
        CHECK_EQ(provider.seen().size(), std::size_t{1});
    }
}

// A busy or failing provider says nothing of the key, after three tries as for a real call.
void unreachable() {
    for (const int status : {429, 500, 503, 529, 599}) {
        StandIn provider({error(status, "some_error", "not now")});
        const KeyCheck k = check(config(provider.base_url()), {kThinker, kNarrator});
        CHECK(k.state == KeyState::Unreachable);
        CHECK_EQ(k.reason, "Anthropic API error " + std::to_string(status) + ": not now");
        CHECK((paths(provider) == Paths(3, "/v1/models/" + kThinker)));
    }

    // One that answers in time is believed.
    StandIn recovers({error(529, "overloaded_error", "Overloaded"), error(500, "api_error", "Internal"),
                      description(kThinker)});
    CHECK(check(config(recovers.base_url()), {kThinker}).state == KeyState::Accepted);
    CHECK_EQ(recovers.seen().size(), std::size_t{3});

    // No connection: nothing listens on port 1. One try, since each more would wait whole seconds.
    AnthropicConfig nobody = config("http://127.0.0.1:1");
    nobody.max_retries = 0;
    const KeyCheck k = check(nobody, {kThinker});
    CHECK(k.state == KeyState::Unreachable);
    CHECK_EQ(k.reason.rfind("could not reach the Anthropic API: ", 0), std::size_t{0});
}

// A status outside the table is no word from the provider about the key. A redirect is one: it is not
// followed, so the key goes nowhere but where it was meant to.
void redirected() {
    StandIn elsewhere({description(kThinker)});
    Answer moved;
    moved.status = 302;
    moved.headers = {{"location", elsewhere.base_url() + "/v1/models/" + kThinker}};
    StandIn provider({moved});
    const KeyCheck k = check(config(provider.base_url()), {kThinker});
    CHECK(k.state == KeyState::Unreachable);
    CHECK_EQ(k.reason, std::string("Anthropic API error 302"));
    CHECK_EQ(provider.seen().size(), std::size_t{1});
    CHECK_EQ(elsewhere.seen().size(), std::size_t{0});
}

}  // namespace

int main() {
    accepted();
    each_model_once();
    refused();
    unreachable();
    redirected();
    return test_result();
}
