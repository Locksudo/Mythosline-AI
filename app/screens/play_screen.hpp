// The Play screen (app/DESIGN.md, section 8). It draws what the session holds and passes on what
// the user does; it keeps nothing about the game itself.
#pragma once
#include <QWidget>

#include "core/session.hpp"

namespace app {

class PlayScreen : public QWidget {
    Q_OBJECT
public:
    explicit PlayScreen(Session& session, QWidget* parent = nullptr);

Q_SIGNALS:
    void back_to_start();  // the run is over, and the user wants the start panel

private:
    Session& session_;
};

}  // namespace app
