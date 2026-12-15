Revision: 1

# BRIEF-S6-08: The narrator's text, status lines and sessions in `experience.toml`

## Goal

Read and check the last three keys stage six adds to `experience.toml`, so that the later briefs of phases 3 and 4 can rely on them:

1. **`narrator`**: a text beside `storyteller`, holding the table's style for the narrator;
2. **`[[status]]`**: the status lines, each a label and the value it shows, from which the engine builds each player's status block;
3. **`[session]`**: the opening action, the closing action and the kind of entity each session's record is made as.

Also add one function that turns the status lines into text for one player, and a fixture that uses all three keys.

Nothing plays these keys yet: the narrator's call comes in BRIEF-S6-10, status lines reach front-ends in BRIEF-S6-12, and sessions are played in BRIEF-S6-13.

## Where this brief sits

Phase 3 of stage six, its first brief. It starts once phase 2 is merged, and runs in parallel with BRIEF-S6-09 (the save's new records), which owns different files.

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

From design section 15, "The front-end API":

> **Status lines, from stage six** (D-085). `ready` and every `turn_end` carry `status`: the viewer's own status lines, in the order `experience.toml` lists them (section 7), each an object with `label` and `text`. A line's text is its value turned to text as the state feed would write it: an integer in digits, a boolean as `yes` or `no`, text and references as they are, and a list's items joined by commas. A line whose value the viewer may not see is left out of their copy (section 17). The engine builds the lines from the store, so they cannot drift, and the Storyteller is told not to write a status block of its own. An experience that lists no status lines sends an empty list.

From design section 16, "Players, turns and sessions" (what the keys of `[session]` are for; BRIEF-S6-13 plays them):

> **Sessions, from stage six** (D-083). A **session** is one sitting of play, from its opening to its closing. An experience that has sessions names them in `experience.toml`'s `[session]` table (section 7): an opening action, a closing action, and the kind of entity each session's record is made as. Without the table, play runs as before stage six: no opening or closing turn, no session record, and a summary that covers the whole save.

> - **Opening.** When a session begins, the engine runs the opening action with no model call: for V5, the Rouse Check on waking, and for any pack its housekeeping and cheap background systems (section 6). It then plays an opening turn of its own, which answers no player's line: the thinker is told to open with the date, the time, what is due and a short recap of the last session, whose record's card it is given (section 14), and the narrator narrates it to every player. So the opening turn is the "previously on" for the whole table, and no recap call is needed for each player.
> - **Closing.** A front-end asks for the closing with `close` (section 15); in `play` the player types `/close`. The engine runs the closing action with no model call, then plays a closing turn: the thinker is told to give out awards, move offstage threads, review the entities made in the session and mark those to fade (section 14), and make the session's record with `engine.create`, from the running summary. The session then ends, and the engine exits as when its input closes. If the thinker made no record, the running summary is kept rather than emptied, so the next session starts from it, and nothing of the session is lost.
> - **A run is not a session.** A session usually spans one run of `play` or `serve`. Ending the engine's input without `close` still ends the run, as before, but leaves its session open: no closing turn is played and no record is made. The next run on that save continues the open session, with no opening turn and its summary as it was. Only a run that starts a new save, or continues one whose last session was closed, opens a new session.
> - **With the budget spent.** When the session's ceiling has been reached, an opening or closing turn still runs its action, which needs no model, and is recorded with no narration, as any turn is then (section 15).

From design section 17, "Visibility and secrets":

> Narration, notices and the budget belong to the session and are the same for everyone. From stage six each player's status lines in `ready` and `turn_end` hold only the lines whose values that player may see (section 15). Filtering happens in `engine serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).

### Choices already made for this brief

These are fixed here, so that later briefs can rely on them. They are not yours to change:

1. **`narrator`** is optional and, when given, must be a text; `Game::narrator` holds it, empty when left out. It is not required, as `storyteller` is.
2. **`[[status]]`** is an array of tables, each with exactly three keys, all required: `label` (a text that is not empty once spaces are trimmed), `of` (a text: an entity's ID, or the word `player`, or the word `scene`) and `value` (a text: a value's name). Problems, at the key concerned unless said otherwise:
   - a key other than the three: `unknown key '<key>'`;
   - a key left out: `missing key '<key>'`, at the table;
   - a key that is not a text: the existing `expected text, got <type>`;
   - an empty label: `'label' must not be empty`;
   - `of` that names no entity and is neither `player` nor `scene`: `unknown reference '<of>'`;
   - `value` that the entity's kind does not declare: `'value' names '<value>', which is not a value of kind '<kind>'`, the words `scene`'s check already uses. For `of = "player"` this is checked against the kind of each player character, once for each kind, in the order of `players`; for `of = "scene"`, against the kind `scene`.
   `[[status]]` given as anything but an array of tables: `'status' must be an array of tables`, at the key. When a check needs a schema file with problems, a note goes to that file instead, as for `scene` (BRIEF-S6-01). `Game::status` holds every line with no problem of its own, in the order written.
3. **`[session]`** is a table with exactly three keys, all required when the table is given: `opening` and `closing` (each an action's ID) and `record` (a kind's name). Problems:
   - a key other than the three: `unknown key '<key>'`; a key left out: `missing key '<key>'`, at the table; a key that is not a text: `expected text, got <type>`;
   - `opening` or `closing` that names nothing: `unknown reference '<id>'`; one that names something other than an action: `'<id>' is not an action`; one that declares a parameter: `'<id>' must take no parameters, as an opening or closing action does`;
   - `record` that names no kind the schema declares: `no schema declares kind '<kind>'`; one whose schema is not `creatable`: `kind '<kind>' must be creatable, since the Storyteller makes each session's record with engine.create`.
   `[session]` given as anything but a table: `'session' must be a table with 'opening', 'closing' and 'record'`, at the key. `Game::session` is set only when the table has no problem.
4. **The new members**, each added at the end of `Game` in `include/engine/game.hpp`:

   ```cpp
   // experience.toml's [[status]]: one status line (design section 15, D-085).
   struct StatusDecl {
       std::string label;
       std::string of;      // an entity's ID, "player" (each player's own character) or "scene" (the current scene)
       std::string value;   // the name of the value it shows
   };

   // experience.toml's [session] (design section 16, D-083).
   struct SessionDecl {
       std::string opening;  // an action's ID, run with no model call when a session opens
       std::string closing;  // an action's ID, run with no model call when it closes
       std::string record;   // the kind each session's record is made as; creatable
   };

   // In Game, at the end:
   std::string narrator{};                  // the table's style, for the narrator (D-081); may be empty
   std::vector<StatusDecl> status{};        // in experience.toml's order
   std::optional<SessionDecl> session{};    // empty when experience.toml has no [session]
   ```

5. **One status line as text** (design section 15). A new function in `include/engine/game.hpp`, built in `src/game/`:

   ```cpp
   // One status line as one player is shown it.
   struct StatusLine {
       std::string label;
       std::string entity;  // the entity whose value it shows
       std::string value;   // the value's name
       std::string text;    // the value turned to text
   };

   // The status lines of `player` (one of game.players), in the order of game.status, from `store`:
   // `of = "player"` stands for `player` and `of = "scene"` for `scene`. A line whose entity is not
   // in the store, or does not hold the value, is left out. Who may see each line is not decided
   // here: a caller that filters by audience asks viewers_of_value.
   std::vector<StatusLine> status_lines(const Game& game, const Store& store, std::string_view player,
                                        std::string_view scene);
   ```

   The text: an integer in digits (with `-` for a negative number), a boolean as `yes` or `no`, a text or a reference as it is, and a list's items, each turned to text the same way, joined by `, ` (a comma and a space); an empty list is the empty text.
6. **The fixture.** Make `tests/game/fixtures/sessions`: a byte-for-byte copy of `tests/game/fixtures/made`, then these changes and nothing else:
   - `experience.toml` gains, after `storyteller`:

     ```toml
     narrator = """
     Write in the second person and the present tense, in British English, in a few short \
     paragraphs. End each beat on what the players' characters face next.
     """

     [session]
     opening = "action.wake"
     closing = "action.dawn"
     record = "session_record"

     [[status]]
     label = "Hunger"
     of = "player"
     value = "hunger"

     [[status]]
     label = "Clan"
     of = "player"
     value = "clan"

     [[status]]
     label = "Night"
     of = "chronicle.main"
     value = "night"

     [[status]]
     label = "Scene"
     of = "scene"
     value = "title"

     [[status]]
     label = "Marcus"
     of = "character.marcus"
     value = "attitude"
     ```

     The last line shows a value only the Storyteller sees, so no player is ever shown it.
   - `rules/schema/session_record.toml`: `creatable = true`, `index = "title"`, top-level `audience = "storyteller"`, and two values: `title`, a text with `max_length = 120`, and `summary`, a text with `default = ""`.
   - `rules/actions/wake.toml` and `wake.lua`: no parameters, `audience = "everyone"`; the script rolls one ten-sided die for each player character, in the order of the experience's `players` (`character.wren`, then `character.ash`), tagged `rouse`, and adds 1 to that character's `hunger` on a 5 or less, unless it is already 5. It returns `{ risen = <the IDs whose hunger rose, in that order> }`.
   - `rules/actions/dawn.toml` and `dawn.lua`: no parameters, `audience = "everyone"`; the script adds 1 to `chronicle.main`'s `night` and returns `{ night = <the new night> }`.
   The fixture's descriptions and comments are yours. `validate` on it may print warnings (the fixture has no test cases), but no problem.

## What is there now

- `src/game/game.cpp`'s `read_experience` reads `name`, `storyteller`, `start`, `players`, `owners`, `budget` and `scene`, and gives `unknown key '<key>'` for anything else. `read_scene` and `check_scene` (BRIEF-S6-01) show how a key whose checks need the schemas is read first and checked once every schema file is read, with notes where a schema file has problems. `Game::actions` holds every action, with its parameters; `Game::schema` holds every kind.
- `include/engine/game.hpp` declares `viewers_of_value`, which a caller of `status_lines` uses to filter.
- `tests/game/fixtures/made` is BRIEF-S6-01's fixture: the coterie with `chronicle.main` (values `scene` and `night`), `scene.court`, the creatable kind `person`, the kind `promise`, and the actions `learn`, `move` and `swear`.

## Interfaces you must honour

`Game`'s existing members do not change. `build_game` keeps its signature. Nothing outside `src/game` changes.

## What to build

1. In `src/game/`: reading and checking `narrator`, `[[status]]` and `[session]` as the choices say, and `status_lines`.
2. The fixture of choice 6.
3. The tests below.

## Tests

Each new test is its own test executable, label `game`:

1. **`game_stage_six_session_keys`**: the fixture builds with no problem, and `Game::narrator`, `Game::status` (five lines, in order) and `Game::session` hold what it says; a copy with no `narrator`, no `[[status]]` and no `[session]` builds with all three empty; and, each in a copy of `experience.toml` changed in memory or in a scratch directory, every problem of choices 2 and 3 with its file, line, column and exact words, and a note where a check needs a schema file with problems.
2. **`game_status_lines`**: on the fixture's store as built, `status_lines` for `character.wren` in `scene.elysium_gate` gives Hunger, Clan, Night, Scene and Marcus, each with its entity, value and text (the scene's title as it is, the night as `1`); for `character.ash` the Hunger and Clan lines name Ash; with `scene.court` the Scene line shows the court's title; a boolean shows `yes` and `no` and a list `a, b` (on values of a small game the test builds); and an entity that the store does not hold leaves its line out.

Every existing test must pass unchanged.

## Files you may create or change

`include/engine/game.hpp`, `src/game/**` and `tests/game/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/game/fixtures/sessions
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly two more tests than `main` had when you started; `validate` exits 0 and prints no problem; and `engine test` on each sample passes every test case, with the same state digests as before.

## Out of scope

- Playing any of the three keys: the narrator's call (BRIEF-S6-10), status lines in messages (BRIEF-S6-12), opening and closing turns and session records (BRIEF-S6-13).
- Warnings about these keys; the two new warnings are BRIEF-S6-17's.
- Any change to the two samples.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The fixture's `experience.toml` additions and the two scripts, as committed.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
