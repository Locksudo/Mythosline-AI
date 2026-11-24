Revision: 11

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
- **Notes:** Briefs must give build and test commands for both platforms. Save and load (D-007) must check that write-then-rename replaces an existing file on Windows.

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
- **Notes:** Streaming is deferred to stage 3 and is settled with D-013. The API check on 2026-11-23 found two stop reasons beyond the ordinary ones, a pause and a refusal; the Anthropic backend must handle both. Current Anthropic models also return reasoning blocks that must be sent back unchanged within a turn; the interface carries them as opaque blocks that the engine does not read, and the system text stays fixed for the length of a turn (approved with the briefs, D-024).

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
- **Notes:** Ownership checking and style linting are deferred as D-019. Reconfirmed unchanged on 2026-11-23 after D-020 superseded D-004.

## D-021: Is `DESIGN.md` approved as the architecture document and staged build plan?

- **Status:** superseded by D-022
- **Chosen:** Approved by the user on 2026-11-23, at `DESIGN.md` revision 5 (reissued as revision 6 with only its status line changed).
- **Why:** No entry was open or awaiting reconfirmation, and every fact that stage one relies on had been confirmed.
- **Options rejected:** none
- **Depends on:** D-001, D-022, D-003, D-016, D-020, D-005, D-006, D-007, D-008, D-009, D-017, D-018, D-010, D-011
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded.

## D-023: Is `DESIGN.md` approved as the architecture document and staged build plan, after the platform change in D-022?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-23, at `DESIGN.md` revision 7 (reissued as revision 8 with only its status line changed).
- **Why:** D-022 replaced D-002 and returned the design to Draft. The four entries that rested on D-002 were reconfirmed, no entry was open, and every fact that stage one relies on had been confirmed.
- **Options rejected:** none
- **Depends on:** D-001, D-022, D-003, D-016, D-020, D-005, D-006, D-007, D-008, D-009, D-017, D-018, D-010, D-011
- **To verify:** none
- **Notes:** If any entry this approval depends on is superseded, the design returns to Draft and this entry is marked superseded. `DESIGN.md` revision 9 adds section 6's rules for script authors, the limits its sandbox enforces and its known gaps, approved by the user on 2026-11-23 and 2026-11-24 at the sign-off of BRIEF-S1-06; no earlier decision changed.

## D-024: Are the stage-one briefs approved?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-11-23: `BRIEF-S1-01-skeleton.md` to `BRIEF-S1-10-sample-and-acceptance.md`, each at revision 1, quoting `DESIGN.md` revision 8. Run order: brief 01 runs alone; then 02, 03, 04 and 05 run in parallel; 06 starts once 03 is done and 07 once 02 and 03 are done, and those two run side by side; then 08, 09 and 10 in order. The approval covers the detailed choices the briefs made where the design was silent: reasoning blocks carried unchanged through the model interface; an entity's kind taken from its directory's name; one schema value per trait; every content kind needing a schema; `engine.roll(count, sides, tag)` with every roll logged; the log never truncated, the snapshot rewritten after every turn, and the log keeping the player's text and the narration; the model given earlier turns as plain text plus all current state (replaced at stage 2); the Storyteller's direct writes made through a built-in `engine.set_value` tool; an optional per-turn `results` check in test cases; limits of 4,096 tokens per model call, 3 rejected calls and 8 model calls per turn, and 1 million instructions and 16 MB of memory per script; the program named `engine` for now; a default model of `claude-opus-5-5`; testing with CTest and a small helper, with no new dependency.
- **Why:** The briefs stand alone, quote the approved design, and parallel briefs never touch the same files.
- **Options rejected:** none
- **Depends on:** D-023
- **To verify:** none
- **Notes:** If the design returns to Draft, any brief that quotes a changed section is reissued and this approval is sought again. Later stages are not to be planned or briefed until the user says to go on.

## D-019: How does the tooling check that an agent changed only the files it owns, and what style linting is offered?

- **Status:** deferred until stage 5
- **Notes:** Raised by D-011. Stage one records each directory's owner in `experience.toml` (D-005) but does not enforce it.

## D-012: How does the engine build context for the model and keep model cost within a limit?

- **Status:** deferred until stage 2
- **Notes:** Stage one includes only a basic token cap on each model call.

## D-013: What kind of API do front-ends use?

- **Status:** deferred until stage 3
- **Notes:** Stage one uses a console running in the same process as the engine. Streaming of partial model output (deferred by D-009) is settled with this entry.

## D-014: In group play, who can see what, including information only the Storyteller or one player knows?

- **Status:** deferred until stage 4
- **Notes:** The stage-one state model (D-006) must leave room for per-viewer visibility.

## D-015: How does turn-taking work in group play?

- **Status:** deferred until stage 4
