// The ways a streamed call to the provider can fail (BRIEF-S7-05, test 3; D-116), with the real
// Anthropic backend calling a stand-in on the local machine: a stream that breaks off, one that falls
// silent, one that ends in an error event, none of them tried again once text has arrived; and a busy
// provider, tried three times in all. No key and no network beyond 127.0.0.1.
#include <chrono>
#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"
#include "stand_in.hpp"

using namespace engine;
using engine_test::Answer;
using engine_test::StandIn;
using Clock = std::chrono::steady_clock;

namespace {

const std::string kKey = "sk-ant-made-up-key";

std::string event(const std::string& type, const std::string& rest) {
    return "event: " + type + "\ndata: {\"type\":\"" + type + "\"" + rest + "}\n\n";
}

// The start of a reply, up to and with the text "The gate creaks open.", which arrives in two pieces.
const std::string kStart =
    event("message_start", R"(,"message":{"id":"msg_01","type":"message","role":"assistant","content":[],)"
                           R"("model":"claude-opus-5-6","stop_reason":null,"stop_sequence":null,)"
                           R"("usage":{"input_tokens":25,"cache_creation_input_tokens":300,)"
                           R"("cache_read_input_tokens":4000,"output_tokens":1}})") +
    event("content_block_start", R"(,"index":0,"content_block":{"type":"text","text":""})") +
    event("ping", "") +
    event("content_block_delta", R"(,"index":0,"delta":{"type":"text_delta","text":"The gate "})") +
    event("content_block_delta", R"(,"index":0,"delta":{"type":"text_delta","text":"creaks open."})");
const std::string kText = "The gate creaks open.";
// What completes it.
const std::string kEnd =
    event("content_block_stop", R"(,"index":0)") +
    event("message_delta", R"(,"delta":{"stop_reason":"end_turn","stop_sequence":null},"usage":{"output_tokens":9})") +
    event("message_stop", "");

const std::string kOverloaded =
    R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"},"request_id":"req_01"})";

Answer stream(Answer::Way way, const std::string& body) {
    Answer a;
    a.way = way;
    a.body = body;
    return a;
}

Answer refusal(int status, const std::string& body) {
    Answer a;
    a.status = status;
    a.body = body;
    a.headers = {{"retry-after", "0"}};
    return a;
}

// What became of one streamed call.
struct Outcome {
    std::string error;                // ModelError's message, "" when it returned
    Response reply;                   // when it returned
    std::vector<std::string> pieces;  // the text passed on, piece by piece
    AnthropicUsage usage;
    Clock::duration took{};

    std::string text() const {
        std::string all;
        for (const std::string& p : pieces) all += p;
        return all;
    }
};

Outcome call(const StandIn& provider, long timeout_seconds) {
    AnthropicConfig cfg;
    cfg.api_key = kKey;
    cfg.base_url = provider.base_url();
    cfg.timeout_seconds = timeout_seconds;
    AnthropicBackend backend(cfg);

    Request req;
    req.system = "You are the Storyteller.";
    req.messages.push_back(Message{Role::User, {TextBlock{"I push the gate."}}});

    Outcome out;
    const Clock::time_point start = Clock::now();
    try {
        out.reply = backend.complete(req, [&](std::string_view piece) { out.pieces.emplace_back(piece); });
    } catch (const ModelError& e) {
        out.error = e.what();
    }
    out.took = Clock::now() - start;
    out.usage = backend.usage();

    CHECK(out.error.find(kKey) == std::string::npos);  // the key is in no message
    for (const engine_test::Seen& s : provider.seen()) {
        CHECK_EQ(s.method, std::string("POST"));
        CHECK_EQ(s.path, std::string("/v1/messages"));
        CHECK_EQ(s.header("x-api-key"), kKey);
        CHECK_EQ(s.header("anthropic-version"), std::string("2026-10-21"));
        CHECK_EQ(s.header("content-type"), std::string("application/json"));
        CHECK_EQ(s.body, anthropic_request_json(req, cfg, true));
    }
    return out;
}

bool starts_with(const std::string& text, const std::string& start) {
    return text.compare(0, start.size(), start) == 0;
}

// A failed call whose text had begun to arrive: the text passed on is what was sent, nothing is
// counted, and it was asked for once only.
void check_failed_after_text(const Outcome& out, const StandIn& provider) {
    CHECK_EQ(out.text(), kText);
    CHECK_EQ(out.usage.calls, 0);
    CHECK_EQ(provider.seen().size(), std::size_t{1});
}

// The good stream is behind each of the failures below, so that a second try would succeed and show.
void breaks_off() {
    StandIn provider({stream(Answer::Way::BreaksOff, kStart), stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome out = call(provider, 10);
    if (!starts_with(out.error, "the Anthropic stream broke off: ")) std::cerr << "    error: " << out.error << '\n';
    CHECK(starts_with(out.error, "the Anthropic stream broke off: "));
    check_failed_after_text(out, provider);

    // The same, but the connection ends properly, with the reply not complete.
    StandIn tidy({stream(Answer::Way::Stream, kStart), stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome ended = call(tidy, 10);
    CHECK_EQ(ended.error, std::string("the Anthropic stream ended before the reply was complete"));
    check_failed_after_text(ended, tidy);
}

void falls_silent() {
    StandIn provider({stream(Answer::Way::FallsSilent, kStart), stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome out = call(provider, 1);
    std::cout << "the silent stream failed after "
              << std::chrono::duration_cast<std::chrono::milliseconds>(out.took).count() << " ms: " << out.error
              << '\n';
    CHECK(starts_with(out.error, "the Anthropic stream broke off: "));
    // libcurl works out a transfer's speed over several seconds, so one second of silence takes longer.
    CHECK(out.took >= std::chrono::seconds(1));
    CHECK(out.took < std::chrono::seconds(20));
    check_failed_after_text(out, provider);
}

void ends_in_an_error() {
    StandIn provider({stream(Answer::Way::Stream, kStart + "event: error\ndata: " + kOverloaded + "\n\n"),
                      stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome out = call(provider, 10);
    CHECK_EQ(out.error, std::string("Anthropic API error: Overloaded"));
    check_failed_after_text(out, provider);
}

void busy_then_answers() {
    StandIn provider({refusal(529, kOverloaded), refusal(529, kOverloaded),
                      stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome out = call(provider, 10);
    CHECK_EQ(out.error, std::string());
    CHECK_EQ(provider.seen().size(), std::size_t{3});
    CHECK_EQ(out.text(), kText);
    CHECK_EQ(out.reply.content.size(), std::size_t{1});
    if (!out.reply.content.empty()) {
        const auto* t = std::get_if<TextBlock>(&out.reply.content.front());
        CHECK(t != nullptr);
        if (t) CHECK_EQ(t->text, kText);
    }
    CHECK(out.reply.stop == StopReason::Finished);
    CHECK_EQ(out.reply.input_tokens, 4325);
    CHECK_EQ(out.reply.cached_tokens, 4000);
    CHECK_EQ(out.reply.written_tokens, 300);
    CHECK_EQ(out.reply.output_tokens, 9);
    CHECK_EQ(out.reply.model, std::string("claude-opus-5-6"));
    CHECK_EQ(out.usage.calls, 1);  // the two refused tries count for nothing
}

void always_busy() {
    StandIn provider({refusal(529, kOverloaded)});
    const Outcome out = call(provider, 10);
    CHECK_EQ(out.error, std::string("Anthropic API error 529: Overloaded"));
    CHECK_EQ(provider.seen().size(), std::size_t{3});
    CHECK(out.pieces.empty());
    CHECK_EQ(out.usage.calls, 0);
}

void refused_at_once() {
    StandIn provider({refusal(400, R"({"type":"error","error":{"type":"invalid_request_error",)"
                                   R"("message":"max_tokens: must be at least 1"}})"),
                      stream(Answer::Way::Stream, kStart + kEnd)});
    const Outcome out = call(provider, 10);
    CHECK_EQ(out.error, std::string("Anthropic API error 400: max_tokens: must be at least 1"));
    CHECK_EQ(provider.seen().size(), std::size_t{1});
    CHECK(out.pieces.empty());
    CHECK_EQ(out.usage.calls, 0);
}

}  // namespace

int main() {
    breaks_off();
    falls_silent();
    ends_in_an_error();
    busy_then_answers();
    always_busy();
    refused_at_once();
    return test_result();
}
