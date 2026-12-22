// Private to engine_model: the reading of the Messages API's JSON that the whole-reply reader
// (anthropic_json.cpp) and the stream reader (anthropic_stream.cpp) share, so that the two cannot
// drift apart. Defined in anthropic_json.cpp. This header is not under include/, so it may include
// nlohmann/json.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <json.hpp>

#include "engine/anthropic_backend.hpp"

namespace engine::anthropic_detail {

// ordered_json keeps an object's keys in the order they were written or received, so a block the
// engine carries as opaque data goes back to the API with its keys in the order the API sent them.
using Json = nlohmann::ordered_json;

// The member `key` of `object`; null when `object` is not an object or has no such member.
const Json* member(const Json& object, const char* key);
// The member `key` of `object` when it is a string.
std::optional<std::string> string_member(const Json& object, const char* key);

// One figure of a reply's usage, as the API sent it. Missing, null, not an integer, or negative
// counts as 0; a figure beyond INT64_MAX is held there. `usage` may be null.
std::int64_t usage_figure(const Json* usage, const char* key);

// The four figures of a reply's usage.
struct ReplyFigures {
    std::int64_t input = 0;        // usage.input_tokens: not read from or written to the cache
    std::int64_t cache_write = 0;  // usage.cache_creation_input_tokens
    std::int64_t cache_read = 0;   // usage.cache_read_input_tokens
    std::int64_t output = 0;       // usage.output_tokens
};

// The four figures of a usage object, each read by usage_figure. `usage` may be null.
ReplyFigures reply_figures(const Json* usage);

// The Block for one element of a reply's content: a text block, a tool call, or an OpaqueBlock
// holding the element exactly. Throws ModelError when it has no type, or is a tool call with no id
// or name.
Block content_block(const Json& element);

// "Anthropic API error: <error.message>", or "Anthropic API error" when `body` carries no message.
std::string api_error(const Json& body);

// The name of the model that wrote a reply: the `model` of its message object, or "" when it names
// none. `message` may be null.
std::string reply_model(const Json* message);

// The Response for a reply's content, stop reason, figures and model. Throws ModelError when `stop`
// is missing or unknown. If `usage` is not null, the figures and one call are added to it, last.
Response reply_response(std::vector<Block> content, const std::optional<std::string>& stop,
                        const ReplyFigures& figures, AnthropicUsage* usage, std::string model);

}  // namespace engine::anthropic_detail
