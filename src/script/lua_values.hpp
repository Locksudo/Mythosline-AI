// Private to src/script: conversions between Lua values, engine Values and JSON (BRIEF-S1-06).
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>

#include <lua.hpp>

#include "engine/schema.hpp"
#include "engine/value.hpp"

namespace engine::script {

// Pushes `v`: an integer, a boolean, a string (text and references alike), or a new array table
// for a list. Can raise a Lua memory error, so the caller must hold no C++ object with a
// destructor.
void push_value(lua_State* L, const Value& v);

// The functions below read the Lua stack with raw access only: they call no metamethod and raise
// no Lua error, so they may run inside C++ code that throws. Each returns "" or the reason the
// Lua value does not convert, such as "expected an integer".

// An integer-valued Lua number (2 or 2.0, not 2.5 and not the string "2").
std::string to_integer(lua_State* L, int idx, std::int64_t& out);

// A value of `decl`'s kind: an integer, a boolean, a string for text and references, or an array
// table of elements of kind `decl.items` for a list.
std::string to_value(lua_State* L, int idx, const ValueDecl& decl, Value& out);

// One list element of kind `items`; with no kind, the kind follows the Lua type (a string is text).
std::string to_element(lua_State* L, int idx, const std::optional<ValueKind>& items, Value& out);

// The values table of engine.create (BRIEF-S6-03): the table at `idx`, whose keys name values of
// `kind`, each converted by its declaration as to_value converts engine.set's argument. Returns ""
// and fills `out` (by value name), or the first reason, in this order: a key that is not a string
// ("the values table's keys must be value names; got <type>", naming the first such key's type in
// byte order, as there is no other order to give them); then, in byte order of the keys, a key
// `kind` does not declare ("'<value>' is not a value of kind '<kind>'") or a value that does not
// convert ("<value>: <reason>"). The table's metatable is not consulted.
std::string to_values(lua_State* L, int idx, const KindSchema& kind, std::map<std::string, Value>& out);

// The script's return value as compact JSON: nil gives null; booleans, integers and strings as
// themselves; other finite numbers as JSON numbers; a table whose keys are exactly 1..n (an empty
// one included) an array; a table whose keys are all strings an object with sorted keys. Returns
// false for anything else: functions and other types, mixed tables, tables nested more than 8
// deep, NaN or infinity, and strings that are not valid UTF-8. May throw std::bad_alloc.
bool to_json(lua_State* L, int idx, std::string& out);

}  // namespace engine::script
