Revision: 2

# BRIEF-S1-08: Session and turn loop

## Goal

Implement the session: the part that runs a game. Each turn it sends the model the situation and the actions available, checks every tool call the model makes, runs the action's script, applies and logs the changes, and returns the outcome for the model to narrate, within a retry limit and a fixed token limit per call. It also starts a save, and resumes a saved session exactly where it stopped.

## Where this brief sits

Phase 4. Starts when BRIEFs S1-02 to S1-07 are all merged. Nothing runs in parallel with it. BRIEF-S1-09 (command-line program) uses your work.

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

Section 10, what the engine decides and what the model decides:

> The engine decides everything that must be exact: dice, rules and every change to state. The model (the Storyteller) decides what cannot be exact: narration, and the judgement of what a situation calls for.
>
> The model can affect the game in one way only: a **tool call**, a structured request that the model returns instead of, or alongside, text. Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function. A turn runs like this:
>
> 1. The engine sends the model the situation and the list of actions available.
> 2. The model replies with narration, tool calls, or both.
> 3. For each tool call, the engine checks the arguments against the action's declared parameters. If they do not fit, the call is rejected and the reason is returned to the model, which may try again up to a retry limit.
> 4. For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.
> 5. The engine returns the outcome to the model, which narrates it. Steps 2 to 5 repeat until the model has no more calls.
>
> The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema. A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.

Section 11, stop reasons:

> The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and leaving state unchanged.

Section 9, saving and loading:

> A save is a directory of plain text files: a **snapshot**: the whole entity store at one moment, as JSON; the **operation log**: one line of JSON per operation, appended as each happens; a header recording the experience's name and a **content hash** ... Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.

Section 12, determinism:

> Nothing else may influence a turn. The engine's turn logic never reads the clock or any other outside source, and scripts cannot.

Section 2: stage one has no management of model context or cost "beyond a fixed token limit"; that arrives in stage 2.

## Interfaces you must honour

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

You also use `Store`, `check_value` and `Dice` (`store.hpp`, `dice.hpp`), all already implemented. Parse and write JSON with nlohmann/json inside your `.cpp` files only.

## What to build

A static library `engine_session` in `src/session/`, linking `engine_game`, `engine_script`, `engine_save`, `engine_model`, `engine_store`, `engine_dice`, `engine_common`, `engine_warnings` and (privately) `nlohmann_json`.

### `load_scripts`

For each action in ID order: `host.load(action.script, game.scripts.at(action.script))` (a script shared by two actions is loaded once), then compare `host.run_params(action.script)` with the action's declared parameter names as sets. A mismatch is one problem at `action.pos`: `script parameters (a, b) do not match the action's parameters (a, c)`, listing both sides in sorted order.

### Starting and resuming

- **Constructor.** Build the `Store` from `game.schema`, `insert` every entity of `game.entities` (a refusal throws `std::logic_error`; the game builder should have caught it), run `load_scripts` (any problem throws `std::runtime_error` listing them), and set the scene to `opts.start_scene` or `game.start_scene`. If `save_dir` is given: refuse a list-based `Dice` with `std::invalid_argument`, then `SaveWriter::create` with header `{1, game.name, game.content_hash, scene}` and a snapshot of the initial state at `log_position` 0.
- **`resume`.** `load_save(save_dir)`. If `header.content_hash != game.content_hash`, throw `SaveError("the experience has changed since this save was made (save <a>, experience <b>)")`. Build the store from the snapshot's entities; `Dice::from_state(snapshot.rng)`; then replay `records` from index `snapshot.log_position`: an `Op` record must `apply` cleanly, and a `Roll` record is re-drawn with `dice.roll(count, sides)` and must equal the recorded dice; any difference throws `SaveError("the save does not replay: log line <n>: <reason>")`. Rebuild the transcript from **all** records: each `Player` record starts a turn and the next `Narration` record completes it (a `Player` with no `Narration` after it, from a crash mid-turn, gets an empty narration). Then `SaveWriter::open`. The scene is `header.start_scene`.

### The system text (built once at the start of each turn)

```
<game.storyteller>

## Current scene: <scene ID>
<for each value of the scene entity, in name order:  "<value> = <to_display>">

## State
<for every entity in ID order and every value in name order:  "<id>.<value> = <to_display>">

## How to act
Narrate in your own words. Anything the rules decide, you ask the engine to do with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or narrate around it.
```

The system text must be **byte-identical for every model call within a turn**, even after state changes during the turn: the Anthropic backend sends back the model's reasoning blocks within a turn, and the provider rejects them if earlier parts of the request changed. Outcomes reach the model through tool results instead.

### The tools offered

One `ToolDef` per action, in ID order: `name` is the action ID, `description` the action's description, `params` its declarations in name order. If any value in the schema has `storyteller = true`, add `engine.set_value` with parameters `entity` (reference), `value` (text) and `to` (text: the new value written out, such as `2`, `true` or `wary`), and a description listing every writable value as `<kind>.<value> (<kind name>)`, for example `character.attitude (integer from -3 to 3)`.

### `play_turn`

1. If saving, append a `Player` record.
2. Build the request: the system text; the transcript as messages (for each earlier turn, a user message with the player's text and an assistant message with the narration, or `(no narration)` if it was empty); a user message with `player_input`; the tools; `max_tokens = opts.max_tokens`. Earlier turns are sent as plain text only; their tool calls and reasoning are not repeated.
3. Repeat, at most `opts.max_model_calls` times:
   - `model.complete(request)`. A `ModelError` adds the notice `The Storyteller could not be reached: <message>` and ends the loop.
   - **Refused:** discard the reply; notice `The Storyteller could not continue this turn.`; end the loop.
   - **Paused:** append the reply as an assistant message (all its blocks, in order) and call again.
   - **MaxTokens:** keep the reply's text as narration, ignore any tool calls in it, notice `The Storyteller's reply was cut short.`; end the loop.
   - **Finished**, or **ToolUse** with no tool calls: keep the reply's text; end the loop.
   - **ToolUse** with at least one tool call: keep the reply's text; append the reply as an assistant message (all blocks, including `OpaqueBlock`s, in order); handle every `ToolCall` in order (below); append one user message holding all the `ToolResult`s, in the same order; record each result's content in `call_results`. If `rejected_calls` now exceeds `opts.retry_limit`, notice `Too many of the Storyteller's requests were refused; the turn has ended.` and end the loop. Otherwise call again.
   - If the loop ends because `max_model_calls` was reached, notice `The Storyteller made too many requests in one turn; the turn has ended.`
4. `narration` is the text of all kept replies joined with a blank line. If saving, append a `Narration` record with it (even if empty).
5. Add the turn to the transcript. If saving, write a snapshot (`log_position = writer.log_lines()`, `rng = dice.rng_state()`, all entities).

`DiceError` is not caught: it propagates out of `play_turn` (it means a test's dice list was too short).

### Handling one tool call

Every result's `content` is a JSON object written by the engine.

- **Unknown name:** reject with `unknown action '<name>'`.
- **Checking arguments** (for actions): `args_json` must parse as a JSON object (`the arguments are not a JSON object`). Every declared parameter must be present (`missing parameter '<p>'`) and no other key may be (`unknown parameter '<p>'`). Convert each JSON value by its declaration: integer needs a JSON integer, boolean a JSON boolean, text and reference a JSON string, list a JSON array of items converted the same way (`parameter '<p>': expected an integer`). Then `check_value` with references checked against the store: `parameter '<p>': <reason>`.
- **Rejection:** `{"ok":false,"error":"<reason>"}` with `is_error = true`; `rejected_calls += 1`. State is unchanged.
- **Running:** `scripts.run(action.script, args, store, dice)`. If saving, append a `Roll` record for every roll, then (only if ok) an `Op` record for every operation. If ok: `{"ok":true,"result":<result_json>,"rolls":[{"sides":10,"tag":"hunger","dice":[8,3]}, ...]}` and `applied_calls += 1`. If not ok: `{"ok":false,"error":"<error>","rolls":[...]}` with `is_error = true`, counted in `rejected_calls`.
- **`engine.set_value`:** check `entity` is an existing entity, `value` is declared for its kind with `storyteller = true` (`'<value>' cannot be set by the Storyteller`), and `to` converts to the declared kind (a JSON string is read as a whole number for integers, `true`/`false` for booleans, and as itself for text and references; a JSON number or boolean is also accepted where it fits; lists cannot be set this way: `'<value>' is a list and cannot be set by the Storyteller`); then `store.apply` a `Set` op. A refusal is a rejection; success is `{"ok":true}`, logged as an `Op` record, counted in `applied_calls`.

**V5 check.** The model asks for a V5 check with the traits that form the pool and a difficulty; it cannot choose the result. **Opposite check.** A d20 attack action goes through exactly the same steps. The session contains no rule of either system.

## Tests (`tests/session/`, label `session`)

Use `ScriptedBackend` and small fixture experiences under `tests/session/fixtures/` (built with `load_experience` and `build_game`). Cover at least:

- A turn with a valid action call followed by narration: state changes as the script says; `applied_calls` 1; the second request contains the tool result; `call_results` holds it; the system text of both requests is identical even though state changed.
- **A tool call with bad arguments is rejected and state is unchanged** (a stage-one acceptance condition): one test each for a missing parameter, an unknown parameter, a wrong type, a value out of range, and an unknown reference; check `store().digest()` is unchanged and the result's error text.
- A script that fails, and a script operation the schema refuses: rejected, state unchanged, rolls still reported.
- The retry limit and the model-call limit end the turn with their notices.
- Refused, paused (the next request contains the paused reply), max-tokens (tool calls ignored) and `ModelError`.
- `engine.set_value` on a writable value, on a value not marked writable, and with a value of the wrong kind.
- `load_scripts` mismatch message.
- **Save, stop and continue:** with `Dice::seeded`, play three turns with saving into a temporary directory; destroy the session; `resume` and play two more turns; compare the final `digest()`, the transcript sent in the last request, and the log with an uninterrupted five-turn run. They must match exactly.
- `resume` with a changed content hash throws with the stated message; a log line edited by hand so a roll no longer matches throws the replay error.
- `DiceError` propagates from `play_turn`.

## Files you may create or change

`src/session/**` and `tests/session/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
```

It ends with `100% tests passed`.

## Out of scope

- Context assembly and cost limits beyond the fixed `max_tokens` (stage 2). Streaming (stage 3). Group play, turn order and visibility (stage 4).
- Moving between scenes: stage one plays in one scene for the whole session.
- Reading test-case files and the console: BRIEF-S1-09.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
