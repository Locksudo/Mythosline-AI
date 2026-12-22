Revision: 1

# BRIEF-S7-08: What a turn leaves in the save, and what the token ceiling counts

## Goal

Write into the save what each roll was for, and each model call's tokens by kind. Report a turn's tokens by kind to the program that runs the session. Count one session against the token ceiling, not the whole chronicle. Take the save's lock when a session starts. Bring down the memory of the largest test.

## Where this brief sits

Phase 2 of stage seven, after BRIEF-S7-07. BRIEF-S7-04 made room in the save format for the new lines and BRIEF-S7-05 made the model layer report the kinds of tokens; this brief makes the session use both. BRIEF-S7-09 (a turn put back) and BRIEF-S7-10 (the front-end API) build on it.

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
- **Session:** one sitting of play, from its opening turn to its closing turn, in an experience whose `experience.toml` has `[session]`. A session may span several runs of the program. In code, the class `Session` is one run.
- **Kinds of token:** **fresh** (sent, and not read from a cache), **cached** (read from one), **written** (stored for next time) and **output** (the reply).
- **Ceiling:** the most tokens a session may use before the engine stops calling the model.
- **Thinker, narrator, summary:** the three roles in which the engine calls the model.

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

> - from stage seven, **format 4**, the stage's one change of format (D-092). The operation log gains: each action the engine runs, with its arguments and its result, before the dice it rolled and the operations it applied, so that a roll says what it was for (D-123, item 3), and with the reason in place of the result when its script failed; each model call's tokens by kind, and the model that answered (section 14, D-113); a line that marks a turn as put back, with the reason (section 16, D-110); and a line that marks where a save was carried over (below). Beside the log, a third snapshot, written once, holds the values the experience's files gave when the save was made or carried over. No line records the time of day, since the engine never reads the clock while it plays (section 12).
>
> **One program per save, from stage seven** (D-123, item 2). In the live test two programs had one save open, and the older one could have written out-of-date state over the newer. From stage seven the engine locks a save for as long as it may write to it, through a lock file inside the save, and a second program that would write to it is refused with a message that says so and a fixed reason (section 15). The operating system holds the lock and lets go of it when the program ends, however it ends, so a crash never leaves a save locked. A command that only reads a save (`chronicle`, `corrections`) takes no lock and works while the save is being played, and `carry` refuses to read a save that another program is playing. On Windows a file cannot be replaced while another program is reading it, so the engine tries a refused replacement again for a short while before it gives up. The lock is for programs on one machine; a save on a network drive may not honour it.

From design section 14, "Context and cost":

> - an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, the narrator's and summary calls included, and is kept in the save so that the ceiling still holds after a resume.
>
> **What the ceiling counts, from stage seven** (D-112). The ceiling is there to stop a fault that calls the model over and over, and a fault happens within one session. So for an experience with sessions the count is of one session: it starts at nothing with each opening (section 16) and holds across a resume as long as that session is open. The calls of a turn that was put back or rewritten count like any other. The closing turn may pass the ceiling, so that a session's record is always made; the turn's own limit of 8 model calls still bounds it. The save also keeps the whole chronicle's total, for information: nothing limits it. An experience without sessions keeps the rule above, with the whole save as its one session. Until stage seven the engine counted the whole save for every experience, and the live test's chronicle had used 68% of the starter's 2,000,000 tokens by its third night, though most of them were cached ones, which cost a twentieth as much (D-108).
>
> **Tokens by kind, from stage seven** (D-113). The provider charges differently for four kinds of token: **fresh** (sent, and not read from a cache), **cached** (sent, and read from one), **written** (sent, and stored for next time) and **output** (the model's reply, its reasoning included). The engine records all four for every call, with the role that made it and the model that answered (section 9), and tells front-ends the same for each turn (section 15). It keeps no prices, which change and belong to the provider, so a front-end that shows a cost works it out from prices the user gives it. The budget and the ceiling still count every kind alike.

From design section 16, "Players, turns and sessions":

> - **With the budget spent.** When the session's ceiling has been reached, an opening or closing turn still runs its action, which needs no model, and is recorded with no narration, as any turn is then (section 15). From stage seven the ceiling counts one session (section 14, D-112), so an opening always starts with the whole of it to spend, and the closing turn is played in full even when the ceiling has been reached.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **An action's line** comes first of all the lines its call writes: the action, then its rolls, then its operations. A call whose script failed leaves the action's line with `error`, then its rolls, and no operation. A call refused before its script ran leaves no line. The opening and the closing action are logged in the same way, with `{}` for arguments.
2. **A usage line** carries the kinds and the model of every call, whatever role made it. Fresh tokens are never written: they are the input less the other two.
3. **`TurnResult::usage`** has one entry for each role and model that answered in the turn, in the order of their first calls. A rewrite's entries are the replay's.
4. **Where the ceiling's count starts.** In an experience with `[session]` it is nothing until the session's opening turn begins, and counts every call from then until the session's closing turn has ended. When a run continues a save whose session is open, it is the sum of the usage lines since that session's first opening line. When no session is open, it is 0. With no `[session]`, it is the whole save, as now.
5. **What counts.** Every call that was made, those of a turn that was rewritten or put back included. An opening that was put back and is played again does not start the count again.
6. **The closing turn is never stopped by the ceiling:** neither its thinker's calls, nor its narrator's, nor its folding of the summary. Its calls are counted. The limit of 8 model calls a turn still holds.
7. **Two figures.** `Session::tokens_used()` becomes what the ceiling counts, and the new `Session::tokens_total()` is the whole save's.
8. **Taking the lock.** `Session::resume` takes the save's lock before it reads the save, holds it while the session lives, and leaves no new file behind in a directory that it refuses. The order is: `SaveLock::take_if_there`; `load_save`; and, when nothing was held because the save had no lock file, `SaveLock::take` and `load_save` again. A new session takes the lock when it makes its save.
9. **A reason a program can act on.** Every `SaveError` that `Session::resume` throws carries a `SaveProblem`: a new one, `Changed`, when the experience's files are not the ones the save was made with; and `Unreadable` when the log does not replay or the snapshot cannot be used. The message for `Changed` gains, at its end, `; 'mythosline carry' makes a new save from it`.
10. **The largest test's memory.** `run_tests`, which `mythosline test` uses, and `serve --scripted` tell the scripted backends to keep no requests. `run_test_case` leaves that to its caller, since some tests read them. The checks that compared `requests().size()` use `calls()`.

## What is there now

- `src/session/session.cpp`: `run_action` appends a roll line for each roll and then the operations; `usage_record` and `count_tokens` write a usage line and add to `tokens_total_`; `spent` in `Session::play` compares that total with the ceiling; `Session::resume` adds up every usage line. A rewrite puts `tokens_total_` back when it fails and then adds the replay's usage lines.
- A replay's lines are held back until it has finished, and its usage lines are kept if it fails.
- `Session::resume` calls `load_save` and later `SaveWriter::open(dir)`, which since BRIEF-S7-04 takes the lock itself, only at the end.
- `src/cli/test_runner.cpp`: `check_turn` compares `requests().size()` with the replies pushed, and the check after `resume` compares `tokens_used()` before and after. The scripted backends keep every request, which took the largest test to 96 MB of the 100 MB that the design allows.
- `src/cli/serve.cpp`: `budget_json` writes `tokens_used()` as `used`. Its meaning changes with this brief and its form does not; BRIEF-S7-10 adds the total. A comment in `widen` says that the store refuses a reference to no entity, which has not been so since BRIEF-S7-06.
- `src/cli/test_case.cpp`: the reader's `ids_` holds the ID of every document, schemas included.
- Of the examples only `v5_starter` has `[session]`, with a ceiling of 2,000,000.

## Interfaces you must honour

```cpp
// include/engine/save.hpp: SaveProblem gains, at its end
Changed        // the experience's files are not the ones the save was made with

// include/engine/session.hpp
// What the calls of one role, answered by one model, used in a turn.
struct RoleUsage {
    std::string role;            // "thinker", "narrator" or "summary"
    std::string model;           // as the provider names it; may be empty
    int calls = 0;
    std::int64_t fresh = 0;
    std::int64_t cached = 0;
    std::int64_t written = 0;
    std::int64_t output = 0;
    friend bool operator==(const RoleUsage&, const RoleUsage&) = default;
};
// TurnResult gains, at its end:
std::vector<RoleUsage> usage{};
// Session gains, and tokens_used() changes its meaning:
std::int64_t tokens_used() const;    // what the ceiling counts: one session's tokens, or the whole save's
                                     // for an experience with no [session]
std::int64_t tokens_total() const;   // the whole save's tokens, across every session
```

`TurnResult::tokens_used` stays the turn's input plus output. The sum over `usage` of `fresh + cached + written + output` equals it.

## What to build

1. The action's line, in `run_action` and nowhere else. Its arguments are the model's own JSON text, already read as an object, and its result is the text the brief and the `action` message carry; each must be valid UTF-8 in the log, as every line is.
2. The kinds and the model on each usage line, and `TurnResult::usage`.
3. The two counts, in play and on a resume. A rewrite that fails must leave both as if only its calls had been added.
4. The ceiling of choices 4 to 6.
5. The lock, and the reasons, in `Session::resume`.
6. In `src/cli`: the runner's checks and its memory (choice 10), the comparison of `tokens_total()` after a resume, the comment in `serve.cpp`, and a test case's references, which should refuse a schema's ID as `validate` does since BRIEF-S7-06.

## Tests

1. **`session_action_lines`** (label `session`): the lines of an action that rolls and changes values, of one whose script fails after a roll, of one refused for its arguments, and of an opening action; and a resume from each.
2. **`session_usage_kinds`** (label `session`): canned replies with cached and written tokens and two models' names; the usage lines, `TurnResult::usage` and its sum, for a plain turn, one with a summary call and a rewrite.
3. **`session_ceiling_one_session`** (label `session`): the count is 0 before an opening, starts at the opening, holds across a resume in mid-session, and is 0 again after a resume that follows a closing; a second session has the whole ceiling; a closing turn is played in full with the ceiling passed, its fold included; an ordinary turn then would not have been; a rewritten turn's calls count; and in an experience with no `[session]` nothing has changed.
4. **`session_resume_reasons`** (label `session`): the `SaveProblem` of each refusal, and that a directory which is not a save, or is a format-3 one, holds no new file afterwards; a save already open in this program is refused as `Open`, and can be opened once the first session has ended.
5. **`cli_serve_action_reference`** (label `cli`): through `serve --scripted`, a `change` whose value refers to an action reaches the players who may see it, and nothing more is sent.

Many existing tests hold a save's log line by line, or a total after several sessions; they change where a line or a figure does. `examples/*/tests` must not change, except where a test case of the starter reaches the ceiling, which you then report.

## Files you may create or change

`include/engine/session.hpp`; `include/engine/save.hpp`, for the one word; `src/session/**`, `src/cli/**`, `tests/session/**`, `tests/cli/**`. If a test of another part holds a save's log or its token count, change that and name it in your report.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L 'session|cli' --output-on-failure
ctest --test-dir build --output-on-failure
ctest --test-dir build -R chronicle_scale -V
for e in v5_sample v5_coterie v5_starter; do ./build/mythosline test examples/$e; done
```

The build gives no warning; the full run has five more tests than `main` had when you started; the examples' tests pass with the same state digests as before; and the chronicle-scale test prints a peak memory well under the 96 MB it had (state the figure, and its slowest turn).

## Out of scope

- Putting a turn back (BRIEF-S7-09). `SaveProblem::Changed` and the reasons are only thrown here; `serve` sends them in BRIEF-S7-10.
- New fields in any front-end message, and printing rolls in `play` (BRIEF-S7-10).
- Reading a save without playing it (BRIEF-S7-12).
- Prices, or any limit on what a whole chronicle uses.
- The starter's number, 2,000,000, which stays.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on.
3. The largest test's peak memory and slowest turn, before and after.
4. The log of one turn of `examples/v5_sample` as it is now, from its first line to its last.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
