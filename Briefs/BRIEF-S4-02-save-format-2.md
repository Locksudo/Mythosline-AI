Revision: 2

# BRIEF-S4-02: Save format 2

## Goal

Move saves to **format 2**. The record of each player's line names the player it came from, a new kind of record holds each whisper (something the Storyteller tells one player privately), and the header says format 2. A save in format 1, made before stage four, is refused with a message that names its format. This brief changes the save files' format and nothing that decides what goes into them: the session fills in the player and writes whispers in BRIEF-S4-04, and until then it writes an empty player.

## Where this brief sits

Phase 1 of stage four, in parallel with BRIEF-S4-01 (players and audiences in the data) and BRIEF-S4-03 (the client), which touch none of your files. BRIEF-S4-04 (the session) is built on what you write and starts once you and S4-01 are merged: it writes the player of each line and each whisper through the interface below, and reads them back when a session is continued, so keep to it exactly.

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

From the design's section 9 (saving and loading), quoted:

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

From section 17, on whispers, quoted (the session makes and checks them; you only store them):

> **Whispers.** A **whisper** is something the Storyteller tells one player privately. The model whispers through a built-in tool, `engine.whisper`, offered beside `engine.set_value` (section 10):

and, after the table of its two parameters (`player` and `text`) and the checks of a call:

> An accepted whisper changes no state; the engine sends it to that player alone, as one `whisper` message holding the whole text, not in pieces, and records it in the save (section 9).

## What is there now

- `include/engine/save.hpp`: `SaveHeader` (`format = 1`, `experience`, `content_hash`, `start_scene`), `Snapshot`, `RecordType { Op, Roll, Player, Narration, Summary, Usage }`, `LogRecord`, `SaveWriter` and `load_save`.
- `src/save/format.cpp`: `encode_header` refuses any format but 1 (`unsupported save format <n>`) and writes `{"format":1,"experience":…,"content_hash":…,"start_scene":…}`; `decode_header` reads the format first and refuses any but 1 with the same message, then the three strings, then refuses unknown fields with `only_fields`. `encode_record` writes a player record as `{"t":"player","text":…}`, and `decode_record` reads `t` and then each type's fields, refusing a missing field (`field '<name>' is missing`), one of the wrong type (`field '<name>' must be a string`) and an unknown one (`unknown field '<name>'`).
- `src/save/save.cpp`: `load_save` prefixes a header problem with `header.json: `, and a log line's with `log.jsonl line <n>: `.
- `tests/save/format_tests.cpp` and `writer_tests.cpp` check bytes written and problems read; `test_wrong_format` checks that format 2 is refused, which is now the format this engine writes.
- Outside your directories, three places write or expect format-1 files and are yours for the change of format only:
  - `src/session/session.cpp`, in the constructor that starts a new session: `const SaveHeader header{1, game.name, game.content_hash, scene_};`.
  - `tests/session/save_tests.cpp`: a test that appends a player record by hand to simulate a crash (`{"t":"player","text":"I wait."}`), and two that compare log lines with `{"t":"player","text":"I begin the ritual."}` and `{"t":"player","text":"Hello?"}`.
  - `tests/session/context_tests.cpp`: four checks of log lines that hold a player record: `{"t":"player","text":"I smile."}` (line 844), `{"t":"player","text":"I approach the gate."}` and `{"t":"player","text":"I wait."}` (lines 910 and 913, in one list), and `{"t":"player","text":"I approach the gate."}` again in an escaped string at line 995 (`a_save_with_no_summary_or_usage`).

## Interfaces you must honour

In `include/engine/save.hpp`:

```cpp
// The format this engine writes, and the only one it reads (design section 9).
inline constexpr int kSaveFormat = 2;

struct SaveHeader {
    int format = kSaveFormat;
    ...  // the other three fields as today
};

enum class RecordType { Op, Roll, Player, Narration, Summary, Usage, Whisper };
```

Add at the end of `LogRecord`:

```cpp
    std::string player;          // Player: the player character whose line `text` is; Whisper: the
                                 // player character whose player heard it
```

and change the comment on `text` to say that for `Whisper` it is what the Storyteller told that player. Nothing else in the header changes.

**What is written** (one JSON object per line, keys in this order, as the other records are written):

| Record | Line |
|---|---|
| header | `{"format":2,"experience":"…","content_hash":"…","start_scene":"…"}` |
| player | `{"t":"player","player":"character.wren","text":"I knock."}` |
| whisper | `{"t":"whisper","player":"character.ash","text":"Marcus is afraid."}` |

Every other record is written exactly as today. `encode_header` refuses any format but 2 with `unsupported save format <n>`. A player or whisper record is written with whatever `player` holds, an empty string included: the save stores the ID, and the session decides whether it names a player character (it refuses one that does not when a session is continued).

**What is read.**

- A header whose format is 2 is read as today, with the same three strings and no other field.
- A header whose format is 1 is refused with `save format 1 was made before stage four; this engine reads only format 2`, so `load_save` reports `header.json: save format 1 was made before stage four; this engine reads only format 2`. Nothing after the format is read.
- Any other format is refused as today: `unsupported save format <n>`.
- A player record and a whisper record each have exactly `t`, `player` and `text`, both strings: a missing one gives `field '<name>' is missing`, one that is not a string `field '<name>' must be a string`, and any other field `unknown field '<name>'`, as for the other records. An empty `player` is read as it is.

## What to build

1. The header, record type and field above, in `include/engine/save.hpp`, `src/save/format.cpp` and, if needed, `src/save/save.cpp`.
2. In `src/session/session.cpp`, change only the header line named above to `const SaveHeader header{kSaveFormat, game.name, game.content_hash, scene_};`. The session then writes format-2 saves, with an empty `player` in each player record, which BRIEF-S4-04 fills in. Leave every other line of `src/session/` alone: the session ignores whisper records when it continues a session until S4-04, which is correct, since nothing writes one yet.
3. In `tests/session/save_tests.cpp` and `tests/session/context_tests.cpp`, change only the player records named above (three and four), each to hold `"player":""` after `"t":"player"`, so that they match what the session now writes and what the reader requires. If any other test outside your directories fails because of the change of format, stop and report it rather than change it.

## Tests

Keep every existing test, changed only where format 1 becomes format 2 and where a player record gains its `player`. In `tests/save/format_tests.cpp`:

1. **Bytes.** The header, a player record, a whisper record, and a player record with an empty `player`, written exactly as in the table; each read back equal to the record written.
2. **Round trip.** A log holding every record type, `Whisper` included, written by a `SaveWriter` and read back by `load_save`, record for record.
3. **Format 1.** A save directory whose `header.json` is `{"format":1,"experience":"V5 Sample","content_hash":"0123456789abcdef","start_scene":"scene.elysium_gate"}` and whose other files are good: `load_save` throws `SaveError` with exactly `header.json: save format 1 was made before stage four; this engine reads only format 2`. The same with a header holding the format alone.
4. **Other formats.** 3 and -1 refused with `unsupported save format 3` and `unsupported save format -1`; `"2"` with `field 'format' must be an integer`; writing a header of format 1 or 3 refused with `header.json: cannot write: unsupported save format <n>`.
5. **Fields.** For a player record and a whisper record alike: `player` missing, `player` a number, `text` missing, and an unknown field `x`, each refused with `log.jsonl line <n>: ` and the message above. A whisper record with `"player":""` is read.
6. Every existing test that wrote or expected format 1 now writes or expects format 2.

In `tests/save/writer_tests.cpp`, add a whisper record to an existing test that appends records and reopens the save, checking it is counted as a line and read back. No test reaches the network.

## Files you may create or change

`include/engine/save.hpp`; everything under `src/save/` and `tests/save/`; the one header line in `src/session/session.cpp`; the three player records in `tests/session/save_tests.cpp`; and the four in `tests/session/context_tests.cpp`. Nothing else: in particular not `src/game/`, `include/engine/schema.hpp`, `include/engine/game.hpp`, any `experience.toml` or `client/`, which BRIEF-S4-01 and BRIEF-S4-03 are changing at the same time.

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L save --output-on-failure
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
./build/engine test examples/v5_sample
```

Each run prints a line that starts `100% tests passed`, and the full run has the same number of tests as before (144 in a normal build, 146 in one without libcurl, on Linux; 143 and 145 on Windows). `engine test` prints exactly what it printed before, which is the content of `tests/acceptance/expected_test_output.txt` (one of its test cases, `session_ceiling.toml`, saves and continues a session, so it reads back what you now write):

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

The session tests that compare log lines (in `tests/session/save_tests.cpp` and `tests/session/context_tests.cpp`) show what a saved session now writes: a format-2 header, and each player record with `"player":""`.

## Out of scope

- Filling in the player of each line, writing whisper records, and checking either when a session is continued (BRIEF-S4-04).
- Reading or converting a format-1 save: it is refused (design section 9).
- The list of player characters: it is not saved, since `experience.toml` is covered by the content hash.
- Any other change to the snapshot, the header's other fields or the other records.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The final text of what you changed in `include/engine/save.hpp`.
4. The seven player records in `tests/session/save_tests.cpp` and `tests/session/context_tests.cpp` as you left them, and the header line in `src/session/session.cpp`.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
