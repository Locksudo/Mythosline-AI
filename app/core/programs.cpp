// Finding the engine, and asking a program a question (programs.hpp).
#include "core/programs.hpp"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>
#include <utility>

using namespace Qt::StringLiterals;

namespace app {

namespace {

// One question: the program that is asked, for as long as it runs. It belongs to the context, and
// goes once it has answered.
class Question : public QObject {
public:
    Question(QObject* context, std::function<void(const Answer&)> answered)
        : QObject(context), answered_(std::move(answered)) {}

    // The context is gone, or the answer has been given. The program has a moment to end after it
    // is killed, so that nothing of it is left behind.
    ~Question() override {
        process_.disconnect(this);
        if (process_.state() != QProcess::NotRunning) {
            process_.kill();
            process_.waitForFinished();
        }
    }

    void put(const QString& program, const QStringList& arguments, int wait_ms) {
        connect(&process_, &QProcess::started, this, [this] { process_.closeWriteChannel(); });
        connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            // Any other error is followed by finished().
            if (error != QProcess::FailedToStart) return;
            answer_.how = Answer::How::NotStarted;
            answer_.errors = process_.errorString();
            finish();
        });
        connect(&process_, &QProcess::finished, this,
                [this](int exit_code, QProcess::ExitStatus status) {
                    if (too_slow_) {
                        answer_.how = Answer::How::TooSlow;
                    } else if (status == QProcess::CrashExit) {
                        answer_.how = Answer::How::Crashed;
                    } else {
                        answer_.exit_code = exit_code;
                    }
                    answer_.output = process_.readAllStandardOutput();
                    answer_.errors = QString::fromUtf8(process_.readAllStandardError());
                    finish();
                });
        limit_.setSingleShot(true);
        connect(&limit_, &QTimer::timeout, this, [this] {
            too_slow_ = true;
            process_.kill();
        });
        process_.start(program, arguments);
        // A program that could not be run may have said so already, from inside start().
        if (process_.state() != QProcess::NotRunning) limit_.start(wait_ms);
    }

private:
    // Always from the main loop, so that nobody is answered before ask() has returned.
    void finish() {
        limit_.stop();
        QTimer::singleShot(0, this, [this] {
            const auto answered = std::move(answered_);
            const Answer answer = std::move(answer_);
            deleteLater();
            answered(answer);  // may destroy the context, and this with it: nothing comes after
        });
    }

    std::function<void(const Answer&)> answered_;
    Answer answer_;
    bool too_slow_ = false;
    QTimer limit_;
    QProcess process_;
};

bool can_be_run(const QString& path) {
    const QFileInfo file(path);
    return file.isFile() && file.isExecutable();
}

}  // namespace

void ask(const QString& program, const QStringList& arguments, QObject* context,
         std::function<void(const Answer&)> answered, int wait_ms) {
    auto* question = new Question(context, std::move(answered));  // the context owns it
    question->put(program, arguments, wait_ms);
}

QString find_engine(const QString& beside, const QString& in_settings) {
#ifdef Q_OS_WIN
    const QString name = u"mythosline.exe"_s;
#else
    const QString name = u"mythosline"_s;
#endif
    if (!beside.isEmpty()) {
        const QString path = QDir(beside).filePath(name);
        if (can_be_run(path)) return path;
    }
    if (!in_settings.isEmpty() && can_be_run(in_settings)) return in_settings;
    return {};
}

std::optional<EngineVersion> read_engine_version(const QByteArray& output) {
    static const QRegularExpression form(QRegularExpression::anchoredPattern(
        u"mythosline (\\S+) \\(protocol (\\d+), save format (\\d+)\\)\\s*"_s));
    const QRegularExpressionMatch match = form.match(QString::fromUtf8(output));
    if (!match.hasMatch()) return {};
    bool protocol_fits = false;
    bool save_format_fits = false;
    EngineVersion engine;
    engine.version = match.captured(1);
    engine.protocol = match.capturedView(2).toInt(&protocol_fits);
    engine.save_format = match.capturedView(3).toInt(&save_format_fits);
    if (!protocol_fits || !save_format_fits) return {};  // a number past any that is meant
    return engine;
}

}  // namespace app
