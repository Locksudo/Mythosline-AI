// The start panel, where a game and a save are chosen (app/DESIGN.md, sections 5 and 10).
// BRIEF-AP1-03 makes the rest of it.
#pragma once
#include <QWidget>

namespace app {

class StartPanel : public QWidget {
    Q_OBJECT
public:
    explicit StartPanel(QWidget* parent = nullptr);
};

}  // namespace app
