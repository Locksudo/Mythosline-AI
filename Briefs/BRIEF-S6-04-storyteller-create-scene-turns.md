Revision: 2

# BRIEF-S6-04: The Storyteller's `engine.create`, the current scene and turn numbers

## Goal

Make the session use what phase 1's first three briefs built, and number its turns:

1. offer the Storyteller a built-in tool, `engine.create`, that makes an entity of a kind whose schema allows it, checked like every other call;
2. log every `create`, whether a script or the tool made it, as a line of the save, replay it when a save is continued, and tell the turn's listener of it;
3. read the current scene from the store at the start of each turn, where `experience.toml` names the value that holds it;
4. give every turn a number, counting from 1 across the whole save, kept in the save and reported by the session.

## Where this brief sits

Phase 1 of stage six. It starts once BRIEF-S6-02 (save format 3) and BRIEF-S6-03 (`engine.create` in scripts) are both merged, and runs alone. BRIEF-S6-05 then carries what you build to front-ends through protocol 3, so the listener member and the session functions you add are its interface.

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

From design section 8, "Game state":

> **A fifth operation, from stage six: `create`** (D-075). `create` makes a new entity of a kind the schema declares. It gives the kind, a name and some values; the new entity's ID is `<kind>.<name>`, the same form as an authored entity's (D-005), and the name follows section 7's rule for file names (lower-case letters, digits and underscores). Every value given is checked against the kind's schema, and a value not given takes its schema default, as an authored entity's does. The engine refuses a `create` whose kind is not declared, whose ID is already used by a file of the experience or by an entity made earlier in the save, or whose values do not fit. A made entity is logged, saved and replayed like any other change, takes its values' audiences from its kind's schema as an authored entity does (section 17), and from then on is an entity like any other. There are two routes to `create`: a script's `engine.create` (section 6), for kinds whose values a rule decides, and the Storyteller's built-in tool `engine.create` (section 10), offered only for kinds whose schema allows it. Nothing deletes an entity: one that leaves the story is marked by its own values, such as being marked to fade (below). The one exception is a rewrite of the latest turn, which removes what that turn made (section 16).

> **The current scene, from stage six** (D-076). The scene being played is a reference value in the store, on an entity the experience provides, which `experience.toml` names (section 7). The pack changes it through an action, or lets the Storyteller set it directly where the schema marks the value as the Storyteller's to write. The engine reads it at the start of each turn. An experience that names no such value keeps the scene it starts on.

From design section 7, "Experience layout and references":

> **What `experience.toml` names, from stage six.** Besides its name, `start`, `players`, `storyteller`, `[budget]` and `[owners]`, an experience may name:
>
> ```toml
> # experience.toml (illustrative only: stage six's keys)
> start = "scene.session_zero"
> scene = { of = "chronicle.main", value = "scene" }   # where the current scene is kept (D-076)
> narrator = """
> Write in the second person and the present tense …
> """                                                  # the table's style, for the narrator (D-081)
>
> [session]                    # opening and closing turns (D-083), and session records (D-078)
> opening = "action.wake"      # run with no model when a session opens
> closing = "action.dawn"      # run with no model when it closes
> record = "session_record"    # the kind of entity each session's record is made as
>
> [[status]]                   # the status block (D-085)
> label = "Hunger"
> of = "player"                # each player's own character
> value = "hunger"
>
> [[status]]
> label = "Night"
> of = "chronicle.main"
> value = "date"
> ```
>
> `scene` names the entity and the reference value that hold the current scene (section 8). An experience that names none keeps one scene for the whole save, its `start`, as before stage six. `storyteller` is the thinker's text from the experience, as it was the Storyteller's; `narrator` is new, and holds the table's style (section 10). An experience without `[session]` has no opening or closing turns and no session records, and plays as before stage six. A status line's `of` is an entity's ID, `player` for each player's own character, or `scene` for the current scene. `validate` checks every one of these keys: each named entity, value, action and kind must exist and fit (a `scene` value must be a reference; an opening or closing action must take no parameters; a record kind must allow the Storyteller to make entities).

From design section 9, "Saving and loading":

> - a **snapshot**: the whole entity store at one moment, as JSON;
> - the **operation log**: one line of JSON per operation, appended as each happens;
> - a header recording the save's format number, the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
> - from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). Both are kept as further kinds of line in the operation log (`log.jsonl`), not as separate files. A resumed session reads the summary back instead of asking the model again.
> - from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.
> - from stage six, **format 3** (D-091, item 1): the `create` operation and the entities it made, which the snapshot holds beside the authored ones (section 8); each turn's number (section 16); each turn's brief and the thinker's own text, seen by the Storyteller only (section 10, D-081); the opening and closing of each session (section 16, D-083); each correction, and each narration flag as a candidate correction (sections 16 and 17, D-082, D-084); and a line marking a turn as replaced by a rewrite (D-090). Each is a further kind of line in the operation log. The running summary covers the current session only, and a session record is an entity like any other (section 14, D-078). The header still records the scene the save started on; the scene being played is the value in the store that `experience.toml` names, when it names one (section 8, D-076).

From design section 10, "What the engine decides and what the model decides" (the thinker named here is, until phase 3 splits the turn, the Storyteller as it is now):

> Besides the ruleset's actions, the engine offers the thinker tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes; from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17); and from stage six three more. `engine.create` makes an entity of a kind whose schema allows it (section 8, D-075), taking `kind`, `name` and `values`. `engine.look` returns cards and changes nothing (section 14, D-077). `engine.narrate` hands over the brief and ends the thinker's part of the turn (D-081). Each is checked like any other call, and a rejected call counts towards the retry limit, except a look-up, which changes nothing (D-091, item 3).

From design section 11, "The model interface":

> A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. `ModelBackend` does not change in stage six, and `Request` changes in one way: a tool's definition may carry the JSON schema of its whole input, which `engine.create`'s values and `engine.look`'s choice of `id` or `words` need, since a list of parameters can describe neither (D-099). A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is.

From design section 15, "The front-end API":

> **Turn numbers, from stage six.** Every turn has a number, counting from 1 across the whole save: the turns that play players' lines, and the opening and closing turns. `opening`, `turn_start`, `turn_replaced`, `closing` and `turn_end` carry it, and `ready` carries the latest, so that a front-end can name a turn in a `correct`.

### The tool's input schema

Section 11, as amended (decision D-099), lets a tool's definition carry the JSON schema of its whole input. `engine.create`'s `values` is a JSON object whose keys are value names, and a tool's parameters (`ToolDef::params`, a list of `ValueDecl`) cannot describe an object: a `ValueDecl` is an integer, a boolean, a text, a reference or a list. So this brief adds one member at the end of `ToolDef`: `input_schema`, the JSON schema of the tool's whole input, used in place of `params` when it is not empty. Nothing else in `Request` or `ModelBackend` changes, and JSON schema is not specific to one provider.

### Choices already made for this brief

These are fixed here so that later briefs can rely on them. They are not yours to change:

1. **When the tool is offered.** `engine.create` is offered when at least one kind in the schema is `creatable`, and placed last among the tools, after `engine.whisper`, so that the order of the existing tools is unchanged. An experience with no `creatable` kind, as both samples are today, is sent exactly the tools it is sent now.
2. **Its input.** `kind`, a text that must be one of the `creatable` kinds (listed in the schema as an `enum`, in byte order); `name`, a text; and `values`, an object whose keys are value names. All three are required, and `values` may be `{}`. Its description says what it does and lists each `creatable` kind with its values, each as `engine.set_value`'s description lists a writable value (`<kind>.<value> (<what it holds>)`), and says that a value left out takes its default.
3. **How values are read.** Each value is converted by its declaration as `engine.set_value` reads `to`: an integer as a JSON integer or a string of digits, a boolean as a JSON boolean or the string `true` or `false`, a text or a reference as a string; and, unlike `to`, a list as a JSON array whose elements are converted by the list's declared item kind, as an action's list parameter is. Any value the kind declares may be given, whether or not the Storyteller may write it later with `engine.set_value`.
4. **Refusals.** A refused call is answered with the existing rejection result, `{"ok":false,"error":"<reason>"}`, and counts towards the retry limit like any rejected call. Nothing is logged and nothing is told to the listener. The reasons are in "Interfaces you must honour".
5. **The result.** An accepted call is answered `{"ok":true,"id":"<kind>.<name>"}`, logged as one `create` line, and told to the listener's new member `on_create`.
6. **`on_create`.** `TurnListener` gains, at its end, `on_create`, called with the `create` operation, every value filled in, once for each entity made: by the tool, and by an action's script, in the order of the script's operations. `on_operation` is never called for a `create`. A script's later operations on the entity it made are told through `on_operation`, as now.
7. **The current scene.** Where `Game::scene` is set, the scene a turn is played in is the entity its value names, read when the turn starts, before any summary call. If the value does not name an entity of kind `scene` (a reference may name any entity), the turn is played in the scene before it, and nothing else happens. `Session::scene()` returns the scene the store names now, read again when a session is made or continued and at the end of every turn, with the same fall-back. Where `Game::scene` is not set, the session keeps the scene it started on, as now.
8. **A start scene given as an option.** `SessionOptions::start_scene` (a test case's `start`) still chooses the scene a new session starts on. Where `Game::scene` is set and the option names a scene other than the value's, the session applies a `set` of that value to the option's scene, as an ordinary logged operation, before the first turn: it is the first line of the save's log, and the listener is not told of it, since no turn is being played. The header's `start_scene` records the scene the session starts on, as now.
9. **Turn numbers.** Each call of `play_turn` plays one turn, numbered one more than the latest turn played in the save (the first is 1), whatever comes of it. The number is written on the turn's `player` line as `"turn":<n>`, straight after `"t"`, and reported in `TurnResult::turn`. `Session::latest_turn()` returns the latest turn's number, 0 before the first. In format 3 the field is required on every `player` line, and a save whose `player` lines are not numbered 1, 2, 3 and so on in order is refused when it is continued. Phase 4 will give its opening and closing turns numbers from the same count.
10. **The model's view.** The context sent to the model does not show turn numbers yet; phase 2 and phase 4 decide where they appear.

## What is there now

- `src/session/session.cpp` holds `Session`: the constructor, `resume` (which inserts the snapshot's entities, replays the log's `op` and `roll` lines written after the snapshot, then reads every `player`, `narration`, `whisper`, `summary` and `usage` line to rebuild the transcript, the summary and the tokens used) and `play_turn`. `scene_` is set once, from `SessionOptions::start_scene` or `Game::start_scene` (checked by `is_scene`: an entity of kind `scene`), and on resume from the header's `start_scene`. `last_prefix_bytes` is worked out on resume by replaying the logged operations from `initial_store(game)` up to the last `player` line and building that turn's opening block from them.
- `handle_call` answers one tool call: `engine.set_value` (when offered), `engine.whisper` (when offered), or an action, whose script's operations it logs and then tells the listener of through `tell_applied`. `tell_applied` replays each of the outcome's operations on a copy of the store taken before the run and calls `on_operation(op, value_after(before, op))`; `value_after` throws if the value is not there, which is why a `create` must not reach it.
- `src/session/tool_calls.cpp` reads a call's arguments (`read_action_args`, `read_set_value`, `read_whisper`) and writes results (`rejection_json`, `outcome_json`, `set_value_json`, `whisper_json`). Its reasons are worded `the arguments are not a JSON object`, `missing parameter '<name>'`, `unknown parameter '<name>'`, `parameter '<name>': <reason>`, `parameter 'entity': unknown reference '<id>'`, `'<name>' cannot be set by the Storyteller` and `expected an integer` (and the same for each kind).
- `src/session/prompt.cpp` builds the system text, the opening block (`## Current scene: <id>` and its values first) and the tools (`tool_defs`: the actions in ID order, then `engine.set_value` when any value is writable, then `engine.whisper` in group play). `estimate(const std::vector<ToolDef>&)` counts 50 tokens per tool plus its name and description.
- `include/engine/model.hpp` declares `ToolDef { name, description, params }`, where every parameter is required. `src/model/anthropic_json.cpp`'s `tool_json` turns a `ToolDef` into the API's tool, with an `input_schema` built from `params` (`type`, `properties`, `required`, and `additionalProperties: false`). The scripted backend does not look at tools.
- BRIEF-S6-01 gave the store `OpType::Create` and `Store::make_create(kind, name, given, out)`, whose refusals read `<id>: <reason>`: `no schema declares kind '<kind>'`; `names must use lower-case letters, digits and underscores, starting with a letter: '<name>'`; `'<id>' is already taken`; `'<value>' is not a value of kind '<kind>'`; `missing value '<value>'` (a value with no default that was not given); and `<value>: <reason>` for a value that breaks its declaration or a size limit. It gave `KindSchema` `creatable` and `order`, and `Game` `scene` (`std::optional<SceneValue>`, with `of` and `value`). Its fixture `tests/game/fixtures/made` is the coterie with the kinds `chronicle` (the entity `chronicle.main`, whose `scene` value is the current scene and `storyteller = true`), `person` (`creatable`; `epithet` has no default, so it must be given), `promise` (not `creatable`) and the actions `swear` (whose script makes a promise) and `move` (which sets `chronicle.main`'s `scene`).
- BRIEF-S6-02 made the save format 3 and gave it the `create` line, for example `{"t":"op","op":"create","entity":"person.ilse","kind":"person","values":{"attitude":0,"epithet":"the ferryman's widow","notes":"","pronoun":"she","voice":"slow and dry"}}`. A `player` line is still `{"t":"player","player":"<id>","text":"<line>"}`.
- BRIEF-S6-03 gave scripts `engine.create`; its `create` comes first among a run's operations in `ActionOutcome::ops`, before later operations on the entity it made.

## Interfaces you must honour

### `include/engine/model.hpp`

```cpp
struct ToolDef {
    std::string name;                 // engine tool name, as in ToolCall::name
    std::string description;
    std::vector<ValueDecl> params;    // every parameter is required
    std::string input_schema;         // when not empty: the JSON schema of the whole input, a JSON
                                      // object, used in place of `params` (which is then empty)
};
```

The Anthropic backend sends a non-empty `input_schema` as the tool's `input_schema` exactly as given (parsed and written back by the JSON library, so its bytes may be re-ordered as the library orders keys), and builds it from `params` otherwise, as now. A `ToolDef` with both `params` and `input_schema` set is a bug, and the backend throws `ModelError` naming the tool.

### `engine.create`'s schema

```json
{"type":"object",
 "properties":{"kind":{"type":"string","enum":["person"]},
               "name":{"type":"string"},
               "values":{"type":"object"}},
 "required":["kind","name","values"],
 "additionalProperties":false}
```

with the `enum` listing every `creatable` kind in byte order.

### Its reasons for refusing

| Reason | When |
|---|---|
| `the arguments are not a JSON object`, `missing parameter '<name>'`, `unknown parameter '<name>'` | as for every built-in tool, checked over `kind`, `name` and `values` in that order |
| `parameter 'kind': expected a text`, `parameter 'name': expected a text`, `parameter 'values': expected an object` | a parameter of the wrong JSON type |
| `kind '<kind>' cannot be made with engine.create` | a declared kind that is not `creatable` |
| `<kind>.<name>: <value>: <reason>` | a value that cannot be converted by its declaration, `<reason>` worded as the existing conversion words it (`expected an integer`, `element 2: expected a reference`, `the integer … does not fit in 64 bits`) |
| `<kind>.<name>: '<value>' is not a value of kind '<kind>'` | a key the kind does not declare, as the store words it |
| the store's reasons, as `make_create` and `apply` give them | anything else, an undeclared kind included |

The values are converted in key order (byte order), and the first that fails is the reason given.

### `include/engine/session.hpp`

At the end of `TurnListener`:

```cpp
    // An entity was made, by engine.create or by an action's script: `op` is the create operation,
    // every value filled in. Called after it is logged; on_operation is never called for a create.
    std::function<void(const Op& op)> on_create;
```

At the end of `TurnResult`: `int turn = 0;  // this turn's number, from 1 across the save`.

`Session` gains `int latest_turn() const;` (the latest turn's number, 0 before the first), and `scene()` keeps its signature with choice 7's meaning.

### `include/engine/save.hpp` and the `player` line

`LogRecord` gains, at its end, `int turn = 0;  // Player: the turn's number, from 1`. The writer writes it on a `player` line straight after `"t"`:

```
{"t":"player","turn":3,"player":"character.wren","text":"I wait in the alley and watch the door."}
```

The reader requires it on a `player` line, a whole number of at least 1, and refuses a line without it with the reader's existing wording for a missing or wrong field. `resume` refuses a save whose `player` lines are not numbered in order from 1 with `the save does not replay: log line <n>: turn <m> follows turn <k>` (or `turn <m> comes first` for a first line that is not turn 1).

## What to build

1. `ToolDef::input_schema` in `include/engine/model.hpp`, and its use in `src/model/anthropic_json.cpp`'s `tool_json`.
2. In `src/session/`: `engine.create` among the built-in tools (its definition in `prompt.cpp`'s `tool_defs`, its reading in `tool_calls.cpp`, its handling in `session.cpp`'s `handle_call`), with `estimate` counting a tool's `input_schema` as text, as it counts its description; `on_create`, called for the tool and, in `tell_applied`, for each `create` of a script's outcome, in place of `on_operation`; the current scene of choices 7 and 8, on a new session, on resume (the `last_prefix_bytes` replay reads the scene the last turn was played in from the store it rebuilds) and at each turn; turn numbers of choice 9.
3. In `src/save/`: the `turn` field of a `player` line.
4. The tests below, and the existing tests in `tests/session/` and `tests/save/` that compare literal `player` lines, brought up to the numbered line. No other change to an existing test.

## Tests

Copy `tests/game/fixtures/made` to `tests/session/fixtures/made` byte for byte for the session tests. Each new test is its own test executable, with its part's label:

1. **`session_create_tool`** (label `session`): with the fixture, the tools sent end with `engine.create`, whose `input_schema` is exactly the schema above with `"enum":["person"]` and whose description names `person` and each of its five values; with `examples/v5_coterie` the tools are exactly what they are on `main` before your change. A scripted turn whose call makes `person.ilse` with `epithet`, `pronoun` and `voice` given is answered `{"ok":true,"id":"person.ilse"}`; the store holds it with `attitude` 0 and `notes` empty; the save's log holds one `create` line for it, between the turn's `usage` and `narration` lines; `on_create` is called once with every value and `on_operation` not at all.
2. **`session_create_refused`** (label `session`): each reason in the table above, one scripted call each (spread over turns, so that no turn reaches the retry limit), answered with that exact reason, among them `promise` (declared, not `creatable`), `vampire` (not declared), `person.ilse` made a second time, a name with a capital letter, a missing `epithet`, a `notes` of 81 characters and a key `colour`; nothing logged and no listener member called for any; each counted in `TurnResult::rejected_calls`.
3. **`session_create_by_script`** (label `session`): a scripted call to `action.swear` makes a promise: the log holds the run's `roll` lines (if any), then its `create` line, then its later `op` lines, in the order the script ran; `on_action`, then `on_create`, then `on_operation` for each later operation, in that order.
4. **`session_create_resume`** (label `session`): a session that makes entities with both routes is saved and continued: the continued store equals the first, by state digest; a save whose snapshot was written before a `create` line (cut the snapshot back by copying an earlier one, as the existing resume tests do) replays the line; a continued session that makes the same name again is refused with `'<id>' is already taken`.
5. **`session_scene_value`** (label `session`): with the fixture, a turn whose call to `action.move` moves the scene to `scene.court` is followed by `scene()` returning `scene.court`, and the next turn's context begins `## Current scene: scene.court`; an `engine.set_value` of `chronicle.main.scene` to `character.wren` (not a scene) leaves the next turn in `scene.court` and `scene()` too; a continued save resumes in the scene its store names; a new session whose `start_scene` is `scene.court` logs one `set` of `chronicle.main.scene` as its first line, starts in `scene.court`, and continues there after a resume; with `examples/v5_coterie`, which names no `scene`, every existing scene test is unchanged.
6. **`session_turn_numbers`** (label `session`): three turns are numbered 1, 2 and 3 in `TurnResult::turn`, in `latest_turn()` and on their `player` lines; a continued save goes on from 4; a turn ended by a refusal, a failed call or a spent budget still takes its number; a save whose second `player` line says turn 3 is refused with the message above.
7. **`save_turn_field`** (label `save`): a `player` line is written with `"turn"` straight after `"t"`; one without `turn`, with `0`, with `-1`, with `1.5` and with `"1"` is each refused with the reader's wording and the line's number.
8. **`model_tool_input_schema`** (label `model`): `tool_json` sends a non-empty `input_schema` as given, builds it from `params` when empty exactly as before (the existing request tests are unchanged), and throws for a tool with both.

Every existing test must pass, changed only where it compares a literal `player` line.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**`, `tests/session/**`; `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; `include/engine/model.hpp`, `src/model/**`, `tests/model/**`. Nothing else: not the store, the scripts, the game or the command-line program, which BRIEF-S6-05 changes next.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build -L save --output-on-failure
ctest --test-dir build -L model --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/session/fixtures/made
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly eight more tests than when BRIEF-S6-03 and BRIEF-S6-02 were both merged; `validate` prints `no problems`; and `engine test` on each sample prints exactly what it printed before your change, digests included, since neither sample has a `creatable` kind or a `scene` value and turn numbers change no value in the store.

## Out of scope

- Telling front-ends of any of this: `engine serve`, protocol 3, `ready`'s `turn` and the state feed of made entities are BRIEF-S6-05's.
- Test cases (`engine test`) that make entities or check them in `[expect]`, which BRIEF-S6-05 adds with the command-line program.
- Cards, the index and the look-up, and showing made entities or turn numbers in the context (phase 2).
- The thinker and the narrator, `engine.narrate`, opening and closing turns, corrections and the second snapshot (phases 3 and 4).
- Deleting an entity, and any change to `Request` or `ModelBackend` beyond `ToolDef::input_schema`.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The `engine.create` definition your build sends for the fixture: its description and its `input_schema`, as `tool_json` writes them.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
