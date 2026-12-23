// One run of the engine, and the session it plays (session.hpp). What the engine sends is told to
// the table (table.cpp); this file starts the engine, passes lines both ways, and says how a run
// ended. The choices it follows are BRIEF-AP1-02's.
#include "core/session.hpp"

#include <QByteArray>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcess>
#include <QStringList>
#include <utility>

namespace app {

using namespace Qt::StringLiterals;

namespace {

// What was sent and has not been answered yet, and the state it was sent in.
struct Sent {
    State before = State::NotRunning;
    QString line;  // for `turn` alone
};

QStringList arguments(const SessionOptions& options) {
    QStringList list{u"serve"_s, options.experience};
    if (options.scripted.isEmpty()) {
        list << u"--save"_s << options.save;
    } else {
        list << u"--scripted"_s << options.scripted;
    }
    if (options.session_tokens) {
        list << u"--session-tokens"_s << QString::number(*options.session_tokens);
    }
    return list;
}

}  // namespace

struct Session::Run {
    explicit Run(Session* owner) : session(owner) {}

    // ---- Kept from one run to the next ----

    Session* session;
    SessionOptions options;
    Table table;

    // ---- One run ----

    QProcess* engine = nullptr;  // null when no run goes on; a child of the session
    QFile log;
    QByteArray unread;           // what came after the last line feed
    QByteArray errors;           // all of the engine's standard error
    std::optional<Sent> sent;
    std::optional<Ending> failure;  // it could not start, or could not go on
    bool ready = false;
    bool closed = false;     // a closing was played
    bool left = false;       // leave() closed the engine's input
    bool stopped = false;    // stop() ended the engine
    bool reopening = false;  // the engine was left only to be started again

    void begin(QIODevice::OpenMode log_mode);
    void send(const QJsonObject& message, const QString& line = QString());
    void close_input();
    void read_output();
    void read_line(const QByteArray& line);
    void read_error(const QJsonObject& message);
    void not_run();
    void over(bool good_exit);
    Ending ending(bool good_exit) const;
    void write_log(const char* mark, const QByteArray& line);
};

// Starts the engine on `options`. The table is as the run should find it, but for its state.
void Session::Run::begin(QIODevice::OpenMode log_mode) {
    unread.clear();
    errors.clear();
    sent.reset();
    failure.reset();
    ready = closed = left = stopped = reopening = false;
    table.state = State::Starting;

    if (!options.log.isEmpty()) {
        log.setFileName(options.log);
        if (!log.open(QIODevice::WriteOnly | log_mode)) {
            qWarning("cannot write the log '%s': %s", qUtf8Printable(options.log),
                     qUtf8Printable(log.errorString()));
        }
    }

    engine = new QProcess(session);
    QObject::connect(engine, &QProcess::readyReadStandardOutput, session,
                     [this] { read_output(); });
    QObject::connect(engine, &QProcess::readyReadStandardError, session,
                     [this] { errors += engine->readAllStandardError(); });
    QObject::connect(engine, &QProcess::finished, session,
                     [this](int code, QProcess::ExitStatus status) {
                         read_output();
                         errors += engine->readAllStandardError();
                         over(status == QProcess::NormalExit && code == 0);
                     });
    // Of the errors a process can meet, only this one is not followed by `finished`. On Windows it
    // comes from inside start(), and the end of a run may not.
    QObject::connect(engine, &QProcess::errorOccurred, session,
                     [this](QProcess::ProcessError error) {
                         if (error != QProcess::FailedToStart) return;
                         QMetaObject::invokeMethod(engine, [this] { not_run(); },
                                                   Qt::QueuedConnection);
                     });
    engine->start(options.engine, arguments(options));
}

void Session::Run::send(const QJsonObject& message, const QString& line) {
    const QByteArray json = QJsonDocument(message).toJson(QJsonDocument::Compact);
    write_log("> ", json);
    sent = Sent{table.state, line};
    engine->write(json + '\n');
    table.state = State::Playing;
    Q_EMIT session->changed({.rest = true});
}

// The engine finishes the turn it is playing, if any, saves, and ends.
void Session::Run::close_input() {
    engine->closeWriteChannel();  // once what was written has been sent
    table.state = State::Finishing;
    Q_EMIT session->changed({.rest = true});
}

// ---- What the engine writes ----

void Session::Run::read_output() {
    const QByteArray come = engine->readAllStandardOutput();
    unread += come;
    if (!come.contains('\n')) return;
    // One line at a time leaves `unread`, so that the rest still come in order if a slot runs a
    // loop of its own, as a message box does, and more arrives there.
    for (qsizetype end = 0; (end = unread.indexOf('\n')) >= 0;) {
        const QByteArray line = unread.first(end);
        unread.remove(0, end + 1);
        read_line(line);
    }
}

void Session::Run::read_line(const QByteArray& line) {
    write_log("< ", line);
    const QJsonObject message = QJsonDocument::fromJson(line).object();  // empty if it is not one
    const QString type = message["type"_L1].toString();
    if (type == "error"_L1) {
        read_error(message);
        return;
    }
    const Change change = apply(table, message);
    if (type == "ready"_L1) ready = true;
    // `sent` lasts until the turn has ended, so that a refusal always finds what it refuses.
    if (type == "turn_end"_L1) sent.reset();
    if ((type == "closing"_L1 || type == "turn_end"_L1) && change.story_from >= 0) {
        const Entry& entry = table.story.last();
        closed = entry.kind == Entry::Kind::Closing && entry.status == Entry::Status::Played;
    }
    if (change.story_from >= 0 || change.values || change.rest) Q_EMIT session->changed(change);
}

void Session::Run::read_error(const QJsonObject& message) {
    const QString kind = message["kind"_L1].toString();
    const QString text = message["text"_L1].toString();
    if (kind == "failed"_L1) {
        // The engine ends by itself now. Why it could not start says more than anything after it.
        if (failure) return;
        failure = Ending{};
        failure->how = ready ? Ending::How::Failed : Ending::How::NotStarted;
        if (!ready) failure->reason = message["reason"_L1].toString();
        failure->text = text;
    } else if (kind == "bad_message"_L1 && sent) {
        const Sent refused = *std::exchange(sent, std::nullopt);
        if (table.state == State::Playing) {
            table.state = refused.before;
            Q_EMIT session->changed({.rest = true});
        }
        Q_EMIT session->refused(text, refused.line);
    }
}

// ---- The end of a run ----

// The program could not be run at all, so nothing else ended it either.
void Session::Run::not_run() {
    stopped = false;
    failure = Ending{};
    failure->how = Ending::How::NotStarted;
    failure->text = engine->errorString();
    over(false);
}

void Session::Run::over(bool good_exit) {
    Change change;
    change.rest = true;
    if (!table.story.isEmpty() && table.story.last().status == Entry::Status::Playing) {
        table.story.last().status = Entry::Status::CutOff;
        change.story_from = table.story.size() - 1;
    }
    table.summarising = false;
    log.close();

    if (reopening) {
        // Nobody is told of this end: the run that follows goes on where it stopped.
        std::exchange(engine, nullptr)->deleteLater();
        session->reopen();
        return;
    }
    table.state = State::Ended;
    const Ending how = ending(good_exit);
    // Until `ended` is sent the run goes on, so a slot of `changed` cannot start the next one.
    Q_EMIT session->changed(change);
    std::exchange(engine, nullptr)->deleteLater();
    Q_EMIT session->ended(how);
}

Ending Session::Run::ending(bool good_exit) const {
    Ending how;
    if (stopped) {
        how.how = Ending::How::Stopped;
    } else if (failure) {
        how = *failure;
    } else if (good_exit && closed) {
        how.how = Ending::How::Closed;
    } else if (good_exit && left) {
        how.how = Ending::How::Left;
    } else {
        how.how = Ending::How::Died;
    }
    how.problems = QString::fromUtf8(errors);
    return how;
}

void Session::Run::write_log(const char* mark, const QByteArray& line) {
    if (!log.isOpen()) return;
    log.write(mark + line + '\n');
    log.flush();
}

// ---- The class ----

Session::Session(QObject* parent) : QObject(parent), run_(std::make_unique<Run>(this)) {}

Session::~Session() {
    if (run_->engine == nullptr) return;
    run_->engine->disconnect(this);
    run_->engine->kill();
    run_->engine->waitForFinished(-1);
}

void Session::start(const SessionOptions& options) {
    if (run_->engine != nullptr) return;
    const bool had_story = !run_->table.story.isEmpty();
    run_->options = options;
    run_->table = Table();
    run_->begin(QIODevice::Truncate);
    Q_EMIT changed({had_story ? 0 : -1, true, true});
}

void Session::reopen(std::optional<qint64> session_tokens) {
    if (!run_->options.scripted.isEmpty() || run_->options.save.isEmpty()) return;
    const State state = run_->table.state;
    const bool waits = state == State::WaitingForLine || state == State::TurnWaits;
    if (run_->engine != nullptr && !waits) return;
    if (session_tokens) run_->options.session_tokens = session_tokens;
    if (run_->engine != nullptr) {
        run_->reopening = true;  // over() calls this again
        run_->close_input();
        return;
    }
    Table table;
    table.story = std::move(run_->table.story);
    run_->table = std::move(table);
    run_->begin(QIODevice::Append);
    Q_EMIT changed({-1, true, true});
}

bool Session::say(const QString& line) {
    if (!allowed(run_->table).say || line.trimmed().isEmpty()) return false;
    run_->send({{u"type"_s, u"turn"_s}, {u"text"_s, line}}, line);
    return true;
}

bool Session::retry() {
    if (!allowed(run_->table).retry) return false;
    run_->send({{u"type"_s, u"retry"_s}});
    return true;
}

bool Session::close() {
    if (!allowed(run_->table).close) return false;
    run_->send({{u"type"_s, u"close"_s}});
    return true;
}

void Session::leave() {
    if (!allowed(run_->table).leave) return;
    if (run_->table.state == State::Starting) {
        stop();
        return;
    }
    run_->left = true;
    run_->close_input();
}

void Session::stop() {
    if (run_->engine == nullptr || run_->engine->state() == QProcess::NotRunning) return;
    run_->stopped = true;
    run_->reopening = false;
    run_->table.state = State::Finishing;
    run_->engine->kill();
    Q_EMIT changed({.rest = true});
}

const Table& Session::table() const {
    return run_->table;
}

const SessionOptions& Session::options() const {
    return run_->options;
}

}  // namespace app
