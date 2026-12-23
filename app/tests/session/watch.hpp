// What a session tells those who listen, kept for a test to look at, and waiting for it: always for
// something to happen, never for a fixed time.
#pragma once
#include <QList>
#include <QObject>
#include <QString>
#include <QTest>
#include <utility>

#include "core/session.hpp"

struct Refusal {
    QString text;
    QString line;
};

class Watch : public QObject {
public:
    explicit Watch(app::Session& session) : session_(session) {
        connect(&session, &app::Session::changed, this, [this](const app::Change& change) {
            // A change that names no entry, and says nothing else, should not have been sent.
            if (change.story_from < 0 && !change.values && !change.rest) ++empty_changes;
        });
        connect(&session, &app::Session::refused, this,
                [this](const QString& text, const QString& line) {
                    refusals.append({text, line});
                });
        connect(&session, &app::Session::ended, this, [this](const app::Ending& how) {
            endings.append(how);
            state_at_end = session_.table().state;
        });
    }

    // Waits until the session is in the state `state`, and gives an empty text; or what happened in
    // its place, if the run ends first or 30 seconds pass.
    QString reach(app::State state) {
        const auto before = endings.size();
        const auto there = [this, state] { return session_.table().state == state; };
        (void)QTest::qWaitFor([&] { return there() || endings.size() > before; }, kLongest);
        if (there()) return QString();
        return endings.size() > before ? ending() : QStringLiteral("nothing for 30 seconds");
    }

    // Waits for the run to end, if it has not, and gives how the last one did.
    QString end() {
        if (QTest::qWaitFor([this] { return !endings.isEmpty(); }, kLongest)) return ending();
        return QStringLiteral("nothing for 30 seconds");
    }

    // How the last run ended, in a word, followed by the check of the stand-in engine's that
    // failed, if one did.
    QString ending() const {
        static const char* const words[] = {"Left",   "Closed",  "NotStarted",
                                            "Failed", "Stopped", "Died"};
        const app::Ending& how = endings.last();
        const QString word = QString::fromLatin1(words[static_cast<int>(how.how)]);
        if (!how.problems.contains(QStringLiteral("fake_engine:"))) return word;
        return word + QStringLiteral(": ") + how.problems.left(500);
    }

    QList<app::Ending> endings;
    QList<Refusal> refusals;
    app::State state_at_end = app::State::NotRunning;
    int empty_changes = 0;

private:
    static constexpr int kLongest = 30000;  // milliseconds
    app::Session& session_;
};
