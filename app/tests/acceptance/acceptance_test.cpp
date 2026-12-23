// app_acceptance: what the app's first stage promised, by its finished window and the engine
// itself. Someone types and presses (user.hpp), and looks at what is on screen; the session's table
// is read for digests and dice alone. The scenes are test cases of the examples and of the app's
// own small game: no network, no key, and no model.
#include <QAccessible>
#include <QAccessibleInterface>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLineEdit>
#include <QMetaProperty>
#include <QProcess>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTest>
#include <QTextDocument>
#include <QTextEdit>

#include "core/table.hpp"
#include "user.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#endif

using namespace Qt::StringLiterals;

namespace {

const QString kEngine = qEnvironmentVariable("APP_ENGINE");
const QString kExamples = qEnvironmentVariable("APP_EXAMPLES");
const QString kGame = qEnvironmentVariable("APP_TEST_DATA") + u"/lamplighter"_s;
const QString kWork = qEnvironmentVariable("APP_TEST_WORK");

const QString kNotPlayed = u"[Not played: nothing in this turn counts.]"_s;
const QString kLeft =
    u"You have left. The session is still open, and carries on when you next start this save."_s;

// A turn that is put back, and then another line in its place.
constexpr char kAnotherLine[] = R"(dice = [4, 17]

[opening]
model = [
  { call = "engine.narrate", args = { beat = "Dusk." } },
]
narrator = "Dusk comes in grey."

[[turn]]
player = "I climb to the lamp in the dark."
model = [
  { call = "action.climb", args = { difficulty = 12 } },
  { fail = "timed out" },
]

[[turn]]
player = "I take the oil up first, and climb slowly."
model = [
  { call = "action.climb", args = { difficulty = 10 } },
  { call = "engine.narrate", args = { beat = "The keeper reaches the lamp." } },
]
narrator = "Slowly, then. The lamp takes the flame at the second match."
)";

// The dice of an entry of the story, each roll as a list.
QList<QList<qint64>> dice_of(const app::Entry& entry) {
    QList<QList<qint64>> rolls;
    for (const app::Item& item : entry.items) {
        for (const app::Roll& roll : item.rolls) rolls.append(roll.dice);
    }
    return rolls;
}

// Whether the process `number` is still there.
bool still_runs(qint64 number) {
#ifdef _WIN32
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(number));
    if (!process) return false;
    const bool runs = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return runs;
#else
    return ::kill(static_cast<pid_t>(number), 0) == 0;
#endif
}

void write_file(const QString& path, const QByteArray& text) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size()) {
        qFatal("cannot write %s", qPrintable(path));
    }
}

// Every file under APP_TEST_WORK, of this test and of those before it, that holds `words`.
QStringList files_with(const QByteArray& words) {
    QStringList found;
    for (QDirIterator it(kWork, QDir::Files | QDir::Hidden | QDir::System,
                         QDirIterator::Subdirectories);
         it.hasNext();) {
        QFile file(it.next());
        if (!file.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(file.fileName()));
        if (file.readAll().contains(words)) found << QFileInfo(file).fileName();
    }
    return found;
}

// The controls that hold `words`, shown or not, in any text of theirs: what they say, their tool
// tips and placeholders, and what a screen reader is told.
QStringList controls_with(QWidget* window, const QString& words) {
    QStringList found;
    QList<QWidget*> all = window->findChildren<QWidget*>();
    all << window;
    for (QWidget* control : std::as_const(all)) {
        QStringList texts;
        const QMetaObject* kind = control->metaObject();
        for (int i = 0; i < kind->propertyCount(); ++i) {
            const QVariant value = kind->property(i).read(control);
            if (value.typeId() == QMetaType::QString) texts << value.toString();
        }
        if (QAccessibleInterface* spoken = QAccessible::queryAccessibleInterface(control)) {
            for (const auto text : {QAccessible::Name, QAccessible::Description, QAccessible::Value,
                                    QAccessible::Help}) {
                texts << spoken->text(text);
            }
        }
        if (texts.join(u'\n').contains(words)) found << control->objectName();
    }
    return found;
}

}  // namespace

class AcceptanceTest : public QObject {
    Q_OBJECT

    User user_;
    QString work_;                     // a directory of this test's own
    QHash<QString, QString> digests_;  // by the test case's path

    void open(app::Launch launch) { user_.open(launch, work_ + u"/app.ini"_s); }

    // Opens the window on a test case, which starts without a click.
    void open_scene(const QString& game, const QString& test_case) {
        app::Launch launch;
        launch.engine = kEngine;
        launch.experience = game;
        launch.scripted = game + u'/' + test_case;
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("story"), User::kLongest);
    }

    const app::Table& table() { return user_.window()->session().table(); }

    // The digest that `mythosline test` prints for a test case.
    QString digest_of(const QString& game, const QString& test_case) {
        const QString path = game + u'/' + test_case;
        if (digests_.contains(path)) return digests_[path];
        QProcess engine;
        engine.start(kEngine, {u"test"_s, game});
        if (!QTest::qWaitFor([&] { return engine.state() == QProcess::NotRunning; },
                             User::kLongest)) {
            return u"no answer from mythosline test"_s;
        }
        static const QRegularExpression pass(u"^PASS (\\S+) \\(state ([0-9a-f]{16})\\)\\r?$"_s,
                                             QRegularExpression::MultilineOption);
        const QString printed = QString::fromUtf8(engine.readAllStandardOutput());
        for (auto it = pass.globalMatch(printed); it.hasNext();) {
            const QRegularExpressionMatch match = it.next();
            digests_[game + u'/' + match.captured(1)] = match.captured(2);
        }
        return digests_.value(path, u"none in: "_s + printed);
    }

    // ---- The story on screen ----

    static bool is_dice_line(const QString& line) { return line.startsWith("[action."_L1); }
    QStringList dice_lines() {
        QStringList lines = user_.reads("story").split(u'\n');
        lines.removeIf([](const QString& line) { return !is_dice_line(line); });
        return lines;
    }
    QString all_but_dice_lines() {
        QStringList lines = user_.reads("story").split(u'\n');
        lines.removeIf(is_dice_line);
        return lines.join(u'\n');
    }
    // The dice in them, in order: of "[action.check: normal 7 2; hunger 6]", 7, 2 and 6.
    QList<qint64> dice_on_screen() {
        QList<qint64> dice;
        const QStringList lines = dice_lines();
        for (const QString& line : lines) {
            const QString rolls = line.section(u':', 1).chopped(1);
            const QStringList words = rolls.split(QRegularExpression(u"[ ;]+"_s));
            for (const QString& word : words) {
                bool number = false;
                const qint64 die = word.toLongLong(&number);
                if (number) dice.append(die);
            }
        }
        return dice;
    }

    // ---- Playing ----

    // Plays the case's turns up to its closing, if it has one, and sees each in the story: the
    // line, and the narration; or, for one that is put back, why, in the message as well. One that
    // is played again takes its place, with the same dice.
    void play(const Scene& scene) {
        QStringList entries;
        QString line;
        for (const Turn& turn : scene.turns) {
            QStringList dice;
            QList<QList<qint64>> kept;
            switch (turn.kind) {
                case Turn::Kind::Opening:
                    entries << QString();
                    break;
                case Turn::Kind::Line:
                    user_.sends(turn.line);
                    line = u"You: "_s + turn.line + u'\n';
                    entries << QString();
                    break;
                case Turn::Kind::Retry:
                    dice = dice_lines();
                    kept = dice_of(table().story.last());
                    QVERIFY(!kept.isEmpty());
                    user_.presses("retry");
                    break;
                case Turn::Kind::Closing:
                    return;
            }
            if (QTest::currentTestFailed()) return;
            entries.last() = line;
            if (turn.failure.isEmpty()) {
                entries.last() += turn.narration + u'\n';
                QTRY_COMPARE_WITH_TIMEOUT(all_but_dice_lines(), entries.join(u'\n'),
                                          User::kLongest);
                QTRY_COMPARE(user_.reads("message"), QString());
                QVERIFY(!user_.sees("retry"));
            } else {
                const QString why = u"The Storyteller could not be reached: "_s + turn.failure;
                entries.last() += u'[' + why + u"]\n"_s + kNotPlayed + u'\n';
                QTRY_COMPARE_WITH_TIMEOUT(all_but_dice_lines(), entries.join(u'\n'),
                                          User::kLongest);
                const QString said = user_.reads("message");
                QVERIFY2(said.startsWith(why + u'\n') && said.contains(u" was not played"_s),
                         qPrintable(said));
                QVERIFY(user_.can_use("retry"));
            }
            if (turn.kind == Turn::Kind::Retry) {
                QCOMPARE(dice_lines(), dice);
                QCOMPARE(dice_of(table().story.last()), kept);
            }
        }
    }

    // Leaves, and sees that the scene ended where the engine's own run of the test case does.
    void leave_on(const QString& digest) {
        const QString story = user_.reads("story");
        user_.presses("leave");
        QTRY_COMPARE_WITH_TIMEOUT(user_.reads("message"), kLeft, User::kLongest);
        QCOMPARE(user_.reads("story"), story);  // its last turn had ended
        QCOMPARE(table().digest, digest);
        qInfo("it ends on %s", qPrintable(digest));
    }

    void play_whole(const QString& game, const QString& test_case) {
        open_scene(game, test_case);
        if (QTest::currentTestFailed()) return;
        const Scene scene = read_scene(game + u'/' + test_case);
        play(scene);
        if (QTest::currentTestFailed()) return;
        QCOMPARE(dice_on_screen(), scene.dice);
        leave_on(digest_of(game, test_case));
    }

    void rows_of_put_back_cases() {
        QTest::addColumn<QString>("test_case");
        QTest::newRow("turns") << u"scenes/tests/put_back_turn.toml"_s;
        QTest::newRow("the opening") << u"scenes/tests/put_back_opening.toml"_s;
    }

    // A copy of the app's own game, to change.
    QString copy_of_the_game() {
        const QString copy = work_ + u"/game"_s;
        for (QDirIterator it(kGame, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString from = it.next();
            const QString to = copy + from.sliced(kGame.size());
            if (!QDir().mkpath(QFileInfo(to).path()) || !QFile::copy(from, to)) {
                qFatal("cannot copy %s", qPrintable(from));
            }
        }
        return copy;
    }

    // ---- Names ----

    // Goes once round the window with Tab, from the first button of its bar: each control that the
    // keyboard comes to, with the name that a screen reader speaks.
    QStringList tab_round() {
        QStringList names;
        QWidget* const first = user_.find("place_play");
        for (int i = 0; i < 60 && QApplication::focusWidget() != first; ++i) User::key(Qt::Key_Tab);
        QWidget* here = first;
        for (int i = 0; i < 60; ++i) {
            QAccessibleInterface* spoken = QAccessible::queryAccessibleInterface(here);
            names << here->objectName() + u": "_s
                         + (spoken ? spoken->text(QAccessible::Name) : QString());
            QWidget* const before = here;
            // The story keeps the keyboard for as long as there is another dice line.
            for (int j = 0; j < 60 && here == before; ++j) {
                User::key(Qt::Key_Tab);
                here = QApplication::focusWidget();
            }
            if (here == first) return names;
        }
        return names << u"and no way back to the first"_s;
    }

    // What in the window can be used by keyboard, as Qt tells a screen reader, and has no name.
    static QStringList nameless(QAccessibleInterface* part) {
        QStringList found;
        const QAccessible::State state = part->state();
        if (state.invisible) return found;
        if (state.focusable && !state.disabled && part->text(QAccessible::Name).isEmpty()) {
            const QObject* object = part->object();
            found << u"%1 '%2'"_s.arg(
                QLatin1StringView(object ? object->metaObject()->className() : "a part"),
                object ? object->objectName() : QString());
        }
        for (int i = 0; i < part->childCount(); ++i) {
            if (QAccessibleInterface* child = part->child(i)) found << nameless(child);
        }
        return found;
    }

    // The controls that Tab comes to now are those of the bar and `names`, in that order.
    void check_names(const QStringList& names) {
        const QStringList bar = {u"place_play: Play"_s, u"place_settings: Settings"_s};
        QCOMPARE(nameless(QAccessible::queryAccessibleInterface(user_.window())), QStringList());
        QCOMPARE(tab_round(), bar + names);
    }

private Q_SLOTS:
    void initTestCase() {
        for (const QString& given : {kEngine, kExamples, kWork}) QVERIFY(!given.isEmpty());
        qunsetenv("ANTHROPIC_API_KEY");  // whoever runs the tests may have one
    }

    void init() {
        work_ = kWork + u'/' + QLatin1StringView(QTest::currentTestFunction());
        if (QTest::currentDataTag()) work_ += u'/' + QLatin1StringView(QTest::currentDataTag());
        QVERIFY(QDir().mkpath(work_));
        user_.by_keyboard = false;
    }
    void cleanup() { user_.go_away(); }

    void a_scene_of_the_sample() {
        play_whole(kExamples + u"/v5_sample"_s, u"scenes/tests/gate_guard.toml"_s);
    }

    // Up to the last turn before its closing, which the window cannot ask for yet. The engine gives
    // a digest for the whole case alone, so none is compared.
    void a_session_zero() {
        const QString game = kExamples + u"/v5_starter"_s;
        const QString test_case = u"scenes/tests/served.toml"_s;
        const Scene scene = read_scene(game + u'/' + test_case);
        QCOMPARE(scene.turns.last().kind, Turn::Kind::Closing);
        open_scene(game, test_case);
        play(scene);
        if (QTest::currentTestFailed()) return;
        leave_on(table().digest);
        QCOMPARE(table().story.size(), scene.turns.size() - 1);
    }

    void turns_that_are_put_back_data() { rows_of_put_back_cases(); }
    void turns_that_are_put_back() {
        QFETCH(QString, test_case);
        play_whole(kGame, test_case);
    }

    // The same without a mouse, from the first Tab to the Enter that goes back to the start.
    void turns_that_are_put_back_by_keyboard_data() { rows_of_put_back_cases(); }
    void turns_that_are_put_back_by_keyboard() {
        QFETCH(QString, test_case);
        user_.by_keyboard = true;
        play_whole(kGame, test_case);
        if (QTest::currentTestFailed()) return;

        // The first dice line, opened and closed again.
        user_.goes_to("story");
        User::key(Qt::Key_Home, Qt::ControlModifier);
        const QString closed = user_.reads("story");
        User::key(Qt::Key_Tab);
        User::key(Qt::Key_Return);
        const QString opened = user_.reads("story");
        QVERIFY2(opened.contains(u"\n    Result: oil 4\n"_s), qPrintable(opened));
        User::key(Qt::Key_Return);
        QCOMPARE(user_.reads("story"), closed);

        user_.presses("back_to_start");
        QTRY_VERIFY(user_.sees("start_begin"));
    }

    void another_line_for_a_turn_that_waits() {
        const QString game = copy_of_the_game();
        const QString test_case = u"scenes/tests/another_line.toml"_s;
        write_file(game + u'/' + test_case, kAnotherLine);
        const Scene scene = read_scene(game + u'/' + test_case);
        const QString another = scene.turns.last().line;
        Scene before = scene;
        before.turns.removeLast();

        open_scene(game, test_case);
        play(before);
        if (QTest::currentTestFailed()) return;
        const QString waits = user_.reads("story");
        QVERIFY(waits.endsWith(kNotPlayed + u'\n'));

        // Enter in the line box sends nothing yet: the keyboard goes to the button, which says what
        // a second one does.
        user_.types("line", another);
        User::key(Qt::Key_Return);
        QCOMPARE(user_.reads("story"), waits);
        QCOMPARE(user_.reads("line"), another);
        QVERIFY(user_.can_use("retry"));
        QCOMPARE(QApplication::focusWidget(), user_.find("send"));
        QCOMPARE(QAccessible::queryAccessibleInterface(user_.find("send"))->text(QAccessible::Name),
                 u"Send, and drop the waiting turn"_s);

        User::key(Qt::Key_Return);
        QTRY_COMPARE_WITH_TIMEOUT(user_.reads("story"),
                                  waits + u"\nYou: "_s + another + u'\n' + dice_lines().last()
                                      + u'\n' + scene.turns.last().narration + u'\n',
                                  User::kLongest);
        QVERIFY(!user_.sees("retry"));
        leave_on(digest_of(game, test_case));
    }

    void a_start_that_is_refused_data() {
        QTest::addColumn<QString>("engine");
        QTest::addColumn<QString>("game");
        QTest::addColumn<bool>("broken");
        QTest::addColumn<QString>("message");
        QTest::addColumn<QString>("problems");  // how they begin
        QTest::newRow("a mistake")
            << kEngine << kGame << true
            << u"This game's files have problems, so it cannot be played."_s
            << u"scenes/tower.toml:2:"_s;
        QTest::newRow("two players")
            << kEngine << kExamples + u"/v5_coterie"_s << false
            << u"This game is for 2 players. This version of the app can only play games for one."_s
            << QString();
        const QString nowhere = kWork + u"/no such engine"_s;
        QTest::newRow("no engine")
            << nowhere << kGame << false
            << u"The engine at %1 could not be run: "_s.arg(QDir::toNativeSeparators(nowhere))
            << QString();
    }
    void a_start_that_is_refused() {
        QFETCH(QString, engine);
        QFETCH(QString, game);
        QFETCH(bool, broken);
        QFETCH(QString, message);
        QFETCH(QString, problems);
        if (broken) {
            game = copy_of_the_game();
            const QString path = game + u"/scenes/tower.toml"_s;
            QVERIFY(QFile::remove(path));
            write_file(path, "title = \"The lamp room\"\nlit = 7\n");
        }
        app::Launch launch;
        launch.engine = engine;
        launch.log = work_ + u"/log.txt"_s;
        open(launch);
        user_.types("start_experience", QDir::toNativeSeparators(game));
        user_.types("start_save", QDir::toNativeSeparators(work_ + u"/save"_s));
        user_.presses("start_begin");
        QTRY_VERIFY_WITH_TIMEOUT(user_.can_use("start_begin"), User::kLongest);

        QVERIFY2(user_.reads("start_message").startsWith(message),
                 qPrintable(user_.reads("start_message")));
        QCOMPARE(user_.sees("start_problems"), !problems.isEmpty());
        QVERIFY2(user_.reads("start_problems").startsWith(problems),
                 qPrintable(user_.reads("start_problems")));
        // A session would have shown the story, begun its log and made its save.
        QVERIFY(!user_.sees("story"));
        QVERIFY(!QFile::exists(launch.log));
        QVERIFY(!QDir(work_ + u"/save"_s).exists());
    }

    void the_window_is_shut_during_a_turn() {
        app::Launch launch;
        launch.engine = qEnvironmentVariable("APP_HELD_ENGINE");
        launch.experience = kGame;
        launch.save = work_ + u"/save"_s;
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("story"), User::kLongest);
        user_.sends(u"I wait."_s);
        static const QRegularExpression held(u"\nProcess (\\d+) holds this turn\\.\n$"_s);
        QTRY_VERIFY_WITH_TIMEOUT(user_.reads("story").contains(held), User::kLongest);
        const qint64 engine = held.match(user_.reads("story")).captured(1).toLongLong();
        QVERIFY(still_runs(engine));

        // Whether the window was still there each time that the story went on.
        QList<bool> open_then;
        auto* story = user_.find<QTextEdit>("story");
        connect(story, &QTextEdit::textChanged, this,
                [&] { open_then.append(user_.window()->isVisible()); });

        for (int i = 0; i < 2; ++i) {  // and again, by someone who cannot wait
            QVERIFY(!user_.window()->close());
            QVERIFY(user_.window()->isVisible());
            QVERIFY(user_.reads("message").startsWith(u"Finishing the turn before leaving"_s));
            QVERIFY(user_.can_use("stop"));
        }
        QTRY_VERIFY_WITH_TIMEOUT(!user_.window()->isVisible(), User::kLongest);
        QVERIFY(story->toPlainText().endsWith(u" holds this turn. Now it ends.\n"_s));
        QVERIFY(!open_then.isEmpty());
        QVERIFY(!open_then.contains(false));
        QTRY_VERIFY(!still_runs(engine));
    }

    void the_key_is_nowhere() {
        const QByteArray key = "sk-ant-a-false-key-0123456789";
        qputenv("ANTHROPIC_API_KEY", key);
        const auto forget = qScopeGuard([] { qunsetenv("ANTHROPIC_API_KEY"); });
        const QString game = kExamples + u"/v5_sample"_s;
        const Scene scene = read_scene(game + u"/scenes/tests/gate_guard.toml"_s);
        const QString line = scene.turns.first().line;
        const auto check_that_it_is_nowhere = [&] {
            QCOMPARE(files_with(key), QStringList());
            QCOMPARE(controls_with(user_.window(), QString::fromLatin1(key)), QStringList());
        };

        app::Launch launch;
        launch.engine = kEngine;
        launch.experience = game;
        launch.scripted = game + u"/scenes/tests/gate_guard.toml"_s;
        launch.log = work_ + u"/scene.log"_s;
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("story"), User::kLongest);
        play(scene);
        if (QTest::currentTestFailed()) return;
        // What is there is found, in the log and on screen.
        QCOMPARE(files_with(line.toUtf8()), QStringList(u"scene.log"_s));
        QCOMPARE(controls_with(user_.window(), line), QStringList(u"story"_s));
        check_that_it_is_nowhere();
        leave_on(digest_of(game, u"scenes/tests/gate_guard.toml"_s));
        user_.presses("place_settings");
        QTRY_VERIFY(user_.can_use("settings_engine"));
        check_that_it_is_nowhere();

        // A new game, for which the engine wants the key, though no model is asked anything: this
        // game has no opening, and no line is sent. It leaves a save and a settings file.
        launch.scripted.clear();
        launch.save = work_ + u"/save"_s;
        launch.log = work_ + u"/save.log"_s;
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("tokens") || user_.can_use("start_begin"),
                                 User::kLongest);
        if (user_.reads("start_message").contains(u"Anthropic backend"_s)) {
            QSKIP("the engine was built without its Anthropic backend");
        }
        QVERIFY2(user_.sees("tokens"), qPrintable(user_.reads("start_message")));
        user_.presses("leave");
        QTRY_COMPARE_WITH_TIMEOUT(user_.reads("message"), kLeft, User::kLongest);
        QVERIFY(!QDir(launch.save).isEmpty());
        QVERIFY(QFile::exists(work_ + u"/app.ini"_s));
        check_that_it_is_nowhere();
    }

    // Tab comes to every control that can be used, in the order they are read, and each has a name,
    // at every stage of a session.
    void every_control_has_a_name() {
        const QStringList start = {
            u"start_experience: Game folder"_s,
            u"start_experience_browse: Choose the game folder"_s,
            u"start_save: Save folder"_s,
            u"start_save_browse: Choose the save folder"_s,
        };
        const QString story = u"story: Story"_s;
        const QString line = u"line: Your line"_s;
        const QString leave = u"leave: Leave"_s;
        const QStringList side = {u"status: Status"_s, u"tokens: Tokens"_s, leave};
        const QString message = u"message: "_s;
        const QString back = u"back_to_start: Back to the start"_s;

        // Before a session.
        app::Launch launch;
        launch.engine = kEngine;
        open(launch);
        check_names(start);
        user_.types("start_experience", kExamples + u"/v5_coterie"_s);
        user_.types("start_save", work_ + u"/save"_s);
        check_names(start + QStringList{u"start_begin: Start"_s});
        user_.presses("place_settings");
        QTRY_VERIFY(user_.sees("settings_engine"));
        check_names({u"settings_engine: Engine"_s, u"settings_engine_browse: Choose the engine"_s,
                     u"settings_text_size: Text size"_s});

        // While the engine starts: this stand-in never gets further.
        launch.engine = qEnvironmentVariable("APP_FAKE_PROGRAM");
        launch.experience = kGame;
        launch.save = work_ + u"/save"_s;
        qputenv("APP_FAKE_VERSION", "mythosline dev (protocol 3, save format 4)");
        qputenv("APP_FAKE_DESCRIBE", R"({"players":["character.one"]})");
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("story"), User::kLongest);
        check_names({story, line, u"stop: Cancel"_s, leave});

        // An opening that waits, then a line that can be sent, and the end.
        open_scene(kGame, u"scenes/tests/put_back_opening.toml"_s);
        QTRY_VERIFY_WITH_TIMEOUT(user_.can_use("retry"), User::kLongest);
        check_names(QStringList{story, u"retry: Try again"_s} + side);
        user_.presses("retry");
        QTRY_VERIFY_WITH_TIMEOUT(!user_.sees("retry") && user_.reads("message").isEmpty(),
                                 User::kLongest);
        check_names(QStringList{story, line} + side);
        user_.types("line", u"I look out."_s);
        QTRY_VERIFY(user_.can_use("send"));
        check_names(QStringList{story, line, u"send: Send"_s} + side);
        user_.presses("leave");
        QTRY_COMPARE_WITH_TIMEOUT(user_.reads("message"), kLeft, User::kLongest);
        check_names({story, message + kLeft, back, u"status: Status"_s, u"tokens: Tokens"_s});

        // A turn that waits, with another line typed.
        open_scene(kGame, u"scenes/tests/put_back_turn.toml"_s);
        user_.sends(u"I climb to the lamp in the dark."_s);
        QTRY_VERIFY_WITH_TIMEOUT(user_.can_use("retry"), User::kLongest);
        user_.types("line", u"I go down."_s);
        check_names(QStringList{story, line, u"send: Send, and drop the waiting turn"_s,
                                u"retry: Try again"_s}
                    + side);

        // During a turn, after leaving in the middle of it, and once it was stopped.
        launch.engine = qEnvironmentVariable("APP_HELD_ENGINE");
        open(launch);
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("tokens"), User::kLongest);
        user_.sends(u"I wait for ever."_s);
        QTRY_VERIFY_WITH_TIMEOUT(user_.reads("story").contains(u" holds this turn."_s),
                                 User::kLongest);
        check_names(QStringList{story, line} + side);
        user_.presses("leave");
        QTRY_VERIFY(user_.sees("stop"));
        check_names({story, line, u"stop: Stop at once"_s, u"status: Status"_s,
                     u"tokens: Tokens"_s});
        user_.presses("stop");
        QTRY_VERIFY_WITH_TIMEOUT(user_.sees("open_again"), User::kLongest);
        check_names({story, message + u"The engine was stopped."_s,
                     u"open_again: Open the save again"_s, back, u"status: Status"_s,
                     u"tokens: Tokens"_s});
    }
};

QTEST_MAIN(AcceptanceTest)
#include "acceptance_test.moc"
