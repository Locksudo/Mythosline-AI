// app_play: the Play screen (screens/play_screen.hpp) with a session on a stand-in for the engine,
// which plays its part from a script that each test writes (tests/session/fake_engine.cpp says
// how), on the offscreen display.
//
// A script that ends in `wait` holds the session where it is, for the test to look at. What passes
// in an instant is caught as it is drawn (seen_).
#include <QAccessible>
#include <QAccessibleInterface>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLocale>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QTest>
#include <QTextEdit>
#include <QVBoxLayout>
#include <memory>

#include "core/start.hpp"
#include "screens/play_screen.hpp"
#include "screens/story_view.hpp"
#include "tests/session/watch.hpp"

using namespace app;
using namespace Qt::StringLiterals;

namespace {

using Script = QByteArrayList;

// ---- What the engine writes and reads ----

QByteArray json(const QJsonObject& message) {
    return QJsonDocument(message).toJson(QJsonDocument::Compact);
}

// One message of the kind `type`, with what is in `rest`.
QByteArray writes(const QString& type, QJsonObject rest = {}) {
    rest.insert(u"type"_s, type);
    return "< " + json(rest);
}

QByteArray reads(const QString& line) {
    return "> " + json({{u"type"_s, u"turn"_s}, {u"text"_s, line}});
}

const QByteArray kRetry = "> " + json({{u"type"_s, u"retry"_s}});

QJsonObject budget(qint64 used, const QJsonValue& ceiling = 50000, bool spent = false,
                   const QJsonValue& total = 91234) {
    return {{u"used"_s, used}, {u"ceiling"_s, ceiling}, {u"spent"_s, spent}, {u"total"_s, total}};
}

QJsonArray oil(int left) {
    return {QJsonObject{{u"label"_s, u"Oil"_s}, {u"text"_s, QString::number(left)}},
            QJsonObject{{u"label"_s, u"Lamp"_s}, {u"text"_s, u"<b>lit</b> & warm"_s}}};
}

QByteArray ready(const QJsonObject& other = {}) {
    QJsonObject message{{u"protocol"_s, 3},
                        {u"experience"_s, u"The Mill"_s},
                        {u"players"_s, QJsonArray{u"character.ash"_s}},
                        {u"continued"_s, false},
                        {u"opening"_s, false},
                        {u"waiting"_s, QJsonValue()},
                        {u"turn"_s, 0},
                        {u"budget"_s, budget(0)},
                        {u"status"_s, QJsonArray()}};
    for (auto field = other.begin(); field != other.end(); ++field) {
        message.insert(field.key(), field.value());
    }
    return writes(u"ready"_s, message);
}

const QString kLine = u"I wait by the door."_s;

QByteArray turn_start(const QString& line = kLine, int turn = 1) {
    return writes(u"turn_start"_s,
                  {{u"turn"_s, turn}, {u"player"_s, u"character.ash"_s}, {u"text"_s, line}});
}

QByteArray says(const QString& text, int reply = 1) {
    return writes(u"text"_s, {{u"reply"_s, reply}, {u"text"_s, text}});
}

QByteArray turn_end(const QString& narration, const QJsonObject& other = {}) {
    QJsonObject message{{u"narration"_s, narration}, {u"budget"_s, budget(1200)}};
    for (auto field = other.begin(); field != other.end(); ++field) {
        message.insert(field.key(), field.value());
    }
    return writes(u"turn_end"_s, message);
}

const QByteArray kDice = writes(
    u"action"_s, {{u"name"_s, u"action.listen"_s},
                  {u"rolls"_s, QJsonArray{QJsonObject{{u"sides"_s, 6},
                                                      {u"tag"_s, u"ear"_s},
                                                      {u"dice"_s, QJsonArray{5, 2}}}}}});
const QString kDiceLine = u"[action.listen: ear 5 2]"_s;
const QString kWhy = u"The Storyteller could not be reached: <timed> out"_s;
const QByteArray kNotice =
    writes(u"notice"_s, {{u"kind"_s, u"model_unreachable"_s}, {u"text"_s, kWhy}});
const QByteArray kPutBack = turn_end({}, {{u"put_back"_s, true}});
const QByteArray kPutBackSpent =
    turn_end({}, {{u"put_back"_s, true}, {u"budget"_s, budget(50001, 50000, true)}});
const QByteArray kOpening = writes(u"opening"_s, {{u"turn"_s, 1}});
const QByteArray kOpens = ready({{u"opening"_s, true}});
const QByteArray kRefusal =
    writes(u"error"_s, {{u"kind"_s, u"bad_message"_s}, {u"text"_s, u"It is <too> long."_s}});

QJsonObject waiting(const QString& kind) {
    if (kind == u"closing"_s) return {{u"kind"_s, kind}};
    return {{u"kind"_s, kind}, {u"player"_s, u"character.ash"_s}, {u"text"_s, kLine}};
}

// ---- What the screen says ----

const QString kThinking = u"The Storyteller is thinking."_s;
const QString kTurnWaits =
    u"This turn was not played, and nothing in it counts. Try it again with the same dice, or send "
    u"a new line, which drops this turn for good."_s;
const QString kOpeningWaits =
    u"The session's opening was not played. Nothing else can be played before it."_s;
const QString kClosingWaits =
    u"The session's closing was not played, and the session is still open. Try it again, or send a "
    u"new line, which drops the closing."_s;
const QString kSpent = u"This session has reached its limit of 50,000 tokens."_s;
const QString kFinishing =
    u"Finishing the turn before leaving, which can take a minute. You can stop at once instead: "
    u"the save still opens, but keeps whatever this turn has already changed, with no story for "
    u"it."_s;
const QString kLeft =
    u"You have left. The session is still open, and carries on when you next start this save."_s;
const QString kNotPlayed = u"[Not played: nothing in this turn counts.]"_s;

const QString kTryAgain = u"retry: Try again"_s;
const QString kCarryOn = u"carry_on: Carry on, up to 100,000 tokens"_s;
const QString kOpenAgain = u"open_again: Open the save again"_s;
const QString kBack = u"back_to_start: Back to the start"_s;

// What a screen reader speaks: a button's text has a letter marked with '&', and its name has not.
QString spoken(QWidget* control) {
    QAccessibleInterface* interface = QAccessible::queryAccessibleInterface(control);
    return interface ? interface->text(QAccessible::Name) : QString();
}

void press_key(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) {
    QTest::keyClick(QApplication::focusWidget(), key, modifiers);
}

// As the system sends it while the key is held down.
void repeat_enter() {
    QKeyEvent down(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, u"\r"_s, true);
    QApplication::sendEvent(QApplication::focusWidget(), &down);
    QKeyEvent up(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier, u"\r"_s, true);
    QApplication::sendEvent(QApplication::focusWidget(), &up);
}

}  // namespace

class PlayTest : public QObject {
    Q_OBJECT

    // The screen at one moment.
    struct Seen {
        State state;
        QString message;
        QStringList buttons;
        bool can_type;
        bool can_send;
    };

    QString work_;
    QString script_;
    std::unique_ptr<Session> session_;
    std::unique_ptr<PlayScreen> screen_;
    std::unique_ptr<Watch> watch_;
    QList<Seen> seen_;  // after each change

    void write_script(const Script& lines) {
        QFile file(script_);
        if (!file.open(QIODevice::WriteOnly) || file.write(lines.join('\n') + '\n') < 0) {
            qFatal("cannot write %s", qPrintable(script_));
        }
    }

    SessionOptions options(bool scripted = false) {
        SessionOptions made;
        made.engine = qEnvironmentVariable("APP_FAKE_ENGINE");
        made.experience = script_;
        if (scripted) {
            made.scripted = work_ + u"/case.toml"_s;
        } else {
            made.save = work_ + u"/a save"_s;
        }
        return made;
    }

    // Starts a session whose engine plays `lines`, as the window does: the keyboard first.
    void start(const Script& lines, bool scripted = false) {
        write_script(lines);
        screen_->setFocus();
        session_->start(options(scripted));
    }

    template <typename T = QWidget>
    T* find(const char* name) {
        T* found = screen_->findChild<T*>(QLatin1StringView(name));
        if (!found) qFatal("the screen has no %s of that kind", name);
        return found;
    }
    StoryView* story() { return find<StoryView>("story"); }
    QPlainTextEdit* line() { return find<QPlainTextEdit>("line"); }
    QString message() { return find<QLabel>("message")->text(); }
    QString text_of(const char* words) { return find<QTextEdit>(words)->toPlainText(); }
    bool can_press(const char* button) {
        return find(button)->isVisible() && find(button)->isEnabled();
    }
    bool has_keyboard(const char* name) { return QApplication::focusWidget() == find(name); }
    void press(const char* button) {
        QVERIFY2(can_press(button), button);
        QTest::mouseClick(find(button), Qt::LeftButton);
    }
    void type(const QString& text) {
        line()->setFocus();
        QTest::keyClicks(line(), text);
    }

    // The buttons beside the message that show, each with its text.
    QStringList buttons() {
        QStringList all;
        for (const char* name : {"retry", "carry_on", "stop", "open_again", "back_to_start"}) {
            if (!find(name)->isVisible()) continue;
            all << QLatin1StringView(name) + ": "_L1 + spoken(find(name));
        }
        return all;
    }

    // Letters that press a button: each has one of its own, and leaves Play and Settings theirs.
    void check_letters() {
        QStringList letters{u"Alt+P"_s, u"Alt+S"_s};
        for (const char* name : {"retry", "carry_on", "stop", "open_again", "back_to_start", "send",
                                 "leave"}) {
            if (!find(name)->isVisible()) continue;
            const QString letter =
                QKeySequence::mnemonic(find<QPushButton>(name)->text()).toString();
            QVERIFY2(!letter.isEmpty() && !letters.contains(letter), name);
            letters << letter;
        }
    }

    // A turn that is put back, up to where it waits.
    static Script put_back(const QByteArray& end = kPutBack) {
        return {ready(), reads(kLine), turn_start(), kDice, kNotice, end};
    }
    void play_put_back() {
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(!qEnvironmentVariableIsEmpty("APP_FAKE_ENGINE"));
        QVERIFY(!qEnvironmentVariableIsEmpty("APP_TEST_WORK"));
    }

    void init() {
        work_ = qEnvironmentVariable("APP_TEST_WORK") + u'/'
                + QLatin1StringView(QTest::currentTestFunction());
        if (QTest::currentDataTag()) work_ += u'/' + QLatin1StringView(QTest::currentDataTag());
        QVERIFY(QDir().mkpath(work_));
        script_ = work_ + u"/script"_s;
        seen_.clear();
        session_ = std::make_unique<Session>();
        screen_ = std::make_unique<PlayScreen>(*session_);
        watch_ = std::make_unique<Watch>(*session_);
        connect(session_.get(), &Session::changed, this, [this] {
            seen_.append({session_->table().state, message(), buttons(), line()->isEnabled(),
                          find("send")->isEnabled()});
        });
        screen_->resize(900, 600);
        screen_->show();
        screen_->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(screen_.get()));
    }

    void cleanup() {
        QLocale::setDefault(QLocale::c());
        screen_.reset();
        watch_.reset();
        session_.reset();  // which ends an engine that waits
    }

    void before_a_session() {
        QCOMPARE(message(), QString());
        QCOMPARE(buttons(), QStringList());
        QVERIFY(!line()->isEnabled());
        QVERIFY(!find("send")->isEnabled());
        QVERIFY(!find("leave")->isEnabled());
        QVERIFY(!find("status")->isVisible());
        QVERIFY(!find("tokens")->isVisible());
    }

    void a_turn_from_its_line_to_its_end() {
        const QString second = u"I knock."_s;
        start({ready({{u"status"_s, oil(3)}}), reads(kLine), turn_start(), kDice, says(u"Ra"_s),
               says(u"in."_s), turn_end(u"Rain."_s, {{u"status"_s, oil(2)}}), reads(second),
               "wait"});
        QCOMPARE(message(), u"Starting the game."_s);
        QCOMPARE(QApplication::focusWidget(), line());  // it can be typed in from the start
        QTest::keyClicks(line(), kLine);
        QVERIFY(!can_press("send"));

        // Before.
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(message(), QString());
        QCOMPARE(buttons(), QStringList());
        QVERIFY(can_press("send"));
        QVERIFY(can_press("leave"));
        QCOMPARE(text_of("status"), u"Oil: 3\nLamp: <b>lit</b> & warm"_s);
        QCOMPARE(text_of("tokens"), u"Tokens this session: 0 of 50,000\nWhole save: 91,234"_s);
        QCOMPARE(story()->toPlainText(), QString());

        // During: the line is gone from the box, and the next may be typed.
        seen_.clear();
        press_key(Qt::Key_Return);
        QCOMPARE(session_->table().state, State::Playing);
        QCOMPARE(message(), kThinking);
        QCOMPARE(line()->toPlainText(), QString());
        QVERIFY(can_press("leave"));
        QTest::keyClicks(line(), second);
        QVERIFY(!can_press("send"));
        press_key(Qt::Key_Return);  // too early
        QCOMPARE(line()->toPlainText(), second);

        // After.
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QStringList said;
        for (const Seen& moment : seen_) {
            QVERIFY(moment.can_type);
            QCOMPARE(moment.can_send, moment.state != State::Playing);
            QCOMPARE(moment.buttons, QStringList());
            said << moment.message;
        }
        // Sent, the turn's start, the dice, two pieces of narration, the end.
        QCOMPARE(said, QStringList({kThinking, kThinking, kThinking, {}, {}, {}}));
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u'\n' + kDiceLine + u"\nRain.\n"_s);
        QCOMPARE(text_of("status"), u"Oil: 2\nLamp: <b>lit</b> & warm"_s);
        QCOMPARE(text_of("tokens"), u"Tokens this session: 1,200 of 50,000\nWhole save: 91,234"_s);
        QVERIFY(has_keyboard("line"));
        press("send");
        QCOMPARE(session_->table().state, State::Playing);
        QCOMPARE(line()->toPlainText(), QString());
        QVERIFY(has_keyboard("line"));  // the button is off now
    }

    void a_line_of_several_lines() {
        const QString lines = u"I wait.\n\n  And I listen."_s;
        start({ready(), reads(lines), turn_start(lines), turn_end(u"Rain."_s), "wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        press_key(Qt::Key_Return);  // there is nothing to send
        type(u"  "_s);
        QVERIFY(!can_press("send"));
        press_key(Qt::Key_Return);
        QCOMPARE(session_->table().state, State::WaitingForLine);
        line()->clear();
        type(u"I wait."_s);
        press_key(Qt::Key_Return, Qt::ShiftModifier);
        press_key(Qt::Key_Enter, Qt::ShiftModifier | Qt::KeypadModifier);
        type(u"  And I listen."_s);
        QCOMPARE(line()->toPlainText(), lines);
        press_key(Qt::Key_Enter, Qt::KeypadModifier);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), u"You: "_s + lines + u"\nRain.\n"_s);
    }

    // The keyboard goes back to the line box, from wherever it is in the screen.
    void the_keyboard_comes_back() {
        start({ready(), reads(kLine), turn_start(), turn_end(u"Rain."_s), "wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        story()->setFocus();
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QVERIFY(has_keyboard("line"));
        // But only at the turn's end.
        story()->setFocus();
        line()->setPlainText(kLine);
        QVERIFY(has_keyboard("story"));
    }

    // What the session is doing: every row of the brief's choice 6.
    void says_what_goes_on_data() {
        QTest::addColumn<Script>("script");
        QTest::addColumn<bool>("scripted");
        QTest::addColumn<bool>("send");  // the line is typed and sent once it can be
        QTest::addColumn<State>("state");
        QTest::addColumn<QString>("message");
        QTest::addColumn<QStringList>("buttons");
        const auto row = [](const char* name, const Script& script, State state,
                            const QString& message, const QStringList& buttons = {},
                            bool send = false, bool scripted = false) {
            QTest::newRow(name) << script + Script{"wait"} << scripted << send << state << message
                                << buttons;
        };
        const QJsonObject spent{{u"budget"_s, budget(50001, 50000, true)}};
        const auto holding = [](const QString& kind, QJsonObject other = {}) {
            other.insert(u"waiting"_s, waiting(kind));
            other.insert(u"continued"_s, true);
            return ready(other);
        };
        row("starting", {}, State::Starting, u"Starting the game."_s, {u"stop: Cancel"_s});
        row("waiting for a line", {ready()}, State::WaitingForLine, {});
        row("thinking", {kOpens, kOpening}, State::Playing, kThinking);
        row("summing up", {ready(), reads(kLine), turn_start(), writes(u"summarising"_s)},
            State::Playing,
            u"The Storyteller is summing up earlier turns first, so this turn takes longer."_s, {},
            true);
        row("narrating", {kOpens, kOpening, says(u"Ra"_s)}, State::Playing, {});
        row("narration withdrawn",
            {kOpens, kOpening, says(u"Ra"_s), writes(u"discard"_s, {{u"reply"_s, 1}})},
            State::Playing, kThinking);
        row("a turn waits", put_back(), State::TurnWaits, kWhy + u'\n' + kTurnWaits, {kTryAgain},
            true);
        row("a turn waits since an earlier run", {holding(u"turn"_s)}, State::TurnWaits, kTurnWaits,
            {kTryAgain});
        row("an opening waits", {kOpens, kOpening, kNotice, kPutBack}, State::TurnWaits,
            kWhy + u'\n' + kOpeningWaits, {kTryAgain});
        row("a closing waits", {holding(u"closing"_s)}, State::TurnWaits, kClosingWaits,
            {kTryAgain});
        row("the ceiling", {ready(spent)}, State::WaitingForLine, kSpent, {kCarryOn});
        row("the ceiling, and a turn waits", put_back(kPutBackSpent), State::TurnWaits, kSpent,
            {kCarryOn}, true);
        row("the ceiling, and an opening waits", {kOpens, kOpening, kNotice, kPutBackSpent},
            State::TurnWaits, kSpent, {kCarryOn});
        row("the ceiling, and a closing waits", {holding(u"closing"_s, spent)}, State::TurnWaits,
            kClosingWaits, {kTryAgain});
        row("the ceiling of a scripted session", {ready(spent)}, State::WaitingForLine, kSpent, {},
            false, true);
    }
    void says_what_goes_on() {
        QFETCH(Script, script);
        QFETCH(bool, scripted);
        QFETCH(bool, send);
        QFETCH(State, state);
        QFETCH(QString, message);
        QFETCH(QStringList, buttons);
        start(script, scripted);
        if (send) {
            QCOMPARE(watch_->reach(State::WaitingForLine), QString());
            type(kLine);
            press_key(Qt::Key_Return);
        }
        QCOMPARE(watch_->reach(state), QString());
        QTRY_COMPARE(this->message(), message);
        QCOMPARE(this->buttons(), buttons);
        QCOMPARE(find<QLabel>("message")->textFormat(), Qt::PlainText);
        check_letters();

        // What can be typed in and sent.
        const Table& table = session_->table();
        const bool opening_waits = state == State::TurnWaits
                                   && table.story.constLast().kind == Entry::Kind::Opening;
        QCOMPARE(line()->isEnabled(), !opening_waits);
        line()->setPlainText(kLine);
        QCOMPARE(can_press("send"), allowed(table).say);
        QCOMPARE(spoken(find("send")), state == State::TurnWaits && !opening_waits
                                           ? u"Send, and drop the waiting turn"_s
                                           : u"Send"_s);
        QVERIFY(can_press("leave"));
    }

    void cancelling_the_start() {
        start({"wait"});
        press("stop");
        QCOMPARE(message(), QString());
        QCOMPARE(watch_->end(), u"Stopped"_s);
        QCOMPARE(message(), u"The engine was stopped."_s);
    }

    void trying_again() {
        start(put_back()
              + Script{kRetry, turn_start(), kDice, says(u"Rain."_s), turn_end(u"Rain."_s),
                       "wait"});
        play_put_back();
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u'\n' + kDiceLine + u"\n["_s + kWhy
                                             + u"]\n"_s + kNotPlayed + u'\n');
        find("retry")->setFocus();
        press_key(Qt::Key_Return);
        QCOMPARE(session_->table().state, State::Playing);
        QCOMPARE(message(), kThinking);
        QCOMPARE(buttons(), QStringList());
        QVERIFY(has_keyboard("line"));  // the button is gone
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u'\n' + kDiceLine + u"\nRain.\n"_s);
        QCOMPARE(message(), QString());
    }

    void a_new_line_takes_a_second_press() {
        const QString other = u"I walk away."_s;
        start(put_back() + Script{reads(other), turn_start(other), turn_end(u"Rain."_s), "wait"});
        play_put_back();
        QVERIFY(has_keyboard("line"));
        press_key(Qt::Key_Return);  // with nothing typed
        QVERIFY(has_keyboard("line"));

        QTest::keyClicks(line(), other);
        press_key(Qt::Key_Return);
        QCOMPARE(session_->table().state, State::TurnWaits);
        QCOMPARE(line()->toPlainText(), other);
        QVERIFY(has_keyboard("send"));
        QCOMPARE(spoken(find("send")), u"Send, and drop the waiting turn"_s);
        for (int i = 0; i < 30; ++i) repeat_enter();  // the key is held down
        QCOMPARE(session_->table().state, State::TurnWaits);
        QCOMPARE(line()->toPlainText(), other);

        press_key(Qt::Key_Return);
        QCOMPARE(session_->table().state, State::Playing);
        QCOMPARE(line()->toPlainText(), QString());
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QVERIFY(has_keyboard("line"));
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u'\n' + kDiceLine + u"\n["_s + kWhy
                                             + u"]\n"_s + kNotPlayed + u"\n\nYou: "_s + other
                                             + u"\nRain.\n"_s);
        QCOMPARE(spoken(find("send")), u"Send"_s);
    }

    // Enter that is still held down from the line that was put back sends nothing by itself.
    void holding_enter_sends_once() {
        start(put_back() + Script{"wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        QTest::keyPress(line(), Qt::Key_Return);
        type(u"More."_s);
        for (int i = 0; i < 5; ++i) repeat_enter();
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
        for (int i = 0; i < 5; ++i) repeat_enter();
        QCOMPARE(session_->table().state, State::TurnWaits);
        QCOMPARE(line()->toPlainText(), u"More."_s);
        QVERIFY(has_keyboard("line"));
    }

    void an_opening_that_was_put_back() {
        start({kOpens, kOpening, kDice, kNotice, kPutBack, kRetry, kOpening, kDice,
               says(u"Dusk."_s), turn_end(u"Dusk."_s), "wait"});
        QTest::keyClicks(line(), u"I be"_s);  // ready to go on
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
        QVERIFY(!line()->isEnabled());
        QVERIFY(!find("send")->isEnabled());
        QVERIFY(has_keyboard("story"));  // where a key that was meant for the line does nothing
        QTest::keyClicks(QApplication::focusWidget(), u"gin "_s);
        QCOMPARE(session_->table().state, State::TurnWaits);
        QCOMPARE(story()->toPlainText(),
                 kDiceLine + u"\n["_s + kWhy + u"]\n"_s + kNotPlayed + u'\n');
        press("retry");
        QVERIFY(line()->isEnabled());
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), kDiceLine + u"\nDusk.\n"_s);
        QCOMPARE(line()->toPlainText(), u"I be"_s);  // what was typed is still there
    }

    // The line box went off under the keyboard while the opening waited. It has it again once a line
    // can be sent, also when the button that tried again was pressed by its letter, from the story.
    void the_keyboard_comes_back_after_an_opening() {
        start({kOpens, kOpening, kNotice, kPutBack, kRetry, kOpening, kNotice, kPutBack, kRetry,
               kOpening, turn_end(u"Dusk."_s), "wait"});
        for (int i = 0; i < 2; ++i) {
            QCOMPARE(watch_->reach(State::TurnWaits), QString());
            QVERIFY(has_keyboard("story"));
            seen_.clear();
            QTest::keyClick(screen_.get(), Qt::Key_T, Qt::AltModifier);
            QTRY_VERIFY(!seen_.isEmpty());  // a button takes a moment to go down and up again
        }
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QVERIFY(has_keyboard("line"));
        // Someone who went to the story by themselves stays there.
        story()->setFocus();
        line()->setPlainText(kLine);
        QVERIFY(has_keyboard("story"));
    }

    void a_refused_line_comes_back() {
        const QString longer = u"I wait.\nAnd wait."_s;
        start({ready(), reads(longer), kRefusal, reads(kLine), kRefusal, reads(kLine), turn_start(),
               turn_end(u"Rain."_s), "wait"});
        const QString refused = u"The engine did not take that line: It is <too> long."_s;
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(u"I wait."_s);
        press_key(Qt::Key_Return, Qt::ShiftModifier);
        type(u"And wait."_s);
        press_key(Qt::Key_Return);
        QCOMPARE(line()->toPlainText(), QString());
        QTRY_COMPARE(message(), refused);
        QCOMPARE(line()->toPlainText(), longer);
        QCOMPARE(buttons(), QStringList());
        QVERIFY(has_keyboard("line"));
        QVERIFY(can_press("send"));

        // Something was typed since, and typing goes on where it was.
        line()->setPlainText(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(message(), kThinking);
        QTest::keyClicks(line(), u"I kn"_s);
        QTRY_COMPARE(message(), refused);
        QTest::keyClicks(line(), u"ock."_s);
        QCOMPARE(line()->toPlainText(), kLine + u"\nI knock."_s);

        line()->setPlainText(kLine);
        QCOMPARE(message(), refused);  // until something is sent
        press_key(Qt::Key_Return);
        QCOMPARE(message(), kThinking);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(message(), QString());
        QCOMPARE(line()->toPlainText(), QString());
    }

    // Then the turn waits as it did, and the screen still says so.
    void a_line_refused_while_a_turn_waits() {
        start(put_back() + Script{reads(u"No."_s), kRefusal, kRetry, kRefusal, "wait"});
        play_put_back();
        type(u"No."_s);
        press_key(Qt::Key_Return);
        press_key(Qt::Key_Return);
        const QString still = u'\n' + kWhy + u'\n' + kTurnWaits;
        QTRY_COMPARE(message(),
                     u"The engine did not take that line: It is <too> long."_s + still);
        QCOMPARE(buttons(), QStringList{kTryAgain});
        QCOMPARE(line()->toPlainText(), u"No."_s);
        press("retry");
        QTRY_COMPARE(message(), u"The engine did not take that: It is <too> long."_s + still);
        QCOMPARE(line()->toPlainText(), u"No."_s);
    }

    void carrying_on_past_the_ceiling() {
        start({ready(), reads(kLine), turn_start(),
               turn_end(u"Rain."_s, {{u"budget"_s, budget(50001, 50000, true)}}), "end"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(message(), kSpent);
        const QString shown = u"You: "_s + kLine + u"\nRain.\n"_s;
        QCOMPARE(story()->toPlainText(), shown);

        write_script({"arg 5 --session-tokens", "arg 6 100000",
                      ready({{u"continued"_s, true}, {u"turn"_s, 1},
                             {u"budget"_s, budget(50001, 100000)}}),
                      reads(kLine), turn_start(kLine, 2), turn_end(u"More rain."_s), "wait"});
        type(kLine);
        QVERIFY(!can_press("send"));
        seen_.clear();
        press("carry_on");
        QCOMPARE(message(), QString());
        QVERIFY(!can_press("leave"));
        QTRY_VERIFY(can_press("send"));
        QCOMPARE(message(), QString());
        QCOMPARE(buttons(), QStringList());
        QCOMPARE(story()->toPlainText(), shown);
        QCOMPARE(line()->toPlainText(), kLine);
        QVERIFY(has_keyboard("line"));
        QCOMPARE(text_of("tokens"),
                 u"Tokens this session: 50,001 of 100,000\nWhole save: 91,234"_s);
        QVERIFY(!find("continued_note")->isVisible());  // the story is there
        for (const Seen& moment : seen_) QVERIFY(moment.can_type);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), shown + u"\nYou: "_s + kLine + u"\nMore rain.\n"_s);
        QCOMPARE(watch_->endings.size(), 0);
    }

    void carrying_on_with_a_turn_that_waits() {
        start(put_back(kPutBackSpent) + Script{"end"});
        play_put_back();
        QCOMPARE(message(), kSpent);
        QCOMPARE(buttons(), QStringList{kCarryOn});
        write_script({"arg 6 100000",
                      ready({{u"continued"_s, true}, {u"waiting"_s, waiting(u"turn"_s)},
                             {u"budget"_s, budget(50001, 100000)}}),
                      kRetry, turn_start(), turn_end(u"Rain."_s), "wait"});
        press("carry_on");
        QTRY_COMPARE(buttons(), QStringList{kTryAgain});
        QCOMPARE(message(), kWhy + u'\n' + kTurnWaits);
        QCOMPARE(session_->table().story.size(), 1);
        press("retry");
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u"\nRain.\n"_s);
    }

    // While the save is opened again the table holds the story alone. What stood beside it stays
    // on screen meanwhile, and is never "0 tokens".
    void the_side_while_it_opens_again() {
        const QString before = u"Tokens this session: 1,200 of 50,000\nWhole save: 91,234"_s;
        start({ready(), reads(kLine), turn_start(), turn_end(u"Rain."_s, {{u"status"_s, oil(3)}}),
               "exit 5"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->end(), u"Died"_s);
        write_script({"wait"});
        press("open_again");
        QCOMPARE(session_->table().state, State::Starting);
        QCOMPARE(text_of("tokens"), before);
        QVERIFY(text_of("status").startsWith(u"Oil: 3"_s));
        press("stop");
        QTRY_COMPARE(watch_->endings.size(), 2);
        QCOMPARE(text_of("tokens"), before);

        // With no story yet it is a beginning like any other, with nothing to show.
        start({ready({{u"budget"_s, budget(50001, 50000, true)}, {u"status"_s, oil(3)}}), "end"});
        QTRY_COMPARE(buttons(), QStringList{kCarryOn});
        write_script({"wait"});
        press("carry_on");
        QCOMPARE(watch_->reach(State::Starting), QString());
        QVERIFY(!find("tokens")->isVisible());
        QVERIFY(!find("status")->isVisible());
    }

    void leaving() {
        start({ready(), "end"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QVERIFY(find("leave")->toolTip().contains(u"stays open"_s));
        QVERIFY(find("leave")->toolTip().contains(u"no closing turn"_s));
        press("leave");
        QCOMPARE(session_->table().state, State::Finishing);
        QCOMPARE(message(), QString());  // it ends in a moment
        QCOMPARE(buttons(), QStringList());
        QVERIFY(!can_press("leave"));
        QCOMPARE(watch_->end(), u"Left"_s);
        QCOMPARE(message(), kLeft);
    }

    void leaving_during_a_turn() {
        start({ready(), reads(kLine), "end", turn_start(), says(u"Rain."_s), turn_end(u"Rain."_s)});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        press("leave");
        QCOMPARE(watch_->end(), u"Left"_s);
        const QStringList stop{u"stop: Stop at once"_s};
        bool said = false;
        for (const Seen& moment : seen_) {
            said |= moment.message == kFinishing && moment.buttons == stop;
        }
        QVERIFY(said);  // before the first words and after them
        QCOMPARE(story()->toPlainText(), u"You: "_s + kLine + u"\nRain.\n"_s);
        QCOMPARE(text_of("tokens"), u"Tokens this session: 1,200 of 50,000\nWhole save: 91,234"_s);
        QCOMPARE(message(), kLeft);
    }

    void stopping_at_once() {
        start({ready(), reads(kLine), turn_start(), says(u"Ra"_s), "wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QTRY_COMPARE(story()->toPlainText(), u"You: "_s + kLine + u"\nRa\n"_s);
        press("leave");
        QCOMPARE(message(), kFinishing);
        QCOMPARE(buttons(), QStringList{u"stop: Stop at once"_s});
        check_letters();
        QVERIFY(has_keyboard("line"));  // Leave is off
        press("stop");
        QCOMPARE(watch_->end(), u"Stopped"_s);
        QCOMPARE(story()->toPlainText(),
                 u"You: "_s + kLine
                     + u"\nRa\n[The engine stopped before this turn was finished.]\n"_s);
        QCOMPARE(message(), u"The engine was stopped."_s);
        QCOMPARE(buttons(), QStringList({kOpenAgain, kBack}));
    }

    // How a run ended: every row of the brief's choice 10. The engine plays a turn first.
    void says_how_it_ended_data() {
        QTest::addColumn<Script>("script");
        QTest::addColumn<QString>("pressed");
        QTest::addColumn<QString>("how");
        QTest::addColumn<QString>("message");
        QTest::addColumn<QStringList>("buttons");
        const auto row = [](const char* name, const Script& script, const QString& pressed,
                            const QString& how, const QString& message,
                            const QStringList& buttons) {
            QTest::newRow(name) << script << pressed << how << message << buttons;
        };
        row("left", {"end"}, u"leave"_s, u"Left"_s, kLeft, {kBack});
        row("closed",
            {"> " + json({{u"type"_s, u"close"_s}}), writes(u"closing"_s, {{u"turn"_s, 2}}),
             turn_end(u"Dawn."_s)},
            u"close"_s, u"Closed"_s, u"The session is closed."_s, {kBack});
        row("failed",
            {writes(u"error"_s, {{u"kind"_s, u"failed"_s}, {u"text"_s, u"The <disk> is full."_s}}),
             "exit 1"},
            {}, u"Failed"_s, u"The engine could not go on: The <disk> is full."_s,
            {kOpenAgain, kBack});
        row("died", {"exit 5"}, {}, u"Died"_s, u"The engine stopped unexpectedly."_s,
            {kOpenAgain, kBack});
        row("died, and said why", {"! <b>One</b>.\r", "! Two.\r", "exit 5"}, {}, u"Died"_s,
            u"The engine stopped unexpectedly.\n<b>One</b>.\nTwo."_s, {kOpenAgain, kBack});
    }
    void says_how_it_ended() {
        QFETCH(Script, script);
        QFETCH(QString, pressed);
        QFETCH(QString, how);
        QFETCH(QString, message);
        QFETCH(QStringList, buttons);
        start(Script{ready(), reads(kLine), turn_start(), turn_end(u"Rain."_s)} + script);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        if (!pressed.isEmpty()) {
            QCOMPARE(watch_->reach(State::WaitingForLine), QString());
            if (pressed == u"leave"_s) press("leave");
            else QVERIFY(session_->close());  // this stage has no button for it
        }
        QCOMPARE(watch_->end().section(u':', 0, 0), how);
        QCOMPARE(this->message(), message);
        QCOMPARE(this->buttons(), buttons);
        check_letters();
        QVERIFY(!line()->isEnabled());
        QVERIFY(!find("send")->isEnabled());
        QVERIFY(!find("leave")->isEnabled());
        QVERIFY(story()->toPlainText().startsWith(u"You: "_s + kLine));
        QVERIFY(has_keyboard("story"));

        QSignalSpy back(screen_.get(), &PlayScreen::back_to_start);
        press("back_to_start");
        QCOMPARE(back.size(), 1);
    }

    void opening_the_save_again() {
        start({ready(), reads(kLine), turn_start(), says(u"Ra"_s), "exit 5"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->end(), u"Died"_s);
        const QString shown = story()->toPlainText();
        QVERIFY(shown.contains(u"Ra\n[The engine stopped"_s));

        // It cannot start: another program has the save.
        const QString open = u"The save is open elsewhere."_s;
        write_script({"! save.toml:1:2: a <problem>", "! " + open.toUtf8(),
                      writes(u"error"_s, {{u"kind"_s, u"failed"_s}, {u"reason"_s, u"save_open"_s},
                                          {u"text"_s, open}}),
                      "exit 1"});
        press("open_again");
        QCOMPARE(message(), u"Starting the game."_s);
        QCOMPARE(buttons(), QStringList{u"stop: Cancel"_s});
        QVERIFY(has_keyboard("line"));
        QTRY_COMPARE(watch_->endings.size(), 2);
        QCOMPARE(watch_->ending(), u"NotStarted"_s);
        QCOMPARE(message(), open + u'\n' + advice(u"save_open"_s, session_->options())
                                              + u"\nsave.toml:1:2: a <problem>"_s);
        QCOMPARE(buttons(), QStringList({kOpenAgain, kBack}));
        QCOMPARE(story()->toPlainText(), shown);
        // How the run before had ended was not said again on the way.
        for (const Seen& moment : seen_) QVERIFY(!moment.message.contains(u"unexpectedly"_s));

        write_script({"args 4", ready({{u"continued"_s, true}, {u"status"_s, oil(1)}}), "wait"});
        press("open_again");
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(story()->toPlainText(), shown);
        QCOMPARE(message(), QString());
        QCOMPARE(buttons(), QStringList());
        QVERIFY(text_of("status").startsWith(u"Oil: 1"_s));
        QVERIFY(!find("continued_note")->isVisible());
    }

    // With no save there is nothing to open again.
    void a_scripted_session_that_ends() {
        start({ready(), "exit 5"}, true);
        QCOMPARE(watch_->end(), u"Died"_s);
        QCOMPARE(buttons(), QStringList{kBack});
    }

    void a_run_that_does_not_start() {
        start({writes(u"error"_s, {{u"kind"_s, u"failed"_s}, {u"text"_s, u"No such game."_s}}),
               "! No such game.", "exit 1"});
        QCOMPARE(watch_->end(), u"NotStarted"_s);
        QCOMPARE(message(), u"No such game."_s);
        QCOMPARE(buttons(), QStringList{kBack});
    }

    void a_game_that_is_continued() {
        start({ready({{u"continued"_s, true}, {u"turn"_s, 4}, {u"waiting"_s, waiting(u"turn"_s)}}),
               kRetry, turn_start(), turn_end(u"Rain."_s), "wait"});
        QVERIFY(!find("continued_note")->isVisible());
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
        QVERIFY(find("continued_note")->isVisible());
        QCOMPARE(find<QLabel>("continued_note")->text(),
                 u"The story so far is in the save. This version of the app shows it from here "
                 u"on."_s);
        press("retry");
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QVERIFY(find("continued_note")->isVisible());
    }

    void another_game_begins_afresh() {
        start({ready({{u"continued"_s, true}, {u"status"_s, oil(3)}}), reads(kLine), turn_start(),
               "exit 5"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->end(), u"Died"_s);
        start({"wait"});
        QCOMPARE(story()->toPlainText(), QString());
        QCOMPARE(message(), u"Starting the game."_s);
        QVERIFY(!find("status")->isVisible());
        QVERIFY(!find("tokens")->isVisible());
        QVERIFY(!find("continued_note")->isVisible());
        QCOMPARE(QApplication::focusWidget(), line());
    }

    void the_tokens_data() {
        QTest::addColumn<QJsonObject>("budget");
        QTest::addColumn<QString>("text");
        QTest::newRow("all")
            << budget(41250, 2000000, false, 1234567)
            << u"Tokens this session: 41,250 of 2,000,000\nWhole save: 1,234,567"_s;
        QTest::newRow("no ceiling") << budget(999, QJsonValue(), false, 1000)
                                    << u"Tokens this session: 999\nWhole save: 1,000"_s;
        QTest::newRow("no total") << budget(1000, 50000, false, QJsonValue())
                                  << u"Tokens this session: 1,000 of 50,000"_s;
    }
    void the_tokens() {
        QFETCH(QJsonObject, budget);
        QFETCH(QString, text);
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        QCOMPARE(QLocale().toString(1000), u"1.000"_s);
        start({ready({{u"budget"_s, budget}}), "wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(text_of("tokens"), text);
    }

    void the_ceiling_in_german() {
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        start({ready({{u"budget"_s, budget(50001, 50000, true)}}), "wait"});
        QTRY_COMPARE(message(), kSpent);
        QCOMPARE(buttons(), QStringList{kCarryOn});
    }

    // Tab reaches every control that can be used, in the order they are read, and each has the name
    // that a screen reader speaks.
    void every_control_is_reached_and_named() {
        const auto reached = [this] {
            QStringList names;
            story()->setFocus();
            for (int i = 0; i < 40; ++i) {
                QWidget* here = QApplication::focusWidget();
                if (i > 0 && here == story()) break;
                names << here->objectName() + u": "_s + spoken(here);
                QTest::keyClick(here, Qt::Key_Tab);
            }
            return names;
        };
        const QStringList side{u"status: Status"_s, u"tokens: Tokens"_s};
        const QString leave = u"leave: Leave"_s;
        start(Script{ready({{u"status"_s, oil(3)}}), reads(kLine), turn_start(), kNotice,
                     kPutBackSpent, "end"});
        QCOMPARE(reached(), QStringList({u"story: Story"_s, u"line: Your line"_s, u"stop: Cancel"_s,
                                         leave}));
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        QCOMPARE(reached(), QStringList({u"story: Story"_s, u"line: Your line"_s}) + side
                                + QStringList{leave});
        line()->setPlainText(kLine);
        QCOMPARE(reached(), QStringList({u"story: Story"_s, u"line: Your line"_s, u"send: Send"_s})
                                + side + QStringList{leave});
        press("send");
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
        QCOMPARE(reached(), QStringList({u"story: Story"_s, u"line: Your line"_s, kCarryOn}) + side
                                + QStringList{leave});

        write_script(
            {ready({{u"waiting"_s, waiting(u"turn"_s)}, {u"status"_s, oil(3)}}), "exit 5"});
        press("carry_on");
        line()->setPlainText(kLine);
        QStringList waits;
        connect(session_.get(), &Session::changed, screen_.get(), [&] {
            if (session_->table().state == State::TurnWaits) waits = reached();
        });
        QCOMPARE(watch_->end(), u"Died"_s);
        QCOMPARE(waits, QStringList({u"story: Story"_s, u"line: Your line"_s,
                                     u"send: Send, and drop the waiting turn"_s, kTryAgain})
                            + side + QStringList{leave});
        // Now the message too, since it may hold a command to copy.
        QCOMPARE(reached(), QStringList({u"story: Story"_s,
                                         u"message: The engine stopped unexpectedly."_s, kOpenAgain,
                                         kBack})
                                + side);
        QCOMPARE(QAccessible::queryAccessibleInterface(find("tokens"))->text(QAccessible::Value),
                 text_of("tokens"));  // what it says, beside its name
    }

    // From what comes before the screen, as the window's bar does, Tab goes to the story, although
    // the screen passes the keyboard it is given to the line box.
    void tab_comes_in_at_the_story() {
        QWidget window;
        auto* before = new QPushButton(u"Before"_s, &window);
        auto* layout = new QVBoxLayout(&window);
        layout->addWidget(before);
        layout->addWidget(screen_.get());
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        start({ready(), "wait"});
        QVERIFY(has_keyboard("line"));
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        before->setFocus();
        press_key(Qt::Key_Tab);
        QVERIFY(has_keyboard("story"));
        press_key(Qt::Key_Tab);
        QVERIFY(has_keyboard("line"));
        press_key(Qt::Key_Backtab, Qt::ShiftModifier);
        QVERIFY(has_keyboard("story"));
        press_key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(QApplication::focusWidget(), before);
        screen_->setFocus();
        QVERIFY(has_keyboard("line"));

        layout->removeWidget(screen_.get());
        screen_->setParent(nullptr);
    }

    void a_letter_presses_a_button() {
        start(put_back() + Script{kRetry, turn_start(), turn_end(u"Rain."_s), "end"});
        play_put_back();
        QTest::keyClick(screen_.get(), Qt::Key_T, Qt::AltModifier);
        QTRY_COMPARE(story()->toPlainText(), u"You: "_s + kLine + u"\nRain.\n"_s);
        QTest::keyClick(screen_.get(), Qt::Key_L, Qt::AltModifier);
        QTRY_COMPARE(message(), kLeft);
    }

    // The story has all the room that nothing else needs, also where everything is in one column.
    void the_story_has_the_room_that_is_left() {
        QFont large;
        large.setPointSize(24);
        screen_->setFont(large);
        start({ready({{u"status"_s, oil(3)}}), "wait"});
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        // Counted in letters, as the screen itself does: how wide one is differs between systems.
        const QFontMetrics letters = screen_->fontMetrics();
        const int narrow = 50 * letters.averageCharWidth();
        const int wide = 90 * letters.averageCharWidth();
        const int low = 20 * letters.lineSpacing();
        const int high = 30 * letters.lineSpacing();
        for (const QSize size : {QSize(narrow, low), QSize(narrow, high), QSize(wide, high)}) {
            screen_->resize(size);
            // The last thing on the screen is at its foot, and the first one at its head.
            const QWidget* last = find(size.width() == wide ? "line" : "leave");
            QTRY_COMPARE_GE(last->mapTo(screen_.get(), last->rect().bottomLeft()).y(),
                            size.height() - 2);
            QCOMPARE_LE(last->mapTo(screen_.get(), last->rect().bottomLeft()).y(), size.height());
            QCOMPARE(story()->mapTo(screen_.get(), QPoint()).y(), 0);
        }
    }

    // In the smallest window, which leaves the screen about this much, everything is whole or can
    // be scrolled to; and with letters of 24 points, whatever has the keyboard shows whole.
    void a_small_window_hides_no_control() {
        QJsonArray many;
        for (int i = 0; i < 60; ++i) {
            many << QJsonObject{{u"label"_s, u"Track %1"_s.arg(i)}, {u"text"_s, u"2 of 5"_s}};
        }
        start(Script{ready({{u"status"_s, oil(3)}}), reads(kLine), turn_start(), kNotice,
                     turn_end({}, {{u"put_back"_s, true}, {u"status"_s, many}}), "wait"});
        const auto whole = [this](const char* name) {
            const QWidget* control = find(name);
            return control->isVisible()
                   && control->visibleRegion().boundingRect() == control->rect();
        };
        screen_->resize(540, 430);
        QCOMPARE(watch_->reach(State::WaitingForLine), QString());
        for (const char* name : {"story", "line", "send", "status", "tokens", "leave"}) {
            QTRY_VERIFY2(whole(name), name);
        }
        type(kLine);
        press_key(Qt::Key_Return);
        QCOMPARE(watch_->reach(State::TurnWaits), QString());
        for (const char* name : {"story", "message", "retry", "line", "send"}) {
            QTRY_VERIFY2(whole(name), name);
        }
        line()->setPlainText(kLine);
        for (const int points : {QFontInfo(QFont()).pointSize(), 24}) {
            QFont font;
            font.setPointSize(points);
            screen_->setFont(font);
            for (const char* name : {"story", "line", "send", "retry", "tokens", "leave"}) {
                find(name)->setFocus(Qt::TabFocusReason);
                const QString which = u"%1 at %2"_s.arg(QLatin1StringView(name)).arg(points);
                QTRY_VERIFY2(whole(name), qPrintable(which));
            }
        }
        // In a wide window everything is side by side again.
        screen_->setFont(QFont());
        screen_->resize(1000, 600);
        QTRY_VERIFY(find("leave")->visibleRegion().isEmpty());  // below the sixty lines
        QTRY_VERIFY(whole("story") && whole("send"));
        const auto right_of = [this](const char* name, const char* other) {
            return find(name)->mapTo(screen_.get(), QPoint()).x()
                   > find(other)->mapTo(screen_.get(), QPoint(find(other)->width() - 1, 0)).x();
        };
        QTRY_VERIFY(right_of("send", "line"));
        QTRY_VERIFY(right_of("retry", "message"));
        QTRY_VERIFY(right_of("tokens", "story"));
    }
};

QTEST_MAIN(PlayTest)
#include "play_test.moc"
