// A tool's input schema (BRIEF-S6-04, design section 11, D-099): the Anthropic backend sends a tool
// that carries the JSON schema of its whole input with that schema as given, parsed and written
// back by the JSON library; builds it from the tool's parameters when it carries none, exactly as
// before; and refuses a tool that carries both. No network.
#include <cstddef>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;

namespace {

const std::string kCreateSchema =
    R"({"type":"object","properties":{"kind":{"type":"string","enum":["person"]},"name":{"type":"string"},)"
    R"("values":{"type":"object"}},"required":["kind","name","values"],"additionalProperties":false})";

ValueDecl param(std::string name, ValueKind kind) {
    ValueDecl d;
    d.name = std::move(name);
    d.kind = kind;
    return d;
}

ToolDef with_schema(std::string name, std::string schema) {
    ToolDef t;
    t.name = std::move(name);
    t.description = "Make a new entity.";
    t.input_schema = std::move(schema);
    return t;
}

// The request body for `tools`, with a system text so that no tool carries the cache marker.
std::string body_of(std::vector<ToolDef> tools) {
    Request req;
    req.system = "You are the Storyteller.";
    req.messages.push_back(Message{Role::User, {TextBlock{"Hello."}}});
    req.tools = std::move(tools);
    try {
        return anthropic_request_json(req, AnthropicConfig{});
    } catch (const std::exception& e) {
        engine_test::fail("request builds", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return std::string();
    }
}

// The tools of a request body, as the body holds them.
std::string tools_of(const std::string& body) {
    const std::string key = R"("tools":)";
    const std::size_t at = body.find(key);
    if (at == std::string::npos) return "";
    return body.substr(at + key.size(), body.size() - at - key.size() - 1);  // up to the closing brace
}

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

// Sent as given: the same bytes when given compactly, after the name and description.
void sent_as_given() {
    const std::string body = body_of({with_schema("engine.create", kCreateSchema)});
    CHECK_EQ(tools_of(body), R"([{"name":"engine-create","description":"Make a new entity.","input_schema":)" +
                                 kCreateSchema + "}]");

    // Parsed and written back: white space goes, and the keys keep the order they were given in.
    const std::string spaced =
        "{\n  \"required\" : [ \"b\", \"a\" ],\n  \"type\": \"object\",\n  \"properties\": {\"b\": {\"type\": "
        "\"integer\", \"minimum\": 1}, \"a\": {}}\n}";
    CHECK_EQ(tools_of(body_of({with_schema("engine.thing", spaced)})),
             std::string(R"([{"name":"engine-thing","description":"Make a new entity.","input_schema":)"
                         R"({"required":["b","a"],"type":"object","properties":{"b":{"type":"integer","minimum":1},)"
                         R"("a":{}}}}])"));

    // As the last tool with no system text, it carries the cache marker as any last tool does.
    Request req;
    req.messages.push_back(Message{Role::User, {TextBlock{"Hello."}}});
    req.tools.push_back(with_schema("engine.create", kCreateSchema));
    const nlohmann::json got = nlohmann::json::parse(anthropic_request_json(req, AnthropicConfig{}));
    CHECK_EQ(got["tools"][0]["input_schema"], nlohmann::json::parse(kCreateSchema));
    CHECK_EQ(got["tools"][0]["cache_control"], nlohmann::json::parse(R"({"type":"ephemeral"})"));

    // And in a streamed request alike.
    const nlohmann::json streamed = nlohmann::json::parse(anthropic_request_json(req, AnthropicConfig{}, true));
    CHECK_EQ(streamed["tools"][0]["input_schema"], nlohmann::json::parse(kCreateSchema));
}

// With no input schema, the schema is built from the parameters, every one required, as before.
void built_from_params_as_before() {
    ToolDef set_value;
    set_value.name = "engine.set_value";
    set_value.description = "Set a value.";
    set_value.params = {param("entity", ValueKind::Reference), param("value", ValueKind::Text),
                        param("to", ValueKind::Text)};
    ToolDef rest{"action.rest", "Rest until the next night.", {}};
    CHECK_EQ(tools_of(body_of({set_value, rest, with_schema("engine.create", kCreateSchema)})),
             std::string(R"([{"name":"engine-set_value","description":"Set a value.","input_schema":{"type":"object",)"
                         R"("properties":{"entity":{"type":"string","description":"the ID of an entity, such as )"
                         R"(character.marcus"},"value":{"type":"string"},"to":{"type":"string"}},)"
                         R"("required":["entity","to","value"],"additionalProperties":false}},)"
                         R"({"name":"action-rest","description":"Rest until the next night.","input_schema":)"
                         R"({"type":"object","properties":{},"required":[],"additionalProperties":false}},)"
                         R"({"name":"engine-create","description":"Make a new entity.","input_schema":)") +
                 kCreateSchema + "}]");
}

// A tool with both is a bug; so is a schema that is not a JSON object.
void refused() {
    ToolDef both = with_schema("engine.create", kCreateSchema);
    both.params.push_back(param("kind", ValueKind::Text));
    Request req;
    req.messages.push_back(Message{Role::User, {TextBlock{"Hello."}}});
    req.tools.push_back(both);
    CHECK_EQ(model_error([&] { anthropic_request_json(req, AnthropicConfig{}); }),
             std::string("tool 'engine.create' has both parameters and an input schema"));

    for (const char* schema : {"[]", "\"object\"", "not json", "{\"type\":"}) {
        req.tools = {with_schema("engine.thing", schema)};
        CHECK_EQ(model_error([&] { anthropic_request_json(req, AnthropicConfig{}); }),
                 std::string("the input schema of tool 'engine.thing' is not a JSON object"));
    }
}

}  // namespace

int main() {
    sent_as_given();
    built_from_params_as_before();
    refused();
    return test_result();
}
