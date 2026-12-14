Revision: 2

# BRIEF-S6-02: Save format 3

## Goal

Move the save to format 3 and teach it the `create` operation. The header records format 3; a save in format 1 or 2 is refused with a message that names its format; and a `create` is written to the operation log as a line of its own, with every value the new entity starts with, and read back exactly. Entities made in play need nothing new in the snapshot, which already holds the whole store.

## Where this brief sits

Phase 1 of stage six. It starts once BRIEF-S6-01 (the store: `create`, size limits and the new schema keys) is merged, and runs in parallel with BRIEF-S6-03 (`engine.create` in scripts), which touches none of your files. Once both are merged, BRIEF-S6-04 takes over the save's files to add each turn's number to the line that records a player's turn, and makes the session write and replay your `create` lines. Format 3 gains its other new kinds of line in later phases (a turn's brief, a session's opening and closing, corrections, flags and replaced turns); do not add them.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to five of its build are finished and merged on `main`, the design for stage six was approved on 2026-12-14 (decision D-098) and amended for these briefs (`DESIGN.md` revision 31, decision D-099), and this brief was approved with the others of phases 1 and 2 (decision D-100). You are working on stage six: what long play with an AI Storyteller needs from the engine. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, and `engine.whisper`, which tells one player something privately. In a later phase of stage six each turn is split between two calls of the model, a **thinker** and a **narrator**; until then the Storyteller is one role, as in stages one to five, and nothing in this brief depends on the split.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact), held in the **store** as named **values**. An authored entity is one file, and its **ID** comes from its path: the **kind** is the directory's name with one trailing `s` removed, then a dot, then the file's name, so `characters/marcus.toml` is `character.marcus` and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores, starting with a letter.
- **Schema:** the declaration of which values each kind of entity has, with their kinds (integer, boolean, text, reference to another entity, or list) and allowed ranges, one file per kind in `rules/schema/<kind>.toml`. Each value also has an **audience**: `everyone`, `owner` (the player whose player character holds it) or `storyteller` (no player).
- **Operation:** the only way state changes. Until stage six there are four: set a value, adjust an integer, add to a list, remove from a list. The store checks each against the schema and refuses any that does not fit; each accepted one is appended to the **operation log**.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`engine serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Client** and **relay:** `engine-client` (`client/`), the text front-end, and `engine-relay` (`relay/`), which lets players on other machines play from a browser. Both start `engine serve` as a child process. Neither includes an engine header nor links an engine library.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `engine test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `engine serve --scripted` plays a test case through the API.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage six (design section 2, quoted)

> What long play needs from the engine, worked from two documents in the engine repository: `docs/storyteller-lessons.md` (a V5 chronicle of 58 sessions played with an AI Storyteller, its lessons, and the user's principles for a Storyteller) and `docs/storyteller-model-tests.md` (small tests of a Storyteller split into a thinker and a narrator). Stage six closes the seven gaps the lessons list (D-074): entities made in play; knowledge, and who sees a value, changing in play; a context built from who is present; scene changes and an in-game clock; a session's opening and closing; corrections; and all of these in the front-end protocol. It also splits each turn into a thinker and a narrator (D-081), checks narration for leaked secrets and unrecorded facts (D-082), and adds a factory-ready V5 starter whose world is made in a session zero played in the engine (D-086). It is one stage under one approval, built in five phases, as stage five was built in four; each phase ends in something that runs and can be tested. It makes one change of the save format, to format 3, and one of the protocol, to protocol 3 (D-091, item 1). Save migration, the lessons' eighth gap, is stage 7's (D-074, D-092).
>
> **What is built, by phase**
>
> | Phase | What is built | Sections |
> |---|---|---|
> | 1. The store | `create`, a fifth operation, used by scripts and by a built-in tool for the kinds that allow it (D-075); the current scene as a value in the store (D-076); visibility widened by a list (D-080); size limits on text and list values (D-091, item 5); save format 3 and protocol 3 opened | 8, 9, 15, 17 |
> | 2. The context | Cards of who is present, the index and the look-up (D-077; D-091, items 2 to 4, 8 and 17); keep or fade (item 15); the new layout and a second cache point (D-079); the whole save counts as one session until phase 4 (D-099) | 11, 14 |
> | 3. The turn | The thinker and the narrator, with `engine.narrate` and the brief (D-081; item 16); a model, an effort and a reply limit for each role (item 11); the narration check (D-082); status lines (D-085) | 10, 11, 13, 15, 17 |
> | 4. The session | Opening and closing turns and `close` (D-083); layered memory, with a summary per session and session records (D-078, D-099); corrections, `engine corrections`, and the rewrite of the latest turn (D-084, D-090; items 18 to 20); protocol 3 complete in the engine, the client and the relay | 9, 13, 14, 15, 16, 19 |
> | 5. The starter, and the proof | `examples/v5_starter`, a blank V5 starter played from a session zero (D-086; items 6, 7, 10 and 17); two new warnings (items 9 and 17); the chronicle-scale test (item 14); a new part of `LIVE_CHECK.md`; the README | 7, 12, 13, 16, 18 |
>
> Phases run in order, since each builds on the one before; within a phase, briefs that touch different files can run in parallel. Format 3 and protocol 3 are opened in phase 1 and gain their remaining record kinds and messages in later phases. Nothing has been released, so a format-3 save made part-way through the stage need not load once the stage is complete.
>
> **Done when**
>
> - (phase 1) scripted test cases, with no network and on both target platforms, show: an action's script and the Storyteller's `engine.create` each making an entity, and each refused, with the reason, when the name is taken, the kind is not declared or does not allow it, or a value breaks its schema (a text past its `max_length` and a list past its `max_items` included); the made entities surviving a save and a resume, and reaching each player's `state` and `change` messages by their audiences; an action moving the current scene; a value seen through a list reaching a player when their character's list gains its entity, and no other player; and a format-2 save refused with a message that names its format;
> - (phase 2) a scripted test of the request sent to the model shows the layout of section 14: the index in the system text; the window; a second cache point at the window's end in the Anthropic backend's request, which is built offline; and then the cards of the scene, of who is present and of every player character, the entities made since the session began, and the session's summary. `engine.look` by ID and by words returns what section 14 says, "nothing found under" included; an entity marked to fade leaves the index; and a scripted long session folds into its summary and keeps every call within its budget;
> - (phase 3) a scripted turn plays the thinker's canned replies, ending with `engine.narrate`, and then the narrator's canned reply. The narration streams from the narrator's call alone; the brief holds the engine's lines and then the thinker's fields; the brief and the thinker's text are saved and reach no player; and the narrator's request holds no tools, no card and no value but those the brief gives. A thinker that hands over no brief is asked once more, and then the turn ends with a notice. The narration check flags a planted leak and a planted unrecorded name, and records them against their turn. `ready` and every `turn_end` carry each player's own status lines;
> - (phase 4) a scripted session opens and closes with the experience's actions and the Storyteller's turns, and `close` is answered by `closing`. The session's summary starts empty at its opening, its closing turn's record is made, indexed and carried in the next opening turn, and a closing that makes no record keeps the summary (D-099). A correction of an older turn is recorded and named to the thinker in the next turn. A correction of the latest turn rewrites it with the same dice: `turn_replaced`, the replay and a fresh `state` for each player, the replaced records skipped when the save loads, and `engine corrections` listing both. A rewrite that cannot finish puts the original turn back. Every line the engine reads gets exactly one answer (section 15). The client and the relay play these through protocol 3, and the relay's test grows to cover them;
> - (phase 5) `validate --strict` passes on the starter with no warning, and fixtures show each new warning with the right file, line and column. The starter's scripted session zero, a scripted session on the world it made, and a resume all pass. The chronicle-scale test (section 12) keeps every call within its budget and the engine within the hardware budget of section 3;
> - every earlier test still passes on both target platforms, changed only where protocol 3, save format 3, the split into a thinker and a narrator, or the samples' new data change what it reads;
> - a live session of the starter, played by hand with an API key (`LIVE_CHECK.md` part 6), goes through session zero, a corrected turn, a closing and a continued session, and reports the wait before the first narrated word and any `cut_short` notice.
>
> **Not in stage six:** save migration (stage 7, D-092); search by meaning (D-087); holding narration until the check passes (D-088); writing entities made in play into an experience's files (D-089); a ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); the one-hour cache (D-095); replaying corrected turns as an evaluation (D-096); a different default model for any role (D-097); deleting an entity; rewriting any turn but the latest; a roll a player asks for outside an action; a re-roll chosen after seeing the dice; players rolling their own dice; quick commands in front-ends; scene art; importing the chronicle behind `docs/storyteller-lessons.md`; any guarantee that narration never reveals a secret; and models from another provider, or run locally, for any role (R-2).

### Platforms and toolchain (design section 3, quoted)

> Rests on: R-7, D-022, D-059, D-027, D-061.
>
> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds. From stage five every Windows program (the engine, the client and the relay) declares UTF-8 as its **active code page** (the character encoding Windows uses for text passed to a program as plain bytes, such as its command line) in an application manifest built into it with MSYS2's resource compiler, `windres` (D-027). Stage five's build confirmed that each program carries exactly one manifest: the linker keeps the engine's own and drops MSYS2's default one (BRIEF-S5-04). So a path in any script, Greek or Japanese as much as French, can be named on the command line. This needs Windows 10 version 1903 (May 2019 Update) or later; on an earlier Windows the declaration is ignored and such names work only within the machine's own code page, as before. The relay needs Windows 10 or later in any case (D-061).
> - **Linux**, with GCC 11 or later, or Clang 15 or later. This is where a cheap server runs. Clang 14 is not promised: it builds the engine only against an older C++ standard library, such as libstdc++ 11, and fails inside the headers of libstdc++ 13, the version Ubuntu 24.04 installs by default. (libstdc++ is GCC's standard library, which Clang also uses on Linux.)
>
> macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.
>
> "Lightweight" is defined by a budget that tests can measure:
>
> | Measure | Limit |
> |---|---|
> | Machine | 1 virtual CPU, 512 MB of RAM |
> | Engine resident memory, one session loaded | under 100 MB |
> | Engine time per turn, not counting the model call | under 50 ms |
> | Relay resident memory, eight players joined (from stage five) | under 50 MB |
>
> The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6). From stage six the chronicle-scale test (section 12) holds the engine to this budget with about 1,000 entities in play, cards and index included; a turn's two model calls, the thinker's and the narrator's, are outside it, as every model call is.

### Third-party code (design section 4, quoted)

> Rests on: R-7, D-016, D-020, D-017, D-018, D-061, D-066, D-070.
>
> Every dependency is its own logged decision. So far:
>
> | Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
> |---|---|---|---|
> | toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
> | Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
> | nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
> | libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; tests do not need it |
> | cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests, built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proved it on the Windows checks, building and streaming under MSYS2 UCRT64 before any other relay brief started (D-061, D-070, BRIEF-S5-02) |
>
> The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. From stage seven the Windows release is to carry libcurl's library files and the files they load, each with its licence (D-066). Stage six adds no dependency: cards, the index, the look-up and the narration check are the engine's own code, and search by meaning, which would need one, is deferred (D-087).

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON), libcurl (HTTPS, Anthropic backend only) and cpp-httplib (HTTP, relay only). Do not add any other library, including a unit-test framework, a regular-expression library or a text-search library. Each dependency stays confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`, included as `<json.hpp>` through the `nlohmann_json` CMake target) | `.cpp` files only, never a header under `include/`; also the client under `client/` and the relay under `relay/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |
| cpp-httplib (`third_party/httplib/httplib.h`, through the `httplib` CMake target) | files under `relay/` only |

### Repository layout and who owns what in stage six's first two phases

The repository is as stage five left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends: the Anthropic backend and the scripted backend), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop and what the model is sent), `src/cli` (the `engine` program, built as `build/engine`: `validate`, `test`, `play`, `serve`, `snapshot` and `owns`), `client/`, `relay/`, `examples/v5_sample`, `examples/v5_coterie`, `tests/<part>/` for each part's tests, and `tests/acceptance`. Public headers are in `include/engine/`.

Stage six is built in five phases. This brief belongs to one of the first two, which are written now; the briefs for phases 3 to 5 come later. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `include/engine/schema.hpp`, `include/engine/store.hpp`, `include/engine/game.hpp`; `src/common/schema.cpp`; `src/store/**`, `tests/store/**`; `src/game/**`, `tests/game/**` | BRIEF-S6-01 (the store: `create`, size limits and the new schema keys) |
| `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; and `tests/session/save_tests.cpp`, only where it names the save format's number | BRIEF-S6-02 (save format 3) |
| `include/engine/script_host.hpp`, `src/script/**`, `tests/script/**` | BRIEF-S6-03 (`engine.create` in scripts) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`; `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; `include/engine/model.hpp`, `src/model/**`, `tests/model/**` | BRIEF-S6-04 (the Storyteller's `engine.create`, the current scene and turn numbers) |
| `src/cli/**`, `tests/cli/**`; and, only to bring their expected output up to protocol 3, `tests/acceptance/expected_coterie_served.jsonl`, `tests/acceptance/sample_served_secrets.cmake` and any other expected output under `tests/acceptance/` that protocol 3's new fields change | BRIEF-S6-05 (protocol 3 opened in `engine serve`) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`; and, only where the new context's size moves a fold or a budget figure that a test expects: the test cases under `examples/*/scenes/tests/`, `tests/cli/expected/**`, `tests/cli/fixtures/**` and the expected files under `tests/acceptance/` | BRIEF-S6-06 (cards, the index, the look-up and the new layout) |
| `src/model/anthropic_json.cpp`, `src/model/anthropic_json.hpp`, `tests/model/**` | BRIEF-S6-07 (the second cache point) |

Files pass from one brief to a later one only once the earlier brief is merged: `include/engine/save.hpp`, `src/save/**`, `tests/save/**` and `tests/session/save_tests.cpp` pass from S6-02 to S6-04; `include/engine/session.hpp`, `src/session/**` and `tests/session/**` pass from S6-04 to S6-06; `src/model/anthropic_json.*` and `tests/model/**` from S6-04 to S6-07; `tests/cli/**` and the acceptance files S6-05 changes from S6-05 to S6-06. Every public header not named above is frozen (`value.hpp`, `dice.hpp`, `hash.hpp`, `problem.hpp`, `doc.hpp`, `loader.hpp`, `scripted_backend.hpp`, `anthropic_backend.hpp` and the rest), and so are `src/common` but for `schema.cpp`, `src/dice`, `src/loader`, `client/`, `relay/`, `examples/` (but for S6-06's expectations), `tests/support`, `tests/skeleton`, `tests/windows`, `tests/acceptance` (but for the files named above), `docs/`, `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `.github/workflows/build.yml`: do not change them. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each engine part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS store`).

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 the store | at once; it runs alone |
| 1 | 02 save format 3, 03 `engine.create` in scripts | once 01 is merged; these two run in parallel |
| 1 | 04 the Storyteller's `engine.create`, the current scene and turn numbers | once 02 and 03 are merged |
| 1 | 05 protocol 3 opened in `engine serve` | once 04 is merged |
| 2 | 06 cards, the index, the look-up and the new layout | once 05 is merged |
| 2 | 07 the second cache point | once 06 is merged, so that its test can check the new layout's request |

Briefs that run at the same time own disjoint files, so their work can be merged in any order. Phase 3 (the turn: the thinker and the narrator, roles, the narration check and status lines), phase 4 (sessions and corrections) and phase 5 (the starter and the proof) are briefed later; do not start on anything they hold.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable. Engine code starts no thread and no process.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order. Wherever players are listed or messages are copied to several players, use the order of the experience's `players` list.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing. A refused operation or tool call is a reason in plain words, never an exception that ends the session.
- Add a new member at the end of an existing struct or enum, and a new parameter at the end of a function with a default, so that existing code keeps compiling.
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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass. At the start of stage six (`main` at commit 03b2ecf, with only documents changed since) there are 210 tests in a normal build on Linux and 212 in one without libcurl (which adds `cli_play_no_backend` and `cli_serve_no_backend`), and 211 in a normal build on Windows, where `client_terminal`, which needs a POSIX terminal, is not built and the tests under `tests/windows/` are.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push: Ubuntu with GCC, and Windows in MSYS2's UCRT64 environment. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

No test may reach the network beyond the local machine or need an API key. Nothing you do in this brief calls the Anthropic API: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

Design section 9, "Saving and loading", quoted in full:

> Rests on: R-1, D-006, D-007, D-014, D-015, D-044, D-049, D-074, D-075, D-076, D-078, D-081, D-082, D-084, D-090, D-091, D-092.
>
> A save is a directory of plain text files:
>
> - a **snapshot**: the whole entity store at one moment, as JSON;
> - the **operation log**: one line of JSON per operation, appended as each happens;
> - a header recording the save's format number, the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
> - from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). Both are kept as further kinds of line in the operation log (`log.jsonl`), not as separate files. A resumed session reads the summary back instead of asking the model again.
> - from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.
> - from stage six, **format 3** (D-091, item 1): the `create` operation and the entities it made, which the snapshot holds beside the authored ones (section 8); each turn's number (section 16); each turn's brief and the thinker's own text, seen by the Storyteller only (section 10, D-081); the opening and closing of each session (section 16, D-083); each correction, and each narration flag as a candidate correction (sections 16 and 17, D-082, D-084); and a line marking a turn as replaced by a rewrite (D-090). Each is a further kind of line in the operation log. The running summary covers the current session only, and a session record is an entity like any other (section 14, D-078). The header still records the scene the save started on; the scene being played is the value in the store that `experience.toml` names, when it names one (section 8, D-076).
>
> The snapshot is refreshed after every turn by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Each snapshot records the dice generator's state and how many log lines it reflects. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.
>
> **Two snapshots, from stage six** (D-084). So that the latest turn can be rewritten, a format-3 save keeps the snapshot from before the latest turn beside the current one: the current one is renamed to the earlier one's name before the new one is renamed into place. A rewrite restores the store and the dice from the earlier snapshot; the log is never cut. The replaced turn's lines stay in the log, after a line that marks them as replaced, so loading skips them and `engine corrections` counts them (D-090).
>
> One process writes to a save at a time. Group play keeps it so: one `engine serve` process plays a session, and every player's lines reach it through its one front-end (D-044), which for players on other machines is the relay (section 19). Concurrent writers are not supported.
>
> A stage-four engine refuses a save in format 1, made before stage four, with a message that names its format. A format-1 save records no player for its turns, and stage four changes the sample's files, so the content hash would refuse the sample's format-1 saves in any case. A stage-six engine refuses a format-2 save the same way. Nothing has been released, so no player's saves are stranded.
>
> **Known gap: a chronicle stops at the first change to its files.** The content hash refuses a save once any file of its experience changes (D-007), so a long chronicle stops at the first fix to its pack, the starter's included (section 16). How a chronicle continues past such a change, and past a change of save format, is deferred to stage 7, where it is built before the first release (D-074, D-092).
>
> **V5 check and opposite check.** Saving works on the store and the log, which carry no knowledge of any rules system, so a V5 session and a d20 session save identically. From stage six a V5 chronicle's made Kindred and a d20 campaign's made innkeeper are both entities in the snapshot, and a rewritten Rouse Check and a rewritten attack roll are both marked the same way in the log.

From design section 8, "Game state", the operation you write:

> **A fifth operation, from stage six: `create`** (D-075). `create` makes a new entity of a kind the schema declares. It gives the kind, a name and some values; the new entity's ID is `<kind>.<name>`, the same form as an authored entity's (D-005), and the name follows section 7's rule for file names (lower-case letters, digits and underscores). Every value given is checked against the kind's schema, and a value not given takes its schema default, as an authored entity's does. The engine refuses a `create` whose kind is not declared, whose ID is already used by a file of the experience or by an entity made earlier in the save, or whose values do not fit. A made entity is logged, saved and replayed like any other change, takes its values' audiences from its kind's schema as an authored entity does (section 17), and from then on is an entity like any other. There are two routes to `create`: a script's `engine.create` (section 6), for kinds whose values a rule decides, and the Storyteller's built-in tool `engine.create` (section 10), offered only for kinds whose schema allows it. Nothing deletes an entity: one that leaves the story is marked by its own values, such as being marked to fade (below). The one exception is a rewrite of the latest turn, which removes what that turn made (section 16).

### Choices already made for this brief

These were settled with the design (its report's items 1, 2 and 9) or are fixed here so that the later briefs can rely on them. They are not yours to change:

1. **Format 3 now.** `kSaveFormat` becomes 3 in this brief, and the engine writes and reads format 3 only. Format 3 gains its other kinds of line in later phases. Nothing has been released, so a format-3 save made part-way through the stage need not load once the stage is complete.
2. **Older formats are refused by name.** A format-1 save is refused as before, with the format this engine reads now named; a format-2 save is refused the same way, saying it was made before stage six. Any other number is `unsupported save format <n>`, as now.
3. **A `create` line.** A `create` is one line of the operation log, `"t":"op"` like the other four operations, with `"op":"create"`, the new ID under `entity`, its `kind`, and `values`: every value the entity starts with, by name in byte order, each written as the snapshot writes values (an integer as a number, a boolean as `true` or `false`, text as a string, a reference as `{"ref":"<ID>"}`, a list as an array). It has no `value` and no `arg`. The other four operations' lines do not change.
4. **The snapshot is unchanged.** A made entity is written in the snapshot like any authored one, under its ID with its kind and values. The snapshot does not mark which entities were made in play: the log's `create` lines say so.
5. **The header is unchanged** but for its format number: it still records the scene the save started on (`start_scene`), whatever the current scene later becomes (report item 5).

## What is there now

- `include/engine/save.hpp`: `kSaveFormat` (2), `SaveHeader` (`format`, `experience`, `content_hash`, `start_scene`), `Snapshot`, `RecordType` and `LogRecord` (one log line), `SaveWriter`, `LoadedSave`, `load_save`, `replace_file`.
- `src/save/format.cpp` turns each of these into JSON and back with nlohmann/json, compactly, one line per record, in a fixed order of fields. `kOpNames` maps `OpType` to `set`, `adjust`, `add` and `remove`; `op_name` throws `FormatError("unknown operation type <n>")` for any other, so a `Create` cannot be written yet. `encode_value` and `decode_value` write and read one value (the snapshot's form). The reader is strict: a field it does not expect is `unknown field '<name>'`, a missing one `field '<name>' is missing`, and a field of the wrong type `field '<name>' must be <...>`. `src/save/save.cpp` adds the file and line, as in `log.jsonl line 7: unknown field 'arg'`, and the header's errors as `header.json: <reason>`.
- `decode_header` refuses format 1 with `save format 1 was made before stage four; this engine reads only format 2`, and any other number but 2 with `unsupported save format <n>`.
- `tests/save/format_tests.cpp` and `writer_tests.cpp` test the format and the writer (label `save`). `tests/session/save_tests.cpp` (label `session`) makes a save, rewrites its header's format from 2 to 1 and expects the format-1 message; it is the one session test that names the format's number, and you may change it for that alone.
- BRIEF-S6-01 added `OpType::Create` and two members at the end of `Op`: `kind`, the new entity's kind, and `values`, a `std::map<std::string, Value>` of every value it starts with. For a `Create`, `entity` holds the new ID and `value` is empty.

## Interfaces you must honour

`include/engine/save.hpp`: `inline constexpr int kSaveFormat = 3;` Nothing else in the header changes.

The header's refusals, as `load_save` reports them:

```
header.json: save format 1 was made before stage four; this engine reads only format 3
header.json: save format 2 was made before stage six; this engine reads only format 3
header.json: unsupported save format 4
```

A `create` line, exactly as written for this operation (one line in the file; nothing after `values`):

```
{"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,"epithet":"the ferryman's widow","notes":"","pronoun":"she","voice":"slow and dry"}}
```

and, for a kind with a reference and a list:

```
{"t":"op","op":"create","entity":"promise.ferry_debt","kind":"promise","values":{"faded":false,"owed_to":{"ref":"character.marcus"},"witnesses":[{"ref":"character.wren"}],"words":"I will bring you the ferryman's ledger by the next new moon."}}
```

Reading one back gives an `Op` equal to the one written. A `create` line is refused, in the reader's existing words, when it lacks `kind` or `values`, when it has `value` or `arg`, when `kind` is not a string, when `values` is not an object (`field 'values' must be an object`), or when one of its values cannot be read (`value '<name>': <reason>`, as the snapshot's reader words it). The format layer does not check the values against a schema: the store does that when the session replays the line.

## What to build

1. Format 3 and the two refusals, in `src/save/format.cpp`, with `kSaveFormat` in `include/engine/save.hpp`.
2. The `create` line, written and read in `src/save/format.cpp`.
3. The format number in `tests/save/` and `tests/session/save_tests.cpp` brought up to 3.

## Tests

Label `save`:

1. **`save_format_three`**: a save created now has `"format":3` in `header.json`; a header with format 1 and one with format 2 are each refused with the exact message above, and nothing after the format is read (a format-2 header holding unknown fields still gets the format-2 message); format 4 and `-1` are `unsupported save format <n>`.
2. **`save_create_record`**: the two `create` lines above, encoded from their `Op`s, are byte for byte as shown, and decode to equal `Op`s; a `create` whose values hold every kind of value, an empty list and an empty text included, round-trips; each malformed `create` line listed above is refused with its reason; a `SaveWriter` appends a `create` line and `load_save` reads it back, with the file and line in any error.

Bring every existing test that names format 2 up to format 3, including the format-1 message's last word in `tests/session/save_tests.cpp`. No other existing test changes.

## Files you may create or change

`include/engine/save.hpp`, everything under `src/save/` and `tests/save/`, and, only where it names the save format's number, `tests/session/save_tests.cpp`. Nothing else: not the session (which BRIEF-S6-04 teaches to write and replay `create`), not `tests/acceptance/LIVE_CHECK.md` (rewritten in phase 5), and not the store.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L save --output-on-failure
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly two more tests than when BRIEF-S6-01 was merged. `engine test` on each sample prints exactly what it printed before your change (`tests/acceptance/expected_test_output.txt` and `tests/acceptance/expected_coterie_test_output.txt`): a save's format does not change any state.

## Out of scope

- Turn numbers in the save, and making the session write or replay a `create` (BRIEF-S6-04).
- Every other kind of line format 3 will hold: a turn's brief and the thinker's text, a session's opening and closing, corrections, narration flags and replaced turns (phases 3 and 4).
- The second snapshot that a rewrite of the latest turn needs (phase 4).
- Save migration, or any way to read a format-2 save (stage 7).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Every existing test whose expectation you changed, with the reason.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
