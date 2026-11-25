Revision: 1

# BRIEF-S3-05: `engine serve`

## Goal

Add the fourth subcommand, `engine serve`, which runs one session for a front-end through the API of the design's section 15: JSON messages, one per line, read from standard input and written to standard output. A live session runs against the Anthropic backend with the same options as `play`; with `--scripted <test case>` the session runs on a test case's dice and canned replies, with no network and no API key, so that the API can be tested exactly. `serve` turns the session listener of BRIEF-S3-04 into messages; it changes nothing in the session.

## Where this brief sits

Phase 3 of stage three. It starts once BRIEF-S3-04 (the session listener and notice kinds) is merged; BRIEF-S3-02 (the client) and BRIEF-S3-03 (the Anthropic stream reader) may still be running, and touch none of your files. BRIEF-S3-06 (acceptance) runs the client against what you build, and needs the command line, the messages and `--stats` exactly as written here.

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

From the design's section 13 (validator and command-line tooling), quoted:

> One command-line program carries all tooling. (It is written `engine` below; its real name is not yet chosen.) It has four subcommands, the fourth from stage three:
>
> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares.
> - **`test <experience>`** runs every test case (section 12) and reports which passed.
> - **`play <experience>`** is the stage-one text console: one player, typing at a terminal.
> - **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`). With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042).
>
> **Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:
>
> - the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `engine test` applies them;
> - a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
> - `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them;
> - once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), and once an explicit dice list runs out, the session ends with an error.

From section 12 (determinism and testing), quoted:

> Streaming (section 11) does not touch determinism. The pieces are for showing; everything the engine decides is taken from the whole reply, so a session ends in the same state whether or not its text was streamed, and however the pieces were split.

> From stage three, the same test case can also be played through the front-end API by `engine serve --scripted` (section 13), and it must end on the same state digest there as under `engine test`. The API is tested with files of message lines sent to `engine serve --scripted` and the lines expected back (section 15); the scripted backend's fixed way of splitting text into pieces keeps those files exact.

Section 15 (the front-end API), quoted whole:

> A front-end shows the game to a player and passes on what the player types; it is outside the engine (R-1). The **API** (application programming interface) is the agreed set of messages through which a front-end runs a session. Stage three's API needs no network code and no new dependency.
>
> **Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).
>
> - Messages are UTF-8. The engine ends every line with a line feed alone, on both platforms (on Windows it writes its standard output in binary mode, so that no carriage return is added), and it accepts a carriage return before the line feed in what it reads.
> - Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it.
> - The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
> - Standard output carries messages and nothing else. Standard error carries text for people only, the problems that stop a session from starting; a front-end may show it or discard it.
> - The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends. A turn cannot be cancelled.
> - The messages do not depend on the transport, so a later transport such as HTTP (D-044, stage 4) can carry the same messages unchanged.
>
> **One session per process.** `engine serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, writes nothing more, and exits with code 0. A failure that stops the session ends it with code 1.
>
> **Messages from the front-end.** There is one.
>
> | Type | Fields | Meaning |
> |---|---|---|
> | `turn` | `text` | The player's line; the engine plays one turn with it |
>
> A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed is answered with an `error` of kind `bad_message`, and the session carries on.
>
> **Messages from the engine.**
>
> | Type | When | Fields |
> |---|---|---|
> | `ready` | once, when the session is ready to play | `protocol` (the version of this message set, now 1), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `budget`, `digest` |
> | `state` | once, straight after `ready`; provisional | `entities`: every value of every entity, by entity ID and value name |
> | `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
> | `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
> | `discard` | when a reply whose text was sent is dropped | `reply` |
> | `action` | when a call to an action is applied | `name`, `args`, `result`, `rolls` |
> | `change` | after each operation applied to the store; provisional | `entity`, `value`, `to` (the value's contents after the operation) |
> | `notice` | when the engine has something to tell the player | `kind`, `text` |
> | `turn_end` | once, when the turn is over | `narration`, `budget`, `digest` |
> | `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text` |
>
> The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. `digest` is the **state digest** that `engine test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end; changes to the provisional feed do not count.
>
> **How a turn reads on the wire.**
>
> - The engine sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. The front-end then sends the next `turn`.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes first, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. A front-end that showed the pieces as they arrived can replace them with it.
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the player sees nothing of it.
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
> **The provisional state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. The feed is **provisional** (D-043): it is unfiltered, meant for seeing the state in solo play, and stands only until stage four, when D-014 decides who may see what and replaces or filters it. It shows everything, including values the Storyteller keeps from the player, such as a non-player character's attitude to the player's character or the facts a character knows. A front-end must treat it as unstable: its shape may change at stage four without `protocol` changing.
>
> **Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.
>
> **An example.** The stage-one scene played with `engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml` (illustrative only: → is from the front-end, ← from the engine, and "…" marks what is left out). The test case's three canned replies are a check, a direct write and the narration, so the narration is reply 3; its replies report no tokens, so `used` stays 0.
>
> ```
> ← {"type":"ready","protocol":1,"experience":"V5 Sample: The Elysium Gate","scene":"scene.elysium_gate","continued":false,"budget":{"used":0,"ceiling":null,"spent":false},"digest":"…"}
> ← {"type":"state","entities":{"character.marcus":{"attitude":0,"hunger":1,…},"character.player":{"hunger":2,…},…}}
> → {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"action","name":"action.check","args":{"character":"character.player","pool":["attribute.charisma","skill.persuasion"],"difficulty":2},"result":{"successes":3,"difficulty":2,"passed":true,"normal":[7,2,9],"hunger":[6,4]},"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
> ← {"type":"change","entity":"character.marcus","value":"attitude","to":1}
> ← {"type":"text","reply":3,"text":"Marcus "}
> ← {"type":"text","reply":3,"text":"turns "}
> ← …
> ← {"type":"turn_end","narration":"Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\"","budget":{"used":0,"ceiling":null,"spent":false},"digest":"bcf28254bd24a009"}
> ```
>
> A reply refused part-way, and a turn stopped by the ceiling, read like this:
>
> ```
> ← {"type":"text","reply":1,"text":"You "}
> ← {"type":"discard","reply":1}
> ← {"type":"notice","kind":"refused","text":"The Storyteller could not continue this turn."}
> ← {"type":"turn_end","narration":"","budget":{"used":41250,"ceiling":null,"spent":false},"digest":"…"}
>
> ← {"type":"notice","kind":"budget_spent","text":"The session's model budget is spent: the Storyteller cannot be called again until the budget is raised."}
> ← {"type":"turn_end","narration":"","budget":{"used":70412,"ceiling":70000,"spent":true},"digest":"…"}
> ```
>
> **Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).
>
> **What the API does not do yet.** It serves one front-end per engine process, so a web page needs a small bridge program outside the engine, and several players on one session is a stage-four question (D-014, D-015, D-044). It cannot cancel a turn, raise the ceiling of a running session, or filter what each viewer sees.
>
> **V5 check.** A V5 check reaches the front-end as one `action` message. Its `rolls` hold the normal dice and the Hunger dice as two rolls with different tags, and its `result` holds whatever the sample ruleset's script returned, such as `"messy": true` when a critical has a ten on a Hunger die, or `"bestial": true` when a failed check has a Hunger die showing 1. Damage of two kinds is two values on the character, so `action.damage` is followed by a `change` to `health_superficial` and, once the tracker has no empty box left, to `health_aggravated`; Hunger rising after `action.rouse` is a `change` to `hunger`; a social conflict is an `action.contest` with its rolls and result, followed by `change` messages for the Willpower damage it marked. The engine names none of these: the tags, the result's fields and the value names all come from the ruleset. A secret, such as a fact only one character knows, is sent to the front-end like any other value in the provisional feed, which is why D-014 must replace or filter it.
>
> **Opposite check.** A d20 attack reaches the front-end through the same messages: one `action` whose `rolls` hold a single roll with `"sides": 20`, a `result` such as `{"hit": true, "total": 22}` returned by that ruleset's script, and a `change` to the target's `hit_points`. The notice kinds and the budget object are matters of the engine, the same for every ruleset. Nothing in the message set is specific to V5, so a quite different system uses it through data alone.

Recorded in the decision log and binding here: D-013 (JSON lines over standard input and output; its notes add: "A `Session` holds plain pointers to its `Game` and its model backend, so a process serving the API must keep both alive for the session's whole life, and a session makes one model call at a time with no way to cancel it"); D-042 (`--scripted`); D-043 (typed messages, and the provisional, unfiltered state feed until stage four).

**The provisional state feed.** The `state` message and the `change` messages are unfiltered and unstable: they show every value, secrets included, and stand only until stage four, when D-014 replaces or filters them. Mark both in the code with a comment that says so and names D-043, and do not build anything else on them.

## What is there now

After BRIEF-S3-04, `include/engine/session.hpp` has `NoticeKind`, `Notice`, `AppliedAction`, `TurnListener`, `Session::play_turn(const std::string&, const TurnListener& = {})` and `Session::ceiling()`; `TurnResult::notices` is a `std::vector<Notice>`. Read the header before you start: your listener must use it exactly as it is.

`src/cli/` holds the command-line program: `main.cpp` (the arguments, `--help`, usage errors), `cli.hpp` (what `main.cpp` and the tests reach: `Output`, `Input`, `StdOutput`, `StreamInput`, `StdInput`, `CheckedExperience`, `check_experience`, `PlayOptions`, `run_play`, `play_session`), `console.cpp` (`play`), `test_runner.cpp` and `test_case.cpp`/`test_case.hpp` (`engine test`, `read_test_case`, `TestCase`, `run_test_case`), `validate.cpp`, `stats.cpp` and `platform.hpp` (peak memory, console and binary-mode handling). Key facts:

- `play` checks the experience (problems to standard output, exit 1), then reads `ANTHROPIC_API_KEY` (`ANTHROPIC_API_KEY is not set`, exit 1), then checks `AnthropicBackend::available()` (`this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)`, exit 1), then continues the save if `<save>/header.json` exists, else starts a new session saved there with `--seed` or a random seed.
- `StdOutput` puts its stream in binary mode when it is not a console, so `\n` is written alone on Windows; `StdInput` reads a Windows console through `ReadConsoleW` and anything else as bytes, and drops a `\r` before each line feed.
- `run_test_case` builds a session from a test case: `Dice::seeded(seed)` or `Dice::from_list(dice)`, the options from the test case's `start`, `context_tokens` and `session_tokens`, no save unless a turn has `resume`; each turn pushes its `summary` reply first, then its `model` replies.
- `engine test --stats` prints `peak memory: <n> MB` and `slowest turn: <ms> ms` (one decimal), with `platform::peak_memory_mb()` and a `milliseconds` helper in `test_runner.cpp`.
- The tests in `tests/cli/` run the built engine through `run_engine.cmake` (`cli_test(<name> <exit> ARGS … [STDOUT] [STDERR] [STDIN] [ABSENT] [API_KEY] [STATS])`), comparing output with files in `tests/cli/expected/` after turning `\r\n` into `\n`, and failing on any carriage return in the raw output. `.gitattributes` checks every file out with `\n` line endings, so a test of `\r\n` input must build that input in C++, not keep it in a file.

## Interfaces you must honour

### The command line

```
engine serve <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] [--session-tokens <n>] [--stats]
engine serve <experience> --scripted <test case> [--stats]
```

- `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` mean what they mean for `play`, and are read and checked by the same code, with the same usage errors. `--save` is required unless `--scripted` is given (the design says "a new session, or the session saved in `--save <directory>`, continued", as for `play`, which requires it).
- `--scripted <test case>`: a path to a test case of the experience, relative to the current directory like any path on the command line.
- `--stats`: when the session ends, write `peak memory: <n> MB` and `slowest turn: <ms> ms` to standard error, in the form `engine test --stats` prints them. This option is this brief's addition, so that the acceptance tests can show that `serve` stays within the hardware budget (design section 2, stage three's "Done when"); standard output carries messages only, so the figures go to standard error, which carries text for people.

Usage errors, each one line on standard error in the existing form `engine: <reason>; usage: <usage>`, exit code 2, nothing on standard output:

| Case | Reason |
|---|---|
| neither `--save` nor `--scripted` | `serve needs '--save <directory>' or '--scripted <test case>'` |
| `--scripted` with any of the five options | `'--scripted' cannot be given with '<option>'`, naming the first of them in the order `--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens` |
| `--scripted ""` | `'--scripted' needs a test case` |
| any option twice, no value, unknown, a second `<experience>`, and the five options' own checks | as for `play` |

The `<usage>` for `serve` is `engine serve <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] [--session-tokens <n>] [--stats], or engine serve <experience> --scripted <test case> [--stats]`. The usage for no subcommand or an unknown one becomes `engine validate|test|play|serve <experience> [options], or engine --help`, so `tests/cli/expected/usage_no_arguments.txt` and `usage_subcommand.txt` change with it.

`engine --help` prints exactly this (and `tests/cli/expected/help.txt` becomes it):

```
usage: engine validate <experience> [--only <directory>]
       engine test <experience> [--only <directory>] [--stats]
       engine play <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] [--session-tokens <n>]
       engine serve <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] [--session-tokens <n>] [--stats]
       engine serve <experience> --scripted <test case> [--stats]
       engine --help

validate  check an experience without running it; each problem is printed as
          file:line:column: message, then a count
test      run the experience's test cases (any .toml under a directory named tests)
          with fixed dice and canned model replies, without a network
play      play the experience at this console against the Anthropic backend, with
          the API key in ANTHROPIC_API_KEY; type /quit to stop
serve     run one session for a front-end, which sends and receives JSON messages, one
          per line, on standard input and output; against the Anthropic backend, or with
          --scripted on a test case's dice and canned replies, without a network

--only <directory>    validate: report only the problems in files under this directory
                      of the experience; test: run only the test cases under it
--stats               test: after the summary, print the peak memory and the slowest turn;
                      serve: write them to standard error when the session ends
--save <directory>    where the session is saved; a save already there is continued
--seed <n>            the dice seed of a new session (default: a random one)
--model <id>          the Anthropic model (default: claude-opus-5-5)
--context-tokens <n>  the context budget per model call, in tokens (default: the experience's, else 60000)
--session-tokens <n>  the most tokens a session may use (default: the experience's, else no limit)
--scripted <test case>
                      serve: play the session on this test case's dice and canned replies

Exit codes: 0 no problems, 1 problems, a failed test or a failed session, 2 a usage error.
```

The model's ID and the default context budget come from the code, as today. Update the comment at the top of `main.cpp` to list `serve`.

### Starting the session

Standard output carries messages only, from the first byte. Every failure to start writes to standard error the problems, if there are any, each as `format_problem` prints it, and then one line with the reason; sends one `{"type":"error","kind":"failed","text":"<reason>"}`; and exits with code 1 without sending `ready`. The checks, in order:

| Mode | Check | Reason |
|---|---|---|
| both | the experience is not a readable directory (`check_experience` throws) | the exception's message |
| both | `check_experience` finds problems (not runnable) | `the experience has problems` |
| scripted | the path given, made relative to the experience's directory with `std::filesystem::relative` and written with `/`, is not the path of one of the experience's documents whose role is `FileRole::TestCase` | `'<path as given>' is not a test case of the experience` |
| scripted | `read_test_case` appends problems (written sorted, as `engine test` prints them) | `the test case has problems` |
| scripted | a turn of the test case has `resume` | `serve cannot play a test case that continues from its save part way through` |
| live | `ANTHROPIC_API_KEY` is unset or empty | `ANTHROPIC_API_KEY is not set` |
| live | `AnthropicBackend::available()` is false | `this build has no Anthropic backend (it was built with ENGINE_ANTHROPIC=OFF)` |
| both | making the session throws (a save that cannot be read or created, above all) | the exception's message |

A live session is continued when `<save>/header.json` exists and is otherwise new, exactly as in `play`, with `play`'s options, its random seed when `--seed` is not given, and the Anthropic backend made as `run_play` makes it (the key and `--model`). A scripted session is made as `run_test_case` makes it for a test case with no `resume`: the test case's start scene, its seed or dice list, its two budget numbers, and no save. Then every canned reply is pushed onto the scripted backend before the first turn, turn by turn in file order, each turn's `summary` reply (if any) before its `model` replies, which is the order `engine test` hands them over. The test case's player lines, `[expect]`, `results`, `notices`, `folded` and `context_at_most` are not used.

`run_serve` catches every exception itself: `main.cpp`'s catch-all writes to standard output, which would break the message stream.

### Messages

Every message is one JSON object written on one line, followed by `\n`, and flushed at once. Write them with nlohmann's `ordered_json`, with the fields in the order of the design's tables and below, compact (no spaces), with non-ASCII text written as UTF-8 (not `\u` escapes) and the `replace` error handler, so that ill-formed UTF-8 can never stop a message (the engine's text is valid UTF-8 already). A JSON string escapes any line feed in the text, so a message never spans two lines.

| Message | Fields, in order |
|---|---|
| `ready` | `type`, `protocol` (1), `experience` (`Game::name`), `scene` (`Session::scene()`), `continued`, `budget`, `digest` |
| `state` | `type`, `entities`: an object holding, for each entity ID in the store's order, an object of its values by name in the store's order |
| `summarising` | `type`, `turns` |
| `text` | `type`, `reply`, `text` |
| `discard` | `type`, `reply` |
| `action` | `type`, `name`, `args` (the call's `args_json` parsed, keeping the model's order of keys), `result` (`result_json` parsed; `null` when it is `"null"`), `rolls` (an array of `{"sides":…,"tag":…,"dice":[…]}`, in order) |
| `change` | `type`, `entity`, `value`, `to` |
| `notice` | `type`, `kind`, `text` |
| `turn_end` | `type`, `narration`, `budget`, `digest` |
| `error` | `type`, `kind` (`bad_message` or `failed`), `text` |

`budget` is `{"used":…,"ceiling":…,"spent":…}`: `used` is `Session::tokens_used()`, `ceiling` is `Session::ceiling()` or `null`, and `spent` is true when there is a ceiling and `used` is at least it. `digest` is `Store::digest()`. A value (in `state` and `to`) is written as plain JSON: an integer as a number, a boolean as `true` or `false`, text as a string, a reference as a string holding its ID, and a list as an array of its elements written the same way.

Notice kinds on the wire: `Refused` is `refused`, `CutShort` is `cut_short`, `ModelUnreachable` is `model_unreachable`, `TooManyRejected` is `too_many_rejected`, `TooManyCalls` is `too_many_calls`, `SummaryFailed` is `summary_failed`, and `BudgetSpent` is `budget_spent`. The names live in `serve`, in one function with a `switch` over every kind.

### The session loop

After `ready` and `state`, read standard input line by line (with `StdInput`, which drops a carriage return before the line feed). For each line:

1. Parse it as JSON. Refuse it with `{"type":"error","kind":"bad_message","text":"<reason>"}`, and go on to the next line, if:
   - it is not JSON or not a JSON object: `the line is not a JSON object` (an empty line included; nlohmann/json also rejects ill-formed UTF-8 here);
   - it has no `type` that is a string: `the message has no type`;
   - its `type` is not `turn`: `unknown message type '<type>'`;
   - its `text` is missing or not a string: `a turn needs 'text', a string`;
   - its `text` is empty once spaces and tabs are trimmed from both ends: `a turn's text is empty`.

   Fields the engine does not know are ignored.
2. Play the turn with `text` exactly as sent (not trimmed, as `play` passes the line), passing a `TurnListener` whose members each write their message at once: `on_summarising` a `summarising`, `on_text` a `text`, `on_discard` a `discard`, `on_action` an `action`, `on_operation` a `change` (`entity` and `value` from the operation, `to` from the value after it), and `on_notice` a `notice`. Then write `turn_end` with the turn's narration.
3. If `play_turn` throws `std::invalid_argument` (text that is not valid UTF-8, which the JSON reader should already have refused), answer with a `bad_message` holding the exception's message, and go on. If it throws anything else (a `DiceError` when the test case's dice list runs out, a `SaveError` when the save cannot be written), write `{"type":"error","kind":"failed","text":"<message>"}` and end with exit code 1.

When standard input ends, exit with code 0 and write no more messages. A turn is played to its end before the next line is read; nothing cancels it.

With `--stats`, once `ready` has been sent, the two stats lines are the last thing written to standard error, whether the session ends with code 0 or 1. The slowest turn is the longest time from a `turn` line's being read to its `turn_end` (or failure) having been written, measured with `std::chrono::steady_clock`, as the command-line program may read the clock.

### The code

Put `serve` in a new `src/cli/serve.cpp`, added to `engine_cli`. In `cli.hpp`, add:

```cpp
struct ServeOptions {
    PlayOptions play;                  // the experience, and for a live session its save and options
    std::filesystem::path scripted;    // --scripted: the test case; empty for a live session
    std::string scripted_text;         // the test case as given, for messages
    bool stats = false;                // --stats
};

// engine serve: starts the session (live against the Anthropic backend, or scripted on a test
// case), then runs serve_session. Messages go to `out`; text for people (problems, the reason a
// session could not start, --stats) to `err`. Never throws. Returns the exit code.
int run_serve(const ServeOptions& opts, Input& in, Output& out, Output& err);

// The message loop once the session is made: sends ready and state, then plays a turn for each
// turn message, until the input ends (returns 0) or the session fails (returns 1). If `slowest`
// is not null, raises it to the longest turn. Tests run it with the scripted backend.
int serve_session(const Game& game, Session& session, bool continued, Input& in, Output& out,
                  std::chrono::steady_clock::duration* slowest = nullptr);
```

(with the includes these need). Keep the game, the backend and the session in `run_serve`'s scope so that the game and the backend outlive the session (D-013). The `milliseconds` helper and the stats lines may move to a private header or a shared function so that `test` and `serve` print them the same way. `main.cpp` builds `ServeOptions` and calls `run_serve` with `StdInput`, standard output and standard error.

## Tests

All in `tests/cli/` (label `cli`); no test reaches the network or sets an API key in a build with the Anthropic backend.

**A fixture.** Add `tests/cli/fixtures/serve`, an experience made for these tests (copy what you need from `fixtures/good` and `fixtures/budget`): a scene, a character with integer, boolean, text, reference and list values, an action that rolls dice (so that `rolls` has two tags) and returns a result, an action that changes the same value twice, and test cases, one per case below: under `scenes/tests/` those that pass under `engine test`, and under `failing/tests/` the one that cannot (`dice_run_out`). Add `cli_test(serve_fixture_tests 0 ARGS test fixtures/serve --only scenes STDOUT serve_fixture_tests.txt)`, and make sure that the digest of each test case there is the digest on the last `turn_end` of its served run below.

**Message files.** Each served run is a `cli_test` with `ARGS serve fixtures/serve --scripted fixtures/serve/<dir>/tests/<case>.toml`, `STDIN serve_<case>.jsonl` (in `tests/cli/input/`: one `turn` per line, the test case's player lines, plus any extra lines the case needs) and `STDOUT serve_<case>.jsonl` (in `tests/cli/expected/`: every line the engine writes), so that the tests are exact files of message lines in and out, as the design asks. Write the expected files by hand from the rules above and check them against what the program writes; they are the API's contract. A served run may send more turns than its test case has: `engine test` fails a turn that asks for more replies than the test case gives, but a served session just finds none left. The cases:

| Case | What it shows |
|---|---|
| `pieces` | `ready` (not continued, the budget with its ceiling or `null`, the digest) and `state` for every kind of value; a turn of two replies whose `text` pieces are numbered 1 and 2 and split after each space; `turn_end` with the whole narration, a blank line between the replies |
| `action` | an applied action: one `action` with its `args`, `result` and two `rolls` with different tags, then one `change` per operation (two for the value changed twice, each with its value after); a direct `engine.set_value`, which gives only a `change`; a call to an unknown action and one with bad arguments, which send nothing |
| `refused` | an action applied and its `change`, then a refused reply with text: its pieces, a `discard` of that reply, the `refused` notice, and a `turn_end` whose narration leaves the refused text out, with the action's change still in the state (D-029) |
| `fold` | a turn that folds: `summarising` with the number of turns before anything else of the turn; a later fold whose summary reply is refused: `summarising`, then the `summary_failed` notice |
| `notices` | the kinds not shown elsewhere, one turn each: `cut_short` (its text kept), `too_many_rejected` (more rejected calls than the retry limit), `too_many_calls` (eight paused replies), and `model_unreachable` (one more turn line than the test case has turns, whose call finds no canned reply left) |
| `ceiling` | token counts that reach a small `session_tokens`: `used` and `ceiling` on every `turn_end`, then the `budget_spent` notice and `"spent":true`, then one more turn sent anyway, answered with the notice and a `turn_end`, and no model call |
| `bad_lines` | each line in step 1 refused with its `bad_message` (not JSON, a JSON array, no type, a type that is not a string, an unknown type, no text, text that is a number, text of spaces only), a turn with an unknown extra field played normally, and the session carrying on to its end |
| `dice_run_out` | a test case whose dice list runs out in the second turn: the first turn's messages, then `{"type":"error","kind":"failed",…}` with the `DiceError`'s message, and exit code 1 |

Between them these cover the design's list: narration in pieces and a closing message holding all of it, a refused reply withdrawn while an earlier action stands, a summarising message before a fold, a notice of every kind, the budget on every closing message (spent included), an applied action with its dice and outcome, the provisional state feed, and a malformed line answered while the session carries on.

**Start failures and usage**, each with `STDOUT` and `STDERR` files:

- `serve_broken_ref`: `serve fixtures/broken_ref --save <tmp>`: the problem line and `the experience has problems` on standard error, the `failed` error on standard output, exit 1, and no save made (`ABSENT`).
- `serve_no_key`: `serve fixtures/good --save <tmp>` with no key: `ANTHROPIC_API_KEY is not set`; no save made.
- `serve_no_backend`, in a build without libcurl only, as `play_no_backend` is: a key, and the no-backend reason.
- `serve_not_a_test_case`: `serve fixtures/good --scripted fixtures/good/scenes/gate.toml` (a scene, not a test case); and `serve_outside`: `serve fixtures/good --scripted fixtures/budget/scenes/tests/fold.toml` (a test case of another experience).
- `serve_test_case_problems`: `serve fixtures/budget --scripted fixtures/budget/problems/tests/types.toml`.
- `serve_resume`: `serve fixtures/budget --scripted fixtures/budget/scenes/tests/resume.toml`.
- the usage errors in the table above, one test each (except `--scripted ""`: `run_engine.cmake` cannot pass an empty argument, as it cannot for `play`'s `--save ""`), and `help`, `usage_no_arguments` and `usage_subcommand` with their new files.

**`--stats`.** `serve_stats`: the `pieces` case with `--stats`: standard output as `serve_pieces.jsonl`, and standard error ending in the two stats lines. Add a `STATS_STDERR` option to `cli_test` and `run_engine.cmake` for this, checked by the lines' form as `STATS` checks standard output's.

**A unit test** `tests/cli/serve_tests.cpp` (CTest name `cli_serve`, linking `engine_cli`, with `src/cli` on its include path), calling `serve_session` with the scripted backend, a `StreamInput` over a string, and an `Output` that records each write and each flush:

- every message is followed by a flush before the next is written, and each is exactly one line;
- input lines ending in `\r\n` are read as if they ended in `\n`;
- a narration holding a blank line, and text holding a quote, a backslash and a tab, come out escaped on one line; `é` and an emoji come out as UTF-8, not `\u` escapes;
- a canned reply whose text is not valid UTF-8 gives `text` pieces and a narration with U+FFFD in its place;
- a live-style session saved in a directory: `ready` with `"continued":false`, and the same session continued from its save: `"continued":true` with `used` carried over;
- an experience whose `session_tokens` is set gives that `ceiling`; none gives `null`.

## Files you may create or change

Everything under `src/cli/` and `tests/cli/`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine --help
./build/engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml < player.jsonl
```

where `player.jsonl` holds the one line `{"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}`. Both builds print a line that starts `100% tests passed`; the full run passes every earlier test and the new ones. The last command prints `ready`, `state`, the turn's messages and a `turn_end` whose digest is `bcf28254bd24a009`, the digest `engine test examples/v5_sample` prints for `scenes/tests/gate_guard.toml`, and exits with code 0. Its `ready` shows `"ceiling":2000000`, the sample's own ceiling, where the design's illustrative example shows `null`.

## Out of scope

- Any change to the session, the model backends or the test-case format.
- The client (BRIEF-S3-02) and the acceptance tests through it (BRIEF-S3-06).
- HTTP and several front-ends (D-044, stage four), cancelling a turn, raising a running session's ceiling, and any filtering of the state feed (D-014).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The new `help.txt`, and the expected `pieces` and `refused` message files.
4. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
