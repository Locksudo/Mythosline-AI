Revision: 1

# BRIEF-S5-06: The relay

## Goal

Build `engine-relay`, the program that lets players on other machines join one session from a web browser. It starts `engine serve` as a child process, as the text client does, gives each player character a secret join link, and serves each seat over plain HTTP: the seat's stream of messages as server-sent events, and one request per line the player types. It routes each engine message to the seat its `viewer` names, removes the state digest, returns each refused line to the player who sent it, and ends cleanly however the session ends. It is a front-end outside the engine: it includes no engine header and links no engine library. You also move the client's per-platform code for starting the engine into a small library in `client/` that both programs link, and you prove the relay with a C++ test that plays the two-player example's scripted test case over HTTP on both platforms.

## Where this brief sits

Phase 2 of stage five. It starts once BRIEF-S5-02 (the relay's first proof) is merged **with its tests passing on the Windows checks** (decision D-070); `relay/` passes to you from that brief, so read `relay/tests/stream_proof.cpp` first: it shows how cpp-httplib is used here, and it stays as it is. You run in parallel with BRIEF-S5-04 (Windows names) and BRIEF-S5-05 (checking one part while another is broken), and BRIEF-S5-01 may still be running; none of them touches your files. BRIEF-S5-04 gives `engine-relay` its Windows manifest from the top-level `CMakeLists.txt` as soon as the target exists, so you need do nothing for that. BRIEF-S5-08 writes the relay's real page once you are merged; you write a placeholder page. BRIEF-S5-09 adds the relay's leg to the Windows test of paths.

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

Design section 19, "The relay", quoted in full:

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

Design section 15, "The front-end API", quoted in full: it is what the relay reads from the engine and writes to it.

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

From design section 16, "Players and turns" (quoted):

> **Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.

> **Who may speak for whom.** The engine cannot tell who typed a line, so it trusts the front-end to name the right player. Checking that a person speaks only for their own character belongs to whatever sits in front of the engine (D-044). The text client at one terminal does not check, since everyone there shares the keyboard. The relay of stage five does: each player joins through a link holding a secret key for one seat, and the relay writes that seat's character into every line the player sends, whatever the player's page says (section 19, D-063).

From design section 17, "Visibility and secrets" (quoted):

> **Known gap.** `ready` and `turn_end` carry the state digest of the whole store (section 15), so that a served session can be compared with `engine test`. A player who held the experience's files and the engine could test guesses at a hidden value that changed during play against it. Such a player already knows every starting secret from the files. Even without the files, the digest tells every player that some hidden value changed in a turn, since it moves when nothing they were sent changed (found by the stage-four build review in the two-player example's first turn, where only Marcus's hidden attitude changed). The relay does not send players the digest (section 19, D-065), so the gap remains only where every player's messages are shown whole, as with the text client at one terminal, where the players share one screen anyway.

### Choices already made for this brief

These were settled with the design (its report's items 22 to 36) and are not yours to change:

1. It is `engine-relay` in `relay/`, until stage 7 settles the released names (D-067). Its command line is `engine-relay [--listen] [--port] [--url] [--page] [--log] [--stats] <engine> <experience> [<serve argument>...]`. It listens on 127.0.0.1:8080 by default, and `--port 0` picks a free port and prints it, for tests.
2. The relay needs the client's per-platform code for starting `engine serve`. That code moves into a small library inside `client/` that both programs link. It stays outside the engine.
3. Links are printed once `ready` has arrived for every player. Each key is 128 bits from the operating system's secure random source (`BCryptGenRandom` on Windows, `getrandom` on Linux, not `std::random_device`, whose source has differed between libraries), written as 32 hexadecimal characters, and new on every start.
4. The paths are `/play/<key>`, `/play/<key>/events` and `/play/<key>/line`. A wrong key gets 404.
5. Each event carries `id:` with a per-seat number counting from 1, and `data:` with the message as one line. A reconnect with `Last-Event-ID` gets every later message replayed. All messages are kept for the session. A comment line is sent after 15 quiet seconds. A seat may have several streams open.
6. The relay removes `digest` from `ready` and `turn_end`, and reads no field of a message except `type`, `viewer` and `budget.spent`. (It must also read `kind` on an `error`, to tell `bad_message` from `failed`, as section 19 requires.)
7. The relay's own messages are `{"type":"relay","kind":"refused"|"ended","text":…}`.
8. The relay pairs each refusal with its line by a queue: it takes the front entry off on each `bad_message` and on the first copy of each `turn_start`. A `failed` error goes to every seat.
9. The relay itself refuses an empty line, a line over 4,000 bytes, and any line once a `turn_end` has reported the budget spent. Refused lines get HTTP 400 or 409, plus a `refused` message on the stream; an accepted line gets 202.
10. The relay's memory budget is under 50 MB of resident memory with eight players joined, checked with `--stats`. Its thread pool is sized for eight players with two streams each, plus their lines (at least 24 threads).
11. Ending: the relay stops on end of input, on `/quit`, or when interrupted. It then sends `ended` to every seat and exits with the engine's code, or with 1 if it could not start the engine. If the engine fails before `ready`, no links are printed.
12. `--log` works as the client's does, with digests included; tests compare them with `engine test`.
13. `--url` sets the public address for printed links behind a reverse proxy. A warning is printed whenever the relay listens beyond the local machine without an `https://` URL.
14. The relay reads the page once, at start, from `--page`, otherwise from beside the program, where the build puts it. Where an installed relay looks is left to stage 7.

## What is there now

- `relay/` (from BRIEF-S5-02) holds `CMakeLists.txt` (`add_subdirectory(tests)`) and `tests/` with `relay_stream_proof`, label `relay`. The top-level `CMakeLists.txt` adds it after `client`. `third_party/CMakeLists.txt` defines the `httplib` target (cpp-httplib 0.70.0, `<httplib.h>`, no TLS, threads, and on Windows `ws2_32` and `_WIN32_WINNT=0x0A00`).
- `client/` is the text client. `client/platform.hpp` declares what differs between the platforms: `prepare()`, `read_input_line`, `write_output`, `write_error`, `open_log` and the class `Engine` (start `<program> <args...>` with pipes to its standard input and output and its standard error inherited; `write`, `read`, `close_input`, `finish` with the exit code). `client/platform_posix.cpp` (`posix_spawnp`) and `client/platform_windows.cpp` (`CreateProcessA`, every `/` in the program's path turned into `\`) each define all of it; `client/CMakeLists.txt` compiles exactly one into `engine-client`. Read `client/main.cpp` for how the client parses its command line (options before `<engine>`, usage errors as `engine-client: <reason>; usage: <usage>` with exit code 2), how `--log` writes `< ` and `> ` lines, and how `/quit` and the end of input end a session (`client/protocol.cpp`).
- `client/tests/independent.cmake` is the test `client_independent`: it fails if anything under `client/` includes an engine header or a path that leaves `client/`, names a word starting `engine_` in a `CMakeLists.txt`, adds an include directory outside `client/` and `third_party/nlohmann`, or links anything but `nlohmann_json`. `client/tests/fake_engine.cpp` is a stand-in engine (target `client_fake_engine`) that plays a script of lines to write and lines to expect; read its header comment.
- `examples/v5_coterie` is the two-player example (players `character.wren` then `character.ash`); its scripted test case `scenes/tests/coterie.toml` has four turns, alternating between the two players. `tests/acceptance/` has the helper program `acceptance_player_lines` (target of that name), which writes a test case's lines as `turn` messages with `--turns`; read `tests/acceptance/client_plays_coterie.cmake` to see it used. The helper is a test program of the engine's; the relay's test may run it, as it runs the engine, but links nothing of it.

## Interfaces you must honour

### The shared library in `client/`

- `client/platform.hpp`, `client/platform_posix.cpp` and `client/platform_windows.cpp` become the static library `client_platform`, defined in `client/CMakeLists.txt`, with `client/` as its public include directory. `engine-client` links it in place of compiling the files itself; its behaviour does not change in any way, and every client test passes unchanged.
- `Engine::start` gains a last parameter with a default, `bool own_group = false`. When true, the engine is started in a process group of its own (POSIX: `posix_spawnattr_setpgroup` with 0; Windows: `CREATE_NEW_PROCESS_GROUP`), so that an interrupt typed at the host's terminal reaches the relay and not the engine, which then finishes its turns when the relay closes its input. The client passes nothing and is unchanged.
- `client_independent` is updated to allow exactly one more thing: `client_platform`, a library defined under `client/`, may follow a target in `target_link_libraries`. Every other rule stays.

### The program

```
engine-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats]
             <engine> <experience> [<serve argument>...]
engine-relay --help
```

- Options come before `<engine>`; the first argument that does not start with `--` is `<engine>`, the next is `<experience>`, and everything after is passed to `serve` unchanged, as the client does. Each option is given at most once. `--port` takes 0 to 65535. A usage error writes `engine-relay: <reason>; usage: <usage>` to standard error and exits with code 2. `--help` prints the two usage lines and one line per option, and exits with 0.
- **Before the engine starts**, in this order: it reads the page (from `--page`, otherwise `page.html` in the directory of the relay program itself), and if it cannot, writes `engine-relay: cannot read the page '<path>': <reason>` to standard error and exits with code 1; it binds to `<address>:<port>` (default `127.0.0.1:8080`), and if it cannot, writes `engine-relay: cannot listen on <address>:<port>: <reason>` and exits with code 1; then, if the address is not a loopback address (`127.0.0.1`, any other `127.x.x.x`, `::1` or `localhost`) and `--url` does not begin with `https://`, it writes one warning line to standard error saying that keys and lines will cross the network unencrypted. Then it starts `<engine> serve <experience> [<serve argument>...]` with `own_group` true; if that fails, it writes `engine-relay: cannot start '<engine>': <reason>` and exits with code 1.
- **Seats.** The seats are the `viewer`s of the run of `ready` messages at the start of the engine's output, in order (one copy for each player character, sent one after another; section 15). The run ends at the first message that is not a `ready`, which is the first copy of `state`. Then the relay makes one key per seat and prints one line per seat on standard output, in that order, and flushes: `<character ID> <base>/play/<key>`, where `<base>` is `--url` with any trailing `/` removed, or else `http://<address>:<port>` with the port actually bound. Nothing else is printed on standard output.
- **Keys** come from `getrandom` on Linux and `BCryptGenRandom` (with `BCRYPT_USE_SYSTEM_PREFERRED_RNG`, linking `bcrypt`) on Windows: 16 bytes each, written as 32 lower-case hexadecimal digits. If the source fails, the relay ends as when the engine fails, with code 1.
- **Routing.** Every line the engine writes is read on one thread, logged, and handled in order:
  - a message with a `viewer` that names a seat is added to that seat's list;
  - `ready` and `turn_end` are added without their `digest` field, re-serialised with `nlohmann::ordered_json` so that their other fields keep their order; every other message is added exactly as the engine wrote it;
  - an `error` of kind `bad_message` is added to the list of the seat at the front of the queue of lines, which is taken off; if the queue is empty, it is written to standard error and added to no seat;
  - a `turn_start` that follows a message that was not a `turn_start` is the first copy of a turn's start: the front of the queue is taken off, and the copy is routed by its `viewer` as usual;
  - an `error` of kind `failed` is added to every seat's list;
  - a `turn_end` whose `budget.spent` is `true` marks the budget spent for the rest of the session;
  - a line that is not a JSON object, or a message with no `viewer` that is not an `error`, or with a `viewer` that names no seat, is written to standard error and added to no seat.
  Before the seats are known, only the run of `ready` is kept; an `error` of kind `failed` there means no link is printed.
- **Each seat's list** holds its messages numbered from 1, kept for the whole session.

### HTTP

Served by cpp-httplib from a thread pool of 24 threads. Every answer carries `Cache-Control: no-store` and `Referrer-Policy: no-referrer`, so that a key is not kept in a cache or sent onward.

| Request | Answer |
|---|---|
| `GET /play/<key>` | `200`, `Content-Type: text/html; charset=utf-8`, the page's bytes as read at start |
| `GET /play/<key>/events` | `200`, `Content-Type: text/event-stream`, `X-Accel-Buffering: no`; then each message of the seat's list as `id: <n>`, `data: <message>` and a blank line, from the first (or from the one after the number in a `Last-Event-ID` header holding a whole number), each sent as soon as it is in the list; `: keep-alive` and a blank line after 15 seconds with nothing to send |
| `POST /play/<key>/line` | the body is the line, as UTF-8 (below) |
| anything else, including any request naming a key the relay did not make | `404` with an empty body |

**A line.** In one step, under one lock, so that the queue's order is the order of writing:

- if the session has ended (below), `410` with an empty body;
- if the body is empty: `400`, and the message `{"type":"relay","kind":"refused","text":"The line is empty."}` added to the seat's list;
- if the body is longer than 4,000 bytes: `400`, and `refused` with `The line is longer than 4,000 bytes.`;
- if the budget is spent: `409`, and `refused` with `The session's model budget is spent, so no more lines can be played.`;
- otherwise: the relay writes `{"type":"turn","player":"<seat's character ID>","text":<the body>}` and a line feed to the engine, logs it, puts the seat at the back of the queue, and answers `202` with an empty body. The text is the body as received, made into a JSON string with nlohmann/json's `error_handler_t::replace`, so that bytes that are not valid UTF-8 become U+FFFD and never break the message. If the engine can no longer be written to, the answer is `410` and nothing is queued.

Nothing in the page's request can name another character or send any other kind of message.

### Ending

The session ends when the host ends the relay's standard input or types `/quit` there (other lines typed there are ignored), when the relay is interrupted (`SIGINT` or `SIGTERM` on Linux; Ctrl+C, Ctrl+Break or the console closing on Windows), or when the engine's output ends for any reason. When the host ends it, the relay closes the engine's standard input and waits for the engine's output to end, so that the engine plays and saves the turns already sent. Then, in every case:

1. every seat gets `{"type":"relay","kind":"ended","text":"The session is over."}` as its last message;
2. every open stream sends what is left of its list, `ended` included, and closes; any later request is answered `410`;
3. the server stops once every stream has closed, or after 2 seconds;
4. the relay waits for the engine to exit; with `--stats`, writes `relay peak memory: <n> MB` (its own peak resident memory, in whole megabytes rounded up) to standard error; and exits with the engine's exit code.

If the engine's output ends before the seats are known, no link is printed, the engine's own standard error (which it shares with the relay's) has already told the host why, and the relay exits with the engine's exit code (1 if it was 0).

### `--log <file>`

As the client's: every line read from the engine as `< ` and the line, digest included, and every line written to it as `> ` and the line, in the order the relay handled them, opened with `open_log` before the engine starts (a log that cannot be opened is reported as the client reports it, exit code 1). The relay's own messages are not engine lines and are not logged.

### Files and build

- `relay/CMakeLists.txt` builds `engine-relay` (into the top of the build tree, beside `engine`, as `client/CMakeLists.txt` does for `engine-client`) from the relay's own sources and links only `client_platform`, `nlohmann_json`, `httplib` and, on Windows, `bcrypt`; and copies `relay/page.html` beside it as `page.html` whenever it changes. It sets its own warnings, as `client/` does.
- The relay's sources are yours to arrange inside `relay/`; keep what differs between the platforms (keys, the program's own directory, interrupts, peak memory) in two files of which exactly one is compiled, as the client does.
- `relay/page.html`: a placeholder for now, a short valid HTML page saying that this is the relay's page and that the full page comes in BRIEF-S5-08. BRIEF-S5-08 replaces it.

## Tests

Label `relay`, registered in `relay/tests/CMakeLists.txt`, each with a time limit of 120 seconds:

1. **`relay_independent`** (`relay/tests/independent.cmake`, run with `cmake -P`), written on the model of `client/tests/independent.cmake`: it fails if any file under `relay/` includes an engine header (a path naming `engine/` or `src/`) or includes by an absolute path or one that leaves `relay/`; if any `CMakeLists.txt` under `relay/` names a word starting `engine_`; if `target_link_libraries` there names anything but `client_platform`, `nlohmann_json`, `httplib`, `Threads::Threads`, `ws2_32` and `bcrypt`; or if an include directory is added outside `relay/`. The one difference from the client's rules: `relay/tests/CMakeLists.txt` may name paths in the source tree and the built programs (`$<TARGET_FILE:engine>`, `$<TARGET_FILE:acceptance_player_lines>`, `$<TARGET_FILE:client_fake_engine>`, `examples/v5_coterie`) in the arguments of `add_test`, since a front-end's test runs the real engine, as the acceptance tests do; say so in its header comment.
2. **`relay_plays_coterie`** (`relay/tests/plays_coterie.cpp`, a C++ program linking `client_platform`, `nlohmann_json` and `httplib`): stage five's "done when" for the relay.
   1. It runs `engine serve examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml` through `client_platform`, writes the four `turn` lines that `acceptance_player_lines --turns` gives for that test case, closes its input, and keeps every message it reads, grouped by `viewer`: these, less `digest`, are what each seat must receive. It runs `engine test examples/v5_coterie` and keeps the state digest printed for `scenes/tests/coterie.toml`.
   2. It starts the relay with `--port 0 --log <file>` on the same experience and test case, and reads the two links from its standard output.
   3. Seat Wren joins its stream at once; seat Ash does not join yet.
   4. A request with a key the relay did not make, on each of the three paths, gets `404` and an empty body. `GET` of each seat's page gets exactly the bytes of the `page.html` the build put beside the relay (so the test still passes when BRIEF-S5-08 replaces the page).
   5. Ash posts an empty line (`400`) and one of 4,001 bytes (`400`); Wren posts a line of spaces only, which the relay passes on and the engine refuses.
   6. The four lines are posted, each from its player's seat, each `202`, each after the previous turn's `turn_end` has reached Wren's stream.
   7. After the second `turn_end`, Wren's stream is closed and opened again with `Last-Event-ID` set to the last number it received; it receives the rest, with no message twice. Ash joins after the third turn, with no `Last-Event-ID`, and receives everything from its first message on.
   8. Once the fourth `turn_end` has reached both seats, the test ends the relay's standard input. Both open streams receive `ended` and close; the relay exits with code 0.
   9. Then it checks: each seat's messages, less `ended`, the `refused` messages for its own refused lines and the `bad_message` for its own refused line, are exactly, as parsed JSON and in order, what `engine serve` sent that viewer less `digest`; Wren's `bad_message` reached Wren alone; Ash's two `refused` reached Ash alone; no message the relay sent holds a `digest`; and the relay's log holds the four turn lines, each naming its seat's character, and its last `turn_end` carries the digest `engine test` printed.
3. **`relay_endings`** (`relay/tests/endings.cpp` or a CMake script, as you prefer), with the stand-in engine `client_fake_engine` and scripts of your own under `relay/tests/scripts/`:
   1. An engine that sends one `error` of kind `failed` and exits with 1 before any `ready`: the relay prints no link and exits with code 1.
   2. An engine that seats two players and then sends `failed` and exits with 1: each seat's stream receives the `failed` error and then `ended`, and the relay exits with code 1.
   3. An engine whose second `turn_end` reports `"spent": true`: the next line posted gets `409` and a `refused` message on that seat's stream, and nothing is written to the engine.
   4. A `bad_message` paired correctly when three lines from three seats wait in the queue, and the second is refused.
   5. Usage: no `<experience>` (exit 2), an unknown option (exit 2), `--port 70000` (exit 2), a missing `--page` file (exit 1, no engine started), and `--help` (exit 0).
   6. On Linux only: a `SIGINT` sent to the relay while a turn is in the stand-in engine's script makes the relay close the engine's input; the stand-in sees its input end and the relay exits with the engine's code, every seat having received `ended`.
4. **`relay_within_budget`**: with the stand-in engine seating eight players and playing twenty turns whose messages are as long as the two-player example's, sixteen streams open (two per seat) and one line posted per turn: every message reaches both streams of its seat, and with `--stats` the relay's peak memory is under 50 MB.

`relay_stream_proof` stays as it is, and every client test passes unchanged.

## Files you may create or change

Everything under `relay/` and everything under `client/`. Nothing else: no engine file, not the top-level `CMakeLists.txt`, not `tests/acceptance/`, not `third_party/` and not the workflow.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L relay --output-on-failure
ctest --test-dir build -L client --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine-relay --help
```

Each `ctest` run prints a line that starts `100% tests passed`. The `relay` label runs `relay_stream_proof` and your four tests; the full run has exactly four more tests than before your change (other briefs running at the same time add tests of their own, so count against the `main` you started from). Then play once by hand: `./build/engine-relay --port 0 ./build/engine examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml`, open each printed link's `/events` path with `curl -N`, post the four lines with `curl --data-binary`, and paste what you saw.

If you can run only one platform yourself, the workflow's other job is the proof for the other: the work is done only when both pass.

## Out of scope

- The real page (BRIEF-S5-08) and `RELAY_CHECK.md`.
- The relay's leg of the Windows test of paths and the Windows manifest (BRIEF-S5-04 and S5-09).
- TLS, accounts, more than one session, fewer seats than the experience's players, a seat that sees everything, or any change to the engine or its messages. If the engine's behaviour stops the relay doing what section 19 says, stop and report it.
- Installing the relay or its page anywhere (stage 7).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", which platform(s) you ran them on, and what you saw playing by hand.
3. The relay's peak memory in `relay_within_budget` on each platform you ran.
4. Anything in cpp-httplib that behaved differently from its documentation, or from `relay_stream_proof`, on either platform.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
