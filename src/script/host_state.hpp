// Private to src/script: what the Lua state's allocator, count hook and `engine` functions share
// with ScriptHost (BRIEF-S1-06). Each load and each run has a state of its own, with a HostState of
// its own that lives as long as the state (BRIEF-S5-01).
//
// Lua raises errors with longjmp. On Linux that skips C++ destructors; on Windows x64 (MinGW-w64)
// it unwinds through C++ frames and can call std::terminate in a noexcept one. So every C++ frame
// a Lua error can cross (an `engine` function, the count hook, a protected body run by
// ScriptHost) holds no object with a destructor, opens no try block around a Lua call, and is
// not noexcept. C++ work happens in a separate function that catches everything and returns
// before any Lua call that can raise.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <lua.hpp>

#include "engine/dice.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"

namespace engine::script {

// One state, of one load or one run; Lua raises "not enough memory" beyond it.
constexpr std::size_t kMemoryLimit = std::size_t{16} * 1024 * 1024;
// Per load, and per part of a run (its top level, then its `run`), counted by a hook every
// kHookInterval instructions.
constexpr std::int64_t kInstructionLimit = 1000000;
constexpr int kHookInterval = 1000;

struct HostState {
    std::size_t allocated = 0;      // bytes the Lua state holds now; never above kMemoryLimit
    std::int64_t instructions = 0;  // executed by the current load, top level or `run`

    // Set only while ScriptHost::run calls the script's `run`.
    Store* store = nullptr;
    Dice* dice = nullptr;
    std::vector<RollRecord>* rolls = nullptr;
    std::optional<DiceError> dice_error;  // the first DiceError of this run, rethrown by run
    // engine.roll calls this run has made, a refused call included: the limit on a run's rolls
    // counts calls, so a __close handler cannot roll once more after a refused call. run zeroes it.
    std::size_t roll_calls = 0;

    // True while an `engine` function does its C++ work, which holds pointers into the store or
    // the rolls, so a nested engine call is refused instead of changing them. Scripts have no
    // finalizers, so none should ever arrive; this makes sure of it (engine_lib.cpp).
    bool in_engine_call = false;
    std::string message;  // the reason an `engine` function is about to raise
};

// The HostState of a state made by ScriptHost; a pointer to it is kept in the state's extra space.
inline HostState& host_state(lua_State* L) {
    return **static_cast<HostState**>(lua_getextraspace(L));
}

// Pushes what scripts see as `engine`: a read-only userdata whose __index is the table of engine
// functions (engine_lib.cpp).
void push_engine_library(lua_State* L);

}  // namespace engine::script
