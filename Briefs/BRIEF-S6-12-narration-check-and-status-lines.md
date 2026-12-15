Revision: 1

# BRIEF-S6-12: The narration check, flags and status lines

## Goal

1. After each turn's narration, check it with no model call, flag possible leaks and unrecorded words, save each flag against its turn, send it to the front-end as a `flag` message addressed to no player, and name it to the Storyteller in the next turn.
2. Send each player their own status lines in `ready` and every `turn_end`, and show them in `play`.

## Where this brief sits

Phase 3 of stage six, its last brief. It starts once BRIEF-S6-11 is merged, and nothing runs beside it. Phase 4 (sessions and corrections) follows.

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
- **Brief:** the notes the thinker hands over through `engine.narrate` for the narrator, with the engine's own lines first (BRIEF-S6-10).
- **Narration flag:** a word in a turn's narration that the engine's check after sending finds suspicious, as a possible leak of a secret or as recorded nowhere (design section 17).
- **Status line:** one line of a player's status block, a label and a value's text, listed in `experience.toml`'s `[[status]]` (BRIEF-S6-08).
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

> **Status lines, from stage six** (D-085). `ready` and every `turn_end` carry `status`: the viewer's own status lines, in the order `experience.toml` lists them (section 7), each an object with `label` and `text`. A line's text is its value turned to text as the state feed would write it: an integer in digits, a boolean as `yes` or `no`, text and references as they are, and a list's items joined by commas. A line whose value the viewer may not see is left out of their copy (section 17). The engine builds the lines from the store, so they cannot drift, and the Storyteller is told not to write a status block of its own. An experience that lists no status lines sends an empty list.

> **Narration flags, from stage six** (D-082). A `flag` is for whoever runs the session, not for the players, so like `error` it names no viewer and goes to the front-end itself: kind `possible_leak` lists words found in a value that only the Storyteller sees and nowhere a player may see; kind `unrecorded` lists names, numbers and dates found nowhere in the store, the brief or the players' own lines (section 17). The text client shows a flag marked as for the host; the relay writes it to its log and its standard error, and to no seat (section 19). Every flag is also recorded against its turn as a candidate correction (section 9) and named to the Storyteller in the next turn (section 14).

From design section 17, "Visibility and secrets":

> **Guarding narration, from stage six** (D-081, D-082). Narration is heard by every player, and the engine cannot control the model's words, so stage six adds three guards, none of which holds narration back.

> - **The narrator sees only the brief** (section 10). A secret reaches the narration only if the thinker writes it into the brief; a narrator cannot reveal what it was never shown.
> - **The side channels are closed.** Both leaks the chronicle behind `docs/storyteller-lessons.md` logged came through asides and rules brackets, not the story itself. So status lines come from the store, not from the model's memory (section 15, D-085); each card gathers its Storyteller-only values in one marked part; the engine's instructions forbid rules brackets and asides that carry hidden material, and tell the narrator to add no loyalty, debt, past, knowledge or want that its brief does not give.
> - **Each narration is checked after it is sent.** With no model call, the engine lists the words in the narration that look like names (a word beginning with a capital letter that does not begin a sentence or a quoted line), its numbers written in digits, and its dates. It flags as a **possible leak** any such word found in a value that only the Storyteller sees and nowhere a player may see; and as **unrecorded** any found nowhere in the store, the brief or the players' own lines, such as a home town the brief never gave. Flags go to the host as a `flag` message (section 15), are recorded against the turn as candidate corrections (section 9), and are named to the Storyteller in the next turn (section 14). The check catches names and figures, not paraphrase; ordinary capitalised words give false alarms; and it suits English and other languages that capitalise names. How much it catches of the slips the model tests flagged has still to be measured (D-082's facts to verify). Holding narration until the check passes, with one rewrite, is deferred to stage 7 (D-088).

> Narration, notices and the budget belong to the session and are the same for everyone. From stage six each player's status lines in `ready` and `turn_end` hold only the lines whose values that player may see (section 15). Filtering happens in `engine serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).

From design section 14, "Context and cost" (where the Storyteller is told of a flag):

> **The layout** (D-079). The engine assembles each call of the thinker in a fixed order, from the material that never changes to the material that changes every turn:

> 1. **The system text, cached.** The engine's standing instructions to the thinker (section 10); the experience's `storyteller` text; and the index as it stood when the session began. The tools (the experience's actions and the engine's built-in tools) are sent beside it and cached with it. From stage four the engine's part names the player characters and says how to keep a secret (sections 16 and 17).
> 2. **The window, cached.** The recent turns, word for word: each player's line, beginning with the ID of the player character who spoke it when there are two or more (section 16), and the narration the players read. The Anthropic backend marks a second cache point at the end of the window (section 11).
> 3. **The part sent fresh each turn**, in the newest player message: the cards of the scene, of who is present and of every player character; the index lines of the entities made since the session began; the running summary, and in the opening turn the last session record; the whispers made in the turns still in the window, each naming its player (section 17); any correction or narration flag that the Storyteller has not yet been told of (sections 16 and 17); and last, the player's new line.

### Choices already made for this brief

These are fixed here, so that later briefs and the project's owner can rely on them. They are not yours to change:

1. **Words.** The narration is read as UTF-8 and split into **words**: maximal runs of characters that are ASCII letters, ASCII digits, or any character above U+007F except the punctuation U+2013, U+2014, U+2018, U+2019, U+201C, U+201D and U+2026. Every other character separates words, the ASCII apostrophe and hyphen included, so `Marcus's` is `Marcus` and `s`. Every text the check compares against is split the same way.
2. **What is checked.** A word is checked when it is:
   - a **name**: at least two characters long, beginning with an ASCII capital `A` to `Z`, and not the first word of a sentence or of a quotation. A word is the first of a sentence when nothing but spaces, line breaks and opening quotation marks or brackets (`"`, U+201C, U+2018, `(`, `[`) stands between it and the start of the narration, a line break, or one of `.`, `!`, `?` and `:`; and the first of a quotation when an opening quotation mark stands right before it: U+201C, U+2018, or an ASCII `"` that is the first, third, fifth and so on in the narration;
   - a **number**: made of ASCII digits only.

   A date is checked through its parts: `12 March 1897` gives the number `12`, the name `March` (unless it begins a sentence) and the number `1897`. Each checked word is taken once, at its first place in the narration.
3. **Where a word is found.** A word is **seen by a player** when it is a word of a value that at least one player may see (`viewers_of_value` is not empty), of any entity in the store, written as the state feed writes it (a list item by item), or of any player's line played in the save. It is **Storyteller-only** when it is a word of a value no player may see. It is **recorded** when it is a word of any value in the store, of this turn's brief, or of any player's line played in the save. Words are compared whole and case-sensitively, byte for byte.
4. **The flags.** A checked word that is Storyteller-only and not seen by a player is a `possible_leak`. A checked word that is not recorded is `unrecorded`. A word is in at most one flag. Each kind with at least one word gives one flag, holding its words in the order found, `possible_leak` first. A turn with no narration, and a turn with no brief, are not checked.
5. **In the session.** After the turn's `narration` line is saved, the flags are saved, one `flag` line each (BRIEF-S6-09), and given to a new listener member, added at the end of `TurnListener`:

   ```cpp
   // The narration check found words of `kind` ("possible_leak" or "unrecorded") in the narration
   // of turn `turn`, in the order found; called once for each kind found, after the narration is saved.
   std::function<void(int turn, const std::string& kind, const std::vector<std::string>& words)> on_flag;
   ```

   `TurnResult` gains, at its end, `std::vector<NarrationFlag> flags{};`, with

   ```cpp
   struct NarrationFlag {
       std::string kind;                 // "possible_leak" or "unrecorded"
       std::vector<std::string> words;   // in the order found
       friend bool operator==(const NarrationFlag&, const NarrationFlag&) = default;
   };
   ```

6. **Told to the Storyteller.** The part sent fresh each turn gains, at the end of its first text block (after the whispers), a section listing every flag line written since the save's latest `narration` line before the turn began, in log order:

   ```
   ## Told since the last turn
   - Turn 3: the narration check found words that may reveal a secret: Vienna, Sire
   - Turn 3: the narration check found words recorded nowhere: Lisbon
   ```

   With none, the section is left out. A resumed session finds the same lines in its save, so it sends the same part. BRIEF-S6-14 adds corrections to this section.
7. **On the wire.** `engine serve` sends, after the turn's `turn_end` copies, one message for each flag, in order: `{"type":"flag","turn":<n>,"kind":"<kind>","words":["<word>",…]}`, with no `viewer`, once. `play` prints, after a turn's narration, one line for each flag: `[For the host: turn <n>'s narration may reveal a secret: <words joined by ", ">]` or `[For the host: turn <n>'s narration names what is recorded nowhere: <words joined by ", ">]`.
8. **Status lines.** A new function in `include/engine/session.hpp`:

   ```cpp
   // The status lines `player` may see (design sections 15 and 17): status_lines (BRIEF-S6-08) for
   // `player` in `scene`, keeping each line whose value viewers_of_value says `player` may see.
   std::vector<StatusLine> visible_status(const Game& game, const Store& store, std::string_view player,
                                          std::string_view scene);
   ```

   `engine serve` adds `status`, a list of `{"label":…,"text":…}` from `visible_status` for the message's viewer, as the last field of `ready` (from the store and scene as the session starts or continues) and of `turn_end` (from the store and `Session::scene()` once the turn has ended). With no `[[status]]`, the list is empty, and it is still sent. `play` prints, after a turn's narration and its flags, `[<label>: <text> | <label>: <text> …]` when the player has at least one line, and the same line once before the first prompt; with none, it prints nothing.
9. **The thinker is told** not to write a status block: BRIEF-S6-10's instructions already say so, and nothing more is added.

## What is there now

- After BRIEF-S6-10 and BRIEF-S6-11, each turn's narration comes from the narrator's call, and the brief is saved with it; `TurnResult::brief` holds it.
- `include/engine/game.hpp` declares `status_lines` and `viewers_of_value`; `Game::status` holds the experience's status lines.
- `SaveWriter` writes `flag` lines (BRIEF-S6-09); `Session::resume` ignores them.
- `src/cli/serve.cpp` writes `ready` with `turn` as its last field, and `turn_end` with `turn`, `narration`, `budget` and `digest`.
- The part sent fresh each turn ends its first text block with the whispers of the turns in the window (BRIEF-S6-06).

## Interfaces you must honour

Existing members of `TurnListener`, `TurnResult` and `Session` keep their meaning. Every message keeps its fields and their order; `status` is added last. A `flag` names no viewer, as an `error` names none, and goes to no player: nothing in a player's copy of any message holds a flag's words.

## What to build

1. The check, the flags, their saving and the listener member (choices 1 to 5).
2. The section of the part sent fresh each turn (choice 6).
3. `flag` and `status` in `engine serve`, and both in `play` (choices 7 and 8).
4. The tests below. Every expected output of `engine serve` gains `status` in its `ready` and `turn_end` lines; change that and nothing else in them, here and in the expected output under `tests/acceptance/`, `client/tests/**` and `relay/tests/**`.

## Tests

Each new test is its own test executable:

1. **`session_narration_check`** (label `session`), on `tests/game/fixtures/made` or a copy of it in which Marcus's `allegiance` (Storyteller-only) reads `the Prince of Vienna`: a narration naming `Vienna` is flagged `possible_leak`; one naming `Lisbon`, which nothing records, is flagged `unrecorded`; `Marcus` and Wren's name, which players may see, are not flagged, nor is a capitalised word that begins a sentence or a quotation, nor a name the brief gives; a number in digits that no value holds is flagged; a word given in a player's line is not; each flag is saved against its turn in order, given to `on_flag` and to `TurnResult::flags`; the next turn's fresh part holds the section of choice 6, and the turn after it does not; and a resumed session sends the same section.
2. **`session_status`** (label `session`), on `tests/game/fixtures/sessions` (BRIEF-S6-08): `visible_status` gives Wren Hunger, Clan, Night and Scene but not Marcus's attitude, and Ash the same with Ash's values; after an action changes Wren's hunger and moves the scene, the lines follow.
3. **`cli_serve_flags_status`** (label `cli`): a fixture test case served with `--scripted` sends one `flag` with no `viewer` after the `turn_end` copies, and each player's `ready` and `turn_end` hold their own status lines and no line they may not see.
4. **`cli_play_flags_status`** (label `cli`): `play` on a one-player fixture prints the status line before the first prompt and after each turn, and a flag line after a flagged turn.

Every existing test must pass, changed only as "What to build" allows.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**`; and, only for the new `status` field, the expected output under `tests/acceptance/`, `client/tests/**` and `relay/tests/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly four more tests than `main` had when you started; and `engine test` passes every test case of each sample with the same state digests as before.

## Out of scope

- Holding narration back until the check passes, or rewriting it (D-088, stage 7).
- Showing flags and status lines in the client and the relay's page (BRIEF-S6-15 and BRIEF-S6-16); they ignore what they do not know until then.
- Corrections, which this brief's section in the fresh part will also carry (BRIEF-S6-14).
- Numbers written as words, and names in languages that do not capitalise them.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. For test 1, each narration checked and the flags it gave.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
