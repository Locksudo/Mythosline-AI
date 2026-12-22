// include/engine/anthropic_backend.hpp
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "engine/model.hpp"

namespace engine {

struct AnthropicConfig {
    std::string api_key;                                // never printed or logged
    std::string model = "claude-opus-5-6";             // the default for every role (D-097)
    std::string base_url = "https://api.anthropic.com";
    long timeout_seconds = 120;
    int max_retries = 2;                                // for HTTP 429, 500-599 and connection failures
    // How deeply the model reasons (design section 11): low, medium, high, xhigh or max. Sent on every
    // request as output_config.effort, so no model runs at a level nobody chose (BRIEF-S6-11).
    std::string effort = "medium";
};

// The provider's own figures for the calls a backend has made, for people to read (the live check).
// The engine's turn logic never reads them; it uses Response's counts.
struct AnthropicUsage {
    int calls = 0;                          // replies parsed
    std::int64_t input_tokens = 0;          // usage.input_tokens: not read from or written to the cache
    std::int64_t cache_write_tokens = 0;    // usage.cache_creation_input_tokens
    std::int64_t cache_read_tokens = 0;     // usage.cache_read_input_tokens
    std::int64_t output_tokens = 0;         // usage.output_tokens
};

class AnthropicBackend : public ModelBackend {
public:
    explicit AnthropicBackend(AnthropicConfig cfg);
    Response complete(const Request& req, const TextFunction& on_text) override;  // throws ModelError
    static bool available();                         // false when built with ENGINE_ANTHROPIC=OFF
    const AnthropicUsage& usage() const;             // every reply parsed so far, added up
private:
    AnthropicConfig cfg_;
    AnthropicUsage usage_;
};

// What the provider says of an API key (design section 13, D-113).
enum class KeyState { Accepted, Refused, Unreachable };
struct KeyCheck {
    KeyState state = KeyState::Unreachable;
    std::string reason;    // empty when accepted
};
// Asks the provider about each of `models`, sending no prompt: one GET of <base_url>/v1/models/<model>
// for each different one, in the order given, with the headers and the tries of a real call, stopping
// at the first that is not answered with 200.
//   Accepted     every model was answered with 200
//   Refused      a status from 400 to 499 but 429; or, with nothing sent, no key, a key with a line
//                break in it, no model, or a name that cannot be a model's
//   Unreachable  no connection, or any other status, 429 and 500 to 599 after the last try; and
//                always in a build without libcurl
// Never throws for what the provider says, and the key is in no reason.
KeyCheck anthropic_check_key(const AnthropicConfig& cfg, const std::vector<std::string>& models);

// The translation on its own, so it can be tested without a network.
// The POST body: model, max_tokens, output_config (cfg.effort), then system, messages and tools. With
// `stream`, the same body with "stream":true added as its last member.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg, bool stream = false);
// If `usage` is not null, the reply's figures are added to it.
Response anthropic_parse_response(std::string_view body, AnthropicUsage* usage = nullptr);  // throws ModelError

// Builds a Response from a streamed reply's server-sent events (design section 11), fed the body's
// bytes as they arrive, split anywhere. Needs no network: the backend feeds it what libcurl
// receives, and tests feed it text. Given the stream of a reply, finish() returns exactly what
// anthropic_parse_response returns for the same reply sent whole.
class AnthropicStreamReader {
public:
    // `on_text` may be empty. If `usage` is not null, the reply's figures are added to it once, when
    // finish() returns; never when anything throws.
    explicit AnthropicStreamReader(TextFunction on_text = {}, AnthropicUsage* usage = nullptr);
    ~AnthropicStreamReader();
    AnthropicStreamReader(const AnthropicStreamReader&) = delete;
    AnthropicStreamReader& operator=(const AnthropicStreamReader&) = delete;

    // Takes the next bytes of the body. Passes text to `on_text` as it arrives. Throws ModelError
    // when an event is an error event or cannot be read; an exception from `on_text` passes out.
    void feed(std::string_view bytes);
    // The body has ended. Throws ModelError if the reply did not end with message_stop.
    Response finish();
    // Once feed() or finish() has thrown, or finish() has returned, the reader is not used again.

private:
    struct State;
    std::unique_ptr<State> state_;
};

std::string anthropic_tool_name(std::string_view engine_name);  // "action.check" -> "action-check"
std::string engine_tool_name(std::string_view anthropic_name);  // "action-check" -> "action.check"

}  // namespace engine
