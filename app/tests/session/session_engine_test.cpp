// app_session_engine: Session (core/session.hpp) against the program mythosline itself, on scripted
// test cases, with no network and no key. Each case is played by sending what its own turns say,
// and has to end on the state digest that `mythosline test` prints for it.
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>

#include "core/session.hpp"
#include "watch.hpp"

using namespace app;
using namespace Qt::StringLiterals;

namespace {

// What the front-end sends for one turn of a test case.
struct Step {
    enum class Kind { Say, Retry, Close };
    Kind kind = Kind::Say;
    QString line;
};

// The steps of the test case `path`, in order. It reads what the cases played here hold and no
// more: under each [[turn]], one line that begins `player = "`, `retry = true` or `close = true`.
QList<Step> read_steps(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    QList<Step> steps;
    int turns = 0;
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (const QByteArray& whole : lines) {
        const QByteArray line = whole.trimmed();
        if (line == "[[turn]]") {
            ++turns;
        } else if (line == "retry = true") {
            steps.append({Step::Kind::Retry, {}});
        } else if (line == "close = true") {
            steps.append({Step::Kind::Close, {}});
        } else if (line.startsWith("player = \"")) {
            // A TOML string in double quotes is written as JSON writes one, for what these hold.
            const QByteArray list = '[' + line.sliced(line.indexOf('"')) + ']';
            steps.append({Step::Kind::Say, QJsonDocument::fromJson(list).array()[0].toString()});
        }
    }
    if (steps.isEmpty() || steps.size() != turns) qFatal("cannot follow %s", qPrintable(path));
    return steps;
}

bool send(Session& session, const Step& step) {
    switch (step.kind) {
        case Step::Kind::Say:
            return session.say(step.line);
        case Step::Kind::Retry:
            return session.retry();
        case Step::Kind::Close:
            return session.close();
    }
    return false;
}

// The dice of each of an entry's actions, in order, as text.
QStringList dice(const Entry& entry) {
    QStringList list;
    for (const Item& item : entry.items) {
        for (const Roll& roll : item.rolls) {
            QStringList faces;
            for (const qint64 face : roll.dice) faces << QString::number(face);
            list << u"%1 d%2 %3: %4"_s.arg(item.name).arg(roll.sides)
                        .arg(roll.tag, faces.join(u' '));
        }
    }
    return list;
}

using Values = QMap<QString, QJsonObject>;

}  // namespace

class EngineTest : public QObject {
    Q_OBJECT

private:
    QString engine_ = qEnvironmentVariable("APP_ENGINE");
    QString examples_ = qEnvironmentVariable("APP_EXAMPLES");
    QString fixture_ = qEnvironmentVariable("APP_TEST_DATA") + u"/lamplighter"_s;
    QString work_ = qEnvironmentVariable("APP_TEST_WORK");
    QHash<QString, QString> digests_;  // by the test case's path

    QString place(const QString& experience) const {
        return experience == u"lamplighter"_s ? fixture_ : examples_ + u'/' + experience;
    }
    void read_digests(const QString& experience);
    SessionOptions scripted(const QString& experience, const QString& test_case) const;

private Q_SLOTS:
    void initTestCase();
    void init();
    void a_test_case_data();
    void a_test_case();
    void a_turn_put_back_data();
    void a_turn_put_back();
    void an_experience_with_a_mistake();
    void a_test_case_that_is_not_there();
    void a_save_that_is_open();
};

// Runs `mythosline test` on the experience, and keeps the digest it prints for each of its cases.
void EngineTest::read_digests(const QString& experience) {
    QProcess program;
    program.start(engine_, {u"test"_s, place(experience)});
    QTRY_COMPARE_WITH_TIMEOUT(program.state(), QProcess::NotRunning, 30000);
    const QString printed = QString::fromUtf8(program.readAllStandardOutput());
    QVERIFY2(program.exitStatus() == QProcess::NormalExit && program.exitCode() == 0,
             qPrintable(printed + program.errorString()));
    static const QRegularExpression pass(u"^PASS (\\S+) \\(state ([0-9a-f]{16})\\)\\r?$"_s,
                                         QRegularExpression::MultilineOption);
    for (auto it = pass.globalMatch(printed); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        digests_[place(experience) + u'/' + match.captured(1)] = match.captured(2);
    }
}

SessionOptions EngineTest::scripted(const QString& experience, const QString& test_case) const {
    SessionOptions options;
    options.engine = engine_;
    options.experience = place(experience);
    options.scripted = place(experience) + u'/' + test_case;
    return options;
}

void EngineTest::initTestCase() {
    qunsetenv("ANTHROPIC_API_KEY");
    for (const QString& experience : {u"v5_sample"_s, u"v5_starter"_s, u"lamplighter"_s}) {
        read_digests(experience);
        if (QTest::currentTestFailed()) return;
    }
}

void EngineTest::init() {
    QTest::failOnWarning(QRegularExpression(u"."_s));
}

void EngineTest::a_test_case_data() {
    QTest::addColumn<QString>("experience");
    QTest::addColumn<QString>("test_case");
    QTest::addColumn<QString>("how");
    QTest::newRow("gate_guard") << u"v5_sample"_s << u"scenes/tests/gate_guard.toml"_s << u"Left"_s;
    QTest::newRow("served") << u"v5_starter"_s << u"scenes/tests/served.toml"_s << u"Closed"_s;
    QTest::newRow("night") << u"lamplighter"_s << u"scenes/tests/night.toml"_s << u"Closed"_s;
    QTest::newRow("put_back_turn")
        << u"lamplighter"_s << u"scenes/tests/put_back_turn.toml"_s << u"Left"_s;
    QTest::newRow("put_back_opening")
        << u"lamplighter"_s << u"scenes/tests/put_back_opening.toml"_s << u"Left"_s;
    QTest::newRow("put_back_closing")
        << u"lamplighter"_s << u"scenes/tests/put_back_closing.toml"_s << u"Closed"_s;
}

void EngineTest::a_test_case() {
    QFETCH(QString, experience);
    QFETCH(QString, test_case);
    QFETCH(QString, how);
    const SessionOptions options = scripted(experience, test_case);
    const QList<Step> steps = read_steps(options.scripted);
    const QString expected = digests_.value(options.scripted);
    QVERIFY(!expected.isEmpty());

    Session session;
    Watch watch(session);
    session.start(options);
    for (const Step& step : steps) {
        const bool again = step.kind == Step::Kind::Retry;
        QCOMPARE(watch.reach(again ? State::TurnWaits : State::WaitingForLine), QString());
        QVERIFY(send(session, step));
        QCOMPARE(session.table().state, State::Playing);
    }
    // A closing ends the session by itself; after any other turn, the user leaves.
    if (how == u"Left"_s) {
        QCOMPARE(watch.reach(State::WaitingForLine), QString());
        session.leave();
    }
    QCOMPARE(watch.end(), how);
    QCOMPARE(session.table().digest, expected);
    qInfo("%s ends on %s", qPrintable(test_case), qPrintable(session.table().digest));

    QCOMPARE(watch.endings[0].problems, QString());
    QVERIFY(watch.refusals.isEmpty());
    QCOMPARE(watch.empty_changes, 0);
    const Table& table = session.table();
    QVERIFY(!table.experience.isEmpty());
    QCOMPARE(table.players.size(), 1);
    QVERIFY(table.values.contains(table.players[0]));
    for (const Entry& entry : table.story) {
        QCOMPARE(entry.status, Entry::Status::Played);
        QVERIFY(entry.turn.has_value());
        // One narration, and whole.
        int narrations = 0;
        for (const Item& item : entry.items) {
            QCOMPARE(item.reply, 0);
            if (item.kind == Item::Kind::Narration) ++narrations;
        }
        QCOMPARE(narrations, 1);
    }
}

void EngineTest::a_turn_put_back_data() {
    QTest::addColumn<QString>("test_case");
    QTest::addColumn<int>("put_back");  // how many turns of it are
    QTest::newRow("a turn, twice") << u"scenes/tests/put_back_turn.toml"_s << 2;
    QTest::newRow("the opening") << u"scenes/tests/put_back_opening.toml"_s << 1;
    QTest::newRow("the closing") << u"scenes/tests/put_back_closing.toml"_s << 1;
}

void EngineTest::a_turn_put_back() {
    QFETCH(QString, test_case);
    QFETCH(int, put_back);
    const SessionOptions options = scripted(u"lamplighter"_s, test_case);
    const QList<Step> steps = read_steps(options.scripted);

    Session session;
    Watch watch(session);
    const Table& table = session.table();
    // The values as they stood when the last turn began: they are kept whenever none is being
    // played, which for the opening is after `state` and before `opening`.
    Values before;
    bool begun = false;
    connect(&session, &Session::changed, this, [&](const Change&) {
        const bool playing =
            !table.story.isEmpty() && table.story.last().status != Entry::Status::Played;
        if (!playing) before = table.values;
        begun = begun || playing;
    });
    session.start(options);
    int seen = 0;
    for (const Step& step : steps) {
        if (step.kind != Step::Kind::Retry) {
            QCOMPARE(watch.reach(State::WaitingForLine), QString());
            QVERIFY(send(session, step));
            continue;
        }
        QCOMPARE(watch.reach(State::TurnWaits), QString());
        ++seen;
        const Entry waits = table.story.last();
        QCOMPARE(waits.status, Entry::Status::PutBack);
        QCOMPARE(waits.items.last().kind, Item::Kind::Notice);
        QCOMPARE(waits.items.last().name, u"model_unreachable"_s);
        // The fresh `state` comes just after the turn's end.
        QVERIFY(!before.isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(table.values == before, 30000);
        QCOMPARE(allowed(table).say, waits.kind != Entry::Kind::Opening);

        const auto entries = table.story.size();
        QVERIFY(session.retry());
        QVERIFY(QTest::qWaitFor(
            [&] { return table.story.last().status == Entry::Status::Played; }, 30000));
        QCOMPARE(table.story.size(), entries);
        const Entry& played = table.story.last();
        QCOMPARE(played.kind, waits.kind);
        QCOMPARE(played.line, waits.line);
        QCOMPARE(played.turn, waits.turn);
        QCOMPARE(dice(played), dice(waits));
        // The closing rolls none, and the other two one each.
        QCOMPARE(dice(played).size(), waits.kind == Entry::Kind::Closing ? 0 : 1);
        qInfo("the same dice: %s", qPrintable(dice(played).join(u", "_s)));
    }
    QVERIFY(begun);
    QCOMPARE(seen, put_back);
}

void EngineTest::an_experience_with_a_mistake() {
    // A copy of the fixture, in a directory with a space and a letter beyond ASCII in its name.
    const QString copy = work_ + u"/a café"_s;
    for (QDirIterator it(fixture_, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        const QString from = it.next();
        const QString to = copy + from.sliced(fixture_.size());
        QVERIFY(QDir().mkpath(QFileInfo(to).path()));
        QVERIFY(QFile::copy(from, to));
    }
    SessionOptions options;
    options.engine = engine_;
    options.experience = copy;
    options.scripted = copy + u"/scenes/tests/night.toml"_s;
    Session session;
    Watch watch(session);
    session.start(options);
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);

    const QString broken = copy + u"/scenes/tower.toml"_s;
    QVERIFY(QFile::remove(broken));
    QFile file(broken);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("title = \"The lamp room\"\nlit = 7\n") > 0);
    file.close();
    watch.endings.clear();
    session.start(options);
    QCOMPARE(watch.end(), u"NotStarted"_s);
    const Ending& how = watch.endings[0];
    QCOMPARE(how.reason, u"experience"_s);
    QVERIFY(!how.text.isEmpty());
    QVERIFY2(how.problems.contains(u"scenes/tower.toml:2:"_s), qPrintable(how.problems));
    // The last line there is the same sentence as `text`.
    QCOMPARE(how.problems.trimmed().split(u'\n').last(), how.text);
}

void EngineTest::a_test_case_that_is_not_there() {
    Session session;
    Watch watch(session);
    session.start(scripted(u"lamplighter"_s, u"scenes/tests/no_such.toml"_s));
    QCOMPARE(watch.end(), u"NotStarted"_s);
    QCOMPARE(watch.endings[0].reason, u"test_case"_s);
}

void EngineTest::a_save_that_is_open() {
    // The one test with a key, a false one, since the engine asks for one before it opens a save.
    // It is never used: this game has no opening, and no line is sent, so no model is called.
    qputenv("ANTHROPIC_API_KEY", "sk-ant-no-such-key-0123456789");
    SessionOptions options;
    options.engine = engine_;
    options.experience = place(u"v5_sample"_s);
    options.save = work_ + u"/a save"_s;
    Session first;
    Watch watch(first);
    first.start(options);
    const QString instead = watch.reach(State::WaitingForLine);
    Session second;
    Watch other(second);
    if (instead.isEmpty()) second.start(options);
    qunsetenv("ANTHROPIC_API_KEY");
    if (!instead.isEmpty() && !watch.endings.isEmpty() && watch.endings[0].reason == u"other"_s
        && watch.endings[0].text.contains(u"Anthropic backend"_s)) {
        QSKIP("the engine was built without its Anthropic backend");
    }
    QCOMPARE(instead, QString());

    QCOMPARE(other.end(), u"NotStarted"_s);
    QCOMPARE(other.endings[0].reason, u"save_open"_s);
    QVERIFY(!other.endings[0].text.isEmpty());

    // The first plays on, and once it has been left the save can be opened.
    QCOMPARE(first.table().state, State::WaitingForLine);
    const QString digest = first.table().digest;
    first.leave();
    QCOMPARE(watch.end(), u"Left"_s);
    qputenv("ANTHROPIC_API_KEY", "sk-ant-no-such-key-0123456789");
    second.reopen();
    const QString still = other.reach(State::WaitingForLine);
    qunsetenv("ANTHROPIC_API_KEY");
    QCOMPARE(still, QString());
    QVERIFY(second.table().continued);
    QCOMPARE(second.table().digest, digest);
}

QTEST_GUILESS_MAIN(EngineTest)
#include "session_engine_test.moc"
