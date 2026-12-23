Revision: 4

# BRIEF-AP1-05: Playing whole scenes, and the check by hand

## Goal

Prove that app stage 1 does what it promised: play whole scripted scenes through the finished window with no key, and end on the engine's own state digests; measure the app's memory; and write down what only a person can check, for the project's owner to go through.

## Where this brief sits

Phase 4 of app stage 1, alone and last. AP1-01 to AP1-04, which it rests on, are merged. When it is merged and the owner has gone through the check by hand, the stage is done.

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

**If `main` differs from this brief.** This brief was written on 22 December 2026, from the engine's approved design for stage seven, and compared on 23 December with the engine as that stage built it and with what AP1-01 to AP1-04 left on `main`. If `main` has changed since, what it does wins over what is quoted here, for a message's fields, a command's output or a file's name. Follow `main`, and say so in your report. If the difference would change what the user sees or what the design promises, stop and ask.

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

What concerns the sheet and the credential store comes with the app's second stage.

### Memory (`app/DESIGN.md`, section 3, quoted)

> **Footprint.** The app is outside the engine's hardware budget (the engine's section 3), which measures the engine alone. AP1 measures the app's memory, and a target is set from it.

### Look, language and access (`app/DESIGN.md`, section 12, quoted)

> - **Style.** Qt's own "Fusion" style on both platforms, coloured from the system's palette. The older Windows style that Qt otherwise uses always draws a light window ([Qt's account](https://www.qt.io/blog/dark-mode-on-windows-11-with-qt-6.5)), so it could not follow a dark setting.
> - **Light and dark.** The app follows the system. It does so by using the palette's colours everywhere and never a fixed one, because Qt's direct question, "is the system dark?", came with 6.5 and the app must build with 6.4. AP1 finds out whether 6.4 on Ubuntu 24.04's desktop passes on a dark setting; if it does not, that comes back as a decision.
> - **Text size** can be changed, and applies to the story, the sheet and the editor.
> - **Keyboard and screen readers.** Every control can be reached and used from the keyboard, in a sensible order, and carries a name that a screen reader can speak. A track is read as words, such as "Hunger, 2 of 5", and no meaning is carried by colour alone.
> - **English only.** Text on screen is still marked for translation in the usual Qt way, at no cost, so nothing has to be hunted for later.

### Choices already made for this brief

These are decided, and approved with the brief. Do not reopen them; if one turns out to be impossible, stop and report.

1. **Through the window, as a user would.** The acceptance test makes a `MainWindow` with a `Launch`, types into the control named `line` and presses the one named `send`, and reads the session's table only to compare digests and dice. It calls nothing on `Session` itself.
2. **The digest to end on** is read from `mythosline test <experience>`, in the line `PASS <file> (state <digest>)`, in the same run of the test. No digest is written into the test.
3. **Closings are left out here.** The window has no way to close a session until the app's second stage. AP1-02's tests play them.
4. **Memory** is measured by a test program, `app_memory`, that plays a scene through the window, then gives the Play screen a story of 200 turns of about a page each, and prints the most memory its process has held: `VmHWM` in `/proc/self/status` on Linux, `PeakWorkingSetSize` from `GetProcessMemoryInfo` on Windows. It fails only if it cannot measure. There is no limit yet: the owner sets one from your figures. The engine's own memory is not counted, since it is another process with a budget of its own.
5. **The check by hand** is `app/APP_CHECK.md`, written for the owner, who is comfortable with C++ and works on Windows with MSYS2. Each step says what to do and what should be seen, and none takes more than a few minutes. Nothing in it spends money but the last part, which says so before it starts.
6. **Faults you find.** You may mend a fault that one of your tests shows, in any file of the app, each in a commit of its own that says what was wrong, with a test beside it. If mending it would change something this stage's briefs decided, stop and report.

## What is there now

- The whole app of this stage is built: the session without a window (`app_table`, `app_session`, `app_session_engine`), the window (`app_window` and four others) and the Play screen (`app_story`, `app_play`).
- What the Play screen's controls are, for a test that reads them: `story` is a `QTextBrowser`; `line` a `QPlainTextEdit`; `message` a `QLabel`; `status` and `tokens` read-only `QTextEdit`s, read with `toPlainText()`; the rest are `QPushButton`s. There is one more, `continued_note`, the label above the story of a game that is continued.
- What the Play screen does that a test or a step of the check meets:
  - The line box has the keyboard once a session can take a line. Tab goes from the story, where it stops at each dice line, to `line`, `send`, the message's buttons, `status`, `tokens` and `leave`. A button that is off or not shown is passed over. While an opening waits the line box is off, and the story has the keyboard. Once the run is over Tab stops at `message` too.
  - Enter in `line` sends. While a turn waits it moves to `send`, and Enter there sends. Alt and a letter presses each button: T, C, A, O, B, D and L.
  - A turn that is tried again takes the place of the one that was put back, in the story and in the table. So a test that compares their dice has to keep the first ones before it presses `retry`.
  - A turn is `Playing` from the moment its line is sent, and its entry comes with the engine's `turn_start`, an instant later. Only then does a window that is shut say that it is finishing the turn, and offer `stop`. A test of that waits for the entry first.
  - With large text or in a small window everything stands in one column, which scrolls, so a control can be outside the part that shows. There, give it the keyboard or call `click()` before looking for it with the mouse. The offscreen display is 800 by 800, and the window opens on it at 720 by 720.
- `app_independent` allows no library but Qt's and the app's own, so `app_memory` cannot link `psapi`. Call `K32GetProcessMemoryInfo`, which is in Windows's own `kernel32`, as `relay/system_windows.cpp` does.
- Two stand-ins for the engine: `app_fake_engine` (`app/tests/session/`) plays a session from a script but does not answer `--version` or `describe`, which the window asks before every start; `app_fake_program` (`app/tests/window/`) answers those two but plays no turn. The comment at the top of each says how it is used. A turn of a scripted scene on the engine itself is over in milliseconds, too soon to shut the window in the middle of it.
- `app/tests/window/window_test.cpp` shows how a test finds controls, types and presses, and how it writes in the session's own table and sends its signals (`table_of`), which is a simple way to give the Play screen a long story for `app_memory`.
- `app/cmake/app_test.cmake` says how a test is added, and `app/cmake/independent.cmake` what the test `app_independent` refuses.
- `app_window_opens` (`app/tests/build/window_opens_test.cpp`) gives the window no settings file, so it reads the one of whoever runs it.
- On GitHub's Windows machine the window took about 5 seconds to open for the first time, probably while Qt read the machine's fonts. Nobody has played in the app on a real screen yet, on either system: what has been looked at are pictures from the offscreen display.
- `app/tests/data/lamplighter/` is the app's own small experience, with the cases `night.toml`, `put_back_turn.toml`, `put_back_opening.toml` and `put_back_closing.toml`.
- `tests/acceptance/LIVE_CHECK.md` and `RELAY_CHECK.md` are the engine's checks by hand. Follow their form.
- On 22 December 2026, before any of this was built, Qt 6.4.2 on a virtual screen took dark colours from a dark GTK theme, through the package `qt6-gtk-platformtheme`, which Ubuntu installs beside Qt by default. A real desktop has not been tried.

## Interfaces you must honour

You use these and do not change them. `Launch` is in `app/core/launch.hpp`:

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

The public part of `app/screens/main_window.hpp`:

```cpp
// The app's one window (app/DESIGN.md, section 8).
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const Launch& launch, QWidget* parent = nullptr);
    Session& session();
    ~MainWindow() override;
};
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

1. **`app/tests/acceptance/`**: the two test programs, `app_acceptance` and `app_memory`, and a small stand-in for the engine, `app_held_engine`, that uses no Qt. It answers `--version` and `describe` as an engine that fits the app would, and as `serve` it begins a turn when it is sent a line and ends it only once its input has ended, as the engine does when the app leaves in the middle of a turn.
2. **`app/APP_CHECK.md`**, in these parts:

   | Part | What it covers |
   |---|---|
   | 1. Before you begin | What to install, how to build, and that parts 1 to 5 use no key and cost nothing |
   | 2. It starts | The app is started from the UCRT64 shell on Windows, and from a terminal on Linux. One window opens. On Windows no console window opens, neither then nor when a session starts. How long the first start took, and the second. The system's folder picker works, which no test opens |
   | 3. A scripted scene | The commands that start `gate_guard.toml` and the fixture's `put_back_turn.toml` and `put_back_opening.toml`, with the lines to type, and what the story shows. A dice line opened and closed. A new line sent while a turn waits, with the two presses that takes. *Leave*, and back to the start panel |
   | 4. How it looks | Light and dark, switched while the app runs; text at 8, 16 and 24 points; the window made small; a screen at 150% on Windows. On Ubuntu 24.04, with Qt 6.4: whether the app follows the desktop's dark setting, which has to be known before the next stage. If it does not, it goes back to the owner as a decision. The look is plain for now, and a visual design is a later decision, so this part asks whether everything can be read and reached, and leaves room for remarks about the look |
   | 5. Without a mouse, and by ear | Every control reached with Tab, the dice lines in the story among them, and a scene played from the keyboard. Then with a screen reader, Narrator on Windows or Orca on Linux: each control says its name, and the story can be read. Whether anything is said by itself when a turn has ended, or was put back, or whether it has to be looked for: nothing in the app announces it, and the owner decides later whether something should |
   | 6. A real session, which costs money | For the owner alone, with their own key: a new game of `examples/v5_starter` in a new folder, two or three turns, *Leave* in the middle of a turn, *Stop at once* in another, and the same save continued. Say that a turn cost about 8 US cents in the live test of December 2026, that the end of `tests/acceptance/LIVE_CHECK.md` works out what one should cost on the engine's present default model, and that the price of the model in use is on Anthropic's page. The save of that live test is never used |

   Each step has a place to write down what was seen, and the date and version.
3. **`README.md`**: one section, "The desktop app", straight after "Playing in a browser: the relay": what it is, that it is in its first stage and what it cannot do yet (close a session, correct a turn, show the sheet, keep a key, read back an old story, host a group), that no release's archive holds it, how to build it on each platform, how to start it, and a link to `app/APP_CHECK.md`. Change nothing else in the file.
4. **`app/tests/build/window_opens_test.cpp`**: one line, so that the window is given a settings file in `APP_TEST_WORK`.

## Tests

Both carry the label `app`, and run on the offscreen display. Each `Launch` in them names a settings file in `APP_TEST_WORK`, so that no test reads or writes the settings of the person who runs it, and names its engine: `APP_ENGINE`, or a stand-in.

**`app_acceptance`**, one function for each:

- `examples/v5_sample`, `scenes/tests/gate_guard.toml`: the window opens with the scene started, the case's line is typed and sent, the dice and the narration are on screen, and the digest is the engine's.
- `examples/v5_starter`, `scenes/tests/served.toml`, up to the last turn before its closing: an opening and every player's turn end as played, each with narration. (No digest is compared: the engine prints one for the whole case only.)
- `put_back_turn.toml` and `put_back_opening.toml`: each time a turn is put back, the message says so, `retry` is pressed, and the new entry shows the same dice as the one it replaced. The digests are the engine's.
- The same two scenes with the keyboard alone, from the first Tab to the last Enter.
- A put-back turn, and then another line sent with the second, deliberate press: the first entry stays, marked as not played.
- A game with a mistake in it, one for two players (`examples/v5_coterie`), and an engine that is not there: the start panel says each, with the problems, and nothing starts.
- The window shut during a turn, with `app_held_engine`: it stays until the turn has ended, then shuts, and the engine is gone. Shut again meanwhile, it still stays.
- With `ANTHROPIC_API_KEY` set to a known false key and the log on: after a scene, the key is in no file in `APP_TEST_WORK`, and nowhere on screen.
- Every control that can be reached has a name that a screen reader can speak, read through `QAccessible`, also with the whole window at each stage of a session.

**`app_memory`**: choice 4.

## Files you may create or change

`app/tests/acceptance/**`, `app/APP_CHECK.md`, `README.md` (one new section), `app/tests/build/window_opens_test.cpp` (one line); and, only as choice 6 allows, any file under `app/` but `DESIGN.md` and `DECISIONS.md`.

## Commands that prove the work is done

From a clean checkout, the whole of it:

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure
ctest --test-dir build-app -R app_memory -V
```

The build gives no warning. `ctest` prints a line that starts `100% tests passed`, for the engine's tests and the app's together. The last command prints the memory figure.

Then the engine alone, in a second build directory with no Qt to be found:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_DISABLE_FIND_PACKAGE_Qt6=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

It builds and passes, as it did before this stage. Then go through parts 2 to 5 of `APP_CHECK.md` as far as you can without a screen (a virtual one, such as `xvfb-run`, shows some of it), so that the owner does not meet a step that cannot work.

## Out of scope

- Anything new in the app.
- Setting the memory target, and deciding what to do if dark mode does not reach the app on Linux: both are the owner's.
- Playing with a key. You have none, and part 6 is the owner's.
- Packaging the app.

## What to report back

1. The stage's "Done when" list, line by line: what shows each, on which platform, and what is still for the owner to see.
2. The output of each command above. The memory figure on each platform you ran, for the window alone, after the scene, and after 200 turns, with the version of Qt; and the target you would propose, in one sentence.
3. Every fault you mended, with its commit.
4. The steps of `APP_CHECK.md` that you could try, and what you saw.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
