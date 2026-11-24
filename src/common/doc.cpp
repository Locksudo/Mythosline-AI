#include "engine/doc.hpp"

#include <cstddef>

namespace engine {

const Node* NodeTable::find(std::string_view key) const {
    for (std::size_t i = 0; i < keys.size() && i < values.size(); ++i) {
        if (keys[i] == key) return &values[i];
    }
    return nullptr;
}

// Only entity documents have IDs; the experience file and test cases are never found by ID.
const Document* Experience::find(std::string_view id) const {
    if (id.empty()) return nullptr;
    for (const auto& doc : documents) {
        if (doc.role == FileRole::Entity && doc.id == id) return &doc;
    }
    return nullptr;
}

}  // namespace engine
