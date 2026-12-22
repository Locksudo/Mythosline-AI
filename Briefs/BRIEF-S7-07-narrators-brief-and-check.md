Revision: 1

# BRIEF-S7-07: What the narrator is shown, and a check that raises fewer false alarms

## Goal

Keep the result of a hidden roll out of the narrator's brief, tell the thinker and the narrator what a brief and a narration must never hold, and mend the two faults that made most of the narration check's false alarms.

## Where this brief sits

Phase 2 of stage seven, after BRIEF-S7-06. It is small, and it goes before BRIEF-S7-08 and BRIEF-S7-09 because all three change `src/session`. It comes from a live test of three nights' play, in which the check raised nine flags, all of them false, and a failed hidden roll showed in the narration.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Entity:** one self-contained piece of content (a trait, a scene, a character, a fact), held in the **store** as named **values**. An authored entity is one file, and its **ID** comes from its path: the **kind** is the directory's name with one trailing `s` removed, then a dot, then the file's name, so `characters/marcus.toml` is `character.marcus` and `setting/facts/prince.toml` is `fact.prince`. Names use lower-case letters, digits and underscores, starting with a letter.
- **Player:** a person playing in a session. **Player character:** a character that `experience.toml`'s `players` list names for a player to play. A player is named everywhere by the ID of their player character.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Thinker, narrator, brief:** each turn the Storyteller plays two parts in two calls. The thinker decides what happens and calls tools; the narrator writes what the players read, from the **brief** the thinker hands it with `engine.narrate`, and from nothing else.
- **Audience:** who may see a value or an action: `everyone`, `owner` (one player) or `storyteller` (no player).
- **Narration check:** after each narration the engine looks for names, numbers and dates in it that only the Storyteller should know (a **possible leak**) or that are written down nowhere (**unrecorded**), and raises a **flag** for each kind it finds. It never holds narration back.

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

From design section 10, "What the engine decides and what the model decides":

> The engine writes the brief's first lines itself, from the store and the turn, so that no model restates what the store already holds exactly: **Scene**, the current scene's ID and the value its schema names as its index line; **Present**, every present entity (section 14), the player characters included, whose kind's schema names a pronoun or a voice, with that pronoun and voice (one with no pronoun is shown with none); **Player**, the player's line, beginning with their character's ID when there are two or more player characters; and **Results**, each action applied in the turn, with its ID and the result its script returned, as JSON, exactly as the `action` message carries it (D-101). From stage seven Results holds only the actions that every player may see (D-111): narration is heard by the whole table, so a roll that is hidden from any player (section 17) stays out of the narrator's sight. The thinker has every result, and decides what of a hidden one shows. The thinker's fields follow under the headings Beat, Spoken, Subtext and Never. `engine.narrate` is handled after every other call in its reply, and once it is accepted the thinker is not called again in that turn. A thinker that ends a reply with no tool call and no brief is asked once more, within the turn's limit of model calls; if it still hands over none, the turn ends with a notice of kind `no_brief` and no narration, and the actions already applied stand (D-029). From stage seven a turn that ends because a call to the model failed is different: it is put back (section 16, D-110). The turn's limit of 8 model calls counts the thinker's calls; the narrator's call, like a summary call, is outside it. Claude Opus 5.5, Claude Opus 5.6 and Claude Fable 5.2 all refuse a request that forces the model to call a particular tool (Anthropic's documentation, checked on 2026-12-14 and, for Claude Opus 5.6, on 2026-12-22), so the engine cannot simply insist on `engine.narrate`.
>
> **The narrator** calls no tools and sees only what the brief gives it (section 14). Its built-in instructions hold the rules the model tests found to work: spoken words in double quotes; interpretation only where Subtext gives it; nothing added that the brief does not give, no loyalty, debt, past, knowledge or want; and the player's character never made to speak, act or feel. From stage seven they also ask for plain text, with no marks for bold or italic type, headings or lists, since narration is plain text to every front-end (section 15; D-123, item 4). The experience's `narrator` text, the table's style (person, tense, spelling, how a beat ends), follows them (section 7). The thinker's own text is never passed on to the narrator or to any player. The brief and the thinker's text are saved, seen by the Storyteller only (section 9); the window of recent turns carries what the players saw, their lines and the narration (section 14).
>
> **What the engine's instructions say, and what the experience's say** (D-091, item 10). The engine's built-in instructions describe only the engine's own mechanisms: cards and the look-up, secrets and whispers, the brief, the opening and closing turns, and corrections. From stage seven they also tell the thinker what a brief must never hold: words, choices or feelings for a player's character, or any secret that the players' characters do not know (D-111). How to run the game is the experience's: naming who is present when a scene opens, recording an oath in the words spoken and asking before a beat breaks one, giving every newly named person a card at once, and a test of a good beat (what the player wants, what they need, and the barriers between them) go in the `storyteller` text, where a table can change them without rebuilding the engine; the narrator's style goes in the `narrator` text.

From design section 17, "Visibility and secrets":

> - **The narrator sees only the brief** (section 10). A secret reaches the narration only if the thinker writes it into the brief; a narrator cannot reveal what it was never shown. Until stage seven the engine broke this rule itself: it wrote the result of every action into the brief, a hidden one's included. From stage seven it leaves out the result of any action that some player may not see (section 10), and its instructions tell the thinker never to write into a brief a secret that the players' characters do not know, nor words, choices or feelings for a player's character.
> - **The side channels are closed.** Both leaks the chronicle behind `docs/storyteller-lessons.md` logged came through asides and rules brackets, not the story itself. So status lines come from the store, not from the model's memory (section 15, D-085); each card gathers its Storyteller-only values in one marked part; the engine's instructions forbid rules brackets and asides that carry hidden material, and tell the narrator to add no loyalty, debt, past, knowledge or want that its brief does not give.
> - **Each narration is checked after it is sent.** With no model call, the engine lists the words in the narration that look like names (a word beginning with a capital letter that does not begin a sentence or a quoted line), its numbers written in digits, and its dates. It flags as a **possible leak** any such word found in a value that only the Storyteller sees and nowhere a player may see; and as **unrecorded** any found nowhere in the store, the brief or the players' own lines, such as a home town the brief never gave. From stage seven it reads past the marks some models put around words, such as `**`, which had made ordinary words look like names, and it counts a word that earlier narration in the save has used as seen, so that nothing is flagged twice. Those two faults made eight of the nine false alarms in the live test. Flags go to the host as a `flag` message (section 15), are recorded against the turn as candidate corrections (section 9), and are named to the Storyteller in the next turn (section 14). The check catches names and figures, not paraphrase; ordinary capitalised words give false alarms; and it suits English and other languages that capitalise names. How much it catches of the slips the model tests flagged has still to be measured (D-082's facts to verify). Holding narration until the check passes, with one rewrite, was looked at in stage seven and not chosen (D-088): it would have held back nine good narrations in the live test and stopped none of the four that slipped. If slips go on, a small model could read each brief first (D-119, deferred to stage 8).
>
> - **Each narration is checked after it is sent.** With no model call, the engine lists the words in the narration that look like names (a word beginning with a capital letter that does not begin a sentence or a quoted line), its numbers written in digits, and its dates. It flags as a **possible leak** any such word found in a value that only the Storyteller sees and nowhere a player may see; and as **unrecorded** any found nowhere in the store, the brief or the players' own lines, such as a home town the brief never gave. From stage seven it reads past the marks some models put around words, such as `**`, which had made ordinary words look like names, and it counts a word that earlier narration in the save has used as seen, so that nothing is flagged twice. Those two faults made eight of the nine false alarms in the live test. Flags go to the host as a `flag` message (section 15), are recorded against the turn as candidate corrections (section 9), and are named to the Storyteller in the next turn (section 14). The check catches names and figures, not paraphrase; ordinary capitalised words give false alarms; and it suits English and other languages that capitalise names. How much it catches of the slips the model tests flagged has still to be measured (D-082's facts to verify). Holding narration until the check passes, with one rewrite, was looked at in stage seven and not chosen (D-088): it would have held back nine good narrations in the live test and stopped none of the four that slipped. If slips go on, a small model could read each brief first (D-119, deferred to stage 8).

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **A result goes into the brief when every player character's player may see the action.** `viewers_of` answers that, given the action's audience and the character its `owner` parameter names. So with one player an action seen by its owner is kept when that owner is the player's character, and left out when it is another's; with two players it is always left out. The same rule holds for the opening and the closing action.
2. **Nothing else of a hidden action changes.** The thinker still gets its result, the save still records it, and the `action` message still goes to whoever may see it.
3. **The brief does not say that something was left out.** The thinker's instructions do, so that it writes what shows.
4. **The marks the check reads past** are `*`, `_`, `` ` ``, `~`, `#`, `>` and `-`. For the question "does this word begin a sentence or a quotation?", each is treated as if it were not there. They still separate words, as they do now.
5. **Earlier narration** is the narration of every turn that still stands in the save, however long ago, this one's not included. A turn that was replaced by a rewrite does not count. A word in it counts as seen by the players and as recorded, as a word in a player's line does.
6. **The words added to the instructions** are given in full below, so that they can be read before they are approved.

## What is there now

- `src/session/session.cpp`, `run_action`: every action applied adds its name and result to `CallContext::results`, whatever its audience; the function already works out `owner`. The opening and closing actions go through it too. `src/session/narrate.cpp` writes `results` into the brief under Results.
- `include/engine/game.hpp`: `viewers_of(game, audience, holder)` gives the player characters whose players may see something.
- `src/session/narration_check.cpp`: `begins_sentence` walks back over the characters `may_open_sentence` allows; `begins_quotation` looks at the one character before the word. `check_narration` takes the narration, the brief and every player's line. Its one caller, near the end of the turn in `session.cpp`, builds the lines from `transcript_`, which holds every turn that stands, each with its narration.
- `src/session/prompt.cpp`: `kHowToAct` is the thinker's standing instruction. `src/session/narrate.cpp`: `kNarratorInstructions` is the narrator's.
- Three tests hold `kHowToAct`'s exact text: `turn_tests.cpp`, `group_tests.cpp` and `layout_tests.cpp`, all in `tests/session`. `thinker_narrator_tests.cpp` holds the narrator's.
- In the examples, `action.spot` and `action.learn` are seen by no player, and `action.sense` by its owner.

## Interfaces you must honour

In `kHowToAct`, after "…and nothing a player must not learn." and before "Write no rules brackets, asides or status block.", add:

```
The engine adds to the brief the result of each action that every player may see, and of no other: for a hidden one, write only what the players' characters would notice. Never write into the brief words, choices or feelings for a player's character beyond what their own player's line gives, nor a secret that the players' characters do not know.
```

In `kNarratorInstructions`, after the line that begins "- Write no rules brackets", add:

```
- Write plain text: no asterisks, underscores or other marks for bold or italic type, and no headings or lists.
```

`check_narration` gains one parameter, last: `const std::vector<std::string_view>& narrations`, the earlier narrations. The public headers in `include/engine/` do not change.

## What to build

1. The rule of choice 1 in `run_action`, and nowhere else.
2. The two additions to the instructions, word for word.
3. The marks in `begins_sentence` and `begins_quotation`. An ASCII `"` keeps its odd and even count over the whole text; a mark between it and the word is passed over.
4. Earlier narration in the check. A long chronicle has hundreds of narrations, so pass views and copy none; the check still reads each text once.

## Tests

1. **`session_brief_audience`** (label `session`): with one player and with two, the brief's Results for an action seen by everyone, by its owner (the player's character, another player's, and a character no player plays) and by the Storyteller only; the thinker's tool result in each case; and an opening action that is hidden.
2. **`session_narration_marks`** (label `session`):
   - `**Marcus** nods`, `*Marcus* nods`, `# The Gate`, `> Marcus nods` and `- Marcus nods` at the start of a line: the first word is not checked, as without the mark;
   - `"**Wait**, he says"`: not checked;
   - `He sees **Marcus** nod`, where Marcus is nowhere: still flagged;
   - a word unrecorded in turn 1 and used again in turn 2: flagged once, in turn 1;
   - a secret name that no earlier narration used: still a possible leak, with marks around it and without;
   - a secret name used in a narration that a rewrite then replaced: still a possible leak when it comes again;
   - after a resume, the same answers as without one.

Existing tests change where they hold the old instructions, or a hidden action's result in a brief. Name each one you changed.

## Files you may create or change

`src/session/**` and `tests/session/**`.

## Commands that prove the work is done

On Linux, in a normal build and in one configured with `-DENGINE_ANTHROPIC=OFF`:

```
cmake --build build
ctest --test-dir build -L session --output-on-failure
ctest --test-dir build --output-on-failure
for e in v5_sample v5_coterie v5_starter; do ./build/mythosline test examples/$e; done
```

The build gives no warning; the full run has two more tests than `main` had when you started; and the examples' tests pass with the same state digests as before.

## Out of scope

- Holding narration back until it is checked, or a second model that reads the brief (decided against, or left for later).
- Removing marks from a narration: it is saved and shown as the narrator wrote it.
- The order of the `flag` messages and `turn_end` in the front-end API, and `turn_end`'s count of flags (BRIEF-S7-10).
- The starter's own `narrator` and `storyteller` texts (BRIEF-S7-15).
- Any call to a live model. Whether the new instructions change what a model writes is seen in the live check before the release.

## What to report back

1. The list of files you created or changed, with each existing test you changed and why.
2. The output of each command above, and which platforms you ran it on.
3. By how many bytes the two instructions grew.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
