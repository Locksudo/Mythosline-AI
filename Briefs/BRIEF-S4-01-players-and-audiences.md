Revision: 2

# BRIEF-S4-01: Players and audiences in the data

## Goal

Teach the game builder the two new things an experience declares in stage four: which characters its players play, and who may see each value and each action. `experience.toml` gains a required list `players`; a schema file and each value in it may name an **audience**; an action may name its audience, and an action seen by its owner names the parameter that holds the owning character. `validate` (which runs the game builder) reports every mistake in them with file, line and column. The built `Game` carries the list of player characters and the resolved audience of every value and every action, and one small function tells the rest of the engine which players may see what. Nothing else changes: no session, save, message or test-case behaviour is touched, and every test that passes today still passes, unchanged except where this brief says.

## Where this brief sits

Phase 1 of stage four, in parallel with BRIEF-S4-02 (save format 2) and BRIEF-S4-03 (the client), which touch none of your files. The session (BRIEF-S4-04) and `engine serve` (BRIEF-S4-05) are built on what you write and start once you are merged, so keep to the interface below exactly: S4-04 marks secrets in the model's context with `viewers_of`, and S4-05 filters each player's messages with it.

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

> A **player** is a person at the table. Each player plays one **player character**: a character that the experience names as one for a player to play, as against a non-player character, whom the Storyteller plays. This section says how an experience names its player characters, how a turn names its player, and in what order turns are played (D-015).
>
> **Player characters.** `experience.toml` lists the player characters by ID, in order (D-050):
>
> ```toml
> # experience.toml (illustrative only)
> players = ["character.wren", "character.ash"]
> ```
>
> Every session seats all of them; a solo experience lists one. The list is required, holds at least one ID, names only entities that exist, and names none twice; `validate` reports any breach with file, line and column. An entry may be of any kind, since the engine does not know which kinds are characters. The order is the order in which the engine sends each player their copy of a message (section 15).
>
> **A player is named by their character.** Wherever a player must be named (a `turn` message, a message's `viewer`, the save, the context sent to the model, a test case), the name is the ID of their player character. The engine keeps no other name for a player, such as a person's name; a front-end may show one.

From section 17 (visibility and secrets), quoted:

> **Audience.** The **audience** of a value or an action is who may see it. There are three:
>
> - `everyone`: every player;
> - `owner`: the player who owns it, and no other player;
> - `storyteller`: no player at all.
>
> The Storyteller (the model) sees everything, whatever the audience. Solo play follows the same rules: the one player sees what everyone sees and what they own.
>
> **Values.** Each value declared in a schema (section 8) may name its audience. A schema file may also set, at its top level, the audience of every value of its kind that names none: this is the ruleset's default for that kind. A value whose declaration and schema file both name none is seen by everyone.
>
> ```toml
> # rules/schema/character.toml (illustrative only)
> audience = "everyone"     # the default for a character's values
>
> [values.clan]
> kind = "text"
> audience = "owner"        # only the character's own player sees it
>
> [values.attitude]
> kind = "integer"
> min = -3
> max = 3
> storyteller = true        # the Storyteller may set it directly (section 10)
> audience = "storyteller"  # and no player sees it
> ```
>
> `audience = "storyteller"` says who may see a value; `storyteller = true` says that the Storyteller may set it directly (section 10). The two are independent.
>
> The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it.
>
> **Actions.** Each action's file may name its audience, which covers the whole `action` message: its name, arguments, result and dice. An action that names none is seen by everyone. An action seen by its owner also says which of its reference parameters names the character whose player sees it:
>
> ```toml
> # rules/actions/sense.toml (illustrative only)
> script = "sense.lua"
> audience = "owner"
> owner = "character"     # the player of the character named here sees the roll
>
> [params.character]
> kind = "reference"
> ```
>
> If that parameter names an entity that is not a player character, no player sees the action. `validate` reports an audience that is not one of the three words, an `owner` key on an action whose audience is not `owner`, and an action seen by its owner whose `owner` names no reference parameter. The operations an action applies are not part of its message: each `change` they cause goes by its own value's audience. So an action that no player sees can still change a value that everyone sees, and every player then sees the change but not the roll. An action's message is shown or hidden whole: a ruleset cannot show an action's result but hide its dice.

From section 13 (the validator), quoted:

> - **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17).
> - **`test <experience>`** runs every test case (section 12) and reports which passed.
> - **`play <experience>`** is the stage-one text console: one player, typing at a terminal. From stage four it plays only an experience with one player character (section 16); `serve` plays any.
> - **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`); like `play`, it needs `--save`. With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042). Either way, `--stats` writes the peak memory and the slowest turn to standard error when the session ends, so that tests can hold `serve` to the hardware budget in section 3 (D-047).

From section 8 (game state), quoted:

> Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML. From stage four each declared value also has an **audience**, which says who may see it (section 17); the store itself is unchanged.

The V5 check and the opposite check of section 17, quoted, show what the mechanism must serve. The sample's own secrets are added by BRIEF-S4-06; you add none to `examples/`:

> **V5 check.** A V5 ruleset keeps its secrets in data. Each character's clan is seen by its owner, so a player knows their own character's clan and not the others'. Marcus's attitude and his true allegiance are seen by the Storyteller only. `rules/schema/fact.toml` sets `audience = "storyteller"`, so a fact's text reaches no player through the state feed, while a character's list of known facts is seen by its owner, so a player sees which facts their character knows. Damage on Health and Willpower, which the other characters can see, is seen by everyone. A power of heightened senses is an action seen by its owner: only that player sees the roll, and the Storyteller whispers what the character perceives. A roll to notice someone following the coterie is an action that no player sees, so a failure gives nothing away. A social conflict between two characters is seen by everyone. A pact that two of three characters share is an owner value on each of the two. One interaction needs care: Hunger dice in a public check show the roller's Hunger, so a ruleset that wants Hunger private makes it an owner value and makes the checks that roll it actions seen by their owner. None of this needs an engine change, and the engine knows nothing of clans, Hunger or perception.
>
> **Opposite check.** A d20 ruleset uses the same mechanism through data alone. `rules/schema/monster.toml` sets `audience = "storyteller"`, so no player sees a monster's hit points or armour; the player characters' hit points are seen by everyone; a warlock's patron is an owner value. A Perception check that the Storyteller rolls in secret is an action no player sees, and a vision sent to the cleric alone is a whisper. Nothing in the three audiences, the owner rule or the whisper is specific to V5.

## What is there now

Read these before you start:

- `src/game/game.cpp`, the `Builder` class. `read_experience` reads `experience.toml`'s keys (`name`, `storyteller`, `start`, `owners`, `budget`) and reports any other as `unknown key '<key>'` at the key; `require(doc, {...})` reports `missing key '<key>'` at `experience.toml:1:1`, and skips a file the loader may have left keys out of (a syntax error or a date). `read_start` is the model for reading a reference: `expected reference, got <TOML type>` at the value, `unknown reference '<id>'` for an ID that names nothing (`kind_of_` maps every entity ID to its kind, schemas and actions included). `read_schema` reads `rules/schema/<kind>.toml`, whose only top-level key today is `values`. `read_action` reads an action file's `description`, `script` and `params`.
- `src/game/declarations.cpp`, `read_decl`: one value declaration (`DeclRole::Value`) or parameter (`DeclRole::Param`), with its keys `kind`, `min`, `max`, `items`, `default` and `storyteller`; `default` and `storyteller` are refused in a parameter with `'<key>' is not allowed for parameters`.
- `include/engine/schema.hpp` (`ValueDecl`, `KindSchema`, `Schema`, `ActionDecl`) and `include/engine/game.hpp` (`Game`, `build_game`).
- `tests/game/`: `problems_test.cpp` builds experiences in memory from a small good one (`base()`) and checks the exact problems; `good_fixtures_test.cpp` builds `fixtures/v5_good` and `fixtures/d20_good` and checks the `Game`; `loader_problems_test.cpp` checks that loader problems are not repeated.

Messages use the existing helpers: `in_quotes`, `expected(what, node)` (giving `expected <what>, got <TOML type>`, the TOML type being `integer`, `float`, `boolean`, `string`, `array` or `table`) and `kind_name` (`integer`, `boolean`, `text`, `reference`, `list`).

## Interfaces you must honour

In `include/engine/schema.hpp`, add before `ValueDecl`:

```cpp
// Who may see a value or an action (design section 17). The Storyteller sees everything.
enum class Audience {
    Everyone,     // every player
    Owner,        // the player whose player character holds it (for an action, the one its owner
                  // parameter names), and no other player
    Storyteller,  // no player at all
};
```

Add at the end of `ValueDecl`:

```cpp
    // Values only: who may see the value. Its own `audience`, else its schema file's top-level
    // `audience`, else Everyone. Always Everyone for a parameter.
    Audience audience = Audience::Everyone;
```

Add at the end of `ActionDecl`:

```cpp
    Audience audience = Audience::Everyone;  // who may see an applied call to it: its `audience`, else Everyone
    std::string owner;                       // audience Owner only: the name of the reference parameter
                                             // that names the character whose player sees it; else empty
```

In `include/engine/game.hpp`, add at the end of `Game`:

```cpp
    std::vector<std::string> players;               // the player characters' IDs, in experience.toml's order
```

and after `build_game`:

```cpp
// The player characters whose players may see something whose audience is `audience` (design
// section 17), in the order of game.players. `holder` is the entity it belongs to: for a value,
// the entity that holds it; for an applied call to an action seen by its owner, the entity its
// owner parameter named. Everyone gives all of game.players; Storyteller gives none; Owner gives
// `holder` alone if it is one of game.players, else none.
std::vector<std::string> viewers_of(const Game& game, Audience audience, std::string_view holder);
```

(`game.hpp` then needs `<string_view>`.) Nothing else in either header changes, and `KindSchema`, `Schema` and `Schema::find` keep their meaning: a value's resolved audience is on its `ValueDecl`.

## What to build

### 1. `players` in `experience.toml`

A new required key, read in `read_experience` and added to `require`'s list (so a file that leaves it out gets `missing key 'players'` at `experience.toml:1:1`, with the other missing keys, in the usual sorted order). Problems, each at the position given:

| What is wrong | Message | Where |
|---|---|---|
| not an array | `expected list, got <TOML type>` | the value |
| an empty array | `'players' must name at least one player character` | the value |
| an element that is not a string | `expected reference, got <TOML type>` | the element |
| an element that names no entity | `unknown reference '<id>'` | the element |
| an element that names a schema or an action | `'<id>' is a schema, which no player can play` or `'<id>' is an action, which no player can play` | the element |
| an element that repeats an earlier one | `'<id>' is listed twice` | the later element |

Each element is checked in order and gets at most one problem, the first in the table that applies. Every element that passes goes into `Game::players`, in order; the others are left out. The design allows an entry of any kind (the engine does not know which kinds are characters), so a scene or a fact is accepted; only schemas and actions, which are not part of the game's state, are refused.

### 2. Audiences in schema files

- A schema file may have a top-level key `audience` beside `values`: the default for every value it declares that names none. It is a string, one of `everyone`, `owner` or `storyteller`.
- Each value's declaration may have a key `audience`, the same three words.
- `read_decl` reads it for a value, and refuses it for a parameter with `'audience' is not allowed for parameters`, as it refuses `default` and `storyteller` today.
- A value's resolved audience (`ValueDecl::audience`) is its own, else the file's, else `Everyone`. A declaration whose own `audience` is refused, or a file whose `audience` is refused, resolves as if the refused key were not there.
- Problems: a value that is not a string, `expected text, got <TOML type>` at the value; a string that is not one of the three, `unknown audience '<text>': it must be everyone, owner or storyteller` at the value.
- `audience` is independent of `storyteller`, and allowed on a value of any kind, lists included.

### 3. Audiences on actions

- An action file may have top-level keys `audience` (the same three words, with the same two problems) and `owner`.
- `owner` is a string naming one of the action's own parameters, whose kind is `reference`. It is required when the audience is `owner`, and allowed only then.
- Problems:

| What is wrong | Message | Where |
|---|---|---|
| `owner` is not a string | `expected text, got <TOML type>` | the value |
| `owner` given but the audience is not `owner` (named otherwise, or left out) | `'owner' is allowed only with audience = "owner"` | the `owner` key |
| audience `owner` and no `owner` key | `an action seen by its owner must name its owner parameter with 'owner'` | the `audience` key |
| `owner` names no parameter of the action | `'owner' names no parameter '<name>'` | the value |
| `owner` names a parameter that is not a reference | `'owner' must name a reference parameter, and '<name>' is a <kind>` (the kind as `kind_name` gives it, with `an` in place of `a` before `integer`, as `src/store/store.cpp` words a kind: `… 'difficulty' is an integer`) | the value |

  `owner` gets at most one problem, the first row of the table that applies, and none at all in these cases, so that one mistake is reported once: when `owner` names a parameter that is declared but could not be used (its own problem already reported); when `params` itself was refused (`'params' must be a table`); and, for the second row, when `audience` is given but refused, since what it should have been is not known (as `read_decl` reports no `'min' is only allowed for integers` once `kind` has been refused). Keep the names of every declared parameter for this check, since `ActionDecl::params` holds only the usable ones. Do not report "missing" problems in a file the loader may have left keys out of, as `require` does not.
- `ActionDecl::audience` is the action's audience, `Everyone` if it names none or names one that is refused. `ActionDecl::owner` is the parameter's name when the audience is `Owner` and `owner` passed every check; else empty. An action whose audience is `Owner` and whose `owner` is empty has had a problem reported, so a `Game` built with no problems never holds one.

### 4. `viewers_of`

As declared above, in `src/game/` (a new file is fine; add it to `src/game/CMakeLists.txt`). It reads nothing but `game.players`: `Everyone` gives a copy of `game.players`; `Storyteller` gives an empty list; `Owner` gives `{std::string(holder)}` if `holder` is one of `game.players`, else an empty list (an empty `holder` included).

### 5. A `players` line in every experience the builder reads

`players` is required, so every existing experience must gain it in the same change. Add one line, `players = ["<id>"]`, to each `experience.toml` below, straight after its `storyteller` key (or, in `several_problems`, which has none, in place of the blank line after `start`, so that `[owners]` stays on line 5), so that it comes before any `[table]` and moves no problem that a test expects. Use exactly these IDs; none adds an entity, so no state digest changes:

| `experience.toml` in | `players` |
|---|---|
| `examples/v5_sample` | `["character.player"]` |
| `tests/cli/fixtures/broken_ref` | `["character.marcus"]` |
| `tests/cli/fixtures/broken_test`, `budget`, `mismatch` | `["scene.hall"]` |
| `tests/cli/fixtures/good`, `mixed` | `["character.guard"]` |
| `tests/cli/fixtures/serve` | `["character.vesna"]` |
| `tests/game/fixtures/d20_good` | `["character.aria"]` |
| `tests/game/fixtures/duplicate_ids`, `kind_clash`, `not_flat`, `several_problems`, `v5_good` | `["character.marcus"]` |
| `tests/session/fixtures/crypt` | `["character.goblin"]` |
| `tests/session/fixtures/gate` | `["character.guard"]` |
| `tests/session/fixtures/mismatch` | `["scene.hall"]` |
| `tests/session/fixtures/vigil` | `["character.marcus"]` |

Four fixtures have no character, so a scene stands in: the design allows an entry of any kind, and these fixtures test nothing about players. Leave `tests/game/fixtures/syntax_errors/experience.toml` (which the loader cannot read, so no key is reported missing) and everything under `tests/loader/` (whose tests never build a game) as they are. Add nothing else to any of these files. If an experience the builder reads is not in this table, add its line the same way and say so in your report.

Every experience built in memory in `tests/game/problems_test.cpp` needs the key too: add it to `base()`, and to each test's own `experience.toml` unless the test is about it, moving the expected positions of problems below the new line by one.

## Tests

Keep every existing test, changed only to add the `players` key. In `tests/game/problems_test.cpp`, add a test for each row of the two tables of problems above (sections 1 and 3), for each problem in section 2, and for the same two problems of an action's `audience` (section 3), each checking the exact problem list (file, line, column and message), and these:

1. `players` left out gives `missing key 'players'` beside the other missing keys; a file with a syntax error gives none.
2. Two elements, each with a different problem, give two problems, in order; an element that passes after one that fails still goes into `Game::players` (check with `build_game`'s result).
3. `players = ["scene.gate"]` and `players = ["fact.prince"]` are accepted.
4. A schema file's `audience = "owner"` with one value naming `audience = "storyteller"` and one naming none: the first resolves to `Storyteller`, the second to `Owner`; with no file default, a value naming none resolves to `Everyone`.
5. `audience` in an action parameter gives `'audience' is not allowed for parameters`.
6. An action with `audience = "owner"`, `owner = "character"` and a reference parameter `character` builds with no problem, and its `ActionDecl` holds `Owner` and `"character"`; with `audience = "everyone"` and no `owner`, it holds `Everyone` and `""`; with no `audience`, `Everyone`.
7. An action whose `owner` names a declared parameter that could not be used (for example, one whose `kind` is unknown) gets only that parameter's problem; an action whose `params` is not a table, with `audience = "owner"` and an `owner`, gets only `'params' must be a table`.
8. `audience = "onwer"` with `owner = "character"` and a reference parameter `character` gives only `unknown audience 'onwer': it must be everyone, owner or storyteller`, and the `ActionDecl` holds `Everyone` and `""`.

In `tests/game/good_fixtures_test.cpp`, check `Game::players` of both good fixtures, and that every value and every action there resolves to `Everyone`.

Add `tests/game/audience_test.cpp` (CTest name `game_audience`, label `game`), testing `viewers_of` on a `Game` built by hand: `players` of three IDs; `Everyone` gives all three in order; `Storyteller` gives none; `Owner` with the second ID gives that ID alone; `Owner` with an ID not in `players`, and with an empty one, gives none; and a `Game` with one player and `Owner` on that player gives that one. Register it in `tests/game/CMakeLists.txt`.

## Files you may create or change

`include/engine/schema.hpp`, `include/engine/game.hpp`, everything under `src/game/` and `tests/game/`, and the one `players` line in each `experience.toml` listed in section 5 of "What to build". Nothing else: in particular not `src/session/`, `src/save/`, `src/cli/`, `client/` or `tests/save/`, which BRIEF-S4-02 and BRIEF-S4-03 are changing at the same time, and no other line of any file under `examples/`, `tests/session/` or `tests/cli/`.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L game --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate examples/v5_sample
./build/engine test examples/v5_sample
```

Both builds print a line that starts `100% tests passed`, with one test more than before (`game_audience`): 145 in a normal build and 147 in one without libcurl on Linux (144 and 146 on Windows). `validate` prints `no problems` and exits with 0. `engine test` prints exactly what it printed before, which is the content of `tests/acceptance/expected_test_output.txt`:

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

- Any use of an audience: marking secrets in the model's context and the whisper tool (BRIEF-S4-04), filtering what each player is sent (BRIEF-S4-05).
- The save, the session, the test-case format and the command line. `engine validate` reports your problems because it calls `build_game`; it needs no change.
- Any audience in the sample or a new example experience (BRIEF-S4-06): the only change under `examples/` is the `players` line.
- Seating fewer players than the list names, or choosing them per session: every session seats them all (D-050).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The final text of everything you added to `include/engine/schema.hpp` and `include/engine/game.hpp`.
4. Every `experience.toml` you added a `players` line to, with the line, if any differs from the table.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
