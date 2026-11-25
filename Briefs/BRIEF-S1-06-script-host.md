Revision: 2

# BRIEF-S1-06: Script host

## Goal

Implement the script host: the one wrapper around Lua 5.5 through which an experience's rule scripts run. Scripts run in a sandbox, read state through the store, change it only through the four checked operations, and get dice only from the engine, so that every run can be replayed exactly. An action's script either succeeds completely or changes nothing.

## Where this brief sits

Phase 3. Starts when BRIEF-S1-03 (store and dice) is merged. Runs in parallel with 07 (game builder) and with any phase-2 brief still running; you share no files with them. BRIEF-S1-08 (session) uses your work.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless"); other programs attach to it later.
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
> - **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.
>
> macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON) and libcurl (HTTPS, Anthropic backend only). Do not add any other library, including a unit-test framework. Each dependency is confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`) | `.cpp` files only, never a header under `include/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

### Repository layout and who owns what

Stage one is built by ten briefs. Each file belongs to exactly one brief, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `CMakeLists.txt`, `.gitattributes`, `.gitignore`, `.github/workflows/build.yml`, `third_party/**`, `include/engine/*.hpp`, `src/common/**`, `tests/support/**`, `tests/skeleton/**`, `README.md` | BRIEF-S1-01 (skeleton) |
| `src/loader/**`, `tests/loader/**` | BRIEF-S1-02 (loader) |
| `src/store/**`, `src/dice/**`, `tests/store/**`, `tests/dice/**` | BRIEF-S1-03 (entity store and dice) |
| `src/model/**`, `tests/model/**` | BRIEF-S1-04 (model interface) |
| `src/save/**`, `tests/save/**` | BRIEF-S1-05 (save and load files) |
| `src/script/**`, `tests/script/**` | BRIEF-S1-06 (script host) |
| `src/game/**`, `tests/game/**` | BRIEF-S1-07 (game builder) |
| `src/session/**`, `tests/session/**` | BRIEF-S1-08 (session and turn loop) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S1-09 (command-line program) |
| `examples/v5_sample/**`, `tests/acceptance/**` | BRIEF-S1-10 (sample experience and acceptance) |

The public headers in `include/engine/` were written by BRIEF-S1-01 and are **frozen**: do not change them. If a header stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, giving every test the CTest label of its part (for example `LABELS loader`). The top-level `CMakeLists.txt` already adds every one of these directories.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 skeleton | first, alone |
| 2 | 02 loader, 03 store and dice, 04 model interface, 05 save files | 01 is merged; these four run in parallel |
| 3 | 06 script host, 07 game builder | 06 needs 03 merged; 07 needs 02 and 03 merged; 06 and 07 run in parallel with each other and with any phase-2 brief still running |
| 4 | 08 session and turn loop | 02 to 07 all merged |
| 5 | 09 command-line program | 08 merged |
| 6 | 10 sample experience and acceptance | 09 merged |

Briefs that run in parallel own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators (`std::filesystem::path::generic_string()`), so output is identical on both platforms.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
- Compile cleanly with `-Wall -Wextra` on GCC; the skeleton turns these on for engine code but not for third-party code.

### Building and testing

On **Linux** (Debian or Ubuntu package names; other distributions have equivalents):

```
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

On **Windows**, in the "MSYS2 UCRT64" shell (not the plain MSYS shell):

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only your part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.4 and later print `100% tests passed out of N`, and earlier versions print `100% tests passed, 0 tests failed out of N`. Either is a pass.

The repository's continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

## The design you are building

Section 6, scripting:

> Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.
>
> Lua is untyped, so mistakes appear only when a script runs. The validator (D-011) therefore runs scripts against test cases.

> **V5 check.** A V5 roll is a pool of ten-sided dice in which some dice are Hunger dice and change the meaning of certain results. The engine rolls the pool and passes each die with a tag saying which kind it is; the script decides what the tags mean. The engine knows nothing about Hunger.
>
> **Opposite check.** A d20 check is one twenty-sided die plus a modifier against a target number: a shorter script over the same engine dice call. Nothing here is V5-specific.

Section 10, how an action runs:

> For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.

Section 13, what the validator checks about scripts: it "loads every script; and checks that each action's script matches the parameters the action declares."

The design's two terms in practice: the script asks the engine for dice with `engine.roll(count, sides, tag)`, and the tag is recorded with the roll (so a V5 script can roll its Hunger dice as a separate call tagged `"hunger"`). The script's operations are applied to the store inside a transaction as the script makes them, so the script sees its own changes; if anything fails, the whole transaction is rolled back, which gives the same result as checking them all at the end.

## Interfaces you must honour

```cpp
// include/engine/value.hpp
#pragma once
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace engine {

// The five kinds of value an entity can hold (design section 8).
enum class ValueKind { Integer, Boolean, Text, Reference, List };

// A reference to another entity, by ID.
struct Ref {
    std::string id;
    friend bool operator==(const Ref&, const Ref&) = default;
};

struct Value;
using List = std::vector<Value>;  // elements are never lists themselves

struct Value {
    std::variant<std::int64_t, bool, std::string, Ref, List> data;
    ValueKind kind() const;
    friend bool operator==(const Value&, const Value&) = default;
};

// Kind names as written in data files: "integer", "boolean", "text", "reference", "list".
const char* kind_name(ValueKind);
bool parse_kind_name(std::string_view, ValueKind& out);

// For people and the model: 3, true, "a \"quoted\" text", character.marcus, [1, 2]
std::string to_display(const Value&);

}  // namespace engine
```
```cpp
// include/engine/schema.hpp
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "engine/problem.hpp"
#include "engine/value.hpp"

namespace engine {

// Declaration of one value of an entity kind, or of one parameter of an action.
struct ValueDecl {
    std::string name;                     // "hunger", or an entity ID such as "attribute.charisma"
    ValueKind kind = ValueKind::Integer;
    std::optional<std::int64_t> min;      // integers only
    std::optional<std::int64_t> max;      // integers only
    std::optional<ValueKind> items;       // lists only: Integer, Boolean, Text or Reference
    std::optional<Value> default_value;   // values only; never set for parameters
    bool storyteller = false;             // values only: the Storyteller may set it directly
    SourcePos pos;                        // where it is declared
};

// The schema of one kind of entity, from rules/schema/<kind>.toml.
struct KindSchema {
    std::string kind;                         // "character"
    std::map<std::string, ValueDecl> values;  // by value name
};

struct Schema {
    std::map<std::string, KindSchema> kinds;  // by kind
    const ValueDecl* find(std::string_view kind, std::string_view value) const;  // nullptr if undeclared
};

// An action the model can invoke with a tool call (design section 10).
struct ActionDecl {
    std::string id;                           // "action.check"
    std::string description;                  // shown to the model
    std::string script;                       // relative path of its Lua file: "rules/actions/check.lua"
    std::map<std::string, ValueDecl> params;  // by parameter name; every parameter is required
    SourcePos pos;                            // position of the `script` key
};

}  // namespace engine
```
```cpp
// include/engine/store.hpp
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "engine/schema.hpp"
#include "engine/value.hpp"

namespace engine {

struct Entity {
    std::string id;                        // "character.marcus"
    std::string kind;                      // "character"
    std::map<std::string, Value> values;   // by value name
    friend bool operator==(const Entity&, const Entity&) = default;
};

enum class OpType { Set, Adjust, Add, Remove };

// One change to state (design section 8).
struct Op {
    OpType type = OpType::Set;
    std::string entity;  // entity ID
    std::string value;   // value name
    Value arg;           // Set: the new value; Adjust: an Integer amount; Add/Remove: one list element
    friend bool operator==(const Op&, const Op&) = default;
};

// Checks `v` against `decl`. Returns "" if it fits, otherwise a reason such as "0 is below the minimum 1".
// `exists` says whether an entity ID exists; it is used for references and lists of references.
std::string check_value(const ValueDecl& decl, const Value& v,
                        const std::function<bool(std::string_view)>& exists);

class Store {
public:
    explicit Store(Schema schema);

    // Adds an entity when a session starts or a snapshot loads. Not an operation and not logged.
    // Checks the kind has a schema, every declared value is present, no undeclared value is present,
    // and every value fits (references are not checked here). Returns "" or the reason it was refused.
    std::string insert(Entity e);

    const Schema& schema() const;
    const Entity* find(std::string_view id) const;                       // nullptr if absent
    const Value* get(std::string_view id, std::string_view value) const; // nullptr if absent
    std::vector<std::string> ids() const;                                // sorted

    // Checks `op` against the schema and current state. If it fits, applies it and returns "".
    // Otherwise returns the reason and changes nothing.
    std::string apply(const Op& op);

    // Transactions: between begin() and commit()/rollback(), applied operations are recorded.
    // commit() returns them in order; rollback() restores the state at begin(). Not nestable.
    void begin();
    std::vector<Op> commit();
    void rollback();
    bool in_transaction() const;

    // Fingerprint of the whole state: to_hex16 of fnv1a64 over the lines "<id>.<value> = <to_display>\n"
    // for every entity in ID order and every value in name order.
    std::string digest() const;

private:
    Schema schema_;
    std::map<std::string, Entity, std::less<>> entities_;
    std::optional<std::map<std::string, Entity, std::less<>>> saved_;  // state at begin()
    std::vector<Op> pending_;
};

}  // namespace engine
```
```cpp
// include/engine/dice.hpp
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace engine {

// PCG32 (pcg32_random_r from the PCG reference C implementation, www.pcg-random.org).
class Pcg32 {
public:
    struct State {
        std::uint64_t state = 0;
        std::uint64_t inc = 0;
        friend bool operator==(const State&, const State&) = default;
    };
    Pcg32(std::uint64_t seed, std::uint64_t sequence = 54);  // as pcg32_srandom_r(seed, sequence)
    explicit Pcg32(State s);
    std::uint32_t next();                      // pcg32_random_r
    std::uint32_t below(std::uint32_t bound);  // pcg32_boundedrand_r: uniform in [0, bound), bound >= 1
    State state() const;
private:
    State s_;
};

struct DiceError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The only source of dice in the engine: either seeded, or an explicit list used in order.
class Dice {
public:
    static Dice seeded(std::uint64_t seed);
    static Dice from_state(Pcg32::State s);
    static Dice from_list(std::vector<int> values);

    // Rolls `count` dice of `sides` sides, in order. Seeded: each die is 1 + below(sides).
    // List: takes the next `count` values. Throws DiceError if count is outside 0..100, sides is
    // outside 2..1000, the list runs out, or a listed value is outside 1..sides.
    std::vector<int> roll(int count, int sides);

    bool is_list() const;
    Pcg32::State rng_state() const;    // seeded only; a default State for a list
    std::size_t list_remaining() const;

private:
    std::optional<Pcg32> rng_;
    std::vector<int> list_;
    std::size_t next_ = 0;
};

}  // namespace engine
```
```cpp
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
```

## What to build

A static library `engine_script` in `src/script/`, linking `engine_store`, `engine_dice`, `engine_common`, `engine_warnings` and (privately) `lua`. Lua headers are included only under `src/script/`. Lua is compiled as C, so include its headers inside `extern "C" { }`.

### One Lua state, a fixed seed, and limits

- One `lua_State` per `ScriptHost`, created with a custom allocator that refuses allocations beyond **16 MB** in total (Lua then raises a memory error).
- The Lua hash seed must be fixed so that `pairs` visits string keys in the same order every run. BRIEF-S1-01 arranged this for the vendored Lua and recorded how in `third_party/VERSIONS.md`; read it, and if your state creation bypasses it (for example by calling `lua_newstate` with a seed argument), pass 0.
- An instruction limit: a count hook (`lua_sethook` with `LUA_MASKCOUNT`, every 1000 instructions) raises `script exceeded the instruction limit` once a single `load` or `run` has executed more than **1,000,000** instructions.

### The sandbox

Each script gets its own environment table, so two scripts can both define `run`. The environment's `__index` is a shared, read-only base table holding only:

- `assert`, `error`, `ipairs`, `next`, `pairs`, `select`, `tonumber`, `tostring`, `type`, `rawequal`, `rawget`, `rawlen`, `rawset`, `getmetatable`, `setmetatable`;
- `string` (without `string.dump`), `table`, `math` (without `math.random` and `math.randomseed`), `utf8`;
- `engine`, described below.

Not available: `print`, `load`, `loadfile`, `dofile`, `require`, `collectgarbage`, `pcall`, `xpcall`, `coroutine`, `io`, `os`, `debug`, `package`. (`pcall` and `xpcall` are left out so a script cannot catch the instruction or memory limit and carry on.) Open only the libraries you need, using `luaL_requiref` for `base`, `string`, `table`, `math` and `utf8` (or Lua 5.5's equivalent; check the vendored `lualib.h`), then copy the allowed names into the base table.

### The `engine` table

| Function | Does |
|---|---|
| `engine.get(id, value)` | Returns the value: integer, boolean, string (text and references both come back as strings), or a new array table for a list. Errors if the entity or value does not exist. |
| `engine.set(id, value, v)` | `Set` operation. |
| `engine.adjust(id, value, n)` | `Adjust` operation; `n` must be an integer. |
| `engine.add(id, value, v)` | `Add` operation. |
| `engine.remove(id, value, v)` | `Remove` operation. |
| `engine.roll(count, sides [, tag])` | Rolls through the `Dice` given to `run`; returns an array of integers. `tag` defaults to `""`. Every roll is recorded in `ActionOutcome::rolls`. |

Converting a Lua argument to a `Value` uses the declaration from `store.schema().find(kind, value)` (the entity's kind is in the store): an integer-valued Lua number for integers (a float such as `2.5` is an error: `expected an integer`), a boolean for booleans, a string for text and references, an array table of such for lists. A refused operation raises a Lua error with the store's reason, so the script stops.

**Crossing the C boundary safely.** Lua is C code and raises errors with `longjmp`, which skips C++ destructors. In every engine function, do the C++ work inside an inner block that catches all exceptions and ends before any call to `lua_error`/`luaL_error`; never let a C++ exception or a live C++ object cross a Lua error. A `DiceError` from `Dice::roll` is caught there, remembered, and turned into a Lua error; after `lua_pcall` returns, `run` rolls back and rethrows the remembered `DiceError` (a test whose dice list runs out must fail loudly, not look like a script error).

### `load`

Compile with `luaL_loadbufferx` in text mode only (`"t"`, so precompiled bytecode is refused), with chunk name `"@" + path` so Lua's messages begin with `path:line:`. Set the chunk's environment (its first upvalue) to the script's environment table, and run it. Problems:

- Syntax error or runtime error at load: one problem at the line Lua reports (column 1), message being Lua's text without the leading `path:line: `.
- No global function `run` in the script's environment afterwards: `script defines no function 'run'` at `path:1:1`.

### `run_params`

The parameter names of `run`, in order, from `lua_getlocal(L, nullptr, i)` with the function on top of the stack. A variadic `run(...)` has no names and is reported by the game's script check (BRIEF-S1-08) as a mismatch.

### `run`

1. `store.begin()`.
2. Push `run` and, for each name from `run_params`, the matching argument converted to Lua (missing names push `nil`), then `lua_pcall` with a message handler that adds nothing (Lua's own `path:line:` prefix is enough).
3. On success: convert the return value to JSON (below), `ops = store.commit()`, `ok = true`.
4. On any error: `store.rollback()`, `ok = false`, `error` = the message. Rethrow a remembered `DiceError` at this point.
5. `rolls` always holds every roll made, in order, even on failure (the session must log them, or a reloaded game would draw different dice).

Return value to JSON: `nil` or nothing gives `null`; booleans, integers and strings as themselves; other numbers as JSON numbers; a table whose keys are exactly 1..n gives an array; a table whose keys are all strings gives an object with keys sorted; anything else (functions, mixed tables, nesting deeper than 8) gives `ok = false` with `the script returned a value that cannot be sent to the model`. Write JSON yourself or with nlohmann/json in a `.cpp` file.

## Tests (`tests/script/`, label `script`)

Build a `Store` with a schema written in C++ and use `Dice::from_list` for exact dice. Cover at least:

- A V5-flavoured check: a script with `run(character, pool, difficulty)` that reads ratings with `engine.get`, rolls normal dice and separately rolls `hunger` dice tagged `"hunger"`, counts dice of 6 or more, and returns `{ successes = n, passed = n >= difficulty }`. Check `result_json`, `rolls` and tags.
- A d20-flavoured check: `run(bonus, target)` rolls one twenty-sided die; same mechanism, no engine change.
- Operations: a script that adjusts and adds; the returned `ops` are in order and applied. A script that applies one operation and then errors leaves `store.digest()` unchanged.
- A refused operation (above the maximum) fails the action with the store's reason and rolls back.
- `run_params` order; `load` problems for a syntax error (right line), for a missing `run`, and for bytecode.
- Sandbox: each of `print`, `os`, `io`, `require`, `load`, `pcall`, `math.random`, `string.dump`, `debug` is `nil` inside a script.
- `while true do end` stops with the instruction-limit error; building a huge table stops with a memory error; the host still works for the next call.
- A dice list that runs out makes `run` throw `DiceError`, and the store is rolled back.
- Determinism: a script that builds a table with string keys and returns `table.concat` of the keys in `pairs` order gives the same string in two fresh `ScriptHost`s (CI checks it is also the same on both platforms; write the expected string into the test).

## Files you may create or change

`src/script/**` and `tests/script/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L script --output-on-failure
```

It ends with `100% tests passed`. Also `grep -rl "lua.h\|lauxlib.h\|lualib.h" src include` prints only files under `src/script/`.

## Out of scope

- Deciding which script an action uses, checking arguments from the model, logging: the session (BRIEF-S1-08).
- Shared helper modules between scripts (`require`), coroutines, static type checking of scripts.
- Any V5 rule in engine code.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
