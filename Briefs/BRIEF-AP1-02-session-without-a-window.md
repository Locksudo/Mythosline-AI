Revision: 3

# BRIEF-AP1-02: A session without a window

## Goal

Build the part of the app that plays a session without a window: a library that starts the engine, turns its messages into the state of the session, sends the user's lines, tries a put-back turn again, and says how a run ended. A test plays the sample's scripted scene through it and ends on the digest that `mythosline test` prints.

## Where this brief sits

Phase 2 of app stage 1. It starts once AP1-01 is merged, and runs in parallel with AP1-03, which owns different files. AP1-04 draws what this part holds, and AP1-05 plays whole scenes through both.

## Background you need

This repository holds Mythosline-AI: a small, headless C++ engine for tabletop role-playing games run by an AI, with a text client and a relay for browsers. Stages one to seven of the engine's build are finished and merged on `main`. You are building the first stage of something new beside it: a **desktop app**, a window in which a person plays. The app is a separate part of the project, kept in `app/`, with its own design (`app/DESIGN.md`) and decision log (`app/DECISIONS.md`). You have not seen the design conversations; everything you need is in this brief. Terms:

- **Engine:** the C++ program `mythosline`. It holds everything that must be exact: game state, rules and dice, saving and loading, and the calls to the AI model. It draws nothing on screen ("headless").
- **Storyteller:** the AI model acting as game master. It narrates, and asks the engine to run the ruleset's **actions** (small scripts that roll dice and change values).
- **Experience:** one playable game: a directory of TOML data files (its ruleset, setting, scenes and characters) and Lua scripts. `experience.toml` at its top names it, its start scene and its player characters.
- **Session:** one sitting of play. An experience may give a session an opening turn and a closing turn. A session can span several runs of the engine on one save.
- **Save:** the directory in which the engine keeps a game in progress.
- **Front-end:** a program outside the engine that shows the game and passes on what the player types. The app is one; `mythosline-client` (`client/`) and `mythosline-relay` (`relay/`) are others.
- **Serve protocol:** the messages through which a front-end runs a session. The front-end starts `mythosline serve` as a **child process** (a program started and owned by another) and exchanges lines of JSON with it over the engine's standard input and output. `DESIGN.md` section 15 defines it.
- **Test case:** a TOML file in an experience holding fixed dice and **canned replies** in place of the model's. `mythosline test` plays it, and `mythosline serve --scripted <test case>` lets a front-end play it, with no network and no key.
- **State digest:** a short fingerprint of every value in the game. Two runs that end on the same digest ended in the same state.
- **Put back:** said of a turn that the model never answered: everything it did is undone, and it can be played again with the same dice.
- **Qt:** the C++ library the app's window is made with. Its **Core** module has processes, files and JSON and draws nothing; **Widgets** has windows, buttons and text views; **Test** is its test library. A **signal** is a Qt object's way of telling others that something happened.
- **V5:** Vampire: The Masquerade 5th Edition, the rules system the engine's design is proven against. Neither the engine nor the app contains any of its rules.

The rules every part of the app must respect (quoted from the approved design, `app/DESIGN.md` revision 5, section 1; R-numbers are the engine's fixed requirements, and A-numbers and D-numbers are entries in the app's and the engine's decision logs):

> | Requirement | In short | What it means for the app |
> |---|---|---|
> | R-1 Headless core | The engine does no rendering; front-ends attach through an API | The app is a front-end. It includes no engine header and links no engine library |
> | R-2 Model layer | A thin interface to the model, with one backend to start | The app never talks to a model. It only hands the engine the key |
> | R-3 Play | Solo, or a small group, with an AI Storyteller | The app plays solo (section 5) and hosts a group (section 6) |
> | R-4 Rules | The engine is system-agnostic | So is the app: it contains no word of any ruleset (section 8) |
> | R-5 Authoring | An experience is plain-text data and scripts | The workbench edits those files, and no other format (section 11) |
> | R-6 Multi-agent authoring | Several agents may build one experience at once | The workbench must live with files changing under it (A-024) |
> | R-7 Lightweight | Few dependencies and a small footprint | The engine never needs Qt, and its build never looks for it (section 3) |
>
> Three rules follow, and the rest of the document keeps to them:
>
> 1. **The engine decides, the app shows.** The app never works out a rule, a die or a change of state. Where it lacks something, the engine is asked to provide it (section 14).
> 2. **The engine decides who may see what.** The app shows what it is sent for a viewer, and never filters secrets itself (A-013, A-014).
> 3. **One way of talking.** Solo play and hosting use the same messages (A-012), so there is one piece of code for both.

### App stage 1 (`app/DESIGN.md`, section 2, quoted)

> **AP1: a solo session in a window**
>
> | Part | What it does | Section |
> |---|---|---|
> | Build | The option that turns the app on, Qt found and checked, the checks on GitHub | 3 |
> | Windowless part | Checks and starts the engine, reads and writes messages, keeps the state of the session | 4, 5 |
> | Play screen | The story as it streams, a line to type in, dice, notices and status lines, and trying again a turn that was put back | 5, 8 |
> | Start panel | Picks an experience folder and a save folder; finds the engine beside the app, or where its settings say | 5, 10 |
>
> **Done when**
>
> - the app plays the sample's scripted scene (`examples/v5_sample/scenes/tests/gate_guard.toml`) with no key, and ends on the state digest that `mythosline test` prints for that file, on both platforms;
> - the windowless part does the same with no window, as an automated test;
> - a turn and an opening that are put back in a scripted session are played again from the window, with the same dice;
> - the app starts and plays on Windows, built with MSYS2's Qt, with no console window appearing beside it;
> - the engine builds and passes its tests on a machine with no Qt;
> - the app's memory in use is measured on both platforms, and its target set from that (A-021, item 10).
>
> The key comes from the environment variable.

### Who owns what in this stage

| Brief | What it builds | Files it owns |
|---|---|---|
| AP1-01 | the build, the checks, and an empty window | `CMakeLists.txt` at the top (one addition), `app/CMakeLists.txt`, `app/cmake/**`, `app/tests/CMakeLists.txt`, `app/tests/build/**`, `.github/workflows/app.yml`; and the first version, empty or nearly so, of every other file listed below |
| AP1-02 | the session without a window | `app/core/table.*`, `app/core/session.*`, `app/tests/session/**`, `app/tests/data/**` |
| AP1-03 | the window, the start panel, the settings, and the checks made before a session starts | `app/core/programs.*`, `start.*`, `settings.*` and `launch.*`; `app/screens/main.cpp`, `main_window.*`, `start_panel.*` and `settings_panel.*`; `app/tests/window/**` |
| AP1-04 | the Play screen | `app/screens/play_screen.*`, `app/screens/story_view.*`, `app/tests/play/**` |
| AP1-05 | the proof of the stage, and the check by hand | `app/tests/acceptance/**`, `app/APP_CHECK.md`, one section of `README.md`; and, only where one of its tests shows a fault, any file above |

Each file belongs to one brief at a time, and you may create or change only the files your brief owns. You may read anything. `app/DESIGN.md`, `app/DECISIONS.md`, `DESIGN.md`, `DECISIONS.md` and `Briefs/` are changed by no brief, and nothing under `src/`, `include/`, `client/`, `relay/`, `examples/`, `tests/` or `third_party/` is changed in this stage. If a file you do not own stops you doing your brief correctly, stop and report exactly what needs to change and why, instead of working around it.

### Run order

| Phase | Briefs | Starts when |
|---|---|---|
| 1 | AP1-01 | the engine's stage seven is merged on `main`; alone |
| 2 | AP1-02 and AP1-03 | AP1-01 is merged; these two run in parallel, and touch no file in common |
| 3 | AP1-04 | both of those are merged |
| 4 | AP1-05 | AP1-04 is merged |

Each brief is one branch and one pull request; the project's owner merges it.

**If `main` differs from this brief.** This brief was written on 22 December 2026, from the engine's approved design for stage seven, and compared on 23 December with the engine as that stage built it. If `main` has changed since, what it does wins over what is quoted here, for a message's fields, a command's output or a file's name. Follow `main`, and say so in your report. If the difference would change what the user sees or what the design promises, stop and ask.

### Rules for all code

- C++20, no compiler extensions. Everything is in the namespace `app`. Types and enumerators are `CamelCase`, and functions and variables `snake_case`, as in the engine's code; private members end in an underscore. Lines are at most 100 columns, with four spaces of indent.
- Only features present in Qt 6.4, and only the modules Core, Gui, Widgets and Test. Qt's documentation marks what came later ("since 6.5"). `QStyleHints::colorScheme` is one such.
- Everything is built with `QT_NO_CAST_FROM_ASCII` and `QT_NO_KEYWORDS`, so a literal is written `u"text"_s` or `"text"_L1` (with `using namespace Qt::StringLiterals`), and signals are declared with `Q_SIGNALS` and sent with `Q_EMIT`.
- No thread, and no call that waits for another program or stops the main loop, outside a destructor.
- Nothing under `app/` includes an engine header, links an engine library, or copies the engine's code. The app names no value, action or word of any ruleset.
- Text for the user is written in British English and marked for translation: `tr()` in a class, `QCoreApplication::translate("app", …)` in a plain function. Whatever comes from the engine is shown as plain text, never as HTML or other markup: never pass it to a function that guesses, such as `QLabel::setText` on a label left at its default format or `QTextEdit::append`.
- Colours come from the palette (`QPalette`), never from a fixed value.
- Never write the value of `ANTHROPIC_API_KEY` anywhere: not on screen, not in a file, a log or a message.
- Compile cleanly with `-Wall -Wextra` on GCC.
- No library but Qt.

### Building and testing

On **Linux** (Ubuntu 24.04 and Debian 12 package names, or later; Ubuntu 22.04's own Qt is too old):

```
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev qt6-base-dev
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
```

On **Windows**, in the "MSYS2 UCRT64" shell (not the plain MSYS shell):

```
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl-winssl mingw-w64-ucrt-x86_64-qt6-base
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
```

`curl-winssl` takes the place of MSYS2's `curl` package, and the two cannot be installed together: say yes when `pacman` asks whether to remove the other.

`-L app` runs the app's tests alone; without it, the engine's run too. A passing run prints a line that starts `100% tests passed`. `build-app` keeps this build apart from the engine's own in `build`.

Tests of screens run on Qt's "offscreen" display, which draws into memory and needs no monitor. They wait for a condition with `QTRY_COMPARE` or `QSignalSpy::wait`, never for a fixed time.

GitHub runs the checks on your pull request, on Linux and on Windows. The app's two jobs and the engine's own must all pass. Say in the pull request what you ran yourself, and on which platform.

The repository is public. Put nothing private in a commit, a pull request or a picture: no one's email address or full name, no path from a person's own computer, and nothing from a person's own save.

Make slow work finish sooner by building with as many jobs as the machine has cores and running tests with `ctest -j`, but run every check this brief names.

No test may reach the network, need a key, open a real window on a person's screen, or write outside the build directory. Nothing you do in this brief calls the Anthropic API or spends anything.

## The design you are building

### The two parts (`app/DESIGN.md`, section 4, quoted)

> The app is two parts, so that most of it can be tested without a window.
>
> ```
> app/
>   CMakeLists.txt
>   core/        the windowless part: a library that links Qt's Core module and nothing else
>   screens/     the screens and main(): links core/, Qt's Widgets module and QtKeychain
>   tests/       tests of both
>   DECISIONS.md, DESIGN.md
> ```
>
> **The windowless part** (`core/`) starts the engine or the relay, turns lines of JSON into the state of the session, sends the user's lines, and keeps the settings and the list of chronicles. It cannot open a window, because it does not link the modules that could; the build enforces the split.
>
> **The screens** (`screens/`) draw what the windowless part holds, and pass on what the user does. They hold no state of the game of their own. A rule for the coding agents who build them: if a test needs a window to check a thing, first ask whether that thing belongs in `core/`.
>
> The join between them is one object for a session (illustrative only; the names are settled in AP1's briefs):
>
> ```cpp
> // app/core/session.hpp
> class Session : public QObject {
>     Q_OBJECT
> public:
>     void start(const SessionOptions& options);  // the engine, the experience, and a save or a test case
>     void say(const QString& line);              // sends `turn`
>     void retry();                               // sends `retry`: plays a put-back turn again
>     void correct(int turn, const QString& note);
>     void close();                               // sends `close`: plays the closing turn
>     void leave();                               // closes the engine's input: the session stays open
>     const Table& table() const;                 // everything the screens draw
> signals:
>     void changed(Change what);
>     void ended(const Ending& how);
> };
> ```
>
> **No threads.** Qt reports the engine's output as events in the program's one main loop, so a slow turn never freezes the window and no lock is needed.
>
> **Independence.** A test like the client's and the relay's fails if anything under `app/` includes an engine header, links an engine library or reaches outside `app/`.

The names in that quotation were illustrative. The ones to use are under "Interfaces you must honour".

### A solo session (`app/DESIGN.md`, section 5, quoted)

> **Starting.** The app runs `mythosline serve <experience> --save <folder>` as a child process (a program it starts and owns), with its input and output connected to the app. Each run of the engine is one session of the app's, and the app runs one at a time. For tests it can start the engine with `--scripted <test case>` in place of a save.
>
> **One player character.** Solo play is for an experience with one player character. Before it starts a session the app asks `mythosline describe <experience>`, which names the player characters and makes no save and no model call. For one with more, the app says that it is played by hosting (section 6), and until AP4 it says that the app cannot play it yet.
>
> **The states of a session.** The screens draw from these, and enable only what each allows:
>
> | State | It begins when | The user can |
> |---|---|---|
> | Not running | the app opens, or a session has ended | start one |
> | Starting | the engine is started | cancel |
> | Waiting for a line | `ready` says that no opening follows, or `turn_end` arrives | send a line, correct a turn, close, leave |
> | Playing | a line, a correction, a close or a retry is sent, or `ready` says that an opening follows | read, and look at other places |
> | A turn waits | `turn_end` says that the turn was put back, or `ready` says that one is waiting | try it again, send a new line instead, close, leave |
> | Finishing | the user leaves, or a closing turn has ended | wait, or stop at once |
> | Ended | the engine exits | read what is on screen, start again |
>
> **What the app does with each message.** The engine's section 15 defines them; this is the app's side. A field or a message type the app does not know is ignored, as that section requires.
>
> | Message | What the app does | From |
> |---|---|---|
> | `ready` | Shows the experience's name, the status lines and the tokens used; `opening` and `waiting` choose the next state | AP1 |
> | `state` | Replaces everything held about the game's values | AP1 |
> | `opening`, `turn_start`, `closing` | Begins an entry in the story, with its number and, for `turn_start`, the line and who said it. After a retry it takes the place of the entry that was put back | AP1 |
> | `text` | Adds the piece to its reply in the current entry | AP1 |
> | `discard` | Removes that reply's text, and nothing else | AP1 |
> | `action` | Adds a line of dice to the entry (section 8) | AP1 |
> | `whisper` | Adds the text to the entry, marked as private | AP1 |
> | `change` | Updates one value | AP1 |
> | `notice` | Shows the text; acts on `kind` where the app knows it | AP1 |
> | `summarising` | Shows that a longer pause is expected | AP1 |
> | `turn_end` | Replaces the streamed text with the whole narration; updates status, tokens and digest; `put_back` marks the entry as not played | AP1 |
> | `error`, `bad_message` | Shows the text beside the line it refuses, and gives the line back to edit | AP1 |
> | `error`, `failed` | Shows the text, and acts on `reason` (below) | AP1 |
> | `correction` | Marks the turn as corrected, with the note | AP2 |
> | `turn_replaced` | Folds the old version of the turn away behind its note, and begins the new one | AP2 |
> | `turn_end`'s `flags`, and `flag` | Marks the turn; the words are behind the spoiler warning (section 9) | AP2 |
> | `turn_end`'s `usage` | Adds up the tokens by role, model and kind | AP3 |
>
> **A turn the model never answered** (D-110, A-021). When a call to the model fails, the engine puts the turn back: the state and the dice are as they were before it. The app marks the entry as not played, with the engine's reason, and offers *Try again*, which sends `retry` and plays the same turn with the same dice.
>
> - The user may type a new line, or close the session, instead. The engine then drops the waiting turn for good, so the app says so before either is sent.
> - If what waits is the session's opening, nothing else can be played before it, so the app offers only to try again or to leave. If it is the closing, *Close* tries it again too.
> - The turn waits in the save as well, so the offer is still there when the save is next opened.
> - While a turn waits, the app does not offer to correct an earlier one. Trying again comes first.
>
> **Closing and leaving are different.** *Close* sends `close`: the engine plays the closing turn, makes the session's record, and exits. *Leave* closes the engine's input: no closing turn is played, and the session is still open when the save is next started. The screen names both plainly, since a session that is never closed never gets a record.
>
> **Leaving during a turn.** The engine cannot cancel a turn; it finishes the one it is playing and saves it. So when the user leaves, or shuts the window, during a turn, the app closes the engine's input, says that it is finishing the turn, and waits; the live test's turns took 24 to 45 seconds. *Stop at once* ends the engine there and then, after a warning: the save still opens, but keeps whatever that turn had already changed, with no narration for it.
>
> **The token ceiling** counts one session, and starts afresh at each opening (D-112). When `budget.spent` is true, the app stops offering to send a line, says why, and offers two ways on: close the session, whose closing turn may pass the ceiling, or carry on with a higher one (A-021). It carries on by leaving, then starting the engine on the same save with a larger `--session-tokens`, which continues the open session.
>
> **When a session cannot start.** The engine sends an `error` with a fixed word, its `reason`, in place of `ready`. The app shows the engine's sentence, and offers the step that fits:
>
> | Reason | What the app offers |
> |---|---|
> | `experience`, `test_case` | The list of problems the engine printed, with file and line |
> | `experience_changed`, `save_older` | To carry the save over (section 7). Until AP3 it says which command does that |
> | `save_newer` | Nothing but the advice that a newer engine is needed |
> | `save_open` | To try again, once the other program has been closed |
> | `save_unreadable` | To choose another save |
> | `no_key` | To open the settings, where the key goes (section 10). In AP1, the name of the environment variable |
> | `other`, or a word the app does not know | The engine's sentence alone |
>
> If the engine stops unexpectedly during play, the app says so, keeps the story on screen, and offers to open the save again.

### What the engine sends and accepts (the engine's `DESIGN.md` revision 35, section 15, quoted)

> **Transport.** The front-end starts the engine as a **child process** (a program started and owned by another program) and talks to it through the engine's **standard input and standard output**, the two streams of bytes every process has for reading and writing, here connected to the front-end by pipes. Each message is one line of **JSON** (a plain-text format for structured data, the one the saves use): one JSON object, then a line feed. This arrangement is often called **JSON lines** (D-013).
>
> - Messages are UTF-8. The engine ends every line with a line feed alone, on both platforms (on Windows it writes its standard output in binary mode, so that no carriage return is added), and it accepts a carriage return before the line feed in what it reads.
> - Every message is an object with a `type` field. A front-end must ignore fields it does not know, so that fields can be added later without breaking it, and from protocol 2 it must also ignore message types it does not know.
> - The engine writes and flushes each message as soon as it happens, so text appears as the model produces it.
> - Standard output carries messages and nothing else. Standard error carries text for people only; a front-end may show it or discard it. It holds the problems that stop a session from starting, and two things written when a session that started ends: the `Model use:` line that `play` also prints, giving the model calls and tokens of a session that ran against the Anthropic backend and made a call, and then the `--stats` figures, if asked for (section 13, D-047).
> - The engine handles one message at a time, on one thread. A line sent while a turn is being played waits in the pipe until the turn ends, so lines from several players are played one at a time in the order they arrive (D-015). A turn cannot be cancelled.
> - The messages do not depend on the transport, so the relay (section 19), which speaks HTTP to players, carries the same messages unchanged.
>
> **One session per process.** `mythosline serve <experience>` (section 13) starts one session, chosen on the command line exactly as for `play`: a new session, or the session saved in `--save <directory>`, continued. One front-end drives it. In group play that one front-end carries every player's lines to the engine and hands each player the messages addressed to them (D-044): the text client does so for players at one terminal (D-051), and from stage five the relay does for players on other machines (section 19). The engine cannot tell who typed a line, so it trusts the front-end to name the right player (section 16). The session ends when the front-end closes the engine's standard input: the engine plays any turns already sent, sends no more messages, and exits with code 0. A failure that stops the session ends it with code 1. A front-end that stops reading, or goes away, does not stop the turns it has already sent: the engine plays and saves them to their end, a message it cannot write is not a failure, and against the Anthropic backend those turns still make their model calls (D-047).
>
> **Messages from the front-end.** There is one, from stage six three, and from stage seven four.
>
> | Type | Fields | Meaning |
> |---|---|---|
> | `turn` | `player`, `text` | The line `text` from the player named by `player`, the ID of their player character; the engine plays one turn with it. `player` may be left out when the experience has one player character |
> | `correct` | `player`, `turn`, `note` | From stage six: the player named by `player` corrects turn number `turn`, for the reason `note` (section 16, D-084). `player` may be left out as for `turn` |
> | `close` | none | From stage six: close the session, with its closing turn when the experience has one (section 16, D-083) |
> | `retry` | none | From stage seven: play again the turn that was put back (section 16, D-110) |
>
> A line that is not a JSON object, has no `type` the engine knows, or is a `turn` whose `text` is missing, not a string, or empty once spaces are trimmed, or whose `player` is missing where it is needed, not a string, or not one of the experience's player characters, is answered with an `error` of kind `bad_message`, and the session carries on. So is a `correct` whose `player` is wrong in the same ways, whose `turn` is not the number of a turn already played, or whose `note` is missing, not a string, or empty once spaces are trimmed. A front-end decides who may send `close`; the engine cannot tell. From stage seven a `retry` is refused in the same way when no turn is waiting to be played again, and so is every other message while a session's opening is waiting, since nothing can be played before it.
>
> **Every line gets one answer** (stated from stage five, D-065; the engine has behaved so since stage four). The engine reads the front-end's lines in order, and answers each line it reads, before it reads the next, with exactly one of two things: one `error` of kind `bad_message`, or one `turn_start`, sent to every player (one copy each, one after another), which begins the turn that plays the line. From stage six the second is one of four messages, each sent to every player: `turn_start` for a `turn`; `correction` or `turn_replaced` for a `correct`, as it is recorded or begins a rewrite; and `closing` for a `close`. From stage seven a `retry` is answered by the message that begins the turn it plays again: `turn_start`, `opening` or `closing`. The only exceptions are a failure that ends the session, and the end of a session after its closing, after which nothing more is answered. So a front-end that keeps the lines it sent in order knows which line each `bad_message` refuses, although the `error` names no player; the relay relies on this to return each refusal to the player whose line it was (section 19). A session's opening turn (section 16) answers no line: it is played after `ready` and `state` and before any line is read, and begins with `opening`. So the `opening` that follows `ready`, which `ready` announces, answers no line, and any later one answers a `retry`.
>
> **Messages from the engine.** Each message but `error` also has `viewer`, as above.
>
> | Type | When | Fields |
> |---|---|---|
> | `ready` | once, when the session is ready to play | `protocol` (the version of this message set, 2 from stage four, 3 from stage six), `experience` (its name), `scene` (the current scene's ID), `continued` (true when a save was continued), `players` (the IDs of the player characters, in the experience's order), `budget`, `digest`; from stage six also `turn` (the number of the latest turn played, 0 if none) and `status`; from stage seven also `opening` (true when the session's opening turn follows, before any line is read) and `waiting` (the turn that was put back and not yet played again, or `null`; it is `null` when that turn is the opening, since `opening` says so) |
> | `state` | once, straight after `ready`; from stage six also after every rewrite, and from stage seven after a turn that is put back | `entities`: every value the viewer may see, by entity ID and value name |
> | `opening` | from stage six, when a session's opening turn begins: once, unless it is put back and played again | `turn` |
> | `turn_start` | once, when a turn begins | `player` (the player whose line it is), `text` (the line, as played); from stage six `turn` |
> | `correction` | from stage six, when a correction is recorded without a rewrite | `turn`, `by` (the player who made it), `note` |
> | `turn_replaced` | from stage six, when a rewrite of the latest turn begins | `turn`, `by`, `note`, `player`, `text` (whose line the turn played, and the line) |
> | `closing` | from stage six, when the session closes: once, unless its closing turn is put back and played again | `turn` (the closing turn's number, or `null` when the experience has no closing turn) |
> | `summarising` | before a turn's summary call | `turns`: how many turns are being folded into the summary |
> | `text` | as each piece of narration arrives | `reply` (which model call of the turn, counting from 1), `text` |
> | `discard` | when a reply whose text was sent is dropped | `reply` |
> | `action` | when a call to an action is applied, if the viewer may see it | `name`, `args`, `result`, `rolls` |
> | `whisper` | when the Storyteller whispers to the viewer | `text` |
> | `change` | after each operation applied to the store, if the viewer may see the value | `entity`, `value`, `to` (the value's contents after the operation) |
> | `notice` | when the engine has something to tell the players | `kind`, `text` |
> | `turn_end` | once, when the turn is over | `narration`, `budget`, `digest`; from stage six `turn` and `status`; from stage seven also `put_back` (true when the turn was put back), `usage` (the tokens the turn used, by kind) and `flags` (how many `flag` messages follow) |
> | `flag` | from stage six, after a turn's narration, when the narration check flags a word | `turn`, `kind` (`possible_leak` or `unrecorded`), `words` |
> | `error` | when a line from the front-end is refused, or the session fails | `kind` (`bad_message` or `failed`), `text`; from stage seven also `reason`, when the session cannot start |
>
> The `budget` object, in `ready` and `turn_end`, has three fields: `used`, the tokens the session has used, every call counted, summary calls included, across resumes (section 14); `ceiling`, the ceiling on tokens per session in force, or `null` if there is none; and `spent`, true once `used` has reached the ceiling. From stage seven `used` counts what the ceiling counts, one session of an experience that has sessions, and a fourth field, `total`, gives the whole save's tokens (section 14, D-112). `digest` is the **state digest** that `mythosline test` prints for a test case: a short fingerprint of every value in the store, so that two runs can be compared in one line. `protocol` goes up when a change could break a front-end: it was 1 in stage three, it is 2 from stage four, which addresses every message, names the player of every turn and filters the state feed, and it is 3 from stage six, which adds the messages above and can send `state` more than once.
>
> **Turn numbers, from stage six.** Every turn has a number, counting from 1 across the whole save: the turns that play players' lines, and the opening and closing turns. `opening`, `turn_start`, `turn_replaced`, `closing` and `turn_end` carry it, and `ready` carries the latest, so that a front-end can name a turn in a `correct`. From stage seven a turn that is put back gives its number up, and the next turn played takes it, whether it is the same turn again or another (section 16).
>
> **How a turn reads on the wire.**
>
> - The engine begins each turn with `turn_start`, sends the turn's messages in the order things happen, and ends the turn with exactly one `turn_end`. In group play each is sent to every player who may see it, as above. A `turn` sent before the turn ends waits until it has ended.
> - If the turn begins by folding old turns into the summary (section 14), `summarising` comes straight after `turn_start`, before the pause while the summary call runs. If that call fails, a `notice` of kind `summary_failed` follows. The summary's own text is never sent.
> - Narration arrives in `text` messages. Each model call that plays the turn is a numbered reply, and its pieces, joined in order, are that reply's text (section 11).
> - `turn_end`'s `narration` is the whole narration of the turn, exactly as it is saved and as `play` shows it: the text of every reply kept, with a blank line between replies. From stage six it is the narrator's reply. A front-end that showed the pieces as they arrived can replace them with it. From stage seven narration is stated to be plain text: a front-end shows it as it is, and reads no formatting marks in it. The narrator is told to write none, and the engine takes none out if some slip through (D-123, item 4).
> - When a reply is refused, or the model fails part-way through it, the reply is dropped (section 11). If any of its text was sent, a `discard` names the reply, and the front-end removes that reply's text. A discard withdraws text only. Actions applied and values changed earlier in the turn stand, and a front-end must not undo them (D-029).
> - Each applied call to an action gives one `action` message: `name` is the action's ID, `args` the arguments as the model gave them, `result` exactly what the action's script returned, and `rolls` every roll the call made, each with its number of sides, its tag and its dice, in the order rolled. One `change` follows for each operation the call applied, in order, each sent to the players who may see its value. A direct write by the Storyteller (section 10), made through the built-in `engine.set_value` tool, is not an action, and shows only as a `change`. A call the engine rejects sends nothing: the model is told why and may try again, and the players see nothing of it.
> - A whisper (section 17) is sent as one `whisper` message, its whole text at once, to the one player it names, when the call that makes it is handled: after the text of the reply that made it, as an `action` is. A rejected whisper sends nothing.
> - When the session's ceiling stops a call, a `notice` of kind `budget_spent` is sent and `turn_end` reports `"spent": true`. A front-end should send no more turns until the session is continued with a higher ceiling, which means ending it and starting `mythosline serve` again on its save with a larger `--session-tokens`. A turn sent anyway is played as in stage two: the player's line is recorded and no model call is made. From stage six the same holds for an opening or closing turn: its action still runs, since it needs no model, and the turn is recorded with no narration. From stage seven that is no longer so for either: the count starts at nothing with the opening, and the closing turn may pass the ceiling (section 14, D-112).
> - From stage six, narration comes from the narrator's call alone (section 10): `text` messages carry the narrator's reply, numbered as the turn's model calls are, after the thinker's calls. The thinker's own text is never sent. `action`, `change` and `whisper` messages arrive while the thinker plays, before the first piece of narration.
> - From stage six, an opening turn begins with `opening` and a closing turn with `closing`, in place of `turn_start`; each is then read like any other turn, ending with `turn_end`. After a closing turn's `turn_end`, or straight after `closing` for an experience with no closing turn, the engine ends the session as when its input closes. From stage seven, a closing turn that is put back ends nothing: the session is still open, and the engine goes on reading lines.
> - From stage six, a correction that rewrites the latest turn begins with `turn_replaced`, in place of `turn_start`, then sends the replayed turn's messages as for any turn, ending with `turn_end`, whose `narration` replaces the replaced turn's, and then a fresh `state` for each player (D-090). How a front-end shows the replaced narration, struck through or removed, is its own affair. A rewrite that cannot finish sends a `discard` for any narration it had sent, a `notice` of kind `rewrite_failed`, a `turn_end` holding the original narration, and a fresh `state`, which then shows the original turn's state.
> - From stage seven, a turn that is put back (section 16, D-110) sends a `discard` for any narration it had sent, the `notice` of kind `model_unreachable` that says why, a `turn_end` with `"put_back": true` and an empty `narration`, whose `digest` and `status` are those of the state before the turn, and then a fresh `state` for each player. The front-end then offers to play it again, with `retry`, or lets the player send something else.
> - From stage six, after a turn's `turn_end` the engine checks its narration (section 17), and sends one `flag` for each kind of word it found, if any. From stage seven it checks before it sends `turn_end`, whose `flags` says how many follow, so that a front-end need not wait to see whether one comes. Nothing is held back for it: the narration has already been sent.
>
> **Notice kinds.** A front-end decides what to do by `kind`; the `text` is for showing and may be reworded. Kinds may be added later, and a front-end shows the text of a kind it does not know.
>
> | Kind | Sent when | Text today |
> |---|---|---|
> | `refused` | the model refused; its reply is dropped | The Storyteller could not continue this turn. |
> | `cut_short` | a reply hit the length limit; its text is kept | The Storyteller's reply was cut short. |
> | `model_unreachable` | a model call failed | The Storyteller could not be reached: (the reason) |
> | `too_many_rejected` | more of the model's calls were rejected than the retry limit allows | Too many of the Storyteller's requests were refused; the turn has ended. |
> | `too_many_calls` | the turn reached its limit of model calls | The Storyteller made too many requests in one turn; the turn has ended. |
> | `summary_failed` | the summary call failed, was refused or gave no text | The story so far could not be summarised; earlier turns are sent in full this turn. |
> | `budget_spent` | the session's ceiling stopped a call | The session's model budget is spent: the Storyteller cannot be called again until the budget is raised. |
> | `no_brief` | from stage six: the thinker handed over no brief, even when asked again; the turn ends without narration | The Storyteller could not finish this turn. |
> | `rewrite_failed` | from stage six: a rewrite of the latest turn could not finish; the original turn stands, and the correction is recorded | The turn could not be replayed; it stands as it was, and the correction is recorded. |
>
> **Errors.** An `error` of kind `bad_message` refuses one line, and the session carries on. An `error` of kind `failed` means the session cannot go on, because the save could not be written or a test case's dice list ran out; the engine then exits with code 1. If the session cannot start at all (the experience has problems, the save cannot be read, the API key is missing, or the test case given to `--scripted` has problems), the engine writes the problems to standard error, sends one `error` of kind `failed`, and exits with code 1 without sending `ready`. A mistake on the command line is reported on standard error with exit code 2, as for the other subcommands, and no message is sent.
>
> **Why a session cannot start, from stage seven** (D-113). An `error` of kind `failed` sent in place of `ready` carries a `reason`, one fixed word for a front-end to act on, beside its `text` for people. `chronicle` gives the same reasons in the same way, but for `save_open`, `no_key` and `test_case`, which it can never meet.
>
> | Reason | Given when | What helps |
> |---|---|---|
> | `experience` | the experience has problems, or is not there | the problems, on standard error |
> | `experience_changed` | the experience's files have changed since the save was made | `carry` (section 9) |
> | `save_older` | the save is in an older format | `carry` |
> | `save_newer` | the save is in a newer format than the engine knows | a newer version of the engine |
> | `save_open` | another program has the save open | ending that program |
> | `save_unreadable` | the save is damaged, or is not a save | another copy of it |
> | `no_key` | no API key is set | setting one |
> | `test_case` | the test case given to `--scripted` is not there, has problems or cannot be served | the problems, on standard error |
> | `other` | anything else | the text |
>
> Reasons may be added later, and a front-end treats one it does not know as `other`. A key that the provider refuses does not stop a session from starting, because `serve` does not ask; `check-key` does (section 13).

An example from the same section: a turn that the model never answered, and its retry. "…" marks what is left out, → what the front-end sends, and ← what the engine sends.

> From stage seven, a turn that the model never answered, and its `retry`, read like this (illustrative only: the check was made before the thinker's second call failed, and it is made again with the same dice):
>
> ```
> → {"type":"turn","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"turn_start","viewer":"character.player","turn":1,"player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"action","viewer":"character.player","name":"action.check",…,"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
> ← {"type":"notice","viewer":"character.player","kind":"model_unreachable","text":"The Storyteller could not be reached: timed out"}
> ← {"type":"turn_end","viewer":"character.player","turn":1,"narration":"","budget":{"used":9120,"ceiling":2000000,"spent":false,"total":9120},"digest":"…","put_back":true,"usage":[{"role":"thinker","model":"claude-opus-5-6","calls":1,"fresh":2210,"cached":0,"written":6480,"output":430}],"flags":0,"status":[…]}
> ← {"type":"state","viewer":"character.player","entities":{…}}
> → {"type":"retry"}
> ← {"type":"turn_start","viewer":"character.player","turn":1,"player":"character.player","text":"I show Marcus the Prince's seal on my letter and ask him, politely, to let me through."}
> ← {"type":"action","viewer":"character.player","name":"action.check",…,"rolls":[{"sides":10,"tag":"normal","dice":[7,2,9]},{"sides":10,"tag":"hunger","dice":[6,4]}]}
> ← …
> ```

### Turns that are put back (the engine's `DESIGN.md`, section 16, quoted)

> **A turn the model never answered, from stage seven** (D-110). When a call to the model fails, because the provider cannot be reached, says it is failing, or breaks off part-way (section 11), the turn has no narration to end with. Before stage seven such a turn stood: its line was recorded and its number used up, nothing said why, and an opening that failed was never played. From stage seven it is **put back**, on these terms:
>
> - **What is undone.** The store, the dice, the scene, the summary and the window return to where they were before the turn, and its number is free again. Any narration already sent is withdrawn. The turn's lines stay in the log, marked as put back and with the reason, and the tokens it used still count (section 14). A roll or a whisper that a player has already read cannot be unread, but the fresh `state` each front-end is sent shows none of its effects (section 15).
> - **Playing it again.** The turn then waits, in the save too, so that a later run can still play it. `retry`, which a player types as `/retry` in `play` and in the text client, plays it from the start: the same line from the same player, or the same opening or closing, with the same state and the same dice in the same order. So nobody can fish for a better roll, and a roll already seen is usually seen again. Any player may ask for it.
> - **Playing something else.** One turn waits at a time. Any line played instead lets it go for good, with only the log to show it, and draws the dice it would have drawn. At an open table that includes a line which another player had already sent; the first player then types theirs again. While a turn waits, the turn before it is the latest again, and can be corrected and rewritten as usual.
> - **An opening** that is put back leaves its session unopened, and nothing else can be played until it has been. If the run ends first, the next run plays the opening when it starts, as for any session that has none yet.
> - **A closing** that is put back leaves its session open. `close` and `retry` both play it again. A host who stops instead leaves the session open for the next run, as at any other time.
> - **What is not put back.** A reply that is refused or cut short, a brief that is never handed over, a limit of calls or rejections, and a spent ceiling end a turn as they did before, and what the turn had done stands (D-029). A failed summary call does not end a turn (section 14). A rewrite whose call fails leaves the original turn in place, as before. And a turn cut off because the engine itself was stopped keeps what it had already done, with no narration.

### Scripted sessions (the engine's `DESIGN.md`, sections 12 and 13, quoted)

> **Test cases from stage seven** (D-110). A canned reply may be a failure: `{ fail = "timed out" }`, in `model`, `narrator` or `summary`, makes that call fail with that reason, as an unreachable provider would. A turn may be `retry = true`, which plays the turn that was put back again (section 16) with the canned replies given beside it. The dice of a put-back turn are drawn again, so a list of dice is rewound, as a rewrite rewinds it.
>
> ```toml
> # a turn the model never answered, then the same turn played again (illustrative only)
> [[turn]]
> player = "I show Marcus the Prince's seal and ask to be let through."
> model = [
>   { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
>   { fail = "timed out" },
> ]
>
> [[turn]]
> retry = true
> model = [
>   { call = "action.check", args = { character = "character.player", pool = ["attribute.charisma", "skill.persuasion"], difficulty = 2 } },
>   { call = "engine.narrate", args = { beat = "Marcus studies the seal and steps aside." } },
> ]
> narrator = "Marcus turns the letter over, studies the seal, and steps aside."
> ```
>
> **Scripted serving.** `mythosline serve <experience> --scripted <test case>` reads the test case as `mythosline test` does, reporting its problems the same way, and takes from it the start scene, the seed or the dice list, the two budget numbers and every canned reply, summary replies included. The replies are queued in file order and handed to the model calls as the session makes them, whatever the player types; the player's lines come from the front-end. A front-end that sends the test case's own player lines therefore plays the same session that `mythosline test` plays, and ends on the same state digest, which shows that the API path and the in-process path agree. It is a test tool, not a way to play:
>
> - the test case's checks (`[expect]`, `results`, `notices`, `folded`, `context_at_most`) are not applied; `mythosline test` applies them;
> - a test case that continues from its save part way through (`resume`) is refused, because serving it would need the front-end to stop and restart the engine at that turn;
> - `--save`, `--seed`, `--model`, `--context-tokens` and `--session-tokens` are refused alongside `--scripted`, since the test case decides each of them, and from stage six so are `--effort` and `--reply-tokens`;
> - from stage six each role's canned replies are queued separately, in file order: the thinker's from `model`, the narrator's from `narrator`, and the summary's from `summary` (section 12);
> - once the queued replies run out, each further model call fails as an unreachable model does (notice kind `model_unreachable`, section 15), so that from stage seven the turn is put back (section 16), and once an explicit dice list runs out, the session ends with an error.

### Testing (`app/DESIGN.md`, section 13, quoted)

> No automated test uses the network, a key or a real credential store, so tests cost nothing and give the same result every time.
>
> | What | How | Run by |
> |---|---|---|
> | The windowless part, with the engine | Starts `mythosline serve --scripted` on the examples' test cases, sends their lines, corrections, retries and closings, and compares the state digest with the one `mythosline test` prints | CTest (the test runner the project already uses), both platforms |
> | The windowless part, without the engine | Feeds in files of recorded messages and compares the state it builds: discards, rewrites, turns put back, refusals, each reason a session cannot start, unknown fields and types, a line cut off part-way, an engine that stops | CTest, both platforms |
> | The sheet's rules | What `mythosline describe` prints for a V5 example and for the d20 fixture in, the expected lines out | CTest, both platforms |
> | The screens | Qt's test module presses keys and buttons on Qt's "offscreen" display, which needs no screen: a scene is played, and each control has a name and can be reached by keyboard | CTest, both platforms |
> | The key | A stand-in for the credential store. A test plays a session with a known false key, then searches every file and message the app wrote for it | CTest, both platforms |
> | Independence | Section 4's test of what `app/` includes and links | CTest, both platforms |
> | What only a person can judge | `app/APP_CHECK.md`, a short list of steps with what each should show: the real credential store, dark and light, a screen reader, how it looks | By hand, at the end of each stage |
>
> For tests, the app takes the engine's path, an experience and a test case on its command line, and `--log <file>` records the messages sent and received, as the client and the relay do. It keeps no such log otherwise, since one holds the words of flags.

### Choices already made for this brief

These are decided, and approved with the brief. Do not reopen them; if one turns out to be impossible, stop and report.

1. **The program that is run** is `serve <experience>`, then `--scripted <test case>` if one is given and `--save <directory>` if not, then `--session-tokens <number>` if one is given. Nothing else. It inherits the app's environment as it is, which is how the key reaches the engine in this stage.
2. **Lines.** Bytes from the engine are kept until a line feed arrives, and each whole line is read once. What is left without a line feed when the engine ends is dropped. A line that is not a JSON object is ignored. A message is written as one line of compact JSON and a line feed, in UTF-8.
3. **The log** (`SessionOptions::log`) holds each line sent after `> ` and each line received after `< `, as `mythosline-client --log` writes them. `start` empties the file first, and `reopen` adds to it.
4. **A turn's entry.** `opening`, `turn_start` and `closing` add an entry to the story, with one exception: when the last entry was put back, and is of the same kind, from the same player and with the same line, the new one takes its place. Sending anything else instead leaves the put-back entry in the story, marked as not played.
5. **Narration.** Pieces of `text` gather in one item for each `reply`. `discard` removes that item. `turn_end` removes every narration item of the entry and, if `narration` is not empty, puts one whole item where the first of them stood, or at the end if there was none. A `closing` with no turn of its own is played as soon as it arrives.
6. **What a put-back turn leaves on screen.** Its dice and whispers stay in its entry, since the player has already read them, and so does the notice that says why. The values come from the fresh `state` that follows.
7. **A game continued with a turn waiting.** `ready` then says so in `waiting`. If the story's last entry is not already a put-back one, one is added from what `waiting` holds, so that the screen has something to try again. `waiting` is `null`, or `{"kind":"turn","player":"character.ash","text":"I wait by the door."}`, or `{"kind":"closing"}` (BRIEF-S7-10, choice 3). It never names an opening, since the engine plays that straight after `ready`, and it does not say why the turn was put back, so the entry has no notice. The turn goes on waiting after a correction of the turn before it, which this stage never sends.
8. **One message at a time.** After sending, the state is `Playing` until the turn ends or the line is refused, and `allowed()` permits nothing but leaving. So a `bad_message` always answers the last thing sent: the state goes back to what it was before, and `refused` is sent.
9. **`allowed()`**: `say` in `WaitingForLine`, and in `TurnWaits` unless the last entry is an opening, and never once the budget is spent; `retry` in `TurnWaits`; `close` where `say` is allowed, and also when the budget is spent, but never while an opening waits, when the engine refuses it; `leave` in every state but `NotRunning`, `Finishing` and `Ended`.
10. **Leaving while the engine is still starting** ends it at once. Letting it go on would play the session's opening, which calls the model and costs money, for a user who has already turned away.
11. **`reopen`** keeps the story and empties the rest of the table. A save is needed, so it does nothing for a scripted session.
12. **How a run ended.** Told in this order: `Stopped` if `stop` ended it; `NotStarted` or `Failed` if an `error` of kind `failed` came before or after `ready`; `NotStarted`, with the system's reason, if the program could not be run; `Closed` if it exited with code 0 after a closing that was played, one with no turn of its own included; `Left` if it exited with code 0 after `leave`; and otherwise `Died`. An entry still `Playing` becomes `CutOff`. `problems` is all that the engine wrote on standard error, unchanged. When a session cannot start, its last line there is the same sentence as `text`.
13. **Fields the app has no use for yet** (`usage`, `flags`, `scene`, `viewer`) and the messages `correction`, `turn_replaced` and `flag` are ignored. Later stages use them.

## What is there now

- `app/core/table.cpp` and `app/core/session.cpp` are empty shells made by AP1-01, and their headers are the ones below. `app/CMakeLists.txt` already builds them.
- `app_add_test` (`app/cmake/app_test.cmake`) makes a test program, links Qt's test module, and sets `APP_ENGINE`, `APP_EXAMPLES`, `APP_TEST_DATA` and `APP_TEST_WORK` in its environment. Read it first.
- `client/protocol.cpp` and `client/main.cpp` do a like job for the text client. Read them for how the messages behave, and copy nothing: they use another JSON library, and block while they wait.
- `client/tests/fake_engine.cpp` is a stand-in engine that plays its part from a script. Yours is a file of the app's own.
- On 22 December 2026 a throwaway version of this part, with nearly these interfaces, played `gate_guard.toml` on Ubuntu 24.04 with Qt 6.4.2 and ended on the digest `65e3fe4724867e24`, the one the engine's test printed that day. A stand-in engine showed it a put-back opening, a refusal, a line that arrived in two pieces, a program that was not there and a stop at once. On 23 December it played the fixture's four cases on the engine as stage seven built it, and ended on their digests, below. It was not kept.

## Interfaces you must honour

AP1-01 made these files. You own them: you may add private members, and may add to a public interface at its end if you must, saying so in your report. AP1-03 and AP1-04 build against what is here.

`app/core/table.hpp`:

```cpp
// What a session looks like now, built from the engine's messages alone (app/DESIGN.md, section 5).
// Plain data and plain functions: no process, no window.
#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <optional>

namespace app {

// The states of section 5's table, in its order.
enum class State { NotRunning, Starting, WaitingForLine, Playing, TurnWaits, Finishing, Ended };

struct Roll {
    qint64 sides = 0;
    QString tag;          // may be empty
    QList<qint64> dice;   // in the order rolled
};

// One thing in an entry of the story, in the order it arrived.
struct Item {
    enum class Kind { Narration, Action, Whisper, Notice };
    Kind kind = Kind::Narration;
    QString text;         // narration, whisper and notice: the words, as plain text
    qint64 reply = 0;     // narration still streaming: the reply it belongs to; 0 once it is whole
    QString name;         // action: its ID; notice: its kind
    QJsonObject args;     // action
    QJsonValue result;    // action: whatever the ruleset's script returned
    QList<Roll> rolls;    // action
};

// One turn of the story: the session's opening, a player's turn, or its closing.
struct Entry {
    enum class Kind { Opening, Turn, Closing };
    enum class Status {
        Playing,
        Played,
        PutBack,          // the model never answered: nothing the turn did counts
        CutOff,           // the engine ended before the turn did
    };
    Kind kind = Kind::Turn;
    Status status = Status::Playing;
    std::optional<qint64> turn;   // its number; none for a closing with no turn of its own
    QString player;               // a turn: the ID of the character whose line it is
    QString line;                 // a turn: the line
    QList<Item> items;
};

struct StatusLine {
    QString label;
    QString text;
};

struct Budget {
    qint64 used = 0;                // tokens this session has used
    std::optional<qint64> ceiling;  // none: no ceiling
    bool spent = false;
    std::optional<qint64> total;    // the whole save's tokens
};

struct Table {
    State state = State::NotRunning;
    QString experience;                  // its name
    QStringList players;                 // the player characters' IDs
    bool continued = false;              // the save already held a game when this run began
    QList<Entry> story;
    QMap<QString, QJsonObject> values;   // by entity ID, then by value name
    QList<StatusLine> status;
    Budget budget;
    QString digest;
    bool summarising = false;            // a longer pause than usual is expected
};

// What a message changed, so that a screen draws no more than it must.
struct Change {
    qsizetype story_from = -1;  // the first entry that changed or is gone; -1: none
    bool values = false;
    bool rest = false;          // the state, the status lines, the budget, `summarising`…
};

// What the user may do now. The one place that decides it: Session refuses what this refuses, and
// the screens enable what this allows.
struct Allowed {
    bool say = false;
    bool retry = false;
    bool close = false;
    bool leave = false;
};
Allowed allowed(const Table& table);

// Brings `table` up to date with one message from the engine. A type or a field it does not know is
// ignored. An `error` is not for the table: Session handles it.
Change apply(Table& table, const QJsonObject& message);

}  // namespace app
```

`app/core/session.hpp`:

```cpp
// One run of the engine, and the session it plays (app/DESIGN.md, sections 4 and 5). It starts
// `mythosline serve` as a child process, sends the user's lines, and keeps a Table up to date.
// It uses no thread: everything arrives as events in the program's main loop.
#pragma once
#include <QObject>
#include <QString>
#include <memory>
#include <optional>

#include "core/table.hpp"

namespace app {

struct SessionOptions {
    QString engine;      // the path of the program mythosline
    QString experience;  // the experience's directory
    QString save;        // the save's directory; empty when `scripted` is given
    QString scripted;    // a test case of the experience, for tests; empty in play
    std::optional<qint64> session_tokens;  // --session-tokens; none leaves the experience's own
    QString log;         // a file for every message sent and received; empty: none is kept
};

// How a run ended.
struct Ending {
    enum class How {
        Left,         // the user left: the session is still open in the save
        Closed,       // the closing turn was played
        NotStarted,   // the engine could not be run, or sent an `error` in place of `ready`
        Failed,       // the engine sent an `error` of kind `failed` after `ready`
        Stopped,      // the user stopped it at once
        Died,         // the engine ended without saying why
    };
    How how = How::Left;
    QString reason;    // NotStarted: the engine's fixed word, or empty
    QString text;      // NotStarted and Failed: the engine's sentence, or the system's
    QString problems;  // what the engine wrote on standard error
};

class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject* parent = nullptr);
    ~Session() override;  // ends the engine at once if it still runs

    // Starts a run with an empty table. Does nothing while a run goes on.
    void start(const SessionOptions& options);
    // Starts the engine again on the same options, keeping the story on screen, with a new token
    // ceiling if one is given. If the engine still runs and waits for a line, it is left first,
    // and no `ended` is sent for that. For a session with a save only.
    void reopen(std::optional<qint64> session_tokens = std::nullopt);

    // Each sends one message, and returns false, sending nothing, when allowed() refuses it.
    bool say(const QString& line);  // also false when the line is empty or only spaces
    bool retry();
    bool close();

    // Closes the engine's input: it finishes the turn it is playing, saves, and ends.
    // While the engine is still starting this is stop().
    void leave();
    // Ends the engine there and then.
    void stop();

    const Table& table() const;
    const SessionOptions& options() const;

Q_SIGNALS:
    void changed(const app::Change& what);
    // The engine refused the last thing sent. `line` is what `say` was given, empty for the others.
    void refused(const QString& text, const QString& line);
    // The run is over, and table().state is State::Ended. Never sent from inside a call to this
    // class: always later, from the main loop.
    void ended(const app::Ending& how);

private:
    struct Run;
    std::unique_ptr<Run> run_;
};

}  // namespace app
```

## What to build

1. **`app/core/table.cpp`**: `allowed` and `apply`. No process and no file: a table and a message in, a changed table out.
2. **`app/core/session.cpp`**: `Session`, with `QProcess`. Read standard output and standard error as they arrive; keep standard error for `Ending::problems`. Close the engine's input with `closeWriteChannel`, which first sends what is waiting to be sent. If the engine cannot be run, `ended` still comes later, from the main loop. Destroying a `Session` whose engine still runs ends the engine and waits for it to be gone.
3. **`app/tests/session/fake_engine.cpp`**, the target `app_fake_engine`: a stand-in for `mythosline serve` that reads a script. It writes given lines, whole or in pieces; checks each line it receives and its own arguments; writes to standard error; waits for ever; closes its output; and exits with a given code. A check that fails makes it say what it expected on standard error and exit with code 3. It uses no Qt. AP1-04 uses it too, so describe the script's form in a comment at its top.
4. **`app/tests/data/lamplighter/`**: a small experience of the app's own, below. It is a made-up system with six- and twenty-sided dice, so that nothing the app does can lean on one ruleset, and its opening rolls a die, which no example's first opening does.
5. **The tests.**

**The fixture.** Copy these files as they are. On 23 December 2026 `mythosline test` passed the four cases on `main`, with the digests `13e7f68639123d14` (`night.toml`), `26e2ad215bc1efaa` (`put_back_turn.toml`), `e04a014477677a2b` (`put_back_opening.toml`) and `89eb2a2e24ec6a18` (`put_back_closing.toml`). `serve --scripted` takes the path of a test case as the app's own working directory sees it, not as the experience does, so give it a full path.

`experience.toml`:

```toml
# A small game for the app's tests, in a made-up system with six- and twenty-sided dice, so that
# nothing the app does can lean on one ruleset. Its opening rolls a die, so that a test can put an
# opening back and see the same die fall again.
name = "The Lamplighter"
start = "scene.tower"
players = ["character.keeper"]
storyteller = "You are the game master of a short story about a lighthouse keeper."

[session]
opening = "action.dusk"
closing = "action.dawn"
record = "log_page"

[[status]]
label = "Oil"
of = "player"
value = "oil"

[[status]]
label = "Lamp lit"
of = "scene.tower"
value = "lit"

[budget]
session_tokens = 50000

[owners]
"experience.toml" = "app"
rules = "app"
scenes = "app"
characters = "app"
```

`rules/schema/character.toml`:

```toml
[values]
name = { kind = "text" }
oil = { kind = "integer", min = 0, max = 6, default = 3 }
fear = { kind = "integer", min = 0, max = 10, default = 0, audience = "storyteller" }
```

`rules/schema/scene.toml`:

```toml
[values]
title = { kind = "text" }
lit = { kind = "boolean", default = false }
```

`rules/schema/log_page.toml`:

```toml
# The record of a session. The Storyteller makes one in each closing turn.
creatable = true
index = "text"
audience = "storyteller"

[values]
text = { kind = "text", max_length = 200 }
```

`characters/keeper.toml`:

```toml
name = "The keeper"
```

`scenes/tower.toml`:

```toml
title = "The lamp room"
```

`rules/actions/dusk.toml`:

```toml
description = "Dusk falls: roll a six-sided die for the oil the keeper has carried up."
script = "dusk.lua"
```

`rules/actions/dusk.lua`:

```lua
-- One six-sided die: the oil in the lamp tonight.
function run()
  local oil = engine.roll(1, 6, "oil")[1]
  engine.set("character.keeper", "oil", oil)
  return { oil = oil }
end
```

`rules/actions/climb.toml`:

```toml
description = "Climb the stair in the dark: roll a d20 and compare it with the difficulty."
script = "climb.lua"

[params]
difficulty = { kind = "integer", min = 1, max = 30 }
```

`rules/actions/climb.lua`:

```lua
-- One twenty-sided die against a difficulty. A success lights the lamp.
function run(difficulty)
  local rolled = engine.roll(1, 20, "climb")[1]
  local passed = rolled >= difficulty
  if passed then
    engine.set("scene.tower", "lit", true)
  end
  return { passed = passed, rolled = rolled }
end
```

`rules/actions/dawn.toml`:

```toml
description = "Dawn: the lamp goes out."
script = "dawn.lua"
```

`rules/actions/dawn.lua`:

```lua
function run()
  engine.set("scene.tower", "lit", false)
  return {}
end
```

`scenes/tests/night.toml`:

```toml
# An opening, two turns and a closing, with nothing put back. The dice: 4 for the oil, 17 for the climb.
dice = [4, 17]

[opening]
model = [
  { call = "engine.narrate", args = { beat = "Dusk. The keeper carries the oil up." } },
]
narrator = "Dusk comes in grey. You carry the oil up the stair."

[[turn]]
player = "I climb to the lamp in the dark."
model = [
  { call = "action.climb", args = { difficulty = 12 } },
  { call = "engine.narrate", args = { beat = "The keeper reaches the lamp and lights it." } },
]
narrator = "You find each step by hand.\n\nThe wick takes, and the light goes out over the water."

[[turn]]
close = true
model = [
  { call = "engine.create", args = { kind = "log_page", name = "night_1", values = { text = "The keeper lit the lamp in the dark." } } },
  { call = "engine.narrate", args = { beat = "Dawn. The lamp goes out." } },
]
narrator = "Morning. You put out the lamp."
```

`scenes/tests/put_back_turn.toml`:

```toml
# The model fails in the middle of a turn, after the climb is rolled. The turn is put back, and
# played again with the same die. Then the narrator fails in the next turn, and that is played
# again too.
dice = [4, 17, 3]

[opening]
model = [
  { call = "engine.narrate", args = { beat = "Dusk. The keeper carries the oil up." } },
]
narrator = "Dusk comes in grey. You carry the oil up the stair."

[[turn]]
player = "I climb to the lamp in the dark."
model = [
  { call = "action.climb", args = { difficulty = 12 } },
  { fail = "timed out" },
]

[[turn]]
retry = true
model = [
  { call = "action.climb", args = { difficulty = 12 } },
  { call = "engine.narrate", args = { beat = "The keeper reaches the lamp and lights it." } },
]
narrator = "You find each step by hand, and the light goes out over the water."

[[turn]]
player = "I go down again."
model = [
  { call = "action.climb", args = { difficulty = 10 } },
  { call = "engine.narrate", args = { beat = "The keeper stumbles." } },
]
narrator = { fail = "the connection was closed" }

[[turn]]
retry = true
model = [
  { call = "action.climb", args = { difficulty = 10 } },
  { call = "engine.narrate", args = { beat = "The keeper stumbles." } },
]
narrator = "Your foot misses the last step."
```

`scenes/tests/put_back_opening.toml`:

```toml
# The model fails in the opening, after dusk has rolled the oil. Nothing else can be played until
# the opening has been: it is tried again, with the same die.
dice = [4]

[opening]
model = [
  { fail = "timed out" },
]

[[turn]]
retry = true
model = [
  { call = "engine.narrate", args = { beat = "Dusk. The keeper carries the oil up." } },
]
narrator = "Dusk comes in grey. You carry the oil up the stair."
```

`scenes/tests/put_back_closing.toml`:

```toml
# The model fails in the closing. The session stays open, and the closing is tried again.
dice = [4]

[opening]
model = [
  { call = "engine.narrate", args = { beat = "Dusk. The keeper carries the oil up." } },
]
narrator = "Dusk comes in grey. You carry the oil up the stair."

[[turn]]
close = true
model = [
  { fail = "timed out" },
]

[[turn]]
retry = true
model = [
  { call = "engine.create", args = { kind = "log_page", name = "night_1", values = { text = "A quiet night." } } },
  { call = "engine.narrate", args = { beat = "Dawn. The lamp goes out." } },
]
narrator = "Morning. You put out the lamp."
```

## Tests

Three test programs, each with one function for each row. All carry the label `app`.

**`app_table`**: `apply` and `allowed` alone, on messages written in the test.

- `ready` with and without `opening`, and with a turn in `waiting`; `state` replaces every value; `change` sets one, for an entity not seen before too.
- Pieces of narration gather; `discard` removes its own reply and no other; `turn_end` puts the whole narration in the place of the pieces, and puts it in when no piece came.
- An action with two rolls, one with none, and one whose result is an empty list; a whisper; a notice of a kind the app does not know.
- A put-back turn, opening and closing: the entry, the state, and what `allowed` permits. A retry takes the entry's place; another line does not.
- `spent` stops `say` and not `close`. A number above 2^53 keeps every digit.
- An unknown type, an unknown field, and a known type with fields missing or of the wrong kind change nothing they should not, and never crash.
- `Change` names the first entry touched, and says which other parts changed.

**`app_session`**: `Session` against `app_fake_engine`.

- The arguments the engine is given: with a save, with a test case, and with a token ceiling.
- A line that arrives in pieces, and several lines in one piece. A long line of a megabyte.
- A refusal gives the line back, and the state goes back to what it was, from `WaitingForLine` and from `TurnWaits`.
- Each way a run can end, with its reason, its text and its problems: every reason in section 15's table, and a word the app does not know. An engine that ends in the middle of a line, and in the middle of a turn: the entry is `CutOff`, and the table keeps the story.
- `leave` while waiting for a line, and during a turn: the turn's end still arrives. `leave` while starting. `stop` during a turn, with a stand-in that would otherwise never end.
- `reopen` with a higher ceiling, from a session that still runs: one `ended` fewer, the story kept, the new argument given. `reopen` after the engine died.
- A program that is not there: `ended` arrives, and not from inside `start`.
- The log holds what was sent and received. A second run with `reopen` adds to it.
- With `ANTHROPIC_API_KEY` set to a known false key, the key is in nothing the app wrote or reported, the log and `Ending` included.

**`app_session_engine`**: `Session` against `mythosline` itself, with no key set but where the last test says so. For each test case below, the test sends what the case's turns say, reads the digest that `mythosline test <experience>` prints for that file (the line `PASS <file> (state <digest>)`), and compares it with the table's digest at the end.

- `examples/v5_sample`, `scenes/tests/gate_guard.toml`: the design's proof for this part.
- `examples/v5_starter`, `scenes/tests/served.toml`: an opening, players' turns, entities made in play, and a closing.
- The fixture's four cases. In the three `put_back_*.toml`, each put-back entry shows the same dice as the one that takes its place, and the values on the table between the two are those from before the turn.
- An experience with a mistake in it ends with the reason `experience` and the problem's file and line in `problems`. (Copy the fixture into `APP_TEST_WORK` and break the copy.)
- A save already open in another program ends with the reason `save_open`. Set `ANTHROPIC_API_KEY` to a known false key for this test alone, start `examples/v5_sample` on a new save, and once it waits for a line start a second session on the same save. It reaches no network: that game has no opening, so nothing calls the model. Skip the test (`QSKIP`) when the engine was built without its Anthropic backend: the reason is then `other`, and the text says so.

## Files you may create or change

`app/core/table.*`, `app/core/session.*`, `app/tests/session/**` and `app/tests/data/**`.

## Commands that prove the work is done

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
./build-app/mythosline test app/tests/data/lamplighter
ctest --test-dir build-app --output-on-failure -L app
```

The build gives no warning. The second command prints `PASS` for the fixture's four cases. `ctest` prints a line that starts `100% tests passed`, with `app_table`, `app_session` and `app_session_engine` among the tests.

Run `ctest --test-dir build-app -R app_session --repeat until-fail:20` once, and see it pass: tests that start programs must not depend on how fast the machine is.

## Out of scope

- Any window, and anything a user reads beyond the engine's own sentences: AP1-03 and AP1-04.
- Checking the engine's version or the experience before a start: AP1-03.
- Correcting a turn, narration flags, tokens by kind, the sheet, the relay's messages, and storing a key: later stages.
- Any change to the engine. If one of its messages is wrong or missing, report it.

## What to report back

1. The files made, and anything you added to the two headers.
2. The output of each command above, and which platform you ran it on.
3. Every place where the engine's messages differ from what is quoted here, and every change you made to the fixture.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
