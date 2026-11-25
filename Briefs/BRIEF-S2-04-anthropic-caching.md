Revision: 3

# BRIEF-S2-04: Caching and full token counts in the Anthropic backend

## Goal

Make the Anthropic backend ask Anthropic's API to **cache** the part of every request that does not change during a session (the system text and the tool definitions), and make the token count it reports the size of the **whole** prompt, cached tokens included. Also keep a running tally of the cache figures on the backend object, so that a person can see during a live check that caching works. The provider-neutral model interface (`include/engine/model.hpp`) does not change.

## Where this brief sits

Phase 1 of stage two, in parallel with BRIEF-S2-01, S2-02 and S2-03. BRIEF-S2-06 (command line) uses the tally.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stage one of its build is finished and merged on `main`. You are working on stage two. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path (`characters/marcus.toml` is `character.marcus`).
- **Token:** the unit of text a model provider counts and charges by.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop.

### Stage two (design section 2, quoted)

> **What is built**
>
> - The hard V5 cases in the sample ruleset, not in the engine: Hunger dice in full, trackers that take two kinds of damage, resources that rise and fall during play, and social conflict.
> - Context and cost (section 14): the fixed layout of the context, the window of recent turns and the running summary kept in the save, size measured from the tokens the provider reports, the two budget numbers in `experience.toml`, and caching inside the Anthropic backend.
>
> **Done when**
>
> - the sample experience has a test case for each hard V5 case, and each passes with fixed dice and the scripted backend, on both target platforms;
> - a scripted long session, with fixed dice and scripted replies (summary calls included) that report token counts, runs with no network, folds old turns into the summary, and keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036);
> - the same scripted session, given a ceiling on tokens per session, stops calling the model at the ceiling, tells the player, and can be resumed from its save with the summary intact;
> - a session played against the Anthropic backend shows cached tokens in its reported usage from the second call onwards.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
> - **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.
>
> Every stage must build and pass its tests on both target platforms.

The hardware budget is 1 virtual CPU and 512 MB of RAM: the engine uses under 100 MB of resident memory with one session loaded and under 50 ms of engine time per turn, not counting the call to the model.

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON) and libcurl (HTTPS, Anthropic backend only). Do not add any other library, including a unit-test framework or a tokeniser. Each dependency stays confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`) | `.cpp` files only, never a header under `include/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

### Repository layout and who owns what in stage two

The repository is as stage one left it (`main` at commit 3887136 or later). Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop), `src/cli` (the `engine` program), `examples/v5_sample` (the sample V5 experience) and `tests/acceptance`. Public headers are in `include/engine/`.

Stage two is built by seven briefs. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `examples/v5_sample/**` (except the two files owned by S2-07), `tests/acceptance/expected_test_output.txt` | BRIEF-S2-01 (V5 hard cases) |
| `include/engine/game.hpp`, `src/game/**`, `tests/game/**` | BRIEF-S2-02 (budget settings) |
| `include/engine/save.hpp`, `src/save/**`, `tests/save/**` | BRIEF-S2-03 (summary and token use in the save) |
| `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**` | BRIEF-S2-04 (Anthropic caching and token counts) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, and two named assertions in `tests/cli/` (see that brief) | BRIEF-S2-05 (context and cost in the session) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S2-06 (command line) |
| `tests/acceptance/**`, `examples/v5_sample/scenes/tests/long_session.toml`, `examples/v5_sample/scenes/tests/session_ceiling.toml`, `examples/v5_sample/experience.toml` and `examples/v5_sample/README.md` (these two, and `tests/acceptance/expected_test_output.txt`, pass from S2-01 to S2-07 once S2-01 is merged; S2-07 starts only after that) | BRIEF-S2-07 (acceptance) |

Any public header not named above is frozen: do not change it. If a header you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS session`).

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 V5 hard cases, 02 budget settings, 03 summary and token use in the save, 04 Anthropic caching and token counts | at once; these four run in parallel |
| 2 | 05 context and cost in the session | 02 and 03 are merged |
| 3 | 06 command line | 04 and 05 are merged |
| 4 | 07 acceptance | 01 and 06 are merged |

Briefs that run in parallel own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux. Token counts are `std::int64_t` wherever they are added up.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable.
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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

## The design you are building

From the design's section 11 (the model interface), quoted:

> ```cpp
> struct ModelBackend {
>     virtual ~ModelBackend() = default;
>     virtual Response complete(const Request&) = 0;
> };
> ```
>
> A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used [...].
>
> Nothing specific to one provider, such as prompt caching, appears in the interface. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports.

From section 14 (context and cost), quoted:

> **Caching.** **Prompt caching** is a provider feature: when the start of a request (its **prefix**) is identical to an earlier request's, the provider can reuse its work on that part and charge less for it. Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks the system text and the tool definitions as cacheable on its own; the model interface does not change, and the scripted backend does nothing (D-032). The scene, the summary and the state snapshot are not cached. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context.

And the measurement it serves (section 14): the engine "takes the last reported figure and adds a cautious estimate for the text added since", so the reported `input_tokens` must be the whole prompt, or the engine will think the context is smaller than it is.

### What Anthropic's API does (confirmed against its documentation on 2026-11-24)

- A request is cached as a **prefix** in the order tools, then system, then messages, up to and including a block that carries `"cache_control": {"type": "ephemeral"}`. A request may carry up to four such markers. A marker on the last block of `system` caches the tools and the system text together.
- To put a marker on the system text, `system` is sent as an array of text blocks instead of a string: `"system": [{"type": "text", "text": "...", "cache_control": {"type": "ephemeral"}}]`. A marker on the last element of `tools` caches the tool list.
- A cached entry lives 5 minutes by default, and each use renews it at no cost.
- The minimum cacheable prefix is 512 tokens on Claude Opus 5.5 (the engine's default model) and Opus 5. A shorter prefix is simply not cached: no error is returned.
- In the reply's `usage`, `input_tokens` counts only the tokens **not** read from or written to the cache. The cached part is reported separately as `cache_creation_input_tokens` (written to the cache by this request) and `cache_read_input_tokens` (read from it). The whole prompt is the sum of all three.

## Interfaces you must honour

`include/engine/model.hpp` is frozen and does not change. In particular `Response::input_tokens` and `Response::output_tokens` stay `int`.

`include/engine/anthropic_backend.hpp` today (you own it in stage two):

```cpp
struct AnthropicConfig {
    std::string api_key;                                // never printed or logged
    std::string model = "claude-opus-5-5";
    std::string base_url = "https://api.anthropic.com";
    long timeout_seconds = 120;
    int max_retries = 2;                                // for HTTP 429, 500-599 and connection failures
};

class AnthropicBackend : public ModelBackend {
public:
    explicit AnthropicBackend(AnthropicConfig cfg);
    Response complete(const Request& req) override;  // throws ModelError
    static bool available();                         // false when built with ENGINE_ANTHROPIC=OFF
private:
    AnthropicConfig cfg_;
};

// The translation on its own, so it can be tested without a network.
std::string anthropic_request_json(const Request& req, const AnthropicConfig& cfg);  // the POST body
Response anthropic_parse_response(std::string_view body);                           // throws ModelError
std::string anthropic_tool_name(std::string_view engine_name);  // "action.check" -> "action-check"
std::string engine_tool_name(std::string_view anthropic_name);  // "action-check" -> "action.check"
```

Change it to exactly this (add `<cstdint>`); everything else stays:

```cpp
// The provider's own figures for the calls a backend has made, for people to read (the live check).
// The engine's turn logic never reads them; it uses Response's counts.
struct AnthropicUsage {
    int calls = 0;                          // replies parsed
    std::int64_t input_tokens = 0;          // usage.input_tokens: not read from or written to the cache
    std::int64_t cache_write_tokens = 0;    // usage.cache_creation_input_tokens
    std::int64_t cache_read_tokens = 0;     // usage.cache_read_input_tokens
    std::int64_t output_tokens = 0;         // usage.output_tokens
};

class AnthropicBackend : public ModelBackend {
public:
    explicit AnthropicBackend(AnthropicConfig cfg);
    Response complete(const Request& req) override;  // throws ModelError
    static bool available();                         // false when built with ENGINE_ANTHROPIC=OFF
    const AnthropicUsage& usage() const;             // every reply parsed so far, added up
private:
    AnthropicConfig cfg_;
    AnthropicUsage usage_;
};

// If `usage` is not null, the reply's figures are added to it.
Response anthropic_parse_response(std::string_view body, AnthropicUsage* usage = nullptr);  // throws ModelError
```

## What to build

In `src/model/`:

1. **The request.** In `anthropic_request_json`, when `Request::system` is not empty, send `system` as an array holding one text block with the text and `"cache_control": {"type": "ephemeral"}`, instead of a plain string. That one marker caches the tools and the system text together. When `system` is empty and there are tools, put the marker on the last tool instead. When both are empty, add no marker. Nothing in `messages` gets a marker. Keep every other part of the body byte-for-byte as it is (key order: `model`, `max_tokens`, `system`, `messages`, `tools`).
2. **The reply.** In `anthropic_parse_response`, set `Response::input_tokens` to `input_tokens + cache_creation_input_tokens + cache_read_input_tokens`, each read as the code reads `input_tokens` today (missing, not an integer, or negative counts as 0), with the sum clamped to `INT_MAX`. `output_tokens` is unchanged. If `usage` is given, add the four raw figures to it and add 1 to `calls`.
3. **The tally.** `AnthropicBackend::complete` passes `&usage_` to the parser, so `usage()` holds every successful reply's figures. In the build without libcurl (`ENGINE_ANTHROPIC=OFF`, `anthropic_backend_off.cpp`), `usage()` returns an all-zero tally.

The scripted backend does not change.

**V5 check and opposite check.** Caching works on bytes of the request; it knows nothing of any rules system. A V5 and a d20 experience are cached the same way.

## Tests (`tests/model/`, label `model`)

Update the request-body tests, which today check `"system": "You are the Storyteller."` in the parsed body (not byte for byte, so the key order is not pinned), to the new form, and add:

- A request with system text and tools: one marker, on the system block, none on the tools.
- A request with tools and no system text: the marker is on the last tool only.
- A request with neither: no `cache_control` anywhere.
- A reply whose `usage` has all three input figures (for example 100, 2000 and 3000): `input_tokens` is 5100.
- A reply with no cache figures: `input_tokens` is `input_tokens` alone.
- Figures whose sum passes `INT_MAX`: clamped.
- `anthropic_parse_response` with a tally given twice: the tally holds both replies' raw figures and `calls == 2`.

No test makes a network call.

## Files you may create or change

`include/engine/anthropic_backend.hpp`, `src/model/**` and `tests/model/**` only.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF` (for example in `build-nocurl`):

```
cmake --build build
ctest --test-dir build --output-on-failure
```

Both print a line that starts `100% tests passed`. All tests must pass, not only `model`.

## Out of scope

- Anything in `include/engine/model.hpp`, the scripted backend, or the session. Moving the changing state out of the system text is BRIEF-S2-05's; until it is merged, the system text still changes from turn to turn, so the cache will rarely be read. That is expected.
- A one-hour cache lifetime, more than one marker, or caching any part of `messages`.
- Printing the tally (BRIEF-S2-06) and checking it live (BRIEF-S2-07).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
