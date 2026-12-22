#include "engine/scripted_backend.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace engine {
namespace {

// Passes `text` to `on_text` in pieces: a piece ends just after each byte 0x20 (a space), and what
// is left after the last space, if anything, is the last piece. A space is never part of a
// multi-byte UTF-8 character, so every piece is whole characters; the text is not checked.
void pass_pieces(std::string_view text, const TextFunction& on_text) {
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != ' ') continue;
        on_text(text.substr(start, i + 1 - start));
        start = i + 1;
    }
    if (start < text.size()) on_text(text.substr(start));
}

}  // namespace

void ScriptedBackend::push(Response r) {
    replies_.push_back(std::move(r));
}

void ScriptedBackend::push_failure(std::string reason) {
    replies_.push_back(Failure{std::move(reason)});
}

std::size_t ScriptedBackend::remaining() const {
    return replies_.size();
}

const std::vector<Request>& ScriptedBackend::requests() const {
    return requests_;
}

void ScriptedBackend::keep_requests(bool keep) {
    keep_requests_ = keep;
    if (!keep) std::vector<Request>().swap(requests_);  // gives the memory back, which clear() need not
}

std::size_t ScriptedBackend::calls() const {
    return calls_;
}

Response ScriptedBackend::complete(const Request& req, const TextFunction& on_text) {
    ++calls_;
    if (keep_requests_) requests_.push_back(req);
    if (replies_.empty()) throw ModelError("scripted replies exhausted");
    std::variant<Response, Failure> next = std::move(replies_.front());
    replies_.pop_front();  // taken off the queue even if `on_text` throws below
    if (const auto* failure = std::get_if<Failure>(&next)) throw ModelError(failure->reason);
    Response r = std::move(std::get<Response>(next));
    if (on_text) {
        for (const Block& block : r.content) {
            if (const auto* t = std::get_if<TextBlock>(&block)) pass_pieces(t->text, on_text);
        }
    }
    return r;
}

}  // namespace engine
