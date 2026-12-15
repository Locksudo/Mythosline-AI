Revision: 1

# BRIEF-S6-11: A model, an effort and a reply limit for each role

## Goal

Let whoever runs `engine play` or `engine serve` choose, for each of the three roles, the model, the effort and the limit on a reply's length, with the defaults the design sets; and make the Anthropic backend send the effort on every request. After BRIEF-S6-10 the command line still gives all three roles one backend; after this brief it gives each role its own.

## Where this brief sits

Phase 3 of stage six. It starts once BRIEF-S6-10 (the thinker and the narrator) is merged, and nothing runs beside it. BRIEF-S6-12 follows.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to five of its build are finished and merged on `main`, and so are the first two of stage six's five phases (the store, and the context). The design for stage six was approved on 2026-12-14 (decision D-098) and amended (`DESIGN.md` revision 31, decision D-099). You are working on stage six's later phases: the turn, the session, and the starter with the proof. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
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
- **Card:** one entity written out by the engine from the store for the model; the **index** is one line for each entity whose card is not in the call; `engine.look` returns cards (BRIEF-S6-06, design section 14).
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Role:** one of the three parts a model plays in a session: the thinker, the narrator and the summary (BRIEF-S6-10). The session holds a backend for each (`ModelRoles`).
- **Effort:** a setting by which the provider's newer models trade depth of reasoning against the tokens it costs; Anthropic's Messages API takes it as `output_config.effort`.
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

### Repository layout and who owns what in stage six's last three phases

The repository is as phase 2 of stage six left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends: the Anthropic backend and the scripted backend), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop and what the model is sent), `src/cli` (the `engine` program, built as `build/engine`: `validate`, `test`, `play`, `serve`, `snapshot` and `owns`), `client/`, `relay/`, `examples/v5_sample`, `examples/v5_coterie`, `tests/<part>/` for each part's tests, and `tests/acceptance`. Public headers are in `include/engine/`.

Stage six is built in five phases, and the first two are merged. This brief belongs to one of the last three. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `include/engine/game.hpp`, `src/game/**`, `tests/game/**` | BRIEF-S6-08 (the narrator's text, status lines and sessions in `experience.toml`) |
| `include/engine/save.hpp`, `src/save/**`, `tests/save/**` | BRIEF-S6-09 (the save's records for the turn, sessions and corrections, and a second snapshot) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**`; the test cases and `experience.toml` of `examples/v5_sample` and `examples/v5_coterie`; the test cases under `tests/acceptance/agents/` and the expected output under `tests/acceptance/`; and, only where the split changes what they expect, the expected output of `client/tests/**` and `relay/tests/**` | BRIEF-S6-10 (the thinker and the narrator) |
| `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**`, `src/cli/**`, `tests/cli/**` | BRIEF-S6-11 (a model, an effort and a reply limit for each role) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**`; and, only for the new `status` field, the expected output under `tests/acceptance/`, `client/tests/**` and `relay/tests/**` | BRIEF-S6-12 (the narration check, flags and status lines) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` | BRIEF-S6-13 (sessions: the opening, the closing and their records) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` | BRIEF-S6-14 (corrections and the rewrite of the latest turn) |
| `client/**`; `tests/acceptance/client_plays_gate_guard.cmake`, `tests/acceptance/client_plays_coterie.cmake`, `tests/acceptance/expected_client_*.txt` | BRIEF-S6-15 (protocol 3 in the client) |
| `relay/**`; `tests/acceptance/RELAY_CHECK.md`; one new test case, `examples/v5_coterie/scenes/tests/corrections.toml`, and the line it adds to `tests/acceptance/expected_coterie_test_output.txt` | BRIEF-S6-16 (protocol 3 in the relay) |
| `src/game/warnings.cpp`, the comment on `find_warnings` in `include/engine/game.hpp`, `tests/game/**`; `tests/cli/fixtures/warnings/**`; and, only where the new warnings change them, the expected output under `tests/cli/expected/` and `tests/acceptance/` | BRIEF-S6-17 (two new warnings) |
| `examples/v5_starter/**` | BRIEF-S6-18 (the V5 starter) |
| `tests/acceptance/**` (but for the files S6-15 and S6-16 own), `README.md` | BRIEF-S6-19 (the chronicle-scale test, `LIVE_CHECK.md` part 6 and the README) |

Files pass from one brief to a later one only once the earlier brief is merged. Every public header not named above is frozen (`model.hpp`, `scripted_backend.hpp`, `store.hpp`, `schema.hpp`, `script_host.hpp`, `value.hpp`, `dice.hpp` and the rest), and so are `src/common`, `src/store`, `src/dice`, `src/loader`, `src/script`, `tests/support`, `tests/skeleton`, `tests/windows`, `docs/`, `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `.github/workflows/build.yml`, and every file the table gives to no brief: do not change them. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each engine part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS session`).

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 3 | 08 the narrator's text, status lines and sessions in `experience.toml`; 09 the save's new records and a second snapshot | once phase 2 (BRIEF-S6-07) is merged; these two run in parallel |
| 3 | 10 the thinker and the narrator | once 08 and 09 are merged |
| 3 | 11 a model, an effort and a reply limit for each role | once 10 is merged |
| 3 | 12 the narration check, flags and status lines | once 11 is merged |
| 4 | 13 sessions: the opening, the closing and their records | once 12 is merged |
| 4 | 14 corrections and the rewrite of the latest turn | once 13 is merged |
| 4 | 15 protocol 3 in the client; 16 protocol 3 in the relay | once 14 is merged; these two run in parallel |
| 5 | 17 two new warnings; 18 the V5 starter | once 15 and 16 are merged; these two run in parallel |
| 5 | 19 the chronicle-scale test, `LIVE_CHECK.md` part 6 and the README | once 17 and 18 are merged |

Briefs that run at the same time own disjoint files, so their work can be merged in any order. A brief that names a function, a type or a message that an earlier brief adds may rely on it exactly as that brief describes it; if what you find on `main` differs, follow `main` and say so in your report.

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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass. When phase 1 of stage six was merged (`main` at commit 8908816) there were 237 tests in a normal build on Linux, 238 in one without libcurl (which adds `cli_play_no_backend` and `cli_serve_no_backend` but leaves out `cli_serve_format_two`, which needs the backend), and 238 in a normal build on Windows, where `client_terminal`, which needs a POSIX terminal, is not built and the tests under `tests/windows/` are. Phase 2's two briefs add more. Count the tests on `main` when you start: each brief says how many it adds.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push: Ubuntu with GCC, and Windows in MSYS2's UCRT64 environment. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

No test may reach the network beyond the local machine or need an API key. Nothing you do in this brief calls the Anthropic API: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

From design section 11, "The model interface":

> **A backend for each role, from stage six** (D-081; D-091, item 11). The session holds one backend object for each of three **roles**: the thinker, the narrator and the summary. Each is configured, when the program starts, with its own model, its own **effort** (a setting by which the provider's newer models trade depth of reasoning against the tokens it costs) and its own limit on the length of a reply (section 13). So the interface does not change (R-2), and a test gives each role a scripted backend of its own (section 12). The experience names no model: which model runs is the host's choice, made with their key, their costs and their account's data retention in view. The defaults are Claude Opus 5.5 at `medium` effort for the thinker and the summary, which is how a turn ran before stage six, and Claude Opus 5.5 at `low` for the narrator, the setting the model tests found best. The Anthropic backend sets `effort` on every request, so no model runs at a level nobody chose. The default limit on a reply rises from 4,096 tokens to 16,000 for the thinker and the narrator, because these models always reason before they answer, and the reasoning counts against the limit; a summary's stays at 1,024. How often 16,000 still cuts a reply short is counted by the live check (D-091's facts to verify). A summary run on a different model from the thinker cannot read the thinker's cached system text, since a cache belongs to one model.

From design section 13, "Validator and command-line tooling":

> **Choosing models for each role, from stage six** (D-091, item 11). `play` and `serve` take `--model`, `--effort` and `--reply-tokens`, each either for every role (`--model claude-opus-5-5`) or for one role named before an equals sign (`--model thinker=claude-fable-5-2`, `--effort narrator=low`); a role named twice, or a role that does not exist (the roles are `thinker`, `narrator` and `summary`), is a mistake on the command line. They are refused alongside `--scripted`, as `--model` is.

> **Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:

From design section 15, "The front-end API" (the `Model use:` line on standard error):

> **Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).

### Choices already made for this brief

These are fixed here, so that later briefs and the project's owner can rely on them. They are not yours to change:

1. **The effort in the backend.** `AnthropicConfig` gains, at its end, `std::string effort = "medium";`. `anthropic_request_json` writes `"output_config":{"effort":"<effort>"}` straight after `max_tokens`, in the whole request and the streamed one alike, on every request. It sends nothing else new: no `thinking` member, since the models named here always reason.
2. **The defaults**, when no option names a role:

   | Role | Model | Effort | Reply limit |
   |---|---|---|---|
   | thinker | `claude-opus-5-5` | `medium` | 16000 |
   | narrator | `claude-opus-5-5` | `low` | 16000 |
   | summary | `claude-opus-5-5` | `medium` | 1024 |

   The reply limits are `SessionOptions::max_tokens`, `narrator_max_tokens` and `summary_max_tokens` (BRIEF-S6-10); the model and the effort go into each role's `AnthropicConfig`.
3. **The options.** `play` and `serve` take `--model`, `--effort` and `--reply-tokens`, each any number of times. Each value is either `<value>`, for every role, or `<role>=<value>`, for one role; a role-named value wins over an every-role value for its role, whatever their order. Mistakes, each reported as every command-line mistake is (on standard error, exit code 2, nothing else done), in this order and these words:
   - `'<option>' needs a value`, as for any option given last;
   - `'<option>' names no role '<role>': the roles are thinker, narrator and summary`;
   - `'<option>' is given twice for the <role>`, and `'<option>' is given twice for every role`;
   - an empty model: `'--model' needs a model ID` (the existing words);
   - an effort that is not one of the five words: `'--effort' must be low, medium, high, xhigh or max, not '<value>'`;
   - a reply limit that is not a whole number from 1 to 1000000: `'--reply-tokens' must be a whole number from 1 to 1000000, not '<value>'`.

   With `--scripted`, each is refused as `--model` is now (`'--scripted' cannot be given with '<option>'`). `--help` lists the three options with the roles and the defaults of choice 2.
4. **The backends.** `play` and `serve` against the Anthropic backend make three `AnthropicBackend` objects, one for each role, every one with the same key and the role's model and effort, and give them to the session as `ModelRoles`, even when all three are configured alike. The settings are worked out by one function in `src/cli`, which tests call without a network:

   ```cpp
   // What the command line chose for each role (design section 13), defaults filled in.
   struct RoleSettings {
       std::string model;
       std::string effort;
       int reply_tokens = 0;
   };
   struct ChosenRoles {
       RoleSettings thinker;
       RoleSettings narrator;
       RoleSettings summary;
   };
   ```

   Its name and the header it lives in are yours, inside `src/cli`.
5. **The `Model use:` line** stays one line, in its present words, and adds up the three backends' figures: calls, input tokens, the cache's read and written figures, and output tokens. It is written when the session made at least one call, as now.

## What is there now

- `include/engine/anthropic_backend.hpp` declares `AnthropicConfig` (`api_key`, `model`, `base_url`, `timeout_seconds`, `max_retries`), `AnthropicUsage`, `AnthropicBackend` and `anthropic_request_json`; `src/model/anthropic_json.cpp` builds the body as an ordered JSON object: `model`, `max_tokens`, `system`, `messages`, `tools`, and `stream` last when streaming.
- `src/cli/main.cpp` parses `--model` once, for `play` and `serve`, and refuses it with `--scripted`; `src/cli/cli.hpp`'s `PlayOptions` carries one optional model. `src/cli/console.cpp`'s `usage_line` writes the `Model use:` line from one backend's `AnthropicUsage`; `play` and `serve` print it.
- After BRIEF-S6-10 the session takes `ModelRoles`, and the CLI gives one backend to all three roles.

## Interfaces you must honour

`ModelBackend`, `Request` and `Response` do not change; `AnthropicConfig` and `AnthropicUsage` only gain members at their ends. `anthropic_request_json` keeps its signature. A request built for a config whose `effort` is the default differs from today's only by the `output_config` member. Nothing outside `src/model` and `src/cli` changes.

## What to build

1. The effort in `AnthropicConfig` and in the request body (choice 1).
2. The three options, their checks and `--help` (choice 3), the settings function and the three backends (choices 2 and 4), and the summed `Model use:` line (choice 5).
3. The tests below; update the existing tests of the request body and of the command line only where these changes move what they expect.

## Tests

Each new test is its own test executable:

1. **`model_effort`** (label `model`): `anthropic_request_json` for a request with tools and a system text, with the default config, gives `"output_config":{"effort":"medium"}` straight after `max_tokens`; with `effort = "low"` gives `low`; and the streamed body is the same with `"stream":true` last.
2. **`cli_role_options`** (label `cli`): the settings function gives the defaults of choice 2 with no option; `--model claude-fable-5-2` for every role; `--model thinker=claude-fable-5-2 --effort narrator=high --reply-tokens summary=2048` for one role each; an every-role value and a role-named value given in either order; and `engine play` and `engine serve` print each mistake of choice 3 in its words with exit code 2, and refuse each option with `--scripted`.

Every existing test must pass, changed only as "What to build" allows.

## Files you may create or change

`include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**`, `src/cli/**` and `tests/cli/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L model --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine play --help
./build/engine play examples/v5_sample --save /tmp/s611 --model narrator=claude-sonnet-5-5 --model narrator=x
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly two more tests than `main` had when you started, in either build, since the request body is built without libcurl too; `--help` lists the three options; and the last command prints `'--model' is given twice for the narrator` and exits with code 2, before reading the API key.

## Out of scope

- Any call to the Anthropic API: nothing here needs a key, and no test may use one.
- Choosing a model in the experience's files: the experience names no model (design section 11).
- A fall-back to another model when one refuses (D-094, stage 7), and other default models (D-097, stage 7).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The `--help` text for the three options, as printed.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
