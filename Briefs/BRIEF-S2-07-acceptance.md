Revision: 4

# BRIEF-S2-07: Stage-two acceptance on the sample experience

## Goal

Prove that stage two is done, on the sample experience in `examples/v5_sample`. The hard V5 cases are already there (BRIEF-S2-01). This brief adds the rest:

- the sample's two budget numbers in `experience.toml`;
- a scripted long session that folds old turns into the summary and stays within its budget;
- the same session with a ceiling on tokens, which stops calling the model, tells the player, and is continued from its save with the summary intact;
- a live check, written out for a person with an Anthropic API key, that shows cached tokens from the second call onwards.

You change no engine code. If a test case cannot be written because the engine does something this brief says it should not, stop and report it.

## Where this brief sits

Phase 4 of stage two, the last. It starts when BRIEF-S2-01 (V5 hard cases) and BRIEF-S2-06 (command line) are merged, by which time every other stage-two brief is merged too. Nothing runs in parallel with it.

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

All four "Done when" conditions of stage two (quoted in the background above). From the design's section 14, quoted:

> The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. [...] The scripted backend reports token counts too, so a test of the budget is repeatable with no network.

> an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, summary calls included, and is kept in the save so that the ceiling still holds after a resume.

> **Caching.** [...] Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks the system text and the tool definitions as cacheable on its own [...]. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context.

From the decision log (D-033, the design's approval): the last stage-two test needs one live Anthropic call. It is the only check in stage two that reaches the network, and it is done by hand.

## What the engine now does (read, do not change)

**The `[budget]` table** in `experience.toml` (BRIEF-S2-02) has two optional keys: `context_tokens`, at least 1000, the context budget per call; and `session_tokens`, at least 1, the ceiling on tokens per session. With no `[budget]`, the context budget is `kDefaultContextTokens` in `include/engine/game.hpp` and there is no ceiling.

**The session** (BRIEF-S2-05; `src/session/` as merged is the authority):

- The system text holds the Storyteller's instructions and the whole state as it stood when the session began, and is the same for every call. Each turn's first user message opens with the scene, "The story so far" (the summary) and "The state now" (every value that differs from the start).
- `est(text)` is the bytes of `text` divided by 3, rounded up. At the start of each turn the session estimates the turn's context `E`. On the first turn of a session (or the first after resuming a save with no record of a call), `E` comes from the bytes of the request. On every later turn, `E` is the last reported figure (the `input_tokens` plus `output_tokens` of the last call that played the previous turn) plus `est` of the new player input, plus any growth in the opening block.
- If `E` is above the context budget and more than 2 earlier turns are in the window, the session folds turns: oldest first, subtracting `est(player text) + est(narration)` of each, while `E` is still above three quarters of the budget and more than 2 turns would remain. It then makes one summary call, before the turn's own calls; if that succeeds, the reply's text becomes the summary and `E` is lowered by the folded turns and raised by the growth of the summary.
- Every call's `input_tokens + output_tokens`, summary calls included, is added to the session's total. Before each call, if there is a ceiling and the total has reached it, no call is made: the turn ends with the notice `The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.` The call that takes the total past the ceiling is still made; the next one is not.
- The summary and the total are kept in the save; a resumed session reads them back and makes no summary call to rebuild them.

**The test-case format** (BRIEF-S2-06), in addition to stage one's `start`, `seed` or `dice`, `[[turn]]` with `player`, `model` and `results`, and `[expect]`:

| Where | Key | Meaning |
|---|---|---|
| top level | `context_tokens`, `session_tokens` | override the experience's budget numbers for this test |
| top level | `context_at_most` | every turn's estimate `E`, after folding, must be at most this |
| a `model` reply | `input_tokens`, `output_tokens` | the token counts the reply reports (default 0) |
| a turn | `summary = { text = "...", input_tokens = ..., output_tokens = ... }` | the canned reply to this turn's summary call; the test fails if the engine makes a summary call in a turn without one, or none in a turn with one |
| a turn | `folded` | the number of turns folded at the start of this turn |
| a turn | `notices` | the turn's notices, exactly and in order |
| a turn | `budget_spent` | whether the ceiling stops a call in this turn (default false); with `true`, `model` may be left out |
| a turn | `resume = true` or `resume = { session_tokens = ... }` | before this turn, end the session and continue it from its save, with the options given; the test fails if the summary or the token total read back differs from what was written. Needs `seed`. |

When a check of `context_at_most` fails, its message gives the estimate: `turn <k>: the estimated context is <e> tokens, more than the test's context_at_most of <n>`.

**The command line** (BRIEF-S2-06): `engine play` takes `--context-tokens <n>` and `--session-tokens <n>`, which override the experience's numbers, for a new session or a continued one. When it ends, after at least one model call, it prints one line:

```
Model use: <calls> calls, <input> input tokens (<read> read from the cache, <written> written to it), <output> output tokens.
```

where `<input>` is the whole prompt over the run, cached tokens included. A save's `log.jsonl` has a `{"t":"usage",...}` line for every model call and a `{"t":"summary",...}` line each time turns are folded.

**The sample as BRIEF-S2-01 left it**: the scene `scene.elysium_gate`, the player's character (`character.player`, Hunger 2) and Marcus (`character.marcus`, Hunger 1); the actions `action.check`, `action.damage`, `action.rouse`, `action.feed` and `action.contest`, and the built-in `engine.set_value`; its test cases under `rules/tests/` and `scenes/tests/`; and `tests/acceptance/expected_test_output.txt`, which `engine test` must print exactly.

## What to build

### 1. The sample's budget (`examples/v5_sample/experience.toml`)

Add, after the existing keys and before `[owners]`:

```toml
# Stage two: the context budget per model call (past it, the oldest turns are folded into the
# summary) and the ceiling on tokens per session (past it, the engine stops calling the model).
[budget]
context_tokens = 60000
session_tokens = 2000000
```

This changes the experience's content hash (only `.toml` and `.lua` files outside `tests/` directories count towards it), so a save made before this change cannot be continued. That is expected.

### 2. The long session (`examples/v5_sample/scenes/tests/long_session.toml`)

A test case of at least 8 turns at Elysium's gate, in which the player's character and Marcus talk at length. Write the player's lines and the narration yourself, in British English and the sample's plain style, with no text taken from any rulebook. It must:

- use `seed`, set `context_tokens` to a small budget of your choosing, and set `context_at_most` to the same number (D-036, below);
- give every reply `input_tokens` and `output_tokens` that behave as a provider's would: the input of each turn's last reply grows turn by turn by roughly the size of what the turn added, and falls after a fold by roughly what was folded;
- fold turns into the summary at least twice, each time with a `summary` reply that reports token counts too and a `folded` that states how many turns the rules above fold;
- change state through actions before the first fold (for example a check whose Hunger dice matter, an `action.rouse` that raises Hunger, and an `action.damage`), and check every changed value in `[expect]` at the end, so the test shows that state stays exact however much of the story has been folded away;
- open with a comment, as `gate_guard.toml` does, that works through the arithmetic: the budget, each turn's estimate and why it folds or does not, and the dice. With a seed the faces are not chosen in advance: run the test once, read the faces from the tool results, and write them in the comment.

To find the first turn's estimate, which comes from the bytes of the request, run the test once with `context_at_most = 0`: the failure message prints it. Choose the budget well above it, so that it is the growth of the turns that causes folding and not the fixed part.

The design asks that the scripted long session "keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036)", so `context_at_most` equals the budget. What a scripted session cannot show (the growth from tool calls within a turn, and the distance between the estimate and the provider's count) is left to the live check, which prints the real figures.

### 3. The same session with a ceiling (`examples/v5_sample/scenes/tests/session_ceiling.toml`)

The same seed, budget and turns as `long_session.toml`, up to and including the turn of its first fold and at least one turn after it, with `session_tokens` set so that:

- the ceiling is reached, after the first fold, by the first call of a turn whose reply makes a tool call, so the session would call the model again in that turn: the reaching call is still made and its tool call applied, and the follow-up call is not (`budget_spent = true` on that turn, whose `model` holds only that one reply);
- the following turn makes no call at all: `budget_spent = true`, no `model`, and `notices = ["The session's model budget is spent: the Storyteller cannot be called again until the budget is raised."]`;
- the turn after that has `resume = { session_tokens = <a higher ceiling> }` and plays on normally, so the runner checks that the summary and the total survived the save;
- `[expect]` checks the state at the end, including a value changed before the save and one changed after the resume, so the test shows that state carries over the save exactly.

Explain the arithmetic of the ceiling in its opening comment.

### 4. The expected output (`tests/acceptance/expected_test_output.txt`)

Regenerate it from `./build/engine test examples/v5_sample` once every test passes. The same file must come out on Linux and on Windows: the continuous-integration workflow checks both, and a digest that differs between them is a bug in the engine to report, not something to fix in the file.

### 5. The sample's README (`examples/v5_sample/README.md`)

Describe the `[budget]` table and the two new test cases, and add a short section, "What proves stage two", that names the test case (or the live check) behind each of the four "Done when" conditions.

### 6. The live check (`tests/acceptance/LIVE_CHECK.md`)

Keep the stage-one steps as they are (they have not been run yet), with one note at the top of the stage-one part saying what a stage-two engine adds to them, and that none of it is a failure: a usage line in the log for each model call that returns a reply, a summary line per fold, and the `Model use:` line at the end of a run that called the model. Retitle the file "Live checks (by hand)", and add a part for stage two, for Linux and for Windows in the MSYS2 UCRT64 shell, in the same style. It makes a handful more model calls on the person's key. The steps:

1. **Caching.** A new save; play three turns that each call for a check; type `/quit`. The last line printed is the `Model use:` line. It passes if `read from the cache` is above 0 and `written to it` is above 0: the first call writes the cached part of the request, and the later calls read it. Then `grep -c '"t":"usage"' <save>/log.jsonl` is the number of calls in the line, and the `input` figures of those lines add up to the line's input total.
2. **The ceiling.** Continue the same save with `--session-tokens 1`. The first turn ends at once with `[The session's model budget is spent: the Storyteller cannot be called again until the budget is raised.]`, and no `Model use:` line is printed (no call was made). Type `/quit`, continue again without the option, and play one turn: it plays normally, under the experience's ceiling.
3. **A live fold.** A new save with `--context-tokens 1000`, the smallest budget allowed and most likely smaller than the fixed part of the sample's context, so that from the fourth turn on every turn folds its oldest earlier turn. Play five short turns and `/quit`. `log.jsonl` holds `{"t":"summary",...}` lines; read the last one's text: it should tell the story so far in a few sentences, without dice or numbers. If there is no summary line, report it with the `Model use:` line.

If `read from the cache` stays 0, report it with the figures: the most likely cause is a fixed part shorter than the model's minimum for caching (512 tokens on Claude Opus 5.5), and the fix is outside this brief. Under "What to report", ask for the `Model use:` lines, the counts from step 1, the gist of the summary in step 3, and the platform. The key stays out of everything, as in stage one.

Do not run the live check yourself unless you have been given a key for it; report it as not run.

**V5 check.** The long session carries Hunger and damage across folds exactly. **Opposite check.** Nothing in the test-case keys or the live check names V5: a d20 experience proves its budget the same way.

## Tests

The existing acceptance tests cover the new work once the files above are in place, and none of them changes:

- `sample_validates`: the sample, `[budget]` included, has no problems;
- `sample_tests_pass`: every test case passes and the output is exactly `expected_test_output.txt`;
- `within_budget`: `engine test --stats` stays under 100 MB and 50 ms per turn, now with the long session's summary calls among the turns.

## Files you may create or change

`examples/v5_sample/experience.toml`, `examples/v5_sample/README.md`, `examples/v5_sample/scenes/tests/long_session.toml`, `examples/v5_sample/scenes/tests/session_ceiling.toml`, and `tests/acceptance/**`. Nothing else: the sample's rules, scenes, characters and other test cases stay as BRIEF-S2-01 left them.

## Commands that prove the work is done

On each platform, from the repository root:

```
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample --stats
ctest --test-dir build --output-on-failure
ctest --test-dir build -L acceptance -V
```

`validate` prints `no problems`. `test` prints a `PASS` line for every test case, `long_session.toml` and `session_ceiling.toml` among them, then `<n> tests: <n> passed, 0 failed` and the two stats lines. `ctest` prints a line that starts `100% tests passed`.

## Out of scope

- Any change to the engine (`src/`, `include/`, the other test directories).
- Measuring the hardware budget on a real machine with 1 virtual CPU and 512 MB (noted in the decision log as a separate step).
- Running the live checks, which the user does with their own key.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
6. Each test case's arithmetic, as written in its opening comment.
