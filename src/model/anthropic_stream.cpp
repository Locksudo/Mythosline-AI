// The reader of a streamed Messages API reply (design section 11): server-sent events in, the
// Response the whole reply would have given out. No libcurl here, so this is built and tested even
// with ENGINE_ANTHROPIC=OFF; the backend feeds it what libcurl receives.
//
// Each content block is rebuilt from its events as the JSON object the whole reply would hold, and
// then converted by the same code that reads a whole reply's content (anthropic_json.hpp).
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <json.hpp>

#include "anthropic_json.hpp"
#include "engine/anthropic_backend.hpp"

namespace engine {
namespace {

using anthropic_detail::Json;
using anthropic_detail::member;
using anthropic_detail::string_member;

[[noreturn]] void malformed(const std::string& type) {
    throw ModelError("the Anthropic stream has a malformed '" + type + "' event");
}

[[noreturn]] void not_open(std::uint64_t index) {
    throw ModelError("the Anthropic stream has an event for block " + std::to_string(index) +
                     ", which is not open");
}

// The event's `index` when it is a whole number from 0 up.
std::optional<std::uint64_t> block_index(const Json& event) {
    const Json* v = member(event, "index");
    if (!v || !v->is_number_integer()) return std::nullopt;
    if (v->is_number_unsigned()) return v->get<std::uint64_t>();
    const std::int64_t n = v->get<std::int64_t>();
    if (n < 0) return std::nullopt;
    return static_cast<std::uint64_t>(n);
}

// Appends `piece` to the member `key` of `object`, adding the member at the end of the object if it
// is missing and replacing it if it is not a string.
void append_member(Json& object, const char* key, const std::string& piece) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) {
        object[key] = piece;
        return;
    }
    it->get_ref<std::string&>() += piece;
}

}  // namespace

struct AnthropicStreamReader::State {
    // A block between its content_block_start and its content_block_stop.
    struct OpenBlock {
        Json object;            // the block as the whole reply would hold it, so far
        std::string type;       // object's type, or "" when it has none
        std::string arguments;  // a tool_use block's argument pieces, joined
    };

    TextFunction on_text;
    AnthropicUsage* usage = nullptr;

    std::string line;       // the bytes of the line being read, when it arrived in more than one part
    std::string data;       // the data of the event being read
    bool has_data = false;  // a data line of the event being read has arrived
    bool stopped = false;   // message_stop has arrived

    std::map<std::uint64_t, OpenBlock> open;
    std::map<std::uint64_t, Json> closed;  // each closed block as the whole reply would hold it
    std::optional<std::string> stop;
    anthropic_detail::ReplyFigures figures;
    std::string model;  // as message_start names it

    void read_line(std::string_view text);
    void dispatch();
    void block_start(const Json& event);
    void block_delta(const Json& event);
    void block_stop(const Json& event);
    void message_delta(const Json& event);
    void pass_text(const std::string& piece) const {
        if (!piece.empty() && on_text) on_text(piece);
    }
};

// One line of the body, its line feed (and any carriage return before it) removed.
void AnthropicStreamReader::State::read_line(std::string_view text) {
    if (text.empty()) {  // the end of an event
        if (has_data) dispatch();
        data.clear();
        has_data = false;
        return;
    }
    if (text.front() == ':') return;  // a comment
    const std::size_t colon = text.find(':');
    const std::string_view field = text.substr(0, colon);
    std::string_view value = colon == std::string_view::npos ? std::string_view() : text.substr(colon + 1);
    if (!value.empty() && value.front() == ' ') value.remove_prefix(1);
    if (field != "data") return;  // event, id, retry and anything else
    if (has_data) data += '\n';
    data.append(value);
    has_data = true;
}

void AnthropicStreamReader::State::dispatch() {
    if (stopped) return;  // every event after message_stop is ignored
    const Json event = Json::parse(data, nullptr, false);
    if (event.is_discarded() || !event.is_object())
        throw ModelError("the Anthropic stream has an event that is not JSON");
    const std::optional<std::string> type = string_member(event, "type");
    if (!type) return;  // counts as an unknown type

    if (*type == "message_start") {
        const Json* message = member(event, "message");
        figures = anthropic_detail::reply_figures(message ? member(*message, "usage") : nullptr);
        model = anthropic_detail::reply_model(message);
    } else if (*type == "content_block_start") {
        block_start(event);
    } else if (*type == "content_block_delta") {
        block_delta(event);
    } else if (*type == "content_block_stop") {
        block_stop(event);
    } else if (*type == "message_delta") {
        message_delta(event);
    } else if (*type == "message_stop") {
        if (!open.empty())
            throw ModelError("the Anthropic stream stopped with block " + std::to_string(open.begin()->first) +
                             " still open");
        stopped = true;
    } else if (*type == "error") {
        throw ModelError(anthropic_detail::api_error(event));
    }
    // ping, and any type Anthropic adds later, is ignored.
}

void AnthropicStreamReader::State::block_start(const Json& event) {
    const std::optional<std::uint64_t> index = block_index(event);
    const Json* start = member(event, "content_block");
    if (!index || !start || !start->is_object()) malformed("content_block_start");
    if (open.count(*index) || closed.count(*index))
        throw ModelError("the Anthropic stream opened block " + std::to_string(*index) + " twice");

    OpenBlock block{*start, string_member(*start, "type").value_or(std::string()), std::string()};
    if (block.type == "text") {
        if (const std::optional<std::string> text = string_member(block.object, "text")) pass_text(*text);
    }
    open.emplace(*index, std::move(block));
}

void AnthropicStreamReader::State::block_delta(const Json& event) {
    const std::optional<std::uint64_t> index = block_index(event);
    const Json* delta = member(event, "delta");
    if (!index || !delta || !delta->is_object()) malformed("content_block_delta");
    const auto it = open.find(*index);
    if (it == open.end()) not_open(*index);
    OpenBlock& block = it->second;

    // The delta's piece, when its type applies to this block's type; a delta that does not apply is
    // ignored without being read further.
    const std::optional<std::string> delta_type = string_member(*delta, "type");
    const char* key = nullptr;
    if (delta_type == "text_delta" && block.type == "text") key = "text";
    else if (delta_type == "input_json_delta" && block.type == "tool_use") key = "partial_json";
    else if (delta_type == "thinking_delta" && block.type == "thinking") key = "thinking";
    else if (delta_type == "signature_delta" && block.type == "thinking") key = "signature";
    if (!key) return;
    const Json* piece = member(*delta, key);
    if (!piece || !piece->is_string()) malformed("content_block_delta");
    const std::string& text = piece->get_ref<const std::string&>();

    if (block.type == "tool_use") {
        block.arguments += text;
    } else {
        append_member(block.object, key, text);
        if (block.type == "text") pass_text(text);
    }
}

void AnthropicStreamReader::State::block_stop(const Json& event) {
    const std::optional<std::uint64_t> index = block_index(event);
    if (!index) malformed("content_block_stop");
    const auto it = open.find(*index);
    if (it == open.end()) not_open(*index);
    OpenBlock block = std::move(it->second);
    open.erase(it);

    // Argument pieces that join to nothing are no arguments: the start's input stands.
    if (block.type == "tool_use" && !block.arguments.empty()) {
        Json input = Json::parse(block.arguments, nullptr, false);
        if (input.is_discarded() || !input.is_object())
            throw ModelError("the arguments of tool call '" +
                             string_member(block.object, "id").value_or(std::string()) +
                             "' in the Anthropic stream are not a JSON object");
        block.object["input"] = std::move(input);
    }
    closed.emplace(*index, std::move(block.object));  // converted to a Block by finish()
}

// The figures in message_delta are the reply's so far, so each one present replaces the one held.
void AnthropicStreamReader::State::message_delta(const Json& event) {
    if (const Json* delta = member(event, "delta")) {
        if (std::optional<std::string> reason = string_member(*delta, "stop_reason")) stop = std::move(reason);
    }
    const Json* u = member(event, "usage");
    if (!u) return;
    const auto replace = [u](std::int64_t& figure, const char* key) {
        const Json* v = member(*u, key);
        if (v && v->is_number_integer()) figure = anthropic_detail::usage_figure(u, key);
    };
    replace(figures.input, "input_tokens");
    replace(figures.cache_write, "cache_creation_input_tokens");
    replace(figures.cache_read, "cache_read_input_tokens");
    replace(figures.output, "output_tokens");
}

AnthropicStreamReader::AnthropicStreamReader(TextFunction on_text, AnthropicUsage* usage)
    : state_(std::make_unique<State>()) {
    state_->on_text = std::move(on_text);
    state_->usage = usage;
}

AnthropicStreamReader::~AnthropicStreamReader() = default;

void AnthropicStreamReader::feed(std::string_view bytes) {
    State& s = *state_;
    while (!bytes.empty()) {
        const std::size_t end = bytes.find('\n');
        if (end == std::string_view::npos) {
            s.line.append(bytes);
            return;
        }
        std::string_view text = bytes.substr(0, end);
        bytes.remove_prefix(end + 1);
        if (!s.line.empty()) {
            s.line.append(text);
            text = s.line;
        }
        if (!text.empty() && text.back() == '\r') text.remove_suffix(1);
        s.read_line(text);
        s.line.clear();
    }
}

Response AnthropicStreamReader::finish() {
    State& s = *state_;
    // A line or an event the body did not end is dropped, as the standard says.
    if (!s.stopped) throw ModelError("the Anthropic stream ended before the reply was complete");
    std::vector<Block> content;
    content.reserve(s.closed.size());
    for (const auto& entry : s.closed) content.push_back(anthropic_detail::content_block(entry.second));  // by index
    return anthropic_detail::reply_response(std::move(content), s.stop, s.figures, s.usage,
                                            std::move(s.model));
}

}  // namespace engine
