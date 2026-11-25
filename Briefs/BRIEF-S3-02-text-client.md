Revision: 1

# BRIEF-S3-02: The text client

## Goal

Write a small text client, `engine-client`, as a separate C++ program in its own directory, `client/`, that includes no engine header and links no engine library. It starts `engine serve` as a child process, talks to it in the front-end API's JSON lines, sends the player's lines, shows the narration as it arrives along with notices and rolls, and prints the final state digest when the session ends. The code that starts a child process is written for each platform and lives in the client, not the engine. Test it, on both platforms, against a small stand-in engine that you also write, so that this brief needs nothing else built in stage three; BRIEF-S3-06 later runs it against the real `engine serve`.

## Where this brief sits

Phase 1 of stage three, in parallel with BRIEF-S3-01, which touches none of your files. `engine serve` itself is written by BRIEF-S3-05, later; you build against the message set the design fixes (quoted below), not against the engine's code. BRIEF-S3-06 (acceptance) uses your program, its output and its `--log` file, as this brief defines them, so keep to them exactly.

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

From the decision log (D-045): "The stage-three client is written in C++, as a separate program that includes no engine header and links no engine library", because then there is one toolchain, and CMake builds it and CTest runs it on both platforms. "The code that starts a child process is written per platform and lives in the client, not the engine."

From the design's section 15 (the front-end API), quoted. It is written from the engine's side; your client is the front-end.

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

One rule from the decision log matters to every front-end (D-029, D-013): a turn is not all or nothing. When a reply is discarded, actions applied earlier in the turn stand, and a front-end must not undo them or assume otherwise.

**The state feed is provisional.** `state` and `change` are unfiltered and stand only until stage four, when the decision on who may see what (D-014) replaces or filters them; their shape may change then without `protocol` changing. Your client does not show or use them: it ignores both, as it ignores any message type it does not know.

**V5 check and opposite check.** The client shows an action's name, the tags of its rolls and their dice, and notices by their text. It knows nothing of V5: Hunger dice reach it as a roll tagged `hunger` because the sample ruleset tags them so, and a d20 attack would show as one roll of one die. It never reads a `result`.

## Interfaces you must honour

The client's command line, exactly:

```
engine-client [--log <file>] <engine> <experience> [<serve argument>...]
engine-client --help
```

- It runs `<engine>` as a child process with the arguments `serve <experience> [<serve argument>...]`: it puts `serve` first and passes everything after `<engine>` on unchanged, including arguments that start with `-` (for example `--scripted <test case>`, `--save <directory>`). It does not check them; `engine serve` reports its own usage errors on standard error with exit code 2.
- Options of the client's own come before `<engine>`; the first argument that does not start with `--` is `<engine>`. `--log <file>` writes every line the client sends to the engine as `> ` and the line, and every line it receives as `< ` and the line, each ending in `\n`, in the order they were sent and received, to `<file>` (created, or emptied if it exists). `--help` prints the two usage lines above to standard output and exits 0.
- A usage error (no `<engine>`, no `<experience>`, an unknown option before `<engine>`, `--log` with no value or given twice) prints one line to standard error, `engine-client: <reason>; usage: engine-client [--log <file>] <engine> <experience> [<serve argument>...]`, and exits 2.
- If `<engine>` cannot be started, or the log file cannot be opened, the client prints `engine-client: cannot start '<engine>': <reason>` or `engine-client: cannot write '<file>': <reason>` to standard error and exits 1. The reason is the operating system's and differs between platforms.

The executable is `engine-client` (`engine-client.exe` on Windows), placed at the top of the build tree, beside `engine`: `build/engine-client`.

### What the client shows

Everything the client prints goes to standard output, in UTF-8, each line ending in `\n`, except the errors above, which go to standard error. Standard error of the engine is passed straight through to the client's own standard error. The client writes and flushes as it goes, so text appears as it arrives. These lines are fixed; BRIEF-S3-06 and your tests compare them exactly:

| When | The client prints |
|---|---|
| `ready` arrives, `continued` false | `Playing <experience> (<scene>).` |
| `ready` arrives, `continued` true | `Continuing <experience> (<scene>).` |
| it is ready for the player's next line | the prompt `> `, with no line end, flushed |
| `text` arrives | the piece exactly as it came, with no line end, flushed; if it is the first piece of a reply and text of an earlier reply of the same turn was shown since the last discard, `\n\n` first, so that the replies stand a blank line apart as they do in the narration |
| `discard` arrives | `[The Storyteller's reply was withdrawn.]` |
| `summarising` arrives | `[Summarising 1 earlier turn.]`, or `[Summarising <n> earlier turns.]` |
| `action` arrives | `[<name>]` if it has no rolls, otherwise `[<name>: <roll>; <roll>]`, each roll its tag, a space and its dice separated by spaces (`[action.check: normal 7 2 9; hunger 6 4]`); a roll with an empty tag is its dice alone |
| `notice` arrives | `[<text>]`, whatever its kind, known or not |
| `error` of kind `bad_message` arrives | `[The engine refused a line: <text>]` |
| `error` of any other kind arrives | `[The session failed: <text>]` |
| `turn_end` arrives | the turn's `narration`, if no piece of text was shown during the turn and the narration is not empty; then an empty line |
| the engine's output ends before `ready` | `[The engine stopped before the session was ready.]` |
| the engine's output ends during a turn | `[The engine stopped in the middle of a turn.]` |
| the engine has exited with a code other than 0 | `[The engine stopped with exit code <n>.]` |
| the end, if any `ready` or `turn_end` was received | `State digest: <digest>`, the digest of the last one received |

Every bracketed line, and the narration printed at `turn_end`, starts on a line of its own: if text was left without a line end (the prompt, or pieces of narration), the client ends that line first. `state`, `change`, messages of any other type, unknown fields, and lines from the engine that are not JSON objects are ignored (but written to the log). A field the client needs that is missing or of the wrong type is read as empty (an empty string, no rolls, 0), never as a crash.

### How a session runs

1. Start the engine. Wait for its first message, reading lines without prompting the player. If it is `ready`, print the `Playing` or `Continuing` line. If it is an `error`, show it, then go to step 4. If the engine's output ends first, show that, then go to step 4. Anything else before `ready` is ignored.
2. Prompt, and read one line from the client's standard input. A line that is empty once spaces and tabs are trimmed from both ends is skipped (prompt again). `/quit`, once trimmed, ends the session (step 4), and so does the end of input; at the end of input, end the prompt's line first. Every other line is sent exactly as typed, untrimmed, as `{"type":"turn","text":"<the line>"}`, written with nlohmann/json in that key order, with no spaces, non-ASCII text as UTF-8 (not `\u` escapes), and any bytes that are not valid UTF-8 replaced by U+FFFD (`error_handler_t::replace`), then `\n`, flushed.
3. Read and show messages until one of these: `turn_end` (go back to step 2); an `error` of kind `bad_message` (the engine refused the line and plays no turn for it, so there will be no `turn_end`: go back to step 2); an `error` of any other kind (step 4); the end of the engine's output (show that, then step 4).
4. Close the engine's standard input. Read and show any lines still to come until its output ends. Wait for it to exit. Print the exit-code line if its code is not 0, then the digest line if a digest was received.

The client exits with 0 if `ready` was received and the engine exited with code 0, and with 1 otherwise. It never times out: it waits as long as the engine takes.

A discard withdraws text only. The client does not reprint anything after a discard, and it does not undo or question anything else that happened in the turn (D-029).

### Reading and writing on each platform

- Lines from the engine end in `\n`; a `\r` before it is dropped. A line can be any length.
- On Linux: the client ignores `SIGPIPE`, so that writing to an engine that has exited fails with an error instead of ending the client; a failed write is treated as the end of the engine's output.
- On Windows: when the client's standard input is a console, it reads the player's line with `ReadConsoleW` and turns it into UTF-8 (`WideCharToMultiByte` with `CP_UTF8`); a line that starts with Ctrl+Z, or a failed read, is the end of input. When its standard output is a console, it writes with `WriteConsoleW`, after turning the UTF-8 into UTF-16. Otherwise (a file or a pipe) standard input and output are put in binary mode (`_setmode(..., _O_BINARY)`), so `\n` is written as `\n` and a `\r` read before `\n` is dropped. A failed write to the engine (`ERROR_BROKEN_PIPE`, `ERROR_NO_DATA`) is treated as the end of its output.

## What to build

### 1. Layout (`client/`)

Organise `client/` as you see fit, with these constraints:

- The child-process code and the console code are in two source files, one for POSIX systems (Linux) and one for Windows, behind one small private header; `client/CMakeLists.txt` compiles exactly one of them (`if(WIN32)`). Nothing else in the client depends on the platform.
- The protocol (reading messages, deciding what to print, what to send) is separate from the platform code, so that it reads as plain code over "send a line", "read a line" and "write text".
- `client/CMakeLists.txt` defines the executable target `engine-client`, links only `nlohmann_json`, sets its own warnings (`-Wall -Wextra` on GCC and Clang, through `target_compile_options`, not `engine_warnings`), puts the executable at `${CMAKE_BINARY_DIR}/engine-client` (as `src/cli/CMakeLists.txt` does for `engine`), and adds `client/tests`.
- In the top-level `CMakeLists.txt`, add one line at the end, `add_subdirectory(client)`, and change nothing else there.

### 2. Starting the engine

- **POSIX** (`posix_spawnp`, or `fork` and `execvp`): two pipes, with the client's own ends marked close-on-exec; the child's standard input is the read end of one and its standard output the write end of the other; its standard error is the client's. `<engine>` is found as `execvp` finds it (a path, or a name on `PATH`). After the child starts, close the child's ends in the client. Wait with `waitpid`; the exit code is the child's, or 128 plus the signal number if a signal ended it. A child that could not be started is reported as in "Interfaces"; with `fork`, the child writes the message itself and exits with 127, and the client then sees its output end before `ready`.
- **Windows** (`CreatePipe`, `CreateProcessA`): two pipes made with inheritable handles, then the client's own ends made not inheritable (`SetHandleInformation`); the client's standard error duplicated as an inheritable handle (`DuplicateHandle`) for the child's; `STARTUPINFOA` with `STARTF_USESTDHANDLES`; `CreateProcessA` with no application name, the command line built as below, and `bInheritHandles` true. Close the child's ends and the duplicate in the client once the child has started. Read with `ReadFile` (`ERROR_BROKEN_PIPE` is the end of the output), write with `WriteFile`, and wait with `WaitForSingleObject` and `GetExitCodeProcess`.
- **The Windows command line.** Turn every `/` in `<engine>` into `\`. Then write each argument, `<engine>` first, separated by one space: an argument that is not empty and holds no space, tab, line feed, vertical tab or double quote is written as it is; any other is wrapped in double quotes, with each double quote inside written as `\"`, every run of backslashes just before a double quote (inside, or the closing one) doubled, and other backslashes left as they are. This is the rule the Microsoft C runtime uses to split a command line back into arguments, which is how the engine, built with MinGW, reads it. Arguments are passed through the ANSI interface: characters outside the system's ANSI code page are not supported, as for the engine's own arguments (deferred to stage five, D-027).

### 3. The protocol

As set out in "Interfaces". Parse each line from the engine with `nlohmann::json::parse(line, nullptr, false)`; a line that does not parse, or is not an object, is ignored. Read `type` as a string; dispatch on it.

### 4. A stand-in engine for the tests (`client/tests/`)

Write `client/tests/fake_engine.cpp`, built as the target `client_fake_engine`, a small program that plays the engine's part from a script, so the client can be tested with no engine. It also includes no engine header. It is started by the client as `<fake> serve <script>` (the script's path takes the place of `<experience>`); it checks that its first argument is `serve`, then follows the script line by line:

| Script line | What the stand-in does |
|---|---|
| `< <text>` | writes `<text>` and `\n` to standard output, and flushes |
| `<crlf <text>` | writes `<text>` and `\r\n`, and flushes |
| `> <text>` | reads one line from standard input (dropping a `\r` before `\n`) and checks it is exactly `<text>` |
| `eof` | checks that standard input has ended |
| `arg <n> <text>` | checks that its argument number `<n>` (0 is the program, 1 is `serve`) is exactly `<text>` |
| `exit <n>` | exits with code `<n>` at once |
| an empty line, or one starting `#` | nothing |

At the end of the script it exits with 0. When a check fails, it writes `fake_engine: line <k>: expected ..., got ...` to standard error and exits with 3, so the test fails on the client's passed-through standard error and exit code. On Windows it puts its standard input and output in binary mode.

## Tests (`client/tests/`, label `client`)

Write `client/tests/run_client.cmake`, a `cmake -P` script in the manner of `tests/cli/run_engine.cmake` (read it): it runs `engine-client` once with given arguments and a given standard input (an empty file by default), catches standard output and standard error in files, fails on any carriage return in either, compares each, after turning `\r\n` into `\n`, with an expected file (or with nothing), checks the exit code, and, when asked, compares the `--log` file with an expected file too, and checks standard error against a regular expression instead of a file. Register each test with a CMake function in `client/tests/CMakeLists.txt` that passes `$<TARGET_FILE:engine-client>` and `$<TARGET_FILE:client_fake_engine>`. Put scripts, inputs and expected outputs in subdirectories of `client/tests/`.

Cover at least these, each with its script, its input and its expected standard output, written by hand from the rules above (not copied from what the client prints):

1. **A scene played.** `ready` (not continued), a `state` line, one turn: the exact `turn` line expected; then `action` with two rolls, two `change` lines, `text` pieces of reply 3 (`Marcus `, `turns `, `the `, `letter `, `over.`), `turn_end`; then `eof`. The client prints the `Playing` line, the action line, the narration as it came, the empty line, the last prompt's line ended, and `State digest: <the turn_end's digest>`, and exits 0. Its `--log` file matches an expected file line for line.
2. **Replies and a discard.** One turn with a reply 1 whose text is withdrawn (`text`, `discard`, `notice` of kind `refused`), then a turn with text from reply 1 and reply 2: a blank line between them, and none after the discard.
3. **Narration without pieces.** A `turn_end` whose narration is not empty, with no `text` before it: the narration is printed.
4. **A summary.** `summarising` with `turns` 1 and with 2, and a `notice` of kind `summary_failed`.
5. **A refused line.** The stand-in answers a turn with an `error` of kind `bad_message` and no `turn_end`; the client shows it, prompts again, and the next turn plays.
6. **The session cannot start.** The stand-in writes an `error` of kind `failed` and exits with 1: no prompt, the failure line, the exit-code line, no digest line, exit code 1.
7. **The session fails part-way.** After some `text`, an `error` of kind `failed` and exit 1: the open line ended, the failure line, the exit-code line, the digest of the last `ready` or `turn_end`, exit code 1.
8. **The engine stops part-way.** After a `text` piece the stand-in exits with 1 and writes nothing more: the "middle of a turn" line, the exit-code line, the digest, exit code 1.
9. **The engine stops at once.** The stand-in exits with 2 before writing anything: the "before the session was ready" line, the exit-code line, exit code 1.
10. **The player's lines.** Blank lines skipped (a prompt each), a line with a double quote, a backslash and `é` sent exactly as `{"type":"turn","text":"He said \"go\" \\ café"}`, a line with leading and trailing spaces sent untrimmed, `/quit` ending the session, and the lines after it never sent (the stand-in's `eof` proves it).
11. **What the client ignores.** An unknown message type, unknown fields on known messages, a line that is not JSON, a `state` and `change`: none shows; a `notice` of an unknown kind shows its text; a line from the stand-in ending in `\r\n` is read as if it ended in `\n`.
12. **A continued session.** `ready` with `continued` true: the `Continuing` line.
13. **Arguments passed through.** The client started with serve arguments `--scripted`, `two words` and one ending in a backslash: the stand-in's `arg` lines check each arrives exactly.
14. **Usage.** No arguments: the usage line on standard error, exit 2, nothing on standard output. `--help`: the two usage lines on standard output, exit 0.
15. **An engine that cannot start.** `<engine>` a path that does not exist: exit 1, and standard error matches `^engine-client: cannot start '` (the rest differs between platforms), or, with `fork`, the client's "before the session was ready" output and exit 1. Write the test so it passes on both platforms.
16. **The client stands alone.** A `cmake -P` script, `client/tests/independent.cmake`, run as a test, that fails if any file under `client/` has an `#include` naming `engine/`, or a path that leaves `client/` (`..`), and fails if `client/CMakeLists.txt` or `client/tests/CMakeLists.txt` names a target that starts with `engine_` or adds an include directory outside `client/` and `third_party/nlohmann`.

Every test passes on both platforms, with the same expected files.

## Files you may create or change

`client/**`, and the one line added at the end of the top-level `CMakeLists.txt`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build --output-on-failure
ctest --test-dir build -L client --output-on-failure
./build/engine-client --help
```

Both builds print a line that starts `100% tests passed`, and all tests pass: the 73 (or 74) earlier tests and your new ones. The `-L client` run lists only your tests. `--help` prints the two usage lines.

## Out of scope

- Anything in the engine: `engine serve` itself (BRIEF-S3-05), the model interface (S3-01, S3-03), the session (S3-04). Do not read the engine's headers to build the client; build it from the message set quoted above.
- Running the client against the real engine, and part 3 of `LIVE_CHECK.md` (BRIEF-S3-06).
- Showing the provisional state feed, a character sheet, colours, cursor movement, or anything that rewrites text already printed.
- Cancelling a turn, raising the ceiling, several sessions, or any transport but the child process's standard input and output.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The expected standard output of tests 1 and 2, as files.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
