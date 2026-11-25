// The Anthropic backend without a network: whether it was built, the errors it raises before any
// connection (which leave its usage tally at zero), and the retry and error-message rules of its HTTP
// call (src/model/anthropic_detail.hpp).
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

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

#endif

void test_url() {
    CHECK_EQ(detail::messages_url("https://api.anthropic.com"), std::string("https://api.anthropic.com/v1/messages"));
    CHECK_EQ(detail::messages_url("https://api.anthropic.com/"), std::string("https://api.anthropic.com/v1/messages"));
    CHECK_EQ(detail::messages_url("http://localhost:8080//"), std::string("http://localhost:8080/v1/messages"));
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
    test_url();
    test_retry_status();
    test_retry_delay();
    test_error_messages();
    return test_result();
}
