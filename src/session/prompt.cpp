// What the model is sent besides the conversation (the system text, the tools and a turn's opening
// block), what a summary call is sent, and the cautious estimate of their size (BRIEF-S2-05).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

const char* const kHowToAct =
    "Narrate in your own words. Anything the rules decide, you ask the engine to do with a tool call; "
    "never invent dice or results. If a tool call is rejected, read the reason and try again or narrate "
    "around it.";

// Follows kHowToAct (D-034): the state now replaces the start, and both win over the summary.
const char* const kStateWins =
    " The state given at the start of each turn replaces any value above that it names, and the story so far is a "
    "summary in your own words: where it disagrees with the state, the state is right.";

const char* const kNothingYet = "(Nothing yet: every earlier turn follows in full.)";
const char* const kNothingChanged = "(Nothing has changed since the session began.)";

const char* const kFoldInstructions =
    "Fold the turns below into the story so far. Write the new story so far in a few short paragraphs, in the past "
    "tense: who did what, what was agreed, promised, learned or left unresolved. Leave out dice, numbers and any value "
    "the engine keeps in the state; they are given to you exactly every turn. Do not call any tool. Reply with the new "
    "story so far and nothing else.";
const char* const kNothingFoldedYet = "(Nothing yet.)";

const char* const kSetValueIntro =
    "Set a value that no rule decides, as you judge the story calls for, such as a character's attitude. "
    "Give the entity's ID in 'entity', the value's name in 'value', and the new value written out in "
    "'to', such as 2, true or wary. The values you may set: ";

// "<prefix><name> = <to_display>\n" for every value of `e`, in name order.
void append_values(std::string& out, const std::string& prefix, const Entity& e) {
    for (const auto& [name, value] : e.values) {
        out += prefix;
        out += name;
        out += " = ";
        out += to_display(value);
        out += '\n';
    }
}

// `text` as it is, then a line break unless it already ends in one, so that every line ends in '\n'.
void append_body(std::string& out, const std::string& text) {
    out += text;
    if (text.empty() || text.back() != '\n') out += '\n';
}

// The entity of Game::entities (sorted by ID) with this ID, or null.
const Entity* initial_entity(const Game& game, const std::string& id) {
    const auto at = std::lower_bound(game.entities.begin(), game.entities.end(), id,
                                     [](const Entity& e, const std::string& key) { return e.id < key; });
    return at != game.entities.end() && at->id == id ? &*at : nullptr;
}

// "integer from -3 to 3", "integer, at least 0", "boolean" and so on.
std::string describe(const ValueDecl& decl) {
    std::string out = kind_name(decl.kind);
    if (decl.kind != ValueKind::Integer) return out;
    if (decl.min && decl.max) return out + " from " + std::to_string(*decl.min) + " to " + std::to_string(*decl.max);
    if (decl.min) return out + ", at least " + std::to_string(*decl.min);
    if (decl.max) return out + ", at most " + std::to_string(*decl.max);
    return out;
}

ValueDecl parameter(std::string name, ValueKind kind) {
    ValueDecl decl;
    decl.name = std::move(name);
    decl.kind = kind;
    return decl;
}

}  // namespace

bool is_writable(const ValueDecl& decl) {
    return decl.storyteller && decl.kind != ValueKind::List;
}

std::string system_text(const Game& game) {
    std::string out = game.storyteller;
    out += "\n\n## The setting when the session began\n";
    for (const Entity& e : game.entities) append_values(out, e.id + ".", e);
    out += "\n## How to act\n";
    out += kHowToAct;
    out += kStateWins;
    out += '\n';
    return out;
}

std::string opening_block(const Game& game, const Store& store, const std::string& scene, const std::string& summary) {
    std::string out = "## Current scene: ";
    out += scene;
    out += '\n';
    if (const Entity* e = store.find(scene)) append_values(out, "", *e);
    out += "\n## The story so far\n";
    append_body(out, summary.empty() ? std::string(kNothingYet) : summary);
    out += "\n## The state now\n";
    bool changed = false;
    for (const std::string& id : store.ids()) {
        const Entity* now = store.find(id);
        if (now == nullptr) continue;
        const Entity* start = initial_entity(game, id);
        for (const auto& [name, value] : now->values) {
            if (start != nullptr) {
                const auto was = start->values.find(name);
                if (was != start->values.end() && was->second == value) continue;
            }
            out += id;
            out += '.';
            out += name;
            out += " = ";
            out += to_display(value);
            out += '\n';
            changed = true;
        }
    }
    if (!changed) {
        out += kNothingChanged;
        out += '\n';
    }
    return out;
}

std::string fold_prompt(const std::string& summary, const std::vector<std::pair<std::string, std::string>>& transcript,
                        std::size_t from, std::size_t count) {
    std::string out = kFoldInstructions;
    out += "\n\n## The story so far\n";
    append_body(out, summary.empty() ? std::string(kNothingFoldedYet) : summary);
    out += "\n## The turns to fold\n";
    for (std::size_t i = from; i < from + count && i < transcript.size(); ++i) {
        const auto& [player, narration] = transcript[i];
        out += "### Turn ";
        out += std::to_string(i + 1);
        out += "\nPlayer: ";
        append_body(out, player);
        out += "Storyteller: ";
        append_body(out, narration.empty() ? std::string(kNoNarration) : narration);
    }
    return out;
}

std::vector<ToolDef> tool_defs(const Game& game) {
    std::vector<ToolDef> tools;
    for (const auto& [id, action] : game.actions) {
        ToolDef tool;
        tool.name = id;
        tool.description = action.description;
        for (const auto& [name, decl] : action.params) tool.params.push_back(decl);
        tools.push_back(std::move(tool));
    }

    std::string writable;
    for (const auto& [kind, schema] : game.schema.kinds) {
        for (const auto& [name, decl] : schema.values) {
            if (!is_writable(decl)) continue;
            if (!writable.empty()) writable += ", ";
            writable += kind + "." + name + " (" + describe(decl) + ")";
        }
    }
    if (!writable.empty()) {
        ToolDef tool;
        tool.name = std::string(kSetValue);
        tool.description = kSetValueIntro + writable + ".";
        tool.params.push_back(parameter("entity", ValueKind::Reference));
        tool.params.push_back(parameter("value", ValueKind::Text));
        tool.params.push_back(parameter("to", ValueKind::Text));
        tools.push_back(std::move(tool));
    }
    return tools;
}

std::int64_t estimate_bytes(std::size_t bytes) {
    return static_cast<std::int64_t>(bytes / 3 + (bytes % 3 != 0 ? 1 : 0));
}

std::int64_t estimate(std::string_view text) {
    return estimate_bytes(text.size());
}

std::int64_t estimate(const std::vector<Message>& messages) {
    std::int64_t total = 0;
    for (const Message& m : messages) {
        for (const Block& block : m.blocks) {
            if (const auto* text = std::get_if<TextBlock>(&block)) total += estimate(text->text);
        }
    }
    return total;
}

std::int64_t estimate(const std::vector<ToolDef>& tools) {
    std::int64_t total = 0;
    for (const ToolDef& tool : tools) total += 50 + estimate(tool.name) + estimate(tool.description);
    return total;
}

}  // namespace engine::session_detail
