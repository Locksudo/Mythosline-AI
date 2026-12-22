Revision: 1

# BRIEF-S7-09: A turn the model never answered is put back, and can be played again

## Goal

When a call to the model fails in the middle of a turn, undo everything the turn did, say so in the save, and let the same turn be played again with the same dice, in this run or a later one. Give test cases a canned failure and a retried turn.

## Where this brief sits

Phase 2 of stage seven, after BRIEF-S7-08. It builds the behaviour in `Session` and in test cases. BRIEF-S7-10 then offers it to players, through the front-end API and in `play`; the client and the relay follow in BRIEF-S7-13 and BRIEF-S7-14.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Operation:** the only way state changes: set a value, adjust an integer, add to a list, remove from a list, or create an entity. The store checks each against the schema and refuses any that does not fit; each accepted one is appended to the **operation log**.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Session, opening, closing:** a sitting of play in an experience with `[session]`. It begins with an **opening turn** and ends with a **closing turn**; each runs an action of the ruleset with no model call, and then the Storyteller plays the turn.
- **Rewrite:** the latest turn played again after a player corrects it. It starts from the turn's **replay point**: the store and the dice as they were just after the turn's first line and any folding.
- **Thinker, narrator, summary:** the three roles in which the engine calls the model.
- **Folding:** when the recent turns grow too long, a summary call folds the oldest into the running summary, at the start of a turn.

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

From design section 16, "Players, turns and sessions":

> **A turn the model never answered, from stage seven** (D-110). When a call to the model fails, because the provider cannot be reached, says it is failing, or breaks off part-way (section 11), the turn has no narration to end with. Before stage seven such a turn stood: its line was recorded and its number used up, nothing said why, and an opening that failed was never played. From stage seven it is **put back**, on these terms:
>
> - **What is undone.** The store, the dice, the scene, the summary and the window return to where they were before the turn, and its number is free again. Any narration already sent is withdrawn. The turn's lines stay in the log, marked as put back and with the reason, and the tokens it used still count (section 14). A roll or a whisper that a player has already read cannot be unread, but the fresh `state` each front-end is sent shows none of its effects (section 15).
> - **Playing it again.** The turn then waits, in the save too, so that a later run can still play it. `retry`, which a player types as `/retry` in `play` and in the text client, plays it from the start: the same line from the same player, or the same opening or closing, with the same state and the same dice in the same order. So nobody can fish for a better roll, and a roll already seen is usually seen again. Any player may ask for it.
> - **Playing something else.** One turn waits at a time. Any line played instead lets it go for good, with only the log to show it, and draws the dice it would have drawn. At an open table that includes a line which another player had already sent; the first player then types theirs again. While a turn waits, the turn before it is the latest again, and can be corrected and rewritten as usual.
> - **An opening** that is put back leaves its session unopened, and nothing else can be played until it has been. If the run ends first, the next run plays the opening when it starts, as for any session that has none yet.
> - **A closing** that is put back leaves its session open. `close` and `retry` both play it again. A host who stops instead leaves the session open for the next run, as at any other time.
> - **What is not put back.** A reply that is refused or cut short, a brief that is never handed over, a limit of calls or rejections, and a spent ceiling end a turn as they did before, and what the turn had done stands (D-029). A failed summary call does not end a turn (section 14). A rewrite whose call fails leaves the original turn in place, as before. And a turn cut off because the engine itself was stopped keeps what it had already done, with no narration.

From design section 12, "Determinism and testing":

> **Test cases from stage seven** (D-110). A canned reply may be a failure: `{ fail = "timed out" }`, in `model`, `narrator` or `summary`, makes that call fail with that reason, as an unreachable provider would. A turn may be `retry = true`, which plays the turn that was put back again (section 16) with the canned replies given beside it. The dice of a put-back turn are drawn again, so a list of dice is rewound, as a rewrite rewinds it.

From design section 9, "Saving and loading":

> - from stage seven, **format 4**, the stage's one change of format (D-092). The operation log gains: each action the engine runs, with its arguments and its result, before the dice it rolled and the operations it applied, so that a roll says what it was for (D-123, item 3), and with the reason in place of the result when its script failed; each model call's tokens by kind, and the model that answered (section 14, D-113); a line that marks a turn as put back, with the reason (section 16, D-110); and a line that marks where a save was carried over (below). Beside the log, a third snapshot, written once, holds the values the experience's files gave when the save was made or carried over. No line records the time of day, since the engine never reads the clock while it plays (section 12).

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **What puts a turn back:** a `ModelError` from the thinker's or the narrator's backend in a player's turn, an opening or a closing. A failed summary call does not end a turn, and a failure in a rewrite leaves the original turn standing, both as today.
2. **What is restored** is the session exactly as it stood before the turn's first line: a turn put back and one never played must be impossible to tell apart, but for the log, the tokens counted, and the turn that waits. That takes in the replay point of the turn before, so that it can still be corrected and rewritten.
3. **In the save,** one `put_back` line follows the turn's lines, with the turn's number, the log position of its first line and the reason. No snapshot is written, so both snapshots stay as the turn before left them. The turn that is played again writes its own first line, with the same number.
4. **The listener** is told in this order: `on_discard` if any of the narration had been passed on, then the notice `ModelUnreachable`, worded as now. Nothing tells it of the values that went back, so the program that runs the session reads them from the store.
5. **What waits.** The last turn put back waits until any turn writes a first line: itself again, or another. A closing that waits is played again by `close()` or `retry()`, and an opening by `open()` or `retry()`.
6. **A correction leaves it waiting.** While a turn waits, the turn before it is the latest, and correcting it, whether the correction is only recorded or rewrites that turn, does not let the waiting one go: its player's line is still unanswered. After a rewrite it is played from where the table then stands.
7. **While an opening waits,** `play_turn` and `correct` throw `std::logic_error`, as `close` does with no session open. The program that runs the session asks first.
8. **A canned failure** is a table with the one key `fail`, a text that is not empty: `{ fail = "timed out" }`. In `model` it must be the last reply. It may also be the whole of `narrator` or of `summary`.
9. **A turn with `retry = true`** plays again the turn that waits. It takes `model`, `narrator`, `summary`, `folded`, `results`, `notices`, `budget_spent` and `resume`, and no `player`, `by`, `close`, `open` or `correct`. If nothing waits, the test fails there with `no turn is waiting to be played again`.
10. **What the reader works out** from a canned failure in `model` or `narrator`: the turn plays none, so it does not count towards the turns a `correct` may name; after a closing with one, the next turn needs no `open = true`; and after an opening with one, the next turn must have `retry = true`.
11. **Running out of canned replies** is a failed call like any other, so it now puts the turn back. The runner still stops there with the words it uses today.

## What is there now

- `src/session/session.cpp`, `Session::play`, holds the turn. It logs the first line, may fold, sets `replay_point_`, runs the opening or closing action, then the thinker's loop, the brief, the narrator's call, the narration check, and last the snapshot. Both `catch (const ModelError& e)` blocks end the turn with the notice and let what it did stand.
- `Session::open` sets `began_with_` and `system_` before it calls `play`; `Session::close` sets `closed_` after it. `play` sets `session_open_`, and may empty the summary at an opening.
- `Session::correct` already restores the store and the dice from the replay point, holds the replay's lines back, and puts everything back if the replay cannot finish. Read it first.
- `Session::resume` works out which log lines a `replaced` line covers (`skipped`), replays the rest from the snapshot, and reads the turns, the summary, the lines told, the latest turn's replay point and the size of its fresh part from the log. Usage lines are counted even when skipped.
- `src/save` reads and writes `put_back` lines since BRIEF-S7-04, and nothing writes one yet.
- `src/cli/test_case.cpp` reads test cases, `test_runner.cpp` plays them, and `serve.cpp` with `--scripted` takes each turn's canned replies from a test case. `ScriptedBackend::push_failure` is there since BRIEF-S7-05.
- Tests that run out of canned replies on purpose: `tests/cli/console_tests.cpp`, `tests/cli/expected/serve_notices.jsonl`, and in `tests/session` `context_tests.cpp`, `listener_tests.cpp`, `narrate_checks_tests.cpp`, `turn_numbers_tests.cpp` and `turn_tests.cpp`.

## Interfaces you must honour

```cpp
// include/engine/session.hpp
// A turn that was put back and waits to be played again (design section 16, D-110).
struct WaitingTurn {
    enum class Kind { Player, Opening, Closing };
    Kind kind = Kind::Player;
    std::string player;   // whose line it was; empty for an opening or a closing
    std::string line;     // the line; empty for an opening or a closing
    std::string reason;   // why the call failed, as the save has it
};

// TurnResult gains, at its end:
bool put_back = false;    // a call failed, and the turn was undone; `narration`, `brief`, `thinker_text`
                          // and `flags` are then empty, and `turn` is the number it had

// Session gains:
const std::optional<WaitingTurn>& waiting() const;
// Plays the waiting turn again, from its first line. Throws std::logic_error when none waits, or once closed().
TurnResult retry(const TurnListener& listener = {});
```

```cpp
// include/engine/save.hpp: which lines of a log still stand, for whoever reads one
// For each line, whether a later `replaced` or `put_back` line undid it. Usage lines are marked like
// any other, and the reader counts them all the same.
std::vector<bool> undone_lines(const std::vector<LogRecord>& records);
// The snapshot to rebuild the store from: the latest, or the one before it when the latest was taken
// among undone lines; nullptr when neither can be used.
const Snapshot* standing_snapshot(const LoadedSave& save, const std::vector<bool>& undone);
```

`latest_turn()` after a turn was put back is what it was before the turn. `closed()` stays false, and `needs_opening()` true, after a closing or an opening that was put back.

## What to build

1. Putting back, in `Session::play`, at the two places where a call fails, for a turn that is not a replay. Keep one description of "the session before the turn" and use it whole, so that a member added later is not forgotten. The store before the turn is not another copy held for the whole session: one held while a turn is played is enough.
2. `waiting()`, `retry()`, and choices 5 to 7 in `play_turn`, `open`, `close` and `correct`.
3. `undone_lines` and `standing_snapshot` in `src/save`, taken out of `Session::resume`, which uses them. BRIEF-S7-11 (`carry`) and BRIEF-S7-12 (`chronicle`) read logs too, and must agree with it.
4. `Session::resume`: a `put_back` line whose turn is not the latest, or whose `from` is not that turn's first line, does not replay. The lines it covers are skipped but for their usage lines, which count towards both totals and not towards the last reported size of a call. A `replaced` line written later may cover a `put_back` one. What waits is the last `put_back` line with no first line of a turn after it.
5. Test cases: choices 8 to 11, in the reader and the runner, with a problem in the reader's usual form (file, line, column) for each thing refused. `serve --scripted` takes a retried turn's replies as it takes any turn's, and refuses to start on nothing new.
6. `play` and `serve` do the least that keeps them sound until BRIEF-S7-10: a put-back player's turn or closing shows its notice and they go on; a put-back opening shows its notice and ends the run.

## Tests

1. **`session_put_back`** (label `session`), with the scripted backend and no save, and again with one: for a player's turn that rolled, changed values, made an entity and whispered, and for an opening and a closing, a failure at the thinker's first call, at its second, and at the narrator's after some text. Each time the state digest, the scene, the summary, the turn number and the next roll are as before the turn; the listener was told what choice 4 says; and the tokens were counted.
2. **`session_retry`** (label `session`): the same dice in the same order; a second failure and a second retry; another player's line instead, after which nothing waits; a recorded correction, and a rewrite of the turn before, after each of which the turn still waits; a turn put back after a fold; an opening after a closing that emptied the summary.
3. **`session_put_back_resume`** (label `session`): from the save of each case in test 2, a new run gives the same digest, summary, totals, `waiting()` and next request to the model as the run that never stopped; a log with a wrong `put_back` line is refused; and a rewrite after a put-back turn can be resumed.
4. **`cli_test_case_failures`** (label `cli`): each problem of choices 8 to 10, with its position; a test case with a failure and a retry for a player's turn, an opening and a closing, one with a list of dice and one with a seed and `resume = true`; and a retry when nothing waits.
5. **`save_undone_lines`** (label `save`): a log with a rewrite, a turn put back, a turn put back inside the lines of a rewrite, and two in a row; and which snapshot is chosen for each.

Existing tests that ran out of replies change as choice 11 says. Name each one, and what it now shows.

## Files you may create or change

`include/engine/session.hpp`, `include/engine/save.hpp`, `src/session/**`, `src/save/**`, `src/cli/**`, `tests/session/**`, `tests/save/**`, `tests/cli/**`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L 'save|session|cli' --output-on-failure
ctest --test-dir build --output-on-failure
for e in v5_sample v5_coterie v5_starter; do ./build/mythosline test examples/$e; done
```

The build gives no warning; the full run has five more tests than `main` had when you started; the examples' tests pass with the same state digests as before; and the chronicle-scale test stays under 100 MB and 50 milliseconds a turn (state both figures).

## Out of scope

- The messages and commands that players use: `retry`, `put_back` and `waiting` in the front-end API, `/retry` in `play`, the client and the relay (BRIEF-S7-10, S7-13 and S7-14).
- Any change to how often a call is tried before it fails.
- Letting a player choose to undo a turn that was answered.
- Anything a turn did when the engine itself is stopped in the middle of it: that stands, as now.

## What to report back

1. The list of files you created or changed, with each existing test you changed and what it now shows.
2. The output of each command above, and which platforms you ran it on.
3. The log of a turn that was put back and then played again, from its first line to its last.
4. The list of members of `Session` you restore, and any you leave alone, with the reason.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
