Revision: 1

# BRIEF-S7-04: Save format 4, the lock, and reading an older save

## Goal

Give the save its one change of format in stage seven: a line for each action, tokens by kind, a line for a turn put back, a line for a save carried over, and a snapshot of the files' starting values. Make a save usable by one program at a time, let a newer engine read a format-3 save when it is asked to, and give each reason a save cannot be opened a fixed kind. This brief builds the save library only. Later briefs write and read the new lines.

## Where this brief sits

Phase 2 of stage seven. It starts once BRIEF-S7-01 (the rename) is merged, and runs in parallel with BRIEF-S7-05 (the model layer) and BRIEF-S7-02. BRIEF-S7-08 writes the action and usage lines, BRIEF-S7-09 the put-back line, and BRIEF-S7-11 the carried line.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact), held in the **store** as named **values**. An authored entity is one file, and its **ID** comes from its path: the **kind** is the directory's name with one trailing `s` removed, then a dot, then the file's name, so `characters/marcus.toml` is `character.marcus` and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores, starting with a letter.
- **Schema:** the declaration of which values each kind of entity has, with their kinds (integer, boolean, text, reference to another entity, or list) and allowed ranges, one file per kind in `rules/schema/<kind>.toml`. Each value also has an **audience**: `everyone`, `owner` (the player whose player character holds it) or `storyteller` (no player).
- **Operation:** the only way state changes: set a value, adjust an integer, add to a list, remove from a list, or create an entity. The store checks each against the schema and refuses any that does not fit; each accepted one is appended to the **operation log**.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Carry over:** to write a new save from an old one, so that a chronicle goes on after its experience's files or the save format have changed (the command `mythosline carry`, BRIEF-S7-11).
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage seven (design section 2, quoted)

> Rests on: D-066, D-067, D-069, D-074, D-092, D-097, D-105, D-108 to D-114, D-116, D-117 and D-120 to D-123.
>
> What the first release needs, and nothing more (D-109). Three things decide what that is. The first is a live test: on 19 and 20 December 2026 the user played the V5 starter against the real model for 33 turns, and found 17 problems (D-108). The second is the desktop app, a separate part of this project with its own log and design in `app/`, which is built after this stage and needs eight things from the engine (D-113). The third is that other people will install the result (D-066). The stage changes the save format once, to format 4. It leaves the protocol at version 3, since everything it sends is added beside what is there (section 15).
>
> **What is built, by phase**
>
> | Phase | What is built | Sections |
> |---|---|---|
> | 1. The name, and the public repository | The rename of the programs, the build and the documents, built first and alone (D-067, D-117); the MIT licence, the V5 examples' notices and a new front page (D-120; D-123, items 11 and 16); the automated checks run once for each change (item 9); then the new public repository (D-122) | 3, 20 |
> | 2. The engine | Save format 4: each action, the tokens by kind and the files' starting values are kept (D-092, D-113; D-123, item 3), and a value may refer to an action (D-105). One program per save (item 2). `carry` (D-092). A turn the model never answered is put back, and `retry` (D-110). The narration check and the brief mended (D-111; item 4). The token ceiling counts one session (D-112). Claude Opus 5.6 as the default (D-097). `chronicle`, `describe` and `check-key`, and a fixed word for each reason a session cannot start (D-113). The front-end API's additions, in the engine, the client and the relay (item 8). Dice in `play` (item 1). Room in the large test (item 6), and tests for the ways a streamed call can fail (D-116) | 7 to 17, 19 |
> | 3. The starter | The full V5 character sheet, Touchstones and Convictions, a ruling on breaches of the Masquerade, and clearer wording (D-114; D-123, item 5) | 16 |
> | 4. The release | The script that builds and proves an archive, `cmake --install`, `--version` and the release job (D-066; item 10); the live check's instructions corrected (item 7); every check that is still done by hand (D-116); then version 0.7.0 (item 12) | 20 |
>
> Phases run in order, with one exception. Making the repository public waits for the user, who must first confirm that Paradox's Dark Pack agreement covers the V5 examples (section 20) and then give their word (D-122). Phase 2 does not wait for that: until the repository is public, its pull requests are proven by hand on Linux, as they have been since pull request 53 (D-121). Within a phase, briefs that touch different files can run in parallel.
>
> **Done when**
>
> - (phase 1) the three programs build, run and pass every test under their new names on both target platforms, and nothing else about them has changed; and, once the user has given their word, the public repository holds the whole history with neither the user's email addresses nor their full name in any commit, shown by a search of every commit, and its automated checks pass on both platforms, once for each change;
> - (phase 2) scripted tests, with no network and on both target platforms, show:
>   - a format-3 save and a format-4 save each carried over to changed files: values changed in play kept, untouched values taking the new files' value, a value changed in both kept and reported, a value that no longer fits left out and reported, nothing written when something needed is missing, and the old save the same byte for byte;
>   - a reference to an action loading from a save, and one that names no action refused, in a save and in `engine.create`;
>   - a second program refused, with its reason, while a first has the save open, and the save free again once the first has been killed;
>   - a player's turn, an opening and a closing each put back when a call fails, in the thinker's part and in the narrator's, with the state digest and the dice as they were before the turn; and each played again with the same dice, by the same run and by a later one;
>   - the result of an action that no player sees absent from the brief; bold marks, and a name that earlier narration used, raising no flag; and a planted leak still flagged;
>   - a session stopped by its ceiling, the closing turn of that session still played, and the next session opening with its count at nothing;
>   - `chronicle` giving each player only what they may see and the Storyteller's view everything, and changing nothing in the save, while another program plays it; `describe`; and each reason a session cannot start;
>   - a streamed call that breaks off, one that falls silent, one that ends in an error event, and none of them tried again once text has arrived;
> - (phase 3) `validate --strict` passes on the starter with no warning, and its tests pass. A scripted session zero fills the full sheet. A save made on stage six's starter is carried over to the new one, keeps its character, and has its new traits rated in play;
> - (phase 4) both archives pass the script that proves them (section 20), and then everything D-116 lists has passed on the release itself, by hand: the Windows archive unpacked on a machine with no developer tools; the live test's chronicle carried over, and a session of about ten turns on Claude Opus 5.6 played and closed; `LIVE_CHECK.md` parts 1 to 5, and step 8 of part 6; `RELAY_CHECK.md` on Windows, in Edge and one other browser; and the hardware budget of section 3 held on a real machine with one virtual CPU and 512 MB of memory;
> - every earlier test still passes on both target platforms, changed only where the new names, format 4, the API's additions or the starter's new data change what it reads.
>
> **Not in stage seven:** the desktop app itself, and the relay's channel for it (D-118); the relay's page showing a player the story from before they joined; search by meaning (D-087); writing entities made in play into an experience's files (D-089); a ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); replaying corrected turns as an evaluation (D-096); a small model that reads each brief (D-119); V5's Disciplines and Predator Types in the starter beyond what it has (D-114); a limit on what a whole chronicle spends (D-112); cancelling a turn; raising the ceiling of a running session; rewriting any turn but the latest; signed releases, an installer, a native package and macOS (D-066); and models from another provider, or run locally, for any role (R-2).

### Platforms and toolchain (design section 3, quoted)

> Rests on: R-7, D-022, D-059, D-027, D-061, D-116, D-121, D-123.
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
> The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6). From stage six the chronicle-scale test (section 12) holds the engine to this budget with about 1,000 entities in play, cards and index included; a turn's two model calls, the thinker's and the narrator's, are outside it, as every model call is. Before the first release the budget is also measured on a real machine of this size (D-116); until then it has been measured only on larger ones.
>
> **Where the checks run, from stage seven** (D-121; D-123, item 9). GitHub's standard machines build the engine and run every test on both target platforms, once for each change: on every pull request, and on every change to `main`. They are free for a public repository. Until the repository is public (section 20), GitHub does not run them, and each pull request is proven by hand on Linux and says so.

### Third-party code (design section 4, quoted)

> Rests on: R-7, D-016, D-020, D-017, D-018, D-061, D-066, D-070, D-116, D-120, D-123.
>
> Every dependency is its own logged decision. So far:
>
> | Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
> |---|---|---|---|
> | toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
> | Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
> | nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
> | libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; no test needs it but those of the backend's own failures (from stage seven, section 12) |
> | cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests and, from stage seven, by the test that stands in for the provider (section 12), built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proved it on the Windows checks, building and streaming under MSYS2 UCRT64 before any other relay brief started (D-061, D-070, BRIEF-S5-02) |
>
> The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. Stage six adds no dependency: cards, the index, the look-up and the narration check are the engine's own code, and search by meaning, which would need one, is deferred (D-087).
>
> Stage seven adds none either. The Windows release carries libcurl's library files and the files they load, each with its licence (D-066, section 20). On Windows the engine is to use the MSYS2 build of libcurl that relies on Windows' own security library (the package `curl-winssl`), if the first packaging brief shows that it finds Windows' certificates and streams correctly; it is the same library under the same licence, and only the package differs. If it does not, the build used today stays (D-123, item 10). The engine's own files are under the MIT licence (D-120, section 20).

Do not add any library, a unit-test framework included.

### Repository layout, and who owns what in stage seven

The repository is as stage six left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the Anthropic backend and the scripted backend), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop and what the model is sent), `src/cli` (the engine's program), `client/`, `relay/`, the examples `examples/v5_sample` (one player), `examples/v5_coterie` (two players) and `examples/v5_starter` (a blank chronicle), `tests/<part>/` for each part's tests, and `tests/acceptance`. Public headers are in `include/engine/`. Each part builds one static library from `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, labelled with the part's name. `app/` holds the design of a desktop app that is built later, and no code.

| Brief | What it builds | Files it owns |
|---|---|---|
| S7-01 | the rename | every file that names a program or the project, except `DESIGN.md`, `DECISIONS.md`, `Briefs/`, `app/`, `docs/` and `third_party/` |
| S7-02 | the licence, the notices, the front page, and checks once for each change | `LICENSE`, `README.md`, `examples/NOTICE.md`, `examples/dark-pack-logo.png`, `.github/workflows/build.yml`; and, for one notice line each, `examples/*/experience.toml` and `examples/*/README.md` |
| S7-03 | the public repository | no file of this repository: it works on a copy |
| S7-04 | save format 4 and the lock | `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; `tests/cli/expected/serve_format_two.*`; and, only where one save is opened twice or a format number is spelled out, `tests/session/**` and `tests/cli/*.cpp` |
| S7-05 | the model layer | `include/engine/model.hpp`, `include/engine/scripted_backend.hpp`, `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**`; and, for the default model's name, `src/cli/roles.cpp`, `src/cli/roles.hpp`, `tests/cli/role_options_tests.cpp` and `tests/cli/expected/help.txt` |
| S7-06 | references to actions | `include/engine/`: `game.hpp`, `schema.hpp`, `store.hpp`, `session.hpp`; `src/game/**`, `src/store/**`, `src/session/**`, `src/script/**` and their tests |
| S7-07 | the narrator's brief and the narration check | `include/engine/session.hpp`, `src/session/**`, `tests/session/**` |
| S7-08 | what a turn leaves in the save, and the ceiling | `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` |
| S7-09 | a turn put back, and played again | `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` |
| S7-10 | the front-end API's additions, and `play` | `src/cli/**`, `tests/cli/**`, and the expected output under `tests/acceptance/` |
| S7-11 | `carry` | `include/engine/carry.hpp`, `src/carry/**`, `tests/carry/**`, `src/cli/**`, `tests/cli/**` |
| S7-12 | `chronicle`, `describe` and `check-key` | `src/cli/**`, `tests/cli/**` |
| S7-13 | the client | `client/**` and the client's files under `tests/acceptance/` |
| S7-14 | the relay | `relay/**`, `tests/acceptance/RELAY_CHECK.md`, and one new test case in `examples/v5_coterie` |
| S7-15 | the starter's full sheet | `examples/v5_starter/**` and the starter's files under `tests/acceptance/` |
| S7-16 | the archives and the release job | `packaging/**`, `CMakeLists.txt` files (for `install` and the version), `.github/workflows/**`, and `--version` in the three programs |
| S7-17 | the checks by hand, and the installing part of the README | `tests/acceptance/LIVE_CHECK.md`, `tests/acceptance/RELAY_CHECK.md`, `README.md` |

Briefs 06 to 17 are written after this one, so their rows are the plan and may still change; yours will not. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything. `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `app/` are changed by no brief. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. Files pass from one brief to a later one only once the earlier brief is merged. A brief that names a function, a type or a message that an earlier brief adds may rely on it exactly as that brief describes it; if what you find on `main` differs, follow `main` and say so in your report.

Briefs of stages one to six stay in `Briefs/` as they were built. They call the programs `engine`, `engine-client` and `engine-relay`.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 the rename | at once, and alone: it touches nearly every file |
| 1 | 02 the licence, the notices and the front page | once 01 is merged |
| 1 | 03 the public repository | once 02 is merged, and the owner has confirmed the notice and given their word; nothing else waits for it |
| 2 | 04 save format 4; 05 the model layer | once 01 is merged; these two run in parallel, and with 02 |
| 2 | 06 references to actions | once 04 and 05 are merged |
| 2 | 07, then 08, then 09, then 10 | each once the one before is merged |
| 2 | 11, then 12 | once 10 is merged, in that order |
| 2 | 13 the client; 14 the relay | once 10 is merged; these run in parallel with each other and with 11 and 12 |
| 3 | 15 the starter | once 11 is merged |
| 4 | 16 the archives; 17 the checks by hand | once phases 2 and 3 are merged; 16 first, then 17 |

Briefs that run at the same time own disjoint files, so their work can be merged in any order. Each brief is one branch and one pull request; the project's owner merges it.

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

To build without libcurl, add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`. When stage six was complete (`main` at ac73aec) there were 285 tests in a normal build on Linux, 286 in one without libcurl, and 286 in a normal build on Windows. Count the tests on `main` when you start: each brief says how many it adds.

GitHub has refused to run this repository's checks since 15 December 2026, over a payment on the owner's account. Until the public repository exists (BRIEF-S7-03), nobody but you proves your work: run the full suite on Linux in both builds, say in the pull request that Windows was not run, and list anything in your change that behaves differently there. If the checks do run on your pull request, they must pass.

Make slow work finish sooner by running independent parts side by side (the two builds in two directories, `ctest -j`), but run every check this brief names, and never more jobs than the machine has cores.

No test may reach the network beyond the local machine or need an API key. Nothing you do in this brief calls the Anthropic API or spends anything: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

From design section 9, "Saving and loading":

> - from stage seven, **format 4**, the stage's one change of format (D-092). The operation log gains: each action the engine runs, with its arguments and its result, before the dice it rolled and the operations it applied, so that a roll says what it was for (D-123, item 3), and with the reason in place of the result when its script failed; each model call's tokens by kind, and the model that answered (section 14, D-113); a line that marks a turn as put back, with the reason (section 16, D-110); and a line that marks where a save was carried over (below). Beside the log, a third snapshot, written once, holds the values the experience's files gave when the save was made or carried over. No line records the time of day, since the engine never reads the clock while it plays (section 12).
>
> **Two snapshots, from stage six** (D-084). So that the latest turn can be rewritten, a format-3 save keeps the snapshot from before the latest turn beside the current one: the current one is renamed to the earlier one's name before the new one is renamed into place. A rewrite restores the store and the dice from the earlier snapshot; the log is never cut. The replaced turn's lines stay in the log, after a line that marks them as replaced, so loading skips them and `mythosline corrections` counts them (D-090). A save whose earlier snapshot is further on in the log than its current one has been damaged, and is refused.
>
> **One program per save, from stage seven** (D-123, item 2). In the live test two programs had one save open, and the older one could have written out-of-date state over the newer. From stage seven the engine locks a save for as long as it may write to it, through a lock file inside the save, and a second program that would write to it is refused with a message that says so and a fixed reason (section 15). The operating system holds the lock and lets go of it when the program ends, however it ends, so a crash never leaves a save locked. A command that only reads a save (`chronicle`, `corrections`) takes no lock and works while the save is being played, and `carry` refuses to read a save that another program is playing. On Windows a file cannot be replaced while another program is reading it, so the engine tries a refused replacement again for a short while before it gives up. The lock is for programs on one machine; a save on a network drive may not honour it.
>
> **What the snapshot costs, from stage seven** (D-123, item 6). The whole store is written out after every turn, which took about 40% of a turn's time with 1,000 entities in play (D-102). If a measurement shows that turning the store into text is where that time goes, the engine keeps the text of each entity and makes it again only for the entities a turn changed; the file is the same either way. If the time goes into writing the file, nothing is changed, since the budget of section 3 holds as it is.
>
> A stage-four engine refuses a save in format 1, made before stage four, with a message that names its format. A format-1 save records no player for its turns, and stage four changes the sample's files, so the content hash would refuse the sample's format-1 saves in any case. A stage-six engine refuses a format-2 save the same way. A stage-seven engine does not play a format-3 save either, but its message names the command that carries it over (below); formats 1 and 2 cannot be carried, since no chronicle was kept in them. A save in a format newer than the engine knows is refused with a message that says a newer version made it.
>
> **Carrying a save over, from stage seven** (D-092). The content hash still refuses a save once any file of its experience changes (D-007), so that a stray edit never changes a chronicle by itself. To go on with the changed files, the user runs `mythosline carry` (section 13). It reads the old save and the experience as it now stands, and writes a new save in a directory of its own. The old save is only read, and stays as a way back. The same command is the way from an older save format to the newest, whether or not a file has changed.

From design section 15, "The front-end API" (what BRIEF-S7-10 will make of the kinds of failure):

> | Reason | Given when | What helps |
> |---|---|---|
> | `experience` | the experience has problems, or is not there | the problems, on standard error |
> | `experience_changed` | the experience's files have changed since the save was made | `carry` (section 9) |
> | `save_older` | the save is in an older format | `carry` |
> | `save_newer` | the save is in a newer format than the engine knows | a newer version of the engine |
> | `save_open` | another program has the save open | ending that program |
> | `save_unreadable` | the save is damaged, or is not a save | another copy of it |
> | `no_key` | no API key is set | setting one |
> | `test_case` | the test case given to `--scripted` is not there, has problems or cannot be served | the problems, on standard error |
> | `other` | anything else | the text |

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **The new lines**, each written with its fields in this order:

   ```json
   {"t":"action","name":"action.check","args":{"difficulty":2,"pool":["attribute.charisma"]},"result":{"passed":true}}
   {"t":"action","name":"action.check","args":{"difficulty":2},"error":"the script failed: …"}
   {"t":"usage","call":"turn","model":"claude-opus-5-6","input":8690,"cached":0,"written":6480,"output":430}
   {"t":"put_back","turn":5,"from":120,"reason":"timed out"}
   {"t":"carried","format":3,"content_hash":"4e000df1ad60445e"}
   ```

2. **Action.** `name` is the action's ID. `args` is a JSON object. A line has either `result`, which may be any JSON value and is `null` when the script returned nothing, or `error`, a text that is not empty. In `LogRecord` both `args` and `result` are held as JSON text and written with their keys in the order the text gives them.
3. **Usage.** `input` stays the whole prompt, cached tokens included, and `cached` and `written` are the parts of it read from and written to a cache; so a call's fresh tokens are `input` less both. `cached` plus `written` may not be more than `input`. `model` may be an empty text (a scripted reply names none). A usage line without `model`, `cached` and `written` is one whose kinds are not known, as every format-3 line is: it is read, and written back the same way when a save is carried over. A line with some of the three and not the others is refused.
4. **Put back.** `turn` is 1 or more, `from` is the log position of the first line put back and must be before this one, as a `replaced` line's must, and `reason` is not empty.
5. **Carried.** `format` is the old save's format and `content_hash` the old save's.
6. **The starting values** are in `snapshot_start.json`, in the form of `snapshot.json`, written once and never again. A new save's is the same as its first snapshot. A format-4 save without the file is refused as damaged. A format-3 save has none.
7. **`header.json` is written last** when a save is made, so a directory with a header is a whole save.
8. **Reading an older save.** `load_save` reads format 4 alone, unless it is asked for older ones too; then it also reads format 3, and `SaveHeader::format` says which it found. Nothing here writes format 3.
9. **The words for a save of another format:**

   | Format | Message, after `header.json: ` |
   |---|---|
   | 1 | `save format 1 was made before stage four; this engine reads only format 4` |
   | 2 | `save format 2 was made before stage six; this engine reads only format 4` |
   | 3 | `save format 3 was made before stage seven; 'mythosline carry' makes a new save from it` |
   | 5 or more | `save format 5 was made by a newer version; this one reads format 4` (with the number found) |
   | anything else | as today (`unsupported save format -1`) |

10. **The lock** is an empty file named `lock` inside the save. It is made when a save is first opened for writing and never deleted. On Linux it is held with `flock` (exclusive, without waiting), and opened so that no child process inherits it. On Windows the file is opened with no sharing. Either way the operating system lets go when the program ends. A lock that another program holds gives the message `the save in <directory> is open in another program`.
11. **Within one program too:** opening one save for writing twice at once is refused in the same way, since `flock` and Windows' sharing both see two openings of the file.
12. **Reading takes no lock,** so a save can be read while it is played. A reader may then meet the moment between two renames, or a file that Windows will not open while it is being replaced. So `load_save` begins again from the header, up to three times in all with a short pause, when a file it needs is missing or cannot be opened, or when the two snapshots disagree, before it reports the failure.
13. **Replacing a file on Windows** that another program is reading fails for as long as the reader has it open. `replace_file` tries again every 25 milliseconds for up to one second when Windows answers "access denied" or "sharing violation", and then fails as today. This and choice 12 are the only pauses in the save code, and neither reads the clock.
14. **What the snapshot costs.** Measure first. With a store of 1,000 entities of about ten values each, time the encoding of the snapshot and the writing of the file apart, over a few hundred writes, with a throwaway program that you do not commit. If encoding takes half the time or more, `SaveWriter` keeps each entity's text beside a copy of the entity, and encodes again only an entity that differs from its copy; the file is the same byte for byte. If it takes less than half, change nothing. Report the figures either way.

## What is there now

- `include/engine/save.hpp` declares `SaveHeader`, `Snapshot`, `RecordType`, `LogRecord`, `SaveError`, `SaveWriter`, `LoadedSave`, `load_save` and `replace_file`. `kSaveFormat` is 3.
- `src/save/format.cpp` encodes and decodes every file: `encode_record` switches on the type, and `decode_record` reads `t` and then each field with small helpers (`string_field`, `at_least_one_field`, `token_field`, `position_field`, `only_fields`), which hold the words for each refusal. `decode_header` holds the words for other formats.
- `src/save/save.cpp` holds `SaveWriter` and `load_save`. `SaveWriter::create` writes the header, the snapshot and an empty log, in that order. `load_save` reads the header, the snapshots and the log. With no `snapshot.json` but a `snapshot_before.json`, it reads the second as the snapshot. It already refuses a before-snapshot that is further on in the log than the snapshot.
- `src/save/replace_file.cpp` is the one file of the engine that includes `<windows.h>`; it calls `MoveFileExW` once. Put the lock's Windows code there or in one new file beside it, and say which.
- The session reads the records it knows with a chain of `if`s and passes over any other type, so new types change nothing there. It calls `load_save` and then `SaveWriter::open`, and makes its header with `kSaveFormat`, so it writes format 4 and is locked without any change of its own.
- `tests/cli/fixtures/format_two_save` is a format-2 save that `serve` refuses, and `tests/cli/expected/serve_format_two.*` hold the words. `tests/session/save_tests.cpp` holds the words for format 1.

## Interfaces you must honour

Add to `include/engine/save.hpp`, new members last. Existing members keep their names and their meaning.

```cpp
inline constexpr int kSaveFormat = 4;

// RecordType gains, at its end: Action, PutBack, Carried.

// LogRecord gains, at its end:
std::string name;              // Action: the action's ID
std::string args_json;         // Action: its arguments, a JSON object
std::string result_json;       // Action: what its script returned, any JSON value; unused with `error`
std::string error;             // Action: why its script failed; empty when it did not
bool by_kind = false;          // Usage: `model`, `cached_tokens` and `written_tokens` are known
std::string model;             // Usage: the model that answered; may be empty
std::int64_t cached_tokens = 0;    // Usage: the part of input_tokens read from a cache
std::int64_t written_tokens = 0;   // Usage: the part of input_tokens written to a cache
std::string reason;            // PutBack: why the call failed
int from_format = 0;           // Carried: the format of the save it came from
std::string from_hash;         // Carried: that save's content hash
// PutBack also uses `turn` and `from`, as Replaced does.

// Why a save cannot be used, for a program to act on; the text is for people.
enum class SaveProblem { Other, Older, Newer, Open, Unreadable };

struct SaveError : std::runtime_error {
    explicit SaveError(const std::string& what, SaveProblem why = SaveProblem::Other);
    SaveProblem why;
};

// The right to write to a save, held until this object ends or the program does.
class SaveLock {
public:
    SaveLock() = default;                                      // holds nothing
    static SaveLock take(const std::filesystem::path& dir);    // throws SaveError(Open) if another holds it
    // As take, but makes no file: holds nothing when the save has no lock file, as a format-3 save has not.
    static SaveLock take_if_there(const std::filesystem::path& dir);
    bool held() const;
    // Can be moved, not copied.
};

// SaveWriter gains:
static SaveWriter open(const std::filesystem::path& dir, SaveLock lock);   // `lock` is this save's, and held
// Makes a save that already has a log, for carrying one over. `s.log_position` may be anywhere up to
// the number of records. Writes no snapshot_before.json.
static SaveWriter create_with_log(const std::filesystem::path& dir, const SaveHeader& h,
                                  const std::vector<LogRecord>& records, const Snapshot& s,
                                  const Snapshot& start);

// LoadedSave gains, at its end:
std::optional<Snapshot> start{};    // snapshot_start.json; always there in a format-4 save

LoadedSave load_save(const std::filesystem::path& dir, bool older_too = false);
```

`SaveWriter::create` and `SaveWriter::open(dir)` keep their form, take the lock themselves, and hold it until the writer ends. `SaveProblem` is `Older` for formats 1 to 3, `Newer` for a later one, `Open` for a held lock, `Unreadable` for everything else that `load_save` refuses, and `Other` for a failure to write.

Every line that format 3 had is written and read exactly as now, byte for byte, and `encode_header` still refuses any format but the newest.

## What to build

1. The records, the header's words and the kinds of failure, in `src/save/format.cpp` and `include/engine/save.hpp`.
2. `snapshot_start.json`, the order in which a new save is written, and `create_with_log`.
3. The lock, on both platforms.
4. Reading an older save, and reading a save that is being played.
5. The retry in `replace_file` on Windows.
6. The measurement of choice 14, and what follows from it.
7. The tests.

## Tests

Each new test is its own test executable, label `save`:

1. **`save_format_four`**: a new save's header says 4. Each new line of choice 1 is written as its exact text and read back equal, with a result that is `null`, a list and an object. Each refusal of choices 2 to 5 has words that name the field. A usage line with none of the three kinds reads as `by_kind = false` and is written back the same. A `put_back` line whose `from` is not before it is refused by `load_save`.
2. **`save_other_formats`**: the five rows of choice 9, with their words and their `SaveProblem`. A format-3 save is refused by `load_save(dir)` and read by `load_save(dir, true)`, with `header.format` 3 and no `start`. Formats 1 and 2 are refused by both.
3. **`save_start_snapshot`**: a new save's `snapshot_start.json` equals its first snapshot and is unchanged after three `write_snapshot`s; a format-4 save without it is refused as `Unreadable`; `create_with_log` makes a save that loads with its records in order, its snapshot, its starting values and no `before`; and a directory left without a header, as a stop part-way leaves it, does not load.
4. **`save_lock`**: a second opening of a save is refused with the words of choice 10 and `SaveProblem::Open`, in one program and from another (start the test's own executable as a child process, and end that child by force while it holds the lock: the save can then be opened at once). `load_save` works while the lock is held. `take_if_there` on a save with no lock file holds nothing and makes no file. Where the test needs a child process, `client/tests` and `relay/tests` show how this repository starts one on each platform.
5. **`save_read_while_written`**: one program writes a few hundred snapshots and lines while another loads the save over and over; every load succeeds, and its snapshot's log position is never past the lines it read. Keep it under five seconds.

If you build the kept text of choice 14, add **`save_snapshot_text`**: over a run of random changes (a fixed seed), the file equals the one a fresh writer would write, byte for byte.

Existing tests change only where they spell out a format number or its words, or open one save twice at once; in the second case, end the first session before the second begins. Name each one you changed.

## Files you may create or change

`include/engine/save.hpp`, `src/save/**`, `tests/save/**`; `tests/cli/expected/serve_format_two.jsonl` and `serve_format_two.txt`; and, only for the two reasons above, files under `tests/session/` and `tests/cli/*.cpp`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L save --output-on-failure
ctest --test-dir build --output-on-failure
./build/mythosline test examples/v5_sample
./build/mythosline test examples/v5_coterie
./build/mythosline test examples/v5_starter
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`, and the full run has five more tests than `main` had when you started (six with the kept text); and every example's tests pass with the same state digests as before.

## Out of scope

- Writing or reading any of the new lines from the session (BRIEF-S7-08, S7-09 and S7-11).
- The command `carry` (BRIEF-S7-11), and sending the kinds of failure to a front-end (BRIEF-S7-10).
- Taking the lock before the save is read, in `Session::resume` (BRIEF-S7-08).
- Saves in formats 1 and 2, beyond refusing them.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on. If you could not run Windows, say so plainly: the lock and the retry both differ there.
3. The figures of choice 14, and what you did about them.
4. One example of each new line, as your build writes it.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
