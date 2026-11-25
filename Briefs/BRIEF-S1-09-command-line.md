Revision: 2

# BRIEF-S1-09: Command-line program

## Goal

Build the one command-line program that carries all stage-one tooling, with three subcommands: `validate` checks an experience without running it, `test` runs its test cases deterministically with no network, and `play` is a text console for one player against the Anthropic backend, saving as it goes. Authoring agents rely on this program to check their own work, so its output format and exit codes are a contract.

## Where this brief sits

Phase 5. Starts when BRIEF-S1-08 (session) is merged. Nothing runs in parallel with it. BRIEF-S1-10 (sample experience and acceptance) uses it.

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

Section 13, validator and command-line tooling:

> One command-line program carries all tooling. (It is written `engine` below; its real name is not yet chosen.) It has three subcommands:
>
> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares.
> - **`test <experience>`** runs every test case (section 12) and reports which passed.
> - **`play <experience>`** is the stage-one text console: one player, typing at a terminal.
>
> Every problem is printed as `file:line:column: message`. The program exits with code zero only if there were no problems, so another program or agent can rely on it. The option `--only <directory>` limits the report to files in one directory, so an agent can check its own part while other agents' parts are mid-edit.
>
> ```
> $ engine validate my_experience --only scenes
> scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'
> 1 problem
> ```
>
> Test cases live in a `tests/` sub-directory of each domain (`scenes/tests/`, `rules/tests/`), so the agent that owns a domain owns its tests.

Section 12, determinism and test cases:

> A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network.
>
> ```toml
> # scenes/tests/gate_guard.toml
> start = "scene.elysium_gate"
> dice = [8, 3, 1, 10]          # used in order by any roll
>
> [[turn]]
> player = "I try to talk my way past the guard."
> model = [
>   { call = "action.check", args = { pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
>   { text = "The guard hesitates, then steps aside." },
> ]
>
> [expect]
> "character.player.hunger" = 2
> ```

Section 2, the stage-one acceptance conditions this program serves: `validate` passes on the sample and reports a deliberately broken reference with the right file, line and column; `test` passes with fixed dice and the scripted backend, with no network, and gives the same result on Windows (MSYS2 UCRT64) and on Linux; a session played with `play` can be saved, the program stopped, and the session loaded and continued; and the engine stays within the hardware budget:

> | Machine | 1 virtual CPU, 512 MB of RAM |
> | Engine resident memory, one session loaded | under 100 MB |
> | Engine time per turn, not counting the model call | under 50 ms |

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

You also use `Store`, `Dice`, `ScriptHost` and the `Request`/`Response` types, all implemented. Private headers for this part go in `src/cli/`.

## What to build

An executable target named `engine` (on Windows the file is `engine.exe`) in `src/cli/`, linking every engine library. Suggested files: `main.cpp` (argument parsing), `validate.cpp`, `test_runner.cpp`, `console.cpp`, `stats.cpp`.

### Arguments

```
engine validate <experience> [--only <directory>]
engine test <experience> [--only <directory>] [--stats]
engine play <experience> --save <directory> [--seed <n>] [--model <id>]
engine --help
```

Unknown subcommands or options print a one-line usage message to standard error and exit with code 2. `<directory>` for `--only` is relative to the experience root, written with `/` (a trailing `/` is ignored); a file is "in" it if its path starts with `<directory>/`.

### `validate`

1. `load_experience`, then `build_game`, then, if the game built with no problems, `load_scripts` into a fresh `ScriptHost`. Collect all problems.
2. Apply `--only` (problems outside the directory are dropped; the whole experience is still read, because references cross directories).
3. `sort_problems`, print each with `format_problem` on standard output, then a last line: `no problems`, `1 problem` or `<n> problems`.
4. Exit code 0 if no problems were printed, 1 otherwise.

### `test`

1. Validate as above, but without `--only` filtering of problems (a test cannot run on a broken experience). If there are problems, print them, then `tests not run: the experience has problems`, and exit 1.
2. Find every `TestCase` document (sorted by path), filtered by `--only`.
3. For each, parse the test case (format below). Problems in the file itself are printed and the test counts as failed. Otherwise run it:
   - a new `Session` with no save directory, `Dice::seeded(seed)` or `Dice::from_list(dice)`, and `start_scene` from `start` if given;
   - for each `[[turn]]`, push its canned replies into a `ScriptedBackend`, call `play_turn(player)`, and check: the backend has no replies left (`turn <k>: <n> canned replies were not used`), and each entry of `results`, if given (below);
   - a `ModelError` from running out of replies fails the test with `turn <k>: the engine asked the model for more replies than the test gives`; a `DiceError` fails it with `turn <k>: <message>`;
   - after the last turn, check each `[expect]` entry.
4. Print one line per test: `PASS <path> (state <digest>)`, where `<digest>` is `store().digest()`, or `FAIL <path>` followed by each failure as a problem line (`file:line:column: message`, at the position of the key that failed).
5. Last line: `<n> tests: <p> passed, <f> failed` (`1 test: ...` for one). Exit 0 only if every test passed and there was at least one.

Because the digest of the final state is printed, the output of `engine test` on Windows and on Linux can be compared line for line.

### Test-case format

| Key | Required | Meaning |
|---|---|---|
| `start` | no | scene ID to start in; default the experience's `start` |
| `seed` | one of `seed` and `dice` | non-negative integer seed for the dice |
| `dice` | one of `seed` and `dice` | array of integers, used in order by every roll |
| `[[turn]]` | at least one | the turns, in order |
| `turn.player` | yes | what the player types |
| `turn.model` | yes, at least one element | the model's canned replies for this turn, in order; each element is one reply |
| `turn.results` | no | array of inline tables, checked against the turn's tool results, in order |
| `[expect]` | no | `"<entity ID>.<value name>" = <value>`: state required after the last turn |

Each element of `model` is an inline table with optional keys `text` (the reply's narration), `call` (an engine tool name) with `args` (an inline table of arguments), and `stop` (`"refused"`, `"paused"` or `"max_tokens"`). It becomes one `Response`: a `TextBlock` if `text` is given, then a `ToolCall` with ID `call_<turn>_<element>` (both counted from 1) and `args_json` the JSON form of `args`, if `call` is given. The stop reason is `stop` if given, otherwise `ToolUse` if there is a call, otherwise `Finished`.

Each element of `results` is compared with the matching entry of `TurnResult::call_results` as a **subset**: every key in the expected table must be present with an equal value, recursively for nested tables; other keys are ignored. For example `results = [ { ok = false }, { ok = true, result = { passed = true } } ]`. A missing entry or a difference fails with `turn <k>: result <i>: expected <key path> = <expected>, got <actual>`.

In `[expect]`, the entity ID is the first two dot-separated parts of the key and the value name is the rest, so `"character.player.attribute.charisma"` means value `attribute.charisma` of `character.player`. The expected TOML value is converted by the value's declaration (as the game builder does), and must equal the store's value: `expected <key> = <expected>, got <actual>` using `to_display`. Unknown entities or values are failures too.

Unknown keys anywhere in a test case are problems (`unknown key 'x'`).

### `--stats`

After the summary line, print two more lines:

```
peak memory: <n> MB
slowest turn: <t> ms
```

`<n>` is the process's peak resident memory in whole megabytes (rounded up): `getrusage(RUSAGE_SELF)` `ru_maxrss` on Linux (kilobytes there), and `GetProcessMemoryInfo` `PeakWorkingSetSize` on Windows (link `psapi`; include `<windows.h>` only in `stats.cpp`). `<t>` is the longest single `play_turn` call across all tests, measured with `std::chrono::steady_clock` around the call, with one decimal place. The command-line program is outside the turn logic, so it may read the clock. With the scripted backend, this measures engine time only.

### `play`

1. Load, build and check scripts as `validate` does; on problems, print them and exit 1.
2. Read the API key from the environment variable `ANTHROPIC_API_KEY`; if missing, print `ANTHROPIC_API_KEY is not set` and exit 1. If `AnthropicBackend::available()` is false, print that this build has no Anthropic backend and exit 1. `--model` sets `AnthropicConfig::model`.
3. If the `--save` directory exists and contains `header.json`, `Session::resume` from it and print `Continuing the saved session.`. Otherwise start a new session saving there, with `Dice::seeded(--seed)` if given, else a seed from `std::random_device` (choosing a seed when a session starts is outside the turn logic), and print `New session saved in <directory>.`.
4. Print the scene's ID, then loop: print `> `, read a line from standard input. A line `/quit`, or end of input, ends the program with exit code 0. Empty lines are ignored. Otherwise call `play_turn`, print each notice in square brackets on its own line, then the narration, then a blank line.
5. A `SaveError` (for example, a save made from different experience files) prints its message and exits 1.

Everything the session does is already written to the save as it happens, so stopping at any point loses nothing but the turn in progress.

## Tests (`tests/cli/`, label `cli`)

Fixture experiences under `tests/cli/fixtures/`. Run the built `engine` from CTest using a small CMake script (`cmake -P`) that runs it, compares standard output with an expected file (after turning `\r\n` into `\n`), and checks the exit code. Cover at least:

- `validate` on a good fixture prints `no problems` and exits 0.
- `validate` on a fixture with one broken reference prints exactly the problem line and `1 problem`, exit 1; with `--only` naming another directory it prints `no problems`, exit 0.
- `validate` reports a script whose `run` parameters do not match its action.
- `test` on a fixture with a passing test, a failing `[expect]`, a failing `results` check, unused canned replies, and too few canned replies: exact output and exit 1. A fixture where all pass: exit 0.
- `test` on an experience with problems prints `tests not run: ...`.
- A test case where the model sends bad arguments, with `results = [ { ok = false } ]` and an `[expect]` showing state unchanged.
- `test --stats` prints both lines in the right format.
- Usage errors exit 2.
- `play` with standard input from a file and no `ANTHROPIC_API_KEY` exits 1 with the message (there is no network test here; the live check is done by hand in BRIEF-S1-10).

## Files you may create or change

`src/cli/**` and `tests/cli/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L cli --output-on-failure
./build/engine validate tests/cli/fixtures/<your good fixture>
./build/engine test tests/cli/fixtures/<your good fixture> --stats
```

`ctest` ends with `100% tests passed`; the third prints `no problems`; the fourth ends with `<n> tests: <n> passed, 0 failed` and the two stats lines. (On Windows the program is `./build/engine.exe`.)

## Out of scope

- Capturing a live session into a test case (offered by the design as a convenience; not part of stage one's acceptance, and left for a later stage).
- Choosing the program's final name. Front-end APIs (stage 3), group play (stage 4), ownership checks and linting (stage 5).
- Colour, line editing or any terminal interface beyond plain lines.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
