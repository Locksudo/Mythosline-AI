Revision: 2

# BRIEF-S6-05: Protocol 3 opened in `engine serve`

## Goal

Carry phase 1 of stage six to front-ends and to test cases:

1. `engine serve` speaks protocol 3: `ready` says so and carries the latest turn's number, and `turn_start` and `turn_end` carry the turn's number;
2. an entity made in play reaches each player as one `change` for each of its values that player may see, and the state feed (`state` and `change`) widens through a `seen_through` list, so that a player whose character's list gains an entity is sent the values they can now see;
3. test cases can expect values of entities made in play;
4. a fixture of test cases shows phase 1 working end to end through `engine test` and `engine serve --scripted`, and a format-2 save is refused through the command line.

When this brief is merged, phase 1 of stage six is done.

## Where this brief sits

Phase 1 of stage six, its last brief. It starts once BRIEF-S6-04 (the Storyteller's `engine.create`, the current scene and turn numbers) is merged, and runs alone. The front-ends, `engine-client` and `engine-relay`, ignore what they do not know, so they play protocol 3 unchanged; phase 4 teaches them its new messages. Phase 2's two briefs start once this one is merged.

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

From design section 15, "The front-end API":

> **Messages from the engine.** Each message but `error` also has `viewer`, as above.

> | Type | When | Fields |
> |---|---|---|
> | `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four, 3 from stage six), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest`; from stage six also `turn` (the number of the latest turn played, 0 if none) and `status` |
> | `state` | once, straight after `ready`; from stage six also after every rewrite | `entities`: every value the viewer may see, by entity ID and value name |
> | `opening` | from stage six, once, when a session's opening turn begins | `turn` |
> | `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played); from stage six `turn` |
> | `correction` | from stage six, when a correction is recorded without a rewrite | `turn`, `by` (the player who made it), `note` |
> | `turn_replaced` | from stage six, when a rewrite of the latest turn begins | `turn`, `by`, `note`, `player`, `text` (whose line the turn played, and the line) |
> | `closing` | from stage six, once, when the session closes | `turn` (the closing turn's number, or `null` when the experience has no closing turn) |
> | `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
> | `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
> | `discard` | when a reply whose text was sent is dropped | `reply` |
> | `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
> | `whisper` | when the Storyteller whispers to the viewer | `text` |
> | `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
> | `notice` | when the engine has something to tell the players | `kind`, `text` |
> | `turn_end` | once, when the turn is over | `narration`, `budget`, `digest`; from stage six `turn` and `status` |
> | `flag` | from stage six, after a turn's narration, when the narration check flags a word | `turn`, `kind` (`possible_leak` or `unrecorded`), `words` |
> | `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text` |

> The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. `digest` is the **state digest** that `engine test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed, and it is 3 from stage six, which adds the messages above and can send `state` more than once.

> **Turn numbers, from stage six.** Every turn has a number, counting from 1 across the whole save: the turns that play players' lines, and the opening and closing turns. `opening`, `turn_start`, `turn_replaced`, `closing` and `turn_end` carry it, and `ready` carries the latest, so that a front-end can name a turn in a `correct`.

> From stage six: an entity made in play (section 8) reaches each player as one `change` for each of its values that player may see, in the order its schema declares them, so a front-end learns of a new entity from a `change` naming an ID it has not seen; a value that a player comes to see through a list (section 17) reaches that player as a `change` when the list gains the entity; and after a rewrite each player's fresh `state` replaces what their front-end holds (D-090).

From design section 17, "Visibility and secrets":

> **What each player is sent.**
>
> | Message | Sent to |
> |---|---|
> | `ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end` | every player |
> | `opening`, `closing`, `correction`, `turn_replaced` (from stage six) | every player |
> | `state` | every player, holding only the values that player may see |
> | `change` | the players who may see the value it changes |
> | `action` | the action's audience |
> | `whisper` | the one player it names |
> | `error`, and from stage six `flag` | the front-end itself, naming no player |
>
> Narration, notices and the budget belong to the session and are the same for everyone. From stage six each player's status lines in `ready` and `turn_end` hold only the lines whose values that player may see (section 15). Filtering happens in `engine serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).

> **Widened by a list, from stage six** (D-080). An audience is part of the experience's data and does not change during a session (D-014). Until stage six a secret a player learned in play reached them only in a whisper: a ruleset could record the learning as the fact's ID added to their character's list of known facts, but the fact's text stayed with its own audience, so the player's sheet never showed what they had learned. From stage six a kind's schema may name, with `seen_through` (section 8), a list value on the player characters: a player whose character's list names an entity of that kind also sees that entity's Storyteller-only values. When an operation adds the entity to the list, the engine sends that player a `change` for each value now visible to them. Visibility stays in data that `validate` checks; no script decides it, and no rule but membership of a list.
>
> What a player has seen stays seen: the engine refuses an operation that would take an entity out of a list named by `seen_through`, with the reason, so visibility through a list only widens. A ruleset that wants a character to forget records it in another value, such as a list of memories taken, which the Storyteller narrates by; the player, like a player at a real table, still remembers what their character no longer does.

From design section 12, "Determinism and testing":

> A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network. A live session can also be captured into a test case as a starting point.

### Choices already made for this brief

These are fixed here so that later briefs can rely on them. They are not yours to change:

1. **What protocol 3 holds in phase 1.** `ready`'s `protocol` is 3. `ready` gains `turn`, the latest turn's number (`Session::latest_turn()`, 0 when none has been played), as its last field. `turn_start` and `turn_end` gain `turn`, the turn's number (`TurnResult::turn`), straight after `viewer`, as the design's examples show it. Nothing else of protocol 3 is sent yet: `status`, `correct`, `close` and the new messages come in phases 3 and 4.
2. **Who sees a value.** Everywhere `engine serve` decides who sees a value (`state`, `change`, and the new messages below), it uses BRIEF-S6-01's `viewers_of_value(game, store, entity, value)` with the store as the session holds it when the message is sent, in place of the audience alone.
3. **A made entity.** The listener's `on_create` sends one `change` for each of the entity's values, in the order its schema declares them (`KindSchema::order`), to the players who may see that value. A value no player may see is not sent. No new message type is added.
4. **Widening through a list.** When an `add` puts an entity E into the list `L` of a player character P, where E's kind names `L` as its `seen_through`, and E is in the list once only after the add (so it was not there before), P is sent one `change` for each value of E that P may now see and that E's audience alone does not give P, in E's schema order, straight after the `change` of the list itself. The values sent are as the store holds them when the messages are sent.
5. **Test cases expect made entities.** In `[expect]`, an entity ID that no file of the experience has is accepted when its kind (the part before the dot) is declared in the schema and its name follows the rule for names; the value must be one that kind declares. A reference expected there may likewise name an entity not in the experience, of a declared kind. When the test case has played, an expected value of an entity the store does not hold fails the test case with `expected <entity>.<value> = <value>, but <entity> was not made`.
6. **The fixture.** `tests/cli/fixtures/made` is BRIEF-S6-01's fixture, copied byte for byte, with test cases of its own under `scenes/tests/` (below).

## What is there now

- `src/cli/serve.cpp` runs `engine serve`. `kProtocol` is 2. `ready_message(game, session, continued)` writes `protocol`, `experience`, `scene` (`session.scene()`), `continued`, `players`, `budget` and `digest`. `state_message(game, store, viewer)` writes every value the viewer may see, deciding by `value_viewers(game, entity, value)`, which uses the value's audience alone through `viewers_of`. `turn_start_message(player, text)` and `turn_end_message(narration, session)` write those messages. `message_listener` builds the `TurnListener` whose members send `summarising`, `text`, `discard`, `action`, `change` (from `on_operation`, to the value's viewers), `notice` and `whisper`, each copied to its viewers in the order of the experience's players.
- `src/cli/test_case.cpp` reads a test case. `read_expect` refuses an `[expect]` key whose entity is not one of the experience's (`unknown entity '<id>'`), and `read_value` refuses a reference to an entity not in the experience (`unknown reference '<id>'`). `src/cli/test_runner.cpp` compares each expected value with the store at the end, and reports `unknown value '<key>'` if the store holds no such value.
- `tests/cli/CMakeLists.txt` registers the command-line tests: `cli_test(<name> <exit code> ARGS … STDOUT <file> STDERR <file> STDIN <file> API_KEY <text> …)` runs the built engine and compares its output with `tests/cli/expected/<file>`. The `serve_*` tests play the test cases of `tests/cli/fixtures/serve` and `tests/cli/fixtures/table` through `engine serve --scripted`, and their expected `.jsonl` files hold `"protocol":2` and the old `turn_start` and `turn_end`.
- `tests/acceptance/expected_coterie_served.jsonl` is what `engine serve --scripted` sends for the coterie's test case, and `tests/acceptance/sample_served_secrets.cmake` checks, among other things, that `ready` holds `"protocol":2`.
- BRIEF-S6-01 gave `Game::scene`, `KindSchema` (`order`, `creatable`, `seen_through` and the rest) and `viewers_of_value`, and made the store refuse taking an entity out of a `seen_through` list. Its fixture `tests/game/fixtures/made` is the coterie with: `chronicle.main`, whose `scene` value (`storyteller = true`) is the current scene; `scene.court`; the kinds `person` (`creatable`; `epithet` required, `pronoun`, `voice`, `attitude` and `notes` seen by the Storyteller only) and `promise` (made by `action.swear`); `fact`'s `seen_through = "knows"`; and the actions `swear` and `move` beside the coterie's own, `learn` among them (which adds a fact to a character's `knows`).
- BRIEF-S6-02 made the save format 3: a format-2 save is refused with `header.json: save format 2 was made before stage six; this engine reads only format 3`.
- BRIEF-S6-04 gave the Storyteller the built-in tool `engine.create` (input `kind`, `name`, `values`; answered `{"ok":true,"id":"<id>"}`), `TurnListener::on_create(const Op&)` (called for every entity made, with every value filled in; `on_operation` is never called for a `create`), `TurnResult::turn`, `Session::latest_turn()`, and a `Session::scene()` that follows the scene value in the store.

## Interfaces you must honour

The messages, as they read in phase 1 (the fields not shown are unchanged):

```
← {"type":"ready","viewer":"character.wren","protocol":3,"experience":"…","scene":"scene.elysium_gate","continued":false,"players":["character.wren","character.ash"],"budget":{…},"digest":"…","turn":0}
← {"type":"turn_start","viewer":"character.wren","turn":1,"player":"character.wren","text":"I swear to bring Marcus the ledger."}
← {"type":"change","viewer":"character.wren","entity":"promise.ferry_debt","value":"words","to":"I will bring you the ferryman's ledger by the next new moon."}
← {"type":"turn_end","viewer":"character.wren","turn":1,"narration":"…","budget":{…},"digest":"…"}
```

The `engine test` and `engine serve` usage, options, exit codes and every other message are unchanged.

## What to build

1. In `src/cli/serve.cpp`: protocol 3 as choice 1; visibility by `viewers_of_value` as choice 2; `on_create` as choice 3; the widening of choice 4.
2. In `src/cli/test_case.cpp` and `src/cli/test_runner.cpp`: made entities in `[expect]`, as choice 5.
3. The fixture `tests/cli/fixtures/made` (choice 6), with these test cases under its `scenes/tests/`, each with an `[expect]` that checks what it shows and passing under `engine test`:
   - `made_by_tool.toml`: Wren's turn, in which the Storyteller makes `person.ilse` with `engine.create` (its `epithet`, `pronoun` and `voice` given), and the next turn in which it writes her `attitude` with `engine.set_value`; expects her `epithet` and `attitude`.
   - `made_by_script.toml`: Wren swears a promise through `action.swear`; expects the promise's `words`, `owed_to` and `witnesses`.
   - `made_refused.toml`: the Storyteller's `engine.create` refused for a kind that does not allow it (`promise`), for a name already taken, and for a `notes` past its `max_length`; and `action.swear` refused for `words` past theirs; expects that nothing was made, by expecting values that the refused calls would have changed.
   - `scene_move.toml`: `action.move` moves the scene to `scene.court`; expects `chronicle.main.scene`.
   - `learn_reveals.toml`: `action.learn` adds `fact.prince` to Wren's `knows`; expects Wren's `knows`.
4. In `tests/cli/CMakeLists.txt`, with expected output in `tests/cli/expected/`:
   - `cli_made_tests`: `engine test fixtures/made --only scenes`, printing one `PASS` line for each of the fixture's test cases;
   - `cli_serve_made_<case>`, one for each test case above, through `engine serve --scripted`, its expected `.jsonl` written from a run and then checked by hand against this brief: the made entity's values reach Wren and Ash by their audiences (`person.ilse`'s `epithet`, `pronoun` and `voice` to both, its `attitude` and `notes` to neither); in `scene_move`, `ready` names `scene.elysium_gate` and the `change` of `chronicle.main.scene` reaches the players its audience gives; the refused calls send nothing; and in `learn_reveals`, after the `change` of Wren's `knows`, Wren alone is sent `fact.prince`'s `text`, and Ash is sent nothing about it;
   - `cli_serve_format_two`: a fixture save in format 2 under `tests/cli/fixtures/format_two_save` (its `header.json` with `"format":2`, a snapshot and a log, all of the fixture `fixtures/good`), copied to the scratch directory and continued with `engine serve fixtures/good --save <copy>` given the `API_KEY` `not-a-real-key`; it exits with code 1, sends the `error` of kind `failed` with BRIEF-S6-02's message, and makes no model call. It is registered only in builds with the Anthropic backend, as `cli_serve_no_backend` is registered only in builds without it.
5. The expected output of every existing test that protocol 3 changes, brought up to it: the `serve_*.jsonl` files under `tests/cli/expected/`, `tests/acceptance/expected_coterie_served.jsonl`, and `tests/acceptance/sample_served_secrets.cmake`'s check of `protocol`. Change nothing in them but `protocol` and the new `turn` fields.
6. In `tests/cli/test_case_tests.cpp`: tests of choice 5's reading (a made entity's ID of a declared kind accepted; one of an undeclared kind refused as `unknown entity '<id>'`, as now; a badly formed name refused with the rule for names; a value the kind does not declare refused as now).

## Files you may create or change

`src/cli/**` and `tests/cli/**`; and, only to bring their expected output up to protocol 3, `tests/acceptance/expected_coterie_served.jsonl`, `tests/acceptance/sample_served_secrets.cmake` and any other expected output under `tests/acceptance/` that protocol 3's new fields change. Nothing else: not the session, the store, the save, `examples/`, `client/` or `relay/`.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build -L acceptance --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/cli/fixtures/made
./build/engine test tests/cli/fixtures/made --only scenes
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly seven more tests than when BRIEF-S6-04 was merged in a normal build, and six more in one without libcurl; `validate` prints `no problems`; the fixture's `engine test` prints a `PASS` line for each of its five test cases; and `engine test` on each sample prints exactly what it printed before your change. The relay's and the client's tests pass unchanged.

## Out of scope

- `status`, `correct`, `close`, `opening`, `closing`, `correction`, `turn_replaced` and `flag` (phases 3 and 4), and any change to the client or the relay.
- Showing made entities or turn numbers in `engine play`'s console.
- The context sent to the model (phase 2).
- Changing the samples in `examples/`.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The `learn_reveals` messages sent to each player, from `turn_start` to `turn_end`, as your build sends them.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
