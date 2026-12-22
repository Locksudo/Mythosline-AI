// include/engine/schema.hpp
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>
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
    // From stage six (design section 8); values only, never set for parameters.
    bool alias = false;                     // text values and lists of texts: the look-up matches its words
    std::optional<std::int64_t> max_length{}; // text values: most characters (code points), at least 1
    std::optional<std::int64_t> max_items{};  // lists: most items, at least 0
};

// The schema of one kind of entity, from rules/schema/<kind>.toml.
// From stage six its file's top level may also name some of its own values (design section 8).
struct KindSchema {
    std::string kind;                         // "character"
    std::map<std::string, ValueDecl> values;  // by value name
    std::vector<std::string> order{};  // its usable values' names, in the order its file declares them
    bool creatable = false;          // `creatable = true`: the Storyteller's engine.create may make it
    bool indexed = true;             // false for `index = false`: no index line at all
    std::string index{};               // `index = "<value>"`: the text value giving its index line; empty: the ID alone
    std::string pronoun{};             // `pronoun = "<value>"`: a text value; empty if not named
    std::string voice{};               // `voice = "<value>"`: a text value; empty if not named
    std::string fade{};                // `fade = "<value>"`: a boolean value; empty if not named
    std::string seen_through{};        // `seen_through = "<value>"`: a list of references on player characters; empty if not named
};

struct Schema {
    std::map<std::string, KindSchema> kinds;  // by kind
    const ValueDecl* find(std::string_view kind, std::string_view value) const;  // nullptr if undeclared
    // From stage seven (design section 8, D-105): the IDs of the experience's actions, such as
    // "action.check", which a reference may name though no action is in the store. build_game fills it
    // in; a Schema made by hand has none unless it is given some.
    std::set<std::string, std::less<>> actions{};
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
