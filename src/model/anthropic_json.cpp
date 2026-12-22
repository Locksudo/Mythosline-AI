// The translation between the engine's model interface and Anthropic's Messages API JSON.
// No libcurl here, so this is built and tested even with ENGINE_ANTHROPIC=OFF.
#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "anthropic_detail.hpp"
#include "anthropic_json.hpp"
#include "engine/anthropic_backend.hpp"

namespace engine {
namespace {

using anthropic_detail::Json;  // ordered_json, as anthropic_json.hpp explains
using anthropic_detail::member;
using anthropic_detail::string_member;

std::string dump(const Json& j) {
    return j.dump(-1, ' ', false, Json::error_handler_t::replace);
}

// Parses JSON text the engine carries (a tool call's arguments, an opaque block); discarded when it
// is not JSON. Ill-formed UTF-8 inside it is replaced by U+FFFD rather than rejected, as in every
// other string sent: the text is cleaned by dumping it as one JSON string and reading that back.
Json parse_carried(const std::string& text) {
    Json j = Json::parse(text, nullptr, false);
    if (!j.is_discarded()) return j;
    const Json cleaned = Json::parse(dump(Json(text)), nullptr, false);
    if (!cleaned.is_string()) return j;
    return Json::parse(cleaned.get_ref<const std::string&>(), nullptr, false);
}

// a + b, where b is never negative, held at INT64_MAX instead of overflowing.
std::int64_t add_figure(std::int64_t a, std::int64_t b) {
    return a > INT64_MAX - b ? INT64_MAX : a + b;
}

int clamp_to_int(std::int64_t n) {
    return n > INT_MAX ? INT_MAX : static_cast<int>(n);
}

Json object_with_type(const char* type) {
    Json j = Json::object();
    j["type"] = type;
    return j;
}

// Marks `block` as the end of the prefix the API may cache. The prefix runs tools, then system, so one
// marker on the system text caches the tool definitions with it (design section 14, D-032). The
// marker is added as the block's last key, so the bytes before it are those of the unmarked block.
void mark_cacheable(Json& block) {
    block["cache_control"] = object_with_type("ephemeral");
}

// The index of the newest player message (BRIEF-S6-07, choice 1): the last user message that holds
// no tool result. Every message after it is a reply of the model or a message of tool results, so
// it is the same message for every call of a turn. messages.size() when there is none.
std::size_t newest_player_message(const std::vector<Message>& messages) {
    for (std::size_t i = messages.size(); i-- > 0;) {
        const Message& m = messages[i];
        if (m.role != Role::User) continue;
        const bool holds_result = std::any_of(m.blocks.begin(), m.blocks.end(), [](const Block& b) {
            return std::holds_alternative<ToolResult>(b);
        });
        if (!holds_result) return i;
    }
    return messages.size();
}

// The JSON schema of one value of a kind that is not a list.
Json item_schema(ValueKind kind) {
    switch (kind) {
    case ValueKind::Integer: return object_with_type("integer");
    case ValueKind::Boolean: return object_with_type("boolean");
    case ValueKind::Text: return object_with_type("string");
    case ValueKind::Reference: {
        Json s = object_with_type("string");
        s["description"] = "the ID of an entity, such as character.marcus";
        return s;
    }
    case ValueKind::List: break;  // lists never hold lists
    }
    return object_with_type("array");
}

Json param_schema(const ValueDecl& p) {
    if (p.kind == ValueKind::Integer) {
        Json s = item_schema(ValueKind::Integer);
        if (p.min) s["minimum"] = *p.min;
        if (p.max) s["maximum"] = *p.max;
        return s;
    }
    if (p.kind == ValueKind::List) {
        Json s = object_with_type("array");
        if (p.items && *p.items != ValueKind::List) s["items"] = item_schema(*p.items);
        return s;
    }
    return item_schema(p.kind);
}

// The tool's input schema: its own when it carries one (D-099), parsed and written back as the
// JSON library orders it; else one built from its parameters, every one of them required.
Json input_schema_json(const ToolDef& t) {
    if (!t.input_schema.empty()) {
        if (!t.params.empty()) {
            throw ModelError("tool '" + t.name + "' has both parameters and an input schema");
        }
        Json given = Json::parse(t.input_schema, nullptr, false);
        if (given.is_discarded() || !given.is_object()) {
            throw ModelError("the input schema of tool '" + t.name + "' is not a JSON object");
        }
        return given;
    }

    Json properties = Json::object();
    std::vector<std::string> required;
    for (const ValueDecl& p : t.params) {
        properties[p.name] = param_schema(p);
        required.push_back(p.name);
    }
    std::sort(required.begin(), required.end());
    required.erase(std::unique(required.begin(), required.end()), required.end());

    Json schema = object_with_type("object");
    schema["properties"] = std::move(properties);
    schema["required"] = required;
    schema["additionalProperties"] = false;
    return schema;
}

Json tool_json(const ToolDef& t) {
    Json tool = Json::object();
    tool["name"] = anthropic_tool_name(t.name);
    tool["description"] = t.description;
    tool["input_schema"] = input_schema_json(t);
    return tool;
}

// Appends the API's form of one block to a message's content; empty text is left out.
void append_block(Json& content, const Block& block) {
    if (const auto* text = std::get_if<TextBlock>(&block)) {
        if (text->text.empty()) return;
        Json j = object_with_type("text");
        j["text"] = text->text;
        content.push_back(std::move(j));
    } else if (const auto* call = std::get_if<ToolCall>(&block)) {
        Json input = parse_carried(call->args_json);
        if (input.is_discarded() || !input.is_object())
            throw ModelError("the arguments of tool call '" + call->id + "' are not a JSON object");
        Json j = object_with_type("tool_use");
        j["id"] = call->id;
        j["name"] = anthropic_tool_name(call->name);
        j["input"] = std::move(input);
        content.push_back(std::move(j));
    } else if (const auto* result = std::get_if<ToolResult>(&block)) {
        Json j = object_with_type("tool_result");
        j["tool_use_id"] = result->call_id;
        j["content"] = result->content;
        j["is_error"] = result->is_error;
        content.push_back(std::move(j));
    } else if (const auto* opaque = std::get_if<OpaqueBlock>(&block)) {
        if (opaque->provider != "anthropic")
            throw ModelError("cannot send a '" + opaque->provider + "' block to the Anthropic API");
        Json j = parse_carried(opaque->data);
        if (j.is_discarded() || !j.is_object())
            throw ModelError("an opaque anthropic block does not hold a JSON object");
        content.push_back(std::move(j));
    }
}

StopReason stop_reason(const std::string& s) {
    if (s == "end_turn" || s == "stop_sequence") return StopReason::Finished;
    if (s == "tool_use") return StopReason::ToolUse;
    if (s == "max_tokens" || s == "model_context_window_exceeded") return StopReason::MaxTokens;
    if (s == "pause_turn") return StopReason::Paused;
    if (s == "refusal") return StopReason::Refused;
    throw ModelError("unknown stop reason '" + s + "'");
}

std::string error_message_of(const Json& body) {
    const Json* error = member(body, "error");
    if (!error) return {};
    return string_member(*error, "message").value_or(std::string());
}

}  // namespace

std::string anthropic_tool_name(std::string_view engine_name) {
    std::string out(engine_name);
    std::replace(out.begin(), out.end(), '.', '-');
    return out;
}

std::string engine_tool_name(std::string_view anthropic_name) {
    std::string out(anthropic_name);
    for (char c : out) {
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!allowed) return out;
    }
    std::replace(out.begin(), out.end(), '-', '.');
    return out;
}

std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg, bool stream) {
    Json body = Json::object();
    body["model"] = cfg.model;
    body["max_tokens"] = req.max_tokens;
    // The effort, on every request (BRIEF-S6-11, choice 1). Nothing else goes with it: the models this
    // engine names always reason, so no `thinking` member is sent.
    Json output_config = Json::object();
    output_config["effort"] = cfg.effort;
    body["output_config"] = std::move(output_config);
    if (!req.system.empty()) {
        // An array of one text block, because only a block can carry the cache marker.
        Json text = object_with_type("text");
        text["text"] = req.system;
        mark_cacheable(text);
        Json system = Json::array();
        system.push_back(std::move(text));
        body["system"] = std::move(system);
    }

    // The second cache point (D-079, BRIEF-S6-07): the end of the window of recent turns, which is the
    // message straight before the newest player message. None when that message is the first, or
    // there is none; then the messages are written exactly as before.
    const std::size_t newest = newest_player_message(req.messages);
    const std::size_t window_end = newest > 0 && newest < req.messages.size() ? newest - 1 : req.messages.size();

    Json messages = Json::array();
    for (std::size_t i = 0; i < req.messages.size(); ++i) {
        const Message& m = req.messages[i];
        Json content = Json::array();
        // The last text, tool call or tool result this message writes: never an opaque block (the
        // provider's own, such as reasoning, which the API does not let carry a marker), nor an empty
        // text block, which is left out.
        std::optional<std::size_t> markable;
        for (const Block& b : m.blocks) {
            const std::size_t at = content.size();
            append_block(content, b);
            if (content.size() > at && !std::holds_alternative<OpaqueBlock>(b)) markable = at;
        }
        if (i == window_end && markable) mark_cacheable(content[*markable]);
        Json message = Json::object();
        message["role"] = m.role == Role::User ? "user" : "assistant";
        message["content"] = std::move(content);
        messages.push_back(std::move(message));
    }
    body["messages"] = std::move(messages);

    if (!req.tools.empty()) {
        Json tools = Json::array();
        for (const ToolDef& t : req.tools) tools.push_back(tool_json(t));
        // With no system text to carry the marker, the last tool carries it and caches the tool list.
        if (req.system.empty()) mark_cacheable(tools.back());
        body["tools"] = std::move(tools);
    }
    if (stream) body["stream"] = true;  // last, so the rest of the body is byte for byte the same
    return dump(body);
}

Response anthropic_parse_response(std::string_view body, AnthropicUsage* usage) {
    const Json j = Json::parse(body, nullptr, false);
    if (j.is_discarded()) throw ModelError("the Anthropic reply is not JSON");
    if (!j.is_object()) throw ModelError("the Anthropic reply is not a JSON object");
    if (const std::optional<std::string> type = string_member(j, "type"); type && *type == "error")
        throw ModelError(anthropic_detail::api_error(j));

    const Json* content = member(j, "content");
    if (!content || !content->is_array()) throw ModelError("the Anthropic reply has no content");

    std::vector<Block> blocks;
    for (const Json& el : *content) blocks.push_back(anthropic_detail::content_block(el));
    return anthropic_detail::reply_response(std::move(blocks), string_member(j, "stop_reason"),
                                            anthropic_detail::reply_figures(member(j, "usage")), usage,
                                            anthropic_detail::reply_model(&j));
}

namespace anthropic_detail {

const Json* member(const Json& object, const char* key) {
    if (!object.is_object()) return nullptr;
    auto it = object.find(key);
    return it == object.end() ? nullptr : &*it;
}

std::optional<std::string> string_member(const Json& object, const char* key) {
    const Json* v = member(object, key);
    if (!v || !v->is_string()) return std::nullopt;
    return v->get<std::string>();
}

std::int64_t usage_figure(const Json* usage, const char* key) {
    const Json* v = usage ? member(*usage, key) : nullptr;
    if (!v || !v->is_number_integer()) return 0;
    if (v->is_number_unsigned()) {
        const std::uint64_t n = v->get<std::uint64_t>();
        return n > static_cast<std::uint64_t>(INT64_MAX) ? INT64_MAX : static_cast<std::int64_t>(n);
    }
    const std::int64_t n = v->get<std::int64_t>();
    return n < 0 ? 0 : n;
}

ReplyFigures reply_figures(const Json* usage) {
    ReplyFigures f;
    f.input = usage_figure(usage, "input_tokens");
    f.cache_write = usage_figure(usage, "cache_creation_input_tokens");
    f.cache_read = usage_figure(usage, "cache_read_input_tokens");
    f.output = usage_figure(usage, "output_tokens");
    return f;
}

Block content_block(const Json& el) {
    const std::optional<std::string> type = string_member(el, "type");
    if (!type) throw ModelError("the Anthropic reply has a content block with no type");
    if (*type == "text") return TextBlock{string_member(el, "text").value_or(std::string())};
    if (*type == "tool_use") {
        const std::optional<std::string> id = string_member(el, "id");
        const std::optional<std::string> name = string_member(el, "name");
        if (!id || !name) throw ModelError("the Anthropic reply has a tool call with no id or name");
        const Json* input = member(el, "input");
        return ToolCall{*id, engine_tool_name(*name), input ? dump(*input) : std::string("{}")};
    }
    return OpaqueBlock{"anthropic", dump(el)};
}

std::string api_error(const Json& body) {
    const std::string message = error_message_of(body);
    return message.empty() ? std::string("Anthropic API error") : "Anthropic API error: " + message;
}

std::string reply_model(const Json* message) {
    return message ? string_member(*message, "model").value_or(std::string()) : std::string();
}

Response reply_response(std::vector<Block> content, const std::optional<std::string>& stop,
                        const ReplyFigures& figures, AnthropicUsage* usage, std::string model) {
    if (!stop) throw ModelError("the Anthropic reply has no stop reason");
    Response r;
    r.content = std::move(content);
    r.stop = stop_reason(*stop);

    // usage.input_tokens leaves out what was read from or written to the cache; the whole prompt, which
    // the engine measures its context by, is the sum of all three.
    r.input_tokens = clamp_to_int(add_figure(add_figure(figures.input, figures.cache_write), figures.cache_read));
    r.output_tokens = clamp_to_int(figures.output);
    r.cached_tokens = clamp_to_int(figures.cache_read);
    r.written_tokens = clamp_to_int(figures.cache_write);
    r.model = std::move(model);

    if (usage) {
        if (usage->calls < INT_MAX) ++usage->calls;
        usage->input_tokens = add_figure(usage->input_tokens, figures.input);
        usage->cache_write_tokens = add_figure(usage->cache_write_tokens, figures.cache_write);
        usage->cache_read_tokens = add_figure(usage->cache_read_tokens, figures.cache_read);
        usage->output_tokens = add_figure(usage->output_tokens, figures.output);
    }
    return r;
}

std::string error_message(std::string_view body) {
    const Json j = Json::parse(body, nullptr, false);
    if (j.is_discarded()) return {};
    return error_message_of(j);
}

}  // namespace anthropic_detail

}  // namespace engine
