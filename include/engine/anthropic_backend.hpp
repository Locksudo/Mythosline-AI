// include/engine/anthropic_backend.hpp
#pragma once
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

class AnthropicBackend : public ModelBackend {
public:
    explicit AnthropicBackend(AnthropicConfig cfg);
    Response complete(const Request& req) override;  // throws ModelError
    static bool available();                         // false when built with ENGINE_ANTHROPIC=OFF
private:
    AnthropicConfig cfg_;
};

// The translation on its own, so it can be tested without a network.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg);  // the POST body
Response anthropic_parse_response(std::string_view body);                           // throws ModelError
std::string anthropic_tool_name(std::string_view engine_name);  // "action.check" -> "action-check"
std::string engine_tool_name(std::string_view anthropic_name);  // "action-check" -> "action.check"

}  // namespace engine
