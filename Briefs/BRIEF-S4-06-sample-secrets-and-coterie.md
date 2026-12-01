Revision: 3

# BRIEF-S4-06: The sample's secrets and a two-player example

## Goal

Give the sample V5 experience its secrets, in data alone, and add a second, small experience for two players. In `examples/v5_sample`, each character's clan is seen only by its own player, Marcus's attitude and his true allegiance by the Storyteller only, every fact's text by no player, and a character's list of known facts by its own player; a power of heightened senses is a roll only its character's player sees, a roll to notice something is one no player sees, and learning a fact is recorded quietly. The sample stays a solo experience with one player character. The new experience, `examples/v5_coterie`, seats two player characters at the same gate, runs on an exact copy of the sample's ruleset, and holds the test cases for group play: BRIEF-S4-07 plays `coterie.toml` through `engine serve --scripted` and the client, and runs both under `engine test`. No engine code changes.

## Where this brief sits

Phase 4 of stage four. It starts once BRIEF-S4-05 (the command line) is merged, so `engine test`, `validate` and `engine serve` at protocol 2 already do everything this brief's data needs: audiences (BRIEF-S4-01), the marks, `engine.whisper` and saved whispers (S4-02 and S4-04), and each player's own copy of every message (S4-05). BRIEF-S4-07 (acceptance) starts once you and BRIEF-S4-03 (the client) are merged: it checks that your copy of the ruleset stays identical, plays `coterie.toml` through the client and runs both of your two-player test cases under `engine test`, and updates `LIVE_CHECK.md` for what you change.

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

From the design's section 17 (visibility and secrets), quoted:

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
>
> […]
>
> **Fixed during play.** An audience is part of the experience's data and does not change during a session (D-014). A secret that a player learns in play reaches them in a whisper, and a ruleset that wants the learning to be exact records it as a value that player can see, such as the fact's ID added to their character's list of known facts by an action. The fact's own text is still seen only by its own audience.
>
> **What the engine cannot promise.** The engine controls every message it builds, but not the Storyteller's words. If the model mentions a secret in public narration, every player reads it; only the standing instructions guard against that (D-014). A secret is as safe as the model's discretion.
>
> […]
>
> **V5 check.** A V5 ruleset keeps its secrets in data. Each character's clan is seen by its owner, so a player knows their own character's clan and not the others'. Marcus's attitude and his true allegiance are seen by the Storyteller only. `rules/schema/fact.toml` sets `audience = "storyteller"`, so a fact's text reaches no player through the state feed, while a character's list of known facts is seen by its owner, so a player sees which facts their character knows. Damage on Health and Willpower, which the other characters can see, is seen by everyone. A power of heightened senses is an action seen by its owner: only that player sees the roll, and the Storyteller whispers what the character perceives. A roll to notice someone following the coterie is an action that no player sees, so a failure gives nothing away. A social conflict between two characters is seen by everyone. A pact that two of three characters share is an owner value on each of the two. One interaction needs care: Hunger dice in a public check show the roller's Hunger, so a ruleset that wants Hunger private makes it an owner value and makes the checks that roll it actions seen by their owner. None of this needs an engine change, and the engine knows nothing of clans, Hunger or perception.
>
> **Opposite check.** A d20 ruleset uses the same mechanism through data alone. `rules/schema/monster.toml` sets `audience = "storyteller"`, so no player sees a monster's hit points or armour; the player characters' hit points are seen by everyone; a warlock's patron is an owner value. A Perception check that the Storyteller rolls in secret is an action no player sees, and a vision sent to the cleric alone is a whisper. Nothing in the three audiences, the owner rule or the whisper is specific to V5.

From section 16 (players and turns), quoted:

> **Player characters.** `experience.toml` lists the player characters by ID, in order (D-050):
>
> ```toml
> # experience.toml (illustrative only)
> players = ["character.wren", "character.ash"]
> ```
>
> Every session seats all of them; a solo experience lists one. The list is required, holds at least one ID, names only entities that exist, and names none twice; `validate` reports any breach with file, line and column. An entry may be of any kind, since the engine does not know which kinds are characters. The order is the order in which the engine sends each player their copy of a message (section 15).
>
> […]
>
> **What the Storyteller is told.** The engine's standing instructions (section 14) name the player characters. When there are two or more, they also say that each player's line begins with the ID of the character who speaks it, and that everything the Storyteller narrates is heard by every player (section 17). In the window of recent turns, each line then begins with its player's ID, as in `character.ash: I wait in the alley and watch the door.` A solo context names no one on its lines.
>
> […]
>
> **V5 check.** A **coterie** (a small group of vampires who act together) of two arrives at Elysium. Both player characters are listed in `players`, and both players speak when they like: one talks to the gatekeeper while the other watches the alley. A social conflict between the two characters themselves is an ordinary contest, called by the Storyteller when one presses the other. When a fight breaks out, a V5 ruleset that wants a set order keeps it as a value on each character, set by an action at the start of the conflict, and the Storyteller calls on each character in turn. The engine knows nothing of conflict, order or coteries.

From section 15 (the front-end API), quoted. `gate_guard.toml` must bear out the first example (point 2 under "Tests"). The second shows the shape of a group turn, which `coterie.toml`'s turn 2 follows with two differences: its `action.sense` arguments hold `pool`, and a rejected whisper comes before the whisper to Ash, so its narration is reply 4, not 3.

> **An example.** The stage-one scene played with `engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml` (illustrative only: → is from the front-end, ← from the engine, and "…" marks what is left out). The sample has one player character, `character.player`, so every message is addressed to that player and the `turn` need not name its player. The test case's three canned replies are a check, a direct write and the narration, so the narration is reply 3; its replies report no tokens, so `used` stays 0. Marcus's attitude is seen by the Storyteller only (section 17), so `state` leaves it out, and the direct write that changes it sends the player nothing.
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

From section 12 (testing), quoted:

> From stage four, a test case's canned replies may call `engine.whisper` like any other tool, and what each player is sent is tested the same way, through `engine serve --scripted` with files of message lines, which hold one copy of each message per player who may see it (sections 15 and 17).

## What is there now

- `examples/v5_sample/`: one scene at the gate of Elysium; `characters/player.toml` (Wren Castell, `character.player`) and `characters/marcus.toml`; the schema in `rules/schema/` (`character.toml` declares `name`, `concept`, `hunger`, the six tracker values, a rating per trait, `attitude` with `storyteller = true` and `knows`, a list of references; `fact.toml` declares `text`); five actions in `rules/actions/` (`check`, `contest`, `damage`, `feed`, `rouse`), each a `.toml` and a `.lua`; `setting/facts/prince.toml`; eight test cases; and `README.md`, which describes every file. `experience.toml` holds `players = ["character.player"]` (BRIEF-S4-01) and the Storyteller's instructions. Nothing names an audience yet, so everything is seen by everyone.
- An action's `script` names its file relative to the action's directory, and two actions may name the same script, which then must take exactly the parameters each declares (`load_scripts` in `src/session/session.cpp` loads each script once). So an action that is a check seen by fewer players can be `check.lua`'s parameters and file with its own `.toml`.
- `tests/acceptance/expected_test_output.txt` is what `engine test examples/v5_sample` prints (checked by `sample_tests_pass`), and `tests/acceptance/expected_client_gate_guard.txt` what the client prints playing `gate_guard.toml`, its last line the state digest (`client_plays_gate_guard`). Both are yours, because every new value changes every digest.
- `tests/acceptance/serve_digests_match.cmake` plays every sample test case that serve can play through the client, and passes only if exactly `expected_played` of them were played (`set(expected_played 7)`, and "7 test cases" in its opening comment): your ninth test case makes it 8, and that number is yours to change, nothing else in the file.
- `tests/acceptance/broken_reference_reported` copies the sample and breaks the one `"character.marcus"` in `scenes/elysium_gate.toml`: leave that file as it is.
- `scenes/tests/long_session.toml` works through, in its opening comment, the request sizes of stage two (the system text and tools, 3028 tokens; the opening block's bytes, turn by turn) and the token counts its canned replies report; `session_ceiling.toml` relies on it for turns 1 to 9 and works through its own totals and estimates. After the first turn, a turn's estimate is the counts the last reply reported, plus the player's line and any growth of the opening block; the first turn's is measured from its request. So new values, marks and tools make every request larger and raise turn 1's estimate, and a little those of turns 3 and 4 (Marcus's attitude now carries its mark), without changing a fold or a check: turn 1 stays well under its budget, and no turn that folds changes.

## Interfaces you must honour

Everything you write is data and Lua, read by the engine as built: no engine file, header or test outside `examples/` and the two expected files above changes. The names below are the contract BRIEF-S4-07 builds on:

| Thing | Name |
|---|---|
| the two-player experience | `examples/v5_coterie`, `name = "V5 Coterie: Two at the Gate"` |
| its player characters, in order | `character.wren`, `character.ash` |
| its non-player character | `character.marcus` |
| its scene, and start | `scene.elysium_gate` |
| the actions added to the ruleset | `action.sense` (seen by its owner), `action.spot` (seen by the Storyteller only), `action.learn` (seen by the Storyteller only) |
| the values added to the character schema | `clan` (owner), `allegiance` (Storyteller only) |
| the new fact | `fact.marcus_debt` |
| the sample's new test case | `scenes/tests/secrets.toml` |
| the coterie's test cases | `scenes/tests/coterie.toml`, `scenes/tests/coterie_resume.toml` |

The coterie's `rules/` holds an exact copy, byte for byte, of every file under `examples/v5_sample/rules/` outside `rules/tests/`, at the same path, and nothing else (no `rules/tests/`, since the sample's rules test cases name `character.player`). BRIEF-S4-07 adds a test that checks this.

## What to build

### 1. The sample's ruleset (`examples/v5_sample/rules/`)

In `rules/schema/character.toml`:

- At the top level, `audience = "everyone"`, with a comment that a character's values are seen by every player unless a value says otherwise (design section 17).
- A new value `clan` (text, `audience = "owner"`), with a comment: a character's clan is known to its own player only.
- A new value `allegiance` (text, default `""`, `audience = "storyteller"`), with a comment: whom the character truly serves, if not the Prince, which only the Storyteller sees; empty for a character with no hidden loyalty.
- `attitude` gains `audience = "storyteller"`, and its comment says how the character feels about the player characters (not "the player's character"), which no player sees.
- `knows` gains `audience = "owner"`, and its comment says that a player sees which facts their character knows, while a fact's text is seen by the Storyteller only (`rules/schema/fact.toml`).
- `hunger`'s comment gains one sentence: Hunger is seen by everyone, and since a public check shows its Hunger dice, a ruleset that wanted Hunger private would make it an owner value and its checks actions seen by their owner.

In `rules/schema/fact.toml`, at the top level, `audience = "storyteller"`, with a comment: no player is sent a fact's text; a player sees only which facts their character knows.

Three new actions in `rules/actions/`, each with a comment and a `description` written for the model as the others are:

- `sense.toml`: Auspex's Heightened Senses. `script = "check.lua"`, the same three parameters as `check.toml` (`character`, `pool`, `difficulty`, with the same kinds and limits), `audience = "owner"` and `owner = "character"`. Its description tells the model to give the pool `["attribute.wits", "skill.awareness"]`, that only the character's player sees the roll, and to tell that player what the character perceives with `engine.whisper` when there is more than one player.
- `spot.toml`: a check rolled in secret, for something a character might notice without knowing they were tested, such as being followed. `script = "check.lua"`, the same three parameters, `audience = "storyteller"`. Its description says that no player sees the roll, so narration should give away nothing of a failure.
- `learn.toml` and `learn.lua`: records that a character has learned a fact. Parameters `character` (reference) and `fact` (reference), `audience = "storyteller"`. The script adds `fact` to the character's `knows` if it is not there already, and returns `{ learned = <true if it was added> }`; it rolls no dice. Its description names facts by their IDs, such as `fact.prince`, never by a file path. The action is seen by no player, but the change to `knows` reaches the character's own player, by `knows`'s audience: that player sees which fact they learned, and never its text.

Change no other file under `rules/`: `check.lua` and the other actions stay as they are, so every existing rules test case passes unchanged.

### 2. The rest of the sample

- `characters/player.toml`: `clan = "Toreador"`. `characters/marcus.toml`: `clan = "Ventrue"`; `allegiance = "Lucien Grey, the Baron of the docks, to whom he owes a blood debt"`; `knows = ["fact.prince", "fact.marcus_debt"]`. Extend each file's opening comment by a sentence for what is new.
- `setting/facts/marcus_debt.toml`: `text = "Marcus, the Prince's gatekeeper, owes a blood debt to Lucien Grey, the Baron of the docks, who wants the Prince's Elysium for himself."`, with a comment: a fact only Marcus knows at the start, which is his secret.
- `experience.toml`: two paragraphs added at the end of `storyteller`, in its style:

  ```
  When the player's character uses Auspex to sharpen her senses, call the action.sense tool as you \
  would action.check, with the pool ["attribute.wits", "skill.awareness"]: only her player sees that \
  roll. When someone might notice something without knowing they were tested, such as Marcus \
  catching her using a power, call the action.spot tool the same way: no player sees that roll, so \
  narrate only what the character perceives. When the player's character learns one of the facts \
  (fact.prince, fact.marcus_debt), call the action.learn tool with character and the fact's ID, so \
  that the engine records that she knows it.

  Some values are secrets. A character's clan is seen only by that character's player; Marcus's \
  attitude and allegiance, and the text of every fact, by you alone. Marcus's allegiance is the truth \
  behind his manner tonight: let it show in what he does, never in what you say about him.
  ```

  and the file's opening comment says the sample stays a solo experience, with one player character.
- `scenes/tests/secrets.toml`: a solo test case, with a dice list and an opening comment that works through its dice as the others do. Turn 1: the player's character sharpens her senses and studies Marcus: `action.sense` for her (Wits 2 + Awareness 1, three dice, two of them Hunger dice at Hunger 2), then `action.spot` for Marcus (Wits 3 + Awareness 3, six dice, one a Hunger die) as he notices, or does not, that she uses a power, then narration. Turn 2: she asks Marcus whose side he is on: `action.learn` of `fact.marcus_debt` for her, `engine.set_value` of Marcus's `attitude` to `"-1"`, then narration. Her learning the debt is only recorded: the narration does not tell it. `results` checks every call; `[expect]` checks her `knows` (`["fact.prince", "fact.marcus_debt"]`) and Marcus's `attitude`. Narration names no secret.
- `scenes/tests/long_session.toml` and `session_ceiling.toml`: replies, counts and checks unchanged. Add one sentence to `long_session.toml`'s opening comment, after the paragraph that gives the request sizes, and one to `session_ceiling.toml`'s, after the paragraph that begins "The estimates:": these sizes are stage two's; stage four's standing instructions, marks, values and tools make every request the engine now builds larger than the counts given, and the test still checks the folds and the ceiling exactly, because from the second turn the estimate grows from the counts the replies report, so only turn 1's estimate, which is measured from its request, and a little those of turns 3 and 4 grow, and no turn that folds changes. Quote any figure you give from the engine; never work one out by hand.
- `README.md`: brought up to date for what is new (the secrets, the three actions, the new fact, the ninth test case, that the sample stays solo, and a pointer to `examples/v5_coterie`), with the layout listing each new file, every line the change makes false corrected (the counts of actions, Lua scripts and test cases, the `9 tests: 9 passed, 0 failed` line, what Marcus knows), and its `experience.toml` line naming the player characters (`players`, added by BRIEF-S4-01) beside the name, start scene, the Storyteller's instructions, the budget and owners.

### 3. The two-player experience (`examples/v5_coterie/`)

- `experience.toml`: an opening comment saying what it is for; `name = "V5 Coterie: Two at the Gate"`, `start = "scene.elysium_gate"`, `players = ["character.wren", "character.ash"]`, the sample's `[budget]` and `[owners]` tables, and a `storyteller` text that is the sample's rewritten for two player characters: it names both, says that each player's line begins with the ID of the character who speaks it and that narration is heard by both, never decides what either character says, does or feels, and tells the model how to use every action, as the sample's does, and `engine.whisper` to tell one player what only their character perceives. Keep it no more than about a fifth longer than the sample's.
- `rules/`: the exact copy described under "Interfaces", made after section 1 is done.
- `characters/wren.toml`: Wren Castell, the sample's `player.toml` as section 2 leaves it (`clan = "Toreador"`, no `allegiance`), knowing `fact.prince`, its opening comment rewritten for the coterie. `characters/ash.toml`: `name = "Ash Mercer"`, `concept = "An informant who knows the city's back ways"` and `clan = "Nosferatu"`, with every trait rated, Hunger 1, unhurt, Health 7 and Willpower 4, knowing `fact.prince`. `characters/marcus.toml`: as the sample's (with its clan, allegiance and `knows`), its opening comment rewritten for two player characters and without the sample's pointer to `scenes/tests/social_conflict.toml`, which the coterie does not have.
- `setting/facts/`: copies of the sample's `prince.toml` and `marcus_debt.toml`.
- `scenes/elysium_gate.toml`: the sample's scene, its description written for two arriving together.
- Every player sees each character's `name` and `concept` and the scene's `title` and `description`, so none of them names a clan, Marcus's allegiance, Lucien Grey, a blood debt, Cornelius Vey or a fact's text: BRIEF-S4-07's `coterie_served` reads every line sent for these words.
- `scenes/tests/coterie.toml`: the group test case, with a dice list, `by` on every turn and an opening comment that works through its dice and what each player is sent. Four turns:
  1. By Wren, `"I walk up to the gatekeeper and show him the Prince's seal on my letter."`: `action.check` for Wren (Charisma + Persuasion, difficulty 2), which passes; `engine.set_value` of Marcus's `attitude` to `"1"`; narration.
  2. By Ash, `"I stay in the shadows by the bins and let my senses open, watching Marcus."`: `action.sense` for Ash; `engine.whisper` to `character.marcus`, which is rejected; `engine.whisper` to Ash with `"Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him."`; narration.
  3. By Wren, `"I ask Marcus, quietly, who he is really waiting for tonight."`: `action.spot` for Wren; `action.learn` of `fact.marcus_debt` for Wren; `engine.whisper` to Wren with `"A man in a long coat across the street has been watching you since you arrived."`; narration with `stop = "max_tokens"`, which gives the notice `cut_short`. What Wren learns is only recorded here: no line tells her player the debt, since narration is heard by both players and BRIEF-S4-07 forbids the debt's words in every line.
  4. By Ash, `"I step out of the shadows and tell Wren, loudly, that we are leaving."`: `action.contest` with Ash pressing and Wren resisting, which marks Willpower damage on the loser; narration.

  `results` checks every call's result, the rejected whisper's reason included; `notices` checks turn 3, listing the notice's text, not its kind (`notices = ["The Storyteller's reply was cut short."]`); `[expect]` checks Marcus's `attitude`, Wren's `knows`, and the loser's Willpower. Narration names no secret: no clan, no allegiance, no fact's text, no whisper's text.
- `scenes/tests/coterie_resume.toml`: `seed = 1` and no die rolled, three turns: by Wren, narration; by Ash, `engine.whisper` to Ash with `"Something moves on the roof across the alley."`, then narration; then, with `resume = true`, by Wren, `engine.set_value` of Marcus's `attitude` to `"-1"`, then narration. `[expect]` checks the attitude. It passes under `engine test`, so named turns and a whisper made before the stop survive a save and a resume.
- `README.md`: what the coterie is, that its `rules/` is a copy of the sample's to be kept identical (change the sample's and copy it over), what each test case shows, and how to validate, test and play it: `./build/engine test examples/v5_coterie`, and `./build/engine-client ./build/engine examples/v5_coterie --save <directory>` for two players at one terminal, each line beginning `wren:` or `ash:`.

### 4. The expected files

Regenerate `tests/acceptance/expected_test_output.txt` from `engine test examples/v5_sample` (nine `PASS` lines and `9 tests: 9 passed, 0 failed`), and the last line of `tests/acceptance/expected_client_gate_guard.txt` (`State digest: <the digest engine test now prints for gate_guard.toml>`); no other line of that file changes. In `tests/acceptance/serve_digests_match.cmake`, change `set(expected_played 7)` to `set(expected_played 8)` and the "7 test cases" of its opening comment to "8 test cases", and nothing else.

## Tests

The test cases above are the tests. No CTest test is added or removed. Check by hand, and confirm in your report:

1. `engine validate` passes on both experiences, and `engine test` passes every test case of both.
2. `engine serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml`, sent the test case's line as a `turn`, bears out the design's first example: its `state` leaves out Marcus's `attitude`, `allegiance`, `clan` and `knows`, and every fact; it holds the player's own `clan` and `knows`; and the `engine.set_value` that changes the attitude sends the player nothing.
3. The same for `secrets.toml`, its two lines sent in order: `action.sense` for the player is sent; `action.spot` and `action.learn` are not; the change to her `knows` is; the change to Marcus's `attitude` is not.
4. `engine serve examples/v5_coterie --scripted examples/v5_coterie/scenes/tests/coterie.toml`, sent the four lines, each naming its player, ends on the digest `engine test` prints for `coterie.toml`, and shows: each player's `state` with their own `clan` and `knows` and not the other's (no line for Wren holds `Nosferatu`, and none for Ash `Toreador`), no `attitude`, `allegiance`, Marcus's `clan` or `knows`, and no fact; `turn_start`, every `text`, the notice and every `turn_end` to both, in the order Wren, Ash; `action.check` and `action.contest` to both; `action.sense` to Ash only; `action.spot` and `action.learn` to no one; the change to Wren's `knows` to Wren only; the Willpower change to both; the change to Marcus's `attitude` to no one; each whisper once, to its player; and the rejected whisper nowhere.

## Files you may create or change

Everything under `examples/` (`examples/v5_sample/` and the new `examples/v5_coterie/`), except `examples/v5_sample/scenes/elysium_gate.toml`; `tests/acceptance/expected_test_output.txt` and `tests/acceptance/expected_client_gate_guard.txt`; and, in `tests/acceptance/serve_digests_match.cmake`, the count of test cases played and the same number in its opening comment. Nothing else: no engine code, no other file in `tests/`, not `client/`, not `README.md` at the top level (BRIEF-S4-07), and not `tests/acceptance/LIVE_CHECK.md` (BRIEF-S4-07).

## Commands that prove the work is done

On each platform, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
./build/engine validate examples/v5_sample
./build/engine validate examples/v5_coterie
./build/engine test examples/v5_sample
./build/engine test examples/v5_coterie
ctest --test-dir build --output-on-failure
```

Both `validate` runs print `no problems`. `engine test examples/v5_sample` prints exactly the new `tests/acceptance/expected_test_output.txt`: nine `PASS` lines, every digest new, and `9 tests: 9 passed, 0 failed`. `engine test examples/v5_coterie` prints two `PASS` lines and `2 tests: 2 passed, 0 failed`. The full `ctest` run prints a line that starts `100% tests passed`, with the same number of tests as before your change: in particular `sample_tests_pass`, `client_plays_gate_guard`, `serve_digests_match` (which now plays `secrets.toml` too), `serve_within_budget` and `broken_reference_reported` pass. If any test outside the files you own fails, stop and report which and why, rather than change it.

## Out of scope

- Any engine change, and any test outside `examples/` but the two expected files and the one count. If the data cannot say something this brief asks for, stop and report it.
- The acceptance tests that play the coterie, the check that its rules stay a copy, `LIVE_CHECK.md` and the top-level README (BRIEF-S4-07).
- A third player, a pact shared by two of three characters, an order of play in a conflict, and Hunger kept private: the design describes them, and none is in this stage's examples.
- Making the sample a group experience: it stays solo, so `play` and the earlier live checks still run on it.

## What to report back

1. The list of files you created or changed (all must be inside the paths this brief owns).
2. The full output of each command in "Commands that prove the work is done", and which platform(s) you ran them on.
3. The text of `rules/schema/character.toml`, `rules/schema/fact.toml` and the three new actions' files, and both experiences' `experience.toml`.
4. The output of each `engine serve` run under "Tests", and your confirmation of each point listed there.
5. Anything in a file you do not own that was wrong or missing, with the change you propose. Do not make the change yourself.
6. Every choice you had to make that this brief did not settle, one line each, so it can be reviewed.
7. Anything in this brief you could not do, and why.
