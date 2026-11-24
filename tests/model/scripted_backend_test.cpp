// The scripted backend: canned replies in order, every request recorded, exhaustion reported.
#include <string>
#include <utility>
#include <variant>

#include "check.hpp"
#include "engine/scripted_backend.hpp"

using namespace engine;

namespace {

Response text_reply(std::string text, StopReason stop) {
    Response r;
    r.content.push_back(TextBlock{std::move(text)});
    r.stop = stop;
    return r;
}

Request request_saying(std::string text) {
    Request req;
    req.system = "You are the Storyteller.";
    req.messages.push_back(Message{Role::User, {TextBlock{std::move(text)}}});
    return req;
}

std::string first_text(const Response& r) {
    if (r.content.empty()) return "<no content>";
    const auto* t = std::get_if<TextBlock>(&r.content.front());
    return t ? t->text : "<not text>";
}

std::string first_text(const Request& req) {
    if (req.messages.empty() || req.messages.front().blocks.empty()) return "<no content>";
    const auto* t = std::get_if<TextBlock>(&req.messages.front().blocks.front());
    return t ? t->text : "<not text>";
}

void test_replies_in_order() {
    ScriptedBackend b;
    CHECK_EQ(b.remaining(), std::size_t{0});
    CHECK(b.requests().empty());

    b.push(text_reply("The gate is shut.", StopReason::Finished));
    Response tool;
    tool.content.push_back(TextBlock{"Roll for it."});
    tool.content.push_back(ToolCall{"call_1", "action.check", R"({"difficulty":3})"});
    tool.content.push_back(OpaqueBlock{"anthropic", R"({"type":"thinking","thinking":"","signature":"s"})"});
    tool.stop = StopReason::ToolUse;
    tool.input_tokens = 120;
    tool.output_tokens = 45;
    b.push(tool);
    b.push(text_reply("", StopReason::Refused));
    CHECK_EQ(b.remaining(), std::size_t{3});
    CHECK(b.requests().empty());  // pushing records nothing

    const Response r1 = b.complete(request_saying("I knock."));
    CHECK_EQ(first_text(r1), std::string("The gate is shut."));
    CHECK(r1.stop == StopReason::Finished);
    CHECK_EQ(b.remaining(), std::size_t{2});
    CHECK_EQ(b.requests().size(), std::size_t{1});

    ModelBackend& model = b;  // used through the interface, as the session will
    const Response r2 = model.complete(request_saying("I climb it."));
    CHECK(r2.stop == StopReason::ToolUse);
    CHECK_EQ(r2.content.size(), std::size_t{3});
    if (r2.content.size() == 3) {
        const auto* call = std::get_if<ToolCall>(&r2.content[1]);
        CHECK(call != nullptr);
        if (call) {
            CHECK_EQ(call->id, std::string("call_1"));
            CHECK_EQ(call->name, std::string("action.check"));
            CHECK_EQ(call->args_json, std::string(R"({"difficulty":3})"));
        }
        const auto* opaque = std::get_if<OpaqueBlock>(&r2.content[2]);
        CHECK(opaque != nullptr);
        if (opaque) CHECK_EQ(opaque->provider, std::string("anthropic"));
    }
    CHECK_EQ(r2.input_tokens, 120);
    CHECK_EQ(r2.output_tokens, 45);
    CHECK_EQ(b.remaining(), std::size_t{1});

    const Response r3 = b.complete(request_saying("I insist."));
    CHECK(r3.stop == StopReason::Refused);
    CHECK_EQ(b.remaining(), std::size_t{0});

    CHECK_EQ(b.requests().size(), std::size_t{3});
    if (b.requests().size() == 3) {
        CHECK_EQ(first_text(b.requests()[0]), std::string("I knock."));
        CHECK_EQ(first_text(b.requests()[1]), std::string("I climb it."));
        CHECK_EQ(first_text(b.requests()[2]), std::string("I insist."));
        CHECK_EQ(b.requests()[0].system, std::string("You are the Storyteller."));
    }
}

void test_requests_are_copies() {
    ScriptedBackend b;
    b.push(text_reply("ok", StopReason::Finished));
    Request req = request_saying("before");
    req.max_tokens = 512;
    b.complete(req);
    req.messages.clear();
    req.max_tokens = 1;
    CHECK_EQ(b.requests().size(), std::size_t{1});
    if (b.requests().size() == 1) {
        CHECK_EQ(first_text(b.requests()[0]), std::string("before"));
        CHECK_EQ(b.requests()[0].max_tokens, 512);
    }
}

void test_exhausted() {
    ScriptedBackend b;
    bool threw = false;
    try {
        b.complete(request_saying("anyone there?"));
    } catch (const ModelError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), std::string("scripted replies exhausted"));
    }
    CHECK(threw);

    b.push(text_reply("one", StopReason::Finished));
    b.complete(request_saying("first"));
    threw = false;
    try {
        b.complete(request_saying("second"));
    } catch (const ModelError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), std::string("scripted replies exhausted"));
    }
    CHECK(threw);
    CHECK_EQ(b.remaining(), std::size_t{0});
    // The request is recorded before the reply is looked for, so failed calls are recorded too.
    CHECK_EQ(b.requests().size(), std::size_t{3});
    if (b.requests().size() == 3) CHECK_EQ(first_text(b.requests()[2]), std::string("second"));
}

}  // namespace

int main() {
    test_replies_in_order();
    test_requests_are_copies();
    test_exhausted();
    return test_result();
}
