// Finding the engine, and asking a program a question (app/DESIGN.md, section 5).
#pragma once
#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>
#include <optional>

namespace app {

// The answer of a program that was run to its end.
struct Answer {
    enum class How { Answered, NotStarted, TooSlow, Crashed };
    How how = How::Answered;
    int exit_code = 0;    // Answered only
    QByteArray output;    // its standard output
    QString errors;       // its standard error, as text; NotStarted: the system's reason
};

// Runs `program` with its input closed, and calls `answered` once, from the main loop, when it has
// ended or has been stopped for taking longer than `wait_ms`. If `context` is destroyed first, the
// program is stopped and `answered` is not called.
void ask(const QString& program, const QStringList& arguments, QObject* context,
         std::function<void(const Answer&)> answered, int wait_ms = 10000);

// The engine's path: `mythosline` (`mythosline.exe` on Windows) in the directory `beside` if it is
// there and can be run, else `in_settings` if that can be run, else empty.
QString find_engine(const QString& beside, const QString& in_settings);

struct EngineVersion {
    QString version;      // "0.7.0", or "dev" in a build that is not a release
    int protocol = 0;
    int save_format = 0;
};
// What `mythosline --version` printed; none if it is not of that form.
std::optional<EngineVersion> read_engine_version(const QByteArray& output);

}  // namespace app
