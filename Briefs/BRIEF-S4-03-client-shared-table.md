Revision: 2

# BRIEF-S4-03: The client at a shared table

## Goal

Let the text client `engine-client` play a group session at one terminal, as a **hot seat** (D-051): it plays every player character, each typed line begins with the name of the character who speaks it and a colon, and each message is shown once, marked when it was for only some players. A solo session plays exactly as in stage three, byte for byte. The client stays a separate program that knows the engine by its messages alone.

## Where this brief sits

Phase 1 of stage four, in parallel with BRIEF-S4-01 and BRIEF-S4-02, which touch none of your files. Everything you need from the engine is the message set below (protocol 2), which `engine serve` will speak once BRIEF-S4-05 is merged; until then you test against the stand-in engine in `client/tests/`, as stage three did. BRIEF-S4-07 then plays the two-player example through your client and the real engine and compares what it prints exactly, so keep to the lines below exactly.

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

> - Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it, and from protocol 2 it must also ignore message types it does not know.
> - The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
> - Standard output carries messages and nothing else. Standard error carries text for people only; a front-end may show it or discard it. It holds the problems that stop a session from starting, and two things written when a session that started ends: the `Model use:` line that `play` also prints, giving the model calls and tokens of a session that ran against the Anthropic backend and made a call, and then the `--stats` figures, if asked for (section 13, D-047).
> - The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends, so lines from several players are played one at a time in the order they arrive (D-015). A turn cannot be cancelled.
> - The messages do not depend on the transport, so a relay program that speaks HTTP (D-049, stage 5) can carry the same messages unchanged.
>
> **One session per process.** `engine serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. In group play that one front-end carries every player's lines to the engine and hands each player the messages addressed to them (D-044): the text client does so for players at one terminal (D-051), and the relay will for players on other machines (D-049). The engine cannot tell who typed a line, so it trusts the front-end to name the right player (section 16). The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, sends no more messages, and exits with code 0. A failure that stops the session ends it with code 1. A front-end that stops reading, or goes away, does not stop the turns it has already sent: the engine plays and saves them to their end, a message it cannot write is not a failure, and against the Anthropic backend those turns still make their model calls (D-047).
>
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
> - The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. A front-end that showed the pieces as they arrived can replace them with it.
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `engine serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made.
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

From section 16 (players and turns), quoted:

> **Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.
>
> **Who may speak for whom.** The engine cannot tell who typed a line, so it trusts the front-end to name the right player. Checking that a person speaks only for their own character belongs to whatever sits in front of the engine (D-044), such as the relay of stage five (D-049).

From section 17, who is sent what, quoted:

> | Message | Sent to |
> |---|---|
> | `ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end` | every player |
> | `state` | every player, holding only the values that player may see |
> | `change` | the players who may see the value it changes |
> | `action` | the action's audience |
> | `whisper` | the one player it names |
> | `error` | the front-end itself, naming no player |

The hot seat shows every player's secrets on one shared screen. It proves that the messages reach the right players, not that they stay secret; the relay of stage five gives each player a screen of their own (D-049).

## What is there now

The client is in `client/`: `main.cpp` (arguments, starting the engine, the `--log` file), `protocol.hpp` and `protocol.cpp` (the session: what it reads, shows and sends), `lines.cpp` (splitting the engine's output into lines), and `platform_posix.cpp` and `platform_windows.cpp`. Its tests are in `client/tests/`: most run `engine-client` against `client_fake_engine`, a stand-in engine that plays a script of lines out and lines expected in (`scripts/*.txt`), with the player's lines from `input/*.txt`, and compare what it prints with `expected/*.txt`; `protocol_test.cpp` plays sessions over a stand-in channel; `terminal_test.cpp` runs it on a POSIX pseudo-terminal; `independent.cmake` checks that it includes and links nothing of the engine.

What the client prints in stage three is fixed by this table (from BRIEF-S3-02), and stays so for a solo session:

| When | The client prints |
|---|---|
| `ready` arrives, `continued` false | `Playing <experience> (<scene>).` |
| `ready` arrives, `continued` true | `Continuing <experience> (<scene>).` |
| it is ready for the player's next line | the prompt `> `, with no line end, flushed |
| `text` arrives | the piece exactly as it came, with no line end, flushed; if it is the first piece of a reply and text of an earlier reply of the same turn was shown since the last discard, `\n\n` first (one `\n` if a bracketed line came between) |
| `discard` arrives | `[The Storyteller's reply was withdrawn.]` |
| `summarising` arrives | `[Summarising 1 earlier turn.]`, or `[Summarising <n> earlier turns.]` |
| `action` arrives | `[<name>]` if it has no rolls, otherwise `[<name>: <roll>; <roll>]`, each roll its tag, a space and its dice separated by spaces (`[action.check: normal 7 2 9; hunger 6 4]`); a roll with an empty tag is its dice alone |
| `notice` arrives | `[<text>]` |
| `error` of kind `bad_message` arrives | `[The engine refused a line: <text>]` |
| `error` of any other kind arrives | `[The session failed: <text>]` |
| `turn_end` arrives | the turn's `narration`, if no piece of text was shown during the turn and the narration is not empty; then an empty line |
| the engine's output ends before `ready` | `[The engine stopped before the session was ready.]` |
| the engine's output ends during a turn | `[The engine stopped in the middle of a turn.]` |
| the engine has exited with a code other than 0 | `[The engine stopped with exit code <n>.]` |
| the end, if any `ready` or `turn_end` was received | `State digest: <digest>`, the digest of the last one received |

`state`, `change`, unknown types and unknown fields are ignored, and every line from the engine is written to the `--log` file as `< <line>`, every line sent as `> <line>`. A typed line is sent as `{"type":"turn","text":"<the line exactly as typed>"}`; a blank line is skipped and `/quit` ends the session. At protocol 2 the client already plays a solo session correctly: it ignores `viewer`, `players` and `turn_start`, and a solo `turn` need not name its player.

## What to build

All of it in `client/`, mostly in `protocol.cpp`. Keep `protocol.hpp`'s interface (`Channel`, `run_session`); add to it only if a test needs to.

### 1. Solo or group

The first `ready` decides. If its `players` field is an array of two or more strings, none repeated, the session is a **group session**, and those are its **player characters**, in that order. Otherwise (no `players`, a `players` that is not such an array, or one entry) the session is a **solo session**, and the client does exactly what it does today, byte for byte: every existing client test passes unchanged, and a typed line is sent with no `player`.

### 2. Names

Each player character's **name**, as the client shows it and as a player types it, is the part of its ID after the first dot (`character.ash` is `ash`). If that part is empty, the ID has no dot, or another player character's ID gives the same name, the name is the whole ID. A player may always type the whole ID instead of the name.

### 3. Lines printed and sent in a group session

| When | The client prints or sends |
|---|---|
| the first `ready` has been shown | the line `Players: <name>, <name>. Begin each line with a name and a colon, such as "<first name>: I look around."` (the names in order, joined by `, `) |
| a typed line is blank, or is `/quit` | as today |
| a typed line begins with a name or ID, then a colon, then text that is not blank | sends `{"type":"turn","player":"<ID>","text":"<text>"}`, keys in that order, written as today (compact, bytes that are not UTF-8 as U+FFFD). The name is the text before the line's first colon with spaces and tabs trimmed from both ends; the text is everything after that colon with spaces and tabs removed from its start, and is otherwise sent exactly as typed |
| any other typed line | sends nothing, prints `[Begin the line with the name of the character who speaks it and a colon: <names>.]`, the names joined by `, ` with ` or ` before the last (`wren or ash`; `ana, ben or cora`), and prompts again |
| `whisper` arrives | `[Whisper for <name>: <text>]`, shown at once, `<name>` being its viewer's |
| an `action` is shown that was sent to some player characters but not all | the line it has today, then ` (for <names>)`: `[action.sense: normal 6 3; hunger 2] (for ash)`, the names in order joined as `a`, `a and b`, `a, b and c` |

Every other line the client prints in a group session is as in the table under "What is there now".

### 4. Showing each message once

In a group session every message from the engine but `error` names its `viewer`, and a message several players may see arrives as one copy per player, one straight after another, in the order of the player characters. The client shows each message once:

- **`ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end`** go to every player. The client shows the copy whose `viewer` is the first player character, as stage three shows the message (`turn_start` shows nothing, as an unknown type did), and ignores the other copies. The digest it prints at the end is that copy's.
- **`action`** goes only to the players who may see it. Copies that arrive one straight after another, equal in every field but `viewer`, whose viewers follow the order of the player characters with none repeated, are one action. The client shows it once, when that run ends: when the next message from the engine is not part of it, when the run has reached the last player character, or when the engine's output ends. A run still pending when the engine's output ends is shown at once, marked by the copies that arrived, before anything the client prints about the end: `[The engine stopped in the middle of a turn.]`, the exit-code line and `State digest:`. An action whose copies stop before the last player character is therefore shown only when the next message arrives, which in a live session may be after the next model call; that is expected. If the run holds every player character, the action's line is as today; otherwise it is marked as in the table above.
- **`whisper`** goes to one player and is shown at once, as in the table above.
- **`state`** and **`change`** show nothing, as today.
- **`error`** names no viewer and is shown as today. Any other message with no `viewer` is shown as in a solo session; a copy whose `viewer` is not one of the player characters is ignored.

A turn sent by the client is over once the copy of `turn_end` for the **last** player character has arrived (or an `error` of kind `bad_message` or `failed`, as today); only then does the client prompt again, so that no copy of one turn is read after the next line is typed. If the engine's output ends first, the client prints `[The engine stopped in the middle of a turn.]` as today. Every line from the engine, every copy included, still goes to the `--log` file.

### 5. What does not change

The command line, `--help`, the `--log` file's format, starting the engine, the exit codes, what goes to standard error, and everything about a solo session.

## Tests (`client/tests/`, label `client`)

Keep every existing test unchanged; all must pass as they are. Add these, each a `client_test` against the stand-in engine with a script, an input file and an expected output, unless it says otherwise. The scripts are written by hand from the design's message tables: two player characters `character.wren` and `character.ash` unless a case says otherwise, every copy in their order.

1. **`solo_protocol_2`.** `scripts/scene.txt` rewritten as protocol 2 would send it: every message with `"viewer":"character.player"`, `ready` with `"protocol":2` and `"players":["character.player"]`, a `turn_start` before the action. The client prints exactly `expected/scene.txt` (reuse the file) and sends exactly the turn line it sends today, with no `player`.
2. **`group_scene`**, with its `--log` file. Two `ready` copies, two `state` copies; a line typed `wren: I knock at the stage door.`, sent with `"player":"character.wren"` and the text `I knock at the stage door.`; then two copies each of `turn_start`, an action everyone sees, the pieces of a reply, and `turn_end`; then a line typed `ash:I watch the alley.` (no space after the colon), and in its turn an action whose only copy is for `character.ash` (marked `(for ash)`), a whisper for `character.ash`, an action whose only copy is for `character.wren` followed by a `change` for `character.wren` (so the run ends on a message of another type), two `notice` copies, and two `turn_end` copies. The output shows the `Players:` line, each message once, the two marks and the whisper line, and ends on the digest of the last `turn_end`.
3. **`group_lines`.** Typed lines with no colon, with a name that is no player's (`marcus: Hello.`), with nothing after the colon (`ash:   `), with spaces around the name (`  ash :  I wait.`, sent as `I wait.`), with the whole ID (`character.wren: I wait.`), with a colon in the text (`wren: I say: wait.`, sent as `I say: wait.`), a blank line, and `/quit`. Each refused line prints the bracketed line once and sends nothing; the script's `>` lines check each line sent.
4. **`group_names`.** Players `character.ash` and `npc.ash`: both are named by their whole IDs in the `Players:` line, in the refused-line hint and in marks, and `ash: Hello.` is refused.
5. **`group_three`.** Three player characters `character.ana`, `character.ben` and `character.cora`: an action with copies for `ana` and `cora` only is marked `(for ana and cora)`; one for all three is not marked; the hint reads `ana, ben or cora`; and two copies of the same action one after the other are shown as two actions both when the run is broken by an earlier player before it reaches the last (`ben` then `ana`, shown as `(for ben)` and `(for ana)`) and when a viewer repeats (`ana` then `ana`, each shown as `(for ana)`).
6. **`group_ends_part_way`.** The engine's output ends after the first player's `turn_end` copy and before the second's: the narration is shown, then `[The engine stopped in the middle of a turn.]`, then the exit-code line if the stand-in exits with a code other than 0.
7. **`group_continued`.** `ready` with `"continued":true`: `Continuing …`, then the `Players:` line.

In `protocol_test.cpp`, add one group case over the stand-in channel with echoed lines, checking the prompt and the line ends as the existing echoed cases do, and that the pending action of a run is shown before the narration of `turn_end`; and a second group case whose engine output ends on an `action` copy for the first player character only, checking that the action's line, marked, comes before `[The engine stopped in the middle of a turn.]`. Register every new test in `client/tests/CMakeLists.txt`; `client_independent` must still pass.

## Files you may create or change

Everything under `client/`. Nothing else: not the top-level `CMakeLists.txt`, not the engine, not `tests/acceptance/` (BRIEF-S4-07 plays your client against the real engine there).

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L client --output-on-failure
ctest --test-dir build --output-on-failure
```

Each run prints a line that starts `100% tests passed`. The full run passes every test that passed before your change, plus seven new ones (`client_solo_protocol_2`, `client_group_scene`, `client_group_lines`, `client_group_names`, `client_group_three`, `client_group_ends_part_way` and `client_group_continued`; the two cases added inside `client_protocol` are not tests of their own): 151 in a normal build and 153 in one without libcurl on Linux (150 and 152 on Windows), counted before BRIEF-S4-01 and S4-02, which run alongside you, add their own.

## Out of scope

- A client for one seat of a group, or for players on other machines: the relay is stage five's (D-049).
- Showing the state feed (`state`, `change`), or anything of an action's `result` or a `turn_start`: the client shows none of them, as in stage three.
- Hiding one player's secrets from another at the shared screen: the hot seat cannot (D-051).
- Any change to the engine, `engine serve` or `tests/acceptance/`.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The output of `client_group_scene` as the client printed it, and its `--log` file.
4. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
5. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
6. Anything in this brief you could not do, and why.
