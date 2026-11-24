// include/engine/script_host.hpp
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "engine/dice.hpp"
#include "engine/problem.hpp"
#include "engine/store.hpp"
#include "engine/value.hpp"

namespace engine {

struct RollRecord {
    int count = 0;
    int sides = 0;
    std::string tag;
    std::vector<int> dice;
    friend bool operator==(const RollRecord&, const RollRecord&) = default;
};

struct ActionOutcome {
    bool ok = false;
    std::string error;              // when !ok: why, with "file:line: " in front when Lua reports a line
    std::string result_json;        // when ok: the script's return value as JSON; "null" if it returned nothing
    std::vector<Op> ops;            // when ok: the operations applied and committed, in order
    std::vector<RollRecord> rolls;  // always: every roll made, in order, even when !ok
};

// Runs Lua 5.5 scripts in a sandbox (design section 6).
class ScriptHost {
public:
    ScriptHost();
    ~ScriptHost();
    ScriptHost(ScriptHost&&) noexcept;
    ScriptHost& operator=(ScriptHost&&) noexcept;
    ScriptHost(const ScriptHost&) = delete;
    ScriptHost& operator=(const ScriptHost&) = delete;

    // Compiles `source` and runs its top level in its own sandboxed environment. Returns problems:
    // syntax errors, errors while running the top level, or no global function `run`.
    std::vector<Problem> load(const std::string& path, const std::string& source);

    // Parameter names of the script's `run` function, in the order written. Empty if not loaded.
    std::vector<std::string> run_params(const std::string& path) const;

    // Calls `run`, passing args[name] for each parameter name. Opens a store transaction first,
    // commits on success and rolls back on any error. Rethrows DiceError from a roll after rolling back.
    ActionOutcome run(const std::string& path, const std::map<std::string, Value>& args,
                      Store& store, Dice& dice);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace engine
