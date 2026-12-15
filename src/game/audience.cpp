// viewers_of: which players may see something, by its audience; and viewers_of_value: which may see
// one value, once a list named by `seen_through` can widen it (design section 17).
#include <string>
#include <string_view>
#include <vector>

#include <variant>

#include "engine/game.hpp"

namespace engine {

std::vector<std::string> viewers_of(const Game& game, Audience audience, std::string_view holder) {
    switch (audience) {
        case Audience::Everyone:
            return game.players;
        case Audience::Storyteller:
            return {};
        case Audience::Owner:
            if (holder.empty()) return {};
            for (const std::string& player : game.players) {
                if (player == holder) return {player};
            }
            return {};
    }
    return {};
}

std::vector<std::string> viewers_of_value(const Game& game, const Store& store, const Entity& entity,
                                          std::string_view value) {
    const auto kind = game.schema.kinds.find(entity.kind);
    if (kind == game.schema.kinds.end()) return {};
    const auto decl = kind->second.values.find(std::string(value));
    if (decl == kind->second.values.end()) return {};
    std::vector<std::string> out = viewers_of(game, decl->second.audience, entity.id);
    // A value its audience already shows to some player is not widened (D-080).
    const std::string& list = kind->second.seen_through;
    if (!out.empty() || list.empty()) return out;
    for (const std::string& player : game.players) {
        const Value* known = store.get(player, list);
        const auto* items = known == nullptr ? nullptr : std::get_if<List>(&known->data);
        if (items == nullptr) continue;
        for (const Value& item : *items) {
            const auto* ref = std::get_if<Ref>(&item.data);
            if (ref != nullptr && ref->id == entity.id) {
                out.push_back(player);
                break;
            }
        }
    }
    return out;
}

}  // namespace engine
