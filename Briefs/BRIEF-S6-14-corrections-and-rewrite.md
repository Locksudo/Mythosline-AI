Revision: 2

# BRIEF-S6-14: Corrections and the rewrite of the latest turn

## Goal

Let a player correct a turn. Every correction is recorded against its turn, listed by a new subcommand, `engine corrections <save>`, and named to the Storyteller in the next turn. A correction of the latest turn by its own player (or, for an opening turn, by any player) also rewrites it: the engine restores the store and the dice from before the turn, plays it again with the same dice and the note, and either finishes, replacing the turn, or puts the original back.

## Where this brief sits

Phase 4 of stage six. It starts once BRIEF-S6-13 (sessions) is merged, and nothing runs beside it. The client and the relay follow (BRIEF-S6-15 and BRIEF-S6-16).

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to five of its build are finished and merged on `main`, and so are the first two of stage six's five phases (the store, and the context). The design for stage six was approved on 2026-12-14 (decision D-098) and amended twice (`DESIGN.md` revision 31, decision D-099, and revision 32, decision D-101). You are working on stage six's later phases: the turn, the session, and the starter with the proof. You have not seen the design conversations; everything you need is in this brief. Terms:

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
- **Correction:** a player's note that the Storyteller got a turn wrong, sent with `correct` (or `/correct` in `play`), recorded in the save against the turn.
- **Rewrite:** a correction of the latest turn that also plays that turn again, from the store and the dice as they stood when it began, with the note given to the thinker (design section 16).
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

From design section 16, "Players, turns and sessions":

> **Corrections, from stage six** (D-084). A player who thinks the Storyteller got a turn wrong sends `correct`, naming the turn and saying why (section 15); in `play` the player types `/correct`, with a turn's number or none for the latest, and a note. Every correction is recorded in the save against its turn, so slips are counted against their turns rather than remembered, and the next turn's context names the turn and the note to the thinker (section 14). `engine corrections <save>` lists them (section 13). An older turn gets this recorded correction only: the Storyteller puts it right in narration and through ordinary checked actions, and the dice rolled stand (D-029).

> **A rewrite of the latest turn** (D-084, D-090; D-091, items 18 to 20). A correction of the latest turn also rewrites it, on these terms:

> - **Which turn, and whose request.** Only the latest turn is rewritten: a player's turn, or the opening turn before anyone has spoken; never a closing turn, after which the session has ended. Only the turn's own player may ask; for the opening turn, any player. A `correct` from anyone else, or one naming a turn that is no longer the latest when the engine reads it because another line was played first, is recorded as a correction only, and the front-end is told so with a `correction` message. Lines that arrive during a rewrite wait, as any line waits for the turn before it.
> - **What it does.** The engine restores the store and the dice from the snapshot taken before the turn (section 9), and plays the turn again from the same player's line, with the note given to the thinker. The replay draws the same dice in the same order, so a rewrite cannot fish for new numbers. The thinker may call different actions, or the same with different arguments, where the note asks for it: a difficulty taken wrongly from memory is the usual case. The engine does not judge whether a note justifies a change; every rewrite is recorded with its note, and the replaced turn stays in the save, so `engine corrections` shows any fishing for a better result.
> - **What it removes.** Everything the replaced turn did is undone, the entities it made included, which is the one way an entity leaves the store (section 8); their names are free again. Its narration is replaced, and a value it made visible to a player through a list, and that the replay does not, is no longer sent to that player (section 17, D-090). Anything already shown to a player stays on their screen until their front-end replaces it.
> - **All or nothing.** If the rewrite cannot finish (the budget is spent, the model is unreachable, a reply is refused, or a limit of calls or rejections is reached), the original turn is put back from the snapshot taken after it, any narration the replay had sent is withdrawn, and the correction is recorded only. So D-029's rule, that calls applied before a refused reply stand, does not apply inside a rewrite: a rewrite either finishes or leaves the turn as it was.
> - **What it costs.** A second snapshot in each save, one more thinker's and narrator's call for each rewrite, and a new message and a new kind of log line (sections 9 and 15). Rewriting any turn but the latest is closed off, since later turns were played on top of it.

From design section 9, "Saving and loading":

> **Two snapshots, from stage six** (D-084). So that the latest turn can be rewritten, a format-3 save keeps the snapshot from before the latest turn beside the current one: the current one is renamed to the earlier one's name before the new one is renamed into place. A rewrite restores the store and the dice from the earlier snapshot; the log is never cut. The replaced turn's lines stay in the log, after a line that marks them as replaced, so loading skips them and `engine corrections` counts them (D-090).

From design section 15, "The front-end API":

> | Type | Fields | Meaning |
> |---|---|---|
> | `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |
> | `correct` | `player`, `turn`, `note` | From stage six: the player named by `player` corrects turn number `turn`, for the reason `note` (section 16, D-084). `player` may be left out as for `turn` |
> | `close` | none | From stage six: close the session, with its closing turn when the experience has one (section 16, D-083) |

> A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on. So is a `correct` whose `player` is wrong in the same ways, whose `turn` is not the number of a turn already played, or whose `note` is missing, not a string, or empty once spaces are trimmed. A front-end decides who may send `close`; the engine cannot tell.

> **Every line gets one answer** (stated from stage five, D-065; the engine has behaved so since stage four). The engine reads the front-end's lines in order, and answers each line it reads, before it reads the next, with exactly one of two things: one `error` of kind `bad_message`, or one `turn_start`, sent to every player (one copy each, one after another), which begins the turn that plays the line. From stage six the second is one of four messages, each sent to every player: `turn_start` for a `turn`; `correction` or `turn_replaced` for a `correct`, as it is recorded or begins a rewrite; and `closing` for a `close`. The only exceptions are a failure that ends the session, and the end of a session after its closing, after which nothing more is answered. So a front-end that keeps the lines it sent in order knows which line each `bad_message` refuses, although the `error` names no player; the relay relies on this to return each refusal to the player whose line it was (section 19). A session's opening turn (section 16) answers no line: it is played after `ready` and `state` and before any line is read, and begins with `opening`.

> - The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. From stage six it is the narrator's reply. A front-end that showed the pieces as they arrived can replace them with it.
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made. From stage six the same holds for an opening or closing turn: its action still runs, since it needs no model, and the turn is recorded with no narration.
> - From stage six, narration comes from the narrator's call alone (section 10): `text` messages carry the narrator's reply, numbered as the turn's model calls are, after the thinker's calls. The thinker's own text is never sent. `action`, `change` and `whisper` messages arrive while the thinker plays, before the first piece of narration.
> - From stage six, an opening turn begins with `opening` and a closing turn with `closing`, in place of `turn_start`; each is then read like any other turn, ending with `turn_end`. After a closing turn's `turn_end`, or straight after `closing` for an experience with no closing turn, the engine ends the session as when its input closes.
> - From stage six, a correction that rewrites the latest turn begins with `turn_replaced`, in place of `turn_start`, then sends the replayed turn's messages as for any turn, ending with `turn_end`, whose `narration` replaces the replaced turn's, and then a fresh `state` for each player (D-090). How a front-end shows the replaced narration, struck through or removed, is its own affair. A rewrite that cannot finish sends a `discard` for any narration it had sent, a `notice` of kind `rewrite_failed`, a `turn_end` holding the original narration, and a fresh `state`, which then shows the original turn's state.
> - From stage six, after a turn's `turn_end` the engine checks its narration (section 17), and sends one `flag` for each kind of word it found, if any.

From design section 17, "Visibility and secrets":

> **The one exception: a rewrite** (D-090). A rewrite of the latest turn (section 16) restores the store from before that turn. A value that the replaced turn made visible to a player, and that the replay does not, is then no longer sent to them: their fresh `state` leaves it out. The rewrite already withdraws the replaced turn's narration and removes the entities it made, so withdrawing what it revealed is the same act, and the store stays the one record of who may see what. This applies to a rewrite only.

From design section 13, "Validator and command-line tooling":

> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17). From stage five it builds what it can when some files have problems, printing notes for the checks it could not make; it gives warnings, which `--strict` turns into failures; and it checks an experience's rule file and applies it (section 18).
> - **`test <experience>`** runs every test case (section 12) and reports which passed.
> - **`play <experience>`** is the stage-one text console: one player, typing at a terminal. From stage four it plays only an experience with one player character (section 16); `serve` plays any. From stage six two typed commands join `/quit`: `/close` asks for the session's closing turn, and `/correct [turn] <note>` corrects a turn, the latest when no number is given (section 16).
> - **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`); like `play`, it needs `--save`. With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042). Either way, `--stats` writes the peak memory and the slowest turn to standard error when the session ends, so that tests can hold `serve` to the hardware budget in section 3 (D-047).
> - **`snapshot <experience>`** (from stage five) writes a list of every file in the experience with its hash, for `owns --since` to compare against (section 18).
> - **`owns <experience> --as <owner>`** (from stage five) reports every changed path outside one owner's part of the experience, taking the changed paths from standard input or, with `--since <snapshot>`, working them out itself (section 18). It refuses to check while `experience.toml` has any problem, including a `start` or `players` left dangling because another agent renamed a scene or a character.
> - **`corrections <save>`** (from stage six, D-084) lists every correction recorded in a save, by turn: who made it, its note, and whether it rewrote the turn; and every narration flag, marked as a candidate correction (section 17). It changes nothing.

From design section 12, "Determinism and testing":

> **Test cases from stage six** (D-081, D-083, D-084; D-091, item 14). A turn's `model` holds the thinker's canned replies, which end with a call to `engine.narrate`, and a new key, `narrator`, holds the narrator's canned reply; a summary call's reply stays under `summary`, as in stage two. A turn may instead be a correction, with `correct` naming a turn and a note, followed by the replay's canned replies when the correction rewrites the latest turn; or a closing, with `close = true`. An experience with opening turns gives the opening's canned replies in an `[opening]` table; a test case that closes a session and plays on gives the next opening's canned replies in the turn after the closing, marked `open = true` (D-101). A rewrite rewinds the dice to the turn's start, so in a test case with a list of dice the list's position is rewound too, and the replay draws the same dice in the same order (D-084).
>
> ```toml
> # a stage-six turn, then a correction that rewrites it (illustrative only)
> [[turn]]
> player = "I show Marcus the Prince's seal and ask to be let through."
> model = [
>   { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
>   { call = "engine.narrate", args = { beat = "Marcus studies the seal and steps aside.", spoken = ["Marcus says: Go on in. Mind the stairs. (grudging; he dislikes the Prince's errand-runners)"] } },
> ]
> narrator = "Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\""
>
> [[turn]]
> correct = { turn = 1, note = "Marcus is hostile tonight; the difficulty should have been 4." }
> model = [
>   { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 4 } },
>   { call = "engine.narrate", args = { beat = "Marcus reads the seal and does not move." } },
> ]
> narrator = "Marcus reads the seal twice, hands the letter back, and does not move."
> ```

### Choices already made for this brief

These are fixed here, so that later briefs and the project's owner can rely on them. They are not yours to change:

1. **The session's interface.**

   ```cpp
   // What came of a correction (design section 16).
   struct CorrectionResult {
       bool rewrite = false;   // the correction rewrote the latest turn, or began to
       bool finished = false;  // the rewrite finished; false when it failed and the original turn stands
       TurnResult turn;        // when rewrite: the replay, numbered as the turn; on failure its narration is the original's
   };

   // Records `player`'s correction of turn `turn` with `note`, and rewrites that turn when choice 2
   // allows. Throws std::invalid_argument, before anything is saved or told, if `player` is not one
   // of Game::players, `turn` is not from 1 to latest_turn(), or `note` is empty once spaces are
   // trimmed or not valid UTF-8; std::logic_error once closed().
   CorrectionResult correct(const std::string& player, int turn, const std::string& note,
                            const TurnListener& listener = {});
   ```

   `TurnListener` gains, at its end, `std::function<void(int turn, const std::string& by, const std::string& note)> on_correction;` (a correction recorded without a rewrite, called once it is saved) and `std::function<void(int turn, const std::string& by, const std::string& note, const std::string& player, const std::string& line)> on_turn_replaced;` (a rewrite begins: whose line the turn played, empty for an opening turn, and the line, or the opening's instruction line), called first in the rewrite.
2. **Which corrections rewrite.** A correction rewrites when its turn is the latest; the turn is a player's turn whose player is `player`, or an opening turn; the session is not closed; and the session can restore the turn's start (choice 4). Every other correction is recorded only.
3. **What a recorded correction writes.** A `correction` line (BRIEF-S6-09) with `rewrite` false, then `on_correction`. Nothing else changes.
4. **Where a turn's replay starts.** A turn's **replay point** is the log position just after its first line (`player` or `opening`) and after the `usage` line of call `summary` and the `summary` line that directly follow it, if any: a rewrite keeps the turn's fold, and replays everything after it. The session keeps in memory a copy of the store and the dice as they stood at the latest turn's replay point, taken when the turn reaches it. A resumed session rebuilds that copy from `LoadedSave::before` (BRIEF-S6-09) and the log lines after its position up to the replay point; when there is no `before`, or its position is past the replay point, the session cannot restore the turn's start, and a correction of it is recorded only. A dice list is rewound by restoring the copy of the dice, so the replay draws the same dice from the list.
5. **A rewrite**, in order:
   1. `on_turn_replaced`;
   2. the save starts holding lines (`SaveWriter::hold`), and the session keeps a copy of the store, the dice and its own state as they stand now, after the original turn;
   3. a `replaced` line, `{"t":"replaced","turn":<n>,"from":<the replay point>}`, and a `correction` line with `rewrite` true;
   4. the store and the dice are set back to the copy of choice 4, and the turn is played again from its replay point: for a player's turn, from the same line by the same player; for an opening turn, from its opening action. The part sent fresh to the thinker gains, at the end of its first text block, the section of choice 7 with this correction, and then:

      ```
      ## This turn is being played again
      <by> corrected it: <note>
      Play it again from the same line, putting right what the note says. The dice will fall as they fell before.
      ```

      The replay is otherwise played as any turn: its thinker, its brief, its narrator streamed with reply numbers from 1, its narration check and its status lines;
   5. **it finishes** when the narrator's reply is kept (finished, paused or cut short). Then the held lines are released, the snapshot is written with `SaveWriter::replace_snapshot`, so that `snapshot_before.json` still holds the turn's start, and the replay takes the original turn's place in the window;
   6. **it fails** on any other end: the ceiling reached, a model call failed, a reply refused, the limit of calls or of rejections reached, or no brief. Then the held lines are dropped; the store, the dice and the session's state are put back from the copy of step 2; a `correction` line with `rewrite` false is written, followed by a `usage` line for each call the replay made, so that the session's total of tokens still counts them; a discard is told for any narration the replay streamed; and the turn's notices end with one of kind `rewrite_failed` (text `The turn could not be replayed; it stands as it was, and the correction is recorded.`), added at the end of `NoticeKind`, in place of the notice that ended the replay. `CorrectionResult::turn.narration` is then the original turn's.
6. **Loading a save with rewrites.** `resume` first finds every `replaced` line; the lines from its `from` up to it are skipped for everything except `usage` lines, which count towards the session's total of tokens and the last reported figure wherever they stand, so that a resumed session counts every call made. The snapshot's replay, the transcript, the turn numbers, the whispers and the scene are built from the lines not skipped. A resumed session equals, in store, dice, window, summary and total of tokens, one that never stopped.
7. **Told to the Storyteller.** The section `## Told since the last turn` (BRIEF-S6-12) also lists each `correction` line written since the save's latest `narration` line before the turn began, in log order with the flags: `- Turn <n>: corrected by <by>: <note>`, with ` (the turn was played again)` after `<by>` when `rewrite` is true. The engine's instructions gain at the end of `## How to act`: `When a player corrects a turn, the engine tells you at the start of the next turn: put it right in the story and with ordinary calls; the dice already rolled stand.`
8. **`correct` on the wire.** `engine serve` accepts `{"type":"correct","player":…,"turn":…,"note":…}`, `player` left out as for `turn` when the experience has one player character. It is refused with `bad_message` for the reasons section 15 gives, with these texts: for `player`, the words a `turn` gets now; `'turn' must be the number of a turn already played`; `'note' must be a string that is not empty`. A correction recorded only is answered with `{"type":"correction","viewer":…,"turn":<n>,"by":"<ID>","note":"…"}` to every player. A rewrite is answered with `{"type":"turn_replaced","viewer":…,"turn":<n>,"by":"<ID>","note":"…","player":"<ID or empty>","text":"…"}` to every player, then the replay's messages and `turn_end` as for any turn, then a fresh `state` for each player, built from the store as it then stands, finished or not. On failure the messages after the replay's last are: a `discard` for any narration it sent, the `rewrite_failed` notice, `turn_end` holding the original turn's narration, and the fresh `state`.
9. **`play`.** `/correct [turn] <note>`: a turn number, if the word after `/correct` is a whole number, else the latest turn; the rest, trimmed, is the note. Mistakes print one line and send nothing: `[Give a note: /correct [turn] <note>]`, `[There is no turn <n> yet.]`. A correction recorded only prints `[The correction of turn <n> is recorded.]`; a rewrite prints the replay as any turn, after `[Turn <n> is played again.]`, and a failed one prints its notice.
10. **`engine corrections <save>`**, the seventh subcommand. It reads the save, with no experience, and prints, in log order, one line for each `correction` line, `turn <n>: correction by <by>, the turn played again: <note>` or `turn <n>: correction by <by>: <note>`, and for each `flag` line `turn <n>: narration flag, a candidate correction: possible leak: <words joined by ", ">` or `… unrecorded: …`; then `<k> corrections, <m> flags` (singular when 1). A correction whose rewrite was dropped shows as recorded only, as its line says. A save it cannot read is reported as other subcommands report one, with exit code 1; exit code 0 otherwise. `--help` lists it.
11. **Test cases.** A turn may be `correct = { turn = <n>, note = "<note>" }`, with `by` as for any turn, and the keys `model`, `narrator`, `notices` and `results` for the replay's replies and checks, or none for a correction recorded only. A `turn` that is not a whole number from 1, a `note` that is not a text, or an empty one, is a problem at the key, in the words of choice 8; `player` beside `correct`: `a correction takes no 'player'`. Replies given for a correction that is recorded only, or none for one that rewrites, fail the test as unused or missing replies do now.

## What is there now

- After BRIEF-S6-13, the session plays player turns, opening turns and closing turns, keeps a summary for each session, and answers `close`.
- `SaveWriter` writes `correction` and `replaced` lines, keeps the snapshot before the latest in `snapshot_before.json`, has `replace_snapshot`, and can hold lines (`hold`, `release`, `drop`) (BRIEF-S6-09); `load_save` gives `LoadedSave::before`.
- The part sent fresh each turn ends its first text block with `## Told since the last turn`, listing flags (BRIEF-S6-12).

## Interfaces you must honour

`play_turn`, `open`, `close` and every existing listener and result member keep their meaning. Every message keeps its fields; `correction` and `turn_replaced` are new. A turn's number never changes: a replay is the same turn. Every line `serve` reads still gets exactly one answer (section 15): a `correct` gets `bad_message`, `correction` or `turn_replaced`.

## What to build

1. `correct`, the rewrite and the restore (choices 1 to 6).
2. The section and the instruction sentence (choice 7).
3. `correct` in `engine serve`, `/correct` in `play`, and `engine corrections` (choices 8 to 10).
4. The test-case key (choice 11), and the tests below.

## Tests

Each new test is its own test executable:

1. **`session_corrections`** (label `session`), on the coterie: a correction of an older turn, and one of the latest turn by the other player, are recorded only and named in the next turn's fresh part; the opening turn of `tests/game/fixtures/sessions` is rewritten at any player's correction.
2. **`session_rewrite`** (label `session`), on `tests/game/fixtures/made` with a seed, and again with a dice list: the latest turn checked against difficulty 2 is corrected, and the replay calls the check against difficulty 4 with the same dice; an entity the original turn made is gone and its name can be made again; the save holds the `replaced` and `correction` lines and the replay's; `snapshot_before.json` is unchanged and `snapshot.json` holds the replay's end; a resumed session equals the one that never stopped; the same turn is rewritten twice; and a fact the original turn revealed through `knows` is no longer seen by that player.
3. **`session_rewrite_failed`** (label `session`): a replay whose narrator is refused, one whose thinker cannot be reached, one stopped by the ceiling and one with no brief each put the original turn back, write the correction as recorded only with the replay's `usage` lines, and end with `rewrite_failed`; the session's total of tokens counts the replay's calls, in memory and after a resume.
4. **`cli_serve_corrections`** (label `cli`): `engine serve --scripted` answers each `correct` with exactly one of `bad_message`, `correction` or `turn_replaced`; a rewrite sends the replay and a fresh `state` to each player, in which a value the replaced turn revealed is gone; a failed rewrite sends the messages of choice 8 in order.
5. **`cli_corrections_command`** (label `cli`): `engine corrections` on a save from test 4 prints the lines of choice 10; on a save with none, `0 corrections, 0 flags`; on a directory that is not a save, the error and exit code 1.
6. **`cli_test_correct`** (label `cli`): a fixture test case with `correct` turns, recorded and rewriting, passes; each problem of choice 11 is printed with file, line and column.

Every existing test must pass unchanged.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**` and `tests/cli/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
./build/engine corrections --help
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly six more tests than `main` had when you started; `engine test` passes every test case of each sample with the same state digests as before; and `--help` lists `corrections`.

## Out of scope

- Rewriting any turn but the latest (design section 16 closes it off).
- Replaying corrected turns as an evaluation (D-096, stage 7).
- `correct`, `correction` and `turn_replaced` in the client and the relay (BRIEF-S6-15 and BRIEF-S6-16), and the coterie test case that the relay plays them with (BRIEF-S6-16).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. For test 2, the log lines of the rewritten turn, as saved.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
