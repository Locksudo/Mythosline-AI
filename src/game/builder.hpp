// Private to the game builder: reading values and declarations out of TOML nodes.
#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/value.hpp"

namespace engine::game_detail {

// Every entity ID in the experience, schemas and actions included: what a reference may name.
using IdSet = std::set<std::string, std::less<>>;

// The TOML type of a node as problems name it: integer, float, boolean, string, array or table.
const char* toml_type_name(const Node& node);

// "expected <what>, got <TOML type of node>"
std::string expected(std::string_view what, const Node& node);

// Reads `node` as a TOML integer. Appends "expected a whole number" for a float, or "expected
// integer, got <TOML type>" for anything else, at the node, and returns nullopt for either.
std::optional<std::int64_t> read_integer(const Node& node, std::vector<Problem>& problems);

// Reads `node` as an audience: everyone, owner or storyteller (design section 17). Appends
// "expected text, got <TOML type>" for anything but a string, or "unknown audience '<text>': ..."
// for any other word, at the node, and returns nullopt for either.
std::optional<Audience> read_audience(const Node& node, std::vector<Problem>& problems);

// Reads `node` as a value of the usable declaration `decl`: converts it by the declared kind
// (check 4), resolves every reference against `ids` (check 5) and runs check_value for the range
// (check 6), whose reason is prefixed with `prefix`. Appends a problem for each failure, at the
// node or at the list element, and returns nullopt if there was any. Every element of a list is
// converted and every element that converts is resolved, so no problem hides another.
std::optional<Value> read_value(const Node& node, const ValueDecl& decl, const IdSet& ids,
                                std::string_view prefix, std::vector<Problem>& problems);

// Whose declaration it is: a value of a kind (schema files) or a parameter (action files).
enum class DeclRole { Value, Param };

// One declaration as read from a schema or action file.
struct Declared {
    ValueDecl decl;
    // Values can be checked against it: its kind is known, a list's items are known, and min is
    // not above max. A declaration that is not usable has had its problem reported; values written
    // for it are not checked and are not reported missing, so its one problem is not repeated in
    // every entity file.
    bool usable = false;
    // The declaration writes a default, whether or not the default fits. An entity that leaves the
    // value out is then not reported missing: a default that does not fit is the one problem.
    bool default_given = false;
    // A value's own `audience`, if it names one that is accepted; never set for a parameter. The
    // schema file resolves decl.audience from it and the file's own default.
    std::optional<Audience> audience;
};

// Reads the declaration `node`, named `name`, and appends a problem for everything wrong with it.
// A default is checked like an entity's value (references included), with check_value's reason
// unprefixed. A value's own `audience` goes into Declared::audience, and decl.audience is left
// Everyone for the caller to resolve. `report_missing` is false in a file the loader may have left
// keys out of (a syntax error or a date): a missing `kind` or `items` is then not reported, though
// the declaration is still not usable.
Declared read_decl(const std::string& name, const Node& node, DeclRole role, bool report_missing,
                   const IdSet& ids, std::vector<Problem>& problems);

}  // namespace engine::game_detail
