Revision: 1

# BRIEF-S7-12: `chronicle`, `describe` and `check-key`

## Goal

Add three commands for front-ends and for people at a terminal: one that reads a saved chronicle for one viewer without playing it, one that describes an experience's values, and one that asks the provider whether it accepts the API key.

## Where this brief sits

Phase 2 of stage seven, after BRIEF-S7-11, and the last brief on the engine's own code. It runs in parallel with BRIEF-S7-13 (the client), BRIEF-S7-14 (the relay) and BRIEF-S7-15 (the starter). A desktop app, built after this stage, reads all three.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact), held in the **store** as named **values**. An authored entity is one file, and its **ID** comes from its path: the **kind** is the directory's name with one trailing `s` removed, then a dot, then the file's name, so `characters/marcus.toml` is `character.marcus` and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores, starting with a letter.
- **Schema:** the declaration of which values each kind of entity has, with their kinds (integer, boolean, text, reference to another entity, or list) and allowed ranges, one file per kind in `rules/schema/<kind>.toml`. Each value also has an **audience**: `everyone`, `owner` (the player whose player character holds it) or `storyteller` (no player).
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Viewer:** the player a message is for, or, in `chronicle --storyteller`, the word `storyteller`.
- **Audience:** who may see a value or an action: `everyone`, `owner` (one player) or `storyteller` (no player).
- **Session record:** the entity in which the Storyteller sums up a session at its closing.
- **Narration check, flag:** after each narration the engine looks for words that may give a secret away, or that are recorded nowhere, and records a flag for each kind it finds.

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

From design section 15, "The front-end API":

> **Reading a chronicle, from stage seven** (D-113). `mythosline chronicle` (section 13) hands over a saved chronicle to one viewer, on its standard output, in messages of the shapes above, so that a front-end draws a story read back as it draws one being played. A front-end uses it to show a finished chronicle, or to show the story so far before it continues a save with `serve`. The messages are, in this order:
>
> 1. one `chronicle`, with `protocol`, `viewer`, `experience`, `players`, `scene`, `turn` (the latest turn's number), `session_open`, `waiting`, `record` (the kind of entity that session records are, or `null`), `budget`, `usage` (as on a `turn_end`, but for the whole save) and `status`;
> 2. one `state`, with every value the viewer may see. Cards and session records are among them, since each is an entity in the store;
> 3. the story, turn by turn, each turn as it now stands: `opening`, `turn_start` or `closing`; the `action` and `whisper` messages the viewer may see; and a `turn_end` with only `turn` and `narration`. A `correction` stands after the turn during which it was made. A turn that was put back is left out, and so is what a rewrite replaced.
>
> The Storyteller's view (section 17) has the word `storyteller` as its `viewer`, holds every value, every action and every whisper, with a `player` field to say who heard it, and adds the narration flags as `flag` messages. The narrator's briefs and the thinker's own text stay in the save's files. An action's audience is judged by the experience's files, which is why the save must match them, and a save that does not is refused as `serve` refuses it. A roll saved before format 4 does not say which action it was for, so neither view shows it.
>
> **Describing an experience's values, from stage seven** (D-113). `mythosline describe` writes one JSON object, from which a front-end can draw a character sheet for any ruleset without reading its files:
>
> ```json
> {"experience":"V5 Starter","players":["character.player"],"kinds":[
>   {"kind":"character","pronoun":"pronoun","voice":"voice","values":[
>     {"name":"clan","type":"text","default":"","audience":"owner","storyteller":false},
>     {"name":"hunger","type":"integer","min":0,"max":5,"audience":"everyone","storyteller":false}]}]}
> ```
>
> The example is cut short. Kinds are in byte order of their names, and each kind's values in the order its schema file declares them. A limit or a default that the schema does not give is left out, and so is a list's `items` for any other type. It describes what values there are, never what they hold, so it gives away the name of a hidden value but not its contents, to somebody who has the experience's files in any case.

From design section 17, "Visibility and secrets":

> **The Storyteller's view, from stage seven** (D-113). `mythosline chronicle --storyteller` shows a saved chronicle with nothing hidden: every value, every roll that names its action, every whisper and every narration flag (section 15). It extends D-014 in one place only. It reads a save on the machine that holds it, where the same files can be opened in any editor, and it is asked for by name; a front-end should warn that it spoils the story. `serve` still sends no viewer everything, and the relay has no way to ask for it, so no guest at a hosted table can reach it. Without `--storyteller` the command gives one player's view, filtered by the rules of this section as they stand in the saved store: what the player may see now, in `state`, and in the story the actions and whispers that were theirs to see.

From design section 13, "Validator and command-line tooling":

> - **`chronicle <experience> <save> [--as <player> | --storyteller]`** (from stage seven, D-113) reads a save without playing it, and writes what one viewer may see of it, story included, as messages of the front-end API (section 15). `--as` names a player character and can be left out when there is only one; `--storyteller` gives the Storyteller's view, which hides nothing (section 17). It needs no key, rolls no die, calls no model and changes nothing in the save.
>
> - **`describe <experience>`** (from stage seven, D-113) writes a description of the experience's values as one JSON object: for each kind, its values in the order its schema file declares them, each with its type, limits, default and audience, and whether the Storyteller may set it (section 15).
>
> - **`check-key`** (from stage seven, D-113) asks the provider whether it accepts the key in `ANTHROPIC_API_KEY`, and whether that key may use the models that `--model` names, or the default ones. It asks for each model's description, which should cost no tokens (D-113's fact to verify). It prints one line that begins with `accepted`, `refused` or `unreachable`, with the provider's reason after it, and exits with code 0 only for the first. It cannot tell whether the account keeps requests for as long as a model asks (section 11).

From design section 15, "The front-end API", the reasons:

> **Why a session cannot start, from stage seven** (D-113). An `error` of kind `failed` sent in place of `ready` carries a `reason`, one fixed word for a front-end to act on, beside its `text` for people. `chronicle` gives the same reasons in the same way.
>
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

1. **One reader.** What `Session::resume` works out from the log and the snapshots moves into one function that both `resume` and `chronicle` call, so that the two can never tell a different story. `chronicle` calls no model, so it needs no backend, takes no lock and opens nothing for writing.
2. **The first message** has its fields in this order: `type`, `viewer`, `protocol`, `experience`, `players`, `scene`, `turn`, `session_open`, `waiting`, `record`, `budget`, `usage`, `status`. `waiting`, `budget` and `status` have the forms of `ready` (BRIEF-S7-10). The ceiling in `budget` is the experience's.
3. **`usage`** has one object for each role and model, in the order of their first calls, every call of the save included. Calls saved before format 4 have no kinds and name no model: they are one object for each role, `{"role":"thinker","model":null,"calls":33,"input":1290400,"output":17800}`.
4. **Each turn** is its first message, then its actions and whispers in the order they happened, then `{"type":"turn_end","viewer":…,"turn":…,"narration":…}`. In the Storyteller's view the turn's `flag` messages follow, with a `viewer` here though `serve` gives them none, and every `action` and `whisper` is there; a `whisper` has `player`, after `viewer`.
5. **An action's `rolls`** are the roll lines that follow its line. An action whose script failed is left out, as `serve` sends none.
6. **Corrections** come after the `turn_end` of the turn that was the latest when they were made, those that rewrote a turn included. Each has a last field, `rewrote`, true or false.
7. **An action that the files no longer declare,** which a save that was carried over may hold, is shown in the Storyteller's view alone.
8. **`status`** is an empty list in the Storyteller's view: status lines are each player's own, and the `state` holds everything.
9. **A failure** is one `error` of kind `failed` with a `reason`, on standard output, as `serve` writes it before `ready`, and exit code 1. `--as` with a name that is no player character, or left out when there are two or more, is such a failure, with the reason `other`.
10. **`describe`** writes one line. A kind has `kind`, then `pronoun` and `voice` when its schema names them, then `values`. A value has `name`, `type`, then those of `items`, `min`, `max`, `max_length`, `max_items` and `default` that its schema gives, then `audience` and `storyteller`. For an experience with problems it writes nothing on standard output, and the problems on standard error as `validate` prints them, one a line, `<file>:<line>:<column>: <message>`; the exit code is 1.
11. **`check-key`** prints `accepted`, `refused: <reason>` or `unreachable: <reason>` on standard output. It takes `--model` as `play` does, asks about each different model of the three roles, and takes no experience. No key set is `refused: ANTHROPIC_API_KEY is not set`.

## What is there now

- `src/session/session.cpp`, `Session::resume`: about 280 lines that load the save, rebuild the store and the dice, and read the turns, the summary, the counts, the sessions and the replay point from the log. Since BRIEF-S7-09 it uses `undone_lines` and `standing_snapshot` from `src/save`.
- Each `action` line in a format-4 log holds the action's name, arguments and result, and its rolls and operations follow it (BRIEF-S7-08). `viewers_of` with the action's declared audience, and the argument its `owner` names, says who may see it.
- `src/cli/serve.cpp` has the functions that build `ready`, `state`, `action`, `whisper`, `turn_end`, `flag` and `error`, all private to the file.
- `anthropic_check_key` (BRIEF-S7-05) asks the provider and never throws for what it says. `choose_roles` in `src/cli/roles.cpp` reads `--model`.
- `src/cli/command_line.cpp`: `--as` already exists for `owns`; every command but `check-key` takes one path or two.

## Interfaces you must honour

```cpp
// include/engine/session.hpp
// One thing that happened in a turn: an applied action, or a whisper.
struct ChronicleEvent {
    std::optional<AppliedAction> action;                          // one of the two
    std::optional<std::pair<std::string, std::string>> whisper;   // (player, text)
};
struct ChronicleCorrection {
    int turn = 0;
    std::string by;
    std::string note;
    bool rewrote = false;
};
struct ChronicleTurn {
    WaitingTurn::Kind kind = WaitingTurn::Kind::Player;
    int turn = 0;
    std::string player;      // empty for an opening or a closing
    std::string line;
    std::string narration;   // empty when it was cut off or the Storyteller said nothing
    std::vector<ChronicleEvent> events;
    std::vector<NarrationFlag> flags;
    std::vector<ChronicleCorrection> corrections;   // made while it was the latest turn
};
// A saved chronicle, read and not played.
struct Chronicle {
    Store store;
    std::string scene;
    int latest_turn = 0;
    bool session_open = false;
    std::optional<WaitingTurn> waiting;
    std::int64_t tokens_used = 0;    // as Session's
    std::int64_t tokens_total = 0;
    std::vector<RoleUsage> usage;    // the whole save's; calls whose kinds are not known are not in it
    std::vector<RoleUsage> older;    // those calls, by role: `fresh` holds their whole input
    std::vector<ChronicleTurn> turns;
};
// Throws SaveError for the reasons, and with the words, that Session::resume does; takes no lock.
Chronicle read_chronicle(const Game& game, const std::filesystem::path& save_dir);
```

The commands, with their exit codes (2 is a mistake in the command line):

```
mythosline chronicle <experience> <save> [--as <player> | --storyteller]     0, or 1 on a failure
mythosline describe <experience>                                             0, or 1 on a failure
mythosline check-key [--model [<role>=]<name>]...                            0 accepted, 1 otherwise
```

## What to build

1. The shared reader, first and by itself, with no test changed: `resume` must behave to the byte as before.
2. `read_chronicle` on it.
3. The message builders that `serve` and `chronicle` share, moved to a file of their own in `src/cli`.
4. The three commands, their options and the help text. The code of `check-key` takes the function that asks the provider as a parameter, so that tests can stand in for it.

## Tests

1. **`session_read_chronicle`** (label `session`): a save with two sessions, whispers, hidden and seen actions, a failed one, a rewrite, a recorded correction, a turn put back that waits and a crash in the last turn gives the same store, scene, counts and turns as a resume of it; and a save that is open for writing can be read.
2. **`cli_chronicle_views`** (label `cli`): whole expected files for the same save as each of two players and as the Storyteller. The test also takes every text that only the Storyteller may see and makes sure that none is in a player's file.
3. **`cli_chronicle_refused`** (label `cli`): each reason, and choice 9's two cases.
4. **`cli_chronicle_carried`** (label `cli`): the small format-3 save of BRIEF-S7-11, in `tests/carry/saves/`, carried over and read: the older usage objects, and no rolls from before.
5. **`cli_describe`** (label `cli`): whole expected output for `v5_sample`, `v5_coterie` and an experience with every key of choice 10; one with problems. No expected file may hold anything of `v5_starter`, which BRIEF-S7-15 changes at the same time: for it, check only that the output is one line of JSON with a kind `character`.
6. **`cli_check_key`** (label `cli`), in both builds: each result, two roles with two models, no key, and the made-up key in no output.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**`, `src/cli/**`, `tests/session/**`, `tests/cli/**`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L 'session|cli' --output-on-failure
ctest --test-dir build --output-on-failure
cp -r tests/carry/saves/starter_stage_six /tmp/old
./build/mythosline carry examples/v5_starter --from /tmp/old --to /tmp/new
./build/mythosline chronicle examples/v5_starter /tmp/new | cut -c1-120
./build/mythosline chronicle examples/v5_starter /tmp/new --storyteller | grep -c '"type":"whisper"\|"type":"flag"'
./build/mythosline describe examples/v5_starter | cut -c1-200
env -u ANTHROPIC_API_KEY ./build/mythosline check-key; echo "exit $?"
```

The build gives no warning; the full run has six more tests than `main` had when you started; `chronicle` prints one `chronicle`, one `state` and then the turns; `describe` prints one line of JSON; and the last prints `refused: ANTHROPIC_API_KEY is not set` and `exit 1`.

## Out of scope

- Any call to the real provider, by a test or by you.
- Reading a format-3 save, or one whose experience has changed: it is carried over first.
- The narrator's briefs and the thinker's own text, which stay in the save's files.
- Showing the story so far in the client or through the relay.
- Drawing a character sheet: `describe` says what there is, not how it looks.
- Prices.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on.
3. The messages for one turn in a player's view and in the Storyteller's.
4. How you made sure that `resume` did not change.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
