Revision: 3

# BRIEF-AP1-04: The Play screen

## Goal

Build the Play screen: the story as it streams, the dice, the notices, the status lines and the tokens, a box to type a line in, and what the user can do when a turn was not played, a session is ending, or the token ceiling is reached. It draws what `Session` holds and passes on what the user does, and decides nothing about the game.

## Where this brief sits

Phase 3 of app stage 1, alone. AP1-02 (the session) and AP1-03 (the window), which it rests on, are merged. AP1-05 then plays whole scenes through the finished window.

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

**If `main` differs from this brief.** This brief was written on 22 December 2026, from the engine's approved design for stage seven, and compared on 23 December with the engine as that stage built it and with what AP1-01, AP1-02 and AP1-03 left on `main`. If `main` has changed since, what it does wins over what is quoted here, for a message's fields, a command's output or a file's name. Follow `main`, and say so in your report. If the difference would change what the user sees or what the design promises, stop and ask.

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

### The Play screen (`app/DESIGN.md`, section 8, quoted)

> ```
> ┌────────────┬──────────────────────────────┬────────────────────┐
> │ Play       │ The story, as it arrives     │ Sheet              │
> │ Chronicle  │                              │   Hunger   ●●○○○   │
> │ Workbench  │ [check: 7 2 9, hunger 6 4]   │   Resolve  ●●○○○   │
> │            │                              │ Night 3, 01:30     │
> │ Settings   │ What do you do?      [Send]  │ [Correct] [Close]  │
> └────────────┴──────────────────────────────┴────────────────────┘
> ```
>
> **The story** is one long page that follows the newest text unless the user has scrolled up. Narration is plain text by the engine's own rule (D-123), and the app puts everything the engine sends on screen as plain text, never as HTML or any other markup. It was written by a model or comes from a stranger's experience, and Qt's text views would otherwise act on markup in it.
>
> **Dice.** Each `action` the viewer may see is one line: the action's name, then each roll's tag and dice in the order rolled, as the text client shows them. A click opens the arguments and the result the ruleset's script returned, as names and values.
>
> **Status lines** are shown as the engine sends them, a label and a text each. The app never builds one itself.

The sheet, *Correct* and *Close* come with the app's second stage. So in this stage the right-hand side holds the status lines, the tokens and *Leave*.

### The states of a session, and what can happen in one (`app/DESIGN.md`, section 5, quoted)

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
> If the engine stops unexpectedly during play, the app says so, keeps the story on screen, and offers to open the save again.

### Notices (the engine's `DESIGN.md` revision 35, section 15, quoted)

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

### What the user may see (`app/DESIGN.md`, section 9, quoted)

> **The player's view** is what the app shows unless asked: what the player of the user's own character may see. During play it is simply what arrives, since the engine filters every message for its viewer. In the Chronicle it is what `mythosline chronicle` gives for that viewer.
>
> **Flags.** A **flag** is the engine's warning that a narration may have given away a secret or stated something not on record. Its words may be the secret itself, so the Play screen says only that a turn was flagged, which `turn_end` tells it by a count. Opening the flag passes through the warning. The relay takes the count off what guests receive, so only the host learns of a flag.

### Look, language and access (`app/DESIGN.md`, section 12, quoted)

> - **Style.** Qt's own "Fusion" style on both platforms, coloured from the system's palette. The older Windows style that Qt otherwise uses always draws a light window ([Qt's account](https://www.qt.io/blog/dark-mode-on-windows-11-with-qt-6.5)), so it could not follow a dark setting.
> - **Light and dark.** The app follows the system. It does so by using the palette's colours everywhere and never a fixed one, because Qt's direct question, "is the system dark?", came with 6.5 and the app must build with 6.4. AP1 finds out whether 6.4 on Ubuntu 24.04's desktop passes on a dark setting; if it does not, that comes back as a decision.
> - **Text size** can be changed, and applies to the story, the sheet and the editor.
> - **Keyboard and screen readers.** Every control can be reached and used from the keyboard, in a sensible order, and carries a name that a screen reader can speak. A track is read as words, such as "Hunger, 2 of 5", and no meaning is carried by colour alone.
> - **English only.** Text on screen is still marked for translation in the usual Qt way, at no cost, so nothing has to be hunted for later.

### Choices already made for this brief

These are decided, and approved with the brief. Do not reopen them; if one turns out to be impossible, stop and report.

1. **The story is a `QTextBrowser`,** in a class of its own, `StoryView`. Text goes in through `QTextCursor::insertText` with a character format, which takes it as plain text. No function that reads HTML or Markdown is used, links are never opened, and `loadResource` returns nothing, so that no file or address can be loaded.
2. **What is drawn again.** The view keeps where each entry begins in the document. For a change it removes the text from `Change::story_from` on and writes it again, so a selection in earlier entries is kept. A trial on 22 December 2026 did this for a story of 200 turns of about 2,800 characters each: a new piece of narration took 8 milliseconds, drawing included, and the program held 33 MB.
3. **Following the newest text.** If the view stood at its end before a change, it stands at its end after it. If the user has scrolled up, it stays where it is.
4. **An entry** is drawn in the order of its items, with a blank line after it:

   ```
   You: I show Marcus the Prince's seal on my letter and ask him, politely, to let me through.
   [action.check: normal 7 2 9; hunger 6 4]
   Marcus turns the letter over, studies the seal, and steps aside. "Go on in. Mind the stairs."
   ```

   The player's line, notices, whispers and marks are in the palette's quieter colour, and each also says in words what it is, so that nothing rests on colour: "You: ", "Whispered to you: ", and a notice in square brackets. An opening or a closing has no line of its own. A put-back entry ends with "[Not played: nothing in this turn counts.]", and one that was cut off with "[The engine stopped before this turn was finished.]".
5. **Dice** are written as the text client writes them: the action's name, then each roll's tag and dice, in square brackets. The line is a link that a click, or Tab and Enter, opens and closes. Open, it is followed by the arguments and the result, one to a line, as names and values:

   ```
   [action.check: normal 7 2 9; hunger 6 4]
       Asked with: difficulty 2
       Asked with: pool attribute.charisma, skill.persuasion
       Result: passed yes
       Result: successes 3
   ```

   A list's items are separated by commas, true and false are `yes` and `no`, and anything nested deeper is written as JSON.
6. **What the session is doing** is said in one place, `message`, above the line box, with the buttons that fit beside it:

   | When | Message | Buttons |
   |---|---|---|
   | starting | Starting the game. | `stop` ("Cancel") |
   | playing | The Storyteller is thinking. (Empty once narration has begun to arrive.) | |
   | playing, `summarising` | The Storyteller is summing up earlier turns first, so this turn takes longer. | |
   | a turn waits | (the notice that says why, if there is one) This turn was not played, and nothing in it counts. Try it again with the same dice, or send a new line, which drops this turn for good. | `retry` |
   | an opening waits | (the notice) The session's opening was not played. Nothing else can be played before it. | `retry` |
   | a closing waits | (the notice) The session's closing was not played, and the session is still open. Try it again, or send a new line, which drops the closing. | `retry` |
   | the ceiling is reached, also when a turn or an opening waits | This session has reached its limit of (n) tokens. | `carry_on` |
   | finishing, while a turn is still being played | Finishing the turn before leaving, which can take a minute. You can stop at once instead: the save still opens, but keeps whatever this turn has already changed, with no story for it. | `stop` ("Stop at once") |
   | finishing, with no turn being played | (Empty: the engine ends in a moment.) | |
   | a line was refused | The engine did not take that line: (its sentence) | |

   A turn or a closing that was put back in an earlier run has no notice, since the engine keeps the reason in the save. The message then begins with its second sentence.

   A turn that is put back still counts the tokens it used, so it can wait and the ceiling be reached at the same time. `retry` is not shown then, although `allowed()` permits it: the engine would end the turn at once, with no narration, and the turn would no longer wait. After `carry_on` it waits as before and can be tried again, or, if it is the opening, is played by itself. A closing may pass the ceiling, so one that waits keeps its own row and its `retry`.

7. **The line box** takes several lines of text and wraps. Enter sends, and Shift and Enter begins a new line. The user can type in it from the moment a run starts until it ends, also while a turn is played, but not while an opening waits; `send` is on when `allowed().say` is true and there is something to send. A line that was sent is cleared from the box; one that is refused comes back, above anything typed since.
8. **Sending while a turn waits.** *Send* then reads "Send, and drop the waiting turn", and Enter does not send: it moves to that button, so that a second, deliberate press is needed. Enter then presses the button (outside a dialog box Qt does that only for a button with `setAutoDefault(true)`), but a key that is held down repeats by itself, and a repeat (`QKeyEvent::isAutoRepeat`) is not a second press. This is the warning the design asks for, with no window in the way.
9. **The ceiling.** `carry_on` reads "Carry on, up to (m) tokens", where m is twice the present ceiling, and calls `Session::reopen(m)`. For a scripted session, which has no save, the button is not shown. Closing the session instead is the design's other way on, and arrives with *Close* in the app's second stage.
10. **When the run is over** the story stays, the line box is off, `message` says how it ended, and `back_to_start` shows. `open_again`, which calls `Session::reopen()`, shows too for `Failed`, `Stopped` and `Died`, and for `NotStarted` when the story is not empty, if there is a save.

    | How it ended | Message |
    |---|---|
    | `Left` | You have left. The session is still open, and carries on when you next start this save. |
    | `Closed` | The session is closed. |
    | `Stopped` | The engine was stopped. |
    | `Failed` | The engine could not go on: (its sentence) |
    | `Died` | The engine stopped unexpectedly. (What it wrote on standard error, if anything.) |
    | `NotStarted` | (Its sentence.) (`advice()`, if any.) (The problems the engine printed, if any, without a last line that repeats its sentence: AP1-03, choice 5.) |

11. **The status lines** are shown as the engine sends them, one to a line, label then text. **The tokens** read "Tokens this session: 41,250 of 2,000,000", or without the second number when there is no ceiling, and below it "Whole save: (n)" when the engine gives a total. Numbers have commas between thousands, whatever the computer's own language.
12. ***Leave*** calls `Session::leave()`. Its tooltip says that the session stays open and that no closing turn is played.
13. **Where the keyboard is.** `MainWindow` gives the Play screen the keyboard when a session starts, and the Play screen passes it to the line box (`setFocusProxy`). When a turn ends and the line box had the keyboard when the line was sent, it has it again. Tab goes from the story to the line box, *Send*, the message's buttons, then the right-hand side.
14. **The digest is not shown.** It is for tests, which read it from the session's table or the log.
15. **A game that is continued** shows no earlier story yet, since reading it back comes in the app's third stage. While `continued` is true, a line above the story says so: "The story so far is in the save. This version of the app shows it from here on." After a `reopen` the story is already there, so the line is not shown. `Session` has no signal that tells the two apart: what does is whether the story was empty when the run began (`State::Starting`). By the time `ready` has been read it may hold a waiting turn.

## What is there now

- `app/screens/play_screen.cpp` and `story_view.*` are empty shells made by AP1-01. `MainWindow` already holds a `PlayScreen` and shows it once a session starts, applies the size of text, and handles `back_to_start`. It calls no function of yours but the constructor and `setFocus`.
- When a run ends as `NotStarted` or `Stopped` with nothing in the story, `MainWindow` goes back to the start panel and says why there. Your slots have run before it does.
- The window can be made as small as 700 by 450. The start panel and Settings are in areas that scroll when their text is too large for that, and the Play screen is not. Every control must stay in reach at that size, also with text at 24 points, so let the right-hand side scroll if it has to.
- The bar's buttons answer to Alt+P and Alt+S (*Play* and *Settings*). Choose other letters for yours.
- `Session`, `Table`, `allowed` and `apply` are built and tested (AP1-02). Four things about them that a screen meets:
  - `start` sends a `Change` whose `story_from` is 0 while the story is empty, when an earlier story has just been cleared.
  - From `reopen` until `ready`, the table holds the story and nothing else: no status lines, and a budget of nothing. Do not show that as "0 tokens".
  - `State::Finishing` also covers the moment after *Leave* when no turn was being played, the one after a closing, and the one after `stop()`. The story's last entry is still `Playing` only when a turn is.
  - After a refusal, `changed` comes first, with the state as it was before, and then `refused`.
- An action whose script returns nothing arrives with an empty list as its result, as the fixture's `action.dawn` does.
- `app_fake_engine` (`app/tests/session/fake_engine.cpp`) plays the engine's part from a script. The comment at its top says how, `app/tests/session/CMakeLists.txt` shows how a test is given it, and `app/tests/session/watch.hpp` waits for a state or for the end of a run.
- `app/cmake/app_test.cmake` says how a test is added, and `app/cmake/independent.cmake` what the test `app_independent` refuses: above all a variable in a line that links something, and a name that begins with `engine_` in a `CMakeLists.txt`.
- What the builders of AP1-02 and AP1-03 met in their tests. The message of `QVERIFY2` is worked out also when it passes, so never wait inside it. Qt 6.4's `moc` can lose a class after some raw strings. A button's letter presses it after about a tenth of a second, so wait with `QTRY_COMPARE`. A box speaks as it loses the keyboard only if it had it, so give it the keyboard before typing.
- `app/tests/data/lamplighter/` is a small experience for tests, with scripted cases in which a turn, an opening and a closing are put back.
- `client/protocol.cpp` holds the text client's form of a dice line (`action_line`). Write your own.
- On 22 December 2026 a throwaway `StoryView` of this shape was tried on Ubuntu 24.04 with Qt 6.4.2: text such as `<b>hello</b> & <img src=x>` stayed as it was written, Tab and Enter opened a dice line, and the view followed the newest text only when it stood at its end. It was not kept.

## Interfaces you must honour

`app/screens/play_screen.hpp` is yours: you may add private members, and may add to its public interface at the end if you must. `story_view.hpp` is yours alone.

```cpp
// The Play screen (app/DESIGN.md, section 8). It draws what the session holds and passes on what
// the user does; it keeps nothing about the game itself.
#pragma once
#include <QWidget>

#include "core/session.hpp"

namespace app {

class PlayScreen : public QWidget {
    Q_OBJECT
public:
    explicit PlayScreen(Session& session, QWidget* parent = nullptr);

Q_SIGNALS:
    void back_to_start();  // the run is over, and the user wants the start panel

private:
    Session& session_;
};

}  // namespace app
```

The other two belong to AP1-02 and are finished. You use them and do not change them.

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

From `app/core/start.hpp` (AP1-03) you use `QString advice(const QString& reason, const SessionOptions& options)`.

**Names of controls.** Tests find a control by its `objectName`, and a screen reader speaks its accessible name. Both are fixed here, so that briefs built apart can test each other.

| `objectName` | What it is | Accessible name | Brief |
|---|---|---|---|
| `place_play`, `place_settings` | the bar's two buttons | Play; Settings | 03 |
| `start_experience`, `start_experience_browse` | the game folder's box and its button | Game folder; Choose the game folder | 03 |
| `start_save`, `start_save_browse` | the save folder's box and its button | Save folder; Choose the save folder | 03 |
| `start_note` | what starting there will do | none: it is a label | 03 |
| `start_begin` | the button that starts | Start | 03 |
| `start_message`, `start_problems` | why it did not start; the problems the engine printed | none; Problems | 03 |
| `settings_engine`, `settings_engine_browse` | the engine's path and its button | Engine; Choose the engine | 03 |
| `settings_engine_note` | what was found there | none | 03 |
| `settings_text_size` | the size of text | Text size | 03 |
| `story` | the story | Story | 04 |
| `line`, `send` | the box to type in, and its button | Your line; Send | 04 |
| `message` | what the session is doing, or what went wrong | none | 04 |
| `retry`, `carry_on`, `stop`, `open_again`, `back_to_start` | the buttons beside the message | their own text | 04 |
| `status`, `tokens`, `leave` | the status lines; the tokens used; the button that leaves | Status; Tokens; Leave | 04 |

## What to build

1. **`app/screens/story_view.*`**: a view that is given the story and the first entry that changed, and draws it as choices 1 to 5 say. It knows nothing of `Session`. When the palette or the font changes it draws everything again.
2. **`app/screens/play_screen.*`**: the layout, the message, the line box, the status lines and the tokens, as choices 6 to 14 say. It asks `allowed()` what to enable, and never works that out for itself. It redraws only what `Change` names.
3. The tests.

## Tests

Two test programs on the offscreen display, both with the label `app`.

**`app_story`**: `StoryView` with entries made in the test.

- Each kind of item, and an entry in each status, read back with `toPlainText`.
- Text full of HTML and Markdown, in every place that text can come from (narration, whisper, notice, player's line, action's name, tag, argument and result), is on screen letter for letter, and `loadResource` is never asked to load anything.
- A dice line opens and closes, by mouse and by keyboard, and stays open when the entry is drawn again.
- A change to the last entry leaves a selection in an earlier one as it was. The view follows, and stays, as choice 3 says.
- Drawing everything again gives the same text as drawing it piece by piece.
- A story of 200 turns, each about as long as a page, takes a new piece of narration quickly enough that streaming never holds up the window. Print the average: it should be under 16 milliseconds on an ordinary machine. The test fails only above 50, since GitHub's machines can be slow.

**`app_play`**: `PlayScreen` with a `Session` on `app_fake_engine`.

- A turn from the line to its end: what is on screen and what is enabled before, during and after.
- Every row of choice 6's table and of choice 10's: the message, which buttons show, and what each does.
- A refused line comes back, also when something has been typed since.
- While a turn waits, Enter does not send. The button does, and the put-back entry stays, marked.
- A put-back opening: the line box is off, and *Try again* plays it.
- The ceiling: *Carry on* starts the engine again with twice the number, and the story is still there. With a turn waiting too, `retry` shows only after that.
- Enter held down while a turn waits sends nothing.
- The status lines change with each turn. The tokens are written as choice 11 says, also when the test sets a German locale.
- Every control in the table has its accessible name, and Tab reaches each that is enabled, in the order of choice 13.

## Files you may create or change

`app/screens/play_screen.*`, `app/screens/story_view.*` and `app/tests/play/**`.

## Commands that prove the work is done

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
```

The build gives no warning. `ctest` prints a line that starts `100% tests passed`, with `app_story` and `app_play` among the tests. Run `ctest --test-dir build-app -R app_play --repeat until-fail:20` once, and see it pass.

Then look at the screen once yourself, without a monitor: take pictures with `QWidget::grab()` on the offscreen display, in light and in dark colours, during a turn, with a dice line open, with a put-back turn waiting, and after the run has ended; and once with the text at 24 points. Put them in the pull request, or say what you saw.

## Out of scope

- The sheet, correcting a turn, closing a session, narration flags: the app's second stage. `StoryView` need not foresee them.
- Reading a save's earlier turns: a continued game shows the story from this run only, until the third stage.
- How the app should look. Its look is plain for now, and a visual design is a decision of its own, for a later stage. Use Qt's own widgets, the palette and ordinary spacing, and no style sheet.
- Any change to `Session`, the window or the start panel. If one of them is wrong, report it.

## What to report back

1. The files made.
2. The output of each command above, the figure from the 200-turn test, and which platform you ran them on; and the pictures.
3. Anything in this brief that did not hold, and every choice it left to you, one line each.
