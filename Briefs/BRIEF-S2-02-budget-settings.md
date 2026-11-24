Revision: 3

# BRIEF-S2-02: Budget settings in `experience.toml`

## Goal

Let an experience set the two numbers that bound what the model costs: a **context budget per call** and an optional **ceiling on tokens per session**. Read them from a new `[budget]` table in `experience.toml`, check them, and carry them in the built `Game`, next to an engine default for the context budget. Nothing uses them yet; BRIEF-S2-05 (the session) does.

## Where this brief sits

Phase 1 of stage two, in parallel with BRIEF-S2-01, S2-03 and S2-04. BRIEF-S2-05 needs it merged.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stage one of its build is finished and merged on `main`. You are working on stage two. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path (`characters/marcus.toml` is `character.marcus`).
- **Token:** the unit of text a model provider counts and charges by.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop.

### Stage two (design section 2, quoted)

> **What is built**
>
> - The hard V5 cases in the sample ruleset, not in the engine: Hunger dice in full, trackers that take two kinds of damage, resources that rise and fall during play, and social conflict.
> - Context and cost (section 14): the fixed layout of the context, the window of recent turns and the running summary kept in the save, size measured from the tokens the provider reports, the two budget numbers in `experience.toml`, and caching inside the Anthropic backend.
>
> **Done when**
>
> - the sample experience has a test case for each hard V5 case, and each passes with fixed dice and the scripted backend, on both target platforms;
> - a scripted long session, with fixed dice and scripted replies (summary calls included) that report token counts, runs with no network, folds old turns into the summary, and keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036);
> - the same scripted session, given a ceiling on tokens per session, stops calling the model at the ceiling, tells the player, and can be resumed from its save with the summary intact;
> - a session played against the Anthropic backend shows cached tokens in its reported usage from the second call onwards.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
> - **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.
>
> Every stage must build and pass its tests on both target platforms.

The hardware budget is 1 virtual CPU and 512 MB of RAM: the engine uses under 100 MB of resident memory with one session loaded and under 50 ms of engine time per turn, not counting the call to the model.

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON) and libcurl (HTTPS, Anthropic backend only). Do not add any other library, including a unit-test framework or a tokeniser. Each dependency stays confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`) | `.cpp` files only, never a header under `include/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

### Repository layout and who owns what in stage two

The repository is as stage one left it (`main` at commit 3887136 or later). Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop), `src/cli` (the `engine` program), `examples/v5_sample` (the sample V5 experience) and `tests/acceptance`. Public headers are in `include/engine/`.

Stage two is built by seven briefs. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `examples/v5_sample/**` (except the two files owned by S2-07), `tests/acceptance/expected_test_output.txt` | BRIEF-S2-01 (V5 hard cases) |
| `include/engine/game.hpp`, `src/game/**`, `tests/game/**` | BRIEF-S2-02 (budget settings) |
| `include/engine/save.hpp`, `src/save/**`, `tests/save/**` | BRIEF-S2-03 (summary and token use in the save) |
| `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**` | BRIEF-S2-04 (Anthropic caching and token counts) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, and two named assertions in `tests/cli/` (see that brief) | BRIEF-S2-05 (context and cost in the session) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S2-06 (command line) |
| `tests/acceptance/**`, `examples/v5_sample/scenes/tests/long_session.toml`, `examples/v5_sample/scenes/tests/session_ceiling.toml`, `examples/v5_sample/experience.toml` and `examples/v5_sample/README.md` (these two, and `tests/acceptance/expected_test_output.txt`, pass from S2-01 to S2-07 once S2-01 is merged; S2-07 starts only after that) | BRIEF-S2-07 (acceptance) |

Any public header not named above is frozen: do not change it. If a header you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS session`).

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 V5 hard cases, 02 budget settings, 03 summary and token use in the save, 04 Anthropic caching and token counts | at once; these four run in parallel |
| 2 | 05 context and cost in the session | 02 and 03 are merged |
| 3 | 06 command line | 04 and 05 are merged |
| 4 | 07 acceptance | 01 and 06 are merged |

Briefs that run in parallel own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux. Token counts are `std::int64_t` wherever they are added up.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
- Compile cleanly with `-Wall -Wextra` on GCC.

### Building and testing

On **Linux** (Debian or Ubuntu package names):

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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

## The design you are building

From the design's section 14 (context and cost), quoted:

> **The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035) and no ceiling per session, and either can be overridden when the program is started:
>
> - a **context budget per call**: when the context would pass it, old turns are folded into the summary;
> - an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. [...]
>
> ```toml
> # experience.toml (illustrative only; the key names are settled in the stage-two brief)
> [budget]
> context_tokens = 60000      # per call: past this, the oldest turns are folded into the summary
> session_tokens = 2000000    # optional: past this, the engine stops calling the model
> ```

The key names are settled here: the table is `[budget]`, and its keys are `context_tokens` and `session_tokens`, exactly as in the fragment. The "default" for the session ceiling is "no ceiling".

From the decision log (D-031), the reason the numbers live in data: an experience's authors know how long its sessions run, and the engine needs no new dependency or interface to honour them.

## Interfaces you must honour

`include/engine/game.hpp` today (you own it in stage two):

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

Change it to exactly this, adding `<cstdint>` and `<optional>` to its includes:

```cpp
// The default context budget per call, in tokens, when neither experience.toml nor the program
// sets one (design section 14).
inline constexpr std::int64_t kDefaultContextTokens = 60000;   // D-035

// What experience.toml's [budget] table sets. Each is empty when the key is left out.
struct Budget {
    std::optional<std::int64_t> context_tokens;   // at least 1000
    std::optional<std::int64_t> session_tokens;   // at least 1
};

struct Game {
    // ... every existing member, unchanged and in the same order ...
    Budget budget;                                  // from experience.toml's [budget]
};
```

The design gives the engine's default context budget as 60,000 tokens per call (D-035, chosen over 30,000 and 100,000).

No other header changes.

## What to build

In `src/game/` (the `read_experience` part of `game.cpp`, which today accepts `name`, `start`, `storyteller` and `owners` and reports `unknown key '<k>'` for anything else):

- Accept `budget` as a top-level key of `experience.toml`. If it is not a table, report `'budget' must be a table` at its key and read nothing from it.
- Inside it, accept `context_tokens` and `session_tokens`. Any other key is `unknown key '<k>'` at that key.
- Each must be a TOML integer. Use the builder's existing messages for a wrong type: `expected integer, got <TOML type>` at the value, and `expected a whole number` for a float.
- `context_tokens` must be at least 1000: otherwise `'context_tokens' must be at least 1000, not <n>` at the value. `session_tokens` must be at least 1: otherwise `'session_tokens' must be at least 1, not <n>`. (A context budget under 1,000 tokens cannot hold even standing instructions, so it is always a mistake.)
- A value that passes goes into `Game::budget`; a key left out leaves its field empty. A refused value leaves its field empty too.
- Problems are positioned and sorted as every other `build_game` problem is.

**V5 check.** A long V5 chronicle sets a generous context budget and perhaps no ceiling; a short one-shot can set a tight ceiling. Neither needs anything V5-specific. **Opposite check.** A d20 experience sets the same two keys; the builder knows nothing of either system.

## Tests (`tests/game/`, label `game`)

Add to the existing tests:

- The `v5_good` and `d20_good` fixtures still build with no problems and an empty `Budget` (neither sets one).
- An experience that sets both keys: `Game::budget` holds both numbers.
- One test per message above: `budget` not a table, an unknown key inside it, a string, a float, `context_tokens = 999`, `session_tokens = 0`, and `context_tokens = 1000` accepted (the boundary). Check the exact problem text and position (file, line, column).
- `kDefaultContextTokens` is 60000 (so a change to the default is deliberate).

Build experiences in memory where you can, as the existing per-message tests do (`tests/game/support.hpp`).

## Files you may create or change

`include/engine/game.hpp`, `src/game/**` and `tests/game/**` only.

## Commands that prove the work is done

On each platform:

```
cmake --build build
ctest --test-dir build --output-on-failure
```

It prints a line that starts `100% tests passed`. All tests must pass, not only `game`: the session and the command line include `game.hpp`, and the sample (`examples/v5_sample`) must still validate.

## Out of scope

- Using the numbers: folding turns, counting tokens, stopping at the ceiling (BRIEF-S2-05), and the launch options that override them (BRIEF-S2-06).
- Adding `[budget]` to the sample experience (BRIEF-S2-07).
- Any other new key in `experience.toml`.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
