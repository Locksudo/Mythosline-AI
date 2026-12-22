Revision: 1

# BRIEF-S7-16: The release archives, the script that proves them, and the release job

## Goal

Turn one version of the repository into two archives that other people can unpack and play: one for Windows, complete in itself, and one for Linux. Give every program a version. Build each archive with one script and prove it with another, and let GitHub run both and publish a release when a version tag is pushed.

## Where this brief sits

Phase 4 of stage seven. It starts once BRIEF-S7-02 and every brief of phases 2 and 3 (04 to 15) are merged, and runs alone. It does not wait for the public repository (BRIEF-S7-03). BRIEF-S7-17 follows it. It publishes nothing: no brief pushes a version tag, and the owner alone decides when one is pushed.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Client** and **relay:** `mythosline-client` (`client/`), the text front-end, and `mythosline-relay` (`relay/`), which lets players on other machines play from a browser. Both start `mythosline serve` as a child process. Neither includes an engine header nor links an engine library.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Relay:** `mythosline-relay`, which starts the engine and serves a web page to each player.
- **MSYS2, UCRT64:** the software distribution, and the environment within it, that the Windows programs are built in. A player's Windows has neither.
- **DLL:** a library file that a Windows program loads when it starts.
- **Version tag:** a git tag such as `v0.7.0`. **Release candidate:** a release marked as not final, such as `v0.7.0-rc1`, on which the last checks are made.
- **LGPL:** a licence that lets a library be passed on as a separate file, with its licence text and with its source to be had.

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

From design section 20, "Releases":

> **When a release is made** (D-066; D-123, items 10 and 12). Pushing a **version tag**, a git tag made of `v` and a version number such as `v0.7.0`, starts the automated checks as every change does. If they pass on both target platforms, the same run makes two archives and publishes them as a release of the repository for that tag:
>
> - a Windows zip, built in MSYS2's UCRT64 environment as every Windows build is;
> - a Linux tar.gz, built inside an Ubuntu 22.04 container, so that it runs on that version, on Debian 12, and on later ones (it needs version 2.35 or later of the GNU C library).
>
> - a Linux tar.gz, built inside an Ubuntu 22.04 container, so that it runs on that version, on Debian 12, and on later ones (it needs version 2.35 or later of the GNU C library).
>
> A tag that goes on after the number, such as `v0.7.0-rc1`, makes a **release candidate**: the same archives, published but marked as not final. The checks done by hand (D-116) are made on a candidate's archives, and once they have all passed the final tag is put on the same commit. A check that fails means a fix, a new candidate, and that check again, with any other that the fix could have changed.
>
> The first version is 0.7.0: the 0 says that formats may still change, and the 7 is the stage. Each program prints its version with `--version`: the tag's in a release, and `dev` in any other build. `mythosline --version` also prints the version of the front-end API and the save format it writes, such as `mythosline 0.7.0 (protocol 3, save format 4)`, so that a front-end can refuse an engine that does not fit it before it starts a session.
>
> **What is in each archive**
>
> ```
> mythosline-<version>-windows-x86_64/        (or mythosline-<version>-linux-x86_64/)
>   bin/                 mythosline, mythosline-client, mythosline-relay; on Windows, the library files they load
>   share/mythosline/
>     page.html          the relay's page (section 19)
>     examples/          v5_starter, v5_sample and v5_coterie, with their NOTICE.md and logo
>     licences/          the engine's licence, each vendored library's, and on Windows
>                        those of each library file shipped
>   README               how to run the three programs, and where the shipped libraries' source is
> ```
>
> **On Windows** the archive is complete: it runs on a machine with no MSYS2, on Windows 10 version 1903 or later (section 3). The script that builds it finds the library files each program loads by following their imports, rather than by a list kept by hand, since MSYS2's packages change, and copies each from the UCRT64 environment with its package's licence files. They are libcurl and the libraries it loads, and GCC's run-time libraries. Some are under the LGPL, a licence that lets them be passed on as separate library files with its text and with their source to be had; MSYS2's source packages are that source, and the README says where they are. With the libcurl that uses Windows' own security library (section 4), HTTPS relies on the certificates Windows already holds. If that one does not prove itself, the archive carries the libcurl used today, and with it that build's file of trusted certificates, at the place where it looks for them, `etc/ssl/certs/`.
>
> **On Linux** the archive holds the programs and their data, and uses the system's libcurl (on Debian and Ubuntu, the `libcurl4` package), as every Linux build does (D-018).
>
> Neither archive ever carries Qt, the library the desktop app is built on: the app is packaged separately.
>
> **Proving an archive.** One script builds the archive and another proves it. The release job runs both, and so can anyone with the build tools, so that they are tested before any tag exists. The proving script unpacks the archive into a clean directory, on Windows with MSYS2 taken off the path, and there:
>
> - prints each program's `--version`;
> - runs `validate` and `test` on the three examples;
> - plays the stage-one scene's test case through the client, with `--scripted`;
> - starts the relay with `--scripted` and fetches its page;
> - on Windows, runs `check-key` with a key that is wrong on purpose, and expects the provider to refuse it. That shows at no cost that the engine reaches the provider over HTTPS from the archive, so that a missing library or certificate shows here and not on a player's computer.
>
> - runs `validate` and `test` on the three examples;
>
> - plays the stage-one scene's test case through the client, with `--scripted`;
>
> - starts the relay with `--scripted` and fetches its page;
>
> - on Windows, runs `check-key` with a key that is wrong on purpose, and expects the provider to refuse it. That shows at no cost that the engine reaches the provider over HTTPS from the archive, so that a missing library or certificate shows here and not on a player's computer.
>
> The Linux archive is proven in containers of Ubuntu 22.04, Ubuntu 24.04 and Debian 12.
>
> **Installing from source.** `cmake --install <build directory> --prefix <directory>` installs the same layout under the prefix. The relay looks for its page beside itself and then in `../share/mythosline/`, so it finds it both in an unpacked archive and after an install.
>
> **What a release promises, and what it does not.** Each version carries over the saves of the version before it (section 9); while the version begins with 0, nothing else about the formats is promised. Releases are not signed, so Windows may warn before it runs one, and there is no installer and no native package (D-066).

From design section 13, "Validator and command-line tooling":

> Each of the three programs also takes `--version`, which prints its version, and `mythosline --version` the protocol and save format numbers as well (section 20).

From design section 3, "Toolchain, platforms and hardware budget", the checks:

> **Where the checks run, from stage seven** (D-121; D-123, item 9). GitHub's standard machines build the engine and run every test on both target platforms, once for each change: on every pull request, and on every change to `main`. They are free for a public repository. Until the repository is public (section 20), GitHub does not run them, and each pull request is proven by hand on Linux and says so.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **The version** is the CMake cache variable `ENGINE_VERSION`, `dev` by default. The release job sets it from the tag, without its `v`. `--version` prints one line and exits with 0: `mythosline 0.7.0 (protocol 3, save format 4)`, `mythosline-client 0.7.0`, `mythosline-relay 0.7.0`. The two numbers come from the constants that `ready` and the save's header use, not from a second copy. `--version` stands alone on the command line; with anything else it is a mistake in the command line, code 2.
2. **Install rules** stand in one file, `cmake/install.cmake`, included last by the top `CMakeLists.txt`, and lay out what section 20 shows, on Linux and on Windows.
3. **`packaging/make_archive.cmake`** builds an archive on either platform: `cmake -DBUILD=<build directory> -DOUT=<directory> -P packaging/make_archive.cmake`. It installs the build into an empty directory with the programs stripped of debugging symbols, adds what the platform needs, and packs it with CMake's own archiver, so that it needs no tool the build does not. The archive has one top directory, named as the archive is.
4. **The Windows library files** are found with CMake's `file(GET_RUNTIME_DEPENDENCIES)`, set up for MinGW's `objdump`, looking in UCRT64's `bin` and leaving out what Windows itself provides. For each, `pacman -Qo` names its package; the package's licence files go into `share/mythosline/licences/<package>/`, and `share/mythosline/licences/PACKAGES.txt` lists each file, its package, version and licence. A library file no package owns, or a package with no licence file, stops the script.
5. **The libcurl on Windows** is the package `mingw-w64-ucrt-x86_64-curl-winssl`, in place of `mingw-w64-ucrt-x86_64-curl`, in the archive, in `build.yml` and in the README's instructions. MSYS2 builds it to use Windows' own security library, with no file of certificates and without HTTP/2. If `check-key` cannot reach the provider with it, go back to today's package and ship its `ca-bundle.crt` where that build looks for it, as section 20 says, and report what you saw.
6. **The proving script** has a form for each platform, since on Windows it must run with nothing of MSYS2: `packaging/prove_archive.sh <archive>` for a plain POSIX shell, and `packaging/prove_archive.ps1 -Archive <archive>` for the PowerShell that Windows carries, with a `PATH` of Windows' own directories. They do the same steps in the same order, print a line for each, and stop at the first that fails with an exit code other than 0. `check-key` with a wrong key is left out where the script is given `--offline` (`-Offline`).
7. **The key that is wrong on purpose** is `not-a-real-key`. The script sets it itself, for that one command only, and never reads or prints a key from the environment.
8. **The jobs** in `.github/workflows/build.yml`: the two that build and test, as they are; then one for each platform that builds its archive, the Linux one in an `ubuntu:22.04` container; then the proofs, on Windows and in containers of `ubuntu:22.04`, `ubuntu:24.04` and `debian:12`. They run on every change, so that a tag is never the first time. The last job, `publish`, runs only for a pushed tag that begins with `v`, only when all the others have passed, and is the only one with permission to write.
9. **The release** is made with GitHub's `gh release create`, with the two archives and a file of their SHA-256 sums. A tag with a `-` in it is marked as a pre-release. Its text is `packaging/RELEASE_NOTES.md`, which says what the engine is, how to start, that it needs the reader's own Anthropic key and what a night costs on the figure in the README, what is promised of saves, and that the programs are not signed.
10. **The archive's README** is `packaging/README.txt`, plain text, with the version filled in: how to run each program on each platform, how to set the key, the `libcurl4` package on Linux, Windows' warning about unsigned programs, the licences, and where the source of the shipped LGPL libraries is (MSYS2's source packages, by package and version).

## What is there now

- The top `CMakeLists.txt` adds every part in turn and gives each Windows program its UTF-8 manifest; `third_party/VERSIONS.md` lists the four vendored libraries, and BRIEF-S7-02 added `LICENSE`, the examples' notice and logo, and each vendored library's licence text.
- There are no install rules. `relay/CMakeLists.txt` copies `page.html` beside the relay in the build directory, and `relay/main.cpp` reads it from there when `--page` is not given.
- The command lines are read in `src/cli/command_line.cpp`, `client/main.cpp` and `relay/main.cpp`, each with its own `--help`. The client and the relay link nothing of the engine, and tests check it.
- `.github/workflows/build.yml` has a job `linux` and a job `windows`, on every pull request and every change to `main` (BRIEF-S7-02). The Windows one uses `msys2/setup-msys2`.
- On 22 December 2026 the newest major versions of the actions this needs were `actions/checkout@v7`, `actions/upload-artifact@v7` and `actions/download-artifact@v8`. MSYS2's `curl-winssl` was version 8.24.0; it conflicts with `curl` and provides it, so install it in the same `pacman` transaction as `cmake`, which needs one of them. With `curl` already installed, `pacman --noconfirm` does not replace it. Check these again.

## Interfaces you must honour

A build with no version given behaves as today but for `--version`. The relay looks for its page beside itself first and then in `../share/mythosline/`, from the directory of its own program, wherever it is started from. Nothing is downloaded while an archive is built, and an archive holds nothing of the machine that built it: no path, no user name, no key.

## What to build

1. The version and `--version` (choice 1), and the relay's second place for its page.
2. The install rules, `make_archive.cmake`, `README.txt` and `RELEASE_NOTES.md` (choices 2 to 5, 9 and 10).
3. The proving scripts (choices 6 and 7). They play `examples/v5_sample/scenes/tests/gate_guard.toml` through the client, with the lines a player would type, and compare what it prints with what the acceptance test expects.
4. The jobs (choices 5, 8 and 9).
5. The parts of the top `README.md` that change: the package named in the Windows instructions, and a short section for whoever makes a release, with the two scripts, the tags, and the order of the last checks. BRIEF-S7-17 writes the part on installing a release.

## Tests

1. **`cli_version`**, **`client_version`** and **`relay_version`** (labels `cli`, `client` and `relay`): the line, the exit code, and the refusal with another argument.
2. **`relay_installed_page`** (label `relay`): the relay in a `bin/` finds its page in `../share/mythosline/`, started from another directory; one beside it is taken first; with neither, it says which two places it looked in.
3. **`packaging_archive`** (label `packaging`): the two scripts, the proof with `--offline`, on the build under test, on both platforms. It leaves nothing behind outside the build directory.

## Files you may create or change

`packaging/**`; every `CMakeLists.txt` and `cmake/**`; `.github/workflows/**`; `src/cli/command_line.cpp`, `src/cli/main.cpp` and `src/cli/cli.hpp`; `client/main.cpp`; `relay/main.cpp`, and `relay/system*` for the path of the relay's own program; the tests above; and `README.md` as step 5 says.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_VERSION=0.7.0-test && cmake --build build
./build/mythosline --version; ./build/mythosline-client --version; ./build/mythosline-relay --version
ctest --test-dir build --output-on-failure
cmake -DBUILD=build -DOUT=/tmp/archives -P packaging/make_archive.cmake
sh packaging/prove_archive.sh /tmp/archives/mythosline-0.7.0-test-linux-x86_64.tar.gz --offline; echo "exit $?"
tar tzf /tmp/archives/mythosline-0.7.0-test-linux-x86_64.tar.gz | head -40
grep -rl "$HOME" /tmp/archives; strings build/mythosline | grep -c "$HOME"
```

The first line of `--version` is `mythosline 0.7.0-test (protocol 3, save format 4)`; the full run has five more tests than `main` had when you started; the proof ends with `exit 0`; and the archive has the layout of section 20.

The Windows half can be proven only on Windows. If GitHub runs the repository's jobs by then, the pull request's own run is the proof: link to it. If it still refuses, say in the pull request that the Windows archive has never been built, give the owner the exact commands to run in an MSYS2 UCRT64 shell and in PowerShell, and leave the pull request open until they have been run.

## Out of scope

- Pushing a tag, making a release, or making anything public.
- An installer, native packages, signed programs, other platforms, and automatic updates.
- The desktop app, and anything of Qt.
- Checks made by hand with a real key (BRIEF-S7-17).
- Changing how the engine uses libcurl. If the Windows library refuses a connection for a reason of its own, such as a check for withdrawn certificates that cannot be made, report it.

## What to report back

1. The list of files you created or changed.
2. The output of each command above, and which platforms you ran it on, with a link to the run if there is one.
3. For each archive: its size, its list of files, and for Windows `PACKAGES.txt`.
4. Which libcurl the Windows archive carries, and what `check-key` said with it.
5. What a tag would do, step by step, as the job now stands, and what you could not try.
6. Anything in this brief that did not hold, and every choice it left to you, one line each.
