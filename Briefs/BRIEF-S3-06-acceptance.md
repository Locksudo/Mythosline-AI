Revision: 1

# BRIEF-S3-06: Stage-three acceptance

## Goal

Prove stage three as a whole with the programs as built: the client, without linking to the engine, plays the stage-one scene through `engine serve --scripted`, shows its narration in pieces, and ends on the state digest `engine test` prints; every sample test case that can be served ends on the same digest through the API as through `engine test`; and `engine serve` stays within the hardware budget. All of it runs in CTest with no network. Then write part 3 of the live check, which the project's owner plays by hand against the Anthropic backend through the client, and bring `README.md` up to date.

## Where this brief sits

Phase 4, the last brief of stage three. It starts once BRIEF-S3-02 (the client), S3-03 (the Anthropic stream reader) and S3-05 (`engine serve`) are merged, and so S3-01 and S3-04 too. You change no engine or client code: if something they do stops you, report it.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one and two of its build are finished and merged on `main` (commit f8e7af0 or later). You are working on stage three. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path (`characters/marcus.toml` is `character.marcus`).
- **Token:** the unit of text a model provider counts and charges by.
- **Front-end:** a program outside the engine that shows the game to a player and passes on what the player types.
- **API:** the agreed set of messages through which a front-end runs a session (design section 15). In stage three they are lines of JSON on the engine's standard input and output.
- **Stream:** to pass a model reply's text on piece by piece as the provider produces it, instead of all at once at the end.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the player's lines, the model's canned replies, a seed or a list of dice, and the state expected at the end. `engine test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage three (design section 2, quoted)

> **What is built**
>
> - The front-end API (section 15): `engine serve`, one session per engine process, with JSON messages one per line over standard input and output. A turn is reported as it happens: narration in pieces as it arrives, a discard when a reply whose text was sent is dropped, notices with a fixed kind, a message before a summary call, each applied action with its dice and outcome, and a closing message with the whole narration and the budget state. A provisional, unfiltered feed of state changes stands until stage four.
> - Streaming at the model interface (section 11): the optional text function on `complete`, the scripted backend passing its canned text in pieces, and the Anthropic backend reading the provider's stream of events when it is given a function.
> - Scripted serving (section 13): `engine serve --scripted <test case>`, which plays a session on a test case's canned replies and dice, with no network and no API key.
> - A small text client outside the engine, written in C++ (D-045): a separate program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms. The code that starts a child process is written for each platform and lives in the client, not the engine. It starts `engine serve` as a child process, sends the player's lines, shows the narration as it arrives along with notices and rolls, and prints the final state digest when the session ends.
> - In `tests/acceptance/LIVE_CHECK.md`: the caching step of part 2 passes only when the tokens read from the cache are at least (calls − 1) times the tokens written to it (D-040), and a new part plays a live session through the client.
>
> **Done when**
>
> - the client, without linking to the engine, starts `engine serve` with `--scripted` and the stage-one scene's test case (`scenes/tests/gate_guard.toml`), plays that scene from the test case's player line, shows its narration in pieces as it arrives, and ends on the state digest that `engine test` prints for that file, with no network, on both target platforms;
> - every sample test case that does not continue from its save part way through ends on the same state digest through `engine serve --scripted` as through `engine test`, on both target platforms;
> - tests written as files of message lines in and the lines expected out show, with no network and on both target platforms: narration in pieces and a closing message holding all of it; a refused reply's text withdrawn by a discard while an action applied earlier in the turn stands (D-029); a summarising message before a fold; a notice of every kind; the budget state on every closing message, spent included; an applied action with its dice and outcome; the provisional state feed; and a malformed line answered with an error while the session carries on;
> - the Anthropic backend's stream reader, tested offline against event sequences written from the provider's documentation, builds the same `Response`, token counts included, as the whole-reply reader builds from the same reply;
> - a session played through the client against the Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued through the API (`LIVE_CHECK.md`, run by hand);
> - every earlier test still passes on both target platforms, and `engine serve` stays within the hardware budget in section 3.
>
> **Not in stage three:** several front-ends on one session, a browser attaching directly, HTTP (D-044), cancelling a turn, raising the ceiling of a running session, and any filtering of what a viewer sees (D-014).

The provisional state feed named there (the API's `state` and `change` messages) is unstable: it is unfiltered, showing every value, secrets included, and stage four replaces or filters it (D-014, D-043), so nothing may be built on its shape.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
> - **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.
>
> macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

The hardware budget is 1 virtual CPU and 512 MB of RAM: the engine uses under 100 MB of resident memory with one session loaded and under 50 ms of engine time per turn, not counting the call to the model.

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON) and libcurl (HTTPS, Anthropic backend only). Do not add any other library, including a unit-test framework, a JSON-lines library or a process library. Each dependency stays confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`, included as `<json.hpp>` through the `nlohmann_json` CMake target) | `.cpp` files only, never a header under `include/`; also the client under `client/` (see below) |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

The **client** (`client/`, BRIEF-S3-02) is a separate program outside the engine. It includes no engine header (nothing from `include/engine/` or `src/`) and links no engine library (no CMake target whose name starts with `engine_`, not even `engine_warnings`). It may use the vendored nlohmann/json header through the `nlohmann_json` target, and nothing else from `third_party/`.

### Repository layout and who owns what in stage three

The repository is as stage two left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop), `src/cli` (the `engine` program, built as `build/engine`), `examples/v5_sample` (the sample V5 experience, with eight test cases) and `tests/acceptance`. Public headers are in `include/engine/`. Stage three adds `client/`.

Stage three is built by six briefs. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `include/engine/model.hpp`, `include/engine/scripted_backend.hpp`, `src/model/scripted_backend.cpp`, `tests/model/scripted_backend_test.cpp`; for the change to `complete`'s signature only, the lines named in that brief in `include/engine/anthropic_backend.hpp`, `src/model/anthropic_backend.cpp`, `src/model/anthropic_backend_off.cpp`, `tests/model/anthropic_backend_test.cpp`, `src/session/session.cpp`, `tests/session/context_tests.cpp` and `tests/cli/test_case_tests.cpp`; and part 2 of `tests/acceptance/LIVE_CHECK.md` | BRIEF-S3-01 (streaming at the model seam) |
| `client/**`, and one added line in the top-level `CMakeLists.txt` | BRIEF-S3-02 (the text client) |
| `include/engine/anthropic_backend.hpp`, `src/model/anthropic_*`, `src/model/CMakeLists.txt`, `tests/model/anthropic_*`, `tests/model/CMakeLists.txt` | BRIEF-S3-03 (the Anthropic stream reader) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, and two named places in `src/cli/` (`print_turn` in `console.cpp` and the notices check in `test_runner.cpp`) | BRIEF-S3-04 (the session listener and notice kinds) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S3-05 (`engine serve`) |
| `tests/acceptance/**`, `README.md` | BRIEF-S3-06 (acceptance) |

Files pass from one brief to a later one only once the earlier brief is merged: BRIEF-S3-01's lines in `src/model/`, `src/session/`, `tests/model/`, `tests/session/` and `tests/cli/` pass to S3-03, S3-04 and S3-05; `tests/acceptance/LIVE_CHECK.md` passes from S3-01 to S3-06; the two places in `src/cli/` pass from S3-04 to S3-05. Every public header not named above is frozen, and so are `examples/v5_sample/**` and `.github/workflows/build.yml`: do not change them. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each engine part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS session`); the client's tests carry the label `client`.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 streaming at the model seam, 02 the text client | at once; these two run in parallel |
| 2 | 03 the Anthropic stream reader, 04 the session listener and notice kinds | 01 is merged; these two run in parallel |
| 3 | 05 `engine serve` | 04 is merged (02 and 03 may still be running) |
| 4 | 06 acceptance | 02, 03 and 05 are merged |

Briefs that run at the same time own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux. Token counts are `std::int64_t` wherever they are added up.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable. Engine code starts no thread and no process.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass. At the start of stage three there are 73 tests in a normal build and 74 in one without libcurl.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

No test may reach the network or need an API key. Nothing you do in this brief calls the Anthropic API: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.


## The design you are building

Stage three's "Done when" is quoted above, under "Stage three". This brief proves its first, second and sixth points in CTest, and writes the live check for its fifth; the third point is BRIEF-S3-05's tests and the fourth BRIEF-S3-03's.

From the design's section 12 (determinism and testing), quoted:

> From stage three, the same test case can also be played through the front-end API by `engine serve --scripted` (section 13), and it must end on the same state digest there as under `engine test`. The API is tested with files of message lines sent to `engine serve --scripted` and the lines expected back (section 15); the scripted backend's fixed way of splitting text into pieces keeps those files exact.

From section 13, quoted:

> **Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:
>
> - the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `engine test` applies them;
> - a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
> - `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them;
> - once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), and once an explicit dice list runs out, the session ends with an error.

From section 15, quoted:

> **One session per process.** `engine serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, writes nothing more, and exits with code 0. A failure that stops the session ends it with code 1.

> **Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.

What you build on, as the earlier briefs define it (read their merged code and tests):

- `build/engine-client` (BRIEF-S3-02): `engine-client [--log <file>] <engine> <experience> [<serve argument>...]` runs `<engine> serve <experience> <serve argument>...` as a child process, sends each line of its standard input (blank lines skipped, `/quit` ends) as a `turn` message, and prints to standard output: `Playing <experience> (<scene>).` (or `Continuing …`), the prompt `> `, each `text` piece as it comes, `[<name>: <tag> <dice>; …]` for an action, `[<text>]` for a notice, the narration at `turn_end` only if no piece was shown, an empty line at each `turn_end`, and `State digest: <digest>` last. It passes the engine's standard error through to its own, and exits 0 only if `ready` arrived and the engine exited with 0. `--log <file>` writes each line sent as `> <line>` and each line received as `< <line>`.
- `engine serve` (BRIEF-S3-05): `--scripted <test case>` and `--stats`, which writes `peak memory: <n> MB` and `slowest turn: <ms> ms` to standard error when the session ends. A test case with `resume` is refused before `ready`.
- `tests/acceptance/` today: `CMakeLists.txt` with `acceptance_test(<name> [-D…])`, which runs `<name>.cmake` with `-DENGINE` and `-DSAMPLE`; `run_engine.cmake` (`engine_run`, which removes `ANTHROPIC_API_KEY` and fails on any standard error, and `engine_expect`); `expected_test_output.txt`; `sample_validates`, `broken_reference_reported`, `sample_tests_pass` and `within_budget`; and `LIVE_CHECK.md`, parts 1 and 2 (part 2 as BRIEF-S3-01 left it).

The sample's eight test cases, as `engine test examples/v5_sample` prints them: `rules/tests/check_rolls.toml`, `rules/tests/damage.toml`, `rules/tests/hunger.toml`, `scenes/tests/bad_arguments.toml`, `scenes/tests/gate_guard.toml` (state `bcf28254bd24a009`), `scenes/tests/long_session.toml`, `scenes/tests/session_ceiling.toml` (the only one with `resume`) and `scenes/tests/social_conflict.toml`. `gate_guard.toml` has one turn, player line `I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.`, dice `[7, 2, 9, 6, 4]`, and three replies: `action.check` (normal dice 7, 2, 9 and Hunger dice 6, 4), `engine.set_value` of Marcus's attitude, and the narration `Marcus turns the letter over, studies the seal, and steps aside. "Go on in. Mind the stairs."`, which is reply 3. The sample's experience is `V5 Sample: The Elysium Gate`, its start scene `scene.elysium_gate`, and its ceiling 2000000 tokens.

## What to build

### 1. A helper that gives a test case's player lines (`tests/acceptance/player_lines.cpp`)

A front-end that sends a test case's own player lines plays the same session `engine test` plays, and the lines matter: they count towards the context estimate, so they decide when a fold happens. Rather than copying them by hand, build a small helper, `acceptance_player_lines`, that writes them out:

```
acceptance_player_lines <experience> <test case> <output file>
```

It checks the experience with `check_experience`, finds the test case as `engine serve --scripted` does (the path made relative to the experience's directory with `std::filesystem::relative`, written with `/`, among the documents whose role is `FileRole::TestCase`), reads it with `read_test_case`, and writes each turn's `player` line followed by `\n`, in order, to the output file, opened in binary mode. Exit codes: 0 done; 3 the test case has a turn with `resume`, so it cannot be served (nothing written); 1 anything else wrong (the experience or the test case has problems, the path is not a test case, a player line holds a line feed or a carriage return or is blank once spaces and tabs are trimmed or is `/quit`, all of which the client could not send as it is), with one line on standard error saying which. It is a test helper, not part of the engine or the client: it links `engine_cli` (with `src/cli` on its include path for `cli.hpp` and `test_case.hpp`), the way `tests/cli/` reaches the command-line program's code. The client itself still links nothing of the engine.

### 2. Running the client from CMake (`tests/acceptance/run_client.cmake`)

An include file in the manner of `run_engine.cmake`, with a function that runs the client once: it removes `ANTHROPIC_API_KEY` from the environment (the client passes its environment on to the engine, so no run can reach the network), runs `<client> [--log <file>] <engine> <sample> --scripted <test case> [--stats]` with a given standard input, catches standard output and standard error in files, fails on any carriage return in either, turns `\r\n` into `\n`, and hands back both texts and the exit code. Each script also runs `engine test <sample>` once through `engine_run` and reads the digest of each test case from its `PASS <path> (state <digest>)` lines; those are the digests "that `engine test` prints".

Register the new tests in `tests/acceptance/CMakeLists.txt` with label `acceptance`, passing `-DCLIENT=$<TARGET_FILE:engine-client>`, `-DLINES=$<TARGET_FILE:acceptance_player_lines>` and a scratch directory under the build tree beside `-DENGINE` and `-DSAMPLE`. Change nothing in the four existing tests.

### 3. `client_plays_gate_guard` (stage three's first "Done when")

1. The helper writes `gate_guard.toml`'s player line.
2. The client runs with `--log` and `--scripted <sample>/scenes/tests/gate_guard.toml`, that line on its standard input.
3. It passes if: the exit code is 0; standard error is empty; standard output is exactly `tests/acceptance/expected_client_gate_guard.txt`; and its last line is `State digest: <d>`, where `<d>` is the digest `engine test` printed for `scenes/tests/gate_guard.toml`.
4. And, from the log: the received `text` messages of reply 3 (read with CMake's `string(JSON ...)`) are at least two, and their `text`s joined in order equal the `narration` of the one `turn_end`; and the `turn_end`'s `digest` is `<d>` too.

Write `expected_client_gate_guard.txt` from the client's rules in BRIEF-S3-02 (the `Playing` line, the prompt, the action line `[action.check: normal 7 2 9; hunger 6 4]` on a line of its own, the narration as its pieces made it, the empty line, the last prompt's line ended at the end of input, and the digest line), and check it against what the client prints.

### 4. `serve_digests_match` (the second "Done when")

For each test case `engine test` printed, in its order: run the helper. If it exits with 3, note the test case as skipped. Otherwise run the client with `--scripted <that test case>` and the lines on its standard input. Each run passes if the exit code is 0, standard error is empty, and the last line of standard output is `State digest: <d>` with `<d>` the digest `engine test` printed for that file. Then the test passes only if every run passed, 7 test cases were played, and the skipped list is exactly `scenes/tests/session_ceiling.toml`, so that a test case skipped by mistake cannot pass unseen. Print each test case's result on a line (`played <path> (state <d>)` or `skipped <path>: it continues from its save`), shown with `ctest -V`.

### 5. `serve_within_budget` (the sixth "Done when", for `engine serve`)

Run the client with `--scripted <sample>/scenes/tests/long_session.toml --stats` and that test case's player lines (the longest sample session). It passes if the exit code is 0 and standard error, which carries the engine's, ends in the two stats lines, read as `within_budget.cmake` reads them: peak memory above 0 and under 100 MB, and the slowest turn's whole milliseconds under 50. Print both figures. The figures are the engine's own; the client's memory is not counted. A real machine of 1 virtual CPU and 512 MB is not available to CTest, so this, like `within_budget`, proves the budget on the machine that runs the tests; say so in the script's opening comment.

### 6. Part 3 of the live check (`tests/acceptance/LIVE_CHECK.md`)

In the opening paragraph, add that part 3 is stage three's check, of playing through the client and the front-end API. Then add this part at the end of the file, after part 2, keeping the file's line width and style. Change nothing in parts 1 and 2.

````
## Part 3: stage three

Part 3 proves the stage-three condition "a session played through the client against the
Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued
through the API". It plays the sample through `engine-client`, which starts `engine serve` as a
child process and talks to it in the API's messages; the narration comes from the provider's
stream, a few words at a time. It makes about as many model calls as part 1, charged to the key in
the same way.

### Before you start

- As for part 1: build in Release with the Anthropic backend, check `ctest --test-dir build`
  passes (the build makes `build/engine-client` too), run every command from the repository root,
  and put the key only into the environment variable (part 1's step 1). The client passes its
  environment on to the engine, so the key is never on a command line.
- Part 3 makes the save `/tmp/v5_serve` and the log `/tmp/v5_serve.log` on Linux, and
  `C:/Temp/v5_serve` and `C:/Temp/v5_serve.log` on Windows.

### Steps (Linux, and Windows in the MSYS2 UCRT64 shell)

On Windows, use the "MSYS2 UCRT64" shell and the paths under `C:/Temp` wherever `/tmp/v5_serve`
and `/tmp/v5_serve.log` appear.

1. **Play a new session through the client.**

   ```
   rm -rf /tmp/v5_serve
   ./build/engine-client --log /tmp/v5_serve.log ./build/engine examples/v5_sample --save /tmp/v5_serve
   ```

   It prints `Playing V5 Sample: The Elysium Gate (scene.elysium_gate).` and the prompt `> `. Play
   the three turns of part 1's step 2. Watch each reply: the narration must appear a few words at a
   time while the model writes it, not all at once at the end. A check shows as a line such as
   `[action.check: normal 7 2 9; hunger 6 4]`, with the dice drawn; any other line in
   `[brackets]` is a notice from the engine. Each turn ends with an empty line and the prompt. Type
   `/quit`. The last line is `State digest: ` and 16 hexadecimal digits; note it. The client ends
   with exit code 0 (`echo $?`).

2. **Look at the messages.** The log holds every line the client sent, after `> `, and every
   line it received, after `< `.

   ```
   grep -c '^< {"type":"text"' /tmp/v5_serve.log
   grep -c '^< {"type":"turn_end"' /tmp/v5_serve.log
   head -n 1 /tmp/v5_serve.log
   grep '^< {"type":"turn_end"' /tmp/v5_serve.log | tail -n 1
   ```

   The second count is 3, and the first is many times larger: each turn's narration arrived in
   many `text` messages. The first line is `ready`, with `"continued":false` and
   `"budget":{"used":0,"ceiling":2000000,"spent":false}`. In the last `turn_end`, `digest` is the
   digest the client printed, and `used` is above 0.

3. **Continue it.** Run step 1's client command again, on the same save (the log starts afresh).
   It prints `Continuing V5 Sample: The Elysium Gate (scene.elysium_gate).` Play one more turn
   that leans on what came before, such as `Do you remember what I told you about my letter?`:
   the reply should follow on from the earlier turns. On Linux, end with the end of input this
   time: press **Ctrl+D** at an empty prompt. On Windows, type `/quit` (step 5 tries the end of
   input in a console). The client prints the digest and ends with exit code 0. In the new log,
   `ready` has `"continued":true`, and its `used` is the `used` of step 1's last `turn_end`.

4. **The ceiling through the API.** Continue the same save with a ceiling of 1 token:

   ```
   ./build/engine-client ./build/engine examples/v5_sample --save /tmp/v5_serve --session-tokens 1
   ```

   It prints the `Continuing` line. Type a turn, such as `I wait for him to answer.`. It ends at
   once with `[The session's model budget is spent: the Storyteller cannot be called again until
   the budget is raised.]` and no narration, and no model call is made. Type `/quit`.

### Windows only: a real Windows console

5. In `cmd.exe`, from the repository root, with `PATH` and the key set as in part 1's step 6:

   ```
   build\engine-client.exe build/engine.exe examples/v5_sample --save C:/Temp/v5_serve_console
   ```

   (Delete `C:\Temp\v5_serve_console` first if it is left from an earlier check.) Type
   `I order a café au lait from the doorman.` It must not come back as
   `[The engine refused a line: ...]`; the narration appears a few words at a time here too, and
   if it repeats the word, it shows as `café`. At an empty prompt press **Ctrl+Z**, then
   **Enter**: the client prints the digest and ends, and `echo %ERRORLEVEL%` prints `0`.

Afterwards close the shells (or `unset ANTHROPIC_API_KEY`, `set ANTHROPIC_API_KEY=`) and delete
the saves and the log.

### What to report

For each platform, and say which: a short transcript of steps 1, 3 and 4 (what you typed, the
client's lines and the gist of the narration); whether the narration visibly arrived a few words
at a time; step 2's two counts, and whether the last `turn_end`'s digest was the client's; whether
step 3's `ready` said `"continued":true` with step 1's `used`; and on Windows the results of step
5. Leave the key out.
````

Check every line of it against the programs as built (the client's lines, the sample's figures) before you commit it; if one is wrong, correct it and say so in your report.

### 7. `README.md`

Bring the README up to date for stage three, in its own plain style:

- The opening paragraph says front-ends attach to the engine later; say instead that a front-end runs a session through `engine serve` (design section 15), and that a small text client is included.
- `Briefs/` holds the briefs of every stage, not only stage one's.
- Add a short section, "Playing through the API", that shows `engine serve` with `--save` and with `--scripted`, and `engine-client` (its command line, that it is a separate program that includes no engine header and links no engine library, and that it is built with everything else at `build/engine-client`), with one example command for each, and a sentence saying that the `state` and `change` messages are provisional, unfiltered and unstable: they show every value, secrets included, and stage four replaces or filters them, so a front-end must not rely on their shape.
- Mention `tests/acceptance/LIVE_CHECK.md` part 3 where the README mentions live checks, if it does.

## Tests

The three new acceptance tests above (`client_plays_gate_guard`, `serve_digests_match`, `serve_within_budget`), label `acceptance`, each passing on both platforms with the same expected files. No test reaches the network or sets an API key.

## Files you may create or change

Everything under `tests/acceptance/`, and `README.md`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L acceptance -V
ctest --test-dir build --output-on-failure
```

Both builds print a line that starts `100% tests passed`. The `-L acceptance` run passes seven tests: the four from before and the three new ones, and its output shows `serve_digests_match`'s seven `played` lines and one `skipped` line, and `serve_within_budget`'s two figures. The full run passes every test of stage three.

## Out of scope

- Any change to the engine, the client, the sample or the earlier parts of `LIVE_CHECK.md`.
- Running the live check, which needs an API key (the project's owner does it by hand).
- A real 1 vCPU, 512 MB machine; the budget is shown on the machines that run the tests, as stage two showed it.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. `expected_client_gate_guard.txt`, and the figures `serve_within_budget` printed on each platform.
4. Every line of part 3 of `LIVE_CHECK.md` that you corrected against the programs, with why.
5. Anything in the engine or the client that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
