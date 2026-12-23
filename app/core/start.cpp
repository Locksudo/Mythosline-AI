// What is checked before a session starts, and what the user is told when one cannot (start.hpp).
#include "core/start.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <utility>

#include "core/programs.hpp"

using namespace Qt::StringLiterals;

namespace app {

namespace {

constexpr int kProtocol = 3;  // of the front-end API, that this app speaks

// Why a program gave no answer at all; empty if it gave one.
QString no_answer(const QString& engine, const Answer& answer) {
    QString why;
    switch (answer.how) {
        case Answer::How::Answered:
            return {};
        case Answer::How::NotStarted:
            why = answer.errors;
            if (why.endsWith(u'.')) why.chop(1);  // Windows ends its reasons with a full stop
            break;
        case Answer::How::TooSlow:
            why = QCoreApplication::translate("app", "it did not answer");
            break;
        case Answer::How::Crashed:
            why = QCoreApplication::translate("app", "it stopped unexpectedly");
            break;
    }
    return QCoreApplication::translate("app", "The engine at %1 could not be run: %2.")
        .arg(QDir::toNativeSeparators(engine), why);
}

// What `mythosline describe` answered.
StartCheck read_description(const QString& engine, const Answer& answer) {
    const QString none = no_answer(engine, answer);
    if (!none.isEmpty()) return {false, none, {}};
    if (answer.exit_code != 0) {
        return {false,
                QCoreApplication::translate(
                    "app", "This game's files have problems, so it cannot be played."),
                answer.errors.trimmed()};
    }
    const QJsonDocument described = QJsonDocument::fromJson(answer.output);
    const qsizetype players = described.object().value("players"_L1).toArray().size();
    if (players == 0) {  // a game has at least one, so this is no description of a game
        return {false,
                QCoreApplication::translate(
                    "app", "The engine at %1 did not say who plays this game, so this app cannot "
                           "start it.")
                    .arg(QDir::toNativeSeparators(engine)),
                answer.errors.trimmed()};
    }
    if (players > 1) {
        return {false,
                QCoreApplication::translate("app", "This game is for %1 players. This version of "
                                                   "the app can only play games for one.")
                    .arg(players),
                {}};
    }
    return {true, {}, {}};
}

}  // namespace

void check_engine(const QString& engine, QObject* context,
                  std::function<void(bool fits, const QString& found)> checked) {
    const auto read = [engine, checked = std::move(checked)](const Answer& answer) {
        const QString none = no_answer(engine, answer);
        if (!none.isEmpty()) return checked(false, none);
        const auto version = read_engine_version(answer.output);
        if (answer.exit_code != 0 || !version) {
            return checked(false, QCoreApplication::translate(
                                      "app", "The program at %1 did not say which version of the "
                                             "engine it is, so this app cannot use it.")
                                      .arg(QDir::toNativeSeparators(engine)));
        }
        if (version->protocol != kProtocol) {
            return checked(false, QCoreApplication::translate(
                                      "app", "This app speaks protocol %1 and the engine at %3 "
                                             "speaks protocol %2, so they do not fit each other.")
                                      .arg(kProtocol)
                                      .arg(version->protocol)
                                      .arg(QDir::toNativeSeparators(engine)));
        }
        checked(true, QCoreApplication::translate("app", "mythosline %1, which fits this app")
                          .arg(version->version));
    };
    ask(engine, {u"--version"_s}, context, read);
}

void check_start(const QString& engine, const QString& experience, QObject* context,
                 std::function<void(const StartCheck&)> checked) {
    check_engine(engine, context,
                 [engine, experience, context, checked = std::move(checked)](
                     bool fits, const QString& found) {
                     if (!fits) return checked({false, found, {}});
                     ask(engine, {u"describe"_s, experience}, context,
                         [engine, checked](const Answer& answer) {
                             checked(read_description(engine, answer));
                         });
                 });
}

QString advice(const QString& reason, const SessionOptions& options) {
    if (reason == "experience_changed"_L1 || reason == "save_older"_L1) {
        // Without cleanPath, a folder with a separator at its end would be carried into itself.
        const QString save = QDir::toNativeSeparators(QDir::cleanPath(options.save));
        return QCoreApplication::translate(
                   "app", "Carry the save over to the game's files as they are now, then start the "
                          "new one:") +
               u"\nmythosline carry \"%1\" --from \"%2\" --to \"%2-carried\""_s.arg(
                   QDir::toNativeSeparators(QDir::cleanPath(options.experience)), save);
    }
    if (reason == "save_newer"_L1) {
        return QCoreApplication::translate("app", "A newer version of the engine made this save. "
                                                  "Install that version, or a later one.");
    }
    if (reason == "save_open"_L1) {
        return QCoreApplication::translate(
            "app", "Close the other program that has this save open, then start again.");
    }
    if (reason == "save_unreadable"_L1) {
        return QCoreApplication::translate("app", "Choose another save folder.");
    }
    if (reason == "no_key"_L1) {
        return QCoreApplication::translate("app", "Set the environment variable ANTHROPIC_API_KEY "
                                                  "to your key, then start the app again.");
    }
    return {};
}

QString usual_save(const QString& experience) {
    if (experience.isEmpty()) return {};
    const QString documents =
        QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString name = QDir(QDir(experience).absolutePath()).dirName();
    return QDir::cleanPath(documents + "/Chronicles/"_L1 + name);
}

bool holds_a_game(const QString& save) {
    if (save.isEmpty()) return false;  // QDir would take it for the current directory
    const QDir directory(save);
    return directory.exists() &&
           !directory.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System |
                              QDir::NoDotAndDotDot);
}

}  // namespace app
