// app_memory: the most memory that a process with the app's window has held, printed for the window
// alone, after a scene, and after 200 turns more (BRIEF-AP1-05, choice 4). It fails only if it
// cannot measure: the app has no limit yet. The engine is a process of its own, with a budget of
// its own (DESIGN.md, section 3), and is not counted.
//
// The windows here are on Qt's offscreen display. On a real one the system's own parts for drawing
// come on top.
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QTest>

#include "core/session.hpp"
#include "core/table.hpp"
#include "user.hpp"

#ifdef _WIN32
#include <windows.h>
// After it, as it needs its types.
#include <psapi.h>
#endif

using namespace Qt::StringLiterals;

namespace {

constexpr int kTurns = 200;
constexpr int kPage = 2800;  // letters

// The most memory this process has held so far, in bytes; 0 if the system does not say.
qint64 most_memory() {
#ifdef _WIN32
    // K32GetProcessMemoryInfo is kernel32's own, so no psapi library is linked.
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0;
    return static_cast<qint64>(counters.PeakWorkingSetSize);
#else
    QFile status(u"/proc/self/status"_s);
    if (!status.open(QIODevice::ReadOnly)) return 0;
    const QList<QByteArray> lines = status.readAll().split('\n');
    for (const QByteArray& line : lines) {  // "VmHWM:     51234 kB"
        if (!line.startsWith("VmHWM:")) continue;
        return line.sliced(6).trimmed().split(' ').first().toLongLong() * 1024;
    }
    return 0;
#endif
}

QString in_mb(qint64 bytes) {
    return QString::number(static_cast<double>(bytes) / (1024 * 1024), 'f', 1);
}

// A turn with a page of narration, no two the same, and one roll.
app::Entry long_turn(int number) {
    app::Entry turn;
    turn.status = app::Entry::Status::Played;
    turn.turn = number;
    turn.player = u"character.keeper"_s;
    turn.line = u"I climb to the lamp for the %1th time."_s.arg(number);
    app::Item climb;
    climb.kind = app::Item::Kind::Action;
    climb.name = u"action.climb"_s;
    climb.args = {{u"difficulty"_s, 12}};
    climb.result = QJsonObject{{u"passed"_s, true}, {u"rolled"_s, 17}};
    climb.rolls = {{20, u"climb"_s, {17}}};
    app::Item narration;
    for (int step = 1; narration.text.size() < kPage; ++step) {
        narration.text += u"Step %1 of night %2 is worn in the middle, and the sea is loud. "_s
                              .arg(step).arg(number);
        if (step % 12 == 0) narration.text += u'\n';
    }
    turn.items = {climb, narration};
    return turn;
}

}  // namespace

class MemoryTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void the_most_memory_held() {
        const QString work = qEnvironmentVariable("APP_TEST_WORK");
        const QString game = qEnvironmentVariable("APP_EXAMPLES") + u"/v5_sample"_s;
        const QString test_case = game + u"/scenes/tests/gate_guard.toml"_s;
        QVERIFY(!work.isEmpty());
        qunsetenv("ANTHROPIC_API_KEY");
        User user;
        app::Launch launch;
        launch.engine = qEnvironmentVariable("APP_ENGINE");
        user.open(launch, work + u"/app.ini"_s);
        const qint64 alone = most_memory();

        launch.experience = game;
        launch.scripted = test_case;
        user.open(launch, work + u"/app.ini"_s);
        QTRY_VERIFY_WITH_TIMEOUT(user.sees("story"), User::kLongest);
        const Turn turn = read_scene(test_case).turns.first();
        user.sends(turn.line);
        QTRY_VERIFY_WITH_TIMEOUT(user.reads("story").contains(turn.narration), User::kLongest);
        user.presses("leave");
        QTRY_VERIFY_WITH_TIMEOUT(user.sees("back_to_start"), User::kLongest);
        const qint64 scene = most_memory();

        // Told to the Play screen as a session tells it, a turn at a time, and drawn.
        app::Session& session = user.window()->session();
        auto& story = const_cast<app::Table&>(session.table()).story;
        for (int i = 0; i < kTurns; ++i) {
            story.append(long_turn(i + 2));
            Q_EMIT session.changed({.story_from = story.size() - 1});
            QCoreApplication::processEvents();
        }
        const qsizetype letters = user.reads("story").size();
        QVERIFY(letters > kTurns * kPage);
        const qint64 long_story = most_memory();

        QVERIFY(alone > 0 && scene > 0 && long_story > 0);
        qInfo("Qt %s, on the %s display. The most memory held, in MB of 1,048,576 bytes:",
              qVersion(), qPrintable(QGuiApplication::platformName()));
        qInfo("  %s with the window alone", qPrintable(in_mb(alone)));
        qInfo("  %s after a scene", qPrintable(in_mb(scene)));
        qInfo("  %s after %d turns more, of about a page each (%lld letters)",
              qPrintable(in_mb(long_story)), kTurns, static_cast<long long>(letters));
    }
};

QTEST_MAIN(MemoryTest)
#include "memory_test.moc"
