Revision: 2

# BRIEF-S6-03: `engine.create` in scripts

## Goal

Let an action's Lua script make a new entity with `engine.create(kind, name, values)`. The call becomes the store's `create` operation, checked like every other: a refused `create` fails the run as a script error, and nothing the run did is applied. A made entity can be read and changed by the rest of the same run, and the `create` is among the operations the run returns, for the session to log and report.

## Where this brief sits

Phase 1 of stage six. It starts once BRIEF-S6-01 (the store: `create`, size limits and the new schema keys) is merged, and runs in parallel with BRIEF-S6-02 (save format 3), which touches none of your files. Once both are merged, BRIEF-S6-04 makes the session log the `create` your runs return and tell front-ends of it, and gives the Storyteller a built-in tool of the same name.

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

From design section 6, "Scripting":

> Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.
>
> **Every run is a fresh start** (from stage five, D-028). A **Lua state** is the whole world one Lua interpreter holds: its global variables, its libraries and its memory. For every run of a script (every applied call to an action), the engine opens a new state, sets up the sandbox in it, runs the script's top level and then its `run` function, and closes the state when the run ends, however it ends. Checking a script without running an action, as `validate` does, also uses a state of its own. Nothing a run does can reach the next, so a resumed session and an uninterrupted one cannot differ through anything a script left behind, and a test case gives the same result whatever ran before it. The cost is opening the sandbox and compiling the script on every run. Stage five's build measured it at 46 to 70 microseconds a run, about 0.1% of the 50 ms a turn may take (section 3).
>
> **Making entities, from stage six** (D-075). A script can make a new entity with `engine.create(kind, name, values)`: `kind` is a kind the schema declares, `name` the second half of its ID, and `values` a table of its values. The engine turns the call into a `create` operation and checks it like any other (section 8): a name already taken, a kind the schema does not declare, or a value that breaks the schema fails the run as a script error, and nothing the run did is applied. This is the route for kinds whose values a rule decides, such as a boon whose grade a script works out; the Storyteller's own route is a built-in tool of the same name (section 10). Every script can call it, whether or not the kind allows the Storyteller to make entities directly.

> **What a fresh state guarantees** (D-028). Two rules that stages one to four left to authors are guarantees from stage five: whatever a run writes to a global or to a top-level local, it is gone before the next run; and whatever a run changes in a library table (`string`, `table`, `math`, `utf8`) or in the strings' metatable (`getmetatable("")`), the next run starts from the libraries as the sandbox sets them up. `engine` stays read-only within a run. A script that relied on keeping something between runs, against the earlier rule, now sees it start afresh each time.
>
> **Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.
>
> - A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
> - A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.
>
> **Limits the sandbox enforces** (Kale, 2026-11-24). An `engine.roll` tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls; past either, the run fails as a script error. Metatables are sealed: `setmetatable` installs a private copy of the fields Lua reads from a metatable (its event names, such as `__index` and `__add`, and `__name`, `__tostring`, `__pairs` and `__metatable`), while `getmetatable` still returns what Lua would: the script's own table, or its `__metatable` field. So everything in a metatable is fixed when `setmetatable` runs, apart from the tables it points to. A metatable with `__gc` or `__mode` is refused, so scripts have neither finalizers nor weak tables.
>
> **Known gap.** The instruction limit counts Lua instructions only, not time spent inside the string library, so a backtracking pattern over a long string can run for minutes (Kale, 2026-11-23). It is accepted for stage one.

> **V5 check, from stage six.** A boon owed in play is made by an action whose script works out its grade from what was done and calls `engine.create("promise", …)` with the words spoken. The Rouse Check on waking is the opening action's script, which rolls a die and raises Hunger on a failure; the closing action's script can advance the night and run the takings at the character's bar. None of this is in the engine.

> **Opposite check, from stage six.** A d20 pack's closing action can heal everyone a long rest's worth and advance its own calendar, and an action that summons a creature makes it with `engine.create`. The same two routes and the same no-model actions serve both systems through data alone.

From design section 8, "Game state":

> **A fifth operation, from stage six: `create`** (D-075). `create` makes a new entity of a kind the schema declares. It gives the kind, a name and some values; the new entity's ID is `<kind>.<name>`, the same form as an authored entity's (D-005), and the name follows section 7's rule for file names (lower-case letters, digits and underscores). Every value given is checked against the kind's schema, and a value not given takes its schema default, as an authored entity's does. The engine refuses a `create` whose kind is not declared, whose ID is already used by a file of the experience or by an entity made earlier in the save, or whose values do not fit. A made entity is logged, saved and replayed like any other change, takes its values' audiences from its kind's schema as an authored entity does (section 17), and from then on is an entity like any other. There are two routes to `create`: a script's `engine.create` (section 6), for kinds whose values a rule decides, and the Storyteller's built-in tool `engine.create` (section 10), offered only for kinds whose schema allows it. Nothing deletes an entity: one that leaves the story is marked by its own values, such as being marked to fade (below). The one exception is a rewrite of the latest turn, which removes what that turn made (section 16).

> **Size limits, from stage six** (D-091, item 5). A schema may give a text value a `max_length`, in characters, and a list a `max_items`. The store refuses an operation that would pass either limit, with the reason, as it refuses an integer past its `max`, so the Storyteller must tidy a value rather than let it grow without end.

### Choices already made for this brief

These were settled with the design (its report's items 9 to 11) or are fixed here so that the later briefs can rely on them. They are not yours to change:

1. **Any script may make any declared kind.** `creatable` in a schema governs only the Storyteller's own tool (BRIEF-S6-04); a script may make an entity of any kind its schema declares.
2. **The call.** `engine.create(kind, name, values)`: `kind` and `name` are strings and `values` is a table whose keys are value names, each converted by its declaration exactly as `engine.set` converts its third argument (an integer, a boolean, a string for text or for a reference, and a sequence table for a list). `values` is required; an empty table gives every value its default. It returns the new entity's ID, `<kind>.<name>`, as a string.
3. **Refusals fail the run.** Anything the store refuses (the reasons of BRIEF-S6-01's `make_create` and `apply`, quoted below) fails the run as a script error with that reason, behind the script's `path:line: `, as a refused `engine.set` does now, and nothing the run did is applied. So do the mistakes only Lua can make: a `kind` or `name` that is not a string, a `values` that is not a table, a key that is not a string, and a value Lua cannot convert.
4. **Made, then used.** Once `engine.create` returns, the rest of the run can read the new entity with `engine.get` and change it with `engine.set`, `engine.adjust`, `engine.add` and `engine.remove`, and refer to it in other values. Its `create` comes before those operations in `ActionOutcome::ops`, in the order they happened.
5. **Order of conversion.** The kind is checked first, since the values are converted by its declarations: an undeclared kind is refused before `values` is read. Then the values are converted, in key order (byte order), and the first that cannot be converted is the reason given. Then the store's `make_create` and `apply` check the rest.

## What is there now

- `include/engine/script_host.hpp`: `ScriptHost::run(script, args, store, dice)` runs one action's script in a fresh Lua state of its own (stage five) and returns an `ActionOutcome`: `ok`, `error` (with `path:line: ` in front when Lua reports a line), `result_json`, `ops` (the operations applied and committed, in order) and `rolls`. A failed run rolls back everything it did to the store; its dice stay drawn.
- `src/script/engine_lib.cpp` installs the read-only `engine` table: `get`, `set`, `adjust`, `add`, `remove` and `roll`. Each engine function calls `enter` (refusing a call outside a run, or one made while another engine function runs), does its C++ work inside `guarded` (which turns a reason or an exception into `h.message`), and on failure calls `raise`, which raises the message as a Lua error with the script's `path:line: ` in front. `apply_op` builds an `Op`, converts argument 3 by the value's declaration in `convert_arg` (whose `switch` on `op.type` warns, since BRIEF-S6-01, that `Create` is not handled), and calls `Store::apply`.
- `src/script/lua_values.cpp` converts between Lua and `Value`: `to_value` (a whole value by its declaration), `to_element` (one list element), `push_value`.
- BRIEF-S6-01 gave the store `OpType::Create`, two members at the end of `Op` (`kind`, and `values`, every value the entity starts with), and `Store::make_create(kind, name, given, out)`, which fills defaults and returns a reason or "". `apply` refuses a `create` with `<id>: <reason>`, one of: `no schema declares kind '<kind>'`; `names must use lower-case letters, digits and underscores, starting with a letter: '<name>'`; `'<id>' is already taken`; `'<value>' is not a value of kind '<kind>'`; `missing value '<value>'`; or `<value>: <reason>` for a value that breaks its declaration, size limits included (`the text is <n> characters long, above the maximum <m>`, `the list has <n> items, above the maximum <m>`). It also made the store refuse taking an entity out of a list named by `seen_through`.
- `tests/game/fixtures/made` (BRIEF-S6-01) holds `action.swear`, whose script calls `engine.create("promise", name, { words = words, owed_to = to, witnesses = { by } })`, and the kinds `person` (`creatable`) and `promise` (not `creatable`; `words` has `max_length = 120` and `witnesses` `max_items = 2`).

## Interfaces you must honour

In Lua, inside an action's `run`:

```lua
local id = engine.create("promise", "ferry_debt", {
  words = "I will bring you the ferryman's ledger by the next new moon.",
  owed_to = "character.marcus",
  witnesses = { "character.wren" },
})
-- id == "promise.ferry_debt"; engine.get(id, "faded") == false (its default)
```

The errors that fail the run, each behind `path:line: ` as for any engine function:

| Error | When |
|---|---|
| `bad argument #1 to 'create' (string expected, got <type>)`, and the same for `#2`; `bad argument #3 to 'create' (table expected, got <type>)` | Lua's own wording, from `luaL_checklstring` and `luaL_checktype` |
| `<kind>.<name>: no schema declares kind '<kind>'` | the kind is not declared (checked before `values` is read) |
| `<kind>.<name>: the values table's keys must be value names; got <type>` | a key that is not a string |
| `<kind>.<name>: <value>: <reason>` | a value that cannot be converted, `<reason>` worded as `engine.set` words it for that declaration, or a value the kind does not declare (`'<value>' is not a value of kind '<kind>'`, without the `<value>: ` in front) |
| `<the store's reason>` | anything `make_create` or `apply` refuses |
| `engine.create cannot be called while another engine function runs`, `engine.create can only be called while an action runs` | as for the other engine functions |

The new ID is returned as a Lua string. `ActionOutcome::ops` holds the `Create` with every value filled in, exactly as `make_create` built it.

## What to build

1. `engine.create` in `src/script/engine_lib.cpp`, added to the read-only `engine` table, with `convert_arg`'s `switch` handling `Create` (it is never reached through `apply_op`; say so in the code) so that the build is clean again.
2. Any conversion it needs in `src/script/lua_values.cpp`.
3. The tests below.

## Tests

Label `script`, each its own test executable in `tests/script/`, using the fixture's game (copy `tests/game/fixtures/made` to `tests/script/fixtures/made` byte for byte, or build an equal schema in memory; say which):

1. **`script_create`**: a script that makes a `promise` with every kind of value returns its ID and `ok`; the outcome's `ops` hold the `Create`, defaults filled in, then a later `set` of the new entity's `faded` in the same run, in that order; the store holds the entity after the run; a script that makes a `person` (a `creatable` kind) and one that makes a `promise` (not `creatable`) both succeed.
2. **`script_create_refused`**: each error in the table above fails the run with its exact text behind `path:line: `; a `words` of 121 characters and three `witnesses` are refused by the size limits; a name already used by a file (`character.wren`) and one made earlier in the same run are refused; after each failed run the store is as it was before the run, an entity made earlier in that run included, and the rolls made before the failure are still in the outcome.
3. **`script_create_fresh`**: as stage five's fresh-state tests do, a run that makes an entity leaves nothing behind in Lua for the next run; two runs that make entities of the same name, the second refused, give the same outcome on a second identical store.

Every existing test must pass unchanged.

## Files you may create or change

`include/engine/script_host.hpp` (only if you need to; say why), and everything under `src/script/` and `tests/script/`. Nothing else: not the store, the save or the session.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L script --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/game/fixtures/made
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly three more tests than when BRIEF-S6-01 was merged (five more once BRIEF-S6-02 is merged too); `validate` prints `no problems`; and `engine test` on each sample prints exactly what it printed before your change. The cost of one script run, which stage five measured at 46 to 70 microseconds, should not change for a script that makes nothing: report the figure `script_run_cost` prints before and after your change.

## Out of scope

- The Storyteller's built-in tool `engine.create`, logging a run's `create` to the save, and telling front-ends of it (BRIEF-S6-04 and BRIEF-S6-05).
- Opening and closing actions, which phase 4 runs with no model call: they are ordinary actions, and need nothing from you.
- Deleting an entity from a script, in any way.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on, with `script_run_cost`'s figures before and after.
3. Whether you copied the fixture or built the schema in memory.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
