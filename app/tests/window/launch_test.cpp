// app_launch: the app's command line.
#include <QTest>

#include "core/launch.hpp"

using namespace Qt::StringLiterals;

namespace {

std::variant<app::Launch, app::NoWindow> read(const QStringList& arguments) {
    return app::read_launch(QStringList{u"mythosline-app"_s} + arguments);
}

}  // namespace

class LaunchTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void needs_no_option() {
        const auto launch = std::get<app::Launch>(read({}));
        for (const QString& value : {launch.engine, launch.experience, launch.save,
                                     launch.scripted, launch.settings, launch.log}) {
            QCOMPARE(value, QString());
        }
        QVERIFY(!launch.start_now());
    }

    void reads_every_option() {
        const auto saved = std::get<app::Launch>(
            read({u"--engine"_s, u"a program"_s, u"--experience"_s, u"game"_s, u"--save=a save"_s,
                  u"--settings"_s, u"my.ini"_s, u"--log"_s, u"log.txt"_s}));
        QCOMPARE(saved.engine, u"a program"_s);
        QCOMPARE(saved.experience, u"game"_s);
        QCOMPARE(saved.save, u"a save"_s);
        QCOMPARE(saved.scripted, QString());
        QCOMPARE(saved.settings, u"my.ini"_s);
        QCOMPARE(saved.log, u"log.txt"_s);
        QVERIFY(saved.start_now());

        const auto scripted = std::get<app::Launch>(
            read({u"--experience"_s, u"game"_s, u"--scripted"_s, u"case.toml"_s}));
        QCOMPARE(scripted.scripted, u"case.toml"_s);
        QCOMPARE(scripted.save, QString());
        QVERIFY(scripted.start_now());
    }

    void starts_at_once_only_with_a_game_and_a_save() {
        QVERIFY(!std::get<app::Launch>(read({u"--experience"_s, u"game"_s})).start_now());
        QVERIFY(!std::get<app::Launch>(read({u"--save"_s, u"save"_s})).start_now());
    }

    void refuses_a_mistake_data() {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("names");  // what the sentence has to name
        QTest::newRow("save and test case")
            << QStringList{u"--experience"_s, u"a"_s, u"--save"_s, u"b"_s, u"--scripted"_s, u"c"_s}
            << u"--scripted"_s;
        QTest::newRow("save and test case, no game")
            << QStringList{u"--save"_s, u"a"_s, u"--scripted"_s, u"b"_s} << u"--save"_s;
        QTest::newRow("test case, no game")
            << QStringList{u"--scripted"_s, u"c"_s} << u"--experience"_s;
        QTest::newRow("unknown option") << QStringList{u"--colour"_s, u"red"_s} << u"colour"_s;
        QTest::newRow("no value") << QStringList{u"--save"_s} << u"--save"_s;
        QTest::newRow("no option") << QStringList{u"game"_s} << u"game"_s;
    }
    void refuses_a_mistake() {
        QFETCH(QStringList, arguments);
        QFETCH(QString, names);
        const auto none = std::get<app::NoWindow>(read(arguments));
        QCOMPARE(none.exit_code, 2);
        QVERIFY2(none.text.contains(names), qPrintable(none.text));
        QVERIFY(!none.text.contains(u'\n'));
        QVERIFY(none.text.endsWith(u'.'));
    }

    void answers_help_and_version() {
        const auto help = std::get<app::NoWindow>(read({u"--help"_s}));
        QCOMPARE(help.exit_code, 0);
        for (const char* option : {"--engine <program>", "--experience <directory>",
                                   "--save <directory>", "--scripted <test case>",
                                   "--settings <file>", "--log <file>", "--help", "--version"}) {
            QVERIFY2(help.text.contains(QLatin1StringView(option)), option);
        }
        // Whatever else is there.
        QCOMPARE(std::get<app::NoWindow>(read({u"--nonsense"_s, u"--help"_s})).exit_code, 0);

        const auto version = std::get<app::NoWindow>(read({u"--version"_s}));
        QCOMPARE(version.exit_code, 0);
        QCOMPARE(version.text, u"mythosline-app dev"_s);
    }
};

QTEST_GUILESS_MAIN(LaunchTest)
#include "launch_test.moc"
