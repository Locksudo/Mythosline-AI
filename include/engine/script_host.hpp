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

// Runs Lua 5.5 scripts in a sandbox (design section 6). Each load and each run has a Lua state of
// its own, opened for it and closed when it ends, however it ends (D-028): between calls the host
// keeps only each script's path, source and the parameter names of its `run`, so nothing a load or a
// run does (a global, a top-level local, a change to a library table) reaches a later load or run.
class ScriptHost {
public:
    ScriptHost();
    ~ScriptHost();
    ScriptHost(ScriptHost&&) noexcept;
    ScriptHost& operator=(ScriptHost&&) noexcept;
    ScriptHost(const ScriptHost&) = delete;
    ScriptHost& operator=(const ScriptHost&) = delete;

    // Compiles `source` and runs its top level in its own sandboxed environment, in a state of its
    // own. Returns problems: syntax errors, errors while running the top level, or no global
    // function `run`. A load that fails leaves `path` unloaded.
    std::vector<Problem> load(const std::string& path, const std::string& source);

    // Parameter names of the script's `run` function, in the order written, as read at load.
    // Empty if not loaded.
    std::vector<std::string> run_params(const std::string& path) const;

    // In a new state, compiles the script and runs its top level again, then calls `run`, passing
    // args[name] for each parameter name. Opens a store transaction first, commits on success and
    // rolls back on any error. Rethrows DiceError from a roll after rolling back.
    ActionOutcome run(const std::string& path, const std::map<std::string, Value>& args,
                      Store& store, Dice& dice);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace engine
