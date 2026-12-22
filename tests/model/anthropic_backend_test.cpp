// The Anthropic backend without a network: whether it was built, the errors it raises before any
// connection (which leave its usage tally at zero), the retry and error-message rules of its HTTP
// call, and the parts of the key check that send nothing (src/model/anthropic_detail.hpp).
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "anthropic_detail.hpp"
#include "check.hpp"
#include "engine/anthropic_backend.hpp"

#ifndef ENGINE_TEST_ANTHROPIC
#error "tests/model/CMakeLists.txt defines ENGINE_TEST_ANTHROPIC as 1 or 0"
#endif

using namespace engine;
namespace detail = engine::anthropic_detail;

namespace {

Request hello() {
    Request req;
    req.messages.push_back(Message{Role::User, {TextBlock{"Hello."}}});
    return req;
}

// Runs `f`, which must throw ModelError, and returns its message ("<no throw>" if it did not).
template <typename F>
std::string model_error(F f) {
    try {
        f();
    } catch (const ModelError& e) {
        return e.what();
    } catch (...) {
        return "<other exception>";
    }
    return "<no throw>";
}

// A text function that counts its calls in `calls`. No failure here may call it (BRIEF-S3-01).
TextFunction counting(int& calls) {
    return [&calls](std::string_view) { ++calls; };
}

void check_key_check(const KeyCheck& got, KeyState state, const std::string& reason) {
    CHECK(got.state == state);
    CHECK_EQ(got.reason, reason);
    CHECK(got.reason.find("sk-ant-secret") == std::string::npos);
}

// The tally of a backend that has parsed no reply.
void check_no_usage(const AnthropicUsage& u) {
    CHECK_EQ(u.calls, 0);
    CHECK_EQ(u.input_tokens, std::int64_t{0});
    CHECK_EQ(u.cache_write_tokens, std::int64_t{0});
    CHECK_EQ(u.cache_read_tokens, std::int64_t{0});
    CHECK_EQ(u.output_tokens, std::int64_t{0});
}

#if ENGINE_TEST_ANTHROPIC

void test_built() {
    CHECK(AnthropicBackend::available());
    // Each failure below is also provoked with a text function given: the message is the same, and
    // the function is never called.
    int text_calls = 0;
    const TextFunction record = counting(text_calls);

    // Each of these fails before any connection is attempted.
    AnthropicConfig cfg;
    cfg.base_url = "unsupported-scheme://api.example.invalid";  // and libcurl could not reach this anyway
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(hello(), {}); }),
             std::string("no Anthropic API key was given"));
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(hello(), record); }),
             std::string("no Anthropic API key was given"));

    cfg.api_key = "sk-ant-secret\r\nx-injected: 1";
    const std::string broken = model_error([&] { AnthropicBackend(cfg).complete(hello(), {}); });
    CHECK_EQ(broken, std::string("the Anthropic API key contains a line break"));
    CHECK(broken.find("sk-ant-secret") == std::string::npos);
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(hello(), record); }), broken);

    cfg.api_key = "sk-ant-secret-key";
    Request other = hello();
    other.messages.push_back(Message{Role::Assistant, {OpaqueBlock{"openai", "{}"}}});
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(other, {}); }),
             std::string("cannot send a 'openai' block to the Anthropic API"));
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(other, record); }),
             std::string("cannot send a 'openai' block to the Anthropic API"));

    // A URL libcurl rejects without opening a connection: the transfer fails at once, is not
    // retried, and the key is not in the message.
    const std::string unreachable = model_error([&] { AnthropicBackend(cfg).complete(hello(), {}); });
    CHECK(unreachable.rfind("could not reach the Anthropic API: ", 0) == 0);
    CHECK(unreachable.find("sk-ant-secret-key") == std::string::npos);
    // Timed once libcurl is initialised: a retry would first wait 1 second.
    const auto start = std::chrono::steady_clock::now();
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(hello(), {}); }), unreachable);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
    CHECK_EQ(model_error([&] { AnthropicBackend(cfg).complete(hello(), record); }), unreachable);

    // The tally starts at zero, and calls that fail before any reply add nothing to it.
    AnthropicBackend backend(cfg);
    check_no_usage(backend.usage());
    CHECK_EQ(model_error([&] { backend.complete(hello(), {}); }), unreachable);
    CHECK_EQ(model_error([&] { backend.complete(other, {}); }),
             std::string("cannot send a 'openai' block to the Anthropic API"));
    CHECK_EQ(model_error([&] { backend.complete(hello(), record); }), unreachable);
    CHECK_EQ(model_error([&] { backend.complete(other, record); }),
             std::string("cannot send a 'openai' block to the Anthropic API"));
    check_no_usage(backend.usage());
    CHECK_EQ(text_calls, 0);
}

// The refusals of the key check that send nothing. The base URL is one libcurl cannot reach, so a check
// that tried to ask would come back unreachable, as the last one does.
void test_check_key() {
    AnthropicConfig cfg;
    cfg.base_url = "unsupported-scheme://api.example.invalid";
    const std::vector<std::string> models = {"claude-opus-5-6"};
    check_key_check(anthropic_check_key(cfg, models), KeyState::Refused, "no Anthropic API key was given");
    cfg.api_key = "sk-ant-secret\r\nx-injected: 1";
    check_key_check(anthropic_check_key(cfg, models), KeyState::Refused,
                    "the Anthropic API key contains a line break");
    cfg.api_key = "sk-ant-secret-key";
    // Every name is looked at before the first is asked about.
    check_key_check(anthropic_check_key(cfg, {"claude-opus-5-6", "../v1/files"}), KeyState::Refused,
                    "'../v1/files' is not a model's name");
    check_key_check(anthropic_check_key(cfg, {}), KeyState::Refused, "no model was named");

    const KeyCheck asked = anthropic_check_key(cfg, models);
    CHECK(asked.state == KeyState::Unreachable);
    CHECK(asked.reason.rfind("could not reach the Anthropic API: ", 0) == 0);
    CHECK(asked.reason.find("sk-ant-secret-key") == std::string::npos);
}

#else

void test_built() {
    CHECK(!AnthropicBackend::available());
    AnthropicConfig cfg;
    cfg.api_key = "sk-ant-secret-key";
    AnthropicBackend backend(cfg);
    ModelBackend& model = backend;
    CHECK_EQ(model_error([&] { model.complete(hello(), {}); }),
             std::string("this build has no Anthropic backend (ENGINE_ANTHROPIC=OFF)"));
    // With a text function given: the same message, and the function is never called.
    int text_calls = 0;
    CHECK_EQ(model_error([&] { model.complete(hello(), counting(text_calls)); }),
             std::string("this build has no Anthropic backend (ENGINE_ANTHROPIC=OFF)"));
    CHECK_EQ(text_calls, 0);
    check_no_usage(backend.usage());  // all zero in this build, always
}

// Whatever it is given, this build cannot ask.
void test_check_key() {
    const std::string reason = "this build has no Anthropic backend";
    AnthropicConfig cfg;
    check_key_check(anthropic_check_key(cfg, {"claude-opus-5-6"}), KeyState::Unreachable, reason);
    cfg.api_key = "sk-ant-secret-key";
    check_key_check(anthropic_check_key(cfg, {"claude-opus-5-6"}), KeyState::Unreachable, reason);
    check_key_check(anthropic_check_key(cfg, {"not a name"}), KeyState::Unreachable, reason);
}

#endif

// What the key check decides without asking, in either build.
void test_refused_unsent() {
    using Models = std::vector<std::string>;
    const auto refused = [](std::string_view key, const Models& models) {
        const std::optional<KeyCheck> k = detail::refused_unsent(key, models);
        if (!k) return std::string("<asked>");
        CHECK(k->state == KeyState::Refused);
        CHECK(k->reason.find("sk-ant-secret") == std::string::npos);
        return k->reason;
    };
    const std::string key = "sk-ant-secret-key";
    const Models opus = {"claude-opus-5-6"};
    CHECK_EQ(refused(key, opus), std::string("<asked>"));
    CHECK_EQ(refused("", opus), std::string("no Anthropic API key was given"));
    CHECK_EQ(refused("sk-ant-secret\nx", opus), std::string("the Anthropic API key contains a line break"));
    CHECK_EQ(refused("sk-ant-secret\r", opus), std::string("the Anthropic API key contains a line break"));
    CHECK_EQ(refused("", {"a b"}), std::string("no Anthropic API key was given"));  // the key comes first

    CHECK_EQ(refused(key, {"claude-opus-5-6", "Some.Model_7"}), std::string("<asked>"));
    for (const std::string name : {"a/b", "a b", "a?b", "a%2fb", "a#b", "a\nb", "mod\xC3\xA8le", ""}) {
        CHECK_EQ(refused(key, {name}), "'" + name + "' is not a model's name");
        CHECK_EQ(refused(key, {"claude-opus-5-6", name}), "'" + name + "' is not a model's name");
    }
    CHECK_EQ(refused(key, {}), std::string("no model was named"));

    CHECK((detail::each_once({"b", "a", "b", "c", "a"}) == Models{"b", "a", "c"}));
    CHECK(detail::each_once({}).empty());
}

// What the key check makes of each status, in either build.
void test_key_check_of() {
    check_key_check(detail::key_check_of(200, R"({"type":"model","id":"claude-opus-5-6"})"), KeyState::Accepted, "");
    const std::string body = R"({"type":"error","error":{"type":"some_error","message":"no"}})";
    for (long status : {400L, 401L, 403L, 404L, 428L, 430L, 499L})
        check_key_check(detail::key_check_of(status, body), KeyState::Refused,
                        "Anthropic API error " + std::to_string(status) + ": no");
    for (long status : {0L, 204L, 302L, 399L, 429L, 500L, 529L, 599L, 600L})
        check_key_check(detail::key_check_of(status, body), KeyState::Unreachable,
                        "Anthropic API error " + std::to_string(status) + ": no");
    check_key_check(detail::key_check_of(403, "<html>"), KeyState::Refused, "Anthropic API error 403");
}

void test_url() {
    CHECK_EQ(detail::messages_url("https://api.anthropic.com"), std::string("https://api.anthropic.com/v1/messages"));
    CHECK_EQ(detail::messages_url("https://api.anthropic.com/"), std::string("https://api.anthropic.com/v1/messages"));
    CHECK_EQ(detail::messages_url("http://localhost:8080//"), std::string("http://localhost:8080/v1/messages"));
    CHECK_EQ(detail::model_url("https://api.anthropic.com", "claude-opus-5-6"),
             std::string("https://api.anthropic.com/v1/models/claude-opus-5-6"));
    CHECK_EQ(detail::model_url("http://localhost:8080//", "a.b-c_1"), std::string("http://localhost:8080/v1/models/a.b-c_1"));
    CHECK_EQ(std::string(detail::api_version), std::string("2026-10-21"));
}

void test_retry_status() {
    for (long status : {429L, 500L, 502L, 503L, 529L, 599L}) CHECK(detail::should_retry_status(status));
    for (long status : {0L, 200L, 400L, 401L, 403L, 404L, 413L, 428L, 430L, 499L, 600L})
        CHECK(!detail::should_retry_status(status));
}

void test_retry_delay() {
    // No retry-after header: 1 second, then 4 seconds.
    CHECK_EQ(detail::retry_delay_seconds(0, ""), 1);
    CHECK_EQ(detail::retry_delay_seconds(1, ""), 4);
    CHECK_EQ(detail::retry_delay_seconds(2, ""), 4);
    // A whole number of seconds is honoured, at most 30.
    CHECK_EQ(detail::retry_delay_seconds(0, "7"), 7);
    CHECK_EQ(detail::retry_delay_seconds(1, "7"), 7);
    CHECK_EQ(detail::retry_delay_seconds(0, " 12\r\n"), 12);
    CHECK_EQ(detail::retry_delay_seconds(0, "0"), 0);
    CHECK_EQ(detail::retry_delay_seconds(0, "30"), 30);
    CHECK_EQ(detail::retry_delay_seconds(0, "31"), 30);
    CHECK_EQ(detail::retry_delay_seconds(0, "120"), 30);
    CHECK_EQ(detail::retry_delay_seconds(0, "99999999999999999999999"), 30);
    // Anything else falls back to the defaults.
    CHECK_EQ(detail::retry_delay_seconds(0, "Wed, 21 Oct 2026 07:28:00 GMT"), 1);
    CHECK_EQ(detail::retry_delay_seconds(1, "1.5"), 4);
    CHECK_EQ(detail::retry_delay_seconds(0, "-3"), 1);
    CHECK_EQ(detail::retry_delay_seconds(0, "  "), 1);
}

void test_error_messages() {
    const std::string overloaded =
        R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"},"request_id":"req_1"})";
    CHECK_EQ(detail::error_message(overloaded), std::string("Overloaded"));
    CHECK_EQ(detail::status_error(529, overloaded), std::string("Anthropic API error 529: Overloaded"));
    CHECK_EQ(detail::status_error(400, R"({"type":"error","error":{"type":"invalid_request_error",)"
                                       R"("message":"max_tokens: must be at least 1"}})"),
             std::string("Anthropic API error 400: max_tokens: must be at least 1"));
    CHECK_EQ(detail::error_message("<html>502 Bad Gateway</html>"), std::string(""));
    CHECK_EQ(detail::status_error(502, "<html>502 Bad Gateway</html>"), std::string("Anthropic API error 502"));
    CHECK_EQ(detail::status_error(401, R"({"type":"error","error":{"type":"authentication_error"}})"),
             std::string("Anthropic API error 401"));
    CHECK_EQ(detail::status_error(404, ""), std::string("Anthropic API error 404"));
}

}  // namespace

int main() {
    test_built();
    test_check_key();
    test_refused_unsent();
    test_key_check_of();
    test_url();
    test_retry_status();
    test_retry_delay();
    test_error_messages();
    return test_result();
}
