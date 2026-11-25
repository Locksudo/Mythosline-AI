Revision: 4

# BRIEF-S2-06: Budgets, token counts and summaries at the command line

## Goal

Bring stage two's context and cost work to the `engine` program, in three parts:

1. **Test cases** that give the scripted backend token counts and summary replies, set the two budget numbers, check folding and the session's ceiling, and continue a session from its save part way through. This is what lets the sample experience prove stage two with no network.
2. **Two launch options for `play`**, `--context-tokens` and `--session-tokens`, which override the experience's budget numbers, including when a saved session is continued.
3. **A line at the end of `play`** that shows what the Anthropic backend reported over the run, cached tokens included, so a person can see caching work.

## Where this brief sits

Phase 3 of stage two. It starts when BRIEF-S2-04 (Anthropic caching and token counts) and BRIEF-S2-05 (context and cost in the session) are merged. Nothing runs in parallel with it. BRIEF-S2-07 (acceptance) uses your work: it writes the sample's long-session test cases in the format you add, and its live check reads the line you print.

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

From the design's section 14, quoted:

> **The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035) and no ceiling per session, and either can be overridden when the program is started:
>
> - a **context budget per call**: when the context would pass it, old turns are folded into the summary;
> - an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, summary calls included, and is kept in the save so that the ceiling still holds after a resume.

> The scripted backend reports token counts too, so a test of the budget is repeatable with no network.

From section 12 (determinism and testing), quoted:

> A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network.

From section 13, quoted: "The program exits with code zero only if there were no problems, so another program or agent can rely on it."

The second and third "Done when" conditions of stage two (quoted in the background above) are proved by test cases written in the format this brief adds; the fourth is proved by hand with the line this brief prints.

## Interfaces you must honour

Read these as merged before you start; you use them and must not change them:

- `include/engine/session.hpp` (BRIEF-S2-05). `SessionOptions` has `std::optional<std::int64_t> context_tokens` (at least 1000) and `session_tokens` (at least 1), which override `Game::budget`. `TurnResult` has `bool summary_call` (a summary call was made at the start of the turn, whatever came of it), `int folded_turns`, `std::int64_t context_estimate`, `std::int64_t tokens_used` and `bool budget_spent`. `Session` has `const std::string& summary() const` and `std::int64_t tokens_used() const`. `Session::resume(game, model, save_dir, SessionOptions opts = {})` takes options. The session's notices (the spent budget, a summary that failed) arrive in `TurnResult::notices` like every other notice.
- `include/engine/anthropic_backend.hpp` (BRIEF-S2-04). `struct AnthropicUsage { int calls; std::int64_t input_tokens, cache_write_tokens, cache_read_tokens, output_tokens; }` and `const AnthropicUsage& AnthropicBackend::usage() const`. `AnthropicUsage::input_tokens` is only the part of the prompt not read from or written to the cache. In a build with `ENGINE_ANTHROPIC=OFF` the tally is all zeros.
- `include/engine/game.hpp` (BRIEF-S2-02): `kDefaultContextTokens` and `Game::budget`.
- `include/engine/scripted_backend.hpp` (frozen): `push`, `remaining`, `requests`, `complete`. It answers requests strictly in the order replies were pushed.
- `Response::input_tokens` and `output_tokens` are `int`.

Everything in `src/cli/` is yours, including its private headers `cli.hpp` and `test_case.hpp`.

## What to build

### 1. The test-case format (`src/cli/test_case.*`, `src/cli/test_runner.cpp`)

Every existing key keeps its meaning and its messages. Add these keys. A whole number is read the way `seed` is read today (`read_value` with an integer declaration and the range given here, the problem's message prefixed with the key and `: `), so the messages match the rest of the format.

**At the top level:**

| Key | Value | Meaning |
|---|---|---|
| `context_tokens` | whole number, 1000 to 9223372036854775807 | `SessionOptions::context_tokens` for this test case's session |
| `session_tokens` | whole number, 1 to 9223372036854775807 | `SessionOptions::session_tokens` |
| `context_at_most` | whole number, 0 to 9223372036854775807 | Every turn's `TurnResult::context_estimate` must be at most this. Not checked when left out. See D-036 below. |

Stage two is done when a scripted long session "keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036)". That estimate is `context_estimate`, so the long session's test case sets `context_at_most` to its budget. What a scripted session cannot show (the growth from tool calls within a turn, and the distance between the estimate and the provider's count) is left to the live check, which prints the real figures. `context_at_most` therefore checks the estimate, not the requests the scripted backend received.

**In each element of `model`** (a canned reply):

| Key | Value | Meaning |
|---|---|---|
| `input_tokens` | whole number, 0 to 2147483647; default 0 | `Response::input_tokens` of the reply |
| `output_tokens` | whole number, 0 to 2147483647; default 0 | `Response::output_tokens` |

**In each `[[turn]]`:**

| Key | Value | Meaning |
|---|---|---|
| `summary` | a table with any of `text`, `input_tokens`, `output_tokens`, `stop` | The canned reply to the summary call the engine makes at the start of this turn. The keys mean what they mean in a `model` reply; any other key (`call` included) is `unknown key '<key>'`. Not a table: `'summary' must be a table`. |
| `folded` | whole number, 0 to 2147483647 | The number of turns the engine must fold into the summary at the start of this turn (`TurnResult::folded_turns`). Not checked when left out. |
| `notices` | array of strings | The turn's notices (`TurnResult::notices`), exactly and in order. Not checked when left out. |
| `budget_spent` | boolean; default false | Whether the session's ceiling stops a call in this turn (`TurnResult::budget_spent`). Always checked. Read as other booleans are, with the existing message for a wrong type. |
| `resume` | `true`, or a table with either or both of `context_tokens` and `session_tokens` | Before this turn, end the session and continue it from its save, with the test case's options, any key in the table replacing the test case's own. |

Rules the reader checks, each a problem at the key named:

- `model` may be left out, or be an empty array, only in a turn with `budget_spent = true`. Otherwise the existing messages stand (`missing key 'model'`, `'model' must hold at least one reply`).
- `resume`: `'resume' must be true or a table` for anything else (`false` included); `'resume' cannot be given on the first turn`; and, if the test case has `dice` instead of `seed`, `'resume' needs 'seed': a save keeps only seeded dice`. The table's keys are read and checked as the top-level keys are; any other key is `unknown key '<key>'`.

**Running a test case** (`run_test_case`):

- The session's options are the test case's `start`, `context_tokens` and `session_tokens`.
- In each turn, push the `summary` reply first, if there is one, then the `model` replies. The count of replies pushed includes the summary reply.
- If any turn has `resume`, the session is played with a save. Make a new, empty directory for it under `std::filesystem::temp_directory_path()`, named `engine-test-` followed by 16 hexadecimal digits from `std::random_device` (the command-line program may read the environment and a random source here, outside the turn logic). Pass it to the session as its save directory, and remove it and everything in it when the test case ends, passed or failed, ignoring any error in the removal. If it cannot be made, the test fails at line 1, column 1 of its file with `could not make a save directory for the test: <reason>`.
- Before a turn with `resume`: note `summary()` and `tokens_used()`, destroy the session, and make it again with `Session::resume` on the same save directory and backend, with the options described above. If `resume` throws, the test fails at the turn with `turn <k>: <message>` and stops. Then, if the summary read back differs from the one noted: `turn <k>: the summary read back from the save differs from the one written`; if the total differs: `turn <k>: the token total read back from the save is <a>, not <b>`. Either stops the test.
- After each turn, check in this order:
  1. The summary call. A `summary` reply given and `summary_call` false: `turn <k>: the test gives a summary reply, but the engine made no summary call`. No `summary` reply and `summary_call` true: `turn <k>: the engine made a summary call, but the test gives no summary reply`.
  2. The ceiling. `budget_spent` true and not expected: `turn <k>: the session's model budget was spent`. Expected and false: `turn <k>: expected the session's model budget to be spent`.
  3. The existing checks of replies left over or missing, with their messages.
  4. `folded`, if given and different: `turn <k>: expected <n> turns folded into the summary, got <m>` (with `1 turn` for one).
  5. `context_at_most`, if given and passed: `turn <k>: the estimated context is <e> tokens, more than the test's context_at_most of <n>`.
  6. `notices`, if given and different: `turn <k>: expected the notices <want>, got <got>`, each list written as a JSON array.
  7. The existing `results` checks.

  A failure in checks 1 to 3 stops the test after this turn's checks, and only the first of them that fails is reported, since the later ones would only repeat it at one remove (the scripted backend answers in order, so a missing or unexpected summary call shifts every reply after it). Failures in checks 4 to 7 do not stop the test.

Everything else about running a test case, `[expect]`, the `PASS` and `FAIL` lines, the summary line and `--stats`, stays exactly as it is.

### 2. The launch options (`src/cli/main.cpp`, `src/cli/console.cpp`, `cli.hpp`)

`engine play` takes two more options:

```
engine play <experience> --save <directory> [--seed <n>] [--model <id>] [--context-tokens <n>] [--session-tokens <n>]
```

- `--context-tokens <n>`: digits only, a whole number from 1000 to 9223372036854775807. Otherwise the usage error `'--context-tokens' needs a whole number from 1000 to 9223372036854775807, not '<text>'`.
- `--session-tokens <n>`: digits only, from 1 to 9223372036854775807. Otherwise `'--session-tokens' needs a whole number from 1 to 9223372036854775807, not '<text>'`.
- Both are play options only; given to `validate` or `test`, they are the existing `unknown option` error. Given twice, the existing `is given twice` error.

`PlayOptions` gains `std::optional<std::int64_t> context_tokens` and `session_tokens`. `play_session` passes them in `SessionOptions` both to a new session and to `Session::resume` (which today gets no options), so a session stopped by its ceiling continues when the program is started again with a higher `--session-tokens`. The console prints the session's notices as it does today (`[<notice>]`), which is how the player is told the budget is spent; nothing else in a turn's output changes.

Update `--help`: the play usage line above, and one line for each option in the list, aligned with the others (widen the column for all of them if needed), for example:

```
--context-tokens <n>  the context budget per model call, in tokens (default: the experience's, else 60000)
--session-tokens <n>  the most tokens a session may use (default: the experience's, else no limit)
```

Print the default from `kDefaultContextTokens` (60,000, D-035), not a literal, so the help text and the engine cannot disagree.

### 3. The line at the end of play (`src/cli/console.cpp`, `cli.hpp`)

Add to `cli.hpp`:

```cpp
// "Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it),
// <output> output tokens." on one line, with "1 call" for one; <input> is the whole prompt, so the sum
// of the tally's input_tokens, cache_write_tokens and cache_read_tokens.
std::string usage_line(const AnthropicUsage& usage);
```

In `run_play`, after `play_session` returns, whatever it returns, print `usage_line(backend.usage())` if at least one call was made. It goes to standard output, like everything else play prints. The API key is never printed.

**V5 check and opposite check.** Nothing here names a rules system: a d20 experience's test cases use the same keys, and its sessions take the same options.

## Tests (`tests/cli/`, label `cli`)

Add fixtures under `tests/cli/fixtures/` as needed (a small experience of its own is simplest, so the `good` fixture's existing expected outputs do not move), and cover at least:

- **Replies.** `input_tokens` and `output_tokens` reach the `Response`s the scripted backend returns; left out, both are 0. The summary reply is pushed before the turn's replies and answers the summary call.
- **Overrides.** A test case's `context_tokens` makes a session fold that would not fold under the experience's budget; `session_tokens` stops it.
- **Each check after a turn**, passing and failing, with its exact message: a summary call made and not given, given and not made, the ceiling spent unexpectedly and not spent when expected, `folded` different, an estimate over `context_at_most`, and `notices` different (the spent-budget notice among them).
- **Resume.** A test case that folds, resumes part way with a raised `session_tokens`, and passes, with the save directory gone afterwards. A failure that stops a test after a resume still removes the directory.
- **Reader problems.** Every new message above, at its file, line and column, through `engine test` with expected output files, as the existing `cli_test` entries do (`engine validate` never reads a test case's keys).
- **Play options.** Each usage error, with expected standard error and the save directory not made; a play option given to `test` is an unknown option. In the console tests (scripted backend): `--session-tokens` reaches a new session and stops it with the notice; a session stopped by its ceiling, continued with a higher one, plays on; `--context-tokens` reaches a continued session.
- **The tally line.** `usage_line` for several calls and for one, with figures that need 64 bits.
- **Help.** `expected/help.txt` updated to the new text.
- **Unchanged behaviour.** Every existing `cli` test still passes, with the expected files changed only where this brief changes the output (the help text, and the play usage line that every play usage error quotes).

No test reaches the network.

## Files you may create or change

`src/cli/**` and `tests/cli/**` only.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF` (for example in `build-nocurl`):

```
cmake --build build
ctest --test-dir build --output-on-failure
./build/engine --help
```

Both builds print a line that starts `100% tests passed`, and all tests pass, not only `cli`. Include the help text in your report.

## Out of scope

- The sample experience's test cases for the long session and the ceiling, its `[budget]` table and the live check (BRIEF-S2-07).
- Any change to the session, the save, the game or either backend.
- Showing token use after each turn, showing the summary to the player, and capturing a live session into a test case.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
