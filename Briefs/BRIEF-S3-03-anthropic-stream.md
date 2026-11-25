Revision: 1

# BRIEF-S3-03: The Anthropic stream reader

## Goal

Make the Anthropic backend stream. When `complete` is given a text function, it asks Anthropic's Messages API for a streamed reply, reads the server-sent events as libcurl receives them, passes each piece of text on as it arrives, and builds the same `Response` that the whole reply would have given. When it is given none, it makes exactly the whole-reply call it makes today. The reading of events is a class of its own that needs no network, so every rule in this brief is tested by feeding it text.

## Where this brief sits

Phase 2 of stage three, in parallel with BRIEF-S3-04 (the session listener), which touches none of your files. It starts once BRIEF-S3-01 is merged: that brief changed `complete` to take a text function and, until you replace it, makes the Anthropic backend pass each text block on whole after a whole-reply call. BRIEF-S3-06 (acceptance) adds the live check of what you build; you do not call the API.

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
>
> **Known gap.** A call that fails part-way returns no `Response`, so whatever the provider charges for it is not added to the session's total of tokens. This was already true of a call that failed without streaming, and it is accepted as part of D-031's small margin.
>
> Nothing specific to one provider, such as prompt caching, appears in the interface. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports.
>
> **V5 check and opposite check.** The interface carries text and tool calls and knows nothing of any rules system. Streamed text is narration, whatever the ruleset.

From section 14 (context and caching), quoted:

> **Caching.** **Prompt caching** is a provider feature: when the start of a request (its **prefix**) is identical to an earlier request's, the provider can reuse its work on that part and charge less for it. Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks the system text and the tool definitions as cacheable on its own; the model interface does not change, and the scripted backend does nothing (D-032). The scene, the summary and the state snapshot are not cached. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context.

From the decision log, D-041's notes, quoted: the order of events is "`message_start`; for each block `content_block_start`, its `content_block_delta` events and `content_block_stop`; one or more `message_delta`; then `message_stop`; with `ping` events possible anywhere"; "`message_start` carries `input_tokens`, `cache_creation_input_tokens` and `cache_read_input_tokens` (the cache fields may be null or absent, and count as 0)"; "the last `message_delta` carries the stop reason, including `refusal` and `pause_turn`, and the reply's whole `output_tokens`"; "tool-call arguments arrive as pieces of JSON text (`input_json_delta`), joined and parsed at `content_block_stop`"; "a reasoning block arrives as `thinking_delta` pieces and one `signature_delta`, and goes back exactly as received"; and "a failure part-way through is an `error` event inside the stream". Then, found beyond those points, for this brief:

> the input and cache figures taken from `message_start` are replaced by any figure a later `message_delta` carries, and the figures in `message_delta` are cumulative, so they are never added together (nor is `message_start`'s small `output_tokens` added to the final total); a block that arrives whole with no deltas, such as `redacted_thinking`, is kept from its `content_block_start`; a stream that ends without `message_stop` is a failure; unknown event and delta types are ignored, since Anthropic says new ones may be added; events are matched to blocks by their `index`; an error before the stream starts comes as an ordinary HTTP status with a JSON body; and the timeout on silence should be generous, since omitted reasoning and buffered tool arguments leave long gaps and no interval for `ping` events is documented.

And: "`pause_turn` comes only from the provider's own server tools, so the engine should not see it, though handling it does no harm; and the engine sends no thinking setting, so on current models reasoning blocks arrive with empty text and are carried back the same way." Choices recorded with D-041 that this brief carries out: "the Anthropic backend asks for a stream only when it is given a function, so `play`, the summary call and stage two's whole-reply reader and its tests are unchanged", and "a streamed call should time out after a stretch of silence rather than after a fixed total time".

**V5 check and opposite check.** The reader carries text, tool calls and reasoning blocks and knows nothing of any rules system; a V5 check and a d20 attack arrive as the same `tool_use` blocks.

## What is there now

After BRIEF-S3-01, `include/engine/anthropic_backend.hpp` declares `AnthropicConfig` (with `timeout_seconds = 120` and `max_retries = 2`), `AnthropicUsage` (the provider's figures added up over the calls a backend has made, for the live check), `AnthropicBackend` with `complete(const Request&, const TextFunction&)`, `available()` and `usage()`, and the free functions `anthropic_request_json`, `anthropic_parse_response`, `anthropic_tool_name` and `engine_tool_name`. `src/model/anthropic_json.cpp` builds the request body and parses a whole reply with nlohmann's `ordered_json`; `src/model/anthropic_backend.cpp` makes the HTTP call with libcurl, with the retry rules in `src/model/anthropic_detail.hpp`; `src/model/anthropic_backend_off.cpp` is built instead when `ENGINE_ANTHROPIC` is off. Read all four before you start, and `tests/model/anthropic_json_test.cpp`, whose sample replies and helpers you can follow.

## Interfaces you must honour

In `include/engine/anthropic_backend.hpp`, change the declaration of `anthropic_request_json` and add the reader after `anthropic_parse_response`, exactly as follows (add `#include <memory>`; everything else in the header stays):

```cpp
// The POST body. With `stream`, the same body with "stream":true added as its last member.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg, bool stream = false);

// Builds a Response from a streamed reply's server-sent events (design section 11), fed the body's
// bytes as they arrive, split anywhere. Needs no network: the backend feeds it what libcurl
// receives, and tests feed it text. Given the stream of a reply, finish() returns exactly what
// anthropic_parse_response returns for the same reply sent whole.
class AnthropicStreamReader {
public:
    // `on_text` may be empty. If `usage` is not null, the reply's figures are added to it once, when
    // finish() returns; never when anything throws.
    explicit AnthropicStreamReader(TextFunction on_text = {}, AnthropicUsage* usage = nullptr);
    ~AnthropicStreamReader();
    AnthropicStreamReader(const AnthropicStreamReader&) = delete;
    AnthropicStreamReader& operator=(const AnthropicStreamReader&) = delete;

    // Takes the next bytes of the body. Passes text to `on_text` as it arrives. Throws ModelError
    // when an event is an error event or cannot be read; an exception from `on_text` passes out.
    void feed(std::string_view bytes);
    // The body has ended. Throws ModelError if the reply did not end with message_stop.
    Response finish();
    // Once feed() or finish() has thrown, or finish() has returned, the reader is not used again.

private:
    struct State;
    std::unique_ptr<State> state_;
};
```

The reader's state is private (`State` is defined in the `.cpp`), because nlohmann/json may not be included from a header under `include/`. `AnthropicBackend::complete` keeps the signature BRIEF-S3-01 gave it.

## What to build

### 1. The request (`src/model/anthropic_json.cpp`)

`anthropic_request_json(req, cfg, true)` returns the body that `anthropic_request_json(req, cfg)` returns, with `"stream":true` added as the last member of the object. With `stream` false, or left out, the body is byte for byte what it is today, so every existing test stays as it is.

### 2. The stream reader (new `src/model/anthropic_stream.cpp`)

Built in both modes (with and without libcurl), like `anthropic_json.cpp`, since it needs no network.

**Reading the events.** The body is a series of server-sent events. Hold bytes until a whole line has arrived: a line ends at a line feed, and a carriage return just before it is dropped (Anthropic ends lines with a line feed; a carriage return on its own does not end a line, which is this brief's simplification of the standard). Then, line by line:

- An empty line ends the event: if any `data` was collected, the event is dispatched; either way the collection starts again.
- A line starting with `:` is a comment, and is ignored.
- Otherwise the field name is the text before the first `:` (the whole line if there is none) and the value is the rest, with one space after the colon dropped. For `data`, the value is added to the event's data, with a line feed between it and any data already collected. Every other field (`event`, `id`, `retry`, anything else) is ignored.
- When the body ends, an event not yet ended by an empty line is dropped, as the standard says.

To dispatch, parse the data as JSON. If it is not a JSON object, throw `ModelError("the Anthropic stream has an event that is not JSON")`. The event's type is its `type` member (Anthropic sends the same name in the `event` line); an event with no string `type` counts as an unknown type.

**The events.** The reader rebuilds each content block as the JSON object the whole reply would have held, and converts it into a `Block` with the same code that `anthropic_parse_response` uses for an element of `content`. Move that conversion into a function of its own in `anthropic_json.cpp` (you may add a private header in `src/model/` for it, for example `src/model/anthropic_json.hpp`, which is yours under `src/model/anthropic_*`), so the two readers cannot drift apart. The rules, by event type:

| Event | What the reader does |
|---|---|
| `message_start` | Takes the four figures from `message.usage`: `input_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens` and `output_tokens`, each read like `anthropic_parse_response` reads it (missing, null, not an integer or negative counts as 0; beyond `INT64_MAX` is held there). Everything else in it is ignored. |
| `content_block_start` | Opens the block at `index` with `content_block` as its start. Throws if `index` is not a whole number from 0 up, if a block with that index was already opened, or if `content_block` is not an object. A `text` block whose start already has non-empty `text` passes that text to `on_text`. |
| `content_block_delta` | Applies `delta` to the open block at `index`, by the table below. Throws if no block with that index is open. |
| `content_block_stop` | Closes the open block at `index` (throws if none is). For a `tool_use` block that received argument pieces, the pieces joined are parsed as JSON and replace the start's `input`; if they are not a JSON object, throws `ModelError("the arguments of tool call '<id>' in the Anthropic stream are not a JSON object")`. A `tool_use` block with no pieces keeps its start's `input`. |
| `message_delta` | If `delta.stop_reason` is a string, it becomes the stop reason (a later one replaces an earlier one). Each of the four figures in `usage` that is present and an integer replaces the figure held; one that is null or absent leaves it. Figures are never added together. |
| `message_stop` | The reply is complete. Throws if a block is still open. Every event after it is ignored. |
| `ping` | Ignored. |
| `error` | Throws `ModelError("Anthropic API error: <error.message>")`, or `ModelError("Anthropic API error")` when it carries no message: the same text as an error body sent whole. |
| anything else | Ignored. |

The deltas:

| Delta type | Applies to a block of type | What it does |
|---|---|---|
| `text_delta` | `text` | Appends `delta.text` to the block's `text`, and passes it to `on_text` at once, unless it is empty. |
| `input_json_delta` | `tool_use` | Appends `delta.partial_json` to the block's argument pieces. |
| `thinking_delta` | `thinking` | Appends `delta.thinking` to the block's `thinking`. |
| `signature_delta` | `thinking` | Appends `delta.signature` to the block's `signature`. |
| any other type, or one sent to a block of another type | | Ignored. |

"Appends to a member" adds the member at the end of the object if the start did not have it; a member that is not a string is replaced by the string. A block of a type not in the table (for example `redacted_thinking`) is kept exactly as its `content_block_start` gave it, and so becomes an `OpaqueBlock` holding that object, as it would in a whole reply. A `content_block_delta` whose `delta` is not an object, or whose piece is not a string, is malformed.

A known event that lacks a member the table relies on (a `content_block_start` with no `index`, for instance) throws `ModelError("the Anthropic stream has a malformed '<type>' event")`. A delta or stop for a block that is not open throws `ModelError("the Anthropic stream has an event for block <index>, which is not open")`. `message_stop` with a block still open throws `ModelError("the Anthropic stream stopped with block <index> still open")` (the lowest such index).

**`finish()`.** If `message_stop` has not been seen, throws `ModelError("the Anthropic stream ended before the reply was complete")`. Otherwise builds the `Response`: the blocks in order of `index` (lowest first), each converted as above; the stop reason mapped exactly as `anthropic_parse_response` maps it, throwing the same `"the Anthropic reply has no stop reason"` or `"unknown stop reason '<s>'"`; `input_tokens` the sum of the three input figures and `output_tokens` the output figure, each held at `INT_MAX` as today. If `usage` was given, adds the four figures to it and one to `calls`, as `anthropic_parse_response` does, and only then returns.

The pieces passed to `on_text` are the start text and `text_delta` texts of the text blocks, in the order they arrived, so joined they are exactly the reply's text blocks joined with nothing between them. Each is a whole JSON string decoded by nlohmann/json, which rejects ill-formed UTF-8, so each is whole UTF-8 characters; empty ones are not passed. An exception thrown by `on_text` passes out of `feed` unchanged.

Keep the held state small: the bytes of the line being read, the data of the event being read, and the blocks of the reply. Do not keep the whole body.

### 3. The backend (`src/model/anthropic_backend.cpp`)

When `on_text` is empty, `complete` does exactly what it did before BRIEF-S3-01: the same body, the same `CURLOPT_TIMEOUT`, the same retries, `anthropic_parse_response` and its tally. Remove BRIEF-S3-01's interim passing of whole text blocks; from now on a function given means a stream.

When `on_text` is not empty:

- The body is `anthropic_request_json(req, cfg_, true)`; the headers, the key checks and the URL are as today.
- **Timeouts.** No limit on the whole transfer (`CURLOPT_TIMEOUT` 0). Connecting is limited to `cfg.timeout_seconds` (`CURLOPT_CONNECTTIMEOUT`). Silence is limited with libcurl's low-speed check: `CURLOPT_LOW_SPEED_LIMIT` 1 and `CURLOPT_LOW_SPEED_TIME` `cfg.timeout_seconds`, so the transfer fails after about `timeout_seconds` (120 by default) with nothing arriving. Reusing `timeout_seconds` for silence, instead of adding a field to `AnthropicConfig`, is this brief's choice.
- **Feeding the reader.** A reply with HTTP status 200 is fed to an `AnthropicStreamReader` made with `on_text` and `&usage_`, byte for byte as libcurl's write function receives it. A reply with any other status collects its body as today, for the error message. No exception may leave a libcurl callback: if `feed` throws, keep the exception (`std::exception_ptr`), return a short count so that libcurl aborts the transfer, and rethrow it once `curl_easy_perform` has returned. When the transfer ends without a failure, `finish()` gives the `Response`.
- **Retries.** A failure before any byte of a 200 reply was fed to the reader is retried exactly as stage two decides (`retryable_failure`, `should_retry_status`, `retry_delay_seconds`), with a fresh reader for each try. Once a byte has been fed, nothing is retried: text may already have been passed on, and a second try would pass different text.
- **Failures.** Before the stream, the messages are those of today: `could not reach the Anthropic API: <reason>` and `Anthropic API error <status>: <message>`, so an error before the stream starts stays an ordinary HTTP status with a JSON body. Once a byte has been fed, a libcurl failure (the connection dropped, or the silence limit was reached) throws `ModelError("the Anthropic stream broke off: <libcurl's description>")`; an error event throws the reader's message; a body that ends without `message_stop` throws the reader's `the Anthropic stream ended before the reply was complete`. An exception from `on_text` passes out unchanged. The key appears in no message.
- The tally takes successful replies only, as today: the reader adds to it only when `finish()` returns.

`src/model/anthropic_backend_off.cpp` does not change.

### 4. The build (`src/model/CMakeLists.txt`, `tests/model/CMakeLists.txt`)

Add `anthropic_stream.cpp` to `engine_model`'s sources in both modes. Register the new test as `model_anthropic_stream`, label `model`, linking `engine_model` and `nlohmann_json`, with `src/model` on its include path if it uses a private header.

## Tests

A new `tests/model/anthropic_stream_test.cpp` (CTest name `model_anthropic_stream`, label `model`). It feeds the reader text written in the test; no test makes a network call. Write a helper that turns a list of event objects into a body (`event: <type>\ndata: <json>\n\n` each), and a helper that compares two `Response` values field by field (content block by block, stop reason, both token counts), since `Response` has no `==`. Cover:

1. **Equivalence.** For each of these replies, build both the stream and the whole reply it stands for, and check that `finish()` returns what `anthropic_parse_response` returns for the whole reply, that the pieces joined equal the reply's text, and that no piece is empty:
   - one text block sent as several `text_delta` events, including multi-byte characters (`café`, an emoji) and JSON escapes (`\n`, `\"`, `é`);
   - text, then a `tool_use` block whose arguments arrive as four `input_json_delta` pieces split inside a string and inside a number, with stop reason `tool_use`;
   - a `thinking` block with an empty `thinking_delta` and one `signature_delta`, then text, then a `tool_use` (the thinking block's `OpaqueBlock` data is byte for byte the whole reply's);
   - a `redacted_thinking` block that arrives whole with no deltas;
   - a `tool_use` block with no deltas, which keeps its start's `input`;
   - a text block whose `content_block_start` already carries text, followed by deltas;
   - each stop reason: `end_turn`, `tool_use`, `max_tokens`, `pause_turn` and `refusal` (a refused reply's text is still passed; the session decides what to do with it).
2. **Splitting.** Each stream of item 1 fed whole, fed one byte at a time, and fed in two parts split at every byte position gives the same `Response` and the same pieces joined.
3. **Figures.** `message_start` with input 12, cache written 3400, cache read null and output 1, and a final `message_delta` with output 57: `input_tokens` 3412, `output_tokens` 57. Two `message_delta` events with output 30 and then 57 give 57, not 87. A `message_delta` that carries `input_tokens` 20 and `cache_read_input_tokens` null replaces the input figure and leaves the cache figure. With a tally, one finished reader adds one call and its four figures once; a second reader adds to the same tally again.
4. **What is ignored.** `ping` events between every other event, comments, an `id` line, an `event` line naming a different type from the data's, an event of an unknown type, a delta of an unknown type (`citations_delta`), a `text_delta` sent to a `tool_use` block, and an event after `message_stop`: the result is as without them.
5. **Lines.** The same stream with `\r\n` line endings, and with an event's JSON split across two `data` lines, gives the same result.
6. **Failures**, each with its exact message, and in each the tally unchanged:
   - an `error` event (`{"type":"error","error":{"type":"overloaded_error","message":"Overloaded"}}`) after two text pieces: `Anthropic API error: Overloaded`, thrown from `feed`, after the two pieces were passed;
   - the body ends without `message_stop`, and the body whose `message_stop` event lacks its closing empty line: `the Anthropic stream ended before the reply was complete`, from `finish()`;
   - data that is not JSON, and data that is a JSON array;
   - a `content_block_start` with no `index`, with a negative one, and with an index already used;
   - a delta, and a stop, for a block never opened, and for one already closed;
   - `message_stop` with a block still open;
   - a `tool_use` block whose joined pieces are not JSON, and one whose pieces are a JSON array;
   - no `message_delta` with a stop reason; an unknown stop reason;
   - a `tool_use` start with no `id`.
7. **`on_text`.** A function that throws on its second piece: the exception passes out of `feed` unchanged. With no function, the same streams give the same `Response`.
8. **The request.** `anthropic_request_json(req, cfg, true)` is byte for byte `anthropic_request_json(req, cfg)` with `,"stream":true` inserted before its final `}`, for a request with a system text, tools and two messages.

In `tests/model/anthropic_backend_test.cpp`, keep every check, including those BRIEF-S3-01 added (with a function given, each failure before a connection throws the same message as before and the function is never called). The HTTP path of a stream cannot be tested without a network; BRIEF-S3-06's live check covers it.

## Files you may create or change

`include/engine/anthropic_backend.hpp`; `src/model/anthropic_backend.cpp`, `src/model/anthropic_json.cpp`, the new `src/model/anthropic_stream.cpp` and any new private header named `src/model/anthropic_*.hpp`; `src/model/CMakeLists.txt`; `tests/model/anthropic_stream_test.cpp` (new), `tests/model/anthropic_json_test.cpp`, `tests/model/anthropic_backend_test.cpp` and `tests/model/CMakeLists.txt`. Nothing else: not `src/model/scripted_backend.cpp`, not `include/engine/model.hpp`, and nothing under `src/session/`, which BRIEF-S3-04 is changing at the same time.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L model --output-on-failure
ctest --test-dir build --output-on-failure
```

Both builds print a line that starts `100% tests passed`. The `-L model` run includes `model_anthropic_stream`, which runs in both builds. The full run passes every test that passed before your change, plus the new one.

## Out of scope

- Any change to the session, which passes the text function (BRIEF-S3-04), or to `play`, which passes none and so is unchanged.
- Retrying a stream that broke off, and any change to the retry rules before a stream starts.
- New fields in `AnthropicConfig`, a thinking setting, server tools and citations.
- The live check of streaming (BRIEF-S3-06 writes it; the project's owner runs it).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The final text of `AnthropicStreamReader`'s declaration and of `anthropic_request_json`'s.
4. Every `ModelError` message the reader and the streamed call can throw, one per line.
5. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
