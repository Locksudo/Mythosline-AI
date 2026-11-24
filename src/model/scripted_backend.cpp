#include "engine/scripted_backend.hpp"

#include <utility>

namespace engine {

void ScriptedBackend::push(Response r) {
    replies_.push_back(std::move(r));
}

std::size_t ScriptedBackend::remaining() const {
    return replies_.size();
}

const std::vector<Request>& ScriptedBackend::requests() const {
    return requests_;
}

Response ScriptedBackend::complete(const Request& req) {
    requests_.push_back(req);
    if (replies_.empty()) throw ModelError("scripted replies exhausted");
    Response r = std::move(replies_.front());
    replies_.pop_front();
    return r;
}

}  // namespace engine
