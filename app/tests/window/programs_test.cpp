// app_programs: ask(), with a program that answers and with every way of not answering;
// find_engine(); and read_engine_version().
#include <QDir>
#include <QFile>
#include <QTest>
#include <memory>

#include "core/programs.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#endif

using namespace Qt::StringLiterals;

namespace {

const QString kFake = qEnvironmentVariable("APP_FAKE_PROGRAM");
const QString kWork = qEnvironmentVariable("APP_TEST_WORK");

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

// The number that the stand-in's `wait` wrote in `path`; 0 until the whole line is there.
qint64 number_in(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return 0;
    const QByteArray line = file.readAll();
    return line.endsWith('\n') ? line.trimmed().toLongLong() : 0;
}

}  // namespace

class ProgramsTest : public QObject {
    Q_OBJECT

    // Everything ask() answered, in order.
    QList<app::Answer> answers_;
    std::function<void(const app::Answer&)> keep() {
        answers_.clear();
        return [this](const app::Answer& answer) { answers_.append(answer); };
    }

private Q_SLOTS:
    void gives_the_code_the_output_and_the_errors() {
        app::ask(kFake, {u"say"_s, u"7"_s, u"two words"_s, u"what is wrong"_s}, this, keep());
        QVERIFY(answers_.isEmpty());  // always later, from the main loop
        QTRY_COMPARE(answers_.size(), 1);
        QCOMPARE(answers_[0].how, app::Answer::How::Answered);
        QCOMPARE(answers_[0].exit_code, 7);
        QCOMPARE(answers_[0].output, "two words"_ba);
        QCOMPARE(answers_[0].errors, u"what is wrong"_s);
#ifndef _WIN32  // where the stand-in's own arguments are not UTF-8
        app::ask(kFake, {u"say"_s, u"0"_s, {}, u"\u03b1"_s}, this, keep());
        QTRY_COMPARE(answers_.size(), 1);
        QCOMPARE(answers_[0].errors, u"\u03b1"_s);
#endif
    }

    void closes_the_programs_input() {
        app::ask(kFake, {u"read"_s}, this, keep());
        QTRY_COMPARE(answers_.size(), 1);
        QCOMPARE(answers_[0].how, app::Answer::How::Answered);
        QCOMPARE(answers_[0].output, "the input has ended"_ba);
    }

    void says_that_a_program_is_not_there() {
        app::ask(kWork + u"/nothing"_s, {}, this, keep());
        QVERIFY(answers_.isEmpty());
        QTRY_COMPARE(answers_.size(), 1);
        QCOMPARE(answers_[0].how, app::Answer::How::NotStarted);
        QVERIFY(!answers_[0].errors.isEmpty());
    }

    void says_that_a_program_crashed() {
        app::ask(kFake, {u"crash"_s}, this, keep());
        QTRY_COMPARE(answers_.size(), 1);
        QCOMPARE(answers_[0].how, app::Answer::How::Crashed);
    }

    void stops_a_program_that_takes_too_long() {
        const QString path = kWork + u"/slow"_s;
        app::ask(kFake, {u"wait"_s, path}, this, keep(), 2000);
        QTRY_COMPARE_WITH_TIMEOUT(answers_.size(), 1, 20000);
        QCOMPARE(answers_[0].how, app::Answer::How::TooSlow);
        const qint64 number = number_in(path);
        QVERIFY(number > 0);
        QVERIFY(!still_runs(number));
    }

    void answers_nobody_once_the_context_is_gone() {
        const QString path = kWork + u"/left"_s;
        auto context = std::make_unique<QObject>();
        app::ask(kFake, {u"wait"_s, path}, context.get(), keep());
        QTRY_VERIFY(number_in(path) > 0);
        const qint64 number = number_in(path);
        QVERIFY(still_runs(number));
        context.reset();
        QVERIFY(!still_runs(number));

        // And of a program that has ended, but whose answer has not been given yet.
        context = std::make_unique<QObject>();
        app::ask(kWork + u"/nothing"_s, {}, context.get(), keep());
        context.reset();
        // Another question's answer comes after anything that was still on its way.
        QList<app::Answer> later;
        app::ask(kFake, {u"say"_s, u"0"_s}, this,
                 [&later](const app::Answer& answer) { later.append(answer); });
        QTRY_COMPARE(later.size(), 1);
        QVERIFY(answers_.isEmpty());
    }

    void may_lose_its_context_while_it_answers() {
        auto context = std::make_unique<QObject>();
        int answered = 0;
        app::ask(kFake, {u"say"_s, u"0"_s}, context.get(), [&](const app::Answer&) {
            ++answered;
            context.reset();
        });
        QTRY_COMPARE(answered, 1);
    }

    void finds_the_engine() {
#ifdef Q_OS_WIN
        const QString name = u"mythosline.exe"_s;
#else
        const QString name = u"mythosline"_s;
#endif
        const QString with = kWork + u"/with"_s;
        const QString without = kWork + u"/without"_s;
        QVERIFY(QDir().mkpath(with) && QDir().mkpath(without));
        const QString beside = with + u'/' + name;
        QVERIFY(QFile::copy(kFake, beside));

        QCOMPARE(app::find_engine(with, {}), beside);
        QCOMPARE(app::find_engine(without, kFake), kFake);
        QCOMPARE(app::find_engine(with, kFake), beside);
        QCOMPARE(app::find_engine(without, {}), QString());
        QCOMPARE(app::find_engine({}, {}), QString());

        // A file that cannot be run, and a directory of the program's name.
        const QString text = kWork + u"/notes.txt"_s;
        QFile file(text);
        QVERIFY(file.open(QIODevice::WriteOnly) && file.write("not a program") > 0);
        file.close();
        QCOMPARE(app::find_engine(without, text), QString());
        QVERIFY(QDir().mkpath(without + u'/' + name));
        QCOMPARE(app::find_engine(without, {}), QString());
        QCOMPARE(app::find_engine(without, kFake), kFake);
        QCOMPARE(app::find_engine(without, with), QString());
    }

    void reads_the_engines_version_data() {
        QTest::addColumn<QByteArray>("output");
        QTest::addColumn<QString>("version");
        QTest::addColumn<int>("protocol");
        QTest::addColumn<int>("save_format");
        QTest::newRow("release") << "mythosline 0.7.0 (protocol 3, save format 4)\n"_ba
                                 << u"0.7.0"_s << 3 << 4;
        QTest::newRow("candidate") << "mythosline 0.7.0-rc1 (protocol 3, save format 4)\n"_ba
                                   << u"0.7.0-rc1"_s << 3 << 4;
        QTest::newRow("dev") << "mythosline dev (protocol 12, save format 10)\r\n"_ba << u"dev"_s
                             << 12 << 10;
    }
    void reads_the_engines_version() {
        QFETCH(QByteArray, output);
        const auto version = app::read_engine_version(output);
        QVERIFY(version);
        QTEST(version->version, "version");
        QTEST(version->protocol, "protocol");
        QTEST(version->save_format, "save_format");
    }

    void knows_what_is_no_version_data() {
        QTest::addColumn<QByteArray>("output");
        QTest::newRow("nothing") << QByteArray();
        QTest::newRow("no protocol") << "mythosline 0.7.0\n"_ba;
        QTest::newRow("another program")
            << "mythosline-client 0.7.0 (protocol 3, save format 4)"_ba;
        QTest::newRow("no number") << "mythosline 0.7.0 (protocol three, save format 4)"_ba;
        QTest::newRow("too large") << "mythosline 0.7.0 (protocol 99999999999, save format 4)"_ba;
        QTest::newRow("more after it")
            << "mythosline 0.7.0 (protocol 3, save format 4) and more"_ba;
        QTest::newRow("more before it")
            << "hello\nmythosline 0.7.0 (protocol 3, save format 4)"_ba;
    }
    void knows_what_is_no_version() {
        QFETCH(QByteArray, output);
        QVERIFY(!app::read_engine_version(output));
    }
};

QTEST_GUILESS_MAIN(ProgramsTest)
#include "programs_test.moc"
