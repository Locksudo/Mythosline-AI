Revision: 1

# BRIEF-S7-17: The checks by hand before the first release, and how to install one

## Goal

Write down, so that one person can follow it without having seen the engine built, everything that must be checked by hand before the first release: in what order, with what, at what cost, and what each check should show. Bring the two documents that exist up to date with stage seven, write the two that are missing, and tell a reader of the front page how to install and start a release.

## Where this brief sits

The last brief of stage seven. It starts once BRIEF-S7-16 is merged, and runs alone. It changes documents only. The checks themselves are the owner's to make, on a release candidate, after this is merged: the brief spends nothing and publishes nothing.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Client** and **relay:** `mythosline-client` (`client/`), the text front-end, and `mythosline-relay` (`relay/`), which lets players on other machines play from a browser. Both start `mythosline serve` as a child process. Neither includes an engine header nor links an engine library.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Session zero:** a scene in which the Storyteller and the player build the world and the player's character before play begins (design section 16).
- **Carry over:** to write a new save from an old one, so that a chronicle goes on after its experience's files or the save format have changed (the command `mythosline carry`, BRIEF-S7-11).
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Relay:** `mythosline-relay`, which starts the engine and serves a web page to each player.
- **Release candidate:** a release marked as not final, such as `v0.7.0-rc1`, on whose archives the last checks are made.
- **Model roles:** the **thinker** decides what happens and calls the tools, the **narrator** writes what the player reads, and the **summary** shortens old turns. One model plays all three unless told otherwise.
- **Ceiling:** the most tokens a session may use before the engine stops calling the model.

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
> A tag that goes on after the number, such as `v0.7.0-rc1`, makes a **release candidate**: the same archives, published but marked as not final. The checks done by hand (D-116) are made on a candidate's archives, and once they have all passed the final tag is put on the same commit. A check that fails means a fix, a new candidate, and that check again, with any other that the fix could have changed.
>
> **On Windows** the archive is complete: it runs on a machine with no MSYS2, on Windows 10 version 1903 or later (section 3). The script that builds it finds the library files each program loads by following their imports, rather than by a list kept by hand, since MSYS2's packages change, and copies each from the UCRT64 environment with its package's licence files. They are libcurl and the libraries it loads, and GCC's run-time libraries. Some are under the LGPL, a licence that lets them be passed on as separate library files with its text and with their source to be had; MSYS2's source packages are that source, and the README says where they are. With the libcurl that uses Windows' own security library (section 4), HTTPS relies on the certificates Windows already holds. If that one does not prove itself, the archive carries the libcurl used today, and with it that build's file of trusted certificates, at the place where it looks for them, `etc/ssl/certs/`.
>
> **On Linux** the archive holds the programs and their data, and uses the system's libcurl (on Debian and Ubuntu, the `libcurl4` package), as every Linux build does (D-018).
>
> **What a release promises, and what it does not.** Each version carries over the saves of the version before it (section 9); while the version begins with 0, nothing else about the formats is promised. Releases are not signed, so Windows may warn before it runs one, and there is no installer and no native package (D-066).

From design the decision log, D-116, "What must pass before the first release?" (quoted):

> A: everything still open by hand passes before the first release. That is: the automated tests on both platforms, with new tests for the four failure paths of a streamed call (D-047); the archives proven on a machine with no developer tools; the live test's chronicle carried over (D-092) and a session of about ten turns on Claude Opus 5.6 played and closed on the release itself; `LIVE_CHECK.md` parts 1 to 5, and step 8 of part 6 (Claude Fable 5.2 as the thinker); `RELAY_CHECK.md` on Windows, in Edge and one other browser; and the hardware budget (D-022) on a real machine with one virtual CPU and 512 MB of memory.

From design section 9, "Saving and loading":

> **Carrying a save over, from stage seven** (D-092). The content hash still refuses a save once any file of its experience changes (D-007), so that a stray edit never changes a chronicle by itself. To go on with the changed files, the user runs `mythosline carry` (section 13). It reads the old save and the experience as it now stands, and writes a new save in a directory of its own. The old save is only read, and stays as a way back. The same command is the way from an older save format to the newest, whether or not a file has changed.
>
> **What does not fit.** A value from play that the files no longer allow (its name is gone, it is outside its range or over its length, or it refers to something that no longer exists) is left out, and what the files or the schema give takes its place. Every one is reported. Some things a chronicle cannot do without, and if one is missing the command says so and writes nothing: the player character of any line in the story; the kind of an entity made in play; that entity's ID, if a file now uses it; the scene being played; and any value that has nothing to take its place. The author mends the files and runs the command again. Without `--to`, the command only prints its report.
>
> **Limits of a carried save.** Its latest turn cannot be rewritten (section 16), because the state before that turn belongs to the old files; it can still be corrected, and the first new turn can be rewritten as usual. A format-3 save did not keep the files' starting values, so for one of those the report names every value changed in play that differs from what the files now say, without knowing which of them the files changed. Files cannot be changed under a running session: the engine reads them once, when it starts. From the first release on, each version of the engine carries over the saves of the version before it (D-123, item 12).

From design section 16, "Players, turns and sessions":

> **A turn the model never answered, from stage seven** (D-110). When a call to the model fails, because the provider cannot be reached, says it is failing, or breaks off part-way (section 11), the turn has no narration to end with. Before stage seven such a turn stood: its line was recorded and its number used up, nothing said why, and an opening that failed was never played. From stage seven it is **put back**, on these terms:
>
> - **What is undone.** The store, the dice, the scene, the summary and the window return to where they were before the turn, and its number is free again. Any narration already sent is withdrawn. The turn's lines stay in the log, marked as put back and with the reason, and the tokens it used still count (section 14). A roll or a whisper that a player has already read cannot be unread, but the fresh `state` each front-end is sent shows none of its effects (section 15).
> - **Playing it again.** The turn then waits, in the save too, so that a later run can still play it. `retry`, which a player types as `/retry` in `play` and in the text client, plays it from the start: the same line from the same player, or the same opening or closing, with the same state and the same dice in the same order. So nobody can fish for a better roll, and a roll already seen is usually seen again. Any player may ask for it.
> - **Playing something else.** One turn waits at a time. Any line played instead lets it go for good, with only the log to show it, and draws the dice it would have drawn. At an open table that includes a line which another player had already sent; the first player then types theirs again. While a turn waits, the turn before it is the latest again, and can be corrected and rewritten as usual.
> - **An opening** that is put back leaves its session unopened, and nothing else can be played until it has been. If the run ends first, the next run plays the opening when it starts, as for any session that has none yet.
> - **A closing** that is put back leaves its session open. `close` and `retry` both play it again. A host who stops instead leaves the session open for the next run, as at any other time.
> - **What is not put back.** A reply that is refused or cut short, a brief that is never handed over, a limit of calls or rejections, and a spent ceiling end a turn as they did before, and what the turn had done stands (D-029). A failed summary call does not end a turn (section 14). A rewrite whose call fails leaves the original turn in place, as before. And a turn cut off because the engine itself was stopped keeps what it had already done, with no narration.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **Five documents,** each with one job: `RELEASE_CHECK.md` (new) is the list, with a line for every check; `LIVE_CHECK.md` holds the checks that call a real model; `RELAY_CHECK.md` the relay's page, with no key; `SMALL_SERVER_CHECK.md` (new) the hardware budget; and `README.md` says how to install.
2. **`RELEASE_CHECK.md`** is a table: the check, where its steps are, on which machine, whether it needs a key, about how long and how much money, and an empty column each for the candidate's version, the date and the result. The checks stand in the order to make them: what is free and quick first, and nothing that costs money until `mythosline check-key` has been accepted. Under it: what to do when one fails (a fix, a new candidate, that check again and any other the fix could have changed), and that the final tag goes on the same commit as the last candidate.
3. **The checks are made on the candidate's own archive,** unpacked, not on a build. Each document begins by setting two shell variables, `BIN` for the archive's `bin` and `EXAMPLES` for its examples, and every command uses them. Where a step needs a test case or a small program from the repository, it says so and names the tag to check out.
4. **The parts with a real model are played once, on Windows,** which is the owner's machine. The automated tests cover both platforms, and the Linux archive is proven in containers. Each step keeps its Linux command for whoever wants it.
5. **The cost.** For each part of `LIVE_CHECK.md`, give the number of turns and of model calls its steps make, and an estimate in US dollars with its working. Two figures bound it: the live test of December 2026 cost about 8 cents a turn on Claude Opus 5.5, in a chronicle far larger than the sample; and a turn in the small sample can be estimated with the engine's own rule, a third of the bytes in tokens, at the prices on Anthropic's page on the day you write. Give the total for parts 1 to 5 at the head of your pull request: the owner was promised it before any credit is spent.
6. **Parts 1 to 5 are played on Claude Opus 5.6,** the default, and are rewritten for a stage-seven engine. The notes "On a stage-two engine", "On a stage-six engine" and so on go: each step says what this engine does. No step is dropped. Where two parts check the same thing, the second says that the first one's result will do.
7. **Part 6** becomes the session on the release. Its steps 1 to 7 passed in December 2026 on the stage-six engine, so they stay for later releases, corrected as below. What is played now is a new **part 7**: the live test's chronicle carried over, about ten turns on Claude Opus 5.6, one correction, and the closing; and then part 6's step 8, with Claude Fable 5.2 as the thinker.
8. **The live test's save is evidence and is never touched.** It is `C:\Temp\v5_starter` on the owner's machine. Part 7 first copies it, and carries over the copy. No document may name that directory as one to write to or to delete: part 6's save on Windows takes another name.
9. **The small server** is any rented Linux machine with one virtual processor and 512 MB of memory, with a system the Linux archive runs on. It gets no API key. The check runs `test --stats` on the chronicle-scale experience, which `acceptance_chronicle_scale` writes on the owner's own machine and `scp` copies over; then the relay with the two-player example's scripted test case, played from two browsers through an SSH tunnel; and reads each program's peak memory from `/proc/<pid>/status`. It passes under the design's limits: engine under 100 MB and 50 ms a turn, relay under 50 MB. It ends with deleting the server.
10. **The page of `RELAY_CHECK.md`** is played in Edge and one other browser, on Windows, from the archive.

## What is there now

- `tests/acceptance/LIVE_CHECK.md` has six parts, one for each stage, each with what it proves, what to prepare, its steps with the exact commands and what they print, and what to report. The parts gained a note at each later stage in place of being rewritten. Their commands use `./build/`, and several read `log.jsonl` with `grep` and `awk`. Save format 4 (BRIEF-S7-04, S7-08) changed lines that these commands read, such as the usage lines, so each one has to be tried again.
- What is wrong in it today, found in the live test: part 6's step 2 counts turns that were played again; its steps 3 and 4 look for rolls in the save that `play` now shows (BRIEF-S7-10); its step 6 assumes that the night is over; and it says that a chronicle stops at the first change to the starter's files, which `carry` ends (BRIEF-S7-11).
- Also new since it was written: the ceiling counts one session (BRIEF-S7-08), an unanswered turn is put back and `/retry` plays it again (BRIEF-S7-09, S7-10), the starter has the full sheet (BRIEF-S7-15), and `check-key`, `chronicle` and `carry` exist.
- `tests/acceptance/RELAY_CHECK.md` has 13 steps and the part that BRIEF-S7-14 added.
- `packaging/README.txt`, in each archive, says how to run the programs. The top `README.md` has a front page (BRIEF-S7-02) and a section for whoever makes a release (BRIEF-S7-16).

## Interfaces you must honour

The numbers of `LIVE_CHECK.md`'s parts stay, since the decision log names them. A key is only ever read from the environment: no document asks for one on a command line or in a file, and each ends with unsetting it.

## What to build

1. `RELEASE_CHECK.md` (choice 2). It covers everything D-116 lists, and nothing else.
2. `LIVE_CHECK.md` (choices 3 to 8). Say at the start of part 1 what must be true of the account: credit on it, and Anthropic allowed to keep requests for 30 days, which Claude Opus 5.6 and Claude Fable 5.2 ask for. Check this against Anthropic's documentation on the day, and link to it. Say what a refusal over it looks like, and that Claude Opus 5.5 can be chosen with `--model`.
3. Part 7, with what to look for: what `carry` reports, that the Storyteller asks for the ratings the new sheet added, that the narration still knows the chronicle's people, how many of the narration check's flags were right, whether a hidden roll ever shows, and the wait before the first word.
4. `SMALL_SERVER_CHECK.md` (choice 9) and `RELAY_CHECK.md` (choices 3 and 10).
5. `README.md`: a section "Installing a release", for Windows and for Linux: what to download, how to check its sum, unpacking, Windows' warning about unsigned programs, `libcurl4`, setting the key for one shell, `check-key`, and the first session of the starter, with what a night costs. A reader who has never compiled anything should be able to follow it.

## Tests

No automated test is added or changed. Instead, run yourself every command in the five documents that needs no key and no second machine, from an unpacked archive built with BRIEF-S7-16's script, and correct what does not print what the document says. For the steps that need a key, run the same command with `--scripted` or read the code to settle what it prints, and list each line you could not see for yourself.

## Files you may create or change

`tests/acceptance/RELEASE_CHECK.md`, `tests/acceptance/LIVE_CHECK.md`, `tests/acceptance/RELAY_CHECK.md`, `tests/acceptance/SMALL_SERVER_CHECK.md` and `README.md`.

## Commands that prove the work is done

```
grep -n 'build/\|engine-client\|engine-relay\|Opus 5.5' tests/acceptance/*.md
grep -n 'Temp.v5_starter' tests/acceptance/*.md
grep -n 'sk-ant' -r tests/acceptance/*.md README.md packaging
ctest --test-dir build --output-on-failure
```

The first prints only lines you can explain, such as the choice of Claude Opus 5.5 as another model; the second only the line of part 7 that copies the save; the third nothing; and the full run passes with as many tests as before.

## Out of scope

- Making any of the checks that need a key, a rented machine or the owner's computer.
- Pushing a tag, or making a release.
- Changing a program. If a check cannot be written because a program does not do what the design says, report it.

## What to report back

1. The estimate for parts 1 to 5, for part 7 and for part 6's step 8, with the working.
2. The list of checks in the order of `RELEASE_CHECK.md`, with the owner's time for each, and in all.
3. Which commands you ran, on what, and which lines of the documents you could not see for yourself.
4. The output of the commands above.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
