#include "engine/schema.hpp"

namespace engine {

const ValueDecl* Schema::find(std::string_view kind, std::string_view value) const {
    auto k = kinds.find(std::string(kind));
    if (k == kinds.end()) return nullptr;
    auto v = k->second.values.find(std::string(value));
    if (v == k->second.values.end()) return nullptr;
    return &v->second;
}

}  // namespace engine
