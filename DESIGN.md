Revision: 35

Status: Approved (D-129)

# Architecture: Mythosline-AI, a lightweight C++ engine for AI-run tabletop RPGs

This document describes the design of Mythosline-AI, a small, headless engine for tabletop role-playing games run by an AI. Each section names the requirements (R-n) and the decisions (D-nnn) it rests on; the decisions, with their reasons and the options rejected, are recorded in `DECISIONS.md` (the decision log). The build plan has eight stages (section 2). The document covers stages one to seven in full; stage eight is a home for what has been postponed, and is written into it when it is planned.

**Names** (D-067, D-117). The project is called Mythosline-AI, and its three programs are `mythosline` (the engine), `mythosline-client` and `mythosline-relay`. Stage seven's first brief gave them these names; in every brief before it they are `engine`, `engine-client` and `engine-relay`. "The engine" in this document always means the program `mythosline` and the code inside it. The prefix `engine.`, on the tools the engine offers the model (section 10) and on the functions a script calls (section 6), means the engine and not the program's name, so it does not change, and no experience, test case or save has to be rewritten for the rename.

Terms used throughout:

- **Engine:** the C++ program described here. It holds everything that must be exact.
- **Storyteller:** the AI model acting as game master, narrating and making judgement calls; from stage six it does so in two roles, the thinker and the narrator (below).
- **Experience:** one playable game built on the engine: its ruleset, setting, scenes and non-player characters.
- **V5:** Vampire: The Masquerade 5th Edition, the one rules system the design is proven against.
- **Headless:** having no display of its own; other programs attach to show the game.
- **Front-end:** a program outside the engine that shows the game to a player and passes on what the player types (section 15).
- **Player:** a person playing in a session. Each player plays one of the experience's player characters (section 16).
- **Agent:** here, an AI program that writes part of an experience, such as its rules or its scenes, working beside other agents (R-6, section 18).
- **Relay:** a program outside the engine that lets players on other machines join a session through a web browser (section 19).
- **Chronicle:** a long game played over many sessions on one save, as a table plays a campaign.
- **Thinker and narrator:** from stage six, the two model calls that play each turn. The thinker is the Storyteller deciding and acting; the narrator writes what the players read, from a brief the thinker hands over (section 10).
- **Card:** from stage six, one entity written out by the engine from the store for the model to read (section 14).
- **Carry over:** from stage seven, to write a new save from an old one, so that a chronicle goes on after its experience's files or the save format have changed (section 9).
- **Put back:** from stage seven, said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice (section 16).

## 1. Fixed requirements

- **R-1 Headless core.** The engine holds game state, rules and dice, saving and loading, and the orchestration of calls to the AI model. It does no rendering. Front-ends (a text client, a web page, anything else) attach through an API and are outside the engine.
- **R-2 Model layer.** A thin provider-neutral interface, with the Anthropic API as the only backend built to start.
- **R-3 Play.** Solo play with an AI Storyteller, and small-group play (about two to eight players) with an AI Storyteller. A human game master is not a requirement.
- **R-4 Rules.** The engine is system-agnostic: a ruleset is defined by an experience, not compiled into the engine. V5 is the single reference system.
- **R-5 Authoring.** An experience is plain-text data files plus an embedded scripting language for logic that data cannot express.
- **R-6 Multi-agent authoring.** Several AI agents must be able to build one experience at the same time, each on a different part, without overwriting or contradicting each other.
- **R-7 Lightweight.** Few third-party dependencies, and the engine itself runs comfortably on a cheap server or an ordinary laptop. The model runs remotely, so the hardware budget measures the engine's own footprint.

## 2. Staged build plan

Rests on: D-069, for stage one D-003 to D-011, D-016 to D-018, D-020 and D-022, for stage two D-012, D-031, D-032 and D-034 to D-036, for stage three D-013, D-041 to D-043 and D-045, for stage four D-014, D-015, D-044, D-050 and D-051, for stage five D-019, D-026 to D-028, D-049, D-060 to D-065 and D-070, for stage six D-074 to D-086, D-090 and D-091, and for stage seven D-066, D-067, D-074, D-092, D-097, D-105, D-108 to D-114, D-116, D-117 and D-120 to D-123, with D-087, D-089, D-093, D-094, D-096, D-118 and D-119 deferred to stage eight. D-012 and D-034, on which stage two rested, were replaced in stage six by D-078 and D-077.

The engine is built in eight stages. Each ends in something that runs and can be tested. Stage one is the smallest slice that works end to end. Later stages are planned in detail only when the stage before is done; each begins by settling the decisions deferred to it.

### Stage 1: a solo scene, end to end

**What is built**

| Part | What it does | Section |
|---|---|---|
| Build skeleton | CMake project, vendored toml++, Lua and nlohmann/json, test runner | 3, 4 |
| Loader | Reads an experience directory into memory, deriving IDs from paths and reporting problems with file, line and column | 5, 7 |
| Entity store | Holds state, checks operations against the schema, keeps the operation log | 8 |
| Script host | Runs Lua in a sandbox and gives scripts engine-rolled dice and the four operations | 6 |
| Dice | The seeded generator and explicit dice lists | 12 |
| Save and load | Snapshot plus log, with the content hash | 9 |
| Model interface | `ModelBackend`, the scripted backend and the Anthropic backend | 11 |
| Turn loop | Sends the situation and actions to the model, checks and applies tool calls, with a retry limit and a fixed token limit per call | 10 |
| Command-line program | `validate`, `test` and `play` | 13 |
| Sample experience | A tiny V5 experience: a handful of traits, Hunger, one check action, one scene, one non-player character, one shared fact, and test cases | 7, 12 |

**Done when**

- `validate` passes on the sample experience, and reports a deliberately broken reference with the right file, line and column;
- `test` passes on the sample experience using fixed dice and the scripted backend, with no network, and gives the same result on Windows (MSYS2 UCRT64) and on Linux;
- a session played with `play` against the Anthropic backend can be saved, the program stopped, and the session loaded and continued;
- a tool call with bad arguments from the model is rejected and state is unchanged;
- the engine builds and all of the above hold on both target platforms, and it stays within the hardware budget in section 3.

**Not in stage one:** group play, any front-end other than the console, streaming, management of context and cost beyond a fixed token limit, visibility rules, ownership enforcement.

### Stage 2: the hard V5 cases, and cost

Rests on: D-012, D-031, D-032, D-034, D-035, D-036.

**What is built**

- The hard V5 cases in the sample ruleset, not in the engine: Hunger dice in full, trackers that take two kinds of damage, resources that rise and fall during play, and social conflict.
- Context and cost (section 14): the fixed layout of the context, the window of recent turns and the running summary kept in the save, size measured from the tokens the provider reports, the two budget numbers in `experience.toml`, and caching inside the Anthropic backend.

**Done when**

- the sample experience has a test case for each hard V5 case, and each passes with fixed dice and the scripted backend, on both target platforms;
- a scripted long session, with fixed dice and scripted replies (summary calls included) that report token counts, runs with no network, folds old turns into the summary, and keeps the engine's estimate of each turn's context, after folding, within its stated budget, with no margin (D-036);
- the same scripted session, given a ceiling on tokens per session, stops calling the model at the ceiling, tells the player, and can be resumed from its save with the summary intact;
- a session played against the Anthropic backend shows cached tokens in its reported usage from the second call onwards.

### Stage 3: a front-end API

Rests on: D-013, D-041, D-042, D-043, D-045.

**What is built**

- The front-end API (section 15): `mythosline serve`, one session per engine process, with JSON messages one per line over standard input and output. A turn is reported as it happens: narration in pieces as it arrives, a discard when a reply whose text was sent is dropped, notices with a fixed kind, a message before a summary call, each applied action with its dice and outcome, and a closing message with the whole narration and the budget state. A provisional, unfiltered feed of state changes stands until stage four.
- Streaming at the model interface (section 11): the optional text function on `complete`, the scripted backend passing its canned text in pieces, and the Anthropic backend reading the provider's stream of events when it is given a function.
- Scripted serving (section 13): `mythosline serve --scripted <test case>`, which plays a session on a test case's canned replies and dice, with no network and no API key.
- A small text client outside the engine, written in C++ (D-045): a separate program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms. The code that starts a child process is written for each platform and lives in the client, not the engine. It starts `mythosline serve` as a child process, sends the player's lines, shows the narration as it arrives along with notices and rolls, and prints the final state digest when the session ends.
- In `tests/acceptance/LIVE_CHECK.md`: the caching step of part 2 passes only when the tokens read from the cache are at least (calls − 1) times the tokens written to it (D-040), and a new part plays a live session through the client.

**Done when**

- the client, without linking to the engine, starts `mythosline serve` with `--scripted` and the stage-one scene's test case (`scenes/tests/gate_guard.toml`), plays that scene from the test case's player line, shows its narration in pieces as it arrives, and ends on the state digest that `mythosline test` prints for that file, with no network, on both target platforms;
- every sample test case that does not continue from its save part way through ends on the same state digest through `mythosline serve --scripted` as through `mythosline test`, on both target platforms;
- tests written as files of message lines in and the lines expected out show, with no network and on both target platforms: narration in pieces and a closing message holding all of it; a refused reply's text withdrawn by a discard while an action applied earlier in the turn stands (D-029); a summarising message before a fold; a notice of every kind; the budget state on every closing message, spent included; an applied action with its dice and outcome; the provisional state feed; and a malformed line answered with an error while the session carries on;
- the Anthropic backend's stream reader, tested offline against event sequences written from the provider's documentation, builds the same `Response`, token counts included, as the whole-reply reader builds from the same reply;
- a session played through the client against the Anthropic backend shows its narration as it arrives, and can be saved, stopped and continued through the API (`LIVE_CHECK.md`, run by hand);
- every earlier test still passes on both target platforms, and `mythosline serve` stays within the hardware budget in section 3.

**Not in stage three:** several front-ends on one session, a browser attaching directly, HTTP (D-044), cancelling a turn, raising the ceiling of a running session, and any filtering of what a viewer sees (D-014).

### Stage 4: group play

Rests on: D-014, D-015, D-044, D-050, D-051.

Two to eight players in one session, taking turns at an open table, with information that only one player or only the Storyteller can see.

**What is built**

- Players and turns (section 16): the player characters listed in `experience.toml` (D-050), and a player named on every turn: in the `turn` message, in the context sent to the model, in the save and in test cases. Lines from any player are played one at a time, in the order they arrive.
- Visibility and secrets (section 17): an audience on every declared value and every action, checked by `validate`; the built-in `engine.whisper` tool; the Storyteller's context marking what some player may not see; and `mythosline serve` sending each player their own, filtered copy of every message.
- The front-end API at protocol 2 (section 15): every message for a player names that player, `ready` lists the player characters, a `turn` names its player, a turn begins with `turn_start`, a whisper arrives as `whisper`, and the state feed is filtered and no longer provisional.
- Save format 2 (section 9): the record of each player's line names its player, and whispers are saved. A format-1 save is refused.
- The secret cases in the sample ruleset, not in the engine: a clan seen only by its character's player, a non-player character's attitude and allegiance seen only by the Storyteller, facts whose text no player is sent, a roll that only its character's player sees, and a roll that no player sees. The sample stays a solo experience with one player character, so `play` and the live checks are unchanged.
- A second, small experience in `examples/` with two player characters, a copy of the sample's ruleset in its `rules/`, and test cases for group play.
- The text client playing a group session at one terminal (D-051): it plays every player character, each typed line beginning with the name of the character who speaks it, and shows each message once, marked when it was for only some players. In `tests/acceptance/LIVE_CHECK.md`, a new part plays a live two-player session through the client.

**Done when**

- `validate` passes on both sample experiences, and reports with the right file, line and column an audience that is not `everyone`, `owner` or `storyteller`, an action seen by its owner whose `owner` names no reference parameter, and an entry in `players` that names no entity;
- a scripted two-player test case played through `mythosline serve --scripted`, with lines from both players, shows each player exactly the messages they may see and no others, with no network, on both target platforms: a value seen by its owner reaches only that player's `state` and `change` messages; a value seen by the Storyteller only reaches neither player; an action seen by its owner reaches only that player and one seen by the Storyteller only reaches neither, while the `change` messages each one causes follow their own values' audiences; a whisper reaches only the player it names; and `turn_start`, the narration, notices, the budget and `turn_end` reach both;
- that test case ends on the same state digest through `mythosline serve --scripted` as through `mythosline test`, and a two-player test case that continues from its save part way through (`resume`), with a whisper before the stop, passes under `mythosline test`, so named turns and whispers survive a save and a resume;
- a scripted test of the request sent to the model shows, in a two-player turn, every line of the window and the new line beginning with its player's ID, every value hidden from some player marked with its audience, the window's whispers listed after the state, and `engine.whisper` among the tools;
- a format-1 save is refused with a message that names its format;
- the client, without linking to the engine, plays the two-player test case through `mythosline serve --scripted` at one terminal, with lines from both players, and shows each message once, marking those sent to one player only, with no network, on both target platforms (D-051);
- a session played through the client against the Anthropic backend with two players at one terminal can be saved, stopped and continued, and shows each whisper marked with its player (`LIVE_CHECK.md`, run by hand; D-051);
- every earlier test still passes on both target platforms, changed only where protocol 2, save format 2 or the sample's new values change what it reads, and `mythosline serve` stays within the hardware budget in section 3 playing the two-player test case.

**Not in stage four:** HTTP, and a relay program that carries the API over it to players on other machines (D-049, stage 5); more than one front-end attached to one session, since every player's lines come through the one front-end; seating fewer players than the experience lists (D-050); visibility that changes during play; a line from a player that only the Storyteller hears; the engine enforcing an order of play; a viewer who sees everything; any guarantee that narration never reveals a secret; cancelling a turn, and raising the ceiling of a running session.

### Stage 5: authoring at scale, and a relay

Rests on: D-019, D-026, D-027, D-028, D-049, D-060 to D-065, D-069 and D-070.

Several agents building one experience at once, each able to show that it stayed in its own files; and players on other machines joining a session through a browser. Releases wait until stage 7 (D-069).

**What is built**

- Ownership checks (section 18, D-019): an owner for every entry at the top level of an experience, `experience.toml` included, and two new subcommands, `mythosline snapshot` and `mythosline owns`, which report every changed file outside one owner's part.
- A partial build in `validate` (section 18, D-026): a file with problems is left out, everything else is still checked, scripts included, and a check that needed a left-out file prints as a note that does not count against the agent.
- Warnings (section 18, D-060): five fixed warnings in `validate`, `--strict` to make them fail the run, and an optional rule file, `lint.toml`, in which an experience states its own house style as data.
- Isolated script runs (section 6, D-028): a fresh Lua state for every run, with the cost of a run measured and reported.
- Names outside the ANSI code page on Windows (section 3, D-027): every Windows program declares UTF-8 as its active code page in a manifest built into it.
- The relay (section 19, D-049, D-061 to D-065): `mythosline-relay`, a separate C++ program in its own directory that includes no engine header and links no engine library, built by CMake and run by CTest on both target platforms, using the vendored cpp-httplib. It starts `mythosline serve` as a child process, prints one secret join link per player character, and serves one plain web page through which each player plays their seat from a browser. The relay's first brief, a small streaming server and its test, built and passed on the Windows checks before any other relay brief started, as D-070 required (BRIEF-S5-02).
- Both sample experiences gain an owner for `experience.toml` and a `lint.toml`, and pass `validate --strict` with no warnings.

**Done when**

- `validate --strict` passes on both sample experiences with no warning; and on test fixtures, each of the five fixed warnings and each kind of rule in a rule file is reported with the right file, line and column, with exit code 0 without `--strict` and 1 with it;
- on a fixture whose `scenes/` holds a broken file, `validate --only rules` reports the problems in the rules directory's own files and scripts, prints a note for each check it could not make, and exits with code 0 once `rules/` is clean, with no network, on both target platforms;
- a scripted test, with no network and on both target platforms, has three stand-in agents build one experience in parallel, each in its own copy made from the same starting point, one of them also changing a file another owns: each agent's `mythosline owns --since` reports exactly the planted file, naming its owner, and exits with code 1, while the others exit with code 0; the same lists given on standard input give the same reports; and once the copies are merged, `validate` and `test` pass on the result;
- a script that writes a global in `run`, and one that changes a library table, leave nothing behind for the next run, on both target platforms; every earlier test passes with the same state digests; and the cost of a script run is reported with the stage's figures, within the hardware budget in section 3;
- on Windows, `mythosline validate` accepts an experience named by a path holding characters outside code page 1252, and the client and the relay start the engine from such a path;
- a C++ test drives the relay over HTTP on the local machine, with no other network, on both target platforms, running the two-player example's scripted test case: each seat joined by its link receives exactly the messages `mythosline serve --scripted` sends that viewer, less the `digest` field; a seat that reconnects naming its last message receives the rest; a wrong key is refused; a line the engine refuses reaches only the player who sent it; a seat that leaves does not stop the session for the other; and when the engine ends, every open stream is told and closed;
- the page is played by hand in two browsers against the relay running the same scripted test case, with no API key (`tests/acceptance/RELAY_CHECK.md`), and a live two-player session through the relay can be saved, stopped and continued (`LIVE_CHECK.md` part 5, run by hand with an API key);
- every earlier test still passes on both target platforms, and `mythosline serve` and the relay stay within the hardware budget in section 3.

**Not in stage five:** encryption inside the relay; accounts or anything that knows a person beyond their seat; more than one session per relay, or more than one relay per session; seating fewer players than the experience lists (D-050); a seat that sees everything; ownership finer than an entry at the top level of an experience, and the engine reading version-control history (D-019); rule files that run scripts or regular expressions (D-060); a ruleset shared by several experiences without copying it; releases and `cmake --install` (D-066), the programs' released names (D-067) and the engine's own licence (D-068), all stage 7; macOS; the Storyteller gaps that `docs/storyteller-lessons.md` in the engine repository lists, such as entities made in play, visibility that changes during play and a context built from who is present (stage 6).

### Stage 6: the Storyteller

Rests on: D-069, D-074 to D-086, D-090, D-091 and D-099.

What long play needs from the engine, worked from two documents in the engine repository: `docs/storyteller-lessons.md` (a V5 chronicle of 58 sessions played with an AI Storyteller, its lessons, and the user's principles for a Storyteller) and `docs/storyteller-model-tests.md` (small tests of a Storyteller split into a thinker and a narrator). Stage six closes the seven gaps the lessons list (D-074): entities made in play; knowledge, and who sees a value, changing in play; a context built from who is present; scene changes and an in-game clock; a session's opening and closing; corrections; and all of these in the front-end protocol. It also splits each turn into a thinker and a narrator (D-081), checks narration for leaked secrets and unrecorded facts (D-082), and adds a factory-ready V5 starter whose world is made in a session zero played in the engine (D-086). It is one stage under one approval, built in five phases, as stage five was built in four; each phase ends in something that runs and can be tested. It makes one change of the save format, to format 3, and one of the protocol, to protocol 3 (D-091, item 1). Save migration, the lessons' eighth gap, is stage 7's (D-074, D-092).

**What is built, by phase**

| Phase | What is built | Sections |
|---|---|---|
| 1. The store | `create`, a fifth operation, used by scripts and by a built-in tool for the kinds that allow it (D-075); the current scene as a value in the store (D-076); visibility widened by a list (D-080); size limits on text and list values (D-091, item 5); save format 3 and protocol 3 opened | 8, 9, 15, 17 |
| 2. The context | Cards of who is present, the index and the look-up (D-077; D-091, items 2 to 4, 8 and 17); keep or fade (item 15); the new layout and a second cache point (D-079); the whole save counts as one session until phase 4 (D-099) | 11, 14 |
| 3. The turn | The thinker and the narrator, with `engine.narrate` and the brief (D-081; item 16); a model, an effort and a reply limit for each role (item 11); the narration check (D-082); status lines (D-085) | 10, 11, 13, 15, 17 |
| 4. The session | Opening and closing turns and `close` (D-083); layered memory, with a summary per session and session records (D-078, D-099); corrections, `mythosline corrections`, and the rewrite of the latest turn (D-084, D-090; items 18 to 20); protocol 3 complete in the engine, the client and the relay | 9, 13, 14, 15, 16, 19 |
| 5. The starter, and the proof | `examples/v5_starter`, a blank V5 starter played from a session zero (D-086; items 6, 7, 10 and 17); two new warnings (items 9 and 17); the chronicle-scale test (item 14); a new part of `LIVE_CHECK.md`; the README | 7, 12, 13, 16, 18 |

Phases run in order, since each builds on the one before; within a phase, briefs that touch different files can run in parallel. Format 3 and protocol 3 are opened in phase 1 and gain their remaining record kinds and messages in later phases. Nothing has been released, so a format-3 save made part-way through the stage need not load once the stage is complete.

**Done when**

- (phase 1) scripted test cases, with no network and on both target platforms, show: an action's script and the Storyteller's `engine.create` each making an entity, and each refused, with the reason, when the name is taken, the kind is not declared or does not allow it, or a value breaks its schema (a text past its `max_length` and a list past its `max_items` included); the made entities surviving a save and a resume, and reaching each player's `state` and `change` messages by their audiences; an action moving the current scene; a value seen through a list reaching a player when their character's list gains its entity, and no other player; and a format-2 save refused with a message that names its format;
- (phase 2) a scripted test of the request sent to the model shows the layout of section 14: the index in the system text; the window; a second cache point at the window's end in the Anthropic backend's request, which is built offline; and then the cards of the scene, of who is present and of every player character, the entities made since the session began, and the session's summary. `engine.look` by ID and by words returns what section 14 says, "nothing found under" included; an entity marked to fade leaves the index; and a scripted long session folds into its summary and keeps every call within its budget;
- (phase 3) a scripted turn plays the thinker's canned replies, ending with `engine.narrate`, and then the narrator's canned reply. The narration streams from the narrator's call alone; the brief holds the engine's lines and then the thinker's fields; the brief and the thinker's text are saved and reach no player; and the narrator's request holds no tools, no card and no value but those the brief gives. A thinker that hands over no brief is asked once more, and then the turn ends with a notice. The narration check flags a planted leak and a planted unrecorded name, and records them against their turn. `ready` and every `turn_end` carry each player's own status lines;
- (phase 4) a scripted session opens and closes with the experience's actions and the Storyteller's turns, and `close` is answered by `closing`. The session's summary starts empty at its opening, its closing turn's record is made, indexed and carried in the next opening turn, and a closing that makes no record keeps the summary (D-099). A correction of an older turn is recorded and named to the thinker in the next turn. A correction of the latest turn rewrites it with the same dice: `turn_replaced`, the replay and a fresh `state` for each player, the replaced records skipped when the save loads, and `mythosline corrections` listing both. A rewrite that cannot finish puts the original turn back. Every line the engine reads gets exactly one answer (section 15). The client and the relay play these through protocol 3, and the relay's test grows to cover them;
- (phase 5) `validate --strict` passes on the starter with no warning, and fixtures show each new warning with the right file, line and column. The starter's scripted session zero, a scripted session on the world it made, and a resume all pass. The chronicle-scale test (section 12) keeps every call within its budget and the engine within the hardware budget of section 3;
- every earlier test still passes on both target platforms, changed only where protocol 3, save format 3, the split into a thinker and a narrator, or the samples' new data change what it reads;
- a live session of the starter, played by hand with an API key (`LIVE_CHECK.md` part 6), goes through session zero, a corrected turn, a closing and a continued session, and reports the wait before the first narrated word and any `cut_short` notice.

**Not in stage six:** save migration (stage 7, D-092); search by meaning (D-087); holding narration until the check passes (D-088); writing entities made in play into an experience's files (D-089); a ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); the one-hour cache (D-095); replaying corrected turns as an evaluation (D-096); a different default model for any role (D-097); deleting an entity; rewriting any turn but the latest; a roll a player asks for outside an action; a re-roll chosen after seeing the dice; players rolling their own dice; quick commands in front-ends; scene art; importing the chronicle behind `docs/storyteller-lessons.md`; any guarantee that narration never reveals a secret; and models from another provider, or run locally, for any role (R-2).

### Stage 7: the first release

Rests on: D-066, D-067, D-069, D-074, D-092, D-097, D-105, D-108 to D-114, D-116, D-117 and D-120 to D-123.

What the first release needs, and nothing more (D-109). Three things decide what that is. The first is a live test: on 19 and 20 December 2026 the user played the V5 starter against the real model for 33 turns, and found 17 problems (D-108). The second is the desktop app, a separate part of this project with its own log and design in `app/`, which is built after this stage and needs eight things from the engine (D-113). The third is that other people will install the result (D-066). The stage changes the save format once, to format 4. It leaves the protocol at version 3, since everything it sends is added beside what is there (section 15).

**What is built, by phase**

| Phase | What is built | Sections |
|---|---|---|
| 1. The name, and the public repository | The rename of the programs, the build and the documents, built first and alone (D-067, D-117); the MIT licence, the V5 examples' notices and a new front page (D-120; D-123, items 11 and 16); the automated checks run once for each change (item 9); then the new public repository (D-122) | 3, 20 |
| 2. The engine | Save format 4: each action, the tokens by kind and the files' starting values are kept (D-092, D-113; D-123, item 3), and a value may refer to an action (D-105). One program per save (item 2). `carry` (D-092). A turn the model never answered is put back, and `retry` (D-110). The narration check and the brief mended (D-111; item 4). The token ceiling counts one session (D-112). Claude Opus 5.6 as the default (D-097). `chronicle`, `describe` and `check-key`, and a fixed word for each reason a session cannot start (D-113). The front-end API's additions, in the engine, the client and the relay (item 8). Dice in `play` (item 1). Room in the large test (item 6), and tests for the ways a streamed call can fail (D-116) | 7 to 17, 19 |
| 3. The starter | The full V5 character sheet, Touchstones and Convictions, a ruling on breaches of the Masquerade, and clearer wording (D-114; D-123, item 5) | 16 |
| 4. The release | The script that builds and proves an archive, `cmake --install`, `--version` and the release job (D-066; item 10); the live check's instructions corrected (item 7); every check that is still done by hand (D-116); then version 0.7.0 (item 12) | 20 |

Phases ran in order, with one exception. Making the repository public waited for the user, who confirmed on 2026-12-22 that Paradox's Dark Pack agreement covers the V5 examples (section 20) and gave their word (D-122). Phase 2 did not wait for that: until the repository was public, its pull requests were proven by hand on Linux, as they had been since pull request 53 (D-121). Within a phase, briefs that touch different files can run in parallel.

**Done when**

- (phase 1) the three programs build, run and pass every test under their new names on both target platforms, and nothing else about them has changed; and, once the user has given their word, the public repository holds the whole history with neither the user's email addresses nor their full name in any commit, shown by a search of every commit, and its automated checks pass on both platforms, once for each change;
- (phase 2) scripted tests, with no network and on both target platforms, show:
  - a format-3 save and a format-4 save each carried over to changed files: values changed in play kept, untouched values taking the new files' value, a value changed in both kept and reported, a value that no longer fits left out and reported, nothing written when something needed is missing, and the old save the same byte for byte;
  - a reference to an action loading from a save, and one that names no action refused, in a save and in `engine.create`;
  - a second program refused, with its reason, while a first has the save open, and the save free again once the first has been killed;
  - a player's turn, an opening and a closing each put back when a call fails, in the thinker's part and in the narrator's, with the state digest and the dice as they were before the turn; and each played again with the same dice, by the same run and by a later one;
  - the result of an action that no player sees absent from the brief; bold marks, and a name that earlier narration used, raising no flag; and a planted leak still flagged;
  - a session stopped by its ceiling, the closing turn of that session still played, and the next session opening with its count at nothing;
  - `chronicle` giving each player only what they may see and the Storyteller's view everything, and changing nothing in the save, while another program plays it; `describe`; and each reason a session cannot start;
  - a streamed call that breaks off, one that falls silent, one that ends in an error event, and none of them tried again once text has arrived;
- (phase 3) `validate --strict` passes on the starter with no warning, and its tests pass. A scripted session zero fills the full sheet. A save made on stage six's starter is carried over to the new one, keeps its character, and has its new traits rated in play;
- (phase 4) both archives pass the script that proves them (section 20), and then everything D-116 lists has passed on the release itself, by hand: the Windows archive unpacked on a machine with no developer tools; the live test's chronicle carried over, and a session of about ten turns on Claude Opus 5.6 played and closed; `LIVE_CHECK.md` parts 1 to 5, and step 8 of part 6; `RELAY_CHECK.md` on Windows, in Edge and one other browser; and the hardware budget of section 3 held on a real machine with one virtual CPU and 512 MB of memory;
- every earlier test still passes on both target platforms, changed only where the new names, format 4, the API's additions or the starter's new data change what it reads.

**Not in stage seven:** the desktop app itself, and the relay's channel for it (D-118); the relay's page showing a player the story from before they joined; search by meaning (D-087); writing entities made in play into an experience's files (D-089); a ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); replaying corrected turns as an evaluation (D-096); a small model that reads each brief (D-119); V5's Disciplines and Predator Types in the starter beyond what it has (D-114); a limit on what a whole chronicle spends (D-112); cancelling a turn; raising the ceiling of a running session; rewriting any turn but the latest; signed releases, an installer, a native package and macOS (D-066); and models from another provider, or run locally, for any role (R-2).

### Stage 8: after the first release

Rests on: D-109; deferred to it: D-087, D-089, D-093, D-094, D-096, D-118, D-119 and D-127.

A home for what has been postponed, planned only when the user says so (D-109). It holds eight entries today: search by meaning in the look-up (D-087); writing entities made in play into an experience's files (D-089); one ruleset shared without copying (D-093); the provider's fallback on refusal (D-094); replaying corrected turns as an evaluation (D-096); the relay's channel for the program that started it, built with the desktop app's hosting stage (D-118); a small model that reads each brief before the narrator does (D-119); and a pause inside a turn, for a player's choice once the dice are seen (D-127).

## 3. Toolchain, platforms and hardware budget

Rests on: R-7, D-022, D-059, D-027, D-061, D-116, D-121, D-123.

The engine is written in C++20 and built with CMake. It targets two platforms:

- **Windows, through MSYS2's UCRT64 environment.** MSYS2 is a software distribution that provides the GCC compiler and Unix-style build tools on Windows; UCRT64 is the variant of it that builds against Windows' current C runtime. This is where the organisation builds. From stage five every Windows program (the engine, the client and the relay) declares UTF-8 as its **active code page** (the character encoding Windows uses for text passed to a program as plain bytes, such as its command line) in an application manifest built into it with MSYS2's resource compiler, `windres` (D-027). Stage five's build confirmed that each program carries exactly one manifest: the linker keeps the engine's own and drops MSYS2's default one (BRIEF-S5-04). So a path in any script, Greek or Japanese as much as French, can be named on the command line. This needs Windows 10 version 1903 (May 2019 Update) or later; on an earlier Windows the declaration is ignored and such names work only within the machine's own code page, as before. The relay needs Windows 10 or later in any case (D-061).
- **Linux**, with GCC 11 or later, or Clang 15 or later. This is where a cheap server runs. Clang 14 is not promised: it builds the engine only against an older C++ standard library, such as libstdc++ 11, and fails inside the headers of libstdc++ 13, the version Ubuntu 24.04 installs by default. (libstdc++ is GCC's standard library, which Clang also uses on Linux.)

macOS and Microsoft's own compiler (MSVC) are not promised; adding either would be a new decision. Every stage must build and pass its tests on both target platforms.

"Lightweight" is defined by a budget that tests can measure:

| Measure | Limit |
|---|---|
| Machine | 1 virtual CPU, 512 MB of RAM |
| Engine resident memory, one session loaded | under 100 MB |
| Engine time per turn, not counting the model call | under 50 ms |
| Relay resident memory, eight players joined (from stage five) | under 50 MB |

The relay (section 19) runs beside the engine on the same machine, so the two together must fit it. The engine's time per turn includes its script runs, each in a fresh Lua state from stage five (section 6). From stage six the chronicle-scale test (section 12) holds the engine to this budget with about 1,000 entities in play, cards and index included; a turn's two model calls, the thinker's and the narrator's, are outside it, as every model call is. Before the first release the budget is also measured on a real machine of this size (D-116); until then it has been measured only on larger ones.

**Where the checks run, from stage seven** (D-121; D-123, item 9). GitHub's standard machines build the engine and run every test on both target platforms, once for each change: on every pull request, and on every change to `main`. They are free for a public repository, which this one has been since 2026-12-22 (section 20).

## 4. Third-party dependencies

Rests on: R-7, D-016, D-020, D-017, D-018, D-061, D-066, D-070, D-116, D-120, D-123.

Every dependency is its own logged decision. So far:

| Dependency | What it does for the engine | Licence (confirmed 2026-11-23) | How it is contained |
|---|---|---|---|
| toml++ | Parses data files, giving line and column for every value | MIT | Vendored single header, included from one source file, hidden behind the engine's loader interface |
| Lua 5.5 | Runs rule logic that data cannot express | MIT | Vendored source, used through its C API behind one wrapper |
| nlohmann/json | Reads and writes JSON for the model API and for saves | MIT | Vendored single header, kept out of the engine's public headers |
| libcurl | Makes the encrypted HTTPS call to the model provider | curl licence (MIT-style) | Not vendored: linked from the operating system on Linux and from the MSYS2 package on Windows. Used only inside the Anthropic backend's source file; no test needs it but those of the backend's own failures (from stage seven, section 12) |
| cpp-httplib (from stage five) | Serves HTTP for the relay: the page, each player's stream of messages and their lines (section 19) | MIT (confirmed 2026-12-14, version 0.70.0) | Vendored single header, used only by the relay and its tests and, from stage seven, by the test that stands in for the provider (section 12), built without its optional TLS and compression support; no engine code includes it. Upstream does not support or test MSYS2 or MinGW, so the first relay brief proved it on the Windows checks, building and streaming under MSYS2 UCRT64 before any other relay brief started (D-061, D-070, BRIEF-S5-02) |

The relay and the client also use the vendored nlohmann/json, and nothing else from `third_party/`. Stage six adds no dependency: cards, the index, the look-up and the narration check are the engine's own code, and search by meaning, which would need one, is deferred (D-087).

Stage seven adds none either. The Windows release carries libcurl's library files and the files they load, each with its licence (D-066, section 20). On Windows the engine uses the MSYS2 build of libcurl that relies on Windows' own security library (the package `curl-winssl`); it is the same library under the same licence, and only the package differs. The packaging brief showed that it finds Windows' certificates; the live check shows that it streams a real reply (D-123, item 10). The engine's own files are under the MIT licence (D-120, section 20).

## 5. Data files

Rests on: R-5, R-6, D-003, D-016.

Everything an experience declares as data is written in TOML, a plain-text configuration format with strict types, comments and multi-line strings. Files are kept flat (little nesting) and small, so that each can belong to one author. The engine reads them through its own loader interface, which reports every problem with the file, line and column, so an authoring agent can correct its own work.

A fragment showing the intended feel (illustrative only; the real layout is decided in D-005):

```toml
# A trait definition in a ruleset
id = "attribute.strength"
label = "Strength"
min = 1
max = 5
```

**V5 check.** V5's sheet is named traits with small whole-number ratings, trackers with boxes, and lists of powers, all of which are flat tables. Long scene text fits multi-line strings.

**Opposite check.** A d20 game's ability scores, skills and equipment lists are the same shapes with different names and ranges. Nothing about the format favours V5.

## 6. Scripting

Rests on: R-4, R-5, D-020, D-025, D-028, D-075, D-083, D-091.

Logic that data cannot express is written in Lua 5.5, a small scripting language designed to be embedded in C and C++ programs. The engine runs scripts in a sandbox: a restricted environment in which a script can do only what the engine allows. Scripts have no access to files, the network, the clock or random numbers. Every die is rolled by the engine and handed to the script, which is what allows a session to be replayed exactly.

**Every run is a fresh start** (from stage five, D-028). A **Lua state** is the whole world one Lua interpreter holds: its global variables, its libraries and its memory. For every run of a script (every applied call to an action), the engine opens a new state, sets up the sandbox in it, runs the script's top level and then its `run` function, and closes the state when the run ends, however it ends. Checking a script without running an action, as `validate` does, also uses a state of its own. Nothing a run does can reach the next, so a resumed session and an uninterrupted one cannot differ through anything a script left behind, and a test case gives the same result whatever ran before it. The cost is opening the sandbox and compiling the script on every run. Stage five's build measured it at 46 to 70 microseconds a run, about 0.1% of the 50 ms a turn may take (section 3).

**Making entities, from stage six** (D-075). A script can make a new entity with `engine.create(kind, name, values)`: `kind` is a kind the schema declares, `name` the second half of its ID, and `values` a table of its values. The engine turns the call into a `create` operation and checks it like any other (section 8): a name already taken, a kind the schema does not declare, or a value that breaks the schema fails the run as a script error, and nothing the run did is applied. This is the route for kinds whose values a rule decides, such as a boon whose grade a script works out; the Storyteller's own route is a built-in tool of the same name (section 10). Every script can call it, whether or not the kind allows the Storyteller to make entities directly.

**Scripts the engine runs with no model, from stage six.** An experience may name an opening action and a closing action, which the engine runs at a session's opening and closing with no model call (section 16, D-083). They are ordinary actions with ordinary scripts, taking no parameters. Cheap **background systems** (the user's fourth principle in `docs/storyteller-lessons.md`: simulate what a person cannot) are scripts of this kind, or of the action that advances an in-game clock: the day's takings at a character's business, say, or the comings and goings of minor characters. Their results are kept as values, for the Storyteller to bring into a scene when it gives someone a want, a need or a barrier (D-091, item 6). The engine knows nothing of clocks or takings: both are pack data and pack scripts.

Lua is untyped, so mistakes appear only when a script runs. The validator (D-011) therefore runs scripts against test cases.

A fragment showing the intended feel (illustrative only; the real engine functions are decided later):

```lua
-- Count successes in a pool of ten-sided dice
function count_successes(dice)
  local n = 0
  for _, d in ipairs(dice) do
    if d >= 6 then n = n + 1 end
  end
  return n
end
```

**V5 check.** A V5 roll is a pool of ten-sided dice in which some dice are Hunger dice and change the meaning of certain results. The engine rolls the pool and passes each die with a tag saying which kind it is; the script decides what the tags mean. The engine knows nothing about Hunger.

**Opposite check.** A d20 check is one twenty-sided die plus a modifier against a target number: a shorter script over the same engine dice call. Nothing here is V5-specific.

**What a fresh state guarantees** (D-028). Two rules that stages one to four left to authors are guarantees from stage five: whatever a run writes to a global or to a top-level local, it is gone before the next run; and whatever a run changes in a library table (`string`, `table`, `math`, `utf8`) or in the strings' metatable (`getmetatable("")`), the next run starts from the libraries as the sandbox sets them up. `engine` stays read-only within a run. A script that relied on keeping something between runs, against the earlier rule, now sees it start afresh each time.

**Rules for script authors** (Kale, 2026-11-23). The sandbox cannot enforce these. Breaking one makes the turns after a resume differ from an uninterrupted session, or makes a test case pass on one run and fail on the next, or on one platform and not the other.

- A script does not depend on the order in which `pairs` or `next` visits a table that holds, or has ever held, a key that is a table, function or userdata (such as `engine`). Such a key is placed by its memory address, which changes from run to run, and it can move every other key in the table, strings and integers included. Addresses themselves are never printed: `tostring` shows a fixed placeholder, and `string.format`'s `%p` is refused.
- A script's results do not depend on the platform (Kale, 2026-11-24): no native `l` or `L` in `string.pack`, `string.unpack` or `string.packsize` (4 bytes on Windows, 8 on Linux), no NaN turned into text, no float through `string.format`'s `%q`, and nothing that depends on the last digits of a maths function's result (`math.exp`, `math.sin`, `math.log`, `^` on non-integers and the like), which each platform's C library computes and which can differ in the last bit. The build takes care of the rest: `%a` and `%A` are refused, and so is `%o` with the `#` flag and a zero precision (`%#.0o`), hex float numerals are read with the C library's `strtod` on both platforms, and `math.log(x, 2)` uses `log2` on both.

**Limits the sandbox enforces** (Kale, 2026-11-24). An `engine.roll` tag is at most 64 bytes, and one run makes at most 1,000 `engine.roll` calls; past either, the run fails as a script error. Metatables are sealed: `setmetatable` installs a private copy of the fields Lua reads from a metatable (its event names, such as `__index` and `__add`, and `__name`, `__tostring`, `__pairs` and `__metatable`), while `getmetatable` still returns what Lua would: the script's own table, or its `__metatable` field. So everything in a metatable is fixed when `setmetatable` runs, apart from the tables it points to. A metatable with `__gc` or `__mode` is refused, so scripts have neither finalizers nor weak tables.

**Known gap.** The instruction limit counts Lua instructions only, not time spent inside the string library, so a backtracking pattern over a long string can run for minutes (Kale, 2026-11-23). It is accepted for stage one.

**V5 check, from stage five.** A V5 action that remembers nothing between calls, such as a check, a Rouse Check or a contest, behaves as before. A V5 power whose effect lasts a scene, such as a Discipline left active, cannot be remembered in a script's variables between runs, and never could be safely: it is a value in the store, such as a list of active powers on the character, which the action's script adds to and later removes from.

**Opposite check, from stage five.** A d20 spell with a duration is the same: a condition in the store, not a variable in the script. A fresh state per run favours no rules system, since every system's lasting state already lives in the store (section 8).

**V5 check, from stage six.** A boon owed in play is made by an action whose script works out its grade from what was done and calls `engine.create("promise", …)` with the words spoken. The Rouse Check on waking is the opening action's script, which rolls a die and raises Hunger on a failure; the closing action's script can advance the night and run the takings at the character's bar. None of this is in the engine.

**Opposite check, from stage six.** A d20 pack's closing action can heal everyone a long rest's worth and advance its own calendar, and an action that summons a creature makes it with `engine.create`. The same two routes and the same no-model actions serve both systems through data alone.

## 7. Experience layout and references

Rests on: R-5, R-6, D-003, D-005, D-019, D-075, D-076, D-081, D-083, D-085, D-086, D-091, D-103, D-104, D-105.

An experience is a directory. Each **entity** (one self-contained piece of content: a trait, a scene, a character, a fact) is one file, and each **domain** (a kind of content with one owner) is one sub-directory.

```
my_experience/
  experience.toml        # name of the experience; owner of each entry at the top level
  lint.toml              # optional, from stage five: the experience's house style (section 18)
  rules/                 # the ruleset: trait definitions, entity schemas, scripts
  setting/
    facts/               # shared facts about the world, one per file
  scenes/
  characters/
  table/                 # optional, from stage six: this table's house rules (D-091, item 7)
```

**IDs come from paths.** `scenes/elysium_gate.toml` has the ID `scene.elysium_gate`, and nothing else can. Two agents working in different directories cannot create the same ID. The cost is that renaming a file changes its ID; the validator reports every reference left dangling, with file and line.

**References are IDs.** Content refers to other content only by ID, never by copying it. A scene that involves a character names `character.marcus`; it does not restate who Marcus is.

**Shared facts live in one place.** Anything about the world that more than one domain relies on (who rules the city, what year it is) is an entity in `setting/facts/`, cited by ID. Agents do not restate facts in their own files, so two files cannot disagree.

**Ownership is a directory.** `experience.toml` records which author owns each directory. An agent changes only files in its own directories and reads the rest. From stage five the owners table names the owner of every entry at the top level, files as well as directories, so `experience.toml` itself has an owner, and the tooling checks that an agent changed only what it owns (section 18, D-019).

**A ruleset shared by copying.** Two experiences can use the same ruleset only by each holding a copy in its own `rules/`, as the two-player example holds the sample's, kept in step by a test. Ownership is per experience: each copy belongs to the owner its own experience names. Sharing one ruleset without copying it is deferred to stage 8 (D-093).

**Entities made in play live in the save** (from stage six, D-075). The experience's files hold what was authored; an entity made during play (section 8) is held in the save, never written back into the files. Writing a played world back into files is deferred to stage 8 (D-089). So the same experience can carry many chronicles, each with its own made world.

**Prose rulings are entities** (from stage six, D-091, item 7). A ruling is an entity of a kind the ruleset declares. Rulings on the system as written sit in `rules/`, rulings on this chronicle's world in `setting/`, and the table's house rules in `table/`, a top-level directory with its own owner, as any top-level entry can have since stage five. Each kind of entity lives in one directory, so a ruleset that keeps rulings in more than one of these places declares a kind for each: the V5 starter has `ruling` in `rules/rulings/` and `house_rule` in `table/house_rules/` (D-103). A ruling names by ID the actions and entities it rules on. From stage seven it names an action by a reference, as it names anything else, and `validate`, a loading save and `engine.create` each check that the action exists (D-105); the V5 starter's rulings do so. Until then it gave an action's ID as a text, such as `"action.check"`, which nothing checked, since a save holds no actions and a reference to one would have stopped the save from loading (D-104). It reaches the Storyteller as a card when the current scene cites it, and by look-up otherwise (section 14). A ruling made in play is an entity made in play, with a value giving its level (the system, the table or the chronicle); it lives in the save and binds like any other fact made in play.

**What `experience.toml` names, from stage six.** Besides its name, `start`, `players`, `storyteller`, `[budget]` and `[owners]`, an experience may name:

```toml
# experience.toml (illustrative only: stage six's keys)
start = "scene.session_zero"
scene = { of = "chronicle.main", value = "scene" }   # where the current scene is kept (D-076)
narrator = """
Write in the second person and the present tense …
"""                                                  # the table's style, for the narrator (D-081)

[session]                    # opening and closing turns (D-083), and session records (D-078)
opening = "action.wake"      # run with no model when a session opens
closing = "action.dawn"      # run with no model when it closes
record = "session_record"    # the kind of entity each session's record is made as

[[status]]                   # the status block (D-085)
label = "Hunger"
of = "player"                # each player's own character
value = "hunger"

[[status]]
label = "Night"
of = "chronicle.main"
value = "date"
```

`scene` names the entity and the reference value that hold the current scene (section 8). An experience that names none keeps one scene for the whole save, its `start`, as before stage six. `storyteller` is the thinker's text from the experience, as it was the Storyteller's; `narrator` is new, and holds the table's style (section 10). An experience without `[session]` has no opening or closing turns and no session records, and plays as before stage six. A status line's `of` is an entity's ID, `player` for each player's own character, or `scene` for the current scene. `validate` checks every one of these keys: each named entity, value, action and kind must exist and fit (a `scene` value must be a reference; an opening or closing action must take no parameters; a record kind must allow the Storyteller to make entities).

**V5 check.** Clans, disciplines and trait definitions sit in `rules/`; the city's power structure sits in `setting/facts/`; each non-player character is one file in `characters/` citing the facts and traits it uses. A secret held by one character is a fact entity that only that character's file cites; who may see it is set by audiences (section 17). From stage six a ruling on how Blood Surge stacks with a Discipline sits in `rules/`, the table's rule that Hunger is always shown sits in `table/`, and the Prince's edict made in play is a ruling of the chronicle's level in the save. The current scene and the night are values on the starter's chronicle entity, and the status block shows Hunger and the night.

**Opposite check.** A d20 dungeon is classes and spells in `rules/`, the region's history in `setting/facts/`, rooms in `scenes/` and monsters in `characters/`. The layout names kinds of content, not V5 concepts. A d20 table's house rule on critical hits sits in `table/`; its current room is the same kind of reference value, and its status block shows hit points and spell slots. Every new key names the pack's own entities, values and actions.

## 8. Game state

Rests on: R-1, R-4, D-005, D-006, D-075, D-076, D-077, D-080, D-091, D-105.

Game state is held in a generic **entity store**: a table of entities, each holding named values. A value is one of five kinds: integer, boolean, text, a reference to another entity, or a list. The engine does not know what the values mean. The **schema** (the declaration of which values each kind of entity has, and their allowed ranges) is part of the ruleset, written in TOML. From stage four each declared value also has an **audience**, which says who may see it (section 17); the store itself is unchanged. From stage seven a reference may also name an action that the ruleset declares (D-105), such as the action a ruling is about; an action holds no values and is never in the store, so the engine checks such a reference against the experience's actions.

State changes only through **operations**. There are four: set a value, adjust an integer by an amount, add to a list, remove from a list. The engine checks every operation against the schema and refuses any that does not fit. Each accepted operation is appended to the **operation log**, an ordered record of every change since the session began. Scripts and the model cannot change state any other way, and scripts cannot invent values the schema does not declare.

**A fifth operation, from stage six: `create`** (D-075). `create` makes a new entity of a kind the schema declares. It gives the kind, a name and some values; the new entity's ID is `<kind>.<name>`, the same form as an authored entity's (D-005), and the name follows section 7's rule for file names (lower-case letters, digits and underscores). Every value given is checked against the kind's schema, and a value not given takes its schema default, as an authored entity's does. The engine refuses a `create` whose kind is not declared, whose ID is already used by a file of the experience or by an entity made earlier in the save, or whose values do not fit. A made entity is logged, saved and replayed like any other change, takes its values' audiences from its kind's schema as an authored entity does (section 17), and from then on is an entity like any other. There are two routes to `create`: a script's `engine.create` (section 6), for kinds whose values a rule decides, and the Storyteller's built-in tool `engine.create` (section 10), offered only for kinds whose schema allows it. Nothing deletes an entity: one that leaves the story is marked by its own values, such as being marked to fade (below). The one exception is a rewrite of the latest turn, which removes what that turn made (section 16).

**Size limits, from stage six** (D-091, item 5). A schema may give a text value a `max_length`, in characters, and a list a `max_items`. The store refuses an operation that would pass either limit, with the reason, as it refuses an integer past its `max`, so the Storyteller must tidy a value rather than let it grow without end.

**The current scene, from stage six** (D-076). The scene being played is a reference value in the store, on an entity the experience provides, which `experience.toml` names (section 7). The pack changes it through an action, or lets the Storyteller set it directly where the schema marks the value as the Storyteller's to write. The engine reads it at the start of each turn. An experience that names no such value keeps the scene it starts on.

**What a schema file says about its kind, from stage six.** A schema file's top level may hold, besides `audience` (section 17), these keys, each naming the experience's own values; and a value's declaration may hold three new keys.

| Key | Where | Meaning |
|---|---|---|
| `creatable = true` | top level | the Storyteller may make entities of this kind with `engine.create` (D-075) |
| `index = "<value>"`, or `index = false` | top level | the text value that gives each entity's line in the index, or no index line at all, so its entities are reached by look-up only (D-077; D-091, item 2). Without the key, the line is the ID alone |
| `pronoun = "<value>"`, `voice = "<value>"` | top level | the values the engine writes first on a card and in the brief's "Present" line (D-091, item 17) |
| `fade = "<value>"` | top level | a boolean value that, once true, takes the entity out of the index (D-091, item 15) |
| `seen_through = "<value>"` | top level | the name of a list value on player characters; a player whose character's list names an entity of this kind also sees its Storyteller-only values (D-080, section 17) |
| `alias = true` | a text value, or a list of texts | the look-up also matches its words (D-091, item 3) |
| `max_length`, `max_items` | a text value; a list | the size limits above |

`validate` checks each: the value named must exist and be of the right kind (a text for `index`, `pronoun` and `voice`, a boolean for `fade`, and for `seen_through` a list of references declared on the schema of every player character's kind).

The log is what the rest of the design leans on: a save is a snapshot plus the log, a replay is the log, and a change proposed by the model is a list of operations to check.

A schema fragment (illustrative only):

```toml
# rules/schema/character.toml
[values.hunger]
kind = "integer"
min = 0
max = 5

[values.health_superficial]
kind = "integer"
min = 0
```

**V5 check.** A Health or Willpower tracker takes two kinds of damage. It is three integers (size, superficial, aggravated), with a script rule for what happens when the tracker is full. Hunger, a resource that rises and falls in play, is one integer from 0 to 5. The engine has no "tracker" type and needs none. From stage six, a Kindred the player meets and names in play becomes a character entity made with `engine.create`, its pronoun, clan and attitude checked like an authored character's; a boon owed is a promise entity, made by an action's script, in the words spoken; the in-game night is a value on the chronicle entity, and so are the promises, secret clocks and rumours the pack declares as kinds of its own, not engine types (D-091, item 6); and a character's notes on another, capped by `max_length`, cannot grow without end. From stage seven a ruling on Blood Surge refers to the check it rules on, `action.check`, as it would to a character, and one that misspells it is refused.

**Opposite check.** A d20 character is hit points, ability scores and a list of conditions in the same store, declared by a different schema. No engine change is needed. A d20 game makes a new innkeeper or a summoned monster through the same `create`, its hit points checked against the monster schema, and an engine calendar would suit V5's nights but not a d20 game's invented calendar, which is why clocks are pack data (D-091, item 6). Nothing in the fifth operation or the new schema keys names a rules system. A d20 ruling on flanking refers to `action.attack` in the same way: the engine checks only that the ruleset declares such an action.

## 9. Saving and loading

Rests on: R-1, D-006, D-007, D-014, D-015, D-044, D-049, D-074, D-075, D-076, D-078, D-081, D-082, D-084, D-090, D-091, D-092, D-105, D-110, D-112, D-113, D-123.

A save is a directory of plain text files:

- a **snapshot**: the whole entity store at one moment, as JSON;
- the **operation log**: one line of JSON per operation, appended as each happens;
- a header recording the save's format number, the experience's name and a **content hash** (a short fingerprint computed from the experience's files);
- from stage two, the running **summary** of turns no longer sent to the model in full, and the session's total of tokens used (section 14, D-012, D-031). Both are kept as further kinds of line in the operation log (`log.jsonl`), not as separate files. A resumed session reads the summary back instead of asking the model again.
- from stage four, the player each turn's line came from, as a field of the line that records it (section 16), and each **whisper** (something the Storyteller tells one player privately, section 17), as a further kind of line in the operation log. A save written this way is **format 2**. The list of player characters is not saved: it is in `experience.toml`, which the content hash covers.
- from stage six, **format 3** (D-091, item 1): the `create` operation and the entities it made, which the snapshot holds beside the authored ones (section 8); each turn's number (section 16); each turn's brief and the thinker's own text, seen by the Storyteller only (section 10, D-081); the opening and closing of each session (section 16, D-083); each correction, and each narration flag as a candidate correction (sections 16 and 17, D-082, D-084); and a line marking a turn as replaced by a rewrite (D-090). Each is a further kind of line in the operation log. The running summary covers the current session only, and a session record is an entity like any other (section 14, D-078). The header still records the scene the save started on; the scene being played is the value in the store that `experience.toml` names, when it names one (section 8, D-076).
- from stage seven, **format 4**, the stage's one change of format (D-092). The operation log gains: each action the engine runs, with its arguments and its result, before the dice it rolled and the operations it applied, so that a roll says what it was for (D-123, item 3), and with the reason in place of the result when its script failed; each model call's tokens by kind, and the model that answered (section 14, D-113); a line that marks a turn as put back, with the reason (section 16, D-110); and a line that marks where a save was carried over (below). Beside the log, a third snapshot, written once, holds the values the experience's files gave when the save was made or carried over. No line records the time of day, since the engine never reads the clock while it plays (section 12).

The snapshot is refreshed after every turn by writing a new file and renaming it over the old one, so a crash mid-write never leaves a half-written snapshot. The rename must replace an existing file on both target platforms, which behaves differently on Windows and is tested there. Each snapshot records the dice generator's state and how many log lines it reflects. Loading reads the snapshot and replays the log lines written after it. If the experience's files have changed since the save was made, the hash will not match and the engine says so instead of guessing.

**Two snapshots, from stage six** (D-084). So that the latest turn can be rewritten, a format-3 save keeps the snapshot from before the latest turn beside the current one: the current one is renamed to the earlier one's name before the new one is renamed into place. A rewrite restores the store and the dice from the earlier snapshot; the log is never cut. The replaced turn's lines stay in the log, after a line that marks them as replaced, so loading skips them and `mythosline corrections` counts them (D-090). A save whose earlier snapshot is further on in the log than its current one has been damaged, and is refused.

One process writes to a save at a time. Group play keeps it so: one `mythosline serve` process plays a session, and every player's lines reach it through its one front-end (D-044), which for players on other machines is the relay (section 19). Concurrent writers are not supported.

**One program per save, from stage seven** (D-123, item 2). In the live test two programs had one save open, and the older one could have written out-of-date state over the newer. From stage seven the engine locks a save for as long as it may write to it, through a lock file inside the save, and a second program that would write to it is refused with a message that says so and a fixed reason (section 15). The operating system holds the lock and lets go of it when the program ends, however it ends, so a crash never leaves a save locked. A command that only reads a save (`chronicle`, `corrections`) takes no lock and works while the save is being played, and `carry` refuses to read a save that another program is playing. On Windows a file cannot be replaced while another program is reading it, so the engine tries a refused replacement again for a short while before it gives up. The lock is for programs on one machine; a save on a network drive may not honour it.

**What the snapshot costs, from stage seven** (D-123, item 6). The whole store is written out after every turn, which took about 40% of a turn's time with 1,000 entities in play (D-102). A measurement showed that turning the store into text is where that time goes, so the engine keeps the text of each entity and makes it again only for the entities a turn changed, at a cost of about 2 MB of memory at that size; the file is the same either way.

A stage-four engine refuses a save in format 1, made before stage four, with a message that names its format. A format-1 save records no player for its turns, and stage four changes the sample's files, so the content hash would refuse the sample's format-1 saves in any case. A stage-six engine refuses a format-2 save the same way. A stage-seven engine does not play a format-3 save either, but its message names the command that carries it over (below); formats 1 and 2 cannot be carried, since no chronicle was kept in them. A save in a format newer than the engine knows is refused with a message that says a newer version made it.

**Carrying a save over, from stage seven** (D-092). The content hash still refuses a save once any file of its experience changes (D-007), so that a stray edit never changes a chronicle by itself. To go on with the changed files, the user runs `mythosline carry` (section 13). It reads the old save and the experience as it now stands, and writes a new save in a directory of its own. The old save is only read, and stays as a way back. The same command is the way from an older save format to the newest, whether or not a file has changed.

The new save is made up like this:

- a value that nothing in play ever changed takes what the files now say;
- a value changed in play keeps what play made of it, a list counting as one value. If the files' own starting value has changed too, the report says so;
- an entity made in play is kept, and a value that its kind has gained since takes its schema default;
- the story goes on as it was: every turn, whisper, correction and flag, the summary, the position of the dice, the tokens used, and whether a session is open.

What counts as changed in play is read from the operation log: any operation on a value, whether a script's or the Storyteller's, that no rewrite or put-back undid. So the experience's author has nothing to supply. A value the files now declare as a reference, and that the save holds as a text, is read as a reference when it names something that exists, which is how a ruling made in play before stage seven keeps the actions it names (section 7).

**What does not fit.** A value from play that the files no longer allow (its name is gone, it is outside its range or over its length, or it refers to something that no longer exists) is left out, and what the files or the schema give takes its place. Every one is reported. Some things a chronicle cannot do without, and if one is missing the command says so and writes nothing: the player character of any line in the story, and of any whisper or correction that still stands; the kind of an entity made in play; that entity's ID, if a file now uses it; a scene to play in, when neither the save nor the files name one that exists (a scene that has gone is otherwise left out like any value, and play goes on in the one the files name); and any value that has nothing to take its place. The author mends the files and runs the command again. Without `--to`, the command only prints its report.

```
$ mythosline carry my_experience --from saves/veronica --to saves/veronica_2
kept: character.player.hunger: 3 from play; the files now start it at 2, not 1
left out: character.player.blood_surge: 'blood_surge' is not a value of 'character'
carried over to saves/veronica_2: 41 values changed in play, 14 entities made in play; 1 left out
```

**Limits of a carried save.** Its latest turn cannot be rewritten (section 16), because the state before that turn belongs to the old files; it can still be corrected, and the first new turn can be rewritten as usual. A format-3 save did not keep the files' starting values, so for one of those the report names every value changed in play that differs from what the files now say, without knowing which of them the files changed. Files cannot be changed under a running session: the engine reads them once, when it starts. From the first release on, each version of the engine carries over the saves of the version before it (D-123, item 12).

**V5 check and opposite check.** Saving works on the store and the log, which carry no knowledge of any rules system, so a V5 session and a d20 session save identically. From stage six a V5 chronicle's made Kindred and a d20 campaign's made innkeeper are both entities in the snapshot, and a rewritten Rouse Check and a rewritten attack roll are both marked the same way in the log. From stage seven a V5 character made on a sheet of three skills is carried over to one with the full list, keeping the Hunger and the damage that play gave them and taking the new skills' defaults, and a d20 character is carried over to a ruleset that has added a saving throw in the same way: the command compares names, kinds and limits, and knows what none of them means. In both, the log says that five ten-sided dice were `action.check`, or that a twenty-sided one was `action.attack`, and with what arguments.

## 10. What the engine decides and what the model decides

Rests on: R-1, R-4, D-020, D-006, D-008, D-014, D-029, D-075, D-077, D-081, D-091, D-097, D-101, D-110, D-111, D-123.

The engine decides everything that must be exact: dice, rules and every change to state. The model (the Storyteller) decides what cannot be exact: narration, and the judgement of what a situation calls for.

The model can affect the game in one way only: a **tool call**, a structured request that the model returns instead of, or alongside, text. Each tool call invokes an **action**: a named operation declared by the ruleset, with typed parameters and a Lua function.

**Two calls a turn, from stage six** (D-081). Each turn is played by the model in two roles. The **thinker** is the Storyteller as stages one to five had it: it reads the context, calls actions and tools, and decides what happens. The **narrator** writes what the players read, from a **brief** that the thinker hands over, and calls no tools. A turn runs like this:

1. The engine sends the thinker the context (section 14) and the tools available.
2. The thinker replies with tool calls, and with text that no player sees.
3. For each tool call, the engine checks the arguments against the action's declared parameters. If they do not fit, the call is rejected and the reason is returned to the thinker, which may try again up to a retry limit.
4. For an accepted call, the engine rolls any dice the action needs, runs the action's Lua, checks the resulting operations against the schema (section 8), applies them and appends them to the operation log.
5. The engine returns the outcome to the thinker, which may call again. Steps 2 to 5 repeat until the thinker hands over its brief through the built-in tool `engine.narrate`.
6. The engine writes the brief: its own lines first, then the thinker's fields (below).
7. The engine calls the narrator with the brief. The narrator's reply, streamed to the players as it arrives, is the turn's narration.

Before stage six, one model played both parts: it narrated in the same replies that made its tool calls, and steps 6 and 7 did not exist.

The model never rolls dice and never writes state directly. Every change is checked twice: once against the action's parameters and once against the schema. A ruleset may mark particular values as directly writable by the Storyteller, for judgements that have no rule, such as a character's attitude to the player; those writes are still operations, checked against the schema and logged.

Besides the ruleset's actions, the engine offers the thinker tools of its own, which run no script and are not actions: `engine.set_value`, for those direct writes; from stage four `engine.whisper`, through which the Storyteller tells one player something privately (section 17); and from stage six three more. `engine.create` makes an entity of a kind whose schema allows it (section 8, D-075), taking `kind`, `name` and `values`. `engine.look` returns cards and changes nothing (section 14, D-077). `engine.narrate` hands over the brief and ends the thinker's part of the turn (D-081). Each is checked like any other call, and a rejected call counts towards the retry limit, except a look-up, which changes nothing (D-091, item 3).

The cost of this design is several exchanges with the model in a busy turn, and from stage six one more call, the narrator's, in every turn. Players wait through the thinker's whole part of the turn, its tool calls included, before the first narrated word arrives; how long that is has still to be measured (D-081's facts to verify).

**The brief** (D-081; D-091, item 16). `engine.narrate` takes the thinker's notes in fixed fields:

| Parameter | Kind | Meaning |
|---|---|---|
| `beat` | text | what happens, in notes rather than prose; required |
| `spoken` | list of texts | each line spoken, as "Name says: …", with what it means and any key phrase to use word for word |
| `subtext` | text | what lies under the surface, the only place the narrator may draw an interpretation from |
| `never` | list of texts | what the narration must never do or say |

The engine writes the brief's first lines itself, from the store and the turn, so that no model restates what the store already holds exactly: **Scene**, the current scene's ID and the value its schema names as its index line; **Present**, every present entity (section 14), the player characters included, whose kind's schema names a pronoun or a voice, with that pronoun and voice (one with no pronoun is shown with none); **Player**, the player's line, beginning with their character's ID when there are two or more player characters; and **Results**, each action applied in the turn, with its ID and the result its script returned, as JSON, exactly as the `action` message carries it (D-101). From stage seven Results holds only the actions that every player may see (D-111): narration is heard by the whole table, so a roll that is hidden from any player (section 17) stays out of the narrator's sight. The thinker has every result, and decides what of a hidden one shows. The thinker's fields follow under the headings Beat, Spoken, Subtext and Never. `engine.narrate` is handled after every other call in its reply, and once it is accepted the thinker is not called again in that turn. A thinker that ends a reply with no tool call and no brief is asked once more, within the turn's limit of model calls; if it still hands over none, the turn ends with a notice of kind `no_brief` and no narration, and the actions already applied stand (D-029). From stage seven a turn that ends because a call to the model failed is different: it is put back (section 16, D-110). The turn's limit of 8 model calls counts the thinker's calls; the narrator's call, like a summary call, is outside it. Claude Opus 5.5, Claude Opus 5.6 and Claude Fable 5.2 all refuse a request that forces the model to call a particular tool (Anthropic's documentation, checked on 2026-12-14 and, for Claude Opus 5.6, on 2026-12-22), so the engine cannot simply insist on `engine.narrate`.

**The narrator** calls no tools and sees only what the brief gives it (section 14). Its built-in instructions hold the rules the model tests found to work: spoken words in double quotes; interpretation only where Subtext gives it; nothing added that the brief does not give, no loyalty, debt, past, knowledge or want; and the player's character never made to speak, act or feel. From stage seven they also ask for plain text, with no marks for bold or italic type, headings or lists, since narration is plain text to every front-end (section 15; D-123, item 4). The experience's `narrator` text, the table's style (person, tense, spelling, how a beat ends), follows them (section 7). The thinker's own text is never passed on to the narrator or to any player. The brief and the thinker's text are saved, seen by the Storyteller only (section 9); the window of recent turns carries what the players saw, their lines and the narration (section 14).

**What the engine's instructions say, and what the experience's say** (D-091, item 10). The engine's built-in instructions describe only the engine's own mechanisms: cards and the look-up, secrets and whispers, the brief, the opening and closing turns, and corrections. From stage seven they also tell the thinker what a brief must never hold: words, choices or feelings for a player's character, or any secret that the players' characters do not know (D-111). How to run the game is the experience's: naming who is present when a scene opens, recording an oath in the words spoken and asking before a beat breaks one, giving every newly named person a card at once, and a test of a good beat (what the player wants, what they need, and the barriers between them) go in the `storyteller` text, where a table can change them without rebuilding the engine; the narrator's style goes in the `narrator` text.

An action declaration (illustrative only):

```toml
# rules/actions/check.toml
script = "check.lua"

[params.pool]
kind = "list"        # IDs of the traits whose ratings form the dice pool

[params.difficulty]
kind = "integer"
min = 1
```

**V5 check.** A V5 check is an action taking the traits that form the pool and a difficulty. The engine rolls ten-sided dice, tagging as many as the character's Hunger as Hunger dice; the script counts successes and decides whether the Hunger dice turned a result into something worse. Social conflict is another action whose script reduces a Willpower tracker. Raising Hunger after using a power is a third. The model chooses when a check is called for and what the difficulty is; it cannot choose the result. From stage six the brief's Results line for that check reads like `action.check: {"bestial":false,"critical":false,"difficulty":2,"hunger":[6,4],"messy":false,"normal":[7,2,9],"passed":true,"successes":3,"total_failure":false}`, the script's result as the engine sends it in the `action` message (D-101); its Present line reads like `character.marcus (he; clipped, formal)`; and the narrator, which never sees Marcus's allegiance, cannot let it slip unless the thinker writes it into Subtext. From stage seven a roll to notice someone following the coterie, which no player sees, has no Results line at all, so a failure cannot show in the prose; the thinker, who knows that it failed, writes a beat in which nothing seems wrong.

**Opposite check.** A d20 ruleset declares an attack action (one twenty-sided die plus a modifier against a target number) and a damage action that lowers hit points. The turn sequence above is unchanged; only the declared actions differ. Its brief's Results line gives the attack roll against armour class from that ruleset's script result, and its Present line the pronoun and voice values its own schema names. The two roles, the brief's fields and the engine's lines carry no knowledge of any rules system. A d20 game's secret Perception check stays out of Results by the same audience, and its attack roll, which everyone sees, stays in.

## 11. The model interface

Rests on: R-2, D-008, D-009, D-017, D-018, D-029, D-032, D-041, D-079, D-081, D-091, D-097, D-099, D-110, D-113.

The engine talks to a model through one small interface. From stage three (D-041) it reads:

```cpp
// Called with each piece of a reply's text as it arrives, before complete() returns.
using TextFunction = std::function<void(std::string_view piece)>;

struct ModelBackend {
    virtual ~ModelBackend() = default;
    // `on_text` may be empty, and then nothing is streamed. Either way the whole reply is returned.
    virtual Response complete(const Request&, const TextFunction& on_text) = 0;
};
```

A `Request` holds the system text (standing instructions to the model and, from stage two, the rest of the unchanging material, section 14), the conversation so far (text, tool calls and tool results), the definitions of the available tools, and a limit on the length of the reply. `ModelBackend` does not change in stage six, and `Request` changes in one way: a tool's definition may carry the JSON schema of its whole input, which `engine.create`'s values and `engine.look`'s choice of `id` or `words` need, since a list of parameters can describe neither (D-099). A `Response` holds the model's text and tool calls, the reason it stopped, and the number of **tokens** used (tokens are the units of text a model provider counts and charges by). From stage seven it also says how many of the tokens sent were read from a cache and how many were written to one (section 14), and which model answered (D-113); a backend with no cache reports none. The reason for stopping is one of: finished, wants tool calls answered, hit the length limit, paused, or refused. The engine treats a pause by calling again, and a refusal by telling the player the Storyteller could not continue and dropping the refused reply, which changes nothing. Calls applied earlier in the same turn stay applied and logged (D-029), so a turn is not all or nothing, and a front-end must not assume it is. From stage seven a call that fails, rather than being refused, puts the whole turn back (section 16, D-110).

**Streaming.** To **stream** a reply is to pass its text on piece by piece as the provider produces it, instead of all at once at the end. The call still blocks until the whole reply has arrived and still returns the whole `Response`, so everything that works from the whole reply (tool calls, token counts, the save, the summary, the budget) works as in stage two. The text function is the only addition. It receives the text of the reply's text blocks only, never reasoning or tool calls; the pieces of one reply, joined in order, are exactly its text; each piece is whole UTF-8 characters; and the backend calls it on the calling thread before `complete` returns. It is a parameter that may be empty rather than an argument with a default value, because a default argument on a virtual function is chosen by the caller's static type and not by the backend. The session passes a function only for the calls whose text is narration, and only when a front-end is listening (section 15): from stage six, the narrator's call alone. The thinker's calls are never streamed, since no player sees their text, and a summary call is never streamed, since its text is the summary. When a reply is refused, or the backend fails part-way through it, some of its text may already have been passed on; the session then tells the front-end to discard that reply's text.

Stage one has two backends:

- the **Anthropic backend**, which turns a `Request` into a call to Anthropic's Messages API over HTTPS and turns the reply back into a `Response`. JSON handling and libcurl are confined to it. From stage three, when it is given a text function, it asks the provider to stream the reply as **server-sent events** (a standard way for a web server to send a series of small messages over one open response) and builds the `Response` from the events as they arrive: text passed on as it comes, tool-call arguments and reasoning blocks pieced together, the input and cache token figures from the opening event, summed into the whole prompt as in stage two (D-032), and the stop reason and output figure from the closing events. Input and cache figures come from the opening event and are replaced by any figure a later event carries. A reasoning block that arrives whole, with no pieces, is kept as it arrived. When it is given none, it makes the same whole-reply request as in stage two. A failure part-way, whether the connection drops or the provider sends an error event, throws `ModelError` like any other failure, and so does a stream that ends without its closing event. libcurl already passes data on as it arrives, so streaming needs no new dependency;
- the **scripted backend**, which returns canned replies read from a file, in order. It needs no network and costs nothing, and it is what tests use. From stage three, when it is given a text function, it passes each canned text block on in pieces, split after each space, so that tests see streaming exactly and repeatably; the `Response` it returns is unchanged.

**Known gap.** A call that fails part-way returns no `Response`, so whatever the provider charges for it is not added to the session's total of tokens. This was already true of a call that failed without streaming, and it is accepted as part of D-031's small margin.

**When a call is tried again.** The Anthropic backend tries a call three times in all when the provider says it is busy or failing, or when no connection can be made. Once any of a streamed reply's text has arrived, it does not try again, since players may have read it. A call that breaks off, or that is silent for 120 seconds, fails. What the engine does with a turn whose call has failed is in section 16.

**A backend for each role, from stage six** (D-081; D-091, item 11). The session holds one backend object for each of three **roles**: the thinker, the narrator and the summary. Each is configured, when the program starts, with its own model, its own **effort** (a setting by which the provider's newer models trade depth of reasoning against the tokens it costs) and its own limit on the length of a reply (section 13). So the interface does not change (R-2), and a test gives each role a scripted backend of its own (section 12). The experience names no model: which model runs is the host's choice, made with their key, their costs and their account's data retention in view. The defaults are Claude Opus 5.5 at `medium` effort for the thinker and the summary, which is how a turn ran before stage six, and Claude Opus 5.5 at `low` for the narrator, the setting the model tests found best. From stage seven the default model for every role is Claude Opus 5.6, at the same efforts (D-097); any role can be given Claude Opus 5.5 again on the command line. The Anthropic backend sets `effort` on every request, so no model runs at a level nobody chose. The default limit on a reply rises from 4,096 tokens to 16,000 for the thinker and the narrator, because these models always reason before they answer, and the reasoning counts against the limit; a summary's stays at 1,024. How often 16,000 still cuts a reply short is counted by the live check (D-091's facts to verify). A summary run on a different model from the thinker cannot read the thinker's cached system text, since a cache belongs to one model; and one run at a different effort from the thinker's may not be able to either (D-102).

**What Claude Opus 5.6 asks for** (D-097; Anthropic's migration guide, read on 2026-12-22). Three of its rules matter here. It is offered only to an account that keeps requests for 30 days, unless the provider has agreed otherwise. It refuses a request in which an earlier part of a conversation that holds its reasoning has been changed. And it always reasons before it answers, which counts against the limit on a reply. The engine is built for the last two already (above and below), but no live call has shown it, and if either of the first two fails, every call is refused. So a live session on Claude Opus 5.6 comes before the release (D-116).

**Within a turn, the thinker's request only grows** (D-079). The engine builds a turn's request once and only appends to it within the turn: the thinker's replies, reasoning blocks unchanged, and the tool results. Earlier turns go back as plain text, with no reasoning. That is the shape Anthropic's documentation asks for when reasoning blocks are sent back, where a request whose earlier part has changed may be refused. That the engine passes this check is likely, from the code, but no live call has yet shown it (D-079's facts to verify); and it must be shown before any role runs on Claude Fable 5.2, which always refuses a failing request (D-081), and from stage seven on Claude Opus 5.6, which does too and is the default (D-097).

Nothing that only one provider has appears in the interface. How and when to cache is no part of it, and from stage seven it carries only the counts of cached tokens, which any provider with a cache reports. Caching is handled inside the Anthropic backend (D-032, section 14): it marks the system text and tool definitions as cacheable on its own, and adds the cached tokens into the tokens used that it reports. From stage six it also marks a second cache point at the end of the window of recent turns, which it finds from the shape of the request: the last message before the newest player message (D-079).

**V5 check and opposite check.** The interface carries text and tool calls and knows nothing of any rules system. Streamed text is narration, whatever the ruleset. The three roles and their models are set by the host, not by the ruleset, so a V5 table and a d20 table choose them the same way.

## 12. Determinism and testing

Rests on: R-6, D-020, D-006, D-009, D-010, D-014, D-015, D-041, D-042, D-047, D-081, D-083, D-084, D-086, D-091, D-101, D-106, D-110, D-116, D-123.

A run is **deterministic** when the same inputs always produce the same result. The engine has three sources of input, and each can be fixed:

- **Dice.** The engine has its own small random number generator (PCG32, an established algorithm of about twenty lines), not the standard library's, whose results differ between compilers. Given a **seed** (a starting number), it produces the same dice on every machine, and the stage-one tests check this on both target platforms. A test may instead supply an explicit list of dice, used in order. Every roll is written to the operation log.
- **The model.** The scripted backend (section 11) returns canned replies from a file. From stage six each role has its own scripted backend and its own queue of canned replies (section 11).
- **The players.** A test supplies the players' inputs as text and, when the experience has more than one player character, which player each comes from (section 16).

Nothing else may influence a turn. The engine's turn logic never reads the clock or any other outside source, and scripts cannot (section 6).

Streaming (section 11) does not touch determinism. The pieces are for showing; everything the engine decides is taken from the whole reply, so a session ends in the same state whether or not its text was streamed, and however the pieces were split.

A **test case** is a TOML file holding the player's inputs, the model's canned replies (including their tool calls), a seed or a dice list, and the state expected at the end. Running it costs nothing and needs no network. A live session can also be captured into a test case as a starting point.

A test case (illustrative only):

```toml
# scenes/tests/gate_guard.toml
start = "scene.elysium_gate"
dice = [8, 3, 1, 10]          # used in order by any roll

[[turn]]
player = "I try to talk my way past the guard."
model = [
  { call = "action.check", args = { pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
  { text = "The guard hesitates, then steps aside." },
]

[expect]
"character.player.hunger" = 2
```

From stage three, the same test case can also be played through the front-end API by `mythosline serve --scripted` (section 13), and it must end on the same state digest there as under `mythosline test`. The API is tested with files of message lines sent to `mythosline serve --scripted` and the lines expected back (section 15); the scripted backend's fixed way of splitting text into pieces keeps those files exact.

From stage four, a test case's canned replies may call `engine.whisper` like any other tool, and what each player is sent is tested the same way, through `mythosline serve --scripted` with files of message lines, which hold one copy of each message per player who may see it (sections 15 and 17).

**Test cases from stage six** (D-081, D-083, D-084; D-091, item 14). A turn's `model` holds the thinker's canned replies, which end with a call to `engine.narrate`, and a new key, `narrator`, holds the narrator's canned reply; a summary call's reply stays under `summary`, as in stage two. A turn may instead be a correction, with `correct` naming a turn and a note, followed by the replay's canned replies when the correction rewrites the latest turn; or a closing, with `close = true`. An experience with opening turns gives the opening's canned replies in an `[opening]` table; a test case that closes a session and plays on gives the next opening's canned replies in the turn after the closing, marked `open = true` (D-101). A rewrite rewinds the dice to the turn's start, so in a test case with a list of dice the list's position is rewound too, and the replay draws the same dice in the same order (D-084).

```toml
# a stage-six turn, then a correction that rewrites it (illustrative only)
[[turn]]
player = "I show Marcus the Prince's seal and ask to be let through."
model = [
  { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
  { call = "engine.narrate", args = { beat = "Marcus studies the seal and steps aside.", spoken = ["Marcus says: Go on in. Mind the stairs. (grudging; he dislikes the Prince's errand-runners)"] } },
]
narrator = "Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\""

[[turn]]
correct = { turn = 1, note = "Marcus is hostile tonight; the difficulty should have been 4." }
model = [
  { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 4 } },
  { call = "engine.narrate", args = { beat = "Marcus reads the seal and does not move." } },
]
narrator = "Marcus reads the seal twice, hands the letter back, and does not move."
```

Every sample test case with scripted turns changes in stage six, since its final canned reply becomes a call to `engine.narrate` with a `narrator` reply beside it: 14 files across the two samples and the acceptance tests, mechanically. What each test checks does not change.

**Test cases from stage seven** (D-110). A canned reply may be a failure: `{ fail = "timed out" }`, in `model`, `narrator` or `summary`, makes that call fail with that reason, as an unreachable provider would. A turn may be `retry = true`, which plays the turn that was put back again (section 16) with the canned replies given beside it. The dice of a put-back turn are drawn again, so a list of dice is rewound, as a rewrite rewinds it.

```toml
# a turn the model never answered, then the same turn played again (illustrative only)
[[turn]]
player = "I show Marcus the Prince's seal and ask to be let through."
model = [
  { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
  { fail = "timed out" },
]

[[turn]]
retry = true
model = [
  { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
  { call = "engine.narrate", args = { beat = "Marcus studies the seal and steps aside." } },
]
narrator = "Marcus turns the letter over, studies the seal, and steps aside."
```

**A stand-in for the provider, from stage seven** (D-116). Four ways in which a streamed call can go wrong had no test, since each needs a fault on the network (D-047): a stream that breaks off, one that falls silent, one that ends in an error event, and the rule that none of them is tried again once text has arrived. A test now runs the Anthropic backend against a small web server on the local machine, built from cpp-httplib (section 4), which behaves in each of these ways, with the 120-second limit set to a second or two. It uses no key and no network beyond the local machine.

**The chronicle-scale test** (D-091, item 14). A test generates an experience of about 1,000 entities, on the scale of the chronicle behind `docs/storyteller-lessons.md`, and plays it through a long scripted session that moves between scenes, makes entities, looks entities up and folds the window into the summary. It shows that the engine's estimate of every call stays within the budget of section 14, with no margin, and that the engine stays within the hardware budget of section 3, on both target platforms, with no network. It also measures each request actually sent by the same rule, a third of its bytes, and allows a request at most 1% past the budget: the small overshoot that section 14 allows for what a turn's own calls add after the estimate (D-106). The Storyteller's behaviour itself, which only a live model can show, is checked by hand in `LIVE_CHECK.md` part 6, run by the user with an API key; no key is connected for the build. From stage seven the scripted backend keeps a count of the requests it was sent in place of the requests themselves, which filled most of the memory this test used: 96 MB of the 100 MB allowed (D-123, item 6). The limits do not change.

**V5 check.** An explicit dice list lets an author test the rare V5 outcomes directly, such as a failed roll in which a Hunger die shows a 1, without searching for a seed that produces it. From stage six, a correction can be tested the same way: a check made against the wrong difficulty, then rewritten against the right one, with the same Hunger die showing the same 1. From stage seven a Rouse Check in a turn whose narrator never answered is tested the same way: put back, Hunger as it was, and the same die when it is played again.

**Opposite check.** A d20 test is the same file with twenty-sided results in the dice list and a different action in the canned reply. A rewritten attack roll replays the same d20 result against a corrected armour class, through the same keys, and a put-back attack roll is drawn again as the same number.

## 13. Validator and command-line tooling

Rests on: R-6, D-003, D-020, D-005, D-006, D-008, D-010, D-011, D-013, D-014, D-015, D-042, D-019, D-026, D-060, D-067, D-081, D-083, D-084, D-091, D-092, D-110, D-112, D-113, D-117, D-123.

One command-line program, `mythosline`, carries all tooling (D-067, D-117). It has eleven subcommands, the fourth from stage three, the fifth and sixth from stage five, the seventh from stage six and the last four from stage seven:

- **`validate <experience>`** checks an experience without running it. It parses every file; checks every value against the schema; resolves every reference to an existing ID; loads every script; and checks that each action's script matches the parameters the action declares. From stage four it also checks the list of player characters (section 16), every audience, and every action's `owner` (section 17). From stage five it builds what it can when some files have problems, printing notes for the checks it could not make; it gives warnings, which `--strict` turns into failures; and it checks an experience's rule file and applies it (section 18).
- **`test <experience>`** runs every test case (section 12) and reports which passed.
- **`play <experience>`** is the stage-one text console: one player, typing at a terminal. From stage four it plays only an experience with one player character (section 16); `serve` plays any. From stage six two typed commands join `/quit`: `/close` asks for the session's closing turn, and `/correct [turn] <note>` corrects a turn, the latest when no number is given (section 16). From stage seven `play` prints each roll the player may see, in the form the text client uses, such as `[action.check: normal 6 10 9; hunger 3]`, and nothing of one they may not (D-123, item 1); and `/retry` plays again a turn that was put back (section 16).
- **`serve <experience>`** runs one session for a front-end through the API in section 15, against the Anthropic backend, with the same options as `play` (`--save`, `--seed`, `--model`, `--context-tokens`, `--session-tokens`); like `play`, it needs `--save`. With `--scripted <test case>` it runs the session on the test case's canned replies instead, with no network and no API key (D-042). Either way, `--stats` writes the peak memory and the slowest turn to standard error when the session ends, so that tests can hold `serve` to the hardware budget in section 3 (D-047).
- **`snapshot <experience>`** (from stage five) writes a list of every file in the experience with its hash, for `owns --since` to compare against (section 18).
- **`owns <experience> --as <owner>`** (from stage five) reports every changed path outside one owner's part of the experience, taking the changed paths from standard input or, with `--since <snapshot>`, working them out itself (section 18). It refuses to check while `experience.toml` has any problem, including a `start` or `players` left dangling because another agent renamed a scene or a character.
- **`corrections <save>`** (from stage six, D-084) lists every correction recorded in a save, by turn: who made it, its note, and whether it rewrote the turn; and every narration flag, marked as a candidate correction (section 17). It changes nothing.
- **`carry <experience> --from <save> [--to <new save>]`** (from stage seven, D-092) carries a save over to the experience's files as they now stand, and from format 3 to format 4 (section 9). It prints one line for each thing it kept against a changed file, left out or found missing, and then a count. It exits with code 0 when nothing is missing, and has then written the new save if `--to` names one, which must not exist or must be an empty directory, and may not be inside the old save; and with code 1, having written nothing, otherwise.
- **`chronicle <experience> <save> [--as <player> | --storyteller]`** (from stage seven, D-113) reads a save without playing it, and writes what one viewer may see of it, story included, as messages of the front-end API (section 15). `--as` names a player character and can be left out when there is only one; `--storyteller` gives the Storyteller's view, which hides nothing (section 17). It needs no key, rolls no die, calls no model and changes nothing in the save.
- **`describe <experience>`** (from stage seven, D-113) writes a description of the experience's values as one JSON object: for each kind, its values in the order its schema file declares them, each with its type, limits, default and audience, and whether the Storyteller may set it (section 15).
- **`check-key`** (from stage seven, D-113) asks the provider whether it accepts the key in `ANTHROPIC_API_KEY`, and whether that key may use the models that `--model` names, or the default ones. It asks for each model's description, which should cost no tokens (D-113's fact to verify). It prints one line that begins with `accepted`, `refused` or `unreachable`, with the provider's reason after it, and exits with code 0 only for the first. It cannot tell whether the account keeps requests for as long as a model asks (section 11).

Each of the three programs also takes `--version`, which prints its version, and `mythosline --version` the protocol and save format numbers as well (section 20).

**Choosing models for each role, from stage six** (D-091, item 11). `play` and `serve` take `--model`, `--effort` and `--reply-tokens`, each either for every role (`--model claude-opus-5-5`) or for one role named before an equals sign (`--model thinker=claude-fable-5-2`, `--effort narrator=low`); a role named twice, or a role that does not exist (the roles are `thinker`, `narrator` and `summary`), is a mistake on the command line. They are refused alongside `--scripted`, as `--model` is.

**Scripted serving.** `mythosline serve <experience> --scripted <test case>` reads the test case as `mythosline test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `mythosline test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:

- the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `mythosline test` applies them;
- a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
- `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them, and from stage six so are `--effort` and `--reply-tokens`;
- from stage six each role's canned replies are queued separately, in file order: the thinker's from `model`, the narrator's from `narrator`, and the summary's from `summary` (section 12);
- once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), so that from stage seven the turn is put back (section 16), and once an explicit dice list runs out, the session ends with an error.

Every problem is printed as `file:line:column: message`. The program exits with code zero only if there were no problems, so another program or agent can rely on it. The option `--only <directory>` limits the report to files in one directory, so an agent can check its own part while other agents' parts are mid-edit. From stage five, a file with problems in another directory no longer stops the agent's own scripts being checked, and `validate` also prints notes and warnings, each marked as such (section 18).

```
$ mythosline validate my_experience --only scenes
scenes/elysium_gate.toml:14:9: unknown reference 'character.marcuss'
1 problem
```

Test cases live in a `tests/` sub-directory of each domain (`scenes/tests/`, `rules/tests/`), so the agent that owns a domain owns its tests.

Checking that an agent changed only the files it owns, and style linting, were deferred to stage five (D-019) and are described in section 18. From stage six `validate` also checks stage six's keys in `experience.toml` (section 7) and in schema files (section 8), and gives two more warnings (section 18).

**How the design answers the parallel-authoring questions (R-6):**

| Question | Answer | Section |
|---|---|---|
| How is an experience split so agents stay in their own files? | One entity per file, one directory per domain, one owner per entry at the top level | 7 |
| How do references stay valid when another part changes? | References are path-derived IDs; `validate` reports every dangling one | 7, 13 |
| Where do shared facts live? | `setting/facts/`, cited by ID and never restated | 7 |
| How does an agent check its own work without a human? | `validate --only` (which still checks the agent's part when another part is broken) and `test`, with fixed dice and scripted model replies | 12, 13, 18 |
| How does an agent show it stayed in its own files? | `mythosline owns`, given the agent's changes or a snapshot taken before it began | 18 |
| How does an experience hold its agents to one style? | The fixed warnings and the experience's own `lint.toml`, with `validate --strict` | 18 |

**V5 check and opposite check.** The validator checks files against whatever schema and actions the ruleset declares; it has no knowledge of any rules system. The commands of stage seven are the same: `describe` lists Hunger, or armour class, as an integer with its limits, and `carry` compares what one set of files declares with what another does.

## 14. Context and cost

Rests on: R-2, R-7, D-014, D-015, D-031, D-032, D-035, D-077, D-078, D-079, D-081, D-082, D-083, D-084, D-091, D-092, D-099, D-101, D-110, D-112, D-113, D-123.

The **context** is everything the engine sends the model in one call: standing instructions, the tools the model may call, and the story so far. A model accepts only so much context per call, and every token in it is paid for on every call, so a long chronicle cannot simply send everything. This section describes how the engine keeps the context within a **budget** (a limit, counted in tokens) without letting anything exact slip.

Until stage six every call carried every entity as it stood when the session began, and a snapshot of what had changed since (D-034). That does not scale: the chronicle behind `docs/storyteller-lessons.md` reached about 1.2 million tokens of record, more than the model's whole window of 1 million and twenty times the default budget. From stage six each call carries in full only who is present, a one-line index of everything else, and a tool with which the Storyteller looks up the rest (D-077, which replaced D-034). The window of recent turns and the summary carry over from stage two, with the summary now covering one session (D-078, which replaced D-012).

**Cards** (D-077; D-091, items 4 and 17). A **card** is one entity written out by the engine from the store: its ID, then the pronoun and voice its kind's schema names (section 8), then every other value, with the values that only the Storyteller sees gathered at the end under one heading, "Storyteller only", rather than marked line by line (D-082). A value seen only by its owner is marked with whose it is, as in stage four (section 17). A card also lists the IDs of the entities that cite it, such as the promises that name a person, so that they are one look-up away. Cards are written from the store each time, so they are always exact; the model never writes one.

**Who is present.** Each turn's context carries the cards of: the current scene (section 8); every entity the scene references directly, through a reference value or a list of references (the characters present, the facts it cites, the rulings that apply); and every player character, wherever they are. What counts as present is therefore the experience's data, not the engine's judgement: a scene that wants someone present names them.

**The index** (D-077; D-091, item 2). Every other entity is one line of the **index**: its ID and, where its kind's schema names one, its index line, cut to 120 characters. A kind that its schema leaves out of the index (`index = false`), and an entity marked to fade (below), are reached by look-up only. The index as it stood when the session began is in the system text, where it is cached; entities made since are listed in the part sent fresh each turn.

**The look-up** (D-077; D-091, item 3). `engine.look` is a built-in tool that changes nothing. Given `id`, it returns that entity's card; given `words`, it returns the cards of the entities whose ID, index line or alias values (section 8) contain every one of the words as a whole word, ignoring case for unaccented Latin letters. It returns at most 20 cards, then "and N more". When nothing matches, it says "nothing found under: " and the words, never that the thing does not exist, since an empty search is not proof (lesson 6 of `docs/storyteller-lessons.md`). A look-up is not an applied call: it sends the players nothing and does not count towards the retry limit, though the model call that reads its result counts within the turn's limit of 8 model calls, which is unchanged. Search by meaning is deferred to stage 8 (D-087).

**Keep, or let fade** (D-091, item 15). Nothing made in play is deleted, since once it exists in the story it is so. In the closing turn (section 16) the Storyteller reviews the entities made in that session and marks those not worth carrying forward, through the boolean value their kind's schema names as `fade`. A marked entity leaves the index, so it no longer costs every call, and is still found by look-up.

**Layered memory** (D-078). The engine remembers a chronicle in four layers:

1. values in the store, exact, written out by the engine on cards;
2. the cards of entities made and changed in play (section 8), carried while their entity is present and found by look-up otherwise;
3. one **session record** for each session: an entity of the kind `experience.toml` names, which the Storyteller makes with `engine.create` in the session's closing turn, from the running summary; it is then indexed and found by look-up like any other entity;
4. a running **summary** of the current session's turns that have left the window. It starts empty at each session's opening.

The opening turn of a session carries the card of the last session record. An experience without `[session]` has no session records, and its summary, as before stage six, covers the whole save. Until phase 4 of stage six builds sessions, the whole save counts as one session begun when the save was made (D-099).

**The window at an opening** (D-101). When the summary starts empty at a session's opening, the window of recent turns empties with it, so that the last session's turns are never folded into the new session's summary; the last session reaches the new one through its record's card. When the summary is kept, because the last closing made no record, the window is kept too.

**The layout** (D-079). The engine assembles each call of the thinker in a fixed order, from the material that never changes to the material that changes every turn:

1. **The system text, cached.** The engine's standing instructions to the thinker (section 10); the experience's `storyteller` text; and the index as it stood when the session began. The tools (the experience's actions and the engine's built-in tools) are sent beside it and cached with it. From stage four the engine's part names the player characters and says how to keep a secret (sections 16 and 17).
2. **The window, cached.** The recent turns, word for word: each player's line, beginning with the ID of the player character who spoke it when there are two or more (section 16), and the narration the players read. The Anthropic backend marks a second cache point at the end of the window (section 11).
3. **The part sent fresh each turn**, in the newest player message: the cards of the scene, of who is present and of every player character; the index lines of the entities made since the session began; the running summary, and in the opening turn the last session record; the whispers made in the turns still in the window, each naming its player (section 17); any correction or narration flag that the Storyteller has not yet been told of (sections 16 and 17); and last, the player's new line.

The context is assembled once at the start of a turn and stays the same for every call within it. Outcomes during the turn reach the thinker through tool results, as in stage one (section 10), and so do a look-up's cards. Earlier turns go back as plain text, without the model's reasoning (section 11). Because the fresh part comes after the window, the window is read from the cache on every call after the first, across turns and within one; the fresh part, now the larger, is never cached.

The narrator's call carries none of this: only the narrator's standing instructions, the experience's `narrator` text and the brief (section 10, D-081). A summary call carries the summary so far and the turns being folded.

**The window and the summary.** The recent turns form a **window**: a run of turns kept word for word. When adding the next turn would take the context past its budget, the engine makes one extra model call that folds the oldest turns in the window into the summary, then drops them from the window. The summary is kept in the save (section 9), so a resumed session reads it back rather than asking the model again, and replay stays exact. The engine cannot check the summary's wording, so it is never a source of exact facts: anything a ruleset needs to be exact is a value in the store and reaches the model on a card. The standing instructions say that cards win wherever the summary disagrees with them. When turns are folded, their whispers are folded with them, and the model is asked to say who heard each. No player is ever sent the summary, so it may hold what one player alone has learned (section 17); a session record's values take their audiences from its kind's schema like any other entity's.

**Measuring size.** The engine does not count tokens itself. Each `Response` already reports the tokens the call used (section 11). The engine takes the last reported figure and adds a cautious estimate for the text added since, such as the new player input, a third of its bytes in tokens. When that passes the budget, it folds old turns into the summary before sending. A call can therefore overshoot the budget by a small margin; there is no hard guarantee. Folding also stops once the estimate is at most three quarters of the budget and only then adds the new summary, so the estimate after folding ends above the budget if one fold grows the summary by more than a quarter of the budget, which cannot happen at the default of 60,000 tokens with summaries capped at 1,024 tokens but can near the smallest budget allowed, 1,000 tokens. This needs no tokeniser (the provider's own rule for splitting text into tokens) and no second call to the provider. The scripted backend reports token counts too, so a test of the budget is repeatable with no network. A look-up's cards arrive within the turn, after its context was measured, so a turn with many look-ups can overshoot further; the turn's limit of model calls bounds it.

**The two budget numbers.** An experience sets two numbers in `experience.toml`. The engine has defaults for both, 60,000 tokens per call (D-035, kept for stage six by D-091, item 13, since calls should shrink with cards rather than grow) and no ceiling per session, and either can be overridden when the program is started:

- a **context budget per call**: when the context would pass it, old turns are folded into the summary;
- an optional **ceiling on tokens per session**: when the session's total reaches it, the engine stops calling the model, tells the player that the session's model budget is spent, and leaves the save intact so the session can be continued later with a higher ceiling. The total counts every call, the narrator's and summary calls included, and is kept in the save so that the ceiling still holds after a resume.

**What the ceiling counts, from stage seven** (D-112). The ceiling is there to stop a fault that calls the model over and over, and a fault happens within one session. So for an experience with sessions the count is of one session: it starts at nothing with each opening (section 16) and holds across a resume as long as that session is open. The calls of a turn that was put back or rewritten count like any other. The closing turn may pass the ceiling, so that a session's record is always made; the turn's own limit of 8 model calls still bounds it. The save also keeps the whole chronicle's total, for information: nothing limits it. An experience without sessions keeps the rule above, with the whole save as its one session. Until stage seven the engine counted the whole save for every experience, and the live test's chronicle had used 68% of the starter's 2,000,000 tokens by its third night, though most of them were cached ones, which cost a twentieth as much (D-108).

```toml
# experience.toml (illustrative only; the key names are settled in the stage-two brief)
[budget]
context_tokens = 60000      # per call: past this, the oldest turns are folded into the summary
session_tokens = 2000000    # optional: past this, the engine stops calling the model
```

**Caching.** **Prompt caching** is a provider feature: when the start of a request (its **prefix**) is identical to an earlier request's, the provider can reuse its work on that part and charge less for it. Because the layout puts the unchanging material first, the start of every request in a session is the same. The Anthropic backend marks two cache points on its own: one at the end of the system text and the tool definitions (D-032), and from stage six one at the end of the window (D-079). The model interface does not change, and the scripted backend does nothing. Cached tokens are reported separately by the provider, so the Anthropic backend adds them into the tokens used that it reports, and the measurement above stays the size of the whole context. A cache lasts five minutes unless it is read again; whether that survives the pauses at a real table is measured by the live check, and the one-hour lifetime was looked at in stage seven and not taken, since writing to it costs about as much as the lapses it would save (D-095). The provider's own compaction and context editing, both in beta, are not used: the engine keeps its own fold, since it rebuilds every call from the save (D-091, item 12).

**Tokens by kind, from stage seven** (D-113). The provider charges differently for four kinds of token: **fresh** (sent, and not read from a cache), **cached** (sent, and read from one), **written** (sent, and stored for next time) and **output** (the model's reply, its reasoning included). The engine records all four for every call, with the role that made it and the model that answered (section 9), and tells front-ends the same for each turn (section 15). It keeps no prices, which change and belong to the provider, so a front-end that shows a cost works it out from prices the user gives it. The budget and the ceiling still count every kind alike.

**V5 check.** At Elysium's gate the scene references Marcus and the fact of the Prince's seal, so Marcus's card, with his attitude and allegiance under "Storyteller only", and the fact's card are in every call while the coterie is at the gate. Once the scene moves to the Prince's court, Marcus is one line of the index, found by `engine.look` with `words = ["gatekeeper"]` if the schema marks his epithet as an alias. A character's Hunger, the superficial and aggravated damage on their Health and Willpower, and resources that rise and fall are values on the player characters' cards, so they reach the model exactly every turn, however long ago they last changed. A boon owed to Marcus, made in play as a promise entity in the words spoken, is listed on Marcus's card as citing him, and its own card is one look-up away. The session record of the night it was struck names it, and the next session's summary starts empty. Whether the player knows the Prince's secret is a value, the character's list of known facts, so it stays exact on the player character's card; only the story around it lives in the summary. In group play, what one player learned in a whisper lives in the summary once its turn is folded, and no player sees the summary. A V5 night is one session, so its ceiling starts afresh each dusk.

**Opposite check.** A d20 game uses the same mechanism through data alone. A dungeon room references its monsters, traps and treasure, so their cards are in the call while the party is in the room, and the next room's are found by look-up. Hit points, spell slots and conditions are values on cards; the quest-giver's promise is an entity of the d20 pack's own promise kind; and a campaign's session records are entities of its own record kind. What is present, which value gives an index line, which values are aliases and which kind holds session records are all the experience's data. The layout, the cards, the index, the look-up, the window, the summary and the two budget numbers know nothing of any rules system, and neither do the four kinds of token.

## 15. The front-end API

Rests on: R-1, R-3, R-7, D-006, D-011, D-013, D-014, D-015, D-029, D-031, D-041, D-042, D-043, D-044, D-050, D-051, D-049, D-065, D-075, D-080, D-082, D-083, D-084, D-085, D-090, D-091, D-092, D-101, D-110, D-112, D-113, D-123.

A front-end shows the game to a player and passes on what the player types; it is outside the engine (R-1). The **API** (application programming interface) is the agreed set of messages through which a front-end runs a session. Stage three's API needs no network code and no new dependency. Stage four adds group play on the same transport: every message is addressed to one player and filtered by what that player may see (D-014, D-044); that is version 2 of the message set. Stage six makes it version 3 (D-091, item 1): two new messages from the front-end, `correct` and `close`; new messages for a session's opening and closing, for corrections and for narration flags; a number on every turn; and status lines. Stage seven adds one message from the front-end, `retry`, some fields, and two commands that write messages of the same kind without playing. It leaves the version at 3, since a front-end that ignores what it does not know, as every front-end must, still plays a session (D-123, item 8).

**Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).

- Messages are UTF-8. The engine ends every line with a line feed alone, on both platforms (on Windows it writes its standard output in binary mode, so that no carriage return is added), and it accepts a carriage return before the line feed in what it reads.
- Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it, and from protocol 2 it must also ignore message types it does not know.
- The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
- Standard output carries messages and nothing else. Standard error carries text for people only; a front-end may show it or discard it. It holds the problems that stop a session from starting, and two things written when a session that started ends: the `Model use:` line that `play` also prints, giving the model calls and tokens of a session that ran against the Anthropic backend and made a call, and then the `--stats` figures, if asked for (section 13, D-047).
- The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends, so lines from several players are played one at a time in the order they arrive (D-015). A turn cannot be cancelled.
- The messages do not depend on the transport, so the relay (section 19), which speaks HTTP to players, carries the same messages unchanged.

**One session per process.** `mythosline serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. In group play that one front-end carries every player's lines to the engine and hands each player the messages addressed to them (D-044): the text client does so for players at one terminal (D-051), and from stage five the relay does for players on other machines (section 19). The engine cannot tell who typed a line, so it trusts the front-end to name the right player (section 16). The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, sends no more messages, and exits with code 0. A failure that stops the session ends it with code 1. A front-end that stops reading, or goes away, does not stop the turns it has already sent: the engine plays and saves them to their end, a message it cannot write is not a failure, and against the Anthropic backend those turns still make their model calls (D-047).

**Addressed messages.** From stage four, every message from the engine except `error` is for one player, its **viewer**, named in its `viewer` field by the ID of that player's character (section 16). A message that several players may see is sent once to each of them: the copies are identical but for `viewer`, and they are sent one after another, in the order of the experience's list of player characters. A message that no player may see is not sent at all; section 17 says who may see which. With one player character, every message is addressed to that one player, so a front-end written for protocol 1 that ignores what it does not know, as the stage-three client does, still plays a solo session. An `error` is for the front-end itself and names no viewer.

**Messages from the front-end.** There is one, from stage six three, and from stage seven four.

| Type | Fields | Meaning |
|---|---|---|
| `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |
| `correct` | `player`, `turn`, `note` | From stage six: the player named by `player` corrects turn number `turn`, for the reason `note` (section 16, D-084). `player` may be left out as for `turn` |
| `close` | none | From stage six: close the session, with its closing turn when the experience has one (section 16, D-083) |
| `retry` | none | From stage seven: play again the turn that was put back (section 16, D-110) |

A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on. So is a `correct` whose `player` is wrong in the same ways, whose `turn` is not the number of a turn already played, or whose `note` is missing, not a string, or empty once spaces are trimmed. A front-end decides who may send `close`; the engine cannot tell. From stage seven a `retry` is refused in the same way when no turn is waiting to be played again, and so is every other message while a session's opening is waiting, since nothing can be played before it.

**Every line gets one answer** (stated from stage five, D-065; the engine has behaved so since stage four). The engine reads the front-end's lines in order, and answers each line it reads, before it reads the next, with exactly one of two things: one `error` of kind `bad_message`, or one `turn_start`, sent to every player (one copy each, one after another), which begins the turn that plays the line. From stage six the second is one of four messages, each sent to every player: `turn_start` for a `turn`; `correction` or `turn_replaced` for a `correct`, as it is recorded or begins a rewrite; and `closing` for a `close`. From stage seven a `retry` is answered by the message that begins the turn it plays again: `turn_start`, `opening` or `closing`. The only exceptions are a failure that ends the session, and the end of a session after its closing, after which nothing more is answered. So a front-end that keeps the lines it sent in order knows which line each `bad_message` refuses, although the `error` names no player; the relay relies on this to return each refusal to the player whose line it was (section 19). A session's opening turn (section 16) answers no line: it is played after `ready` and `state` and before any line is read, and begins with `opening`. So the `opening` that follows `ready`, which `ready` announces, answers no line, and any later one answers a `retry`.

**Messages from the engine.** Each message but `error` also has `viewer`, as above.

| Type | When | Fields |
|---|---|---|
| `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four, 3 from stage six), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest`; from stage six also `turn` (the number of the latest turn played, 0 if none) and `status`; from stage seven also `opening` (true when the session's opening turn follows, before any line is read) and `waiting` (the turn that was put back and not yet played again, or `null`; it is `null` when that turn is the opening, since `opening` says so) |
| `state` | once, straight after `ready`; from stage six also after every rewrite, and from stage seven after a turn that is put back | `entities`: every value the viewer may see, by entity ID and value name |
| `opening` | from stage six, when a session's opening turn begins: once, unless it is put back and played again | `turn` |
| `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played); from stage six `turn` |
| `correction` | from stage six, when a correction is recorded without a rewrite | `turn`, `by` (the player who made it), `note` |
| `turn_replaced` | from stage six, when a rewrite of the latest turn begins | `turn`, `by`, `note`, `player`, `text` (whose line the turn played, and the line) |
| `closing` | from stage six, when the session closes: once, unless its closing turn is put back and played again | `turn` (the closing turn's number, or `null` when the experience has no closing turn) |
| `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
| `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
| `discard` | when a reply whose text was sent is dropped | `reply` |
| `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
| `whisper` | when the Storyteller whispers to the viewer | `text` |
| `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
| `notice` | when the engine has something to tell the players | `kind`, `text` |
| `turn_end` | once, when the turn is over | `narration`, `budget`, `digest`; from stage six `turn` and `status`; from stage seven also `put_back` (true when the turn was put back), `usage` (the tokens the turn used, by kind) and `flags` (how many `flag` messages follow) |
| `flag` | from stage six, after a turn's narration, when the narration check flags a word | `turn`, `kind` (`possible_leak` or `unrecorded`), `words` |
| `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text`; from stage seven also `reason`, when the session cannot start |

The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. From stage seven `used` counts what the ceiling counts, one session of an experience that has sessions, and a fourth field, `total`, gives the whole save's tokens (section 14, D-112). `digest` is the **state digest** that `mythosline test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed, and it is 3 from stage six, which adds the messages above and can send `state` more than once.

**Turn numbers, from stage six.** Every turn has a number, counting from 1 across the whole save: the turns that play players' lines, and the opening and closing turns. `opening`, `turn_start`, `turn_replaced`, `closing` and `turn_end` carry it, and `ready` carries the latest, so that a front-end can name a turn in a `correct`. From stage seven a turn that is put back gives its number up, and the next turn played takes it, whether it is the same turn again or another (section 16).

**Tokens by kind, from stage seven** (D-113). `usage`, on every `turn_end`, is a list with one object for each role and model that the turn called: `role` (`thinker`, `narrator` or `summary`), `model` (the model that answered, as the backend names it), `calls`, and four counts of tokens, `fresh`, `cached`, `written` and `output` (section 14). A turn that called no model sends an empty list. It is the same for every player.

**Status lines, from stage six** (D-085). `ready` and every `turn_end` carry `status`: the viewer's own status lines, in the order `experience.toml` lists them (section 7), each an object with `label` and `text`. A line's text is its value turned to text as the state feed would write it: an integer in digits, a boolean as `yes` or `no`, text and references as they are, and a list's items joined by commas. A line whose value the viewer may not see is left out of their copy (section 17). The engine builds the lines from the store, so they cannot drift, and the Storyteller is told not to write a status block of its own. An experience that lists no status lines sends an empty list.

**How a turn reads on the wire.**

- The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
- If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
- Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
- `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. From stage six it is the narrator's reply. A front-end that showed the pieces as they arrived can replace them with it. From stage seven narration is stated to be plain text: a front-end shows it as it is, and reads no formatting marks in it. The narrator is told to write none, and the engine takes none out if some slip through (D-123, item 4).
- When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
- Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
- A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
- When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `mythosline serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made. From stage six the same holds for an opening or closing turn: its action still runs, since it needs no model, and the turn is recorded with no narration. From stage seven that is no longer so for either: the count starts at nothing with the opening, and the closing turn may pass the ceiling (section 14, D-112).
- From stage six, narration comes from the narrator's call alone (section 10): `text` messages carry the narrator's reply, numbered as the turn's model calls are, after the thinker's calls. The thinker's own text is never sent. `action`, `change` and `whisper` messages arrive while the thinker plays, before the first piece of narration.
- From stage six, an opening turn begins with `opening` and a closing turn with `closing`, in place of `turn_start`; each is then read like any other turn, ending with `turn_end`. After a closing turn's `turn_end`, or straight after `closing` for an experience with no closing turn, the engine ends the session as when its input closes. From stage seven, a closing turn that is put back ends nothing: the session is still open, and the engine goes on reading lines.
- From stage six, a correction that rewrites the latest turn begins with `turn_replaced`, in place of `turn_start`, then sends the replayed turn's messages as for any turn, ending with `turn_end`, whose `narration` replaces the replaced turn's, and then a fresh `state` for each player (D-090). How a front-end shows the replaced narration, struck through or removed, is its own affair. A rewrite that cannot finish sends a `discard` for any narration it had sent, a `notice` of kind `rewrite_failed`, a `turn_end` holding the original narration, and a fresh `state`, which then shows the original turn's state.
- From stage seven, a turn that is put back (section 16, D-110) sends a `discard` for any narration it had sent, the `notice` of kind `model_unreachable` that says why, a `turn_end` with `"put_back": true` and an empty `narration`, whose `digest` and `status` are those of the state before the turn, and then a fresh `state` for each player. The front-end then offers to play it again, with `retry`, or lets the player send something else.
- From stage six, after a turn's `turn_end` the engine checks its narration (section 17), and sends one `flag` for each kind of word it found, if any. From stage seven it checks before it sends `turn_end`, whose `flags` says how many follow, so that a front-end need not wait to see whether one comes. Nothing is held back for it: the narration has already been sent.

**Notice kinds.** A front-end decides what to do by `kind`; the `text` is for showing and may be reworded. Kinds may be added later, and a front-end shows the text of a kind it does not know.

| Kind | Sent when | Text today |
|---|---|---|
| `refused` | the model refused; its reply is dropped | The Storyteller could not continue this turn. |
| `cut_short` | a reply hit the length limit; its text is kept | The Storyteller's reply was cut short. |
| `model_unreachable` | a model call failed | The Storyteller could not be reached: (the reason) |
| `too_many_rejected` | more of the model's calls were rejected than the retry limit allows | Too many of the Storyteller's requests were refused; the turn has ended. |
| `too_many_calls` | the turn reached its limit of model calls | The Storyteller made too many requests in one turn; the turn has ended. |
| `summary_failed` | the summary call failed, was refused or gave no text | The story so far could not be summarised; earlier turns are sent in full this turn. |
| `budget_spent` | the session's ceiling stopped a call | The session's model budget is spent: the Storyteller cannot be called again until the budget is raised. |
| `no_brief` | from stage six: the thinker handed over no brief, even when asked again; the turn ends without narration | The Storyteller could not finish this turn. |
| `rewrite_failed` | from stage six: a rewrite of the latest turn could not finish; the original turn stands, and the correction is recorded | The turn could not be replayed; it stands as it was, and the correction is recorded. |

**The state feed.** `state` and `change` let a front-end show a live character sheet. Values are written as plain JSON: an integer as a number, a boolean as `true` or `false`, text and references as strings, and a list as an array. In stage three the feed was **provisional** (D-043): unfiltered, showing everything, including values the Storyteller keeps from the player. From stage four it is filtered (D-014): each viewer's `state` holds every value that viewer may see, leaving out any entity with none, and each `change` goes only to the players who may see its value (section 17). It is no longer provisional, and its shape is now covered by `protocol`. Nothing sends the whole state any more; a developer who wants it reads the save, which is plain text (section 9), or from stage seven asks `chronicle` for the Storyteller's view (below).

From stage six: an entity made in play (section 8) reaches each player as one `change` for each of its values that player may see, in the order its schema declares them, so a front-end learns of a new entity from a `change` naming an ID it has not seen; a value that a player comes to see through a list (section 17) reaches that player as a `change` when an `add` puts the entity into the list, and in their next `state` when a `set` replaces the whole list (D-101); and after a rewrite each player's fresh `state` replaces what their front-end holds (D-090).

**Narration flags, from stage six** (D-082). A `flag` is for whoever runs the session, not for the players, so like `error` it names no viewer and goes to the front-end itself: kind `possible_leak` lists words found in a value that only the Storyteller sees and nowhere a player may see; kind `unrecorded` lists names, numbers and dates found nowhere in the store, the brief or the players' own lines (section 17). The text client shows a flag marked as for the host; the relay writes it to its log and its standard error, and to no seat (section 19). Every flag is also recorded against its turn as a candidate correction (section 9) and named to the Storyteller in the next turn (section 14).

**Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.

**Why a session cannot start, from stage seven** (D-113). An `error` of kind `failed` sent in place of `ready` carries a `reason`, one fixed word for a front-end to act on, beside its `text` for people. `chronicle` gives the same reasons in the same way, but for `save_open`, `no_key` and `test_case`, which it can never meet.

| Reason | Given when | What helps |
|---|---|---|
| `experience` | the experience has problems, or is not there | the problems, on standard error |
| `experience_changed` | the experience's files have changed since the save was made | `carry` (section 9) |
| `save_older` | the save is in an older format | `carry` |
| `save_newer` | the save is in a newer format than the engine knows | a newer version of the engine |
| `save_open` | another program has the save open | ending that program |
| `save_unreadable` | the save is damaged, or is not a save | another copy of it |
| `no_key` | no API key is set | setting one |
| `test_case` | the test case given to `--scripted` is not there, has problems or cannot be served | the problems, on standard error |
| `other` | anything else | the text |

Reasons may be added later, and a front-end treats one it does not know as `other`. A key that the provider refuses does not stop a session from starting, because `serve` does not ask; `check-key` does (section 13).

**Reading a chronicle, from stage seven** (D-113). `mythosline chronicle` (section 13) hands over a saved chronicle to one viewer, on its standard output, in messages of the shapes above, so that a front-end draws a story read back as it draws one being played. A front-end uses it to show a finished chronicle, or to show the story so far before it continues a save with `serve`. The messages are, in this order:

1. one `chronicle`, with `protocol`, `viewer`, `experience`, `players`, `scene`, `turn` (the latest turn's number), `session_open`, `waiting`, `record` (the kind of entity that session records are, or `null`), `budget`, `usage` (as on a `turn_end`, but for the whole save) and `status`;
2. one `state`, with every value the viewer may see. Cards and session records are among them, since each is an entity in the store;
3. the story, turn by turn, each turn as it now stands: `opening`, `turn_start` or `closing`; the `action` and `whisper` messages the viewer may see; and a `turn_end` with only `turn` and `narration`. A `correction` stands after the turn during which it was made. A turn that was put back is left out, and so is what a rewrite replaced.

The Storyteller's view (section 17) has the word `storyteller` as its `viewer`, holds every value, every action and every whisper, with a `player` field to say who heard it, and adds the narration flags as `flag` messages. The narrator's briefs and the thinker's own text stay in the save's files. An action's audience is judged by the experience's files, which is why the save must match them, and a save that does not is refused as `serve` refuses it. A roll saved before format 4 does not say which action it was for, so neither view shows it.

**Describing an experience's values, from stage seven** (D-113). `mythosline describe` writes one JSON object, from which a front-end can draw a character sheet for any ruleset without reading its files:

```json
{"experience":"V5 Starter","players":["character.player"],"kinds":[
  {"kind":"character","pronoun":"pronoun","voice":"voice","values":[
    {"name":"clan","type":"text","default":"","audience":"owner","storyteller":false},
    {"name":"hunger","type":"integer","min":0,"max":5,"audience":"everyone","storyteller":false}]}]}
```

The example is cut short. Kinds are in byte order of their names, and each kind's values in the order its schema file declares them. A limit or a default that the schema does not give is left out, and so is a list's `items` for any other type. It describes what values there are, never what they hold, so it gives away the name of a hidden value but not its contents, to somebody who has the experience's files in any case.

**An example.** The stage-one scene played with `mythosline serve examples/v5_sample --scripted examples/v5_sample/scenes/tests/gate_guard.toml` (illustrative only: → is from the front-end, ← from the engine, and "…" marks what is left out). The sample has one player character, `character.player`, so every message is addressed to that player and the `turn` need not name its player. The test case's three canned replies are a check, a direct write and the narration, so the narration is reply 3; its replies report no tokens, so `used` stays 0, and the sample sets a ceiling of 2,000,000 tokens per session. The engine writes the keys of a script's `result` in alphabetical order. Marcus's attitude is seen by the Storyteller only (section 17), so `state` leaves it out, and the direct write that changes it sends the player nothing.

```
← {"type":"ready","viewer":"character.player","protocol":2,"experience":"V5 Sample: The Elysium Gate","scene":"scene.elysium_gate","continued":false,"players":["character.player"],"budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
← {"type":"state","viewer":"character.player","entities":{"character.marcus":{"hunger":1,…},"character.player":{"hunger":2,…},…}}
→ {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"turn_start","viewer":"character.player","player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"action","viewer":"character.player","name":"action.check","args":{"character":"character.player","pool":["attribute.charisma","skill.persuasion"],"difficulty":2},"result":{"difficulty":2,"hunger":[6,4],"normal":[7,2,9],"passed":true,"successes":3},"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
← {"type":"text","viewer":"character.player","reply":3,"text":"Marcus "}
← {"type":"text","viewer":"character.player","reply":3,"text":"turns "}
← …
← {"type":"turn_end","viewer":"character.player","narration":"Marcus turns the letter over, studies the seal, and steps aside. \"Go on in. Mind the stairs.\"","budget":{"used":0,"ceiling":2000000,"spent":false},"digest":"…"}
```

A reply refused part-way, and a turn stopped by the ceiling, read like this (the `turn_start` of each is left out):

```
← {"type":"text","viewer":"character.player","reply":1,"text":"You "}
← {"type":"discard","viewer":"character.player","reply":1}
← {"type":"notice","viewer":"character.player","kind":"refused","text":"The Storyteller could not continue this turn."}
← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":41250,"ceiling":null,"spent":false},"digest":"…"}

← {"type":"notice","viewer":"character.player","kind":"budget_spent","text":"The session's model budget is spent: the Storyteller cannot be called again until the budget is raised."}
← {"type":"turn_end","viewer":"character.player","narration":"","budget":{"used":70412,"ceiling":70000,"spent":true},"digest":"…"}
```

From stage six, a correction of the latest turn in the solo sample reads like this (illustrative only: the turn's check is replayed with the same dice against the right difficulty, so it fails this time; the thinker's two calls are replies 1 and 2, so the narration is reply 3):

```
→ {"type":"correct","turn":1,"note":"Marcus is hostile tonight; the difficulty should have been 4."}
← {"type":"turn_replaced","viewer":"character.player","turn":1,"by":"character.player","note":"Marcus is hostile tonight; the difficulty should have been 4.","player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"action","viewer":"character.player","name":"action.check","args":{"character":"character.player","pool":["attribute.charisma","skill.persuasion"],"difficulty":4},"result":{"difficulty":4,"hunger":[6,4],"normal":[7,2,9],"passed":false,"successes":3},"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
← {"type":"text","viewer":"character.player","reply":3,"text":"Marcus "}
← …
← {"type":"turn_end","viewer":"character.player","turn":1,"narration":"Marcus reads the seal twice, hands the letter back, and does not move.","status":[{"label":"Hunger","text":"2"}],"budget":{…},"digest":"…"}
← {"type":"state","viewer":"character.player","entities":{"character.player":{"hunger":2,…},…}}
```

From stage seven, a turn that the model never answered, and its `retry`, read like this (illustrative only: the check was made before the thinker's second call failed, and it is made again with the same dice):

```
→ {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"turn_start","viewer":"character.player","turn":1,"player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"action","viewer":"character.player","name":"action.check",…,"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
← {"type":"notice","viewer":"character.player","kind":"model_unreachable","text":"The Storyteller could not be reached: timed out"}
← {"type":"turn_end","viewer":"character.player","turn":1,"narration":"","budget":{"used":9120,"ceiling":2000000,"spent":false,"total":9120},"digest":"…","put_back":true,"usage":[{"role":"thinker","model":"claude-opus-5-6","calls":1,"fresh":2210,"cached":0,"written":6480,"output":430}],"flags":0,"status":[…]}
← {"type":"state","viewer":"character.player","entities":{…}}
→ {"type":"retry"}
← {"type":"turn_start","viewer":"character.player","turn":1,"player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
← {"type":"action","viewer":"character.player","name":"action.check",…,"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
← …
```

A turn in a two-player experience whose player characters are Wren and Ash, in that order. Ash uses a power of heightened senses, an action seen by its owner (section 17); the Storyteller's second reply whispers what Ash perceives, and its third narrates for both:

```
→ {"type":"turn","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"turn_start","viewer":"character.wren","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"turn_start","viewer":"character.ash","player":"character.ash","text":"I let my senses open and study the gatekeeper."}
← {"type":"action","viewer":"character.ash","name":"action.sense","args":{"character":"character.ash","difficulty":3},"result":{"passed":true,…},"rolls":[…]}
← {"type":"whisper","viewer":"character.ash","text":"Under his calm, Marcus is afraid, and not of you: his eyes keep going to the door behind him."}
← {"type":"text","viewer":"character.wren","reply":3,"text":"Ash "}
← {"type":"text","viewer":"character.ash","reply":3,"text":"Ash "}
← …
← {"type":"turn_end","viewer":"character.wren","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
← {"type":"turn_end","viewer":"character.ash","narration":"Ash studies the gatekeeper for a long moment, and says nothing.","budget":{…},"digest":"…"}
```

**Inside the engine.** `serve` is the console's counterpart: where `play` reads typed lines and prints text, `serve` reads and writes messages, and both drive the same `Session`. To report a turn as it happens, `Session::play_turn` takes an optional **listener**, a set of functions the session calls as the turn proceeds: a summary call starting, a piece of text with its reply number, a reply discarded, an action applied, an operation applied, and a notice. `play` and `mythosline test` pass none and behave as before. Each notice in `TurnResult` gains its kind beside its text, and the session reports the ceiling in force, so that neither the console nor the API has to work it out again from the options and the game. From stage four `play_turn` also takes the player whose line it is, and the listener gains a function for a whisper. From stage six the session also plays opening, closing and rewritten turns, the listener gains functions for each of those, for a correction recorded and for a flag, and each turn's result carries its number and the status lines. From stage seven the session can play a put-back turn again, and a turn's result says whether it was put back, and gives its tokens by kind. `serve` makes each viewer's copy of every message, filtering what the listener reports by audience (section 17) between the session and its output; the session itself filters nothing. The API adds no dependency and no thread, so `mythosline serve` runs a session within the same footprint as `play` (section 3).

**What the API does not do yet.** It serves one front-end per engine process, which carries every player's lines (D-044); players on other machines join through the relay, a program outside the engine that is that one front-end for them (section 19). It cannot cancel a turn, raise the ceiling of a running session, or rewrite any turn but the latest (D-084). The relay does not use `chronicle`, so a player who joins a continued session through a browser does not see the story from before it.

**V5 check.** A V5 check reaches the front-end as one `action` message. Its `rolls` hold the normal dice and the Hunger dice as two rolls with different tags, and its `result` holds whatever the sample ruleset's script returned, such as `"messy": true` when a critical has a ten on a Hunger die, or `"bestial": true` when a failed check has a Hunger die showing 1. Damage of two kinds is two values on the character, so `action.damage` is followed by a `change` to `health_superficial` and, once the tracker has no empty box left, to `health_aggravated`; Hunger rising after `action.rouse` is a `change` to `hunger`; a social conflict is an `action.contest` with its rolls and result, followed by `change` messages for the Willpower damage it marked. The engine names none of these: the tags, the result's fields and the value names all come from the ruleset. From stage four a secret, such as a character's clan, reaches only the player who owns it, and a roll that no player may see sends no `action` at all (section 17). From stage six the status block shows each player their own character's Hunger and the night; a Kindred named in play arrives as `change` messages for the values the players may see, her name and pronoun, and not her Generation if the schema keeps that for the Storyteller; and a Rouse Check made against the wrong rule is corrected and replayed with the same die. From stage seven `describe` lists `hunger` as an integer from 0 to 5 and the two kinds of damage as integers of their own, so a front-end can draw boxes without knowing what they count, and a player who reads the chronicle back sees their own clan and not the Prince's hidden sire.

**Opposite check.** A d20 attack reaches the front-end through the same messages: one `action` whose `rolls` hold a single roll with `"sides": 20`, a `result` such as `{"hit": true, "total": 22}` returned by that ruleset's script, and a `change` to the target's `hit_points`. The notice kinds and the budget object are matters of the engine, the same for every ruleset, and who may see each value and each action is the ruleset's data (section 17), so a d20 ruleset that hides a monster's hit points uses the same messages. Nothing in the message set is specific to V5, so a quite different system uses it through data alone. From stage six a d20 table's status block shows hit points and spell slots through the same `status` field, a monster summoned in play arrives through the same `change` messages, and its corrections, openings and closings use the same messages; the turn numbers, flags and notices are the engine's, the same for every ruleset. From stage seven the same is true of a turn put back, the reasons, and the tokens by kind; `describe` lists `armour_class` and `hit_points` with their limits, and a monster's hidden hit points show in the Storyteller's view alone.

## 16. Players, turns and sessions

Rests on: R-3, D-005, D-007, D-013, D-015, D-029, D-044, D-050, D-063, D-075, D-078, D-083, D-084, D-086, D-090, D-091, D-092, D-105, D-110, D-112, D-114, D-123.

A **player** is a person at the table. Each player plays one **player character**: a character that the experience names as one for a player to play, as against a non-player character, whom the Storyteller plays. This section says how an experience names its player characters, how a turn names its player, and in what order turns are played (D-015); and, from stage six, how a session opens and closes, how play begins from a session zero, and how a turn is corrected.

**Player characters.** `experience.toml` lists the player characters by ID, in order (D-050):

```toml
# experience.toml (illustrative only)
players = ["character.wren", "character.ash"]
```

Every session seats all of them; a solo experience lists one. The list is required, holds at least one ID, names only entities that exist, and names none twice; `validate` reports any breach with file, line and column. An entry may be of any kind, since the engine does not know which kinds are characters. The order is the order in which the engine sends each player their copy of a message (section 15).

**A player is named by their character.** Wherever a player must be named (a `turn` message, a message's `viewer`, the save, the context sent to the model, a test case), the name is the ID of their player character. The engine keeps no other name for a player, such as a person's name; a front-end may show one.

**Every turn names its player.** A **turn** is the engine playing one line from one player, with its own narration. The line reaches the engine with the ID of the player character who speaks it: in the API's `turn` message (section 15), and in a test case's turn as `by`, since the key `player` already holds the line (section 12):

```toml
# a turn in a two-player test case (illustrative only)
[[turn]]
by = "character.ash"
player = "I wait in the alley and watch the door."
model = [ { text = "Rain drips from the fire escape above you." } ]
```

A turn may leave out its player only when the experience has one player character, and its player is then that one. A turn that names anything other than one of the player characters is refused.

**Open table.** Any player sends a line when they like. The engine plays lines one at a time, in the order they arrive, each as its own turn with its own narration (D-015). A line that arrives while a turn is being played waits until that turn ends, as in stage three (section 15). Each turn calls the model, so a talkative table spends its budget faster, and quick typists get more of the spotlight. The session's ceiling on tokens (section 14) is shared by every player, and the engine does not limit how often any one of them speaks; a front-end may hold lines back to be fair, but the engine does not.

**Order within a conflict** is kept by the ruleset, not the engine. A ruleset that wants an order, such as initiative in a fight, keeps it as ordinary values in the store, set by an action, and the Storyteller calls on players by name in that order. A player who speaks out of turn is handled by the Storyteller's judgement, like anything else a player says. The engine does not enforce an order (D-015).

**What the Storyteller is told.** The engine's standing instructions (section 14) name the player characters. When there are two or more, they also say that each player's line begins with the ID of the character who speaks it, and that everything the Storyteller narrates is heard by every player (section 17). In the window of recent turns, each line then begins with its player's ID, as in `character.ash: I wait in the alley and watch the door.` A solo context names no one on its lines.

**Lines are spoken at the table.** A player's line is heard by every player: each turn begins with a `turn_start` message to every player, naming whose line it is and what it says (section 15), so a front-end that relays for several players need not echo lines itself. A line that only the Storyteller hears is not in stage four.

**The console.** `play` (section 13) is for one person at a terminal, so it plays only an experience with one player character. `serve` plays any.

**Who may speak for whom.** The engine cannot tell who typed a line, so it trusts the front-end to name the right player. Checking that a person speaks only for their own character belongs to whatever sits in front of the engine (D-044). The text client at one terminal does not check, since everyone there shares the keyboard. The relay of stage five does: each player joins through a link holding a secret key for one seat, and the relay writes that seat's character into every line the player sends, whatever the player's page says (section 19, D-063). From stage six the same holds for corrections, and the relay leaves `close` to the host (section 19).

**Sessions, from stage six** (D-083). A **session** is one sitting of play, from its opening to its closing. An experience that has sessions names them in `experience.toml`'s `[session]` table (section 7): an opening action, a closing action, and the kind of entity each session's record is made as. Without the table, play runs as before stage six: no opening or closing turn, no session record, and a summary that covers the whole save.

- **Opening.** When a session begins, the engine runs the opening action with no model call: for V5, the Rouse Check on waking, and for any pack its housekeeping and cheap background systems (section 6). It then plays an opening turn of its own, which answers no player's line: the thinker is told to open with the date, the time, what is due and a short recap of the last session, whose record's card it is given (section 14), and the narrator narrates it to every player. So the opening turn is the "previously on" for the whole table, and no recap call is needed for each player.
- **Closing.** A front-end asks for the closing with `close` (section 15); in `play` the player types `/close`. The engine runs the closing action with no model call, then plays a closing turn: the thinker is told to give out awards, move offstage threads, review the entities made in the session and mark those to fade (section 14), and make the session's record with `engine.create`, from the running summary. The session then ends, and the engine exits as when its input closes. If the thinker made no record, the running summary is kept rather than emptied, so the next session starts from it, and nothing of the session is lost.
- **A run is not a session.** A session usually spans one run of `play` or `serve`. Ending the engine's input without `close` still ends the run, as before, but leaves its session open: no closing turn is played and no record is made. The next run on that save continues the open session, with no opening turn and its summary as it was. Only a run that starts a new save, or continues one whose last session was closed, opens a new session.
- **With the budget spent.** When the session's ceiling has been reached, an opening or closing turn still runs its action, which needs no model, and is recorded with no narration, as any turn is then (section 15). From stage seven the ceiling counts one session (section 14, D-112), so an opening always starts with the whole of it to spend, and the closing turn is played in full even when the ceiling has been reached.

**Session zero, from stage six** (D-086). An experience may open on a **session zero**: a scene in which the Storyteller and the player build the world and the player's character before play begins, as many tables do. The engine needs nothing for it beyond entities made in play (section 8): the people, places and facts the session zero settles are made with `engine.create`, and the player's character is filled in by a pack action for character creation, whose script checks what is spent. Play then continues on the same save, in the world it made. `examples/v5_starter` is such an experience: a blank V5 starter whose first scene is a session zero (section 2, phase 5). Its rules start from the sample's ruleset and add the character-creation action, the chronicle entity that holds the current scene and the night, and kinds for promises in the words spoken, clocks (Storyteller-only for secret ones), rumours, rulings and session records (D-091, item 6). Its Storyteller text holds the running practices and the test of a good beat (section 10), and its characters carry wants and needs (the user's second principle), seen by the Storyteller only and first written at session zero (D-091, item 17). The world it makes lives in the save, not the files, so before stage seven a chronicle played on it stopped at the first change to its files; from stage seven it is carried over (section 9, D-092).

**The starter's sheet, from stage seven** (D-114; D-123, item 5). The live test found the starter's three attributes and three skills too few: a singer had no Performance. The starter gains V5's nine attributes and its full list of skills, and Health and Willpower take their size from the traits V5 gives them. It gains Touchstones (the living people who keep a vampire human) and Convictions (the principles they hold to) as values that the character's own player and the Storyteller see, written by an action of the starter's at session zero, and a ruling on what a breach of the Masquerade, the secrecy vampires live under, brings about. Disciplines stay as they are, and Predator Types are left out. A character made on the smaller sheet is not made again: once their save has been carried over, the character-creation action can rate, once, the traits the new sheet has added. Four pieces of wording change. Dawn ends the night in the story, and only a closing ends the session. The count of nights is labelled as nights played. The Storyteller sets the story's date at each opening. And a promise can be marked as broken. All of this is in the starter's files, and the engine changes for none of it. The starter also heals damage by its own rules, and its Compulsion takes hold on a 1 or a 2 (D-128).

**Corrections, from stage six** (D-084). A player who thinks the Storyteller got a turn wrong sends `correct`, naming the turn and saying why (section 15); in `play` the player types `/correct`, with a turn's number or none for the latest, and a note. Every correction is recorded in the save against its turn, so slips are counted against their turns rather than remembered, and the next turn's context names the turn and the note to the thinker (section 14). `mythosline corrections <save>` lists them (section 13). An older turn gets this recorded correction only: the Storyteller puts it right in narration and through ordinary checked actions, and the dice rolled stand (D-029).

**A rewrite of the latest turn** (D-084, D-090; D-091, items 18 to 20). A correction of the latest turn also rewrites it, on these terms:

- **Which turn, and whose request.** Only the latest turn is rewritten: a player's turn, or the opening turn before anyone has spoken; never a closing turn, after which the session has ended. Only the turn's own player may ask; for the opening turn, any player. A `correct` from anyone else, or one naming a turn that is no longer the latest when the engine reads it because another line was played first, is recorded as a correction only, and the front-end is told so with a `correction` message. Lines that arrive during a rewrite wait, as any line waits for the turn before it.
- **What it does.** The engine restores the store and the dice from the snapshot taken before the turn (section 9), and plays the turn again from the same player's line, with the note given to the thinker. The replay draws the same dice in the same order, so a rewrite cannot fish for new numbers. The thinker may call different actions, or the same with different arguments, where the note asks for it: a difficulty taken wrongly from memory is the usual case. The engine does not judge whether a note justifies a change; every rewrite is recorded with its note, and the replaced turn stays in the save, so `mythosline corrections` shows any fishing for a better result.
- **What it removes.** Everything the replaced turn did is undone, the entities it made included, which is the one way an entity leaves the store (section 8); their names are free again. Its narration is replaced, and a value it made visible to a player through a list, and that the replay does not, is no longer sent to that player (section 17, D-090). Anything already shown to a player stays on their screen until their front-end replaces it.
- **All or nothing.** If the rewrite cannot finish (the budget is spent, the model is unreachable, a reply is refused, or a limit of calls or rejections is reached), the original turn is put back from the snapshot taken after it, any narration the replay had sent is withdrawn, and the correction is recorded only. So D-029's rule, that calls applied before a refused reply stand, does not apply inside a rewrite: a rewrite either finishes or leaves the turn as it was.
- **What it costs.** A second snapshot in each save, one more thinker's and narrator's call for each rewrite, and a new message and a new kind of log line (sections 9 and 15). Rewriting any turn but the latest is closed off, since later turns were played on top of it.

**A turn the model never answered, from stage seven** (D-110). When a call to the model fails, because the provider cannot be reached, says it is failing, or breaks off part-way (section 11), the turn has no narration to end with. Before stage seven such a turn stood: its line was recorded and its number used up, nothing said why, and an opening that failed was never played. From stage seven it is **put back**, on these terms:

- **What is undone.** The store, the dice, the scene, the summary and the window return to where they were before the turn, and its number is free again. Any narration already sent is withdrawn. The turn's lines stay in the log, marked as put back and with the reason, and the tokens it used still count (section 14). A roll or a whisper that a player has already read cannot be unread, but the fresh `state` each front-end is sent shows none of its effects (section 15).
- **Playing it again.** The turn then waits, in the save too, so that a later run can still play it. `retry`, which a player types as `/retry` in `play` and in the text client, plays it from the start: the same line from the same player, or the same opening or closing, with the same state and the same dice in the same order. So nobody can fish for a better roll, and a roll already seen is usually seen again. Any player may ask for it.
- **Playing something else.** One turn waits at a time. Any line played instead lets it go for good, with only the log to show it, and draws the dice it would have drawn. At an open table that includes a line which another player had already sent; the first player then types theirs again. While a turn waits, the turn before it is the latest again, and can be corrected and rewritten as usual.
- **An opening** that is put back leaves its session unopened, and nothing else can be played until it has been. If the run ends first, the next run plays the opening when it starts, as for any session that has none yet.
- **A closing** that is put back leaves its session open. `close` and `retry` both play it again. A host who stops instead leaves the session open for the next run, as at any other time.
- **What is not put back.** A reply that is refused or cut short, a brief that is never handed over, a limit of calls or rejections, and a spent ceiling end a turn as they did before, and what the turn had done stands (D-029). A failed summary call does not end a turn (section 14). A rewrite whose call fails leaves the original turn in place, as before. And a turn cut off because the engine itself was stopped keeps what it had already done, with no narration.

**V5 check.** A **coterie** (a small group of vampires who act together) of two arrives at Elysium. Both player characters are listed in `players`, and both players speak when they like: one talks to the gatekeeper while the other watches the alley. A social conflict between the two characters themselves is an ordinary contest, called by the Storyteller when one presses the other. When a fight breaks out, a V5 ruleset that wants a set order keeps it as a value on each character, set by an action at the start of the conflict, and the Storyteller calls on each character in turn. The engine knows nothing of conflict, order or coteries. From stage six a V5 night opens with each character's Rouse Check on waking, run by the opening action with no model, and a recap of the last night's record; it closes at dawn with experience given out, the Prince's offstage plans moved on, and the night's record made. A V5 session zero settles the coterie's city and each character's clan and Predator Type through the pack's character-creation action. A check made against a difficulty taken wrongly from memory is corrected and replayed with the same Hunger dice. From stage seven, if the connection drops at dusk, the opening's Rouse Check is undone with the rest of its turn, Hunger is as it was, and the same die falls when the opening is played again.

**Opposite check.** A d20 party of four lists its four player characters. Initiative is an integer on each character, rolled into the store by an action when combat starts; the Storyteller calls on players from the highest to the lowest and tells anyone who speaks out of turn to wait. Out of combat the party talks freely, at an open table. Nothing here is specific to V5. A d20 session opens with recovery from a long rest run by its opening action and closes with experience and treasure shared out by its closing action; its session zero rolls ability scores through its own character-creation action; an attack wrongly given advantage is replayed without it, the same d20 results in the same order. The opening, the closing, session zero and the rewrite are the same mechanisms, given different actions. A d20 attack in a turn the model never answered is put back, hit points and all, and lands on the same number when the turn is played again.

## 17. Visibility and secrets

Rests on: R-1, R-3, R-4, R-6, D-005, D-006, D-008, D-014, D-043, D-044, D-065, D-075, D-077, D-078, D-080, D-081, D-082, D-085, D-090, D-101, D-110, D-111, D-113.

In play, some things are for one player only, or for the Storyteller only: a character's hidden clan, what a non-player character really wants, a vision that one character alone receives. This section says how an experience declares who may see what, what the engine sends each player, and what it cannot promise (D-014); and, from stage six, how what a player sees can widen during play (D-080), and how the engine guards narration (D-081, D-082).

**Audience.** The **audience** of a value or an action is who may see it. There are three:

- `everyone`: every player;
- `owner`: the player who owns it, and no other player;
- `storyteller`: no player at all.

The Storyteller (the model) sees everything, whatever the audience. Solo play follows the same rules: the one player sees what everyone sees and what they own.

**Values.** Each value declared in a schema (section 8) may name its audience. A schema file may also set, at its top level, the audience of every value of its kind that names none: this is the ruleset's default for that kind. A value whose declaration and schema file both name none is seen by everyone.

```toml
# rules/schema/character.toml (illustrative only)
audience = "everyone"     # the default for a character's values

[values.clan]
kind = "text"
audience = "owner"        # only the character's own player sees it

[values.attitude]
kind = "integer"
min = -3
max = 3
storyteller = true        # the Storyteller may set it directly (section 10)
audience = "storyteller"  # and no player sees it
```

`audience = "storyteller"` says who may see a value; `storyteller = true` says that the Storyteller may set it directly (section 10). The two are independent.

The **owner** of a value is the player whose player character (section 16) is the entity that holds it. A value of any other entity, such as a non-player character or a fact, has no owner, so if its audience is `owner`, only the Storyteller sees it. From stage six an entity made in play takes its values' audiences from its kind's schema, exactly as an authored entity does (section 8).

**Actions.** Each action's file may name its audience, which covers the whole `action` message: its name, arguments, result and dice. An action that names none is seen by everyone. An action seen by its owner also says which of its reference parameters names the character whose player sees it:

```toml
# rules/actions/sense.toml (illustrative only)
script = "sense.lua"
audience = "owner"
owner = "character"     # the player of the character named here sees the roll

[params.character]
kind = "reference"
```

If that parameter names an entity that is not a player character, no player sees the action. `validate` reports an audience that is not one of the three words, an `owner` key on an action whose audience is not `owner`, and an action seen by its owner whose `owner` names no reference parameter. The operations an action applies are not part of its message: each `change` they cause goes by its own value's audience. So an action that no player sees can still change a value that everyone sees, and every player then sees the change but not the roll. An action's message is shown or hidden whole: a ruleset cannot show an action's result but hide its dice.

**What each player is sent.**

| Message | Sent to |
|---|---|
| `ready`, `turn_start`, `summarising`, `text`, `discard`, `notice`, `turn_end` | every player |
| `opening`, `closing`, `correction`, `turn_replaced` (from stage six) | every player |
| `state` | every player, holding only the values that player may see |
| `change` | the players who may see the value it changes |
| `action` | the action's audience |
| `whisper` | the one player it names |
| `error`, and from stage six `flag` | the front-end itself, naming no player |

Narration, notices and the budget belong to the session and are the same for everyone. From stage six each player's status lines in `ready` and `turn_end` hold only the lines whose values that player may see (section 15). Filtering happens in `mythosline serve`, between the session and each viewer: the session reports everything, as in stage three, and filters nothing. No viewer sees everything; a developer who wants the whole state reads the save, which is plain text (section 9).

**The Storyteller's view, from stage seven** (D-113). `mythosline chronicle --storyteller` shows a saved chronicle with nothing hidden: every value, every roll that names its action, every whisper and every narration flag (section 15). It extends D-014 in one place only. It reads a save on the machine that holds it, where the same files can be opened in any editor, and it is asked for by name; a front-end should warn that it spoils the story. `serve` still sends no viewer everything, and the relay has no way to ask for it, so no guest at a hosted table can reach it. Without `--storyteller` the command gives one player's view, filtered by the rules of this section as they stand in the saved store: what the player may see now, in `state`, and in the story the actions and whispers that were theirs to see.

**The Storyteller sees everything.** One model context holds the whole store, as in solo play, so model cost does not grow with the number of players. To help the Storyteller keep secrets, the engine marks each value that some player may not see with its audience, for example `(seen by character.ash's player only)`; from stage six, on cards, the values only the Storyteller sees are gathered at the end of each card under one heading, "Storyteller only", instead of being marked line by line (section 14). Its standing instructions say that narration is heard by every player, that a marked value must not be told in narration to a player who may not see it, and that the way to tell one player something is a whisper.

**Whispers.** A **whisper** is something the Storyteller tells one player privately. The model whispers through a built-in tool, `engine.whisper`, offered beside `engine.set_value` (section 10):

| Parameter | Kind | Meaning |
|---|---|---|
| `player` | reference | the player character whose player hears it |
| `text` | text | what the Storyteller tells them |

The tool is offered only when the experience has two or more player characters. The engine checks a call to it like any other: a `player` that is not a player character, or a `text` that is empty once spaces are trimmed, is rejected with the reason, and counts towards the retry limit. An accepted whisper changes no state; the engine sends it to that player alone, as one `whisper` message holding the whole text, not in pieces, and records it in the save (section 9). No tool call in a refused reply is handled (section 11), so a whisper in a refused reply is never sent. In later turns the model sees the whispers of the turns still in the window listed in the part sent fresh each turn (section 14), each naming its player, and never as its own earlier narration, so that it does not learn to write private words into public narration. When those turns are folded, their whispers go into the summary with who heard them (section 14). The summary is never sent to a player, so it may hold secrets.

**Widened by a list, from stage six** (D-080). An audience is part of the experience's data and does not change during a session (D-014). Until stage six a secret a player learned in play reached them only in a whisper: a ruleset could record the learning as the fact's ID added to their character's list of known facts, but the fact's text stayed with its own audience, so the player's sheet never showed what they had learned. From stage six a kind's schema may name, with `seen_through` (section 8), a list value on the player characters: a player whose character's list names an entity of that kind also sees that entity's Storyteller-only values. When an `add` puts the entity into the list, the engine sends that player a `change` at once for each value now visible to them. A `set` that replaces the whole list sends no such `change`: the player sees those values in their next `state`, when the save is next served or after a rewrite (D-101). Visibility stays in data that `validate` checks; no script decides it, and no rule but membership of a list.

What a player has seen stays seen: the engine refuses an operation that would take an entity out of a list named by `seen_through`, with the reason, so visibility through a list only widens. A ruleset that wants a character to forget records it in another value, such as a list of memories taken, which the Storyteller narrates by; the player, like a player at a real table, still remembers what their character no longer does.

**The one exception: a rewrite** (D-090). A rewrite of the latest turn (section 16) restores the store from before that turn. A value that the replaced turn made visible to a player, and that the replay does not, is then no longer sent to them: their fresh `state` leaves it out. The rewrite already withdraws the replaced turn's narration and removes the entities it made, so withdrawing what it revealed is the same act, and the store stays the one record of who may see what. This applies to a rewrite only.

**Guarding narration, from stage six** (D-081, D-082, and D-111 from stage seven). Narration is heard by every player, and the engine cannot control the model's words, so stage six adds three guards, none of which holds narration back.

- **The narrator sees only the brief** (section 10). A secret reaches the narration only if the thinker writes it into the brief; a narrator cannot reveal what it was never shown. Until stage seven the engine broke this rule itself: it wrote the result of every action into the brief, a hidden one's included. From stage seven it leaves out the result of any action that some player may not see (section 10), and its instructions tell the thinker never to write into a brief a secret that the players' characters do not know, nor words, choices or feelings for a player's character.
- **The side channels are closed.** Both leaks the chronicle behind `docs/storyteller-lessons.md` logged came through asides and rules brackets, not the story itself. So status lines come from the store, not from the model's memory (section 15, D-085); each card gathers its Storyteller-only values in one marked part; the engine's instructions forbid rules brackets and asides that carry hidden material, and tell the narrator to add no loyalty, debt, past, knowledge or want that its brief does not give.
- **Each narration is checked after it is sent.** With no model call, the engine lists the words in the narration that look like names (a word beginning with a capital letter that does not begin a sentence or a quoted line), its numbers written in digits, and its dates. It flags as a **possible leak** any such word found in a value that only the Storyteller sees and nowhere a player may see; and as **unrecorded** any found nowhere in the store, the brief or the players' own lines, such as a home town the brief never gave. From stage seven it reads past the marks some models put around words, such as `**`, which had made ordinary words look like names, and it counts a word that earlier narration in the save has used as seen, so that nothing is flagged twice. Those two faults made eight of the nine false alarms in the live test. Flags go to the host as a `flag` message (section 15), are recorded against the turn as candidate corrections (section 9), and are named to the Storyteller in the next turn (section 14). The check catches names and figures, not paraphrase; ordinary capitalised words give false alarms; and it suits English and other languages that capitalise names. How much it catches of the slips the model tests flagged has still to be measured (D-082's facts to verify). Holding narration until the check passes, with one rewrite, was looked at in stage seven and not chosen (D-088): it would have held back nine good narrations in the live test and stopped none of the four that slipped. If slips go on, a small model could read each brief first (D-119, deferred to stage 8).

**What the engine cannot promise.** The engine controls every message it builds, but not the Storyteller's words. If the model mentions a secret in public narration, every player reads it. Before stage six only the standing instructions guarded against that (D-014); from stage six the narrator's brief, the closed side channels and the check narrow the risk, but the check runs after the players have read the narration, and a thinker can still put a secret into a brief. A secret is as safe as the model's discretion.

**Known gap.** `ready` and `turn_end` carry the state digest of the whole store (section 15), so that a served session can be compared with `mythosline test`. A player who held the experience's files and the engine could test guesses at a hidden value that changed during play against it. Such a player already knows every starting secret from the files. Even without the files, the digest tells every player that some hidden value changed in a turn, since it moves when nothing they were sent changed (found by the stage-four build review in the two-player example's first turn, where only Marcus's hidden attitude changed). The relay does not send players the digest (section 19, D-065), so the gap remains only where every player's messages are shown whole, as with the text client at one terminal, where the players share one screen anyway.

**V5 check.** A V5 ruleset keeps its secrets in data. Each character's clan is seen by its owner, so a player knows their own character's clan and not the others'. Marcus's attitude and his true allegiance are seen by the Storyteller only. `rules/schema/fact.toml` sets `audience = "storyteller"`, so a fact's text reaches no player through the state feed, while a character's list of known facts is seen by its owner, so a player sees which facts their character knows. Damage on Health and Willpower, which the other characters can see, is seen by everyone. A power of heightened senses is an action seen by its owner: only that player sees the roll, and the Storyteller whispers what the character perceives. A roll to notice someone following the coterie is an action that no player sees, so a failure gives nothing away. A social conflict between two characters is seen by everyone. A pact that two of three characters share is an owner value on each of the two. One interaction needs care: Hunger dice in a public check show the roller's Hunger, so a ruleset that wants Hunger private makes it an owner value and makes the checks that roll it actions seen by their owner. None of this needs an engine change, and the engine knows nothing of clans, Hunger or perception. From stage six `rules/schema/fact.toml` sets `seen_through = "knows"`: when `action.learn` adds the Prince's secret to a character's `knows`, its text reaches that character's player, and no other; a Dominated memory taken away is a value of its own, not a removal from `knows`. A narration that names the Prince's hidden sire, a Storyteller-only value, is flagged as a possible leak; one that gives Marcus a sister no brief mentioned is flagged as unrecorded. From stage seven the roll to notice someone following the coterie, seen by no player, no longer reaches the narrator, and in a coterie of two neither does Ash's use of heightened senses, which only Ash's player sees: the Storyteller tells Ash by a whisper, and the narration says only that Ash studies the gatekeeper.

**Opposite check.** A d20 ruleset uses the same mechanism through data alone. `rules/schema/monster.toml` sets `audience = "storyteller"`, so no player sees a monster's hit points or armour; the player characters' hit points are seen by everyone; a warlock's patron is an owner value. A Perception check that the Storyteller rolls in secret is an action no player sees, and a vision sent to the cleric alone is a whisper. Nothing in the three audiences, the owner rule or the whisper is specific to V5. From stage six a monster a character has identified joins that character's `identified` list, named by the monster schema's `seen_through`, and its hidden hit points become visible to that player alone; a narration that states a trap's hidden damage is flagged as a possible leak. The list, the flag and the rewrite exception know nothing of any rules system. From stage seven the secret Perception check stays out of the brief for the same reason, its audience, and the Storyteller's view shows a finished dungeon's traps to whoever ran it.

## 18. Authoring with several agents

Rests on: R-4, R-6, D-005, D-011, D-019, D-026, D-060, D-091.

Requirement R-6 asks that several AI agents can build one experience at the same time, each on its own part, without overwriting or contradicting each other. Sections 7 and 13 give the layout and the validator. Stage five adds an owner for every part, a check that an agent changed only what it owns, a validator that still checks an agent's part while another part is broken, and warnings, some built in and some written by the experience. Stage six adds two warnings, and the `table/` directory, whose owner holds the table's house rules (section 7).

**Owners** (D-019). The `[owners]` table in `experience.toml` names, for each entry at the top level of the experience (a directory or a file), the author who owns it. An owner's name is any text: the engine compares names and gives them no meaning. Every file belongs to the owner of the entry at the top level that holds it.

```toml
# experience.toml (illustrative only)
[owners]
"experience.toml" = "lead-agent"
"lint.toml" = "lead-agent"
rules = "rules-agent"
setting = "setting-agent"
scenes = "scenes-agent"
characters = "characters-agent"
```

The owner of `experience.toml` owns the owners table itself, so an agent that edits the table to claim another's directory is caught by the same check as any other change outside its part. `validate` reports a key that names nothing at the top level as a problem, as it has reported a directory with nothing to own since stage one, and an entry at the top level with no owner as a warning (below). An experience with no owners table has no owners, so every change is outside everyone's part.

**Checking an agent's changes** (D-019). Two subcommands do this. Neither reads version control.

- `mythosline snapshot <experience>` writes to standard output one line per file in the experience: the file's hash and its path from the experience's directory, with `/` between names, in byte order of the paths. Every ordinary file counts, not only `.toml` and `.lua` files, since an agent can overwrite any file; names that begin with `.` are skipped, as the loader skips them. The hash is the engine's existing 64-bit content hash, which detects any edit but is not meant to resist a collision made on purpose. The caller keeps the snapshot outside the experience, at a path of its own choosing; a snapshot inside it would itself show as a changed file.
- `mythosline owns <experience> --as <owner>` reads changed paths from standard input, one per line, each relative to the current directory or absolute, as the experience argument is; a path outside the experience is skipped and counted. With `--since <snapshot>` it reads no input, and takes as changed every file added, removed or changed since the snapshot. It reads the owners table as it stands now, and so refuses to check while `experience.toml` has any problem, including a `start` or `players` left dangling because another agent renamed a scene or a character. For each changed path outside the owner's part it prints one line, naming the path and its owner, and it ends with a count. It exits with code 0 when every changed path is the owner's, 1 when any is not, and 2 for a mistake on the command line, such as an owner the table does not name.

```
$ mythosline snapshot my_experience > /tmp/before.txt
  (the rules agent works)
$ mythosline owns my_experience --as rules-agent --since /tmp/before.txt
scenes/elysium_gate.toml: owned by scenes-agent, not rules-agent
1 path outside rules-agent's part
```

The same check from version control, for an agent whose work is committed on its own branch (illustrative only):

```
$ git -c core.quotepath=off diff --name-only main -- my_experience | mythosline owns my_experience --as rules-agent
```

`core.quotepath=off` matters: without it, `git diff --name-only` quotes any path holding a byte outside ASCII (`"scenes/caf\303\251.toml"`, say), and `owns` then finds no such file and skips the line.

**What `--since` can and cannot tell.** A snapshot shows what changed in a directory, not who changed it. So `--since` names the right agent when that agent worked alone on its copy of the experience: on its own branch or **worktree** (a separate working copy of one repository), or with agents taking turns in one copy. When several agents edit one working copy at the same time, the caller passes each agent's own list of changes instead, for example from the record its tool keeps of the files it wrote.

**Checking one part while another is broken** (D-026). `validate` builds as much of the experience as it can. A file with any problem is left out of the build. Its ID still exists, because IDs come from paths (section 7), so a reference to it still resolves; but nothing that needs what the file says is checked. Everything else is checked as usual, scripts included. A check that could not be made, because it needed a file that was left out, prints as a **note** at the place where the check would have been made:

```
$ mythosline validate my_experience --only characters
characters/marcus.toml:12:1: note: could not check: depends on rules/schema/character.toml, which has problems
no problems, 1 note
```

For example, an entity's values need its kind's schema file, and a check of a script's parameters needs the action's file. A note is never a problem and never changes the exit code. With `--only <directory>`, `validate` prints the problems, notes and warnings in that directory's files, and exits with code 0 when that directory's own files have no problem. A full `validate`, with no `--only`, is still the final word on the whole experience: it exits with code 0 only when no file has a problem. `mythosline test`, `play` and `serve` still need an experience with no problem at all, since a test case plays the whole game.

**Warnings** (D-060). A **warning** marks something that is probably a mistake but does not stop the experience working. `validate` prints each as `file:line:column: warning: message`. Warnings do not change the exit code unless `--strict` is given; then any warning among those printed makes the run fail with code 1. Seven warnings are built in, five from stage five and two from stage six, each meaningful for any ruleset:

| Warning | Given for |
|---|---|
| nothing refers to this entity | an entity that no other file names: in a reference value, in a list, as `start`, in `players`, or as the name of a schema value (as each trait is named on characters). Test cases do not count |
| no action uses this script | a script that no action's file names |
| no test case calls this action | an action that no test case's canned replies call |
| empty text | a text value written as empty, or as spaces only, in an entity's file or an action's file. Schema files are skipped, since their text values are declarations (a default of `""` is often meant) |
| no owner | an entry at the top level of the experience that the owners table does not name |
| names no entity | from stage six: a word shaped like an ID (`kind.name`, whose first part is a kind the schema declares) in the `storyteller` or `narrator` text, or in a text value, that names no entity, such as a ruling that points at a card that has gone (D-091, item 9) |
| no pronoun | from stage six: an entity of a kind whose schema names a `pronoun` value, with that value left out or empty; such a person is shown in the brief with no pronoun (D-091, item 17) |

The first and third look across the whole experience, so they are given only when no file has a problem; while a file is left out they could be wrong. For the third, `validate` reads the test cases, but only to find the actions they call; every other check of a test case stays with `mythosline test`. Two warnings that might be expected are not on the list. A file name outside lower-case letters, digits and underscores is already a problem, under section 7's naming rule. And "a fact that nothing cites" is the first warning, since the engine does not know which kind of entity is a fact.

**The rule file** (D-060). An experience may add warnings of its own in `lint.toml`. It is the one file besides `experience.toml` allowed at the experience's top level, and it has an owner in the owners table like any other entry. It holds a list of rules. Each rule names the files it covers by a pattern of their paths, and says one or more of these: values that each of those files must set itself (`require`); a pattern that each file's name must match (`name`); and limits on the length of a text value (`max_length`, in characters) or on the number of items in a list (`max_items`). A rule may carry a `message`, shown with each warning it gives, to tell the agent why. Patterns are simple wildcards, in which `*` stands for any run of characters within one name and `?` for any one character. They are not regular expressions, so they mean the same on both platforms and cannot run away on a long name.

```toml
# lint.toml (illustrative only)
[[rule]]
files = "characters/*.toml"
require = ["name", "concept", "clan"]
max_length = { concept = 120 }
message = "Every character has a name, a one-line concept and a clan."

[[rule]]
files = "setting/facts/*.toml"
max_length = { text = 1500 }
message = "A fact is a short statement; split a long one into several facts."
```

A breach of a rule is a warning at the file and value concerned, naming the rule's line in `lint.toml`. `validate` checks the rule file itself: a key it does not know, a pattern it cannot read, or a value name that no schema declares is a problem in `lint.toml`, reported to its owner like any other problem. While the schema that would declare a value has problems of its own, a value name it does not declare is a note instead, as D-026 does elsewhere, so a rules agent's broken schema does not put a problem in the lead agent's file. From stage six a schema's own `max_length` and `max_items` (section 8) are limits the store enforces in play, while `lint.toml`'s are house style for authored files; the two can be used together.

**V5 check.** A V5 experience built by five agents gives `rules/` to a rules agent (clans, Disciplines, and the scripts for checks, Rouse Checks and contests), `setting/` to a setting agent (the Prince, the Baron of the docks, Marcus's debt), `scenes/` and `characters/` to an agent each, and `experience.toml`, with the Storyteller's instructions and the owners table, to a lead. The scenes agent's `validate --only scenes` still checks its scenes while the rules agent is half-way through a broken Discipline file, and notes the checks that needed it. Its `owns` reports the moment it edits Marcus's file to suit a scene. The experience's `lint.toml` requires a clan on every character and keeps every fact short. The fixed warnings catch a fact no character knows and a Discipline no test case uses. Nothing here names a clan or a Discipline: ownership is by path, the warnings are about references, scripts, tests and owners, and the house style is data. From stage six a sixth agent may own `table/`, the table's house rules; the warnings catch a ruling that still cites `discipline.obfuscate_old` after the rules agent renamed it, and a Kindred written with no pronoun.

**Opposite check.** A d20 dungeon built the same way gives classes and spells to a rules agent, rooms to a scenes agent and monsters to a characters agent. Its `lint.toml` requires `hit_points` and `armour_class` on every monster and caps a spell's description, and the same fixed warnings catch a room that nothing leads to and a spell that no test casts. From stage six the same two new warnings catch a room description naming `monster.old_dragon` after it was removed, and a monster schema with a `pronoun` value left empty on one monster. Every mechanism here works through data alone.

## 19. The relay

Rests on: R-1, R-3, R-7, D-013, D-014, D-015, D-044, D-045, D-049, D-061, D-062, D-063, D-064, D-065, D-067, D-070, D-082, D-083, D-084, D-085, D-090, D-091, D-110, D-123.

The relay lets players on other machines join a session. It is a program outside the engine (R-1): to the engine it is one front-end, as the text client is, and to the players it is a small web server. It is the program D-044 left to stage five, and it changes nothing in the engine: `mythosline serve` keeps its one connection, its one thread and its one writer per save.

**The program** (D-049). `mythosline-relay` lives in its own directory, `relay/`. It is written in C++, built by CMake and run by CTest on both target platforms, like the client (D-045), and it includes no engine header and links no engine library. It uses the vendored nlohmann/json to read the engine's messages and cpp-httplib to serve HTTP (D-061). Unlike the engine, it uses threads: cpp-httplib answers each request on a thread from a pool, and besides the pool one thread listens for connections, one reads the engine's output, one reads the relay's own standard input, and one watches for interrupts. The rule that engine code starts no thread belongs to the engine, and the relay is not the engine.

```
mythosline-relay [--listen <address>] [--port <port>] [--url <base>] [--page <file>] [--log <file>] [--stats]
             <engine> <experience> [<serve argument>...]
```

**One relay, one session** (D-065). The relay starts `<engine> serve <experience>`, with any serve arguments given (such as `--save` or `--scripted`), as a child process, and reads its standard output, as the client does. Once `ready` has arrived for every player character, it makes one **key** for each player character (a random number of 128 bits, from the operating system's secure source of random numbers, written as 32 hexadecimal characters) and prints one join link per player character on its standard output, such as `character.wren http://127.0.0.1:8080/play/3f9c…`. The host gives each player their link (D-063). The keys are new each time the relay starts, so continuing a saved session later means handing out new links.

**Where it listens** (D-063, D-065). By default the relay listens on the local machine only (`127.0.0.1`), so nobody else can reach it by accident. `--listen` names another address, such as `0.0.0.0` for every network the machine is on. The relay speaks plain HTTP, so keys and lines cross the network unencrypted. Encryption is left to a web server put in front of it, a **reverse proxy**, which takes the players' HTTPS requests and passes them on to the relay; `--url` then gives the public address that the printed links should use. Whenever the relay listens beyond the local machine and `--url` does not begin with `https://`, it warns on standard error that keys and lines travel unencrypted. A proxy in front must not hold back the stream of messages until it ends (in nginx, for example, `proxy_buffering off`). A key travels in the address, so it can appear in a browser's history and in a proxy's log. A relay started on a port already in use fails at once, with `Address already in use` and exit code 1, rather than sharing the port with the relay already there.

**What a player's browser uses.** Three paths, from stage six four, and from stage seven five, each beginning with the seat's key:

| Request | What it does |
|---|---|
| `GET /play/<key>` | Sends the page (below) |
| `GET /play/<key>/events` | Opens this seat's stream of messages, as server-sent events |
| `POST /play/<key>/line` | Sends one line the player typed, as the body, in UTF-8 |
| `POST /play/<key>/correct` | From stage six: sends a correction, as a JSON object with `turn` and `note` (section 16) |
| `POST /play/<key>/retry` | From stage seven: asks for the turn that was put back to be played again (section 16), with no body |

A key the relay did not make is answered with 404 Not Found and nothing else, and so is a path with anything after it, a `/` at the end included. Once the session is over, every request is answered with 410 Gone, a wrong key included. These five paths are the relay's whole interface to players. They are written down here so that another front-end, such as a page of the user's own, can use them instead of the relay's page.

**The stream** (D-062). Each message for a seat is one server-sent event (section 11): an `id:` line holding the message's number, counting from 1 for each seat, and a `data:` line holding the message as one line of JSON. A browser's built-in `EventSource` reconnects by itself when a connection drops, naming the last number it received in a `Last-Event-ID` header, and the relay then sends every later message before carrying on. So the relay keeps every message for every seat for the whole session: at the two-player example's rate, about 4 KB a player a turn. A seat may have more than one stream open, such as in two browser tabs, and each receives everything. When a stream has been quiet for 15 seconds the relay sends a comment line, which the browser ignores, so that a proxy does not drop the quiet connection, as the HTML standard advises.

A seat receives:

- every message the engine addresses to that seat's player character by its `viewer` field (section 15), in the order the engine sent them, unchanged except that `ready` and `turn_end` lose their `digest` field (D-065, section 17), and from stage seven `turn_end` its `flags`, which would tell the players that something had been flagged. The relay reads no other field of a message beyond `type`, `viewer`, `kind` on an `error`, `budget.spent` on a `turn_end`, `turn`, `kind` and `words` on a `flag` and, from stage seven, `opening` on `ready` and `put_back` on a `turn_end`. A `flag` (from stage six), which names no viewer, goes to no seat: the relay writes it to its log and its standard error, for the host (section 15, D-082);
- an `error` of kind `bad_message` refusing a line this seat sent (below);
- an `error` of kind `failed`, if the session fails, as every seat does;
- messages from the relay itself, of type `relay`, each with a `kind` and a `text` for showing: kind `refused` when the relay itself refuses one of this seat's lines, and kind `ended` when the session is over. A front-end ignores message types it does not know (section 15), so these break nothing.

**Lines** (D-063, D-065). The relay builds each `turn` message itself, from the seat's character and the line's text, so a page can neither speak for another character nor send any other kind of message. It writes lines to the engine's standard input one at a time, in the order they arrive from all seats, and keeps the seat of each in a queue. The engine answers every line it reads with exactly one `bad_message` or one `turn_start` to every player (section 15). So on each `bad_message` the relay takes the first seat off the queue and sends the error to that seat alone; on the first copy of each `turn_start` it takes the first seat off the queue and does nothing more, since `turn_start` already goes to every player. From stage six the same goes for the first copy of each `correction`, `turn_replaced` and `closing`, the other answers a line can get (section 15); an `opening` answers no line, and takes nothing off the queue. From stage seven that is so only of the `opening` that `ready` announces: any later one answers a `retry` (section 15). A seat's `retry` joins the queue like a line, and so does the host's, typed as `/retry`. A correction posted to a seat's `correct` path becomes a `correct` message built by the relay with that seat's character as its `player`, and joins the queue like a line. `close` is the host's: the relay sends it when the host types `/close` at its standard input, and no player's page can send it. Its place in the queue is the host's, so a `bad_message` for it goes to the relay's standard error. The relay itself refuses, with a `relay` message of kind `refused` to that seat and nothing sent to the engine: an empty line; a line longer than 4,000 bytes; and every line once a `turn_end` has reported the session's budget spent, since a turn sent then would record the line and call no model (section 15). In a session continued with its budget already spent, no `turn_end` has said so yet, so the relay passes the first line on; the relay's page closes this gap itself, by disabling its line box when `ready` reports the budget spent. Another front-end using the relay's paths could still have its first line played with no model call, as section 15 allows.

**Joining late, leaving and coming back** (D-065). Play can begin as soon as the links are printed. A seat whose player has not yet joined still has its messages kept, and receives all of them, from `ready` on, when the player joins. A player who closes the page, or whose connection drops, affects only their own stream; they come back with the same link, and their stream resumes where it stopped. No player can stop the session.

**Ending** (D-065). The session ends in one of three ways. The host stops the relay, by ending its standard input or typing `/quit` there, as with the client, or by interrupting it; the relay then closes the engine's standard input, and the engine plays and saves any turns already sent, and exits (section 15). Or the engine fails, sending an `error` of kind `failed`, which the relay sends to every seat. Or the engine's output ends for any other reason. In each case the relay sends every seat a `relay` message of kind `ended`, closes every stream, refuses any further request, and exits with the engine's exit code, or with code 1 if it could not start the engine. If the engine fails before `ready`, no link is printed: the relay copies the engine's standard error to its own and exits. From stage six there is a fourth way: the host types `/close`, the engine plays the session's closing turn (section 16), every seat receives it, and the engine then exits, ending the relay as above. Stopping the relay any other way leaves the session open, for the next run on its save to continue. From stage seven, a closing turn that is put back does not end the relay: the links stay good, and the host can type `/close` again.

**Not yet known: an interrupt on Windows.** The engine runs in its own process group, which on Windows keeps only Ctrl+C from it. Ctrl+Break, or closing the console window, may reach the engine too, which would then stop at once instead of finishing the turns already sent, and a host who interrupts that way would get no closing turn. Step 8 of `RELAY_CHECK.md`, run by hand at a Windows console, shows which; if the break does reach the engine, the choice is a sentence here or a small engine change, a console handler that ignores Ctrl+Break, to be decided then.

**The log** (D-065). `--log <file>` records every line read from the engine, digest included, and every line written to it, in the order the relay handled them, as the client's `--log` does. Tests compare the digests there with those `mythosline test` prints; the players never see them.

**The page** (D-064). One HTML file, `page.html`, with its script and styles inside it, no framework and no build step. The relay reads it once, when it starts: from `--page` if given, otherwise from beside the relay program, where the build puts it, and then from `../share/mythosline/`, where an install puts it; and it serves it at `/play/<key>`. The page opens the seat's stream and posts each line the player types. It shows the narration as it arrives, replaced by `turn_end`'s whole narration, and removes a reply's text on a `discard`; each `turn_start` as the speaker's line, naming their character; notices; rolls; whispers, marked as private; refusals; and a sheet of the player's own visible values, built from `state` and `change`. From stage six it also shows each turn's number, the status lines of `ready` and `turn_end`, the opening and closing, and each correction with its note; on a `turn_replaced` it strikes through the replaced turn's narration and shows the replay beneath it; it replaces its sheet with each fresh `state`; and it offers a control that corrects the latest turn, or a turn the player picks, with a note. From stage seven it shows a turn that was put back as not played, with the reason and a button that plays it again, and takes the button away once anything else is played. It ignores fields and message types it does not know. It is checked by hand, not by an automated test: `tests/acceptance/RELAY_CHECK.md` plays the two-player example's scripted test case in two browsers, with no API key.

**How it is tested.** A C++ test, run by CTest on both target platforms, starts the relay on a free port of the local machine with `--scripted` and the two-player example's test case, and speaks HTTP to it with cpp-httplib's own client. It joins both seats, sends the test case's lines from the right seats, reconnects with `Last-Event-ID`, tries a wrong key, sends a line the engine refuses, and closes one seat's stream part-way. From stage six it also posts a correction that rewrites the latest turn and one from the wrong seat, which is recorded only, and closes the session from the host's standard input, and checks that each seat receives what `mythosline serve --scripted` sends it and that no seat receives a `flag`. From stage seven a second test case has a turn that is put back, which one seat asks to have played again, and a closing that is put back and asked for again. It compares what each seat receives with what `mythosline serve --scripted` sends that viewer, less `digest` and `flags`, and the digests in the relay's log with those `mythosline test` prints. It uses no network beyond the local machine.

**Footprint.** Each open stream holds one of cpp-httplib's threads until it closes, so the relay sizes its pool for eight players with two streams each, plus their lines: 24 threads. A line's connection, kept alive, holds its thread for up to 5 seconds, so with eight players each holding two streams and a recent line, a further connection, such as a page reloaded, can wait up to 5 seconds. The relay holds every seat's messages in memory. Section 3 gives the relay a budget of 50 MB of resident memory with eight players joined, which `--stats`, as on `serve`, lets a test check.

**V5 check.** A coterie of three plays from three homes. Each player's clan reaches only their own browser, as do the roll of their own Auspex and the Storyteller's whisper of what they perceive; the roll to notice someone following the coterie reaches nobody; and Marcus's attitude changing moves no digest that any player sees. Every player sees a social conflict between two of the characters, and its Willpower damage. The relay does all this by `viewer` alone and knows nothing of clans, Auspex or Willpower: who may see what is settled by the ruleset's audiences, in the engine (section 17). From stage six each player's status block shows their own Hunger; the player whose check was made against the wrong difficulty corrects it from their own page, and both pages show the replay; the host closes the night at dawn; and a narration flagged for naming the Prince's sire reaches the host's console, not the players. From stage seven, when the provider cannot be reached in the middle of a player's Rouse Check, all three pages say that the turn was not played, and any of the three can have it played again.

**Opposite check.** A d20 party of four joins the same way: the monsters' hit points, hidden by their schema's audience, reach no browser; the warlock's patron reaches only the warlock's player; initiative and damage reach everyone. The relay's paths, keys, numbering and refusals know nothing of any rules system. From stage six a d20 party's corrections, closing and status lines travel through the same paths and messages, and from stage seven so does its asking for a turn again.

## 20. Releases

Rests on: R-7, D-018, D-022, D-027, D-049, D-064, D-066, D-067, D-109, D-116, D-117, D-120, D-121, D-122, D-123.

A **release** is a set of ready-built files for other people to install, made from one version of the repository (D-066).

**The public repository** (D-121, D-122). Mythosline-AI is developed in the open, in a public repository of that name. It is a new one, public since 2026-12-22. The old repository's history was copied into it, with the user's email addresses replaced and their full name changed to Locksudo in every commit. The old repository stays private, as the archive, with its pull requests, so a commit named in the log or a brief by its hash is found only there. What goes public is everything in the repository: the code, the tests, the examples, this document, the log, the briefs, and the two documents about the user's own chronicle (D-123, item 15). Before it was made public, every commit of the copy was searched for keys, email addresses, the user's full name and paths from their computer. The user made it public, once they had confirmed the notice described below. Its front page, the README, says what the engine is, how to install it, that it needs the reader's own Anthropic key, and that one person runs the project and promises no support (D-123, item 16).

**Licences** (D-120; D-123, item 11). The engine's own files are under the MIT licence, with Locksudo named as the copyright holder for now. The licence file says that it does not cover the World of Darkness material in the three V5 examples, or the copies of it in `tests/`. Those rest on Paradox Interactive's **Dark Pack** agreement, under which fans may use that material, but not commercially. `examples/NOTICE.md` carries the copyright notice, the logo and the statement that the material is not official, which the agreement asks for, and the first lines of each example's `experience.toml` and README point to it. The agreement says nothing about AI; on 2026-12-22 the user confirmed that it covers the examples and those copies.

**When a release is made** (D-066; D-123, items 10 and 12). Pushing a **version tag**, a git tag made of `v` and a version number such as `v0.7.0`, starts the automated checks as every change does. If they pass on both target platforms, the same run makes two archives and publishes them as a release of the repository for that tag:

- a Windows zip, built in MSYS2's UCRT64 environment as every Windows build is;
- a Linux tar.gz, built inside an Ubuntu 22.04 container, so that it runs on that version, on Debian 12, and on later ones (it needs version 2.35 or later of the GNU C library).

A tag that goes on after the number, such as `v0.7.0-rc1`, makes a **release candidate**: the same archives, published but marked as not final. The checks done by hand (D-116) are made on a candidate's archives, and once they have all passed the final tag is put on the same commit. A check that fails means a fix, a new candidate, and that check again, with any other that the fix could have changed.

The first version is 0.7.0: the 0 says that formats may still change, and the 7 is the stage. Each program prints its version with `--version`: the tag's in a release, and `dev` in any other build. `mythosline --version` also prints the version of the front-end API and the save format it writes, such as `mythosline 0.7.0 (protocol 3, save format 4)`, so that a front-end can refuse an engine that does not fit it before it starts a session.

**What is in each archive**

```
mythosline-<version>-windows-x86_64/        (or mythosline-<version>-linux-x86_64/)
  bin/                 mythosline, mythosline-client, mythosline-relay; on Windows, the library files they load
  share/mythosline/
    page.html          the relay's page (section 19)
    examples/          v5_starter, v5_sample and v5_coterie, with their NOTICE.md and logo
    licences/          the engine's licence, each vendored library's, and on Windows
                       those of each library file shipped
  README.txt           how to run the three programs, and where the shipped libraries' source is
```

**On Windows** the archive is complete: it runs on a machine with no MSYS2, on Windows 10 version 1903 or later (section 3). The script that builds it finds the library files each program loads by following their imports, rather than by a list kept by hand, since MSYS2's packages change, and copies each from the UCRT64 environment with its package's licence files. They are libcurl and the libraries it loads, and GCC's run-time libraries. Some are under the LGPL, a licence that lets them be passed on as separate library files with its text and with their source to be had; MSYS2's source packages are that source, and the README says where they are. With the libcurl that uses Windows' own security library (section 4), HTTPS relies on the certificates Windows already holds, so the archive carries no file of certificates.

**On Linux** the archive holds the programs and their data, and uses the system's libcurl (on Debian and Ubuntu, the `libcurl4` package), as every Linux build does (D-018).

Neither archive ever carries Qt, the library the desktop app is built on: the app is packaged separately.

**Proving an archive.** One script builds the archive and another proves it. The release job runs both, and so can anyone with the build tools, so that they are tested before any tag exists. The proving script unpacks the archive into a clean directory, on Windows with MSYS2 taken off the path, and there:

- prints each program's `--version`;
- runs `validate` and `test` on the three examples;
- plays the stage-one scene's test case through the client, with `--scripted`;
- starts the relay with `--scripted` and fetches its page;
- runs `check-key` with a key that is wrong on purpose, and expects the provider to refuse it. That shows at no cost that the engine reaches the provider over HTTPS from the archive, so that a missing library or certificate shows here and not on a player's computer.

The Linux archive is proven in containers of Ubuntu 22.04, Ubuntu 24.04 and Debian 12.

**Installing from source.** `cmake --install <build directory> --prefix <directory>` installs the same layout under the prefix. The relay looks for its page beside itself and then in `../share/mythosline/`, so it finds it both in an unpacked archive and after an install.

**What a release promises, and what it does not.** Each version carries over the saves of the version before it (section 9); while the version begins with 0, nothing else about the formats is promised. Releases are not signed, so Windows may warn before it runs one, and there is no installer and no native package (D-066).

**V5 check and opposite check.** A release carries the engine and three V5 examples, and the engine in it knows no more of V5 than one built from source. A d20 experience is played with the same release by pointing the programs at its directory, and an archive with no example in it would still be the whole engine. Nothing in packaging belongs to any rules system.

## Parts written at later stages

Stage eight (after the first release) is written into this document if the user asks for it to be planned (D-109), with the entries deferred to it (section 2).
