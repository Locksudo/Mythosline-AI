Revision: 23

# Decision log: lightweight C++ engine for AI-run tabletop RPGs

This log records every design decision for the engine, in the order the decisions will be worked. "The next open entry" means the first entry below whose status is open. IDs are assigned once and never reused. "Stage N" (S1 to S5) refers to the build stages set out in D-001.

Statuses: open; settled; deferred until stage N; to reconfirm (D-xxx superseded); superseded by D-xxx.

---

## D-001: What are the provisional build stages?

- **Status:** settled
- **Chosen:** Five stages, each ending in something that runs and can be tested.
  - **S1:** One solo player and a tiny Vampire: The Masquerade 5th Edition (V5) scene, run end to end from a text console. The engine loads the experience from files, rolls dice, calls the AI model, checks and applies what the model proposes, and saves and loads. It also ships a command-line validator and a deterministic replay mode (fixed dice, scripted model replies).
  - **S2:** Enough of the V5 ruleset to cover the hard cases: Hunger dice, two kinds of damage, rising and falling resources, social conflict. Also limits on model context and cost.
  - **S3:** A front-end API, with one small client outside the engine that uses it.
  - **S4:** Group play for two to eight players, including turn order and information only one player or the Storyteller can see.
  - **S5:** Better tooling for authoring with several agents at once (ownership checks, linting), plus packaging.
- **Why:** Stage one is the smallest slice that works end to end and already exercises parallel-safe authoring (validator, deterministic replay). Later stages each add one concern.
- **Options rejected:** none recorded; the outline is provisional and can be revised.
- **Depends on:** none
- **To verify:** none
- **Notes:** none

## D-002: Which C++ standard, build system and target platforms, and what is the concrete hardware budget?

- **Status:** superseded by D-022
- **Chosen:** C++20, built with CMake, on Linux and macOS first. Windows is not promised and would be its own later decision. Hardware budget: 1 virtual CPU and 512 MB of RAM; the engine uses under 100 MB of resident memory with one session loaded, and under 50 ms of engine time per turn, not counting the call to the model.
- **Why:** C++20 is fully supported by GCC 11 and later, Clang 14 and later, and current MSVC, so Windows stays possible without being promised. CMake is the lowest-friction choice for third-party libraries and for coding agents. The budget matches the cheapest common cloud instance and turns "lightweight" into numbers that can be tested.
- **Options rejected:** C++17 on Linux, macOS and Windows from day one (loses concepts, `std::span`, `std::format` and designated initialisers, and carries three-platform testing from stage one); C++23 (needs recent compilers, which hurts on older toolchains); Meson or Bazel in place of CMake (most C++ libraries and coding agents assume CMake). Closes off modules and C++23 library features for now.
- **Depends on:** D-001
- **To verify:** none (confirmed on 2026-11-23)
- **Notes:** none


## D-022: Which platforms does stage one target, now that MSYS2 is the build toolchain? (replaces D-002)

- **Status:** settled
- **Chosen:** Windows through the UCRT64 environment of MSYS2 (a software distribution that provides the GCC compiler and Unix-style build tools on Windows), plus Linux. macOS is not promised. Everything else in D-002 carries over unchanged: C++20, built with CMake; hardware budget of 1 virtual CPU and 512 MB of RAM, with the engine using under 100 MB of resident memory with one session loaded and under 50 ms of engine time per turn, not counting the call to the model.
- **Why:** On 2026-11-23 the user said that MSYS2 is their organisation's compiler toolchain for this project, which means building on Windows; D-002 had left Windows unpromised. Windows is where the organisation builds, and Linux is where a cheap server runs, so those two are the concrete needs. UCRT64 provides GCC, CMake and libcurl as packages.
- **Options rejected:** Windows, Linux and macOS (three platforms tested from stage one, for one that nobody has said they will use); Windows only (cheapest to test, but gives up the Linux server that requirement 7 has in mind). Cost accepted: two platforms to test from stage one, and the deterministic tests must give identical results on both. Closes off Microsoft's own compiler (MSVC) and macOS for now; either would be a later decision. Also closes off modules and C++23 library features for now, as D-002 did.
- **Depends on:** D-001
- **To verify:** none (confirmed on 2026-11-23: MSYS2's documentation recommends UCRT64, and the user confirmed the organisation sets no standard environment and can use UCRT64)
- **Notes:** Briefs must give build and test commands for both platforms. Save and load (D-007) must check that write-then-rename replaces an existing file on Windows. Stage-one build (2026-11-24): the hardware budget has been measured only on the development machine (about 10 MB of memory and 0.1 ms per turn), not yet on a machine with 1 virtual CPU and 512 MB of RAM; that measurement is still to be made. The Windows command-line gap is logged as D-027.

## D-003: What is the data file format?

- **Status:** settled
- **Chosen:** TOML for all experience data files.
- **Why:** TOML is strictly typed, allows comments and multi-line strings, and has no significant indentation for an authoring agent to get wrong. Its strictness is what makes a validator trustworthy. It reads best when files are flat, which suits parallel authoring, because small flat files are easy to keep to one owner each.
- **Options rejected:** YAML (implicit typing surprises, indentation errors that parse silently into the wrong shape, heavy parsers); JSON (no comments and no multi-line strings, which makes scene text painful); a custom format (the parser, documentation and editor support would all be ours to maintain). Closes off deeply nested data within a single file.
- **Depends on:** D-001
- **To verify:** none
- **Notes:** Keep the file layout flat.

## D-016: Which TOML parser does the engine use?

- **Status:** settled
- **Chosen:** toml++, vendored into the repository as a single header, included from one source file only, behind the engine's own small loader interface so that no other engine code sees its types.
- **Why:** What it does for the engine: parses TOML and reports the source line and column of every value, which the validator needs so that an agent can fix its own file. Confining it to one source file contains its compile-time cost, and the loader interface makes it replaceable.
- **Options rejected:** toml11 (similar weight, more template-heavy interface); a small C parser such as tomlc99 (a C interface to wrap, weaker error positions, less certain upkeep); writing our own (several weeks of work plus a conformance suite, for no gain to the engine). Doing without this dependency would mean writing our own parser.
- **Depends on:** D-022, D-003
- **To verify:** none (confirmed on 2026-11-23)
- **Notes:** Reconfirmed unchanged on 2026-11-23 after D-022 superseded D-002.

## D-004: What is the embedded scripting language?

- **Status:** superseded by D-020
- **Chosen:** Lua 5.4, vendored as source and bound through its plain C API behind one small wrapper, with no binding library. Scripts get no access to files, the network, the clock or random numbers; dice come only from the engine.
- **Why:** What it does for the engine: runs the rule logic that data cannot express. Lua is about 30,000 lines of C, is built for embedding, is easy to sandbox by leaving out its standard libraries, and is a language AI models write fluently. Routing all randomness through the engine is what makes replay exact.
- **Options rejected:** Luau (optional types and a designed-in sandbox, but a much larger C++ codebase to build and track); QuickJS (bigger runtime, and a wide standard library that takes more work to lock down); our own small expression language (we would design and maintain a language that is outgrown the first time a rule needs a loop or a table). Doing without this dependency would mean that last option. Closes off static type checking of scripts.
- **Depends on:** D-002
- **To verify:** checked on 2026-11-23 and found partly false: Lua is MIT licensed, but 5.5 is now the current line and 5.4 will have no further releases. This led to D-020.
- **Notes:** Because scripts are untyped, the validator (D-011) must run them against test cases.

## D-020: Which Lua version does the engine embed? (replaces D-004)

- **Status:** settled
- **Chosen:** Lua 5.5, the current supported line, in place of 5.4. Everything else in D-004 carries over unchanged: Lua is vendored as source and bound through its plain C API behind one small wrapper, with no binding library. Scripts get no access to files, the network, the clock or random numbers; dice come only from the engine.
- **Why:** A check on 2026-11-23 found that Lua 5.5 was released in December 2025 and that 5.4 ended at 5.4.9 with no further releases. The sandbox is the engine's main defence against a bad script, so it should sit on a version that still receives fixes. The reasons for choosing Lua given in D-004 still hold. What it does for the engine: runs the rule logic that data cannot express.
- **Options rejected:** staying on Lua 5.4.9 (frozen and widely known, but no further fixes, including security fixes, in the component that runs agent-written code); reconsidering the language altogether (reopens a choice whose reasons have not changed). Cost accepted: 5.5 is under a year old, so AI models have seen less code written for it, though the language is nearly identical to 5.4 for the scripts this engine needs. Doing without this dependency would mean writing our own expression language. Closes off static type checking of scripts.
- **Depends on:** D-022
- **To verify:** none (Lua's MIT licence and the status of 5.5 were confirmed on 2026-11-23)
- **Notes:** Because scripts are untyped, the validator (D-011) must run them against test cases. Reconfirmed unchanged on 2026-11-23 after D-022 superseded D-002.

## D-005: How is an experience laid out on disk, and how do content IDs and references between files work?

- **Status:** settled
- **Chosen:** One entity per file, with a directory per domain (`rules/`, `setting/`, `scenes/`, `characters/`). An entity's ID is taken from its path: `scenes/elysium_gate.toml` is `scene.elysium_gate` and nothing else can be. Each authoring agent owns a directory. Shared facts about the world live in `setting/facts/` as entities that other content cites by ID instead of restating. A top-level `experience.toml` names the experience and the owner of each directory.
- **Why:** ID collisions become impossible by construction instead of by checking, ownership is a directory, and references read as plain names that people and agents can review.
- **Options rejected:** one entity per file with the ID declared inside the file (two agents can declare the same ID, and name and ID drift apart); a few large files per domain (agents in the same domain edit the same file); generated opaque IDs such as UUIDs (unreadable references that agents mistype and people cannot review). Closes off free renaming of files, because renaming a file changes its ID.
- **Depends on:** D-003
- **To verify:** none
- **Notes:** The validator (D-011) must report every dangling reference with file and line.

## D-006: How is game state modelled?

- **Status:** settled
- **Chosen:** A generic entity store with a schema declared by the ruleset, changed only through logged operations. Each entity (a character, a scene, an item) holds named values of a few kinds: integer, boolean, text, reference to another entity, and list. The ruleset's TOML says which values each kind of entity has and their ranges. Every change is one of a handful of operations (set, adjust, add to list, remove from list) that the engine checks against the schema and appends to a log.
- **Why:** The operation log is the piece everything else leans on: a save is a snapshot plus the log, a replay is the log, and a model proposal is a list of operations to check. The store keeps the engine system-agnostic. A V5 Health tracker is three integers (size, superficial, aggravated) with a script rule for overflow, and Hunger is one integer from 0 to 5; a d20 character is hit points and ability scores in the same store. So the engine needs no "tracker" type.
- **Options rejected:** state kept in Lua tables (the engine cannot check a change, save exactly or explain what happened); an entity-component system (machinery built for thousands of objects per frame, where this engine has dozens per turn); compiled C++ types per rules system (breaks requirement 4). Closes off free-form state invented by scripts at run time.
- **Depends on:** D-003, D-020, D-005
- **To verify:** none
- **Notes:** The store must leave room for per-viewer visibility (D-014). Reconfirmed unchanged on 2026-11-23 after D-020 superseded D-004.

## D-007: How is state saved and loaded?

- **Status:** settled
- **Chosen:** A save is a directory of plain text: a snapshot of the store plus the append-only operation log. Each operation is appended as one line of JSON as it happens. The snapshot is rewritten every so often by writing a new file and renaming it into place. Loading reads the snapshot and replays the log lines after it. Each save records the experience's name and a hash of its content, so that loading against changed experience files is detected.
- **Why:** The log already exists (D-006), so saving is mostly writing it down, and text saves let an agent or a person read exactly what happened. The JSON comes from the same library the model backend needs, which is logged as its own dependency under D-009.
- **Options rejected:** SQLite (a large dependency for what is, in stage one, one writer appending rows); a custom binary format (opaque to people and agents, needs its own versioning and tools); the log alone replayed from the start (load time grows with session length, and edits to the experience can invalidate old saves). Closes off concurrent writers to one save; that would be the moment to revisit SQLite, most likely at stage 4.
- **Depends on:** D-006
- **To verify:** none
- **Notes:** The JSON library is a dependency to be logged under D-009.

## D-008: What does the engine decide and what does the model decide, and how does the engine check what the model proposes before applying it?

- **Status:** settled
- **Chosen:** The model acts only through tool calls that invoke actions the ruleset declares. The model narrates in free text and judges what a situation calls for. To change anything it calls an action by ID with arguments (for example, a check with a named pool and difficulty). The engine validates the call against the action's declared parameters, rolls any dice, runs the action's Lua, applies the resulting operations and returns the outcome for the model to narrate. A rejected call goes back to the model with the reason, up to a retry limit. A ruleset may also mark some values as directly writable by the Storyteller, for judgement calls such as a character's attitude.
- **Why:** The model never touches dice or raw state; it can only ask for things a ruleset author defined, so every change is checked twice, by declared parameters and by schema. V5 and a d20 game differ only in which actions the ruleset declares.
- **Options rejected:** one structured reply per turn holding narration and proposed operations together (the model must narrate before it knows how the dice fell, or a second call is needed anyway); the engine drives and the model only classifies player intent and narrates computed results (most exact, but removes the Storyteller's judgement); free text with changes extracted afterwards (unreliable, and nothing can be checked before the player sees it). Cost accepted: several model round trips in a busy turn. Closes off providers without tool calling.
- **Depends on:** D-020, D-006
- **To verify:** none
- **Notes:** The model interface (D-009) must carry tool calls. Reconfirmed unchanged on 2026-11-23 after D-020 superseded D-004.

## D-009: What is the shape of the model interface and the Anthropic backend, including the HTTP/TLS dependency?

- **Status:** settled
- **Chosen:** One blocking call, `complete(Request) -> Response`, behind an abstract `ModelBackend`. A request is the system text, the conversation so far (text, tool calls, tool results), the tool definitions and a token limit. A response is text and tool calls, the reason the model stopped, and token counts. Stage one has two implementations: the Anthropic backend, and a scripted backend that replays canned replies. The dependencies behind the Anthropic backend are logged separately as D-017 and D-018.
- **Why:** It is thin and provider-neutral, and the interface earns its place because two concrete things use it in stage one.
- **Options rejected:** the same with streaming from the start (partial-output handling, cancellation and a harder replay format before any front-end exists to show it); a higher-level interface that runs the whole tool loop inside the backend (not thin, and the engine loses the point where it checks each call); mirroring Anthropic's request and response types exactly (not provider-neutral). Cost accepted: a player sees narration only when it is complete. Closes off provider-specific features such as prompt caching for now; those belong with D-012 at stage 2.
- **Depends on:** D-008
- **To verify:** none (confirmed on 2026-11-23)
- **Notes:** Streaming is deferred to stage 3 and is settled with D-013. The API check on 2026-11-23 found two stop reasons beyond the ordinary ones, a pause and a refusal; the Anthropic backend must handle both. Current Anthropic models also return reasoning blocks that must be sent back unchanged within a turn; the interface carries them as opaque blocks that the engine does not read, and the system text stays fixed for the length of a turn (approved with the briefs, D-024). On 2026-11-25 the stage-three agenda moved streaming out of D-013: it is now settled by D-041. From stage three, D-041 adds one argument to `complete`, a function that receives the reply's text in pieces and may be empty; the call still blocks and still returns the whole `Response`, so this entry's choice of one blocking call stands, and the cost it accepted (narration seen only when complete) is lifted for front-ends that stream. Approved by the user on 2026-11-25: D-041 extends this entry and does not supersede it.

## D-017: Which JSON library does the engine use?

- **Status:** settled
- **Chosen:** nlohmann/json, vendored as a single header and kept out of the engine's public headers.
- **Why:** What it does for the engine: reads and writes JSON for the model API (D-009) and for saves (D-007). It is the most widely used C++ JSON library and coding agents know it well. Its cost is compile time, which keeping it out of public headers limits.
- **Options rejected:** simdjson (fast, but parsing only, so a second way to write JSON would be needed); writing our own (about a week of work and a source of subtle bugs in escapes and numbers). Doing without this dependency would mean writing our own.
- **Depends on:** D-022, D-007, D-009
- **To verify:** none (confirmed on 2026-11-23)
- **Notes:** Reconfirmed unchanged on 2026-11-23 after D-022 superseded D-002.

## D-018: How does the engine make HTTPS calls?

- **Status:** settled
- **Chosen:** libcurl from the operating system, used only inside the Anthropic backend's source file.
- **Why:** What it does for the engine: makes the encrypted HTTPS call to the model provider, including certificates, proxies and timeouts. It is already present on nearly every Linux and macOS machine, and it stays behind `ModelBackend`, so nothing else links to it. The scripted backend needs no network, so tests build and run without it.
- **Options rejected:** cpp-httplib plus OpenSSL (a nicer C++ interface, but two dependencies where libcurl is one); running the `curl` program as a child process (nothing to link, but passing the API key and large request bodies safely across a process boundary is fragile). Doing without this dependency would mean that last option. Cost accepted: libcurl is linked from the system, not vendored, so a build machine needs its development package.
- **Depends on:** D-022, D-009
- **To verify:** none (confirmed on 2026-11-23)
- **Notes:** On Windows, libcurl comes from the MSYS2 package, not from the operating system. Reconfirmed unchanged on 2026-11-23 after D-022 superseded D-002.

## D-010: How is determinism achieved (random number generator, replay, scripted model replies)?

- **Status:** settled
- **Chosen:** The engine has its own small seeded random number generator (PCG32, about twenty lines of our own code), so the same seed gives the same dice on every compiler. Every roll is logged. Test cases are hand-written TOML files giving the player's inputs, the model's canned replies, and either a seed or an explicit list of dice, followed by the state expected at the end. Capturing a live session into a test case is offered as a convenience.
- **Why:** Authoring agents can test their work with no human and no model cost, and the same inputs give the same result on any machine. An explicit dice list lets an agent test a rare case directly, such as a V5 roll where a Hunger die shows a 1, without hunting for a seed that produces it. A d20 test is the same kind of file with different dice.
- **Options rejected:** the standard library's generator and distributions (`std::uniform_int_distribution` gives different results on different standard libraries, so a test passing on Linux can fail on macOS); record and replay only (every new test costs model calls, and an agent cannot write a test for a case that has not happened). Cost accepted: canned replies must be written by hand or captured once from a live session. Closes off, permanently, the use of wall-clock time or any other outside input inside the engine's turn logic.
- **Depends on:** D-020, D-006, D-009
- **To verify:** none
- **Notes:** Capturing a live session into a test case is left out of stage one (approved with the briefs, D-024). Reconfirmed unchanged on 2026-11-23 after D-020 superseded D-004.

## D-011: What do the validator and the command-line tooling do?

- **Status:** settled
- **Chosen:** One command-line program with three subcommands. `validate` parses every file, checks it against the schema, resolves every reference, loads every script and checks that each action's script matches its declared parameters. `test` runs the experience's test cases (D-010). `play` is the stage-one text console. Problems print as `file:line:column: message`, the exit code is zero only on success, and `--only <directory>` limits the report to one agent's part while others are mid-edit. Test cases live in a `tests/` sub-directory of each domain, so the agent that owns a domain owns its tests.
- **Why:** An authoring agent can check its own work from the command line with no human, and no shared test file exists for agents to fight over.
- **Options rejected:** separate programs for validating, testing and playing (three build targets and three sets of options over the same library, for no gain at this size); validating only when a game starts (an agent could find its mistakes only by playing, which costs model calls and cannot be scripted). Cost accepted: one binary carries everything, including the console.
- **Depends on:** D-003, D-020, D-005, D-006, D-008, D-010
- **To verify:** none
- **Notes:** Ownership checking and style linting are deferred as D-019. Reconfirmed unchanged on 2026-11-23 after D-020 superseded D-004. As built in stage one, `validate --only` cannot report one directory's script problems while another directory is broken; logged as D-026. From stage three the one program gains a fourth subcommand, `serve`, which runs a session for a front-end through the API (D-013) and takes `--scripted <test-case file>` (D-042); it is written up in `DESIGN.md` sections 13 and 15. Approved by the user on 2026-11-25: `serve` is a fourth subcommand of the one program, and this entry's reasoning (one binary) holds.

## D-021: Is `DESIGN.md` approved as the architecture document and staged build plan?

- **Status:** superseded by D-022
- **Chosen:** Approved by the user on 2026-11-23, at `DESIGN.md` revision 5 (reissued as revision 6 with only its status line changed).
- **Why:** No entry was open or awaiting reconfirmation, and every fact that stage one relies on had been confirmed.
- **Options rejected:** none
- **Depends on:** D-001, D-022, D-003, D-016, D-020, D-005, D-006, D-007, D-008, D-009, D-017, D-018, D-010, D-011
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded.

## D-023: Is `DESIGN.md` approved as the architecture document and staged build plan, after the platform change in D-022?

- **Status:** superseded by D-025
- **Chosen:** Approved by the user on 2026-11-23, at `DESIGN.md` revision 7 (reissued as revision 8 with only its status line changed).
- **Why:** D-022 replaced D-002 and returned the design to Draft. The four entries that rested on D-002 were reconfirmed, no entry was open, and every fact that stage one relies on had been confirmed.
- **Options rejected:** none
- **Depends on:** D-001, D-022, D-003, D-016, D-020, D-005, D-006, D-007, D-008, D-009, D-017, D-018, D-010, D-011
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded. `DESIGN.md` revision 9 adds section 6's rules for script authors, the limits its sandbox enforces and its known gaps, approved by the user on 2026-11-23 and 2026-11-24 at the sign-off of BRIEF-S1-06; no earlier decision changed. D-025 adopts revision 9 as the record and returns the design to Draft (revision 10) until it is approved again.

## D-024: Are the stage-one briefs approved?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-23: `BRIEF-S1-01-skeleton.md` to `BRIEF-S1-10-sample-and-acceptance.md`, each at revision 1, quoting `DESIGN.md` revision 8. Run order: brief 01 runs alone; then 02, 03, 04 and 05 run in parallel; 06 starts once 03 is done and 07 once 02 and 03 are done, and those two run side by side; then 08, 09 and 10 in order. The approval covers the detailed choices the briefs made where the design was silent: reasoning blocks carried unchanged through the model interface; an entity's kind taken from its directory's name; one schema value per trait; every content kind needing a schema; `engine.roll(count, sides, tag)` with every roll logged; the log never truncated, the snapshot rewritten after every turn, and the log keeping the player's text and the narration; the model given earlier turns as plain text plus all current state (replaced at stage 2); the Storyteller's direct writes made through a built-in `engine.set_value` tool; an optional per-turn `results` check in test cases; limits of 4,096 tokens per model call, 3 rejected calls and 8 model calls per turn, and 1 million instructions and 16 MB of memory per script; the program named `engine` for now; a default model of `claude-opus-5-5`; testing with CTest and a small helper, with no new dependency.
- **Why:** The briefs stand alone, quote the approved design, and parallel briefs never touch the same files.
- **Options rejected:** none
- **Depends on:** D-023
- **To verify:** none
- **Notes:** If the design returns to Draft, any brief that quotes a changed section is reissued and this approval is sought again. Later stages are not to be planned or briefed until the user says to go on. Stage-one build (2026-11-24, engine repository at commit 3887136): all ten briefs are built. Still unfinished: the live check of `play` against the Anthropic backend (save, stop, load and continue), written out as `tests/acceptance/LIVE_CHECK.md` for the user to run by hand on Windows and Linux, including typing non-ASCII text and ending input with Ctrl+Z in a real Windows console. Brief wording to correct at the next docs pass: BRIEF-S1-07 on how a default that does not fit is reported (build call 07-2); BRIEF-S1-08 on a tool-use reply with no tool calls, which ends the turn like a finished reply (08-4); BRIEF-S1-10 live-check step 5, where only `.toml` and `.lua` files outside `tests/` change the content hash (10-2); and the CTest pass line every brief quotes, which CTest 4.x prints as `100% tests passed out of N`. Briefs 06 and 08 quote sections 6 and 11 as they stood at `DESIGN.md` revision 8; both were built before those sections changed, so they stay at revision 1 as a historical record, and no fresh approval of the briefs was sought (the user's choice, 2026-11-24). On 2026-11-25 the user approved the same for BRIEF-S1-01, -04, -08 and -09, which quote sentences changed in `DESIGN.md` revision 16 (see D-040).

## D-025: Are the changes to `DESIGN.md` section 6 made during the stage-one build adopted as the record?

- **Status:** settled
- **Chosen:** Adopted as made in the engine repository's `DESIGN.md` revision 9: the rules for script authors that the sandbox cannot enforce, the extra limits the sandbox enforces (a roll tag of at most 64 bytes, at most 1,000 `engine.roll` calls per run, sealed metatables, no `__gc` or `__mode`, and the refused `string.format` forms), and the two known gaps (the instruction limit does not count time inside the string library; a run that reaches the 16 MB memory limit can fail at a different point after a resume). The design returns to Draft until it is approved again.
- **Why:** The changes were made and accepted by the user during the stage-one build, at the sign-off of BRIEF-S1-06 on 2026-11-23 and 2026-11-24, and the project's copy of the design had fallen behind the repository's.
- **Options rejected:** none
- **Depends on:** D-020
- **To verify:** none
- **Notes:** `DESIGN.md` is reissued as revision 10 with the status "Draft". Approval of the design, and of any brief that quotes a changed section, is to be sought again.

## D-026: Should `validate --only` check one agent's scripts while another agent's directory is broken?

- **Status:** deferred until stage 5
- **Notes:** Raised by the stage-one build (call 09-2). As built, scripts load only when the whole game builds with no problems, so `validate --only rules` cannot report the rules agent's script problems while another agent's directory is broken. This falls short of D-011's purpose: one agent checking its own part while others are mid-edit.

## D-027: How does the command-line program receive arguments on Windows that fall outside the ANSI code page?

- **Status:** deferred until stage 5
- **Notes:** Raised by the stage-one build (call 09-4). On Windows, `main()` receives its arguments in the ANSI code page, so an experience or save path holding characters outside that code page cannot be named on the command line. A known gap against D-022. Reading the command line with `GetCommandLineW` would fix it.

## D-028: Should each script run be fully isolated from every other run?

- **Status:** deferred until stage 5
- **Notes:** Raised by the stage-one build (call 06-3), where it was left deferred with no stage named. In stage one `engine` is read-only, and keeping nothing between runs is a written rule for script authors (`DESIGN.md` section 6, D-025) that the sandbox does not enforce.

## D-029: When the engine refuses a model reply mid-turn, what happens to calls already applied earlier in that turn?

- **Status:** settled
- **Chosen:** Keep what was built in stage one. Only the refused reply is dropped; calls applied earlier in the turn stay applied and logged.
- **Why:** Each call is already checked and logged on its own, and a roll the players have seen should stand, in V5 as much as in a d20 game.
- **Options rejected:** roll back the whole turn (needs a snapshot per turn and rework, and a retry could fish for a better roll); roll back state but keep the dice (the most machinery, with pinned rolls replayed). Closes off treating a turn as one atomic unit: a front-end must not assume a turn applies all or nothing.
- **Depends on:** D-008, D-009
- **To verify:** none
- **Notes:** Raised by the stage-one build (call 08-7). `DESIGN.md` section 11's line on refusals is reworded to match.

## D-030: Does the user approve `DESIGN.md` revision 10 as the architecture document and staged build plan?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-24, after the stage-one build check, at `DESIGN.md` revision 10 (reissued as revision 11 with only its status line changed).
- **Why:** D-025 adopted the section 6 changes made during the stage-one build and returned the design to Draft; D-029 settled how a refusal mid-turn is handled and section 11 was reworded to match.
- **Options rejected:** none
- **Depends on:** D-025, D-029
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded. This approval covers the design up to revision 11. A further approval is sought for the stage-two additions (D-012, D-031, D-032; `DESIGN.md` revision 12).

## D-019: How does the tooling check that an agent changed only the files it owns, and what style linting is offered?

- **Status:** deferred until stage 5
- **Notes:** Raised by D-011. Stage one records each directory's owner in `experience.toml` (D-005) but does not enforce it.

## D-012: How does the engine build context for the model and keep model cost within a limit?

- **Status:** settled
- **Chosen:** A window of recent turns kept word for word, plus a running summary. When the oldest turns are about to fall out of the window, one extra model call folds them into a summary, which is kept in the save. The context is laid out in a fixed order: unchanging material first (standing instructions, action definitions, setting facts), then the scene and the summary, then a snapshot of current state rendered afresh by the engine every turn, then the recent turns.
- **Why:** State stays exact because the engine renders it, so the summary only has to carry story (for example, a promise a non-player character made that left no mark in state). The fixed order leaves room for provider caching without an interface change.
- **Options rejected:** a sliding window only (the Storyteller forgets story that left no mark in state); retrieval over past turns (a search or embedding dependency and far more machinery, which strains R-7); sending everything (cost has no ceiling, and the stage-two test cannot be met). Cost accepted: an occasional extra model call, and summary wording that the engine cannot check. Closes off exact recall of the wording of old turns, and retrieval unless a later stage shows a need.
- **Depends on:** D-006, D-007, D-008, D-009
- **To verify:** none (confirmed by the user on 2026-11-24 against Anthropic's documentation)
- **Notes:** Stage one includes only a basic token cap on each model call. Settled on 2026-11-24. Summaries and secrets in group play are a matter for D-014 at stage 4. The facts this entry relied on were confirmed by the user on 2026-11-24 against Anthropic's documentation: a free token-counting endpoint exists and gives an estimate; prompt caching matches the exact bytes of tools, then system, then messages, up to a marked point, with a 5-minute lifetime by default.

## D-031: How does the engine measure the size of a context, and where is the budget set?

- **Status:** settled
- **Chosen:** Measure from what the provider reports. Each `Response` already carries the tokens used; the engine takes the last reported figure, adds a cautious estimate for the text added since, and folds old turns into the summary when that passes the budget. Two numbers are set in `experience.toml`, with engine defaults behind them and an override at launch: a context budget per call, which triggers the summary, and an optional ceiling on tokens per session, at which the engine stops calling the model, tells the player, and leaves the save intact. The scripted backend reports token counts, so the budget test is repeatable with no network.
- **Why:** No interface change and no dependency.
- **Options rejected:** asking the provider to count before each call (an extra round trip per call, and a second interface method that the scripted backend must fake); bundling a tokeniser library (a dependency that fits one provider, against R-2 and R-7). Closes off a hard guarantee that no single call exceeds the budget: a call can overshoot by a small margin.
- **Depends on:** D-012, D-009, D-005
- **To verify:** none
- **Notes:** Settled on 2026-11-24. The key names in `experience.toml` are settled in the stage-two brief. The figure taken as "tokens used" must be the whole prompt; once caching is on (D-032) the Anthropic backend has to add the cached token counts to it (see D-032's notes). Brief-level choices made in BRIEF-S2-05, shown to the user on 2026-11-24: the cautious estimate of a text is its length in bytes divided by 3, rounded up; folding starts when the estimate is above the budget and the window holds more than 2 earlier turns, and the oldest turns are chosen, the estimate falling by each one's size, while it is still above three quarters of the budget and more than 2 turns would remain, so the window never drops below the 2 most recent earlier turns; a summary call's reply is capped by `SessionOptions::summary_max_tokens`, 1,024 tokens by default; if the summary call fails (it throws `ModelError`, is refused or returns no text), nothing is folded, the player is told, and that turn is played with the window as it was, so the turns it would have folded are still sent in full. Brief-level choice made in BRIEF-S2-06, shown to the user on 2026-11-24: a test case that continues a session from its save part way through is played with a save in a temporary folder, made fresh for the test and removed when the test ends, whether it passed or failed.

## D-032: Does provider caching of the repeated part of the context enter the model interface?

- **Status:** settled
- **Chosen:** Backend only. The interface stays as it is; the Anthropic backend marks the system text and tool definitions as cacheable on its own, since D-012 puts them first and they do not change during a session.
- **Why:** Most of the saving, with no change to the thin seam (R-2); the scripted backend is untouched.
- **Options rejected:** a neutral "stable up to here" hint in `Request` (a new field that only one backend would use); no caching yet (full price for the repeated prefix on every call, and the turn loop in `DESIGN.md` section 10 makes several calls a turn). Closes off caching the scene and summary layer until a second user justifies a hint.
- **Depends on:** D-009, D-012, D-031
- **To verify:** none (confirmed by the user on 2026-11-24 against Anthropic's documentation)
- **Notes:** Settled on 2026-11-24. For the stage-two brief: the stage-one Anthropic backend reads only the reply's `input_tokens` (`src/model/anthropic_json.cpp`). Anthropic's documentation describes `input_tokens` as the tokens after the last cache breakpoint, with cached tokens reported separately, so the backend must report the sum of all three figures once it marks content cacheable. The system text must then hold only the unchanging material of D-012; the scene, summary and state go after it. The facts this entry relied on were confirmed by the user on 2026-11-24 against Anthropic's documentation: content is marked cacheable with `cache_control` (up to 4 points per request; marking the last tool caches the tool list); the minimum cacheable length is 512 tokens on Claude Opus 5.5 and Opus 5, and a shorter prefix is simply not cached; `input_tokens` excludes cached tokens, which are reported as `cache_creation_input_tokens` and `cache_read_input_tokens`.

## D-033: Does the user approve `DESIGN.md` revision 12, with the stage-two additions (section 14, the filled-in stage 2, sections 9 and 11)?

- **Status:** superseded by D-038
- **Chosen:** Approved by the user on 2026-11-24, at `DESIGN.md` revision 12 (reissued as revision 13 with only its status line changed), including the details added in section 14: the session's running token total is kept in the save; the system text holds only the unchanging material; the context is fixed within a turn; the state snapshot wins where the summary disagrees with it; and the last stage-two test needs one live Anthropic call.
- **Why:** D-012, D-031 and D-032 settled context and cost for stage two, and the design was updated to match; their facts to verify were confirmed.
- **Options rejected:** none
- **Depends on:** D-012, D-031, D-032, D-030
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded. `DESIGN.md` revision 14 applies eleven wording changes so that the design agrees with D-034 to D-036, chosen by the user on 2026-11-24; no earlier decision changed. D-038 returns the design to Draft until it is approved again.

## D-034: What counts as the unchanging "setting facts" in the context?

- **Status:** settled
- **Chosen:** Every entity as it stood when the session began (the game's initial state) goes in the unchanging part of the context, in the system text with the standing instructions, so it is cached with them. The state snapshot given at the start of each turn lists only the values that now differ from those starting values. The standing instructions tell the Storyteller that a value in the snapshot replaces the starting value it names.
- **Why:** The engine knows nothing of any rules system, so it cannot tell a setting fact from any other entity. The initial state is exact, the same for every rules system, and fixed for the whole session, so the whole setting is cached (D-032) and the snapshot stays small.
- **Options rejected:** an experience naming in `experience.toml` the kinds whose entities never change (for example `fact`, `attribute`, `skill`), with those in the unchanging part and everything else snapshotted in full each turn (clearer for the model, but a new key, and the engine would have to refuse changes to those kinds); only the instructions in the unchanging part, with every value of every entity in the snapshot each turn, as in stage one (simplest, but nothing about the setting is cached and the snapshot grows with the experience). Cost accepted: the model reads a value in the snapshot as overriding the starting value, rather than seeing each value once.
- **Depends on:** D-006, D-012, D-032
- **To verify:** none
- **Notes:** Settled on 2026-11-24: the user's answer to open question Q-1 in BRIEF-S2-05.

## D-035: What is the engine's default context budget per call?

- **Status:** settled
- **Chosen:** 60,000 tokens (`kDefaultContextTokens` in `include/engine/game.hpp`), used when `experience.toml` sets no `context_tokens` in its `[budget]` table and the session is given none of its own (from `--context-tokens` or a test case's `context_tokens`).
- **Why:** The figure the design's illustration gives, and a middle course between the cost of each call and how often a summary call is needed.
- **Options rejected:** 30,000 tokens (cheaper per call, more summary calls); 100,000 tokens (fewer summaries, dearer calls).
- **Depends on:** D-031
- **To verify:** none
- **Notes:** Settled on 2026-11-24: the user's answer to open question Q-2 in BRIEF-S2-02.

## D-036: What does "within budget" mean in the stage-two test of the scripted long session?

- **Status:** settled
- **Chosen:** The engine's own estimate of each turn's context, after folding, stays within the context budget, with no margin: the long session's test case sets `context_at_most` to its budget, and every turn must meet it. What a scripted session cannot show (the growth from tool calls within a turn, and the distance between the estimate and the provider's count) is left to the live check, which prints the real figures.
- **Why:** In a scripted session the reported token counts are chosen by the test, not measured, so a check of the bytes actually sent would mean something only if the canned counts were kept close to them. The estimate is what the engine decides by, so checking it with no margin tests the folding rule exactly.
- **Options rejected:** measuring every request actually sent, at a third of its bytes per token, and allowing 10% over the budget (the canned token counts must then be kept close to the real sizes for the test to mean anything); setting no figure in stage two (the long session shows only that folding happens and that the estimate falls after it). Closes off a scripted test of the size of each request actually sent; as D-031 says, there is no hard guarantee that a call stays within the budget.
- **Depends on:** D-010, D-031
- **To verify:** none
- **Notes:** Settled on 2026-11-24: the user's answer to open question Q-3 in BRIEF-S2-06 and BRIEF-S2-07.

## D-037: Does the user approve the stage-two briefs BRIEF-S2-01 to BRIEF-S2-07?

- **Status:** superseded by D-038
- **Chosen:** Approved by the user on 2026-11-24, at overview level: asked whether they approved the seven stage-two briefs as a whole, they answered "From a overview they look good. We will see how they land :)". The approval covers `BRIEF-S2-01-v5-hard-cases.md`, `BRIEF-S2-03-save-summary-usage.md` and `BRIEF-S2-04-anthropic-caching.md` at revision 1, and `BRIEF-S2-02-budget-settings.md`, `BRIEF-S2-05-session-context.md`, `BRIEF-S2-06-command-line.md` and `BRIEF-S2-07-acceptance.md` at revision 2 (reissued only to replace their open questions with D-034, D-035 and D-036), all written against `DESIGN.md` revision 13. Run order: 01, 02, 03 and 04 run in parallel; 05 starts once 02 and 03 are merged; 06 once 04 and 05 are merged; 07 once 01 and 06 are merged. Briefs that run in parallel never change the same files.
- **Why:** The briefs build stage two as the approved design (D-033) and D-034 to D-036 define it, each brief stands alone, and parallel briefs never touch the same files.
- **Options rejected:** none
- **Depends on:** D-033, D-034, D-035, D-036
- **To verify:** none
- **Notes:** If the design returns to Draft, any brief that quotes a changed section is reissued and this approval is sought again. The approval also covers the brief-level choices recorded in the notes of D-031. The user reviewed the briefs at overview level, so anything a build finds wrong or unsettled comes back through each brief's report. D-038 changed sentences of `DESIGN.md` that all seven briefs quote, and returned the design to Draft (revision 14). The briefs are reissued with those quotations updated and nothing else changed: `BRIEF-S2-01-v5-hard-cases.md`, `BRIEF-S2-03-save-summary-usage.md` and `BRIEF-S2-04-anthropic-caching.md` at revision 2, and `BRIEF-S2-02-budget-settings.md`, `BRIEF-S2-05-session-context.md`, `BRIEF-S2-06-command-line.md` and `BRIEF-S2-07-acceptance.md` at revision 3. This approval is to be sought again for them.

## D-038: Should `DESIGN.md` be corrected now, after D-034?

- **Status:** settled
- **Chosen:** B: apply all eleven wording changes, reissue all seven stage-two briefs, and seek both approvals again. `DESIGN.md` becomes revision 14, with the status "Draft". In section 14, the "Rests on" line names D-034 and D-035. The unchanging material is the **starting state**: every entity as it stood when the session began, the setting's facts among them. The state snapshot is every value that now differs from the starting state. The account of the window and the summary says how an exact value reaches the model, and that the snapshot replaces the starting value it names. The two budget numbers give their defaults (60,000 tokens per call, D-035, and no ceiling per session). The V5 check and the opposite check no longer say that every tracked value appears in the snapshot. Section 11's account of the system text adds the rest of the unchanging material from stage two. In section 2, the stage-two "Done when" item on the budget follows D-036, and both "Rests on" lines name D-034 to D-036.
- **Why:** The user prefers the approved design to be precise and consistent with D-034 to D-036 before the build, at the cost of reissuing the briefs. Two sentences of revision 13 (the V5 check and the opposite check) were wrong under D-034, and the rest were vague next to D-034 to D-036.
- **Options rejected:** A, fix only the two inaccurate sentences (the recommended option: no brief quotes them, so no brief would be reissued, but the design would still need approving again, and the layout and the stage-two "Done when" item would stay vague next to D-034 to D-036); C, leave revision 13 approved (nothing to reissue or approve again, but two sentences of section 14 would stay wrong under D-034, and the precise meaning would live only in the decision log).
- **Depends on:** D-034, D-035, D-036
- **To verify:** none
- **Notes:** Settled on 2026-11-24: the user's answer "B". The changes are those listed in `notes/design-suggested-changes.md`, applied exactly as written there, and nothing else. As D-025 did for D-023, this entry supersedes the design's approval (D-033) and, since every stage-two brief quotes a changed sentence, the briefs' approval (D-037). Approval of `DESIGN.md` revision 14 and of the reissued briefs is to be sought again.

## D-039: Does the user approve `DESIGN.md` revision 14?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-24, at `DESIGN.md` revision 14 (reissued as revision 15 with only its status line changed).
- **Why:** D-038 applied eleven wording changes so that the design agrees with D-034 to D-036, and returned the design to Draft.
- **Options rejected:** none
- **Depends on:** D-038
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded.

## D-040: Does the user approve the reissued stage-two briefs (01, 03, 04 at revision 2; 02, 05, 06, 07 at revision 3)?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-24: asked "Do you approve the reissued stage-two briefs?", they answered "Yes to both" (together with D-039). The approval covers `BRIEF-S2-01-v5-hard-cases.md`, `BRIEF-S2-03-save-summary-usage.md` and `BRIEF-S2-04-anthropic-caching.md` at revision 2, and `BRIEF-S2-02-budget-settings.md`, `BRIEF-S2-05-session-context.md`, `BRIEF-S2-06-command-line.md` and `BRIEF-S2-07-acceptance.md` at revision 3, which quote `DESIGN.md` revision 14.
- **Why:** D-038 changed sentences of the design that every stage-two brief quotes; the briefs were reissued with those quotations updated and nothing else changed, each brief stands alone, and parallel briefs never touch the same files.
- **Options rejected:** none
- **Depends on:** D-039
- **To verify:** none
- **Notes:** Run order: 01, 02, 03 and 04 run in parallel; 05 starts once 02 and 03 are merged; 06 once 04 and 05 are merged; 07 once 01 and 06 are merged. If the design returns to Draft, any brief that quotes a changed section is reissued and this approval is sought again. The approval also covers the brief-level choices recorded in the notes of D-031. Stage-two build (2026-11-25, engine repository https://github.com/Locksudo/TTRPG-Engine, pull requests 12 to 18, `main` at commit f8e7af0): all seven briefs are built. A review on 2026-11-25 found all seven met, with no engine fix or reopened decision needed (`notes/stage-two-build-review.md` in the project files). The user signed off eleven build calls in the pull requests, on 2026-11-24 and 2026-11-25:
  - **S2-01-1:** the six tracker values the brief adds to every character change every state digest in `tests/acceptance/expected_test_output.txt`, not only those of new and changed test cases as BRIEF-S2-01 section 7 says. The changed digests are accepted; section 7 is corrected at the docs pass.
  - **S2-03-1:** the save writer also refuses what the save reader refuses (a summary record that folds fewer than 1 turn, a negative token figure), so the engine never writes a save it will not load. Accepted.
  - **S2-04-1:** no offline test drives the Anthropic backend to a successful HTTP reply, so the one line that passes the backend's token tally to the reply parser is not exercised offline. Accepted as built; the live check proves it.
  - **S2-05-1:** folding stops once the estimate is at most three quarters of the budget and then adds the summary's growth, so the estimate after folding can end above the budget when one fold grows the summary by more than a quarter of the budget. That cannot happen at the default 60,000 tokens with summaries capped at 1,024, but can near the minimum budget of 1,000. The rule stays as D-031 settled it; the claim at BRIEF-S2-05 line 330 is reworded at the docs pass to state the condition.
  - **S2-05-2:** the search text BRIEF-S2-05 gives for one assertion in `tests/cli/test_case_tests.cpp` cannot match, because the turn's opening block begins with the scene heading; the assertion searches the first text block of the first user message instead. Accepted; BRIEF-S2-06 corrected the comment above it.
  - **S2-05-3:** more existing tests changed than BRIEF-S2-05 line 334 allows (usage lines shift line counts in five save tests, and the turn tests compare messages through a new helper), with no assertion removed or weakened. Accepted; line 334 is reworded at the docs pass.
  - **S2-05-4:** after a turn that made no model call (the call failed with a model error, or the ceiling stopped it), the next estimate leaves out that turn's player text and "(no narration)", so it runs short by their size. Accepted as D-031's small margin, and noted for the docs pass.
  - **S2-06-1:** the new test-case reader messages come through `engine test` only, because `engine validate` has never read test cases. Kept as built; "and `engine validate`" is dropped from BRIEF-S2-06 at the docs pass.
  - **S2-06-2:** two more expected output files changed than BRIEF-S2-06 allows, because every play usage error quotes the usage line. Accepted; the brief's parenthesis is widened at the docs pass to "(the help text and the usage line every play usage error quotes)".
  - **S2-07-1:** part 1 of `tests/acceptance/LIVE_CHECK.md` gains one paragraph saying that a stage-two engine also writes usage and summary lines in the save and prints a `Model use:` line at the end of play, and that neither is a failure. Its steps are unchanged.

  Still open after the stage-two build:
  - The live check, `LIVE_CHECK.md` parts 1 and 2, to be run by the user by hand on Windows and Linux once an API key is in use. Part 1 is stage one's live check (D-024). Part 2, step 1 is the only proof of stage two's fourth "Done when" condition, that a live Anthropic session shows cached tokens from the second call onwards.
  - The hardware budget measured on a real machine with 1 virtual CPU and 512 MB of RAM (D-022). A stand-in run in the review, pinned to one core with a 512 MB memory cap, gave 12 MB and under 3 ms a turn.
  - The briefs wording pass. It holds stage one's four items (D-024), plus S2-01-1 (BRIEF-S2-01 section 7); BRIEF-S2-04's statement that the existing tests pin the system string byte for byte (the full-request test compares parsed JSON, which ignores key order); S2-05-1 (line 330); S2-05-3 (line 334); S2-05-4; S2-06-1; and S2-06-2.

  Carried into stage three, approved by the user on 2026-11-25 with the stage-three agenda:
  - The first stage-three brief changes the caching step of `LIVE_CHECK.md` (part 2, step 1) so that it passes only when the tokens read from the cache are at least (calls − 1) times the tokens written to it, which proves caching from the second call onwards rather than once; it reports the figures either way.
  - At the next design revision, `DESIGN.md` section 14 gains a sentence saying that the estimate can end above the budget when one fold grows the summary by more than a quarter of it (S2-05-1), and section 9 says that the summary and the session's token total are kept as lines in the save's operation log (`log.jsonl`), not as separate files. Both made in `DESIGN.md` revision 16 (2026-11-25).

  Approved by the user on 2026-11-25, after the stage-three design pass: eight built briefs quote sentences that changed in `DESIGN.md` revision 16 (sections 9, 11, 13 or 14): BRIEF-S1-01, -04, -08 and -09, and BRIEF-S2-03, -04, -05 and -07. All are built and no decision was replaced, so they stay at their current revisions as a historical record and are not reissued, as the user chose for BRIEF-S1-06 and -08 (D-024).

## D-013: What kind of API do front-ends use?

- **Status:** settled
- **Chosen:** JSON lines over standard input and output. A front-end starts the engine as a child process and the two exchange one JSON message per line.
- **Why:** The smallest thing that meets the stage-three test, no new dependency, identical on Windows and Linux, and tests become files of lines in and lines out.
- **Options rejected:** a local TCP socket (platform socket code, and who may connect); HTTP with a streaming channel (a server dependency, authentication, largest footprint); a C ABI library (front-ends still linked to the engine).
- **Depends on:** D-017, D-022
- **To verify:** none
- **Notes:** Settled on 2026-11-25: the user's answer "A but we may need to think of C in time" (C being HTTP with a streaming channel), which is logged as D-044. The messages must not assume the transport, so the same messages can later travel over HTTP. This closes off, for now, a browser talking to the engine directly and several front-ends sharing one engine process; group play at stage four then needs either one host front-end that relays for all players or another transport (D-014, D-015, D-044). Stage one uses a console running in the same process as the engine. Streaming of partial model output (deferred by D-009) is settled by D-041, not by this entry. Opened on 2026-11-25 with the stage-three agenda, approved by the user that day: the order of work is D-013, D-041, D-042, D-043, and any dependency the API needs takes its own entry when it comes up. This entry settles only the kind of API, for example a library linked into the front-end, a local socket, or HTTP. For the decision turn: `DESIGN.md` section 2 says stage three is done when the client plays the stage-one scene without linking to the engine, so an API offered only as a linked library would not meet it as written. A `Session` holds plain pointers to its `Game` and its model backend, so a process serving the API must keep both alive for the session's whole life, and a session makes one model call at a time with no way to cancel it. A front-end must not assume that a turn applies all or nothing (D-029). Source: the stage-two build review, "What stage three would trip over", item 6. Brief-level choices in `BRIEF-S3-05-serve.md`, approved with the stage-three briefs (D-047): a start failure writes the problems, if any, and then one line giving the reason to standard error, and sends one `error` of kind `failed` holding that reason; a failure part-way through a session sends only the `error` message; the `bad_message` texts are fixed in the brief ("the line is not a JSON object", "the message has no type", "unknown message type '<type>'", "a turn needs 'text', a string", "a turn's text is empty"); an empty line from the front-end is a `bad_message`; and the check for an empty turn trims spaces and tabs, as `play` does, where `DESIGN.md` section 15 says "spaces".

## D-041: Does narration stream to front-ends, and if so how does the model interface change to allow it?

- **Status:** settled
- **Chosen:** Narration streams. `ModelBackend::complete` gains one optional argument, a function called with each piece of text as it arrives; it still returns the whole `Response`. The API sends text messages as pieces arrive, a closing message per turn, and a discard message when a reply is refused or fails part-way.
- **Why:** Removes the wait players would notice most, for one optional argument at the seam, with everything from stage two still working from the complete reply.
- **Options rejected:** no streaming (the wait); progress events only (still no words until the end; the events move to D-043).
- **Depends on:** D-009, D-013, D-029
- **To verify:** none (confirmed by the user on 2026-11-25, after a check against Anthropic's documentation that day)
- **Notes:** Settled on 2026-11-25: the user's answer "B". The to-verify fact (the events Anthropic's streaming sends, and that input and cache token counts arrive at the start of a reply and the output count at the end) was checked on 2026-11-25 against Anthropic's documentation (the pages on streaming, thinking, stop reasons, refusals, prompt caching, errors and versioning, and the Messages API reference), with no API call, and confirmed by the user that day. Five of its six points were confirmed and one partly: the order of events (`message_start`; for each block `content_block_start`, its `content_block_delta` events and `content_block_stop`; one or more `message_delta`; then `message_stop`; with `ping` events possible anywhere); `message_start` carries `input_tokens`, `cache_creation_input_tokens` and `cache_read_input_tokens` (the cache fields may be null or absent, and count as 0); the last `message_delta` carries the stop reason, including `refusal` and `pause_turn`, and the reply's whole `output_tokens` (partly confirmed: see the first finding below); tool-call arguments arrive as pieces of JSON text (`input_json_delta`), joined and parsed at `content_block_stop`; a reasoning block arrives as `thinking_delta` pieces and one `signature_delta`, and goes back exactly as received; and a failure part-way through is an `error` event inside the stream. Found beyond the six points, for the stage-three brief: the input and cache figures taken from `message_start` are replaced by any figure a later `message_delta` carries, and the figures in `message_delta` are cumulative, so they are never added together (nor is `message_start`'s small `output_tokens` added to the final total); a block that arrives whole with no deltas, such as `redacted_thinking`, is kept from its `content_block_start`; a stream that ends without `message_stop` is a failure; unknown event and delta types are ignored, since Anthropic says new ones may be added; events are matched to blocks by their `index`; an error before the stream starts comes as an ordinary HTTP status with a JSON body; and the timeout on silence should be generous, since omitted reasoning and buffered tool arguments leave long gaps and no interval for `ping` events is documented. Also found: `pause_turn` comes only from the provider's own server tools, so the engine should not see it, though handling it does no harm; and the engine sends no thinking setting, so on current models reasoning blocks arrive with empty text and are carried back the same way. The user agreed on 2026-11-25 to the three sentences these findings add to `DESIGN.md` section 11 (revision 17). The full findings are in project memory and in the thread "Verify Anthropic streaming facts". Choices made in `DESIGN.md` revision 16 for the brief, listed in `notes/stage-three-design-report.md` and standing with the approval of the design: the function is a parameter that may be empty rather than a default argument, because a default argument on a virtual function is chosen by the caller's static type; the Anthropic backend asks for a stream only when it is given a function, so `play`, the summary call and stage two's whole-reply reader and its tests are unchanged; the scripted backend passes each canned text block in pieces split after each space; the session never streams a summary call; and a streamed call should time out after a stretch of silence rather than after a fixed total time (today the backend sets libcurl's whole-transfer timeout). Added on 2026-11-25 with the stage-three agenda. Streaming was deferred to stage 3 by D-009, which chose one blocking call at the cost that a player sees narration only when it is complete; D-009 names the costs of streaming as partial-output handling, cancellation and a harder replay format. How a stream would reach a front-end follows from D-013. For the decision turn (the stage-two build review, "What stage three would trip over", items 2 and 5): `ModelBackend::complete` returns only when the whole reply has arrived (`include/engine/model.hpp`, frozen since stage one), so streaming needs a new shape at the seam, such as a callback or sink that receives text as it arrives, weighed against R-2's thin seam. The scripted backend would have to stream its canned replies too, so that tests stay repeatable and free, and the Anthropic backend's reply parser would need reworking. With streaming, Anthropic reports the input and cache figures when a reply starts and the output figure when it ends, so the whole-prompt sum and the token tally that stage two relies on (D-031, D-032) would have to be rebuilt from those events. That account of Anthropic's events comes from memory and is still to be checked; if the decision rests on it, it goes in this entry's to-verify field. When a turn folds old turns into the summary, the summary call comes before any narration, so a streaming client sees a pause before the first text (see D-043). Brief-level choices in the stage-three briefs, approved with them (D-047): the pieces a backend passes are never empty, and `complete` does not catch an exception thrown by the text function, which passes to the caller (`BRIEF-S3-01`); until `BRIEF-S3-03` is merged, the Anthropic backend makes its whole-reply call and passes each text block on as one piece; the stream reader is a public class beside the whole-reply parser, `AnthropicStreamReader`, so that it is tested with no network; lines of the stream end at a line feed, with any carriage return before it dropped, and an event left unfinished when the body ends is dropped, as the standard says, so a `message_stop` without its closing empty line counts as a stream that ended before the reply was complete; and the reader is strict about what it knows (a malformed known event, a delta or stop for a block that is not open, and `message_stop` with a block still open each fail the call) while ignoring unknown event and delta types, as the findings above say. The silence timeout and the rule against retrying a started stream are recorded on D-047.

## D-042: How does a session run through the API on scripted replies, with no API key?

- **Status:** settled
- **Chosen:** The command that starts the API takes `--scripted <test-case file>`. Model replies and the dice seed come from the test case; the player's lines come from the front-end. A client that sends the test case's own lines must end on the state digest `engine test` prints.
- **Why:** Reuses the stage-one test-case format, costs nothing to run, and the matching digest proves the API path and the in-process path agree.
- **Options rejected:** a new replies-only format (a second format for the same thing); a stand-in model server (an HTTP server to write and maintain); requiring a key (blocked, and every run costs money).
- **Depends on:** D-013, D-010, D-011
- **To verify:** none
- **Notes:** Settled on 2026-11-25. The live path through the API becomes a step in `LIVE_CHECK.md`. Replies come back in file order whatever the player types, so this is a test tool, not a way to play. A test case gives either a seed or an explicit list of dice (D-010), and the stage-one scene's own test case, `scenes/tests/gate_guard.toml`, gives a list; "the dice seed" is read as whichever of the two the test case gives (approved by the user on 2026-11-25). Also approved by the user on 2026-11-25: a test case that continues from its save part way through (`resume`) is refused, so the sample's `scenes/tests/session_ceiling.toml` is proved only by `engine test`, not through the API; and the command is `engine serve`, a fourth subcommand (see D-011). Other choices made in `DESIGN.md` revision 16, listed in `notes/stage-three-design-report.md` and standing with the approval of the design: the test case also supplies the start scene and the two budget numbers, so that the digest can match; with `--scripted`, the options `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused; the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; once the replies run out, each further call fails as an unreachable model does. Added on 2026-11-25 with the stage-three agenda. Stage three's "Done when" (the client plays the stage-one scene without linking to the engine, `DESIGN.md` section 2) cannot be proved without this while no API key is connected; otherwise stage three's acceptance needs a key. For the decision turn (the stage-two build review, "What stage three would trip over", item 1): as built, `play` always calls Anthropic and needs `ANTHROPIC_API_KEY`, and nothing outside `engine test` drives a session with the scripted backend (D-009, D-010). The review suggests, as one way, serving scripted replies from a test case. A keyless way to play at the terminal was offered during stage two and not taken up. Brief-level choices in `BRIEF-S3-05-serve.md`, approved with the stage-three briefs (D-047): the test case given to `--scripted` is found by making its path relative to the experience's directory and matching it with a test case of the experience; every canned reply is queued before the first turn, each turn's `summary` reply before its `model` replies, the order `engine test` hands them over; and a served run may send more turns than its test case has, each further call then failing as an unreachable model does.

## D-043: What is a front-end told about a turn beyond narration (kinds of notice, budget state, a turn that pauses to summarise)?

- **Status:** settled
- **Chosen:** Typed messages (a fixed kind on every notice, budget state on the closing message of a turn, a message before a turn pauses to summarise, each applied action with its dice and outcome), plus a feed of state changes. The state feed is provisional: unfiltered, for seeing the state in solo play, and it stands only until stage four, when D-014 decides who may see what and replaces or filters it.
- **Why:** The user wants to see the state through the API now.
- **Options rejected:** text only (front-ends match English wording); typed messages without the feed (the recommended option; no live character sheet until stage four).
- **Depends on:** D-013, D-041, D-029, D-006
- **To verify:** none
- **Notes:** Settled on 2026-11-25: the user's answer "C, temporarily just for seeing it till stage four". Front-ends must treat the state feed as unstable, and the briefs will mark it so. D-014 gains a note that it must replace or filter the feed. In detail, as written into `DESIGN.md` section 15: every message has a type; the closing message of a turn carries the tokens the session has used, the ceiling in force and whether it is spent; each applied action is reported with its name, its dice and the outcome its script returned. The decision turn named six notice kinds (refused, cut short, model unreachable, too many calls, summary failed, budget spent), but the stage-two build has seven notices: the seventh is sent when more of the Storyteller's calls are rejected than the retry limit allows. Following "a fixed kind on every notice", the design gives it a kind of its own, `too_many_rejected` (approved by the user on 2026-11-25). Also approved by the user on 2026-11-25: the rest of the message set as written in `DESIGN.md` section 15 (one message from the front-end, `turn`, and ten from the engine), one session per engine process, a turn sent while the budget is spent handled as in stage two, and the console `play` unchanged and not streaming. Added on 2026-11-25 with the stage-three agenda. For the decision turn (the stage-two build review, "What stage three would trip over", items 3 to 5): `TurnResult::notices` is a list of English sentences. Apart from `budget_spent`, a front-end can tell what happened (a refused reply, a reply cut short, the model unreachable, too many calls in a turn, a summary that failed) only by matching the text, which the console tests pin exactly, so an API is likely to want a kind or code for each notice. `Session` exposes `tokens_used()` but not the ceiling in force or whether it is spent, so a caller has to work that out again from the options and the game. Raising the ceiling means ending the session and calling `Session::resume` with new options, which needs a save, so a session played without a save cannot continue past its ceiling. A turn stopped before any model call still records the player's line and an empty narration, so an API that keeps sending input while the budget is spent fills the window with unanswered lines. When a turn folds, its first model call is the summary call, which produces no narration (see D-041). A turn can apply some of its calls and not others (D-029). Brief-level choices in `BRIEF-S3-04-session-listener.md`, approved with the stage-three briefs (D-047): the listener is a struct of six optional functions (`TurnListener`), and each notice is a `Notice` holding a `NoticeKind` and its text; a reply's number is the model call's number within the turn; each piece passes through the session's UTF-8 cleaning before it is reported, and empty pieces are not reported; a listener must not throw; the value after each operation is found by applying the call's operations again to the copy of the store the session already makes; and the names of the notice kinds on the wire belong to `engine serve`, not to the session.

## D-045: What language is the stage-three client written in?

- **Status:** settled
- **Chosen:** The stage-three client is written in C++, as a separate program that includes no engine header and links no engine library.
- **Why:** One toolchain; CMake builds it and CTest runs it on both platforms.
- **Options rejected:** Python (a new requirement on every build machine and the CI); both (two clients to keep in step).
- **Depends on:** D-013, D-022
- **To verify:** none
- **Notes:** Settled on 2026-11-25. Raised by the stage-three design pass, where `DESIGN.md` revision 16 left the client's language open. The code that starts a child process is written per platform and lives in the client, not the engine. Brief-level choices in `BRIEF-S3-02-text-client.md`, approved with the stage-three briefs (D-047): the client is `engine-client`, in `client/`, built at `build/engine-client`, with the command line `engine-client [--log <file>] <engine> <experience> [<serve argument>...]` and fixed output lines set out in the brief; it uses the vendored nlohmann/json and nothing else from `third_party/`; it shows neither `state` nor `change`; and it is tested on both platforms against a stand-in engine written for its tests, so that it need not wait for `engine serve`.

## D-046: Does the user approve `DESIGN.md` revision 17, covering stages one to three?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-25, at `DESIGN.md` revision 17 (reissued as revision 18 with only its status line changed): asked "Do you approve `DESIGN.md` revision 17?", they answered "Proceed, they are approved".
- **Why:** The stage-three decisions (D-013, D-041, D-042, D-043 and D-045) are settled and written into `DESIGN.md` revision 17: stage 3 of the build plan in section 2, streaming in section 11, scripted serving in sections 12 and 13, and the front-end API in section 15. Nothing was open or awaiting reconfirmation, and no to-verify fact that stage three relies on was outstanding.
- **Options rejected:** none
- **Depends on:** D-039, D-013, D-041, D-042, D-043, D-045
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded. No decision was replaced, so D-039 (the approval of revision 14) stands unchanged. The stage-three briefs (`BRIEF-S3-...`) are written next, for the user's approval.

## D-047: Does the user approve the stage-three briefs BRIEF-S3-01 to BRIEF-S3-06?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-25: asked "Do you approve the briefs, with these choices?", they answered "recommendations are accepted". The approval covers `BRIEF-S3-01-streaming-seam.md`, `BRIEF-S3-02-text-client.md`, `BRIEF-S3-03-anthropic-stream.md`, `BRIEF-S3-04-session-listener.md`, `BRIEF-S3-05-serve.md` and `BRIEF-S3-06-acceptance.md`, each at revision 1, which quote `DESIGN.md` revision 18. It accepts six choices the design does not settle:
  - **S3-05-2:** `engine serve` gains a `--stats` option, beyond the options it shares with `play`, which writes the peak memory and the slowest turn to standard error when the session ends, so that the acceptance tests can show `serve` within the hardware budget.
  - **S3-05-1:** `engine serve` without `--scripted` requires `--save`, as `play` does.
  - **S3-03-1 and S3-03-3:** a streamed call gives up after about `timeout_seconds` (120 seconds by default) with nothing arriving, measured with libcurl's low-speed check and with no new setting, and connecting is limited to the same time; once a byte of a stream has arrived, nothing is retried, since text may already have been shown.
  - **S3-01-3:** part 2 of `tests/acceptance/LIVE_CHECK.md` gains a step: start the caching step at least 5 minutes after any earlier session of the sample, since otherwise its first call reads the cached part instead of writing it, and the tightened check fails.
  - **S3-06-1:** a small test helper, `acceptance_player_lines`, links the engine's command-line library to read the sample test cases' player lines for the acceptance tests; the client itself still includes no engine header and links no engine library.
  - **Two differences from the illustrative example in `DESIGN.md` section 15:** the sample's own ceiling of 2,000,000 tokens shows in `ready` and `turn_end` (`"ceiling":2000000`) where the example shows `null`, and an action's `result` lists its keys in alphabetical order, as the engine writes a script's result, where the example lists them in the script's order. The design is not changed.
- **Why:** The briefs cover stage 3 of the build plan and sections 11, 12, 13 and 15 of the design, resting on D-013 and D-041 to D-045; each brief stands alone and quotes the parts of the design it needs; briefs that run at the same time own no file in common; and no brief calls the Anthropic API or needs an API key.
- **Options rejected:** none
- **Depends on:** D-046, D-013, D-041, D-042, D-043, D-045
- **To verify:** none
- **Notes:** Run order: 01 and 02 run in parallel; 03 and 04 run in parallel once 01 is merged; 05 starts once 04 is merged (02 and 03 may still be running); 06 once 02, 03 and 05 are merged. Files owned: 01 the model interface, the scripted backend and the call sites of `complete`, and part 2 of `LIVE_CHECK.md`; 02 `client/**` and one line of the top-level `CMakeLists.txt`; 03 the Anthropic backend's files (`include/engine/anthropic_backend.hpp`, `src/model/anthropic_*`, `tests/model/anthropic_*` and the two `CMakeLists.txt` of the model part); 04 `include/engine/session.hpp`, `src/session/**`, `tests/session/**` and two named places in `src/cli/`; 05 `src/cli/**` and `tests/cli/**`; 06 `tests/acceptance/**` and `README.md`. The approval also covers the brief-level choices recorded in the notes of D-013, D-041, D-042, D-043 and D-045; the full list of 22 choices and differences is in `notes/stage-three-briefs-report.md` in the project files. Still open, as at stage two: the hardware budget on a real machine of 1 virtual CPU and 512 MB (the acceptance tests show it on the machines that run them), and the live checks, parts 1 to 3 of `LIVE_CHECK.md`, which the user runs by hand with an API key not yet connected. If the design returns to Draft, any brief that quotes a changed section is reissued and this approval is sought again.

## D-014: In group play, who can see what, including information only the Storyteller or one player knows?

- **Status:** deferred until stage 4
- **Notes:** The stage-one state model (D-006) must leave room for per-viewer visibility. From D-043 (2026-11-25): the front-end API's state feed is provisional and unfiltered, and stands only until this entry is settled; this entry must replace or filter it. Action results (each applied action's dice and outcome) are also sent unfiltered in solo play, and this entry must decide who sees each one.

## D-015: How does turn-taking work in group play?

- **Status:** deferred until stage 4

## D-044: Does the engine gain an HTTP transport carrying the same messages?

- **Status:** deferred until stage 4
- **Notes:** Raised by the user on 2026-11-25 when choosing D-013 ("A but we may need to think of C in time", C being HTTP with a streaming channel). Agreed by the user on 2026-11-25 as deferred until stage 4, where several players attaching to one session forces the question, alongside D-014 and D-015. D-013's messages do not assume the transport, so an HTTP transport would carry them unchanged. Any server library it needs would be its own logged dependency.
