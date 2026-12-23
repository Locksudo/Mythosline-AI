// The story, as the Play screen shows it (app/DESIGN.md, section 8).
// BRIEF-AP1-04 makes the rest of it.
#pragma once
#include <QTextBrowser>

namespace app {

class StoryView : public QTextBrowser {
    Q_OBJECT
public:
    explicit StoryView(QWidget* parent = nullptr);
};

}  // namespace app
