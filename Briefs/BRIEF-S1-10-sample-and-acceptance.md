Revision: 2

# BRIEF-S1-10: Sample V5 experience and stage-one acceptance

## Goal

Write a tiny Vampire: The Masquerade 5th Edition (V5) experience that exercises every part of stage one, and the automated acceptance checks that prove stage one is done on both platforms. Then run the one check that needs a person and a key: play a short live session against the Anthropic API, stop, and continue it.

## Where this brief sits

Phase 6, the last stage-one brief. Starts when BRIEF-S1-09 (command-line program) is merged. Nothing runs in parallel with it.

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

Section 2, stage one:

> | Sample experience | A tiny V5 experience: a handful of traits, Hunger, one check action, one scene, one non-player character, one shared fact, and test cases |
>
> **Done when**
>
> - `validate` passes on the sample experience, and reports a deliberately broken reference with the right file, line and column;
> - `test` passes on the sample experience using fixed dice and the scripted backend, with no network, and gives the same result on Windows (MSYS2 UCRT64) and on Linux;
> - a session played with `play` against the Anthropic backend can be saved, the program stopped, and the session loaded and continued;
> - a tool call with bad arguments from the model is rejected and state is unchanged;
> - the engine builds and all of the above hold on both target platforms, and it stays within the hardware budget in section 3.
>
> **Not in stage one:** group play, any front-end other than the console, streaming, management of context and cost beyond a fixed token limit, visibility rules, ownership enforcement.

Section 3, the hardware budget:

> | Machine | 1 virtual CPU, 512 MB of RAM |
> | Engine resident memory, one session loaded | under 100 MB |
> | Engine time per turn, not counting the model call | under 50 ms |

Section 7, layout and shared facts:

> **V5 check.** Clans, disciplines and trait definitions sit in `rules/`; the city's power structure sits in `setting/facts/`; each non-player character is one file in `characters/` citing the facts and traits it uses. A secret held by one character is a fact entity that only that character's file cites (who may see it is D-014).

Section 10, the V5 check action:

> A V5 check is an action taking the traits that form the pool and a difficulty. The engine rolls ten-sided dice, tagging as many as the character's Hunger as Hunger dice; the script counts successes and decides whether the Hunger dice turned a result into something worse. ... The model chooses when a check is called for and what the difficulty is; it cannot choose the result.

Stage one does only the first part of that: Hunger dice are rolled and tagged separately, but given no special meaning yet. Their full effect, and the other hard V5 cases, are stage 2. Describe V5 in your own words in comments and text; do not copy text from the V5 rulebooks.

## How experiences are written (the rules the engine applies)

- **IDs come from paths.** The kind is the name of the directory directly containing the file, with one trailing `s` removed; the ID is `<kind>.<file name>`. So `characters/marcus.toml` is `character.marcus`, `rules/attributes/charisma.toml` is `attribute.charisma`, `rules/schema/character.toml` is `schema.character`, and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores. Each kind lives in exactly one directory.
- **`experience.toml`** at the root holds `name`, `start` (a scene ID), `storyteller` (standing instructions for the model, multi-line text) and an optional `[owners]` table mapping each top-level directory to its owner.
- **Schemas.** Every kind of entity except `schema` and `action` needs a schema file `rules/schema/<kind>.toml` with a `[values.<name>]` table per value: `kind` (`integer`, `boolean`, `text`, `reference` or `list`), and as fits, `min`, `max`, `items` (a list's element kind), `default`, and `storyteller = true` if the Storyteller may set it directly. A value can be named by an entity ID, quoted: `[values."attribute.charisma"]`; that is how a character holds a rating for each trait.
- **Entity files are flat**: top-level `key = value` lines only. Quote dotted names: `"attribute.charisma" = 3`.
- **Actions** (`rules/actions/<name>.toml`): `description`, `script` (a `.lua` file next to it) and `[params.<name>]` declarations. The script defines `function run(<params>)` whose parameter names are exactly the declared ones. Inside it, `engine.get(id, value)`, `engine.set/adjust/add/remove(id, value, x)` and `engine.roll(count, sides, tag)` are the only way to touch state and dice; `print`, `pcall`, `require`, `io`, `os` and `math.random` do not exist. Whatever `run` returns is sent to the model as JSON.
- **The Storyteller's direct writes** use the built-in tool `engine.set_value` with arguments `entity`, `value` and `to` (the new value written as text, for example `"1"`).
- **Test cases** live in a `tests/` directory inside a domain. Format:

```toml
seed = 7                        # or: dice = [8, 3, 1, 10]
[[turn]]
player = "What the player types."
model = [                       # one element per model reply, in order
  { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma"], difficulty = 2 } },
  { text = "Narration." },      # optional per element: text, call + args, stop = "refused" | "paused" | "max_tokens"
]
results = [ { ok = true, result = { passed = true } } ]   # optional: subset match of each tool result, in order
[expect]
"character.marcus.attitude" = 1
```

- **Commands:** `engine validate <dir> [--only <subdir>]`, `engine test <dir> [--only <subdir>] [--stats]`, `engine play <dir> --save <savedir> [--seed n] [--model id]`. Problems print as `file:line:column: message`; exit code 0 only on success. `engine test` prints `PASS <file> (state <digest>)` per passing test.

## What to build

### 1. The sample experience, `examples/v5_sample/`

```
examples/v5_sample/
  README.md                        # what the sample is, how to run it
  experience.toml                  # name, start = "scene.elysium_gate", storyteller text, owners
  rules/
    schema/attribute.toml          # label (text), description (text)
    schema/skill.toml              # label, description
    schema/character.toml          # name, concept, hunger 0..5, one integer 1..5 value per attribute
                                   #   and 0..5 per skill (named by trait ID), attitude -3..3 default 0
                                   #   storyteller = true, knows (list of references, default [])
    schema/scene.toml              # title, description, characters (list of references)
    schema/fact.toml               # text
    attributes/charisma.toml, attributes/wits.toml, attributes/resolve.toml
    skills/persuasion.toml, skills/intimidation.toml, skills/awareness.toml
    actions/check.toml             # params: character (reference), pool (list of references), difficulty (integer 1..10)
    actions/check.lua
    tests/check_rolls.toml         # tests of the check script on its own
  setting/
    facts/prince.toml              # who rules the city's vampires (your own invention)
  scenes/
    elysium_gate.toml              # the player arrives at a guarded gathering place; cites character.marcus
    tests/gate_guard.toml
    tests/bad_arguments.toml
  characters/
    player.toml                    # the player's character, hunger 2
    marcus.toml                    # the guard at the gate; knows = ["fact.prince"]
```

The **check script**: total pool = sum of the character's ratings for each trait in `pool`; Hunger dice = the smaller of the character's Hunger and the pool; roll the rest as normal ten-sided dice tagged `"normal"` and the Hunger dice tagged `"hunger"`; a die showing 6 or more is a success; the check passes if successes reach the difficulty. Return `{ successes = ..., difficulty = ..., passed = ..., normal = {...}, hunger = {...} }`. A trait the character has no rating for makes the script stop with a clear error.

The **storyteller text** in `experience.toml` should tell the model who the player's character is (`character.player`), that it must call `action.check` when the outcome of something is uncertain and choose a difficulty from 1 to 10, and that it may record Marcus's attitude with `engine.set_value`.

**Test cases** (each must pass):

- `scenes/tests/gate_guard.toml`: with an explicit dice list chosen so the check passes, the model calls `action.check` for the player with Charisma and Persuasion at difficulty 2, then sets Marcus's attitude to 1 with `engine.set_value`, then narrates. `results` checks `passed = true` and the success count; `[expect]` checks Marcus's attitude is 1 and the player's Hunger is still 2.
- `scenes/tests/bad_arguments.toml`: the model calls `action.check` with difficulty 0, then with a misspelt trait `skill.persuasionn`, then with no `character`, then narrates. `results` checks all three are `ok = false`; `[expect]` checks every value the session could have changed is unchanged. This is the acceptance condition "a tool call with bad arguments is rejected and state is unchanged".
- `rules/tests/check_rolls.toml`: at least three turns with dice lists covering: a pass, a failure, and a roll where a Hunger die shows 1 (stage one only checks that it is reported in `hunger`).

### 2. Automated acceptance, `tests/acceptance/` (label `acceptance`)

A `CMakeLists.txt` registering these CTest tests, each a `cmake -P` script that runs the built `engine` and compares output after turning `\r\n` into `\n`:

1. `sample_validates`: `engine validate examples/v5_sample` prints `no problems`, exit 0.
2. `broken_reference_reported`: copy `examples/v5_sample` into the build directory, change `character.marcus` to `character.marcuss` in the copy of `scenes/elysium_gate.toml`, run `engine validate` on the copy, and require exactly `scenes/elysium_gate.toml:<line>:<column>: unknown reference 'character.marcuss'` followed by `1 problem`, exit 1, where line and column are where that text sits in the file (compute them in the script, or fix them in the expected file and keep the scene file stable).
3. `sample_tests_pass`: `engine test examples/v5_sample` exits 0 and its output equals `tests/acceptance/expected_test_output.txt` exactly, digests included. The same expected file is used on Windows and Linux, so this test passing in both CI jobs is the proof that the result is the same on both platforms.
4. `within_budget`: `engine test examples/v5_sample --stats`; parse the two stats lines; require peak memory under 100 MB and slowest turn under 50 ms.

Run under no network: none of these tests may need `ANTHROPIC_API_KEY`.

### 3. The live check, done by hand

`tests/acceptance/LIVE_CHECK.md`: the exact steps a person follows on each platform, which you also follow yourself if you have an API key:

1. `export ANTHROPIC_API_KEY=...` (in the UCRT64 shell on Windows too).
2. `./build/engine play examples/v5_sample --save /tmp/v5_save` (on Windows a path such as `C:/Temp/v5_save`); play two or three turns that trigger a check; type `/quit`.
3. Look at the save: `header.json`, `snapshot.json`, `log.jsonl` (rolls, operations, player text and narration should all be there).
4. Run the same `play` command again: it prints `Continuing the saved session.`; play one more turn; the Storyteller's reply should follow on from the earlier turns, and the state should carry over (for example Marcus's attitude).
5. Edit a `.toml` or `.lua` file of the sample outside a `tests/` directory (add a comment; only those files are in the content hash), run `play` again, and check it refuses with the "experience has changed" message; then undo the edit.

## Files you may create or change

`examples/v5_sample/**` and `tests/acceptance/**` only. If anything in the engine stops a check passing, do not fix the engine: report it, with the command and output.

## Commands that prove the work is done

On each platform you can run:

```
cmake --build build
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample --stats
ctest --test-dir build --output-on-failure
```

The second prints `no problems`. The third ends with `3 tests: 3 passed, 0 failed` (or however many you wrote, all passing) and two stats lines within budget. The last runs every test in the repository and ends with `100% tests passed`. CI must pass on both the Linux and the Windows jobs.

If you have an API key, also follow `LIVE_CHECK.md` and paste a short transcript of steps 2, 4 and 5.

## Out of scope

- The hard V5 cases: Hunger dice changing results, trackers with two kinds of damage, resources rising and falling, social conflict (stage 2).
- More than one scene, group play, secrets visible to only one player (stages 2 to 4).
- Any change outside `examples/v5_sample/` and `tests/acceptance/`.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. Anything in a frozen header under `include/engine/` that was wrong or missing, with the change you propose. Do not make the change yourself.
4. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
5. Anything in this brief you could not do, and why.
