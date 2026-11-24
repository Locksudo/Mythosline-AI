// The `engine` table scripts see (BRIEF-S1-06): get, set, adjust, add, remove and roll, behind a
// read-only userdata. Each function checks its Lua arguments, does its C++ work in `guarded`
// (which catches everything and leaves no C++ object alive), and only then pushes results or
// raises.
//
// HostState::in_engine_call is set only for the C++ work, and cleared before any Lua call that can
// raise: a memory error while pushing a result would otherwise leave it set, and a __close
// handler run while that error unwinds would have its engine calls refused, its refusal then
// replacing the real error. Pushing reads the store and the rolls with the flag clear; that is
// safe because no script code can run meanwhile, as scripts have no finalizers (setmetatable in
// script_host.cpp refuses __gc) and the count hook fires only between Lua instructions.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "host_state.hpp"
#include "lua_values.hpp"

namespace engine::script {

namespace {

// Refuses a call outside ScriptHost::run, or one made while another engine function does its C++
// work; then marks the call as running. Call only after the arguments are checked and before any
// C++ object exists.
HostState& enter(lua_State* L, const char* name) {
    HostState& h = host_state(L);
    if (h.in_engine_call) {
        luaL_error(L, "engine.%s cannot be called while another engine function runs", name);
    }
    if (h.store == nullptr) luaL_error(L, "engine.%s can only be called while an action runs", name);
    h.in_engine_call = true;
    return h;
}

// Runs `work`, which returns "" or a reason; returns whether it succeeded. On failure the reason
// (or the exception's text) is in h.message, and a DiceError is remembered for run to rethrow.
template <typename Work>
bool guarded(HostState& h, Work&& work) {
    try {
        std::string reason = work();
        if (reason.empty()) return true;
        h.message = std::move(reason);
        return false;
    } catch (const DiceError& e) {
        if (!h.dice_error) h.dice_error.emplace(e);
        try {
            h.message = e.what();
        } catch (...) {
            h.message.clear();
        }
    } catch (const std::exception& e) {
        try {
            h.message = e.what();
        } catch (...) {
            h.message.clear();
        }
    } catch (...) {
        h.message.clear();
    }
    return false;
}

// Raises h.message as a Lua error, with the script's "path:line: " in front.
int raise(lua_State* L, HostState& h) {
    h.in_engine_call = false;
    luaL_where(L, 1);
    if (h.message.empty()) {
        lua_pushliteral(L, "out of memory");
    } else {
        lua_pushlstring(L, h.message.data(), h.message.size());
    }
    lua_concat(L, 2);
    return lua_error(L);
}

std::string_view arg_string(lua_State* L, int arg) {
    std::size_t len = 0;
    const char* s = luaL_checklstring(L, arg, &len);
    return std::string_view(s, len);
}

// The store's wording for an entity or value that does not exist (as Store::apply words it).
std::string missing(const Store& store, std::string_view id, std::string_view value) {
    const std::string where = std::string(id) + "." + std::string(value) + ": ";
    if (store.find(id) == nullptr) return where + "unknown entity '" + std::string(id) + "'";
    return where + "'" + std::string(value) + "' is not a value of '" + std::string(id) + "'";
}

// engine.get(id, value)
int l_get(lua_State* L) {
    const std::string_view id = arg_string(L, 1);
    const std::string_view value = arg_string(L, 2);
    HostState& h = enter(L, "get");
    const Value* found = nullptr;
    const bool ok = guarded(h, [&]() -> std::string {
        found = h.store->get(id, value);
        return found != nullptr ? std::string() : missing(*h.store, id, value);
    });
    if (!ok) return raise(L, h);
    h.in_engine_call = false;
    push_value(L, *found);
    return 1;
}

// Converts argument 3 for `op` from the declaration of op.entity's kind. With no declaration the
// argument is not read: the store refuses the operation for an unknown entity or value.
std::string convert_arg(lua_State* L, const Store& store, Op& op) {
    const Entity* entity = store.find(op.entity);
    const ValueDecl* decl = entity != nullptr ? store.schema().find(entity->kind, op.value) : nullptr;
    if (decl == nullptr) return "";
    std::string reason;
    switch (op.type) {
        case OpType::Set:
            reason = to_value(L, 3, *decl, op.arg);
            break;
        case OpType::Adjust: {
            std::int64_t n = 0;
            reason = to_integer(L, 3, n);
            if (reason.empty()) op.arg = Value{n};
            break;
        }
        case OpType::Add:
        case OpType::Remove:
            reason = to_element(L, 3, decl->items, op.arg);
            break;
    }
    if (reason.empty()) return "";
    return op.entity + "." + op.value + ": " + reason;
}

int apply_op(lua_State* L, OpType type, const char* name) {
    const std::string_view id = arg_string(L, 1);
    const std::string_view value = arg_string(L, 2);
    luaL_checkany(L, 3);
    HostState& h = enter(L, name);
    const bool ok = guarded(h, [&]() -> std::string {
        Op op;
        op.type = type;
        op.entity = std::string(id);
        op.value = std::string(value);
        std::string reason = convert_arg(L, *h.store, op);
        if (!reason.empty()) return reason;
        return h.store->apply(op);
    });
    if (!ok) return raise(L, h);
    h.in_engine_call = false;
    return 0;
}

int l_set(lua_State* L) {
    return apply_op(L, OpType::Set, "set");
}

int l_adjust(lua_State* L) {
    return apply_op(L, OpType::Adjust, "adjust");
}

int l_add(lua_State* L) {
    return apply_op(L, OpType::Add, "add");
}

int l_remove(lua_State* L) {
    return apply_op(L, OpType::Remove, "remove");
}

// Dice::roll's limits, as the comment on Dice::roll in include/engine/dice.hpp (lines 40-41)
// states them. dice.hpp exposes no constants, so they are repeated here; keep them equal.
constexpr lua_Integer kMaxDiceCount = 100;
constexpr lua_Integer kMinDiceSides = 2;
constexpr lua_Integer kMaxDiceSides = 1000;

// Kale's limits from DESIGN.md section 6 (Kale, 2026-11-24): a roll's tag is at most
// kMaxTagBytes bytes, and one run makes at most kMaxRollsPerRun rolls: its engine.roll call
// kMaxRollsPerRun + 1, and every later one, is refused (a roll of 0 dice counts).
constexpr std::size_t kMaxTagBytes = 64;
constexpr std::size_t kMaxRollsPerRun = 1000;

// engine.roll(count, sides [, tag])
int l_roll(lua_State* L) {
    // Counted before anything can raise, so a refused call counts too (HostState::roll_calls).
    const std::size_t call = ++host_state(L).roll_calls;
    const lua_Integer count = luaL_checkinteger(L, 1);
    const lua_Integer sides = luaL_checkinteger(L, 2);
    std::size_t tag_len = 0;
    const char* tag = luaL_optlstring(L, 3, "", &tag_len);
    // A count or sides outside Dice's ranges is the script's mistake, so it is a Lua error with
    // Dice's wording, count first as Dice checks it, and the full value even beyond int. A tag
    // that is too long, and a call beyond the run's limit, are the script's mistakes too. Each is
    // refused before any die is drawn or any roll recorded. A DiceError from Dice::roll itself
    // (a list that runs out, or a listed value outside 1..sides) is still rethrown by run.
    if (count < 0 || count > kMaxDiceCount) {
        return luaL_error(L, "dice count %I is outside 0..%I", static_cast<LUAI_UACINT>(count),
                          static_cast<LUAI_UACINT>(kMaxDiceCount));
    }
    if (sides < kMinDiceSides || sides > kMaxDiceSides) {
        return luaL_error(L, "dice sides %I is outside %I..%I", static_cast<LUAI_UACINT>(sides),
                          static_cast<LUAI_UACINT>(kMinDiceSides), static_cast<LUAI_UACINT>(kMaxDiceSides));
    }
    if (tag_len > kMaxTagBytes) {
        return luaL_error(L, "dice tag of %I bytes is above the maximum %I", static_cast<LUAI_UACINT>(tag_len),
                          static_cast<LUAI_UACINT>(kMaxTagBytes));
    }
    HostState& h = enter(L, "roll");
    const bool ok = guarded(h, [&]() -> std::string {
        // A refusal is raised by `raise`, which clears the mark of a running call first.
        if (call > kMaxRollsPerRun) {
            return "dice roll " + std::to_string(call) + " of this run is above the maximum " +
                   std::to_string(kMaxRollsPerRun);
        }
        const int c = static_cast<int>(count);
        const int s = static_cast<int>(sides);
        std::vector<int> dice = h.dice->roll(c, s);
        h.rolls->push_back(RollRecord{c, s, std::string(tag, tag_len), std::move(dice)});
        return "";
    });
    if (!ok) return raise(L, h);
    h.in_engine_call = false;
    const std::vector<int>& dice = h.rolls->back().dice;
    lua_createtable(L, static_cast<int>(dice.size()), 0);
    for (std::size_t i = 0; i < dice.size(); ++i) {
        lua_pushinteger(L, dice[i]);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}

// __newindex of what scripts see as `engine`: every assignment to it is refused.
int refuse_assignment(lua_State* L) {
    return luaL_error(L, "the engine table is read-only");
}

}  // namespace

void push_engine_library(lua_State* L) {
    static const luaL_Reg functions[] = {
        {"get", l_get},       {"set", l_set},       {"adjust", l_adjust}, {"add", l_add},
        {"remove", l_remove}, {"roll", l_roll},     {nullptr, nullptr},
    };
    // Scripts see a full userdata, not the table: rawget, rawset and setmetatable take only
    // tables, an assignment reaches __newindex, and __metatable hides the metatable, so no
    // script can reach the real table or change what its functions mean for another script.
    // There is no __pairs, as one would hand the real table to the script; pairs(engine) fails
    // at its first step, as next takes only tables.
    lua_newuserdatauv(L, 0, 0);
    lua_createtable(L, 0, 3);
    luaL_newlib(L, functions);
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, &refuse_assignment);
    lua_setfield(L, -2, "__newindex");
    lua_pushboolean(L, 0);
    lua_setfield(L, -2, "__metatable");
    lua_setmetatable(L, -2);
}

}  // namespace engine::script
