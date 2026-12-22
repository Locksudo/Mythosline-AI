// The effort in the request body (BRIEF-S6-11, choice 1; design section 11): AnthropicConfig::effort
// goes out as "output_config":{"effort":"<effort>"} straight after max_tokens, in the whole request
// and the streamed one alike, on every request, and nothing else new is sent. No network: the body is
// built by anthropic_request_json, which needs no libcurl.
#include <cstddef>
#include <string>
#include <string_view>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;
using nlohmann::json;

namespace {

std::size_t occurrences(const std::string& text, std::string_view part) {
    std::size_t n = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) ++n;
    return n;
}

json parse(const std::string& text) {
    return json::parse(text, nullptr, false);
}

// A request with tools and a system text, as a turn of the thinker sends it.
Request with_tools_and_system() {
    Request req;
    req.system = "You are the Storyteller.";
    req.max_tokens = 16000;
    req.messages.push_back(Message{Role::User, {TextBlock{"I walk up to the gate."}}});
    req.tools = {ToolDef{"action.wait", "Let the night go on.", {}},
                 ToolDef{"action.rest", "Rest until the next night.", {}}};
    return req;
}

const std::string kStart = R"({"model":"claude-opus-5-6","max_tokens":16000,)";

// Whether `body` holds `part` straight after kStart.
bool after_start(const std::string& body, const std::string& part) {
    return body.compare(0, kStart.size(), kStart) == 0 && body.compare(kStart.size(), part.size(), part) == 0;
}

// The default config: medium, straight after max_tokens and before the system text.
void default_effort() {
    const AnthropicConfig cfg;
    CHECK_EQ(cfg.effort, std::string("medium"));
    const std::string body = anthropic_request_json(with_tools_and_system(), cfg);
    CHECK(after_start(body, R"("output_config":{"effort":"medium"},"system":[)"));
    CHECK_EQ(occurrences(body, "output_config"), std::size_t{1});
    CHECK_EQ(occurrences(body, "effort"), std::size_t{1});

    // The members in order, and nothing else new: no `thinking`, since the models named here always
    // reason (choice 1).
    const json got = parse(body);
    CHECK(got.is_object());
    std::string keys;
    for (auto it = got.begin(); it != got.end(); ++it) keys += it.key() + " ";
    // nlohmann::json sorts the keys of a parsed object, so the order is checked on the bytes above.
    CHECK_EQ(keys, std::string("max_tokens messages model output_config system tools "));
    CHECK_EQ(got["output_config"], parse(R"({"effort":"medium"})"));
    CHECK(!got.contains("thinking"));

    // Taking the member out gives the body as it was before it: model, max_tokens, system, messages,
    // tools, in that order.
    std::string without = body;
    const std::string member = R"("output_config":{"effort":"medium"},)";
    without.erase(kStart.size(), member.size());
    const std::size_t system = without.find(R"("system":)");
    const std::size_t messages = without.find(R"("messages":)");
    const std::size_t tools = without.find(R"("tools":)");
    CHECK_EQ(system, kStart.size());
    CHECK(system < messages && messages < tools && tools != std::string::npos);
}

// Another effort is sent as given; the rest of the body does not change.
void low_effort() {
    AnthropicConfig cfg;
    cfg.effort = "low";
    const std::string body = anthropic_request_json(with_tools_and_system(), cfg);
    CHECK(after_start(body, R"("output_config":{"effort":"low"},"system":[)"));
    CHECK_EQ(parse(body)["output_config"], parse(R"({"effort":"low"})"));

    std::string as_medium = body;
    as_medium.replace(kStart.size() + std::string(R"("output_config":{"effort":")").size(), 3, "medium");
    CHECK_EQ(as_medium, anthropic_request_json(with_tools_and_system(), AnthropicConfig{}));

    // Each of the five levels the options allow goes out as it is given, with a model of another role.
    cfg.model = "claude-fable-5-2";
    for (const char* level : {"low", "medium", "high", "xhigh", "max"}) {
        cfg.effort = level;
        const json got = parse(anthropic_request_json(with_tools_and_system(), cfg));
        CHECK_EQ(got["model"], json("claude-fable-5-2"));
        CHECK_EQ(got["output_config"]["effort"], json(level));
    }
}

// The streamed body is the whole one with "stream":true last, so the effort is in the same place.
void streamed() {
    for (const char* level : {"medium", "low"}) {
        AnthropicConfig cfg;
        cfg.effort = level;
        const std::string plain = anthropic_request_json(with_tools_and_system(), cfg);
        const std::string streamed = anthropic_request_json(with_tools_and_system(), cfg, true);
        CHECK(!plain.empty() && plain.back() == '}');
        if (!plain.empty()) CHECK_EQ(streamed, plain.substr(0, plain.size() - 1) + R"(,"stream":true})");
        CHECK_EQ(parse(streamed)["output_config"]["effort"], json(level));
    }
}

// On every request: with no system text and no tools too, as the narrator's call and a summary's
// carry no tools.
void every_request() {
    Request bare;
    bare.max_tokens = 1024;
    bare.messages.push_back(Message{Role::User, {TextBlock{"Fold the turns below."}}});
    AnthropicConfig cfg;
    cfg.effort = "low";
    const std::string body = anthropic_request_json(bare, cfg);
    CHECK_EQ(body, std::string(R"({"model":"claude-opus-5-6","max_tokens":1024,"output_config":{"effort":"low"},)"
                               R"("messages":[{"role":"user","content":[{"type":"text","text":"Fold the turns below."}]}]})"));
    CHECK_EQ(anthropic_request_json(bare, cfg, true), body.substr(0, body.size() - 1) + R"(,"stream":true})");
}

}  // namespace

int main() {
    default_effort();
    low_effort();
    streamed();
    every_request();
    return test_result();
}
