// viewers_of: which players may see something, by its audience (design section 17).
#include <string>
#include <string_view>
#include <vector>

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

}  // namespace engine
