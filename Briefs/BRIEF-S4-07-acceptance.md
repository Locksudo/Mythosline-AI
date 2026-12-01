Revision: 3

# BRIEF-S4-07: Acceptance

## Goal

Prove stage four's "done when" end to end, with the built engine and the built client, and with no network: the two-player example validates and its test cases pass, its ruleset is still an exact copy of the sample's, a two-player test case played through `engine serve --scripted` shows each player exactly the messages they may see and ends on the same digest as `engine test`, the client plays it at one terminal and shows each message once, marking those sent to only some players, `engine serve` stays within the hardware budget playing it, and the sample's secrets are kept from its one player. Then write the hand-run live check of group play (part 4 of `tests/acceptance/LIVE_CHECK.md`), bring parts 1 to 3 up to date with a note for a stage-four engine, and update the top-level `README.md`.

## Where this brief sits

Phase 5, the last brief of stage four. It starts once BRIEF-S4-03 (the client at a shared table) and BRIEF-S4-06 (the sample's secrets and the two-player example `examples/v5_coterie`) are merged, so everything before it is merged too: the data (S4-01), save format 2 (S4-02), the session (S4-04) and `engine serve` at protocol 2 (S4-05). Nothing runs alongside you.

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

Stage four's "done when" is quoted under "Background you need" above; this brief proves the items that the built programs show together, and writes the live check for the one run by hand. From the design's section 15 (the front-end API), quoted:

> **Addressed messages.** From stage four, every message from the engine except `error` is for one player, its **viewer**, named in its `viewer` field by the ID of that player's character (section 16). A message that several players may see is sent once to each of them: the copies are identical but for `viewer`, and they are sent one after another, in the order of the experience's list of player characters. A message that no player may see is not sent at all; section 17 says who may see which. With one player character, every message is addressed to that one player, so a front-end written for protocol 1 that ignores what it does not know, as the stage-three client does, still plays a solo session. An `error` is for the front-end itself and names no viewer.
>
> […]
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

From section 17 (visibility and secrets), quoted:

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
> **What the engine cannot promise.** The engine controls every message it builds, but not the Storyteller's words. If the model mentions a secret in public narration, every player reads it; only the standing instructions guard against that (D-014). A secret is as safe as the model's discretion.
>
> […]
>
> **V5 check.** A V5 ruleset keeps its secrets in data. Each character's clan is seen by its owner, so a player knows their own character's clan and not the others'. Marcus's attitude and his true allegiance are seen by the Storyteller only. `rules/schema/fact.toml` sets `audience = "storyteller"`, so a fact's text reaches no player through the state feed, while a character's list of known facts is seen by its owner, so a player sees which facts their character knows. Damage on Health and Willpower, which the other characters can see, is seen by everyone. A power of heightened senses is an action seen by its owner: only that player sees the roll, and the Storyteller whispers what the character perceives. A roll to notice someone following the coterie is an action that no player sees, so a failure gives nothing away. A social conflict between two characters is seen by everyone. A pact that two of three characters share is an owner value on each of the two. One interaction needs care: Hunger dice in a public check show the roller's Hunger, so a ruleset that wants Hunger private makes it an owner value and makes the checks that roll it actions seen by their owner. None of this needs an engine change, and the engine knows nothing of clans, Hunger or perception.

From section 16 (players and turns), quoted:

> **Every turn names its player.** A **turn** is the engine playing one line from one player, with its own narration. The line reaches the engine with the ID of the player character who speaks it: in the API's `turn` message (section 15), and in a test case's turn as `by`, since the key `player` already holds the line (section 12):
>
> […]
>
> **The console.** `play` (section 13) is for one person at a terminal, so it plays only an experience with one player character. `serve` plays any.

From section 9 (saving and loading), quoted:

> A save is a directory of plain text files:
>
> - a **snapshot**: the whole entity store at one moment, as JSON;
> - the **operation log**: one line of JSON per operation, appended as each happens;
> - a header recording the save's format number, the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
> - from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). Both are kept as further kinds of line in the operation log (`log.jsonl`), not as separate files. A resumed session reads the summary back instead of asking the model again.
> - from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.
>
> The snapshot is refreshed from time to time by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.
>
> One process writes to a save at a time. Group play keeps it so: one `engine serve` process plays a session, and every player's lines reach it through its one front-end (D-044). Concurrent writers are not supported.
>
> A stage-four engine refuses a save in format 1, made before stage four, with a message that names its format. A format-1 save records no player for its turns, and stage four changes the sample's files, so the content hash would refuse the sample's format-1 saves in any case.

## What is there now

- `tests/acceptance/CMakeLists.txt` registers, with label `acceptance`: `sample_validates`, `broken_reference_reported`, `sample_tests_pass` and `within_budget` (each `acceptance_test(<name>)`, running `<name>.cmake` with `-DENGINE=`, `-DSAMPLE=` and any further definitions it needs), and, through `client_acceptance_test(<name>)` (adding `-DCLIENT=`, `-DLINES=` and `-DWORK=`, with a timeout of 300 seconds), `client_plays_gate_guard`, `serve_digests_match` and `serve_within_budget`. `run_engine.cmake` and `run_client.cmake` hold the helpers (`engine_run`, `engine_expect`, `engine_test_digests`, `player_lines`, `read_caught`, `client_run`, `last_line`); every script removes `ANTHROPIC_API_KEY` from what it runs. `engine_test_digests`, `client_run` and `player_lines` use the experience in `SAMPLE`.
- `player_lines.cpp` builds `acceptance_player_lines <experience> <test case> <output file>`, which writes a test case's player lines, one a line, for the client; exit code 3 for a test case that continues from its save. After BRIEF-S4-05 each `TestTurn` also holds `by`, the turn's player.
- `LIVE_CHECK.md`: parts 1 to 3, run by hand with a key, on the sample. They were written for stages one to three. Part 1's step 3 describes `header.json` and `log.jsonl` as a stage-one engine wrote them; part 3's step 2 greps the client's log for `^< {"type":"text"` and `^< {"type":"turn_end"` and describes the first line, `ready`; part 3's steps 6 and 7 play the client's own stand-in scene, whose digests do not change.
- `README.md` (top level): building and testing, then "Playing through the API", which ends by calling `state` and `change` provisional and unfiltered.
- After BRIEF-S4-06: `examples/v5_sample` has nine test cases, among them `scenes/tests/secrets.toml`, and the secrets of design section 17; `examples/v5_coterie` (`V5 Coterie: Two at the Gate`, players `character.wren` and `character.ash`) has `scenes/tests/coterie.toml` (four turns, two by each player, with whispers, an action seen by its owner, two seen by the Storyteller only, a notice and a contest) and `scenes/tests/coterie_resume.toml` (a whisper, then a resume), and a `rules/` that is a copy of the sample's but for `rules/tests/`.

**The client in a group session** (BRIEF-S4-03), which your expected output must bear out. The first `ready`'s `players` decides: two or more player characters make a group session. A player character's name is the part of its ID after the first dot (`character.ash` is `ash`), and a player may always type the whole ID instead. After the first `ready`'s line the client prints `Players: <name>, <name>. Begin each line with a name and a colon, such as "<first name>: I look around."`. A line typed `<name or ID>: <text>` is sent as `{"type":"turn","player":"<ID>","text":"<text>"}`; a blank line is skipped and `/quit` ends the session, as in a solo session; and any other line, one whose text after the colon is blank included, is refused at the client with `[Begin the line with the name of the character who speaks it and a colon: <names>.]`, the names joined with " or " (`wren or ash` in the coterie). Each message is shown once: messages to every player from the first player's copy; an `action` once per run of copies, with ` (for <names>)` after its line when it went to some player characters but not all; a `whisper` as `[Whisper for <name>: <text>]`. A turn is over when the last player's copy of `turn_end` has arrived. Everything else prints as in a solo session.

## Interfaces you must honour

### `acceptance_player_lines`

```
acceptance_player_lines <experience> <test case> <output file> [--turns]
```

Without `--turns`, it writes what a person would type into the client: each turn's line as today in an experience with one player character, and as `<by>: <line>` (the whole ID of the turn's player, a colon, a space, the line) in one with two or more. In the group form, a turn whose line begins with a space or a tab is refused like the other lines the client could not send as they are (exit code 1, one line on standard error, nothing written), since the client drops spaces and tabs after the colon. With `--turns`, it writes one API `turn` message a line, `{"type":"turn","player":"<by>","text":"<line>"}`, keys in that order, compact, with `player` always given, for sending to `engine serve` without the client. The player and the line are written as JSON strings, escaped as the client escapes them; the helper may link `nlohmann_json` for this, which the dependency table allows in a `.cpp` file. Exit codes and every other behaviour stay as today. It still reaches the command-line program's code only through `engine_cli`; the client still links nothing of the engine.

### The new acceptance tests

Seven, each with label `acceptance`, none setting an API key:

| Test | What it runs | Passes if |
|---|---|---|
| `coterie_validates` | `engine validate examples/v5_coterie` | exit 0 and exactly `no problems` |
| `coterie_rules_match` | no program: compares two directories | every file under `examples/v5_sample/rules/` outside `rules/tests/` has a byte-for-byte copy at the same path under `examples/v5_coterie/rules/`, and the coterie's `rules/` holds no other file; a failure names each file missing, extra or different |
| `coterie_tests_pass` | `engine test examples/v5_coterie` | exit 0 and output exactly `tests/acceptance/expected_coterie_test_output.txt` (two `PASS` lines, `coterie_resume.toml` included, and `2 tests: 2 passed, 0 failed`) |
| `coterie_served` | `engine serve examples/v5_coterie --scripted …/coterie.toml`, its standard input the test case's turns written with `--turns` | exit 0, nothing on standard error, standard output exactly `tests/acceptance/expected_coterie_served.jsonl`, the digest of both last `turn_end` copies the one `engine test` prints for `coterie.toml`, and every check under "No secret leaks" below |
| `client_plays_coterie` | the client, with `--log`, on `engine serve --scripted …/coterie.toml`, its standard input the lines written without `--turns` | exit 0, nothing on standard error, standard output exactly `tests/acceptance/expected_client_coterie.txt` with last line `State digest: <the digest engine test prints for coterie.toml>`; in the `--log` file, eight `turn_end` lines received (two copies for each of four turns), each whisper received once, and four `turn` lines sent, each naming its player |
| `coterie_serve_within_budget` | as `serve_within_budget`, through the client with `--stats`, on `coterie.toml` | peak memory under 100 MB and slowest turn under 50 ms, as `serve_within_budget` checks them, and the client's last line the digest `engine test` prints |
| `sample_served_secrets` | `engine serve examples/v5_sample --scripted` on `gate_guard.toml` and on `secrets.toml`, each with its turns written with `--turns` | each run exits 0 with nothing on standard error; every line but an `error` names `"viewer":"character.player"`; `ready` holds `"protocol":2` and `"players":["character.player"]`; the `state` holds the player's own `clan` and `knows` and none of Marcus's `attitude`, `allegiance`, `clan` or `knows`, nor any `fact.` entity; in `gate_guard.toml` no `change` to `attitude` is sent; in `secrets.toml` an `action` named `action.sense` and a `change` to `knows` are sent, and no `action.spot`, no `action.learn` and no `change` to `attitude` |

**No secret leaks**, checked by `coterie_served` on every line it receives, by its `viewer`: no line for Wren holds `Nosferatu` or Ash's whisper's text, and no line for Ash holds `Toreador`, `fact.marcus_debt` or Wren's whisper's text; no line at all holds `Ventrue`, `Lucien Grey`, `blood debt`, `Cornelius Vey`, `"attitude"`, `"allegiance"`, `action.spot` or `action.learn`; `action.sense` is never in a line for Wren; each of the two whispers' texts is in exactly one line; and every line but an `error` names `character.wren` or `character.ash` as its viewer. Read the secrets from the coterie's files as BRIEF-S4-06 wrote them; if one of the words above is not there (a clan or a name spelled otherwise), use what is there and say so in your report.

Read JSON in the scripts with CMake's `string(JSON …)`, one line at a time, as `client_plays_gate_guard.cmake` does, and keep every expected file with `\n` line ends.

## What to build

1. **The helper.** `--turns` and the group form in `player_lines.cpp`, as above. Extend `player_lines()` in `run_client.cmake` with an optional `TURNS`, and let `engine_test_digests`, `client_run` and `player_lines` take the experience (today always `SAMPLE`), so the coterie's tests can use them; the existing tests' calls keep working unchanged.
2. **The seven tests**, each a `.cmake` script beside the others, registered in `tests/acceptance/CMakeLists.txt` with `acceptance_test` or `client_acceptance_test` and the coterie's directory passed in as a definition. Each script starts with a comment saying which "done when" item it proves, as the existing ones do; `coterie_rules_match` and `sample_served_secrets` prove none, so theirs say which item of stage four's "What is built" each checks (the copy of the sample's ruleset; the secret cases in the sample). Generate each expected file by running the built programs, then check it by hand: `expected_coterie_served.jsonl` against the table of who is sent what and the order of copies (design sections 15 and 17), message by message; `expected_client_coterie.txt` against the client's rules above. Say in your report that you did, and how many lines each holds.
3. **`LIVE_CHECK.md`.**
   - The opening paragraph names part 4 too.
   - Under each of parts 1, 2 and 3, a short paragraph "On a stage-four engine", in the manner of part 1's note on a stage-two engine: `header.json` holds `"format":2`, and a save made by an earlier engine is refused (part 4 shows it); each `"t":"player"` line in `log.jsonl` names `"player":"character.player"`; at the API every message but `error` names `"viewer":"character.player"`, `ready` holds `"protocol":2` and `"players"`, and each turn begins with a `turn_start`; and the sample now has secrets, so the Storyteller may call `action.sense`, `action.spot` or `action.learn`, and the client shows an action no player sees not at all. None is a failure, and part 3's counts are unchanged, since a solo session sends one copy of each message. Change nothing else in parts 1 to 3, unless a step can no longer pass as written, which you then fix and report.
   - **Part 4: stage four.** It proves "a session played through the client against the Anthropic backend with two players at one terminal can be saved, stopped and continued, and shows each whisper marked with its player", and makes about as many model calls as part 3, charged to the key in the same way. "Before you start" as for part 3, with the save `/tmp/v5_coterie` and the log `/tmp/v5_coterie.log` (`C:/Temp/…` on Windows). Steps, for Linux and for Windows in the UCRT64 shell, opened with part 3's note that in the UCRT64 shell's window an empty line shows after the line you typed when a line in `[brackets]` follows it (here the refusal, a whisper or an action) and after `/quit`, which is not a failure:
     1. **Play a new two-player session.** `rm -rf /tmp/v5_coterie`, then `./build/engine-client --log /tmp/v5_coterie.log ./build/engine examples/v5_coterie --save /tmp/v5_coterie`. It prints `Playing V5 Coterie: Two at the Gate (scene.elysium_gate).` and the `Players: wren, ash.` line. Type `I wait.` first: the client refuses it with its bracketed line, sends nothing, and prompts again. Then play, in turn, lines that invite each kind of secret, such as `wren: I walk up to the gatekeeper and show him the Prince's seal.`, `ash: I stay in the shadows and use my Auspex to read Marcus.` and `wren: I ask Marcus, quietly, who he is really waiting for tonight.`; if no whisper has shown after three turns, add `ash: I watch Marcus's eyes. What is he looking at?`. Part 4 needs at least one `[Whisper for …]` line before `/quit`: if none has shown after that line, play up to two more lines that invite one, such as a character using Auspex or speaking quietly to one character; if there is still none, carry on with steps 2 to 4 and say so in step 5. What to watch for: the narration arriving a few words at a time; each action shown once, an action seen by one player ending ` (for ash)` or ` (for wren)` (an action for Wren alone may appear only when the next message starts, such as the next whisper or narration, since until then the client cannot tell that Ash has no copy); each whisper as `[Whisper for ash: …]` or `[Whisper for wren: …]`. Type `/quit`; note the digest.
     2. **Look at the log and the save.** Commands that count the log's `turn_end` lines (twice the turns played) and show its `whisper` lines (one for each whisper shown, at least one, each with one viewer); that show no `state` line for `character.wren` holds Ash's clan and none for `character.ash` holds Wren's; that count the save's `"t":"whisper"` lines (one for each whisper shown, at least one) and show that each `"t":"player"` line names the player who typed it; and that show `header.json` holds `"format":2`.
     3. **Continue it.** The same client command again: `Continuing V5 Coterie: Two at the Gate (scene.elysium_gate).` and the `Players:` line; one more turn by each player that leans on what came before. The reply should follow on, and a whisper's content should not come back in public narration unless its player said it aloud. In the new log, `ready` has `"continued":true`. End with Ctrl+D on Linux, `/quit` on Windows.
     4. **A save from before stage four.** No model call is made, though the key stays set, since `serve` checks for it before it reads the save: copy the save, change its `header.json`'s `"format":2` to `"format":1` (give the `sed` line), and run the client on the copy. It ends at once, before any model call. It prints the engine's own `header.json: save format 1 was made before stage four; this engine reads only format 2` (on standard error), then `[The session failed: header.json: save format 1 was made before stage four; this engine reads only format 2]` and `[The engine stopped with exit code 1.]`, with no `Playing`, `Players:` or `State digest:` line, and it exits with code 1.
     5. **What to report**, for each platform: a short transcript of steps 1 and 3 (the lines typed, the client's bracketed lines and the gist of the narration), with every whisper line and every action marked `(for …)`; how many whispers showed, and after how many turns (a run with none does not prove the whisper part of the seventh "done when" item: report part 4 as not passed for whispers); step 2's counts and whether they agree with what was shown; whether step 3 said `continued` true and followed on; step 4's lines and exit code. Leave the key out.

     Then "Afterwards" (deleting the saves and logs) as in part 3.
4. **`README.md`.** Replace the paragraph that calls the state feed provisional with one on protocol 2: every message but `error` names its `viewer`, a message several players may see comes once to each, `ready` lists the players, each turn begins with `turn_start`, a `turn` names its `player` when the experience has more than one, and `state`, `change` and `action` are filtered by audience. Add a section **Group play**: `players` in `experience.toml`; the three audiences, on values and actions; whispers; that `play` is for one player and `serve` plays any; and how to play the coterie through the client at one terminal (`./build/engine-client ./build/engine examples/v5_coterie --save /tmp/v5_coterie`, each line beginning `wren:` or `ash:`), with a pointer to design sections 16 and 17. Keep it short and in the README's style.

## Tests

The seven acceptance tests above. Every existing test, in every part, passes unchanged. No test reaches the network or sets an API key.

## Files you may create or change

Everything under `tests/acceptance/`, and `README.md` at the top level. Nothing else: no engine code, not `client/`, not `examples/`. If one of them is wrong, stop and report it, with the change you propose.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L acceptance --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_coterie
./build/engine serve examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml < <the four turns, written with --turns>
```

Each `ctest` run prints a line that starts `100% tests passed`; the full run has exactly seven more tests than before your change. `engine test` prints exactly `tests/acceptance/expected_coterie_test_output.txt`, and the `serve` run exactly `tests/acceptance/expected_coterie_served.jsonl`. Run the live check yourself only if you have been given a key for it, which you have not: part 4 is for the project's owner to run by hand.

## Out of scope

- Running the live checks, which need a key; the owner runs them by hand.
- Any change to the engine, the client or the examples. A failure that only such a change would fix is reported, not worked around.
- HTTP, a relay and players on other machines (stage five, D-049).

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The text of `expected_coterie_served.jsonl` and `expected_client_coterie.txt`, with your confirmation that you checked each by hand as "What to build" asks.
4. The figures `coterie_serve_within_budget` printed (peak memory and slowest turn) on each platform you ran.
5. Part 4 of `LIVE_CHECK.md` as you wrote it.
6. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
7. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
8. Anything in this brief you could not do, and why.
