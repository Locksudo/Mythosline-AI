Revision: 13

# Decision log: the desktop app for the tabletop RPG engine

The engine in this repository is a program with no display of its own that runs tabletop role-playing games with an AI model as game master, called the Storyteller. The desktop app is a graphical front-end for it: a window in which a person plays, looks back over a long game, and writes games of their own. It is a separate part of the project, kept in `app/`, with its own decisions in this log and its own design document beside it (`app/DESIGN.md`). Its first stage, AP1, is being built (A-032).

This log records every design decision for the app, in the order the decisions will be worked. "The next open entry" means the first entry below whose status is open. IDs are assigned once and never reused.

- **A-numbers** (A-001 onwards) are the app's decisions. **D-numbers** and **R-numbers** are the engine's decisions and fixed requirements, in `DECISIONS.md` and `DESIGN.md` at the top of the repository.
- **AP1 to AP7** are the app's build stages, set out in A-011. "Stage 7" and the like, without "AP", are the engine's stages (D-069, D-109).
- **N-numbers** (N1 to N9) are things the app asked of the engine. Eight are in the engine's approved design for its stage 7 (D-113, D-124), and N6 is deferred (D-118); section 14 of `app/DESIGN.md` lists them.

**Names.** On 2026-12-22 the project was named Mythosline-AI, and the engine's programs `mythosline`, `mythosline-client` and `mythosline-relay` (D-117). Entries settled before that call them `engine`, `engine-client` and `engine-relay`.

Statuses: open; settled; deferred until AP N; to reconfirm (A-xxx superseded); superseded by A-xxx.

**Where the entries come from.** A-001 to A-010 are the user's answers to an interview held on 2026-12-22. The user agreed the build stages (A-011) and the agenda below, its order and its deferrals included, on the same day.

Words used below:

- **Serve protocol:** the messages through which a front-end runs a session with the engine, one JSON object per line over the engine's standard input and output (`DESIGN.md` section 15).
- **Relay:** the program in `relay/` that lets players on other machines join a session from a web browser (`DESIGN.md` section 19).
- **Experience:** one playable game: its rules, setting, scenes and characters, as plain-text files.
- **Chronicle:** a long game played over many sessions on one save.
- **V5:** Vampire: The Masquerade 5th Edition, the rules system the engine's design is proven against.

---

## A-001: What form does the graphical front-end take?

- **Status:** settled
- **Chosen:** B: a desktop app, as a separate part of the project.
- **Why:** The user asked for "a more involved version that isn't a CLI" (a command-line program), and answered "B, this is a separate part of the project". A desktop app can start programs, read and write files and keep a key safely on the player's own machine, which playing, hosting and authoring (A-002, A-003) all need and a web page cannot do alone.
- **Options rejected:** A, growing the relay's web page (recommended at the time; but a page can neither start the engine nor edit files); C, one web interface, shown both in a browser and wrapped in a desktop window. Cost: a second interface to keep in step with the serve protocol, beside the relay's page. Closes off nothing in the engine, which knows its front-ends only by their messages.
- **Depends on:** R-1, D-013
- **To verify:** none
- **Notes:** Settled on 2026-12-22. R-1 already places every front-end outside the engine, so the app changes no fixed requirement. The relay's page stays as it is, for guests (A-002).

## A-002: Who is the app for?

- **Status:** settled
- **Chosen:** B: one person playing alone, and one person hosting a group. The host's app starts the relay, and guests join from a link in their web browser. The app shows what only the host may see and do: narration flags (the engine's warnings that a narration may have leaked a secret or stated something unrecorded) and closing the session.
- **Why:** Guests install nothing, and the relay already does their part.
- **Options rejected:** A, solo play only (a group would need the relay run by hand); C, every player runs the app (an install for each guest, and a second way to join beside the browser).
- **Depends on:** A-001, R-3, D-049, D-063, D-064, D-065
- **To verify:** none
- **Notes:** Settled on 2026-12-22. Two points follow. Once the relay is running, it owns the engine and the app does not, so how the app reaches a hosted session needs its own decision (A-012). And a host who also plays would read the words a flag names, which can be a secret (A-014).

## A-003: How much does the app do?

- **Status:** settled
- **Chosen:** C: three things.
  - **Play:** the story as it streams in, a live character sheet, the dice of every roll the player may see, the status lines, closing a session and correcting a turn.
  - **The chronicle:** picking or starting a save, the records of past sessions, the cards of people and places met, and the cost so far.
  - **Authoring:** tools for writing an experience (A-008).
- **Why:** The user chose the fullest of the three, so that one app covers playing a game, keeping it and making it.
- **Options rejected:** A, the play screen only; B, play and the chronicle (recommended at the time, with authoring left to a text editor and the command line). Cost: the largest of the three to build, which A-011 answers by building it in stages.
- **Depends on:** A-001, D-078, D-083, D-084, D-085, D-011
- **To verify:** none
- **Notes:** Settled on 2026-12-22. The chronicle screen needs things the engine does not offer today: reading a save without playing it, the story so far when a save is continued, and tokens by kind, from which a cost can be worked out (N1, N2, N7; A-013). In the V5 starter, session records are seen by the Storyteller only (`examples/v5_starter/rules/schema/session_record.toml`), so showing them to a player is a choice of its own (A-014).

## A-004: What is the app's interface built with?

- **Status:** settled
- **Chosen:** A: Qt, a C++ library for building desktop applications, used from C++.
- **Why:** The app is mostly long prose, lists, a file tree and a text editor, and Qt has mature parts for each. It also keeps the project to the language and build system it already uses.
- **Options rejected:** B, Dear ImGui (a small C++ interface library, weak at long prose and at text editing); C, a window around the system's web view, with the interface written in HTML (a second language, and a different web view on each platform). Cost: a large dependency, with licence terms to meet. The engine never carries it (A-006).
- **Depends on:** A-001, A-003, D-022
- **To verify:** none. Checked on the web and confirmed by the user on 2026-12-22. (1) Licence: Qt's [licensing page](https://doc.qt.io/qt-6/licensing.html) offers open-source Qt under version 3 of the LGPL, except for a list of modules offered under the GPL only. The list includes Qt Graphs and Qt HTTP Server; the core, window and network modules are not on it. The LGPL lets an app under any licence use Qt if, among other things, Qt stays in separate library files that a user can replace, the LGPL's text and a notice go with the app, and Qt's source is supplied or offered ([Qt's summary](https://www.qt.io/development/open-source-lgpl-obligations)). This is not legal advice. (2) Version: 6.12, released on 2026-09-30, is the current long-term release, and 6.12.1 the latest. Users of the open-source edition get only a long-term release's [first patch releases](https://doc.qt.io/qt-6.12/qt-releases.html); later ones go to paying customers.
- **Notes:** Settled on 2026-12-22. Qt is the app's first third-party dependency. Which of its two interface kits, which modules and which oldest version are A-016 and A-017.

## A-005: How does the app reach the engine?

- **Status:** settled
- **Chosen:** A: the app starts the engine as a separate program and speaks the serve protocol, as the text client does. It runs the validator and the test runner as commands. Chronicle and authoring features that the protocol does not cover need either new messages or the app reading files itself.
- **Why:** It is the way in that the engine already offers and tests, and a crash on one side does not take down the other.
- **Options rejected:** B, linking the engine into the app as a library (ties the app to the engine's internals, which no other front-end uses); C, always going through the relay (a web server running even for one player alone). Closes off nothing.
- **Depends on:** A-001, D-013, D-042, D-045
- **To verify:** none
- **Notes:** Settled on 2026-12-22. A hosted session is the exception to "starts the engine", since the relay starts it (A-012). `engine serve --scripted` plays a session on canned replies, so the app can be tested with no key and at no cost.

## A-006: Where does the app live, and where are its decisions recorded?

- **Status:** settled
- **Chosen:** A: in the engine's repository, in its own directory, `app/`, built only when asked for. It has its own decision log (this file) and its own design document, beside the engine's. The engine must never need Qt.
- **Why:** The app and the protocol it speaks change together in one place, while the engine's own log, design and build stay free of it.
- **Options rejected:** B, a repository of its own (each protocol change would span two repositories); C, a later stage in the engine's own log and design (mixes a front-end into a design that R-1 keeps it out of).
- **Depends on:** A-001, A-004, R-1, R-7, D-045, D-049
- **To verify:** none
- **Notes:** Settled on 2026-12-22. The client and the relay already sit in the repository in directories of their own. Unlike them, the app is off by default in the build.

## A-007: Which platforms does the app run on at first?

- **Status:** settled
- **Chosen:** B: Windows and Linux.
- **Why:** They are the engine's own two platforms (D-022), and the app starts the engine on the player's machine.
- **Options rejected:** A, Windows only; C, adding macOS, which the engine does not promise. Closes off nothing: Qt also runs on macOS, should the engine ever be promised there.
- **Depends on:** A-004, A-005, D-022
- **To verify:** one thing, which AP1's first brief proves by building and running a window: that Qt works from the packages of MSYS2 (the Windows build tools the project uses) in its UCRT64 environment. That the packages exist was checked on the web and confirmed by the user on 2026-12-22: MSYS2 lists [`qt6-base`](https://packages.msys2.org/base/mingw-w64-qt6-base) 6.12.1-3 for UCRT64. Qt itself [tests on Windows](https://doc.qt.io/qt-6/supported-platforms.html) with Mingw-w64 15.1, while MSYS2's compiler was already GCC 16.2 on 2026-12-14 (D-066), so this pairing rests on MSYS2's work rather than Qt's.
- **Notes:** Settled on 2026-12-22. AP1-01 to AP1-03 showed the fact above on 2026-12-23, on GitHub's Windows machine (Windows Server 2025): the app was built with MSYS2's Qt 6.12.1 and GCC 16.2.0, all 13 of its tests passed on Qt's offscreen display, and a program it started opened no console window. The user has still to see it on a real Windows screen, which AP1-05's list of checks by hand asks for.

## A-008: What does authoring in the app mean?

- **Status:** settled
- **Chosen:** A to start with: a workbench, with a file tree, a text editor for data and script files, buttons that run the validator and the tests, and a click on a problem that jumps to its line. B, forms built from the ruleset's schema (its declaration of what each kind of thing holds), follows as a later stage of the app.
- **Why:** The validator already gives file, line and column for every problem, so a workbench is useful from little work.
- **Options rejected:** C, AI agents working inside the app, rejected for now.
- **Depends on:** A-003, A-005, R-5, R-6, D-011, D-026, D-060
- **To verify:** none
- **Notes:** Settled on 2026-12-22. Forms are A-027. The engine refuses a save once any file of its experience changes (D-007), so an author who edits a game they are also playing would strand their chronicle. D-092, deferred to the engine's stage 7, is where that is decided, and the app makes it more pressing (N8, A-024).

## A-009: Where does the model key live?

- **Status:** settled
- **Chosen:** B: the player types the key into the app, which keeps it in the system's own credential store (Credential Manager on Windows, the keyring on Linux) and hands it to the engine when it starts it. The environment variable `ANTHROPIC_API_KEY` is the fall-back.
- **Why:** A player should not have to set an environment variable to play, and a key should not sit in a readable file.
- **Options rejected:** A, the environment variable only; C, a settings file in plain text.
- **Depends on:** A-005, A-007, D-009, D-018
- **To verify:** none. Checked on the web and confirmed by the user on 2026-12-22. Which Qt add-on for credential stores is current: [QtKeychain](https://github.com/frankosterfeld/qtkeychain) is maintained. MSYS2 packages [version 0.18.0](https://packages.msys2.org/packages/mingw-w64-ucrt-x86_64-qtkeychain), built on 2026-11-11, under the BSD 3-clause licence. It uses Credential Manager on Windows, and GNOME Keyring or KWallet on Linux. By default it reports an error, rather than storing a key unencrypted, where there is no store.
- **Notes:** Settled on 2026-12-22. Any library for this is a dependency with its own entry (A-018). The engine reads the key only from its environment, so the app sets the variable for the program it starts and for nothing else; that needs no engine change. A wrong key shows only in the first turn, and uses that turn up (N5).

## A-010: When is the app designed and built?

- **Status:** settled
- **Chosen:** B: designed now, alongside the engine's stage 7, and built after stage 7 is built.
- **Why:** What the app needs from the serve protocol can go into stage 7's briefs, before the engine's first release.
- **Options rejected:** A, designing it after stage 7 (its needs would arrive after the release); C, building it alongside stage 7 (on a protocol still changing).
- **Depends on:** A-005, D-066, D-069
- **To verify:** none
- **Notes:** Settled on 2026-12-22. The needs known so far are in `notes/app-protocol-needs.md` in the project files, passed to the planning of stage 7 the same day. Whether the engine takes each one is an engine decision, with a D-number.

---

# Agenda

Agreed by the user on 2026-12-22. The order is most foundational first, with one adjustment: A-012 to A-015 come straight after the stage outline because their answers change what the engine's stage 7 must build, and stage 7 is being planned now.

## A-011: What are the app's build stages?

- **Status:** settled
- **Chosen:** A: seven stages, AP1 to AP7, each ending in something that runs and can be tested on both platforms.
  - **AP1, a solo session in a window.** The app starts the engine on an experience and a save folder, streams the story, takes the player's lines, and shows dice, notices and status lines. The key comes from the environment variable. *Done when* the app plays the sample's scripted scene with no key and ends on the same state digest (the engine's short fingerprint of the whole game state) as `engine test`.
  - **AP2, the whole play screen.** The live sheet, correcting a turn, closing a session, narration flags, and the key typed into the app and kept in the credential store. *Done when* a scripted session is opened, corrected and closed from the window, and a key survives a restart of the app.
  - **AP3, the chronicle.** Picking and starting saves, the story so far, session records, cards, corrections, and tokens or cost. *Done when* a finished save can be browsed with no key and no model call, then continued.
  - **AP4, hosting.** The app starts the relay, hands out the join links, shows who has joined, and keeps what is the host's alone. *Done when* a two-player scripted session is hosted from the app with a guest in a browser.
  - **AP5, the workbench.** The file tree, the editor, and validator and test runs with a jump to the line. *Done when* a planted mistake in a sample is found, reached by a click, fixed, and the tests pass, all inside the app.
  - **AP6, packaging.** The app's own download for Windows and Linux, with Qt's files and licences, and its name. *Done when* each download runs on a machine with no build tools.
  - **AP7, forms.** Editing an entity through a form built from the ruleset's schema. *Done when* a character edited by form in a V5 sample and in a small d20 fixture passes the validator, with no code for either ruleset.
- **Why:** Each stage adds one thing to an app that already runs. AP1 is the smallest slice that works from end to end, and it needs nothing new from the engine, so it does not wait on which of N1 to N9 stage 7 takes.
- **Options rejected:** B, the same stages with packaging straight after AP3, so that players get an app for play and the chronicle before hosting and the workbench exist. Cost: nobody without build tools can use the app until AP6. Closes off nothing: a stage can be moved by a later decision.
- **Depends on:** A-002, A-003, A-007, A-008, A-009, A-010
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user answered "A" to one choice covering these stages and the agenda below. The outline is provisional, as the engine's was (D-001), and can be revised.

## A-012: How does the app reach a session it hosts?

- **Status:** settled
- **Chosen:** A: through a host's channel in the relay. The app starts the relay in a mode of its own, and the two exchange JSON lines over the relay's standard input and output, as the app and the engine do in solo play. The channel carries to the app the join links, who joins and leaves, narration flags, errors, and the messages addressed to the host's own player character; it takes from the app that character's lines and corrections, and the closing of the session.
- **Why:** The app then uses nearly the same code for solo play and for hosting, and learns things it cannot learn today, above all who has joined. Guests notice no difference.
- **Options rejected:** B, the app joins its own table over HTTP as a browser does, and picks the links and flags out of the relay's printed text (no change to the relay, but a second way of talking, no sight of who has joined, and text that breaks when reworded); C, the app takes the relay's place and serves the guests itself (a second relay to build, secure and test, and Qt's own HTTP server module is GPL only). Cost accepted: a change to the relay, with its own tests. Closes off hosting from the app without the relay beside it.
- **Depends on:** A-002, A-005, D-049, D-063, D-065, D-082
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. When hosting, the relay starts the engine and holds its input and output (D-049). Before this change it prints join links and flags as text for a person to read, takes `/close` as a typed line, does not say who has joined, and offers the host's own seat only over HTTP. The relay's side is N6. The relay belongs to the engine's design (`DESIGN.md` section 19), so its change takes an engine decision: whether it is built in stage 7 or with AP4, the first app stage to use it, is part of D-113. For the brief: the channel must leave guests' seats, keys and links as they are, and a host who names no seat of their own must still be able to host. Added later on 2026-12-22: the engine defers the relay's side to its stage 8, to be settled and built with AP4 (D-118).

## A-013: Where does the app get a chronicle's story, records and cards?

- **Status:** settled
- **Chosen:** A: from the engine. A new engine command reads a save and hands over only what a given viewer may see: the story so far, session records, cards, corrections, and whether a session is open. It needs no key, rolls no dice, calls no model and changes nothing in the save.
- **Why:** The engine stays the one place that decides who may see what, and the one program that knows the save format. The text client and the relay's page could use the same command.
- **Options rejected:** B, the app reads the save's files itself (needs nothing from the engine, but copies its visibility rules into a second program, where a mistake shows a secret, and breaks when the save format changes); C, the app shows only what a running session sends (nothing new in the engine, but no story so far after a restart, and no looking back without playing, since starting the engine on a closed session plays the next opening turn). Cost accepted: a new engine command to design and test. Closes off looking at a chronicle in the app without the engine beside it.
- **Depends on:** A-003, A-005, D-013, D-014, D-078
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. A save is plain text, but its log holds the Storyteller's private briefs and each player's whispers beside the story. The engine's side is N1 and N2, and whether stage 7 builds it is part of D-113. AP3 needs it. Which views the command offers follows from A-014. Added later on 2026-12-22: the command is `mythosline chronicle`, built in the engine's stage 7 (D-113). It refuses a save whose experience's files have changed, or that is in an older format, so such a save is carried over before it can be read (D-092).

## A-014: May a player see the Storyteller's material?

- **Status:** settled
- **Chosen:** B: only on purpose. The app shows the player's view by default: what the player of the user's own character may see. A separate Storyteller's view, opened behind a spoiler warning, shows session records, hidden values and the words a narration flag names. It is limited to the chronicle screen and to opening a flag; the play screen never shows a hidden value.
- **Why:** It keeps play clean, and still gives everything to someone checking a flag, looking back at a finished chronicle, or testing a game they wrote.
- **Options rejected:** A, the player's view only (no spoilers, but the V5 starter's session records could never be shown, and a flag could say only that there is one); C, everything shown to whoever runs the app (the simplest to build, but it spoils the user's own game). Cost accepted: two views to build and test, and both offered by the engine's new command (A-013). Closes off nothing.
- **Depends on:** A-002, A-003, A-012, A-013, D-014, D-082
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "B", the option recommended, with its limit to the chronicle screen and to flags as put to them. What A-002 and A-003 put on screen could otherwise spoil a game for the person playing it: session records in the V5 starter are seen by the Storyteller only, cards hold values only the Storyteller sees, and a flag names the very words that may be a secret. The live messages of a session need no change, since they are already filtered for each viewer and flags already reach the front-end. The engine today sends no viewer the whole state (D-014, `DESIGN.md` section 17), so offering a Storyteller's view from the command of N1 needs an engine decision, with D-113. Guests at a hosted session are unaffected. Added later on 2026-12-22: the engine's stage 7 gives the Storyteller's view as `mythosline chronicle --storyteller` (D-113), and only on the machine that holds the save.

## A-015: How does the app draw a character sheet for a ruleset it does not know?

- **Status:** settled
- **Chosen:** A: from the ruleset's own declarations. The engine describes the experience's values to the app (each kind of entity and its values in the order declared, with each value's type, limits and audience), and the app turns value names into labels and whole numbers with a small range into tracks. B, a layout that the experience supplies, is deferred as A-028.
- **Why:** It works for every ruleset with nothing more to author, and a layout can be added on top later.
- **Options rejected:** C, a plain list of names and numbers, as the relay's page shows (nothing new in the engine, but hard to read as a sheet). Cost accepted: an addition to the engine, and related numbers stay on separate lines. Closes off nothing.
- **Depends on:** A-003, A-005, R-4, D-006, D-014
- **To verify:** none
- **Notes:** Settled on 2026-12-22: asked to choose between A, B and C, with A including the deferral of B, the user answered '"A" includes deferring B.', read as A with B deferred. The engine is system-agnostic (R-4), so a sheet for V5 cannot be built into the app, and today's `state` message gives names and values without their limits or order. A V5 Health track is three numbers (size, superficial damage, aggravated damage), which this shows as three lines; a d20 character's current and maximum hit points show as two. The engine's side is N3, and whether stage 7 builds it is part of D-113. The forms of AP7 (A-027) use the same description. Added later on 2026-12-22: the description is printed by `mythosline describe`, built in the engine's stage 7 (D-113).

## A-016: Which of Qt's two interface kits does the app use?

- **Status:** settled
- **Chosen:** A: Qt Widgets, the older kit, written wholly in C++.
- **Why:** The app is mostly prose, lists and text editing. Widgets has ready-made trees, tables, long-text views and a plain-text editor for these, in the same package as the rest of Qt's base, and it keeps the app to one language.
- **Options rejected:** B, Qt Quick, the newer kit (a striking, animated look is easier, but it is written in Qt's own language, QML, beside C++, needs a further package, and leaves more of the workbench's editor to build); C, both, Quick for play and Widgets for the workbench (two kits to learn, style and test, and a join between them). Cost accepted: the app looks like an ordinary desktop program unless work goes into its styling. Closes off rich animation, such as dice tumbling across the screen, without extra work. Changing kit later means rewriting the screens, though not the code behind them (A-019).
- **Depends on:** A-003, A-004, A-008
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. Colours, fonts and spacing can still give the play screen a mood of its own.

## A-017: Which Qt modules and which oldest version does the app allow, and on what licence terms?

- **Status:** settled
- **Chosen:** A: Qt 6.4 is the oldest version the app must build with. Qt is used under version 3 of the LGPL, linked as separate library files, and only modules offered under the LGPL are allowed.
- **Why:** Ubuntu 24.04's own packages then build the app, and MSYS2 gives Windows the current version. Nothing planned is known to need a newer Qt. A module from the GPL-only list, such as Qt Graphs or Qt HTTP Server, would put the whole app under the GPL.
- **Options rejected:** B, Qt 6.2, so that Ubuntu 22.04's packages build the app too (the widest gap to test across, and the oldest feature set); C, Qt 6.12 everywhere (one version to test, but Linux builders on Ubuntu 22.04 or 24.04 would need Qt's own installer, whose [guide](https://doc.qt.io/qt-6.5/qt-online-installation.html) starts with creating a Qt account). Cost accepted: the code is tested on 6.4 and on the current version, and uses nothing newer than 6.4. Closes off building the app from packages on Ubuntu 22.04. Raising the minimum later is easy.
- **Depends on:** A-004, A-006, A-007, A-016, D-022
- **To verify:** none. Checked on the web and confirmed by the user on 2026-12-22. Packaged versions of Qt: [Ubuntu 24.04](https://answers.launchpad.net/ubuntu/noble/+source/qt6-base) has 6.4.2, [Ubuntu 22.04](https://launchpad.net/ubuntu/+source/qt6-base/6.2.4+dfsg-2ubuntu1) has 6.2.4, and [MSYS2](https://packages.msys2.org/base/mingw-w64-qt6-base) has 6.12.1. The licence facts are on A-004. Tried on 2026-12-22 on Ubuntu 24.04: its packaged Qt is 6.4.2, and a throwaway program built with it started the engine, played the sample's scripted scene and ended on the right state digest, both with no window and with one on Qt's offscreen display.
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. It arrived one second after the question was posted, so the user was told how it was read and that it carries the licence terms, and can reopen it. This is the dependency entry for Qt. Without Qt the app would need another toolkit (A-004). The decisions so far need only Qt's core, window and Widgets modules, and its test module for tests; the network module is not needed, since the app talks to the engine and the relay through pipes (A-005, A-012). This entry is about building the app: what a finished Linux download runs on is settled with packaging (A-025). The engine's own licence is still open (D-068); the LGPL does not decide it.

## A-018: Which library, if any, keeps the key in the system's credential store?

- **Status:** settled
- **Chosen:** A: QtKeychain, a small Qt add-on that covers Credential Manager on Windows and the keyring on Linux through one interface.
- **Why:** It is an established library that does one job, and code that handles keys is a poor place to write our own.
- **Options rejected:** B, the app's own code for each system (no Qt add-on, but two pieces of security code to write and test, and Linux would probably still need a library to reach its keyring). Cost accepted: one more dependency to ship and keep current. Closes off nothing, since the app uses it in one place only.
- **Depends on:** A-004, A-007, A-009, A-017
- **To verify:** one thing, which AP2 proves: that a key is kept and read back in a real credential store on each platform. The rest was checked on the web and confirmed by the user on 2026-12-22. (1) Licence and upkeep: as on A-009, BSD 3-clause. (2) Packaged versions: 0.18.0 in MSYS2 and [0.14.2 in Ubuntu 24.04](https://answers.launchpad.net/ubuntu/+source/qtkeychain/0.14.2-1build5), both for Qt 6. Tried on 2026-12-22 on Ubuntu 24.04: a throwaway program built with 0.14.2, on a machine with no credential store, got an error and stored nothing. Not tried with a real store, nor on Windows.
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. This is the dependency entry for QtKeychain. Where a computer has no credential store, the app says so and uses the environment variable (A-009); it never writes the key to a file, so the library's option to fall back to unencrypted storage stays off. [Version 0.17](https://raw.githubusercontent.com/frankosterfeld/qtkeychain/main/ChangeLog) changed how keys are stored on Windows, so a key saved by an older version could not always be read; the app therefore treats a missing key as "ask for it", never as a failure.

## A-019: How is the app divided, and how is it tested without a person at the screen?

- **Status:** settled
- **Chosen:** A: two parts, checked when it matters. One part has no windows: it starts the engine or the relay, handles the messages, and keeps the state of the session and the list of saves. A thin second part draws the screens. The first is tested by CTest, the test runner the project already uses, against `engine serve --scripted`, comparing state digests, with no key and no cost. The screens get light automatic tests with Qt's own test module on its "offscreen" display, which needs no screen, and a short check played by hand. The automated checks on GitHub build the app only when the app, the engine's messages or the relay change.
- **Why:** Coding agents will build most of the app, and an agent cannot judge a window by eye, so the more of the app that runs without one, the more an agent can prove by itself. Building the app only when needed keeps Qt away from most engine changes.
- **Options rejected:** B, the same two parts, built on every push (every engine change waits for Qt to install and the app to build, on both platforms); C, one part, with the screens checked by hand (less structure at first, but most mistakes would show only in use). Cost accepted: a list of which files count, and an engine change outside that list could break the app unnoticed until the app is next built. Closes off nothing; moving to B later is a small change.
- **Depends on:** A-005, A-006, A-012, A-016, A-017, D-042
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. The first AP1 brief names the files that count.

## A-020: How are the app's screens arranged?

- **Status:** settled
- **Chosen:** A: one window with three places, Play, Chronicle and Workbench, and a bar on the left to switch between them. A session keeps running while the user looks at another place.
- **Why:** It is the easiest arrangement to learn and to test, and it keeps the play screen calm.
- **Options rejected:** B, a window for each (play on one monitor and edit on another, but more windows to manage, each to be kept in step with the others); C, one window of panels that the user drags, docks and rearranges (the most to build and test, and a busier screen for someone who only wants to play). Cost accepted: the user sees one place at a time. Closes off nothing: a place could later open in a window of its own.
- **Depends on:** A-002, A-003, A-008, A-014, A-016
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user's answer "A", the option recommended. A rough sketch of the Play screen, as shown to the user (illustrative only):

  ```
  ┌────────────┬──────────────────────────────┬────────────────────┐
  │ Play       │ The story, as it arrives     │ Sheet              │
  │ Chronicle  │                              │   Hunger   ●●○○○   │
  │ Workbench  │ [check: 7 2 9, hunger 6 4]   │   Resolve  ●●○○○   │
  │            │                              │ Night 3, 01:30     │
  │ Settings   │ What do you do?      [Send]  │ [Correct] [Close]  │
  └────────────┴──────────────────────────────┴────────────────────┘
  ```

## A-021: What are the app's smaller choices?

- **Status:** settled
- **Chosen:** ten small choices, approved together.
  1. The app runs one session at a time.
  2. It looks for the engine and the relay beside itself, then at the paths given in its settings.
  3. Settings and the list of chronicles are plain text in the user's own settings folder. The key is never among them.
  4. A new save goes in a `Chronicles` folder in the user's documents, unless they choose another place.
  5. Use is shown in tokens. A cost in money appears only once the user has entered their prices, since prices change.
  6. When a session reaches its token ceiling, the app offers to carry on with a higher one.
  7. When the model never answers a turn, the app offers to try it again.
  8. The app follows the system's light or dark setting, its text size can be changed, and it works from the keyboard and with a screen reader.
  9. English only.
  10. The app is outside the engine's hardware budget (`DESIGN.md` section 3). Its own memory target is set from what AP1 measures.
- **Why:** Each has an obvious answer, and each is easy to change later.
- **Options rejected:** none put; the ten were offered as one batch.
- **Depends on:** A-003, A-009, A-011, A-017, A-020, D-022, D-031, D-110
- **To verify:** none
- **Notes:** Settled on 2026-12-22: the user answered "LGTM" to the ten as listed. Item 5 needs the engine to report tokens by kind (N7, part of D-113); until it does, the app shows tokens only. Item 6 works by restarting the engine on its save with a larger `--session-tokens`, which continues the open session; what the ceiling counts is D-112. Item 7 follows the user's answer to D-110 of the same day, that such a turn is put back and can be played again with the same dice, which the engine's log records at its next reissue. Whether narration is plain text or carries marks is the engine's to say (the stage-seven agenda's B-4); the app shows it as it comes.

## A-029: Does the user approve `app/DESIGN.md` revision 1?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-12-22, at `app/DESIGN.md` revision 1, with the eight choices listed in the notes and with A-030 deferred until AP3.
- **Why:** The design rests on A-001 to A-021, all of them the user's own answers, and covers AP1 and AP2 in full.
- **Options rejected:** none put; the user was asked to approve it or name what to change.
- **Depends on:** A-001 to A-021
- **To verify:** none here. The facts it relies on are on A-004, A-007, A-009, A-017 and A-018.
- **Notes:** Settled on 2026-12-22: the user's answer "LGTM" in the project chat, which also confirmed the facts about Qt's licence and the packaged versions of Qt and QtKeychain. Revision 2 of the design changes its status line only. The document was written the same day from A-001 to A-021. It makes eight choices that no entry covers, approved with it:
  1. Qt's "Fusion" style on both platforms, coloured from the system's palette, because the older Windows style that Qt otherwise uses never goes dark (section 12).
  2. JSON, child processes and settings files all come from Qt's Core module, so the app has no third dependency (section 3).
  3. Until the app is named (A-026), its program is `engine-app` and the build option that turns it on is `ENGINE_APP` (section 3).
  4. A user who leaves during a turn waits while the engine finishes and saves it, and can stop it at once after a warning (section 5).
  5. Solo play is for experiences with one player character. One with more is played by hosting, from AP4 (section 5).
  6. The app never deletes or renames a save. Taking a chronicle off the list leaves its files alone (section 7).
  7. Text from the engine is always shown as plain text, so that markup in it does nothing (section 8).
  8. The app keeps no log of its messages unless started with `--log`, since they hold the words of narration flags (section 13).

  The next step is the briefs for AP1, which can be written after the engine's stage 7 has settled its messages and names, and built after stage 7 is built (A-010).

## A-031: Does the user approve `app/DESIGN.md` revision 3, which follows the engine's stage 7?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-12-22, at `app/DESIGN.md` revision 3, with the seven choices listed in the notes.
- **Why:** The design now uses the engine's own names, messages and commands, so AP1's briefs can quote it. No decision was reopened.
- **Options rejected:** none put; the user was asked to approve it or name what to change.
- **Depends on:** A-012 to A-015, A-021, A-029, D-092, D-110, D-112, D-113, D-117, D-118, D-120, D-124
- **To verify:** none here. What the build still has to show is on A-007 and A-018.
- **Notes:** Settled on 2026-12-22: the user's answer "LGTM" in the project chat, to a post that gave the seven choices. Raised the same day, when the engine's design for stage 7 was approved (D-124) and settled the names, messages and commands that the app builds on. It replaces A-029's approval of revision 1 for the parts it changes: the names, and sections 5, 7 and 14. Revision 4 changes the status line only. The seven choices that no entry covers, approved with it:
  1. *Try again*, for a turn the model never answered (A-021, item 7), moves from AP2 to AP1, because nothing else can be played while a session's opening waits (section 5).
  2. While a turn waits, the user can try it again or type a new line, and is told that a new line drops the old one for good. Correcting an earlier turn is not offered until then (section 5).
  3. At the token ceiling the app offers to close the session as well as to carry on with a higher one, since the ceiling now counts one session and the closing turn may pass it (D-112; section 5).
  4. When an experience's files have changed, its old chronicle must be carried over before it can be played or read, which is the engine's rule. The app shows the engine's report first, asks, writes the new save beside the old one, and points the list at the new one (section 7).
  5. The app checks the engine with `mythosline --version` before it starts anything (section 5).
  6. Until A-026 the program is called `mythosline-app`, in place of `engine-app` (A-029, item 3); the build option stays `ENGINE_APP` (section 3).
  7. The app's own files are under the MIT licence, as the rest of the repository is (D-120, which left this to this log; section 3).

  The next step is the briefs for AP1. They are written now, and built after the engine's stage 7 is built (A-010).

## A-032: Does the user approve the five briefs for AP1, and the three changes they make to the design?

- **Status:** settled
- **Chosen:** Approved by the user on 2026-12-22: the five briefs for AP1, with the seven choices listed in the notes, and the three changes to `app/DESIGN.md`. No change was named.
- **Why:** Each brief stands alone, so an agent who has seen none of this can build from it, and briefs that run side by side touch no file in common. The first design change lets the app turn away a game for several players before a save is made or the model is called. The other two follow from what AP1 needs.
- **Options rejected:** none put; the user was asked to approve them or name what to change.
- **Depends on:** A-010, A-011, A-013, A-016 to A-021, A-031, D-110, D-113, D-124
- **To verify:** none here. What AP1 has to show is in its "Done when" list and on A-007.
- **Notes:** Settled on 2026-12-22: the user's answer "Approved" in the project chat, to a post that named the briefs and the three design changes. The design is now revision 5, changed in those three places and its status line only. The briefs were reissued at revision 2 with no choice changed: they quote the design's new wording, and they state facts that the engine's approved briefs for stage 7 (D-126) have settled since, namely what `ready` holds for a waiting turn, what `mythosline describe` does with a game that has problems, and which `curl` package Windows may need. Stage 7 is not built yet, so each brief is compared with what was really built before its work starts. The build starts after that, on the user's word. Raised the same day, once A-031 was settled.

  **The build began on 2026-12-23**, on the user's word, once the engine's stage 7 was built. Before AP1-02 and AP1-03 start, both were compared with the engine as it was built and with its design at revision 35 (D-129), and reissued at revision 3. No choice was reopened. What changed in them:
  1. Three quoted sentences of the engine's section 15 follow its new wording: `waiting` is `null` when the turn put back is the opening, a fresh `state` follows a turn that is put back, and `chronicle` never gives three of the reasons.
  2. The engine writes the sentence of a refused start on standard error as well as in its message, so the start panel shows it once and not twice (AP1-03, choice 5).
  3. While an opening waits to be tried again the engine refuses to close the session, so the app does not offer it (AP1-02, choice 9).
  4. The small game for the app's tests was run on the engine, all four of its cases passed, and the brief gives their digests. The test of a save that is already open is now spelled out, and needs no network and no real key.
  5. Facts about the build: MSYS2's `curl-winssl` package, GitHub's checks, which run again, and the repository, which is public.

  **AP1-01, AP1-02 and AP1-03 were merged on 2026-12-23** (pull requests 16, 18 and 17 of Mythosline-AI), AP1-01 from revision 2 of its brief. AP1-04 and AP1-05 were then compared with the engine and with what those three left, and reissued at revision 3. No choice was reopened. What changed in them, beside the facts about the build in item 5 above:
  1. The token ceiling can be reached while a turn waits, since a turn that is put back still counts its tokens. Only *Carry on* is offered then, because the engine would end the retried turn at once, with no story for it (AP1-04, choice 6).
  2. While a turn waits, holding Enter down does not count as the second, deliberate press that sends a new line and drops the turn (AP1-04, choice 8).
  3. A session that cannot be started again shows the engine's list of problems on the Play screen too, as the start panel does (AP1-04, choice 10).
  4. Every control on the Play screen stays in reach in the window's smallest size, and with the largest text.
  5. Neither stand-in for the engine can play a turn behind the real window, so AP1-05 makes a small one of its own to test the window being shut during a turn. It also mends one test that read the settings of whoever ran it.
  6. The section in `README.md` says that no release holds the app, and the list of checks by hand asks how long the first start takes.

  **AP1-04 was merged on 2026-12-23** (pull request 19), with its 14 small choices as built. It departs from its brief in one place: the screen hands the keyboard to the line box itself and not through Qt's focus proxy, with which Tab would never reach the story (choice 13). AP1-05 was then compared with it, by playing its scenes through the real window in a throwaway test, and reissued at revision 4 with no choice changed. It now says what the Play screen's controls are and how the keyboard moves between them, how a Windows test measures memory without a library that the app may not link, and that the check with a screen reader notes whether anything is said by itself when a turn ends or is put back. To carry into AP2's briefs: a few lines that leave out a repeated sentence (`problems_beside`) stand in both `main_window.cpp` and `play_screen.cpp`, and want one home.

  `app/DESIGN.md` still says that it follows the engine's design at revision 34, not yet built; its next revision puts that right. The briefs are `Briefs/BRIEF-AP1-01-build-and-empty-window.md`, `-02-session-without-a-window.md`, `-03-window-start-and-settings.md`, `-04-play-screen.md` and `-05-acceptance-and-check.md`. They run in the order 01; then 02 and 03 side by side, which touch no file in common; then 04; then 05. Nothing is built before the engine's stage 7 is (A-010).

  **Three changes to `app/DESIGN.md`**, found while writing them, and made in its revision 5. As they were put to the user:
  1. Section 5, "One player character", now says that `ready` shows how many there are. By then the save has been made and the opening turn is already calling the model. It would read: "Solo play is for an experience with one player character. Before it starts a session the app asks `mythosline describe <experience>`, which names the player characters and makes no save and no model call. For one with more, the app says that it is played by hosting (section 6), and until AP4 it says that the app cannot play it yet."
  2. Section 14's table gives `mythosline describe` as first used by AP2. It would say "AP1 for the player characters, AP2 for the values".
  3. Section 3 says that CMake finds Qt and QtKeychain. It would say that it finds Qt, "and from AP2 QtKeychain", since AP1 stores no key.

  **Choices in the briefs that a user would notice**, approved with them:
  1. While a turn waits to be tried again, *Send* reads "Send, and drop the waiting turn", and Enter only moves to it, so that a new line takes a second, deliberate press (AP1-04, choice 8). That is the warning A-031 asks for.
  2. At the token ceiling the app offers to carry on with twice the ceiling (AP1-04, choice 9). Closing the session there comes with *Close*, in AP2.
  3. Cancelling while the engine starts ends it at once (AP1-02, choice 10). Shutting the window during a turn waits for the turn to end, and offers to stop at once (AP1-03, choice 11).
  4. The start panel begins with the last game and save, until AP3 has the list of chronicles (AP1-03, choice 6).
  5. A continued game shows its story from that point on, and says so, until AP3 reads the rest back (AP1-04, choice 15).
  6. Enter sends a line and Shift and Enter begins a new one. A dice line opens in place to show what was asked and what came of it (AP1-04, choices 5 and 7).
  7. The app's tests have a small game of their own, in a made-up system, so that nothing in the app can lean on V5 (AP1-02).

  **Tried in advance**, on Ubuntu 24.04 with Qt 6.4.2, in a throwaway build that was not kept: the sample's scene played to the engine's digest; an opening put back and tried again, against a stand-in for the engine; a story of 200 turns redrawn in 8 milliseconds a piece, in 33 MB; and dark colours taken from a dark GTK theme on a virtual screen. Nothing has been tried on Windows. Qt 6.4.2's source says that no console window opens for the engine there, and AP1-01 has to prove it.

## A-033: What does the app look like?

- **Status:** deferred until AP2
- **Notes:** Raised on 2026-12-23, when the user saw the window that AP1-03 built and accepted its plain look for now, as something to stand in until later. None of the stages in A-011 names a visual design. Until this is settled the app uses Qt's own widgets, the system's colours and the Fusion style (A-029), with no style sheet, so that nothing has to be undone. AP2 is proposed because it finishes the Play screen; the user can bring it forward. To be weighed then: how far the look goes (colours, type and spacing, or drawn parts too), whether an experience may bring its own, and what has to hold whatever is chosen: light and dark, text at any size, and a screen reader (A-021).

## A-028: May an experience supply a layout for the character sheet?

- **Status:** deferred until AP3
- **Notes:** Raised on 2026-12-22 as option B of A-015, which the user deferred until AP2 has been played. The layout would name groups, labels and combined tracks, so that V5's three Health numbers show as one row of boxes and a d20 character's hit points as one bar; an experience with none falls back to A-015's sheet. It adds a kind of file, or keys in `experience.toml`, that the engine's loader and validator must accept, so it needs an engine decision too.

## A-030: Does a new chronicle get its own copy of the experience's files?

- **Status:** deferred until AP3
- **Notes:** Raised on 2026-12-22 while writing `app/DESIGN.md` section 7, and deferred with its approval (A-029). The engine refuses a save once any file of its experience changes (D-007). An experience that comes with a download changes when the user updates it, and one that the user is writing changes all the time. To be weighed then: a copy kept beside each save (the chronicle never stops, but a fix to the game does not reach it by itself), or one shared folder and the engine's command that carries a save over (D-092).

## A-022: How do guests outside the host's own network reach a hosted session?

- **Status:** deferred until AP4
- **Notes:** The relay speaks plain HTTP and leaves encryption to a web server placed in front of it (D-049), which is a lot to ask of someone who installed a desktop app. To be weighed then: the local network only, with a clear warning; a written guide to putting a web server in front; or a tunnel run by a third party, which would be a dependency and would see the traffic.

## A-023: What does the workbench's text editor use?

- **Status:** deferred until AP5
- **Notes:** Either Qt's own plain-text editor with a small highlighter of the app's own for TOML and Lua, or an editor library, which would be a dependency with its own entry.

## A-024: How does the workbench behave when files change under it, and when an edit would strand a save?

- **Status:** deferred until AP5
- **Notes:** Several AI agents may be writing the same experience on disk while it is open in the app (R-6), and each part has an owner (D-019). The app must not overwrite their work or hide it. An edit also stops every save of that experience from loading (D-007), until the engine decides otherwise (D-092, stage 7). D-092 was settled on 2026-12-22: `mythosline carry` writes a new save that fits the changed files and leaves the old one.

## A-025: How is the app packaged?

- **Status:** deferred until AP6
- **Notes:** The app's download must carry Qt's library files, their licence texts and an offer of their source (A-004), and either contain the engine and the relay or say where to find them. It should be separate from the engine's archives (D-066), so that nobody who wants only the engine downloads Qt.

## A-026: What is the app called?

- **Status:** deferred until AP6
- **Notes:** It should follow the engine's own name, which is open as D-067 in stage 7. Until then it is "the app". The engine's name was settled on 2026-12-22: Mythosline-AI, with programs called `mythosline`, `mythosline-client` and `mythosline-relay` (D-117).

## A-027: How do the forms work?

- **Status:** deferred until AP7
- **Notes:** The user chose forms as a later stage (A-008). To settle then: which kinds of thing get a form, and how a form saves a file without losing the comments and layout its author wrote. It uses the same description of an experience's values as the sheet (N3, A-015).
