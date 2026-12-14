Revision: 26

Status: Approved (D-071)

# Architecture: a lightweight C++ engine for AI-run tabletop RPGs

This document describes the design of a small, headless engine for tabletop role-playing games run by an AI. Each section names the requirements (R-n) and the decisions (D-nnn) it rests on; the decisions, with their reasons and the options rejected, are recorded in `DECISIONS.md` (the decision log). The build plan has seven stages (section 2). The document covers stages one to five in full; stages six and seven are written into it when each is planned.

Terms used throughout:

- **Engine:** the C++ program described here. It holds everything that must be exact.
- **Storyteller:** the AI model acting as game master, narrating and making judgement calls.
- **Experience:** one playable game built on the engine: its ruleset, setting, scenes and non-player characters.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against.
- **Headless:** having no display of its own; other programs attach to show the game.
- **Front-end:** a program outside the engine that shows the game to a player and passes on what the player types (section 15).
- **Player:** a person playing in a session. Each player plays one of the experience's player characters (section 16).
- **Agent:** here, an AI program that writes part of an experience, such as its rules or its scenes, working beside other agents (R-6, section 18).
- **Relay:** a program outside the engine that lets players on other machines join a session through a web browser (section 19).

## 1. Fixed requirements

- **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
- **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
- **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
- **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
- **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
- **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
- **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

## 2. Staged build plan

Rests on: D-069, for stage one D-003 to D-011, D-016 to D-018, D-020 and D-022, for stage two D-012, D-031, D-032 and D-034 to D-036, for stage three D-013, D-041 to D-043 and D-045, for stage four D-014, D-015, D-044, D-050 and D-051, for stage five D-019, D-026 to D-028, D-049, D-060 to D-065 and D-070, and for stage seven D-066, with D-067 and D-068 deferred to it.

The engine is built in seven stages. Each ends in something that runs and can be tested. Stage one is the smallest slice that works end to end. Later stages are planned in detail only when the stage before is done; each begins by settling the decisions deferred to it.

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

Rests on: D-013, D-041, D-042, D-043, D-045.

**What is built**

- The front-end API (section 15): `engine serve`, one session per engine process, with JSON messages one per line over standard input and output. A turn is reported as it happens: narration in pieces as it arrives, a discard when a reply whose text was sent is dropped, notices with a fixed kind, a message before a summary call, each applied action with its dice and outcome, and a closing message with the whole narration and the budget state. A provisional, unfiltered feed of state changes stands until stage four.
- Streaming at the model interface (section 11): the optional text function on `complete`, the scripted backend passing its canned text in pieces, and the Anthropic backend reading the provider's stream of events when it is given a function.
- Scripted serving (section 13): `engine serve --scripted <test case>`, which plays a session on a test case's canned replies and dice, with no network and no API key.
- A small text client outside the engine, written in C++ (D-045): a separate program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms. The code that starts a child process is written for each platform and lives in the client, not the engine. It starts `engine serve` as a child process, sends the player's lines, shows the narration as it arrives along with notices and rolls, and prints the final state digest when the session ends.
- In `tests/acceptance/LIVE_CHECK.md`: the caching step of part 2 passes only when the tokens read from the cache are at least (calls − 1) times the tokens written to it (D-040), and a new part plays a live session through the client.

**Done when**

- the client, without linking to the engine, starts `engine serve` with `--scripted` and the stage-one scene's test case (`scenes/tests/gate_guard.toml`), plays that scene from the test case's player line, shows its narration in pieces as it arrives, and ends on the state digest that `engine test` prints for that file, with no network, on both target platforms;
- every sample test case that does not continue from its save part way through ends on the same state digest through `engine serve --scripted` as through `engine test`, on both target platforms;
- tests written as files of message lines in and the lines expected out show, with no network and on both target platforms: narration in pieces and a closing message holding all of it; a refused reply's text withdrawn by a discard while an action applied earlier in the turn stands (D-029); a summarising message before a fold; a notice of every kind; the budget state on every closing message, spent included; an applied action with its dice and outcome; the provisional state feed; and a malformed line answered with an error while the session carries on;
- the Anthropic backend's stream reader, tested offline against event sequences written from the provider's documentation, builds the same `Response`, token counts included, as the whole-reply reader builds from the same reply;
- a session played through the client against the Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued through the API (`LIVE_CHECK.md`, run by hand);
- every earlier test still passes on both target platforms, and `engine serve` stays within the hardware budget in section 3.

**Not in stage three:** several front-ends on one session, a browser attaching directly, HTTP (D-044), cancelling a turn, raising the ceiling of a running session, and any filtering of what a viewer sees (D-014).

### Stage 4: group play

Rests on: D-014, D-015, D-044, D-050, D-051.

Two to eight players in one session, taking turns at an open table, with information that only one player or only the Storyteller can see.

**What is built**

- Players and turns (section 16): the player characters listed in `experience.toml` (D-050), and a player named on every turn: in the `turn` message, in the context sent to the model, in the save and in test cases. Lines from any player are played one at a time, in the order they arrive.
- Visibility and secrets (section 17): an audience on every declared value and every action, checked by `validate`; the built-in `engine.whisper` tool; the Storyteller's context marking what some player may not see; and `engine serve` sending each player their own, filtered copy of every message.
- The front-end API at protocol 2 (section 15): every message for a player names that player, `ready` lists the player characters, a `turn` names its player, a turn begins with `turn_start`, a whisper arrives as `whisper`, and the state feed is filtered and no longer provisional.
- Save format 2 (section 9): the record of each player's line names its player, and whispers are saved. A format-1 save is refused.
- The secret cases in the sample ruleset, not in the engine: a clan seen only by its character's player, a non-player character's attitude and allegiance seen only by the Storyteller, facts whose text no player is sent, a roll that only its character's player sees, and a roll that no player sees. The sample stays a solo experience with one player character, so `play` and the live checks are unchanged.
- A second, small experience in `examples/` with two player characters, a copy of the sample's ruleset in its `rules/`, and test cases for group play.
- The text client playing a group session at one terminal (D-051): it plays every player character, each typed line beginning with the name of the character who speaks it, and shows each message once, marked when it was for only some players. In `tests/acceptance/LIVE_CHECK.md`, a new part plays a live two-player session through the client.

**Done when**

- `validate` passes on both sample experiences, and reports with the right file, line and column an audience that is not `everyone`, `owner` or `storyteller`, an action seen by its owner whose `owner` names no reference parameter, and an entry in `players` that names no entity;
- a scripted two-player test case played through `engine serve --scripted`, with lines from both players, shows each player exactly the messages they may see and no others, with no network, on both target platforms: a value seen by its owner reaches only that player's `state` and `change` messages; a value seen by the Storyteller only reaches neither player; an action seen by its owner reaches only that player and one seen by the Storyteller only reaches neither, while the `change` messages each one causes follow their own values' audiences; a whisper reaches only the player it names; and `turn_start`, the narration, notices, the budget and `turn_end` reach both;
- that test case ends on the same state digest through `engine serve --scripted` as through `engine test`, and a two-player test case that continues from its save part way through (`resume`), with a whisper before the stop, passes under `engine test`, so named turns and whispers survive a save and a resume;
- a scripted test of the request sent to the model shows, in a two-player turn, every line of the window and the new line beginning with its player's ID, every value hidden from some player marked with its audience, the window's whispers listed after the state, and `engine.whisper` among the tools;
- a format-1 save is refused with a message that names its format;
- the client, without linking to the engine, plays the two-player test case through `engine serve --scripted` at one terminal, with lines from both players, and shows each message once, marking those sent to one player only, with no network, on both target platforms (D-051);
- a session played through the client against the Anthropic backend with two players at one terminal can be saved, stopped and continued, and shows each whisper marked with its player (`LIVE_CHECK.md`, run by hand; D-051);
- every earlier test still passes on both target platforms, changed only where protocol 2, save format 2 or the sample's new values change what it reads, and `engine serve` stays within the hardware budget in section 3 playing the two-player test case.

**Not in stage four:** HTTP, and a relay program that carries the API over it to players on other machines (D-049, stage 5); more than one front-end attached to one session, since every player's lines come through the one front-end; seating fewer players than the experience lists (D-050); visibility that changes during play; a line from a player that only the Storyteller hears; the engine enforcing an order of play; a viewer who sees everything; any guarantee that narration never reveals a secret; cancelling a turn, and raising the ceiling of a running session.

### Stage 5: authoring at scale, and a relay

Rests on: D-019, D-026, D-027, D-028, D-049, D-060 to D-065, D-069 and D-070.

Several agents building one experience at once, each able to show that it stayed in its own files; and players on other machines joining a session through a browser. Releases wait until stage 7 (D-069).

**What is built**

- Ownership checks (section 18, D-019): an owner for every entry at the top level of an experience, `experience.toml` included, and two new subcommands, `engine snapshot` and `engine owns`, which report every changed file outside one owner's part.
- A partial build in `validate` (section 18, D-026): a file with problems is left out, everything else is still checked, scripts included, and a check that needed a left-out file prints as a note that does not count against the agent.
- Warnings (section 18, D-060): five fixed warnings in `validate`, `--strict` to make them fail the run, and an optional rule file, `lint.toml`, in which an experience states its own house style as data.
- Isolated script runs (section 6, D-028): a fresh Lua state for every run, with the cost of a run measured and reported.
- Names outside the ANSI code page on Windows (section 3, D-027): every Windows program declares UTF-8 as its active code page in a manifest built into it.
- The relay (section 19, D-049, D-061 to D-065): `engine-relay`, a separate C++ program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms, using the vendored cpp-httplib. It starts `engine serve` as a child process, prints one secret join link per player character, and serves one plain web page through which each player plays their seat from a browser. The relay's first brief is a small streaming server and its test, which must build and pass on the Windows checks before any other relay brief starts; if it fails, part 1 of D-049 and D-061 return to the user (D-070).
- Both sample experiences gain an owner for `experience.toml` and a `lint.toml`, and pass `validate --strict` with no warnings.

**Done when**

- `validate --strict` passes on both sample experiences with no warning; and on test fixtures, each of the five fixed warnings and each kind of rule in a rule file is reported with the right file, line and column, with exit code 0 without `--strict` and 1 with it;
- on a fixture whose `scenes/` holds a broken file, `validate --only rules` reports the problems in the rules directory's own files and scripts, prints a note for each check it could not make, and exits with code 0 once `rules/` is clean, with no network, on both target platforms;
- a scripted test, with no network and on both target platforms, has three stand-in agents build one experience in parallel, each in its own copy made from the same starting point, one of them also changing a file another owns: each agent's `engine owns --since` reports exactly the planted file, naming its owner, and exits with code 1, while the others exit with code 0; the same lists given on standard input give the same reports; and once the copies are merged, `validate` and `test` pass on the result;
- a script that writes a global in `run`, and one that changes a library table, leave nothing behind for the next run, on both target platforms; every earlier test passes with the same state digests; and the cost of a script run is reported with the stage's figures, within the hardware budget in section 3;
- on Windows, `engine validate` accepts an experience named by a path holding characters outside code page 1252, and the client and the relay start the engine from such a path;
- a C++ test drives the relay over HTTP on the local machine, with no other network, on both target platforms, running the two-player example's scripted test case: each seat joined by its link receives exactly the messages `engine serve --scripted` sends that viewer, less the `digest` field; a seat that reconnects naming its last message receives the rest; a wrong key is refused; a line the engine refuses reaches only the player who sent it; a seat that leaves does not stop the session for the other; and when the engine ends, every open stream is told and closed;
- the page is played by hand in two browsers against the relay running the same scripted test case, with no API key (`tests/acceptance/RELAY_CHECK.md`), and a live two-player session through the relay can be saved, stopped and continued (`LIVE_CHECK.md` part 5, run by hand with an API key);
- every earlier test still passes on both target platforms, and `engine serve` and the relay stay within the hardware budget in section 3.

**Not in stage five:** encryption inside the relay; accounts or anything that knows a person beyond their seat; more than one session per relay, or more than one relay per session; seating fewer players than the experience lists (D-050); a seat that sees everything; ownership finer than an entry at the top level of an experience, and the engine reading version-control history (D-019); rule files that run scripts or regular expressions (D-060); a ruleset shared by several experiences without copying it; releases and `cmake --install` (D-066), the programs' released names (D-067) and the engine's own licence (D-068), all stage 7; macOS; the Storyteller gaps that `docs/storyteller-lessons.md` in the engine repository lists, such as entities made in play, visibility that changes during play and a context built from who is present (stage 6).

### Stage 6: the Storyteller

Rests on: D-069.

What long play needs from the engine, worked from `docs/storyteller-lessons.md` in the engine repository. Not yet planned.

### Stage 7: packaging and release

Rests on: D-069, D-066; D-067 and D-068 are deferred to it.

Ready-built archives for Windows and Linux, made by the automated checks when a version tag (a git tag such as `v0.5.0`) is pushed, and `cmake --install` for a build from source (D-066), with the programs' names and the engine's own licence settled first. Not yet planned.

## 3. Toolchain, platforms and hardware budget

Rests on: R-7, D-022, D-059, D-027, D-061.

The engine is written in C++20 and built with CMake. It targets two platforms:

- **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds. From stage five every Windows program (the engine, the client and the relay) declares UTF-8 as its **active code page** (the character encoding Windows uses for text passed to a program as plain bytes, such as its command line) in an application manifest built into it with MSYS2's resource compiler, `windres` (D-027). So a path in any script, Greek or Japanese as much as French, can be named on the command line. This needs Windows 10 version 1903 (May 2019 Update) or later; on an earlier Windows the declaration is ignored and such names work only within the machine's own code page, as before. The relay needs Windows 10 or later in any case (D-061).
- **Linux**, with GCC 11 or later, or Clang 15 or later. This is where a cheap server runs. Clang 14 is not promised: it builds the engine only against an older C++ standard library, such as libstdc++ 11, and fails inside the headers of libstdc++ 13, the version Ubuntu 24.04 installs by default. (libstdc++ is GCC's standard library, which Clang also uses on Linux.)

macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

"Lightweight" is defined by a budget that tests can measure:

| Measure | Limit |
|---|---|
| Machine | 1 virtual CPU, 512 MB of RAM |
| Engine resident memory, one session loaded | under 100 MB |
| Engine time per turn, not counting the model call | under 50 ms |
| Relay resident memory, eight players joined (from stage five) | under 50 MB |

The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6).

## 4. Third-party dependencies

Rests on: R-7, D-016, D-020, D-017, D-018, D-061, D-066, D-070.

Every dependency is its own logged decision. So far:

| Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
|---|---|---|---|
| toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
| Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
| nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
| libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; tests do not need it |
| cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests, built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proves it on the Windows checks before any other relay brief starts (D-061, D-070) |

The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. From stage seven the Windows release is to carry libcurl's library files and the files they load, each with its licence (D-066).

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

Rests on: R-4, R-5, D-020, D-025, D-028.

Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.

**Every run is a fresh start** (from stage five, D-028). A **Lua state** is the whole world one Lua interpreter holds: its global variables, its libraries and its memory. For every run of a script (every applied call to an action), the engine opens a new state, sets up the sandbox in it, runs the script's top level and then its `run` function, and closes the state when the run ends, however it ends. Checking a script without running an action, as `validate` does, also uses a state of its own. Nothing a run does can reach the next, so a resumed session and an uninterrupted one cannot differ through anything a script left behind, and a test case gives the same result whatever ran before it. The cost is opening the sandbox and compiling the script on every run; the build measures it, and it counts within the engine's time per turn (section 3).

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

**What a fresh state guarantees** (D-028). Two rules that stages one to four left to authors are guarantees from stage five: whatever a run writes to a global or to a top-level local, it is gone before the next run; and whatever a run changes in a library table (`string`, `table`, `math`, `utf8`) or in the strings' metatable (`getmetatable("")`), the next run starts from the libraries as the sandbox sets them up. `engine` stays read-only within a run. A script that relied on keeping something between runs, against the earlier rule, now sees it start afresh each time.

**Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.

- A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
- A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.

**Limits the sandbox enforces** (Kale, 2026-11-24). An `engine.roll` tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls; past either, the run fails as a script error. Metatables are sealed: `setmetatable` installs a private copy of the fields Lua reads from a metatable (its event names, such as `__index` and `__add`, and `__name`, `__tostring`, `__pairs` and `__metatable`), while `getmetatable` still returns what Lua would: the script's own table, or its `__metatable` field. So everything in a metatable is fixed when `setmetatable` runs, apart from the tables it points to. A metatable with `__gc` or `__mode` is refused, so scripts have neither finalizers nor weak tables.

**Known gaps.** The instruction limit counts Lua instructions only, not time spent inside the string library, so a backtracking pattern over a long string can run for minutes (Kale, 2026-11-23). A run that reaches the 16 MB memory limit can fail at a different point after a resume, so the dice it drew before failing can differ (Kale, 2026-11-24). Both are accepted for stage one. From stage five every run starts from the same memory (D-028), which should close the second gap; it stays listed here until a test shows a run that reaches the limit failing at the same point after a resume.

**V5 check, from stage five.** A V5 action that remembers nothing between calls, such as a check, a Rouse Check or a contest, behaves as before. A V5 power whose effect lasts a scene, such as a Discipline left active, cannot be remembered in a script's variables between runs, and never could be safely: it is a value in the store, such as a list of active powers on the character, which the action's script adds to and later removes from.

**Opposite check, from stage five.** A d20 spell with a duration is the same: a condition in the store, not a variable in the script. A fresh state per run favours no rules system, since every system's lasting state already lives in the store (section 8).

## 7. Experience layout and references

Rests on: R-5, R-6, D-003, D-005, D-019.

An experience is a directory. Each **entity** (one self-contained piece of content: a trait, a scene, a character, a fact) is one file, and each **domain** (a kind of content with one owner) is one sub-directory.

```
my_experience/
  experience.toml        # name of the experience; owner of each entry at the top level
  lint.toml              # optional, from stage five: the experience's house style (section 18)
  rules/                 # the ruleset: trait definitions, entity schemas, scripts
  setting/
    facts/               # shared facts about the world, one per file
  scenes/
  characters/
```

**IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.

**References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.

**Shared facts live in one place.** Anything about the world that more than one domain relies on (who rules the city, what year it is) is an entity in `setting/facts/`, cited by ID. Agents do not restate facts in their own files, so two files cannot disagree.

**Ownership is a directory.** `experience.toml` records which author owns each directory. An agent changes only files in its own directories and reads the rest. From stage five the owners table names the owner of every entry at the top level, files as well as directories, so `experience.toml` itself has an owner, and the tooling checks that an agent changed only what it owns (section 18, D-019).

**A ruleset shared by copying.** Two experiences can use the same ruleset only by each holding a copy in its own `rules/`, as the two-player example holds the sample's, kept in step by a test. Ownership is per experience: each copy belongs to the owner its own experience names. Sharing one ruleset without copying it is not in the design.

**V5 check.** Clans, disciplines and trait definitions sit in `rules/`; the city's power structure sits in `setting/facts/`; each non-player character is one file in `characters/` citing the facts and traits it uses. A secret held by one character is a fact entity that only that character's file cites; who may see it is set by audiences (section 17).

**Opposite check.** A d20 dungeon is classes and spells in `rules/`, the region's history in `setting/facts/`, rooms in `scenes/` and monsters in `characters/`. The layout names kinds of content, not V5 concepts.

## 8. Game state

Rests on: R-1, R-4, D-005, D-006.

Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML. From stage four each declared value also has an **audience**, which says who may see it (section 17); the store itself is unchanged.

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

Rests on: R-1, D-006, D-007, D-012, D-014, D-015, D-044, D-049.

A save is a directory of plain text files:

- a **snapshot**: the whole entity store at one moment, as JSON;
- the **operation log**: one line of JSON per operation, appended as each happens;
- a header recording the save's format number, the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
- from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). Both are kept as further kinds of line in the operation log (`log.jsonl`), not as separate files. A resumed session reads the summary back instead of asking the model again.
- from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.

The snapshot is refreshed from time to time by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.

One process writes to a save at a time. Group play keeps it so: one `engine serve` process plays a session, and every player's lines reach it through its one front-end (D-044), which for players on other machines is the relay (section 19). Concurrent writers are not supported.

A stage-four engine refuses a save in format 1, made before stage four, with a message that names its format. A format-1 save records no player for its turns, and stage four changes the sample's files, so the content hash would refuse the sample's format-1 saves in any case.

**V5 check and opposite check.** Saving works on the store and the log, which carry no knowledge of any rules system, so a V5 session and a d20 session save identically.

## 10. What the engine decides and what the model decides

Rests on: R-1, R-4, D-020, D-006, D-008, D-014.

The engine decides everything that must be exact: dice, rules and every change to state. The model (the Storyteller) decides what cannot be exact: narration, and the judgement of what a situation calls for.

The model can affect the game in one way only: a **tool call**, a structured request that the model returns instead of, or alongside, text. Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function. A turn runs like this:

1. The engine sends the model the situation and the list of actions available.
2. The model replies with narration, tool calls, or both.
3. For each tool call, the engine checks the arguments against the action's declared parameters. If they do not fit, the call is rejected and the reason is returned to the model, which may try again up to a retry limit.
4. For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.
5. The engine returns the outcome to the model, which narrates it. Steps 2 to 5 repeat until the model has no more calls.

The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema. A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.

Besides the ruleset's actions, the engine offers the model two tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes, and from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17). Both are checked like any other call, and a rejected call counts towards the retry limit.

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

Rests on: R-2, D-008, D-009, D-017, D-018, D-029, D-032, D-041.

The engine talks to a model through one small interface. From stage three (D-041) it reads:

```cpp
// Called with each piece of a reply's text as it arrives, before complete() returns.
using TextFunction = std::function<void(std::string_view piece)>;

struct ModelBackend {
    virtual ~ModelBackend() = default;
    // `on_text` may be empty, and then nothing is streamed. Either way the whole reply is returned.
    virtual Response complete(const Request&, const TextFunction& on_text) = 0;
};
```

A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is.

**Streaming.** To **stream** a reply is to pass its text on piece by piece as the provider produces it, instead of all at once at the end. The call still blocks until the whole reply has arrived and still returns the whole `Response`, so everything that works from the whole reply (tool calls, token counts, the save, the summary, the budget) works as in stage two. The text function is the only addition. It receives the text of the reply's text blocks only, never reasoning or tool calls; the pieces of one reply, joined in order, are exactly its text; each piece is whole UTF-8 characters; and the backend calls it on the calling thread before `complete` returns. It is a parameter that may be empty rather than an argument with a default value, because a default argument on a virtual function is chosen by the caller's static type and not by the backend. The session passes a function only for the calls that play a turn, and only when a front-end is listening (section 15); a summary call is never streamed, since its text is the summary, not narration. When a reply is refused, or the backend fails part-way through it, some of its text may already have been passed on; the session then tells the front-end to discard that reply's text.

Stage one has two backends:

- the **Anthropic backend**, which turns a `Request` into a call to Anthropic's Messages API over HTTPS and turns the reply back into a `Response`. JSON handling and libcurl are confined to it. From stage three, when it is given a text function, it asks the provider to stream the reply as **server-sent events** (a standard way for a web server to send a series of small messages over one open response) and builds the `Response` from the events as they arrive: text passed on as it comes, tool-call arguments and reasoning blocks pieced together, the input and cache token figures from the opening event, summed into the whole prompt as in stage two (D-032), and the stop reason and output figure from the closing events. Input and cache figures come from the opening event and are replaced by any figure a later event carries. A reasoning block that arrives whole, with no pieces, is kept as it arrived. When it is given none, it makes the same whole-reply request as in stage two. A failure part-way, whether the connection drops or the provider sends an error event, throws `ModelError` like any other failure, and so does a stream that ends without its closing event. libcurl already passes data on as it arrives, so streaming needs no new dependency;
- the **scripted backend**, which returns canned replies read from a file, in order. It needs no network and costs nothing, and it is what tests use. From stage three, when it is given a text function, it passes each canned text block on in pieces, split after each space, so that tests see streaming exactly and repeatably; the `Response` it returns is unchanged.

**Known gap.** A call that fails part-way returns no `Response`, so whatever the provider charges for it is not added to the session's total of tokens. This was already true of a call that failed without streaming, and it is accepted as part of D-031's small margin.

Nothing specific to one provider, such as prompt caching, appears in the interface. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports.

**V5 check and opposite check.** The interface carries text and tool calls and knows nothing of any rules system. Streamed text is narration, whatever the ruleset.

## 12. Determinism and testing

Rests on: R-6, D-020, D-006, D-009, D-010, D-014, D-015, D-041, D-042.

A run is **deterministic** when the same inputs always produce the same result. The engine has three sources of input, and each can be fixed:

- **Dice.** The engine has its own small random number generator (PCG32, an established algorithm of about twenty lines), not the standard library's, whose results differ between compilers. Given a **seed** (a starting number), it produces the same dice on every machine, and the stage-one tests check this on both target platforms. A test may instead supply an explicit list of dice, used in order. Every roll is written to the operation log.
- **The model.** The scripted backend (section 11) returns canned replies from a file.
- **The players.** A test supplies the players' inputs as text and, when the experience has more than one player character, which player each comes from (section 16).

Nothing else may influence a turn. The engine's turn logic never reads the clock or any other outside source, and scripts cannot (section 6).

Streaming (section 11) does not touch determinism. The pieces are for showing; everything the engine decides is taken from the whole reply, so a session ends in the same state whether or not its text was streamed, and however the pieces were split.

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

From stage three, the same test case can also be played through the front-end API by `engine serve --scripted` (section 13), and it must end on the same state digest there as under `engine test`. The API is tested with files of message lines sent to `engine serve --scripted` and the lines expected back (section 15); the scripted backend's fixed way of splitting text into pieces keeps those files exact.

From stage four, a test case's canned replies may call `engine.whisper` like any other tool, and what each player is sent is tested the same way, through `engine serve --scripted` with files of message lines, which hold one copy of each message per player who may see it (sections 15 and 17).

**V5 check.** An explicit dice list lets an author test the rare V5 outcomes directly, such as a failed roll in which a Hunger die shows a 1, without searching for a seed that produces it.

**Opposite check.** A d20 test is the same file with twenty-sided results in the dice list and a different action in the canned reply.

## 13. Validator and command-line tooling

Rests on: R-6, D-003, D-020, D-005, D-006, D-008, D-010, D-011, D-013, D-014, D-015, D-042, D-019, D-026, D-060.

One command-line program carries all tooling. (It is written `engine` below; its real name is not yet chosen, and is deferred until stage seven as D-067.) It has six subcommands, the fourth from stage three and the last two from stage five:

- **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17). From stage five it builds what it can when some files have problems, printing notes for the checks it could not make; it gives warnings, which `--strict` turns into failures; and it checks an experience's rule file and applies it (section 18).
- **`test <experience>`** runs every test case (section 12) and reports which passed.
- **`play <experience>`** is the stage-one text console: one player, typing at a terminal. From stage four it plays only an experience with one player character (section 16); `serve` plays any.
- **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`); like `play`, it needs `--save`. With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042). Either way, `--stats` writes the peak memory and the slowest turn to standard error when the session ends, so that tests can hold `serve` to the hardware budget in section 3 (D-047).
- **`snapshot <experience>`** (from stage five) writes a list of every file in the experience with its hash, for `owns --since` to compare against (section 18).
- **`owns <experience> --as <owner>`** (from stage five) reports every changed path outside one owner's part of the experience, taking the changed paths from standard input or, with `--since <snapshot>`, working them out itself (section 18).

**Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:

- the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `engine test` applies them;
- a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
- `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them;
- once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), and once an explicit dice list runs out, the session ends with an error.

Every problem is printed as `file:line:column: message`. The program exits with code zero only if there were no problems, so another program or agent can rely on it. The option `--only <directory>` limits the report to files in one directory, so an agent can check its own part while other agents' parts are mid-edit. From stage five, a file with problems in another directory no longer stops the agent's own scripts being checked, and `validate` also prints notes and warnings, each marked as such (section 18).

```
$ engine validate my_experience --only scenes
scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'
1 problem
```

Test cases live in a `tests/` sub-directory of each domain (`scenes/tests/`, `rules/tests/`), so the agent that owns a domain owns its tests.

Checking that an agent changed only the files it owns, and style linting, were deferred to stage five (D-019) and are described in section 18.

**How the design answers the parallel-authoring questions (R-6):**

| Question | Answer | Section |
|---|---|---|
| How is an experience split so agents stay in their own files? | One entity per file, one directory per domain, one owner per entry at the top level | 7 |
| How do references stay valid when another part changes? | References are path-derived IDs; `validate` reports every dangling one | 7, 13 |
| Where do shared facts live? | `setting/facts/`, cited by ID and never restated | 7 |
| How does an agent check its own work without a human? | `validate --only` (which still checks the agent's part when another part is broken) and `test`, with fixed dice and scripted model replies | 12, 13, 18 |
| How does an agent show it stayed in its own files? | `engine owns`, given the agent's changes or a snapshot taken before it began | 18 |
| How does an experience hold its agents to one style? | The fixed warnings and the experience's own `lint.toml`, with `validate --strict` | 18 |

**V5 check and opposite check.** The validator checks files against whatever schema and actions the ruleset declares; it has no knowledge of any rules system.

## 14. Context and cost

Rests on: R-2, R-7, D-012, D-014, D-015, D-031, D-032, D-034, D-035.

The **context** is everything the engine sends the model in one call: standing instructions, the actions the model may call, and the story so far. A model accepts only so much context per call, and every token in it is paid for on every call, so a long session cannot simply send everything. This section describes how the engine keeps the context within a **budget** (a limit, counted in tokens) without letting anything exact slip.

**The layout.** The engine assembles the context in a fixed order, from the material that never changes to the material that changes every turn:

1. **Unchanging material:** the standing instructions to the Storyteller, the definitions of the actions it may call, and the **starting state**: every entity as it stood when the session began, the setting's facts among them (D-034). These do not change during a session. From stage four the engine's part of the standing instructions names the player characters and says how to keep a secret, and each value that some player may not see is marked with its audience, here and in the state snapshot (sections 16 and 17).
2. **The scene and the summary:** the current scene, and a running **summary**: a short account, in the model's own words, of the story from turns that are no longer sent in full.
3. **The state snapshot:** every value that now differs from the starting state, written out by the engine afresh at the start of every turn from the entity store (section 8); each replaces the starting value it names (D-034). It is not written by the model.
4. **The recent turns:** the last few turns, word for word (the player's text and the narration), then the player's new input. When the experience has more than one player character, each line begins with the ID of the player character who spoke it (section 16).

The context is assembled once at the start of a turn and stays the same for every call within that turn; outcomes during the turn reach the model through tool results, as in stage one (section 10). The system text carries only the unchanging material, and everything from the scene onwards comes after it.

From stage four, the part sent at the start of each turn (the scene, the summary and the state snapshot) ends with the whispers made in the turns still in the window, each naming its player (section 17). A whisper is never sent to the model as its own earlier narration.

**The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model through the starting state or, once it has changed, through the state snapshot. The standing instructions tell the Storyteller that a value in the state snapshot replaces the starting value it names, and that the starting state and the snapshot win wherever the summary disagrees with them (D-034). When turns are folded, their whispers are folded with them, and the model is asked to say who heard each. No player is ever sent the summary, so it may hold what one player alone has learned (section 17).

**Measuring size.** The engine does not count tokens itself. Each `Response` already reports the tokens the call used (section 11). The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. Folding also stops once the estimate is at most three quarters of the budget and only then adds the new summary, so the estimate after folding ends above the budget if one fold grows the summary by more than a quarter of the budget, which cannot happen at the default of 60,000 tokens with summaries capped at 1,024 tokens but can near the smallest budget allowed, 1,000 tokens. This needs no tokeniser (the provider's own rule for splitting text into tokens) and no second call to the provider. The scripted backend reports token counts too, so a test of the budget is repeatable with no network.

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

**V5 check.** In a long V5 session, a character's Hunger, the superficial and aggravated damage on their Health and Willpower trackers, and resources that rise and fall during play are values in the store, so they reach the model exactly every turn, however many turns ago they last changed: in the starting state, and in the state snapshot once they differ from it. The summary carries what the store does not: that a social conflict with the gatekeeper ended with him humiliated and likely to bear a grudge, or the circumstances in which the player learned a secret about the Prince. Whether the player knows the secret is itself a value (the character's list of known facts, section 7), so it stays exact; only the story around it lives in the summary. A V5 ruleset that wants the grudge to be exact declares it as a value, such as an attitude the Storyteller may set, and it then moves from the summary into the snapshot. In group play, what one player learned in a whisper lives in the summary once its turn is folded, and no player sees the summary.

**Opposite check.** A d20 game uses the same mechanism through data alone: hit points, spell slots and conditions are values in the store and reach the model through the starting state and the snapshot; the summary carries the quest-giver's promise or the bargain struck with a rival. The layout, the window, the summary and the two budget numbers know nothing of any rules system, and the budget is set in `experience.toml` like any other experience data.

## 15. The front-end API

Rests on: R-1, R-3, R-7, D-006, D-011, D-013, D-014, D-015, D-029, D-031, D-041, D-042, D-043, D-044, D-050, D-051, D-049, D-065.

A front-end shows the game to a player and passes on what the player types; it is outside the engine (R-1). The **API** (application programming interface) is the agreed set of messages through which a front-end runs a session. Stage three's API needs no network code and no new dependency. Stage four adds group play on the same transport: every message is addressed to one player and filtered by what that player may see (D-014, D-044). This is version 2 of the message set.

**Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).

- Messages are UTF-8. The engine ends every line with a line feed alone, on both platforms (on Windows it writes its standard output in binary mode, so that no carriage return is added), and it accepts a carriage return before the line feed in what it reads.
- Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it, and from protocol 2 it must also ignore message types it does not know.
- The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
- Standard output carries messages and nothing else. Standard error carries text for people only; a front-end may show it or discard it. It holds the problems that stop a session from starting, and two things written when a session that started ends: the `Model use:` line that `play` also prints, giving the model calls and tokens of a session that ran against the Anthropic backend and made a call, and then the `--stats` figures, if asked for (section 13, D-047).
- The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends, so lines from several players are played one at a time in the order they arrive (D-015). A turn cannot be cancelled.
- The messages do not depend on the transport, so the relay (section 19), which speaks HTTP to players, carries the same messages unchanged.

**One session per process.** `engine serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. In group play that one front-end carries every player's lines to the engine and hands each player the messages addressed to them (D-044): the text client does so for players at one terminal (D-051), and from stage five the relay does for players on other machines (section 19). The engine cannot tell who typed a line, so it trusts the front-end to name the right player (section 16). The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, sends no more messages, and exits with code 0. A failure that stops the session ends it with code 1. A front-end that stops reading, or goes away, does not stop the turns it has already sent: the engine plays and saves them to their end, a message it cannot write is not a failure, and against the Anthropic backend those turns still make their model calls (D-047).

**Addressed messages.** From stage four, every message from the engine except `error` is for one player, its **viewer**, named in its `viewer` field by the ID of that player's character (section 16). A message that several players may see is sent once to each of them: the copies are identical but for `viewer`, and they are sent one after another, in the order of the experience's list of player characters. A message that no player may see is not sent at all; section 17 says who may see which. With one player character, every message is addressed to that one player, so a front-end written for protocol 1 that ignores what it does not know, as the stage-three client does, still plays a solo session. An `error` is for the front-end itself and names no viewer.

**Messages from the front-end.** There is one.

| Type | Fields | Meaning |
|---|---|---|
| `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |

A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on.

**Every line gets one answer** (stated from stage five, D-065; the engine has behaved so since stage four). The engine reads the front-end's lines in order, and answers each line it reads, before it reads the next, with exactly one of two things: one `error` of kind `bad_message`, or one `turn_start`, sent to every player (one copy each, one after another), which begins the turn that plays the line. The only exception is a failure that ends the session, after which nothing more is answered. So a front-end that keeps the lines it sent in order knows which line each `bad_message` refuses, although the `error` names no player; the relay relies on this to return each refusal to the player whose line it was (section 19).

**Messages from the engine.** Each message but `error` also has `viewer`, as above.

| Type | When | Fields |
|---|---|---|
| `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest` |
| `state` | once, straight after `ready` | `entities`: every value the viewer may see, by entity ID and value name |
| `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played) |
| `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
| `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
| `discard` | when a reply whose text was sent is dropped | `reply` |
| `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
| `whisper` | when the Storyteller whispers to the viewer | `text` |
| `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
| `notice` | when the engine has something to tell the players | `kind`, `text` |
| `turn_end` | once, when the turn is over | `narration`, `budget`, `digest` |
| `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text` |

The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. `digest` is the **state digest** that `engine test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, and it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed.

**How a turn reads on the wire.**

- The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
- If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
- Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
- `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. A front-end that showed the pieces as they arrived can replace them with it.
- When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
- Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
- A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
- When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made.

**Notice kinds.** A front-end decides what to do by `kind`; the `text` is for showing and may be reworded. Kinds may be added later, and a front-end shows the text of a kind it does not know.

| Kind | Sent when | Text today |
|---|---|---|
| `refused` | the model refused; its reply is dropped | The Storyteller could not continue this turn. |
| `cut_short` | a reply hit the length limit; its text is kept | The Storyteller's reply was cut short. |
| `model_unreachable` | a model call failed | The Storyteller could not be reached: (the reason) |
| `too_many_rejected` | more of the model's calls were rejected than the retry limit allows | Too many of the Storyteller's requests were refused; the turn has ended. |
| `too_many_calls` | the turn reached its limit of model calls | The Storyteller made too many requests in one turn; the turn has ended. |
| `summary_failed` | the summary call failed, was refused or gave no text | The story so far could not be summarised; earlier turns are sent in full this turn. |
| `budget_spent` | the session's ceiling stopped a call | The session's model budget is spent: the Storyteller cannot be called again until the budget is raised. |

**The state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. In stage three the feed was **provisional** (D-043): unfiltered, showing everything, including values the Storyteller keeps from the player. From stage four it is filtered (D-014): each viewer's `state` holds every value that viewer may see, leaving out any entity with none, and each `change` goes only to the players who may see its value (section 17). It is no longer provisional, and its shape is now covered by `protocol`. Nothing sends the whole state any more; a developer who wants it reads the save, which is plain text (section 9).

**Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.

**An example.** The stage-one scene played with `engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml` (illustrative only: → is from the front-end, ← from the engine, and "…" marks what is left out). The sample has one player character, `character.player`, so every message is addressed to that player and the `turn` need not name its player. The test case's three canned replies are a check, a direct write and the narration, so the narration is reply 3; its replies report no tokens, so `used` stays 0, and the sample sets a ceiling of 2,000,000 tokens per session. The engine writes the keys of a script's `result` in alphabetical order. Marcus's attitude is seen by the Storyteller only (section 17), so `state` leaves it out, and the direct write that changes it sends the player nothing.

```
← {"type":"ready","viewer":"character.player","protocol":2,"experience":"V5 Sample: The Elysium Gate","scene":"scene.elysium_gate","continued":false,"players":["character.player"],"budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
← {"type":"state","viewer":"character.player","entities":{"character.marcus":{"hunger":1,…},"character.player":{"hunger":2,…},…}}
→ {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"turn_start","viewer":"character.player","player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"action","viewer":"character.player","name":"action.check","args":{"character":"character.player","pool":["attribute.charisma","skill.persuasion"],"difficulty":2},"result":{"difficulty":2,"hunger":[6,4],"normal":[7,2,9],"passed":true,"successes":3},"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
← {"type":"text","viewer":"character.player","reply":3,"text":"Marcus "}
← {"type":"text","viewer":"character.player","reply":3,"text":"turns "}
← …
← {"type":"turn_end","viewer":"character.player","narration":"Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\"","budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
```

A reply refused part-way, and a turn stopped by the ceiling, read like this (the `turn_start` of each is left out):

```
← {"type":"text","viewer":"character.player","reply":1,"text":"You "}
← {"type":"discard","viewer":"character.player","reply":1}
← {"type":"notice","viewer":"character.player","kind":"refused","text":"The Storyteller could not continue this turn."}
← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":41250,"ceiling":null,"spent":false},"digest":"…"}

← {"type":"notice","viewer":"character.player","kind":"budget_spent","text":"The session's model budget is spent: the Storyteller cannot be called again until the budget is raised."}
← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":70412,"ceiling":70000,"spent":true},"digest":"…"}
```

A turn in a two-player experience whose player characters are Wren and Ash, in that order. Ash uses a power of heightened senses, an action seen by its owner (section 17); the Storyteller's second reply whispers what Ash perceives, and its third narrates for both:

```
→ {"type":"turn","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"turn_start","viewer":"character.wren","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"turn_start","viewer":"character.ash","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"action","viewer":"character.ash","name":"action.sense","args":{"character":"character.ash","difficulty":3},"result":{"passed":true,…},"rolls":[…]}
← {"type":"whisper","viewer":"character.ash","text":"Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him."}
← {"type":"text","viewer":"character.wren","reply":3,"text":"Ash "}
← {"type":"text","viewer":"character.ash","reply":3,"text":"Ash "}
← …
← {"type":"turn_end","viewer":"character.wren","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
← {"type":"turn_end","viewer":"character.ash","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
```

**Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. From stage four `play_turn` also takes the player whose line it is, and the listener gains a function for a whisper. `serve` makes each viewer's copy of every message, filtering what the listener reports by audience (section 17) between the session and its output; the session itself filters nothing. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).

**What the API does not do yet.** It serves one front-end per engine process, which carries every player's lines (D-044); players on other machines join through the relay, a program outside the engine that is that one front-end for them (section 19). It cannot cancel a turn or raise the ceiling of a running session.

**V5 check.** A V5 check reaches the front-end as one `action` message. Its `rolls` hold the normal dice and the Hunger dice as two rolls with different tags, and its `result` holds whatever the sample ruleset's script returned, such as `"messy": true` when a critical has a ten on a Hunger die, or `"bestial": true` when a failed check has a Hunger die showing 1. Damage of two kinds is two values on the character, so `action.damage` is followed by a `change` to `health_superficial` and, once the tracker has no empty box left, to `health_aggravated`; Hunger rising after `action.rouse` is a `change` to `hunger`; a social conflict is an `action.contest` with its rolls and result, followed by `change` messages for the Willpower damage it marked. The engine names none of these: the tags, the result's fields and the value names all come from the ruleset. From stage four a secret, such as a character's clan, reaches only the player who owns it, and a roll that no player may see sends no `action` at all (section 17).

**Opposite check.** A d20 attack reaches the front-end through the same messages: one `action` whose `rolls` hold a single roll with `"sides": 20`, a `result` such as `{"hit": true, "total": 22}` returned by that ruleset's script, and a `change` to the target's `hit_points`. The notice kinds and the budget object are matters of the engine, the same for every ruleset, and who may see each value and each action is the ruleset's data (section 17), so a d20 ruleset that hides a monster's hit points uses the same messages. Nothing in the message set is specific to V5, so a quite different system uses it through data alone.

## 16. Players and turns

Rests on: R-3, D-005, D-007, D-012, D-013, D-015, D-044, D-050, D-063.

A **player** is a person at the table. Each player plays one **player character**: a character that the experience names as one for a player to play, as against a non-player character, whom the Storyteller plays. This section says how an experience names its player characters, how a turn names its player, and in what order turns are played (D-015).

**Player characters.** `experience.toml` lists the player characters by ID, in order (D-050):

```toml
# experience.toml (illustrative only)
players = ["character.wren", "character.ash"]
```

Every session seats all of them; a solo experience lists one. The list is required, holds at least one ID, names only entities that exist, and names none twice; `validate` reports any breach with file, line and column. An entry may be of any kind, since the engine does not know which kinds are characters. The order is the order in which the engine sends each player their copy of a message (section 15).

**A player is named by their character.** Wherever a player must be named (a `turn` message, a message's `viewer`, the save, the context sent to the model, a test case), the name is the ID of their player character. The engine keeps no other name for a player, such as a person's name; a front-end may show one.

**Every turn names its player.** A **turn** is the engine playing one line from one player, with its own narration. The line reaches the engine with the ID of the player character who speaks it: in the API's `turn` message (section 15), and in a test case's turn as `by`, since the key `player` already holds the line (section 12):

```toml
# a turn in a two-player test case (illustrative only)
[[turn]]
by = "character.ash"
player = "I wait in the alley and watch the door."
model = [ { text = "Rain drips from the fire escape above you." } ]
```

A turn may leave out its player only when the experience has one player character, and its player is then that one. A turn that names anything other than one of the player characters is refused.

**Open table.** Any player sends a line when they like. The engine plays lines one at a time, in the order they arrive, each as its own turn with its own narration (D-015). A line that arrives while a turn is being played waits until that turn ends, as in stage three (section 15). Each turn calls the model, so a talkative table spends its budget faster, and quick typists get more of the spotlight. The session's ceiling on tokens (section 14) is shared by every player, and the engine does not limit how often any one of them speaks; a front-end may hold lines back to be fair, but the engine does not.

**Order within a conflict** is kept by the ruleset, not the engine. A ruleset that wants an order, such as initiative in a fight, keeps it as ordinary values in the store, set by an action, and the Storyteller calls on players by name in that order. A player who speaks out of turn is handled by the Storyteller's judgement, like anything else a player says. The engine does not enforce an order (D-015).

**What the Storyteller is told.** The engine's standing instructions (section 14) name the player characters. When there are two or more, they also say that each player's line begins with the ID of the character who speaks it, and that everything the Storyteller narrates is heard by every player (section 17). In the window of recent turns, each line then begins with its player's ID, as in `character.ash: I wait in the alley and watch the door.` A solo context names no one on its lines.

**Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.

**The console.** `play` (section 13) is for one person at a terminal, so it plays only an experience with one player character. `serve` plays any.

**Who may speak for whom.** The engine cannot tell who typed a line, so it trusts the front-end to name the right player. Checking that a person speaks only for their own character belongs to whatever sits in front of the engine (D-044). The text client at one terminal does not check, since everyone there shares the keyboard. The relay of stage five does: each player joins through a link holding a secret key for one seat, and the relay writes that seat's character into every line the player sends, whatever the player's page says (section 19, D-063).

**V5 check.** A **coterie** (a small group of vampires who act together) of two arrives at Elysium. Both player characters are listed in `players`, and both players speak when they like: one talks to the gatekeeper while the other watches the alley. A social conflict between the two characters themselves is an ordinary contest, called by the Storyteller when one presses the other. When a fight breaks out, a V5 ruleset that wants a set order keeps it as a value on each character, set by an action at the start of the conflict, and the Storyteller calls on each character in turn. The engine knows nothing of conflict, order or coteries.

**Opposite check.** A d20 party of four lists its four player characters. Initiative is an integer on each character, rolled into the store by an action when combat starts; the Storyteller calls on players from the highest to the lowest and tells anyone who speaks out of turn to wait. Out of combat the party talks freely, at an open table. Nothing here is specific to V5.

## 17. Visibility and secrets

Rests on: R-1, R-3, R-4, R-6, D-005, D-006, D-008, D-012, D-014, D-043, D-044, D-065.

In play, some things are for one player only, or for the Storyteller only: a character's hidden clan, what a non-player character really wants, a vision that one character alone receives. This section says how an experience declares who may see what, what the engine sends each player, and what it cannot promise (D-014).

**Audience.** The **audience** of a value or an action is who may see it. There are three:

- `everyone`: every player;
- `owner`: the player who owns it, and no other player;
- `storyteller`: no player at all.

The Storyteller (the model) sees everything, whatever the audience. Solo play follows the same rules: the one player sees what everyone sees and what they own.

**Values.** Each value declared in a schema (section 8) may name its audience. A schema file may also set, at its top level, the audience of every value of its kind that names none: this is the ruleset's default for that kind. A value whose declaration and schema file both name none is seen by everyone.

```toml
# rules/schema/character.toml (illustrative only)
audience = "everyone"     # the default for a character's values

[values.clan]
kind = "text"
audience = "owner"        # only the character's own player sees it

[values.attitude]
kind = "integer"
min = -3
max = 3
storyteller = true        # the Storyteller may set it directly (section 10)
audience = "storyteller"  # and no player sees it
```

`audience = "storyteller"` says who may see a value; `storyteller = true` says that the Storyteller may set it directly (section 10). The two are independent.

The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it.

**Actions.** Each action's file may name its audience, which covers the whole `action` message: its name, arguments, result and dice. An action that names none is seen by everyone. An action seen by its owner also says which of its reference parameters names the character whose player sees it:

```toml
# rules/actions/sense.toml (illustrative only)
script = "sense.lua"
audience = "owner"
owner = "character"     # the player of the character named here sees the roll

[params.character]
kind = "reference"
```

If that parameter names an entity that is not a player character, no player sees the action. `validate` reports an audience that is not one of the three words, an `owner` key on an action whose audience is not `owner`, and an action seen by its owner whose `owner` names no reference parameter. The operations an action applies are not part of its message: each `change` they cause goes by its own value's audience. So an action that no player sees can still change a value that everyone sees, and every player then sees the change but not the roll. An action's message is shown or hidden whole: a ruleset cannot show an action's result but hide its dice.

**What each player is sent.**

| Message | Sent to |
|---|---|
| `ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end` | every player |
| `state` | every player, holding only the values that player may see |
| `change` | the players who may see the value it changes |
| `action` | the action's audience |
| `whisper` | the one player it names |
| `error` | the front-end itself, naming no player |

Narration, notices and the budget belong to the session and are the same for everyone. Filtering happens in `engine serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).

**The Storyteller sees everything.** One model context holds the whole store, as in solo play, so model cost does not grow with the number of players. To help the Storyteller keep secrets, the engine marks each value that some player may not see with its audience, in the starting state and in the state snapshot (section 14), for example `(seen by the Storyteller only)` or `(seen by character.ash's player only)`. Its standing instructions say that narration is heard by every player, that a marked value must not be told in narration to a player who may not see it, and that the way to tell one player something is a whisper.

**Whispers.** A **whisper** is something the Storyteller tells one player privately. The model whispers through a built-in tool, `engine.whisper`, offered beside `engine.set_value` (section 10):

| Parameter | Kind | Meaning |
|---|---|---|
| `player` | reference | the player character whose player hears it |
| `text` | text | what the Storyteller tells them |

The tool is offered only when the experience has two or more player characters. The engine checks a call to it like any other: a `player` that is not a player character, or a `text` that is empty once spaces are trimmed, is rejected with the reason, and counts towards the retry limit. An accepted whisper changes no state; the engine sends it to that player alone, as one `whisper` message holding the whole text, not in pieces, and records it in the save (section 9). No tool call in a refused reply is handled (section 11), so a whisper in a refused reply is never sent. In later turns the model sees the whispers of the turns still in the window listed after the state snapshot, each naming its player, and never as its own earlier narration, so that it does not learn to write private words into public narration. When those turns are folded, their whispers go into the summary with who heard them (section 14). The summary is never sent to a player, so it may hold secrets.

**Fixed during play.** An audience is part of the experience's data and does not change during a session (D-014). A secret that a player learns in play reaches them in a whisper, and a ruleset that wants the learning to be exact records it as a value that player can see, such as the fact's ID added to their character's list of known facts by an action. The fact's own text is still seen only by its own audience.

**What the engine cannot promise.** The engine controls every message it builds, but not the Storyteller's words. If the model mentions a secret in public narration, every player reads it; only the standing instructions guard against that (D-014). A secret is as safe as the model's discretion.

**Known gap.** `ready` and `turn_end` carry the state digest of the whole store (section 15), so that a served session can be compared with `engine test`. A player who held the experience's files and the engine could test guesses at a hidden value that changed during play against it. Such a player already knows every starting secret from the files. Even without the files, the digest tells every player that some hidden value changed in a turn, since it moves when nothing they were sent changed (found by the stage-four build review in the two-player example's first turn, where only Marcus's hidden attitude changed). The relay does not send players the digest (section 19, D-065), so the gap remains only where every player's messages are shown whole, as with the text client at one terminal, where the players share one screen anyway.

**V5 check.** A V5 ruleset keeps its secrets in data. Each character's clan is seen by its owner, so a player knows their own character's clan and not the others'. Marcus's attitude and his true allegiance are seen by the Storyteller only. `rules/schema/fact.toml` sets `audience = "storyteller"`, so a fact's text reaches no player through the state feed, while a character's list of known facts is seen by its owner, so a player sees which facts their character knows. Damage on Health and Willpower, which the other characters can see, is seen by everyone. A power of heightened senses is an action seen by its owner: only that player sees the roll, and the Storyteller whispers what the character perceives. A roll to notice someone following the coterie is an action that no player sees, so a failure gives nothing away. A social conflict between two characters is seen by everyone. A pact that two of three characters share is an owner value on each of the two. One interaction needs care: Hunger dice in a public check show the roller's Hunger, so a ruleset that wants Hunger private makes it an owner value and makes the checks that roll it actions seen by their owner. None of this needs an engine change, and the engine knows nothing of clans, Hunger or perception.

**Opposite check.** A d20 ruleset uses the same mechanism through data alone. `rules/schema/monster.toml` sets `audience = "storyteller"`, so no player sees a monster's hit points or armour; the player characters' hit points are seen by everyone; a warlock's patron is an owner value. A Perception check that the Storyteller rolls in secret is an action no player sees, and a vision sent to the cleric alone is a whisper. Nothing in the three audiences, the owner rule or the whisper is specific to V5.

## 18. Authoring with several agents

Rests on: R-4, R-6, D-005, D-011, D-019, D-026, D-060.

Requirement R-6 asks that several AI agents can build one experience at the same time, each on its own part, without overwriting or contradicting each other. Sections 7 and 13 give the layout and the validator. Stage five adds an owner for every part, a check that an agent changed only what it owns, a validator that still checks an agent's part while another part is broken, and warnings, some built in and some written by the experience.

**Owners** (D-019). The `[owners]` table in `experience.toml` names, for each entry at the top level of the experience (a directory or a file), the author who owns it. An owner's name is any text: the engine compares names and gives them no meaning. Every file belongs to the owner of the entry at the top level that holds it.

```toml
# experience.toml (illustrative only)
[owners]
"experience.toml" = "lead-agent"
"lint.toml" = "lead-agent"
rules = "rules-agent"
setting = "setting-agent"
scenes = "scenes-agent"
characters = "characters-agent"
```

The owner of `experience.toml` owns the owners table itself, so an agent that edits the table to claim another's directory is caught by the same check as any other change outside its part. `validate` reports a key that names nothing at the top level as a problem, as it has reported a directory with nothing to own since stage one, and an entry at the top level with no owner as a warning (below). An experience with no owners table has no owners, so every change is outside everyone's part.

**Checking an agent's changes** (D-019). Two subcommands do this. Neither reads version control.

- `engine snapshot <experience>` writes to standard output one line per file in the experience: the file's hash and its path from the experience's directory, with `/` between names, in byte order of the paths. Every ordinary file counts, not only `.toml` and `.lua` files, since an agent can overwrite any file; names that begin with `.` are skipped, as the loader skips them. The hash is the engine's existing 64-bit content hash, which detects any edit but is not meant to resist a collision made on purpose. The caller keeps the snapshot outside the experience, at a path of its own choosing; a snapshot inside it would itself show as a changed file.
- `engine owns <experience> --as <owner>` reads changed paths from standard input, one per line, each relative to the current directory or absolute, as the experience argument is; a path outside the experience is skipped and counted. With `--since <snapshot>` it reads no input, and takes as changed every file added, removed or changed since the snapshot. It reads the owners table as it stands now. For each changed path outside the owner's part it prints one line, naming the path and its owner, and it ends with a count. It exits with code 0 when every changed path is the owner's, 1 when any is not, and 2 for a mistake on the command line, such as an owner the table does not name.

```
$ engine snapshot my_experience > /tmp/before.txt
  (the rules agent works)
$ engine owns my_experience --as rules-agent --since /tmp/before.txt
scenes/elysium_gate.toml: owned by scenes-agent, not rules-agent
1 path outside rules-agent's part
```

The same check from version control, for an agent whose work is committed on its own branch (illustrative only):

```
$ git diff --name-only main -- my_experience | engine owns my_experience --as rules-agent
```

**What `--since` can and cannot tell.** A snapshot shows what changed in a directory, not who changed it. So `--since` names the right agent when that agent worked alone on its copy of the experience: on its own branch or **worktree** (a separate working copy of one repository), or with agents taking turns in one copy. When several agents edit one working copy at the same time, the caller passes each agent's own list of changes instead, for example from the record its tool keeps of the files it wrote.

**Checking one part while another is broken** (D-026). `validate` builds as much of the experience as it can. A file with any problem is left out of the build. Its ID still exists, because IDs come from paths (section 7), so a reference to it still resolves; but nothing that needs what the file says is checked. Everything else is checked as usual, scripts included. A check that could not be made, because it needed a file that was left out, prints as a **note** at the place where the check would have been made:

```
$ engine validate my_experience --only characters
characters/marcus.toml:12:1: note: could not check: depends on rules/schema/character.toml, which has problems
no problems, 1 note
```

For example, an entity's values need its kind's schema file, and a check of a script's parameters needs the action's file. A note is never a problem and never changes the exit code. With `--only <directory>`, `validate` prints the problems, notes and warnings in that directory's files, and exits with code 0 when that directory's own files have no problem. A full `validate`, with no `--only`, is still the final word on the whole experience: it exits with code 0 only when no file has a problem. `engine test`, `play` and `serve` still need an experience with no problem at all, since a test case plays the whole game.

**Warnings** (D-060). A **warning** marks something that is probably a mistake but does not stop the experience working. `validate` prints each as `file:line:column: warning: message`. Warnings do not change the exit code unless `--strict` is given; then any warning among those printed makes the run fail with code 1. Five warnings are built in, each meaningful for any ruleset:

| Warning | Given for |
|---|---|
| nothing refers to this entity | an entity that no other file names: in a reference value, in a list, as `start`, in `players`, or as the name of a schema value (as each trait is named on characters). Test cases do not count |
| no action uses this script | a script that no action's file names |
| no test case calls this action | an action that no test case's canned replies call |
| empty text | a text value written in an entity's file as empty, or as spaces only |
| no owner | an entry at the top level of the experience that the owners table does not name |

The first and third look across the whole experience, so they are given only when no file has a problem; while a file is left out they could be wrong. For the third, `validate` reads the test cases, but only to find the actions they call; every other check of a test case stays with `engine test`. Two warnings that might be expected are not on the list. A file name outside lower-case letters, digits and underscores is already a problem, under section 7's naming rule. And "a fact that nothing cites" is the first warning, since the engine does not know which kind of entity is a fact.

**The rule file** (D-060). An experience may add warnings of its own in `lint.toml`. It is the one file besides `experience.toml` allowed at the experience's top level, and it has an owner in the owners table like any other entry. It holds a list of rules. Each rule names the files it covers by a pattern of their paths, and says one or more of these: values that each of those files must set itself (`require`); a pattern that each file's name must match (`name`); and limits on the length of a text value (`max_length`, in characters) or on the number of items in a list (`max_items`). A rule may carry a `message`, shown with each warning it gives, to tell the agent why. Patterns are simple wildcards, in which `*` stands for any run of characters within one name and `?` for any one character. They are not regular expressions, so they mean the same on both platforms and cannot run away on a long name.

```toml
# lint.toml (illustrative only)
[[rule]]
files = "characters/*.toml"
require = ["name", "concept", "clan"]
max_length = { concept = 120 }
message = "Every character has a name, a one-line concept and a clan."

[[rule]]
files = "setting/facts/*.toml"
max_length = { text = 1500 }
message = "A fact is a short statement; split a long one into several facts."
```

A breach of a rule is a warning at the file and value concerned, naming the rule's line in `lint.toml`. `validate` checks the rule file itself: a key it does not know, a pattern it cannot read, or a value name that no schema declares is a problem in `lint.toml`, reported to its owner like any other problem.

**V5 check.** A V5 experience built by five agents gives `rules/` to a rules agent (clans, Disciplines, and the scripts for checks, Rouse Checks and contests), `setting/` to a setting agent (the Prince, the Baron of the docks, Marcus's debt), `scenes/` and `characters/` to an agent each, and `experience.toml`, with the Storyteller's instructions and the owners table, to a lead. The scenes agent's `validate --only scenes` still checks its scenes while the rules agent is half-way through a broken Discipline file, and notes the checks that needed it. Its `owns` reports the moment it edits Marcus's file to suit a scene. The experience's `lint.toml` requires a clan on every character and keeps every fact short. The fixed warnings catch a fact no character knows and a Discipline no test case uses. Nothing here names a clan or a Discipline: ownership is by path, the warnings are about references, scripts, tests and owners, and the house style is data.

**Opposite check.** A d20 dungeon built the same way gives classes and spells to a rules agent, rooms to a scenes agent and monsters to a characters agent. Its `lint.toml` requires `hit_points` and `armour_class` on every monster and caps a spell's description, and the same fixed warnings catch a room that nothing leads to and a spell that no test casts. Every mechanism here works through data alone.

## 19. The relay

Rests on: R-1, R-3, R-7, D-013, D-014, D-015, D-044, D-045, D-049, D-061, D-062, D-063, D-064, D-065, D-070.

The relay lets players on other machines join a session. It is a program outside the engine (R-1): to the engine it is one front-end, as the text client is, and to the players it is a small web server. It is the program D-044 left to stage five, and it changes nothing in the engine: `engine serve` keeps its one connection, its one thread and its one writer per save.

**The program** (D-049). `engine-relay` (its released name is chosen in stage seven, D-067) lives in its own directory, `relay/`. It is written in C++, built by CMake and run by CTest on both target platforms, like the client (D-045), and it includes no engine header and links no engine library. It uses the vendored nlohmann/json to read the engine's messages and cpp-httplib to serve HTTP (D-061). Unlike the engine, it uses threads: cpp-httplib answers each request on a thread from a pool, and one more thread reads the engine's output. The rule that engine code starts no thread belongs to the engine, and the relay is not the engine.

```
engine-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats]
             <engine> <experience> [<serve argument>...]
```

**One relay, one session** (D-065). The relay starts `<engine> serve <experience>`, with any serve arguments given (such as `--save` or `--scripted`), as a child process, and reads its standard output, as the client does. Once `ready` has arrived for every player character, it makes one **key** for each player character (a random number of 128 bits, from the operating system's secure source of random numbers, written as 32 hexadecimal characters) and prints one join link per player character on its standard output, such as `character.wren http://127.0.0.1:8080/play/3f9c…`. The host gives each player their link (D-063). The keys are new each time the relay starts, so continuing a saved session later means handing out new links.

**Where it listens** (D-063, D-065). By default the relay listens on the local machine only (`127.0.0.1`), so nobody else can reach it by accident. `--listen` names another address, such as `0.0.0.0` for every network the machine is on. The relay speaks plain HTTP, so keys and lines cross the network unencrypted. Encryption is left to a web server put in front of it, a **reverse proxy**, which takes the players' HTTPS requests and passes them on to the relay; `--url` then gives the public address that the printed links should use. Whenever the relay listens beyond the local machine and `--url` does not begin with `https://`, it warns on standard error that keys and lines travel unencrypted. A proxy in front must not hold back the stream of messages until it ends (in nginx, for example, `proxy_buffering off`). A key travels in the address, so it can appear in a browser's history and in a proxy's log.

**What a player's browser uses.** Three paths, each beginning with the seat's key:

| Request | What it does |
|---|---|
| `GET /play/<key>` | Sends the page (below) |
| `GET /play/<key>/events` | Opens this seat's stream of messages, as server-sent events |
| `POST /play/<key>/line` | Sends one line the player typed, as the body, in UTF-8 |

A key the relay did not make is answered with 404 Not Found and nothing else. These three paths are the relay's whole interface to players. They are written down here so that another front-end, such as a page of the user's own, can use them instead of the relay's page.

**The stream** (D-062). Each message for a seat is one server-sent event (section 11): an `id:` line holding the message's number, counting from 1 for each seat, and a `data:` line holding the message as one line of JSON. A browser's built-in `EventSource` reconnects by itself when a connection drops, naming the last number it received in a `Last-Event-ID` header, and the relay then sends every later message before carrying on. So the relay keeps every message for every seat for the whole session: at the two-player example's rate, about 4 KB a player a turn. A seat may have more than one stream open, such as in two browser tabs, and each receives everything. When a stream has been quiet for 15 seconds the relay sends a comment line, which the browser ignores, so that a proxy does not drop the quiet connection, as the HTML standard advises.

A seat receives:

- every message the engine addresses to that seat's player character by its `viewer` field (section 15), in the order the engine sent them, unchanged except that `ready` and `turn_end` lose their `digest` field (D-065, section 17). The relay reads no other field of a message beyond `type` and, on `turn_end`, `budget.spent`;
- an `error` of kind `bad_message` refusing a line this seat sent (below);
- an `error` of kind `failed`, if the session fails, as every seat does;
- messages from the relay itself, of type `relay`, each with a `kind` and a `text` for showing: kind `refused` when the relay itself refuses one of this seat's lines, and kind `ended` when the session is over. A front-end ignores message types it does not know (section 15), so these break nothing.

**Lines** (D-063, D-065). The relay builds each `turn` message itself, from the seat's character and the line's text, so a page can neither speak for another character nor send any other kind of message. It writes lines to the engine's standard input one at a time, in the order they arrive from all seats, and keeps the seat of each in a queue. The engine answers every line it reads with exactly one `bad_message` or one `turn_start` to every player (section 15). So on each `bad_message` the relay takes the first seat off the queue and sends the error to that seat alone; on the first copy of each `turn_start` it takes the first seat off the queue and does nothing more, since `turn_start` already goes to every player. The relay itself refuses, with a `relay` message of kind `refused` to that seat and nothing sent to the engine: an empty line; a line longer than 4,000 bytes; and every line once a `turn_end` has reported the session's budget spent, since a turn sent then would record the line and call no model (section 15).

**Joining late, leaving and coming back** (D-065). Play can begin as soon as the links are printed. A seat whose player has not yet joined still has its messages kept, and receives all of them, from `ready` on, when the player joins. A player who closes the page, or whose connection drops, affects only their own stream; they come back with the same link, and their stream resumes where it stopped. No player can stop the session.

**Ending** (D-065). The session ends in one of three ways. The host stops the relay, by ending its standard input or typing `/quit` there, as with the client, or by interrupting it; the relay then closes the engine's standard input, and the engine plays and saves any turns already sent, and exits (section 15). Or the engine fails, sending an `error` of kind `failed`, which the relay sends to every seat. Or the engine's output ends for any other reason. In each case the relay sends every seat a `relay` message of kind `ended`, closes every stream, refuses any further request, and exits with the engine's exit code, or with code 1 if it could not start the engine. If the engine fails before `ready`, no link is printed: the relay copies the engine's standard error to its own and exits.

**The log** (D-065). `--log <file>` records every line read from the engine, digest included, and every line written to it, in the order the relay handled them, as the client's `--log` does. Tests compare the digests there with those `engine test` prints; the players never see them.

**The page** (D-064). One HTML file, `page.html`, with its script and styles inside it, no framework and no build step. The relay reads it once, when it starts: from `--page` if given, otherwise from beside the relay program, where the build puts it; and it serves it at `/play/<key>`. The page opens the seat's stream and posts each line the player types. It shows the narration as it arrives, replaced by `turn_end`'s whole narration, and removes a reply's text on a `discard`; each `turn_start` as the speaker's line, naming their character; notices; rolls; whispers, marked as private; refusals; and a sheet of the player's own visible values, built from `state` and `change`. It ignores fields and message types it does not know. It is checked by hand, not by an automated test: `tests/acceptance/RELAY_CHECK.md` plays the two-player example's scripted test case in two browsers, with no API key.

**How it is tested.** A C++ test, run by CTest on both target platforms, starts the relay on a free port of the local machine with `--scripted` and the two-player example's test case, and speaks HTTP to it with cpp-httplib's own client. It joins both seats, sends the test case's lines from the right seats, reconnects with `Last-Event-ID`, tries a wrong key, sends a line the engine refuses, and closes one seat's stream part-way. It compares what each seat receives with what `engine serve --scripted` sends that viewer, less `digest`, and the digests in the relay's log with those `engine test` prints. It uses no network beyond the local machine.

**Footprint.** Each open stream holds one of cpp-httplib's threads until it closes, so the relay sizes its pool for eight players with two streams each, plus their lines; and it holds every seat's messages in memory. Section 3 gives the relay a budget of 50 MB of resident memory with eight players joined, which `--stats`, as on `serve`, lets a test check.

**V5 check.** A coterie of three plays from three homes. Each player's clan reaches only their own browser, as do the roll of their own Auspex and the Storyteller's whisper of what they perceive; the roll to notice someone following the coterie reaches nobody; and Marcus's attitude changing moves no digest that any player sees. Every player sees a social conflict between two of the characters, and its Willpower damage. The relay does all this by `viewer` alone and knows nothing of clans, Auspex or Willpower: who may see what is settled by the ruleset's audiences, in the engine (section 17).

**Opposite check.** A d20 party of four joins the same way: the monsters' hit points, hidden by their schema's audience, reach no browser; the warlock's patron reaches only the warlock's player; initiative and damage reach everyone. The relay's paths, keys, numbering and refusals know nothing of any rules system.

## Parts written at later stages

Stage six (the Storyteller) and stage seven (packaging and release) are written into this document when each is planned (D-069). Until then the programs keep the names used here (D-067).
