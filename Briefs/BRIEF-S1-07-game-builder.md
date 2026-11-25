Revision: 2

# BRIEF-S1-07: Game builder

## Goal

Implement `build_game`: the check that turns a loaded experience into a `Game` a session can run. It reads the experience's own settings, the schemas that declare each kind of entity, and the actions the model may invoke; then it checks every entity's values against its schema and resolves every reference, reporting each problem with file, line and column. Most of what `engine validate` reports comes from here.

## Where this brief sits

Phase 3. Starts when BRIEF-S1-02 (loader) and BRIEF-S1-03 (store and dice) are merged. Runs in parallel with 06 (script host) and with any phase-2 brief still running; you share no files with them. BRIEF-S1-08 (session) uses your work.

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

Section 7, layout and references:

> **References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.
>
> **Shared facts live in one place.** Anything about the world that more than one domain relies on (who rules the city, what year it is) is an entity in `setting/facts/`, cited by ID. Agents do not restate facts in their own files, so two files cannot disagree.
>
> **Ownership is a directory.** `experience.toml` records which author owns each directory. An agent changes only files in its own directories and reads the rest.

Section 8, the schema (illustrative fragment from the design):

> ```toml
> # rules/schema/character.toml
> [values.hunger]
> kind = "integer"
> min = 0
> max = 5
>
> [values.health_superficial]
> kind = "integer"
> min = 0
> ```

Section 10, actions and Storyteller-writable values:

> Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function.
>
> A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.
>
> ```toml
> # rules/actions/check.toml
> script = "check.lua"
>
> [params.pool]
> kind = "list"        # IDs of the traits whose ratings form the dice pool
>
> [params.difficulty]
> kind = "integer"
> min = 1
> ```

Section 13: `validate` "parses every file; checks every value against the schema; resolves every reference to an existing ID". A note carried from the decision log: **the validator must report every dangling reference with file and line.**

## Interfaces you must honour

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

`check_value` (from `store.hpp`, implemented by BRIEF-S1-03) does the range and kind checks on a `Value`; use it rather than repeating them. Use `parse_toml` from `loader.hpp` in tests to build documents from strings, or `load_experience` on fixture directories.

## What to build

A static library `engine_game` in `src/game/`, linking `engine_store`, `engine_common` and `engine_warnings`. `build_game` never throws for a problem in the experience. If `exp.problems` is not empty, copy them into `problems` first and carry on checking what can be checked. Report every problem you can find in one call; do not stop at the first.

Problem messages and positions below are the contract that `engine validate` prints and its tests compare. "At the key" means `Node::key_pos`; "at the value" means `Node::pos`; "at the file" means `<file>:1:1`.

### Data file formats

**`experience.toml`**

```toml
name = "Elysium Gate"                  # required, text
start = "scene.elysium_gate"           # required, ID of an entity of kind "scene"
storyteller = """                      # required, text: standing instructions for the model
You are the Storyteller...
"""

[owners]                               # optional: top-level directory -> owner
rules = "rules-agent"
scenes = "scenes-agent"
```

Each `owners` key must be an existing top-level directory of the experience (`no directory 'x' to own` at the key). Owners are recorded, not enforced (enforcement is deferred to stage 5).

**Schema files**: an entity of kind `schema`. `rules/schema/character.toml` (ID `schema.character`) declares kind `character`. The only top-level key is `values`, a table of value declarations:

| Key | Allowed for | Meaning |
|---|---|---|
| `kind` | all, required | `integer`, `boolean`, `text`, `reference` or `list` |
| `min`, `max` | `integer` | inclusive range, optional; `min` must not exceed `max` |
| `items` | `list`, required | element kind: `integer`, `boolean`, `text` or `reference` |
| `default` | all, optional | the value an entity gets if its file leaves this value out; must fit |
| `storyteller` | all except `list`, optional | `true` lets the Storyteller set this value directly |

A **value name** is either a plain name matching `[a-z][a-z0-9_]*` or an entity ID (`kind.name`, for example `"attribute.charisma"`, quoted in TOML). An ID-like name must be an existing entity's ID (`unknown reference 'x'` at the key). This is how a character holds a rating for each trait: the trait is an entity (with its label and description), and the character schema declares a value named by the trait's ID. A schema may not declare the kinds `schema`, `action` or `engine` (`kind 'x' cannot have a schema` at the file).

**Action files**: an entity of kind `action`. Keys: `description` (required text, shown to the model), `script` (required text: a `.lua` path relative to the action file's own directory, which must exist in `Experience::scripts`: `no such script 'check.lua'` at the value), and `params` (optional table of declarations like the schema's, but `default` and `storyteller` are not allowed). `ActionDecl::pos` is the position of the `script` key.

**Every other entity file** holds values for its kind, flat, keyed by value name. For example `characters/marcus.toml`:

```toml
name = "Marcus"
hunger = 1
"attribute.charisma" = 3
"skill.persuasion" = 2
knows = ["fact.prince"]
```

### Checks

For declarations (schema and action files): unknown keys (`unknown key 'x'` at the key), a missing or unknown `kind`, a key not allowed for that kind (`'min' is only allowed for integers`), `min` above `max`, a missing `items` for a list, and a `default` that does not fit, which is checked as an entity's value is, at the value: check 4's wording for a wrong type, each dangling reference at its own value or list element, and `check_value`'s reason for a value out of range, with no `<value name>: ` prefix. A declaration that is not a table: `'x' must be a table` at the key.

For each other entity:

1. Its kind must have a schema: `no schema declares kind 'x'` at the file.
2. Every key must be a declared value: `'x' is not a value of kind 'k'` at the key.
3. Every declared value without a default must be present: `missing value 'x'` at the file.
4. Converting a node to a `Value` by its declaration: integer nodes for integers (a float is `expected a whole number`), booleans, strings for text, strings for references, arrays for lists. A wrong type is `expected <kind>, got <TOML type>` at the value.
5. Every reference, including references inside lists, must be an existing entity ID: `unknown reference 'x'` at the value (for a list element, at the element's position). The set of existing IDs is every `Entity` document's ID, including schema and action entities.
6. `check_value` for ranges, at the value, with the message `<value name>: <reason>`.

### What goes into the `Game`

- `name`, `storyteller`, `start_scene`, `owners` from `experience.toml`; `content_hash` and `scripts` copied from the experience.
- `schema`: one `KindSchema` per schema file.
- `actions`: one `ActionDecl` per action file, with `script` resolved to its path from the root (for `rules/actions/check.toml` and `script = "check.lua"`, `rules/actions/check.lua`).
- `entities`: every entity whose kind is not `schema` or `action`, sorted by ID, with defaults filled in, ready for `Store::insert`.

**V5 check.** A V5 character is a schema with Hunger as an integer from 0 to 5 and a value per trait, each named by the trait's ID; a tracker with two kinds of damage is three integer values. **Opposite check.** A d20 character is a schema with hit points and six ability scores; the builder needs nothing different. Write both as test fixtures.

## Tests (`tests/game/`, label `game`)

Fixture experiences under `tests/game/fixtures/`, loaded with `load_experience`. Cover at least:

- A small good V5-flavoured fixture and a small good d20-flavoured fixture build with no problems; check the `Game` contents, defaults filled in, and the resolved script path.
- One test per problem message above, checking the exact `format_problem` text (file, line, column and message). Include the case the design names: a scene citing `character.marcuss` gives `scenes/elysium_gate.toml:<line>:<column>: unknown reference 'character.marcuss'` at the reference's own position.
- A dangling reference inside a list, and one in a quoted value name in a schema.
- An experience with several problems reports all of them, sorted.

## Files you may create or change

`src/game/**` and `tests/game/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L game --output-on-failure
```

It ends with `100% tests passed`.

## Out of scope

- Loading scripts and checking them against action parameters: `load_scripts` in the session (BRIEF-S1-08).
- Test-case files (BRIEF-S1-09). Ownership enforcement (stage 5). Visibility of values (stage 4).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
