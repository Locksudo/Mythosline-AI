Revision: 2

# BRIEF-S6-01: The store: `create`, size limits and the new schema keys

## Goal

Give the store a fifth operation, `create`, which makes a new entity of a declared kind during play, checked against its kind's schema like everything else; give text and list values size limits that the store enforces; teach the schema files seven new keys and `experience.toml` one, with `validate` checking each; refuse an operation that would take an entity out of a list through which a player sees it; and give the rest of the engine one function that says which players may see a value once visibility can widen through such a list. Nothing in play uses any of this yet: the later briefs of phase 1 build on it.

## Where this brief sits

Phase 1 of stage six, first brief. It runs alone. Once it is merged, BRIEF-S6-02 (save format 3) writes your `create` operation to the log and BRIEF-S6-03 (`engine.create` in scripts) lets a script make one; then BRIEF-S6-04 gives the Storyteller a built-in tool for it and reads the current scene through your `scene` key, and BRIEF-S6-05 sends made entities, and values seen through a list, to the players with your visibility function. In phase 2, BRIEF-S6-06 writes cards and the index from your `index`, `pronoun`, `voice`, `fade` and `alias` keys. The fixture you build, `tests/game/fixtures/made`, is copied by later briefs, so keep to its description below exactly.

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

Design section 8, "Game state", quoted in full:

> Rests on: R-1, R-4, D-005, D-006, D-075, D-076, D-077, D-080, D-091.
>
> Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML. From stage four each declared value also has an **audience**, which says who may see it (section 17); the store itself is unchanged.
>
> State changes only through **operations**. There are four: set a value, adjust an integer by an amount, add to a list, remove from a list. The engine checks every operation against the schema and refuses any that does not fit. Each accepted operation is appended to the **operation log**, an ordered record of every change since the session began. Scripts and the model cannot change state any other way, and scripts cannot invent values the schema does not declare.
>
> **A fifth operation, from stage six: `create`** (D-075). `create` makes a new entity of a kind the schema declares. It gives the kind, a name and some values; the new entity's ID is `<kind>.<name>`, the same form as an authored entity's (D-005), and the name follows section 7's rule for file names (lower-case letters, digits and underscores). Every value given is checked against the kind's schema, and a value not given takes its schema default, as an authored entity's does. The engine refuses a `create` whose kind is not declared, whose ID is already used by a file of the experience or by an entity made earlier in the save, or whose values do not fit. A made entity is logged, saved and replayed like any other change, takes its values' audiences from its kind's schema as an authored entity does (section 17), and from then on is an entity like any other. There are two routes to `create`: a script's `engine.create` (section 6), for kinds whose values a rule decides, and the Storyteller's built-in tool `engine.create` (section 10), offered only for kinds whose schema allows it. Nothing deletes an entity: one that leaves the story is marked by its own values, such as being marked to fade (below). The one exception is a rewrite of the latest turn, which removes what that turn made (section 16).
>
> **Size limits, from stage six** (D-091, item 5). A schema may give a text value a `max_length`, in characters, and a list a `max_items`. The store refuses an operation that would pass either limit, with the reason, as it refuses an integer past its `max`, so the Storyteller must tidy a value rather than let it grow without end.
>
> **The current scene, from stage six** (D-076). The scene being played is a reference value in the store, on an entity the experience provides, which `experience.toml` names (section 7). The pack changes it through an action, or lets the Storyteller set it directly where the schema marks the value as the Storyteller's to write. The engine reads it at the start of each turn. An experience that names no such value keeps the scene it starts on.
>
> **What a schema file says about its kind, from stage six.** A schema file's top level may hold, besides `audience` (section 17), these keys, each naming the experience's own values; and a value's declaration may hold three new keys.
>
> | Key | Where | Meaning |
> |---|---|---|
> | `creatable = true` | top level | the Storyteller may make entities of this kind with `engine.create` (D-075) |
> | `index = "<value>"`, or `index = false` | top level | the text value that gives each entity's line in the index, or no index line at all, so its entities are reached by look-up only (D-077; D-091, item 2). Without the key, the line is the ID alone |
> | `pronoun = "<value>"`, `voice = "<value>"` | top level | the values the engine writes first on a card and in the brief's "Present" line (D-091, item 17) |
> | `fade = "<value>"` | top level | a boolean value that, once true, takes the entity out of the index (D-091, item 15) |
> | `seen_through = "<value>"` | top level | the name of a list value on player characters; a player whose character's list names an entity of this kind also sees its Storyteller-only values (D-080, section 17) |
> | `alias = true` | a text value, or a list of texts | the look-up also matches its words (D-091, item 3) |
> | `max_length`, `max_items` | a text value; a list | the size limits above |
>
> `validate` checks each: the value named must exist and be of the right kind (a text for `index`, `pronoun` and `voice`, a boolean for `fade`, and for `seen_through` a list of references declared on the schema of every player character's kind).
>
> The log is what the rest of the design leans on: a save is a snapshot plus the log, a replay is the log, and a change proposed by the model is a list of operations to check.
>
> A schema fragment (illustrative only):
>
> ```toml
> # rules/schema/character.toml
> [values.hunger]
> kind = "integer"
> min = 0
> max = 5
>
> [values.health_superficial]
> kind = "integer"
> min = 0
> ```
>
> **V5 check.** A Health or Willpower tracker takes two kinds of damage. It is three integers (size, superficial, aggravated), with a script rule for what happens when the tracker is full. Hunger, a resource that rises and falls in play, is one integer from 0 to 5. The engine has no "tracker" type and needs none. From stage six, a Kindred the player meets and names in play becomes a character entity made with `engine.create`, its pronoun, clan and attitude checked like an authored character's; a boon owed is a promise entity, made by an action's script, in the words spoken; the in-game night is a value on the chronicle entity, and so are the promises, secret clocks and rumours the pack declares as kinds of its own, not engine types (D-091, item 6); and a character's notes on another, capped by `max_length`, cannot grow without end.
>
> **Opposite check.** A d20 character is hit points, ability scores and a list of conditions in the same store, declared by a different schema. No engine change is needed. A d20 game makes a new innkeeper or a summoned monster through the same `create`, its hit points checked against the monster schema, and an engine calendar would suit V5's nights but not a d20 game's invented calendar, which is why clocks are pack data (D-091, item 6). Nothing in the fifth operation or the new schema keys names a rules system.

From design section 7, "Experience layout and references":

> **IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.

> **Entities made in play live in the save** (from stage six, D-075). The experience's files hold what was authored; an entity made during play (section 8) is held in the save, never written back into the files. Writing a played world back into files is deferred to stage 7 (D-089). So the same experience can carry many chronicles, each with its own made world.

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

Only `scene` is yours among those keys. `narrator`, `[session]` and `[[status]]` are built in later phases; until then they stay unknown keys, as they are now.

From design section 17, "Visibility and secrets":

> **Audience.** The **audience** of a value or an action is who may see it. There are three:
>
> - `everyone`: every player;
> - `owner`: the player who owns it, and no other player;
> - `storyteller`: no player at all.
>
> The Storyteller (the model) sees everything, whatever the audience. Solo play follows the same rules: the one player sees what everyone sees and what they own.
>
> **Values.** Each value declared in a schema (section 8) may name its audience. A schema file may also set, at its top level, the audience of every value of its kind that names none: this is the ruleset's default for that kind. A value whose declaration and schema file both name none is seen by everyone.
>
> ```toml
> # rules/schema/character.toml (illustrative only)
> audience = "everyone"     # the default for a character's values
>
> [values.clan]
> kind = "text"
> audience = "owner"        # only the character's own player sees it
>
> [values.attitude]
> kind = "integer"
> min = -3
> max = 3
> storyteller = true        # the Storyteller may set it directly (section 10)
> audience = "storyteller"  # and no player sees it
> ```
>
> `audience = "storyteller"` says who may see a value; `storyteller = true` says that the Storyteller may set it directly (section 10). The two are independent.
>
> The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it. From stage six an entity made in play takes its values' audiences from its kind's schema, exactly as an authored entity does (section 8).

> **Widened by a list, from stage six** (D-080). An audience is part of the experience's data and does not change during a session (D-014). Until stage six a secret a player learned in play reached them only in a whisper: a ruleset could record the learning as the fact's ID added to their character's list of known facts, but the fact's text stayed with its own audience, so the player's sheet never showed what they had learned. From stage six a kind's schema may name, with `seen_through` (section 8), a list value on the player characters: a player whose character's list names an entity of that kind also sees that entity's Storyteller-only values. When an operation adds the entity to the list, the engine sends that player a `change` for each value now visible to them. Visibility stays in data that `validate` checks; no script decides it, and no rule but membership of a list.
>
> What a player has seen stays seen: the engine refuses an operation that would take an entity out of a list named by `seen_through`, with the reason, so visibility through a list only widens. A ruleset that wants a character to forget records it in another value, such as a list of memories taken, which the Storyteller narrates by; the player, like a player at a real table, still remembers what their character no longer does.

From design section 6, "Scripting", the route BRIEF-S6-03 builds on your operation:

> **Making entities, from stage six** (D-075). A script can make a new entity with `engine.create(kind, name, values)`: `kind` is a kind the schema declares, `name` the second half of its ID, and `values` a table of its values. The engine turns the call into a `create` operation and checks it like any other (section 8): a name already taken, a kind the schema does not declare, or a value that breaks the schema fails the run as a script error, and nothing the run did is applied. This is the route for kinds whose values a rule decides, such as a boon whose grade a script works out; the Storyteller's own route is a built-in tool of the same name (section 10). Every script can call it, whether or not the kind allows the Storyteller to make entities directly.

### Choices already made for this brief

These were settled with the design (its report's items 4, 5, 7, 9 to 13) or are fixed here so that the later briefs can rely on them. They are not yours to change:

1. **The operation.** `OpType` gains `Create`, and `Op` gains two members at its end: `kind` (the new entity's kind) and `values` (a map from value name to value). For a `create`, `entity` holds the new ID, `<kind>.<name>`; `kind` its kind; `values` every value the kind declares, the ones given and the defaults filled in; `value` is empty and `arg` holds nothing. So a `create` in the log says everything the entity started with, and replaying it needs no schema defaults.
2. **Building one.** A `create` is built by one function of the store, `make_create`, which checks the kind, the name and the values given, fills in each value not given from its schema default, and returns the operation to apply. Scripts (BRIEF-S6-03) and the Storyteller's tool (BRIEF-S6-04) both use it, then `apply` the result. `apply` checks a `create` again in full, since a `create` read back from a save never went through `make_create`.
3. **What is refused, and how it reads.** A `create` is refused when its kind is not declared; when its name breaks the rule for file names (lower-case letters, digits and underscores, starting with a letter); when its ID is already in the store, whether it came from a file or was made earlier; when it gives a value its kind does not declare; when a value with no default is not given; or when a value breaks its declaration, references and size limits included. Every refusal reads `<id>: <reason>`, as the other operations' refusals read `<entity>.<value>: <reason>` (the exact reasons are under "Interfaces you must honour"). A made entity can refer to any entity already in the store, but not to itself.
4. **Size limits.** `max_length` counts characters as Unicode code points, as `lint.toml`'s rule of the same name does (design section 18); it is allowed on text values only, not on lists of texts, and must be at least 1. `max_items` is allowed on lists only and must be at least 0. Both apply to every operation, to `create`, to an authored entity's values and to a declared default: a file or default that breaks one is a problem for `validate`, at the value. Neither is allowed on an action's parameters.
5. **Seen through a list, and kept.** The store refuses an operation that would take an entity out of a list named by some kind's `seen_through`, when the entity is of that kind: a `remove` of it, or a `set` of the list that holds it fewer times than the list holds it now. This applies to the named list on any entity, a non-player character's included, since the store does not know who plays whom. (Report item 12; a rewrite in phase 4 restores a snapshot, which is not an operation.)
6. **Who sees a value.** The new function `viewers_of_value` gives the players who may see one value of one entity as the store now holds it: those its audience gives (`viewers_of`, as today), and, when its audience gives none and its entity's kind names a `seen_through` list, also each player whose character's list holds a reference to that entity, in the order of `Game::players`. A value its audience already shows to some player is not widened.
7. **The order a schema declares.** `KindSchema` gains `order`, the names of its usable values in the order its file declares them, so that later briefs can send a made entity's values in that order (report item 13).
8. **The current scene.** `experience.toml`'s `scene = { of = "<entity ID>", value = "<value name>" }` is read into `Game::scene`. `validate` checks that `of` names an entity in the experience that is not a schema or an action, that `value` names a reference value its kind declares, and that the value, as the entity's file or its default gives it, names the experience's `start`, so that the save's starting scene and the store agree from the first turn. An experience without the key keeps its `start` scene for the whole save, as before (report item 5).

## What is there now

- `include/engine/store.hpp` declares `Entity`, `OpType` (`Set`, `Adjust`, `Add`, `Remove`), `Op` (`type`, `entity`, `value`, `arg`), `check_value`, and `Store`: `insert` (used when building the starting store and when loading a snapshot; it checks kinds and values but not references), `find`, `get`, `ids` (sorted), `apply` (checks one operation fully, then applies it; inside a transaction it also records it), `begin`, `commit` (returns the operations applied since `begin`), `rollback` and `digest` (a 64-bit FNV-1a hash over `<id>.<value> = <value as displayed>` lines in ID and name order). `apply` refuses with `<entity>.<value>: <reason>`, such as `character.wren.hunger: 6 is above the maximum 5` or `unknown entity 'character.nobody'`. `check_value` checks kind, `min` and `max`, references and list elements.
- `include/engine/schema.hpp` declares `Audience`, `ValueDecl` (`name`, `kind`, `min`, `max`, `items`, `default_value`, `storyteller`, `pos`, `audience`), `KindSchema` (`kind`, `values` by name), `Schema` (`kinds` by name, `find`) and `ActionDecl`. `Schema::find` is in `src/common/schema.cpp`.
- `src/game/game.cpp`'s `Builder` reads `experience.toml` (`read_experience`: `name`, `storyteller`, `start`, `players`, `owners`, `budget`; anything else is `unknown key '<key>'`), then every schema file (`read_schema`: `audience` and `values` at the top; anything else is `unknown key '<key>'`), then actions, then entities (`read_entity`: each value read by its declaration through `game_detail::read_value`, a value with no default and not given is `missing value '<name>'`). `src/game/declarations.cpp`'s `read_decl` reads one declaration's keys (`kind`, `min`, `max`, `items`, `default`, `storyteller`, `audience`; `default`, `storyteller` and `audience` are refused for parameters; anything else is `unknown key '<key>'`). The partial build of stage five (design section 18) leaves a file with problems out and puts a note in place of a check that needed it; keep to that for every new check that needs another file.
- `src/game/audience.cpp` holds `viewers_of(game, audience, holder)`. `src/game/warnings.cpp` gives "nothing refers to this entity" to an entity no other file names; `experience.toml`'s `start` and `players` count as naming.
- The loader (not yours) gives each file its kind and ID: `chronicle/main.toml` is `chronicle.main`. Its name rule's message is `names must use lower-case letters, digits and underscores, starting with a letter: '<name>'` (`src/loader/path_rules.cpp`); the game builder has its own copy of the test, `is_plain_name` in `src/game/game.cpp`. Use the same rule and the same words for a made entity's name.
- `examples/v5_coterie` is the two-player sample: characters Wren and Ash (players) and Marcus, facts `fact.prince` and `fact.marcus_debt` whose `text` only the Storyteller sees (`rules/schema/fact.toml`: `audience = "storyteller"`), and a character's `knows`, a list of references seen by its owner, which `action.learn` adds a fact to.

## Interfaces you must honour

### `include/engine/store.hpp`

```cpp
enum class OpType { Set, Adjust, Add, Remove, Create };

struct Op {
    OpType type = OpType::Set;
    std::string entity;  // entity ID; for Create, the new entity's ID, "<kind>.<name>"
    std::string value;   // value name; empty for Create
    Value arg;           // Set: the new value; Adjust: an Integer amount; Add/Remove: one list element
    std::string kind;                     // Create only: the new entity's kind
    std::map<std::string, Value> values;  // Create only: every value it starts with, defaults filled in
    friend bool operator==(const Op&, const Op&) = default;
};

class Store {
public:
    // ... everything there now, unchanged, and:

    // Builds a Create of an entity of `kind` named `name` from the values `given` (by value name),
    // filling in every value not given from its schema default. Returns "" and fills `out`, or the
    // reason it cannot be made, as apply would refuse it. Changes nothing.
    std::string make_create(std::string_view kind, std::string_view name,
                            const std::map<std::string, Value>& given, Op& out) const;
};
```

`apply` accepts a `Create` and refuses it with one of these reasons, checked in this order (the first that applies is given):

| Reason | When |
|---|---|
| `<id>: no schema declares kind '<kind>'` | `kind` is not in the schema |
| `<id>: names must use lower-case letters, digits and underscores, starting with a letter: '<name>'` | the part of `entity` after `<kind>.` breaks the rule, or `entity` does not begin with `<kind>.` (then `<name>` is the whole of `entity`) |
| `<id>: '<id>' is already taken` | the store holds an entity with this ID |
| `<id>: '<value>' is not a value of kind '<kind>'` | `values` holds a name the kind does not declare (the first, in name order) |
| `<id>: missing value '<value>'` | the kind declares a value that `values` lacks (the first, in name order) |
| `<id>: <value>: <reason>` | a value breaks its declaration; `<reason>` is what `check_value` says (the first, in name order) |

`make_create` gives the same reasons, with `missing value` only for a value that has no default and was not given. Inside a transaction a `Create` is recorded like any other operation, and `rollback` removes the entity it made. `digest` covers made entities like any other.

`check_value` gains the size limits, after its existing checks:

| Reason | When |
|---|---|
| `the text is <n> characters long, above the maximum <m>` | a text value longer than its `max_length`, in code points |
| `the list has <n> items, above the maximum <m>` | a list value with more items than its `max_items` |

`apply`'s `Add` refuses with `<entity>.<value>: the list would have <n> items, above the maximum <m>` when adding one item would pass `max_items`. A `Remove` or `Set` that would take an entity out of a list named by its kind's `seen_through` is refused with `<entity>.<value>: '<id>' cannot be taken out of <entity>.<value>: a player who has seen it through this list keeps it`, naming the first such entity in the list's order.

### `include/engine/schema.hpp`

`ValueDecl` gains, at its end:

```cpp
    bool alias = false;                     // text values and lists of texts: the look-up matches its words
    std::optional<std::int64_t> max_length; // text values: most characters (code points), at least 1
    std::optional<std::int64_t> max_items;  // lists: most items, at least 0
```

`KindSchema` gains, at its end:

```cpp
    std::vector<std::string> order;  // its usable values' names, in the order its file declares them
    bool creatable = false;          // `creatable = true`: the Storyteller's engine.create may make it
    bool indexed = true;             // false for `index = false`: no index line at all
    std::string index;               // `index = "<value>"`: the text value giving its index line; empty: the ID alone
    std::string pronoun;             // `pronoun = "<value>"`: a text value; empty if not named
    std::string voice;               // `voice = "<value>"`: a text value; empty if not named
    std::string fade;                // `fade = "<value>"`: a boolean value; empty if not named
    std::string seen_through;        // `seen_through = "<value>"`: a list of references on player characters; empty if not named
```

A key whose value has a problem leaves its member at the default.

### `include/engine/game.hpp`

```cpp
// experience.toml's `scene`: the reference value that holds the current scene (design section 8).
struct SceneValue {
    std::string of;     // an entity's ID
    std::string value;  // the name of one of its reference values
};

struct Game {
    // ... everything there now, unchanged, and at the end:
    std::optional<SceneValue> scene;  // empty when experience.toml names none
};

// The player characters whose players may see the value `value` of `entity` as `store` now holds
// it (design section 17): viewers_of for its audience, and, when that gives none and the entity's
// kind names a `seen_through` list, each player whose character's list in `store` holds a
// reference to the entity. In the order of game.players, each once. None for an undeclared value.
std::vector<std::string> viewers_of_value(const Game& game, const Store& store, const Entity& entity,
                                          std::string_view value);
```

### What `validate` reports

Each problem is at the key or value concerned, `<file>:<line>:<column>: <message>`, as every problem is. In a schema file's top level:

| Key | Problem |
|---|---|
| `creatable` | not a boolean: `expected a boolean, got <type>` (the existing wording for a value of the wrong type) |
| `index` | `'index' must name a text value or be false` when it is neither a text nor `false`; `'index' names '<value>', which is not a value of kind '<kind>'`; `'index' names '<value>', which is <a kind>, not a text` |
| `pronoun`, `voice` | the same two forms, with the key's name |
| `fade` | the same two forms, ending `not a boolean` |
| `seen_through` | `'seen_through' names '<value>', which is not a list of references in kind '<kind>'`, once for each kind of player character whose schema does not declare it so, in kind order; a note instead when that schema file has problems |

On a value's declaration: `'alias' is only allowed for text values and lists of texts`; `'max_length' is only allowed for text values`; `'max_length' must be at least 1`; `'max_items' is only allowed for lists`; `'max_items' must be at least 0`; for an action's parameter, `'<key>' is not allowed for parameters`, as for `default` today; and a value of the wrong type with the existing `expected ...` wording. An entity's value or a default that passes a size limit gets the reason from `check_value` above, prefixed `<value>: ` as other value problems are.

In `experience.toml`'s `scene`: `'scene' must be a table with 'of' and 'value'` when it is not a table; `missing key 'of'` and `missing key 'value'`; `unknown key '<key>'` inside it; `unknown reference '<id>'` for an `of` that names nothing; `'<id>' is a schema, which cannot hold the scene` and the same for an action; `'scene' names '<value>', which is not a reference value of kind '<kind>'`; and `the current scene, <of>.<value>, must start as '<start>', the experience's start`, at `value`, when the entity's value names anything else. An entity named by `scene`'s `of` counts as named for the warning "nothing refers to this entity".

## What to build

1. The `Create` operation, `make_create`, the size limits and the refusal for lists named by `seen_through`, in `src/store/`, with `include/engine/store.hpp` as above. The store already holds the schema, so it can find each kind's `seen_through` itself.
2. The new keys of `ValueDecl` and `KindSchema`, read and checked in `src/game/declarations.cpp` and `src/game/game.cpp`, with `order` filled for every kind.
3. `experience.toml`'s `scene`, read and checked in `src/game/game.cpp`, and counted in `src/game/warnings.cpp`.
4. `viewers_of_value`, in `src/game/audience.cpp`.
5. The fixture `tests/game/fixtures/made`, below.

Adding `Create` to `OpType` makes the `switch` in `src/script/engine_lib.cpp` (`convert_arg`) warn that `Create` is not handled, and the save's writer (`src/save/format.cpp`) cannot yet write one. Both files belong to the next briefs (BRIEF-S6-03 and BRIEF-S6-02), which handle `Create`; leave them as they are, and name the warning in your report. Nothing makes a `create` in play until those briefs are merged.

### The fixture `made`

Later briefs copy this fixture byte for byte, so build it exactly so. Start from a copy of `examples/v5_coterie` with everything but its `scenes/tests/` directory (keep `README.md`, `lint.toml` and every other file as they are). Then:

1. In `experience.toml`, add the line `scene = { of = "chronicle.main", value = "scene" }` straight after the `start` line, and the line `chronicle = "setting-agent"` at the end of `[owners]`. Replace the comment at the top of the file with: `# A fixture for stage six's store (BRIEF-S6-01): the two-player sample, with a chronicle that holds the current scene, people the Storyteller can make, promises a script makes, and facts seen through a character's knows.`
2. Add `rules/schema/chronicle.toml`:

   ```toml
   # The chronicle: the current scene (experience.toml's scene) and the night.
   [values.scene]
   kind = "reference"
   storyteller = true

   [values.night]
   kind = "integer"
   min = 1
   default = 1
   ```

3. Add `chronicle/main.toml`, holding the one line `scene = "scene.elysium_gate"` under a one-line comment.
4. Add `scenes/court.toml`: `title = "The Prince's Court"`, a `description` of two sentences of your own, and `characters = []`.
5. Add `rules/schema/person.toml`:

   ```toml
   # Someone the Storyteller names in play and makes with engine.create.
   creatable = true
   index = "epithet"
   pronoun = "pronoun"
   voice = "voice"

   [values.epithet]
   kind = "text"
   alias = true

   [values.pronoun]
   kind = "text"
   default = ""

   [values.voice]
   kind = "text"
   default = ""

   [values.attitude]
   kind = "integer"
   min = -3
   max = 3
   default = 0
   storyteller = true
   audience = "storyteller"

   [values.notes]
   kind = "text"
   default = ""
   max_length = 80
   audience = "storyteller"
   ```

6. Add `rules/schema/promise.toml`:

   ```toml
   # A promise made in play, in the words spoken; made by action.swear's script, not by the Storyteller directly.
   index = "words"
   fade = "faded"

   [values.words]
   kind = "text"
   max_length = 120

   [values.owed_to]
   kind = "reference"

   [values.witnesses]
   kind = "list"
   items = "reference"
   default = []
   max_items = 2

   [values.faded]
   kind = "boolean"
   default = false
   ```

7. In `rules/schema/fact.toml`, add the line `seen_through = "knows"` after the `audience` line, with a comment above it: `# A player whose character knows a fact (knows, in character.toml) also sees its text.`
8. Add `rules/actions/swear.toml` and `swear.lua`. Parameters `by` (reference: who swears), `to` (reference: to whom), `name` (text: the promise's name) and `words` (text); audience everyone; a description in the style of the sample's other actions. The script calls `engine.create("promise", name, { words = words, owed_to = to, witnesses = { by } })` and returns `{ promise = <the new ID> }`. (`engine.create` exists in scripts only once BRIEF-S6-03 is merged; until then the script loads and checks but would fail if run, and nothing in your tests runs it.)
9. Add `rules/actions/move.toml` and `move.lua`. One parameter, `to` (reference: the scene to move to); audience everyone. The script calls `engine.set("chronicle.main", "scene", to)` and returns `{ scene = to }`.

`engine validate tests/game/fixtures/made` must print `no problems`. Warnings are allowed; list any in your report.

## Tests

Label `store` (in `tests/store/`, each its own test executable):

1. **`store_create`**: with a schema built in memory: a `create` from `make_create` applies, fills defaults, is found by `find` and `ids`, and changes `digest`; every refusal in the table above, each with its exact text, from `make_create` and from `apply` (an `Op` built by hand); a made entity referring to an entity already there is accepted and one referring to itself refused; inside a transaction, `commit` returns the `Create` and `rollback` removes the entity; a second `create` of the same ID is refused.
2. **`store_limits`**: `max_length` counted in code points (a text of 80 two-byte characters is accepted at 80 and refused at 79), on `set`, on `create` and in `check_value`; `max_items` on `set`, on `create` and on `add` (accepted up to the limit and refused one past it), and `max_items = 0`.
3. **`store_seen_through`**: with a kind whose `seen_through` names a list: a `remove` of an entity of that kind from the list is refused with the exact text, on a player character and on another entity; a `remove` of an entity of another kind from the same list is accepted; a `set` that drops it is refused and a `set` that keeps it (or adds to it) is accepted; with two copies of it in the list, a `remove` is still refused.

Label `game` (in `tests/game/`):

4. **`game_made_fixture`**: `tests/game/fixtures/made` builds with no problem; `Game::scene` holds `chronicle.main` and `scene`; `person`'s `KindSchema` has `creatable`, `index = "epithet"`, `pronoun`, `voice`, and its `order` is `epithet, pronoun, voice, attitude, notes`; `promise`'s has `fade = "faded"` and `max_items` 2 on `witnesses`; `fact`'s has `seen_through = "knows"`; `notes` has `max_length` 80; `epithet` has `alias`.
5. **`game_stage_six_keys`**: every problem in "What `validate` reports" for schema files and declarations, each at the right line and column, with experiences built in memory or small fixtures of your own; a size limit broken by an authored value and by a default; `seen_through` naming a list that one player character's kind lacks, with two kinds of player character; and the note in place of the `seen_through` problem when the player characters' schema file has a problem of its own.
6. **`game_scene_value`**: every problem in "What `validate` reports" for `scene`; an experience without it has no `Game::scene` and builds as before; the warning "nothing refers to this entity" is not given to the entity `scene` names.
7. **`game_viewers_of_value`**: on the fixture's game and its starting store: `fact.prince`'s `text` is seen by no player while neither player character's `knows` lists it; after an `add` of `fact.prince` to `character.wren`'s `knows`, by Wren alone; after Ash's too, by both, in the order of `players`; a value with audience `everyone` is unchanged by the list; a value with audience `owner` on a player character is seen by its owner alone, as before; an undeclared value by no one.

Every existing test must pass unchanged. Existing expected messages do not change.

## Files you may create or change

`include/engine/store.hpp`, `include/engine/schema.hpp`, `include/engine/game.hpp`, `src/common/schema.cpp`, and everything under `src/store/`, `tests/store/`, `src/game/` and `tests/game/`. Nothing else: not the loader, the save, the script host, the session, the command-line program, the samples or any other test.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L store --output-on-failure
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/game/fixtures/made
./build/engine validate --strict examples/v5_sample
./build/engine validate --strict examples/v5_coterie
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly seven more tests than before your change (217 in a normal build on Linux, 218 on Windows). `validate` prints `no problems` for the fixture and for both samples, which still pass `--strict` with no warning; and `engine test` on each sample prints exactly what it printed before your change, digests included (`tests/acceptance/expected_test_output.txt` and `tests/acceptance/expected_coterie_test_output.txt`).

## Out of scope

- Writing a `create` to the save (BRIEF-S6-02), `engine.create` in scripts (BRIEF-S6-03), the Storyteller's tool, reading the current scene in play and turn numbers (BRIEF-S6-04), and anything sent to front-ends (BRIEF-S6-05).
- Using `index`, `pronoun`, `voice`, `fade` and `alias` for anything but checking them: cards, the index and the look-up are BRIEF-S6-06's.
- `narrator`, `[session]` and `[[status]]` in `experience.toml`, which later phases add.
- Deleting an entity in any way, and any rule of visibility other than membership of a `seen_through` list.
- Changing the samples: neither gains any of the new keys in this phase.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The warnings, if any, that `validate` gives on the fixture.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
