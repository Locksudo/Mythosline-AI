// One run of the engine, and the session it plays (app/DESIGN.md, sections 4 and 5). It starts
// `mythosline serve` as a child process, sends the user's lines, and keeps a Table up to date.
// It uses no thread: everything arrives as events in the program's main loop.
#pragma once
#include <QObject>
#include <QString>
#include <memory>
#include <optional>

#include "core/table.hpp"

namespace app {

struct SessionOptions {
    QString engine;      // the path of the program mythosline
    QString experience;  // the experience's directory
    QString save;        // the save's directory; empty when `scripted` is given
    QString scripted;    // a test case of the experience, for tests; empty in play
    std::optional<qint64> session_tokens;  // --session-tokens; none leaves the experience's own
    QString log;         // a file for every message sent and received; empty: none is kept
};

// How a run ended.
struct Ending {
    enum class How {
        Left,         // the user left: the session is still open in the save
        Closed,       // the closing turn was played
        NotStarted,   // the engine could not be run, or sent an `error` in place of `ready`
        Failed,       // the engine sent an `error` of kind `failed` after `ready`
        Stopped,      // the user stopped it at once
        Died,         // the engine ended without saying why
    };
    How how = How::Left;
    QString reason;    // NotStarted: the engine's fixed word, or empty
    QString text;      // NotStarted and Failed: the engine's sentence, or the system's
    QString problems;  // what the engine wrote on standard error
};

class Session : public QObject {
    Q_OBJECT
public:
    explicit Session(QObject* parent = nullptr);
    ~Session() override;  // ends the engine at once if it still runs

    // Starts a run with an empty table. Does nothing while a run goes on.
    void start(const SessionOptions& options);
    // Starts the engine again on the same options, keeping the story on screen, with a new token
    // ceiling if one is given. If the engine still runs and waits for a line, it is left first,
    // and no `ended` is sent for that. For a session with a save only.
    void reopen(std::optional<qint64> session_tokens = std::nullopt);

    // Each sends one message, and returns false, sending nothing, when allowed() refuses it.
    bool say(const QString& line);  // also false when the line is empty or only spaces
    bool retry();
    bool close();

    // Closes the engine's input: it finishes the turn it is playing, saves, and ends.
    // While the engine is still starting this is stop().
    void leave();
    // Ends the engine there and then.
    void stop();

    const Table& table() const;
    const SessionOptions& options() const;

Q_SIGNALS:
    void changed(const app::Change& what);
    // The engine refused the last thing sent. `line` is what `say` was given, empty for the others.
    void refused(const QString& text, const QString& line);
    // The run is over, and table().state is State::Ended. Never sent from inside a call to this
    // class: always later, from the main loop.
    void ended(const app::Ending& how);

private:
    struct Run;
    std::unique_ptr<Run> run_;
};

}  // namespace app
