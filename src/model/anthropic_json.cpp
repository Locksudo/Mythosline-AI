// The translation between the engine's model interface and Anthropic's Messages API JSON.
// No libcurl here, so this is built and tested even with ENGINE_ANTHROPIC=OFF.
#include <algorithm>
#include <climits>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "anthropic_detail.hpp"
#include "engine/anthropic_backend.hpp"

namespace engine {
namespace {

// ordered_json keeps an object's keys in the order they were written or received, so a block the
// engine carries as opaque data goes back to the API with its keys in the order the API sent them.
using Json = nlohmann::ordered_json;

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

// One figure of a reply's usage, as the API sent it. Missing, not an integer, or negative counts as 0;
// a figure beyond INT64_MAX is held there.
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
// marker on the system text caches the tool definitions with it (design section 14, D-032).
void mark_cacheable(Json& block) {
    block["cache_control"] = object_with_type("ephemeral");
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

Json tool_json(const ToolDef& t) {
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

    Json tool = Json::object();
    tool["name"] = anthropic_tool_name(t.name);
    tool["description"] = t.description;
    tool["input_schema"] = std::move(schema);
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

std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg) {
    Json body = Json::object();
    body["model"] = cfg.model;
    body["max_tokens"] = req.max_tokens;
    if (!req.system.empty()) {
        // An array of one text block, because only a block can carry the cache marker.
        Json text = object_with_type("text");
        text["text"] = req.system;
        mark_cacheable(text);
        Json system = Json::array();
        system.push_back(std::move(text));
        body["system"] = std::move(system);
    }

    Json messages = Json::array();
    for (const Message& m : req.messages) {
        Json content = Json::array();
        for (const Block& b : m.blocks) append_block(content, b);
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
    return dump(body);
}

Response anthropic_parse_response(std::string_view body, AnthropicUsage* usage) {
    const Json j = Json::parse(body, nullptr, false);
    if (j.is_discarded()) throw ModelError("the Anthropic reply is not JSON");
    if (!j.is_object()) throw ModelError("the Anthropic reply is not a JSON object");
    if (const std::optional<std::string> type = string_member(j, "type"); type && *type == "error") {
        const std::string message = error_message_of(j);
        throw ModelError(message.empty() ? std::string("Anthropic API error")
                                         : "Anthropic API error: " + message);
    }

    const Json* content = member(j, "content");
    if (!content || !content->is_array()) throw ModelError("the Anthropic reply has no content");

    Response r;
    for (const Json& el : *content) {
        const std::optional<std::string> type = string_member(el, "type");
        if (!type) throw ModelError("the Anthropic reply has a content block with no type");
        if (*type == "text") {
            r.content.push_back(TextBlock{string_member(el, "text").value_or(std::string())});
        } else if (*type == "tool_use") {
            const std::optional<std::string> id = string_member(el, "id");
            const std::optional<std::string> name = string_member(el, "name");
            if (!id || !name) throw ModelError("the Anthropic reply has a tool call with no id or name");
            const Json* input = member(el, "input");
            r.content.push_back(ToolCall{*id, engine_tool_name(*name),
                                         input ? dump(*input) : std::string("{}")});
        } else {
            r.content.push_back(OpaqueBlock{"anthropic", dump(el)});
        }
    }

    const std::optional<std::string> stop = string_member(j, "stop_reason");
    if (!stop) throw ModelError("the Anthropic reply has no stop reason");
    r.stop = stop_reason(*stop);

    // usage.input_tokens leaves out what was read from or written to the cache; the whole prompt, which
    // the engine measures its context by, is the sum of all three.
    const Json* figures = member(j, "usage");
    const std::int64_t input = usage_figure(figures, "input_tokens");
    const std::int64_t cache_write = usage_figure(figures, "cache_creation_input_tokens");
    const std::int64_t cache_read = usage_figure(figures, "cache_read_input_tokens");
    const std::int64_t output = usage_figure(figures, "output_tokens");
    r.input_tokens = clamp_to_int(add_figure(add_figure(input, cache_write), cache_read));
    r.output_tokens = clamp_to_int(output);

    if (usage) {
        if (usage->calls < INT_MAX) ++usage->calls;
        usage->input_tokens = add_figure(usage->input_tokens, input);
        usage->cache_write_tokens = add_figure(usage->cache_write_tokens, cache_write);
        usage->cache_read_tokens = add_figure(usage->cache_read_tokens, cache_read);
        usage->output_tokens = add_figure(usage->output_tokens, output);
    }
    return r;
}

namespace anthropic_detail {

std::string error_message(std::string_view body) {
    const Json j = Json::parse(body, nullptr, false);
    if (j.is_discarded()) return {};
    return error_message_of(j);
}

}  // namespace anthropic_detail

}  // namespace engine
