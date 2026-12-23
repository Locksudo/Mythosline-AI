// The settings panel (app/DESIGN.md, section 10).
// BRIEF-AP1-03 makes the rest of it.
#pragma once
#include <QWidget>

namespace app {

class SettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit SettingsPanel(QWidget* parent = nullptr);
};

}  // namespace app
