Revision: 1

# BRIEF-S6-18: The V5 starter

## Goal

Write `examples/v5_starter`: a blank V5 experience, for one player, that opens on a session zero in which the Storyteller and the player build the world and the player's character, played in the engine, and then plays on in the world it made. It holds the practices of running a game in its Storyteller text and the table's style in its narrator text, and it passes `validate --strict` with no warning.

## Where this brief sits

Phase 5 of stage six. It starts once phase 4 (BRIEF-S6-15 and BRIEF-S6-16) is merged, and runs in parallel with BRIEF-S6-17 (two new warnings), which owns different files. BRIEF-S6-19 follows both and adds the acceptance tests that hold the starter to this brief.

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
- **Session zero:** a scene in which the Storyteller and the player build the world and the player's character before play begins (design section 16).
- **Rouse Check:** in V5, one ten-sided die rolled when a vampire wakes or uses the blood: on a 5 or less, their Hunger rises by one.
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

> **Session zero, from stage six** (D-086). An experience may open on a **session zero**: a scene in which the Storyteller and the player build the world and the player's character before play begins, as many tables do. The engine needs nothing for it beyond entities made in play (section 8): the people, places and facts the session zero settles are made with `engine.create`, and the player's character is filled in by a pack action for character creation, whose script checks what is spent. Play then continues on the same save, in the world it made. `examples/v5_starter` is such an experience: a blank V5 starter whose first scene is a session zero (section 2, phase 5). Its rules start from the sample's ruleset and add the character-creation action, the chronicle entity that holds the current scene and the night, and kinds for promises in the words spoken, clocks (Storyteller-only for secret ones), rumours, rulings and session records (D-091, item 6). Its Storyteller text holds the running practices and the test of a good beat (section 10), and its characters carry wants and needs (the user's second principle), seen by the Storyteller only and first written at session zero (D-091, item 17). The world it makes lives in the save, not the files, so a chronicle played on it stops at the first change to its files until stage 7 (section 9, D-092).

> **Sessions, from stage six** (D-083). A **session** is one sitting of play, from its opening to its closing. An experience that has sessions names them in `experience.toml`'s `[session]` table (section 7): an opening action, a closing action, and the kind of entity each session's record is made as. Without the table, play runs as before stage six: no opening or closing turn, no session record, and a summary that covers the whole save.

> - **Opening.** When a session begins, the engine runs the opening action with no model call: for V5, the Rouse Check on waking, and for any pack its housekeeping and cheap background systems (section 6). It then plays an opening turn of its own, which answers no player's line: the thinker is told to open with the date, the time, what is due and a short recap of the last session, whose record's card it is given (section 14), and the narrator narrates it to every player. So the opening turn is the "previously on" for the whole table, and no recap call is needed for each player.
> - **Closing.** A front-end asks for the closing with `close` (section 15); in `play` the player types `/close`. The engine runs the closing action with no model call, then plays a closing turn: the thinker is told to give out awards, move offstage threads, review the entities made in the session and mark those to fade (section 14), and make the session's record with `engine.create`, from the running summary. The session then ends, and the engine exits as when its input closes. If the thinker made no record, the running summary is kept rather than emptied, so the next session starts from it, and nothing of the session is lost.
> - **A run is not a session.** A session usually spans one run of `play` or `serve`. Ending the engine's input without `close` still ends the run, as before, but leaves its session open: no closing turn is played and no record is made. The next run on that save continues the open session, with no opening turn and its summary as it was. Only a run that starts a new save, or continues one whose last session was closed, opens a new session.
> - **With the budget spent.** When the session's ceiling has been reached, an opening or closing turn still runs its action, which needs no model, and is recorded with no narration, as any turn is then (section 15).

From design section 10, "What the engine decides and what the model decides":

> **What the engine's instructions say, and what the experience's say** (D-091, item 10). The engine's built-in instructions describe only the engine's own mechanisms: cards and the look-up, secrets and whispers, the brief, the opening and closing turns, and corrections. How to run the game is the experience's: naming who is present when a scene opens, recording an oath in the words spoken and asking before a beat breaks one, giving every newly named person a card at once, and a test of a good beat (what the player wants, what they need, and the barriers between them) go in the `storyteller` text, where a table can change them without rebuilding the engine; the narrator's style goes in the `narrator` text.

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

From design section 14, "Context and cost":

> **Keep, or let fade** (D-091, item 15). Nothing made in play is deleted, since once it exists in the story it is so. In the closing turn (section 16) the Storyteller reviews the entities made in that session and marks those not worth carrying forward, through the boolean value their kind's schema names as `fade`. A marked entity leaves the index, so it no longer costs every call, and is still found by look-up.

From design section 18, "Authoring with several agents" (the warnings the starter must not give):

> | Warning | Given for |
> |---|---|
> | nothing refers to this entity | an entity that no other file names: in a reference value, in a list, as `start`, in `players`, or as the name of a schema value (as each trait is named on characters). Test cases do not count |
> | no action uses this script | a script that no action's file names |
> | no test case calls this action | an action that no test case's canned replies call |
> | empty text | a text value written as empty, or as spaces only, in an entity's file or an action's file. Schema files are skipped, since their text values are declarations (a default of `""` is often meant) |
> | no owner | an entry at the top level of the experience that the owners table does not name |
> | names no entity | from stage six: a word shaped like an ID (`kind.name`, whose first part is a kind the schema declares) in the `storyteller` or `narrator` text, or in a text value, that names no entity, such as a ruling that points at a card that has gone (D-091, item 9) |
> | no pronoun | from stage six: an entity of a kind whose schema names a `pronoun` value, with that value left out or empty; such a person is shown in the brief with no pronoun (D-091, item 17) |

### What the engine offers, as built in phases 1 to 4

- Schema keys (BRIEF-S6-01): at a kind's top level `creatable`, `index` (a value's name, or `false`), `pronoun`, `voice`, `fade` (a boolean value's name) and `seen_through` (a list value's name on the player characters); on a value `alias`, `max_length` and `max_items`.
- `experience.toml` (BRIEF-S6-04, BRIEF-S6-08): `scene = { of, value }`, `narrator`, `[session]` (`opening`, `closing`, `record`) and `[[status]]` (`label`, `of`, `value`).
- Built-in tools: `engine.set_value`, `engine.create`, `engine.look`, `engine.narrate` (and `engine.whisper` in group play). Scripts may call `engine.create`.
- Test cases (BRIEF-S6-10, BRIEF-S6-13, BRIEF-S6-14): `narrator`, `[opening]`, `close = true`, `open = true` (with `resume = true`), `correct`.

### Choices already made for this brief

These are fixed here, so that BRIEF-S6-19, `LIVE_CHECK.md` part 6 and the project's owner can rely on them. They are not yours to change:

1. **Its shape.** One player character, `character.player`; the start scene `scene.session_zero`; the chronicle entity `chronicle.main`, whose `scene` value is the current scene (`scene = { of = "chronicle.main", value = "scene" }`); `[session]` with `opening = "action.wake"`, `closing = "action.dawn"` and `record = "session_record"`; an owners table naming an owner for every top-level entry (`rules`, `setting`, `scenes`, `characters`, `table`, `lint.toml`), as the sample's does.
2. **The rules** start as a copy of `examples/v5_sample/rules/` (its schema, traits, actions, scripts and test cases) and then change on purpose; nothing keeps them identical to the sample's. They add:
   - **`chronicle`**: `scene` (a reference, writable by the Storyteller), `night` (an integer from 1, default 1), `date` (a text the Storyteller may write, such as `Friday 3 March 2028`), `time` (a text `HH:MM`, default `19:00`), and `dusk` and `dawn` (texts `HH:MM`, defaults `19:00` and `06:30`);
   - **`person`**, the kind of every non-player character made in play: `creatable`; `index = "epithet"`; `pronoun = "pronoun"`; `voice = "voice"`; `fade = "faded"`; values `name`, `epithet` (with `max_length = 120`), `pronoun`, `voice`, `clan`, `want` and `need` (both seen by the Storyteller only), `notes` (`max_length = 400`), `faded` (a boolean, default false), and an `alias` list of texts;
   - **`character`** gains `pronoun`, `voice`, `want` and `need` (the last two seen by the Storyteller only), `created` (a boolean, default false), and the schema keys `pronoun = "pronoun"` and `voice = "voice"`;
   - **`promise`**: `creatable`, `index = "words"`, `fade = "faded"`; `words` (the words spoken, `max_length = 400`), `made_by` and `owed_to` (references), `witnesses` (a list of references, `max_items = 8`), `kept` (a boolean), `faded`;
   - **`clock`** and **`secret_clock`**: both `creatable` with `index = "title"`; `title`, `segments` (1 to 12), `filled` (0 to 12); `secret_clock` with top-level `audience = "storyteller"`;
   - **`rumour`**: `creatable`, `index = "words"`, `fade = "faded"`; `words`, `true` (a boolean seen by the Storyteller only), `faded`;
   - **`ruling`**: `creatable`, `index = "words"`; `words`, `level` (a text: `system`, `table` or `chronicle`), `applies_to` (a list of references);
   - **`session_record`**: `creatable`, `index = "title"`, top-level `audience = "storyteller"`; `title` (`max_length = 120`) and `summary`;
   - `fact` keeps the sample's audience and gains `seen_through = "knows"`;
   - `scene` becomes `creatable`, with `index = "title"`, so that places made at session zero are scenes the chronicle can move to;
   - **actions**, each with its script, no parameter it does not need, and `audience = "everyone"` unless said: `action.wake` (no parameters: sets `chronicle.main`'s `time` to its `dusk`, and makes a Rouse Check for the player character, raising Hunger on a 5 or less, unless at 5); `action.dawn` (no parameters: adds 1 to `night` and sets `time` to `dawn`); `action.pass_time` (`minutes`, 1 to 720: advances `time`, stopping at `dawn` and saying so in its result); `action.move` (`scene`, a reference to a scene: sets `chronicle.main`'s `scene`); and `action.create_character` (`name`, `concept`, `clan`, `pronoun`, `voice`, and one rating for each of the ruleset's attributes and skills, as integer parameters named after the traits' names): it refuses, with a script error naming what is wrong, a character already `created`, or ratings that are not one attribute at 3, one at 2 and one at 1, and skills one at 2, one at 1 and one at 0; otherwise it writes them, sets Health and Willpower from the ratings as the starter's `README.md` says, Hunger to 1, and `created` to true.
3. **Rulings** live in three places, as entities of kind `ruling`: on the system as written in `rules/rulings/`, on the chronicle in `setting/rulings/`, and house rules in a new top-level `table/rulings/`. The starter ships one in `rules/rulings/` (a V5 rule as written, in your own words) and one in `table/rulings/` (the house rule of a six-sided die for the clan Compulsion on a messy critical), each `applies_to` the actions it rules on; `setting/` starts empty but for `chronicle.main` and what a blank world needs.
4. **`experience.toml`**:
   - `storyteller`: the practices of running the game, in your own words: open each scene naming who is present and what matters between them and the player character; give every newly named person, place or promise a card at once with `engine.create`; record an oath or a promise in the words spoken, and ask the player before a beat breaks one; keep the clock with `action.pass_time`; at session zero, build the world and the character with the player, making the sire, the haven (as a scene), and at least one ally or rival, writing the character's `want` and `need`, and calling `action.create_character` once the player has chosen; and, word for word, the first quotation of Kale's second principle as `docs/storyteller-lessons.md` gives it under "Kale's principles for the Storyteller", introduced as the test of a good beat;
   - `narrator`: second person, present tense, British English, a few short paragraphs, and each beat ending on what the player character faces, with the question `What do you do?`;
   - `[[status]]`: `Hunger` (`of = "player"`, `hunger`), `Night` (`chronicle.main`, `night`), `Time` (`chronicle.main`, `time`) and `Place` (`of = "scene"`, `title`).
5. **The blank player character** (`characters/player.toml`) gives `pronoun = "they"` and every value the schema does not default, so that it gives no warning; `created` is false until session zero sets it. `scene.session_zero` refers to `chronicle.main`, the player character and both rulings, so that nothing is left unreferred.
6. **Test cases**, which must all pass with `engine test`:
   - `scenes/tests/session_zero.toml`: a seed; `[opening]`; turns in which the thinker makes a sire and an ally as `person`s, a haven as a `scene`, and a promise, writes the character's `want` and `need`, calls `action.create_character`, moves to the haven and passes time, each turn ending with `engine.narrate` and a `narrator` reply; then `close = true`, whose thinker marks one made person to fade and makes the `session_record`; then `open = true` with `resume = true`, the next session's opening, whose fresh part carries the record's card; then two turns on the world it made, one with an `engine.look` by words for the faded person; and `[expect]` holding the made entities' values and the night;
   - `scenes/tests/correction.toml`: a turn checked against the wrong difficulty, then `correct` from the player, rewritten with the same dice;
   - every test case copied from the sample, kept passing, and enough more that every action is called by some test case.
7. **`README.md`** of the starter: what it is, how to play it (`engine play examples/v5_starter --save <dir>`), how session zero runs, the ratings `action.create_character` takes and how Health and Willpower follow from them, and that a chronicle played on it stops at the first change to its files until stage 7 (design section 9).

## What is there now

- `examples/v5_sample` (one player) and `examples/v5_coterie` (two players, rules byte-identical to the sample's): V5 at Elysium's gate, with three attributes, three skills, checks with Hunger dice, Rouse Checks, feeding, damage, contests, a power of heightened senses and learning a fact.
- No `examples/v5_starter`.

## Interfaces you must honour

Only data, scripts, test cases and the `README.md` under `examples/v5_starter/`. The engine, the samples and every test outside the starter stay as they are. If the engine as built on `main` cannot do what a choice asks, stop and report it instead of working around it.

## What to build

The whole of `examples/v5_starter/`, as the choices say.

## Tests

No new CTest test: BRIEF-S6-19 adds the acceptance tests that run the starter (validate strict, every test case, and the session-zero test case through `engine serve --scripted`). Run the commands below yourself.

## Files you may create or change

`examples/v5_starter/**`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build:

```
cmake --build build
./build/engine validate --strict examples/v5_starter
./build/engine test examples/v5_starter
ctest --test-dir build --output-on-failure
```

`validate --strict` exits 0 and prints `no problems` and no warning (if BRIEF-S6-17 is not yet merged, run it again once it is, and say so); `engine test` passes every test case; and `ctest` prints a line that starts `100% tests passed`, with the same number of tests as `main` had when you started.

## Out of scope

- Any engine change, and any acceptance test (BRIEF-S6-19).
- Playing the starter against the Anthropic API: that is `LIVE_CHECK.md` part 6, run by the project's owner with a key.
- More of V5 than the sample's traits and the additions above: Disciplines beyond the sample's, Predator Types, Convictions and Touchstones are left for a pack to add.

## What to report back

1. The list of files you created.
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The `storyteller` and `narrator` texts, and the session-zero test case, as committed.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
