// What the model is sent each turn besides the conversation: the system text and the tools.
#include <string>
#include <utility>
#include <vector>

#include "session_detail.hpp"

namespace engine::session_detail {

namespace {

const char* const kHowToAct =
    "Narrate in your own words. Anything the rules decide, you ask the engine to do with a tool call; "
    "never invent dice or results. If a tool call is rejected, read the reason and try again or narrate "
    "around it.";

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

std::string system_text(const Game& game, const Store& store, const std::string& scene) {
    std::string out = game.storyteller;
    out += "\n\n## Current scene: ";
    out += scene;
    out += '\n';
    if (const Entity* e = store.find(scene)) append_values(out, "", *e);
    out += "\n## State\n";
    for (const std::string& id : store.ids()) {
        if (const Entity* e = store.find(id)) append_values(out, id + ".", *e);
    }
    out += "\n## How to act\n";
    out += kHowToAct;
    out += '\n';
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

}  // namespace engine::session_detail
