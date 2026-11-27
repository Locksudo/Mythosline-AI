// include/engine/schema.hpp
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "engine/problem.hpp"
#include "engine/value.hpp"

namespace engine {

// Who may see a value or an action (design section 17). The Storyteller sees everything.
enum class Audience {
    Everyone,     // every player
    Owner,        // the player whose player character holds it (for an action, the one its owner
                  // parameter names), and no other player
    Storyteller,  // no player at all
};

// Declaration of one value of an entity kind, or of one parameter of an action.
struct ValueDecl {
    std::string name;                     // "hunger", or an entity ID such as "attribute.charisma"
    ValueKind kind = ValueKind::Integer;
    std::optional<std::int64_t> min;      // integers only
    std::optional<std::int64_t> max;      // integers only
    std::optional<ValueKind> items;       // lists only: Integer, Boolean, Text or Reference
    std::optional<Value> default_value;   // values only; never set for parameters
    bool storyteller = false;             // values only: the Storyteller may set it directly
    SourcePos pos;                        // where it is declared
    // Values only: who may see the value. Its own `audience`, else its schema file's top-level
    // `audience`, else Everyone. Always Everyone for a parameter.
    Audience audience = Audience::Everyone;
};

// The schema of one kind of entity, from rules/schema/<kind>.toml.
struct KindSchema {
    std::string kind;                         // "character"
    std::map<std::string, ValueDecl> values;  // by value name
};

struct Schema {
    std::map<std::string, KindSchema> kinds;  // by kind
    const ValueDecl* find(std::string_view kind, std::string_view value) const;  // nullptr if undeclared
};

// An action the model can invoke with a tool call (design section 10).
struct ActionDecl {
    std::string id;                           // "action.check"
    std::string description;                  // shown to the model
    std::string script;                       // relative path of its Lua file: "rules/actions/check.lua"
    std::map<std::string, ValueDecl> params;  // by parameter name; every parameter is required
    SourcePos pos;                            // position of the `script` key
    Audience audience = Audience::Everyone;  // who may see an applied call to it: its `audience`, else Everyone
    std::string owner;                       // audience Owner only: the name of the reference parameter
                                             // that names the character whose player sees it; else empty
};

}  // namespace engine
