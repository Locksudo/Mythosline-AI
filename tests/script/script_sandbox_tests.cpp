// Tests for the script host's sandbox (BRIEF-S1-06): what a script can and cannot reach, separate
// environments, the instruction and memory limits, no finalizers, no weak tables and sealed
// metatables, no addresses, hexadecimal floats or '%#.0o' in printed text, the read-only `engine`, the
// fixed order of `pairs`, and hexadecimal numerals and math.log the same on every platform.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "support.hpp"

using namespace script_test;

namespace {

void test_withheld_names() {
    Store store = make_store();
    const ActionOutcome out = run_once(R"(function run()
  return {
    print = type(print), os = type(os), io = type(io), require = type(require),
    load = type(load), loadfile = type(loadfile), dofile = type(dofile),
    pcall = type(pcall), xpcall = type(xpcall), collectgarbage = type(collectgarbage),
    coroutine = type(coroutine), package = type(package), debug = type(debug), warn = type(warn),
    _G = type(_G), _VERSION = type(_VERSION),
    random = type(math.random), randomseed = type(math.randomseed),
    dump = type(string.dump), string_method_dump = type(("").dump),
  }
end
)",
                                       store);
    CHECK(out.ok);
    CHECK_EQ(out.result_json,
             R"({"_G":"nil","_VERSION":"nil","collectgarbage":"nil","coroutine":"nil","debug":"nil",)"
             R"("dofile":"nil","dump":"nil","io":"nil","load":"nil","loadfile":"nil","os":"nil",)"
             R"("package":"nil","pcall":"nil","print":"nil","random":"nil","randomseed":"nil",)"
             R"("require":"nil","string_method_dump":"nil","warn":"nil","xpcall":"nil"})");
}

void test_allowed_names() {
    Store store = make_store();
    const ActionOutcome out = run_once(R"(function run()
  local kinds = {}
  for _, f in ipairs({ assert, error, ipairs, next, pairs, select, tonumber, tostring, type,
                       rawequal, rawget, rawlen, rawset, getmetatable, setmetatable,
                       string.format, table.concat, math.floor, utf8.char,
                       engine.get, engine.set, engine.adjust, engine.add, engine.remove, engine.roll }) do
    kinds[#kinds + 1] = type(f)
  end
  return { #kinds, table.concat(kinds, " ") == string.rep("function", 25, " "),
           ("abc"):upper(), string.format("%d-%s", 7, "x"), math.max(2, 9), utf8.char(72, 105),
           select("#", 1, 2, 3), tonumber("0x10"), tostring(12), rawlen({ 1, 2 }) }
end
)",
                                       store);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"([25,true,"ABC","7-x",9,"Hi",3,16,"12",2])");
}

void test_separate_environments() {
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/a.lua", R"(shared = "from a"
function run() return { shared = shared, other = type(only_in_b) } end
)");
    load_ok(host, "rules/b.lua", R"(only_in_b = true
print = "mine"
function run() return { shared = type(shared), print = print, meta = getmetatable(_ENV) } end
)");
    load_ok(host, "rules/c.lua", "function run() return type(print) end");
    Dice dice = Dice::from_list({});
    ActionOutcome out = host.run("rules/a.lua", {}, store, dice);
    CHECK_EQ(out.result_json, R"({"other":"nil","shared":"from a"})");
    out = host.run("rules/b.lua", {}, store, dice);
    CHECK_EQ(out.result_json, R"({"meta":false,"print":"mine","shared":"nil"})");
    out = host.run("rules/c.lua", {}, store, dice);
    CHECK_EQ(out.result_json, R"("nil")");

    // The environments' metatable is protected, so no script can reach the shared base table.
    load_ok(host, "rules/d.lua", "function run(mt) setmetatable(_ENV, mt and {} or nil) end");
    for (const bool mt : {false, true}) {
        out = host.run("rules/d.lua", {{"mt", B(mt)}}, store, dice);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "rules/d.lua:1: cannot change a protected metatable");
    }
}

void test_instruction_limit() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/loop.lua", R"(function run(character)
  engine.adjust(character, "hunger", 1)
  while true do end
end
)");
    Dice dice = Dice::from_list({});
    ActionOutcome out = host.run("rules/loop.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/loop.lua:3: script exceeded the instruction limit");
    CHECK_EQ(store.digest(), before);
    CHECK(!store.in_transaction());

    // The limit applies to a load too.
    const std::vector<Problem> problems = host.load("rules/top.lua", "local n = 0\nwhile true do n = n + 1 end\n");
    CHECK_EQ(problems_text(problems), "rules/top.lua:2:1: script exceeded the instruction limit\n");

    // This loop costs two instructions per turn, so the limit falls near 500,000 turns: 1% below
    // it passes and 1% above it stops.
    load_ok(host, "rules/count.lua", R"(function run(n)
  local x = 0
  for i = 1, n do x = x + i end
  return x
end
)");
    out = host.run("rules/count.lua", {{"n", I(495000)}}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, "122512747500");
    out = host.run("rules/count.lua", {{"n", I(505000)}}, store, dice);
    CHECK(!out.ok);
    CHECK_EQ(out.error, "rules/count.lua:3: script exceeded the instruction limit");

    // The count starts again for every load and run: two runs of 60% of the limit each pass.
    for (int i = 0; i < 2; ++i) {
        out = host.run("rules/count.lua", {{"n", I(300000)}}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.result_json, "45000150000");
    }
    out = host.run("rules/loop.lua", {{"character", R("character.marcus")}}, store, dice);
    CHECK_EQ(out.error, "rules/loop.lua:3: script exceeded the instruction limit");
}

void test_memory_limit() {
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/hoard.lua", R"(function run(character)
  engine.adjust(character, "hunger", 1)
  local t = {}
  for i = 1, 1000 do t[i] = string.rep("x", 100000) .. i end
  return #t
end
)");
    load_ok(host, "rules/big.lua", R"(function run()
  return #string.rep("y", 8 * 1024 * 1024)
end
)");
    Dice dice = Dice::from_list({});
    for (int i = 0; i < 2; ++i) {
        ActionOutcome out = host.run("rules/hoard.lua", {{"character", R("character.marcus")}}, store, dice);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "not enough memory");
        CHECK_EQ(store.digest(), before);
        CHECK(!store.in_transaction());
        // The host still works, and the memory the failed run held is free again.
        out = host.run("rules/big.lua", {}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, "8388608");
    }
    // Garbage an earlier run left does not count against the next one: the same 8 MB run passes
    // every time, after a success as after a failure.
    for (int i = 0; i < 3; ++i) {
        const ActionOutcome out = host.run("rules/big.lua", {}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, "8388608");
    }

    // The limit is 16 MB: a 15 MB string fits beside the host's own data, a 16 MB one does not.
    load_ok(host, "rules/size.lua", "function run(mb) return #string.rep('y', mb * 1024 * 1024) end\n");
    for (int i = 0; i < 2; ++i) {
        ActionOutcome out = host.run("rules/size.lua", {{"mb", I(15)}}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.result_json, "15728640");
        out = host.run("rules/size.lua", {{"mb", I(16)}}, store, dice);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "not enough memory");
    }

    // One huge allocation at load.
    const std::vector<Problem> problems = host.load("rules/huge.lua", "local s = string.rep('z', 1 << 26)\n");
    CHECK_EQ(problems_text(problems), "rules/huge.lua:1:1: not enough memory\n");
}

void test_memory_error_in_an_engine_call() {
    // engine.get runs out of memory pushing a 1 MB text. No engine call is left marked as running,
    // so the __close handler's engine.get, made while that error unwinds, works, and the action
    // fails with the memory error rather than with a refused call.
    Store store(schema());
    Entity marcus = character("character.marcus", 3, 2, 2, "Marcus", "character.lena");
    marcus.values["conditions"] = L({T(std::string(std::size_t{1024} * 1024, 'c'))});
    CHECK_EQ(store.insert(std::move(marcus)), "");
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/push.lua", R"(function run(fill, get)
  local guard <close> = setmetatable({}, { __close = function() engine.get("character.marcus", "hunger") end })
  local s = string.rep("x", fill)
  if get then engine.get("character.marcus", "conditions") end
  return #s
end
)");
    Dice dice = Dice::from_list({});
    auto run = [&](std::int64_t fill, bool get) {
        return host.run("rules/push.lua", {{"fill", I(fill)}, {"get", B(get)}}, store, dice);
    };
    // The longest string that fits, by bisection.
    std::int64_t fits = 0;
    std::int64_t too_long = std::int64_t{16} * 1024 * 1024;
    while (too_long - fits > 1) {
        const std::int64_t mid = (fits + too_long) / 2;
        if (run(mid, false).ok) {
            fits = mid;
        } else {
            too_long = mid;
        }
    }
    const ActionOutcome room = run(fits - 2 * 1024 * 1024, true);
    CHECK(room.ok);
    CHECK_EQ(room.error, "");
    const ActionOutcome full = run(fits - 512 * 1024, true);
    CHECK(!full.ok);
    CHECK_EQ(full.error, "not enough memory");
    CHECK_EQ(store.digest(), before);
}

void test_no_finalizers() {
    // Lua runs finalizers with hooks off, beyond the instruction limit, at times the collector
    // picks, so setmetatable refuses a metatable with __gc. Each finalizer below would hang the
    // load, the run or the host's destruction if it ever ran.
    Store store = make_store();
    const std::string before = store.digest();
    {
        ScriptHost host;
        const std::vector<Problem> problems = host.load("rules/gc_top.lua", R"(function run() return 1 end
setmetatable({}, { __gc = function() while true do end end })
)");
        CHECK_EQ(problems_text(problems),
                 "rules/gc_top.lua:2:1: bad argument #2 to 'setmetatable' (a metatable with __gc is not allowed)\n");
        CHECK(host.run_params("rules/gc_top.lua").empty());

        load_ok(host, "rules/gc.lua", R"(function run(character, late)
  if not late then
    setmetatable({}, { __gc = function() while true do end end })
    return "unreachable"
  end
  -- A __gc added after setmetatable is never called, however much is collected.
  local mt = {}
  local t = setmetatable({}, mt)
  mt.__gc = function() engine.set(character, "hunger", 5) while true do end end
  t = nil
  for i = 1, 50 do
    local junk = {}
    for j = 1, 2000 do junk[j] = {} end
  end
  -- Other metatables still work.
  local v = setmetatable({}, { __index = function(_, k) return k .. "!" end })
  return { v.go, getmetatable(setmetatable({}, nil)) == nil }
end
)");
        Dice dice = Dice::from_list({});
        ActionOutcome out = host.run("rules/gc.lua", {{"character", R("character.marcus")}, {"late", B(false)}},
                                     store, dice);
        CHECK(!out.ok);
        CHECK_EQ(out.error, "rules/gc.lua:3: bad argument #2 to 'setmetatable' (a metatable with __gc is not allowed)");
        CHECK_EQ(store.digest(), before);
        out = host.run("rules/gc.lua", {{"character", R("character.marcus")}, {"late", B(true)}}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, R"(["go!",true])");
        CHECK(out.ops.empty());
        CHECK_EQ(store.digest(), before);
    }
    CHECK_EQ(store.digest(), before);
}

// Runs `function run() <statement> end` (the statement on line 2) in a fresh host; a failure must
// leave the store unchanged.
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

void test_no_addresses() {
    // An address changes from run to run, so printed text holds a fixed placeholder instead.
    check_result(R"(return { tostring({}), tostring(function() end), string.format("%s", {}), ("%s"):format({}),
    tostring(engine.get), tostring(engine), tostring({}) == tostring({}) })",
                 R"j(["table: (address withheld)","function: (address withheld)","table: (address withheld)",)j"
                 R"j("table: (address withheld)","function: (address withheld)","userdata: (address withheld)",true])j");

    // string.format's '%p' is refused, however it is written; the rest of string.format works.
    const std::string refused =
        "rules/once.lua:2: '%p' is not allowed in string.format: an address changes from run to run";
    check_error(R"(return string.format("%p", {}))", refused);
    check_error(R"(return string.format("%10p", {}))", refused);
    check_error(R"(return string.format("%-p", {}))", refused);
    check_error(R"(return string.format("%.3p", {}))", refused);
    check_error(R"(return string.format("%-10.3p", 1))", refused);
    check_error(R"(return ("%p"):format({}))", refused);
    check_error(R"(return string.format("%d %s %p", 1, "x", {}))", refused);
    check_error(R"(return string.format("100%%%p", {}))", refused);
    check_error(R"(return string.format("%p"))", refused);
    check_error(R"(return string.format("%+p", {}))", refused);
    check_error(R"(return string.format("%#p", {}))", refused);
    check_error(R"(return string.format("% p", {}))", refused);
    // Lua's format reads the whole string, past an embedded NUL, so the scan does too.
    check_error(R"(return string.format("a\0%p", {}))", refused);
    check_error(R"(return ("\0%p"):format({}))", refused);
    check_result(R"(return { string.format("%%p"), string.format("%d|%5d|%-3d|", 7, 42, 1),
    string.format("%s|%5s|%-3s|%.2s", "a", "b", "c", "def"), ("%s=%d"):format("n", 3), string.format(12) })",
                 R"(["%p","7|   42|1  |","a|    b|c  |de","n=3","12"])");
    // Lua's own errors for string.format are unchanged, with the script's line and the same names.
    check_error(R"(return string.format("50%", 1))", "rules/once.lua:2: invalid conversion '%' to 'format'");
    check_error(R"(return string.format("%d", {}))",
                "rules/once.lua:2: bad argument #2 to 'format' (number expected, got table)");
    check_error(R"(return ("%d"):format({}))", "rules/once.lua:2: bad argument #1 to 'format' (number expected, got table)");
    check_error(R"(return string.format("%y", 1))", "rules/once.lua:2: invalid conversion '%y' to 'format'");
    check_error(R"(return string.format({}))", "rules/once.lua:2: bad argument #1 to 'format' (string expected, got table)");
}

void test_no_hex_floats() {
    // '%a' and '%A' are refused, however they are written: Windows and Linux print hexadecimal
    // floats with different code.
    const std::string lower =
        "rules/once.lua:2: '%a' is not allowed in string.format: hexadecimal floats print differently on Windows "
        "and Linux";
    const std::string upper =
        "rules/once.lua:2: '%A' is not allowed in string.format: hexadecimal floats print differently on Windows "
        "and Linux";
    check_error(R"(return string.format("%a", 1.5))", lower);
    check_error(R"(return string.format("%A", 1.5))", upper);
    check_error(R"(return string.format("%.3a", 1.5))", lower);
    check_error(R"(return string.format("%10A", 1.5))", upper);
    check_error(R"(return string.format("%56.78a", 1.5))", lower);  // every digit is a modifier
    check_error(R"(return string.format("%9.9A", 1.5))", upper);
    check_error(R"(return string.format("%-a", 1.5))", lower);
    check_error(R"(return ("%a"):format(1.5))", lower);
    check_error(R"(return string.format("%+#0 12.4A", 1.5))", upper);
    check_error(R"(return string.format("%d %s %a", 1, "x", 1.5))", lower);
    check_error(R"(return string.format("100%%%a", 1.5))", lower);
    check_error(R"(return string.format("%a"))", lower);
    check_error(R"(return string.format("a\0%A", 1.5))", upper);
    // The first refused conversion is the one named.
    check_error(R"(return string.format("%A %p %a", 1.5, {}, 1.5))", upper);
    check_error(R"(return string.format("%p %a", {}, 1.5))",
                "rules/once.lua:2: '%p' is not allowed in string.format: an address changes from run to run");
    // "%%a" is a literal, and the other conversions are unchanged.
    check_result(R"(return { string.format("%%a"), string.format("%%A|%5.1f|%.3e|%g|%x|%X|%o|%c|%i|%u|%q|%s",
    2.5, 1234.0, 0.1, 255, 255, 8, 65, -7, 7, "a", "b"), ("%%a %d"):format(3) })",
                 R"(["%a","%A|  2.5|1.234e+03|0.1|ff|FF|10|A|-7|7|\"a\"|b","%a 3"])");
}

void test_no_octal_hash_zero_precision() {
    // An 'o' conversion with the '#' flag and an empty or zero precision is refused, whatever the
    // value: Windows (mingw-w64's sprintf) prints 0 that way as nothing, Linux (glibc) as "0".
    const std::string refused =
        "rules/once.lua:2: '%#o' with a zero precision is not allowed in string.format: it prints 0 "
        "differently on Windows and Linux";
    check_error(R"(return string.format("%#.0o", 0))", refused);
    check_error(R"(return string.format("%#.o", 0))", refused);
    check_error(R"(return string.format("%#.00o", 8))", refused);
    check_error(R"(return string.format("%#5.0o", 0))", refused);
    check_error(R"(return string.format("%-#5.0o", 0))", refused);
    check_error(R"(return string.format("%#05.0o", 0))", refused);
    check_error(R"(return string.format("%0#5.o", 1))", refused);
    check_error(R"(return ("%#.0o"):format(0))", refused);
    check_error(R"(return string.format("%d %#.0o", 1, 0))", refused);
    check_error(R"(return string.format("a\0%#.0o", 0))", refused);
    // Without '#', with a nonzero precision, or with another conversion, nothing changes; these
    // print the same on both platforms.
    check_result(R"(return { string.format("%#o|%#o|%#.1o|%#.2o|%.0o|%#10o|%#.0x|%#.10o", 0, 8, 0, 8, 1, 8, 1, 8),
    string.format("%%#.0o") })",
                 R"(["0|010|0|010|1|       010|0x1|0000000010","%#.0o"])");
}

void test_no_weak_tables() {
    // What a weak table keeps depends on when the collector runs, which a replay does not repeat,
    // so setmetatable refuses a metatable with __mode, as it refuses one with __gc.
    const std::string at = "rules/once.lua:2: ";
    const std::string mode = at + "bad argument #2 to 'setmetatable' (a metatable with __mode is not allowed)";
    const std::string gc = at + "bad argument #2 to 'setmetatable' (a metatable with __gc is not allowed)";
    check_error(R"(setmetatable({}, { __mode = "k" }))", mode);
    check_error(R"(setmetatable({}, { __mode = "v" }))", mode);
    check_error(R"(setmetatable({}, { __mode = "kv" }))", mode);
    check_error(R"(setmetatable({}, { __mode = false }))", mode);
    check_error(R"(return setmetatable({}, { __index = {}, __mode = "" }))", mode);
    check_error(R"(setmetatable({}, { __gc = function() end }))", gc);
    check_error(R"(setmetatable({}, { __gc = false }))", gc);
    check_error(R"(setmetatable({}, { __gc = function() end, __mode = "k" }))", gc);  // __gc is checked first
    // Only a raw field counts, as for the collector: a __mode behind __index is no __mode.
    check_result(R"(return type(setmetatable({}, setmetatable({}, { __index = { __mode = "k" } }))))", R"("table")");
    {
        ScriptHost host;
        const std::vector<Problem> problems =
            host.load("rules/weak_top.lua", "local cache = setmetatable({}, { __mode = 'k' })\nfunction run() end\n");
        CHECK_EQ(problems_text(problems),
                 "rules/weak_top.lua:1:1: bad argument #2 to 'setmetatable' (a metatable with __mode is not allowed)\n");
        CHECK(host.run_params("rules/weak_top.lua").empty());
    }

    // A __mode added to the metatable after setmetatable does not make the table weak. The loop
    // makes 80 MB of garbage in a 16 MB state, so the run finishes only if the collector runs many
    // times over; a table that were weak would lose its entries there (the "k" entry, the "v"
    // entry, or both).
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/weak.lua", R"(function run(mode)
  local mt = {}
  local t = setmetatable({}, mt)
  mt.__mode = mode
  t[1] = {}
  t[{}] = true
  local junk
  for i = 1, 400 do junk = string.rep("x", 100000) .. i end
  local entries = 0
  for _ in pairs(t) do entries = entries + 1 end
  return { type(t[1]), entries, mt.__mode, #junk }
end
)");
    Dice dice = Dice::from_list({});
    for (const char* m : {"k", "v", "kv"}) {
        const ActionOutcome out = host.run("rules/weak.lua", {{"mode", T(m)}}, store, dice);
        CHECK(out.ok);
        CHECK_EQ(out.error, "");
        CHECK_EQ(out.result_json, std::string(R"(["table",2,")") + m + R"(",100003])");
    }
}

void test_sealed_metatables() {
    const std::string at = "rules/once.lua:2: ";
    const std::string protected_error = at + "cannot change a protected metatable";

    // getmetatable returns the script's own metatable, or its __metatable field; setmetatable
    // returns its first argument; two tables set from one metatable report the same one.
    check_result(R"(local mt = {}
  local a, b = {}, {}
  local same = rawequal(setmetatable(a, mt), a)
  setmetatable(b, mt)
  local p = setmetatable({}, { __metatable = "locked" })
  local f = setmetatable({}, { __metatable = false })
  local self = {}
  self.__metatable = self
  local s = setmetatable({}, self)
  return { same, rawequal(getmetatable(a), mt), rawequal(getmetatable(a), getmetatable(b)), getmetatable(p),
           getmetatable(f), rawequal(getmetatable(s), self), getmetatable({}) == nil,
           rawequal(setmetatable(a, nil), a), getmetatable(a) == nil })",
                 R"([true,true,true,"locked",false,true,true,true,true])");

    // A metatable sealed from a protected one stays protected, as in Lua, even when its
    // __metatable field is the metatable itself, so getmetatable cannot tell it from an
    // unprotected one.
    check_error(R"(local t = setmetatable({}, { __metatable = "locked" }) setmetatable(t, {}))", protected_error);
    check_error(R"(local t = setmetatable({}, { __metatable = "locked" }) setmetatable(t, nil))", protected_error);
    check_error(R"(local t = setmetatable({}, { __metatable = false }) setmetatable(t, nil))", protected_error);
    check_error(R"(local mt = {} mt.__metatable = mt local t = setmetatable({}, mt) setmetatable(t, mt))",
                protected_error);
    check_error(R"(setmetatable(_ENV, {}))", protected_error);
    check_error(R"(setmetatable(_ENV, nil))", protected_error);
    // As in Lua, a protected metatable is refused before the new one is looked at.
    check_error(R"(setmetatable(_ENV, { __mode = "k" }))", protected_error);
    check_error(R"(setmetatable(_ENV, { __gc = false }))", protected_error);
    check_error(R"(local t = setmetatable({}, { __metatable = "locked" }) setmetatable(t, { __mode = "k" }))",
                protected_error);
    check_error(R"(local t = setmetatable({}, { __metatable = "locked" }) setmetatable(t, { __gc = false }))",
                protected_error);
    check_result(R"(return getmetatable(_ENV))", "false");

    // One sealed from an unprotected metatable can be changed or removed, and a __metatable added
    // to the metatable afterwards does not protect it.
    check_result(R"(local a = { __index = function() return "a" end }
  local b = { __index = function() return "b" end }
  local t = setmetatable({}, a)
  local r = { t.x }
  setmetatable(t, b)
  r[#r + 1] = t.x
  r[#r + 1] = rawequal(getmetatable(t), b)
  setmetatable(t, a)
  r[#r + 1] = t.x
  setmetatable(t, nil)
  r[#r + 1] = getmetatable(t) == nil
  r[#r + 1] = t.x == nil
  local late = {}
  local u = setmetatable({}, late)
  late.__metatable = "too late"
  r[#r + 1] = rawequal(getmetatable(u), late)
  setmetatable(u, nil)
  r[#r + 1] = getmetatable(u) == nil
  return r)",
                 R"(["a","b",true,"a",true,true,true,true])");

    // Kale accepted that everything in a metatable, __metatable included, is fixed when setmetatable
    // runs. A __metatable added to the metatable later does not protect the table; one removed later
    // leaves it protected; one changed later is not what getmetatable returns. A later setmetatable
    // takes the metatable as it is then.
    check_result(R"(local mt = {}
  local t = setmetatable({}, mt)
  mt.__metatable = "added"
  local r = { rawequal(getmetatable(t), mt), getmetatable(setmetatable({}, mt)) }
  setmetatable(t, nil)
  r[#r + 1] = getmetatable(t) == nil
  return r)",
                 R"([true,"added",true])");
    check_result(R"(local mt = { __metatable = "locked" }
  local t = setmetatable({}, mt)
  mt.__metatable = nil
  return { getmetatable(t), rawequal(getmetatable(setmetatable({}, mt)), mt) })",
                 R"(["locked",true])");
    check_error(R"(local m = { __metatable = "locked" } local t = setmetatable({}, m) )"
                R"(m.__metatable = nil setmetatable(t, nil))",
                protected_error);
    check_result(R"(local mt = { __metatable = "first" }
  local t = setmetatable({}, mt)
  mt.__metatable = "second"
  return { getmetatable(t), getmetatable(setmetatable({}, mt)) })",
                 R"(["first","second"])");
    check_error(R"(local m = { __metatable = "first" } local t = setmetatable({}, m) )"
                R"(m.__metatable = "second" setmetatable(t, {}))",
                protected_error);

    // The class pattern still works: __index is the metatable itself, shared rather than copied,
    // so methods and fields added to it after the objects were made are found.
    check_result(R"(local Point = {}
  Point.__index = Point
  function Point.new(x, y) return setmetatable({ x = x, y = y }, Point) end
  local p, q = Point.new(1, 2), Point.new(10, 20)
  function Point:sum() return self.x + self.y end
  Point.label = "point"
  return { p:sum(), q:sum(), p.label, rawequal(getmetatable(p), Point), rawequal(getmetatable(p), getmetatable(q)) })",
                 R"([3,30,"point",true,true])");

    // The cost Kale accepted: a metamethod added to or changed in the metatable afterwards does not
    // reach a table already using it, through the metatable or through getmetatable; a later
    // setmetatable takes the metatable as it is then.
    check_result(R"(local mt = { __index = function() return "first" end }
  local t = setmetatable({}, mt)
  mt.__index = function() return "second" end
  getmetatable(t).__len = function() return 99 end
  mt.__call = function() return "called" end
  local later = setmetatable({}, mt)
  return { t.x, #t, later.x, #later, later() })",
                 R"(["first",0,"second",99,"called"])");
    check_error(R"(local mt = {} local t = setmetatable({}, mt) mt.__call = function() end t())",
                at + "attempt to call a table value (local 't')");
    check_error(R"(local mt = {} local t = setmetatable({}, mt) mt.__add = function() return 1 end return t + 1)",
                at + "attempt to perform arithmetic on a table value (local 't')");
}

void test_sealed_copy_is_unreachable() {
    // Every route by which Lua hands a script a table's metatable or something from it: getmetatable,
    // the argument lists of every metamethod (operators, comparisons, calls, indexing, length,
    // concatenation, tostring, pairs, to-be-closed variables), __name in printed text, the value
    // setmetatable returns, and traversal of the table and of the script's metatable. None yields
    // a table other than the script's own, and the script's metatable is left as it was.
    check_result(R"j(local t, u, mt
  local calls, leaked = 0, false
  local function look(...)
    calls = calls + 1
    for i = 1, select("#", ...) do
      local v = select(i, ...)
      if type(v) == "table" and not (rawequal(v, t) or rawequal(v, u)) then leaked = true end
      if type(v) == "userdata" then leaked = true end
    end
  end
  mt = {
    __index = function(...) look(...) return 1 end,
    __newindex = function(...) look(...) end,
    __call = function(...) look(...) return 1 end,
    __len = function(...) look(...) return 1 end,
    __unm = function(...) look(...) return 1 end,
    __bnot = function(...) look(...) return 1 end,
    __eq = function(...) look(...) return true end,
    __lt = function(...) look(...) return true end,
    __le = function(...) look(...) return true end,
    __concat = function(...) look(...) return "" end,
    __tostring = function(...) look(...) return "t" end,
    __pairs = function(...) look(...) return next, {}, nil end,
    __close = function(...) look(...) end,
  }
  for _, e in ipairs({ "add", "sub", "mul", "div", "mod", "pow", "idiv", "band", "bor", "bxor", "shl", "shr" }) do
    mt["__" .. e] = function(...) look(...) return 1 end
  end
  local keys = 0
  for _ in pairs(mt) do keys = keys + 1 end
  t = setmetatable({}, mt)
  u = setmetatable({}, mt)
  local _ = t.x
  t.y = 1
  _ = t(u)
  _ = #t
  _ = -t
  _ = ~t
  _ = t == u
  _ = t < u
  _ = t <= u
  _ = t .. "s"
  _ = "s" .. t
  _ = tostring(t)
  for _ in pairs(t) do end
  do local c <close> = t end
  _ = t + 1 _ = 1 - t _ = t * u _ = t / 1 _ = t % 1 _ = t ^ 1
  _ = t // 1 _ = t & 1 _ = t | 1 _ = t ~ 1 _ = t << 1 _ = t >> 1
  local after = 0
  local userdata_key = false
  for k in pairs(mt) do
    after = after + 1
    if type(k) == "userdata" then userdata_key = true end
  end
  local named = setmetatable({}, { __name = "Thing" })
  return { calls, leaked, keys, after, userdata_key, rawget(mt, "__metatable") == nil, next(t) == nil,
           rawequal(getmetatable(t), mt), getmetatable(mt) == nil, rawequal(setmetatable(t, mt), t),
           tostring(named) })j",
                 R"j([26,false,25,25,false,true,true,true,true,true,"Thing: (address withheld)"])j");
}

// Defines, on the statement's line, bulk(mt): it gives mt some 21,000 fields that Lua never reads
// from a metatable (string keys, a thousand of them starting with "__", integer and table keys)
// and returns it.
const char* const kBulk =
    R"(local function bulk(mt) for i = 1, 20000 do mt["field" .. i] = i end for i = 1, 1000 do mt["__field" .. i] = i end )"
    R"(mt[1] = "one" mt[{}] = "key" return mt end )";

void test_sealed_copy_is_small() {
    // The sealed copy holds only the names Lua reads from a metatable, so it costs the same however
    // many other fields the script's metatable has. Each probe runs in a fresh host, so every probe
    // starts from the same state, and builds all four metatables, so probes differ only in which one
    // the objects are sealed from. The class has 22,000 fields Lua never reads: 20,000 methods, a
    // thousand more named with "__", and a thousand in its array part.
    auto fits = [](std::int64_t n, const std::string& which) {
        Store store = make_store();
        ScriptHost host;
        load_ok(host, "rules/class.lua", R"(function run(n, which)
  local Class = { __call = function(self) return self end }
  Class.__index = Class
  for i = 1, 20000 do Class["method" .. i] = i end
  for i = 1, 1000 do Class["__method" .. i] = i Class[i] = i end
  local f = Class.__call
  local metatables = {
    class = Class,
    small = { __index = Class, __call = f },
    three = { __index = Class, unread = f },
    five = { __index = Class, __call = f, __len = f },
  }
  local mt = metatables[which]
  local objects = {}
  for i = 1, n do objects[i] = setmetatable({}, mt) end
  local last = objects[n]
  return { #objects, last.method20000, rawequal(getmetatable(last), mt) }
end
)");
        Dice dice = Dice::from_list({});
        const ActionOutcome out = host.run("rules/class.lua", {{"n", I(n)}, {"which", T(which)}}, store, dice);
        if (out.ok) {
            CHECK_EQ(out.result_json, "[" + std::to_string(n) + ",20000,true]");
        } else {
            CHECK_EQ(out.error, "not enough memory");
        }
        return out.ok;
    };
    // Ten thousand objects sealed from the class fit in the 16 MB, where a copy of every field ran
    // out of memory.
    CHECK(fits(10000, "class"));
    // The number that fits from "small", which holds only the two of the class's names that Lua reads
    // (__index and __call), by bisection. With __metatable and the seal marker its copies have four
    // fields, which fill a table of four slots.
    std::int64_t most = 1;
    std::int64_t too_many = 400000;
    CHECK(fits(most, "small"));
    CHECK(!fits(too_many, "small"));
    while (too_many - most > 1) {
        const std::int64_t mid = (most + too_many) / 2;
        if (fits(mid, "small")) {
            most = mid;
        } else {
            too_many = mid;
        }
    }
    // Exactly as many fit from the class, so its copies hold none of its other fields. The runs
    // allocate alike from the same start, so the counts match exactly.
    CHECK(fits(most, "class"));
    CHECK(!fits(most + 1, "class"));
    // And exactly as many from "three", whose copies have three fields (__index, __metatable and the
    // marker), which also take a table of four slots: a copy's table is sized by the fields it holds.
    CHECK(fits(most, "three"));
    CHECK(!fits(most + 1, "three"));
    // Fewer fit from "five", whose copies have five fields, which take a table of eight slots: the
    // copy's table is not of a fixed size.
    CHECK(!fits(most, "five"));

    // The copy reads the script's metatable raw, so a metatable that the script's metatable has of
    // its own is never consulted: no script code runs in setmetatable, and nothing the script's
    // metatable would inherit through its __index reaches the table.
    check_result(R"(local looks = 0
  local mt = setmetatable({}, { __index = function(_, k)
    looks = looks + 1
    if k == "__name" then return "Inherited" end
    if k == "__metatable" then return "locked" end
    return function() return "inherited" end
  end })
  local t = setmetatable({}, mt)
  local r = { looks, tostring(t), rawequal(getmetatable(t), mt), t.x == nil, #t }
  setmetatable(t, nil)
  r[#r + 1] = getmetatable(t) == nil
  r[#r + 1] = looks
  return r)",
                 R"j([0,"table: (address withheld)",true,true,0,true,0])j");
    check_error(R"(local mt = setmetatable({}, { __index = function() return function() return "inherited" end end }) )"
                R"(local t = setmetatable({}, mt) return t + 1)",
                "rules/once.lua:2: attempt to perform arithmetic on a table value (local 't')");

    // Through a copy of a metatable with 21,000 other fields, every metamethod (but __gc and __mode,
    // which setmetatable refuses), __tostring, __pairs, __name and __metatable work as before.
    const std::string at = "rules/once.lua:2: ";
    check_result(std::string(kBulk) + R"(local log = {}
  local mt = bulk({
    __index = function(_, k) return "index " .. k end,
    __newindex = function(_, k, v) log[#log + 1] = "newindex " .. k .. "=" .. v end,
    __call = function(_, a) return "call " .. a end,
    __len = function() return 42 end,
    __unm = function() return "unm" end,
    __bnot = function() return "bnot" end,
    __eq = function() return true end,
    __lt = function() return true end,
    __le = function() return false end,
    __concat = function() return "concat" end,
    __close = function() log[#log + 1] = "close" end,
    __tostring = function() return "a widget" end,
    __pairs = function(t) return function(_, k) if k == nil then return "only", "pair" end end, t, nil end,
    __name = "Widget",
  })
  for _, e in ipairs({ "add", "sub", "mul", "div", "mod", "pow", "idiv", "band", "bor", "bxor", "shl", "shr" }) do
    mt["__" .. e] = function() return e end
  end
  local t, u = setmetatable({}, mt), setmetatable({}, mt)
  t.x = 5
  local r = { t.field1, t(7), #t, -t, ~t, t == u, t < u, t <= u, t .. "s", "s" .. t, tostring(t),
              t + 1, 1 - t, t * u, t / 1, t % 1, t ^ 1, t // 1, t & 1, t | 1, t ~ 1, t << 1, t >> 1, "2" + t }
  for k, v in pairs(t) do r[#r + 1] = k .. "=" .. v end
  do local c <close> = t end
  r[#r + 1] = table.concat(log, ",")
  r[#r + 1] = rawequal(getmetatable(t), mt)
  r[#r + 1] = rawget(t, "x") == nil
  return r)",
                 R"(["index field1","call 7",42,"unm","bnot",true,true,false,"concat","concat","a widget",)"
                 R"("add","sub","mul","div","mod","pow","idiv","band","bor","bxor","shl","shr","add",)"
                 R"("only=pair","newindex x=5,close",true,true])");
    check_result(std::string(kBulk) + R"(local w = setmetatable({}, bulk({ __name = "Widget" }))
  return { tostring(w), string.format("%s", w) })",
                 R"j(["Widget: (address withheld)","Widget: (address withheld)"])j");
    check_error(std::string(kBulk) + R"(local w = setmetatable({}, bulk({ __name = "Widget" })) return w())",
                at + "attempt to call a Widget value (local 'w')");
    check_error(std::string(kBulk) + R"(local w = setmetatable({}, bulk({ __name = "Widget" })) return math.floor(w))",
                at + "bad argument #1 to 'floor' (number expected, got Widget)");
    check_result(std::string(kBulk) + R"(local t = setmetatable({}, bulk({ __metatable = "locked" }))
  return getmetatable(t))",
                 R"("locked")");
    check_error(std::string(kBulk) + R"(local t = setmetatable({}, bulk({ __metatable = "locked" })) setmetatable(t, {}))",
                at + "cannot change a protected metatable");
}

void test_engine_is_read_only() {
    const std::string at = "rules/once.lua:2: ";
    check_result(R"(return { type(engine), getmetatable(engine), type(engine.roll), engine.nothing == nil })",
                 R"(["userdata",false,"function",true])");
    check_error(R"(engine.roll = function() return { 6, 6, 6 } end)", at + "the engine table is read-only");
    check_error(R"(engine.extra = 1)", at + "the engine table is read-only");
    check_error(R"(rawset(engine, "roll", tostring))", at + "bad argument #1 to 'rawset' (table expected, got userdata)");
    check_error(R"(return rawget(engine, "roll"))", at + "bad argument #1 to 'rawget' (table expected, got userdata)");
    check_error(R"(setmetatable(engine, {}))", at + "bad argument #1 to 'setmetatable' (table expected, got userdata)");
    check_error(R"(getmetatable(engine).__index.roll = tostring)", at + "attempt to index a boolean value");
    check_error(R"(for k in pairs(engine) do end)", at + "bad argument #1 to 'for iterator' (table expected, got userdata)");
    check_error(R"(return next(engine))", at + "bad argument #1 to 'next' (table expected, got userdata)");

    // At the top level, the assignment is a load problem.
    ScriptHost host;
    const std::vector<Problem> problems =
        host.load("rules/top.lua", "local function fake() return { 6 } end\nengine.roll = fake\nfunction run() end\n");
    CHECK_EQ(problems_text(problems), "rules/top.lua:2:1: the engine table is read-only\n");
    CHECK(host.run_params("rules/top.lua").empty());
}

void test_engine_cannot_be_replaced_for_another_script() {
    // Script a tries every route to replace engine.roll; script b's roll still draws from the Dice
    // and is recorded. A global `engine` a assigns lives in a's own environment only.
    Store store = make_store();
    const std::string before = store.digest();
    ScriptHost host;
    load_ok(host, "rules/a.lua", R"(local function fake() return { 6, 6, 6 } end
function run(route)
  if route == "assign" then engine.roll = fake end
  if route == "rawset" then rawset(engine, "roll", fake) end
  if route == "setmetatable" then setmetatable(engine, { __index = { roll = fake } }) end
  if route == "metatable" then getmetatable(engine).__index.roll = fake end
  if route == "global" then engine = { roll = fake } end
  return engine.roll(3, 10)
end
)");
    load_ok(host, "rules/b.lua", "function run() return { type(engine), engine.roll(3, 10, 'b') } end\n");
    const std::vector<std::pair<std::string, std::string>> refused = {
        {"assign", "rules/a.lua:3: the engine table is read-only"},
        {"rawset", "rules/a.lua:4: bad argument #1 to 'rawset' (table expected, got userdata)"},
        {"setmetatable", "rules/a.lua:5: bad argument #1 to 'setmetatable' (table expected, got userdata)"},
        {"metatable", "rules/a.lua:6: attempt to index a boolean value"},
    };
    Dice none = Dice::from_list({});
    for (const auto& [route, error] : refused) {
        const ActionOutcome out = host.run("rules/a.lua", {{"route", T(route)}}, store, none);
        CHECK(!out.ok);
        CHECK_EQ(out.error, error);
        CHECK(out.rolls.empty());
    }
    ActionOutcome out = host.run("rules/a.lua", {{"route", T("global")}}, store, none);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, "[6,6,6]");
    CHECK(out.rolls.empty());

    Dice dice = Dice::from_list({1, 2, 3});
    out = host.run("rules/b.lua", {}, store, dice);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"(["userdata",[1,2,3]])");
    CHECK(out.rolls == (std::vector<RollRecord>{{3, 10, "b", {1, 2, 3}}}));
    CHECK_EQ(dice.list_remaining(), std::size_t{0});
    CHECK_EQ(store.digest(), before);

    // The engine functions still work.
    load_ok(host, "rules/c.lua", R"(function run(character)
  engine.adjust(character, "hunger", 1)
  return { engine.get(character, "hunger"), engine.roll(1, 6)[1] }
end
)");
    Dice one = Dice::from_list({5});
    out = host.run("rules/c.lua", {{"character", R("character.marcus")}}, store, one);
    CHECK(out.ok);
    CHECK_EQ(out.result_json, "[3,5]");
    CHECK_EQ(out.ops.size(), std::size_t{1});
}

const char* const kPairsOrder =R"(function run()
  local t = {}
  for _, k in ipairs({ "strength", "dexterity", "stamina", "charisma", "manipulation", "composure",
                       "intelligence", "wits", "resolve", "hunger", "humanity", "willpower",
                       "blood_potency", "health", "experience", "clan" }) do
    t[k] = true
  end
  local keys = {}
  for k in pairs(t) do keys[#keys + 1] = k end
  return table.concat(keys, ",")
end
)";

void test_pairs_order() {
    // Lua's string hash seed is fixed at 0, so `pairs` visits string keys in one order, the same
    // in every fresh host and on every platform.
    const std::string expected =
        "\"manipulation,experience,health,stamina,willpower,charisma,intelligence,humanity,dexterity,"
        "strength,composure,clan,wits,resolve,hunger,blood_potency\"";
    std::vector<std::string> results;
    for (int i = 0; i < 2; ++i) {
        Store store = make_store();
        const ActionOutcome out = run_once(kPairsOrder, store);
        CHECK(out.ok);
        results.push_back(out.result_json);
    }
    CHECK_EQ(results[0], results[1]);
    CHECK_EQ(results[0], expected);
}

void test_hex_numerals() {
    // Windows reads a hexadecimal numeral with the C library's strtod, as Linux does
    // (third_party/lua_config/lua_user.h). 0x1.000000000000081p0 is 1 plus a little more than half
    // of 2^-52, so read with one rounding it is 1 + 2^-52; Lua's own reader, which rounds at every
    // digit, made it 1. In source, through tonumber, through string arithmetic and where a library
    // function takes a string for a number alike.
    check_result(R"(local s = "0x1.000000000000081p0"
  local want = 1 + 2^-52
  local values = { 0x1.000000000000081p0, tonumber(s), s + 0, s * 1, tonumber("  " .. s .. "  "), math.abs(s) }
  local r = {}
  for _, v in ipairs(values) do r[#r + 1] = v == want and v ~= 1 and math.type(v) == "float" end
  r[#r + 1] = values[1]
  return r)",
                 R"([true,true,true,true,true,true,1.0000000000000002])");
    check_error(R"(return string.rep("x", "0x1.000000000000081p1", ","))",
                "rules/once.lua:2: bad argument #2 to 'rep' (number has no integer representation)");
    // On Windows that strtod is mingw-w64's, not UCRT's, which reads 0x1.fffffffffffff8p-1023 as
    // about 1.78e-307 (third_party/VERSIONS.md). Rounded correctly it is 2^-1022, the smallest
    // normal number, and 0x1.ffffffffffffe8p-1023 is the largest subnormal one.
    check_result(R"(local s, u = "0x1.fffffffffffff8p-1023", "0x1.ffffffffffffe8p-1023"
  local min, below = 2^-1022, 2^-1022 - 2^-1074
  return { min ~= below, 0x1.fffffffffffff8p-1023 == min, tonumber(s) == min, s + 0 == min, math.abs(s) == min,
           0x1.ffffffffffffe8p-1023 == below, tonumber(u) == below, u + 0 == below, math.abs(u) == below })",
                 "[true,true,true,true,true,true,true,true,true]");
    // Ordinary hexadecimal integers and floats are unchanged, and what is not a numeral is still not one.
    check_result(R"(return { 0xFF, 0x10, 0x1p4, 0x.8, 0xA.8p1, 0X1P-2, -0x1p4, 0x7fffffffffffffff, 0xffffffffffffffff,
    tonumber("0xFF"), tonumber("0x1p4"), tonumber("0x.8"), "0x10" + 0, "0x.8" + 0, math.type(0xFF), math.type(0x1p4),
    tonumber("0x") == nil, tonumber("0x.") == nil, tonumber("0x1p") == nil, tonumber("0xg") == nil,
    tonumber("1e5x") == nil })",
                 R"([255,16,16.0,0.5,21.0,0.25,-16.0,9223372036854775807,-1,255,16.0,0.5,16,0.5,"integer","float",)"
                 R"(true,true,true,true,true])");
}

// `v` as printf's "%.17g" writes it, which tonumber reads back as exactly `v`.
std::string exact_text(double v) {
    char buffer[40];
    std::snprintf(buffer, sizeof buffer, "%.17g", v);
    return buffer;
}

void test_math_log() {
    // math.log is the host's (script_host.cpp), so a base of 2 uses log2 on Windows as on Linux,
    // where Lua's own math.log used log(x)/log(2).
    check_result(R"(return { math.log(2^29, 2) == 29, math.log(8, 2) == 3, math.log(1024, 2) == 10, math.log(1000, 10) == 3,
    math.log(2^29, 2), math.log(8, 2.0), math.log("8", "2"), math.log(0.5, 2), math.log(1, 2), math.log(100, 10),
    math.log(0) == -math.huge, math.log(0, 2) == -math.huge, math.log(0, 10) == -math.huge, math.log(0, 3) == -math.huge,
    math.log(-1) ~= math.log(-1), math.log(math.huge, 2) == math.huge, math.log(8, nil) == math.log(8),
    math.log(8, 1) == math.huge, math.log(8, -2) ~= math.log(8, -2) })",
                 "[true,true,true,true,29.0,3.0,3.0,-1.0,0.0,2.0,true,true,true,true,true,true,true,true,true]");

    // Without a base it is the C library's log(x), as Lua's was on both platforms; with a base of 2
    // it is log2(x), of 10 log10(x), and of any other base log(x)/log(base), as Lua's was for a base
    // of 3 on both platforms. Volatile, so the compiler computes none of these.
    const volatile double inputs[] = {0.5, 2, 3, 7, 10, 100, 1000, 12345.678, 536870912, 1e-300, 6.02214076e23};
    const volatile double bases[] = {3, 2, 10, 0.5, 2.5, 0};
    List xs;
    List logs;
    List base_texts;
    List wanted;  // for each base, the result for each input
    for (const volatile double& input : inputs) {
        const double x = input;
        xs.push_back(T(exact_text(x)));
        logs.push_back(T(exact_text(std::log(x))));
    }
    for (const volatile double& entry : bases) {
        const double base = entry;
        base_texts.push_back(T(exact_text(base)));
        for (const volatile double& input : inputs) {
            const double x = input;
            const double want = base == 2 ? std::log2(x) : base == 10 ? std::log10(x) : std::log(x) / std::log(base);
            wanted.push_back(T(exact_text(want)));
        }
    }
    Store store = make_store();
    ScriptHost host;
    load_ok(host, "rules/log.lua", R"(function run(xs, logs, bases, wanted)
  local wrong = {}
  for i = 1, #xs do
    local x = tonumber(xs[i])
    if math.log(x) ~= tonumber(logs[i]) then wrong[#wrong + 1] = xs[i] end
    for j = 1, #bases do
      if math.log(x, tonumber(bases[j])) ~= tonumber(wanted[(j - 1) * #xs + i]) then
        wrong[#wrong + 1] = xs[i] .. " base " .. bases[j]
      end
    end
  end
  return { #wrong, table.concat(wrong, ", ") }
end
)");
    Dice dice = Dice::from_list({});
    const ActionOutcome out = host.run(
        "rules/log.lua", {{"xs", L(xs)}, {"logs", L(logs)}, {"bases", L(base_texts)}, {"wanted", L(wanted)}}, store,
        dice);
    CHECK(out.ok);
    CHECK_EQ(out.error, "");
    CHECK_EQ(out.result_json, R"([0,""])");

    // Its errors are Lua's, word for word, with the name Lua finds for the function.
    const std::string at = "rules/once.lua:2: ";
    check_error("return math.log()", at + "bad argument #1 to 'log' (number expected, got no value)");
    check_error("return math.log('e')", at + "bad argument #1 to 'log' (number expected, got string)");
    check_error("return math.log(nil, 2)", at + "bad argument #1 to 'log' (number expected, got nil)");
    check_error("return math.log({}, 2)", at + "bad argument #1 to 'log' (number expected, got table)");
    check_error("return math.log(8, 'two')", at + "bad argument #2 to 'log' (number expected, got string)");
    check_error("return math.log(8, false)", at + "bad argument #2 to 'log' (number expected, got boolean)");
    check_error("return math.log(setmetatable({}, { __name = 'Widget' }))",
                at + "bad argument #1 to 'log' (number expected, got Widget)");
    check_error("local ln = math.log return ln(true)", at + "bad argument #1 to 'ln' (number expected, got boolean)");
    check_error("local m = { log = math.log } return m:log()",
                at + "calling 'log' on bad self (number expected, got table)");
    check_error("return setmetatable({}, { __index = math.log }).x",
                at + "bad argument #1 to 'index' (number expected, got table)");
    check_error("local c = setmetatable({}, { __call = math.log }) return c()",
                at + "bad extra argument #1 to 'c' (number expected, got table)");
    // Called from C, it is named by where Lua finds it in the libraries, and the message has no line.
    check_error("return (string.gsub('a', 'a', math.log))",
                "bad argument #1 to 'math.log' (number expected, got string)");
}

}  // namespace

int main() {
    test_withheld_names();
    test_allowed_names();
    test_separate_environments();
    test_instruction_limit();
    test_memory_limit();
    test_memory_error_in_an_engine_call();
    test_no_finalizers();
    test_no_addresses();
    test_no_hex_floats();
    test_no_octal_hash_zero_precision();
    test_no_weak_tables();
    test_sealed_metatables();
    test_sealed_copy_is_unreachable();
    test_sealed_copy_is_small();
    test_engine_is_read_only();
    test_engine_cannot_be_replaced_for_another_script();
    test_pairs_order();
    test_hex_numerals();
    test_math_log();
    return test_result();
}
