Revision: 1

# BRIEF-S5-05: Checking one part while another is broken

## Goal

Let an agent check its own part of an experience while another agent's part is broken. Today `engine validate` checks everything and reports every problem, but a broken file elsewhere can bury the agent's own part in problems that are not its fault, and if any file has a problem the scripts are not loaded at all, so a script's own mistakes go unseen. From stage five `validate` builds as much as it can: a file with a problem of its own is **left out**, so nothing that needs what it says is checked; every other check is made, scripts included; and a check that could not be made because it needed a left-out file prints as a **note**, which never counts as a problem. `validate --only <directory>` then exits with code 0 once that directory's own files are clean, whatever state the rest is in.

## Where this brief sits

Phase 2 of stage five. It starts once BRIEF-S5-03 (owners, `snapshot` and `owns`) is merged, because its files pass to you from that brief: read what it added to `src/cli/` and `src/game/` first. It runs in parallel with BRIEF-S5-04 (Windows names) and BRIEF-S5-06 (the relay), and BRIEF-S5-01 (a fresh Lua state for every run) may still be running; none of them touches your files. BRIEF-S5-07 (warnings and the rule file) starts once you are merged and adds warnings to what you build here, so build the count line and the printing with a third kind in mind.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to four of its build are finished and merged on `main` (commit 1fd489f or later). You are working on stage five: tooling for several AI agents authoring one experience at once, and a relay that lets players on other machines join a session. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path (`characters/marcus.toml` is `character.marcus`). An ID is the kind, a dot and the file's name.
- **Agent:** here, an AI program that writes part of an experience, such as its rules or its scenes, working beside other agents. Each agent **owns** some entries at the top level of the experience, named in the owners table of `experience.toml`.
- **Player:** a person playing in a session. **Player character:** a character that the experience lists for a player to play. A player is named everywhere by the ID of their player character.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`engine serve`, design section 15). Every message from the engine but `error` is addressed to one player, its **viewer**.
- **Client:** `engine-client`, the text front-end in `client/`, a separate program that starts `engine serve` as a child process.
- **Relay:** `engine-relay`, new in stage five, in `relay/`: a separate program that starts `engine serve` as a child process and lets each player play their seat from a web browser over HTTP.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies, a seed or a list of dice, and the state expected at the end. `engine test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage five (design section 2, quoted)

> Several agents building one experience at once, each able to show that it stayed in its own files; and players on other machines joining a session through a browser. Releases wait until stage 7 (D-069).
>
> **What is built**
>
> - Ownership checks (section 18, D-019): an owner for every entry at the top level of an experience, `experience.toml` included, and two new subcommands, `engine snapshot` and `engine owns`, which report every changed file outside one owner's part.
> - A partial build in `validate` (section 18, D-026): a file with problems is left out, everything else is still checked, scripts included, and a check that needed a left-out file prints as a note that does not count against the agent.
> - Warnings (section 18, D-060): five fixed warnings in `validate`, `--strict` to make them fail the run, and an optional rule file, `lint.toml`, in which an experience states its own house style as data.
> - Isolated script runs (section 6, D-028): a fresh Lua state for every run, with the cost of a run measured and reported.
> - Names outside the ANSI code page on Windows (section 3, D-027): every Windows program declares UTF-8 as its active code page in a manifest built into it.
> - The relay (section 19, D-049, D-061 to D-065): `engine-relay`, a separate C++ program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms, using the vendored cpp-httplib. It starts `engine serve` as a child process, prints one secret join link per player character, and serves one plain web page through which each player plays their seat from a browser. The relay's first brief is a small streaming server and its test, which must build and pass on the Windows checks before any other relay brief starts; if it fails, part 1 of D-049 and D-061 return to the user (D-070).
> - Both sample experiences gain an owner for `experience.toml` and a `lint.toml`, and pass `validate --strict` with no warnings.
>
> **Done when**
>
> - `validate --strict` passes on both sample experiences with no warning; and on test fixtures, each of the five fixed warnings and each kind of rule in a rule file is reported with the right file, line and column, with exit code 0 without `--strict` and 1 with it;
> - on a fixture whose `scenes/` holds a broken file, `validate --only rules` reports the problems in the rules directory's own files and scripts, prints a note for each check it could not make, and exits with code 0 once `rules/` is clean, with no network, on both target platforms;
> - a scripted test, with no network and on both target platforms, has three stand-in agents build one experience in parallel, each in its own copy made from the same starting point, one of them also changing a file another owns: each agent's `engine owns --since` reports exactly the planted file, naming its owner, and exits with code 1, while the others exit with code 0; the same lists given on standard input give the same reports; and once the copies are merged, `validate` and `test` pass on the result;
> - a script that writes a global in `run`, and one that changes a library table, leave nothing behind for the next run, on both target platforms; every earlier test passes with the same state digests; and the cost of a script run is reported with the stage's figures, within the hardware budget in section 3;
> - on Windows, `engine validate` accepts an experience named by a path holding characters outside code page 1252, and the client and the relay start the engine from such a path;
> - a C++ test drives the relay over HTTP on the local machine, with no other network, on both target platforms, running the two-player example's scripted test case: each seat joined by its link receives exactly the messages `engine serve --scripted` sends that viewer, less the `digest` field; a seat that reconnects naming its last message receives the rest; a wrong key is refused; a line the engine refuses reaches only the player who sent it; a seat that leaves does not stop the session for the other; and when the engine ends, every open stream is told and closed;
> - the page is played by hand in two browsers against the relay running the same scripted test case, with no API key (`tests/acceptance/RELAY_CHECK.md`), and a live two-player session through the relay can be saved, stopped and continued (`LIVE_CHECK.md` part 5, run by hand with an API key);
> - every earlier test still passes on both target platforms, and `engine serve` and the relay stay within the hardware budget in section 3.
>
> **Not in stage five:** encryption inside the relay; accounts or anything that knows a person beyond their seat; more than one session per relay, or more than one relay per session; seating fewer players than the experience lists (D-050); a seat that sees everything; ownership finer than an entry at the top level of an experience, and the engine reading version-control history (D-019); rule files that run scripts or regular expressions (D-060); a ruleset shared by several experiences without copying it; releases and `cmake --install` (D-066), the programs' released names (D-067) and the engine's own licence (D-068), all stage 7; macOS; the Storyteller gaps that `docs/storyteller-lessons.md` in the engine repository lists, such as entities made in play, visibility that changes during play and a context built from who is present (stage 6).

Stages six and seven come later and are not yours (design section 2, quoted):

> ### Stage 6: the Storyteller
>
> Rests on: D-069.
>
> What long play needs from the engine, worked from `docs/storyteller-lessons.md` in the engine repository. Not yet planned.
>
> ### Stage 7: packaging and release
>
> Rests on: D-069, D-066; D-067 and D-068 are deferred to it.
>
> Ready-built archives for Windows and Linux, made by the automated checks when a version tag (a git tag such as `v0.5.0`) is pushed, and `cmake --install` for a build from source (D-066), with the programs' names and the engine's own licence settled first. Not yet planned.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds. From stage five every Windows program (the engine, the client and the relay) declares UTF-8 as its **active code page** (the character encoding Windows uses for text passed to a program as plain bytes, such as its command line) in an application manifest built into it with MSYS2's resource compiler, `windres` (D-027). So a path in any script, Greek or Japanese as much as French, can be named on the command line. This needs Windows 10 version 1903 (May 2019 Update) or later; on an earlier Windows the declaration is ignored and such names work only within the machine's own code page, as before. The relay needs Windows 10 or later in any case (D-061).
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
> The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6).

### Third-party code (design section 4, quoted)

> | Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
> |---|---|---|---|
> | toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
> | Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
> | nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
> | libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; tests do not need it |
> | cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests, built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proves it on the Windows checks before any other relay brief starts (D-061, D-070) |
>
> The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. From stage seven the Windows release is to carry libcurl's library files and the files they load, each with its licence (D-066).

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON), libcurl (HTTPS, Anthropic backend only) and, from stage five, cpp-httplib (HTTP, relay only). Do not add any other library, including a unit-test framework, a JSON-lines library, a process library or a threading library. Each dependency stays confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`, included as `<json.hpp>` through the `nlohmann_json` CMake target) | `.cpp` files only, never a header under `include/`; also the client under `client/` and the relay under `relay/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |
| cpp-httplib (`third_party/httplib/httplib.h`, through the `httplib` CMake target; from BRIEF-S5-02) | files under `relay/` only |

The **client** (`client/`) and the **relay** (`relay/`) are separate programs outside the engine. Neither includes an engine header (nothing from `include/engine/` or `src/`) nor links an engine library (no CMake target whose name starts with `engine_`, not even `engine_warnings`). The test `client_independent` checks this for `client/`; from BRIEF-S5-06, `relay_independent` checks it for `relay/`.

### Repository layout and who owns what in stage five

The repository is as stage four left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop), `src/cli` (the `engine` program, built as `build/engine`: `validate`, `test`, `play` and `serve`), `client/` (the text client `engine-client`), `examples/v5_sample` (the solo sample, nine test cases), `examples/v5_coterie` (the two-player example, two test cases, whose `rules/` is a byte copy of the sample's) and `tests/acceptance`. Public headers are in `include/engine/`. Stage five adds `relay/`, `cmake/` and `tests/windows/`.

Stage five is built by nine briefs. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `include/engine/script_host.hpp`, `src/script/**`, `tests/script/**` | BRIEF-S5-01 (a fresh Lua state for every run) |
| `third_party/**`; `relay/**` (new); and, in the top-level `CMakeLists.txt`, the one line `add_subdirectory(relay)` | BRIEF-S5-02 (the relay's first proof: cpp-httplib streaming on both platforms) |
| `include/engine/game.hpp`, `src/game/**`, `tests/game/**`, `src/cli/**`, `tests/cli/**` | BRIEF-S5-03 (owners, `snapshot` and `owns`) |
| the top-level `CMakeLists.txt`; `cmake/**` (new); `tests/windows/**` (new) | BRIEF-S5-04 (Windows names: the UTF-8 manifest) |
| `include/engine/game.hpp`, `src/game/**`, `tests/game/**`, `src/cli/**`, `tests/cli/**`; and `load_scripts`: its declaration in `include/engine/session.hpp`, its definition in `src/session/session.cpp`, and its tests under `tests/session/` | BRIEF-S5-05 (checking one part while another is broken) |
| `relay/**`; `client/**` | BRIEF-S5-06 (the relay) |
| `include/engine/doc.hpp`, `include/engine/loader.hpp`, `src/loader/**`, `tests/loader/**`, `include/engine/game.hpp`, `src/game/**`, `tests/game/**`, `src/cli/**`, `tests/cli/**`, `examples/**`; and `tests/acceptance/expected_coterie_test_output.txt` | BRIEF-S5-07 (warnings and the rule file) |
| `relay/page.html`; `tests/acceptance/RELAY_CHECK.md` (new) and `tests/acceptance/LIVE_CHECK.md` | BRIEF-S5-08 (the relay's page) |
| `tests/acceptance/**`, `tests/windows/**`, `README.md` | BRIEF-S5-09 (acceptance) |

Files pass from one brief to a later one only once the earlier brief is merged: `relay/**` passes from S5-02 to S5-06, and `relay/page.html` from S5-06 to S5-08; the top-level `CMakeLists.txt` passes from S5-02 to S5-04; `game.hpp`, `src/game/**`, `tests/game/**`, `src/cli/**` and `tests/cli/**` pass from S5-03 to S5-05 and from S5-05 to S5-07; `tests/windows/**` passes from S5-04 to S5-09; and S5-07's and S5-08's files in `tests/acceptance/` pass to S5-09. Every public header not named above is frozen (`model.hpp`, `store.hpp`, `value.hpp`, `dice.hpp`, `save.hpp`, `hash.hpp`, `problem.hpp`, `schema.hpp` and the rest, and every declaration in `session.hpp` but `load_scripts`), and so are `src/common`, `src/store`, `src/dice`, `src/model`, `src/save`, `src/session` but for `load_scripts`, `tests/support`, `tests/skeleton` and `.github/workflows/build.yml`: do not change them. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each engine part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS cli`); the client's tests carry the label `client`, the relay's `relay`, and the tests under `tests/windows/` the label `windows`.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 a fresh Lua state for every run, 02 the relay's first proof, 03 owners, `snapshot` and `owns` | at once; these three run in parallel |
| 2 | 04 Windows names, 05 checking one part while another is broken, 06 the relay | 04 and 06 once 02 is merged **with its tests passing on the Windows checks**; 05 once 03 is merged. These three run in parallel (01 may still be running) |
| 3 | 07 warnings and the rule file, 08 the relay's page | 07 once 05 is merged; 08 once 06 is merged. These two run in parallel |
| 4 | 09 acceptance | 01, 04, 07 and 08 are merged |

Briefs that run at the same time own disjoint files, so their work can be merged in any order. BRIEF-S5-02 is the relay's first brief on purpose (decision D-070): no other relay brief starts until its small streaming server and test build and pass on the Windows checks of the continuous-integration workflow. If they cannot be made to, the relay's choice of library (D-049 part 1, D-061) goes back to the project's owner before anything else is built on it.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable. Engine code starts no thread and no process. The relay is not engine code: it uses threads and a secure random source, as BRIEF-S5-06 describes.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order. Wherever players are listed or messages are copied to several players, use the order of the experience's `players` list.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
- Add a new member at the end of an existing struct, and a new parameter at the end of a function with a default, so that existing code keeps compiling.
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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass. At the start of stage five there are 167 tests in a normal build and 169 in one without libcurl (which adds `cli_play_no_backend` and `cli_serve_no_backend`) on Linux, and one fewer on Windows (166 and 168), where `client_terminal`, which needs a POSIX terminal, is not built.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push: Ubuntu with GCC, and Windows in MSYS2's UCRT64 environment. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

No test may reach the network beyond the local machine or need an API key. Nothing you do in this brief calls the Anthropic API: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

From design section 13, "Validator and command-line tooling" (quoted):

> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17). From stage five it builds what it can when some files have problems, printing notes for the checks it could not make; it gives warnings, which `--strict` turns into failures; and it checks an experience's rule file and applies it (section 18).

and

> Every problem is printed as `file:line:column: message`. The program exits with code zero only if there were no problems, so another program or agent can rely on it. The option `--only <directory>` limits the report to files in one directory, so an agent can check its own part while other agents' parts are mid-edit. From stage five, a file with problems in another directory no longer stops the agent's own scripts being checked, and `validate` also prints notes and warnings, each marked as such (section 18).
>
> ```
> $ engine validate my_experience --only scenes
> scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'
> 1 problem
> ```

From design section 18, "Authoring with several agents" (quoted):

> **Checking one part while another is broken** (D-026). `validate` builds as much of the experience as it can. A file with any problem is left out of the build. Its ID still exists, because IDs come from paths (section 7), so a reference to it still resolves; but nothing that needs what the file says is checked. Everything else is checked as usual, scripts included. A check that could not be made, because it needed a file that was left out, prints as a **note** at the place where the check would have been made:
>
> ```
> $ engine validate my_experience --only characters
> characters/marcus.toml:12:1: note: could not check: depends on rules/schema/character.toml, which has problems
> no problems, 1 note
> ```
>
> For example, an entity's values need its kind's schema file, and a check of a script's parameters needs the action's file. A note is never a problem and never changes the exit code. With `--only <directory>`, `validate` prints the problems, notes and warnings in that directory's files, and exits with code 0 when that directory's own files have no problem. A full `validate`, with no `--only`, is still the final word on the whole experience: it exits with code 0 only when no file has a problem. `engine test`, `play` and `serve` still need an experience with no problem at all, since a test case plays the whole game.

### Choices already made for this brief

These were settled with the design (its report's items 7 to 9 and 16) and are not yours to change:

1. A note prints as `file:line:column: note: could not check: depends on <file>, which has problems`. The last line counts all three kinds, as in `no problems, 1 note`, or `2 problems, 1 note, 3 warnings`. (Warnings come in BRIEF-S5-07.)
2. The partial build is the same with or without `--only`, and `--only` only filters what is printed. A left-out file's ID still resolves, so no false "unknown reference" appears.
3. `engine test`, `play` and `serve` still need an experience with no problem at all, and that includes `test --only`, since a test case plays the whole game.
4. `validate` also checks each script in a state of its own. (BRIEF-S5-01 makes every load use a fresh Lua state; you need do nothing for this, and your work must be correct whether or not it is merged yet.)

## What is there now

- `src/cli/validate.cpp`: `check_experience(root)` loads the experience (`load_experience`), builds it (`build_game`, which appends the loader's problems and its own), and calls `load_scripts` only if there were no problems at all. `run_validate` prints every problem in the `--only` directory (`in_directory`), then `no problems`, `1 problem` or `<n> problems`, and exits with code 0 if it printed none. `CheckedExperience` (`src/cli/cli.hpp`) holds the experience, the game, the sorted problems and `runnable` (no problem at all). `run_tests` (`src/cli/test_runner.cpp`), `run_play` (`src/cli/console.cpp`) and `run_serve` (`src/cli/serve.cpp`) call `check_experience` and refuse to run when `runnable` is false, printing the problems.
- `src/game/game.cpp`: `Builder::build()` reads `experience.toml`, then every schema file, then every action file, then every other entity file, in that order, and records problems as it goes. It already copes with a file the loader could read only in part (`lossy_`: a syntax error or a date), by not reporting checks that such a file might have failed only because keys were left out. That stays as it is.
- `src/session/session.cpp`: `load_scripts(game, host)` loads the script of every action in `game.actions` (once per script), reports a script that does not load, and compares the parameter names of each script's `run` with the action's declared parameters, reporting a mismatch at the action. Its declaration is in `include/engine/session.hpp`. The session calls it at its start; `check_experience` calls it too.
- `tests/cli/` has fixtures with problems (`broken_ref`, `broken_test`, `mixed`, `mismatch` and others) and expected outputs for them.

## Interfaces you must honour

### Which files are left out

- A **file with problems** is a document or script that has at least one problem of its own after this brief's rules are applied: a problem the loader found in it, or one found by a check made in it.
- Checks are made in an order in which a file's own problems are known before any check that needs what the file says: `experience.toml`, then schema files, then action files, then the other entity files, then scripts, as the builder already reads them. If you find a check that needs a file read later in that order, put it after that file's own checks, and say so in your report.
- When a check made in file A needs what file B says, and B has problems, the check is not made. In its place one **note** is recorded: in file A, at the place where the first such check would have been made (the position of the value, key or entry being checked; `1:1` for a script), saying that it depends on B. One note per pair of files: a second check in A that needs B adds no second note. A note is never a problem, so it never makes A a file with problems.
- Checks that need only IDs (whether a reference names an existing ID, and the kind an ID names) need no other file's content, since IDs come from paths (section 7). So a left-out file's ID still resolves, and no "unknown reference" appears for it.
- Known checks that need another file (find every one in `src/game/` and `load_scripts`, and list them in your report):
  - every check of an entity's values against its kind's schema needs that schema file (design section 18's example: `characters/marcus.toml` needs `rules/schema/character.toml`);
  - the comparison of a script's `run` parameters with its action's declared parameters needs the action's file; the note is in the script, at `1:1`;
  - the audiences and `owner` of an action or a value, wherever they need a schema file or an action file (section 17).
- **Scripts are always loaded.** Every script that an action's file names is loaded and checked (its syntax, its top level, and that it defines `run`) whether or not other files have problems, and whether or not the action's own file has problems, as long as the action file's `script` value could be read. A script that no action names is not loaded, as now.

### What `build_game` and `load_scripts` give

- Add to `include/engine/game.hpp`:

  ```cpp
  // A check that could not be made because it needed a file with problems (design section 18).
  struct Note {
      SourcePos pos;            // where the check would have been made
      std::string depends_on;   // the file it needed, relative to the experience root
  };
  ```

  and give `build_game` a last parameter with a default, `std::vector<Note>* notes = nullptr`, which receives the notes when it is not null. The build itself is the same whether or not it is null: there is one way of building, the partial one. Its comment says so, and that the `Game` may still be used only if no problem was appended.
- `load_scripts` gains last parameters with defaults that tell it which files have problems and where to put its notes (for example `const std::set<std::string>& with_problems = {}` and `std::vector<Note>* notes = nullptr`), so that the session's call to it is unchanged. Its declaration in `include/engine/session.hpp` and its definition in `src/session/session.cpp` are the only parts of the session you may change.
- `check_experience` makes the partial build, always loads scripts as above, and keeps the notes, sorted by position, in `CheckedExperience`. `runnable` is still true only when there is no problem at all.

### What `validate` prints

- Each problem as now, and each note as `file:line:column: note: could not check: depends on <file>, which has problems`, the two kinds together in order of file, line and column (a problem before a note at the same place).
- With `--only <directory>`, only the problems and notes whose file is in that directory, as now for problems.
- The last line counts what was printed: `no problems`, `1 problem` or `<n> problems`, followed, only when a note was printed, by `, 1 note` or `, <n> notes`. So a run that prints no note ends exactly as it does today.
- Exit code 0 when no problem was printed, 1 otherwise. Notes never change it.

```
$ engine validate tests/cli/fixtures/partial_schema --only characters
characters/guard.toml:4:1: note: could not check: depends on rules/schema/character.toml, which has problems
characters/marcus.toml:4:1: note: could not check: depends on rules/schema/character.toml, which has problems
no problems, 2 notes
```

(The positions are illustrative; the fixture decides them.)

### `test`, `play` and `serve`

Unchanged in what they accept: any problem anywhere stops them, `--only` included. What they print when they refuse is the problems, as now, and no notes. Because the build is now partial, some problems that a broken file used to cause in other files become notes, so the list a refusing command prints can be shorter than before; that is expected.

## What to build

1. The partial build in `src/game/`, with the rules above.
2. The changes to `load_scripts`.
3. `check_experience`, `CheckedExperience`, `run_validate` and a `format_note` beside the other formatting in `src/cli/`.
4. Fixtures and tests, below.

Every existing expected output that changes must change only because a problem became a note or a script problem is now found; list each changed file in your report with the reason. If any other expected output would change, stop and report it.

## Tests

Fixtures, each a copy of `tests/cli/fixtures/good` with a small change, each described in a comment in `tests/cli/CMakeLists.txt` beside the tests that use it:

- **`partial_scenes`**: `scenes/gate.toml` has a TOML syntax error.
- **`partial_script`**: as `partial_scenes`, and `rules/actions/feed.lua` has a Lua syntax error.
- **`partial_schema`**: `rules/schema/character.toml` has a problem of its own (for example a value declared with a kind that does not exist), so both characters' value checks are left out.
- **`partial_action`**: `rules/actions/check.toml` has a problem of its own (for example a parameter declared with a kind that does not exist), and `rules/actions/check.lua` is unchanged.

Label `cli`:

1. **`cli_validate_partial_rules_clean`**: `validate fixtures/partial_scenes --only rules` prints `no problems`, exit code 0. (This is stage five's "done when": the rules directory is checked, scripts included, while `scenes/` is broken.)
2. **`cli_validate_partial_rules_script`**: `validate fixtures/partial_script --only rules` prints the syntax error in `rules/actions/feed.lua` and `1 problem`, exit code 1. Before this brief the script was not loaded and the run printed `no problems`.
3. **`cli_validate_partial_scenes`**: `validate fixtures/partial_scenes --only scenes` prints the syntax error and `1 problem`, exit code 1.
4. **`cli_validate_partial_note`**: `validate fixtures/partial_schema --only characters` prints a note for each of `characters/guard.toml` and `characters/marcus.toml`, each depending on `rules/schema/character.toml`, and `no problems, 2 notes`, exit code 0.
5. **`cli_validate_partial_full`**: `validate fixtures/partial_schema` (no `--only`) prints the schema file's problem(s), the two notes and `<n> problem(s), 2 notes`, exit code 1, and no problem in `characters/`.
6. **`cli_validate_partial_action`**: `validate fixtures/partial_action --only rules` prints the problem in `rules/actions/check.toml`, a note at `rules/actions/check.lua:1:1` depending on it, and `1 problem, 1 note`, exit code 1. The script is still loaded: show it by a second run on a copy of the fixture in which `check.lua` also has a Lua syntax error, which adds that problem (write that copy as its own fixture, `partial_action_script`).
7. **`cli_test_partial_refused`**: `test fixtures/partial_scenes --only rules` refuses as `test` refuses today: it prints the syntax error in `scenes/gate.toml` and `tests not run: the experience has problems`, exit code 1.

Label `session`, in a new file `tests/session/load_scripts_tests.cpp` registered in `tests/session/CMakeLists.txt` (the one line you may add there):

8. **`session_load_scripts_partial`**: `load_scripts` with no files marked as having problems behaves as before (the same problems, no notes); with an action's file marked, its script is still loaded and a load problem in it is still reported, and the parameter comparison gives a note at the script's `1:1` instead of a problem.

Label `game`, in `tests/game/`:

9. **`game_partial`**: experiences built in memory: a schema file with a problem gives one note per entity file of that kind and no problem in those files; a reference to an entity whose file has a problem resolves; an entity file whose schema is clean is still checked fully next to one that is broken; a second check in the same file needing the same file adds no second note; with `notes` null the problems are the same.

Every existing test must pass, with expected outputs changed only as allowed above.

## Files you may create or change

`include/engine/game.hpp`, everything under `src/game/`, `tests/game/`, `src/cli/` and `tests/cli/`; the declaration of `load_scripts` in `include/engine/session.hpp`, its definition in `src/session/session.cpp`, the new file `tests/session/load_scripts_tests.cpp` and its one line in `tests/session/CMakeLists.txt`. Nothing else: not the loader, not `src/script/`, not `examples/`, not `tests/acceptance/`.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/cli/fixtures/partial_schema --only characters
./build/engine validate tests/cli/fixtures/partial_scenes --only rules
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly nine more tests than before your change (other briefs running at the same time add tests of their own, so count against the `main` you started from). The two `validate` runs on fixtures print what tests 4 and 1 expect. `validate` on the sample prints `no problems` with exit code 0, and `test` on it prints exactly `tests/acceptance/expected_test_output.txt`.

## Out of scope

- Warnings, `--strict` and `lint.toml` (BRIEF-S5-07).
- Any change to what the loader reports or to how it reads a file. If the loader would need to change, stop and report it.
- Letting `test`, `play` or `serve` run an experience that has a problem anywhere.
- Notes for test cases: `validate` does not check test cases beyond what the loader and the builder check today.
- Any change to the session beyond `load_scripts`'s parameters.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Every check in `src/game/` and `load_scripts` that needs another file's content, and which file; and any you had to move later in the order of checks.
4. Every existing expected output you changed, and why.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
