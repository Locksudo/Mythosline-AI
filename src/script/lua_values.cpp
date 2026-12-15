#include "lua_values.hpp"

#include <climits>
#include <cmath>
#include <cstddef>
#include <utility>
#include <variant>

#include <json.hpp>

namespace engine::script {

namespace {

// Tables nested more than this deep are not sent to the model; this also stops a table that
// contains itself.
constexpr int kMaxJsonDepth = 8;

enum class Shape { Sequence, Strings, Other };

// Classifies the table at `idx` by its keys, using lua_next only: exactly 1..n (`length` = n,
// the empty table included), all strings, or anything else. Leaves the stack as it found it.
Shape table_shape(lua_State* L, int idx, lua_Integer& length) {
    idx = lua_absindex(L, idx);
    lua_Integer count = 0;
    lua_Integer max = 0;
    bool integers = true;
    bool strings = true;
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        lua_pop(L, 1);  // the value; the key stays for lua_next
        ++count;
        if (lua_isinteger(L, -1)) {
            strings = false;
            const lua_Integer k = lua_tointeger(L, -1);
            if (k < 1) integers = false;
            if (k > max) max = k;
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            integers = false;
        } else {
            integers = false;
            strings = false;
        }
    }
    length = count;
    if (integers && max == count) return Shape::Sequence;
    if (strings) return Shape::Strings;
    return Shape::Other;
}

std::string expected(ValueKind kind, lua_State* L, int idx) {
    return std::string("expected ") + (kind == ValueKind::Integer ? "an " : "a ") + kind_name(kind) +
           ", got " + luaL_typename(L, idx);
}

std::string string_at(lua_State* L, int idx) {
    std::size_t len = 0;
    const char* s = lua_tolstring(L, idx, &len);  // only called on strings, so nothing is converted
    return std::string(s, len);
}

// A scalar of `kind` (not a list).
std::string to_scalar(lua_State* L, int idx, ValueKind kind, Value& out) {
    const int type = lua_type(L, idx);
    switch (kind) {
        case ValueKind::Integer:
            if (type == LUA_TNUMBER) {
                std::int64_t n = 0;
                std::string reason = to_integer(L, idx, n);
                if (reason.empty()) out = Value{n};
                return reason;
            }
            break;
        case ValueKind::Boolean:
            if (type == LUA_TBOOLEAN) {
                out = Value{lua_toboolean(L, idx) != 0};
                return "";
            }
            break;
        case ValueKind::Text:
            if (type == LUA_TSTRING) {
                out = Value{string_at(L, idx)};
                return "";
            }
            break;
        case ValueKind::Reference:
            if (type == LUA_TSTRING) {
                out = Value{Ref{string_at(L, idx)}};
                return "";
            }
            break;
        case ValueKind::List:
            return "a list cannot contain a list";
    }
    return expected(kind, L, idx);
}

std::string to_list(lua_State* L, int idx, const std::optional<ValueKind>& items, Value& out) {
    idx = lua_absindex(L, idx);
    if (lua_type(L, idx) != LUA_TTABLE) return expected(ValueKind::List, L, idx);
    lua_Integer n = 0;
    if (table_shape(L, idx, n) != Shape::Sequence) {
        return "expected a list, got a table whose keys are not 1 to n";
    }
    List list;
    list.reserve(static_cast<std::size_t>(n));
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, idx, i);
        Value element;
        std::string reason = to_element(L, -1, items, element);
        lua_pop(L, 1);
        if (!reason.empty()) return "element " + std::to_string(i) + ": " + reason;
        list.push_back(std::move(element));
    }
    out = Value{std::move(list)};
    return "";
}

bool json_of(lua_State* L, int idx, int depth, nlohmann::json& out);

bool json_of_table(lua_State* L, int idx, int depth, nlohmann::json& out) {
    if (depth >= kMaxJsonDepth) return false;
    if (!lua_checkstack(L, 3)) return false;
    lua_Integer n = 0;
    switch (table_shape(L, idx, n)) {
        case Shape::Sequence: {
            out = nlohmann::json::array();
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, idx, i);
                nlohmann::json element;
                const bool ok = json_of(L, lua_gettop(L), depth + 1, element);
                lua_pop(L, 1);
                if (!ok) return false;
                out.push_back(std::move(element));
            }
            return true;
        }
        case Shape::Strings: {
            out = nlohmann::json::object();  // a std::map, so keys come out in byte order
            lua_pushnil(L);
            while (lua_next(L, idx) != 0) {
                nlohmann::json element;
                if (!json_of(L, lua_gettop(L), depth + 1, element)) {
                    lua_pop(L, 2);
                    return false;
                }
                out[string_at(L, -2)] = std::move(element);
                lua_pop(L, 1);
            }
            return true;
        }
        case Shape::Other:
            break;
    }
    return false;
}

bool json_of(lua_State* L, int idx, int depth, nlohmann::json& out) {
    switch (lua_type(L, idx)) {
        case LUA_TNIL:
            out = nullptr;
            return true;
        case LUA_TBOOLEAN:
            out = lua_toboolean(L, idx) != 0;
            return true;
        case LUA_TNUMBER: {
            if (lua_isinteger(L, idx)) {
                out = static_cast<std::int64_t>(lua_tointeger(L, idx));
                return true;
            }
            const double d = static_cast<double>(lua_tonumber(L, idx));
            if (!std::isfinite(d)) return false;
            out = d;
            return true;
        }
        case LUA_TSTRING:
            out = string_at(L, idx);
            return true;
        case LUA_TTABLE:
            return json_of_table(L, idx, depth, out);
        default:
            return false;
    }
}

}  // namespace

void push_value(lua_State* L, const Value& v) {
    if (const auto* i = std::get_if<std::int64_t>(&v.data)) {
        lua_pushinteger(L, static_cast<lua_Integer>(*i));
    } else if (const auto* b = std::get_if<bool>(&v.data)) {
        lua_pushboolean(L, *b ? 1 : 0);
    } else if (const auto* s = std::get_if<std::string>(&v.data)) {
        lua_pushlstring(L, s->data(), s->size());
    } else if (const auto* r = std::get_if<Ref>(&v.data)) {
        lua_pushlstring(L, r->id.data(), r->id.size());
    } else if (const auto* list = std::get_if<List>(&v.data)) {
        luaL_checkstack(L, 2, "list too deep");
        const std::size_t size = list->size();
        lua_createtable(L, size > INT_MAX ? 0 : static_cast<int>(size), 0);
        lua_Integer n = 0;
        for (const Value& element : *list) {
            push_value(L, element);
            lua_rawseti(L, -2, ++n);
        }
    }
}

std::string to_integer(lua_State* L, int idx, std::int64_t& out) {
    if (lua_type(L, idx) != LUA_TNUMBER) return expected(ValueKind::Integer, L, idx);
    int isnum = 0;
    const lua_Integer n = lua_tointegerx(L, idx, &isnum);  // accepts a float only if it is integral
    if (isnum == 0) return "expected an integer";
    out = static_cast<std::int64_t>(n);
    return "";
}

std::string to_value(lua_State* L, int idx, const ValueDecl& decl, Value& out) {
    if (decl.kind == ValueKind::List) return to_list(L, idx, decl.items, out);
    return to_scalar(L, idx, decl.kind, out);
}

std::string to_element(lua_State* L, int idx, const std::optional<ValueKind>& items, Value& out) {
    if (items) return to_scalar(L, idx, *items, out);
    switch (lua_type(L, idx)) {
        case LUA_TNUMBER:
            return to_scalar(L, idx, ValueKind::Integer, out);
        case LUA_TBOOLEAN:
            return to_scalar(L, idx, ValueKind::Boolean, out);
        case LUA_TSTRING:
            return to_scalar(L, idx, ValueKind::Text, out);
        default:
            return std::string("expected an integer, a boolean or a text, got ") + luaL_typename(L, idx);
    }
}

std::string to_values(lua_State* L, int idx, const KindSchema& kind, std::map<std::string, Value>& out) {
    idx = lua_absindex(L, idx);
    // lua_next visits keys in an order that can follow memory addresses, so every value is
    // converted on the way and the reasons are kept by key; the first in byte order is given after.
    std::string bad_key;  // the type of the first key that is not a string, in byte order
    std::map<std::string, std::string> reasons;
    std::map<std::string, Value> converted;
    lua_pushnil(L);
    while (lua_next(L, idx) != 0) {
        // The key is at -2 and the value at -1. A key is read as a string only when it is one,
        // since converting it in place would break lua_next.
        if (lua_type(L, -2) != LUA_TSTRING) {
            const char* type = luaL_typename(L, -2);
            if (bad_key.empty() || bad_key > type) bad_key = type;
        } else {
            std::string name = string_at(L, -2);
            const auto decl = kind.values.find(name);
            if (decl == kind.values.end()) {
                reasons.emplace(name, "'" + name + "' is not a value of kind '" + kind.kind + "'");
            } else {
                Value v;
                std::string reason = to_value(L, -1, decl->second, v);
                if (reason.empty()) {
                    converted.emplace(std::move(name), std::move(v));
                } else {
                    reasons.emplace(name, name + ": " + reason);
                }
            }
        }
        lua_pop(L, 1);  // the value; the key stays for lua_next
    }
    if (!bad_key.empty()) return "the values table's keys must be value names; got " + bad_key;
    if (!reasons.empty()) return reasons.begin()->second;
    out = std::move(converted);
    return "";
}

bool to_json(lua_State* L, int idx, std::string& out) {
    nlohmann::json j;
    if (!json_of(L, lua_absindex(L, idx), 0, j)) return false;
    try {
        out = j.dump();  // throws type_error on a string that is not valid UTF-8
    } catch (const nlohmann::json::type_error&) {
        return false;
    }
    return true;
}

}  // namespace engine::script
