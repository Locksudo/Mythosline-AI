Revision: 2

# BRIEF-S1-04: Model interface, scripted backend and Anthropic backend

## Goal

Implement the two backends behind the engine's model interface: the **scripted backend**, which returns canned replies with no network (what every test uses), and the **Anthropic backend**, which turns a provider-neutral request into a call to Anthropic's Messages API over HTTPS and turns the reply back. Keep the seam thin: nothing specific to Anthropic may leak into the interface.

## Where this brief sits

Phase 2. Starts when BRIEF-S1-01 is merged. Runs in parallel with 02 (loader), 03 (store and dice) and 05 (save files); you share no files with them. BRIEF-S1-08 (session) uses your work.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless"); other programs attach to it later.
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop.

### Platforms and toolchain (design section 3, quoted)

> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
> - **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.
>
> macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

The only third-party code allowed is toml++ (TOML parsing), Lua 5.5 (scripting), nlohmann/json (JSON) and libcurl (HTTPS, Anthropic backend only). Do not add any other library, including a unit-test framework. Each dependency is confined:

| Dependency | May be included from |
|---|---|
| toml++ (`third_party/tomlplusplus/toml.hpp`) | `src/loader/toml_reader.cpp` only |
| nlohmann/json (`third_party/nlohmann/json.hpp`) | `.cpp` files only, never a header under `include/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

### Repository layout and who owns what

Stage one is built by ten briefs. Each file belongs to exactly one brief, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `CMakeLists.txt`, `.gitattributes`, `.gitignore`, `.github/workflows/build.yml`, `third_party/**`, `include/engine/*.hpp`, `src/common/**`, `tests/support/**`, `tests/skeleton/**`, `README.md` | BRIEF-S1-01 (skeleton) |
| `src/loader/**`, `tests/loader/**` | BRIEF-S1-02 (loader) |
| `src/store/**`, `src/dice/**`, `tests/store/**`, `tests/dice/**` | BRIEF-S1-03 (entity store and dice) |
| `src/model/**`, `tests/model/**` | BRIEF-S1-04 (model interface) |
| `src/save/**`, `tests/save/**` | BRIEF-S1-05 (save and load files) |
| `src/script/**`, `tests/script/**` | BRIEF-S1-06 (script host) |
| `src/game/**`, `tests/game/**` | BRIEF-S1-07 (game builder) |
| `src/session/**`, `tests/session/**` | BRIEF-S1-08 (session and turn loop) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S1-09 (command-line program) |
| `examples/v5_sample/**`, `tests/acceptance/**` | BRIEF-S1-10 (sample experience and acceptance) |

The public headers in `include/engine/` were written by BRIEF-S1-01 and are **frozen**: do not change them. If a header stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, giving every test the CTest label of its part (for example `LABELS loader`). The top-level `CMakeLists.txt` already adds every one of these directories.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 skeleton | first, alone |
| 2 | 02 loader, 03 store and dice, 04 model interface, 05 save files | 01 is merged; these four run in parallel |
| 3 | 06 script host, 07 game builder | 06 needs 03 merged; 07 needs 02 and 03 merged; 06 and 07 run in parallel with each other and with any phase-2 brief still running |
| 4 | 08 session and turn loop | 02 to 07 all merged |
| 5 | 09 command-line program | 08 merged |
| 6 | 10 sample experience and acceptance | 09 merged |

Briefs that run in parallel own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators (`std::filesystem::path::generic_string()`), so output is identical on both platforms.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
- Compile cleanly with `-Wall -Wextra` on GCC; the skeleton turns these on for engine code but not for third-party code.

### Building and testing

On **Linux** (Debian or Ubuntu package names; other distributions have equivalents):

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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only your part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.4 and later print `100% tests passed out of N`, and earlier versions print `100% tests passed, 0 tests failed out of N`. Either is a pass.

The repository's continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

## The design you are building

Section 11, the model interface:

> A `Request` holds the system text (standing instructions to the model), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). The call blocks until the whole reply has arrived; there is no streaming of partial text until stage 3. The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and leaving state unchanged.
>
> Stage one has two backends:
>
> - the **Anthropic backend**, which turns a `Request` into a call to Anthropic's Messages API over HTTPS and turns the reply back into a `Response`. JSON handling and libcurl are confined to it;
> - the **scripted backend**, which returns canned replies read from a file, in order. It needs no network and costs nothing, and it is what tests use.
>
> Nothing specific to one provider, such as prompt caching, appears in the interface.

(The command-line program reads the canned replies from test-case files and pushes them into the scripted backend; the backend itself takes them in memory.)

A note carried from the decision log: the Anthropic API has two stop reasons beyond the ordinary ones, a **pause** and a **refusal**; the backend must handle both. On Windows, libcurl comes from the MSYS2 package `mingw-w64-ucrt-x86_64-curl`; on Linux from the system's development package.

One addition to the interface as first described: `OpaqueBlock`. Current Anthropic models return reasoning ("thinking") blocks that must be sent back unchanged with later calls in the same tool exchange. The engine carries them as opaque data it never reads, which keeps the interface provider-neutral.

## Interfaces you must honour

```cpp
// include/engine/value.hpp
#pragma once
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace engine {

// The five kinds of value an entity can hold (design section 8).
enum class ValueKind { Integer, Boolean, Text, Reference, List };

// A reference to another entity, by ID.
struct Ref {
    std::string id;
    friend bool operator==(const Ref&, const Ref&) = default;
};

struct Value;
using List = std::vector<Value>;  // elements are never lists themselves

struct Value {
    std::variant<std::int64_t, bool, std::string, Ref, List> data;
    ValueKind kind() const;
    friend bool operator==(const Value&, const Value&) = default;
};

// Kind names as written in data files: "integer", "boolean", "text", "reference", "list".
const char* kind_name(ValueKind);
bool parse_kind_name(std::string_view, ValueKind& out);

// For people and the model: 3, true, "a \"quoted\" text", character.marcus, [1, 2]
std::string to_display(const Value&);

}  // namespace engine
```
```cpp
// include/engine/schema.hpp
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include "engine/problem.hpp"
#include "engine/value.hpp"

namespace engine {

// Declaration of one value of an entity kind, or of one parameter of an action.
struct ValueDecl {
    std::string name;                     // "hunger", or an entity ID such as "attribute.charisma"
    ValueKind kind = ValueKind::Integer;
    std::optional<std::int64_t> min;      // integers only
    std::optional<std::int64_t> max;      // integers only
    std::optional<ValueKind> items;       // lists only: Integer, Boolean, Text or Reference
    std::optional<Value> default_value;   // values only; never set for parameters
    bool storyteller = false;             // values only: the Storyteller may set it directly
    SourcePos pos;                        // where it is declared
};

// The schema of one kind of entity, from rules/schema/<kind>.toml.
struct KindSchema {
    std::string kind;                         // "character"
    std::map<std::string, ValueDecl> values;  // by value name
};

struct Schema {
    std::map<std::string, KindSchema> kinds;  // by kind
    const ValueDecl* find(std::string_view kind, std::string_view value) const;  // nullptr if undeclared
};

// An action the model can invoke with a tool call (design section 10).
struct ActionDecl {
    std::string id;                           // "action.check"
    std::string description;                  // shown to the model
    std::string script;                       // relative path of its Lua file: "rules/actions/check.lua"
    std::map<std::string, ValueDecl> params;  // by parameter name; every parameter is required
    SourcePos pos;                            // position of the `script` key
};

}  // namespace engine
```
```cpp
// include/engine/model.hpp
#pragma once
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include "engine/schema.hpp"

namespace engine {

enum class Role { User, Assistant };

struct TextBlock {
    std::string text;
};

// A request from the model to invoke an action.
struct ToolCall {
    std::string id;         // chosen by the backend; echoed in the ToolResult
    std::string name;       // an engine tool name: an action ID such as "action.check", or "engine.set_value"
    std::string args_json;  // the arguments as a JSON object
};

struct ToolResult {
    std::string call_id;
    std::string content;    // JSON text written by the engine
    bool is_error = false;
};

// Provider-specific content (for example the model's reasoning) that must be handed back unchanged
// later in the same turn. The engine never looks inside it and never saves it.
struct OpaqueBlock {
    std::string provider;   // "anthropic"
    std::string data;       // the provider's own encoding
};

using Block = std::variant<TextBlock, ToolCall, ToolResult, OpaqueBlock>;

struct Message {
    Role role = Role::User;
    std::vector<Block> blocks;
};

struct ToolDef {
    std::string name;                 // engine tool name, as in ToolCall::name
    std::string description;
    std::vector<ValueDecl> params;    // every parameter is required
};

enum class StopReason {
    Finished,   // the model is done for this turn
    ToolUse,    // the model wants its tool calls answered
    MaxTokens,  // the reply hit the length limit
    Paused,     // the provider paused; call again with the reply appended
    Refused     // the model declined to continue
};

struct Request {
    std::string system;              // standing instructions; identical for every call within a turn
    std::vector<Message> messages;
    std::vector<ToolDef> tools;
    int max_tokens = 4096;
};

struct Response {
    std::vector<Block> content;      // TextBlock, ToolCall and OpaqueBlock only, in the order received
    StopReason stop = StopReason::Finished;
    int input_tokens = 0;
    int output_tokens = 0;
};

struct ModelError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The whole model interface (design section 11). Blocking; throws ModelError on failure.
struct ModelBackend {
    virtual ~ModelBackend() = default;
    virtual Response complete(const Request&) = 0;
};

}  // namespace engine
```
```cpp
// include/engine/scripted_backend.hpp
#pragma once
#include <cstddef>
#include <deque>
#include <vector>
#include "engine/model.hpp"

namespace engine {

// Returns canned replies in order. No network; used by tests.
class ScriptedBackend : public ModelBackend {
public:
    void push(Response r);
    std::size_t remaining() const;
    const std::vector<Request>& requests() const;  // every request received, in order
    // Records the request, then returns the next pushed reply.
    // Throws ModelError("scripted replies exhausted") if none is left.
    Response complete(const Request& req) override;
private:
    std::deque<Response> replies_;
    std::vector<Request> requests_;
};

}  // namespace engine
```
```cpp
// include/engine/anthropic_backend.hpp
#pragma once
#include <string>
#include <string_view>
#include "engine/model.hpp"

namespace engine {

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

}  // namespace engine
```

## What to build

A static library `engine_model` in `src/model/`, linking `engine_common`, `engine_warnings` and (privately) `nlohmann_json`. Source files:

- `scripted_backend.cpp`: as the header says.
- `anthropic_json.cpp`: `anthropic_request_json`, `anthropic_parse_response`, `anthropic_tool_name`, `engine_tool_name`. No libcurl here, so these build and are tested even with `ENGINE_ANTHROPIC=OFF`.
- `anthropic_backend.cpp`: `AnthropicBackend` using libcurl. The **only** file in the repository that includes libcurl. Built when `ENGINE_ANTHROPIC` is `ON`, in which case `find_package(CURL REQUIRED)` and link `CURL::libcurl` privately.
- `anthropic_backend_off.cpp`: built instead when `ENGINE_ANTHROPIC` is `OFF`; `available()` returns false and `complete` throws `ModelError("this build has no Anthropic backend (ENGINE_ANTHROPIC=OFF)")`.

### Tool names

Engine tool names are entity IDs such as `action.check`, plus `engine.set_value`. Anthropic tool names may contain only letters, digits, `_` and `-`. Engine IDs use only lower-case letters, digits, `_` and one or more `.`, so map `.` to `-` and back. `engine_tool_name` of a name that contains a character outside `[a-z0-9_-]` returns it unchanged (the session will then reject it as an unknown tool).

### Request body (`anthropic_request_json`)

A JSON object with:

- `model`: `cfg.model`; `max_tokens`: `req.max_tokens`; `system`: `req.system` (omit if empty).
- `messages`: one object per `Message`, `role` `"user"` or `"assistant"`, `content` an array:
  - `TextBlock` becomes `{"type":"text","text":...}`. Leave out text blocks whose text is empty (the API rejects them).
  - `ToolCall` becomes `{"type":"tool_use","id":...,"name":anthropic_tool_name(name),"input":<args_json parsed>}`.
  - `ToolResult` becomes `{"type":"tool_result","tool_use_id":...,"content":...,"is_error":...}`.
  - `OpaqueBlock` with provider `"anthropic"` is inserted as the JSON object stored in `data`, unchanged. Throw `ModelError` for any other provider.
- `tools` (omitted if there are none): for each `ToolDef`, `{"name":..., "description":..., "input_schema":{"type":"object","properties":{...},"required":[every param name, sorted],"additionalProperties":false}}`. A parameter's schema is: integer `{"type":"integer"}` with `minimum`/`maximum` when set; boolean `{"type":"boolean"}`; text `{"type":"string"}`; reference `{"type":"string","description":"the ID of an entity, such as character.marcus"}`; list `{"type":"array","items":<schema of the item kind>}`.
- Do not send `temperature`, `top_p`, `top_k`, `thinking`, `tool_choice`, `stream` or any beta feature. Invalid UTF-8 in any string is replaced, not rejected (`nlohmann::json::error_handler_t::replace` when dumping).

### Reply parsing (`anthropic_parse_response`)

- Each element of `content`, in order: `"text"` becomes `TextBlock`; `"tool_use"` becomes `ToolCall` with `name = engine_tool_name(name)` and `args_json = input.dump()`; **any other type** (for example `"thinking"` or `"redacted_thinking"`) becomes `OpaqueBlock{"anthropic", <that element dumped exactly>}`.
- `stop_reason`: `end_turn` and `stop_sequence` give `Finished`; `tool_use` gives `ToolUse`; `max_tokens` and `model_context_window_exceeded` give `MaxTokens`; `pause_turn` gives `Paused`; `refusal` gives `Refused`. Anything else throws `ModelError("unknown stop reason '<value>'")`.
- `usage.input_tokens` and `usage.output_tokens` fill the token counts (0 if missing).
- A body that is not JSON, or an error object (`"type":"error"`), throws `ModelError` with the API's `error.message` when there is one.

### The HTTP call (`AnthropicBackend::complete`)

- `POST <base_url>/v1/messages` with headers `x-api-key: <api_key>`, `anthropic-version: 2026-10-21` and `content-type: application/json`, and the body above.
- Timeout `cfg.timeout_seconds`. Let libcurl verify certificates (never turn verification off).
- On HTTP 429, any 5xx, or a connection failure, retry up to `cfg.max_retries` times, waiting the number of seconds in a `retry-after` header if present (at most 30), otherwise 1 second and then 4 seconds. This backend is the one place in the engine allowed to wait on the clock.
- Any other non-200 status throws `ModelError("Anthropic API error <status>: <error.message>")`.
- The API key must never appear in any message, exception or log.
- `curl_global_init` once per process (for example with a function-local static).

## Tests (`tests/model/`, label `model`)

No test may use the network. Cover at least:

- Scripted backend: replies in order, `remaining`, `requests` records each request, exhaustion throws `ModelError` with the stated message.
- Tool-name mapping both ways, including `engine.set_value`.
- `anthropic_request_json` for a request with system text, a user text, an assistant reply holding an opaque block, text and a tool call, and a user message holding a tool result; compare the **parsed** JSON to an expected JSON value (not the string), including the tools array for each parameter kind. Check an empty text block is left out.
- `anthropic_parse_response` on sample bodies for each stop reason, for a reply with a thinking block between text and a tool call (it must come back as an `OpaqueBlock` whose data, sent back through `anthropic_request_json`, reproduces the original object exactly), for an error body, for an unknown stop reason, and for a body that is not JSON.
- With `ENGINE_ANTHROPIC=OFF`, `AnthropicBackend::available()` is false and `complete` throws.

## Files you may create or change

`src/model/**` and `tests/model/**` only.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
ctest --test-dir build -L model --output-on-failure
cmake -S . -B build-nocurl -G Ninja -DENGINE_ANTHROPIC=OFF
cmake --build build-nocurl
ctest --test-dir build-nocurl -L model --output-on-failure
```

Both `ctest` runs end with `100% tests passed`. Also `grep -rl "curl/curl.h" src include` prints only `src/model/anthropic_backend.cpp`.

A live call is checked later, by hand, through the command-line program (BRIEF-S1-10). If you have an API key and want to try one, you may add a manual test that runs only when an environment variable `ENGINE_LIVE_TEST=1` is set, and is skipped (reported as passed) otherwise; it must not be required for the commands above.

## Out of scope

- Streaming, prompt caching, model fallbacks, extended options such as effort, and any other provider-specific feature (stage 2 and 3 decisions).
- Deciding what to send (system text, history, tools): that is the session (BRIEF-S1-08).
- Any provider other than Anthropic.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
