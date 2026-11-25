Revision: 2

# BRIEF-S1-03: Entity store and dice

## Goal

Implement the two parts every change to the game passes through: the **entity store**, which holds all game state and accepts changes only as checked operations, and **dice**, the engine's own seeded random number generator (or an explicit list of results for tests). Both must behave identically on Windows and Linux, because tests compare results across the two.

## Where this brief sits

Phase 2. Starts when BRIEF-S1-01 is merged. Runs in parallel with 02 (loader), 04 (model interface) and 05 (save files); you share no files with them. BRIEF-S1-06 (script host) starts when you are merged; BRIEF-S1-07 (game builder) starts when you and 02 are merged.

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

Section 8, game state:

> Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML.
>
> State changes only through **operations**. There are four: set a value, adjust an integer by an amount, add to a list, remove from a list. The engine checks every operation against the schema and refuses any that does not fit. Each accepted operation is appended to the **operation log**, an ordered record of every change since the session began. Scripts and the model cannot change state any other way, and scripts cannot invent values the schema does not declare.
>
> The log is what the rest of the design leans on: a save is a snapshot plus the log, a replay is the log, and a change proposed by the model is a list of operations to check.

> **V5 check.** A Health or Willpower tracker takes two kinds of damage. It is three integers (size, superficial, aggravated), with a script rule for what happens when the tracker is full. Hunger, a resource that rises and falls in play, is one integer from 0 to 5. The engine has no "tracker" type and needs none.
>
> **Opposite check.** A d20 character is hit points, ability scores and a list of conditions in the same store, declared by a different schema. No engine change is needed.

Section 12, dice:

> **Dice.** The engine has its own small random number generator (PCG32, an established algorithm of about twenty lines), not the standard library's, whose results differ between compilers. Given a **seed** (a starting number), it produces the same dice on every machine, and the stage-one tests check this on both target platforms. A test may instead supply an explicit list of dice, used in order. Every roll is written to the operation log.

(Writing the log is done by the session, BRIEF-S1-08. The store does not log; it reports what it applied.)

A note carried from the decision log: **the store must leave room for per-viewer visibility**, which arrives in stage 4 (who may see which values). Do not build visibility now. Do keep every read of state going through `find`, `get` and `ids`, so a filter can be added there later without changing callers.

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

## What to build

Two static libraries: `engine_store` in `src/store/` and `engine_dice` in `src/dice/`, each linking `engine_common` and `engine_warnings`.

### `check_value`

Returns `""` if the value fits, otherwise a short reason (no entity or value name in front; the caller adds that):

- The value's kind must equal `decl.kind`: `expected an integer, got text` (use `kind_name` for both).
- Integer: if `min` is set and the value is below it, `<v> is below the minimum <min>`; if `max` is set and it is above, `<v> is above the maximum <max>`.
- Reference: `exists(id)` must be true: `unknown reference '<id>'`.
- List: every element must have kind `*decl.items` (`element 2: expected a reference, got text`, counting from 1), no element may itself be a list, and every reference element must exist (`element 2: unknown reference '<id>'`).

### `Store`

- `insert`: refuse with a reason if the entity's kind has no schema (`no schema for kind '<kind>'`), the ID is already present (`duplicate entity '<id>'`), a declared value is missing (`missing value '<name>'`), an undeclared value is present (`'<name>' is not a value of kind '<kind>'`), or a value does not fit (`<name>: <reason>`). References are **not** checked on insert (entities arrive one at a time); pass an `exists` that returns true.
- `apply`: refuse with a reason, changing nothing, if the entity is unknown (`unknown entity '<id>'`) or the value undeclared (`'<value>' is not a value of '<id>'`). Then, with references checked against the IDs in the store:
  - `Set`: `arg` must fit the declaration.
  - `Adjust`: the value must be an integer (`cannot adjust '<value>': it is not an integer`), `arg` an integer, the sum must not overflow, and the result must fit the range.
  - `Add`: the value must be a list; `arg` must fit `items`; it is appended.
  - `Remove`: the value must be a list; the first element equal to `arg` is removed; if none is equal, `'<arg>' is not in <id>.<value>` (with `to_display` for `arg`).
  - Every refusal is prefixed with `<id>.<value>: `, for example `character.player.hunger: 6 is above the maximum 5`.
- `begin` / `commit` / `rollback`: `begin` saves a copy of the entities (stage-one states hold dozens of entities, so copying is cheap and simple) and starts recording applied operations. `commit` drops the copy and returns the recorded operations. `rollback` restores the copy. Calling `begin` inside a transaction, or `commit`/`rollback` outside one, throws `std::logic_error`.
- `digest` exactly as the header comment says. Tests on both platforms compare it.

### `Pcg32` and `Dice`

- Implement PCG32 exactly as the reference C implementation's `pcg32_srandom_r`, `pcg32_random_r` and `pcg32_boundedrand_r` (minimal C library from pcg-random.org, licence Apache 2.0 or MIT; write the twenty or so lines yourself rather than vendoring it). In outline: seeding sets `state = 0`, `inc = (sequence << 1) | 1`, steps once, adds `seed` to `state`, and steps again. A step is `state = old * 6364136223846793005 + inc`; the output is the 32-bit value `((old >> 18) ^ old) >> 27` rotated right by `old >> 59`. `below(bound)` rejects outputs below `(-bound) % bound` (in 32-bit unsigned arithmetic) and returns `r % bound`. All arithmetic is on `std::uint64_t` / `std::uint32_t`.
- Test vector: the reference demo seeded with `(42, 54)` produces `0xa15c02b7 0x7b47f409 0xba1d3330 0x83d2f293 0xbfa4784b 0xcbed606e` first (checked against the reference code when this brief was written). Your implementation must reproduce it.
- `Dice::seeded(seed)` uses `Pcg32(seed, 54)`. Each die is `1 + below(sides)`, drawn in order.
- `Dice::from_list` returns listed values in order; errors as the header says, with messages such as `the dice list ran out: 3 dice wanted, 1 left` and `listed die 7 is outside 1..6`.

## Tests (`tests/store/` label `store`, `tests/dice/` label `dice`)

Build schemas in C++ in the tests (the loader is not available to you). Use a small V5-flavoured schema and a d20-flavoured one to show the store needs nothing system-specific. Cover at least:

- `check_value` for every kind and every failure message above.
- `insert` for each refusal.
- `apply` for each operation, each refusal, and that a refused operation leaves `digest()` unchanged.
- Adjust overflow near `INT64_MAX`.
- A transaction that applies three operations and commits returns them in order; one that rolls back restores the exact previous `digest()`.
- `digest` of a fixed small state against a value written into the test, so a change to the format is noticed.
- PCG32 against the test vector; `below` stays in range for bounds 1, 2, 10, 20 and 1000 over many draws; `Dice::seeded(7).roll(10, 10)` against values written into the test (these must be the same on Windows and Linux; CI checks both).
- `Pcg32::state()` round-trip: a generator rebuilt from a saved state continues with the same numbers.
- Dice from a list: in order, running out, value out of range, count and sides limits.

## Files you may create or change

`src/store/**`, `src/dice/**`, `tests/store/**` and `tests/dice/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L store --output-on-failure
ctest --test-dir build -L dice --output-on-failure
```

Each ends with `100% tests passed`.

## Out of scope

- Reading schemas from TOML (game builder, BRIEF-S1-07), writing the log or saves (BRIEF-S1-05 and 08), scripts (BRIEF-S1-06).
- Per-viewer visibility (stage 4). Any "tracker", "resource" or other rules-specific type.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
