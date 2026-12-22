// include/engine/scripted_backend.hpp
#pragma once
#include <cstddef>
#include <deque>
#include <string>
#include <variant>
#include <vector>
#include "engine/model.hpp"

namespace engine {

// Returns canned replies in order, some of which may be failures. No network; used by tests.
class ScriptedBackend : public ModelBackend {
public:
    void push(Response r);
    // A canned failure (design section 12, D-110). It takes its place in the queue: the call that
    // reaches it throws ModelError(reason), before passing any text.
    void push_failure(std::string reason);
    std::size_t remaining() const;                 // the replies and failures not reached yet
    const std::vector<Request>& requests() const;  // every request received and kept, in order
    // Whether to keep the requests received: true to begin with. False forgets those kept and keeps
    // no more, so that a long run needs no memory for them.
    void keep_requests(bool keep);
    std::size_t calls() const;  // how many times complete() was called, whatever came of it
    // Counts the call and keeps the request, then returns the next pushed reply, unchanged. If
    // `on_text` is not empty, first passes it the text of each of the reply's text blocks, in order,
    // in pieces: a piece ends after each space (U+0020), and the last piece of a block ends where the
    // block ends. A block with no text passes nothing; tool calls and opaque blocks pass nothing.
    // Throws ModelError("scripted replies exhausted") if none is left, before passing anything.
    Response complete(const Request& req, const TextFunction& on_text) override;
private:
    struct Failure {
        std::string reason;
    };
    std::deque<std::variant<Response, Failure>> replies_;
    std::vector<Request> requests_;
    bool keep_requests_ = true;
    std::size_t calls_ = 0;
};

}  // namespace engine
