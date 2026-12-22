Revision: 1

# BRIEF-S7-15: The V5 starter: the full character sheet, and four pieces of wording

## Goal

Give `examples/v5_starter` the whole V5 character sheet: nine attributes, twenty-seven skills, Touchstones and Convictions, with Health and Willpower built on the traits V5 gives them. Add a ruling on breaches of the Masquerade. Let a character made on the old, smaller sheet gain the rest once their save has been carried over. And mend the wording that misled the Storyteller in the live test.

## Where this brief sits

Phase 3 of stage seven. It starts once BRIEF-S7-11 (`mythosline carry`) is merged, and runs in parallel with BRIEF-S7-12, S7-13 and S7-14. It changes data files, Lua scripts and tests, and no engine code: if something here cannot be done in the starter's files, stop and report it.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact), held in the **store** as named **values**. An authored entity is one file, and its **ID** comes from its path: the **kind** is the directory's name with one trailing `s` removed, then a dot, then the file's name, so `characters/marcus.toml` is `character.marcus` and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores, starting with a letter.
- **Schema:** the declaration of which values each kind of entity has, with their kinds (integer, boolean, text, reference to another entity, or list) and allowed ranges, one file per kind in `rules/schema/<kind>.toml`. Each value also has an **audience**: `everyone`, `owner` (the player whose player character holds it) or `storyteller` (no player).
- **Operation:** the only way state changes: set a value, adjust an integer, add to a list, remove from a list, or create an entity. The store checks each against the schema and refuses any that does not fit; each accepted one is appended to the **operation log**.
- **Save:** a directory holding a header, a **snapshot** of the whole store as JSON, and the operation log, `log.jsonl`, one line of JSON per record. Loading reads the snapshot and replays the log lines written after it.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **Test case:** a TOML file in a `tests/` directory of an experience, holding the players' lines, the model's canned replies (text and tool calls), a seed or a list of dice, and the values expected at the end (`[expect]`). `mythosline test` runs every test case with no network and prints `PASS <file> (state <digest>)`, where the **state digest** is a 16-digit fingerprint of every value in the store. `mythosline serve --scripted` plays a test case through the API.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Card:** one entity written out by the engine from the store for the model; the **index** is one line for each entity whose card is not in the call; `engine.look` returns cards (BRIEF-S6-06, design section 14).
- **Session zero:** a scene in which the Storyteller and the player build the world and the player's character before play begins (design section 16).
- **Rouse Check:** in V5, one ten-sided die rolled when a vampire wakes or uses the blood: on a 5 or less, their Hunger rises by one.
- **Carry over:** to write a new save from an old one, so that a chronicle goes on after its experience's files or the save format have changed (the command `mythosline carry`, BRIEF-S7-11).
- **Trait:** an attribute (an inborn capacity) or a skill (something learned). In the starter each trait is an entity, and each character holds a rating for it under the trait's ID.
- **Touchstones and Convictions:** the living people who keep a vampire human, and the principles the vampire holds to.
- **The Masquerade:** the secrecy vampires live under. Showing mortals that vampires exist breaches it.
- **The live test:** the chronicle the owner played on the starter in December 2026, whose problems this stage mends.

The requirements every part must respect (quoted from the approved design, section 1):

> - **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
> - **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
> - **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
> - **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
> - **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
> - **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
> - **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

### Stage seven (design section 2, quoted)

> Rests on: D-066, D-067, D-069, D-074, D-092, D-097, D-105, D-108 to D-114, D-116, D-117 and D-120 to D-123.
>
> What the first release needs, and nothing more (D-109). Three things decide what that is. The first is a live test: on 19 and 20 December 2026 the user played the V5 starter against the real model for 33 turns, and found 17 problems (D-108). The second is the desktop app, a separate part of this project with its own log and design in `app/`, which is built after this stage and needs eight things from the engine (D-113). The third is that other people will install the result (D-066). The stage changes the save format once, to format 4. It leaves the protocol at version 3, since everything it sends is added beside what is there (section 15).
>
> **What is built, by phase**
>
> | Phase | What is built | Sections |
> |---|---|---|
> | 1. The name, and the public repository | The rename of the programs, the build and the documents, built first and alone (D-067, D-117); the MIT licence, the V5 examples' notices and a new front page (D-120; D-123, items 11 and 16); the automated checks run once for each change (item 9); then the new public repository (D-122) | 3, 20 |
> | 2. The engine | Save format 4: each action, the tokens by kind and the files' starting values are kept (D-092, D-113; D-123, item 3), and a value may refer to an action (D-105). One program per save (item 2). `carry` (D-092). A turn the model never answered is put back, and `retry` (D-110). The narration check and the brief mended (D-111; item 4). The token ceiling counts one session (D-112). Claude Opus 5.6 as the default (D-097). `chronicle`, `describe` and `check-key`, and a fixed word for each reason a session cannot start (D-113). The front-end API's additions, in the engine, the client and the relay (item 8). Dice in `play` (item 1). Room in the large test (item 6), and tests for the ways a streamed call can fail (D-116) | 7 to 17, 19 |
> | 3. The starter | The full V5 character sheet, Touchstones and Convictions, a ruling on breaches of the Masquerade, and clearer wording (D-114; D-123, item 5) | 16 |
> | 4. The release | The script that builds and proves an archive, `cmake --install`, `--version` and the release job (D-066; item 10); the live check's instructions corrected (item 7); every check that is still done by hand (D-116); then version 0.7.0 (item 12) | 20 |
>
> Phases run in order, with one exception. Making the repository public waits for the user, who must first confirm that Paradox's Dark Pack agreement covers the V5 examples (section 20) and then give their word (D-122). Phase 2 does not wait for that: until the repository is public, its pull requests are proven by hand on Linux, as they have been since pull request 53 (D-121). Within a phase, briefs that touch different files can run in parallel.
>
> **Done when**
>
> - (phase 1) the three programs build, run and pass every test under their new names on both target platforms, and nothing else about them has changed; and, once the user has given their word, the public repository holds the whole history with neither the user's email addresses nor their full name in any commit, shown by a search of every commit, and its automated checks pass on both platforms, once for each change;
> - (phase 2) scripted tests, with no network and on both target platforms, show:
>   - a format-3 save and a format-4 save each carried over to changed files: values changed in play kept, untouched values taking the new files' value, a value changed in both kept and reported, a value that no longer fits left out and reported, nothing written when something needed is missing, and the old save the same byte for byte;
>   - a reference to an action loading from a save, and one that names no action refused, in a save and in `engine.create`;
>   - a second program refused, with its reason, while a first has the save open, and the save free again once the first has been killed;
>   - a player's turn, an opening and a closing each put back when a call fails, in the thinker's part and in the narrator's, with the state digest and the dice as they were before the turn; and each played again with the same dice, by the same run and by a later one;
>   - the result of an action that no player sees absent from the brief; bold marks, and a name that earlier narration used, raising no flag; and a planted leak still flagged;
>   - a session stopped by its ceiling, the closing turn of that session still played, and the next session opening with its count at nothing;
>   - `chronicle` giving each player only what they may see and the Storyteller's view everything, and changing nothing in the save, while another program plays it; `describe`; and each reason a session cannot start;
>   - a streamed call that breaks off, one that falls silent, one that ends in an error event, and none of them tried again once text has arrived;
> - (phase 3) `validate --strict` passes on the starter with no warning, and its tests pass. A scripted session zero fills the full sheet. A save made on stage six's starter is carried over to the new one, keeps its character, and has its new traits rated in play;
> - (phase 4) both archives pass the script that proves them (section 20), and then everything D-116 lists has passed on the release itself, by hand: the Windows archive unpacked on a machine with no developer tools; the live test's chronicle carried over, and a session of about ten turns on Claude Opus 5.6 played and closed; `LIVE_CHECK.md` parts 1 to 5, and step 8 of part 6; `RELAY_CHECK.md` on Windows, in Edge and one other browser; and the hardware budget of section 3 held on a real machine with one virtual CPU and 512 MB of memory;
> - every earlier test still passes on both target platforms, changed only where the new names, format 4, the API's additions or the starter's new data change what it reads.
>
> **Not in stage seven:** the desktop app itself, and the relay's channel for it (D-118); the relay's page showing a player the story from before they joined; search by meaning (D-087); writing entities made in play into an experience's files (D-089); a ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); replaying corrected turns as an evaluation (D-096); a small model that reads each brief (D-119); V5's Disciplines and Predator Types in the starter beyond what it has (D-114); a limit on what a whole chronicle spends (D-112); cancelling a turn; raising the ceiling of a running session; rewriting any turn but the latest; signed releases, an installer, a native package and macOS (D-066); and models from another provider, or run locally, for any role (R-2).

### Platforms and toolchain (design section 3, quoted)

> Rests on: R-7, D-022, D-059, D-027, D-061, D-116, D-121, D-123.
>
> The engine is written in C++20 and built with CMake. It targets two platforms:
>
> - **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds. From stage five every Windows program (the engine, the client and the relay) declares UTF-8 as its **active code page** (the character encoding Windows uses for text passed to a program as plain bytes, such as its command line) in an application manifest built into it with MSYS2's resource compiler, `windres` (D-027). Stage five's build confirmed that each program carries exactly one manifest: the linker keeps the engine's own and drops MSYS2's default one (BRIEF-S5-04). So a path in any script, Greek or Japanese as much as French, can be named on the command line. This needs Windows 10 version 1903 (May 2019 Update) or later; on an earlier Windows the declaration is ignored and such names work only within the machine's own code page, as before. The relay needs Windows 10 or later in any case (D-061).
> - **Linux**, with GCC 11 or later, or Clang 15 or later. This is where a cheap server runs. Clang 14 is not promised: it builds the engine only against an older C++ standard library, such as libstdc++ 11, and fails inside the headers of libstdc++ 13, the version Ubuntu 24.04 installs by default. (libstdc++ is GCC's standard library, which Clang also uses on Linux.)
>
> macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.
>
> "Lightweight" is defined by a budget that tests can measure:
>
> | Measure | Limit |
> |---|---|
> | Machine | 1 virtual CPU, 512 MB of RAM |
> | Engine resident memory, one session loaded | under 100 MB |
> | Engine time per turn, not counting the model call | under 50 ms |
> | Relay resident memory, eight players joined (from stage five) | under 50 MB |
>
> The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6). From stage six the chronicle-scale test (section 12) holds the engine to this budget with about 1,000 entities in play, cards and index included; a turn's two model calls, the thinker's and the narrator's, are outside it, as every model call is. Before the first release the budget is also measured on a real machine of this size (D-116); until then it has been measured only on larger ones.
>
> **Where the checks run, from stage seven** (D-121; D-123, item 9). GitHub's standard machines build the engine and run every test on both target platforms, once for each change: on every pull request, and on every change to `main`. They are free for a public repository. Until the repository is public (section 20), GitHub does not run them, and each pull request is proven by hand on Linux and says so.

### Third-party code (design section 4, quoted)

> Rests on: R-7, D-016, D-020, D-017, D-018, D-061, D-066, D-070, D-116, D-120, D-123.
>
> Every dependency is its own logged decision. So far:
>
> | Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
> |---|---|---|---|
> | toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
> | Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
> | nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
> | libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; no test needs it but those of the backend's own failures (from stage seven, section 12) |
> | cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests and, from stage seven, by the test that stands in for the provider (section 12), built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proved it on the Windows checks, building and streaming under MSYS2 UCRT64 before any other relay brief started (D-061, D-070, BRIEF-S5-02) |
>
> The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. Stage six adds no dependency: cards, the index, the look-up and the narration check are the engine's own code, and search by meaning, which would need one, is deferred (D-087).
>
> Stage seven adds none either. The Windows release carries libcurl's library files and the files they load, each with its licence (D-066, section 20). On Windows the engine is to use the MSYS2 build of libcurl that relies on Windows' own security library (the package `curl-winssl`), if the first packaging brief shows that it finds Windows' certificates and streams correctly; it is the same library under the same licence, and only the package differs. If it does not, the build used today stays (D-123, item 10). The engine's own files are under the MIT licence (D-120, section 20).

Do not add any library, a unit-test framework included.

### Repository layout, and who owns what in stage seven

The repository is as stage six left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the Anthropic backend and the scripted backend), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop and what the model is sent), `src/cli` (the engine's program), `client/`, `relay/`, the examples `examples/v5_sample` (one player), `examples/v5_coterie` (two players) and `examples/v5_starter` (a blank chronicle), `tests/<part>/` for each part's tests, and `tests/acceptance`. Public headers are in `include/engine/`. Each part builds one static library from `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, labelled with the part's name. `app/` holds the design of a desktop app that is built later, and no code.

| Brief | What it builds | Files it owns |
|---|---|---|
| S7-01 | the rename | every file that names a program or the project, except `DESIGN.md`, `DECISIONS.md`, `Briefs/`, `app/`, `docs/` and `third_party/` |
| S7-02 | the licence, the notices, the front page, and checks once for each change | `LICENSE`, `README.md`, `examples/NOTICE.md`, `examples/dark-pack-logo.png`, `.github/workflows/build.yml`; and, for one notice line each, `examples/*/experience.toml` and `examples/*/README.md` |
| S7-03 | the public repository | no file of this repository: it works on a copy |
| S7-04 | save format 4 and the lock | `include/engine/save.hpp`, `src/save/**`, `tests/save/**`, and a few named tests |
| S7-05 | the model layer | `include/engine/model.hpp`, `scripted_backend.hpp` and `anthropic_backend.hpp`, `src/model/**`, `tests/model/**`, and the default model's name in `src/cli/` and `tests/cli/` |
| S7-06 | references to actions | `include/engine/schema.hpp` and `store.hpp`, `src/store/**`, `src/game/**`, `src/session/**`, and their tests |
| S7-07 | the narrator's brief and the narration check | `src/session/**`, `tests/session/**` |
| S7-08 | what a turn leaves in the save, and the ceiling | `include/engine/session.hpp`, one word in `include/engine/save.hpp`, `src/session/**`, `src/cli/**`, and their tests |
| S7-09 | a turn put back, and played again | `include/engine/session.hpp` and `save.hpp`, `src/session/**`, `src/save/**`, `src/cli/**`, and their tests |
| S7-10 | the front-end API's additions, and `play` | `src/cli/**`, `tests/cli/**`, `tests/acceptance/player_lines.cpp` and `tests/acceptance/expected_coterie_served.jsonl` |
| S7-11 | `carry` | `include/engine/carry.hpp`, `src/carry/**`, `tests/carry/**`, `src/cli/**`, `tests/cli/**`, and two lines of the top `CMakeLists.txt` |
| S7-12 | `chronicle`, `describe` and `check-key` | `include/engine/session.hpp`, `src/session/**`, `src/cli/**`, and their tests |
| S7-13 | the client | `client/**` |
| S7-14 | the relay | `relay/**` and `tests/acceptance/RELAY_CHECK.md` |
| S7-15 | the starter's full sheet | `examples/v5_starter/**`, and under `tests/acceptance/` the starter's files, `chronicle_scale.cpp` and `CMakeLists.txt`; and `tests/carry/**` |
| S7-16 | the archives and the release job | `packaging/**`, every `CMakeLists.txt` and `cmake/**`, `.github/workflows/**`, and for `--version` the three programs' command lines; release parts of `README.md` |
| S7-17 | the checks by hand, and the installing part of the README | `tests/acceptance/LIVE_CHECK.md`, `tests/acceptance/RELAY_CHECK.md`, `tests/acceptance/SMALL_SERVER_CHECK.md`, `tests/acceptance/RELEASE_CHECK.md`, `README.md` |

Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything. `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `app/` are changed by no brief. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. Files pass from one brief to a later one only once the earlier brief is merged. A brief that names a function, a type or a message that an earlier brief adds may rely on it exactly as that brief describes it; if what you find on `main` differs, follow `main` and say so in your report.

Briefs of stages one to six stay in `Briefs/` as they were built. They call the programs `engine`, `engine-client` and `engine-relay`.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | 01 the rename | at once, and alone: it touches nearly every file |
| 1 | 02 the licence, the notices and the front page | once 01 is merged |
| 1 | 03 the public repository | once 02 is merged, and the owner has confirmed the notice and given their word; nothing else waits for it |
| 2 | 04 save format 4; 05 the model layer | once 01 is merged; these two run in parallel, and with 02 |
| 2 | 06 references to actions | once 04 and 05 are merged |
| 2 | 07, then 08, then 09, then 10 | each once the one before is merged |
| 2 | 11, then 12 | once 10 is merged, in that order |
| 2 | 13 the client; 14 the relay | once 10 is merged; these run in parallel with each other and with 11 and 12 |
| 3 | 15 the starter | once 11 is merged; it runs in parallel with 12, 13 and 14 |
| 4 | 16 the archives; 17 the checks by hand | once phases 2 and 3 are merged; 16 first, then 17 |

Briefs that run at the same time own disjoint files, so their work can be merged in any order. Each brief is one branch and one pull request; the project's owner merges it.

### Rules for all code

- C++20, no compiler extensions. Use fixed-width integer types (`std::int64_t`, `std::uint64_t`) wherever size matters: `long` is 32 bits on Windows and 64 bits on Linux.
- Engine code never reads the clock, the environment or any random source, except where a brief says so explicitly (the command-line program and the Anthropic backend). This is what makes runs repeatable. Engine code starts no thread and no process.
- Open every file in binary mode, write `\n` line endings, and accept `\r\n` when reading. Print paths relative to the experience root with `/` separators.
- Iterate maps and directories in a defined order (sorted by byte value), never in hash order. Wherever players are listed or messages are copied to several players, use the order of the experience's `players` list.
- Errors in an experience are reported as `Problem` values (file, line, column, message), never by crashing. A refused operation or tool call is a reason in plain words, never an exception that ends the session.
- Add a new member at the end of an existing struct or enum, and a new parameter at the end of a function with a default, so that existing code keeps compiling.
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

To build without libcurl, add `-DENGINE_ANTHROPIC=OFF` to the first `cmake` line. To run only one part's tests, add `-L <label>` to `ctest`. A passing run prints a line that starts `100% tests passed`. When stage six was complete (`main` at ac73aec) there were 285 tests in a normal build on Linux, 286 in one without libcurl, and 286 in a normal build on Windows. Count the tests on `main` when you start: each brief says how many it adds.

GitHub has refused to run this repository's checks since 15 December 2026, over a payment on the owner's account. Until the public repository exists (BRIEF-S7-03), nobody but you proves your work: run the full suite on Linux in both builds, say in the pull request that Windows was not run, and list anything in your change that behaves differently there. If the checks do run on your pull request, they must pass.

Make slow work finish sooner by running independent parts side by side (the two builds in two directories, `ctest -j`), but run every check this brief names, and never more jobs than the machine has cores.

No test may reach the network beyond the local machine or need an API key. Nothing you do in this brief calls the Anthropic API or spends anything: the live checks in `tests/acceptance/LIVE_CHECK.md` are run by hand by the project's owner, not by you.

## The design you are building

From design section 16, "Players, turns and sessions":

> **The starter's sheet, from stage seven** (D-114; D-123, item 5). The live test found the starter's three attributes and three skills too few: a singer had no Performance. The starter gains V5's nine attributes and its full list of skills, and Health and Willpower take their size from the traits V5 gives them. It gains Touchstones (the living people who keep a vampire human) and Convictions (the principles they hold to) as values that the Storyteller sees and writes at session zero, and a ruling on what a breach of the Masquerade, the secrecy vampires live under, brings about. Disciplines stay as they are, and Predator Types are left out. A character made on the smaller sheet is not made again: once their save has been carried over, the character-creation action can rate, once, the traits the new sheet has added. Four pieces of wording change. Dawn ends the night in the story, and only a closing ends the session. The count of nights is labelled as nights played. The Storyteller sets the story's date at each opening. And a promise can be marked as broken. All of this is in the starter's files, and the engine changes for none of it.
>
> **Session zero, from stage six** (D-086). An experience may open on a **session zero**: a scene in which the Storyteller and the player build the world and the player's character before play begins, as many tables do. The engine needs nothing for it beyond entities made in play (section 8): the people, places and facts the session zero settles are made with `engine.create`, and the player's character is filled in by a pack action for character creation, whose script checks what is spent. Play then continues on the same save, in the world it made. `examples/v5_starter` is such an experience: a blank V5 starter whose first scene is a session zero (section 2, phase 5). Its rules start from the sample's ruleset and add the character-creation action, the chronicle entity that holds the current scene and the night, and kinds for promises in the words spoken, clocks (Storyteller-only for secret ones), rumours, rulings and session records (D-091, item 6). Its Storyteller text holds the running practices and the test of a good beat (section 10), and its characters carry wants and needs (the user's second principle), seen by the Storyteller only and first written at session zero (D-091, item 17). The world it makes lives in the save, not the files, so before stage seven a chronicle played on it stopped at the first change to its files; from stage seven it is carried over (section 9, D-092).

From design section 7, "Experience layout and references":

> **IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.
>
> **References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.
>
> **Prose rulings are entities** (from stage six, D-091, item 7). A ruling is an entity of a kind the ruleset declares. Rulings on the system as written sit in `rules/`, rulings on this chronicle's world in `setting/`, and the table's house rules in `table/`, a top-level directory with its own owner, as any top-level entry can have since stage five. Each kind of entity lives in one directory, so a ruleset that keeps rulings in more than one of these places declares a kind for each: the V5 starter has `ruling` in `rules/rulings/` and `house_rule` in `table/house_rules/` (D-103). A ruling names by ID the actions and entities it rules on. From stage seven it names an action by a reference, as it names anything else, and `validate`, a loading save and `engine.create` each check that the action exists (D-105); the V5 starter's rulings do so. Until then it gave an action's ID as a text, such as `"action.check"`, which nothing checked, since a save holds no actions and a reference to one would have stopped the save from loading (D-104). It reaches the Storyteller as a card when the current scene cites it, and by look-up otherwise (section 14). A ruling made in play is an entity made in play, with a value giving its level (the system, the table or the chronicle); it lives in the save and binds like any other fact made in play.

From design section 8, "Game state":

> Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML. From stage four each declared value also has an **audience**, which says who may see it (section 17); the store itself is unchanged. From stage seven a reference may also name an action that the ruleset declares (D-105), such as the action a ruling is about; an action holds no values and is never in the store, so the engine checks such a reference against the experience's actions.
>
> **What a schema file says about its kind, from stage six.** A schema file's top level may hold, besides `audience` (section 17), these keys, each naming the experience's own values; and a value's declaration may hold three new keys.
>
> | Key | Where | Meaning |
> |---|---|---|
> | `creatable = true` | top level | the Storyteller may make entities of this kind with `engine.create` (D-075) |
> | `index = "<value>"`, or `index = false` | top level | the text value that gives each entity's line in the index, or no index line at all, so its entities are reached by look-up only (D-077; D-091, item 2). Without the key, the line is the ID alone |
> | `pronoun = "<value>"`, `voice = "<value>"` | top level | the values the engine writes first on a card and in the brief's "Present" line (D-091, item 17) |
> | `fade = "<value>"` | top level | a boolean value that, once true, takes the entity out of the index (D-091, item 15) |
> | `seen_through = "<value>"` | top level | the name of a list value on player characters; a player whose character's list names an entity of this kind also sees its Storyteller-only values (D-080, section 17) |
> | `alias = true` | a text value, or a list of texts | the look-up also matches its words (D-091, item 3) |
> | `max_length`, `max_items` | a text value; a list | the size limits above |

From design section 6, "Scripting":

> **Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.
>
> - A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
> - A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.
>
> - A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.

From design section 9, "Saving and loading":

> **Carrying a save over, from stage seven** (D-092). The content hash still refuses a save once any file of its experience changes (D-007), so that a stray edit never changes a chronicle by itself. To go on with the changed files, the user runs `mythosline carry` (section 13). It reads the old save and the experience as it now stands, and writes a new save in a directory of its own. The old save is only read, and stays as a way back. The same command is the way from an older save format to the newest, whether or not a file has changed.
>
> The new save is made up like this:
>
> - a value that nothing in play ever changed takes what the files now say;
> - a value changed in play keeps what play made of it, a list counting as one value. If the files' own starting value has changed too, the report says so;
> - an entity made in play is kept, and a value that its kind has gained since takes its schema default;
> - the story goes on as it was: every turn, whisper, correction and flag, the summary, the position of the dice, the tokens used, and whether a session is open.

From design section 17, "Visibility and secrets":

> `audience = "storyteller"` says who may see a value; `storyteller = true` says that the Storyteller may set it directly (section 10). The two are independent.

From design section 14, "Context and cost":

> **Cards** (D-077; D-091, items 4 and 17). A **card** is one entity written out by the engine from the store: its ID, then the pronoun and voice its kind's schema names (section 8), then every other value, with the values that only the Storyteller sees gathered at the end under one heading, "Storyteller only", rather than marked line by line (D-082). A value seen only by its owner is marked with whose it is, as in stage four (section 17). A card also lists the IDs of the entities that cite it, such as the promises that name a person, so that they are one look-up away. Cards are written from the store each time, so they are always exact; the model never writes one.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **Attributes** (`rules/attributes/`): `strength`, `dexterity`, `stamina`, `charisma`, `manipulation`, `composure`, `intelligence`, `wits`, `resolve`.
2. **Skills** (`rules/skills/`): `athletics`, `brawl`, `craft`, `drive`, `firearms`, `larceny`, `melee`, `stealth`, `survival`; `animal_ken`, `etiquette`, `insight`, `intimidation`, `leadership`, `performance`, `persuasion`, `streetwise`, `subterfuge`; `academics`, `awareness`, `finance`, `investigation`, `medicine`, `occult`, `politics`, `science`, `technology`. Each file has a label and a description of one sentence, **in your own words**. Do not copy or closely follow any rulebook's text, here or anywhere else in this brief.
3. **How a new character is rated.** Attributes: one at 4, three at 3, four at 2, one at 1. Skills, one of three spreads, and every other skill at 0:

   | Spread | At 4 | At 3 | At 2 | At 1 |
   |---|---|---|---|---|
   | broad | none | 1 | 8 | 10 |
   | balanced | none | 3 | 5 | 7 |
   | specialist | 1 | 3 | 3 | 3 |

   Health is Stamina + 3 and Willpower is Composure + Resolve. Hunger starts at 1, with no damage. Skill specialities, Disciplines, Predator Types, Humanity, Blood Potency and advantages are left out.
4. **`action.create_character` takes** the texts `name`, `concept`, `clan`, `pronoun` and `voice`, as today; then `attribute_4` (a reference), `attributes_3` (a list of references), `attribute_1` (a reference), and `skills_4`, `skills_3`, `skills_2` and `skills_1` (lists of references, which may be empty). The four attributes it is not given are rated 2, and the skills it is not given 0. It returns `name`, `health` and `willpower`.
5. **It refuses,** with a message that names what is wrong and nothing changed: a blank name, concept, clan or pronoun; an ID that is not an attribute, or not a skill, in the place where one belongs; a trait named twice; attributes that are not one, three and one; and skills that fit none of the three spreads, with the counts it was given and the three spreads.
6. **A character made on the smaller sheet.** The kind `character` gains `full_sheet`, a boolean that is false by default and that the action sets. When `created` is true and `full_sheet` false, the action may be called once more, with the same arguments:
   - the five texts are left as they stand, whatever is passed, blank included;
   - the six traits of the smaller sheet, `charisma`, `wits`, `resolve`, `awareness`, `intimidation` and `persuasion`, keep their ratings: the call is refused if it would rate one of them differently, naming the trait and its rating. A character made with the old spreads (3, 2 and 1; 2, 1 and 0) fits the new ones;
   - Health and Willpower take their new sizes. Damage stays; if a tracker is now too small for it, superficial damage gives way first, then aggravated, until it fits;
   - Hunger, and everything else, is left alone.

   When both are true it refuses, as a second making is refused today.
7. **Touchstones and Convictions** are values of `character`: `touchstones`, a list of references to persons, and `convictions`, a list of texts of at most 120 characters, each a list of at most three, empty by default. The Storyteller may set both (`storyteller = true`), and the character's own player sees them (`audience = "owner"`), as with the clan. A Touchstone is made as a `person`. The starter tracks no Humanity, so nothing in the rules reads either list: they are there for the Storyteller to put under pressure.
8. **The ruling,** `rules/rulings/masquerade_breach.toml`, of level `system`, with `applies_to = ["action.check", "action.feed"]`:

   > Anything that shows mortals that vampires exist breaches the Masquerade: a witness, a recording, a body nobody can explain. Say at once who now knows. Make a clock for how far it spreads, or a secret_clock if the character cannot know. Covering it up takes work and a check. Until it is covered up, the city's vampires hold whoever caused it to account; when the clock fills, they act.

   It is within the kind's 400 characters. The session-zero scene cites it beside the other two, and the Storyteller's text names it, as it does `ruling.messy_critical`.
9. **`applies_to` holds references.** In the kinds `ruling` and `house_rule` its items become `reference`, with the same IDs; the comments that say why they were texts go.
10. **Dawn.** The Storyteller's text says: dawn ends the night in the story, not the session; only the player closes the session; when the clock reaches dawn, ask whether they want to stop there; and if they would rather play on, call `action.dawn` and then `action.wake`, and open the next night. The descriptions of `action.pass_time`, `action.dawn` and `action.wake` say the same as far as each is concerned.
11. **The count of nights.** The status line `Night` becomes `Nights played`. The value keeps its name, `night`, so that saves carry over.
12. **The date.** The Storyteller's text says to set `chronicle.main`'s `date` at every opening, to the night that session begins on in the story, and never to take the count of nights for a date.
13. **A broken promise.** The kind `promise` gains `broken`, a boolean, false by default, which the Storyteller may set. Its text says to mark a promise kept or broken when that happens, and still to ask the player before a beat breaks one.
14. **What the Storyteller is told about the sheet:** that a check's pool is usually one attribute and one skill, any of those on the character's card, with one physical, one social and one mental example; at session zero, to ask for the Touchstones and Convictions, one to three of each, before the ratings; to offer the three spreads by what they mean and to help a player who would rather describe the character than choose numbers; and, when the character is made but `full_sheet` is false, to ask at the next opening for the rest of the ratings and to call the action once more.

## What is there now

- `rules/attributes/` has `charisma`, `wits` and `resolve`; `rules/skills/` has `awareness`, `intimidation` and `persuasion`; and `rules/schema/character.toml` has a value for each, with no default, so that `characters/player.toml` gives every rating (1 for an attribute and 0 for a skill until the character is made). Keep that form.
- `rules/actions/create_character.toml` has one parameter for each of the six traits, and `create_character.lua` checks the spreads, takes Health as 3 + Wits and Willpower as Charisma + Resolve, and says why in its first comment.
- `experience.toml` holds the Storyteller's text in `storyteller`, the status lines in `[[status]]` and the session's actions in `[session]`.
- `lint.toml` asks every ruling and house rule for `applies_to`.
- The test cases in `rules/tests/` and `scenes/tests/` make a character with the old arguments, most of them in their second turn, and `rules/tests/creation.toml` tests each refusal, with the script's line numbers in the messages.
- `tests/acceptance/`: `starter_validates_strict`, `starter_tests_pass` (against `expected_starter_test_output.txt`), `starter_served`, and `acceptance_chronicle_scale` with `chronicle_scale_within_budget`. `chronicle_scale.cpp` writes 1,000 more entities into a copy of the starter, rulings with `applies_to` among them, and a chronicle of 204 turns whose character is made with the old arguments.
- `tests/carry/saves/starter_stage_six` is a save of the starter as stage six left it, and `carry_format_three` carries it over to the starter as it now is and plays a turn on it. It expects the ruling's `applies_to` to have stayed as texts.

## Interfaces you must honour

The engine, its messages and its file formats stay as they are. IDs that exist keep their names, and so do all the values of the starter's kinds, since a value whose name is gone is left out of a carried save. A chronicle played on the starter before this change must carry over with nothing left out.

## What to build

1. The traits, the kind `character`, the player's file and the action (choices 1 to 7).
2. The ruling, and `applies_to` as references (choices 8 and 9).
3. The wording (choices 10 to 14), in `experience.toml` and in the actions' descriptions. Keep the Storyteller's text as short as it can be while saying all this: it is sent with every session. Report its length in words before and after.
4. The starter's `README.md`: the sheet and the spreads, Touchstones and Convictions, the ruling, a carried chronicle (how to run `mythosline carry`, and what the player is then asked), and the list of test cases. Take out what is no longer true, such as Wits standing in for Stamina, and a chronicle stopping at the first change to the starter's files.
5. The test cases, below, and `chronicle_scale.cpp`: the new arguments, and references in the rulings it writes.

## Tests

The starter's own test cases, which `mythosline test examples/v5_starter` runs:

1. `rules/tests/creation.toml` tests each refusal of choice 5, one good character of each spread's shape or at least two of them, and a second making refused.
2. The other test cases make their character with the new arguments. Choose ratings that keep each pool the size it is, so that the dice and their results do not change.
3. A promise marked broken, and `action.dawn` with `action.wake` in the middle of a session, in the test cases that fit them.

And under `tests/`:

4. **`carry_starter_new_sheet`** (label `carry`), a new test. A test case starts from the starter's files, in which no character is made, so the smaller sheet is tested on a carried save. `starter_stage_six` is carried over with nothing left out, and its ruling's texts have become references. In the next turns, with a scripted model, `action.create_character` is refused when it would move an old rating, accepted when it fits, and refused a third time. The new ratings, Health and Willpower stand in the save, with the old six as they were, and everything the chronicle had made is still there. If the save's character has no damage that no longer fits, a second run of the test marks some with `action.damage` first.
5. `carry_format_three` as far as the new starter changes what it expects, and the acceptance tests' expected output. The chronicle-scale test keeps its limits: no figure in it may be raised.

## Files you may create or change

`examples/v5_starter/**`, `tests/carry/**`, and under `tests/acceptance/` the files whose names begin `starter_` or `expected_starter_`, `chronicle_scale.cpp` and `CMakeLists.txt`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
./build/mythosline validate --strict examples/v5_starter; echo "exit $?"
./build/mythosline test examples/v5_starter; echo "exit $?"
ctest --test-dir build -L 'carry|acceptance' --output-on-failure
ctest --test-dir build --output-on-failure
cp -r tests/carry/saves/starter_stage_six /tmp/old
./build/mythosline carry examples/v5_starter --from /tmp/old --to /tmp/new; echo "exit $?"
git diff --stat main -- examples/v5_sample examples/v5_coterie include src client relay
```

`validate` prints no problem and no warning; every test case passes; the full run has one more test than `main` had when you started, whatever other briefs add; `carry` reports nothing as left out; and the last command prints nothing.

## Out of scope

- Any change to the engine, or to the other two examples.
- Disciplines beyond the heightened senses the starter has, Predator Types, skill specialities, Humanity and its stains, Blood Potency, advantages and flaws.
- Characters other than the player's with ratings: a person still rates no traits.
- A paper-like sheet on screen: that is for front-ends, from `mythosline describe`.
- Playing the starter with a real model. That is one of the checks by hand before the release (BRIEF-S7-17), and it spends the owner's money.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on. Say that you did not run Windows if you did not.
3. The Storyteller's text and the ruling as they now stand, and the text's length before and after; and the size in characters of `character.player`'s card and of the action list before and after, since both are sent to the model.
4. Which limits of the chronicle-scale test moved, and by how much: the largest estimate, the peak memory and the slowest turn, before and after.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
