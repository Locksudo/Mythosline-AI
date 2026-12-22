Revision: 2

# BRIEF-AP1-01: The app's build, its checks, and an empty window

## Goal

Make the desktop app something the repository can build. With `-DENGINE_APP=ON`, CMake finds Qt and builds `mythosline-app`, a program that opens an empty window. With the option off, as it is by default, nothing under `app/` is read and Qt is never looked for. The checks for this run on GitHub in a workflow of their own. Every file that the later briefs fill in exists, with its interface fixed, so that two of them can be built side by side.

## Where this brief sits

The first brief of app stage 1, and the only one of its phase. Every other brief of the stage starts from its result. It also proves the one thing nobody has tried yet: that Qt from MSYS2's packages builds and runs here on Windows.

## Background you need

This repository holds Mythosline-AI: a small, headless C++ engine for tabletop role-playing games run by an AI, with a text client and a relay for browsers. Stages one to seven of the engine's build are finished and merged on `main`; do not start until they are. You are building the first stage of something new beside it: a **desktop app**, a window in which a person plays. The app is a separate part of the project, kept in `app/`, with its own design (`app/DESIGN.md`) and decision log (`app/DECISIONS.md`). You have not seen the design conversations; everything you need is in this brief. Terms:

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

**If `main` differs from this brief.** These briefs were written on 22 December 2026, from the engine's approved design for stage seven, before that stage was built. What `main` does wins over what is quoted here, for a message's fields, a command's output or a file's name. Follow `main`, and say so in your report. If the difference would change what the user sees or what the design promises, stop and ask.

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
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-curl mingw-w64-ucrt-x86_64-qt6-base
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure -L app
```

Stage seven tries MSYS2's `curl-winssl` package in place of `curl`, and the two cannot be installed together. If the README on `main` names `mingw-w64-ucrt-x86_64-curl-winssl`, install that one, here and in the app's workflow.

`-L app` runs the app's tests alone; without it, the engine's run too. A passing run prints a line that starts `100% tests passed`. `build-app` keeps this build apart from the engine's own in `build`.

Tests of screens run on Qt's "offscreen" display, which draws into memory and needs no monitor. They wait for a condition with `QTRY_COMPARE` or `QSignalSpy::wait`, never for a fixed time.

If GitHub's checks run on your pull request, both of the app's jobs must pass. If they do not run (GitHub has refused to run this repository's checks since 15 December 2026), run everything on Linux, say in the pull request that Windows was not run, and list anything in your change that may behave differently there.

Make slow work finish sooner by building with as many jobs as the machine has cores and running tests with `ctest -j`, but run every check this brief names.

No test may reach the network, need a key, open a real window on a person's screen, or write outside the build directory. Nothing you do in this brief calls the Anthropic API or spends anything.

## The design you are building

### Build, platforms and dependencies (`app/DESIGN.md`, section 3, quoted)

> **Platforms.** Windows, through MSYS2's UCRT64 environment (the Windows build tools the project uses), and Linux. They are the engine's own two. As for the engine, Windows means Windows 10 version 1903 or later.
>
> **Language and build.** C++20 and CMake, as the engine. A CMake option, `ENGINE_APP`, is off by default. With it off, nothing under `app/` is read and Qt is never looked for. With it on, CMake finds Qt 6.4 or later, and from AP2 QtKeychain, or stops with a message naming the packages to install. The option keeps the engine's prefix, as the engine's own options do. The program is called `mythosline-app`, after its three neighbours, until A-026 settles its name.
>
> **Dependencies.** Two, both used by the app alone.
>
> | Dependency | What it does | Licence | How it is contained |
> |---|---|---|---|
> | Qt 6.4 or later | The screens, child processes, JSON, settings files, and tests of the screens | LGPL version 3 (the modules used) | Linked as separate library files. Only the Core, Gui, Widgets and Test modules, and only features present in 6.4 |
> | QtKeychain | Keeps the key in the system's credential store | BSD 3-clause | Used from one source file, behind a small interface of the app's own (section 10) |
>
> JSON, child processes and settings files all come from Qt's Core module, so the app needs no other library, the engine's vendored ones included.
>
> **The app's own licence.** The app's files are under the MIT licence, as the rest of the repository is (D-120). Qt's LGPL and QtKeychain's licence both allow that.
>
> **Rules that come with Qt's licence** (A-004, A-017). A module offered only under the GPL, such as Qt Graphs or Qt HTTP Server, is never used. Qt stays in library files that a user can replace. The app's downloads carry the licence texts, a notice and an offer of Qt's source, which is AP6's work.
>
> **Versions tested.** The oldest and the current: 6.4.2, from Ubuntu 24.04's packages, and whatever MSYS2 has (6.12.1 on 2026-12-22). A feature newer than 6.4 would fail on the first, so the check guards the rule.
>
> **Checks on GitHub.** A workflow of the app's own builds and tests it on both platforms, on Ubuntu 24.04 by name rather than "latest", so that the oldest Qt stays tested. It runs only when files change under `app/`, in the engine's code that writes the messages, or in the relay; AP1's first brief lists them. The engine's own workflow does not change, and never installs Qt. Both run in the public repository that the engine's stage 7 creates (D-121, D-122), and `app/` moves there with everything else.
>
> **Footprint.** The app is outside the engine's hardware budget (the engine's section 3), which measures the engine alone. AP1 measures the app's memory, and a target is set from it.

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

### Choices already made for this brief

These are decided, and approved with the brief. Do not reopen them; if one turns out to be impossible, stop and report.

1. **One option at the top.** The top-level `CMakeLists.txt` gains, after the engine's own parts, `option(ENGINE_APP "Build the desktop app, which needs Qt 6.4 or later" OFF)` and, when it is on, `add_subdirectory(app)`. That is its only change.
2. **Finding Qt.** `app/CMakeLists.txt` looks for Qt 6.4 or later with the modules Core, Gui, Widgets and Test. When it does not find them it stops with one message that says which version was found, if any, and names the packages: `qt6-base-dev` on Ubuntu and Debian, `mingw-w64-ucrt-x86_64-qt6-base` on MSYS2.
3. **QtKeychain is not looked for yet.** The app's second stage is the first to store a key, and adds it then.
4. **Targets.** `app_core`, a static library that links `Qt6::Core` and nothing else; `app_screens`, a static library that links `app_core` and `Qt6::Widgets`; and the program `mythosline-app`, which links `app_screens`. The screens are a library so that tests can link them. The program is made beside `mythosline` in the build directory, where the app looks for the engine first. On Windows it is a program of the graphical kind (`WIN32_EXECUTABLE`), so that Windows opens no console for it.
5. **No manifest of its own on Windows.** The engine's programs carry one so that paths on their command line are read as UTF-8 (`cmake/utf8_manifest.cmake`). Qt reads the command line as UTF-16 and needs none, so the app keeps the one that MSYS2's compiler links by default.
6. **Tests are added by one function,** `app_add_test`, in `app/cmake/app_test.cmake`. It makes a program from its sources, links what it is given and `Qt6::Test`, registers it with CTest under the label `app` with a time limit of 60 seconds, and sets these environment variables for it: `QT_QPA_PLATFORM=offscreen`; `APP_ENGINE`, the path of the program `mythosline`; `APP_EXAMPLES`, the directory `examples`; `APP_TEST_DATA`, the directory `app/tests/data`; and `APP_TEST_WORK`, an empty directory in the build directory that the test may write in.
7. **The app stands alone, and a test says so.** `app_independent` is a CMake script, `app/cmake/independent.cmake`, modelled on `client/tests/independent.cmake`. It fails if any file under `app/` includes a path that names `engine/`, that leaves `app/` or that is absolute; if any `CMakeLists.txt` or `.cmake` file under `app/` names a target that begins with `engine_`, or links anything but `Qt6::Core`, `Qt6::Gui`, `Qt6::Widgets`, `Qt6::Test` and targets that begin with `app_`; if `app_core` links anything but `Qt6::Core`; or if a file in `app/core/` includes a header of Qt's Gui or Widgets modules. One exception: `app/cmake/app_test.cmake` may name the program `mythosline` and the directory `examples`, for choice 6.
8. **The workflow.** `.github/workflows/app.yml` runs for a pull request, for a push to `main` and by hand (`workflow_dispatch`), and cancels a run that a newer commit of the same pull request has overtaken, as `build.yml` does. The first two apply only when one of these changed: `app/**`, `.github/workflows/app.yml`, `CMakeLists.txt`, `cmake/**`, `src/cli/**` (the engine's messages and its command line), `relay/**`, `examples/v5_sample/**` or `examples/v5_starter/**`. If stage seven moved the code that writes the messages out of `src/cli/`, name its new place too. Two jobs: `app-linux` on `ubuntu-24.04`, by that name and not `ubuntu-latest`, so that Qt 6.4 stays tested; and `app-windows` on `windows-latest` with MSYS2 UCRT64. Each installs what "Building and testing" lists, builds, and runs `ctest -L app`. `build.yml` does not change, and never installs Qt.

## What is there now

- The top-level `CMakeLists.txt` sets C++20 without extensions, turns testing on, and adds each part with `add_subdirectory`. `client/` and `relay/` come last, then the Windows manifests and, on Windows, `tests/windows`.
- `client/tests/independent.cmake` is the client's version of the test in choice 7.
- `app/` holds `DESIGN.md` and `DECISIONS.md` and nothing else.
- `.github/workflows/build.yml` builds and tests the engine on both platforms.
- On 22 December 2026 a throwaway program with this shape was built on Ubuntu 24.04 with its packaged Qt 6.4.2, and passed its tests on the offscreen display. It was not kept. Nothing has been tried on Windows.
- Qt 6.4.2's own source shows how a child process is started on Windows: when the parent has no console, `QProcess` passes `CREATE_NO_WINDOW`, so the child opens none either (`src/corelib/io/qprocess_win.cpp`). That was read, not run, and MSYS2's Qt is newer.

## Interfaces you must honour

The five briefs of this stage meet at the headers below. AP1-01 creates them exactly as they stand here, and each is then owned by the brief the table above names. An owner may add private members, and may add to a public interface at its end when the brief cannot be met otherwise, saying so in the report. Nobody changes or removes what is here.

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

## What to build

1. The option, `app/CMakeLists.txt`, and `app/cmake/app_test.cmake`, as the choices say. `app/CMakeLists.txt` names every source file of the stage, so that no later brief has to change it:

   ```
   app/core/       table.cpp  session.cpp  programs.cpp  start.cpp  settings.cpp  launch.cpp
   app/screens/    main.cpp  main_window.cpp  start_panel.cpp  settings_panel.cpp  play_screen.cpp  story_view.cpp
   ```

   Headers are listed beside their sources, so that Qt's code generator (`AUTOMOC`) reads them.
2. The eight headers above, word for word, and a source file for each that compiles and does nothing: a function that returns a value returns an empty one, `Session::start` keeps the options it is given and `Session::options` returns them, and `check_start` and `ask` never call back. `start_panel.hpp`, `settings_panel.hpp` and `story_view.hpp` hold a class with a constructor only, since their owners decide the rest.
3. `app/screens/main.cpp`: sets the application's name to `mythosline-app` and its organisation to `Mythosline`, chooses Qt's "Fusion" style, opens a `MainWindow` titled "Mythosline", and runs until it is closed.
4. `app/tests/CMakeLists.txt`, which adds the directories `build`, `session`, `window`, `play` and `acceptance`. The last four hold a `CMakeLists.txt` with a comment naming the brief that fills it, and nothing else.
5. The tests below, in `app/tests/build/`, and the workflow.

A comment at the top of each file says what it is for, as elsewhere in the repository.

## Tests

All carry the label `app`.

| Test | What it shows |
|---|---|
| `app_independent` | choice 7, on the files as they are |
| `app_independent_catches` | the same script fails, with a message naming the file, on each of a set of small bad examples made in the build directory: an engine header, a path that leaves `app/`, an engine library, a library that is not Qt's, a Widgets header in `core/` |
| `app_qt_version` | the Qt it runs with is the one it was built with, or newer, and at least 6.4 |
| `app_window_opens` | a `MainWindow` is shown on the offscreen display, has its title, and closes |
| `app_child_no_console` | a program of the graphical kind starts a small console program with `QProcess`, which reports whether it has a console window. On Windows the answer is that it has none (`GetConsoleWindow` returns null, or a window that is not visible); on Linux the test passes when the child answers at all |

For the last one, the parent has to be built with `WIN32_EXECUTABLE`: a test program with a console of its own would hand that to the child, and prove nothing. It reports by its exit code.

## Files you may create or change

`CMakeLists.txt` at the top, for the option and nothing else; everything under `app/` except `DESIGN.md` and `DECISIONS.md`; and `.github/workflows/app.yml`.

## Commands that prove the work is done

On Linux, from a clean checkout, the app:

```
cmake -S . -B build-app -G Ninja -DCMAKE_BUILD_TYPE=Release -DENGINE_APP=ON
cmake --build build-app
ctest --test-dir build-app --output-on-failure
```

The build gives no warning, `build-app/mythosline-app` is there, and `ctest` prints a line that starts `100% tests passed`, with five more tests than `main` had.

Then the engine without the app, in a second build directory:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
grep -ci qt6 build/CMakeCache.txt
cmake --build build
ctest --test-dir build --output-on-failure
```

`grep` prints `0`, there is no `build/mythosline-app`, and the number of tests is what `main` had.

Then the message of choice 2, on a machine or in a container without Qt (or with `-DCMAKE_DISABLE_FIND_PACKAGE_Qt6=ON`): the first command of the three stops, and names both packages.

Check the workflow file with a YAML parser. On Windows, run what "Building and testing" gives if you can, or let the workflow do it.

## Out of scope

- Anything the window does, the engine's messages, the settings and the start panel: AP1-02, 03 and 04.
- QtKeychain, icons, an installer, `cmake --install` for the app, and any archive.
- Any change to the engine, to its tests or to `build.yml`.

## What to report back

1. The files made, and the versions of Qt, CMake and GCC you built with on each platform.
2. The output of each command above, and which platform you ran it on.
3. On Windows, whether it was run by you, by GitHub or not at all; and, if it was run: whether Qt from MSYS2's packages built and ran, whether the offscreen display was there (its file is `qoffscreen.dll`, among Qt's plugins), and what `app_child_no_console` found. If the offscreen display is missing, set `QT_QPA_PLATFORM` to `minimal` on Windows if the tests pass with it, and say so.
4. The list of paths in the workflow, and why, if it differs from choice 8.
5. Anything in this brief that did not hold, and every choice it left to you, one line each.
