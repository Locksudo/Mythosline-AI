// The desktop app, mythosline-app (app/DESIGN.md): opens its one window and runs until it is
// closed.
#include <QApplication>
#include <QString>
#include <cstdio>

#include "core/launch.hpp"
#include "screens/main_window.hpp"

using namespace Qt::StringLiterals;

namespace {

// The command line is read before there is a QApplication, which cannot be made without a display:
// so --help, --version and a mistake are answered on a computer that has none.
std::variant<app::Launch, app::NoWindow> read_command_line(int argc, char** argv) {
    const QCoreApplication application(argc, argv);
    return app::read_launch(QCoreApplication::arguments());
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication::setApplicationName(u"mythosline-app"_s);
    QCoreApplication::setOrganizationName(u"Mythosline"_s);
    const auto read = read_command_line(argc, argv);
    if (const auto* none = std::get_if<app::NoWindow>(&read)) {
        std::fprintf(none->exit_code == 0 ? stdout : stderr, "%s\n", qPrintable(none->text));
        return none->exit_code;
    }

    QApplication::setStyle(u"Fusion"_s);
    QApplication application(argc, argv);
    app::MainWindow window{std::get<app::Launch>(read)};
    window.show();
    return QApplication::exec();
}
