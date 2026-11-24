// Tests for the script host (BRIEF-S1-06): a V5 check and a d20 check over the same engine dice
// call, operations and transactions, refused operations, dice that run out, roll arguments out of
// Dice's ranges, the limits on a roll's tag and on the rolls of one run, loading, run's
// parameters, arguments, and the JSON a script returns.
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace script_test;

namespace {

const std::string kCheckPath = "rules/actions/check.lua";

// A V5 check: the pool is a list of ratings to add up; Hunger of those dice are Hunger dice.
const char* const kV5Check = R"(-- V5: count dice of 6 or more; the engine only tags the Hunger dice.
function run(character, pool, difficulty)
  local dice = 0
  for _, rating in ipairs(pool) do
    dice = dice + engine.get(character, rating)
  end
  local hunger = math.min(engine.get(character, "hunger"), dice)
  local successes = 0
  for _, d in ipairs(engine.roll(dice - hunger, 10)) do
    if d >= 6 then successes = successes + 1 end
  end
  for _, d in ipairs(engine.roll(hunger, 10, "hunger")) do
    if d >= 6 then successes = successes + 1 end
  end
  return { successes = successes, passed = successes >= difficulty }
end
)";

// A d20 check: one twenty-sided die plus a bonus against a target. Same engine call, no V5.
const char* const kD20Check = R"(function run(bonus, target)
  local d = engine.roll(1, 20)[1]
  return { roll = d, total = d + bonus, success = d + bonus >= target }
end
)";

void test_v5_check() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, kCheckPath, kV5Check);
    const std::map<std::string, Value> args = {
        {"character", R("character.marcus")},
        {"pool", L({T("attribute.strength"), T("skill.brawl")})},
        {"difficulty", I(3)},
    };
    const std::string before = store.digest();

    // Strength 3 + Brawl 2 = 5 dice, 2 of them Hunger dice: 7 2 10 | 6 1 is three successes.
    Dice dice = Dice::from_list({7, 2, 10, 6, 1});
    ActionOutcome out = host.run(kCheckPath, args, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"({"passed":true,"successes":3})");
    CHECK_EQ(out.rolls.size(), std::size_t{2});
    if (out.rolls.size() == 2) {
        CHECK(out.rolls[0] == (RollRecord{3, 10, "", {7, 2, 10}}));
        CHECK(out.rolls[1] == (RollRecord{2, 10, "hunger", {6, 1}}));
        CHECK_EQ(out.rolls[1].tag, "hunger");
    }
    CHECK(out.ops.empty());
    CHECK_EQ(dice.list_remaining(), std::size_t{0});
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    Dice low = Dice::from_list({1, 2, 3, 9, 5});
    out = host.run(kCheckPath, args, store, low);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"passed":false,"successes":1})");
    CHECK_EQ(out.rolls.size(), std::size_t{2});
}

void test_d20_check() {
    Store store = make_store();
    ScriptHost host;
    // Both scripts define `run`; each has its own environment.
    load_ok(host, kCheckPath, kV5Check);
    load_ok(host, "rules/actions/d20.lua", kD20Check);
    Dice dice = Dice::from_list({12, 3});
    const std::map<std::string, Value> args = {{"bonus", I(4)}, {"target", I(15)}};
    ActionOutcome out = host.run("rules/actions/d20.lua", args, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"roll":12,"success":true,"total":16})");
    CHECK_EQ(out.rolls.size(), std::size_t{1});
    if (!out.rolls.empty()) CHECK(out.rolls[0] == (RollRecord{1, 20, "", {12}}));

    out = host.run("rules/actions/d20.lua", args, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"roll":3,"success":false,"total":7})");
    CHECK_EQ(host.run_params(kCheckPath), (std::vector<std::string>{"character", "pool", "difficulty"}));
}

void test_operations() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/ops.lua", R"(function run(character)
  engine.adjust(character, "hunger", 1)
  engine.add(character, "conditions", "frenzied")
  engine.set(character, "awake", true)
  engine.add(character, "allies", "character.lena")
  engine.remove(character, "allies", "character.lena")
  engine.set(character, "mentor", "character.marcus")
  engine.set(character, "conditions", { "frenzied", "wary" })
  return engine.get(character, "hunger")  -- the script sees its own changes
end
)");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run("rules/ops.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, "3");
    const std::vector<Op> expected = {
        Op{OpType::Adjust, "character.marcus", "hunger", I(1)},
        Op{OpType::Add, "character.marcus", "conditions", T("frenzied")},
        Op{OpType::Set, "character.marcus", "awake", B(true)},
        Op{OpType::Add, "character.marcus", "allies", R("character.lena")},
        Op{OpType::Remove, "character.marcus", "allies", R("character.lena")},
        Op{OpType::Set, "character.marcus", "mentor", R("character.marcus")},
        Op{OpType::Set, "character.marcus", "conditions", L({T("frenzied"), T("wary")})},
    };
    CHECK(out.ops == expected);
    CHECK_EQ(out.ops.size(), expected.size());
    CHECK(!store.in_transaction());
    CHECK(*store.get("character.marcus", "hunger") == I(3));
    CHECK(*store.get("character.marcus", "awake") == B(true));
    CHECK(*store.get("character.marcus", "allies") == L({}));
    CHECK(*store.get("character.marcus", "mentor") == R("character.marcus"));
    CHECK(*store.get("character.marcus", "conditions") == L({T("frenzied"), T("wary")}));
}

void test_error_after_an_operation_rolls_back() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/fail.lua", R"(function run(character)
  engine.adjust(character, "hunger", 1)
  error("the blood will not rise")
end
)");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run("rules/fail.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/fail.lua:3: the blood will not rise");
    CHECK(out.ops.empty());
    CHECK_EQ(out.result_json, "");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
}

void test_refused_operation() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/refused.lua", R"(function run(character)
  engine.set(character, "awake", true)
  engine.adjust(character, "hunger", 4)
  return "unreachable"
end
)");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run("rules/refused.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/refused.lua:3: character.marcus.hunger: 6 is above the maximum 5");
    CHECK(out.ops.empty());
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
}

// Runs `function run() <statement> end` (the statement on line 2) and returns its outcome; a
// failure must leave the store unchanged.
ActionOutcome run_statement(const std::string& statement) {
    Store store = make_store();
    const std::string before = store.digest();
    ActionOutcome out = run_once("function run()\n  " + statement + "\nend\n", store);
    if (!out.ok) CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
    return out;
}

void check_error(const std::string& statement, const std::string& error) {
    const ActionOutcome out = run_statement(statement);
    CHECK(!out.ok);
    CHECK_EQ(out.error, error);
}

void check_result(const std::string& statement, const std::string& json) {
    const ActionOutcome out = run_statement(statement);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, json);
}

void test_conversions() {
    const std::string at = "rules/once.lua:2: ";
    // Integers: an integer-valued number only.
    check_error(R"(engine.set("character.marcus", "hunger", 2.5))",
                at + "character.marcus.hunger: expected an integer");
    check_error(R"(engine.adjust("character.marcus", "hunger", 0.5))",
                at + "character.marcus.hunger: expected an integer");
    check_error(R"(engine.set("character.marcus", "hunger", "3"))",
                at + "character.marcus.hunger: expected an integer, got string");
    check_result(R"(engine.set("character.marcus", "hunger", 4.0) return engine.get("character.marcus", "hunger"))",
                 "4");
    // Text, booleans and references.
    check_error(R"(engine.set("character.marcus", "name", 5))",
                at + "character.marcus.name: expected a text, got number");
    check_error(R"(engine.set("character.marcus", "awake", 1))",
                at + "character.marcus.awake: expected a boolean, got number");
    check_error(R"(engine.set("character.marcus", "mentor", "character.nobody"))",
                at + "character.marcus.mentor: unknown reference 'character.nobody'");
    check_error(R"(engine.set("character.marcus", "hunger", nil))",
                at + "character.marcus.hunger: expected an integer, got nil");
    // Lists: an array table of elements of the declared kind.
    check_result(R"(engine.set("character.marcus", "conditions", { "wary", "hungry" }) return engine.get("character.marcus", "conditions"))",
                 R"(["wary","hungry"])");
    check_result(R"(engine.set("character.marcus", "allies", {}) return engine.get("character.marcus", "allies"))",
                 "[]");
    check_error(R"(engine.set("character.marcus", "conditions", { a = "wary" }))",
                at + "character.marcus.conditions: expected a list, got a table whose keys are not 1 to n");
    check_error(R"(engine.set("character.marcus", "conditions", { "wary", 3 }))",
                at + "character.marcus.conditions: element 2: expected a text, got number");
    check_error(R"(engine.set("character.marcus", "conditions", "wary"))",
                at + "character.marcus.conditions: expected a list, got string");
    check_error(R"(engine.add("character.marcus", "allies", "character.nobody"))",
                at + "character.marcus.allies: unknown reference 'character.nobody'");
    check_error(R"(engine.add("character.marcus", "conditions", { "wary" }))",
                at + "character.marcus.conditions: expected a text, got table");
    // The store's own refusals.
    check_error(R"(engine.set("character.nobody", "hunger", 1))",
                at + "character.nobody.hunger: unknown entity 'character.nobody'");
    check_error(R"(engine.adjust("character.marcus", "humanity", 1))",
                at + "character.marcus.humanity: 'humanity' is not a value of 'character.marcus'");
    check_error(R"(engine.add("character.marcus", "hunger", 1))",
                at + "character.marcus.hunger: cannot add to 'hunger': it is not a list");
    check_error(R"(engine.remove("character.marcus", "conditions", "wary"))",
                at + "character.marcus.conditions: '\"wary\"' is not in character.marcus.conditions");
    check_error(R"(engine.adjust("character.marcus", "hunger", -3))",
                at + "character.marcus.hunger: -1 is below the minimum 0");
    // Arguments Lua itself checks.
    check_error(R"(engine.set("character.marcus", "hunger"))", at + "bad argument #3 to 'set' (value expected)");
    check_error(R"(engine.get({}, "hunger"))", at + "bad argument #1 to 'get' (string expected, got table)");
    check_error(R"(engine.roll(1.5, 6))", at + "bad argument #1 to 'roll' (number has no integer representation)");
}

void test_get() {
    const std::string at = "rules/once.lua:2: ";
    check_result(R"(return { engine.get("character.marcus", "attribute.strength"), engine.get("character.marcus", "awake"),
    engine.get("character.marcus", "name"), engine.get("character.marcus", "mentor") })",
                 R"([3,false,"Marcus","character.lena"])");
    // A list comes back as a new table: changing it changes nothing.
    {
        Store store = make_store();
        const std::string before = store.digest();
        const ActionOutcome out = run_once(R"(function run()
  local c = engine.get("character.lena", "allies")
  c[1] = "character.marcus"
  return { #c, #engine.get("character.lena", "allies") }
end
)",
                                           store);
        CHECK(out.ok);
        CHECK_EQ(out.result_json, "[1,0]");
        CHECK(out.ops.empty());
        CHECK_EQ(store.digest(), before);
    }
    check_error(R"(return engine.get("character.nobody", "hunger"))",
                at + "character.nobody.hunger: unknown entity 'character.nobody'");
    check_error(R"(return engine.get("character.marcus", "humanity"))",
                at + "character.marcus.humanity: 'humanity' is not a value of 'character.marcus'");
}

void test_run_params() {
    ScriptHost host;
    const auto params = [&](const std::string& source) {
        load_ok(host, "rules/params.lua", source);
        return host.run_params("rules/params.lua");
    };
    using Names = std::vector<std::string>;
    CHECK_EQ(params("function run(character, pool, difficulty) end"), (Names{"character", "pool", "difficulty"}));
    CHECK_EQ(params("function run(b, a, c) end"), (Names{"b", "a", "c"}));  // as written, not sorted
    CHECK_EQ(params("function run() end"), Names{});
    CHECK_EQ(params("local function helper(x, y) end\nfunction run(z) return helper(z, z) end"), (Names{"z"}));
    // A vararg parameter has no name to report, named (Lua 5.5) or not.
    CHECK_EQ(params("function run(...) end"), Names{});
    CHECK_EQ(params("function run(x, ...) end"), (Names{"x"}));
    CHECK_EQ(params("function run(x, ...rest) end"), (Names{"x"}));
    CHECK_EQ(host.run_params("rules/never_loaded.lua"), Names{});
}

void check_problem(const std::string& path, const std::string& source, int line, const std::string& message) {
    ScriptHost host;
    const std::vector<Problem> problems = host.load(path, source);
    CHECK_EQ(problems.size(), std::size_t{1});
    if (problems.size() != 1) {
        std::cerr << problems_text(problems);
        return;
    }
    CHECK_EQ(problems[0].pos.file, path);
    CHECK_EQ(problems[0].pos.line, line);
    CHECK_EQ(problems[0].pos.column, 1);
    CHECK_EQ(problems[0].message, message);
    CHECK_EQ(host.run_params(path), std::vector<std::string>{});
}

void test_load_problems() {
    const std::string path = "rules/actions/bad.lua";
    // Syntax error, at the line Lua reports.
    check_problem(path, "function run(a)\n  local x = a +\nend\n", 3, "unexpected symbol near 'end'");
    // No global function `run`.
    check_problem(path, "local x = 1\n", 1, "script defines no function 'run'");
    check_problem(path, "run = 5\n", 1, "script defines no function 'run'");
    check_problem(path, "local function run() end\n", 1, "script defines no function 'run'");
    check_problem(path, "", 1, "script defines no function 'run'");
    // Precompiled bytecode is refused; Lua reports no line for it.
    check_problem(path, std::string("\x1bLua\x55\x00\x19\x93\r\n\x1a\n", 12), 1,
                  "attempt to load a binary chunk (mode is 't')");
    // Errors while the top level runs.
    check_problem(path, "local t = nil\nlocal x = t.y\nfunction run() end\n", 2,
                  "attempt to index a nil value (local 't')");
    check_problem(path, "\n\nerror('no such clan')\n", 3, "no such clan");
    check_problem(path, "error({})\n", 1, "(error object is a table value)");
    check_problem(path, "error(42)\n", 1, "42");
    check_problem(path, "engine.get('character.marcus', 'hunger')\nfunction run() end\n", 1,
                  "engine.get can only be called while an action runs");
    check_problem(path, "engine.roll(1, 10)\nfunction run() end\n", 1,
                  "engine.roll can only be called while an action runs");
    // A path longer than Lua keeps in its messages still gives the right line.
    const std::string long_path = "rules/actions/" + std::string(60, 'x') + ".lua";
    check_problem(long_path, "\n\n\nlocal t = nil\nreturn t.y\n", 5, "attempt to index a nil value (local 't')");
    check_problem(long_path, "function run(\n", 2, "<name> or '...' expected near <eof>");
}

void test_long_path_in_run_errors() {
    const std::string path = "rules/actions/" + std::string(60, 'x') + ".lua";
    Store store = make_store();
    ScriptHost host;
    load_ok(host, path, "function run()\n  engine.adjust('character.marcus', 'hunger', 9)\nend\n");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run(path, {}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, path + ":2: character.marcus.hunger: 11 is above the maximum 5");
}

void test_failed_reload_unloads() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/x.lua", "function run(a) return a end");
    CHECK_EQ(host.run_params("rules/x.lua"), std::vector<std::string>{"a"});
    CHECK_EQ(host.load("rules/x.lua", "function run(\n").size(), std::size_t{1});
    CHECK_EQ(host.run_params("rules/x.lua"), std::vector<std::string>{});
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run("rules/x.lua", {}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "script 'rules/x.lua' is not loaded");
    CHECK(!store.in_transaction());
    // A later good load replaces it.
    load_ok(host, "rules/x.lua", "function run(b) return b end");
    CHECK_EQ(host.run_params("rules/x.lua"), std::vector<std::string>{"b"});
}

// Runs `source` and returns the DiceError's message, or "" if it did not throw one.
std::string dice_error(const std::string& source, std::vector<int> list, Store& store, ScriptHost& host) {
    load_ok(host, "rules/dice.lua", source);
    Dice dice = Dice::from_list(std::move(list));
    try {
        host.run("rules/dice.lua", {{"character", R("character.marcus")}}, store, dice);
    } catch (const DiceError& e) {
        return e.what();
    }
    return "";
}

void test_dice_list_runs_out() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    const char* const source = R"(function run(character)
  engine.adjust(character, "hunger", 1)
  engine.roll(2, 10)
  engine.roll(3, 10, "hunger")
  return "unreachable"
end
)";
    load_ok(host, "rules/dice.lua", source);
    Dice dice = Dice::from_list({4, 5, 6});
    bool threw = false;
    try {
        host.run("rules/dice.lua", {{"character", R("character.marcus")}}, store, dice);
    } catch (const DiceError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), "the dice list ran out: 3 dice wanted, 1 left");
    }
    CHECK(threw);
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
    CHECK_EQ(dice.list_remaining(), std::size_t{1});

    // A listed value outside 1..sides is a DiceError from Dice::roll too, and is rethrown.
    // (A count or sides outside Dice's ranges is a script error instead: test_bad_roll_arguments.)
    CHECK_EQ(dice_error("function run() engine.roll(1, 6) end", {7}, store, host), "listed die 7 is outside 1..6");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    // Code that runs while the error unwinds (a to-be-closed variable) can still change the store
    // or roll again; the change is rolled back and the first DiceError is the one rethrown.
    CHECK_EQ(dice_error(R"(function run(character)
  local guard <close> = setmetatable({}, { __close = function()
    engine.adjust(character, "hunger", 1)
    engine.roll(9, 10)
  end })
  engine.roll(5, 10)
end
)",
                        {1, 2, 3}, store, host),
             "the dice list ran out: 5 dice wanted, 3 left");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    // The host still works.
    load_ok(host, kCheckPath, kV5Check);
    Dice more = Dice::from_list({6, 6, 6, 6, 6});
    const ActionOutcome out = host.run(kCheckPath,
                                       {{"character", R("character.marcus")},
                                        {"pool", L({T("attribute.strength"), T("skill.brawl")})},
                                        {"difficulty", I(5)}},
                                       store, more);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"passed":true,"successes":5})");
}

// A count or sides outside Dice's ranges (0..100, 2..1000) is the script's mistake: the action
// fails with a Lua error in Dice's wording, count first, nothing is thrown, the store is rolled
// back, and the refused roll draws nothing and is not recorded.
void test_bad_roll_arguments() {
    const std::string path = "rules/roll.lua";
    const char* const source = R"(function run(character, count, sides)
  engine.adjust(character, "hunger", 1)
  engine.roll(1, 6, "first")
  engine.roll(count, sides)
  return "unreachable"
end
)";
    const std::int64_t beyond_int = std::int64_t{1} << 40;
    const std::int64_t lowest = std::numeric_limits<std::int64_t>::min();
    struct Case {
        std::int64_t count;
        std::int64_t sides;
        std::string error;
    };
    const std::vector<Case> cases = {
        {-1, 10, "dice count -1 is outside 0..100"},
        {101, 10, "dice count 101 is outside 0..100"},
        {3, 1, "dice sides 1 is outside 2..1000"},
        {3, 1001, "dice sides 1001 is outside 2..1000"},
        {-1, 1, "dice count -1 is outside 0..100"},
        {beyond_int, 10, "dice count 1099511627776 is outside 0..100"},
        {lowest, 10, "dice count -9223372036854775808 is outside 0..100"},
        {2, beyond_int, "dice sides 1099511627776 is outside 2..1000"},
        {beyond_int, beyond_int, "dice count 1099511627776 is outside 0..100"},
    };
    for (const Case& c : cases) {
        Store store = make_store();
        const std::string before = store.digest();
        ScriptHost host;
        load_ok(host, path, source);
        Dice dice = Dice::from_list({4, 5});
        ActionOutcome out;
        bool threw = false;
        try {
            out = host.run(path, {{"character", R("character.marcus")}, {"count", I(c.count)}, {"sides", I(c.sides)}},
                           store, dice);
        } catch (...) {
            threw = true;
        }
        CHECK(!threw);
        CHECK(!out.ok);
        CHECK_EQ(out.error, path + ":4: " + c.error);
        CHECK(out.ops.empty());
        CHECK_EQ(store.digest(), before);
        CHECK(!store.in_transaction());
        CHECK(out.rolls == (std::vector<RollRecord>{{1, 6, "first", {4}}}));
        CHECK_EQ(dice.list_remaining(), std::size_t{1});
    }

    // Seeded dice: a refused roll draws nothing, and the ranges' ends are still allowed.
    Store store = make_store();
    ScriptHost host;
    load_ok(host, path, "function run(count, sides) return #engine.roll(count, sides) end\n");
    Dice dice = Dice::seeded(9);
    const Pcg32::State start = dice.rng_state();
    ActionOutcome out = host.run(path, {{"count", I(101)}, {"sides", I(6)}}, store, dice);
    CHECK_EQ(out.error, path + ":1: dice count 101 is outside 0..100");
    CHECK(out.rolls.empty());
    CHECK(dice.rng_state() == start);
    out = host.run(path, {{"count", I(0)}, {"sides", I(2)}}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, "0");
    out = host.run(path, {{"count", I(100)}, {"sides", I(1000)}}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, "100");
    CHECK_EQ(out.rolls.size(), std::size_t{1});

    // A refused roll leaves no engine call marked as running, so a __close handler may still call
    // the engine while the error unwinds, and the roll's error is the one reported. The ranges are
    // checked with the arguments, before the check that an action runs.
    load_ok(host, "rules/close.lua", R"(function run(character)
  local guard <close> = setmetatable({}, { __close = function()
    engine.set(character, "awake", true)
  end })
  engine.roll(-1, 10)
end
)");
    const std::string before = store.digest();
    out = host.run("rules/close.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/close.lua:5: dice count -1 is outside 0..100");
    CHECK(out.ops.empty());
    CHECK(out.rolls.empty());
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());
    check_problem("rules/top.lua", "engine.roll(-1, 10)\nfunction run() end\n", 1, "dice count -1 is outside 0..100");
}

// A tag longer than 64 bytes is the script's mistake: the action fails with a Lua error, nothing
// is thrown, the store is rolled back, and the refused roll draws nothing and is not recorded.
void test_tag_limit() {
    const std::string path = "rules/tag.lua";
    const char* const source = R"(function run(character, tag)
  engine.adjust(character, "hunger", 1)
  engine.roll(1, 6, "first")
  engine.roll(2, 6, tag)
  return "done"
end
)";
    std::string e_acute = "\xc3\xa9";  // two bytes in UTF-8: the limit counts bytes, not characters
    std::string e_acute_32;
    for (int i = 0; i < 32; ++i) e_acute_32 += e_acute;
    // A zero byte is a byte like any other: the length is Lua's, not strlen's, and it is kept.
    const std::string zero_64 = std::string("a\0", 2) + std::string(62, 't');
    for (const std::string& tag : {std::string(), std::string(64, 't'), e_acute_32, zero_64}) {
        Store store = make_store();
        ScriptHost host;
        load_ok(host, path, source);
        Dice dice = Dice::from_list({4, 5, 6});
        const ActionOutcome out = host.run(path, {{"character", R("character.marcus")}, {"tag", T(tag)}}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK(out.rolls == (std::vector<RollRecord>{{1, 6, "first", {4}}, {2, 6, tag, {5, 6}}}));
        CHECK_EQ(out.ops.size(), std::size_t{1});
    }
    const std::vector<std::pair<std::string, std::string>> refused = {
        {std::string(65, 't'), "dice tag of 65 bytes is above the maximum 64"},
        {e_acute_32 + e_acute, "dice tag of 66 bytes is above the maximum 64"},
        {std::string(1, '\0') + std::string(64, 't'), "dice tag of 65 bytes is above the maximum 64"},
        {std::string(100000, 't'), "dice tag of 100000 bytes is above the maximum 64"},
    };
    for (const auto& [tag, error] : refused) {
        Store store = make_store();
        const std::string before = store.digest();
        ScriptHost host;
        load_ok(host, path, source);
        Dice dice = Dice::from_list({4, 5, 6});
        ActionOutcome out;
        bool threw = false;
        try {
            out = host.run(path, {{"character", R("character.marcus")}, {"tag", T(tag)}}, store, dice);
        } catch (...) {
            threw = true;
        }
        CHECK(!threw);
        CHECK(!out.ok);
        CHECK_EQ(out.error, path + ":4: " + error);
        CHECK(out.ops.empty());
        CHECK(out.rolls == (std::vector<RollRecord>{{1, 6, "first", {4}}}));
        CHECK_EQ(dice.list_remaining(), std::size_t{2});
        CHECK_EQ(store.digest(), before);
        CHECK(!store.in_transaction());
    }

    // Seeded dice: the refused roll draws nothing.
    Store store = make_store();
    ScriptHost host;
    load_ok(host, path, source);
    Dice dice = Dice::seeded(5);
    Dice expected = Dice::seeded(5);
    const std::vector<int> first = expected.roll(1, 6);
    const ActionOutcome out =
        host.run(path, {{"character", R("character.marcus")}, {"tag", T(std::string(65, 't'))}}, store, dice);
    CHECK_EQ(out.error, path + ":4: dice tag of 65 bytes is above the maximum 64");
    CHECK(out.rolls == (std::vector<RollRecord>{{1, 6, "first", first}}));
    CHECK(dice.rng_state() == expected.rng_state());

    // The length is checked with the arguments, before the check that an action runs.
    check_problem("rules/top.lua", "engine.roll(1, 6, string.rep('t', 65))\nfunction run() end\n", 1,
                  "dice tag of 65 bytes is above the maximum 64");
    check_problem("rules/top.lua", "engine.roll(1, 6, string.rep('t', 64))\nfunction run() end\n", 1,
                  "engine.roll can only be called while an action runs");
}

// One run makes at most 1,000 rolls, a roll of 0 dice included; the 1,001st is a Lua error, and
// the rolls already made stay in ActionOutcome::rolls.
void test_roll_limit() {
    const std::string path = "rules/many.lua";
    const std::string error = path + ":3: dice roll 1001 of this run is above the maximum 1000";
    ScriptHost host;
    load_ok(host, path, R"(function run(character, n, count)
  engine.adjust(character, "hunger", 1)
  for i = 1, n do engine.roll(count, 6) end
  return n
end
)");
    Store store = make_store();
    const std::string before = store.digest();
    const auto run = [&](std::int64_t n, std::int64_t count, Dice& dice) {
        return host.run(path, {{"character", R("character.marcus")}, {"n", I(n)}, {"count", I(count)}}, store, dice);
    };
    // The rolls and the dice state of 1,000 rolls of one d6 from seed 3.
    Dice reference = Dice::seeded(3);
    std::vector<RollRecord> thousand;
    for (int i = 0; i < 1000; ++i) thousand.push_back(RollRecord{1, 6, "", reference.roll(1, 6)});

    for (int i = 0; i < 2; ++i) {  // a fresh run after a capped one can again make 1,000 rolls
        Dice dice = Dice::seeded(3);
        ActionOutcome out = run(1000, 1, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, "1000");
        CHECK(out.rolls == thousand);
        CHECK_EQ(out.ops.size(), std::size_t{1});
        store = make_store();  // the run committed its operation; start again from `before`

        Dice capped = Dice::seeded(3);
        bool threw = false;
        try {
            out = run(1001, 1, capped);
        } catch (...) {
            threw = true;
        }
        CHECK(!threw);
        CHECK(!out.ok);
        CHECK_EQ(out.error, error);
        CHECK(out.ops.empty());
        CHECK_EQ(out.rolls.size(), std::size_t{1000});
        CHECK(out.rolls == thousand);
        CHECK(capped.rng_state() == reference.rng_state());  // the refused roll drew nothing
        CHECK_EQ(store.digest(), before);
        CHECK(!store.in_transaction());
    }

    // A roll of 0 dice counts.
    Dice none = Dice::from_list({});
    ActionOutcome out = run(1000, 0, none);
    CHECK(out.ok);
    CHECK_EQ(out.rolls.size(), std::size_t{1000});
    store = make_store();
    out = run(1001, 0, none);
    CHECK(!out.ok);
    CHECK_EQ(out.error, error);
    CHECK(out.rolls == std::vector<RollRecord>(1000, RollRecord{0, 6, "", {}}));
    CHECK_EQ(store.digest(), before);

    // With a list of dice, a list that runs out before the limit is still a DiceError, and the
    // limit is checked before the list: the 1,001st roll is refused with 0 dice left, not thrown.
    Dice short_list = Dice::from_list(std::vector<int>(999, 2));
    bool threw = false;
    try {
        run(1001, 1, short_list);
    } catch (const DiceError& e) {
        threw = true;
        CHECK_EQ(std::string(e.what()), "the dice list ran out: 1 dice wanted, 0 left");
    }
    CHECK(threw);
    CHECK_EQ(store.digest(), before);
    Dice exact_list = Dice::from_list(std::vector<int>(1000, 2));
    threw = false;
    try {
        out = run(1001, 1, exact_list);
    } catch (...) {
        threw = true;
    }
    CHECK(!threw);
    CHECK_EQ(out.error, error);
    CHECK(out.rolls == std::vector<RollRecord>(1000, RollRecord{1, 6, "", {2}}));
    CHECK_EQ(exact_list.list_remaining(), std::size_t{0});
    CHECK_EQ(store.digest(), before);

    // The order of the checks: Lua's argument types, the count, the sides, the tag's length, and
    // then the limit. Every call below comes after 1,000 rolls.
    load_ok(host, "rules/order.lua", R"(function run(count, sides, tag)
  for i = 1, 1000 do engine.roll(0, 6) end
  engine.roll(count, sides, tag)
end
)");
    const Value long_tag = T(std::string(65, 't'));
    struct Case {
        Value count;
        Value sides;
        Value tag;
        std::string error;
    };
    const std::vector<Case> cases = {
        {T("x"), I(1), long_tag, "bad argument #1 to 'roll' (number expected, got string)"},
        {I(101), I(1), L({}), "bad argument #3 to 'roll' (string expected, got table)"},
        {I(101), I(1), long_tag, "dice count 101 is outside 0..100"},
        {I(3), I(1), long_tag, "dice sides 1 is outside 2..1000"},
        {I(3), I(6), long_tag, "dice tag of 65 bytes is above the maximum 64"},
        {I(3), I(6), T(std::string(64, 't')), "dice roll 1001 of this run is above the maximum 1000"},
        {I(0), I(6), T(""), "dice roll 1001 of this run is above the maximum 1000"},
    };
    for (const Case& c : cases) {
        Dice dice = Dice::seeded(8);
        const Pcg32::State start = dice.rng_state();
        out = host.run("rules/order.lua", {{"count", c.count}, {"sides", c.sides}, {"tag", c.tag}}, store, dice);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "rules/order.lua:3: " + c.error);
        CHECK_EQ(out.rolls.size(), std::size_t{1000});
        CHECK(dice.rng_state() == start);
    }

    // The refused roll leaves no engine call marked as running, so a __close handler may still
    // call the engine while the error unwinds, and the limit's error is the one reported.
    load_ok(host, "rules/close.lua", R"(function run(character)
  local guard <close> = setmetatable({}, { __close = function()
    engine.set(character, "awake", true)
  end })
  for i = 1, 1000 do engine.roll(1, 6) end
  engine.roll(1, 6)
end
)");
    Dice dice = Dice::seeded(3);
    out = host.run("rules/close.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/close.lua:6: dice roll 1001 of this run is above the maximum 1000");
    CHECK(out.ops.empty());
    CHECK(out.rolls == thousand);
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    // The limit counts calls, a refused one included: after 999 rolls and a refused call, the
    // call a __close handler makes while that error unwinds is the 1,001st, so it rolls nothing.
    load_ok(host, "rules/late.lua", R"(function run(refused)
  for i = 1, 999 do engine.roll(1, 6) end
  local guard <close> = setmetatable({}, { __close = function() engine.roll(1, 6, "late") end })
  if refused == "count" then engine.roll(101, 6) else engine.roll("x", 6) end
end
)");
    Dice after_999 = Dice::seeded(3);
    for (int i = 0; i < 999; ++i) after_999.roll(1, 6);
    const std::vector<RollRecord> first_999(thousand.begin(), thousand.begin() + 999);
    for (const char* refused : {"count", "type"}) {
        Dice late = Dice::seeded(3);
        out = host.run("rules/late.lua", {{"refused", T(refused)}}, store, late);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "rules/late.lua:3: dice roll 1001 of this run is above the maximum 1000");
        CHECK(out.rolls == first_999);
        CHECK(late.rng_state() == after_999.rng_state());
        CHECK_EQ(store.digest(), before);
    }
}

void test_rolls_kept_on_failure() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/r.lua", "function run()\n  engine.roll(2, 6, 'a')\n  engine.roll(0, 6)\n  error('stop')\nend\n");
    Dice dice = Dice::from_list({3, 4});
    const ActionOutcome out = host.run("rules/r.lua", {}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/r.lua:4: stop");
    CHECK(out.rolls == (std::vector<RollRecord>{{2, 6, "a", {3, 4}}, {0, 6, "", {}}}));
}

void test_close_handler_changes_are_rolled_back() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/close.lua", R"(function run(character)
  local guard <close> = setmetatable({}, { __close = function()
    engine.set(character, "awake", true)
  end })
  engine.adjust(character, "hunger", 1)
  error("interrupted")
end
)");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run("rules/close.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/close.lua:6: interrupted");
    CHECK(out.ops.empty());
    CHECK_EQ(store.digest(), before);
}

void test_result_json() {
    check_result("return nil", "null");
    check_result("local x = 1", "null");
    check_result("return 42", "42");
    check_result("return -7", "-7");
    check_result("return math.maxinteger", "9223372036854775807");
    check_result("return 2.5", "2.5");
    check_result("return 3.0", "3.0");
    check_result("return true", "true");
    check_result(R"(return "say \"hi\"\n\0")", R"("say \"hi\"\n\u0000")");
    check_result("return 1, 2", "1");
    check_result("return {}", "[]");
    check_result("return { 1, 'two', { 3 }, false }", R"([1,"two",[3],false])");
    check_result("return { b = 1, a = { c = true }, B = 'x' }", R"({"B":"x","a":{"c":true},"b":1})");
    check_result("local t = 1 for i = 1, 8 do t = { t } end return t", "[[[[[[[[1]]]]]]]]");

    const std::string cannot = "the script returned a value that cannot be sent to the model";
    check_error("local t = 1 for i = 1, 9 do t = { t } end return t", cannot);
    check_error("local t = {} t[1] = t return t", cannot);
    check_error("return { 1, 2, x = 3 }", cannot);
    check_error("return { [2] = 'a' }", cannot);
    check_error("return { [1.5] = 'a' }", cannot);
    check_error("return { [true] = 'a' }", cannot);
    check_error("return function() end", cannot);
    check_error("return { engine.get }", cannot);
    check_error("return 0/0", cannot);
    check_error("return math.huge", cannot);
    check_error("return '\\xff'", cannot);
    // A value that cannot be sent fails the action, so its operations are rolled back.
    check_error("engine.adjust('character.marcus', 'hunger', 1) return print or function() end", cannot);
}

void test_arguments() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/args.lua", R"(function run(n, flag, text, ref, list, missing)
  return { n = n, flag = flag, text = text, ref = ref, list = list, missing = type(missing) }
end
)");
    Dice dice = Dice::from_list({});
    const std::map<std::string, Value> args = {
        {"n", I(-3)},
        {"flag", B(true)},
        {"text", T("a \"b\"")},
        {"ref", R("character.lena")},
        {"list", L({I(1), I(2)})},
        {"unused", I(9)},
    };
    const ActionOutcome out = host.run("rules/args.lua", args, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json,
             R"({"flag":true,"list":[1,2],"missing":"nil","n":-3,"ref":"character.lena","text":"a \"b\""})");
}

void test_move() {
    Store store = make_store();
    ScriptHost a;
    load_ok(a, "rules/d20.lua", kD20Check);
    ScriptHost b(std::move(a));
    CHECK_EQ(b.run_params("rules/d20.lua"), (std::vector<std::string>{"bonus", "target"}));
    Dice dice = Dice::from_list({20});
    ActionOutcome out = b.run("rules/d20.lua", {{"bonus", I(0)}, {"target", I(20)}}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"roll":20,"success":true,"total":20})");
    ScriptHost c;
    c = std::move(b);
    Dice again = Dice::from_list({1});
    out = c.run("rules/d20.lua", {{"bonus", I(0)}, {"target", I(20)}}, store, again);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, R"({"roll":1,"success":false,"total":1})");
}

}  // namespace

int main() {
    test_v5_check();
    test_d20_check();
    test_operations();
    test_error_after_an_operation_rolls_back();
    test_refused_operation();
    test_conversions();
    test_get();
    test_run_params();
    test_load_problems();
    test_long_path_in_run_errors();
    test_failed_reload_unloads();
    test_dice_list_runs_out();
    test_bad_roll_arguments();
    test_tag_limit();
    test_roll_limit();
    test_rolls_kept_on_failure();
    test_close_handler_changes_are_rolled_back();
    test_result_json();
    test_arguments();
    test_move();
    return test_result();
}
