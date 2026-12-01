Revision: 3

# BRIEF-S4-05: The command line: test cases, play and protocol 2

## Goal

Bring the command line to group play. A test case's turn names its player with `by`, and `engine test` plays each turn as that player. `play` refuses an experience with more than one player character. `engine serve` speaks **protocol 2**: every message but `error` is addressed to one player, its `viewer`; a message several players may see is sent once to each, in the order of the experience's `players`; `ready` lists the players; each turn begins with `turn_start`; a whisper arrives as `whisper`; a `turn` names its player; and the state feed, `action` and `change` are filtered by audience, so each player is sent exactly what they may see and nothing else.

## Where this brief sits

Phase 3 of stage four. It starts once BRIEF-S4-04 (the session) is merged, which itself followed BRIEF-S4-01 (`Game::players`, the audiences, `viewers_of`) and BRIEF-S4-02 (save format 2). BRIEF-S4-03 (the client) is merged; it touches none of your files. BRIEF-S4-06 (the sample's secrets and a two-player example) starts once you are merged, and BRIEF-S4-07 then plays that example through `engine serve --scripted` and the client, so keep to the messages below exactly.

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

From the design's section 15 (the front-end API, at protocol 2), quoted:

> **Addressed messages.** From stage four, every message from the engine except `error` is for one player, its **viewer**, named in its `viewer` field by the ID of that player's character (section 16). A message that several players may see is sent once to each of them: the copies are identical but for `viewer`, and they are sent one after another, in the order of the experience's list of player characters. A message that no player may see is not sent at all; section 17 says who may see which. With one player character, every message is addressed to that one player, so a front-end written for protocol 1 that ignores what it does not know, as the stage-three client does, still plays a solo session. An `error` is for the front-end itself and names no viewer.
>
> **Messages from the front-end.** There is one.
>
> | Type | Fields | Meaning |
> |---|---|---|
> | `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |
>
> A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on.
>
> **Messages from the engine.** Each message but `error` also has `viewer`, as above.
>
> | Type | When | Fields |
> |---|---|---|
> | `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest` |
> | `state` | once, straight after `ready` | `entities`: every value the viewer may see, by entity ID and value name |
> | `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played) |
> | `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
> | `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
> | `discard` | when a reply whose text was sent is dropped | `reply` |
> | `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
> | `whisper` | when the Storyteller whispers to the viewer | `text` |
> | `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
> | `notice` | when the engine has something to tell the players | `kind`, `text` |
> | `turn_end` | once, when the turn is over | `narration`, `budget`, `digest` |
> | `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text` |
>
> The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. `digest` is the **state digest** that `engine test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, and it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed.
>
> **How a turn reads on the wire.**
>
> - The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. A front-end that showed the pieces as they arrived can replace them with it.
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made.
>
> […]
>
> **The state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. In stage three the feed was **provisional** (D-043): unfiltered, showing everything, including values the Storyteller keeps from the player. From stage four it is filtered (D-014): each viewer's `state` holds every value that viewer may see, leaving out any entity with none, and each `change` goes only to the players who may see its value (section 17). It is no longer provisional, and its shape is now covered by `protocol`. Nothing sends the whole state any more; a developer who wants it reads the save, which is plain text (section 9).
>
> **Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.
>
> […]
>
> A turn in a two-player experience whose player characters are Wren and Ash, in that order. Ash uses a power of heightened senses, an action seen by its owner (section 17); the Storyteller's second reply whispers what Ash perceives, and its third narrates for both:
>
> ```
> → {"type":"turn","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"turn_start","viewer":"character.wren","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"turn_start","viewer":"character.ash","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
> ← {"type":"action","viewer":"character.ash","name":"action.sense","args":{"character":"character.ash","difficulty":3},"result":{"passed":true,…},"rolls":[…]}
> ← {"type":"whisper","viewer":"character.ash","text":"Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him."}
> ← {"type":"text","viewer":"character.wren","reply":3,"text":"Ash "}
> ← {"type":"text","viewer":"character.ash","reply":3,"text":"Ash "}
> ← …
> ← {"type":"turn_end","viewer":"character.wren","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
> ← {"type":"turn_end","viewer":"character.ash","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
> ```
>
> **Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `engine test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. From stage four `play_turn` also takes the player whose line it is, and the listener gains a function for a whisper. `serve` makes each viewer's copy of every message, filtering what the listener reports by audience (section 17) between the session and its output; the session itself filters nothing. The API adds no dependency and no thread, so `engine serve` runs a session within the same footprint as `play` (section 3).

From section 17 (visibility and secrets), quoted:

> The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it.
>
> **Actions.** Each action's file may name its audience, which covers the whole `action` message: its name, arguments, result and dice. An action that names none is seen by everyone. An action seen by its owner also says which of its reference parameters names the character whose player sees it:
>
> […]
>
> If that parameter names an entity that is not a player character, no player sees the action. `validate` reports an audience that is not one of the three words, an `owner` key on an action whose audience is not `owner`, and an action seen by its owner whose `owner` names no reference parameter. The operations an action applies are not part of its message: each `change` they cause goes by its own value's audience. So an action that no player sees can still change a value that everyone sees, and every player then sees the change but not the roll. An action's message is shown or hidden whole: a ruleset cannot show an action's result but hide its dice.
>
> **What each player is sent.**
>
> | Message | Sent to |
> |---|---|
> | `ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end` | every player |
> | `state` | every player, holding only the values that player may see |
> | `change` | the players who may see the value it changes |
> | `action` | the action's audience |
> | `whisper` | the one player it names |
> | `error` | the front-end itself, naming no player |
>
> Narration, notices and the budget belong to the session and are the same for everyone. Filtering happens in `engine serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).
>
> […]
>
> **Known gap.** `ready` and `turn_end` carry the state digest of the whole store (section 15), so that a served session can be compared with `engine test`. A player who held the experience's files and the engine could test guesses at a hidden value that changed during play against it. Such a player already knows every starting secret from the files.

From section 16 (players and turns), quoted:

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
> […]
>
> **Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.
>
> **The console.** `play` (section 13) is for one person at a terminal, so it plays only an experience with one player character. `serve` plays any.
>
> **Who may speak for whom.** The engine cannot tell who typed a line, so it trusts the front-end to name the right player. Checking that a person speaks only for their own character belongs to whatever sits in front of the engine (D-044), such as the relay of stage five (D-049).

From section 13 (the command line), quoted:

> - **`play <experience>`** is the stage-one text console: one player, typing at a terminal. From stage four it plays only an experience with one player character (section 16); `serve` plays any.
> - **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`); like `play`, it needs `--save`. With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042). Either way, `--stats` writes the peak memory and the slowest turn to standard error when the session ends, so that tests can hold `serve` to the hardware budget in section 3 (D-047).
>
> **Scripted serving.** `engine serve <experience> --scripted <test case>` reads the test case as `engine test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `engine test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:
>
> - the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `engine test` applies them;
> - a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
> - `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them;
> - once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), and once an explicit dice list runs out, the session ends with an error.

From section 12 (testing), quoted:

> From stage four, a test case's canned replies may call `engine.whisper` like any other tool, and what each player is sent is tested the same way, through `engine serve --scripted` with files of message lines, which hold one copy of each message per player who may see it (sections 15 and 17).

## What is there now

Read `src/cli/` and `tests/cli/` before you start. The places you change:

- `serve.cpp`: `kProtocol = 1`; `send` writes one message per line; `message(type)` starts a message; `ready_message`, `state_message` (the provisional feed: every value of every entity, in the store's order), `turn_end_message`; `message_listener` turns each `TurnListener` member into one message (`summarising`, `text`, `discard`, `action`, `change`, `notice`); `read_turn` refuses a line with the reasons in `tests/cli/expected/serve_bad_lines.jsonl`; `serve_session` sends `ready` and `state`, then plays each accepted line and sends `turn_end`. After BRIEF-S4-04 its call is `session.play_turn(game.players.front(), text, listener)`, under the comment `// BRIEF-S4-05 names the player.`, and `TurnListener` has `on_whisper`, which nothing sets yet.
- `test_case.hpp` and `test_case.cpp`: `TestTurn` (`player` is the line), and `read_turn` in the reader, which takes the keys `player`, `model`, `results`, `summary`, `folded`, `notices`, `budget_spent` and `resume`, and reports any other as `unknown key '<key>'`. `read_start` is the model for reading a reference (`expected reference, got <type>`, then a check of what it names). A canned reply's `call` is not checked against the tools offered, so a reply may already call `engine.whisper`; a whisper's result (`{"ok":true}`, or `{"ok":false,"error":…}`) is one of the turn's `call_results`, so `results` can check it.
- `test_runner.cpp`, `run_test_case`: plays `session->play_turn(game.players.front(), turn.player)` under the same comment.
- `console.cpp`: `run_play` checks the experience (printing its problems, exit code 1), then the API key, then the backend; `play_session` plays `session->play_turn(game.players.front(), line)` under the same comment.
- `main.cpp`: the `--help` text, compared exactly by `cli_help` (`tests/cli/expected/help.txt`).
- `tests/cli/`: `CMakeLists.txt` registers every `cli_<name>` test with `cli_test(...)`, which runs the built engine through `run_engine.cmake` and compares its output with `expected/<file>`; the served runs send `input/serve_<case>.jsonl` to `engine serve fixtures/serve --scripted …` and compare standard output with `expected/serve_<case>.jsonl`. `serve_tests.cpp` (`cli_serve`) checks the message loop line by line; `test_case_tests.cpp` (`cli_test_case`) reads test cases written inline; `console_tests.cpp` (`cli_console`) runs the console. The fixtures each list one player character (BRIEF-S4-01 added the lines): `fixtures/serve` lists `character.vesna`.

## Interfaces you must honour

No public header changes. In `src/cli/test_case.hpp`, add at the end of `TestTurn`:

```cpp
    // The player whose line `player` is (design section 16): the turn's `by`, or, when the
    // experience has one player character and the turn names none, that one.
    std::string by;
    SourcePos by_pos;  // its key; the turn's table if it is left out
```

### Test cases

A turn's `by` is read like the experience's `start`. Each problem is reported where shown, and a test case with any problem is not run, as today:

| What is wrong | Problem | At |
|---|---|---|
| `by` is not a string | `expected reference, got <type>` | its value |
| `by` names anything but one of `Game::players` | `'<id>' is not a player character of this experience` | its value |
| a turn has no `by`, in an experience with two or more player characters | `missing key 'by': every turn of an experience with more than one player character names its player` | the turn's table, as `missing key 'player'` is |

`run_test_case` plays each turn as `session->play_turn(turn.by, turn.player)`. `engine serve --scripted` ignores `by`, as it ignores the player lines: in a served run the front-end names each turn's player.

### `play`

`run_play`, after the experience's problems and before the API key, refuses an experience with two or more player characters: it prints, on standard output, `play is for one player, and this experience has <n> player characters: play it through engine serve with a front-end, such as engine-client` (`<n>` in digits) and exits with code 1, making no save. `play_session` plays `game.players.front()` and is only ever given an experience with one player character. In `--help`, the two lines of `play` become:

```
play      play an experience with one player character at this console, against the
          Anthropic backend, with the API key in ANTHROPIC_API_KEY; type /quit to stop
```

### `engine serve` at protocol 2

`kProtocol` is 2. Every message but `error` has `viewer` straight after `type`. Each message's fields, in this order:

| Message | Fields, in order | Sent to |
|---|---|---|
| `ready` | `type`, `viewer`, `protocol`, `experience`, `scene`, `continued`, `players`, `budget`, `digest` | every player |
| `state` | `type`, `viewer`, `entities` | every player, each their own |
| `turn_start` | `type`, `viewer`, `player`, `text` | every player |
| `summarising` | `type`, `viewer`, `turns` | every player |
| `text` | `type`, `viewer`, `reply`, `text` | every player |
| `discard` | `type`, `viewer`, `reply` | every player |
| `action` | `type`, `viewer`, `name`, `args`, `result`, `rolls` | `viewers_of(game, <the action's ActionDecl>.audience, AppliedAction::owner)` |
| `whisper` | `type`, `viewer`, `text` | the player `on_whisper` names |
| `change` | `type`, `viewer`, `entity`, `value`, `to` | `viewers_of(game, <the value's ValueDecl>.audience, op.entity)` |
| `notice` | `type`, `viewer`, `kind`, `text` | every player |
| `turn_end` | `type`, `viewer`, `narration`, `budget`, `digest` | every player |
| `error` | `type`, `kind`, `text` (no `viewer`) | the front-end, once |

- "Every player" is `Game::players`, in its order. A message for several players is sent as one copy per player, one straight after another, in that order; the copies are identical but for `viewer`. A message for no player is not sent. `ready`'s `players` is `Game::players`, as an array.
- **`state`**: one copy per player, all straight after the `ready` copies. Each holds, by entity ID in the store's order and by value name in the entity's order, every value whose `viewers_of(game, decl.audience, <entity ID>)` holds the copy's viewer, `decl` being `game.schema.find(<entity's kind>, <value name>)`; an entity with no such value is left out. Values are written as today. Every value in the store is declared, so `decl` is never null; if it were, the value is left out.
- **`turn_start`**: sent by `serve_session` once `read_turn` has accepted a line and before `play_turn` is called, with the player `read_turn` gave back (the one player character when the line leaves `player` out) and the text exactly as the line gave it. So it comes before `summarising` when a turn folds. `play_turn` cannot then refuse the line: `read_turn` has checked the player, and the JSON reader refuses text that is not valid UTF-8.
- **`action`**: the `ActionDecl` is `game.actions.at(action.name)`. An action seen by its owner whose owner parameter names an entity that is not a player character goes to no one.
- **`change`**: the entity's kind is `session.store().find(op.entity)->kind`. The changes an action causes go by their own values' audiences, not the action's.
- **`whisper`**: one message, to the one player, when `on_whisper` is called.
- The comments that call the state feed provisional, or name D-043 as its rule, are replaced by ones that say it is filtered by audience (design section 17).

**A `turn` names its player.** `read_turn` gains the experience's players and gives back the player. It checks, in this order: the checks of today, unchanged (not a JSON object, no type, an unknown type, `text` missing or not a string, `text` empty once spaces and tabs are trimmed); then `player`:

| `player` | Answer |
|---|---|
| left out, with one player character | the turn is that player's |
| left out, with two or more | `bad_message`: `a turn needs 'player', a string, when the experience has more than one player character` |
| not a string | `bad_message`: `a turn's 'player' must be a string` |
| a string that is not one of `Game::players` | `bad_message`: `'<player>' is not a player character of this experience` |
| one of `Game::players` | the turn is that player's |

Fields the engine does not know are still ignored. Nothing else about `serve` changes: the options, starting, standard error, `--stats`, the exit codes and the end of input are as today.

## What to build

1. **Test cases.** `by` and its three problems in `test_case.cpp`; `run_test_case` plays each turn as its `by`. Remove the comment `// BRIEF-S4-05 names the player.` in `test_runner.cpp`.
2. **`play`.** The refusal in `run_play`; in `play_session`, replace the comment `// BRIEF-S4-05 names the player.` with one saying that `play` plays only an experience with one player character, which `run_play` has checked; and reword the comment in its `catch (const std::invalid_argument&)` to say that `play_turn` refuses, before it logs or sends anything, a player who is not a player character and text that is not valid UTF-8, and that `play` passes its one player character, so here it is only the text, as a terminal not set to UTF-8 sends it. The new `--help` lines in `main.cpp`, and the same two lines in `tests/cli/expected/help.txt`.
3. **`serve`.** Protocol 2 as above, in `serve.cpp`. Set `on_whisper` in `message_listener`. Replace the comment `// BRIEF-S4-05 names the player.` with nothing: the call now passes the player `read_turn` gave. Reword the comment in `serve_session`'s `catch (const std::invalid_argument&)`, keeping the branch as a guard: `play_turn` refuses a player who is not a player character and text that is not valid UTF-8, but `read_turn` has checked the player and the JSON reader refuses such text, so neither reaches it; if it were reached, its `bad_message` would follow the turn's `turn_start` with no `turn_end`.
4. **The existing served runs.** Every file `tests/cli/expected/serve_<case>.jsonl` for `fixtures/serve` (one player character, `character.vesna`) changes in exactly three ways and no other: every line but an `error` gains `"viewer":"character.vesna"` straight after its `type`; `ready` holds `"protocol":2` and gains `"players":["character.vesna"]` straight after `continued`; and each turn played begins with `{"type":"turn_start","viewer":"character.vesna","player":"character.vesna","text":"<the turn's text as sent>"}`. The fixture names no audience, so every `state`, `action` and `change` is sent as today. The files that hold only an `error` do not change. Regenerate the files by running the engine, then check, with a diff against `main`, that each differs only in those three ways; say so in your report. Update `serve_tests.cpp`'s existing cases in the same three ways: their expected lines; the line counts, indexes and comments that each turn's new `turn_start` line shifts (`escaping_and_utf8`, `invalid_utf8_reply` and `fails_part_way`); and `"turn_start"` in the set of types `every_case_flushed` expects, its comment saying eleven. Nothing else in its existing cases.

### The fixture `tests/cli/fixtures/table`

A small two-player experience, written for these tests and naming no rules system beyond what they need. It must pass `engine validate` with no problems.

- `experience.toml`: a comment saying what it is for; `name = "Serve Table"`, `start = "scene.alley"`, `storyteller = "You are the Storyteller."`, `players = ["character.wren", "character.ash"]` (Wren first, though `ash` sorts first, so that the copies follow the list and not the alphabet).
- `rules/schema/character.toml`: `audience = "everyone"` at its top level; values `name` (text), `hunger` (integer, 0 to 5, default 1), `clan` (text, `audience = "owner"`), `sensed` (boolean, default false, `audience = "owner"`) and `attitude` (integer, -3 to 3, default 0, `storyteller = true`, `audience = "storyteller"`).
- `rules/schema/fact.toml`: `audience = "storyteller"` at its top level; one value, `text` (text).
- `rules/schema/scene.toml`: `title` (text) and `mood` (text, default `"quiet"`, `storyteller = true`), with no audience.
- `characters/wren.toml` (`name = "Wren"`, `clan = "Toreador"`), `characters/ash.toml` (`name = "Ash"`, `clan = "Nosferatu"`, `hunger = 2`), `characters/marcus.toml` (`name = "Marcus"`, `clan = "Ventrue"`); `setting/facts/debt.toml` (`text = "Marcus owes the Prince a debt he cannot pay."`); `scenes/alley.toml` (`title = "The Alley"`).
- Three actions in `rules/actions/`, each with one parameter, `character` (reference), and a description of one sentence:
  - `rouse` (no audience, so everyone's): rolls one ten-sided die tagged `rouse`; below 6, the character's Hunger rises by one, up to 5; returns `{ die = <die>, hunger = <Hunger now> }`.
  - `sense` (`audience = "owner"`, `owner = "character"`): rolls two ten-sided dice tagged `senses`; the character's Hunger rises by one, up to 5, and `sensed` is set to true; returns `{ successes = <dice of 6 or more>, hunger = <Hunger now> }`.
  - `spot` (`audience = "storyteller"`): rolls one ten-sided die tagged `spot`; on 6 or more, sets `scene.alley`'s `mood` to `"watched"`; returns `{ die = <die>, spotted = <true on 6 or more> }`.
- Test cases, each with a comment saying what it shows:
  - `scenes/tests/table.toml`: `dice = [3, 7, 2, 8, 9, 9]`, four turns.
    1. `by = "character.wren"`, `"I knock at the stage door."`: `action.rouse` for Wren (die 3: her Hunger 1 to 2), then a reply of narration.
    2. `by = "character.ash"`, `"I let my senses open and watch the door."`: `action.sense` for Ash (dice 7 and 2: one success; his Hunger 2 to 3, `sensed` true), then `engine.whisper` to Ash with `"Someone is watching from the roof."`, then narration.
    3. `by = "character.wren"`, `"I look up at the roof."`: `action.spot` for Wren (die 8: the mood becomes `"watched"`); `engine.set_value` of Marcus's `attitude` to `"-1"`; `action.sense` for Marcus (dice 9 and 9: his Hunger 1 to 2, `sensed` true); `engine.whisper` to `character.marcus`, which is rejected (`parameter 'player': 'character.marcus' is not a player character`); `engine.whisper` to Wren with `"A figure in a long coat steps back from the edge."`; then narration with `stop = "max_tokens"`, which gives the notice `cut_short`.
    4. `by = "character.ash"`, `"I follow Wren's gaze."`: one reply with the text `"Ash sees"`, a call to `engine.whisper` to Ash with `"This is never sent."`, and `stop = "refused"`: the reply is dropped, nothing is whispered, and the notice is `refused`.

    Each turn's `results` checks every call's result, the whispers' `{ ok = true }` and the rejection included; `notices` checks turns 3 and 4; `[expect]` checks Wren's Hunger 2, Ash's Hunger 3 and `sensed` true, the mood `"watched"`, and Marcus's `attitude` -1, Hunger 2 and `sensed` true. Narration texts name no secret: no clan, no fact's text, no whisper's text and no word of the attitude.
  - `scenes/tests/table_resume.toml`: `seed = 1`, three turns, with no dice rolled: by Wren, narration only; by Ash, `engine.whisper` to Ash with `"A shape moves on the roof."` (`results` `{ ok = true }`), then narration; then, with `resume = true`, by Wren, `engine.set_value` of Marcus's `attitude` to `"1"`, then narration; `[expect]` Marcus's `attitude` 1. It passes under `engine test`, so a named turn and a whisper survive a save and a resume.
  - `scenes/tests/bad_lines.toml`: `seed = 1`, one turn by Wren, `"I look around."`, narration only (`"Rain on the cobbles."`), served below with refused lines before it.
  - `problems/tests/by.toml`: `seed = 1`, four turns, the first with `by = 7`, the second with `by = "character.marcus"`, the third with no `by`, the fourth with `by = "character.ash"`, each with a line and one reply of narration: the reader reports the first three, and only those.

## Tests

Keep every existing test, changed only as sections 2 and 4 of "What to build" say. Add these to `tests/cli/CMakeLists.txt`, each with `cli_test(...)` and label `cli` like the others, with their input and expected files:

1. `cli_validate_table`: `validate fixtures/table`, exit 0, `no_problems.txt` (`validate` does not read a test case's keys, so `by.toml` is not reported).
2. `cli_test_table`: `test fixtures/table --only scenes`, exit 0, `test_table.txt`: three `PASS` lines with their digests and `3 tests: 3 passed, 0 failed`.
3. `cli_test_table_problems`: `test fixtures/table --only problems`, exit 1, `test_table_problems.txt`: `FAIL problems/tests/by.toml`, then exactly the three problems of the table under "Test cases", each with its file, line and column, then the summary line.
4. `cli_serve_table`: `serve fixtures/table --scripted fixtures/table/scenes/tests/table.toml`, with `input/serve_table.jsonl` holding the four turns' lines, each naming its player (`{"type":"turn","player":"character.wren","text":"I knock at the stage door."}` and so on), exit 0, `expected/serve_table.jsonl`. Generate it by running the engine, then check it by hand, line by line, against the table above; it must show, and your report must confirm, that:
   - `ready` and `state` come as two copies each, Wren's then Ash's. Wren's `state` holds `character.wren` with `clan`, `hunger`, `name` and `sensed`; `character.ash` and `character.marcus` with `hunger` and `name` only; and `scene.alley`. Ash's is the same with Wren and Ash exchanged. Neither holds any `attitude`, Marcus's `clan` or `sensed`, or `fact.debt`;
   - every turn begins with two `turn_start` copies naming its player, and ends with two `turn_end` copies; every `text`, `discard` and `notice` comes as two copies, Wren's then Ash's;
   - `action.rouse` comes as two copies; Ash's `action.sense` only to Ash; `action.spot`, and `action.sense` for Marcus, to no one;
   - each Hunger change and the change of mood come as two copies; Ash's `sensed` change only to Ash; Marcus's `attitude` and `sensed` changes to no one;
   - each whisper comes once, to its player alone; the rejected whisper, and the one in the refused reply, nowhere;
   - the last `turn_end`'s digest is the one `engine test` prints for `table.toml` in `test_table.txt`.
5. `cli_serve_table_bad_lines`: `serve fixtures/table --scripted fixtures/table/scenes/tests/bad_lines.toml`, with `input/serve_table_bad_lines.jsonl` holding, in order, a turn with no `player`, one with `"player":7`, one with `"player":"character.marcus"`, one with `"player":"wren"`, one with `"player":"character.wren"` and `"text":""`, then the test case's line by Wren; exit 0; `expected/serve_table_bad_lines.jsonl`: the `ready` and `state` copies, five `error`s of kind `bad_message` with the reasons above (the empty text is refused as `a turn's text is empty`, since `text` is checked first), then the turn's two `turn_start` copies, its text and its two `turn_end` copies.
6. `cli_serve_named`: `serve fixtures/serve --scripted fixtures/serve/scenes/tests/bad_lines.toml`, with `input/serve_named.jsonl` holding a turn naming `character.vesna` (played), one naming `character.ghost` and one naming `scene.crypt` (each refused as not a player character), and one naming no player (played, since the experience has one); exit 0; `expected/serve_named.jsonl`.
7. `cli_play_table`: `play fixtures/table --save <tmp>/play_table`, with `input/play.txt` and no API key, exit 1, standard output exactly the refusal with `<n>` = 2 (`play_table.txt`), and the save directory absent afterwards. That it prints the refusal and not `ANTHROPIC_API_KEY is not set` shows it comes before the key.

In the existing C++ tests:

- `serve_tests.cpp`: the existing cases updated as section 4 says, and one new case, `no_secret_leaks`, that serves `table.toml`'s four lines through `serve_session` and checks every line written: each but `error` names a viewer, `character.wren` or `character.ash`; no line for Wren holds `Nosferatu`, and none for Ash `Toreador`; no line at all holds `Ventrue`, `owes the Prince`, `"attitude"`, `action.spot` or `This is never sent.`; `Someone is watching from the roof.` is in exactly one line, Ash's, and `A figure in a long coat` in exactly one, Wren's; and no line for Wren holds `action.sense`.
- `test_case_tests.cpp`: one new case, `turn_player`, reading test cases written inline: on `fixtures/good` (one player character, `character.guard`), a turn with no `by` and one with `by = "character.guard"` both give `by` `character.guard`, and `by = "character.marcus"` gives its problem; on `fixtures/table`, `by` is read as given and a turn without it gives its problem; and a run of a two-turn test case on `fixtures/table`, the first turn by Wren and the second by Ash, each with one reply of narration only, sends a second request whose last user message's text begins `character.ash: ` (BRIEF-S4-04's prefix for group play).
- `console_tests.cpp`: unchanged but for anything the change of comments needs; the refusal is shown by `cli_play_table`.

That is seven new CTest tests. No test reaches the network or sets a real API key.

## Files you may create or change

Everything under `src/cli/` and `tests/cli/`. Nothing else: not `include/engine/`, `src/session/` or the other engine parts, not `client/` (BRIEF-S4-03's, merged), not `examples/` (BRIEF-S4-06) and not `tests/acceptance/` (BRIEF-S4-06 and S4-07).

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L cli --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine validate tests/cli/fixtures/table
./build/engine test tests/cli/fixtures/table --only scenes
./build/engine serve tests/cli/fixtures/table --scripted tests/cli/fixtures/table/scenes/tests/table.toml < tests/cli/input/serve_table.jsonl
./build/engine test examples/v5_sample
```

Each `ctest` run prints a line that starts `100% tests passed`, and the full run has exactly seven more tests than before your change. `validate` prints `no problems`. The `test` of the fixture prints exactly `tests/cli/expected/test_table.txt`, and the `serve` exactly `tests/cli/expected/serve_table.jsonl`. `engine test` on the sample prints exactly what it printed before, which is `tests/acceptance/expected_test_output.txt`:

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

Every test under `tests/acceptance/` must pass unchanged: the client (BRIEF-S4-03's, merged) takes a `ready` whose `players` lists one player character as a solo session, which it plays as stage three's client did, ignoring `viewer` and `turn_start`. If one does not pass, stop and report which and why, rather than change it.

## Out of scope

- The sample's secrets, the two-player example and the acceptance tests that play it (BRIEF-S4-06 and S4-07); the client (BRIEF-S4-03).
- HTTP, a relay, and more than one front-end per session (stage five, D-049); checking who typed a line, which the engine cannot do (design section 16).
- A viewer who sees everything; hiding the state digest (the known gap in design section 17); an order of play; seating fewer players than the experience lists.
- Any change to the session, the save or the game builder. If one is needed, stop and report it.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The text of `tests/cli/expected/serve_table.jsonl` and `serve_table_bad_lines.jsonl`, and your confirmation of each point listed under test 4.
4. For each regenerated `serve_<case>.jsonl` of `fixtures/serve`, the count of lines changed, and your confirmation that each changed only in the three ways in section 4 of "What to build".
5. The text of `test_table.txt` and `test_table_problems.txt`.
6. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
