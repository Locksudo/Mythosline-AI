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
    // Records the request, then returns the next pushed reply.
    // Throws ModelError("scripted replies exhausted") if none is left.
    Response complete(const Request& req) override;
private:
    std::deque<Response> replies_;
    std::vector<Request> requests_;
};

}  // namespace engine
