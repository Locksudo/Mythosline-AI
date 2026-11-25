// The scripted backend: canned replies in order, every request recorded, exhaustion reported, and
// with a text function, each reply's text passed in pieces split after each space (BRIEF-S3-01).
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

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

using Pieces = std::vector<std::string>;

// A text function that appends every piece it is passed to `pieces`.
TextFunction recorder(Pieces& pieces) {
    return [&pieces](std::string_view piece) { pieces.emplace_back(piece); };
}

// The text of every text block of `r`, joined with nothing between them.
std::string all_text(const Response& r) {
    std::string text;
    for (const Block& block : r.content) {
        if (const auto* t = std::get_if<TextBlock>(&block)) text += t->text;
    }
    return text;
}

bool same_block(const Block& a, const Block& b) {
    if (a.index() != b.index()) return false;
    if (const auto* x = std::get_if<TextBlock>(&a)) return x->text == std::get<TextBlock>(b).text;
    if (const auto* x = std::get_if<ToolCall>(&a)) {
        const auto& y = std::get<ToolCall>(b);
        return x->id == y.id && x->name == y.name && x->args_json == y.args_json;
    }
    if (const auto* x = std::get_if<ToolResult>(&a)) {
        const auto& y = std::get<ToolResult>(b);
        return x->call_id == y.call_id && x->content == y.content && x->is_error == y.is_error;
    }
    const auto& x = std::get<OpaqueBlock>(a);
    const auto& y = std::get<OpaqueBlock>(b);
    return x.provider == y.provider && x.data == y.data;
}

// Whether `a` and `b` hold the same content, stop reason and token counts.
bool same_reply(const Response& a, const Response& b) {
    if (a.content.size() != b.content.size()) return false;
    for (std::size_t i = 0; i < a.content.size(); ++i) {
        if (!same_block(a.content[i], b.content[i])) return false;
    }
    return a.stop == b.stop && a.input_tokens == b.input_tokens && a.output_tokens == b.output_tokens;
}

Response reply_of(std::vector<Block> content, StopReason stop) {
    Response r;
    r.content = std::move(content);
    r.stop = stop;
    return r;
}

// Plays `reply` through a fresh backend with a function that records every piece, and returns the
// pieces. Checks on the way what holds for every reply: it comes back as it was pushed, the request
// is recorded, the pieces joined are the reply's text blocks joined, and no piece is empty.
Pieces streamed(const Response& reply) {
    ScriptedBackend b;
    b.push(reply);
    Pieces pieces;
    const Response back = b.complete(request_saying("I look."), recorder(pieces));
    CHECK(same_reply(back, reply));
    CHECK_EQ(b.remaining(), std::size_t{0});
    CHECK_EQ(b.requests().size(), std::size_t{1});
    if (b.requests().size() == 1) CHECK_EQ(first_text(b.requests()[0]), std::string("I look."));
    std::string joined;
    for (const std::string& piece : pieces) {
        CHECK(!piece.empty());
        joined += piece;
    }
    CHECK_EQ(joined, all_text(reply));
    return pieces;
}

// What the text function in test_function_that_throws throws, so that it is told apart from
// anything the backend throws.
struct ListenerFailed {
    std::size_t piece;
};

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

    const Response r1 = b.complete(request_saying("I knock."), {});
    CHECK_EQ(first_text(r1), std::string("The gate is shut."));
    CHECK(r1.stop == StopReason::Finished);
    CHECK_EQ(b.remaining(), std::size_t{2});
    CHECK_EQ(b.requests().size(), std::size_t{1});

    ModelBackend& model = b;  // used through the interface, as the session will
    const Response r2 = model.complete(request_saying("I climb it."), {});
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

    const Response r3 = b.complete(request_saying("I insist."), {});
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
    b.complete(req, {});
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
        b.complete(request_saying("anyone there?"), {});
    } catch (const ModelError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), std::string("scripted replies exhausted"));
    }
    CHECK(threw);

    b.push(text_reply("one", StopReason::Finished));
    b.complete(request_saying("first"), {});
    threw = false;
    try {
        b.complete(request_saying("second"), {});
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

// Each row of the table in BRIEF-S3-01, step 2.
void test_pieces_split_after_each_space() {
    const auto pieces = [](std::string text) {
        return streamed(text_reply(std::move(text), StopReason::Finished));
    };
    CHECK_EQ(pieces("Marcus turns the letter over."), (Pieces{"Marcus ", "turns ", "the ", "letter ", "over."}));
    CHECK_EQ(pieces("a  b "), (Pieces{"a ", " ", "b "}));
    CHECK_EQ(pieces(" leading"), (Pieces{" ", "leading"}));
    CHECK_EQ(pieces("Nothing"), (Pieces{"Nothing"}));
    CHECK_EQ(pieces("line one\nline two"), (Pieces{"line ", "one\nline ", "two"}));  // a line feed ends no piece
    CHECK_EQ(pieces("caf\xC3\xA9 au lait"), (Pieces{"caf\xC3\xA9 ", "au ", "lait"}));
    CHECK_EQ(pieces(""), Pieces{});
}

void test_pieces_of_several_blocks() {
    // A block's last piece is not joined to the next block's first.
    CHECK_EQ(streamed(reply_of({TextBlock{"One two."}, TextBlock{"Three."}}, StopReason::Finished)),
             (Pieces{"One ", "two.", "Three."}));

    // Tool calls and opaque blocks pass nothing, though their text has spaces.
    const Response mixed =
        reply_of({TextBlock{"Roll for it."},
                  ToolCall{"call_1", "action.check", R"({"pool": "Wits + Awareness", "difficulty": 3})"},
                  OpaqueBlock{"anthropic", R"({"type": "thinking", "thinking": "He is lying.", "signature": "s"})"}},
                 StopReason::ToolUse);
    CHECK_EQ(streamed(mixed), (Pieces{"Roll ", "for ", "it."}));

    // No content passes nothing.
    CHECK_EQ(streamed(reply_of({}, StopReason::Finished)), Pieces{});

    // A refused reply's text is passed too; the session decides what to do with it.
    CHECK_EQ(streamed(text_reply("I cannot go on with this.", StopReason::Refused)),
             (Pieces{"I ", "cannot ", "go ", "on ", "with ", "this."}));
}

void test_reply_unchanged() {
    Response reply = reply_of({TextBlock{"Roll for it."},
                               ToolCall{"call_1", "action.check", R"({"difficulty":3})"},
                               OpaqueBlock{"anthropic", R"({"type":"thinking","thinking":"","signature":"s"})"},
                               TextBlock{"Then we see."}},
                              StopReason::ToolUse);
    reply.input_tokens = 1200;
    reply.output_tokens = 45;

    ScriptedBackend b;
    b.push(reply);
    b.push(reply);
    const Response plain = b.complete(request_saying("without a function"), {});
    Pieces pieces;
    const Response with = b.complete(request_saying("with a function"), recorder(pieces));
    CHECK(same_reply(plain, reply));
    CHECK(same_reply(with, reply));
    CHECK_EQ(with.input_tokens, 1200);
    CHECK_EQ(with.output_tokens, 45);
    CHECK(with.stop == StopReason::ToolUse);
    CHECK_EQ(pieces, (Pieces{"Roll ", "for ", "it.", "Then ", "we ", "see."}));
    CHECK_EQ(b.remaining(), std::size_t{0});
    CHECK_EQ(b.requests().size(), std::size_t{2});
    if (b.requests().size() == 2) {
        CHECK_EQ(first_text(b.requests()[0]), std::string("without a function"));
        CHECK_EQ(first_text(b.requests()[1]), std::string("with a function"));
    }
}

void test_exhausted_with_function() {
    ScriptedBackend b;
    Pieces pieces;
    const TextFunction record = recorder(pieces);
    bool threw = false;
    try {
        b.complete(request_saying("anyone there?"), record);
    } catch (const ModelError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), std::string("scripted replies exhausted"));
    }
    CHECK(threw);
    CHECK(pieces.empty());
    CHECK_EQ(b.requests().size(), std::size_t{1});

    b.push(text_reply("Only once.", StopReason::Finished));
    b.complete(request_saying("first"), record);
    CHECK_EQ(pieces, (Pieces{"Only ", "once."}));
    threw = false;
    try {
        b.complete(request_saying("second"), record);
    } catch (const ModelError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), std::string("scripted replies exhausted"));
    }
    CHECK(threw);
    CHECK_EQ(pieces, (Pieces{"Only ", "once."}));  // the failed call passed nothing
    CHECK_EQ(b.requests().size(), std::size_t{3});
    if (b.requests().size() == 3) CHECK_EQ(first_text(b.requests()[2]), std::string("second"));
}

void test_function_that_throws() {
    ScriptedBackend b;
    b.push(text_reply("Marcus turns the letter over.", StopReason::Finished));
    b.push(text_reply("He nods.", StopReason::Finished));
    Pieces pieces;
    const TextFunction fail_on_second = [&pieces](std::string_view piece) {
        pieces.emplace_back(piece);
        if (pieces.size() == 2) throw ListenerFailed{pieces.size()};
    };
    std::string thrown = "<no throw>";
    try {
        b.complete(request_saying("I wait."), fail_on_second);
    } catch (const ListenerFailed& e) {
        thrown = "ListenerFailed on piece " + std::to_string(e.piece);
    } catch (const ModelError& e) {
        thrown = std::string("ModelError: ") + e.what();
    } catch (...) {
        thrown = "<other exception>";
    }
    CHECK_EQ(thrown, std::string("ListenerFailed on piece 2"));
    CHECK_EQ(pieces, (Pieces{"Marcus ", "turns "}));  // nothing is passed after the throw
    CHECK_EQ(b.remaining(), std::size_t{1});          // the reply stays taken off the queue
    CHECK_EQ(b.requests().size(), std::size_t{1});

    const Response next = b.complete(request_saying("I wait again."), {});
    CHECK_EQ(first_text(next), std::string("He nods."));
    CHECK_EQ(b.remaining(), std::size_t{0});
}

}  // namespace

int main() {
    test_replies_in_order();
    test_requests_are_copies();
    test_exhausted();
    test_pieces_split_after_each_space();
    test_pieces_of_several_blocks();
    test_reply_unchanged();
    test_exhausted_with_function();
    test_function_that_throws();
    return test_result();
}
