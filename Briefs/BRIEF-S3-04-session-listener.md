Revision: 1

# BRIEF-S3-04: The session listener and notice kinds

## Goal

Let a front-end follow a turn as it is played. `Session::play_turn` takes an optional listener, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of narration with its reply number, a reply discarded, an action applied, an operation applied, and a notice. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling on tokens in force. With no listener, every turn plays exactly as it does today, so `play`, `engine test` and every existing test behave as before.

## Where this brief sits

Phase 2 of stage three, in parallel with BRIEF-S3-03 (the Anthropic stream reader), which touches none of your files. It starts once BRIEF-S3-01 is merged: that brief gave `ModelBackend::complete` its text function and left the session passing an empty one, with the comment `// BRIEF-S3-04 passes a function when a front-end is listening.` BRIEF-S3-05 (`engine serve`) is built on what you write and starts once this brief is merged, so keep to the interface below exactly.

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

> **Streaming.** To **stream** a reply is to pass its text on piece by piece as the provider produces it, instead of all at once at the end. The call still blocks until the whole reply has arrived and still returns the whole `Response`, so everything that works from the whole reply (tool calls, token counts, the save, the summary, the budget) works as in stage two. The text function is the only addition. It receives the text of the reply's text blocks only, never reasoning or tool calls; the pieces of one reply, joined in order, are exactly its text; each piece is whole UTF-8 characters; and the backend calls it on the calling thread before `complete` returns. It is a parameter that may be empty rather than an argument with a default value, because a default argument on a virtual function is chosen by the caller's static type and not by the backend. The session passes a function only for the calls that play a turn, and only when a front-end is listening (section 15); a summary call is never streamed, since its text is the summary, not narration. When a reply is refused, or the backend fails part-way through it, some of its text may already have been passed on; the session then tells the front-end to discard that reply's text.

From section 15 (the front-end API), quoted. `engine serve` (BRIEF-S3-05) turns your listener's calls into these messages; this brief builds only the listener.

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

> **The provisional state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. The feed is **provisional** (D-043): it is unfiltered, meant for seeing the state in solo play, and stands only until stage four, when D-014 decides who may see what and replaces or filters it. It shows everything, including values the Storyteller keeps from the player, such as a non-player character's attitude to the player's character or the facts a character knows. A front-end must treat it as unstable: its shape may change at stage four without `protocol` changing.

> **Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).

**V5 check.** A V5 check reaches the listener as one applied action, with its normal and Hunger dice as two rolls with different tags and the script's result as it returned it, followed by one operation for each value it changed. **Opposite check.** A d20 attack reaches it the same way, with one roll of 20 sides. The session names no tag, field or value: they come from the ruleset.

## What is there now

After BRIEF-S3-01, `src/session/session.cpp` plays a turn in `Session::play_turn`. Read it before you start; these are the places you change:

- The seven notice texts are constants at the top (`kUnreachable`, `kRefused`, `kCutShort`, `kTooManyRefused`, `kTooManyCalls`, `kNotSummarised`, `kBudgetSpent`), pushed onto `turn.notices`, a `std::vector<std::string>`. `kUnreachable` is followed by the `ModelError`'s message.
- `summarise` makes the summary call with `model.complete(request, TextFunction{})`; a failed, refused or empty summary pushes `kNotSummarised`.
- The model loop counts `++turn.model_calls` before each call, then calls `model_->complete(request, TextFunction{})`. A `ModelError` pushes `kUnreachable` and ends the loop. By stop reason: `Refused` pushes `kRefused` and drops the reply's text; `Paused`, `MaxTokens` (which pushes `kCutShort`) and `ToolUse` keep it; `ToolUse` answers each tool call through `handle_call`, and too many rejected calls push `kTooManyRefused`.
- `handle_call` applies an `engine.set_value` call itself (one `Op`), or runs an action's script, keeping a copy of the store first (`Store before = c.store;`), and counts the call as applied or rejected. A `DiceError` from a script passes out of `play_turn`.
- The narration is the non-empty kept texts joined with a blank line (`"\n\n"`) and passed through `to_valid_utf8`.
- `context_budget` and `session_ceiling` are helpers in the same file.

Two places outside `src/session/` read `TurnResult::notices` and are yours for this change only: `print_turn` in `src/cli/console.cpp` (line 48 today: `for (const std::string& notice : turn.notices) out.line("[" + notice + "]");`) and the notices check in `src/cli/test_runner.cpp` (lines 223 to 226 today, which compares a test case's `notices`, a list of texts, with `result.notices`).

## Interfaces you must honour

In `include/engine/session.hpp`, add `#include <functional>` and `#include <string_view>`, and add these declarations before `TurnResult`, exactly:

```cpp
// What a notice is about (design section 15). A front-end decides what to do by the kind; the
// text is for showing and may be reworded.
enum class NoticeKind {
    Refused,           // the model refused; its reply is dropped
    CutShort,          // a reply hit the length limit; its text is kept
    ModelUnreachable,  // a model call failed
    TooManyRejected,   // more of the model's calls were rejected than the retry limit allows
    TooManyCalls,      // the turn reached its limit of model calls
    SummaryFailed,     // the summary call failed, was refused or gave no text
    BudgetSpent,       // the session's ceiling stopped a call
};

struct Notice {
    NoticeKind kind = NoticeKind::Refused;
    std::string text;  // for the player
    friend bool operator==(const Notice&, const Notice&) = default;
};

// An applied call to an action, as a listener is told of it.
struct AppliedAction {
    std::string name;               // the action's ID, such as "action.check"
    std::string args_json;          // the arguments exactly as the model gave them: a JSON object
    std::string result_json;        // exactly what the script returned, as JSON; "null" if nothing
    std::vector<RollRecord> rolls;  // every roll the call made, in the order rolled
};

// Told of a turn as it is played (design section 15). Any member may be left empty, and an empty
// one is never called. The session calls them on the thread that called play_turn, in the order
// things happen, before play_turn returns. None may throw: an exception from one passes out of
// play_turn and leaves the session unfit to play on.
struct TurnListener {
    // A summary call is about to be made, folding `turns` earlier turns into the summary.
    std::function<void(int turns)> on_summarising;
    // A piece of the text of reply number `reply` (the model calls that play the turn, from 1).
    // Never empty and always valid UTF-8; a reply's pieces, joined in order, are its text.
    std::function<void(int reply, std::string_view piece)> on_text;
    // Reply number `reply`, some of whose text was passed to on_text, has been dropped.
    std::function<void(int reply)> on_discard;
    // A call to an action was applied; each operation it applied follows through on_operation.
    std::function<void(const AppliedAction& action)> on_action;
    // An operation was applied to the store, and `now` is the value's contents after it. Feeds the
    // provisional state feed (design section 15), which is unfiltered and unstable: it stands only
    // until stage four, when it is replaced or filtered (D-014, D-043).
    std::function<void(const Op& op, const Value& now)> on_operation;
    // A notice, at the moment it is added to TurnResult::notices.
    std::function<void(const Notice& notice)> on_notice;
};
```

In `TurnResult`, change `notices` to:

```cpp
    std::vector<Notice> notices;            // engine messages for the player, in the order given
```

In `Session`, replace the declaration of `play_turn` and add `ceiling`:

```cpp
    // Plays one turn. `listener` is told of the turn as it is played; the session streams the
    // model's text only when `listener.on_text` is not empty.
    TurnResult play_turn(const std::string& player_input, const TurnListener& listener = {});

    // The ceiling on tokens per session in force: the option, else the experience's, else none.
    std::optional<std::int64_t> ceiling() const;
```

Nothing else in the header changes. `play_turn` is not virtual, so its default argument is safe.

## What to build

### 1. Notice kinds

Every place that pushes a notice pushes a `Notice` with its kind: `kRefused` is `Refused`, `kCutShort` is `CutShort`, `kUnreachable` followed by the reason is `ModelUnreachable`, `kTooManyRefused` is `TooManyRejected`, `kTooManyCalls` is `TooManyCalls`, `kNotSummarised` is `SummaryFailed`, and `kBudgetSpent` is `BudgetSpent`. The texts do not change. Push them through one helper that also calls `listener.on_notice`, so the two can never differ.

The names the API sends for the kinds (`refused`, `cut_short` and so on) belong to `engine serve` (BRIEF-S3-05), not to the session.

### 2. Streaming the text

For each model call that plays the turn, if `listener.on_text` is not empty, pass `complete` a function that, for each piece, runs it through `to_valid_utf8`, and if the result is not empty calls `listener.on_text(reply, piece)`, where `reply` is `turn.model_calls` after it was counted for this call. Note whether any piece was passed for this reply. If `listener.on_text` is empty, pass `TextFunction{}` as today, so that a backend that can stream does not (the Anthropic backend then makes its whole-reply call). The summary call always gets `TextFunction{}`: its text is the summary, not narration. Remove BRIEF-S3-01's comment.

Running each piece through `to_valid_utf8` keeps the pieces in step with the narration: a backend's pieces are whole UTF-8 characters (section 11), so the pieces of a reply, cleaned and joined, are the reply's text cleaned, exactly as it goes into the narration.

### 3. Discarding

When a reply is dropped after some of its text was passed to `on_text`, call `listener.on_discard(reply)` before the notice that says why. That is two cases: the reply's stop reason is `Refused` (then the `Refused` notice follows), and `complete` threw `ModelError` (then the `ModelUnreachable` notice follows). If no piece of the reply was passed, no discard is sent. A reply that is kept (finished, paused, cut short, or asking for tool calls) is never discarded. When `play_turn` itself throws (a `DiceError`, a `SaveError`, or an exception from a listener), nothing more is sent; `engine serve` reports the failure.

### 4. Actions and operations

In `handle_call`:

- An `engine.set_value` call that is applied calls `listener.on_operation(op, now)` once, where `now` is the value's contents in the store after `apply`. It is not an action, so `on_action` is not called.
- A call to an action whose script ran and was applied (the outcome is `ok`, after the check for text that is not valid UTF-8) calls `listener.on_action` once, with the action's ID, the call's `args_json` unchanged, the outcome's `result_json` and its rolls (with their tags already made valid UTF-8, as today), and then `listener.on_operation` once for each operation in `outcome.ops`, in order. For each, `now` is read from the copy of the store made before the run (`before`), with the call's operations applied to it in order up to and including that one, so that two operations on one value report the value after each. Those operations applied to that same store once already, so applying them again cannot fail; if one does, throw `std::logic_error`, since it is a bug.
- A rejected call (an unknown action, bad arguments, a script error, text that is not valid UTF-8, or a rejected `engine.set_value`) calls nothing.

Make the copy only as today; when `on_operation` is empty, do no extra work.

### 5. The summary call

When a turn folds turns into the summary and the summary call is made (that is, the session has chosen turns to fold and the ceiling is not spent), call `listener.on_summarising(chosen)` just before the call, with the number of turns chosen. If the call fails, the `SummaryFailed` notice follows, as today.

### 6. The ceiling

`Session::ceiling()` returns what the `session_ceiling` helper returns for the session's options and game.

### 7. The two places in `src/cli/`

- `print_turn` prints each notice's `text` in square brackets, as it prints the string today. What `play` prints does not change.
- The notices check in `test_runner.cpp` compares the test case's list of texts with the texts of `result.notices`, in order, and prints them as it does today. A test case still lists notice texts only, and what `engine test` prints does not change.

Change nothing else in `src/cli/`; the rest of it belongs to BRIEF-S3-05.

## Tests

Keep every existing test. In `tests/session/turn_tests.cpp` and `tests/session/context_tests.cpp`, each check that compares `turn.notices` with a list of strings now compares it with a list of `Notice` values, kind and text, so that every existing notice check also checks its kind.

Add `tests/session/listener_tests.cpp` (CTest name `session_listener`, label `session`), using `support.hpp` and the fixtures in `tests/session/fixtures/` (you may add a fixture there if none has what a case needs). Write a listener that records every call as one line of text, such as `text 1 "Marcus "` or `discard 1`, and compare the whole list. A backend written in the test may stand in for the scripted one where a case needs it, for example to throw `ModelError` after passing two pieces, or to record whether each call was given a function. Cover:

1. **Nothing changes without a listener.** The same turns played with no listener and with a listener whose every member is set give equal `TurnResult` values (narration, notices, call results and every count) and the same store digest.
2. **Pieces.** A finished reply `Marcus turns the letter over.` gives `on_text(1, …)` with the five pieces the scripted backend makes; joined, they are the narration. A reply asking for a tool call with text `You knock. `, then a finished reply `The door opens.`, gives reply 1's pieces, then the call's messages, then reply 2's pieces; no piece is empty.
3. **Order of a full turn.** A turn whose first reply calls a fixture action that rolls dice and changes two values (one of them twice, if the fixture allows), and an `engine.set_value`, then narrates: exactly one `on_action` with the name, the model's `args_json` byte for byte (write it with spaces in it), the script's `result_json` and the rolls; then one `on_operation` per operation in order, each with the value after it; then one `on_operation` for the direct write; then the narration's pieces. A call to an unknown action, one with bad arguments, and one whose script fails send nothing.
4. **Refused.** A refused reply with text gives its pieces, `discard 1`, then the `Refused` notice; its text is not in the narration. A refused reply with no text gives no discard.
5. **Failed part-way.** A backend that passes two pieces and then throws `ModelError("connection dropped")`: the pieces, `discard 1`, then the notice `{ModelUnreachable, "The Storyteller could not be reached: connection dropped"}`. One that throws before passing anything gives no discard.
6. **Kept replies.** A reply cut short gives its pieces then the `CutShort` notice, and no discard; a paused reply then a finished one gives reply 1's pieces and reply 2's, and no discard.
7. **The summary call.** A turn that folds (use the ways `context_tests.cpp` forces a fold) calls `on_summarising` with the number of turns folded before any other call; the summary call is given an empty function and every call that plays the turn is given one; a summary that fails gives the `SummaryFailed` notice after `on_summarising` and before reply 1's pieces.
8. **Every notice kind.** Each of the seven kinds, provoked in a turn, gives a `Notice` with that kind and its fixed text, through `on_notice` in the same order as in `TurnResult::notices`; with the ceiling spent, no call is made and nothing reaches `on_text`.
9. **No `on_text`.** A listener with every member set except `on_text` gives the backend an empty function for every call, and never calls `on_discard`.
10. **`ceiling()`.** No ceiling anywhere gives none; the experience's ceiling; the option's value when both are set.

Register the new test in `tests/session/CMakeLists.txt` and add it to the list of tests given `SESSION_TEST_TMP`. No test makes a network call.

## Files you may create or change

`include/engine/session.hpp`; everything under `src/session/` and `tests/session/`; and, for step 7 only, `print_turn` in `src/cli/console.cpp` and the notices check in `src/cli/test_runner.cpp`. Nothing else: not `src/model/`, which BRIEF-S3-03 is changing at the same time.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
```

Both builds print a line that starts `100% tests passed`. The full run passes every test that passed before your change, plus `session_listener`. `engine test` prints exactly what it printed before, which is the content of `tests/acceptance/expected_test_output.txt` (the acceptance test `sample_tests_pass` checks it):

```
PASS rules/tests/check_rolls.toml (state 1fd66733fb224052)
PASS rules/tests/damage.toml (state ef2683691eac8895)
PASS rules/tests/hunger.toml (state 2340530986fb5f61)
PASS scenes/tests/bad_arguments.toml (state 1fd66733fb224052)
PASS scenes/tests/gate_guard.toml (state bcf28254bd24a009)
PASS scenes/tests/long_session.toml (state 31f7add2ec68406a)
PASS scenes/tests/session_ceiling.toml (state b6bf1476409142f9)
PASS scenes/tests/social_conflict.toml (state b752d12e5403cde6)
8 tests: 8 passed, 0 failed
```

## Out of scope

- `engine serve`, the API's messages and the names of the notice kinds on the wire (BRIEF-S3-05).
- Any change to what `play` or `engine test` print, or to the test-case format.
- The Anthropic backend's stream (BRIEF-S3-03); you test with the scripted backend and backends written in the test.
- Cancelling a turn, and any change to the turn's rules, its limits, folding or the ceiling.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The final text of the declarations you added to `include/engine/session.hpp`.
4. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
