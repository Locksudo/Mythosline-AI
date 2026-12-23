// app_session: Session (core/session.hpp) against a stand-in for the engine, which plays its part
// from a script that each test writes (fake_engine.cpp says how).
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QTest>
#include <memory>

#include "core/session.hpp"
#include "watch.hpp"

using namespace app;
using namespace Qt::StringLiterals;

namespace {

using Script = QByteArrayList;

const QByteArray kReady =
    R"(< {"type":"ready","viewer":"character.ash","protocol":3,"experience":"The Mill",)"
    R"("players":["character.ash"],"budget":{"used":0,"ceiling":50000,"spent":false,"total":0},)"
    R"("digest":"00aa","turn":0,"opening":false,"waiting":null,"status":[]})";
const QByteArray kOpeningReady =
    QByteArray(kReady).replace(R"("opening":false)", R"("opening":true)");
const QByteArray kState = R"(< {"type":"state","viewer":"character.ash","entities":{}})";

const QString kLine = u"I wait by the door."_s;
const QByteArray kSent = R"(> {"text":"I wait by the door.","type":"turn"})";
const QByteArray kStart =
    R"(< {"type":"turn_start","viewer":"character.ash","turn":1,"player":"character.ash",)"
    R"("text":"I wait by the door."})";
const QByteArray kText = R"(< {"type":"text","viewer":"character.ash","reply":1,"text":"Rain."})";
const QByteArray kTurnEnd =
    R"(< {"type":"turn_end","viewer":"character.ash","turn":1,"narration":"Rain.",)"
    R"("digest":"00bb"})";
const QByteArray kPutBack =
    R"(< {"type":"turn_end","viewer":"character.ash","turn":1,"narration":"","put_back":true})";
const QByteArray kRetry = R"(> {"type":"retry"})";
const QByteArray kClose = R"(> {"type":"close"})";
const QByteArray kRefused = R"(< {"type":"error","kind":"bad_message","text":"Not that line."})";

QByteArray failed(const QByteArray& reason) {
    const QByteArray error = R"(< {"type":"error","kind":"failed","text":"It could not go on."})";
    if (reason.isEmpty()) return error;
    return error.chopped(1) + R"(,"reason":")" + reason + R"("})";
}

QByteArray read_file(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : "cannot read " + path.toUtf8();
}

}  // namespace

class SessionTest : public QObject {
    Q_OBJECT

private:
    QString work_;    // this test function's own directory
    QString script_;  // the script in it

    void write_script(const Script& lines) {
        QFile file(script_);
        if (!file.open(QIODevice::WriteOnly) || file.write(lines.join('\n') + '\n') < 0) {
            qFatal("cannot write %s", qPrintable(script_));
        }
    }

    // A session with a save, whose engine plays `lines`.
    SessionOptions playing(const Script& lines) {
        write_script(lines);
        SessionOptions options;
        options.engine = qEnvironmentVariable("APP_FAKE_ENGINE");
        options.experience = script_;
        options.save = work_ + u"/a save"_s;
        return options;
    }

private Q_SLOTS:
    void initTestCase();
    void init();

    void arguments_data();
    void arguments();
    void a_whole_session();
    void lines_in_pieces();
    void a_long_line();
    void what_it_will_not_send();
    void a_refusal_data();
    void a_refusal();
    void it_cannot_start_data();
    void it_cannot_start();
    void how_it_ends_data();
    void how_it_ends();
    void leaving_during_a_turn_data();
    void leaving_during_a_turn();
    void leaving_while_it_starts();
    void stopping_during_a_turn();
    void reopening_with_a_higher_ceiling();
    void reopening_with_a_turn_that_waits();
    void reopening_after_it_died();
    void when_it_will_not_reopen();
    void stopping_while_it_is_left_to_reopen();
    void a_program_that_is_not_there_data();
    void a_program_that_is_not_there();
    void starting_again();
    void calls_from_its_own_signals();
    void the_log();
    void the_key();
    void destroying_it();
};

void SessionTest::initTestCase() {
    QVERIFY(!qEnvironmentVariableIsEmpty("APP_FAKE_ENGINE"));
    QVERIFY(!qEnvironmentVariableIsEmpty("APP_TEST_WORK"));
}

void SessionTest::init() {
    static int number = 0;
    // Qt warns of a process that is destroyed while it runs, and of much else that is a mistake.
    QTest::failOnWarning(QRegularExpression(u"."_s));
    work_ = qEnvironmentVariable("APP_TEST_WORK") + u"/%1 %2"_s.arg(++number).arg(
                QString::fromLatin1(QTest::currentTestFunction()));
    script_ = work_ + u"/script.txt"_s;
    QVERIFY(QDir().mkpath(work_));
}

// ---- Starting, and what passes between them ----

void SessionTest::arguments_data() {
    QTest::addColumn<bool>("scripted");
    QTest::addColumn<bool>("ceiling");
    QTest::newRow("a save") << false << false;
    QTest::newRow("a save and a ceiling") << false << true;
    QTest::newRow("a test case") << true << false;
    QTest::newRow("a test case and a ceiling") << true << true;
}

void SessionTest::arguments() {
    QFETCH(bool, scripted);
    QFETCH(bool, ceiling);
    const QString place = work_ + (scripted ? u"/a case.toml"_s : u"/a save"_s);
    Script script{
        ceiling ? "args 6" : "args 4",
        "arg 1 serve",
        "arg 2 " + script_.toUtf8(),
        scripted ? "arg 3 --scripted" : "arg 3 --save",
        "arg 4 " + place.toUtf8(),
    };
    if (ceiling) script << "arg 5 --session-tokens" << "arg 6 9007199254740993";
    SessionOptions options = playing(script << kReady << "end");
    options.save = scripted ? QString() : place;
    options.scripted = scripted ? place : QString();
    if (ceiling) options.session_tokens = 9007199254740993;

    Session session;
    Watch watch(session);
    session.start(options);
    QCOMPARE(session.table().state, State::Starting);
    QCOMPARE(session.options().experience, script_);
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().experience, u"The Mill"_s);
    session.leave();
    QCOMPARE(session.table().state, State::Finishing);
    QCOMPARE(watch.end(), u"Left"_s);
    QCOMPARE(watch.state_at_end, State::Ended);
    QCOMPARE(watch.empty_changes, 0);
}

void SessionTest::a_whole_session() {
    Session session;
    Watch watch(session);
    session.start(playing({
        kOpeningReady, kState,
        R"(< {"type":"opening","viewer":"character.ash","turn":1})", kText, kTurnEnd,
        kSent, kStart, kText, kPutBack, kState,
        kRetry, kStart, kText, kTurnEnd,
        kClose, R"(< {"type":"closing","turn":3})", kText, kPutBack, kState,
        kClose, R"(< {"type":"closing","turn":3})", kText, kTurnEnd,
        "! Model use: 9 calls", "exit 0",
    }));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().story.size(), 1);
    QVERIFY(session.say(kLine));
    QCOMPARE(session.table().state, State::Playing);
    QCOMPARE(watch.reach(State::TurnWaits), QString());
    QVERIFY(session.retry());
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().story.size(), 2);
    QVERIFY(session.close());
    QCOMPARE(watch.reach(State::TurnWaits), QString());
    QVERIFY(session.close());
    QCOMPARE(watch.end(), u"Closed"_s);
    QCOMPARE(watch.endings.size(), 1);
    QCOMPARE(watch.endings[0].problems.trimmed(), u"Model use: 9 calls"_s);
    QVERIFY(watch.endings[0].text.isEmpty());
    QCOMPARE(session.table().story.size(), 3);
    for (const Entry& entry : session.table().story) {
        QCOMPARE(entry.status, Entry::Status::Played);
        QCOMPARE(entry.items.size(), 1);
        QCOMPARE(entry.items[0].text, u"Rain."_s);
    }
    QCOMPARE(session.table().digest, u"00bb"_s);
    QCOMPARE(watch.empty_changes, 0);
}

void SessionTest::lines_in_pieces() {
    // The first line is cut in the middle of a word, and then of a letter of two bytes. Whether the
    // pieces come one by one is up to the system; the waits make it likely, and either must do.
    Session session;
    Watch watch(session);
    session.start(playing({
        R"(<- {"type":"rea)", "sleep 30", "<- dy\",\"experience\":\"The Caf\xC3", "sleep 30",
        "< \xA9\"}", "< not JSON", "< [1,2]", "< ",
        kSent, "<+ " + kStart.mid(2), "<+ " + kText.mid(2), "<+ " + kText.mid(2), kTurnEnd, "end",
    }));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().experience, u"The Café"_s);
    int changes = 0;
    connect(&session, &Session::changed, this, [&changes] { ++changes; });
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(changes, 5);  // what was sent, and the four lines that came in one piece
    QCOMPARE(session.table().story[0].items.size(), 1);
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
}

void SessionTest::a_long_line() {
    // More than any pipe holds, so it cannot come in one piece.
    const QByteArray words = QByteArray("rain on the mill, ").repeated(60000).first(1024 * 1024);
    Session session;
    Watch watch(session);
    session.start(playing({
        kReady, R"(> {"text":")" + words + R"(","type":"turn"})", kStart,
        R"(< {"type":"turn_end","narration":")" + words + R"("})", "end",
    }));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(QString::fromLatin1(words)));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.table().story[0].items[0].text == QLatin1StringView(words));
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
}

void SessionTest::what_it_will_not_send() {
    Session session;
    Watch watch(session);
    QVERIFY(!session.say(kLine));
    QVERIFY(!session.retry());
    QVERIFY(!session.close());
    session.leave();
    session.stop();
    session.reopen();
    QCOMPARE(session.table().state, State::NotRunning);

    // `end` fails if anything was sent before the input was closed.
    session.start(playing({kReady, kSent, kStart, kTurnEnd, "end"}));
    QVERIFY(!session.say(kLine));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(!session.say(QString()));
    QVERIFY(!session.say(u" \t "_s));
    QVERIFY(!session.retry());
    QCOMPARE(session.table().state, State::WaitingForLine);
    QVERIFY(session.say(kLine));
    QVERIFY(!session.say(kLine));
    QVERIFY(!session.close());
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    session.leave();
    QVERIFY(!session.say(kLine));
    QVERIFY(!session.close());
    QCOMPARE(watch.end(), u"Left"_s);
    QVERIFY(!session.say(kLine));
    QVERIFY(watch.refusals.isEmpty());
}

void SessionTest::a_refusal_data() {
    QTest::addColumn<bool>("waits");
    QTest::newRow("where a line is waited for") << false;
    QTest::newRow("where a turn waits") << true;
}

void SessionTest::a_refusal() {
    QFETCH(bool, waits);
    Script script{kReady};
    if (waits) script << kSent << kStart << kPutBack;
    script << R"(> {"text":"  I \"knock\".\n","type":"turn"})" << kRefused
           << (waits ? kRetry : kClose) << kRefused << "end";
    const State before = waits ? State::TurnWaits : State::WaitingForLine;

    Session session;
    Watch watch(session);
    session.start(playing(script));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    if (waits) QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(before), QString());
    const auto entries = session.table().story.size();

    const QString line = u"  I \"knock\".\n"_s;
    QVERIFY(session.say(line));
    QCOMPARE(session.table().state, State::Playing);
    QCOMPARE(watch.reach(before), QString());
    QCOMPARE(watch.refusals.size(), 1);
    QCOMPARE(watch.refusals[0].text, u"Not that line."_s);
    QCOMPARE(watch.refusals[0].line, line);
    QCOMPARE(session.table().story.size(), entries);

    QVERIFY(waits ? session.retry() : session.close());
    QCOMPARE(watch.reach(before), QString());
    QCOMPARE(watch.refusals.size(), 2);
    QCOMPARE(watch.refusals[1].line, QString());
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
}

// ---- How a run ends ----

void SessionTest::it_cannot_start_data() {
    QTest::addColumn<QByteArray>("reason");
    // Every reason of the engine's section 15, and one of tomorrow.
    for (const char* const reason :
         {"experience", "experience_changed", "save_older", "save_newer", "save_open",
          "save_unreadable", "no_key", "test_case", "other", "the_tide"}) {
        QTest::newRow(reason) << QByteArray(reason);
    }
    QTest::newRow("no reason at all") << QByteArray();
}

void SessionTest::it_cannot_start() {
    QFETCH(QByteArray, reason);
    Session session;
    Watch watch(session);
    session.start(playing({
        "! scenes/mill.toml:3:1: error: no such value", "! It could not go on.", failed(reason),
        "exit 1",
    }));
    QCOMPARE(watch.end(), u"NotStarted"_s);
    QCOMPARE(watch.endings[0].reason, QString::fromLatin1(reason));
    QCOMPARE(watch.endings[0].text, u"It could not go on."_s);
    QCOMPARE(watch.endings[0].problems,
             u"scenes/mill.toml:3:1: error: no such value\nIt could not go on.\n"_s);
    QCOMPARE(watch.state_at_end, State::Ended);
}

void SessionTest::how_it_ends_data() {
    QTest::addColumn<Script>("script");
    QTest::addColumn<bool>("speaks");       // the test says a line, and `script` reads it
    QTest::addColumn<QString>("how");
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("problems");
    QTest::addColumn<int>("status");        // of the only entry; -1: there is none

    const int played = static_cast<int>(Entry::Status::Played);
    const int cut_off = static_cast<int>(Entry::Status::CutOff);
    const QByteArray no_turn = R"(< {"type":"closing","viewer":"character.ash","turn":null})";
    QTest::newRow("a closing with a turn")
        << Script{kReady, R"(< {"type":"closing","turn":1})", kText, kTurnEnd}
        << false << u"Closed"_s << QString() << QString() << played;
    QTest::newRow("a closing with no turn")
        << Script{kReady, no_turn} << false << u"Closed"_s << QString() << QString() << played;
    QTest::newRow("a closing, then a fault")
        << Script{kReady, no_turn, "exit 1"}
        << false << u"Died"_s << QString() << QString() << played;
    QTest::newRow("a failure between turns")
        << Script{kReady, "! The save is full.", failed(""), "exit 1"}
        << false << u"Failed"_s << u"It could not go on."_s << u"The save is full.\n"_s << -1;
    QTest::newRow("a failure during a turn")
        << Script{kReady, kSent, kStart, kText, failed("other"), "exit 1"}
        << true << u"Failed"_s << u"It could not go on."_s << QString() << cut_off;
    QTest::newRow("without a word")
        << Script{"exit 0"} << false << u"Died"_s << QString() << QString() << -1;
    QTest::newRow("before it was ready, with a mistake on the command line")
        << Script{"! usage: ...", "exit 2"}
        << false << u"Died"_s << QString() << u"usage: ...\n"_s << -1;
    QTest::newRow("between turns")
        << Script{kReady, "exit 0"} << false << u"Died"_s << QString() << QString() << -1;
    QTest::newRow("during a turn")
        << Script{kReady, kSent, kStart, kText, "! Oh.", "exit 139"}
        << true << u"Died"_s << QString() << u"Oh.\n"_s << cut_off;
    QTest::newRow("in the middle of a line")
        << Script{kReady, kSent, kStart, kText, "<- " + kTurnEnd.mid(2)}
        << true << u"Died"_s << QString() << QString() << cut_off;
    QTest::newRow("some time after it closed its output")
        << Script{kReady, kSent, kStart, kText, "close", "sleep 100", "exit 1"}
        << true << u"Died"_s << QString() << QString() << cut_off;
}

void SessionTest::how_it_ends() {
    QFETCH(Script, script);
    QFETCH(bool, speaks);
    QFETCH(QString, how);
    QFETCH(QString, text);
    QFETCH(QString, problems);
    QFETCH(int, status);
    Session session;
    Watch watch(session);
    session.start(playing(script));
    if (speaks) {
        QCOMPARE(watch.reach(State::WaitingForLine), QString());
        QVERIFY(session.say(kLine));
    }
    QCOMPARE(watch.end(), how);
    QCOMPARE(watch.endings.size(), 1);
    QCOMPARE(watch.endings[0].reason, QString());
    QCOMPARE(watch.endings[0].text, text);
    QCOMPARE(watch.endings[0].problems, problems);
    QCOMPARE(watch.state_at_end, State::Ended);
    QCOMPARE(session.table().story.size(), status < 0 ? 0 : 1);
    if (status < 0) return;
    const Entry& entry = session.table().story[0];
    QCOMPARE(static_cast<int>(entry.status), status);
    if (speaks) {
        QCOMPARE(session.table().digest, u"00aa"_s);  // that of `ready`: no turn has ended
        QCOMPARE(entry.line, kLine);
        QCOMPARE(entry.items.size(), 1);
        QCOMPARE(entry.items[0].text, u"Rain."_s);
    }
}

void SessionTest::leaving_during_a_turn_data() {
    QTest::addColumn<bool>("closing");
    QTest::addColumn<QString>("how");
    QTest::newRow("a turn") << false << u"Left"_s;
    QTest::newRow("the closing") << true << u"Closed"_s;
}

void SessionTest::leaving_during_a_turn() {
    QFETCH(bool, closing);
    QFETCH(QString, how);
    // The stand-in ends the turn only once its input is closed.
    Session session;
    Watch watch(session);
    session.start(playing({
        kReady, closing ? kClose : kSent, closing ? R"(< {"type":"closing","turn":1})" : kStart,
        "end", kText, kTurnEnd,
    }));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(closing ? session.close() : session.say(kLine));
    QVERIFY(QTest::qWaitFor([&session] { return !session.table().story.isEmpty(); }, 30000));
    session.leave();
    QCOMPARE(session.table().state, State::Finishing);
    session.leave();  // again does nothing
    QCOMPARE(watch.end(), how);
    QCOMPARE(session.table().story[0].status, Entry::Status::Played);
    QCOMPARE(session.table().story[0].items[0].text, u"Rain."_s);
    QCOMPARE(session.table().digest, u"00bb"_s);
}

void SessionTest::leaving_while_it_starts() {
    Session session;
    Watch watch(session);
    session.start(playing({"wait"}));
    session.leave();
    QVERIFY(watch.endings.isEmpty());
    QCOMPARE(watch.end(), u"Stopped"_s);
    QCOMPARE(watch.state_at_end, State::Ended);
}

void SessionTest::stopping_during_a_turn() {
    Session session;
    Watch watch(session);
    session.start(playing({"! One moment.", kReady, kSent, kStart, kText, "wait"}));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(kLine));
    const Table& table = session.table();
    QVERIFY(QTest::qWaitFor(
        [&table] { return !table.story.isEmpty() && !table.story[0].items.isEmpty(); }, 30000));
    // The user leaves first, finds that it takes too long, and stops it.
    session.leave();
    QCOMPARE(table.state, State::Finishing);
    session.stop();
    QVERIFY(watch.endings.isEmpty());
    QCOMPARE(watch.end(), u"Stopped"_s);
    QCOMPARE(watch.endings[0].problems, u"One moment.\n"_s);
    QCOMPARE(table.story[0].status, Entry::Status::CutOff);
    QCOMPARE(table.story[0].items[0].text, u"Rain."_s);
    session.stop();  // after the end does nothing
    QCOMPARE(watch.endings.size(), 1);
}

// ---- Starting again ----

void SessionTest::reopening_with_a_higher_ceiling() {
    Session session;
    Watch watch(session);
    session.start(playing({
        "args 4", kReady, kSent, kStart,
        R"(< {"type":"turn_end","budget":{"used":50001,"ceiling":50000,"spent":true}})",
        "end",
    }));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(!allowed(session.table()).say);

    write_script({
        "args 6", "arg 3 --save", "arg 4 " + session.options().save.toUtf8(),
        "arg 5 --session-tokens", "arg 6 100000",
        QByteArray(kReady).replace("50000", "100000").replace(R"("turn":0)", R"("continued":true)"),
        kState, kSent, QByteArray(kStart).replace(R"("turn":1)", R"("turn":2)"), kTurnEnd, "end",
    });
    session.reopen(100000);
    QCOMPARE(session.table().state, State::Finishing);
    QCOMPARE(watch.reach(State::Starting), QString());
    QCOMPARE(session.table().story.size(), 1);
    QCOMPARE(session.table().budget.used, 0);
    QCOMPARE(session.table().digest, QString());
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.options().session_tokens, std::optional<qint64>(100000));
    QCOMPARE(session.table().budget.ceiling, std::optional<qint64>(100000));
    QVERIFY(session.table().continued);
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().story.size(), 2);
    QVERIFY(watch.endings.isEmpty());
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
    QCOMPARE(watch.endings.size(), 1);

    // The ceiling stays for the next time.
    session.reopen();
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.options().session_tokens, std::optional<qint64>(100000));
}

void SessionTest::reopening_with_a_turn_that_waits() {
    Session session;
    Watch watch(session);
    session.start(playing({kReady, kSent, kStart, kText, kPutBack, "end"}));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(State::TurnWaits), QString());

    write_script({
        QByteArray(kReady).replace(
            R"("waiting":null)",
            R"("waiting":{"kind":"turn","player":"character.ash","text":"I wait by the door."})"),
        kState, kRetry, kStart, kText, kTurnEnd, "end",
    });
    session.reopen();
    QCOMPARE(watch.reach(State::Starting), QString());
    QCOMPARE(watch.reach(State::TurnWaits), QString());
    QCOMPARE(session.table().story.size(), 1);
    QVERIFY(session.retry());
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().story.size(), 1);
    QCOMPARE(session.table().story[0].status, Entry::Status::Played);
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
}

void SessionTest::reopening_after_it_died() {
    Session session;
    Watch watch(session);
    session.start(playing({kReady, R"(< {"type":"closing","turn":null})", "exit 1"}));
    QCOMPARE(watch.end(), u"Died"_s);
    QCOMPARE(session.table().story.size(), 1);

    write_script({kReady, kState, "end"});
    session.reopen();
    QCOMPARE(session.table().state, State::Starting);
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(session.table().story.size(), 1);
    // The closing on screen is an earlier run's: this one is only left.
    session.leave();
    QVERIFY(QTest::qWaitFor([&watch] { return watch.endings.size() == 2; }, 30000));
    QCOMPARE(watch.end(), u"Left"_s);
}

void SessionTest::when_it_will_not_reopen() {
    // During a turn.
    Session session;
    Watch watch(session);
    session.start(playing({"args 4", kReady, kSent, kStart, "end", kTurnEnd}));
    session.reopen(900);
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(kLine));
    session.reopen(900);
    QCOMPARE(session.table().state, State::Playing);
    QVERIFY(!session.options().session_tokens);
    session.leave();
    session.reopen(900);
    QCOMPARE(watch.end(), u"Left"_s);

    // A scripted session, which has no save.
    SessionOptions options = playing({kReady, "end"});
    options.scripted = std::exchange(options.save, QString());
    Session scripted;
    Watch other(scripted);
    scripted.start(options);
    QCOMPARE(other.reach(State::WaitingForLine), QString());
    scripted.reopen();
    QCOMPARE(scripted.table().state, State::WaitingForLine);
    scripted.leave();
    QCOMPARE(other.end(), u"Left"_s);
    scripted.reopen();
    QCOMPARE(scripted.table().state, State::Ended);
}

void SessionTest::stopping_while_it_is_left_to_reopen() {
    Session session;
    Watch watch(session);
    session.start(playing({kReady, "end", "wait"}));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    session.reopen();
    QCOMPARE(session.table().state, State::Finishing);
    session.stop();
    QCOMPARE(watch.end(), u"Stopped"_s);
    QCOMPARE(session.table().state, State::Ended);
}

void SessionTest::a_program_that_is_not_there_data() {
    QTest::addColumn<QString>("program");
    QTest::newRow("no such file") << u"/no engine here"_s;
    QTest::newRow("a file that is no program") << u"/script.txt"_s;
}

void SessionTest::a_program_that_is_not_there() {
    QFETCH(QString, program);
    SessionOptions options = playing({kReady});
    options.engine = work_ + program;
    Session session;
    Watch watch(session);
    session.start(options);
    QVERIFY(watch.endings.isEmpty());
    QCOMPARE(session.table().state, State::Starting);
    session.leave();  // there is nothing to stop: why it never ran is still told
    QCOMPARE(watch.end(), u"NotStarted"_s);
    QCOMPARE(watch.endings.size(), 1);
    QCOMPARE(watch.endings[0].reason, QString());
    QVERIFY(!watch.endings[0].text.isEmpty());
    QCOMPARE(watch.endings[0].problems, QString());
    QCOMPARE(watch.state_at_end, State::Ended);
}

void SessionTest::starting_again() {
    Session session;
    Watch watch(session);
    session.start(playing({kReady, kSent, kStart, "exit 1"}));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    // While a run goes on, a start does nothing.
    SessionOptions other = session.options();
    other.save = u"elsewhere"_s;
    session.start(other);
    QCOMPARE(session.table().state, State::WaitingForLine);
    QVERIFY(session.options().save != other.save);
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.end(), u"Died"_s);
    QCOMPARE(session.table().story.size(), 1);

    // After it, the table is new.
    QList<Change> changes;
    connect(&session, &Session::changed, this, [&](const Change& change) { changes << change; });
    session.start(playing({kReady, "end"}));
    QCOMPARE(changes.size(), 1);
    QCOMPARE(changes[0].story_from, 0);
    QVERIFY(changes[0].values);
    QVERIFY(changes[0].rest);
    QVERIFY(session.table().story.isEmpty());
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
}

void SessionTest::calls_from_its_own_signals() {
    Session session;
    Watch watch(session);
    int runs = 1;
    int said = 0;
    bool started_early = false;
    connect(&session, &Session::changed, this, [&] {
        // A screen that answers as soon as it may.
        if (session.table().state == State::WaitingForLine && said < runs) {
            ++said;
            session.say(kLine);
        }
        // The run is not over until `ended` says so.
        if (session.table().state == State::Ended) {
            session.start(session.options());
            session.reopen();
            started_early = started_early || session.table().state != State::Ended;
        }
    });
    connect(&session, &Session::refused, this, [&](const QString&, const QString& line) {
        session.say(line);
    });
    connect(&session, &Session::ended, this, [&] {
        if (runs++ == 1) session.reopen();
    });
    session.start(playing({kReady, kSent, kRefused, kSent, kStart, kTurnEnd, "exit 1"}));
    QVERIFY(QTest::qWaitFor([&watch] { return watch.endings.size() == 1; }, 30000));
    QCOMPARE(watch.end(), u"Died"_s);
    QVERIFY(QTest::qWaitFor([&watch] { return watch.endings.size() == 2; }, 30000));
    QVERIFY(!started_early);
    QCOMPARE(watch.refusals.size(), 2);
    QCOMPARE(session.table().story.size(), 2);
}

// ---- What it leaves behind ----

void SessionTest::the_log() {
    SessionOptions options = playing({kReady, "< not JSON", kSent, kStart, kTurnEnd, "end"});
    options.log = work_ + u"/log.txt"_s;
    {
        QFile old(options.log);
        QVERIFY(old.open(QIODevice::WriteOnly) && old.write("from another day\n") > 0);
    }
    Session session;
    Watch watch(session);
    session.start(options);
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    const QByteArray first =
        Script{kReady, "< not JSON", kSent, kStart, kTurnEnd}.join('\n') + '\n';
    QCOMPARE(read_file(options.log), first);
    session.leave();
    QCOMPARE(watch.end(), u"Left"_s);
    QCOMPARE(read_file(options.log), first);

    write_script({kReady, "end"});
    session.reopen();
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    QCOMPARE(read_file(options.log), first + kReady + '\n');
}

void SessionTest::the_key() {
    const QByteArray key = "sk-ant-no-such-key-0123456789";
    const bool had_key = qEnvironmentVariableIsSet("ANTHROPIC_API_KEY");
    const QByteArray before = qgetenv("ANTHROPIC_API_KEY");
    qputenv("ANTHROPIC_API_KEY", key);
    // The engine is given it by its environment, and in no other way.
    SessionOptions options = playing({
        "env ANTHROPIC_API_KEY " + key, "args 4", "arg 1 serve", "arg 2 " + script_.toUtf8(),
        "arg 3 --save", "arg 4 " + work_.toUtf8() + "/a save",
        kReady, kSent, kStart, kText, kTurnEnd, "! The save is full.", failed(""), "exit 1",
    });
    options.log = work_ + u"/log.txt"_s;
    Session session;
    Watch watch(session);
    session.start(options);
    const QString instead = watch.reach(State::WaitingForLine);
    if (had_key) {
        qputenv("ANTHROPIC_API_KEY", before);
    } else {
        qunsetenv("ANTHROPIC_API_KEY");
    }
    QCOMPARE(instead, QString());
    QVERIFY(session.say(kLine));
    QCOMPARE(watch.end(), u"Failed"_s);

    const Ending& how = watch.endings[0];
    const QString reported = how.reason + how.text + how.problems + session.table().digest;
    QVERIFY(!reported.contains(QString::fromLatin1(key)));
    // Every file there is but the script, which is this test's own.
    QStringList files = QDir(work_).entryList(QDir::Files | QDir::Hidden);
    QCOMPARE(files.removeAll(u"script.txt"_s), 1);
    QCOMPARE(files, QStringList{u"log.txt"_s});
    const QByteArray log = read_file(options.log);
    QVERIFY(log.contains("I wait by the door."));
    QVERIFY(!log.contains(key));
}

void SessionTest::destroying_it() {
    auto session = std::make_unique<Session>();
    Watch watch(*session);
    session->start(playing({kReady, "wait"}));
    QCOMPARE(watch.reach(State::WaitingForLine), QString());
    const QProcess* const engine = session->findChild<QProcess*>();
    QVERIFY(engine != nullptr);
    bool gone = false;
    connect(engine, &QProcess::stateChanged, this,
            [&gone](QProcess::ProcessState state) { gone = state == QProcess::NotRunning; });
    session.reset();
    QVERIFY(gone);
    QVERIFY(watch.endings.isEmpty());

    // While it is still starting, too.
    session = std::make_unique<Session>();
    session->start(playing({"wait"}));
    session.reset();
}

QTEST_GUILESS_MAIN(SessionTest)
#include "session_test.moc"
