// The desktop app, mythosline-app (app/DESIGN.md): opens its one window and runs until it is
// closed. BRIEF-AP1-03 adds the command line.
#include <QApplication>
#include <QString>

#include "core/launch.hpp"
#include "screens/main_window.hpp"

using namespace Qt::StringLiterals;

int main(int argc, char** argv) {
    QApplication::setStyle(u"Fusion"_s);
    QApplication application(argc, argv);
    QApplication::setApplicationName(u"mythosline-app"_s);
    QApplication::setOrganizationName(u"Mythosline"_s);

    app::MainWindow window{app::Launch{}};
    window.show();
    return QApplication::exec();
}
