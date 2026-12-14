Revision: 1

# BRIEF-S5-04: Windows names: a UTF-8 manifest in every program

## Goal

On Windows, let the engine, the client and the relay be given paths in any script, Greek or Japanese as much as French. Each of the three programs gets an application manifest built into it that declares UTF-8 as its active code page, so the bytes Windows hands a program for its command line, and the bytes a program hands Windows for a path, are UTF-8 whatever the machine's own code page is. You add the manifest to the build, prove that each program ends up with exactly one manifest and that it says UTF-8, and prove with a test that the engine and the client work on an experience under a directory named in Greek and Japanese. On Linux nothing changes.

## Where this brief sits

Phase 2 of stage five. It starts once BRIEF-S5-02 (the relay's first proof) is merged with its tests passing on the Windows checks, because that brief adds the line `add_subdirectory(relay)` to the top-level `CMakeLists.txt`, which passes to you. It runs in parallel with BRIEF-S5-05 (checking one part while another is broken) and BRIEF-S5-06 (the relay), and BRIEF-S5-01 may still be running; none of them touches your files. BRIEF-S5-06 makes the relay's program, `engine-relay`; your build gives it the manifest whenever that target exists, so it does not matter which of you is merged first. BRIEF-S5-09 (acceptance) adds the relay's leg to your test of paths once both are merged.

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

From design section 2, stage five's list of what is built (quoted):

> - Names outside the ANSI code page on Windows (section 3, D-027): every Windows program declares UTF-8 as its active code page in a manifest built into it.

From the same section, stage five's "done when" (quoted):

> - on Windows, `engine validate` accepts an experience named by a path holding characters outside code page 1252, and the client and the relay start the engine from such a path;

Section 3, quoted above under "Platforms and toolchain", says how: a manifest built in with MSYS2's resource compiler `windres`, needing Windows 10 version 1903 or later.

### Choices already made for this brief

These were settled with the design (its report's items 20 and 21) and are not yours to change:

1. One manifest file is built into all three programs. It declares UTF-8, keeps the compatibility entries that MSYS2's default manifest carries (so nothing is lost if it replaces that one), and the build checks that each program ends up with exactly one manifest.
2. A Windows CTest test makes an experience under a directory named with Greek and Japanese characters, then validates it and starts the client and the relay on it. (You build the engine's and the client's legs; BRIEF-S5-09 adds the relay's once the relay exists.)

## What is there now

- The top-level `CMakeLists.txt` adds every part with `add_subdirectory`, the client last, then (from BRIEF-S5-02) `relay`. It declares `project(ttrpg_engine LANGUAGES C CXX)`; no resource compiler is enabled.
- The engine is the target `engine`, made in `src/cli/CMakeLists.txt` (not yours) and built as `build/engine.exe`. The client is `engine-client`, made in `client/CMakeLists.txt` (not yours), built as `build/engine-client.exe`. Once BRIEF-S5-06 is merged, the relay is `engine-relay`, made in `relay/CMakeLists.txt`.
- Programs take their command line as narrow strings (`int main(int argc, char** argv)`), which the C runtime makes from Windows' wide command line using the active code page, and pass paths to `std::filesystem::path` and the C library as narrow strings. Without a manifest the active code page is the machine's own (code page 1252 on a Western European Windows), and a character it cannot hold becomes `?`. The client starts the engine with `CreateProcessA` (`client/platform_windows.cpp`), which reads its narrow command line in the active code page too.
- GCC in MSYS2 links MSYS2's own default manifest into every program it links: an object file, `default-manifest.o`, from the package `mingw-w64-ucrt-x86_64-windows-default-manifest`, which GCC finds on its search path. It declares the program compatible with Windows versions up to Windows 10 and asks for no raised privileges. What happens when a program brings a manifest of its own as well has differed between versions of the GNU linker: reports include a program built with the second manifest left orphaned in its resources, and a link that fails with `.rsrc merge failure: duplicate leaf`. Find out with the toolchain the workflow installs; that is part of this brief.
- A newer MinGW-w64 C runtime may refuse to start a program whose wide command line cannot be turned into the active code page exactly; a UTF-8 manifest avoids that too. You need not rely on it.
- The workflow's Windows job runs on GitHub's `windows-latest` runner in MSYS2's UCRT64 environment, which is Windows Server 2022 or later and so honours the manifest. The workflow is frozen: do not change it.

## Interfaces you must honour

- **`cmake/utf8_manifest.cmake`** defines `engine_utf8_manifest(<target>)`. On Windows it adds the manifest to the target as a resource, so that the program's one manifest (resource type 24, `RT_MANIFEST`, ID 1) is yours; elsewhere it does nothing. The top-level `CMakeLists.txt` includes it once, before any `add_subdirectory`, and enables the `RC` language on Windows only.
- **The top-level `CMakeLists.txt`** calls `engine_utf8_manifest(engine)` and `engine_utf8_manifest(engine-client)` after the parts are added, and `engine_utf8_manifest(engine-relay)` inside `if(TARGET engine-relay)`, so the relay gets its manifest as soon as BRIEF-S5-06 makes the target, without either brief touching the other's files. Then it adds `tests/windows` with `add_subdirectory`, last, on Windows only. The line `add_subdirectory(relay)` stays where BRIEF-S5-02 put it. No other line of the file changes.
- **`cmake/utf8.manifest`** is the manifest, and **`cmake/utf8.rc`** the resource script that names it. The manifest holds exactly:
  - `<activeCodePage>UTF-8</activeCodePage>` in the `windowsSettings` element of the namespace `http://schemas.microsoft.com/SMI/2019/WindowsSettings`;
  - every `supportedOS` entry, and the `requestedExecutionLevel` of `asInvoker`, that MSYS2's default manifest carries, copied from the version the workflow installs. Say in a comment which version that is.

  Nothing else: no `longPathAware`, no DPI setting, no dependency on the common-controls library. Those would change how the programs behave in ways no decision covers.
- No program's source changes: the manifest alone makes the active code page UTF-8.

## What to build

1. The manifest, the resource script and `engine_utf8_manifest` as above. Build the resource with CMake's own support for `.rc` sources (it uses `windres` under MinGW), so no custom command is needed; if a path in the resource script has to be absolute, configure the script into the build tree.
2. **One manifest per program.** Find out what the linker does with yours beside MSYS2's default one. If your manifest alone ends up in each program, nothing more is needed. If the link fails or a program ends up with two, keep GCC from linking `default-manifest.o` into these three programs by a means that uses only the build files you own and is explained in a comment beside it; say in your report what happened and what you did. Not acceptable: removing or changing an MSYS2 package, changing the workflow, changing a part's own `CMakeLists.txt`, or a program with two manifests. If no such means works, stop and report: the design's choice of a manifest (D-027) then goes back to the project's owner.
3. **`tests/windows/`**, added only on Windows, label `windows`, two tests:
   1. **`windows_manifest`**: a small C++ program, `tests/windows/manifest_check.cpp`, built only for this test, that takes programs' paths as arguments. For each it loads the program as a data file (`LoadLibraryExW` with `LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE`), counts its `RT_MANIFEST` resources across every name and language (`EnumResourceNamesW`, `EnumResourceLanguagesW`), and reads the one there is. It prints `<file name>: one manifest, active code page UTF-8` and goes on, or prints what is wrong and exits with code 1 at the end: no manifest, more than one, or one that lacks `<activeCodePage>UTF-8</activeCodePage>`. The test runs it on `engine`, `engine-client` and, if the target exists when CMake configures, `engine-relay`, and passes when it exits with code 0.
   2. **`windows_utf8_paths`**: a CMake script, `tests/windows/utf8_paths.cmake`, run with `cmake -P`. It makes the directory `<build>/tests/windows/utf8_paths/Αθήνα-東京/` afresh (Greek and Japanese, neither in code page 1252), copies `examples/v5_sample` into it as `v5_sample`, and then, with `ANTHROPIC_API_KEY` removed from the environment:
      - `engine validate <that path>` prints `no problems` and exits with code 0;
      - `engine test <that path>` prints exactly `tests/acceptance/expected_test_output.txt` and exits with code 0;
      - `engine-client <engine> <that path> --scripted <that path>/scenes/tests/gate_guard.toml`, with the player's lines on standard input, prints exactly `tests/acceptance/expected_client_gate_guard.txt` and exits with code 0. Write the player's lines with the acceptance tests' helper `acceptance_player_lines` (the target of that name in `tests/acceptance/`; read `client_plays_gate_guard.cmake` to see how it is called), run on the sample in its own directory, not the copy.

      The script prints which step failed, with what the program printed. Give it a time limit of 300 seconds, as the acceptance tests have.

Both tests also run against a build in which your manifest is left out: say in your report whether `windows_utf8_paths` fails then, as it should, and how (run it once by hand with `engine_utf8_manifest` made to do nothing; do not leave that in).

## Tests

The two above, on Windows only. On Linux the number of tests does not change.

## Files you may create or change

The top-level `CMakeLists.txt`, as described above; everything under `cmake/` (new); everything under `tests/windows/` (new). Nothing else. You may read `tests/acceptance/` and `examples/` but not change them.

## Commands that prove the work is done

On **Windows**, in the MSYS2 UCRT64 shell, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L windows --output-on-failure
ctest --test-dir build --output-on-failure
```

Each `ctest` run prints a line that starts `100% tests passed`; the first runs exactly two tests (`windows_manifest` and `windows_utf8_paths`), and the full run has exactly two more tests than before your change (other briefs running at the same time add tests of their own, so count against the `main` you started from). `ctest -L windows --verbose` shows `engine.exe: one manifest, active code page UTF-8` and the same for `engine-client.exe` (and `engine-relay.exe` if BRIEF-S5-06 is already merged).

On **Linux**:

```
cmake --build build
ctest --test-dir build --output-on-failure
```

passes with the same number of tests as before your change, and no test labelled `windows` exists.

If you cannot run Windows yourself, the workflow's Windows job is the proof: your work is done only when it passes.

## Out of scope

- Changing any program's source, including how it reads its command line or opens files. If a test shows that a program still mishandles such a path with the manifest in place (for example a call that uses a narrow Windows function in a way the manifest does not reach), stop and report the file, the call and the change you propose; do not change it.
- The relay's leg of `windows_utf8_paths` (BRIEF-S5-09).
- Long paths, DPI awareness, or any manifest entry beyond those listed.
- Installing or packaging (stage 7).
- Windows versions before Windows 10 version 1903: there the declaration is ignored, as section 3 says, and nothing is tested.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on; the workflow run's link if you relied on it for Windows.
3. What the linker did with your manifest beside MSYS2's default one, with the binutils and GCC versions, and what (if anything) you did about it.
4. The version of MSYS2's default manifest you copied the compatibility entries from, and the entries.
5. Whether `windows_utf8_paths` failed without the manifest, and how.
6. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
