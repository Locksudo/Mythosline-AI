Revision: 2

# BRIEF-S2-03: The summary and token use in the save

## Goal

Teach the save's operation log two new kinds of line: a **summary** record, holding the running summary of the story each time it changes, and a **usage** record, holding the tokens one model call used. With them a resumed session gets back its summary without asking the model again, and its running token total, so a ceiling on tokens still holds after a resume. This brief writes and reads the records; BRIEF-S2-05 (the session) decides when to write them.

## Where this brief sits

Phase 1 of stage two, in parallel with BRIEF-S2-01, S2-02 and S2-04. BRIEF-S2-05 needs it merged.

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

From the design's section 9 (saving and loading), quoted:

> A save is a directory of plain text files:
>
> - a **snapshot**: the whole entity store at one moment, as JSON;
> - the **operation log**: one line of JSON per operation, appended as each happens;
> - a header recording the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
> - from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). A resumed session reads the summary back instead of asking the model again.

From section 14 (context and cost), quoted:

> The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. [...] The total counts every call, summary calls included, and is kept in the save so that the ceiling still holds after a resume.

How this brief settles "kept in the save": both go into the operation log as new record types, so the log stays the one append-only history of a session and nothing else in the save changes. The snapshot and the header are unchanged, and the save format number stays 1: a stage-one save is still read, and simply has no summary and a total of 0.

## Interfaces you must honour

`include/engine/save.hpp` today, the parts that change (you own the header in stage two; everything not shown stays exactly as it is):

```cpp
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
```

Change them to exactly this (add `<cstdint>` to the includes):

```cpp
enum class RecordType { Op, Roll, Player, Narration, Summary, Usage };

// One line of the operation log.
struct LogRecord {
    RecordType type = RecordType::Op;
    Op op;                       // Op
    int count = 0;               // Roll
    int sides = 0;               // Roll
    std::string tag;             // Roll: label the script gave, may be empty
    std::vector<int> dice;       // Roll: the results
    std::string text;            // Player: what the player typed; Narration: what the Storyteller said;
                                 // Summary: the whole summary as it now stands
    int folded = 0;              // Summary: how many turns, from the session's first, the summary now covers
    bool summary_call = false;   // Usage: the call made the summary, rather than playing a turn
    std::int64_t input_tokens = 0;   // Usage: the whole prompt, cached tokens included
    std::int64_t output_tokens = 0;  // Usage
    friend bool operator==(const LogRecord&, const LogRecord&) = default;
};
```

`SaveWriter`, `load_save`, `LoadedSave`, `Snapshot` and `SaveHeader` keep their signatures and behaviour.

## What to build

In `src/save/format.cpp` (`encode_record` and `decode_record`), the two new lines. Each is one compact JSON object on one line, with its keys in exactly this order, as the existing records are:

```
{"t":"summary","folded":3,"text":"Wren reached the gate and showed Marcus the Prince's seal."}
{"t":"usage","call":"turn","input":5120,"output":312}
{"t":"usage","call":"summary","input":4800,"output":140}
```

- `summary`: `folded` is `LogRecord::folded` and must be at least 1; `text` is `LogRecord::text` and may be empty.
- `usage`: `call` is `"summary"` when `summary_call` is true and `"turn"` otherwise; `input` and `output` are the two token counts, each a whole number from 0 to 2^63 - 1.

Reading is as strict as for the existing records: every field is required, has the right type, and no other field is allowed (`log.jsonl line <n>: unknown field '<f>'`). Use the existing message shapes for a missing field and a wrong type. In addition, refuse `folded` below 1 (`log.jsonl line <n>: 'folded' must be at least 1`), a negative token count (`log.jsonl line <n>: 'input' must not be negative`, and the same for `output`), and a `call` other than the two words (`log.jsonl line <n>: unknown call '<c>'`). Summary text that is not valid UTF-8 cannot be written, exactly as for player and narration text. Fields that do not belong to a record's type are not written, and are zero or empty when it is read.

**V5 check and opposite check.** Both records hold text and numbers with no knowledge of any rules system; a V5 session and a d20 session save them identically.

## Tests (`tests/save/`, label `save`)

Add to the existing tests:

- Each new record round-trips: encode, then decode, gives an equal `LogRecord`, and the encoded line is byte-for-byte the one shown above (pin all three example lines).
- A large token count (above 2^31) round-trips.
- One test for each refusal above, with its exact message, and for an unknown field in each new record.
- `SaveWriter::append` of a summary and a usage record, then `load_save`, returns them in order among other records.
- A stage-one save (no summary or usage lines) still loads unchanged: the existing fixtures and tests already cover this; make sure they still pass.

## Files you may create or change

`include/engine/save.hpp`, `src/save/**` and `tests/save/**` only.

## Commands that prove the work is done

On each platform:

```
cmake --build build
ctest --test-dir build --output-on-failure
```

It prints a line that starts `100% tests passed`. All tests must pass, not only `save`: the session includes `save.hpp`.

## Out of scope

- Deciding when a summary or usage record is written, and what a resume does with them (BRIEF-S2-05).
- Any change to the snapshot, the header or the save format number.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
