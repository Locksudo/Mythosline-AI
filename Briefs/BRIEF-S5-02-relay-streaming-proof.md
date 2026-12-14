Revision: 1

# BRIEF-S5-02: The relay's first proof: cpp-httplib streaming on both platforms

## Goal

Vendor cpp-httplib, the one-header HTTP library the relay will use, and prove on both target platforms, before anything else is built on it, that it does what the relay needs: a server on the local machine that keeps a stream of server-sent events open to several browsers at once, sends each event as soon as it exists, lets a client that reconnects pick up after the last event it received, takes a line posted to it, refuses an unknown key, and stops cleanly while streams are still open. You build this as one small test program, `relay_stream_proof`, that plays both the server and its clients. The real relay (BRIEF-S5-06) is not part of this brief.

This proof matters because cpp-httplib's own README says that "Cygwin and MSYS2 including MinGW are neither supported nor tested", and Windows through MSYS2's UCRT64 environment is where the project's owner builds. The project's owner chose to keep the library and prove it first (decision D-070). So the deliverable is not only the code: it is a run of the continuous-integration workflow in which this test builds and passes on Windows.

## Where this brief sits

Phase 1 of stage five, and the first relay brief. It runs in parallel with BRIEF-S5-01 (a fresh Lua state for every run) and BRIEF-S5-03 (owners, `snapshot` and `owns`), which touch none of your files. BRIEF-S5-04 (Windows names) and BRIEF-S5-06 (the relay) start only once you are merged with `relay_stream_proof` passing on the Windows checks. If you cannot make it pass there, stop and report: the relay's choice of library then goes back to the project's owner (D-049 part 1 and D-061) before any other relay brief starts.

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

The relay, design section 19, quoted in full. You build none of it yet; your test proves the HTTP behaviour it rests on (the three paths, the stream, reconnecting, lines, a wrong key, ending, and the footprint):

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

## What is there now

- `third_party/` holds toml++ 3.5.1, nlohmann/json 3.12.0 and Lua 5.5.1, each described in `third_party/VERSIONS.md` (source, download address, SHA-256 of each file as downloaded, licence) and each made a CMake target in `third_party/CMakeLists.txt`, with its include directory marked `SYSTEM` so that its headers raise no warnings in the project's own code.
- The top-level `CMakeLists.txt` adds `third_party`, every engine part, their tests, `tests/acceptance` and finally `client`.
- `client/` is the text client, a separate program that sets its own warnings (`-Wall -Wextra` on GCC and Clang) and links nothing but `nlohmann_json`. There is no `relay/` directory yet.
- The workflow `.github/workflows/build.yml` builds and runs every CTest test on `ubuntu-latest` and on `windows-latest` in MSYS2's UCRT64 environment, with the packages `mingw-w64-ucrt-x86_64-gcc`, `-cmake`, `-ninja` and `-curl`. It is frozen: your test must pass under it as it is.

## Interfaces you must honour

**The library.** cpp-httplib **0.70.0**, the version the design pass checked on 2026-12-14:

- `httplib.h` from <https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.70.0/httplib.h> (the file at tag `v0.70.0`, not the newer file on `master`, which carries the same version number). SHA-256 when the design pass fetched it: `afeedaf2711c84793bfd09c9a20abf1b67747163f9b0be72f860e93de8ddba55`.
- `LICENSE` from <https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.70.0/LICENSE> (MIT). SHA-256 then: `4b45cbe16d7b71b89ae6127e26e0d90a029198ca5e958ad8e3d0b8bbed364d8b`.

Download both yourself, check the hashes, and record what you downloaded in `VERSIONS.md`. If a hash differs, stop and report it; do not take another file.

**The CMake target** `httplib`, defined in `third_party/CMakeLists.txt`: an `INTERFACE` library whose include directory, `third_party/httplib`, is `SYSTEM`, so that code includes it as `<httplib.h>`. It is built without TLS and without compression: none of `CPPHTTPLIB_OPENSSL_SUPPORT`, `CPPHTTPLIB_ZLIB_SUPPORT`, `CPPHTTPLIB_BROTLI_SUPPORT` or `CPPHTTPLIB_ZSTD_SUPPORT` is defined, so it brings in no further library. It links the platform's threads (`find_package(Threads)` and `Threads::Threads`), and on Windows also `ws2_32` and the definition `_WIN32_WINNT=0x0A00` (Windows 10), below which the header refuses to build. If the header needs anything else on either platform to compile, link or run, add the least that works and report exactly what and why.

**Where things go.**

- `third_party/httplib/httplib.h` and `third_party/httplib/LICENSE`, unchanged from upstream.
- `relay/CMakeLists.txt`: the relay's directory, for now holding only its tests (`add_subdirectory(tests)`). Everything under `relay/` sets its own warnings, as `client/` does, and links no engine library and includes no engine header.
- `relay/tests/CMakeLists.txt` and `relay/tests/stream_proof.cpp`: the test.
- In the top-level `CMakeLists.txt`, the one line `add_subdirectory(relay)`, after `add_subdirectory(client)`. It is the only line of that file you may add.

## What to build

One C++ program, `relay_stream_proof`, registered with CTest as `relay_stream_proof`, label `relay`, with a timeout of 60 seconds. It links `httplib` and `nlohmann_json` and nothing else. It starts a cpp-httplib server on a thread of its own and talks to it with cpp-httplib's own client from the main thread, all on the local machine, and checks each point below in order. On the first failure it prints what failed, on standard error, and exits with code 1; when every point holds it prints `relay_stream_proof: all checks passed` and exits with code 0.

**The server in the proof** stands for the relay with fixed keys:

- It listens on `127.0.0.1` on a port the operating system chooses (cpp-httplib's way of binding to any free port), and the test reads the port back.
- Its requests are served from a pool of 24 threads (cpp-httplib lets a server set its own task queue), the size the relay will use for eight players with two streams each plus their lines.
- It knows two keys, each a 32-character lower-case hexadecimal string, and for each key a list of messages held in memory, each a line of JSON such as `{"n":1}`, numbered from 1 per key. The test adds messages to a key's list while streams are open; a mutex and a condition variable let waiting streams know.
- `GET /play/<key>/events` answers `200` with `Content-Type: text/event-stream` and streams the key's messages as server-sent events, each `id: <number>`, a newline, `data: <json>`, and a blank line, in order, sending each as soon as it is in the list and then waiting for the next. If the request has a `Last-Event-ID` header holding a number, it starts after that number. When a stream has had nothing to send for the **quiet interval** it sends a comment line, `: keep-alive` and a blank line. The relay's interval will be 15 seconds; in the proof it is 200 milliseconds, so the test is quick.
- `POST /play/<key>/line` takes the request's body as one line of UTF-8 text. An empty body or one longer than 4,000 bytes is answered `400`; otherwise the server records the line exactly as received and answers `202`.
- `GET /play/<key>` answers `200` with a short HTML page (any fixed text with `Content-Type: text/html; charset=utf-8`).
- A path with any other key, and any other path, is answered `404` with an empty body.

**The checks**, each with a timeout of its own so that a hang fails the test instead of waiting for CTest's limit:

1. **Streaming, not buffering.** A client opens key A's stream when its list holds one message and receives event 1 (`id: 1`, `data: {"n":1}`) before the test adds message 2; the test then adds messages 2 and 3, one at a time, and the client receives each before the next is added. This is what shows that the server sends events as they happen rather than when the response ends.
2. **Reconnecting.** A second client opens key A's stream with the header `Last-Event-ID: 2` and receives event 3 first, then event 4 when the test adds it, and never events 1 or 2.
3. **Two streams for one seat.** Two clients hold key A's stream open at once and both receive event 5 when the test adds it.
4. **Lines.** A client posts to key B's line path, in turn: a line of plain ASCII; a line holding Greek and Japanese characters and an emoji, as UTF-8; an empty body; and a body of 4,001 bytes. The first two are answered `202` and recorded byte for byte as sent; the last two are answered `400` and not recorded.
5. **A wrong key.** `GET /play/<another key>`, `GET /play/<another key>/events` and `POST /play/<another key>/line` are each answered `404` with an empty body, and nothing is recorded.
6. **The page.** `GET /play/<key A>` is answered `200` with the page's exact bytes and its content type.
7. **A quiet stream.** A stream with nothing new to send receives the comment line within one second, and keeps receiving events afterwards.
8. **Eight seats, two streams each.** With eight keys, sixteen clients open streams (two per key) and hold them open; then a ninth client posts one line to each of the eight keys while they are open. Every post is answered `202` within two seconds, and after the test adds one message to each key, each of the sixteen streams receives its key's message. This shows that the pool serves sixteen open streams and the lines beside them.
9. **Stopping with streams open.** With at least three streams open, the test stops the server. The server's `listen` returns, and the server's thread can be joined, within two seconds, and every open stream on the clients' side ends within two seconds. Nothing hangs and nothing crashes.

Use cpp-httplib's own documented means for every piece: its server's routes, its chunked content provider and data sink for the stream (with the type `text/event-stream`), its client's `Get` with a content receiver and request headers, its client's `Post`, its bind-to-any-port and listen-after-bind, its task queue, and its `stop`. Where a stream's content provider waits for the next message, it must wake when the server stops, so that checks 8 and 9 cannot hang; a wait with a short timeout that checks whether the sink is still writable and whether the server is stopping is enough. Write the proof plainly: it is also the first example the relay's author will read of how to use the library here.

## Files you may create or change

`third_party/httplib/httplib.h` and `third_party/httplib/LICENSE` (new, from upstream), `third_party/CMakeLists.txt` (the `httplib` target), `third_party/VERSIONS.md` (a section for cpp-httplib 0.70.0, written like the others), everything under `relay/` (new), and the one line `add_subdirectory(relay)` in the top-level `CMakeLists.txt`. Nothing else: not `client/`, not `.github/workflows/build.yml`, and no engine file.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build -L relay --output-on-failure
ctest --test-dir build --output-on-failure
```

Each `ctest` run prints a line that starts `100% tests passed`; the first prints `relay_stream_proof: all checks passed` in its output when run with `--verbose`; and the full run has exactly one more test than before your change (other briefs running at the same time add tests of their own, so count against the `main` you started from). The build prints no warning from any file under `relay/`.

Then push your branch and open a pull request, so that the workflow runs on both platforms. **The brief is done only when the workflow's Windows job has built `relay_stream_proof` and passed it.** If you run Windows yourself as well, in the MSYS2 UCRT64 shell, say so and give the output; the workflow's run is still required.

## Out of scope

- The relay program itself, its keys, its command line, the engine as a child process, the page, and every relay test but this one (BRIEF-S5-06 and S5-08).
- The independence check for `relay/` (BRIEF-S5-06 adds `relay_independent`).
- TLS, compression and any other optional part of cpp-httplib; any library besides cpp-httplib.
- Changing `.github/workflows/build.yml` or any MSYS2 package it installs. If the test cannot pass without such a change, stop and report what change and why.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The SHA-256 of `httplib.h` and `LICENSE` as you downloaded them, and the `VERSIONS.md` section you wrote.
3. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on yourself.
4. The link to the workflow run on your pull request, and the Windows job's output for `relay_stream_proof` (run with `--output-on-failure` or, better, `--verbose`), with how long the test took on each platform.
5. Everything the header needed on each platform beyond what this brief names (definitions, libraries, compiler options), and why; and every warning or note the compiler gave for `httplib.h` itself, even though its directory is `SYSTEM`.
6. Anything in cpp-httplib's behaviour that differed from what this brief expects, on either platform, even if you found a way round it: the relay will rest on it.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
