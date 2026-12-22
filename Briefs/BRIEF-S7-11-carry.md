Revision: 1

# BRIEF-S7-11: `carry`: a chronicle goes on after its files, or the save format, have changed

## Goal

Write a new save from an old one, so that a chronicle can go on with its experience's changed files, or move from save format 3 to format 4. Keep what play made, take from the files what play never touched, report every difference, and leave the old save as it is.

## Where this brief sits

Phase 2 of stage seven, after BRIEF-S7-10. It runs in parallel with BRIEF-S7-13 (the client) and BRIEF-S7-14 (the relay), and before BRIEF-S7-12. BRIEF-S7-15 (the V5 starter's full sheet) starts once it is merged: the chronicle of the live test, made with the starter of stage six, is to be carried over to that sheet before the release.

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
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Carry over:** to write a new save from an old one, so that a chronicle goes on after its experience's files or the save format have changed (the command `mythosline carry`, BRIEF-S7-11).
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Content hash:** a fingerprint of an experience's files, kept in each save. A save is refused when the files no longer have the fingerprint it was made with.
- **Starting values:** what the experience's files said when a save was made. Format 4 keeps them in `snapshot_start.json`; format 3 did not keep them.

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
| S7-04 | save format 4 and the lock | `include/engine/save.hpp`, `src/save/**`, `tests/save/**`, and a few named tests |
| S7-05 | the model layer | `include/engine/model.hpp`, `scripted_backend.hpp` and `anthropic_backend.hpp`, `src/model/**`, `tests/model/**`, and the default model's name in `src/cli/` and `tests/cli/` |
| S7-06 | references to actions | `include/engine/schema.hpp` and `store.hpp`, `src/store/**`, `src/game/**`, `src/session/**`, and their tests |
| S7-07 | the narrator's brief and the narration check | `src/session/**`, `tests/session/**` |
| S7-08 | what a turn leaves in the save, and the ceiling | `include/engine/session.hpp`, one word in `include/engine/save.hpp`, `src/session/**`, `src/cli/**`, and their tests |
| S7-09 | a turn put back, and played again | `include/engine/session.hpp` and `save.hpp`, `src/session/**`, `src/save/**`, `src/cli/**`, and their tests |
| S7-10 | the front-end API's additions, and `play` | `src/cli/**`, `tests/cli/**`, `tests/acceptance/player_lines.cpp` and `tests/acceptance/expected_coterie_served.jsonl` |
| S7-11 | `carry` | `include/engine/carry.hpp`, `src/carry/**`, `tests/carry/**`, `src/cli/**`, `tests/cli/**`, and two lines of the top `CMakeLists.txt` |
| S7-12 | `chronicle`, `describe` and `check-key` | `include/engine/session.hpp`, `src/session/**`, `src/cli/**`, and their tests |
| S7-13 | the client | `client/**` |
| S7-14 | the relay | `relay/**` and `tests/acceptance/RELAY_CHECK.md` |
| S7-15 | the starter's full sheet | `examples/v5_starter/**`, and under `tests/acceptance/` the starter's files, `chronicle_scale.cpp` and `CMakeLists.txt`; and `tests/carry/**` |
| S7-16 | the archives and the release job | `packaging/**`, every `CMakeLists.txt` and `cmake/**`, `.github/workflows/**`, and for `--version` the three programs' command lines; release parts of `README.md` |
| S7-17 | the checks by hand, and the installing part of the README | `tests/acceptance/LIVE_CHECK.md`, `tests/acceptance/RELAY_CHECK.md`, `tests/acceptance/SMALL_SERVER_CHECK.md`, `tests/acceptance/RELEASE_CHECK.md`, `README.md` |

Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything. `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `app/` are changed by no brief. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. Files pass from one brief to a later one only once the earlier brief is merged. A brief that names a function, a type or a message that an earlier brief adds may rely on it exactly as that brief describes it; if what you find on `main` differs, follow `main` and say so in your report.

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
| 3 | 15 the starter | once 11 is merged; it runs in parallel with 12, 13 and 14 |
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

> **Carrying a save over, from stage seven** (D-092). The content hash still refuses a save once any file of its experience changes (D-007), so that a stray edit never changes a chronicle by itself. To go on with the changed files, the user runs `mythosline carry` (section 13). It reads the old save and the experience as it now stands, and writes a new save in a directory of its own. The old save is only read, and stays as a way back. The same command is the way from an older save format to the newest, whether or not a file has changed.
>
> The new save is made up like this:
>
> - a value that nothing in play ever changed takes what the files now say;
> - a value changed in play keeps what play made of it, a list counting as one value. If the files' own starting value has changed too, the report says so;
> - an entity made in play is kept, and a value that its kind has gained since takes its schema default;
> - the story goes on as it was: every turn, whisper, correction and flag, the summary, the position of the dice, the tokens used, and whether a session is open.
>
> What counts as changed in play is read from the operation log: any operation on a value, whether a script's or the Storyteller's, that no rewrite or put-back undid. So the experience's author has nothing to supply. A value the files now declare as a reference, and that the save holds as a text, is read as a reference when it names something that exists, which is how a ruling made in play before stage seven keeps the actions it names (section 7).
>
> ```
> $ mythosline carry my_experience --from saves/veronica --to saves/veronica_2
> kept: character.player.hunger: 3 from play; the files now start it at 2, not 1
> left out: character.player.blood_surge: 'blood_surge' is not a value of 'character'
> carried over to saves/veronica_2: 41 values changed in play, 14 entities made in play; 1 left out
> ```
>
> **What does not fit.** A value from play that the files no longer allow (its name is gone, it is outside its range or over its length, or it refers to something that no longer exists) is left out, and what the files or the schema give takes its place. Every one is reported. Some things a chronicle cannot do without, and if one is missing the command says so and writes nothing: the player character of any line in the story; the kind of an entity made in play; that entity's ID, if a file now uses it; the scene being played; and any value that has nothing to take its place. The author mends the files and runs the command again. Without `--to`, the command only prints its report.
>
> **Limits of a carried save.** Its latest turn cannot be rewritten (section 16), because the state before that turn belongs to the old files; it can still be corrected, and the first new turn can be rewritten as usual. A format-3 save did not keep the files' starting values, so for one of those the report names every value changed in play that differs from what the files now say, without knowing which of them the files changed. Files cannot be changed under a running session: the engine reads them once, when it starts. From the first release on, each version of the engine carries over the saves of the version before it (D-123, item 12).

From design section 13, "Validator and command-line tooling":

> - **`carry <experience> --from <save> [--to <new save>]`** (from stage seven, D-092) carries a save over to the experience's files as they now stand, and from format 3 to format 4 (section 9). It prints one line for each thing it kept against a changed file, left out or found missing, and then a count. It exits with code 0 when nothing is missing, and has then written the new save if `--to` names one, which must not exist or must be an empty directory; and with code 1, having written nothing, otherwise.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **Which lines of the log count:** those that `undone_lines` says still stand. The old store is `standing_snapshot` with the later standing operations applied, and the old dice are that snapshot's with the later rolls drawn again, as a resume does it.
2. **The old values need no old schema.** The old files are gone, so the old state is a plain table of entities and values, and an operation is applied to it without a check: the log holds only operations the engine once accepted.
3. **Changed in play** means a standing operation set, adjusted, added to or removed from the value, or created its entity. In a save that was itself carried over, an operation older than its last `carried` line does not count if the value now equals the save's starting value: that is a value which was left out the last time.
4. **What is compared for a `kept` line.** From format 4, the file's starting value then and now. From format 3, the value from play and the file's value now, and the line ends without `, not 1`.
5. **A list is one value,** kept or left out whole, a list of references with one that is gone included. The report names the item at fault.
6. **Texts into references:** a text, or each text of a list, where the files now declare a reference, becomes one when an entity or an action has that ID. If any item of a list has none, the list is left out.
7. **An entity from the files that the files no longer have** goes. Each of its values that play changed is reported as left out, with the reason `the experience has no '<ID>' now`; the rest go without a word.
8. **What a chronicle cannot do without,** besides what the design lists: `[session]`, when the story has an opening or a closing turn. The scene being played is the one the experience's scene value names after the carry-over, or else the save's start scene; for an experience with no scene value, the start scene must still be a scene.
9. **The new log** is every line of the old one, in order, undone ones included, and then the `carried` line. Every position in it therefore still holds. `snapshot.json` is taken at its end, `snapshot_start.json` holds what the files say now, and there is no `snapshot_before.json`. A turn that waited to be played again still waits.
10. **The report** is on standard output, in the order: `missing` lines, `left out`, `kept`, each sorted by entity and value; then one line:

    | When | The last line |
    |---|---|
    | the new save was written | `carried over to <new save>: 41 values changed in play, 14 entities made in play; 1 left out` |
    | no `--to`, and nothing missing | `can be carried over: 41 values changed in play, 14 entities made in play; 1 left out` |
    | anything missing | `cannot be carried over: 2 missing` |

    `1 value` and `1 entity` when there is one, and `0 left out` when there is none. An unusable argument, an experience with problems or a save that cannot be read is reported as `play` reports it, with exit code 1.
11. **Values in the report** are written as the state feed writes them, cut after 60 characters with `…`, so that a long text does not fill the screen.
12. **The old save is locked while it is read,** if it has a lock file, and refused as open if another program plays it. Nothing is written into it.
13. **`corrections` reads format 3 as well.** It replays nothing, so it needs no new save.

## What is there now

- `include/engine/save.hpp`, since BRIEF-S7-04: `load_save(dir, true)` reads formats 3 and 4, `LoadedSave::start` is `snapshot_start.json`, `SaveWriter::create_with_log` makes a save that already has a log, `RecordType::Carried` has `from_format` and `from_hash`, and `SaveLock::take_if_there` locks without making a file. Since BRIEF-S7-09: `undone_lines` and `standing_snapshot`.
- `Session::resume` rebuilds everything but the store and the dice from the log: turns, summary, whispers, counts, whether a session is open. It passes over the operations before the snapshot a second time, against the experience's starting state, only to measure the size of the last turn's context; one that no longer fits is ignored there. It refuses a line from a player the experience does not list, and an opening or closing with no `[session]`.
- `Store::insert` checks values and kinds; `Store::may_refer_to` (BRIEF-S7-06) says what a reference may name. `initial_store` in `src/session/session.cpp` builds the starting store of a game and is private there.
- `src/cli/command_line.cpp`: `parse` reads the options of every command, `src/cli/main.cpp` starts it, and `tests/cli/expected/help.txt` holds the help. `src/cli/corrections.cpp` is the smallest command to copy.

## Interfaces you must honour

```cpp
// include/engine/carry.hpp, a new library engine_carry in src/carry
struct CarryLine {
    enum class Kind { Missing, LeftOut, Kept };
    Kind kind = Kind::Kept;
    std::string what;   // "character.player.hunger", or an entity's ID
    std::string text;   // what the report says of it
    friend bool operator==(const CarryLine&, const CarryLine&) = default;
};
struct Carried {
    std::vector<CarryLine> lines;     // in the order of choice 10
    int values_changed = 0;           // values changed in play that were kept, in entities the files have
    int entities_made = 0;            // entities made in play that were kept
    bool possible = false;            // nothing is missing; the four below can be written
    SaveHeader header;
    std::vector<LogRecord> records;
    Snapshot snapshot;
    Snapshot start;
};
// Works out the new save. Reads and writes no file. Throws SaveError when the old log does not replay.
Carried carry(const Game& game, const LoadedSave& old);
```

The command: `mythosline carry <experience> --from <save> [--to <new save>]`. `--from` is required. The new save's directory must not exist, or be empty. Exit code 0 when nothing is missing, 1 otherwise, 2 for a mistake in the command line.

## What to build

1. The library, with no knowledge of files on disk beyond the types of `save.hpp`.
2. The command, its options, its part of the help text, and its exit codes. It writes the new save with `create_with_log`, and says nothing was written if that fails.
3. `corrections` as choice 13 says.
4. Two saves in format 3 for the tests, made with the engine of stage six and never made again: check out commit ac73aec in another directory, build it, and play two short scripted chronicles through `Session` with a throwaway program that you do not commit. One is of a small experience of your own under `tests/carry/experiences/`; the other, of `examples/v5_starter` as it was then: session zero, one closed session and one left open, with a character made, a ruling made in play, a promise, a rewrite and a correction. Put them in `tests/carry/saves/`. BRIEF-S7-15 uses the second one too, so say in your report what it holds.

## Tests

Label `carry`, a new one:

1. **`carry_values`**, on a small experience in two versions: each rule of the design's four and choices 3 to 7, with the exact report; carrying the same save over twice, with a value left out the first time.
2. **`carry_missing`**: each thing a chronicle cannot do without, one at a time and all at once; nothing is written.
3. **`carry_story`**: a save with whispers, a rewrite, a turn that waits, a fold, two sessions and a crash in the last turn; after the carry-over a resume gives the same turns, summary, counts, open session, waiting turn and next roll as the old save gives with the old files; its latest turn can be corrected and not rewritten; and the first new turn can be rewritten.
4. **`carry_format_three`**: the two saves made with stage six are carried over and played on for a turn, the starter's against `examples/v5_starter` as it now is; its ruling's `applies_to` is unchanged while the starter declares texts.
5. **`carry_command`**: the report, the exit codes, `--to` a directory with files in it, no `--to`, a save open in another program, and the old save byte for byte as it was.
6. **`cli_corrections_format_three`** (label `cli`).

## Files you may create or change

`include/engine/carry.hpp`, `src/carry/**`, `tests/carry/**`, `src/cli/**`, `tests/cli/**`; and in the top `CMakeLists.txt` the two lines that add `src/carry` and `tests/carry`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L 'carry|cli' --output-on-failure
ctest --test-dir build --output-on-failure
cp -r tests/carry/saves/starter_stage_six /tmp/old
./build/mythosline carry examples/v5_starter --from /tmp/old; echo "exit $?"
./build/mythosline carry examples/v5_starter --from /tmp/old --to /tmp/new; echo "exit $?"
./build/mythosline corrections /tmp/new
diff -r tests/carry/saves/starter_stage_six /tmp/old && echo unchanged
```

The build gives no warning; the full run has six more tests than `main` had when you started; both `carry` commands print a report and `exit 0`, the first ending with a line that begins `can be carried over:` and the second with one that begins `carried over to /tmp/new:`; `corrections` lists the chronicle's; and the last command prints `unchanged`.

## Out of scope

- Changing the files under a running session.
- Carrying anything over silently when a save is opened.
- Scripts by which an experience's author says how old values become new ones.
- Reading saves of formats 1 and 2.
- The starter's new sheet and its rulings (BRIEF-S7-15).
- Any use of the user's own chronicle: the owner carries it over themselves before the release.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on.
3. What the two format-3 saves hold, turn by turn.
4. Every case you met that neither the design nor this brief decides, and what you did.
5. Anything in this brief that did not hold, and every other choice it left to you, one line each.
