// status_lines: experience.toml's status lines for one player, each turned to text from the store
// (design section 15, D-085). Which of them the player may see is the caller's to decide.
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "engine/game.hpp"

namespace engine {
namespace {

// A value as a status line shows it: an integer in digits, a boolean as yes or no, a text or a
// reference as it is, and a list's items, each turned to text the same way, joined by ", ".
std::string status_text(const Value& value) {
    if (const auto* i = std::get_if<std::int64_t>(&value.data)) return std::to_string(*i);
    if (const auto* b = std::get_if<bool>(&value.data)) return *b ? "yes" : "no";
    if (const auto* s = std::get_if<std::string>(&value.data)) return *s;
    if (const auto* r = std::get_if<Ref>(&value.data)) return r->id;
    std::string out;
    if (const auto* list = std::get_if<List>(&value.data)) {
        bool first = true;
        for (const Value& item : *list) {
            if (!first) out += ", ";
            first = false;
            out += status_text(item);
        }
    }
    return out;
}

}  // namespace

std::vector<StatusLine> status_lines(const Game& game, const Store& store, std::string_view player,
                                     std::string_view scene) {
    std::vector<StatusLine> out;
    for (const StatusDecl& line : game.status) {
        const std::string_view entity = line.of == "player" ? player : line.of == "scene" ? scene : line.of;
        const Value* value = store.get(entity, line.value);
        if (value == nullptr) continue;
        out.push_back(StatusLine{line.label, std::string(entity), line.value, status_text(*value)});
    }
    return out;
}

}  // namespace engine
