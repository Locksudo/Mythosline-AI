Revision: 3

# BRIEF-S4-04: The session: named turns, marks and whispers

## Goal

Make the session play a table of players. Every turn names its player: `play_turn` takes the player whose line it is, the save records it, and in a session with two or more player characters every line the model is sent begins with its player's ID. The Storyteller's context names the player characters, marks every value that some player may not see with its audience, and says how to keep a secret. A new built-in tool, `engine.whisper`, lets the model tell one player something privately: the session checks the call, saves the whisper, tells a listener of it, and lists the whispers of recent turns in later turns' context. A continued session reads players and whispers back from its save, and plays on exactly as if it had never stopped. A solo session plays as before, apart from a players section at the end of its standing instructions and the marks on any secret value.

## Where this brief sits

Phase 2 of stage four. It starts once BRIEF-S4-01 (players and audiences in the data: `Game::players`, `ValueDecl::audience`, `ActionDecl::audience` and `owner`, `viewers_of`) and BRIEF-S4-02 (save format 2: `LogRecord::player`, `RecordType::Whisper`) are merged; BRIEF-S4-03 (the client) may still be running, and touches none of your files. BRIEF-S4-05 (`engine serve` at protocol 2, test cases naming players) is built on what you write and starts once you are merged, so keep to the interface below exactly.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to three of its build are finished and merged on `main` (commit 5412d76 or later). You are working on stage four, group play. You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only by asking the engine to run an **action** through a **tool call** (a structured request the model returns alongside its text).
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact). Each entity is one file, and its **ID** comes from its path (`characters/marcus.toml` is `character.marcus`). An ID is the kind, a dot and the file's name.
- **Player:** a person playing in a session. **Player character:** a character that the experience lists for a player to play; every other character is played by the Storyteller. A player is named everywhere by the ID of their player character.
- **Audience:** who may see a value or an action: `everyone` (every player), `owner` (the player whose character holds it, and no other) or `storyteller` (no player). The Storyteller sees everything.
- **Whisper:** something the Storyteller tells one player privately, through the engine's built-in tool `engine.whisper`.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type.
- **API:** the agreed set of messages through which a front-end runs a session (design section 15). They are lines of JSON on the engine's standard input and output. From stage four every message from the engine but `error` is addressed to one player, its **viewer**.
- **Token:** the unit of text a model provider counts and charges by.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies, a seed or a list of dice, and the state expected at the end. `engine test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage four (design section 2, quoted)

> Two to eight players in one session, taking turns at an open table, with information that only one player or only the Storyteller can see.
>
> **What is built**
>
> - Players and turns (section 16): the player characters listed in `experience.toml` (D-050), and a player named on every turn: in the `turn` message, in the context sent to the model, in the save and in test cases. Lines from any player are played one at a time, in the order they arrive.
> - Visibility and secrets (section 17): an audience on every declared value and every action, checked by `validate`; the built-in `engine.whisper` tool; the Storyteller's context marking what some player may not see; and `engine serve` sending each player their own, filtered copy of every message.
> - The front-end API at protocol 2 (section 15): every message for a player names that player, `ready` lists the player characters, a `turn` names its player, a turn begins with `turn_start`, a whisper arrives as `whisper`, and the state feed is filtered and no longer provisional.
> - Save format 2 (section 9): the record of each player's line names its player, and whispers are saved. A format-1 save is refused.
> - The secret cases in the sample ruleset, not in the engine: a clan seen only by its character's player, a non-player character's attitude and allegiance seen only by the Storyteller, facts whose text no player is sent, a roll that only its character's player sees, and a roll that no player sees. The sample stays a solo experience with one player character, so `play` and the live checks are unchanged.
> - A second, small experience in `examples/` with two player characters, a copy of the sample's ruleset in its `rules/`, and test cases for group play.
> - The text client playing a group session at one terminal (D-051): it plays every player character, each typed line beginning with the name of the character who speaks it, and shows each message once, marked when it was for only some players. In `tests/acceptance/LIVE_CHECK.md`, a new part plays a live two-player session through the client.
>
> **Done when**
>
> - `validate` passes on both sample experiences, and reports with the right file, line and column an audience that is not `everyone`, `owner` or `storyteller`, an action seen by its owner whose `owner` names no reference parameter, and an entry in `players` that names no entity;
> - a scripted two-player test case played through `engine serve --scripted`, with lines from both players, shows each player exactly the messages they may see and no others, with no network, on both target platforms: a value seen by its owner reaches only that player's `state` and `change` messages; a value seen by the Storyteller only reaches neither player; an action seen by its owner reaches only that player and one seen by the Storyteller only reaches neither, while the `change` messages each one causes follow their own values' audiences; a whisper reaches only the player it names; and `turn_start`, the narration, notices, the budget and `turn_end` reach both;
> - that test case ends on the same state digest through `engine serve --scripted` as through `engine test`, and a two-player test case that continues from its save part way through (`resume`), with a whisper before the stop, passes under `engine test`, so named turns and whispers survive a save and a resume;
> - a scripted test of the request sent to the model shows, in a two-player turn, every line of the window and the new line beginning with its player's ID, every value hidden from some player marked with its audience, the window's whispers listed after the state, and `engine.whisper` among the tools;
> - a format-1 save is refused with a message that names its format;
> - the client, without linking to the engine, plays the two-player test case through `engine serve --scripted` at one terminal, with lines from both players, and shows each message once, marking those sent to one player only, with no network, on both target platforms (D-051);
> - a session played through the client against the Anthropic backend with two players at one terminal can be saved, stopped and continued, and shows each whisper marked with its player (`LIVE_CHECK.md`, run by hand; D-051);
> - every earlier test still passes on both target platforms, changed only where protocol 2, save format 2 or the sample's new values change what it reads, and `engine serve` stays within the hardware budget in section 3 playing the two-player test case.
>
> **Not in stage four:** HTTP, and a relay program that carries the API over it to players on other machines (D-049, stage 5); more than one front-end attached to one session, since every player's lines come through the one front-end; seating fewer players than the experience lists (D-050); visibility that changes during play; a line from a player that only the Storyteller hears; the engine enforcing an order of play; a viewer who sees everything; any guarantee that narration never reveals a secret; cancelling a turn, and raising the ceiling of a running session.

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
| nlohmann/json (`third_party/nlohmann/json.hpp`, included as `<json.hpp>` through the `nlohmann_json` CMake target) | `.cpp` files only, never a header under `include/`; also the client under `client/` |
| Lua (`third_party/lua/`) | files under `src/script/` only |
| libcurl | `src/model/anthropic_backend.cpp` only |

The **client** (`client/`, the program `engine-client`) is a separate program outside the engine. It includes no engine header (nothing from `include/engine/` or `src/`) and links no engine library (no CMake target whose name starts with `engine_`, not even `engine_warnings`). It may use the vendored nlohmann/json header through the `nlohmann_json` target, and nothing else from `third_party/`. The test `client_independent` checks this.

### Repository layout and who owns what in stage four

The repository is as stage three left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the model interface's two backends), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop), `src/cli` (the `engine` program, built as `build/engine`: `validate`, `test`, `play` and `serve`), `client/` (the text client `engine-client`, a separate program), `examples/v5_sample` (the sample V5 experience, with eight test cases) and `tests/acceptance`. Public headers are in `include/engine/`. Stage four adds a second example experience in `examples/`.

Stage four is built by seven briefs. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything.

| Path | Owner |
|---|---|
| `include/engine/schema.hpp`, `include/engine/game.hpp`, `src/game/**`, `tests/game/**`; and the one `players` line added to each `experience.toml` under `tests/session/fixtures/`, `tests/cli/fixtures/` and `examples/v5_sample/` | BRIEF-S4-01 (players and audiences in the data) |
| `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; for the change of format only, the save header's format number in `src/session/session.cpp` and the player records that `tests/session/save_tests.cpp` and `tests/session/context_tests.cpp` write or expect | BRIEF-S4-02 (save format 2) |
| `client/**` | BRIEF-S4-03 (the client at a shared table) |
| `include/engine/session.hpp`, `src/session/**`, `tests/session/**`; for the change to `play_turn`'s signature only, its one call in each of `src/cli/console.cpp`, `src/cli/test_runner.cpp` and `src/cli/serve.cpp` | BRIEF-S4-04 (the session: named turns, marks and whispers) |
| `src/cli/**`, `tests/cli/**` | BRIEF-S4-05 (the command line: test cases, `play` and protocol 2) |
| `examples/**`, `tests/acceptance/expected_test_output.txt`, `tests/acceptance/expected_client_gate_guard.txt`; and, for the sample's new test case only, the count of test cases played in `tests/acceptance/serve_digests_match.cmake` | BRIEF-S4-06 (the sample's secrets and a two-player example) |
| `tests/acceptance/**`, `README.md` | BRIEF-S4-07 (acceptance) |

Files pass from one brief to a later one only once the earlier brief is merged: BRIEF-S4-01's `players` lines pass to S4-04, S4-05 and S4-06 with the rest of their directories; BRIEF-S4-02's lines in `src/session/` and `tests/session/` pass to S4-04; BRIEF-S4-04's three lines in `src/cli/` pass to S4-05; BRIEF-S4-06's two files and one count in `tests/acceptance/` pass to S4-07. Every public header not named above is frozen (`model.hpp`, `store.hpp`, `value.hpp`, `dice.hpp`, `script_host.hpp` and the rest), and so are `src/common`, `src/loader`, `src/store`, `src/dice`, `src/model`, `src/script`, `tests/loader` and `.github/workflows/build.yml`: do not change them. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. You may add private headers inside your own `src/<part>/` directory. Each engine part builds one static library from its `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, with the CTest label of its part (for example `LABELS session`); the client's tests carry the label `client`.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 players and audiences in the data, 02 save format 2, 03 the client at a shared table | at once; these three run in parallel |
| 2 | 04 the session | 01 and 02 are merged (03 may still be running) |
| 3 | 05 the command line | 04 is merged |
| 4 | 06 the sample's secrets and a two-player example | 05 is merged |
| 5 | 07 acceptance | 03 and 06 are merged |

Briefs that run at the same time own disjoint files, so their work can be merged in any order.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux. Token counts are `std::int64_t` wherever they are added up.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable. Engine code starts no thread and no process.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order. Wherever players are listed or messages are copied to several players, use the order of the experience's `players` list.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing.
- Add a new member at the end of an existing struct, so that code which initialises it by position keeps working.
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

To build without libcurl (tests never need it), add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`: CTest 4.x prints `100% tests passed out of N`, and older versions print `100% tests passed, 0 tests failed out of N`. Either is a pass. At the start of stage four there are 144 tests in a normal build and 146 in one without libcurl (which adds `cli_play_no_backend` and `cli_serve_no_backend`) on Linux, and one fewer on Windows (143 and 145), where `client_terminal`, which needs a POSIX terminal, is not built.

The continuous-integration workflow (`.github/workflows/build.yml`) builds and tests on both platforms for every push. If you can run only one platform yourself, run that one, say so in your report, and rely on the workflow for the other.

No test may reach the network or need an API key. Nothing you do in this brief calls the Anthropic API: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

From the design's section 16 (players and turns), quoted:

> **Every turn names its player.** A **turn** is the engine playing one line from one player, with its own narration. The line reaches the engine with the ID of the player character who speaks it: in the API's `turn` message (section 15), and in a test case's turn as `by`, since the key `player` already holds the line (section 12):
>
> ```toml
> # a turn in a two-player test case (illustrative only)
> [[turn]]
> by = "character.ash"
> player = "I wait in the alley and watch the door."
> model = [ { text = "Rain drips from the fire escape above you." } ]
> ```
>
> A turn may leave out its player only when the experience has one player character, and its player is then that one. A turn that names anything other than one of the player characters is refused.
>
> **Open table.** Any player sends a line when they like. The engine plays lines one at a time, in the order they arrive, each as its own turn with its own narration (D-015). A line that arrives while a turn is being played waits until that turn ends, as in stage three (section 15). Each turn calls the model, so a talkative table spends its budget faster, and quick typists get more of the spotlight. The session's ceiling on tokens (section 14) is shared by every player, and the engine does not limit how often any one of them speaks; a front-end may hold lines back to be fair, but the engine does not.
>
> **Order within a conflict** is kept by the ruleset, not the engine. A ruleset that wants an order, such as initiative in a fight, keeps it as ordinary values in the store, set by an action, and the Storyteller calls on players by name in that order. A player who speaks out of turn is handled by the Storyteller's judgement, like anything else a player says. The engine does not enforce an order (D-015).
>
> **What the Storyteller is told.** The engine's standing instructions (section 14) name the player characters. When there are two or more, they also say that each player's line begins with the ID of the character who speaks it, and that everything the Storyteller narrates is heard by every player (section 17). In the window of recent turns, each line then begins with its player's ID, as in `character.ash: I wait in the alley and watch the door.` A solo context names no one on its lines.
>
> **Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.

From section 17 (visibility and secrets), quoted:

> The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it.
>
> **Actions.** Each action's file may name its audience, which covers the whole `action` message: its name, arguments, result and dice. An action that names none is seen by everyone. An action seen by its owner also says which of its reference parameters names the character whose player sees it:
>
> […]
>
> **The Storyteller sees everything.** One model context holds the whole store, as in solo play, so model cost does not grow with the number of players. To help the Storyteller keep secrets, the engine marks each value that some player may not see with its audience, in the starting state and in the state snapshot (section 14), for example `(seen by the Storyteller only)` or `(seen by character.ash's player only)`. Its standing instructions say that narration is heard by every player, that a marked value must not be told in narration to a player who may not see it, and that the way to tell one player something is a whisper.
>
> **Whispers.** A **whisper** is something the Storyteller tells one player privately. The model whispers through a built-in tool, `engine.whisper`, offered beside `engine.set_value` (section 10):
>
> | Parameter | Kind | Meaning |
> |---|---|---|
> | `player` | reference | the player character whose player hears it |
> | `text` | text | what the Storyteller tells them |
>
> The tool is offered only when the experience has two or more player characters. The engine checks a call to it like any other: a `player` that is not a player character, or a `text` that is empty once spaces are trimmed, is rejected with the reason, and counts towards the retry limit. An accepted whisper changes no state; the engine sends it to that player alone, as one `whisper` message holding the whole text, not in pieces, and records it in the save (section 9). No tool call in a refused reply is handled (section 11), so a whisper in a refused reply is never sent. In later turns the model sees the whispers of the turns still in the window listed after the state snapshot, each naming its player, and never as its own earlier narration, so that it does not learn to write private words into public narration. When those turns are folded, their whispers go into the summary with who heard them (section 14). The summary is never sent to a player, so it may hold secrets.
>
> **What the engine cannot promise.** The engine controls every message it builds, but not the Storyteller's words. If the model mentions a secret in public narration, every player reads it; only the standing instructions guard against that (D-014). A secret is as safe as the model's discretion.

From section 14 (context and cost), quoted:

> **The layout.** The engine assembles the context in a fixed order, from the material that never changes to the material that changes every turn:
>
> 1. **Unchanging material:** the standing instructions to the Storyteller, the definitions of the actions it may call, and the **starting state**: every entity as it stood when the session began, the setting's facts among them (D-034). These do not change during a session. From stage four the engine's part of the standing instructions names the player characters and says how to keep a secret, and each value that some player may not see is marked with its audience, here and in the state snapshot (sections 16 and 17).
> 2. **The scene and the summary:** the current scene, and a running **summary**: a short account, in the model's own words, of the story from turns that are no longer sent in full.
> 3. **The state snapshot:** every value that now differs from the starting state, written out by the engine afresh at the start of every turn from the entity store (section 8); each replaces the starting value it names (D-034). It is not written by the model.
> 4. **The recent turns:** the last few turns, word for word (the player's text and the narration), then the player's new input. When the experience has more than one player character, each line begins with the ID of the player character who spoke it (section 16).
>
> The context is assembled once at the start of a turn and stays the same for every call within that turn; outcomes during the turn reach the model through tool results, as in stage one (section 10). The system text carries only the unchanging material, and everything from the scene onwards comes after it.
>
> From stage four, the part sent at the start of each turn (the scene, the summary and the state snapshot) ends with the whispers made in the turns still in the window, each naming its player (section 17). A whisper is never sent to the model as its own earlier narration.
>
> **The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model through the starting state or, once it has changed, through the state snapshot. The standing instructions tell the Storyteller that a value in the state snapshot replaces the starting value it names, and that the starting state and the snapshot win wherever the summary disagrees with them (D-034). When turns are folded, their whispers are folded with them, and the model is asked to say who heard each. No player is ever sent the summary, so it may hold what one player alone has learned (section 17).

From section 10 (what the engine decides), quoted:

> Besides the ruleset's actions, the engine offers the model two tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes, and from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17). Both are checked like any other call, and a rejected call counts towards the retry limit.

From section 15 (the front-end API), quoted: what `engine serve` (BRIEF-S4-05) does with what your listener reports.

> **Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. From stage four `play_turn` also takes the player whose line it is, and the listener gains a function for a whisper. `serve` makes each viewer's copy of every message, filtering what the listener reports by audience (section 17) between the session and its output; the session itself filters nothing. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).
>
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made.

From section 9 (saving and loading), quoted:

> - from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.

## What is there now

Read `src/session/` before you start; these are the places you change:

- `session.cpp`, `Session::play_turn(player_input, listener)`: refuses input that is not valid UTF-8 (`std::invalid_argument`) before logging anything, appends a `Player` record, builds the `Request` (`system_`, `tool_defs(game)`, the opening block, then `turn_messages(transcript_, folded_, opening, input)`), estimates and folds, then runs the model loop. Tool calls go through `handle_call`, which handles `engine.set_value` itself (when offered) and runs any other call as an action. `tell_applied` tells the listener of an applied action and its operations. The turn ends with a `Narration` record, `transcript_.emplace_back(player_input, narration)` and a snapshot.
- `Session::resume`: replays the log's operations and rolls, then walks every record, building the transcript from `Player` and `Narration` records, taking the last `Summary` and adding up `Usage`. It rebuilds `last_prefix_bytes` from the last turn's opening block as that turn built it.
- `transcript_` is `std::vector<std::pair<std::string, std::string>>`, (player's line, narration) per turn, declared in `include/engine/session.hpp`.
- `prompt.cpp`: `system_text` (the game's instructions, `## The setting when the session began` with every value as `<id>.<name> = <value>`, then `## How to act`), `opening_block` (`## Current scene: …`, `## The story so far`, `## The state now`), `fold_prompt` (`### Turn <n>`, `Player: <line>`, `Storyteller: <narration>`), `tool_defs` (one tool per action in ID order, then `engine.set_value` if any value is writable) and the estimates.
- `tool_calls.cpp`: `read_set_value` is the model for checking a built-in tool's arguments (`check_keys`, then each field), and `set_value_json()` gives `{"ok":true}`.
- After BRIEF-S4-02, the constructor writes a format-2 header and every `Player` record holds an empty `player`, which you fill in. `Session::resume` ignores `Whisper` records until you handle them.
- `tests/session/`: `turn_tests.cpp`, `save_tests.cpp`, `context_tests.cpp` and `listener_tests.cpp` call `play_turn` 114 times between them (on 113 lines), on the fixtures in `tests/session/fixtures/` (whose one player character BRIEF-S4-01 has listed: `character.guard` for `gate`, `character.goblin` for `crypt`, `scene.hall` for `mismatch`, `character.marcus` for `vigil`).
- Three callers in `src/cli/` are yours for the change of signature only: `session->play_turn(line)` in `play_session` (`console.cpp`), `session->play_turn(turn.player)` in `run_test_case` (`test_runner.cpp`) and `session.play_turn(text, listener)` in `serve_session` (`serve.cpp`).

## Interfaces you must honour

In `include/engine/session.hpp`:

Add at the end of `AppliedAction`:

```cpp
    std::string owner;  // an action seen by its owner (Audience::Owner): the entity its owner
                        // parameter named; empty for any other action
```

Change the comment on `TurnListener::on_operation` to say that it feeds the state feed, which `engine serve` filters by audience (design section 17), and add at the end of `TurnListener`:

```cpp
    // The Storyteller whispered `text` to the player of `player`, one of Game::players: called
    // once for each whisper accepted, when its call is handled and after it is saved.
    std::function<void(const std::string& player, const std::string& text)> on_whisper;
```

Add before `class Session`:

```cpp
// One turn as the session keeps it, for the window, the summary and a resume (design sections 14
// and 16).
struct PlayedTurn {
    std::string player;     // the player character whose line it was
    std::string line;       // the line, as played
    std::string narration;  // the turn's narration; empty if the Storyteller said nothing
    std::vector<std::pair<std::string, std::string>> whispers;  // (player, text), in the order made
    friend bool operator==(const PlayedTurn&, const PlayedTurn&) = default;
};
```

Replace `play_turn`'s declaration with:

```cpp
    // Plays one turn: `player_input`, the line of `player`, one of Game::players. Throws
    // std::invalid_argument, before anything is logged or sent, if `player` is not one of them or
    // the line is not valid UTF-8. `listener` is told of the turn as it is played; the session
    // streams the model's text only when `listener.on_text` is not empty.
    TurnResult play_turn(const std::string& player, const std::string& player_input,
                         const TurnListener& listener = {});
```

and change `transcript_` to `std::vector<PlayedTurn> transcript_;`. Nothing else in the header changes. The one-line form of `play_turn` is gone: every caller names the player.

## What to build

### 1. The player of a turn

`play_turn` refuses a `player` that is not one of `Game::players` with `std::invalid_argument("'<player>' is not a player character of this experience")`, checked before the UTF-8 check, so that nothing is logged, sent or called. The `Player` record holds the player in `LogRecord::player`. The turn is kept as a `PlayedTurn`.

In the three callers in `src/cli/`, pass `game.players.front()` as the player, and add the comment `// BRIEF-S4-05 names the player.` on the line before. That keeps `play`, `engine test` and `engine serve` working exactly as today for every existing experience, all of which have one player character. Change nothing else in `src/cli/`.

### 2. What the model is sent

Every text below is exact; the session tests compare it byte for byte. `<IDs>` is the player characters' IDs in order, joined as `a`, `a and b`, `a, b and c`. "Group play" means two or more player characters.

**The standing instructions.** `system_text` ends, after the `## How to act` paragraph, with:

```

## The players
<the players line>
<the secrets line, if any value is marked>
<the whisper line, in group play>
```

- The players line, solo: `One player plays <ID>.` In group play: `<n> players play, one character each: <IDs>. Each player's line begins with the ID of the character who speaks it, such as "<first ID>: I wait." Everything you narrate is heard by every player.`, with `<n>` in digits.
- The secrets line, present when at least one value of `Game::entities` is marked (below): `A value marked "(seen by ...)" is a secret from every player the mark does not name: never reveal it in narration to a player who may not see it.`
- The whisper line, in group play only: `To tell one player something privately, call engine.whisper: only that player hears it.`

Each line ends in `\n`. The system text stays the same bytes for the whole session and for a continued one.

**Marks.** A value is **marked** when some player character's player may not see it: when `viewers_of(game, decl.audience, <entity ID>)` holds fewer IDs than `Game::players`, `decl` being the value's declaration (`game.schema.find(<entity's kind>, <name>)`; a value with none is not marked). The mark follows the value on its line, after one space: `(seen by the Storyteller only)` when no player may see it, and `(seen by <ID>'s player only)` when one may. (Two or more but not all cannot happen with the three audiences; if it did, write `(seen by the players of <IDs> only)`.) Marks are written on every value line of `## The setting when the session began` and of `## The state now`, for example `character.marcus.attitude = 1 (seen by the Storyteller only)`. The value lines under `## Current scene` carry the same marks, the scene being the entity that holds them. In a solo session a value its one player owns is not marked, since that player may see it.

**Lines.** In group play, the text of each user message that carries a player's line, in the window and the new one, is `<ID>: <line>`: `character.ash: I wait in the alley and watch the door.` In a solo session it is the line alone, as today. The opening block is still the first text block of the first user message.

**Whispers in the opening block.** When any turn still in the window (the turns sent word for word, `transcript_` from `folded_` on) has whispers, the opening block ends with:

```

## Whispers in the turns below
To <ID>: <text>
```

one line per whisper, in the order made, each ending in `\n` as `append_body` ends a body. With no whisper in the window the section is left out, so a solo opening block is unchanged. Whispers made in the turn being played are not in its opening block: within that turn the model sees each one only as its own call to `engine.whisper` and the answer `{"ok":true}`.

**The tool.** In group play only, `tool_defs` adds `engine.whisper` after `engine.set_value` (or after the actions when `engine.set_value` is not offered), with parameters `player` (reference) and `text` (text), in that order, and the description `Tell one player something privately, such as what only their character perceives: only the player of the character named in 'player' hears it. Give a player character's ID in 'player' and what you tell them in 'text'. The player characters: <IDs>.`

**The summary call.** In a solo session `fold_prompt` is unchanged. In group play:

- the instructions gain, at their end, ` A whisper was heard by one player alone: if the story so far keeps what was whispered, say who heard it.`
- each turn reads `### Turn <n>`, then `Player (<ID>): <line>`, then `Storyteller: <narration or (no narration)>`, then one line `Whispered to <ID>: <text>` per whisper of that turn, in the order made, each ending in `\n` as the others do.

**Estimates.** Every estimate counts the text as it is sent, so in group play a line's estimate includes its `<ID>: `, and the opening block's whispers count as part of the opening block, as its other sections do. Nothing else about the estimate, folding or the ceiling changes.

### 3. The whisper call

When `engine.whisper` is offered and the model calls it, `handle_call` checks it, in this order, with a new helper beside `read_set_value` in `tool_calls.cpp`; each reason is the call's rejection, which counts towards the retry limit like any other:

| What is wrong | Reason |
|---|---|
| the arguments are not a JSON object | `the arguments are not a JSON object` |
| a parameter missing, or one not declared | as `check_keys` gives them: `missing parameter 'player'`, `unknown parameter 'to'` |
| `player` is not a string | `parameter 'player': expected a reference` |
| `player` is not one of `Game::players` | `parameter 'player': '<id>' is not a player character` |
| `text` is not a string | `parameter 'text': expected a text` |
| `text` holds nothing but spaces, tabs, line feeds and carriage returns | `parameter 'text': the whisper is empty` |

An accepted call changes no state. Its text is already valid UTF-8, since the JSON reader that reads the arguments accepts nothing else. The session appends a `Whisper` record holding the player and the text, adds the pair to the turn's whispers, calls `listener.on_whisper(player, text)`, and answers the call with `{"ok":true}`; it counts as applied. A rejected call is not saved and the listener hears nothing of it. When `engine.whisper` is not offered (a solo session), a call to it is an unknown action, as today: `unknown action 'engine.whisper'`. A refused reply's tool calls are never handled, so a whisper in one is never saved or sent.

### 4. The owner of an applied action

When an action whose `ActionDecl::audience` is `Owner` is applied, `AppliedAction::owner` is the ID held by its owner parameter (`ActionDecl::owner`) in the converted arguments: the reference's ID. For any other action it is empty. The session filters nothing: it reports every action, operation and whisper, and `engine serve` decides who sees each.

### 5. Continuing a session

In `Session::resume`:

- a `Player` record whose `player` is not one of `Game::players` does not replay: `the save does not replay: log line <n>: '<id>' is not a player character`;
- a `Whisper` record belongs to the open turn (after a `Player` record and before its `Narration`); one outside a turn does not replay (`a whisper with no player input before it`), nor does one whose player is not a player character (the message above);
- the transcript is rebuilt as `PlayedTurn`s, whispers included, so the window, the opening block and a later summary call are exactly what an unstopped session would send;
- `last_prefix_bytes` is rebuilt from the last turn's opening block as that turn built it: with the whispers of the turns that were in its window (from the last summary's `folded` up to, but not including, the last turn).

A crash between a `Player` record and its `Narration` keeps that turn's whispers, as it keeps its operations.

## Tests

Keep every existing test, changed only where this brief changes what it checks: every `play_turn` call names its fixture's player character; a check of the whole system text gains the players section; every `Player` record that `save_tests.cpp` and `context_tests.cpp` write or expect holds its player (`"player":"character.guard"`, where BRIEF-S4-02 left `""`).

Add a fixture `tests/session/fixtures/coterie`: `players = ["character.wren", "character.ash"]`; a non-player `character.marcus`; a character schema whose file sets `audience = "everyone"`, with `name` (text), `hunger` (integer, 0 to 5, default 1), `clan` (text, `audience = "owner"`) and `attitude` (integer, -3 to 3, default 0, `storyteller = true`, `audience = "storyteller"`); a fact schema with `audience = "storyteller"` and one fact; one scene, whose schema declares a text value `rumour` with `audience = "storyteller"`, set in the scene's file; and three actions, each with a reference parameter `character`: `action.sense` (`audience = "owner"`, `owner = "character"`; rolls two ten-sided dice and raises the character's Hunger by 1), `action.spot` (`audience = "storyteller"`; rolls one ten-sided die and changes nothing) and `action.rouse` (everyone; raises Hunger by 1). It must build with no problems.

Add `tests/session/group_tests.cpp` (CTest name `session_group`, label `session`; give it `SESSION_TEST_TMP` like the others), using `support.hpp` and a listener that records every call as a line of text, as `listener_tests.cpp` does. Cover:

1. **The request of a group turn.** After a turn by Wren and one by Ash, the third turn's request: the whole system text exactly, with every marked value of the starting state marked (Marcus's `clan`, every character's `attitude`, the scene's `rumour` and the fact's `text` as the Storyteller's only, Wren's `clan` as `character.wren`'s player's only, Ash's as `character.ash`'s), and the players, secrets and whisper lines; the window's lines and the new line beginning with their player's ID; the tools ending with `engine.whisper`, its description and parameters exactly; and the opening block exactly, its `## Current scene` lines and its state marked the same way once Marcus's attitude has changed.
2. **A solo request.** On `gate`, the system text is what it was before this brief with `\n## The players\nOne player plays character.guard.\n` added at its end, and nothing marked, no secrets line, no whisper line and no `engine.whisper`. A copy of the coterie `Game` with `players` set to `{"character.wren"}` stands for a solo game with secrets: Marcus's and Ash's `clan`, every `attitude`, the scene's `rumour` and the fact are marked, Wren's `clan` is not, the secrets line is there, the whisper line and the tool are not, and the lines carry no IDs.
3. **A whisper.** Two replies: the first, with no text, applies `action.sense` for Ash and then whispers to Ash; the second narrates. The listener hears the action (with `owner` `character.ash`), its operations, then the whisper, then the second reply's pieces; the call's result is `{"ok":true}`; the save holds the `Whisper` record after the action's records and before the `Narration`. The next turn's opening block ends with the whisper section; no assistant message of the next turn's request holds the whisper's text.
4. **Rejected whispers.** Each row of the table in section 3 gives exactly its reason and nothing saved or heard; four of them in one turn with the default retry limit of 3 end the turn with the `TooManyRejected` notice. In the solo copy, a call to `engine.whisper` is rejected as `unknown action 'engine.whisper'`. A whisper call whose arguments hold bytes that are not valid UTF-8, raw or as a lone surrogate escape such as `\ud800`, is rejected as `the arguments are not a JSON object`, and nothing is saved or heard.
5. **A refused reply** that holds a whisper call: no `Whisper` record, no `on_whisper`.
6. **The owner of an action.** `action.sense` for Wren gives `owner` `character.wren`; `action.spot` and `action.rouse` give an empty one.
7. **A line from no player.** `play_turn("character.marcus", …)` and `play_turn("", …)` throw `std::invalid_argument` with the message above, and leave the log and the model's requests as they were.
8. **Save and continue.** A two-player session saved over four turns with whispers in turns 2 and 3, ended and continued, then played one more turn, sends exactly the same request (system text, messages and tools) and reaches the same estimate as a twin session that never stopped; its `Player` records name their players.
9. **Saves that do not replay.** A log edited so that a `Player` record names `character.marcus`, one with a `Whisper` record before any `Player` record, and one whose whisper names `character.marcus`: each refused with its message.
10. **Folding in group play.** A turn that folds two turns holding whispers sends the summary call exactly the fold prompt above; the window after the fold lists only the whispers of the turns still in it; continuing that session from its save gives the same next request as never stopping.

In `tests/session/save_tests.cpp`, beside `save_that_cannot_be_read`, add one case: a session saved after one turn, with its `header.json`'s `"format":2` replaced by `"format":1`, and a copy whose `content_hash` is changed as well. `Session::resume` throws `SaveError` with exactly `header.json: save format 1 was made before stage four; this engine reads only format 2` for both, so the format is reported before the content hash.

Register the new test in `tests/session/CMakeLists.txt`. No test makes a network call.

## Files you may create or change

`include/engine/session.hpp`; everything under `src/session/` and `tests/session/`; and, for the change of `play_turn`'s signature only, its one call in each of `src/cli/console.cpp`, `src/cli/test_runner.cpp` and `src/cli/serve.cpp`. Nothing else: not `client/`, which BRIEF-S4-03 may still be changing, and no other line of `src/cli/` or `tests/cli/`, which BRIEF-S4-05 changes next.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample
```

Both builds print a line that starts `100% tests passed`. The full run passes every test that passed before your change, plus `session_group`. `validate` prints `no problems`. `engine test` prints exactly what it printed before: the sample names no audience yet, so nothing in it is marked, and the players section added to its standing instructions changes what is sent to the model but no state, so the digests are those in `tests/acceptance/expected_test_output.txt`:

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

Every test under `tests/cli/` and `tests/acceptance/` must pass unchanged. If one does not, stop and report which and why, rather than change it.

## Out of scope

- What each player is sent, the API's messages, `turn_start` and the `player` field of a `turn` (BRIEF-S4-05). The session filters nothing.
- Test cases naming their players (`by`) and `play` refusing a group experience (BRIEF-S4-05).
- The sample's secrets and the two-player example (BRIEF-S4-06).
- An order of play, a limit on how often a player speaks, a line only the Storyteller hears, and visibility that changes during play: none is in stage four.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The final text of what you changed in `include/engine/session.hpp`.
4. The request of test 1 (the group turn), rendered as `support.hpp`'s `render` renders it, and the summary call's prompt of test 10.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
