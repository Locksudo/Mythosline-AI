// app_window: the window, its start panel and its settings, on the offscreen display and with the
// stand-in for the engine.
//
// What is tested is what the window asks of the session and does with its signals, not what the
// session does. So the tests here send the session's signals themselves, and write in its table
// what a session would have written there (table_of): they hold for a session that plays and for
// one that does nothing.
#include <QAccessible>
#include <QAccessibleInterface>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTest>
#include <memory>

#include "core/settings.hpp"
#include "core/start.hpp"
#include "screens/main_window.hpp"
#include "screens/play_screen.hpp"
#include "screens/settings_panel.hpp"
#include "screens/start_panel.hpp"

using namespace Qt::StringLiterals;

namespace {

const QString kFake = qEnvironmentVariable("APP_FAKE_PROGRAM");
const QString kWork = qEnvironmentVariable("APP_TEST_WORK");

constexpr auto kFits = "mythosline 0.7.0, which fits this app";
const QString kNoEngine = u"The engine, mythosline, was not found beside this app. You can say "
                          u"where it is in Settings."_s;

// The session's own table, to write in as the engine's messages would.
app::Table& table_of(app::MainWindow& window) {
    return const_cast<app::Table&>(window.session().table());
}

app::Entry entry(app::Entry::Status status) {
    app::Entry made;
    made.status = status;
    return made;
}

app::Ending ending(app::Ending::How how, const QString& reason = {}, const QString& text = {},
                   const QString& problems = {}) {
    app::Ending made;
    made.how = how;
    made.reason = reason;
    made.text = text;
    made.problems = problems;
    return made;
}

}  // namespace

class WindowTest : public QObject {
    Q_OBJECT

    std::unique_ptr<app::MainWindow> window_;
    QString work_;      // a directory of this test's own
    QString settings_;  // the settings file in it

    // Opens a window with the stand-in for its engine, unless `launch` names another.
    void open(app::Launch launch = {}, bool with_engine = true) {
        window_.reset();
        if (launch.engine.isEmpty() && with_engine) launch.engine = kFake;
        launch.settings = settings_;
        window_ = std::make_unique<app::MainWindow>(launch);
        window_->show();
        window_->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window_.get()));
    }

    template <typename T = QWidget>
    T* find(const char* name) {
        T* found = window_->findChild<T*>(QLatin1StringView(name));
        if (!found) qFatal("the window has no %s of that kind", name);
        return found;
    }
    QString text_in(const char* box) { return find<QLineEdit>(box)->text(); }
    QString text_of(const char* label) { return find<QLabel>(label)->text(); }
    void type(const char* box, const QString& text) {
        find(box)->setFocus();
        find<QLineEdit>(box)->selectAll();
        QTest::keyClicks(find(box), text);
    }
    void press(const char* button) { QTest::mouseClick(find(button), Qt::LeftButton); }

    // The start panel shows, or else the Play screen: the Play place holds one of the two.
    bool start_shows() { return find("start_begin")->isVisible(); }
    bool play_shows() { return window_->findChild<app::PlayScreen*>()->isVisible(); }
    bool checking() { return !find("start_experience")->isEnabled(); }

    // Fills both boxes and presses Start; the check has ended when this returns.
    void start(const QString& game, const QString& save) {
        type("start_experience", QDir::toNativeSeparators(game));
        type("start_save", QDir::toNativeSeparators(save));
        press("start_begin");
        QVERIFY(checking());
        QTRY_VERIFY(!checking());
    }

private Q_SLOTS:
    void init() {
        work_ = kWork + u'/' + QLatin1StringView(QTest::currentTestFunction());
        if (QTest::currentDataTag()) work_ += u'/' + QLatin1StringView(QTest::currentDataTag());
        QVERIFY(QDir().mkpath(work_));
        settings_ = work_ + u"/app.ini"_s;
        for (const char* name : {"APP_FAKE_CRASH", "APP_FAKE_WAIT", "APP_FAKE_PROBLEMS",
                                 "APP_FAKE_EXIT"}) {
            qunsetenv(name);
        }
        qputenv("APP_FAKE_VERSION", "mythosline 0.7.0 (protocol 3, save format 4)");
        qputenv("APP_FAKE_DESCRIBE", R"({"players":["character.one"]})");
    }
    void cleanup() { window_.reset(); }

    void begins_with_the_last_game_and_save() {
        open();
        QCOMPARE(text_in("start_experience"), QString());
        QCOMPARE(text_in("start_save"), QString());
        QVERIFY(start_shows());

        app::Settings last;
        last.last_experience = u"/games/last"_s;
        last.last_save = u"/saves/last"_s;
        QVERIFY(app::write_settings(settings_, last));
        open();
        QCOMPARE(text_in("start_experience"), QDir::toNativeSeparators(last.last_experience));
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(last.last_save));

        // The command line comes first, and a game named there brings its own usual save.
        app::Launch launch;
        launch.experience = work_ + u"/another"_s;
        open(launch);
        QCOMPARE(text_in("start_experience"), QDir::toNativeSeparators(launch.experience));
        QCOMPARE(text_in("start_save"),
                 QDir::toNativeSeparators(app::usual_save(launch.experience)));
    }

    void a_game_brings_its_usual_save() {
        open();
        const QString game = work_ + u"/a game"_s;
        const QString usual = QDir::toNativeSeparators(app::usual_save(game));
        type("start_experience", game);
        QCOMPARE(text_in("start_save"), usual);

        // Picked, and not by the system's own picker, which would wait for a person.
        auto* panel = window_->findChild<app::StartPanel*>();
        QString picked = work_ + u"/second"_s;
        QString from;
        panel->pick_folder = [&](QWidget*, const QString&, const QString& beginning) {
            from = beginning;
            return picked;
        };
        press("start_experience_browse");
        QCOMPARE(from, work_);  // the nearest folder that is there
        QCOMPARE(text_in("start_experience"), QDir::toNativeSeparators(picked));
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(app::usual_save(picked)));

        picked.clear();  // the person changed their mind
        press("start_experience_browse");
        press("start_save_browse");
        QCOMPARE(text_in("start_experience"), QDir::toNativeSeparators(work_ + u"/second"_s));
        QCOMPARE(text_in("start_save"),
                 QDir::toNativeSeparators(app::usual_save(work_ + u"/second"_s)));
    }

    void a_save_of_the_users_own_stays() {
        open();
        type("start_save", u"/my/own"_s);
        type("start_experience", work_ + u"/a game"_s);
        QCOMPARE(text_in("start_save"), u"/my/own"_s);

        // A look at the settings changes nothing, and going back to the start does.
        press("place_settings");
        press("place_play");
        type("start_experience", work_ + u"/a second"_s);
        QCOMPARE(text_in("start_save"), u"/my/own"_s);
        Q_EMIT window_->findChild<app::PlayScreen*>()->back_to_start();
        type("start_experience", work_ + u"/a third"_s);
        QCOMPARE(text_in("start_save"),
                 QDir::toNativeSeparators(app::usual_save(work_ + u"/a third"_s)));

        window_->findChild<app::StartPanel*>()->pick_folder =
            [this](QWidget*, const QString&, const QString&) { return work_; };
        press("start_save_browse");
        type("start_experience", work_ + u"/a fourth"_s);
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(work_));

        // As does one that the command line names.
        app::Launch launch;
        launch.save = work_;
        open(launch);
        type("start_experience", work_ + u"/a fifth"_s);
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(work_));
    }

    void says_what_starting_will_do() {
        const QString fresh = u"A new game will start in this folder."_s;
        open();
        QCOMPARE(text_of("start_note"), QString());
        const QString save = work_ + u"/save"_s;
        type("start_save", save);
        QCOMPARE(text_of("start_note"), fresh);
        QVERIFY(!QDir(save).exists());  // the app makes no folder
        QVERIFY(QDir().mkpath(save + u"/turns"_s));
        press("place_settings");
        press("place_play");
        QCOMPARE(text_of("start_note"), u"The game in this folder will be continued."_s);
        type("start_save", save + u"/turns"_s);
        QCOMPARE(text_of("start_note"), fresh);
    }

    void does_nothing_without_both_folders() {
        open();
        type("start_experience", work_);
        type("start_save", u"  "_s);
        QVERIFY(!find("start_begin")->isEnabled());
        QTest::keyClick(find("start_save"), Qt::Key_Return);
        QVERIFY(!checking());
        type("start_save", u"x"_s);
        QVERIFY(find("start_begin")->isEnabled());
        find<QLineEdit>("start_experience")->clear();
        QVERIFY(!find("start_begin")->isEnabled());
    }

    void starts_the_session() {
        app::Launch launch;
        launch.log = work_ + u"/log.txt"_s;
        open(launch);
        const QString game = work_ + u"/a game"_s;
        const QString save = work_ + u"/a save"_s;
        type("start_experience", game);
        type("start_save", QDir::current().relativeFilePath(save));
        QTest::keyClick(find("start_save"), Qt::Key_Return);  // as good as the button
        QVERIFY(checking());
        QVERIFY(!find("start_begin")->isEnabled());
        QCOMPARE(text_of("start_message"), u"Checking the engine and the game."_s);
        QCOMPARE(window_->session().options().engine, QString());

        QTRY_VERIFY(play_shows());
        QVERIFY(!start_shows());
        const app::SessionOptions& options = window_->session().options();
        QCOMPARE(options.engine, kFake);
        QCOMPARE(options.experience, game);
        QCOMPARE(options.save, save);
        QCOMPARE(options.scripted, QString());
        QCOMPARE(options.log, launch.log);
        QVERIFY(!options.session_tokens);

        const app::Settings written = app::read_settings(settings_);
        QCOMPARE(written.last_experience, game);
        QCOMPARE(written.last_save, save);
        QVERIFY(!QDir(save).exists());
    }

    void starts_without_a_click() {
        app::Launch launch;
        launch.experience = work_ + u"/a game"_s;
        launch.save = QDir::current().relativeFilePath(work_ + u"/a save"_s);
        open(launch);
        QVERIFY(checking());  // as any start is checked
        QTRY_VERIFY(play_shows());
        QCOMPARE(window_->session().options().experience, launch.experience);
        QCOMPARE(window_->session().options().save, work_ + u"/a save"_s);

        QVERIFY(QFile::remove(settings_));
        launch.save.clear();
        launch.scripted = work_ + u"/case.toml"_s;
        open(launch);
        QTRY_VERIFY(play_shows());
        QCOMPARE(window_->session().options().scripted, launch.scripted);
        QCOMPARE(window_->session().options().save, QString());
        // A test case leaves no game behind to come back to.
        QCOMPARE(app::read_settings(settings_).last_experience, QString());

        qputenv("APP_FAKE_DESCRIBE", R"({"players":["character.one","character.two"]})");
        open(launch);
        QTRY_VERIFY(!checking());
        QVERIFY(start_shows());
        QCOMPARE(window_->session().options().engine, QString());
    }

    void a_refusal_starts_nothing_data() {
        QTest::addColumn<QByteArray>("variable");
        QTest::addColumn<QByteArray>("value");
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("problems");
        QTest::newRow("crash") << "APP_FAKE_CRASH"_ba << "--version"_ba
                               << u"could not be run: it stopped unexpectedly."_s << QString();
        QTest::newRow("version") << "APP_FAKE_VERSION"_ba << "0.7"_ba
                                 << u"did not say which version of the engine it is"_s << QString();
        QTest::newRow("protocol")
            << "APP_FAKE_VERSION"_ba << "mythosline 1.0.0 (protocol 5, save format 4)"_ba
            << u"speaks protocol 5, so they do not fit each other."_s << QString();
        QTest::newRow("problems") << "APP_FAKE_EXIT"_ba << "1"_ba
                                  << u"This game's files have problems, so it cannot be played."_s
                                  << u"a.toml:1:2: <b>wrong</b>\nb.toml:3:4: worse"_s;
        QTest::newRow("players")
            << "APP_FAKE_DESCRIBE"_ba << R"({"players":["character.one","character.two"]})"_ba
            << u"This game is for 2 players. This version of the app can only play games for one."_s
            << QString();
    }
    void a_refusal_starts_nothing() {
        QFETCH(QByteArray, variable);
        QFETCH(QByteArray, value);
        QFETCH(QString, text);
        QFETCH(QString, problems);
        qputenv("APP_FAKE_PROBLEMS", "a.toml:1:2: <b>wrong</b>\nb.toml:3:4: worse\n");
        qputenv(variable.constData(), value);
        open();
        start(work_ + u"/game"_s, work_ + u"/save"_s);
        QVERIFY(start_shows());
        QVERIFY2(text_of("start_message").endsWith(text) || text_of("start_message").contains(text),
                 qPrintable(text_of("start_message")));
        QVERIFY(find("start_message")->isVisible());
        QCOMPARE(find<QPlainTextEdit>("start_problems")->toPlainText(), problems);
        QCOMPARE(find("start_problems")->isVisible(), !problems.isEmpty());
        QCOMPARE(window_->session().options().engine, QString());
        QVERIFY(!QFile::exists(settings_));
        QVERIFY(find("start_begin")->isEnabled());

        // Once it is put right, the same button starts it.
        init();
        press("start_begin");
        QTRY_VERIFY(play_shows());
        QCOMPARE(window_->session().options().engine, kFake);
    }

    void a_run_that_did_not_start_comes_back() {
        open();
        const QString game = work_ + u"/game"_s;
        const QString save = work_ + u"/save"_s;
        start(game, save);
        QVERIFY(play_shows());

        const QString sentence = u"the save was made from <other> files"_s;
        Q_EMIT window_->session().ended(ending(app::Ending::How::NotStarted,
                                               u"experience_changed"_s, sentence,
                                               u"a.toml:1:2: wrong\n"_s + sentence + u'\n'));
        QVERIFY(start_shows());
        QVERIFY(!play_shows());
        app::SessionOptions options;
        options.experience = game;
        options.save = save;
        QCOMPARE(text_of("start_message"),
                 sentence + u"\n\n"_s + app::advice(u"experience_changed"_s, options));
        QCOMPARE(find<QLabel>("start_message")->textFormat(), Qt::PlainText);
        QCOMPARE(find<QPlainTextEdit>("start_problems")->toPlainText(), u"a.toml:1:2: wrong"_s);
        QVERIFY(find("start_problems")->isVisible());
        QCOMPARE(text_in("start_experience"), QDir::toNativeSeparators(game));
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(save));

        // The sentence alone on standard error is no list of problems.
        Q_EMIT window_->session().ended(ending(app::Ending::How::NotStarted, u"no_key"_s,
                                               u"ANTHROPIC_API_KEY is not set"_s,
                                               u"ANTHROPIC_API_KEY is not set\r\n"_s));
        QCOMPARE(text_of("start_message"),
                 u"ANTHROPIC_API_KEY is not set\n\n"_s + app::advice(u"no_key"_s, options));
        QVERIFY(!find("start_problems")->isVisible());

        // Without advice, and with problems that do not end in the sentence.
        Q_EMIT window_->session().ended(
            ending(app::Ending::How::NotStarted, u"other"_s, u"it is broken"_s, u"one\ntwo"_s));
        QCOMPARE(text_of("start_message"), u"it is broken"_s);
        QCOMPARE(find<QPlainTextEdit>("start_problems")->toPlainText(), u"one\ntwo"_s);
    }

    void knows_when_to_show_the_start_panel() {
        open();
        const auto again = [this] { start(work_ + u"/game"_s, work_ + u"/save"_s); };

        // The user cancelled while the engine was starting: there is nothing to say about it.
        again();
        Q_EMIT window_->session().ended(ending(app::Ending::How::Stopped));
        QVERIFY(start_shows());
        QVERIFY(!find("start_message")->isVisible());

        // Any other end leaves the story to be read.
        again();
        for (const auto how : {app::Ending::How::Left, app::Ending::How::Closed,
                               app::Ending::How::Failed, app::Ending::How::Died}) {
            Q_EMIT window_->session().ended(ending(how));
            QVERIFY(play_shows());
        }
        table_of(*window_).story = {entry(app::Entry::Status::CutOff)};
        for (const auto how : {app::Ending::How::Stopped, app::Ending::How::NotStarted}) {
            Q_EMIT window_->session().ended(ending(how, {}, u"why"_s));
            QVERIFY(play_shows());
        }

        // Until the user goes back, which finds the panel as it was, and nothing said there.
        Q_EMIT window_->findChild<app::PlayScreen*>()->back_to_start();
        QVERIFY(start_shows());
        QVERIFY(!find("start_message")->isVisible());
        QCOMPARE(text_in("start_save"), QDir::toNativeSeparators(work_ + u"/save"_s));
    }

    void says_that_there_is_no_engine() {
        open({}, false);
        QCOMPARE(text_of("start_message"), kNoEngine);
        QVERIFY(find("start_message")->isVisible());
        type("start_experience", work_);
        type("start_save", work_);
        press("start_begin");
        QVERIFY(!checking());
        QCOMPARE(text_of("start_message"), kNoEngine);

        // Settings can say where it is. The window's picker is the test's own.
        press("place_settings");
        QCOMPARE(text_of("settings_engine_note"), u"mythosline was not found beside this app."_s);
        window_->findChild<app::SettingsPanel*>()->pick_program =
            [](QWidget*, const QString&, const QString&) { return kFake; };
        press("settings_engine_browse");
        QCOMPARE(text_in("settings_engine"), QDir::toNativeSeparators(kFake));
        QTRY_COMPARE(text_of("settings_engine_note"), QString::fromLatin1(kFits));
        QCOMPARE(app::read_settings(settings_).engine, kFake);
        press("place_play");
        QVERIFY(!find("start_message")->isVisible());
        press("start_begin");
        QTRY_VERIFY(play_shows());
        QCOMPARE(window_->session().options().engine, kFake);
    }

    void says_what_the_settings_engine_is() {
        qputenv("APP_FAKE_VERSION", "mythosline 0.9.0 (protocol 4, save format 5)");
        open({}, false);
        press("place_settings");
        type("settings_engine", kFake);
        QTest::keyClick(find("settings_engine"), Qt::Key_Return);
        QTRY_COMPARE(text_of("settings_engine_note"),
                     u"This app speaks protocol 3 and the engine at %1 speaks protocol 4, so they "
                     u"do not fit each other."_s.arg(QDir::toNativeSeparators(kFake)));

        type("settings_engine", work_ + u"/nothing"_s);
        QTest::keyClick(find("settings_engine"), Qt::Key_Tab);
        QTRY_VERIFY(text_of("settings_engine_note").contains("could not be run: "_L1));
        QCOMPARE(app::read_settings(settings_).engine, work_ + u"/nothing"_s);

        // Emptied again. And what is typed when the window is shut is kept too.
        find<QLineEdit>("settings_engine")->clear();
        QTest::keyClick(find("settings_engine"), Qt::Key_Return);
        QCOMPARE(app::read_settings(settings_).engine, QString());
        type("settings_engine", work_ + u"/late"_s);
        QVERIFY(window_->close());
        QCOMPARE(app::read_settings(settings_).engine, work_ + u"/late"_s);

        // An engine that comes first is said to be the one in use.
        qputenv("APP_FAKE_VERSION", "mythosline 0.7.0 (protocol 3, save format 4)");
        open();
        press("place_settings");
        QTRY_VERIFY(text_of("settings_engine_note").contains("could not be run: "_L1));
        QVERIFY(text_of("settings_engine_note")
                    .endsWith(u"\nThe engine at %1 comes first, so that one is used."_s.arg(
                        QDir::toNativeSeparators(kFake))));
        find<QLineEdit>("settings_engine")->clear();
        QTest::keyClick(find("settings_engine"), Qt::Key_Return);
        QTRY_COMPARE(text_of("settings_engine_note"), QString::fromLatin1(kFits));
    }

    void the_text_size_reaches_the_controls() {
        const QStringList controls = {
            u"place_play"_s,    u"place_settings"_s,          u"start_experience"_s,
            u"start_save"_s,    u"start_experience_browse"_s, u"start_save_browse"_s,
            u"start_note"_s,    u"start_begin"_s,             u"start_message"_s,
            u"start_problems"_s, u"settings_engine"_s,        u"settings_engine_browse"_s,
            u"settings_engine_note"_s, u"settings_text_size"_s};
        const auto all_have = [&](int points) {
            for (const QString& name : controls) {
                const int has = window_->findChild<QWidget*>(name)->font().pointSize();
                if (has != points) {
                    qWarning("%s has %d points", qPrintable(name), has);
                    return false;
                }
            }
            return window_->findChild<app::PlayScreen*>()->font().pointSize() == points;
        };
        open();
        const int own = QApplication::font().pointSize();
        QVERIFY(all_have(own));
        press("place_settings");
        auto* size = find<QSpinBox>("settings_text_size");
        for (const int points : {8, 19, 32}) {
            size->selectAll();
            QTest::keyClicks(size, QString::number(points));
            QVERIFY(all_have(points));
            QCOMPARE(app::read_settings(settings_).text_size, points);
        }
        open();
        QVERIFY(all_have(32));
        size = find<QSpinBox>("settings_text_size");
        QCOMPARE(size->value(), 32);
        QTest::keyClick(size, Qt::Key_Up);  // the largest there is
        QVERIFY(all_have(32));
        size->setValue(8);
        QTest::keyClick(size, Qt::Key_Down);
        QCOMPARE(size->text(), u"The system's own"_s);
        QVERIFY(all_have(own));
        QCOMPARE(app::read_settings(settings_).text_size, 0);
        QTest::keyClick(size, Qt::Key_Up);
        QVERIFY(all_have(own + 1));
    }

    void changes_one_setting_and_leaves_the_others() {
        open();
        // Another window of the app writes the file while this one is open.
        app::Settings others;
        others.last_experience = u"/games/theirs"_s;
        others.last_save = u"/saves/theirs"_s;
        QVERIFY(app::write_settings(settings_, others));
        find<QSpinBox>("settings_text_size")->setValue(20);
        const app::Settings now = app::read_settings(settings_);
        QCOMPARE(now.text_size, 20);
        QCOMPARE(now.last_experience, others.last_experience);
        QCOMPARE(now.last_save, others.last_save);
    }

    void says_that_the_settings_cannot_be_written() {
        QFile file(work_ + u"/a file"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        settings_ = file.fileName() + u"/app.ini"_s;
        open();
        QVERIFY(!find("settings_not_written")->isVisibleTo(window_.get()));
        start(work_ + u"/game"_s, work_ + u"/save"_s);
        QVERIFY(play_shows());  // it stops nothing
        QCOMPARE(window_->session().options().engine, kFake);
        press("place_settings");
        QVERIFY(find("settings_not_written")->isVisible());
        QVERIFY(text_of("settings_not_written").contains(QDir::toNativeSeparators(settings_)));
    }

    void the_bar_switches_and_marks_play() {
        open();
        QVERIFY(find<QPushButton>("place_play")->isChecked());
        QVERIFY(!find<QPushButton>("place_settings")->isChecked());
        press("place_play");  // where the user is already
        QVERIFY(find<QPushButton>("place_play")->isChecked());
        press("place_settings");
        QVERIFY(find("settings_engine")->isVisible());
        QVERIFY(!start_shows());
        QVERIFY(find<QPushButton>("place_settings")->isChecked());
        QVERIFY(!find<QPushButton>("place_play")->isChecked());
        press("place_play");

        const auto turn = [this](app::Entry::Status status) {
            table_of(*window_).story = {entry(status)};
            app::Change change;
            change.story_from = 0;
            Q_EMIT window_->session().changed(change);
        };
        const auto marked = [this] {
            return find<QPushButton>("place_play")->text().contains(u'•');
        };
        // A turn that ends in front of the user.
        turn(app::Entry::Status::Playing);
        turn(app::Entry::Status::Played);
        QVERIFY(!marked());

        turn(app::Entry::Status::Playing);
        press("place_settings");
        turn(app::Entry::Status::Playing);
        QVERIFY(!marked());
        QCOMPARE(find("place_play")->accessibleName(), u"Play"_s);
        turn(app::Entry::Status::Played);
        QVERIFY(marked());
        QCOMPARE(find("place_play")->accessibleName(), u"Play: a turn has ended"_s);
        QVERIFY(find("settings_engine")->isVisible());  // nobody is taken anywhere
        press("place_play");
        QVERIFY(!marked());
        QCOMPARE(find("place_play")->accessibleName(), u"Play"_s);

        // One that is put back has ended too, and so has one that ended with its run.
        for (const auto status : {app::Entry::Status::PutBack, app::Entry::Status::CutOff}) {
            turn(app::Entry::Status::Playing);
            press("place_settings");
            turn(status);
            QVERIFY(marked());
            press("place_play");
        }
    }

    void shuts_once_the_run_has_ended() {
        open();
        start(work_ + u"/game"_s, work_ + u"/save"_s);
        press("place_settings");
        table_of(*window_).state = app::State::Playing;
        QVERIFY(!window_->close());
        QVERIFY(window_->isVisible());
        QVERIFY(play_shows());  // where it says what it waits for
        table_of(*window_).state = app::State::Finishing;
        QVERIFY(!window_->close());  // asked again: it still waits

        table_of(*window_).state = app::State::Ended;
        Q_EMIT window_->session().ended(ending(app::Ending::How::Left));
        QVERIFY(!window_->isVisible());

        // With no run it shuts at once, also while a start is checked, which then comes to nothing.
        qputenv("APP_FAKE_WAIT", "describe");
        open();
        type("start_experience", work_);
        type("start_save", work_);
        press("start_begin");
        QVERIFY(checking());
        QVERIFY(window_->close());
    }

    // Tab reaches every control that can be used, in the order they are read, and each has the
    // name that a screen reader speaks.
    void every_control_is_reached_and_named() {
        const auto reached = [this](const char* from) {
            QStringList names;
            find(from)->setFocus();
            const QWidget* first = QApplication::focusWidget();
            for (int i = 0; i < 40; ++i) {
                QWidget* here = QApplication::focusWidget();
                if (!here || (i > 0 && here == first)) break;
                QAccessibleInterface* spoken = QAccessible::queryAccessibleInterface(here);
                names << here->objectName() + u": "_s +
                             (spoken ? spoken->text(QAccessible::Name) : QString());
                QTest::keyClick(here, Qt::Key_Tab);
            }
            return names;
        };
        qputenv("APP_FAKE_EXIT", "1");
        qputenv("APP_FAKE_PROBLEMS", "a.toml:1:2: wrong");
        open();
        QCOMPARE(QApplication::focusWidget(), find("start_experience"));  // when it opens
        start(work_ + u"/game"_s, work_ + u"/save"_s);
        const QStringList bar = {u"place_play: Play"_s, u"place_settings: Settings"_s};
        const QStringList in_play = {
            u"start_experience: Game folder"_s,
            u"start_experience_browse: Choose the game folder"_s,
            u"start_save: Save folder"_s,
            u"start_save_browse: Choose the save folder"_s,
            u"start_begin: Start"_s,
            u"start_message: This game's files have problems, so it cannot be played."_s,
            u"start_problems: Problems"_s};
        QCOMPARE(reached("place_play"), bar + in_play);

        press("place_settings");
        const QStringList in_settings = {u"settings_engine: Engine"_s,
                                         u"settings_engine_browse: Choose the engine"_s,
                                         u"settings_text_size: Text size"_s};
        QCOMPARE(reached("place_play"), bar + in_settings);

        // And by the letter in its label. A button takes a moment to go down and up again.
        const auto by_letter = [this](Qt::Key key, const char* name) {
            QTest::keyClick(window_.get(), key, Qt::AltModifier);
            return QApplication::focusWidget() == find(name);
        };
        QVERIFY(by_letter(Qt::Key_X, "settings_text_size"));
        QVERIFY(by_letter(Qt::Key_E, "settings_engine"));
        QTest::keyClick(window_.get(), Qt::Key_P, Qt::AltModifier);
        QTRY_VERIFY(start_shows());
        QVERIFY(by_letter(Qt::Key_V, "start_save"));
        QVERIFY(by_letter(Qt::Key_G, "start_experience"));
        QVERIFY(by_letter(Qt::Key_R, "start_problems"));
        qunsetenv("APP_FAKE_EXIT");
        QTest::keyClick(window_.get(), Qt::Key_T, Qt::AltModifier);
        QTRY_VERIFY(play_shows());
        QTest::keyClick(window_.get(), Qt::Key_S, Qt::AltModifier);
        QTRY_VERIFY(find("settings_engine")->isVisible());
    }

    void a_small_window_hides_no_control() {
        qputenv("APP_FAKE_EXIT", "1");
        qputenv("APP_FAKE_PROBLEMS", "a.toml:1:2: wrong");
        open();
        QCOMPARE(window_->minimumSize(), QSize(700, 450));
        window_->resize(700, 450);
        start(work_ + u"/game"_s, work_ + u"/save"_s);
        const auto whole = [this](const QStringList& names) {
            for (const QString& name : names) {
                QWidget* control = window_->findChild<QWidget*>(name);
                QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
                if (!control->isVisible() ||
                    control->visibleRegion().boundingRect() != control->rect()) {
                    qWarning("%s cannot be seen whole", qPrintable(name));
                    return false;
                }
            }
            return true;
        };
        QCOMPARE(window_->size(), QSize(700, 450));
        QTRY_VERIFY(whole({u"place_play"_s, u"place_settings"_s, u"start_experience"_s,
                           u"start_experience_browse"_s, u"start_save"_s, u"start_save_browse"_s,
                           u"start_note"_s, u"start_begin"_s, u"start_message"_s,
                           u"start_problems"_s}));
        press("place_settings");
        QTRY_VERIFY(whole({u"settings_engine"_s, u"settings_engine_browse"_s,
                           u"settings_engine_note"_s, u"settings_text_size"_s}));
    }
};

QTEST_MAIN(WindowTest)
#include "window_test.moc"
