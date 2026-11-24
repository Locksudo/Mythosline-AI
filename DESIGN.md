Revision: 15

Status: Approved (D-039)

# Architecture: a lightweight C++ engine for AI-run tabletop RPGs

This document describes the design of a small, headless engine for tabletop role-playing games run by an AI. Each section names the requirements (R-n) and the decisions (D-nnn) it rests on; the decisions, with their reasons and the options rejected, are recorded in `DECISIONS.md` (the decision log). The document is complete for stage one of the build. Parts that belong to later stages are listed at the end and are written when their stage is reached.

Terms used throughout:

- **Engine:** the C++ program described here. It holds everything that must be exact.
- **Storyteller:** the AI model acting as game master, narrating and making judgement calls.
- **Experience:** one playable game built on the engine: its ruleset, setting, scenes and non-player characters.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against.
- **Headless:** having no display of its own; other programs attach to show the game.

## 1. Fixed requirements

- **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
- **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
- **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
- **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
- **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
- **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
- **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

## 2. Staged build plan

Rests on: D-001, for stage one D-003 to D-011, D-016 to D-018, D-020 and D-022, and for stage two D-012, D-031, D-032 and D-034 to D-036.

The engine is built in five stages. Each ends in something that runs and can be tested. Stage one is the smallest slice that works end to end. Later stages are planned in detail only when the stage before is done; each begins by settling the decisions deferred to it.

### Stage 1: a solo scene, end to end

**What is built**

| Part | What it does | Section |
|---|---|---|
| Build skeleton | CMake project, vendored toml++, Lua and nlohmann/json, test runner | 3, 4 |
| Loader | Reads an experience directory into memory, deriving IDs from paths and reporting problems with file, line and column | 5, 7 |
| Entity store | Holds state, checks operations against the schema, keeps the operation log | 8 |
| Script host | Runs Lua in a sandbox and gives scripts engine-rolled dice and the four operations | 6 |
| Dice | The seeded generator and explicit dice lists | 12 |
| Save and load | Snapshot plus log, with the content hash | 9 |
| Model interface | `ModelBackend`, the scripted backend and the Anthropic backend | 11 |
| Turn loop | Sends the situation and actions to the model, checks and applies tool calls, with a retry limit and a fixed token limit per call | 10 |
| Command-line program | `validate`, `test` and `play` | 13 |
| Sample experience | A tiny V5 experience: a handful of traits, Hunger, one check action, one scene, one non-player character, one shared fact, and test cases | 7, 12 |

**Done when**

- `validate` passes on the sample experience, and reports a deliberately broken reference with the right file, line and column;
- `test` passes on the sample experience using fixed dice and the scripted backend, with no network, and gives the same result on Windows (MSYS2 UCRT64) and on Linux;
- a session played with `play` against the Anthropic backend can be saved, the program stopped, and the session loaded and continued;
- a tool call with bad arguments from the model is rejected and state is unchanged;
- the engine builds and all of the above hold on both target platforms, and it stays within the hardware budget in section 3.

**Not in stage one:** group play, any front-end other than the console, streaming, management of context and cost beyond a fixed token limit, visibility rules, ownership enforcement.

### Stage 2: the hard V5 cases, and cost

Rests on: D-012, D-031, D-032, D-034, D-035, D-036.

**What is built**

- The hard V5 cases in the sample ruleset, not in the engine: Hunger dice in full, trackers that take two kinds of damage, resources that rise and fall during play, and social conflict.
- Context and cost (section 14): the fixed layout of the context, the window of recent turns and the running summary kept in the save, size measured from the tokens the provider reports, the two budget numbers in `experience.toml`, and caching inside the Anthropic backend.

**Done when**

- the sample experience has a test case for each hard V5 case, and each passes with fixed dice and the scripted backend, on both target platforms;
- a scripted long session, with fixed dice and scripted replies (summary calls included) that report token counts, runs with no network, folds old turns into the summary, and keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036);
- the same scripted session, given a ceiling on tokens per session, stops calling the model at the ceiling, tells the player, and can be resumed from its save with the summary intact;
- a session played against the Anthropic backend shows cached tokens in its reported usage from the second call onwards.

### Stage 3: a front-end API

An API through which programs outside the engine run a session, and one small client that uses it, with streaming of narration if chosen. Settle first: D-013. Done when the client plays the stage-one scene without linking to the engine.

### Stage 4: group play

Two to eight players in one session, with turn order and information only one player or the Storyteller can see. Settle first: D-014, D-015, and whether saves need more than one writer (see section 9). Done when a scripted two-player test shows each player only what they are allowed to see.

### Stage 5: authoring at scale, and packaging

Checks that an agent changed only the files it owns, style linting, and packaging of the engine for others to install. Settle first: D-019, then D-026 (`validate --only` checking one agent's scripts while another agent's directory is broken), D-027 (Windows command-line arguments outside the ANSI code page) and D-028 (full isolation of each script run). Done when several agents build one experience in parallel and the tooling catches a planted ownership breach.

## 3. Toolchain, platforms and hardware budget

Rests on: R-7, D-022.

The engine is written in C++20 and built with CMake. It targets two platforms:

- **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds.
- **Linux**, with GCC 11 or later or Clang 14 or later. This is where a cheap server runs.

macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

"Lightweight" is defined by a budget that tests can measure:

| Measure | Limit |
|---|---|
| Machine | 1 virtual CPU, 512 MB of RAM |
| Engine resident memory, one session loaded | under 100 MB |
| Engine time per turn, not counting the model call | under 50 ms |

## 4. Third-party dependencies

Rests on: R-7, D-016, D-020, D-017, D-018.

Every dependency is its own logged decision. So far:

| Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
|---|---|---|---|
| toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
| Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
| nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
| libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; tests do not need it |

## 5. Data files

Rests on: R-5, R-6, D-003, D-016.

Everything an experience declares as data is written in TOML, a plain-text configuration format with strict types, comments and multi-line strings. Files are kept flat (little nesting) and small, so that each can belong to one author. The engine reads them through its own loader interface, which reports every problem with the file, line and column, so an authoring agent can correct its own work.

A fragment showing the intended feel (illustrative only; the real layout is decided in D-005):

```toml
# A trait definition in a ruleset
id = "attribute.strength"
label = "Strength"
min = 1
max = 5
```

**V5 check.** V5's sheet is named traits with small whole-number ratings, trackers with boxes, and lists of powers, all of which are flat tables. Long scene text fits multi-line strings.

**Opposite check.** A d20 game's ability scores, skills and equipment lists are the same shapes with different names and ranges. Nothing about the format favours V5.

## 6. Scripting

Rests on: R-4, R-5, D-020, D-025.

Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.

Lua is untyped, so mistakes appear only when a script runs. The validator (D-011) therefore runs scripts against test cases.

A fragment showing the intended feel (illustrative only; the real engine functions are decided later):

```lua
-- Count successes in a pool of ten-sided dice
function count_successes(dice)
  local n = 0
  for _, d in ipairs(dice) do
    if d >= 6 then n = n + 1 end
  end
  return n
end
```

**V5 check.** A V5 roll is a pool of ten-sided dice in which some dice are Hunger dice and change the meaning of certain results. The engine rolls the pool and passes each die with a tag saying which kind it is; the script decides what the tags mean. The engine knows nothing about Hunger.

**Opposite check.** A d20 check is one twenty-sided die plus a modifier against a target number: a shorter script over the same engine dice call. Nothing here is V5-specific.

**Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.

- A script keeps nothing between runs: no global written inside `run`, and no top-level local that `run` changes.
- A script changes no library table (`string`, `table`, `math`, `utf8`) and not the strings' metatable (`getmetatable("")`). `engine` is read-only and cannot be changed.
- A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
- A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.

**Limits the sandbox enforces** (Kale, 2026-11-24). An `engine.roll` tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls; past either, the run fails as a script error. Metatables are sealed: `setmetatable` installs a private copy of the fields Lua reads from a metatable (its event names, such as `__index` and `__add`, and `__name`, `__tostring`, `__pairs` and `__metatable`), while `getmetatable` still returns what Lua would: the script's own table, or its `__metatable` field. So everything in a metatable is fixed when `setmetatable` runs, apart from the tables it points to. A metatable with `__gc` or `__mode` is refused, so scripts have neither finalizers nor weak tables.

**Known gaps.** The instruction limit counts Lua instructions only, not time spent inside the string library, so a backtracking pattern over a long string can run for minutes (Kale, 2026-11-23). A run that reaches the 16 MB memory limit can fail at a different point after a resume, so the dice it drew before failing can differ (Kale, 2026-11-24). Both are accepted for stage one.

## 7. Experience layout and references

Rests on: R-5, R-6, D-003, D-005.

An experience is a directory. Each **entity** (one self-contained piece of content: a trait, a scene, a character, a fact) is one file, and each **domain** (a kind of content with one owner) is one sub-directory.

```
my_experience/
  experience.toml        # name of the experience; owner of each directory
  rules/                 # the ruleset: trait definitions, entity schemas, scripts
  setting/
    facts/               # shared facts about the world, one per file
  scenes/
  characters/
```

**IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.

**References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.

**Shared facts live in one place.** Anything about the world that more than one domain relies on (who rules the city, what year it is) is an entity in `setting/facts/`, cited by ID. Agents do not restate facts in their own files, so two files cannot disagree.

**Ownership is a directory.** `experience.toml` records which author owns each directory. An agent changes only files in its own directories and reads the rest.

**V5 check.** Clans, disciplines and trait definitions sit in `rules/`; the city's power structure sits in `setting/facts/`; each non-player character is one file in `characters/` citing the facts and traits it uses. A secret held by one character is a fact entity that only that character's file cites (who may see it is D-014).

**Opposite check.** A d20 dungeon is classes and spells in `rules/`, the region's history in `setting/facts/`, rooms in `scenes/` and monsters in `characters/`. The layout names kinds of content, not V5 concepts.

## 8. Game state

Rests on: R-1, R-4, D-005, D-006.

Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML.

State changes only through **operations**. There are four: set a value, adjust an integer by an amount, add to a list, remove from a list. The engine checks every operation against the schema and refuses any that does not fit. Each accepted operation is appended to the **operation log**, an ordered record of every change since the session began. Scripts and the model cannot change state any other way, and scripts cannot invent values the schema does not declare.

The log is what the rest of the design leans on: a save is a snapshot plus the log, a replay is the log, and a change proposed by the model is a list of operations to check.

A schema fragment (illustrative only):

```toml
# rules/schema/character.toml
[values.hunger]
kind = "integer"
min = 0
max = 5

[values.health_superficial]
kind = "integer"
min = 0
```

**V5 check.** A Health or Willpower tracker takes two kinds of damage. It is three integers (size, superficial, aggravated), with a script rule for what happens when the tracker is full. Hunger, a resource that rises and falls in play, is one integer from 0 to 5. The engine has no "tracker" type and needs none.

**Opposite check.** A d20 character is hit points, ability scores and a list of conditions in the same store, declared by a different schema. No engine change is needed.

## 9. Saving and loading

Rests on: R-1, D-006, D-007, D-012.

A save is a directory of plain text files:

- a **snapshot**: the whole entity store at one moment, as JSON;
- the **operation log**: one line of JSON per operation, appended as each happens;
- a header recording the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
- from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). A resumed session reads the summary back instead of asking the model again.

The snapshot is refreshed from time to time by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.

One process writes to a save at a time. Concurrent writers are not supported; if group play (stage 4) needs them, storage is revisited then.

**V5 check and opposite check.** Saving works on the store and the log, which carry no knowledge of any rules system, so a V5 session and a d20 session save identically.

## 10. What the engine decides and what the model decides

Rests on: R-1, R-4, D-020, D-006, D-008.

The engine decides everything that must be exact: dice, rules and every change to state. The model (the Storyteller) decides what cannot be exact: narration, and the judgement of what a situation calls for.

The model can affect the game in one way only: a **tool call**, a structured request that the model returns instead of, or alongside, text. Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function. A turn runs like this:

1. The engine sends the model the situation and the list of actions available.
2. The model replies with narration, tool calls, or both.
3. For each tool call, the engine checks the arguments against the action's declared parameters. If they do not fit, the call is rejected and the reason is returned to the model, which may try again up to a retry limit.
4. For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.
5. The engine returns the outcome to the model, which narrates it. Steps 2 to 5 repeat until the model has no more calls.

The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema. A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.

The cost of this design is several exchanges with the model in a busy turn.

An action declaration (illustrative only):

```toml
# rules/actions/check.toml
script = "check.lua"

[params.pool]
kind = "list"        # IDs of the traits whose ratings form the dice pool

[params.difficulty]
kind = "integer"
min = 1
```

**V5 check.** A V5 check is an action taking the traits that form the pool and a difficulty. The engine rolls ten-sided dice, tagging as many as the character's Hunger as Hunger dice; the script counts successes and decides whether the Hunger dice turned a result into something worse. Social conflict is another action whose script reduces a Willpower tracker. Raising Hunger after using a power is a third. The model chooses when a check is called for and what the difficulty is; it cannot choose the result.

**Opposite check.** A d20 ruleset declares an attack action (one twenty-sided die plus a modifier against a target number) and a damage action that lowers hit points. The turn sequence above is unchanged; only the declared actions differ.

## 11. The model interface

Rests on: R-2, D-008, D-009, D-017, D-018, D-029, D-032.

The engine talks to a model through one small interface:

```cpp
struct ModelBackend {
    virtual ~ModelBackend() = default;
    virtual Response complete(const Request&) = 0;
};
```

A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). The call blocks until the whole reply has arrived; there is no streaming of partial text until stage 3. The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is.

Stage one has two backends:

- the **Anthropic backend**, which turns a `Request` into a call to Anthropic's Messages API over HTTPS and turns the reply back into a `Response`. JSON handling and libcurl are confined to it;
- the **scripted backend**, which returns canned replies read from a file, in order. It needs no network and costs nothing, and it is what tests use.

Nothing specific to one provider, such as prompt caching, appears in the interface. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports.

**V5 check and opposite check.** The interface carries text and tool calls and knows nothing of any rules system.

## 12. Determinism and testing

Rests on: R-6, D-020, D-006, D-009, D-010.

A run is **deterministic** when the same inputs always produce the same result. The engine has three sources of input, and each can be fixed:

- **Dice.** The engine has its own small random number generator (PCG32, an established algorithm of about twenty lines), not the standard library's, whose results differ between compilers. Given a **seed** (a starting number), it produces the same dice on every machine, and the stage-one tests check this on both target platforms. A test may instead supply an explicit list of dice, used in order. Every roll is written to the operation log.
- **The model.** The scripted backend (section 11) returns canned replies from a file.
- **The player.** A test supplies the player's inputs as text.

Nothing else may influence a turn. The engine's turn logic never reads the clock or any other outside source, and scripts cannot (section 6).

A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network. A live session can also be captured into a test case as a starting point.

A test case (illustrative only):

```toml
# scenes/tests/gate_guard.toml
start = "scene.elysium_gate"
dice = [8, 3, 1, 10]          # used in order by any roll

[[turn]]
player = "I try to talk my way past the guard."
model = [
  { call = "action.check", args = { pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
  { text = "The guard hesitates, then steps aside." },
]

[expect]
"character.player.hunger" = 2
```

**V5 check.** An explicit dice list lets an author test the rare V5 outcomes directly, such as a failed roll in which a Hunger die shows a 1, without searching for a seed that produces it.

**Opposite check.** A d20 test is the same file with twenty-sided results in the dice list and a different action in the canned reply.

## 13. Validator and command-line tooling

Rests on: R-6, D-003, D-020, D-005, D-006, D-008, D-010, D-011.

One command-line program carries all tooling. (It is written `engine` below; its real name is not yet chosen.) It has three subcommands:

- **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares.
- **`test <experience>`** runs every test case (section 12) and reports which passed.
- **`play <experience>`** is the stage-one text console: one player, typing at a terminal.

Every problem is printed as `file:line:column: message`. The program exits with code zero only if there were no problems, so another program or agent can rely on it. The option `--only <directory>` limits the report to files in one directory, so an agent can check its own part while other agents' parts are mid-edit.

```
$ engine validate my_experience --only scenes
scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'
1 problem
```

Test cases live in a `tests/` sub-directory of each domain (`scenes/tests/`, `rules/tests/`), so the agent that owns a domain owns its tests.

Two things are deferred to stage 5 (D-019): checking that an agent changed only the files it owns, and style linting. Until then `experience.toml` records owners but nothing enforces them.

**How the design answers the parallel-authoring questions (R-6):**

| Question | Answer | Section |
|---|---|---|
| How is an experience split so agents stay in their own files? | One entity per file, one directory per domain, one owner per directory | 7 |
| How do references stay valid when another part changes? | References are path-derived IDs; `validate` reports every dangling one | 7, 13 |
| Where do shared facts live? | `setting/facts/`, cited by ID and never restated | 7 |
| How does an agent check its own work without a human? | `validate --only` and `test`, with fixed dice and scripted model replies | 12, 13 |

**V5 check and opposite check.** The validator checks files against whatever schema and actions the ruleset declares; it has no knowledge of any rules system.

## 14. Context and cost

Rests on: R-2, R-7, D-012, D-031, D-032, D-034, D-035.

The **context** is everything the engine sends the model in one call: standing instructions, the actions the model may call, and the story so far. A model accepts only so much context per call, and every token in it is paid for on every call, so a long session cannot simply send everything. This section describes how the engine keeps the context within a **budget** (a limit, counted in tokens) without letting anything exact slip.

**The layout.** The engine assembles the context in a fixed order, from the material that never changes to the material that changes every turn:

1. **Unchanging material:** the standing instructions to the Storyteller, the definitions of the actions it may call, and the **starting state**: every entity as it stood when the session began, the setting's facts among them (D-034). These do not change during a session.
2. **The scene and the summary:** the current scene, and a running **summary**: a short account, in the model's own words, of the story from turns that are no longer sent in full.
3. **The state snapshot:** every value that now differs from the starting state, written out by the engine afresh at the start of every turn from the entity store (section 8); each replaces the starting value it names (D-034). It is not written by the model.
4. **The recent turns:** the last few turns, word for word (the player's text and the narration), then the player's new input.

The context is assembled once at the start of a turn and stays the same for every call within that turn; outcomes during the turn reach the model through tool results, as in stage one (section 10). The system text carries only the unchanging material, and everything from the scene onwards comes after it.

**The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model through the starting state or, once it has changed, through the state snapshot. The standing instructions tell the Storyteller that a value in the state snapshot replaces the starting value it names, and that the starting state and the snapshot win wherever the summary disagrees with them (D-034).

**Measuring size.** The engine does not count tokens itself. Each `Response` already reports the tokens the call used (section 11). The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. This needs no tokeniser (the provider's own rule for splitting text into tokens) and no second call to the provider. The scripted backend reports token counts too, so a test of the budget is repeatable with no network.

**The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035) and no ceiling per session, and either can be overridden when the program is started:

- a **context budget per call**: when the context would pass it, old turns are folded into the summary;
- an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, summary calls included, and is kept in the save so that the ceiling still holds after a resume.

```toml
# experience.toml (illustrative only; the key names are settled in the stage-two brief)
[budget]
context_tokens = 60000      # per call: past this, the oldest turns are folded into the summary
session_tokens = 2000000    # optional: past this, the engine stops calling the model
```

**Caching.** **Prompt caching** is a provider feature: when the start of a request (its **prefix**) is identical to an earlier request's, the provider can reuse its work on that part and charge less for it. Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks the system text and the tool definitions as cacheable on its own; the model interface does not change, and the scripted backend does nothing (D-032). The scene, the summary and the state snapshot are not cached. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context.

**V5 check.** In a long V5 session, a character's Hunger, the superficial and aggravated damage on their Health and Willpower trackers, and resources that rise and fall during play are values in the store, so they reach the model exactly every turn, however many turns ago they last changed: in the starting state, and in the state snapshot once they differ from it. The summary carries what the store does not: that a social conflict with the gatekeeper ended with him humiliated and likely to bear a grudge, or the circumstances in which the player learned a secret about the Prince. Whether the player knows the secret is itself a value (the character's list of known facts, section 7), so it stays exact; only the story around it lives in the summary. A V5 ruleset that wants the grudge to be exact declares it as a value, such as an attitude the Storyteller may set, and it then moves from the summary into the snapshot.

**Opposite check.** A d20 game uses the same mechanism through data alone: hit points, spell slots and conditions are values in the store and reach the model through the starting state and the snapshot; the summary carries the quest-giver's promise or the bargain struck with a rival. The layout, the window, the summary and the two budget numbers know nothing of any rules system, and the budget is set in `experience.toml` like any other experience data.

## Parts written at later stages

These rest on deferred decisions and are written when their stage is reached: front-end API and streaming (D-013, stage 3); visibility and secrets (D-014, stage 4); turn-taking in group play (D-015, stage 4); ownership checking and linting (D-019, stage 5).
