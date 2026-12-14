Revision: 1

# BRIEF-S5-03: Owners for every entry, `engine snapshot` and `engine owns`

## Goal

Let an agent show that it changed only what it owns. The owners table in `experience.toml` may now name any entry at the top level of an experience, files as well as directories, so `experience.toml` itself has an owner. Two new subcommands use it: `engine snapshot <experience>` writes every file's hash and path, and `engine owns <experience> --as <owner>` reads a list of changed paths, or works one out from a snapshot with `--since`, and reports every changed path outside that owner's part, with exit code 0 when there is none and 1 when there is any.

## Where this brief sits

Phase 1 of stage five. It runs in parallel with BRIEF-S5-01 (a fresh Lua state for every run) and BRIEF-S5-02 (the relay's first proof), which touch none of your files. Once you are merged, BRIEF-S5-05 (checking one part while another is broken) takes over `src/game/`, `src/cli/` and their tests, and later BRIEF-S5-07 adds the warning for an entry with no owner, using what you build. BRIEF-S5-09 (acceptance) plays three stand-in agents against your two subcommands, so keep to the formats below exactly.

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

Design section 7, "Experience layout and references", quoted in full:

> An experience is a directory. Each **entity** (one self-contained piece of content: a trait, a scene, a character, a fact) is one file, and each **domain** (a kind of content with one owner) is one sub-directory.
>
> ```
> my_experience/
>   experience.toml        # name of the experience; owner of each entry at the top level
>   lint.toml              # optional, from stage five: the experience's house style (section 18)
>   rules/                 # the ruleset: trait definitions, entity schemas, scripts
>   setting/
>     facts/               # shared facts about the world, one per file
>   scenes/
>   characters/
> ```
>
> **IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.
>
> **References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.
>
> **Shared facts live in one place.** Anything about the world that more than one domain relies on (who rules the city, what year it is) is an entity in `setting/facts/`, cited by ID. Agents do not restate facts in their own files, so two files cannot disagree.
>
> **Ownership is a directory.** `experience.toml` records which author owns each directory. An agent changes only files in its own directories and reads the rest. From stage five the owners table names the owner of every entry at the top level, files as well as directories, so `experience.toml` itself has an owner, and the tooling checks that an agent changed only what it owns (section 18, D-019).
>
> **A ruleset shared by copying.** Two experiences can use the same ruleset only by each holding a copy in its own `rules/`, as the two-player example holds the sample's, kept in step by a test. Ownership is per experience: each copy belongs to the owner its own experience names. Sharing one ruleset without copying it is not in the design.
>
> **V5 check.** Clans, disciplines and trait definitions sit in `rules/`; the city's power structure sits in `setting/facts/`; each non-player character is one file in `characters/` citing the facts and traits it uses. A secret held by one character is a fact entity that only that character's file cites; who may see it is set by audiences (section 17).
>
> **Opposite check.** A d20 dungeon is classes and spells in `rules/`, the region's history in `setting/facts/`, rooms in `scenes/` and monsters in `characters/`. The layout names kinds of content, not V5 concepts.

From design section 18, "Authoring with several agents", the part on owners (the rest of section 18 belongs to BRIEF-S5-05 and S5-07):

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

From design section 13, the two new subcommands (quoted):

> - **`snapshot <experience>`** (from stage five) writes a list of every file in the experience with its hash, for `owns --since` to compare against (section 18).
> - **`owns <experience> --as <owner>`** (from stage five) reports every changed path outside one owner's part of the experience, taking the changed paths from standard input or, with `--since <snapshot>`, working them out itself (section 18).

### Choices already made for this brief

These were settled with the design (its report's items 1 to 6) and are not yours to change:

1. The keys of `[owners]` name any entry at the top level, files as well as directories, so `experience.toml` gets its owner as `"experience.toml" = "lead-agent"`. Every file belongs to the owner of its entry at the top level. A key that names nothing is a problem; an experience with no table has no owners. (An entry with no owner becomes a warning in BRIEF-S5-07, not here.)
2. The two subcommands are `engine snapshot <experience>`, which writes to standard output, and `engine owns <experience> --as <owner> [--since <snapshot>]`. The owner is named as the table names it. `owns` prints one line per path outside the owner's part, then a count. Its exit codes are 0 (all inside), 1 (any outside) and 2 (a mistake on the command line, such as an unknown owner).
3. The snapshot covers every ordinary file, not only `.toml` and `.lua` files, and skips names that begin with `.`. It uses the engine's existing 64-bit content hash, `fnv1a64` in `include/engine/hash.hpp`, which detects any edit but not a collision made on purpose. Paths are sorted and separated by `/`.
4. Paths on standard input are relative to the current directory, or absolute. A path outside the experience is skipped and counted, so `git diff --name-only` over a whole repository can be piped in as it is.
5. `owns` reads the owners table as it stands now. A change to `experience.toml` is therefore always reported for any owner but its own, so an agent cannot quietly grant itself a directory.
6. `--since` sees every change, whoever made it, so it names the right agent only when that agent worked alone on its copy. Agents that share one working copy at once pass their own lists.

## What is there now

- `src/game/game.cpp`'s `Builder::read_owners` reads `experience.toml`'s `[owners]` table into `Game::owners` (`include/engine/game.hpp`: "top-level directory -> owner (recorded, not enforced)"). A key that is not a directory at the top of the experience on disk (or, for an experience built in memory with an empty root, the first directory of a file the loader read) gets the problem `no directory '<key>' to own` at the key; a value that is not text gets `expected text, got <type>`. `Builder::add_directories_on_disk` lists the top-level directories, skipping names that start with `.` and comparing names as UTF-8 bytes. `tests/game/problems_test.cpp` expects the current message in three places.
- `src/cli/main.cpp` parses the command line for `validate`, `test`, `play` and `serve` (`usage_of`, `parse`, `--help`), with exit code 2 and one line on standard error for a usage error: `engine: <reason>; usage: <usage>`. `src/cli/cli.hpp` declares the subcommands' functions and `Output`, `Input`, `StdOutput` and `StdInput`; problems are printed with `format_problem` as `file:line:column: message`.
- The loader (`src/loader/loader.cpp`, not yours) walks an experience in byte order of names, skips names starting with `.`, follows links to directories on both platforms, and reports a directory that is the same as one it is inside (a link cycle) as a problem and does not enter it. It reads only `.toml` and `.lua` files. Its content hash normalises `\r\n` to `\n`; yours does not (below).
- `tests/cli/` runs the built `engine` through `run_engine.cmake` from its own directory (`cli_test(<name> <exit code> ARGS ... STDOUT ... STDERR ... STDIN ...)`), with fixtures in `tests/cli/fixtures/`. `fixtures/good` has an owners table naming `rules`, `scenes` and `characters`. Files in the repository are checked out with `\n` line ends on both platforms (`.gitattributes`: `* text=auto eol=lf`), so a fixture's bytes, and so its snapshot, are the same on both.

## Interfaces you must honour

### The owners table (in `src/game/`)

- A key of `[owners]` may name a directory or a file at the top level of the experience: any entry there on disk whose name does not start with `.`, such as `rules`, `experience.toml`, `lint.toml` or `README.md`. For an experience built in memory (an empty `Experience::root`), the top-level entries are the first name of every path the loader read (documents and scripts), so `experience.toml` counts when there is an experience document. Names are compared as UTF-8 bytes, as now.
- A key that names no such entry gets the problem `nothing named '<key>' at the top level to own`, at the key, in place of `no directory '<key>' to own`. A key with a `/` in it names nothing, as now.
- `Game::owners` keeps its type; its comment says it maps an entry at the top level to its owner.
- Add to `include/engine/game.hpp`:

  ```cpp
  // The owner of the file or directory at `path` (relative to the experience root, '/'
  // separators): the owner game.owners names for the first name in the path. Null if none does.
  const std::string* owner_of(const Game& game, std::string_view path);
  ```

### `engine snapshot <experience>`

- Takes no option. Anything else on the command line is a usage error (exit code 2).
- Walks the experience directory: every ordinary file at any depth, in byte order of the whole path; names starting with `.` are skipped, files and directories alike; links to directories are followed, and a directory that is the same as one the walk is inside is not entered, as the loader does. Other kinds of entry (sockets, devices) are skipped.
- For each file, writes one line to standard output: the 16 lower-case hexadecimal digits of `fnv1a64` over the file's bytes exactly as read (opened in binary mode, nothing normalised), one space, and the path from the experience root with `/` separators. Then exits with code 0.
- If the experience is not a readable directory, a file or directory in it cannot be read, or a link cycle is found, it writes nothing to standard output, writes `engine: cannot read '<path>': <reason>` (or `engine: '<path>' links back to a directory above it`) to standard error, and exits with code 1.

For example (the hashes here are made up):

```
$ engine snapshot tests/cli/fixtures/owned
1c9e0a4f7d2b8e31 README.md
5f0d2c7e9a1b4f68 characters/guard.toml
...
```

### `engine owns <experience> --as <owner> [--since <snapshot>]`

- `--as` is required and given once; `--since` is optional and given once. Any other option, or a second experience, is a usage error (exit code 2), as is `--as` with no value.
- **The owners.** It loads the experience and builds it as `validate` does, and takes the owners table from the result. A problem in any file but `experience.toml` is ignored. If `experience.toml` has any problem, `owns` prints each of `experience.toml`'s problems, as `validate` prints them, then `cannot check ownership: experience.toml has problems`, and exits with code 1. If no key of the table has the value given to `--as` (including when there is no table), it is a usage error: `engine: no owner '<owner>' in the owners table; usage: ...`, exit code 2.
- **The changed paths, from standard input** (without `--since`): one path per line; a trailing `\r` is removed and a blank line is skipped. Each is relative to the current directory or absolute, on Windows with `\` or `/`. It is made absolute and lexically normal, as is the experience's directory, and taken as the path relative to the experience; links are not resolved and case is compared exactly. A path that is not inside the experience (relative path empty, `.`, or starting with `..`) is skipped and counted.
- **The changed paths, from a snapshot** (with `--since <snapshot>`; standard input is not read): the snapshot is read as `snapshot` writes it; a line that is not 16 lower-case hexadecimal digits, a space and a path is a usage error naming the snapshot and the line number (`engine: line <n> of '<snapshot>' is not a hash and a path`), and so is a snapshot that cannot be read. The current files are listed as `snapshot` lists them (a failure to read them is reported as `snapshot` reports it, exit code 1). A path is changed if it is in only one of the two lists, or in both with different hashes.
- **What it prints**, on standard output, after removing duplicates and sorting the changed paths in byte order:
  - for each changed path whose owner (`owner_of`) is not the one given: `<path>: owned by <its owner>, not <owner>`, or `<path>: owned by no one, not <owner>` when no key covers it;
  - then, if any path was skipped, `1 path outside the experience skipped` or `<n> paths outside the experience skipped`;
  - then `no paths outside <owner>'s part`, `1 path outside <owner>'s part` or `<n> paths outside <owner>'s part`.
- **Exit code:** 0 when no changed path is outside the owner's part (skipped paths do not count), 1 when any is.

```
$ printf 'tests/cli/fixtures/owned/rules/actions/check.lua\ntests/cli/fixtures/owned/scenes/gate.toml\nREADME.md\n' \
    | engine owns tests/cli/fixtures/owned --as rules-agent
scenes/gate.toml: owned by scenes-agent, not rules-agent
1 path outside the experience skipped
1 path outside rules-agent's part
```

### `--help` and usage

`engine --help` lists the two new subcommands and the options `--as` and `--since`, in the same style as the others. `usage_of` gives `engine snapshot <experience>` and `engine owns <experience> --as <owner> [--since <snapshot>]`, and the line for an unknown subcommand names all six: `engine validate|test|play|serve|snapshot|owns <experience> [options], or engine --help`.

## What to build

1. The owners table and `owner_of`, as above, in `src/game/`.
2. `snapshot` and `owns` in `src/cli/`, in new files of their own (for example `src/cli/owners.cpp`), declared in `cli.hpp` beside the other subcommands, with the walk written once and used by both. The command line in `main.cpp`.
3. The fixture `tests/cli/fixtures/owned`: a copy of `fixtures/good` with a `README.md` at its top level (a few lines saying what the fixture is for) and an owners table naming every entry at its top level: `"experience.toml" = "lead-agent"`, `"README.md" = "lead-agent"`, `rules = "rules-agent"`, `scenes = "scenes-agent"` and `characters = "characters-agent"`. It validates with no problem.

## Tests

Label `game`:

1. **`game_owners`** (`tests/game/owners_test.cpp`): with experiences built in memory and on disk under a temporary directory: a key naming a top-level file, a key naming `experience.toml` and a key naming a directory are all accepted; a key naming nothing, a key with a `/` and a key naming a name that starts with `.` get `nothing named '<key>' at the top level to own`; `owner_of` gives the right owner for a file at the top level, a file deep in a directory, a path whose first name no key covers (null), and a path in a game with no table (null). Update `problems_test.cpp`'s three expectations of the old message to the new one.

Label `cli`, each through `run_engine.cmake` or, where a test needs several steps, a script of its own beside it:

2. **`cli_validate_owned`**: `validate fixtures/owned` prints `no problems`, exit code 0.
3. **`cli_snapshot_owned`**: `snapshot fixtures/owned` prints exactly `expected/snapshot_owned.txt`, exit code 0.
4. **`cli_owns_inside`**: three paths in `fixtures/owned/rules/`, one of them with a `./` in it and one blank line, on standard input; `owns fixtures/owned --as rules-agent` prints `no paths outside rules-agent's part`, exit code 0.
5. **`cli_owns_outside`**: on standard input, a path in `rules/`, `fixtures/owned/scenes/gate.toml`, `fixtures/owned/experience.toml`, `fixtures/owned/README.md`, the same scenes path again, and `fixtures/good/experience.toml` (outside); `--as rules-agent` prints `expected/owns_outside.txt`: three lines (`README.md` and `experience.toml` owned by lead-agent, `scenes/gate.toml` by scenes-agent), `1 path outside the experience skipped` and `3 paths outside rules-agent's part`, exit code 1.
6. **`cli_owns_since`** (a script, `tests/cli/owns_since.cmake`): copies `fixtures/owned` into the test's scratch directory and runs `snapshot` there, writing the snapshot to a file beside (not inside) the copy. Then it changes `rules/actions/check.lua`, adds `scenes/dock.toml`, removes `characters/marcus.toml`, and edits `experience.toml`'s owners table to give `scenes` to `rules-agent`. `owns <copy> --as rules-agent --since <snapshot>` must then print exactly these three lines and exit with code 1:

   ```
   characters/marcus.toml: owned by characters-agent, not rules-agent
   experience.toml: owned by lead-agent, not rules-agent
   2 paths outside rules-agent's part
   ```

   The changed rules file is inside the part, and so is the new scenes file, because the table as it now stands gives `scenes` to `rules-agent`; the change to `experience.toml` is still reported (choice 5 above). Then the same four changed paths, given on standard input without `--since`, print the same three lines with exit code 1. Write the expected output into the script.
7. **`cli_owns_unknown_owner`**: `--as nobody-agent` prints the usage error naming it on standard error, exit code 2.
8. **`cli_owns_no_table`**: `owns fixtures/budget --as rules-agent` on an experience with no owners table (use any existing fixture that has none, or add a small one): the same usage error, exit code 2.
9. **`cli_usage_owns_no_as`**: `owns fixtures/owned` with no `--as`, exit code 2.
10. **`cli_owns_bad_snapshot`**: `--since input/bad_snapshot.txt`, whose second line has no space, exit code 2 with the message naming line 2.
11. **`cli_owns_broken_owners`**: a fixture whose `[owners]` gives one entry a number: `owns ... --as rules-agent` prints that problem and `cannot check ownership: experience.toml has problems`, exit code 1.

And update `expected/help.txt` for `--help`, and any expected file whose usage line names the subcommands.

## Files you may create or change

`include/engine/game.hpp`, everything under `src/game/`, `tests/game/`, `src/cli/` and `tests/cli/`. Nothing else: not the loader, not `include/engine/hash.hpp` (use it as it is), not `examples/` (BRIEF-S5-07 gives the samples their owners) and not `tests/acceptance/` (BRIEF-S5-09).

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/cli/fixtures/owned
./build/engine snapshot tests/cli/fixtures/owned
./build/engine owns tests/cli/fixtures/owned --as rules-agent < tests/cli/input/<your owns_outside input>
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly eleven more tests than before your change. `validate` prints `no problems` for the fixture and for the sample; `snapshot` prints exactly `expected/snapshot_owned.txt`, the same on both platforms; `owns` prints exactly `expected/owns_outside.txt` and exits with code 1; and `engine test` on the sample prints exactly `tests/acceptance/expected_test_output.txt`. Every test under `tests/acceptance/` must pass unchanged; if one does not, stop and report which and why.

## Out of scope

- The warning for an entry at the top level with no owner, `lint.toml` and every other warning (BRIEF-S5-07); building an experience whose other files have problems (BRIEF-S5-05).
- Giving the sample experiences owners for `experience.toml` and `README.md` (BRIEF-S5-07).
- Reading version control, finer ownership than an entry at the top level, and any check of who made a change (design section 18 says why `--since` cannot tell).
- Any change to the loader, the session, the script host or the save.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The text of `expected/snapshot_owned.txt` and `expected/owns_outside.txt`, and what `cli_owns_since` printed.
4. Every expected file of an existing test that you changed, with the reason (the new message for a key that names nothing, the usage line, `--help`).
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
