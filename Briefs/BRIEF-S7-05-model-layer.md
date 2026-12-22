Revision: 1

# BRIEF-S7-05: The model layer: tokens by kind, failures under test, a check of the key, and Claude Opus 5.6

## Goal

Make every reply say which model answered and how many of its tokens were read from and written to a cache. Give the scripted backend canned failures. Test, against a small web server on the local machine, the ways a streamed call can fail. Add a check of an API key that costs nothing. Make Claude Opus 5.6 the default model.

## Where this brief sits

Phase 2 of stage seven. It starts once BRIEF-S7-01 (the rename) is merged, and runs in parallel with BRIEF-S7-04 (save format 4) and BRIEF-S7-02. BRIEF-S7-08 records the kinds of tokens, BRIEF-S7-09 uses the canned failures, and BRIEF-S7-12 makes the key check a command.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (BRIEF-S7-09).
- **Backend:** one implementation of the model interface, `ModelBackend`. There are two: the Anthropic backend, which calls the provider over HTTPS through libcurl, and the scripted backend, which returns canned replies and is used by tests.
- **Streaming:** receiving a reply piece by piece as the model writes it, as **server-sent events** (lines of text over one long HTTP reply).
- **Prompt cache:** the provider keeps the start of a request for a few minutes, so that the same start costs less the next time.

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

From design section 11, "The model interface":

> A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. `ModelBackend` does not change in stage six, and `Request` changes in one way: a tool's definition may carry the JSON schema of its whole input, which `engine.create`'s values and `engine.look`'s choice of `id` or `words` need, since a list of parameters can describe neither (D-099). A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). From stage seven it also says how many of the tokens sent were read from a cache and how many were written to one (section 14), and which model answered (D-113); a backend with no cache reports none. The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is. From stage seven a call that fails, rather than being refused, puts the whole turn back (section 16, D-110).
>
> **When a call is tried again.** The Anthropic backend tries a call three times in all when the provider says it is busy or failing, or when no connection can be made. Once any of a streamed reply's text has arrived, it does not try again, since players may have read it. A call that breaks off, or that is silent for 120 seconds, fails. What the engine does with a turn whose call has failed is in section 16.
>
> **What Claude Opus 5.6 asks for** (D-097; Anthropic's migration guide, read on 2026-12-22). Three of its rules matter here. It is offered only to an account that keeps requests for 30 days, unless the provider has agreed otherwise. It refuses a request in which an earlier part of a conversation that holds its reasoning has been changed. And it always reasons before it answers, which counts against the limit on a reply. The engine is built for the last two already (above and below), but no live call has shown it, and if either of the first two fails, every call is refused. So a live session on Claude Opus 5.6 comes before the release (D-116).
>
> Nothing that only one provider has appears in the interface. How and when to cache is no part of it, and from stage seven it carries only the counts of cached tokens, which any provider with a cache reports. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports. From stage six it also marks a second cache point at the end of the window of recent turns, which it finds from the shape of the request: the last message before the newest player message (D-079).

From design section 12, "Determinism and testing":

> **Test cases from stage seven** (D-110). A canned reply may be a failure: `{ fail = "timed out" }`, in `model`, `narrator` or `summary`, makes that call fail with that reason, as an unreachable provider would. A turn may be `retry = true`, which plays the turn that was put back again (section 16) with the canned replies given beside it. The dice of a put-back turn are drawn again, so a list of dice is rewound, as a rewrite rewinds it.
>
> **A stand-in for the provider, from stage seven** (D-116). Four ways in which a streamed call can go wrong had no test, since each needs a fault on the network (D-047): a stream that breaks off, one that falls silent, one that ends in an error event, and the rule that none of them is tried again once text has arrived. A test now runs the Anthropic backend against a small web server on the local machine, built from cpp-httplib (section 4), which behaves in each of these ways, with the 120-second limit set to a second or two. It uses no key and no network beyond the local machine.

From design section 13, "Validator and command-line tooling" (the command BRIEF-S7-12 builds on your check):

> - **`check-key`** (from stage seven, D-113) asks the provider whether it accepts the key in `ANTHROPIC_API_KEY`, and whether that key may use the models that `--model` names, or the default ones. It asks for each model's description, which should cost no tokens (D-113's fact to verify). It prints one line that begins with `accepted`, `refused` or `unreachable`, with the provider's reason after it, and exits with code 0 only for the first. It cannot tell whether the account keeps requests for as long as a model asks (section 11).

From design section 14, "Context and cost":

> **Tokens by kind, from stage seven** (D-113). The provider charges differently for four kinds of token: **fresh** (sent, and not read from a cache), **cached** (sent, and read from one), **written** (sent, and stored for next time) and **output** (the model's reply, its reasoning included). The engine records all four for every call, with the role that made it and the model that answered (section 9), and tells front-ends the same for each turn (section 15). It keeps no prices, which change and belong to the provider, so a front-end that shows a cost works it out from prices the user gives it. The budget and the ceiling still count every kind alike.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **`Response::input_tokens` keeps its meaning,** the whole prompt with cached tokens included, since the budget and the ceiling count it. The two new counts are parts of it: `cached_tokens` is what the provider calls `cache_read_input_tokens`, and `written_tokens` is `cache_creation_input_tokens`. A call's fresh tokens are what is left.
2. **`Response::model`** is the `model` the provider's reply names, which may be longer than the name asked for. It is empty when the reply names none.
3. **A canned failure** makes `complete()` throw `ModelError` with the reason given and nothing else, before any text is passed on. It takes its place in the queue of replies.
4. **Requests need not be kept.** The scripted backend keeps every request it receives, as now, unless it is told not to; it always counts them. `mythosline test` is told not to in BRIEF-S7-08, which brings down the memory of the largest test.
5. **The key check** sends `GET <base_url>/v1/models/<model>` once for each different model named, in the order given, with the same two headers as a real call. It stops at the first that is not answered with 200.

   | What came back | Result |
   |---|---|
   | 200 for every model | accepted |
   | any other status from 400 to 499 but 429 | refused, with the provider's reason |
   | 429, 500 to 599, or no connection, after the same tries as a real call | unreachable, with the reason |
   | no key given, or a key with a line break in it | refused, with the words `complete()` uses, and nothing sent |
   | a model name with a character other than an ASCII letter, a digit, `.`, `-` or `_` | refused: `'<name>' is not a model's name`, and nothing sent |
   | a build without libcurl | unreachable: `this build has no Anthropic backend` |

6. **The key is a secret.** As now, it appears in no message, exception or log, and libcurl's own logging is never turned on. A test looks for it in every reason the check gives.
7. **The default model** is `claude-opus-5-6` for every role, at the efforts already set. Only `AnthropicConfig::model` holds it; the command line and its help read it from there.
8. **How a call is tried again does not change.** Three tries in all for a busy or failing provider or a connection that cannot be made; none once any of a streamed reply has arrived; failure after `timeout_seconds` of silence. The new test shows it.
9. **cpp-httplib in one engine test.** The stand-in is built from the vendored cpp-httplib, which until now only the relay used. No engine code includes it: only `tests/model/provider_failures_test.cpp` does (D-061, D-124).

## What is there now

- `include/engine/model.hpp`: `Response` has `content`, `stop`, `input_tokens` and `output_tokens`.
- `src/model/anthropic_json.cpp`: `reply_figures` reads the provider's four figures, and `reply_response` adds the three input figures into `input_tokens` and the reply's figures into `AnthropicUsage`. Both the whole-reply reader and `AnthropicStreamReader` go through it. In a stream, the model's name arrives in the `message_start` event.
- `src/model/anthropic_backend.cpp` is the only file that includes libcurl. `post_once` makes one POST; `complete` holds the loop of tries. A streamed call has no limit on its whole length: it fails when less than one byte a second arrives for `timeout_seconds` (libcurl's low-speed limit), and connecting has the same limit. `anthropic_backend_off.cpp` stands in for it in a build without libcurl.
- `src/model/anthropic_detail.hpp` holds what needs no network: the URL, which statuses are tried again, how long to wait (a `retry-after` header is honoured, up to 30 seconds; otherwise 1 second and then 4) and the words for an error status.
- `src/model/scripted_backend.cpp` keeps a queue of replies and a list of every request. Many tests in `tests/session` and `tests/cli` read `requests()`.
- The default model, `claude-opus-5-5`, is named in `AnthropicConfig`, in a comment in `src/cli/roles.cpp` and one in `src/cli/roles.hpp`, in `tests/cli/expected/help.txt`, in `tests/cli/role_options_tests.cpp`, and in the request bodies that `tests/model` compares.

## Interfaces you must honour

New members last; existing ones keep their names and meaning. `ModelBackend` does not change.

```cpp
// include/engine/model.hpp: Response gains, at its end
int cached_tokens = 0;     // the part of input_tokens read from a cache
int written_tokens = 0;    // the part of input_tokens written to a cache
std::string model;         // the model that answered, as the provider names it; may be empty

// include/engine/scripted_backend.hpp: ScriptedBackend gains
void push_failure(std::string reason);   // the call that reaches it throws ModelError(reason)
void keep_requests(bool keep);           // true to begin with; false forgets those kept and keeps no more
std::size_t calls() const;               // how many times complete() was called
// remaining() counts replies and failures alike.

// include/engine/anthropic_backend.hpp
std::string model = "claude-opus-5-6";   // in AnthropicConfig

enum class KeyState { Accepted, Refused, Unreachable };
struct KeyCheck {
    KeyState state = KeyState::Unreachable;
    std::string reason;    // empty when accepted
};
// Asks the provider about each of `models`, sending no prompt. Never throws for what the provider says.
KeyCheck anthropic_check_key(const AnthropicConfig& cfg, const std::vector<std::string>& models);
```

## What to build

1. The three members of `Response`, filled in by both readers.
2. The scripted backend's failures, its count, and keeping requests or not.
3. `anthropic_check_key`, sharing the headers, the tries and the words of an error with `complete`, and its counterpart in a build without libcurl. Put what needs no network in `anthropic_detail.hpp`, so that it is tested in both builds.
4. The default model, and the places that name it.
5. The stand-in and the tests.

## Tests

Label `model`, each its own test executable:

1. **`model_token_kinds`** (both builds): the same reply read whole and streamed gives the same `cached_tokens`, `written_tokens` and `model`; `input_tokens` is the sum of the three input figures as before; figures that are missing count as 0; and a reply that names no model leaves `model` empty.
2. **`model_scripted_failures`** (both builds): replies and failures come out in the order pushed; a failure passes no text and throws exactly its reason; `calls()` counts both; and with `keep_requests(false)`, `requests()` is empty while `calls()` goes on.
3. **`model_provider_failures`** (only in a build with libcurl): the Anthropic backend against a stand-in on a free port of 127.0.0.1, over plain HTTP, with a made-up key. The stand-in counts the requests it receives. For a streamed call:
   - the stream breaks off after some text: `ModelError`; the text already passed is what was sent; one request;
   - the stream falls silent after some text, with `timeout_seconds` at 1: `ModelError`; one request. libcurl measures speed over several seconds, so allow it up to 20;
   - the stream ends in an error event after some text: `ModelError` with the provider's message; one request;
   - status 529 twice with `retry-after: 0`, then a good reply: the reply; three requests;
   - status 529 every time with `retry-after: 0`: `ModelError`; three requests;
   - status 400: `ModelError` with the provider's message; one request.
4. **`model_check_key`** (only in a build with libcurl): each row of the table in choice 5 that a stand-in can show; the path and the headers it received; two roles with one model asked about once; and the made-up key in no reason. The rows that send nothing are tested in both builds, in `model_anthropic_backend`.

A computer may be set to send its web traffic through a proxy. Give tests 3 and 4 the environment `no_proxy=127.0.0.1` and `NO_PROXY=127.0.0.1` in CMake, so that they never leave the machine.

Existing tests change only where they hold the old default model's name. Name each one you changed.

## Files you may create or change

`include/engine/model.hpp`, `include/engine/scripted_backend.hpp`, `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**`; and, for the default model's name alone, `src/cli/roles.cpp`, `src/cli/roles.hpp`, `tests/cli/role_options_tests.cpp` and `tests/cli/expected/help.txt`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L model --output-on-failure
ctest --test-dir build --output-on-failure
./build/mythosline --help
./build/mythosline test examples/v5_sample
git grep -n 'claude-opus-5-5' -- src include tests/cli tests/model
```

The build gives no warning; each `ctest` run prints a line that starts `100% tests passed`; the full run has four more tests than `main` had when you started in a normal build, and two more in the other; the help names `claude-opus-5-6` as the default; the sample's tests pass with the same state digests as before; and the last command prints nothing but lines whose model name is only an example, each of which you list.

## Out of scope

- Recording the kinds of tokens in the save or sending them to a front-end (BRIEF-S7-08 and S7-10).
- The test case keys `fail` and `retry`, and telling `mythosline test` to keep no requests (BRIEF-S7-08 and S7-09).
- The command `check-key` (BRIEF-S7-12).
- Any call to the real provider. Whether asking about a model costs nothing, and whether Claude Opus 5.6 accepts the engine's requests, are checked by hand before the release.
- The README and `LIVE_CHECK.md`, which other briefs own.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on.
3. How long `model_provider_failures` takes, and how long the silent stream took to fail.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
