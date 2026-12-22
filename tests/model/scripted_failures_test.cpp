// The scripted backend's canned failures, its count of calls, and keeping requests or not (BRIEF-S7-05,
// choices 3 and 4; design section 12, D-110).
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

Response saying(const std::string& text) {
    Response r;
    r.content.push_back(TextBlock{text});
    r.input_tokens = 100;
    r.cached_tokens = 80;
    r.written_tokens = 15;
    r.model = "a-model";
    return r;
}

Request asking(const std::string& text) {
    Request req;
    req.messages.push_back(Message{Role::User, {TextBlock{text}}});
    return req;
}

std::string text_of(const std::vector<Block>& blocks) {
    const auto* t = blocks.empty() ? nullptr : std::get_if<TextBlock>(&blocks.front());
    return t ? t->text : "<no text>";
}

// Makes one call and returns the reply's text, or "failed: " and the reason. The text function's pieces,
// joined, go to `passed`.
std::string call(ScriptedBackend& backend, const std::string& question, std::string& passed) {
    passed.clear();
    try {
        const Response r =
            backend.complete(asking(question), [&](std::string_view piece) { passed.append(piece); });
        return text_of(r.content);
    } catch (const ModelError& e) {
        return std::string("failed: ") + e.what();
    }
}

void in_the_order_pushed() {
    ScriptedBackend backend;
    CHECK_EQ(backend.calls(), std::size_t{0});
    backend.push(saying("Night falls."));
    backend.push_failure("timed out");
    backend.push_failure("");
    backend.push(saying("The gate opens."));
    CHECK_EQ(backend.remaining(), std::size_t{4});  // replies and failures alike

    std::string passed;
    CHECK_EQ(call(backend, "one", passed), std::string("Night falls."));
    CHECK_EQ(passed, std::string("Night falls."));
    CHECK_EQ(backend.remaining(), std::size_t{3});

    // The reason and nothing else, and no text passed on.
    CHECK_EQ(call(backend, "two", passed), std::string("failed: timed out"));
    CHECK_EQ(passed, std::string());
    CHECK_EQ(backend.remaining(), std::size_t{2});
    CHECK_EQ(call(backend, "three", passed), std::string("failed: "));

    // The same with no text function given.
    CHECK_EQ(call(backend, "four", passed), std::string("The gate opens."));
    CHECK_EQ(backend.remaining(), std::size_t{0});
    backend.push_failure("overloaded");
    std::string reason;
    try {
        backend.complete(asking("five"), {});
    } catch (const ModelError& e) {
        reason = e.what();
    }
    CHECK_EQ(reason, std::string("overloaded"));

    // Every call counts, failed ones and one that finds nothing left included, and each request is kept.
    CHECK_EQ(backend.calls(), std::size_t{5});
    CHECK_EQ(call(backend, "six", passed), std::string("failed: scripted replies exhausted"));
    CHECK_EQ(backend.calls(), std::size_t{6});
    CHECK_EQ(backend.requests().size(), std::size_t{6});
    CHECK_EQ(text_of(backend.requests().at(1).messages.at(0).blocks), std::string("two"));
    CHECK_EQ(text_of(backend.requests().at(5).messages.at(0).blocks), std::string("six"));
}

// A canned reply comes back as it was pushed, the new members included.
void replies_unchanged() {
    ScriptedBackend backend;
    backend.push(saying("Night falls."));
    const Response r = backend.complete(asking("one"), {});
    CHECK_EQ(r.input_tokens, 100);
    CHECK_EQ(r.cached_tokens, 80);
    CHECK_EQ(r.written_tokens, 15);
    CHECK_EQ(r.model, std::string("a-model"));
}

void keeping_requests() {
    ScriptedBackend backend;
    for (int i = 0; i < 4; ++i) backend.push(saying("Yes."));
    backend.push_failure("timed out");
    backend.push(saying("Yes."));

    std::string passed;
    call(backend, "one", passed);
    CHECK_EQ(backend.requests().size(), std::size_t{1});

    // Told not to: those kept are forgotten, no more are kept, and the calls are still counted.
    backend.keep_requests(false);
    CHECK(backend.requests().empty());
    CHECK_EQ(backend.calls(), std::size_t{1});
    CHECK_EQ(call(backend, "two", passed), std::string("Yes."));
    CHECK_EQ(call(backend, "three", passed), std::string("Yes."));
    CHECK(backend.requests().empty());
    CHECK_EQ(backend.calls(), std::size_t{3});

    // Told to again: it keeps those from here on.
    backend.keep_requests(true);
    call(backend, "four", passed);
    CHECK_EQ(call(backend, "five", passed), std::string("failed: timed out"));
    CHECK_EQ(backend.requests().size(), std::size_t{2});
    CHECK_EQ(text_of(backend.requests().at(0).messages.at(0).blocks), std::string("four"));
    CHECK_EQ(text_of(backend.requests().at(1).messages.at(0).blocks), std::string("five"));
    CHECK_EQ(backend.calls(), std::size_t{5});

    // Saying so twice forgets nothing.
    backend.keep_requests(true);
    CHECK_EQ(backend.requests().size(), std::size_t{2});
}

}  // namespace

int main() {
    in_the_order_pushed();
    replies_unchanged();
    keeping_requests();
    return test_result();
}
