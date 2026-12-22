// Built instead of anthropic_backend.cpp when ENGINE_ANTHROPIC is OFF: no libcurl, no HTTP call.
#include <string>
#include <utility>
#include <vector>

#include "engine/anthropic_backend.hpp"

namespace engine {

AnthropicBackend::AnthropicBackend(AnthropicConfig cfg) : cfg_(std::move(cfg)) {}

Response AnthropicBackend::complete(const Request&, const TextFunction&) {
    throw ModelError("this build has no Anthropic backend (ENGINE_ANTHROPIC=OFF)");
}

bool AnthropicBackend::available() {
    return false;
}

// Nothing is ever called, so the tally stays all zero.
const AnthropicUsage& AnthropicBackend::usage() const {
    return usage_;
}

KeyCheck anthropic_check_key(const AnthropicConfig&, const std::vector<std::string>&) {
    return KeyCheck{KeyState::Unreachable, "this build has no Anthropic backend"};
}

}  // namespace engine
