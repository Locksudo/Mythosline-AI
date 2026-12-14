Revision: 2

# BRIEF-S6-06: Cards, the index, the look-up and the new layout

## Goal

Change what the Storyteller is sent each turn, so that a long chronicle fits its budget:

1. **cards**: the engine writes out, from the store, the entities that are present (the current scene, what it names, and every player character), each as a card;
2. **the index**: one line for every other entity, in the system text for the entities that existed when the session began, and in the part sent fresh each turn for those made since; an entity marked to fade leaves it;
3. **the look-up**: a built-in tool, `engine.look`, that returns cards by ID or by words and changes nothing;
4. **the layout**: the system text and the window first, both cacheable, and everything that changes each turn in the newest player message, after the window.

These replace the stage-two context, which sent every entity's values as they were when the session began and a list of every value changed since.

## Where this brief sits

Phase 2 of stage six. It starts once BRIEF-S6-05 (protocol 3 opened in `engine serve`) is merged, so that phase 1 is done, and runs alone. BRIEF-S6-07 (the second cache point) follows it: it marks a cache point at the end of the window you lay out, which it finds from the request's shape: the message before the newest player message.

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
- **Card:** one entity written out by the engine from the store for the model, with its values; and the **index**, one line for each entity whose card is not in the call. Both are new in this brief (design section 14).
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

All of design section 14, "Context and cost", but for its "Layered memory" paragraph and list, which this brief builds only in part (see "Sessions until phase 4" below):

> Rests on: R-2, R-7, D-014, D-015, D-031, D-032, D-035, D-077, D-078, D-079, D-081, D-082, D-083, D-084, D-091, D-099.
>
> The **context** is everything the engine sends the model in one call: standing instructions, the tools the model may call, and the story so far. A model accepts only so much context per call, and every token in it is paid for on every call, so a long chronicle cannot simply send everything. This section describes how the engine keeps the context within a **budget** (a limit, counted in tokens) without letting anything exact slip.
>
> Until stage six every call carried every entity as it stood when the session began, and a snapshot of what had changed since (D-034). That does not scale: the chronicle behind `docs/storyteller-lessons.md` reached about 1.2 million tokens of record, more than the model's whole window of 1 million and twenty times the default budget. From stage six each call carries in full only who is present, a one-line index of everything else, and a tool with which the Storyteller looks up the rest (D-077, which replaced D-034). The window of recent turns and the summary carry over from stage two, with the summary now covering one session (D-078, which replaced D-012).
>
> **Cards** (D-077; D-091, items 4 and 17). A **card** is one entity written out by the engine from the store: its ID, then the pronoun and voice its kind's schema names (section 8), then every other value, with the values that only the Storyteller sees gathered at the end under one heading, "Storyteller only", rather than marked line by line (D-082). A value seen only by its owner is marked with whose it is, as in stage four (section 17). A card also lists the IDs of the entities that cite it, such as the promises that name a person, so that they are one look-up away. Cards are written from the store each time, so they are always exact; the model never writes one.
>
> **Who is present.** Each turn's context carries the cards of: the current scene (section 8); every entity the scene references directly, through a reference value or a list of references (the characters present, the facts it cites, the rulings that apply); and every player character, wherever they are. What counts as present is therefore the experience's data, not the engine's judgement: a scene that wants someone present names them.
>
> **The index** (D-077; D-091, item 2). Every other entity is one line of the **index**: its ID and, where its kind's schema names one, its index line, cut to 120 characters. A kind that its schema leaves out of the index (`index = false`), and an entity marked to fade (below), are reached by look-up only. The index as it stood when the session began is in the system text, where it is cached; entities made since are listed in the part sent fresh each turn.
>
> **The look-up** (D-077; D-091, item 3). `engine.look` is a built-in tool that changes nothing. Given `id`, it returns that entity's card; given `words`, it returns the cards of the entities whose ID, index line or alias values (section 8) contain every one of the words as a whole word, ignoring case for unaccented Latin letters. It returns at most 20 cards, then "and N more". When nothing matches, it says "nothing found under: " and the words, never that the thing does not exist, since an empty search is not proof (lesson 6 of `docs/storyteller-lessons.md`). A look-up is not an applied call: it sends the players nothing and does not count towards the retry limit, though the model call that reads its result counts within the turn's limit of 8 model calls, which is unchanged. Search by meaning is deferred to stage 7 (D-087).
>
> **Keep, or let fade** (D-091, item 15). Nothing made in play is deleted, since once it exists in the story it is so. In the closing turn (section 16) the Storyteller reviews the entities made in that session and marks those not worth carrying forward, through the boolean value their kind's schema names as `fade`. A marked entity leaves the index, so it no longer costs every call, and is still found by look-up.
>
> **Layered memory** (D-078). The engine remembers a chronicle in four layers:
>
> 1. values in the store, exact, written out by the engine on cards;
> 2. the cards of entities made and changed in play (section 8), carried while their entity is present and found by look-up otherwise;
> 3. one **session record** for each session: an entity of the kind `experience.toml` names, which the Storyteller makes with `engine.create` in the session's closing turn, from the running summary; it is then indexed and found by look-up like any other entity;
> 4. a running **summary** of the current session's turns that have left the window. It starts empty at each session's opening.
>
> The opening turn of a session carries the card of the last session record. An experience without `[session]` has no session records, and its summary, as before stage six, covers the whole save. Until phase 4 of stage six builds sessions, the whole save counts as one session begun when the save was made (D-099).
>
> **The layout** (D-079). The engine assembles each call of the thinker in a fixed order, from the material that never changes to the material that changes every turn:
>
> 1. **The system text, cached.** The engine's standing instructions to the thinker (section 10); the experience's `storyteller` text; and the index as it stood when the session began. The tools (the experience's actions and the engine's built-in tools) are sent beside it and cached with it. From stage four the engine's part names the player characters and says how to keep a secret (sections 16 and 17).
> 2. **The window, cached.** The recent turns, word for word: each player's line, beginning with the ID of the player character who spoke it when there are two or more (section 16), and the narration the players read. The Anthropic backend marks a second cache point at the end of the window (section 11).
> 3. **The part sent fresh each turn**, in the newest player message: the cards of the scene, of who is present and of every player character; the index lines of the entities made since the session began; the running summary, and in the opening turn the last session record; the whispers made in the turns still in the window, each naming its player (section 17); any correction or narration flag that the Storyteller has not yet been told of (sections 16 and 17); and last, the player's new line.
>
> The context is assembled once at the start of a turn and stays the same for every call within it. Outcomes during the turn reach the thinker through tool results, as in stage one (section 10), and so do a look-up's cards. Earlier turns go back as plain text, without the model's reasoning (section 11). Because the fresh part comes after the window, the window is read from the cache on every call after the first, across turns and within one; the fresh part, now the larger, is never cached.
>
> The narrator's call carries none of this: only the narrator's standing instructions, the experience's `narrator` text and the brief (section 10, D-081). A summary call carries the summary so far and the turns being folded.
>
> **The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model on a card. The standing instructions say that cards win wherever the summary disagrees with them. When turns are folded, their whispers are folded with them, and the model is asked to say who heard each. No player is ever sent the summary, so it may hold what one player alone has learned (section 17); a session record's values take their audiences from its kind's schema like any other entity's.
>
> **Measuring size.** The engine does not count tokens itself. Each `Response` already reports the tokens the call used (section 11). The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input, a third of its bytes in tokens. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. Folding also stops once the estimate is at most three quarters of the budget and only then adds the new summary, so the estimate after folding ends above the budget if one fold grows the summary by more than a quarter of the budget, which cannot happen at the default of 60,000 tokens with summaries capped at 1,024 tokens but can near the smallest budget allowed, 1,000 tokens. This needs no tokeniser (the provider's own rule for splitting text into tokens) and no second call to the provider. The scripted backend reports token counts too, so a test of the budget is repeatable with no network. A look-up's cards arrive within the turn, after its context was measured, so a turn with many look-ups can overshoot further; the turn's limit of model calls bounds it.
>
> **The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035, kept for stage six by D-091, item 13, since calls should shrink with cards rather than grow) and no ceiling per session, and either can be overridden when the program is started:
>
> - a **context budget per call**: when the context would pass it, old turns are folded into the summary;
> - an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, the narrator's and summary calls included, and is kept in the save so that the ceiling still holds after a resume.
>
> ```toml
> # experience.toml (illustrative only; the key names are settled in the stage-two brief)
> [budget]
> context_tokens = 60000      # per call: past this, the oldest turns are folded into the summary
> session_tokens = 2000000    # optional: past this, the engine stops calling the model
> ```
>
> **Caching.** **Prompt caching** is a provider feature: when the start of a request (its **prefix**) is identical to an earlier request's, the provider can reuse its work on that part and charge less for it. Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks two cache points on its own: one at the end of the system text and the tool definitions (D-032), and from stage six one at the end of the window (D-079). The model interface does not change, and the scripted backend does nothing. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context. A cache lasts five minutes unless it is read again; whether that survives the pauses at a real table is measured by the live check, and the one-hour lifetime is deferred to stage 7 (D-095). The provider's own compaction and context editing, both in beta, are not used: the engine keeps its own fold, since it rebuilds every call from the save (D-091, item 12).
>
> **V5 check.** At Elysium's gate the scene references Marcus and the fact of the Prince's seal, so Marcus's card, with his attitude and allegiance under "Storyteller only", and the fact's card are in every call while the coterie is at the gate. Once the scene moves to the Prince's court, Marcus is one line of the index, found by `engine.look` with `words = ["gatekeeper"]` if the schema marks his epithet as an alias. A character's Hunger, the superficial and aggravated damage on their Health and Willpower, and resources that rise and fall are values on the player characters' cards, so they reach the model exactly every turn, however long ago they last changed. A boon owed to Marcus, made in play as a promise entity in the words spoken, is listed on Marcus's card as citing him, and its own card is one look-up away. The session record of the night it was struck names it, and the next session's summary starts empty. Whether the player knows the Prince's secret is a value, the character's list of known facts, so it stays exact on the player character's card; only the story around it lives in the summary. In group play, what one player learned in a whisper lives in the summary once its turn is folded, and no player sees the summary.
>
> **Opposite check.** A d20 game uses the same mechanism through data alone. A dungeon room references its monsters, traps and treasure, so their cards are in the call while the party is in the room, and the next room's are found by look-up. Hit points, spell slots and conditions are values on cards; the quest-giver's promise is an entity of the d20 pack's own promise kind; and a campaign's session records are entities of its own record kind. What is present, which value gives an index line, which values are aliases and which kind holds session records are all the experience's data. The layout, the cards, the index, the look-up, the window, the summary and the two budget numbers know nothing of any rules system.

From design section 8, "Game state" (the schema keys this brief reads; BRIEF-S6-01 built them):

> **What a schema file says about its kind, from stage six.** A schema file's top level may hold, besides `audience` (section 17), these keys, each naming the experience's own values; and a value's declaration may hold three new keys.

> | Key | Where | Meaning |
> |---|---|---|
> | `creatable = true` | top level | the Storyteller may make entities of this kind with `engine.create` (D-075) |
> | `index = "<value>"`, or `index = false` | top level | the text value that gives each entity's line in the index, or no index line at all, so its entities are reached by look-up only (D-077; D-091, item 2). Without the key, the line is the ID alone |
> | `pronoun = "<value>"`, `voice = "<value>"` | top level | the values the engine writes first on a card and in the brief's "Present" line (D-091, item 17) |
> | `fade = "<value>"` | top level | a boolean value that, once true, takes the entity out of the index (D-091, item 15) |
> | `seen_through = "<value>"` | top level | the name of a list value on player characters; a player whose character's list names an entity of this kind also sees its Storyteller-only values (D-080, section 17) |
> | `alias = true` | a text value, or a list of texts | the look-up also matches its words (D-091, item 3) |
> | `max_length`, `max_items` | a text value; a list | the size limits above |

From design section 10, "What the engine decides and what the model decides" (the thinker named here is, until phase 3 splits the turn, the Storyteller as it is now):

> Besides the ruleset's actions, the engine offers the thinker tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes; from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17); and from stage six three more. `engine.create` makes an entity of a kind whose schema allows it (section 8, D-075), taking `kind`, `name` and `values`. `engine.look` returns cards and changes nothing (section 14, D-077). `engine.narrate` hands over the brief and ends the thinker's part of the turn (D-081). Each is checked like any other call, and a rejected call counts towards the retry limit, except a look-up, which changes nothing (D-091, item 3).

### Sessions until phase 4

The approved plan, as amended (decision D-099), puts the summary per session and the session records in phase 4, with a session's opening and closing, which mark where a session starts and make its record. So this brief builds the context of section 14 with the whole save counted as one session.

Until phase 4, therefore:

- "when the session began" means when the save was made: the index in the system text lists the experience's own entities, as `Game::entities` holds them, so the system text is still built from the game alone and a continued save sends the same bytes; and every entity made in play is listed in the part sent fresh each turn;
- the running summary covers the whole save, as now;
- there is no session record, and no opening turn to carry one.

### Choices already made for this brief

These are fixed here, so that later briefs and the project's owner can rely on them. They are not yours to change:

1. **A card.** A card is written like this, each line ending in a line feed:

   ```
   ### character.marcus
   pronoun = he
   voice = low and patient
   clan = Nosferatu
   hunger = 1
   knows = [fact.marcus_debt] (seen by character.ash's player only)
   Storyteller only:
   attitude = -1
   allegiance = the Prince
   Cited by: promise.ferry_debt, scene.elysium_gate
   ```

   The heading is `### ` and the ID. Then the value its kind's schema names as `pronoun`, then the one it names as `voice`, where named; then every other value in the order the schema declares them (`KindSchema::order`), each as `<name> = <value>` with the value as `to_display` writes it. A value that some player may see but not every player is marked as stage four marks it (`(seen by character.ash's player only)`, `(seen by the players of … only)`). The values no player may see are left out of that list and written after it, under the line `Storyteller only:`, unmarked, in the same order; with none, the line is left out. Who may see a value is decided by `viewers_of_value(game, store, entity, value)` (BRIEF-S6-01), so a fact a player knows through a `seen_through` list is marked as theirs. Last, `Cited by: ` and the IDs of the entities that refer to this one through a reference value or a list of references, in byte order, each once; with none, the line is left out.
2. **Who is present.** The current scene (`Session::scene()`, as BRIEF-S6-04 made it follow the store); then every entity the scene refers to through a reference value or a list of references, in the order its schema declares the values and a list holds its items; then every player character, in the order of the experience's `players`. Each once, at its first place. An ID that names no entity in the store is left out. Only one level deep: what a present character refers to is not present.
3. **An index line.** `- <ID>`, or, where the kind's schema names an `index` value, `- <ID>: <that value's text>`, the text cut after its 120th character (code point) with `…` added when it is cut, and line feeds in it replaced by spaces. An entity of a kind with `index = false`, and an entity whose `fade` value is true, has no line. Lines are in byte order of ID.
4. **The system text**, built once for the session from the game alone, in this order: the experience's `storyteller` text; `## How to act` and the engine's instructions (choice 7); `## The players` as now, with the secrets line and the whisper line where they apply now; then `## The index` and the index lines of `Game::entities`. It no longer holds `## The setting when the session began`.
5. **The part sent fresh each turn**, one text block at the start of the newest player message, in this order:

   ```
   ## Current scene: <ID>

   ## Present
   <the cards of choice 2, each followed by a blank line>
   ## Made since the session began
   <the index lines of the entities in the store that are not among Game::entities, or "(Nothing yet.)">

   ## The story so far
   <the summary, or "(Nothing yet: every earlier turn follows in full.)" as now>
   <the whispers section, as now, when there are whispers in the window>
   ```

   The player's line follows as a second text block of the same message, as it is sent now (with its player's ID in front in group play). It no longer holds `## The state now`.
6. **The messages.** The window's turns as now (each player's line, then the narration), then the newest player message. Nothing is put into the window's first message any more. Within a turn the request only grows, as now.
7. **The engine's instructions.** `## How to act` keeps its first part, and its second part, which said that the state given each turn wins over the setting and the summary, becomes exactly:

   > Each turn begins with the cards of the current scene, of everyone and everything it names, and of every player character, written by the engine from the game's state, so they are exact: where the story so far disagrees with a card, the card is right. Everything else is one line of the index, or of the entities made since the session began: call engine.look with an entity's ID, or with words, to read its card. A look-up that finds nothing means only that nothing was found under those words, not that the thing does not exist.

8. **`engine.look`.** Always offered, placed after every other tool (after `engine.create` when it is offered). Its input schema, given through `ToolDef::input_schema` (BRIEF-S6-04):

   ```json
   {"type":"object",
    "properties":{"id":{"type":"string"},"words":{"type":"array","items":{"type":"string"}}},
    "additionalProperties":false}
   ```

   with neither required, and a description that says it returns cards by an entity's ID or by words, changes nothing, and that finding nothing is not proof. Exactly one of `id` and `words` must be given, and `words` must hold at least one word.
9. **What it finds.** By `id`: that entity's card. By `words`: the cards of every entity in the store whose ID, index value and `alias` values (a text, or a list of texts) together contain every word given. A word is a run of characters that are not ASCII spaces or ASCII punctuation, so `character.marcus` holds `character` and `marcus`, and a word given that holds punctuation counts as the words it splits into. Words are compared byte for byte, but with the ASCII letters A to Z taken as a to z. Faded entities and kinds with `index = false` are found like any other. The cards are in byte order of ID, at most 20, then a line `and <N> more`.
10. **Its result.** `{"ok":true,"text":"<the cards, each followed by a blank line>"}`; when nothing is found, `{"ok":true,"text":"nothing found under: <the id, or the words joined by spaces>"}`. A call with both `id` and `words`, or neither, or with a parameter of the wrong JSON type, is answered with the existing rejection result and the reason (`give either 'id' or 'words'`, `parameter 'id': expected a text`, `parameter 'words': expected a list of texts`, `parameter 'words': give at least one word`). Neither kind of answer counts as an applied or a rejected call: a look-up never counts towards the retry limit. Nothing is logged and nothing is told to the listener. The model call that reads its result counts within the turn's limit of model calls, as every call does.
11. **The estimate.** The estimate of a turn's context grows from the last reported figure as now, with the part sent fresh each turn taking the place of the opening block: the session keeps the size of the last turn's fresh part, and on resume works it out as it now works out the opening block's, from the store and the summary as that turn saw them.
12. **Test expectations.** Where the new context's size moves the point at which a test's turns fold, or a budget figure a test expects, you may change that expectation (a test case's `folded` or `budget_spent`, an expected line of `serve`, an acceptance test's expected output) and nothing else in it. List each change in your report, with the old and the new figure.

## What is there now

- `src/session/prompt.cpp` builds what the model is sent. `system_text(game)` writes the `storyteller` text, `## The setting when the session began` (every value of `Game::entities`, in name order, as `<id>.<name> = <value>` with its mark), `## How to act` (`kHowToAct`, then `kStateWins`), and `## The players` (with `kSecrets` when any value is marked and `kWhisperLine` in group play). `opening_block(game, store, scene, summary, whispers)` writes `## Current scene: <id>` and the scene's values, `## The story so far`, `## The state now` (every value that differs from `Game::entities`, or `(Nothing has changed since the session began.)`) and the whispers section. `mark_of`, `append_value`, `describe`, `to_display`, `whisper_section` and `fold_prompt` are there to reuse. `tool_defs(game)` lists the tools; BRIEF-S6-04 added `engine.create` last, when offered.
- `src/session/session.cpp`'s `turn_messages(game, transcript, from, opening, input)` sends the window's turns, then the new line, with the opening block put in front of the window's first message, so that the messages alternate. `play_turn` builds the request once per turn, estimates it (from `last_reported_` plus what is new, with `last_prefix_bytes_` the size of the last turn's opening block), folds old turns into the summary when the estimate passes the budget, and then calls the model, handling each tool call in `handle_call`. `resume` works out `last_prefix_bytes` by replaying the logged operations up to the last `player` line.
- `src/session/tool_calls.cpp` holds the readers and writers of tool calls, with the wording `the arguments are not a JSON object`, `unknown parameter '<name>'` and `parameter '<name>': <reason>`; `rejection_json(reason)` writes `{"ok":false,"error":"<reason>"}`.
- `include/engine/model.hpp`'s `ToolDef` has `input_schema` (BRIEF-S6-04): when not empty, the JSON schema of the whole input, sent in place of one built from `params`.
- `include/engine/schema.hpp`'s `KindSchema` has (BRIEF-S6-01) `order`, `indexed`, `index`, `pronoun`, `voice`, `fade` and `seen_through`, and `ValueDecl` has `alias`, `max_length` and `max_items`. `include/engine/game.hpp` declares `viewers_of_value`. `Store::ids()` lists IDs in byte order.
- The tests in `tests/session/context_tests.cpp`, `group_tests.cpp` and `turn_tests.cpp` check the present layout's text; `examples/v5_sample/scenes/tests/long_session.toml`, `session_ceiling.toml` and the test cases of `tests/cli/fixtures/budget` and `tests/cli/fixtures/serve` check where turns fold and when the ceiling is reached. `tests/session/fixtures/made` is BRIEF-S6-01's fixture (the coterie with `chronicle.main`'s current scene, `scene.court`, the `creatable` kind `person` with `index = "epithet"`, an `alias` epithet, `pronoun` and `voice`, the kind `promise` with `index = "words"` and `fade = "faded"`, and `fact`'s `seen_through = "knows"`).

## Interfaces you must honour

The model interface does not change. `Session`'s public functions do not change. The private helpers in `src/session/session_detail.hpp` are yours to change. `tool_defs` keeps the existing tools in their order, then `engine.create` when offered, then `engine.look`.

## What to build

1. In `src/session/`: cards, who is present, index lines, the new system text, the fresh part and the new messages, `engine.look`, and the estimate, as the choices say.
2. The tests below.
3. The existing tests brought up to the new layout: the session tests that check the context's text are rewritten for it, keeping what each checks (that a value reaches the model, that a mark is right, that a whisper is listed, that the window and the summary are right). The expectations of choice 12, if any move.

## Tests

Each new test is its own test executable, label `session`, run on `tests/session/fixtures/made` unless it says otherwise:

1. **`session_cards`**: the card of a player character with a value marked for its owner; of `character.marcus` with Storyteller-only values under the heading; of `fact.prince` before and after Wren learns it through `action.learn` (Storyteller only, then marked as Wren's); of a `person` made with `engine.create`, pronoun and voice first; and `Cited by:` on a character that a made promise names. Each compared with its exact text.
2. **`session_present`**: at Elysium's gate, the present cards are the scene's, then each entity it refers to in schema order, then Wren's and Ash's, each once; after `action.move` to `scene.court`, the next turn's are the court's and the player characters'; an ID in the scene that names nothing is left out.
3. **`session_index`**: the system text ends with `## The index` and one line for each of `Game::entities` but those with `index = false` and those whose `fade` value is true; an index value of 130 characters is cut after 120 with `…`; a kind with no `index` key gives the ID alone; a `person` made in play is listed under `## Made since the session began` from the next turn, and a promise made and then marked `faded` leaves that list; the system text of a continued save is byte for byte the first run's.
4. **`session_look`**: by ID; by one word and by two (`ferryman widow` finds `person.ilse` by her epithet, and `FERRYMAN` does too); by a word in an `alias` list; 25 matches give 20 cards and `and 5 more`; `nothing found under: the hidden door`; a faded entity found; each rejection of choice 10 with its reason. A turn with five look-ups and one rejected `engine.set_value` at a retry limit of 1 does not end with `too_many_rejected` until the second rejected `engine.set_value`; no look-up reaches the listener or the save.
5. **`session_layout`**: the first call of a turn sends the system text of choice 4, the window's messages unchanged from the previous turn's call, and then the newest player message with the fresh part as its first block and the line as its second; every later call in the turn sends that request with only the turn's replies and results added after it.
6. **`session_long_play`**, on the fixture with 200 further `person` entities written by the test into a copy of it, each with an epithet: 60 scripted turns that move between the two scenes, make an entity every third turn, look one up every fourth, and fold, at a context budget of 8,000 tokens. Every turn's estimate (`TurnResult::context_estimate`) is within the budget, and the session folds at least once.

Every existing test must pass, changed only as "What to build" says.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**` and `tests/session/**`; and, only for the expectations of choice 12: the test cases under `examples/*/scenes/tests/`, `tests/cli/expected/**`, `tests/cli/fixtures/**` and the expected files under `tests/acceptance/`. Nothing else: not the model backends (BRIEF-S6-07's), the store, the game, the save or the command-line program.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/session/fixtures/made
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly six more tests than when BRIEF-S6-05 was merged; `validate` prints `no problems`; and `engine test` on each sample passes every test case, with the same state digests as before your change, since the context changes no value in the store.

## Out of scope

- The summary per session, session records, and the opening turn's card of the last record (phase 4, under the change above); keep or fade decided in a closing turn (phase 4: this brief reads `fade`, nothing sets it but the ruleset's own actions and `engine.set_value`).
- Corrections and narration flags in the fresh part (phases 3 and 4), and turn numbers in the context.
- The narrator's call and the brief (phase 3).
- The second cache point (BRIEF-S6-07), and any change to the model interface or its backends.
- Search by meaning (deferred to stage 7).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The first call's request of the coterie's test case `scenes/tests/coterie.toml`, system text and messages, as your build sends it, and its size in bytes against the same call on `main` before your change.
4. Each expectation you changed under choice 12, with the old and the new figure.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
