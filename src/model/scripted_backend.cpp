#include "engine/scripted_backend.hpp"

#include <cstddef>
#include <string_view>
#include <utility>
#include <variant>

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

std::size_t ScriptedBackend::remaining() const {
    return replies_.size();
}

const std::vector<Request>& ScriptedBackend::requests() const {
    return requests_;
}

Response ScriptedBackend::complete(const Request& req, const TextFunction& on_text) {
    requests_.push_back(req);
    if (replies_.empty()) throw ModelError("scripted replies exhausted");
    Response r = std::move(replies_.front());
    replies_.pop_front();  // taken off the queue even if `on_text` throws below
    if (on_text) {
        for (const Block& block : r.content) {
            if (const auto* t = std::get_if<TextBlock>(&block)) pass_pieces(t->text, on_text);
        }
    }
    return r;
}

}  // namespace engine
