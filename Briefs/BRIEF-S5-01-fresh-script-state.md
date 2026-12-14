Revision: 1

# BRIEF-S5-01: A fresh Lua state for every run

## Goal

Make every run of a script start from nothing. Today one Lua state lives as long as its `ScriptHost`, and every script and every run share it, so a script can leave something behind (a global, a changed library table) that a later run sees. From stage five the engine opens a new Lua state for every run of a script, sets up the sandbox in it, runs the script's top level and then its `run` function, and closes the state when the run ends, however it ends. Loading a script to check it, as `validate` and a session's start do, also uses a state of its own. `ScriptHost`'s interface does not change, every existing test passes with the same state digests, and you measure and report what a run now costs.

## Where this brief sits

Phase 1 of stage five. It runs in parallel with BRIEF-S5-02 (the relay's first proof) and BRIEF-S5-03 (owners, `snapshot` and `owns`), which touch none of your files, and may still be running in phase 2. BRIEF-S5-09 (acceptance) starts once you are merged and checks the stage's budget with your change in place.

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

Design section 6, "Scripting", quoted in full as it stands from stage five:

> Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.
>
> **Every run is a fresh start** (from stage five, D-028). A **Lua state** is the whole world one Lua interpreter holds: its global variables, its libraries and its memory. For every run of a script (every applied call to an action), the engine opens a new state, sets up the sandbox in it, runs the script's top level and then its `run` function, and closes the state when the run ends, however it ends. Checking a script without running an action, as `validate` does, also uses a state of its own. Nothing a run does can reach the next, so a resumed session and an uninterrupted one cannot differ through anything a script left behind, and a test case gives the same result whatever ran before it. The cost is opening the sandbox and compiling the script on every run; the build measures it, and it counts within the engine's time per turn (section 3).
>
> Lua is untyped, so mistakes appear only when a script runs. The validator (D-011) therefore runs scripts against test cases.
>
> A fragment showing the intended feel (illustrative only; the real engine functions are decided later):
>
> ```lua
> -- Count successes in a pool of ten-sided dice
> function count_successes(dice)
>   local n = 0
>   for _, d in ipairs(dice) do
>     if d >= 6 then n = n + 1 end
>   end
>   return n
> end
> ```
>
> **V5 check.** A V5 roll is a pool of ten-sided dice in which some dice are Hunger dice and change the meaning of certain results. The engine rolls the pool and passes each die with a tag saying which kind it is; the script decides what the tags mean. The engine knows nothing about Hunger.
>
> **Opposite check.** A d20 check is one twenty-sided die plus a modifier against a target number: a shorter script over the same engine dice call. Nothing here is V5-specific.
>
> **What a fresh state guarantees** (D-028). Two rules that stages one to four left to authors are guarantees from stage five: whatever a run writes to a global or to a top-level local, it is gone before the next run; and whatever a run changes in a library table (`string`, `table`, `math`, `utf8`) or in the strings' metatable (`getmetatable("")`), the next run starts from the libraries as the sandbox sets them up. `engine` stays read-only within a run. A script that relied on keeping something between runs, against the earlier rule, now sees it start afresh each time.
>
> **Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.
>
> - A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
> - A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.
>
> **Limits the sandbox enforces** (Kale, 2026-11-24). An `engine.roll` tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls; past either, the run fails as a script error. Metatables are sealed: `setmetatable` installs a private copy of the fields Lua reads from a metatable (its event names, such as `__index` and `__add`, and `__name`, `__tostring`, `__pairs` and `__metatable`), while `getmetatable` still returns what Lua would: the script's own table, or its `__metatable` field. So everything in a metatable is fixed when `setmetatable` runs, apart from the tables it points to. A metatable with `__gc` or `__mode` is refused, so scripts have neither finalizers nor weak tables.
>
> **Known gaps.** The instruction limit counts Lua instructions only, not time spent inside the string library, so a backtracking pattern over a long string can run for minutes (Kale, 2026-11-23). A run that reaches the 16 MB memory limit can fail at a different point after a resume, so the dice it drew before failing can differ (Kale, 2026-11-24). Both are accepted for stage one. From stage five every run starts from the same memory (D-028), which should close the second gap; it stays listed here until a test shows a run that reaches the limit failing at the same point after a resume.
>
> **V5 check, from stage five.** A V5 action that remembers nothing between calls, such as a check, a Rouse Check or a contest, behaves as before. A V5 power whose effect lasts a scene, such as a Discipline left active, cannot be remembered in a script's variables between runs, and never could be safely: it is a value in the store, such as a list of active powers on the character, which the action's script adds to and later removes from.
>
> **Opposite check, from stage five.** A d20 spell with a duration is the same: a condition in the store, not a variable in the script. A fresh state per run favours no rules system, since every system's lasting state already lives in the store (section 8).

## What is there now

- `include/engine/script_host.hpp` declares `ScriptHost` with three operations: `load(path, source)`, which compiles a script and runs its top level, returning problems (a syntax error, an error in the top level, or "script defines no function 'run'"); `run_params(path)`, the parameter names of the script's `run` in the order written; and `run(path, args, store, dice)`, which opens a store transaction, calls `run` with the arguments by parameter name, commits on success and rolls back on any error, and rethrows a `DiceError` after rolling back.
- `src/script/script_host.cpp` makes **one** `lua_State` in `ScriptHost`'s constructor (`lua_newstate(&allocate, &im.state, 0)`, seed 0, the fixed string-hash seed `third_party/VERSIONS.md` describes) and sets the sandbox up once (`open_sandbox`). Each loaded script gets its own environment table over a shared base table (`environment_meta_key`), and `ScriptHost::Impl::runs` keeps a registry reference to each script's `run`. `run` calls that reference in the same state every time. The allocator holds all scripts of one host to 16 MB together (`kMemoryLimit` in `host_state.hpp`); the count hook holds each load or run to 1,000,000 instructions (`kInstructionLimit`).
- `src/script/host_state.hpp` explains why no C++ frame that a Lua error can cross may hold an object with a destructor or a `try` block (Lua raises with `longjmp`, which on Windows unwinds through C++ frames). Keep to it.
- `src/session/session.cpp` (not yours) calls `load_scripts(game, host)` once when a session starts, which loads each action's script and compares `run_params` with the action's declared parameters, and then calls `host.run` for every applied call to an action. `src/cli/validate.cpp` (not yours) does the same through `load_scripts` with a `ScriptHost` of its own.
- `tests/script/` holds `script_host` (`script_host_tests.cpp`) and `script_sandbox` (`script_sandbox_tests.cpp`), label `script`, registered with `engine_add_test` from `tests/support`.

## Interfaces you must honour

`ScriptHost`'s public interface stays exactly as it is: the same constructor, move operations, `load`, `run_params` and `run`, with the same arguments, results and errors. Only the comments in `include/engine/script_host.hpp` change, to say that each load and each run has a state of its own. What a caller sees is the same in every way but one: nothing a run does reaches a later load or run.

## What to build

1. **What `ScriptHost` keeps.** For each loaded script: its path, its source text and the parameter names of its `run`, read when it was loaded. No Lua state lives between calls.
2. **`load(path, source)`.** Opens a new state with seed 0 and the allocator and count hook as now, sets the sandbox up, compiles the source as text (mode `"t"`, chunk name `@<path>`, as now), runs its top level in the script's own environment, and reads `run` and its parameter names. It reports exactly the problems it reports today, at the same positions, then closes the state. A load that fails leaves the path unloaded, as now. Loading one script cannot change what another script sees, since each has its own state.
3. **`run(path, args, store, dice)`.** Opens a new state, sets the sandbox up, compiles the script and runs its top level, then calls `run` with the arguments, exactly as now, and closes the state whatever happens. Keep these as they are:
   - The top level runs before the run's store and dice are set in `HostState`, as at load, so an `engine` function called from the top level behaves as it does at load. Only `run` itself sees the store and the dice.
   - The top level and `run` each have the full instruction limit, as a load and a run have now.
   - The 16 MB memory limit now holds for the one state of one load or run.
   - Errors, their text and their positions are the same as now, and so are the transaction, the rollback, the rolls recorded and the rethrown `DiceError`.
   - If the source compiles or its top level runs differently than it did at load (it cannot, since nothing outside the script differs, but a memory or instruction limit could be reached), the run fails as a script error with that error's text, and the store is rolled back.
4. **`run_params(path)`.** Returns the names read at load, with no Lua call.
5. **Everything else in `src/script/`** (the sandbox, the `engine` library, the value conversions, sealed metatables, the refused formats) is unchanged. Where the code assumed one state for the host's life (such as unreferencing a script's `run` in `Impl::forget`, or collecting garbage before each run), remove what no longer applies.

Do not cache a compiled script or a prepared state between runs to save time, and do not load binary chunks: the point of the change is that every run starts from the same nothing. If the measured cost (below) threatens the budget, stop and report it instead.

## Tests

Add two tests, label `script`:

1. **`script_fresh_state`** (`tests/script/fresh_state_tests.cpp`), with a store and dice made as the existing script tests make them:
   1. A script whose `run` adds 1 to a global counter (creating it as 0 if it is nil) and returns it returns 1 on each of three runs in a row.
   2. A script whose top level declares `local n = 0` and whose `run` adds 1 to `n` and returns it returns 1 on each of three runs.
   3. A script whose `run` changes a library table (sets `string.upper` to nil, adds a field to `table`, replaces `math.floor`) and returns nothing; a second script, run after it in the same host, finds `string.upper`, `table` and `math.floor` as the sandbox sets them up. The same for a change to the strings' metatable through `getmetatable("")` where the sandbox allows one; if the sandbox refuses every such change, show the refusal instead.
   4. The same as 3, made in a script's top level at load: a second script loaded after it sees the libraries unchanged, and so does a run of the first script itself.
   5. A run that fails with an error, and one that rolls back after a `DiceError`, are each followed by a run of the same script that succeeds and starts afresh.
   6. A run that reaches the 16 MB memory limit fails with the same error, at the same line, after the same rolls, each of three times in a row, whether or not other scripts ran before it in the same host. (This is the test design section 6 asks for before its second known gap can be closed. Report the result; the design's text is not yours to change.)
   7. `run_params` gives the same names after a run that redefined `run` inside itself as before it.
2. **`script_run_cost`** (`tests/script/run_cost_tests.cpp`): loads the sample experience's `examples/v5_sample/rules/actions/check.lua` (read from the source tree; pass its path from CMake) and runs it 1,000 times with a fixed pool and seed against a store holding one character with the traits it reads, then prints on standard output the mean and the slowest time of one run, in microseconds. It passes when the slowest run is under 50 ms, the engine's whole budget for one turn (design section 3); the figures it prints are what you report, not what it checks. It reads the clock, which test code may.

Every existing test must pass unchanged: `script_host` and `script_sandbox` above all, and every `engine test` and acceptance test with the same state digests. If a test fails because it relied on something carrying over between runs, stop and report which and why; do not change a test you do not own.

## Files you may create or change

`include/engine/script_host.hpp` (comments only), everything under `src/script/` and everything under `tests/script/`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L script --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
./build/engine serve examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml --stats < <the coterie's turn messages>
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly two more tests than before your change (other briefs running at the same time add tests of their own, so count against the `main` you started from). `engine test` on the sample prints exactly `tests/acceptance/expected_test_output.txt`, and on the coterie exactly `tests/acceptance/expected_coterie_test_output.txt`, digests included. For the last command, write the coterie test case's turns as `turn` messages, one per line, `{"type":"turn","player":"<by>","text":"<player>"}`, as the acceptance tests' helper `acceptance_player_lines` does; its `--stats` lines on standard error give the peak memory and the slowest turn, which you report.

## Out of scope

- Any change to `load_scripts`, the session, the command line or the game builder. If one is needed, stop and report it.
- Closing the first known gap in section 6 (time spent inside the string library); changing the instruction or memory limits; changing the sandbox's rules.
- Caching compiled scripts, precompiled chunks, or a pool of states.
- Editing `DESIGN.md`. If your test 6 passes, say so; the project's owner decides whether the known gap is closed.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. What `script_run_cost` printed on each platform you ran (mean and slowest run, in microseconds), and the peak memory and slowest turn from `--stats`, with the same figures from `main` before your change for comparison.
4. The result of test 1.6 on each platform: whether a run reaching the memory limit failed identically each time.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
