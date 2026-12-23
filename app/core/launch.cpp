// The app's command line (launch.hpp).
#include "core/launch.hpp"

#include <QCommandLineParser>
#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace app {

bool Launch::start_now() const {
    return !experience.isEmpty() && (!save.isEmpty() || !scripted.isEmpty());
}

std::variant<Launch, NoWindow> read_launch(const QStringList& arguments) {
    const QCommandLineOption engine(
        u"engine"_s,
        QCoreApplication::translate("app", "The program mythosline to play with. Without it, the "
                                           "one beside this app is used, or else the one that "
                                           "Settings names."),
        u"program"_s);
    const QCommandLineOption experience(
        u"experience"_s, QCoreApplication::translate("app", "The folder of the game to play."),
        u"directory"_s);
    const QCommandLineOption save(
        u"save"_s,
        QCoreApplication::translate("app", "The folder in which the game is kept. Given with "
                                           "--experience, play starts at once."),
        u"directory"_s);
    const QCommandLineOption scripted(
        u"scripted"_s,
        QCoreApplication::translate("app", "In place of --save: a test case of the game, played "
                                           "with its own dice and replies, and never saved."),
        u"test case"_s);
    const QCommandLineOption settings(
        u"settings"_s,
        QCoreApplication::translate("app", "The settings file to use in place of your own."),
        u"file"_s);
    const QCommandLineOption log(
        u"log"_s,
        QCoreApplication::translate("app", "Write every message to and from the engine in this "
                                           "file."),
        u"file"_s);
    const QCommandLineOption help({u"h"_s, u"help"_s},
                                  QCoreApplication::translate("app", "Show this help."));
    const QCommandLineOption version(
        {u"v"_s, u"version"_s}, QCoreApplication::translate("app", "Show this app's version."));

    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate(
        "app", "Mythosline's desktop app: a window in which a person plays."));
    parser.addOptions({engine, experience, save, scripted, settings, log, help, version});
    const bool parsed = parser.parse(arguments);
    if (parser.isSet(help)) return NoWindow{parser.helpText().trimmed(), 0};
    if (parser.isSet(version)) return NoWindow{u"mythosline-app dev"_s, 0};

    QString mistake;
    if (!parsed) {
        mistake = parser.errorText();
    } else if (!parser.positionalArguments().isEmpty()) {
        mistake = QCoreApplication::translate("app", "'%1' follows no option that takes it.")
                      .arg(parser.positionalArguments().constFirst());
    } else if (parser.isSet(save) && parser.isSet(scripted)) {
        mistake = QCoreApplication::translate(
            "app", "--save and --scripted cannot be given together.");
    } else if (parser.isSet(scripted) && !parser.isSet(experience)) {
        mistake = QCoreApplication::translate(
            "app", "--scripted needs --experience, the game that the test case belongs to.");
    }
    if (!mistake.isEmpty()) return NoWindow{mistake, 2};

    Launch launch;
    launch.engine = parser.value(engine);
    launch.experience = parser.value(experience);
    launch.save = parser.value(save);
    launch.scripted = parser.value(scripted);
    launch.settings = parser.value(settings);
    launch.log = parser.value(log);
    return launch;
}

}  // namespace app
