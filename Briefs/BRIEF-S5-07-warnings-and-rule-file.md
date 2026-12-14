Revision: 1

# BRIEF-S5-07: Warnings and the rule file

## Goal

Give `engine validate` warnings: five built in, each meaningful for any ruleset, and any number that an experience writes for itself in an optional rule file, `lint.toml`, as data. A warning marks something that is probably a mistake but does not stop the experience working: it prints as `file:line:column: warning: message` and does not change the exit code, unless `--strict` is given, when any warning printed makes the run fail. Then give both sample experiences an owner for every entry at their top level and a `lint.toml` of their own, so that each passes `validate --strict` with no warning, without changing anything any existing test case plays.

## Where this brief sits

Phase 3 of stage five. It starts once BRIEF-S5-05 (checking one part while another is broken) is merged; `src/game/`, `src/cli/` and their tests pass to you from that brief (which had them from BRIEF-S5-03), so read what those two briefs added first: the owners of top-level entries and `owner_of`, `snapshot` and `owns`, the partial build, `Note`, and the count line. It runs in parallel with BRIEF-S5-08 (the relay's page), which touches none of your files. BRIEF-S5-09 (acceptance) starts once you are merged and adds acceptance tests that run `validate --strict` on both samples.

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

From design section 18, "Authoring with several agents" (quoted):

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

> **V5 check.** A V5 experience built by five agents gives `rules/` to a rules agent (clans, Disciplines, and the scripts for checks, Rouse Checks and contests), `setting/` to a setting agent (the Prince, the Baron of the docks, Marcus's debt), `scenes/` and `characters/` to an agent each, and `experience.toml`, with the Storyteller's instructions and the owners table, to a lead. The scenes agent's `validate --only scenes` still checks its scenes while the rules agent is half-way through a broken Discipline file, and notes the checks that needed it. Its `owns` reports the moment it edits Marcus's file to suit a scene. The experience's `lint.toml` requires a clan on every character and keeps every fact short. The fixed warnings catch a fact no character knows and a Discipline no test case uses. Nothing here names a clan or a Discipline: ownership is by path, the warnings are about references, scripts, tests and owners, and the house style is data.
>
> **Opposite check.** A d20 dungeon built the same way gives classes and spells to a rules agent, rooms to a scenes agent and monsters to a characters agent. Its `lint.toml` requires `hit_points` and `armour_class` on every monster and caps a spell's description, and the same fixed warnings catch a room that nothing leads to and a spell that no test casts. Every mechanism here works through data alone.

From design section 13 (quoted):

> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17). From stage five it builds what it can when some files have problems, printing notes for the checks it could not make; it gives warnings, which `--strict` turns into failures; and it checks an experience's rule file and applies it (section 18).

### Choices already made for this brief

These were settled with the design (its report's items 10 to 15) and are not yours to change:

1. Five fixed warnings, each meaningful for any ruleset: nothing refers to this entity; no action uses this script; no test case calls this action; empty text; an entry at the top level with no owner.
2. The first and third warnings are given only when no file has a problem, since a left-out file could make them wrong. `validate` reads test cases only to find the actions they call; every other check of a test case stays with `engine test`.
3. A warning prints as `file:line:column: warning: message`. `--strict` fails on any warning that is printed, so with `--only` that means only the named directory's warnings.
4. The rule file is `lint.toml` at the experience's top level. It is the one other file allowed there, it is optional, and it has an owner like any entry.
5. A rule's keys are `files` (a wildcard pattern for the paths it covers), `require` (values each file must set itself), `name` (a wildcard pattern for file names), `max_length` (in characters, for named text values), `max_items` (for named lists) and `message`. Wildcards are `*` and `?` only, with no regular expressions. Each breach is a warning naming the rule's line. `validate` checks the rule file itself: an unknown key, a bad pattern, or a value that no schema declares is a problem in `lint.toml`.
6. Both samples gain owners for `experience.toml`, `lint.toml` and the sample's top-level `README.md`, and a `lint.toml` of their own. Both pass `validate --strict` with no warning.

## What is there now

- The loader (`src/loader/path_rules.cpp`, `classify_path`) allows exactly one `.toml` file at the top level, `experience.toml`; any other is a problem (`files at the top level must be experience.toml; put content in a domain directory`). Files that are not `.toml` or `.lua` are not read at all, so a top-level `README.md` is no problem. `FileRole` (`include/engine/doc.hpp`) is `Experience`, `Entity` or `TestCase`. The content hash (`src/loader/loader.cpp`) covers every file read except those under a `tests/` directory, which change nothing in play; a save made under one content hash cannot be continued under another (section 9).
- `src/game/` builds the experience partially and gives problems and notes (BRIEF-S5-05); `Game::owners` maps each owned top-level entry to its owner, and an entry that names nothing is a problem (BRIEF-S5-03). Test cases are documents with the role `TestCase`; their canned replies hold the model's calls to actions by the action's ID, such as `action.check`.
- `src/cli/validate.cpp` prints problems and notes and a count line such as `no problems, 1 note` (BRIEF-S5-05). `src/cli/main.cpp` parses `validate <experience> [--only <directory>]`.
- `examples/v5_sample` (nine test cases) and `examples/v5_coterie` (two test cases: `scenes/tests/coterie.toml` and `scenes/tests/coterie_resume.toml`) each have an owners table naming `rules`, `setting`, `scenes` and `characters`, and a `README.md` at the top. The coterie's `rules/` is a byte copy of the sample's, but for `rules/tests/` (the acceptance test `coterie_rules_match` checks this). The coterie's test cases call `action.check`, `action.contest`, `action.learn`, `action.sense` and `action.spot`, but not `action.damage`, `action.feed` or `action.rouse`, so today it would get the third warning three times. `tests/acceptance/expected_test_output.txt` and `tests/acceptance/expected_coterie_test_output.txt` hold what `engine test` prints for each, state digests included.

## Interfaces you must honour

### The loader

- `lint.toml` at the top level is allowed and read as a document with a new role, `FileRole::Lint`, added at the end of the enum. It has no kind and no ID. The message for any other top-level `.toml` file becomes `files at the top level must be experience.toml or lint.toml; put content in a domain directory`.
- `lint.toml` is not part of the content hash, as test cases are not: it changes nothing in play, so editing it never stops a save being continued.

### Reading the rule file (in `src/game/`)

`build_game` reads `lint.toml`, if there is one, and reports its problems as problems in `lint.toml`, at the place concerned, like any file's. Its shape:

```toml
[[rule]]
files = "characters/*.toml"
require = ["name", "concept", "clan"]
max_length = { concept = 120 }
message = "Every character has a name, a one-line concept and a clan."
```

- The top level holds only `rule`, an array of tables. Each rule holds only the keys `files`, `require`, `name`, `max_length`, `max_items` and `message`; any other key is a problem (`unknown key '<key>' in a rule`). `files` is required. A rule must hold at least one of `require`, `name`, `max_length` and `max_items`; one that holds none is a problem at its `[[rule]]` line.
- `files` and `name` are **patterns**: text in which `*` stands for any run of characters (none included) within one name, `?` for any one character within a name, and every other character for itself, compared as UTF-8 by code point. `files` is matched against a file's whole path from the experience root, with `/` between names; `name` against the file's name without `.toml`. A pattern is a problem if it is empty, contains `\`, begins or ends with `/`, holds an empty name (`//`), or holds a name that is `.` or `..`. Matching needs no backtracking beyond one name, so a long name cannot make it slow.
- `require` is a list of value names; `max_length` and `max_items` are tables from a value name to a whole number of at least 1 (for `max_length`) or at least 0 (for `max_items`). A value name that no schema in the experience declares is a problem at that name. A value of the wrong type is a problem, worded as the builder words the others.
- `message` is text.
- Rules apply only to entity files (role `Entity`), never to `experience.toml`, `lint.toml`, test cases or scripts. A rule whose `files` matches no entity file is not a problem.
- If `lint.toml` has any problem, no rule is applied, and no note is printed for the rules: its own problems are the report.
- `Game` gains, as its last member, the rules read, each with the line of its `[[rule]]`.

### The warnings

Add to `include/engine/game.hpp` a warning type (a position and a message) and one function that gives every warning of a built game, given the experience, the game and the set of files with problems from the partial build. Warnings are given only for a file that has no problem of its own, and the first and third only when no file in the experience has a problem. They are sorted by file, line and column. Their messages:

| Warning | Where | Message |
|---|---|---|
| 1 | the entity's file, `1:1` | `nothing refers to this entity` |
| 2 | the script's file, `1:1` | `no action uses this script` |
| 3 | the action's file, `1:1` | `no test case calls this action` |
| 4 | the value (or list item) | `empty text` |
| 5 | `experience.toml`, at the `[owners]` table's header | `no owner for '<entry>'` |

- **1.** Given for an entity that no other file names, in the ways section 18 lists: a reference value, an item of a list, `start`, `players`, or the name of a value declared in a schema (so a trait is referred to by the schema that declares a value of its name). Test cases do not count. Schemas and actions are not given it: a schema is named by its kind, and an action is called by the model.
- **2.** Given for a `.lua` file that no action's `script` names.
- **3.** Given for an action whose ID no test case's canned replies call.
- **4.** Given for a text value, or a text item of a list, written in an entity's file as empty or as spaces only (any mix of spaces, tabs and line ends).
- **5.** Given for each entry at the top level of the experience on disk, as `owners` would accept it as a key (names starting with `.` skipped), that the owners table does not name. It is given only when the experience has an owners table: an experience with no table has no owners, by design, and is not warned once per entry.

A **breach of a rule** is a warning in the file concerned, ending with the rule's place, ` (lint.toml:<line>)`, and then, if the rule has a `message`, `: <message>`:

| Breach | Where | Message, before the rule's place |
|---|---|---|
| a required value the file does not set itself | `1:1` | `missing '<value>'` |
| a file name that does not match `name` | `1:1` | `the name '<name>' does not match '<pattern>'` |
| a text value longer than `max_length` | the value | `'<value>' is <n> characters long, more than <max>` |
| a list with more items than `max_items` | the value | `'<value>' has <n> items, more than <max>` |

```
characters/marcus.toml:1:1: warning: missing 'clan' (lint.toml:2): Every character has a name, a one-line concept and a clan.
```

A value set by a schema's default is not set by the file itself. Characters are counted as Unicode code points.

### What `validate` prints

- Problems, notes and warnings together, in order of file, line and column (at one place: problems, then notes, then warnings), each filtered by `--only` as problems and notes are.
- The count line counts what was printed: `no problems`, `1 problem` or `<n> problems`; then `, 1 note` or `, <n> notes` if any note was printed; then `, 1 warning` or `, <n> warnings` if any warning was printed. So `2 problems, 1 note, 3 warnings`, and a run that prints no note and no warning ends exactly as before.
- **`--strict`**, a new option of `validate` only: the exit code is 1 if any problem or any warning was printed. Without it, warnings never change the exit code. `--strict` on another subcommand is a usage error. `--help` and the usage lines show it.

## What to build

1. The loader's changes and the rule file's reading, above.
2. The five warnings, the breaches of rules, the printing and `--strict`.
3. **The samples.** In both `examples/v5_sample` and `examples/v5_coterie`:
   - the owners table names `experience.toml`, `lint.toml` and `README.md` as well (`"experience.toml" = "lead-agent"` and the same owner for the other two);
   - a `lint.toml` that states a real house style for that experience, using each of `require`, `name`, `max_length` and `max_items` at least once between the two files, each rule with a `message` saying why;
   - `validate --strict` prints `no problems` and exits with code 0.

   For the coterie's third warning, add one test case, `examples/v5_coterie/rules/tests/body.toml`, in which the players' lines lead the Storyteller to call `action.damage`, `action.feed` and `action.rouse`, written as the sample's test cases are, and add its line to `tests/acceptance/expected_coterie_test_output.txt` (its count line becomes `3 tests: 3 passed, 0 failed`). The coterie's `rules/` stays a byte copy of the sample's outside `rules/tests/`, so `coterie_rules_match` still passes. Update each sample's `README.md` where it describes its owners, its test cases or how to check it, and say there what its `lint.toml` asks for.

   **Change nothing that a test case plays.** `expected_test_output.txt` and every existing line of `expected_coterie_test_output.txt` must stay byte for byte, and so must every expected file in `tests/acceptance/` you do not own. If a fixed warning in a sample can be silenced only by changing an entity, a script or an action in a way that changes a digest or what `serve` sends, stop and report the warning and the change it would need.
4. Fixtures and tests, below. Update every expected file that shows the top-level message or the usage lines.

## Tests

Label `loader`:

1. **`loader_lint_file`**: `lint.toml` at the top level is read with the role `Lint`, no kind and no ID; any other top-level `.toml` file still gets the (new) message; the content hash is the same with and without a `lint.toml` and with two different ones.

Label `game`:

2. **`game_warnings`**: experiences built in memory and on disk, each giving one of the five warnings at its place and no other; warnings 1 and 3 withheld while any file has a problem, and the others withheld only for the file with the problem; warning 5 given for a top-level file and a top-level directory, and not at all with no owners table; no warning 1 for a schema, an action, the start scene, a player character or a trait a schema names.
3. **`game_lint_rules`**: each kind of breach at its place with its message and the rule's line, with and without `message`; a value set by a default counted as missing for `require`; code points counted, not bytes, for `max_length`; patterns (`*` within one name only, `?`, literal characters, a name with several stars); each kind of problem in `lint.toml` (unknown key at the top and in a rule, missing `files`, a rule with nothing to check, each bad pattern, an undeclared value name, a wrong type) and that with any of them no rule is applied.

Label `cli`, with fixtures in `tests/cli/fixtures/`, each described in a comment beside its tests:

4. **`cli_validate_warnings`**: fixture `warnings`, a copy of `good` with an owners table that leaves one top-level entry out, an entity nothing refers to, a script no action names, an action no test case calls, and an empty text value: `validate` prints the five warnings and `no problems, 5 warnings`, exit code 0.
5. **`cli_validate_warnings_strict`**: the same with `--strict`: the same output, exit code 1.
6. **`cli_validate_warnings_only`**: `validate fixtures/warnings --only rules --strict` prints only the warnings in `rules/`, exit code 1; with `--only` naming a directory that has none of them, `no problems`, exit code 0.
7. **`cli_validate_warnings_with_problem`**: fixture `warnings_broken`, `warnings` with a TOML syntax error in a scene: warnings 1 and 3 are not printed, the others are (outside the broken file), and the problem is; exit code 1.
8. **`cli_validate_lint`**: fixture `lint`, a copy of `good` with a `lint.toml` whose rules each find one breach (one of each kind): the four warnings with the rules' lines and messages, `no problems, 4 warnings`, exit code 0.
9. **`cli_validate_lint_strict`**: the same with `--strict`: the same output, exit code 1.
10. **`cli_validate_lint_problems`**: fixture `lint_bad`, whose `lint.toml` has an unknown key, a bad pattern and an undeclared value name: three problems in `lint.toml`, no breach warning, exit code 1.
11. **`cli_validate_no_owners_table`**: `validate fixtures/budget --strict` (no owners table) prints no warning 5.
12. **`cli_usage_strict`**: `test fixtures/good --strict` is a usage error, exit code 2.

And on the samples, run by hand and reported (BRIEF-S5-09 turns them into acceptance tests): `validate --strict` on each prints `no problems` with exit code 0, and `engine test` on each prints its expected file exactly.

## Files you may create or change

`include/engine/doc.hpp`, `include/engine/loader.hpp`, everything under `src/loader/` and `tests/loader/`; `include/engine/game.hpp`, everything under `src/game/`, `tests/game/`, `src/cli/` and `tests/cli/`; everything under `examples/`; and `tests/acceptance/expected_coterie_test_output.txt`, only as section 3 of "What to build" allows. Nothing else; `tests/acceptance/expected_test_output.txt` must not change.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L loader --output-on-failure
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate examples/v5_sample --strict
./build/engine validate examples/v5_coterie --strict
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
./build/engine validate tests/cli/fixtures/warnings
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly twelve more tests than before your change (count against the `main` you started from). Both `validate --strict` runs print `no problems` and exit with code 0. `engine test` prints exactly `tests/acceptance/expected_test_output.txt` for the sample and `tests/acceptance/expected_coterie_test_output.txt` for the coterie. The last command prints what test 4 expects.

## Out of scope

- Rules that run scripts or regular expressions, rules on scripts or test cases, or any rule key beyond the six (D-060).
- Any warning beyond the five, and any check of a test case beyond the actions it calls.
- Changing what any existing test case plays, or the samples' rules, scenes, characters or setting beyond what section 3 of "What to build" allows.
- Acceptance tests (BRIEF-S5-09).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Every warning each sample gave before you changed it, and how you dealt with each.
4. The two `lint.toml` files, and why each rule is there.
5. Every existing expected file you changed, and why.
6. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
