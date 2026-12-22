Revision: 2

Status: Approved (A-029)

# Design: the desktop app for the tabletop RPG engine

This document describes a desktop app for the engine in this repository: a window in which a person plays a game run by an AI, hosts one for friends, looks back over a long game, and writes games of their own. It is a separate part of the project, kept in `app/`. Nothing of it is built yet, and nothing will be until the engine's stage 7 is built (A-010).

Each section names the entries it rests on. **A-numbers** are the app's decisions, in `app/DECISIONS.md`. **D-numbers** and **R-numbers** are the engine's decisions and fixed requirements, in `DECISIONS.md` and `DESIGN.md` at the top of the repository; "the engine's section 15" means a section of that `DESIGN.md`. **AP1 to AP7** are the app's build stages (section 2). **N1 to N9** are the things the app needs from the engine that it does not have today (section 14).

The document covers AP1 and AP2 in full, since they are built first. AP3 to AP7 are covered as far as decisions have been made; each is completed when its stage is planned.

Terms used throughout:

- **Engine:** the C++ program that runs a game. It holds the rules, the dice and the state of the game, and calls the AI model. It has no display.
- **Storyteller:** the AI model acting as game master.
- **Experience:** one playable game: its rules, setting, scenes and characters, as a folder of plain-text files.
- **Save:** a folder in which the engine keeps one game in progress.
- **Chronicle:** a long game played over many sessions on one save.
- **Session:** one sitting of play, from its opening to its closing (the engine's section 16).
- **Serve protocol:** the messages through which a front-end runs a session with the engine: one JSON object per line (JSON is a plain-text format for structured data), over the engine's standard input and output (the engine's section 15).
- **Relay:** the program in `relay/` that lets players on other machines join a session from a web browser (the engine's section 19).
- **Viewer:** the player a message is for, named by the ID of their character.
- **Turn:** one line from a player and everything the engine and the Storyteller do in answer to it.
- **State digest:** a short fingerprint the engine computes from every value in the game, so that two runs can be compared in one line.
- **Test case:** a file holding a player's lines, the model's canned replies and the dice, which the engine can play with no network, no key and no cost.
- **V5:** Vampire: The Masquerade 5th Edition, the rules system the engine is proven against. **d20** stands for a quite different kind of system, used to check that nothing here fits V5 alone.
- **Qt:** the C++ library the app's interface is built with. **Widgets** is its older interface kit, the one used here.
- **Credential store:** the part of the operating system that keeps secrets for programs: Credential Manager on Windows, the keyring on Linux.

## 1. What the app rests on

Rests on: A-001 to A-003, A-005, A-006.

The engine has seven fixed requirements. The app changes none of them; this is what each means for it.

| Requirement | In short | What it means for the app |
|---|---|---|
| R-1 Headless core | The engine does no rendering; front-ends attach through an API | The app is a front-end. It includes no engine header and links no engine library |
| R-2 Model layer | A thin interface to the model, with one backend to start | The app never talks to a model. It only hands the engine the key |
| R-3 Play | Solo, or a small group, with an AI Storyteller | The app plays solo (section 5) and hosts a group (section 6) |
| R-4 Rules | The engine is system-agnostic | So is the app: it contains no word of any ruleset (section 8) |
| R-5 Authoring | An experience is plain-text data and scripts | The workbench edits those files, and no other format (section 11) |
| R-6 Multi-agent authoring | Several agents may build one experience at once | The workbench must live with files changing under it (A-024) |
| R-7 Lightweight | Few dependencies and a small footprint | The engine never needs Qt, and its build never looks for it (section 3) |

Three rules follow, and the rest of the document keeps to them:

1. **The engine decides, the app shows.** The app never works out a rule, a die or a change of state. Where it lacks something, the engine is asked to provide it (section 14).
2. **The engine decides who may see what.** The app shows what it is sent for a viewer, and never filters secrets itself (A-013, A-014).
3. **One way of talking.** Solo play and hosting use the same messages (A-012), so there is one piece of code for both.

## 2. Staged build plan

Rests on: A-010, A-011.

Seven stages, each ending in something that runs and can be tested on both platforms. AP1 is the smallest slice that works from end to end. Each stage begins by settling the entries deferred to it. Building starts after the engine's stage 7 is built.

### AP1: a solo session in a window

| Part | What it does | Section |
|---|---|---|
| Build | The option that turns the app on, Qt found and checked, the checks on GitHub | 3 |
| Windowless part | Starts the engine, reads and writes messages, keeps the state of the session | 4, 5 |
| Play screen | The story as it streams, a line to type in, dice, notices and status lines | 8 |
| Start panel | Picks an experience folder and a save folder; finds the engine beside the app, or where its settings say | 5, 10 |

**Done when**

- the app plays the sample's scripted scene (`examples/v5_sample/scenes/tests/gate_guard.toml`) with no key, and ends on the state digest that `engine test` prints for that file, on both platforms;
- the windowless part does the same with no window, as an automated test;
- the app starts and plays on Windows, built with MSYS2's Qt, with no console window appearing beside it;
- the engine builds and passes its tests on a machine with no Qt;
- the app's memory in use is measured on both platforms, and its target set from that (A-021, item 10).

The key comes from the environment variable. AP1 needs nothing new from the engine.

### AP2: the whole play screen

The live sheet, correcting a turn, closing a session, narration flags, trying an unanswered turn again, and the key typed into the app and kept in the credential store. Sections 8, 9 and 10.

**Done when** a scripted session is opened, corrected and closed from the window, ending on the digest `engine test` prints for the same test case; a V5 sheet and the sheet of the engine's d20 fixture are drawn with no code for either; and a key survives a restart of the app and appears in no file the app writes. The sheet needs N3.

### AP3: the chronicle

Picking and starting saves, the story so far, session records, cards, corrections, and tokens or cost. Section 7. **Done when** a finished save can be browsed with no key and no model call, then continued. Needs N1 and N2; the cost needs N7. A-028 and A-030 are settled first.

### AP4: hosting

The app starts the relay, hands out the join links, shows who has joined, and keeps what is the host's alone. Section 6. **Done when** a two-player scripted session is hosted from the app with a guest in a browser. Needs N6. A-022 is settled first.

### AP5: the workbench

The file tree, the editor, and runs of the validator and the tests with a jump to the line. Section 11. **Done when** a planted mistake in a sample is found, reached by a click, fixed, and the tests pass, all inside the app. A-023 and A-024 are settled first.

### AP6: packaging

The app's own download for Windows and Linux, with Qt's files and licences, and its name. **Done when** each download runs on a machine with no build tools. A-025 and A-026 are settled first.

### AP7: forms

Editing an entity (one thing in the game, such as a character or a scene) through a form built from the ruleset's schema, which is its declaration of what each kind of thing holds. **Done when** a character edited by form in a V5 sample and in a small d20 fixture passes the validator, with no code for either ruleset. A-027 is settled first.

## 3. Build, platforms and dependencies

Rests on: A-004, A-006, A-007, A-016 to A-019, D-022.

**Platforms.** Windows, through MSYS2's UCRT64 environment (the Windows build tools the project uses), and Linux. They are the engine's own two.

**Language and build.** C++20 and CMake, as the engine. A CMake option, `ENGINE_APP`, is off by default. With it off, nothing under `app/` is read and Qt is never looked for. With it on, CMake finds Qt 6.4 or later and QtKeychain, or stops with a message naming the packages to install. The program is called `engine-app` until A-026 gives it a name.

**Dependencies.** Two, both used by the app alone.

| Dependency | What it does | Licence | How it is contained |
|---|---|---|---|
| Qt 6.4 or later | The screens, child processes, JSON, settings files, and tests of the screens | LGPL version 3 (the modules used) | Linked as separate library files. Only the Core, Gui, Widgets and Test modules, and only features present in 6.4 |
| QtKeychain | Keeps the key in the system's credential store | BSD 3-clause | Used from one source file, behind a small interface of the app's own (section 10) |

JSON, child processes and settings files all come from Qt's Core module, so the app needs no other library, the engine's vendored ones included.

**Rules that come with Qt's licence** (A-004, A-017). A module offered only under the GPL, such as Qt Graphs or Qt HTTP Server, is never used. Qt stays in library files that a user can replace. The app's downloads carry the licence texts, a notice and an offer of Qt's source, which is AP6's work.

**Versions tested.** The oldest and the current: 6.4.2, from Ubuntu 24.04's packages, and whatever MSYS2 has (6.12.1 on 2026-12-22). A feature newer than 6.4 would fail on the first, so the check guards the rule.

**Checks on GitHub.** A workflow of the app's own builds and tests it on both platforms, on Ubuntu 24.04 by name rather than "latest", so that the oldest Qt stays tested. It runs only when files change under `app/`, in the engine's code that writes the messages, or in the relay; AP1's first brief lists them. The engine's own workflow does not change, and never installs Qt.

**Footprint.** The app is outside the engine's hardware budget (the engine's section 3), which measures the engine alone. AP1 measures the app's memory, and a target is set from it.

## 4. The two parts

Rests on: A-005, A-012, A-016, A-019.

The app is two parts, so that most of it can be tested without a window.

```
app/
  CMakeLists.txt
  core/        the windowless part: a library that links Qt's Core module and nothing else
  screens/     the screens and main(): links core/, Qt's Widgets module and QtKeychain
  tests/       tests of both
  DECISIONS.md, DESIGN.md
```

**The windowless part** (`core/`) starts the engine or the relay, turns lines of JSON into the state of the session, sends the user's lines, and keeps the settings and the list of chronicles. It cannot open a window, because it does not link the modules that could; the build enforces the split.

**The screens** (`screens/`) draw what the windowless part holds, and pass on what the user does. They hold no state of the game of their own. A rule for the coding agents who build them: if a test needs a window to check a thing, first ask whether that thing belongs in `core/`.

The join between them is one object for a session (illustrative only; the names are settled in AP1's briefs):

```cpp
// app/core/session.hpp
class Session : public QObject {
    Q_OBJECT
public:
    void start(const SessionOptions& options);  // the engine, the experience, and a save or a test case
    void say(const QString& line);              // sends `turn`
    void correct(int turn, const QString& note);
    void close();                               // sends `close`: plays the closing turn
    void leave();                               // closes the engine's input: the session stays open
    const Table& table() const;                 // everything the screens draw
signals:
    void changed(Change what);
    void ended(const Ending& how);
};
```

**No threads.** Qt reports the engine's output as events in the program's one main loop, so a slow turn never freezes the window and no lock is needed.

**Independence.** A test like the client's and the relay's fails if anything under `app/` includes an engine header, links an engine library or reaches outside `app/`.

## 5. A solo session

Rests on: A-005, A-010, A-021, D-013, D-041, D-042, D-065, D-083, D-084, D-090.

**Starting.** The app runs `engine serve <experience> --save <folder>` as a child process (a program it starts and owns), with its input and output connected to the app. It finds the engine beside itself, then at the path in its settings (A-021). Each run of the engine is one session of the app's, and the app runs one at a time. For tests it can start the engine with `--scripted <test case>` in place of a save.

**One player character.** Solo play is for an experience with one player character, which `ready` shows. For one with more, the app says that it is played by hosting (section 6), and until AP4 it says that the app cannot play it yet.

**The states of a session.** The screens draw from these, and enable only what each allows:

| State | It begins when | The user can |
|---|---|---|
| Not running | the app opens, or a session has ended | start one |
| Starting | the engine is started | cancel |
| Waiting for a line | `ready` and `state` have arrived, or `turn_end` arrives | send a line, correct a turn, close, leave |
| Playing | a line, a correction or a close is sent, or `opening` arrives | read, and look at other places |
| Finishing | the user leaves, or a closing turn has ended | wait, or stop at once |
| Ended | the engine exits | read what is on screen, start again |

Today `ready` does not say whether an opening turn follows. So the app lets the user type at once, and moves to Playing if `opening` arrives; a line sent early waits in the engine's input until the opening has ended. If stage 7 adds the answer to `ready`, as its agenda proposes (B-8), the app waits for the opening instead.

**What the app does with each message.** The engine's section 15 defines them; this is the app's side. A field or a message type the app does not know is ignored, as that section requires.

| Message | What the app does | From |
|---|---|---|
| `ready` | Checks `protocol`; shows the experience's name, the status lines and the tokens used | AP1 |
| `state` | Replaces everything held about the game's values | AP1 |
| `opening`, `turn_start`, `closing` | Begins an entry in the story, with its number and, for `turn_start`, the line and who said it | AP1 |
| `text` | Adds the piece to its reply in the current entry | AP1 |
| `discard` | Removes that reply's text, and nothing else | AP1 |
| `action` | Adds a line of dice to the entry (section 8) | AP1 |
| `whisper` | Adds the text to the entry, marked as private | AP1 |
| `change` | Updates one value | AP1 |
| `notice` | Shows the text; acts on `kind` where the app knows it | AP1 |
| `summarising` | Shows that a longer pause is expected | AP1 |
| `turn_end` | Replaces the streamed text with the whole narration; updates status, tokens and digest | AP1 |
| `error`, `bad_message` | Shows the text beside the line it refuses, and gives the line back to edit | AP1 |
| `error`, `failed` | Shows the text, and the engine's standard error with it | AP1 |
| `correction` | Marks the turn as corrected, with the note | AP2 |
| `turn_replaced` | Folds the old version of the turn away behind its note, and begins the new one | AP2 |
| `flag` | Marks the turn; the words are behind the spoiler warning (section 9) | AP2 |

**The protocol's number.** The app is built for one version of the protocol (3 today; what stage 7 leaves by the time AP1 is built). If `ready` carries another, the app says that this engine and this app do not fit each other, names both numbers, and ends the session before a line is sent.

**Closing and leaving are different.** *Close* sends `close`: the engine plays the closing turn, makes the session's record, and exits. *Leave* closes the engine's input: no closing turn is played, and the session is still open when the save is next started. The screen names both plainly, since a session that is never closed never gets a record.

**Leaving during a turn.** The engine cannot cancel a turn; it finishes the one it is playing and saves it. So when the user leaves, or shuts the window, during a turn, the app closes the engine's input, says that it is finishing the turn, and waits; the live test's turns took 24 to 45 seconds. *Stop at once* ends the engine there and then, after a warning: the save still opens, but keeps whatever that turn had already changed, with no narration for it.

**A turn the model never answered.** By D-110 (answered by the user on 2026-12-22) the engine will put such a turn back, dice included. The app then offers to try it again (A-021). The message that carries this is stage 7's to define.

**The token ceiling.** When `budget.spent` is true, the app stops offering to send, says why, and offers to carry on with a higher ceiling (A-021). It does so by leaving, then starting the engine on the same save with a larger `--session-tokens`, which continues the open session.

**When the engine will not start, or stops.** If it exits before `ready`, the app shows its error text whole, since that names the file and line of a broken experience. Once N4 gives each cause a fixed word, the app offers the fitting next step, such as opening the settings when the key is missing. If the engine stops unexpectedly during play, the app says so, keeps the story on screen, and offers to open the save again.

**V5 check.** The V5 starter plays through these messages alone: its opening runs the Rouse Check on waking, a check arrives as one `action` with two groups of dice, Hunger and the night arrive as status lines, and dawn as a closing turn. **Opposite check.** A d20 session differs only in what the messages carry: one twenty-sided die in place of two groups, hit points in place of Hunger. No row of either table above names a rule.

## 6. Hosting a group

Rests on: A-002, A-012, A-014, D-049, D-063, D-065. Built in AP4.

When the user hosts, the app starts the relay instead of the engine, and the relay starts the engine. The app and the relay exchange JSON lines through the relay's input and output, over a **host's channel** that the relay does not have today (N6).

- **From the relay:** the join link of each player character, who has joined and left, narration flags, errors, and every message addressed to the host's own character.
- **To the relay:** that character's lines and corrections, and `close`.

The messages for the host's own character are those of section 5, unchanged, so the play screen is the same. A panel beside it lists the seats, each with its character, its link to copy, and whether someone is there. A host may name no character of their own; they then see the seats and the flags, and can close the session. While hosting, the user may send a line during another player's turn, and it waits its place, as a guest's does.

Guests see what they see today: the relay's own page, with their own character's view. The relay's rules on keys, links and seats do not change.

**Not settled:** how guests outside the host's own network join (A-022). Until then the relay listens where it does by default, on the host's machine only.

**V5 check.** A coterie of three: the host plays one vampire and two guests join by link. Each clan reaches only its own player's screen, the host's included, and a flag that names the Prince's sire reaches the host behind the spoiler warning. **Opposite check.** A d20 party of four joins in the same way; a monster's hidden hit points reach nobody's play screen.

## 7. The chronicle

Rests on: A-003, A-013, A-014, A-021, D-007, D-078, D-084. Built in AP3.

**The list.** The Chronicle screen opens on the user's chronicles. The app remembers, for each, the save's folder, the experience's folder and a title. A new save goes in a `Chronicles` folder in the user's documents unless they choose another place. The app never deletes or renames a save: taking a chronicle off the list leaves its files where they are, and a folder can be added back.

**Reading a save.** The app never reads a save's files itself, because they hold the Storyteller's private notes and other players' whispers beside the story. It runs a new engine command (N1, N2) that reads a save and prints only what a given viewer may see: the story so far, session records, cards, corrections and flags, and whether a session is open. The command needs no key, rolls no dice, calls no model and changes nothing.

**What the screen shows.** For the chosen chronicle: the story by session and turn; the people and places met, each drawn as the sheet is (section 8); corrections; tokens used; and *Continue*, which goes to the Play screen. The same command gives the Play screen the earlier story when a save is continued.

**Tokens and money.** Use is shown in tokens. A cost in money appears once the user has entered their own prices, and only if the engine reports tokens by kind (N7), since fresh, cached and written tokens are priced differently.

**When the experience's files have changed,** the engine refuses the save (D-007). Stage 7 will add a command that carries a save over to the changed files, writing a new save and leaving the old one (D-092, answered by the user on 2026-12-22). The app offers that command and adds the new save to the list. Whether a new chronicle should have its own copy of the experience, so that this comes up less often, is A-030.

**V5 check and opposite check.** A chronicle's sessions, turns, records and corrections are the engine's own ideas, and its cards are drawn from the ruleset's declarations, so a V5 chronicle of Kindred and a d20 campaign of innkeepers and monsters are browsed by the same screen.

## 8. The Play screen and the sheet

Rests on: A-015, A-016, A-020, D-006, D-014, D-085.

**One window, three places** (A-020). A bar on the left switches between Play, Chronicle and Workbench, with Settings below them. A session keeps running while the user looks at another place, and the bar marks Play when a turn ends there. A place that is not built yet is not shown.

```
┌────────────┬──────────────────────────────┬────────────────────┐
│ Play       │ The story, as it arrives     │ Sheet              │
│ Chronicle  │                              │   Hunger   ●●○○○   │
│ Workbench  │ [check: 7 2 9, hunger 6 4]   │   Resolve  ●●○○○   │
│            │                              │ Night 3, 01:30     │
│ Settings   │ What do you do?      [Send]  │ [Correct] [Close]  │
└────────────┴──────────────────────────────┴────────────────────┘
```

**The story** is one long page that follows the newest text unless the user has scrolled up. Everything the engine sends is put on screen as plain text, never as HTML or any other markup, because it was written by a model or a stranger's experience, and Qt's text views would otherwise act on markup in it.

**Dice.** Each `action` the viewer may see is one line: the action's name, then each roll's tag and dice in the order rolled, as the text client shows them. A click opens the arguments and the result the ruleset's script returned, as names and values.

**Status lines** are shown as the engine sends them, a label and a text each. The app never builds one itself.

**The sheet** (AP2) is drawn from the ruleset's own declarations, which the engine describes to the app (N3): each kind of entity, and its values in the order declared, each with its type, limits and audience. It shows the user's own character, by these rules alone:

| The value is | It is drawn as |
|---|---|
| a whole number with a minimum of 0 or 1 and a maximum of 10 or less | a track: filled and empty dots |
| any other whole number | the number |
| a yes or no value | `yes` or `no` |
| a text | the text; an empty one is left out |
| a reference to something in the game | the last part of its ID, in words |
| a list | its items, separated by commas |

A value's label is the last part of its name, in words: `health_superficial` becomes "Health superficial", and `attribute.charisma` becomes "Charisma". A value the viewer may not see never arrives, so there is nothing to hide.

**V5 check.** Hunger (0 to 5), each attribute (1 to 5) and each skill (0 to 5) are tracks. Health is three numbers, so it shows as three lines; a single row of boxes would need a layout from the experience, which is deferred (A-028). A check's normal and Hunger dice are two groups with their own tags. A clan shows on its own player's sheet and nobody else's.

```
Hunger               ●●○○○
Health max           ●●●●●●●○○○
Health superficial   ●●○○○○○○○○
Health aggravated    ●○○○○○○○○○
```

**Opposite check.** The engine's own d20 fixture (`tests/game/fixtures/d20_good`) declares current and maximum hit points, six ability scores from 1 to 30, a list of conditions, and whether a creature is hostile. They show as two numbers, six numbers, a list, and yes or no. An attack is one die with twenty sides. The table names nothing from either system. Its weakest point is the same in both: numbers that belong together stay on separate lines.

## 9. What the user may see

Rests on: A-014, D-014, D-082.

The person who runs the app usually plays in the game too, so some of what the app could show would spoil it.

**The player's view** is what the app shows unless asked: what the player of the user's own character may see. During play it is simply what arrives, since the engine filters every message for its viewer. In the Chronicle it is what the reading command gives for that viewer.

**The Storyteller's view** is a second view, opened on purpose, behind a warning that it will spoil the game. It shows session records that the experience keeps from players, hidden values, and the words that a flag names. It exists in two places only: the Chronicle screen, and opening one flag. The Play screen never shows a hidden value. The view closes when the user leaves the screen, and opens again only by choice.

**Flags.** A **flag** is the engine's warning that a narration may have given away a secret or stated something not on record. Its words may be the secret itself, so the Play screen says only that a turn was flagged. Opening the flag passes through the warning.

**Two places that show secrets by their nature.** The Workbench shows an experience's files as they are, since its purpose is to write them. And a problem in an experience's files is reported with the engine's own words, which may quote them.

**V5 check.** In the V5 starter, session records, a person's want and need, and an unknown Kindred's clan are the Storyteller's; the player's view leaves them out and the second view shows them. **Opposite check.** A d20 game that hides a monster's hit points works the same way. The app reads the audience the ruleset declared, and holds no list of its own.

## 10. Settings and the key

Rests on: A-009, A-018, A-021, D-018.

**Settings** are one plain-text file in the user's own settings folder, written by Qt's Core module in the INI format (names and values under headings). The list of chronicles is in it. Illustrative only:

```ini
[programs]
engine=C:/Tools/engine/engine.exe

[display]
text_size=12

[chronicles]
size=1
1\title=Edinburgh, 2028
1\save=C:/Users/me/Documents/Chronicles/edinburgh
1\experience=C:/Tools/engine/examples/v5_starter
```

**The key.** The engine calls the model with an API key, a secret that spends its owner's money.

- The user types it once, in Settings, in a box that hides it. The app hands it to the credential store through QtKeychain and does not show it again; the user can replace it or remove it.
- When a session starts, the app reads the key and puts it in the environment of the program it starts, and of no other. If the store has no key, the app uses `ANTHROPIC_API_KEY` from its own environment. If neither has one, it asks before starting anything.
- The key is never written to a file, a log, the settings or an error message. QtKeychain's option to store a secret unencrypted when there is no store stays off. A computer with no store gets a plain message and the environment variable.
- A key that cannot be read is treated as missing, never as a failure, since an update to the library may change how keys are kept (A-018).
- Once the engine can check a key without spending tokens (N5), the app checks it as it is typed in. Until then a wrong key shows in the first turn.

In AP1 only the environment variable is used.

## 11. The workbench

Rests on: A-008, D-011, D-026, D-060. Built in AP5.

The Workbench opens an experience's folder and shows a file tree, a text editor, and a list of problems. Two buttons run `engine validate` and `engine test` on the folder. Both print one line per finding, starting with the file, line and column where there is one, so a click on a finding opens the file at that place. The app adds no rule of its own about what is right: the engine's validator is the only judge, the same one that agents use.

**Not settled:** what the editor is made from (A-023), and how the workbench behaves when an agent changes a file that is open, or when an edit would stop a save from loading (A-024). Both are settled at the start of AP5. Forms built from the ruleset's schema follow in AP7 (A-027).

**V5 check and opposite check.** The workbench edits TOML and Lua files and reads the validator's report. Neither depends on what the files say.

## 12. Look, language and access

Rests on: A-016, A-021.

- **Style.** Qt's own "Fusion" style on both platforms, coloured from the system's palette. The older Windows style that Qt otherwise uses always draws a light window ([Qt's account](https://www.qt.io/blog/dark-mode-on-windows-11-with-qt-6.5)), so it could not follow a dark setting.
- **Light and dark.** The app follows the system. It does so by using the palette's colours everywhere and never a fixed one, because Qt's direct question, "is the system dark?", came with 6.5 and the app must build with 6.4. AP1 finds out whether 6.4 on Ubuntu 24.04's desktop passes on a dark setting; if it does not, that comes back as a decision.
- **Text size** can be changed, and applies to the story, the sheet and the editor.
- **Keyboard and screen readers.** Every control can be reached and used from the keyboard, in a sensible order, and carries a name that a screen reader can speak. A track is read as words, such as "Hunger, 2 of 5", and no meaning is carried by colour alone.
- **English only.** Text on screen is still marked for translation in the usual Qt way, at no cost, so nothing has to be hunted for later.

## 13. Testing

Rests on: A-019, D-042.

No automated test uses the network, a key or a real credential store, so tests cost nothing and give the same result every time.

| What | How | Run by |
|---|---|---|
| The windowless part, with the engine | Starts `engine serve --scripted` on the examples' test cases, sends their lines, corrections and closings, and compares the state digest with the one `engine test` prints | CTest (the test runner the project already uses), both platforms |
| The windowless part, without the engine | Feeds in files of recorded messages and compares the state it builds: discards, rewrites, refusals, unknown fields and types, a line cut off part-way, an engine that stops | CTest, both platforms |
| The sheet's rules | A V5 description and a d20 description in, the expected lines out | CTest, both platforms |
| The screens | Qt's test module presses keys and buttons on Qt's "offscreen" display, which needs no screen: a scene is played, and each control has a name and can be reached by keyboard | CTest, both platforms |
| The key | A stand-in for the credential store. A test plays a session with a known false key, then searches every file and message the app wrote for it | CTest, both platforms |
| Independence | Section 4's test of what `app/` includes and links | CTest, both platforms |
| What only a person can judge | `app/APP_CHECK.md`, a short list of steps with what each should show: the real credential store, dark and light, a screen reader, how it looks | By hand, at the end of each stage |

For tests, the app takes the engine's path, an experience and a test case on its command line, and `--log <file>` records the messages sent and received, as the client and the relay do. It keeps no such log otherwise, since one holds the words of flags.

**Checked in advance.** On 2026-12-22 a throwaway program, not kept, was built on Ubuntu 24.04 with its packaged Qt 6.4.2 and QtKeychain 0.14.2. Linking Qt's Core module alone, it started `engine serve --scripted` on the sample's scripted scene, played it, and ended on the digest `engine test` prints (65e3fe4724867e24). A Widgets window did the same on the offscreen display. QtKeychain, on a machine with no credential store, returned an error and stored nothing. So AP1's approach works on Linux. Nothing has been tried on Windows.

## 14. What the app needs from the engine

Rests on: A-012 to A-015, D-113 (open).

None of these is in the engine today. Which of them stage 7 builds is an engine decision, D-113. AP1 needs none of them.

| | Need | First used by | Until it exists |
|---|---|---|---|
| N1, N2 | A command that reads a save for one viewer, story included, without playing it | AP3 | AP3 waits: the app does not read saves itself (A-013) |
| N3 | A description of the experience's values | AP2 | The sheet waits; the rest of AP2 does not |
| N4 | A fixed word for each reason a session cannot start | AP2 | The engine's sentence is shown, with no next step offered |
| N5 | A check of a key that spends no tokens | AP2 | A wrong key shows in the first turn |
| N6 | The host's channel in the relay | AP4 | AP4 waits |
| N7 | Tokens by kind | AP3 | Tokens only, no cost in money |
| N8 | A way to carry a save over to changed files | AP3 | The save cannot be continued, and the app says why |
| N9 | A refusal when a save is already open | AP1 | A save that another program also has open is not noticed |

When stage 7's design is approved, this section and section 5 are revised to match the messages it settles.

## Parts written at later stages

| Entry | Question | Settled at |
|---|---|---|
| A-028 | May an experience supply a layout for the sheet? | AP3 |
| A-030 | Does a new chronicle get its own copy of the experience? | AP3 |
| A-022 | How do guests outside the host's network join? | AP4 |
| A-023 | What does the workbench's editor use? | AP5 |
| A-024 | What happens when files change under the workbench, or an edit would strand a save? | AP5 |
| A-025 | How is the app packaged? | AP6 |
| A-026 | What is the app called? | AP6 |
| A-027 | How do the forms work? | AP7 |
