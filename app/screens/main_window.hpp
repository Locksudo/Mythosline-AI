// The app's one window (app/DESIGN.md, section 8).
#pragma once
#include <QMainWindow>

#include "core/launch.hpp"
#include "core/session.hpp"

namespace app {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const Launch& launch, QWidget* parent = nullptr);
    Session& session();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    Session session_;
};

}  // namespace app
