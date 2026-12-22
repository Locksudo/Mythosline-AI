Revision: 1

# BRIEF-S7-02: The licence, the notices, the front page, and checks once for each change

## Goal

Make the repository ready to be read by strangers: an MIT licence, the notice that the V5 examples' material needs, a front page that says what Mythosline-AI is and how to try it, and automated checks that run once for each change instead of twice.

## Where this brief sits

Phase 1 of stage seven. It starts once BRIEF-S7-01 (the rename) is merged, and runs in parallel with BRIEF-S7-04 and BRIEF-S7-05, which own different files. BRIEF-S7-03 makes the public repository from the result.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates and judges what a situation calls for. It can change the game only through a **tool call** (a structured request the model returns alongside its text): either a call to one of the ruleset's **actions**, which runs a Lua script, or a call to one of the engine's own **built-in tools**, such as `engine.set_value`, which writes a value the schema lets the Storyteller write, `engine.whisper`, which tells one player something privately, `engine.create`, which makes an entity, and `engine.look`, which returns cards and changes nothing. From phase 3 of stage six each turn is played in two roles: the **thinker**, which reads the context, makes the tool calls and hands over a **brief** through the built-in tool `engine.narrate`, and the **narrator**, which writes what the players read from that brief alone and calls no tools. A third role, the **summary**, folds old turns into the running summary.
- **Experience:** one playable game built on the engine: a directory of TOML data files (its ruleset, setting, scenes and characters) plus Lua scripts for rules that data cannot express. `experience.toml` at its top names it, its start scene, its player characters and the Storyteller's standing instructions.
- **Front-end:** a program outside the engine that shows the game to the players and passes on what they type. **API:** the agreed set of messages through which a front-end runs a session: lines of JSON on the engine's standard input and output (`mythosline serve`). Every message from the engine but `error` is addressed to one player, its **viewer**. The **state feed** is the `state` message sent to each player after `ready`, holding every value that player may see, and the `change` message sent when a value changes.
- **Client** and **relay:** `mythosline-client` (`client/`), the text front-end, and `mythosline-relay` (`relay/`), which lets players on other machines play from a browser. Both start `mythosline serve` as a child process. Neither includes an engine header nor links an engine library.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **Dark Pack:** the agreement under which Paradox Interactive, which owns World of Darkness and V5, lets fans use its material without charge and not for profit.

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

### Repository layout, and who owns what in stage seven

The repository is as stage six left it. Its parts: `src/common` (shared types), `src/loader` (reads an experience's files), `src/store` (the entity store), `src/dice`, `src/model` (the Anthropic backend and the scripted backend), `src/save` (save files), `src/script` (the Lua sandbox), `src/game` (turns a loaded experience into a checked `Game`), `src/session` (the turn loop and what the model is sent), `src/cli` (the engine's program), `client/`, `relay/`, the examples `examples/v5_sample` (one player), `examples/v5_coterie` (two players) and `examples/v5_starter` (a blank chronicle), `tests/<part>/` for each part's tests, and `tests/acceptance`. Public headers are in `include/engine/`. Each part builds one static library from `src/<part>/CMakeLists.txt` and registers its tests from `tests/<part>/CMakeLists.txt` with CTest, labelled with the part's name. `app/` holds the design of a desktop app that is built later, and no code.

| Brief | What it builds | Files it owns |
|---|---|---|
| S7-01 | the rename | every file that names a program or the project, except `DESIGN.md`, `DECISIONS.md`, `Briefs/`, `app/`, `docs/` and `third_party/` |
| S7-02 | the licence, the notices, the front page, and checks once for each change | `LICENSE`, `README.md`, `examples/NOTICE.md`, `examples/dark-pack-logo.png`, `.github/workflows/build.yml`; and, for one notice line each, `examples/*/experience.toml` and `examples/*/README.md` |
| S7-03 | the public repository | no file of this repository: it works on a copy |
| S7-04 | save format 4 and the lock | `include/engine/save.hpp`, `src/save/**`, `tests/save/**`; `tests/cli/expected/serve_format_two.*`; and, only where one save is opened twice or a format number is spelled out, `tests/session/**` and `tests/cli/*.cpp` |
| S7-05 | the model layer | `include/engine/model.hpp`, `include/engine/scripted_backend.hpp`, `include/engine/anthropic_backend.hpp`, `src/model/**`, `tests/model/**`; and, for the default model's name, `src/cli/roles.cpp`, `src/cli/roles.hpp`, `tests/cli/role_options_tests.cpp` and `tests/cli/expected/help.txt` |
| S7-06 | references to actions | `include/engine/`: `game.hpp`, `schema.hpp`, `store.hpp`, `session.hpp`; `src/game/**`, `src/store/**`, `src/session/**`, `src/script/**` and their tests |
| S7-07 | the narrator's brief and the narration check | `include/engine/session.hpp`, `src/session/**`, `tests/session/**` |
| S7-08 | what a turn leaves in the save, and the ceiling | `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` |
| S7-09 | a turn put back, and played again | `include/engine/session.hpp`, `src/session/**`, `tests/session/**`, `src/cli/**`, `tests/cli/**` |
| S7-10 | the front-end API's additions, and `play` | `src/cli/**`, `tests/cli/**`, and the expected output under `tests/acceptance/` |
| S7-11 | `carry` | `include/engine/carry.hpp`, `src/carry/**`, `tests/carry/**`, `src/cli/**`, `tests/cli/**` |
| S7-12 | `chronicle`, `describe` and `check-key` | `src/cli/**`, `tests/cli/**` |
| S7-13 | the client | `client/**` and the client's files under `tests/acceptance/` |
| S7-14 | the relay | `relay/**`, `tests/acceptance/RELAY_CHECK.md`, and one new test case in `examples/v5_coterie` |
| S7-15 | the starter's full sheet | `examples/v5_starter/**` and the starter's files under `tests/acceptance/` |
| S7-16 | the archives and the release job | `packaging/**`, `CMakeLists.txt` files (for `install` and the version), `.github/workflows/**`, and `--version` in the three programs |
| S7-17 | the checks by hand, and the installing part of the README | `tests/acceptance/LIVE_CHECK.md`, `tests/acceptance/RELAY_CHECK.md`, `README.md` |

Briefs 06 to 17 are written after this one, so their rows are the plan and may still change; yours will not. Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything. `DESIGN.md`, `DECISIONS.md`, `Briefs/` and `app/` are changed by no brief. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it. Files pass from one brief to a later one only once the earlier brief is merged. A brief that names a function, a type or a message that an earlier brief adds may rely on it exactly as that brief describes it; if what you find on `main` differs, follow `main` and say so in your report.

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
| 3 | 15 the starter | once 11 is merged |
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

From design section 20, "Releases":

> **The public repository** (D-121, D-122). Mythosline-AI is developed in the open, in a public repository of that name. It is a new one, made straight after the programs are renamed. The old repository's history is copied into it, with the user's email addresses replaced and their full name changed to Locksudo in every commit. The old repository stays private, as the archive, with its pull requests, so a commit named in the log or a brief by its hash is found only there. What goes public is everything in the repository: the code, the tests, the examples, this document, the log, the briefs, and the two documents about the user's own chronicle (D-123, item 15). Before it is made public, every commit of the copy is searched for keys, email addresses, the user's full name and paths from their computer. The user makes it public, or gives their word for it, and not before they have confirmed the notice described below. Its front page, the README, says what the engine is, how to install it, that it needs the reader's own Anthropic key, and that one person runs the project and promises no support (D-123, item 16).
>
> **Licences** (D-120; D-123, item 11). The engine's own files are under the MIT licence, with Locksudo named as the copyright holder for now. The licence file says that it does not cover the World of Darkness material in the three V5 examples. Those rest on Paradox Interactive's **Dark Pack** agreement, under which fans may use that material, but not commercially. `examples/NOTICE.md` carries the copyright notice, the logo and the statement that the material is not official, which the agreement asks for, and the first lines of each example's `experience.toml` and README point to it. The agreement says nothing about AI, so whether it covers examples meant to be run by one is for the user to confirm. If it does not, the examples stay out of the public repository and the archives, and the engine is released without them; its tests, which use them, are then the harder question, and it would come back to the user.

From design section 3:

> **Where the checks run, from stage seven** (D-121; D-123, item 9). GitHub's standard machines build the engine and run every test on both target platforms, once for each change: on every pull request, and on every change to `main`. They are free for a public repository. Until the repository is public (section 20), GitHub does not run them, and each pull request is proven by hand on Linux and says so.

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **`LICENSE`** at the top of the repository holds the MIT licence, word for word as the Open Source Initiative gives it, with the line `Copyright (c) 2026 Locksudo`. After it, a blank line, and then this paragraph:

   ```
   This licence covers the engine and its own files. It does not cover the World of Darkness
   material in examples/v5_sample, examples/v5_coterie and examples/v5_starter, which belongs to
   Paradox Interactive AB (see examples/NOTICE.md), or the third-party code in third_party/, which
   carries its own licences.
   ```

2. **`examples/NOTICE.md`** holds, in this order: the Dark Pack logo (`![Dark Pack](dark-pack-logo.png)`); the notice the agreement asks for, word for word: "Portions of the materials are the copyrights and trademarks of Paradox Interactive AB, and are used with permission. All rights reserved. For more information please visit worldofdarkness.com."; the sentence "This is not official World of Darkness material."; that the three examples may not be used commercially; that their rules are written in this project's own words; and a link to the agreement, https://www.paradoxinteractive.com/games/world-of-darkness/community/dark-pack-agreement.
3. **The logo** is the owner's to supply. The agreement's page offers it as a download, and your network may not reach it. If you cannot fetch it from that page, leave the image line in the notice, say so at the top of your pull request, and ask the owner to add the file `examples/dark-pack-logo.png`. Never draw a stand-in.
4. **One line in each example:** the first line of each `experience.toml` becomes `# World of Darkness material, used under the Dark Pack agreement: see ../NOTICE.md.`, with the present first line after it; and the same sentence, as a paragraph, comes straight after the title of each example's README. This changes the examples' content hashes, so a save made with them before is refused, as after any change; `carry` (BRIEF-S7-11) is the way on.
5. **The front page.** `README.md` begins with a new part of at most 60 lines: the name; what it is, in three or four sentences for a reader who has never heard of it; that it is version 0, that one person runs the project and promises no support; that playing needs the reader's own Anthropic API key and costs them money, and that the tests and the scripted examples need neither; the shortest way to build it and to play a scripted scene with no key; the licence and the notice; and links to the design, the log and the briefs. Everything the README holds today follows, under its present headings, changed only where it repeats the new part.
6. **No promise of a cost.** The front page says that the provider charges by use and names no figure.
7. **Installing from a release** is described by BRIEF-S7-17, when there is one. Until then the front page says that there is no release yet.
8. **The checks run once for each change:** on every pull request, and on every push to `main`. A push to any other branch runs nothing by itself. `workflow_dispatch` is added, so that a person can start a run by hand. Runs for an older commit of the same pull request are cancelled when a newer one arrives.
9. **The default model** is Claude Opus 5.6 from BRIEF-S7-05, which runs beside this brief. The README's one sentence that names the defaults says so.
10. **Actions stay as they are** (`actions/checkout`, `msys2/setup-msys2`), at the versions the file names.

## What is there now

- There is no `LICENSE`. Each library under `third_party/` has its own licence file.
- `README.md` opens with a paragraph on the engine and then goes straight to building. It has these parts: Building and testing; Playing at the terminal; Playing through the API; Group play; Playing in a browser: the relay; Building an experience with several agents; Checks by hand.
- `.github/workflows/build.yml` runs on `push` and on `pull_request`, so each commit of a pull request is checked twice. It has two jobs, `linux` and `windows`.
- Each example's `experience.toml` begins with a comment, and each has a `README.md` that begins with a title.

## Interfaces you must honour

The two jobs keep their names and their steps: only the workflow's triggers change. No code changes.

## What to build

1. `LICENSE`, `examples/NOTICE.md`, and the line in each example.
2. The front page.
3. The workflow's triggers.

## Tests

No new test. Every existing test passes unchanged: the new line in each example is a comment, so no digest moves. If a test holds an example's content hash or a line number inside `experience.toml`, stop and report it, since that file is not yours.

## Files you may create or change

`LICENSE`, `README.md`, `examples/NOTICE.md`, `examples/dark-pack-logo.png`, `.github/workflows/build.yml`; and, for the notice line alone, `examples/v5_sample/experience.toml`, `examples/v5_coterie/experience.toml`, `examples/v5_starter/experience.toml` and the `README.md` beside each.

## Commands that prove the work is done

On Linux:

```
cmake --build build
ctest --test-dir build --output-on-failure
./build/mythosline validate examples/v5_sample --strict
./build/mythosline validate examples/v5_coterie --strict
./build/mythosline validate examples/v5_starter --strict
./build/mythosline-client ./build/mythosline examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml
```

`ctest` prints a line that starts `100% tests passed`; the three examples validate with no warning; and the scripted scene plays with no key when you type the test case's line, as the front page says it will. Follow the front page yourself, from a fresh clone, and report whether each command worked as written.

Check the workflow file with a YAML parser. Its behaviour shows only once GitHub runs it, so say in your report that it has not been seen to run.

## Out of scope

- Making anything public, or creating a repository (BRIEF-S7-03).
- Releases, archives and installing (BRIEF-S7-16 and BRIEF-S7-17).
- The rest of the README, and the text of the examples.
- Any judgement on whether the Dark Pack agreement covers these examples. The owner confirms that before anything is public.

## What to report back

1. The list of files you created or changed.
2. The output of each command above, and which platform you ran it on.
3. Whether the logo is in place, or is waiting for the owner.
4. The front page's new part, pasted in full.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
