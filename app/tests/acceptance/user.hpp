// What app_acceptance and app_memory share: the turns of a test case, and someone who plays them at
// the app's window, by its controls alone.
#pragma once
#include <QApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLatin1StringView>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QVariant>
#include <QWidget>
#include <memory>
#include <utility>

#include "core/launch.hpp"
#include "screens/main_window.hpp"

// ---- Test cases ----

struct Turn {
    enum class Kind { Opening, Line, Retry, Closing };
    Kind kind = Kind::Line;
    QString line;       // Line: what the player types
    QString narration;  // what the narrator answers
    QString failure;    // or why the model did not: then the turn is put back
};

struct Scene {
    QList<qint64> dice;  // the dice it rolls, in order; empty when it has a seed instead
    QList<Turn> turns;
};

// Reads the test case at `path`: the few keys above, each on a line of its own, as the cases that
// are played here have them.
inline Scene read_scene(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) qFatal("cannot read %s", qPrintable(path));
    // A TOML string in double quotes, and a list of numbers, are written as JSON writes them.
    const auto after = [](const QByteArray& line, const char* key) {
        const QByteArray value = line.sliced(line.indexOf(key) + qstrlen(key)).trimmed();
        return QJsonDocument::fromJson(value.startsWith('[') ? value : '[' + value + ']').array();
    };
    Scene scene;
    const QList<QByteArray> lines = file.readAll().split('\n');
    for (const QByteArray& whole : lines) {
        const QByteArray line = whole.trimmed();
        if (line == "[opening]" || line == "[[turn]]") {
            scene.turns.append(Turn());
            if (line == "[opening]") scene.turns.last().kind = Turn::Kind::Opening;
        } else if (line.startsWith("dice = ")) {
            const QJsonArray dice = after(line, "dice =");
            for (const QJsonValue& die : dice) scene.dice.append(die.toInteger());
        }
        if (scene.turns.isEmpty()) continue;
        Turn& turn = scene.turns.last();
        if (line.startsWith("player = ")) {
            turn.line = after(line, "player =")[0].toString();
        } else if (line == "retry = true") {
            turn.kind = Turn::Kind::Retry;
        } else if (line == "close = true") {
            turn.kind = Turn::Kind::Closing;
        } else if (line.contains("{ fail = ")) {
            const QByteArray reason = line.first(line.lastIndexOf('}'));
            turn.failure = after(reason, "{ fail =")[0].toString();
        } else if (line.startsWith("narrator = ")) {
            turn.narration = after(line, "narrator =")[0].toString();
        }
    }
    for (const Turn& turn : std::as_const(scene.turns)) {
        const bool says = turn.kind != Turn::Kind::Line || !turn.line.isEmpty();
        if (!says || turn.narration.isEmpty() == turn.failure.isEmpty()) {
            qFatal("cannot follow %s", qPrintable(path));
        }
    }
    return scene;
}

// ---- The user ----

// They find a control by its object name, and use one only when it shows and is on. Waiting is
// always for something they would see, for up to 30 seconds.
class User {
public:
    static constexpr int kLongest = 30000;  // milliseconds

    // With it they never touch the mouse: Tab until the keyboard is where they want it, and Enter.
    bool by_keyboard = false;

    // Opens the app's window. The settings are in the file `settings`, never in the user's own.
    void open(app::Launch launch, const QString& settings) {
        window_.reset();
        launch.settings = settings;
        window_ = std::make_unique<app::MainWindow>(launch);
        window_->show();
        window_->activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(window_.get()));
    }
    void go_away() { window_.reset(); }
    app::MainWindow* window() { return window_.get(); }

    // What there is to see.

    template <typename T = QWidget>
    T* find(const char* name) {
        T* found = window_->findChild<T*>(QLatin1StringView(name));
        if (!found) qFatal("the window has no %s of that kind", name);
        return found;
    }
    bool sees(const char* name) { return find(name)->isVisible(); }
    bool can_use(const char* name) { return sees(name) && find(name)->isEnabled(); }
    // What a label or a text box says; nothing if it does not show.
    QString reads(const char* name) {
        QWidget* control = find(name);
        if (!control->isVisible()) return {};
        if (auto* label = qobject_cast<QLabel*>(control)) return label->text();
        return control->property("plainText").toString();
    }

    // What they do.

    static void key(Qt::Key key, Qt::KeyboardModifiers modifiers = {}) {
        QTest::keyClick(QApplication::focusWindow(), key, modifiers);
    }
    // Moves the keyboard to a control, which shows and is on.
    void goes_to(const char* name) {
        QVERIFY2(can_use(name), name);
        if (!by_keyboard) {
            find(name)->setFocus(Qt::MouseFocusReason);
            return;
        }
        for (int i = 0; i < 60 && QApplication::focusWidget() != find(name); ++i) key(Qt::Key_Tab);
        QVERIFY2(QApplication::focusWidget() == find(name), name);
    }
    void presses(const char* name) {
        QVERIFY2(can_use(name), name);
        if (by_keyboard) {
            goes_to(name);
            key(Qt::Key_Return);
        } else {
            QTest::mouseClick(find(name), Qt::LeftButton);
        }
    }
    // In place of what stands in the box.
    void types(const char* box, const QString& text) {
        goes_to(box);
        key(Qt::Key_A, Qt::ControlModifier);
        QTest::keyClicks(QApplication::focusWidget(), text);
    }
    // Types a line and sends it, once one can be sent.
    void sends(const QString& line) {
        types("line", line);
        QTRY_VERIFY_WITH_TIMEOUT(can_use("send"), kLongest);
        if (by_keyboard) {
            key(Qt::Key_Return);
        } else {
            presses("send");
        }
    }

private:
    std::unique_ptr<app::MainWindow> window_;
};
