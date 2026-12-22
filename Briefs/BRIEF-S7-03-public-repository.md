Revision: 1

# BRIEF-S7-03: The public repository

## Goal

Make a copy of the repository's history in which the owner's email addresses are replaced and their full name is Locksudo, prove by a search of every commit that nothing private is left, and put it into a new repository named `Mythosline-AI`, still private. The owner makes it public.

## Where this brief sits

Phase 1 of stage seven. It starts once BRIEF-S7-02 is merged and the owner has said to go ahead. Nothing in phase 2 waits for it: until it is done, work goes on in the old repository. If other briefs have been merged by then, the copy simply holds them too, and work moves to the new repository from that point.

This brief is a job to run, not code to write. It changes no file of the repository.

## Background you need

This repository holds a small, headless C++ engine for tabletop role-playing games run by an AI. Stages one to six of its build are finished and merged on `main`. Stage seven makes the first release. Its design was approved on 2026-12-22 (`DESIGN.md` revision 34, decision D-124). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program, `mythosline` once BRIEF-S7-01 is built (`engine` before it). It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against. The engine itself knows nothing about V5; V5 lives in an experience's data and scripts. The two sample experiences, `examples/v5_sample` (one player) and `examples/v5_coterie` (two players), are V5.
- **The old repository:** `Locksudo/TTRPG-Engine`, private, where stages one to seven are built until this brief is done. It stays private for good, as the archive.
- **The new repository:** `Locksudo/Mythosline-AI`, made by this brief.
- **Mailmap:** a small text file that tells `git filter-repo` which names and addresses to replace with which.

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

## The design you are building

From design section 20, "Releases":

> **The public repository** (D-121, D-122). Mythosline-AI is developed in the open, in a public repository of that name. It is a new one, made straight after the programs are renamed. The old repository's history is copied into it, with the user's email addresses replaced and their full name changed to Locksudo in every commit. The old repository stays private, as the archive, with its pull requests, so a commit named in the log or a brief by its hash is found only there. What goes public is everything in the repository: the code, the tests, the examples, this document, the log, the briefs, and the two documents about the user's own chronicle (D-123, item 15). Before it is made public, every commit of the copy is searched for keys, email addresses, the user's full name and paths from their computer. The user makes it public, or gives their word for it, and not before they have confirmed the notice described below. Its front page, the README, says what the engine is, how to install it, that it needs the reader's own Anthropic key, and that one person runs the project and promises no support (D-123, item 16).

### Choices already made for this brief

The design leaves these open, and they are settled here so that briefs written apart agree. The owner approved them with the brief.

1. **What is copied:** the branch `main` and nothing else: no other branch, no tag, no pull request and no issue.
2. **What replaces what.** In every commit, as author and as committer: each of the owner's names becomes `Locksudo`, and each of the owner's email addresses becomes the account's GitHub no-reply address, which is `<number>+Locksudo@users.noreply.github.com`, where the number is the account's ID (`gh api user --jq .id`). Commits made by an AI agent keep their `Claude` name and `noreply@anthropic.com` address. `Co-Authored-By` lines are treated the same way: the owner's are replaced, Claude's stay.
3. **What stays in commit messages:** everything else, the links to Claude sessions included. They open only for the owner.
4. **The mailmap holds the private addresses**, so it is written outside both repositories, is never committed, pasted, logged or attached, and is deleted when the job is done. In the report, name the addresses only by their first two letters and their domain.
5. **The tool** is `git filter-repo`, run on a fresh clone. Give it `--prune-empty never`, so that no commit is dropped. It rewrites every commit, so every hash changes. Hashes quoted in the log and the briefs are not mended (D-122).
6. **The new repository is created private**, and pushed to. The owner makes it public with their own hand, or gives their word for it after reading your report.
7. **What must be true before it goes public:** the search below finds nothing; the owner has confirmed that the Dark Pack agreement covers the three V5 examples; and `examples/dark-pack-logo.png` is there.

## What is there now

- An audit on 2026-12-22 read all 197 commits on `main` and all 61 pull requests. It found no real API key (only made-up ones in tests), no path from the owner's computer and no file from their own chronicle. It found the owner's full name and two personal email addresses in the commits' author and committer fields.
- `docs/storyteller-lessons.md` and `docs/storyteller-model-tests.md` describe the owner's own chronicle and quote them. The owner knows, and has agreed to both being public (D-123, item 15).
- The documents call the owner "Kale", the name they use in this project. That is not their full name, and it stays.
- The name `Mythosline-AI` was free on GitHub on 2026-12-22.

## What to build

1. Ask the owner, in one message, for their go-ahead to create the private repository, unless they have given it already.
2. Clone the old repository afresh, `main` alone. Write down its last commit's hash and its number of commits.
3. List every distinct author, committer and co-author name and address in it (`git log --format='%an%n%cn%n%ae%n%ce'`, sorted, each once; and the `Co-Authored-By` lines). Write the mailmap from the list, outside the clone.
4. Run `git filter-repo` with the mailmap, and with a message callback for the co-author lines if the list shows any of the owner's.
5. Search the result, as below. If anything is found, stop, mend the mailmap, and begin again from a fresh clone.
6. Create `Locksudo/Mythosline-AI` as a private repository with no first commit, and push `main` to it.
7. Clone the new repository afresh from GitHub, search that clone too, and build and test it.
8. Report, and wait. After the owner has made it public, look at whether the automated checks start and pass on both platforms, and report that. If GitHub refuses them, say so with its words: the owner then has to put the account's payment right.

## Tests

The proof is the search, made on the copy and again on a fresh clone of the new repository:

1. No author, committer or co-author holds any of the owner's old names or addresses.
2. No file in any commit, and no commit message, holds one of them either (`git log -p --all` searched for each, and for the parts of the full name on their own).
3. No file in any commit looks like a key (`sk-ant-` followed by more than a made-up word, `AKIA`, `ghp_`, `-----BEGIN`), like a path from a Windows user's folder (`C:\Users\`), or like an email address other than those of choice 2 and those in `third_party/`. Read each hit: made-up keys in tests are expected.
4. The files of the last commit are the same, byte for byte, as those of the old repository's `main` (compare the tree hashes: `git rev-parse HEAD^{tree}` gives the same on both).
5. The number of commits is the same.
6. A fresh clone of the new repository builds, and every test passes.

## Files you may create or change

None in the old repository. In the new one, nothing but the copied history.

## Commands that prove the work is done

```
git rev-parse 'HEAD^{tree}'        # in the old clone and in the new one: the same
git rev-list --count HEAD          # the same
git log --format='%an <%ae>%n%cn <%ce>' | sort -u   # in the new one: Locksudo, Claude and GitHub only
ctest --test-dir build --output-on-failure           # in the new one: 100% tests passed
```

## Out of scope

- Making the repository public without the owner's word.
- Editing any file to suit its new readers.
- Closing, renaming or deleting the old repository.
- Pull requests and issues, which stay in the old one.

## What to report back

1. The number of commits, the tree hash on both sides, and the new repository's link.
2. What each search found, with every hit explained, and no private address written out.
3. The three things that must be true before it goes public (choice 7), each with where it stands.
4. That the mailmap has been deleted.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
