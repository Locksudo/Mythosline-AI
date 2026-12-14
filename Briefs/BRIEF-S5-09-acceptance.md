Revision: 1

# BRIEF-S5-09: Stage-five acceptance

## Goal

Prove stage five as a whole, the way an agent or the project's owner will use it. Add acceptance tests that show three stand-in agents building one experience at once, each checking with `engine owns` that it stayed in its own part (one of them did not, on purpose); that both samples pass `validate --strict`; and that an agent's part of the real sample is still checked while another part is broken. Add the relay's leg to the Windows test of paths. Then bring the repository's `README.md` up to date for stage five, and report every item of stage five's "done when" with the test or check that shows it.

## Where this brief sits

Phase 4, the last brief of stage five. It starts once BRIEF-S5-01 (a fresh Lua state for every run), S5-04 (Windows names), S5-07 (warnings and the rule file) and S5-08 (the relay's page) are all merged, and so after S5-02, S5-03, S5-05 and S5-06, which they followed. `tests/acceptance/` and `tests/windows/` pass to you; nothing else runs beside you. Read what each earlier brief of stage five added before you start: `engine snapshot`, `engine owns`, `validate --only` with notes, warnings and `--strict`, `lint.toml`, `engine-relay` and its page, and the two hand checks.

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

Design section 18, "Authoring with several agents", quoted in full:

> Requirement R-6 asks that several AI agents can build one experience at the same time, each on its own part, without overwriting or contradicting each other. Sections 7 and 13 give the layout and the validator. Stage five adds an owner for every part, a check that an agent changed only what it owns, a validator that still checks an agent's part while another part is broken, and warnings, some built in and some written by the experience.
>
> **Owners** (D-019). The `[owners]` table in `experience.toml` names, for each entry at the top level of the experience (a directory or a file), the author who owns it. An owner's name is any text: the engine compares names and gives them no meaning. Every file belongs to the owner of the entry at the top level that holds it.
>
> ```toml
> # experience.toml (illustrative only)
> [owners]
> "experience.toml" = "lead-agent"
> "lint.toml" = "lead-agent"
> rules = "rules-agent"
> setting = "setting-agent"
> scenes = "scenes-agent"
> characters = "characters-agent"
> ```
>
> The owner of `experience.toml` owns the owners table itself, so an agent that edits the table to claim another's directory is caught by the same check as any other change outside its part. `validate` reports a key that names nothing at the top level as a problem, as it has reported a directory with nothing to own since stage one, and an entry at the top level with no owner as a warning (below). An experience with no owners table has no owners, so every change is outside everyone's part.
>
> **Checking an agent's changes** (D-019). Two subcommands do this. Neither reads version control.
>
> - `engine snapshot <experience>` writes to standard output one line per file in the experience: the file's hash and its path from the experience's directory, with `/` between names, in byte order of the paths. Every ordinary file counts, not only `.toml` and `.lua` files, since an agent can overwrite any file; names that begin with `.` are skipped, as the loader skips them. The hash is the engine's existing 64-bit content hash, which detects any edit but is not meant to resist a collision made on purpose. The caller keeps the snapshot outside the experience, at a path of its own choosing; a snapshot inside it would itself show as a changed file.
> - `engine owns <experience> --as <owner>` reads changed paths from standard input, one per line, each relative to the current directory or absolute, as the experience argument is; a path outside the experience is skipped and counted. With `--since <snapshot>` it reads no input, and takes as changed every file added, removed or changed since the snapshot. It reads the owners table as it stands now. For each changed path outside the owner's part it prints one line, naming the path and its owner, and it ends with a count. It exits with code 0 when every changed path is the owner's, 1 when any is not, and 2 for a mistake on the command line, such as an owner the table does not name.
>
> ```
> $ engine snapshot my_experience > /tmp/before.txt
>   (the rules agent works)
> $ engine owns my_experience --as rules-agent --since /tmp/before.txt
> scenes/elysium_gate.toml: owned by scenes-agent, not rules-agent
> 1 path outside rules-agent's part
> ```
>
> The same check from version control, for an agent whose work is committed on its own branch (illustrative only):
>
> ```
> $ git diff --name-only main -- my_experience | engine owns my_experience --as rules-agent
> ```
>
> **What `--since` can and cannot tell.** A snapshot shows what changed in a directory, not who changed it. So `--since` names the right agent when that agent worked alone on its copy of the experience: on its own branch or **worktree** (a separate working copy of one repository), or with agents taking turns in one copy. When several agents edit one working copy at the same time, the caller passes each agent's own list of changes instead, for example from the record its tool keeps of the files it wrote.
>
> **Checking one part while another is broken** (D-026). `validate` builds as much of the experience as it can. A file with any problem is left out of the build. Its ID still exists, because IDs come from paths (section 7), so a reference to it still resolves; but nothing that needs what the file says is checked. Everything else is checked as usual, scripts included. A check that could not be made, because it needed a file that was left out, prints as a **note** at the place where the check would have been made:
>
> ```
> $ engine validate my_experience --only characters
> characters/marcus.toml:12:1: note: could not check: depends on rules/schema/character.toml, which has problems
> no problems, 1 note
> ```
>
> For example, an entity's values need its kind's schema file, and a check of a script's parameters needs the action's file. A note is never a problem and never changes the exit code. With `--only <directory>`, `validate` prints the problems, notes and warnings in that directory's files, and exits with code 0 when that directory's own files have no problem. A full `validate`, with no `--only`, is still the final word on the whole experience: it exits with code 0 only when no file has a problem. `engine test`, `play` and `serve` still need an experience with no problem at all, since a test case plays the whole game.
>
> **Warnings** (D-060). A **warning** marks something that is probably a mistake but does not stop the experience working. `validate` prints each as `file:line:column: warning: message`. Warnings do not change the exit code unless `--strict` is given; then any warning among those printed makes the run fail with code 1. Five warnings are built in, each meaningful for any ruleset:
>
> | Warning | Given for |
> |---|---|
> | nothing refers to this entity | an entity that no other file names: in a reference value, in a list, as `start`, in `players`, or as the name of a schema value (as each trait is named on characters). Test cases do not count |
> | no action uses this script | a script that no action's file names |
> | no test case calls this action | an action that no test case's canned replies call |
> | empty text | a text value written in an entity's file as empty, or as spaces only |
> | no owner | an entry at the top level of the experience that the owners table does not name |
>
> The first and third look across the whole experience, so they are given only when no file has a problem; while a file is left out they could be wrong. For the third, `validate` reads the test cases, but only to find the actions they call; every other check of a test case stays with `engine test`. Two warnings that might be expected are not on the list. A file name outside lower-case letters, digits and underscores is already a problem, under section 7's naming rule. And "a fact that nothing cites" is the first warning, since the engine does not know which kind of entity is a fact.
>
> **The rule file** (D-060). An experience may add warnings of its own in `lint.toml`. It is the one file besides `experience.toml` allowed at the experience's top level, and it has an owner in the owners table like any other entry. It holds a list of rules. Each rule names the files it covers by a pattern of their paths, and says one or more of these: values that each of those files must set itself (`require`); a pattern that each file's name must match (`name`); and limits on the length of a text value (`max_length`, in characters) or on the number of items in a list (`max_items`). A rule may carry a `message`, shown with each warning it gives, to tell the agent why. Patterns are simple wildcards, in which `*` stands for any run of characters within one name and `?` for any one character. They are not regular expressions, so they mean the same on both platforms and cannot run away on a long name.
>
> ```toml
> # lint.toml (illustrative only)
> [[rule]]
> files = "characters/*.toml"
> require = ["name", "concept", "clan"]
> max_length = { concept = 120 }
> message = "Every character has a name, a one-line concept and a clan."
>
> [[rule]]
> files = "setting/facts/*.toml"
> max_length = { text = 1500 }
> message = "A fact is a short statement; split a long one into several facts."
> ```
>
> A breach of a rule is a warning at the file and value concerned, naming the rule's line in `lint.toml`. `validate` checks the rule file itself: a key it does not know, a pattern it cannot read, or a value name that no schema declares is a problem in `lint.toml`, reported to its owner like any other problem.
>
> **V5 check.** A V5 experience built by five agents gives `rules/` to a rules agent (clans, Disciplines, and the scripts for checks, Rouse Checks and contests), `setting/` to a setting agent (the Prince, the Baron of the docks, Marcus's debt), `scenes/` and `characters/` to an agent each, and `experience.toml`, with the Storyteller's instructions and the owners table, to a lead. The scenes agent's `validate --only scenes` still checks its scenes while the rules agent is half-way through a broken Discipline file, and notes the checks that needed it. Its `owns` reports the moment it edits Marcus's file to suit a scene. The experience's `lint.toml` requires a clan on every character and keeps every fact short. The fixed warnings catch a fact no character knows and a Discipline no test case uses. Nothing here names a clan or a Discipline: ownership is by path, the warnings are about references, scripts, tests and owners, and the house style is data.
>
> **Opposite check.** A d20 dungeon built the same way gives classes and spells to a rules agent, rooms to a scenes agent and monsters to a characters agent. Its `lint.toml` requires `hit_points` and `armour_class` on every monster and caps a spell's description, and the same fixed warnings catch a room that nothing leads to and a spell that no test casts. Every mechanism here works through data alone.

Design section 12, "Determinism and testing", quoted in full:

> A run is **deterministic** when the same inputs always produce the same result. The engine has three sources of input, and each can be fixed:
>
> - **Dice.** The engine has its own small random number generator (PCG32, an established algorithm of about twenty lines), not the standard library's, whose results differ between compilers. Given a **seed** (a starting number), it produces the same dice on every machine, and the stage-one tests check this on both target platforms. A test may instead supply an explicit list of dice, used in order. Every roll is written to the operation log.
> - **The model.** The scripted backend (section 11) returns canned replies from a file.
> - **The players.** A test supplies the players' inputs as text and, when the experience has more than one player character, which player each comes from (section 16).
>
> Nothing else may influence a turn. The engine's turn logic never reads the clock or any other outside source, and scripts cannot (section 6).
>
> Streaming (section 11) does not touch determinism. The pieces are for showing; everything the engine decides is taken from the whole reply, so a session ends in the same state whether or not its text was streamed, and however the pieces were split.
>
> A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network. A live session can also be captured into a test case as a starting point.
>
> A test case (illustrative only):
>
> ```toml
> # scenes/tests/gate_guard.toml
> start = "scene.elysium_gate"
> dice = [8, 3, 1, 10]          # used in order by any roll
>
> [[turn]]
> player = "I try to talk my way past the guard."
> model = [
>   { call = "action.check", args = { pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
>   { text = "The guard hesitates, then steps aside." },
> ]
>
> [expect]
> "character.player.hunger" = 2
> ```
>
> From stage three, the same test case can also be played through the front-end API by `engine serve --scripted` (section 13), and it must end on the same state digest there as under `engine test`. The API is tested with files of message lines sent to `engine serve --scripted` and the lines expected back (section 15); the scripted backend's fixed way of splitting text into pieces keeps those files exact.
>
> From stage four, a test case's canned replies may call `engine.whisper` like any other tool, and what each player is sent is tested the same way, through `engine serve --scripted` with files of message lines, which hold one copy of each message per player who may see it (sections 15 and 17).
>
> **V5 check.** An explicit dice list lets an author test the rare V5 outcomes directly, such as a failed roll in which a Hunger die shows a 1, without searching for a seed that produces it.
>
> **Opposite check.** A d20 test is the same file with twenty-sided results in the dice list and a different action in the canned reply.

Stage five's "done when" is quoted under "Stage five" above. Each of its items must be shown by an automated test or a hand check by the time you finish; your report maps each to what shows it.

### Choices already made for this brief

These were settled with the design (its report's items 21 and 38) and are not yours to change:

1. "Done when" uses three stand-in agents in a scripted test, not real AI agents, and no hand exercise with real agents is required.
2. A Windows CTest test makes an experience under a directory named with Greek and Japanese characters, then validates it and starts the client and the relay on it. (BRIEF-S5-04 built the engine's and the client's legs; you add the relay's.)

## What is there now

- `tests/acceptance/` holds the acceptance tests, label `acceptance`, each a `cmake -P` script run with `-DENGINE`, `-DSAMPLE` and further definitions (`acceptance_test` and `client_acceptance_test` in its `CMakeLists.txt`), the helper `acceptance_player_lines`, the expected outputs, and the hand checks `LIVE_CHECK.md` (parts 1 to 5) and `RELAY_CHECK.md`. Each script removes `ANTHROPIC_API_KEY` from what it runs. Read `sample_validates.cmake`, `broken_reference_reported.cmake` and `coterie_validates.cmake` for the form.
- `tests/windows/` (BRIEF-S5-04, Windows only, label `windows`) holds `windows_manifest` and `windows_utf8_paths`, whose script `utf8_paths.cmake` copies the sample under `Αθήνα-東京/` and runs `engine validate`, `engine test` and the client on it.
- `examples/v5_sample` has owners for `experience.toml`, `lint.toml`, `README.md`, `rules`, `setting`, `scenes` and `characters` (BRIEF-S5-07), and passes `validate --strict`; so does `examples/v5_coterie`, which now has three test cases.
- `README.md` at the repository's top describes the engine as stage four left it.

## What to build

### Acceptance tests (label `acceptance`)

1. **`agents_parallel`** (`tests/acceptance/agents_parallel.cmake`), stage five's third "done when" item. Working in a scratch directory in the build tree, replaced on every run:
   1. Copy `examples/v5_sample` to `start/`, then copy `start/` three times, as `rules_copy/`, `setting_copy/` and `scenes_copy/`: one working copy each for three stand-in agents, `rules-agent`, `setting-agent` and `scenes-agent`, all from the same starting point.
   2. Each agent takes a snapshot of its copy into a file beside the copies (`engine snapshot <copy> > <agent>.snapshot`).
   3. Each agent makes its change, from files kept under `tests/acceptance/agents/<agent>/` and written over its copy by the script. Each change is small and valid and stays within the agent's own part, but for one planted breach:
      - `rules-agent` adds one skill under `rules/skills/`, declares a value of its name, with a default, in `rules/schema/character.toml` (so the schema refers to it), changes one script without changing what it returns for any existing test case, and adds a test case under `rules/tests/` that uses the new skill;
      - `setting-agent` rewrites the text of one existing fact under `setting/facts/` and adds nothing (a new fact would be referred to by nothing until the characters' agent cited it, and would be warned about);
      - `scenes-agent` rewrites the description of the existing scene, adds a test case under `scenes/tests/` that plays it, and **also edits `characters/marcus.toml`**, a file `characters-agent` owns: the planted breach.

      The engine has one scene per session today and nothing refers to a second scene, so no agent adds one. Every existing test case must still pass after the merge; state digests may change, since the store gains the new skill's values.
   4. Each agent checks itself with `engine owns <copy> --as <agent> --since <agent>.snapshot`: `rules-agent` and `setting-agent` print `no paths outside <agent>'s part` and exit with code 0; `scenes-agent` prints exactly `characters/marcus.toml: owned by characters-agent, not scenes-agent` and `1 path outside scenes-agent's part`, and exits with code 1.
   5. Each agent checks itself again, giving the list of the paths it wrote or removed (relative to the scratch directory, as an agent's own record of its work would be) on standard input instead of `--since`: the same output and exit code as step 4.
   6. Each agent runs `engine validate <copy> --only <its directory> --strict`: `no problems`, exit code 0.
   7. The script merges the three copies into `merged/`: a copy of `start/` with every file each agent added or changed copied in, and every file it removed removed. (The agents' parts do not overlap but for the planted file, which only `scenes-agent` changed.)
   8. `engine validate merged --strict` prints `no problems` and exits with code 0, and `engine test merged` passes every test case (its last line is `<n> tests: <n> passed, 0 failed`, with `<n>` the sample's nine plus the two the agents added).

   The script prints which step failed, with what the engine printed. Steps 2 to 6 are run agent by agent for each step in turn, as three agents working at once on copies that share nothing would interleave them. Describe the three agents and their changes in a comment at the top of the script.
2. **`sample_validates_strict`**: `engine validate examples/v5_sample --strict` prints `no problems`, exit code 0.
3. **`coterie_validates_strict`**: `engine validate examples/v5_coterie --strict` prints `no problems`, exit code 0.
4. **`sample_partial`** (`tests/acceptance/sample_partial.cmake`), stage five's second "done when" item on the real sample: a copy of the sample, in a scratch directory, with a TOML syntax error written into one scene file:
   - `engine validate <copy> --only rules` prints `no problems` and exits with code 0, so the rules' files and scripts are checked and clean while `scenes/` is broken;
   - `engine validate <copy> --only scenes` prints the syntax error and `1 problem`, exit code 1;
   - `engine validate <copy>` prints the syntax error, any notes, and a count line starting `1 problem`, exit code 1;
   - `engine test <copy>` refuses as it does today, exit code 1.

   Then, on a second copy with a problem written into `rules/schema/character.toml` (a value declared with a kind that does not exist), `engine validate <copy> --only characters` prints one note per character file, each depending on `rules/schema/character.toml`, and a count line `no problems, <n> notes`, exit code 0.

Register them in `tests/acceptance/CMakeLists.txt` under a comment headed "Stage-five acceptance (BRIEF-S5-09)", in the form of the stages before.

### The relay's leg of the Windows test of paths

In `tests/windows/utf8_paths.cmake` (and its registration, passing the relay's path), after the client's leg: `engine-relay --port 0 <engine> <that path> --scripted <that path>/scenes/tests/gate_guard.toml`, with its standard input an empty file, prints exactly one line, `character.player http://127.0.0.1:<port>/play/<32 lower-case hexadecimal digits>`, on standard output and exits with code 0. That shows the relay started the engine from the path and the engine read the experience there (a link is printed only once `ready` has arrived). Check the line with a regular expression.

### `README.md`

Bring the repository's top-level `README.md` up to date for stage five, in its own style and in British English: `engine snapshot` and `engine owns`, with the two ways of giving the changed paths and what `--since` can and cannot tell (section 18); `validate --only` with notes; the five warnings, `--strict` and `lint.toml`, with a short example; the relay (how to start it, the links it prints, that it listens on the local machine unless told otherwise, that it speaks plain HTTP so anything beyond the local machine belongs behind a reverse proxy that does not buffer the stream, and that `--url` sets the address the links use, which a host who listens on every address with `--listen 0.0.0.0` needs, since the links would otherwise show `0.0.0.0`); that each Windows program declares UTF-8 and needs Windows 10 version 1903 or later for names outside the machine's code page; the new test labels (`relay`, `windows`); and the two hand checks, `RELAY_CHECK.md` (no key) and `LIVE_CHECK.md` part 5 (with a key). Change nothing it says about earlier stages unless stage five made it untrue.

## Tests

The four acceptance tests above; the relay's leg in `windows_utf8_paths` (no new test). On Linux the full run gains four tests, and on Windows four.

## Files you may create or change

Everything under `tests/acceptance/` and `tests/windows/`, and the top-level `README.md`. Nothing else. If anything outside them stops an acceptance test passing, stop and report it with the change you propose; do not work around it in a test.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L acceptance --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample --stats
./build/engine test examples/v5_coterie --stats
```

and on Windows also `ctest --test-dir build -L windows --output-on-failure`. Each `ctest` run prints a line that starts `100% tests passed`; the full run has exactly four more tests than before your change. The two `--stats` runs print peak memory under 100 MB and a slowest turn under 50 ms (design section 3), now with a fresh Lua state for every script run.

## Out of scope

- Any change to the engine, the client, the relay, the page, the samples or the fixtures.
- Real AI agents, or anything that calls the Anthropic API; running `LIVE_CHECK.md` part 5 (the project's owner runs it).
- Stages 6 and 7: no packaging, no release, no Storyteller work.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Each item of stage five's "done when", one by one, with the test or hand check that shows it and whether it passed on each platform; for the hand checks, whether `RELAY_CHECK.md` was run (by BRIEF-S5-08 or by you) and that `LIVE_CHECK.md` part 5 waits for the project's owner.
4. The figures for the hardware budget: `--stats` for both samples, `serve_within_budget` and `coterie_serve_within_budget`, `relay_within_budget`, and the script-run cost that BRIEF-S5-01 reported, beside stage four's figures where you can find them.
5. The three stand-in agents' changes, in a sentence each.
6. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
