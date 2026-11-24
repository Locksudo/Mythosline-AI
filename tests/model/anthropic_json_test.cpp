// The translation to and from Anthropic's Messages API JSON. No network: request bodies are compared
// as parsed JSON, and replies are sample bodies written here.
#include <cstdint>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;
using nlohmann::json;  // order-insensitive objects: comparisons ignore key order

namespace {

const char* const reference_description = "the ID of an entity, such as character.marcus";

ValueDecl param(std::string name, ValueKind kind) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    return d;
}

ValueDecl integer(std::string name, std::optional<std::int64_t> min, std::optional<std::int64_t> max) {
    ValueDecl d = param(std::move(name), ValueKind::Integer);
    d.min = min;
    d.max = max;
    return d;
}

ValueDecl list_of(std::string name, ValueKind items) {
    ValueDecl d = param(std::move(name), ValueKind::List);
    d.items = items;
    return d;
}

// Parses text that must be JSON; reports and returns null when it is not.
json parse(const std::string& text) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        engine_test::fail("text is JSON", __FILE__, __LINE__);
        std::cerr << "    text: " << text << '\n';
        return json();
    }
    return j;
}

// Parses a reply that must parse; reports the error and returns an empty Response when it does not.
Response parsed(const std::string& body) {
    try {
        return anthropic_parse_response(body);
    } catch (const std::exception& e) {
        engine_test::fail("reply parses", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return Response{};
    }
}

// Builds a body that must build; reports the error and returns "" when it does not.
std::string body_of(const Request& req, const AnthropicConfig& cfg) {
    try {
        return anthropic_request_json(req, cfg);
    } catch (const std::exception& e) {
        engine_test::fail("request builds", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return std::string();
    }
}

// Runs `f`, which must throw ModelError, and returns its message ("<no throw>" if it did not).
template <typename F>
std::string model_error(F f) {
    try {
        f();
    } catch (const ModelError& e) {
        return e.what();
    } catch (...) {
        return "<other exception>";
    }
    return "<no throw>";
}

void test_tool_names() {
    CHECK_EQ(anthropic_tool_name("action.check"), std::string("action-check"));
    CHECK_EQ(anthropic_tool_name("engine.set_value"), std::string("engine-set_value"));
    CHECK_EQ(anthropic_tool_name("action.combat.strike_2"), std::string("action-combat-strike_2"));
    CHECK_EQ(anthropic_tool_name("plain"), std::string("plain"));

    CHECK_EQ(engine_tool_name("action-check"), std::string("action.check"));
    CHECK_EQ(engine_tool_name("engine-set_value"), std::string("engine.set_value"));
    CHECK_EQ(engine_tool_name("action-combat-strike_2"), std::string("action.combat.strike_2"));
    CHECK_EQ(engine_tool_name("plain"), std::string("plain"));

    // A character outside [a-z0-9_-] leaves the name unchanged, for the session to reject.
    CHECK_EQ(engine_tool_name("Action-Check"), std::string("Action-Check"));
    CHECK_EQ(engine_tool_name("web search-tool"), std::string("web search-tool"));
    CHECK_EQ(engine_tool_name("action.check"), std::string("action.check"));
    CHECK_EQ(engine_tool_name("action.check-x"), std::string("action.check-x"));  // '.' is outside too
    CHECK_EQ(engine_tool_name(""), std::string(""));

    for (const char* id : {"action.check", "engine.set_value", "action.feed.on_vessel"})
        CHECK_EQ(engine_tool_name(anthropic_tool_name(id)), std::string(id));
}

const char* const thinking_block =
    R"({"type":"thinking","thinking":"","signature":"EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"})";

Request full_request() {
    Request req;
    req.system = "You are the Storyteller.";
    req.max_tokens = 2048;

    req.messages.push_back(Message{Role::User, {TextBlock{"I walk up to the gate."}, TextBlock{""}}});
    req.messages.push_back(Message{
        Role::Assistant,
        {
            OpaqueBlock{"anthropic", thinking_block},
            TextBlock{"The guard looks up."},
            TextBlock{""},
            ToolCall{"toolu_01A", "action.check",
                     R"({"pool":["attribute.wits","skill.awareness"],"difficulty":3})"},
            ToolCall{"toolu_01B", "engine.set_value",
                     R"({"entity":"character.guard","name":"alert","value":"true"})"},
        }});
    req.messages.push_back(Message{
        Role::User,
        {
            ToolResult{"toolu_01A", R"({"successes":2})", false},
            ToolResult{"toolu_01B", R"({"error":"'alert' is not a value the Storyteller may set"})", true},
        }});

    // One parameter of every kind, listed out of order so the sorting of `required` shows.
    ToolDef check{"action.check", "Roll a dice pool against a difficulty.", {}};
    check.params = {
        list_of("pool", ValueKind::Reference),
        integer("difficulty", 1, 10),
        integer("bonus", 0, std::nullopt),
        integer("penalty", std::nullopt, 0),
        integer("modifier", std::nullopt, std::nullopt),
        param("character", ValueKind::Reference),
        param("hidden", ValueKind::Boolean),
        param("note", ValueKind::Text),
        list_of("rolls", ValueKind::Integer),
        list_of("flags", ValueKind::Boolean),
        list_of("labels", ValueKind::Text),
    };
    ToolDef set_value{"engine.set_value", "Set a value the Storyteller may set directly.", {}};
    set_value.params = {
        param("entity", ValueKind::Reference),
        param("name", ValueKind::Text),
        param("value", ValueKind::Text),
    };
    ToolDef rest{"action.rest", "Rest until the next night.", {}};
    req.tools = {check, set_value, rest};
    return req;
}

json expected_full_request() {
    json reference = {{"type", "string"}, {"description", reference_description}};
    json expected = parse(R"({
      "model": "claude-opus-5-5",
      "max_tokens": 2048,
      "system": "You are the Storyteller.",
      "messages": [
        {"role": "user", "content": [{"type": "text", "text": "I walk up to the gate."}]},
        {"role": "assistant", "content": [
          {"type": "thinking", "thinking": "", "signature": "EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"},
          {"type": "text", "text": "The guard looks up."},
          {"type": "tool_use", "id": "toolu_01A", "name": "action-check",
           "input": {"pool": ["attribute.wits", "skill.awareness"], "difficulty": 3}},
          {"type": "tool_use", "id": "toolu_01B", "name": "engine-set_value",
           "input": {"entity": "character.guard", "name": "alert", "value": "true"}}
        ]},
        {"role": "user", "content": [
          {"type": "tool_result", "tool_use_id": "toolu_01A", "content": "{\"successes\":2}", "is_error": false},
          {"type": "tool_result", "tool_use_id": "toolu_01B",
           "content": "{\"error\":\"'alert' is not a value the Storyteller may set\"}", "is_error": true}
        ]}
      ],
      "tools": [
        {"name": "action-check", "description": "Roll a dice pool against a difficulty.",
         "input_schema": {
           "type": "object",
           "properties": {
             "pool": {"type": "array", "items": "REFERENCE"},
             "difficulty": {"type": "integer", "minimum": 1, "maximum": 10},
             "bonus": {"type": "integer", "minimum": 0},
             "penalty": {"type": "integer", "maximum": 0},
             "modifier": {"type": "integer"},
             "character": "REFERENCE",
             "hidden": {"type": "boolean"},
             "note": {"type": "string"},
             "rolls": {"type": "array", "items": {"type": "integer"}},
             "flags": {"type": "array", "items": {"type": "boolean"}},
             "labels": {"type": "array", "items": {"type": "string"}}
           },
           "required": ["bonus", "character", "difficulty", "flags", "hidden", "labels", "modifier",
                        "note", "penalty", "pool", "rolls"],
           "additionalProperties": false
         }},
        {"name": "engine-set_value", "description": "Set a value the Storyteller may set directly.",
         "input_schema": {
           "type": "object",
           "properties": {"entity": "REFERENCE", "name": {"type": "string"}, "value": {"type": "string"}},
           "required": ["entity", "name", "value"],
           "additionalProperties": false
         }},
        {"name": "action-rest", "description": "Rest until the next night.",
         "input_schema": {"type": "object", "properties": {}, "required": [], "additionalProperties": false}}
      ]
    })");
    // The reference schema is written once above as a placeholder and filled in here.
    auto& check_props = expected["tools"][0]["input_schema"]["properties"];
    check_props["pool"]["items"] = reference;
    check_props["character"] = reference;
    expected["tools"][1]["input_schema"]["properties"]["entity"] = reference;
    return expected;
}

void test_request_json() {
    AnthropicConfig cfg;
    cfg.api_key = "sk-ant-test-key-never-sent";
    const std::string body = body_of(full_request(), cfg);
    json got = parse(body);
    CHECK_EQ(got, expected_full_request());

    // Nothing the brief forbids is sent, and the key never goes in the body.
    for (const char* key : {"temperature", "top_p", "top_k", "thinking", "tool_choice", "stream", "betas"})
        CHECK(!got.contains(key));
    CHECK(body.find(cfg.api_key) == std::string::npos);

    // The opaque block goes back byte for byte, keys in their original order.
    CHECK(body.find(thinking_block) != std::string::npos);

    // The empty text blocks were left out.
    CHECK_EQ(got["messages"][0]["content"].size(), std::size_t{1});
    CHECK_EQ(got["messages"][1]["content"].size(), std::size_t{4});
}

void test_request_json_minimal() {
    Request req;
    req.messages.push_back(Message{Role::User, {TextBlock{"Hello."}}});
    AnthropicConfig cfg;
    cfg.model = "claude-test-model";
    const json got = parse(body_of(req, cfg));
    // No system text and no tools: both keys are left out. max_tokens is the Request default.
    const json expected = parse(R"({
      "model": "claude-test-model",
      "max_tokens": 4096,
      "messages": [{"role": "user", "content": [{"type": "text", "text": "Hello."}]}]
    })");
    CHECK_EQ(got, expected);

    // A list whose item kind is not given gets a schema with no items.
    Request with_list = req;
    ToolDef t{"action.mark", "Mark things.", {param("things", ValueKind::List)}};
    with_list.tools.push_back(t);
    json tools = parse(body_of(with_list, cfg))["tools"];
    CHECK_EQ(tools[0]["input_schema"]["properties"]["things"], parse(R"({"type": "array"})"));
}

void test_request_json_invalid_utf8() {
    Request req;
    req.system = "caf\xE9";  // Latin-1, not UTF-8
    req.messages.push_back(Message{Role::User, {TextBlock{"bad \xFF\xFE bytes"}}});
    json got = parse(body_of(req, AnthropicConfig{}));  // replaced, not rejected
    CHECK_EQ(got["system"], json("caf\xEF\xBF\xBD"));
    CHECK_EQ(got["messages"][0]["content"][0]["text"], json("bad \xEF\xBF\xBD\xEF\xBF\xBD bytes"));

    // Inside a tool call's arguments and an opaque block too; the rest of each comes through intact.
    Request carried;
    carried.messages.push_back(Message{
        Role::Assistant,
        {OpaqueBlock{"anthropic", "{\"type\":\"thinking\",\"thinking\":\"caf\xE9\",\"signature\":\"s\"}"},
         ToolCall{"t1", "action.note", "{\"note\":\"caf\xE9\",\"n\":1}"}}});
    json sent = parse(body_of(carried, AnthropicConfig{}));
    CHECK_EQ(sent["messages"][0]["content"],
             parse("[{\"type\":\"thinking\",\"thinking\":\"caf\xEF\xBF\xBD\",\"signature\":\"s\"},"
                   "{\"type\":\"tool_use\",\"id\":\"t1\",\"name\":\"action-note\","
                   "\"input\":{\"note\":\"caf\xEF\xBF\xBD\",\"n\":1}}]"));
}

void test_request_json_errors() {
    const AnthropicConfig cfg;
    auto with_block = [](Block b) {
        Request req;
        req.messages.push_back(Message{Role::Assistant, {std::move(b)}});
        return req;
    };
    CHECK_EQ(model_error([&] {
                 anthropic_request_json(with_block(OpaqueBlock{"openai", R"({"type":"reasoning"})"}), cfg);
             }),
             std::string("cannot send a 'openai' block to the Anthropic API"));
    CHECK_EQ(model_error([&] {
                 anthropic_request_json(with_block(OpaqueBlock{"anthropic", "not json"}), cfg);
             }),
             std::string("an opaque anthropic block does not hold a JSON object"));
    CHECK_EQ(model_error([&] {
                 anthropic_request_json(with_block(ToolCall{"toolu_9", "action.check", "{pool:"}), cfg);
             }),
             std::string("the arguments of tool call 'toolu_9' are not a JSON object"));
    CHECK_EQ(model_error([&] {
                 anthropic_request_json(with_block(ToolCall{"toolu_9", "action.check", "[1, 2]"}), cfg);
             }),
             std::string("the arguments of tool call 'toolu_9' are not a JSON object"));
}

std::string reply_with_stop(const std::string& stop) {
    return R"({"id":"msg_01","type":"message","role":"assistant","model":"claude-opus-5-5",)"
           R"("content":[{"type":"text","text":"Night falls."}],"stop_reason":")" +
           stop + R"(","stop_sequence":null,"usage":{"input_tokens":12,"output_tokens":3}})";
}

void test_stop_reasons() {
    const std::vector<std::pair<std::string, StopReason>> cases = {
        {"end_turn", StopReason::Finished},
        {"stop_sequence", StopReason::Finished},
        {"tool_use", StopReason::ToolUse},
        {"max_tokens", StopReason::MaxTokens},
        {"model_context_window_exceeded", StopReason::MaxTokens},
        {"pause_turn", StopReason::Paused},
        {"refusal", StopReason::Refused},
    };
    for (const auto& [name, stop] : cases) {
        const Response r = parsed(reply_with_stop(name));
        if (r.stop != stop) std::cerr << "    stop reason: " << name << '\n';
        CHECK(r.stop == stop);
        CHECK_EQ(r.input_tokens, 12);
        CHECK_EQ(r.output_tokens, 3);
        CHECK_EQ(r.content.size(), std::size_t{1});
        if (!r.content.empty()) {
            const auto* t = std::get_if<TextBlock>(&r.content[0]);
            CHECK(t != nullptr);
            if (t) CHECK_EQ(t->text, std::string("Night falls."));
        }
    }

    CHECK_EQ(model_error([] { anthropic_parse_response(reply_with_stop("something_new")); }),
             std::string("unknown stop reason 'something_new'"));

    // A refusal may come with no content at all, and with no usage the counts are 0.
    const Response refused =
        parsed(R"({"type":"message","role":"assistant","content":[],"stop_reason":"refusal"})");
    CHECK(refused.stop == StopReason::Refused);
    CHECK(refused.content.empty());
    CHECK_EQ(refused.input_tokens, 0);
    CHECK_EQ(refused.output_tokens, 0);
}

// A reply with a thinking block between text and a tool call, as the brief asks, plus a redacted
// thinking block. Every block is written compactly, keys in the order the API would send them.
const char* const sample_thinking =
    R"({"type":"thinking","thinking":"Wits + Awareness, \"difficulty\" 3.","signature":"EqQBCkYIBRgCKkB0aGlz"})";
const char* const sample_redacted =
    R"({"type":"redacted_thinking","data":"EmwKAhgBEgy3va3pzix/LafPsn4aDFIT2Xlxh0L5L8rLVyIwxtE3rAFBa8cr3qpP"})";

std::string sample_tool_reply() {
    return std::string(R"({"id":"msg_01XFDUDYJgAACzvnptvVoYEL","type":"message","role":"assistant",)") +
           R"("model":"claude-opus-5-5","content":[)" +
           R"({"type":"text","text":"The guard squints at you."},)" + sample_thinking + "," +
           R"({"type":"tool_use","id":"toolu_01A09q90qw90lq917835lq9","name":"action-check",)" +
           R"("input":{"pool":["attribute.wits","skill.awareness"],"difficulty":3}},)" + sample_redacted +
           R"(],"stop_reason":"tool_use","stop_sequence":null,)" +
           R"("usage":{"input_tokens":2095,"output_tokens":503,"cache_creation_input_tokens":0,)" +
           R"("cache_read_input_tokens":0}})";
}

void test_parse_thinking_round_trip() {
    const Response r = parsed(sample_tool_reply());
    CHECK(r.stop == StopReason::ToolUse);
    CHECK_EQ(r.input_tokens, 2095);
    CHECK_EQ(r.output_tokens, 503);
    CHECK_EQ(r.content.size(), std::size_t{4});
    if (r.content.size() != 4) return;

    const auto* text = std::get_if<TextBlock>(&r.content[0]);
    CHECK(text != nullptr);
    if (text) CHECK_EQ(text->text, std::string("The guard squints at you."));

    const auto* thinking = std::get_if<OpaqueBlock>(&r.content[1]);
    CHECK(thinking != nullptr);
    if (thinking) {
        CHECK_EQ(thinking->provider, std::string("anthropic"));
        CHECK_EQ(thinking->data, std::string(sample_thinking));  // byte for byte, keys in order
    }

    const auto* call = std::get_if<ToolCall>(&r.content[2]);
    CHECK(call != nullptr);
    if (call) {
        CHECK_EQ(call->id, std::string("toolu_01A09q90qw90lq917835lq9"));
        CHECK_EQ(call->name, std::string("action.check"));
        CHECK_EQ(parse(call->args_json), parse(R"({"pool":["attribute.wits","skill.awareness"],"difficulty":3})"));
    }

    const auto* redacted = std::get_if<OpaqueBlock>(&r.content[3]);
    CHECK(redacted != nullptr);
    if (redacted) CHECK_EQ(redacted->data, std::string(sample_redacted));

    // Sent back within the turn: the assistant message is the reply's blocks, in order.
    Request next;
    next.messages.push_back(Message{Role::User, {TextBlock{"I try to slip past."}}});
    next.messages.push_back(Message{Role::Assistant, r.content});
    next.messages.push_back(
        Message{Role::User, {ToolResult{"toolu_01A09q90qw90lq917835lq9", R"({"successes":1})", false}}});
    const std::string body = body_of(next, AnthropicConfig{});
    json sent = parse(body);
    json& content = sent["messages"][1]["content"];
    CHECK_EQ(content.size(), std::size_t{4});
    CHECK_EQ(content[1], parse(sample_thinking));  // the original object, exactly
    CHECK_EQ(content[3], parse(sample_redacted));
    CHECK_EQ(content[2]["name"], json("action-check"));
    CHECK(body.find(sample_thinking) != std::string::npos);  // and the same bytes
    CHECK(body.find(sample_redacted) != std::string::npos);
}

void test_parse_escapes_round_trip() {
    // An escaped character comes back as the same object, though not the same bytes: the JSON
    // escape for e-acute (backslash, u00e9) is dumped as the UTF-8 bytes C3 A9.
    const std::string backslash(1, '\x5C');
    const std::string original = R"({"type":"thinking","thinking":"caf)" + backslash + "u00e9" +
                                 R"(","signature":"abc"})";
    const Response r = parsed(R"({"type":"message","content":[)" + original + R"(],"stop_reason":"end_turn"})");
    CHECK_EQ(r.content.size(), std::size_t{1});
    if (r.content.empty()) return;
    const auto* opaque = std::get_if<OpaqueBlock>(&r.content[0]);
    CHECK(opaque != nullptr);
    if (!opaque) return;
    CHECK_EQ(parse(opaque->data), parse(original));
    CHECK(opaque->data.find("caf\xC3\xA9") != std::string::npos);

    Request next;
    next.messages.push_back(Message{Role::Assistant, {*opaque}});
    CHECK_EQ(parse(body_of(next, AnthropicConfig{}))["messages"][0]["content"][0], parse(original));
}

void test_parse_tool_use_without_input() {
    const Response r = parsed(
        R"({"type":"message","content":[{"type":"tool_use","id":"toolu_1","name":"action-rest"}],)"
        R"("stop_reason":"tool_use"})");
    CHECK_EQ(r.content.size(), std::size_t{1});
    if (r.content.empty()) return;
    const auto* call = std::get_if<ToolCall>(&r.content[0]);
    CHECK(call != nullptr);
    if (call) {
        CHECK_EQ(call->name, std::string("action.rest"));
        CHECK_EQ(call->args_json, std::string("{}"));
    }
}

void test_parse_errors() {
    CHECK_EQ(model_error([] {
                 anthropic_parse_response(
                     R"({"type":"error","error":{"type":"overloaded_error","message":"Overloaded"},)"
                     R"("request_id":"req_011CSHoEeqs5C35K2UUqR7Fy"})");
             }),
             std::string("Anthropic API error: Overloaded"));
    CHECK_EQ(model_error([] { anthropic_parse_response(R"({"type":"error","error":{"type":"api_error"}})"); }),
             std::string("Anthropic API error"));

    CHECK_EQ(model_error([] { anthropic_parse_response("<html><body>502 Bad Gateway</body></html>"); }),
             std::string("the Anthropic reply is not JSON"));
    CHECK_EQ(model_error([] { anthropic_parse_response(""); }), std::string("the Anthropic reply is not JSON"));
    CHECK_EQ(model_error([] { anthropic_parse_response(R"({"type":"message","content":[)"); }),
             std::string("the Anthropic reply is not JSON"));
    CHECK_EQ(model_error([] { anthropic_parse_response("[1, 2, 3]"); }),
             std::string("the Anthropic reply is not a JSON object"));
    CHECK_EQ(model_error([] { anthropic_parse_response(R"({"type":"message","stop_reason":"end_turn"})"); }),
             std::string("the Anthropic reply has no content"));
    CHECK_EQ(model_error([] { anthropic_parse_response(R"({"type":"message","content":[]})"); }),
             std::string("the Anthropic reply has no stop reason"));
    CHECK_EQ(model_error([] {
                 anthropic_parse_response(R"({"type":"message","content":[{"text":"x"}],"stop_reason":"end_turn"})");
             }),
             std::string("the Anthropic reply has a content block with no type"));
    CHECK_EQ(model_error([] {
                 anthropic_parse_response(
                     R"({"type":"message","content":[{"type":"tool_use","input":{}}],"stop_reason":"tool_use"})");
             }),
             std::string("the Anthropic reply has a tool call with no id or name"));
}

}  // namespace

int main() {
    test_tool_names();
    test_request_json();
    test_request_json_minimal();
    test_request_json_invalid_utf8();
    test_request_json_errors();
    test_stop_reasons();
    test_parse_thinking_round_trip();
    test_parse_escapes_round_trip();
    test_parse_tool_use_without_input();
    test_parse_errors();
    return test_result();
}
