Revision: 2

# BRIEF-S1-05: Save and load files

## Goal

Implement the files that make up a save: reading and writing the header, the snapshot and the append-only operation log, and the atomic file replacement that keeps a crash from ever leaving a half-written snapshot, on Windows as well as Linux. This part only moves data to and from disk. Replaying the log into a live session is done by the session (BRIEF-S1-08).

## Where this brief sits

Phase 2. Starts when BRIEF-S1-01 is merged. Runs in parallel with 02 (loader), 03 (store and dice) and 04 (model interface); you share no files with them. Your tests do not need 03's implementation: snapshots and log records are plain data.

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

Section 9, saving and loading:

> A save is a directory of plain text files:
>
> - a **snapshot**: the whole entity store at one moment, as JSON;
> - the **operation log**: one line of JSON per operation, appended as each happens;
> - a header recording the experience's name and a **content hash** (a short fingerprint computed from the experience's files).
>
> The snapshot is refreshed from time to time by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.
>
> One process writes to a save at a time. Concurrent writers are not supported; if group play (stage 4) needs them, storage is revisited then.

Section 12: "Every roll is written to the operation log." So the log holds four kinds of record: operations, rolls, and (so that a reloaded session can show the model what happened before) what the player typed and what the Storyteller said.

A note carried from the decision log: **save and load must check that write-then-rename replaces an existing file on Windows.** `std::filesystem::rename` with MinGW's library has not always replaced an existing target on Windows, so do not rely on it there.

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

You use the `Entity`, `Op`, `Value` and `Pcg32::State` types only as data. Do not call any function of `Store` or `Dice`; they are implemented by a brief running at the same time. (`Pcg32::State` is a plain struct and needs no implementation.)

## What to build

A static library `engine_save` in `src/save/`, linking `engine_common`, `engine_warnings` and (privately) `nlohmann_json`.

### File formats

All three files are UTF-8 JSON, written in binary mode with `\n` line endings, so a save is byte-for-byte the same on both platforms.

**Values** are written so that their kind can be read back without the schema: integer as a JSON number, boolean as `true`/`false`, text as a JSON string, reference as `{"ref":"<id>"}`, list as a JSON array of elements written the same way.

**`header.json`**: `{"format":1,"experience":"...","content_hash":"...","start_scene":"..."}`. Loading a header whose `format` is not 1 throws `SaveError("unsupported save format <n>")`.

**`snapshot.json`**:

```json
{"log_position": 12,
 "rng": {"state": "0123456789abcdef", "inc": "00000000000000ff"},
 "entities": {"character.marcus": {"kind": "character", "values": {"attitude": 1, "name": "Marcus"}}}}
```

The two generator words are 16-digit lower-case hex strings (JSON numbers cannot be trusted with 64-bit values in other tools). Entities and values are written in sorted order. Pretty-printing is optional, but output must be deterministic.

**`log.jsonl`**: one JSON object per line, with a `"t"` field:

- `{"t":"op","op":"set","entity":"character.marcus","value":"attitude","arg":1}`; `op` is `set`, `adjust`, `add` or `remove`.
- `{"t":"roll","count":3,"sides":10,"tag":"hunger","dice":[8,3,1]}`
- `{"t":"player","text":"I try to talk my way past the guard."}`
- `{"t":"narration","text":"The guard hesitates, then steps aside."}`

Write keys in the order shown (nlohmann's `ordered_json` does this).

### `SaveWriter`

- `create`: refuse with `SaveError` if `dir` exists and is not empty. Create it, write `header.json` and `snapshot.json` (each through `replace_file` from a `.tmp` file), and create an empty `log.jsonl`. Keep `log.jsonl` open for appending.
- `open`: open an existing save's `log.jsonl` for appending and count its complete lines. If the last line has no final `\n` (a crash mid-append), cut it off before appending, so the next record starts on a fresh line.
- `append`: write one record as one line ending in `\n`, then `fflush`. One process writes at a time; do not add locking.
- `write_snapshot`: write `snapshot.json.tmp` completely, flush and close it, then `replace_file` it over `snapshot.json`.
- `log_lines`: the number of complete lines in `log.jsonl`.

### `load_save`

Reads the three files and returns them. Every complete line of the log is returned in `records`; an incomplete last line (no final `\n`) is ignored. Any unreadable file, malformed JSON, unknown record type or wrongly typed field throws `SaveError` naming the file and, for the log, the line number (`log.jsonl line 7: unknown record type 'foo'`). Checking the content hash against the experience, and replaying the records, is the session's job.

### `replace_file`

- On Linux, `std::rename` (POSIX `rename` replaces the target in one step).
- On Windows (`#ifdef _WIN32`), `MoveFileExW(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`, with the paths as wide strings from `std::filesystem::path::wstring()`. Include `<windows.h>` only in this one `.cpp` file, with `WIN32_LEAN_AND_MEAN` and `NOMINMAX` defined first.
- Failure throws `SaveError` with the operating system's error text.

## Tests (`tests/save/`, label `save`)

Use a fresh temporary directory per test under the build directory (not the source tree), removed at the end. Cover at least:

- Round trip: create a save with a header and a snapshot holding one entity with a value of each of the five kinds, append one record of each type, reopen with `load_save`, and compare equal.
- `write_snapshot` twice in a row replaces the earlier snapshot (this is the Windows rename check; it must pass in the Windows CI job), and no `.tmp` file is left behind.
- `replace_file` over an existing file, and onto a path that does not exist yet.
- `open` after a simulated crash (append half a line by hand without `\n`): `load_save` ignores the partial line; after `open` and one `append`, the log has the right number of complete, parseable lines.
- `create` on a non-empty directory throws.
- Wrong `format`, malformed JSON, unknown record type: each throws `SaveError` with the file name in its message.
- Byte-exact output: the bytes of `header.json` and of `log.jsonl` after appending fixed records equal expected text written into the test (this proves `\n` endings and key order on both platforms).
- 64-bit generator words such as `0xffffffffffffffff` survive the round trip.

## Files you may create or change

`src/save/**` and `tests/save/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L save --output-on-failure
```

It ends with `100% tests passed`. The Windows CI job must pass the snapshot-replacement test.

## Out of scope

- Replaying a log into a store, checking the content hash, deciding when to write snapshots: the session (BRIEF-S1-08).
- Several writers to one save, locking, compression, encryption, migrating old formats.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
