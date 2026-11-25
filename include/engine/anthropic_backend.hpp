// include/engine/anthropic_backend.hpp
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include "engine/model.hpp"

namespace engine {

struct AnthropicConfig {
    std::string api_key;                                // never printed or logged
    std::string model = "claude-opus-5-5";
    std::string base_url = "https://api.anthropic.com";
    long timeout_seconds = 120;
    int max_retries = 2;                                // for HTTP 429, 500-599 and connection failures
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

// The translation on its own, so it can be tested without a network.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg);  // the POST body
// If `usage` is not null, the reply's figures are added to it.
Response anthropic_parse_response(std::string_view body, AnthropicUsage* usage = nullptr);  // throws ModelError
std::string anthropic_tool_name(std::string_view engine_name);  // "action.check" -> "action-check"
std::string engine_tool_name(std::string_view anthropic_name);  // "action-check" -> "action.check"

}  // namespace engine
