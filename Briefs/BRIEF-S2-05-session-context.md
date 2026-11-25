Revision: 4

# BRIEF-S2-05: Context and cost in the session

## Goal

Change how the session builds what it sends the model, so that a long session stays within a token budget without losing anything exact. The context gets a fixed layout: unchanging material first, then the scene and a running summary, then the current state, then a window of recent turns kept word for word. When the context would pass its budget, one extra model call folds the oldest turns into the summary. The session adds up the tokens every call uses, stops calling the model at an optional ceiling, and keeps the summary and the total in the save so a resumed session carries on exactly.

## Where this brief sits

Phase 2 of stage two. It starts when BRIEF-S2-02 (budget settings in `Game`) and BRIEF-S2-03 (summary and usage records in the save) are merged. Nothing runs in parallel with it. BRIEF-S2-06 (command line) uses your work.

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

The design's section 14, quoted in full up to its part on caching, which another brief has built inside the Anthropic backend:

> ## 14. Context and cost
>
> Rests on: R-2, R-7, D-012, D-031, D-032, D-034, D-035.
>
> The **context** is everything the engine sends the model in one call: standing instructions, the actions the model may call, and the story so far. A model accepts only so much context per call, and every token in it is paid for on every call, so a long session cannot simply send everything. This section describes how the engine keeps the context within a **budget** (a limit, counted in tokens) without letting anything exact slip.
>
> **The layout.** The engine assembles the context in a fixed order, from the material that never changes to the material that changes every turn:
>
> 1. **Unchanging material:** the standing instructions to the Storyteller, the definitions of the actions it may call, and the **starting state**: every entity as it stood when the session began, the setting's facts among them (D-034). These do not change during a session.
> 2. **The scene and the summary:** the current scene, and a running **summary**: a short account, in the model's own words, of the story from turns that are no longer sent in full.
> 3. **The state snapshot:** every value that now differs from the starting state, written out by the engine afresh at the start of every turn from the entity store (section 8); each replaces the starting value it names (D-034). It is not written by the model.
> 4. **The recent turns:** the last few turns, word for word (the player's text and the narration), then the player's new input.
>
> The context is assembled once at the start of a turn and stays the same for every call within that turn; outcomes during the turn reach the model through tool results, as in stage one (section 10). The system text carries only the unchanging material, and everything from the scene onwards comes after it.
>
> **The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model through the starting state or, once it has changed, through the state snapshot. The standing instructions tell the Storyteller that a value in the state snapshot replaces the starting value it names, and that the starting state and the snapshot win wherever the summary disagrees with them (D-034).
>
> **Measuring size.** The engine does not count tokens itself. Each `Response` already reports the tokens the call used (section 11). The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. This needs no tokeniser (the provider's own rule for splitting text into tokens) and no second call to the provider. The scripted backend reports token counts too, so a test of the budget is repeatable with no network.
>
> **The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035) and no ceiling per session, and either can be overridden when the program is started:
>
> - a **context budget per call**: when the context would pass it, old turns are folded into the summary;
> - an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, summary calls included, and is kept in the save so that the ceiling still holds after a resume.
>
> ```toml
> # experience.toml (illustrative only; the key names are settled in the stage-two brief)
> [budget]
> context_tokens = 60000      # per call: past this, the oldest turns are folded into the summary
> session_tokens = 2000000    # optional: past this, the engine stops calling the model
> ```
>

From section 10, the turn loop the session already runs (unchanged): the engine sends the model the situation and the actions available; the model replies with narration, tool calls or both; each call is checked, run, applied and logged; the outcome goes back to the model, and this repeats until the model has no more calls, within a retry limit and a limit on model calls per turn.

From the decision log, the choices behind the section: the summary carries only story, because state stays exact in the snapshot (D-012); size is measured from what the provider reports plus a cautious estimate, so a call can overshoot the budget by a small margin and there is no hard guarantee (D-031); caching is the Anthropic backend's own business, which is why the system text must hold only material that never changes during a session (D-032).

## Interfaces you must honour

The headers you use and must not change: `model.hpp` (`Request`, `Response`, `Message`, `ModelBackend`; `Response::input_tokens` is the whole prompt, cached tokens included, and `output_tokens` the reply), `scripted_backend.hpp`, `store.hpp`, `script_host.hpp`, `dice.hpp`. Two headers changed in phase 1 of stage two:

- `game.hpp` now has `inline constexpr std::int64_t kDefaultContextTokens = 60000;`, a `struct Budget { std::optional<std::int64_t> context_tokens; std::optional<std::int64_t> session_tokens; };` and a `Budget budget;` member of `Game`, read from `experience.toml`'s `[budget]` table.
- `save.hpp` now has `RecordType::Summary` and `RecordType::Usage`, and `LogRecord` has `int folded` (Summary: how many turns, from the session's first, the summary now covers), `bool summary_call` (Usage) and `std::int64_t input_tokens`, `output_tokens` (Usage). A Summary record's `text` is the whole summary as it now stands.

Read both headers as merged before you start.

`include/engine/session.hpp` is yours in stage two. Change it as follows, keeping everything not mentioned exactly as it is (add `<cstdint>` to the includes):

```cpp
struct SessionOptions {
    std::string start_scene;    // empty: the game's start scene
    int max_tokens = 4096;      // the fixed limit on each model call's reply
    int retry_limit = 3;        // rejected or failed tool calls allowed in one turn
    int max_model_calls = 8;    // model calls allowed in one turn, not counting a summary call
    std::optional<std::int64_t> context_tokens;  // overrides Game::budget; at least 1000
    std::optional<std::int64_t> session_tokens;  // overrides Game::budget; at least 1
    int summary_max_tokens = 1024;               // the limit on a summary call's reply
};

struct TurnResult {
    std::string narration;                  // for the player
    std::vector<std::string> notices;       // engine messages for the player
    std::vector<std::string> call_results;  // the content of every ToolResult this turn, in order
    int applied_calls = 0;
    int rejected_calls = 0;
    int model_calls = 0;                    // calls that played the turn, not counting a summary call
    bool summary_call = false;              // a summary call was made at the start of this turn, whatever came of it
    int folded_turns = 0;                   // turns folded into the summary at the start of this turn
    std::int64_t context_estimate = 0;      // the estimate for this turn's context, after any folding
    std::int64_t tokens_used = 0;           // input plus output of every call this turn, summary call included
    bool budget_spent = false;              // the session's ceiling stopped a call this turn
};
```

`Session` gains two public members:

```cpp
    const std::string& summary() const;    // the running summary; empty until the first fold
    std::int64_t tokens_used() const;      // input plus output of every call in the session, across resumes
```

and these private members after the existing ones (the stage-one private section said there was no room for more; stage two makes the room):

```cpp
    std::string system_;                    // the unchanging system text, built once per session
    std::string summary_;
    std::size_t folded_ = 0;                // turns of transcript_ the summary covers, from the first
    std::int64_t tokens_total_ = 0;
    std::optional<std::int64_t> last_reported_;  // input + output of the last call that played a turn
    std::size_t last_prefix_bytes_ = 0;     // size of the last turn's scene, summary and state block
```

The constructors' and `resume`'s signatures do not change. Options are checked as today, plus: `context_tokens` below 1000, `session_tokens` below 1 or `summary_max_tokens` below 1 throws `std::invalid_argument` with a message in the existing style, for example `context_tokens must be at least 1000, not 999`.

## What to build

All in `src/session/`. The budget in force is `opts.context_tokens`, else `game.budget.context_tokens`, else `kDefaultContextTokens`. The ceiling is `opts.session_tokens`, else `game.budget.session_tokens`, else none.

### 1. The layout

D-012 puts "setting facts" in the unchanging part and "a snapshot of current state" later, but the engine knows nothing of any rules system, so it cannot tell a setting fact from any other entity. The decision log settles it (D-034): the unchanging part holds every entity as it stood when the session began (the game's initial state), and the state snapshot lists only the values that differ from that now. This is exact, the same for any rules system, and caches the whole setting; the model reads the snapshot as overriding the start, and the standing instructions say so.

**System text** (`Request::system`), built once when the session is made or resumed and the same, byte for byte, for every call in the session:

```
<game.storyteller>

## The setting when the session began
<id>.<value> = <to_display(value)>      one line per value of every entity in Game::entities, by ID then value name

## How to act
<the existing "How to act" text> The state given at the start of each turn replaces any value above that it names, and the story so far is a summary in your own words: where it disagrees with the state, the state is right.
```

**The tools** are built as today (`tool_defs`), and are the same for every call.

**The turn's opening block**, built once at the start of each turn and the same for every call within that turn:

```
## Current scene: <scene ID>
<the scene entity's values, one line each, as today>

## The story so far
<summary_, or "(Nothing yet: every earlier turn follows in full.)">

## The state now
<id>.<value> = <to_display(value)>      one line for each value that differs from Game::entities, by ID then value name
```

If nothing has changed yet, the last section holds `(Nothing has changed since the session began.)`.

**The messages**: for each turn in the window (the turns of `transcript_` from index `folded_` onwards), a user message with the player's text and an assistant message with the narration (or `(no narration)`), as today; then a user message with the player's new input. The opening block goes in as the **first** `TextBlock` of the first user message, before that message's own text, so that the messages still alternate user and assistant.

Within a turn, the system text, the tools and the opening block do not change; outcomes reach the model through tool results, as today.

### 2. Measuring size

`est(text)` is the number of bytes of `text` divided by 3, rounded up. (Ordinary English averages nearer four bytes a token, so this errs on the large side, which is what "cautious" means here.)

At the start of each turn, before any call, the session works out `E`, its estimate of the turn's context:

- If `last_reported_` is set: `E = *last_reported_ + est(player input) + max(0, est(opening block) - est of the previous turn's opening block)` (keep `last_prefix_bytes_` for this). The last reported figure already holds the previous turn's whole context and reply; the tool exchanges it also held are not sent again, so the figure errs on the large side. After a turn that made no call (its call threw `ModelError`, or the ceiling stopped it), `last_reported_` is still an earlier turn's figure, so that turn's player text and `(no narration)` are not counted, and the estimate runs short by their estimates. That is within D-031's small margin.
- Otherwise (the first turn of a session, or a resumed save with no record of a call that played a turn): `E = est(system text) + est of every message's text + 50 for each tool + est of each tool's name and description`.

### 3. Folding

If `E` is above the budget and the window holds more than 2 turns, choose turns to fold: take the oldest turn of the window, subtract `est(player text) + est(narration)` from `E`, and repeat while `E` is still above three quarters of the budget and more than 2 turns would remain. The window never shrinks below the 2 most recent earlier turns.

If at least one turn was chosen, make **one summary call** before the turn's first call, and set `TurnResult::summary_call` (unless the ceiling in part 4 stops the call):

- `system` and `tools`: the session's system text and tools, unchanged (so the cached prefix is the same as for every other call).
- `messages`: one user message with one text block:

  ```
  Fold the turns below into the story so far. Write the new story so far in a few short paragraphs, in the past tense: who did what, what was agreed, promised, learned or left unresolved. Leave out dice, numbers and any value the engine keeps in the state; they are given to you exactly every turn. Do not call any tool. Reply with the new story so far and nothing else.

  ## The story so far
  <summary_, or "(Nothing yet.)">

  ## The turns to fold
  ### Turn <k>
  Player: <player text>
  Storyteller: <narration, or "(no narration)">
  ...
  ```

  where `<k>` counts turns from 1 at the session's start.
- `max_tokens`: `opts.summary_max_tokens`.

The reply's text blocks, joined with nothing between them and made valid UTF-8 as narration is, are the new summary; any tool calls in the reply are ignored. If the call throws `ModelError`, the reply is `Refused`, or its text is empty, nothing is folded: add the notice `The story so far could not be summarised; earlier turns are sent in full this turn.` and play the turn with the window as it was. Otherwise set `summary_` to the new text, add the number of turns folded to `folded_`, append a Summary record (`folded` = the new `folded_`, `text` = the new summary) if saving, set `TurnResult::folded_turns`, and lower `E` by the folded turns' estimates and raise it by `est(new summary) - est(old summary)`.

Set `TurnResult::context_estimate` to `E`. The summary call does not count towards `max_model_calls` or `model_calls`.

### 4. Counting tokens and the ceiling

After every call that returns a `Response` (summary calls included, refused replies included), add `input_tokens + output_tokens` to `tokens_total_` and to `TurnResult::tokens_used`, and, if saving, append a Usage record (`summary_call` set for a summary call) straight away. After a call that played the turn, set `last_reported_` to that call's `input_tokens + output_tokens`.

Before every call (summary calls included), if there is a ceiling and `tokens_total_` has reached it, make no call: add the notice `The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.`, set `budget_spent`, and end the turn as a turn whose model loop ended (the narration is whatever was kept so far, possibly empty; the Narration record and the snapshot are written as today). Every later turn of the session ends the same way at once, until it is resumed with a higher ceiling.

### 5. Saving and resuming

The order of records in a turn is: Player; then, if there was a summary call, its Usage and, if it succeeded, the Summary; then, for each call that played the turn, its Usage record followed by the Roll and Op records of the tool calls in its reply; then Narration. The snapshot is written after the turn, as today.

`resume` replays Op and Roll records exactly as today, and also: sets `summary_` and `folded_` from the last Summary record; adds up every Usage record into `tokens_total_`; and sets `last_reported_` from the last Usage record whose `summary_call` is false. If a Summary record's `folded` is larger than the number of turns that started before it (Player records), throw `SaveError("the save does not replay: log line <n>: the summary covers <f> turns, but only <t> came before it")`. A stage-one save has neither record and resumes with no summary and a total of 0.

### 6. What does not change

Tool-call checking, running scripts, `engine.set_value`, logging rolls and operations, the retry and call limits, refusals, pauses, UTF-8 handling, the start and resume checks, and every existing message stay exactly as they are.

**V5 check.** In a long V5 session, Hunger and the Health and Willpower damage values change through actions; each change shows in "The state now" every turn, exactly, however long ago it happened, while the summary carries the story around it. **Opposite check.** A d20 session's hit points and spell slots appear in the same place in the same way; nothing in this brief names any rules system.

## Tests (`tests/session/`, label `session`)

Use `ScriptedBackend` with replies that carry `input_tokens` and `output_tokens`, and the existing fixtures (add small ones under `tests/session/fixtures/` as needed). Cover at least:

- **The layout.** The system text is identical in every request of a five-turn session, including after state changes, and holds the game's initial values; the opening block is the first text block of the first user message; "The state now" lists exactly the values that changed, by ID then name; the opening block is identical for every call within a turn.
- **No folding under budget.** Small token counts: no summary call, the window holds every turn.
- **Folding.** A small `context_tokens` (for example 1000) and replies whose reported tokens pass it: the next turn makes exactly one summary call first, with the request shown above (check its text), folds the expected number of turns, keeps at least 2, sets `summary_call`, `folded_turns` and `context_estimate`, and the turn's own request then holds the new summary and only the window's turns.
- **A failed summary.** A summary reply that is refused, one with no text, and one that throws (`ScriptedBackend` with no reply left does): the notice, `summary_call` set, nothing folded, and the turn still played.
- **The estimate.** The first-turn estimate from the bytes of the request; a later turn's estimate from the last reported figure; `context_estimate` stays at or under the budget after a fold that leaves more than 2 turns in the window and grows the summary's estimate by no more than a quarter of the budget: such a fold stopped only once `E` was at most three quarters of the budget, and then the summary's growth is added. A fold that stops at the 2-turn floor can leave the estimate above the budget.
- **The ceiling.** `session_tokens` set: the call that would pass it is still made, the next one is not; the notice, `budget_spent`, `tokens_used()`; later turns end at once; summary calls count and are stopped too.
- **Save and resume.** With seeded dice: play turns that fold at least twice, stop, resume, play more; the summary, `tokens_used()`, the window and the final digest match an uninterrupted run exactly, and no summary call is made on resume. Resume with a higher `session_tokens` continues a session stopped by its ceiling. A hand-edited Summary record covering too many turns gives the replay error.
- **Overrides.** `SessionOptions::context_tokens` beats `Game::budget`, which beats the default; the three option checks.
- **Unchanged behaviour.** Every existing session test still passes, changed only where the new layout or the new Usage and Summary records move what it looked for.

## Files you may create or change

`include/engine/session.hpp`, `src/session/**` and `tests/session/**`. Also, because the layout moves the scene and the state out of the system text, you may change exactly two assertions in the command line's tests and nothing else there:

- `tests/cli/test_case_tests.cpp`, the check `contains(r.system, std::string("\n## Current scene: ") + e.scene + "\n")`: look for `"## Current scene: <scene>\n"` in the first text block of the request's first user message instead. The opening block begins with that heading, so no line break comes before it.
- `tests/cli/console_tests.cpp`, the check `contains(r.system, "\ncharacter.marcus.hunger = 3\n")`: look for it in the request's first user message instead.

## Commands that prove the work is done

On each platform:

```
cmake --build build
ctest --test-dir build --output-on-failure
```

It prints a line that starts `100% tests passed`. All tests must pass: the acceptance tests run the sample experience through your session.

## Out of scope

- Test-case keys for token counts and summaries, launch options, and printing anything (BRIEF-S2-06).
- Caching, which the Anthropic backend already does on its own (BRIEF-S2-04).
- Folding in the middle of a turn, a hard guarantee on any call's size, counting tokens exactly, and any tokeniser.
- Who may see the summary in group play (stage 4).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
