// The app's command line.
#pragma once
#include <QString>
#include <QStringList>
#include <variant>

namespace app {

// mythosline-app [--engine <program>] [--experience <directory>]
//                [--save <directory> | --scripted <test case>] [--settings <file>] [--log <file>]
struct Launch {
    QString engine;      // empty: found as section 5 says
    QString experience;
    QString save;
    QString scripted;
    QString settings;    // empty: settings_path()
    QString log;
    // An experience, and a save or a test case, were given: the session starts without a click.
    bool start_now() const;
};

// The window is not opened: --help or --version was given, or the command line has a mistake.
struct NoWindow {
    QString text;
    int exit_code = 0;   // 2 for a mistake
};

std::variant<Launch, NoWindow> read_launch(const QStringList& arguments);

}  // namespace app
