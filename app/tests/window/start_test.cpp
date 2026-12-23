// app_start: what is checked before a session starts, with the stand-in and with mythosline itself,
// and what the user is told and offered.
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QStandardPaths>
#include <QTest>
#include <optional>

#include "core/start.hpp"

using namespace Qt::StringLiterals;

namespace {

const QString kFake = qEnvironmentVariable("APP_FAKE_PROGRAM");
const QString kEngine = qEnvironmentVariable("APP_ENGINE");
const QString kExamples = qEnvironmentVariable("APP_EXAMPLES");
const QString kWork = qEnvironmentVariable("APP_TEST_WORK");

constexpr auto kVersion = "mythosline 0.7.0 (protocol 3, save format 4)";
constexpr auto kOnePlayer = R"({"experience":"One","players":["character.one"],"kinds":[]})";

// What check_start says. A program that never answers takes the whole ten seconds it is given.
app::StartCheck check(const QString& engine, const QString& experience) {
    QObject context;
    QList<app::StartCheck> checks;
    app::check_start(engine, experience, &context,
                     [&checks](const app::StartCheck& check) { checks.append(check); });
    if (!checks.isEmpty()) return {false, u"it was checked at once"_s, {}};
    if (!QTest::qWaitFor([&checks] { return !checks.isEmpty(); }, 25000)) {
        return {false, u"it was never checked"_s, {}};
    }
    return checks[0];
}

bool copy_directory(const QString& from, const QString& to) {
    QDirIterator files(from, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QString file = files.next();
        const QString copy = to + file.mid(from.size());
        if (!QDir().mkpath(QFileInfo(copy).path()) || !QFile::copy(file, copy)) return false;
    }
    return true;
}

}  // namespace

class StartTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void init() {
        for (const char* name : {"APP_FAKE_CRASH", "APP_FAKE_WAIT", "APP_FAKE_PROBLEMS",
                                 "APP_FAKE_EXIT"}) {
            qunsetenv(name);
        }
        qputenv("APP_FAKE_VERSION", kVersion);
        qputenv("APP_FAKE_DESCRIBE", kOnePlayer);
    }

    void finds_a_good_engine_and_game() {
        const app::StartCheck good = check(kFake, u"game"_s);
        QCOMPARE(good.text, QString());
        QCOMPARE(good.problems, QString());
        QVERIFY(good.good);

        qputenv("APP_FAKE_VERSION", "mythosline dev (protocol 3, save format 9)");
        QVERIFY(check(kFake, u"game"_s).good);
    }

    // Each row of the brief's table, choice 4. `variables` is what the stand-in is told.
    void says_what_does_not_fit_data() {
        using Variables = QList<std::pair<const char*, QByteArray>>;
        QTest::addColumn<Variables>("variables");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("problems");
        const QString at = QDir::toNativeSeparators(kFake);
        const QString crashed =
            u"The engine at %1 could not be run: it stopped unexpectedly."_s.arg(at);
        const QString no_version = u"The program at %1 did not say which version of the engine it "
                                   u"is, so this app cannot use it."_s.arg(at);
        const QString no_game = u"This game's files have problems, so it cannot be played."_s;
        const QString no_player = u"The engine at %1 did not say who plays this game, so this app "
                                  u"cannot start it."_s.arg(at);

        QTest::newRow("crash") << Variables{{"APP_FAKE_CRASH", "--version"}} << crashed
                               << QString();
        QTest::newRow("crash in describe")
            << Variables{{"APP_FAKE_CRASH", "describe"}} << crashed << QString();
        QTest::newRow("too long")
            << Variables{{"APP_FAKE_WAIT", "--version"}}
            << u"The engine at %1 could not be run: it did not answer."_s.arg(at) << QString();
        QTest::newRow("no version")
            << Variables{{"APP_FAKE_VERSION", "hello"}} << no_version << QString();
        QTest::newRow("another protocol")
            << Variables{{"APP_FAKE_VERSION", "mythosline 0.9.0 (protocol 4, save format 5)"}}
            << u"This app speaks protocol 3 and the engine at %1 speaks protocol 4, so they do not "
               u"fit each other."_s.arg(at)
            << QString();
        QTest::newRow("problems")
            << Variables{{"APP_FAKE_DESCRIBE", ""},
                         {"APP_FAKE_PROBLEMS", "a.toml:1:2: wrong\nb.lua:3:4: worse\n"},
                         {"APP_FAKE_EXIT", "1"}}
            << no_game << u"a.toml:1:2: wrong\nb.lua:3:4: worse"_s;
        QTest::newRow("seven players")
            << Variables{{"APP_FAKE_DESCRIBE", R"({"players":[1,2,3,4,5,6,7]})"}}
            << u"This game is for 7 players. This version of the app can only play games for "
               u"one."_s
            << QString();
        QTest::newRow("no description")
            << Variables{{"APP_FAKE_DESCRIBE", "a game"}} << no_player << QString();
        QTest::newRow("no players")
            << Variables{{"APP_FAKE_DESCRIBE", R"({"players":[]})"}} << no_player << QString();
    }
    void says_what_does_not_fit() {
        using Variables = QList<std::pair<const char*, QByteArray>>;
        QFETCH(Variables, variables);
        for (const auto& [name, value] : variables) qputenv(name, value);
        const app::StartCheck found = check(kFake, u"game"_s);
        QVERIFY(!found.good);
        QTEST(found.text, "text");
        QTEST(found.problems, "problems");
    }

    void says_why_an_engine_could_not_be_run() {
        const QString nothing = kWork + u"/nothing"_s;
        const app::StartCheck found = check(nothing, u"game"_s);
        QVERIFY(!found.good);
        const QString start = u"The engine at %1 could not be run: "_s.arg(
            QDir::toNativeSeparators(nothing));
        QVERIFY2(found.text.startsWith(start), qPrintable(found.text));
        QVERIFY(found.text.size() > start.size() + 1);
        QVERIFY(found.text.endsWith(u'.') && !found.text.endsWith(".."_L1));
    }

    void names_the_engine_it_found() {
        QObject context;
        std::optional<bool> fits;
        QString found;
        app::check_engine(kFake, &context, [&](bool it_fits, const QString& sentence) {
            fits = it_fits;
            found = sentence;
        });
        QTRY_VERIFY(fits);
        QVERIFY(*fits);
        QCOMPARE(found, u"mythosline 0.7.0, which fits this app"_s);
    }

    // The engine as it is built here.
    void takes_the_sample() {
        const app::StartCheck found = check(kEngine, kExamples + u"/v5_sample"_s);
        QCOMPARE(found.text, QString());
        QVERIFY(found.good);
    }

    void refuses_a_game_for_two() {
        const app::StartCheck found = check(kEngine, kExamples + u"/v5_coterie"_s);
        QVERIFY(!found.good);
        QCOMPARE(found.text, u"This game is for 2 players. This version of the app can only play "
                             u"games for one."_s);
    }

    void gives_the_file_and_the_line_of_a_problem() {
        const QString broken = kWork + u"/broken \u03b1"_s;
        QVERIFY(copy_directory(kExamples + u"/v5_sample"_s, broken));
        const QString scene = broken + u"/scenes/elysium_gate.toml"_s;
        QFile file(scene);
        QVERIFY(file.setPermissions(file.permissions() | QFile::WriteUser));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto lines = file.readAll().count('\n');
        file.close();
        QVERIFY(file.open(QIODevice::Append) && file.write("\nwrong = = 1\n") > 0);
        file.close();

        const app::StartCheck found = check(kEngine, broken);
        QVERIFY(!found.good);
        QCOMPARE(found.text, u"This game's files have problems, so it cannot be played."_s);
        const QString place = u"scenes/elysium_gate.toml:%1:"_s.arg(lines + 2);
        QVERIFY2(found.problems.startsWith(place), qPrintable(found.problems));
    }

    void says_that_there_is_no_game() {
        const app::StartCheck found = check(kEngine, kWork + u"/no game"_s);
        QVERIFY(!found.good);
        QCOMPARE(found.text, u"This game's files have problems, so it cannot be played."_s);
        QVERIFY2(found.problems.contains("no game"_L1), qPrintable(found.problems));
    }

    void advises_for_each_reason() {
        app::SessionOptions options;
        options.experience = u"/games/two words"_s;
        options.save = u"/saves/night/"_s;  // the separator at its end is not carried along
        const QString carry =
            u"Carry the save over to the game's files as they are now, then start the new one:\n"
            u"mythosline carry \"%1\" --from \"%2\" --to \"%2-carried\""_s.arg(
                QDir::toNativeSeparators(u"/games/two words"_s),
                QDir::toNativeSeparators(u"/saves/night"_s));
        QCOMPARE(app::advice(u"experience_changed"_s, options), carry);
        QCOMPARE(app::advice(u"save_older"_s, options), carry);
        QCOMPARE(app::advice(u"save_newer"_s, options),
                 u"A newer version of the engine made this save. Install that version, or a later "
                 u"one."_s);
        QCOMPARE(app::advice(u"save_open"_s, options),
                 u"Close the other program that has this save open, then start again."_s);
        QCOMPARE(app::advice(u"save_unreadable"_s, options), u"Choose another save folder."_s);
        QCOMPARE(app::advice(u"no_key"_s, options),
                 u"Set the environment variable ANTHROPIC_API_KEY to your key, then start the app "
                 u"again."_s);
        for (const QString& reason :
             {u"experience"_s, u"test_case"_s, u"other"_s, u"a_new_one"_s, QString()}) {
            QCOMPARE(app::advice(reason, options), QString());
        }
    }

    void names_the_usual_save() {
        const QString chronicles =
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) +
            u"/Chronicles/"_s;
        QCOMPARE(app::usual_save(kExamples + u"/v5_sample"_s), chronicles + u"v5_sample"_s);
        QCOMPARE(app::usual_save(kExamples + u"/v5_sample/"_s), chronicles + u"v5_sample"_s);
        QCOMPARE(app::usual_save(u"."_s), chronicles + QDir::current().dirName());
        QCOMPARE(app::usual_save({}), QString());
    }

    void knows_whether_a_folder_holds_a_game() {
        const QString save = kWork + u"/save"_s;
        QVERIFY(!app::holds_a_game(save));
        QVERIFY(QDir().mkpath(save));
        QVERIFY(!app::holds_a_game(save));
        QFile file(save + u"/.hidden"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(app::holds_a_game(save));
        QVERIFY(!app::holds_a_game(save + u"/.hidden"_s));
        QVERIFY(!app::holds_a_game({}));
    }
};

QTEST_GUILESS_MAIN(StartTest)
#include "start_test.moc"
