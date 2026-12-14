// Tests that every load and every run of a script starts from nothing (BRIEF-S5-01, D-028): a global
// or a top-level local written by one run is gone in the next; a change to a library table or to
// the strings' metatable, made in a run or in a top level at load, reaches no later load or run; a
// run that fails, or rolls back after a DiceError, is followed by one that starts afresh; a run
// that reaches the memory limit fails the same way every time, whatever ran before it in the host;
// and run_params is what was read at load.
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace script_test;

namespace {

ActionOutcome run_plain(ScriptHost& host, const std::string& path, Store& store,
                        const std::map<std::string, Value>& args = {}) {
    Dice none = Dice::from_list({});
    return host.run(path, args, store, none);
}

// 1. A global that `run` creates as 0 when it is nil, adds 1 to and returns.
void test_global_is_gone() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/counter.lua", R"(function run()
  if counter == nil then counter = 0 end
  counter = counter + 1
  return counter
end
)");
    for (int i = 0; i < 3; ++i) {
        const ActionOutcome out = run_plain(host, "rules/counter.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, "1");
    }
}

// 2. A top-level local that `run` adds 1 to and returns.
void test_top_level_local_is_gone() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/local.lua", R"(local n = 0
function run()
  n = n + 1
  return n
end
)");
    for (int i = 0; i < 3; ++i) {
        const ActionOutcome out = run_plain(host, "rules/local.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, "1");
    }
}

// What a script finds in the libraries and in the strings' metatable, as JSON: each field is what
// the sandbox sets up when nothing has changed them.
const char* const kWitness = R"(-- Fails at load if the libraries are not as the sandbox sets them up.
assert(string.upper("abc") == "ABC", "string.upper was changed")
assert(table.extra == nil and table.count == nil, "table was changed")
assert(math.floor(2.5) == 2, "math.floor was changed")
assert(getmetatable("").__index == string and ("abc"):len() == 3, "the strings' metatable was changed")
assert(("10" + 1) == 11, "the strings' arithmetic was changed")
function run()
  local mt = getmetatable("")
  return {
    upper = string.upper("abc"),
    extra = type(table.extra),
    count = type(table.count),
    floor = math.floor(2.5),
    index = mt.__index == string,
    len = ("abc"):len(),
    add = "10" + 1,
    marked = type(mt.marked),
  }
end
)";
const char* const kWitnessResult =
    R"({"add":11,"count":"nil","extra":"nil","floor":2,"index":true,"len":3,"marked":"nil","upper":"ABC"})";

// 3. `run` changes the library tables and the strings' metatable; a second script run after it,
// and the next run of the first, find them as the sandbox sets them up.
void test_library_changes_in_run_are_gone() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/vandal.lua", R"(function run()
  local mt = getmetatable("")
  local seen = {
    upper = type(string.upper),
    extra = type(table.extra),
    floor = math.floor(2.5),
    index = mt.__index == string,
    marked = type(mt.marked),
  }
  string.upper = nil
  table.extra = "left behind"
  math.floor = function() return 42 end
  mt.__index = { len = function() return -1 end }
  mt.__add = function() return "added" end
  mt.marked = true
  -- The changes hold for the rest of this run.
  assert(string.upper == nil and table.extra == "left behind" and math.floor(2.5) == 42)
  assert(("abc"):len() == -1 and ("10" + 1) == "added")
  return seen
end
)");
    load_ok(host, "rules/witness.lua", kWitness);

    // The sandbox lets a script change the strings' metatable (it has no __metatable field), so
    // that change is shown being undone rather than refused.
    for (int i = 0; i < 3; ++i) {
        ActionOutcome out = run_plain(host, "rules/vandal.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, R"({"extra":"nil","floor":2,"index":true,"marked":"nil","upper":"function"})");
        out = run_plain(host, "rules/witness.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, kWitnessResult);
    }

    // The same witness in a host where nothing else ever ran gives the same result.
    ScriptHost clean;
    load_ok(clean, "rules/witness.lua", kWitness);
    CHECK_EQ(run_plain(clean, "rules/witness.lua", store).result_json, kWitnessResult);
}

// 4. The same changes made by a top level at load: a script loaded after it, and its runs, see the
// libraries unchanged, and so does each run of the first script, whose top level runs again in a
// new state and so starts from the libraries as the sandbox sets them up (table.count is 1, not
// one more for every earlier load or run).
void test_library_changes_at_load_are_gone() {
    Store store = make_store();
    ScriptHost host;
    const char* const vandal = R"(local mt = getmetatable("")
local seen = {
  upper = type(string.upper),
  extra = type(table.extra),
  count = type(table.count),
  floor = math.floor(2.5),
  index = mt.__index == string,
  marked = type(mt.marked),
}
string.upper = nil
table.extra = "left behind"
table.count = (table.count or 0) + 1
math.floor = function() return 42 end
mt.__index = {}
mt.__add = function() return "added" end
mt.marked = true
function run()
  return { seen = seen, count = table.count, upper = type(string.upper), floor = math.floor(2.5) }
end
)";
    const std::string vandal_result =
        R"({"count":1,"floor":42,"seen":{"count":"nil","extra":"nil","floor":2,"index":true,"marked":"nil",)"
        R"("upper":"function"},"upper":"nil"})";
    load_ok(host, "rules/vandal_top.lua", vandal);
    load_ok(host, "rules/witness.lua", kWitness);  // its top level asserts the libraries are unchanged
    // Loading the first script again changes nothing for the second either.
    load_ok(host, "rules/vandal_top.lua", vandal);
    for (int i = 0; i < 3; ++i) {
        ActionOutcome out = run_plain(host, "rules/witness.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, kWitnessResult);
        out = run_plain(host, "rules/vandal_top.lua", store);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, vandal_result);
    }
}

// 5. A run that fails with an error, and one that rolls back after a DiceError, are each followed
// by a run of the same script that succeeds and starts afresh.
void test_fresh_after_a_failure() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/after.lua", R"(function run(fail, roll)
  local fresh = runs == nil and type(string.upper) == "function" and table.extra == nil
  runs = (runs or 0) + 1
  string.upper = nil
  table.extra = true
  engine.adjust("character.marcus", "hunger", 1)
  if roll then engine.roll(3, 10, "planned") end
  if fail then error("planned failure") end
  return { fresh = fresh, runs = runs }
end
)");
    auto run = [&](bool fail, bool roll, Dice& dice) {
        return host.run("rules/after.lua", {{"fail", B(fail)}, {"roll", B(roll)}}, store, dice);
    };
    Dice none = Dice::from_list({});

    ActionOutcome out = run(true, false, none);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/after.lua:8: planned failure");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    out = run(false, false, none);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"({"fresh":true,"runs":1})");
    CHECK_EQ(out.ops.size(), std::size_t{1});
    const std::string after_one = store.digest();
    CHECK(after_one != before);

    // The list holds 2 dice and the script asks for 3: a DiceError, rethrown after rolling back.
    Dice short_list = Dice::from_list({4, 5});
    bool threw = false;
    try {
        run(false, true, short_list);
    } catch (const DiceError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), "the dice list ran out: 3 dice wanted, 2 left");
    }
    CHECK(threw);
    CHECK_EQ(store.digest(), after_one);
    CHECK(!store.in_transaction());

    out = run(false, false, none);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"({"fresh":true,"runs":1})");

    // A run with dice enough, after all that, starts afresh too.
    Dice enough = Dice::from_list({4, 5, 6});
    out = run(false, true, enough);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"fresh":true,"runs":1})");
    CHECK_EQ(out.rolls.size(), std::size_t{1});
}

// 6. A run that reaches the 16 MB memory limit fails with the same error, at the same line, after
// the same rolls, each of three times in a row, whether or not other scripts ran before it in the
// same host. Lua's memory error carries no line, so each roll's tag names the line the run reached:
// the last roll recorded is the last line passed before memory ran out.
const char* const kHoard = R"(function run(character)
  local t = {}
  for i = 1, 500 do
    engine.roll(1, 10, "line 4")
    t[#t + 1] = string.rep("a", 40000) .. i
    engine.roll(1, 10, "line 6")
    t[#t + 1] = { i, tostring(i), i * 2, engine.get(character, "name") .. i }
  end
  return #t
end
)";

ActionOutcome run_hoard(ScriptHost& host, Store& store) {
    Dice dice = Dice::seeded(20261214);
    return host.run("rules/hoard.lua", {{"character", R("character.marcus")}}, store, dice);
}

// Scripts that would leave memory held (litter's globals), library changes and garbage behind if
// they shared a state with the hoard. None changes what the hoard itself calls, so only the memory
// they would hold could move the point at which it fails.
void run_others(ScriptHost& host, Store& store) {
    Dice dice = Dice::seeded(7);
    for (const char* path : {"rules/litter.lua", "rules/vandal.lua", "rules/big.lua"}) {
        const ActionOutcome out = host.run(path, {}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
    }
}

void test_memory_limit_fails_the_same_way() {
    Store store = make_store();
    const std::string before = store.digest();

    // Alone in its host.
    ScriptHost alone;
    load_ok(alone, "rules/hoard.lua", kHoard);
    const ActionOutcome first = run_hoard(alone, store);
    CHECK(!first.ok);
    CHECK_EQ(first.error, "not enough memory");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
    // It fails partway through the loop, well inside the limit on a run's rolls.
    CHECK(first.rolls.size() > 100);
    CHECK(first.rolls.size() < 1000);
    const std::string last_line = first.rolls.empty() ? "" : first.rolls.back().tag;
    std::cout << "script_fresh_state: the memory limit is reached after " << first.rolls.size()
              << " rolls, the last tagged '" << last_line << "'\n";
    for (int i = 0; i < 2; ++i) {
        const ActionOutcome again = run_hoard(alone, store);
        CHECK_EQ(again.ok, false);
        CHECK_EQ(again.error, first.error);
        CHECK(again.rolls == first.rolls);
        CHECK_EQ(again.rolls.size(), first.rolls.size());
        CHECK_EQ(store.digest(), before);
    }

    // After other scripts, loaded before it and run before each of its runs.
    ScriptHost shared;
    load_ok(shared, "rules/litter.lua", R"(junk = {}
for i = 1, 2000 do junk[i] = { tostring(i), string.rep("j", i % 97) } end
function run()
  kept = {}
  for i = 1, 20000 do kept[i] = string.rep("k", i % 131) .. i end
  return #kept
end
)");
    load_ok(shared, "rules/vandal.lua", R"(function run()
  getmetatable("").__index = {}
  table.insert = nil
  math.max = function() return 0 end
end
)");
    load_ok(shared, "rules/big.lua", R"(function run()
  local s = string.rep("y", 8 * 1024 * 1024)
  return #s
end
)");
    load_ok(shared, "rules/hoard.lua", kHoard);
    for (int i = 0; i < 3; ++i) {
        run_others(shared, store);
        const ActionOutcome out = run_hoard(shared, store);
        CHECK_EQ(out.ok, false);
        CHECK_EQ(out.error, first.error);
        CHECK(out.rolls == first.rolls);
        CHECK_EQ(out.rolls.size(), first.rolls.size());
        CHECK_EQ(store.digest(), before);
        CHECK(!store.in_transaction());
    }
}

// 7. A run that redefines `run` inside itself changes neither run_params nor the next run.
void test_run_params_after_redefinition() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/redefine.lua", R"(function run(character, amount)
  function run(other) return "redefined" end
  return amount
end
)");
    const std::vector<std::string> params{"character", "amount"};
    CHECK_EQ(host.run_params("rules/redefine.lua"), params);
    for (const std::int64_t amount : {3, 5}) {
        const ActionOutcome out = run_plain(host, "rules/redefine.lua", store,
                                            {{"character", R("character.marcus")}, {"amount", I(amount)}});
        CHECK(out.ok);
        CHECK_EQ(out.result_json, std::to_string(amount));
        CHECK_EQ(host.run_params("rules/redefine.lua"), params);
    }
}

}  // namespace

int main() {
    test_global_is_gone();
    test_top_level_local_is_gone();
    test_library_changes_in_run_are_gone();
    test_library_changes_at_load_are_gone();
    test_fresh_after_a_failure();
    test_memory_limit_fails_the_same_way();
    test_run_params_after_redefinition();
    return test_result();
}
