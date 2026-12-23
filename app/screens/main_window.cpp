// The app's one window (main_window.hpp). Filled in by BRIEF-AP1-03: until then it is empty but for
// its title.
#include "screens/main_window.hpp"

using namespace Qt::StringLiterals;

namespace app {

MainWindow::MainWindow(const Launch& /*launch*/, QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(u"Mythosline"_s);
}

Session& MainWindow::session() {
    return session_;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    QMainWindow::closeEvent(event);
}

}  // namespace app
