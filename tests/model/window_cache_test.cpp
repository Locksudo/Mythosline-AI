// The second cache point (BRIEF-S6-07, D-079; design sections 11 and 14): the Anthropic backend marks
// the last block of the message straight before the newest player message, which is the end of the
// window of recent turns, so that the window is read from the provider's cache on every call after
// the first. No network: request bodies are compared byte for byte, and as parsed JSON where only the
// place of a marker matters.
#include <cstddef>
#include <exception>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include <json.hpp>

#include "check.hpp"
#include "engine/anthropic_backend.hpp"

using namespace engine;
using nlohmann::json;

namespace {

const std::string kMarker = R"("cache_control":{"type":"ephemeral"})";
const std::string kFresh = "## Current scene: scene.hall\n\nThe hall is quiet.";
const char* const kThinking =
    R"({"type":"thinking","thinking":"","signature":"EqQBCkYIBRgCKkB0aGlzIGlzIGEgc2lnbmF0dXJl"})";

// The bodies main wrote at ce38fb4, before the second cache point, for one_message() and window(). From
// BRIEF-S6-11 every body also carries the effort straight after max_tokens (with_effort).
const std::string kOneMessageOnMain =
    R"({"model":"claude-opus-5-5","max_tokens":2048,"system":[{"type":"text","text":"You are the Storyteller.",)"
    R"("cache_control":{"type":"ephemeral"}}],"messages":[{"role":"user","content":[{"type":"text","text":)"
    R"("## Current scene: scene.hall\n\nThe hall is quiet."},{"type":"text","text":"character.wren: I knock."}]}],)"
    R"("tools":[{"name":"action-rest","description":"Rest until the next night.","input_schema":{"type":"object",)"
    R"("properties":{},"required":[],"additionalProperties":false}}]})";
const std::string kWindowOnMain =
    R"({"model":"claude-opus-5-5","max_tokens":2048,"system":[{"type":"text","text":"You are the Storyteller.",)"
    R"("cache_control":{"type":"ephemeral"}}],"messages":[{"role":"user","content":[{"type":"text","text":)"
    R"("character.wren: I knock."}]},{"role":"assistant","content":[{"type":"text","text":"The door opens."}]},)"
    R"({"role":"user","content":[{"type":"text","text":"character.ash: I follow her in."}]},)"
    R"({"role":"assistant","content":[{"type":"text","text":"The hall is dark."}]},)"
    R"({"role":"user","content":[{"type":"text","text":"## Current scene: scene.hall\n\nThe hall is quiet."},)"
    R"({"type":"text","text":"character.wren: I listen."}]}],)"
    R"("tools":[{"name":"action-rest","description":"Rest until the next night.","input_schema":{"type":"object",)"
    R"("properties":{},"required":[],"additionalProperties":false}}]})";

// `body` with the default effort's member put in straight after max_tokens, as BRIEF-S6-11 sends it.
std::string with_effort(const std::string& body) {
    const std::string after = R"("max_tokens":2048,)";
    const std::size_t at = body.find(after);
    if (at == std::string::npos) return body;
    return body.substr(0, at + after.size()) + R"("output_config":{"effort":"medium"},)" +
           body.substr(at + after.size());
}

Message text_message(Role role, const std::vector<std::string>& texts) {
    Message m{role, {}};
    for (const std::string& t : texts) m.blocks.emplace_back(TextBlock{t});
    return m;
}

Request with_system_and_tool() {
    Request req;
    req.system = "You are the Storyteller.";
    req.max_tokens = 2048;
    req.tools.push_back(ToolDef{"action.rest", "Rest until the next night.", {}});
    return req;
}

// A turn's first request with no turn before it: the newest player message is the first message.
Request one_message() {
    Request req = with_system_and_tool();
    req.messages.push_back(text_message(Role::User, {kFresh, "character.wren: I knock."}));
    return req;
}

// A turn's first request after a window of two turns.
Request window() {
    Request req = with_system_and_tool();
    req.messages = {
        text_message(Role::User, {"character.wren: I knock."}),
        text_message(Role::Assistant, {"The door opens."}),
        text_message(Role::User, {"character.ash: I follow her in."}),
        text_message(Role::Assistant, {"The hall is dark."}),
        text_message(Role::User, {kFresh, "character.wren: I listen."}),
    };
    return req;
}

// One call of the turn more: a reply holding a reasoning block and a tool call, then its result.
void add_reply(Request& req, const std::string& id, const std::string& name, const std::string& args,
               const std::string& result) {
    req.messages.push_back(Message{Role::Assistant, {OpaqueBlock{"anthropic", kThinking}, ToolCall{id, name, args}}});
    req.messages.push_back(Message{Role::User, {ToolResult{id, result, false}}});
}

// Builds a body that must build; reports the error and returns "" when it does not.
std::string body_of(const Request& req, bool stream = false) {
    try {
        return anthropic_request_json(req, AnthropicConfig{}, stream);
    } catch (const std::exception& e) {
        engine_test::fail("request builds", __FILE__, __LINE__);
        std::cerr << "    error: " << e.what() << '\n';
        return std::string();
    }
}

json parse(const std::string& text) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        engine_test::fail("text is JSON", __FILE__, __LINE__);
        std::cerr << "    text: " << text << '\n';
        return json::object();
    }
    return j;
}

json ephemeral() {
    return parse(R"({"type":"ephemeral"})");
}

std::size_t occurrences(const std::string& text, const std::string& needle) {
    std::size_t count = 0;
    for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size()))
        ++count;
    return count;
}

// `text` with the marker added straight after the first occurrence of `after`.
std::string with_marker_after(const std::string& text, const std::string& after) {
    const std::size_t at = text.find(after);
    if (at == std::string::npos) return "<'" + after + "' not found>";
    std::string out = text;
    out.insert(at + after.size(), "," + kMarker);
    return out;
}

// Where each marked block of the messages is, as "<message>.<block>", in order.
std::vector<std::string> marked_in_messages(const json& body) {
    std::vector<std::string> out;
    if (!body.contains("messages")) return out;
    for (std::size_t m = 0; m < body["messages"].size(); ++m) {
        const json& content = body["messages"][m]["content"];
        for (std::size_t b = 0; b < content.size(); ++b) {
            if (content[b].contains("cache_control")) {
                if (content[b]["cache_control"] != ephemeral()) out.push_back("not ephemeral");
                out.push_back(std::to_string(m) + "." + std::to_string(b));
            }
        }
    }
    return out;
}

using Places = std::vector<std::string>;

// The body up to and including the block that carries the marker in the messages: the prefix the
// provider caches at the second cache point. "" when the messages carry no marker.
std::string through_window_marker(const std::string& body) {
    const std::size_t messages = body.find(R"("messages":[)");
    if (messages == std::string::npos) return std::string();
    const std::size_t at = body.find(kMarker, messages);
    const std::size_t tools = body.find(R"("tools":[)", messages);
    if (at == std::string::npos || (tools != std::string::npos && at > tools)) return std::string();
    // The marker is its block's last key, so the block closes straight after it.
    return body.substr(0, at + kMarker.size() + 1);
}

// The streamed body is the whole one with "stream":true as its last member.
void check_streamed(const Request& req) {
    const std::string plain = body_of(req);
    const std::string streamed = body_of(req, true);
    CHECK(!plain.empty() && plain.back() == '}');
    if (!plain.empty()) CHECK_EQ(streamed, plain.substr(0, plain.size() - 1) + R"(,"stream":true})");
    CHECK_EQ(marked_in_messages(parse(streamed)), marked_in_messages(parse(plain)));
}

// A request with one user message: no marker in the messages, and the body is main's with the effort.
void one_user_message() {
    const std::string body = body_of(one_message());
    CHECK_EQ(body, with_effort(kOneMessageOnMain));
    CHECK_EQ(occurrences(body, kMarker), std::size_t{1});
    CHECK(marked_in_messages(parse(body)).empty());
    check_streamed(one_message());
}

// A window of two turns and then the newest player message: one marker in the messages, on the last
// block of the assistant message before it, and two in the body.
void window_of_two_turns() {
    const std::string body = body_of(window());
    CHECK_EQ(body, with_marker_after(with_effort(kWindowOnMain), R"("text":"The hall is dark.")"));
    CHECK_EQ(occurrences(body, kMarker), std::size_t{2});
    const json got = parse(body);
    CHECK_EQ(marked_in_messages(got), (Places{"3.0"}));
    CHECK_EQ(got["messages"][3]["role"], json("assistant"));
    CHECK_EQ(got["system"][0]["cache_control"], ephemeral());
    CHECK(!got["tools"][0].contains("cache_control"));
    const std::string window_on_main = with_effort(kWindowOnMain);
    CHECK_EQ(through_window_marker(body),
             window_on_main.substr(0, window_on_main.find("The hall is dark.")) + "The hall is dark.\"," + kMarker +
                 "}");
    check_streamed(window());
}

// The turn's later calls: replies and tool results after the newest player message leave the marker
// where it was, and the body up to and including the marked block is byte for byte the same.
void replies_after_the_newest() {
    const std::string first = body_of(window());
    const std::string prefix = through_window_marker(first);
    CHECK(!prefix.empty());

    Request req = window();
    add_reply(req, "toolu_01", "engine.look", R"({"id":"fact.prince"})", R"({"ok":true,"cards":"..."})");
    const std::string second = body_of(req);
    CHECK_EQ(marked_in_messages(parse(second)), (Places{"3.0"}));
    CHECK_EQ(occurrences(second, kMarker), std::size_t{2});
    CHECK_EQ(through_window_marker(second), prefix);
    CHECK(second.compare(0, prefix.size(), prefix) == 0);
    check_streamed(req);

    add_reply(req, "toolu_02", "action.check",
              R"({"character":"character.wren","pool":["attribute.wits","skill.awareness"],"difficulty":2})",
              R"({"ok":true,"passed":true})");
    const std::string third = body_of(req);
    CHECK_EQ(marked_in_messages(parse(third)), (Places{"3.0"}));
    CHECK_EQ(occurrences(third, kMarker), std::size_t{2});
    CHECK_EQ(through_window_marker(third), prefix);
    // The replies themselves carry no marker: the reasoning blocks go back exactly as given.
    CHECK_EQ(occurrences(third, kThinking), std::size_t{2});
    check_streamed(req);

    // A paused reply is answered with no message of the player's after it: still the same place.
    Request paused = window();
    paused.messages.push_back(text_message(Role::Assistant, {"The hall"}));
    CHECK_EQ(through_window_marker(body_of(paused)), prefix);
}

// The message before the newest player message ending in an empty text block, which is left out:
// the marker is on the block before it, and the body is the same as without the empty block.
void ending_in_empty_text() {
    Request req = window();
    req.messages[3].blocks.emplace_back(TextBlock{""});
    CHECK_EQ(body_of(req), body_of(window()));
    CHECK_EQ(marked_in_messages(parse(body_of(req))), (Places{"3.0"}));
    check_streamed(req);
}

// Which block of that message carries the marker, by its kinds (choice 2).
void the_block_marked() {
    // A reasoning block last: never marked, so the text before it is.
    Request reasoning = window();
    reasoning.messages[3].blocks.emplace_back(OpaqueBlock{"anthropic", kThinking});
    std::string body = body_of(reasoning);
    CHECK_EQ(marked_in_messages(parse(body)), (Places{"3.0"}));
    CHECK(body.find(R"("text":"The hall is dark.",)" + kMarker + "}," + kThinking) != std::string::npos);
    check_streamed(reasoning);

    // A tool call last: marked, the marker after its input.
    Request call = window();
    call.messages[3].blocks.emplace_back(ToolCall{"toolu_09", "action.rest", "{}"});
    body = body_of(call);
    CHECK_EQ(marked_in_messages(parse(body)), (Places{"3.1"}));
    CHECK(body.find(R"({"type":"tool_use","id":"toolu_09","name":"action-rest","input":{},)" + kMarker + "}") !=
          std::string::npos);
    check_streamed(call);

    // A message of tool results before it: its last result is marked, the marker after is_error.
    Request results = window();
    results.messages.insert(results.messages.begin() + 4,
                            Message{Role::User, {ToolResult{"toolu_08", "{}", false}, ToolResult{"toolu_09", "{}", true}}});
    body = body_of(results);
    CHECK_EQ(marked_in_messages(parse(body)), (Places{"4.1"}));
    CHECK(body.find(R"({"type":"tool_result","tool_use_id":"toolu_09","content":"{}","is_error":true,)" + kMarker +
                    "}") != std::string::npos);
    check_streamed(results);

    // A message that writes no text, tool call or tool result: no second cache point at all.
    for (Block only : {Block{OpaqueBlock{"anthropic", kThinking}}, Block{TextBlock{""}}}) {
        Request none = window();
        none.messages[3].blocks = {only};
        body = body_of(none);
        CHECK(marked_in_messages(parse(body)).empty());
        CHECK_EQ(occurrences(body, kMarker), std::size_t{1});
        check_streamed(none);
    }

    // The newest player message first, with a turn's replies after it: no second cache point.
    Request first = one_message();
    add_reply(first, "toolu_01", "action.rest", "{}", "{}");
    body = body_of(first);
    CHECK(marked_in_messages(parse(body)).empty());
    CHECK_EQ(occurrences(body, kMarker), std::size_t{1});

    // No player message at all, only replies and results: none either.
    Request replies = with_system_and_tool();
    add_reply(replies, "toolu_01", "action.rest", "{}", "{}");
    body = body_of(replies);
    CHECK(marked_in_messages(parse(body)).empty());
    CHECK_EQ(occurrences(body, kMarker), std::size_t{1});

    // No messages: none.
    CHECK_EQ(occurrences(body_of(with_system_and_tool()), kMarker), std::size_t{1});
}

// No system text and a list of tools: the last tool and the window's last block carry the markers.
void no_system_text() {
    Request req = window();
    req.system.clear();
    req.tools.push_back(ToolDef{"action.wait", "Wait.", {}});
    const std::string body = body_of(req);
    CHECK_EQ(occurrences(body, kMarker), std::size_t{2});
    const json got = parse(body);
    CHECK(!got.contains("system"));
    CHECK_EQ(marked_in_messages(got), (Places{"3.0"}));
    CHECK(!got["tools"][0].contains("cache_control"));
    CHECK_EQ(got["tools"][1]["cache_control"], ephemeral());
    check_streamed(req);

    // Neither system text nor tools: the window's marker alone.
    req.tools.clear();
    const std::string bare = body_of(req);
    CHECK_EQ(occurrences(bare, kMarker), std::size_t{1});
    CHECK_EQ(marked_in_messages(parse(bare)), (Places{"3.0"}));
    check_streamed(req);
}

}  // namespace

int main() {
    one_user_message();
    window_of_two_turns();
    replies_after_the_newest();
    ending_in_empty_text();
    the_block_marked();
    no_system_text();
    return test_result();
}
