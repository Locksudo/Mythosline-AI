Revision: 3

# BRIEF-AP1-03: The window, the start panel and the settings

## Goal

Build the app's window and everything that happens before a session starts: the bar that switches between Play and Settings, the start panel where the user picks a game and a save, the settings file, the command line, and the checks that the engine fits the app and that the game can be played.

## Where this brief sits

Phase 2 of app stage 1. It starts once AP1-01 is merged, and runs in parallel with AP1-02, which owns different files. Until AP1-02 is merged, `Session` is an empty shell: `start` keeps its options, and nothing else happens. So your tests check what the window asks of the session, not what the session does, and must pass with the shell and with the real one. AP1-04 fills in the Play screen that your window holds.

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

### One window (`app/DESIGN.md`, section 8, quoted)

> **One window, three places** (A-020). A bar on the left switches between Play, Chronicle and Workbench, with Settings below them. A session keeps running while the user looks at another place, and the bar marks Play when a turn ends there. A place that is not built yet is not shown.
>
> ```
> ┌────────────┬──────────────────────────────┬────────────────────┐
> │ Play       │ The story, as it arrives     │ Sheet              │
> │ Chronicle  │                              │   Hunger   ●●○○○   │
> │ Workbench  │ [check: 7 2 9, hunger 6 4]   │   Resolve  ●●○○○   │
> │            │                              │ Night 3, 01:30     │
> │ Settings   │ What do you do?      [Send]  │ [Correct] [Close]  │
> └────────────┴──────────────────────────────┴────────────────────┘
> ```

### Finding the engine, and starting (`app/DESIGN.md`, section 5, quoted)

> **Finding and checking the engine.** The app looks for `mythosline` beside itself, then at the path in its settings (A-021). Before it starts a session it runs `mythosline --version`, which prints the version, the protocol's number and the save format, such as `mythosline 0.7.0 (protocol 3, save format 4)`. The app is built for protocol 3. If the engine names another, or knows no `--version`, the app says that the two do not fit each other and starts nothing.
>
> **Starting.** The app runs `mythosline serve <experience> --save <folder>` as a child process (a program it starts and owns), with its input and output connected to the app. Each run of the engine is one session of the app's, and the app runs one at a time. For tests it can start the engine with `--scripted <test case>` in place of a save.
>
> **One player character.** Solo play is for an experience with one player character. Before it starts a session the app asks `mythosline describe <experience>`, which names the player characters and makes no save and no model call. For one with more, the app says that it is played by hosting (section 6), and until AP4 it says that the app cannot play it yet.
>
> **Leaving during a turn.** The engine cannot cancel a turn; it finishes the one it is playing and saves it. So when the user leaves, or shuts the window, during a turn, the app closes the engine's input, says that it is finishing the turn, and waits; the live test's turns took 24 to 45 seconds. *Stop at once* ends the engine there and then, after a warning: the save still opens, but keeps whatever that turn had already changed, with no narration for it.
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

`ready` also names the player characters, but by then the save has been made, and the opening turn is already calling the model. That is why the app asks `mythosline describe` first (choice 4).

### What the engine's commands print (the engine's `DESIGN.md` revision 35, sections 13, 15 and 20, quoted)

> - **`describe <experience>`** (from stage seven, D-113) writes a description of the experience's values as one JSON object: for each kind, its values in the order its schema file declares them, each with its type, limits, default and audience, and whether the Storyteller may set it (section 15).
> - **`check-key`** (from stage seven, D-113) asks the provider whether it accepts the key in `ANTHROPIC_API_KEY`, and whether that key may use the models that `--model` names, or the default ones. It asks for each model's description, which should cost no tokens (D-113's fact to verify). It prints one line that begins with `accepted`, `refused` or `unreachable`, with the provider's reason after it, and exits with code 0 only for the first. It cannot tell whether the account keeps requests for as long as a model asks (section 11).
>
> **Describing an experience's values, from stage seven** (D-113). `mythosline describe` writes one JSON object, from which a front-end can draw a character sheet for any ruleset without reading its files:
>
> ```json
> {"experience":"V5 Starter","players":["character.player"],"kinds":[
>   {"kind":"character","pronoun":"pronoun","voice":"voice","values":[
>     {"name":"clan","type":"text","default":"","audience":"owner","storyteller":false},
>     {"name":"hunger","type":"integer","min":0,"max":5,"audience":"everyone","storyteller":false}]}]}
> ```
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
>
> The first version is 0.7.0: the 0 says that formats may still change, and the 7 is the stage. Each program prints its version with `--version`: the tag's in a release, and `dev` in any other build. `mythosline --version` also prints the version of the front-end API and the save format it writes, such as `mythosline 0.7.0 (protocol 3, save format 4)`, so that a front-end can refuse an engine that does not fit it before it starts a session.

### Settings (`app/DESIGN.md`, section 10, quoted)

> **Settings** are one plain-text file in the user's own settings folder, written by Qt's Core module in the INI format (names and values under headings). The list of chronicles is in it. Illustrative only:
>
> ```ini
> [programs]
> engine=C:/Mythosline/bin/mythosline.exe
>
> [display]
> text_size=12
>
> [chronicles]
> size=1
> 1\title=Edinburgh, 2028
> 1\save=C:/Users/me/Documents/Chronicles/edinburgh
> 1\experience=C:/Mythosline/share/mythosline/examples/v5_starter
> ```
>
> In AP1 only the environment variable is used.

And from the decision log, A-021: "Settings and the list of chronicles are plain text in the user's own settings folder. The key is never among them." "A new save goes in a `Chronicles` folder in the user's documents, unless they choose another place." The list of chronicles comes with the app's third stage; this stage remembers only the last game and save.

### Look, language and access (`app/DESIGN.md`, section 12, quoted)

> - **Style.** Qt's own "Fusion" style on both platforms, coloured from the system's palette. The older Windows style that Qt otherwise uses always draws a light window ([Qt's account](https://www.qt.io/blog/dark-mode-on-windows-11-with-qt-6.5)), so it could not follow a dark setting.
> - **Light and dark.** The app follows the system. It does so by using the palette's colours everywhere and never a fixed one, because Qt's direct question, "is the system dark?", came with 6.5 and the app must build with 6.4. AP1 finds out whether 6.4 on Ubuntu 24.04's desktop passes on a dark setting; if it does not, that comes back as a decision.
> - **Text size** can be changed, and applies to the story, the sheet and the editor.
> - **Keyboard and screen readers.** Every control can be reached and used from the keyboard, in a sensible order, and carries a name that a screen reader can speak. A track is read as words, such as "Hunger, 2 of 5", and no meaning is carried by colour alone.
> - **English only.** Text on screen is still marked for translation in the usual Qt way, at no cost, so nothing has to be hunted for later.

### Choices already made for this brief

These are decided, and approved with the brief. Do not reopen them; if one turns out to be impossible, stop and report.

1. **The bar** has two buttons, Play and Settings. Chronicle and Workbench are not built yet, so they are not shown. When a turn ends while the user is in Settings, the Play button is marked, in its text and in its accessible name, until they go back.
2. **The Play place** holds the start panel or the Play screen. The start panel shows when the app opens, when the user presses *Back to start*, and when a run ends as `NotStarted`, or as `Stopped` because the user cancelled while the engine was starting, with nothing in the story. Otherwise, once a session has been started, the Play screen shows, also after the run has ended, so that the story can still be read.
3. **The engine** is the one named with `--engine`, or else what `find_engine` gives for the app's own directory and the path in the settings. When there is none, the start panel says that `mythosline` was not found beside the app, and that its place can be given in Settings.
4. **Before a start,** `check_start` asks two questions, one after the other. `mythosline --version` must answer with exit code 0 and the form quoted above, and protocol 3; `dev` is as good a version as any. `mythosline describe <experience>` must answer with exit code 0 and an object; for a game with problems it prints nothing on standard output, prints each problem on standard error as `<file>:<line>:<column>: <message>`, and exits with code 1 (BRIEF-S7-12, choice 10), and what it wrote there is shown as the problems. Then `players` is read: with more than one, the session is not started. The sentences:

   | What was found | What the user reads |
   |---|---|
   | the program could not be run, crashed or took too long | The engine at (path) could not be run: (the system's reason, "it stopped unexpectedly" or "it did not answer"). |
   | no answer of the right form | The program at (path) did not say which version of the engine it is, so this app cannot use it. |
   | another protocol | This app speaks protocol 3 and the engine at (path) speaks protocol (n), so they do not fit each other. |
   | the game has problems | This game's files have problems, so it cannot be played. |
   | more than one player character | This game is for (n) players. This version of the app can only play games for one. |

5. **What a refused start says.** When a run ends as `NotStarted`, the start panel shows the engine's sentence, then `advice()`, then the problems. The engine writes that sentence on standard error too, as its last line there, so a last line of the problems that is the same as the sentence is left out, and when nothing else is left no problems are shown. The advice:

   | Reason | Advice |
   |---|---|
   | `experience_changed`, `save_older` | Carry the save over to the game's files as they are now, then start the new one: `mythosline carry "(experience)" --from "(save)" --to "(save)-carried"` (check the command against `mythosline --help` on `main`) |
   | `save_newer` | A newer version of the engine made this save. Install that version, or a later one. |
   | `save_open` | Close the other program that has this save open, then start again. |
   | `save_unreadable` | Choose another save folder. |
   | `no_key` | Set the environment variable ANTHROPIC_API_KEY to your key, then start the app again. |
   | `experience`, `test_case`, `other`, or anything else | none |

6. **The start panel** has a box for the game folder and one for the save folder, each with a button that opens the system's folder picker, and a Start button. They begin with the last game and save, from the settings. Choosing a game puts `usual_save()` in the save box, unless the user has typed or picked a save there since the panel was shown. A line below says what starting will do: "A new game will start in this folder." when the folder is missing or empty, and "The game in this folder will be continued." when it is not. The app does not look inside a save: the engine refuses a folder that holds something else. The engine makes a missing folder, so the app makes none.
7. **While it checks,** the panel's controls are off and it says so. Start does nothing without both folders.
8. **The settings file** is the one `QSettings` gives for the INI format, the user's scope, the organisation `Mythosline` and the application `mythosline-app`: `~/.config/Mythosline/mythosline-app.ini` on Linux, and `%APPDATA%\Mythosline\mythosline-app.ini` on Windows. `--settings <file>` names another. Keys it does not know are left as they are, so that an older app does not lose a newer one's settings. The last game and save are written when a session is started, and the others when they are changed. A file that cannot be written is said so in Settings, and stops nothing.
9. **Settings** has two things: the engine's path, with a button to pick it and a line that says what was found there ("mythosline 0.7.0, which fits this app", or the sentence from choice 4), and the size of text, from 8 to 32 points, or the system's own.
10. **The size of text** is applied by setting the font of the window's central widget, which its children inherit, and takes effect at once.
11. **Shutting the window** while a session runs does not shut it: the window shows the Play place, calls `Session::leave()`, and shuts itself when the run has ended. The Play screen says what it is waiting for and offers to stop at once.
12. **The command line** is the one in `launch.hpp`, read with `QCommandLineParser`'s `parse`, never `process`, which would end the program by itself. `--save` with `--scripted` is a mistake, as is `--scripted` with no `--experience`. A mistake, `--help` and `--version` print and exit without a window. The version is `dev` for now. When a session can start without a click, it still goes through `check_start`.
13. **The key.** The app does not look for it in this stage. The engine reads it from the environment and says when there is none.

## What is there now

- AP1-01 made every file you own: the headers below, sources that do nothing, and a `main.cpp` that opens an empty window. `app/CMakeLists.txt` already builds them.
- `PlayScreen` is an empty widget until AP1-04, and `Session` an empty shell until AP1-02.
- `app_add_test` (`app/cmake/app_test.cmake`) makes a test program and sets its environment. Read it first.
- On 22 December 2026, Qt 6.4.2 on a virtual screen, with the package `qt6-gtk-platformtheme` (which Ubuntu installs beside Qt by default), gave the Fusion style dark colours when the GTK theme was `Yaru-dark` or `Adwaita:dark`, and light ones otherwise. So using the palette is enough there. It has not been seen on a real desktop.

## Interfaces you must honour

AP1-01 made these files. You own the first five: you may add private members, and may add to a public interface at its end if you must, saying so in your report.

`app/core/programs.hpp`:

```cpp
// Finding the engine, and asking a program a question (app/DESIGN.md, section 5).
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace app {

// The answer of a program that was run to its end.
struct Answer {
    enum class How { Answered, NotStarted, TooSlow, Crashed };
    How how = How::Answered;
    int exit_code = 0;    // Answered only
    QByteArray output;    // its standard output
    QString errors;       // its standard error, as text; NotStarted: the system's reason
};

// Runs `program` with its input closed, and calls `answered` once, from the main loop, when it has
// ended or has been stopped for taking longer than `wait_ms`. If `context` is destroyed first, the
// program is stopped and `answered` is not called.
void ask(const QString& program, const QStringList& arguments, QObject* context,
         std::function<void(const Answer&)> answered, int wait_ms = 10000);

// The engine's path: `mythosline` (`mythosline.exe` on Windows) in the directory `beside` if it is
// there and can be run, else `in_settings` if that can be run, else empty.
QString find_engine(const QString& beside, const QString& in_settings);

struct EngineVersion {
    QString version;      // "0.7.0", or "dev" in a build that is not a release
    int protocol = 0;
    int save_format = 0;
};
// What `mythosline --version` printed; none if it is not of that form.
std::optional<EngineVersion> read_engine_version(const QByteArray& output);

}  // namespace app
```

`app/core/start.hpp`:

```cpp
// What is checked before a session starts, and what the user is told when one cannot
// (app/DESIGN.md, section 5).
#pragma once
#include <QObject>
#include <QString>
#include <functional>

#include "core/session.hpp"

namespace app {

struct StartCheck {
    bool good = false;
    QString text;      // when not good: one or two sentences for the user
    QString problems;  // when not good: the problems the engine printed, or empty
};

// Asks the engine its version and what the experience holds, and calls `checked` once, from the
// main loop. Good means: the engine speaks protocol 3, and the experience has no problem and one
// player character. It makes no save and no model call.
void check_start(const QString& engine, const QString& experience, QObject* context,
                 std::function<void(const StartCheck&)> checked);

// What the user can do about a session that could not start for `reason`; empty when there is
// nothing to add to the engine's own sentence.
QString advice(const QString& reason, const SessionOptions& options);

// Where a new save goes unless the user says otherwise: Chronicles/<the experience directory's
// name> in the user's documents.
QString usual_save(const QString& experience);

// Whether `save` is a directory with something in it, so that starting there continues a game.
bool holds_a_game(const QString& save);

}  // namespace app
```

`app/core/settings.hpp`:

```cpp
// The app's settings: one plain-text file (app/DESIGN.md, section 10). The key is never in it.
#pragma once
#include <QString>

namespace app {

struct Settings {
    QString engine;           // [programs] engine
    int text_size = 0;        // [display] text_size, in points; 0: the system's own
    QString last_experience;  // [last] experience
    QString last_save;        // [last] save
};

QString settings_path();  // the file in the user's own settings folder
Settings read_settings(const QString& path);
bool write_settings(const QString& path, const Settings& settings);  // false: not written

}  // namespace app
```

`app/core/launch.hpp`:

```cpp
// The app's command line.
#pragma once
#include <QString>
#include <QStringList>
#include <variant>

namespace app {

// mythosline-app [--engine <program>] [--experience <directory>]
//                [--save <directory> | --scripted <test case>] [--settings <file>] [--log <file>]
struct Launch {
    QString engine;      // empty: found as section 5 says
    QString experience;
    QString save;
    QString scripted;
    QString settings;    // empty: settings_path()
    QString log;
    // An experience, and a save or a test case, were given: the session starts without a click.
    bool start_now() const;
};

// The window is not opened: --help or --version was given, or the command line has a mistake.
struct NoWindow {
    QString text;
    int exit_code = 0;   // 2 for a mistake
};

std::variant<Launch, NoWindow> read_launch(const QStringList& arguments);

}  // namespace app
```

`app/screens/main_window.hpp`:

```cpp
// The app's one window (app/DESIGN.md, section 8).
#pragma once
#include <QMainWindow>

#include "core/launch.hpp"
#include "core/session.hpp"

namespace app {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const Launch& launch, QWidget* parent = nullptr);
    Session& session();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    Session session_;
};

}  // namespace app
```

The next two belong to other briefs. You use them, and change neither.

`app/core/session.hpp` (its `Table` is in `app/core/table.hpp`, which you should read there):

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

`app/screens/play_screen.hpp`:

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

1. **`app/core/programs.cpp`**: `ask` with `QProcess`, closing the program's input as soon as it has started; `find_engine`; `read_engine_version`.
2. **`app/core/start.cpp`**, **`settings.cpp`** and **`launch.cpp`**, as the headers and the choices say.
3. **`app/screens/start_panel.*`** and **`settings_panel.*`**: two widgets of your own design, with the controls in the table above. Their labels are tied to their boxes (`QLabel::setBuddy`), with a letter to reach each by keyboard.
4. **`app/screens/main_window.*`**: the window, its bar and its places. It owns the `Session`, reads and writes the settings, and carries out choices 1 to 3 and 11.
5. **`app/screens/main.cpp`**: the application's name, the Fusion style, the command line, and the window. A refusal of the command line is written to standard error, and help and the version to standard output. (On Windows a program of the graphical kind has nowhere to show either unless its output is sent to a file. That is accepted.)
6. **`app/tests/window/fake_program.cpp`**, the target `app_fake_program`: a stand-in for `mythosline --version` and `mythosline describe` that uses no Qt, and whose answers the test chooses through its environment.

The window opens at a size that shows the Play screen comfortably, about 1100 by 750, and can be made as small as 700 by 450 without hiding a control.

## Tests

All carry the label `app`.

| Test | What it shows |
|---|---|
| `app_programs` | `ask`: an answer with an exit code, output and errors; a program that is not there; one that crashes; one that takes too long, which is stopped; and a context destroyed while it runs, after which nothing is called and the program is gone. `find_engine`: beside, in the settings, both, neither, and a file that cannot be run. `read_engine_version`: a release, a candidate such as `0.7.0-rc1`, `dev`, and five wrong forms |
| `app_start` | `check_start` with the stand-in: each row of choice 4's table, and a good one. With `mythosline` itself: `examples/v5_sample` is good, `examples/v5_coterie` is for two players, and a copy of the sample with a mistake in it gives the problem's file and line. `advice` for every reason. `usual_save` and `holds_a_game` |
| `app_settings` | a file that is not there gives the defaults; what is written is read back, with a path in Greek and one with spaces; a key the app does not know survives; a folder that cannot be written gives false |
| `app_launch` | every option, the mistakes in choice 12, `--help` and `--version` |
| `app_window` | on the offscreen display: the panel begins with the last game and save; choosing a game fills in the save, and leaves alone one that was typed; the note's two sentences; Start with a good stand-in calls `Session::start` with the right options, seen through `session().options()`, and writes the last game and save; each refusal shows its sentence and problems, and starts nothing; an `ended` sent by the test as `NotStarted` brings the panel back with the sentence, the advice and the problems, and shows a sentence that is also the last line of the problems once; the text size reaches the controls; the bar switches, and marks Play when a turn ends elsewhere; every control in the table can be reached with Tab and has its accessible name |

A test never uses the real settings file: `--settings` or `Launch::settings` names one in `APP_TEST_WORK`. It never opens the system's folder picker, which would wait for a person: give the panel's choosing of a folder a function that the test can replace.

## Files you may create or change

`app/core/programs.*`, `app/core/start.*`, `app/core/settings.*`, `app/core/launch.*`, `app/screens/main.cpp`, `app/screens/main_window.*`, `app/screens/start_panel.*`, `app/screens/settings_panel.*` and `app/tests/window/**`.

## Commands that prove the work is done

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
./build-app/mythosline-app --help
./build-app/mythosline-app --save a --scripted b; echo $?
```

The build gives no warning. `ctest` prints a line that starts `100% tests passed`, with `app_programs`, `app_start`, `app_settings`, `app_launch` and `app_window` among the tests. The fourth command lists the options, and the last prints one sentence that says what is wrong, then `2`.

Then look at the window once yourself, without a screen: take a picture of it with `QWidget::grab()` on the offscreen display, in light and in dark colours (set the application's palette), with the start panel empty, filled and refused, and with Settings. Put the pictures in the pull request, or say what you saw.

## Out of scope

- The story, the line box and everything else on the Play screen: AP1-04. How a session is run: AP1-02.
- Typing in, checking or storing a key; `mythosline check-key`; the list of chronicles; carrying a save over from the window: later stages.
- An icon, an installer and a version number for the app: its sixth stage.

## What to report back

1. The files made, and anything you added to a header.
2. The output of each command above, and which platform you ran it on; and the pictures.
3. What `mythosline describe` and `mythosline --version` do on `main` where they differ from what is quoted here, above all when the experience has problems.
4. Anything in this brief that did not hold, and every choice it left to you, one line each.
