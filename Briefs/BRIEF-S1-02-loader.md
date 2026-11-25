Revision: 2

# BRIEF-S1-02: Loader

## Goal

Implement the loader: the part that reads an experience directory into memory. It decides each file's role and ID from its path, parses TOML into the engine's own position-carrying tree (so no other part ever sees toml++), reads the Lua scripts, computes the experience's content hash, and reports every problem with file, line and column so that an authoring agent can fix its own work.

## Where this brief sits

Phase 2. Starts when BRIEF-S1-01 is merged. Runs in parallel with 03 (store and dice), 04 (model interface) and 05 (save files); you share no files with them. BRIEF-S1-07 (game builder) starts when you and 03 are merged.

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

Section 5, data files:

> Everything an experience declares as data is written in TOML, a plain-text configuration format with strict types, comments and multi-line strings. Files are kept flat (little nesting) and small, so that each can belong to one author. The engine reads them through its own loader interface, which reports every problem with the file, line and column, so an authoring agent can correct its own work.

Section 7, layout and references:

> An experience is a directory. Each **entity** (one self-contained piece of content: a trait, a scene, a character, a fact) is one file, and each **domain** (a kind of content with one owner) is one sub-directory.
>
> ```
> my_experience/
>   experience.toml        # name of the experience; owner of each directory
>   rules/                 # the ruleset: trait definitions, entity schemas, scripts
>   setting/
>     facts/               # shared facts about the world, one per file
>   scenes/
>   characters/
> ```
>
> **IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.

Section 9, the content hash recorded in saves:

> a header recording the experience's name and a **content hash** (a short fingerprint computed from the experience's files).

Section 13: test cases "live in a `tests/` sub-directory of each domain (`scenes/tests/`, `rules/tests/`)".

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

`NodeTable::find`, `Experience::find`, `fnv1a64`, `to_hex16`, `format_problem` and `sort_problems` are already implemented in `engine_common`. You implement `load_experience`, `parse_toml` and `classify_path`.

## What to build

A static library `engine_loader` in `src/loader/`, linking `engine_common`, `engine_warnings` and (privately) `tomlplusplus`. toml++ may be included **only** from `src/loader/toml_reader.cpp`, which implements `parse_toml`. Everything else in the loader works on `Node` trees.

### Path rules (`classify_path`)

Paths are relative to the experience root with `/` separators. Only files ending `.toml` are classified; `load_experience` reads `.lua` files separately and ignores every other file. Any file or directory whose name starts with `.` is skipped entirely.

1. `experience.toml` at the root has role `Experience`.
2. Any other `.toml` file directly in the root is an error: `files at the top level must be experience.toml; put content in a domain directory`.
3. A `.toml` file with a directory named `tests` anywhere in its path has role `TestCase` and no ID.
4. Every other `.toml` file is an `Entity`. Its **kind** is the name of the directory that directly contains it, with one trailing `s` removed if the name ends in `s` and is longer than one letter. Its **ID** is `<kind>.<file name without .toml>`. Examples: `scenes/elysium_gate.toml` is `scene.elysium_gate`; `setting/facts/prince.toml` is `fact.prince`; `rules/attributes/charisma.toml` is `attribute.charisma`; `rules/actions/check.toml` is `action.check`; `rules/schema/character.toml` is `schema.character` (no trailing `s`, so unchanged).
5. Every directory name and file name (without `.toml` or `.lua`) must match `[a-z][a-z0-9_]*`. Otherwise: `names must use lower-case letters, digits and underscores, starting with a letter: '<name>'`.
6. The kind `engine` is reserved: `the kind 'engine' is reserved for the engine`.

### Reading an experience (`load_experience`)

- Walk the directory recursively, visiting entries sorted by name (byte order), so results are the same on both platforms.
- If `experience.toml` is missing, report `missing experience.toml` at `experience.toml:1:1`.
- For each `.toml` file: read it in binary, strip a leading UTF-8 byte-order mark, convert `\r\n` to `\n`, classify it, and parse it with `parse_toml`. Path-rule errors are reported at `<file>:1:1` and the file is not parsed.
- **One directory per kind.** If two different directories give the same kind (for example `rules/actions/` and `scenes/actions/`), report on the first file (sorted) of every directory after the first: `kind '<kind>' already comes from directory '<first directory>'; each kind of entity must live in one directory`. This keeps IDs unique by construction: two files can share an ID only if they are in the same directory with the same name, which a file system forbids.
- **Flat entity files.** In an `Entity` file whose kind is neither `schema` nor `action`, every top-level value must be a scalar or an array of scalars. A table or an array of tables is reported at its key's position: `entity files must be flat: '<key>' is a table; to name a value with a dot, quote the key, as in "attribute.charisma" = 3`. (Schema and action files may contain tables; the game builder checks their shape. Experience and test-case files are not restricted here.)
- For each `.lua` file anywhere outside skipped directories: check its name with rule 5, read it as text with `\r\n` converted to `\n`, and store it in `Experience::scripts` under its relative path.
- Store every parsed document in `Experience::documents`, sorted by path. Sort `Experience::problems` with `sort_problems`.
- **Content hash.** Start from `h = fnv1a64("")`. For every `.toml` and `.lua` file in sorted relative-path order, excluding files under any `tests` directory and skipped files, update `h` with the relative path, then one zero byte, then the file's text after `\r\n` conversion, then one zero byte. `content_hash` is `to_hex16(h)`. Because line endings are normalised, a checkout on Windows and one on Linux give the same hash.

### Parsing TOML (`parse_toml`)

- Parse with toml++ without exceptions if available (otherwise catch `toml::parse_error`). A parse error becomes one problem at the error's line and column with toml++'s description as the message (first letter lower-cased).
- Convert the result to `NodeTable`, keeping for every value its position (`Node::pos`, from the value's source region) and its key's position (`Node::key_pos`, from the key's source region; if toml++ gives no key position, use the value's). Keys in each table are ordered by their position in the file.
- Integers become `std::int64_t`, floats `double`, booleans `bool`, strings `std::string`, arrays `NodeArray` and tables (including inline tables) `NodeTable`.
- Dates and times are not supported: report `dates and times are not supported` at the value's position and leave the key out.
- Positions use the `file` argument as their file and count lines and columns from 1.

## Tests (`tests/loader/`, label `loader`)

Write fixtures as small directories under `tests/loader/fixtures/`. Cover at least:

- `classify_path` for every example above, a test case path, a top-level file, a bad name, the reserved kind and a single-letter directory `s/`.
- A good fixture loads with no problems, with the expected IDs, kinds and roles, and `Experience::find("scene.elysium_gate")` works.
- A file with a TOML syntax error gives one problem at the right line and column.
- Key and value positions: in a file whose line 3 is `  hunger = 2`, the key is at 3:3 and the value at 3:12.
- A nested table in a character file gives the flatness problem at the key's position; the same table in a schema file gives none.
- Two directories with the same kind give the kind problem.
- Missing `experience.toml`.
- A date value gives the date problem.
- `.lua` files are read into `scripts` with `\r\n` converted.
- The content hash is unchanged when a file is rewritten with `\r\n` line endings or when a file under `tests/` changes, and changes when any other file changes. Also check the hash of a fixed two-file fixture against a value you compute by hand and write into the test, so a change to the algorithm is noticed.
- Two loads of the same fixture give identical results (documents, problems, hash).

## Files you may create or change

`src/loader/**` and `tests/loader/**` only.

## Commands that prove the work is done

On each platform you can run (see "Building and testing"):

```
cmake --build build
ctest --test-dir build -L loader --output-on-failure
```

The second command ends with `100% tests passed`. Also `grep -rl "toml.hpp" src include` prints only `src/loader/toml_reader.cpp`.

## Out of scope

- Checking values against schemas, resolving references, checking action declarations or `experience.toml` fields: that is the game builder (BRIEF-S1-07).
- Interpreting test-case files: that is the command-line program (BRIEF-S1-09).
- Running or compiling Lua.
- Ownership checks (deferred to stage 5).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
