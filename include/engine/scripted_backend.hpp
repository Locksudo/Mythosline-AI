// include/engine/scripted_backend.hpp
#pragma once
#include <cstddef>
#include <deque>
#include <vector>
#include "engine/model.hpp"

namespace engine {

// Returns canned replies in order. No network; used by tests.
class ScriptedBackend : public ModelBackend {
public:
    void push(Response r);
    std::size_t remaining() const;
    const std::vector<Request>& requests() const;  // every request received, in order
    // Records the request, then returns the next pushed reply, unchanged. If `on_text` is not empty,
    // first passes it the text of each of the reply's text blocks, in order, in pieces: a piece ends
    // after each space (U+0020), and the last piece of a block ends where the block ends. A block
    // with no text passes nothing; tool calls and opaque blocks pass nothing.
    // Throws ModelError("scripted replies exhausted") if none is left, before passing anything.
    Response complete(const Request& req, const TextFunction& on_text) override;
private:
    std::deque<Response> replies_;
    std::vector<Request> requests_;
};

}  // namespace engine
