// Built instead of anthropic_backend.cpp when ENGINE_ANTHROPIC is OFF: no libcurl, no HTTP call.
#include <utility>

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

}  // namespace engine
