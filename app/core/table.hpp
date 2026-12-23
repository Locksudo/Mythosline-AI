// What a session looks like now, built from the engine's messages alone (app/DESIGN.md, section 5).
// Plain data and plain functions: no process, no window.
#pragma once
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <optional>

namespace app {

// The states of section 5's table, in its order.
enum class State { NotRunning, Starting, WaitingForLine, Playing, TurnWaits, Finishing, Ended };

struct Roll {
    qint64 sides = 0;
    QString tag;          // may be empty
    QList<qint64> dice;   // in the order rolled
};

// One thing in an entry of the story, in the order it arrived.
struct Item {
    enum class Kind { Narration, Action, Whisper, Notice };
    Kind kind = Kind::Narration;
    QString text;         // narration, whisper and notice: the words, as plain text
    qint64 reply = 0;     // narration still streaming: the reply it belongs to; 0 once it is whole
    QString name;         // action: its ID; notice: its kind
    QJsonObject args;     // action
    QJsonValue result;    // action: whatever the ruleset's script returned
    QList<Roll> rolls;    // action
};

// One turn of the story: the session's opening, a player's turn, or its closing.
struct Entry {
    enum class Kind { Opening, Turn, Closing };
    enum class Status {
        Playing,
        Played,
        PutBack,          // the model never answered: nothing the turn did counts
        CutOff,           // the engine ended before the turn did
    };
    Kind kind = Kind::Turn;
    Status status = Status::Playing;
    std::optional<qint64> turn;   // its number; none for a closing with no turn of its own
    QString player;               // a turn: the ID of the character whose line it is
    QString line;                 // a turn: the line
    QList<Item> items;
};

struct StatusLine {
    QString label;
    QString text;
};

struct Budget {
    qint64 used = 0;                // tokens this session has used
    std::optional<qint64> ceiling;  // none: no ceiling
    bool spent = false;
    std::optional<qint64> total;    // the whole save's tokens
};

struct Table {
    State state = State::NotRunning;
    QString experience;                  // its name
    QStringList players;                 // the player characters' IDs
    bool continued = false;              // the save already held a game when this run began
    QList<Entry> story;
    QMap<QString, QJsonObject> values;   // by entity ID, then by value name
    QList<StatusLine> status;
    Budget budget;
    QString digest;
    bool summarising = false;            // a longer pause than usual is expected
};

// What a message changed, so that a screen draws no more than it must.
struct Change {
    qsizetype story_from = -1;  // the first entry that changed or is gone; -1: none
    bool values = false;
    bool rest = false;          // the state, the status lines, the budget, `summarising`…
};

// What the user may do now. The one place that decides it: Session refuses what this refuses, and
// the screens enable what this allows.
struct Allowed {
    bool say = false;
    bool retry = false;
    bool close = false;
    bool leave = false;
};
Allowed allowed(const Table& table);

// Brings `table` up to date with one message from the engine. A type or a field it does not know is
// ignored. An `error` is not for the table: Session handles it.
Change apply(Table& table, const QJsonObject& message);

}  // namespace app
