Revision: 1

# BRIEF-S7-14: The relay and its page: a turn put back, and asked for again

## Goal

Let any player at a hosted table, or the host, ask for a turn that the model never answered to be played again; show on each player's page what was not played; keep from the players that a narration was flagged; and check all of it by an automated test and by hand.

## Where this brief sits

Phase 2 of stage seven. It starts once BRIEF-S7-10 (the front-end API) is merged, and runs in parallel with BRIEF-S7-11, S7-12, S7-13 and S7-15.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Client** and **relay:** `mythosline-client` (`client/`), the text front-end, and `mythosline-relay` (`relay/`), which lets players on other machines play from a browser. Both start `mythosline serve` as a child process. Neither includes an engine header nor links an engine library.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **Turn number:** every turn has a number, from 1 across the whole save (BRIEF-S6-04); `Session::latest_turn()` gives the latest.
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Seat, key:** the relay gives each player character a **seat**, reached by a link that ends in a secret **key**. Whoever has the link plays that character.
- **Host:** the person who runs the relay, at its terminal.
- **Page:** `relay/page.html`, the one web page the relay serves to each seat.
- **Server-sent events:** a web standard by which a server sends a browser a stream of short messages over one long reply.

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

From design section 19, "The relay":

> **What a player's browser uses.** Three paths, from stage six four, and from stage seven five, each beginning with the seat's key:
>
> | `POST /play/<key>/retry` | From stage seven: asks for the turn that was put back to be played again (section 16), with no body |
>
> **Lines** (D-063, D-065). The relay builds each `turn` message itself, from the seat's character and the line's text, so a page can neither speak for another character nor send any other kind of message. It writes lines to the engine's standard input one at a time, in the order they arrive from all seats, and keeps the seat of each in a queue. The engine answers every line it reads with exactly one `bad_message` or one `turn_start` to every player (section 15). So on each `bad_message` the relay takes the first seat off the queue and sends the error to that seat alone; on the first copy of each `turn_start` it takes the first seat off the queue and does nothing more, since `turn_start` already goes to every player. From stage six the same goes for the first copy of each `correction`, `turn_replaced` and `closing`, the other answers a line can get (section 15); an `opening` answers no line, and takes nothing off the queue. From stage seven that is so only of the `opening` that `ready` announces: any later one answers a `retry` (section 15). A seat's `retry` joins the queue like a line, and so does the host's, typed as `/retry`. A correction posted to a seat's `correct` path becomes a `correct` message built by the relay with that seat's character as its `player`, and joins the queue like a line. `close` is the host's: the relay sends it when the host types `/close` at its standard input, and no player's page can send it. Its place in the queue is the host's, so a `bad_message` for it goes to the relay's standard error. The relay itself refuses, with a `relay` message of kind `refused` to that seat and nothing sent to the engine: an empty line; a line longer than 4,000 bytes; and every line once a `turn_end` has reported the session's budget spent, since a turn sent then would record the line and call no model (section 15). In a session continued with its budget already spent, no `turn_end` has said so yet, so the relay passes the first line on; the relay's page closes this gap itself, by disabling its line box when `ready` reports the budget spent. Another front-end using the relay's paths could still have its first line played with no model call, as section 15 allows.
>
> **Ending** (D-065). The session ends in one of three ways. The host stops the relay, by ending its standard input or typing `/quit` there, as with the client, or by interrupting it; the relay then closes the engine's standard input, and the engine plays and saves any turns already sent, and exits (section 15). Or the engine fails, sending an `error` of kind `failed`, which the relay sends to every seat. Or the engine's output ends for any other reason. In each case the relay sends every seat a `relay` message of kind `ended`, closes every stream, refuses any further request, and exits with the engine's exit code, or with code 1 if it could not start the engine. If the engine fails before `ready`, no link is printed: the relay copies the engine's standard error to its own and exits. From stage six there is a fourth way: the host types `/close`, the engine plays the session's closing turn (section 16), every seat receives it, and the engine then exits, ending the relay as above. Stopping the relay any other way leaves the session open, for the next run on its save to continue. From stage seven, a closing turn that is put back does not end the relay: the links stay good, and the host can type `/close` again.
>
> **The page** (D-064). One HTML file, `page.html`, with its script and styles inside it, no framework and no build step. The relay reads it once, when it starts: from `--page` if given, otherwise from beside the relay program, where the build puts it; and it serves it at `/play/<key>`. The page opens the seat's stream and posts each line the player types. It shows the narration as it arrives, replaced by `turn_end`'s whole narration, and removes a reply's text on a `discard`; each `turn_start` as the speaker's line, naming their character; notices; rolls; whispers, marked as private; refusals; and a sheet of the player's own visible values, built from `state` and `change`. From stage six it also shows each turn's number, the status lines of `ready` and `turn_end`, the opening and closing, and each correction with its note; on a `turn_replaced` it strikes through the replaced turn's narration and shows the replay beneath it; it replaces its sheet with each fresh `state`; and it offers a control that corrects the latest turn, or a turn the player picks, with a note. From stage seven it shows a turn that was put back as not played, with the reason and a button that plays it again, and takes the button away once anything else is played. It ignores fields and message types it does not know. It is checked by hand, not by an automated test: `tests/acceptance/RELAY_CHECK.md` plays the two-player example's scripted test case in two browsers, with no API key.
>
> **How it is tested.** A C++ test, run by CTest on both target platforms, starts the relay on a free port of the local machine with `--scripted` and the two-player example's test case, and speaks HTTP to it with cpp-httplib's own client. It joins both seats, sends the test case's lines from the right seats, reconnects with `Last-Event-ID`, tries a wrong key, sends a line the engine refuses, and closes one seat's stream part-way. From stage six it also posts a correction that rewrites the latest turn and one from the wrong seat, which is recorded only, and closes the session from the host's standard input, and checks that each seat receives what `mythosline serve --scripted` sends it and that no seat receives a `flag`. From stage seven a second test case has a turn that is put back, which one seat asks to have played again, and a closing that is put back and asked for again. It compares what each seat receives with what `mythosline serve --scripted` sends that viewer, less `digest` and `flags`, and the digests in the relay's log with those `mythosline test` prints. It uses no network beyond the local machine.

From design section 19, what a seat receives:

> - every message the engine addresses to that seat's player character by its `viewer` field (section 15), in the order the engine sent them, unchanged except that `ready` and `turn_end` lose their `digest` field (D-065, section 17), and from stage seven `turn_end` its `flags`, which would tell the players that something had been flagged. The relay reads no other field of a message beyond `type`, `viewer`, `kind` on an `error`, `budget.spent` on a `turn_end` and, from stage seven, `opening` on `ready`. A `flag` (from stage six), which names no viewer, goes to no seat: the relay writes it to its log and its standard error, for the host (section 15, D-082);

From design section 15, "The front-end API", how a turn reads:

> - From stage seven, a turn that is put back (section 16, D-110) sends a `discard` for any narration it had sent, the `notice` of kind `model_unreachable` that says why, a `turn_end` with `"put_back": true` and an empty `narration`, whose `digest` and `status` are those of the state before the turn, and then a fresh `state` for each player. The front-end then offers to play it again, with `retry`, or lets the player send something else.
>
> - From stage six, after a turn's `turn_end` the engine checks its narration (section 17), and sends one `flag` for each kind of word it found, if any. From stage seven it checks before it sends `turn_end`, whose `flags` says how many follow, so that a front-end need not wait to see whether one comes. Nothing is held back for it: the narration has already been sent.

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

1. **What the engine sends** (settled by BRIEF-S7-10): `ready` has `opening`, true or false, and `waiting`, which is `null`, `{"kind":"turn","player":"character.ash","text":"I wait by the door."}` or `{"kind":"closing"}`. Every `turn_end` has `put_back`, `usage` and `flags`. After a turn that was put back comes a `state` for each player. `retry` is `{"type":"retry"}`, and a correction leaves the turn waiting.
2. **`POST /play/<key>/retry`** takes no body, and ignores one of up to 4,000 bytes. It answers 202 when the `retry` was passed on, and otherwise as the seat's `line` path does, with the same `relay` message of kind `refused`: after the budget was reported spent, while the session closes, and once it is over. It makes every check of the request that the `line` path makes.
3. **`/retry`** at the relay's terminal does the same for the host. A refusal goes to standard error, as for `/close`.
4. **Which `opening` answers a line.** The one that `ready` announces takes nothing off the queue. Any later one takes the first place, as a `turn_start` does.
5. **A closing that is put back** ends nothing: the relay takes lines again, from the last copy of that `turn_end`.
6. **`flags` is taken out of every `turn_end`** a seat is sent, with `digest`. `usage` and `put_back` stay.
7. **The page, for a turn put back.** Its heading gains ` (not played)`, its lines and rolls are dimmed and stay, the notice says why, and a button, `Play it again`, stands at its end. The button is there only while a turn waits: it goes when a new turn, whether the same or another, begins. While it waits for an answer it is greyed. The played-again turn has a section of its own, below, with the same number.
8. **The page, for an opening or a closing put back,** does the same. While the opening waits, the line box is greyed and its label says `The session has not opened yet.` After a closing that was put back the line box works again. For a closing the page's button is the players' way to ask, since `/close` is the host's.
9. **When `ready` has a turn that waits,** the page shows the line, `ash: I wait by the door.`, under the heading `Not played yet`, with the button; a closing that waits shows the heading and the button.
10. **A test experience of the relay's own.** The two-player example has no opening and no closing turn, so the new automated test plays a small two-player experience with `[session]` under `relay/tests/experiences/`, with a test case in which an opening, a player's turn and the closing are each put back once.

## What is there now

- `relay/relay.cpp`: `handle` reads each line from the engine; `answers_a_line` lists the types that take the first seat off `queue_`; `without_digest` drops `digest` from `ready` and `turn_end`; `closing_` and `budget_spent_` stop further lines; `host_close` queues the host's `/close` under the seat `kHost`; and the routes `/line` and `/correct` build the engine's messages. The thread that reads the relay's standard input knows `/quit` and `/close`.
- `relay/page.html`: `handlers` has one function for each type of message, `startTurn` begins a turn's section, `sections` finds one by its number, and `controls` greys the boxes. `closing` sets a flag that nothing clears today.
- `relay/tests`: `plays_corrections.cpp` is the test to copy: it starts the relay with `--scripted`, posts from the seats, and compares each seat's stream with what `serve --scripted` sends that viewer. `support.hpp` has the parts they share. `close_and_flags.cpp` uses a fake engine from `scripts/`.
- `tests/acceptance/RELAY_CHECK.md`: 13 steps by hand, in two browsers. Since BRIEF-S7-01 it names the programs by their new names.

## Interfaces you must honour

The paths, keys, numbering and refusals of the relay stay as they are. The `relay` message of kind `refused` for a `retry` has the texts of the `line` path. The page uses no address but its own seat's, no framework, and no library.

## What to build

1. The path, the host's command and the queue (choices 2 to 5).
2. What seats are sent (choice 6).
3. The page (choices 7 to 9). A page that joins late, or is reloaded, reads the whole stream again and must end up the same as one that was there.
4. The test experience and its test case.
5. `RELAY_CHECK.md`: a new part after step 13, for Linux and Windows, played with the test experience of choice 10: what each page shows for each put-back turn, the button pressed on the other player's page, a reload while a turn waits, `/retry` at the relay's terminal, and what `grep` finds in the log. Correct any step whose expected text your change alters, and renumber nothing.

## Tests

1. **`relay_plays_put_back`** (label `relay`): choice 10's test case. Each seat receives what `serve --scripted` sends that viewer, less `digest` and `flags`; one seat asks for the other's turn again; the host asks for the closing; a `retry` with nothing waiting is refused to the seat that sent it and to no other; the relay goes on after the put-back closing and ends after the real one; and the digests in the log match those of `mythosline test`.
2. **`relay_retry_refusals`** (label `relay`), with a fake engine: a `retry` after the budget is spent, while closing and once over; a wrong key; a `GET` on the path; two seats asking at once; and a later `opening` that takes the right place off the queue when lines wait behind it.

`close_and_flags.cpp` changes: no `turn_end` a seat receives has `flags`. No automated test looks at the page. Open it yourself in the browser that Playwright finds, if your machine has one, play the test case of choice 10 on two pages, and put a picture of each state (put back, asked for, played) in your report.

## Files you may create or change

`relay/**` and `tests/acceptance/RELAY_CHECK.md`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L relay --output-on-failure
ctest --test-dir build --output-on-failure
./build/mythosline validate --strict relay/tests/experiences/<name> && ./build/mythosline test relay/tests/experiences/<name>
```

The build gives no warning; the full run has two more tests than `main` had when you started, whatever other briefs add; and the test experience validates with no warning and its test passes.

## Out of scope

- The engine's messages (BRIEF-S7-10) and the text client (BRIEF-S7-13).
- A channel for a program that starts the relay, such as the desktop app: that is left for after the first release (D-118).
- Showing the story from before a continued session to a seat, tokens, or prices.
- Letting a player close the session.
- Encryption: the relay still speaks plain HTTP, behind the host's own proxy if there is one.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on. Say what of the change behaves differently on Windows, where you could not run it.
3. The pictures of the page, or that you had no browser.
4. Which steps of `RELAY_CHECK.md` you played yourself, and in what.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
