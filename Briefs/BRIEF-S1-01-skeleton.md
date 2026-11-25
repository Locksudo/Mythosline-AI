Revision: 2

# BRIEF-S1-01: Build skeleton, vendored dependencies and shared headers

## Goal

Create the repository's build skeleton so that nine later briefs can work on separate parts at the same time without touching the same files. You set up CMake, vendor the three bundled third-party libraries, write every public header the parts will share, implement the few small shared helpers, and add a continuous-integration workflow that builds and tests on Linux and on Windows (MSYS2 UCRT64). When you finish, the project configures, builds and passes its tests on both platforms, although almost nothing is implemented yet.

## Where this brief sits

Phase 1. It runs first and alone; every other brief depends on it.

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

From the design, section 2 (stage one), the part you own:

> | Build skeleton | CMake project, vendored toml++, Lua and nlohmann/json, test runner |

From section 4, the dependencies:

> | Dependency | What it does for the engine | Licence | How it is contained |
> |---|---|---|---|
> | toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
> | Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
> | nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
> | libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; tests do not need it |

"Test runner" means CTest, which comes with CMake, plus a tiny assertion header of your own. No unit-test framework is used, because every third-party dependency needs its own logged decision and none was made for one.

## What to build

### 1. Vendored libraries, in `third_party/`

- `third_party/tomlplusplus/toml.hpp`: the single-header release of toml++ (latest 3.x release; 3.4.0 was current when this brief was written), plus its `LICENSE`.
- `third_party/nlohmann/json.hpp`: the single-header `json.hpp` from the latest 3.x release of nlohmann/json (3.12.0 was current when this brief was written), plus its `LICENSE.MIT`.
- `third_party/lua/`: the `src/` directory of the latest Lua 5.5 release from lua.org (5.5.0 or a later 5.5 patch), plus its licence text (copy it from the end of `lua.h` or from the release's documentation into `third_party/lua/LICENSE`).
- `third_party/VERSIONS.md`: for each library, the exact version, where you downloaded it from, the date, and the SHA-256 of each downloaded archive or header.
- `third_party/CMakeLists.txt` defining three targets:
  - `tomlplusplus`: an INTERFACE library whose include directory is `third_party/tomlplusplus`.
  - `nlohmann_json`: an INTERFACE library whose include directory is `third_party/nlohmann`.
  - `lua`: a STATIC library compiled **as C** from every `.c` file in `third_party/lua/src/` except the stand-alone programs (`lua.c`, `luac.c`) and any single-file amalgamation (such as `onelua.c`) if present. Warnings off for this target. Its include directory is `third_party/lua/src`.
- **Fixed hash seed for Lua.** Lua normally mixes an address or the time into its string-hash seed, which changes the order in which `pairs` visits a table from run to run. Replays must be exact, so read the vendored `lua.h`, `lstate.c` and `luaconf.h`, find how this release chooses the seed (in Lua 5.5 a seed can be passed to `lua_newstate`, and `luaL_newstate` uses `luai_makeseed`), and arrange a fixed seed of 0 for the `lua` target, for example with a compile definition. Record exactly what you did in `VERSIONS.md`; BRIEF-S1-06 will rely on it.

Do not modify the vendored files themselves.

### 2. Top-level CMake

`CMakeLists.txt` at the root:

- `cmake_minimum_required(VERSION 3.20)`, project `ttrpg_engine` in C and C++, C++20 required, extensions off.
- Option `ENGINE_ANTHROPIC` (default `ON`): whether the Anthropic backend is built with libcurl. BRIEF-S1-04 uses it; you only declare it.
- An INTERFACE target `engine_warnings` carrying `-Wall -Wextra` for GCC and Clang, for the parts to link.
- `enable_testing()`.
- `add_subdirectory` for, in this order: `third_party`, `src/common`, `src/loader`, `src/store`, `src/dice`, `src/model`, `src/save`, `src/script`, `src/game`, `src/session`, `src/cli`, `tests/support`, `tests/skeleton`, `tests/loader`, `tests/store`, `tests/dice`, `tests/model`, `tests/save`, `tests/script`, `tests/game`, `tests/session`, `tests/cli`, `tests/acceptance`.
- For every directory in that list that another brief owns, create a `CMakeLists.txt` containing only the comment `# Filled in by BRIEF-S1-NN.` with the right number (from the ownership table above). An empty `CMakeLists.txt` is valid, so the project configures before those parts exist.

### 3. Shared library `engine_common`, in `src/common/`

A static library target `engine_common` with public include directory `include/`, linking `engine_warnings`. It implements only these small pieces from the headers below:

- `problem.hpp`: `format_problem` (exactly `file:line:column: message`) and `sort_problems`.
- `hash.hpp`: `fnv1a64` (offset basis 0xcbf29ce484222325, prime 0x100000001b3, over bytes) and `to_hex16`.
- `value.hpp`: `Value::kind`, `kind_name`, `parse_kind_name` and `to_display`. `to_display` writes integers in decimal, booleans as `true`/`false`, text in double quotes with `\` and `"` escaped by a backslash, references as the bare ID, and lists as `[a, b]` with elements written the same way.
- `schema.hpp`: `Schema::find`.
- `doc.hpp`: `NodeTable::find` and `Experience::find`.

Every other function declared in the headers is implemented by a later brief. Do not write stub definitions for them.

### 4. The public headers, in `include/engine/`

Write these files exactly as given (you may fix a compile error, and must then report it). They fix the interfaces between parts; every later brief quotes the ones it uses.

```cpp
// include/engine/problem.hpp
#pragma once
#include <string>
#include <vector>

namespace engine {

// A position in a file of an experience. Lines and columns count from 1.
struct SourcePos {
    std::string file;  // relative to the experience root, '/' separators, e.g. "scenes/elysium_gate.toml"
    int line = 1;
    int column = 1;
};

// One problem found in an experience.
struct Problem {
    SourcePos pos;
    std::string message;  // starts lower-case, names in single quotes: "unknown reference 'character.marcuss'"
};

// "scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'"
std::string format_problem(const Problem&);

// Sorts by file, then line, then column, then message (byte order), so output is the same on every platform.
void sort_problems(std::vector<Problem>&);

}  // namespace engine
```
```cpp
// include/engine/hash.hpp
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace engine {

// 64-bit FNV-1a. Pass the previous result as `h` to hash several pieces in sequence.
std::uint64_t fnv1a64(std::string_view bytes, std::uint64_t h = 0xcbf29ce484222325ull);

// 16 lower-case hexadecimal digits.
std::string to_hex16(std::uint64_t);

}  // namespace engine
```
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
// include/engine/doc.hpp
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include "engine/problem.hpp"

namespace engine {

// A TOML value as read from a file, with where it came from. toml++ types never leave the loader.
struct Node;

struct NodeArray {
    std::vector<Node> items;
};

struct NodeTable {
    std::vector<std::string> keys;  // in the order they appear in the file
    std::vector<Node> values;       // values[i] belongs to keys[i]
    const Node* find(std::string_view key) const;  // nullptr if absent
};

struct Node {
    std::variant<std::int64_t, double, bool, std::string, NodeArray, NodeTable> data;
    SourcePos pos;      // position of the value
    SourcePos key_pos;  // position of the key that names it; equal to pos for array elements
};

enum class FileRole {
    Experience,  // experience.toml at the root
    Entity,      // one entity; has an ID
    TestCase     // any .toml file under a directory named "tests"
};

struct Document {
    std::string path;   // relative to the root, '/' separators
    FileRole role = FileRole::Entity;
    std::string kind;   // "scene" for entities, empty otherwise
    std::string id;     // "scene.elysium_gate" for entities, empty otherwise
    NodeTable root;
};

struct Experience {
    std::filesystem::path root;
    std::vector<Document> documents;             // sorted by path (byte order)
    std::map<std::string, std::string> scripts;  // relative path of each .lua file -> its text
    std::string content_hash;                    // 16 lower-case hex digits
    std::vector<Problem> problems;               // problems found while reading; sorted
    const Document* find(std::string_view id) const;  // entity by ID, nullptr if none
};

}  // namespace engine
```
```cpp
// include/engine/loader.hpp
#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include "engine/doc.hpp"

namespace engine {

// Reads every file under `root`. Problems in the experience never throw; they are returned in
// Experience::problems. Throws std::runtime_error only if `root` is not a readable directory.
Experience load_experience(const std::filesystem::path& root);

// Parses TOML text as if it were the file `file` (a relative path used in positions).
// Parse problems are appended to `problems`. Used by the loader and by other parts' tests.
NodeTable parse_toml(std::string_view text, std::string_view file, std::vector<Problem>& problems);

// The path rules on their own, for tests. `relative_path` uses '/' separators.
struct PathInfo {
    FileRole role = FileRole::Entity;
    std::string kind;   // entities only
    std::string id;     // entities only
    std::string error;  // non-empty if the path breaks a rule; the other fields are then unspecified
};
PathInfo classify_path(std::string_view relative_path);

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
// include/engine/save.hpp
#pragma once
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "engine/dice.hpp"
#include "engine/store.hpp"

namespace engine {

struct SaveHeader {
    int format = 1;
    std::string experience;    // the experience's name
    std::string content_hash;  // Experience::content_hash when the save was made
    std::string start_scene;   // scene ID the session plays in
    friend bool operator==(const SaveHeader&, const SaveHeader&) = default;
};

struct Snapshot {
    std::size_t log_position = 0;              // number of log lines already reflected in `entities`
    Pcg32::State rng;                          // dice state at that point
    std::map<std::string, Entity> entities;    // the whole store, by ID
    friend bool operator==(const Snapshot&, const Snapshot&) = default;
};

enum class RecordType { Op, Roll, Player, Narration };

// One line of the operation log.
struct LogRecord {
    RecordType type = RecordType::Op;
    Op op;                       // Op
    int count = 0;               // Roll
    int sides = 0;               // Roll
    std::string tag;             // Roll: label the script gave, may be empty
    std::vector<int> dice;       // Roll: the results
    std::string text;            // Player: what the player typed; Narration: what the Storyteller said
    friend bool operator==(const LogRecord&, const LogRecord&) = default;
};

struct SaveError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class SaveWriter {
public:
    // Creates `dir` (which must not exist, or be empty) with header.json, snapshot.json and an empty log.jsonl.
    static SaveWriter create(const std::filesystem::path& dir, const SaveHeader& h, const Snapshot& s);
    // Opens an existing save to append to its log.
    static SaveWriter open(const std::filesystem::path& dir);

    void append(const LogRecord& r);         // writes one line and flushes it before returning
    void write_snapshot(const Snapshot& s);  // writes snapshot.json.tmp, then replaces snapshot.json
    std::size_t log_lines() const;           // complete lines in log.jsonl

    SaveWriter(SaveWriter&&) noexcept;
    SaveWriter& operator=(SaveWriter&&) noexcept;
    SaveWriter(const SaveWriter&) = delete;
    SaveWriter& operator=(const SaveWriter&) = delete;
    ~SaveWriter();

private:
    SaveWriter() = default;
    std::filesystem::path dir_;
    std::FILE* log_ = nullptr;
    std::size_t lines_ = 0;
};

struct LoadedSave {
    SaveHeader header;
    Snapshot snapshot;
    std::vector<LogRecord> records;  // every complete line of log.jsonl, in order
};

LoadedSave load_save(const std::filesystem::path& dir);  // throws SaveError

// Replaces `to` with `from` in one step, on both target platforms, even if `to` exists.
void replace_file(const std::filesystem::path& from, const std::filesystem::path& to);  // throws SaveError

}  // namespace engine
```
```cpp
// include/engine/model.hpp
#pragma once
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include "engine/schema.hpp"

namespace engine {

enum class Role { User, Assistant };

struct TextBlock {
    std::string text;
};

// A request from the model to invoke an action.
struct ToolCall {
    std::string id;         // chosen by the backend; echoed in the ToolResult
    std::string name;       // an engine tool name: an action ID such as "action.check", or "engine.set_value"
    std::string args_json;  // the arguments as a JSON object
};

struct ToolResult {
    std::string call_id;
    std::string content;    // JSON text written by the engine
    bool is_error = false;
};

// Provider-specific content (for example the model's reasoning) that must be handed back unchanged
// later in the same turn. The engine never looks inside it and never saves it.
struct OpaqueBlock {
    std::string provider;   // "anthropic"
    std::string data;       // the provider's own encoding
};

using Block = std::variant<TextBlock, ToolCall, ToolResult, OpaqueBlock>;

struct Message {
    Role role = Role::User;
    std::vector<Block> blocks;
};

struct ToolDef {
    std::string name;                 // engine tool name, as in ToolCall::name
    std::string description;
    std::vector<ValueDecl> params;    // every parameter is required
};

enum class StopReason {
    Finished,   // the model is done for this turn
    ToolUse,    // the model wants its tool calls answered
    MaxTokens,  // the reply hit the length limit
    Paused,     // the provider paused; call again with the reply appended
    Refused     // the model declined to continue
};

struct Request {
    std::string system;              // standing instructions; identical for every call within a turn
    std::vector<Message> messages;
    std::vector<ToolDef> tools;
    int max_tokens = 4096;
};

struct Response {
    std::vector<Block> content;      // TextBlock, ToolCall and OpaqueBlock only, in the order received
    StopReason stop = StopReason::Finished;
    int input_tokens = 0;
    int output_tokens = 0;
};

struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    virtual Response complete(const Request&) = 0;
};

}  // namespace engine
```
```cpp
// include/engine/scripted_backend.hpp
#pragma once
#include <cstddef>
#include <deque>
#include <vector>
#include "engine/model.hpp"

namespace engine {

// Returns canned replies in order. No network; used by tests.
class ScriptedBackend : public ModelBackend {
public:
    void push(Response r);
    std::size_t remaining() const;
    const std::vector<Request>& requests() const;  // every request received, in order
    // Records the request, then returns the next pushed reply.
    // Throws ModelError("scripted replies exhausted") if none is left.
    Response complete(const Request& req) override;
private:
    std::deque<Response> replies_;
    std::vector<Request> requests_;
};

}  // namespace engine
```
```cpp
// include/engine/anthropic_backend.hpp
#pragma once
#include <string>
#include <string_view>
#include "engine/model.hpp"

namespace engine {

struct AnthropicConfig {
    std::string api_key;                                // never printed or logged
    std::string model = "claude-opus-5-5";
    std::string base_url = "https://api.anthropic.com";
    long timeout_seconds = 120;
    int max_retries = 2;                                // for HTTP 429, 500-599 and connection failures
};

class AnthropicBackend : public ModelBackend {
public:
    explicit AnthropicBackend(AnthropicConfig cfg);
    Response complete(const Request& req) override;  // throws ModelError
    static bool available();                         // false when built with ENGINE_ANTHROPIC=OFF
private:
    AnthropicConfig cfg_;
};

// The translation on its own, so it can be tested without a network.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg);  // the POST body
Response anthropic_parse_response(std::string_view body);                           // throws ModelError
std::string anthropic_tool_name(std::string_view engine_name);  // "action.check" -> "action-check"
std::string engine_tool_name(std::string_view anthropic_name);  // "action-check" -> "action.check"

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
```cpp
// include/engine/game.hpp
#pragma once
#include <map>
#include <string>
#include <vector>
#include "engine/doc.hpp"
#include "engine/problem.hpp"
#include "engine/schema.hpp"
#include "engine/store.hpp"

namespace engine {

// An experience checked and turned into what a session needs.
struct Game {
    std::string name;
    std::string storyteller;                       // standing instructions for the model
    std::string start_scene;                       // scene ID
    std::string content_hash;
    std::map<std::string, std::string> owners;     // top-level directory -> owner (recorded, not enforced)
    Schema schema;
    std::map<std::string, ActionDecl> actions;     // by action ID
    std::vector<Entity> entities;                  // initial state, sorted by ID, defaults filled in
    std::map<std::string, std::string> scripts;    // relative path -> Lua source
};

// Checks everything about an experience except its scripts and test cases, and builds a Game.
// Appends every problem found to `problems`. The Game may be used only if none were appended.
Game build_game(const Experience& exp, std::vector<Problem>& problems);

}  // namespace engine
```
```cpp
// include/engine/session.hpp
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "engine/dice.hpp"
#include "engine/game.hpp"
#include "engine/model.hpp"
#include "engine/save.hpp"
#include "engine/script_host.hpp"
#include "engine/store.hpp"

namespace engine {

struct SessionOptions {
    std::string start_scene;    // empty: the game's start scene
    int max_tokens = 4096;      // the fixed limit on each model call
    int retry_limit = 3;        // rejected or failed tool calls allowed in one turn
    int max_model_calls = 8;    // model calls allowed in one turn
};

struct TurnResult {
    std::string narration;                  // for the player
    std::vector<std::string> notices;       // engine messages for the player
    std::vector<std::string> call_results;  // the content of every ToolResult this turn, in order
    int applied_calls = 0;
    int rejected_calls = 0;
    int model_calls = 0;
};

// Loads every action's script into `host` and checks that each `run` function's parameter names
// are exactly the action's declared parameter names. Returns problems.
std::vector<Problem> load_scripts(const Game& game, ScriptHost& host);

class Session {
public:
    // A new session. If `save_dir` is not empty, a save is created there (seeded dice only).
    // Throws std::runtime_error if the game's scripts do not load.
    Session(const Game& game, ModelBackend& model, Dice dice, SessionOptions opts = {},
            const std::filesystem::path& save_dir = {});

    // Continues the session saved in `save_dir`. Throws SaveError if the save cannot be read,
    // was made from different experience files, or does not replay exactly.
    static Session resume(const Game& game, ModelBackend& model,
                          const std::filesystem::path& save_dir, SessionOptions opts = {});

    TurnResult play_turn(const std::string& player_input);

    const Store& store() const;
    const std::string& scene() const;

    Session(Session&&) noexcept;
    Session& operator=(Session&&) noexcept;

private:
    // Used by resume(): a session over an already rebuilt store and dice, with no save opened yet.
    Session(const Game& game, ModelBackend& model, SessionOptions opts, Store store, Dice dice);

    const Game* game_;
    ModelBackend* model_;
    SessionOptions opts_;
    Store store_;
    Dice dice_;
    ScriptHost scripts_;
    std::string scene_;
    std::vector<std::pair<std::string, std::string>> transcript_;  // (player, narration) per turn
    std::optional<SaveWriter> save_;
};

}  // namespace engine
```

Every header must compile on its own. Add a test that proves it (see 6).

### 5. Test support, in `tests/support/`

`tests/support/check.hpp` and an INTERFACE target `engine_test_support` exposing it. Keep it under about 60 lines. It provides:

- `CHECK(expr)`: if false, prints `file:line: CHECK failed: expr` to standard error and records a failure.
- `CHECK_EQ(a, b)`: as `CHECK(a == b)`, also printing both values when they can be streamed with `<<`.
- `int test_result()`: returns 0 if nothing failed and 1 otherwise, so a test's `main` ends with `return test_result();`.

Also a CMake function `engine_add_test(name label sources...)` in `tests/support/CMakeLists.txt` that builds an executable from the sources, links `engine_test_support`, `engine_warnings` and any libraries given after a `LIBS` keyword, sets the working directory to the test's source directory, and registers it with CTest under `label`. Later briefs use it.

### 6. Skeleton tests, in `tests/skeleton/` (label `skeleton`)

- `headers_compile`: one `.cpp` per public header that includes only that header, linked into one executable whose `main` returns 0.
- `common_helpers`: checks `format_problem`, `sort_problems`, `to_display` for each kind, `fnv1a64("")` = 0xcbf29ce484222325, `fnv1a64("a")` = 0xaf63dc4c8601ec8c, and `to_hex16(255)` = `00000000000000ff`.
- `vendored_libraries`: parses `a = 1` with toml++ and reads back 1 with line 1 and column 5; runs the Lua chunk `return 2 + 3` and reads back 5; round-trips `{"x":[1,true,"s"]}` through nlohmann/json. (This test may include all three libraries; it is the one exception to the confinement rule, since it lives in a test and proves the vendoring.)

### 7. Repository files

- `.gitattributes`: `* text=auto eol=lf`, so data files have the same bytes on Windows and Linux checkouts (the content hash of an experience depends on it).
- `.gitignore`: `build/`.
- `README.md`: a short description of the project, the build and test commands for both platforms (as in "Building and testing" above), and a pointer to the design documents as the source of truth.
- `.github/workflows/build.yml`: on every push and pull request, two jobs:
  - `linux` on `ubuntu-latest`: install `ninja-build` and `libcurl4-openssl-dev`, then configure, build and run `ctest` as above.
  - `windows` on `windows-latest`: use the `msys2/setup-msys2` action with `msystem: UCRT64` and the four `mingw-w64-ucrt-x86_64-*` packages above, then run the same commands in its `msys2 {0}` shell.

## Files you may create or change

Only those owned by BRIEF-S1-01 in the ownership table, plus the placeholder `CMakeLists.txt` files described in 2 (which pass to their owners afterwards).

## Commands that prove the work is done

On each platform (see "Building and testing"):

1. `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` prints `-- Build files have been written to: ...` with no errors.
2. `cmake --build build` finishes with no errors and no warnings from engine code.
3. `ctest --test-dir build --output-on-failure` prints a line that starts `100% tests passed`, for 3 tests (`100% tests passed out of 3` on CTest 4.4 and later, `100% tests passed, 0 tests failed out of 3` before).
4. `cmake -S . -B build-nocurl -G Ninja -DENGINE_ANTHROPIC=OFF && cmake --build build-nocurl && ctest --test-dir build-nocurl` also passes.
5. `grep -rl "toml.hpp" src include` prints nothing, and `grep -rl "json.hpp" include` prints nothing.

## Out of scope

- Any implementation beyond `src/common/` (loader, store, dice, saves, model backends, scripts, game builder, session, command-line program). Leave those directories with their placeholder `CMakeLists.txt`.
- Packaging and installation rules, sanitiser builds, code formatting tools, documentation generators.
- macOS and MSVC.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
