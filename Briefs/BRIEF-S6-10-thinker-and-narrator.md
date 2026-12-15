Revision: 1

# BRIEF-S6-10: The thinker and the narrator

## Goal

Split every turn into two roles, as design section 10 describes:

1. the **thinker**, the Storyteller as it plays now, which reads the context, makes the tool calls and, last, hands over a brief through a new built-in tool, `engine.narrate`;
2. the **narrator**, called once after the thinker, which writes the turn's narration from the brief alone and calls no tools.

The session gains a backend for each of three roles (thinker, narrator, summary), so that each can later run on its own model; test cases gain a `narrator` key for the narrator's canned reply; and every existing test case and test with scripted turns is converted, mechanically, so that it checks what it checked before.

## Where this brief sits

Phase 3 of stage six. It starts once BRIEF-S6-08 (the `narrator` text in `experience.toml`) and BRIEF-S6-09 (the save's `brief` line and the narrator's `usage` line) are merged, and nothing runs beside it. BRIEF-S6-11 then gives each role its own model on the command line.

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
- **Brief:** the notes the thinker hands over through `engine.narrate` for the narrator, which the engine writes out with lines of its own first (design section 10).
- **Role:** one of the three parts a model plays in a session: the thinker, the narrator and the summary. From this brief the session holds a backend for each.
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

From design section 10, "What the engine decides and what the model decides":

> **Two calls a turn, from stage six** (D-081). Each turn is played by the model in two roles. The **thinker** is the Storyteller as stages one to five had it: it reads the context, calls actions and tools, and decides what happens. The **narrator** writes what the players read, from a **brief** that the thinker hands over, and calls no tools. A turn runs like this:
>
> 1. The engine sends the thinker the context (section 14) and the tools available.
> 2. The thinker replies with tool calls, and with text that no player sees.
> 3. For each tool call, the engine checks the arguments against the action's declared parameters. If they do not fit, the call is rejected and the reason is returned to the thinker, which may try again up to a retry limit.
> 4. For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.
> 5. The engine returns the outcome to the thinker, which may call again. Steps 2 to 5 repeat until the thinker hands over its brief through the built-in tool `engine.narrate`.
> 6. The engine writes the brief: its own lines first, then the thinker's fields (below).
> 7. The engine calls the narrator with the brief. The narrator's reply, streamed to the players as it arrives, is the turn's narration.
>
> Before stage six, one model played both parts: it narrated in the same replies that made its tool calls, and steps 6 and 7 did not exist.
>
> The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema. A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.
>
> Besides the ruleset's actions, the engine offers the thinker tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes; from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17); and from stage six three more. `engine.create` makes an entity of a kind whose schema allows it (section 8, D-075), taking `kind`, `name` and `values`. `engine.look` returns cards and changes nothing (section 14, D-077). `engine.narrate` hands over the brief and ends the thinker's part of the turn (D-081). Each is checked like any other call, and a rejected call counts towards the retry limit, except a look-up, which changes nothing (D-091, item 3).
>
> The cost of this design is several exchanges with the model in a busy turn, and from stage six one more call, the narrator's, in every turn. Players wait through the thinker's whole part of the turn, its tool calls included, before the first narrated word arrives; how long that is has still to be measured (D-081's facts to verify).
>
> **The brief** (D-081; D-091, item 16). `engine.narrate` takes the thinker's notes in fixed fields:
>
> | Parameter | Kind | Meaning |
> |---|---|---|
> | `beat` | text | what happens, in notes rather than prose; required |
> | `spoken` | list of texts | each line spoken, as "Name says: …", with what it means and any key phrase to use word for word |
> | `subtext` | text | what lies under the surface, the only place the narrator may draw an interpretation from |
> | `never` | list of texts | what the narration must never do or say |
>
> The engine writes the brief's first lines itself, from the store and the turn, so that no model restates what the store already holds exactly: **Scene**, the current scene's ID and the value its schema names as its index line; **Present**, each person the scene references, with the pronoun and voice its kind's schema names (a person with no pronoun is shown with none); **Player**, the player's line, beginning with their character's ID when there are two or more player characters; and **Results**, each action applied in the turn, with its name and the result its script returned. The thinker's fields follow under the headings Beat, Spoken, Subtext and Never. `engine.narrate` is handled after every other call in its reply, and once it is accepted the thinker is not called again in that turn. A thinker that ends a reply with no tool call and no brief is asked once more, within the turn's limit of model calls; if it still hands over none, the turn ends with a notice of kind `no_brief` and no narration, and the actions already applied stand (D-029). The turn's limit of 8 model calls counts the thinker's calls; the narrator's call, like a summary call, is outside it. Claude Opus 5.5 and Claude Fable 5.2 both refuse a request that forces the model to call a particular tool (Anthropic's documentation, checked on 2026-12-14), so the engine cannot simply insist on `engine.narrate`.
>
> **The narrator** calls no tools and sees only what the brief gives it (section 14). Its built-in instructions hold the rules the model tests found to work: spoken words in double quotes; interpretation only where Subtext gives it; nothing added that the brief does not give, no loyalty, debt, past, knowledge or want; and the player's character never made to speak, act or feel. The experience's `narrator` text, the table's style (person, tense, spelling, how a beat ends), follows them (section 7). The thinker's own text is never passed on to the narrator or to any player. The brief and the thinker's text are saved, seen by the Storyteller only (section 9); the window of recent turns carries what the players saw, their lines and the narration (section 14).
>
> **What the engine's instructions say, and what the experience's say** (D-091, item 10). The engine's built-in instructions describe only the engine's own mechanisms: cards and the look-up, secrets and whispers, the brief, the opening and closing turns, and corrections. How to run the game is the experience's: naming who is present when a scene opens, recording an oath in the words spoken and asking before a beat breaks one, giving every newly named person a card at once, and a test of a good beat (what the player wants, what they need, and the barriers between them) go in the `storyteller` text, where a table can change them without rebuilding the engine; the narrator's style goes in the `narrator` text.

From design section 11, "The model interface":

> **Streaming.** To **stream** a reply is to pass its text on piece by piece as the provider produces it, instead of all at once at the end. The call still blocks until the whole reply has arrived and still returns the whole `Response`, so everything that works from the whole reply (tool calls, token counts, the save, the summary, the budget) works as in stage two. The text function is the only addition. It receives the text of the reply's text blocks only, never reasoning or tool calls; the pieces of one reply, joined in order, are exactly its text; each piece is whole UTF-8 characters; and the backend calls it on the calling thread before `complete` returns. It is a parameter that may be empty rather than an argument with a default value, because a default argument on a virtual function is chosen by the caller's static type and not by the backend. The session passes a function only for the calls whose text is narration, and only when a front-end is listening (section 15): from stage six, the narrator's call alone. The thinker's calls are never streamed, since no player sees their text, and a summary call is never streamed, since its text is the summary. When a reply is refused, or the backend fails part-way through it, some of its text may already have been passed on; the session then tells the front-end to discard that reply's text.

> **A backend for each role, from stage six** (D-081; D-091, item 11). The session holds one backend object for each of three **roles**: the thinker, the narrator and the summary. Each is configured, when the program starts, with its own model, its own **effort** (a setting by which the provider's newer models trade depth of reasoning against the tokens it costs) and its own limit on the length of a reply (section 13). So the interface does not change (R-2), and a test gives each role a scripted backend of its own (section 12). The experience names no model: which model runs is the host's choice, made with their key, their costs and their account's data retention in view. The defaults are Claude Opus 5.5 at `medium` effort for the thinker and the summary, which is how a turn ran before stage six, and Claude Opus 5.5 at `low` for the narrator, the setting the model tests found best. The Anthropic backend sets `effort` on every request, so no model runs at a level nobody chose. The default limit on a reply rises from 4,096 tokens to 16,000 for the thinker and the narrator, because these models always reason before they answer, and the reasoning counts against the limit; a summary's stays at 1,024. How often 16,000 still cuts a reply short is counted by the live check (D-091's facts to verify). A summary run on a different model from the thinker cannot read the thinker's cached system text, since a cache belongs to one model.

From design section 12, "Determinism and testing":

> **Test cases from stage six** (D-081, D-083, D-084; D-091, item 14). A turn's `model` holds the thinker's canned replies, which end with a call to `engine.narrate`, and a new key, `narrator`, holds the narrator's canned reply; a summary call's reply stays under `summary`, as in stage two. A turn may instead be a correction, with `correct` naming a turn and a note, followed by the replay's canned replies when the correction rewrites the latest turn; or a closing, with `close = true`. An experience with opening turns gives the opening's canned replies in an `[opening]` table. A rewrite rewinds the dice to the turn's start, so in a test case with a list of dice the list's position is rewound too, and the replay draws the same dice in the same order (D-084).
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
>
> Every sample test case with scripted turns changes in stage six, since its final canned reply becomes a call to `engine.narrate` with a `narrator` reply beside it: 14 files across the two samples and the acceptance tests, mechanically. What each test checks does not change.

From design section 13, "Validator and command-line tooling":

> **Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:

From design section 14, "Context and cost":

> The narrator's call carries none of this: only the narrator's standing instructions, the experience's `narrator` text and the brief (section 10, D-081). A summary call carries the summary so far and the turns being folded.

From design section 15, "The front-end API":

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

> | Kind | Sent when | Text today |
> |---|---|---|
> | `refused` | the model refused; its reply is dropped | The Storyteller could not continue this turn. |
> | `cut_short` | a reply hit the length limit; its text is kept | The Storyteller's reply was cut short. |
> | `model_unreachable` | a model call failed | The Storyteller could not be reached: (the reason) |
> | `too_many_rejected` | more of the model's calls were rejected than the retry limit allows | Too many of the Storyteller's requests were refused; the turn has ended. |
> | `too_many_calls` | the turn reached its limit of model calls | The Storyteller made too many requests in one turn; the turn has ended. |
> | `summary_failed` | the summary call failed, was refused or gave no text | The story so far could not be summarised; earlier turns are sent in full this turn. |
> | `budget_spent` | the session's ceiling stopped a call | The session's model budget is spent: the Storyteller cannot be called again until the budget is raised. |
> | `no_brief` | from stage six: the thinker handed over no brief, even when asked again; the turn ends without narration | The Storyteller could not finish this turn. |
> | `rewrite_failed` | from stage six: a rewrite of the latest turn could not finish; the original turn stands, and the correction is recorded | The turn could not be replayed; it stands as it was, and the correction is recorded. |

From design section 17, "Visibility and secrets":

> **Guarding narration, from stage six** (D-081, D-082). Narration is heard by every player, and the engine cannot control the model's words, so stage six adds three guards, none of which holds narration back.

> - **The narrator sees only the brief** (section 10). A secret reaches the narration only if the thinker writes it into the brief; a narrator cannot reveal what it was never shown.
> - **The side channels are closed.** Both leaks the chronicle behind `docs/storyteller-lessons.md` logged came through asides and rules brackets, not the story itself. So status lines come from the store, not from the model's memory (section 15, D-085); each card gathers its Storyteller-only values in one marked part; the engine's instructions forbid rules brackets and asides that carry hidden material, and tell the narrator to add no loyalty, debt, past, knowledge or want that its brief does not give.
> - **Each narration is checked after it is sent.** With no model call, the engine lists the words in the narration that look like names (a word beginning with a capital letter that does not begin a sentence or a quoted line), its numbers written in digits, and its dates. It flags as a **possible leak** any such word found in a value that only the Storyteller sees and nowhere a player may see; and as **unrecorded** any found nowhere in the store, the brief or the players' own lines, such as a home town the brief never gave. Flags go to the host as a `flag` message (section 15), are recorded against the turn as candidate corrections (section 9), and are named to the Storyteller in the next turn (section 14). The check catches names and figures, not paraphrase; ordinary capitalised words give false alarms; and it suits English and other languages that capitalise names. How much it catches of the slips the model tests flagged has still to be measured (D-082's facts to verify). Holding narration until the check passes, with one rewrite, is deferred to stage 7 (D-088).

### Two changes to the approved design, awaiting approval

This brief is put to the project's owner with two changes to section 10, both in how the engine writes its own lines of the brief. If they are not approved, this brief will be reissued before it is built. Do not start until the brief you hold says it is approved.

1. **Present.** Section 10 says the Present line lists "each person the scene references". The context's "present" (section 14) is the scene, what it references directly, and every player character; the narrator most needs the player characters' pronouns, since it narrates them in every turn. So Present lists every present entity, in the order of section 14, whose kind's schema names a `pronoun` or a `voice` value, the player characters included.
2. **Results.** Section 10's V5 check shows a Results line in words (`action.check: passed, 3 successes, Hunger dice 6 and 4`). The engine cannot turn an arbitrary script's result into words without knowing the rules system, so the line is the action's ID and its result exactly as the `action` message carries it, as JSON (`action.check: {"bestial":false,"critical":false,"difficulty":2,"hunger":[6,4],"messy":false,"normal":[7,2,9],"passed":true,"successes":3,"total_failure":false}`, as the sample's `action.check` returns it).

### Choices already made for this brief

These are fixed here, so that later briefs can rely on them. They are not yours to change:

1. **A backend for each role.** In `include/engine/session.hpp`:

   ```cpp
   // The backend each role uses (design section 11, D-081). None may be null; two or all three may
   // be the same backend, which then answers their calls in the order the session makes them.
   struct ModelRoles {
       ModelBackend* thinker = nullptr;   // plays the turn: reads the context, calls tools, hands over the brief
       ModelBackend* narrator = nullptr;  // writes the narration from the brief alone
       ModelBackend* summary = nullptr;   // folds old turns into the summary
   };
   ```

   `Session` gains a constructor and a `resume` that take `ModelRoles` in place of `ModelBackend&`, with the other parameters as now; each throws `std::invalid_argument` (`the <role>'s backend is missing`) for a null pointer. The existing constructor and `resume` keep their signatures and give all three roles the one backend.
2. **Reply limits.** `SessionOptions::max_tokens` becomes the thinker's limit and its default rises from 4096 to 16000; `narrator_max_tokens`, default 16000, is added at the end of `SessionOptions` and checked as `max_tokens` is (`narrator_max_tokens must be at least 1, not <n>`); `summary_max_tokens` stays 1024.
3. **`engine.narrate`.** Always offered, placed last among the tools, after `engine.look`. Its input schema, through `ToolDef::input_schema`:

   ```json
   {"type":"object",
    "properties":{"beat":{"type":"string"},
                  "spoken":{"type":"array","items":{"type":"string"}},
                  "subtext":{"type":"string"},
                  "never":{"type":"array","items":{"type":"string"}}},
    "required":["beat"],
    "additionalProperties":false}
   ```

   Its description is exactly:

   > Hand over this turn's brief, once, after every other call of the turn: the narrator writes what the players read from the brief alone and sees nothing else. 'beat': what happens, in notes rather than prose. 'spoken': each line spoken, as "Name says: ...", with what it means and any key phrase to be used word for word. 'subtext': what lies under the surface, the only place the narrator may take an interpretation from. 'never': what the narration must never do or say. Nothing a player must not learn belongs in the brief.

4. **Its checks**, each a rejection with the reason, counted towards the retry limit, in this order: a parameter other than the four (`unknown parameter '<name>'`); no `beat` (`missing parameter 'beat'`); `beat` or `subtext` not a JSON string (`parameter '<name>': expected a text`); `beat` empty once spaces are trimmed (`parameter 'beat': the beat is empty`); `spoken` or `never` not an array of strings (`parameter '<name>': expected a list of texts`), or holding an item empty once spaces are trimmed (`parameter '<name>': an item is empty`). An empty `subtext`, and an empty list, are accepted and leave their section out.
5. **Handling.** A reply's calls are handled in their order, except that the calls to `engine.narrate` are handled after all the others. The first one accepted ends the thinker's part of the turn: it gets no tool result, it is not in `TurnResult::call_results`, and it counts as neither applied nor rejected; any call to `engine.narrate` after it in the same reply is ignored. A rejected one gets its rejection as a tool result, as any rejected call does. When the reply's rejections pass the retry limit, the turn ends as now with `too_many_rejected`, and no brief is handled.
6. **Asked once more.** When a thinker's reply stops as finished with no tool call (and so no brief), the engine appends that reply and then a user message holding one text block, exactly `Hand over this turn's brief with engine.narrate.`, and calls the thinker again, within the turn's limit of model calls. This happens at most once in a turn; a second such reply ends the thinker's part with a notice of kind `no_brief` (text `The Storyteller could not finish this turn.`), added at the end of `NoticeKind`, and no narration.
7. **The thinker's other stops.** Paused: as now, its reply is kept in the request and the thinker called again. Refused: as now, a `refused` notice and the turn ends; nothing was streamed, so no discard. Cut short: a `cut_short` notice, the reply's calls are not handled, and the turn ends with no brief and no `no_brief` notice. A failed call: `model_unreachable` as now. The limit of model calls and a spent budget end the thinker's part as now. In every case that ends with no brief, the narrator is not called and the narration is empty; the actions already applied stand.
8. **The brief**, written by the engine, each line ending in a line feed:

   ```
   Scene: scene.elysium_gate: The gate of Elysium, in the rain
   Present:
   - character.marcus (he; clipped, formal)
   - character.wren (she)
   - character.ash
   Player: character.ash: I let my senses open and study the gatekeeper.
   Results:
   - action.sense: {"passed":true,"successes":2}

   Beat:
   <beat>

   Spoken:
   - <each item of spoken>

   Subtext:
   <subtext>

   Never:
   - <each item of never>
   ```

   - `Scene:` the current scene's ID, then `: ` and the text of the value its kind's schema names as `index`, cut and cleaned as an index line is (BRIEF-S6-06, choice 3), when the kind names one and it is not empty.
   - `Present:` one line for each present entity (BRIEF-S6-06, choice 2) whose kind's schema names a `pronoun` or a `voice` value, in that order: `- <ID>`, then, in brackets and joined by `; `, the pronoun's and then the voice's text as a card writes them, each left out when its kind does not name it or it is empty; no brackets when both are left out. With no such entity, the line is `Present: none`.
   - `Player:` the player's line, as the window holds it: beginning with `<ID>: ` when there are two or more player characters.
   - `Results:` one line for each call to an action applied in the turn, in order: `- <action ID>: <the result exactly as AppliedAction::result_json holds it>`. With none, the line is `Results: none`. Writes through `engine.set_value`, whispers, look-ups and entities made with `engine.create` are not results.
   - Then a blank line, and the thinker's fields under `Beat:`, `Spoken:`, `Subtext:` and `Never:`, each section followed by a blank line except the last; a section with nothing in it is left out.
9. **The narrator's call.** Made once, after the thinker hands over a brief, unless the session's ceiling has been reached (then a `budget_spent` notice, as for any call, and no narration). Its request: `system` is the narrator's instructions below, then, when `Game::narrator` is not empty, a blank line, `## The table's style`, a line feed and that text; `messages` is one user message holding the brief as one text block; `tools` is empty; `max_tokens` is `narrator_max_tokens`. The narrator's instructions are exactly:

   ```
   You are the narrator of a tabletop role-playing game. Write what the players read for this turn from the brief below, and from nothing else.

   - Put every spoken line in double quotes, and keep each key phrase the brief gives word for word.
   - Take an interpretation, of a look, a pause or a tone, only from Subtext.
   - Add nothing the brief does not give: no person, place, name, number or date, and no loyalty, debt, past, knowledge or want.
   - Never make a player's character speak, act, think or feel: end where their choice begins.
   - Write no rules brackets, no asides, no dice and no status block.
   - Do nothing that Never forbids.
   ```

10. **The narrator's reply.** It is streamed when the listener has `on_text`, as reply number one more than the thinker's calls in the turn (`TurnResult::model_calls + 1`). Finished, paused or cut short: its text is the narration, with a `cut_short` notice when cut short. Refused: a discard if any of it was streamed, a `refused` notice, and no narration. A failed call: a discard if any was streamed, `model_unreachable`, and no narration. A tool call in its reply is ignored. Its tokens count towards the session's total and `TurnResult::tokens_used`, logged as a usage line of call `narrator`; it is not counted in `TurnResult::model_calls` or the turn's limit of model calls, and it does not change the last reported figure from which the next turn's context is estimated. That estimate now also adds the previous turn's narration as text added since, since the thinker never wrote it.
11. **What is saved**, in this order after the thinker's lines: one `brief` line (BRIEF-S6-09) whenever the thinker was called at least once, holding the brief (empty when none was handed over) and the thinker's text, the texts of its replies, those that are not empty, joined by a blank line, made valid UTF-8; then the narrator's `usage` line, if it was called; then the `narration` line, as now. `resume` ignores `brief` lines, and counts a `narrator` usage line in the session's total but not as the last reported figure. `TurnResult` gains, at its end, `std::string brief{};` and `std::string thinker_text{};`, as saved.
12. **The thinker's instructions.** In the system text, the first part of `## How to act` (before the part BRIEF-S6-06 rewrote) becomes exactly:

    > You run the game, and a narrator writes what the players read. Anything the rules decide, ask the engine for with a tool call; never invent dice or results. If a tool call is rejected, read the reason and try again or work around it. No player reads your own text. When the turn's other calls are done, call engine.narrate once, with the brief: the narrator sees the brief and nothing else, so give it everything the narration needs and nothing a player must not learn. Write no rules brackets, asides or status block.

13. **Test cases.** A turn gains `narrator`: a text, or a table with `text` and optionally `stop` (`refused`, `paused` or `max_tokens`), `input_tokens` and `output_tokens`, as a canned reply of `model` is read, but with no `call` or `args`. Problems, at the key: a `call` or `args` in it (`'narrator' must not hold a call`); and a `narrator` on a turn none of whose `model` replies calls `engine.narrate` (`'narrator' needs a call to engine.narrate in 'model'`). `engine test` gives each role its own scripted backend and queue, filled turn by turn as now (the thinker's from `model`, the narrator's from `narrator`, the summary's from `summary`). The thinker's failure words stay as they are (`the engine asked the model for more replies than the test gives`, `<n> canned replies were not used`); the narrator's are `the engine asked the narrator for more replies than the test gives` and `<n> canned narrator replies were not used`. `engine serve --scripted` queues each role's replies separately, in file order (design section 13).
14. **The conversion** of every test case with scripted turns, and of every test in `tests/session` and `tests/cli` that scripts replies, so that each checks what it checked before:
    - a turn whose last canned reply is text with no `stop`: that reply becomes `{ call = "engine.narrate", args = { beat = <its text> } }` (with its token figures, if any), and the turn gains `narrator = <the turn's narration as it is today>`, which is the text of every kept reply joined by a blank line;
    - a turn whose last canned reply has `stop = "refused"` or `stop = "max_tokens"`: an `engine.narrate` call with that text as its `beat` is put before it, and the reply itself moves, with its `stop` and token figures, to `narrator`, so that the refusal or the cut falls on the narration as it does today;
    - every other turn (one that ends on a call, because the limit of calls or of rejections ends it, or because its replies run out) is left as it is.

    The state digests do not change. What does change, and may be changed in expected output: thinker replies are no longer streamed, so their `text` and `discard` messages go; narration is numbered one past the thinker's calls; the tools sent now end with `engine.narrate`; the reply limit sent is 16000; and token totals gain the narrator's figures where a test gives them. Change nothing else, and list every changed file in your report with the kind of change.
15. **The samples.** In `examples/v5_sample/experience.toml` and `examples/v5_coterie/experience.toml`, the sentences of `storyteller` about how to write (person, tense, length, how a reply ends) move to a new `narrator` text, and `storyteller` keeps the rest; neither sample gains `[session]` or `[[status]]`. Their rules are not touched, so the coterie's rules stay byte-identical to the sample's.

## What is there now

- `Session::play_turn` (`src/session/session.cpp`) runs one model loop: each reply's text is kept as narration, streamed through `on_text` with the reply's number, and its tool calls are handled by `handle_call`; the turn's narration is the kept texts joined by a blank line. The session holds one `ModelBackend&`, which also makes the summary call.
- `src/session/prompt.cpp` builds the system text, the part sent fresh each turn and the tool definitions (`tool_defs`); BRIEF-S6-06 added `engine.look`, cards and the present entities, and BRIEF-S6-07 the second cache point, inside the Anthropic backend.
- `src/cli/test_case.cpp` reads test cases (`TestTurn`, `read_reply`); `src/cli/test_runner.cpp` pushes each turn's replies into one scripted backend; `src/cli/serve.cpp` queues every turn's summary and model replies into one backend for `--scripted`.
- `Game::narrator` (BRIEF-S6-08) holds the `narrator` text; `SaveWriter` (BRIEF-S6-09) writes `brief` lines and `usage` lines of call `narrator` (`LogRecord::narrator_call`).
- Test cases with scripted turns: 12 in the samples and 2 under `tests/acceptance/agents/`, and the many fixtures under `tests/cli/fixtures/`.

## Interfaces you must honour

`ModelBackend`, `Request` and `Response` do not change. The existing `Session` constructor, `resume` and `play_turn` keep their signatures. `TurnListener` does not change: the narrator's pieces go through `on_text` as narration always has. The API's messages do not change shape: the thinker's text is never sent, and narration arrives as before, from the narrator's call. A front-end that read protocol 3 before this brief reads it after.

## What to build

1. `ModelRoles`, the new constructor and `resume`, and the reply limits (choices 1 and 2).
2. `engine.narrate`, its checks and handling, the asked-once-more rule, the brief, the narrator's call and what is saved (choices 3 to 12).
3. The test-case key, the per-role queues in `engine test` and `engine serve --scripted` (choice 13).
4. The conversion and the samples' `narrator` texts (choices 14 and 15).
5. The tests below.

## Tests

Each new test is its own test executable, with the label of its part:

1. **`session_thinker_narrator`** (label `session`), on the coterie with three scripted backends: a turn whose thinker calls `action.sense` and `engine.whisper` and then `engine.narrate` with all four fields, and whose narrator replies; the narration is the narrator's text; `on_text` receives the narrator's pieces alone, as reply 3; the narrator's request holds the system text of choice 9 with the coterie's style, one user message holding exactly the brief of choice 8 (Present listing Marcus with his pronoun and voice and both player characters, Results holding the check's result), no tools, and `max_tokens` 16000; the save holds the `brief` line with the thinker's text and the narrator's `usage` line; neither the thinker's text nor the whisper's text is in the narrator's request or the narration; and a resumed session has the same total of tokens and makes the same next request as one that never stopped.
2. **`session_narrate_checks`** (label `session`): each rejection of choice 4 with its reason, counted towards the retry limit; `engine.narrate` handled after a later call in the same reply; a second `engine.narrate` in a reply ignored; a reply with no tool call asked once more with exactly the message of choice 6, then a brief handed over; a second such reply ending with `no_brief` and no narrator call; a thinker cut short ending with `cut_short` alone; a narrator refused part-way (discard, `refused`, empty narration) and unreachable; the session's ceiling reached by the thinker's calls, so that the narrator is not called; and the eighth thinker call ending the turn with `too_many_calls`, the narrator's call not counted.
3. **`session_roles`** (label `session`): a summary call goes to the summary backend, the thinker's calls to the thinker's and the narrator's to the narrator's; the single-backend constructor answers them from one queue in the order made; a null backend is refused with its words.
4. **`cli_test_narrator`** (label `cli`): a fixture test case with `narrator` as a text and as a table passes; each problem of choice 13 is printed with file, line and column; a turn missing its narrator reply, and one with a narrator reply left over, fail with the narrator's words.
5. **`cli_serve_narrator`** (label `cli`): `engine serve --scripted` on a converted sample test case sends the narration's `text` messages numbered one past the thinker's calls, none for the thinker's replies, and ends on the digest `engine test` prints.

Every existing test must pass, changed only as choice 14 allows.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**`; the test cases and `experience.toml` of `examples/v5_sample` and `examples/v5_coterie`; the test cases under `tests/acceptance/agents/` and the expected output under `tests/acceptance/`; and, only where the split changes what they expect, the expected output of `client/tests/**` and `relay/tests/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate examples/v5_sample
./build/engine validate examples/v5_coterie
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly five more tests than `main` had when you started; `validate` exits 0 on each sample; and `engine test` passes every test case of each sample with the same state digests as before this brief.

## Out of scope

- A model, an effort and a reply limit chosen for each role on the command line (BRIEF-S6-11); the CLI keeps one backend, given to all three roles.
- The narration check and status lines (BRIEF-S6-12); opening, closing and corrections (BRIEF-S6-13 and BRIEF-S6-14).
- Holding narration back for any check (D-088, stage 7).
- Any change to `client/` or `relay/` code.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns), with, for each converted test case or expected output, which kind of change of choice 14 it took.
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The brief and the narrator's request that test 1 checks, as text.
4. The samples' new `narrator` and `storyteller` texts.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
