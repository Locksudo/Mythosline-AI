// What is checked before a session starts, and what the user is told when one cannot
// (app/DESIGN.md, section 5).
#pragma once
#include <QObject>
#include <QString>
#include <functional>

#include "core/session.hpp"

namespace app {

struct StartCheck {
    bool good = false;
    QString text;      // when not good: one or two sentences for the user
    QString problems;  // when not good: the problems the engine printed, or empty
};

// Asks the engine its version and what the experience holds, and calls `checked` once, from the
// main loop. Good means: the engine speaks protocol 3, and the experience has no problem and one
// player character. It makes no save and no model call.
void check_start(const QString& engine, const QString& experience, QObject* context,
                 std::function<void(const StartCheck&)> checked);

// What the user can do about a session that could not start for `reason`; empty when there is
// nothing to add to the engine's own sentence.
QString advice(const QString& reason, const SessionOptions& options);

// Where a new save goes unless the user says otherwise: Chronicles/<the experience directory's
// name> in the user's documents.
QString usual_save(const QString& experience);

// Whether `save` is a directory with something in it, so that starting there continues a game.
bool holds_a_game(const QString& save);

// The first half of check_start alone, for the settings: whether the program at `engine` is an
// engine that fits this app, and one sentence that says what was found there.
void check_engine(const QString& engine, QObject* context,
                  std::function<void(bool fits, const QString& found)> checked);

}  // namespace app
