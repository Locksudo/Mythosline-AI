Revision: 1

# BRIEF-S3-01: Streaming at the model seam

## Goal

Change the provider-neutral model interface so that a caller can receive a reply's text in pieces as it arrives: `ModelBackend::complete` gains a second parameter, a function that may be empty, and still returns the whole reply. Make the scripted backend pass its canned text in pieces, split after each space, so that tests see streaming exactly and repeatably. Bring every backend and every caller to the new signature without changing what any of them does today: the session passes an empty function (BRIEF-S3-04 gives it a real one), and the Anthropic backend makes its usual whole-reply call and passes each text block on whole (BRIEF-S3-03 makes it read the provider's stream). Also tighten the caching step of the live check, `tests/acceptance/LIVE_CHECK.md`, so that it proves caching from the second call onwards.

## Where this brief sits

Phase 1 of stage three, in parallel with BRIEF-S3-02 (the client), which touches none of your files. BRIEF-S3-03 and S3-04 start once this brief is merged, and they build on the interface you write, so keep to it exactly.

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

From the design's section 11 (the model interface), quoted:

> The engine talks to a model through one small interface. From stage three (D-041) it reads:
>
> ```cpp
> // Called with each piece of a reply's text as it arrives, before complete() returns.
> using TextFunction = std::function<void(std::string_view piece)>;
>
> struct ModelBackend {
>     virtual ~ModelBackend() = default;
>     // `on_text` may be empty, and then nothing is streamed. Either way the whole reply is returned.
>     virtual Response complete(const Request&, const TextFunction& on_text) = 0;
> };
> ```
>
> A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is.
>
> **Streaming.** To **stream** a reply is to pass its text on piece by piece as the provider produces it, instead of all at once at the end. The call still blocks until the whole reply has arrived and still returns the whole `Response`, so everything that works from the whole reply (tool calls, token counts, the save, the summary, the budget) works as in stage two. The text function is the only addition. It receives the text of the reply's text blocks only, never reasoning or tool calls; the pieces of one reply, joined in order, are exactly its text; each piece is whole UTF-8 characters; and the backend calls it on the calling thread before `complete` returns. It is a parameter that may be empty rather than an argument with a default value, because a default argument on a virtual function is chosen by the caller's static type and not by the backend. The session passes a function only for the calls that play a turn, and only when a front-end is listening (section 15); a summary call is never streamed, since its text is the summary, not narration. When a reply is refused, or the backend fails part-way through it, some of its text may already have been passed on; the session then tells the front-end to discard that reply's text.
>
> Stage one has two backends:
>
> - the **Anthropic backend**, which turns a `Request` into a call to Anthropic's Messages API over HTTPS and turns the reply back into a `Response`. JSON handling and libcurl are confined to it. From stage three, when it is given a text function, it asks the provider to stream the reply as **server-sent events** (a standard way for a web server to send a series of small messages over one open response) and builds the `Response` from the events as they arrive: text passed on as it comes, tool-call arguments and reasoning blocks pieced together, the input and cache token figures from the opening event, summed into the whole prompt as in stage two (D-032), and the stop reason and output figure from the closing events. Input and cache figures come from the opening event and are replaced by any figure a later event carries. A reasoning block that arrives whole, with no pieces, is kept as it arrived. When it is given none, it makes the same whole-reply request as in stage two. A failure part-way, whether the connection drops or the provider sends an error event, throws `ModelError` like any other failure, and so does a stream that ends without its closing event. libcurl already passes data on as it arrives, so streaming needs no new dependency;
> - the **scripted backend**, which returns canned replies read from a file, in order. It needs no network and costs nothing, and it is what tests use. From stage three, when it is given a text function, it passes each canned text block on in pieces, split after each space, so that tests see streaming exactly and repeatably; the `Response` it returns is unchanged.

From section 12 (determinism and testing), quoted:

> Streaming (section 11) does not touch determinism. The pieces are for showing; everything the engine decides is taken from the whole reply, so a session ends in the same state whether or not its text was streamed, and however the pieces were split.

Choices recorded in the decision log (D-041) that this brief carries out: the function is a parameter that may be empty, not a default argument, because a default argument on a virtual function is chosen by the caller's static type; the scripted backend passes each canned text block in pieces split after each space; and the session never streams a summary call (BRIEF-S3-04 does that part).

From the decision log's note on D-040, for the live check: "The first stage-three brief changes the caching step of `LIVE_CHECK.md` (part 2, step 1) so that it passes only when the tokens read from the cache are at least (calls − 1) times the tokens written to it, which proves caching from the second call onwards rather than once; it reports the figures either way."

**V5 check and opposite check.** Streamed text is narration, whatever the ruleset: nothing in this brief knows of V5 or any other system.

## Interfaces you must honour

`include/engine/model.hpp` today ends with:

```cpp
struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    virtual Response complete(const Request&) = 0;
};
```

Change the end of it to exactly this, adding `#include <functional>` and `#include <string_view>`; nothing else in the header changes:

```cpp
struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Called with each piece of a reply's text as it arrives, before complete() returns (design
// section 11). A backend given a function passes it the text of the reply's text blocks only, never
// reasoning or tool calls; the pieces of one reply, joined in order, are exactly the reply's text
// blocks joined with nothing between them; each piece is whole UTF-8 characters and is never empty;
// and every call is made on the thread that called complete(), before complete() returns.
using TextFunction = std::function<void(std::string_view piece)>;

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    // `on_text` may be empty, and then nothing is streamed. Either way the whole reply is returned.
    // If complete() throws, some pieces may already have been passed; the caller decides what to do
    // with them. complete() does not catch an exception thrown by `on_text`; it passes to the caller.
    virtual Response complete(const Request& req, const TextFunction& on_text) = 0;
};
```

"Never empty" and the last sentence about exceptions are this brief's own additions to the design's list: the first saves every caller a check, and the second keeps backends simple (the session's listener is not meant to throw, BRIEF-S3-04).

`include/engine/scripted_backend.hpp`: replace the declaration of `complete` and its comment with exactly this; the rest of the header stays:

```cpp
    // Records the request, then returns the next pushed reply, unchanged. If `on_text` is not empty,
    // first passes it the text of each of the reply's text blocks, in order, in pieces: a piece ends
    // after each space (U+0020), and the last piece of a block ends where the block ends. A block
    // with no text passes nothing; tool calls and opaque blocks pass nothing.
    // Throws ModelError("scripted replies exhausted") if none is left, before passing anything.
    Response complete(const Request& req, const TextFunction& on_text) override;
```

`include/engine/anthropic_backend.hpp`: change only the declaration of `AnthropicBackend::complete`, to

```cpp
    Response complete(const Request& req, const TextFunction& on_text) override;  // throws ModelError
```

Everything else in that header is BRIEF-S3-03's and stays as it is.

## What to build

### 1. The interface (`include/engine/model.hpp`)

As above.

### 2. The scripted backend (`src/model/scripted_backend.cpp`)

In order: record the request; if no reply is left, throw `ModelError("scripted replies exhausted")` without calling `on_text`; take the next reply off the queue; if `on_text` is not empty, pass the pieces of each `TextBlock` in the reply's `content`, in order; return the reply exactly as it was pushed. If `on_text` throws, the exception passes up and the reply stays taken off the queue.

The split, precisely: walk the block's text byte by byte; a piece ends just after each byte 0x20 (a space); what is left after the last space, if anything, is the last piece. So:

| Text block | Pieces |
|---|---|
| `Marcus turns the letter over.` | `Marcus `, `turns `, `the `, `letter `, `over.` |
| `a  b ` | `a `, ` `, `b ` |
| ` leading` | ` `, `leading` |
| `Nothing` | `Nothing` |
| `line one\nline two` | `line `, `one\nline `, `two` (a line feed does not end a piece) |
| `café au lait` | `café `, `au `, `lait` |
| (empty) | none |

A space is one byte and can never be part of a multi-byte UTF-8 character, so splitting after it keeps whole characters; the backend does not check or change the text.

### 3. The Anthropic backend, for now (`src/model/anthropic_backend.cpp`, `src/model/anthropic_backend_off.cpp`)

Change the signature of `complete`. In `anthropic_backend.cpp`, keep the whole-reply call exactly as it is; once `anthropic_parse_response` has returned the reply, and if `on_text` is not empty, pass the text of each `TextBlock` in its content whose text is not empty to `on_text`, as one piece each, in order; then return the reply. This keeps the interface's promise (the pieces, joined, are the reply's text) until BRIEF-S3-03 replaces it with real streaming. Do not change the request, the retries, the timeout or the tally. In `anthropic_backend_off.cpp`, change the signature only: it still throws at once and never calls `on_text`.

### 4. Every caller and every other backend

Each of these changes only so that the code compiles against the new signature, and behaves exactly as before:

- `src/session/session.cpp`: the two calls, `model.complete(request)` in `summarise` and `model_->complete(request)` in `Session::play_turn`, pass an empty function, `TextFunction{}`. Add a one-line comment at the second: `// BRIEF-S3-04 passes a function when a front-end is listening.` Nothing else in the file changes.
- `tests/session/context_tests.cpp`: `MeasuredBackend::complete` takes `(const Request& req, const TextFunction& on_text)` and passes `on_text` on to `scripted.complete(req, on_text)`. Nothing else changes.
- `tests/cli/test_case_tests.cpp`: the one call `backend.complete(Request{})` becomes `backend.complete(Request{}, {})`.
- `tests/model/scripted_backend_test.cpp` and `tests/model/anthropic_backend_test.cpp`: every existing call passes `{}` as the second argument, and every existing check stays.

`grep -rn "complete(" include src tests` lists every call and declaration; after your change each one has two parameters.

### 5. The caching step of the live check (`tests/acceptance/LIVE_CHECK.md`, part 2)

This is a document a person follows by hand; nobody runs it in this brief. Make these three changes to part 2 and nothing else in the file.

In part 2's "Before you start", add this bullet after the one about the 5-minute cache:

```
- Start step 1 at least 5 minutes after the last model call of any earlier session of the sample
  (part 1, or an earlier try of this step). Every session of the sample sends the same cached part,
  so a call made within 5 minutes of an earlier session reads that part instead of writing it, and
  step 1's first call would write nothing.
```

In step 1, replace the paragraph that begins "It passes if `read from the cache` is above 0" with:

```
   It passes if `written to it` is above 0 and `read from the cache` is at least (`<calls>` − 1)
   times `written to it`. The first call writes the cached part of the request (the system text
   and the tools, which are the same in every call of a session), and every later call reads all
   of it, so with caching working from the second call onwards the tokens read are (`<calls>` − 1)
   times the tokens written. A later call that missed the cache would write the part again, which
   raises `written to it` and lowers `read from the cache`, and the step fails. For example, 6 calls
   that wrote 3400 tokens pass only if at least 17000 were read. Note `<calls>`, `<read>` and
   `<written>` whether the step passes or fails. `<input>` is the whole prompt over the run, cached
   tokens included. Then compare the line with the save:
```

Replace the paragraph after step 3 that begins "If `read from the cache` stays 0 in step 1" with:

```
If step 1 fails, report it with the figures. If `written to it` is 0, the first call found the
part already cached: wait 5 minutes and play the step again in a new save. If `read from the
cache` is 0, the most likely cause is a fixed part shorter than the model's minimum for caching
(512 tokens on Claude Opus 5.5, the engine's default model), and the fix is outside this check.
If it is above 0 but less than (`<calls>` − 1) times `written to it`, a call after the first
missed the cache, most often after a pause of more than 5 minutes between turns: play the step
again in a new save, without pauses, before reporting it.
```

In part 2's "What to report", after "the `Model use:` line of step 1, of step 2's last run and of step 3;", add "whether step 1 passed, with its `<calls>`, `<read>` and `<written>` and the figure (`<calls>` − 1) times `<written>`;".

Keep the file's line width and style. The 5-minute bullet is this brief's own addition: without it, the tightened step fails whenever it follows part 1 within 5 minutes, which is the order the file gives.

## Tests

In `tests/model/scripted_backend_test.cpp` (label `model`), keep every existing test, with `{}` added to its calls, and add:

- Each row of the table in "What to build", step 2: the pieces passed, in order, as a list of strings.
- A reply with two text blocks, `One two.` and `Three.`: the pieces are `One `, `two.`, `Three.` (a block's last piece is not joined to the next block's first).
- A reply holding a text block, a `ToolCall` and an `OpaqueBlock`: only the text block's pieces are passed.
- The pieces of every test reply, joined, equal the reply's text blocks joined with nothing between them, and no piece is empty.
- The reply returned is the reply pushed (content, stop reason and both token counts), whether or not a function is given; `requests()` records the request either way.
- A reply with stop reason `Refused` and text passes its pieces too.
- With no reply left and a function given: `ModelError("scripted replies exhausted")` is thrown, the function is never called, and the request is recorded.
- A function that throws on its second piece: the exception passes out of `complete`, and `remaining()` has gone down by one.

In `tests/model/anthropic_backend_test.cpp`, add to `test_built` in both builds: with a function given that records every call, each failure the test already provokes (no key, a key with a line break, a block from another provider, the unreachable URL, and the build without libcurl) throws the same message as before, and the function is never called.

No test makes a network call.

## Files you may create or change

`include/engine/model.hpp`, `include/engine/scripted_backend.hpp`, `src/model/scripted_backend.cpp`, `tests/model/scripted_backend_test.cpp`; the signature lines and the step 3 change in `include/engine/anthropic_backend.hpp`, `src/model/anthropic_backend.cpp` and `src/model/anthropic_backend_off.cpp`; the calls named in step 4 in `src/session/session.cpp`, `tests/session/context_tests.cpp`, `tests/cli/test_case_tests.cpp` and `tests/model/anthropic_backend_test.cpp` (and the new checks in the last); and part 2 of `tests/acceptance/LIVE_CHECK.md`. Nothing else.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF` (for example in `build-nocurl`):

```
cmake --build build
ctest --test-dir build --output-on-failure
grep -rn "complete(" include src tests
```

Both builds print a line that starts `100% tests passed`, and all tests pass, not only `model`: 73 in the normal build and 74 in the one without libcurl, the same tests as before. The `grep` shows two parameters at every call and declaration.

## Out of scope

- The session's listener and anything that passes a real function from the session (BRIEF-S3-04); the session's behaviour does not change in this brief.
- Reading the Anthropic provider's stream (BRIEF-S3-03).
- `engine serve` (BRIEF-S3-05), the client (BRIEF-S3-02), and part 3 of `LIVE_CHECK.md` (BRIEF-S3-06).
- Any change to `play`, which does not stream.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The text of `LIVE_CHECK.md` part 2, step 1, as it reads after your change.
4. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
