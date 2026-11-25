Revision: 3

# BRIEF-S2-01: The hard V5 cases in the sample ruleset

## Goal

Extend the sample V5 experience, `examples/v5_sample/`, so that it plays the parts of V5 that stage one left out: Hunger dice that change what a roll means, trackers that take two kinds of damage, resources that rise and fall during play, and social conflict. All of it is data and Lua scripts in the experience. **The engine does not change.** Each new case gets a test case that passes with fixed dice and canned model replies.

## Where this brief sits

Phase 1 of stage two, in parallel with BRIEF-S2-02, S2-03 and S2-04. It uses only the engine as stage one built it, so it can start at once. BRIEF-S2-07 later adds two test cases and a budget to the sample.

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

From the design's section 10 (what the engine decides and what the model decides), quoted:

> The model can affect the game in one way only: a **tool call** [...]. Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function. [...] The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema.
>
> **V5 check.** A V5 check is an action taking the traits that form the pool and a difficulty. The engine rolls ten-sided dice, tagging as many as the character's Hunger as Hunger dice; the script counts successes and decides whether the Hunger dice turned a result into something worse. Social conflict is another action whose script reduces a Willpower tracker. Raising Hunger after using a power is a third. The model chooses when a check is called for and what the difficulty is; it cannot choose the result.

From section 8 (game state), quoted: state is a store of entities whose values are integers, booleans, text, references or lists, declared per kind by the ruleset's schema with their ranges; it changes only through four checked and logged operations (set, adjust, add to a list, remove from a list).

From section 6 (scripting), the rules for script authors, quoted. The sandbox cannot enforce these; breaking one makes a resumed session differ, or a test pass on one run or platform and fail on another:

> - A script keeps nothing between runs: no global written inside `run`, and no top-level local that `run` changes.
> - A script changes no library table (`string`, `table`, `math`, `utf8`) and not the strings' metatable (`getmetatable("")`). `engine` is read-only and cannot be changed.
> - A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). [...]
> - A script's results do not depend on the platform: no native `l` or `L` in `string.pack`, [...] no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result [...].

And the limits it enforces: a roll tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls.

## How experiences are written (the rules the engine applies)

- **IDs come from paths.** The kind is the name of the directory directly containing the file, with one trailing `s` removed; the ID is `<kind>.<file name>`. Names use lower-case letters, digits and underscores. Each kind lives in exactly one directory.
- **Schemas.** Every kind of entity except `schema` and `action` has a schema file `rules/schema/<kind>.toml` with a `[values.<name>]` table per value: `kind` (`integer`, `boolean`, `text`, `reference` or `list`), and as fits `min`, `max`, `items`, `default`, and `storyteller = true` if the Storyteller may set it directly with the built-in `engine.set_value` tool.
- **Entity files are flat**: top-level `key = value` lines only. Quote dotted names: `"attribute.charisma" = 3`. Every declared value without a default must be present in every entity of that kind.
- **Actions** (`rules/actions/<name>.toml`): `description` (shown to the model), `script` (a `.lua` file next to it) and `[params.<name>]` declarations; every parameter is required. The script defines `function run(<params>)` whose parameter names are exactly the declared ones. Inside it the only way to touch state and dice is:

| Function | What it does |
|---|---|
| `engine.get(id, value)` | Returns the value: integer, boolean, string (text and references both come back as strings), or a new array table for a list. Errors if the entity or value does not exist. |
| `engine.set(id, value, v)` | Set operation. |
| `engine.adjust(id, value, n)` | Adjust operation; `n` must be an integer. |
| `engine.add(id, value, v)` / `engine.remove(id, value, v)` | Add to or remove from a list. |
| `engine.roll(count, sides, tag)` | Returns an array of integers drawn by the engine; every roll is logged with its tag. |

  Every operation is checked against the schema as it is made (a value outside its declared range is refused), and if the run fails, all its operations are undone. `print`, `pcall`, `require`, `io`, `os` and `math.random` do not exist, and one script cannot call another. Whatever `run` returns is sent to the model as JSON. A script error is returned to the model as a failed call with Lua's message, including `<path>:<line>:`.
- **Test cases** live in a `tests/` directory inside a domain. Their format:

| Key | Required | Meaning |
|---|---|---|
| `start` | no | scene ID to start in; default the experience's `start` |
| `seed` | one of `seed` and `dice` | non-negative integer seed for the dice |
| `dice` | one of `seed` and `dice` | array of integers, used in order by every roll |
| `[[turn]]` | at least one | the turns, in order |
| `turn.player` | yes | what the player types |
| `turn.model` | yes, at least one element | the model's canned replies for this turn, in order; each element is one reply: `text`, `call` with `args`, and optionally `stop` |
| `turn.results` | no | inline tables checked against the turn's tool results in order, each as a subset (only the keys given are compared, recursively) |
| `[expect]` | no | `"<entity ID>.<value name>" = <value>`: state required after the last turn |

  `engine test <dir>` prints `PASS <file> (state <digest>)` for each passing test case in path order, then `<n> tests: <p> passed, <f> failed`.

## The sample as stage one left it

Read every file in `examples/v5_sample/` before you start. In short: six traits (three attributes, three skills) in `rules/attributes/` and `rules/skills/`; a `character` schema holding `name`, `concept`, `hunger` (0 to 5), a rating per trait, `attitude` (-3 to 3, `storyteller = true`, default 0) and `knows` (a list of fact references); two characters, `character.player` (Hunger 2) and `character.marcus` (Hunger 1); one scene; one fact; one action, `action.check(character, pool, difficulty)`, whose `check.lua` sums the pool's ratings, rolls `min(Hunger, pool)` dice tagged `hunger` and the rest tagged `normal`, counts dice of 6 or more as successes and returns `{ successes, difficulty, passed, normal, hunger }`. A die count of zero makes no roll. Its test cases are `rules/tests/check_rolls.toml`, `scenes/tests/gate_guard.toml` and `scenes/tests/bad_arguments.toml`. One test expects a script error message that names `rules/actions/check.lua:35`; if you move that line, update the expected message.

## What to build

Describe the V5 rules below in comments in your own words, as stage one did. Do not copy text from any V5 rulebook. Keep all text in the experience ASCII.

### 1. Hunger dice in full (`action.check`)

Change `check.lua` so the result says what the Hunger dice did. The pool, the split into normal and Hunger dice and the rolls stay exactly as they are (so existing dice lists still line up). Then:

- Each die showing 6 or more is one success.
- **Criticals.** Every pair of dice showing 10, of either kind, counts as four successes instead of two. Three tens are one pair plus one ordinary success (five successes); four tens are two pairs (eight).
- `passed` is `successes >= difficulty`.
- `critical` is true when the check passed and at least one pair of tens was counted.
- `messy` is true when `critical` is true and at least one of the tens is on a Hunger die. (In V5 the character succeeds, but the Beast within shapes how.)
- `bestial` is true when the check failed and at least one Hunger die shows 1.
- `total_failure` is true when there are no successes at all.

Return `{ successes, difficulty, passed, critical, messy, bestial, total_failure, normal, hunger }`. Update `check.toml`'s description so the model knows what the new fields mean, in one or two sentences.

### 2. Trackers with two kinds of damage

Add to the character schema six integers, each from 0 to 10, with no defaults: `health_max`, `health_superficial`, `health_aggravated`, `willpower_max`, `willpower_superficial`, `willpower_aggravated`. Give both characters values (for example Health 6 and Willpower 5, all damage 0, or some damage already marked on Marcus if a test needs it).

Add `action.damage(character, tracker, kind, amount)`: `character` a reference, `tracker` text (`"health"` or `"willpower"`), `kind` text (`"superficial"` or `"aggravated"`), `amount` an integer from 1 to 10. The script refuses any other `tracker` or `kind` with a script error that names the allowed values. A tracker has `max` boxes; each is empty, superficial or aggravated. Damage is applied one point at a time:

- Superficial: fill an empty box with superficial damage. If no box is empty, turn one superficial box into aggravated. If every box is already aggravated, nothing more happens.
- Aggravated: fill an empty box with aggravated damage. If no box is empty, turn one superficial box into aggravated. If every box is already aggravated, nothing more happens.

Apply the result with `engine.set` or `engine.adjust` on the two damage values. Return `{ tracker, superficial, aggravated, max, impaired, overwhelmed }`, where `impaired` means no box is empty and `overwhelmed` means every box is aggravated. Leave out V5's halving of superficial physical damage for vampires; it would be one more line of script and adds nothing the engine has to prove.

### 3. Resources that rise and fall: Hunger

- `action.rouse(character)`: roll one ten-sided die tagged `rouse`. On 6 or more, nothing changes. Otherwise Hunger rises by 1, unless it is already 5. Return `{ die, hunger, rose, hunger_at_max }`. (In V5 a vampire rouses the blood to use a power, and may grow hungrier.)
- `action.feed(character, amount)`: `amount` an integer from 1 to 5. Hunger falls by `amount`, but not below 1 (in V5, only killing brings Hunger to 0, which this sample does not model). Return `{ hunger, fell_by }`.

### 4. Social conflict

Add `action.contest(actor, actor_pool, target, target_pool)`: both characters roll a pool, built exactly as in `action.check` (with their own Hunger dice, tagged `actor_normal`, `actor_hunger`, `target_normal`, `target_hunger`, in that order, skipping any roll of zero dice). Count successes as in `action.check`, criticals included. The margin is the actor's successes minus the target's. If the margin is above 0, the target takes that much superficial Willpower damage; if below 0, the actor takes the difference as superficial Willpower damage; on a tie nothing happens. Apply the damage by the same rules as `action.damage` (one script cannot call another, so the few lines are repeated; say so in a comment). Return `{ actor_successes, target_successes, margin, loser, willpower_superficial, willpower_aggravated }`, where `loser` is the losing character's ID, or `""` on a tie, and the two Willpower figures are the loser's after the damage.

### 5. The Storyteller's instructions

Update `storyteller` in `experience.toml` so the model knows when to call each new action, in the same plain style as the existing text. Do not add any other key to `experience.toml`: BRIEF-S2-02 is adding a `[budget]` table to the engine at the same time, and it is not available until that brief is merged.

### 6. Test cases

Add or extend test cases so each of these is covered with an explicit `dice` list and checked through `results` and `[expect]`:

- `rules/tests/check_rolls.toml`: keep the existing turns, adding to their `results` only if needed, and add turns for a critical, a messy critical, a bestial failure, a total failure, and three tens.
- `rules/tests/damage.toml`: superficial damage into empty boxes; superficial when the tracker is full (turning superficial into aggravated); aggravated when full; overwhelmed; an unknown `tracker` (a failed call with the script's message).
- `rules/tests/hunger.toml`: a rouse that passes, one that raises Hunger, one at Hunger 5, and feeding that stops at 1.
- `scenes/tests/social_conflict.toml`: the player wins a contest against Marcus, then a tie, then a loss; check both characters' Willpower at the end.

Write in each file's opening comment which dice do what, as `gate_guard.toml` does, so a reader can follow the numbers.

### 7. The acceptance expectation

`tests/acceptance/expected_test_output.txt` is what `engine test examples/v5_sample` must print, state digests included, on both platforms. Regenerate it from your Release build (`./build/engine test examples/v5_sample > tests/acceptance/expected_test_output.txt`) and check that the only changes are the lines of your new and changed test cases, the count line at the end, and the state digests of the others, which change because section 2 adds six values to every character.

Also update `README.md` in the sample so its list of contents and its layout table describe what is there now.

## Files you may create or change

`examples/v5_sample/**` and `tests/acceptance/expected_test_output.txt` only. Do not create `examples/v5_sample/scenes/tests/long_session.toml` or `session_ceiling.toml` (BRIEF-S2-07's).

## Commands that prove the work is done

On each platform:

```
cmake --build build
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample
ctest --test-dir build --output-on-failure
```

`validate` prints `no problems`. `test` prints a `PASS` line for every test case and ends `<n> tests: <n> passed, 0 failed`. CTest prints a line that starts `100% tests passed`; the `acceptance` tests include the comparison with `expected_test_output.txt` and the check that every turn stays under 50 ms.

## Out of scope

- Any change to the engine (`src/`, `include/`) or to tests outside the files named above. If the engine stops you doing something here, report it.
- Context, summaries and token budgets (other stage-two briefs).
- Blood Potency, disciplines, clans, frenzy, Humanity and Stains, halving of superficial damage, and any V5 rule not named above.
- Who may see what (stage 4).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a header you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
