Revision: 1

# BRIEF-S5-08: The relay's page

## Goal

Write the one web page through which a player plays their seat: `relay/page.html`, a single HTML file with its script and styles inside it, no framework, no build step and nothing fetched from anywhere else. The relay (BRIEF-S5-06) serves it at each seat's join link. It opens the seat's stream of messages, shows the session as it happens, and posts each line the player types. Then write the two hand checks that prove it: `tests/acceptance/RELAY_CHECK.md`, which plays the two-player example's scripted test case in two browsers with no API key, and part 5 of `tests/acceptance/LIVE_CHECK.md`, which plays a live two-player session through the relay and saves, stops and continues it.

## Where this brief sits

Phase 3 of stage five. It starts once BRIEF-S5-06 (the relay) is merged; `relay/page.html`, a placeholder until now, passes to you from that brief. Read `relay/` first, above all how the relay names seats, numbers events, refuses lines and ends. It runs in parallel with BRIEF-S5-07 (warnings and the rule file), which touches none of your files. BRIEF-S5-09 (acceptance) starts once you are merged; `RELAY_CHECK.md` and `LIVE_CHECK.md` pass to it.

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

Design section 19, "The relay", quoted in full; the paragraph headed "The page" is yours, and the rest says what the page receives:

> The relay lets players on other machines join a session. It is a program outside the engine (R-1): to the engine it is one front-end, as the text client is, and to the players it is a small web server. It is the program D-044 left to stage five, and it changes nothing in the engine: `engine serve` keeps its one connection, its one thread and its one writer per save.
>
> **The program** (D-049). `engine-relay` (its released name is chosen in stage seven, D-067) lives in its own directory, `relay/`. It is written in C++, built by CMake and run by CTest on both target platforms, like the client (D-045), and it includes no engine header and links no engine library. It uses the vendored nlohmann/json to read the engine's messages and cpp-httplib to serve HTTP (D-061). Unlike the engine, it uses threads: cpp-httplib answers each request on a thread from a pool, and one more thread reads the engine's output. The rule that engine code starts no thread belongs to the engine, and the relay is not the engine.
>
> ```
> engine-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats]
>              <engine> <experience> [<serve argument>...]
> ```
>
> **One relay, one session** (D-065). The relay starts `<engine> serve <experience>`, with any serve arguments given (such as `--save` or `--scripted`), as a child process, and reads its standard output, as the client does. Once `ready` has arrived for every player character, it makes one **key** for each player character (a random number of 128 bits, from the operating system's secure source of random numbers, written as 32 hexadecimal characters) and prints one join link per player character on its standard output, such as `character.wren http://127.0.0.1:8080/play/3f9c…`. The host gives each player their link (D-063). The keys are new each time the relay starts, so continuing a saved session later means handing out new links.
>
> **Where it listens** (D-063, D-065). By default the relay listens on the local machine only (`127.0.0.1`), so nobody else can reach it by accident. `--listen` names another address, such as `0.0.0.0` for every network the machine is on. The relay speaks plain HTTP, so keys and lines cross the network unencrypted. Encryption is left to a web server put in front of it, a **reverse proxy**, which takes the players' HTTPS requests and passes them on to the relay; `--url` then gives the public address that the printed links should use. Whenever the relay listens beyond the local machine and `--url` does not begin with `https://`, it warns on standard error that keys and lines travel unencrypted. A proxy in front must not hold back the stream of messages until it ends (in nginx, for example, `proxy_buffering off`). A key travels in the address, so it can appear in a browser's history and in a proxy's log.
>
> **What a player's browser uses.** Three paths, each beginning with the seat's key:
>
> | Request | What it does |
> |---|---|
> | `GET /play/<key>` | Sends the page (below) |
> | `GET /play/<key>/events` | Opens this seat's stream of messages, as server-sent events |
> | `POST /play/<key>/line` | Sends one line the player typed, as the body, in UTF-8 |
>
> A key the relay did not make is answered with 404 Not Found and nothing else. These three paths are the relay's whole interface to players. They are written down here so that another front-end, such as a page of the user's own, can use them instead of the relay's page.
>
> **The stream** (D-062). Each message for a seat is one server-sent event (section 11): an `id:` line holding the message's number, counting from 1 for each seat, and a `data:` line holding the message as one line of JSON. A browser's built-in `EventSource` reconnects by itself when a connection drops, naming the last number it received in a `Last-Event-ID` header, and the relay then sends every later message before carrying on. So the relay keeps every message for every seat for the whole session: at the two-player example's rate, about 4 KB a player a turn. A seat may have more than one stream open, such as in two browser tabs, and each receives everything. When a stream has been quiet for 15 seconds the relay sends a comment line, which the browser ignores, so that a proxy does not drop the quiet connection, as the HTML standard advises.
>
> A seat receives:
>
> - every message the engine addresses to that seat's player character by its `viewer` field (section 15), in the order the engine sent them, unchanged except that `ready` and `turn_end` lose their `digest` field (D-065, section 17). The relay reads no other field of a message beyond `type` and, on `turn_end`, `budget.spent`;
> - an `error` of kind `bad_message` refusing a line this seat sent (below);
> - an `error` of kind `failed`, if the session fails, as every seat does;
> - messages from the relay itself, of type `relay`, each with a `kind` and a `text` for showing: kind `refused` when the relay itself refuses one of this seat's lines, and kind `ended` when the session is over. A front-end ignores message types it does not know (section 15), so these break nothing.
>
> **Lines** (D-063, D-065). The relay builds each `turn` message itself, from the seat's character and the line's text, so a page can neither speak for another character nor send any other kind of message. It writes lines to the engine's standard input one at a time, in the order they arrive from all seats, and keeps the seat of each in a queue. The engine answers every line it reads with exactly one `bad_message` or one `turn_start` to every player (section 15). So on each `bad_message` the relay takes the first seat off the queue and sends the error to that seat alone; on the first copy of each `turn_start` it takes the first seat off the queue and does nothing more, since `turn_start` already goes to every player. The relay itself refuses, with a `relay` message of kind `refused` to that seat and nothing sent to the engine: an empty line; a line longer than 4,000 bytes; and every line once a `turn_end` has reported the session's budget spent, since a turn sent then would record the line and call no model (section 15).
>
> **Joining late, leaving and coming back** (D-065). Play can begin as soon as the links are printed. A seat whose player has not yet joined still has its messages kept, and receives all of them, from `ready` on, when the player joins. A player who closes the page, or whose connection drops, affects only their own stream; they come back with the same link, and their stream resumes where it stopped. No player can stop the session.
>
> **Ending** (D-065). The session ends in one of three ways. The host stops the relay, by ending its standard input or typing `/quit` there, as with the client, or by interrupting it; the relay then closes the engine's standard input, and the engine plays and saves any turns already sent, and exits (section 15). Or the engine fails, sending an `error` of kind `failed`, which the relay sends to every seat. Or the engine's output ends for any other reason. In each case the relay sends every seat a `relay` message of kind `ended`, closes every stream, refuses any further request, and exits with the engine's exit code, or with code 1 if it could not start the engine. If the engine fails before `ready`, no link is printed: the relay copies the engine's standard error to its own and exits.
>
> **The log** (D-065). `--log <file>` records every line read from the engine, digest included, and every line written to it, in the order the relay handled them, as the client's `--log` does. Tests compare the digests there with those `engine test` prints; the players never see them.
>
> **The page** (D-064). One HTML file, `page.html`, with its script and styles inside it, no framework and no build step. The relay reads it once, when it starts: from `--page` if given, otherwise from beside the relay program, where the build puts it; and it serves it at `/play/<key>`. The page opens the seat's stream and posts each line the player types. It shows the narration as it arrives, replaced by `turn_end`'s whole narration, and removes a reply's text on a `discard`; each `turn_start` as the speaker's line, naming their character; notices; rolls; whispers, marked as private; refusals; and a sheet of the player's own visible values, built from `state` and `change`. It ignores fields and message types it does not know. It is checked by hand, not by an automated test: `tests/acceptance/RELAY_CHECK.md` plays the two-player example's scripted test case in two browsers, with no API key.
>
> **How it is tested.** A C++ test, run by CTest on both target platforms, starts the relay on a free port of the local machine with `--scripted` and the two-player example's test case, and speaks HTTP to it with cpp-httplib's own client. It joins both seats, sends the test case's lines from the right seats, reconnects with `Last-Event-ID`, tries a wrong key, sends a line the engine refuses, and closes one seat's stream part-way. It compares what each seat receives with what `engine serve --scripted` sends that viewer, less `digest`, and the digests in the relay's log with those `engine test` prints. It uses no network beyond the local machine.
>
> **Footprint.** Each open stream holds one of cpp-httplib's threads until it closes, so the relay sizes its pool for eight players with two streams each, plus their lines; and it holds every seat's messages in memory. Section 3 gives the relay a budget of 50 MB of resident memory with eight players joined, which `--stats`, as on `serve`, lets a test check.
>
> **V5 check.** A coterie of three plays from three homes. Each player's clan reaches only their own browser, as do the roll of their own Auspex and the Storyteller's whisper of what they perceive; the roll to notice someone following the coterie reaches nobody; and Marcus's attitude changing moves no digest that any player sees. Every player sees a social conflict between two of the characters, and its Willpower damage. The relay does all this by `viewer` alone and knows nothing of clans, Auspex or Willpower: who may see what is settled by the ruleset's audiences, in the engine (section 17).
>
> **Opposite check.** A d20 party of four joins the same way: the monsters' hit points, hidden by their schema's audience, reach no browser; the warlock's patron reaches only the warlock's player; initiative and damage reach everyone. The relay's paths, keys, numbering and refusals know nothing of any rules system.

Design section 15, "The front-end API", quoted in full: every message the page may receive, but the relay's own, is described here.

> A front-end shows the game to a player and passes on what the player types; it is outside the engine (R-1). The **API** (application programming interface) is the agreed set of messages through which a front-end runs a session. Stage three's API needs no network code and no new dependency. Stage four adds group play on the same transport: every message is addressed to one player and filtered by what that player may see (D-014, D-044). This is version 2 of the message set.
>
> **Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).
>
> - Messages are UTF-8. The engine ends every line with a line feed alone, on both platforms (on Windows it writes its standard output in binary mode, so that no carriage return is added), and it accepts a carriage return before the line feed in what it reads.
> - Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it, and from protocol 2 it must also ignore message types it does not know.
> - The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
> - Standard output carries messages and nothing else. Standard error carries text for people only; a front-end may show it or discard it. It holds the problems that stop a session from starting, and two things written when a session that started ends: the `Model use:` line that `play` also prints, giving the model calls and tokens of a session that ran against the Anthropic backend and made a call, and then the `--stats` figures, if asked for (section 13, D-047).
> - The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends, so lines from several players are played one at a time in the order they arrive (D-015). A turn cannot be cancelled.
> - The messages do not depend on the transport, so the relay (section 19), which speaks HTTP to players, carries the same messages unchanged.
>
> **One session per process.** `engine serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. In group play that one front-end carries every player's lines to the engine and hands each player the messages addressed to them (D-044): the text client does so for players at one terminal (D-051), and from stage five the relay does for players on other machines (section 19). The engine cannot tell who typed a line, so it trusts the front-end to name the right player (section 16). The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, sends no more messages, and exits with code 0. A failure that stops the session ends it with code 1. A front-end that stops reading, or goes away, does not stop the turns it has already sent: the engine plays and saves them to their end, a message it cannot write is not a failure, and against the Anthropic backend those turns still make their model calls (D-047).
>
> **Addressed messages.** From stage four, every message from the engine except `error` is for one player, its **viewer**, named in its `viewer` field by the ID of that player's character (section 16). A message that several players may see is sent once to each of them: the copies are identical but for `viewer`, and they are sent one after another, in the order of the experience's list of player characters. A message that no player may see is not sent at all; section 17 says who may see which. With one player character, every message is addressed to that one player, so a front-end written for protocol 1 that ignores what it does not know, as the stage-three client does, still plays a solo session. An `error` is for the front-end itself and names no viewer.
>
> **Messages from the front-end.** There is one.
>
> | Type | Fields | Meaning |
> |---|---|---|
> | `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |
>
> A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on.
>
> **Every line gets one answer** (stated from stage five, D-065; the engine has behaved so since stage four). The engine reads the front-end's lines in order, and answers each line it reads, before it reads the next, with exactly one of two things: one `error` of kind `bad_message`, or one `turn_start`, sent to every player (one copy each, one after another), which begins the turn that plays the line. The only exception is a failure that ends the session, after which nothing more is answered. So a front-end that keeps the lines it sent in order knows which line each `bad_message` refuses, although the `error` names no player; the relay relies on this to return each refusal to the player whose line it was (section 19).
>
> **Messages from the engine.** Each message but `error` also has `viewer`, as above.
>
> | Type | When | Fields |
> |---|---|---|
> | `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest` |
> | `state` | once, straight after `ready` | `entities`: every value the viewer may see, by entity ID and value name |
> | `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played) |
> | `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
> | `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
> | `discard` | when a reply whose text was sent is dropped | `reply` |
> | `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
> | `whisper` | when the Storyteller whispers to the viewer | `text` |
> | `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
> | `notice` | when the engine has something to tell the players | `kind`, `text` |
> | `turn_end` | once, when the turn is over | `narration`, `budget`, `digest` |
> | `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text` |
>
> The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. `digest` is the **state digest** that `engine test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, and it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed.
>
> **How a turn reads on the wire.**
>
> - The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. A front-end that showed the pieces as they arrived can replace them with it.
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made.
>
> **Notice kinds.** A front-end decides what to do by `kind`; the `text` is for showing and may be reworded. Kinds may be added later, and a front-end shows the text of a kind it does not know.
>
> | Kind | Sent when | Text today |
> |---|---|---|
> | `refused` | the model refused; its reply is dropped | The Storyteller could not continue this turn. |
> | `cut_short` | a reply hit the length limit; its text is kept | The Storyteller's reply was cut short. |
> | `model_unreachable` | a model call failed | The Storyteller could not be reached: (the reason) |
> | `too_many_rejected` | more of the model's calls were rejected than the retry limit allows | Too many of the Storyteller's requests were refused; the turn has ended. |
> | `too_many_calls` | the turn reached its limit of model calls | The Storyteller made too many requests in one turn; the turn has ended. |
> | `summary_failed` | the summary call failed, was refused or gave no text | The story so far could not be summarised; earlier turns are sent in full this turn. |
> | `budget_spent` | the session's ceiling stopped a call | The session's model budget is spent: the Storyteller cannot be called again until the budget is raised. |
>
> **The state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. In stage three the feed was **provisional** (D-043): unfiltered, showing everything, including values the Storyteller keeps from the player. From stage four it is filtered (D-014): each viewer's `state` holds every value that viewer may see, leaving out any entity with none, and each `change` goes only to the players who may see its value (section 17). It is no longer provisional, and its shape is now covered by `protocol`. Nothing sends the whole state any more; a developer who wants it reads the save, which is plain text (section 9).
>
> **Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.
>
> **An example.** The stage-one scene played with `engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml` (illustrative only: → is from the front-end, ← from the engine, and "…" marks what is left out). The sample has one player character, `character.player`, so every message is addressed to that player and the `turn` need not name its player. The test case's three canned replies are a check, a direct write and the narration, so the narration is reply 3; its replies report no tokens, so `used` stays 0, and the sample sets a ceiling of 2,000,000 tokens per session. The engine writes the keys of a script's `result` in alphabetical order. Marcus's attitude is seen by the Storyteller only (section 17), so `state` leaves it out, and the direct write that changes it sends the player nothing.
>
> ```
> ← {"type":"ready","viewer":"character.player","protocol":2,"experience":"V5 Sample: The Elysium Gate","scene":"scene.elysium_gate","continued":false,"players":["character.player"],"budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
> ← {"type":"state","viewer":"character.player","entities":{"character.marcus":{"hunger":1,…},"character.player":{"hunger":2,…},…}}
> → {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"turn_start","viewer":"character.player","player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"action","viewer":"character.player","name":"action.check","args":{"character":"character.player","pool":["attribute.charisma","skill.persuasion"],"difficulty":2},"result":{"difficulty":2,"hunger":[6,4],"normal":[7,2,9],"passed":true,"successes":3},"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
> ← {"type":"text","viewer":"character.player","reply":3,"text":"Marcus "}
> ← {"type":"text","viewer":"character.player","reply":3,"text":"turns "}
> ← …
> ← {"type":"turn_end","viewer":"character.player","narration":"Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\"","budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
> ```
>
> A reply refused part-way, and a turn stopped by the ceiling, read like this (the `turn_start` of each is left out):
>
> ```
> ← {"type":"text","viewer":"character.player","reply":1,"text":"You "}
> ← {"type":"discard","viewer":"character.player","reply":1}
> ← {"type":"notice","viewer":"character.player","kind":"refused","text":"The Storyteller could not continue this turn."}
> ← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":41250,"ceiling":null,"spent":false},"digest":"…"}
>
> ← {"type":"notice","viewer":"character.player","kind":"budget_spent","text":"The session's model budget is spent: the Storyteller cannot be called again until the budget is raised."}
> ← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":70412,"ceiling":70000,"spent":true},"digest":"…"}
> ```
>
> A turn in a two-player experience whose player characters are Wren and Ash, in that order. Ash uses a power of heightened senses, an action seen by its owner (section 17); the Storyteller's second reply whispers what Ash perceives, and its third narrates for both:
>
> ```
> → {"type":"turn","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"turn_start","viewer":"character.wren","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"turn_start","viewer":"character.ash","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"action","viewer":"character.ash","name":"action.sense","args":{"character":"character.ash","difficulty":3},"result":{"passed":true,…},"rolls":[…]}
> ← {"type":"whisper","viewer":"character.ash","text":"Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him."}
> ← {"type":"text","viewer":"character.wren","reply":3,"text":"Ash "}
> ← {"type":"text","viewer":"character.ash","reply":3,"text":"Ash "}
> ← …
> ← {"type":"turn_end","viewer":"character.wren","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
> ← {"type":"turn_end","viewer":"character.ash","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
> ```
>
> **Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. From stage four `play_turn` also takes the player whose line it is, and the listener gains a function for a whisper. `serve` makes each viewer's copy of every message, filtering what the listener reports by audience (section 17) between the session and its output; the session itself filters nothing. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).
>
> **What the API does not do yet.** It serves one front-end per engine process, which carries every player's lines (D-044); players on other machines join through the relay, a program outside the engine that is that one front-end for them (section 19). It cannot cancel a turn or raise the ceiling of a running session.
>
> **V5 check.** A V5 check reaches the front-end as one `action` message. Its `rolls` hold the normal dice and the Hunger dice as two rolls with different tags, and its `result` holds whatever the sample ruleset's script returned, such as `"messy": true` when a critical has a ten on a Hunger die, or `"bestial": true` when a failed check has a Hunger die showing 1. Damage of two kinds is two values on the character, so `action.damage` is followed by a `change` to `health_superficial` and, once the tracker has no empty box left, to `health_aggravated`; Hunger rising after `action.rouse` is a `change` to `hunger`; a social conflict is an `action.contest` with its rolls and result, followed by `change` messages for the Willpower damage it marked. The engine names none of these: the tags, the result's fields and the value names all come from the ruleset. From stage four a secret, such as a character's clan, reaches only the player who owns it, and a roll that no player may see sends no `action` at all (section 17).
>
> **Opposite check.** A d20 attack reaches the front-end through the same messages: one `action` whose `rolls` hold a single roll with `"sides": 20`, a `result` such as `{"hit": true, "total": 22}` returned by that ruleset's script, and a `change` to the target's `hit_points`. The notice kinds and the budget object are matters of the engine, the same for every ruleset, and who may see each value and each action is the ruleset's data (section 17), so a d20 ruleset that hides a monster's hit points uses the same messages. Nothing in the message set is specific to V5, so a quite different system uses it through data alone.

From design section 16 (quoted):

> **Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.

### Choices already made for this brief

These were settled with the design (its report's items 32, 36 and 37) and are not yours to change:

1. The three paths are written down in section 19, so that another front-end can use them.
2. The relay reads the page once, at start, from `--page`, otherwise from beside the program, where the build puts it.
3. What the page shows is listed in section 19. It is checked by hand in a new `tests/acceptance/RELAY_CHECK.md`, which needs no API key, and live in `LIVE_CHECK.md` part 5, which needs a key.

## What is there now

- `relay/` holds the relay (BRIEF-S5-06). It serves `page.html` from beside `build/engine-relay` (the build copies `relay/page.html` there whenever it changes), at `GET /play/<key>`; the seat's stream at `GET /play/<key>/events`; and lines at `POST /play/<key>/line` (`202` accepted; `400` or `409` refused, with a `relay` message of kind `refused` on the stream; `410` once the session has ended; `404` for a key it did not make). Each event's `data:` is one message as one line of JSON. The relay's own messages are `{"type":"relay","kind":"refused"|"ended","text":…}`. `ready` and `turn_end` reach the page without `digest`. Every answer carries `Cache-Control: no-store` and `Referrer-Policy: no-referrer`.
- `client/protocol.cpp` is how the text client shows a session: how it names a character from its ID, how it shows an action's rolls (`[action.check: normal 7 2 9; hunger 6 4]`), a whisper (`[Whisper for <name>: …]`), a notice and a refusal, and how it handles `text`, `discard` and `turn_end`'s narration. The page shows the same things in the same words where it can, so that the two front-ends agree.
- `examples/v5_coterie` is the two-player example (Wren then Ash), with the scripted test case `scenes/tests/coterie.toml`: four turns, two by each player, with a whisper to each, actions seen by both, by one, and by neither. Read its `README.md`.
- `tests/acceptance/LIVE_CHECK.md` has parts 1 to 4, each with "Before you start", "Steps (Linux, and Windows in the MSYS2 UCRT64 shell)", any Windows-only steps, and "What to report". Part 4 plays the coterie live through the client, saves, stops and continues it.

## Interfaces you must honour

### The page

- **One file**, `relay/page.html`, UTF-8, under 40 KB, with its script in one `<script>` element and its styles in one `<style>` element. It loads nothing from anywhere else: no font, image, stylesheet or script from another address. Its head carries `<meta charset="utf-8">`, a `viewport` meta element for phones, and a Content Security Policy as a meta element that allows only its own inline script and styles and connections to its own origin (`default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'`).
- **Plain JavaScript** that the current Firefox, Chrome, Edge and Safari run as written, with no module system and nothing to install.
- **Its addresses** come from the page's own path: with the path `/play/<key>` (any trailing `/` removed), the stream is that path plus `/events` and the line is that path plus `/line`, on the same origin. So the page works unchanged behind a reverse proxy that keeps the path.
- **Never as HTML.** Every piece of text from a message (narration, lines, names, whispers, notices, values) is put on the page as text (`textContent` or a text node), never as HTML, since another player's line and the model's narration are not to be trusted as markup.
- **Messages.** The page opens an `EventSource` on the stream and handles each event's JSON by `type`, ignoring any type, kind or field it does not know:
  - `ready`: shows the experience's name, and which character this seat plays (the message's `viewer`), and whether the session was continued from a save.
  - `state`: fills the **sheet**, a panel of the player's own visible values (every value of the entity whose ID is the seat's character, by name), and keeps the rest of the entities' values it was sent, for `change`.
  - `turn_start`: shows the line as the speaker's, naming their character, as the client names it.
  - `summarising`: shows that the story so far is being summarised.
  - `text`: adds the piece to the narration of reply number `reply`, as it arrives.
  - `discard`: removes reply number `reply`'s text from the narration on screen.
  - `action`: shows the action's ID and its rolls, as the client does.
  - `whisper`: shows the text marked as private to this player, so that it cannot be mistaken for narration both players hear.
  - `change`: updates the value in the sheet, or in what the page keeps.
  - `notice`: shows its `text`.
  - `turn_end`: replaces the turn's narration on screen with `narration`, whole; if `budget.spent` is true, shows that the session's model budget is spent and disables the line box.
  - `error` of kind `bad_message`: shows that the player's line was refused, with its `text`. Of kind `failed`: shows that the session has failed, with its `text`.
  - `relay` of kind `refused`: shows its `text` as a refusal of the player's line. Of kind `ended`: shows its `text`, closes the `EventSource` so that the browser does not try to reconnect, and disables the line box.
- **Sending.** A text box and a button (Enter sends too). An empty or spaces-only line is not sent. A line is posted to the line path with `fetch`, the line as the body, `Content-Type: text/plain; charset=utf-8`. On `202` the box is cleared; on `400` or `409` the box keeps its text, since the refusal arrives on the stream; on `410` the page shows that the session is over; on `404` that the link is not valid; on a network failure that the line was not sent. A line is never sent twice by the page.
- **Connection.** While the `EventSource` is reconnecting the page shows that it is; the browser resumes from the last event by itself. Reloading the page shows the whole session again from the first message, which the relay keeps.
- **Use.** The narration and the lines read as a conversation, newest at the bottom, scrolling to it as messages arrive unless the player has scrolled up. The log is an ARIA live region (`aria-live="polite"`), the text box has a label, and colour is never the only mark of a whisper or a refusal. It works at a phone's width.

### The hand checks

**`tests/acceptance/RELAY_CHECK.md`** (new), written as `LIVE_CHECK.md`'s parts are (before you start, steps for Linux and for Windows in the MSYS2 UCRT64 shell, what to report), needing no API key and no network beyond the local machine. Its steps:

1. Start the relay with `--port 0 --log <file>` on `examples/v5_coterie` with `--scripted examples/v5_coterie/scenes/tests/coterie.toml`, and open Wren's link in one browser and Ash's in another (or in a private window of the same browser).
2. Play the test case's four lines, each from its player's page, in order. Give the lines word for word in the check, taken from the test case.
3. At each turn, compare both pages with a list the check gives, written from what `engine serve --scripted` sends each viewer for that test case: each turn's line shown on both pages as its speaker's; the narration on both; each whisper only on its player's page, marked as private; each action on the pages of those who may see it, with its rolls; the sheet's values changing.
4. Send an empty line and a line of only spaces from one page; paste a line of more than 4,000 bytes into the other: what each page shows, and that nothing shows on the other.
5. Reload one page part-way: it shows the whole session again. Close one browser and play the next line from the other; reopen the closed link: it shows everything.
6. Open a link with one character of its key changed: the browser shows the relay's 404.
7. End the relay by typing `/quit` at its terminal: both pages show that the session is over and stop reconnecting; the relay exits with code 0. Then start it again and end it with Ctrl+C instead, on Linux and in a Windows console as well as the UCRT64 shell's window: the same, and the engine's log shows it played every line already sent.
8. On Windows, open the pages in Edge as well as one other browser.

"What to report": each step's result on each platform, the browsers and their versions, and any difference from the list in step 3.

**`tests/acceptance/LIVE_CHECK.md` part 5**: stage five's live check, needing an API key, written as part 4 is and reusing its conventions (paths under `/tmp` on Linux and `C:/Temp` on Windows; the key only in the environment variable). It proves "a live two-player session through the relay can be saved, stopped and continued": start the relay on `examples/v5_coterie` with `--save` and `--log`; play at least four turns from two browsers, asking for something each character alone would perceive so that a whisper is likely; check each whisper reached only its player; stop with `/quit`; check the save's lines as part 4 does; start the relay again on the same save, which prints new links; check that the old links get 404 and that `ready` (on the page) says the session was continued; play one more turn from each seat; stop. Its "What to report" asks for the counts part 4 asks for, the links printed each time (with the keys removed), and the relay's exit codes. Update the file's opening paragraph to name part 5 and the relay.

## What to build

The page, `RELAY_CHECK.md`, and part 5 of `LIVE_CHECK.md`, as above. Before you finish, run `RELAY_CHECK.md` yourself on every platform and browser you can, and report what you ran. If you have a browser you can drive from a program, you may use it to run the check; say so and how.

## Tests

None automated: section 19 says the page is checked by hand. The relay's own test, `relay_plays_coterie`, serves whatever `page.html` the build put beside the relay, so it still passes with your page; run it.

## Files you may create or change

`relay/page.html`, `tests/acceptance/RELAY_CHECK.md` (new) and `tests/acceptance/LIVE_CHECK.md` (its opening paragraph and a new part 5; parts 1 to 4 unchanged). Nothing else: not the relay's code or build, and no test.

## Commands that prove the work is done

On each platform, in a normal build:

```
cmake --build build
ctest --test-dir build -L relay --output-on-failure
ctest --test-dir build --output-on-failure
```

Each prints a line that starts `100% tests passed`, with the same number of tests as before your change. Then `RELAY_CHECK.md`, run by hand as it says, with every step as it describes. You do not run `LIVE_CHECK.md` part 5: it needs an API key, and the project's owner runs it.

## Out of scope

- Any change to the relay's code, its paths or its messages. If the page cannot do what this brief says with the relay as it is, stop and report what the relay would need.
- A framework, a build step, a second file, or anything fetched from elsewhere.
- Running `LIVE_CHECK.md` part 5, or anything that calls the Anthropic API.
- A page that shows more than the seat is sent: the page shows its own seat's messages and nothing else.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. What you saw at each step of `RELAY_CHECK.md`, on which platforms and in which browsers (with versions).
4. The page's size in bytes.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
